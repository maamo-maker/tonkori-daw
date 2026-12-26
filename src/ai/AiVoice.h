#pragma once

#include "ai/AiCore.h"
#include "speech/Recognizer.h"

/*  Claude by voice (Branch 1, item 9, Phase 4; the owner's answer of 14 Dec: both voice and typing).

    Hold Talk (or Option Space), speak, let go. The microphone is one input of the open audio device, kept here
    while Talk is held (a minute at most). Whisper turns it into words on this Mac, with the model Speech-to-Text
    uses (Clip > Speech-to-Text > Model). The audio never leaves the Mac: only the words can, and only in Advise or
    Act. In Local the words wait in the box; in Off nothing is listened to. */

namespace tonkori::ai::voice
{
    /** The chosen input while Talk is held. The buffer is made before listening starts; the audio thread only copies
        into it and never allocates. Its outputs are left silent: it only listens. */
    class Listener : public juce::AudioIODeviceCallback
    {
    public:
        explicit Listener (double maxSeconds = 60.0) : limit (maxSeconds) {}

        double limitSeconds() const noexcept { return limit; }

        /** Ready to listen at a rate (the device's): the buffer for the whole limit is made here. */
        void prepare (double sampleRate)
        {
            rate = sampleRate;
            buffer.assign ((size_t) juce::jmax (0.0, sampleRate * limit), 0.0f);
            written.store (0);
            peakLevel.store (0.0f);
            there.store (true);
        }

        /** Which input: 1 for the first of the device's active inputs. */
        void setInput (int oneBased) noexcept { input.store (juce::jmax (1, oneBased)); }
        int inputNumber() const noexcept { return input.load(); }

        /** What was heard; call once the listener is off the device. */
        std::vector<float> take()
        {
            const auto n = (size_t) juce::jlimit (0, (int) buffer.size(), written.load());
            return std::vector<float> (buffer.begin(), buffer.begin() + (std::ptrdiff_t) n);
        }

        double sampleRate() const noexcept { return rate; }
        float peak() const noexcept { return peakLevel.load(); }
        float level() const noexcept { return blockLevel.load(); }       // the last block's peak (what Talk's foot shows)
        double seconds() const noexcept { return rate > 0.0 ? written.load() / rate : 0.0; }
        bool isFull() const noexcept { return ! buffer.empty() && written.load() >= (int) buffer.size(); }
        bool inputThere() const noexcept { return there.load(); }

        void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int c = 0; c < numOut; ++c)
                if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
            const int which = input.load() - 1;
            if (which >= numIn || in == nullptr || in[which] == nullptr) { there.store (false); return; }
            const int at = written.load();
            const int room = (int) buffer.size() - at;
            const int take = juce::jmin (n, room);
            if (take <= 0) return;
            const float* src = in[which];
            float most = peakLevel.load();
            for (int i = 0; i < take; ++i)
            {
                buffer[(size_t) (at + i)] = src[i];
                most = juce::jmax (most, std::abs (src[i]));
            }
            float block = 0.0f;
            for (int i = 0; i < take; ++i) block = juce::jmax (block, std::abs (src[i]));
            blockLevel.store (block);
            peakLevel.store (most);
            written.store (at + take);
        }

        void audioDeviceAboutToStart (juce::AudioIODevice* d) override { if (d != nullptr) prepare (d->getCurrentSampleRate()); }
        void audioDeviceStopped() override {}

    private:
        const double limit;
        double rate = 0.0;
        std::vector<float> buffer;
        std::atomic<int> written { 0 }, input { 1 };
        std::atomic<float> peakLevel { 0.0f }, blockLevel { 0.0f };
        std::atomic<bool> there { true };
    };

    enum class Route { nothing, box, send };

    /** Where the words go: nowhere in Off (or when no words were heard); in Local to Tonkori LLM when it can answer
        (`localAnswers`), else the box; Claude in Advise and Act. */
    inline Route routeFor (Mode m, const juce::String& words, bool localAnswers = false)
    {
        if (words.trim().isEmpty() || m == Mode::off) return Route::nothing;
        return m == Mode::local && ! localAnswers ? Route::box : Route::send;
    }

    /** Whisper's marks for no words ([BLANK_AUDIO], (music), [Music]) are not words; the rest, trimmed. */
    inline juce::String cleanHeard (const juce::String& text)
    {
        juce::String out;
        int depth = 0;
        for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == '[' || c == '(') { ++depth; continue; }
            if ((c == ']' || c == ')') && depth > 0) { --depth; continue; }
            if (depth == 0) out << juce::String::charToString (c);
        }
        juce::StringArray words;
        words.addTokens (out, " \t\r\n", "");
        words.removeEmptyStrings();
        return words.joinIntoString (" ");
    }

    struct Heard { juce::String text, error; };

    /** The words in what was heard, by Whisper on this Mac. Under 0.3 s, or quieter than -50 dBFS, is nothing heard;
        with no model here, it says where to get one. Safe on a background thread (one transcription at a time). */
    inline Heard hear (const std::vector<float>& mono, double sampleRate, const tonkori::speech::Model& model,
                       const juce::File& folder, const juce::String& language)
    {
        Heard h;
        if (sampleRate <= 0.0 || (double) mono.size() < 0.3 * sampleRate)
        {
            h.error = "Nothing was heard: hold Talk (or Option Space) while you speak.";
            return h;
        }
        float most = 0.0f;
        for (auto x : mono) most = juce::jmax (most, std::abs (x));
        if (most < juce::Decibels::decibelsToGain (-50.0f))
        {
            h.error = "Nothing was heard: the input stayed under -50 dBFS. Right-click Talk to choose the input.";
            return h;
        }
        if (! tonkori::speech::weightsPresent (model, folder))
        {
            h.error = "Voice uses the Speech-to-Text model, which is not on this Mac yet: Clip > Speech-to-Text > Model.";
            return h;
        }
        tonkori::speech::Options o;
        o.language = language.isEmpty() ? juce::String ("auto") : language;
        const auto r = tonkori::speech::transcribe (mono.data(), (juce::int64) mono.size(), sampleRate, model, folder, o);
        if (r.error.isNotEmpty()) { h.error = "Speech-to-Text: " + r.error; return h; }
        h.text = cleanHeard (r.transcript.text());
        if (h.text.isEmpty()) h.error = "Nothing was heard (no words).";
        return h;
    }
}

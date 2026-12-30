#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
 #include <juce_audio_formats/juce_audio_formats.h>
#endif

/*  Audio of any length, read a stretch at a time and never held whole. */
namespace tonkori
{
    /** Where a job's audio comes from: a file, a buffer, a session's tracks. One thread at a time. */
    struct AudioPull
    {
        static constexpr int block = 65536;

        int channels = 0;
        juce::int64 length = 0;
        double rate = 48000.0;
        /** Fills `to` (at least `channels` channels) from its first sample; what lies past the end is silence. False when it cannot
            be read. Some sources are read forwards only: each stretch begins where the last one ended, or at the start. */
        std::function<bool (juce::int64 start, int n, juce::AudioBuffer<float>& to)> read;

        double seconds() const { return rate > 0 ? (double) length / rate : 0.0; }

        static AudioPull of (const juce::AudioBuffer<float>& b, double rate)
        {
            return { b.getNumChannels(), b.getNumSamples(), rate, [&b] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
            {
                to.clear (0, n);
                const auto from = juce::jlimit ((juce::int64) 0, (juce::int64) b.getNumSamples(), start), end = juce::jlimit (from, (juce::int64) b.getNumSamples(), start + n);
                for (int c = 0; end > from && c < juce::jmin (b.getNumChannels(), to.getNumChannels()); ++c) to.copyFrom (c, (int) (from - start), b, c, (int) from, (int) (end - from));
                return true;
            } };
        }

        static AudioPull of (std::shared_ptr<juce::AudioFormatReader> r)
        {
            return { (int) r->numChannels, r->lengthInSamples, r->sampleRate, [r] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
            {
                to.clear (0, n);
                // (its own channels only: a reader copies its last one into those it does not have)
                juce::AudioBuffer<float> own (to.getArrayOfWritePointers(), juce::jmin (to.getNumChannels(), (int) r->numChannels), n);
                return r->read (own.getArrayOfWritePointers(), own.getNumChannels(), start, n);
            } };
        }

        /** Reads all of it forwards: `use` gets each stretch, and says whether it went well. False when it was stopped or a read
            failed; `failed` tells them apart. */
        bool each (const std::function<bool (const juce::AudioBuffer<float>&, juce::int64 at, int n)>& use, const std::function<bool (double)>& progress = {}, bool* failed = nullptr) const
        {
            if (failed != nullptr) *failed = false;
            juce::AudioBuffer<float> b (juce::jmax (1, channels), block);
            for (juce::int64 at = 0; at < length;)
            {
                if (progress && ! progress ((double) at / (double) length)) return false;
                const int n = (int) juce::jmin ((juce::int64) block, length - at);
                if (! read (at, n, b) || ! use (b, at, n)) { if (failed != nullptr) *failed = true; return false; }
                at += n;
            }
            return true;
        }
    };

    /** Another rate, a stretch at a time: what JUCE's own interpolator makes of the whole file at once, to the last bit. Read
        forwards only. */
    template <typename Interpolator>
    class RateReader
    {
    public:
        RateReader (AudioPull source, double toRate) : from (std::move (source)), ratio (from.rate / toRate),
                                                       interp ((size_t) juce::jmax (1, from.channels)), in (juce::jmax (1, from.channels), 0) {}

        juce::int64 length() const { return (juce::int64) std::ceil ((double) from.length / ratio); }

        bool next (int n, juce::AudioBuffer<float>& to)
        {
            // as much input as so much output can use, less what is left from the last stretch
            const int need = (int) std::ceil (n * ratio) + 8;
            if (in.getNumSamples() < need) in.setSize (in.getNumChannels(), need, true, true, true);
            if (need > held)
            {
                juce::AudioBuffer<float> fresh (in.getNumChannels(), need - held);
                if (! from.read (at, need - held, fresh)) return false;
                for (int c = 0; c < in.getNumChannels(); ++c) in.copyFrom (c, held, fresh, c, 0, need - held);
                at += need - held;
                held = need;
            }
            int used = 0;
            for (int c = 0; c < in.getNumChannels(); ++c)
                used = interp[(size_t) c].process (ratio, in.getReadPointer (c), to.getWritePointer (c), n);
            held -= used;
            for (int c = 0; c < in.getNumChannels(); ++c) std::memmove (in.getWritePointer (c), in.getReadPointer (c, used), (size_t) held * sizeof (float));
            return true;
        }

        static AudioPull pull (AudioPull source, double toRate)
        {
            const int channels = source.channels;
            auto state = std::make_shared<RateReader> (std::move (source), toRate);
            const auto again = std::make_shared<AudioPull> (state->from);
            return { channels, state->length(), toRate, [state, again, toRate, expected = (juce::int64) 0] (juce::int64 start, int n, juce::AudioBuffer<float>& to) mutable
            {
                if (start == 0 && expected != 0) { state = std::make_shared<RateReader> (*again, toRate); expected = 0; }
                jassert (start == expected);
                if (start != expected) return false;
                expected += n;
                return state->next (n, to);
            } };
        }

    private:
        AudioPull from;
        double ratio;
        std::vector<Interpolator> interp;
        juce::AudioBuffer<float> in;
        juce::int64 at = 0;
        int held = 0;
    };
}

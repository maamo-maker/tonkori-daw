#pragma once

#include <JuceHeader.h>
#include "midi/ConvertToMidi.h"

namespace tonkori::a2m
{
    /** A clip's audible audio, read from its file a stretch at a time and never held whole (a film's clip is 2.6 GB), with
        its timing. Made on the message thread, where the clip is; read on the job's own. */
    struct ClipStream
    {
        /** A reader of its own: `to` has `channels` channels. One thread at a time. False when the file cannot be read. */
        using Read = std::function<bool (juce::int64 start, int n, float* const* to)>;

        juce::int64 length = 0;
        int channels = 0;
        double sampleRate = 48000.0;
        double timelineStart = 0.0;     // seconds
        double speed = 1.0;             // source seconds per timeline second
        std::function<Read()> open;

        /** The timing alone, as the notes are placed by it. */
        ClipAudio timing() const { return { sampleRate, timelineStart, speed }; }
        double seconds() const { return sampleRate > 0 ? (double) length / sampleRate : 0.0; }

        /** The clip's stretch of its file; for a reversed clip, the way it is heard. False when there is nothing to read. */
        static bool of (te::AudioClipBase& clip, ClipStream& out)
        {
            auto* fm = &clip.edit.engine.getAudioFileFormatManager().readFormatManager;
            // a reversed clip plays a file the engine has turned round; until that file is there, the original is read, and
            // turned round here
            auto file = clip.getAudioFile().getFile();
            const bool turn = clip.getIsReversed() && (file == clip.getOriginalFile() || ! file.existsAsFile());
            if (turn) file = clip.getOriginalFile();
            std::unique_ptr<juce::AudioFormatReader> reader (fm->createReaderFor (file));
            if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate <= 0) return false;
            const auto pos = clip.getPosition();
            out.sampleRate = reader->sampleRate;
            out.channels = (int) reader->numChannels;
            out.speed = juce::jmax (0.01, clip.getSpeedRatio());
            out.timelineStart = pos.getStart().inSeconds();
            const auto whole = reader->lengthInSamples;
            const auto start = (juce::int64) (pos.getOffset().inSeconds() * out.speed * out.sampleRate);
            const auto len = (juce::int64) (pos.getLength().inSeconds() * out.speed * out.sampleRate);
            out.length = juce::jlimit<juce::int64> (0, juce::jmax ((juce::int64) 0, whole - start), len);
            if (out.length <= 0) return false;
            out.open = [fm, file, start, whole, turn]() -> Read
            {
                std::shared_ptr<juce::AudioFormatReader> r (fm->createReaderFor (file));
                if (r == nullptr) return {};
                return [r, start, whole, turn] (juce::int64 at, int n, float* const* to)
                {
                    const auto from = turn ? whole - start - at - n : start + at;
                    if (! r->read (to, (int) r->numChannels, from, n)) return false;
                    if (turn) for (int c = 0; c < (int) r->numChannels; ++c) std::reverse (to[c], to[c] + n);
                    return true;
                };
            };
            return true;
        }

        /** A whole file, from its first sample to its last. */
        static bool ofFile (juce::AudioFormatManager& fm, const juce::File& file, ClipStream& out)
        {
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate <= 0 || reader->lengthInSamples <= 0) return false;
            out = {};
            out.sampleRate = reader->sampleRate;
            out.channels = (int) reader->numChannels;
            out.length = reader->lengthInSamples;
            out.open = [&fm, file]() -> Read
            {
                std::shared_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
                if (r == nullptr) return {};
                return [r] (juce::int64 at, int n, float* const* to) { return r->read (to, (int) r->numChannels, at, n); };
            };
            return true;
        }

        /** Audio in memory, for short clips and the tests. It must outlive the stream. */
        static ClipStream of (const juce::AudioBuffer<float>& b, double rate)
        {
            ClipStream s;
            s.length = b.getNumSamples();
            s.channels = b.getNumChannels();
            s.sampleRate = rate;
            s.open = [&b]() -> Read
            {
                return [&b] (juce::int64 at, int n, float* const* to)
                {
                    for (int c = 0; c < b.getNumChannels(); ++c) std::copy_n (b.getReadPointer (c) + at, n, to[c]);
                    return true;
                };
            };
            return s;
        }

        /** A reader of two channels: a mono clip on both sides, the first two of a wider one. */
        std::function<bool (juce::int64, int, float*, float*)> stereo() const
        {
            auto read = within();
            if (! read) return {};
            auto held = std::make_shared<juce::AudioBuffer<float>>();
            return [read = std::move (read), held, c = channels] (juce::int64 at, int n, float* l, float* r)
            {
                if (held->getNumSamples() < n) held->setSize (c, n);
                if (! read (at, n, held->getArrayOfWritePointers())) return false;
                std::copy_n (held->getReadPointer (0), n, l);
                std::copy_n (held->getReadPointer (juce::jmin (1, c - 1)), n, r);
                return true;
            };
        }

        /** The mean of all the channels, for the note finders. `trouble` turns true when the file cannot be read. */
        notes::MonoSource mono (std::shared_ptr<std::atomic<bool>> trouble = {}) const
        {
            auto read = within();
            if (! read) { if (trouble) *trouble = true; return { 0, {} }; }
            auto held = std::make_shared<juce::AudioBuffer<float>>();
            return { length, [read = std::move (read), held, c = channels, trouble] (juce::int64 at, int n, float* to)
            {
                if (held->getNumSamples() < n) held->setSize (c, n);
                if (! read (at, n, held->getArrayOfWritePointers())) { if (trouble) *trouble = true; std::fill_n (to, n, 0.0f); return; }
                std::fill_n (to, n, 0.0f);
                for (int k = 0; k < c; ++k) juce::FloatVectorOperations::addWithMultiply (to, held->getReadPointer (k), 1.0f / (float) c, n);
            } };
        }

        /** What a note or beat finder listens to, and what it asks whether to go on: that tells `progress` (0 to 1) how far it
            has read. */
        struct Watched { notes::MonoSource source; notes::KeepGoing keepGoing; };
        Watched watched (std::function<bool (double)> progress, std::shared_ptr<std::atomic<bool>> trouble = {}) const
        {
            auto all = mono (trouble);
            const auto total = all.length;
            auto reached = std::make_shared<juce::int64> (0);
            Watched w;
            w.source = { total, [all = std::move (all), reached] (juce::int64 at, int n, float* to) { all.read (at, n, to); *reached = juce::jmax (*reached, at + n); } };
            if (progress) w.keepGoing = [progress = std::move (progress), reached, total] { return progress (juce::jlimit (0.0, 1.0, (double) *reached / (double) juce::jmax ((juce::int64) 1, total))); };
            return w;
        }

    private:
        /** A reader that gives silence outside the clip (its file may go on there). */
        Read within() const
        {
            auto read = open ? open() : Read();
            if (! read) return {};
            return [read = std::move (read), len = length, c = channels, from = std::vector<float*> ((size_t) channels)] (juce::int64 at, int n, float* const* to) mutable
            {
                const auto begin = (int) juce::jlimit<juce::int64> (0, n, -at), end = (int) juce::jlimit<juce::int64> (begin, n, len - at);
                for (int k = 0; k < c; ++k)
                {
                    std::fill (to[k], to[k] + begin, 0.0f);
                    std::fill (to[k] + end, to[k] + n, 0.0f);
                    from[(size_t) k] = to[k] + begin;
                }
                return end <= begin || read (at + begin, end - begin, from.data());
            };
        }
    };
}

#pragma once

#include <JuceHeader.h>
#include "midi/ClipStream.h"
#include "util/FloatWav.h"
#include "util/MemoryGuard.h"
#include <rubberband/rubberband/RubberBandStretcher.h>

/*  Rubber Band offline, for a file of any length: the warp (TempoWarp.h) and the time and pitch processing (TimePitch.h).
    The file is read twice, a third of a second at a time (once for the stretcher to study it, once to process it), and what
    comes out is written as it comes. Until 28 Dec 2026 both held the whole file, twice: 5 GB for two hours of stereo. */

namespace tonkori::stretch
{
    using RB = RubberBand::RubberBandStretcher;
    using Read = std::function<bool (juce::int64 at, int n, float* const* to)>;
    using Write = std::function<bool (const float* const* from, int n)>;
    using Progress = std::function<bool (double)>;                      // 0 to 1; false stops the work

    enum class End { done, cancelled, unread, unwritten };

    /** Studies `length` samples and processes them; exactly `outLength` come out. `feed` is the least given at a time;
        `studyShare` how much of the progress the study takes. */
    inline End run (RB& rb, int channels, juce::int64 length, juce::int64 outLength, int feed, double studyShare,
                    const Read& read, const Write& write, const Progress& progress)
    {
        const auto goOn = [&] (double p) { return ! progress || progress (p); };
        constexpr int piece = 16384;
        juce::AudioBuffer<float> in (channels, piece), out (channels, piece);
        for (juce::int64 fed = 0; fed < length;)
        {
            const int n = (int) juce::jmin ((juce::int64) piece, length - fed);
            if (! read (fed, n, in.getArrayOfWritePointers())) return End::unread;
            fed += n;
            rb.study (in.getArrayOfReadPointers(), (size_t) n, fed >= length);
            if (! goOn (studyShare * (double) fed / (double) length)) return End::cancelled;
        }
        juce::int64 written = 0;
        const auto drain = [&]
        {
            for (int there = rb.available(); there > 0; there = rb.available())
            {
                const int n = (int) rb.retrieve (out.getArrayOfWritePointers(), (size_t) juce::jmin (there, piece));
                const int keep = (int) juce::jmin ((juce::int64) n, outLength - written);
                if (keep > 0 && ! write (out.getArrayOfReadPointers(), keep)) return false;
                written += keep;
                if (n <= 0) break;
            }
            return true;
        };
        for (juce::int64 fed = 0; fed < length;)
        {
            const int n = (int) juce::jlimit ((juce::int64) 1, length - fed, (juce::int64) std::max ((size_t) feed, rb.getSamplesRequired()));
            if (in.getNumSamples() < n) in.setSize (channels, n);
            if (! read (fed, n, in.getArrayOfWritePointers())) return End::unread;
            fed += n;
            rb.process (in.getArrayOfReadPointers(), (size_t) n, fed >= length);
            if (! drain()) return End::unwritten;
            if (! goOn (studyShare + (1.0 - studyShare) * (double) fed / (double) length)) return End::cancelled;
        }
        // the stretcher's own threads may still be at the end of it
        for (int wait = 0; wait < 4000 && written < outLength; ++wait)
        {
            if (! drain()) return End::unwritten;
            if (rb.available() < 0) break;
            if (wait % 50 == 49 && ! goOn (1.0)) return End::cancelled;
            juce::Thread::sleep (1);
        }
        out.clear();
        while (written < outLength)
        {
            const int n = (int) juce::jmin ((juce::int64) piece, outLength - written);
            if (! write (out.getArrayOfReadPointers(), n)) return End::unwritten;
            written += n;
        }
        return End::done;
    }

    /** The same on audio in memory, for short pieces. Empty when stopped. */
    inline juce::AudioBuffer<float> inMemory (RB& rb, const juce::AudioBuffer<float>& in, int outLength, int feed, double studyShare, const Progress& progress)
    {
        const int channels = juce::jmax (1, in.getNumChannels());
        juce::AudioBuffer<float> out (channels, outLength);
        int at = 0;
        const auto end = run (rb, channels, in.getNumSamples(), outLength, feed, studyShare,
            [&] (juce::int64 from, int n, float* const* to) { for (int c = 0; c < channels; ++c) std::copy_n (in.getReadPointer (c) + from, n, to[c]); return true; },
            [&] (const float* const* x, int n) { for (int c = 0; c < channels; ++c) out.copyFrom (c, at, x[c], n); at += n; return true; }, progress);
        return end == End::done ? out : juce::AudioBuffer<float>();
    }

    struct Result
    {
        bool done = false, cancelled = false;
        juce::String why;                           // when neither
        explicit operator bool() const { return done; }
    };

    /** What a file is stretched with: made for its rate, channels and length. */
    struct Setup { std::unique_ptr<RB> rb; juce::int64 outLength = 0; int feed = 1024; double studyShare = 0.3; };
    using Maker = std::function<Setup (double rate, int channels, juce::int64 length)>;

    /** A whole file through a stretcher into `dest`, a 32-bit float WAV that is there only once it is whole: when the work is
        stopped or fails, nothing of it stays. For a background thread: files only. */
    inline Result file (juce::AudioFormatManager& fm, const juce::File& from, const juce::File& dest, const Maker& make, const Progress& progress)
    {
        Result res;
        const auto no = [&] (const juce::String& why) { res.why = why; return res; };
        const auto partial = dest.getSiblingFile (dest.getFileNameWithoutExtension() + ".partial");
        const auto name = "\"" + from.getFileName() + "\"";
        try
        {
            a2m::ClipStream source;
            if (! a2m::ClipStream::ofFile (fm, from, source)) return no (name + " could not be read.");
            const auto read = source.open();
            if (! read) return no (name + " could not be read.");
            auto setup = make (source.sampleRate, source.channels, source.length);
            const auto folder = dest.getParentDirectory();
            folder.createDirectory();
            const auto needs = setup.outLength * source.channels * (juce::int64) sizeof (float) + (juce::int64) 64 * 1024 * 1024, free = folder.getBytesFreeOnVolume();
            if (free > 0 && needs > free) return no ("The new file needs " + memory::amount (needs) + " and the disk has " + memory::amount (free) + " free.");
            FloatWav wav (partial, source.sampleRate, source.channels);
            End end = wav.ok() ? run (*setup.rb, source.channels, source.length, setup.outLength, setup.feed, setup.studyShare, read,
                                      [&] (const float* const* x, int n) { return wav.write (x, n); }, progress)
                               : End::unwritten;
            if (! wav.close() && end == End::done) end = End::unwritten;
            if (end == End::done && ! partial.moveFileTo (dest)) end = End::unwritten;
            if (end == End::done) { res.done = true; return res; }
            partial.deleteFile();
            if (end == End::cancelled) { res.cancelled = true; return res; }
            return no (end == End::unread ? name + " could not be read to its end."
                                          : "The new file could not be written: the disk is full, or is no longer there (" + memory::amount (folder.getBytesFreeOnVolume()) + " free).");
        }
        catch (const std::exception& e) { partial.deleteFile(); return no (juce::String ("It could not be done: ") + e.what()); }
    }
}

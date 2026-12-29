#pragma once

#include <JuceHeader.h>
#include "Loudness.h"
#include "util/DiskAudio.h"

/*  The reference strip (Build 52, row 7): a reference recording beside the mix, A/B at the monitor, its loudness
    matched to the mix's. Neumann names the reference strip without describing it, and TotalMix FX already runs the
    control room, so this is the interpretation, recorded in the release notes:

    - A reference track of any length is read once, off the audio thread, a stretch at a time: brought to the device
      rate into a working file (util/DiskAudio.h), from which it plays, and its integrated loudness (ITU-R BS.1770)
      measured on the way.
    - It plays in step with the session: when the transport starts or moves, it starts from the session position minus
      its offset, and loops over its own length.
    - A/B: B replaces the mix on the monitored outputs after the master chain and the meters (the meters keep reading
      the mix), crossfaded over 10 ms so switching never clicks.
    - Loudness matching: the reference is turned up or down by the mix's integrated loudness minus its own (short-term
      before 3 s of mix have been measured), so the comparison is of sound, not of level. Limited to +-24 dB.

    The audio thread never allocates or waits: the track is swapped under a try-lock, the gain and position follow
    atomics. */

namespace tonkori::reference
{
    struct Track
    {
        juce::String name;
        juce::File file;
        std::shared_ptr<DiskAudio> audio;      // stereo, at `rate`
        double rate = 48000;
        double lufs = -std::numeric_limits<double>::infinity();
        double seconds() const { return (double) audio->getNumSamples() / rate; }
    };

    /** Reads a file to stereo at `rate` and measures it. Null if it cannot be read, is empty, has no room on the disk, or
        `keepGoing` says no (then with no error). */
    inline std::shared_ptr<Track> load (const juce::File& f, juce::AudioFormatManager& formats, double rate, juce::String* error = nullptr, const std::function<bool (double)>& keepGoing = {})
    {
        const auto fail = [error] (const juce::String& s) { if (error) *error = s; return std::shared_ptr<Track>(); };
        std::shared_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate <= 0) return fail ("Cannot read " + f.getFileName());
        AudioPull in { 2, r->lengthInSamples, r->sampleRate, [r] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
                       { return r->read (&to, 0, n, start, true, true); } };             // mono plays on both sides
        if (std::abs (r->sampleRate - rate) >= 0.5) in = RateReader<juce::WindowedSincInterpolator>::pull (in, rate);

        auto t = std::make_shared<Track>();
        t->name = f.getFileNameWithoutExtension();
        t->file = f;
        t->rate = rate;
        juce::String why;
        t->audio = DiskAudio::create (2, in.length, rate, &why);
        if (t->audio == nullptr) return fail (f.getFileName() + ": " + why);
        loudness::LoudnessCore core;
        loudness::LoudnessStats stats;
        core.prepare (rate, 2);
        bool failed = false, full = false;
        const bool whole = in.each ([&] (const juce::AudioBuffer<float>& b, juce::int64 at, int n)
        {
            if (! t->audio->write (at, b, 0, n)) { full = true; return false; }
            core.process (b.getArrayOfReadPointers(), 2, n, [&] (double ms, float tp) { stats.addSubBlock (ms, tp); });
            return true;
        }, keepGoing, &failed);
        if (! whole) return fail (failed ? (full ? f.getFileName() + ": the Mac's own disk is full" : "Cannot read " + f.getFileName()) : juce::String());
        t->lufs = stats.integrated();
        return t;
    }

    /** The mix's loudness to match: integrated once 3 s are measured, short-term before. */
    inline double mixLoudness (const loudness::LoudnessStats& s)
    {
        return s.seconds() >= 3.0 ? s.integrated() : s.shortTerm();
    }

    /** The reference's gain in dB for the match: mix minus reference, within +-24 dB; 0 if either is silent. */
    inline float matchDb (double mixLufs, double refLufs)
    {
        if (! std::isfinite (mixLufs) || ! std::isfinite (refLufs)) return 0.0f;
        return (float) juce::jlimit (-24.0, 24.0, mixLufs - refLufs);
    }

    class Player
    {
    public:
        /** Message thread: the track to play (null: none). */
        void setTrack (std::shared_ptr<Track> t)
        {
            std::shared_ptr<Track> old;                 // freed after the lock, never on the audio thread
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                old = std::move (track);
                track = std::move (t);
                position = 0;
            }
        }
        std::shared_ptr<Track> getTrack() const { const juce::SpinLock::ScopedLockType sl (lock); return track; }

        std::atomic<bool> listenB { false };       // B: the reference instead of the mix
        std::atomic<bool> matching { true };
        std::atomic<float> gainDb { 0.0f };       // set from matchDb while matching
        std::atomic<bool> playing { false };

        /** Message thread: the transport started or moved: play from this session time (offset already taken off). What is
            heard first is read in here, so that it is there. */
        void syncTo (double referenceSeconds)
        {
            if (auto t = getTrack(); t != nullptr && t->audio->getNumSamples() > 0 && referenceSeconds >= 0)
                t->audio->ready ((juce::int64) std::fmod (referenceSeconds * t->rate, (double) t->audio->getNumSamples()));
            pendingSync.store (referenceSeconds);
        }
        double positionSeconds() const { auto t = getTrack(); return t != nullptr ? (double) position.load() / t->rate : 0.0; }

        void prepare (double sampleRate)
        {
            rate = sampleRate;
            fadeStep = 1.0f / (float) juce::jmax (1.0, sampleRate * 0.010);
        }

        /** Audio thread: after the mix is measured, B crossfades the monitored channels to the reference. */
        void process (juce::AudioBuffer<float>& io, int first, int numChannels)
        {
            const float target = listenB.load() ? 1.0f : 0.0f;
            if (target == 0.0f && mixB == 0.0f) return;
            const juce::SpinLock::ScopedTryLockType sl (lock);
            const Track* t = sl.isLocked() ? track.get() : nullptr;
            if (t == nullptr || t->audio->getNumSamples() == 0 || std::abs (t->rate - rate) > 0.5) { mixB = 0.0f; return; }
            if (const double s = pendingSync.exchange (-1.0); s >= 0.0)
                position = (juce::int64) std::fmod (s * t->rate, (double) t->audio->getNumSamples());
            const float g = juce::Decibels::decibelsToGain (gainDb.load());
            const bool moving = playing.load();
            const int n = io.getNumSamples();
            const auto len = t->audio->getNumSamples();
            const int chans = juce::jmin (numChannels, 2, io.getNumChannels() - first);
            auto pos = position.load();
            t->audio->playing (pos);
            for (int i = 0; i < n; ++i)
            {
                if (mixB < target) mixB = juce::jmin (target, mixB + fadeStep);
                else if (mixB > target) mixB = juce::jmax (target, mixB - fadeStep);
                for (int c = 0; c < chans; ++c)
                {
                    auto* d = io.getWritePointer (first + c);
                    const float ref = moving ? t->audio->sample (c, pos) * g : 0.0f;
                    d[i] = d[i] * (1.0f - mixB) + ref * mixB;
                }
                if (moving && ++pos >= len) pos = 0;
            }
            position = pos;
        }

    private:
        mutable juce::SpinLock lock;
        std::shared_ptr<Track> track;
        std::atomic<juce::int64> position { 0 };
        std::atomic<double> pendingSync { -1.0 };
        double rate = 48000;
        float fadeStep = 0.002f, mixB = 0.0f;
    };
}

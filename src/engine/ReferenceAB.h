#pragma once

#include <JuceHeader.h>
#include "Loudness.h"

/*  The reference strip (Build 52, row 7): a reference recording beside the mix, A/B at the monitor, its loudness
    matched to the mix's. Neumann names the reference strip without describing it, and TotalMix FX already runs the
    control room, so this is the interpretation, recorded in the release notes:

    - A reference track is read whole into memory at the device rate (resampled once when it loads, off the audio
      thread), and its integrated loudness (ITU-R BS.1770) measured once.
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
        juce::AudioBuffer<float> audio;        // stereo, at `rate`
        double rate = 48000;
        double lufs = -std::numeric_limits<double>::infinity();
        double seconds() const { return audio.getNumSamples() / rate; }
    };

    /** Reads a file to stereo at `rate` and measures it. Null if it cannot be read or is empty. */
    inline std::shared_ptr<Track> load (const juce::File& f, juce::AudioFormatManager& formats, double rate, juce::String* error = nullptr)
    {
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0) { if (error) *error = "Cannot read " + f.getFileName(); return {}; }
        if (r->lengthInSamples > (juce::int64) (r->sampleRate * 60 * 30)) { if (error) *error = f.getFileName() + " is longer than 30 minutes"; return {}; }
        juce::AudioBuffer<float> src (2, (int) r->lengthInSamples);
        r->read (&src, 0, (int) r->lengthInSamples, 0, true, true);             // mono plays on both sides
        auto t = std::make_shared<Track>();
        t->name = f.getFileNameWithoutExtension();
        t->file = f;
        t->rate = rate;
        if (std::abs (r->sampleRate - rate) < 0.5) t->audio = std::move (src);
        else
        {
            const double ratio = r->sampleRate / rate;
            const int out = (int) std::ceil (src.getNumSamples() / ratio);
            t->audio.setSize (2, out);
            for (int ch = 0; ch < 2; ++ch)
            {
                juce::WindowedSincInterpolator interp;
                interp.process (ratio, src.getReadPointer (ch), t->audio.getWritePointer (ch), out, src.getNumSamples(), 0);
            }
        }
        t->lufs = loudness::analyse (t->audio, rate).integrated;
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

        /** Message thread: the transport started or moved: play from this session time (offset already taken off). */
        void syncTo (double referenceSeconds) { pendingSync.store (referenceSeconds); }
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
            if (t == nullptr || t->audio.getNumSamples() == 0 || std::abs (t->rate - rate) > 0.5) { mixB = 0.0f; return; }
            if (const double s = pendingSync.exchange (-1.0); s >= 0.0)
                position = (juce::int64) std::fmod (s * t->rate, (double) t->audio.getNumSamples());
            const float g = juce::Decibels::decibelsToGain (gainDb.load());
            const bool moving = playing.load();
            const int n = io.getNumSamples(), len = t->audio.getNumSamples();
            const int chans = juce::jmin (numChannels, 2, io.getNumChannels() - first);
            auto pos = position.load();
            for (int i = 0; i < n; ++i)
            {
                if (mixB < target) mixB = juce::jmin (target, mixB + fadeStep);
                else if (mixB > target) mixB = juce::jmax (target, mixB - fadeStep);
                for (int c = 0; c < chans; ++c)
                {
                    auto* d = io.getWritePointer (first + c);
                    const float ref = moving ? t->audio.getSample (c, (int) pos) * g : 0.0f;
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

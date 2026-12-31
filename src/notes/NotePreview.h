#pragma once

#include "notes/NotesCore.h"

/*  A note heard while it is in the hand: the moment it is held at goes on sounding, at the pitch it is dragged to, until it is let go.

    It is made period by period: two periods of the voice under a window, laid down as often as the new pitch asks for. So the colour of
    the voice stays as it is at any pitch, and nothing has to be worked out ahead: it is there with the next block of audio. It walks to
    and fro over a tenth of a second, so that it stays alive. What is heard once the note is let go is made with more care (render). */
namespace tonkori::notes
{
    class HeldNote : public juce::AudioSource
    {
    public:
        /** A note, ready to be held anywhere in it. */
        struct Sound
        {
            juce::AudioBuffer<float> audio;                          // one or two channels
            double rate = 48000, start = 0;                          // of the recording: where it begins (s)
            struct Period { int at; float length; float midi; };     // the middle of each, in samples, how long it is, and the pitch that was found there
            std::vector<Period> periods;
        };

        /** Null when there is no pitch in it. Up to 4 s to both sides of `around`. `begins`: when in the recording that audio begins. */
        static std::shared_ptr<const Sound> of (const DiskAudio& a, const Analysis& an, const Note& n, double around, double begins = 0)
        {
            auto s = std::make_shared<Sound>();
            s->rate = a.getRate();
            const double from = juce::jmax (0.0, n.start - 0.05, around - 4.0), to = juce::jmin (n.end + 0.05, around + 4.0);
            const auto first = juce::jmax ((juce::int64) 0, (juce::int64) ((from - begins) * s->rate));
            const int many = (int) juce::jmin (a.getNumSamples() - first, (juce::int64) ((to - from) * s->rate));
            if (many < 64) return {};
            s->start = begins + (double) first / s->rate;
            juce::AudioBuffer<float> all (a.getNumChannels(), many);
            if (! a.read (first, many, all)) return {};
            s->audio.setSize (juce::jmin (2, a.getNumChannels()), many);
            for (int c = 0; c < s->audio.getNumChannels(); ++c) s->audio.copyFrom (c, 0, all, c, 0, many);
            std::vector<float> x ((size_t) many, 0.0f);
            for (int c = 0; c < s->audio.getNumChannels(); ++c) juce::FloatVectorOperations::add (x.data(), s->audio.getReadPointer (c), many);

            // from the middle of one period to the middle of the next: where it looks most like the one before
            const auto pitchAt = [&] (int i) { const int f = frameIn (an, n, s->start + i / s->rate); return f >= n.firstFrame && f <= n.lastFrame && f < (int) an.frames.size() ? an.frames[(size_t) f].midi : 0.0f; };
            const int step = juce::jmax (1, (int) (0.005 * s->rate));
            for (int i = 0; i < many;)
            {
                const float m = pitchAt (i);
                if (m <= 0) { i += step; continue; }
                double length = s->rate / midiToHz (m);
                // the first of a run: at its highest point
                int at = i;
                for (int k = i; k < juce::jmin (many, i + (int) length); ++k) if (std::abs (x[(size_t) k]) > std::abs (x[(size_t) at])) at = k;
                for (;;)
                {
                    const float p = at < many ? pitchAt (at) : 0.0f;
                    if (p <= 0) break;
                    length = s->rate / midiToHz (p);
                    const int half = (int) std::ceil (length);
                    if (at + 2 * half >= many) { at = many; break; }
                    if (at - half >= 0) s->periods.push_back ({ at, (float) length, p });
                    const int near = juce::jmax (2, (int) (0.06 * length)), next = at + (int) std::lround (length), w = half / 2, every = juce::jmax (1, half / 200);
                    int best = next; double most = -1.0e30;
                    for (int k = next - near; k <= next + near; ++k)
                    {
                        if (at - w < 0 || k + w >= many) continue;
                        double sum = 0;
                        for (int q = -w; q <= w; q += every) sum += (double) x[(size_t) (at + q)] * x[(size_t) (k + q)];
                        if (sum > most) { most = sum; best = k; }
                    }
                    at = best;
                }
                i = juce::jmax (i, at) + step;
            }
            return s->periods.empty() ? nullptr : std::shared_ptr<const Sound> (s);
        }

        //==============================================================================
        // (the message thread)
        /** Holds it at a moment of the recording, so many semitones from what was sung there. */
        void hold (std::shared_ptr<const Sound> s, double at, double semitones, double formant, double gainDb)
        {
            move (at, semitones, formant, gainDb);
            {
                const juce::SpinLock::ScopedLockType l (lock);
                std::swap (sound, s);
                fresh = true;
            }
            on = sound != nullptr;
        }
        void move (double at, double semitones, double formant, double gainDb) { place = at; shift = semitones; colour = formant; gain = juce::Decibels::decibelsToGain (gainDb); }
        void letGo() { on = false; }
        bool isHeld() const { return on; }
        bool isSounding() const { return on || level > 0.0f; }
        juce::int64 heard() const { return count; }                  // samples it has put out

        //==============================================================================
        // (the audio thread)
        void prepareToPlay (int, double rate) override { out = rate > 0 ? rate : 48000.0; }
        void releaseResources() override {}
        void getNextAudioBlock (const juce::AudioSourceChannelInfo& b) override
        {
            b.clearActiveBufferRegion();
            const juce::SpinLock::ScopedTryLockType l (lock);
            if (! l.isLocked() || sound == nullptr) return;
            if (fresh) { fresh = false; for (auto& g : grains) g.left = 0; until = 0; walk = place; way = 1; level = 0.0f; }
            const bool wanted = on;
            if (! wanted && level <= 0.0f) return;
            const auto& s = *sound;
            const int channels = b.buffer->getNumChannels(), of = s.audio.getNumChannels();
            const float up = (float) (1.0 / (0.004 * out)), down = (float) (1.0 / (0.04 * out));
            for (int i = 0; i < b.numSamples; ++i)
            {
                while (until <= 0.0) begin (s);
                until -= 1.0;
                float v[2] { 0.0f, 0.0f };
                for (auto& g : grains)
                {
                    if (g.left <= 0) continue;
                    const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) (g.done / g.all));
                    const int k = (int) g.at;
                    const float f = (float) (g.at - k);
                    if (k >= 1 && k + 2 < s.audio.getNumSamples())
                        for (int c = 0; c < of; ++c)
                        {
                            const auto* x = s.audio.getReadPointer (c) + k;                          // (a curve through four)
                            const float a = x[-1], m = x[0], n = x[1], z = x[2], c1 = 0.5f * (n - a), c2 = a - 2.5f * m + 2.0f * n - 0.5f * z, c3 = 0.5f * (z - a) + 1.5f * (m - n);
                            v[c] += g.gain * w * (((c3 * f + c2) * f + c1) * f + m);
                        }
                    g.at += g.step; g.done += 1.0; --g.left;
                }
                level = juce::jlimit (0.0f, 1.0f, level + (wanted ? up : -down));
                const float e = level * level * (3.0f - 2.0f * level);
                for (int c = 0; c < juce::jmin (2, channels); ++c) b.buffer->addSample (c, b.startSample + i, e * v[of > 1 ? c : 0]);
            }
            count += b.numSamples;
        }

    private:
        struct Grain { double at = 0, step = 1, done = 0, all = 1; int left = 0; float gain = 0; };

        void begin (const Sound& s)
        {
            // where it is on its walk
            const double at = place, wide = 0.05;
            if (walk > at + wide) { walk = juce::jmin (walk, at + 2 * wide); way = -1; } else if (walk < at - wide) { walk = juce::jmax (walk, at - 2 * wide); way = 1; }
            if (std::abs (walk - at) > 1.9 * wide) walk = at;
            const int want = (int) ((walk - s.start) * s.rate);
            const auto it = std::lower_bound (s.periods.begin(), s.periods.end(), want, [] (const Sound::Period& p, int x) { return p.at < x; });
            const auto& p = it == s.periods.end() ? s.periods.back() : it != s.periods.begin() && want - (it - 1)->at < it->at - want ? *(it - 1) : *it;
            const double hz = midiToHz (juce::jlimit (10.0, 120.0, p.midi + shift.load())), step = s.rate / out * std::pow (2.0, colour.load() / 12.0), half = p.length / step, apart = out / hz;
            for (auto& g : grains)
                if (g.left <= 0)
                {
                    g = { p.at - p.length, step, 0.0, 2.0 * half, (int) (2.0 * half), (float) (gain.load() * std::sqrt (juce::jmin (2.0, apart / half))) };               // (as much power, in fewer or more harmonics)
                    break;
                }
            until += juce::jmax (1.0, apart);
            walk += way * apart / out;
        }

        juce::SpinLock lock;
        std::shared_ptr<const Sound> sound;
        bool fresh = false;
        std::atomic<bool> on { false };
        std::atomic<double> place { 0 }, shift { 0 }, colour { 0 }, gain { 1 };
        std::atomic<float> level { 0.0f };
        std::atomic<juce::int64> count { 0 };
        double out = 48000, until = 0, walk = 0;
        int way = 1;
        std::array<Grain, 32> grains;
    };
}

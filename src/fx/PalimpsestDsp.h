#pragma once
/*  Palimpsest (Tonkori Miniatures, Build 64): it remembers the last minutes, recorded or not. The DSP, in 64-bit
    float throughout, with no JUCE.

    Everything that passes is kept, playing or stopped, in a memory of 2 to 30 minutes (Memory, under the lid): two
    channels of doubles, 8 bytes a sample, so 2 minutes at 48 kHz is 92.2 MB and 30 minutes 1.38 GB, and the window
    shows exactly what is held. Changing Memory builds the new memory away from the audio, keeps what it can, and
    hands it over between two blocks.
    - Back is how far back it plays from, to the nearest sample: 0 is the input itself; 10 s plays what passed 10 s
      ago, sample for sample.
      Moving Back crossfades to the new place over 20 ms.
    - Loop, held, plays the stretch Length long that ends Back ago, round and round at Speed (a 5 ms splice). Let go
      and it returns to Back over 20 ms.
    - Drift, held, makes a slow drone out of fragments of the memory: four voices, each a fragment a quarter of
      Length long (0.2 to 4 s) from a place the serial chooses, at Speed, each faded in and out, overlapping. Let go
      and it fades out over 50 ms.
    - Lift to Timeline (in the processor) copies the stretch Length long that ends Back ago out of the memory.
    Mix blends it with the input (zero: the input itself).

    Where it stops being a simulation: it is not one; it is a memory. */

#include "MiniatureCore.h"
#include <atomic>
#include <memory>

namespace tonkori::fx::palimpsest
{
    using namespace tonkori::fx::mini;

    constexpr int channels = 2;
    constexpr double crossfadeSeconds = 0.02, spliceSeconds = 0.005, driftFadeSeconds = 0.05;
    constexpr int markEvery = 1024;          // the transport's time is noted once every 1,024 samples

    /** The memory: a ring of `cap` samples a channel, and where the transport was. */
    struct Memory
    {
        std::int64_t cap = 0;
        std::array<std::vector<double>, channels> buf;
        std::vector<double> marks;               // the timeline's seconds at each 1,024th sample; negative when stopped
        std::atomic<std::int64_t> count { 0 };   // samples written, ever (release: what is below it is written)
        std::int64_t copiedTo = 0;

        Memory (std::int64_t samples) : cap (std::max<std::int64_t> (samples, 1024))
        {
            for (auto& b : buf) b.assign ((size_t) cap, 0.0);
            marks.assign ((size_t) (cap / markEvery + 2), -1.0);
        }
        std::size_t bytes() const { std::size_t n = 0; for (auto& b : buf) n += b.size() * sizeof (double); return n; }
        std::int64_t held() const { return std::min (count.load (std::memory_order_acquire), cap); }

        inline double at (int c, std::int64_t k) const noexcept { return buf[(size_t) c][(size_t) (k % cap)]; }
        /** d samples back from the newest (0 = the newest), between samples by Hermite; limited to what is held. */
        inline double read (int c, double d, std::int64_t now) const noexcept
        {
            const double most = (double) std::min (now, cap) - 3.0;
            d = std::clamp (d, 0.0, std::max (0.0, most));
            const double pos = (double) (now - 1) - d;
            const double fl = std::floor (pos);
            const double t = pos - fl;
            const std::int64_t i = (std::int64_t) fl;
            if (t == 0.0) return at (c, i);
            const double y0 = at (c, std::max<std::int64_t> (0, i - 1)), y1 = at (c, i), y2 = at (c, i + 1), y3 = at (c, std::min (now - 1, i + 2));
            const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + y1;
        }
        /** A new memory of `samples`, holding as much of this one's newest as fits (message thread). */
        std::unique_ptr<Memory> resized (std::int64_t samples) const
        {
            auto m = std::make_unique<Memory> (samples);
            const auto now = count.load (std::memory_order_acquire);
            const auto keep = std::min ({ now, cap, m->cap });
            for (int c = 0; c < channels; ++c)
                for (std::int64_t k = now - keep; k < now; ++k) m->buf[(size_t) c][(size_t) (k % m->cap)] = at (c, k);
            for (std::int64_t k = (now - keep) / markEvery; k <= now / markEvery; ++k)
                m->marks[(size_t) (k % (std::int64_t) m->marks.size())] = marks[(size_t) (k % (std::int64_t) marks.size())];
            m->count.store (now);
            m->copiedTo = now;
            return m;
        }
    };

    struct Controls
    {
        double back = 0.0;       // s
        double length = 2.0;     // s
        double speed = 1.0;
        double mix = 1.0;
        bool loop = false, drift = false;
        double timeline = -1.0;  // the transport's seconds at this block's first sample; negative when stopped
        std::uint64_t seed = 1;
    };

    class Engine
    {
    public:
        void prepare (double r) { rate = r; reset(); }
        void reset()
        {
            backNow = backTo = -1.0; fade = 0.0;
            loopRamp = 0.0; driftRamp = 0.0; looping = false;
            for (auto& v : voice) v = {};
            pressCount = 0; wasDrift = false;
        }
        void setControls (const Controls& c) { ctl = c; }

        /** The audio thread's memory: a new one waiting is taken up between blocks; the old is handed back. */
        std::atomic<Memory*> pending { nullptr }, retired { nullptr };
        Memory* memory = nullptr;

        void process (double* l, double* r, int n)
        {
            // (only when the last old memory has been collected, so one is handed back at a time)
            if (auto* p = retired.load() == nullptr ? pending.exchange (nullptr) : nullptr)
            {
                // the samples written since the copy was made, into the new memory, then the swap
                if (memory != nullptr)
                {
                    const auto now = memory->count.load (std::memory_order_relaxed);
                    for (std::int64_t k = p->copiedTo; k < now; ++k)
                        for (int c = 0; c < channels; ++c) p->buf[(size_t) c][(size_t) (k % p->cap)] = memory->at (c, k);
                    p->count.store (now, std::memory_order_release);
                }
                Memory* old = memory;
                memory = p;
                retired.store (old);          // the processor collects it on the message thread
            }
            if (memory == nullptr) return;
            auto& m = *memory;
            const double target = std::round (std::max (0.0, ctl.back) * rate);    // whole samples: Back is a place in the memory
            if (backNow < 0.0) backNow = backTo = target;
            const double fadeStep = 1.0 / (crossfadeSeconds * rate);
            const double len = std::clamp (ctl.length, 0.01, 1800.0) * rate;
            const double speed = std::clamp (ctl.speed, 0.125, 4.0);
            if (ctl.drift && ! wasDrift) { ++pressCount; driftRng.seed (hash (ctl.seed, 0xD71F7ull + (std::uint64_t) pressCount)); driftClock = 0.0; for (auto& v : voice) v = {}; }
            wasDrift = ctl.drift;
            if (ctl.loop && ! looping) { looping = true; loopStart = (double) m.count.load (std::memory_order_relaxed) - backNow - len; loopLen = len; loopPos = 0.0; }
            double* io[2] { l, r };
            const int chs = r != nullptr ? 2 : 1;

            for (int i = 0; i < n; ++i)
            {
                // write: the input, and once every 1,024 samples where the transport was
                auto k = m.count.load (std::memory_order_relaxed);
                for (int c = 0; c < channels; ++c) m.buf[(size_t) c][(size_t) (k % m.cap)] = c < chs ? io[c][i] : 0.0;
                if (k % markEvery == 0) m.marks[(size_t) ((k / markEvery) % (std::int64_t) m.marks.size())] = ctl.timeline >= 0.0 ? ctl.timeline + (double) i / rate : -1.0;
                ++k;
                m.count.store (k, std::memory_order_release);

                // Back: a move crossfades to the new place
                if (fade == 0.0 && target != backNow) { backTo = target; fade = fadeStep; }
                double wA = 1.0, wB = 0.0;
                if (fade > 0.0)
                {
                    equalPower (fade, wA, wB);
                    fade += fadeStep;
                    if (fade >= 1.0) { fade = 0.0; backNow = backTo; wA = 1.0; wB = 0.0; }
                }
                // Loop and Drift, each faded in and out
                loopRamp = std::clamp (loopRamp + (ctl.loop ? 1.0 : -1.0) / (crossfadeSeconds * rate), 0.0, 1.0);
                if (loopRamp < 1e-9) { loopRamp = 0.0; if (! ctl.loop) looping = false; }
                driftRamp = std::clamp (driftRamp + (ctl.drift ? 1.0 : -1.0) / (driftFadeSeconds * rate), 0.0, 1.0);
                if (driftRamp < 1e-9) driftRamp = 0.0;
                if (looping) { loopPos += speed; if (loopPos >= loopLen) loopPos -= loopLen; }
                if (driftRamp > 0.0) stepDrift (len, speed, k);

                for (int c = 0; c < chs; ++c)
                {
                    const double x = io[c][i];
                    double y = wB == 0.0 ? m.read (c, backNow, k) : wA * m.read (c, backNow, k) + wB * m.read (c, backTo, k);
                    if (loopRamp > 0.0)
                    {
                        const double place = loopStart + loopPos;
                        double s = m.read (c, (double) (k - 1) - place, k);
                        const double toEnd = loopLen - loopPos, sp = spliceSeconds * rate;
                        if (toEnd < sp)
                        {
                            double a, b;
                            equalPower (1.0 - toEnd / sp, a, b);
                            s = a * s + b * m.read (c, (double) (k - 1) - (place - loopLen), k);
                        }
                        const double lr = 0.5 - 0.5 * std::cos (pi * loopRamp);
                        y = y + lr * (s - y);
                    }
                    if (driftRamp > 0.0)
                    {
                        double d = 0.0;
                        for (auto& v : voice)
                            if (v.on)
                            {
                                const double ph = v.pos / v.len;
                                const double w = std::sin (pi * ph);
                                d += w * w * m.read (c, (double) (k - 1) - (v.from + v.pos), k);
                            }
                        const double dr = 0.5 - 0.5 * std::cos (pi * driftRamp);
                        y = y + dr * (0.5 * d - y);
                    }
                    io[c][i] = ctl.mix >= 1.0 ? y : x + ctl.mix * (y - x);
                }
            }
            lastBack = backNow / rate;
            lastLoop = loopRamp > 0.0 ? (double) (m.count.load (std::memory_order_relaxed) - 1) - (loopStart + loopPos) : -1.0;
            lastDrift = driftRamp;
        }

        double lastBack = 0.0, lastLoop = -1.0, lastDrift = 0.0;
        struct Voice { bool on = false; double from = 0.0, pos = 0.0, len = 1.0; };
        std::array<Voice, 4> voice;

    private:
        double rate = 48000.0;
        Controls ctl;
        double backNow = -1.0, backTo = -1.0, fade = 0.0;
        double loopRamp = 0.0, driftRamp = 0.0, loopStart = 0.0, loopLen = 1.0, loopPos = 0.0, driftClock = 0.0;
        bool looping = false, wasDrift = false;
        Rng driftRng;
        int pressCount = 0;

        void stepDrift (double len, double speed, std::int64_t now)
        {
            const double frag = std::clamp (len / 4.0, 0.2 * rate, 4.0 * rate);
            const double held = (double) std::min (now, memory->cap) - 8.0;
            // a voice starts every quarter fragment, at a place in the memory the serial's sequence chooses
            driftClock -= 1.0;
            if (driftClock <= 0.0)
            {
                for (auto& v : voice)
                    if (! v.on)
                    {
                        const double span = std::max (0.0, held - frag * speed - 8.0);
                        v.on = true; v.pos = 0.0; v.len = frag * speed;
                        v.from = (double) now - held + driftRng.next() * span;
                        break;
                    }
                driftClock = frag / 4.0;
            }
            for (auto& v : voice)
                if (v.on) { v.pos += speed; if (v.pos >= v.len) v.on = false; }
        }
    };
}

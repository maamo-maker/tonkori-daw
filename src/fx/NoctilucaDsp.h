#pragma once
/*  Noctiluca (Tonkori Miniatures, Build 64): sixteen things that happen only while you hold them. The DSP, in 64-bit
    float throughout, with no JUCE.

    It keeps the last 20 s of what passes, always. With nothing held it is the input itself, exactly. Each pad, while
    held, changes what is heard; Rate is the tempo's note value they work in (1/32 to a bar), Depth how far each goes,
    Tone a tilt over what they make (darker to brighter), Mix how much of it replaces the input.
    - Where it plays from: Repeat loops the last Rate (at 120 BPM an eighth is 250 ms, exactly); Double loops it at
      twice the speed (an octave up); Half plays on at half speed (an octave down); Reverse plays backwards from where
      you are; Brake slows to a stop over two Rates; Freeze holds the last 60 ms as a sustained sound (two looping
      grains, crossfaded); Shuffle plays the last bar's sixteen sixteenths in an order the serial sets. Loops are
      spliced with 2 ms crossfades.
    - What happens to it: Octave Down and Octave Up shift the pitch by exactly 2:1 and keep the time (two read heads
      on a 50 ms window, crossfaded); Sweep Down closes a lowpass and Sweep Up opens a highpass over four Rates; Pump
      ducks each Rate (by Depth) and lets it swell back; Chop gates each Rate on and off; Crush takes bits and sample
      rate away (to 4 bits and a 16th of the rate at full Depth); Spin turns the sound around the stereo field once
      every two Rates; Throw sends it to an echo a Rate long (0.55 feedback) that stays open only while held: what
      was thrown echoes on after you let go.
    Letting go of every pad returns to the input in 5 ms (a raised-cosine fade), so nothing clicks; Throw's echoes
    ring on. Holding several pads combines them in the order above.

    Where it stops being a simulation: it is not one. It is a set of tools in the spirit of the hold-to-play effect
    banks on small instruments, built from standard DSP. */

#include "MiniatureCore.h"

namespace tonkori::fx::noctiluca
{
    using namespace tonkori::fx::mini;

    enum Pad { repeat, doubleSpeed, halfSpeed, reverse, brake, freeze, shuffle, octDown, octUp, sweepDown, sweepUp, pump, chop, crush, spin, toss, padCount };
    inline const char* padId (int p)
    {
        static const char* ids[] { "repeat", "double", "half", "reverse", "brake", "freeze", "shuffle", "octdown", "octup", "sweepdown", "sweepup", "pump", "chop", "crush", "spin", "throw" };
        return ids[p];
    }
    inline const char* padName (int p)
    {
        static const char* names[] { "Repeat", "Double", "Half", "Reverse", "Brake", "Freeze", "Shuffle", "Oct Down", "Oct Up", "Sweep Down", "Sweep Up", "Pump", "Chop", "Crush", "Spin", "Throw" };
        return names[p];
    }
    inline constexpr std::array<double, 6> rateBeats { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 };     // 1/32 .. 1 bar
    constexpr double fadeSeconds = 0.005, spliceSeconds = 0.002, freezeSeconds = 0.06, shiftWindow = 0.05;

    struct Controls
    {
        int rate = 2;            // index into rateBeats (1/8)
        double depth = 0.7, tone = 0.0, mix = 1.0, bpm = 120.0;
        std::array<bool, padCount> held {};
        std::uint64_t seed = 1;
    };

    /** The pitch shifter: two heads sweeping a 50 ms window at the rate the ratio needs, crossfaded (sin^2). */
    struct Shifter
    {
        DelayRing ring;
        double phase = 0.0, window = 2400.0;
        void prepare (double rate) { window = shiftWindow * rate; ring.prepare ((std::size_t) window + 8); }
        void reset() { ring.clear(); phase = 0.0; }
        inline double process (double x, double ratio) noexcept
        {
            ring.push (x);
            phase += (1.0 - ratio) / window;
            phase -= std::floor (phase);
            double y = 0.0;
            for (int k = 0; k < 2; ++k)
            {
                double ph = phase + 0.5 * k;
                ph -= std::floor (ph);
                const double w = std::sin (pi * ph);
                y += w * w * ring.read (1.0 + ph * window);
            }
            return y;
        }
    };

    class Engine
    {
    public:
        static constexpr int channels = 2;

        void prepare (double r)
        {
            rate = r;
            for (int c = 0; c < channels; ++c)
            {
                mem[c].prepare ((std::size_t) (20.0 * rate));
                echo[c].prepare ((std::size_t) (8.5 * rate));
                shiftDown[c].prepare (rate); shiftUp[c].prepare (rate);
            }
            memLen = (double) mem[0].size();
            fadeStep = 1.0 / (fadeSeconds * rate);
            reset();
        }
        void reset()
        {
            for (int c = 0; c < channels; ++c)
            {
                mem[c].clear(); echo[c].clear(); shiftDown[c].reset(); shiftUp[c].reset();
                sweep[c].reset(); tiltLo[c].reset(); tiltHi[c].reset(); echoTone[c].reset();
                crushHold[c] = 0.0;
            }
            engaged = 0.0; srcRamp = 0.0; padRamp.fill (0.0); free = false; echoLive = 0; written = 0;
            prevHeld.fill (false);
            order = -1;
            seededWith = ~ctl.seed;
        }
        void setControls (const Controls& c) { ctl = c; }

        void process (double* l, double* r, int n)
        {
            if (ctl.seed != seededWith) reseed();
            const double step = rateBeats[(size_t) std::clamp (ctl.rate, 0, 5)] * 60.0 / std::max (20.0, ctl.bpm) * rate;    // a Rate, in samples
            const double depth = std::clamp (ctl.depth, 0.0, 1.0);
            const auto& h = ctl.held;
            bool any = false;
            for (int p = 0; p < padCount; ++p)
            {
                if (h[(size_t) p] && ! prevHeld[(size_t) p]) pressed (p, step);
                any = any || h[(size_t) p];
            }
            prevHeld = h;
            const bool sourceHand = h[repeat] || h[doubleSpeed] || h[halfSpeed] || h[reverse] || h[brake] || h[freeze] || h[shuffle];
            if (free && ! h[repeat] && ! h[doubleSpeed]) loopLen = 0.0;
            const double tiltDb = 6.0 * std::clamp (ctl.tone, -1.0, 1.0);
            if (tiltDb != tiltFor)
            {
                tiltFor = tiltDb;
                for (int c = 0; c < channels; ++c) { tiltLo[c].lowShelf (700.0, -tiltDb, rate); tiltHi[c].highShelf (700.0, tiltDb, rate); }
            }
            const double throwDelay = std::min (step, 8.0 * rate);
            for (int c = 0; c < channels; ++c) echoTone[c].set (6000.0, rate);
            double* io[2] { l, r };
            const int chs = r != nullptr ? 2 : 1;

            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < channels; ++c) mem[c].push (c < chs ? io[c][i] : 0.0);
                ++written;
                // engaged: 0 with nothing held, 1 once something is, 5 ms raised-cosine either way; and the same
                // for the source (the past or the input) and for each pad's own effect, so nothing switches abruptly
                auto ramp = [this] (double v, bool up) { v += up ? fadeStep : -fadeStep; return v < 1e-9 ? 0.0 : (v > 1.0 - 1e-9 ? 1.0 : v); };   // lands on 0 and 1 exactly
                engaged = ramp (engaged, any);
                const double e = 0.5 - 0.5 * std::cos (pi * engaged);
                srcRamp = ramp (srcRamp, sourceHand);
                if (srcRamp == 0.0 && ! sourceHand) free = false;
                const double src = 0.5 - 0.5 * std::cos (pi * srcRamp);
                for (int p = octDown; p < toss; ++p) padRamp[(size_t) p] = ramp (padRamp[(size_t) p], h[(size_t) p]);
                auto amount = [&] (int p) { return 0.5 - 0.5 * std::cos (pi * padRamp[(size_t) p]); };

                // where the source head is (sources of the past: loops, speeds)
                double speed = 1.0;
                if (free)
                {
                    if (h[halfSpeed]) speed *= 0.5;
                    if (h[doubleSpeed]) speed *= 2.0;
                    if (h[reverse]) speed = -speed;
                    if (h[brake]) { brakeSpeed = std::max (0.0, brakeSpeed - 1.0 / (2.0 * step)); speed *= brakeSpeed; }
                    headDelay += 1.0 - speed;
                    if (loopLen > 0.0)
                    {
                        double place = (double) written - headDelay;
                        while (place >= loopFrom + loopLen) place -= loopLen;
                        while (place < loopFrom) place += loopLen;
                        headDelay = (double) written - place;
                    }
                    headDelay = std::clamp (headDelay, 2.0, memLen - 8.0);
                }
                const double sliceLen = 0.25 * 60.0 / std::max (20.0, ctl.bpm) * rate;
                for (int c = 0; c < chs; ++c)
                {
                    const double x = io[c][i];
                    double s = x;
                    if (free)
                    {
                        if (h[shuffle] && order >= 0)
                        {
                            // the bar's sixteenths in the serial's order
                            const double into = (double) (written - shuffleStart);
                            const int k = (int) std::floor (into / sliceLen) % 16;
                            const double inSlice = into - std::floor (into / sliceLen) * sliceLen;
                            const double from = shuffleBase + perm[(size_t) k] * sliceLen + inSlice;
                            s = mem[c].read (std::clamp ((double) written - from, 1.0, memLen - 8.0));
                            const double sp = spliceSeconds * rate;
                            if (inSlice < sp)
                            {
                                const int kp = (k + 15) % 16;
                                const double prevFrom = shuffleBase + perm[(size_t) kp] * sliceLen + sliceLen + inSlice;
                                double a, b;
                                equalPower (inSlice / sp, a, b);
                                s = b * s + a * mem[c].read (std::clamp ((double) written - prevFrom, 1.0, memLen - 8.0));
                            }
                        }
                        else if (h[freeze])
                        {
                            // two grains of the held 60 ms, half a grain apart, each faded in and out (sin^2)
                            const double g = freezeSeconds * rate;
                            const double into = (double) (written - freezeStart);
                            s = 0.0;
                            for (int k = 0; k < 2; ++k)
                            {
                                double ph = into / g + 0.5 * k;
                                ph -= std::floor (ph);
                                const double w = std::sin (pi * ph);
                                s += w * w * mem[c].read (std::clamp ((double) written - (freezeBase + ph * g), 1.0, memLen - 8.0));
                            }
                        }
                        else
                        {
                            s = mem[c].read (headDelay);
                            if (loopLen > 0.0)
                            {
                                const double toEnd = loopFrom + loopLen - ((double) written - headDelay);
                                const double sp = spliceSeconds * rate;
                                if (toEnd < sp)
                                {
                                    double a, b;
                                    equalPower (1.0 - toEnd / sp, a, b);
                                    s = a * s + b * mem[c].read (std::clamp (headDelay + loopLen, 1.0, memLen - 8.0));
                                }
                            }
                            if (h[brake]) s *= std::min (1.0, brakeSpeed / 0.15);
                        }
                    }
                    if (free && src < 1.0) s = x + src * (s - x);
                    // what happens to it (each pad's effect faded in and out over 5 ms)
                    auto apply = [&] (int p, double y) { const double a = amount (p); return a >= 1.0 ? y : s + a * (y - s); };
                    if (padRamp[octDown] > 0.0) s = apply (octDown, shiftDown[c].process (s, 0.5)); else shiftDown[c].ring.push (s);
                    if (padRamp[octUp] > 0.0) s = apply (octUp, shiftUp[c].process (s, 2.0)); else shiftUp[c].ring.push (s);
                    if (padRamp[sweepDown] > 0.0)
                    {
                        const double t = (double) (written - pressedAt[sweepDown]) / (4.0 * step);
                        sweep[c].set (18000.0 * std::pow ((150.0 + 2000.0 * (1.0 - depth)) / 18000.0, std::min (1.0, t)), 0.7 + 3.0 * depth, rate);
                        s = apply (sweepDown, sweep[c].process (s).low);
                    }
                    else if (padRamp[sweepUp] > 0.0)
                    {
                        const double t = (double) (written - pressedAt[sweepUp]) / (4.0 * step);
                        sweep[c].set (30.0 * std::pow ((300.0 + 6000.0 * depth) / 30.0, std::min (1.0, t)), 0.7 + 3.0 * depth, rate);
                        s = apply (sweepUp, sweep[c].process (s).high);
                    }
                    else sweep[c].reset();
                    if (padRamp[pump] > 0.0)
                    {
                        const double ph = std::fmod ((double) (written - pressedAt[pump]), step) / step;
                        s = apply (pump, s * (1.0 - depth * std::exp (-5.0 * ph)));
                    }
                    if (padRamp[chop] > 0.0)
                    {
                        const double ph = std::fmod ((double) (written - pressedAt[chop]), step);
                        const double ramp = 0.002 * rate, half = 0.5 * step;
                        const double g = ph < half ? std::min (1.0, std::min (ph, half - ph) / ramp) : 0.0;
                        s = apply (chop, s * (1.0 - depth * (1.0 - g)));
                    }
                    if (padRamp[crush] > 0.0)
                    {
                        const int hold = 1 + (int) std::lround (15.0 * depth);
                        if ((written % hold) == 0) crushHold[c] = s;
                        const double levels = std::pow (2.0, 15.0 - 12.0 * depth);
                        s = apply (crush, std::round (crushHold[c] * levels) / levels);
                    }
                    if (padRamp[spin] > 0.0)
                    {
                        const double a = twoPi * (double) (written - pressedAt[spin]) / (2.0 * step);
                        const double pan = depth * std::sin (a);
                        s = apply (spin, s * std::sqrt (1.0 + (c == 0 ? -pan : pan)));
                    }
                    if (tiltDb != 0.0) { const double t = tiltHi[c].process (tiltLo[c].process (s)); s = s + e * (t - s); }

                    // Throw: an echo a Rate long, fed only while held
                    double thrown = 0.0;
                    if (echoLive > 0 || h[toss])
                    {
                        thrown = echoTone[c].lowpass (echo[c].read (std::max (2.0, throwDelay)));
                        echo[c].push ((h[toss] ? s : 0.0) + 0.55 * thrown);
                        if (c == 0)
                        {
                            if (h[toss] || std::abs (thrown) > 1e-12) echoLive = (int) (throwDelay * 2.0) + 64;
                            else if (--echoLive == 0) for (auto& eRing : echo) eRing.clear();       // the echoes have died away: silent, exactly
                        }
                    }
                    else echo[c].push (0.0);

                    double wet = e == 0.0 ? x : (e == 1.0 ? s : x + e * (s - x));
                    wet += thrown;
                    io[c][i] = ctl.mix >= 1.0 ? wet : x + ctl.mix * (wet - x);
                }
                lastEngaged = e;
            }
            lastHead = free ? headDelay / rate : 0.0;
            lastLoop = free ? loopLen / rate : 0.0;
            lastStep = step / rate;
        }

        double lastEngaged = 0.0, lastHead = 0.0, lastLoop = 0.0, lastStep = 0.25;
        const std::array<int, 16>& shuffleOrder() const { return perm; }

    private:
        double rate = 48000.0, memLen = 1.0, fadeStep = 0.004, engaged = 0.0, tiltFor = 0.0, srcRamp = 0.0;
        std::array<double, padCount> padRamp {};
        Controls ctl;
        std::array<DelayRing, channels> mem, echo;
        std::array<Shifter, channels> shiftDown, shiftUp;
        std::array<Svf, channels> sweep;
        std::array<Biquad, channels> tiltLo, tiltHi;
        std::array<Pole, channels> echoTone;
        std::array<double, channels> crushHold {};
        std::array<bool, padCount> prevHeld {};
        std::array<std::int64_t, padCount> pressedAt {};
        std::array<int, 16> perm {};
        bool free = false;
        double headDelay = 0.0, loopFrom = 0.0, loopLen = 0.0, brakeSpeed = 1.0, freezeBase = 0.0, shuffleBase = 0.0;
        std::int64_t written = 0, freezeStart = 0, shuffleStart = 0;
        int echoLive = 0, order = -1;
        std::uint64_t seededWith = 0;

        void reseed()
        {
            seededWith = ctl.seed;
            for (int k = 0; k < 16; ++k) perm[(size_t) k] = k;
            std::uint64_t s = hash (ctl.seed, 21);
            for (int k = 15; k > 0; --k) std::swap (perm[(size_t) k], perm[(size_t) (splitmix (s) % (std::uint64_t) (k + 1))]);   // Fisher-Yates
            order = 0;
        }

        void pressed (int p, double step)
        {
            pressedAt[(size_t) p] = written;
            const bool source = p == repeat || p == doubleSpeed || p == halfSpeed || p == reverse || p == brake || p == freeze || p == shuffle;
            if (! source) return;
            if (! free) { free = true; headDelay = 1.0; loopLen = 0.0; brakeSpeed = 1.0; }
            if (p == repeat || p == doubleSpeed)
            {
                loopLen = std::min (step, memLen - 64.0);
                loopFrom = (double) written - headDelay - loopLen;
            }
            if (p == brake) brakeSpeed = 1.0;
            if (p == freeze) { freezeStart = written; freezeBase = (double) written - freezeSeconds * rate; }
            if (p == shuffle)
            {
                const double bar = 4.0 * 60.0 / std::max (20.0, ctl.bpm) * rate;
                shuffleStart = written;
                shuffleBase = (double) written - std::min (bar, memLen - 64.0);
            }
        }
    };
}

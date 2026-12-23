#pragma once
/*  Permeance (Tonkori Miniatures, Build 64): a tape machine whose reels you hold. The DSP, in 64-bit float, no JUCE.

    The record side: Level is how hard the tape is hit (a tanh, the magnetisation's saturation, with the small-signal
    gain kept at one), and the tape's hiss is written onto the tape with the signal, so it slows, stops and reverses
    with it. The tape is a ring of doubles, 8 s or more long.

    The heads' response is written with the signal (so the sound is the same whether a hand has moved the tape or
    not): the head bump, the top-end loss and drop-outs, described below.

    The play side reads the tape a fixed 1.5 ms behind the record head (the latency reported), moved by wow and
    flutter: the tape's speed is 1 + W cos(2 pi fw t) + F cos(2 pi ff t), with W = 0.02 % + 0.28 % x Wear^2 at
    fw = 0.55 Hz (the serial sets fw within 5 %) and F = 0.015 % + 0.12 % x Wear^2 at ff = 7.3 Hz: an unweighted RMS
    of sqrt (W^2 + F^2) / sqrt 2 (0.018 % new, 0.071 % at half Wear, 0.233 % tired). Then the heads:
    - the head bump, +3 dB at 2.5 Hz per cm/s of Speed (95 Hz at 38.1, 48 at 19.05, 24 at 9.53, 12 at 4.76; the serial
      sets it within 5 %), the bass below it falling away;
    - the top-end loss: a lowpass at 16 kHz x (Speed / 19.05)^0.7, lower as Wear rises (to half at full Wear);
    - azimuth: the two tracks read a little apart in time, 2 mm x tan (azimuth error) / speed (the serial sets the
      error within 4 arc-minutes);
    - drop-outs, more of them as Wear rises past a third, and hiss in proportion to Wear, to -48 dBFS fully worn
      (none on a new machine, so silence in is silence out).
    Speed runs from 4.76 to 38.1 cm/s; the machine records and plays at the same speed, so it does not change the pitch.

    The hands move the tape itself:
    - Brake: the reels coast to a stop in 0.8 s (the tape slowing evenly, as friction against inertia does), and spin
      back up in 0.25 s when you let go. The heads' output falls with the tape's speed below a fifth of it.
    - Reverse: the tape runs backwards from where it was, at its speed.
    - Half: the tape runs at half speed: one octave down, exactly.
    - Loop: the last stretch (Loop Length, under the lid) plays round and round, its splice crossfaded over 5 ms.
    - Drag a reel to scrub: the tape moves as fast as you turn it.
    Holding any of them sets the play head free of the record head; letting go of all of them, it rejoins it over
    20 ms (after the spin-up, for Brake). The output is then what it would have been had nothing been held.

    Where it stops being a simulation: the saturation has no memory (no hysteresis loop), the head bump is one
    resonance, and the reels' inertia is a constant deceleration. */

#include "MiniatureCore.h"

namespace tonkori::fx::permeance
{
    using namespace tonkori::fx::mini;

    constexpr double minSpeed = 4.76, maxSpeed = 38.1;          // cm/s
    constexpr double brakeSeconds = 0.8, spinUpSeconds = 0.25, rejoinSeconds = 0.02, spliceSeconds = 0.005;
    constexpr double wowHz = 0.55, flutterHz = 7.3;
    inline double wowPeak (double wear)     { return 0.0002 + 0.0028 * wear * wear; }     // fraction of speed
    inline double flutterPeak (double wear) { return 0.00015 + 0.0012 * wear * wear; }
    /** The unweighted RMS wow and flutter stated for a Wear (0..1), as a fraction of speed. */
    inline double wowFlutterRms (double wear) { return std::sqrt (wowPeak (wear) * wowPeak (wear) + flutterPeak (wear) * flutterPeak (wear)) / std::sqrt (2.0); }
    inline double headBumpHz (double speed) { return 2.5 * speed; }
    inline double topEndHz (double speed, double wear) { return 16000.0 * std::pow (speed / 19.05, 0.7) * (1.0 - 0.5 * wear); }
    /** The hiss's level: none on a new machine, rising in proportion to Wear to -48 dBFS (RMS) fully worn. */
    inline double hissLevel (double wear) { return std::pow (10.0, -48.0 / 20.0) * std::clamp (wear, 0.0, 1.0); }
    inline double hissDb (double wear) { return wear <= 0.0 ? -999.0 : 20.0 * std::log10 (hissLevel (wear)); }

    struct Controls
    {
        double speed = 19.05;      // cm/s
        double wear = 0.0;         // 0..1
        double levelDb = 0.0;      // how hard the tape is hit
        double mix = 1.0;
        bool brake = false, reverse = false, half = false, loop = false;
        bool scrubbing = false;
        double scrub = 0.0;        // the tape's speed under a hand on a reel (1 = playing speed)
        double loopSeconds = 1.0;
        double wowRate = wowHz, bumpScale = 1.0, azimuthArcmin = 0.0;   // the serial's tolerances
        std::uint64_t seed = 1;
    };

    class Engine
    {
    public:
        static constexpr int channels = 2;

        int latency() const { return lat; }

        void prepare (double r)
        {
            rate = r;
            lat = (int) std::ceil (0.0015 * rate) + 8;
            for (int c = 0; c < channels; ++c) { tape[c].prepare ((std::size_t) (8.5 * rate)); dry[c].prepare ((std::size_t) lat + 8); }
            ringLen = (double) tape[0].size();
            reset();
        }

        void reset()
        {
            for (int c = 0; c < channels; ++c)
            {
                tape[c].clear(); dry[c].clear();
                bump[c].reset(); lowCut[c].reset(); top[c].reset();
            }
            wowPh = flutPh = 0.0;
            free = false; braked = false; rejoin.to (0.0, 0);
            speedNow = 1.0; written = 0;
            seededWith = ~ctl.seed;
            filtersFor = -1.0;
            dropGain = 1.0; dropLeft = 0;
        }

        void setControls (const Controls& c) { ctl = c; }

        void process (double* l, double* r, int n)
        {
            if (ctl.seed != seededWith) reseed();
            const double wear = std::clamp (ctl.wear, 0.0, 1.0);
            const double fkey = ctl.speed * 1000.0 + wear + ctl.bumpScale * 1.0e-3;
            if (fkey != filtersFor)
            {
                filtersFor = fkey;
                const double hb = headBumpHz (ctl.speed) * ctl.bumpScale;
                for (int c = 0; c < channels; ++c)
                {
                    bump[c].bell (hb, 1.4, 3.0, rate);
                    lowCut[c].set (hb * 0.35, 0.6, rate);
                    top[c].lowpass (std::min (topEndHz (ctl.speed, wear), 0.45 * rate), 0.7071, rate);
                }
            }
            const double W = wowPeak (wear), F = flutterPeak (wear);
            const double dWow = twoPi * ctl.wowRate / rate, dFlut = twoPi * flutterHz / rate;
            const double drive = std::pow (10.0, ctl.levelDb / 20.0) * 0.5;
            const double hiss = hissLevel (wear);
            // the two tracks read apart by 2 mm x tan (azimuth) / speed
            const double az = 0.002 * std::tan (ctl.azimuthArcmin / 60.0 * pi / 180.0) / (ctl.speed * 0.01) * rate;
            const bool anyHand = ctl.brake || ctl.reverse || ctl.half || ctl.loop || ctl.scrubbing;
            double* io[2] { l, r };
            const int chs = r != nullptr ? 2 : 1;

            for (int i = 0; i < n; ++i)
            {
                // drop-outs (Wear past a third): spots on the tape, written with the signal
                if (dropLeft > 0) { if (--dropLeft == 0) dropGain = 1.0; }
                else if (wear > 0.33 && noise.next() < (wear - 0.33) * 3.0 / rate)
                {
                    dropLeft = (int) ((0.01 + 0.05 * noise.next()) * rate);
                    dropGain = std::pow (10.0, -(6.0 + 14.0 * noise.next()) / 20.0);
                }
                // record: the input hit as hard as Level says, the hiss, the heads' response, onto the tape
                for (int c = 0; c < channels; ++c)
                {
                    const double x = c < chs ? io[c][i] : 0.0;
                    dry[c].push (x);
                    const double m = std::tanh (drive * x) / drive + hiss * noise.gauss();
                    tape[c].push (top[c].process (lowCut[c].process (bump[c].processBell (m)).high) * dropGain);
                }
                ++written;

                // the tape's wow and flutter: an offset of the play head whose rate of change is the speed's deviation
                wowPh += dWow; if (wowPh > twoPi) wowPh -= twoPi;
                flutPh += dFlut; if (flutPh > twoPi) flutPh -= twoPi;
                const double wobble = W * rate / (twoPi * ctl.wowRate) * std::sin (wowPh + wowPhase0) + F * rate / (twoPi * flutterHz) * std::sin (flutPh + flutPhase0);
                const double wobbleSpeed = W * std::cos (wowPh + wowPhase0) + F * std::cos (flutPh + flutPhase0);
                const double nominalDelay = (double) lat - wobble;

                // the hands: a play head set free of the record head
                if (anyHand)
                {
                    if (! free) { free = true; headDelay = nominalDelay; speedNow = 1.0; loopFrom = -1.0; }
                    if (rejoin.v > 0.0 && rejoin.goal > 0.0) rejoin.to (0.0, (int) (rejoinSeconds * rate));   // held again while rejoining
                }
                double rj = 0.0;
                if (free)
                {
                    double target = ctl.half ? 0.5 : 1.0;
                    if (ctl.reverse) target = -target;
                    if (ctl.scrubbing) { speedNow = ctl.scrub; braked = false; }
                    else if (ctl.brake)
                    {
                        // coasting down: the speed falls evenly, to a stop in brakeSeconds from full speed
                        const double mag = std::max (0.0, std::abs (speedNow) - 1.0 / (brakeSeconds * rate));
                        speedNow = speedNow < 0.0 ? -mag : mag;
                        braked = true;
                    }
                    else if (braked)
                    {
                        // spinning back up toward the target, evenly, full speed in spinUpSeconds
                        const double step = 1.0 / (spinUpSeconds * rate);
                        speedNow += std::clamp (target - speedNow, -step, step);
                        if (speedNow == target) braked = false;
                    }
                    else speedNow = target;

                    headDelay += 1.0 - speedNow * (1.0 + wobbleSpeed);
                    if (ctl.loop)
                    {
                        const double len = std::clamp (ctl.loopSeconds, 0.05, 4.0) * rate;
                        if (loopFrom < 0.0) { loopFrom = (double) written - headDelay - len; loopLen = len; }
                        double place = (double) written - headDelay;
                        while (place >= loopFrom + loopLen) place -= loopLen;
                        while (place < loopFrom) place += loopLen;
                        headDelay = (double) written - place;
                    }
                    else loopFrom = -1.0;
                    headDelay = std::clamp (headDelay, 2.0, ringLen - 16.0);

                    // let go of everything (and spun back up): rejoin the record head over 20 ms
                    if (! anyHand && ! braked && rejoin.goal == 0.0) rejoin.to (1.0, (int) (rejoinSeconds * rate));
                    rj = rejoin.next();
                    if (rj >= 1.0 && ! rejoin.moving()) { free = false; rejoin.to (0.0, 0); speedNow = 1.0; rj = 0.0; }
                }
                const double outGain = std::min (1.0, std::abs (speedNow) / 0.2);   // the heads' output falls with a slow tape

                for (int c = 0; c < chs; ++c)
                {
                    const double azd = (c == 0 ? -0.5 : 0.5) * az;
                    double y = tape[c].read (std::max (1.0, nominalDelay + azd));
                    if (free)
                    {
                        double h = tape[c].read (std::clamp (headDelay + azd, 1.0, ringLen - 8.0));
                        if (loopFrom >= 0.0)
                        {
                            // the splice: within 5 ms of the loop's end, fade toward the same place a loop earlier
                            const double toEnd = loopFrom + loopLen - ((double) written - headDelay);
                            const double sp = spliceSeconds * rate;
                            if (toEnd < sp)
                            {
                                const double other = tape[c].read (std::clamp (headDelay + azd + loopLen, 1.0, ringLen - 8.0));
                                double a, b;
                                equalPower (1.0 - toEnd / sp, a, b);
                                h = a * h + b * other;
                            }
                        }
                        y = rj * y + (1.0 - rj) * h * outGain;
                    }
                    const double d = dry[c].tap ((std::uint32_t) lat);
                    io[c][i] = d + ctl.mix * (y - d);
                }
                lastSpeed = free ? speedNow * (1.0 - rj) + rj : 1.0;
                lastWobble = wobbleSpeed;
                lastActivity = free ? 1.0 - rj : 0.0;
            }
        }

        double lastSpeed = 1.0, lastWobble = 0.0, lastActivity = 0.0;
        bool isFree() const { return free; }

    private:
        double rate = 48000.0, ringLen = 1.0;
        int lat = 80;
        Controls ctl;
        std::array<DelayRing, channels> tape, dry;
        std::array<Svf, channels> bump, lowCut;
        std::array<Biquad, channels> top;
        double wowPh = 0, flutPh = 0, wowPhase0 = 0, flutPhase0 = 0;
        bool free = false, braked = false;
        double headDelay = 0, speedNow = 1.0, loopFrom = -1.0, loopLen = 1.0;
        Ramp rejoin;
        Rng noise;
        std::uint64_t seededWith = 0;
        double filtersFor = -1.0, dropGain = 1.0;
        int dropLeft = 0;
        std::int64_t written = 0;

        void reseed()
        {
            seededWith = ctl.seed;
            noise.seed (hash (ctl.seed, 11));
            wowPhase0 = twoPi * unit (hash (ctl.seed, 12));
            flutPhase0 = twoPi * unit (hash (ctl.seed, 13));
        }
    };
}

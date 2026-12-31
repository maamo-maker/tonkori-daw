#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

/*  Mesonych's sound (64-bit throughout): a colossal squid, as a sub bass. One note at a time, played from the keys. Standard C++
    only, no JUCE, no graphics-card code, and no one's circuit or samples: a ladder of four one-pole low-passes with a
    saturating pair in each, solved without a delay in its loop, from the published equations.

    The parts, in the order the sound is made:

      the mantle    The sub: a pure sine, at the note or one or two octaves under it. It goes round the filter, so whatever the
                    filter does the bottom stays. It leads: the first voice's wave is locked to it, so the two never cancel.
      the hooks     Harmonics 2 to 7 of the sub, each made as a sine of its own, so nothing folds back. Small speakers play them,
                    and the ear hears the note under them. Each turns slowly against the sub, as the hooks on the animal's
                    tentacles swivel: the colour moves, the level of the sub does not.
      the fins      Two voices side by side: triangle, saw, square, narrow pulse and all between. The second lies some cents
                    beside the first, or a fifth or an octave away. Each drifts a little by itself.
      the beak      Drive: how hard they press into the filter.
      the eyes      The filter: 24 dB an octave, from 16 Hz to 18 kHz. Its resonance goes on into a tone of its own, in tune with the
                    keys when Track is full.
      the arms      On each note they reach out and draw back: the filter opens, by up to six octaves, and closes.
      the funnel    Attack, decay, sustain and release, each a charge or a discharge, as a capacitor's.

    Voices and filter run at 176 kHz or more, and come down through two half-band filters. Tested by group 278. */

namespace tonkori::fx::mesonych
{
    inline constexpr double pi = 3.14159265358979323846;

    struct Controls
    {
        double octave = -12.0;                      // semitones the keys are moved by
        double wave = 0.5;                          // 0 triangle, 0.5 saw, 0.75 square, 1 a narrow pulse
        double voices = 1.0;                        // how much of the two voices goes into the filter
        double second = 0.7, interval = 0.0, detune = 8.0, drift = 0.2;        // the other voice: level, semitones, cents; how far both drift
        double sub = 0.7; int under = 1;            // the sub's level; how many octaves under the note
        double hooks = 0.2;
        double drive = 0.35, cutoff = 320.0, resonance = 0.25, track = 0.5, reach = 0.45, fallMs = 350.0;
        double attackMs = 3.0, decayMs = 800.0, sustain = 0.8, releaseMs = 120.0;
        double glideMs = 0.0, touch = 0.5; bool strikes = false;                // strikes: every note begins anew, not only one after a rest
    };

    /** What it is doing, for its window and its test. */
    struct State { double level = 0.0, reach = 0.0, cutoff = 320.0, note = 36.0, subHz = 0.0; int strikes = 0; bool held = false; std::array<double, 6> turned {}; };

    //==============================================================================
    /** Half the rate: two chains of all-passes side by side, which add up below a quarter of the rate and cancel above it
        (an elliptic half-band filter; Valenzuela and Constantinides, 1983). */
    template <int count>
    struct Half
    {
        std::array<double, (size_t) count> a {}, x {}, y {};
        /** `edge`: how much of the rate lies between the end of what passes and a quarter of the rate. */
        void design (double edge)
        {
            const double t = std::tan ((1.0 - 2.0 * edge) * pi / 4.0), k = t * t, root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e, q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4))); const int order = 2 * count + 1;
            for (int c = 1; c <= count; ++c)
            {
                double up = 0.0, down = 0.5; for (int i = 0; i < 12; ++i) up += std::pow (q, i * (i + 1.0)) * std::sin ((2 * i + 1) * c * pi / order) * (i % 2 ? -1.0 : 1.0); for (int i = 1; i < 12; ++i) down += std::pow (q, (double) i * i) * std::cos (2.0 * i * c * pi / order) * (i % 2 ? -1.0 : 1.0);
                const double w = up * std::pow (q, 0.25) / down, w2 = w * w, r = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2); a[(size_t) (c - 1)] = (1.0 - r) / (1.0 + r);
            }
        }
        void clear() noexcept { x.fill (0.0); y.fill (0.0); }
        /** Two samples in, the older first; one out. */
        double operator() (double older, double newer) noexcept
        {
            double p[2] { newer, older };
            for (size_t i = 0; i < (size_t) count; ++i) { double& v = p[i & 1]; const double out = x[i] + a[i] * (v - y[i]); x[i] = v; y[i] = out; v = out; }
            return 0.5 * (p[0] + p[1]);
        }
    };

    /** How a transistor pair bends what passes: the hyperbolic tangent, as a fraction: within a part in a million up to 3, and
        flat from where it reaches 1. */
    inline double bent (double x) noexcept
    {
        constexpr double top = 4.971786858527592; if (x > top || x < -top) return x > 0 ? 1.0 : -1.0;
        const double s = x * x; return x * (135135.0 + s * (17325.0 + s * (378.0 + s))) / (135135.0 + s * (62370.0 + s * (3150.0 + 28.0 * s)));
    }

    /** The ladder: four low-passes in a row, each charged through a saturating pair, the last fed back to the first. Every
        sample is solved for all four at once (Newton), so the loop has no delay and the resonance stays in tune. */
    struct Ladder
    {
        double s[4] {}, v[4] {};
        void clear() noexcept { for (int i = 0; i < 4; ++i) s[i] = v[i] = 0.0; }
        double operator() (double in, double g, double k) noexcept
        {
            double t[4], d[4];
            for (int round = 0; round < 6; ++round)
            {
                const double u = bent (in - k * v[3]), du = 1.0 - u * u; for (int i = 0; i < 4; ++i) { t[i] = bent (v[i]); d[i] = 1.0 - t[i] * t[i]; }
                // each one's step is a + b times the last one's
                double a = 0.0, b = 0.0, as[4], bs[4];
                for (int i = 0; i < 4; ++i)
                {
                    const double off = v[i] - s[i] - g * ((i == 0 ? u : t[i - 1]) - t[i]), over = 1.0 / (1.0 + g * d[i]);
                    if (i == 0) { a = -off * over; b = -g * k * du * over; } else { a = (g * d[i - 1] * a - off) * over; b = g * d[i - 1] * b * over; }
                    as[i] = a; bs[i] = b;
                }
                const double last = a / (1.0 - b); double most = 0.0;
                for (int i = 0; i < 4; ++i) { const double step = std::clamp (as[i] + bs[i] * last, -2.0, 2.0); v[i] += step; most = std::max (most, std::abs (step)); }
                if (most < 1.0e-9) break;
            }
            for (int i = 0; i < 4; ++i) s[i] = 2.0 * v[i] - s[i];
            return v[3];
        }
    };

    //==============================================================================
    class Engine
    {
    public:
        static constexpr int slice = 4;             // samples between two looks at the controls

        void prepare (double sampleRate)
        {
            rate = sampleRate; over = rate > 150000.0 ? 1 : (rate > 75000.0 ? 2 : 4); fast = rate * over; first.design (0.12); second.design (0.021); vcaBy = 1.0 - std::exp (-1.0 / (0.0003 * rate));
            reset();
        }
        void reset() noexcept
        {
            keys = 0; pedal = false; bend = wheel = 0.0; stage = Stage::rest; level = vca = arms = 0.0; note = target = 36.0; gain = 1.0; armsGain = 1.0; phase = other = 0.0; ladder.clear(); first.clear(); second.clear();
            at = 0; strikes = 0; fresh = true; seed = 0x9E3779B97F4A7C15ull; wander[0] = wander[1] = goes[0] = goes[1] = 0.0; for (int i = 0; i < 6; ++i) turned[(size_t) i] = 0.0; gNow = 0.0; mainNow = subNow = 0.0; hzNow = 0.0; last = 0.0;
        }
        void set (const Controls& to) noexcept { c = to; }

        // ---- the keys
        void press (int key, double velocity) noexcept
        {
            const bool wasHeld = keys > 0; take (key, false);
            if (keys == (int) held.size()) { for (int i = 1; i < keys; ++i) held[(size_t) i - 1] = held[(size_t) i]; --keys; }
            held[(size_t) keys++] = { key, true, velocity }; target = key;
            const bool sounds = level > 1.0e-4 && stage != Stage::rest;
            if (! sounds) { note = target; phase = other = 0.0; ladder.clear(); }                    // after silence each note begins alike
            if (c.strikes || ! wasHeld || ! sounds) { stage = Stage::attack; armsUp = true; ++strikes; struck = velocity; }
        }
        void lift (int key) noexcept
        {
            if (pedal) { for (int i = 0; i < keys; ++i) if (held[(size_t) i].key == key) held[(size_t) i].down = false; return; }
            take (key, true);
        }
        void setPedal (bool down) noexcept
        {
            pedal = down; if (down) return;
            int w = 0; for (int i = 0; i < keys; ++i) if (held[(size_t) i].down) held[(size_t) w++] = held[(size_t) i];
            keys = w; follow();
        }
        void setBend (double semitones) noexcept { bend = semitones; }
        void setWheel (double amount) noexcept { wheel = amount; }                 // opens the filter, by up to four octaves
        void liftAll() noexcept { keys = 0; pedal = false; follow(); }
        void silence() noexcept { liftAll(); if (stage != Stage::rest) stage = Stage::quick; }

        /** Adds nothing: fills out with n samples. */
        void process (double* out, int n) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                if (at == 0) look();
                at = (at + 1) % slice;
                out[i] = sample();
            }
        }
        State state() const noexcept { State s; s.level = level; s.reach = arms; s.cutoff = cutNow; s.note = note; s.subHz = hzNow; s.strikes = strikes; s.held = keys > 0; s.turned = turned; return s; }
        bool sounding() const noexcept { return stage != Stage::rest; }

    private:
        enum class Stage { rest, attack, decay, release, quick };
        struct Key { int key = 0; bool down = false; double velocity = 1.0; };
        double rate = 48000.0, fast = 192000.0; int over = 4; Controls c;
        std::array<Key, 32> held {}; int keys = 0; bool pedal = false; double bend = 0.0, wheel = 0.0;
        Stage stage = Stage::rest; bool armsUp = false, fresh = true; double level = 0.0, arms = 0.0, struck = 1.0, note = 36.0, target = 36.0, gain = 1.0, armsGain = 1.0; int strikes = 0, at = 0;
        double phase = 0.0, other = 0.0; Ladder ladder; Half<5> first; Half<12> second; std::uint64_t seed = 1; double wander[2] {}, goes[2] {}; std::array<double, 6> turned {};
        // what moves, where it is and by how much each fast sample
        double gNow = 0.0, gStep = 0.0, mainNow = 0.0, mainStep = 0.0, subNow = 0.0, subStep = 0.0, hzNow = 0.0, cutNow = 320.0, last = 0.0;
        double subInc = 0.0, inc1 = 0.0, inc2 = 0.0, times = 2.0, k = 0.0, press_ = 1.0, post = 1.0, secondNow = 0.0, waveNow = 0.5, hooksNow = 0.0, kStep = 0.0, pressStep = 0.0, secondStep = 0.0; std::array<double, 6> hook {}, hookStep {};
        double attackBy = 0.0, decayBy = 0.0, releaseBy = 0.0, quickBy = 0.0, cutLog = 8.3, sustainNow = 0.8, voicesNow = 1.0, vca = 0.0, vcaBy = 1.0;

        double random() noexcept { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (double) (seed >> 11) * 0x1.0p-53; }
        void take (int key, bool thenFollow) noexcept
        {
            int w = 0; bool top = false; for (int i = 0; i < keys; ++i) { if (held[(size_t) i].key != key) held[(size_t) w++] = held[(size_t) i]; else top = i == keys - 1; }
            keys = w; if (thenFollow && (top || keys == 0)) follow();
        }
        /** Back to the key still held, or let go. */
        void follow() noexcept { if (keys > 0) target = held[(size_t) keys - 1].key; else if (stage == Stage::attack || stage == Stage::decay) stage = Stage::release; }
        double share (double ms) const noexcept { return 1.0 - std::exp (-(double) slice / (std::max (0.01, ms) * 0.001 * rate)); }

        /** Every four samples: where everything is going until the next look. */
        void look() noexcept
        {
            const double soft = fresh ? 1.0 : share (6.0);
            // the pitch: it glides in semitones, and is there (within a hundredth) in the time asked (without a glide, in 5 ms:
            // too short to hear, and long enough that the sub does not tick)
            note += (target - note) * share (std::max (5.0, c.glideMs) / 4.6); if (std::abs (target - note) < 1.0e-6) note = target;
            for (int i = 0; i < 2; ++i) { if (random() < slice / (rate * 0.35)) goes[i] = 2.0 * random() - 1.0; wander[i] += (goes[i] - wander[i]) * share (450.0); }
            const double base = note + c.octave + bend, hz1 = 440.0 * std::exp2 ((base - 69.0 + wander[0] * c.drift * 0.12) / 12.0), hz2 = 440.0 * std::exp2 ((base - 69.0 + c.interval + c.detune * 0.01 + wander[1] * c.drift * 0.12) / 12.0);
            times = (double) (1 << std::clamp (c.under, 0, 2)); const double sub = hz1 / times; hzNow = sub; subInc = sub / fast; inc1 = hz1 / fast; inc2 = hz2 / fast;

            // the arms: out at once, and back
            const double velocity = std::clamp (struck, 0.0, 1.0); gain += ((1.0 - c.touch) + c.touch * velocity * velocity - gain) * (fresh || level < 1.0e-4 ? 1.0 : share (3.0)); armsGain = (1.0 - c.touch) + c.touch * velocity;
            if (armsUp) { arms += (1.25 - arms) * share (std::max (1.0, c.attackMs) / 1.61); if (arms >= 1.0) { arms = 1.0; armsUp = false; } } else arms -= arms * share (c.fallMs / 4.6);

            // the filter
            const double open = std::log2 (std::clamp (c.cutoff, 16.0, 18000.0)); cutLog += (open - cutLog) * soft;
            cutNow = std::clamp (std::exp2 (cutLog + 6.0 * c.reach * arms * armsGain + 4.0 * wheel + c.track * (base - 36.0) / 12.0), 8.0, std::min (0.40 * fast, 24000.0));
            // (sounding by itself, a ladder is a little flat, for its pairs charge it more slowly: made up for)
            const double own = std::exp2 (34.0 / 1200.0 * std::clamp ((k - 4.0) / 0.35, 0.0, 1.2));
            const double g = std::tan (pi * std::min (0.45, cutNow * own / fast)); auto ramp = [&] (double& now, double& step, double to) { if (fresh) now = to; step = (to - now) / (slice * over); };
            ramp (gNow, gStep, g);
            const double res = 4.35 * c.resonance; kStep = fresh ? (k = res, 0.0) : ((k + (res - k) * soft) - k) / (slice * over);
            const double pressing = 0.6 * std::pow (14.0, c.drive); pressStep = fresh ? (press_ = pressing, 0.0) : (pressing - press_) * soft / (slice * over);
            secondStep = fresh ? (secondNow = c.second, 0.0) : (c.second - secondNow) * soft / (slice * over); waveNow += (c.wave - waveNow) * soft;
            post = std::sqrt (1.0 + 0.7 * press_ * press_) / press_;

            // the hooks: each harmonic's strength, and how it has turned
            hooksNow += (c.hooks - hooksNow) * soft; static constexpr double speed[6] { 0.11, -0.17, 0.07, -0.23, 0.29, -0.13 };
            for (int i = 0; i < 6; ++i)
            {
                turned[(size_t) i] += speed[i] * slice / rate; turned[(size_t) i] -= std::floor (turned[(size_t) i]); const double hz = sub * (i + 2), fits = std::clamp ((0.45 * rate - hz) / (0.05 * rate), 0.0, 1.0);
                ramp (hook[(size_t) i], hookStep[(size_t) i], hooksNow * fits * 0.9 * std::pow (i + 2.0, -1.0 + 0.5 * hooksNow)); hookStep[(size_t) i] *= over;       // (these go by whole samples)
            }
            voicesNow += (c.voices - voicesNow) * soft; ramp (mainNow, mainStep, 0.26); ramp (subNow, subStep, fresh ? 0.38 * c.sub : subNow + (0.38 * c.sub - subNow) * soft); mainStep *= over; subStep *= over;

            // charge and discharge
            attackBy = 1.0 - std::exp (-1.0 / (std::max (0.3, c.attackMs) * 0.001 * rate / 1.61)); decayBy = 1.0 - std::exp (-1.0 / (std::max (1.0, c.decayMs) * 0.001 * rate / 4.6)); releaseBy = 1.0 - std::exp (-1.0 / (std::max (3.0, c.releaseMs) * 0.001 * rate / 6.9)); quickBy = 1.0 - std::exp (-1.0 / (0.002 * rate));
            sustainNow = c.sustain; fresh = false;
        }

        static double blep (double t, double dt) noexcept { if (t < dt) { const double u = t / dt; return u + u - u * u - 1.0; } if (t > 1.0 - dt) { const double u = (t - 1.0) / dt; return u * u + u + u + 1.0; } return 0.0; }
        /** A voice's wave at a place in its round. All of them begin upward from nothing, as a sine does. */
        static double shape (double t, double dt, double w) noexcept
        {
            auto saw = [&] { return 1.0 - 2.0 * t + blep (t, dt); };
            if (w < 0.5) { const double tri = t < 0.25 ? 4.0 * t : (t < 0.75 ? 2.0 - 4.0 * t : 4.0 * t - 4.0), q = 2.0 * w; return q <= 0.0 ? tri : tri + (saw() - tri) * q; }
            const double q = std::min (1.0, (w - 0.5) * 4.0), wide = 0.5 - 0.40 * std::max (0.0, (w - 0.75) * 4.0); double other_ = t - wide; if (other_ < 0.0) other_ += 1.0;
            const double pulse = 0.85 * ((t < wide ? 1.0 : -1.0) + blep (t, dt) - blep (other_, dt) - (2.0 * wide - 1.0)); return q >= 1.0 ? pulse : saw() + (pulse - saw()) * q;
        }
        double sample() noexcept
        {
            switch (stage)
            {
                case Stage::attack:  level += (1.25 - level) * attackBy; if (level >= 1.0) { level = 1.0; stage = Stage::decay; } break;
                case Stage::decay:   level += (sustainNow - level) * decayBy; break;
                case Stage::release: level -= level * releaseBy; if (level < 1.0e-7) { level = vca = 0.0; stage = Stage::rest; } break;
                case Stage::quick:   level -= level * quickBy; if (level < 1.0e-7) { level = vca = 0.0; stage = Stage::rest; } break;
                case Stage::rest:    break;
            }
            if (stage == Stage::rest) { for (int i = 0; i < over; ++i) advance(); mainNow += mainStep; subNow += subStep; for (size_t i = 0; i < 6; ++i) hook[i] += hookStep[i]; first.clear(); second.clear(); ladder.clear(); return 0.0; }
            vca += (level - vca) * vcaBy;                       // (no corner in how loud it is: each change begins gently)
            // the sub and its hooks: sines, so they need no more than the rate itself
            double low = std::sin (2.0 * pi * phase) * subNow; for (size_t i = 0; i < 6; ++i) { if (hook[i] > 0.0) low += subNow * hook[i] * std::sin (2.0 * pi * ((double) (i + 2) * phase + turned[i])); hook[i] += hookStep[i]; }
            double y[4] {};
            for (int i = 0; i < over; ++i)
            {
                double t1 = phase * times; t1 -= std::floor (t1);
                const double mix = shape (t1, inc1, waveNow) + secondNow * shape (other, inc2, waveNow);
                y[i] = ladder (mix * voicesNow * 0.7 * press_ * (1.0 + 0.45 * k), gNow, k) * post; advance();
            }
            double main = y[0];
            if (over == 4) { const double p = first (y[0], y[1]), q = first (y[2], y[3]); main = second (p, q); } else if (over == 2) main = second (y[0], y[1]);
            const double out = (main * mainNow + low) * vca * gain; mainNow += mainStep; subNow += subStep; return out;
        }
        void advance() noexcept { phase += subInc; if (phase >= 1.0) phase -= 1.0; other += inc2; if (other >= 1.0) other -= 1.0; gNow += gStep; k += kStep; press_ += pressStep; secondNow += secondStep; }
    };
}

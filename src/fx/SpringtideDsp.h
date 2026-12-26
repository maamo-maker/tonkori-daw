#pragma once
/*  Springtide (Tonkori Miniatures, Build 64): a spring tank you can kick. The DSP, in 64-bit float, with no JUCE.

    One to three springs, after Parker and Valimaki's parametric spring reverberation (2010): a wave runs along a
    spring and back, and comes out each round trip; on the way, low frequencies travel slower than high ones (a
    spring's dispersion), so each echo is a chirp, the highs first, and each round trip spreads it further: the k-th
    echo's chirp is k times as long as the first's.
    - Each spring is a loop: a delay, a cascade of 40 stretched first-order allpasses (z^-K for z^-1, K = rate / 9.6
      kHz rounded) that carry the dispersion below about 4.8 kHz, a gentle damping lowpass, and the loop's gain.
    - The round trip at low frequency (measured at 200 Hz, where the delay is set) is 2L / v: L the spring's length
      (0.18, 0.23 and 0.28 m; the serial sets each within 3 %), v the wave's speed, 9 to 14 m/s as Tension rises.
      The allpasses' own delay is taken out of the loop's delay line, so the spacing is the stated one.
    - Tension also sets how long the tank rings: the time to fall 60 dB at 200 Hz is 1.2 s + 3.3 s x Tension (the
      loop's gain is set from it each round trip); higher frequencies go round faster and are damped, so they die
      sooner, as on a real tank. And it sets how much the spring disperses (the allpass coefficient, -0.55 to -0.75).
    - Tension moved while the tank rings (or Exact, or a new serial, which change the lengths): the springs are tightened
      or slackened over about an eighth of a second, as a hand would, and what is in them bends in pitch on the way.
      (Until Build 79 the round trip, the dispersion and the gain all changed in one sample, in the middle of the wave:
      a click as loud as the music.) The allpasses are in their power-normalized form, which keeps the wave's energy
      whatever their coefficient does.
    - Drive is the input transducer pushed into saturation (a tanh, up to +24 dB into it, its small-signal gain kept).
    - The tank's output transducer passes 60 Hz to 4.8 kHz. Spring 1 sits in the middle, 2 to the left and 3 to
      the right.
    - Kick, held, jolts the tank: a thump and a rattle every 90 to 150 ms while you hold it (the same each time),
      heard at once through the tank's frame and then down the springs. Let go and the jolts stop; what they set
      ringing rings out.

    Where it stops being a simulation: one dispersion section (the low chirp; no high chirp above the transition
    frequency), and the springs do not couple to each other. */

#include "MiniatureCore.h"

namespace tonkori::fx::springtide
{
    using namespace tonkori::fx::mini;

    constexpr int stages = 40;
    constexpr double refHz = 200.0;
    constexpr std::array<double, 3> lengths { 0.18, 0.23, 0.28 };        // m
    inline double speedAt (double tension) { return 9.0 + 5.0 * tension; }               // m/s
    inline double t60At (double tension)   { return 1.2 + 3.3 * tension; }               // s
    inline double coefAt (double tension)  { return -0.55 - 0.20 * tension; }
    inline double spacing (double length, double tension) { return 2.0 * length / speedAt (tension); }   // s

    /** The group delay of one stretched allpass (a + z^-K) / (1 + a z^-K) at angular frequency w, in samples. */
    inline double stageDelay (double a, int K, double w)
    {
        return K * (1.0 - a * a) / (1.0 + 2.0 * a * std::cos (K * w) + a * a);
    }

    /** The group delay, in samples, of the bilinear one-pole lowpass with g = tan (pi fc / rate), at w (numerically). */
    inline double poleDelay (double g, double w)
    {
        auto phase = [g] (double x)
        {
            // H = g (1 + e^-jx) / ((1 + g) + (g - 1) e^-jx)
            const double nr = g * (1.0 + std::cos (x)), ni = -g * std::sin (x);
            const double dr = (1.0 + g) + (g - 1.0) * std::cos (x), di = -(g - 1.0) * std::sin (x);
            return std::atan2 (ni, nr) - std::atan2 (di, dr);
        };
        const double h = 1.0e-5;
        return -(phase (w + h) - phase (w - h)) / (2.0 * h);
    }

    struct Spring
    {
        DelayRing loop;
        std::vector<double> apState;     // stages x K (each stretched allpass keeps its last K states)
        int apPos = 0;
        int K = 5;
        struct Set { double a = -0.65, c = 0.7599342, g = 0.9, delay = 100.0; };      // c = sqrt (1 - a^2)
        Set now, step;                                                                 // what it is, and what it gains each sample on its way
        inline void move() noexcept { now.a += step.a; now.c += step.c; now.g += step.g; now.delay += step.delay; }
        Pole damp;
        double last = 0.0;

        void prepare (double rate, int k)
        {
            K = k;
            loop.prepare ((std::size_t) (0.1 * rate));
            apState.assign ((size_t) stages * (size_t) K, 0.0);
            damp.set (5200.0, rate);
            reset();
        }
        void reset()
        {
            loop.clear();
            std::fill (apState.begin(), apState.end(), 0.0);
            apPos = 0;
            damp.reset();
            last = 0.0;
        }
        /** One sample in (the drive's output); the spring's output (what comes back this sample). */
        inline double process (double in) noexcept
        {
            // around the loop: the delay, then the dispersion, then the damping and the loop's gain
            double y = loop.read (now.delay);
            const double a = now.a, c = now.c;
            // each stage (a + z^-K) / (1 + a z^-K) as a rotation of its input and its state by the angle whose sine is a:
            // what goes in comes out or stays, so its energy is kept while a moves
            double* state = apState.data() + (size_t) apPos * (size_t) stages;
            for (int s = 0; s < stages; ++s)
            {
                const double was = state[s];               // from K samples ago
                state[s] = c * y - a * was;
                y = a * y + c * was;
            }
            apPos = apPos + 1 == K ? 0 : apPos + 1;
            y = damp.lowpass (y);
            loop.push (in + now.g * y);
            last = y;
            return y;
        }
    };

    struct Controls
    {
        int springs = 3;
        double tension = 0.5;   // 0..1
        double drive = 0.0;     // 0..1
        double mix = 0.35;
        bool kick = false;
        std::array<double, 3> length = lengths;   // the serial's tolerances
        int solo = -1;          // the self-test listens to one spring
    };

    class Engine
    {
    public:
        void prepare (double r)
        {
            rate = r;
            K = std::max (1, (int) std::lround (rate / 9600.0));
            for (auto& s : spring) s.prepare (rate, K);
            for (int c = 0; c < 2; ++c) { outHp[c].highpass (60.0, 0.7071, rate); outLp[c].lowpass (4800.0, 0.7071, rate); }
            glide = 1.0 - std::exp (-(double) glideStep / (glideSeconds * rate));
            reset();
        }
        void reset()
        {
            for (auto& s : spring) s.reset();
            for (int c = 0; c < 2; ++c) { outHp[c].reset(); outLp[c].reset(); }
            kickRng.seed (0x51C4ull);
            kickLeft = 0; nextKick = 0; kickEnv = 0.0; kickActive = 0.0;
            wasKicking = false;
            configured = false;
        }
        void setControls (const Controls& c) { ctl = c; }

        void process (double* l, double* r, int n)
        {
            if (! configured) { tensionNow = ctl.tension; lengthNow = ctl.length; configure (false); configured = true; untilGlide = 0; }
            const double drive = std::pow (10.0, 24.0 * std::clamp (ctl.drive, 0.0, 1.0) / 20.0);
            const int count = std::clamp (ctl.springs, 1, 3);
            static constexpr double panL[3] { 0.7071, 0.85, 0.40 }, panR[3] { 0.7071, 0.40, 0.85 };
            if (ctl.kick && ! wasKicking) nextKick = 0;            // the first jolt the moment it is held
            wasKicking = ctl.kick;

            for (int i = 0; i < n; ++i)
            {
                // the springs are on their way to the tension (and, with Exact or a new serial, the lengths) asked for: a
                // place 16 samples on, reached in 16 even steps
                if (untilGlide > 0) { for (auto& s : spring) s.move(); if (--untilGlide == 0) configure (false); }
                if (untilGlide == 0 && (tensionNow != ctl.tension || lengthNow != ctl.length))
                {
                    auto toward = [this] (double& now, double to, double near) { now += glide * (to - now); if (std::abs (to - now) < near) now = to; };
                    toward (tensionNow, ctl.tension, 1.0e-5);
                    for (size_t s = 0; s < 3; ++s) toward (lengthNow[s], ctl.length[s], 1.0e-7);
                    configure (true);
                    untilGlide = glideStep;
                }
                const double xl = l[i], xr = r != nullptr ? r[i] : xl;
                double in = std::tanh (drive * 0.5 * (xl + xr)) / drive;

                // Kick: a thump (a decaying low burst) and a rattle, every 90 to 150 ms while held
                if (ctl.kick)
                {
                    if (nextKick <= 0)
                    {
                        kickEnv = 0.6 + 0.4 * kickRng.next();
                        kickLeft = (int) (0.015 * rate);
                        nextKick = (int) ((0.09 + 0.06 * kickRng.next()) * rate);
                    }
                    --nextKick;
                }
                double jolt = 0.0;
                if (kickLeft > 0)
                {
                    const double t = 1.0 - (double) kickLeft / (0.015 * rate);
                    jolt = kickEnv * 0.5 * (std::sin (pi * 90.0 * t * 0.015) * (1.0 - t) + 0.35 * kickRng.bi() * (1.0 - t) * (1.0 - t));
                    in += jolt;
                    --kickLeft;
                }
                kickActive = ctl.kick ? 1.0 : 0.0;

                double outL = 0.0, outR = 0.0;
                for (int s = 0; s < 3; ++s)
                {
                    const bool on = ctl.solo >= 0 ? s == ctl.solo : s < count;
                    if (! on && spring[(size_t) s].last == 0.0) continue;
                    const double y = spring[(size_t) s].process (on ? in : 0.0);
                    if (! on) continue;
                    outL += panL[s] * y;
                    outR += panR[s] * y;
                }
                // the jolt also reaches the output transducer through the tank's frame, at once
                outL += 0.25 * jolt; outR += 0.25 * jolt;
                outL = outLp[0].process (outHp[0].process (outL));
                outR = outLp[1].process (outHp[1].process (outR));
                l[i] = xl + ctl.mix * (outL - xl);
                if (r != nullptr) r[i] = xr + ctl.mix * (outR - xr);
                level = std::max (level * 0.9997, std::abs (outL) + std::abs (outR));
            }
        }

        /** What the picture shows: each spring's latest displacement, and the output's level. */
        double displacement (int s) const { return spring[(size_t) s].last; }
        double level = 0.0, kickActive = 0.0;
        double loopSeconds (int s) const { return loopSec[(size_t) s]; }

    private:
        static constexpr double glideSeconds = 0.05;      // the time constant: 95 % of the way in 150 ms
        static constexpr int glideStep = 16;               // samples
        double rate = 48000.0, glide = 0.01, tensionNow = 0.5;
        std::array<double, 3> lengthNow = lengths;
        bool configured = false;
        int untilGlide = 0;
        int K = 5;
        Controls ctl;
        std::array<Spring, 3> spring;
        std::array<Biquad, 2> outHp, outLp;
        std::array<double, 3> loopSec { 0, 0, 0 };
        Rng kickRng;
        int kickLeft = 0, nextKick = 0;
        double kickEnv = 0.0;
        bool wasKicking = false;

        /** The springs at tensionNow: at once, or as steps that reach it in glideStep samples. */
        void configure (bool onTheWay)
        {
            const double a = coefAt (tensionNow), c = std::sqrt (1.0 - a * a);
            const double w = twoPi * refHz / rate;
            for (int s = 0; s < 3; ++s)
            {
                auto& sp = spring[(size_t) s];
                const double T = spacing (lengthNow[(size_t) s], tensionNow) * rate;
                // the loop at 200 Hz: delay line + stages x the allpass's delay + the damping's
                const double apDelay = stages * stageDelay (a, K, w);
                const double lpDelay = poleDelay (sp.damp.g, w);
                Spring::Set to;
                to.a = a;
                to.c = c;
                to.delay = std::max (2.0, T - apDelay - lpDelay);
                // the loop's gain gives the stated fall at 200 Hz, the damping's own loss there made up
                const double dampLoss = 1.0 / std::sqrt (1.0 + std::pow (std::tan (pi * refHz / rate) / sp.damp.g, 2.0));
                to.g = std::pow (10.0, -3.0 * (T / rate) / t60At (tensionNow)) / dampLoss;
                loopSec[(size_t) s] = T / rate;
                if (onTheWay)
                {
                    const double k = 1.0 / (double) glideStep;
                    sp.step = { (to.a - sp.now.a) * k, (to.c - sp.now.c) * k, (to.g - sp.now.g) * k, (to.delay - sp.now.delay) * k };
                }
                else sp.now = to;
            }
        }
    };
}

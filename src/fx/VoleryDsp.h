#pragma once
/*  Volery's DSP (Tonkori Miniatures, stage 2): a flock of small tones that gathers on the note you play.

    Each tone is a point in pitch (cents from the note) and in place (left to right), moving under three pulls, as
    birds in a flock are modelled (C. W. Reynolds, Flocks, herds and schools: a distributed behavioral model,
    SIGGRAPH 1987: cohesion, separation, alignment): Pull draws each tone toward the note and the flock's middle, a
    spring damped critically so it settles without overshooting; Scatter keeps neighbours apart in pitch; Wind is a
    slow gust the whole flock feels. At full Pull, Scatter and Wind give way and the spring alone acts: every tone
    lands on the note, a unison, within 2 cents in 2 s from anywhere a serial starts it. At zero Pull, a cloud.

    The tones are sines (each with a little second harmonic, a small voice), their phases and starting places set by
    the serial, the phases within half a circle so that a unison never cancels itself. Their sum is held at one tone's
    level: divided by the square root of its own power (the fundamentals' phasors summed, averaged over a third of a
    second), so one tone or sixty-four, a cloud or a unison, are equally loud, and the flock's quicker shimmer stays. */

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>

namespace tonkori::fx::volery
{
    constexpr double pi = 3.14159265358979323846;
    constexpr int maxTones = 64;
    constexpr int segment = 32;                 // the flock moves every 32 samples
    constexpr double spring = 6.0;              // rad/s at full Pull: within 2 cents of the note in 2 s from 600 cents
    constexpr double startSpread = 600.0;       // cents: where a serial may start a tone (either side of the note)
    constexpr double startleKick = 900.0;       // cents a second: how hard a startle throws them

    /** A number in [-1, 1) for tone k of what, from the serial: the same every time. */
    inline double serialNumber (std::uint64_t serial, int k, int what)
    {
        std::uint64_t x = serial * 0x9E3779B97F4A7C15ull + (std::uint64_t) (k * 131 + what * 17 + 1);
        x ^= x >> 31; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 29; x *= 0x94D049BB133111EBull; x ^= x >> 32;
        return (double) (x >> 11) / 4503599627370496.0 - 1.0;
    }

    struct Flock
    {
        std::array<double, maxTones> cents {}, vel {}, pan {}, panVel {};
        std::array<std::complex<double>, maxTones> ph {}, rot {}, ph2 {}, rot2 {};
        std::array<int, maxTones> order {};
        int tones = 0, count = 0;
        double baseHz = 440.0, windNow = 0.0, windTarget = 0.0, windPan = 0.0;
        double power = 1.0, powerStep = 1.0e-4;     // the sum's power, averaged
        std::uint32_t gust = 1;

        /** A new flock on a note: `n` tones, placed and phased by the serial. */
        void start (double hz, int n, std::uint64_t serial, double scatter01)
        {
            tones = std::clamp (n, 1, maxTones);
            baseHz = hz; count = 0; windNow = windTarget = windPan = 0.0;
            gust = (std::uint32_t) (serial ^ (serial >> 32)) | 1u;
            power = (double) std::clamp (n, 1, maxTones);
            for (int k = 0; k < tones; ++k)
            {
                cents[(size_t) k] = tones == 1 ? 0.0 : startSpread * (0.25 + 0.75 * scatter01) * serialNumber (serial, k, 0);
                vel[(size_t) k] = 0.0;
                pan[(size_t) k] = 0.8 * serialNumber (serial, k, 1);
                panVel[(size_t) k] = 0.0;
                ph[(size_t) k] = std::polar (1.0, 0.5 * pi * serialNumber (serial, k, 2));
                ph2[(size_t) k] = ph[(size_t) k] * ph[(size_t) k];
                order[(size_t) k] = k;
            }
        }

        /** The flock moves one segment (dt seconds). Pull, scatter and wind 0 to 1; `startle` adds its kick. */
        void move (double dt, double pull, double scatter, double wind, double startle, double fs)
        {
            // the gust: a slow random walk the whole flock feels
            if (++count % 64 == 0)
            {
                gust = gust * 1664525u + 1013904223u;
                windTarget = (double) (gust >> 8) / 8388608.0 - 1.0;
            }
            windNow += 0.02 * (windTarget - windNow);
            windPan = 0.5 * windNow;
            const double free = 1.0 - pull;
            const double w = spring * pull;                      // the spring, critically damped
            const double k = w * w, c = 2.0 * w + 0.6 * free;    // a little air drag when free, so a cloud stays calm
            double mid = 0.0;
            for (int i = 0; i < tones; ++i) mid += cents[(size_t) i];
            mid /= tones;
            // neighbours in pitch: keep them sorted (nearly sorted already: an insertion sort)
            for (int i = 1; i < tones; ++i)
            {
                const int t = order[(size_t) i];
                int j = i - 1;
                while (j >= 0 && cents[(size_t) order[(size_t) j]] > cents[(size_t) t]) { order[(size_t) j + 1] = order[(size_t) j]; --j; }
                order[(size_t) j + 1] = t;
            }
            const double room = 6.0 + 60.0 * scatter;            // cents each tone wants between it and the next
            for (int i = 0; i < tones; ++i)
            {
                const int t = order[(size_t) i];
                double a = -k * cents[(size_t) t] - c * vel[(size_t) t];
                if (free > 0.0)
                {
                    a += free * 0.8 * (mid - cents[(size_t) t]);                          // cohesion
                    a += free * 40.0 * wind * windNow;                                    // the gust
                    a -= free * 0.02 * cents[(size_t) t] * std::abs (cents[(size_t) t]) / 1200.0;   // a soft wall far out
                    auto push = [&] (int other)
                    {
                        const double d = cents[(size_t) t] - cents[(size_t) other];
                        if (std::abs (d) < room) a += free * 30.0 * (room - std::abs (d)) * (d >= 0.0 ? 1.0 : -1.0);
                    };
                    if (i > 0) push (order[(size_t) i - 1]);
                    if (i + 1 < tones) push (order[(size_t) i + 1]);
                }
                if (startle > 0.0) a += startle * startleKick * 8.0 * serialNumber ((std::uint64_t) count, t, 3);
                vel[(size_t) t] += a * dt;
                cents[(size_t) t] += vel[(size_t) t] * dt;
                // place: toward the middle when pulled, the gust's way when free
                const double pa = -4.0 * pull * pan[(size_t) t] + free * 0.6 * windPan - 2.0 * panVel[(size_t) t]
                                  + (startle > 0.0 ? startle * 6.0 * serialNumber ((std::uint64_t) count, t, 4) : 0.0);
                panVel[(size_t) t] += pa * dt;
                pan[(size_t) t] = std::clamp (pan[(size_t) t] + panVel[(size_t) t] * dt, -1.0, 1.0);
            }
            for (int i = 0; i < tones; ++i)
            {
                const double hz = baseHz * std::exp2 (cents[(size_t) i] / 1200.0);
                const double wv = 2.0 * pi * std::min (hz, 0.2 * fs) / fs;
                rot[(size_t) i] = std::polar (1.0, wv);
                rot2[(size_t) i] = rot[(size_t) i] * rot[(size_t) i];
            }
        }

        void setRate (double fs) noexcept { powerStep = 1.0 - std::exp (-1.0 / (0.33 * fs)); }

        /** One sample, both sides. */
        inline void tick (double& l, double& r) noexcept
        {
            double sl = 0.0, sr = 0.0;
            std::complex<double> sum {};
            for (int i = 0; i < tones; ++i)
            {
                ph[(size_t) i] *= rot[(size_t) i];
                ph2[(size_t) i] *= rot2[(size_t) i];
                sum += ph[(size_t) i];
                const double y = ph[(size_t) i].imag() + 0.1 * ph2[(size_t) i].imag();
                const double p = 0.25 * pi * (pan[(size_t) i] + 1.0);
                sl += y * std::cos (p); sr += y * std::sin (p);
            }
            power += powerStep * (std::norm (sum) - power);
            const double g = 1.0 / std::sqrt (std::max (power, 1.0e-3));
            l = sl * g; r = sr * g;
        }

        /** Every few seconds the phasors are put back on the unit circle (rounding would otherwise creep). */
        void renormalise() noexcept
        {
            for (int i = 0; i < tones; ++i) { ph[(size_t) i] /= std::abs (ph[(size_t) i]); ph2[(size_t) i] = ph[(size_t) i] * ph[(size_t) i]; }
        }

        double spread() const
        {
            double most = 0.0;
            for (int i = 0; i < tones; ++i) most = std::max (most, std::abs (cents[(size_t) i]));
            return most;
        }
    };
}

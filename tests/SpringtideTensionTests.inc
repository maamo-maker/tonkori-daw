// Included by EngineSelfTest.cpp. Springtide's Tension, turned while the tank rings (group 169). Written before the fix.
//
// Group 199 showed that turning Tension can lift the level by some dB: the springs have resonances, and a tension on the
// way can stand on a tone that neither end does. That is the tank's sound. Looking into it showed a fault beside it: the
// round trip, the dispersion and the gain changed in one sample, in the middle of the wave, and made a click as loud as
// the music (above 2 kHz, from a 100 Hz tone alone: +0.8 to +5.6 dB of the tone at Build 79; Exact, -16 dB). Now the
// springs glide to the tension, and the lengths, asked for.
#include "../src/fx/SpringtideDsp.h"

namespace springtidetensiontest
{
    namespace sp = tonkori::fx::springtide;
    namespace mini = tonkori::fx::mini;

    inline double peakOf (const std::vector<double>& v, size_t from, size_t to) { double s = 0; for (size_t i = from; i < to; ++i) s = std::max (s, std::abs (v[i])); return s; }
    inline double dB (double x) { return juce::Decibels::gainToDecibels (x, -400.0); }

    enum class Sound { tones, low, noise };

    /** The tank with this serial, its tension moved from one value to another half-way through. */
    inline std::vector<double> run (std::uint64_t serial, double from, double to, Sound what, double rate, double mix, bool thenExact = false, double seconds = 1.5)
    {
        std::vector<double> l ((size_t) (seconds * rate));
        juce::Random g (169);
        for (size_t i = 0; i < l.size(); ++i)
        {
            const double t = (double) i / rate, two = 2.0 * juce::MathConstants<double>::pi;
            const double n = g.nextDouble() * 2.0 - 1.0;
            l[i] = what == Sound::tones ? 0.0631 * std::sin (two * 100.0 * t) + 0.0631 * std::sin (two * 1000.0 * t) + 0.003 * n
                 : what == Sound::low ? 0.1 * std::sin (two * 100.0 * t) : 0.1 * n;
        }
        auto r = l;
        sp::Engine e;
        e.prepare (rate);
        sp::Controls c;
        c.springs = 3; c.drive = 0.2; c.mix = mix;
        for (int s = 0; s < 3; ++s) { mini::Tolerance tol { "", "m", sp::lengths[(size_t) s], 0.03, true }; c.length[(size_t) s] = mini::toleranceValue (tol, serial, s); }
        const size_t piece = (size_t) std::lround (rate * 0.001);
        for (size_t i = 0; i < l.size(); i += piece)
        {
            c.tension = i < l.size() / 2 ? from : to;
            if (thenExact && i >= l.size() / 2) c.length = sp::lengths;
            e.setControls (c);
            const int n = (int) std::min (piece, l.size() - i);
            e.process (l.data() + i, r.data() + i, n);
        }
        return l;
    }

    /** One spring as Build 79 ran it: every allpass in direct form (its last K inputs and outputs), at a steady tension. */
    inline double againstDirectForm (double tension, double rate)
    {
        const int K = std::max (1, (int) std::lround (rate / 9600.0));
        const double a = sp::coefAt (tension), delay = 700.25, g = 0.93;
        sp::Spring now;
        now.prepare (rate, K);
        now.now = { a, std::sqrt (1.0 - a * a), g, delay };
        mini::DelayRing loop; loop.prepare ((size_t) (0.1 * rate));
        mini::Pole damp; damp.set (5200.0, rate); damp.reset();
        std::vector<double> xs ((size_t) (sp::stages * K)), ys ((size_t) (sp::stages * K));
        int p = 0;
        juce::Random r (1690);
        double worst = 0.0;
        for (int i = 0; i < (int) rate; ++i)
        {
            const double in = 0.25 * (r.nextDouble() * 2.0 - 1.0);
            double y = loop.read (delay);
            for (int s = 0; s < sp::stages; ++s)
            {
                const size_t at = (size_t) (s * K + p);
                const double out = a * y + xs[at] - a * ys[at];
                xs[at] = y; ys[at] = out;
                y = out;
            }
            p = (p + 1) % K;
            y = damp.lowpass (y);
            loop.push (in + g * y);
            worst = std::max (worst, std::abs (y - now.process (in)));
        }
        return dB (worst);
    }

    inline void tests()
    {
        // a steady tension sounds as it did: the new form of the allpasses against the old
        double null = -400.0;
        for (double rate : { 44100.0, 48000.0, 96000.0 }) for (double t : { 0.0, 0.5, 1.0 }) null = std::max (null, againstDirectForm (t, rate));
        check (null < -140.0, "Springtide at a steady Tension is what it was: the two forms of its allpasses null to " + juce::String (null, 1) + " dBFS (under -140)");

        // no click: a 100 Hz tone alone, Tension turned end to end; what appears above 2 kHz
        double click = -400.0;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (auto [from, to] : { std::pair (0.5, 0.0), std::pair (0.5, 1.0), std::pair (1.0, 0.0), std::pair (0.0, 1.0), std::pair (0.5, 0.52), std::pair (0.5, 0.5) })
                for (std::uint64_t serial : { 0x1111222233334444ull, 0x0A766516DD96D2F5ull })
                {
                    auto v = run (serial, from, to, Sound::low, rate, 1.0, from == to);      // (the last: Exact switched on)
                    mini::Biquad h1, h2;
                    h1.highpass (2000.0, 0.5412, rate); h2.highpass (2000.0, 1.3066, rate);
                    for (auto& x : v) x = h2.process (h1.process (x));
                    click = std::max (click, dB (peakOf (v, v.size() / 2 - 100, v.size()) / 0.1));
                }
        check (click < -30.0, "Tension turned while it rings, or Exact switched, makes no click: above 2 kHz, " + juce::String (click, 1) + " dB of a 100 Hz tone (under -30; it was +0.8 and more)");

        // and no level of its own: never 3 dB over the loudest settled tension on the way, and noise stays level
        double over = -400.0, swell = -400.0;
        juce::Random serials (1699);
        for (int k = 0; k < 6; ++k)
        {
            const auto serial = (std::uint64_t) serials.nextInt64();
            for (auto [from, to] : { std::pair (0.5, 0.0), std::pair (0.5, 1.0), std::pair (1.0, 0.0) })
            {
                double settled = 0.0;
                for (int q = 0; q <= 16; ++q)
                {
                    const double t = from + (to - from) * q / 16.0;
                    const auto v = run (serial, t, t, Sound::tones, 48000.0, 0.35);
                    settled = std::max (settled, peakOf (v, v.size() * 2 / 3, v.size()));
                }
                const auto v = run (serial, from, to, Sound::tones, 48000.0, 0.35);
                over = std::max (over, dB (peakOf (v, v.size() / 2, v.size()) / settled));

                const auto n = run (serial, from, to, Sound::noise, 48000.0, 1.0);
                auto rms = [&] (size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += n[i] * n[i]; return std::sqrt (s / (double) (b - a)); };
                const double ref = std::max (rms (14400, 36000), rms (57600, 72000));
                for (size_t a = 36000; a < 57600; a += 1200) swell = std::max (swell, dB (rms (a, a + 4800) / ref));
            }
        }
        check (over < 3.0, "and is never 3 dB louder than the loudest place on its way, held (" + juce::String (over, 1) + " dB, six serials)");
        check (swell < 3.0, "noise through it stays level while it moves (" + juce::String (swell, 1) + " dB)");
    }
}

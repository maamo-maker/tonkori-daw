#pragma once

#include <JuceHeader.h>
#include "../engine/Acoustics.h"
#include "TotalMix.h"

/*  Room correction into TotalMix FX's Room EQ (9-band PEQ, delay and volume calibration per
    output channel, in the interface's DSP: no CPU, on the speakers only, never recorded).

    Each speaker is measured with a sweep through the measurement microphone. Below the
    correction limit (default 500 Hz, where the room's modes dominate) the smoothed response is
    pulled to the target with up to six peaking filters (Room EQ bands 2 to 7, which are always
    peaking; bands 1, 8 and 9, whose types vary, are left as they are). Peaks are cut fully;
    dips are filled by at most +3 dB, since a null is a cancellation that more level cannot fill.
    Arrival times and levels are matched by delaying the nearer speaker and lowering the louder
    one. Everything written is remembered, so it can be put back. */

namespace tonkori::room
{
    using acoustics::Peak;
    using acoustics::Spectrum;

    struct Target
    {
        bool houseCurve = true;     // +2 dB at 20 Hz easing to 0 dB at 150 Hz; else flat
        double lowFreq = 20.0, highFreq = 500.0;
        double maxBoostDb = 3.0, maxCutDb = 12.0;
        int bands = 6;
    };

    inline double targetDb (const Target& t, double f)
    {
        if (! t.houseCurve || f >= 150.0) return 0.0;
        return 2.0 * std::log (150.0 / juce::jmax (20.0, f)) / std::log (150.0 / 20.0);
    }

    struct Fit
    {
        std::vector<Peak> peaks;
        double offsetDb = 0;                         // the measured level the target is placed at
        double rmsBefore = 0, rmsAfter = 0, maxBefore = 0, maxAfter = 0;   // within the range (dB)
    };

    namespace detail
    {
        struct Problem
        {
            std::vector<double> f, meas, tgt;
            double rate;
            Target t;

            double residual (size_t i, const std::vector<Peak>& p, double offset) const
            {
                double r = meas[i] - offset - tgt[i];
                for (auto& k : p) r += k.responseDb (f[i], rate);
                return r;
            }
            /** Peaks count fully, dips a quarter (they are not to be chased). */
            double cost (const std::vector<Peak>& p, double offset) const
            {
                double c = 0;
                for (size_t i = 0; i < f.size(); ++i)
                {
                    const double r = residual (i, p, offset);
                    c += r > 0 ? r * r : 0.25 * r * r;
                }
                return c / juce::jmax<size_t> (1, f.size());
            }
            void stats (const std::vector<Peak>& p, double offset, double& rms, double& mx) const
            {
                double s = 0; mx = 0;
                for (size_t i = 0; i < f.size(); ++i)
                {
                    const double r = residual (i, p, offset);
                    s += r * r;
                    mx = juce::jmax (mx, std::abs (r));
                }
                rms = std::sqrt (s / juce::jmax<size_t> (1, f.size()));
            }
            void clamp (Peak& k) const
            {
                k.freq = juce::jlimit (juce::jmax (20.0, t.lowFreq * 0.8), juce::jmin (20000.0, t.highFreq * 1.25), k.freq);
                k.gainDb = juce::jlimit (-t.maxCutDb, t.maxBoostDb, k.gainDb);
                k.q = juce::jlimit (0.4, 9.9, k.q);
            }
        };

        /** Coordinate search on one band (frequency, gain, Q) while the others stay. */
        inline void refine (const Problem& pr, std::vector<Peak>& p, size_t which, double offset)
        {
            double best = pr.cost (p, offset);
            double fStep = std::pow (2.0, 1.0 / 12.0), gStep = 1.0, qStep = 1.25;
            for (int it = 0; it < 300 && (fStep > 1.0005 || gStep > 0.02 || qStep > 1.002); ++it)
            {
                bool improved = false;
                auto tryOne = [&] (auto change)
                {
                    auto trial = p;
                    change (trial[which]);
                    pr.clamp (trial[which]);
                    const double c = pr.cost (trial, offset);
                    if (c < best - 1e-12) { best = c; p = trial; improved = true; }
                };
                tryOne ([&] (Peak& k) { k.freq *= fStep; });
                tryOne ([&] (Peak& k) { k.freq /= fStep; });
                tryOne ([&] (Peak& k) { k.gainDb += gStep; });
                tryOne ([&] (Peak& k) { k.gainDb -= gStep; });
                tryOne ([&] (Peak& k) { k.q *= qStep; });
                tryOne ([&] (Peak& k) { k.q /= qStep; });
                if (! improved)
                {
                    fStep = std::sqrt (fStep);
                    gStep *= 0.5;
                    qStep = std::sqrt (qStep);
                }
            }
        }
    }

    /** The peaking filters that bring 'measured' to the target within the range. */
    inline Fit fit (const Spectrum& measured, const Target& t, double rate)
    {
        detail::Problem pr;
        pr.rate = rate;
        pr.t = t;
        for (size_t i = 0; i < measured.freq.size(); ++i)
            if (measured.freq[i] >= t.lowFreq && measured.freq[i] <= t.highFreq)
            {
                pr.f.push_back (measured.freq[i]);
                pr.meas.push_back (measured.db[i]);
                pr.tgt.push_back (targetDb (t, measured.freq[i]));
            }
        Fit out;
        if (pr.f.size() < 4) return out;

        // the level the target sits at: the median deviation (robust to the peaks and dips)
        std::vector<double> dev;
        for (size_t i = 0; i < pr.f.size(); ++i) dev.push_back (pr.meas[i] - pr.tgt[i]);
        std::nth_element (dev.begin(), dev.begin() + (long) dev.size() / 2, dev.end());
        out.offsetDb = dev[dev.size() / 2];
        pr.stats ({}, out.offsetDb, out.rmsBefore, out.maxBefore);

        std::vector<Peak> p;
        for (int b = 0; b < t.bands; ++b)
        {
            // the worst remaining deviation (peaks first; a dip only if it is the larger problem by 4x)
            size_t at = 0;
            double worst = 0;
            for (size_t i = 0; i < pr.f.size(); ++i)
            {
                const double r = pr.residual (i, p, out.offsetDb);
                const double w = r > 0 ? r : -0.25 * r;
                if (w > worst) { worst = w; at = i; }
            }
            if (worst < 0.75) break;                       // within 3/4 dB: done
            const double r0 = pr.residual (at, p, out.offsetDb);

            // its width at half height
            size_t lo = at, hi = at;
            while (lo > 0 && std::abs (pr.residual (lo - 1, p, out.offsetDb)) > std::abs (r0) * 0.5) --lo;
            while (hi + 1 < pr.f.size() && std::abs (pr.residual (hi + 1, p, out.offsetDb)) > std::abs (r0) * 0.5) ++hi;
            const double bw = juce::jmax (pr.f[at] * 0.05, pr.f[hi] - pr.f[lo]);

            Peak k { pr.f[at], -r0, pr.f[at] / bw };
            pr.clamp (k);
            p.push_back (k);
            detail::refine (pr, p, p.size() - 1, out.offsetDb);
        }
        for (int pass = 0; pass < 2; ++pass)
            for (size_t i = 0; i < p.size(); ++i) detail::refine (pr, p, i, out.offsetDb);

        // a band that ended up doing (almost) nothing is not worth a filter
        p.erase (std::remove_if (p.begin(), p.end(), [] (const Peak& k) { return std::abs (k.gainDb) < 0.25; }), p.end());
        out.peaks = p;
        pr.stats (p, out.offsetDb, out.rmsAfter, out.maxAfter);
        return out;
    }

    /** The response after correction (dB): measured plus the filters. */
    inline double predictedDb (const Spectrum& measured, const Fit& fitted, double f, double rate)
    {
        double v = measured.at (f);
        for (auto& k : fitted.peaks) v += k.responseDb (f, rate);
        return v;
    }

    //==============================================================================
    /** One speaker's measurement. */
    struct Speaker
    {
        std::vector<double> ir;
        Spectrum response;
        double arrivalMs = 0;        // from the sweep's start (includes the interface's round trip)
        double levelDb = 0;          // 200 Hz - 2 kHz average
        Fit fitted;
    };

    /** From a recorded sweep: impulse response, smoothed response (300 ms window: long enough for
        the room's modes), arrival and level. */
    inline Speaker analyse (const acoustics::Sweep& s, const std::vector<float>& recorded)
    {
        Speaker sp;
        const int len = (int) juce::jmin ((double) recorded.size(), s.rate * 1.5);
        sp.ir = acoustics::deconvolve (s, recorded, len);
        const double pk = acoustics::peakPosition (sp.ir);
        sp.arrivalMs = pk / s.rate * 1000.0;
        sp.response = Spectrum::of (sp.ir, s.rate, (int) pk, (int) (s.rate * 0.002), (int) (s.rate * 0.3), 6.0);
        sp.levelDb = sp.response.average (200.0, 2000.0);
        return sp;
    }

    /** Delay (ms) and level trim (dB) for left and right so both arrive together, at the same
        level: the nearer speaker waits, the louder one comes down. */
    struct Alignment { double delayMs[2] { 0, 0 }; double trimDb[2] { 0, 0 }; };
    inline Alignment align (const Speaker& l, const Speaker& r)
    {
        Alignment a;
        const double d = r.arrivalMs - l.arrivalMs;                       // > 0: right is farther
        if (d > 0) a.delayMs[0] = juce::jmin (42.0, d); else a.delayMs[1] = juce::jmin (42.0, -d);
        const double g = l.levelDb - r.levelDb;                           // > 0: left is louder
        if (g > 0) a.trimDb[0] = juce::jmax (-24.0, -g); else a.trimDb[1] = juce::jmax (-24.0, g);
        for (int i = 0; i < 2; ++i) a.delayMs[i] = std::round (a.delayMs[i] * 100.0) / 100.0;   // TotalMix: 0.01 ms steps
        return a;
    }

    //==============================================================================
    // TotalMix FX's Room EQ, over Global OSC (per output channel; a pair's right side is its own channel)
    inline juce::String roomEq (int ch, const juce::String& leaf) { return rme::Model::channel ("output", ch) + "roomeq/" + leaf; }
    inline juce::String band (int ch, int b, const char* what)     { return roomEq (ch, "band" + juce::String (b) + what); }

    /** True when TotalMix reported Room EQ for this output (only some interfaces have it). */
    inline bool hasRoomEq (const rme::Model& m, int ch) { return m.has (roomEq (ch, "enable")); }

    using Change = rme::bitexact::Change;

    /** The Room EQ settings for one output channel: the fitted peaks on bands 2-7 (unused ones
        to 0 dB), delay and level trim, Room EQ on. Empty, with the reason, when TotalMix
        hasn't reported them (they must be known to be put back). */
    inline std::vector<Change> plan (const rme::Model& m, int ch, const Fit& f, double delayMs, double trimDb, juce::String& whyNot)
    {
        std::vector<Change> c;
        whyNot.clear();
        if (! hasRoomEq (m, ch))
        {
            whyNot = "TotalMix FX reports no Room EQ for " + m.channelName ("output", ch) + ": this interface doesn't have it, or TotalMix hasn't sent its state yet.";
            return {};
        }
        auto add = [&] (const juce::String& a, double v)
        {
            if (! m.has (a)) return;
            const auto prev = m.get (a);
            if (prev.isString() || std::abs ((double) prev - v) > 1e-6) c.push_back ({ a, v, prev });
        };
        for (int b = 2; b <= 7; ++b)
        {
            const size_t i = (size_t) (b - 2);
            if (i < f.peaks.size())
            {
                add (band (ch, b, "freq"), std::round (f.peaks[i].freq * 10.0) / 10.0);
                add (band (ch, b, "gain"), std::round (f.peaks[i].gainDb * 10.0) / 10.0);
                add (band (ch, b, "q"), std::round (f.peaks[i].q * 10.0) / 10.0);
            }
            else add (band (ch, b, "gain"), 0.0);
        }
        add (rme::Model::channel ("output", ch) + "delay", std::round (delayMs * 100.0) / 100.0);   // 0.01 ms, 0.1 dB: TotalMix's display steps
        add (rme::Model::channel ("output", ch) + "gain", std::round (trimDb * 10.0) / 10.0);
        add (roomEq (ch, "enable"), 1.0);
        return c;
    }

    /** Room EQ on or off for a channel (measuring the bare room, A/B). */
    inline std::vector<Change> enable (const rme::Model& m, int ch, bool on)
    {
        std::vector<Change> c;
        const auto a = roomEq (ch, "enable");
        if (m.has (a) && (m.number (a, 0) > 0.5) != on) c.push_back ({ a, on ? 1.0 : 0.0, m.get (a) });
        return c;
    }

    /** Every Room EQ value TotalMix reported for a channel, to keep as "what it was". */
    inline juce::var snapshot (const rme::Model& m, int ch)
    {
        auto* o = new juce::DynamicObject();
        for (auto& a : m.withPrefix (roomEq (ch, ""))) o->setProperty (a, m.get (a));
        for (auto* leaf : { "delay", "gain" })
        {
            const auto a = rme::Model::channel ("output", ch) + leaf;
            if (m.has (a)) o->setProperty (a, m.get (a));
        }
        return juce::var (o);
    }
}

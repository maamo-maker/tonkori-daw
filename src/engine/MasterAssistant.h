#pragma once

#include "MixAnalysis.h"
#include "../fx/dsp/Filters.h"

/*  The mastering Assistant (Local mode: it runs on this Mac and contacts nothing).

    From the mix as measured (MixAnalysis.h) it proposes a chain for the master, in words and numbers, each step with
    its reason. Nothing is changed until the proposal is applied; applied, it is one undo step, and the mix is then
    measured again and the limiter's gain trimmed until the loudness is where it was asked to be.

    What it goes by:

      Level    the target's integrated loudness (ITU-R BS.1770) and true-peak ceiling. Streaming services play at
               about -14 LUFS; EBU R 128 asks broadcast for -23 LUFS; both with true peaks under -1 dBTP.
      Peaks    a true-peak limiter at the ceiling does what the gain asks of the peaks. When that is more than 3 dB,
               a 2:1 compressor ahead of it takes the first part, on the loudest passages only.
      Tone     the level of ten octaves, against the average of 772 number-one singles from 1950 to 2010 (Pestana,
               Ma, Reiss, Barbosa and Black, AES Convention 135, 2013): their spectrum falls about 5 dB per octave
               between 100 Hz and 4 kHz, which is 2 dB per octave in octave bands. It is a broad reference, not a
               rule, so the Assistant only acts on an octave more than 3 dB off that line (6 dB at the ends of the
               range, where the reference is less sure), moves it half of the excess, and never more than 3 dB.

    This header has no dependency on the DAW or on the processors themselves: a proposal names processors by id and
    their parameters by id and plain value. */

namespace tonkori::master
{
    struct Target
    {
        const char* name;
        double lufs, ceilingDbtp;
        bool setsLevel;
    };

    inline const std::vector<Target>& targets()
    {
        static const std::vector<Target> t {
            { "Streaming (-14 LUFS, true peaks under -1 dBTP)", -14.0, -1.0, true },
            { "Loud (-9 LUFS, true peaks under -1 dBTP)", -9.0, -1.0, true },
            { "Broadcast, EBU R 128 (-23 LUFS, true peaks under -1 dBTP)", -23.0, -1.0, true },
            { "Tone and peaks only (the level stays as it is)", 0.0, -1.0, false } };
        return t;
    }

    struct Step
    {
        juce::String processor;                                   // the processor's id, as in the catalogue
        juce::String line;                                        // what it will do, in words and numbers
        std::vector<std::pair<juce::String, float>> set;          // parameter id -> plain value

        float value (const juce::String& id, float otherwise = 0.0f) const
        {
            for (auto& s : set) if (s.first == id) return s.second;
            return otherwise;
        }
        void put (const juce::String& id, float v)
        {
            for (auto& s : set) if (s.first == id) { s.second = v; return; }
            set.push_back ({ id, v });
        }
    };

    struct Proposal
    {
        Target target {};
        juce::String measured;                                    // the figures it started from, in a line
        std::vector<Step> steps;
        juce::StringArray notes;                                  // things to know that are not steps
        double gainDb = 0.0, peakReductionDb = 0.0;
        std::array<double, 10> deviationDb {}, toneDb {};         // each octave against the reference; what the EQ is asked to do there

        Step* find (const juce::String& processor)
        {
            for (auto& s : steps) if (s.processor == processor) return &s;
            return nullptr;
        }

        juce::StringArray planLines() const
        {
            juce::StringArray lines;
            for (auto& s : steps) lines.add (s.line);
            return lines;
        }

        juce::String text() const
        {
            juce::String s = measured + "\nTarget: " + target.name + ".";
            if (steps.empty()) s << "\nNothing to do: the mix already sits there.";
            for (auto& n : notes) s << "\n" << n;
            return s;
        }
    };

    //==============================================================================
    /** The reference: octave-band level against the 1 kHz octave, in dB. Between 125 Hz and 4 kHz it is the line of the
        study named above (2 dB per octave down). Below, the low cut of records around 60 Hz; above, the gradual
        steepening the study describes. */
    inline const std::array<double, 10>& referenceDb()
    {
        static const std::array<double, 10> r { -2.0, 6.0, 6.0, 4.0, 2.0, 0.0, -2.0, -4.0, -8.0, -14.0 };
        return r;
    }
    inline bool coreOctave (size_t i) noexcept { return i >= 2 && i <= 7; }       // 125 Hz to 4 kHz

    /** An octave carries sound when it is within 40 dB of the loudest: below that there is nothing there to judge or to lift. */
    inline bool inUse (const mix::Figures& f, size_t octave) noexcept
    {
        double top = -400.0;
        for (auto v : f.octaveDb) top = juce::jmax (top, v);
        return f.octaveDb[octave] > top - 40.0;
    }
    inline int octavesInUse (const mix::Figures& f) noexcept
    {
        int n = 0;
        for (size_t i = 0; i < 10; ++i) if (inUse (f, i)) ++n;
        return n;
    }

    /** Each octave of a mix against the reference, the two laid over each other where the reference is surest
        (125 Hz to 4 kHz, the octaves there that carry sound). */
    inline std::array<double, 10> deviations (const mix::Figures& f)
    {
        std::array<double, 10> d {};
        double offset = 0.0;
        int n = 0;
        for (size_t i = 2; i <= 7; ++i) if (inUse (f, i)) { offset += f.octaveDb[i] - referenceDb()[i]; ++n; }
        offset /= (double) juce::jmax (1, n);
        for (size_t i = 0; i < 10; ++i) d[i] = f.octaveDb[i] - referenceDb()[i] - offset;
        return d;
    }

    /** What to ask of each octave: nothing within the tolerance; beyond it, half of the excess the other way, 3 dB at most. */
    inline std::array<double, 10> toneMoves (const std::array<double, 10>& deviation)
    {
        std::array<double, 10> m {};
        for (size_t i = 0; i < 10; ++i)
        {
            const double tolerance = coreOctave (i) ? 3.0 : 6.0;
            const double excess = std::abs (deviation[i]) - tolerance;
            if (excess > 0.5) m[i] = -std::copysign (juce::jmin (3.0, 0.5 * excess), deviation[i]);
        }
        return m;
    }

    /** The gains of ten one-octave bells (Q 1.414, as the Graphic EQ's) that together move each octave by what is asked:
        neighbouring bells overlap, so each is set with the others in view. */
    inline std::array<double, 10> bellGains (const std::array<double, 10>& wanted, double rate)
    {
        std::array<double, 10> g = wanted;
        auto response = [&] (size_t octave)
        {
            double db = 0.0;
            const double centre = mix::octaveCentres()[octave];
            for (double at : { centre * 0.8, centre, centre * 1.25 })              // across the octave, not just its middle
            {
                if (at > rate * 0.45) at = rate * 0.45;
                for (size_t b = 0; b < 10; ++b)
                    if (g[b] != 0.0)
                        db += tonkori::fx::dsp::gainToDb (tonkori::fx::dsp::design (tonkori::fx::dsp::Shape::bell, juce::jmin (mix::octaveCentres()[b], rate * 0.45), 1.414, g[b], rate).magnitude (at, rate));
            }
            return db / 3.0;
        };
        for (int pass = 0; pass < 24; ++pass)
            for (size_t i = 0; i < 10; ++i)
                g[i] = juce::jlimit (-6.0, 6.0, g[i] + 0.6 * (wanted[i] - response (i)));
        for (auto& v : g) v = std::round (v * 10.0) / 10.0;
        return g;
    }

    inline juce::String hzName (size_t octave)
    {
        static const char* n[] { "31.5 Hz", "63 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz" };
        return n[juce::jmin ((size_t) 9, octave)];
    }
    inline juce::String signedDb (double v, int places = 1) { return (v > 0.0 ? "+" : "") + juce::String (v, places) + " dB"; }

    //==============================================================================
    inline Proposal propose (const mix::Figures& f, const Target& target)
    {
        Proposal p;
        p.target = target;
        auto d1 = [] (double v) { return juce::String (v, 1); };
        if (! f.complete || f.loud.integrated < -70.0 || ! std::isfinite (f.loud.integrated))
        {
            p.measured = "There is not enough sound to measure.";
            return p;
        }
        p.measured = "Measured " + d1 (f.seconds) + " s: " + d1 (f.loud.integrated) + " LUFS integrated, true peak " + d1 (f.loud.truePeakDb)
                     + " dBTP, crest " + d1 (f.crestDb) + " dB, loudness range " + d1 (f.loud.lra) + " LU.";

        // ----- tone: only for a mix that uses the spectrum (one instrument, or a test tone, has no balance to judge)
        const int used = octavesInUse (f);
        p.deviationDb = deviations (f);
        if (used >= 6)
        {
            p.toneDb = toneMoves (p.deviationDb);
            for (size_t i = 0; i < 10; ++i) if (! inUse (f, i)) p.toneDb[i] = 0.0;       // nothing there to lift
        }
        else
            p.notes.add ("Only " + juce::String (used) + " of the ten octaves carry sound, too few to judge the tone: level and peaks only.");
        bool anyTone = false;
        for (auto v : p.toneDb) anyTone = anyTone || v != 0.0;
        if (anyTone)
        {
            const auto gains = bellGains (p.toneDb, f.sampleRate > 0.0 ? f.sampleRate : 48000.0);
            Step eq;
            eq.processor = "eq.graphic";
            juce::StringArray moves, why;
            for (size_t i = 0; i < 10; ++i)
            {
                eq.put ("g" + juce::String ((int) i + 1) + ".gain", (float) gains[i]);
                if (p.toneDb[i] != 0.0)
                {
                    moves.add (hzName (i) + " " + signedDb (p.toneDb[i]));
                    why.add (hzName (i) + " stands " + d1 (std::abs (p.deviationDb[i])) + " dB " + (p.deviationDb[i] > 0.0 ? "over" : "under"));
                }
            }
            eq.line = "Graphic EQ: " + moves.joinIntoString (", ") + " (against the reference line, " + why.joinIntoString (", ") + ")";
            p.steps.push_back (eq);
        }

        // ----- level and peaks
        p.gainDb = target.setsLevel ? target.lufs - f.loud.integrated : 0.0;
        p.peakReductionDb = juce::jmax (0.0, f.loud.truePeakDb + p.gainDb - target.ceilingDbtp);
        const bool needsLimiter = target.setsLevel ? (std::abs (p.gainDb) > 0.3 || p.peakReductionDb > 0.0) : p.peakReductionDb > 0.0;

        if (needsLimiter && p.peakReductionDb > 3.0)
        {
            // the loudest passages, as the compressor's detector reads them (RMS): the short-term maximum, less what K-weighting and two channels add
            const double loudest = f.loud.shortTermMax - 2.3;
            const double share = juce::jmin (4.0, 0.5 * p.peakReductionDb);
            Step c;
            c.processor = "dyn.compressor";
            const double thr = juce::jlimit (-60.0, 0.0, std::round ((loudest - 2.0 * share) * 10.0) / 10.0);
            c.set = { { "thr", (float) thr }, { "ratio", 2.0f }, { "knee", 6.0f }, { "attack", 30.0f }, { "autoRel", 1.0f }, { "det", 0.0f },
                      { "autoMakeup", 0.0f }, { "makeup", 0.0f }, { "mix", 100.0f } };
            c.line = "Compressor: 2:1 from " + d1 (thr) + " dB, attack 30 ms, auto release, no make-up (about " + d1 (share)
                     + " dB off the loudest passages, so the limiter is left " + d1 (p.peakReductionDb - share) + " of the " + d1 (p.peakReductionDb) + " dB)";
            p.steps.push_back (c);
        }

        if (needsLimiter)
        {
            Step l;
            l.processor = "dyn.limiter";
            const double up = juce::jlimit (0.0, 24.0, p.gainDb), down = juce::jlimit (-24.0, 0.0, p.gainDb);
            l.set = { { "gain", (float) (std::round (up * 10.0) / 10.0) }, { "ceiling", (float) target.ceilingDbtp }, { "tp", 1.0f },
                      { "in", (float) (std::round (down * 10.0) / 10.0) }, { "inOn", 1.0f } };
            l.line = "Limiter: " + (p.gainDb >= 0.0 ? "gain " + signedDb (up) : "input " + signedDb (down)) + ", ceiling " + d1 (target.ceilingDbtp) + " dBTP, true peak"
                     + (p.peakReductionDb > 0.05 ? " (the peaks come down about " + d1 (p.peakReductionDb) + " dB)" : " (the peaks stay under the ceiling: it only stands guard)");
            p.steps.push_back (l);
        }

        // ----- things to know
        if (p.peakReductionDb > 8.0)
            p.notes.add ("To reach this level the peaks must come down " + d1 (p.peakReductionDb) + " dB. That is more than a master should do: a lower target, or more control in the mix itself, will sound better.");
        if (p.gainDb > 24.0)
            p.notes.add ("The mix is " + d1 (p.gainDb) + " dB under the target; the limiter's gain stops at 24 dB. Raise the mix first.");
        if (f.correlation < 0.0)
            p.notes.add ("Left and right partly cancel in mono (correlation " + juce::String (f.correlation, 2) + "). Check the mix in mono before mastering it.");
        if (! p.steps.empty() && target.setsLevel)
            p.notes.add ("Applied, the mix is measured again and the limiter's gain trimmed until the loudness is within 0.3 LU of the target.");
        return p;
    }

    /** After a measurement with the chain in place: moves the limiter's gain by what the loudness is off. Returns false when
        it is within 0.3 LU already, when there is no limiter in the proposal, or when the gain has nowhere left to go. */
    inline bool trim (Proposal& p, double measuredLufs)
    {
        auto* l = p.find ("dyn.limiter");
        if (l == nullptr || ! p.target.setsLevel || ! std::isfinite (measuredLufs)) return false;
        const double off = p.target.lufs - measuredLufs;
        if (std::abs (off) <= 0.3) return false;
        const double now = (double) l->value ("gain") + (double) l->value ("in");
        const double next = juce::jlimit (-24.0, 24.0, now + off);
        if (std::abs (next - now) < 0.05) return false;
        l->put ("gain", (float) (std::round (juce::jmax (0.0, next) * 10.0) / 10.0));
        l->put ("in", (float) (std::round (juce::jmin (0.0, next) * 10.0) / 10.0));
        return true;
    }
}

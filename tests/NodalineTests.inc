// Included by EngineSelfTest.cpp. Group 159: Nodaline (Miniatures stage 2): bars, plates, bowls and bells, struck or
// bowed. The family's rules are group 150's. Here, its own figures, measured (docs/prompts/BUILD64-MINIATURES.md):
// - every shape's modes within 1 % of its stated ratios, a serial's offsets (0.5 % at most) included;
// - a strike on a mode's node drops that mode by 20 dB: the free bar's second mode at the middle, the plate's (2,0)
//   mode at the centre;
// - decay by Material as stated: the note's own mode rings for Ring at C4, and a higher mode for Ring times
//   (f_note / f_mode)^alpha, alpha from 1 (wood) to 0.2 (bronze), each within 10 %;
// - every preset's "Rings ... s" within 10 %;
// - a strike sounds from its own sample; a bowed note sings on steadily, its own mode the loudest.

#include "fx/NodalineDsp.h"

namespace nodalinetest
{
    namespace fx = tonkori::fx;
    namespace nd = tonkori::fx::nodaline;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0;
    using quintiletest::component;
    using quintiletest::db;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("inst.nodaline"); }
    inline void set (fx::Processor& p, const juce::String& id, float plain) { quintiletest::set (p, id, plain); }
    inline std::vector<double> note (fx::Processor& p, double seconds, int key, int velocity = 100)
    {
        return instrumentpathtest::play (p, (int) (seconds * rate), { { 0, M::noteOn (1, key, (juce::uint8) velocity) } });
    }

    /** The frequency of the component nearest `f` within +-1.5 %: the loudest on a fine grid, then refined by how its
        phase moves between two windows. */
    inline double modeNear (const std::vector<double>& x, double f)
    {
        const int len = (int) (0.25 * rate), from = (int) (0.02 * rate);
        double best = f, bestLevel = -1.0;
        for (int i = -300; i <= 300; ++i)
        {
            const double g = f * (1.0 + 0.00005 * i);
            const double lv = std::abs (component (x, g, from, len));
            if (lv > bestLevel) { bestLevel = lv; best = g; }
        }
        const int gap = (int) (0.05 * rate), shortLen = (int) (0.1 * rate);
        double d = std::arg (component (x, best, from + gap, shortLen)) - std::arg (component (x, best, from, shortLen));
        while (d > juce::MathConstants<double>::pi) d -= 2.0 * juce::MathConstants<double>::pi;
        while (d < -juce::MathConstants<double>::pi) d += 2.0 * juce::MathConstants<double>::pi;
        return best + d / (2.0 * juce::MathConstants<double>::pi * gap / rate);
    }

    /** A mode's ring time to -60 dB, from its level at two times. */
    inline double t60Of (const std::vector<double>& x, double f, double expected)
    {
        const double span = juce::jlimit (0.02, 1.0, expected * 0.25);
        const int len = (int) (juce::jlimit (0.02, 0.2, expected * 0.05) * rate);
        const int a = (int) (0.05 * rate), b = a + (int) (span * rate);
        const double drop = db (std::abs (component (x, f, a, len))) - db (std::abs (component (x, f, b, len)));
        return drop > 0 ? 60.0 * span / drop : 0.0;
    }

    inline void tests (te::Engine&, const juce::File&)
    {
        auto p0 = make();
        check (p0 != nullptr && p0->info.kind == fx::Info::Kind::instrument && p0->acceptsMidi() && p0->supportsDoublePrecisionProcessing(),
               "Nodaline: built in, an instrument, takes MIDI, renders in double precision");
        if (p0 == nullptr) return;
        const double c4 = fx::Instrument::noteHz (60);

        // ===== every shape's modes within 1 % of its stated ratios (a serial's offsets included)
        {
            juce::StringArray off;
            int measured = 0;
            double worst = 0.0;
            for (int s = 0; s < (int) nd::shapes().size(); ++s)
            {
                const auto& sh = nd::shapes()[(size_t) s];
                auto p = make();
                dynamic_cast<fx::Miniature*> (p.get())->setSerial (0x0DA1E5EEDull + (std::uint64_t) s);
                set (*p, "shape", (float) s); set (*p, "strike", 37.0f); set (*p, "mallet", 100.0f); set (*p, "material", 100.0f); set (*p, "ring", 8.0f);
                const int key = s == 2 ? 48 : 60;          // the tine's modes climb fast: a lower note keeps four under Nyquist
                const auto x = note (*p, 0.6, key);
                const double tonic = fx::Instrument::noteHz (key);
                for (int k = 0; k < sh.modes; ++k)
                {
                    const double want = tonic * sh.ratio[(size_t) k] / sh.ratio[(size_t) sh.tonic];
                    if (want > 0.4 * rate) break;
                    const double got = modeNear (x, want);
                    const double err = std::abs (got / want - 1.0) * 100.0;
                    worst = std::max (worst, err);
                    ++measured;
                    if (err > 1.0) off.add (juce::String (sh.name) + " mode " + juce::String (k + 1) + " " + juce::String (err, 3) + " %");
                }
            }
            check (off.isEmpty() && measured >= 30, "Nodaline: every shape's modes within 1 % of its stated ratios (" + juce::String (measured) + " modes, worst "
                                                        + juce::String (worst, 3) + " %" + (off.isEmpty() ? juce::String() : "; off: " + off.joinIntoString (", ")) + ")");
        }

        // ===== a strike on a mode's node drops that mode by 20 dB
        {
            auto modeLevel = [&] (int shape, float strike, double ratio)
            {
                auto p = make();
                set (*p, "shape", (float) shape); set (*p, "strike", strike); set (*p, "material", 100.0f); set (*p, "ring", 6.0f); set (*p, "exact", 1.0f);
                const auto x = note (*p, 0.4, 60);
                return db (std::abs (component (x, c4 * ratio, 0, (int) (0.3 * rate))));
            };
            const auto& bar = nd::shapes()[0];
            const double barDrop = modeLevel (0, 50.0f, bar.ratio[1]) - modeLevel (0, 100.0f, bar.ratio[1]);
            const double plateDrop = modeLevel (3, 100.0f, 1.0) - modeLevel (3, 0.0f, 1.0);
            check (barDrop >= 20.0 && plateDrop >= 20.0,
                   "Nodaline: a strike on a mode's node drops that mode by 20 dB (the free bar's 2nd mode struck at the middle: " + juce::String (barDrop, 1)
                       + " dB; the plate's (2,0) mode struck at the centre: " + juce::String (plateDrop, 1) + " dB)");
        }

        // ===== decay by Material as stated
        {
            juce::StringArray got;
            bool ok = true;
            const auto& bar = nd::shapes()[0];
            for (float material : { 0.0f, 50.0f, 100.0f })
            {
                auto p = make();
                set (*p, "shape", 0.0f); set (*p, "material", material); set (*p, "ring", 3.0f); set (*p, "strike", 30.0f); set (*p, "mallet", 100.0f); set (*p, "exact", 1.0f);
                const auto x = note (*p, 3.2, 60);
                const double f3 = c4 * bar.ratio[2];
                const double want1 = nd::t60For (3.0, c4, c4, material * 0.01), want3 = nd::t60For (3.0, c4, f3, material * 0.01);
                const double t1 = t60Of (x, c4, want1), t3 = t60Of (x, f3, want3);
                ok = ok && std::abs (t1 / want1 - 1.0) <= 0.1 && std::abs (t3 / want3 - 1.0) <= 0.1;
                got.add (juce::String (material, 0) + " %: " + juce::String (t1, 2) + " s and " + juce::String (t3, 2) + " s for " + juce::String (want1, 2) + " and "
                         + juce::String (want3, 2));
            }
            check (ok, "Nodaline: the note's own mode rings for Ring at C4, the 3rd mode as Material says, each within 10 % (" + got.joinIntoString ("; ") + ")");
        }

        // ===== the presets: each "Rings ... s" measured on C4
        {
            const auto presets = p0->factoryPresets();
            juce::StringArray bad;
            for (auto& pr : presets)
            {
                const auto at = pr.description.indexOf ("Rings ");
                if (at < 0) { bad.add (pr.name + ": no Rings figure"); continue; }
                const double claimed = pr.description.substring (at + 6).getDoubleValue();
                auto p = make();
                p->applyPreset (pr);
                set (*p, "exact", 1.0f);
                const auto x = note (*p, juce::jlimit (0.5, 3.4, claimed * 0.3 + 0.3), 60);
                const double t = t60Of (x, c4, claimed);
                if (std::abs (t / claimed - 1.0) > 0.10) bad.add (pr.name + ": " + juce::String (t, 2) + " s for " + juce::String (claimed, 2));
            }
            check (presets.size() >= 12 && bad.isEmpty(), "Nodaline: " + juce::String (presets.size()) + " presets, each one's \"Rings ... s\" measured on C4 within 10 %"
                                                              + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString ("; ") + ")"));
        }

        // ===== a strike sounds from its own sample
        {
            auto p = make();
            const auto x = instrumentpathtest::play (*p, 4800, { { 1234, M::noteOn (1, 64, (juce::uint8) 90) } }, 512);
            const int first = instrumentpathtest::firstSound (x);
            check (first == 1234, "Nodaline: a strike sounds from its own sample (" + juce::String (first) + ", for 1234)");
        }

        // ===== a bowed note sings on steadily, its own mode the loudest
        {
            auto p = make();
            set (*p, "shape", 4.0f); set (*p, "material", 100.0f); set (*p, "strike", 90.0f); set (*p, "exact", 1.0f);
            auto* m = dynamic_cast<fx::Miniature*> (p.get());
            m->hold ("bow", true);
            const auto x = note (*p, 2.4, 60, 90);
            const auto& bowl = nd::shapes()[4];
            const double at1 = db (std::abs (component (x, c4, (int) (1.0 * rate), (int) (0.3 * rate))));
            const double at2 = db (std::abs (component (x, c4, (int) (2.0 * rate), (int) (0.3 * rate))));
            double others = -400.0;
            for (int k = 1; k < bowl.modes; ++k) others = std::max (others, db (std::abs (component (x, c4 * bowl.ratio[(size_t) k], (int) (2.0 * rate), (int) (0.3 * rate)))));
            check (at1 > -40.0 && std::abs (at2 - at1) < 1.0 && at2 > others + 6.0,
                   "Nodaline: bowed, a bowl sings on steadily (its note at 1 s " + juce::String (at1, 1) + " dB, at 2 s " + juce::String (at2, 1)
                       + " dB), its own mode the loudest (the next " + juce::String (at2 - others, 1) + " dB under)");
        }

        // ===== a ringing note bowed: the bow takes each mode toward its level and no further. Regression: a mode far
        // from the note's own, ringing from the strike while the bow's force was still near zero, flipped and grew
        // without bound (two minutes of random settings reached infinity in stage 2's own family run)
        {
            juce::StringArray over;
            bool finite = true;
            for (int s = 0; s < (int) nd::shapes().size(); ++s)
                for (double strike01 : { 0.1, 0.5, 0.9 })
                {
                    const auto& sh = nd::shapes()[(size_t) s];
                    nd::Voice v;
                    const std::array<double, nd::maxModes> none {};
                    v.set (sh, rate, c4, none, strike01, 6.0, 1.0);
                    v.strike (0.35, nd::contactTime (1.0, 1.0));
                    double bound = 0.0;   // every mode at once at its strike or its bow's level, whichever is more
                    for (int k = 0; k < v.modes; ++k)
                        bound += std::max (0.35 * std::abs (v.at[(size_t) k]) * nd::malletPasses (v.hz[(size_t) k], nd::contactTime (1.0, 1.0)),
                                           nd::bowLevel * std::abs (v.at[(size_t) k]) * v.lock[(size_t) k]);
                    const double up = 1.0 / (nd::bowRiseSeconds * rate), down = 1.0 / (nd::bowRestSeconds * rate), grow = 1.0 / (nd::bowGrowSeconds * rate);
                    double peak = 0.0;
                    for (int i = 0; i < (int) (2.0 * rate); ++i)
                    {
                        if (i == (int) (0.05 * rate)) v.bowTarget = 1.0;
                        const double y = v.tick (up, down, grow);
                        finite = finite && std::isfinite (y);
                        peak = std::max (peak, std::abs (y));
                    }
                    if (! (peak <= bound * 1.01 + 1.0e-3)) over.add (juce::String (sh.name) + " struck at " + juce::String (strike01, 1) + ": " + juce::String (peak, 3) + " for " + juce::String (bound, 3));
                }
            check (finite && over.isEmpty(), "Nodaline: a ringing note bowed: every mode taken toward its bowed level and no further, never above every mode at its strike or its level at once"
                                                 + (over.isEmpty() ? juce::String() : " (over: " + over.joinIntoString ("; ") + ")"));
        }
    }
}

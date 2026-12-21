// Included by EngineSelfTest.cpp. Group 160: Drumlin (Miniatures stage 2): eight drums from one membrane. The family's
// rules are group 150's. Here, its own figures, measured (docs/prompts/BUILD64-MINIATURES.md):
// - the modes within 1 % of the membrane's ratios, a serial's spread (1 % at most) included;
// - a harder hit starts higher by the stated amount (Bend at full velocity, a quarter of it at half), within 20 %;
// - louder never gets quieter, on every drum;
// - every preset's "Lowest drum at ... Hz" within 1 %;
// - C1 to G1 play drums 1 to 8, and the face moves the chosen drum and no other.

#include "fx/DrumlinDsp.h"

namespace drumlintest
{
    namespace fx = tonkori::fx;
    namespace dr = tonkori::fx::drumlin;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0;
    using quintiletest::component;
    using quintiletest::db;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("inst.drumlin"); }
    inline void set (fx::Processor& p, const juce::String& id, float plain) { quintiletest::set (p, id, plain); }
    inline float get (fx::Processor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
    inline std::vector<double> hit (fx::Processor& p, double seconds, int note, int velocity)
    {
        return instrumentpathtest::play (p, (int) (seconds * rate), { { 0, M::noteOn (1, note, (juce::uint8) velocity) } });
    }

    inline void tests (te::Engine&, const juce::File&)
    {
        auto p0 = make();
        check (p0 != nullptr && p0->info.kind == fx::Info::Kind::instrument && p0->acceptsMidi() && p0->supportsDoublePrecisionProcessing(),
               "Drumlin: built in, an instrument, takes MIDI, renders in double precision");
        if (p0 == nullptr) return;

        // ===== the modes within 1 % of the membrane's ratios (a serial's spread included)
        {
            auto p = make();
            dynamic_cast<fx::Miniature*> (p.get())->setSerial (0xD2E1A5EEDull);
            set (*p, "size1", 10.0f); set (*p, "bend1", 0.0f); set (*p, "rattle1", 0.0f); set (*p, "damp1", 3.0f); set (*p, "hit", 70.0f);
            const auto x = hit (*p, 0.8, 36, 100);
            const double f1 = dr::sizeToHz (10.0);
            juce::StringArray off;
            double worst = 0.0;
            int measured = 0;
            for (int k = 0; k < 8; ++k)
            {
                const double want = f1 * dr::membrane()[(size_t) k].ratio;
                const double got = nodalinetest::modeNear (x, want);
                const double err = std::abs (got / want - 1.0) * 100.0;
                worst = std::max (worst, err);
                ++measured;
                if (err > 1.0) off.add ("(" + juce::String (dr::membrane()[(size_t) k].diameters) + "," + juce::String (dr::membrane()[(size_t) k].circles) + ") "
                                        + juce::String (err, 3) + " %");
            }
            check (off.isEmpty(), "Drumlin: the first " + juce::String (measured) + " modes within 1 % of the membrane's ratios (1 : 1.593 : 2.136 : 2.295 : 2.653 : 2.917 ...; worst "
                                      + juce::String (worst, 3) + " %" + (off.isEmpty() ? juce::String() : "; off: " + off.joinIntoString (", ")) + ")");
        }

        // ===== a harder hit starts higher by the stated amount, within 20 %
        {
            juce::StringArray got;
            bool ok = true;
            for (int velocity : { 127, 64 })
            {
                auto p = make();
                set (*p, "size1", 6.0f); set (*p, "bend1", 4.0f); set (*p, "rattle1", 0.0f); set (*p, "damp1", 4.0f); set (*p, "hit", 0.0f); set (*p, "exact", 1.0f);
                const auto x = hit (*p, 0.3, 36, velocity);
                const double v = velocity / 127.0, stated = 4.0 * v * v, f = dr::sizeToHz (6.0);
                // the fundamental's frequency over the first 18 ms, from how its phase moves (the centre: only (0,n) modes)
                const double ref = f * std::exp2 (stated / 12.0);
                const int len = (int) (0.012 * rate), gap = (int) (0.006 * rate);
                double d = std::arg (component (x, ref, gap, len)) - std::arg (component (x, ref, 0, len));
                while (d > juce::MathConstants<double>::pi) d -= 2.0 * juce::MathConstants<double>::pi;
                while (d < -juce::MathConstants<double>::pi) d += 2.0 * juce::MathConstants<double>::pi;
                const double early = ref + d / (2.0 * juce::MathConstants<double>::pi * gap / rate);
                const double rise = 12.0 * std::log2 (early / f);
                ok = ok && std::abs (rise / stated - 1.0) <= 0.2;
                got.add ("velocity " + juce::String (velocity) + ": " + juce::String (rise, 2) + " st for " + juce::String (stated, 2));
            }
            check (ok, "Drumlin: a harder hit starts higher by the stated amount, within 20 % (Bend 4 st: " + got.joinIntoString ("; ") + ")");
        }

        // ===== louder never gets quieter, on every drum (snares and glides as the kit opens)
        {
            juce::StringArray quieter;
            for (int d = 0; d < dr::drums; ++d)
            {
                double previous = 0.0;
                for (int velocity = 1; velocity <= 127; velocity += 6)
                {
                    auto p = make();
                    set (*p, "exact", 1.0f);
                    const auto x = hit (*p, 0.25, dr::firstNote + d, velocity);
                    double peak = 0.0;
                    for (double s : x) peak = std::max (peak, std::abs (s));
                    if (peak < previous) { quieter.add ("drum " + juce::String (d + 1) + " at " + juce::String (velocity)); break; }
                    previous = peak;
                }
            }
            check (quieter.isEmpty(), "Drumlin: louder never gets quieter, on every drum (velocity 1 to 127 in steps of 6)"
                                          + (quieter.isEmpty() ? juce::String() : " (quieter: " + quieter.joinIntoString (", ") + ")"));
        }

        // ===== the presets: each "Lowest drum at ... Hz" measured
        {
            const auto presets = p0->factoryPresets();
            juce::StringArray bad;
            for (auto& pr : presets)
            {
                const auto at = pr.description.indexOf ("Lowest drum at ");
                if (at < 0) { bad.add (pr.name + ": no figure"); continue; }
                const double claimed = pr.description.substring (at + 15).getDoubleValue();
                auto p = make();
                p->applyPreset (pr);
                set (*p, "exact", 1.0f);
                int lowest = 0;
                for (int d = 1; d < dr::drums; ++d) if (get (*p, "size" + juce::String (d + 1)) > get (*p, "size" + juce::String (lowest + 1))) lowest = d;
                const auto x = hit (*p, 0.9, dr::firstNote + lowest, 30);       // gently: the glide a few cents at most
                const double f = nodalinetest::modeNear (x, claimed);
                if (std::abs (f / claimed - 1.0) > 0.01) bad.add (pr.name + ": " + juce::String (f, 1) + " Hz for " + juce::String (claimed, 0));
            }
            check (presets.size() >= 12 && bad.isEmpty(), "Drumlin: " + juce::String (presets.size()) + " presets, each one's lowest drum at its stated pitch within 1 %"
                                                              + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString ("; ") + ")"));
        }

        // ===== C1 to G1 play drums 1 to 8; the face moves the chosen drum and no other
        {
            bool notes = true;
            for (int d = 0; d < dr::drums; ++d)
            {
                auto p = make();
                set (*p, "exact", 1.0f);
                const auto x = hit (*p, 0.5, dr::firstNote + d, 20);
                const double f = dr::sizeToHz (get (*p, "size" + juce::String (d + 1)));
                notes = notes && std::abs (nodalinetest::modeNear (x, f) / f - 1.0) < 0.005;
            }
            auto p = make();
            set (*p, "drum", 2.0f);
            const bool follows = std::abs (get (*p, "size") - get (*p, "size3")) < 1.0e-4f;
            const float before4 = get (*p, "size4");
            set (*p, "size", 20.0f);
            const bool moved = std::abs (get (*p, "size3") - 20.0f) < 0.06f && std::abs (get (*p, "size4") - before4) < 1.0e-6f;
            set (*p, "drum", 0.0f);
            const bool back = std::abs (get (*p, "size") - get (*p, "size1")) < 1.0e-4f;
            check (notes && follows && moved && back, "Drumlin: C1 to G1 play drums 1 to 8 at their sizes' pitch; the face shows the chosen drum's settings and moves that drum only");
        }
    }
}

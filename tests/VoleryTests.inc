// Included by EngineSelfTest.cpp. Group 163: Volery (Miniatures stage 2): a flock of small tones that gathers on the
// note you play. The family's rules are group 150's. Here, its own figures, measured (docs/prompts/BUILD64-MINIATURES.md):
// - Pull at full: every tone within 2 cents of the note after 2 s (64 tones, from wherever eight serials start them),
//   and what is heard is the note, within 2 cents;
// - the level within 1 dB from one tone to 64, as a cloud, half pulled and in unison;
// - every preset's tones a note.

namespace volerytest
{
    namespace fx = tonkori::fx;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0;
    using quintiletest::component;
    using quintiletest::db;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("inst.volery"); }
    inline void set (fx::Processor& p, const juce::String& id, float plain) { quintiletest::set (p, id, plain); }

    inline void tests (te::Engine&, const juce::File&)
    {
        auto p0 = make();
        check (p0 != nullptr && p0->info.kind == fx::Info::Kind::instrument && p0->acceptsMidi() && p0->supportsDoublePrecisionProcessing(),
               "Volery: built in, an instrument, takes MIDI, renders in double precision");
        if (p0 == nullptr) return;
        const double a4 = 440.0;

        // ===== Pull at full: every tone within 2 cents of the note after 2 s; what is heard is the note
        {
            double widest = 0.0, heardWorst = 0.0;
            for (std::uint64_t serial : { 1ull, 0xA5A5ull, 0x123456789ull, 0xDEADBEEFull, 0xC0FFEEull, 0x5EED5EEDull, 0x777ull, 0xFFFF0000FFFFull })
            {
                auto p = make();
                dynamic_cast<fx::Miniature*> (p.get())->setSerial (serial);
                set (*p, "flock", 64.0f); set (*p, "pull", 100.0f); set (*p, "scatter", 100.0f); set (*p, "wind", 100.0f);
                const auto x = instrumentpathtest::play (*p, (int) (2.5 * rate), { { 0, M::noteOn (1, 69, (juce::uint8) 100) } });
                widest = std::max (widest, fx::voleryWidestForTest (*p));
                const int len = (int) (0.2 * rate), gap = (int) (0.1 * rate), from = (int) (2.0 * rate);
                double d = std::arg (component (x, a4, from + gap, len)) - std::arg (component (x, a4, from, len));
                while (d > juce::MathConstants<double>::pi) d -= 2.0 * juce::MathConstants<double>::pi;
                while (d < -juce::MathConstants<double>::pi) d += 2.0 * juce::MathConstants<double>::pi;
                const double heard = a4 + d / (2.0 * juce::MathConstants<double>::pi * gap / rate);
                heardWorst = std::max (heardWorst, std::abs (1200.0 * std::log2 (heard / a4)));
            }
            check (widest <= 2.0 && heardWorst <= 2.0, "Volery: Pull at full, 64 tones from eight serials' starts all within 2 cents of the note after 2 s (widest "
                                                           + juce::String (widest, 3) + " cents; heard at " + juce::String (heardWorst, 3) + " cents)");
        }

        // ===== the level within 1 dB from one tone to 64
        {
            juce::StringArray got;
            double worst = 0.0;
            for (float pull : { 0.0f, 50.0f, 100.0f })
            {
                double reference = 0.0;
                for (int tones : { 1, 2, 8, 32, 64 })
                {
                    auto p = make();
                    set (*p, "flock", (float) tones); set (*p, "pull", pull); set (*p, "exact", 1.0f);
                    std::vector<double> right;
                    const auto x = instrumentpathtest::play (*p, (int) (6.0 * rate), { { 0, M::noteOn (1, 69, (juce::uint8) 100) } }, 512, &right);
                    double e = 0.0;
                    for (size_t i = (size_t) (2.0 * rate); i < x.size(); ++i) e += x[i] * x[i] + right[i] * right[i];
                    const double level = 10.0 * std::log10 (e / (double) (x.size() - (size_t) (2.0 * rate)));
                    if (tones == 1) reference = level;
                    worst = std::max (worst, std::abs (level - reference));
                }
                got.add ("Pull " + juce::String (pull, 0) + " %");
            }
            check (worst <= 1.0, "Volery: the level within 1 dB from one tone to 64, as a cloud, half pulled and in unison (worst " + juce::String (worst, 2) + " dB)");
        }

        // ===== the presets: each one's tones a note
        {
            const auto presets = p0->factoryPresets();
            juce::StringArray bad;
            for (auto& pr : presets)
            {
                const int claimed = pr.description.getIntValue();
                auto p = make();
                p->applyPreset (pr);
                instrumentpathtest::play (*p, 4800, { { 0, M::noteOn (1, 60, (juce::uint8) 90) } });
                const int tones = fx::voleryTonesForTest (*p);
                if (tones != claimed) bad.add (pr.name + ": " + juce::String (tones) + " for " + juce::String (claimed));
            }
            check (presets.size() >= 12 && bad.isEmpty(), "Volery: " + juce::String (presets.size()) + " presets, each with as many tones a note as it says"
                                                              + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString ("; ") + ")"));
        }
    }
}

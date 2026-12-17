// Included by EngineSelfTest.cpp. Group 158: Quintile (Miniatures stage 2), the first Tonkori instrument.
// The family's rules (64-bit, the serial, Recast and Undo, the hands, safe, the face) are group 150's, run on it with a
// phrase of notes. Here, its own figures, measured: in tune within 1 cent from C2 to C6; plucked at the middle, every
// even harmonic dropped 20 dB from the level its odd neighbours set; an open string rings for a note that shares a
// partial with it and stays 20 dB quieter for one that shares none; Decay as stated within 10 %; every preset's
// "Rings ... s" within 10 %; Strum sounds in its block and, let go, the open strings are damped to rest in 0.3 s.
// And the instrument path end to end: a note in a MIDI clip sounds at its own sample through the engine.

namespace quintiletest
{
    namespace fx = tonkori::fx;
    using M = juce::MidiMessage;
    using instrumentpathtest::Event;
    constexpr double rate = 48000.0;

    inline std::unique_ptr<fx::Processor> make()
    {
        auto p = fx::create ("inst.quintile");
        return p;
    }
    inline fx::Instrument* inst (fx::Processor* p) { return dynamic_cast<fx::Instrument*> (p); }
    inline void set (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }
    /** The strings alone: no body, no open strings, Exact (the stated values, as every instance). */
    inline void bare (fx::Processor& p)
    {
        set (p, "body", 0.0f); set (p, "sympathy", 0.0f); set (p, "exact", 1.0f);
    }

    /** The component near f in [from, from + len): its complex amplitude (Hann window). */
    inline std::complex<double> component (const std::vector<double>& x, double f, int from, int len)
    {
        std::complex<double> s;
        double wsum = 0;
        for (int i = 0; i < len && from + i < (int) x.size(); ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (len - 1));
            s += x[(size_t) (from + i)] * w * std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * f * (from + i) / rate);
            wsum += w;
        }
        return s * (2.0 / wsum);
    }
    /** The fundamental's frequency near f: from how its phase moves between two windows 0.2 s apart. */
    inline double frequencyNear (const std::vector<double>& x, double f, int from)
    {
        const int len = (int) (0.1 * rate), gap = (int) (0.2 * rate);
        const double p1 = std::arg (component (x, f, from, len)), p2 = std::arg (component (x, f, from + gap, len));
        double d = p2 - p1;
        while (d > juce::MathConstants<double>::pi) d -= 2.0 * juce::MathConstants<double>::pi;
        while (d < -juce::MathConstants<double>::pi) d += 2.0 * juce::MathConstants<double>::pi;
        return f + d / (2.0 * juce::MathConstants<double>::pi * gap / rate);
    }
    inline double db (double a) { return 20.0 * std::log10 (std::max (1e-30, a)); }

    /** The fundamental's decay time to -60 dB for a held note at f, measured over the first part of its ring. */
    inline double t60 (const std::vector<double>& x, double f, double expected)
    {
        const double span = juce::jlimit (0.1, 1.0, expected * 0.25);
        const int len = (int) (juce::jlimit (0.03, 0.2, expected * 0.05) * rate);
        const int a = (int) (0.1 * rate), b = a + (int) (span * rate);
        const double drop = db (std::abs (component (x, f, a, len))) - db (std::abs (component (x, f, b, len)));
        return drop > 0 ? 60.0 * span / drop : 0.0;
    }

    inline std::vector<double> note (fx::Processor& p, int n, int key, int velocity = 100)
    {
        return instrumentpathtest::play (p, n, { { 0, M::noteOn (1, key, (juce::uint8) velocity) } });
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto p0 = make();
        auto* q0 = inst (p0.get());
        check (p0 != nullptr && q0 != nullptr && p0->info.kind == fx::Info::Kind::instrument && p0->info.category == "Instruments"
                   && p0->supportsDoublePrecisionProcessing() && p0->acceptsMidi(),
               "Quintile: built in, an instrument (listed under Instruments), takes MIDI, renders in double precision");
        if (q0 == nullptr) return;

        // ===== the Strum hand: acts within a block; let go, the open strings are back at rest within 0.3 s
        {
            auto p = make();
            bare (*p);
            set (*p, "sympathy", 50.0f);
            auto* q = inst (p.get());
            p->setPlayConfigDetails (2, 2, rate, 512);
            p->prepareToPlay (rate, 512);
            juce::AudioBuffer<double> buf (2, 512);
            juce::MidiBuffer midi;
            double before = 0, firstBlock = 0, afterRest = 0;
            for (int b = 0; b < 200; ++b)
            {
                if (b == 20) q->hold ("strum", true);
                if (b == 100) q->hold ("strum", false);
                buf.clear();
                p->processBlock (buf, midi);
                const double pk = std::max (buf.getMagnitude (0, 0, 512), buf.getMagnitude (1, 0, 512));
                if (b < 20) before = std::max (before, pk);
                if (b == 20) firstBlock = pk;
                if (b >= 100 + (int) std::ceil (0.30 * rate / 512) + 1) afterRest = std::max (afterRest, pk);
            }
            check (before == 0.0 && firstBlock > 0.001 && afterRest < 1.0e-6,
                   "Quintile: Strum sounds in the block it is held (" + juce::String (firstBlock, 4) + ") and, let go, the open strings are back at rest within 0.3 s ("
                       + juce::String (db (afterRest), 1) + " dB)");
        }

        // ===== in tune within 1 cent from C2 to C6 (Exact, the strings alone)
        {
            double worst = 0;
            juce::String detail;
            for (int key : { 36, 43, 48, 57, 60, 69, 76, 84 })
            {
                auto p = make();
                bare (*p);
                set (*p, "pluck", 0.0f);
                set (*p, "decay", 12.0f);
                const auto x = note (*p, (int) (0.6 * rate), key);
                const double f0 = fx::Instrument::noteHz (key);
                const double f = frequencyNear (x, f0, (int) (0.05 * rate));
                const double c = 1200.0 * std::log2 (f / f0);
                worst = std::max (worst, std::abs (c));
                if (std::abs (c) >= 1.0) detail << " " << juce::MidiMessage::getMidiNoteName (key, true, true, 4) << " " << juce::String (c, 2);
            }
            check (worst < 1.0, "Quintile: in tune within 1 cent from C2 to C6 (worst " + juce::String (worst, 3) + " cent" + detail + ")");
        }

        // ===== plucked at the middle: every even harmonic dropped 20 dB (the build prompt's figure)
        {
            auto p = make();
            bare (*p);
            set (*p, "pluck", 0.0f);
            set (*p, "decay", 10.0f);
            const int key = 48;
            const auto x = note (*p, (int) (0.8 * rate), key);
            const double f0 = fx::Instrument::noteHz (key);
            std::array<double, 8> h {};
            for (int k = 1; k <= 7; ++k) h[(size_t) k] = db (std::abs (component (x, k * f0, (int) (0.1 * rate), (int) (0.5 * rate))));
            // dropped from where the spectrum would put it: the level of its odd neighbours, their mean in dB (a thumb's
            // rounding has a null of its own near the 7th, which says nothing about where the string was plucked)
            double margin = 1e9;
            juce::String each;
            for (int k : { 2, 4, 6 })
            {
                const double drop = 0.5 * (h[(size_t) k - 1] + h[(size_t) k + 1]) - h[(size_t) k];
                margin = std::min (margin, drop);
                each << " H" << k << " " << juce::String (drop, 1);
            }
            check (margin >= 20.0, "Quintile: plucked at the middle, every even harmonic is dropped at least 20 dB from the level its odd neighbours set (dB:"
                                       + each + ")");
        }

        // ===== an open string rings for a note sharing a partial with it, and stays 20 dB quieter for one sharing none
        {
            auto ring = [&] (int key)
            {
                auto p = make();
                bare (*p);
                set (*p, "sympathy", 100.0f);
                p->setPlayConfigDetails (2, 2, rate, 512);
                p->prepareToPlay (rate, 512);
                juce::AudioBuffer<double> buf (2, 512);
                juce::MidiBuffer midi;
                double most = 0;
                for (int b = 0; b < (int) (2.0 * rate / 512); ++b)
                {
                    buf.clear();
                    midi.clear();
                    if (b == 0) midi.addEvent (M::noteOn (1, key, (juce::uint8) 100), 0);
                    p->processBlock (buf, midi);
                    most = std::max (most, fx::quintileOpenStringLevelForTest (*p, 1));     // the open G3 string
                }
                return most;
            };
            const double shared = ring (43), none = ring (49);     // G2 (its 2nd partial is G3), C#3 (no partial near)
            check (shared > 0.0 && db (shared) - db (none) >= 20.0,
                   "Quintile: the open G3 string rings for G2, which shares a partial with it, and stays " + juce::String (db (shared) - db (none), 1)
                       + " dB quieter for C#3, which shares none (20 dB at least)");
        }

        // ===== Decay: C3's fundamental falls 60 dB in the time stated, within 10 %
        {
            juce::StringArray got;
            bool ok = true;
            for (float d : { 0.8f, 2.0f, 4.0f, 9.0f })
            {
                auto p = make();
                bare (*p);
                set (*p, "decay", d);
                const auto x = note (*p, (int) (1.6 * rate), 48);
                const double t = t60 (x, fx::Instrument::noteHz (48), d);
                ok = ok && std::abs (t / d - 1.0) <= 0.10;
                got.add (juce::String (d, 1) + " s: " + juce::String (t, 2));
            }
            check (ok, "Quintile: Decay is how long C3's fundamental takes to fall 60 dB, within 10 % (" + got.joinIntoString ("; ") + ")");
        }

        // ===== the presets: each "Rings ... s" measured on C3 (the strings alone, as the preset sets them)
        {
            const auto presets = p0->factoryPresets();
            juce::StringArray bad;
            int measured = 0;
            for (auto& pr : presets)
            {
                const auto d = pr.description;
                const auto at = d.indexOf ("Rings ");
                if (at < 0) { bad.add (pr.name + ": no Rings figure"); continue; }
                const double claimed = d.substring (at + 6).getDoubleValue();
                auto p = make();
                p->applyPreset (pr);
                set (*p, "body", 0.0f); set (*p, "sympathy", 0.0f); set (*p, "exact", 1.0f);
                const auto x = note (*p, (int) (1.6 * rate), 48);
                const double t = t60 (x, fx::Instrument::noteHz (48), claimed);
                ++measured;
                if (std::abs (t / claimed - 1.0) > 0.10) bad.add (pr.name + ": " + juce::String (t, 2) + " s for " + juce::String (claimed, 2));
            }
            check (presets.size() >= 12 && bad.isEmpty(),
                   "Quintile: " + juce::String (presets.size()) + " presets, each one's \"Rings ... s\" measured on C3 within 10 % (" + juce::String (measured) + " measured"
                       + (bad.isEmpty() ? juce::String() : "; " + bad.joinIntoString ("; ")) + ")");
        }

        // ===== the instrument path end to end: a note in a MIDI clip sounds at its own sample through the engine
        {
            auto edit = engine64test::newSession (engine, dir, "quintile-path", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            int first = -1;
            const int expected = (int) (0.25 * rate);       // beat 0.5 at 120 BPM
            if (t != nullptr)
            {
                auto proc = fx::create ("inst.quintile");
                juce::PluginDescription d;
                proc->fillInPluginDescription (d);
                if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) t->pluginList.insertPlugin (plug, 0, nullptr);
                if (auto clip = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, nullptr))
                    clip->getSequence().addNote (60, te::BeatPosition::fromBeats (0.5), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
                const auto out = dir.getChildFile ("quintile-path.wav");
                if (engine64test::renderIt (engine, *edit, out))
                {
                    std::unique_ptr<juce::AudioFormatReader> r (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (out));
                    if (r != nullptr)
                    {
                        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                        for (int i = 0; i < b.getNumSamples() && first < 0; ++i)
                            for (int c = 0; c < b.getNumChannels(); ++c) if (b.getSample (c, i) != 0.0f) { first = i; break; }
                    }
                }
            }
            check (first == expected, "Instrument path, end to end: a note in a MIDI clip sounds at its own sample through the engine (" + juce::String (first)
                                          + ", for " + juce::String (expected) + ")");
        }
    }
}

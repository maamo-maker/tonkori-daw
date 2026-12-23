// Included by EngineSelfTest.cpp. Lapidary: what the window dims does nothing, and what it leaves lit acts (group 198).
// The owner, 20 Dec: "some of the knobs are either not responsive or my ears are deaf". The audit found Electronics,
// Level at the capsule and Self-noise doing nothing on four or five models, lit all the same. Written before the fix.

namespace lapidarydimtest
{
    namespace fx = tonkori::fx;
    namespace mc = tonkori::fx::mics;

    inline std::vector<double> run (std::function<void (fx::Processor&)> setup)
    {
        auto p = fx::create ("fx.lapidary");
        setup (*p);
        p->setNonRealtime (true);
        p->setPlayConfigDetails (2, 2, 48000.0, 512);
        p->prepareToPlay (48000.0, 512);
        std::vector<double> l (48000), r (48000);
        juce::Random g (198);
        for (size_t i = 0; i < l.size(); ++i)
        {
            const double t = (double) i / 48000.0;
            l[i] = r[i] = 0.0631 * std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * t) + 0.0631 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * t)
                          + 0.003 * (g.nextDouble() * 2.0 - 1.0);
        }
        juce::MidiBuffer midi;
        for (size_t i = 0; i < l.size(); i += 512)
        {
            const int n = (int) std::min<size_t> (512, l.size() - i);
            double* ch[2] { l.data() + i, r.data() + i };
            juce::AudioBuffer<double> buf (ch, 2, n);
            p->processBlock (buf, midi);
        }
        return l;
    }

    inline void set (fx::Processor& p, const char* id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    inline double nullDb (const std::vector<double>& a, const std::vector<double>& b)
    {
        double d = 0, s = 0;
        for (size_t i = 12000; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); s += a[i] * a[i]; }
        return 10.0 * std::log10 (std::max (d, 1.0e-60) / std::max (s, 1.0e-60));
    }

    inline void tests()
    {
        struct C { const char* id; float a, b; };
        const C controls[] = { { "angle", 0, 150 }, { "dist", 100, 3 }, { "spl", 120, 150 }, { "elec", 1, 0 }, { "noise", 0, 1 } };
        int dimmed = 0, lit = 0;
        juce::StringArray deadButLit, liveButDimmed;
        for (int mi = 0; mi < (int) mc::models().size(); ++mi)
        {
            const auto& m = mc::models()[(size_t) mi];
            const auto pat = m.patterns.front().pattern;
            for (auto& c : controls)
            {
                const auto a = run ([&] (fx::Processor& p) { set (p, "mic", (float) mi); set (p, c.id, c.a); if (std::strcmp (c.id, "spl") == 0) set (p, "noise", 1); });
                const auto b = run ([&] (fx::Processor& p) { set (p, "mic", (float) mi); set (p, c.id, c.b); if (std::strcmp (c.id, "spl") == 0) set (p, "noise", 1); });
                const double n = nullDb (a, b);
                if (! mc::controlLive (m, pat, c.id)) { ++dimmed; if (n > -90.0) liveButDimmed.add (m.name + " " + c.id + " (" + juce::String (n, 0) + " dB)"); }
                else { ++lit; if (n < -90.0) deadButLit.add (m.name + " " + c.id); }
            }
        }
        check (liveButDimmed.isEmpty() && dimmed > 10, "Lapidary: each of the " + juce::String (dimmed) + " controls the window dims changes nothing"
                                                         + (liveButDimmed.isEmpty() ? juce::String() : " (these do: " + liveButDimmed.joinIntoString (", ") + ")"));
        check (deadButLit.isEmpty(), "Lapidary: each of the " + juce::String (lit) + " controls left lit changes the sound"
                                     + (deadButLit.isEmpty() ? juce::String() : " (these do not: " + deadButLit.joinIntoString (", ") + ")"));
    }
}

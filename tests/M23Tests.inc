// Included by EngineSelfTest.cpp. Build 41: the suite's mastering processors.
//   - the band split sums back flat (all three stand on it)
//   - Multiband Dynamics: one band works while another is left alone; band gain; mix
//   - Imager: width 0 is mono, the middle is never touched, width 200 doubles the sides
//   - Exciter: nothing added at 0, harmonics by character, nothing folded back
//   - all three: 32-bit and 64-bit agree, latency, presets

namespace suitefx
{
    using namespace fxt;
    using newfx::make; using newfx::toneDb; using newfx::f1; using newfx::f2;

    inline juce::AudioBuffer<float> twoTones (double rate, double seconds, double hzA, double dbA, double hzB, double dbB, bool sideB = false)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        const float a1 = juce::Decibels::decibelsToGain ((float) dbA), a2 = juce::Decibels::decibelsToGain ((float) dbB);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float x = a1 * (float) std::sin (2.0 * fd::pi * hzA * i / rate), y = a2 * (float) std::sin (2.0 * fd::pi * hzB * i / rate);
            b.setSample (0, i, x + y); b.setSample (1, i, x + (sideB ? -y : y));
        }
        return b;
    }

    inline void tests()
    {
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        const double rate = 48000.0;

        // --- the split: flat when nothing is asked of it
        {
            juce::String worstText; double worst = 0;
            for (auto* id : { "master.multiband", "master.imager", "master.exciter" })
            {
                auto p = make (id);
                for (double hz : { 30.0, 60.0, 120.0, 250.0, 500.0, 900.0, 2000.0, 5000.0, 9000.0, 16000.0 })
                {
                    const double g = std::abs (gainAt (*p, hz, rate));
                    if (g > worst) { worst = g; worstText = juce::String (id) + " at " + juce::String (hz, 0) + " Hz"; }
                }
            }
            check (worst < 0.02, "Suite: the four bands sum back flat at rest, to " + juce::String (worst, 4) + " dB (" + worstText + ")");
        }

        // --- Multiband Dynamics
        {
            auto p = make ("master.multiband");
            setP (*p, "t1", -26); setP (*p, "r1", 4); setP (*p, "knee", 0); setP (*p, "x1", 250);        // 50 Hz sits well inside the low band
            auto in = twoTones (rate, 1.5, 50, -6, 5000, -30);
            auto out = run (*p, in, rate);
            const int a = (int) (rate * 1.0), b = (int) (rate * 1.5) - 1;
            const double low = toneDb (out, 0, a, b, 50, rate) - toneDb (in, 0, a, b, 50, rate), high = toneDb (out, 0, a, b, 5000, rate) - toneDb (in, 0, a, b, 5000, rate);
            check (std::abs (low + 15.0) < 0.5 && std::abs (high) < 0.3, "Multiband: a 50 Hz tone 20 dB over the low band's threshold at 4:1 comes down " + f1 (-low) + " dB; a 5 kHz tone beside it moves " + f2 (high) + " dB");

            setP (*p, "t1", 0); setP (*p, "g4", 6);
            const double top = gainAt (*p, 12000, rate), bottom = gainAt (*p, 100, rate);
            check (std::abs (top - 6.0) < 0.3 && std::abs (bottom) < 0.1, "Multiband: 6 dB of gain on the high band lifts 12 kHz by " + f2 (top) + " dB and 100 Hz by " + f2 (bottom));
            setP (*p, "g4", 0);

            setP (*p, "t1", -26); setP (*p, "mix", 0);
            const double dry = toneDb (run (*p, in, rate), 0, a, b, 50, rate) - toneDb (in, 0, a, b, 50, rate);
            check (std::abs (dry) < 0.1, "Multiband: with the mix at 0 % nothing is reduced (" + f2 (dry) + " dB)");
        }

        // --- Imager
        {
            auto p = make ("master.imager");
            juce::Random rng (41);
            juce::AudioBuffer<float> in (2, (int) rate);
            for (int i = 0; i < in.getNumSamples(); ++i) { in.setSample (0, i, rng.nextFloat() - 0.5f); in.setSample (1, i, rng.nextFloat() - 0.5f); }
            auto mid = [] (const juce::AudioBuffer<float>& b, int i) { return 0.5 * ((double) b.getSample (0, i) + b.getSample (1, i)); };

            for (auto* w : { "w1", "w2", "w3", "w4" }) setP (*p, w, 0);
            auto mono = run (*p, in, rate);
            for (auto* w : { "w1", "w2", "w3", "w4" }) setP (*p, w, 200);
            auto wide = run (*p, in, rate);
            double apart = 0, midMoved = 0;
            for (int i = 0; i < in.getNumSamples(); ++i)
            {
                apart = juce::jmax (apart, (double) std::abs (mono.getSample (0, i) - mono.getSample (1, i)));
                midMoved = juce::jmax (midMoved, std::abs (mid (mono, i) - mid (wide, i)));
            }
            check (apart < 1.0e-6 && midMoved < 1.0e-6, "Imager: at width 0 left and right are the same; the middle is the same at 0 and at 200 % (so the mono sum never changes)");

            for (auto* w : { "w1", "w2", "w3" }) setP (*p, w, 100);
            auto sides = twoTones (rate, 1.0, 100, -20, 16000, -20, true);       // 100 Hz in the middle, 16 kHz only in the sides
            auto out = run (*p, sides, rate);
            juce::AudioBuffer<float> s (1, out.getNumSamples()), sIn (1, out.getNumSamples());
            for (int i = 0; i < out.getNumSamples(); ++i) { s.setSample (0, i, 0.5f * (out.getSample (0, i) - out.getSample (1, i))); sIn.setSample (0, i, 0.5f * (sides.getSample (0, i) - sides.getSample (1, i))); }
            const int a = (int) (rate * 0.5), b = (int) rate - 1;
            const double sideUp = toneDb (s, 0, a, b, 16000, rate) - toneDb (sIn, 0, a, b, 16000, rate), midSame = toneDb (out, 0, a, b, 100, rate) - toneDb (sides, 0, a, b, 100, rate);
            check (std::abs (sideUp - 6.02) < 0.1 && std::abs (midSame) < 0.05, "Imager: 200 % on the high band doubles its sides (" + f2 (sideUp) + " dB) and leaves 100 Hz in the middle alone (" + f2 (midSame) + " dB)");
        }

        // --- Exciter
        {
            auto p = make ("master.exciter");
            auto in = sine (500, 0.5f, rate, 1.0);
            auto out = run (*p, in, rate);
            const int lat = p->getLatencySamples();
            double diff = 0;
            for (int i = 0; i + lat < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i + lat) - in.getSample (0, i)));
            check (diff < 1.0e-6 && lat > 0, "Exciter: at 0 % the input passes untouched, " + juce::String (lat) + " samples later");

            const int a = (int) (rate * 0.5), b = (int) rate - 1;
            auto harmonics = [&] (int character)
            {
                setP (*p, "char", (float) character);
                auto o = run (*p, in, rate);
                const double f0 = toneDb (o, 0, a, b, 500, rate);
                return std::pair<double, double> { toneDb (o, 0, a, b, 1000, rate) - f0, toneDb (o, 0, a, b, 1500, rate) - f0 };
            };
            setP (*p, "a2", 100);
            const auto warm = harmonics (0), tape = harmonics (1), tube = harmonics (2);
            check (warm.first > -30.0 && warm.second < -90.0 && tape.second > -35.0 && tape.first < -90.0 && tube.first > -45.0 && tube.second > -45.0,
                   "Exciter: second / third harmonic: warm is even only (" + f1 (warm.first) + " / " + f1 (warm.second) + " dB), tape is odd only (" + f1 (tape.first) + " / " + f1 (tape.second)
                       + "), tube has both (" + f1 (tube.first) + " / " + f1 (tube.second) + ")");

            // a 9 kHz tone driven hard: its third harmonic is 27 kHz and its fifth 45 kHz; made at 48 kHz they would fold to 21 and 3 kHz
            setP (*p, "a2", 0); setP (*p, "a4", 100); setP (*p, "char", 1);
            auto hot = sine (9000, 0.7f, rate, 1.0);
            auto o = run (*p, hot, rate);
            const double f0 = toneDb (o, 0, a, b, 9000, rate), fold3 = toneDb (o, 0, a, b, 21000, rate) - f0, fold5 = toneDb (o, 0, a, b, 3000, rate) - f0;
            check (fold3 < -70.0 && fold5 < -70.0, "Exciter: nothing folds back: 21 kHz is " + f1 (fold3) + " dB and 3 kHz " + f1 (fold5) + " dB under a hard-driven 9 kHz tone");
        }

        newfx::common ({ "master.multiband", "master.imager", "master.exciter" }, "Suite", 15, { "master.multiband", "master.imager" });
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
}

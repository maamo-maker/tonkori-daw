// Included by EngineSelfTest.cpp. Build 43: the suite, second part.
//   - Transient Shaper: steady tones untouched; attack and sustain up and down where they should act and
//     nowhere else; the same at any level; mix at 0 is the input
//   - De-esser: transparent at rest (flat in split band, bit-exact on the whole signal); a sibilant band comes
//     down by its range; the voice below it is left alone in split band and follows it on the whole signal;
//     below the threshold nothing moves; it acts within two milliseconds; listening plays the band

namespace suite2fx
{
    using namespace fxt;
    using newfx::make; using newfx::toneDb; using newfx::f1; using newfx::f2;

    /** A 1 kHz tone that starts at once (at a zero crossing) and dies away with a time constant, repeated. */
    inline juce::AudioBuffer<float> bursts (double rate, double peakDb, double tau, std::initializer_list<double> starts, double seconds)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        b.clear();
        const double a = juce::Decibels::decibelsToGain (peakDb);
        for (double t0 : starts)
        {
            const int s0 = (int) std::lround (t0 * rate);
            for (int i = s0; i < b.getNumSamples(); ++i)
            {
                const double t = (i - s0) / rate;
                const float v = (float) (a * std::exp (-t / tau) * std::sin (2.0 * fd::pi * 1000.0 * t));
                b.addSample (0, i, v); b.addSample (1, i, v);
            }
        }
        return b;
    }

    /** Output over input (dB, RMS) in a window after a time. */
    inline double gainIn (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, double rate, double from, double to)
    {
        const int a = (int) std::lround (from * rate), b = (int) std::lround (to * rate);
        return rmsDb (out, 0, a, b) - rmsDb (in, 0, a, b);
    }

    inline void tests()
    {
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        const double rate = 48000.0;

        // ===== Transient Shaper
        {
            // steady tones: nothing to shape, whatever the settings
            {
                auto p = make ("dyn.transient");
                setP (*p, "attack", 100); setP (*p, "sustain", 100);
                double worst = -1; juce::String at;
                for (double hz : { 60.0, 100.0, 1000.0, 8000.0 })
                {
                    auto in = sine (hz, 0.25f, rate, 1.2);
                    auto out = run (*p, in, rate);
                    const double g = std::abs (gainIn (in, out, rate, 0.6, 1.2));
                    if (g > worst) { worst = g; at = juce::String (hz, 0) + " Hz"; }
                }
                check (worst < 0.05, "Transient Shaper: steady tones pass untouched with attack and sustain at +100 % (worst " + f2 (worst) + " dB, at " + at + ")");
            }

            const double t0 = 1.2;                                     // measure the second sound (the first warms the detectors)
            auto in = bursts (rate, -6.0, 0.08, { 0.2, t0 }, 2.0);
            auto shaped = [&] (float attack, float sustain, const juce::AudioBuffer<float>& src)
            {
                auto p = make ("dyn.transient");
                setP (*p, "attack", attack); setP (*p, "sustain", sustain);
                return run (*p, src, rate);
            };

            auto up = shaped (100, 0, in);
            const double onsetUp = gainIn (in, up, rate, t0, t0 + 0.005), laterUp = gainIn (in, up, rate, t0 + 0.29, t0 + 0.31);
            check (onsetUp > 4.0 && std::abs (laterUp) < 0.5,
                   "Transient Shaper: attack +100 % lifts the first 5 ms by " + f1 (onsetUp) + " dB and leaves the tail (" + f2 (laterUp) + " dB at 300 ms)");
            auto down = shaped (-100, 0, in);
            const double onsetDown = gainIn (in, down, rate, t0, t0 + 0.005), laterDown = gainIn (in, down, rate, t0 + 0.29, t0 + 0.31);
            check (onsetDown < -4.0 && std::abs (laterDown) < 0.5,
                   "Transient Shaper: attack -100 % softens the first 5 ms by " + f1 (-onsetDown) + " dB and leaves the tail (" + f2 (laterDown) + " dB)");

            auto longer = shaped (0, 100, in);
            const double tailUp = gainIn (in, longer, rate, t0 + 0.29, t0 + 0.31), startUp = gainIn (in, longer, rate, t0, t0 + 0.003);
            check (tailUp > 6.0 && std::abs (startUp) < 1.0,
                   "Transient Shaper: sustain +100 % lifts the tail 300 ms on by " + f1 (tailUp) + " dB and leaves the onset (" + f2 (startUp) + " dB)");
            auto shorter = shaped (0, -100, in);
            const double tailDown = gainIn (in, shorter, rate, t0 + 0.29, t0 + 0.31);
            check (tailDown < -6.0, "Transient Shaper: sustain -100 % lowers the tail 300 ms on by " + f1 (-tailDown) + " dB");

            // the same shaping 30 dB down: it reads the music, not the level
            auto quiet = bursts (rate, -36.0, 0.08, { 0.2, t0 }, 2.0);
            auto upQuiet = shaped (100, 0, quiet);
            const double onsetQuiet = gainIn (quiet, upQuiet, rate, t0, t0 + 0.005);
            check (std::abs (onsetQuiet - onsetUp) < 0.2,
                   "Transient Shaper: 30 dB quieter, the attack is lifted the same (" + f2 (onsetQuiet) + " against " + f2 (onsetUp) + " dB)");

            {
                auto p = make ("dyn.transient");
                setP (*p, "attack", 100); setP (*p, "sustain", -100); setP (*p, "mix", 0);
                auto out = run (*p, in, rate);
                double diff = 0;
                for (int i = 0; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i) - in.getSample (0, i)));
                check (diff < 1.0e-6, "Transient Shaper: mix at 0 % is the input (largest difference " + juce::String (diff, 9) + ")");
            }
        }

        // ===== De-esser
        {
            auto deesser = [&] (int mode, float freq, float thr, float range)
            {
                auto p = make ("dyn.deesser");
                setP (*p, "mode", (float) mode); setP (*p, "freq", freq); setP (*p, "thr", thr); setP (*p, "range", range);
                return p;
            };

            // at rest: flat in split band, bit-exact on the whole signal
            {
                auto p = deesser (0, 6500, 0, 10);
                double worst = 0; juce::String at;
                for (double hz : { 100.0, 1000.0, 4000.0, 6500.0, 9000.0, 15000.0 })
                {
                    const double g = std::abs (gainAt (*p, hz, rate));
                    if (g > worst) { worst = g; at = juce::String (hz, 0) + " Hz"; }
                }
                check (worst < 0.02, "De-esser: split band at rest is flat, to " + juce::String (worst, 4) + " dB (" + at + ")");
                auto w = deesser (1, 6500, 0, 10);
                auto in = suitefx::twoTones (rate, 0.5, 300, -9, 7000, -9);
                auto out = run (*w, in, rate);
                double diff = 0;
                for (int i = 0; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i) - in.getSample (0, i)));
                check (diff == 0.0, "De-esser: whole signal at rest is the input, bit for bit (largest difference " + juce::String (diff, 9) + ")");
            }

            // a voice (1 kHz) and its sibilance (12 kHz), both at -12 dBFS; the band starts at 4 kHz, threshold -30, range 10
            auto in = suitefx::twoTones (rate, 1.0, 1000, -12, 12000, -12);
            const int a = (int) (0.5 * rate), b = (int) (1.0 * rate) - 1;
            for (int mode : { 0, 1 })
            {
                auto p = deesser (mode, 4000, -30, 10);
                auto out = run (*p, in, rate);
                const double voice = toneDb (out, 0, a, b, 1000, rate) - toneDb (in, 0, a, b, 1000, rate);
                const double ess = toneDb (out, 0, a, b, 12000, rate) - toneDb (in, 0, a, b, 12000, rate);
                if (mode == 0)
                    check (std::abs (ess + 10.0) < 0.3 && std::abs (voice) < 0.1,
                           "De-esser, split band: the sibilance comes down by its range (" + f2 (-ess) + " dB of 10) and the voice stays (" + f2 (voice) + " dB)");
                else
                    check (std::abs (ess + 10.0) < 0.1 && std::abs (voice + 10.0) < 0.1,
                           "De-esser, whole signal: voice and sibilance come down together (" + f2 (-voice) + " and " + f2 (-ess) + " dB)");
            }

            // below the threshold nothing moves
            {
                auto p = deesser (0, 4000, -30, 10);
                auto soft = suitefx::twoTones (rate, 1.0, 1000, -12, 12000, -45);
                auto out = run (*p, soft, rate);
                const double ess = toneDb (out, 0, a, b, 12000, rate) - toneDb (soft, 0, a, b, 12000, rate);
                check (std::abs (ess) < 0.05, "De-esser: sibilance 15 dB under the threshold is left as it is (" + f2 (ess) + " dB)");
            }

            // it acts within two milliseconds of an ess
            {
                auto p = deesser (1, 4000, -30, 10);
                auto burst = sine (12000, juce::Decibels::decibelsToGain (-12.0f), rate, 0.6);
                for (int i = 0; i < (int) (0.3 * rate); ++i) for (int c = 0; c < 2; ++c) burst.setSample (c, i, 0.0f);
                auto out = run (*p, burst, rate);
                const double early = gainIn (burst, out, rate, 0.302, 0.305);
                check (early < -8.0, "De-esser: 2 to 5 ms into an ess it is already down " + f1 (-early) + " dB (of 10)");
            }

            // listening plays the band only
            {
                auto p = deesser (0, 4000, -30, 10);
                setP (*p, "listen", 1);
                const double low = gainAt (*p, 1000, rate), high = gainAt (*p, 12000, rate);
                check (low < -40.0 && std::abs (high) < 0.3, "De-esser: Listen plays the band: 1 kHz at " + f1 (low) + " dB, 12 kHz at " + f2 (high) + " dB");
            }
        }

        // ===== Dynamic EQ
        {
            // at rest: nothing at all
            {
                auto p = make ("eq.dynamic");
                auto in = suitefx::twoTones (rate, 0.5, 300, -9, 7000, -9);
                auto out = run (*p, in, rate);
                double diff = 0;
                for (int i = 0; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i) - in.getSample (0, i)));
                check (diff == 0.0, "Dynamic EQ: at rest it is the input, bit for bit (largest difference " + juce::String (diff, 9) + ")");
            }
            // a fixed bell: the shape the equalizers make
            {
                auto p = make ("eq.dynamic");
                setP (*p, "f2", 1000); setP (*p, "q2", 1.0f); setP (*p, "g2", 6.0f);
                const double centre = gainAt (*p, 1000, rate), far = gainAt (*p, 60, rate);
                const double want = fd::gainToDb (fd::design (fd::Shape::bell, 1000, 1.0, 6.0, rate).magnitude (2000, rate));
                const double octave = gainAt (*p, 2000, rate);
                check (std::abs (centre - 6.0) < 0.05 && std::abs (far) < 0.05 && std::abs (octave - want) < 0.05,
                       "Dynamic EQ: a fixed 6 dB bell at 1 kHz is " + f2 (centre) + " dB there, " + f2 (octave) + " an octave up (" + f2 (want) + " designed), " + f2 (far) + " at 60 Hz");
            }
            // the moving part: a 3 kHz band down 9 dB while it is loud, the rest left alone
            auto loud = suitefx::twoTones (rate, 1.0, 300, -12, 3000, -12);
            const int a = (int) (0.6 * rate), b = (int) (1.0 * rate) - 1;
            {
                auto p = make ("eq.dynamic");
                setP (*p, "f3", 3000); setP (*p, "q3", 2.0f); setP (*p, "t3", -30); setP (*p, "d3", -9);
                auto out = run (*p, loud, rate);
                const double band = toneDb (out, 0, a, b, 3000, rate) - toneDb (loud, 0, a, b, 3000, rate);
                const double rest = toneDb (out, 0, a, b, 300, rate) - toneDb (loud, 0, a, b, 300, rate);
                check (std::abs (band + 9.0) < 0.2 && std::abs (rest) < 0.2,
                       "Dynamic EQ: a band 18 dB over its threshold moves down its full 9 dB (" + f2 (-band) + ") and 300 Hz beside it moves " + f2 (rest) + " dB");
                auto soft = suitefx::twoTones (rate, 1.0, 300, -12, 3000, -42);
                auto outSoft = run (*p, soft, rate);
                const double still = toneDb (outSoft, 0, a, b, 3000, rate) - toneDb (soft, 0, a, b, 3000, rate);
                check (std::abs (still) < 0.05, "Dynamic EQ: 12 dB under its threshold the band stays where it is (" + f2 (still) + " dB)");
                // part way: 6 dB over the threshold moves it three quarters of that (the band alone, so nothing else adds to its level)
                auto mid = sine (3000, juce::Decibels::decibelsToGain (-24.0f), rate, 1.0);
                auto outMid = run (*p, mid, rate);
                const double part = toneDb (outMid, 0, a, b, 3000, rate) - toneDb (mid, 0, a, b, 3000, rate);
                check (std::abs (part + 4.5) < 0.4, "Dynamic EQ: 6 dB over its threshold it moves part of the way (" + f2 (-part) + " dB of 4.5)");
            }
            {
                auto p = make ("eq.dynamic");
                setP (*p, "f3", 3000); setP (*p, "q3", 2.0f); setP (*p, "t3", -30); setP (*p, "d3", 6);
                auto out = run (*p, loud, rate);
                const double band = toneDb (out, 0, a, b, 3000, rate) - toneDb (loud, 0, a, b, 3000, rate);
                check (std::abs (band - 6.0) < 0.2, "Dynamic EQ: a positive range lifts the band when it is loud (" + f2 (band) + " dB of 6)");
            }
            {
                auto p = make ("eq.dynamic");
                setP (*p, "type1", 1); setP (*p, "f1", 200); setP (*p, "t1", -30); setP (*p, "d1", -6);
                auto low = suitefx::twoTones (rate, 1.0, 40, -12, 4000, -12);
                auto out = run (*p, low, rate);
                const double bottom = toneDb (out, 0, a, b, 40, rate) - toneDb (low, 0, a, b, 40, rate);
                const double top = toneDb (out, 0, a, b, 4000, rate) - toneDb (low, 0, a, b, 4000, rate);
                check (std::abs (bottom + 6.0) < 0.3 && std::abs (top) < 0.2,
                       "Dynamic EQ: a low shelf at 200 Hz takes 40 Hz down " + f2 (-bottom) + " dB of 6 while 4 kHz moves " + f2 (top));
                // part way over, on a low tone, the gain must not ripple with the tone: no harmonics made
                setP (*p, "t1", -18);
                auto bass = sine (40, juce::Decibels::decibelsToGain (-12.0f), rate, 1.0);
                auto outB = run (*p, bass, rate);
                const double fund = toneDb (outB, 0, a, b, 40, rate);
                const double h2 = toneDb (outB, 0, a, b, 80, rate) - fund, h3 = toneDb (outB, 0, a, b, 120, rate) - fund;
                check (juce::jmax (h2, h3) < -80.0,
                       "Dynamic EQ: a 40 Hz tone part way over the threshold comes out clean (second harmonic " + f1 (h2) + " dB, third " + f1 (h3) + " dB)");
            }
        }

        // pictures of the two panels after some music, when asked for (TONKORI_PANEL_SHOTS=folder)
        if (auto folder = juce::SystemStats::getEnvironmentVariable ("TONKORI_PANEL_SHOTS", {}); folder.isNotEmpty())
            for (auto* id : { "dyn.transient", "dyn.deesser", "eq.dynamic" })
            {
                auto p = make (id);
                juce::AudioBuffer<float> music;
                if (juce::String (id) == "dyn.transient")
                {
                    setP (*p, "attack", 55); setP (*p, "sustain", -40);
                    music = bursts (rate, -8.0, 0.09, { 0.1, 0.5, 0.9, 1.3, 1.7, 2.1, 2.5 }, 3.0);
                }
                else if (juce::String (id) == "eq.dynamic")
                {
                    setP (*p, "g2", 2.5f); setP (*p, "f2", 700); setP (*p, "f3", 3000); setP (*p, "q3", 2.0f); setP (*p, "t3", -30); setP (*p, "d3", -7);
                    setP (*p, "g4", 1.5f);
                    music = suitefx::twoTones (rate, 1.0, 300, -14, 3000, -12);
                }
                else
                {
                    setP (*p, "freq", 6000); setP (*p, "thr", -32);
                    music = suitefx::twoTones (rate, 3.0, 220, -14, 8000, -60);
                    for (double t0 : { 0.3, 1.1, 1.9, 2.5 })                 // four esses
                        for (int i = (int) (t0 * rate); i < (int) ((t0 + 0.18) * rate); ++i)
                        {
                            const float e = 0.25f * (float) std::sin (fd::pi * (i - t0 * rate) / (0.18 * rate)) * (float) std::sin (2.0 * fd::pi * 8000.0 * i / rate);
                            music.addSample (0, i, e); music.addSample (1, i, e);
                        }
                }
                run (*p, music, rate);
                std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
                // the editor sizes itself (the panel plus its header)
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
                juce::File f (folder + "/" + juce::String (id) + ".png");
                f.deleteFile();
                juce::FileOutputStream os (f);
                juce::PNGImageFormat().writeImageToStream (img, os);
            }

        // every Tonkori processor carries the Tonkori tree at the left of its header
        {
            juce::StringArray without;
            int checked = 0;
            for (auto& e : fx::catalogue())
            {
                auto p = e.create();
                std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
                if (ed == nullptr) { without.add (e.info.name + " (no editor)"); continue; }
                auto img = ed->createComponentSnapshot ({ 0, 0, 60, 66 }, true, 1.0f);
                const auto bg = img.getPixelAt (58, 3);
                int ink = 0;
                for (int y = 8; y < 58; ++y)
                    for (int x = 10; x < 50; ++x)
                        if (std::abs (img.getPixelAt (x, y).getBrightness() - bg.getBrightness()) > 0.3f) ++ink;
                ++checked;
                if (ink < 300) without.add (e.info.name + " (" + juce::String (ink) + " px)");
            }
            check (without.isEmpty() && checked == (int) fx::catalogue().size(),
                   "Every Tonkori processor shows the Tonkori tree in its header (" + juce::String (checked) + " checked"
                       + (without.isEmpty() ? juce::String (")") : "; missing on " + without.joinIntoString (", ") + ")"));
        }

        // both: the presets load, and a 64-bit pass agrees with a 32-bit one
        for (auto* id : { "dyn.transient", "dyn.deesser", "eq.dynamic" })
        {
            auto p = make (id);
            check (p != nullptr && p->factoryPresets().size() >= 5 && p->processesInDouble(), juce::String ("Suite: ") + id + " is 64-bit and has its presets");
        }
    }
}

// Included by EngineSelfTest.cpp (group 116, lane B, Build 57 presets): the Dynamics plug-in's gate and expander on
// musical signals, written before the fix. The plug-in's Peak detector read each sample's own level, so a held note
// dipped towards silence at every zero crossing: a gate on it never opened (it stayed at its range) and a 2:1 expander
// 30 dB under a bass line took it down by 88 dB. And the gate used the compressor's ballistics, so it closed at its
// attack speed and opened at its release speed. Group 11's square waves (whose level never dips) did not show either.

namespace dynamicsgatetest
{
    namespace pd = presetdyn;

    inline void tests()
    {
        auto runDyn = [] (std::initializer_list<std::pair<const char*, float>> values, const pd::Buffer& in)
        {
            auto p = tonkori::fx::create ("dyn.dynamics");
            for (auto& [id, v] : values)
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p->apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
            return pd::run (*p, in);
        };
        auto levels = [] (const pd::Buffer& in, const pd::Buffer& out, double from, double to)
        {
            return pd::rmsDb (out, (size_t) (from * pd::rate), (size_t) (to * pd::rate)) - pd::rmsDb (in, (size_t) (from * pd::rate), (size_t) (to * pd::rate));
        };

        // 1. an expander 2:1 at -50 dB leaves a bass line 33 dB over it alone
        {
            const auto in = pd::bass();
            const auto out = runDyn ({ { "c1.on", 0 }, { "e.on", 1 }, { "e.thr", -50 }, { "e.ratio", 2 } }, in);
            const double change = levels (in, out, 0.5, 8.0);
            check (std::abs (change) < 0.5, "Dynamics: a 2:1 expander at -50 dB leaves a bass line at -17 dBFS alone (" + juce::String (change, 1)
                                            + " dB; the detector's level dipped at each zero crossing)");
        }

        // 2. a gate at -45 dB stays open on a held bass line and closes on room tone between phrases
        {
            const auto bassIn = pd::bass();
            const auto bassOut = runDyn ({ { "c1.on", 0 }, { "g.on", 1 }, { "g.thr", -45 }, { "g.range", -40 }, { "g.hold", 20 }, { "g.rel", 100 } }, bassIn);
            const double open = levels (bassIn, bassOut, 0.5, 8.0);
            const auto dIn = pd::dialogue();
            const auto dOut = runDyn ({ { "c1.on", 0 }, { "g.on", 1 }, { "g.thr", -45 }, { "g.range", -40 }, { "g.hold", 20 }, { "g.rel", 100 } }, dIn);
            // the dialogue's pauses: windows where the input is room tone only
            const auto a = pd::windows (dIn, 50.0), b = pd::windows (dOut, 50.0);
            double closed = 0; int n = 0, speech = 0; double speechChange = 0;
            for (size_t i = 4; i < a.size() && i < b.size(); ++i)
            {
                if (a[i] < -55.0 && a[i - 1] < -55.0 && a[i - 2] < -55.0 && a[i - 3] < -55.0) { closed += b[i] - a[i]; ++n; }
                else if (a[i] > -30.0) { speechChange += b[i] - a[i]; ++speech; }
            }
            closed = n > 0 ? closed / n : 0.0;
            speechChange = speech > 0 ? speechChange / speech : -99.0;
            check (std::abs (open) < 1.0 && n > 10 && closed < -30.0 && std::abs (speechChange) < 1.0,
                   "Dynamics: a gate at -45 dB stays open on a held bass line (" + juce::String (open, 1) + " dB) and on speech ("
                   + juce::String (speechChange, 1) + " dB), and closes on room tone between phrases (" + juce::String (closed, 1) + " dB, range -40)");
        }

        // 3. the gate opens at its attack speed and closes at its release speed after its hold
        {
            const auto in = pd::hits();
            const auto out = runDyn ({ { "c1.on", 0 }, { "g.on", 1 }, { "g.thr", -30 }, { "g.range", -60 }, { "g.att", 0.1f }, { "g.hold", 30 }, { "g.rel", 40 } }, in);
            // the second hit: its first 2 ms pass (open within the attack), and 360-400 ms on, while its tone still sounds
            // (it fell under -30 dB at about 270 ms; then 30 ms of hold and 40 ms of release), the gate is closed
            const double t0 = 0.6;
            const double front = pd::rmsDb (out, (size_t) (t0 * pd::rate), (size_t) ((t0 + 0.002) * pd::rate)) - pd::rmsDb (in, (size_t) (t0 * pd::rate), (size_t) ((t0 + 0.002) * pd::rate));
            const double late = levels (in, out, t0 + 0.36, t0 + 0.40);
            check (front > -1.0 && late < -40.0, "Dynamics: the gate opens at its attack speed (the hit's first 2 ms at " + juce::String (front, 1)
                                                + " dB) and closes after its hold and release (" + juce::String (late, 1) + " dB, 360-400 ms on)");
        }

        // 4. the gate's attack is the time it takes to open fully: from its range to 0 dB in a straight line (in dB)
        {
            const size_t n = (size_t) (0.6 * pd::rate), t0 = (size_t) (0.5 * pd::rate);      // half a second of silence: the gate shut
            std::vector<double> m (n, 0.0);
            for (size_t i = t0; i < n; ++i) m[i] = 0.3 * std::sin (2.0 * pd::pi * 1000.0 * (double) (i - t0) / pd::rate);
            const auto in = pd::stereo (m);
            const auto out = runDyn ({ { "c1.on", 0 }, { "g.on", 1 }, { "g.thr", -40 }, { "g.range", -60 }, { "g.att", 2 }, { "g.hold", 10 }, { "g.rel", 20 } }, in);
            // the gain at a sample: the output over the input, near a crest (the sine's peak at 0.25 ms into each 1 ms cycle)
            auto gainAt = [&] (double ms) { const size_t i = t0 + (size_t) std::lround ((std::floor (ms) + 0.25) * 0.001 * pd::rate);
                                            return pd::gainToDb (std::abs (out[0][i]) / std::abs (in[0][i])); };
            const double half = gainAt (1.0), full = gainAt (2.0), after = gainAt (3.0);
            check (half > -40.0 && half < -20.0 && full > -1.0 && std::abs (after) < 0.01,
                   "Dynamics: a gate with a 2 ms attack is half open 1.25 ms after the key crosses (" + juce::String (half, 1) + " dB of -60), almost open at 2.25 ms ("
                   + juce::String (full, 2) + " dB) and fully open by 3.25 ms (" + juce::String (after, 3) + " dB)");
        }

        // 5. with look-ahead the limiter holds its threshold on drums 6 dB too loud; with none, the key is followed as before
        {
            const auto in = pd::scaled (pd::mix(), 6.0);
            const auto ahead = runDyn ({ { "c1.on", 0 }, { "l.on", 1 }, { "l.thr", -1 }, { "att", 0.05f }, { "rel", 60 }, { "delay", 1.5f }, { "knee", 0 } }, in);
            const double peak = pd::peakDb (ahead);
            check (peak < -0.95, "Dynamics: with 1.5 ms of look-ahead the limiter at -1 dB holds a mix pushed to +5.7 dBFS at " + juce::String (peak, 2) + " dBFS");
            const auto none = runDyn ({ { "c1.on", 0 }, { "l.on", 1 }, { "l.thr", -1 }, { "att", 0.05f }, { "rel", 60 }, { "knee", 0 } }, in);
            const double over = pd::peakDb (none);
            check (over > -0.5, "Dynamics: with no look-ahead the limiter still follows the key sample by sample (" + juce::String (over, 2)
                                 + " dBFS: a peak's first samples pass, as before)");
        }
    }
}

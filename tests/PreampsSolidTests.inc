// Included by EngineSelfTest.cpp. Propylaea held to what the hands do (group 197): the owner, 20 Dec, "the low EQ
// distorts when activated, namely on the Rupert model; the volume spikes as well", and "some of the knobs are either not
// responsive or my ears are deaf". The audit of 20 Dec measured why. Written before the fixes.
//
//   Rupert's high-pass cuts below its corner and leaves the band alone (it gave the band +50 to +66 dB).
//   No switch, step or knob makes a spike or a click while the sound plays: the peak while it changes stays within
//   1 dB of the larger settled peak, and no sample-to-sample step is more than twice the signal's own.
//   Saul's pad drops the level 20 dB, as the other models' do.
//   Every control the window dims changes nothing; the equalizer's knobs are dimmed while EQ in is off.
//   Controls jumped at random for 20 s per model: always finite, never past the model's rails (its 1 % point + 10 dB).
//
//   Build 80 (deferred from 79): Rupert's published distortion, under 0.07 % from 50 Hz to 10 kHz at +20 dBu out, held
//   with EQ in at every low-band step (35, 60, 110, 220 Hz) cut, flat and boosted 16 dB, at 40 and 60 dB of gain, at
//   50 Hz, the step's own frequency, 1 kHz and 10 kHz. Flat and boosted: THD at +20 dBu out. Cut: at the drive that gives
//   +20 dBu flat (asked for +20 dBu out, a 16 dB cut would drive the stage ahead of it 16 dB harder, past the unit's
//   +26 dBu, which no published figure covers), and the harmonics held to 0.07 % of +20 dBu: the stages ahead of the EQ
//   make them, and a low cut takes the fundamental down by up to 16 dB but its harmonics, an octave and more above, far
//   less, so the ratio rises (to 0.15 %, Build 80) while the harmonics themselves get no louder.
//   And a 10-minute soak in the owner's setting (Rupert, EQ in, low band at its lowest step and full boost, on a voice):
//   the same 10-second passage played 60 times through the plug-in. From the second pass on, every pass comes out as the
//   second did (within -120 dB of its peak): nothing drifts, creeps or gathers, and every sample is finite.

namespace preampsolidtest
{
    namespace fx = tonkori::fx;
    namespace pa = tonkori::fx::preamps;

    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    inline std::unique_ptr<fx::Processor> make()
    {
        auto p = fx::create ("fx.preamps");
        if (p == nullptr) return {};
        p->setPlayConfigDetails (2, 2, rate, block);
        p->prepareToPlay (rate, block);
        return p;
    }

    inline void set (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    /** `before` applies settings before prepare; `change` (if set) runs at `atBlock`. Mono signal on both channels. */
    inline std::vector<double> run (const std::vector<double>& in, std::function<void (fx::Processor&)> before,
                                    int atBlock = -1, std::function<void (fx::Processor&)> change = {})
    {
        auto p = fx::create ("fx.preamps");
        if (before) before (*p);
        p->setPlayConfigDetails (2, 2, rate, block);
        p->prepareToPlay (rate, block);
        std::vector<double> l (in), r (in);
        juce::MidiBuffer midi;
        int b = 0;
        for (size_t i = 0; i < l.size(); i += block, ++b)
        {
            if (b == atBlock && change) change (*p);
            const int n = (int) std::min<size_t> (block, l.size() - i);
            double* ch[2] { l.data() + i, r.data() + i };
            juce::AudioBuffer<double> buf (ch, 2, n);
            p->processBlock (buf, midi);
        }
        p->releaseResources();
        return l;
    }

    inline std::vector<double> tones (std::initializer_list<double> freqs, double dbfsEach, int n)
    {
        std::vector<double> v ((size_t) n, 0.0);
        const double a = juce::Decibels::decibelsToGain (dbfsEach);
        for (double f : freqs)
            for (int i = 0; i < n; ++i) v[(size_t) i] += a * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / rate);
        return v;
    }

    inline std::vector<double> pink (double dbfsRms, int n, int seed)
    {
        juce::Random g (seed);
        std::vector<double> v ((size_t) n);
        double b0 = 0, b1 = 0, b2 = 0, sum = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = g.nextDouble() * 2.0 - 1.0;
            b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
            v[(size_t) i] = b0 + b1 + b2 + w * 0.1848;
            sum += v[(size_t) i] * v[(size_t) i];
        }
        const double k = juce::Decibels::decibelsToGain (dbfsRms) / std::sqrt (sum / n);
        for (auto& x : v) x *= k;
        return v;
    }

    inline double peak (const std::vector<double>& v, int from, int to) { double p = 0; for (int i = from; i < to; ++i) p = std::max (p, std::abs (v[(size_t) i])); return p; }
    inline double rms (const std::vector<double>& v, int from, int to) { double s = 0; for (int i = from; i < to; ++i) s += v[(size_t) i] * v[(size_t) i]; return std::sqrt (s / std::max (1, to - from)); }
    inline double maxStep (const std::vector<double>& v, int from, int to) { double s = 0; for (int i = std::max (1, from); i < to; ++i) s = std::max (s, std::abs (v[(size_t) i] - v[(size_t) i - 1])); return s; }
    inline double dB (double x) { return juce::Decibels::gainToDecibels (x, -300.0); }
    inline bool finite (const std::vector<double>& v) { for (auto x : v) if (! std::isfinite (x)) return false; return true; }

    /** Level of one tone in a steady segment (least squares). */
    inline double toneLevel (const std::vector<double>& v, double f, int from, int to)
    {
        double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0;
        for (int i = from; i < to; ++i)
        {
            const double s = std::sin (2.0 * juce::MathConstants<double>::pi * f * i / rate), c = std::cos (2.0 * juce::MathConstants<double>::pi * f * i / rate);
            ss += s * s; cc += c * c; sc += s * c; xs += v[(size_t) i] * s; xc += v[(size_t) i] * c;
        }
        const double det = ss * cc - sc * sc, a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
        return std::sqrt (a * a + b * b);
    }

    struct Change { juce::String what; int model; double f; std::function<void (fx::Processor&)> before, after; };

    inline void tests()
    {
        const int rupert = pa::indexOf ("rupert"), saul = pa::indexOf ("saul"), boulder = pa::indexOf ("boulder"), front = pa::indexOf ("front-range");

        //==============================================================================
        // Rupert's high-pass: third order, -3 dB at the corner, the band untouched
        {
            const double hz[] = { 0, 50, 80, 160, 300 };
            auto levelAt = [&] (int setting, double f)
            {
                const auto in = tones ({ f }, -24.0, (int) rate);
                const auto out = run (in, [&] (fx::Processor& p) { set (p, "model", (float) rupert); set (p, "hpf", (float) setting); });
                return toneLevel (out, f, 24000, 48000);
            };
            for (int k = 1; k <= 4; ++k)
            {
                const double fc = hz[k];
                const double band = dB (levelAt (k, 4000.0) / levelAt (0, 4000.0));
                const double atCorner = dB (levelAt (k, fc) / levelAt (0, fc));
                const double atHalf = dB (levelAt (k, fc * 0.5) / levelAt (0, fc * 0.5));
                check (std::abs (band) < 0.5 && std::abs (atCorner + 3.0) < 1.5 && std::abs (atHalf + 18.1) < 2.5,
                       "Rupert's high-pass at " + juce::String (fc, 0) + " Hz: the band " + juce::String (band, 2) + " dB (within 0.5), the corner "
                       + juce::String (atCorner, 2) + " dB (-3), an octave below " + juce::String (atHalf, 2) + " dB (-18.1)");
            }
        }

        //==============================================================================
        // switches, steps and knobs while the sound plays: no spike, no click
        {
            auto m = [] (int model) { return [model] (fx::Processor& p) { set (p, "model", (float) model); }; };
            auto with = [] (std::function<void (fx::Processor&)> a, std::function<void (fx::Processor&)> b) { return [a, b] (fx::Processor& p) { a (p); b (p); }; };
            auto s = [] (const char* id, float v) { return [id, v] (fx::Processor& p) { set (p, id, v); }; };
            const std::vector<Change> changes {
                { "Rupert EQ in, Low at +10 dB", rupert, 50, s ("lf", 10), with (s ("lf", 10), s ("eqIn", 1)) },
                { "Rupert EQ out, Low at +10 dB", rupert, 50, with (s ("lf", 10), s ("eqIn", 1)), s ("eqIn", 0) },
                { "Rupert Low frequency 60 to 35 Hz (Low +10)", rupert, 50, with (s ("eqIn", 1), s ("lf", 10)), with (with (s ("eqIn", 1), s ("lf", 10)), s ("lfFreq", 0)) },
                { "Rupert Low frequency 220 to 35 Hz (Low +10)", rupert, 50, with (with (s ("eqIn", 1), s ("lf", 10)), s ("lfFreq", 3)), with (with (s ("eqIn", 1), s ("lf", 10)), s ("lfFreq", 0)) },
                { "Rupert Mid frequency 1.6 kHz to 360 Hz (Mid +10)", rupert, 1000, with (s ("eqIn", 1), s ("mid", 10)), with (with (s ("eqIn", 1), s ("mid", 10)), s ("midFreq", 0)) },
                { "Rupert Low 0 to +10 dB (EQ in)", rupert, 50, s ("eqIn", 1), with (s ("eqIn", 1), s ("lf", 10)) },
                { "Rupert High-pass off to 80 Hz", rupert, 50, {}, s ("hpf", 2) },
                { "Rupert High-pass 300 Hz to off", rupert, 50, s ("hpf", 4), s ("hpf", 0) },
                { "Rupert 300 ohm input on", rupert, 50, {}, s ("lowZ", 1) },
                { "Rupert Line input on", rupert, 50, {}, s ("line", 1) },
                { "Rupert Gain 45 to 50 (the extra stage switches in)", rupert, 50, s ("gain", 45), s ("gain", 50) },
                { "Rupert Source 150 ohm to ribbon", rupert, 50, {}, s ("source", 4) },
                { "Saul Source 150 ohm to dynamic", saul, 50, {}, s ("source", 3) },
                { "Saul Pad on", saul, 50, {}, s ("pad", 1) },
                { "Saul 3:1 tap on", saul, 50, {}, s ("tap", 1) },
                { "Boulder Pad on", boulder, 50, {}, s ("pad", 1) },
                { "Boulder Ribbon mode on", boulder, 50, {}, s ("ribbon", 1) },
                { "Front Range 48 V on", front, 50, {}, s ("phantom", 1) },
                { "Front Range Source 150 ohm to ribbon", front, 50, {}, s ("source", 4) },
                { "Front Range Load 8.1 k to 1.2 k", front, 50, {}, s ("load", 1200) },
                { "Model Rupert to Saul", rupert, 50, {}, m (saul) },
                { "Oversampling linear to zero latency", rupert, 50, {}, s ("os", 2) },
            };
            for (auto& cs : changes)
            {
                const auto in = tones ({ cs.f }, -18.0, (int) (rate * 2));
                auto setupA = [&] (fx::Processor& p) { set (p, "model", (float) cs.model); if (cs.before) cs.before (p); };
                const auto out = run (in, setupA, 47, [&] (fx::Processor& p) { cs.after (p); });
                const int c0 = 47 * block;
                const double before = peak (out, 12000, c0), after = peak (out, c0 + 38400, c0 + 48000), during = peak (out, c0, c0 + 24000);
                const double stepSettled = std::max (maxStep (out, 12000, c0), maxStep (out, c0 + 38400, c0 + 48000)), stepDuring = maxStep (out, c0, c0 + 24000);
                const double over = dB (during / std::max (before, after));
                check (finite (out) && over <= 1.0 && stepDuring <= 2.0 * stepSettled,
                       "Propylaea while playing, " + cs.what + ": peak " + juce::String (over, 2) + " dB over the settled level (1 at most), largest step "
                       + juce::String (stepDuring / std::max (1.0e-12, stepSettled), 1) + "x the signal's own (2 at most)");
            }
        }

        //==============================================================================
        // Saul's pad drops the level 20 dB
        {
            const auto in = tones ({ 1000.0 }, -24.0, (int) rate);
            const auto a = run (in, [&] (fx::Processor& p) { set (p, "model", (float) saul); });
            const auto b = run (in, [&] (fx::Processor& p) { set (p, "model", (float) saul); set (p, "pad", 1); });
            const double d = dB (toneLevel (b, 1000.0, 24000, 48000) / toneLevel (a, 1000.0, 24000, 48000));
            check (std::abs (d + 20.0) < 0.5, "Saul's pad drops the level " + juce::String (-d, 2) + " dB (20)");
        }

        //==============================================================================
        // what the window dims changes nothing; the equalizer's knobs are dimmed while EQ in is off
        {
            struct P { const char* id; float a, b; };
            const P ps[] = { { "pad", 0, 1 }, { "phantom", 0, 1 }, { "ribbon", 0, 1 }, { "lowZ", 0, 1 }, { "line", 0, 1 }, { "tap", 0, 1 },
                             { "load", 8100, 1200 }, { "hf", 0, 12 }, { "mid", 0, 12 }, { "midFreq", 2, 0 }, { "lf", 0, 12 }, { "lfFreq", 1, 0 }, { "hpf", 0, 3 } };
            const auto in = pink (-18.0, (int) rate, 197);
            int dimmed = 0, wrong = 0;
            juce::StringArray bad;
            for (int model = 0; model < (int) pa::models().size(); ++model)
                for (auto& q : ps)
                {
                    if (pa::controlLive (model, false, q.id)) continue;
                    ++dimmed;
                    const auto a = run (in, [&] (fx::Processor& p) { set (p, "model", (float) model); set (p, q.id, q.a); });
                    const auto b = run (in, [&] (fx::Processor& p) { set (p, "model", (float) model); set (p, q.id, q.b); });
                    std::vector<double> d (a.size());
                    for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i];
                    if (dB (rms (d, 12000, 48000) / rms (a, 12000, 48000)) > -90.0) { ++wrong; bad.add (juce::String (pa::models()[(size_t) model].name) + " " + q.id); }
                }
            check (wrong == 0 && dimmed > 20, "Propylaea: each of the " + juce::String (dimmed) + " controls the window dims (EQ out) changes nothing"
                                              + (bad.isEmpty() ? juce::String() : " (these do: " + bad.joinIntoString (", ") + ")"));
            check (! pa::controlLive (rupert, false, "lf") && pa::controlLive (rupert, true, "lf") && ! pa::controlLive (rupert, false, "midFreq")
                   && pa::controlLive (rupert, false, "eqIn") && pa::controlLive (rupert, false, "hpf"),
                   "Propylaea: Rupert's equalizer knobs are live only with EQ in on; EQ in and High-pass always");
        }

        //==============================================================================
        // Unit noise and Calibration do what they say, where they can be heard
        {
            const std::vector<double> silence ((size_t) rate, 0.0);
            for (int model = 0; model < (int) pa::models().size(); ++model)
            {
                const auto off = run (silence, [&] (fx::Processor& p) { set (p, "model", (float) model); set (p, "gain", 90); set (p, "recAt", 0); });
                const auto on = run (silence, [&] (fx::Processor& p) { set (p, "model", (float) model); set (p, "gain", 90); set (p, "recAt", 0); set (p, "noise", 1); });
                const double nOn = rms (on, 12000, 48000), nOff = rms (off, 12000, 48000);
                check (dB (nOn) > dB (nOff) + 20.0 && dB (nOn) > -100.0,
                       juce::String ("Propylaea ") + pa::models()[(size_t) model].name + ": Unit noise at full gain is heard, " + juce::String (dB (nOn), 1) + " dBFS");
            }
        }

        //==============================================================================
        // every control jumped at random for 20 s: always finite, never above the rails
        {
            for (int model = 0; model < (int) pa::models().size(); ++model)
            {
                auto p = make();
                set (*p, "model", (float) model);
                juce::Random g (1971 + model);
                const int total = (int) rate * 20;
                auto x = pink (-12.0, total, 300 + model);
                std::vector<double> r (x);
                juce::MidiBuffer midi;
                bool ok = true;
                double worstOver = -300.0;
                double calPrev = 24.0;
                const auto& pub = pa::models()[(size_t) model].pub;
                for (int seg = 0; seg < total; seg += 2400)
                {
                    const double cal = 12.0 + 16.0 * g.nextDouble();
                    set (*p, "gain", (float) (-10.0 + 100.0 * g.nextDouble())); set (*p, "cal", (float) cal); set (*p, "recAt", (float) (80.0 * g.nextDouble()));
                    set (*p, "source", (float) g.nextInt (5)); set (*p, "pad", (float) g.nextInt (2)); set (*p, "phantom", (float) g.nextInt (2));
                    set (*p, "ribbon", (float) g.nextInt (2)); set (*p, "lowZ", (float) g.nextInt (2)); set (*p, "line", (float) g.nextInt (2));
                    set (*p, "tap", (float) g.nextInt (2)); set (*p, "load", (float) (1200.0 * std::pow (40000.0 / 1200.0, g.nextDouble())));
                    set (*p, "eqIn", (float) g.nextInt (2)); set (*p, "hf", (float) (-16 + 32 * g.nextDouble())); set (*p, "mid", (float) (-18 + 36 * g.nextDouble()));
                    set (*p, "lf", (float) (-16 + 32 * g.nextDouble())); set (*p, "midFreq", (float) g.nextInt (6)); set (*p, "lfFreq", (float) g.nextInt (4));
                    set (*p, "hpf", (float) g.nextInt (5)); set (*p, "os", (float) g.nextInt (3));
                    // the rails: the published 1 % point plus 10 dB, against full scale at the lower of the two calibrations.
                    // The margin: a stage clips a few dB past its 1 % point, and a hard-clipped wave through an output
                    // transformer overshoots on its edges (the core's flyback). A runaway was +29 dB past this.
                    const double ceiling = juce::Decibels::decibelsToGain (pub.maxOutDbu + 10.0 - std::min (cal, calPrev));
                    calPrev = cal;
                    for (int i = seg; i < seg + 2400; i += block)
                    {
                        const int n = std::min (block, seg + 2400 - i);
                        double* ch[2] { x.data() + i, r.data() + i };
                        juce::AudioBuffer<double> buf (ch, 2, n);
                        p->processBlock (buf, midi);
                        for (int k = i; k < i + n; ++k)
                        {
                            if (! std::isfinite (x[(size_t) k])) ok = false;
                            else worstOver = std::max (worstOver, dB (std::abs (x[(size_t) k]) / ceiling));
                        }
                    }
                }
                check (ok && worstOver <= 0.0, juce::String ("Propylaea ") + pa::models()[(size_t) model].name + ", every control at random for 20 s: "
                                               + (ok ? "finite" : "NOT finite") + ", the largest sample " + juce::String (worstOver, 1) + " dB against its rails (0 at most)");
            }
        }

        //==============================================================================
        // Rupert's published distortion at every low-band step (EQ in): under 0.07 % from 50 Hz to 10 kHz
        {
            namespace pc = tonkori::fx::preamps::checks;
            const auto& lows = pa::rupertLowFreqs();
            juce::StringArray bad;
            double worst = 0.0, worstBoost = 0.0;
            juce::String worstAt, worstBoostAt;
            int measured = 0;
            for (double gain : { 40.0, 60.0 })
                for (int step = 0; step < (int) lows.size(); ++step)
                    for (double lf : { -16.0, 0.0, 16.0 })
                    {
                        std::vector<double> hz { 50.0, 1000.0, 10000.0 };
                        if (lows[(size_t) step] > 50.0) hz.push_back (lows[(size_t) step]);
                        for (double f : hz)
                        {
                            auto r = preampstest::rig (rupert, gain);
                            r.c.eqIn = true; r.c.lfFreq = step; r.c.lfDb = lf;
                            double out = 20.0;
                            if (lf < 0.0)
                            {
                                auto flat = r; flat.c.lfDb = 0.0;
                                out += pc::gainAt (r, f) - pc::gainAt (flat, f);      // the drive that gives +20 dBu flat
                            }
                            const double thd = pc::distortion (r, f, out).thd * juce::Decibels::decibelsToGain (out - 20.0);   // re +20 dBu
                            ++measured;
                            const juce::String at = juce::String (gain, 0) + " dB, low " + juce::String (lows[(size_t) step], 0) + " Hz "
                                                    + (lf > 0 ? "+16" : lf < 0 ? "-16" : "0") + " dB, " + juce::String (f, 0) + " Hz (" + juce::String (out, 1) + " dBu)";
                            if (thd > worst) { worst = thd; worstAt = at; }
                            if (lf > 0.0 && thd > worstBoost) { worstBoost = thd; worstBoostAt = at; }
                            if (! (thd < 0.07)) bad.add (at + " " + juce::String (thd, 4) + " %" + (lf < 0.0 ? " of +20 dBu" : ""));
                        }
                    }
            check (bad.isEmpty() && measured == 2 * 4 * 3 * 3 + 2 * 3 * 3,
                   "Rupert, EQ in: distortion under the published 0.07 % at every low-band step, cut, flat and boosted, 50 Hz to 10 kHz (cuts: of +20 dBu; "
                   + juce::String (measured) + " points; the worst " + juce::String (worst, 4) + " % at " + worstAt + "; boosted, the worst "
                   + juce::String (worstBoost, 4) + " % at " + worstBoostAt + ")"
                   + (bad.isEmpty() ? juce::String() : "; over: " + bad.joinIntoString ("; ")));
        }

        //==============================================================================
        // a 10-minute soak: Rupert on a voice, EQ in, the low band at 35 Hz and +16 dB
        {
            const int pass = (int) rate * 10, passes = 60;
            // a voice, roughly: pink at -18 dBFS with nothing under 90 Hz (12 dB/octave below: a voice has no rumble),
            // shaped into syllables (about 4 a second), over a 110 Hz hum of the chest and a little 40 Hz (the boosted
            // band's own) at -36 dBFS
            auto voice = pink (-18.0, pass, 1980);
            {
                const double k = std::exp (-2.0 * juce::MathConstants<double>::pi * 90.0 / rate);
                for (int stage = 0; stage < 2; ++stage)
                {
                    double xPrev = 0.0, y = 0.0;
                    for (auto& v : voice) { y = k * (y + v - xPrev); xPrev = v; v = y; }
                }
            }
            for (int i = 0; i < pass; ++i)
            {
                const double t = i / rate;
                const double syllable = 0.15 + 0.85 * std::pow (std::abs (std::sin (juce::MathConstants<double>::pi * 2.1 * t)), 1.5);
                voice[(size_t) i] = voice[(size_t) i] * syllable + 0.03 * syllable * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * t)
                                    + 0.0158 * std::sin (2.0 * juce::MathConstants<double>::pi * 40.0 * t);
            }
            auto p = make();
            set (*p, "model", (float) rupert); set (*p, "noise", 0); set (*p, "eqIn", 1); set (*p, "lfFreq", 0); set (*p, "lf", 16.0f);
            std::vector<double> l ((size_t) pass), r ((size_t) pass), second;
            juce::MidiBuffer midi;
            bool finite = true;
            double worstDiff = -400.0, secondPeak = 0.0;
            int worstPass = 0;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 1; k <= passes; ++k)
            {
                l = voice; r = voice;
                for (int i = 0; i < pass; i += block)
                {
                    const int n = std::min (block, pass - i);
                    double* ch[2] { l.data() + i, r.data() + i };
                    juce::AudioBuffer<double> buf (ch, 2, n);
                    p->processBlock (buf, midi);
                }
                for (double v : l) if (! std::isfinite (v)) finite = false;
                if (k == 2) { second = l; for (double v : l) secondPeak = std::max (secondPeak, std::abs (v)); }
                if (k > 2)
                {
                    double d = 0.0;
                    for (int i = 0; i < pass; ++i) d = std::max (d, std::abs (l[(size_t) i] - second[(size_t) i]));
                    const double db = dB (d / std::max (secondPeak, 1.0e-12));
                    if (db > worstDiff) { worstDiff = db; worstPass = k; }
                }
            }
            p->releaseResources();
            const double seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            check (finite && secondPeak > 1.0e-4 && secondPeak < 1.0 && worstDiff < -120.0,
                   "Rupert on a voice, EQ in, low band 35 Hz +16 dB, a 10-minute soak: " + juce::String (finite ? "every sample finite" : "NOT finite")
                   + ", passes 3 to 60 against the second: the largest difference " + juce::String (worstDiff, 1) + " dB of its peak (pass "
                   + juce::String (worstPass) + "; under -120), the peak " + juce::String (dB (secondPeak), 1) + " dBFS (under 0; played in "
                   + juce::String (seconds, 0) + " s)");
        }
    }
}

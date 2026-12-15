// Included by EngineSelfTest.cpp. Build 57, lane C: the EQ, strip and stereo presets measured against what their
// descriptions say (group 117). Written before the presets.
//
// Every factory preset of lane C's thirteen plug-ins is loaded as the app loads it (applyFactoryPreset) and measured.
// A description's first sentence holds its claims, separated by semicolons; the test reads them and measures each:
//   EQs and the strips' EQ   "HP 90 Hz" (3 dB down there), "LP 10 kHz", "notch 60 Hz" (20 dB down at least),
//                            "-2.5 dB at 300 Hz", "+2 dB above 10 kHz" and "-3 dB below 150 Hz" (shelves: half the gain
//                            there, the whole two octaves on, within 25 Hz to 16 kHz). A stepped sine sweep: a steady
//                            tone at each named frequency, demodulated at that frequency so harmonics do not count;
//                            within 0.5 dB. The strips are measured with their dynamics off.
//   Dynamic EQ               the same at -60 dBFS (under every threshold); "-6 dB at 7.5 kHz when loud" at -6 dBFS.
//   Strips with dynamics     pink noise from 20 Hz at -18 dBFS RMS (EBU R68 alignment), the whole preset on: the output's
//                            level within 1 dB of the input's, or of "level +2 dB" where the description says so. A gate
//                            or expander alone passes at unity when open, and steady noise is not what it opens for, so
//                            such a preset is measured with it off. Desk Dynamics shares the Desk's presets and words: its
//                            dynamics alone at unity; where the Desk states a level (the whole channel's), listed only.
//   Match EQ                 "40% of the difference, 80 Hz to 12 kHz, at most 9 dB": a known difference between the
//                            spectra (a straight tilt), and the correction measured: the amount half an octave either
//                            side of the middle, the range on a steep tilt, nothing an octave outside the limits.
//   MS Encoder               "mid 0 dB; side +3 dB" (or "off"), from a pure mid tone and a pure side tone.
//   Imager                   "side -1 dB at 2 kHz", "mono below 120 Hz" (side 20 dB down at a quarter of it), from a
//                            side-only tone.
//   Spot Aligner             "L 11.7 ms; R 12.9 ms; R -1.5 dB": each output's delay from an impulse (within 0.1 ms) and
//                            its level from a 200 Hz tone (within 0.5 dB).
// A claim with a frequency that the test cannot read fails, so nothing passes unread. Items without one (a ratio,
// "auto gain") are information. Also: the counts docs/PRESETS.md asks for, and every EQ preset with settings carries a
// claim.

namespace presetseqtest
{
    namespace fx = tonkori::fx;
    using fxt::run; using fxt::sine;

    constexpr double rate = 48000.0, matchRate = 96000.0;

    inline juce::String norm (juce::String s) { return s.replace (juce::CharPointer_UTF8 ("\xe2\x88\x92"), "-").trim(); }

    /** "+2.5 dB", "-3 dB", "0 dB" (the minus sign or a hyphen). */
    inline bool parseDb (juce::String s, double& out)
    {
        s = norm (s);
        if (! s.endsWithIgnoreCase ("dB")) return false;
        s = s.dropLastCharacters (2).trim();
        if (s.isEmpty() || ! s.containsOnly ("+-.0123456789")) return false;
        out = s.getDoubleValue();
        return true;
    }

    /** "90 Hz", "3.5 kHz". */
    inline bool parseHz (juce::String s, double& out)
    {
        s = norm (s);
        double scale = 1.0;
        if (s.endsWithIgnoreCase ("kHz")) { scale = 1000.0; s = s.dropLastCharacters (3); }
        else if (s.endsWithIgnoreCase ("Hz")) s = s.dropLastCharacters (2);
        else return false;
        s = s.trim();
        if (s.isEmpty() || ! s.containsOnly (".0123456789")) return false;
        out = s.getDoubleValue() * scale;
        return out > 0.0;
    }

    /** The first sentence (up to a full stop followed by a space or the end; "3.5 kHz" is not one). */
    inline juce::StringArray claimItems (const juce::String& description)
    {
        const auto d = norm (description);
        int end = d.length();
        for (int i = 0; i < d.length(); ++i)
            if (d[i] == '.' && (i + 1 == d.length() || d[i + 1] == ' ')) { end = i; break; }
        juce::StringArray items;
        for (auto s : juce::StringArray::fromTokens (d.substring (0, end), ";", "")) if (s.trim().isNotEmpty()) items.add (s.trim());
        return items;
    }

    struct Claim
    {
        enum Kind { point, highPass, lowPass, notch, lowShelf, highShelf, loud, level } kind = point;
        double hz = 0, db = 0;
        juce::String text;
    };

    /** The EQ claims of a description; bad gets the items with a frequency that could not be read. */
    inline std::vector<Claim> eqClaims (const juce::String& description, juce::StringArray& bad)
    {
        std::vector<Claim> out;
        for (auto item : claimItems (description))
        {
            Claim c; c.text = item;
            const auto low = item.toLowerCase();
            if (low.startsWith ("level "))
            {
                c.kind = Claim::level;
                if (! parseDb (item.substring (6), c.db)) bad.add (item); else out.push_back (c);
                continue;
            }
            if (! low.contains ("hz")) continue;                                        // information: a ratio, "auto gain"
            bool ok = false;
            auto rest = [&] (int from) { return item.substring (from); };
            if (low.startsWith ("hp "))         { c.kind = Claim::highPass; c.db = -3.0; ok = parseHz (rest (3), c.hz); }
            else if (low.startsWith ("lp "))    { c.kind = Claim::lowPass;  c.db = -3.0; ok = parseHz (rest (3), c.hz); }
            else if (low.startsWith ("notch ")) { c.kind = Claim::notch; ok = parseHz (rest (6), c.hz); }
            else if (low.contains (" when loud"))
            {
                c.kind = Claim::loud;
                const auto s = item.upToFirstOccurrenceOf (" when loud", false, true);
                ok = parseDb (s.upToFirstOccurrenceOf (" at ", false, true), c.db) && parseHz (s.fromFirstOccurrenceOf (" at ", false, true), c.hz);
            }
            else if (low.contains (" above "))
            {
                c.kind = Claim::highShelf;
                ok = parseDb (item.upToFirstOccurrenceOf (" above ", false, true), c.db) && parseHz (item.fromFirstOccurrenceOf (" above ", false, true), c.hz);
            }
            else if (low.contains (" below "))
            {
                c.kind = Claim::lowShelf;
                ok = parseDb (item.upToFirstOccurrenceOf (" below ", false, true), c.db) && parseHz (item.fromFirstOccurrenceOf (" below ", false, true), c.hz);
            }
            else if (low.contains (" at "))
            {
                c.kind = Claim::point;
                ok = parseDb (item.upToFirstOccurrenceOf (" at ", false, true), c.db) && parseHz (item.fromFirstOccurrenceOf (" at ", false, true), c.hz);
            }
            if (ok) out.push_back (c); else bad.add (item);
        }
        return out;
    }

    struct Point { double hz, want; bool notch; juce::String claim; };
    inline std::vector<Point> pointsOf (const std::vector<Claim>& claims, bool loud)
    {
        std::vector<Point> p;
        for (auto& c : claims)
        {
            if ((c.kind == Claim::loud) != loud || c.kind == Claim::level) continue;
            switch (c.kind)
            {
                case Claim::point: case Claim::highPass: case Claim::lowPass: case Claim::loud: p.push_back ({ c.hz, c.db, false, c.text }); break;
                case Claim::notch:     p.push_back ({ c.hz, 0.0, true, c.text }); break;
                case Claim::lowShelf:  p.push_back ({ c.hz, c.db * 0.5, false, c.text }); p.push_back ({ std::max (c.hz / 4.0, 25.0), c.db, false, c.text }); break;
                case Claim::highShelf: p.push_back ({ c.hz, c.db * 0.5, false, c.text }); p.push_back ({ std::min (c.hz * 4.0, 16000.0), c.db, false, c.text }); break;
                case Claim::level: break;
            }
        }
        return p;
    }

    /** A steady tone through the processor (stereo in), demodulated at its own frequency on one output channel over
        whole cycles after it settles; the gain in dB against the tone's amplitude. inL and inR scale each input channel. */
    inline double toneDb (fx::Processor& p, double hz, double sampleRate, double peakDbfs, int outChannel = 0, double inL = 1.0, double inR = 1.0, double seconds = 1.0)
    {
        const float amp = (float) juce::Decibels::decibelsToGain (peakDbfs);
        auto in = sine (hz, amp, sampleRate, seconds);
        in.applyGain (0, 0, in.getNumSamples(), (float) inL);
        in.applyGain (1, 0, in.getNumSamples(), (float) inR);
        auto out = run (p, in, sampleRate);
        const int cycles = std::max (4, (int) std::floor (0.3 * hz));
        const int len = std::min ((int) std::round (cycles * sampleRate / hz), out.getNumSamples() / 2), from = out.getNumSamples() - len;
        double si = 0, co = 0;
        for (int i = from; i < out.getNumSamples(); ++i)
        {
            const double ph = 2.0 * juce::MathConstants<double>::pi * hz * i / sampleRate;
            si += out.getSample (outChannel, i) * std::sin (ph); co += out.getSample (outChannel, i) * std::cos (ph);
        }
        return juce::Decibels::gainToDecibels (2.0 * std::sqrt (si * si + co * co) / len / amp, -200.0);
    }

    /** A tone's mid and side through a stereo processor: in M/S terms on both sides (M = (L+R)/sqrt 2, S = (L-R)/sqrt 2). */
    inline std::pair<double, double> midSideOut (fx::Processor& p, double hz, double inL, double inR, double peakDbfs = -12.0)
    {
        const float amp = (float) juce::Decibels::decibelsToGain (peakDbfs);
        auto in = sine (hz, amp, rate, 0.5);
        in.applyGain (0, 0, in.getNumSamples(), (float) inL);
        in.applyGain (1, 0, in.getNumSamples(), (float) inR);
        auto out = run (p, in, rate);
        const int len = (int) std::round (std::floor (0.15 * hz) * rate / hz), from = out.getNumSamples() - len;
        auto demod = [&] (double wl, double wr)
        {
            double si = 0, co = 0;
            for (int i = from; i < out.getNumSamples(); ++i)
            {
                const double x = wl * out.getSample (0, i) + wr * out.getSample (1, i), ph = 2.0 * juce::MathConstants<double>::pi * hz * i / rate;
                si += x * std::sin (ph); co += x * std::cos (ph);
            }
            return 2.0 * std::sqrt (si * si + co * co) / len / amp;
        };
        const double r2 = std::sqrt (0.5);
        return { demod (r2, r2), demod (r2, -r2) };
    }

    /** Pink noise (Kellet's filter on white noise), stereo, scaled to an RMS level. */
    inline juce::AudioBuffer<float> pink (double sampleRate, double seconds, double rmsDbfs, int seed)
    {
        juce::AudioBuffer<float> b (2, (int) (sampleRate * seconds));
        juce::Random r (seed);
        for (int c = 0; c < 2; ++c)
        {
            double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double w = r.nextFloat() * 2.0 - 1.0;
                b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
                b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
                b.setSample (c, i, (float) (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362)); b6 = w * 0.115926;
            }
        }
        // band-limited to 20 Hz and up, as measurement pink noise is (the filter's own content below 20 Hz is not programme)
        for (int c = 0; c < 2; ++c)
        {
            tonkori::fx::dsp::Biquad hp;
            hp.c = tonkori::fx::dsp::design (tonkori::fx::dsp::Shape::highPass, 20.0, 0.7071, 0.0, sampleRate);
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, (float) hp.process (b.getSample (c, i)));
        }
        double ms = 0;
        for (int c = 0; c < 2; ++c) { const double x = b.getRMSLevel (c, 0, b.getNumSamples()); ms += x * x * 0.5; }
        b.applyGain ((float) (juce::Decibels::decibelsToGain (rmsDbfs) / std::sqrt (ms)));
        return b;
    }

    /** Output level minus input level (dB), pink noise at -18 dBFS RMS, over the last 4 of 12 seconds (the Channel Strip's
        auto gain follows over 3 s). */
    inline double levelChangeDb (fx::Processor& p)
    {
        static const auto in = pink (rate, 12.0, -18.0, 117);
        auto out = run (p, in, rate);
        const int from = (int) (8.0 * rate), n = in.getNumSamples() - from;
        double i2 = 0, o2 = 0;
        for (int c = 0; c < 2; ++c)
        {
            const double a = in.getRMSLevel (c, from, n), b = out.getRMSLevel (c, from, n);
            i2 += a * a; o2 += b * b;
        }
        return 10.0 * std::log10 (o2 / i2);
    }

    /** Match EQ: a source spectrum and a reference written into its state, as a capture leaves them. */
    inline void teachSpectra (fx::Processor& p, const std::function<double (double)>& referenceMinusSource)
    {
        constexpr int gridSize = 288; constexpr double gridLow = 10.0;
        std::vector<float> src ((size_t) gridSize, 0.0f), ref ((size_t) gridSize);
        for (int i = 0; i < gridSize; ++i) ref[(size_t) i] = (float) referenceMinusSource (gridLow * std::pow (2.0, i / 24.0));
        auto enc = [] (const std::vector<float>& v) { return juce::MemoryBlock (v.data(), v.size() * sizeof (float)).toBase64Encoding(); };
        juce::ValueTree t ("Extra");
        for (auto [n, v] : { std::pair<const char*, std::vector<float>*> { "source", &src }, { "reference", &ref } })
        {
            const juce::String s (n);
            t.setProperty (s, enc (*v), nullptr); t.setProperty (s + "Seconds", 10.0, nullptr);
            t.setProperty (s + "Top", 40000.0, nullptr); t.setProperty (s + "Name", "test", nullptr);
        }
        p.readExtraState (t);
    }

    /** "40% of the difference, 80 Hz to 12 kHz, at most 9 dB" */
    struct MatchClaim { double amount = -1, lowHz = 0, highHz = 0, rangeDb = 0; };
    inline bool parseMatch (const juce::String& d, MatchClaim& m)
    {
        auto items = juce::StringArray::fromTokens (norm (d).upToFirstOccurrenceOf (". ", false, false), ",", "");
        if (items.size() < 3) return false;
        m.amount = items[0].upToFirstOccurrenceOf ("%", false, false).trim().getDoubleValue() / 100.0;
        const auto span = items[1].trim();
        if (! parseHz (span.upToFirstOccurrenceOf (" to ", false, false), m.lowHz) || ! parseHz (span.fromFirstOccurrenceOf (" to ", false, false), m.highHz)) return false;
        return parseDb (items[2].trim().fromFirstOccurrenceOf ("at most ", false, true), m.rangeDb) && m.amount > 0.0;
    }

    inline void setIf (fx::Processor& p, const char* id, float v)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
    }
    inline void load (fx::Processor& p, const fx::Preset& pr) { p.resetToDefaults(); p.applyFactoryPreset (pr); }

    inline juce::String f1 (double x) { return juce::String (x, 1); }
    inline juce::String f2 (double x) { return juce::String (x, 2); }

    inline void tests (const juce::File& dir)
    {
        juce::ignoreUnused (dir);
        struct Family { const char* id; int atLeast; };
        const Family fams[] { { "eq.parametric", 30 }, { "eq.precision", 30 }, { "eq.graphic", 16 }, { "eq.passive", 30 }, { "eq.dynamic", 30 },
                              { "eq.match", 16 }, { "strip.channel", 30 }, { "strip.desk", 30 }, { "strip.deskEq", 30 }, { "strip.deskDyn", 30 },
                              { "spatial.ms", 16 }, { "master.imager", 16 }, { "spatial.spot", 16 } };

        juce::StringArray counts, short_;
        for (auto& f : fams)
        {
            auto p = fx::create (f.id);
            const int n = p != nullptr ? (int) p->factoryPresets().size() : 0;
            counts.add (juce::String (f.id) + " " + juce::String (n));
            if (n < f.atLeast) short_.add (juce::String (f.id) + " " + juce::String (n) + " of " + juce::String (f.atLeast));
        }
        check (short_.isEmpty(), "EQ, strip and stereo presets: as many as docs/PRESETS.md asks (" + counts.joinIntoString (", ") + ")"
                                     + (short_.isEmpty() ? juce::String() : ": short: " + short_.joinIntoString ("; ")));

        // ---- the EQ curves: the four EQs, the strips' EQ (dynamics off), the Desk EQ module
        for (auto id : { "eq.parametric", "eq.precision", "eq.graphic", "eq.passive", "strip.channel", "strip.desk", "strip.deskEq" })
        {
            auto p = fx::create (id);
            int presets = 0, points = 0; double worst = 0; juce::String worstAt;
            juce::StringArray fails, unread, unclaimed;
            for (auto& pr : p->factoryPresets())
            {
                juce::StringArray bad;
                auto claims = eqClaims (pr.description, bad);
                for (auto& b : bad) unread.add (pr.name + ": \"" + b + "\"");
                auto pts = pointsOf (claims, false);
                bool hasEq = false;
                for (auto& kv : pr.values)
                    if (! (kv.first.startsWith ("c.") || kv.first.startsWith ("e.") || kv.first.startsWith ("sc.") || kv.first == "auto"
                           || kv.first.startsWith ("cR") || kv.first.startsWith ("cT") || kv.first.startsWith ("cF") || kv.first.startsWith ("cH")
                           || kv.first.startsWith ("g") || kv.first == "dynFirst")) hasEq = true;
                if (juce::String (id).startsWith ("eq.graphic")) hasEq = ! pr.values.empty();
                if (pts.empty()) { if (hasEq) unclaimed.add (pr.name); continue; }
                ++presets;
                for (auto& pt : pts)
                {
                    load (*p, pr);
                    // the strips' dynamics off, so the curve is the EQ's alone
                    setIf (*p, "c.on", 0); setIf (*p, "e.on", 0); setIf (*p, "auto", 0); setIf (*p, "cRatio", 1); setIf (*p, "gRange", 0);
                    const double got = toneDb (*p, pt.hz, rate, -20.0);
                    ++points;
                    if (pt.notch)
                    {
                        if (got > -20.0) fails.add (pr.name + ": " + pt.claim + " (" + f1 (got) + " dB)");
                        continue;
                    }
                    const double err = std::abs (got - pt.want);
                    if (err > worst) { worst = err; worstAt = pr.name + " at " + juce::String (pt.hz, 0) + " Hz"; }
                    if (err > 0.5) fails.add (pr.name + ": " + pt.claim + " at " + juce::String (pt.hz, 0) + " Hz, " + f2 (got) + " dB (wants " + f2 (pt.want) + ")");
                }
            }
            check (fails.isEmpty() && unread.isEmpty() && unclaimed.isEmpty() && presets > 0,
                   juce::String ("Presets, ") + id + ": every curve its description states, within 0.5 dB on a stepped sine (" + juce::String (presets) + " presets, "
                       + juce::String (points) + " points, worst " + f2 (worst) + " dB at " + worstAt + ")"
                       + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; "))
                       + (unread.isEmpty() ? juce::String() : "; unreadable: " + unread.joinIntoString ("; "))
                       + (unclaimed.isEmpty() ? juce::String() : "; settings with no claim: " + unclaimed.joinIntoString (", ")));
        }

        // ---- the Dynamic EQ: quiet (under every threshold) and loud
        {
            auto p = fx::create ("eq.dynamic");
            int presets = 0, points = 0; double worst = 0; juce::String worstAt; juce::StringArray fails, unread;
            for (auto& pr : p->factoryPresets())
            {
                juce::StringArray bad;
                auto claims = eqClaims (pr.description, bad);
                for (auto& b : bad) unread.add (pr.name + ": \"" + b + "\"");
                if (claims.empty()) continue;
                ++presets;
                for (bool loud : { false, true })
                    for (auto& pt : pointsOf (claims, loud))
                    {
                        load (*p, pr);
                        const double got = toneDb (*p, pt.hz, rate, loud ? -6.0 : -60.0, 0, 1.0, 1.0, 1.2);
                        ++points;
                        const double err = std::abs (got - pt.want);
                        if (err > worst) { worst = err; worstAt = pr.name + (loud ? " loud" : "") + " at " + juce::String (pt.hz, 0) + " Hz"; }
                        if (err > 0.5) fails.add (pr.name + ": " + pt.claim + (loud ? " (at -6 dBFS) " : " (at -60 dBFS) ") + f2 (got) + " dB, wants " + f2 (pt.want));
                    }
            }
            check (fails.isEmpty() && unread.isEmpty() && presets >= 30,
                   "Presets, eq.dynamic: the curve under the thresholds and the moving bands when loud, as each description says, within 0.5 dB ("
                       + juce::String (presets) + " presets, " + juce::String (points) + " points, worst " + f2 (worst) + " dB at " + worstAt + ")"
                       + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; ")) + (unread.isEmpty() ? juce::String() : "; unreadable: " + unread.joinIntoString ("; ")));
        }

        // ---- the strips' gain staging: pink noise at the alignment level, the whole preset on
        for (auto id : { "strip.channel", "strip.desk", "strip.deskDyn" })
        {
            auto p = fx::create (id);
            auto eqModule = juce::String (id) == "strip.deskDyn" ? fx::create ("strip.deskEq") : nullptr;
            int presets = 0; double worst = 0; juce::String worstAt; juce::StringArray fails, levels;
            for (auto& pr : p->factoryPresets())
            {
                juce::StringArray bad;
                double want = 0.0;
                for (auto& c : eqClaims (pr.description, bad)) if (c.kind == Claim::level) want = c.db;
                load (*p, pr);
                // a gate or expander alone passes at unity when open, and steady noise is not what it opens for: measured off
                auto value = [&] (const char* k, float d) { auto it = pr.values.find (k); return it != pr.values.end() ? it->second : d; };
                const bool compressor = juce::String (id) == "strip.channel" ? value ("c.on", 1.0f) > 0.5f : value ("cRatio", 1.0f) > 1.001f;
                if (! compressor) { setIf (*p, "e.on", 0.0f); setIf (*p, "gRange", 0.0f); }
                // Desk Dynamics shares the Desk's presets and words. Dynamics alone are staged to unity; where the Desk states a
                // level, that level is the whole channel's (the compressor answers the level the EQ hands it), so the module's
                // share cannot be measured apart and is listed, not judged.
                bool shared = false;
                if (juce::String (id) == "strip.deskDyn" && eqModule != nullptr)
                    for (auto& eqp : eqModule->factoryPresets()) if (eqp.name == pr.name) shared = true;
                const double got = levelChangeDb (*p);
                if (shared && std::abs (want) > 0.0) { levels.add (pr.name + " " + f1 (got) + " (the Desk states " + f1 (want) + ")"); continue; }
                if (shared) want = 0.0;
                ++presets;
                levels.add (pr.name + " " + f1 (got));
                const double err = std::abs (got - want);
                if (err > worst) { worst = err; worstAt = pr.name; }
                if (err > 1.0) fails.add (pr.name + ": " + f2 (got) + " dB (wants " + f1 (want) + ")");
            }
            std::cout << "        " << id << " levels at -18 dBFS RMS: " << levels.joinIntoString (", ") << std::endl;
            check (fails.isEmpty() && presets > 0,
                   juce::String ("Presets, ") + id + ": pink noise at -18 dBFS RMS comes out within 1 dB of the input, or of the level its description states ("
                       + juce::String (presets) + " presets, worst " + f2 (worst) + " dB, " + worstAt + ")" + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; ")));
        }

        // ---- the Match EQ: amount, range and limits from a known difference
        {
            auto proto = fx::create ("eq.match");
            int presets = 0; juce::StringArray fails, unread;
            for (auto& pr : proto->factoryPresets())
            {
                MatchClaim m;
                if (! parseMatch (pr.description, m)) { unread.add (pr.name); continue; }
                ++presets;
                const double fc = std::sqrt (m.lowHz * m.highHz);
                auto measure = [&] (double slope, std::initializer_list<double> octaves)
                {
                    auto p = fx::create ("eq.match");
                    load (*p, pr);
                    teachSpectra (*p, [&] (double f) { return slope * std::log2 (f / fc); });
                    run (*p, sine (1000.0, 0.01f, matchRate, 0.05), matchRate);       // prepares it at the measuring rate
                    fx::matchEqWait (*p, 10000);
                    std::vector<double> got;
                    for (double o : octaves) got.push_back (toneDb (*p, fc * std::pow (2.0, o), matchRate, -20.0, 0, 1.0, 1.0, 0.8));
                    return got;
                };
                // the amount: a tilt that stays well inside the range
                const double slope = m.rangeDb * 0.5 / (m.amount * 0.5);
                auto a = measure (slope, { -0.5, 0.5 });
                const double wantA = m.amount * slope * 0.5;
                if (std::abs (a[1] - wantA) > 0.5 || std::abs (a[0] + wantA) > 0.5)
                    fails.add (pr.name + ": amount " + f2 (a[0]) + " and " + f2 (a[1]) + " dB, wants -/+" + f2 (wantA));
                // the range: a steep tilt reaches it and stops there
                const double inside = std::min (1.5, std::log2 (m.highHz / fc) - 0.6);
                auto b = measure (8.0 * m.rangeDb / m.amount, { -inside, inside });
                for (double x : b) if (std::abs (x) > m.rangeDb + 0.5 || std::abs (x) < m.rangeDb - 1.5) fails.add (pr.name + ": range " + f2 (x) + " dB, wants " + f1 (m.rangeDb));
                // the limits: an octave outside them, nothing
                std::vector<double> outside;
                if (m.lowHz / 2.0 >= 25.0) outside.push_back (-std::log2 (fc / (m.lowHz / 2.0)));
                if (m.highHz * 2.0 <= 0.45 * matchRate) outside.push_back (std::log2 (m.highHz * 2.0 / fc));
                if (! outside.empty())
                {
                    auto pm = fx::create ("eq.match");
                    load (*pm, pr);
                    teachSpectra (*pm, [&] (double f) { return 8.0 * m.rangeDb / m.amount * std::log2 (f / fc); });
                    run (*pm, sine (1000.0, 0.01f, matchRate, 0.05), matchRate);
                    fx::matchEqWait (*pm, 10000);
                    for (double o : outside)
                    {
                        const double x = toneDb (*pm, fc * std::pow (2.0, o), matchRate, -20.0, 0, 1.0, 1.0, 1.5);
                        if (std::abs (x) > 0.5) fails.add (pr.name + ": " + f2 (x) + " dB an octave outside its limits at " + juce::String (fc * std::pow (2.0, o), 0) + " Hz");
                    }
                }
            }
            check (fails.isEmpty() && unread.isEmpty() && presets >= 16,
                   "Presets, eq.match: the amount, the range and the limits each description states, within 0.5 dB, from a known difference (" + juce::String (presets) + " presets)"
                       + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; ")) + (unread.isEmpty() ? juce::String() : "; unreadable: " + unread.joinIntoString (", ")));
        }

        // ---- the MS Encoder: mid and side
        {
            auto p = fx::create ("spatial.ms");
            int presets = 0; juce::StringArray fails;
            for (auto& pr : p->factoryPresets())
            {
                double mid = 0, side = 0; bool midOff = false, sideOff = false, any = false;
                for (auto item : claimItems (pr.description))
                {
                    const auto low = item.toLowerCase();
                    if (low.startsWith ("mid "))  { any = true; midOff = low == "mid off"; if (! midOff && ! parseDb (item.substring (4), mid)) fails.add (pr.name + ": \"" + item + "\""); }
                    if (low.startsWith ("side ")) { any = true; sideOff = low == "side off"; if (! sideOff && ! parseDb (item.substring (5), side)) fails.add (pr.name + ": \"" + item + "\""); }
                }
                if (! any) continue;
                ++presets;
                load (*p, pr);
                const bool decode = pr.values.count ("mode") > 0 && pr.values.at ("mode") > 0.5f;
                const double r2 = std::sqrt (0.5);
                // decode: the inputs are M (left) and S (right), the outputs L and R (read back as M and S);
                // encode: the inputs L and R made from a pure mid or a pure side, M out on the left and S on the right
                double gotMid, gotSide;
                if (decode)
                {
                    gotMid = juce::Decibels::gainToDecibels (midSideOut (*p, 1000.0, 1.0, 0.0).first, -200.0);
                    load (*p, pr);
                    gotSide = juce::Decibels::gainToDecibels (midSideOut (*p, 1000.0, 0.0, 1.0).second, -200.0);
                }
                else
                {
                    gotMid = toneDb (*p, 1000.0, rate, -12.0, 0, r2, r2);
                    load (*p, pr);
                    gotSide = toneDb (*p, 1000.0, rate, -12.0, 1, r2, -r2);
                }
                auto judge = [&] (const char* what, double got, bool off, double want)
                {
                    if (off ? got > -40.0 : std::abs (got - want) > 0.5) fails.add (pr.name + ": " + what + " " + f2 (got) + " dB (wants " + (off ? juce::String ("off") : f1 (want)) + ")");
                };
                judge ("mid", gotMid, midOff, mid);
                judge ("side", gotSide, sideOff, side);
            }
            check (fails.isEmpty() && presets >= 16, "Presets, spatial.ms: the mid and side each description states, within 0.5 dB (" + juce::String (presets) + " presets)"
                                                         + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; ")));
        }

        // ---- the Imager: the side's level by frequency
        {
            auto p = fx::create ("master.imager");
            int presets = 0; juce::StringArray fails;
            for (auto& pr : p->factoryPresets())
            {
                bool any = false;
                for (auto item : claimItems (pr.description))
                {
                    const auto low = item.toLowerCase();
                    double f = 0, want = 0; bool mono = false;
                    if (low.startsWith ("mono below ")) { mono = true; if (! parseHz (item.substring (11), f)) { fails.add (pr.name + ": \"" + item + "\""); continue; } f *= 0.25; }
                    else if (low.startsWith ("side ") && low.contains (" at "))
                    {
                        if (! parseDb (item.substring (5).upToFirstOccurrenceOf (" at ", false, true), want) || ! parseHz (item.fromFirstOccurrenceOf (" at ", false, true), f))
                        { fails.add (pr.name + ": \"" + item + "\""); continue; }
                    }
                    else continue;
                    any = true;
                    load (*p, pr);
                    const double r2 = std::sqrt (0.5);
                    auto ms = midSideOut (*p, f, r2, -r2, -12.0);
                    const double got = juce::Decibels::gainToDecibels (ms.second, -200.0);
                    if (mono ? got > -20.0 : std::abs (got - want) > 0.5) fails.add (pr.name + ": " + item + ", side " + f2 (got) + " dB at " + juce::String (f, 0) + " Hz");
                }
                if (any) ++presets;
            }
            check (fails.isEmpty() && presets >= 16, "Presets, master.imager: the side's level by frequency as each description states, within 0.5 dB (" + juce::String (presets) + " presets)"
                                                         + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; ")));
        }

        // ---- the Spot Aligner: each output's delay and level
        {
            auto p = fx::create ("spatial.spot");
            int presets = 0, stereo = 0; juce::StringArray fails;
            for (auto& pr : p->factoryPresets())
            {
                double ms[2] { -1, -1 }, lv[2] { 0, 0 }; bool lvSet[2] { false, false }, any = false;
                for (auto item : claimItems (pr.description))
                {
                    const auto t = norm (item);
                    if (! (t.startsWith ("L ") || t.startsWith ("R "))) continue;
                    const int ch = t[0] == 'L' ? 0 : 1;
                    const auto v = t.substring (2).trim();
                    any = true;
                    if (v.endsWith ("ms")) ms[ch] = v.dropLastCharacters (2).trim().getDoubleValue();
                    else if (parseDb (v, lv[ch])) lvSet[ch] = true;
                    else fails.add (pr.name + ": \"" + item + "\"");
                }
                if (! any) { ++stereo; continue; }
                ++presets;
                load (*p, pr);
                juce::AudioBuffer<float> click (2, (int) (0.25 * rate));
                click.clear(); click.setSample (0, 0, 1.0f); click.setSample (1, 0, 1.0f);
                auto out = run (*p, click, rate);
                for (int ch = 0; ch < 2; ++ch)
                {
                    if (ms[ch] < 0) continue;
                    int at = 0; float peak = 0;
                    for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (ch, i)) > peak) { peak = std::abs (out.getSample (ch, i)); at = i; }
                    const double got = at * 1000.0 / rate;
                    if (std::abs (got - ms[ch]) > 0.1) fails.add (pr.name + ": " + (ch == 0 ? "L " : "R ") + juce::String (got, 2) + " ms (wants " + juce::String (ms[ch], 1) + ")");
                }
                for (int ch = 0; ch < 2; ++ch)
                {
                    load (*p, pr);
                    const double got = toneDb (*p, 200.0, rate, -12.0, ch);
                    const double want = lvSet[ch] ? lv[ch] : 0.0;
                    if (std::abs (got - want) > 0.5) fails.add (pr.name + ": " + (ch == 0 ? "L " : "R ") + f2 (got) + " dB (wants " + f1 (want) + ")");
                }
            }
            check (fails.isEmpty() && presets >= 12, "Presets, spatial.spot: each output's delay (within 0.1 ms) and level (within 0.5 dB) as each description states ("
                                                         + juce::String (presets) + " presets measured, " + juce::String (stereo) + " stereo spots described)"
                                                         + (fails.isEmpty() ? juce::String() : ": " + fails.joinIntoString ("; ")));
        }

        // information for the main line: the EQs' 18 dB/oct pass filter at its frequency (Butterworth would be -3.0 dB)
        {
            auto p = fx::create ("eq.parametric");
            p->resetToDefaults();
            setIf (*p, "b1.type", 2); setIf (*p, "b1.freq", 100); setIf (*p, "b1.slope", 2);
            std::cout << "        note: the EQs' 18 dB/oct high-pass at 100 Hz measures " << f2 (toneDb (*p, 100.0, rate, -20.0)) << " dB there (the presets avoid that slope)" << std::endl;
        }
    }
}

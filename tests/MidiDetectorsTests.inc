// Self-test group 270: Convert to MIDI hears chords, a kit and a lead (30 Dec 2026: "The convert to harmony rarely produces
// anything noteworthy"). Before, Harmony wrote nothing for a string section, Drums knew three sounds and took a third of its
// kicks from other things, and Melody found the lead of a band by chance.
//
// The recordings (tests/midi) were made for this from sampled instruments the detectors never learnt from: a grand piano
// (Salamander, by Alexander Holm, CC BY 3.0) and MuseScore's General set (MIT). Their notes stand beside them.

namespace mididetectors
{
    namespace a2m = tonkori::a2m;
    namespace tn = tonkori::notes;

    struct Written { double start, end; int pitch; };

    inline juce::File folder() { return juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/midi"); }

    inline std::vector<Written> written (const juce::String& name)
    {
        std::vector<Written> w;
        juce::StringArray lines;
        folder().getChildFile (name + ".txt").readLines (lines);
        for (auto& l : lines)
        {
            const auto t = juce::StringArray::fromTokens (l, " ", "");
            if (t.size() >= 3) w.push_back ({ t[0].getDoubleValue(), t[1].getDoubleValue(), t[2].getIntValue() });
        }
        return w;
    }

    struct Recording { juce::AudioBuffer<float> audio; double fs = 0; const float* data() const { return audio.getReadPointer (0); } juce::int64 size() const { return audio.getNumSamples(); } };

    inline Recording recording (const juce::String& name)
    {
        Recording r;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> reader { fm.createReaderFor (folder().getChildFile (name + ".flac")) })
        {
            r.fs = reader->sampleRate;
            r.audio.setSize (1, (int) reader->lengthInSamples);
            reader->read (&r.audio, 0, r.audio.getNumSamples(), 0, true, false);
        }
        return r;
    }

    /** How well the notes found agree with those written: right pitch, start within `within` seconds, one for one. */
    struct Marks
    {
        int right = 0, held = 0, wrote = 0, found = 0;
        double score() const { return wrote + found > 0 ? 2.0 * right / (wrote + found) : 0.0; }
        double ends() const  { return right > 0 ? (double) held / right : 0.0; }          // of the right ones, how many end where they should
        juce::String text() const { return juce::String (right) + " of " + juce::String (wrote) + " right, " + juce::String (found - right) + " too many (" + juce::String (score(), 3) + "), " + juce::String (held) + " end in the right place"; }
    };

    inline Marks mark (const std::vector<Written>& want, const std::vector<a2m::Event>& got, double within = 0.05)
    {
        Marks m;
        m.wrote = (int) want.size();
        m.found = (int) got.size();
        std::vector<bool> used (got.size(), false);
        for (auto& w : want)
        {
            int best = -1;
            double far = within;
            for (size_t i = 0; i < got.size(); ++i)
                if (const double d = std::abs (got[i].start - w.start); ! used[i] && got[i].pitch == w.pitch && d <= far) { far = d; best = (int) i; }
            if (best < 0) continue;
            used[(size_t) best] = true;
            ++m.right;
            if (std::abs (got[(size_t) best].end - w.end) <= juce::jmax (0.08, 0.25 * (w.end - w.start))) ++m.held;
        }
        return m;
    }

    /** A sound that is known to the last sample: a sweep with its third harmonic, and a high tone that comes and goes. */
    inline std::vector<float> known (double rate)
    {
        std::vector<float> x ((size_t) (2 * rate));
        double phase = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / rate;
            phase += juce::MathConstants<double>::twoPi * 110.0 * std::pow (2.0, t * 1.5) / rate;
            x[i] = (float) (0.3 * std::sin (phase) + 0.15 * std::sin (3 * phase) + 0.1 * std::sin (juce::MathConstants<double>::twoPi * 5000.0 * t) * std::fmod (std::floor (t * 4), 2.0));
        }
        return x;
    }

    inline void tests()
    {
        // --- the ears: what the networks are given must be what they learnt on, number for number ---
        {
            struct At { int frame, band, view; float level; };
            double worst = 0;
            for (const bool drums : { false, true })
            {
                auto ear = drums ? a2m::Ear::forDrums() : a2m::Ear::forNotes();
                auto x = known (ear.rate);
                const int frames = (int) x.size() / ear.hop;
                x.insert (x.begin(), (size_t) a2m::Ear::before(), 0.0f);
                x.insert (x.end(), (size_t) a2m::Ear::before() + (size_t) ear.hop, 0.0f);
                const int lines = drums ? a2m::nets::Drums::bands : a2m::Ear::spectrumBands;
                std::vector<float> levels ((size_t) frames * (size_t) lines * 2), in;
                ear.levels (x.data(), frames, levels.data());
                if (! drums) { in.resize ((size_t) frames * a2m::nets::Notes::bands * a2m::nets::Notes::views); a2m::Ear::harmonics (levels.data(), frames, in.data()); }
                // from tools/midi-training (pfeat.py, dfeat.py) on the same sound
                static const std::vector<At> notes { { 20, 72, 1, -0.7683f }, { 20, 72, 2, -0.5331f }, { 20, 108, 0, -0.7683f }, { 50, 100, 1, -0.8143f }, { 50, 150, 9, -0.1427f },
                                                     { 50, 60, 3, -0.3718f }, { 80, 130, 1, -0.9106f }, { 80, 130, 11, -0.6421f }, { 80, 20, 8, -0.9112f }, { 90, 200, 4, 0.4480f } };
                static const std::vector<At> kit { { 30, 18, 0, 0.7462f }, { 30, 18, 1, 1.0831f }, { 60, 25, 0, 1.1046f }, { 60, 66, 0, -1.3999f }, { 60, 66, 1, -1.3949f },
                                                   { 100, 24, 0, -0.7003f }, { 100, 70, 1, -0.2958f }, { 150, 30, 0, -0.9271f }, { 150, 5, 0, -0.9214f }, { 190, 67, 1, 0.4162f } };
                for (auto& a : drums ? kit : notes)
                {
                    const float got = drums ? levels[((size_t) a.frame * (size_t) lines + (size_t) a.band) * 2 + (size_t) a.view]
                                            : in[((size_t) a.frame * a2m::nets::Notes::bands + (size_t) a.band) * a2m::nets::Notes::views + (size_t) a.view];
                    worst = juce::jmax (worst, (double) std::abs (got - a.level));
                }
            }
            std::cout << "        the levels handed to the networks differ from the training's by " << juce::String (worst, 5) << " at most" << std::endl;
            check (worst < 0.003, "Convert to MIDI: the networks are given the levels they learnt on (20 of them, against the training code)");
            check (a2m::nets::Notes::shared().ok() && a2m::nets::Drums::shared().ok(), "Convert to MIDI: both networks' weights are inside the program and whole");
            const std::vector<char> cut (1000, 'T');
            check (! a2m::nets::Notes (cut.data(), cut.size()).ok() && ! a2m::nets::Notes (nullptr, 0).ok(), "Convert to MIDI: weights that are cut short are refused, not read past their end");
        }

        // --- Harmony ---
        const auto piano = recording ("piano"), strings = recording ("strings"), band = recording ("band"), kit = recording ("drums");
        check (piano.fs > 0 && strings.fs > 0 && band.fs > 0 && kit.fs > 0, "Convert to MIDI: the test recordings are there");
        if (piano.fs <= 0 || strings.fs <= 0 || band.fs <= 0 || kit.fs <= 0) return;
        const auto chords = a2m::harmony (piano.data(), piano.size(), piano.fs);
        const auto ofPiano = mark (written ("piano"), chords), ofStrings = mark (written ("strings"), a2m::harmony (strings.data(), strings.size(), strings.fs), 0.12),
                   ofBand = mark (written ("band"), a2m::harmony (band.data(), band.size(), band.fs));
        std::cout << "        a grand piano, both hands:  " << ofPiano.text() << "\n        a string section, slow bows: " << ofStrings.text() << "\n        a band with drums:          " << ofBand.text() << std::endl;
        check (ofPiano.score() >= 0.90 && ofPiano.ends() >= 0.6, "Convert to MIDI (harmony): a grand piano's chords, both hands (0.61 before)");
        check (ofStrings.score() >= 0.85 && ofStrings.ends() >= 0.7, "Convert to MIDI (harmony): a string section, held as long as it is bowed (nothing before)");
        check (ofBand.score() >= 0.75, "Convert to MIDI (harmony): electric piano, bass and saxophone, with the kit playing (0.60 before)");

        // --- Melody: the lead over a band ---
        const auto lead = a2m::melody (band.data(), band.size(), band.fs);
        const auto ofLead = mark (written ("band-lead"), lead);
        std::cout << "        the saxophone over the band: " << ofLead.text() << std::endl;
        check (ofLead.score() >= 0.70, "Convert to MIDI (melody): the saxophone's line out of the whole band (none of it before)");
        bool one = true;
        for (size_t i = 1; i < lead.size(); ++i) one = one && lead[i].start >= lead[i - 1].end - 1.0e-6;
        check (one, "Convert to MIDI (melody): one note at a time, whatever is playing");

        // --- Drums: the whole kit ---
        const auto strokes = a2m::drums (kit.data(), kit.size(), kit.fs);
        const auto part = [&] (std::initializer_list<int> keys)
        {
            const auto in = [&] (int k) { return std::find (keys.begin(), keys.end(), k) != keys.end(); };
            std::vector<Written> w; std::vector<a2m::Event> g;
            for (auto& n : written ("drums")) if (in (n.pitch)) { w.push_back (n); w.back().pitch = 0; }
            for (auto& e : strokes) if (in (e.pitch)) { g.push_back (e); g.back().pitch = 0; }
            return mark (w, g, 0.03);
        };
        const auto kicks = part ({ 36 }), snares = part ({ 38 }), hats = part ({ 42, 44, 46 }), toms = part ({ 43, 47, 50 }), metal = part ({ 49, 51 }), open = part ({ 46 });
        std::cout << "        kick:    " << kicks.text() << "\n        snare:   " << snares.text() << "\n        hats:    " << hats.text() << "\n        toms:    " << toms.text()
                  << "\n        cymbals: " << metal.text() << "\n        the open hat alone: " << open.text() << std::endl;
        check (kicks.score() >= 0.9 && snares.score() >= 0.85, "Convert to MIDI (drums): kick and snare, the quiet strokes too, start within 30 ms (0.46 and 0.50 before)");
        check (hats.score() >= 0.85 && open.right >= 1, "Convert to MIDI (drums): the hats, and which of them are open");
        check (toms.score() >= 0.7 && metal.score() >= 0.7, "Convert to MIDI (drums): toms, crash and ride, which it did not know before");
        int loud = 0, quiet = 127;
        for (auto& e : strokes) if (e.pitch == 38) { loud = juce::jmax (loud, e.velocity); quiet = juce::jmin (quiet, e.velocity); }
        check (loud - quiet >= 30, "Convert to MIDI (drums): a ghost note is written softer than a backbeat (" + juce::String (quiet) + " and " + juce::String (loud) + ")");

        // --- the same playing, however it was recorded and wherever it lies in the clip ---
        {
            const auto like = [] (const std::vector<a2m::Event>& a, const std::vector<a2m::Event>& b, double later = 0.0)
            {
                std::vector<Written> w;
                for (auto& e : a) w.push_back ({ e.start + later, e.end + later, e.pitch });
                return mark (w, b, 0.02).score();
            };
            std::vector<float> soft ((size_t) piano.size());
            for (size_t i = 0; i < soft.size(); ++i) soft[i] = piano.data()[i] * 0.02f;
            const double quieter = like (chords, a2m::harmony (soft.data(), piano.size(), piano.fs));
            const auto lateBy = (size_t) (7.31 * piano.fs);                 // so that it falls across other stretches of the work
            std::vector<float> late (lateBy, 0.0f);
            late.insert (late.end(), piano.data(), piano.data() + piano.size());
            const double later = like (chords, a2m::harmony (late.data(), (juce::int64) late.size(), piano.fs), 7.31);
            const auto at = [&] (const Recording& r, double rate)
            {
                std::vector<float> y ((size_t) ((double) r.size() * rate / r.fs));
                const auto s = tn::MonoSource::of (r.data(), r.size());
                a2m::AtRate (s, r.fs, rate).read (0, (int) y.size(), y.data());
                return y;
            };
            const auto p96 = at (piano, 96000.0), k48 = at (kit, 48000.0);
            const double high = like (chords, a2m::harmony (p96.data(), (juce::int64) p96.size(), 96000.0)), other = like (strokes, a2m::drums (k48.data(), (juce::int64) k48.size(), 48000.0));
            std::cout << "        the same notes 34 dB softer: " << juce::String (quieter, 3) << ", 7.31 s later: " << juce::String (later, 3) << ", at 96 kHz: " << juce::String (high, 3) << ", the kit at 48 kHz: " << juce::String (other, 3) << std::endl;
            check (quieter >= 0.97 && later >= 0.93 && high >= 0.97 && other >= 0.95, "Convert to MIDI: the same notes from a quiet recording, from later in a clip, and at another sample rate");
        }

        // --- nothing from nothing, and nothing bad from bad samples ---
        {
            const int n = 44100 * 6;
            std::vector<float> silence ((size_t) n, 0.0f), hiss ((size_t) n), broken (piano.data(), piano.data() + juce::jmin ((juce::int64) n, piano.size()));
            juce::Random r (5);
            for (auto& v : hiss) v = r.nextFloat() * 0.2f - 0.1f;
            for (size_t i = 0; i < broken.size(); i += 4001) broken[i] = i % 3 == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
            size_t fromSilence = 0, fromHiss = 0;
            bool sane = true;
            for (auto k : { a2m::Kind::melody, a2m::Kind::harmony, a2m::Kind::drums })
            {
                fromSilence += a2m::convert (k, silence.data(), n, 44100.0).size();
                fromHiss += a2m::convert (k, hiss.data(), n, 44100.0).size();
                for (auto& e : a2m::convert (k, broken.data(), (juce::int64) broken.size(), 44100.0))
                    sane = sane && std::isfinite (e.start) && std::isfinite (e.end) && e.start >= 0 && e.end >= e.start && e.end < 7.0 && e.pitch >= 0 && e.pitch < 128 && e.velocity > 0 && e.velocity < 128;
            }
            std::cout << "        notes from silence: " << fromSilence << ", from six seconds of hiss: " << fromHiss << std::endl;
            check (fromSilence == 0 && fromHiss <= 3, "Convert to MIDI: no notes from silence, and none to speak of from hiss");
            check (sane, "Convert to MIDI: samples that are not numbers give no notes that are not");
            for (auto k : { a2m::Kind::melody, a2m::Kind::harmony, a2m::Kind::drums })
            {
                std::vector<a2m::Event> none;
                check (! a2m::convert (k, tn::MonoSource::of (piano.data(), piano.size()), piano.fs, none, [] (double) { return false; }), "Convert to MIDI (" + a2m::kindName (k).toLowerCase() + "): stops when it is told to");
            }
            double last = 0; bool forward = true; int asked = 0;
            std::vector<a2m::Event> ev;
            a2m::convert (a2m::Kind::melody, tn::MonoSource::of (band.data(), band.size()), band.fs, ev, [&] (double p) { forward = forward && p >= last - 1.0e-9 && p <= 1.0; last = p; ++asked; return true; });
            check (forward && last > 0.95 && asked >= 5, "Convert to MIDI: its progress only goes forward, to the end");
        }

        // --- how hard each key was struck ---
        {
            const auto touch = recording ("touch");
            juce::StringArray lines;
            folder().getChildFile ("touch.txt").readLines (lines);
            const auto got = a2m::harmony (touch.data(), touch.size(), touch.fs);
            double n = 0, x = 0, y = 0, xx = 0, yy = 0, xy = 0, tune = 0, chords = 0, first = 0, echo = 0;
            int tunes = 0, chorded = 0, firsts = 0, echoes = 0;
            for (auto& l : lines)
            {
                const auto t = juce::StringArray::fromTokens (l, " ", "");
                if (t.size() < 4) continue;
                for (auto& e : got)
                    if (e.pitch == t[2].getIntValue() && std::abs (e.start - t[0].getDoubleValue()) < 0.05)
                    {
                        const double a = t[3].getDoubleValue(), b = e.velocity;
                        n += 1; x += a; y += b; xx += a * a; yy += b * b; xy += a * b;
                        if (e.pitch > 70) { tune += b; ++tunes; } else { chords += b; ++chorded; }
                        if (t[0].getDoubleValue() < 5.7) { first += b; ++firsts; } else { echo += b; ++echoes; }
                        break;
                    }
            }
            const double together = (n * xy - x * y) / std::sqrt (juce::jmax (1.0e-9, (n * xx - x * x) * (n * yy - y * y)));
            tune /= juce::jmax (1, tunes); chords /= juce::jmax (1, chorded); first /= juce::jmax (1, firsts); echo /= juce::jmax (1, echoes);
            std::cout << "        a tune over soft chords, then its echo: " << (int) n << " of 44 notes; velocities against the player's " << juce::String (together, 2)
                      << "; the tune " << juce::roundToInt (tune) << ", the chords " << juce::roundToInt (chords) << "; first " << juce::roundToInt (first) << ", the echo " << juce::roundToInt (echo) << std::endl;
            check (n >= 38 && together > 0.8, "Convert to MIDI (harmony): a note is as loud as its key was struck (" + juce::String (together, 2) + " of 1)");
            check (tune > chords + 12 && first > echo + 12, "Convert to MIDI (harmony): a tune stands out from the chords under it, and an echo is softer");
        }

        // --- a bare synthesiser's tone, key by key: its harmonics are not notes ---
        {
            int right = 0, tried = 0;
            juce::StringArray wrong;
            for (int key = 24; key <= 104; key += 2)
            {
                const double fs = 48000.0, f0 = 440.0 * std::pow (2.0, (key - 69) / 12.0);
                std::vector<float> tone ((size_t) (1.6 * fs), 0.0f);
                for (size_t i = (size_t) (0.2 * fs); i < (size_t) (1.4 * fs); ++i)
                {
                    const double t = (double) i / fs, env = juce::jmin (1.0, (t - 0.2) / 0.01) * juce::jmin (1.0, (1.4 - t) / 0.05);
                    double v = 0;
                    for (int h = 1; h <= 12 && h * f0 < 20000.0; ++h) v += std::sin (juce::MathConstants<double>::twoPi * f0 * h * t + h) / h;
                    tone[i] = (float) (0.2 * env * v);
                }
                const auto e = a2m::harmony (tone.data(), (juce::int64) tone.size(), fs);
                ++tried;
                if (e.size() == 1 && e[0].pitch == key) ++right;
                else wrong.add (juce::String (key) + ": " + juce::String ((int) e.size()));
            }
            check (right >= tried - 1, "Convert to MIDI (harmony): a bare synthesiser's tone is one note, from C1 to G#7 (" + juce::String (right) + " of " + juce::String (tried)
                       + (wrong.isEmpty() ? juce::String() : "; " + wrong.joinIntoString (", ")) + ")");
        }

        // --- a key is let go before it is struck again ---
        // In MIDI a note's end is only "this key up": one that came after the next start would cut that next note short.
        {
            const auto over = [] (const std::vector<a2m::Event>& e, bool line)
            {
                int n = 0;
                for (size_t i = 0; i < e.size(); ++i)
                    for (size_t j = 0; j < e.size(); ++j)
                        if (i != j && (line || e[i].pitch == e[j].pitch) && (e[i].start < e[j].start || (e[i].start == e[j].start && i < j)) && e[i].end > e[j].start - 0.0005) ++n;
                return n;
            };
            // C4 held and struck again just after E4: the two are one chord, so the second C4 moves back to it
            const auto put = [] (a2m::Heard& h, int f, int key, a2m::Heard::What w, double v)
            {
                h.v[((size_t) f * a2m::Heard::keys + (size_t) (key - a2m::Heard::lowest)) * a2m::Heard::whats + (size_t) w] = (std::uint8_t) std::lround (255.0 * v);
            };
            a2m::Heard h;
            h.frames = 100;
            h.v.assign ((size_t) h.frames * a2m::Heard::keys * a2m::Heard::whats, 0);
            const auto strike = [&] (int f, int key, double before, double after) { put (h, f - 1, key, a2m::Heard::starts, before); put (h, f, key, a2m::Heard::starts, 0.95); put (h, f + 1, key, a2m::Heard::starts, after); };
            for (int f = 10; f < 90; ++f) put (h, f, 60, a2m::Heard::sounds, 0.95);
            for (int f = 50; f < 90; ++f) put (h, f, 64, a2m::Heard::sounds, 0.95);
            strike (10, 60, 0.4, 0.4);
            strike (50, 60, 0.2, 0.7);
            strike (50, 64, 0.6, 0.4);
            std::vector<a2m::Event> chord;
            a2m::notesOf (h, chord);
            check (chord.size() == 3 && over (chord, false) == 0, "Convert to MIDI: a key struck again as part of a chord is let go first");

            // a chord let go together: ends one step of the finder apart are one moment, and one well before them is its own
            {
                std::vector<a2m::Event> held { { 0.10, 1.87, 60, 80 }, { 0.10, 1.85, 67, 80 }, { 0.10, 1.50, 64, 80 }, { 1.86, 2.50, 67, 80 } };
                a2m::together (held);
                double c = 0, e = 0, g = 0;
                for (auto& n : held) if (n.start < 1.0) (n.pitch == 60 ? c : n.pitch == 64 ? e : g) = n.end;
                check (c == 1.87 && e == 1.50 && g > 1.849 && g < 1.86, "Convert to MIDI: notes let go together end together, and still before their key is struck again (" + juce::String (c, 3) + ", " + juce::String (g, 3) + ")");
                held = { { 0.10, 1.87, 60, 80 }, { 0.10, 1.85, 67, 80 } };
                a2m::together (held);
                check (held[0].end == 1.87 && held[1].end == 1.87, "Convert to MIDI: a chord's notes that end 20 ms apart end as one");
            }

            // a roll on the snare, a stroke every 50 ms
            std::vector<std::uint8_t> roll ((size_t) 100 * a2m::nets::Drums::answers, 0);
            for (int f = 5; f < 95; f += 5) { roll[(size_t) f * a2m::nets::Drums::answers + a2m::snare] = 240; roll[(size_t) f * a2m::nets::Drums::answers + a2m::snare + a2m::drumKinds] = 90; }
            std::vector<a2m::Event> strokes;
            a2m::drumsOf (roll, nullptr, strokes);
            check (strokes.size() == 18 && over (strokes, false) == 0, "Convert to MIDI (drums): in a roll, each stroke is let go before the next (" + juce::String ((int) strokes.size()) + " strokes)");

            int harmony = 0, drums = 0;
            for (auto* r : { &piano, &strings, &band }) harmony += over (a2m::harmony (r->data(), r->size(), r->fs), false);
            for (auto* r : { &kit, &band }) drums += over (a2m::drums (r->data(), r->size(), r->fs), false);
            const int line = over (a2m::melody (band.data(), band.size(), band.fs), true);
            std::cout << "        notes that run into the next on their key: harmony " << harmony << ", drums " << drums << "; notes of the lead that run into the next: " << line << std::endl;
            check (harmony == 0 && drums == 0 && line == 0, "Convert to MIDI: on every recording, no note runs into the next one on its key, and a lead is one note at a time");
        }

        // --- how long it takes ---
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            a2m::harmony (band.data(), band.size(), band.fs);
            const auto t1 = juce::Time::getMillisecondCounterHiRes();
            a2m::drums (band.data(), band.size(), band.fs);
            const auto t2 = juce::Time::getMillisecondCounterHiRes();
            const double seconds = (double) band.size() / band.fs;
            std::cout << "        " << juce::String (seconds, 1) << " s of a band: harmony in " << juce::String ((t1 - t0) / 1000.0, 2) << " s, drums in " << juce::String ((t2 - t1) / 1000.0, 2) << " s" << std::endl;
            check ((t1 - t0) / 1000.0 < seconds && (t2 - t1) / 1000.0 < seconds, "Convert to MIDI: quicker than playing it, by far on a Mac");
        }
    }
}

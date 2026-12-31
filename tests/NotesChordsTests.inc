// Included by EngineSelfTest.cpp, after the layers' notes. Group 268: every voice in the clip: the notes of a chord, each a line of its own that
// all of the note tools work on (notes/Voices.h). Against the same chord played that way: as loud in every harmonic, its neighbours as they
// were, also where their harmonics meet. One edit makes one voice again; what is not edited is the recording, bit for bit.

#include "ui/NotesDock.h"

namespace noteschords
{
    namespace tn = tonkori::notes;
    namespace sp = tonkori::spectral;
    using tonkori::numbers::fixed;
    using layerstest::most;
    constexpr double fs = 48000.0;

    /** A plucked (0) or a bowed (1) tone, at the left (0) or the right (1). */
    struct Tone { double start, end, midi; int kind; double side; };

    /** No instrument's harmonics fall off evenly: each a few decibels off. */
    inline double envelope (int kind, int h, double hz)
    {
        const double v = kind == 0 ? 1.0 / (1.0 + std::pow (hz / 900.0, 2.0)) / std::sqrt ((double) h) : std::exp (-0.5 * std::pow ((hz - 600.0) / 500.0, 2.0)) + 0.35 * std::exp (-0.5 * std::pow ((hz - 1900.0) / 600.0, 2.0)) + 0.02;
        return v * std::pow (10.0, 2.0 * std::sin (h * 12.9898 + kind * 78.2) / 20.0);
    }

    inline juce::AudioBuffer<float> play (const std::vector<Tone>& t, double total)
    {
        juce::AudioBuffer<float> b (2, (int) (total * fs));
        b.clear();
        juce::Random r (5);
        const double pi2 = juce::MathConstants<double>::twoPi;
        for (auto& n : t)
        {
            const double f0 = 440.0 * std::pow (2.0, (n.midi - 69) / 12.0), left = std::sqrt (1.0 - n.side), right = std::sqrt (n.side);
            const int from = (int) (n.start * fs), to = juce::jmin (b.getNumSamples(), (int) ((n.end + 0.05) * fs));
            for (int h = 1; h < 40 && h * f0 < 12000; ++h)
            {
                double phase = 0.3 * h * h + n.midi;
                for (int i = from; i < to; ++i)
                {
                    const double u = i / fs - n.start, f = h * f0 * (n.kind == 1 ? std::pow (2.0, 0.2 * std::sin (pi2 * 5.5 * u) * juce::jmin (1.0, 3.0 * u) / 12.0) : 1.0);
                    phase += pi2 * f / fs;
                    const double a = 0.12 * envelope (n.kind, h, f) * (n.kind == 0 ? std::exp (-u * (1.5 + 0.4 * h)) * juce::jmin (1.0, u / 0.003) : juce::jmin (1.0, u / 0.04)) * juce::jlimit (0.0, 1.0, (n.end + 0.05 - i / fs) / 0.05), x = a * std::sin (phase);
                    b.addSample (0, i, (float) (left * x)); b.addSample (1, i, (float) (right * x));
                }
            }
            if (n.kind == 0) for (int i = 0; i < 1440 && from + i < b.getNumSamples(); ++i) { const float x = 0.04f * (2 * r.nextFloat() - 1) * std::exp (-i / 288.0f); b.addSample (0, from + i, x); b.addSample (1, from + i, x); }
        }
        return b;
    }

    /** How loud a pitch is there, in dB: the most within a third of a semitone. */
    inline double level (const juce::AudioBuffer<float>& b, int ch, double t0, double t1, double hz)
    {
        double best = 0;
        const int a = (int) (t0 * fs), n = (int) ((t1 - t0) * fs);
        for (double c = -30; c <= 30; c += 6)
        {
            const double w = juce::MathConstants<double>::twoPi * hz * std::pow (2.0, c / 1200.0) / fs;
            const std::complex<double> step = std::polar (1.0, -w), turn = std::polar (1.0, juce::MathConstants<double>::twoPi / n);
            std::complex<double> s = 0, p = 1, q = 1;
            for (int i = 0; i < n; ++i) { s += (0.5 - 0.5 * q.real()) * (double) b.getSample (ch, a + i) * p; p *= step; q *= turn; }
            best = juce::jmax (best, 4.0 * std::abs (s) / n);
        }
        return 20.0 * std::log10 (best + 1.0e-9);
    }
    inline double hz (double midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }

    inline tn::Voices find (const juce::AudioBuffer<float>& b)
    {
        tn::Voices v;
        const auto mono = tn::poly::monoOf (b);
        tn::findVoices (tn::MonoSource::of (mono.data(), b.getNumSamples()), fs, v);
        return v;
    }
    inline const tn::Note* noteAt (const std::vector<tn::Note>& n, double midi, double t) { for (auto& x : n) if (! x.copy && std::abs (x.centre - midi) < 0.5 && x.start < t && x.end > t) return &x; return nullptr; }

    /** A chord's middle note moved, against the chord played so. */
    inline void moved()
    {
        double worst[3] {}, sum[3] {}, neighbours = 0, left = -200;
        int count = 0;
        juce::String all;
        for (int kind = 0; kind < 2; ++kind)
            for (double by : { 1.0, -2.0, 4.0 })
            {
                const std::vector<Tone> chord { { 0.3, 1.9, 48, kind, 0.5 }, { 0.3, 1.9, 55, kind, 0.3 }, { 0.3, 1.9, 64, kind, 0.7 } };
                auto other = chord;
                other[1].midi += by;
                const auto b = play (chord, 2.4), want = play (other, 2.4);
                const auto v = find (b);
                const auto* n = noteAt (v.notes, 55, 1.0);
                // (the note finder of Convert to MIDI may hear the octave over one of them too: an extra note, never one of the three less)
                if (n == nullptr || noteAt (v.notes, 48, 1.0) == nullptr || noteAt (v.notes, 64, 1.0) == nullptr || v.notes.size() > 4) { check (false, "Every voice: the three notes of a chord are found, and at most one more (" + juce::String ((int) v.notes.size()) + ")"); return; }
                const auto read = [&b] (juce::int64 s, int many, juce::AudioBuffer<float>& to) { for (int c = 0; c < to.getNumChannels(); ++c) for (int i = 0; i < many; ++i) to.setSample (c, i, s + i >= 0 && s + i < b.getNumSamples() ? b.getSample (c, (int) (s + i)) : 0.0f); return true; };
                std::vector<juce::AudioBuffer<float>> made;
                for (auto e : { tn::Engine::stretcher, tn::Engine::voice })
                {
                    auto x = *n;
                    x.pitchOffset = by;
                    tn::Stretch c;
                    tn::changeOf (read, 2, b.getNumSamples(), v, n->voice - 1, { x }, e, c);
                    auto o = b;
                    for (int ch = 0; ch < 2; ++ch) o.addFrom (ch, (int) c.at, c.audio, ch, 0, c.audio.getNumSamples());
                    made.push_back (o);
                }
                // (as the note editor's plug-in does it: each harmonic played again)
                { auto a = v.found; a.notes[(size_t) n->voice - 1].shift = by; auto o = b; tn::poly::render (o, a); made.push_back (o); }
                const auto clear = [&] (double f, std::initializer_list<double> of) { for (double m : of) for (int q = 1; q < 40; ++q) if (std::abs (q * hz (m) - f) < 14.0) return false; return true; };
                ++count;
                all << (kind == 0 ? " plucked " : " bowed ") << fixed (by, 0) << ":";
                for (size_t m = 0; m < made.size(); ++m)
                {
                    double off = 0; int of = 0;
                    for (int ch = 0; ch < 2; ++ch)
                        for (int h = 1; h <= 10; ++h)
                        {
                            if (const double f = h * hz (55 + by); clear (f, { 48.0, 64.0 }))
                                if (const double w = level (want, ch, 0.7, 1.6, f); w > -70) { off += juce::square (level (made[m], ch, 0.7, 1.6, f) - w); ++of; }
                            if (kind != 0 || m == 2) continue;                      // (a bowed one's harmonics are not in one place)
                            if (const double g = h * hz (55); clear (g, { 48.0, 64.0, 55 + by })) if (const double was = level (b, ch, 0.7, 1.6, g); was > -60) left = juce::jmax (left, level (made[m], ch, 0.7, 1.6, g) - was);
                            for (double x : { 48.0, 64.0 }) if (const double p = h * hz (x); clear (p, { 55.0, 55 + by, x == 48.0 ? 64.0 : 48.0 })) if (const double was = level (b, ch, 0.7, 1.6, p); was > -65) neighbours = juce::jmax (neighbours, std::abs (level (made[m], ch, 0.7, 1.6, p) - was));
                        }
                    const double rms = std::sqrt (off / juce::jmax (1, of));
                    worst[m] = juce::jmax (worst[m], rms); sum[m] += rms;
                    all << " " << fixed (rms, 1);
                }
            }
        check (sum[0] / count < 5.5 && sum[1] / count < 4.0 && sum[1] < sum[2] && worst[1] < 6.5, "Every voice: a note moved in a chord is as loud in each harmonic as if it had been played there (stretcher, voice, and before, in dB:" + all + ")");
        check (left < -30 && neighbours < 0.5, "Every voice: where it was there is nothing left of it (" + fixed (left, 0) + " dB), and its neighbours are as they were (" + fixed (neighbours, 2) + " dB)");

        // an octave over another: every one of its harmonics lies on one of the lower note's
        {
            namespace pl = tn::poly;
            const double binHz = fs / 4096.0;
            const auto low = [] (int h) { return 1.0 / h; };
            const auto high = [] (int h) { return 0.8 / (h * std::sqrt ((double) h)); };
            std::vector<float> f0 (1, 130.8f), f1 (1, 261.6f);
            std::vector<std::array<float, pl::maxHarm>> a0 (1), a1 (1);
            for (int h = 1; h <= pl::maxHarm; ++h)
            {
                const auto both = [&] (int of) { return std::sqrt (low (of) * low (of) + (of % 2 == 0 ? high (of / 2) * high (of / 2) : 0.0)); };
                a0[0][(size_t) h - 1] = (float) both (h);
                a1[0][(size_t) h - 1] = (float) both (2 * h);
            }
            pl::PolyNote n0, n1;
            n0.f0 = f0; n0.amp = a0; n1.f0 = f1; n1.amp = a1;
            std::vector<tn::Harmonics> levels;
            tn::tellApart ({ &n0, &n1 }, 0, binHz, levels);
            double off = 0, was = 0;
            for (int h = 1; h <= 8; ++h)
            {
                off = juce::jmax (off, std::abs (juce::Decibels::gainToDecibels (levels[0].level[(size_t) h - 1] / low (h))), std::abs (juce::Decibels::gainToDecibels (levels[1].level[(size_t) h - 1] / high (h))));
                was = juce::jmax (was, std::abs (juce::Decibels::gainToDecibels ((double) a1[0][(size_t) h - 1] / high (h))));
            }
            check (levels.size() == 2 && off < 1.5, "Every voice: of an octave each note's harmonics are told apart (" + fixed (off, 1) + " dB off at most; as measured, " + fixed (was, 1) + ")");
        }
    }

    /** An octave that is not there, heard over a note that is: taken off the list, its harmonics are the lower note's again, and go where that goes. */
    inline void notANote (const juce::File& d)
    {
        const auto file = d.getChildFile ("a false octave.wav");
        const auto b = play ({ { 0.3, 1.9, 48, 1, 0.5 }, { 0.3, 1.9, 55, 1, 0.3 } }, 2.4);
        writeWav (file, b, fs, 24);
        auto v = find (b);
        const auto* low = noteAt (v.notes, 48, 1.0);
        if (low == nullptr) { check (false, "Every voice: the low note is found"); return; }
        const int id = low->voice;
        v.found.notes.erase (std::remove_if (v.found.notes.begin(), v.found.notes.end(), [] (auto& n) { return n.pitch == 60; }), v.found.notes.end());
        auto ghost = v.found.notes[(size_t) id - 1];
        ghost.pitch = 60;
        std::vector<float> f0;
        std::vector<std::array<float, tn::poly::maxHarm>> amp;
        for (size_t i = 0; i < ghost.f0.size(); ++i)
        {
            f0.push_back (2.0f * ghost.f0[i]);
            amp.push_back ({});
            for (int h = 1; h <= tn::poly::maxHarm / 2; ++h) amp.back()[(size_t) h - 1] = ghost.amp[i][(size_t) (2 * h) - 1];
        }
        ghost.f0 = f0; ghost.amp = amp;
        v.found.notes.push_back (ghost);
        tn::layOut (v, b.getNumSamples());
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        // the low note a tone up: what is left at its second harmonic
        double left[2] {}, there[2] {};
        for (int without = 0; without < 2; ++without)
        {
            auto notes = v.notes;
            for (auto& n : notes) if (std::abs (n.centre - 48) < 0.5) n.pitchOffset = 2;
            if (without == 1) notes.erase (std::remove_if (notes.begin(), notes.end(), [] (auto& n) { return std::abs (n.centre - 60) < 0.5; }), notes.end());
            tn::MadeFile made;
            tn::Changes changes;
            const auto to = d.getChildFile ("without " + juce::String (without) + ".wav");
            if (const auto wrong = tn::makeVoicesFile (file, v, notes, nullptr, to, fm, {}, made, changes, tn::Engine::voice); wrong.isNotEmpty()) { check (false, "Every voice: " + wrong); return; }
            const auto now = spectraltest::readAll (to), was = spectraltest::readAll (file);
            left[without] = level (now, 0, 0.7, 1.6, hz (60)) - level (was, 0, 0.7, 1.6, hz (60));
            there[without] = level (now, 0, 0.7, 1.6, hz (62)) - level (was, 0, 0.7, 1.6, hz (60));
        }
        check (left[1] < -25 && left[1] < left[0] - 10 && std::abs (there[1]) < 4, "Every voice: a false octave taken off the list gives its harmonics back to the note under it, and they go with it (" + fixed (left[1], 0) + " dB left where they were, " + fixed (left[0], 0) + " with it on the list; " + fixed (there[1], 1) + " dB where they went)");
    }

    /** Edits one after the other are what they are at once; each costs its voice; nothing else is touched. */
    inline void files (const juce::File& d)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::vector<Tone> tones;
        const double roots[] { 48, 53, 55, 50, 52, 48 };
        for (int i = 0; i < 6; ++i) for (double k : { 0.0, 4.0, 7.0 }) tones.push_back ({ 0.2 + i * 0.9, 0.9 + i * 0.9, roots[i] + k + (k == 4.0 ? 12.0 : 0.0), 0, 0.3 + 0.05 * k });
        const auto b = play (tones, 6.0);
        const auto file = d.getChildFile ("six chords.wav");
        writeWav (file, b, fs, 24);
        const auto recording = spectraltest::readAll (file);
        const tn::AnalysisStore store (d.getChildFile ("kept"));
        const auto found = tn::findIn (file, fm, store, {}, nullptr, {}, tn::Kind::every);
        int right = 0;
        if (found != nullptr) for (auto& t : tones) right += noteAt (found->notes, t.midi, t.start + 0.3) != nullptr;
        check (found != nullptr && found->chords != nullptr && right >= 17 && found->notes.size() <= 24, "Every voice: the notes of six chords are found (" + juce::String (right) + " of 18, " + juce::String (found != nullptr ? (int) found->notes.size() : 0) + " in all)");
        if (found == nullptr || right < 17) return;
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto again = tn::findIn (file, fm, store, {}, nullptr, {}, tn::Kind::every);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            bool same = again != nullptr && again->notes.size() == found->notes.size() && again->all.analysis.frames.size() == found->all.analysis.frames.size() && again->chords->found.notes.size() == found->chords->found.notes.size();
            for (size_t i = 0; same && i < again->notes.size(); ++i) same = again->notes[i].centre == found->notes[i].centre && again->notes[i].start == found->notes[i].start && again->notes[i].id == found->notes[i].id;
            check (same && took < 400, "Every voice: kept, and read again the next time (" + fixed (took, 0) + " ms)");
        }
        const auto idOf = [&] (int i, double k) { const auto* n = noteAt (found->notes, roots[i] + k + (k == 4.0 ? 12.0 : 0.0), 0.5 + i * 0.9); return n != nullptr ? n->id : -1; };
        std::vector<std::pair<const char*, std::function<void (std::map<int, tn::Note*>&)>>> edits {
            { "up two", [&] (auto& n) { if (auto* x = n[idOf (1, 7.0)]) x->pitchOffset = 2; } }, { "muted", [&] (auto& n) { if (auto* x = n[idOf (3, 0.0)]) x->mute = true; } },
            { "another of the same chord", [&] (auto& n) { if (auto* x = n[idOf (1, 0.0)]) x->pitchOffset = -1; } }, { "later", [&] (auto& n) { if (auto* x = n[idOf (4, 4.0)]) { x->newStart = x->start + 0.15; x->newEnd = x->end + 0.15; } } },
            { "the first back", [&] (auto& n) { if (auto* x = n[idOf (1, 7.0)]) x->pitchOffset = 0; } }, { "softer", [&] (auto& n) { if (auto* x = n[idOf (5, 7.0)]) x->gainDb = -9; } } };
        auto notes = found->notes;
        tn::Changes changes;
        tn::MadeFile last;
        bool same = true, exact = true;
        juce::String wrong, said;
        int round = 0;
        double slowest = 0;
        for (auto& [what, how] : edits)
        {
            std::map<int, tn::Note*> by;
            for (auto& n : notes) by[n.id] = &n;
            how (by);
            tn::MadeFile made, whole;
            tn::Changes none;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            wrong << tn::makeVoicesFile (file, *found->chords, notes, last.file.existsAsFile() ? &last : nullptr, d.getChildFile ("chord step " + juce::String (++round) + ".wav"), fm, {}, made, changes);
            slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - t0);
            wrong << tn::makeVoicesFile (file, *found->chords, notes, nullptr, d.getChildFile ("chord whole.wav"), fm, {}, whole, none);
            const auto a = spectraltest::readAll (made.file), w = spectraltest::readAll (whole.file);
            if (notesinapp::off (a, w, 0, 30) != 0) { same = false; said << " " << what; }
            // between what was made: the recording
            std::vector<char> touched ((size_t) a.getNumSamples(), 0);
            for (auto& t : made.touched) for (int i = juce::jmax (0, (int) std::llround (t.start * fs)); i < juce::jmin (a.getNumSamples(), (int) std::llround (t.end * fs)); ++i) touched[(size_t) i] = 1;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) if (! touched[(size_t) i] && a.getSample (c, i) != recording.getSample (c, i)) exact = false;
            last = made;
        }
        check (wrong.isEmpty() && same, "Every voice: six edits one after the other make what they make at once, to the last bit (" + wrong + said + ")");
        check (exact, "Every voice: where no edited voice sounds it is the recording, bit for bit");
        std::cout << "        (an edit of a voice took " << fixed (slowest, 0) << " ms at most)" << std::endl;
        {
            // softer by 9 dB: the voice, not its neighbours
            const auto a = spectraltest::readAll (last.file);
            const double t0 = 0.3 + 5 * 0.9, t1 = t0 + 0.5, f = hz (roots[5] + 7), g = hz (roots[5]);
            const double down = level (a, 1, t0, t1, f) - level (recording, 1, t0, t1, f), beside = level (a, 0, t0, t1, g) - level (recording, 0, t0, t1, g);
            check (std::abs (down + 9.0) < 1.0 && std::abs (beside) < 0.3, "Every voice: turned down by 9 dB it is that (" + fixed (down, 1) + "), and the root stays (" + fixed (beside, 2) + ")");
        }
    }

    /** The chords of instruments, not of sines: nearly every note that was played is there to be edited, and few that were not. (Before the note
        finder of Convert to MIDI was the new one: 17 of the piano's 37, 27 of the other's 44, none of the strings' 16.) */
    inline void instruments()
    {
        int right = 0, wrote = 0, many = 0;
        juce::String all;
        for (auto* name : { "piano", "touch", "strings" })
        {
            const auto r = mididetectors::recording (name);
            const auto want = mididetectors::written (name);
            tn::Voices v;
            if (r.size() == 0 || want.empty()) { check (false, "Every voice: the recording of " + juce::String (name) + " is here"); return; }
            tn::findVoices (tn::MonoSource::of (r.data(), r.size()), r.fs, v);
            std::vector<char> taken (v.found.notes.size(), 0);
            int here = 0;
            for (auto& w : want)
                for (size_t i = 0; i < taken.size(); ++i)
                    if (const auto& n = v.found.notes[i]; ! taken[i] && n.pitch == w.pitch && std::abs (n.start - w.start) < 0.08) { taken[i] = 1; ++here; break; }
            right += here; wrote += (int) want.size(); many += (int) taken.size() - here;
            all << " " << name << " " << here << " of " << (int) want.size() << ", " << (int) taken.size() - here << " too many;";
        }
        check (right >= 0.88 * wrote && many <= 0.15 * wrote, "Every voice: the notes of a piano's and of strings' chords are found:" + all.dropLastCharacters (1));
    }

    inline void inTheApp (te::Engine& engine, const juce::File& d)
    {
        using E = tonkori::ui::NotesEditor;
        auto* loop = juce::MessageManager::getInstance();
        const auto file = d.getChildFile ("two chords.wav");
        writeWav (file, play ({ { 0.3, 1.3, 48, 0, 0.5 }, { 0.3, 1.3, 55, 0, 0.3 }, { 0.3, 1.3, 64, 0, 0.7 }, { 1.7, 2.8, 50, 0, 0.5 }, { 1.7, 2.8, 57, 0, 0.5 }, { 1.7, 2.8, 65, 0, 0.5 } }, 3.4), fs, 24);
        auto edit = aaftest::freshEdit (engine, d.getChildFile ("chords.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto& um = edit->getUndoManager();
        auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("two chords", file, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (4.4) }, {} }, false);
        sp::Keeper keeper (*edit);
        tn::HeldNote voice;
        voice.prepareToPlay (256, fs);
        juce::String said;
        E::Hooks h;
        h.edit = [&] { return edit.get(); };
        h.selectedClip = [&] { return (te::AudioClipBase*) c.get(); };
        h.keeper = [&] { return &keeper; };
        h.voice = [&] { return &voice; };
        h.say = [&] (const juce::String& s) { said = s; };
        const auto ready = [&] (E& e) { for (int i = 0; i < 400 && (e.isLooking() || e.all().empty()); ++i) loop->runDispatchLoopUntil (20); e.fit(); };
        {
            E e (std::move (h));
            e.setSize (1400, 420);
            e.setFollowing (false);
            ready (e);
            e.setKind (tn::Kind::every);
            ready (e);
            const auto many = e.all().size();
            bool six = true;
            for (double k : { 48.0, 55.0, 64.0 }) six = six && noteAt (e.all(), k, 0.8) != nullptr;
            for (double k : { 50.0, 57.0, 65.0 }) six = six && noteAt (e.all(), k, 2.2) != nullptr;
            check (e.kindShown() == tn::Kind::every && six && many <= 7 && ! tn::listOf (*c).isValid(), "Every Voice in the note editor: the six notes of two chords, and at most one more (" + juce::String ((int) e.all().size()) + ")");
            const auto* fifth = noteAt (e.all(), 55, 0.8);
            if (six && fifth != nullptr)
            {
                const int id = fifth->id;
                const auto note = [&] { for (auto& n : e.all()) if (n.id == id) return n; return tn::Note(); };
                e.setScale (0, 0);
                // dragged up by a tone, and heard on the way
                const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
                const auto event = [&] (juce::Point<float> at, juce::Point<float> from, bool dragged) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, left, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, dragged); };
                const auto a = e.placeOf (id), z = a.translated (0, -2.0f * e.boundsOf (id).getHeight());
                bool heard = false;
                e.mouseDown (event (a, a, false));
                for (int i = 1; i <= 10; ++i)
                {
                    e.mouseDrag (event (a + (z - a) * (0.1f * (float) i), a, true));
                    if (i == 6) for (int k = 0; k < 4; ++k) { juce::AudioBuffer<float> x (2, 1024); x.clear(); voice.getNextAudioBlock ({ &x, 0, 1024 }); heard = heard || x.getMagnitude (0, 1024) > 0.003f; }
                }
                e.mouseUp (event (z, a, true));
                keeper.finish (60000);
                const auto now = spectraltest::readAll (sp::beforeWarp (*c)), was = spectraltest::readAll (file);
                const double up = level (now, 0, 0.5, 1.2, hz (57)) - level (was, 0, 0.5, 1.2, hz (55)), gone = level (now, 0, 0.5, 1.2, hz (55)) - level (was, 0, 0.5, 1.2, hz (55)), root = level (now, 0, 0.5, 1.2, hz (48)) - level (was, 0, 0.5, 1.2, hz (48));
                check (std::abs (note().pitchOffset - 2) < 0.02 && heard && std::abs (up) < 2.0 && gone < -25 && std::abs (root) < 0.3, "Dragged up in the chord: heard on the way, it sounds there (" + fixed (up, 1) + " dB) and no longer where it was (" + fixed (gone, 0) + " dB), and the root is as it was (" + fixed (root, 2) + " dB)");
                check (tn::kindIn (tn::listOf (*c)) == tn::Kind::every && notesinapp::off (now, was, 1.6, 3.4) == 0, "The clip's list says that it is of every voice; the second chord is the recording, bit for bit (" + juce::String (juce::Decibels::gainToDecibels (notesinapp::off (now, was, 1.6, 3.4), -400.0), 0) + " dB, from 1.75 s " + juce::String (juce::Decibels::gainToDecibels (notesinapp::off (now, was, 1.75, 3.4), -400.0), 0) + ")");

                // saved, and opened again
                {
                    const auto session = d.getChildFile ("chords saved.tracktionedit");
                    edit->flushState();
                    if (auto xml = edit->state.createXml()) xml->writeTo (session);
                    auto again = te::loadEditFromFile (engine, session, te::Edit::forEditing);
                    bool there = false;
                    if (auto* t = again != nullptr ? te::getAudioTracks (*again).getFirst() : nullptr; t != nullptr && ! t->getClips().isEmpty())
                        if (auto* x = dynamic_cast<te::AudioClipBase*> (t->getClips()[0]))
                        {
                            sp::Keeper k (*again);
                            k.finish (60000);
                            const auto n = tn::notesIn (tn::listOf (*x));
                            there = n.size() == many && std::any_of (n.begin(), n.end(), [id] (auto& q) { return q.id == id && std::abs (q.pitchOffset - 2) < 0.02 && q.voice > 0; }) && notesinapp::off (spectraltest::readAll (sp::beforeWarp (*x)), now, 0, 3.4) == 0;
                        }
                    check (there, "Every voice: saved and opened again, it sounds the same");
                }

                // later in time, and once more: what a chord's note could not do before
                um.undo(); loop->runDispatchLoopUntil (10); e.showAgain();
                check (! tn::listOf (*c).isValid() && e.kindShown() == tn::Kind::every, "One Undo takes it back; the notes are still those of every voice");
                e.select ({ id });
                e.change ("Move Notes", [] (auto& n) { n.newStart = n.start + 1.0; n.newEnd = n.end + 1.0; });
                keeper.finish (60000);
                const auto later = spectraltest::readAll (sp::beforeWarp (*c));
                const double before_ = level (later, 0, 0.5, 1.1, hz (55)) - level (was, 0, 0.5, 1.1, hz (55)), there_ = level (later, 0, 1.5, 2.1, hz (55)) - level (was, 0, 0.5, 1.1, hz (55));
                check (before_ < -25 && std::abs (there_) < 3.0, "Every voice: one note of the chord a second later (" + fixed (there_, 1) + " dB there, " + fixed (before_, 0) + " dB where it was)");
                um.undo(); loop->runDispatchLoopUntil (10); e.showAgain();
                check (e.splitAt (id, 1.0 + 0.8) && e.all().size() == many + 1, "Every voice: a note of the chord is split (" + juce::String ((int) e.all().size()) + " notes)");
                e.select ({ id });
                check (e.mergeChosen() && e.all().size() == many, "Every voice: and merged with its own second half, not with another voice");
                um.undo(); um.undo(); loop->runDispatchLoopUntil (10); e.showAgain();

                // one voice again, with an edit there: a step of its own
                e.select ({ id });
                e.transpose (3, false);
                e.setKind (tn::Kind::one);
                ready (e);
                check (e.kindShown() == tn::Kind::one && ! tn::listOf (*c).isValid() && said.contains ("One Undo"), "One Voice: the edited notes of every voice are away, and it says so");
                um.undo(); loop->runDispatchLoopUntil (10); e.showAgain(); ready (e);
                check (e.kindShown() == tn::Kind::every && note().pitchOffset == 3, "One Undo brings them back, as every voice");
                keeper.finish (60000);
                juce::Image picture (juce::Image::RGB, 1400, 420, true, juce::SoftwareImageType());
                { juce::Graphics g (picture); e.paintEntireComponent (g, true); }
                if (const auto to = juce::SystemStats::getEnvironmentVariable ("TONKORI_PICTURES", {}); to.isNotEmpty()) { juce::FileOutputStream o (juce::File (to).getChildFile ("every-voice.png")); o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (picture, o); }
            }
        }
    }

    /** Edits that were made when the voices were found otherwise (another number for each, other frames, one more, one less) stay on their notes. */
    inline void older (te::Engine& engine, const juce::File& d)
    {
        const auto file = d.getChildFile ("older chords.wav");
        const auto b = play ({ { 0.3, 1.3, 48, 0, 0.5 }, { 0.3, 1.3, 55, 0, 0.3 }, { 0.3, 1.3, 64, 0, 0.7 }, { 1.7, 2.8, 50, 0, 0.5 }, { 1.7, 2.8, 57, 0, 0.5 }, { 1.7, 2.8, 65, 0, 0.5 } }, 3.4);
        writeWav (file, b, fs, 24);
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        const auto found = tn::findIn (file, fm, tn::AnalysisStore::usual(), {}, nullptr, {}, tn::Kind::every);
        const auto* fifth = found != nullptr ? noteAt (found->notes, 55, 0.8) : nullptr;
        const auto* third = found != nullptr ? noteAt (found->notes, 64, 0.8) : nullptr;
        const auto* later = found != nullptr ? noteAt (found->notes, 57, 2.2) : nullptr;
        if (fifth == nullptr || third == nullptr || later == nullptr) { check (false, "Every voice: the notes for the older list are found"); return; }

        // as they are changed now
        const double cut = 0.5 * (third->start + third->end);
        auto now = found->notes;
        for (auto& n : now) if (n.id == fifth->id) n.pitchOffset = 2; else if (n.id == later->id) n.gainDb = -9;
        for (size_t i = 0; i < now.size(); ++i)
            if (now[i].id == third->id)
            {
                auto second = now[i];
                now[i].end = cut; now[i].lastFrame = tn::frameIn (found->all.analysis, *third, cut) - 1;
                second.start = cut; second.firstFrame = now[i].lastFrame + 1; second.id = 0; second.mute = true;
                now.push_back (second);
                break;
            }
        auto copy = *fifth;
        copy.id = 0; copy.copy = true; copy.newStart = 1.75; copy.newEnd = 1.75 + copy.end - copy.start;
        now.push_back (copy);
        tn::number (now);
        tn::inOrder (now);

        // and as another finding would have written the same down
        auto then = now;
        const int many = (int) found->notes.size();
        for (auto& n : then)
        {
            n.voice = many + 1 - n.voice; n.firstFrame += 7; n.lastFrame += 7;
            if (n.start != cut) n.start = juce::jmax (0.0, n.start - 0.006);
            if (n.end != cut) n.end += 0.02;
        }
        const auto* root = noteAt (found->notes, 48, 0.8);
        if (root != nullptr) then.erase (std::remove_if (then.begin(), then.end(), [root] (auto& n) { return n.id == root->id; }), then.end());          // not heard then
        auto ghost = *later;
        ghost.id = 900; ghost.voice = many + 5; ghost.centre = 81; ghost.pitchOffset = -12;                                                       // heard then, and not now
        then.push_back (ghost);

        int lost = 0;
        const auto carried = tn::carried (then, *found->chords, &lost);
        bool same = carried.size() == now.size() && lost == 1;
        juce::String why = juce::String ((int) carried.size()) + " notes of " + juce::String ((int) now.size()) + ", " + juce::String (lost) + " not found";
        for (auto& n : now)
        {
            const auto it = std::find_if (carried.begin(), carried.end(), [&n] (auto& c) { return c.voice == n.voice && c.copy == n.copy && std::abs (c.start - n.start) < 1.0e-6; });
            const bool ok = it != carried.end() && std::abs (it->end - n.end) < 1.0e-6 && it->firstFrame == n.firstFrame && it->lastFrame == n.lastFrame && it->pitchOffset == n.pitchOffset && it->gainDb == n.gainDb && it->mute == n.mute && (root == nullptr || n.id == root->id || it->id == n.id);
            if (! ok) why << "; the one at " << fixed (n.centre, 0) << (n.copy ? " (a copy)" : "") << " is another";
            same = same && ok;
        }
        check (same, "Every voice: edits made when the notes were numbered otherwise are on their own notes again: moved, split, silent, copied (" + why + ")");

        // in a session: what was saved then sounds as it would now, and is written down anew with the next edit
        auto edit = aaftest::freshEdit (engine, d.getChildFile ("older.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        auto& um = edit->getUndoManager();
        auto* loop = juce::MessageManager::getInstance();
        const auto clip = [&] (int track, const std::vector<tn::Note>& notes, bool old)
        {
            auto c = te::getAudioTracks (*edit)[track]->insertWaveClip ("chords", file, { { te::TimePosition(), te::TimePosition::fromSeconds (3.4) }, {} }, false);
            tn::setNotes (*c, notes, nullptr);
            auto l = tn::listOf (*c);
            l.setProperty (tn::kindProp, 1, nullptr);
            if (! old) l.setProperty (tn::voicesProp, tn::voicesVersion, nullptr);
            return c;
        };
        auto a = clip (0, now, false), c = clip (1, then, true);
        sp::Keeper keeper (*edit);
        keeper.finish (60000);
        const auto one = spectraltest::readAll (sp::beforeWarp (*a)), two = spectraltest::readAll (sp::beforeWarp (*c)), was = spectraltest::readAll (file);
        const double off = notesinapp::off (one, two, 0, 3.4), changed = notesinapp::off (one, was, 0, 3.4);
        check (off == 0 && changed > 0.01, "Every voice: a session saved then sounds as if it had been edited now (" + juce::String (juce::Decibels::gainToDecibels (off, -400.0), 0) + " dB between them)");

        using E = tonkori::ui::NotesEditor;
        juce::String said;
        E::Hooks h;
        h.edit = [&] { return edit.get(); };
        h.selectedClip = [&] { return (te::AudioClipBase*) c.get(); };
        h.keeper = [&] { return &keeper; };
        h.say = [&] (const juce::String& s) { said = s; };
        E e (std::move (h));
        e.setSize (1400, 420);
        for (int i = 0; i < 400 && (e.isLooking() || e.all().empty()); ++i) loop->runDispatchLoopUntil (20);
        const auto* shown = noteAt (e.all(), 55, 0.8);
        check (shown != nullptr && shown->pitchOffset == 2 && said.contains ("1 edited note") && tn::ofOtherVoices (tn::listOf (*c)), "Every voice: the note editor shows them on their notes, and says that one is not found any more");
        if (shown == nullptr) return;
        e.select ({ shown->id });
        e.transpose (1, false);
        const auto* next = noteAt (e.all(), 55, 0.8);
        const auto after = tn::notesIn (tn::listOf (*c));
        check (next != nullptr && next->pitchOffset == 3 && ! tn::ofOtherVoices (tn::listOf (*c)) && after.size() == now.size(), "Every voice: the next edit writes them down as they are found now");
        um.undo(); loop->runDispatchLoopUntil (10); e.showAgain();
        const auto* back = noteAt (e.all(), 55, 0.8);
        check (back != nullptr && back->pitchOffset == 2 && tn::ofOtherVoices (tn::listOf (*c)), "Every voice: and one Undo has the list as it was saved");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        std::cout << "[268] Every voice in the clip: the notes of a chord, each a line of its own" << std::endl;
        const auto d = dir.getChildFile ("notes chords");
        d.deleteRecursively(); d.createDirectory();
        setenv ("TONKORI_NOTES_KEPT", d.getChildFile ("kept").getFullPathName().toRawUTF8(), 1);
        moved();
        instruments();
        notANote (d);
        files (d);
        inTheApp (engine, d);
        older (engine, d);
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }
}

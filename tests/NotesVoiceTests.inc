// Included by EngineSelfTest.cpp, after NoteBench.inc. Group 265: Tonkori's own way of moving a sung note, in 64 bits: against the same voice
// sung where the note is moved to, beside the stretching library; what is not changed is the recording, before the note and after it.

namespace notesvoice
{
    namespace tn = tonkori::notes;
    using notesdetect::sing; using notesdetect::Sung; using notesdetect::Sound; using notesdetect::hear;
    using notesediting::two;

    inline juce::AudioBuffer<float> own (const juce::AudioBuffer<float>& b, double fs, const notesdetect::Heard& h, const std::vector<tn::Note>& n) { return tn::render (b, fs, h.all.analysis, n, tn::Engine::voice); }

    inline void known()
    {
        const double fs = 48000.0;
        double worst = -200, gained = 200, cents = 0, colour = 0;
        for (const double by : { 3.0, -3.0, 7.0 })
            for (const double midi : { 48.0, 57.0 })
            {
                const Sound rich { 1, 1, 0, 1, 90 };
                const auto t = sing (fs, { { 0.2, 1.7, midi, 25, 5.2 } }, 1.9, rich), want = sing (fs, { { 0.2, 1.7, midi + by, 25, 5.2 } }, 1.9, rich);
                const auto h = hear (t.audio, fs);
                if (h.notes.size() != 1) { check (false, "One note is found"); return; }
                auto n = h.notes;
                n[0].pitchOffset = by;
                const auto a = own (t.audio, fs, h, n), b = tn::render (t.audio, fs, h.all.analysis, n);
                const double mine = notebench::unlike (a, want.audio, fs, 0.4, 1.5), library = notebench::unlike (b, want.audio, fs, 0.4, 1.5);
                worst = juce::jmax (worst, mine); gained = juce::jmin (gained, library - mine);
                const notesediting::Line is (a, fs), was (want.audio, fs);
                for (double x = 0.4; x < 1.5; x += 0.005) cents = juce::jmax (cents, 100.0 * std::abs (is.at (x) - was.at (x)));
                colour = juce::jmax (colour, notebench::formants (a, want.audio, fs, 0.5, 1.4, tn::midiToHz (midi + by)).first);
            }
        check (worst < -16 && gained > 4.8, "Voice: six moves of 3 and 7 semitones against the same voice sung there: what differs is " + two (worst) + " dB of it at the most, and at least " + two (gained) + " dB less than with the library (a third is 4.8)");
        check (cents < 2.0, "Voice: a move lands within " + two (cents) + " cents, vibrato and all");
        check (colour < 1.0, "Voice: the colour of the voice stays: its harmonics are within " + two (colour) + " dB on average");
        // vibrato out
        const auto t = sing (fs, { { 0.2, 1.7, 57, 50, 5.5 } }, 1.9);
        const auto h = hear (t.audio, fs);
        auto n = h.notes;
        for (auto& x : n) x.modulationAmount = 0;
        const double left = n.size() == 1 ? notebench::atRest (own (t.audio, fs, h, n), fs, 0.4, 1.5, 57) : 100;
        check (left < 2.0, "Voice: a vibrato of 50 cents taken out leaves " + two (left));
    }

    inline void beside()
    {
        const double fs = 48000.0;
        // three notes in one breath and an s; the middle one is moved. In stereo, one side quieter
        auto b = notesediting::legato (fs, 0.3, 2.1, 3.2, [] (double t) { return t < 0.9 ? 57.0 : t < 1.5 ? 60.0 : 64.0; });
        const auto last = notesediting::legato (fs, 2.4, 3.0, 3.2, [] (double) { return 57.0; });
        b.addFrom (0, 0, last, 0, 0, b.getNumSamples());
        notesdetect::hiss (b, fs, 2.22, 2.38, 0.15f, 5000);
        juce::AudioBuffer<float> both (2, b.getNumSamples());
        both.copyFrom (0, 0, b, 0, 0, b.getNumSamples()); both.copyFrom (1, 0, b, 0, 0, b.getNumSamples()); both.applyGain (1, 0, b.getNumSamples(), 0.4f);
        const auto h = hear (b, fs);
        if (h.notes.size() != 4) { check (false, "Four notes are found (" + juce::String ((int) h.notes.size()) + ")"); return; }
        auto n = h.notes;
        n[1].pitchOffset = 2.5;
        const auto o = tn::render (both, fs, h.all.analysis, n, tn::Engine::voice);
        const auto differs = [&] (double from, double to, int c) { double s = 0, e = 0; for (int i = (int) (from * fs); i < (int) (to * fs); ++i) { s += juce::square ((double) o.getSample (c, i) - both.getSample (c, i)); e += juce::square ((double) both.getSample (c, i)); } return 10.0 * std::log10 (s / juce::jmax (1.0e-30, e) + 1.0e-30); };
        check (differs (0.3, 0.7, 0) < -290 && differs (1.72, 3.2, 0) < -290, "Voice: what is sung before the note, and from a fifth of a second after it, is the recording to the bit");
        check (differs (1.62, 1.72, 0) < -60, "Voice: in the note after it every harmonic turns back to its place: " + two (differs (1.62, 1.72, 0)) + " dB off there");
        double jump = 0, usual = 0;
        for (int i = (int) (0.35 * fs); i < (int) (2.05 * fs); ++i) { jump = juce::jmax (jump, (double) std::abs (o.getSample (0, i) - o.getSample (0, i - 1))); usual = juce::jmax (usual, (double) std::abs (both.getSample (0, i) - both.getSample (0, i - 1))); }
        check (jump < 1.5 * usual, "Voice: no click anywhere (the steepest step is " + juce::String (jump / usual, 2) + " of the recording's)");
        double side = 0;
        for (int i = (int) (0.9 * fs); i < (int) (1.6 * fs); ++i) side = juce::jmax (side, (double) std::abs (o.getSample (1, i) - 0.4f * o.getSample (0, i)));
        check (side < 1.0e-4, "Voice: it stays where it is between left and right (" + juce::String (side, 7) + ")");
        const notesediting::Line l (o, fs);
        check (std::abs (l.at (1.2) - 62.5) < 0.02 && std::abs (l.at (1.8) - 64) < 0.02, "Voice: the note is where it was put (" + two (l.at (1.2)) + "), the next where it was");
        // the s is let be when its note is moved
        n = h.notes; n[3].pitchOffset = -5;
        const auto s = tn::render (both, fs, h.all.analysis, n, tn::Engine::voice);
        double hissed = 0;
        for (int i = (int) (2.25 * fs); i < (int) (2.35 * fs); ++i) hissed = juce::jmax (hissed, (double) std::abs (s.getSample (0, i) - both.getSample (0, i)));
        check (hissed == 0.0, "Voice: the s before a note that is moved is the recording, to the bit");
        // the same twice, and nothing asked is nothing done
        const auto again = tn::render (both, fs, h.all.analysis, n, tn::Engine::voice);
        double twice = 0;
        for (int i = 0; i < again.getNumSamples(); ++i) twice = juce::jmax (twice, (double) std::abs (again.getSample (0, i) - s.getSample (0, i)));
        check (twice == 0.0, "Voice: made twice it is the same");
        int asked = 0;
        const auto stopped = tn::render (tn::onDisk (both, fs), h.all.analysis, n, [&asked] { return ++asked < 6; }, nullptr, nullptr, tn::Engine::voice);
        check (stopped == nullptr, "Voice: it stops when it is told to");
    }

    inline void breath()
    {
        // a voice with breath in it: what is not the voice stays, neither moved nor torn
        const double fs = 48000.0;
        auto t = sing (fs, { { 0.2, 1.9, 55, 20, 5.3 } }, 2.1, { 1, 1, 0, 1, 30 });
        juce::AudioBuffer<float> air (1, t.audio.getNumSamples());
        air.clear();
        notesdetect::hiss (air, fs, 0.2, 1.9, 0.02f, 9000);
        auto b = t.audio;
        b.addFrom (0, 0, air, 0, 0, b.getNumSamples());
        const auto h = hear (b, fs);
        if (h.notes.size() != 1) { check (false, "One note is found"); return; }
        auto n = h.notes;
        n[0].pitchOffset = 4;
        const auto high = [&] (const juce::AudioBuffer<float>& x)                 // over 10 kHz: only the air is there
        {
            juce::AudioBuffer<float> y (x);
            for (int k = 0; k < 3; ++k) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, 11000)); f.processSamples (y.getWritePointer (0), y.getNumSamples()); }
            return notesediting::levelDb (y, fs, 0.5, 1.6);
        };
        const double was = high (b), mine = high (own (b, fs, h, n));
        check (std::abs (mine - was) < 1.0, "Voice: the breath in a note moved up 4 is as loud as it was (" + two (mine - was) + " dB)");
    }

    inline void wide()
    {
        // any rate, low and high
        juce::String wrong;
        for (auto& [fs, midi] : { std::pair<double, double> { 44100.0, 40.0 }, { 96000.0, 60.0 }, { 192000.0, 52.0 }, { 48000.0, 84.0 } })
        {
            const auto t = sing (fs, { { 0.2, 1.2, midi } }, 1.4, { 1, 1, 0, 1, 20 });
            const auto h = hear (t.audio, fs);
            if (h.notes.size() != 1) { wrong << " " << two (midi) << ": not one note"; continue; }
            auto n = h.notes;
            n[0].pitchOffset = -1.5;
            const auto o = own (t.audio, fs, h, n);
            const notesediting::Line l (o, fs);
            for (double x : { 0.5, 0.7, 0.9 }) if (std::abs (l.at (x) - midi + 1.5) > 0.03) wrong << " " << two (midi) << " at " << fs << ": " << two (l.at (x));
        }
        check (wrong.isEmpty(), "Voice: from E2 to C6, at 44.1 to 192 kHz, a note moved down 1.5 is there" + wrong);
        // two voices at once are not for it: the stretcher does them
        const double fs = 48000.0;
        auto a = notesediting::legato (fs, 0.2, 1.4, 1.6, [] (double) { return 57.0; });
        const auto c = notesediting::legato (fs, 0.2, 1.4, 1.6, [] (double) { return 63.4; });
        a.addFrom (0, 0, c, 0, 0, a.getNumSamples(), 1.6f);
        const auto one = notesediting::legato (fs, 0.2, 1.4, 1.6, [] (double) { return 57.0; });
        const auto part = [&] (const juce::AudioBuffer<float>& b)
        {
            std::vector<std::vector<double>> x (1);
            for (int i = 0; i < b.getNumSamples(); ++i) x[0].push_back (b.getSample (0, i));
            tn::Resynth::Plan p;
            p.hertz = [] (double) { return tn::midiToHz (57.0); }; p.semitones = [] (double) { return 2.0; }; p.formant = [] (double) { return 0.0; };
            double voice = -1;
            tn::Resynth::run (x, fs, p, (int) (0.25 * fs), (int) (1.35 * fs), {}, &voice);
            return voice;
        };
        const double single = part (one), two_ = part (a);
        check (single > 0.95 && two_ < 0.7, "Voice: it knows how much of a sound is the one voice it moves (" + two (single) + "; with another one beside it " + two (two_) + "): under 0.7 the stretcher does the work");
    }

    /** The choice, in the clip: another file, a step of Undo, saved. */
    inline void chosen (te::Engine& engine, const juce::File& dir)
    {
        namespace sp = tonkori::spectral;
        const double fs = 48000.0;
        const auto d = dir.getChildFile ("notes voice");
        d.deleteRecursively(); d.createDirectory();
        setenv ("TONKORI_NOTES_KEPT", d.getChildFile ("kept").getFullPathName().toRawUTF8(), 1);
        const auto file = d.getChildFile ("two notes.wav");
        writeWav (file, sing (fs, { { 0.2, 0.9, 57 }, { 1.2, 1.9, 60 } }, 2.2).audio, fs, 24);
        auto edit = aaftest::freshEdit (engine, d.getChildFile ("voice.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("two notes", file, { { te::TimePosition(), te::TimePosition::fromSeconds (2.2) }, {} }, false);
        auto& um = edit->getUndoManager();
        sp::Keeper keeper (*edit);
        tonkori::ui::NotesEditor::Hooks h;
        h.edit = [&] { return edit.get(); };
        h.selectedClip = [&] { return (te::AudioClipBase*) c.get(); };
        h.keeper = [&] { return &keeper; };
        {
            tonkori::ui::NotesEditor e (std::move (h));
            e.setSize (1200, 400);
            for (int i = 0; i < 300 && e.all().empty(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            if (e.all().size() != 2) { check (false, "Two notes are found"); return; }
            e.select ({ e.all()[0].id });
            e.transpose (2, false);
            keeper.finish (30000);
            const auto before = sp::beforeWarp (*c);
            const auto first = spectraltest::readAll (before);
            e.setEngine (true);
            keeper.finish (30000);
            const auto after = sp::beforeWarp (*c);
            const auto second = spectraltest::readAll (after);
            const notesediting::Line l (second, fs);
            check (before != after && notesediting::apart (first, second, fs, 0.4, 0.8) > 1.0e-4 && std::abs (l.at (0.6) - 59) < 0.02 && notesediting::apart (first, second, fs, 1.1, 2.2) == 0.0, "Voice: chosen for the clip, its notes are moved that way, and nothing else is touched");
            const auto saved = juce::ValueTree::fromXml (*c->state.createXml());
            check (tn::engineIn (saved.getChildWithName (sp::notesType)) == tn::Engine::voice, "Voice: the choice is saved with the clip");
            um.undo();
            keeper.finish (30000);
            check (sp::beforeWarp (*c) == before, "Voice: one Undo, and it is moved as before");
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        std::cout << "[265] Notes: a sung note at another pitch, made by Tonkori itself, in 64 bits" << std::endl;
        known();
        beside();
        breath();
        wide();
        chosen (engine, dir);
    }
}

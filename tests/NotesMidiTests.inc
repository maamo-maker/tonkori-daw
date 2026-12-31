// Included by EngineSelfTest.cpp, after the chords' tests. Group 269: the notes of a recording as a MIDI clip, as they are now, at their nearest
// keys or with their bends; a MIDI clip as their guide; the sound itself behind the notes in the editor; the notes over the sound in the Spectral
// Editor, a note as a region there, and a stroke that finds its tone.

#include "ui/NotesDock.h"
#include "spectral/Ridge.h"

namespace notesmidi
{
    namespace tn = tonkori::notes;
    namespace sp = tonkori::spectral;
    using tonkori::numbers::fixed;
    constexpr double fs = 48000.0;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        std::cout << "[269] Notes to MIDI, and the sound behind the notes" << std::endl;
        using E = tonkori::ui::NotesEditor;
        const auto d = dir.getChildFile ("notes midi");
        d.deleteRecursively(); d.createDirectory();
        setenv ("TONKORI_NOTES_KEPT", d.getChildFile ("kept").getFullPathName().toRawUTF8(), 1);
        auto* loop = juce::MessageManager::getInstance();
        // three notes: one with a vibrato, one 30 cents over its key and half as loud
        auto b = notesdetect::sing (fs, { { 0.2, 1.0, 57, 50 }, { 2.4, 3.2, 64 } }, 3.6).audio;
        const auto soft = notesdetect::sing (fs, { { 1.2, 2.2, 60.3 } }, 3.6).audio;
        b.addFrom (0, 0, soft, 0, 0, b.getNumSamples(), 0.5f);
        const auto file = d.getChildFile ("three notes.wav");
        writeWav (file, b, fs, 24);
        auto edit = aaftest::freshEdit (engine, d.getChildFile ("midi.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto& um = edit->getUndoManager();
        auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("three notes", file, { { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (5.6) }, {} }, false);
        sp::Keeper keeper (*edit);
        juce::String said;
        E::Hooks h;
        h.edit = [&] { return edit.get(); };
        h.selectedClip = [&] { return (te::AudioClipBase*) c.get(); };
        h.keeper = [&] { return &keeper; };
        h.say = [&] (const juce::String& s) { said = s; };
        {
            E e (std::move (h));
            e.setSize (1200, 420);
            e.setFollowing (false);
            for (int i = 0; i < 400 && (e.isLooking() || e.all().empty()); ++i) loop->runDispatchLoopUntil (20);
            e.fit();
            if (e.all().size() != 3) { check (false, "Notes to MIDI: three notes are found (" + juce::String ((int) e.all().size()) + ")"); unsetenv ("TONKORI_NOTES_KEPT"); return; }
            const auto at = [&] (const te::MidiNote& n, te::MidiClip& m) { return edit->tempoSequence.toTime (te::BeatPosition::fromBeats (edit->tempoSequence.toBeats (m.getPosition().getStart()).inBeats() + n.getStartBeat().inBeats())).inSeconds(); };
            const auto line = [] (te::MidiClip& m) { std::vector<te::MidiNote*> v (m.getSequence().getNotes().begin(), m.getSequence().getNotes().end()); std::sort (v.begin(), v.end(), [] (auto* x, auto* y) { return x->getStartBeat() < y->getStartBeat(); }); return v; };

            auto* plain = e.toMidi (false);
            if (plain == nullptr) { check (false, "Notes to MIDI: a clip is made"); unsetenv ("TONKORI_NOTES_KEPT"); return; }
            auto n = line (*plain);
            const auto tracks = te::getAudioTracks (*edit);
            check (tracks.size() == 2 && plain->getTrack() == tracks[1] && plain->getPosition().getStart() == c->getPosition().getStart() && plain->getName() == "three notes notes" && said.startsWith ("3 notes"), "Notes to MIDI: a clip on a track under the recording's, as long as it");
            const bool keys = n.size() == 3 && n[0]->getNoteNumber() == 57 && n[1]->getNoteNumber() == 60 && n[2]->getNoteNumber() == 64;
            const double off = n.size() == 3 ? juce::jmax (std::abs (at (*n[0], *plain) - 2.2), std::abs (at (*n[1], *plain) - 3.2), std::abs (at (*n[2], *plain) - 4.4)) : 9.0;
            check (keys && off < 0.05 && ! tonkori::mpe::hasExpression (plain->getSequence()), "Notes to MIDI: the nearest keys, when they were sung (" + juce::String (juce::roundToInt (1000 * off)) + " ms off at most), without bends");
            check (n.size() == 3 && n[1]->getVelocity() < n[0]->getVelocity() - 8 && n[0]->getVelocity() <= 120, "Notes to MIDI: a note sung half as loud is played softer (" + (n.size() == 3 ? juce::String (n[0]->getVelocity()) + ", " + juce::String (n[1]->getVelocity()) : juce::String()) + ")");
            um.undo();
            check (te::getAudioTracks (*edit).size() == 1, "Notes to MIDI: one Undo takes the track away");

            // as they are now: one moved, with the bends of all
            e.select ({ e.all()[2].id });
            e.transpose (-3, false);
            e.select ({});
            if (auto* bent = e.toMidi (true))
            {
                n = line (*bent);
                const auto swing = [] (const te::MidiNote& x) { double lo = 1.0e9, hi = -1.0e9, sum = 0; int k = 0; for (auto& [q, v] : tonkori::mpe::bendPoints (x)) { lo = juce::jmin (lo, (double) v); hi = juce::jmax (hi, (double) v); sum += v; ++k; } return std::array<double, 3> { lo, hi, k > 0 ? sum / k : 99.0 }; };
                const auto s0 = n.size() == 3 ? swing (*n[0]) : std::array<double, 3> {}, s1 = n.size() == 3 ? swing (*n[1]) : std::array<double, 3> {};
                check (n.size() == 3 && n[2]->getNoteNumber() == 61 && bent->getMPEMode(), "Notes to MIDI with their bends: a note that was moved is where it was moved to, and the clip plays as MPE");
                check (n.size() == 3 && s0[1] - s0[0] > 0.6 && s0[1] - s0[0] < 1.4 && std::abs (s1[2] - 0.3) < 0.06, "Notes to MIDI with their bends: the vibrato is there (" + fixed (s0[0], 2) + " to " + fixed (s0[1], 2) + "), and 30 cents over the key are (" + fixed (s1[2], 2) + ")");
            }
            else check (false, "Notes to MIDI with their bends: a clip is made");
            um.undo(); um.undo();
            loop->runDispatchLoopUntil (20); e.showAgain();

            // the chosen ones alone, of a clip that is turned round
            um.beginNewTransaction ("Reverse");
            c->setIsReversed (true);
            keeper.finish (30000);
            loop->runDispatchLoopUntil (60); e.showAgain();
            for (int i = 0; i < 200 && (e.isLooking() || e.all().empty()); ++i) loop->runDispatchLoopUntil (20);
            e.select ({ e.all()[0].id });
            if (auto* one = e.toMidi (false)) { n = line (*one); check (n.size() == 1 && n[0]->getNoteNumber() == 57 && std::abs (at (*n[0], *one) - (2.0 + 3.6 - 1.0)) < 0.06, "Notes to MIDI: one chosen note of a clip that is turned round lies where it is heard"); }
            else check (false, "Notes to MIDI: a chosen note of a clip that is turned round");
            um.undo(); um.undo();
            loop->runDispatchLoopUntil (60); e.showAgain();
            e.select ({});

            // the sound behind the notes
            const auto shot = [&] { juce::Image picture (juce::Image::RGB, 1200, 420, true, juce::SoftwareImageType()); juce::Graphics g (picture); e.paintEntireComponent (g, true); return picture; };
            const auto without = shot();
            check (e.keyPressed (juce::KeyPress ('b', juce::ModifierKeys(), 'b')) && e.isSoundShown(), "B shows the sound behind the notes");
            for (int i = 0; i < 250 && ! e.isSoundDrawn(); ++i) { shot(); loop->runDispatchLoopUntil (20); }
            const auto with = shot();
            // over the last note, an octave up: its second harmonic; two semitones beside that, less
            const auto box = e.boundsOf (e.all()[2].id);
            const float octave = 12.0f * box.getHeight();
            const auto bright = [&] (const juce::Image& i, float y) { double s = 0; int k = 0; for (float x = box.getX() + 20; x < box.getRight() - 20; x += 2) if (y > 60 && y < 420) { s += i.getPixelAt ((int) x, (int) y).getBrightness(); ++k; } return k > 0 ? s / k : -1.0; };
            const float high = box.getCentreY() - octave;
            const bool room = high > 62;
            const double own = room ? bright (with, high) : bright (with, box.getCentreY() + 2.0f * box.getHeight() + 1.0f), beside = bright (with, room ? high + 2.5f * box.getHeight() : box.getCentreY() + 4.5f * box.getHeight());
            int changed = 0;
            for (int y = 60; y < 420; y += 3) for (int x = 60; x < 1200; x += 3) changed += with.getPixelAt (x, y) != without.getPixelAt (x, y);
            check (e.isSoundDrawn() && changed > 3000 && (! room || own > beside + 0.05), "The sound lies behind the notes: a harmonic is where it is (" + juce::String (changed) + " points, " + fixed (own, 2) + " on it and " + fixed (beside, 2) + " beside)");
            if (const auto to = juce::SystemStats::getEnvironmentVariable ("TONKORI_PICTURES", {}); to.isNotEmpty()) { juce::FileOutputStream o (juce::File (to).getChildFile ("sound-behind.png")); o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (with, o); }
            e.keyPressed (juce::KeyPress ('b', juce::ModifierKeys(), 'b'));
            check (! e.isSoundShown() && shot().getPixelAt (600, 200) == without.getPixelAt (600, 200), "B again, and it is away");
        }
        // a MIDI clip as the guide: an octave over what was sung, its times a little off
        {
            E::Hooks g;
            g.edit = [&] { return edit.get(); }; g.selectedClip = [&] { return (te::AudioClipBase*) c.get(); }; g.keeper = [&] { return &keeper; }; g.say = [&] (const juce::String& s) { said = s; };
            std::vector<juce::String> opened;
            g.openSpectral = [&] (te::AudioClipBase& x) { opened.push_back (x.getName()); };
            E e (std::move (g));
            e.setSize (1200, 420); e.setFollowing (false);
            for (int i = 0; i < 400 && (e.isLooking() || e.all().empty()); ++i) loop->runDispatchLoopUntil (20);
            check (e.guides().empty(), "Follow a MIDI clip: with none beside the clip there is none to follow");
            um.beginNewTransaction ("Guide");
            edit->ensureNumberOfAudioTracks (2);
            auto guide = te::getAudioTracks (*edit)[1]->insertMIDIClip ("Lead", { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (7.0) }, nullptr);
            const auto put = [&] (int key, double from, double to)
            {
                const auto b = [&] (double s) { return edit->tempoSequence.toBeats (te::TimePosition::fromSeconds (s)).inBeats() - edit->tempoSequence.toBeats (guide->getPosition().getStart()).inBeats(); };
                guide->getSequence().addNote (key, te::BeatPosition::fromBeats (b (from)), te::BeatDuration::fromBeats (b (to) - b (from)), 100, 0, &um);
            };
            put (71, 2.1, 3.1); put (72, 3.25, 4.3); put (77, 4.5, 5.4);                    // (sung: A 57, C 60.3, E 64, at 2.2, 3.2, 4.4; asked: B, C, F)
            um.beginNewTransaction();
            const auto was = e.all();
            const bool all = e.guides().size() == 1 && e.followMidi (*guide, false) == 3;
            check (all && said == "3 notes follow Lead, 1 octave under it", "Follow a MIDI clip: every note finds its own (" + said + ")");
            const auto now = e.all();
            check (now.size() == 3 && std::abs (now[0].editedCentre() - 59) < 1.0e-6 && std::abs (now[1].editedCentre() - 60) < 1.0e-6 && std::abs (now[2].editedCentre() - 65) < 1.0e-6 && ! now[0].timeEdited(), "Follow a MIDI clip: to its pitches, in the octave it was sung in, when it was sung");
            um.undo(); loop->runDispatchLoopUntil (20); e.showAgain();
            check (e.all().size() == 3 && std::abs (e.all()[2].editedCentre() - was[2].centre) < 1.0e-6, "Follow a MIDI clip: one Undo and they are as they were");
            e.select ({ e.all()[1].id });
            e.followMidi (*guide, true);
            const auto timed = e.all();
            check (timed.size() == 3 && std::abs (timed[1].editedStart() - 1.25) < 1.0e-3 && std::abs (timed[1].editedEnd() - 2.3) < 1.0e-3 && ! timed[0].timeEdited() && timed[0].pitchOffset == 0, "Follow a MIDI clip, pitch and time: the chosen note alone goes to when its note sounds");
            um.undo(); loop->runDispatchLoopUntil (20); e.showAgain();
            {
                double octaves = 0;
                const std::vector<tn::GuideNote> ask { { 0, 1, 60 }, { 0, 1, 64 }, { 0, 1, 67 }, { 2, 3, 62 } }, sung { { 0.02, 1, 63.8 }, { 0.01, 1, 67.2 }, { 0.0, 1, 60.4 }, { 2.1, 2.5, 61.7 }, { 2.5, 2.9, 62.2 }, { 5, 6, 60 } };
                const auto of = tn::guidedBy (sung, ask, octaves);
                const auto when = tn::timedBy (sung, ask, of);
                check (of == std::vector<int> { 1, 2, 0, 3, 3, -1 } && octaves == 0 && std::abs (when[3].second - when[4].first) < 1.0e-9 && std::abs (when[3].first - 2.0) < 1.0e-9 && std::abs (when[4].second - 3.0) < 1.0e-9 && when[5].first == 5.0,
                       "Follow a MIDI clip: each voice of a chord finds its own note, two that are one note share its time, and one that has none stays");
            }

            // a note as a region of the Spectral Editor
            e.select ({ e.all()[0].id });
            check (e.toRegions() == 1 && opened.size() == 1, "A note as a region: made, and the Spectral Editor asked for");
            const auto r = sp::regions (*c);
            check (r.size() == 1 && r[0].isStroke() && r[0].harmonics == 24 && r[0].gainDb == 0.0 && r[0].at (0.6, 220.0) > 0.9 && r[0].at (0.6, 5 * 220.0) > 0.9 && r[0].at (0.6, 330.0) == 0.0 && r[0].at (1.6, 220.0) == 0.0,
                   "A note as a region: along the note and its harmonics, nowhere else");
            um.undo();
        }

        // the notes over the sound, in the Spectral Editor
        {
            loop->runDispatchLoopUntil (60);
            tonkori::ui::SpectralEditorPanel::Hooks g;
            g.edit = [&] { return edit.get(); }; g.selectedClip = [&] { return (te::AudioClipBase*) c.get(); }; g.keeper = [&] { return &keeper; };
            tonkori::ui::SpectralEditorPanel p (g);
            p.addToDesktop (0); p.setVisible (true);
            loop->runDispatchLoopUntil (100);
            p.showNotes (true);
            for (int i = 0; i < 300 && p.notesShown().empty(); ++i) loop->runDispatchLoopUntil (20);
            const auto& shown = p.notesShown();
            check (shown.size() == 3 && shown[0].name == "A3" && std::abs (12.0 * std::log2 (shown[2].line[shown[2].line.size() / 2].second / tn::midiToHz (64))) < 0.1, "The Spectral Editor shows the notes over their sound (" + juce::String ((int) shown.size()) + ")");
            loop->runDispatchLoopUntil (900);
            // along the last note's third harmonic there is nothing of the notes; with the mouse on the note there is
            {
                const auto t = std::pair<double, double> { shown.size() == 3 ? 0.5 * (shown[2].line.front().first + shown[2].line.back().first) : 0.0, tn::midiToHz (64) };
                const auto pixels = [&] (int harmonic) { const auto im = p.createComponentSnapshot (p.getLocalBounds(), false, 1.0f); const auto q = p.placeOf (t.first, t.second * harmonic); float most = 0; for (int dy = -1; dy <= 1; ++dy) most = juce::jmax (most, 1.0f - im.getPixelAt ((int) q.x, (int) q.y + dy).getSaturation()); return most; };
                const float line = pixels (1), without = pixels (3);
                const auto q = p.placeOf (t.first, t.second);
                p.mouseMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), q, {}, 0, 0, 0, 0, 0, &p, &p, juce::Time(), q, juce::Time(), 1, false));
                const float with = pixels (3);
                check (line > 0.7f && without < 0.6f && with > without + 0.1f, "The Spectral Editor: a note is a thin line on its sound, and its harmonics' lines come with the mouse (" + fixed (line, 2) + "; " + fixed (without, 2) + " to " + fixed (with, 2) + ")");
            }
            if (const auto to = juce::SystemStats::getEnvironmentVariable ("TONKORI_PICTURES", {}); to.isNotEmpty())
            {
                const auto im = p.createComponentSnapshot (p.getLocalBounds());
                juce::FileOutputStream o (juce::File (to).getChildFile ("spectral-notes.png")); o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (im, o);
            }
            if (shown.size() == 3)
            {
                p.takeNote (1);
                const auto r = sp::regions (*c);
                check (r.size() == 1 && std::abs (r[0].gainDb + 24.0) < 0.01 && r[0].at (1.7, tn::midiToHz (60.3)) > 0.9, "The Spectral Editor: a double-click on a note is a region along it, as loud as the slider says");
                // and it takes the note away there: 24 dB
                p.levelSlider().setValue (-24.0);
                const bool made = keeper.finish (60000);
                double rate = 0; const auto out = readAll (sp::beforeWarp (*c), rate);
                const auto level = [&] (const juce::AudioBuffer<float>& x, double from, double to_) { return 20.0 * std::log10 (juce::jmax (1.0e-9, (double) x.getRMSLevel (0, (int) (from * fs), (int) ((to_ - from) * fs)))); };
                check (made && std::abs (level (out, 1.4, 2.0) - level (b, 1.4, 2.0) + 24.0) < 3.0 && std::abs (level (out, 0.4, 0.8) - level (b, 0.4, 0.8)) < 0.2, "The Spectral Editor: that note alone is 24 dB softer, all its harmonics with it (" + fixed (level (out, 1.4, 2.0) - level (b, 1.4, 2.0), 1) + " dB)");
                um.undo();
                keeper.finish (60000);
            }
            // a note that is moved: a region goes where it was sung, so that is what is shown
            {
                um.beginNewTransaction ("Move");
                E::Hooks h2; h2.edit = [&] { return edit.get(); }; h2.selectedClip = [&] { return (te::AudioClipBase*) c.get(); }; h2.keeper = [&] { return &keeper; };
                E e (std::move (h2));
                e.setSize (1200, 420); e.setFollowing (false);
                for (int i = 0; i < 400 && (e.isLooking() || e.all().empty()); ++i) loop->runDispatchLoopUntil (20);
                e.select ({ e.all()[2].id });
                e.transpose (5, false);
                keeper.finish (60000);
                loop->runDispatchLoopUntil (900);
                check (sp::beforeWarp (*c) != sp::originalOf (*c) && p.fileShown() == sp::originalOf (*c), "The Spectral Editor of a clip whose notes are moved shows the sound its regions are taken from");
                um.undo(); keeper.finish (60000);
            }
        }

        // a stroke finds its tone
        {
            juce::AudioBuffer<float> x (1, (int) (3.0 * fs));
            juce::Random rnd (5);
            double phase = 0;
            const auto hz = [] (double t) { return 1200.0 * std::pow (2.0, (0.4 * t + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1.2 * t)) / 12.0); };
            for (int i = 0; i < x.getNumSamples(); ++i) { const double t = i / fs; phase += 2.0 * juce::MathConstants<double>::pi * hz (t) / fs; x.setSample (0, i, (float) (0.1 * std::sin (phase)) + 0.004f * (rnd.nextFloat() * 2.0f - 1.0f)); }
            const auto f = d.getChildFile ("whistle.wav"), nf = d.getChildFile ("noise.wav");
            writeWav (f, x, fs, 24);
            for (int i = 0; i < x.getNumSamples(); ++i) x.setSample (0, i, 0.1f * (rnd.nextFloat() * 2.0f - 1.0f));
            writeWav (nf, x, fs, 24);
            auto& fm = engine.getAudioFileFormatManager().readFormatManager;
            std::vector<std::pair<double, double>> hand;
            for (int i = 0; i <= 40; ++i) { const double t = 0.3 + 2.4 * i / 40; hand.push_back ({ t, hz (t) * std::pow (2.0, (0.9 + 0.5 * std::sin (3.0 * t)) / 12.0) }); }
            const std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (f)), noise (fm.createReaderFor (nf));
            const auto line = sp::attract (hand, 0.2, *in, 1);
            double off = 0, from = 0;
            sp::Region r; r.stroke = line; r.octaves = 1.0; r.width = 0.02; r.measure();
            const auto along = [] (const std::vector<std::pair<double, double>>& l, double t) { for (size_t k = 0; k + 1 < l.size(); ++k) if (t <= l[k + 1].first) return l[k].second * std::pow (l[k + 1].second / l[k].second, (t - l[k].first) / juce::jmax (1.0e-9, l[k + 1].first - l[k].first)); return l.back().second; };
            for (double t = 0.4; t < 2.6; t += 0.01) { off = juce::jmax (off, std::abs (1200.0 * std::log2 (along (line, t) / hz (t)))); from = juce::jmax (from, std::abs (1200.0 * std::log2 (along (hand, t) / hz (t)))); }
            check (off < 20.0 && from > 100.0 && std::abs (line.front().first - 0.3) < 1.0e-9 && std::abs (line.back().first - 2.7) < 1.0e-9, "A stroke takes the line of the tone it was painted along: " + fixed (off, 0) + " cents off at most, from " + fixed (from, 0) + " by hand");
            check (sp::attract (hand, 0.2, *noise, 1) == hand, "A stroke over noise stays as it was drawn");
            std::vector<std::pair<double, double>> back = hand; std::swap (back[10], back[20]);
            std::vector<std::pair<double, double>> down { { 1.0, 400.0 }, { 1.02, 4000.0 }, { 1.04, 9000.0 } };
            check (sp::attract (back, 0.2, *in, 1) == back && sp::attract (down, 0.2, *in, 1) == down && sp::attract ({ { 1.0, 1200.0 } }, 0.2, *in, 1).size() == 1, "A stroke that goes back and forth, one across the pitches, and a dot stay as they were drawn");
            auto turned = hand; std::reverse (turned.begin(), turned.end());
            const auto other = sp::attract (turned, 0.2, *in, 1);
            check (std::abs (1200.0 * std::log2 (along (other, 1.5) / hz (1.5))) < 20.0, "A stroke painted from right to left finds it too");
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }
}

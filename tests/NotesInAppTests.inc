// Included by EngineSelfTest.cpp, after the detector's and the spectral tests. Group 263: the notes of a recording in the clip itself:
// every edit an Undo step of the session's, saved and copied with the clip; the file it plays follows, each edit at the cost of its note;
// after the spectral regions, before the warp; what is not edited is the recording, bit for bit.

#include "notes/NoteRender.h"

namespace notesinapp
{
    namespace tn = tonkori::notes;
    namespace sp = tonkori::spectral;
    using notesdetect::sing;
    using notesdetect::Sung;
    constexpr double rate = 48000.0;

    /** The middle pitch between two moments of a sound (0: none). */
    inline double pitchAt (const juce::AudioBuffer<float>& b, double t0, double t1)
    {
        tn::Detected d;
        tn::detect (tn::MonoSource::of (b.getReadPointer (0), b.getNumSamples()), rate, d);
        std::vector<float> v;
        for (size_t i = 0; i < d.analysis.frames.size(); ++i) if (const double t = d.analysis.frameTime ((int) i); t >= t0 && t <= t1 && d.analysis.frames[i].midi > 0) v.push_back (d.analysis.frames[i].midi);
        if (v.empty()) return 0;
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) v.size() / 2, v.end());
        return v[v.size() / 2];
    }

    inline double off (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double t0, double t1)
    {
        if (a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels()) return 100.0;
        double w = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = (int) (t0 * rate); i < juce::jmin (a.getNumSamples(), (int) (t1 * rate)); ++i) w = juce::jmax (w, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return w;
    }

    inline void files (const juce::File& d)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        // forty notes: an edit makes its own stretch, and what comes of many edits one after the other is what comes of them all at once
        std::vector<Sung> tune;
        for (int i = 0; i < 40; ++i) tune.push_back ({ 0.1 + i * 0.5, 0.1 + i * 0.5 + (i % 3 == 2 ? 0.5 : 0.4), 55.0 + (i * 5) % 12, i % 4 == 0 ? 40.0 : 0.0 });
        const auto t = sing (rate, tune, 20.5);
        juce::AudioBuffer<float> two (2, t.audio.getNumSamples());
        for (int i = 0; i < two.getNumSamples(); ++i) { two.setSample (0, i, t.audio.getSample (0, i)); two.setSample (1, i, 0.5f * t.audio.getSample (0, i)); }
        const auto file = d.getChildFile ("forty notes.wav");
        writeWav (file, two, rate, 24);
        const auto recording = spectraltest::readAll (file);
        const auto found = tn::findIn (file, fm, tn::AnalysisStore (d.getChildFile ("kept")));
        if (found == nullptr || found->notes.size() != 40) { check (false, "Forty notes are found (" + juce::String (found != nullptr ? (int) found->notes.size() : -1) + ")"); return; }

        std::vector<std::pair<const char*, std::function<void (std::vector<tn::Note>&)>>> edits {
            { "up two", [] (auto& n) { n[20].pitchOffset = 2; } }, { "a neighbour louder", [] (auto& n) { n[21].gainDb = 4; } }, { "later", [] (auto& n) { n[30].newStart = n[30].start + 0.05; n[30].newEnd = n[30].end + 0.05; } },
            { "straight", [] (auto& n) { n[4].driftAmount = 0; n[4].modulationAmount = 0; } }, { "the first back", [] (auto& n) { n[20].pitchOffset = 0; } }, { "quieter", [] (auto& n) { n[10].gainDb = -9; } },
            { "longer", [] (auto& n) { n[39].newEnd = n[39].end + 0.2; } }, { "formant", [] (auto& n) { n[4].formantShift = 3; } }, { "the one before it later", [] (auto& n) { n[29].newEnd = n[29].end + 0.03; } },
            { "all reset but one", [] (auto& n) { for (size_t i = 0; i < n.size(); ++i) if (i != 10) n[i].resetEdits(); } } };
        auto notes = found->notes;
        tn::MadeFile last;
        bool same = true, exact = true;
        int round = 0;
        juce::String wrong, said;
        for (auto& [what, edit] : edits)
        {
            edit (notes);
            tn::MadeFile made, whole;
            wrong << tn::makeFile (file, found->all.analysis, notes, last.file.existsAsFile() ? &last : nullptr, d.getChildFile ("step " + juce::String (++round) + ".wav"), fm, {}, made);
            wrong << tn::makeFile (file, found->all.analysis, notes, nullptr, d.getChildFile ("whole.wav"), fm, {}, whole);
            const auto a = spectraltest::readAll (made.file), b = spectraltest::readAll (whole.file);
            if (off (a, b, 0, 30) != 0) { same = false; said << " " << what; }
            // outside of what the edits touch: the recording
            double from = 0;
            for (auto& x : made.touched) { exact = exact && off (a, recording, from, x.start - 0.001) == 0; from = x.end + 0.001; }
            exact = exact && off (a, recording, from, 30) == 0;
            last = made;
        }
        check (wrong.isEmpty() && same, "Ten edits, each made from the file of the one before: every one is what it is when it is all made at once, to the bit (" + (wrong + said).trim() + ")");
        check (exact, "And outside of what they touch it is the recording, to the bit");
        // what one costs, in a recording with every note edited
        for (auto& n : notes) n.pitchOffset = 1.0;
        tn::MadeFile all, one;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        tn::makeFile (file, found->all.analysis, notes, nullptr, d.getChildFile ("all.wav"), fm, {}, all);
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        notes[7].pitchOffset = 2.0;
        tn::makeFile (file, found->all.analysis, notes, &all, d.getChildFile ("one.wav"), fm, {}, one);
        const auto t2 = juce::Time::getMillisecondCounterHiRes();
        int differ = 0;
        for (auto& x : one.touched) differ += std::find (all.touched.begin(), all.touched.end(), x) == all.touched.end();
        check (differ == 1 && t2 - t1 < 0.35 * (t1 - t0), "With all forty edited, one more edit makes one stretch of " + juce::String ((int) one.touched.size()) + ": " + juce::String (t2 - t1, 0) + " ms, where all of them took " + juce::String (t1 - t0, 0));
        // files that are not of 32-bit floats, and those that are
        check (tonkori::DiskAudio::onFile (file, false) == nullptr && tonkori::DiskAudio::onFile (all.file, false) != nullptr && tonkori::DiskAudio::onFile (d.getChildFile ("none.wav"), false) == nullptr, "Only a WAV of 32-bit floats is changed in place");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("notes in the app");
        d.deleteRecursively(); d.createDirectory();
        const auto kept = d.getChildFile ("kept");
        setenv ("TONKORI_NOTES_KEPT", kept.getFullPathName().toRawUTF8(), 1);
        files (d);

        const auto t = sing (rate, { { 0.2, 1.0, 57 }, { 1.2, 2.0, 60, 40 }, { 2.2, 3.0, 64 }, { 3.0, 3.8, 62 } }, 4.0);
        const auto file = d.getChildFile ("four notes.wav");
        writeWav (file, t.audio, rate, 24);
        const auto recording = spectraltest::readAll (file);
        const auto fresh = [&] (const juce::String& name) { auto e = aaftest::freshEdit (engine, d.getChildFile (name + ".tracktionedit")); e->ensureNumberOfAudioTracks (2); return e; };
        const auto insert = [&] (te::Edit& e, double at, double length, double offset) { return te::getAudioTracks (e)[0]->insertWaveClip ("four notes", file, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at + length) }, te::TimeDuration::fromSeconds (offset) }, false); };
        const auto played = [] (te::AudioClipBase& c) { return spectraltest::readAll (sp::beforeWarp (c)); };

        // edits, Undo, Redo, a saved session, copies
        {
            auto edit = fresh ("edits");
            auto& um = edit->getUndoManager();
            auto c = insert (*edit, 0, 4, 0);
            auto keeper = std::make_unique<sp::Keeper> (*edit);
            const auto found = keeper->finder().find (file);
            if (found == nullptr || found->notes.size() != 4) { check (false, "The four notes are found"); unsetenv ("TONKORI_NOTES_KEPT"); return; }
            const auto print = [&] { auto s = c->state.createCopy(); return s.toXmlString(); };
            const auto empty = print();
            std::vector<juce::String> prints { empty };
            std::vector<juce::AudioBuffer<float>> sounds { recording };
            const std::vector<std::function<void (std::vector<tn::Note>&)>> steps { [] (auto& n) { n[1].pitchOffset = 2; }, [] (auto& n) { n[0].gainDb = -6; }, [] (auto& n) { n[1].modulationAmount = 0; },
                                                                                    [&] (auto& n) { tn::splitNote (n, found->all.analysis, 2, 2.6); }, [] (auto& n) { n[3].pitchOffset = -1; }, [] (auto& n) { n.back().newStart = n.back().start + 0.1; } };
            bool made = true;
            for (auto& s : steps)
            {
                um.beginNewTransaction ("Note");
                auto now = tn::listOf (*c).isValid() ? tn::notesIn (tn::listOf (*c)) : found->notes;
                s (now);
                tn::setNotes (*c, now, &um);
                made = keeper->finish (30000) && made;
                prints.push_back (print());
                sounds.push_back (played (*c));
            }
            const double up = pitchAt (sounds[1], 1.4, 1.8), low = pitchAt (sounds[5], 2.7, 2.95);
            check (made && sp::beforeWarp (*c) != file && std::abs (up - 62.0) < 0.05 && off (sounds[1], recording, 0.0, 1.1) == 0 && off (sounds[1], recording, 2.1, 4.0) == 0 && std::abs (low - 63.0) < 0.05,
                   "A note moved up a tone: the clip plays it there (" + juce::String (up, 2) + "), and the rest is the recording to the bit; one split, its second half a semitone down (" + juce::String (low, 2) + ")");
            check (recording.getNumSamples() == spectraltest::readAll (file).getNumSamples() && off (spectraltest::readAll (file), recording, 0, 4) == 0, "The recording's file is as it was");
            bool back = true, there = true;
            for (int i = (int) steps.size(); --i >= 0;) { um.undo(); keeper->finish (30000); back = back && off (played (*c), sounds[(size_t) i], 0, 4) == 0; if (i > 0) back = back && tn::notesIn (tn::listOf (*c)).size() == (i >= 4 ? 5u : 4u); }
            back = back && ! tn::listOf (*c).isValid() && sp::beforeWarp (*c) == file;
            for (size_t i = 1; i <= steps.size(); ++i) { um.redo(); keeper->finish (30000); there = there && off (played (*c), sounds[i], 0, 4) == 0; }
            check (back, "Six edits and six Undos: each sounds as it did, and at the last the clip plays its recording and has no list");
            check (there, "And six Redos bring them back, one by one");

            // saved and opened again: nothing is looked for or made
            const auto session = d.getChildFile ("saved.tracktionedit");
            edit->state.createCopy().createXml()->writeTo (session);
            const auto plays = sp::beforeWarp (*c);
            {
                auto again = te::loadEditFromFile (engine, session, te::Edit::forEditing);
                auto* c2 = dynamic_cast<te::AudioClipBase*> (te::getAudioTracks (*again)[0]->getClips()[0]);
                sp::Keeper k2 (*again);
                const bool quick = k2.finish (3000);
                check (quick && k2.finder().get (file) == nullptr && sp::beforeWarp (*c2) == plays && tn::notesIn (tn::listOf (*c2)).size() == 5, "Saved and opened again it plays the same file, and nothing is looked for or made (" + sp::beforeWarp (*c2).getFileName() + ", " + plays.getFileName() + (quick ? "" : ", not at once") + ")");
                // its files thrown away: made again, the same
                plays.deleteFile();
                again->state.setProperty ("tkNudge", 1, nullptr);
                sp::Keeper k3 (*again);
                const bool anew = k3.finish (30000);
                check (anew && sp::beforeWarp (*c2).existsAsFile() && off (played (*c2), sounds.back(), 0, 4) == 0, "With its file thrown away it is made again, the same to the bit");
            }
            // a copy, and the two parts of a cut, each with the notes
            um.beginNewTransaction ("Copy");
            auto copied = te::duplicateClip (*c);
            auto* second = dynamic_cast<te::AudioClipBase*> (copied.get());
            if (second != nullptr)
            {
                auto now = tn::notesIn (tn::listOf (*second));
                now[0].pitchOffset = 5;
                um.beginNewTransaction ("Note");
                tn::setNotes (*second, now, &um);
                keeper->finish (30000);
                check (std::abs (pitchAt (played (*second), 0.4, 0.8) - 62.0) < 0.05 && off (played (*c), sounds.back(), 0, 4) == 0, "A copy of the clip has its own notes: one changed there is not changed here (" + juce::String (pitchAt (played (*second), 0.4, 0.8), 2) + ", " + juce::String (off (played (*c), sounds.back(), 0, 4)) + ")");
            }
            else check (false, "The clip is copied");
        }

        // with a region of the Spectral Editor: the region first, then the notes, in whatever order they were made
        {
            auto edit = fresh ("both");
            auto& um = edit->getUndoManager();
            auto c = insert (*edit, 0, 4, 0);
            sp::Keeper keeper (*edit);
            auto notes = keeper.finder().find (file)->notes;
            um.beginNewTransaction ("Note");
            notes[1].pitchOffset = 2;
            tn::setNotes (*c, notes, &um);
            keeper.finish (30000);
            const auto sungOnly = played (*c);
            sp::Region r;
            r.t0 = 2.3; r.t1 = 2.9; r.f0 = 200; r.f1 = 20000; r.gainDb = -60;
            um.beginNewTransaction ("Region");
            sp::add (*c, r, &um);
            keeper.finish (30000);
            const auto both = played (*c);
            check (sp::originalOf (*c) == file && std::abs (pitchAt (both, 1.4, 1.8) - 62.0) < 0.05 && both.getRMSLevel (0, (int) (2.45 * rate), (int) (0.3 * rate)) < 0.01f * recording.getRMSLevel (0, (int) (2.45 * rate), (int) (0.3 * rate)),
                   "A region drawn on a clip with a note moved: both are heard, and both lists lead back to the recording");
            um.undo(); keeper.finish (30000);
            const bool one = off (played (*c), sungOnly, 0, 4) == 0;
            um.undo(); keeper.finish (30000);
            check (one && sp::beforeWarp (*c) == file, "Undo takes the region away and leaves the note, then the note");
        }

        // warped, reversed, and at another speed: the note is changed where it plays
        {
            namespace tp = tonkori::tempo;
            auto edit = fresh ("warped");
            auto& um = edit->getUndoManager();
            auto c = insert (*edit, 0, 4, 0);
            tp::setMarkers (*c, { { 0.0, 0.0 }, { 2.1, 1.6 }, { 4.0, 4.0 } }, &um);
            tp::applyWarp (*c, d.getChildFile ("Warped Audio"));
            sp::Keeper keeper (*edit);
            auto notes = keeper.finder().find (file)->notes;
            um.beginNewTransaction ("Note");
            notes[1].pitchOffset = 3;                                                             // 1.2 to 2.0 s: played at 0.91 to 1.52
            tn::setNotes (*c, notes, &um);
            keeper.finish (30000);
            const auto now = spectraltest::readAll (c->getOriginalFile());
            const double a = pitchAt (now, 1.05, 1.4), b = pitchAt (now, 2.0, 2.5);
            check (sp::isWarped (*c) && sp::beforeWarp (*c) != file && c->getOriginalFile() != sp::beforeWarp (*c) && std::abs (a - 63.0) < 0.3 && std::abs (b - 64.0) < 0.1, "A warped clip: the note is moved, and warped (" + juce::String (a, 2) + " where it plays, the next " + juce::String (b, 2) + ")");
        }
        {
            auto edit = fresh ("reversed");
            auto& um = edit->getUndoManager();
            auto c = insert (*edit, 0, 4, 0);
            c->setIsReversed (true);
            sp::Keeper keeper (*edit);
            auto notes = keeper.finder().find (file)->notes;
            um.beginNewTransaction ("Note");
            notes[0].pitchOffset = 4;                                                             // 0.2 to 1.0 s: heard at 3.0 to 3.8, backwards
            tn::setNotes (*c, notes, &um);
            keeper.finish (30000);
            for (int i = 0; i < 200 && ! c->getPlaybackFile().getFile().existsAsFile(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            const auto heard = renderEdit (engine, *edit, d.getChildFile ("reversed out.wav"), rate, 4.0);
            const double a = pitchAt (heard, 3.2, 3.6), b = pitchAt (heard, 2.2, 2.6);
            check (std::abs (a - 61.0) < 0.1 && std::abs (b - 60.0) < 0.1, "A reversed clip: the note is changed where it is heard, backwards (" + juce::String (a, 2) + ", its neighbour " + juce::String (b, 2) + ")");
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }
}

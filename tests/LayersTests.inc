// Included by EngineSelfTest.cpp, after the stem and the note tests. Group 266: the layers of a clip: found in the background and kept
// beside the session, each with its level, pan, mute, solo and silent stretches inside the one clip. With nothing changed the clip plays its
// recording; a layer taken out is the recording less that layer; regions and notes come after them.

#include "stems/LayerTracks.h"
#include "../src/model/BatchRename.h"
#include "ui/LayerLanes.h"

namespace layerstest
{
    namespace ly = tonkori::layers;
    namespace sp = tonkori::spectral;
    namespace tn = tonkori::notes;
    using tonkori::numbers::fixed;
    constexpr double rate = 48000.0;

    /** Counts how often a network is made: once a separation. */
    inline tonkori::stems::ModelMaker counted (std::shared_ptr<std::atomic<int>> n, int pause = 0)
    {
        return [n, make = stemslongtest::standIns (pause > 0 ? 20 : 1, pause)] (const tonkori::stems::ModelFile& f, juce::String& e) { ++*n; return make (f, e); };
    }

    inline double most (const juce::AudioBuffer<float>& a, const std::function<double (int ch, int i)>& want, double t0 = 0, double t1 = 1.0e9)
    {
        double w = 0;
        for (int c = 0; c < a.getNumChannels(); ++c) for (int i = juce::jmax (0, (int) (t0 * rate)); i < juce::jmin ((double) a.getNumSamples(), t1 * rate); ++i) w = juce::jmax (w, std::abs (a.getSample (c, i) - want (c, i)));
        return juce::Decibels::gainToDecibels (w, -300.0);
    }

    inline void model()
    {
        ly::Layer l;
        ly::cut (l, 1.0, 3.0, -120);
        ly::cut (l, 2.0, 4.0, -6);
        ly::cut (l, 4.0, 5.0, -6);
        const bool split = l.cuts == std::vector<ly::Cut> { { 1.0, 2.0, -120 }, { 2.0, 5.0, -6 } };
        ly::cut (l, 1.5, 2.5, 0);
        check (split && l.cuts == std::vector<ly::Cut> { { 1.0, 1.5, -120 }, { 2.5, 5.0, -6 } }, "Layers: a stretch at another level goes over what was there, and at 0 dB takes it away (" + ly::written (l.cuts) + ")");
        ly::Layers all;
        for (auto* n : { "Drums", "Bass", "Rest" }) { ly::Layer x; x.name = n; all.all.push_back (x); }
        const bool still = ! all.changed();
        all.all[0].solo = true;
        const bool one = all.changed() && all.heard (all.all[0]) && ! all.heard (all.all[1]);
        for (auto& x : all.all) x.solo = true;
        check (still && one && ! all.changed(), "Layers: solo of one is the others out; solo of all of them is nothing changed");
    }

    /** Tracks and clips are put in order a moment after a change: that is part of the change's step of Undo, not one more, nameless (engine patch 0048). */
    inline void oneStep (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::Edit::createSingleTrackEdit (engine);
        auto& um = edit->getUndoManager();
        auto* loop = juce::MessageManager::getInstance();
        const auto order = [&] { juce::String s; for (auto t : te::getAudioTracks (*edit)) { s << t->getName() << ":"; for (auto* c : t->getClips()) s << c->getName() << ","; s << " "; } return s; };
        edit->state.appendChild (juce::ValueTree ("SOMELIST"), nullptr);
        const auto f = dir.getChildFile ("one step.wav");
        juce::AudioBuffer<float> tone (1, 48000);
        for (int i = 0; i < tone.getNumSamples(); ++i) tone.setSample (0, i, 0.1f * (float) std::sin (0.05 * i));
        ::writeWav (f, tone, 48000.0, 24);
        auto* t = te::getAudioTracks (*edit)[0];
        for (int i = 0; i < 2; ++i) t->insertWaveClip (juce::String ("clip ") + juce::String (i), f, { { te::TimePosition::fromSeconds (2.0 * i), te::TimePosition::fromSeconds (2.0 * i + 1.0) }, {} }, false);
        loop->runDispatchLoopUntil (50);
        um.clearUndoHistory();
        const auto before = order();
        const auto step = [&] (const char* name, const std::function<void()>& what)
        {
            um.beginNewTransaction (name);
            what();
            um.beginNewTransaction();
            loop->runDispatchLoopUntil (50);
            const auto steps = um.getUndoDescriptions();
            const auto after = order();
            um.undo();
            const auto back = order();
            um.redo();
            const bool again = order() == after;
            um.undo();
            loop->runDispatchLoopUntil (20);
            check (steps == juce::StringArray { name } && after != before && back == before && again && order() == before, juce::String (name) + " is one step of Undo, and of Redo (" + steps.joinIntoString (" / ") + "; " + before + "-> " + after + "-> " + back + ")");
            um.clearUndoHistory();
        };
        step ("Add Track", [&] { if (auto n = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, nullptr), nullptr)) n->setName ("new"); });
        step ("Add Clip", [&] { t->insertWaveClip ("new", f, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) }, {} }, false); });
        step ("Move Clip", [&] { t->getClips()[0]->setStart (te::TimePosition::fromSeconds (5.0), false, true); });
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        std::cout << "[266] Layers in a clip: found in the background, kept, each with its own level, pan, mute and solo; the recording itself when nothing is changed" << std::endl;
        oneStep (engine, dir);
        model();
        const auto d = dir.getChildFile ("layers");
        d.deleteRecursively(); d.createDirectory();
        setenv ("TONKORI_NOTES_KEPT", d.getChildFile ("kept").getFullPathName().toRawUTF8(), 1);

        // a voice, a low tone and a hiss, eight seconds of them in stereo
        juce::AudioBuffer<float> b (2, (int) (8.0 * rate));
        const auto voice = notesdetect::sing (rate, { { 0.5, 2.0, 60 }, { 2.3, 4.0, 64 }, { 4.5, 7.0, 62 } }, 8.0).audio;
        juce::Random r (3);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = 0.5f * voice.getSample (0, i), low = 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 55.0 * i / rate), air = 0.01f * (2.0f * r.nextFloat() - 1.0f);
            b.setSample (0, i, v + low + air); b.setSample (1, i, 0.7f * v + low - air);
        }
        const auto file = d.getChildFile ("a song.wav");
        writeWav (file, b, rate, 24);
        const auto recording = spectraltest::readAll (file);
        auto edit = aaftest::freshEdit (engine, d.getChildFile ("layers.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        auto& um = edit->getUndoManager();
        const auto insert = [&] (int track, double at) { return te::getAudioTracks (*edit)[track]->insertWaveClip ("a song", file, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at + 8.0) }, {} }, false); };
        auto c = insert (0, 0);
        sp::Keeper keeper (*edit);
        const auto played = [] (te::AudioClipBase& x) { return spectraltest::readAll (sp::beforeWarp (x)); };
        tonkori::stems::SeparateOptions o;
        o.threads = 1;

        auto runs = std::make_shared<std::atomic<int>> (0);
        int found = 0;
        juce::String trouble;
        {
            ly::Finder finder (*edit);
            finder.model = counted (runs);
            finder.onFound = [&] (te::AudioClipBase&, const ly::Outcome&) { ++found; };
            finder.onTrouble = [&] (const juce::String& s) { trouble = s; };
            finder.look (*c, o);
            check (finder.isWorking() && finder.isLooking (c->itemID) && ! ly::listOf (*c).isValid(), "Layers: while they are looked for the clip is as it was");
            // and the session is worked in meanwhile
            um.beginNewTransaction ("Clip Gain");
            c->setGainDB (-3.0f);
            finder.finish (60000);
        }
        const auto l = ly::of (*c);
        check (found == 1 && trouble.isEmpty() && l.all.size() == 5 && l.all.back().name == "Rest" && *runs >= 1, "Layers: found (" + juce::String ((int) l.all.size()) + ", " + trouble + ")");
        if (l.all.size() != 5) { unsetenv ("TONKORI_NOTES_KEPT"); return; }
        check (std::abs (c->getGainDB() + 3.0f) < 0.01f && ! l.changed() && sp::beforeWarp (*c) == file, "Layers: what was done to the clip meanwhile is kept, and with nothing changed it plays its recording");
        std::vector<juce::AudioBuffer<float>> parts;
        for (auto& x : l.all) parts.push_back (spectraltest::readAll (x.file));
        check (most (recording, [&] (int ch, int i) { double s = 0; for (auto& p : parts) s += p.getSample (ch, i); return s; }) < -120, "Layers: they and the Rest add up to the recording");
        check (l.all[0].file.isAChildOf (ly::folderFor (*edit)) && ly::folderFor (*edit).getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1, "Layers: kept in a folder beside the session, and nothing else is left there");

        // one taken out, one down, one to the side, one silent for a while; each a step of Undo
        const auto put = [&] (int i, const std::function<void (ly::Layer&)>& how) { um.beginNewTransaction ("Layer"); auto x = ly::of (*c).all[(size_t) i]; how (x); ly::set (*c, i, x, &um); keeper.finish (30000); };
        put (1, [] (auto& x) { x.mute = true; });
        const auto without = played (*c);
        check (sp::beforeWarp (*c) != file && most (without, [&] (int ch, int i) { return (double) recording.getSample (ch, i) - parts[1].getSample (ch, i); }) < -130, "Layers: a muted one is the recording less that layer, to -130 dB");
        put (1, [] (auto& x) { x.mute = false; x.gainDb = -6.0; });
        const double half = std::pow (10.0, -0.3);
        check (most (played (*c), [&] (int ch, int i) { return (double) recording.getSample (ch, i) + (half - 1.0) * parts[1].getSample (ch, i); }) < -130, "Layers: 6 dB down is that");
        put (0, [] (auto& x) { x.pan = -0.5; });
        check (most (played (*c), [&] (int ch, int i) { return (double) recording.getSample (ch, i) + (half - 1.0) * parts[1].getSample (ch, i) + (ch == 1 ? -0.5 * parts[0].getSample (ch, i) : 0.0); }) < -130, "Layers: one to the left is half as loud on the right, and as loud on the left");
        put (2, [] (auto& x) { ly::cut (x, 2.0, 3.0, -120); });
        const auto cut = played (*c);
        const auto base = [&] (int ch, int i) { return (double) recording.getSample (ch, i) + (half - 1.0) * parts[1].getSample (ch, i) + (ch == 1 ? -0.5 * parts[0].getSample (ch, i) : 0.0); };
        check (most (cut, [&] (int ch, int i) { return base (ch, i) - parts[2].getSample (ch, i); }, 2.01, 2.99) < -130 && most (cut, base, 0, 1.98) < -130 && most (cut, base, 3.02, 8.0) < -130, "Layers: a stretch of one is silent, before and after it is not");
        for (int i = 0; i < 4; ++i) { um.undo(); keeper.finish (30000); }
        check (sp::beforeWarp (*c) == file && ! ly::of (*c).changed(), "Layers: four Undos, and the clip plays its recording again");
        put (0, [] (auto& x) { x.solo = true; });
        check (most (played (*c), [&] (int ch, int i) { double s = recording.getSample (ch, i); for (size_t k = 1; k < parts.size(); ++k) s -= parts[k].getSample (ch, i); return s; }) < -120, "Layers: solo is that one alone");

        // the same recording again, on another track, and the session opened again: nothing is taken apart twice
        const int before = *runs;
        auto c2 = insert (1, 3.0);
        {
            ly::Finder finder (*edit);
            finder.model = counted (runs);
            bool quick = false;
            finder.onFound = [&] (te::AudioClipBase&, const ly::Outcome& x) { quick = x.wasKept; };
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            finder.look (*c2, o);
            finder.finish (30000);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            check (quick && *runs == before && ly::of (*c2).all.size() == 5 && took < 2000, "Layers: another clip of the recording has them at once, from what is kept (" + fixed (took, 0) + " ms)");
        }
        {
            const auto session = d.getChildFile ("layers saved.tracktionedit");
            edit->state.createCopy().createXml()->writeTo (session);
            auto again = te::loadEditFromFile (engine, session, te::Edit::forEditing);
            auto* c3 = dynamic_cast<te::AudioClipBase*> (te::getAudioTracks (*again)[0]->getClips()[0]);
            sp::Keeper k (*again);
            check (k.finish (3000) && sp::beforeWarp (*c3) == sp::beforeWarp (*c) && ly::of (*c3).all.size() == 5 && ly::of (*c3).all[0].solo && ly::of (*c3).all[0].file == l.all[0].file, "Layers: saved and opened again, all of it is there");
        }
        // a copy of the clip has its own
        um.beginNewTransaction ("Copy");
        if (auto copy = te::duplicateClip (*c))
            if (auto* x = dynamic_cast<te::AudioClipBase*> (copy.get()))
            {
                auto first = ly::of (*x).all[0];
                first.solo = false;
                ly::set (*x, 0, first, &um);
                keeper.finish (30000);
                check (sp::beforeWarp (*x) == file && sp::beforeWarp (*c) != file, "Layers: a copy of the clip has its own");
                x->removeFromParent();
            }

        // regions and notes come after them
        {
            um.beginNewTransaction ("Layer");
            auto x = ly::of (*c).all[0]; x.solo = false; x.gainDb = -12; ly::set (*c, 0, x, &um);
            keeper.finish (30000);
            const auto mixed = played (*c);
            sp::Region g;
            g.t0 = 5.0; g.t1 = 6.0; g.f0 = 3000; g.f1 = 20000; g.gainDb = -60;
            um.beginNewTransaction ("Region");
            sp::add (*c, g, &um);
            keeper.finish (30000);
            const auto both = played (*c);
            check (most (both, [&] (int ch, int i) { return (double) mixed.getSample (ch, i); }, 0, 4.8) < -290 && most (both, [&] (int ch, int i) { return (double) mixed.getSample (ch, i); }, 5.2, 5.8) > -60 && sp::originalOf (*c) == file, "Layers: a region of the Spectral Editor is drawn on the clip as its layers leave it");
            auto notes = keeper.finder().find (sp::underNotes (*c));
            if (notes != nullptr && notes->notes.size() >= 3)
            {
                auto n = notes->notes;
                n[1].pitchOffset = 2;
                um.beginNewTransaction ("Note");
                tn::setNotes (*c, n, &um);
                keeper.finish (30000);
                const auto sung = played (*c);
                check (most (sung, [&] (int ch, int i) { return (double) both.getSample (ch, i); }, n[1].start + 0.3, n[1].end - 0.3) > -60 && most (sung, [&] (int ch, int i) { return (double) both.getSample (ch, i); }, 0, n[0].end - 0.1) < -290, "Layers: and a note is moved in what both leave");
                for (int i = 0; i < 3; ++i) { um.undo(); keeper.finish (30000); }
                check (most (played (*c), [&] (int ch, int i) { double s = recording.getSample (ch, i); for (size_t k = 1; k < parts.size(); ++k) s -= parts[k].getSample (ch, i); return s; }) < -120, "Layers: three Undos take the three away");
            }
            else check (false, "Layers: the notes are found in the clip as its layers leave it");
        }

        // on tracks of their own
        {
            const auto as = ly::listOf (*c).createCopy();
            um.beginNewTransaction ("Layers");
            auto x = ly::of (*c).all[0]; x.solo = false; ly::set (*c, 0, x, &um);
            x = ly::of (*c).all[1]; x.gainDb = -6; ly::set (*c, 1, x, &um);
            x = ly::of (*c).all[2]; ly::cut (x, 2.0, 3.0, -120); ly::set (*c, 2, x, &um);
            keeper.finish (30000);
            const auto want = renderEdit (engine, *edit, d.getChildFile ("layers in the clip.wav"), rate, 8.5);
            const int before_ = te::getAudioTracks (*edit).size();
            um.beginNewTransaction ("Layers to Tracks");
            const auto t = ly::toTracks (*c, &um);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            const auto have = renderEdit (engine, *edit, d.getChildFile ("layers on tracks.wav"), rate, 8.5);
            const double off = have.getNumSamples() == want.getNumSamples() ? most (have, [&] (int ch, int i) { return (double) want.getSample (ch, i); }, 0.05, 2.9) : 0.0;
            check (t.error.isEmpty() && t.all.size() == 5 && t.group != nullptr && c->isMuted() && off < -100, "Layers to Tracks: five tracks in a group, the clip muted, and it sounds as it did (" + fixed (off, 0) + " dB off; " + t.error + ")");
            const auto name = um.getUndoDescription();
            um.undo();
            const bool back = te::getAudioTracks (*edit).size() == before_ && ! c->isMuted();
            const auto next = um.getUndoDescription();
            um.undo();
            keeper.finish (30000);
            check (back && ly::listOf (*c).isEquivalentTo (as), "Layers to Tracks: one Undo brings the clip back, and the next what was done before (" + name + ", then " + next + ")");
        }

        // the session is saved in another folder, copied with all its audio, and its files are renamed: what an edited clip is made of goes along
        {
            namespace se = tonkori::session;
            const auto home = d.getChildFile ("home"), away = d.getChildFile ("away"), alone = d.getChildFile ("alone");
            for (auto& f : { home, away, alone }) { f.deleteRecursively(); f.createDirectory(); }
            const auto song = home.getChildFile ("take.wav");
            file.copyFileTo (song);
            auto one = aaftest::freshEdit (engine, home.getChildFile ("one.tracktionedit"));
            one->ensureNumberOfAudioTracks (1);
            auto& undo = one->getUndoManager();
            auto k = te::getAudioTracks (*one)[0]->insertWaveClip ("take", song, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (8.0) }, {} }, false);
            sp::Keeper keep (*one);
            {
                ly::Finder finder (*one);
                finder.model = counted (runs);
                finder.look (*k, o);
                finder.finish (60000);
            }
            undo.beginNewTransaction ("Layer");
            auto x = ly::of (*k).all[1]; x.mute = true; ly::set (*k, 1, x, &undo);
            keep.finish (30000);
            const auto sounded = played (*k);
            // (as the app does it for Save As, and for Save a Copy with All Audio)
            const auto whole = [] (te::Edit& e, juce::String& why)
            {
                int named = 0;
                se::forEachSource (e.state, [&] (juce::ValueTree& v, const juce::Identifier& id)
                {
                    const auto s = v[id].toString();
                    ++named;
                    if (s.isNotEmpty() && ! te::SourceFileReference::findFileFromString (e, s).existsAsFile()) why << v.getType().toString() << "." << id.toString() << " " << s << "; ";
                });
                return named;
            };
            {
                auto other = te::getAudioTracks (*one)[0]->insertWaveClip ("take", song, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (12.0) }, {} }, false);
                tonkori::rename::Rule rule;
                rule.find = "take"; rule.replace = "gem"; rule.files = true;
                undo.beginNewTransaction ("Batch Rename");
                const auto r_ = tonkori::rename::run (*one, { other.get() }, rule, home);
                keep.finish (30000);
                juce::String gone, back;
                whole (*one, gone);
                const bool renamed = r_.files == 1 && home.getChildFile ("gem.wav").existsAsFile() && ! song.existsAsFile() && sp::originalOf (*k) == home.getChildFile ("gem.wav");
                undo.undo();
                keep.finish (30000);
                whole (*one, back);
                check (renamed && gone.isEmpty() && back.isEmpty() && song.existsAsFile() && sp::originalOf (*k) == song, "A recording renamed with Batch Rename: a clip that was made from it knows it by its new name, and Undo brings the old one back (" + gone + back + ")");
                undo.beginNewTransaction();
                other->removeFromParent();
            }
            const auto there = away.getChildFile ("two.tracktionedit"), copied = alone.getChildFile ("three.tracktionedit");
            int files = 0;
            const bool collected = se::saveCopy (*one, copied, true, &files);
            se::makeSourcesAbsolute (*one);
            if (auto xml = one->state.createXml()) xml->writeTo (there);
            juce::String lost, lostToo;
            int n = 0, n3 = 0;
            bool same = false, edits = false;
            if (auto two = te::loadEditFromFile (engine, there, te::Edit::forEditing)) n = whole (*two, lost);
            // the copy stands by itself: the place it came from is gone
            const auto hidden = d.getChildFile ("home, gone");
            hidden.deleteRecursively();
            one->editFileRetriever = {};
            home.moveFileTo (hidden);
            if (auto three = te::loadEditFromFile (engine, copied, te::Edit::forEditing))
            {
                n3 = whole (*three, lostToo);
                sp::Keeper keep3 (*three);
                keep3.finish (30000);
                if (auto* q = te::getAudioTracks (*three)[0]->getClips().isEmpty() ? nullptr : dynamic_cast<te::AudioClipBase*> (te::getAudioTracks (*three)[0]->getClips()[0]))
                {
                    same = most (played (*q), [&] (int ch, int i) { return (double) sounded.getSample (ch, i); }) < -130;
                    auto y = ly::of (*q).all[1]; y.mute = false; ly::set (*q, 1, y, nullptr);
                    keep3.finish (30000);
                    edits = most (played (*q), [&] (int ch, int i) { return (double) recording.getSample (ch, i); }) < -130 && sp::beforeWarp (*q).isAChildOf (alone);
                }
            }
            check (n == 8 && lost.isEmpty(), "Saved in another folder, an edited clip still finds its recording and its layers (" + juce::String (n) + " files named; " + lost + ")");
            check (collected && n3 == 8 && lostToo.isEmpty() && same && edits, "A copy with all audio stands by itself: it plays the same with the first one gone, and can be edited on, back to the recording (" + juce::String (files) + " files; " + lostToo + (same ? "" : "sounds other; ") + (edits ? "" : "cannot be edited") + ")");
        }

        // stopped: no file is left, and the clip is as it was
        {
            const auto other = d.getChildFile ("another.wav");
            auto x = b; x.applyGain (0.5f);
            writeWav (other, x, rate, 24);
            auto c4 = te::getAudioTracks (*edit)[1]->insertWaveClip ("another", other, { { te::TimePosition::fromSeconds (20), te::TimePosition::fromSeconds (28) }, {} }, false);
            const int kept = ly::folderFor (*edit).getNumberOfChildFiles (juce::File::findFilesAndDirectories);
            ly::Finder finder (*edit);
            finder.model = counted (runs, 40);
            finder.look (*c4, o);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            finder.cancel();
            finder.finish (20000);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            check (! ly::listOf (*c4).isValid() && ly::folderFor (*edit).getNumberOfChildFiles (juce::File::findFilesAndDirectories) == kept && took < 3000, "Layers: stopped, no file is left and the clip is as it was (" + fixed (took, 0) + " ms)");
            // a clip that goes while they are looked for
            finder.look (*c4, o);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            c4->removeFromParent();
            finder.finish (60000);
            check (true, "Layers: a clip that is deleted meanwhile does no harm");
            // what cannot be read says so
            juce::String why;
            finder.onTrouble = [&why] (const juce::String& s) { why = s; };
            finder.model = [] (const tonkori::stems::ModelFile&, juce::String& e) -> std::shared_ptr<tonkori::stems::Model> { e = "no models"; return {}; };
            const auto third = d.getChildFile ("third.wav");
            x.applyGain (0.5f);
            writeWav (third, x, rate, 24);
            auto c5 = te::getAudioTracks (*edit)[1]->insertWaveClip ("third", third, { { te::TimePosition::fromSeconds (30), te::TimePosition::fromSeconds (38) }, {} }, false);
            finder.look (*c5, o);
            finder.finish (30000);
            check (why.contains ("no models") && ! ly::listOf (*c5).isValid(), "Layers: a separation that fails says why, and changes nothing (" + why + ")");
        }
        // the lanes: what lies where, and what the mouse does
        {
            using L = tonkori::ui::LayerLanes;
            te::SelectionManager sm (engine);
            tonkori::ui::ViewState vs (*edit, sm);
            vs.viewStart = 0; vs.pixelsPerSecond = 100;
            juce::Component canvas;
            canvas.setSize (900, 300);
            L lanes (vs, canvas);
            auto* t = te::getAudioTracks (*edit)[0];
            const juce::Rectangle<int> row { 0, 100, 0, 30 };
            const int second = L::first + 1;
            const auto area = lanes.areaOf (*c, row);
            const auto k = L::controlsIn (area, 900);
            const auto event = [&] (juce::Point<float> at, juce::Point<float> from, bool dragged) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &canvas, &canvas, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, dragged); };
            const auto drag = [&] (juce::Point<float> a, juce::Point<float> z) { lanes.mouseDown (event (a, a, false), *t, second, row); if (a != z) for (int i = 1; i <= 8; ++i) lanes.mouseDrag (event (a + (z - a) * (0.125f * (float) i), a, true)); lanes.mouseUp (event (z, a, a != z)); };
            check (L::rowsOf (*t) == 5 && L::rowsOf (*te::getAudioTracks (*edit)[1]) >= 5 && ! k.mute.isEmpty() && ! k.solo.isEmpty() && ! k.level.isEmpty() && ! k.pan.isEmpty(), "Layers: a lane for each, with its M, S, level and pan");
            drag (k.mute.getCentre(), k.mute.getCentre());
            const bool muted = ly::of (*c).all[1].mute;
            drag (k.mute.getCentre(), k.mute.getCentre());
            check (muted && ! ly::of (*c).all[1].mute, "Layers: M mutes, and again not");
            drag (k.level.getCentre(), k.level.getCentre().translated (0, 40));
            const double down = ly::of (*c).all[1].gainDb;
            drag (k.pan.getCentre(), k.pan.getCentre().translated (-30, 0));
            check (std::abs (down + 6.0) < 0.01 && std::abs (ly::of (*c).all[1].pan + 0.3) < 0.01, "Layers: the level is dragged up and down (" + fixed (down, 1) + " dB), the pan sideways");
            um.undo(); um.undo();
            check (ly::of (*c).all[1].gainDb == 0 && ly::of (*c).all[1].pan == 0, "Layers: each drag is one step of Undo");
            check (! lanes.silence() && ! lanes.louder (1), "Layers: with no stretch chosen the keys are not theirs");
            drag ({ 300, 115 }, { 500, 115 });
            check (lanes.chosen && std::abs (lanes.chosen->from - 3.0) < 0.05 && std::abs (lanes.chosen->to - 5.0) < 0.05, "Layers: a drag across a lane chooses a stretch");
            const bool silent = lanes.silence() && ly::of (*c).all[1].cuts.size() == 1 && ly::of (*c).all[1].cuts[0].gainDb == -120;
            um.undo();
            const bool loud = lanes.louder (1) && lanes.louder (1) && ly::of (*c).all[1].cuts.size() == 1 && std::abs (ly::of (*c).all[1].cuts[0].gainDb - 2) < 1.0e-6;
            um.undo(); um.undo();
            check (silent && loud && ly::of (*c).all[1].cuts.empty(), "Layers: Delete makes it silent, the clip gain keys louder by a decibel each");
            juce::Image picture (juce::Image::RGB, 900, 300, true, juce::SoftwareImageType());
            { juce::Graphics g (picture); lanes.paint (g, *t, second, row, juce::Colours::green); }
            check (picture.getPixelAt (450, 115) != juce::Colours::black, "Layers: they are drawn");
        }
        // a long recording: the clip's part of it
        {
            const auto longOne = d.getChildFile ("long.wav");
            juce::AudioBuffer<float> x (1, 8000 * 700);
            x.clear();
            writeWav (longOne, x, 8000.0, 16);
            auto c6 = te::getAudioTracks (*edit)[1]->insertWaveClip ("long", longOne, { { te::TimePosition::fromSeconds (50), te::TimePosition::fromSeconds (80) }, te::TimeDuration::fromSeconds (200) }, false);
            ly::Ask a;
            tonkori::a2m::ClipStream s;
            const bool ok = ly::askFor (*c6, o, a) && ly::streamOf (a, engine.getAudioFileFormatManager().readFormatManager, s);
            check (ok && a.start == 190.0 && a.length == 50.0 && s.length == 8000 * 50, "Layers: of a recording over ten minutes only the clip's part is taken apart, with ten seconds to both sides (from " + fixed (a.start, 0) + " s, " + fixed (a.length, 0) + " s)");
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }
}

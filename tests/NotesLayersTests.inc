// Included by EngineSelfTest.cpp, after the layers' tests. Group 267: the notes of one layer of a clip. They are edited in that layer alone,
// inside the mix: the clip is its recording, and what those notes are to be less what they are. One step of Undo each, saved, muted and
// levelled with the layer, taken along to a track of its own; in the dock, the clip's layers are a row of names.

#include "stems/LayerTracks.h"
#include "ui/NotesDock.h"

namespace noteslayers
{
    namespace ly = tonkori::layers;
    namespace sp = tonkori::spectral;
    namespace tn = tonkori::notes;
    using tonkori::numbers::fixed;
    using layerstest::most;
    constexpr double rate = 48000.0;
    constexpr double begins = 1.0;                      // where the layers' files begin in the recording, as those of a long one do

    /** Every sample as it is: 32-bit floats. */
    inline void write (const juce::File& f, const juce::AudioBuffer<float>& b, double fs)
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
        juce::WavAudioFormat wav;
        if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (b.getNumChannels()).withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)))
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        std::cout << "[267] The notes of one layer: moved inside the mix, and nothing else is" << std::endl;
        const auto d = dir.getChildFile ("notes in layers");
        d.deleteRecursively(); d.createDirectory();
        setenv ("TONKORI_NOTES_KEPT", d.getChildFile ("kept").getFullPathName().toRawUTF8(), 1);
        auto* loop = juce::MessageManager::getInstance();

        // a voice of three notes over a bass of two: the layers are exactly what the recording was made of
        const auto voice = notesdetect::sing (rate, { { 1.5, 2.3, 57 }, { 2.6, 3.4, 60, 30 }, { 3.7, 4.6, 64 } }, 5.0).audio;
        const auto bass = notesdetect::sing (rate, { { 1.4, 2.9, 55 }, { 3.0, 4.7, 59 } }, 5.0).audio;
        const int all_ = voice.getNumSamples(), from = (int) (begins * rate);
        juce::AudioBuffer<float> song (2, all_), sung (2, all_ - from), low (2, all_ - from), rest (2, all_ - from);
        rest.clear();
        for (int i = 0; i < all_; ++i)
        {
            const float v = 0.4f * voice.getSample (0, i), b = 0.4f * bass.getSample (0, i);
            song.setSample (0, i, v + b); song.setSample (1, i, 0.6f * v + b);
            if (i >= from) { sung.setSample (0, i - from, v); sung.setSample (1, i - from, 0.6f * v); low.setSample (0, i - from, b); low.setSample (1, i - from, b); }
        }
        const auto file = d.getChildFile ("a song.wav");
        const auto part = [&] (const char* n) { return d.getChildFile ("Layers").getChildFile (juce::String (n) + ".wav"); };
        d.getChildFile ("Layers").createDirectory();
        write (file, song, rate);
        write (part ("Bass"), low, rate); write (part ("Vocals"), sung, rate); write (part ("Rest"), rest, rate);
        const auto recording = spectraltest::readAll (file), layer = spectraltest::readAll (part ("Vocals"));

        auto edit = aaftest::freshEdit (engine, d.getChildFile ("layers.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto& um = edit->getUndoManager();
        auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("a song", file, { { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (7.0) }, {} }, false);
        sp::Keeper keeper (*edit);
        {
            ly::Layers l;
            l.start = begins; l.mark = "by hand";
            for (auto* n : { "Bass", "Vocals", "Rest" }) { ly::Layer x; x.name = n; x.file = part (n); l.all.push_back (x); }
            um.beginNewTransaction ("Find Layers");
            ly::give (*c, l, &um);
            um.beginNewTransaction();
        }
        keeper.finish (30000);
        const auto played = [&] { keeper.finish (60000); return spectraltest::readAll (sp::beforeWarp (*c)); };
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;
        const auto found = keeper.finder().find (part ("Vocals"));
        if (found == nullptr || found->notes.size() != 3) { check (false, "Layers: the three notes of the voice are found in its layer (" + juce::String (found != nullptr ? (int) found->notes.size() : -1) + ")"); unsetenv ("TONKORI_NOTES_KEPT"); return; }

        // the second note of the voice up by three semitones, in its layer
        auto notes = found->notes;
        notes[1].pitchOffset = 3;
        um.beginNewTransaction ("Note Pitch");
        tn::setNotes (*c, notes, &um, nullptr, 1);
        um.beginNewTransaction();
        const auto moved = played();
        tn::MadeFile what;
        const auto wrong = tn::makeFile (part ("Vocals"), found->all.analysis, tn::notesIn (tn::listOf (*c, 1)), nullptr, d.getChildFile ("the voice alone.wav"), fm, {}, what);
        const auto alone = spectraltest::readAll (what.file);
        const auto want = [&] (int ch, int i) { return (double) recording.getSample (ch, i) + (i >= from ? (double) alone.getSample (ch, i - from) - (double) layer.getSample (ch, i - from) : 0.0); };
        double pitch = 0;
        {
            auto just = moved;
            for (int i = from; i < all_; ++i) for (int ch = 0; ch < 2; ++ch) just.addSample (ch, i, -low.getSample (ch, i - from));
            pitch = notesinapp::pitchAt (just, 2.8, 3.2);
        }
        check (wrong.isEmpty() && sp::beforeWarp (*c) != file && most (moved, want) < -120 && std::abs (pitch - 63.0) < 0.12, "Layers: a note of the voice is moved inside the mix (" + fixed (pitch, 2) + "; " + fixed (most (moved, want), 0) + " dB), and the clip is its recording and that difference");
        const auto same = [&] (int ch, int i) { return (double) recording.getSample (ch, i); };
        check (most (moved, same, 0, 2.5) <= -300 && most (moved, same, 3.6, 5.0) <= -300, "Layers: before that note and after it the clip is the recording, bit for bit");
        check (tn::listOf (*c, 1).isValid() && ! tn::listOf (*c).isValid() && ly::of (*c).changed(), "Layers: the notes are the layer's, not the clip's");

        // with the layer's level, its silent stretches, and out
        const auto put = [&] (int i, const std::function<void (ly::Layer&)>& how) { um.beginNewTransaction ("Layer"); auto x = ly::of (*c).all[(size_t) i]; how (x); ly::set (*c, i, x, &um); um.beginNewTransaction(); };
        put (1, [] (auto& x) { x.gainDb = -6; });
        const double half = std::pow (10.0, -0.3);
        check (most (played(), [&] (int ch, int i) { return (double) recording.getSample (ch, i) + (i >= from ? half * alone.getSample (ch, i - from) - (double) layer.getSample (ch, i - from) : 0.0); }) < -120, "Layers: its level is that of the notes as they are now");
        put (1, [] (auto& x) { x.gainDb = 0; x.mute = true; });
        check (most (played(), [&] (int ch, int i) { return (double) recording.getSample (ch, i) - (i >= from ? (double) layer.getSample (ch, i - from) : 0.0); }) < -120, "Layers: muted, it is out, notes and all");
        um.undo(); um.undo();
        check (most (played(), want) < -120, "Layers: two Undos, and the moved note is there again");

        // saved, and opened again
        {
            const auto session = d.getChildFile ("layers saved.tracktionedit");
            edit->flushState();
            if (auto xml = edit->state.createXml()) xml->writeTo (session);
            auto again = te::loadEditFromFile (engine, session, te::Edit::forEditing);
            bool there = false;
            if (auto* t = again != nullptr ? te::getAudioTracks (*again).getFirst() : nullptr; t != nullptr && ! t->getClips().isEmpty())
                if (auto* x = dynamic_cast<te::AudioClipBase*> (t->getClips()[0]))
                {
                    sp::Keeper k (*again);
                    k.finish (60000);
                    const auto n = tn::notesIn (tn::listOf (*x, 1));
                    there = n.size() == 3 && n[1].pitchOffset == 3 && most (spectraltest::readAll (sp::beforeWarp (*x)), want) < -120;
                }
            check (there, "Layers: saved and opened again, the note is where it was put");
        }

        // and the clip's own notes come after: found in the mix as the layer leaves it
        {
            const auto mix = sp::underNotes (*c);
            check (mix != file && most (spectraltest::readAll (mix), want) < -120, "Layers: the notes of the whole clip are those of the mix as its layers leave it");
        }

        // on tracks: the voice has its notes there, still to be edited (the clip begins before its layers do: theirs begin where they do; and
        // so with the clip stretched, turned round, or warped, when each layer is stretched by itself)
        const auto onTracks = [&] (const char* name, double bound, const std::function<void()>& first)
        {
            um.beginNewTransaction (name);
            first();
            keeper.finish (60000);
            loop->runDispatchLoopUntil (50);
            const auto before = renderEdit (engine, *edit, d.getChildFile ("in the clip.wav"), rate, 7.5);
            um.beginNewTransaction ("Layers to Tracks");
            const auto t = ly::toTracks (*c, &um);
            um.beginNewTransaction();
            keeper.finish (60000);
            loop->runDispatchLoopUntil (50);
            const auto after = renderEdit (engine, *edit, d.getChildFile ("on tracks.wav"), rate, 7.5);
            auto* own = t.all.size() == 3 && ! t.all[1]->getClips().isEmpty() ? dynamic_cast<te::AudioClipBase*> (t.all[1]->getClips()[0]) : nullptr;
            const auto n = own != nullptr ? tn::notesIn (tn::listOf (*own)) : std::vector<tn::Note>();
            double off = 0, all__ = 0;
            for (int ch = 0; ch < 2; ++ch) for (int k = 2400; k < juce::jmin (before.getNumSamples(), after.getNumSamples()) - 4800; ++k) { off += juce::square ((double) after.getSample (ch, k) - before.getSample (ch, k)); all__ += juce::square ((double) before.getSample (ch, k)); }
            double db = 10.0 * std::log10 ((off + 1.0e-20) / (all__ + 1.0e-20));
            if (bound > -60.0)
            {
                // (a stretcher gives a layer other phases than the mix: how loud it is, by 20 ms)
                double apart = 0, whole = 0;
                for (int k = 0; k + 960 <= juce::jmin (before.getNumSamples(), after.getNumSamples()); k += 960) { const double x = before.getRMSLevel (0, k, 960), y = after.getRMSLevel (0, k, 960); apart += (x - y) * (x - y); whole += x * x; }
                db = 10.0 * std::log10 ((apart + 1.0e-20) / (whole + 1.0e-20));
            }
            check (t.error.isEmpty() && n.size() == 3 && n[1].pitchOffset == 3 && all__ > 1 && db < bound, juce::String (name) + ", Layers to Tracks: the voice's own clip has the moved note, still to be edited, and all of it sounds as before (" + fixed (db, 0) + " dB; " + t.error + ")");
            um.undo(); um.undo();
            keeper.finish (60000);
            loop->runDispatchLoopUntil (20);
        };
        onTracks ("As recorded", -80, [&] { c->setGainDB (-1.0f); });
        onTracks ("Stretched", -80, [&] { c->setSpeedRatio (1.25); });
        onTracks ("Turned round", -80, [&] { c->setIsReversed (true); });
        onTracks ("Warped", -18, [&] { tonkori::tempo::setMarkers (*c, { { 0.0, 0.0 }, { 2.5, 2.75 }, { 5.0, 5.0 } }, &um); });
        check (te::getAudioTracks (*edit).size() == 1 && sp::isWarped (*c) == false && ! c->getIsReversed() && most (played(), want) < -120, "Layers to Tracks: undone each time, the clip is as it was");

        // in the dock
        {
            using E = tonkori::ui::NotesEditor;
            E::Hooks h;
            juce::String said;
            h.edit = [&] { return edit.get(); };
            h.selectedClip = [&] { return (te::AudioClipBase*) c.get(); };
            h.keeper = [&] { return &keeper; };
            h.say = [&] (const juce::String& s) { said = s; };
            E e (std::move (h));
            e.setSize (1200, 400);
            e.setFollowing (false);
            const auto chip = [&] (int i) { return dynamic_cast<juce::TextButton*> (e.findChildWithID ("notes.layer." + juce::String (i))); };
            check (chip (-1) != nullptr && chip (2) != nullptr && chip (3) == nullptr && chip (1)->getButtonText().startsWith ("Vocals ") && chip (0)->getButtonText() == "Bass", "Notes: a row of names, the clip and its three layers; the one with a moved note has a mark");
            if (chip (1) != nullptr) chip (1)->setToggleState (true, juce::sendNotificationSync);
            for (int i = 0; i < 300 && e.isLooking(); ++i) loop->runDispatchLoopUntil (20);
            e.fit();
            check (e.layerShown() == 1 && e.all().size() == 3 && e.all()[1].pitchOffset == 3, "Notes: a click on a name shows that layer's notes");
            // the first note is sung at 1.5 s of the recording, which is 3.5 s in the session
            if (e.all().size() == 3) check (std::abs (e.boundsOf (e.all()[0].id).getX() - e.xOfSession (3.5)) < 12.0f, "Notes: a layer's notes lie under the bars they are sung in, wherever its file begins");
            if (e.all().size() == 3)
            {
                e.select ({ e.all()[0].id });
                e.transpose (-2, false);
                const auto now = played();
                auto just = now;
                for (int i = from; i < all_; ++i) for (int ch = 0; ch < 2; ++ch) just.addSample (ch, i, -low.getSample (ch, i - from));
                const double p = notesinapp::pitchAt (just, 1.7, 2.1);
                check (std::abs (p - 55.0) < 0.05 && ! tn::listOf (*c).isValid(), "Notes: moved there, it is moved in that layer (" + fixed (p, 2) + ")");
                um.undo();
                loop->runDispatchLoopUntil (20);
                e.showAgain();
                check (e.all()[0].pitchOffset == 0 && e.all()[1].pitchOffset == 3, "Notes: one Undo takes it back");
                const auto shot = [&] { juce::Image picture (juce::Image::RGB, 1200, 400, true, juce::SoftwareImageType()); juce::Graphics g (picture); e.paintEntireComponent (g, true); return picture; };
                const auto a = shot();
                keeper.finder().find (part ("Bass"));
                e.showAgain();
                const auto b = shot();
                int changed = 0;
                for (int y = 90; y < 400; y += 2) for (int x = 60; x < 1200; x += 2) changed += a.getPixelAt (x, y) != b.getPixelAt (x, y);
                check (changed > 40, "Notes: the notes of the other layers lie behind them (" + juce::String (changed) + " points)");
            }
            e.listenAgain();
            check (! tn::listOf (*c, 1).isValid() && ! ly::of (*c).changed() && most (played(), same) <= -300 && sp::beforeWarp (*c) == file, "Notes: every edit of the layer's notes removed, and the clip plays its recording");
            // its layers go: the dock shows the clip
            um.beginNewTransaction ("Remove Layers");
            c->state.removeChild (ly::listOf (*c), &um);
            loop->runDispatchLoopUntil (20);
            e.showAgain();
            check (e.layerShown() == -1 && chip (-1) == nullptr, "Notes: without layers there is no row of names, and the clip's notes are shown");
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }
}

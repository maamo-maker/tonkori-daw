// Included by Robot.inc inside the File menu script, after RobotShared.inc. The notes of a recording under the arrangement: opened with
// the key that opens the MIDI editor, a note dragged, corrected, split and merged with the mouse and the keys, Undo from the session.
{
    auto dock = [this]() -> tonkori::ui::NotesEditor* { return mc.notesShowing() ? &mc.notesDock->editor : nullptr; };
    auto photograph = [this] (juce::Component& c, const juce::String& name)
    {
        juce::FileOutputStream o (opt.dir.getChildFile (name));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), o); }
    };
    auto mouse = [] (juce::Component& c, juce::Point<float> at, juce::Point<float> from, bool dragged, int clicks = 1, juce::ModifierKeys mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier))
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                                 juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), clicks, dragged);
    };
    auto drag = [mouse] (juce::Component& c, juce::Point<float> a, juce::Point<float> b)
    {
        c.mouseDown (mouse (c, a, a, false));
        for (int i = 1; i <= 8; ++i) c.mouseDrag (mouse (c, a + (b - a) * ((float) i / 8.0f), a, true));
        c.mouseUp (mouse (c, b, a, true));
    };
    auto sungBy = [] (const tonkori::ui::NotesEditor& e) { std::vector<double> v; for (auto& n : e.all()) v.push_back (n.editedCentre()); return v; };

    SP ("Clip > Notes: a sung phrase of six notes on a new track; the MIDI editor's key opens its notes under the arrangement", [this]
        {
            // a voice of our own: ten harmonics, a vibrato on the long ones
            const double rate = 48000.0, pitches[] { 57, 60, 64, 62.3, 60, 57 }, starts[] { 0.2, 0.7, 1.2, 1.9, 2.5, 3.0 }, ends[] { 0.65, 1.15, 1.85, 2.45, 3.0, 4.2 };
            juce::AudioBuffer<float> b (1, (int) (4.6 * rate));
            b.clear();
            for (int k = 0; k < 6; ++k)
            {
                double phase = 0;
                for (int i = (int) (starts[k] * rate); i < (int) (ends[k] * rate); ++i)
                {
                    const double t = i / rate - starts[k], left = ends[k] - i / rate, midi = pitches[k] + (ends[k] - starts[k] > 0.6 ? 0.35 * std::sin (6.283185307 * 5.5 * t) : 0.0);
                    phase += 6.283185307 * 440.0 * std::pow (2.0, (midi - 69.0) / 12.0) / rate;
                    double y = 0;
                    for (int h = 1; h <= 10; ++h) y += std::sin (h * phase) / (h * (h == 3 ? 0.7 : 1.2));
                    b.setSample (0, i, (float) (0.22 * y * juce::jmin (1.0, t / 0.02, left / 0.03) * (0.7 + 0.3 * std::sin (3.0 * t))));
                }
            }
            const auto f = opt.dir.getChildFile ("Sung phrase.wav");
            f.deleteFile();
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
                if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            edit()->getUndoManager().beginNewTransaction ("Sung phrase");
            auto track = edit()->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks().getLast()), nullptr);
            if (track == nullptr) return;
            track->setName ("Voice");
            auto c = track->insertWaveClip ("Sung phrase", f, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (5.6) }, {} }, false);
            if (c == nullptr) return;
            mc.selectionManager.selectOnly (c.get());
            invoke (Cmd::openPianoRoll);
        },
        [this, dock, photograph]
        {
            auto* e = dock();
            if (e == nullptr) return juce::String ("the notes are not open");
            if (e->isLooking()) return juce::String ("still listening");
            photograph (mc, "notes-in-the-app.png");
            if (e->all().size() != 6) return "notes found: " + juce::String ((int) e->all().size());
            e->setFollowing (false);
            photograph (*e, "notes-dock.png");
            return ! mc.midiEditorShowing() ? juce::String() : juce::String ("the MIDI editor is open too");
        }, 1500, 20000);
    SP ("Notes: the third note dragged down a tone sounds there; the rest stays the recording; Edit > Undo takes it back", [this, dock, drag]
        {
            auto* e = dock();
            if (e == nullptr || e->all().size() != 6) return;
            const auto id = e->all()[2].id;
            const auto a = e->placeOf (id);
            const float row = e->boundsOf (id).getHeight();
            drag (*e, a, a.translated (0.0f, 2.0f * row));
        },
        [this, dock, photograph, sungBy]
        {
            auto* e = dock();
            auto* c = e != nullptr ? e->clip() : nullptr;
            if (c == nullptr) return juce::String ("the notes are not open");
            if (mc.spectralKeeper->isWorking()) return juce::String ("still being made");
            photograph (*e, "notes-dock-moved.png");
            const double now = e->all()[2].editedCentre();
            const bool other = c->getOriginalFile() != opt.dir.getChildFile ("Sung phrase.wav") && c->getOriginalFile().existsAsFile();
            invoke (Cmd::undo);
            mc.spectralKeeper->finish (15000);
            const bool back = c->getOriginalFile() == opt.dir.getChildFile ("Sung phrase.wav") && ! tonkori::notes::listOf (*c).isValid();
            return std::abs (now - 62.0) < 0.05 && other && back ? juce::String()
                       : "the note is at " + juce::String (now, 2) + (other ? "" : ", the clip plays its recording") + (back ? "" : ", Undo did not bring the recording back");
        }, 1500, 15000);
    SP ("Notes: Correct Pitch on all of them; one split with a double-click and merged with M; each a step of Undo", [this, dock, mouse]
        {
            auto* e = dock();
            if (e == nullptr || e->all().size() != 6) return;
            e->select ({});
            e->correctPitch (1.0, 0.0);
            const auto at = e->placeOf (e->all()[5].id);
            e->mouseDoubleClick (mouse (*e, at, at, false, 2));
        },
        [this, dock, photograph]
        {
            auto* e = dock();
            if (e == nullptr) return juce::String ("the notes are not open");
            if (mc.spectralKeeper->isWorking()) return juce::String ("still being made");
            const auto split = e->all().size();
            const double fourth = e->all()[3].editedCentre();
            photograph (*e, "notes-dock-split.png");
            e->select ({ e->all()[5].id });
            e->keyPressed (juce::KeyPress ('m'));
            const auto merged = e->all().size();
            for (int i = 0; i < 3; ++i) invoke (Cmd::undo);
            mc.spectralKeeper->finish (15000);
            auto* c = e->clip();
            const bool back = c != nullptr && c->getOriginalFile() == opt.dir.getChildFile ("Sung phrase.wav");
            return split == 7 && merged == 6 && std::abs (fourth - 62.0) < 0.02 && back ? juce::String()
                       : juce::String ((int) split) + " notes after the split, " + juce::String ((int) merged) + " after the merge, the fourth at " + juce::String (fourth, 2) + (back ? "" : ", Undo did not bring the recording back");
        }, 1500, 15000);
    SP ("Notes: the same key closes them, and the arrangement has its room again", [this] { invoke (Cmd::openPianoRoll); },
        [this]
        {
            const bool closed = ! mc.notesShowing();
            for (int i = 0; i < 1; ++i) invoke (Cmd::undo);                      // the phrase's track
            return closed ? juce::String() : juce::String ("the notes are still open");
        }, 600, 4000);
}

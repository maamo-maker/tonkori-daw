// Included by EngineSelfTest.cpp. The MIDI editor's functions (group 230), one by one, driven as a hand drives them: presses
// and keys on the editor itself. The numbers are the rows of the audit of 26 Dec they answer.

#include "midi/MidiEditor.h"

namespace midifunctionstest
{
    namespace me = tonkori::midiedit;
    namespace mt = tonkori::midi;
    using KP = juce::KeyPress;
    constexpr int cmd = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier, opt = juce::ModifierKeys::altModifier;

    struct Bench
    {
        Bench (te::Engine& engine, const juce::File& dir)
        {
            edit = te::createEmptyEdit (engine, dir.getChildFile ("midi-functions.tki"));
            edit->ensureNumberOfAudioTracks (1);
            clip = te::getAudioTracks (*edit).getFirst()->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (16.0) }, nullptr);     // 32 beats at 120
            ed = std::make_unique<me::MidiEditor> (*clip, me::View::piano);
            ed->setVisible (true);
            auto& s = ed->getState();
            s.cursorTime = [this] { return te::TimePosition::fromSeconds (cursor); };
            s.placeCursor = [this] (te::TimePosition t) { cursor = t.inSeconds(); };
            s.locate = [this] (te::TimePosition t) { cursor = t.inSeconds(); ++located; };
            me::EditorState::preview = true; me::EditorState::pitchLock = false;
            view();
        }
        void view() { auto& s = ed->getState(); s.pxPerBeat = 60.0; s.viewStart = 0.0; s.rowH = 16.0f; s.topPitch = 76; s.gridIndex = 4; s.snap = true; s.adaptive = false; s.fold = false; s.tool = me::Tool::select; s.changed(); pump(); }
        static void pump (int ms = 1) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
        /** The clip with these notes only: pitch, start, length in beats. */
        void notes (std::vector<std::tuple<int, double, double>> ns)
        {
            clip->getSequence().clear (nullptr);
            for (auto [p, s, l] : ns) clip->getSequence().addNote (p, te::BeatPosition::fromBeats (s), te::BeatDuration::fromBeats (l), 80, 0, nullptr);
            ed->getState().selected.clear(); ed->getState().timeSel.reset(); cursor = 0.0;
            edit->getUndoManager().clearUndoHistory();
            view();
        }
        te::MidiNote* at (int i) { auto n = sorted(); return i < (int) n.size() ? n[(size_t) i] : nullptr; }
        mt::Notes sorted() { auto n = mt::allNotes (*clip); std::sort (n.begin(), n.end(), [] (auto* a, auto* b) { return mt::start (a) != mt::start (b) ? mt::start (a) < mt::start (b) : a->getNoteNumber() < b->getNoteNumber(); }); return n; }
        /** "60 1+0.5" for each note, in time. */
        juce::String text() { juce::StringArray t; for (auto* n : sorted()) t.add (juce::String (n->getNoteNumber()) + " " + num (mt::start (n)) + "+" + num (mt::length (n))); return t.joinIntoString (", "); }
        juce::String chosen() { juce::StringArray t; for (auto* n : sorted()) if (ed->getState().isSelected (n)) t.add (juce::String (n->getNoteNumber()) + " " + num (mt::start (n))); return t.joinIntoString (", "); }
        static juce::String num (double v) { auto s = juce::String (v, 4); while (s.contains (".") && (s.endsWith ("0") || s.endsWith ("."))) s = s.dropLastCharacters (1); return s; }
        bool key (int code, int mods = 0) { const bool done = ed->keyPressed (KP (code, mods, (mods & cmd) == 0 && code < 128 ? (juce::juce_wchar) code : 0)); ed->letGoOfKey(); pump(); return done; }
        double beat() const { return cursor * 2.0; }

        juce::MouseEvent event (juce::Component& c, juce::Point<float> p, juce::Point<float> from, bool moved, int mods, int clicks = 1)
        {
            return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0, &c, &c, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), clicks, moved };
        }
        juce::Point<float> place (double b, int pitch) { auto& s = ed->getState(); return { (float) ((b - s.viewStart) * s.pxPerBeat), ed->getGrid().yOf (pitch) + s.rowH * 0.5f }; }
        void drag (juce::Component& c, std::vector<juce::Point<float>> path, int mods = 0, int modsOnTheWay = -1)
        {
            c.mouseDown (event (c, path.front(), path.front(), false, mods));
            for (size_t i = 1; i < path.size(); ++i)
                for (int k = 1; k <= 8; ++k) c.mouseDrag (event (c, path[i - 1] + (path[i] - path[i - 1]) * ((float) k / 8.0f), path.front(), true, modsOnTheWay < 0 ? mods : modsOnTheWay));
            c.mouseUp (event (c, path.back(), path.front(), path.size() > 1, modsOnTheWay < 0 ? mods : modsOnTheWay));
            pump();
        }
        /** With TONKORI_SHOTS set to a folder: a picture of the editor, for the eye. */
        void shot (const juce::String& name)
        {
            const auto dir = juce::SystemStats::getEnvironmentVariable ("TONKORI_SHOTS", {});
            if (dir.isEmpty()) return;
            pump (150);
            const auto f = juce::File (dir).getChildFile (name + ".png");
            f.getParentDirectory().createDirectory(); f.deleteFile();
            if (auto o = f.createOutputStream()) juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), *o);
        }
        void click (double b, int pitch, int mods = 0) { drag (ed->getGrid(), { place (b, pitch) }, mods); }

        std::unique_ptr<te::Edit> edit;
        te::MidiClip::Ptr clip;
        std::unique_ptr<me::MidiEditor> ed;
        double cursor = 0.0;
        int located = 0;
    };

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        Bench b (engine, dir);
        auto& s = b.ed->getState();
        auto& grid = b.ed->getGrid();
        auto is = [&] (const juce::String& what, const juce::String& got, const juce::String& want) { check (got == want, "MIDI editor, " + what + " (" + got + (got == want ? "" : ", not " + want) + ")"); };

        // ---- the cursor and the ruler (2.2, 2.7, 5.2, 5.3, 22.2)
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 3.0, 1.0 } });
        b.click (2.13, 70);
        is ("a click on nothing puts the cursor on the line nearest to it", b.num (b.beat()), "2.25");
        b.key (KP::rightKey); is ("Right with nothing selected: the cursor, a line of the grid on", b.num (b.beat()), "2.5");
        b.key (KP::leftKey, cmd); is ("with Cmd: a sixteenth of it", b.num (b.beat()), "2.4844");
        b.key (KP::rightKey, opt); is ("with Opt: to where a note begins or ends", b.num (b.beat()), "3");
        b.key (KP::rightKey, opt); is ("and to the next", b.num (b.beat()), "4");
        b.key (KP::homeKey); is ("Home: the clip's start", b.num (b.beat()), "0");
        b.key (KP::endKey); is ("End: its end", b.num (b.beat()), "32");
        {
            auto& ruler = b.ed->getRuler();
            const int before = b.located;
            b.drag (ruler, { { 300.0f, 16.0f } });
            is ("a click on the ruler puts the cursor there", b.num (b.beat()), "5");
            b.drag (ruler, { { 400.0f, 16.0f }, { 280.0f, 16.0f } });
            check (std::abs (s.viewStart - 2.0) < 0.02 && b.located == before + 1, "MIDI editor, a drag across the ruler moves the view, and the cursor stays (" + juce::String (s.viewStart, 2) + ")");
            b.view();
            b.drag (ruler, { { 300.0f, 10.0f }, { 300.0f, 70.0f } });
            check (s.pxPerBeat > 100.0, "MIDI editor, down on the ruler zooms in");
            b.view(); b.cursor = 1.0;
            b.drag (ruler, { { 300.0f, 16.0f }, { 360.0f, 16.0f } }, shift);
            check (s.timeSel && std::abs (s.timeSel->getStart() - 2.0) < 1.0e-6 && std::abs (s.timeSel->getEnd() - 6.0) < 1.0e-6, "MIDI editor, with Shift it selects time from the cursor");
        }

        // ---- selecting from the keyboard (5.5, 5.6, 5.10 to 5.13, 5.15)
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 1.0, 0.5 }, { 60, 2.0, 0.5 }, { 67, 3.0, 0.5 }, { 60, 4.0, 0.5 } });
        b.cursor = 1.1;                                                      // beat 2.2
        b.key (KP::upKey, opt); is ("Opt Up: the note nearest to the cursor", b.chosen(), "60 2");
        b.key (KP::upKey, opt); is ("again: the next in time", b.chosen(), "67 3");
        b.key (KP::downKey, opt); b.key (KP::downKey, opt); is ("Opt Down: the one before", b.chosen(), "64 1");
        b.key (KP::downKey, opt); b.key (KP::rightKey, opt); is ("Opt Right: the next in its row", b.chosen(), "60 2");
        b.key (KP::rightKey, opt | shift); is ("with Shift: that one too", b.chosen(), "60 2, 60 4");
        b.key ('A', cmd | shift); is ("Shift Cmd A: what was not selected is", b.chosen(), "60 1, 64 1, 67 3");
        b.key (KP::escapeKey);
        b.drag (b.ed->getKeys(), { { 20.0f, b.place (0.0, 60).y } }); is ("a click on a key: the notes of its row", b.chosen(), "60 1, 60 2, 60 4");
        b.drag (b.ed->getKeys(), { { 20.0f, b.place (0.0, 67).y } }, shift); is ("with Shift: that row too", b.chosen(), "60 1, 60 2, 67 3, 60 4");
        b.drag (b.ed->getKeys(), { { 20.0f, b.place (0.0, 60).y } }, shift); is ("again: not that row", b.chosen(), "67 3");
        b.key (KP::escapeKey); b.cursor = 0.5;                                // beat 1
        for (int i = 0; i < 5; ++i) b.key (KP::rightKey, shift);
        check (s.timeSel && std::abs (s.timeSel->getEnd() - 2.25) < 1.0e-6, "MIDI editor, Shift Right selects time from the cursor, a line at a time");
        b.key (KP::returnKey); is ("Return: the notes in that time", b.chosen(), "60 1, 64 1, 60 2");
        b.key (KP::returnKey); check (s.selected.empty() && s.timeSel, "MIDI editor, Return again: the time they fill");

        // ---- velocity, chance and range from the keyboard (9.5, 9.6, 9.11, 10.3)
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 2.0, 0.5 } });
        s.selectOnly (b.at (0));
        b.key (KP::upKey, cmd); is ("Cmd Up: velocity, five more", juce::String (b.at (0)->getVelocity()), "85");
        b.key ('1'); b.key ('0'); b.key ('1'); b.key (KP::returnKey); is ("a number and Return: that velocity", juce::String (b.at (0)->getVelocity()) + " " + juce::String (b.at (1)->getVelocity()), "101 80");
        b.key ('9'); b.key (KP::escapeKey); is ("Escape lets a number go", juce::String (b.at (0)->getVelocity()) + " " + b.chosen(), "101 60 1");
        b.key (KP::upKey, cmd | shift); is ("Shift Cmd Up: its range, five more", juce::String (tonkori::notevar::velRangeOf (*b.at (0))), "5");
        b.key (KP::downKey, cmd | opt); is ("Opt Cmd Down: its chance, ten less", juce::String (tonkori::notevar::chanceOf (*b.at (0)), 2), "0.90");
        b.key (KP::rightKey, shift | cmd); is ("Shift Cmd Right: longer by a sixteenth of the grid", b.num (mt::length (b.at (0))), "0.5156");

        // ---- Draw (4.5 to 4.10)
        b.notes ({ { 62, 3.0, 0.25 } });
        b.key ('B'); check (s.tool == me::Tool::draw, "MIDI editor, B: Draw");
        b.drag (grid, { b.place (1.1, 60), b.place (1.9, 60) }); is ("Draw: a note on each step of the grid", b.text(), "60 1+0.25, 60 1.25+0.25, 60 1.5+0.25, 60 1.75+0.25, 62 3+0.25");
        b.edit->getUndoManager().undo(); b.pump(); is ("one undo takes the run away", b.text(), "62 3+0.25");
        b.drag (grid, { b.place (1.1, 60), b.place (1.9, 63) }); is ("it follows the pointer's pitch", juce::String (b.at (0)->getNoteNumber()) + " to " + juce::String (b.at (3)->getNoteNumber()), "60 to 63");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (2.1, 62), b.place (3.6, 62) }); check (b.sorted().size() == 7, "MIDI editor, drawn over a note, it is rubbed out, not doubled (" + b.text() + ")");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (1.1, 60), b.place (2.4, 65), b.place (1.6, 65) }, opt); is ("with Opt it keeps to its row, and dragged back it takes notes away", b.text(), "60 1+0.25, 60 1.25+0.25, 60 1.5+0.25, 62 3+0.25");
        b.edit->getUndoManager().undo(); b.pump();
        b.click (3.1, 62); is ("a click on a note in Draw takes it away", b.text(), "");
        b.key ('B'); check (s.tool == me::Tool::select, "MIDI editor, B again: Select");
        {
            b.ed->keyPressed (KP ('b', 0, 'b'));
            juce::Thread::sleep (320);
            b.ed->letGoOfKey();
            check (s.tool == me::Tool::select, "MIDI editor, B held: Draw for as long as it is held");
        }

        // ---- moving, copying, one note over another (3.5, 3.6, 6.5, 6.6)
        b.notes ({ { 60, 1.0, 0.5 }, { 60, 3.0, 1.0 }, { 64, 5.1, 0.5 } });
        b.drag (grid, { b.place (1.25, 60), b.place (2.95, 60) }); is ("a note put over the start of another takes that part of it", b.text(), "60 2.75+0.5, 60 3.25+0.75, 64 5.1+0.5");
        b.edit->getUndoManager().undo(); b.pump(); is ("Undo gives both back", b.text(), "60 1+0.5, 60 3+1, 64 5.1+0.5");
        b.drag (grid, { b.place (1.25, 60), b.place (3.75, 60) }); is ("over its end, that one ends there", b.text(), "60 3+0.5, 60 3.5+0.5, 64 5.1+0.5");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (5.35, 64), b.place (5.43, 64) }); is ("a note off the grid is free as far as the first line", b.num (std::round (mt::start (b.at (2)) * 50.0) / 50.0), "5.18");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (5.35, 64), b.place (5.52, 64) }); is ("and on the lines from there", b.num (mt::start (b.at (2))), "5.25");
        b.edit->getUndoManager().undo(); b.pump();
        s.snap = false;
        b.drag (grid, { b.place (1.25, 60), b.place (1.6, 60) }, 0, cmd); is ("with Snap off, Cmd turns it on for the drag", b.num (mt::start (b.at (0))), "1.25");
        s.snap = true; b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (1.25, 60), b.place (1.25, 67) }, 0, opt); is ("Opt pressed on the way leaves a copy", b.text(), "60 1+0.5, 67 1+0.5, 60 3+1, 64 5.1+0.5");

        // ---- splitting and chopping (8.1 to 8.6)
        b.notes ({ { 60, 1.0, 1.0 }, { 64, 1.0, 1.0 }, { 67, 1.0, 1.0 } });
        b.key ('E');
        b.click (1.52, 60); is ("Split: a click", b.text(), "60 1+0.5, 64 1+1, 67 1+1, 60 1.5+0.5");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (1.25, 60), b.place (1.75, 60) }); is ("a drag inside a note moves the place", b.text(), "60 1+0.75, 64 1+1, 67 1+1, 60 1.75+0.25");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (1.5, 68), b.place (1.5, 59) }); check (b.sorted().size() == 6, "MIDI editor, Split: a line splits every note it crosses (" + b.text() + ")");
        b.edit->getUndoManager().undo(); b.pump();
        b.drag (grid, { b.place (1.5, 60), b.place (1.5, 60).translated (0.0f, 17.0f) }, 0, opt); check (b.sorted().size() == 6 && std::abs (mt::length (b.at (0)) - 0.25) < 1.0e-6, "MIDI editor, Split with Opt, up and down: equal parts (" + b.text() + ")");
        b.edit->getUndoManager().undo(); b.pump();
        b.key ('E');
        b.cursor = 0.75; b.key (KP::escapeKey); b.key ('E', cmd); check (b.sorted().size() == 6, "MIDI editor, Cmd E with nothing selected: the notes under the cursor split there");
        b.edit->getUndoManager().undo(); b.pump();
        s.selectOnly (b.at (0)); b.key ('E', cmd); check (b.sorted().size() == 6 && s.selected.size() == 4, "MIDI editor, Cmd E: the selected note cut on the grid");
        b.key (KP::upKey, cmd); check (b.sorted().size() == 7 && std::abs (mt::length (b.at (0)) - 0.2) < 1.0e-6, "MIDI editor, Cmd Up after it: one part more (" + b.text() + ")");
        b.key (KP::downKey, cmd | shift); check (b.sorted().size() == 4, "MIDI editor, Shift Cmd Down: half as many (" + b.text() + ")");

        // ---- the view (2.4, 2.9 to 2.15, 3.4)
        b.notes ({ { 60, 1.0, 1.0 }, { 72, 20.0, 1.0 } });
        const int top = s.topPitch;
        b.key (KP::pageUpKey); b.key (KP::pageDownKey, shift); is ("Page Up an octave, with Shift a row", juce::String (s.topPitch - top), "11");
        const double start = s.viewStart;
        b.key (KP::pageDownKey, cmd); check (s.viewStart > start + 1.0, "MIDI editor, Cmd Page Down: across");
        b.view();
        s.selectOnly (b.at (1)); b.key ('Z'); const double zoomed = s.pxPerBeat; check (zoomed > 100.0, "MIDI editor, Z: the selection fills the view");
        b.key ('X'); check (std::abs (s.pxPerBeat - 60.0) < 1.0e-6 && s.viewStart == 0.0, "MIDI editor, X: back to the zoom before");
        b.key ('W'); check (std::abs (s.pxPerBeat * 32.0 * 1.04 - s.viewWidth) < 1.0, "MIDI editor, W: the clip's length fills the width");
        b.key ('H'); check (s.rowH > 16.0f, "MIDI editor, H: its notes fill the height");
        const float rows = s.rowH; b.key ('-', opt); check (s.rowH < rows, "MIDI editor, Opt -: shorter rows");
        b.view();
        b.key ('5', cmd); const double wide = s.grid(); s.pxPerBeat = 480.0; check (wide > s.grid() && s.adaptive, "MIDI editor, Cmd 5: the grid follows the zoom (" + b.num (wide) + " beats, then " + b.num (s.grid()) + ")");
        { const double g = s.grid(); b.key ('2', cmd); check (s.grid() == g * 2.0, "MIDI editor, and Cmd 2 still makes it wider"); }
        b.key ('5', cmd);
        b.view();
        { const int was = s.topPitch; b.ed->getKeys().mouseWheelMove (b.event (b.ed->getKeys(), { 20.0f, 50.0f }, { 20.0f, 50.0f }, false, 0), { 0.0f, 0.25f, false, false, false }); check (s.topPitch != was, "MIDI editor, the wheel over the keys scrolls the rows"); }

        // ---- the lanes: caps, two lanes, their height (1.4, 9.1 to 9.3, 9.12, 10.8)
        namespace nv = tonkori::notevar;
        auto find = [&b] (const juce::String& id)
        {
            std::function<juce::Component* (juce::Component&)> in = [&] (juce::Component& c) -> juce::Component*
            {
                if (c.getComponentID() == id) return &c;
                for (auto* k : c.getChildren()) if (auto* f = in (*k)) return f;
                return nullptr;
            };
            return in (*b.ed);
        };
        auto press = [&] (const juce::String& id) { if (auto* k = dynamic_cast<juce::Button*> (find (id)); k != nullptr && k->isEnabled()) { if (k->getClickingTogglesState()) k->setToggleState (! k->getToggleState(), juce::dontSendNotification); k->onClick(); b.pump(); return true; } return false; };
        auto type = [&] (const juce::String& id, double v) { if (auto* k = dynamic_cast<me::NumberBox*> (find (id))) { k->type (juce::String (v)); b.pump(); return true; } return false; };
        b.ed->setLaneHeight (110);
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 2.0, 0.5 }, { 67, 3.0, 0.5 } });
        auto& lane = b.ed->getLane();
        auto cap = [&] (me::ControllerLane& l, int i) { return juce::Point<float> ((float) (mt::start (b.at (i)) * s.pxPerBeat), l.yOf (l.noteValue (*b.at (i)) << 7)); };
        auto velocities = [&] { juce::StringArray v; for (auto* n : b.sorted()) v.add (juce::String (n->getVelocity())); return v.joinIntoString (" "); };
        auto chances = [&] { juce::StringArray v; for (auto* n : b.sorted()) v.add (juce::String (juce::roundToInt (nv::chanceOf (*n) * 100.0))); return v.joinIntoString (" "); };
        const float perStep = ((float) lane.getHeight() - 8.0f) / 127.0f;
        b.drag (lane, { cap (lane, 0), cap (lane, 0).translated (0.0f, -20.0f * perStep) }); is ("a cap dragged up: that note's velocity, and no other's", velocities(), "100 80 80");
        lane.mouseMove (b.event (lane, cap (lane, 1), cap (lane, 1), false, 0)); is ("the note under the mouse: its value beside the lane", b.ed->getLaneHead().says(), "80");
        check (s.hovered == b.at (1), "MIDI editor, and it is the one lit");
        s.selectOnly (b.at (0));
        b.drag (lane, { cap (lane, 1) }, shift); is ("Shift-click on a cap selects it too", b.chosen(), "60 1, 64 2");
        b.drag (lane, { cap (lane, 1), cap (lane, 1).translated (0.0f, 10.0f * perStep) }); is ("a cap of a selected note moves them all, each from its own", velocities(), "90 70 80");
        b.edit->getUndoManager().undo(); b.pump(); is ("in one step of Undo", velocities(), "100 80 80");
        nv::setVelRange (*b.at (2), 30, nullptr);
        lane.mouseDoubleClick (b.event (lane, cap (lane, 2), cap (lane, 2), false, 0, 2)); is ("a double-click on a cap clears its range", juce::String (nv::velRangeOf (*b.at (2))), "0");
        b.ed->showSecondLane (true); b.pump();
        auto& two = b.ed->getSecondLane();
        check (two.isVisible() && two.getY() >= lane.getBottom() && two.getHeight() == lane.getHeight(), "MIDI editor: a second lane under the first");
        s.clearSelection();
        b.drag (two, { cap (two, 1), cap (two, 1).translated (0.0f, ((float) two.getHeight() - 8.0f) * 0.5f) }); is ("it shows the chances, to begin with, and takes them", chances(), "100 50 100");
        is ("and the first lane still has the velocities", velocities(), "100 80 80");
        const int tall = lane.getHeight();
        lane.mouseWheelMove (b.event (lane, { 50.0f, 20.0f }, { 50.0f, 20.0f }, false, opt), { 0.0f, 0.25f, false, false, false }); b.pump(); check (lane.getHeight() != tall && two.getHeight() == lane.getHeight(), "MIDI editor: Opt and the wheel over a lane changes the lanes' height (" + juce::String (tall) + " to " + juce::String (lane.getHeight()) + ")");
        b.shot ("two-lanes");
        b.ed->showSecondLane (false); b.ed->setLaneHeight (110);

        // ---- the panel: velocity and chance by number (9.7, 9.8, 10.4, 10.6, 10.7)
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 2.0, 0.5 }, { 67, 3.0, 0.5 } });
        type ("notes.rampFrom", 20); type ("notes.rampTo", 120); check (press ("notes.ramp"), "MIDI editor, the panel's Ramp is there"); is ("Ramp: evenly from the one number to the other", velocities(), "20 70 120");
        b.edit->getUndoManager().undo(); b.pump();
        type ("notes.randomiseBy", 10); press ("notes.randomise");
        { bool near = true, same = true; for (auto* n : b.sorted()) { near = near && std::abs (n->getVelocity() - 80) <= 10; same = same && n->getVelocity() == 80; } check (near && ! same, "MIDI editor, Randomise: each velocity within the number of what it was (" + velocities() + ")"); }
        type ("notes.randomiseChanceBy", 40); press ("notes.randomiseChance");
        { bool near = true, same = true; for (auto* n : b.sorted()) { near = near && nv::chanceOf (*n) >= 0.599; same = same && nv::chanceOf (*n) == 1.0; } check (near && ! same, "MIDI editor, Randomise: each chance lowered by the number at most (" + chances() + ")"); }
        s.selected = { b.at (0), b.at (1) }; s.changed(); b.pump();
        press ("notes.groupAll"); check (nv::groupPlaysAll (*b.at (0)) && nv::groupOf (*b.at (0)) == nv::groupOf (*b.at (1)) && nv::groupOf (*b.at (2)) == 0, "MIDI editor, Group: all makes a group that plays all or none");
        s.selectOnly (b.at (0)); b.key (KP::downKey, cmd | opt); check (nv::chanceOf (*b.at (0)) == nv::chanceOf (*b.at (1)), "MIDI editor, such a group has one chance (" + chances() + ")");
        {
            mt::setChanceWithGroup (*b.clip, *b.at (0), 0.5);
            int none = 0, both = 0, one = 0;
            juce::Random r (7);
            for (int k = 0; k < 400; ++k)
            {
                const auto played = nv::rolled (b.clip->getSequence(), *b.clip, te::MidiList::TimeBase::beatsRaw, false, r);
                int n = 0; for (auto* m : played) if (m->message.isNoteOn() && m->message.getNoteNumber() != 67) ++n;
                if (n == 0) ++none; else if (n == 2) ++both; else ++one;
            }
            check (one == 0 && std::abs (both - 200) < 50, "MIDI editor, and each time both of its notes play or neither (" + juce::String (both) + " both, " + juce::String (none) + " neither, " + juce::String (one) + " one, of 400)");
        }
        s.selected = { b.at (0), b.at (1), b.at (2) }; b.key ('G', cmd | shift); check (nv::groupOf (*b.at (0)) == 0 && ! nv::groupPlaysAll (*b.at (0)), "MIDI editor, Shift Cmd G ungroups");
        b.key ('G', cmd); check (nv::groupPlaysAll (*b.at (0)), "MIDI editor, Cmd G makes the kind made last");
        press ("notes.groupOne"); b.key ('G', cmd); check (nv::groupOf (*b.at (0)) > 0 && ! nv::groupPlaysAll (*b.at (0)), "MIDI editor, and one of them after Group: one");

        // ---- the panel: pitch and time (11.1, 11.3 to 11.7)
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 2.0, 0.5 }, { 67, 3.0, 0.5 } });
        auto pitches = [&] { juce::StringArray v; for (auto* n : b.sorted()) v.add (juce::String (n->getNoteNumber())); return v.joinIntoString (" "); };
        s.selected = { b.at (0), b.at (1), b.at (2) }; s.changed(); b.pump();
        type ("notes.transpose", 5); is ("Transpose: a number typed", pitches(), "65 69 72");
        type ("notes.transpose", 2); is ("another counts from where they were when selected", pitches(), "62 66 69");
        b.edit->getUndoManager().undo(); b.edit->getUndoManager().undo(); b.pump(); is ("each a step of Undo", pitches(), "60 64 67");
        press ("notes.invert"); is ("Invert", pitches(), "67 63 60");
        b.edit->getUndoManager().undo(); b.pump();
        check (! press ("notes.fitToScale"), "MIDI editor, Fit to Scale waits for a scale");
        const auto noScale = s.scale;
        s.scale = { 0, 1 }; s.highlightScale = true; s.changed(); b.pump();
        press ("notes.invert"); is ("Invert, in steps of the scale", pitches(), "67 64 60");
        b.edit->getUndoManager().undo(); b.pump();
        s.selected = { b.at (0), b.at (1), b.at (2) }; s.changed(); b.pump();
        type ("notes.interval", 2); press ("notes.addInterval"); is ("Add Interval: a third above each, in the scale", pitches(), "60 64 64 67 67 71");
        is ("the new ones are selected", b.chosen(), "64 1, 67 2, 71 3");
        press ("notes.addInterval"); is ("again: a third voice", pitches(), "60 64 67 64 67 71 67 71 74");
        b.edit->getUndoManager().undo(); b.edit->getUndoManager().undo(); b.pump();
        mt::set (*b.clip, b.at (1), 2.0, 0.5); b.at (1)->setNoteNumber (66, nullptr);
        s.clearSelection(); check (press ("notes.fitToScale") && pitches() == "60 65 67", "MIDI editor, Fit to Scale (" + pitches() + ")");
        s.scale = noScale; s.changed(); b.pump();
        b.notes ({ { 60, 1.0, 0.5 }, { 64, 2.0, 0.5 } });
        type ("notes.stretchBy", 1.5); press ("notes.stretch"); is ("Stretch by the number, from the first note", b.text(), "60 1+0.75, 64 2.5+0.75");
        press ("notes.half"); is ("/2", b.text(), "60 1+0.375, 64 1.75+0.375");
        press ("notes.double"); is ("x2", b.text(), "60 1+0.75, 64 2.5+0.75");
        if (auto* c = dynamic_cast<juce::ComboBox*> (find ("notes.length")))
        {
            c->setSelectedId (1, juce::sendNotificationSync); press ("notes.setLength"); is ("Set Length: the grid", b.text(), "60 1+0.25, 64 2.5+0.25");
            s.timeSel = juce::Range<double> (4.0, 6.0); c->setSelectedId (2, juce::sendNotificationSync); press ("notes.setLength"); is ("Set Length: the time selected", b.text(), "60 1+2, 64 2.5+2");
            c->setSelectedId (1, juce::sendNotificationSync);
            s.timeSel.reset();
        }
        else check (false, "MIDI editor, the panel's length chooser");
        type ("notes.humaniseBy", 40); press ("notes.humanise");
        { const double a = std::abs (mt::start (b.at (0)) - 1.0), c = std::abs (mt::start (b.at (1)) - 2.5); check (a <= 0.1 && c <= 0.1 && a + c > 0.0, "MIDI editor, Humanise: within that much of a grid step (" + b.text() + ")"); }

        // ---- the clip from inside it (13.4, 13.7, 14.1 to 14.5, 14.7)
        auto clipText = [&] { return b.num (mt::clipStartBeat (*b.clip)) + " to " + b.num (mt::clipEndBeat (*b.clip)); };
        auto undo = [&] { b.edit->getUndoManager().undo(); b.pump(); };
        /** What the engine will play, in beats from the session's start. */
        auto played = [&]
        {
            juce::StringArray v;
            const auto r = b.clip->getEditTimeRange();
            for (auto* n : (b.clip->isLooping() ? b.clip->getSequenceLooped() : b.clip->getSequence()).getNotes())
                if (const auto at = n->getEditStartTime (*b.clip); at >= r.getStart() - te::TimeDuration::fromSeconds (1.0e-6) && at < r.getEnd())
                    v.add (juce::String (n->getNoteNumber()) + " " + b.num (b.edit->tempoSequence.toBeats (at).inBeats()));
            return v.joinIntoString (", ");
        };
        auto fresh = [&] (double from, double to)
        {
            if (b.clip->isLooping()) mt::loopOff (*b.clip);
            b.clip->setPosition ({ { te::TimePosition::fromSeconds (from * 0.5), te::TimePosition::fromSeconds (to * 0.5) }, {} });
            b.notes ({ { 60, 0.0, 1.0 }, { 62, 1.0, 1.0 }, { 64, 2.5, 1.0 }, { 65, 5.0, 1.0 } });
            s.picked = me::EditorState::Held::none;
        };
        auto rulerAt = [&] (double editBeat, float y) { return juce::Point<float> ((float) ((editBeat - s.viewStart) * s.pxPerBeat), y); };
        fresh (4.0, 16.0);
        s.timeSel = juce::Range<double> (5.0, 6.0); b.key ('D', cmd | shift);
        is ("Shift Cmd D: the time selected again after itself", b.text(), "60 0+1, 62 1+1, 62 2+1, 64 3.5+1, 65 6+1"); is ("the clip is that much longer", clipText(), "4 to 17");
        undo(); is ("one step of Undo", b.text() + " | " + clipText(), "60 0+1, 62 1+1, 64 2.5+1, 65 5+1 | 4 to 16");
        s.timeSel = juce::Range<double> (5.5, 7.0); b.key (KP::deleteKey, cmd | shift);
        is ("Shift Cmd Delete: the time goes, what follows moves up", b.text(), "60 0+1, 62 1+0.5, 64 1.5+0.5, 65 3.5+1"); is ("and the clip is shorter", clipText() + (s.timeSel ? " selected" : ""), "4 to 14.5");
        undo();
        s.timeSel = juce::Range<double> (5.5, 6.0); b.key ('I', cmd);
        is ("Cmd I: empty time, a note over the place cut there", b.text(), "60 0+1, 62 1+0.5, 62 2+0.5, 64 3+1, 65 5.5+1");
        undo(); s.timeSel.reset();
        s.timeSel = juce::Range<double> (5.5, 7.0); b.key ('J', cmd | shift);
        is ("Shift Cmd J: only the time selected is kept", b.text() + " | " + clipText() + " | " + played(), "62 1.5+0.5, 64 2.5+0.5 | 5.5 to 7 | 62 5.5, 64 6.5");
        undo(); is ("and Undo gives the rest back", b.text() + " | " + clipText(), "60 0+1, 62 1+1, 64 2.5+1, 65 5+1 | 4 to 16");

        // a time selected that reaches past what the clip plays (a marquee drawn over its edge), and time before what is heard
        fresh (4.0, 12.0); s.timeSel = juce::Range<double> (10.0, 14.0); b.key (KP::deleteKey, cmd | shift);
        is ("Delete time, selected past the clip's end: shorter by what was in it", clipText() + " | " + played(), "4 to 10 | 60 4, 62 5, 64 6.5, 65 9");
        fresh (4.0, 12.0); s.timeSel = juce::Range<double> (8.5, 14.0); b.key ('D', cmd | shift);
        is ("Duplicate time, selected past its end: what was heard is heard again", clipText() + " | " + played(), "4 to 17.5 | 60 4, 62 5, 64 6.5, 65 9, 65 14.5");
        fresh (4.0, 12.0); s.timeSel = juce::Range<double> (3.0, 5.0); b.key (KP::deleteKey, cmd | shift);
        is ("Delete time, selected from before its start: only what is in it", b.text() + " | " + clipText(), "62 0+1, 64 1.5+1, 65 4+1 | 4 to 11");
        fresh (4.0, 12.0); s.timeSel = juce::Range<double> (3.0, 5.0); b.key ('J', cmd | shift);
        is ("Crop, selected from before its start: the same", b.text() + " | " + clipText(), "60 0+1 | 4 to 5");
        fresh (4.0, 12.0); s.timeSel = juce::Range<double> (9.0, 20.0); b.key ('J', cmd | shift);
        is ("Crop, selected past its end: the clip never grows", clipText() + " | " + played(), "9 to 12 | 65 9");
        fresh (4.0, 12.0); b.clip->setStart (te::TimePosition::fromSeconds (3.25), true, false); b.pump();          // trimmed: it begins at beat 2.5 of its notes
        is ("(a clip trimmed at its start)", clipText() + " | " + played(), "6.5 to 12 | 64 6.5, 65 9");
        mt::deleteTime (*b.clip, { 0.0, 2.0 }); b.pump();
        is ("Time taken out before what is heard: it sounds as it did, as long as it was", b.text() + " | " + clipText() + " | " + played(), "64 0.5+1, 65 3+1 | 6.5 to 12 | 64 6.5, 65 9");
        mt::insertTime (*b.clip, 0.25, 1.0); b.pump();
        is ("and time put in there: the same", b.text() + " | " + clipText() + " | " + played(), "64 1.5+1, 65 4+1 | 6.5 to 12 | 64 6.5, 65 9");
        fresh (4.0, 16.0);

        // the part that repeats
        s.timeSel.reset(); s.toggleLoop(); b.pump(); is ("Repeat: the whole clip, sounding as it did", played(), "60 4, 62 5, 64 6.5, 65 9");
        s.placeLoop ({ 0.0, 4.0 }); b.pump(); is ("its loop four beats: heard three times", played(), "60 4, 62 5, 64 6.5, 60 8, 62 9, 64 10.5, 60 12, 62 13, 64 14.5");
        {
            s.viewStart = 2.0; s.changed(); b.pump();
            const float was = b.ed->getGrid().noteRect (b.at (1)).getX();
            b.drag (b.ed->getRuler(), { rulerAt (4.0, 13.0f), rulerAt (5.0, 13.0f) });
            const auto l = mt::loopOf (*b.clip); is ("the loop's start dragged in the ruler", l ? b.num (l->getStart()) + "+" + b.num (l->getLength()) : juce::String ("no loop"), "1+3");
            is ("it repeats from there", played(), "62 4, 64 5.5, 62 7, 64 8.5, 62 10, 64 11.5, 62 13, 64 14.5");
            check (std::abs (b.ed->getGrid().noteRect (b.at (1)).getX() - was) < 0.6f, "MIDI editor: and the notes stay where they were on the screen");
            check (s.picked == me::EditorState::Held::loop, "MIDI editor: the loop let go, the arrow keys have it");
            b.shot ("clip-loop");
        }
        auto loopText = [&] { const auto l = mt::loopOf (*b.clip); return l ? b.num (l->getStart()) + "+" + b.num (l->getLength()) : juce::String ("none"); };
        b.key (KP::rightKey); is ("Right: later by the grid", loopText(), "1.25+3");
        b.key (KP::leftKey); b.key (KP::upKey); is ("Up: on by its length", loopText(), "4+3");
        b.key (KP::downKey); b.key (KP::upKey, cmd); is ("Cmd Up: twice as long", loopText(), "1+6");
        b.key (KP::downKey, cmd); b.key (KP::rightKey, cmd); is ("Cmd Right: longer by the grid", loopText(), "1+3.25");
        b.key (KP::leftKey, cmd); s.placeLoop ({ 0.0, 4.0 });
        b.key ('D', cmd); is ("Cmd D: its loop doubled, with the notes, and what followed moved on", b.text() + " | " + loopText(), "60 0+1, 62 1+1, 64 2.5+1, 60 4+1, 62 5+1, 64 6.5+1, 65 9+1 | 0+8");
        undo(); b.key (KP::escapeKey); check (s.picked == me::EditorState::Held::none, "MIDI editor, Escape lets the loop go");
        s.timeSel = juce::Range<double> (s.editBeatOf (1.0), s.editBeatOf (2.0)); s.deleteTime(); b.pump(); is ("time deleted in the loop: the loop is shorter, the clip as long", loopText() + " | " + clipText(), "0+3 | 4 to 16");
        undo();
        b.edit->getTransport().setPosition (te::TimePosition::fromSeconds (4.75)); check (std::abs (s.shownBeat (9.5) - 5.5) < 1.0e-9, "MIDI editor: the playhead is shown in the first time round (" + b.num (s.shownBeat (9.5)) + ")");
        s.toggleLoop(); b.pump(); is ("Repeat off: as long as it was, once", loopText() + " | " + clipText() + " | " + played(), "none | 4 to 16 | 60 4, 62 5, 64 6.5, 65 9");
        {
            // chances and groups in a clip that repeats: each time round has its own roll
            fresh (0.0, 16.0); mt::setLoop (*b.clip, { 0.0, 4.0 });
            nv::setGroup (*b.at (0), 1, nullptr); nv::setGroup (*b.at (1), 1, nullptr);
            juce::Random r (3);
            int wrong = 0, firsts = 0;
            for (int k = 0; k < 50; ++k)
            {
                std::map<int, int> perRound;
                for (auto* m : nv::rolled (b.clip->getSequenceLooped(), *b.clip, te::MidiList::TimeBase::beatsRaw, false, r))
                    if (m->message.isNoteOn() && m->message.getNoteNumber() < 64) { ++perRound[(int) (m->message.getTimeStamp() / 4.0)]; if (m->message.getNoteNumber() == 60) ++firsts; }
                for (int round = 0; round < 4; ++round) if (perRound[round] != 1) ++wrong;
            }
            check (wrong == 0 && firsts > 60 && firsts < 140, "MIDI editor: in a clip that repeats, one note of a group each time round (" + juce::String (wrong) + " rounds wrong of 200; the first note in " + juce::String (firsts) + ")");
            mt::setLoop (*b.clip, { 0.5, 4.5 });          // (the engine can also take the notes as written, and repeat them itself)
            wrong = 0;
            for (int k = 0; k < 50; ++k)
            {
                int n = 0;
                for (auto* m : nv::rolled (b.clip->getSequence(), *b.clip, te::MidiList::TimeBase::beatsRaw, false, r)) if (m->message.isNoteOn() && m->message.getNoteNumber() < 64) ++n;
                if (n != 1) ++wrong;
            }
            check (wrong == 0, "MIDI editor: and one of it in the notes as written");
            b.notes ({}); mt::loopOff (*b.clip);
        }
        {
            // heard, through the engine: a clip that repeats, rendered
            fresh (0.0, 16.0); b.notes ({ { 60, 0.0, 0.25 }, { 64, 1.0, 0.25 } }); mt::setLoop (*b.clip, { 0.0, 4.0 });
            juce::StringArray at;
            for (auto* n : b.clip->getSequenceLooped().getNotes()) at.add (b.num (n->getStartBeat().inBeats()));
            is ("the engine's list of a clip that repeats", at.joinIntoString (" "), "0 1 4 5 8 9 12 13");
            b.notes ({}); mt::loopOff (*b.clip);
        }
        {
            // a repeating clip that was trimmed: joined into one, every time round is written out
            fresh (4.0, 14.0); mt::setLoop (*b.clip, { 0.0, 4.0 });
            s.placeEdge (true, 5.0); b.pump(); is ("its start trimmed: what sounds stays in time", played(), "62 5, 64 6.5, 60 8, 62 9, 64 10.5, 60 12, 62 13");
            {
                // joined into one clip, or written as a score: every time round
                auto two = te::createEmptyEdit (engine, dir.getChildFile ("joined.tki"));
                two->ensureNumberOfAudioTracks (1);
                auto* t2 = te::getAudioTracks (*two).getFirst();
                auto c2 = t2->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr);
                c2->getSequence().addNote (60, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (1.0), 90, 0, nullptr);
                mt::setLoop (*c2, { 0.0, 2.0 });
                if (auto made = tonkori::consolidate::mergeMidi (*t2, juce::Array<te::Clip*> { c2.get() }, c2->getPosition().time)) check (made->getSequence().getNumNotes() == 4 && ! made->isLooping(), "MIDI editor: a clip that repeats, joined: every time round is written out (" + juce::String (made->getSequence().getNumNotes()) + " notes)");
                else check (false, "MIDI editor: a clip that repeats, joined");
            }
            s.toggleLoop(); b.pump(); is ("and Repeat off begins with what it began with", played().upToFirstOccurrenceOf (",", false, false), "62 5");
            undo();
        }

        // the clip's edges
        fresh (4.0, 16.0); b.view(); s.viewStart = 2.0; s.changed(); b.pump();
        b.drag (b.ed->getRuler(), { rulerAt (16.0, 18.0f).translated (-3.0f, 0.0f), rulerAt (12.0, 18.0f).translated (-3.0f, 0.0f) }); is ("the clip's end dragged in the ruler", clipText() + " | " + b.text(), "4 to 12 | 60 0+1, 62 1+1, 64 2.5+1, 65 5+1");
        b.key (KP::rightKey); is ("Right: later by the grid", clipText(), "4 to 12.25");
        b.drag (b.ed->getRuler(), { rulerAt (4.0, 18.0f).translated (3.0f, 0.0f), rulerAt (5.0, 18.0f).translated (3.0f, 0.0f) }); is ("its start: the notes stay in time", clipText() + " | " + played(), "5 to 12.25 | 62 5, 64 6.5, 65 9");
        fresh (4.0, 16.0);
        s.timeSel = juce::Range<double> (6.0, 8.0); b.key ('E', cmd | shift);
        { auto* t = te::getAudioTracks (*b.edit).getFirst(); is ("Shift Cmd E: the clip split in the arrangement at both ends of the time selected", juce::String (t->getClips().size()) + ", this one " + clipText(), "3, this one 4 to 6"); }
        undo(); check (te::getAudioTracks (*b.edit).getFirst()->getClips().size() == 1, "MIDI editor, one step of Undo joins it again");
        s.timeSel.reset();

        // the key and the scale belong to the clip
        s.setScale (5, 1); b.pump();
        check ((int) b.clip->state["tkKey"] == 5 && (int) b.clip->state["tkScale"] == 1, "MIDI editor: the key and the scale are kept in the clip");
        {
            auto other = te::getAudioTracks (*b.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (22.0) }, nullptr);
            me::EditorState newer (*other), again (*b.clip);
            check (newer.scale.root == 5 && newer.scale.type == 1, "MIDI editor: a new clip begins with the last ones chosen");
            newer.setScale (2, 2); check (again.scale.root == 5 && me::EditorState (*b.clip).scale.root == 5, "MIDI editor: and has its own from then on");
            other->removeFromParent();
        }
        { auto& e = *b.edit; e.getUndoManager().undo(); e.getUndoManager().undo(); b.pump(); }
        using N = me::EditorState::Names;
        auto called = [&] (N how, int pitch) { me::EditorState::names = how; const auto n = s.nameOf (pitch); me::EditorState::names = N::sharps; return n; };
        s.scale = { 5, 1 };
        is ("the rows' names", called (N::sharps, 70) + " " + called (N::flats, 70) + " " + called (N::asKey, 70) + " " + called (N::both, 70) + " " + called (N::numbers, 70), "A#4 Bb4 Bb4 A#/Bb4 70");
        s.scale = noScale;
        fresh (0.0, 32.0);

        // ---- the tools (17.2 to 17.6, 18.x, 19.x)
        auto& panel = b.ed->getPanel();
        auto starts = [&] { juce::StringArray v; for (auto* n : b.sorted()) v.add (b.num (std::round (mt::start (n) * 1000.0) / 1000.0)); return v.joinIntoString (" "); };
        auto lengthsOf = [&] { juce::StringArray v; for (auto* n : b.sorted()) v.add (b.num (std::round (mt::length (n) * 1000.0) / 1000.0)); return v.joinIntoString (" "); };
        fresh (0.0, 8.0);
        b.notes ({ { 60, 0.0, 1.0 }, { 64, 0.0, 1.0 }, { 67, 0.0, 1.0 } }); b.clip->setEnd (te::TimePosition::fromSeconds (4.0), true);
        panel.showTool ("Arpeggiate");
        panel.setParam (3, 12); is ("a tool applied as its numbers move: Arpeggiate, up", pitches() + " | " + starts(), "60 64 67 60 | 0 0.25 0.5 0.75");
        panel.setParam (0, 1); is ("each change in place of the last: down", pitches(), "67 64 60 67");
        panel.setParam (0, 6); is ("converge", pitches(), "60 67 64 60");
        panel.setParam (0, 0); panel.setParam (4, 1); is ("twice, an octave on", pitches(), "60 64 67 72");
        panel.setParam (1, 4); panel.setParam (2, 50); is ("a gate of half", lengthsOf(), "0.063 0.063 0.063 0.063 0.063 0.063 0.063 0.063");
        press ("tool.reset"); is ("Reset: as it was at first", pitches(), "60 64 67 60");
        press ("tool.auto"); is ("Auto off: the notes as they were", b.text(), "60 0+1, 64 0+1, 67 0+1");
        panel.setParam (0, 1); is ("and nothing until it is applied", b.text(), "60 0+1, 64 0+1, 67 0+1");
        b.key (KP::returnKey, cmd); is ("Cmd Return applies it", pitches(), "67 64 60 67");
        press ("tool.auto"); undo();
        panel.showTool ("Chop"); s.selectOnly (b.at (0)); panel.setParam (0, 8); is ("Chop: eight parts of the one selected", juce::String (b.sorted().size()) + " " + b.num (mt::length (b.at (0))), "10 0.125");
        panel.setParam (1, 0x55); is ("every other one", juce::String (b.sorted().size()), "6");
        undo(); s.clearSelection();
        b.notes ({ { 60, 0.0, 0.5 }, { 62, 1.0, 0.5 }, { 64, 2.0, 0.5 }, { 65, 3.0, 0.5 } });
        panel.showTool ("Recombine"); panel.setParam (0, 3); is ("Recombine, positions: each note to the next one's place", b.text(), "65 0+0.5, 60 1+0.5, 62 2+0.5, 64 3+0.5");
        undo(); panel.setParam (3, 1); is ("or by a grid step", starts(), "0.25 1.25 2.25 3.25");
        undo();
        s.timeSel = juce::Range<double> (1.0, 2.5); panel.showTool ("Velocity Shaper"); panel.setParam (0, 0); is ("a tool works on the notes in the time selected", velocities(), "80 50 115 80");
        undo(); s.timeSel.reset(); panel.setParam (0, 1); is ("else on all: down a line", velocities(), "115 93 72 50");
        b.shot ("shaper");
        panel.setParam (5, 2); is ("round and round by two beats", velocities(), "115 83 115 83");
        undo();
        b.notes ({ { 60, 0.0, 1.0 }, { 64, 0.0, 1.0 }, { 67, 0.0, 1.0 } });
        panel.showTool ("Strum"); panel.setParam (1, 100); is ("Strum: the high end a tenth of a second late", b.text(), "60 0+1, 64 0.1+0.9, 67 0.2+0.8");
        panel.setParam (2, 50); is ("with tension the middle is nearer the low end", starts(), "0 0.05 0.2");
        undo();
        b.notes ({ { 60, 0.0, 0.5 }, { 60, 1.0, 0.5 }, { 60, 2.0, 0.5 }, { 60, 3.0, 1.0 } });
        panel.showTool ("Time Warp"); panel.applyNow();
        { const double a = mt::start (b.at (1)) - mt::start (b.at (0)), z = mt::start (b.at (3)) - mt::start (b.at (2)); check (a > 1.05 && z < 0.95 && std::abs (mt::start (b.at (3)) + mt::length (b.at (3)) - 4.0) < 1.0e-6, "MIDI editor, Time Warp: slower at first, faster at the end, as long in all (" + starts() + ")"); }
        undo();
        panel.showTool ("Ornament"); panel.setParam (0, 3); { const auto n = b.sorted(); check (n.size() == 7 && n[1]->getNoteNumber() == 60, "MIDI editor, Ornament: grace notes at the pitch (" + b.text() + ")"); }
        undo();

        b.notes ({}); s.timeSel = juce::Range<double> (0.0, 4.0);
        panel.showTool ("Rhythm"); panel.setParam (5, 2); is ("Rhythm: four hits of eight steps", starts() + " | " + velocities(), "0 1 2 3 | 112 80 112 80");
        check (s.selected.size() == 4, "MIDI editor: what a tool made is selected");
        panel.setParam (4, 1); is ("one step later", starts(), "0.5 1.5 2.5 3.5");
        panel.setParam (3, 8); panel.setParam (6, 100); is ("eight hits, each split in two", juce::String (b.sorted().size()), "16");
        panel.setParam (6, 0); panel.setParam (3, 3); panel.setParam (2, 7); { const auto one = starts(); panel.setParam (2, 9); check (one != starts() && b.sorted().size() == 3, "MIDI editor, Rhythm: another pattern of three (" + one + ", then " + starts() + ")"); }
        undo(); s.clearSelection();
        panel.showTool ("Seed"); panel.setParam (7, 100); panel.setParam (6, 2);
        {
            int most = 0; for (double at = 0.01; at < 4.0; at += 0.0625) { int n = 0; for (auto* x : b.sorted()) if (mt::start (x) <= at && at < mt::start (x) + mt::length (x)) ++n; most = juce::jmax (most, n); }
            check (most == 2 && b.sorted().size() > 6, "MIDI editor, Seed: never more at once than there are voices (" + juce::String (b.sorted().size()) + " notes, " + juce::String (most) + " at once)");
        }
        undo(); s.clearSelection();
        panel.showTool ("Shape"); panel.setParam (0, 0); is ("Shape: a line up", pitches().upToFirstOccurrenceOf (" ", false, false) + " " + juce::String (b.sorted().size()), "60 8");
        panel.setParam (5, 100); { double end = 0; bool gapless = true; for (auto* n : b.sorted()) { gapless = gapless && std::abs (mt::start (n) - end) < 1.0e-6; end = mt::start (n) + mt::length (n); } check (gapless && std::abs (end - 4.0) < 1.0e-6, "MIDI editor, Shape, tied: each lasts until the next"); }
        undo(); s.clearSelection(); s.timeSel = juce::Range<double> (0.0, 8.0);
        panel.showTool ("Stacks"); panel.tool().cells = { { 1, 0, 0, 4.0, 0.0 }, { 4, 1, 1, 4.0, 0.5 } }; panel.applyNow();
        is ("Stacks: a triad, then a seventh on the fourth, inverted and late", b.text(), "60 0+3.92, 64 0+3.92, 67 0+3.92, 69 4.5+3.43, 72 4.5+3.43, 76 4.5+3.43, 77 4.5+3.43");
        b.shot ("stacks");
        undo(); s.clearSelection(); s.timeSel = juce::Range<double> (0.0, 4.0);
        panel.showTool ("Euclidean"); for (size_t k : { 4u, 7u }) panel.setParam (k, 0); panel.setParam (10, 1); panel.setParam (11, 3);
        { juce::StringArray v; for (auto* n : b.sorted()) if (n->getNoteNumber() == 46) v.add (b.num (mt::start (n))); check (b.sorted().size() == 5 && v.size() == 1 && v[0] != "0", "MIDI editor, Euclidean: a fourth voice, turned by itself (" + b.text() + ")"); }
        { bool seen = false; for (auto* n : b.sorted()) seen = seen || juce::Rectangle<float> (0.0f, 0.0f, s.viewWidth, s.viewHeight).intersects (grid.noteRect (n)); check (seen, "MIDI editor: notes a tool made out of sight are brought into view"); }
        b.shot ("euclidean");
        undo(); s.clearSelection(); s.timeSel.reset();
        panel.showTab (0);
        fresh (0.0, 32.0);

        // ---- find and select (5.16 to 5.24)
        fresh (0.0, 16.0);
        b.notes ({ { 60, 0.0, 0.5 }, { 64, 0.0, 1.0 }, { 72, 1.25, 0.25 }, { 61, 4.0, 2.0 }, { 60, 5.0, 0.5 } });
        b.at (0)->setVelocity (30, nullptr); nv::setChance (*b.at (2), 0.5, nullptr);
        b.key ('F', cmd); check (b.ed->getFilters().isVisible(), "MIDI editor, Cmd F: the filters");
        auto& find1 = b.ed->getFilters();
        using NF = me::NoteFilter;
        auto only = [&] (int kind, std::function<void (NF::One&)> set) { for (auto& o : find1.filter.f) o.on = false; set (find1.filter.f[(size_t) kind]); find1.switchOn (kind, true); b.pump(); };
        only (NF::pitch, [] (auto& o) { o.set = 1u; }); is ("Pitch: every C", b.chosen(), "60 0, 72 1.25, 60 5");
        find1.filter.f[NF::velocity].b = 50; find1.switchOn (NF::velocity, true); is ("and soft", b.chosen(), "60 0");
        find1.filter.f[NF::velocity].invert = true; find1.apply(); is ("and not soft", b.chosen(), "72 1.25, 60 5");
        find1.filter.f[NF::velocity] = NF().f[NF::velocity];
        only (NF::length, [] (auto& o) { o.a = 1.0; o.b = 4.0; }); is ("Length: a beat or more", b.chosen(), "64 0, 61 4");
        only (NF::chance, [] (auto& o) { o.a = 0.0; o.b = 99.0; }); is ("Chance: below 100 %", b.chosen(), "72 1.25");
        only (NF::time, [] (auto& o) { o.a = 1.0; o.b = 1.0; o.c = 4.0; }); is ("Time: in the second beat of each bar", b.chosen(), "72 1.25, 60 5");
        only (NF::condition, [] (auto& o) { o.choice = 6; }); is ("Condition: the top note of each chord", b.chosen(), "64 0, 72 1.25, 61 4, 60 5");
        only (NF::every, [] (auto& o) { o.a = 2; o.b = 0; o.choice = 1; }); is ("Every second chord", b.chosen(), "60 0, 64 0, 61 4");
        find1.switchOn (NF::pitch, true); find1.switchOn (NF::time, true); find1.switchOn (NF::condition, true); b.shot ("filters");
        s.scale = { 0, 1 }; only (NF::scale, [] (auto& o) { o.invert = true; }); is ("not in the scale", b.chosen(), "61 4"); s.scale = noScale;
        b.key ('F', cmd); check (! b.ed->getFilters().isVisible() && b.chosen() == "61 4", "MIDI editor, Cmd F again: they go, what they found stays selected");

        // ---- the stretch markers (7.5 to 7.7) and the strip of the whole clip (2.8)
        b.notes ({ { 60, 1.0, 1.0 }, { 62, 2.0, 1.0 }, { 64, 3.0, 1.0 } });
        b.key ('A', cmd);
        b.drag (b.ed->getRuler(), { rulerAt (4.0, 5.0f), rulerAt (7.0, 5.0f) }); is ("the end marker: twice as long", b.text(), "60 1+2, 62 3+2, 64 5+2"); undo();
        b.key ('A', cmd); b.drag (b.ed->getRuler(), { rulerAt (1.0, 5.0f), rulerAt (7.0, 5.0f) }); is ("the start marker past the end: back to front", b.text(), "64 4+1, 62 5+1, 60 6+1"); undo();
        b.key ('A', cmd); b.drag (b.ed->getRuler(), { rulerAt (2.5, 5.0f), rulerAt (3.25, 5.0f) }, opt); is ("Opt between them: one side longer, the other shorter", b.text(), "60 1+1.5, 62 2.5+1, 64 3.5+0.5"); undo();
        s.clearSelection(); s.timeSel = juce::Range<double> (1.0, 3.0); s.changed(); b.pump();
        b.drag (b.ed->getRuler(), { rulerAt (3.0, 5.0f), rulerAt (2.0, 5.0f) }); is ("time selected has markers as well", b.text() + " | " + b.num (s.timeSel ? s.timeSel->getEnd() : -1.0) + " " + juce::String (s.selected.size()), "60 1+0.5, 62 1.5+0.5, 64 3+1 | 2 0"); undo();
        s.timeSel.reset();
        {
            auto& o = b.ed->getOverview();
            check (o.isVisible(), "MIDI editor: the whole clip in a strip");
            s.pxPerBeat = 240.0; s.viewStart = 0.0; s.changed(); b.pump();
            const float x = (o.xOf (o.inView().getStart()) + o.xOf (o.inView().getEnd())) * 0.5f, each = o.xOf (1.0) - o.xOf (0.0);
            b.drag (o, { { x, 9.0f }, { x + each * 4.0f, 9.0f } }); check (std::abs (s.viewStart - 4.0) < 0.05 && std::abs (s.pxPerBeat - 240.0) < 1.0, "MIDI editor: its window dragged scrolls (" + b.num (s.viewStart) + ")");
            const float end = o.xOf (o.inView().getEnd()); const double was = s.viewWidth / s.pxPerBeat;
            b.drag (o, { { end, 9.0f }, { end + each * 2.0f, 9.0f } }); check (std::abs (s.viewStart - 4.0) < 0.1 && std::abs (s.viewWidth / s.pxPerBeat - was - 2.0) < 0.1, "MIDI editor: its edge shows more");
        }
        fresh (0.0, 32.0); b.view();

        // ---- each note's own bend, slide and pressure (16.1 to 16.10, 18.4, 18.5)
        {
            namespace ex = tonkori::expression;
            using K = ex::Kind;
            fresh (0.0, 8.0); b.clip->setMPEMode (false);
            b.notes ({ { 60, 1.0, 2.0 }, { 64, 1.0, 2.0 }, { 67, 4.0, 1.0 } });
            auto lineText = [&] (te::MidiNote& n, K k) { juce::StringArray v; for (auto& p : ex::read (n, k)) v.add (b.num (std::round (p.beat * 100.0) / 100.0) + " " + b.num (std::round (p.value * 100.0f) / 100.0)); return v.joinIntoString (", "); };
            b.ed->showInLane (true, me::EditorState::laneBend); b.pump();
            auto& own = b.ed->getOwnLane();
            check (own.isVisible() && ! b.ed->getLane().isVisible() && own.getBounds() == b.ed->getLane().getBounds(), "MIDI editor: Note bend has a lane of its own");
            auto spot = [&] (te::MidiNote& n, double beat, float value) { return juce::Point<float> ((float) ((s.beatOf (n) + beat - s.viewStart) * s.pxPerBeat), own.yOf (value)); };
            s.selectOnly (b.at (0)); b.pump();
            b.drag (own, { spot (*b.at (0), 1.0, 0.0f), spot (*b.at (0), 1.0, 1.0f) }); is ("a press on the line puts a point there, and the drag moves it", lineText (*b.at (0), K::bend), "0 0, 1 1");
            check (std::abs (*tonkori::mpe::valueAt (*b.at (0), te::IDs::PITCHBEND, 0.5) - 0.5f) < 0.03f && tonkori::mpe::bendPoints (*b.at (0)).size() > 20, "MIDI editor: between two points it plays the whole way (" + juce::String ((int) tonkori::mpe::bendPoints (*b.at (0)).size()) + " steps)");
            check (! ex::has (*b.at (1), K::bend), "MIDI editor: and only the selected note's");
            undo(); is ("one step of Undo", lineText (*b.at (0), K::bend), ""); b.edit->getUndoManager().redo(); b.pump(); is ("and Redo", lineText (*b.at (0), K::bend), "0 0, 1 1");
            b.drag (own, { spot (*b.at (0), 1.0, 1.0f), spot (*b.at (0), 1.4, 1.7f) }, cmd); is ("with Cmd, on the grid and on whole semitones", lineText (*b.at (0), K::bend), "0 0, 1.5 2");
            b.drag (own, { spot (*b.at (0), 0.75, 1.0f), spot (*b.at (0), 0.75, 1.0f).translated (0.0f, 35.0f) }, opt);
            { const auto l = ex::read (*b.at (0), K::bend); check (l.size() == 2 && l.front().curve > 0.4f && ex::valueAt (l, 0.75, K::bend) < 0.6f, "MIDI editor: Opt on the line bends the way (" + juce::String (ex::valueAt (l, 0.75, K::bend), 2) + " in the middle)"); }
            b.shot ("note-bend");
            b.drag (own, { spot (*b.at (0), 1.5, 2.0f), spot (*b.at (0), 1.5, 2.0f).translated (0.0f, 60.0f) }, opt); is ("Opt on a point: the whole line smaller", lineText (*b.at (0), K::bend), "0 0, 1.5 1");
            b.drag (own, { spot (*b.at (0), 1.5, 1.0f) }); is ("a click on a point takes it out", lineText (*b.at (0), K::bend), "");
            s.selectOnly (b.at (0)); { const auto p = own.said (1.25f); is ("said in semitones", p, "+1.25"); }

            b.ed->showInLane (true, me::EditorState::lanePressure); b.pump();
            s.tool = me::Tool::draw; s.selected = { b.at (0), b.at (1) };
            s.gridIndex = 2;                                                                       // a beat
            b.drag (own, { spot (*b.at (0), 0.1, 0.25f), spot (*b.at (0), 1.9, 0.75f) });
            check (std::abs (*tonkori::mpe::valueAt (*b.at (0), te::IDs::PRESSURE, 0.5) - *tonkori::mpe::valueAt (*b.at (1), te::IDs::PRESSURE, 0.5)) < 1.0e-6f && *tonkori::mpe::valueAt (*b.at (0), te::IDs::PRESSURE, 0.5) < *tonkori::mpe::valueAt (*b.at (0), te::IDs::PRESSURE, 1.5) - 0.2f,
                   "MIDI editor, Draw: level steps on the grid, in both notes there (" + lineText (*b.at (0), K::pressure) + ")");
            s.tool = me::Tool::select; s.gridIndex = 4;

            // moved, copied, split, stretched: it goes along
            b.notes ({ { 60, 1.0, 2.0 } });
            ex::write (*b.at (0), K::slide, { { 0.0, 0.2f }, { 1.0, 0.8f }, { 2.0, 0.2f } }, nullptr);
            b.key ('A', cmd); b.key (KP::rightKey); is ("moved", lineText (*b.at (0), K::slide), "0 0.2, 1 0.8, 2 0.2"); undo();
            press ("notes.double"); is ("stretched to twice as long", lineText (*b.at (0), K::slide), "0 0.2, 2 0.8, 4 0.2"); undo();
            b.key ('A', cmd); b.drag (b.ed->getRuler(), { rulerAt (3.0, 5.0f), rulerAt (3.0, 5.0f) }); 
            s.clearSelection(); b.key ('E'); b.click (2.02, 60); b.key ('E');
            is ("split: each half its own part", lineText (*b.at (0), K::slide) + " | " + lineText (*b.at (1), K::slide), "0 0.2, 1 0.8 | 0 0.8, 1 0.2"); undo();
            // played in: hundreds of steps, read as few points
            {
                auto* n = b.at (0); ex::write (*n, K::slide, {}, nullptr);
                for (int i = 0; i <= 200; ++i) te::MidiExpression::createAndAddExpressionToNote (n->state, te::IDs::PITCHBEND, te::BeatPosition::fromBeats (i * 0.01), (float) (i < 100 ? i * 0.02 : 2.0), nullptr);
                const auto l = ex::read (*n, K::bend); check (l.size() == 3 && std::abs (l[1].beat - 1.0) < 0.05, "MIDI editor: a bend played in is read as the few points it needs (" + lineText (*n, K::bend) + ", of 201)");
            }

            // the tools
            b.notes ({ { 60, 0.0, 1.0 }, { 67, 1.0, 1.0 }, { 64, 2.0, 1.0 } });
            panel.showTool ("Glide"); panel.setParam (0, 50); is ("Glide: each note to the next one's pitch", lineText (*b.at (0), K::bend) + " | " + lineText (*b.at (1), K::bend) + " | " + lineText (*b.at (2), K::bend), "0 0, 0.5 0, 1 7 | 0 0, 0.5 0, 1 -3 | ");
            check (b.clip->getMPEMode(), "MIDI editor: and the clip plays as MPE");
            undo();
            panel.showTool ("Wave"); panel.setParam (5, 0); panel.setParam (3, 50);
            { float hi = 0, lo = 0; for (auto& [beat, v] : tonkori::mpe::bendPoints (*b.at (0))) { hi = juce::jmax (hi, v); lo = juce::jmin (lo, v); } check (std::abs (hi - 1.0f) < 0.05f && std::abs (lo + 1.0f) < 0.05f, "MIDI editor, Wave: a vibrato of a semitone each way (" + juce::String (lo, 2) + " to " + juce::String (hi, 2) + ")"); }
            panel.setParam (5, 100); { const auto p = tonkori::mpe::bendPoints (*b.at (0)); float early = 0, late = 0; for (auto& [beat, v] : p) (beat < 0.3 ? early : late) = juce::jmax (beat < 0.3 ? early : late, std::abs (v)); check (early < late * 0.5f, "MIDI editor, Wave: it grows in"); }
            b.shot ("wave");
            undo(); panel.showTab (0);
            b.clip->setMPEMode (false);
            b.ed->showInLane (true, me::EditorState::laneVelocity); b.pump(); check (b.ed->getLane().isVisible() && ! own.isVisible(), "MIDI editor: back to the velocities");
            fresh (0.0, 32.0); b.view();
        }

        // ---- Preview (1.6)
        me::EditorState::preview = false;
        s.auditionUntil.fill (0.0); s.audition (60);
        check (s.auditionUntil[60] > 0.0, "MIDI editor, with Preview off a key still goes down");
        me::EditorState::preview = true;

        // ---- several clips open together (21.2, 21.4 to 21.9)
        {
            fresh (0.0, 8.0);
            auto* track = te::getAudioTracks (*b.edit).getFirst();
            auto two = track->insertMIDIClip ("Second", { te::TimePosition::fromSeconds (4.0), te::TimePosition::fromSeconds (8.0) }, nullptr);
            auto& seq2 = two->getSequence();
            auto put2 = [&] (int p, double at, double len) { return seq2.addNote (p, te::BeatPosition::fromBeats (at), te::BeatDuration::fromBeats (len), 80, 0, nullptr); };
            auto text2 = [&] { juce::StringArray v; for (auto* n : mt::allNotes (*two)) v.add (juce::String (n->getNoteNumber()) + " " + b.num (mt::start (n)) + "+" + b.num (mt::length (n))); return v.joinIntoString (", "); };
            b.notes ({ { 60, 1.0, 0.5 } });
            put2 (72, 1.0, 0.5); put2 (74, 2.0, 0.5);
            b.ed->addClips ({ two.get() }); b.ed->setSize (1240, 680); b.view(); s.topPitch = 80; s.changed(); b.pump();
            check (b.ed->getClipBars().isVisible() && b.ed->getClipBars().getHeight() == me::ClipBars::rowHeight + 2, "MIDI editor, two clips open: a row of bars over the ruler");
            b.key ('A', cmd); check (s.selected.size() == 3, "MIDI editor, Cmd A: the notes of both");
            b.key (KP::rightKey); is ("Right moves them all", b.text() + " | " + text2(), "60 1.25+0.5 | 72 1.25+0.5, 74 2.25+0.5");
            b.key (KP::upKey); is ("Up too", b.text() + " | " + text2(), "61 1.25+0.5 | 73 1.25+0.5, 75 2.25+0.5");
            undo(); undo(); is ("each a step of Undo", b.text() + " | " + text2(), "60 1+0.5 | 72 1+0.5, 74 2+0.5");
            check (s.selected.size() == 3 && s.clip.get() == b.clip.get(), "MIDI editor: the same notes selected, the same clip in front");
            b.drag (grid, { b.place (1.2, 60), b.place (1.7, 62) }); is ("a drag of one takes those of the other clip along", b.text() + " | " + text2(), "62 1.5+0.5 | 74 1.5+0.5, 76 2.5+0.5");
            undo();
            b.key ('A', cmd); b.shot ("two-clips");
            b.drag (grid, { b.place (0.5, 78), b.place (10.5, 71) }); is ("a marquee over both", juce::String (s.selected.size()), "2");
            s.clearSelection(); b.key ('Q'); 
            press ("notes.half"); is ("a button of the panel, none selected: both clips", b.text() + " | " + text2(), "60 1+0.25 | 72 1+0.25, 74 1.5+0.25");
            undo();
            b.click (9.2, 72); check (s.clip.get() == two.get() && s.selected.size() == 1, "MIDI editor: a click on a note of the other clip brings it to the front");
            is ("its scale and name with it", s.clip->getName(), "Second");
            auto& bars = b.ed->getClipBars();
            { const auto at = bars.barOf (*b.clip).getCentre(); b.drag (bars, { at }); check (s.clip.get() == b.clip.get(), "MIDI editor: a click on its bar brings a clip to the front"); }
            // copied across: each note to the clip it falls in
            s.selected = { b.at (0) }; s.changed(); b.key ('C', cmd);
            b.cursor = 5.5; b.key ('V', cmd); is ("pasted at a place in the other clip, it goes into that one", b.text() + " | " + text2(), "60 1+0.5 | 72 1+0.5, 74 2+0.5, 60 3+0.5");
            undo();
            b.key ('B'); b.drag (grid, { b.place (7.6, 65), b.place (8.4, 65) }); b.key ('B'); is ("drawn over the end of one into the other", b.text() + " | " + text2(), "60 1+0.5, 65 7.5+0.25, 65 7.75+0.25 | 65 0+0.25, 65 0.25+0.25, 72 1+0.5, 74 2+0.5");
            undo();
            s.fold = true; s.changed(); check (s.rows().size() == 3, "MIDI editor, Fold: the pitches of both"); s.fold = false; s.changed(); b.pump();
            b.key ('N'); check (s.focus, "MIDI editor, N: Focus");
            b.key ('A', cmd); is ("with Focus on, only the clip in front", juce::String (s.selected.size()), "1");
            b.key (KP::upKey); is ("and only it changes", b.text() + " | " + text2(), "61 1+0.5 | 72 1+0.5, 74 2+0.5");
            undo(); b.key ('N');
            // a note of the other clip taken away while selected: nothing is left holding it
            b.key ('A', cmd); seq2.removeNote (*seq2.getNotes()[0], nullptr); b.pump(); check (s.selected.size() == 2, "MIDI editor: a note gone from the other clip is gone from the selection");
        }
    }
}

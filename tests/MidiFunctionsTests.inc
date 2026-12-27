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
        auto press = [&] (const juce::String& id) { if (auto* k = dynamic_cast<juce::Button*> (find (id)); k != nullptr && k->isEnabled()) { k->onClick(); b.pump(); return true; } return false; };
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

        // ---- Preview (1.6)
        me::EditorState::preview = false;
        s.auditionUntil.fill (0.0); s.audition (60);
        check (s.auditionUntil[60] > 0.0, "MIDI editor, with Preview off a key still goes down");
        me::EditorState::preview = true;
    }
}

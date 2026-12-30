// Included by EngineSelfTest.cpp, after MidiFunctionsTests.inc (whose bench it drives). Group 248: the MIDI editor's
// grid, Quantise and Humanise, and the menu of a right-click on the notes.
//
// The owner, 30 Dec 2026: "Audit and fix whatever bugs or faults in the midi editor. Have a quantize and grid choices
// (1/4, 1/8, 1/16, 1/32, 1/64 etc...) like Ableton. Have the quantize/humanize on the right click as well."
//
// The first part is what the audit found, each fault as it was met (every check of it failed on the editor as it was).
// The second is what was asked for, driven as a hand drives it: a right-click, an item chosen, a button, a key.

namespace midigridtest
{
    namespace me = tonkori::midiedit;
    namespace mt = tonkori::midi;
    using Bench = midifunctionstest::Bench;
    using midifunctionstest::cmd;
    using midifunctionstest::shift;

    /** A right-click at a place of a view: the menu it would show. */
    inline std::optional<tonkori::ui::ShownMenu> rightClick (juce::Component& c, juce::Point<float> at)
    {
        std::optional<tonkori::ui::ShownMenu> got;
        const auto was = std::exchange (tonkori::ui::contextMenuHook(), [&got] (tonkori::ui::ShownMenu& m) { got = m; });
        c.mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier), 1.0f, 0, 0, 0, 0,
                       &c, &c, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false });
        tonkori::ui::contextMenuHook() = was;
        return got;
    }
    /** A click on a button of the editor: the menu it would show, if it shows one. */
    inline std::optional<tonkori::ui::ShownMenu> menuOf (juce::Button& b)
    {
        std::optional<tonkori::ui::ShownMenu> got;
        const auto was = std::exchange (tonkori::ui::contextMenuHook(), [&got] (tonkori::ui::ShownMenu& m) { got = m; });
        if (b.onClick) b.onClick();
        tonkori::ui::contextMenuHook() = was;
        return got;
    }
    inline bool has (const std::optional<tonkori::ui::ShownMenu>& m, juce::StringArray path) { return m.has_value() && tonkori::ui::findItem (m->menu, path) != nullptr; }
    inline bool ticked (const std::optional<tonkori::ui::ShownMenu>& m, juce::StringArray path)
    {
        if (! m.has_value()) return false;
        auto* item = tonkori::ui::findItem (m->menu, path);
        return item != nullptr && item->isTicked;
    }
    inline bool pick (const std::optional<tonkori::ui::ShownMenu>& m, juce::StringArray path)
    {
        const bool done = m.has_value() && tonkori::ui::choose (*m, path);
        Bench::pump (2);
        return done;
    }
    template <typename C> C* child (juce::Component& parent, const juce::String& id) { return dynamic_cast<C*> (parent.findChildWithID (id)); }
    inline juce::TextButton* buttonNamed (juce::Component& parent, const juce::String& text)
    {
        for (auto* c : parent.getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == text) return b;
        return nullptr;
    }
    /** The same colour, to a step or two of each of its parts (a screen's own drawing may round them). */
    inline bool sameColour (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) <= 3 && std::abs (a.getGreen() - b.getGreen()) <= 3 && std::abs (a.getBlue() - b.getBlue()) <= 3;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        Bench b (engine, dir);
        auto& ed = *b.ed;
        auto& s = ed.getState();
        auto& grid = ed.getGrid();
        auto quantiseAsNew = [&] { s.quantise.gridIndex = -1; s.quantise.starts = true; s.quantise.ends = false; s.quantise.amount = 1.0; s.quantise.swing = 0.0; };
        quantiseAsNew();
        ed.setSize (1600, 680);
        Bench::pump (10);

        //==============================================================================
        // What the audit found

        // 1. Quantise by the starts changed the length of a short note: to a quarter of the grid (a 1/64 hat quantised to 1/4
        //    came out a 1/16 long)
        b.notes ({ { 60, 0.07, 0.0625 }, { 62, 1.1, 0.125 } });
        s.gridIndex = 2;                                            // 1/4
        b.key ('q');
        check (b.text() == "60 0+0.0625, 62 1+0.125", "MIDI editor, Quantise to 1/4: a 1/64 and a 1/32 note go to the line and stay as long as they were (" + b.text() + ")");

        // 2. Two notes of one pitch quantised onto one line stayed there, one on the other: heard as one, cut off by the
        //    first to end, and the second out of reach under the first
        b.notes ({ { 60, 0.96, 0.5 }, { 60, 1.06, 0.5 }, { 64, 2.2, 0.25 } });
        s.gridIndex = 2;
        b.key ('q');
        check (b.text() == "60 1+0.5, 64 2+0.25", "MIDI editor, Quantise: two notes of a pitch that land on one line leave one note there (" + b.text() + ")");
        b.key ('z', cmd);
        check (b.clip->getSequence().getNumNotes() == 3 && b.text() == "60 0.96+0.5, 60 1.06+0.5, 64 2.2+0.25", "MIDI editor, and one Undo brings both back as they were (" + b.text() + ")");
        b.notes ({ { 60, 0.1, 1.3 }, { 60, 1.2, 0.5 } });
        s.gridIndex = 2;
        b.key ('q');
        check (b.text() == "60 0+1, 60 1+0.5", "MIDI editor, Quantise: a note moved into the next one of its pitch ends where that begins (" + b.text() + ")");
        b.notes ({ { 60, 0.9, 0.5 }, { 60, 1.0, 0.5 }, { 60, 3.0, 0.5 } });
        s.gridIndex = 2;
        s.selected = { b.at (0) };
        b.key ('q');
        check (b.text() == "60 1+0.5, 60 3+0.5", "MIDI editor, Quantise of one selected note: put onto another of its pitch, it wins, as a note dragged there does (" + b.text() + ")");

        // 3. Quantise by the ends: a note whose end came near its start was made a whole grid step long, its end off the grid
        {
            b.notes ({ { 60, 0.9, 0.2 }, { 62, 2.0, 0.3 } });
            mt::QuantiseOptions o; o.grid = 1.0; o.starts = false; o.ends = true;
            mt::quantise (*b.clip, {}, o);
            check (b.text() == "60 0.9+0.1, 62 2+1", "MIDI editor, Quantise by the ends: an end goes to its line; one that would land on its start goes to the next line (" + b.text() + ")");
        }

        // 4. The grid's "1 bar" was four beats in any metre: in 3/4 its lines stood off the bars, and notes went to them
        {
            auto ts = b.edit->tempoSequence.getTimeSig (0);
            ts->setStringTimeSig ("3/4");
            Bench::pump (5);
            b.notes ({});
            s.gridIndex = 0;
            check (std::abs (s.grid() - 3.0) < 1.0e-9, "MIDI editor, in 3/4 the grid's 1 bar is three beats (" + b.num (s.grid()) + ")");
            b.click (3.4, 60, cmd);                                 // Cmd-click draws a note, at the line before
            check (b.at (0) != nullptr && std::abs (mt::start (b.at (0)) - 3.0) < 1.0e-9, "MIDI editor, and a note drawn in the second bar begins at that bar (" + b.text() + ")");
            b.notes ({ { 60, 5.6, 0.5 } });
            s.gridIndex = 4; s.quantise.gridIndex = 0;              // Quantise to 1 bar
            b.key ('q');
            check (b.text() == "60 6+0.5", "MIDI editor, in 3/4 Quantise to 1 bar puts a note on the nearest bar (" + b.text() + ")");
            pick (rightClick (grid, b.place (20.3, 72)), { "Length", "Fixed 1 bar" });
            check (b.text() == "60 6+3", "MIDI editor, and Length > Fixed 1 bar makes it three beats long (" + b.text() + ")");
            quantiseAsNew();
            ts->setStringTimeSig ("4/4");
            Bench::pump (5);
        }

        // 5. Zoomed out, the rows had no line at all, not a bar's (a clip of 16 bars opens so with the grid at 1/16); and the
        //    drum grid drew every line of the grid, a grey wash
        {
            b.notes ({ { 60, 0.0, 1.0 } });
            auto lineAt = [&] (juce::Component& view, double beat, int y)
            {
                const auto im = view.createComponentSnapshot (view.getLocalBounds(), true, 1.0f);
                const int x = (int) ((beat - s.viewStart) * s.pxPerBeat);
                return im.getPixelAt (x, y) != im.getPixelAt (x + 3, y);
            };
            s.gridIndex = 4; s.pxPerBeat = 15.0; s.viewStart = 0.0; s.changed(); Bench::pump (5);
            const int low = grid.getHeight() - 8;
            check (lineAt (grid, 4.0, low) && lineAt (grid, 8.0, low) && lineAt (grid, 12.0, low), "MIDI editor, 15 pixels a beat and the grid at 1/16: the bars' lines are drawn");
            check (std::abs (s.grid() - 0.25) < 1.0e-9, "MIDI editor, and the grid is still 1/16 for what snaps (" + b.num (s.grid()) + ")");
            s.pxPerBeat = 4.0; s.changed(); Bench::pump (5);
            check (lineAt (grid, 8.0, low) && lineAt (grid, 16.0, low), "MIDI editor, as far out as it zooms: a line every bar or two");
            ed.showView (me::View::drums); Bench::pump (20);
            juce::Component* drums = nullptr;
            for (auto* c : ed.getChildren()) if (dynamic_cast<me::DrumGrid*> (c) != nullptr) drums = c;
            if (drums != nullptr)
            {
                s.gridIndex = 6; s.changed(); Bench::pump (5);      // 1/64, a quarter of a pixel apart
                const auto im = drums->createComponentSnapshot (drums->getLocalBounds(), true, 1.0f);
                int floor = 0, places = 0;
                for (int bar = 1; bar <= 6; ++bar)
                    for (int row = 0; row < 2; ++row, ++places)
                    {
                        const auto c = im.getPixelAt ((int) ((double) bar * 4.0 * s.pxPerBeat) + 8, row * (int) me::drumRowH + 2);
                        floor += sameColour (c, tonkori::ui::colours::lane) || sameColour (c, tonkori::ui::colours::laneAlt);
                    }
                check (floor == places, "MIDI editor, the drum grid zoomed out with the grid at 1/64: between the bars the rows show, not a wash of lines (" + juce::String (floor) + " of " + juce::String (places) + " places)");
            }
            else check (false, "MIDI editor: no drum grid");
            ed.showView (me::View::piano); Bench::pump (20);
            b.view();
        }

        // 6. A narrow editor cut its toolbar off: in its own window as it opens (1240 wide) the lane's box was three pixels
        //    wide; at 1100 MIDI Tools was gone, and Fold and Ghosts with it
        for (int w : { 1600, 1400, 1240, 1100, 960, 800, 660 })
        {
            ed.setSize (w, 680);
            Bench::pump (5);
            juce::StringArray squeezed;
            int shown = 0;
            for (auto* c : ed.getChildren())
            {
                if (! c->isVisible() || c->getBottom() > 36 || c->getHeight() == 0) continue;
                auto* tb = dynamic_cast<juce::TextButton*> (c);
                auto* cb = dynamic_cast<juce::ComboBox*> (c);
                if (tb == nullptr && cb == nullptr) continue;
                ++shown;
                if (c->getWidth() < (cb != nullptr ? 50 : 24) || c->getX() < 0 || c->getRight() > w) squeezed.add ((tb != nullptr ? tb->getButtonText() : cb->getText()) + " " + juce::String (c->getWidth()));
            }
            check (squeezed.isEmpty() && shown >= 9, "MIDI editor, " + juce::String (w) + " wide: every control its toolbar shows has its width (" + juce::String (shown) + " shown"
                                                      + (squeezed.isEmpty() ? juce::String() : "; squeezed: " + squeezed.joinIntoString (", ")) + ")");
            auto* tools = buttonNamed (ed, "MIDI Tools");
            auto* more = child<juce::TextButton> (ed, "midi.more");
            const bool toolsShown = tools != nullptr && tools->isVisible() && tools->getWidth() >= 80;
            const auto under = more != nullptr && more->isVisible() ? menuOf (*more) : std::optional<tonkori::ui::ShownMenu>();
            check (toolsShown || has (under, { "MIDI Tools", "Quantise" }), "MIDI editor, " + juce::String (w) + " wide: MIDI Tools is there, on the toolbar or under the button at its end");
            if (w == 1100)
                check (under.has_value() && under->surface == "midi.more" && has (under, { "Ghosts" }) && has (under, { "Key" }) && has (under, { "The lane shows", "Chance" }),
                       "MIDI editor, 1100 wide: what the toolbar has no room for is under the button at its end (Ghosts, the key, what the lane shows)");
            if (w == 1100 && under.has_value())
            {
                const bool was = s.ghosts;
                pick (under, { "Ghosts" });
                check (s.ghosts != was, "MIDI editor, and chosen there, Ghosts goes off as its button does");
                s.ghosts = was;
                pick (under, { "The lane shows", "Chance" });
                check (s.lane == me::EditorState::laneChance, "MIDI editor, and the lane shows what is chosen there");
                ed.showInLane (true, me::EditorState::laneVelocity);
            }
            if (w == 1400)
                check ((more == nullptr || ! more->isVisible()) && buttonNamed (ed, "Ghosts") != nullptr && buttonNamed (ed, "Ghosts")->isVisible() && buttonNamed (ed, "Fold")->isVisible(),
                       "MIDI editor, as wide as the app's window opens (1400): nothing is under the button, and Ghosts and Fold are on the toolbar");
        }
        ed.setSize (1600, 680);
        Bench::pump (5);
        b.view();

        // 7. Cmd 3 from 1/32 gave 1/16 triplets, wider than what it came from, and Cmd 3 again 1/16: the value was lost.
        //    Nothing was wider than 1 bar
        s.gridIndex = 5; s.changed();
        b.key ('3', cmd);
        const auto third = s.gridName();
        b.key ('3', cmd);
        check (third == "1/32 triplet" && s.gridName() == "1/32", "MIDI editor, Cmd 3 from 1/32: 1/32 triplets, and again 1/32 (" + third + ", then " + s.gridName() + ")");
        s.gridIndex = 6; s.changed();
        b.key ('3', cmd);
        check (s.gridName() == "1/64 triplet", "MIDI editor, Cmd 3 from 1/64: 1/64 triplets (" + s.gridName() + ")");
        s.gridIndex = 0; s.changed();
        {
            juce::StringArray wider;
            for (int i = 0; i < 4; ++i) { b.key ('2', cmd); wider.add (s.gridName()); }
            check (wider.joinIntoString (", ") == "2 bars, 4 bars, 8 bars, 8 bars" && std::abs (s.grid() - 32.0) < 1.0e-9, "MIDI editor, Cmd 2 from 1 bar: 2, 4 and 8 bars (" + wider.joinIntoString (", ") + ")");
        }
        b.view();

        // 8. The grid went back to 1/16 with Snap on, and Quantise's settings to what they begin as, each time a clip was opened
        {
            s.gridIndex = 8; s.snap = true; s.changed();           // 1/8 triplet
            s.quantise.gridIndex = 3; s.quantise.amount = 0.5;
            {
                me::MidiEditor again (*b.clip, me::View::piano);
                check (again.getState().gridName() == "1/8 triplet", "MIDI editor, a clip opened again has the grid it was left with (" + again.getState().gridName() + ")");
                check (again.getState().quantise.gridIndex == 3 && std::abs (again.getState().quantise.amount - 0.5) < 1.0e-9, "MIDI editor, and Quantise its settings");
            }
            s.snap = false; s.changed();
            {
                me::MidiEditor again (*b.clip, me::View::piano);
                check (! again.getState().snap, "MIDI editor, and Snap off stays off");
            }
            auto other = te::getAudioTracks (*b.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (24.0) }, nullptr);
            {
                me::MidiEditor another (*other, me::View::piano);
                check (another.getState().gridName() == "1/16" && another.getState().snap, "MIDI editor, a clip never opened begins at 1/16 with Snap on (" + another.getState().gridName() + ")");
            }
            Bench::pump (500);                                      // (what making that clip set going has come to rest)
            b.edit->resetChangedStatus();
            s.gridIndex = 3; s.snap = true; s.changed();
            Bench::pump (500);
            check (! b.edit->hasChangedSinceSaved(), "MIDI editor, and a grid chosen is no change of the session: it is kept beside it, for as long as it is open");
            quantiseAsNew();
            b.view();
        }

        // 9. Humanise from the panel (Seed 1 to 99): the first note always went early, by all it could
        {
            int later = 0, earlier = 0;
            for (int seed = 1; seed <= 40; ++seed)
            {
                b.notes ({ { 60, 4.0, 0.5 } });
                mt::humanise (*b.clip, {}, 0.05, 0, seed);
                later += mt::start (b.at (0)) > 4.0 + 1.0e-9;
                earlier += mt::start (b.at (0)) < 4.0 - 1.0e-9;
            }
            check (later >= 10 && earlier >= 10, "MIDI editor, Humanise with Seed 1 to 40: the first note goes late about as often as early (" + juce::String (later) + " late, " + juce::String (earlier) + " early)");
        }

        // 10. A right-click on a drum hit did not choose it (the menu then worked on every note); the score had no menu
        {
            b.notes ({ { 36, 0.0, 0.25 }, { 38, 1.0, 0.25 } });
            ed.showView (me::View::drums); Bench::pump (20);
            juce::Component* drums = nullptr;
            for (auto* c : ed.getChildren()) if (dynamic_cast<me::DrumGrid*> (c) != nullptr) drums = c;
            const auto rows = me::drumRows (s);
            int row = 0;
            for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i] == 38) row = i;
            const auto onHit = drums != nullptr ? rightClick (*drums, { (float) (1.0 * s.pxPerBeat) + 4.0f, (float) row * me::drumRowH + 10.0f }) : std::optional<tonkori::ui::ShownMenu>();
            check (onHit.has_value() && b.chosen() == "38 1", "MIDI editor, a right-click on a drum hit: the menu is for that hit (selected: " + b.chosen() + ")");
            ed.showView (me::View::score); Bench::pump (20);
            juce::Component* score = nullptr;
            for (auto* c : ed.getChildren()) if (dynamic_cast<me::ScoreView*> (c) != nullptr) score = c;
            const auto onScore = score != nullptr ? rightClick (*score, { 300.0f, 200.0f }) : std::optional<tonkori::ui::ShownMenu>();
            check (onScore.has_value() && onScore->surface == "midi.notes" && has (onScore, { "Quantise" }), "MIDI editor, a right-click in the score opens the notes' menu");
            ed.showView (me::View::piano); Bench::pump (20);
            b.view();
        }

        // 11. A menu's item chosen after its editor had gone reached the editor that was no more
        {
            b.notes ({ { 60, 0.3, 0.5 } });
            auto late = std::make_unique<me::MidiEditor> (*b.clip, me::View::piano);
            late->setSize (1240, 680);
            late->getState().pxPerBeat = 60.0; late->getState().viewStart = 0.0; late->getState().rowH = 16.0f; late->getState().topPitch = 76; late->getState().changed();
            Bench::pump (5);
            const auto menu = rightClick (late->getGrid(), { 30.0f, late->getGrid().yOf (60) + 8.0f });
            const bool whole = has (menu, { "Length", "Fixed 1/4" });
            late.reset();
            Bench::pump (5);
            if (whole) pick (menu, { "Length", "Fixed 1/4" });
            check (whole && b.text() == "60 0.3+0.5", "MIDI editor, an item chosen from a menu whose editor has closed does nothing (" + b.text() + ")");
            b.view();
        }

        // 12. Notes could be put before the content's first beat, where the engine keeps none: a Cmd-click or a double-click
        //     left of it, a drum hit there, a Draw drag before a clip that begins later. Moved afterwards, such a note leapt
        //     to the first beat
        {
            b.notes ({});
            s.viewStart = -2.0; s.changed(); Bench::pump (5);
            b.click (-1.3, 60, cmd);
            check (b.clip->getSequence().getNumNotes() == 0, "MIDI editor, a Cmd-click before the session's first beat draws no note (" + b.text() + ")");
            grid.mouseDoubleClick (b.event (grid, b.place (-0.6, 62), b.place (-0.6, 62), false, 0, 2));
            Bench::pump (2);
            check (b.clip->getSequence().getNumNotes() == 0, "MIDI editor, nor does a double-click there (" + b.text() + ")");
            auto later = te::getAudioTracks (*b.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (40.0), te::TimePosition::fromSeconds (44.0) }, nullptr);     // from beat 80
            {
                me::MidiEditor e (*later, me::View::piano);
                e.setSize (1240, 680);
                auto& es = e.getState();
                es.pxPerBeat = 60.0; es.viewStart = 76.0; es.rowH = 16.0f; es.topPitch = 76; es.tool = me::Tool::draw; es.changed();
                Bench::pump (5);
                auto at = [&] (double beat) { return juce::Point<float> ((float) ((beat - es.viewStart) * es.pxPerBeat), e.getGrid().yOf (60) + 8.0f); };
                auto& g = e.getGrid();
                g.mouseDown (b.event (g, at (78.1), at (78.1), false, 0));
                for (int k = 1; k <= 8; ++k) g.mouseDrag (b.event (g, at (78.1 + 3.0 * k / 8.0), at (78.1), true, 0));
                g.mouseUp (b.event (g, at (81.1), at (78.1), true, 0));
                Bench::pump (2);
                double first = 1.0e9;
                for (auto* n : later->getSequence().getNotes()) first = juce::jmin (first, mt::start (n));
                check (later->getSequence().getNumNotes() == 5 && std::abs (first) < 1.0e-9, "MIDI editor, Draw dragged from before a clip into it: notes from its first beat on, none before (" + juce::String (later->getSequence().getNumNotes()) + " notes, the first at " + b.num (first) + ")");
            }
            // 13. In the score the letters put their notes in at the start of the session: in a clip that begins later, far
            //     before it, where nothing shows them
            {
                later->getSequence().clear (nullptr);
                me::MidiEditor e (*later, me::View::score);
                e.setSize (1240, 680);
                Bench::pump (5);
                e.keyPressed (juce::KeyPress ('c', 0, 'c'));
                e.keyPressed (juce::KeyPress ('d', 0, 'd'));
                Bench::pump (2);
                juce::StringArray got;
                for (auto* n : later->getSequence().getNotes()) got.add (juce::String (n->getNoteNumber() % 12) + " at " + b.num (mt::start (n)));
                check (got.joinIntoString (", ") == "0 at 0, 2 at 1", "MIDI editor, the score of a clip that begins at bar 21: C and D typed go in at its first beat and the one after (" + got.joinIntoString (", ") + ")");
            }
            later->removeFromParent();
            b.view();
        }

        // 14. Several clips open, and another brought to the front: the clip that had been in front was no longer listened
        //     to, so a note taken out of it (an Undo, say) stayed among the selected ones, and the keys read it. And the one
        //     brought to the front kept the editor as its listener after the editor had closed: the next change of that
        //     clip, a move in the arrangement, reached an editor that was no more
        {
            Bench two (engine, dir);
            two.notes ({ { 60, 0.0, 0.5 }, { 62, 1.0, 0.5 } });
            auto second = te::getAudioTracks (*two.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (30.0), te::TimePosition::fromSeconds (34.0) }, nullptr);
            second->getSequence().addNote (64, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (0.5), 80, 0, nullptr);
            two.ed->addClips ({ second.get() });
            auto& ts = two.ed->getState();
            ts.setForeground (*second);
            Bench::pump (5);
            ts.selectAll();
            auto* gone = two.clip->getSequence().getNotes().getFirst();                // (compared, never read once it is out)
            const int removals = ts.removals;
            two.clip->getSequence().removeNote (*gone, nullptr);
            const bool let = ts.selected.count (gone) == 0;
            check (let && ts.removals > removals, "MIDI editor, two clips open and the second brought to the front: a note taken out of the first is at once no longer among the selected");
            if (let) two.ed->getKeys().mouseDoubleClick (two.event (two.ed->getKeys(), { 10.0f, 10.0f }, { 10.0f, 10.0f }, false, 0, 2));        // (it reads the selected notes)
            const bool closing = juce::SystemStats::getEnvironmentVariable ("TONKORI_MIDI_NO_CLOSE", {}).isEmpty();
            if (closing)
            {
                two.ed.reset();                                                         // the editor closes
                Bench::pump (5);
                second->getSequence().addNote (67, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (0.5), 80, 0, nullptr);
                second->setStart (te::TimePosition::fromSeconds (31.0), false, true);
                Bench::pump (5);
            }
            check (closing && second->getSequence().getNumNotes() == 2, "MIDI editor, that clip changed after the editor has closed: nothing of it reaches the editor that is no more");
        }

        // 15. The clip leaves the session while the editor has it open: deleted in the arrangement, its track deleted, or
        //     its making undone. The editor stayed open on it, and what was drawn there went into a clip that plays nowhere.
        //     With the making undone the engine has no note list left for the clip and hands out one it shares between all
        //     such clips: notes drawn went into that, and one deleted there stayed among the selected (random driving found it)
        {
            // a click where a hand would click: on what the editor lets the mouse reach there
            auto reached = [] (me::MidiEditor& e) -> juce::Component* { return e.getComponentAt (e.getLocalArea (&e.getGrid(), e.getGrid().getLocalBounds()).getCentre()); };
            auto clickIn = [&] (Bench& b, me::MidiEditor& e)
            {
                auto* c = reached (e);
                if (c == nullptr) return;
                const auto p = c->getLocalPoint (&e, e.getLocalArea (&e.getGrid(), e.getGrid().getLocalBounds()).getCentre()).toFloat();
                c->mouseDown (b.event (*c, p, p, false, 0));
                c->mouseUp (b.event (*c, p, p, false, 0));
                Bench::pump (2);
            };
            auto inSession = [] (te::MidiClip& c) { return c.state.getRoot() == c.edit.state; };
            auto dockOn = [] (juce::Component& host, me::ClipDock& dock, te::MidiClip& c)
            {
                host.setSize (1400, 900);
                host.addChildComponent (dock);
                dock.setBounds (0, 480, 1400, 420);
                dock.setEditor (std::make_unique<me::MidiEditor> (c, me::View::piano));
                dock.setVisible (true);
                Bench::pump (5);
            };

            // the clip deleted
            {
                Bench b (engine, dir);
                b.notes ({ { 60, 0.0, 0.5 } });
                b.ed->setSize (1240, 680);
                b.ed->getState().tool = me::Tool::draw; b.ed->getState().changed();
                juce::Component host; me::ClipDock dock;
                dockOn (host, dock, *b.clip);
                auto& um = b.edit->getUndoManager();
                um.beginNewTransaction ("Delete clip");
                b.clip->removeFromParent();
                Bench::pump (30);
                check (! inSession (*b.clip) && ! dock.isVisible() && dock.getEditor() == nullptr, "MIDI editor in its dock, its clip deleted from the session: the dock closes (it stayed open on a clip that was no longer there)");
                // (an editor nothing closes: this bench's own)
                clickIn (b, *b.ed);
                const bool noKey = ! b.ed->keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0));
                Bench::pump (2);
                check (b.clip->getSequence().getNumNotes() == 1 && noKey && b.ed->getState().selected.empty(), "MIDI editor, its clip deleted from the session: a click with Draw makes no note in it and Cmd A selects none (" + juce::String (b.clip->getSequence().getNumNotes()) + " notes, " + juce::String ((int) b.ed->getState().selected.size()) + " selected)");
                um.undo();
                Bench::pump (30);
                clickIn (b, *b.ed);
                check (inSession (*b.clip) && b.clip->getSequence().getNumNotes() == 2, "MIDI editor, the deleting undone with the editor still there: it works on the clip again (" + juce::String (b.clip->getSequence().getNumNotes()) + " notes after a click with Draw)");
            }

            // its track deleted
            {
                Bench b (engine, dir);
                b.notes ({ { 60, 0.0, 0.5 } });
                juce::Component host; me::ClipDock dock;
                dockOn (host, dock, *b.clip);
                b.ed.reset();
                b.edit->deleteTrack (te::getAudioTracks (*b.edit).getFirst());
                Bench::pump (30);
                check (! inSession (*b.clip) && ! dock.isVisible() && dock.getEditor() == nullptr, "MIDI editor in its dock, its clip's track deleted: the dock closes");
            }

            // its making undone
            {
                Bench b (engine, dir);
                b.notes ({ { 60, 0.0, 0.5 } });
                auto& um = b.edit->getUndoManager();
                um.beginNewTransaction ("New clip");
                auto made = te::getAudioTracks (*b.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (24.0) }, nullptr);
                um.beginNewTransaction ("Note");
                made->getSequence().addNote (64, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (0.5), 80, 0, &um);
                me::MidiEditor e (*made, me::View::piano);
                e.setVisible (true);
                e.setSize (1240, 680);
                e.getState().pxPerBeat = 60.0; e.getState().viewStart = 36.0; e.getState().rowH = 16.0f; e.getState().topPitch = 76;      // (the clip's beats 40 to 48 in the middle)
                e.getState().tool = me::Tool::draw; e.getState().changed();
                Bench::pump (5);
                for (int i = 0; i < 4 && inSession (*made); ++i) um.undo();
                Bench::pump (30);
                clickIn (b, e);
                auto& st = e.getState();
                if (reached (e) != nullptr) { st.selectAll(); e.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey, 0, 0)); Bench::pump (2); }         // (as the old editor let a hand do)
                bool stale = false;
                for (auto* n : st.selected) stale = stale || ! made->getSequence().getNotes().contains (n);
                const int drawn = made->getSequence().getNumNotes();
                if (! made->hasValidSequence()) made->getSequence().clear (nullptr);            // (the engine's shared list, as it was)
                check (! inSession (*made) && drawn == 0 && ! stale, "MIDI editor, the making of its clip undone: a click with Draw makes no note anywhere, and nothing that is gone stays selected (" + juce::String (drawn) + " drawn" + (stale ? ", one gone still selected" : "") + ")");
                for (int i = 0; i < 4 && ! (inSession (*made) && made->hasValidSequence() && made->getSequence().getNumNotes() == 1); ++i) um.redo();
                Bench::pump (30);
                clickIn (b, e);
                check (inSession (*made) && made->getSequence().getNumNotes() == 2, "MIDI editor, the making done again with the editor still there: it works on the clip again (" + juce::String (made->hasValidSequence() ? made->getSequence().getNumNotes() : -1) + " notes after a click with Draw)");
            }

            // two clips open: the one that leaves is let go, and the editor stays on the other
            {
                Bench b (engine, dir);
                b.notes ({ { 60, 0.0, 0.5 } });
                b.ed.reset();
                auto second = te::getAudioTracks (*b.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (30.0), te::TimePosition::fromSeconds (34.0) }, nullptr);
                auto third = te::getAudioTracks (*b.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (40.0), te::TimePosition::fromSeconds (44.0) }, nullptr);
                juce::Component host; me::ClipDock dock;
                dockOn (host, dock, *b.clip);
                dock.getEditor()->addClips ({ second.get(), third.get() });
                Bench::pump (5);
                third->removeFromParent();
                Bench::pump (30);
                auto* e = dock.getEditor();
                if (e != nullptr) { e->addClips ({ third.get() }); Bench::pump (5); }           // (and, out of the session, it is not opened again)
                const bool one = e != nullptr && dock.isVisible() && e->getState().clip.get() == b.clip.get() && e->getState().others.size() == 1 && e->getState().others.front().get() == second.get();
                check (one, "MIDI editor, three clips open and one not in front deleted: it leaves the editor, which stays open on the two, and it cannot be opened beside them again" + juce::String (e != nullptr ? " (" + juce::String ((int) e->getState().others.size()) + " beside the front)" : " (closed)"));
                b.clip->removeFromParent();
                Bench::pump (30);
                e = dock.getEditor();
                const bool other = e != nullptr && dock.isVisible() && e->getState().clip.get() == second.get() && e->getState().others.empty();
                check (other, "MIDI editor, two clips open and the one in front deleted: the other comes to the front, and the editor stays open" + juce::String (e == nullptr ? " (closed)" : e->getState().clip.get() == second.get() ? "" : " (the deleted one is still in front)"));
            }

            // moved to another track, it has not left
            {
                Bench b (engine, dir);
                b.notes ({ { 60, 0.0, 0.5 } });
                b.ed.reset();
                b.edit->ensureNumberOfAudioTracks (2);
                juce::Component host; me::ClipDock dock;
                dockOn (host, dock, *b.clip);
                dock.getEditor()->getState().tool = me::Tool::draw; dock.getEditor()->getState().changed();
                b.clip->moveTo (*te::getAudioTracks (*b.edit)[1]);
                Bench::pump (30);
                auto* e = dock.getEditor();
                if (e != nullptr) clickIn (b, *e);
                check (e != nullptr && dock.isVisible() && e->getClip() == b.clip.get() && b.clip->getSequence().getNumNotes() == 2, "MIDI editor in its dock, its clip moved to another track: the editor stays open and works on it" + juce::String (e == nullptr ? " (closed)" : ""));
            }
        }

        //==============================================================================
        // What was asked for

        // ---- the grid's values, and where they stand
        {
            auto beats = [&] (const juce::String& name) -> double
            {
                for (size_t i = 0; i < mt::grids().size(); ++i) if (name == mt::grids()[i].name) { s.gridIndex = (int) i; return s.grid(); }
                return -1.0;
            };
            juce::StringArray wrong;
            for (auto [name, want] : std::vector<std::pair<const char*, double>> { { "8 bars", 32.0 }, { "4 bars", 16.0 }, { "2 bars", 8.0 }, { "1 bar", 4.0 }, { "1/2", 2.0 }, { "1/4", 1.0 }, { "1/8", 0.5 },
                                                                                   { "1/16", 0.25 }, { "1/32", 0.125 }, { "1/64", 0.0625 }, { "1/2 triplet", 4.0 / 3.0 }, { "1/4 triplet", 2.0 / 3.0 },
                                                                                   { "1/8 triplet", 1.0 / 3.0 }, { "1/16 triplet", 1.0 / 6.0 }, { "1/32 triplet", 1.0 / 12.0 }, { "1/64 triplet", 1.0 / 24.0 },
                                                                                   { "1/2 dotted", 3.0 }, { "1/4 dotted", 1.5 }, { "1/8 dotted", 0.75 }, { "1/16 dotted", 0.375 }, { "1/32 dotted", 0.1875 } })
                if (std::abs (beats (name) - want) > 1.0e-9) wrong.add (name);
            check (wrong.isEmpty(), "MIDI editor, the grid's values: 8 bars to 1/64, with triplets and dotted values of 1/2 to 1/32" + (wrong.isEmpty() ? juce::String() : " (not right: " + wrong.joinIntoString (", ") + ")"));
            check (juce::String (mt::grids()[2].name) == "1/4" && juce::String (mt::grids()[4].name) == "1/16" && juce::String (mt::grids()[8].name) == "1/8 triplet" && juce::String (mt::grids()[12].name) == "1/16 dotted",
                   "MIDI editor, and the thirteen it had keep their numbers (the panel's tools and sessions' settings count by them)");
            b.view();
        }

        // ---- the right-click menu
        b.notes ({ { 60, 0.07, 0.5 }, { 62, 0.6, 0.5 }, { 64, 1.3, 0.5 }, { 65, 2.11, 0.5 } });
        auto onNote = [&] (int i) { return rightClick (grid, b.place (mt::start (b.at (i)) + 0.1, b.at (i)->getNoteNumber())); };
        auto onNothing = [&] { return rightClick (grid, b.place (10.3, 72)); };
        {
            const auto m = onNothing();
            juce::StringArray lacks;
            for (auto path : std::vector<juce::StringArray> { { "Quantise:" }, { "Quantise to", "The editor's grid" }, { "Quantise to", "1/4" }, { "Quantise to", "1/8" }, { "Quantise to", "1/16" }, { "Quantise to", "1/32" },
                                                              { "Quantise to", "1/64" }, { "Quantise to", "1/8 triplet" }, { "Quantise to", "1/16 dotted" }, { "Quantise to", "Starts and ends" },
                                                              { "Quantise to", "Gently", "50 %" }, { "Quantise to", "With swing", "Swing 66 %" }, { "Quantise Settings" },
                                                              { "Humanise:" }, { "Humanise by", "Light" }, { "Humanise by", "Medium" }, { "Humanise by", "Loose" }, { "Humanise by", "Timing only" },
                                                              { "Humanise by", "Velocity only" }, { "Humanise by", "Humanise Settings" },
                                                              { "Grid", "8 bars" }, { "Grid", "1 bar" }, { "Grid", "1/2" }, { "Grid", "1/4" }, { "Grid", "1/8" }, { "Grid", "1/16" }, { "Grid", "1/32" }, { "Grid", "1/64" },
                                                              { "Grid", "Triplet grid" }, { "Grid", "Dotted grid" }, { "Grid", "Adaptive grid", "Widest" }, { "Grid", "Adaptive grid", "Narrowest" }, { "Grid", "Off" },
                                                              { "Length", "Legato" }, { "Velocity", "Set to 100" }, { "Delete" }, { "Note colours" } })
                if (! has (m, path)) lacks.add (path.joinIntoString (" > "));
            check (m.has_value() && m->surface == "midi.notes" && lacks.isEmpty(), "MIDI editor, a right-click on the notes: Quantise, the values to quantise to, its settings, Humanise and its amounts, the grid's choices, and the tools as before"
                                                                                    + (lacks.isEmpty() ? juce::String() : " (lacks: " + lacks.joinIntoString ("; ") + ")"));
            check (ticked (m, { "Grid", "1/16" }) && ! ticked (m, { "Grid", "1/8" }) && ticked (m, { "Quantise to", "The editor's grid" }), "MIDI editor, and it shows what is chosen: the grid at 1/16, Quantise to the editor's grid");
        }

        // ---- Quantise to a value: chosen and done, on what is selected (or on all), in one step of Undo
        {
            s.selected = { b.at (0), b.at (1) };
            auto m = onNote (0);
            const auto before = b.text();
            check (pick (m, { "Quantise to", "1/2" }) && b.text() == "60 0+0.5, 62 0+0.5, 64 1.3+0.5, 65 2.11+0.5", "MIDI editor, Quantise to > 1/2 with two notes selected: those two go to the half notes' lines (" + b.text() + ")");
            check (s.gridIndex == 4 && s.quantise.gridIndex == 1, "MIDI editor, the editor's grid stays 1/16, and 1/2 is what Quantise moves to from now on");
            b.key ('z', cmd);
            check (b.text() == before, "MIDI editor, and one Undo takes it back (" + b.text() + ")");
            s.selected.clear();
            b.key ('u', cmd);
            check (b.text() == "60 0+0.5, 62 0+0.5, 64 2+0.5, 65 2+0.5", "MIDI editor, Cmd U with none selected: every note, to the value chosen (" + b.text() + ")");
            b.key ('z', cmd);
            m = onNothing();
            check (ticked (m, { "Quantise to", "1/2" }) && has (m, { "Quantise: 1/2" }), "MIDI editor, the menu says so: Quantise: 1/2");
            check (pick (m, { "Quantise to", "1/8 triplet" }) && std::abs (mt::start (b.at (1)) - 2.0 / 3.0) < 1.0e-9 && std::abs (mt::start (b.at (2)) - 4.0 / 3.0) < 1.0e-9,
                   "MIDI editor, Quantise to > 1/8 triplet: the notes go to the thirds of the beat (" + b.text() + ")");
            b.key ('z', cmd);
            m = onNothing();
            check (pick (m, { "Quantise to", "The editor's grid" }) && b.text() == "60 0+0.5, 62 0.5+0.5, 64 1.25+0.5, 65 2+0.5", "MIDI editor, Quantise to > The editor's grid: to 1/16 (" + b.text() + ")");
            b.key ('z', cmd);
            m = onNothing();
            check (pick (m, { "Quantise to", "Gently", "50 %" }) && std::abs (mt::start (b.at (0)) - 0.035) < 1.0e-9, "MIDI editor, Quantise to > Gently > 50 %: half way to the line (" + b.text() + ")");
            b.key ('z', cmd);
            b.notes ({ { 60, 0.07, 0.4 } });
            m = onNothing();
            check (pick (m, { "Quantise to", "Starts and ends" }) && b.text() == "60 0+0.5", "MIDI editor, Quantise to > Starts and ends: both to their lines (" + b.text() + ")");
            m = onNothing();
            b.notes ({ { 60, 0.07, 0.4 } });
            check (pick (m, { "Quantise:" }) && b.text() == "60 0+0.4", "MIDI editor, the menu's Quantise does what Cmd U does (" + b.text() + ")");
            quantiseAsNew();
        }

        // ---- two clips open: Quantise from the menu works in each that has notes selected
        {
            Bench two (engine, dir);
            two.notes ({ { 60, 0.07, 0.5 } });
            auto second = te::getAudioTracks (*two.edit).getFirst()->insertMIDIClip ({ te::TimePosition::fromSeconds (30.0), te::TimePosition::fromSeconds (34.0) }, nullptr);
            second->getSequence().addNote (64, te::BeatPosition::fromBeats (1.07), te::BeatDuration::fromBeats (0.5), 80, 0, nullptr);
            two.ed->addClips ({ second.get() });
            Bench::pump (5);
            two.ed->getState().selectAll();
            const auto m = rightClick (two.ed->getGrid(), two.place (10.3, 72));
            pick (m, { "Quantise to", "1/4" });
            auto otherStart = [&] { auto* n = second->getSequence().getNotes().getFirst(); return n != nullptr ? mt::start (n) : -1.0; };
            const double other = otherStart();
            check (two.text() == "60 0+0.5" && std::abs (other - 1.0) < 1.0e-9, "MIDI editor, two clips open and all selected: Quantise to > 1/4 quantises the notes of both (" + two.text() + "; the other clip's at " + two.num (other) + ")");
            if (two.edit->getUndoManager().getUndoDescription() == "Quantise") two.key ('z', cmd);
            check (two.text() == "60 0.07+0.5" && std::abs (otherStart() - 1.07) < 1.0e-9, "MIDI editor, and one Undo takes both back");
            quantiseAsNew();
        }

        // ---- the grid chosen from the menu
        {
            b.notes ({ { 60, 0.0, 1.0 } });
            auto* box = child<juce::ComboBox> (ed, "midi.grid");
            auto m = onNothing();
            check (pick (m, { "Grid", "1/8" }) && s.gridName() == "1/8" && s.snap && ! s.adaptive && box != nullptr && box->getText() == "1/8", "MIDI editor, Grid > 1/8: the grid is 1/8, and the toolbar's box says so (" + s.gridName() + ")");
            m = onNothing();
            check (pick (m, { "Grid", "Triplet grid" }) && s.gridName() == "1/8 triplet", "MIDI editor, Grid > Triplet grid: 1/8 triplets (" + s.gridName() + ")");
            m = onNothing();
            check (ticked (m, { "Grid", "Triplet grid" }) && ticked (m, { "Grid", "1/8" }), "MIDI editor, the menu ticks Triplet grid, and 1/8 with it");
            check (pick (m, { "Grid", "1/32" }) && s.gridName() == "1/32 triplet", "MIDI editor, another value chosen while triplets are on stays triplets (" + s.gridName() + ")");
            m = onNothing();
            check (pick (m, { "Grid", "Triplet grid" }) && s.gridName() == "1/32", "MIDI editor, Triplet grid again: back to the straight value (" + s.gridName() + ")");
            m = onNothing();
            check (pick (m, { "Grid", "Dotted grid" }) && s.gridName() == "1/32 dotted", "MIDI editor, Grid > Dotted grid (" + s.gridName() + ")");
            m = onNothing();
            check (pick (m, { "Grid", "8 bars" }) && std::abs (s.grid() - 32.0) < 1.0e-9, "MIDI editor, Grid > 8 bars (" + b.num (s.grid()) + " beats)");
            m = onNothing();
            s.pxPerBeat = 60.0;
            const bool narrow = pick (m, { "Grid", "Adaptive grid", "Narrow" });
            const double narrowBeats = s.grid();
            m = onNothing();
            const bool tick = ticked (m, { "Grid", "Adaptive grid", "Narrow" });
            const bool widest = pick (m, { "Grid", "Adaptive grid", "Widest" });
            check (narrow && widest && tick && s.adaptive && s.snap && s.grid() == narrowBeats * 8.0 && box != nullptr && box->getText() == "Adaptive",
                   "MIDI editor, Grid > Adaptive grid: it follows the zoom; Widest is three steps wider than Narrow (" + b.num (narrowBeats) + ", then " + b.num (s.grid()) + " beats)");
            m = onNothing();
            check (pick (m, { "Grid", "Off" }) && ! s.snap && box != nullptr && box->getText() == "Free", "MIDI editor, Grid > Off: nothing snaps, and the box says Free");
            m = onNothing();
            check (ticked (m, { "Grid", "Off" }) && pick (m, { "Grid", "1/16" }) && s.snap && s.gridName() == "1/16", "MIDI editor, a value chosen turns Snap on again (" + s.gridName() + ")");
            // a note drawn goes by the grid chosen in the menu
            b.notes ({});
            m = onNothing();
            pick (m, { "Grid", "1/2" });
            b.click (5.3, 60, cmd);
            check (b.at (0) != nullptr && std::abs (mt::start (b.at (0)) - 4.0) < 1.0e-9, "MIDI editor, and what is drawn goes by it: a note drawn at 5.3 with the grid at 1/2 begins at 4 (" + b.text() + ")");
            b.view();
        }

        // ---- Humanise from the menu
        {
            auto fresh = [&] { b.notes ({ { 60, 1.0, 0.5 }, { 62, 2.0, 0.5 }, { 64, 3.0, 0.5 }, { 65, 4.0, 0.5 }, { 67, 5.0, 0.5 }, { 69, 6.0, 0.5 }, { 71, 7.0, 0.5 }, { 72, 8.0, 0.5 } }); };
            auto spread = [&] (double& time, int& velocity)
            {
                time = 0.0; velocity = 0;
                double at = 1.0;
                for (auto* n : b.sorted()) { time = juce::jmax (time, std::abs (mt::start (n) - at)); velocity = juce::jmax (velocity, std::abs (n->getVelocity() - 80)); at += 1.0; }
            };
            const double beatsOf5ms = 0.005 * 2.0, beatsOf25ms = 0.025 * 2.0;       // 120 a minute
            double t = 0.0; int v = 0;
            fresh();
            auto m = onNothing();
            const bool light = pick (m, { "Humanise by", "Light" });
            spread (t, v);
            check (light && t > 0.0 && t <= beatsOf5ms + 1.0e-9 && v > 0 && v <= 6, "MIDI editor, Humanise by > Light: each start within 5 ms of where it was, each velocity within 6 (" + juce::String (t / 2.0 * 1000.0, 2) + " ms, " + juce::String (v) + ")");
            b.key ('z', cmd);
            spread (t, v);
            check (t == 0.0 && v == 0, "MIDI editor, and one Undo takes it back");
            m = onNothing();
            const bool loose = pick (m, { "Humanise by", "Loose" });
            spread (t, v);
            check (loose && t > 0.0 && t <= beatsOf25ms + 1.0e-9 && v > 0 && v <= 20, "MIDI editor, Humanise by > Loose: within 25 ms and 20 (" + juce::String (t / 2.0 * 1000.0, 2) + " ms, " + juce::String (v) + ")");
            fresh();
            m = onNothing();
            check (has (m, { "Humanise: 25 ms, velocity 20" }), "MIDI editor, the menu's own Humanise line names the amounts used last");
            pick (m, { "Humanise:" });
            spread (t, v);
            check (t > 0.0 && t <= beatsOf25ms + 1.0e-9 && v <= 20, "MIDI editor, and does it again by them (" + juce::String (t / 2.0 * 1000.0, 2) + " ms, " + juce::String (v) + ")");
            fresh();
            m = onNothing();
            pick (m, { "Humanise by", "Timing only" });
            spread (t, v);
            check (t > 0.0 && v == 0, "MIDI editor, Humanise by > Timing only: the velocities stay (" + juce::String (v) + ")");
            fresh();
            m = onNothing();
            pick (m, { "Humanise by", "Velocity only" });
            spread (t, v);
            check (t == 0.0 && v > 0 && v <= 12, "MIDI editor, Humanise by > Velocity only: the starts stay (" + juce::String (t, 4) + " beats, velocity " + juce::String (v) + ")");
            // with some selected, only those
            fresh();
            s.selected = { b.at (0) };
            m = onNote (0);
            pick (m, { "Humanise by", "Loose" });
            int moved = 0;
            { double at = 1.0; for (auto* n : b.sorted()) { moved += (std::abs (mt::start (n) - at) > 1.0e-9 || n->getVelocity() != 80) ? 1 : 0; at += 1.0; } }
            check (moved <= 1, "MIDI editor, Humanise with one note selected changes that one alone (" + juce::String (moved) + " changed)");
            s.humanise = {};
            b.view();
        }

        // ---- the toolbar: a Quantise button, and beside it what it moves to
        {
            auto* button = child<juce::TextButton> (ed, "midi.quantise");
            auto* to = child<juce::ComboBox> (ed, "midi.quantiseTo");
            check (button != nullptr && to != nullptr && button->isVisible() && to->isVisible() && to->getText() == "Grid", "MIDI editor, the toolbar has a Quantise button, and a box for what it moves to (it begins at Grid, the editor's own)");
            if (button != nullptr && to != nullptr)
            {
                juce::StringArray names;
                for (int i = 0; i < to->getNumItems(); ++i) names.add (to->getItemText (i));
                check (names.contains ("1/4") && names.contains ("1/8") && names.contains ("1/16") && names.contains ("1/32") && names.contains ("1/64") && names.contains ("1/8 triplet") && names.contains ("1/16 dotted"),
                       "MIDI editor, the box lists 1/4, 1/8, 1/16, 1/32, 1/64, the triplets and the dotted values (" + juce::String (names.size()) + " choices)");
                b.notes ({ { 60, 0.3, 0.5 }, { 62, 1.4, 0.5 } });
                to->setSelectedItemIndex (names.indexOf ("1/2"), juce::sendNotificationSync);
                check (b.text() == "60 0.3+0.5, 62 1.4+0.5" && s.quantise.gridIndex == 1, "MIDI editor, a value chosen in the box moves no note yet (" + b.text() + ")");
                button->onClick();
                Bench::pump (2);
                check (b.text() == "60 0+0.5, 62 2+0.5", "MIDI editor, the Quantise button: to the value in the box (" + b.text() + ")");
                b.key ('z', cmd);
                const auto m = onNothing();
                pick (m, { "Quantise to", "1/8" });
                check (to->getText() == "1/8", "MIDI editor, and a value chosen in the right-click menu shows in the box (" + to->getText() + ")");
                b.key ('z', cmd);
            }
            quantiseAsNew();
            b.view();
        }

        // ---- the toolbar's grid box has the new values, 1/4 third as it was, Free last
        if (auto* box = child<juce::ComboBox> (ed, "midi.grid"))
        {
            juce::StringArray names;
            for (int i = 0; i < box->getNumItems(); ++i) names.add (box->getItemText (i));
            check (names[2] == "1/4" && names[names.size() - 1] == "Free" && names.contains ("8 bars") && names.contains ("1/32 triplet") && names.contains ("1/2 dotted") && names.contains ("Adaptive"),
                   "MIDI editor, the toolbar's grid box: the values it had where they were, the new ones after them, Adaptive and Free at its end (" + juce::String (names.size()) + " choices)");
            box->setSelectedItemIndex (names.indexOf ("4 bars"), juce::sendNotificationSync);
            check (std::abs (s.grid() - 16.0) < 1.0e-9, "MIDI editor, and 4 bars chosen there is 16 beats (" + b.num (s.grid()) + ")");
        }
        else check (false, "MIDI editor: no grid box");

        // ---- the pencil (the owner, 30 Dec 2026: "make sure the pencil / draw function is present in the midi editor interface")
        {
            b.notes ({ { 60, 0.0, 0.5 } });
            auto* draw = child<juce::TextButton> (ed, "midi.tool.draw");
            // on the toolbar at every width the editor can have, whole, and never under the button at the toolbar's end
            juce::StringArray lost;
            for (int w : { 1600, 1240, 960, 800, 640, 560 })
            {
                ed.setSize (w, 680);
                Bench::pump (2);
                if (draw == nullptr || ! draw->isVisible() || draw->getWidth() < 60 || draw->getRight() > w || draw->getX() < 0) lost.add (juce::String (w));
            }
            ed.setSize (1240, 680);
            Bench::pump (2);
            check (draw != nullptr && lost.isEmpty() && draw->getButtonText() == "Draw", "MIDI editor, the pencil: the Draw button is on the toolbar, whole, at every width from 1600 down to 560" + juce::String (draw == nullptr ? " (no such button)" : lost.isEmpty() ? "" : " (not at " + lost.joinIntoString (", ") + ")"));

            // it bears a pencil: a drawing before its word, apart from it, where the tool beside it has its word alone
            auto inkRuns = [] (juce::TextButton* t)
            {
                std::vector<float> runs;                                                // each run of inked columns, in points
                if (t == nullptr) return runs;
                const float scale = 2.0f;
                const auto img = t->createComponentSnapshot (t->getLocalBounds(), true, scale);
                const auto ground = img.getPixelAt (img.getWidth() / 2, 10);            // (the button's own face, above its word)
                int run = 0, empty = 0;
                for (int x = 12; x < img.getWidth() - 12; ++x)
                {
                    bool ink = false;
                    for (int y = 10; y < img.getHeight() - 10 && ! ink; ++y) ink = std::abs (img.getPixelAt (x, y).getBrightness() - ground.getBrightness()) > 0.25f;
                    if (ink) { run += empty + 1; empty = 0; if (run == 1) runs.push_back (0.0f); runs.back() = (float) run / scale; }
                    else if (run > 0 && ++empty >= 6) { run = 0; empty = 0; }           // (three points of nothing: the next is another thing)
                }
                return runs;
            };
            auto told = [] (const std::vector<float>& r) { juce::StringArray t; for (auto w : r) t.add (juce::String (w, 1)); return t.joinIntoString (" + "); };
            auto* select = child<juce::TextButton> (ed, "midi.tool.select");
            auto pencilAndWord = [] (const std::vector<float>& r) { return r.size() == 2 && r[0] >= 8.0f && r[0] <= 15.0f && r[1] > r[0]; };
            const auto onDraw = inkRuns (draw), onSelect = inkRuns (select);
            if (draw != nullptr) draw->setToggleState (true, juce::sendNotificationSync);
            const auto onDrawLit = inkRuns (draw);
            check (select != nullptr && pencilAndWord (onDraw) && pencilAndWord (onDrawLit) && onSelect.size() == 1, "MIDI editor, the pencil: the Draw button bears a pencil before its word, lit or not (points across: " + told (onDraw) + "; lit, " + told (onDrawLit) + "; the Select button has its word alone, " + told (onSelect) + ")");
            check (draw != nullptr && draw->getTooltip().containsIgnoreCase ("pencil") && draw->getTooltip().contains ("B"), "MIDI editor, the pencil: the button's tip names the pencil and its key, B" + juce::String (draw != nullptr ? " (" + draw->getTooltip() + ")" : juce::String()));

            // the button chooses it, a click then draws a note a grid step long, and the pointer over the notes is a pencil
            s.gridIndex = 3;
            const auto over = b.place (2.0, 64);
            ed.getGrid().mouseMove (b.event (ed.getGrid(), over, over, false, 0));
            const bool pencilOver = s.tool == me::Tool::draw && ed.getGrid().getMouseCursor() != juce::MouseCursor (juce::MouseCursor::CrosshairCursor) && ed.getGrid().getMouseCursor() != juce::MouseCursor (juce::MouseCursor::NormalCursor);
            b.click (2.0, 64);
            check (s.tool == me::Tool::draw && b.text() == "60 0+0.5, 64 2+0.5", "MIDI editor, the pencil: with Draw chosen on the toolbar a click draws a note one grid step long (" + b.text() + ")");
            check (pencilOver, "MIDI editor, the pencil: over the notes the pointer is a pencil while Draw is on");
            // B: to the pencil and back
            if (select != nullptr) select->setToggleState (true, juce::sendNotificationSync);
            b.key ('b');
            const bool to = s.tool == me::Tool::draw && draw != nullptr && draw->getToggleState();
            b.key ('b');
            check (to && s.tool == me::Tool::select && select != nullptr && select->getToggleState(), "MIDI editor, the pencil: B goes to Draw, its button lit, and B again goes back to Select");
            // and it is in the notes' right-click menu, ticked while it is on
            auto m = rightClick (ed.getGrid(), b.place (10.0, 70));
            const bool listed = has (m, { "Pencil" }) && ! ticked (m, { "Pencil" });
            pick (m, { "Pencil" });
            const bool on = s.tool == me::Tool::draw && draw != nullptr && draw->getToggleState();
            m = rightClick (ed.getGrid(), b.place (10.0, 70));
            const bool tickedNow = ticked (m, { "Pencil" });
            pick (m, { "Pencil" });
            check (listed && on && tickedNow && s.tool == me::Tool::select, "MIDI editor, the pencil: the notes' right-click has Pencil: draw notes, which turns Draw on (ticked then) and off again");
            b.view();
        }
        quantiseAsNew();
        s.humanise = {};
        b.view();
    }
}

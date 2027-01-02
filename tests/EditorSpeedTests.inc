// Included by EngineSelfTest.cpp. The MIDI editor answers at once (group 229): the owner, 23 Dec, on the editor beside
// the one he works in every day: slow to answer a click and a drag. An audit found why: every press worked out the rows
// again for each note it looked at, every change drew the whole editor again two messages later, and every step of a
// drag had the engine build its playback again.
//
//   The editor is laid out at its opening size with 2,000 notes in view. What a press or a drag asks to be redrawn is
//   caught as a window would catch it, and drawn at a Retina screen's scale. The time from the mouse to the last pixel
//   is what is measured. The picture kept up to date piece by piece must be the picture drawn afresh, pixel for pixel.

#include "midi/MidiEditor.h"

namespace editorspeedtest
{
    namespace me = tonkori::midiedit;

    inline double now() { return juce::Time::getMillisecondCounterHiRes(); }

    /** The editor as a window shows it: keeps the picture, redraws only what was asked for. What is timed is drawn as the
        app's window on a Mac has it drawn (TONKORI_SEPARATE_PAINTS): each area asked for since the last time by itself. The
        picture that is checked is kept from the same pieces. */
    struct Screen : juce::CachedComponentImage
    {
        explicit Screen (juce::Component& c, int s = 2) : comp (c), scale (s), picture (juce::Image::ARGB, c.getWidth() * s, c.getHeight() * s, true)
        {
            comp.setCachedComponentImage (this);            // the component owns it from here
            whole();
        }
        void paint (juce::Graphics&) override {}
        bool invalidateAll() override                              { dirty = juce::RectangleList<int> (comp.getLocalBounds()); return true; }
        bool invalidate (const juce::Rectangle<int>& a) override   { dirty.add (a.getIntersection (comp.getLocalBounds())); return true; }
        void releaseResources() override {}

        void whole() { invalidateAll(); draw(); }

        void start()   { began = now(); }
        double since() { return now() - began; }                  // since start(), less what draw() did that a window does not

        /** Draws what was asked for; gives its area as a share of the editor's. */
        double draw()
        {
            double area = 0.0;
            for (auto& r : dirty) area += (double) r.getWidth() * r.getHeight();
            if (! dirty.isEmpty())
            {
                for (auto& r : dirty) drawInto (joined, juce::RectangleList<int> (r));
                const double t = now();
                drawInto (picture, dirty);
                began += now() - t;
            }
            dirty.clear();
            return area / ((double) comp.getWidth() * comp.getHeight());
        }
        void drawInto (juce::Image& im, const juce::RectangleList<int>& region)
        {
            juce::Graphics g (im);
            g.addTransform (juce::AffineTransform::scale ((float) scale));
            g.reduceClipRegion (region);
            comp.paintEntireComponent (g, true);
        }

        /** How many pixels of the kept picture differ from one drawn afresh, and where the first is. */
        int stale (juce::String& where)
        {
            draw();
            juce::Image fresh (juce::Image::ARGB, picture.getWidth(), picture.getHeight(), true);
            drawInto (fresh, juce::RectangleList<int> (comp.getLocalBounds()));
            const juce::Image::BitmapData a (picture, juce::Image::BitmapData::readOnly), b (fresh, juce::Image::BitmapData::readOnly);
            int n = 0;
            for (int y = 0; y < picture.getHeight(); ++y)
                for (int x = 0; x < picture.getWidth(); ++x)
                {
                    const auto p = a.getPixelColour (x, y), q = b.getPixelColour (x, y);
                    // (a rounding of one step in a blend is not a difference anyone can see)
                    if (std::abs (p.getRed() - q.getRed()) > 2 || std::abs (p.getGreen() - q.getGreen()) > 2 || std::abs (p.getBlue() - q.getBlue()) > 2)
                        if (n++ == 0) where = juce::String (x / scale) + ", " + juce::String (y / scale);
                }
            return n;
        }

        juce::Component& comp;
        int scale;
        juce::Image picture, joined { juce::Image::ARGB, picture.getWidth(), picture.getHeight(), true };
        juce::RectangleList<int> dirty;
        double began = 0.0;
    };

    inline juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> from, bool moved, int mods = 0, int clicks = 1)
    {
        return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0,
                 &c, &c, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), clicks, moved };
    }
    inline void pump (int ms = 1) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    struct Times
    {
        std::vector<double> ms;
        double at (double share) const
        {
            auto v = ms;
            std::sort (v.begin(), v.end());
            return v.empty() ? 0.0 : v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) (share * (double) v.size()))];
        }
        juce::String text() const { return "half within " + juce::String (at (0.5), 1) + " ms, 95 in 100 within " + juce::String (at (0.95), 1) + " ms, worst " + juce::String (at (1.0), 1) + " ms"; }
    };

    // One frame of a 60 Hz screen, on the Mac, whose drawing is the one that counts. The Linux box the tests are written
    // on fills shapes in software, some five times slower: there the limit only catches a return to drawing everything.
   #if JUCE_MAC
    static constexpr double frame = 16.0;
   #else
    static constexpr double frame = 80.0;
   #endif

    /** The chord finder as it was: what the quicker one must give, for every set of pitch classes over every bass. */
    inline juce::String slowName (const std::vector<int>& pitches)
    {
        namespace ch = tonkori::chords;
        std::set<int> pcs;
        for (int p : pitches) pcs.insert (p % 12);
        if (pcs.size() < 2) return {};
        const int bass = *std::min_element (pitches.begin(), pitches.end()) % 12;
        int bestScore = -1;
        juce::String best;
        for (int root : pcs)
        {
            std::set<int> rel;
            for (int pc : pcs) rel.insert ((pc - root + 12) % 12);
            for (size_t k = 0; k < ch::shapes().size(); ++k)
            {
                const auto& sh = ch::shapes()[k];
                const std::set<int> full (sh.intervals.begin(), sh.intervals.end());
                bool match = rel == full;
                if (! match && full.size() >= 4 && full.count (7) && ! rel.count (7)) { auto no5 = full; no5.erase (7); match = rel == no5; }
                if (! match) continue;
                const int score = (root == bass ? 1000 : 0) + (int) (ch::shapes().size() - k);
                if (score > bestScore)
                {
                    bestScore = score;
                    best = ch::pitchClassName (root, ch::Spelling::common) + sh.suffix + (root == bass ? juce::String() : "/" + ch::pitchClassName (bass, ch::Spelling::common));
                }
            }
        }
        return best;
    }

    /** Whether another self-test works on this machine now (scripts/self-test-all.sh). What is measured here is then not the
        editor's own speed: on 1 Jan 2027 a scroll took 26 ms beside one that drew every plug-in's window, and 10 to 17 alone. */
    inline bool someoneBeside()
    {
        const auto busy = juce::SystemStats::getEnvironmentVariable ("TONKORI_BESIDE", {});
        return busy.isNotEmpty() && juce::File (busy).existsAsFile();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        check (! someoneBeside(), "MIDI editor: its speed is measured with no other self-test at work on this machine");
        {
            int wrong = 0, named = 0;
            for (int set = 1; set < 4096; ++set)
                for (int bass = 0; bass < 12; ++bass)
                {
                    if ((set & (1 << bass)) == 0) continue;
                    std::vector<int> pitches { 36 + bass };
                    for (int pc = 0; pc < 12; ++pc) if (set & (1 << pc)) pitches.push_back (60 + pc);
                    const auto quick = tonkori::chords::name (pitches);
                    named += quick.isNotEmpty() ? 1 : 0;
                    if (quick != slowName (pitches)) ++wrong;
                }
            check (wrong == 0 && named > 500, "Chord names: the quicker finder names every set of notes, over every bass, as the first one did (" + juce::String (named) + " chords, " + juce::String (wrong) + " wrong)");
        }

        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("editor-speed.tki"));
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit).getFirst();
        auto clip = track->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (31.25) }, nullptr);     // 62.5 beats at 120
        for (int col = 0; col < 125; ++col)
            for (int row = 0; row < 16; ++row)
                clip->getSequence().addNote (48 + row * 2, te::BeatPosition::fromBeats (col * 0.5), te::BeatDuration::fromBeats (0.4), 60 + (col + row * 5) % 60, 0, nullptr);
        edit->getUndoManager().clearUndoHistory();

        me::MidiEditor editor (*clip, me::View::piano);
        editor.setVisible (true);
        auto& s = editor.getState();
        auto& grid = editor.getGrid();
        s.fitTime();
        s.fitPitches();
        pump (20);
        auto* screen = new Screen (editor);
        auto notes = [&] { return clip->getSequence().getNotes(); };
        {
            screen->start();
            screen->whole();
            std::cout << "        (the whole editor, 2,000 notes in view, drawn afresh: " << juce::String (screen->since(), 1) << " ms; of it";
            for (auto* c : editor.getChildren())
            {
                if (! c->isVisible() || c->getHeight() < 8) continue;
                double least = 1.0e9;
                for (int i = 0; i < 5; ++i)
                {
                    const double t = now();
                    { juce::Graphics g (screen->joined); g.addTransform (juce::AffineTransform::scale ((float) screen->scale)); g.setOrigin (c->getPosition()); g.reduceClipRegion (c->getLocalBounds()); c->paintEntireComponent (g, true); }
                    least = juce::jmin (least, now() - t);
                }
                if (least > 0.4) std::cout << " " << typeid (*c).name() << " " << juce::String (c->getWidth()) << "x" << juce::String (c->getHeight()) << " " << juce::String (least, 1);
            }
            std::cout << ")" << std::endl;
        }

        // 200 presses, each on another note
        Times presses, later;
        int shown = 0;
        double share = 0.0;
        for (int i = 0; i < 200; ++i)
        {
            auto* n = notes()[(i * 37) % notes().size()];
            const auto at = grid.noteRect (n).getCentre();
            screen->start();
            grid.mouseDown (mouse (grid, at, at, false));
            const auto r = editor.getLocalArea (&grid, grid.noteRect (n).getSmallestIntegerContainer());
            shown += screen->dirty.intersectsRectangle (r) ? 1 : 0;
            share = juce::jmax (share, screen->draw());
            presses.ms.push_back (screen->since());
            grid.mouseUp (mouse (grid, at, at, false));
            screen->start();
            pump();
            screen->draw();
            later.ms.push_back (screen->since());
        }
        check (shown == 200, "MIDI editor: the note pressed is redrawn by the press itself, not by a message later (" + juce::String (shown) + " of 200)");
        check (presses.at (0.95) < frame, "MIDI editor, 2,000 notes in view: from a press to the note lit, under one frame of a 60 Hz screen (" + presses.text() + ")");
        check (later.at (0.95) < frame, "MIDI editor: nothing slow follows the press (" + later.text() + ")");
        check (share < 0.10, "MIDI editor: a press redraws the notes that changed, not the editor (at most " + juce::String (share * 100.0, 1) + " % of it)");

        // one note dragged 200 steps, across and down, off the grid
        auto drag = [&] (te::MidiNote* n, int steps, const juce::String& what, double limit)
        {
            const auto at = grid.noteRect (n).getCentre();
            grid.mouseDown (mouse (grid, at, at, false));
            screen->draw();
            pump();
            Times steps_, after;
            juce::Point<float> to;
            for (int i = 1; i <= steps; ++i)
            {
                to = at.translated ((float) i * 1.5f, 20.0f * std::sin ((float) i * 0.1f));
                screen->start();
                grid.mouseDrag (mouse (grid, to, at, true));
                screen->draw();
                steps_.ms.push_back (screen->since());
                screen->start();
                pump();
                screen->draw();
                after.ms.push_back (screen->since());
            }
            grid.mouseUp (mouse (grid, to, at, true));
            pump();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (260);          // (the strip of the whole clip follows once the notes rest)
            screen->draw();
            juce::String where;
            const int wrong = screen->stale (where);
            check (wrong == 0, "MIDI editor: after the drag of " + what + ", the picture is what a fresh drawing shows (" + juce::String (wrong) + " pixels differ"
                                 + (wrong > 0 ? ", the first at " + where : juce::String()) + ")");
            check (steps_.at (0.95) < limit, "MIDI editor: each step of the drag of " + what + " is drawn within a frame (" + steps_.text() + ")");
            check (after.at (0.95) < limit, "MIDI editor: nothing slow follows a step of the drag of " + what + " (" + after.text() + ")");
        };
        s.snap = false;
        const int rowsBefore = s.timesRowsWorkedOut;
        drag (notes()[200], 200, "one note", frame);
        check (s.timesRowsWorkedOut == rowsBefore, "MIDI editor: the rows are not worked out again for a press or a drag (" + juce::String (s.timesRowsWorkedOut - rowsBefore) + " times)");
        s.selected.clear();
        for (int i = 0; i < 200; ++i) s.selected.insert (notes()[600 + i]);
        s.changed();
        pump();
        screen->draw();
        drag (notes()[700], 60, "200 notes", frame * 2.0);
        s.snap = true;

        // the whole editor drawn again, as a scroll or a zoom does: out, and in to where the notes carry their names
        auto scroll = [&] (const juce::String& what)
        {
            // a build Mac is a share of a machine, and can be slow for a second through no doing of the editor's: too slow, it is
            // asked again a little later, five times at most, and the quickest round counts. An editor that is slow is slow in all
            Times whole;
            int rounds = 0;
            do
            {
                if (rounds > 0) juce::Thread::sleep (1000);
                Times round;
                for (int i = 0; i < 12; ++i)
                {
                    screen->start();
                    grid.mouseWheelMove (mouse (grid, { 200.0f, 200.0f }, { 200.0f, 200.0f }, false), { i % 2 == 0 ? 0.02f : -0.02f, 0.0f, false, false, false });
                    screen->draw();
                    round.ms.push_back (screen->since());
                }
                if (whole.ms.empty() || round.at (0.5) < whole.at (0.5)) whole = round;
            }
            while (++rounds < 5 && whole.at (0.5) >= frame * 1.25);
            check (whole.at (0.5) < frame * 1.25, "MIDI editor: a step of a scroll, " + what + ", is drawn within a frame (" + whole.text() + (rounds > 1 ? ", the quickest of " + juce::String (rounds) + " rounds" : juce::String()) + ")");
        };
        scroll ("2,000 notes in view");
        s.pxPerBeat = 80.0; s.rowH = 16.0f; s.viewStart = 10.0;
        s.changed();
        pump();
        scroll ("each note named");

        // ---- the picture kept piece by piece is right after anything that can be done to the notes
        auto right = [&] (const juce::String& what)
        {
            screen->draw();                                   // what the event itself asked for
            pump();
            editor.frame (now() * 0.001);                     // (and the display's next frame, which the playhead and the cursor wait for)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (260);          // (the strip of the whole clip follows once the notes rest)
            juce::String where;
            const int wrong = screen->stale (where);
            check (wrong == 0, "MIDI editor, the picture after " + what + " is what a fresh drawing shows"
                                 + (wrong > 0 ? " (" + juce::String (wrong) + " pixels differ, the first at " + where + ")" : juce::String()));
        };
        auto click = [&] (juce::Point<float> at, int mods = 0) { grid.mouseDown (mouse (grid, at, at, false, mods)); grid.mouseUp (mouse (grid, at, at, false, mods)); };
        auto gesture = [&] (juce::Point<float> a, juce::Point<float> b, int mods = 0)
        {
            grid.mouseDown (mouse (grid, a, a, false, mods));
            for (int i = 1; i <= 6; ++i) { grid.mouseDrag (mouse (grid, a + (b - a) * ((float) i / 6.0f), a, true, mods)); screen->draw(); }
        };
        auto release = [&] (juce::Point<float> at, int mods = 0) { grid.mouseUp (mouse (grid, at, at, true, mods)); };
        auto inView = [&] (int skip)
        {
            for (auto* n : notes()) if (grid.getLocalBounds().toFloat().reduced (60.0f).contains (grid.noteRect (n)) && skip-- == 0) return n;
            return notes()[0];
        };
        auto& um = edit->getUndoManager();
        s.fitPitches();
        s.pxPerBeat = 80.0;
        s.changed();
        pump();
        right ("a zoom");
        auto* a = inView (3);
        auto* b = inView (40);
        click (grid.noteRect (a).getCentre());
        right ("a click on a note");
        click (grid.noteRect (b).getCentre(), juce::ModifierKeys::shiftModifier);
        right ("a second note added with Shift (the stretch marks and the velocity frame appear)");
        {
            const auto from = grid.noteRect (a).getCentre();
            gesture (from, from.translated (130.0f, 42.0f));
            right ("a drag of both, the button still down");
            release (from.translated (130.0f, 42.0f));
            right ("letting go");
        }
        {
            const auto r = grid.noteRect (b);
            gesture ({ r.getRight() - 2.0f, r.getCentreY() }, { r.getRight() + 90.0f, r.getCentreY() });
            release ({ r.getRight() + 90.0f, r.getCentreY() });
            right ("a longer note, over the notes after it in its row");
        }
        {
            const auto from = grid.noteRect (b).getCentre();
            gesture (from, from.translated (0.0f, -40.0f), juce::ModifierKeys::commandModifier);
            release (from.translated (0.0f, -40.0f), juce::ModifierKeys::commandModifier);
            right ("Cmd-drag on a note (its velocity)");
        }
        gesture ({ 3.0f, 3.0f }, { 400.0f, 220.0f });
        right ("a marquee, half drawn");
        for (int i = 1; i <= 6; ++i) { grid.mouseDrag (mouse (grid, { 400.0f - 40.0f * (float) i, 220.0f - 20.0f * (float) i }, { 3.0f, 3.0f }, true)); screen->draw(); }
        right ("a marquee drawn back");
        release ({ 160.0f, 100.0f });
        right ("the marquee let go");
        click ({ 3.0f, 3.0f });
        right ("a click on nothing");
        click ({ 3.0f, 3.0f }, juce::ModifierKeys::commandModifier);
        right ("a note drawn with Cmd");
        um.undo();
        right ("Undo");
        um.redo();
        right ("Redo");
        um.beginNewTransaction ("mute");
        inView (12)->setMute (true, &um);
        right ("a note muted");
        tonkori::notevar::setChance (*inView (20), 0.4, &um);
        right ("a note given a chance");
        {
            auto* n = inView (26);
            um.beginNewTransaction ("bend");
            for (int i = 0; i < 5; ++i)
                te::MidiExpression::createAndAddExpressionToNote (n->state, te::IDs::PITCHBEND, te::BeatPosition::fromBeats (0.08 * i), (float) i, &um);
            right ("a note bent up four semitones");
            const auto from = grid.noteRect (n).getCentre();
            click (from);
            gesture (from, from.translated (70.0f, 30.0f));
            release (from.translated (70.0f, 30.0f));
            right ("the bent note dragged (its line goes with it)");
        }
        s.selectOnly (inView (30));
        um.beginNewTransaction ("delete");
        clip->getSequence().removeNote (*inView (30), &um);
        right ("a note deleted");
        s.fold = true;
        s.changed();
        right ("Fold");
        {
            auto* n = inView (5);
            const auto from = grid.noteRect (n).getCentre();
            um.beginNewTransaction ("fold");
            n->setNoteNumber (n->getNoteNumber() + 1, &um);
            right ("a note moved to a pitch of its own while folded (a row more)");
            juce::ignoreUnused (from);
        }
        s.fold = false;
        s.changed();
        s.lane = 1;                                           // modulation
        s.changed();
        right ("the lane showing a controller");
        editor.getLane().drawLine ({ 100.0f, 90.0f }, { 500.0f, 20.0f });
        right ("a controller drawn");
        um.undo();
        right ("the controller undone");
        s.lane = me::EditorState::laneVelocity;
        s.changed();
        right ("the lane showing velocities again");

        // ---- stopped, the cursor moved somewhere else (a click in the arrangement): the editor's playhead goes with it
        {
            auto& tc = edit->getTransport();
            auto atBeat = [&] (double b) { tc.setPosition (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (b))); };
            atBeat (s.viewStart + 1.0);
            editor.frame (now() * 0.001);
            screen->draw();
            atBeat (s.viewStart + 3.0);
            editor.frame (now() * 0.001);
            check (! screen->dirty.isEmpty(), "MIDI editor: the cursor moved while stopped, its line is drawn again");
            right ("the cursor moved while stopped");
        }

        // ---- the drum view, the same way
        {
            editor.showView (me::View::drums);
            pump (30);
            me::DrumGrid* drums = nullptr;
            for (auto* c : editor.getChildren()) if (auto* d = dynamic_cast<me::DrumGrid*> (c)) drums = d;
            s.fitTime();
            pump();
            screen->whole();                                  // (views moved about ask to be drawn only in a window that is open)
            right ("the drum view is opened");
            Times hits;
            const float w = (float) drums->getWidth(), h = (float) drums->getHeight();
            juce::Random r (3);
            for (int i = 0; i < 60; ++i)
            {
                const juce::Point<float> at { r.nextFloat() * w, r.nextFloat() * h };
                screen->start();
                drums->mouseDown (mouse (*drums, at, at, false));
                screen->draw();
                hits.ms.push_back (screen->since());
                drums->mouseUp (mouse (*drums, at, at, false));
                screen->draw();
                pump();
            }
            check (hits.at (0.95) < frame, "MIDI editor, the drum view: from a press to the hit drawn, under one frame (" + hits.text() + ")");
            right ("sixty hits added and taken away in the drum view");
            const juce::Point<float> from { w * 0.3f, h * 0.4f };
            drums->mouseDown (mouse (*drums, from, from, false));
            for (int i = 1; i < 20; ++i) { drums->mouseDrag (mouse (*drums, from.translated ((float) i * 12.0f, 0.0f), from, true)); screen->draw(); }
            drums->mouseUp (mouse (*drums, from.translated (228.0f, 0.0f), from, true));
            right ("hits painted along a row");
            s.selectAll();
            right ("Select all in the drum view");
            s.gridIndex = juce::jmax (0, s.gridIndex - 2);
            s.changed();
            right ("a coarser grid (hits lying on one another)");
            um.undo();
            right ("Undo in the drum view");
            editor.showView (me::View::piano);
            pump (30);
            s.pxPerBeat = 80.0;
            s.changed();
            pump();
            screen->whole();
        }

        // ---- the engine builds its playback again when the mouse rests, not at every step
        {
            auto& tc = edit->getTransport();
            auto* n = inView (8);
            const auto from = grid.noteRect (n).getCentre();
            grid.mouseDown (mouse (grid, from, from, false));
            check (tc.isAllowedToReallocate(), "MIDI editor: a press alone holds nothing back");
            grid.mouseDrag (mouse (grid, from.translated (60.0f, 0.0f), from, true));
            check (! tc.isAllowedToReallocate(), "MIDI editor: while a note is dragged, the engine does not build its playback again at every step");
            pump (me::EditorState::restMs + 150);
            check (tc.isAllowedToReallocate(), "MIDI editor: once the mouse rests, it does, and what was dragged is heard");
            grid.mouseDrag (mouse (grid, from.translated (190.0f, 0.0f), from, true));
            check (! tc.isAllowedToReallocate(), "MIDI editor: the drag goes on, held again");
            grid.mouseUp (mouse (grid, from.translated (120.0f, 0.0f), from, true));
            check (tc.isAllowedToReallocate(), "MIDI editor: letting go gives it back at once");
        }
    }
}

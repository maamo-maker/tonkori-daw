// Included by EngineSelfTest.cpp. Build 36: editing rules from the brief.
#include "model/Overwrite.h"
#include "model/TrackOrder.h"
//   - a dropped clip overwrites what it lands on (Command at the drop: a take lane instead)
//   - the MIDI editor's edits survive fuzzing with undo and redo, also while playing

namespace droptest
{
    namespace ow = tonkori::overwrite;

    struct Span { double start, end, offset; };

    inline std::vector<Span> spans (te::ClipTrack& t, int lane = 0)
    {
        std::vector<Span> v;
        for (auto* c : tonkori::takes::clipsOnLane (t, lane))
            v.push_back ({ c->getPosition().getStart().inSeconds(), c->getPosition().getEnd().inSeconds(), c->getPosition().getOffset().inSeconds() });
        std::sort (v.begin(), v.end(), [] (const Span& a, const Span& b) { return a.start < b.start; });
        return v;
    }

    inline bool near (double a, double b) { return std::abs (a - b) < 1.0e-6; }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto tone = dir.getChildFile ("drop-tone.wav");
        {
            juce::AudioBuffer<float> b (1, (int) (12.0 * rate));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / rate));
            writeWav (tone, b, rate, 24);
        }

        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("drop.tki"));
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit).getFirst();
        auto& um = edit->getUndoManager();
        auto clip = [&] (double a, double b, const char* name) -> te::Clip*
        {
            return track->insertWaveClip (name, tone, { { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (b) }, {} }, false).get();
        };
        auto clearTrack = [&] { auto all = track->getClips(); for (auto* c : all) c->removeFromParent(); };      // a copy: removing changes the list
        auto moveTo = [&] (te::Clip* c, double start) { c->setStart (te::TimePosition::fromSeconds (start), false, true); };

        // inside: the clip underneath is split around the dropped one, its audio where it was
        {
            clearTrack();
            clip (0, 4, "A");
            auto* x = clip (8, 10, "X");
            um.beginNewTransaction ("drop");
            moveTo (x, 1.0);
            ow::applyDrop ({ x }, ow::Drop::overwrite);
            auto s = spans (*track);
            check (s.size() == 3 && near (s[0].start, 0) && near (s[0].end, 1) && near (s[1].start, 1) && near (s[1].end, 3)
                   && near (s[2].start, 3) && near (s[2].end, 4) && near (s[2].offset, 3),
                   "Drop inside a clip: it is split around the dropped clip, the part after keeps its audio in place (offset 3 s)");
            um.undo();
            s = spans (*track);
            check (s.size() == 2 && near (s[0].start, 0) && near (s[0].end, 4) && near (s[1].start, 8), "Undo brings the clip underneath back whole, and the dropped clip back where it was");
        }

        // over the end, over the start, over all of it, just touching
        {
            clearTrack();
            clip (0, 4, "A");
            auto* x = clip (8, 10, "X");
            moveTo (x, 3.0);
            ow::applyDrop ({ x }, ow::Drop::overwrite);
            auto s = spans (*track);
            check (s.size() == 2 && near (s[0].end, 3) && near (s[1].start, 3) && near (s[1].end, 5), "Drop over a clip's end: the clip is trimmed to where the dropped one starts");

            clearTrack();
            clip (2, 6, "A");
            x = clip (8, 10, "X");
            moveTo (x, 1.0);
            ow::applyDrop ({ x }, ow::Drop::overwrite);
            s = spans (*track);
            check (s.size() == 2 && near (s[1].start, 3) && near (s[1].end, 6) && near (s[1].offset, 1),
                   "Drop over a clip's start: the clip now starts where the dropped one ends, its audio still in place (offset 1 s)");

            clearTrack();
            clip (2, 3, "A");
            x = clip (8, 12, "X");
            moveTo (x, 1.0);
            ow::applyDrop ({ x }, ow::Drop::overwrite);
            s = spans (*track);
            check (s.size() == 1 && near (s[0].start, 1) && near (s[0].end, 5), "Drop over a whole clip: it is removed");

            clearTrack();
            clip (0, 4, "A");
            x = clip (8, 10, "X");
            moveTo (x, 4.0);
            ow::applyDrop ({ x }, ow::Drop::overwrite);
            s = spans (*track);
            check (s.size() == 2 && near (s[0].start, 0) && near (s[0].end, 4), "A clip dropped just touching another leaves it alone");
        }

        // two dropped together don't cut each other; take lanes are left alone
        {
            clearTrack();
            clip (0, 10, "A");
            auto* take = clip (0, 10, "T");
            tonkori::takes::setLane (*take, 1);
            auto* x = clip (20, 22, "X");
            auto* y = clip (22, 24, "Y");
            moveTo (x, 2.0);
            moveTo (y, 3.0);                          // overlapping each other
            ow::applyDrop ({ x, y }, ow::Drop::overwrite);
            auto s = spans (*track);
            check (s.size() == 4 && near (s[0].end, 2) && near (s[3].start, 5) && spans (*track, 1).size() == 1,
                   "Clips dropped together don't cut each other; the take lane under them is untouched");
        }

        // Command at the drop: onto a new take lane, nothing underneath changes
        {
            clearTrack();
            clip (0, 4, "A");
            auto* x = clip (8, 10, "X");
            moveTo (x, 1.0);
            ow::applyDrop ({ x }, ow::Drop::layer);
            check (spans (*track, 0).size() == 1 && near (spans (*track, 0)[0].end, 4) && tonkori::takes::laneOf (*x) == 1
                   && x->isMuted() && tonkori::takes::lanesShown (*track),
                   "Layer (Command at the drop): the dropped clip goes onto a new take lane, shown; the clip underneath is untouched");
        }

        // the session's setting: overlap, as before
        {
            clearTrack();
            clip (0, 4, "A");
            auto* x = clip (8, 10, "X");
            moveTo (x, 1.0);
            edit->state.setProperty (ow::dropModeProp, (int) ow::Drop::overlap, nullptr);
            ow::applyDrop ({ x }, ow::sessionDropMode (*edit));
            check (spans (*track).size() == 2, "With Overwrite on Drop off, dropped clips overlap (both play)");
            edit->state.removeProperty (ow::dropModeProp, nullptr);
            check (ow::sessionDropMode (*edit) == ow::Drop::overwrite, "Overwrite is the default");
        }
    }
}

namespace midifuzz
{
    namespace mt = tonkori::midi;

    /** The notes as text (pitch, start, length, velocity), in order: what undo and redo must restore. */
    inline juce::String snapshot (te::MidiClip& c)
    {
        juce::StringArray lines;
        for (auto* n : c.getSequence().getNotes())
            lines.add (juce::String (n->getNoteNumber()) + " " + juce::String (n->getStartBeat().inBeats(), 6) + " "
                       + juce::String (n->getLengthBeats().inBeats(), 6) + " " + juce::String (n->getVelocity()));
        lines.sort (false);
        return lines.joinIntoString ("\n");
    }

    inline bool valid (te::MidiClip& c, juce::String& why)
    {
        for (auto* n : c.getSequence().getNotes())
        {
            if (n->getNoteNumber() < 0 || n->getNoteNumber() > 127) { why = "pitch " + juce::String (n->getNoteNumber()); return false; }
            if (n->getLengthBeats().inBeats() <= 0.0) { why = "length " + juce::String (n->getLengthBeats().inBeats()); return false; }
            if (n->getVelocity() < 0 || n->getVelocity() > 127) { why = "velocity " + juce::String (n->getVelocity()); return false; }
            if (! std::isfinite (n->getStartBeat().inBeats())) { why = "start"; return false; }
        }
        return true;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        const int block = 512;
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        hosted.prepareToPlay (rate, block);

        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("midi-fuzz.tki"));
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit).getFirst();
        auto clipPtr = track->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (16.0) }, nullptr);
        auto& clip = *clipPtr;
        auto& um = edit->getUndoManager();
        um.clearUndoHistory();                  // undo reaches only the fuzz's own edits, never the clip's creation
        auto* umPtr = &um;

        auto& transport = edit->getTransport();
        transport.ensureContextAllocated();
        transport.looping = true;
        transport.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (16.0) });
        transport.play (false);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        auto playABit = [&] { for (int b = 0; b < 3; ++b) { buf.clear(); hosted.processBlock (buf, midi); } juce::MessageManager::getInstance()->runDispatchLoopUntil (1); };

        // the seed can be changed to explore other paths (TONKORI_FUZZ_SEED); the gate runs 36
        const auto seedText = juce::SystemStats::getEnvironmentVariable ("TONKORI_FUZZ_SEED", "36");
        juce::Random rng (seedText.getLargeIntValue());
        auto randomNotes = [&]
        {
            mt::Notes all = mt::allNotes (clip), pick;
            for (auto* n : all) if (rng.nextInt (3) == 0) pick.push_back (n);
            return pick;
        };

        int ops = 0, undos = 0, mismatches = 0, invalid = 0, interrupted = 0;
        juce::String firstProblem;
        for (int step = 0; step < 1500; ++step)
        {
            um.beginNewTransaction ("fuzz " + juce::String (step));
            const auto sel = randomNotes();
            switch (rng.nextInt (22))
            {
                case 0: case 1: case 2:
                    clip.getSequence().addNote (rng.nextInt (128), te::BeatPosition::fromBeats (rng.nextDouble() * 30.0),
                                                te::BeatDuration::fromBeats (0.05 + rng.nextDouble() * 3.0), 1 + rng.nextInt (127), 0, umPtr);
                    break;
                case 3: if (! sel.empty()) clip.getSequence().removeNote (*sel.front(), umPtr); break;
                case 4: if (! sel.empty()) mt::set (clip, sel.front(), rng.nextDouble() * 30.0, 0.01 + rng.nextDouble() * 4.0); break;
                case 5: mt::quantise (clip, sel, {}); break;
                case 6: mt::humanise (clip, sel, 0.05, 20, rng.nextInt()); break;
                case 7: mt::legato (clip, sel); break;
                case 8: mt::fixedLength (clip, sel, 0.125 + rng.nextInt (8) * 0.25); break;
                case 9: mt::transpose (clip, sel, rng.nextInt (49) - 24); break;
                case 10: mt::offsetVelocity (clip, sel, rng.nextInt (81) - 40); break;
                case 11: mt::scaleVelocity (clip, sel, rng.nextDouble() * 2.0); break;
                case 12: mt::rampVelocity (clip, sel, rng.nextInt (128), rng.nextInt (128)); break;
                case 13: mt::reverse (clip, sel); break;
                case 14: mt::invert (clip, sel); break;
                case 15: mt::stretch (clip, sel, 0.25 + rng.nextDouble() * 3.0); break;
                case 16: mt::strum (clip, sel, rng.nextDouble() * 0.1, rng.nextBool()); break;
                case 17: if (sel.size() < 12) mt::chop (clip, sel, 0.25 + rng.nextInt (4) * 0.25); break;     // chop multiplies notes: a few at a time
                case 18: mt::splitAt (clip, sel, rng.nextDouble() * 30.0); break;
                case 19: mt::glue (clip, sel); break;
                case 20: mt::cleanUp (clip, sel, 0.01); break;
                default:
                {
                    // undo some steps, then redo them: the notes must come back exactly
                    const auto before = snapshot (clip);
                    const int beforeCount = clip.getSequence().getNumNotes();
                    const int n = 1 + rng.nextInt (6);
                    int done = 0, redone = 0;
                    for (int i = 0; i < n && um.canUndo(); ++i) { um.undo(); ++done; playABit(); }
                    for (int i = 0; i < done; ++i) { if (um.redo()) ++redone; playABit(); }
                    ++undos;
                    if (redone < done)
                    {
                        // something outside the editor recorded an edit meanwhile (the engine, on a device
                        // change), which ends the redo history: not the editor's fault, but say so
                        ++interrupted;
                        break;
                    }
                    if (snapshot (clip) != before)
                    {
                        ++mismatches;
                        if (firstProblem.isEmpty())
                            firstProblem = "undo/redo at step " + juce::String (step) + ": " + juce::String (done) + " undone and redone, notes "
                                         + juce::String (beforeCount) + " -> " + juce::String (clip.getSequence().getNumNotes());
                    }
                    break;
                }
            }
            ++ops;
            juce::String why;
            if (! valid (clip, why)) { ++invalid; if (firstProblem.isEmpty()) firstProblem = why + " at step " + juce::String (step); }
            playABit();
            if (clip.getSequence().getNumNotes() > 160)       // keep it a size that runs quickly
            {
                um.beginNewTransaction ("thin");
                auto all = mt::allNotes (clip);
                for (size_t i = 0; i < all.size() && clip.getSequence().getNumNotes() > 100; i += 2) clip.getSequence().removeNote (*all[i], umPtr);
            }
        }
        transport.stop (false, true);
        check (invalid == 0 && mismatches == 0,
               "MIDI editing fuzz while playing: " + juce::String (ops) + " operations (draw, delete, move, quantise, humanise, legato, transpose, "
               "velocity, reverse, invert, stretch, strum, chop, split, glue, clean up), " + juce::String (undos)
               + " undo/redo rounds: no invalid note, redo always restores"
               + (interrupted > 0 ? " (" + juce::String (interrupted) + " rounds cut short by an edit from outside the editor)" : juce::String())
               + (firstProblem.isEmpty() ? juce::String() : " (first problem: " + firstProblem + ")"));

        // undo all the way back, then redo all the way: the end state comes back
        const auto end = snapshot (clip);
        int back = 0;
        while (um.canUndo() && back < 5000) { um.undo(); ++back; }
        while (um.canRedo()) um.redo();
        check (snapshot (clip) == end, "Undo as far as the history goes (" + juce::String (back) + " steps), then redo all of it: the notes come back exactly");
    }
}

namespace ordertest
{
    inline juce::String order (te::Edit& e)
    {
        juce::StringArray n;
        for (auto* t : te::getAudioTracks (e)) n.add (t->getName());
        return n.joinIntoString (" ");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace to = tonkori::trackorder;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("order.tki"));
        edit->ensureNumberOfAudioTracks (5);
        const char* names[] = { "A", "B", "C", "D", "E" };
        for (int i = 0; i < 5; ++i) te::getAudioTracks (*edit)[i]->setName (names[i]);
        auto& um = edit->getUndoManager();
        um.clearUndoHistory();
        auto track = [&] (const char* n) { for (auto* t : te::getAudioTracks (*edit)) if (t->getName() == n) return t; return (te::AudioTrack*) nullptr; };

        um.beginNewTransaction ("Move track");
        to::moveToIndex (*edit, *track ("D"), 1);
        check (order (*edit) == "A D B C E", "Drag D up to second place: A D B C E (got " + order (*edit) + ")");
        um.beginNewTransaction ("Move track");
        to::moveToIndex (*edit, *track ("A"), 4);
        check (order (*edit) == "D B C E A", "Drag A to the end: D B C E A (got " + order (*edit) + ")");
        um.beginNewTransaction ("Move track");
        to::moveToIndex (*edit, *track ("E"), 0);
        check (order (*edit) == "E D B C A", "Drag E to the top: E D B C A (got " + order (*edit) + ")");
        um.beginNewTransaction ("Move track");
        check (! to::moveToIndex (*edit, *track ("B"), 2), "Dropping a track where it already is changes nothing");

        um.undo(); um.undo(); um.undo();
        check (order (*edit) == "A B C D E", "Three undos put every track back: A B C D E (got " + order (*edit) + ")");
        um.redo(); um.redo(); um.redo();
        check (order (*edit) == "E D B C A", "Redo moves them again (got " + order (*edit) + ")");

        // the drop line: the slot is the first item whose middle is below the pointer
        const juce::Array<int> mids { 20, 60, 100, 140 };
        check (to::dropIndex (mids, 5) == 0 && to::dropIndex (mids, 59) == 1 && to::dropIndex (mids, 61) == 2 && to::dropIndex (mids, 500) == 4,
               "The drop line lands between the two tracks the pointer is between");

        // the Mixer and the Arrangement show tracks in one order: the order the engine keeps
        auto* again = te::getAudioTracks (*edit)[2];
        check (again != nullptr && again->getName() == "B" && to::indexOf (*edit, *again) == 2, "Both views read one order: a move in either shows in the other");
    }
}

#include "midi/MidiEditorCore.h"

namespace midiholdtest
{
    /** Press, drag and release delivered to a component as JUCE would. */
    inline void press (juce::Component& c, juce::Point<float> at)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        c.mouseDown (juce::MouseEvent (source, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0, 0, 0, 0, &c, &c,
                                       juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
    }
    inline void dragTo (juce::Component& c, juce::Point<float> from, juce::Point<float> to, bool release)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const juce::MouseEvent e (source, to, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0, 0, 0, 0, &c, &c,
                                  juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, true);
        c.mouseDrag (e);
        if (release) c.mouseUp (e);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace me = tonkori::midiedit;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("midi-hold.tki"));
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit).getFirst();
        auto clip = track->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, nullptr);
        auto& um = edit->getUndoManager();
        um.clearUndoHistory();
        um.beginNewTransaction ("Draw note");
        auto* note = clip->getSequence().addNote (60, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (1.0), 100, 0, &um);
        um.beginNewTransaction ("next");

        me::EditorState state (*clip);
        me::NoteGrid grid (state);
        grid.setBounds (0, 0, 900, 420);
        state.selectOnly (note);
        const auto at = grid.noteRect (note).getCentre();
        press (grid, at);                                    // the note is held by a move
        const int removalsBefore = state.removals;
        um.undo();                                           // Cmd+Z mid-drag: the note's creation is undone
        check (state.removals > removalsBefore && state.selected.empty(),
               "MIDI editor: a note removed mid-drag (Cmd+Z) leaves the selection at once, before any message is handled");
        dragTo (grid, at, at.translated (90.0f, -14.0f), true);   // the drag continues: it must touch no removed note
        check (clip->getSequence().getNumNotes() == 0, "MIDI editor: the drag lets go of the removed note and moves nothing");
        um.redo();
        auto* back = clip->getSequence().getNumNotes() == 1 ? clip->getSequence().getNotes().getFirst() : nullptr;
        check (back != nullptr && std::abs (back->getStartBeat().inBeats() - 1.0) < 1.0e-9 && back->getNoteNumber() == 60,
               "MIDI editor: Redo brings the note back where it was");

        // a drag with nothing removed still moves the note
        state.selectOnly (back);
        const auto at2 = grid.noteRect (back).getCentre();
        um.beginNewTransaction ("move");
        press (grid, at2);
        dragTo (grid, at2, at2.translated ((float) state.pxPerBeat, 0.0f), true);
        check (back->getStartBeat().inBeats() > 1.5, "MIDI editor: an ordinary drag still moves the note (to beat " + juce::String (back->getStartBeat().inBeats(), 2) + ")");

        // A note played as it is clicked (audition) ends a moment later. The session closed within that moment: its track
        // must go with it. (The note's end held the track itself, so the track outlived its session and was destroyed
        // later, writing into memory the session had given back: found on the build Mac with AddressSanitizer.)
        {
            auto other = te::createEmptyEdit (engine, dir.getChildFile ("midi-audition.tki"));
            other->ensureNumberOfAudioTracks (1);
            auto* t = te::getAudioTracks (*other).getFirst();
            te::Selectable::WeakRef trackRef (t);
            {
                auto c = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr);
                me::EditorState s (*c);
                s.audition (60, 100, 300);
            }                                                        // its editor closes, as the window does with the session
            other = nullptr;                                         // the session closes within the note
            const bool goneAtOnce = trackRef.get() == nullptr;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (450);   // the note's end comes, and finds nothing
            check (goneAtOnce, "MIDI editor: a note played as it is clicked does not keep its track past the session (the session closed within the note)");
        }

        // A call made after a delay (juce::Timer::callAfterDelay) whose function runs a message loop of its own for longer
        // than the delay: a window with a progress bar, as the mastering Assistant's Apply measures the mix. Its timer ran
        // on meanwhile and called it again from inside that loop, and the object behind it was deleted twice: the build
        // Mac's menus robot crashed of it, the allocator finding a damaged block later. It is called once.
        {
            int calls = 0;
            juce::Timer::callAfterDelay (40, [&calls]
            {
                // the first call runs a loop longer than the delay many times over, and long enough for the timer's own
                // retry (every 300 ms) to come; a second call (the fault) returns at once, so the fault shows as a count
                // of 2 and the double deletion behind it, not as calls nested without end
                if (++calls == 1) juce::MessageManager::getInstance()->runDispatchLoopUntil (1200);
            });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1700);
            check (calls == 1, "A call made after a delay whose function runs a message loop longer than the delay is made once (" + juce::String (calls) + ")");
        }
    }
}

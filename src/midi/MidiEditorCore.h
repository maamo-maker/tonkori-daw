#pragma once
// MIDI editor, part 1: shared state, ruler, keyboard, piano roll, velocity / controller lane.

#include "../ui/Motion.h"
#include <JuceHeader.h>
#include <unordered_map>
#include "midi/MidiTools.h"
#include "midi/MidiGrid.h"
#include "midi/NoteVariation.h"
#include "midi/MidiTools12.h"
#include "midi/MidiEdits.h"
#include "midi/ClipTime.h"
#include "midi/Chords.h"
#include "midi/Mpe.h"
#include "midi/NoteExpression.h"
#include "ui/Theme.h"
#include "ui/Material.h"
#include "ui/GridCue.h"
#include "ui/GridPull.h"
#include "ui/Wheel.h"
#include "ui/ContextMenu.h"

namespace te = tracktion;

namespace tonkori::midiedit
{
    using namespace tonkori::ui;
    namespace mt = tonkori::midi;

    /** The pencil of the Draw tool: on its button, and the pointer over the notes while it is on. Its tip is at the lower
        left, where it draws. (The owner, 30 Dec 2026: "make sure the pencil / draw function is present in the midi editor
        interface". The tool was there as a word, Draw, with a crosshair for a pointer.) */
    namespace pencil
    {
        struct Shape { juce::Path body, marks, lead; };
        inline Shape shape (juce::Rectangle<float> box)
        {
            const float size = juce::jmin (box.getWidth(), box.getHeight()), k = 0.70710678f;
            const juce::Point<float> at (box.getCentreX() - size * 0.5f, box.getCentreY() - size * 0.5f);
            // along the pencil from its tip (0.06, 0.94) up to the right; across it, half its width
            auto p = [&] (float along, float across) { return at + juce::Point<float> (0.06f + (along + across) * k, 0.94f - (along - across) * k) * size; };
            const float half = 0.135f, cone = 0.30f, band = 0.88f, end = 1.10f;
            Shape s;
            s.body.startNewSubPath (p (0.0f, 0.0f));
            s.body.lineTo (p (cone, half)); s.body.lineTo (p (end, half)); s.body.lineTo (p (end, -half)); s.body.lineTo (p (cone, -half));
            s.body.closeSubPath();
            s.marks.startNewSubPath (p (cone, half)); s.marks.lineTo (p (cone, -half));
            s.marks.startNewSubPath (p (band, half)); s.marks.lineTo (p (band, -half));
            s.lead.addTriangle (p (0.0f, 0.0f), p (0.12f, 0.054f), p (0.12f, -0.054f));
            return s;
        }
        /** Thin strokes in one ink, as the app's other small drawings are. */
        inline void draw (juce::Graphics& g, juce::Rectangle<float> box, juce::Colour ink)
        {
            const auto s = shape (box);
            g.setColour (ink);
            g.strokePath (s.body, juce::PathStrokeType (1.15f, juce::PathStrokeType::mitered));
            g.strokePath (s.marks, juce::PathStrokeType (1.0f));
            g.fillPath (s.lead);
        }
        /** The pointer: light with a dark edge, to be seen on any ground; it points with its tip. */
        inline juce::MouseCursor cursor()
        {
            static const juce::MouseCursor made = []
            {
                constexpr int points = 24;
                constexpr float scale = 2.0f;
                juce::Image img (juce::Image::ARGB, (int) (points * scale), (int) (points * scale), true);
                {
                    juce::Graphics g (img);
                    g.addTransform (juce::AffineTransform::scale (scale));
                    const auto s = shape (juce::Rectangle<float> (1.5f, 1.5f, (float) points - 3.0f, (float) points - 3.0f));
                    g.setColour (juce::Colours::white);
                    g.fillPath (s.body);
                    g.setColour (juce::Colour (0xff101010));
                    g.strokePath (s.body, juce::PathStrokeType (1.4f, juce::PathStrokeType::mitered));
                    g.strokePath (s.marks, juce::PathStrokeType (1.1f));
                    g.fillPath (s.lead);
                }
                const auto tip = shape (juce::Rectangle<float> (1.5f, 1.5f, (float) points - 3.0f, (float) points - 3.0f)).body.getPointAlongPath (0.0f);
                return juce::MouseCursor (juce::ScaledImage (img, scale), tip.roundToInt());
            }();
            return made;
        }
    }

    /** A button with a small drawing before its word (the pencil on Draw). Its plate and its word are the theme's. */
    class GlyphButton : public juce::TextButton
    {
    public:
        using juce::TextButton::TextButton;
        std::function<void (juce::Graphics&, juce::Rectangle<float>, juce::Colour)> glyph;
        static constexpr int mark = 12, gap = 4;

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            if (! glyph) { juce::TextButton::paintButton (g, over, down); return; }
            auto& look = getLookAndFeel();
            look.drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId), over, down);
            {
                juce::Graphics::ScopedSaveState keep (g);
                g.setOrigin ((mark + gap) / 2, 0);                  // the word a little to the right: the drawing and it are centred together
                look.drawButtonText (g, *this, over, down);
            }
            // the drawing in the word's own ink (the theme's: chosen by contrast on a lit button)
            const auto seen = colours::panel.overlaidWith (getToggleState() ? findColour (buttonOnColourId) : findColour (buttonColourId));
            auto ink = getToggleState() ? colours::onFill (seen) : findColour (textColourOffId);
            if (! getToggleState() && contrastRatio (ink, seen) < 3.0) ink = colours::onFill (seen);
            const float word = juce::GlyphArrangement::getStringWidth (look.getTextButtonFont (*this, getHeight()), getButtonText());
            const float wordX = ((float) getWidth() - word) * 0.5f + (float) ((mark + gap) / 2);
            glyph (g, { wordX - (float) (gap + mark), ((float) getHeight() - (float) mark) * 0.5f - 0.5f, (float) mark, (float) mark }, ink);
        }
    };

    enum class Tool { select, draw, erase, split };
    enum class View { piano, drums, score };

    /** What Quantise does (gridIndex -1: to the editor's grid), and how far Humanise goes. */
    struct QuantiseSettings { int gridIndex = -1; bool starts = true, ends = false; double amount = 1.0; double swing = 0.0; };
    struct HumaniseSettings { double ms = 12.0; int velocity = 12; };

    //==============================================================================
    /** Everything the editor's views share: the clip, selection, grid, scale, zoom and scroll. */
    struct EditorState : public juce::ChangeBroadcaster, private juce::ValueTree::Listener, private juce::AsyncUpdater
    {
        explicit EditorState (te::MidiClip& c) : clip (&c), edit (c.edit), clipState (c.state)
        {
            listenTo (c);
            sourceID = te::createUniqueMPESourceID();
            // start the view on the clip
            viewStart = juce::jmax (0.0, heardBeats().getStart() - 0.5);
            int lo = 127, hi = 0;
            for (auto* n : c.getSequence().getNotes()) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
            topPitch = hi >= lo ? juce::jmin (127, hi + 6) : 84;
            readScale();
            // the grid as this clip had it when it was last open (midi/MidiGrid.h)
            if (const auto had = mt::GridMemory::get().of (c)) { gridIndex = mt::clampedGrid (had->index); snap = had->snap; adaptive = had->adaptive; adaptiveStep = had->adaptiveStep; }
            keptGrid = gridChoice();
            left = ! inSession (c);
        }
        ~EditorState() override { for (auto* v : listened) v->removeListener (this); }

        /** Whether a clip is in the session: its state hangs under the session's. Deleting the clip or its track, or
            undoing its making, takes it out; the engine keeps the object for as long as anything holds it. */
        bool inSession (te::MidiClip& c) const { return c.state.getRoot() == edit.state; }
        /** The clip in front has left the session, and no other open clip could take its place. The editor then touches
            nothing: its host closes it (MidiEditor::onGone). Should the clip come back first (Undo), it works again. */
        bool gone() const { return left; }

        te::MidiClip::Ptr clip;                       // the clip in front: the one being edited
        std::vector<te::MidiClip::Ptr> others;        // Live 11/12 multi-clip editing: the other clips opened with it
        int together = 0;                             // (inside inEach: 1 before its step of Undo began, 2 after)
        te::MidiClip* hoverClip = nullptr;            // with Focus on, the other clip under the mouse (compared, never read)
        bool focus = false;                           // N: only the front clip's notes can be touched
        te::Edit& edit;
        juce::ValueTree clipState;
        std::set<te::MidiNote*> selected;
        Tool tool = Tool::select;
        View view = View::piano;
        int gridIndex = 4;          // 1/16
        bool snap = true, ghosts = true;
        static inline bool fold = false, foldToScale = false;     // only the pitches in use, or the scale's rows: for every clip opened
        notes::Scale scale;         // key and scale: row shading, snapping, chords, score key
        double pxPerBeat = 90.0, viewStart = 0.0;    // edit beats at the left edge
        int topPitch = 84;
        float rowH = 14.0f;
        te::MidiNote* hovered = nullptr;                // the note whose cap in the lane is under the mouse (compared, never read)
        enum class Held { none, start, end, loop };
        Held picked = Held::none;                        // the clip's edge, or its loop, picked in the ruler: the arrows move it
        int hoverGroup = 0;                             // the probability group of the note under the mouse
        int pointerPitch = -1;                          // the row under the pointer in the notes: it is lit, and its key (-1: none)
        std::function<void (int was, int now)> pointerRowChanged;      // the keys': they draw the two keys again
        static constexpr double noBeat = -1.0e9;
        double soundingBeat = noBeat;                   // while it plays: the clip's beat under the playhead; the notes it is in give light
        bool sounds (te::MidiNote& n) const { return soundingBeat > noBeat * 0.5 && ! n.isMute() && mt::start (&n) <= soundingBeat && soundingBeat < mt::start (&n) + mt::length (&n); }
        int lane2 = -2;             // the second lane, when it is shown: chance to begin with
        int lane = -1;              // -1 velocity, -2 chance, -3 release velocity, else MidiControllerEvent type (CC number or special)
        double lastLength = 0.25;   // length of the last note drawn or resized
        te::MPESourceID sourceID;
        std::function<void (te::TimePosition)> locate;     // the app's: the cursor and the playhead go to a time (it refuses while recording)
        // the app's: the cursor put somewhere (what plays plays on), where it is, whether the view follows what plays, and that
        // a hand has moved the view or a note, so it stops following until Stop
        std::function<void (te::TimePosition)> placeCursor;
        std::function<te::TimePosition()> cursorTime;
        std::function<bool()> following;
        std::function<void()> handMoved;
        static inline bool preview = true;             // notes clicked, drawn and moved are heard
        static inline bool groupsPlayAll = false;      // the kind of probability group made last: one of its notes plays, or all or none
        static inline bool pitchLock = false;          // Draw keeps to the row it began in (Opt while drawing: the other way)
        bool adaptive = false;                         // the grid follows the zoom (Cmd-5); Cmd-1 and -2 then make it closer or wider
        int adaptiveStep = 0;
        std::optional<juce::Range<double>> timeSel;   // edit beats: the marquee's span (Fit to Time Range, Split, the stretch markers)
        float viewWidth = 800.0f, viewHeight = 400.0f; // the note area, for fitting
        bool highlightScale = true;                    // K: scale rows shaded
        mt::DrawShape drawShape = mt::DrawShape::free; // what a drag in the lane draws (Cubase's line tools)
        // view preferences, kept for every editor this session: note colours (0 track, 1 velocity, 2 pitch), chord names
        static inline int colourMode = 0;
        static inline bool showChords = true;

        // Quantise settings (Cmd-Shift-U, the toolbar, the right-click menu), applied by Cmd-U. gridIndex -1: the editor's grid.
        // One set for every editor, as Fold and Hear are: they were forgotten whenever another clip was opened
        using Quantise = QuantiseSettings;
        static inline Quantise quantise;
        // Humanise as it was last asked for (the right-click menu's own line repeats it)
        using Humanise = HumaniseSettings;
        static inline Humanise humanise;

        static constexpr int laneVelocity = -1, laneChance = -2, laneRelease = -3,
                             laneBend = -4, laneSlide = -5, lanePressure = -6;          // each note's own (ExpressionLane.h)

        // Step input (Logic, Cubase): played notes are written at the step cursor (edit beats), which then moves on
        bool stepInput = false;
        double stepCursor = 0.0;

        /** After notes' chances, ranges or groups change: tells the engine to roll variations (or stop). */
        void variationChanged() { notevar::refresh (*clip); }

        /** Shows the whole clip across the note area's width. */
        void fitTime()
        {
            const auto cb = heardBeats();
            const double len = juce::jmax (1.0, cb.getLength());
            pxPerBeat = juce::jlimit (4.0, 2000.0, (double) viewWidth / (len * 1.04));
            viewStart = cb.getStart() - len * 0.02;
            changed();
        }

        /** Shows the clip's pitches (with a little room) down the note area's height. */
        void fitPitches()
        {
            int lo = 127, hi = 0;
            for (auto* n : seq().getNotes()) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
            if (hi < lo) { lo = 48; hi = 72; }
            fitRows (lo - 2, hi + 2);
        }

        void fitRows (int lo, int hi)
        {
            const auto r = rows();
            int count = 0;
            for (int p : r) if (p >= lo && p <= hi) ++count;
            rowH = juce::jlimit (5.0f, 40.0f, viewHeight / (float) juce::jmax (1, count));
            topPitch = juce::jlimit (0, 127, hi);
            changed();
        }

        /** Z: the selection (or the time selection) fills the view. */
        void zoomToSelection()
        {
            auto sel = selection();
            juce::Range<double> span;
            int lo = 127, hi = 0;
            if (! sel.empty())
            {
                const auto sp = mt::span (sel);
                span = { editBeatOf (sp.getStart()), editBeatOf (sp.getEnd()) };
                for (auto* n : sel) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
            }
            else if (timeSel) span = *timeSel;
            else { fitTime(); return; }
            const double len = juce::jmax (grid(), span.getLength());
            pxPerBeat = juce::jlimit (4.0, 2000.0, (double) viewWidth / (len * 1.1));
            viewStart = span.getStart() - len * 0.05;
            if (hi >= lo) fitRows (lo - 1, hi + 1); else changed();
        }

        void zoomBy (double factor, double anchorEditBeat)
        {
            const double x = (anchorEditBeat - viewStart) * pxPerBeat;
            pxPerBeat = juce::jlimit (4.0, 2000.0, pxPerBeat * factor);
            viewStart = anchorEditBeat - x / pxPerBeat;
            changed();
        }

        te::MidiList& seq() { return clip->getSequence(); }
        // Build 63: notes heard from the editor (clicked keys, drawn notes), so the keyboard can show them going down
        std::array<double, 128> auditionUntil {};
        std::array<juce::uint8, 128> auditionVelocity {};
        juce::UndoManager* um() { return &edit.getUndoManager(); }
        double grid() const { return adaptive ? adaptiveGrid() : gridBeatsOf (gridIndex); }
        /** A value of the grid's list in beats: a bar is as long as the clip's metre makes it (it was four beats in any). */
        double gridBeatsOf (int index) const
        {
            const auto& g = mt::grids()[(size_t) mt::clampedGrid (index)];
            return g.bars > 0 ? (double) g.bars * barBeats() : g.beats;
        }
        /** The closest straight division whose lines stand 16 pixels apart or more; wider or closer by the steps asked for. */
        double adaptiveGrid() const { return mt::adaptiveGridBeats (pxPerBeat, adaptiveStep, barBeats()); }
        juce::String gridName() const { return adaptive ? mt::gridNameFor (grid(), barBeats()) : juce::String (mt::grids()[(size_t) mt::clampedGrid (gridIndex)].name); }
        /** The lines the views draw for the grid: its own, or wider ones when those would stand too close (midi/MidiGrid.h). */
        double shownGrid() const { return mt::shownGrid (grid(), pxPerBeat, barBeats()); }
        /** What Quantise moves notes to: the value chosen for it, or the editor's grid. */
        double quantiseBeats() const { return quantise.gridIndex < 0 ? grid() : gridBeatsOf (quantise.gridIndex); }
        juce::String quantiseName() const { return quantise.gridIndex < 0 ? gridName() : juce::String (mt::grids()[(size_t) mt::clampedGrid (quantise.gridIndex)].name); }

        mt::GridChoice gridChoice() const { return { gridIndex, snap, adaptive, adaptiveStep }; }
        /** A value of the list chosen: Snap on, and the grid no longer following the zoom. */
        void chooseGrid (int index) { gridIndex = mt::clampedGrid (index); snap = true; adaptive = false; adaptiveStep = 0; changed(); }
        /** The grid following the zoom: 2 widest, 0 medium, -2 narrowest. */
        void chooseAdaptive (int step) { adaptive = true; snap = true; adaptiveStep = step; changed(); }

        /** The cursor, in edit beats: where Play, Paste and Split begin. */
        double cursorBeat() const { return shownBeat (edit.tempoSequence.toBeats (cursorTime ? cursorTime() : edit.getTransport().getPosition()).inBeats()); }
        void cursorTo (double editBeat)
        {
            const auto t = edit.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, editBeat)));
            if (placeCursor) placeCursor (t);
            else if (! edit.getTransport().isPlaying()) edit.getTransport().setPosition (t);
        }
        /** A hand on the view, or on a note, while it plays. */
        void hand() { if (handMoved) handMoved(); }

        /** Where the view was before each zoom of the keyboard's: X goes back one, and at the end of them shows the whole clip. */
        struct ZoomState { double pxPerBeat, viewStart; int topPitch; float rowH; };
        std::vector<ZoomState> zoomsBefore;
        void keepZoom() { zoomsBefore.push_back ({ pxPerBeat, viewStart, topPitch, rowH }); if (zoomsBefore.size() > 30) zoomsBefore.erase (zoomsBefore.begin()); }
        void zoomBack()
        {
            if (zoomsBefore.empty()) { fitTime(); fitPitches(); return; }
            const auto z = zoomsBefore.back();
            zoomsBefore.pop_back();
            pxPerBeat = z.pxPerBeat; viewStart = z.viewStart; topPitch = z.topPitch; rowH = z.rowH;
            changed();
        }
        double contentStart() const { return mt::contentStart (*clip); }
        double editBeatOf (double contentBeat) const { return contentBeat + contentStart(); }
        double contentBeatOf (double editBeat) const { return editBeat - contentStart(); }
        double barBeats() const { return (double) edit.tempoSequence.getTimeSigAt (clip->getPosition().getStart()).numerator; }
        juce::Range<double> clipBeats() const
        {
            const auto p = clip->getPosition();
            return { edit.tempoSequence.toBeats (p.getStart()).inBeats(), edit.tempoSequence.toBeats (p.getEnd()).inBeats() };
        }

        double snapEditBeat (double b, bool force = false) const
        {
            if (! snap && ! force) return b;
            return std::round (b / grid()) * grid();
        }

        /** Selected notes that still exist (undo can remove notes under us). */
        mt::Notes selection()
        {
            mt::Notes out;
            for (auto* n : seq().getNotes()) if (selected.count (n)) out.push_back (n);
            return out;
        }
        bool isSelected (te::MidiNote* n) const { return selected.count (n) > 0; }
        void selectOnly (te::MidiNote* n) { selected.clear(); if (n) selected.insert (n); notesChanged(); }
        void selectAll() { selected.clear(); for (auto* c : edited()) for (auto* n : c->getSequence().getNotes()) selected.insert (n); notesChanged(); }

        //==============================================================================
        // Several clips open together. Unless Focus is on, what is done to the selected notes is done in every clip that has some.

        /** The clips whose notes can be touched: the one in front, and the others unless Focus is on. */
        std::vector<te::MidiClip*> edited() const
        {
            std::vector<te::MidiClip*> v { clip.get() };
            if (! focus) for (auto& o : others) if (o != nullptr) v.push_back (o.get());
            return v;
        }
        te::MidiClip& clipOf (te::MidiNote& n) const
        {
            const auto list = n.state.getParent();
            for (auto& o : others) if (o != nullptr && o->getSequence().state == list) return *o;
            return *clip;
        }
        /** Where a note begins in the session, in beats, whichever clip it is in. */
        double beatOf (te::MidiNote& n) const { return mt::start (&n) + mt::contentStart (clipOf (n)); }
        /** The selected notes of every clip that can be touched. */
        mt::Notes selectionAll() const
        {
            mt::Notes out;
            if (! selected.empty()) for (auto* c : edited()) for (auto* n : c->getSequence().getNotes()) if (selected.count (n)) out.push_back (n);
            return out;
        }
        /** The clip a new note at this beat belongs to: the one in front if it reaches there, else another that does. */
        te::MidiClip& clipAt (double editBeat) const
        {
            auto has = [&] (te::MidiClip& c) { const auto h = mt::heard (c); const double b = editBeat - mt::contentStart (c); return b >= h.getStart() - 1.0e-9 && b < h.getEnd() - 1.0e-9; };
            if (! has (*clip)) for (auto* c : edited()) if (has (*c)) return *c;
            return *clip;
        }
        void removeNote (te::MidiNote& n) { clipOf (n).getSequence().removeNote (n, um()); }

        /** Does something once for each clip that has selected notes (all of them when no note is selected anywhere), that clip
            in front meanwhile and its own notes the selection. One step of Undo. */
        template <typename Do> void inEach (Do&& act)
        {
            const auto all = edited();
            if (all.size() < 2) { act(); return; }
            std::vector<std::pair<te::MidiClip*, std::set<te::MidiNote*>>> work;
            for (auto* c : all)
            {
                std::set<te::MidiNote*> own;
                for (auto* n : c->getSequence().getNotes()) if (selected.count (n)) own.insert (n);
                if (! own.empty() || selected.empty()) work.push_back ({ c, own });
            }
            const auto front = clip;
            const auto key = scale;
            std::set<te::MidiNote*> after;
            together = 1;
            for (auto& [c, own] : work)
            {
                clip = c;
                selected = own;
                act();
                after.insert (selected.begin(), selected.end());
            }
            together = 0;
            clip = front;
            scale = key;
            selected = after;
            dropVanishedFromSelection();
            changed();
        }
        void clearSelection() { if (selected.empty()) return; selected.clear(); notesChanged(); }

        /** Anything may have changed (the zoom, the scroll, a setting, a tool's work): every view is drawn again. */
        void changed()
        {
            if (const auto g = gridChoice(); ! (g == keptGrid) && clip != nullptr) { keptGrid = g; mt::GridMemory::get().keep (*clip, g); }
            redraw.everything = true;
            sendChangeMessage();
        }
        /** Notes or their selection changed, and nothing else: each view redraws only what differs from what it shows. */
        void notesChanged() { if (! others.empty()) redraw.everything = true; sendChangeMessage(); }
        /** The mouse's: every view shows what this event changed now, not a message or two later. */
        void showNow()
        {
            if (isUpdatePending()) { cancelPendingUpdate(); if (std::exchange (sessionCheck, false)) checkSession(); dropVanishedFromSelection(); }
            sendSynchronousChangeMessage();
        }
        /** What a message asks of the views beside the notes they find changed themselves. */
        struct Redraw { bool everything = false, controllers = false; };
        Redraw takeRedraw() { return std::exchange (redraw, {}); }

        /** A step of a drag that changed notes: the engine builds its playback again once the mouse rests (or lets go), not
            at every step, which held each step back by as long as the whole session takes to build. */
        void dragStep()
        {
            if (held == nullptr) held = std::make_unique<te::TransportControl::ReallocationInhibitor> (edit.getTransport());
            rest.startTimer (restMs);
        }
        void dragEnd() { rest.stopTimer(); held.reset(); }
        bool holdsPlayback() const { return held != nullptr; }
        static constexpr int restMs = 150;

        /** Brings another of the open clips to the front (clicking one of its notes does). */
        void open (te::MidiClip& c)
        {
            if (&c == clip.get() || others.size() >= 7 || std::any_of (others.begin(), others.end(), [&c] (auto& o) { return o.get() == &c; })) return;
            if (! inSession (c)) return;                        // (a clip that has left the session is not worked on: checkSession)
            others.push_back (&c);
            listenTo (c);
            changed();
        }
        void setForeground (te::MidiClip& c)
        {
            if (&c == clip.get()) return;
            auto it = std::find_if (others.begin(), others.end(), [&c] (const te::MidiClip::Ptr& p) { return p.get() == &c; });
            if (it == others.end()) return;
            *it = clip;
            clip = &c;
            clipState = c.state;                                // (every open clip is listened to, whichever is in front: listenTo)
            readScale();
            selected.clear();
            picked = Held::none;
            ++notesVersion;
            changed();
        }

        struct ColourOf
        {
            juce::Colour colour;
            ColourOf (te::MidiClip& c, te::Edit& e)
            {
                colour = colours::accent;
                if (auto* t = dynamic_cast<te::AudioTrack*> (c.getTrack()))
                    colour = colours::trackColourFor (t->getColour(), (int) t->state.getProperty ("tkColourSlot", -1), juce::jmax (0, te::getAudioTracks (e).indexOf (t)));
            }
        };

        /** Every open clip, front first. */
        std::vector<te::MidiClip*> allClips()
        {
            std::vector<te::MidiClip*> v { clip.get() };
            for (auto& o : others) if (o != nullptr) v.push_back (o.get());
            return v;
        }

        void begin (const juce::String& what)
        {
            if (together > 1) return;                       // (one step for all the clips)
            edit.getUndoManager().beginNewTransaction (what);
            if (together == 1) together = 2;
        }

        /** Plays a note on the clip's track (instrument) briefly. */
        void audition (int pitch, int velocity = 100, int ms = 260)
        {
            if (pitch >= 0 && pitch < 128)
            {
                auditionUntil[(size_t) pitch] = juce::Time::getMillisecondCounterHiRes() * 0.001 + ms * 0.001;
                auditionVelocity[(size_t) pitch] = (juce::uint8) juce::jlimit (1, 127, velocity);
            }
            if (! preview) return;
            if (auto* t = clip->getAudioTrack())
            {
                t->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) juce::jlimit (1, 127, velocity)), sourceID);
                // The note's end is sent later to the track if it is still there. A weak reference: a strong one kept
                // the track alive past its session when the session closed within the note (it was then destroyed after
                // its session, writing into memory the session had given back)
                te::Selectable::WeakRef wt (t);
                const auto src = sourceID;
                juce::Timer::callAfterDelay (ms, [wt, pitch, src]
                {
                    if (auto* tr = dynamic_cast<te::AudioTrack*> (wt.get()))
                        tr->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, pitch), src);
                });
            }
        }

        /** Rows shown in the piano roll, top to bottom (all 128 pitches, or only the used ones). Worked out when what they
            depend on changes, and kept: a click asks for them once for every note it looks at. */
        const std::vector<int>& rows()
        {
            const RowsKey key { foldToScale && scale.type != 0 ? 1 : fold ? 2 : 0, scale.root, scale.type, notesVersion };
            if (! keptRows.empty() && key == rowsKey) return keptRows;
            rowsKey = key;
            keptTop = -1;
            ++timesRowsWorkedOut;
            const auto before = std::exchange (keptRows, {});
            if (key.kind == 1)
            {
                for (int p = 127; p >= 0; --p) if (inScale (p)) keptRows.push_back (p);
            }
            else if (key.kind == 2)
            {
                std::array<bool, 128> used {};
                for (auto* n : seq().getNotes()) used[(size_t) juce::jlimit (0, 127, n->getNoteNumber())] = true;
                for (auto& o : others) if (o != nullptr) for (auto* n : o->getSequence().getNotes()) used[(size_t) juce::jlimit (0, 127, n->getNoteNumber())] = true;
                for (int p = 127; p >= 0; --p) if (used[(size_t) p]) keptRows.push_back (p);
                if (keptRows.empty()) keptRows.push_back (60);
            }
            else for (int p = 127; p >= 0; --p) keptRows.push_back (p);
            rowOf.fill (-1);
            for (int i = 0; i < (int) keptRows.size(); ++i) rowOf[(size_t) keptRows[(size_t) i]] = i;
            if (keptRows != before) ++rowsVersion;
            return keptRows;
        }
        /** The row a pitch is on, or -1. */
        int rowIndexOf (int pitch) { rows(); return pitch >= 0 && pitch < 128 ? rowOf[(size_t) pitch] : -1; }
        /** The row at the top of the view. */
        int topIndex()
        {
            const auto& r = rows();
            if (keptTop >= 0 && keptTopPitch == topPitch) return keptTop;
            keptTopPitch = topPitch;
            keptTop = 0;
            for (int i = 0; i < (int) r.size(); ++i) if (r[(size_t) i] <= topPitch) { keptTop = i; break; }
            return keptTop;
        }
        /** How often the rows were worked out (for the tests: once a change, never once a note). */
        int timesRowsWorkedOut = 0;
        /** Moves when the rows themselves differ (a folded view gains or loses one). */
        int rowsVersion = 0;
        /** Counts the changes to the front clip's notes: what is worked out from them is kept until it moves. */
        int notesVersion = 0;

        bool inScale (int pitch) const
        {
            const auto st = scale.steps();
            const int pc = ((pitch - scale.root) % 12 + 12) % 12;
            return std::find (st.begin(), st.end(), pc) != st.end();
        }

        // Build 63: the playhead as drawn this display frame (its glide, ui/Motion.h); below 0 when stopped
        double drawnPlayhead = -1.0;

        /** The playhead sent to a time from this editor: the arrangement's cursor goes with it, so the next Play starts there. */
        void goTo (te::TimePosition t)
        {
            if (locate) locate (t);
            else if (! edit.getTransport().isRecording()) edit.getTransport().setPosition (t);      // (moving it would end the take)
        }

        double playheadEditBeat() const
        {
            auto& t = edit.getTransport();
            const auto pos = t.isPlaying() && drawnPlayhead >= 0.0 ? te::TimePosition::fromSeconds (drawnPlayhead) : t.getPosition();
            return shownBeat (edit.tempoSequence.toBeats (pos).inBeats());
        }
        /** A beat of the session as the editor shows it: in a clip that repeats, in its first time round. */
        double shownBeat (double beat) const
        {
            if (auto l = mt::loopOf (*clip))
                if (const double base = editBeatOf (l->getStart()); beat >= base + l->getLength() && clipBeats().contains (beat)) return base + std::fmod (beat - base, l->getLength());
            return beat;
        }
        /** The clip's own key and scale; a clip that has none yet begins with the last one chosen in the session. */
        void readScale()
        {
            const auto& from = clipState.hasProperty (scaleProp) ? clipState : edit.state;
            scale.root = juce::jlimit (0, 11, (int) from.getProperty (keyProp, 0));
            scale.type = juce::jlimit (0, notes::Scale::types().size() - 1, (int) from.getProperty (scaleProp, 0));
        }
        void setScale (int root, int type)
        {
            if (root == scale.root && type == scale.type && clipState.hasProperty (scaleProp)) return;
            begin ("Scale");
            for (auto v : { clipState, edit.state }) { v.setProperty (keyProp, root, um()); v.setProperty (scaleProp, type, um()); }
            readScale();
            changed();
        }
        static inline const juce::Identifier keyProp { "tkKey" }, scaleProp { "tkScale" };

        /** How the rows are named: C# and the rest as they are, by the key, all sharps, all flats, both, or MIDI numbers. */
        enum class Names { asKey, sharps, flats, both, numbers };
        static inline Names names = Names::sharps;
        juce::String nameOf (int pitch) const
        {
            if (names == Names::numbers) return juce::String (pitch);
            const int pc = pitch % 12;
            using Sp = chords::Spelling;
            const bool minor = scale.type == 2 || scale.type == 3 || scale.type == 4 || scale.type == 5 || scale.type == 6 || scale.type == 9 || scale.type == 11 || scale.type == 12;
            const auto sharp = chords::pitchClassName (pc, Sp::sharps), flat = chords::pitchClassName (pc, Sp::flats);
            const auto octave = juce::String (pitch / 12 - 1);
            if (names == Names::both && sharp != flat) return sharp + "/" + flat + octave;
            const auto how = names == Names::flats ? Sp::flats : names == Names::asKey ? (scale.type == 0 ? Sp::common : chords::spellingForKey (scale.root, minor)) : Sp::sharps;
            return chords::pitchClassName (pc, how) + octave;
        }

        //==============================================================================
        // the clip itself: its edges, the part that repeats, its time

        /** The loop set (content beats). The notes stay where they are seen: the view moves with the content. */
        void placeLoop (juce::Range<double> content)
        {
            const double was = contentStart();
            mt::setLoop (*clip, content);
            viewStart += contentStart() - was;
            changed();
        }
        void toggleLoop()
        {
            begin (clip->isLooping() ? "Clip loop off" : "Clip loop on");
            const double was = contentStart();
            if (clip->isLooping()) mt::loopOff (*clip); else mt::setLoop (*clip, mt::heard (*clip));
            viewStart += contentStart() - was;
            changed();
        }
        void doubleLoop()
        {
            const auto l = mt::loopOf (*clip);
            if (! l) return;
            begin ("Double the loop");
            mt::duplicateTime (*clip, *l);
            changed();
        }
        /** The clip's start or end put at an edit beat; its notes stay where they sound. */
        void placeEdge (bool start, double editBeat)
        {
            const auto cb = clipBeats();
            auto time = [this] (double b) { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (b)); };
            if (start) clip->setStart (time (juce::jlimit (juce::jmax (0.0, clip->isLooping() ? 0.0 : contentStart()), cb.getEnd() - 1.0 / 16.0, editBeat)), true, false);
            else clip->setEnd (time (juce::jmax (cb.getStart() + 1.0 / 16.0, editBeat)), true);
            changed();
        }
        std::optional<juce::Range<double>> chosenTime() const
        {
            if (timeSel) return juce::Range<double> (contentBeatOf (timeSel->getStart()), contentBeatOf (timeSel->getEnd()));
            return {};
        }
        void duplicateTime()
        {
            const auto r = chosenTime();
            if (! r) return;
            begin ("Duplicate time");
            mt::duplicateTime (*clip, *r);
            timeSel = juce::Range<double> (timeSel->getEnd(), timeSel->getEnd() + mt::inContent (*r).getLength());          // the copy, to do it again
            changed();
        }
        void deleteTime()
        {
            const auto r = chosenTime();
            if (! r) return;
            begin ("Delete time");
            const double at = timeSel->getStart();
            mt::deleteTime (*clip, *r);
            timeSel.reset();
            cursorTo (at);
            changed();
        }
        /** Empty time: as long as the time selected, at its start; else a bar at the cursor. */
        void insertTime()
        {
            const auto r = chosenTime();
            begin ("Insert time");
            if (r) mt::insertTime (*clip, r->getStart(), r->getLength());
            else mt::insertTime (*clip, contentBeatOf (snapEditBeat (cursorBeat())), barBeats());
            changed();
        }
        /** Only the time selected is kept, or, with none, what is heard. */
        void crop()
        {
            begin ("Crop clip");
            const double was = contentStart();
            mt::crop (*clip, chosenTime().value_or (mt::heard (*clip)));
            viewStart += contentStart() - was;
            timeSel.reset();
            changed();
        }

        /** When none of the selected notes is in view, the view goes to them. */
        void showSelection()
        {
            const auto sel = selectionAll();
            if (sel.empty() || viewHeight < rowH || viewWidth < 1.0f) return;
            const int top = topIndex(), high = (int) (viewHeight / rowH);
            const double to = viewStart + viewWidth / pxPerBeat;
            bool rowsIn = false, timeIn = false;
            int highest = 0;
            double first = 1.0e12;
            for (auto* n : sel)
            {
                const int i = rowIndexOf (n->getNoteNumber());
                const double b = beatOf (*n);
                rowsIn = rowsIn || (i >= top && i < top + high);
                timeIn = timeIn || (b < to && b + mt::length (n) > viewStart);
                highest = juce::jmax (highest, n->getNoteNumber()); first = juce::jmin (first, b);
            }
            if (rowsIn && timeIn) return;
            if (! rowsIn) topPitch = juce::jlimit (0, 127, highest + 3);
            if (! timeIn) viewStart = first - 0.5;
            changed();
        }

        /** What is heard of the content, in edit beats: the clip from its start to its end, or the part that repeats. */
        juce::Range<double> heardBeats() const { const auto h = mt::heard (*clip); return { editBeatOf (h.getStart()), editBeatOf (h.getEnd()) }; }

    private:
        struct RowsKey
        {
            int kind = -1, root = 0, type = 0, notes = 0;
            bool operator== (const RowsKey& o) const
            {
                return kind == o.kind && (kind != 1 || (root == o.root && type == o.type)) && (kind != 2 || notes == o.notes);
            }
        } rowsKey;
        std::vector<int> keptRows;
        std::array<int, 128> rowOf {};
        int keptTop = -1, keptTopPitch = -1;
        Redraw redraw;
        mt::GridChoice keptGrid;                         // the grid as the clip's memory has it

        /** Every open clip is listened to through a handle of this editor's own, from the day it is opened to the editor's
            end. (The listener was put on the handle that names the clip in front, and on the other clips' own handles. When
            another clip came to the front, the first handle went with it: the clip that had been in front was heard no more,
            and the new one kept this editor on its own handle after the editor had closed. Its next change then called an
            editor that was no more.) */
        juce::OwnedArray<juce::ValueTree> listened;
        void listenTo (te::MidiClip& c)
        {
            for (auto* v : listened) if (*v == c.state) return;
            listened.add (new juce::ValueTree (c.state))->addListener (this);
        }
        void listenNoMore (te::MidiClip& c)
        {
            for (int i = listened.size(); --i >= 0;)
                if (*listened.getUnchecked (i) == c.state) { listened.getUnchecked (i)->removeListener (this); listened.remove (i); }
        }

        /** A clip that has left the session is let go. (The editor stayed open on it: what was drawn went into a clip
            that plays nowhere. With the clip's making undone the engine has no note list for it and hands out one that
            all such clips share: notes went into that, one deleted there stayed among the selected, and the first note
            drawn ended what Redo could bring back, the clip with it.) One of the others leaves the editor; the one in
            front gives its place to another, and with no other the editor is gone() until its clip is back.
            Asked a message after the change: a clip moved to another track is out and in again within one. */
        bool left = false, sessionCheck = false;
        void checkSession()
        {
            if (clip == nullptr) return;
            for (auto it = others.begin(); it != others.end();)
            {
                if (*it == nullptr || ! inSession (**it)) { if (*it != nullptr) listenNoMore (**it); it = others.erase (it); }
                else ++it;
            }
            if (! inSession (*clip) && ! others.empty())
            {
                const auto was = clip;
                setForeground (*others.front());                // (the one that left is now among the others)
                others.erase (std::remove_if (others.begin(), others.end(), [&was] (const te::MidiClip::Ptr& o) { return o == was; }), others.end());
                listenNoMore (*was);
            }
            const bool out = ! inSession (*clip);
            if (out && ! left) { selected.clear(); picked = Held::none; hoverClip = nullptr; ++removals; dragEnd(); }
            left = out;
            ++notesVersion;
            redraw.everything = true;
        }
        void valueTreeParentChanged (juce::ValueTree&) override
        {
            sessionCheck = true;
            triggerAsyncUpdate();
        }
        std::unique_ptr<te::TransportControl::ReallocationInhibitor> held;
        struct Rest : juce::Timer
        {
            explicit Rest (EditorState& o) : owner (o) {}
            void timerCallback() override { owner.dragEnd(); }
            EditorState& owner;
        } rest { *this };

        /** A note's place, length, pitch, velocity or mute, or a controller's value: the views find what differs. Anything
            else (the clip's own place, a chance, an expression) draws them again. */
        static bool isNoteBasics (const juce::ValueTree& v, const juce::Identifier& i)
        {
            return v.hasType (te::IDs::NOTE) && (i == te::IDs::b || i == te::IDs::l || i == te::IDs::p || i == te::IDs::v || i == te::IDs::m);
        }
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& i) override
        {
            if (v.hasType (te::IDs::CONTROL)) redraw.controllers = true;
            else if (v == clipState && (i == keyProp || i == scaleProp)) { readScale(); redraw.everything = true; }         // (Undo, or another editor)
            else { ++notesVersion; if (! isNoteBasics (v, i)) redraw.everything = true; }
            if (! others.empty()) redraw.everything = true;             // (the other clips' notes are not compared one by one)
            triggerAsyncUpdate();
        }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& c) override
        {
            childChanged (c);
            triggerAsyncUpdate();
        }
        void childChanged (const juce::ValueTree& c)
        {
            if (! others.empty()) redraw.everything = true;
            if (c.hasType (te::IDs::CONTROL)) { redraw.controllers = true; return; }
            ++notesVersion;
            if (! c.hasType (te::IDs::NOTE)) redraw.everything = true;
        }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& c, int) override
        {
            // At once, not a message later: the next mouse or key event must not reach a removed
            // note through the selection or a drag. (The clip's note list has already let the
            // note go: its listener sits on the sequence, below this one on the clip.)
            // (a step of a note's own bend, slide or pressure is not a note gone)
            if (te::MidiExpression::isExpression (c.getType())) { childChanged (c); triggerAsyncUpdate(); return; }
            ++removals;
            childChanged (c);
            dropVanishedFromSelection();
            triggerAsyncUpdate();
        }
        void handleAsyncUpdate() override
        {
            if (std::exchange (sessionCheck, false)) checkSession();
            dropVanishedFromSelection();
            sendSynchronousChangeMessage();         // (already a message later than the change: not another)
        }

    public:
        /** Counts note removals (undo, delete, anything): a gesture holding notes compares it with
            the count it started with, and lets go of its notes when they differ. */
        int removals = 0;

        /** Keeps only selected notes that still exist (compares addresses; never reads a removed note). */
        void dropVanishedFromSelection()
        {
            if (selected.empty() || clip == nullptr) return;
            std::set<te::MidiNote*> keep;
            for (auto* c : edited()) for (auto* n : c->getSequence().getNotes()) if (selected.count (n)) keep.insert (n);
            selected.swap (keep);
        }
    };

    //==============================================================================
    /** Mapping between beats/pitches and pixels for the piano roll. */
    struct Geometry
    {
        EditorState& s;
        float xOf (double editBeat) const { return (float) ((editBeat - s.viewStart) * s.pxPerBeat); }
        double beatAt (float x) const     { return s.viewStart + x / s.pxPerBeat; }
    };

    /** Where notes are drawn in the piano roll. What every note needs is worked out once, for a paint or a search. */
    struct Place
    {
        Place (EditorState& st, te::MidiClip& c)
            : s (st), left (mt::contentStart (c) - s.viewStart), top (s.topIndex()) {}
        explicit Place (EditorState& st) : Place (st, *st.clip) {}

        float x (double contentBeat) const { return (float) ((contentBeat + left) * s.pxPerBeat); }
        float y (int pitch) const { const int i = s.rowIndexOf (pitch); return i < 0 ? -1000.0f : (float) (i - top) * s.rowH; }
        juce::Rectangle<float> rect (double start, double length, int pitch) const
        {
            const float x0 = x (start);
            return { x0, y (pitch), juce::jmax (3.0f, x (start + length) - x0), s.rowH };
        }
        juce::Rectangle<float> rect (const te::MidiNote& n) const { return rect (n.getStartBeat().inBeats(), n.getLengthBeats().inBeats(), n.getNoteNumber()); }

        EditorState& s;
        double left;
        int top;
    };

    //==============================================================================
    /** The front clip's notes as a view last showed them. update() gives what must be redrawn since: each note that
        changed, as it was shown and as it is now. */
    struct Shown
    {
        struct Look
        {
            double start = 0, length = 0;
            int pitch = 0, velocity = 0, colour = 0;
            bool selected = false, mute = false;
            float up = 0.0f, down = 0.0f;           // how far its bends reach, in rows (they are drawn with it)
            bool operator== (const Look& o) const
            {
                return start == o.start && length == o.length && pitch == o.pitch && velocity == o.velocity
                        && colour == o.colour && selected == o.selected && mute == o.mute;
            }
        };

        std::vector<Look> update (EditorState& s)
        {
            std::vector<Look> redraw;
            ++pass;
            const auto& ns = s.seq().getNotes();
            for (auto* n : ns)
            {
                Look is { mt::start (n), mt::length (n), n->getNoteNumber(), n->getVelocity(), n->getColour(), ! s.selected.empty() && s.isSelected (n), n->isMute() };
                if (n->state.getNumChildren() > 0)
                    for (auto& [beat, semis] : tonkori::mpe::bendPoints (*n)) { is.up = juce::jmax (is.up, semis); is.down = juce::jmax (is.down, -semis); }
                auto [at, added] = notes.try_emplace (n);
                auto& e = at->second;
                if (added) redraw.push_back (is);
                else if (! (e.look == is)) { redraw.push_back (e.look); redraw.push_back (is); }
                e.look = is;
                e.pass = pass;
            }
            if ((int) notes.size() != ns.size())
                for (auto it = notes.begin(); it != notes.end();)
                    if (it->second.pass != pass) { redraw.push_back (it->second.look); it = notes.erase (it); }
                    else ++it;
            return redraw;
        }

    private:
        struct Entry { Look look; int pass = 0; };
        std::unordered_map<const te::MidiNote*, Entry> notes;     // (the address only: a removed note is never read)
        int pass = 0;
    };

    /** The order notes are laid down in: by start; of those that start together by pitch, the longer first, so a shorter
        one lies on it and can be reached. (The engine keeps no order among notes that start together.) */
    inline bool drawnBefore (const te::MidiNote* a, const te::MidiNote* b)
    {
        if (a->getStartBeat() != b->getStartBeat())         return a->getStartBeat() < b->getStartBeat();
        if (a->getNoteNumber() != b->getNoteNumber())       return a->getNoteNumber() < b->getNoteNumber();
        if (a->getLengthBeats() != b->getLengthBeats())     return a->getLengthBeats() > b->getLengthBeats();
        if (a->getVelocity() != b->getVelocity())           return a->getVelocity() > b->getVelocity();
        return a < b;
    }

    /** A menu whose items do nothing once the view they belong to has gone. (A menu stays open while the session is
        closed under it, by a key, a controller or a script; choosing from it then reached an editor that was no more.) */
    inline juce::PopupMenu guardedMenu (juce::PopupMenu m, juce::Component& owner)
    {
        const juce::Component::SafePointer<juce::Component> alive (&owner);
        for (juce::PopupMenu::MenuItemIterator it (m, true); it.next();)
            if (auto& item = it.getItem(); item.action != nullptr)
                item.action = [alive, act = std::move (item.action)] { if (alive != nullptr) act(); };
        return m;
    }

    /** Keeps what a view shows now; whether that differs from what it showed. */
    template <typename T> bool differs (T& shown, const T& now) { if (shown == now) return false; shown = now; return true; }

    /** Repaints the strips two rectangles do not share, with room for their edges: a marquee being drawn. */
    inline void repaintDifference (juce::Component& c, juce::Rectangle<float> was, juce::Rectangle<float> is, bool fullHeight)
    {
        if (was == is) return;
        const auto all = was.isEmpty() ? is : is.isEmpty() ? was : was.getUnion (is);
        const float top = fullHeight ? 0.0f : all.getY() - 2.0f, bottom = fullHeight ? (float) c.getHeight() : all.getBottom() + 2.0f;
        auto strip = [&] (float x0, float x1, float y0, float y1)
        {
            c.repaint (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (x0, x1) - 2.0f, juce::jmin (y0, y1) - 2.0f,
                                                                   juce::jmax (x0, x1) + 2.0f, juce::jmax (y0, y1) + 2.0f).getSmallestIntegerContainer());
        };
        if (was.isEmpty() || is.isEmpty()) { strip (all.getX(), all.getRight(), top, bottom); return; }
        strip (was.getX(), is.getX(), top, bottom);
        strip (was.getRight(), is.getRight(), top, bottom);
        if (fullHeight) return;
        strip (all.getX(), all.getRight(), was.getY(), is.getY());
        strip (all.getX(), all.getRight(), was.getBottom(), is.getBottom());
    }

    inline juce::Colour noteColour (int velocity, juce::Colour base, bool selected)
    {
        const float v = (float) velocity / 127.0f;
        auto c = base.withMultipliedSaturation (0.55f + 0.6f * v).withMultipliedBrightness (0.65f + 0.45f * v);
        return selected ? c.interpolatedWith (colours::text, 0.55f) : c;
    }

    /** Relief in the editor: the toolbar, ruler and keys are the plate; the rows the notes lie on are the floor;
        the notes stand on it as small plates; what plays (the playhead) gives light. */
    namespace look
    {
        /** The rows the notes lie on. A white key's row is the floor; a black key's row is a lane sunk a little into it,
            darker by the same step for the eye in every scheme (a contrast of 1.16). (A scheme's two floor tones are 2 to
            4 % apart. On the dark schemes the rows could not be told apart, and a pitch was read off the keys alone.) */
        struct FloorRows { juce::Colour white, black; };
        inline FloorRows floorRows()
        {
            static juce::uint32 madeFor = 0;
            static bool madeLight = false;
            static FloorRows rows;
            if (madeFor != colours::lane.getARGB() || madeLight != colours::lightTheme || rows.white.isTransparent())
            {
                madeFor = colours::lane.getARGB(); madeLight = colours::lightTheme;
                constexpr double step = 1.16;
                // on a dark scheme the floor comes a little off black first, so that there is room under it
                rows.white = colours::lightTheme ? colours::lane : colours::lane.interpolatedWith (colours::text, 0.04f);
                while (! colours::lightTheme && contrastRatio (rows.white, juce::Colours::black) < step + 0.02 && rows.white.getPerceivedBrightness() < 0.3f)
                    rows.white = rows.white.interpolatedWith (colours::text, 0.02f);
                float lo = 0.0f, hi = 1.0f;                         // how far towards black the lane is
                for (int i = 0; i < 16; ++i)
                {
                    const float mid = (lo + hi) * 0.5f;
                    if (contrastRatio (rows.white, rows.white.interpolatedWith (juce::Colours::black, mid)) < step) lo = mid; else hi = mid;
                }
                rows.black = rows.white.interpolatedWith (juce::Colours::black, hi);
            }
            return rows;
        }
        inline juce::Colour floorRow (bool blackKey) { const auto r = floorRows(); return blackKey ? r.black : r.white; }
        /** What is on gives light: the row under the pointer, across the floor. One tone for a white key's row and a black
            key's, lighter than either (a black key's row lit to a white one's tone would say nothing). */
        inline juce::Colour pointerRow()
        {
            const auto floor = floorRows().white;
            return colours::lightTheme ? floor.interpolatedWith (juce::Colours::white, 0.62f) : floor.interpolatedWith (colours::text, 0.10f);
        }
        inline juce::Colour ivory()       { return colours::lightTheme ? juce::Colour (0xfffbf9f3) : juce::Colour (0xffdcd5c5); }
        inline juce::Colour ebony()       { return juce::Colour (0xff1c1b19); }
        inline juce::Colour keyInk()      { return juce::Colour (0xff2b2925); }
        inline void playhead (juce::Graphics& g, float x, float height)
        {
            if (relief::on()) relief::glow (g, { x - 0.5f, 0.0f, 1.2f, height }, 0.0f, colours::playhead, 1.5f);
            g.setColour (colours::playhead.withAlpha (0.9f));
            g.fillRect (x - 0.5f, 0.0f, 1.2f, height);
        }
        /** The cursor while something plays: where the next Play begins. (Stopped, the playhead stands on it.) */
        inline void cursor (juce::Graphics& g, const EditorState& s, float x, float height)
        {
            if (! s.edit.getTransport().isPlaying() || ! s.cursorTime) return;
            const float dashes[] = { 3.0f, 3.0f };
            g.setColour (colours::textDim.withAlpha (0.7f));
            g.drawDashedLine ({ x, 0.0f, x, height }, dashes, 2, 1.0f);
        }
        /** A note (or a drum hit) standing on the floor: lit along its top, its shadow under it; the selection is its lit edge. */
        inline void note (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool selected, float radius = 2.0f, bool sounding = false)
        {
            // what sounds gives light: the note under the playhead is a lamp of its own colour
            // (on a light floor a lamp is deeper and brighter in its colour, not paler; on a dark one it is lighter. Its
            // light around it is its own colour: the selection's is the ink's, a hard edge)
            if (sounding)
            {
                const auto lamp = colours::lightTheme ? c.withMultipliedSaturation (1.2f).withMultipliedBrightness (1.3f) : c.interpolatedWith (juce::Colours::white, 0.28f);
                if (relief::on()) relief::glow (g, r, radius, colours::lightTheme ? c : lamp, 3.0f);
                c = lamp;
            }
            if (! relief::on())
            {
                g.setColour (c); g.fillRoundedRectangle (r, radius);
                g.setColour (selected ? colours::text : c.darker (0.5f));
                g.drawRoundedRectangle (r, radius, selected ? 1.4f : 1.0f);
                return;
            }
            // a small plate with a body: no gloss; its face turns a little from the light towards its foot, as the app's
            // buttons do, its top edge is lit, and it leaves a shadow on the floor. (It was one flat tone: a label on the
            // floor, not a thing standing on it.)
            if (selected) relief::glow (g, r, radius, colours::text, 1.5f);
            relief::contactShadow (g, r, radius, r.getHeight() >= 11.0f ? 2.0f : 1.2f);
            const float turn = relief::amount();
            g.setGradientFill (juce::ColourGradient (c.interpolatedWith (juce::Colours::white, 0.11f * turn), 0.0f, r.getY(),
                                                     c.interpolatedWith (juce::Colours::black, 0.15f * turn), 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, radius);
            const float inset = juce::jmax (1.0f, radius * 0.7f);
            g.setColour (juce::Colours::white.withAlpha ((c.getPerceivedBrightness() > 0.5f ? 0.35f : 0.22f) * relief::amount()));
            g.fillRect (r.getX() + inset, r.getY() + 0.5f, r.getWidth() - 2.0f * inset, 1.0f);
            g.setColour (selected ? colours::text : c.darker (0.55f).withAlpha (0.7f));
            g.drawRoundedRectangle (r, radius, selected ? 1.3f : 0.8f);
        }

        /** Many notes, drum hits or velocity stems, put together as pixels in one picture and laid on the screen at once.
            Each kind of note (its colour, its height, selected or not) is drawn once by note() and stamped from then on: its
            two ends as they were drawn, its middle as long as the note. Edges fall on whole pixels.
            (On a Mac the screen's own drawing takes a call for each shape: two thousand notes took 40 ms one by one, and
            200 as one path of each colour. As stamps in one picture they take two or three.) */
        class Plates
        {
        public:
            explicit Plates (float cornerRadius = 2.0f) : radius (cornerRadius) {}

            /** Starts a picture of what is to be drawn again; end() lays it down. */
            void begin (juce::Graphics& g)
            {
                const Look now { juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor()), relief::amount(), colours::text.getARGB(),
                                 relief::capColour().getARGB(), relief::capMark().getARGB(), relief::on(), colours::lightTheme };
                if (! (now == drawnFor) || stamps.size() > 4000) { stamps.clear(); drawnFor = now; }
                scale = now.scale;
                const auto c = g.getClipBounds().toFloat() * scale;
                area = c.getSmallestIntegerContainer();
                if (area.isEmpty()) return;
                if (layer.getWidth() == area.getWidth() && layer.getHeight() == area.getHeight()) layer.clear (layer.getBounds());
                else layer = juce::Image (juce::Image::ARGB, area.getWidth(), area.getHeight(), true, juce::SoftwareImageType());
                pixels = std::make_unique<juce::Image::BitmapData> (layer, juce::Image::BitmapData::readWrite);
            }

            enum class Kind { plate, plateSelected, cap, dot, outline, plateSounding, plateSelectedSounding };

            void add (juce::Rectangle<float> r, juce::Colour c, bool selected, bool sounding = false)
            {
                lay (r, c, sounding ? (selected ? Kind::plateSelectedSounding : Kind::plateSounding) : selected ? Kind::plateSelected : Kind::plate,
                     [&] (juce::Graphics& g, juce::Rectangle<float> at) { note (g, at, c, selected, radius, sounding); });
            }
            /** A note that is not played: its outline. */
            void outline (juce::Rectangle<float> r, juce::Colour c, float thickness)
            {
                lay (r, c, Kind::outline, [&] (juce::Graphics& g, juce::Rectangle<float> at) { g.setColour (c); g.drawRoundedRectangle (at, radius, thickness); });
            }

            /** Something with two ends and a middle as long as r: drawn once for its colour and height, then stamped. */
            template <typename Draw>
            void lay (juce::Rectangle<float> r, juce::Colour c, Kind kind, Draw&& draw)
            {
                if (pixels == nullptr) return;
                const int x0 = px (r.getX()), x1 = juce::jmax (x0 + 1, px (r.getRight())), y0 = px (r.getY()), h = juce::jmax (1, px (r.getBottom()) - y0), w = x1 - x0;
                const int margin = px (3.0f), end = margin + px (radius + 2.0f);               // a glow or a shadow reaches past the note; a corner into it
                const bool whole = w <= 2 * (end - margin) + 1;                                // too short for two ends and a middle: its own stamp
                auto& s = stamps[{ c.getARGB(), h, whole ? w : 0, (int) kind }];
                if (s.isNull()) s = stamp (whole ? w : 2 * (end - margin) + 1, h, margin, draw);
                const juce::Image::BitmapData from (s, juce::Image::BitmapData::readOnly);
                const int left = x0 - margin - area.getX(), top = y0 - margin - area.getY();
                if (whole) { copy (from, 0, from.width, left, top); return; }
                copy (from, 0, end, left, top);
                stretch (from, end, left + end, x1 + margin - end - area.getX(), top);
                copy (from, from.width - end, end, x1 + margin - end - area.getX(), top);
            }

            /** A plain bar: a velocity under a note, a stem. */
            void bar (juce::Rectangle<float> r, juce::Colour c)
            {
                if (pixels == nullptr) return;
                // (as wide as its size says wherever it stands, so that one stem is as thick as the next)
                const int x = px (r.getX()), y0 = px (r.getY());
                const auto at = juce::Rectangle<int> (x, y0, px (r.getWidth()), r.getHeight() < 4.0f ? px (r.getHeight()) : px (r.getBottom()) - y0)
                                    .getIntersection (area).translated (-area.getX(), -area.getY());
                const juce::uint32 colour = c.getPixelARGB().getNativeARGB();
                for (int y = at.getY(); y < at.getBottom(); ++y) run (line (*pixels, y) + at.getX(), at.getWidth(), colour);
            }

            /** The end of a stem: a small cap, or with the relief off a dot of the stem's colour. */
            void cap (juce::Point<float> centre, float size, juce::Colour c) { round (centre, size, c, relief::on()); }
            void dot (juce::Point<float> centre, float size, juce::Colour c) { round (centre, size, c, false); }
            void round (juce::Point<float> centre, float size, juce::Colour c, bool rel)
            {
                if (pixels == nullptr) return;
                const int margin = px (std::ceil (size) + 4.0f);
                auto& s = stamps[{ rel ? 0u : c.getARGB(), margin, px (size * 16.0f), (int) (rel ? Kind::cap : Kind::dot) }];
                if (s.isNull())
                    s = stamp (0, 0, margin, [&] (juce::Graphics& g, juce::Rectangle<float> at)
                    {
                        if (rel) relief::knob (g, at.getCentre(), size, 0.0f);
                        else { g.setColour (c); g.fillEllipse (juce::Rectangle<float> (size * 2.0f, size * 2.0f).withCentre (at.getCentre())); }
                    });
                const juce::Image::BitmapData from (s, juce::Image::BitmapData::readOnly);
                copy (from, 0, from.width, px (centre.x) - margin - area.getX(), px (centre.y) - margin - area.getY());
            }

            void end (juce::Graphics& g)
            {
                if (pixels == nullptr) return;
                pixels.reset();
                g.setOpacity (1.0f);
                g.drawImageTransformed (layer, juce::AffineTransform::translation ((float) area.getX(), (float) area.getY()).scaled (1.0f / scale));
            }

        private:
            struct Look
            {
                float scale = 0, amount = 0;
                juce::uint32 text = 0, cap = 0, mark = 0;
                bool on = false, light = false;
                bool operator== (const Look& o) const { return scale == o.scale && amount == o.amount && text == o.text && cap == o.cap && mark == o.mark && on == o.on && light == o.light; }
            };
            struct Key
            {
                juce::uint32 colour; int height, width, kind;
                bool operator== (const Key& o) const { return colour == o.colour && height == o.height && width == o.width && kind == o.kind; }
            };
            struct Hash { size_t operator() (const Key& k) const { return ((((size_t) k.colour * 31u) + (size_t) k.height) * 31u + (size_t) k.width) * 5u + (size_t) k.kind; } };

            int px (float points) const { return (int) std::floor (points * scale + 0.5f); }

            /** Something w by h pixels, drawn with room around it. */
            template <typename Draw>
            juce::Image stamp (int w, int h, int margin, Draw&& draw) const
            {
                juce::Image im (juce::Image::ARGB, w + 2 * margin, h + 2 * margin, true, juce::SoftwareImageType());
                juce::Graphics g (im);
                g.addTransform (juce::AffineTransform::scale (scale));
                draw (g, juce::Rectangle<float> ((float) margin, (float) margin, (float) w, (float) h) / scale);
                return im;
            }

            static juce::uint32* line (const juce::Image::BitmapData& d, int y) { return reinterpret_cast<juce::uint32*> (d.getLinePointer (y)); }
            /** One pixel laid over another (both with their colour already multiplied by their opacity). */
            static juce::uint32 over (juce::uint32 under, juce::uint32 c)
            {
                const juce::uint32 through = 256u - (c >> 24);
                return c + ((((under & 0x00ff00ffu) * through) >> 8) & 0x00ff00ffu) + ((((under >> 8) & 0x00ff00ffu) * through) & 0xff00ff00u);
            }
            static void run (juce::uint32* to, int n, juce::uint32 c)
            {
                if ((c >> 24) == 0) return;
                if ((c >> 24) == 255) { std::fill_n (to, juce::jmax (0, n), c); return; }
                for (int i = 0; i < n; ++i) to[i] = over (to[i], c);
            }
            /** Columns of a stamp, from \a first on, at x, y in the picture. */
            void copy (const juce::Image::BitmapData& from, int first, int columns, int x, int y) const
            {
                const int a = juce::jmax (0, -x), b = juce::jmin (columns, pixels->width - x);
                for (int row = juce::jmax (0, -y), last = juce::jmin (from.height, pixels->height - y); row < last; ++row)
                {
                    const auto* source = line (from, row) + first;
                    auto* to = line (*pixels, y + row) + x;
                    for (int i = a; i < b; ++i) if (const auto c = source[i]; c != 0) to[i] = (c >> 24) == 255 ? c : over (to[i], c);
                }
            }
            /** One column of a stamp, from x0 to x1. */
            void stretch (const juce::Image::BitmapData& from, int column, int x0, int x1, int y) const
            {
                x0 = juce::jmax (0, x0); x1 = juce::jmin (pixels->width, x1);
                if (x1 <= x0) return;
                for (int row = juce::jmax (0, -y), last = juce::jmin (from.height, pixels->height - y); row < last; ++row)
                    run (line (*pixels, y + row) + x0, x1 - x0, line (from, row)[column]);
            }

            const float radius;
            float scale = 1.0f;
            Look drawnFor;
            std::unordered_map<Key, juce::Image, Hash> stamps;
            juce::Rectangle<int> area;                                                         // what the picture shows, in the view's pixels
            juce::Image layer;
            std::unique_ptr<juce::Image::BitmapData> pixels;
        };

        /** Note names, laid out once for a size of type. */
        class Names
        {
        public:
            void draw (juce::Graphics& g, const EditorState& s, int pitch, juce::Rectangle<float> area, float height)
            {
                const int how = (int) EditorState::names * 1000 + s.scale.root * 50 + s.scale.type;
                if (height != size || how != spelt) { size = height; spelt = how; type = font (height); for (auto& n : names) n = {}; }
                auto& n = names[(size_t) juce::jlimit (0, 127, pitch)];
                if (n.width < 0.0f)
                {
                    n.glyphs.addLineOfText (type, s.nameOf (pitch), 0.0f, 0.0f);
                    const auto box = n.glyphs.getBoundingBox (0, -1, true);
                    n.width = box.getRight();
                    n.middle = box.getCentreY();
                }
                if (n.width > area.getWidth()) return;
                n.glyphs.draw (g, juce::AffineTransform::translation (area.getX(), area.getCentreY() - n.middle));
            }

        private:
            struct Name { juce::GlyphArrangement glyphs; float width = -1.0f, middle = 0.0f; };
            std::array<Name, 128> names;
            float size = 0.0f;
            int spelt = -1;
            juce::Font type { juce::FontOptions() };
        };
    }

    /** The clip's track colour, as the arrangement draws it (its colour slot, else its own colour, else its place). */
    inline juce::Colour clipColour (EditorState& s)
    {
        if (auto* t = dynamic_cast<te::AudioTrack*> (s.clip->getTrack()))
            return colours::trackColourFor (t->getColour(), (int) t->state.getProperty ("tkColourSlot", -1),
                                            juce::jmax (0, te::getAudioTracks (s.edit).indexOf (t)));
        return colours::accent;
    }

    /** A note's colour by the chosen mode: the track's colour shaded by velocity (Live), a heat scale of velocity
        from blue to red (Cubase, Logic), or a hue for each pitch class (Cubase). */
    inline juce::Colour noteFill (te::MidiNote& n, juce::Colour trackBase, bool selected)
    {
        if (EditorState::colourMode == 0) return noteColour (n.getVelocity(), trackBase, selected);
        const float v = (float) n.getVelocity() / 127.0f;
        juce::Colour c = EditorState::colourMode == 1
            ? juce::Colour::fromHSV (0.62f * (1.0f - v), 0.62f, colours::lightTheme ? 0.78f : 0.88f, 1.0f)
            : juce::Colour::fromHSV ((float) (n.getNoteNumber() % 12) / 12.0f, 0.5f, colours::lightTheme ? 0.72f : 0.86f, 1.0f);
        return selected ? c.interpolatedWith (colours::text, 0.55f) : c;
    }

    //==============================================================================
    /** Bars and beats over the editor; click to move the playhead; drag down / up to zoom (like the arrangement). */
    class Ruler : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Ruler (EditorState& st) : s (st) { setOpaque (true); }

        void paint (juce::Graphics& g) override
        {
            if (relief::on()) { paintRelief (g); return; }
            g.fillAll (colours::panel);
            Geometry geo { s };
            const auto cb = s.clipBeats();
            g.setColour (colours::accent.withAlpha (0.25f));
            g.fillRect (juce::Rectangle<float> (geo.xOf (cb.getStart()), (float) getHeight() - 5, geo.xOf (cb.getEnd()) - geo.xOf (cb.getStart()), 5.0f));
            const double bar = s.barBeats();
            const double b0 = std::floor (geo.beatAt (0) / bar) * bar, b1 = geo.beatAt ((float) getWidth());
            int step = 1;
            while (bar * step * s.pxPerBeat < 48) step *= 2;
            g.setFont (mono (10.5f));
            for (double b = b0; b <= b1; b += bar)
            {
                const int barNo = (int) std::lround (b / bar);
                const float x = geo.xOf (b);
                if (barNo % step == 0)
                {
                    g.setColour (colours::text);
                    g.drawText (juce::String (barNo + 1), (int) x + 3, 1, 50, getHeight() - 6, juce::Justification::centredLeft);
                    g.setColour (colours::textDim);
                    g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
                }
                if (bar * s.pxPerBeat > 60)
                    for (int k = 1; k < (int) bar; ++k)
                    {
                        g.setColour (colours::lineStrong);
                        g.drawVerticalLine ((int) geo.xOf (b + k), (float) getHeight() - 7, (float) getHeight());
                    }
            }
            paintClip (g);
            const float ph = geo.xOf (s.playheadEditBeat());
            g.setColour (colours::playhead);
            g.fillRect (ph - 0.5f, 0.0f, 1.5f, (float) getHeight());
            g.setColour (colours::lineStrong);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        }

        /** The ruler is a band of the plate: bar numbers printed on it, beats engraved at its foot, the clip's span
            a lit slot, a shadow joint where it meets the rows. */
        void paintRelief (juce::Graphics& g)
        {
            Geometry geo { s };
            const float W = (float) getWidth(), H = (float) getHeight();
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            g.setColour (relief::lit (0.8f));
            g.fillRect (0.0f, 0.0f, W, 1.0f);
            const auto cb = s.clipBeats();
            const float x0 = juce::jmax (0.0f, geo.xOf (cb.getStart())), x1 = juce::jmin (W, geo.xOf (cb.getEnd()));
            if (x1 > x0)
            {
                const auto slot = juce::Rectangle<float> (x0, H - 8.0f, x1 - x0, 5.0f);
                relief::well (g, slot, 2.0f, colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.10f) : juce::Colour (0xff0b0b0a));
                g.setColour (clipColour (s).withAlpha (0.75f));
                g.fillRoundedRectangle (slot.reduced (1.5f, 1.5f), 1.0f);
            }
            const double bar = s.barBeats();
            const double b0 = std::floor (geo.beatAt (0) / bar) * bar, b1 = geo.beatAt (W);
            int step = 1;
            while (bar * step * s.pxPerBeat < 48) step *= 2;
            g.setFont (mono (10.5f));
            for (double b = b0; b <= b1; b += bar)
            {
                const int barNo = (int) std::lround (b / bar);
                const float x = std::floor (geo.xOf (b));
                if (barNo % step == 0)
                {
                    g.setColour (colours::text);
                    g.drawText (juce::String (barNo + 1), (int) x + 4, 1, 50, (int) H - 11, juce::Justification::centredLeft);
                    relief::jointV (g, x, H * 0.35f, H * 0.65f - 1.0f);
                }
                if (bar * s.pxPerBeat > 60)
                    for (int k = 1; k < (int) bar; ++k)
                    {
                        g.setColour (relief::shade (0.7f));
                        g.fillRect (std::floor (geo.xOf (b + k)), H - 6.0f, 1.0f, 5.0f);
                    }
            }
            paintClip (g);
            const float ph = geo.xOf (s.playheadEditBeat());
            relief::glow (g, { ph - 0.5f, 0.0f, 1.5f, H }, 0.0f, colours::playhead, 1.5f);
            g.setColour (colours::playhead);
            g.fillRect (ph - 0.5f, 0.0f, 1.5f, H);
            g.setColour (relief::shade (0.95f));
            g.fillRect (0.0f, H - 1.0f, W, 1.0f);
        }

        /** The clip's start and end, and the part that repeats: along the ruler's foot. */
        void paintClip (juce::Graphics& g)
        {
            Geometry geo { s };
            const float H = (float) getHeight();
            const auto cb = s.clipBeats();
            auto edge = [&] (double beat, bool start, bool lit)
            {
                const float x = geo.xOf (beat);
                juce::Path p;                                               // a small flag that opens into the clip
                p.addTriangle (x, H - 9.0f, x + (start ? 7.0f : -7.0f), H - 5.0f, x, H - 1.0f);
                g.setColour (lit ? colours::text : colours::textDim);
                g.fillPath (p);
                g.fillRect (x - 0.75f, H - 11.0f, 1.5f, 10.0f);
            };
            const auto loop = mt::loopOf (*s.clip);
            edge (cb.getStart(), true, s.picked == EditorState::Held::start);
            if (! loop || cb.getEnd() > s.editBeatOf (loop->getEnd()) + 1.0e-6 || cb.getEnd() < s.editBeatOf (loop->getEnd()) - 1.0e-6) edge (cb.getEnd(), false, s.picked == EditorState::Held::end);
            if (loop)
            {
                const float x0 = geo.xOf (s.editBeatOf (loop->getStart())), x1 = geo.xOf (s.editBeatOf (loop->getEnd()));
                g.setColour (s.picked == EditorState::Held::loop ? colours::text : colours::accent);
                g.fillRoundedRectangle (x0, braceTop, x1 - x0, 4.0f, 1.5f);
                g.fillRect (x0, braceTop, 2.0f, H - braceTop - 1.0f);
                g.fillRect (x1 - 2.0f, braceTop, 2.0f, H - braceTop - 1.0f);
            }
        }
        static constexpr float braceTop = 11.0f;

        /** What of the clip is under the mouse: an edge of it, or its loop (whole, or one end of it). */
        struct Part { EditorState::Held what = EditorState::Held::none; int side = 0; };
        Part partAt (juce::Point<float> p)
        {
            if (p.y < braceTop - 1.0f) return {};
            Geometry geo { s };
            if (auto loop = mt::loopOf (*s.clip))
            {
                const float x0 = geo.xOf (s.editBeatOf (loop->getStart())), x1 = geo.xOf (s.editBeatOf (loop->getEnd()));
                if (std::abs (p.x - x0) < 5.0f) return { EditorState::Held::loop, -1 };
                if (std::abs (p.x - x1) < 5.0f) return { EditorState::Held::loop, 1 };
                if (p.x > x0 && p.x < x1 && p.y < braceTop + 6.0f) return { EditorState::Held::loop, 0 };
            }
            const auto cb = s.clipBeats();
            if (std::abs (p.x - geo.xOf (cb.getStart()) - 2.0f) < 6.0f) return { EditorState::Held::start, -1 };
            if (std::abs (p.x - geo.xOf (cb.getEnd()) + 2.0f) < 6.0f) return { EditorState::Held::end, 1 };
            return {};
        }

        void refresh()    { if (differs (shownSpan, stretchSpan())) repaint(); }
        void refreshAll() { shownSpan = stretchSpan(); repaint(); }

        /** Live's note stretch markers: with two or more notes selected, one at their start and one at their end.
            Dragging one stretches the notes' times (and lengths) about the other. */
        std::optional<juce::Range<double>> stretchSpan()
        {
            auto sel = s.selection();
            // (time selected, with notes in it and none chosen: the markers stand at its ends)
            if (sel.empty() && s.timeSel) for (auto* n : s.seq().getNotes()) if (const double b = s.beatOf (*n); b >= s.timeSel->getStart() - 1.0e-9 && b < s.timeSel->getEnd() - 1.0e-9) return s.timeSel;
            if (sel.size() < 2) return {};
            const auto sp = mt::span (sel);
            if (sp.getLength() <= 1.0e-6) return {};
            return juce::Range<double> (s.editBeatOf (sp.getStart()), s.editBeatOf (sp.getEnd()));
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (auto sp = stretchSpan())
            {
                Geometry geo { s };
                for (double b : { sp->getStart(), sp->getEnd() })
                {
                    const float x = geo.xOf (b);
                    juce::Path p;
                    p.addTriangle (x - 5.0f, 2.0f, x + 5.0f, 2.0f, x, 11.0f);
                    g.setColour (colours::warn);
                    g.fillPath (p);
                    g.fillRect (x - 0.5f, 2.0f, 1.0f, (float) getHeight() - 2.0f);
                }
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            Geometry geo { s };
            if (e.mods.isPopupMenu()) { showMenu (geo.beatAt ((float) e.x)); return; }
            anchor = geo.beatAt ((float) e.x);
            startPx = s.pxPerBeat;
            zooming = false;
            stretching = 0;
            if (auto sp = stretchSpan(); sp && e.y < 14)
            {
                if (std::abs (geo.xOf (sp->getStart()) - (float) e.x) < 7.0f) stretching = -1;
                else if (std::abs (geo.xOf (sp->getEnd()) - (float) e.x) < 7.0f) stretching = 1;
                else if (e.mods.isAltDown() && geo.beatAt ((float) e.x) > sp->getStart() && geo.beatAt ((float) e.x) < sp->getEnd()) { stretching = 2; stretchAt = geo.beatAt ((float) e.x); }
                if (stretching != 0)
                {
                    s.begin ("Stretch notes");
                    stretchFrom = *sp;
                    original.clear();
                    auto sel = s.selection();
                    timeStretched = sel.empty();
                    if (timeStretched)
                        for (auto* n : s.seq().getNotes()) if (const double b = s.beatOf (*n); b >= sp->getStart() - 1.0e-9 && b < sp->getEnd() - 1.0e-9) sel.push_back (n);
                    for (auto* n : sel) { original[n] = { mt::start (n), mt::length (n) }; s.selected.insert (n); }
                    return;
                }
            }
            part = partAt (e.position);
            if (part.what != EditorState::Held::none)
            {
                // the clip's edge, or its loop, in the hand; let go, the arrow keys have it
                s.picked = part.what;
                s.clearSelection();
                s.begin (part.what == EditorState::Held::loop ? "Clip loop" : part.what == EditorState::Held::start ? "Clip start" : "Clip end");
                partLoop = mt::loopOf (*s.clip).value_or (juce::Range<double>());
                partFrom = geo.beatAt ((float) e.x);
                partEdges = s.clipBeats();
                viewFrom = s.viewStart;
                s.changed();
                return;
            }
            if (s.picked != EditorState::Held::none) { s.picked = EditorState::Held::none; repaint(); }
            // as the arrangement's ruler: a click puts the cursor there (playing, it plays on from there) as the button goes up;
            // across moves the view, up and down zooms, with Shift it selects time
            pressed = true;
            scrolling = false;
            selecting = e.mods.isShiftDown();
            if (selecting) { anchor = s.snapEditBeat (s.timeSel ? s.timeSel->getStart() : s.cursorBeat()); selectTo (geo.beatAt ((float) e.x)); }
        }
        void selectTo (double beat)
        {
            beat = juce::jmax (0.0, s.snapEditBeat (beat));
            if (std::abs (beat - anchor) < 1.0e-9) return;
            s.timeSel = juce::Range<double>::between (anchor, beat);
            s.clearSelection();
            s.changed();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (stretching != 0)
            {
                // the dragged marker follows the mouse (on the grid unless Cmd is held); the other stays
                double to = Geometry { s }.beatAt ((float) e.x);
                if (s.snap && ! e.mods.isCommandDown()) to = s.snapEditBeat (to);
                if (stretching == 2)
                {
                    // between the ends: what is before the hand is stretched as what is after it is pressed together, or the other way
                    const double a = stretchFrom.getStart(), b = stretchFrom.getEnd(), least = s.grid() * 0.25;
                    to = juce::jlimit (a + least, b - least, to);
                    auto place = [&] (double x) { return x <= stretchAt ? a + (x - a) * (to - a) / (stretchAt - a) : b - (b - x) * (b - to) / (b - stretchAt); };
                    for (auto& [n, o] : original)
                    {
                        if (! s.isSelected (n)) continue;
                        const double from = place (s.editBeatOf (o.first)), end = place (juce::jmin (b, s.editBeatOf (o.first + o.second)));
                        mt::set (*s.clip, n, s.contentBeatOf (from), juce::jmax (1.0e-3, end - from));
                    }
                    s.dragStep(); s.notesChanged(); s.showNow();
                    return;
                }
                const double fixed = stretching < 0 ? stretchFrom.getEnd() : stretchFrom.getStart();
                const double moved = stretching < 0 ? stretchFrom.getStart() : stretchFrom.getEnd();
                if (std::abs (to - fixed) < s.grid() * 0.25) return;
                const double k = (to - fixed) / (moved - fixed);
                // past the other end the notes lie the other way round: back to front
                for (auto& [n, o] : original)
                {
                    if (! s.isSelected (n)) continue;
                    const double eb = s.editBeatOf (k < 0 ? o.first + o.second : o.first);
                    mt::set (*s.clip, n, juce::jmax (mt::earliest (*s.clip), s.contentBeatOf (fixed + (eb - fixed) * k)), juce::jmax (1.0e-3, o.second * std::abs (k)));
                }
                if (timeStretched) s.timeSel = juce::Range<double>::between (fixed, to);
                s.dragStep();
                s.notesChanged();
                s.showNow();
                return;
            }
            if (part.what != EditorState::Held::none) { dragPart (e); return; }
            if (selecting) { selectTo (Geometry { s }.beatAt ((float) e.x)); return; }
            const int dx = std::abs (e.getDistanceFromDragStartX()), dy = std::abs (e.getDistanceFromDragStartY());
            if (! zooming && ! scrolling) { if (dy > 3 && dy >= dx) zooming = true; else if (dx > 3) scrolling = true; else return; }
            pressed = false;
            s.hand();
            if (scrolling)
            {
                s.viewStart = anchor - e.x / s.pxPerBeat;
                s.changed();
                return;
            }
            s.pxPerBeat = juce::jlimit (4.0, 2000.0, startPx * std::exp (e.getDistanceFromDragStartY() * 0.012));
            s.viewStart = anchor - e.x / s.pxPerBeat;
            s.changed();
        }

        void dragPart (const juce::MouseEvent& e)
        {
            // measured against the view as it was: a loop's start moves the content under the lines, and the view goes with it
            const double by = viewFrom + e.x / s.pxPerBeat - partFrom;
            const bool free = ! s.snap || e.mods.isCommandDown();
            auto on = [&] (double contentOrEdit) { return free ? contentOrEdit : std::round (contentOrEdit / s.grid()) * s.grid(); };
            if (part.what == EditorState::Held::loop)
            {
                double a = partLoop.getStart(), b = partLoop.getEnd();
                if (part.side == 0) { const double to = juce::jmax (0.0, on (a + by)); b += to - a; a = to; }
                else if (part.side < 0) a = juce::jlimit (0.0, b - 1.0 / 16.0, on (a + by));
                else b = juce::jmax (a + 1.0 / 16.0, on (b + by));
                s.placeLoop ({ a, b });
            }
            else s.placeEdge (part.what == EditorState::Held::start, on ((part.what == EditorState::Held::start ? partEdges.getStart() : partEdges.getEnd()) + by));
            s.dragStep();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (std::exchange (part, {}).what != EditorState::Held::none) { s.dragEnd(); s.changed(); return; }
            if (std::exchange (pressed, false) && stretching == 0 && ! selecting)
            {
                s.goTo (s.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, s.snapEditBeat (anchor)))));
                s.changed();
            }
            else if (selecting && s.timeSel) s.cursorTo (s.timeSel->getStart());
            selecting = scrolling = false;
            if (stretching != 0)                                    // (what each note does by itself, over its new length)
                for (auto& [n, o] : original) if (s.seq().getNotes().contains (n)) tonkori::expression::stretch (*n, mt::length (n) / juce::jmax (1.0e-6, o.second), s.um());
            if (stretching != 0 && std::exchange (timeStretched, false)) { s.selected.clear(); s.changed(); }          // (the time is what was selected)
            stretching = 0; original.clear(); s.dragEnd();
        }

        /** Right-click: the playhead, a loop of the bar or the clip, the view. */
        void showMenu (double editBeat)
        {
            auto& ts = s.edit.tempoSequence;
            const double bar = s.barBeats(), barStart = std::floor (editBeat / bar) * bar;
            juce::PopupMenu m;
            m.addSectionHeader ("Bar " + juce::String ((int) (barStart / bar) + 1));
            m.addItem ("Move the playhead here", [this, editBeat]
            {
                s.goTo (s.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, s.snapEditBeat (editBeat)))));
                s.changed();
            });
            auto loop = [this, &ts] (double from, double to)
            {
                auto& tc = s.edit.getTransport();
                if (tc.isRecording()) return;                    // (a take keeps the loop it was started with)
                tc.setLoopRange ({ ts.toTime (te::BeatPosition::fromBeats (from)), ts.toTime (te::BeatPosition::fromBeats (to)) });
                tc.looping = true;
                s.changed();
            };
            const auto clipLoop = mt::loopOf (*s.clip);
            m.addItem ("Repeat this clip", true, clipLoop.has_value(), [this] { s.toggleLoop(); });
            m.addItem ("Repeat the time selection of it", s.timeSel.has_value(), false, [this]
            {
                if (s.timeSel) { s.begin ("Clip loop"); s.placeLoop ({ s.contentBeatOf (s.timeSel->getStart()), s.contentBeatOf (s.timeSel->getEnd()) }); s.timeSel.reset(); s.changed(); }
            });
            m.addItem ("Double its loop, with the notes", clipLoop.has_value(), false, [this] { s.doubleLoop(); });
            m.addSeparator();
            m.addItem ("Duplicate the time  (Shift+Cmd+D)", s.timeSel.has_value(), false, [this] { s.duplicateTime(); });
            m.addItem ("Delete the time  (Shift+Cmd+Delete)", s.timeSel.has_value(), false, [this] { s.deleteTime(); });
            m.addItem ("Insert empty time  (Cmd+I)", [this] { s.insertTime(); });
            m.addItem ("Crop the clip  (Shift+Cmd+J)", [this] { s.crop(); });
            m.addSeparator();
            m.addSectionHeader ("The session's loop");
            m.addItem ("Loop this bar", [loop, barStart, bar] { loop (barStart, barStart + bar); });
            m.addItem ("Loop the clip", [this, loop] { loop (s.clipBeats().getStart(), s.clipBeats().getEnd()); });
            m.addItem ("Loop the time selection", s.timeSel.has_value(), false, [this, loop] { if (s.timeSel) loop (s.timeSel->getStart(), s.timeSel->getEnd()); });
            m.addSeparator();
            m.addItem ("Fit the clip  (double-click)", [this] { s.fitTime(); s.changed(); });
            m.addItem ("Zoom to the selected notes", ! s.selection().empty(), false, [this] { s.zoomToSelection(); s.changed(); });
            m.addItem ("Clear the time selection", s.timeSel.has_value(), false, [this] { s.timeSel.reset(); s.changed(); });
            tonkori::ui::showMenu ("midi.ruler", guardedMenu (m, *this), juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            bool onMarker = false;
            if (auto sp = stretchSpan(); sp && e.y < 14)
            {
                Geometry geo { s };
                onMarker = std::abs (geo.xOf (sp->getStart()) - (float) e.x) < 7.0f || std::abs (geo.xOf (sp->getEnd()) - (float) e.x) < 7.0f;
            }
            const auto over = onMarker ? Part() : partAt (e.position);
            if (over.what != EditorState::Held::none)
            {
                setMouseCursor (over.what == EditorState::Held::loop && over.side == 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
                setTooltip (over.what == EditorState::Held::loop ? "The part of the clip that repeats. Drag it, or one end of it. Clicked, the arrows move it: left and right by the grid, up and down by its length; with Cmd, longer, shorter, double, half"
                                                                 : juce::String ("The clip's ") + (over.what == EditorState::Held::start ? "start" : "end") + " in the arrangement. Drag it; clicked, the left and right arrows move it by the grid");
                return;
            }
            setMouseCursor (onMarker ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
            setTooltip (onMarker ? "Drag to stretch the selected notes in time; past the other marker they play back to front. Between the two, with Opt: one side longer, the other shorter" : "Click: put the cursor here. Drag across: move the view; up / down: zoom. Shift-drag: select time. Double-click: the selection, or the whole clip.");
        }

        void mouseDoubleClick (const juce::MouseEvent&) override { pressed = false; s.keepZoom(); if (s.selected.empty() && ! s.timeSel) s.fitTime(); else s.zoomToSelection(); }

    private:
        Part part;
        juce::Range<double> partLoop, partEdges;
        double partFrom = 0, viewFrom = 0;
        bool pressed = false, scrolling = false, selecting = false;
        std::optional<juce::Range<double>> shownSpan;
        EditorState& s;
        double anchor = 0, startPx = 90;
        bool zooming = false;
        int stretching = 0;                             // -1 its start, 1 its end, 2 a place between them
        double stretchAt = 0;
        bool timeStretched = false;
        juce::Range<double> stretchFrom;
        std::map<te::MidiNote*, std::pair<double, double>> original;
    };

    //==============================================================================
    /** Piano keys down the left; click to hear a pitch. */
    class Keyboard : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Keyboard (EditorState& st) : s (st)
        {
            setTooltip ("Click a key: hear it, and select the notes of its row (Shift: this row too). Drag left / right: taller or shorter rows. Double-click: fit the selected notes, or the clip's.");
            // Build 63: every display frame, the keys of the notes sounding go down (the clip's notes under the playhead,
            // its sustain pedal, the notes heard from the editor) and the rest come back up
            vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double now) { frame (now); });
        }

        /** The notes sounding now, and the keys' motion stepped by the frame's time. */
        void frame (double now)
        {
            const double dt = lastFrame > 0.0 ? juce::jlimit (0.0, 0.1, now - lastFrame) : 1.0 / 60.0;
            lastFrame = now;
            tonkori::ui::motion::Sounding snd;
            auto& tr = s.edit.getTransport();
            const bool playing = tr.isPlaying();
            glide.update (tr.getPosition().inSeconds(), now, playing, 1.0);
            if (playing && s.clip != nullptr)
            {
                const double t = glide.at (now);
                const auto pos = s.clip->getPosition();
                if (t >= pos.getStart().inSeconds() && t < pos.getEnd().inSeconds())
                {
                    const double editBeat = s.edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (t)).inBeats();
                    double beat = editBeat - s.contentStart();
                    if (auto l = mt::loopOf (*s.clip); l && l->getLength() > 0.0) beat = l->getStart() + std::fmod (juce::jmax (0.0, beat - l->getStart()), l->getLength());
                    snd = tonkori::ui::motion::soundingAt (s.seq(), beat);
                }
            }
            const double clock = juce::Time::getMillisecondCounterHiRes() * 0.001;
            for (size_t p = 0; p < 128; ++p)
                if (s.auditionUntil[p] > clock) snd.velocity[p] = juce::jmax (snd.velocity[p], s.auditionVelocity[p]);
            if (heldPitch >= 0 && heldPitch < 128) snd.velocity[(size_t) heldPitch] = juce::jmax (snd.velocity[(size_t) heldPitch], heldVelocity);
            keys.set (snd.velocity, snd.pedal);
            const bool wasMoving = keys.moving();
            keys.step (dt);
            if (wasMoving || keys.moving()) repaint();
        }

        /** The row under the pointer has changed: the key it left and the key it is on are drawn again. */
        void pointerRowChanged (int was, int now)
        {
            for (int p : { was, now })
                if (const int i = p >= 0 ? s.rowIndexOf (p) : -1; i >= 0)
                    repaint (0, (int) std::floor ((float) (i - s.topIndex()) * s.rowH) - 2, getWidth(), (int) std::ceil (s.rowH) + 4);
        }

        void refresh()    { s.rows(); if (differs (shownRows, s.rowsVersion)) repaint(); }
        void refreshAll() { s.rows(); shownRows = s.rowsVersion; repaint(); }

        double keyDepth (int pitch) const { return keys.depth (pitch); }

        static bool isBlack (int p) { const int k = p % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

        /** Keys with relief. Chromatic rows are a keyboard seen from above: the white keys meet at joints (between
            E and F, B and C, and behind each black key), the black keys stand on them and leave a short shadow. Folded
            rows (only the scale's or the clip's pitches) are each a key of their own. */
        void paintRelief (juce::Graphics& g)
        {
            const auto& rows = s.rows();
            const int first = s.topIndex();
            const float W = (float) getWidth() - 1.0f, H = (float) getHeight(), rh = s.rowH;
            g.setColour (look::ivory());
            g.fillRect (0.0f, 0.0f, W, H);
            const float blackW = std::round (W * 0.60f);
            auto label = [&] (int p, float y, juce::Colour ink)
            {
                if (rh < 9.0f) return;
                g.setColour (ink);
                g.setFont (font (juce::jmin (11.0f, rh - 1.0f)));
                g.drawText (s.nameOf (p), juce::Rectangle<float> (2.0f, y, W - 10.0f, rh), juce::Justification::centredRight);
            };
            for (int i = first; i < (int) rows.size(); ++i)
            {
                const float y = (float) (i - first) * rh;
                if (y > H) break;
                const int p = rows[(size_t) i];
                const bool black = isBlack (p);
                if (s.fold)
                {
                    // each row a key of its own: ebony or ivory, a joint under each
                    if (black) { g.setColour (look::ebony()); g.fillRect (0.0f, y, W, rh); }
                    g.setColour (relief::lit (black ? 0.5f : 1.0f)); g.fillRect (2.0f, y + 1.0f, W - 4.0f, 1.0f);
                    g.setColour (relief::shade (0.9f)); g.fillRect (0.0f, y + rh - 1.0f, W, 1.0f);
                    label (p, y, black ? look::ivory() : look::keyInk());
                }
                else
                {
                    const int k = p % 12;
                    if (black)
                    {
                        // behind the black key the two white keys meet
                        g.setColour (relief::shade (0.9f)); g.fillRect (blackW, std::floor (y + rh * 0.5f), W - blackW, 1.0f);
                        g.setColour (relief::lit (1.0f));   g.fillRect (blackW, std::floor (y + rh * 0.5f) + 1.0f, W - blackW, 1.0f);
                    }
                    else if (k == 5 || k == 0)
                    {
                        // F over E and C over B meet across the whole key
                        g.setColour (relief::shade (0.9f)); g.fillRect (0.0f, std::floor (y + rh) - 1.0f, W, 1.0f);
                        g.setColour (relief::lit (1.0f));   g.fillRect (0.0f, std::floor (y + rh), W, 1.0f);
                    }
                    if (k == 0) label (p, y, look::keyInk().withAlpha (0.8f));
                }
                if (s.scale.type != 0 && s.inScale (p))
                    relief::lamp (g, juce::Rectangle<float> (3.0f, juce::jmin (5.0f, rh - 3.0f)).withCentre ({ W - 4.0f, y + rh * 0.5f }), colours::accent, true);
            }
            // the white keys have a front: by the rows they turn down, away from the light (they were one flat sheet up
            // to the joint)
            {
                const float front = juce::jmin (5.0f, W * 0.09f);
                g.setGradientFill (juce::ColourGradient (relief::shade (0.0f), W - front, 0.0f, relief::shade (colours::lightTheme ? 1.5f : 0.62f), W, 0.0f, false));
                g.fillRect (W - front, 0.0f, front, H);
            }
            if (! s.fold)
                for (int i = first; i < (int) rows.size(); ++i)
                {
                    const float y = (float) (i - first) * rh;
                    if (y > H) break;
                    if (! isBlack (rows[(size_t) i])) continue;
                    relief::raised (g, { 0.0f, y + 0.5f, blackW, rh - 1.0f }, 1.5f, look::ebony(), 0.8f);   // the black keys stand on the white
                }
            paintPointerKey (g, rows, first, W, H, rh, blackW);
            paintPressedKeys (g, rows, first, W, H, rh, blackW);
            g.setColour (relief::shade (0.95f));
            g.fillRect (W, 0.0f, 1.0f, H);                                          // the joint where the keys meet the rows
        }

        void paint (juce::Graphics& g) override
        {
            if (relief::on()) { paintRelief (g); return; }
            g.fillAll (colours::panel);
            const auto& rows = s.rows();
            const int first = s.topIndex();
            for (int i = first; i < (int) rows.size(); ++i)
            {
                const float y = (float) (i - first) * s.rowH;
                if (y > getHeight()) break;
                const int p = rows[(size_t) i];
                const int k = p % 12;
                const bool black = k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
                g.setColour (black ? juce::Colour (0xff22252b) : juce::Colour (0xffe8eaed));
                g.fillRect (juce::Rectangle<float> (0, y, (float) getWidth() - 1, s.rowH).reduced (0, 0.5f));
                if (s.scale.type != 0 && s.inScale (p))
                {
                    g.setColour (colours::accent.withAlpha (0.8f));
                    g.fillRect (juce::Rectangle<float> ((float) getWidth() - 4, y, 3, s.rowH));
                }
                if ((k == 0 || s.fold) && s.rowH >= 9)
                {
                    g.setColour (black ? juce::Colours::white : juce::Colour (0xff22252b));
                    g.setFont (font (juce::jmin (11.0f, s.rowH - 1.0f)));
                    g.drawText (s.nameOf (p), juce::Rectangle<float> (2, y, (float) getWidth() - 8, s.rowH), juce::Justification::centredRight);
                }
            }
            if (const int i = s.pointerPitch >= 0 ? s.rowIndexOf (s.pointerPitch) : -1; i >= first && i < (int) rows.size())
            {
                g.setColour (colours::accent.withAlpha (0.22f));
                g.fillRect (0.0f, (float) (i - first) * s.rowH, (float) getWidth() - 1.0f, s.rowH);
            }
            paintPressedKeys (g, rows, first, (float) getWidth() - 1.0f, (float) getHeight(), s.rowH, std::round (((float) getWidth() - 1.0f) * 0.60f));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto rows = s.rows();             // (a copy: what a click on a key does may change them)
            const int i = s.topIndex() + (int) (e.y / s.rowH);
            if (e.mods.isPopupMenu()) { if (i >= 0 && i < (int) rows.size()) showMenu (rows[(size_t) i]); return; }
            startRowH = s.rowH;
            anchorPitch = i >= 0 && i < (int) rows.size() ? rows[(size_t) i] : s.topPitch;
            anchorY = (float) e.y;
            zooming = false;
            if (i >= 0 && i < (int) rows.size())
            {
                const int vel = juce::jlimit (30, 127, 40 + e.x * 87 / juce::jmax (1, getWidth()));
                s.audition (rows[(size_t) i], vel);
                heldPitch = rows[(size_t) i];          // the key stays down while the button is held (Build 63)
                heldVelocity = (juce::uint8) vel;
            }
        }

        /** A click on a key selects the notes of its row; with Shift the row is added, or taken away. */
        void mouseUp (const juce::MouseEvent& e) override
        {
            heldPitch = -1;
            if (zooming || e.mods.isPopupMenu() || e.mouseWasDraggedSinceMouseDown() || e.getNumberOfClicks() > 1) return;
            mt::Notes row;
            for (auto* n : s.seq().getNotes()) if (n->getNoteNumber() == anchorPitch) row.push_back (n);
            const bool all = ! row.empty() && std::all_of (row.begin(), row.end(), [this] (auto* n) { return s.isSelected (n); });
            if (! e.mods.isShiftDown()) s.selected.clear();
            for (auto* n : row) if (e.mods.isShiftDown() && all) s.selected.erase (n); else s.selected.insert (n);
            s.notesChanged();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (onWheel) onWheel (e, w); }
        std::function<void (const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;       // over the notes, the same

        /** Right-click a key: its notes selected (this octave, or every octave), heard, the rows fitted. */
        void showMenu (int pitch)
        {
            const auto name = s.nameOf (pitch);
            const auto pc = EditorState::names == EditorState::Names::numbers ? notes::noteName (pitch).trimCharactersAtEnd ("-0123456789") : name.trimCharactersAtEnd ("-0123456789");
            juce::PopupMenu m;
            m.addSectionHeader (name);
            m.addItem ("Select every " + name, [this, pitch]
            {
                s.selected.clear();
                for (auto* n : s.seq().getNotes()) if (n->getNoteNumber() == pitch) s.selected.insert (n);
                s.changed();
            });
            m.addItem ("Select every " + pc + " (all octaves)", [this, pitch]
            {
                s.selected.clear();
                for (auto* n : s.seq().getNotes()) if (n->getNoteNumber() % 12 == pitch % 12) s.selected.insert (n);
                s.changed();
            });
            m.addItem ("Hear it", [this, pitch] { s.audition (pitch, 100); });
            m.addSeparator();
            m.addItem ("Fit the rows to the notes  (double-click)", [this] { s.fitPitches(); s.changed(); });
            m.addItem ("Shade the scale's rows  (K)", true, s.highlightScale, [this] { s.highlightScale = ! s.highlightScale; s.changed(); });
            m.addItem ("Only the scale's rows (Fold to Scale)", s.scale.type != 0, s.foldToScale, [this] { s.foldToScale = ! s.foldToScale; s.changed(); });
            juce::PopupMenu spelt;
            using N = EditorState::Names;
            for (auto [n, text] : std::vector<std::pair<N, const char*>> { { N::sharps, "Sharps" }, { N::flats, "Flats" }, { N::asKey, "By the key" }, { N::both, "Both" }, { N::numbers, "MIDI note numbers" } })
                spelt.addItem (text, true, EditorState::names == n, [this, n = n] { EditorState::names = n; s.changed(); });
            m.addSubMenu ("Note names", spelt);
            tonkori::ui::showMenu ("midi.keys", guardedMenu (m, *this), juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        /** Live's vertical zoom: drag across the keys (left / right) to make the rows taller or shorter;
            the pitch under the mouse stays where it is. */
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! zooming && std::abs (e.getDistanceFromDragStartX()) > 3) { zooming = true; heldPitch = -1; }
            if (! zooming) return;
            s.rowH = juce::jlimit (5.0f, 40.0f, startRowH * std::exp ((float) e.getDistanceFromDragStartX() * 0.02f));
            // keep the anchor pitch under the mouse
            const auto rows = s.rows();
            int idx = 0;
            for (int k = 0; k < (int) rows.size(); ++k) if (rows[(size_t) k] == anchorPitch) idx = k;
            const int top = juce::jlimit (0, (int) rows.size() - 1, idx - (int) (anchorY / s.rowH));
            s.topPitch = rows[(size_t) top];
            s.changed();
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            s.keepZoom();
            if (s.selected.empty()) { s.fitPitches(); return; }
            int lo = 127, hi = 0;
            for (auto* n : s.selectionAll()) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }        // (those that are there)
            s.fitRows (lo - 1, hi + 1);
        }

    private:
        int shownRows = -1;
        EditorState& s;
        float startRowH = 14.0f, anchorY = 0;
        int anchorPitch = 60;
        bool zooming = false;
        tonkori::ui::motion::KeyboardMotion keys;
        int heldPitch = -1;                      // the key held down with the mouse
        juce::uint8 heldVelocity = 100;
        tonkori::ui::motion::Glide glide;
        std::unique_ptr<juce::VBlankAttachment> vblank;
        double lastFrame = 0.0;

        /** A key going down, seen from above: it pivots at the back (x = 0), so its front sinks most. The top face
            darkens toward the front as it tilts from the light, the front lip falls away into a gap, the neighbours'
            sides show a sliver of shadow, and a glow in the key's colour follows the note's velocity. */
        void paintPressed (juce::Graphics& g, juce::Rectangle<float> key, bool black, double depth, double glow)
        {
            if (depth <= 0.001 && glow <= 0.001) return;
            const float d = (float) juce::jlimit (-0.1, 1.0, depth);
            const float W = key.getWidth();
            if (d > 0.0f)
            {
                // the tilt: shade rising toward the front edge
                juce::ColourGradient tilt (juce::Colours::black.withAlpha (0.0f), key.getX() + W * 0.25f, key.getCentreY(),
                                           juce::Colours::black.withAlpha ((black ? 0.45f : 0.42f) * d), key.getRight(), key.getCentreY(), false);
                g.setGradientFill (tilt);
                g.fillRect (key);
                // the front lip drops away: a dark gap where the key's edge was
                const float gap = juce::jmin (W * 0.10f, 1.5f + 6.0f * d);
                g.setColour (juce::Colours::black.withAlpha (0.55f * d));
                g.fillRect (key.withLeft (key.getRight() - gap));
                // the neighbours' sides show along the key's length
                g.setColour (juce::Colours::black.withAlpha (0.40f * d));
                g.fillRect (key.withHeight (1.0f));
                g.fillRect (key.withTop (key.getBottom() - 1.0f));
            }
            else
            {
                // the little settle above rest: a highlight on the front
                g.setColour (juce::Colours::white.withAlpha (0.25f * -d * 10.0f));
                g.fillRect (key.withLeft (key.getRight() - 2.0f));
            }
            if (glow > 0.001)
            {
                const auto c = colours::accent;
                juce::ColourGradient lit (c.withAlpha (0.0f), key.getX() + W * 0.3f, key.getCentreY(),
                                          c.withAlpha ((float) (black ? 0.8 : 0.7) * (float) glow), key.getRight(), key.getCentreY(), false);
                g.setGradientFill (lit);
                g.fillRect (key.reduced (0.0f, 1.0f));
            }
        }

        /** The key of the row under the pointer: the row's light comes onto it, and it says its name. (Nothing showed which
            pitch the pointer, or the pencil, was on: the eye went to the keys and counted from a C.) */
        void paintPointerKey (juce::Graphics& g, const std::vector<int>& rows, int first, float W, float H, float rh, float blackW)
        {
            const int i = s.pointerPitch >= 0 ? s.rowIndexOf (s.pointerPitch) : -1;
            if (i < first || i >= (int) rows.size()) return;
            const float y = (float) (i - first) * rh;
            if (y > H) return;
            const int p = rows[(size_t) i];
            const bool black = isBlack (p) && ! s.fold;
            const auto key = black ? juce::Rectangle<float> (0.0f, y + 0.5f, blackW, rh - 1.0f) : juce::Rectangle<float> (0.0f, y, W, rh);
            // light on ebony; on ivory, which is as light as light gets, the ink's faint tone
            g.setColour (black || (s.fold && isBlack (p)) ? look::ivory().withAlpha (0.24f) : colours::lightTheme ? look::keyInk().withAlpha (0.10f) : juce::Colours::white.withAlpha (0.42f));
            g.fillRoundedRectangle (key.reduced (0.0f, black ? 1.0f : 0.0f), black ? 1.5f : 0.0f);
            if (rh < 9.0f) return;
            g.setColour (isBlack (p) ? look::ivory() : look::keyInk());
            g.setFont (font (juce::jmin (11.0f, rh - 1.0f), true));
            g.drawText (s.nameOf (p), juce::Rectangle<float> (2.0f, y, (black ? blackW : W) - (black ? 5.0f : 10.0f), rh), juce::Justification::centredRight);
        }

        void paintPressedKeys (juce::Graphics& g, const std::vector<int>& rows, int first, float W, float H, float rh, float blackW)
        {
            if (! keys.anyDown() && ! keys.moving()) return;
            // white keys first, then the black keys over them
            for (int pass = 0; pass < 2; ++pass)
                for (int i = first; i < (int) rows.size(); ++i)
                {
                    const float y = (float) (i - first) * rh;
                    if (y > H) break;
                    const int p = rows[(size_t) i];
                    const bool black = isBlack (p);
                    if ((pass == 1) != black) continue;
                    const double dep = keys.depth (p), gl = keys.glow (p);
                    if (dep == 0.0 && gl == 0.0) continue;
                    const auto key = s.fold || ! black ? juce::Rectangle<float> (0.0f, y, W, rh) : juce::Rectangle<float> (0.0f, y + 0.5f, blackW, rh - 1.0f);
                    paintPressed (g, key, black, dep, gl);
                }
        }
    };

    //==============================================================================
    /** The piano roll's note area. */
    class NoteGrid : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        // (opaque: it fills all of itself, so the editor's own material is not laid under it first, at every step of a scroll)
        explicit NoteGrid (EditorState& st) : s (st) { setOpaque (true); setWantsKeyboardFocus (true); }

        std::function<void (const juce::MouseEvent&)> onContextMenu;

        void resized() override { s.viewWidth = (float) getWidth(); s.viewHeight = (float) getHeight(); }

        int rowIndexOf (int pitch) { return s.rowIndexOf (pitch); }
        int topIndex() { return s.topIndex(); }
        float yOf (int pitch) { const int i = rowIndexOf (pitch); return i < 0 ? -1000.0f : (float) (i - topIndex()) * s.rowH; }
        int pitchAt (float y)
        {
            const auto& r = s.rows();
            const int i = topIndex() + (int) std::floor (y / s.rowH);
            return r[(size_t) juce::jlimit (0, (int) r.size() - 1, i)];
        }

        juce::Rectangle<float> noteRect (te::MidiNote* n) { return Place (s, s.clipOf (*n)).rect (*n); }

        /** Redraws what differs from what is shown: notes, the marquee, the time selection. */
        void refresh()
        {
            s.rows();
            const auto changes = shown.update (s);
            if (differs (shownRows, s.rowsVersion)) { repaint(); showMarquee(); return; }
            const Place place (s);
            juce::Rectangle<int> all;
            const bool each = changes.size() <= 64;         // (many: one area holding them, not hundreds)
            for (auto& l : changes)
            {
                const auto r = place.rect (l.start, l.length, l.pitch).expanded (margin)
                                    .withTrimmedTop (-l.up * s.rowH).withTrimmedBottom (-l.down * s.rowH).getSmallestIntegerContainer();
                if (each) repaint (r); else all = all.isEmpty() ? r : all.getUnion (r);
            }
            if (! each) repaint (all);
            showMarquee();
        }
        void refreshAll() { s.rows(); shown.update (s); shownRows = s.rowsVersion; showMarquee(); repaint(); }

        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
            g.fillAll (colours::lane);
            const auto& rows = s.rows();
            const int first = topIndex();
            // only what is asked for is drawn: a playhead's strip, a note that changed
            const auto clip = g.getClipBounds();
            const auto near = clip.toFloat().expanded (margin);
            auto wanted = [&g] (juce::Rectangle<float> r) { return g.clipRegionIntersects (r.expanded (margin).getSmallestIntegerContainer()); };
            // rows: black keys darker, scale rows tinted, C rows marked
            for (int i = first + juce::jmax (0, (int) ((float) clip.getY() / s.rowH) - 1); i < (int) rows.size(); ++i)
            {
                const float y = (float) (i - first) * s.rowH;
                if (y > near.getBottom()) break;
                const int p = rows[(size_t) i], k = p % 12;
                const bool black = k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
                juce::Colour c = look::floorRow (black);
                if (s.highlightScale && s.scale.type != 0 && s.inScale (p)) c = c.interpolatedWith (colours::accent, 0.07f);
                g.setColour (c);
                g.fillRect (0.0f, y, (float) getWidth(), s.rowH);
                if (p == s.pointerPitch) { g.setColour (look::pointerRow()); g.fillRect (0.0f, y, (float) getWidth(), s.rowH); }
                else if (black && relief::on() && s.rowH >= 10.0f && ! s.fold) { g.setColour (relief::shade (0.28f)); g.fillRect (0.0f, y, (float) getWidth(), 1.0f); }     // (sunk: shaded under its upper edge)
                g.setColour (k == 0 ? colours::lineStrong : colours::line.withAlpha (0.5f));
                g.drawHorizontalLine ((int) (y + s.rowH), 0.0f, (float) getWidth());
            }
            // what is not heard (outside the clip, or outside the part that repeats): dimmed
            const auto cb = s.heardBeats();
            g.setColour (juce::Colours::black.withAlpha (colours::lightTheme ? 0.08f : 0.25f));
            g.fillRect (juce::Rectangle<float> (0, 0, juce::jmax (0.0f, geo.xOf (cb.getStart())), (float) getHeight()));
            g.fillRect (juce::Rectangle<float> (geo.xOf (cb.getEnd()), 0, (float) getWidth(), (float) getHeight()));
            // the time selection: light on the rows
            if (s.timeSel)
            {
                const float x0 = geo.xOf (s.timeSel->getStart()), x1 = geo.xOf (s.timeSel->getEnd());
                g.setColour (colours::selection.withMultipliedAlpha (1.4f));
                g.fillRect (juce::Rectangle<float> (x0, 0.0f, x1 - x0, (float) getHeight()));
            }
            // grid: its own lines, or wider ones when those would stand too close to tell apart (zoomed out, none were drawn)
            const double grid = s.shownGrid(), bar = s.barBeats();
            const auto k0 = (juce::int64) std::floor (geo.beatAt (near.getX()) / grid), k1 = (juce::int64) std::ceil (geo.beatAt (near.getRight()) / grid);
            for (auto k = k0; k <= k1; ++k)
            {
                const double b = (double) k * grid;
                const bool isBar = std::abs (std::fmod (b + 1e-9, bar)) < 1e-6;
                const bool isBeat = std::abs (std::fmod (b + 1e-9, 1.0)) < 1e-6;
                g.setColour (isBar ? colours::lineStrong : isBeat ? colours::line : colours::line.withAlpha (0.45f));
                g.drawVerticalLine ((int) geo.xOf (b), 0.0f, (float) getHeight());
            }
            // the keys and the ruler are the plate: they shade the rows beside and under them
            if (relief::on())
            {
                relief::cast (g, getLocalBounds().toFloat(), relief::From::left, 8.0f, 0.75f);
                relief::cast (g, getLocalBounds().toFloat(), relief::From::above, 7.0f, 0.75f);
            }
            // ghosts: other MIDI clips on the same track
            if (s.ghosts)
                if (auto* ct = dynamic_cast<te::ClipTrack*> (s.clip->getTrack()))
                    for (auto* c : ct->getClips())
                        if (auto* mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && mc != s.clip.get())
                        {
                            const Place place (s, *mc);
                            g.setColour (colours::textFaint.withAlpha (0.35f));
                            for (auto* n : mc->getSequence().getNotes())
                            {
                                const float x0 = place.x (mt::start (n));
                                if (x0 > near.getRight()) break;                      // (they are in order of their starts)
                                const auto r = juce::Rectangle<float> (x0, place.y (n->getNoteNumber()) + 1, juce::jmax (2.0f, place.x (mt::start (n) + mt::length (n)) - x0), s.rowH - 2);
                                if (r.intersects (near)) g.fillRect (r);
                            }
                        }
            // the other open clips: their notes in their own colours (faint in Focus mode)
            for (auto& o : s.others)
            {
                if (o == nullptr) continue;
                EditorState::ColourOf co { *o, s.edit };
                const Place place (s, *o);
                for (auto* n : o->getSequence().getNotes())
                {
                    const auto r = place.rect (*n);
                    if (r.getX() > near.getRight()) break;
                    if (! r.intersects (near)) continue;
                    const bool chosen = ! s.focus && s.isSelected (n);
                    // with Focus on they are grey; under the mouse they show whose they are
                    const auto c = s.focus && s.hoverClip != o.get() ? colours::textFaint.withAlpha (0.4f) : noteColour (n->getVelocity(), co.colour, chosen).withMultipliedAlpha (chosen ? 1.0f : 0.8f);
                    g.setColour (c);
                    g.fillRoundedRectangle (r.reduced (0.5f, 1.0f), 2.0f);
                    if (chosen) { g.setColour (colours::text); g.drawRoundedRectangle (r.reduced (1.0f, 1.5f), 2.0f, 1.2f); }
                }
            }
            // notes
            paintNotes (g, near, wanted);
            // marquee
            if (! marquee.isEmpty())
            {
                g.setColour (colours::selection);
                g.fillRect (marquee);
                g.setColour (colours::accent);
                g.drawRect (marquee, 1.0f);
            }
            // the step cursor
            if (s.stepInput)
            {
                const float x = geo.xOf (s.stepCursor), w = juce::jmax (2.0f, (float) (s.grid() * s.pxPerBeat));
                g.setColour (colours::warn.withAlpha (0.18f));
                g.fillRect (x, 0.0f, w, (float) getHeight());
                g.setColour (colours::warn);
                g.fillRect (x - 1.0f, 0.0f, 2.0f, (float) getHeight());
            }
            // playhead
            look::playhead (g, geo.xOf (s.playheadEditBeat()), (float) getHeight());
            look::cursor (g, s, geo.xOf (s.cursorBeat()), (float) getHeight());
            paintSplit (g);
            cue.draw (g);
        }

        /** The clip's notes, in their order, as one picture; over it the names, and the lines of the notes that are bent. */
        template <typename Wanted>
        void paintNotes (juce::Graphics& g, juce::Rectangle<float> near, Wanted&& wanted)
        {
            struct Item { te::MidiNote* n; juce::Rectangle<float> r; juce::Colour c; float free; };         // free: up to where nothing lies over it
            std::vector<te::MidiNote*> there;
            const Place place (s);
            for (auto* n : s.seq().getNotes())
            {
                const auto r = place.rect (*n);
                if (r.getX() > near.getRight()) break;                                       // (they are in order of their starts)
                if (r.getRight() < near.getX()) continue;
                if (n->state.getNumChildren() == 0 && ! wanted (r)) continue;                // (a bent note's line reaches past its row)
                there.push_back (n);
            }
            std::sort (there.begin(), there.end(), drawnBefore);
            const auto base = clipColour (s);
            const auto shade = juce::Colours::black.withAlpha (0.25f);
            std::vector<Item> notes;
            notes.reserve (there.size());
            plates.begin (g);
            for (auto* n : there)
            {
                const auto r = place.rect (*n);
                const bool selected = s.isSelected (n);
                const auto c = noteFill (*n, base, selected);
                if (n->isMute()) { plates.outline (r.reduced (1.0f, 1.5f), (selected ? colours::text : colours::textFaint).withAlpha (0.9f), selected ? 1.4f : 1.0f); continue; }    // deactivated (0): not played
                plates.add (r.reduced (0.5f, 1.0f), c, selected, s.sounds (*n));
                layChance (*n, r, c);
                plates.bar (velocityBar (*n, r), shade);
                if (n == s.hovered || (s.hoverGroup > 0 && notevar::groupOf (*n) == s.hoverGroup)) plates.outline (r.reduced (0.5f, 1.0f), n == s.hovered ? colours::text : colours::warn, 1.4f);
                notes.push_back ({ n, r, c, 0.0f });
            }
            plates.end (g);
            // (what is written on a note ends where the next one lies over it)
            std::array<float, 128> next;
            next.fill (1.0e9f);
            for (auto i = notes.rbegin(); i != notes.rend(); ++i)
            {
                auto& from = next[(size_t) juce::jlimit (0, 127, i->n->getNoteNumber())];
                i->free = from;
                from = juce::jmin (from, i->r.getX());
            }
            for (auto& i : notes) paintBendsAndName (g, *i.n, i.r, i.c, i.free);
        }

        static juce::Rectangle<float> velocityBar (te::MidiNote& n, juce::Rectangle<float> r)
        {
            return { r.getX() + 2.0f, r.getBottom() - 3.0f, juce::jmax (0.0f, r.getWidth() - 4.0f) * (float) n.getVelocity() / 127.0f, 1.5f };
        }
        void layChance (te::MidiNote& n, juce::Rectangle<float> r, juce::Colour c)
        {
            if (const double ch = notevar::chanceOf (n); ch < 1.0 && r.getWidth() > 6.0f)
            {
                // a chance below 100 %: the note's top edge filled to its chance, the rest hollow
                const auto top = r.reduced (1.5f, 1.0f).withHeight (2.0f);
                plates.bar (top, colours::onFill (c).withAlpha (0.35f));
                plates.bar (top.withWidth (top.getWidth() * (float) ch), colours::onFill (c).withAlpha (0.9f));
            }
            if (notevar::groupOf (n) > 0)
            {
                // one of the group plays: a dot; all of it or none: a square
                if (notevar::groupPlaysAll (n)) plates.bar ({ r.getX() + 2.0f, r.getY() + 2.0f, 3.5f, 3.5f }, colours::warn.withAlpha (0.9f));
                else plates.dot ({ r.getX() + 3.5f, r.getY() + 3.5f }, 2.0f, colours::warn.withAlpha (0.9f));
            }
        }
        void paintBendsAndName (juce::Graphics& g, te::MidiNote& n, juce::Rectangle<float> r, juce::Colour c, float free)
        {
            // MPE: the note's own pitch bend, a line through it a row per semitone (a note bent up an octave reaches 12 rows up)
            if (n.state.getNumChildren() > 0)
                if (const auto bends = tonkori::mpe::bendPoints (n); bends.size() > 1 || (bends.size() == 1 && std::abs (bends.front().second) > 0.01f))
                {
                    juce::Path line;
                    const float mid = r.getCentreY(), x0 = r.getX();
                    float lastY = mid - bends.front().second * s.rowH;
                    line.startNewSubPath (x0 + (float) (bends.front().first * s.pxPerBeat), lastY);
                    for (size_t i = 1; i < bends.size(); ++i)
                    {
                        const float x = x0 + (float) (bends[i].first * s.pxPerBeat), y = mid - bends[i].second * s.rowH;
                        line.lineTo (x, lastY);                 // held until the next point (the engine steps between them)
                        line.lineTo (x, y);
                        lastY = y;
                    }
                    line.lineTo (r.getRight(), lastY);
                    // dark on the note, light over the rows where the bend leaves it
                    const auto over = line.getBounds().expanded (2.0f);
                    if (over.getY() < r.getY() || over.getBottom() > r.getBottom())
                    {
                        juce::Graphics::ScopedSaveState outside (g);
                        g.excludeClipRegion (r.reduced (0.0f, 1.0f).toNearestInt());
                        g.setColour (colours::text.withAlpha (0.8f));
                        g.strokePath (line, juce::PathStrokeType (1.3f));
                    }
                    juce::Graphics::ScopedSaveState inside (g);
                    g.reduceClipRegion (r.reduced (0.0f, 1.0f).toNearestInt());
                    g.setColour (colours::onFill (c).withAlpha (0.85f));
                    g.strokePath (line, juce::PathStrokeType (1.3f));
                }
            if (r.getWidth() > 26 && s.rowH >= 11)
            {
                std::optional<juce::Graphics::ScopedSaveState> only;
                if (free < r.getX() + 40.0f)
                {
                    only.emplace (g);
                    g.reduceClipRegion (juce::Rectangle<float>::leftTopRightBottom (r.getX() - 1.0f, r.getY(), free, r.getBottom()).toNearestInt());
                }
                g.setColour (colours::onFill (c));
                names.draw (g, s, n.getNoteNumber(), r.reduced (3, 0), juce::jmin (10.5f, s.rowH - 3.0f));
            }
        }

        //==============================================================================
        /** While it plays: the clip's beat under the playhead (EditorState::noBeat when nothing sounds). The notes it is in
            are drawn lit, and drawn again as it enters or leaves them. (They are in the order of their starts.) */
        void soundingAt (double beat)
        {
            if (beat == s.soundingBeat) return;
            const double was = std::exchange (s.soundingBeat, beat), last = juce::jmax (was, beat);
            if (! isVisible()) return;
            auto in = [] (te::MidiNote* n, double b) { return b > EditorState::noBeat * 0.5 && mt::start (n) <= b && b < mt::start (n) + mt::length (n); };
            for (auto* n : s.seq().getNotes())
            {
                if (mt::start (n) > last) break;
                if (in (n, was) != in (n, beat)) repaint (noteRect (n).expanded (4.0f).getSmallestIntegerContainer());
            }
        }

        /** The row under the pointer is lit across the floor, and its key says its name (the keys draw that). */
        void pointerAt (const juce::MouseEvent* e)
        {
            const int p = e != nullptr && e->position.y >= 0.0f && e->position.y < (float) getHeight() ? pitchAt (e->position.y) : -1;
            if (p == s.pointerPitch) return;
            for (int was : { s.pointerPitch, p })
                if (const int i = was >= 0 ? rowIndexOf (was) : -1; i >= 0)
                    repaint (0, (int) std::floor ((float) (i - topIndex()) * s.rowH) - 1, getWidth(), (int) std::ceil (s.rowH) + 2);
            const int was = std::exchange (s.pointerPitch, p);
            if (s.pointerRowChanged) s.pointerRowChanged (was, p);
        }
        void mouseEnter (const juce::MouseEvent& e) override { pointerAt (&e); }
        void mouseExit (const juce::MouseEvent&) override    { pointerAt (nullptr); }

        void mouseMove (const juce::MouseEvent& e) override
        {
            pointerAt (&e);
            auto* n = noteAt (e.position);
            if (s.focus && ! s.others.empty()) if (auto* o = n == nullptr ? otherClipAt (e.position) : nullptr; o != s.hoverClip) { s.hoverClip = o; repaint(); }
            if (const int g = n != nullptr ? notevar::groupOf (*n) : 0; g != s.hoverGroup) { s.hoverGroup = g; repaint(); }      // the whole group is lit
            if (s.tool == Tool::draw)       setMouseCursor (pencil::cursor());
            else if (s.tool == Tool::erase) setMouseCursor (juce::MouseCursor::PointingHandCursor);
            else if (s.tool == Tool::split) setMouseCursor (juce::MouseCursor::IBeamCursor);
            else if (n != nullptr)
            {
                const auto r = noteRect (n);
                const bool edge = e.position.x > r.getRight() - juce::jmin (6.0f, r.getWidth() * 0.3f) || e.position.x < r.getX() + juce::jmin (5.0f, r.getWidth() * 0.2f);
                setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
            }
            else setMouseCursor (juce::MouseCursor::NormalCursor);
            if (n)
            {
                juce::String t = notes::noteName (n->getNoteNumber()) + "  velocity " + juce::String (n->getVelocity());
                if (const int r = notevar::velRangeOf (*n); r != 0) t << (r > 0 ? " +" : " ") << juce::String (r) << " range";
                t << "  length " << juce::String (mt::length (n), 3) << " beats";
                if (const double c = notevar::chanceOf (*n); c < 1.0) t << "  chance " << juce::String (juce::roundToInt (c * 100.0)) << " %";
                if (notevar::groupOf (*n) > 0) t << "  (group " << juce::String (notevar::groupOf (*n)) << ")";
                if (n->isMute()) t << "  deactivated";
                setTooltip (t + ".  Cmd-drag up / down: velocity.");
            }
            else setTooltip ("Double-click or Cmd-click to draw a note. Drag to select. Right-click for MIDI tools.");
        }

        /** The grid shown while a note is dragged: the line it is on, and its value by the pointer (ui/GridCue.h). */
        void showGrid (double editBeat, bool free, juce::Point<float> pointer)
        {
            const auto bb = s.edit.tempoSequence.toBarsAndBeats (s.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, editBeat))));
            const int tick = juce::roundToInt (bb.getFractionalBeats().inBeats() * 960.0) % 960;
            cue.show (free ? -1.0f : Geometry { s }.xOf (editBeat),
                      juce::String (bb.bars + 1) + "." + juce::String (bb.getWholeBeats() + 1) + "." + juce::String (tick).paddedLeft ('0', 3)
                          + "   " + (free ? juce::String ("Free") : s.gridName()), pointer);
        }
        GridCue cue { *this };
        GridPull pull;
        ui::WheelSteps wheelRows;

        void mouseDown (const juce::MouseEvent& e) override { press (e); showNow(); }

        void press (const juce::MouseEvent& e)
        {
            grabKeyboardFocus();
            if (e.mods.isPopupMenu())
            {
                // the note under the mouse is the one the menu acts on, unless it is one of several selected (Live)
                if (auto* n = noteAt (e.position); n != nullptr && ! s.isSelected (n)) s.selectOnly (n);
                if (onContextMenu) onContextMenu (e);
                return;
            }
            Geometry geo { s };
            drag = {};
            drag.removals = s.removals;
            drag.downBeat = geo.beatAt (e.position.x);
            drag.downPitch = pitchAt (e.position.y);
            auto* n = noteAt (e.position);
            if (n == nullptr && ! s.focus)
                if (auto* other = otherClipAt (e.position))
                {
                    // a note of another clip: one of those selected is taken with the rest, Shift adds it; else its clip comes to
                    // the front
                    n = otherNoteAt (e.position);
                    if (n == nullptr || (! s.isSelected (n) && ! e.mods.isShiftDown())) { s.setForeground (*other); n = noteAt (e.position); }
                }

            if (s.tool == Tool::erase) { if (n) { s.begin ("Erase note"); s.removeNote (*n); } drag.mode = Mode::erase; return; }
            if (s.tool == Tool::split)
            {
                // a click splits the note there; a drag inside a note moves the place; a line drawn across splits every note it
                // crosses; with Opt, up and down, equal parts (splits() says where, and the button's release does it)
                drag.mode = Mode::split;
                drag.anchor = n;
                splitFrom = splitTo = e.position;
                splitParts = 0;
                splitFree = e.mods.isCommandDown();
                return;
            }
            if (s.tool == Tool::draw)
            {
                // a press on a note takes it away, and the drag goes on taking; on nothing it draws, a note for each step of the grid
                if (n != nullptr) { s.begin ("Erase note"); s.removeNote (*n); drag.mode = Mode::erase; return; }
                s.begin ("Draw notes");
                drag.mode = Mode::run;
                drawRun (drag.downBeat, drag.downPitch, EditorState::pitchLock != e.mods.isAltDown());
                return;
            }
            if (n == nullptr && e.mods.isCommandDown())
            {
                drawNote (drag.downBeat, drag.downPitch);
                return;
            }
            if (n == nullptr)
            {
                if (! e.mods.isShiftDown()) { s.clearSelection(); s.timeSel.reset(); }
                drag.mode = Mode::marquee;
                return;
            }
            if (e.mods.isCommandDown())
            {
                // Live: Cmd-drag a note up or down changes its velocity (the selection's, if it is selected)
                if (! s.isSelected (n)) s.selectOnly (n);
                s.begin ("Velocity");
                drag.mode = Mode::velocity;
                drag.anchor = n;
                for (auto* x : s.selectionAll()) drag.velocities[x] = x->getVelocity();
                return;
            }
            // a note: select, then move / resize / duplicate
            if (e.mods.isShiftDown()) { if (s.isSelected (n)) s.selected.erase (n); else s.selected.insert (n); s.notesChanged(); }
            else if (! s.isSelected (n)) s.selectOnly (n);
            if (! s.isSelected (n)) return;
            const auto r = noteRect (n);
            drag.mode = e.position.x > r.getRight() - juce::jmin (6.0f, r.getWidth() * 0.3f) ? Mode::resizeEnd
                      : e.position.x < r.getX() + juce::jmin (5.0f, r.getWidth() * 0.2f) ? Mode::resizeStart : Mode::move;
            drag.anchor = n;
            drag.anchorStart = mt::start (n);
            if (drag.mode == Mode::move && e.mods.isAltDown())
            {
                // Opt-drag: duplicate, then move the copies
                s.begin ("Duplicate notes");
                std::set<te::MidiNote*> copies;
                for (auto* x : s.selectionAll())
                    if (auto* c = tonkori::mpe::copyNote (s.clipOf (*x).getSequence(), *x, x->getStartBeat(), s.um()))
                    {
                        copies.insert (c);
                        if (x == n) drag.anchor = c;
                    }
                // keep moving the originals' positions via the copies: swap roles
                s.selected = copies;
                drag.copiedAtPress = true;
            }
            else s.begin (drag.mode == Mode::move ? "Move notes" : "Resize notes");
            if (drag.mode == Mode::move) pull.begin (s.beatOf (*n), s.grid()); else pull.begin (0.0, s.grid());
            drag.anchorBeat = s.beatOf (*n);
            for (auto* x : s.selectionAll()) drag.original[x] = { mt::start (x), mt::length (x), x->getNoteNumber(), mt::earliest (s.clipOf (*x)) };
            s.audition (n->getNoteNumber(), n->getVelocity());
        }

        /** A note was removed since the gesture began (Cmd+Z mid-drag, say): the gesture's held
            notes may be gone, so it ends here, touching none of them. */
        bool dragLostItsNotes()
        {
            if (drag.removals == s.removals || drag.mode == Mode::none || drag.mode == Mode::marquee || drag.mode == Mode::erase)
                return false;
            drag = {};
            s.dragEnd();
            return true;
        }

        void mouseDrag (const juce::MouseEvent& e) override { pointerAt (&e); dragTo (e); showNow(); }

        void dragTo (const juce::MouseEvent& e)
        {
            if (dragLostItsNotes()) return;
            Geometry geo { s };
            const double beat = geo.beatAt (e.position.x);
            switch (drag.mode)
            {
                case Mode::velocity:
                {
                    const int dv = (int) std::lround (-e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.15 : 0.6));
                    if (drag.sameAsLast (0.0, dv)) break;
                    s.dragStep();
                    for (auto& [n, v] : drag.velocities)
                        if (s.isSelected (n)) n->setVelocity (juce::jlimit (1, 127, v + dv), s.um());
                    if (drag.anchor) setTooltip ("velocity " + juce::String (drag.anchor->getVelocity()));
                    break;
                }
                case Mode::marquee:
                {
                    marquee = juce::Rectangle<float> (e.mouseDownPosition, e.position);
                    {
                        Geometry g2 { s };
                        const double a = g2.beatAt (marquee.getX()), b = g2.beatAt (marquee.getRight());
                        if (b - a > 1.0e-6) s.timeSel = juce::Range<double> (a, b);
                    }
                    std::set<te::MidiNote*> sel;
                    if (e.mods.isShiftDown()) sel = s.selected;
                    for (auto* c : s.edited())
                    {
                        const Place place (s, *c);
                        for (auto* n : c->getSequence().getNotes()) if (place.rect (*n).intersects (marquee)) sel.insert (n);
                    }
                    s.selected.swap (sel);
                    s.notesChanged();
                    break;
                }
                case Mode::erase:
                    { auto* n = noteAt (e.position); if (n == nullptr && ! s.focus) n = otherNoteAt (e.position); if (n != nullptr) { s.dragStep(); s.removeNote (*n); } }
                    break;
                case Mode::run:
                    drawRun (beat, pitchAt (e.position.y), EditorState::pitchLock != e.mods.isAltDown());
                    break;
                case Mode::split:
                {
                    const auto was = splitArea();
                    splitTo = e.position;
                    splitFree = e.mods.isCommandDown();
                    splitParts = e.mods.isAltDown() && drag.anchor != nullptr ? juce::jlimit (2, 64, 2 + std::abs (e.getDistanceFromDragStartY()) / 8) : 0;
                    repaint (was);
                    repaint (splitArea());
                    break;
                }
                case Mode::draw:
                    if (drag.anchor)
                    {
                        const double end = juce::jmax (drag.anchorStart + s.grid() * (s.snap ? 1.0 : 0.25), s.contentBeatOf (s.snapEditBeat (beat)));
                        if (drag.sameAsLast (end, 0)) break;
                        s.dragStep();
                        mt::set (*s.clip, drag.anchor, drag.anchorStart, end - drag.anchorStart);
                        s.lastLength = end - drag.anchorStart;
                    }
                    break;
                case Mode::move:
                {
                    double dBeat = beat - drag.downBeat;
                    const double from = drag.anchorBeat;
                    // Cmd: free of the grid, or with Snap off, on it. A note that lies off the grid is free as far as the first
                    // line on its way, and on the lines from there
                    const bool free = s.snap == e.mods.isCommandDown();
                    if (! free && ! drag.onLines)
                    {
                        const double g = s.grid(), next = (dBeat >= 0.0 ? std::ceil (from / g - 1.0e-9) : std::floor (from / g + 1.0e-9)) * g;
                        drag.onLines = std::abs (dBeat) >= std::abs (next - from) - 1.0e-9;
                    }
                    if (free || ! drag.onLines) pull.end();
                    else dBeat = pull.to (from + dBeat, s.grid(), s.grid() * s.pxPerBeat).lands - from;          // the note under the mouse stays on the grid
                    const int dPitch = e.mods.isShiftDown() && std::abs (e.getDistanceFromDragStartX()) > std::abs (e.getDistanceFromDragStartY())
                                         ? 0 : pitchAt (e.position.y) - drag.downPitch;
                    const bool lockTime = e.mods.isShiftDown() && std::abs (e.getDistanceFromDragStartY()) > std::abs (e.getDistanceFromDragStartX());
                    if (e.getDistanceFromDragStart() > 2) showGrid (from + (lockTime ? 0.0 : dBeat), free || ! drag.onLines, e.position);
                    // Opt pressed on the way: the notes leave copies where they were; let go, they take them back
                    if (! drag.copiedAtPress && e.mods.isAltDown() != ! drag.left.empty()) leaveCopies (e.mods.isAltDown());
                    if (drag.sameAsLast (lockTime ? 0.0 : dBeat, dPitch)) break;             // on the grid, most steps move nothing
                    s.dragStep();
                    for (auto& [n, o] : drag.original)
                    {
                        if (! s.isSelected (n)) continue;
                        mt::set (*s.clip, n, juce::jmax (o.least, o.start + (lockTime ? 0.0 : dBeat)), o.length);
                        n->setNoteNumber (juce::jlimit (0, 127, o.pitch + dPitch), s.um());
                    }
                    if (dPitch != drag.lastPitchShift && drag.anchor) { s.audition (drag.anchor->getNoteNumber(), drag.anchor->getVelocity(), 180); drag.lastPitchShift = dPitch; }
                    break;
                }
                case Mode::resizeEnd:
                case Mode::resizeStart:
                {
                    double d = beat - drag.downBeat;
                    const bool free = s.snap == e.mods.isCommandDown();
                    if (free) pull.end(); else d = pull.to (d, s.grid(), s.grid() * s.pxPerBeat).lands;
                    if (drag.anchor != nullptr && e.getDistanceFromDragStart() > 2)
                        if (const auto o = drag.original.find (drag.anchor); o != drag.original.end())
                            showGrid (drag.anchorBeat + (drag.mode == Mode::resizeEnd ? o->second.length : 0.0) + d, free, e.position);
                    if (drag.sameAsLast (d, 0)) break;
                    s.dragStep();
                    for (auto& [n, o] : drag.original)
                    {
                        if (drag.mode == Mode::resizeEnd)
                            mt::set (*s.clip, n, o.start, juce::jmax (s.grid() * 0.25, o.length + d));
                        else
                        {
                            const double ns = juce::jmin (o.start + o.length - s.grid() * 0.25, o.start + d);
                            mt::set (*s.clip, n, ns, o.start + o.length - ns);
                        }
                    }
                    if (drag.anchor) s.lastLength = mt::length (drag.anchor);
                    break;
                }
                case Mode::none: break;
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (drag.mode == Mode::split) { repaint (splitArea()); splitThem(); }
            // what was put down wins over what lay there at its pitch
            if ((drag.mode == Mode::move || drag.mode == Mode::resizeStart || drag.mode == Mode::resizeEnd) && drag.moved && ! dragLostItsNotes())
                settle (s.selected);
            else if (drag.mode == Mode::draw && drag.anchor != nullptr && ! dragLostItsNotes()) settle ({ drag.anchor });
            else if (drag.mode == Mode::run && ! dragLostItsNotes())
            {
                std::set<te::MidiNote*> drawn;
                for (auto& [step, n] : drag.drawn) drawn.insert (n);
                settle (drawn);
                s.selected = drawn;
            }
            // a click on nothing puts the cursor there: Play, Paste and Split begin at it
            if (drag.mode == Mode::marquee && marquee.getWidth() < 3.0f && marquee.getHeight() < 3.0f) s.cursorTo (s.snap ? std::round (drag.downBeat / s.grid()) * s.grid() : drag.downBeat);
            if (drag.moved || drag.mode == Mode::run || drag.mode == Mode::draw) s.hand();
            marquee = {};
            drag = {};
            pull.end();
            cue.end();
            s.dragEnd();
            showNow();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override { doubleClick (e); showNow(); }

        void doubleClick (const juce::MouseEvent& e)
        {
            if (s.tool != Tool::select) return;
            auto* n = noteAt (e.position);
            if (n == nullptr && ! s.focus) n = otherNoteAt (e.position);
            if (n != nullptr) { s.begin ("Delete note"); s.removeNote (*n); return; }
            Geometry geo { s };
            drawNote (geo.beatAt (e.position.x), pitchAt (e.position.y));
            drag = {};
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            {
                const double anchor = Geometry { s }.beatAt (e.position.x);
                s.pxPerBeat = juce::jlimit (4.0, 2000.0, s.pxPerBeat * std::exp (w.deltaY * 1.5));
                s.viewStart = anchor - e.position.x / s.pxPerBeat;
            }
            else if (e.mods.isAltDown())
                s.rowH = juce::jlimit (6.0f, 40.0f, s.rowH * std::exp (w.deltaY * 1.2f));
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
                s.viewStart -= ui::wheelPixels (w.deltaX != 0 ? w.deltaX : w.deltaY, w, getWidth() * 0.5) / s.pxPerBeat;
            else if (const int by = wheelRows.take (ui::wheelPixels (w.deltaY, w, 24.0 * s.rowH) / s.rowH); by != 0)
                s.topPitch = juce::jlimit (8, 127, s.topPitch + by);
            else return;                                      // (less than a row: it waits for the next step)
            s.changed();
            showNow();
        }

        void mouseMagnify (const juce::MouseEvent& e, float scale) override
        {
            const double anchor = Geometry { s }.beatAt (e.position.x);
            s.pxPerBeat = juce::jlimit (4.0, 2000.0, s.pxPerBeat * scale);
            s.viewStart = anchor - e.position.x / s.pxPerBeat;
            s.changed();
            showNow();
        }

        /** One of the other open clips with a note under the point. */
        te::MidiClip* otherClipAt (juce::Point<float> p)
        {
            for (auto& o : s.others)
            {
                if (o == nullptr) continue;
                const Place place (s, *o);
                for (auto* n : o->getSequence().getNotes()) if (place.rect (*n).contains (p)) return o.get();
            }
            return nullptr;
        }

        te::MidiNote* otherNoteAt (juce::Point<float> p)
        {
            if (auto* o = otherClipAt (p))
            {
                const Place place (s, *o);
                for (auto* n : o->getSequence().getNotes()) if (place.rect (*n).contains (p)) return n;
            }
            return nullptr;
        }
        /** What was put down wins over what lay there at its pitch, each in its own clip. */
        void settle (const std::set<te::MidiNote*>& placed)
        {
            for (auto* c : s.edited())
            {
                std::set<te::MidiNote*> own;
                for (auto* n : c->getSequence().getNotes()) if (placed.count (n)) own.insert (n);
                if (! own.empty()) mt::settleOverlaps (*c, own);
            }
        }

        te::MidiNote* noteAt (juce::Point<float> p)
        {
            auto& ns = s.seq().getNotes();
            const Place place (s);
            te::MidiNote* top = nullptr;                // the one lying on top
            for (auto* n : ns)
                if (place.rect (*n).expanded (1.0f, 0).contains (p) && (top == nullptr || drawnBefore (top, n))) top = n;
            return top;
        }

    private:
        EditorState& s;
        static constexpr float margin = 3.0f;       // a note's lit edge and shadow reach this far past it
        Shown shown;
        look::Names names;
        look::Plates plates;
        int shownRows = -1;
        juce::Rectangle<float> shownMarquee;
        std::optional<juce::Range<double>> shownTime;

        /** What the mouse just did, shown by every view in the same event. */
        void showNow() { refresh(); s.showNow(); }

        void showMarquee()
        {
            repaintDifference (*this, std::exchange (shownMarquee, marquee), marquee, false);
            if (shownTime == s.timeSel) return;
            Geometry geo { s };
            auto band = [&] (const std::optional<juce::Range<double>>& r)
            {
                return r ? juce::Rectangle<float>::leftTopRightBottom (geo.xOf (r->getStart()), 0.0f, geo.xOf (r->getEnd()), (float) getHeight()) : juce::Rectangle<float>();
            };
            repaintDifference (*this, band (std::exchange (shownTime, s.timeSel)), band (s.timeSel), true);
        }

        enum class Mode { none, marquee, move, resizeStart, resizeEnd, draw, erase, velocity, run, split };
        struct Orig { double start, length; int pitch; double least; };
        struct Drag
        {
            Mode mode = Mode::none;
            double downBeat = 0, anchorStart = 0, anchorBeat = 0;
            int downPitch = 60, lastPitchShift = 0, removals = 0;
            te::MidiNote* anchor = nullptr;
            std::map<te::MidiNote*, Orig> original;
            std::map<te::MidiNote*, int> velocities;
            /** Whether this step asks for what the last one did (then there is nothing to change). */
            bool sameAsLast (double beats, int steps)
            {
                if (moved && beats == lastBeats && steps == lastSteps) return true;
                moved = true; lastBeats = beats; lastSteps = steps;
                return false;
            }
            bool moved = false;
            double lastBeats = 0;
            int lastSteps = 0;
            bool onLines = false;                                        // it has reached the first line of the grid on its way
            bool copiedAtPress = false;
            std::vector<te::MidiNote*> left;                             // the copies left where the notes were
            std::map<juce::int64, te::MidiNote*> drawn;                  // Draw: the note of each step of the grid
            bool running = false;                                        // Draw: the run has taken its first step
            juce::int64 lastStep = 0;
            int lastPitch = 60;
        } drag;
        juce::Point<float> splitFrom, splitTo;
        int splitParts = 0;
        bool splitFree = false;

        /** Opt during a move: copies at the places the notes came from, or taken away again. */
        void leaveCopies (bool leave)
        {
            if (leave)
                for (auto& [n, o] : drag.original)
                {
                    if (! s.isSelected (n)) continue;
                    if (auto* c = tonkori::mpe::copyNote (s.clipOf (*n).getSequence(), *n, te::BeatPosition::fromBeats (o.start), s.um()))
                    {
                        mt::set (*s.clip, c, o.start, o.length);
                        c->setNoteNumber (o.pitch, s.um());
                        drag.left.push_back (c);
                    }
                }
            else
            {
                for (auto* n : std::exchange (drag.left, {})) s.removeNote (*n);
                drag.removals = s.removals;
            }
        }

        /** Draw, brought to a beat and a pitch: a note on every step of the grid from the last one to here. Locked to its row, a
            drag back takes the notes past the pointer away; free, it follows the pointer and rubs out what it passes over. */
        void drawRun (double editBeat, int pitch, bool locked)
        {
            const double g = s.grid();
            const auto here = (juce::int64) std::floor (editBeat / g + 1.0e-9);
            const auto down = (juce::int64) std::floor (drag.downBeat / g + 1.0e-9);
            if (! std::exchange (drag.running, true)) { drag.lastStep = here; drag.lastPitch = pitch; }       // (the run's first step; steps before the content's first beat draw nothing)
            const auto from = drag.lastStep;
            const int fromPitch = drag.lastPitch;
            bool any = false;
            for (auto q = from;; q += here > from ? 1 : -1)
            {
                const int p = locked ? drag.downPitch : here == from ? pitch : juce::roundToInt (juce::jmap ((double) q, (double) from, (double) here, (double) fromPitch, (double) pitch));
                auto& in = s.clipAt ((double) q * g);                      // (another open clip, where the one in front does not reach)
                const double at = (double) q * g - mt::contentStart (in);
                if (auto it = drag.drawn.find (q); it != drag.drawn.end())
                {
                    if (it->second->getNoteNumber() != p) { it->second->setNoteNumber (p, s.um()); s.audition (p, 100, 160); any = true; }
                }
                else if (at >= mt::earliest (in) - 1.0e-9)
                {
                    if (! locked)
                        for (auto* n : mt::allNotes (in))
                            if (n->getNoteNumber() == p && mt::start (n) > at - 1.0e-6 && mt::start (n) < at + g - 1.0e-6) in.getSequence().removeNote (*n, s.um());
                    if (auto* n = in.getSequence().addNote (p, te::BeatPosition::fromBeats (juce::jmax (mt::earliest (in), at)), te::BeatDuration::fromBeats (g), 100, 0, s.um())) { drag.drawn[q] = n; s.audition (p, 100, 160); any = true; }
                }
                if (q == here) break;
            }
            if (locked)
                for (auto it = drag.drawn.begin(); it != drag.drawn.end();)
                    if (here >= down ? it->first > here || it->first < down : it->first < here || it->first > down) { s.removeNote (*it->second); it = drag.drawn.erase (it); any = true; }
                    else ++it;
            drag.lastStep = here; drag.lastPitch = pitch;
            drag.removals = s.removals;                                  // (its own; anyone else's ends the gesture)
            if (any) s.dragStep();
            s.lastLength = g;
        }

        /** Where the Split tool would cut now: each note, and the content beats inside it. */
        std::vector<std::pair<te::MidiNote*, std::vector<double>>> splits()
        {
            std::vector<std::pair<te::MidiNote*, std::vector<double>>> out;
            Geometry geo { s };
            if (splitParts > 1)
            {
                for (auto* n : s.isSelected (drag.anchor) ? s.selection() : mt::Notes { drag.anchor })
                {
                    std::vector<double> at;
                    for (int k = 1; k < splitParts; ++k) at.push_back (mt::start (n) + mt::length (n) * k / splitParts);
                    out.push_back ({ n, at });
                }
                return out;
            }
            const float top = juce::jmin (splitFrom.y, splitTo.y), bottom = juce::jmax (splitFrom.y, splitTo.y);
            const bool line = bottom - top > s.rowH * 0.6f;
            const Place place (s);
            for (auto* n : s.seq().getNotes())
            {
                const auto r = place.rect (*n);
                const float cy = r.getCentreY();
                if (line ? cy < top - 1.0f || cy > bottom + 1.0f : n != drag.anchor) continue;
                const float x = line ? splitFrom.x + (splitTo.x - splitFrom.x) * juce::jlimit (0.0f, 1.0f, (cy - splitFrom.y) / (splitTo.y - splitFrom.y)) : splitTo.x;
                double beat = geo.beatAt (x);
                if (s.snap != splitFree) beat = s.snapEditBeat (beat, true);
                beat = s.contentBeatOf (beat);
                if (beat > mt::start (n) + 1.0e-6 && beat < mt::start (n) + mt::length (n) - 1.0e-6) out.push_back ({ n, { beat } });
            }
            return out;
        }
        void splitThem()
        {
            if (drag.removals != s.removals) return;
            const auto cuts = splits();
            if (cuts.empty()) return;
            s.begin (splitParts > 1 ? "Chop notes" : cuts.size() > 1 ? "Split notes" : "Split note");
            for (auto& [n, at] : cuts)
                if (splitParts > 1) mt::cutInto (*s.clip, { n }, splitParts);
                else mt::splitAt (*s.clip, { n }, at.front());
        }
        juce::Rectangle<int> splitArea()
        {
            auto a = juce::Rectangle<float> (splitFrom, splitTo).expanded (4.0f);
            if (drag.mode != Mode::split) return a.getSmallestIntegerContainer();
            for (auto& [n, at] : splits()) a = a.getUnion (noteRect (n).expanded (3.0f));
            return a.getSmallestIntegerContainer();
        }
        void paintSplit (juce::Graphics& g)
        {
            if (drag.mode != Mode::split) return;
            Geometry geo { s };
            g.setColour (colours::warn);
            for (auto& [n, at] : splits())
            {
                const auto r = noteRect (n);
                for (double b : at) g.fillRect (geo.xOf (s.editBeatOf (b)) - 0.75f, r.getY() - 1.0f, 1.5f, r.getHeight() + 2.0f);
            }
            if (std::abs (splitTo.y - splitFrom.y) > s.rowH * 0.6f && splitParts == 0) { g.setColour (colours::warn.withAlpha (0.7f)); g.drawLine ({ splitFrom, splitTo }, 1.2f); }
        }
        juce::Rectangle<float> marquee;

        void drawNote (double editBeat, int pitch)
        {
            s.begin ("Draw note");
            const double from = s.snap ? std::floor (editBeat / s.grid() + 1e-9) * s.grid() : editBeat;
            if (auto& in = s.clipAt (from); &in != s.clip.get()) s.setForeground (in);           // (over another open clip it is drawn in that one)
            const double start = s.contentBeatOf (from);
            if (start < mt::earliest (*s.clip) - 1.0e-9) return;                                // (before the content's first beat no note can lie)
            const double len = s.tool == Tool::draw ? s.grid() : juce::jmax (s.grid(), s.lastLength);
            if (auto* n = s.seq().addNote (pitch, te::BeatPosition::fromBeats (start), te::BeatDuration::fromBeats (len), 100, 0, s.um()))
            {
                s.selectOnly (n);
                drag.mode = Mode::draw;
                drag.anchor = n;
                drag.anchorStart = start;
                s.audition (pitch, 100);
            }
        }
    };

    //==============================================================================
    /** The whole clip in a strip, and the part of it in view as a window over it: drag the window to scroll, one of its edges for
        a wider or narrower view, up and down to zoom. A press outside it brings the view there. */
    class Overview : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        explicit Overview (EditorState& st) : s (st) { setTooltip ("The whole clip. Drag the window to scroll, its edges to show more or less, up or down to zoom; double-click for all of it"); }
        static constexpr int height = 18;

        /** What the strip spans. */
        juce::Range<double> all() const
        {
            auto r = s.heardBeats().getUnionWith (s.clipBeats());
            for (auto& o : s.others) if (o != nullptr) r = r.getUnionWith ({ mt::clipStartBeat (*o), mt::clipEndBeat (*o) });
            return r.expanded (0.25);
        }
        float xOf (double beat) const { const auto r = all(); return (float) ((beat - r.getStart()) / r.getLength() * getWidth()); }
        double beatAt (float x) const { const auto r = all(); return r.getStart() + x / (double) juce::jmax (1, getWidth()) * r.getLength(); }
        juce::Range<double> inView() const { return { s.viewStart, s.viewStart + s.viewWidth / s.pxPerBeat }; }

        void paint (juce::Graphics& g) override
        {
            // the notes are drawn once for each change of them, not for each step of the view
            const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            if (! picture.isValid() || drawn != wanted() || pictureScale != scale)
            {
                if (! picture.isValid() || pictureScale != scale || g.getClipBounds().contains (getLocalBounds())) { draw (scale); drawn = wanted(); pictureScale = scale; }
                else if (! isTimerRunning()) startTimer (80);              // (only a part is asked for: the rest would keep the old one)
            }
            g.drawImage (picture, getLocalBounds().toFloat());
            const auto v = inView();
            const float x0 = juce::jlimit (0.0f, (float) getWidth(), xOf (v.getStart())), x1 = juce::jlimit (0.0f, (float) getWidth(), xOf (v.getEnd()));
            g.setColour (colours::bg.withAlpha (0.55f));
            g.fillRect (0.0f, 0.0f, x0, (float) getHeight());
            g.fillRect (x1, 0.0f, (float) getWidth() - x1, (float) getHeight());
            g.setColour (colours::textDim);
            g.drawRect (juce::Rectangle<float>::leftTopRightBottom (x0, 0.0f, x1, (float) getHeight()), 1.0f);
        }
        /** The view moved: at once. The notes changed: when they have been still for a moment. */
        void refresh()
        {
            if (! isVisible()) return;
            if (const auto v = inView(); v != shownView) { shownView = v; repaint(); }
            if (drawn != wanted() && ! isTimerRunning()) startTimer (80);
        }
        void refreshAll() { refresh(); }

        void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (edgeAt (e.position.x) != 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            s.hand();
            edge = edgeAt (e.position.x);
            from = inView();
            if (edge == 0 && ! from.contains (beatAt (e.position.x))) { s.viewStart = beatAt (e.position.x) - from.getLength() * 0.5; from = inView(); s.changed(); }
            strip = all();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const double by = e.getDistanceFromDragStartX() / (double) juce::jmax (1, getWidth()) * strip.getLength();
            auto to = from;
            if (edge < 0) to.setStart (juce::jmin (from.getEnd() - 0.25, from.getStart() + by));
            else if (edge > 0) to.setEnd (juce::jmax (from.getStart() + 0.25, from.getEnd() + by));
            else
            {
                const double wide = from.getLength() * std::exp (-e.getDistanceFromDragStartY() * 0.01), mid = (from.getStart() + from.getEnd()) * 0.5 + by;
                to = { mid - wide * 0.5, mid + wide * 0.5 };
            }
            s.pxPerBeat = juce::jlimit (4.0, 2000.0, s.viewWidth / to.getLength());
            s.viewStart = to.getStart();
            s.changed();
        }
        void mouseDoubleClick (const juce::MouseEvent&) override { s.keepZoom(); s.fitTime(); }

    private:
        void timerCallback() override { stopTimer(); repaint(); }
        /** What the picture was made of. */
        struct Made
        {
            int notes = -1, width = 0;
            juce::Range<double> span;
            double start = 0;
            juce::uint32 colour = 0, floor = 0;
            bool operator!= (const Made& o) const { return notes != o.notes || width != o.width || span != o.span || start != o.start || colour != o.colour || floor != o.floor; }
        };
        Made wanted() const { return { s.notesVersion, getWidth(), all(), s.contentStart(), clipColour (s).getARGB(), colours::bg.getARGB() }; }
        void draw (float scale)
        {
            picture = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true, juce::SoftwareImageType());
            juce::Graphics g (picture);
            g.addTransform (juce::AffineTransform::scale (scale));
            g.fillAll (colours::bg);
            std::vector<te::MidiClip*> clips;                       // (every open one, the one in front last, over the rest)
            for (auto& o : s.others) if (o != nullptr) clips.push_back (o.get());
            clips.push_back (s.clip.get());
            int lo = 127, hi = 0;
            for (auto* k : clips) for (auto* n : k->getSequence().getNotes()) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
            const float each = ((float) getHeight() - 5.0f) / (float) juce::jmax (6, hi - lo + 1);
            const auto r = all();
            const double per = getWidth() / r.getLength();
            for (auto* k : clips)
            {
            const double at = mt::contentStart (*k);
            g.setColour (EditorState::ColourOf (*k, s.edit).colour.withAlpha (k == s.clip.get() ? 0.85f : 0.45f));
            for (auto* n : k->getSequence().getNotes())
                g.fillRect ((float) ((at + mt::start (n) - r.getStart()) * per), 2.0f + (float) (hi - n->getNoteNumber()) * each, juce::jmax (1.0f, (float) (mt::length (n) * per)), juce::jmax (1.0f, each));
            }
        }
        juce::Image picture;
        float pictureScale = 0;
        Made drawn;
        juce::Range<double> shownView;
        int edgeAt (float x) const { const auto v = inView(); return std::abs (x - xOf (v.getStart())) < 5.0f ? -1 : std::abs (x - xOf (v.getEnd())) < 5.0f ? 1 : 0; }
        EditorState& s;
        int edge = 0;
        juce::Range<double> from, strip;
    };

    //==============================================================================
    /** With several clips open: a bar for each over the ruler, in its colour, a row for each track. Click one to bring its clip to
        the front; drag its right end to make it longer or shorter. */
    class ClipBars : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ClipBars (EditorState& st) : s (st) {}
        static constexpr int rowHeight = 13;

        /** The open clips' tracks, top to bottom. */
        std::vector<te::Track*> tracks() const
        {
            std::vector<te::Track*> t;
            for (auto* c : clips()) if (auto* k = c->getTrack(); k != nullptr && std::find (t.begin(), t.end(), k) == t.end()) t.push_back (k);
            const auto all = te::getAudioTracks (s.edit);
            std::sort (t.begin(), t.end(), [&all] (auto* a, auto* b) { return all.indexOf (dynamic_cast<te::AudioTrack*> (a)) < all.indexOf (dynamic_cast<te::AudioTrack*> (b)); });
            return t;
        }
        int wantedHeight() const { return s.others.empty() ? 0 : (int) tracks().size() * rowHeight + 2; }
        juce::Rectangle<float> barOf (te::MidiClip& c) const
        {
            const auto t = tracks();
            const auto row = (float) std::distance (t.begin(), std::find (t.begin(), t.end(), c.getTrack()));
            const float x0 = (float) ((mt::clipStartBeat (c) - s.viewStart) * s.pxPerBeat), x1 = (float) ((mt::clipEndBeat (c) - s.viewStart) * s.pxPerBeat);
            return { x0, row * (float) rowHeight + 1.0f, juce::jmax (4.0f, x1 - x0), (float) rowHeight - 1.0f };
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::bg);
            for (auto* c : clips())
            {
                const bool front = c == s.clip.get();
                const auto r = barOf (*c).reduced (0.5f, 0.5f);
                const auto colour = EditorState::ColourOf (*c, s.edit).colour;
                g.setColour (colour.withAlpha (front ? 0.95f : s.focus ? 0.25f : 0.45f));
                g.fillRoundedRectangle (r, 2.5f);
                if (front) { g.setColour (colours::text); g.drawRoundedRectangle (r, 2.5f, 1.0f); }
                g.setColour (front ? colour.contrasting (0.85f) : colours::textDim);
                g.setFont (font (10.0f, front));
                g.drawText (c->getName(), r.withLeft (juce::jmax (0.0f, r.getX())).reduced (5.0f, 0.0f), juce::Justification::centredLeft, true);
            }
        }
        void refresh() { if (isVisible()) repaint(); }
        void refreshAll() { refresh(); }

        void mouseMove (const juce::MouseEvent& e) override
        {
            auto* c = clipUnder (e.position);
            const bool end = c != nullptr && e.position.x > barOf (*c).getRight() - 6.0f;
            setMouseCursor (end ? juce::MouseCursor::LeftRightResizeCursor : c != nullptr ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            setTooltip (c == nullptr ? juce::String() : end ? "Drag: " + c->getName() + " longer or shorter" : c->getName() + ". Click to edit it" + (c == s.clip.get() ? " (it is in front)" : ""));
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            held = false;
            auto* c = clipUnder (e.position);
            if (c == nullptr) return;
            const auto r = barOf (*c);
            s.setForeground (*c);
            held = e.position.x > r.getRight() - 6.0f;
            if (held) { s.begin ("Clip end"); grip = r.getRight() - e.position.x; }
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! held) return;
            const double to = s.viewStart + (e.position.x + grip) / s.pxPerBeat;
            s.placeEdge (false, s.snap != e.mods.isCommandDown() ? s.snapEditBeat (to, true) : to);
            s.dragStep();
        }
        void mouseUp (const juce::MouseEvent&) override { if (std::exchange (held, false)) s.dragEnd(); }

    private:
        std::vector<te::MidiClip*> clips() const { std::vector<te::MidiClip*> v; for (auto& o : s.others) if (o != nullptr) v.push_back (o.get()); if (s.clip != nullptr) v.push_back (s.clip.get()); return v; }
        te::MidiClip* clipUnder (juce::Point<float> p) const { te::MidiClip* c = nullptr; for (auto* k : clips()) if (barOf (*k).contains (p)) c = k; return c; }
        EditorState& s;
        bool held = false;
        float grip = 0;
    };

    //==============================================================================
    /** The chords the notes make, named over the roll (Cubase's and Studio One's chord track, Logic's chord
        detection). Click one to select its notes. Spelt in the editor's key (Bb in F, A# in E; lead-sheet spelling
        with no key). */
    class ChordStrip : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ChordStrip (EditorState& st) : s (st)
        {
            setTooltip ("The chords the notes make (two or more struck together, with what is held under them). Click one to select its notes.");
        }

        /** Notes changed: named again, and drawn again if a name or its place differs. */
        void refresh()
        {
            if (! isVisible()) return;
            const auto was = kept;
            const auto& is = spans();
            const auto same = [] (const chords::Span& a, const chords::Span& b) { return a.start == b.start && a.end == b.end && a.name == b.name; };
            if (was.size() != is.size() || ! std::equal (was.begin(), was.end(), is.begin(), same)) repaint();
        }
        void refreshAll() { keptAt = -1; repaint(); }

        /** The chords, in edit beats. Kept until the notes, the key or the clip's place change. */
        const std::vector<chords::Span>& spans() const
        {
            const double from = s.contentStart();
            if (keptAt == s.notesVersion && keptFrom == from && keptRoot == s.scale.root && keptType == s.scale.type) return kept;
            keptAt = s.notesVersion; keptFrom = from; keptRoot = s.scale.root; keptType = s.scale.type;
            kept = workOut (from);
            return kept;
        }

    private:
        mutable std::vector<chords::Span> kept;
        mutable int keptAt = -1, keptRoot = -1, keptType = -1;
        mutable double keptFrom = 0.0;

        std::vector<chords::Span> workOut (double from) const
        {
            std::vector<chords::Note> ns;
            for (auto* n : s.seq().getNotes())
                if (! n->isMute()) ns.push_back ({ mt::start (n) + from, mt::length (n), n->getNoteNumber() });
            const auto st = s.scale.steps();
            const bool minor = std::find (st.begin(), st.end(), 3) != st.end() && std::find (st.begin(), st.end(), 4) == st.end();
            return chords::spans (ns, s.scale.type == 0 ? chords::Spelling::common : chords::spellingForKey (s.scale.root, minor));
        }

    public:
        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
            g.fillAll (colours::lane);
            const auto& all = spans();
            const auto near = g.getClipBounds().toFloat().expanded (2.0f);
            g.setFont (fontMedium (11.5f));
            for (auto& sp : all)
            {
                const float x0 = geo.xOf (sp.start), x1 = geo.xOf (sp.end);
                if (x1 < near.getX() || x0 > near.getRight()) continue;
                const auto r = juce::Rectangle<float> (x0 + 1.0f, 2.0f, juce::jmax (2.0f, x1 - x0 - 2.0f), (float) getHeight() - 4.0f);
                // a small plate on the floor, its name in ink; the start marked, as a chord symbol sits on its beat
                g.setColour (colours::panelHi);
                g.fillRoundedRectangle (r, 2.5f);
                g.setColour (colours::lineStrong);
                g.fillRect (r.withWidth (1.5f));
                g.setColour (colours::text);
                g.drawText (sp.name, r.reduced (5.0f, 0.0f), juce::Justification::centredLeft, true);
            }
            if (all.empty())
            {
                g.setColour (colours::textFaint);
                g.setFont (font (10.5f));
                g.drawText ("Chords appear here when two or more notes are struck together", getLocalBounds().reduced (8, 0), juce::Justification::centredLeft, true);
            }
            g.setColour (colours::line);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            Geometry geo { s };
            const double b = geo.beatAt (e.position.x);
            const auto all = spans();
            const chords::Span* at = nullptr;
            for (auto& sp : all) if (b >= sp.start && b < sp.end) at = &sp;
            if (! e.mods.isPopupMenu()) { if (at != nullptr) selectChord (*at); return; }
            juce::PopupMenu m;
            if (at != nullptr)
            {
                m.addSectionHeader (at->name);
                m.addItem ("Select its notes", [this, sp = *at] { selectChord (sp); });
            }
            juce::StringArray names;
            for (auto& sp : all) names.add (sp.name);
            m.addItem ("Copy the chords as text  (" + juce::String ((int) names.size()) + ")", ! names.isEmpty(), false,
                       [names] { juce::SystemClipboard::copyTextToClipboard (names.joinIntoString (" | ")); });
            m.addSeparator();
            m.addItem ("Hide chord names", [this] { if (onHide) onHide(); });
            tonkori::ui::showMenu ("midi.chords", guardedMenu (m, *this), juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        std::function<void()> onHide;

        /** Selects the notes of a chord: those of its pitches that sound in its span. */
        void selectChord (const chords::Span& sp)
        {
            s.selected.clear();
            for (auto* n : s.seq().getNotes())
            {
                const double ns = s.editBeatOf (mt::start (n)), ne = ns + mt::length (n);
                if (ns < sp.end - 1e-9 && ne > sp.start + 1e-9 && std::find (sp.pitches.begin(), sp.pitches.end(), n->getNoteNumber()) != sp.pitches.end())
                    s.selected.insert (n);
            }
            s.notesChanged();
        }

    private:
        EditorState& s;
    };

    //==============================================================================
    /** Chooses what a drag in the lane draws: freehand, a line, a curve, or a wave a beat long at a 1/16 grid
        (four grid steps). Shows the shape's glyph. */
    /** Beside a lane: what it shows (click to choose), and the value of the cap under the mouse. */
    class LaneHead : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        LaneHead() { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("What this lane shows. Click to choose, or to show or hide a second lane"); }
        std::function<void()> onClick;
        std::function<juce::String()> name;
        void say (const juce::String& v) { if (v != value) { value = v; repaint(); } }
        const juce::String& says() const { return value; }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (isMouseOver() ? colours::text : colours::textDim);
            g.setFont (font (10.0f));
            g.drawFittedText (name ? name().upToFirstOccurrenceOf (" (", false, false) : juce::String(), r.removeFromTop (24.0f).toNearestInt(), juce::Justification::centredTop, 2, 0.85f);
            g.setColour (colours::text);
            g.setFont (mono (11.5f));
            g.drawText (value, r.removeFromTop (15.0f), juce::Justification::centred, false);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override { if (onClick && getLocalBounds().contains (e.getPosition())) onClick(); }

    private:
        juce::String value;
    };

    class ShapeButton : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ShapeButton (EditorState& st) : s (st)
        {
            setTooltip ("What a drag in the lane draws: freehand, a line, a curve, or a sine, triangle, square or saw wave "
                        "(a period is four grid steps; the drag's height is the wave's depth)");
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        static juce::Path glyph (mt::DrawShape k, juce::Rectangle<float> r)
        {
            juce::Path p;
            const int steps = 48;
            for (int i = 0; i <= steps; ++i)
            {
                const double t = (double) i / steps;
                double y;
                if (k == mt::DrawShape::free) y = 0.5 + 0.35 * std::sin (t * 7.0) * std::cos (t * 3.1);
                else if (mt::isWave (k)) y = 0.5 - 0.42 * mt::shapeLevel (k, t, t * 1.5);
                else y = 0.92 - 0.84 * mt::shapeLevel (k, t, 0.0);
                const float x = r.getX() + (float) t * r.getWidth(), yy = r.getY() + (float) y * r.getHeight();
                if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
            }
            return p;
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (isMouseOver() ? colours::panel : colours::panelHi);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (colours::text);
            g.strokePath (glyph (s.drawShape, r.reduced (7.0f, 6.0f)), juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

        void mouseDown (const juce::MouseEvent&) override
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Draw in the lane");
            for (auto k : { mt::DrawShape::free, mt::DrawShape::line, mt::DrawShape::curve, mt::DrawShape::sine,
                            mt::DrawShape::triangle, mt::DrawShape::square, mt::DrawShape::saw })
            {
                auto d = std::make_unique<juce::DrawablePath>();
                d->setPath (glyph (k, { 0.0f, 0.0f, 22.0f, 12.0f }));
                d->setStrokeType (juce::PathStrokeType (1.3f));
                d->setStrokeFill (colours::text);
                d->setFill (juce::Colours::transparentBlack);
                juce::PopupMenu::Item item (mt::drawShapeName (k));
                item.setTicked (s.drawShape == k).setImage (std::move (d)).setAction ([this, k] { s.drawShape = k; s.changed(); repaint(); });
                m.addItem (std::move (item));
            }
            guardedMenu (m, *this).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        }

    private:
        EditorState& s;
    };

    //==============================================================================
    /** Velocity, or a controller (CC, pitch bend, pressure), under the notes. */
    class ControllerLane : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        ControllerLane (EditorState& st, int& shows) : s (st), type (shows)
        {
            setOpaque (true);
            setTooltip ("Drag a stem's cap for that note (or all that are selected; Shift-click selects it, a double-click clears its range). Elsewhere a drag draws "
                        "(the shape button on the left: freehand, line, curve or a wave; Shift: a straight line). "
                        "Opt-drag erases controller points. Velocity: Cmd-drag sets each note's velocity range; "
                        "with notes selected, the frame's handles scale (top), lift (bottom) or tilt (corners) their velocities.");
        }

        static juce::String laneName (int type)
        {
            if (type == EditorState::laneChance) return "Chance";
            if (type == EditorState::laneRelease) return "Release velocity";
            if (type == EditorState::laneBend) return "Note bend";
            if (type == EditorState::laneSlide) return "Note slide";
            if (type == EditorState::lanePressure) return "Note pressure";
            if (type < 0) return "Velocity";
            if (type == te::MidiControllerEvent::pitchWheelType) return "Pitch bend";
            if (type == te::MidiControllerEvent::channelPressureType) return "Channel pressure";
            if (type == te::MidiControllerEvent::aftertouchType) return "Poly pressure (per note)";
            static const std::map<int, const char*> cc { { 1, "Modulation (CC1)" }, { 2, "Breath (CC2)" }, { 7, "Volume (CC7)" }, { 10, "Pan (CC10)" },
                                                         { 11, "Expression (CC11)" }, { 64, "Sustain pedal (CC64)" }, { 74, "Brightness (CC74)" } };
            auto it = cc.find (type);
            return it != cc.end() ? juce::String (it->second) : "CC " + juce::String (type);
        }

        bool isPitchBend() const { return type == te::MidiControllerEvent::pitchWheelType; }
        int maxValue() const     { return 16383; }   // TE stores CC as value << 7, pitch bend as 14 bits

        float yOf (int value14) const { return (float) getHeight() - 4.0f - (float) value14 / 16383.0f * ((float) getHeight() - 8.0f); }
        int valueAt (float y) const   { return juce::jlimit (0, 16383, (int) std::lround (((float) getHeight() - 4.0f - y) / ((float) getHeight() - 8.0f) * 16383.0f)); }

        /** Redraws the stems that changed, or the controller's line. */
        void refresh (bool controllers = false)
        {
            const auto changes = shown.update (s);
            if (differs (shownFrame, velocityFrame())) { repaint(); return; }
            if (type >= 0)
            {
                // (poly pressure shows the selected notes' lines)
                if (controllers || (type == te::MidiControllerEvent::aftertouchType && ! changes.empty())) repaint();
                return;
            }
            const Place place (s);
            juce::Rectangle<int> all;
            for (auto& l : changes)
            {
                const auto r = juce::Rectangle<float> (place.x (l.start) - reach, 0.0f, reach * 2.0f, (float) getHeight()).getSmallestIntegerContainer();
                if (changes.size() <= 64) repaint (r); else all = all.isEmpty() ? r : all.getUnion (r);
            }
            if (! all.isEmpty()) repaint (all);
        }
        void refreshAll() { shown.update (s); shownFrame = velocityFrame(); repaint(); }

        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
            const auto near = g.getClipBounds().toFloat().expanded (reach);
            g.fillAll (colours::bg);
            if (relief::on())
            {
                // a second floor under the rows: a shadow joint across its top, the plate's shade along its left
                relief::cast (g, getLocalBounds().toFloat(), relief::From::left, 8.0f, 0.75f);
                relief::jointH (g, 0.0f, 0.0f, (float) getWidth());
            }
            g.setColour (colours::line);
            for (float f : { 0.25f, 0.5f, 0.75f }) g.drawHorizontalLine ((int) yOf ((int) (f * 16383)), 0.0f, (float) getWidth());
            const auto base = clipColour (s);
            if (type < 0)
            {
                const Place place (s);
                struct Stem { te::MidiNote* n; float x; int value; };
                std::vector<Stem> stems;
                for (auto* n : s.seq().getNotes())
                {
                    const float x = place.x (mt::start (n));
                    if (x > near.getRight()) break;
                    if (x < near.getX() || ! g.clipRegionIntersects (juce::Rectangle<float> (x - reach, 0.0f, reach * 2.0f, (float) getHeight()).getSmallestIntegerContainer())) continue;
                    stems.push_back ({ n, x, noteValue (*n) });
                }
                // a chord's stems stand in one place: the taller behind, and one drawn for those that are the same
                std::sort (stems.begin(), stems.end(), [this] (const Stem& a, const Stem& b)
                {
                    if (a.x != b.x) return a.x < b.x;
                    if (a.value != b.value) return a.value > b.value;
                    if (const bool sa = s.isSelected (a.n), sb = s.isSelected (b.n); sa != sb) return sb;
                    return drawnBefore (a.n, b.n);
                });
                plates.begin (g);
                std::vector<std::pair<juce::Point<float>, int>> groups;
                for (size_t i = 0; i < stems.size(); ++i)
                {
                    const auto [n, x, v] = stems[i];
                    const bool selected = s.isSelected (n);
                    const int range = type == EditorState::laneVelocity ? notevar::velRangeOf (*n) : 0, group = type == EditorState::laneChance ? notevar::groupOf (*n) : 0;
                    if (i + 1 < stems.size() && range == 0 && group == 0 && EditorState::colourMode != 2)
                        if (const auto& next = stems[i + 1]; next.x == x && next.value == v && s.isSelected (next.n) == selected && next.n->isMute() == n->isMute()) continue;
                    const float y = yOf (v << 7);
                    const auto c = n->isMute() ? colours::textFaint : noteFill (*n, base, selected);
                    if (range != 0)
                    {
                        // the velocity range: a lighter bar from the velocity to the far end of its range
                        const float y2 = yOf (juce::jlimit (1, 127, v + range) << 7);
                        plates.bar ({ x - 3.0f, juce::jmin (y, y2), 6.0f, std::abs (y2 - y) }, c.withAlpha (0.35f));
                    }
                    plates.bar ({ x - 1.0f, y, 2.5f, juce::jmax (0.0f, (float) getHeight() - 4 - y) }, c);
                    if (n == s.hovered) plates.dot ({ x + 0.25f, y }, 6.5f, colours::text.withAlpha (0.45f));            // the one under the mouse is lit
                    plates.cap ({ x + 0.25f, y }, relief::on() ? 3.6f : 3.5f, c);              // each value a small cap on its stem
                    if (group > 0) groups.push_back ({ { x, y }, group });
                }
                plates.end (g);
                g.setColour (colours::warn);
                for (auto& [at, group] : groups)
                    g.drawText (juce::String (group), juce::Rectangle<float> (at.x - 8.0f, at.y - 18.0f, 16.0f, 12.0f), juce::Justification::centred);
            }
            else if (type == te::MidiControllerEvent::aftertouchType)
            {
                // per note: each note's pressure its own line, in the note's colour by pitch; the selected notes' only,
                // when some are selected (the keyboard's poly aftertouch, as an S88 MK3 sends it)
                std::set<int> pitches;
                for (auto* n : s.selection()) pitches.insert (n->getNoteNumber());
                std::map<int, std::vector<te::MidiControllerEvent*>> byNote;
                for (auto* c : s.seq().getControllerEvents())
                    if (c->getType() == type && (pitches.empty() || pitches.count (c->getMetadata()))) byNote[c->getMetadata()].push_back (c);
                for (auto& [pitch, ev] : byNote)
                {
                    std::sort (ev.begin(), ev.end(), [] (auto* a, auto* b) { return a->getBeatPosition() < b->getBeatPosition(); });
                    juce::Path p;
                    bool first = true;
                    for (auto* c : ev)
                    {
                        const float x = geo.xOf (s.editBeatOf (c->getBeatPosition().inBeats())), y = yOf (c->getControllerValue());
                        if (first) p.startNewSubPath (x, y); else p.lineTo (x, y);
                        first = false;
                    }
                    g.setColour (juce::Colour::fromHSV ((float) (pitch % 12) / 12.0f, 0.55f, colours::lightTheme ? 0.55f : 0.85f, 0.9f));
                    g.strokePath (p, juce::PathStrokeType (1.5f));
                }
                if (pitches.empty() && byNote.empty())
                {
                    g.setColour (colours::textFaint);
                    g.setFont (font (11.0f));
                    g.drawText ("No poly pressure yet. Play it in (an S88 MK3 sends it), or select a note and draw.", getLocalBounds().reduced (8, 0), juce::Justification::centredLeft);
                }
            }
            else
            {
                std::vector<te::MidiControllerEvent*> ev;
                for (auto* c : s.seq().getControllerEvents()) if (c->getType() == type) ev.push_back (c);
                std::sort (ev.begin(), ev.end(), [] (auto* a, auto* b) { return a->getBeatPosition() < b->getBeatPosition(); });
                // only the part asked for: from the last value before it to the first after it
                const Place place (s);
                auto xOf = [&place] (const te::MidiControllerEvent* c) { return place.x (c->getBeatPosition().inBeats()); };
                auto first = std::partition_point (ev.begin(), ev.end(), [&] (auto* c) { return xOf (c) < near.getX(); });
                auto end = std::partition_point (first, ev.end(), [&] (auto* c) { return xOf (c) <= near.getRight(); });
                juce::Path p;
                float lastY = yOf (first != ev.begin() ? (*std::prev (first))->getControllerValue() : isPitchBend() ? 8192 : 0);
                p.startNewSubPath (juce::jmax (0.0f, near.getX()), lastY);
                ev = { first, end };
                for (auto* c : ev)
                {
                    const float x = xOf (c);
                    const float y = yOf (c->getControllerValue());
                    p.lineTo (x, lastY); p.lineTo (x, y);
                    lastY = y;
                }
                p.lineTo (juce::jmin ((float) getWidth(), near.getRight()), lastY);
                g.setColour (base.withAlpha (0.85f));
                g.strokePath (p, juce::PathStrokeType (1.6f));
                for (auto* c : ev)
                {
                    const float x = geo.xOf (s.editBeatOf (c->getBeatPosition().inBeats()));
                    g.fillEllipse (x - 2.5f, yOf (c->getControllerValue()) - 2.5f, 5.0f, 5.0f);
                }
            }
            if (line)
            {
                g.setColour (colours::text.withAlpha (0.7f));
                if (shapeDrag == mt::DrawShape::line || shapeDrag == mt::DrawShape::free) g.drawLine (juce::Line<float> (lineStart, lineEnd), 1.2f);
                else
                {
                    auto fn = shapeFn (lineStart, lineEnd);
                    juce::Path p;
                    const float x0 = juce::jmin (lineStart.x, lineEnd.x), x1 = juce::jmax (lineStart.x, lineEnd.x);
                    for (float x = x0; x <= x1; x += 1.5f)
                    {
                        const float y = yOf (fn (x));
                        if (x == x0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    g.strokePath (p, juce::PathStrokeType (1.2f));
                }
            }
            // the velocity frame: handles to scale, lift and tilt the selected notes' velocities (Studio One)
            if (auto f = velocityFrame(); ! f.isEmpty())
            {
                g.setColour (colours::lightEdge);
                g.drawRect (f, 1.0f);
                for (int h = 1; h <= 4; ++h)
                {
                    const auto hr = handleRect (f, h);
                    g.setColour (colours::panel);
                    g.fillRect (hr);
                    g.setColour (h == hoverHandle ? colours::text : colours::textDim);
                    g.drawRect (hr, 1.0f);
                }
            }
            if (! relief::on())
            {
                g.setColour (colours::lineStrong);
                g.drawHorizontalLine (0, 0.0f, (float) getWidth());
            }
        }

        std::function<void (const juce::MouseEvent&)> onContextMenu;

        /** The note whose cap is under the mouse. */
        te::MidiNote* capAt (juce::Point<float> p)
        {
            if (type >= 0) return nullptr;
            const Place place (s);
            te::MidiNote* best = nullptr;
            float nearest = 7.0f;
            for (auto* n : s.seq().getNotes())
            {
                const float x = place.x (mt::start (n));
                if (x > p.x + 8.0f) break;
                const float d = p.getDistanceFrom ({ x, yOf (noteValue (*n) << 7) });
                if (d < nearest || (d <= nearest && best != nullptr && s.isSelected (n) && ! s.isSelected (best))) { nearest = d; best = n; }
            }
            return best;
        }
        juce::String said (te::MidiNote& n) const
        {
            if (type == EditorState::laneChance) return juce::String (juce::roundToInt (notevar::chanceOf (n) * 100.0)) + " %";
            const int r = type == EditorState::laneVelocity ? notevar::velRangeOf (n) : 0;
            return juce::String (noteValue (n)) + (r != 0 ? (r > 0 ? " +" : " ") + juce::String (r) : juce::String());
        }
        std::function<void (const juce::String&)> onReadout;          // the value of the cap under the mouse, or being dragged ("" for none)

        void setNoteValue (te::MidiNote& n, int v)
        {
            if (type == EditorState::laneChance)
                mt::setChanceWithGroup (*s.clip, n, std::round (juce::jlimit (0, 127, v) / 1.27) / 100.0);           // (whole percents)
            else if (type == EditorState::laneRelease) n.setNoteOffVelocity (juce::jlimit (0, 127, v), s.um());
            else n.setVelocity (juce::jlimit (1, 127, v), s.um());
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (auto* n = capAt (e.position); n != nullptr && type == EditorState::laneVelocity)
            {
                s.begin ("Velocity range");
                for (auto* x : s.isSelected (n) ? s.selection() : mt::Notes { n }) notevar::setVelRange (*x, 0, s.um());
                s.variationChanged();
                shownNow();
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onContextMenu) onContextMenu (e); return; }
            capHeld = nullptr;
            if (handleAt (e.position) == 0 && ! e.mods.isCommandDown())
                if (auto* n = capAt (e.position))
                {
                    if (e.mods.isShiftDown()) { if (s.isSelected (n)) s.selected.erase (n); else s.selected.insert (n); s.notesChanged(); s.showNow(); capHeld = nullptr; onCap = true; return; }
                    s.begin (type == EditorState::laneChance ? "Chance" : type == EditorState::laneRelease ? "Release velocity" : "Velocity");
                    capHeld = n; onCap = true; removals = s.removals;
                    capFrom.clear();
                    for (auto* x : s.isSelected (n) ? s.selection() : mt::Notes { n }) capFrom.push_back ({ x, noteValue (*x) });
                    if (onReadout) onReadout (said (*n));
                    return;
                }
            onCap = false;
            if (const int h = handleAt (e.position); h != 0)
            {
                // a frame handle: the velocities change from where they were, as the handle moves
                s.begin ("Velocity: " + juce::String (h == 2 ? "scale" : h == 4 ? "lift" : "tilt"));
                frameHandle = h;
                frameFrom = snapshot();
                frameDownY = e.position.y;
                return;
            }
            deviation = type == EditorState::laneVelocity && e.mods.isCommandDown();
            s.begin (deviation ? "Velocity range" : type < 0 ? laneName (type) : "Draw " + laneName (type));
            shapeDrag = e.mods.isShiftDown() && s.drawShape == mt::DrawShape::free ? mt::DrawShape::line : s.drawShape;
            line = shapeDrag != mt::DrawShape::free && ! e.mods.isAltDown();
            lineStart = lineEnd = e.position;
            last = e.position;
            if (! line) paintAt (e.position, e.position, e.mods.isAltDown());
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) return;
            if (frameHandle != 0)
            {
                applyTransform (frameHandle, (valueAt (e.position.y) - valueAt (frameDownY)) / 128, frameFrom);
                return;
            }
            if (onCap)
            {
                if (capHeld == nullptr || removals != s.removals) return;
                // up and down from where each was; with Shift, finely
                const int by = juce::roundToInt ((e.mods.isShiftDown() ? 0.2f : 1.0f) * (float) -e.getDistanceFromDragStartY() / ((float) getHeight() - 8.0f) * 127.0f);
                for (auto& [n, v] : capFrom) setNoteValue (*n, v + by);
                if (type == EditorState::laneChance) s.variationChanged();
                if (onReadout) onReadout (said (*capHeld));
                shownNow();
                return;
            }
            if (line) { lineEnd = e.position; repaint(); return; }
            paintAt (last, e.position, e.mods.isAltDown());
            last = e.position;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = handleAt (e.position);
            if (h != hoverHandle) { hoverHandle = h; repaint(); }
            auto* over = h == 0 ? capAt (e.position) : nullptr;
            if (over != s.hovered)
            {
                hoverNow (over);                                // (its note is lit in the rows above as well)
            }
            if (over != nullptr) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); return; }
            setMouseCursor (h == 2 || h == 4 ? juce::MouseCursor::UpDownResizeCursor : h != 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor
                                                                                             : juce::MouseCursor::NormalCursor);
        }

        /** The selected notes' velocities changed by a frame handle (1 tilt from the left, 2 scale, 3 tilt from the
            right, 4 lift the floor) moved by dv velocity steps; as the mouse does it, for tests. */
        void transformVelocities (int handle, int dv)
        {
            s.begin ("Velocity: " + juce::String (handle == 2 ? "scale" : handle == 4 ? "lift" : "tilt"));
            applyTransform (handle, dv, snapshot());
        }

        /** For tests: a shape drawn from a to b, as a drag with that shape chosen does. */
        void drawShape (juce::Point<float> a, juce::Point<float> b)
        {
            shapeDrag = s.drawShape;
            paintAt (a, b, false, shapeDrag == mt::DrawShape::free ? std::function<int (float)>() : shapeFn (a, b));
        }

        /** For tests: a line drawn across the lane, as the mouse would. */
        void drawLine (juce::Point<float> a, juce::Point<float> b) { paintAt (a, b, false); }

        /** The value a note shows in this lane, 0..127. */
        int noteValue (te::MidiNote& n) const
        {
            if (type == EditorState::laneChance) return juce::roundToInt (notevar::chanceOf (n) * 127.0);
            if (type == EditorState::laneRelease) return n.getNoteOffVelocity();
            return n.getVelocity();
        }

        void mouseExit (const juce::MouseEvent&) override { if (s.hovered != nullptr) hoverNow (nullptr); }
        void hoverNow (te::MidiNote* n)
        {
            s.hovered = n;
            if (onReadout) onReadout (n != nullptr ? said (*n) : juce::String());
            if (onHover) onHover (n);
            repaint();
        }
        std::function<void (te::MidiNote*)> onHover;

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isAltDown()) { if (onResize) onResize (ui::wheelPixels (w.deltaY, w, 60.0)); }
            else if (onWheel) onWheel (e, w);
        }
        std::function<void (double)> onResize;                  // Opt and the wheel: taller or shorter by so many pixels
        std::function<void (const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;       // over the notes, the same

        void mouseUp (const juce::MouseEvent&) override
        {
            if (std::exchange (onCap, false)) { capHeld = nullptr; s.dragEnd(); repaint(); return; }
            const bool frame = std::exchange (frameHandle, 0) != 0;
            if (line && ! frame) paintAt (lineStart, lineEnd, false, shapeFn (lineStart, lineEnd));
            line = false;
            s.dragEnd();
            repaint();
        }

    private:
        EditorState& s;
        int& type;                                  // what this lane shows
        te::MidiNote* capHeld = nullptr;
        bool onCap = false;
        int removals = 0;
        std::vector<std::pair<te::MidiNote*, int>> capFrom;
        static constexpr float reach = 9.0f;        // a stem's cap, and the group number over it, reach this far to its sides
        Shown shown;
        look::Plates plates;
        juce::Rectangle<float> shownFrame;

        /** What the mouse just wrote, shown by every view in the same event; the engine takes it up once the mouse rests. */
        void shownNow()
        {
            if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) s.dragStep();
            s.notesChanged();
            s.showNow();
        }
        bool line = false, deviation = false;
        mt::DrawShape shapeDrag = mt::DrawShape::free;
        juce::Point<float> lineStart, lineEnd, last;
        int frameHandle = 0, hoverHandle = 0;
        float frameDownY = 0.0f;
        std::vector<std::pair<te::MidiNote*, int>> frameFrom;

        /** The value a drawn shape gives at x, for a drag from a to b. Lines and curves run from a's height to b's;
            waves swing about a's height by b's distance from it, a period every four grid steps. */
        std::function<int (float)> shapeFn (juce::Point<float> a, juce::Point<float> b) const
        {
            Geometry geo { s };
            const auto k = shapeDrag;
            const double beatA = geo.beatAt (a.x), period = s.grid() * 4.0;
            return [this, a, b, k, beatA, period, geo] (float x)
            {
                const float t = b.x != a.x ? juce::jlimit (0.0f, 1.0f, (x - a.x) / (b.x - a.x)) : 1.0f;
                const double lvl = mt::shapeLevel (k == mt::DrawShape::free ? mt::DrawShape::line : k, t, (geo.beatAt (x) - beatA) / period);
                return valueAt (a.y + (b.y - a.y) * (float) lvl);
            };
        }

        // the velocity frame: around the selected notes' stems, when two or more are selected
        juce::Rectangle<float> velocityFrame()
        {
            if (type != EditorState::laneVelocity) return {};
            auto sel = s.selection();
            if (sel.size() < 2) return {};
            Geometry geo { s };
            float x0 = 1.0e9f, x1 = -1.0e9f;
            int lo = 127, hi = 1;
            for (auto* n : sel)
            {
                const float x = geo.xOf (s.editBeatOf (mt::start (n)));
                x0 = juce::jmin (x0, x); x1 = juce::jmax (x1, x);
                lo = juce::jmin (lo, n->getVelocity()); hi = juce::jmax (hi, n->getVelocity());
            }
            return juce::Rectangle<float>::leftTopRightBottom (x0 - 6.0f, yOf (hi << 7) - 6.0f, x1 + 6.0f, yOf (lo << 7) + 6.0f);
        }
        static juce::Rectangle<float> handleRect (juce::Rectangle<float> f, int h)
        {
            const auto p = h == 1 ? f.getTopLeft() : h == 2 ? juce::Point<float> (f.getCentreX(), f.getY())
                         : h == 3 ? f.getTopRight() : juce::Point<float> (f.getCentreX(), f.getBottom());
            return juce::Rectangle<float> (7.0f, 7.0f).withCentre (p);
        }
        int handleAt (juce::Point<float> p)
        {
            const auto f = velocityFrame();
            if (f.isEmpty()) return 0;
            for (int h = 1; h <= 4; ++h) if (handleRect (f, h).expanded (3.0f).contains (p)) return h;
            return 0;
        }
        std::vector<std::pair<te::MidiNote*, int>> snapshot()
        {
            std::vector<std::pair<te::MidiNote*, int>> v;
            for (auto* n : s.selection()) v.push_back ({ n, n->getVelocity() });
            return v;
        }
        void applyTransform (int h, int dv, const std::vector<std::pair<te::MidiNote*, int>>& from)
        {
            if (from.size() < 2) return;
            int lo = 127, hi = 1;
            double b0 = 1.0e9, b1 = -1.0e9;
            for (auto& [n, v] : from) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); b0 = juce::jmin (b0, mt::start (n)); b1 = juce::jmax (b1, mt::start (n)); }
            for (auto& [n, v] : from)
            {
                const double t = b1 > b0 ? (mt::start (n) - b0) / (b1 - b0) : 0.5;
                double nv = v;
                if (h == 2)       nv = hi > lo ? lo + (v - lo) * (double) (hi + dv - lo) / (hi - lo) : v + dv;     // the top moves, the floor stays
                else if (h == 4)  nv = hi > lo ? hi - (hi - v) * (double) (hi - (lo + dv)) / (hi - lo) : v + dv;   // the floor moves, the top stays
                else if (h == 1)  nv = v + dv * (1.0 - t);                                                          // tilt: the first moves most
                else              nv = v + dv * t;                                                                  // tilt: the last moves most
                n->setVelocity (juce::jlimit (1, 127, (int) std::lround (nv)), s.um());
            }
            shownNow();
        }

        /** Sets values along a line from a to b (velocities of notes under it, or controller points on the grid), or
            along a drawn shape (valueFn). */
        void paintAt (juce::Point<float> a, juce::Point<float> b, bool erase, std::function<int (float)> valueFn = {})
        {
            Geometry geo { s };
            if (a.x > b.x) std::swap (a, b);
            auto valueAtX = [&] (float x)
            {
                if (valueFn) return valueFn (x);
                const float t = b.x > a.x ? (x - a.x) / (b.x - a.x) : 1.0f;
                return valueAt (a.y + (b.y - a.y) * t);
            };
            const bool wave = valueFn != nullptr && mt::isWave (shapeDrag);
            if (type < 0)
            {
                auto sel = s.selection();
                bool chances = false;
                for (auto* n : s.seq().getNotes())
                {
                    if (! sel.empty() && ! s.isSelected (n)) continue;
                    const float x = geo.xOf (s.editBeatOf (mt::start (n)));
                    if (x < a.x - 3 || x > b.x + 3) continue;
                    const int v = valueAtX (x) >> 7;
                    if (deviation)                     { notevar::setVelRange (*n, juce::jlimit (-127, 127, v - n->getVelocity()), s.um()); chances = true; }
                    else if (type == EditorState::laneChance)  { setNoteValue (*n, v); chances = true; }
                    else if (type == EditorState::laneRelease) n->setNoteOffVelocity (juce::jlimit (0, 127, v), s.um());
                    else n->setVelocity (juce::jlimit (1, 127, v), s.um());
                }
                if (chances) s.variationChanged();
                shownNow();
                return;
            }
            if (type == te::MidiControllerEvent::aftertouchType)
            {
                // drawn per selected note, inside the note's own span
                const double step = s.grid() / 4.0;
                const double b0 = s.contentBeatOf (geo.beatAt (a.x)), b1 = s.contentBeatOf (geo.beatAt (b.x));
                for (auto* n : s.selection())
                {
                    const double ns = mt::start (n), ne = ns + mt::length (n);
                    const double from = juce::jmax (ns, b0), to = juce::jmin (ne, b1);
                    if (to < from) continue;
                    std::vector<te::MidiControllerEvent*> kill;
                    for (auto* c : s.seq().getControllerEvents())
                        if (c->getType() == type && c->getMetadata() == n->getNoteNumber()
                             && c->getBeatPosition().inBeats() >= from - step * 0.5 && c->getBeatPosition().inBeats() <= to + step * 0.5) kill.push_back (c);
                    for (auto* c : kill) s.seq().removeControllerEvent (*c, s.um());
                    if (! erase)
                        for (double q = from; q <= to + 1e-9; q += step)
                        {
                            const int v = (valueAtX (geo.xOf (s.editBeatOf (q))) >> 7) << 7;
                            s.seq().addControllerEvent (te::BeatPosition::fromBeats (q), type, v, n->getNoteNumber(), s.um());
                        }
                }
                shownNow();
                return;
            }
            // points on the grid (a wave: sixteen to a period, so its shape is drawn, not hinted)
            const double g = wave ? s.grid() / 4.0 : s.grid() / (type == te::MidiControllerEvent::pitchWheelType ? 4.0 : 2.0);
            const double b0 = s.contentBeatOf (geo.beatAt (a.x)), b1 = s.contentBeatOf (geo.beatAt (b.x));
            // clear the range, then write fresh points
            std::vector<te::MidiControllerEvent*> kill;
            for (auto* c : s.seq().getControllerEvents())
                if (c->getType() == type && c->getBeatPosition().inBeats() >= b0 - g * 0.5 && c->getBeatPosition().inBeats() <= b1 + g * 0.5) kill.push_back (c);
            for (auto* c : kill) s.seq().removeControllerEvent (*c, s.um());
            if (! erase)
                for (double q = std::round (b0 / g) * g; q <= b1 + 1e-9; q += g)
                {
                    int v = valueAtX (geo.xOf (s.editBeatOf (q)));
                    if (type != te::MidiControllerEvent::pitchWheelType) v = (v >> 7) << 7;
                    s.seq().addControllerEvent (te::BeatPosition::fromBeats (q), type, v, s.um());
                }
            shownNow();
        }
    };
}

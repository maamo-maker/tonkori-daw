#pragma once
// MIDI editor, part 1: shared state, ruler, keyboard, piano roll, velocity / controller lane.

#include "../ui/Motion.h"
#include <JuceHeader.h>
#include "midi/MidiTools.h"
#include "midi/NoteVariation.h"
#include "midi/MidiTools12.h"
#include "midi/Chords.h"
#include "midi/Mpe.h"
#include "ui/Theme.h"
#include "ui/Material.h"
#include "ui/ContextMenu.h"

namespace te = tracktion;

namespace tonkori::midiedit
{
    using namespace tonkori::ui;
    namespace mt = tonkori::midi;

    enum class Tool { select, draw, erase, split };
    enum class View { piano, drums, score };

    //==============================================================================
    /** Everything the editor's views share: the clip, selection, grid, scale, zoom and scroll. */
    struct EditorState : public juce::ChangeBroadcaster, private juce::ValueTree::Listener, private juce::AsyncUpdater
    {
        explicit EditorState (te::MidiClip& c) : clip (&c), edit (c.edit), clipState (c.state)
        {
            clipState.addListener (this);
            sourceID = te::createUniqueMPESourceID();
            // start the view on the clip
            viewStart = juce::jmax (0.0, editBeatOf (0.0) - 0.5);
            int lo = 127, hi = 0;
            for (auto* n : c.getSequence().getNotes()) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
            topPitch = hi >= lo ? juce::jmin (127, hi + 6) : 84;
        }
        ~EditorState() override { clipState.removeListener (this); }

        te::MidiClip::Ptr clip;                       // the clip in front: the one being edited
        std::vector<te::MidiClip::Ptr> others;        // Live 11/12 multi-clip editing: the other clips opened with it
        bool focus = false;                           // N: only the front clip's notes can be touched
        te::Edit& edit;
        juce::ValueTree clipState;
        std::set<te::MidiNote*> selected;
        Tool tool = Tool::select;
        View view = View::piano;
        int gridIndex = 4;          // 1/16
        bool snap = true, ghosts = true, fold = false;
        notes::Scale scale;         // key and scale: row shading, snapping, chords, score key
        double pxPerBeat = 90.0, viewStart = 0.0;    // edit beats at the left edge
        int topPitch = 84;
        float rowH = 14.0f;
        int lane = -1;              // -1 velocity, -2 chance, -3 release velocity, else MidiControllerEvent type (CC number or special)
        double lastLength = 0.25;   // length of the last note drawn or resized
        te::MPESourceID sourceID;
        std::optional<juce::Range<double>> timeSel;   // edit beats: the marquee's span (Fit to Time Range, Split, the stretch markers)
        float viewWidth = 800.0f, viewHeight = 400.0f; // the note area, for fitting
        bool highlightScale = true;                    // K: scale rows shaded
        mt::DrawShape drawShape = mt::DrawShape::free; // what a drag in the lane draws (Cubase's line tools)
        // view preferences, kept for every editor this session: note colours (0 track, 1 velocity, 2 pitch), chord names
        static inline int colourMode = 0;
        static inline bool showChords = true;
        bool foldToScale = false;                      // only the scale's rows (Live 12's Fold to Scale)

        // Quantise settings (Cmd-Shift-U), applied by Cmd-U
        struct Quantise { int gridIndex = -1; bool starts = true, ends = false; double amount = 1.0; double swing = 0.0; } quantise;

        static constexpr int laneVelocity = -1, laneChance = -2, laneRelease = -3;

        // Step input (Logic, Cubase): played notes are written at the step cursor (edit beats), which then moves on
        bool stepInput = false;
        double stepCursor = 0.0;

        /** After notes' chances, ranges or groups change: tells the engine to roll variations (or stop). */
        void variationChanged() { notevar::refresh (*clip); }

        /** Shows the whole clip across the note area's width. */
        void fitTime()
        {
            const auto cb = clipBeats();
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
        double grid() const { return mt::grids()[(size_t) juce::jlimit (0, (int) mt::grids().size() - 1, gridIndex)].beats; }
        double contentStart() const { return edit.tempoSequence.toBeats (clip->getPosition().getStartOfSource()).inBeats(); }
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
        void selectOnly (te::MidiNote* n) { selected.clear(); if (n) selected.insert (n); changed(); }
        void selectAll() { selected.clear(); for (auto* n : seq().getNotes()) selected.insert (n); changed(); }
        void clearSelection() { selected.clear(); changed(); }

        void changed() { sendChangeMessage(); }

        /** Brings another of the open clips to the front (clicking one of its notes does). */
        void setForeground (te::MidiClip& c)
        {
            if (&c == clip.get()) return;
            auto it = std::find_if (others.begin(), others.end(), [&c] (const te::MidiClip::Ptr& p) { return p.get() == &c; });
            if (it == others.end()) return;
            clipState.removeListener (this);
            *it = clip;
            clip = &c;
            clipState = c.state;
            clipState.addListener (this);
            selected.clear();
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

        void begin (const juce::String& what) { edit.getUndoManager().beginNewTransaction (what); }

        /** Plays a note on the clip's track (instrument) briefly. */
        void audition (int pitch, int velocity = 100, int ms = 260)
        {
            if (pitch >= 0 && pitch < 128)
            {
                auditionUntil[(size_t) pitch] = juce::Time::getMillisecondCounterHiRes() * 0.001 + ms * 0.001;
                auditionVelocity[(size_t) pitch] = (juce::uint8) juce::jlimit (1, 127, velocity);
            }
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

        /** Rows shown in the piano roll, top to bottom (all 128 pitches, or only the used ones). */
        std::vector<int> rows()
        {
            std::vector<int> r;
            if (foldToScale && scale.type != 0)
            {
                for (int p = 127; p >= 0; --p) if (inScale (p)) r.push_back (p);
                return r;
            }
            if (fold)
            {
                std::set<int> used;
                for (auto* n : seq().getNotes()) used.insert (n->getNoteNumber());
                for (auto it = used.rbegin(); it != used.rend(); ++it) r.push_back (*it);
                if (r.empty()) r.push_back (60);
                return r;
            }
            for (int p = 127; p >= 0; --p) r.push_back (p);
            return r;
        }

        bool inScale (int pitch) const
        {
            const auto st = scale.steps();
            const int pc = ((pitch - scale.root) % 12 + 12) % 12;
            return std::find (st.begin(), st.end(), pc) != st.end();
        }

        // Build 63: the playhead as drawn this display frame (its glide, ui/Motion.h); below 0 when stopped
        double drawnPlayhead = -1.0;

        double playheadEditBeat() const
        {
            auto& t = edit.getTransport();
            const auto pos = t.isPlaying() && drawnPlayhead >= 0.0 ? te::TimePosition::fromSeconds (drawnPlayhead) : t.getPosition();
            return edit.tempoSequence.toBeats (pos).inBeats();
        }

    private:
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { triggerAsyncUpdate(); }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override               { triggerAsyncUpdate(); }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override
        {
            // At once, not a message later: the next mouse or key event must not reach a removed
            // note through the selection or a drag. (The clip's note list has already let the
            // note go: its listener sits on the sequence, below this one on the clip.)
            ++removals;
            dropVanishedFromSelection();
            triggerAsyncUpdate();
        }
        void handleAsyncUpdate() override
        {
            dropVanishedFromSelection();
            changed();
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
            for (auto* n : seq().getNotes()) if (selected.count (n)) keep.insert (n);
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
        inline juce::Colour ivory()       { return colours::lightTheme ? juce::Colour (0xfffbf9f3) : juce::Colour (0xffdcd5c5); }
        inline juce::Colour ebony()       { return juce::Colour (0xff1c1b19); }
        inline juce::Colour keyInk()      { return juce::Colour (0xff2b2925); }
        inline void playhead (juce::Graphics& g, float x, float height)
        {
            if (relief::on()) relief::glow (g, { x - 0.5f, 0.0f, 1.2f, height }, 0.0f, colours::playhead, 1.5f);
            g.setColour (colours::playhead.withAlpha (0.9f));
            g.fillRect (x - 0.5f, 0.0f, 1.2f, height);
        }
        /** A note (or a drum hit) standing on the floor: lit along its top, its shadow under it; the selection is its lit edge. */
        inline void note (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool selected, float radius = 2.0f)
        {
            if (! relief::on())
            {
                g.setColour (c); g.fillRoundedRectangle (r, radius);
                g.setColour (selected ? colours::text : c.darker (0.5f));
                g.drawRoundedRectangle (r, radius, selected ? 1.4f : 1.0f);
                return;
            }
            // flat, as a small plate is: no gloss, only its lit top edge and the shadow it leaves
            if (selected) relief::glow (g, r, radius, colours::text, 1.5f);
            relief::contactShadow (g, r, radius, 1.2f);
            g.setColour (c);
            g.fillRoundedRectangle (r, radius);
            const float inset = juce::jmax (1.0f, radius * 0.7f);
            g.setColour (juce::Colours::white.withAlpha ((c.getPerceivedBrightness() > 0.5f ? 0.35f : 0.22f) * relief::amount()));
            g.fillRect (r.getX() + inset, r.getY() + 0.5f, r.getWidth() - 2.0f * inset, 1.0f);
            g.setColour (selected ? colours::text : c.darker (0.55f).withAlpha (0.7f));
            g.drawRoundedRectangle (r, radius, selected ? 1.3f : 0.8f);
        }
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
        explicit Ruler (EditorState& st) : s (st) {}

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
            const float ph = geo.xOf (s.playheadEditBeat());
            relief::glow (g, { ph - 0.5f, 0.0f, 1.5f, H }, 0.0f, colours::playhead, 1.5f);
            g.setColour (colours::playhead);
            g.fillRect (ph - 0.5f, 0.0f, 1.5f, H);
            g.setColour (relief::shade (0.95f));
            g.fillRect (0.0f, H - 1.0f, W, 1.0f);
        }

        /** Live's note stretch markers: with two or more notes selected, one at their start and one at their end.
            Dragging one stretches the notes' times (and lengths) about the other. */
        std::optional<juce::Range<double>> stretchSpan()
        {
            auto sel = s.selection();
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
                if (stretching != 0)
                {
                    s.begin ("Stretch notes");
                    stretchFrom = *sp;
                    original.clear();
                    for (auto* n : s.selection()) original[n] = { mt::start (n), mt::length (n) };
                    return;
                }
            }
            const auto t = s.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, s.snapEditBeat (anchor))));
            if (! s.edit.getTransport().isRecording()) s.edit.getTransport().setPosition (t);    // (moving it would end the take)
            s.changed();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (stretching != 0)
            {
                // the dragged marker follows the mouse (on the grid unless Cmd is held); the other stays
                double to = Geometry { s }.beatAt ((float) e.x);
                if (s.snap && ! e.mods.isCommandDown()) to = s.snapEditBeat (to);
                const double fixed = stretching < 0 ? stretchFrom.getEnd() : stretchFrom.getStart();
                const double moved = stretching < 0 ? stretchFrom.getStart() : stretchFrom.getEnd();
                if (std::abs (to - fixed) < s.grid() * 0.25) return;
                const double k = (to - fixed) / (moved - fixed);
                if (k <= 0) return;
                for (auto& [n, o] : original)
                {
                    if (! s.isSelected (n)) continue;
                    const double eb = s.editBeatOf (o.first);
                    mt::set (*s.clip, n, s.contentBeatOf (fixed + (eb - fixed) * k), juce::jmax (1.0e-3, o.second * k));
                }
                s.changed();
                return;
            }
            if (! zooming && std::abs (e.getDistanceFromDragStartY()) > 3) zooming = true;
            if (! zooming) return;
            s.pxPerBeat = juce::jlimit (4.0, 2000.0, startPx * std::exp (e.getDistanceFromDragStartY() * 0.012));
            s.viewStart = anchor - e.x / s.pxPerBeat;
            s.changed();
        }

        void mouseUp (const juce::MouseEvent&) override { stretching = 0; original.clear(); }

        /** Right-click: the playhead, a loop of the bar or the clip, the view. */
        void showMenu (double editBeat)
        {
            auto& ts = s.edit.tempoSequence;
            const double bar = s.barBeats(), barStart = std::floor (editBeat / bar) * bar;
            juce::PopupMenu m;
            m.addSectionHeader ("Bar " + juce::String ((int) (barStart / bar) + 1));
            m.addItem ("Move the playhead here", [this, editBeat]
            {
                s.edit.getTransport().setPosition (s.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, s.snapEditBeat (editBeat)))));
                s.changed();
            });
            auto loop = [this, &ts] (double from, double to)
            {
                auto& tc = s.edit.getTransport();
                tc.setLoopRange ({ ts.toTime (te::BeatPosition::fromBeats (from)), ts.toTime (te::BeatPosition::fromBeats (to)) });
                tc.looping = true;
                s.changed();
            };
            m.addItem ("Loop this bar", [loop, barStart, bar] { loop (barStart, barStart + bar); });
            m.addItem ("Loop the clip", [this, loop] { loop (s.clipBeats().getStart(), s.clipBeats().getEnd()); });
            m.addItem ("Loop the time selection", s.timeSel.has_value(), false, [this, loop] { if (s.timeSel) loop (s.timeSel->getStart(), s.timeSel->getEnd()); });
            m.addSeparator();
            m.addItem ("Fit the clip  (double-click)", [this] { s.fitTime(); s.changed(); });
            m.addItem ("Zoom to the selected notes", ! s.selection().empty(), false, [this] { s.zoomToSelection(); s.changed(); });
            m.addItem ("Clear the time selection", s.timeSel.has_value(), false, [this] { s.timeSel.reset(); s.changed(); });
            tonkori::ui::showMenu ("midi.ruler", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            bool onMarker = false;
            if (auto sp = stretchSpan(); sp && e.y < 14)
            {
                Geometry geo { s };
                onMarker = std::abs (geo.xOf (sp->getStart()) - (float) e.x) < 7.0f || std::abs (geo.xOf (sp->getEnd()) - (float) e.x) < 7.0f;
            }
            setMouseCursor (onMarker ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
            setTooltip (onMarker ? "Drag to stretch the selected notes in time" : "Click: move the playhead. Drag up / down: zoom. Double-click: the whole clip.");
        }

        void mouseDoubleClick (const juce::MouseEvent&) override { s.fitTime(); }

    private:
        EditorState& s;
        double anchor = 0, startPx = 90;
        bool zooming = false;
        int stretching = 0;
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
            setTooltip ("Click a key to hear it. Drag left / right: taller or shorter rows. Double-click: fit the clip's notes.");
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
                    if (s.clip->isLooping())
                    {
                        const double loopStart = s.clip->getLoopStartBeats().inBeats(), loopLen = s.clip->getLoopLengthBeats().inBeats();
                        const double fromClipStart = editBeat - s.edit.tempoSequence.toBeats (pos.getStart()).inBeats() + s.clip->getOffsetInBeats().inBeats();
                        if (loopLen > 0.0) beat = loopStart + std::fmod (juce::jmax (0.0, fromClipStart), loopLen);
                    }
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

        double keyDepth (int pitch) const { return keys.depth (pitch); }

        static bool isBlack (int p) { const int k = p % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

        /** Keys with relief. Chromatic rows are a keyboard seen from above: the white keys meet at joints (between
            E and F, B and C, and behind each black key), the black keys stand on them and leave a short shadow. Folded
            rows (only the scale's or the clip's pitches) are each a key of their own. */
        void paintRelief (juce::Graphics& g)
        {
            const auto rows = s.rows();
            const int first = topIndex (rows);
            const float W = (float) getWidth() - 1.0f, H = (float) getHeight(), rh = s.rowH;
            g.setColour (look::ivory());
            g.fillRect (0.0f, 0.0f, W, H);
            const float blackW = std::round (W * 0.60f);
            auto label = [&] (int p, float y, juce::Colour ink)
            {
                if (rh < 9.0f) return;
                g.setColour (ink);
                g.setFont (font (juce::jmin (11.0f, rh - 1.0f)));
                g.drawText (notes::noteName (p), juce::Rectangle<float> (2.0f, y, W - 10.0f, rh), juce::Justification::centredRight);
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
            if (! s.fold)
                for (int i = first; i < (int) rows.size(); ++i)
                {
                    const float y = (float) (i - first) * rh;
                    if (y > H) break;
                    if (! isBlack (rows[(size_t) i])) continue;
                    relief::raised (g, { 0.0f, y + 0.5f, blackW, rh - 1.0f }, 1.5f, look::ebony(), 0.8f);   // the black keys stand on the white
                }
            paintPressedKeys (g, rows, first, W, H, rh, blackW);
            g.setColour (relief::shade (0.95f));
            g.fillRect (W, 0.0f, 1.0f, H);                                          // the joint where the keys meet the rows
        }

        void paint (juce::Graphics& g) override
        {
            if (relief::on()) { paintRelief (g); return; }
            g.fillAll (colours::panel);
            const auto rows = s.rows();
            const int first = topIndex (rows);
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
                    g.drawText (notes::noteName (p), juce::Rectangle<float> (2, y, (float) getWidth() - 8, s.rowH), juce::Justification::centredRight);
                }
            }
            paintPressedKeys (g, rows, first, (float) getWidth() - 1.0f, (float) getHeight(), s.rowH, std::round (((float) getWidth() - 1.0f) * 0.60f));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto rows = s.rows();
            const int i = topIndex (rows) + (int) (e.y / s.rowH);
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

        void mouseUp (const juce::MouseEvent&) override { heldPitch = -1; }

        /** Right-click a key: its notes selected (this octave, or every octave), heard, the rows fitted. */
        void showMenu (int pitch)
        {
            const auto name = notes::noteName (pitch);
            const auto pc = notes::noteName (pitch).trimCharactersAtEnd ("-0123456789");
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
            tonkori::ui::showMenu ("midi.keys", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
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

        void mouseDoubleClick (const juce::MouseEvent&) override { s.fitPitches(); }

        int topIndex (const std::vector<int>& rows) const
        {
            for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i] <= s.topPitch) return i;
            return 0;
        }

    private:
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
        explicit NoteGrid (EditorState& st) : s (st) { setWantsKeyboardFocus (true); }

        std::function<void (const juce::MouseEvent&)> onContextMenu;

        void resized() override { s.viewWidth = (float) getWidth(); s.viewHeight = (float) getHeight(); }

        int rowIndexOf (int pitch)
        {
            const auto r = s.rows();
            for (int i = 0; i < (int) r.size(); ++i) if (r[(size_t) i] == pitch) return i;
            return -1;
        }
        int topIndex() { Keyboard k (s); return k.topIndex (s.rows()); }
        float yOf (int pitch) { const int i = rowIndexOf (pitch); return i < 0 ? -1000.0f : (float) (i - topIndex()) * s.rowH; }
        int pitchAt (float y)
        {
            const auto r = s.rows();
            const int i = topIndex() + (int) std::floor (y / s.rowH);
            return r[(size_t) juce::jlimit (0, (int) r.size() - 1, i)];
        }

        juce::Rectangle<float> noteRect (te::MidiNote* n)
        {
            Geometry geo { s };
            const double b = s.editBeatOf (mt::start (n));
            const float x0 = geo.xOf (b), x1 = geo.xOf (b + mt::length (n));
            return { x0, yOf (n->getNoteNumber()), juce::jmax (3.0f, x1 - x0), s.rowH };
        }

        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
            g.fillAll (colours::lane);
            const auto rows = s.rows();
            const int first = topIndex();
            // rows: black keys darker, scale rows tinted, C rows marked
            for (int i = first; i < (int) rows.size(); ++i)
            {
                const float y = (float) (i - first) * s.rowH;
                if (y > getHeight()) break;
                const int p = rows[(size_t) i], k = p % 12;
                const bool black = k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
                juce::Colour c = black ? colours::bg : colours::lane;
                if (s.highlightScale && s.scale.type != 0 && s.inScale (p)) c = c.interpolatedWith (colours::accent, 0.07f);
                g.setColour (c);
                g.fillRect (0.0f, y, (float) getWidth(), s.rowH);
                g.setColour (k == 0 ? colours::lineStrong : colours::line.withAlpha (0.5f));
                g.drawHorizontalLine ((int) (y + s.rowH), 0.0f, (float) getWidth());
            }
            // outside the clip: dimmed
            const auto cb = s.clipBeats();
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
            // grid
            const double grid = s.grid(), bar = s.barBeats();
            const double b0 = std::floor (geo.beatAt (0) / grid) * grid, b1 = geo.beatAt ((float) getWidth());
            if (grid * s.pxPerBeat >= 5)
                for (double b = b0; b <= b1; b += grid)
                {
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
                            const double cs = s.edit.tempoSequence.toBeats (mc->getPosition().getStartOfSource()).inBeats();
                            g.setColour (colours::textFaint.withAlpha (0.35f));
                            for (auto* n : mc->getSequence().getNotes())
                            {
                                const float x0 = geo.xOf (cs + mt::start (n)), x1 = geo.xOf (cs + mt::start (n) + mt::length (n));
                                g.fillRect (juce::Rectangle<float> (x0, yOf (n->getNoteNumber()) + 1, juce::jmax (2.0f, x1 - x0), s.rowH - 2));
                            }
                        }
            // the other open clips: their notes in their own colours (faint in Focus mode)
            for (auto& o : s.others)
            {
                if (o == nullptr) continue;
                EditorState::ColourOf co { *o, s.edit };
                const double cs = s.edit.tempoSequence.toBeats (o->getPosition().getStartOfSource()).inBeats();
                for (auto* n : o->getSequence().getNotes())
                {
                    const float x0 = geo.xOf (cs + mt::start (n)), x1 = geo.xOf (cs + mt::start (n) + mt::length (n));
                    const float y = yOf (n->getNoteNumber());
                    if (x1 < 0 || x0 > getWidth() || y < -s.rowH || y > getHeight()) continue;
                    const auto r = juce::Rectangle<float> (x0, y, juce::jmax (3.0f, x1 - x0), s.rowH);
                    const auto c = noteColour (n->getVelocity(), co.colour, false).withMultipliedAlpha (s.focus ? 0.25f : 0.8f);
                    g.setColour (c);
                    g.fillRoundedRectangle (r.reduced (0.5f, 1.0f), 2.0f);
                }
            }
            // notes
            const auto base = clipColour (s);
            for (auto* n : s.seq().getNotes())
            {
                auto r = noteRect (n);
                if (r.getRight() < 0 || r.getX() > getWidth() || r.getBottom() < 0 || r.getY() > getHeight()) continue;
                const bool sel = s.isSelected (n);
                const auto c = noteFill (*n, base, sel);
                if (n->isMute())
                {
                    // deactivated (0): an empty outline, not played
                    g.setColour ((sel ? colours::text : colours::textFaint).withAlpha (0.9f));
                    g.drawRoundedRectangle (r.reduced (1.0f, 1.5f), 2.0f, sel ? 1.4f : 1.0f);
                    continue;
                }
                look::note (g, r.reduced (0.5f, 1.0f), c, sel);
                if (const double ch = notevar::chanceOf (*n); ch < 1.0 && r.getWidth() > 6.0f)
                {
                    // a chance below 100 %: the note's top edge filled to its chance, the rest hollow
                    const auto top = r.reduced (1.5f, 1.0f).withHeight (2.0f);
                    g.setColour (colours::onFill (c).withAlpha (0.35f));
                    g.fillRect (top);
                    g.setColour (colours::onFill (c).withAlpha (0.9f));
                    g.fillRect (top.withWidth (top.getWidth() * (float) ch));
                }
                if (notevar::groupOf (*n) > 0)
                {
                    g.setColour (colours::warn.withAlpha (0.9f));
                    g.fillEllipse (r.getX() + 1.5f, r.getY() + 1.5f, 4.0f, 4.0f);
                }
                // velocity bar inside the note
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                g.fillRect (r.getX() + 2, r.getBottom() - 3.0f, (r.getWidth() - 4) * (float) n->getVelocity() / 127.0f, 1.5f);
                // MPE: the note's own pitch bend, a line through it a row per semitone (a note bent up an octave reaches 12 rows up)
                if (const auto bends = tonkori::mpe::bendPoints (*n); bends.size() > 1 || (bends.size() == 1 && std::abs (bends.front().second) > 0.01f))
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
                    g.setColour (colours::onFill (c).withAlpha (0.85f));
                    g.strokePath (line, juce::PathStrokeType (1.3f));
                }
                if (r.getWidth() > 26 && s.rowH >= 11)
                {
                    g.setColour (colours::onFill (c));
                    g.setFont (font (juce::jmin (10.5f, s.rowH - 3.0f)));
                    g.drawText (notes::noteName (n->getNoteNumber()), r.reduced (3, 0), juce::Justification::centredLeft, false);
                }
            }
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
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override
        {
            auto* n = noteAt (e.position);
            if (s.tool == Tool::draw)       setMouseCursor (juce::MouseCursor::CrosshairCursor);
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

        void mouseDown (const juce::MouseEvent& e) override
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
                    s.setForeground (*other);          // its notes are now the ones edited
                    n = noteAt (e.position);
                }

            if (s.tool == Tool::erase) { if (n) { s.begin ("Erase note"); s.seq().removeNote (*n, s.um()); } drag.mode = Mode::erase; return; }
            if (s.tool == Tool::split)
            {
                if (n) { s.begin ("Split note"); mt::splitAt (*s.clip, { n }, s.contentBeatOf (s.snapEditBeat (drag.downBeat))); }
                return;
            }
            if (n == nullptr && (s.tool == Tool::draw || e.mods.isCommandDown()))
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
                for (auto* x : s.selection()) drag.velocities[x] = x->getVelocity();
                return;
            }
            // a note: select, then move / resize / duplicate
            if (e.mods.isShiftDown()) { if (s.isSelected (n)) s.selected.erase (n); else s.selected.insert (n); s.changed(); }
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
                for (auto* x : s.selection())
                    if (auto* c = tonkori::mpe::copyNote (s.seq(), *x, x->getStartBeat(), s.um()))
                        copies.insert (c);
                // keep moving the originals' positions via the copies: swap roles
                s.selected = copies;
                for (auto* c : copies) if (c->getNoteNumber() == n->getNoteNumber() && std::abs (mt::start (c) - mt::start (n)) < 1e-9) drag.anchor = c;
            }
            else s.begin (drag.mode == Mode::move ? "Move notes" : "Resize notes");
            for (auto* x : s.selection()) drag.original[x] = { mt::start (x), mt::length (x), x->getNoteNumber() };
            s.audition (n->getNoteNumber(), n->getVelocity());
        }

        /** A note was removed since the gesture began (Cmd+Z mid-drag, say): the gesture's held
            notes may be gone, so it ends here, touching none of them. */
        bool dragLostItsNotes()
        {
            if (drag.removals == s.removals || drag.mode == Mode::none || drag.mode == Mode::marquee || drag.mode == Mode::erase)
                return false;
            drag = {};
            repaint();
            return true;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragLostItsNotes()) return;
            Geometry geo { s };
            const double beat = geo.beatAt (e.position.x);
            switch (drag.mode)
            {
                case Mode::velocity:
                {
                    const int dv = (int) std::lround (-e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.15 : 0.6));
                    for (auto& [n, v] : drag.velocities)
                        if (s.isSelected (n)) n->setVelocity (juce::jlimit (1, 127, v + dv), s.um());
                    if (drag.anchor) setTooltip ("velocity " + juce::String (drag.anchor->getVelocity()));
                    s.changed();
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
                    for (auto* n : s.seq().getNotes()) if (noteRect (n).intersects (marquee)) sel.insert (n);
                    s.selected = sel;
                    s.changed();
                    break;
                }
                case Mode::erase:
                    if (auto* n = noteAt (e.position)) s.seq().removeNote (*n, s.um());
                    break;
                case Mode::draw:
                    if (drag.anchor)
                    {
                        const double end = juce::jmax (drag.anchorStart + s.grid() * (s.snap ? 1.0 : 0.25), s.contentBeatOf (s.snapEditBeat (beat)));
                        mt::set (*s.clip, drag.anchor, drag.anchorStart, end - drag.anchorStart);
                        s.lastLength = end - drag.anchorStart;
                    }
                    break;
                case Mode::move:
                {
                    double dBeat = beat - drag.downBeat;
                    if (s.snap && ! e.mods.isCommandDown())
                    {
                        // keep the anchor note on the grid
                        const double target = s.snapEditBeat (s.editBeatOf (drag.anchorStart) + dBeat);
                        dBeat = target - s.editBeatOf (drag.anchorStart);
                    }
                    const int dPitch = e.mods.isShiftDown() && std::abs (e.getDistanceFromDragStartX()) > std::abs (e.getDistanceFromDragStartY())
                                         ? 0 : pitchAt (e.position.y) - drag.downPitch;
                    const bool lockTime = e.mods.isShiftDown() && std::abs (e.getDistanceFromDragStartY()) > std::abs (e.getDistanceFromDragStartX());
                    for (auto& [n, o] : drag.original)
                    {
                        if (! s.isSelected (n)) continue;
                        mt::set (*s.clip, n, juce::jmax (-s.contentStart(), o.start + (lockTime ? 0.0 : dBeat)), o.length);
                        n->setNoteNumber (juce::jlimit (0, 127, o.pitch + dPitch), s.um());
                    }
                    if (dPitch != drag.lastPitchShift && drag.anchor) { s.audition (drag.anchor->getNoteNumber(), drag.anchor->getVelocity(), 180); drag.lastPitchShift = dPitch; }
                    break;
                }
                case Mode::resizeEnd:
                case Mode::resizeStart:
                {
                    double d = beat - drag.downBeat;
                    if (s.snap && ! e.mods.isCommandDown()) d = std::round (d / s.grid()) * s.grid();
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
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            marquee = {};
            drag = {};
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (s.tool != Tool::select) return;
            if (auto* n = noteAt (e.position)) { s.begin ("Delete note"); s.seq().removeNote (*n, s.um()); return; }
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
                s.viewStart -= (w.deltaX != 0 ? w.deltaX : w.deltaY) * getWidth() / s.pxPerBeat * 0.5;
            else
                s.topPitch = juce::jlimit (8, 127, s.topPitch + (int) std::lround (w.deltaY * 24));
            s.changed();
        }

        void mouseMagnify (const juce::MouseEvent& e, float scale) override
        {
            const double anchor = Geometry { s }.beatAt (e.position.x);
            s.pxPerBeat = juce::jlimit (4.0, 2000.0, s.pxPerBeat * scale);
            s.viewStart = anchor - e.position.x / s.pxPerBeat;
            s.changed();
        }

        /** One of the other open clips with a note under the point. */
        te::MidiClip* otherClipAt (juce::Point<float> p)
        {
            Geometry geo { s };
            for (auto& o : s.others)
            {
                if (o == nullptr) continue;
                const double cs = s.edit.tempoSequence.toBeats (o->getPosition().getStartOfSource()).inBeats();
                for (auto* n : o->getSequence().getNotes())
                {
                    const float x0 = geo.xOf (cs + mt::start (n)), x1 = geo.xOf (cs + mt::start (n) + mt::length (n));
                    if (juce::Rectangle<float> (x0, yOf (n->getNoteNumber()), juce::jmax (3.0f, x1 - x0), s.rowH).contains (p)) return o.get();
                }
            }
            return nullptr;
        }

        te::MidiNote* noteAt (juce::Point<float> p)
        {
            auto& ns = s.seq().getNotes();
            for (int i = ns.size(); --i >= 0;)
                if (noteRect (ns[i]).expanded (1.0f, 0).contains (p)) return ns[i];
            return nullptr;
        }

    private:
        EditorState& s;
        enum class Mode { none, marquee, move, resizeStart, resizeEnd, draw, erase, velocity };
        struct Orig { double start, length; int pitch; };
        struct Drag
        {
            Mode mode = Mode::none;
            double downBeat = 0, anchorStart = 0;
            int downPitch = 60, lastPitchShift = 0, removals = 0;
            te::MidiNote* anchor = nullptr;
            std::map<te::MidiNote*, Orig> original;
            std::map<te::MidiNote*, int> velocities;
        } drag;
        juce::Rectangle<float> marquee;

        void drawNote (double editBeat, int pitch)
        {
            s.begin ("Draw note");
            const double start = s.contentBeatOf (s.snap ? std::floor (editBeat / s.grid() + 1e-9) * s.grid() : editBeat);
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

        /** The chords, in edit beats. */
        std::vector<chords::Span> spans() const
        {
            std::vector<chords::Note> ns;
            for (auto* n : s.seq().getNotes())
                if (! n->isMute()) ns.push_back ({ s.editBeatOf (mt::start (n)), mt::length (n), n->getNoteNumber() });
            const auto st = s.scale.steps();
            const bool minor = std::find (st.begin(), st.end(), 3) != st.end() && std::find (st.begin(), st.end(), 4) == st.end();
            return chords::spans (ns, s.scale.type == 0 ? chords::Spelling::common : chords::spellingForKey (s.scale.root, minor));
        }

        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
            g.fillAll (colours::lane);
            const auto all = spans();
            g.setFont (fontMedium (11.5f));
            for (auto& sp : all)
            {
                const float x0 = geo.xOf (sp.start), x1 = geo.xOf (sp.end);
                if (x1 < 0 || x0 > (float) getWidth()) continue;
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
            tonkori::ui::showMenu ("midi.chords", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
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
            s.changed();
        }

    private:
        EditorState& s;
    };

    //==============================================================================
    /** Chooses what a drag in the lane draws: freehand, a line, a curve, or a wave a beat long at a 1/16 grid
        (four grid steps). Shows the shape's glyph. */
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
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        }

    private:
        EditorState& s;
    };

    //==============================================================================
    /** Velocity, or a controller (CC, pitch bend, pressure), under the notes. */
    class ControllerLane : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ControllerLane (EditorState& st) : s (st)
        {
            setTooltip ("Drag to draw (the shape button on the left: freehand, line, curve or a wave). Shift-drag draws a straight line. "
                        "Opt-drag erases controller points. Velocity: Cmd-drag sets each note's velocity range (Live's deviation); "
                        "with notes selected, the frame's handles scale (top), lift (bottom) or tilt (corners) their velocities.");
        }

        static juce::String laneName (int type)
        {
            if (type == EditorState::laneChance) return "Chance";
            if (type == EditorState::laneRelease) return "Release velocity";
            if (type < 0) return "Velocity";
            if (type == te::MidiControllerEvent::pitchWheelType) return "Pitch bend";
            if (type == te::MidiControllerEvent::channelPressureType) return "Channel pressure";
            if (type == te::MidiControllerEvent::aftertouchType) return "Poly pressure (per note)";
            static const std::map<int, const char*> cc { { 1, "Modulation (CC1)" }, { 2, "Breath (CC2)" }, { 7, "Volume (CC7)" }, { 10, "Pan (CC10)" },
                                                         { 11, "Expression (CC11)" }, { 64, "Sustain pedal (CC64)" }, { 74, "Brightness (CC74)" } };
            auto it = cc.find (type);
            return it != cc.end() ? juce::String (it->second) : "CC " + juce::String (type);
        }

        bool isPitchBend() const { return s.lane == te::MidiControllerEvent::pitchWheelType; }
        int maxValue() const     { return 16383; }   // TE stores CC as value << 7, pitch bend as 14 bits

        float yOf (int value14) const { return (float) getHeight() - 4.0f - (float) value14 / 16383.0f * ((float) getHeight() - 8.0f); }
        int valueAt (float y) const   { return juce::jlimit (0, 16383, (int) std::lround (((float) getHeight() - 4.0f - y) / ((float) getHeight() - 8.0f) * 16383.0f)); }

        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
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
            if (s.lane < 0)
            {
                for (auto* n : s.seq().getNotes())
                {
                    const float x = geo.xOf (s.editBeatOf (mt::start (n)));
                    if (x < -4 || x > getWidth() + 4) continue;
                    const int v = noteValue (*n);
                    const float y = yOf (v << 7);
                    const auto c = n->isMute() ? colours::textFaint : noteFill (*n, base, s.isSelected (n));
                    if (s.lane == EditorState::laneVelocity)
                        if (const int r = notevar::velRangeOf (*n); r != 0)
                        {
                            // the velocity range: a lighter bar from the velocity to the far end of its range
                            const float y2 = yOf (juce::jlimit (1, 127, v + r) << 7);
                            g.setColour (c.withAlpha (0.35f));
                            g.fillRect (juce::Rectangle<float> (x - 3.0f, juce::jmin (y, y2), 6.0f, std::abs (y2 - y)));
                        }
                    g.setColour (c);
                    g.fillRect (x - 1.0f, y, 2.5f, (float) getHeight() - 4 - y);
                    if (relief::on()) relief::knob (g, { x + 0.25f, y }, 3.6f, 0.0f);       // each value a small cap on its stem
                    else g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
                    if (s.lane == EditorState::laneChance && notevar::groupOf (*n) > 0)
                    {
                        g.setColour (colours::warn);
                        g.drawText (juce::String (notevar::groupOf (*n)), juce::Rectangle<float> (x - 8.0f, y - 18.0f, 16.0f, 12.0f), juce::Justification::centred);
                    }
                }
            }
            else if (s.lane == te::MidiControllerEvent::aftertouchType)
            {
                // per note: each note's pressure its own line, in the note's colour by pitch; the selected notes' only,
                // when some are selected (the keyboard's poly aftertouch, as an S88 MK3 sends it)
                std::set<int> pitches;
                for (auto* n : s.selection()) pitches.insert (n->getNoteNumber());
                std::map<int, std::vector<te::MidiControllerEvent*>> byNote;
                for (auto* c : s.seq().getControllerEvents())
                    if (c->getType() == s.lane && (pitches.empty() || pitches.count (c->getMetadata()))) byNote[c->getMetadata()].push_back (c);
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
                for (auto* c : s.seq().getControllerEvents()) if (c->getType() == s.lane) ev.push_back (c);
                std::sort (ev.begin(), ev.end(), [] (auto* a, auto* b) { return a->getBeatPosition() < b->getBeatPosition(); });
                juce::Path p;
                float lastY = yOf (isPitchBend() ? 8192 : 0);
                p.startNewSubPath (0, lastY);
                for (auto* c : ev)
                {
                    const float x = geo.xOf (s.editBeatOf (c->getBeatPosition().inBeats()));
                    const float y = yOf (c->getControllerValue());
                    p.lineTo (x, lastY); p.lineTo (x, y);
                    lastY = y;
                }
                p.lineTo ((float) getWidth(), lastY);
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

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onContextMenu) onContextMenu (e); return; }
            if (const int h = handleAt (e.position); h != 0)
            {
                // a frame handle: the velocities change from where they were, as the handle moves
                s.begin ("Velocity: " + juce::String (h == 2 ? "scale" : h == 4 ? "lift" : "tilt"));
                frameHandle = h;
                frameFrom = snapshot();
                frameDownY = e.position.y;
                return;
            }
            deviation = s.lane == EditorState::laneVelocity && e.mods.isCommandDown();
            s.begin (deviation ? "Velocity range" : s.lane < 0 ? laneName (s.lane) : "Draw " + laneName (s.lane));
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
            if (line) { lineEnd = e.position; repaint(); return; }
            paintAt (last, e.position, e.mods.isAltDown());
            last = e.position;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = handleAt (e.position);
            if (h != hoverHandle) { hoverHandle = h; repaint(); }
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
            if (s.lane == EditorState::laneChance) return juce::roundToInt (notevar::chanceOf (n) * 127.0);
            if (s.lane == EditorState::laneRelease) return n.getNoteOffVelocity();
            return n.getVelocity();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (frameHandle != 0) { frameHandle = 0; repaint(); return; }
            if (line) paintAt (lineStart, lineEnd, false, shapeFn (lineStart, lineEnd));
            line = false;
            repaint();
        }

    private:
        EditorState& s;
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
            if (s.lane != EditorState::laneVelocity) return {};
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
            s.changed();
            repaint();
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
            if (s.lane < 0)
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
                    else if (s.lane == EditorState::laneChance)  { notevar::setChance (*n, juce::jlimit (0, 127, v) / 127.0, s.um()); chances = true; }
                    else if (s.lane == EditorState::laneRelease) n->setNoteOffVelocity (juce::jlimit (0, 127, v), s.um());
                    else n->setVelocity (juce::jlimit (1, 127, v), s.um());
                }
                if (chances) s.variationChanged();
                s.changed();
                repaint();
                return;
            }
            if (s.lane == te::MidiControllerEvent::aftertouchType)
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
                        if (c->getType() == s.lane && c->getMetadata() == n->getNoteNumber()
                             && c->getBeatPosition().inBeats() >= from - step * 0.5 && c->getBeatPosition().inBeats() <= to + step * 0.5) kill.push_back (c);
                    for (auto* c : kill) s.seq().removeControllerEvent (*c, s.um());
                    if (! erase)
                        for (double q = from; q <= to + 1e-9; q += step)
                        {
                            const int v = (valueAtX (geo.xOf (s.editBeatOf (q))) >> 7) << 7;
                            s.seq().addControllerEvent (te::BeatPosition::fromBeats (q), s.lane, v, n->getNoteNumber(), s.um());
                        }
                }
                repaint();
                return;
            }
            // points on the grid (a wave: sixteen to a period, so its shape is drawn, not hinted)
            const double g = wave ? s.grid() / 4.0 : s.grid() / (s.lane == te::MidiControllerEvent::pitchWheelType ? 4.0 : 2.0);
            const double b0 = s.contentBeatOf (geo.beatAt (a.x)), b1 = s.contentBeatOf (geo.beatAt (b.x));
            // clear the range, then write fresh points
            std::vector<te::MidiControllerEvent*> kill;
            for (auto* c : s.seq().getControllerEvents())
                if (c->getType() == s.lane && c->getBeatPosition().inBeats() >= b0 - g * 0.5 && c->getBeatPosition().inBeats() <= b1 + g * 0.5) kill.push_back (c);
            for (auto* c : kill) s.seq().removeControllerEvent (*c, s.um());
            if (! erase)
                for (double q = std::round (b0 / g) * g; q <= b1 + 1e-9; q += g)
                {
                    int v = valueAtX (geo.xOf (s.editBeatOf (q)));
                    if (s.lane != te::MidiControllerEvent::pitchWheelType) v = (v >> 7) << 7;
                    s.seq().addControllerEvent (te::BeatPosition::fromBeats (q), s.lane, v, s.um());
                }
            repaint();
        }
    };
}

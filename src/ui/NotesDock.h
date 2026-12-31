#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Wheel.h"
#include "../notes/NoteRender.h"
#include "../spectral/SpectralEdit.h"

/*  Notes: the notes of a recording, under the arrangement. It follows the audio clip that is selected there, on the same time axis when
    asked to, so a note lies under the bar it is sung in. What is drawn of a note is how loud it is (its body) and its pitch as it will
    sound (the line in it).

    Every edit is a step of the session's Undo. The clip plays the result a moment later (spectral/SpectralEdit.h's Keeper), and exports
    wait for it.

    How a note is drawn depends on how large it is: a hairline when it is a few points wide, a body from there on, its name and its
    pitch line when there is room to read them. */
namespace tonkori::ui
{
    class NotesEditor : public juce::Component, private juce::Timer, private juce::ValueTree::Listener
    {
    public:
        enum class Tool { pitchTime, drift, vibrato, formant, level };

        struct Hooks
        {
            std::function<te::Edit*()> edit;
            std::function<te::AudioClipBase*()> selectedClip;
            std::function<tonkori::spectral::Keeper*()> keeper;
            std::function<double()> playhead;                                                    // in the session, in seconds
            std::function<void (double)> locate;
            std::function<juce::String (double)> timeText;
            std::function<double (double, bool)> snap;                                            // a moment to the grid (free: as it is)
            std::function<std::pair<double, double> (int, int)> under;                            // what the arrangement shows from one screen x to another
            std::function<juce::Colour (te::Clip&)> hue;
            std::function<void (const juce::String&)> say;                                        // the status bar
            std::function<void()> close, maximise;
        };

        explicit NotesEditor (Hooks h) : hooks (std::move (h))
        {
            setComponentID ("notes.editor");
            setWantsKeyboardFocus (true);
            juce::TextButton* tools[] { &pitch, &drift, &vibrato, &formant, &level };
            const char* tips[] { "Up or down changes a note's pitch, by the scale (Cmd: free). Sideways moves it. An edge makes it longer or shorter", "Up keeps a note's slow drift, down takes it out",
                                 "Up deepens its vibrato, down takes it out", "The colour of the voice, up or down, at the same pitch", "How loud the note is" };
            for (int i = 0; i < 5; ++i) { addAndMakeVisible (tools[i]); tools[i]->setClickingTogglesState (true); tools[i]->setRadioGroupId (0x4e01); tools[i]->setTooltip (tips[i]); tools[i]->setWantsKeyboardFocus (false); }
            pitch.setToggleState (true, juce::dontSendNotification);
            for (int k = 0; k < 12; ++k) root.addItem (juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }[k], k + 1);
            for (int k = 0; k < notes::Scale::types().size(); ++k) type.addItem (notes::Scale::types()[k], k + 1);
            for (auto* c : { &root, &type }) { addAndMakeVisible (c); c->onChange = [this] { scaleChosen(); }; c->setWantsKeyboardFocus (false); }
            root.setTooltip ("The key the notes are pulled to. It begins as the key the take is in");
            for (auto* b : { &correct, &quantise, &follow, &large, &close }) { addAndMakeVisible (b); b->setWantsKeyboardFocus (false); }
            correct.setTooltip ("Pulls the chosen notes, or all of them, to the scale");
            correct.onClick = [this] { showCorrect(); };
            quantise.setTooltip ("The starts of the chosen notes, or of all, to the grid");
            quantise.onClick = [this] { quantiseTime(); };
            follow.setClickingTogglesState (true);
            follow.setToggleState (true, juce::dontSendNotification);
            follow.setTooltip ("The notes lie under the bars they are sung in, and move with the arrangement");
            follow.onClick = [this] { moved = false; if (! follow.getToggleState()) fit(); repaint(); };
            large.setTooltip ("Fills most of the window, and back");
            large.onClick = [this] { if (hooks.maximise) hooks.maximise(); };
            close.onClick = [this] { if (hooks.close) hooks.close(); };
            showClip (hooks.selectedClip ? hooks.selectedClip() : nullptr);
            startTimerHz (30);
        }

        ~NotesEditor() override { stopTimer(); watch ({}); stopLooking(); }

        //==============================================================================
        // (the app's, and the robot's)
        te::AudioClipBase* clip() const
        {
            auto* e = hooks.edit ? hooks.edit() : nullptr;
            return e != nullptr && shown.isValid() ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (*e, shown)) : nullptr;
        }
        const std::vector<notes::Note>& all() const { return list; }
        const std::set<int>& chosen() const { return selection; }
        bool isLooking() const { return looking; }
        juce::Rectangle<int> canvas() const { return getLocalBounds().withTrimmedTop (barHeight() + rulerHeight).withTrimmedLeft (keysWidth); }
        /** The middle of a note, as it is drawn. */
        juce::Point<float> placeOf (int id) const
        {
            for (size_t i = 0; i < list.size(); ++i) if (list[i].id == id) { const auto [a, b] = across (i); return { 0.5f * (a + b), yOf (list[i].editedCentre()) }; }
            return {};
        }
        juce::Rectangle<float> boundsOf (int id) const
        {
            for (size_t i = 0; i < list.size(); ++i) if (list[i].id == id) { const auto [a, b] = across (i); const float h = juce::jmax (6.0f, rowHeight()); return { a, yOf (list[i].editedCentre()) - 0.5f * h, b - a, h }; }
            return {};
        }
        void setTool (Tool t) { juce::TextButton* tools[] { &pitch, &drift, &vibrato, &formant, &level }; tools[(int) t]->setToggleState (true, juce::sendNotification); }
        void select (std::set<int> ids) { selection = std::move (ids); repaint(); }
        void setFollowing (bool on) { follow.setToggleState (on, juce::sendNotificationSync); }
        bool isFollowing() const { return follow.getToggleState() && hooks.under != nullptr; }
        void grab() { grabKeyboardFocus(); }

        /** All that was found, in view. */
        void fit()
        {
            auto* c = clip();
            if (c == nullptr) return;
            v0 = c->getPosition().getStart().inSeconds(); v1 = juce::jmax (v0 + 0.05, c->getPosition().getEnd().inSeconds());
            fitPitch();
        }

        /** One change of the notes, one step of Undo. False when there is nothing to change. */
        bool apply (const juce::String& name, const std::function<void (std::vector<notes::Note>&)>& change)
        {
            auto* c = clip();
            if (c == nullptr || (found == nullptr && ! notes::listOf (*c).isValid())) return false;
            auto now = list;
            change (now);
            auto& um = c->edit.getUndoManager();
            um.beginNewTransaction (name);
            notes::setNotes (*c, now, &um, &scale);
            um.beginNewTransaction();
            refresh();
            return true;
        }

        bool splitAt (int id, double session)
        {
            const auto* a = analysis();
            auto* c = clip();
            if (a == nullptr || c == nullptr) return false;
            auto tried = list;
            const int i = indexOf (tried, id);
            const double t = backToSung (i, tonkori::spectral::TimeMap (*c).toRecording (session));
            if (i < 0 || ! notes::splitNote (tried, *a, (size_t) i, t)) return false;
            return apply ("Split Note", [&] (auto& n) { notes::splitNote (n, *a, (size_t) i, t); });
        }

        bool mergeChosen()
        {
            const auto* a = analysis();
            if (a == nullptr || selection.empty()) return false;
            const int first = *std::min_element (selection.begin(), selection.end(), [this] (int x, int y) { return indexOf (list, x) < indexOf (list, y); });
            auto tried = list;
            if (const int i = indexOf (tried, first); i < 0 || ! notes::mergeWithNext (tried, *a, (size_t) i)) return false;
            return apply ("Merge Notes", [&] (auto& n) { if (const int i = indexOf (n, first); i >= 0) notes::mergeWithNext (n, *a, (size_t) i); });
        }

        void transpose (double by, bool bySteps)
        {
            if (selection.empty()) return;
            apply ("Transpose Notes", [&] (auto& v)
            {
                for (auto& n : v)
                    if (selection.count (n.id))
                    {
                        if (! bySteps) { n.pitchOffset += by; continue; }
                        // to the next pitch of the scale that way
                        const double from = n.editedCentre();
                        double to = scale.snap (from + (by > 0 ? 0.51 : -0.51));
                        for (double more = 1.0; (to - from) * by <= 0.02 && more < 12.0; more += 0.5) to = scale.snap (from + (by > 0 ? more : -more));
                        n.pitchOffset += to - from;
                    }
            });
        }

        void correctPitch (double centre, double straighten)
        {
            const auto* a = analysis();
            if (a == nullptr) return;
            apply ("Correct Pitch", [&] (auto& v) { notes::correctPitch (v, scale, centre, straighten, chosenOrAll (v), a); });
            if (hooks.say) hooks.say ("Correct Pitch: " + juce::String (selection.empty() ? "every note" : selection.size() == 1 ? "one note" : juce::String ((int) selection.size()) + " notes") + " to " + root.getText() + " " + type.getText().toLowerCase());
        }

        void quantiseTime()
        {
            auto* c = clip();
            if (c == nullptr || ! hooks.snap) return;
            const tonkori::spectral::TimeMap map (*c);
            apply ("Quantise Notes", [&] (auto& v)
            {
                for (int i : chosenOrAll (v))
                {
                    auto& n = v[(size_t) i];
                    const double at = map.toSession (n.editedStart()), to = map.toRecording (hooks.snap (at, true)), by = to - n.editedStart();
                    const double end = n.editedEnd() + by;
                    n.newStart = juce::jmax (0.0, to); n.newEnd = end;
                }
            });
        }

        void resetChosen() { apply ("Reset Notes", [&] (auto& v) { for (int i : chosenOrAll (v)) v[(size_t) i].resetEdits(); }); }

        /** The clip's list goes: it plays its recording, or its regions, again. */
        void listenAgain()
        {
            auto* c = clip();
            if (c == nullptr) return;
            if (auto l = notes::listOf (*c); l.isValid())
            {
                auto& um = c->edit.getUndoManager();
                um.beginNewTransaction ("Remove Note Edits");
                c->state.removeChild (l, &um);
                um.beginNewTransaction();
            }
            selection.clear();
            refresh();
        }

        //==============================================================================
        void resized() override
        {
            auto r = getLocalBounds().removeFromTop (barHeight()).reduced (8, 5);
            close.setBounds (r.removeFromRight (56)); r.removeFromRight (4);
            large.setBounds (r.removeFromRight (56)); r.removeFromRight (4);
            follow.setBounds (r.removeFromRight (62)); r.removeFromRight (10);
            for (auto* b : { &pitch, &drift, &vibrato, &formant, &level }) { b->setBounds (r.removeFromLeft (b == &pitch ? 96 : 66)); r.removeFromLeft (2); }
            r.removeFromLeft (10);
            root.setBounds (r.removeFromLeft (58)); r.removeFromLeft (4);
            type.setBounds (r.removeFromLeft (juce::jmin (134, juce::jmax (80, r.getWidth() - 220)))); r.removeFromLeft (10);
            correct.setBounds (r.removeFromLeft (108)); r.removeFromLeft (4);
            quantise.setBounds (r.removeFromLeft (84));
            if (! fitted && list.size() > 0) fitPitch();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            const auto c = canvas();
            auto* cl = clip();
            paintRows (g, c);
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (c);
                if (cl != nullptr)
                {
                    const auto p = cl->getPosition();
                    g.setColour (colours::bg.withAlpha (0.45f));                                  // outside of the clip
                    const float a = xOf (p.getStart().inSeconds()), b = xOf (p.getEnd().inSeconds());
                    if (a > (float) c.getX()) g.fillRect (juce::Rectangle<float> ((float) c.getX(), (float) c.getY(), a - (float) c.getX(), (float) c.getHeight()));
                    if (b < (float) c.getRight()) g.fillRect (juce::Rectangle<float> (b, (float) c.getY(), (float) c.getRight() - b, (float) c.getHeight()));
                    paintNotes (g, *cl);
                }
                if (! marquee.isEmpty()) { g.setColour (colours::text.withAlpha (0.08f)); g.fillRect (marquee); g.setColour (colours::textDim); g.drawRect (marquee, 1.0f); }
                if (hooks.playhead)
                    if (const float x = xOf (hooks.playhead()); x >= (float) c.getX() && x <= (float) c.getRight()) { g.setColour (colours::playhead); g.fillRect (x - 0.5f, (float) c.getY(), 1.0f, (float) c.getHeight()); }
            }
            paintRuler (g);
            paintKeys (g);
            const auto say = cl == nullptr ? juce::String ("Select an audio clip in the arrangement") : looking ? "Listening for the notes... " + juce::String (juce::roundToInt (100.0 * heard.load())) + " %"
                           : trouble.isNotEmpty() ? trouble : list.empty() ? juce::String ("There are no notes in it") : juce::String();
            if (say.isNotEmpty())
            {
                g.setColour (trouble.isNotEmpty() && cl != nullptr ? colours::warn : colours::textFaint);
                g.setFont (font (14.0f));
                g.drawText (say, c, juce::Justification::centred);
            }
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto h = hit (e.position);
            setMouseCursor (h.index < 0 ? juce::MouseCursor::NormalCursor : h.edge != 0 && tool() == Tool::pitchTime ? juce::MouseCursor::LeftRightResizeCursor
                            : tool() == Tool::pitchTime ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::UpDownResizeCursor);
            if (h.index != over) { over = h.index; repaint (canvas()); tell(); }
        }
        void mouseExit (const juce::MouseEvent&) override { if (over >= 0) { over = -1; repaint (canvas()); } }

        void mouseDown (const juce::MouseEvent& e) override
        {
            grabKeyboardFocus();
            auto* c = clip();
            if (c == nullptr) return;
            if (rulerArea().contains (e.getPosition())) { if (hooks.locate) hooks.locate (timeOf (e.position.x)); return; }
            if (! canvas().contains (e.getPosition())) return;
            const auto h = hit (e.position);
            if (h.index >= 0)
            {
                const int id = list[(size_t) h.index].id;
                if (e.mods.isPopupMenu()) { if (! selection.count (id)) selection = { id }; repaint(); showMenu (timeOf (e.position.x)); return; }
                if (e.mods.isShiftDown()) { if (! selection.erase (id)) selection.insert (id); }
                else if (! selection.count (id)) selection = { id };
                if (selection.count (id)) drag = Drag { id, h.edge, tool(), list, 0 };
                tell();
            }
            else
            {
                if (! e.mods.isShiftDown()) selection.clear();
                kept = selection;
                marquee = { e.position.x, e.position.y, 0, 0 };
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag) { dragTo (e); return; }
            if (! canvas().contains (e.getMouseDownPosition()) || e.mods.isPopupMenu()) return;
            marquee = juce::Rectangle<float> (e.mouseDownPosition, e.position);
            selection = kept;
            for (size_t i = 0; i < list.size(); ++i) if (marquee.intersects (boundsOf (list[i].id))) selection.insert (list[i].id);
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            marquee = {};
            if (auto d = std::exchange (drag, std::nullopt); d && d->axis != 0)
            {
                const auto now = list;
                list = d->before;
                const char* names[] { "Move Notes", "Note Drift", "Note Vibrato", "Note Formant", "Note Level" };
                apply (d->axis == 1 && d->tool == Tool::pitchTime ? "Note Pitch" : d->edge != 0 ? "Note Length" : names[(int) d->tool], [&] (auto& v) { v = now; });
            }
            else if (d && ! e.mods.isShiftDown() && e.getNumberOfClicks() == 1) { selection = { d->id }; tell(); }
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (const auto h = hit (e.position); h.index >= 0 && ! e.mods.isPopupMenu()) { drag.reset(); if (! splitAt (list[(size_t) h.index].id, timeOf (e.position.x)) && hooks.say) hooks.say ("Too near an end to split the note there"); }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const auto c = canvas();
            if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            {
                const double k = std::exp (-w.deltaY * 1.2);
                if (e.position.x < (float) c.getX() || e.mods.isAltDown())
                {
                    const double at = pitchOf (e.position.y), span = juce::jlimit (6.0, 90.0, (high - low) * k), part = (at - low) / (high - low);
                    low = at - part * span; high = low + span; keepPitch();
                }
                else
                {
                    letGo();
                    const double at = timeOf (e.position.x), span = juce::jlimit (0.05, 3600.0 * 12, (v1 - v0) * k), part = (at - v0) / juce::jmax (1.0e-9, v1 - v0);
                    v0 = juce::jmax (0.0, at - part * span); v1 = v0 + span;
                }
            }
            else
            {
                const bool sideways = std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown();
                const double px = wheelPixels (sideways && std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY, w, 120.0);
                if (sideways) { letGo(); const double by = -px / juce::jmax (1, c.getWidth()) * (v1 - v0), span = v1 - v0; v0 = juce::jmax (0.0, v0 + by); v1 = v0 + span; }
                else { const double by = px / juce::jmax (1, c.getHeight()) * (high - low); low += by; high += by; keepPitch(); }
            }
            repaint();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            const auto m = k.getModifiers();
            const int code = k.getKeyCode();
            if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
            {
                if (selection.empty()) return false;
                const double way = code == juce::KeyPress::upKey ? 1.0 : -1.0;
                if (m.isCommandDown()) transpose (0.01 * way, false); else if (m.isShiftDown()) transpose (12.0 * way, false); else transpose (way, true);
                return true;
            }
            if (code == juce::KeyPress::escapeKey) { if (selection.empty()) return false; selection.clear(); repaint(); return true; }
            if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && ! selection.empty()) { resetChosen(); return true; }
            if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { selection.clear(); for (auto& n : list) selection.insert (n.id); repaint(); return true; }
            if ((k == juce::KeyPress ('m') || k == juce::KeyPress ('j', juce::ModifierKeys::commandModifier, 0)) && ! selection.empty()) { if (! mergeChosen() && hooks.say) hooks.say ("The next note does not touch it"); return true; }
            return false;
        }

        std::function<juce::String()> nothing;

    private:
        Hooks hooks;
        juce::TextButton pitch { "Pitch & Time" }, drift { "Drift" }, vibrato { "Vibrato" }, formant { "Formant" }, level { "Level" }, correct { "Correct Pitch..." }, quantise { "Quantise" }, follow { "Follow" }, large { "Larger" }, close { "Close" };
        juce::ComboBox root, type;
        static constexpr int keysWidth = 54, rulerHeight = 20;
        static int barHeight() { return 36; }

        te::EditItemID shown;
        juce::ValueTree watched;
        juce::File file;                                                                         // whose notes these are
        std::shared_ptr<const notes::Found> found;
        std::vector<notes::Note> list;                                                           // as they are, in order
        std::vector<std::pair<double, double>> at;                                               // where each sounds, in the recording's time
        std::vector<std::pair<std::vector<float>, std::vector<float>>> lines;                    // each one's slow line and what moves about it, made when it is drawn
        notes::Scale scale;
        std::set<int> selection, kept;
        int over = -1;
        juce::Rectangle<float> marquee;
        struct Drag { int id; int edge; Tool tool; std::vector<notes::Note> before; int axis; };         // axis: 0 not yet, 1 up and down, 2 sideways
        std::optional<Drag> drag;

        double v0 = 0, v1 = 10, low = 48, high = 72;                                             // in view: seconds of the session, and pitches
        bool fitted = false, moved = false, dirty = false;
        float lastHead = -1;
        juce::String trouble;

        std::thread looker;
        std::atomic<bool> stopIt { false };
        std::atomic<double> heard { 0.0 };
        bool looking = false;
        int asked = 0;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        //==============================================================================
        Tool tool() const { return pitch.getToggleState() ? Tool::pitchTime : drift.getToggleState() ? Tool::drift : vibrato.getToggleState() ? Tool::vibrato : formant.getToggleState() ? Tool::formant : Tool::level; }
        static int indexOf (const std::vector<notes::Note>& v, int id) { for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) return (int) i; return -1; }
        const notes::Analysis* analysis() const { return found != nullptr ? &found->all.analysis : nullptr; }
        std::vector<int> chosenOrAll (const std::vector<notes::Note>& v) const { std::vector<int> r; for (size_t i = 0; i < v.size(); ++i) if (selection.empty() || selection.count (v[i].id)) r.push_back ((int) i); return r; }

        juce::Rectangle<int> rulerArea() const { return getLocalBounds().withTrimmedTop (barHeight()).withHeight (rulerHeight).withTrimmedLeft (keysWidth); }
        float xOf (double session) const { const auto c = canvas().toFloat(); return c.getX() + (float) ((session - v0) / juce::jmax (1.0e-9, v1 - v0)) * c.getWidth(); }
        double timeOf (float x) const    { const auto c = canvas().toFloat(); return v0 + (double) ((x - c.getX()) / juce::jmax (1.0f, c.getWidth())) * (v1 - v0); }
        float yOf (double midi) const    { const auto c = canvas().toFloat(); return c.getY() + (float) ((high - midi) / juce::jmax (1.0e-9, high - low)) * c.getHeight(); }
        double pitchOf (float y) const   { const auto c = canvas().toFloat(); return high - (double) ((y - c.getY()) / juce::jmax (1.0f, c.getHeight())) * (high - low); }
        float rowHeight() const          { return (float) canvas().getHeight() / (float) juce::jmax (1.0, high - low); }

        /** Where a note is across the picture. */
        std::pair<float, float> across (size_t i) const
        {
            auto* c = clip();
            if (c == nullptr || i >= at.size()) return { 0.0f, 0.0f };
            const tonkori::spectral::TimeMap m (*c);
            const float a = xOf (m.toSession (at[i].first)), b = xOf (m.toSession (at[i].second));
            return { juce::jmin (a, b), juce::jmax (a, b) };
        }

        /** The moment of the recording a place in a note comes from, which may be somewhere else by now. */
        double backToSung (int i, double t) const
        {
            if (i < 0 || i >= (int) at.size()) return t;
            const auto& n = list[(size_t) i];
            const auto& p = at[(size_t) i];
            return n.start + (t - p.first) * (n.end - n.start) / juce::jmax (1.0e-9, p.second - p.first);
        }

        struct Hit { int index = -1; int edge = 0; };
        Hit hit (juce::Point<float> p) const
        {
            if (! canvas().toFloat().contains (p)) return {};
            Hit best; float nearest = 1.0e9f;
            const float h = juce::jmax (6.0f, rowHeight());
            for (size_t i = 0; i < list.size(); ++i)
            {
                const float y = std::abs (p.y - yOf (list[i].editedCentre()));
                if (y > 0.5f * h + 2.0f || y >= nearest) continue;
                const auto [a, b] = across (i);
                if (p.x < a - 2.0f || p.x > b + 2.0f) continue;
                nearest = y;
                const float edge = juce::jmin (6.0f, 0.25f * (b - a));
                const bool backwards = clip() != nullptr && clip()->getIsReversed();
                best = { (int) i, p.x < a + edge ? (backwards ? 1 : -1) : p.x > b - edge ? (backwards ? -1 : 1) : 0 };
            }
            return best;
        }

        //==============================================================================
        void dragTo (const juce::MouseEvent& e)
        {
            auto& d = *drag;
            const auto by = e.getOffsetFromDragStart().toFloat();
            if (d.axis == 0)
            {
                if (std::abs (by.x) < 4.0f && std::abs (by.y) < 4.0f) return;
                d.axis = d.tool != Tool::pitchTime ? 1 : d.edge != 0 ? 2 : std::abs (by.x) > std::abs (by.y) ? 2 : 1;
            }
            auto* c = clip();
            const int k = indexOf (d.before, d.id);
            if (c == nullptr || k < 0) return;
            const bool freely = e.mods.isCommandDown();
            const auto& it = d.before[(size_t) k];
            list = d.before;
            juce::String say;
            if (d.tool == Tool::pitchTime && d.axis == 1)
            {
                const double want = it.editedCentre() - by.y / rowHeight(), to = freely ? want : scale.snap (want), shift = to - it.editedCentre();
                for (auto& n : list) if (selection.count (n.id)) n.pitchOffset += shift;
                say = notes::noteName (std::round (to)) + centsOf (to) + "   from " + notes::noteName (std::round (it.centre)) + centsOf (it.centre);
            }
            else if (d.tool == Tool::pitchTime)
            {
                const tonkori::spectral::TimeMap m (*c);
                const double seconds = by.x / (double) juce::jmax (1, canvas().getWidth()) * (v1 - v0), was = m.toSession (d.edge > 0 ? it.editedEnd() : it.editedStart());
                const double to = hooks.snap && ! freely ? hooks.snap (was + seconds, false) : was + seconds, shift = m.toRecording (to) - m.toRecording (was);
                for (auto& n : list)
                    if (selection.count (n.id))
                    {
                        if (d.edge <= 0) n.newStart = juce::jmax (0.0, n.editedStart() + shift);
                        if (d.edge >= 0) n.newEnd = juce::jmax (0.02, n.editedEnd() + shift);
                    }
                say = (hooks.timeText ? hooks.timeText (to) : juce::String (to, 3)) + "   " + (shift > 0 ? "+" : "") + juce::String (juce::roundToInt (shift * 1000.0)) + " ms";
            }
            else
            {
                const double up = -by.y;
                for (auto& n : list)
                {
                    if (! selection.count (n.id)) continue;
                    if (d.tool == Tool::drift) n.driftAmount = juce::jlimit (0.0, 2.0, n.driftAmount + up * 0.006);
                    if (d.tool == Tool::vibrato) n.modulationAmount = juce::jlimit (0.0, 2.0, n.modulationAmount + up * 0.006);
                    if (d.tool == Tool::formant) n.formantShift = juce::jlimit (-12.0, 12.0, freely ? n.formantShift + up * 0.02 : std::round ((n.formantShift + up * 0.05) * 2.0) / 2.0);
                    if (d.tool == Tool::level) n.gainDb = juce::jlimit (-60.0, 24.0, n.gainDb + up * 0.1);
                }
                const auto& now = list[(size_t) k];
                say = d.tool == Tool::drift ? "Drift " + juce::String (juce::roundToInt (now.driftAmount * 100.0)) + " %" : d.tool == Tool::vibrato ? "Vibrato " + juce::String (juce::roundToInt (now.modulationAmount * 100.0)) + " %"
                    : d.tool == Tool::formant ? "Formant " + juce::String (now.formantShift, 1) + " semitones" : "Level " + juce::String (now.gainDb, 1) + " dB";
            }
            place();
            if (hooks.say) hooks.say (say);
            repaint (canvas());
        }

        static juce::String centsOf (double midi) { const int c = juce::roundToInt ((midi - std::round (midi)) * 100.0); return c == 0 ? juce::String() : (c > 0 ? " +" : " ") + juce::String (c); }

        void tell()
        {
            if (! hooks.say || over < 0 || over >= (int) list.size()) return;
            const auto& n = list[(size_t) over];
            juce::String s = notes::noteName (std::round (n.editedCentre())) + centsOf (n.editedCentre());
            if (std::abs (n.pitchOffset) > 0.004) s << ", moved " << (n.pitchOffset > 0 ? "+" : "") << juce::String (n.pitchOffset, 2);
            if (std::abs (n.gainDb) > 0.04) s << ", " << juce::String (n.gainDb, 1) << " dB";
            if (n.modulationAmount != 1) s << ", vibrato " << juce::roundToInt (n.modulationAmount * 100.0) << " %";
            if (n.driftAmount != 1) s << ", drift " << juce::roundToInt (n.driftAmount * 100.0) << " %";
            hooks.say (s);
        }

        void showMenu (double session)
        {
            juce::PopupMenu m;
            m.addItem ("An Octave Up", [this] { transpose (12, false); });
            m.addItem ("An Octave Down", [this] { transpose (-12, false); });
            m.addSeparator();
            m.addItem ("To the Scale", [this] { correctPitch (1.0, 0.0); });
            m.addItem ("Straighten", [this] { apply ("Straighten Notes", [this] (auto& v) { for (int i : chosenOrAll (v)) v[(size_t) i].driftAmount = 0; }); });
            m.addItem ("Without Vibrato", [this] { apply ("Note Vibrato", [this] (auto& v) { for (int i : chosenOrAll (v)) v[(size_t) i].modulationAmount = 0; }); });
            m.addSeparator();
            m.addItem ("Split Here", selection.size() == 1, false, [this, session] { splitAt (*selection.begin(), session); });
            m.addItem ("Merge with the Next", [this] { mergeChosen(); });
            m.addSeparator();
            m.addItem ("As Recorded", [this] { resetChosen(); });
            m.addItem ("Remove Every Note Edit", clip() != nullptr && notes::listOf (*clip()).isValid(), false, [this] { listenAgain(); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        /** The amounts of Correct Pitch, under its button. */
        struct Amounts : public juce::Component
        {
            Amounts (std::function<void (double, double)> go) : apply (std::move (go))
            {
                for (auto* s : { &centre, &drift }) { addAndMakeVisible (s); s->setRange (0, 100, 1); s->setSliderStyle (juce::Slider::LinearHorizontal); s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20); s->setTextValueSuffix (" %"); }
                centre.setValue (100); drift.setValue (0);
                for (auto [l, t] : { std::pair<juce::Label*, const char*> { &a, "To the scale" }, { &b, "Straighten" } }) { addAndMakeVisible (l); l->setText (t, juce::dontSendNotification); l->setFont (font (13.0f)); }
                addAndMakeVisible (ok);
                ok.onClick = [this] { apply (centre.getValue() * 0.01, drift.getValue() * 0.01); if (auto* c = findParentComponentOfClass<juce::CallOutBox>()) c->dismiss(); };
                setSize (320, 104);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (8, 6);
                auto one = r.removeFromTop (28); a.setBounds (one.removeFromLeft (92)); centre.setBounds (one);
                auto two = r.removeFromTop (28); b.setBounds (two.removeFromLeft (92)); drift.setBounds (two);
                ok.setBounds (r.removeFromBottom (26).removeFromRight (80));
            }
            std::function<void (double, double)> apply;
            juce::Slider centre, drift;
            juce::Label a, b;
            juce::TextButton ok { "Correct" };
        };
        void showCorrect()
        {
            if (list.empty()) return;
            juce::CallOutBox::launchAsynchronously (std::make_unique<Amounts> ([safe = juce::Component::SafePointer<NotesEditor> (this)] (double c, double d) { if (safe != nullptr) safe->correctPitch (c, d); }), correct.getScreenBounds(), nullptr);
        }

        void scaleChosen()
        {
            scale.root = juce::jmax (0, root.getSelectedId() - 1); scale.type = juce::jmax (0, type.getSelectedId() - 1);
            if (auto* c = clip(); c != nullptr && notes::listOf (*c).isValid()) apply ("Key", [] (auto&) {});
            repaint();
        }

        //==============================================================================
        // whose notes, and when they are other ones
        void showClip (te::AudioClipBase* c)
        {
            shown = c != nullptr ? c->itemID : te::EditItemID();
            watch (c != nullptr ? c->state : juce::ValueTree());
            selection.clear(); drag.reset(); fitted = false; over = -1;
            found = nullptr; file = juce::File(); list.clear(); at.clear(); lines.clear();
            if (c != nullptr) { v0 = c->getPosition().getStart().inSeconds(); v1 = juce::jmax (v0 + 0.05, c->getPosition().getEnd().inSeconds()); }
            refresh();
        }

        void watch (juce::ValueTree t) { if (watched.isValid()) watched.removeListener (this); watched = t; if (watched.isValid()) watched.addListener (this); }
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { dirty = true; }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override             { dirty = true; }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override      { dirty = true; }

        /** The recording as the clip's regions leave it: what the notes are made from. */
        static juce::File sourceOf (te::AudioClipBase& c)
        {
            if (! tonkori::spectral::isCurrent (c)) return tonkori::spectral::beforeWarp (c);
            if (const auto l = tonkori::spectral::listOf (c); l.isValid() && l[tonkori::spectral::offsetProp].toString().isNotEmpty())
                if (const auto f = te::SourceFileReference::findFileFromString (c.edit, l[tonkori::spectral::offsetProp].toString()); f.existsAsFile()) return f;
            return tonkori::spectral::originalOf (c);
        }

        void refresh()
        {
            dirty = false;
            auto* c = clip();
            auto* k = hooks.keeper ? hooks.keeper() : nullptr;
            if (c == nullptr || k == nullptr) { list.clear(); at.clear(); lines.clear(); repaint(); return; }
            const auto f = sourceOf (*c);
            if (f != file || found == nullptr)
            {
                if (f != file) trouble.clear();
                file = f;
                if (auto known = k->finder().get (f)) { found = known; }
                else if (! looking && trouble.isEmpty()) look (*k, f);
            }
            const auto l = notes::listOf (*c);
            const bool has = l.isValid() && tonkori::spectral::isCurrent (*c);
            list = has ? notes::notesIn (l) : found != nullptr ? found->notes : std::vector<notes::Note>();
            if (has) scale = notes::scaleIn (l);
            else if (found != nullptr && found->key.root >= 0) { scale.root = found->key.root; scale.type = found->key.minor ? 2 : 1; }
            root.setSelectedId (scale.root + 1, juce::dontSendNotification);
            type.setSelectedId (scale.type + 1, juce::dontSendNotification);
            for (auto it = selection.begin(); it != selection.end();) if (indexOf (list, *it) < 0) it = selection.erase (it); else ++it;
            place();
            if (! fitted && ! list.empty() && getHeight() > 0) fitPitch();
            repaint();
        }

        void place()
        {
            at = notes::placed (list, found != nullptr ? (double) found->all.analysis.numSamples / found->all.analysis.sampleRate : 0.0);
            lines.assign (list.size(), {});
        }

        void look (tonkori::spectral::Keeper& k, const juce::File& f)
        {
            stopLooking();
            looking = true; heard = 0.0; stopIt = false;
            auto* finder = &k.finder();
            const int mine = ++asked;
            std::weak_ptr<bool> here (alive);
            looker = std::thread ([this, here, finder, f, mine]
            {
                double frames = 0;
                if (juce::AudioFormatManager fm; true)
                {
                    fm.registerBasicFormats();
                    if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) }) frames = (double) r->lengthInSamples / (notes::hop * notes::spread (r->sampleRate));
                }
                const auto what = finder->find (f, [this] { return ! stopIt.load(); }, [this, frames] (int n) { heard = juce::jlimit (0.0, 1.0, n / juce::jmax (1.0, frames)); });
                const bool stopped = stopIt.load();
                juce::MessageManager::callAsync ([this, here, what, mine, stopped, f]
                {
                    if (here.expired() || mine != asked) return;
                    looking = false;
                    if (what == nullptr && ! stopped) trouble = f.getFileName() + " could not be read";
                    refresh();
                });
            });
        }

        void stopLooking() { stopIt = true; if (looker.joinable()) looker.join(); looking = false; }

        void fitPitch()
        {
            fitted = true;
            if (list.empty()) return;
            std::vector<double> p;
            for (auto& n : list) p.push_back (n.editedCentre());
            std::sort (p.begin(), p.end());
            // (a stray one far away does not make all the others small)
            const double a = p[p.size() / 50], b = p[p.size() - 1 - p.size() / 50], span = juce::jmax (14.0, b - a + 5.0), mid = 0.5 * (a + b);
            low = mid - 0.5 * span; high = mid + 0.5 * span;
            keepPitch();
            repaint();
        }
        void keepPitch() { const double span = high - low; low = juce::jlimit (0.0, 127.0 - juce::jmin (span, 127.0), low); high = low + span; }
        void letGo() { if (follow.getToggleState()) follow.setToggleState (false, juce::dontSendNotification); }

        void timerCallback() override
        {
            if (! isShowing()) return;
            auto* sel = hooks.selectedClip ? hooks.selectedClip() : nullptr;
            if (sel != nullptr && sel->itemID != shown && ! drag) showClip (sel);
            if (clip() == nullptr && shown.isValid()) showClip (nullptr);
            if (dirty && ! drag) refresh();
            if (looking) repaint (canvas());
            if (isFollowing())
            {
                const auto c = localAreaToGlobal (canvas());
                const auto [a, b] = hooks.under (c.getX(), c.getRight());
                if (b > a && (std::abs (a - v0) > 1.0e-6 || std::abs (b - v1) > 1.0e-6)) { v0 = a; v1 = b; repaint(); }
            }
            const float x = hooks.playhead ? xOf (hooks.playhead()) : -1.0f;
            if (std::abs (x - lastHead) > 0.25f)
            {
                for (float p : { lastHead, x }) repaint (juce::Rectangle<float> (p - 2.0f, (float) canvas().getY(), 4.0f, (float) canvas().getHeight()).toNearestInt());
                lastHead = x;
            }
        }

        //==============================================================================
        static bool isBlack (int pc) { pc = (pc % 12 + 12) % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

        void paintRows (juce::Graphics& g, juce::Rectangle<int> c) const
        {
            g.setColour (colours::lane);
            g.fillRect (c);
            const float h = rowHeight();
            if (h < 3.0f) return;
            const auto steps = scale.steps();
            for (int m = (int) std::floor (low); m <= (int) std::ceil (high); ++m)
            {
                const float y0 = juce::jmax ((float) c.getY(), yOf (m + 0.5)), y1 = juce::jmin ((float) c.getBottom(), yOf (m - 0.5));
                if (y1 <= y0) continue;
                const int degree = ((m - scale.root) % 12 + 12) % 12;
                const bool in = std::find (steps.begin(), steps.end(), degree) != steps.end();
                g.setColour (scale.type == 0 ? (isBlack (m) ? colours::laneAlt : colours::lane) : in ? colours::laneAlt : colours::lane.interpolatedWith (colours::bg, 0.6f));
                g.fillRect (juce::Rectangle<float> ((float) c.getX(), y0, (float) c.getWidth(), y1 - y0));
                if (h > 7.0f || degree == 0) { g.setColour (degree == 0 && scale.type != 0 ? colours::lineStrong.withAlpha (0.6f) : colours::line.withAlpha (0.6f)); g.fillRect ((float) c.getX(), y1 - 0.5f, (float) c.getWidth(), 0.7f); }
            }
        }

        void paintKeys (juce::Graphics& g) const
        {
            const auto c = canvas();
            const juce::Rectangle<int> area (0, c.getY(), keysWidth, c.getHeight());
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (area);
            g.setColour (colours::panelHi);
            g.fillRect (area);
            const float h = rowHeight();
            int sounding = -1;
            if (hooks.playhead && clip() != nullptr)
            {
                const double t = tonkori::spectral::TimeMap (*clip()).toRecording (hooks.playhead());
                for (size_t i = 0; i < list.size() && i < at.size(); ++i) if (t >= at[i].first && t < at[i].second) sounding = (int) std::lround (list[i].editedCentre());
            }
            const auto ivory = colours::lightTheme ? juce::Colour (0xfffbf9f2) : juce::Colour (0xffcfcbc0), ebony = colours::lightTheme ? juce::Colour (0xff3a3833) : juce::Colour (0xff24241f);
            for (int m = (int) std::floor (low); m <= (int) std::ceil (high); ++m)
            {
                const float y0 = yOf (m + 0.5), y1 = yOf (m - 0.5);
                const bool black = isBlack (m);
                auto col = black ? ebony : ivory;
                if (m == sounding) col = col.interpolatedWith (colours::warn, 0.45f);
                g.setColour (col);
                g.fillRect (juce::Rectangle<float> (0, y0, (float) keysWidth - (black ? 18.0f : 1.0f), y1 - y0).reduced (0, juce::jmin (0.5f, 0.1f * h)));
                if (m % 12 == 0 && h > 6.0f)
                {
                    g.setColour (juce::Colour (0xff1c1b18));
                    g.setFont (font (juce::jlimit (9.0f, 12.0f, h * 0.9f)));
                    g.drawText (notes::noteName (m), juce::Rectangle<float> (0, 0.5f * (y0 + y1) - 8.0f, (float) keysWidth - 6.0f, 16.0f), juce::Justification::centredRight);
                }
            }
            g.setColour (colours::line);
            g.fillRect (keysWidth - 1, area.getY(), 1, area.getHeight());
        }

        void paintRuler (juce::Graphics& g) const
        {
            const auto r = rulerArea();
            g.setColour (colours::panelHi);
            g.fillRect (r.withX (0).withWidth (getWidth()));
            auto* e = hooks.edit ? hooks.edit() : nullptr;
            if (e == nullptr) return;
            // the session's bars, as many as there is room for
            const auto& ts = e->tempoSequence;
            const auto c = canvas();
            g.setFont (font (11.0f));
            const auto first = ts.toBarsAndBeats (te::TimePosition::fromSeconds (v0));
            const double bar = juce::jmax (1.0e-3, ts.toTime ({ first.bars + 1, {} }).inSeconds() - ts.toTime ({ first.bars, {} }).inSeconds()), px = bar / juce::jmax (1.0e-9, v1 - v0) * c.getWidth();
            int every = 1;
            while (px * every < 52.0 && every < 4096) every *= 2;
            for (int b = first.bars / every * every; b < first.bars + 100000; b += every)
            {
                const double t = ts.toTime ({ b, {} }).inSeconds();
                if (t > v1) break;
                const float x = xOf (t);
                if (b < 0 || x < (float) c.getX() - 1.0f) continue;
                g.setColour (colours::lineStrong.withAlpha (0.7f));
                g.fillRect (x, (float) r.getY() + 5.0f, 1.0f, (float) r.getHeight() - 5.0f);
                g.setColour (colours::line.withAlpha (0.8f));
                g.fillRect (x, (float) c.getY(), 1.0f, (float) c.getHeight());
                g.setColour (colours::textFaint);
                g.drawText (juce::String (b + 1), juce::Rectangle<float> (x + 4.0f, (float) r.getY(), 46.0f, (float) r.getHeight()), juce::Justification::centredLeft);
            }
        }

        void paintNotes (juce::Graphics& g, te::AudioClipBase& cl)
        {
            const auto* a = analysis();
            const auto c = canvas().toFloat();
            const auto hue = hooks.hue ? hooks.hue (cl) : colours::trackColour (0);
            const auto body = hue.withAlpha (0.65f), quiet = hue.withAlpha (0.35f);
            const float h = rowHeight();
            const tonkori::spectral::TimeMap map (cl);
            const auto sx = [&] (double t) { return xOf (map.toSession (t)); };
            for (size_t i = 0; i < list.size() && i < at.size(); ++i)
            {
                const auto& n = list[i];
                float x0 = sx (at[i].first), x1 = sx (at[i].second);
                if (x0 > x1) std::swap (x0, x1);
                if (x1 < c.getX() || x0 > c.getRight()) continue;
                const float y = yOf (n.editedCentre()), w = x1 - x0;
                if (y < c.getY() - h || y > c.getBottom() + h) continue;
                const bool chosen = selection.count (n.id) > 0;
                // what it was, while it is dragged
                if (chosen && drag && drag->axis != 0)
                    if (const int k = indexOf (drag->before, n.id); k >= 0)
                    {
                        const auto& was = drag->before[(size_t) k];
                        float q0 = sx (was.editedStart()), q1 = sx (was.editedEnd());
                        if (q0 > q1) std::swap (q0, q1);
                        g.setColour (hue.withAlpha (0.5f));
                        g.drawRect (juce::Rectangle<float> (q0, yOf (was.editedCentre()) - 0.5f * h, juce::jmax (1.0f, q1 - q0), juce::jmax (2.0f, h)), 0.8f);
                    }
                if (w < 6.0f || h < 5.0f || a == nullptr)
                {
                    g.setColour (chosen ? colours::text : hue);
                    g.fillRect (juce::Rectangle<float> (x0, y - 0.75f, juce::jmax (1.0f, w), 1.5f));
                    continue;
                }
                // the body: as high as it is loud, a point across at the most
                const int f0 = juce::jmax (0, n.firstFrame), f1 = juce::jmin ((int) a->frames.size() - 1, n.lastFrame);
                const double stretch = (at[i].second - at[i].first) / juce::jmax (1.0e-6, n.end - n.start);
                const auto when = [&] (int f) { return at[i].first + juce::jlimit (0.0, n.end - n.start, a->frameTime (f) - n.start) * stretch; };
                const int skip = juce::jmax (1, (int) ((f1 - f0 + 1) / juce::jmax (1.0f, w)));
                std::vector<juce::Point<float>> top;
                const auto high_ = [&] (int f) { float l = -100; for (int q = f; q < juce::jmin (f1 + 1, f + skip); ++q) l = juce::jmax (l, a->frames[(size_t) q].levelDb); return 0.5f * h * juce::jlimit (0.16f, 0.94f, (l + (float) n.gainDb + 54.0f) / 46.0f); };
                for (int f = f0; f <= f1; f += skip) top.push_back ({ sx (when (f)), high_ (f) });
                if (top.empty()) continue;
                juce::Path p;
                p.startNewSubPath (map.reversed ? x1 : x0, y);
                for (auto& q : top) p.lineTo (q.x, y - q.y);
                p.lineTo (map.reversed ? x0 : x1, y);
                for (auto q = top.rbegin(); q != top.rend(); ++q) p.lineTo (q->x, y + q->y);
                p.closeSubPath();
                g.setColour (n.gainDb < -40.0 ? quiet : body);
                g.fillPath (p);
                g.setColour (hue);
                g.strokePath (p, juce::PathStrokeType (1.0f));
                if (chosen) { g.setColour (colours::text); g.strokePath (p, juce::PathStrokeType (1.6f)); }
                else if ((int) i == over) { g.setColour (colours::text.withAlpha (0.5f)); g.strokePath (p, juce::PathStrokeType (1.0f)); }
                // the pitch as it will sound
                if (w > 24.0f && h > 7.0f)
                {
                    auto& [slow, fast] = lines[i];
                    if (slow.empty()) notes::decompose (*a, n, slow, fast);
                    juce::Path line;
                    bool on = false;
                    const auto ink = colours::inkOn (hue, colours::lane.interpolatedWith (hue, 0.65f), 4.5f);
                    for (int f = f0; f <= f1; f += juce::jmax (1, skip / 2))
                    {
                        const auto k = (size_t) (f - n.firstFrame);
                        if (a->frames[(size_t) f].midi <= 0 || k >= slow.size()) { on = false; continue; }
                        const juce::Point<float> q (sx (when (f)), yOf (n.editedCentre() + n.driftAmount * slow[k] + n.modulationAmount * fast[k]));
                        if (on) line.lineTo (q); else { line.startNewSubPath (q); on = true; }
                    }
                    g.setColour (ink.withAlpha (0.85f));
                    g.strokePath (line, juce::PathStrokeType (1.3f));
                }
                // its name, where it does not lie on the line: over the note
                if (w > 34.0f && h > 11.0f)
                {
                    g.setColour (chosen ? colours::text : colours::textDim);
                    g.setFont (font (juce::jlimit (9.0f, 12.0f, 0.62f * h)));
                    g.drawText (notes::noteName (std::round (n.editedCentre())) + centsOf (n.editedCentre()), juce::Rectangle<float> (x0 + 3.0f, y - 0.5f * h - 13.0f, juce::jmax (60.0f, w), 13.0f), juce::Justification::centredLeft, false);
                }
                // changed: a mark at its head
                if (n.edited()) { g.setColour (colours::text); g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x0 + 1.0f, y + 0.5f * h + 3.0f })); }
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NotesEditor)
    };

    //==============================================================================
    /** The room under the arrangement it lies in, with a handle to make it higher. */
    class NotesDock : public juce::Component
    {
    public:
        explicit NotesDock (NotesEditor::Hooks h) : editor (std::move (h)) { addAndMakeVisible (handle); addAndMakeVisible (editor); handle.dock = this; }
        std::function<void (int)> onHeightChange;
        void resized() override { auto r = getLocalBounds(); handle.setBounds (r.removeFromTop (6)); editor.setBounds (r); }
        NotesEditor editor;

    private:
        struct Handle : public juce::Component
        {
            NotesDock* dock = nullptr;
            int from = 0;
            Handle() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (colours::panelHi);
                g.setColour (colours::lineStrong);
                g.drawHorizontalLine (0, 0.0f, (float) getWidth());
                g.setColour (colours::textFaint);
                g.fillRoundedRectangle (getLocalBounds().toFloat().withSizeKeepingCentre (36.0f, 2.0f), 1.0f);
            }
            void mouseDown (const juce::MouseEvent&) override { from = dock->getHeight(); }
            void mouseDrag (const juce::MouseEvent& e) override { if (dock->onHeightChange) dock->onHeightChange (from - e.getDistanceFromDragStartY()); }
        } handle;
    };
}

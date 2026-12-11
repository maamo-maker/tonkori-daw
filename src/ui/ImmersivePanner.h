#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../immersive/Panner.h"

namespace te = tracktion;

/*  Track > Tonkori Immersive > Panner... (phase 4): the selected object track's place in the room.

    - Three views, each with the output layout's speakers: from above (X across, Y front at the top), from the side
      (seen from the right: Y across, front on the right, Z up) and from behind (X across, Z up).
    - Drag the object in a view to move it on that view's two axes; drag a handle on a view's edge (X, Y or Z) to move
      one axis alone; Alt-drag from the object to size it. Each drag is one undo step and, in Touch, Latch, Write or
      Trim with the transport running, the engine records it on the position lanes.
    - Snap to Speakers: a drag that ends near a speaker lands exactly on it.
    - Sliders for X, Y, Z (Azimuth, Elevation, Distance for a polar object) and Size.
    - Write Orbit (round the room) and Write Spin (over the head) over the loop range, or the next 4 bars from the
      playhead.
    - While the transport runs, the views follow what the lanes play. */

namespace tonkori::ui
{
    class ImmersivePannerPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Hooks
        {
            std::function<te::Edit*()> edit;
            std::function<te::AudioTrack*()> selectedTrack;
        };

        enum ViewId { above = 0, side = 1, behind = 2 };

        explicit ImmersivePannerPanel (Hooks h) : hooks (std::move (h))
        {
            for (auto* c : std::initializer_list<juce::Component*> { &title, &count, &makeButton, &snapButton, &turns, &orbitButton, &spinButton })
                addAndMakeVisible (c);
            title.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            count.setJustificationType (juce::Justification::centredRight);
            makeButton.onClick = [this] { makeObjectNow(); };
            snapButton.setTooltip ("A drag that ends near a speaker lands exactly on it");
            for (int i : { 1, 2, 4, -1, -2 })
                turns.addItem (juce::String (std::abs (i)) + (std::abs (i) == 1 ? " turn" : " turns") + (i < 0 ? ", the other way" : ""), i + 10);
            turns.setSelectedId (11, juce::dontSendNotification);
            turns.setTooltip ("How many turns the orbit or the spin makes over the loop range");
            orbitButton.onClick = [this] { writeOrbitNow(); };
            spinButton.onClick = [this] { writeSpinNow(); };
            orbitButton.setTooltip ("A circle round the room's centre, at the object's distance and height, over the loop range (or the next 4 bars)");
            spinButton.setTooltip ("A circle over the listener's head (front, up, back, down) at the object's distance, over the loop range (or the next 4 bars)");

            for (int i = 0; i < 4; ++i)
            {
                auto& s = sliders[(size_t) i];
                s.setSliderStyle (juce::Slider::LinearHorizontal);
                s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
                s.onDragStart = [this, i] { beginDrag (i == 3 ? "Object Size" : "Move Object"); };
                s.onValueChange = [this, i] { sliderMoved (i); };
                s.onDragEnd = [this] { endDrag(); };
                addAndMakeVisible (s);
                labels[(size_t) i].setJustificationType (juce::Justification::centredRight);
                addAndMakeVisible (labels[(size_t) i]);
            }
            setSize (900, 520);
            startTimerHz (30);
            refresh();
        }

        //==============================================================================
        // what the window does, also for the robot
        te::AudioTrack* track() const { return hooks.selectedTrack ? hooks.selectedTrack() : nullptr; }
        bool hasObject() const { auto* t = track(); return t != nullptr && panner::objectOf (*t) != nullptr; }

        void makeObjectNow() { if (auto* t = track()) { panner::makeObject (*t); refresh(); } }
        void moveTo (const immersive::Position& p) { if (auto* t = track()) { panner::setPosition (*t, p); refresh(); } }
        void setSnap (bool on) { snapButton.setToggleState (on, juce::dontSendNotification); }

        /** The loop range, or the next 4 bars from the playhead. */
        te::TimeRange helperRange() const
        {
            auto* e = hooks.edit();
            if (e == nullptr) return {};
            auto& tc = e->getTransport();
            const auto loop = tc.getLoopRange();
            if (loop.getLength() > te::TimeDuration()) return loop;
            auto& ts = e->tempoSequence;
            const auto start = tc.getPosition();
            return { start, ts.toTime (ts.toBeats (start) + te::BeatDuration::fromBeats (4.0 * ts.getTimeSigAt (start).numerator)) };
        }

        int writeOrbitNow()
        {
            auto* t = track();
            if (t == nullptr || ! hasObject()) return 0;
            const auto p = cartesianNow (*t);
            const double r = std::sqrt (p.x * p.x + p.y * p.y);
            const double startAz = r > 1e-6 ? juce::radiansToDegrees (std::atan2 (-p.x, p.y)) : 0.0;
            const int n = panner::writeOrbit (*t, helperRange(), (double) (turns.getSelectedId() - 10), r > 1e-6 ? r : 1.0, startAz, p.z);
            refresh();
            return n;
        }

        int writeSpinNow()
        {
            auto* t = track();
            if (t == nullptr || ! hasObject()) return 0;
            const auto p = cartesianNow (*t);
            const double r = std::sqrt (p.y * p.y + p.z * p.z);
            const double start = r > 1e-6 ? juce::radiansToDegrees (std::atan2 (p.z, p.y)) : 0.0;
            const int n = panner::writeSpin (*t, helperRange(), (double) (turns.getSelectedId() - 10), r > 1e-6 ? r : 1.0, start, p.x);
            refresh();
            return n;
        }

        //==============================================================================
        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto top = r.removeFromTop (28);
            makeButton.setBounds (top.removeFromRight (130));
            top.removeFromRight (8);
            snapButton.setBounds (top.removeFromRight (150));
            top.removeFromRight (8);
            count.setBounds (top.removeFromRight (140));
            title.setBounds (top);
            r.removeFromTop (8);
            auto bottom = r.removeFromBottom (30);
            spinButton.setBounds (bottom.removeFromRight (120));
            bottom.removeFromRight (8);
            orbitButton.setBounds (bottom.removeFromRight (120));
            bottom.removeFromRight (8);
            turns.setBounds (bottom.removeFromRight (190));
            r.removeFromBottom (8);
            auto fields = r.removeFromBottom (4 * 26);
            for (int i = 0; i < 4; ++i)
            {
                auto row = fields.removeFromTop (26);
                labels[(size_t) i].setBounds (row.removeFromLeft (80));
                sliders[(size_t) i].setBounds (row.reduced (4, 2));
            }
            r.removeFromBottom (8);
            const int gap = 14;
            const int side = std::min (r.getHeight() - 16, (r.getWidth() - 2 * gap) / 3);
            for (int v = 0; v < 3; ++v)
            {
                views[(size_t) v] = r.removeFromLeft (side).withHeight (side).reduced (0, 0);
                r.removeFromLeft (gap);
            }
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            for (int v = 0; v < 3; ++v) drawView (g, (ViewId) v);
            if (! hasObject())
            {
                g.setColour (colours::textDim);
                g.setFont (juce::FontOptions (13.0f));
                const auto msg = track() == nullptr ? "Select a track to place it in the room."
                                                    : "This track isn't an object yet: press Make Object.";
                g.drawFittedText (msg, views[0].getUnion (views[2]).reduced (20), juce::Justification::centred, 2);
            }
        }

        void mouseDown (const juce::MouseEvent& m) override
        {
            auto* t = track();
            if (t == nullptr || ! hasObject()) return;
            for (int v = 0; v < 3; ++v)
            {
                const auto area = views[(size_t) v];
                if (! area.expanded (12).contains (m.getPosition())) continue;
                dragView = v;
                dragAxis = -1;
                if (m.position.y > area.getBottom() - 2) dragAxis = horizontalAxis ((ViewId) v);                 // the handle under the view
                else if (m.position.x > area.getRight() - 2) dragAxis = verticalAxis ((ViewId) v);                // the handle at its right
                else if (! area.contains (m.getPosition())) { dragView = -1; return; }
                sizing = m.mods.isAltDown() && dragAxis < 0;
                beginDrag (sizing ? "Object Size" : "Move Object");
                mouseDrag (m);
                return;
            }
        }

        void mouseDrag (const juce::MouseEvent& m) override
        {
            auto* t = track();
            if (t == nullptr || drag == nullptr || dragView < 0) return;
            const auto area = views[(size_t) dragView].toFloat();
            const double u = juce::jlimit (-1.0, 1.0, 2.0 * (m.position.x - area.getX()) / area.getWidth() - 1.0);
            const double v = juce::jlimit (-1.0, 1.0, 1.0 - 2.0 * (m.position.y - area.getY()) / area.getHeight());
            auto p = cartesianNow (*t);
            if (sizing)
            {
                double c[3] = { p.x, p.y, p.z };
                const double du = u - c[horizontalAxis ((ViewId) dragView)], dv = v - c[verticalAxis ((ViewId) dragView)];
                drag->resize (std::sqrt (du * du + dv * dv));
                refresh();
                return;
            }
            double c[3] = { p.x, p.y, p.z };
            const int ha = horizontalAxis ((ViewId) dragView), va = verticalAxis ((ViewId) dragView);
            if (dragAxis < 0 || dragAxis == ha) c[ha] = u;
            if (dragAxis < 0 || dragAxis == va) c[va] = v;
            auto target = panner::isPolar (*t) ? panner::toPolar (c[0], c[1], c[2]) : immersive::Position {};
            if (! panner::isPolar (*t)) { target.cartesian = true; target.x = c[0]; target.y = c[1]; target.z = c[2]; }
            snapped.clear();
            if (snapButton.getToggleState())
                if (auto* e = hooks.edit())
                    if (auto s = panner::snapToSpeaker (*e, target, 0.15)) { target = s->first; snapped = s->second; }
            drag->move (target);
            refresh();
        }

        void mouseUp (const juce::MouseEvent&) override { endDrag(); dragView = -1; sizing = false; snapped.clear(); }

    private:
        Hooks hooks;
        juce::Label title, count;
        juce::TextButton makeButton { "Make Object" }, orbitButton { "Write Orbit" }, spinButton { "Write Spin" };
        juce::ToggleButton snapButton { "Snap to Speakers" };
        juce::ComboBox turns;
        std::array<juce::Slider, 4> sliders;
        std::array<juce::Label, 4> labels;
        std::array<juce::Rectangle<int>, 3> views;
        std::unique_ptr<panner::Drag> drag;
        int dragView = -1, dragAxis = -1;
        bool sizing = false, updating = false;
        juce::String snapped;
        juce::uint32 lastPaint = 0;

        static int horizontalAxis (ViewId v) { return v == side ? 1 : 0; }      // X across, except the side view's Y
        static int verticalAxis (ViewId v)   { return v == above ? 1 : 2; }     // Y up from above, Z up otherwise

        static immersive::Position cartesianNow (te::AudioTrack& t)
        {
            auto p = panner::position (t);
            if (! p.cartesian) panner::polarToXyz (p.azimuth, p.elevation, p.distance, p.x, p.y, p.z);
            return p;
        }

        void beginDrag (const juce::String& name)
        {
            if (auto* t = track(); t != nullptr && hasObject() && drag == nullptr) drag = std::make_unique<panner::Drag> (*t, name);
        }
        void endDrag() { drag = nullptr; refresh(); }

        void sliderMoved (int i)
        {
            if (updating) return;
            auto* t = track();
            if (t == nullptr || ! hasObject()) return;
            const bool oneShot = drag == nullptr;            // typed into the box, or a click: its own undo step
            if (oneShot) beginDrag (i == 3 ? "Object Size" : "Move Object");
            if (drag == nullptr) return;
            const double v = sliders[(size_t) i].getValue();
            if (i == 3) drag->resize (v);
            else
            {
                auto p = panner::position (*t);
                if (p.cartesian) (i == 0 ? p.x : i == 1 ? p.y : p.z) = v;
                else (i == 0 ? p.azimuth : i == 1 ? p.elevation : p.distance) = v;
                drag->move (p);
            }
            if (oneShot) endDrag();
        }

        void drawView (juce::Graphics& g, ViewId id)
        {
            const auto view = views[(size_t) id];
            if (view.isEmpty()) return;
            const auto vf = view.toFloat();
            g.setColour (colours::lane);
            g.fillRect (vf);
            g.setColour (colours::line);
            g.drawRect (vf, 1.0f);
            g.drawLine (vf.getCentreX(), vf.getY(), vf.getCentreX(), vf.getBottom(), 0.5f);
            g.drawLine (vf.getX(), vf.getCentreY(), vf.getRight(), vf.getCentreY(), 0.5f);
            g.setColour (colours::textFaint);
            g.setFont (juce::FontOptions (11.0f));
            const char* names[] { "From above: front at the top", "From the side: front on the right", "From behind: up at the top" };
            g.drawText (names[id], view.reduced (6).removeFromTop (14), juce::Justification::topLeft);
            const char* ends[3][2] { { "L", "R" }, { "Back", "Front" }, { "L", "R" } };
            auto foot = view.reduced (6).removeFromBottom (14);
            g.drawText (ends[id][0], foot, juce::Justification::bottomLeft);
            g.drawText (ends[id][1], foot, juce::Justification::bottomRight);

            const int ha = horizontalAxis (id), va = verticalAxis (id);
            auto toPx = [&] (double u, double v) { return juce::Point<float> (vf.getX() + (float) ((u + 1.0) * 0.5) * vf.getWidth(), vf.getY() + (float) ((1.0 - v) * 0.5) * vf.getHeight()); };
            if (auto* e = hooks.edit())
                for (auto& s : panner::speakerSpots (*e))
                {
                    const double c[3] = { s.x, s.y, s.z };
                    g.setColour (s.label == snapped ? colours::play : colours::textDim);
                    g.fillRect (juce::Rectangle<float> (7.0f, 7.0f).withCentre (toPx (c[ha], c[va])));
                }

            auto* t = track();
            if (t == nullptr || ! hasObject()) return;
            const auto p = cartesianNow (*t);
            const double c[3] = { p.x, p.y, p.z };
            const auto at = toPx (c[ha], c[va]);
            const float ring = (float) panner::size (*t) * vf.getWidth() * 0.5f;
            if (ring > 1.0f)
            {
                g.setColour (colours::lightEdge);
                g.drawEllipse (juce::Rectangle<float> (ring * 2.0f, ring * 2.0f).withCentre (at), 1.0f);
            }
            // the axis handles: under the view for its horizontal axis, at its right for its vertical one
            const char* axisName[] { "X", "Y", "Z" };
            g.setColour (colours::textDim);
            juce::Path hx, hy;
            hx.addTriangle (at.x - 6.0f, vf.getBottom() + 10.0f, at.x + 6.0f, vf.getBottom() + 10.0f, at.x, vf.getBottom() + 1.0f);
            hy.addTriangle (vf.getRight() + 10.0f, at.y - 6.0f, vf.getRight() + 10.0f, at.y + 6.0f, vf.getRight() + 1.0f, at.y);
            g.fillPath (hx);
            g.fillPath (hy);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (axisName[ha], juce::Rectangle<float> (12.0f, 10.0f).withCentre ({ at.x + 12.0f, vf.getBottom() + 6.0f }), juce::Justification::centred);
            g.drawText (axisName[va], juce::Rectangle<float> (12.0f, 10.0f).withCentre ({ vf.getRight() + 6.0f, at.y - 12.0f }), juce::Justification::centred);
            g.setColour (drag != nullptr ? colours::playhead : colours::text);
            g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (at));
        }

        void refresh()
        {
            auto* t = track();
            const bool obj = hasObject();
            title.setText (t == nullptr ? juce::String ("No track selected") : t->getName() + (obj ? juce::String (" (object)") : juce::String()),
                           juce::dontSendNotification);
            makeButton.setVisible (! obj);
            makeButton.setEnabled (t != nullptr);
            for (auto* b : { &orbitButton, &spinButton }) b->setEnabled (obj);
            if (auto* e = hooks.edit())
                count.setText (juce::String (panner::numObjects (*e)) + " of " + juce::String (immersive::defaultObjectLimit) + " objects", juce::dontSendNotification);

            const bool polar = obj && panner::isPolar (*t);
            const char* names[2][4] = { { "X", "Y", "Z", "Size" }, { "Azimuth", "Elevation", "Distance", "Size" } };
            const double lo[2][4] = { { -1, -1, -1, 0 }, { -180, -90, 0, 0 } }, hi[2][4] = { { 1, 1, 1, 1 }, { 180, 90, 1, 1 } };
            const juce::ScopedValueSetter<bool> svs (updating, true);
            const auto p = obj ? panner::position (*t) : immersive::Position();
            const double sz = obj ? panner::size (*t) : 0.0;
            const double vals[2][4] = { { p.x, p.y, p.z, sz }, { p.azimuth, p.elevation, p.distance, sz } };
            for (int i = 0; i < 4; ++i)
            {
                labels[(size_t) i].setText (names[polar][i], juce::dontSendNotification);
                auto& s = sliders[(size_t) i];
                s.setEnabled (obj);
                s.setRange (lo[polar][i], hi[polar][i], 0.001);
                if (! s.isMouseButtonDown()) s.setValue (vals[polar][i], juce::dontSendNotification);
            }
            repaint();
        }

        void timerCallback() override
        {
            // while the transport plays or a drag is on, follow the object; otherwise a few times a second (a session or
            // selection change)
            auto* e = hooks.edit();
            const bool live = (e != nullptr && e->getTransport().isPlaying()) || drag != nullptr;
            const auto now = juce::Time::getMillisecondCounter();
            if (live || now - lastPaint > 300) { lastPaint = now; refresh(); }
        }
    };
}

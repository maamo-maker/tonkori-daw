#pragma once

#include <JuceHeader.h>
#include "../immersive/PannerExtras.h"
#include "../model/AutoModes.h"

namespace te = tracktion;

/*  Tonkori Immersive, phase 4 (Build 54, main line): the 3D panner, the Object plug-in's window.

    Three views of the room (BS.2127's allocentric cube, -1 to 1): Top (X to the right, Y to the front, up the
    screen), Front (X, Z up) and Side (Y to the front, to the right; Z up). The output layout's speakers are drawn where
    the renderer has them; the object is a handle with a ring for its size. Dragging a handle moves the object in the
    view's two axes: one Undo step a drag, and a touch of those lanes for the automation mode (Touch, Latch, Write and
    Trim record it while playing; Read plays the lanes). Snap to Speakers puts it on the nearest speaker within reach.
    Size is a slider. Orbit... and Spin... write movement into the lanes over the time selection (or eight seconds
    from the cursor), one Undo step each. The readout gives X, Y, Z, the direction and distance, and the speaker nearest.

    Lane C's follow-up: under each view and at its right, a handle for the view's horizontal and vertical axis (X, Y or
    Z) moves the object along that axis alone; Alt-drag from the object sizes it (the ring follows the mouse); a polar
    object (an imported one) also shows Azimuth, Elevation and Distance, to drag or type. Each is one Undo step and a
    touch of the lanes it moves, as a drag in a view is. */

namespace tonkori::ui
{
    class ImmersivePanner : public te::Plugin::EditorComponent, private juce::Timer
    {
    public:
        using Object = tonkori::immersive::engine::ObjectPlugin;
        using V3 = tonkori::immersive::panner::V3;

        /** The span the helpers write over: the time selection, or eight seconds from the cursor. */
        static inline std::function<te::TimeRange (te::Edit&)> helperRange;

        explicit ImmersivePanner (Object& o) : keepAlive (&o), object (&o)
        {
            setComponentID ("immersive.panner");
            for (int v = 0; v < 3; ++v) { views[v].owner = this; views[v].kind = v; addAndMakeVisible (views[v]); }
            addAndMakeVisible (readout);
            readout.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (sizeLabel);
            sizeLabel.setText ("Size", juce::dontSendNotification);
            addAndMakeVisible (size);
            size.setRange (0.0, 1.0, 0.001);
            size.setSliderStyle (juce::Slider::LinearHorizontal);
            size.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
            size.onDragStart = [this] { beginSize(); };
            size.onValueChange = [this]
            {
                if (object == nullptr || updating) return;
                if (! sizeDragging) object->edit.getUndoManager().beginNewTransaction ("Panner: size");
                tonkori::immersive::panner::setSize (*object, size.getValue(), sizeDragging ? nullptr : &object->edit.getUndoManager());
            };
            size.onDragEnd = [this] { endSize(); };
            addAndMakeVisible (snapToSpeakers);
            snapToSpeakers.setButtonText ("Snap to Speakers");
            addAndMakeVisible (modeLabel);
            modeLabel.setText ("Automation", juce::dontSendNotification);
            addAndMakeVisible (mode);
            for (int m = 0; m < 5; ++m) mode.addItem (tonkori::automodes::modeName ((tonkori::automodes::Mode) m), m + 1);
            mode.onChange = [this] { if (object && ! updating) tonkori::automodes::setMode (object->edit, (tonkori::automodes::Mode) (mode.getSelectedId() - 1)); };
            const char* polarNames[] { "Azimuth", "Elevation", "Distance" };
            const double polarLo[] { -180.0, -90.0, 0.0 }, polarHi[] { 180.0, 90.0, 1.0 };
            for (int i = 0; i < 3; ++i)
            {
                auto& sl = polar[(size_t) i];
                sl.setRange (polarLo[i], polarHi[i], i == 2 ? 0.001 : 0.1);
                sl.setSliderStyle (juce::Slider::LinearHorizontal);
                sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
                sl.onDragStart = [this] { begin (3); polarDragging = true; };
                sl.onValueChange = [this] { polarMoved(); };
                sl.onDragEnd = [this] { polarDragging = false; end (3); };
                addChildComponent (sl);
                polarLabels[(size_t) i].setText (polarNames[i], juce::dontSendNotification);
                polarLabels[(size_t) i].setJustificationType (juce::Justification::centredRight);
                addChildComponent (polarLabels[(size_t) i]);
            }
            addAndMakeVisible (orbit);
            orbit.setButtonText ("Orbit...");
            orbit.onClick = [this] { askHelper (false); };
            addAndMakeVisible (spin);
            spin.setButtonText ("Spin...");
            spin.onClick = [this] { askHelper (true); };
            setSize (900, 420);
            refresh();
            startTimerHz (30);
        }
        ~ImmersivePanner() override { stopTimer(); }

        bool allowWindowResizing() override { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return &constrainer; }
        bool isEditorResizable() override { return true; }

        //==============================================================================
        /** The object's position now (its lanes', when they have points and the transport is playing them). */
        V3 position() const
        {
            if (object == nullptr) return {};
            return { object->xParam->getCurrentValue(), object->yParam->getCurrentValue(), object->zParam->getCurrentValue() };
        }

        /** A drag's whole step, as the mouse does it in a view: one Undo step, a touch of the view's lanes. */
        void place (int view, V3 p)
        {
            begin (view);
            moveTo (view, p);
            end (view);
        }

        void setSnap (bool on) { snapToSpeakers.setToggleState (on, juce::dontSendNotification); }

        /** A drag of a view's handle, as the mouse does it: the object moved along `axis` (0 X, 1 Y, 2 Z) alone. */
        void placeAlong (int view, int axis, double value)
        {
            const auto now = position();
            V3 to = now;
            (axis == 0 ? to.x : axis == 1 ? to.y : to.z) = value;
            begin (view);
            moveTo (view, tonkori::immersive::panner::alongAxis (now, to, axis));
            end (view);
        }

        /** An Alt-drag from the object, as the mouse does it: the size, one Undo step. */
        void sizeBy (double v) { beginSize(); sizeTo (v); endSize(); }

        /** Azimuth, elevation and distance typed in (a polar object's fields): one Undo step. */
        void setPolarFields (double azimuth, double elevation, double distance)
        {
            if (object == nullptr) return;
            object->edit.getUndoManager().beginNewTransaction ("Panner: move");
            tonkori::immersive::panner::setPolar (*object, azimuth, elevation, distance, &object->edit.getUndoManager());
            refresh();
        }

        /** True when the object is polar (the scene keeps it so) and the window shows its azimuth, elevation and distance. */
        bool polarShown() const { return polar[0].isVisible(); }
        void refreshNow() { refresh(); }

        /** Writes an orbit or a spin with the helpers' defaults (the robot's and the dialog's last values). */
        void writeHelper (bool isSpin, const tonkori::immersive::panner::Orbit& o)
        {
            if (object == nullptr) return;
            auto& um = object->edit.getUndoManager();
            um.beginNewTransaction (isSpin ? "Panner: spin" : "Panner: orbit");
            const auto range = helperRange ? helperRange (object->edit) : te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (8.0));
            if (isSpin) tonkori::immersive::panner::writeSpin (*object, range, o.cycles, o.clockwise, &um);
            else tonkori::immersive::panner::writeOrbit (*object, range, o, &um);
            lastOrbit = o;
            refresh();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            auto bottom = r.removeFromBottom (28);
            auto controls = r.removeFromBottom (32);
            if (polar[0].isVisible())
            {
                auto row = r.removeFromBottom (30);
                const int w3 = row.getWidth() / 3;
                for (int i = 0; i < 3; ++i)
                {
                    auto cell = row.removeFromLeft (w3);
                    polarLabels[(size_t) i].setBounds (cell.removeFromLeft (70));
                    polar[(size_t) i].setBounds (cell.reduced (4, 3));
                }
            }
            readout.setBounds (bottom);
            controls.removeFromTop (4);
            sizeLabel.setBounds (controls.removeFromLeft (36));
            size.setBounds (controls.removeFromLeft (220));
            controls.removeFromLeft (10);
            snapToSpeakers.setBounds (controls.removeFromLeft (140));
            modeLabel.setBounds (controls.removeFromLeft (80));
            mode.setBounds (controls.removeFromLeft (100));
            controls.removeFromLeft (10);
            orbit.setBounds (controls.removeFromLeft (80));
            controls.removeFromLeft (6);
            spin.setBounds (controls.removeFromLeft (80));
            const int w = (r.getWidth() - 16) / 3;
            for (int v = 0; v < 3; ++v) { views[v].setBounds (r.removeFromLeft (w)); r.removeFromLeft (8); }
        }

        void paint (juce::Graphics& g) override { g.fillAll (findColour (juce::ResizableWindow::backgroundColourId)); }

    private:
        te::Plugin::Ptr keepAlive;
        Object* object = nullptr;
        juce::Label readout, sizeLabel, modeLabel;
        juce::Slider size;
        juce::ToggleButton snapToSpeakers;
        juce::ComboBox mode;
        juce::TextButton orbit, spin;
        juce::ComponentBoundsConstrainer constrainer;
        bool updating = false, sizeDragging = false, polarDragging = false;
        std::array<juce::Slider, 3> polar;               // a polar object's azimuth, elevation and distance
        std::array<juce::Label, 3> polarLabels;
        tonkori::immersive::panner::Orbit lastOrbit;
        tonkori::paramundo::Gesture moveGestures[3], sizeGesture;     // a drag: one undoable step from where it began

        //==============================================================================
        struct View : public juce::Component
        {
            ImmersivePanner* owner = nullptr;
            int kind = 0;           // 0 top (x, y), 1 front (x, z), 2 side (y, z)
            int axisDrag = -1;      // a handle's drag: the one axis it moves
            bool sizing = false;    // an Alt-drag: the size

            int horizontalAxis() const { return kind == 2 ? 1 : 0; }
            int verticalAxis() const   { return kind == 0 ? 1 : 2; }
            /** A point on screen in the view's two room axes, unclamped. */
            juce::Point<double> toRoom (juce::Point<float> s) const
            {
                const auto r = room();
                return { (double) ((s.x - r.getX()) / r.getWidth()) * 2.0 - 1.0, (double) ((r.getBottom() - s.y) / r.getHeight()) * 2.0 - 1.0 };
            }

            juce::Rectangle<float> room() const
            {
                auto b = getLocalBounds().toFloat().reduced (10.0f).withTrimmedTop (16.0f);
                const float s = std::min (b.getWidth(), b.getHeight());
                return b.withSizeKeepingCentre (s, s);
            }
            static const char* name (int k) { static const char* n[] { "Top", "Front", "Side" }; return n[k]; }
            // the view's horizontal and vertical room axes
            juce::Point<double> axes (V3 p) const
            {
                if (kind == 0) return { p.x, p.y };
                if (kind == 1) return { p.x, p.z };
                return { p.y, p.z };
            }
            juce::Point<float> toScreen (V3 p) const
            {
                const auto a = axes (p);
                const auto r = room();
                return { r.getX() + (float) ((a.x + 1.0) * 0.5) * r.getWidth(), r.getBottom() - (float) ((a.y + 1.0) * 0.5) * r.getHeight() };
            }
            V3 fromScreen (juce::Point<float> s, V3 keep) const
            {
                const auto r = room();
                const double h = juce::jlimit (-1.0, 1.0, (double) ((s.x - r.getX()) / r.getWidth()) * 2.0 - 1.0);
                const double v = juce::jlimit (-1.0, 1.0, (double) ((r.getBottom() - s.y) / r.getHeight()) * 2.0 - 1.0);
                if (kind == 0) return { h, v, keep.z };
                if (kind == 1) return { h, keep.y, v };
                return { keep.x, h, v };
            }

            void paint (juce::Graphics& g) override
            {
                const auto r = room();
                const auto text = findColour (juce::Label::textColourId);
                const auto back = findColour (juce::ResizableWindow::backgroundColourId);
                g.setColour (back.darker (0.08f));
                g.fillRect (r);
                g.setColour (text.withAlpha (0.35f));
                g.drawRect (r, 1.0f);
                g.setColour (text.withAlpha (0.15f));
                g.drawLine (r.getCentreX(), r.getY(), r.getCentreX(), r.getBottom(), 1.0f);
                g.drawLine (r.getX(), r.getCentreY(), r.getRight(), r.getCentreY(), 1.0f);
                g.setColour (text);
                g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
                static const char* hint[] { "front up the screen, right to the right", "seen from the front, up is up", "seen from the right, front to the right" };
                g.drawText (juce::String (name (kind)), getLocalBounds().removeFromTop (16).withTrimmedLeft (10), juce::Justification::centredLeft);
                g.setFont (juce::FontOptions (11.0f));
                g.setColour (text.withAlpha (0.6f));
                g.drawText (hint[kind], getLocalBounds().removeFromTop (16).withTrimmedLeft (56), juce::Justification::centredLeft);
                if (owner == nullptr || owner->object == nullptr) return;
                // the speakers, where the renderer has them; speakers on one spot of this view share one label
                const auto layout = tonkori::immersive::scene::outputLayout (owner->object->edit);
                std::vector<std::pair<juce::Point<float>, juce::StringArray>> spots;
                for (auto& s : layout.speakers)
                {
                    if (s.lfe) continue;
                    const auto p = toScreen (tonkori::immersive::panner::speakerPosition (s));
                    auto it = std::find_if (spots.begin(), spots.end(), [p] (auto& x) { return x.first.getDistanceFrom (p) < 3.0f; });
                    if (it == spots.end()) spots.push_back ({ p, juce::StringArray { s.label } });
                    else it->second.add (s.label);
                }
                g.setFont (juce::FontOptions (10.5f));
                for (auto& [p, labels] : spots)
                {
                    g.setColour (juce::Colour (0xffe07a1f));
                    g.fillRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre (p));
                    const auto words = labels.joinIntoString (" ");
                    const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), words) + 6.0f;
                    // inside the room: below a speaker on the top edge, above one elsewhere, kept within the view
                    auto box = juce::Rectangle<float> (w, 13.0f).withCentre (p.translated (0.0f, p.y < r.getY() + 14.0f ? 12.0f : -12.0f));
                    box = box.constrainedWithin (r.expanded (2.0f));
                    g.setColour (text.withAlpha (0.85f));
                    g.drawText (words, box, juce::Justification::centred);
                }
                // the object and its size
                const auto pos = owner->position();
                const auto c = toScreen (pos);
                const float sz = owner->object->sizeParam->getCurrentValue() * r.getWidth() * 0.5f;
                const auto accent = juce::Colour (0xff2f7fd0);
                if (sz > 0.5f) { g.setColour (accent.withAlpha (0.2f)); g.fillEllipse (juce::Rectangle<float> (sz * 2.0f, sz * 2.0f).withCentre (c)); }
                g.setColour (accent);
                g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (c));
                g.setColour (juce::Colours::white);
                g.drawEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (c), 2.0f);
                // the handles: under the room for its horizontal axis, at its right for its vertical one
                static const char* axisName[] { "X", "Y", "Z" };
                g.setColour (text.withAlpha (axisDrag >= 0 ? 0.95f : 0.6f));
                juce::Path h, v;
                h.addTriangle (c.x - 6.0f, r.getBottom() + 9.0f, c.x + 6.0f, r.getBottom() + 9.0f, c.x, r.getBottom() + 1.5f);
                v.addTriangle (r.getRight() + 9.0f, c.y - 6.0f, r.getRight() + 9.0f, c.y + 6.0f, r.getRight() + 1.5f, c.y);
                g.fillPath (h);
                g.fillPath (v);
                g.setFont (juce::FontOptions (9.5f));
                // each letter beside its handle, on the side away from the view's edge so it is never cut off
                const float hx = c.x + 16.0f > (float) getWidth() ? c.x - 11.0f : c.x + 11.0f;
                const float vy = c.y - 16.0f < 0.0f ? c.y + 11.0f : c.y - 11.0f;
                g.drawText (axisName[horizontalAxis()], juce::Rectangle<float> (10.0f, 9.0f).withCentre ({ hx, r.getBottom() + 5.0f }), juce::Justification::centred);
                g.drawText (axisName[verticalAxis()], juce::Rectangle<float> (10.0f, 9.0f).withCentre ({ r.getRight() + 5.0f, vy }), juce::Justification::centred);
            }

            V3 target (const juce::MouseEvent& e) const
            {
                const auto keep = owner->position();
                const auto p = fromScreen (e.position, keep);
                return axisDrag >= 0 ? tonkori::immersive::panner::alongAxis (keep, p, axisDrag) : p;
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                if (owner == nullptr || owner->object == nullptr) return;
                const auto r = room();
                axisDrag = -1;
                sizing = false;
                if (e.position.y > r.getBottom() + 1.0f && e.position.x >= r.getX() - 8.0f && e.position.x <= r.getRight() + 8.0f) axisDrag = horizontalAxis();
                else if (e.position.x > r.getRight() + 1.0f && e.position.y >= r.getY() - 8.0f && e.position.y <= r.getBottom() + 8.0f) axisDrag = verticalAxis();
                else if (e.mods.isAltDown()) { sizing = true; owner->beginSize(); mouseDrag (e); return; }
                owner->begin (kind);
                owner->moveTo (kind, target (e));
            }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (owner == nullptr || owner->object == nullptr) return;
                if (sizing) { owner->sizeTo (tonkori::immersive::panner::sizeFromDrag (axes (owner->position()), toRoom (e.position))); return; }
                owner->moveTo (kind, target (e));
            }
            void mouseUp (const juce::MouseEvent&) override
            {
                if (owner == nullptr) return;
                if (sizing) owner->endSize(); else owner->end (kind);
                sizing = false;
                axisDrag = -1;
                repaint();
            }
        };
        View views[3];

        std::vector<te::AutomatableParameter*> paramsOf (int view) const
        {
            if (object == nullptr) return {};
            if (view == 0) return { object->xParam.get(), object->yParam.get() };
            if (view == 1) return { object->xParam.get(), object->zParam.get() };
            if (view == 3) return { object->xParam.get(), object->yParam.get(), object->zParam.get() };   // the polar fields
            return { object->yParam.get(), object->zParam.get() };
        }

        // the size: a drag of the slider or an Alt-drag in a view, one Undo step and a touch of the Size lane
        void beginSize()
        {
            if (object == nullptr || sizeDragging) return;
            object->edit.getUndoManager().beginNewTransaction ("Panner: size");
            object->sizeParam->parameterChangeGestureBegin();
            sizeGesture.begin (*object->sizeParam);
            sizeDragging = true;
        }
        void sizeTo (double v)
        {
            if (object == nullptr) return;
            tonkori::immersive::panner::setSize (*object, v, sizeDragging ? nullptr : &object->edit.getUndoManager());
            refresh();
        }
        void endSize()
        {
            if (object == nullptr || ! sizeDragging) return;
            sizeDragging = false;
            object->sizeParam->parameterChangeGestureEnd();
            sizeGesture.end (object->edit.getUndoManager());
        }

        bool isPolar() const
        {
            auto* t = object != nullptr ? object->getOwnerTrack() : nullptr;
            return t != nullptr && ! tonkori::immersive::scene::objectMeta (object->edit, t->itemID).position.cartesian;
        }

        void polarMoved()
        {
            if (object == nullptr || updating) return;
            const double az = polar[0].getValue(), el = polar[1].getValue(), d = polar[2].getValue();
            if (polarDragging) { tonkori::immersive::panner::setPolar (*object, az, el, d, nullptr); refresh(); }
            else setPolarFields (az, el, d);
        }
        void begin (int view)
        {
            if (object == nullptr) return;
            object->edit.getUndoManager().beginNewTransaction ("Panner: move");
            for (auto* p : paramsOf (view)) p->parameterChangeGestureBegin();     // a touch, for the automation mode
            moveGestures[0].begin (*object->xParam);
            moveGestures[1].begin (*object->yParam);
            moveGestures[2].begin (*object->zParam);
        }
        void moveTo (int, V3 p)
        {
            if (object == nullptr) return;
            if (snapToSpeakers.getToggleState())
                p = tonkori::immersive::panner::snap (tonkori::immersive::scene::outputLayout (object->edit), p, 0.2);
            tonkori::immersive::panner::setPosition (*object, p.x, p.y, p.z, nullptr);    // the drag's steps: one undo step at its end
            refresh();
        }
        void end (int view)
        {
            if (object == nullptr) return;
            for (auto* p : paramsOf (view)) p->parameterChangeGestureEnd();
            for (auto& g : moveGestures) g.end (object->edit.getUndoManager());
        }

        void askHelper (bool isSpin)
        {
            auto* aw = new juce::AlertWindow (isSpin ? "Spin" : "Orbit",
                                              isSpin ? "Turns the object from where it is, keeping its distance and height, over the time selection (or eight seconds from the cursor)."
                                                     : "A circle around the room's centre, over the time selection (or eight seconds from the cursor). The X, Y and Z lanes' points there are replaced.",
                                              juce::MessageBoxIconType::NoIcon);
            if (! isSpin)
            {
                aw->addTextEditor ("radius", juce::String (lastOrbit.radius, 2), "Radius (0 to 1)");
                aw->addTextEditor ("from", juce::String (lastOrbit.startAzimuth, 1), "Start azimuth (degrees, 0 front, 90 left)");
                aw->addTextEditor ("height", juce::String (lastOrbit.height, 2), "Height (Z, -1 to 1)");
            }
            aw->addTextEditor ("turns", juce::String (lastOrbit.cycles, 2), "Turns");
            aw->addComboBox ("way", { "Anticlockwise (to the left)", "Clockwise (to the right)" }, "Direction, seen from above");
            aw->getComboBoxComponent ("way")->setSelectedItemIndex (lastOrbit.clockwise ? 1 : 0, juce::dontSendNotification);
            aw->addButton ("Write", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<ImmersivePanner> safe (this);
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw, isSpin] (int r)
            {
                if (r == 0 || safe == nullptr) return;
                auto o = safe->lastOrbit;
                if (! isSpin)
                {
                    o.radius = juce::jlimit (0.0, 1.0, aw->getTextEditorContents ("radius").getDoubleValue());
                    o.startAzimuth = aw->getTextEditorContents ("from").getDoubleValue();
                    o.height = juce::jlimit (-1.0, 1.0, aw->getTextEditorContents ("height").getDoubleValue());
                }
                o.cycles = std::max (0.01, aw->getTextEditorContents ("turns").getDoubleValue());
                o.clockwise = aw->getComboBoxComponent ("way")->getSelectedItemIndex() == 1;
                safe->writeHelper (isSpin, o);
            }), true);
        }

        void refresh()
        {
            if (object == nullptr) return;
            const juce::ScopedValueSetter<bool> svs (updating, true);
            const auto p = position();
            size.setValue (object->sizeParam->getCurrentValue(), juce::dontSendNotification);
            mode.setSelectedId ((int) tonkori::automodes::mode (object->edit) + 1, juce::dontSendNotification);
            const double dist = std::sqrt (p.x * p.x + p.y * p.y + p.z * p.z);
            const double az = juce::radiansToDegrees (std::atan2 (-p.x, p.y));
            const double el = dist > 0 ? juce::radiansToDegrees (std::asin (juce::jlimit (-1.0, 1.0, p.z / dist))) : 0.0;
            bool near = false;
            juce::String label;
            tonkori::immersive::panner::snap (tonkori::immersive::scene::outputLayout (object->edit), p, 10.0, &near, &label);
            readout.setText ("X " + juce::String (p.x, 3) + "   Y " + juce::String (p.y, 3) + "   Z " + juce::String (p.z, 3) + "      azimuth "
                                 + juce::String (az, 1) + " deg, elevation " + juce::String (el, 1) + " deg, distance " + juce::String (dist, 2)
                                 + (near ? "      nearest speaker " + label : juce::String()), juce::dontSendNotification);
            const bool showPolar = isPolar();
            if (showPolar != polar[0].isVisible())
            {
                for (auto& sl : polar) sl.setVisible (showPolar);
                for (auto& l : polarLabels) l.setVisible (showPolar);
                resized();
            }
            if (showPolar)
            {
                const auto pp = tonkori::immersive::panner::toPolar (p);
                const double vals[] { pp.azimuth, pp.elevation, pp.distance };
                for (int i = 0; i < 3; ++i) if (! polar[(size_t) i].isMouseButtonDown()) polar[(size_t) i].setValue (vals[i], juce::dontSendNotification);
            }
            for (auto& v : views) v.repaint();
        }

        void timerCallback() override { refresh(); }
    };
}

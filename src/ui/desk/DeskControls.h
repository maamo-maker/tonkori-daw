#pragma once

#include "DeskLook.h"

/*  The mixer's live pieces (Build 67): what a strip's parts are made of on screen. The strip paints itself from
    its model with the painters in DeskLook.h; these give the parts their hands (clicks, drags, typing) and draw
    only what they own: the meter, a desk button. */

namespace tonkori::ui::desk
{
    /** A slider or button the strip draws itself: this look paints nothing, and gives a fader its cap's overhang
        (so the value under the cap is the value the strip draws). */
    class InvisibleLook : public juce::LookAndFeel_V4
    {
    public:
        void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override {}
        void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override {}
        int getSliderThumbRadius (juce::Slider&) override { return sizes::capHeight / 2; }
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override {}
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
        void drawLabel (juce::Graphics& g, juce::Label& l) override
        {
            if (l.isBeingEdited()) juce::LookAndFeel_V4::drawLabel (g, l);
        }
        juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
        {
            juce::Slider::SliderLayout layout;
            layout.sliderBounds = s.getLocalBounds();
            return layout;
        }

        static InvisibleLook& get() { static InvisibleLook l; return l; }
    };

    /** A part that only takes a click (the routing well, an empty insert slot, the fold arrow). */
    class HitArea : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit HitArea (const juce::String& id = {}) { setComponentID (id); setWantsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        std::function<void()> onClick, onMenu;
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown() || ! getLocalBounds().contains (e.getPosition())) return;
            if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); }
            else if (onClick) onClick();
        }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
                juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { if (onClick) onClick(); }));
        }
    };

    /** A toggle or an action on the desk: a tile standing on the band; on, selected (brighter, a light rim, no
        hue), as its meaning is the view's and not a state of the mix. */
    class DeskButton : public juce::Button
    {
    public:
        explicit DeskButton (const juce::String& text, const juce::String& id = {}) : juce::Button (text)
        {
            setComponentID (id);
            setWantsKeyboardFocus (false);
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto& p = current();
            const bool on = getToggleState();
            auto r = getLocalBounds().toFloat().withTrimmedBottom (1.0f);
            paintTile (g, r, p, on || down, 4.0f);
            if (on)
            {
                const Pixels px (g);
                const auto s = px.snap (r);
                px.hline (g, s.getX() + 3.0f, s.getRight() - 3.0f, s.getBottom() - px.line (1.0f), selectedRim (p));
            }
            juce::ignoreUnused (over);
            drawText (g, getButtonText(), r, labelFont (sizes::pillPoints).boldened(), on ? selectedInk (p) : pillInk (p).withMultipliedAlpha (isEnabled() ? 1.0f : 0.6f),
                      juce::Justification::centred);
        }
    };

    /** A strip's meter: it reads its core once a display frame and repaints only itself. */
    class MeterView : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        MeterView() { setOpaque (false); setTooltip ("Click to clear the overs"); }

        void setCore (std::shared_ptr<tonkori::deskmeter::Core> c) { core = std::move (c); }
        tonkori::deskmeter::Core* getCore() const { return core.get(); }
        MeterDisplay display;
        int channels = 2;
        float grDb = 0.0f;
        std::function<void()> onFiguresChanged;

        /** Once a display frame. */
        void frame (double now)
        {
            if (core == nullptr) return;
            const auto r = core->take();
            channels = r.channels > 0 ? r.channels : channels;
            const auto before = display.peakText;
            const float b0 = display.barDb[0], b1 = display.barDb[1], p0 = display.peakDb[0], p1 = display.peakDb[1];
            const bool o0 = display.overLit[0], o1 = display.overLit[1];
            display.frame (r, now);
            if (b0 != display.barDb[0] || b1 != display.barDb[1] || p0 != display.peakDb[0] || p1 != display.peakDb[1] || o0 != display.overLit[0] || o1 != display.overLit[1])
                repaint();
            if (before != display.peakText && onFiguresChanged) onFiguresChanged();
        }

        void paint (juce::Graphics& g) override
        {
            paintMeter (g, getLocalBounds().toFloat().reduced (1.0f), display, channels, grDb, current());
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu()) { display.clearOvers(); repaint(); }
        }

    private:
        std::shared_ptr<tonkori::deskmeter::Core> core;
    };
}

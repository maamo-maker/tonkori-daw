#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Motion.h"

namespace tonkori::ui
{
    /** The grid as it is seen while something is dragged over it (editing feel, 5): the line it is on is lit, brightest as
        it is taken and once more as it lands there; where it lands, and what the grid is set to, show by the pointer. */
    class GridCue
    {
    public:
        explicit GridCue (juce::Component& c) : view (c) {}

        /** x: the line, or below 0 for none (free of the grid). The label stays off `clip`, what is dragged: over it, or under. */
        void show (float x, const juce::String& what, juce::Point<float> pointer, juce::Rectangle<float> clip = {})
        {
            repaint();
            if (x >= 0.0f && std::abs (x - line) > 0.5f) light.level = 1.0;
            light.target = 0.55;
            on = true; line = x; at = pointer; text = what; off = clip;
            repaint();
        }
        void end()
        {
            if (! on) return;
            repaint();
            on = false;
            light.level = line >= 0.0f ? 1.0 : 0.0;
            light.target = 0.0;
        }
        /** Each frame of the display: the light goes down. */
        void frame (double dt)
        {
            if (line < 0.0f || light.level == light.target) return;
            light.step (dt);
            if (std::abs (light.level - light.target) < 0.01) light.level = light.target;
            repaintLine();
            if (! on && light.level <= 0.0) line = -1.0f;
        }
        void draw (juce::Graphics& g) const
        {
            if (line >= 0.0f)
            {
                const float l = (float) light.level, h = (float) view.getHeight();
                g.setColour (colours::lightEdge.withAlpha (0.16f * l)); g.fillRect (line - 3.5f, 0.0f, 7.0f, h);
                g.setColour (colours::lightEdge.withAlpha (juce::jmin (1.0f, 0.15f + 0.85f * l))); g.fillRect (line - 0.75f, 0.0f, 1.5f, h);
            }
            if (! on) return;
            const auto r = label();
            relief::contactShadow (g, r, 3.0f, 2.0f);
            g.setColour (colours::panel);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (colours::lineStrong);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            g.setColour (colours::text);
            g.setFont (type());
            g.drawText (text, r, juce::Justification::centred, false);
        }

        bool isOn() const                  { return on; }
        float lineAt() const               { return line; }
        const juce::String& says() const   { return text; }

    private:
        static juce::Font type() { return mono (10.5f); }
        juce::Rectangle<float> label() const
        {
            const float w = (float) juce::GlyphArrangement::getStringWidthInt (type(), text) + 14.0f, h = 18.0f;
            const float y = off.isEmpty() ? at.y - 30.0f : off.getY() - h - 4.0f >= 2.0f ? off.getY() - h - 4.0f : off.getBottom() + 4.0f;
            return { juce::jlimit (2.0f, juce::jmax (2.0f, (float) view.getWidth() - w - 2.0f), at.x + 14.0f), juce::jmax (2.0f, y), w, h };
        }
        void repaintLine() const { if (line >= 0.0f) view.repaint ((int) line - 5, 0, 11, view.getHeight()); }
        void repaint() const     { repaintLine(); if (on) view.repaint (label().getSmallestIntegerContainer().expanded (3)); }

        juce::Component& view;
        bool on = false;
        float line = -1.0f;
        juce::Point<float> at;
        juce::Rectangle<float> off;
        juce::String text;
        motion::Glow light;
    };
}

#pragma once

#include <JuceHeader.h>
#include "Theme.h"

/*  A page of rows, for a window that scrolls it: words on the left that take the lines they need, buttons on the right, a rule
    under a row that asks for one. It is made again from what is known, whole: rows are few, and a second is long for a
    person. (Settings > AI > Library and Upgrades.) */

namespace tonkori::ui
{
    class RowsPage : public juce::Component
    {
    public:
        /** How high it is at this width. */
        int heightFor (int width) { setSize (width, juce::jmax (100, getHeight())); layOut (width); return total; }
        void resized() override { layOut (getWidth()); }

        void paint (juce::Graphics& g) override
        {
            for (auto& t : lines)
            {
                g.setColour (t.colour); g.setFont (t.strong ? fontMedium (t.size) : font (t.size));
                g.drawFittedText (t.text, t.box, juce::Justification::topLeft, juce::jmax (1, t.rows), 1.0f);
            }
            g.setColour (colours::line);
            for (auto& r : rules) g.drawHorizontalLine (r.getY(), (float) r.getX(), (float) r.getRight());
        }

        /** The words on the page, for the robot and the tests. */
        juce::String allWords() const { juce::StringArray s; for (auto& t : lines) s.add (t.text); return s.joinIntoString ("\n"); }

    protected:
        /** Work on a thread of its own, and how far along it is. */
        struct Job
        {
            std::atomic<bool> stop { false }, done { false };
            juce::CriticalSection lock;
            juce::String line; double fraction = -1.0;
            void say (const juce::String& l, double f) { const juce::ScopedLock sl (lock); line = l; fraction = f; }
        };
        struct Line { juce::String text; float size = 13.0f; juce::Colour colour; bool strong = false; juce::Rectangle<int> box; int rows = 1; };
        struct Button { std::unique_ptr<juce::Component> c; int width = 90; };
        /** A row: its words on the left, its buttons on the right (the first is the outermost). `tall`: room for a drawing under its words. */
        struct Row { std::vector<Line> words; std::vector<Button> buttons; bool rule = false; int indent = 0, above = 4; std::unique_ptr<juce::Component> under; int tall = 0; };

        std::vector<Row> rows;
        std::vector<Line> lines;
        std::vector<juce::Rectangle<int>> rules;
        int total = 100;

        static Button button (const juce::String& text, const juce::String& tip, const juce::String& id, std::function<void()> f, int width = 0, bool enabled = true)
        {
            auto b = std::make_unique<juce::TextButton> (text);
            b->setTooltip (tip); b->setComponentID (id); b->onClick = std::move (f); b->setEnabled (enabled);
            const int w = width > 0 ? width : juce::GlyphArrangement::getStringWidthInt (font (13.0f), text) + 26;
            return { std::move (b), w };
        }
        static Line words (const juce::String& t, float size, juce::Colour c, bool strong = false) { return { t, size, c, strong, {}, 1 }; }

        void layOut (int width)
        {
            lines.clear(); rules.clear();
            const int w = juce::jmax (200, width - 36);
            int y = 16;
            for (auto& r : rows)
            {
                y += r.above;
                int right = 18 + w;
                int buttonsBottom = y;
                for (auto& b : r.buttons) { right -= b.width; b.c->setBounds (right, y + 2, b.width, 24); right -= 6; buttonsBottom = y + 28; }
                const int room = juce::jmax (120, right - 18 - 8);
                for (auto t : r.words)
                {
                    if (t.text.isEmpty()) continue;
                    const auto f = t.strong ? fontMedium (t.size) : font (t.size);
                    t.rows = juce::jmax (1, (int) std::ceil ((float) juce::GlyphArrangement::getStringWidthInt (f, t.text) * 1.08f / (float) room));
                    const int h = t.rows * (int) std::ceil (f.getHeight() * 1.3f);
                    t.box = { 18, y, room, h };
                    lines.push_back (t);
                    y += h;
                }
                y = juce::jmax (y, buttonsBottom) + 6;
                if (r.under != nullptr) { r.under->setBounds (18, y, w, r.tall); y += r.tall + 6; }
                if (r.rule) rules.push_back ({ 18, y, w, 1 });
            }
            total = y + 24;
            if (getHeight() != total && getWidth() > 0) setSize (getWidth(), total);
        }

        /** The rows are in place: their parts are shown. */
        void shown()
        {
            for (auto& r : rows) { for (auto& b : r.buttons) if (b.c->getParentComponent() != this) addAndMakeVisible (*b.c); if (r.under != nullptr) addAndMakeVisible (*r.under); }
            layOut (getWidth());
            repaint();
        }
    };
}

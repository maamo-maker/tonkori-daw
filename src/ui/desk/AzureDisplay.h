#pragma once

#include "DeskLook.h"

/*  The backlit display (Build 67): Tonkori's one bright screen, for live state read at a glance.

    Near-black ink on a lit blue panel (#061626 on #3D8BFF, 5.5:1), in a dark bezel, as on a hardware LCD. A warning
    is a reversed block (ink behind lit letters); no other colour ever appears inside. It shows state you read and is
    never a control: it takes no clicks and no keyboard focus. It is never on a strip, and there is at most one in a
    region of a window (the mixer's top bar, its sidebar, its Control Room). It looks the same in every scheme; in
    Signal it is black ink on a lighter, flat panel (9:1 or better). */

namespace tonkori::ui::desk
{
    namespace azure
    {
        // lint: table begins
        inline juce::Colour ink()          { return juce::Colour (0xff061626); }
        inline juce::Colour panel()        { return juce::Colour (0xff3d8bff); }
        inline juce::Colour panelTop()     { return juce::Colour (0xff5aa2ff); }
        inline juce::Colour panelBottom()  { return juce::Colour (0xff3784f0); }
        inline juce::Colour reversedInk()  { return juce::Colour (0xff5aa2ff); }      // the letters lit inside a warning's block
        inline juce::Colour bezel()        { return juce::Colour (0xff0a0b09); }
        inline juce::Colour bezelLip()     { return juce::Colour (0xff2b2b28); }
        inline juce::Colour signalPanel()  { return juce::Colour (0xff7db2ff); }
        inline juce::Colour signalInk()    { return juce::Colour (0xff000000); }
        // lint: table ends

        /** Whether a pixel is one of the display's own: its ink, its panel's blues, or a blend between them. */
        inline bool belongs (juce::Colour c, bool signal)
        {
            juce::ignoreUnused (signal);
            if (c.getBrightness() < 0.18f) return true;                       // the ink, and the letters' dark edges
            const float h = c.getHue() * 360.0f;
            return h >= 196.0f && h <= 230.0f && c.getSaturation() >= 0.30f;   // the panel's blue, and ink blended into it
        }
    }

    class AzureDisplay : public juce::Component
    {
    public:
        struct Run { juce::String text; bool warning = false; };
        struct Line { std::vector<Run> runs; bool large = false; float bar = -1.0f; };

        explicit AzureDisplay (const juce::String& title)
        {
            setTitle (title);
            setInterceptsMouseClicks (false, false);
            setWantsKeyboardFocus (false);
            setPaintingIsUnclipped (false);
        }

        /** Replaces what it shows (repaints only when something changed). */
        void setLines (std::vector<Line> l)
        {
            if (sameAs (l)) return;
            lines = std::move (l);
            layoutRuns();
            repaint();
        }

        const std::vector<Line>& getLines() const { return lines; }

        /** The text it shows, one line a row (for the robot and screen readers). */
        juce::String text() const
        {
            juce::StringArray rows;
            for (auto& l : lines)
            {
                juce::String row;
                for (auto& r : l.runs) row << r.text;
                rows.add (row);
            }
            return rows.joinIntoString ("\n");
        }

        /** The height it needs for its lines. */
        int idealHeight() const
        {
            int h = 2 * (bezelWidth + padY);
            for (auto& l : lines) h += lineHeight (l);
            return h;
        }

        static constexpr int bezelWidth = 3, padX = 9, padY = 7;
        static juce::Rectangle<int> panelBounds (juce::Rectangle<int> r) { return r.reduced (bezelWidth); }

        /** Where one run sits (a warning's block, for the tests). */
        juce::Rectangle<int> runBounds (int line, int run) const
        {
            for (auto& p : placed) if (p.line == line && p.run == run) return p.box.toNearestInt();
            return {};
        }

        void resized() override { layoutRuns(); }

        void paint (juce::Graphics& g) override
        {
            const bool signal = isSignal (current());
            const Pixels px (g);
            const auto all = px.snap (getLocalBounds().toFloat());
            // the bezel, sunk into the plate, and the panel behind its glass
            g.setColour (azure::bezel());
            g.fillRoundedRectangle (all, 6.0f);
            const auto panelArea = px.snap (panelBounds (getLocalBounds()).toFloat());
            if (signal)
            {
                g.setColour (azure::signalPanel());
                g.fillRoundedRectangle (panelArea, 3.0f);
            }
            else
            {
                juce::ColourGradient lit (azure::panelTop(), 0.0f, panelArea.getY(), azure::panelBottom(), 0.0f, panelArea.getBottom(), false);
                lit.addColour (0.45, azure::panel());
                g.setGradientFill (lit);
                g.fillRoundedRectangle (panelArea, 3.0f);
                // the backlight's rows, faint
                g.saveState();
                g.reduceClipRegion (panelArea.toNearestInt());
                for (float y = panelArea.getY() + 1.0f; y < panelArea.getBottom(); y += 3.0f)
                    px.hline (g, panelArea.getX(), panelArea.getRight(), y, azure::ink().withAlpha (0.05f));
                // its edge dims toward the bezel
                g.setColour (azure::ink().withAlpha (0.22f));
                g.drawRoundedRectangle (panelArea.reduced (0.5f), 3.0f, 1.0f);
                g.restoreState();
            }
            const auto ink = signal ? azure::signalInk() : azure::ink();
            const auto lit = signal ? azure::signalPanel() : azure::reversedInk();
            for (auto& p : placed)
            {
                const auto& line = lines[(size_t) p.line];
                if (p.run < 0)
                {
                    // a bar of segments: ink where it is filled, faint ink where it is not
                    for (float x = p.box.getX(); x < p.box.getRight(); x += 7.0f)
                    {
                        const auto seg = juce::Rectangle<float> (x, p.box.getY(), std::min (5.0f, p.box.getRight() - x), p.box.getHeight());
                        const bool on = x - p.box.getX() < line.bar * p.box.getWidth();
                        px.fill (g, seg, on ? ink : ink.withAlpha (0.2f));
                    }
                    continue;
                }
                const auto& run = line.runs[(size_t) p.run];
                const auto f = fontFor (line);
                if (run.warning)
                {
                    g.setColour (ink);
                    g.fillRoundedRectangle (px.snap (p.box), 2.0f);
                    g.setColour (lit);
                }
                else g.setColour (ink);
                g.setFont (f);
                g.drawText (run.text, p.box.withTrimmedLeft (run.warning ? 4.0f : 0.0f), juce::Justification::centredLeft, false);
            }
        }

        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::staticText);
        }

    private:
        std::vector<Line> lines;
        struct Placed { int line, run; juce::Rectangle<float> box; };
        std::vector<Placed> placed;

        static juce::Font fontFor (const Line& l)
        {
            return (l.large ? numberFontMedium (24.0f) : numberFontMedium (11.0f)).withExtraKerningFactor (l.large ? 0.0f : 0.04f);
        }
        static int lineHeight (const Line& l) { return l.large ? 28 : (l.bar >= 0.0f ? 14 : 15); }

        bool sameAs (const std::vector<Line>& other) const
        {
            if (other.size() != lines.size()) return false;
            for (size_t i = 0; i < other.size(); ++i)
            {
                const auto& a = other[i];
                const auto& b = lines[i];
                if (a.large != b.large || a.bar != b.bar || a.runs.size() != b.runs.size()) return false;
                for (size_t k = 0; k < a.runs.size(); ++k)
                    if (a.runs[k].text != b.runs[k].text || a.runs[k].warning != b.runs[k].warning) return false;
            }
            return true;
        }

        void layoutRuns()
        {
            placed.clear();
            auto area = panelBounds (getLocalBounds()).toFloat().reduced ((float) padX, (float) padY);
            float y = area.getY();
            for (int li = 0; li < (int) lines.size(); ++li)
            {
                const auto& l = lines[(size_t) li];
                const float h = (float) lineHeight (l);
                float x = area.getX();
                const auto f = fontFor (l);
                for (int ri = 0; ri < (int) l.runs.size(); ++ri)
                {
                    const auto& r = l.runs[(size_t) ri];
                    const float w = juce::GlyphArrangement::getStringWidth (f, r.text) + (r.warning ? 8.0f : 0.0f);
                    const float bh = r.warning ? std::min (h, f.getHeight() + 3.0f) : h;
                    placed.push_back ({ li, ri, { x, y + (h - bh) * 0.5f, std::min (w, area.getRight() - x), bh } });
                    x += w + (r.warning ? 4.0f : 0.0f);
                }
                if (l.bar >= 0.0f && x < area.getRight() - 12.0f)
                    placed.push_back ({ li, -1, { x + 6.0f, y + h * 0.5f - 3.0f, area.getRight() - x - 6.0f, 6.0f } });
                y += h;
            }
        }
    };

    //==============================================================================
    // Where displays may stand
    inline void markRegion (juce::Component& c, const juce::String& name) { c.getProperties().set ("deskRegion", name); }
    inline void markStrip (juce::Component& c)                              { c.getProperties().set ("deskStrip", true); }
    inline bool isDisplay (const juce::Component& c)                        { return dynamic_cast<const AzureDisplay*> (&c) != nullptr; }

    /** A control takes clicks or keys. */
    inline bool isControl (const juce::Component& c)
    {
        bool here = false, inside = false;
        c.getInterceptsMouseClicks (here, inside);
        return here || c.getWantsKeyboardFocus();
    }

    /** What breaks the rules: a display on a strip, one outside every region, a second one in a region. */
    inline juce::StringArray displayRuleProblems (juce::Component& root)
    {
        juce::StringArray problems;
        std::map<juce::Component*, int> perRegion;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            if (auto* d = dynamic_cast<AzureDisplay*> (&c))
            {
                juce::Component* region = nullptr;
                bool onStrip = false;
                for (auto* p = c.getParentComponent(); p != nullptr && p != root.getParentComponent(); p = p->getParentComponent())
                {
                    if (p->getProperties().contains ("deskStrip")) onStrip = true;
                    if (region == nullptr && p->getProperties().contains ("deskRegion")) region = p;
                }
                if (onStrip) problems.add ("a display on a strip (" + d->getTitle() + ")");
                else if (region == nullptr) problems.add ("a display outside every region (" + d->getTitle() + ")");
                else if (++perRegion[region] == 2) problems.add ("a second display in the " + region->getProperties()["deskRegion"].toString());
                if (isControl (*d)) problems.add ("a display that takes clicks or keys (" + d->getTitle() + ")");
            }
            for (auto* child : c.getChildren()) walk (*child);
        };
        walk (root);
        return problems;
    }
}

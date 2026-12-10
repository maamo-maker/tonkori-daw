#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"

/*  File > New Session: what to start from, as cards (Logic's project chooser, Pro Tools' Dashboard): an empty
    session, each of Tonkori's templates, and each of yours. A card says what the template sets up (tracks,
    buses, tempo, timecode, meter reference) so the choice is made by looking, not by reading a list. Click a card
    to choose it, double-click (or Return) to go on to naming the session. */

namespace tonkori::ui
{
    struct TemplateCard
    {
        juce::String name, blurb, facts, group;    // group: "Start", "Tonkori", "Yours"
    };

    class TemplateChooser final : public juce::Component, private juce::KeyListener
    {
    public:
        TemplateChooser (std::vector<TemplateCard> c, int initial, std::function<void (int)> chosen)
            : cards (std::move (c)), selected (juce::jlimit (0, juce::jmax (0, (int) cards.size() - 1), initial)), onChosen (std::move (chosen))
        {
            setComponentID ("tk.templateChooser");
            grid.owner = this;
            viewport.setViewedComponent (&grid, false);
            viewport.setScrollBarsShown (true, false);
            addAndMakeVisible (viewport);
            choose.setButtonText ("Choose File...");
            cancel.setButtonText ("Cancel");
            choose.onClick = [this] { finish (selected); };
            cancel.onClick = [this] { finish (-1); };
            addAndMakeVisible (choose);
            addAndMakeVisible (cancel);
            addKeyListener (this);
            setWantsKeyboardFocus (true);
            setSize (900, 600);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::text);
            g.setFont (fontMedium (18.0f));
            g.drawText ("New Session", 24, 14, getWidth() - 48, 26, juce::Justification::centredLeft);
            g.setColour (colours::textDim);
            g.setFont (font (12.5f));
            g.drawText ("Start empty, from one of Tonkori's templates, or from one of yours. You name the session next.",
                        24, 40, getWidth() - 48, 18, juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16);
            r.removeFromTop (52);
            auto buttons = r.removeFromBottom (36);
            choose.setBounds (buttons.removeFromRight (140).reduced (0, 4));
            buttons.removeFromRight (8);
            cancel.setBounds (buttons.removeFromRight (100).reduced (0, 4));
            r.removeFromBottom (8);
            viewport.setBounds (r);
            grid.layout (r.getWidth() - viewport.getScrollBarThickness());
        }

        bool keyPressed (const juce::KeyPress& k, juce::Component*) override
        {
            const int perRow = juce::jmax (1, grid.columns);
            if (k == juce::KeyPress::returnKey) { finish (selected); return true; }
            if (k == juce::KeyPress::escapeKey) { finish (-1); return true; }
            int to = selected;
            if (k == juce::KeyPress::rightKey) ++to;
            else if (k == juce::KeyPress::leftKey) --to;
            else if (k == juce::KeyPress::downKey) to += perRow;
            else if (k == juce::KeyPress::upKey) to -= perRow;
            else return false;
            select (juce::jlimit (0, (int) cards.size() - 1, to));
            return true;
        }

        void select (int i)
        {
            selected = i;
            grid.repaint();
            viewport.setViewPosition (0, juce::jmax (0, grid.cardBounds (i).getY() - 12));
        }

        int getSelected() const { return selected; }

    private:
        struct Grid final : public juce::Component
        {
            TemplateChooser* owner = nullptr;
            int columns = 3;
            static constexpr int cardH = 150, gap = 12, headerH = 28;
            std::vector<juce::Rectangle<int>> boxes;
            std::vector<std::pair<juce::String, int>> headers;     // group name, y

            void layout (int width)
            {
                columns = juce::jmax (1, (width + gap) / (260 + gap));
                const int w = (width - gap * (columns - 1)) / columns;
                boxes.clear();
                headers.clear();
                int y = 0, col = 0;
                juce::String group;
                for (auto& c : owner->cards)
                {
                    if (c.group != group)
                    {
                        if (col != 0) { y += cardH + gap; col = 0; }
                        group = c.group;
                        headers.push_back ({ group, y });
                        y += headerH;
                    }
                    boxes.push_back ({ col * (w + gap), y, w, cardH });
                    if (++col == columns) { col = 0; y += cardH + gap; }
                }
                if (col != 0) y += cardH + gap;
                setSize (width, juce::jmax (y, 10));
            }

            juce::Rectangle<int> cardBounds (int i) const { return i >= 0 && i < (int) boxes.size() ? boxes[(size_t) i] : juce::Rectangle<int>(); }

            void paint (juce::Graphics& g) override
            {
                for (auto& [name, y] : headers)
                {
                    g.setColour (colours::textFaint);
                    g.setFont (fontMedium (11.5f));
                    g.drawText (name.toUpperCase(), 2, y + 6, getWidth(), 16, juce::Justification::centredLeft);
                }
                for (size_t i = 0; i < boxes.size(); ++i)
                {
                    const auto& c = owner->cards[i];
                    const auto r = boxes[i].toFloat();
                    const bool sel = (int) i == owner->selected;
                    // a plate standing on the floor; the chosen one lit at its edge
                    g.setColour (sel ? colours::panelHi.brighter (0.06f) : colours::panelHi);
                    g.fillRoundedRectangle (r, 6.0f);
                    g.setColour (sel ? colours::text.withAlpha (0.85f) : colours::line);
                    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, sel ? 1.6f : 1.0f);
                    auto inner = r.reduced (14.0f, 12.0f);
                    g.setColour (colours::text);
                    g.setFont (fontMedium (15.0f));
                    g.drawText (c.name, inner.removeFromTop (22.0f), juce::Justification::centredLeft, true);
                    inner.removeFromTop (4.0f);
                    auto factsArea = inner.removeFromBottom (30.0f);
                    g.setColour (colours::textDim);
                    g.setFont (font (12.0f));
                    g.drawFittedText (c.blurb, inner.toNearestInt(), juce::Justification::topLeft, 4, 0.9f);
                    g.setColour (colours::textFaint);
                    g.setFont (mono (10.5f));
                    const auto lines = juce::StringArray::fromLines (c.facts);
                    for (int k = 0; k < juce::jmin (2, lines.size()); ++k)
                        g.drawText (lines[k], factsArea.withY (factsArea.getY() + 15.0f * k).withHeight (15.0f), juce::Justification::centredLeft, true);
                }
            }

            int cardAt (juce::Point<int> p) const
            {
                for (size_t i = 0; i < boxes.size(); ++i) if (boxes[i].contains (p)) return (int) i;
                return -1;
            }
            void mouseDown (const juce::MouseEvent& e) override        { if (const int i = cardAt (e.getPosition()); i >= 0) { owner->selected = i; repaint(); } }
            void mouseDoubleClick (const juce::MouseEvent& e) override { if (const int i = cardAt (e.getPosition()); i >= 0) owner->finish (i); }
        };

        std::vector<TemplateCard> cards;
        int selected = 0;
        std::function<void (int)> onChosen;
        juce::Viewport viewport;
        Grid grid;
        juce::TextButton choose, cancel;

        void finish (int choice)
        {
            auto cb = onChosen;
            onChosen = nullptr;
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (choice + 1);
            if (cb && choice >= 0) juce::MessageManager::callAsync ([cb, choice] { cb (choice); });
        }
    };

    /** Shows the chooser; `chosen` gets the card's index (not called when cancelled). */
    inline void showTemplateChooser (std::vector<TemplateCard> cards, int initial, std::function<void (int)> chosen)
    {
        juce::DialogWindow::LaunchOptions o;
        auto* c = new TemplateChooser (std::move (cards), initial, std::move (chosen));
        o.content.setOwned (c);
        o.dialogTitle = "New Session";
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;
        if (auto* w = o.launchAsync())
        {
            w->setName ("New Session");
            w->setResizeLimits (560, 420, 1600, 1200);
            c->grabKeyboardFocus();
        }
    }
}

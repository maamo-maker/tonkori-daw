#pragma once
// Interface colour themes: choosing one, following macOS light/dark ("Auto"), and recolouring
// the windows that are already open.

#include "ui/Theme.h"

namespace tonkori::ui::themes
{
    inline std::vector<juce::Colour> currentNamedColours()
    {
        using namespace colours;
        return { bg, panel, panelHi, lane, laneAlt, line, lineStrong, text, textDim, textFaint, accent, record, play, warn, playhead, gain };
    }

    /** Swaps old theme colours for new ones wherever a component was given one explicitly. */
    inline void remap (juce::Component& c, const std::vector<juce::Colour>& from, const std::vector<juce::Colour>& to)
    {
        static const int ids[] = {
            juce::Label::textColourId, juce::Label::backgroundColourId, juce::Label::outlineColourId,
            juce::TextButton::buttonColourId, juce::TextButton::buttonOnColourId, juce::TextButton::textColourOffId, juce::TextButton::textColourOnId,
            juce::ComboBox::backgroundColourId, juce::ComboBox::textColourId, juce::ComboBox::outlineColourId, juce::ComboBox::arrowColourId,
            juce::Slider::trackColourId, juce::Slider::thumbColourId, juce::Slider::backgroundColourId, juce::Slider::textBoxTextColourId,
            juce::Slider::rotarySliderFillColourId, juce::Slider::rotarySliderOutlineColourId,
            juce::TextEditor::backgroundColourId, juce::TextEditor::textColourId, juce::TextEditor::outlineColourId, juce::TextEditor::highlightColourId,
            juce::ToggleButton::textColourId, juce::ToggleButton::tickColourId, juce::ListBox::backgroundColourId,
            juce::ResizableWindow::backgroundColourId, juce::DocumentWindow::textColourId };
        for (int id : ids)
        {
            if (! c.isColourSpecified (id)) continue;
            const auto col = c.findColour (id);
            for (size_t i = 0; i < from.size(); ++i)
                if (col.withAlpha (1.0f) == from[i].withAlpha (1.0f))
                {
                    c.setColour (id, to[i].withAlpha (col.getFloatAlpha()));
                    break;
                }
        }
        for (auto* child : c.getChildren()) remap (*child, from, to);
    }

    /** Resolves a stored choice (a scheme name or an Auto choice) to the palette to show now. */
    inline const Palette& resolve (const juce::String& stored)
    {
        const auto choice = migrateSchemeName (stored);
        for (auto& a : autoPairs())
            if (choice == a.name)
            {
                if (a.byHour)
                {
                    const auto now = juce::Time::getCurrentTime();
                    if (auto* p = findPalette (schemeForTime (now.getHours(), now.getMinutes()))) return *p;
                }
                if (auto* p = findPalette (juce::Desktop::getInstance().isDarkModeActive() ? a.dark : a.light)) return *p;
            }
        if (auto* p = findPalette (choice)) return *p;
        if (auto* p = findPalette ("Ink")) return *p;
        return palettes().front();
    }

    /** The scheme chosen when nothing has been stored yet. */
    inline juce::String defaultChoice() { return "Auto: by the hour"; }

    inline bool isAuto (const juce::String& choice)
    {
        const auto c = migrateSchemeName (choice);
        for (auto& a : autoPairs()) if (c == a.name) return true;
        return false;
    }

    inline bool isByHour (const juce::String& choice)
    {
        const auto c = migrateSchemeName (choice);
        for (auto& a : autoPairs()) if (c == a.name) return a.byHour;
        return false;
    }

    /** Applies a theme everywhere: paint colours, the look-and-feel, open windows. */
    inline void apply (const juce::String& choice, LookAndFeel& laf)
    {
        const auto before = currentNamedColours();
        applyPalette (resolve (choice));
        const auto after = currentNamedColours();
        laf.refreshColours();
        auto& d = juce::Desktop::getInstance();
        std::function<void (juce::Component&)> recolourText = [&] (juce::Component& c)
        {
            if (auto* te = dynamic_cast<juce::TextEditor*> (&c)) te->applyColourToAllText (te->findColour (juce::TextEditor::textColourId), true);
            for (auto* child : c.getChildren()) recolourText (*child);
        };
        for (int i = 0; i < d.getNumComponents(); ++i)
            if (auto* c = d.getComponent (i))
            {
                remap (*c, before, after);
                c->sendLookAndFeelChange();
                recolourText (*c);
                c->repaint();
            }
    }

    /** Re-applies an Auto choice when macOS switches between light and dark, or when the hour moves
        Paper to Dusk to Ink (checked once a minute; nothing repaints unless the scheme changes). */
    class Watcher : private juce::DarkModeSettingListener, private juce::Timer
    {
    public:
        Watcher (LookAndFeel& l, std::function<juce::String()> currentChoice, std::function<void()> afterChange = {})
            : laf (l), choice (std::move (currentChoice)), changed (std::move (afterChange))
        {
            juce::Desktop::getInstance().addDarkModeSettingListener (this);
            startTimer (60 * 1000);
        }
        ~Watcher() override { juce::Desktop::getInstance().removeDarkModeSettingListener (this); }

    private:
        LookAndFeel& laf;
        std::function<juce::String()> choice;
        std::function<void()> changed;
        void reapply()
        {
            const auto c = choice();
            if (! isAuto (c) || colours::schemeName == resolve (c).name) return;
            apply (c, laf);
            if (changed) changed();
        }
        void darkModeSettingChanged() override { reapply(); }
        void timerCallback() override { reapply(); }
    };
}

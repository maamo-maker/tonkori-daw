#pragma once

#include "FxCore.h"
#include "../ui/Theme.h"
#include "../ui/FrequencyColour.h"
#include "../ui/Logo.h"

namespace tonkori::fx { namespace spectral = tonkori::ui::spectral; }      // the colours of what sounds (FrequencyColour.h), not the Spectral Editor's engine

/*  Shared look and controls of the Tonkori processors: the common header (bypass, in/out
    gain, channels, quick presets, presets, reset, scale), knobs with a typed value, toggles,
    choices, titled sections and level bars. */

namespace tonkori::fx::ui
{
    namespace col = tonkori::ui::colours;
    using tonkori::ui::font;
    using tonkori::ui::mono;

    //==============================================================================
    /** Rotary control with its name above and the value below (double-click the value to type,
        double-click the knob to reset, Option-drag in steps of 0.1, Option-Command-drag in 0.01). */
    /** Keeps a control showing its parameter when something moved the parameter without announcing it: the engine's
        automation, and the Assistant, set a Tonkori processor's parameter directly (FxCore.h, Mirrored). Looked at
        fifteen times a second; a control being held by the mouse is left alone. */
    class ParamWatch : private juce::Timer
    {
    public:
        ParamWatch (juce::AudioProcessorParameter* p, std::function<void (float normalised)> show) : param (p), onChange (std::move (show))
        {
            if (param != nullptr) { last = param->getValue(); startTimerHz (15); }
        }
        ~ParamWatch() override { stopTimer(); }

    private:
        juce::AudioProcessorParameter* param;
        std::function<void (float)> onChange;
        float last = 0.0f;

        void timerCallback() override
        {
            const float v = param->getValue();
            if (v != last) { last = v; if (onChange) onChange (v); }
        }
    };

    /** A slider shown at its parameter's value (without telling the parameter, which already has it). */
    inline void showOnSlider (juce::Slider& slider, juce::AudioProcessorParameter* param, float normalised)
    {
        if (slider.isMouseButtonDown()) return;
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            slider.setValue (rp->convertFrom0to1 (normalised), juce::dontSendNotification);
    }

    class Knob : public juce::Component
    {
    public:
        Knob (Processor& p, const juce::String& paramId, const juce::String& label, juce::Colour c = {})
            : param (p.apvts.getParameter (paramId)), colour (c)
        {
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setMouseDragSensitivity (220);
            slider.setVelocityBasedMode (false);
            slider.setPopupDisplayEnabled (false, false, nullptr);
            if (! colour.isTransparent()) slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramId, slider);
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
                slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
            slider.onValueChange = [this] { clampToLimits(); refresh(); };
            addAndMakeVisible (slider);

            name.setText (label, juce::dontSendNotification);
            name.setJustificationType (juce::Justification::centred);
            name.setFont (font (11.0f));
            name.setColour (juce::Label::textColourId, col::textDim);
            name.setInterceptsMouseClicks (false, false);
            name.setBorderSize ({ 0, 1, 0, 1 });
            addAndMakeVisible (name);

            value.setBorderSize ({ 0, 1, 0, 1 });
            value.setJustificationType (juce::Justification::centred);
            value.setFont (mono (11.0f));
            value.setColour (juce::Label::textColourId, col::text);
            value.setEditable (false, true, false);
            value.onTextChange = [this]
            {
                if (param != nullptr)
                {
                    const auto v = param->getValueForText (value.getText().trimCharactersAtEnd (" dBHzkmsx%:").trim());
                    param->setValueNotifyingHost (v);
                }
                refresh();
            };
            addAndMakeVisible (value);
            refresh();
            watch = std::make_unique<ParamWatch> (param, [this] (float v) { showOnSlider (slider, param, v); refresh(); });
        }

        void refresh()
        {
            if (param != nullptr) value.setText (param->getCurrentValueAsText(), juce::dontSendNotification);
        }

        /** The width its name and its widest value take. */
        float wordsWidth() const
        {
            float w = juce::GlyphArrangement::getStringWidth (name.getFont(), name.getText());
            if (param != nullptr)
                for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, param->getDefaultValue() })
                    w = juce::jmax (w, juce::GlyphArrangement::getStringWidth (value.getFont(), param->getText (v, 40)));
            return w + 4.0f;
        }

        /** Build 71: the part of the parameter's range this knob may reach now (a preamp model's gain range, say).
            A drag or a typed value past it stops at its end. An empty range lifts the limit. */
        void setLimits (juce::Range<double> r)
        {
            limits = r;
            clampToLimits();
        }

        void resized() override
        {
            auto r = getLocalBounds();
            name.setBounds (r.removeFromTop (14));
            value.setBounds (r.removeFromBottom (15));
            slider.setBounds (r.reduced (2));
        }

        tonkori::ui::FineSlider slider;

    private:
        void clampToLimits()
        {
            if (limits.isEmpty()) return;
            const double v = slider.getValue(), k = limits.clipValue (v);
            if (k != v) slider.setValue (k, juce::sendNotificationSync);
        }

        juce::AudioProcessorParameter* param;
        juce::Colour colour;
        juce::Label name, value;
        juce::Range<double> limits;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        std::unique_ptr<ParamWatch> watch;
    };

    /** Vertical fader with the value under it (graphic EQ bands, trims). */
    class Fader : public juce::Component
    {
    public:
        Fader (Processor& p, const juce::String& paramId, const juce::String& label)
            : param (p.apvts.getParameter (paramId))
        {
            slider.setSliderStyle (juce::Slider::LinearVertical);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramId, slider);
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
                slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
            slider.onValueChange = [this] { refresh(); };
            addAndMakeVisible (slider);
            name.setText (label, juce::dontSendNotification);
            name.setJustificationType (juce::Justification::centred);
            name.setFont (font (11.0f));
            name.setColour (juce::Label::textColourId, col::textDim);
            addAndMakeVisible (name);
            value.setJustificationType (juce::Justification::centred);
            value.setFont (mono (10.5f));
            value.setEditable (false, true, false);
            value.onTextChange = [this]
            {
                if (param != nullptr) param->setValueNotifyingHost (param->getValueForText (value.getText().trimCharactersAtEnd (" dB").trim()));
                refresh();
            };
            addAndMakeVisible (value);
            refresh();
            watch = std::make_unique<ParamWatch> (param, [this] (float v) { showOnSlider (slider, param, v); refresh(); });
        }

        void refresh() { if (param != nullptr) value.setText (param->getCurrentValueAsText().replace (" dB", ""), juce::dontSendNotification); }

        void resized() override
        {
            auto r = getLocalBounds();
            name.setBounds (r.removeFromBottom (14));
            value.setBounds (r.removeFromBottom (15));
            slider.setBounds (r);
        }

        tonkori::ui::FineSlider slider;

    private:
        juce::AudioProcessorParameter* param;
        juce::Label name, value;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        std::unique_ptr<ParamWatch> watch;
    };

    class Toggle : public juce::TextButton
    {
    public:
        Toggle (Processor& p, const juce::String& paramId, const juce::String& text, juce::Colour on = {})
            : juce::TextButton (text)
        {
            setClickingTogglesState (true);
            setColour (juce::TextButton::buttonOnColourId, on.isTransparent() ? col::accent : on);
            setColour (juce::TextButton::buttonColourId, col::panelHi);
            setColour (juce::TextButton::textColourOffId, col::textDim);
            setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, paramId, *this);
            watch = std::make_unique<ParamWatch> (p.apvts.getParameter (paramId), [this] (float v) { if (! isMouseButtonDown()) setToggleState (v >= 0.5f, juce::dontSendNotification); });
        }
    private:
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
        std::unique_ptr<ParamWatch> watch;
    };

    class Choice : public juce::ComboBox
    {
    public:
        Choice (Processor& p, const juce::String& paramId)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (paramId)))
                addItemList (c->choices, 1);
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, paramId, *this);
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (paramId));
            watch = std::make_unique<ParamWatch> (choice, [this, choice] (float) { if (choice != nullptr && ! isPopupActive()) setSelectedItemIndex (choice->getIndex(), juce::dontSendNotification); });
        }
    private:
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
        std::unique_ptr<ParamWatch> watch;
    };

    /** A titled panel; children are laid out by the owner. */
    /** A word where a curve, a bar or a line may pass behind it: on a plate of the ground's own colour, in an ink that reads on it. */
    inline void plated (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification where, juce::Colour ink, juce::Colour ground)
    {
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text), h = juce::jmin (area.getHeight(), g.getCurrentFont().getHeight() * 1.02f);
        g.setColour (ground.withAlpha (0.86f));
        g.fillRoundedRectangle (where.appliedToRectangle (juce::Rectangle<float> (w, h), area).expanded (2.5f, 0.0f), 2.0f);
        g.setColour (col::inkOn (ink, ground, 4.5f));
        g.drawText (text, area, where, false);
    }

    class Section : public juce::Component
    {
    public:
        explicit Section (const juce::String& t, juce::Colour c = {}) : title (t), tint (c) { setInterceptsMouseClicks (false, true); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (col::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (col::line);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
            if (title.isNotEmpty())
            {
                g.setColour (tint.isTransparent() ? col::textDim : col::inkOn (tint, col::panel, 4.5f));     // (a band's own colour, dark enough to read on paper)
                g.setFont (font (11.0f, true));
                g.drawText (title.toUpperCase(), getLocalBounds().reduced (10, 4).removeFromTop (14), juce::Justification::centredLeft);
            }
        }

        /** The area under the title (local coordinates). */
        juce::Rectangle<int> content() const { return getLocalBounds().reduced (8, 6).withTrimmedTop (16); }
        /** The same area in the parent's coordinates (for controls that are siblings). */
        juce::Rectangle<int> contentInParent() const { return content() + getPosition(); }

    private:
        juce::String title;
        juce::Colour tint;
    };

    /** Lays out a section: a toggle labelled "On" goes to the title row (right), knobs and the
        other controls share the content width (choices get 1.6 cells). */
    /** The width a control's words need. */
    inline float cellNeeds (juce::Component* x)
    {
        if (auto* k = dynamic_cast<Knob*> (x)) return juce::jmax (44.0f, k->wordsWidth());
        if (auto* b = dynamic_cast<juce::TextButton*> (x)) return 24.0f + juce::GlyphArrangement::getStringWidth (font (12.0f), b->getButtonText());
        if (auto* m = dynamic_cast<juce::ComboBox*> (x))
        {
            float w = 0.0f;
            for (int i = 0; i < m->getNumItems(); ++i) w = juce::jmax (w, juce::GlyphArrangement::getStringWidth (font (12.5f), m->getItemText (i)));
            return juce::jlimit (60.0f, 150.0f, w + 42.0f);
        }
        return 50.0f;
    }

    /** How a row's controls are drawn: a list's and a button's share of the width beside a knob's 1, and their sizes. */
    struct CellStyle
    {
        float list = 2.0f, button = 1.0f;
        int knobW = 74, knobH = 84, height = 22, gap = 6, widestButton = 10000;
    };

    /** A row of controls: even widths (a list takes two). Where that would cut a control's words, two rows if there is
        height for them, else each its width in proportion to its words. */
    inline void layoutCells (juce::Rectangle<int> c, const std::vector<juce::Component*>& cells, const CellStyle& style = {})
    {
        const size_t n = cells.size();
        std::vector<float> even, needs;
        float totalEven = 0.0f, totalNeeds = 0.0f;
        for (auto* x : cells)
        {
            even.push_back (dynamic_cast<juce::ComboBox*> (x) != nullptr ? style.list : dynamic_cast<juce::TextButton*> (x) != nullptr ? style.button : 1.0f); totalEven += even.back();
            needs.push_back (cellNeeds (x)); totalNeeds += needs.back();
        }
        const float width = (float) c.getWidth();
        bool tight = false;
        for (size_t i = 0; i < n; ++i) tight = tight || even[i] * width / totalEven < needs[i] * 0.92f;
        if (tight && totalNeeds * 0.92f > width && n > 1 && c.getHeight() >= 160)
        {
            // where the two rows come out most alike
            size_t cut = 1; float best = 1.0e9f, first = 0.0f;
            for (size_t i = 1; i < n; ++i) { first += needs[i - 1]; const float worst = juce::jmax (first, totalNeeds - first); if (worst < best) { best = worst; cut = i; } }
            const int half = juce::jmin (c.getHeight() / 2, style.knobH + 12);
            c = c.withSizeKeepingCentre (c.getWidth(), half * 2);
            layoutCells (c.removeFromTop (half), { cells.begin(), cells.begin() + (std::ptrdiff_t) cut }, style);
            layoutCells (c, { cells.begin() + (std::ptrdiff_t) cut, cells.end() }, style);
            return;
        }
        const auto& share = tight ? needs : even;
        const float total = tight ? totalNeeds : totalEven;
        float at = (float) c.getX();
        for (size_t i = 0; i < n; ++i)
        {
            const float next = at + width * share[i] / total;
            const auto cell = juce::Rectangle<int>::leftTopRightBottom (juce::roundToInt (at), c.getY(), juce::roundToInt (next), c.getBottom());
            at = next;
            if (dynamic_cast<juce::ComboBox*> (cells[i]) != nullptr)
                cells[i]->setBounds (cell.withSizeKeepingCentre (cell.getWidth() - style.gap, style.height));
            else if (dynamic_cast<juce::TextButton*> (cells[i]) != nullptr)
                cells[i]->setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth() - style.gap, juce::jmax (style.widestButton, juce::roundToInt (needs[i]))), style.height));
            else
                cells[i]->setBounds (cell.withSizeKeepingCentre (juce::jmin (cell.getWidth(), juce::jmax (style.knobW, juce::roundToInt (needs[i]))), juce::jmin (cell.getHeight(), style.knobH)));
        }
    }

    inline void layoutSection (Section& s, juce::Rectangle<int> area, const std::vector<juce::Component*>& items)
    {
        s.setBounds (area);
        auto c = s.contentInParent();
        std::vector<juce::Component*> cells;
        for (auto* x : items)
        {
            if (auto* tg = dynamic_cast<juce::TextButton*> (x); tg != nullptr && tg->getButtonText() == "On")
            {
                tg->setBounds (area.getRight() - 8 - 40, area.getY() + 4, 40, 18);
                continue;
            }
            cells.push_back (x);
        }
        if (cells.empty()) return;
        layoutCells (c, cells);
    }

    /** Lays components out in a row of equal cells. */
    inline void row (juce::Rectangle<int> r, std::initializer_list<juce::Component*> items, int gap = 4)
    {
        const int n = (int) items.size();
        if (n == 0) return;
        const int w = (r.getWidth() - gap * (n - 1)) / n;
        for (auto* c : items) { if (c) c->setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); }
    }

    //==============================================================================
    /** Vertical level / gain-reduction bar. value() returns dB; range [lo, hi]; gr = draws from top. */
    class Bar : public juce::Component, private juce::Timer
    {
    public:
        Bar (std::function<float()> v, float lo, float hi, bool fromTop, juce::Colour c)
            : value (std::move (v)), low (lo), high (hi), shown (fromTop ? hi : lo), top (fromTop), colour (c) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::bg);
            g.fillRoundedRectangle (r, 2.0f);
            const float t = juce::jlimit (0.0f, 1.0f, (shown - low) / (high - low));
            auto fill = top ? r.withHeight (r.getHeight() * (1.0f - t)) : r.withTrimmedTop (r.getHeight() * (1.0f - t));
            g.setColour (colour);
            g.fillRoundedRectangle (fill, 2.0f);
            if (peakHold > low && ! top)
            {
                const float py = r.getY() + r.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, (peakHold - low) / (high - low)));
                g.setColour (peakHold > -0.1f ? col::record : col::text.withAlpha (0.7f));
                g.fillRect (r.getX(), py - 1.0f, r.getWidth(), 2.0f);
            }
        }

    private:
        std::function<float()> value;
        float low, high, shown, peakHold = -100.0f;
        int holdTicks = 0;
        bool top;
        juce::Colour colour;

        void timerCallback() override
        {
            const float v = value();
            shown = top ? v : juce::jmax (v, shown - 1.2f);   // level bars fall at ~36 dB/s
            if (! top)
            {
                if (v >= peakHold) { peakHold = v; holdTicks = 45; }
                else if (--holdTicks <= 0) peakHold = juce::jmax (low, peakHold - 1.0f);
            }
            repaint();
        }
    };

    //==============================================================================
    /** The figure of a processor's window: the machine that does with its parts what the processor does with the sound, its parts
        the controls (src/fx/figure, FxFigures.cpp). None for one whose window is a picture already. */
    std::unique_ptr<juce::Component> figureFor (Processor&);

    class Editor : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit Editor (Processor& p)
            : juce::AudioProcessorEditor (p), proc (p),
              bypass (p, "bypass", "Bypass", col::record),
              inOn (p, "inOn", "In"), outOn (p, "outOn", "Out"),
              inKnob (p, "in"), outKnob (p, "out")
        {
            setOpaque (true);
            title.setText (p.info.name, juce::dontSendNotification);
            title.setFont (font (15.0f, true));
            title.setColour (juce::Label::textColourId, col::text);
            addAndMakeVisible (title);
            subtitle.setText (p.info.blurb, juce::dontSendNotification);
            subtitle.setFont (font (11.0f));
            subtitle.setColour (juce::Label::textColourId, col::textFaint);
            subtitle.setMinimumHorizontalScale (0.92f);         // words that do not fit end in dots, never squeezed; the tooltip has them all
            subtitle.setTooltip (p.info.blurb);
            title.setTooltip (p.info.blurb);
            if (p.info.titleTail.isNotEmpty())
            {
                // a long name: its tail under the name, one size down; the description moves to the tooltip
                subtitle.setText (p.info.titleTail, juce::dontSendNotification);
                subtitle.setFont (font (13.0f));
                subtitle.setColour (juce::Label::textColourId, col::textDim);
            }
            addAndMakeVisible (subtitle);

            addAndMakeVisible (bypass);
            bypass.setTooltip ("Bypass (stays in circuit, latency kept)");
            // switched out at the console (resting off the graph): Bypass shows on, and a click brings the effect in
            // through the console's own switch, one undo step (tonkori::bypass; Build 71)
            bypass.onClick = [this] { if (restingShown && proc.bringIn != nullptr) proc.bringIn(); refreshBypass(); };
            if (p.info.hasInOut)
            {
                for (auto* c : { (juce::Component*) &inOn, (juce::Component*) &outOn, (juce::Component*) &inKnob, (juce::Component*) &outKnob })
                    addAndMakeVisible (c);
                // an instrument has no sound coming in: a gain on it did nothing (30 Dec, group 251)
                if (! hasInput()) { inOn.setVisible (false); inKnob.setVisible (false); }
                inOn.setTooltip ("Input gain on / off");
                outOn.setTooltip ("Output gain on / off");
            }

            for (int i = 0; i < 5; ++i)
            {
                auto* b = slots.add (new juce::TextButton (juce::String (i + 1)));
                b->setTooltip ("Quick preset " + juce::String (i + 1) + ": click to recall, Cmd-click (Ctrl-click) to store");
                b->onClick = [this, i]
                {
                    const auto m = juce::ModifierKeys::currentModifiers;
                    if (m.isCommandDown() || m.isCtrlDown() || ! proc.quickSlotUsed (i)) proc.storeQuickSlot (i);
                    else proc.recallQuickSlot (i);
                    refreshSlots();
                };
                addAndMakeVisible (b);
            }

            presets.setButtonText ("Presets");
            presets.setComponentID ("fx.presets");
            presets.onClick = [this] { showPresetMenu(); };
            addAndMakeVisible (presets);
            prevPreset.setTooltip ("The previous preset");
            nextPreset.setTooltip ("The next preset");
            prevPreset.setComponentID ("fx.presetPrev");
            nextPreset.setComponentID ("fx.presetNext");
            prevPreset.onClick = [this] { proc.stepPreset (-1); refreshPresetLabel(); };
            nextPreset.onClick = [this] { proc.stepPreset (+1); refreshPresetLabel(); };
            addAndMakeVisible (prevPreset);
            addAndMakeVisible (nextPreset);
            refreshPresetLabel();
            reset.setButtonText ("Reset");
            reset.setTooltip ("Every control back to its default");
            reset.onClick = [this] { proc.resetToDefaults(); };
            addAndMakeVisible (reset);
            channels.setButtonText ("Channels");
            channels.setTooltip ("Choose which channels are processed (the others pass through, time-aligned)");
            channels.onClick = [this] { showChannelMenu(); };
            addAndMakeVisible (channels);
            scaleButton.setButtonText ("100%");
            scaleButton.onClick = [this] { showScaleMenu(); };
            addAndMakeVisible (scaleButton);

            panel = p.createPanel();
            addAndMakeVisible (*panel);
            figure = figureFor (p);
            if (figure != nullptr) addChildComponent (*figure);

            scale = (float) juce::jlimit (1.0, 2.0, (double) getProps().getDoubleValue ("tkFxScale", 1.0));
            applyScale();
            refreshSlots();
            startTimerHz (4);
        }

        static constexpr int headerHeight = 66;

        void paint (juce::Graphics& g) override
        {
            g.fillAll (col::bg);
            auto h = getLocalBounds().removeFromTop (juce::roundToInt (headerHeight * scale)).toFloat();
            g.setColour (col::panel);
            g.fillRect (h);
            g.setColour (col::line);
            g.drawHorizontalLine (juce::roundToInt (h.getBottom()) - 1, 0.0f, (float) getWidth());
            // the Tonkori tree, at the left of the header, the height of its two lines
            const auto mark = juce::Rectangle<float> (12.0f, 9.0f, markWidth - 8.0f, (float) headerHeight - 18.0f);
            tonkori::ui::drawPluginMark (g, mark.transformedBy (juce::AffineTransform::scale (scale)), col::text.withAlpha (0.82f),
                                         tonkori::ui::relief::on() ? tonkori::ui::relief::amount() : 0.0f);
            // the processor's own emblem, if it has one, before its name
            if (proc.info.emblem != nullptr && ! emblemBox.isEmpty())
                proc.info.emblem (g, emblemBox.transformedBy (juce::AffineTransform::scale (scale)), col::text);
        }

        /** Where the emblem is drawn, before the name (unscaled; empty for a processor without one). */
        juce::Rectangle<float> emblemArea() const { return emblemBox; }

        static constexpr float markWidth = 48.0f;

        void resized() override
        {
            const auto s = juce::AffineTransform::scale (scale);
            auto layoutAt = [&] (juce::Component& c, juce::Rectangle<int> r) { c.setTransform (s); c.setBounds (r); };

            const int W = proc.info.width;
            auto top = juce::Rectangle<int> (0, 0, W, headerHeight).reduced (10, 6).withTrimmedLeft ((int) markWidth);
            auto line1 = top.removeFromTop (26);
            auto line2 = top.withTrimmedTop (4);

            // line 1: buttons from the right. The name keeps the width it needs: in a narrow window the five slots go down
            // to line 2, then the preset button gives some of its width
            const int nameNeeds = (proc.info.emblem != nullptr ? 23 : 0) + title.getBorderSize().getLeftAndRight() + 2
                                      + (int) std::ceil (juce::GlyphArrangement::getStringWidth (title.getFont(), title.getText()));
            const int slotsWide = 5 * 24 + 4 * 2, others = 52 + 4 + 54 + 4 + 20 + 20 + 8 + 72 + 6 + 64 + 8;
            int presetWide = 132;
            const bool slotsBelow = line1.getWidth() - others - presetWide - slotsWide - 8 < nameNeeds;
            const bool channelsBelow = slotsBelow && line1.getWidth() - others - 92 < nameNeeds;      // the longest name: Channels goes down with them
            if (slotsBelow) presetWide = juce::jlimit (92, 132, line1.getWidth() - (channelsBelow ? others - 78 : others) - nameNeeds);
            auto right = line1;
            layoutAt (scaleButton, right.removeFromRight (52)); right.removeFromRight (4);
            layoutAt (reset, right.removeFromRight (54)); right.removeFromRight (4);
            layoutAt (nextPreset, right.removeFromRight (20));
            layoutAt (presets, right.removeFromRight (presetWide));
            layoutAt (prevPreset, right.removeFromRight (20)); right.removeFromRight (8);
            auto layoutSlots = [&] (juce::Rectangle<int> s) { for (int i = 4; i >= 0; --i) { layoutAt (*slots[i], s.removeFromRight (24)); s.removeFromRight (2); } };
            if (! slotsBelow) { layoutSlots (right.removeFromRight (slotsWide)); right.removeFromRight (8); }
            if (! channelsBelow) { layoutAt (channels, right.removeFromRight (72)); right.removeFromRight (6); }
            layoutAt (bypass, right.removeFromRight (64)); right.removeFromRight (8);
            // an emblem goes before the name, centred on its line; the name (and a tail beneath it) move right by its width
            int nameIndent = 0;
            emblemBox = {};
            if (proc.info.emblem != nullptr)
            {
                emblemBox = juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ (float) right.getX() + 4.0f + 9.0f, (float) line1.getCentreY() });
                nameIndent = 23;
            }
            layoutAt (title, right.withTrimmedLeft (nameIndent));

            // line 2: input / output gain on the right, the description on the left
            auto r2 = line2;
            if (proc.info.hasInOut)
            {
                const int gw = W >= 800 ? 170 : 140;
                layoutAt (outKnob, r2.removeFromRight (gw)); r2.removeFromRight (4);
                layoutAt (outOn, r2.removeFromRight (42).reduced (0, 2)); r2.removeFromRight (14);
                if (hasInput())
                {
                layoutAt (inKnob, r2.removeFromRight (gw)); r2.removeFromRight (4);
                layoutAt (inOn, r2.removeFromRight (42).reduced (0, 2)); r2.removeFromRight (10);
                }
            }
            if (slotsBelow) { layoutSlots (r2.removeFromRight (slotsWide)); r2.removeFromRight (10); }
            if (channelsBelow) { layoutAt (channels, r2.removeFromRight (72)); r2.removeFromRight (10); }
            layoutAt (subtitle, r2.withTrimmedLeft (nameIndent));

            if (figure != nullptr) layoutAt (*figure, juce::Rectangle<int> (0, headerHeight, W, juce::jmax (1, figureHeight())));
            layoutAt (*panel, juce::Rectangle<int> (0, headerHeight + figureHeight(), W, proc.info.height));
        }

    private:
        Processor& proc;
        bool hasInput() const { return proc.info.kind != Info::Kind::instrument; }
        juce::Label title, subtitle;
        juce::Rectangle<float> emblemBox;
        Toggle bypass, inOn, outOn;
        struct InlineGain : public juce::Component
        {
            InlineGain (Processor& p, const juce::String& id) : param (p.apvts.getParameter (id))
            {
                s.setSliderStyle (juce::Slider::LinearHorizontal);
                s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20);
                s.setColour (juce::Slider::textBoxTextColourId, col::text);
                a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, s);
                s.setDoubleClickReturnValue (true, 0.0);
                s.textFromValueFunction = [] (double v) { return dbText ((float) v, 2); };
                s.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-+.0123456789").getDoubleValue(); };
                addAndMakeVisible (s);
                watch = std::make_unique<ParamWatch> (param, [this] (float v) { showOnSlider (s, param, v); });
            }
            void resized() override { s.setBounds (getLocalBounds()); }
            juce::AudioProcessorParameter* param;
            tonkori::ui::FineSlider s;
            std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a;
            std::unique_ptr<ParamWatch> watch;
        };
        InlineGain inKnob, outKnob;
        juce::OwnedArray<juce::TextButton> slots;
        juce::TextButton presets, reset, channels, scaleButton;
        juce::TextButton prevPreset { "<" }, nextPreset { ">" };
        std::unique_ptr<juce::Component> panel, figure;
        float scale = 1.0f;

        static juce::PropertiesFile& getProps()
        {
            static juce::ApplicationProperties props;
            static bool init = false;
            if (! init)
            {
                juce::PropertiesFile::Options o;
                o.applicationName = "Tonkori DAW";
                o.filenameSuffix = ".settings";
                o.folderName = "Tonkori DAW";
                o.osxLibrarySubFolder = "Application Support";
                props.setStorageParameters (o);
                init = true;
            }
            return *props.getUserSettings();
        }

        void applyScale()
        {
            scaleButton.setButtonText (juce::String (juce::roundToInt (scale * 100)) + "%");
            if (figure != nullptr) figure->setVisible (figureHeight() > 0);
            setSize (juce::roundToInt (proc.info.width * scale), juce::roundToInt ((proc.info.height + figureHeight() + headerHeight) * scale));
            resized();
        }

        void refreshSlots()
        {
            for (int i = 0; i < slots.size(); ++i)
                slots[i]->setColour (juce::TextButton::buttonColourId, proc.quickSlotUsed (i) ? col::accent.withAlpha (0.35f) : col::panelHi);
        }

        void timerCallback() override { refreshSlots(); refreshPresetLabel(); refreshBypass(); }

        /** The host's rest shown on the Bypass button (its own parameter shows itself). */
        void refreshBypass()
        {
            const bool resting = proc.hostResting != nullptr && proc.hostResting();
            if (resting != restingShown || (resting && ! bypass.getToggleState()))
            {
                restingShown = resting;
                if (! bypass.isMouseButtonDown()) bypass.setToggleState (proc.bypassShown(), juce::dontSendNotification);
            }
        }
        bool restingShown = false;

        /** The preset button names the preset loaded, with "*" once a setting has moved from it. */
        void refreshPresetLabel()
        {
            const auto name = proc.currentPresetName();
            const auto text = name.isEmpty() ? juce::String ("Presets") : name + (proc.currentPresetModified() ? " *" : "");
            if (presets.getButtonText() != text) presets.setButtonText (text);
            juce::String tip;
            for (auto& pr : proc.factoryPresets()) if (pr.name == name) { tip = pr.description; break; }
            presets.setTooltip (name.isEmpty() ? juce::String ("Factory presets and yours") : name + (tip.isNotEmpty() ? ": " + tip : juce::String()));
        }

        void showScaleMenu()
        {
            juce::PopupMenu m;
            for (float s : { 1.0f, 1.25f, 1.5f, 1.75f, 2.0f })
                m.addItem (juce::String (juce::roundToInt (s * 100)) + "%", true, std::abs (s - scale) < 0.01f, [this, s]
                {
                    scale = s;
                    getProps().setValue ("tkFxScale", (double) s);
                    applyScale();
                });
            if (figure != nullptr)
            {
                m.addSeparator();
                m.addItem (roomForFigure() ? "Show the Figure" : "Show the Figure (no room for it on this screen at this size)", true, figuresShown(), [this] { getProps().setValue ("tkFxFigures", ! figuresShown()); applyScale(); });
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scaleButton));
        }

        /** The machine above the controls (src/fx/figure), for every window alike: shown or not, as it was last chosen. */
        static bool figuresShown() { return getProps().getBoolValue ("tkFxFigures", true); }
    public:
        static int figureHeightFor (int width) { return juce::roundToInt (width * 0.315f) + 24; }
        /** Whether the window with its figure still goes on a screen this high (in points): if not, the controls come first. */
        static bool figureFits (int width, int panelHeight, float scale, int screenHeight) { return (float) (panelHeight + figureHeightFor (width) + headerHeight) * scale + 60.0f <= (float) screenHeight; }
        static int& screenHeightForTests() { static int asked = 0; return asked; }          // (a self-test says how high its screen is: the build machines' are low. 0: the screen there is)
    private:
        bool roomForFigure() const { if (const int asked = screenHeightForTests(); asked > 0) return figureFits (proc.info.width, proc.info.height, scale, asked); const auto* d = isShowing() ? juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()) : juce::Desktop::getInstance().getDisplays().getPrimaryDisplay(); return d == nullptr || figureFits (proc.info.width, proc.info.height, scale, juce::roundToInt (d->userBounds.getHeight())); }
        int figureHeight() const { return figure != nullptr && figuresShown() && roomForFigure() ? figureHeightFor (proc.info.width) : 0; }

        void showChannelMenu()
        {
            juce::PopupMenu m;
            const int n = proc.numMainChannels();
            static const char* names[] = { "L", "R", "C", "LFE", "Ls", "Rs", "Lrs", "Rrs" };
            for (int c = 0; c < juce::jmin (n, 32); ++c)
            {
                const bool on = (proc.getChannelMask() & (1u << (unsigned) c)) != 0;
                const juce::String label = n <= 2 ? juce::String (c == 0 ? "Left" : "Right")
                                                  : (juce::String (c + 1) + (c < 8 && n <= 8 ? juce::String ("  ") + names[c] : juce::String()));
                m.addItem (label, true, on, [this, c] { proc.setChannelMask (proc.getChannelMask() ^ (1u << (unsigned) c)); });
            }
            m.addSeparator();
            m.addItem ("All channels", [this] { proc.setChannelMask (0xffffffff); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (channels));
        }

        void showPresetMenu()
        {
            juce::PopupMenu m;
            const auto current = proc.currentPresetName();
            m.addItem ("Find a Preset...", [this] { showPresetBrowser(); });
            m.addSeparator();
            auto factory = proc.factoryPresets();
            if (! factory.empty())
            {
                m.addSectionHeader ("Factory");
                juce::StringArray cats (presetCategories());
                for (auto& pr : factory) if (! cats.contains (pr.category)) cats.add (pr.category);
                for (auto& c : cats)
                {
                    juce::PopupMenu sub;
                    for (auto& pr : factory)
                        if (pr.category == c)
                            sub.addItem (pr.name, true, pr.name == current, [this, pr] { proc.applyFactoryPreset (pr); refreshPresetLabel(); });
                    if (sub.getNumItems() > 0) m.addSubMenu (c.isEmpty() ? juce::String ("Other") : c, sub);
                }
            }
            auto files = proc.userPresetFiles();
            if (! files.isEmpty())
            {
                m.addSectionHeader ("Yours");
                for (auto& f : files)
                    m.addItem (f.getFileNameWithoutExtension(), true, f.getFileNameWithoutExtension() == current,
                               [this, f] { proc.loadUserPreset (f); refreshPresetLabel(); });
            }
            m.addSeparator();
            m.addItem ("Save Preset As...", [this] { askToSave(); });
            const auto mine = proc.userPresetFile (current);
            const bool currentIsMine = current.isNotEmpty() && mine.existsAsFile();
            m.addItem ("Rename This Preset...", currentIsMine, false, [this, mine] { askToRename (mine); });
            m.addItem ("Delete This Preset", currentIsMine, false, [this, mine]
            {
                proc.deleteUserPreset (mine);
                proc.apvts.state.removeProperty ("tkPresetName", nullptr);
                refreshPresetLabel();
            });
            m.addItem ("Show Presets Folder", [this]
            {
                auto f = proc.userPresetFolder();
                f.createDirectory();
                f.revealToUser();
            });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presets));
        }

        void askToSave()
        {
            auto* aw = new juce::AlertWindow ("Save Preset As", "A name for this setting of " + proc.info.name + ", and a line about it:", juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", proc.currentPresetName().isNotEmpty() ? proc.currentPresetName() : juce::String ("My Preset"), "Name");
            aw->addTextEditor ("description", {}, "What it does (optional)");
            aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            tonkori::ui::focusField (*aw, "name");
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
            {
                if (r == 1) proc.saveUserPreset (aw->getTextEditorContents ("name").trim(), aw->getTextEditorContents ("description").trim());
                refreshPresetLabel();
            }), true);
        }

        void askToRename (juce::File f)
        {
            auto* aw = new juce::AlertWindow ("Rename Preset", "A new name for \"" + f.getFileNameWithoutExtension() + "\":", juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", f.getFileNameWithoutExtension());
            aw->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            tonkori::ui::focusField (*aw, "name");
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, f] (int r)
            {
                if (r == 1) proc.renameUserPreset (f, aw->getTextEditorContents ("name").trim());
                refreshPresetLabel();
            }), true);
        }

    public:
        /** Find a Preset: every preset (factory and yours) by name, category, tag or description; choosing one loads it,
            so the arrow keys audition them; Return or a double-click closes the list. */
        class PresetBrowser : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
        {
        public:
            PresetBrowser (Processor& p, std::function<void()> changed) : proc (p), onChange (std::move (changed))
            {
                setComponentID ("fx.presetBrowser");
                all = proc.allPresetEntries();
                search.setTextToShowWhenEmpty ("Search " + juce::String ((int) all.size()) + " presets", juce::Colours::grey);
                search.addListener (this);
                addAndMakeVisible (search);
                list.setModel (this);
                list.setRowHeight (22);
                addAndMakeVisible (list);
                about.setJustificationType (juce::Justification::topLeft);
                about.setMinimumHorizontalScale (1.0f);
                addAndMakeVisible (about);
                filter();
                setSize (420, 420);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (8);
                search.setBounds (r.removeFromTop (26));
                r.removeFromTop (6);
                about.setBounds (r.removeFromBottom (54));
                r.removeFromBottom (6);
                list.setBounds (r);
            }
            void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }
            void setQuery (const juce::String& q) { search.setText (q, juce::dontSendNotification); filter(); }  // the editor's own change message is posted, not sent
            int shownCount() const { return (int) shown.size(); }
            void choose (int row) { list.selectRow (row); }

        private:
            Processor& proc;
            std::function<void()> onChange;
            std::vector<Processor::PresetEntry> all;
            std::vector<int> shown;
            juce::TextEditor search;
            juce::ListBox list;
            juce::Label about;

            void filter()
            {
                shown.clear();
                juce::StringArray words;
                words.addTokens (search.getText().toLowerCase(), " ", "\"");
                words.removeEmptyStrings();
                for (int i = 0; i < (int) all.size(); ++i)
                {
                    const auto& e = all[(size_t) i];
                    const auto hay = (e.name + " " + e.category + " " + e.description + " " + e.basis + " " + e.preset.tags.joinIntoString (" ")).toLowerCase();
                    bool ok = true;
                    for (auto& w : words) if (! hay.contains (w)) { ok = false; break; }
                    if (ok) shown.push_back (i);
                }
                list.updateContent();
                list.repaint();
            }
            void textEditorTextChanged (juce::TextEditor&) override { filter(); }
            void textEditorReturnKeyPressed (juce::TextEditor&) override
            {
                if (! shown.empty()) { list.selectRow (juce::jmax (0, list.getSelectedRow())); close(); }
            }
            void textEditorEscapeKeyPressed (juce::TextEditor&) override { close(); }
            int getNumRows() override { return (int) shown.size(); }
            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (row < 0 || row >= (int) shown.size()) return;
                const auto& e = all[(size_t) shown[(size_t) row]];
                if (selected) g.fillAll (col::accent.withAlpha (0.35f));
                g.setColour (col::text);
                g.setFont (13.0f);
                g.drawText (e.name, 6, 0, w - 140, h, juce::Justification::centredLeft, true);
                g.setColour (col::text.withAlpha (0.55f));
                g.setFont (11.0f);
                g.drawText (e.factory ? e.category : juce::String ("Yours"), w - 134, 0, 128, h, juce::Justification::centredRight, true);
            }
            void selectedRowsChanged (int row) override
            {
                if (row < 0 || row >= (int) shown.size()) return;
                const auto& e = all[(size_t) shown[(size_t) row]];
                proc.loadEntry (e);
                about.setText (e.description + (e.basis.isNotEmpty() && e.basis != "Tonkori's original set" ? "\nBasis: " + e.basis : juce::String()),
                               juce::dontSendNotification);
                if (onChange) onChange();
            }
            void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { close(); }
            void close()
            {
                if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
            }
        };

        void showPresetBrowser()
        {
            juce::Component::SafePointer<Editor> safe (this);
            auto b = std::make_unique<PresetBrowser> (proc, [safe] { if (safe != nullptr) safe->refreshPresetLabel(); });
            juce::CallOutBox::launchAsynchronously (std::move (b), presets.getScreenBounds(), nullptr);
        }
    };

    //==============================================================================
    /** Lock-free capture of a mono mix for spectrum displays (audio thread writes). */
    class SpectrumTap
    {
    public:
        static constexpr int order = 12, size = 1 << order;

        template<typename SampleType>   // a display: read from a 64-bit block or a 32-bit one
        void push (const juce::AudioBuffer<SampleType>& b, int numChannels)
        {
            const int n = b.getNumSamples();
            const double g = 1.0 / (double) juce::jmax (1, numChannels);
            int w = writePos.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                double s = 0;
                for (int c = 0; c < numChannels; ++c) s += (double) b.getSample (c, i);
                ring[(size_t) w].store ((float) (s * g), std::memory_order_relaxed);
                w = (w + 1) & (size - 1);
            }
            writePos.store (w, std::memory_order_release);
        }

        /** Smoothed magnitudes (dB) at the given frequencies. */
        void spectrum (double rate, const std::vector<float>& freqs, std::vector<float>& outDb)
        {
            std::array<float, size * 2> data {};
            const int w = writePos.load (std::memory_order_acquire);
            for (int i = 0; i < size; ++i)
            {
                const float win = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (size - 1));
                data[(size_t) i] = ring[(size_t) ((w + i) & (size - 1))].load (std::memory_order_relaxed) * win;
            }
            fft.performFrequencyOnlyForwardTransform (data.data());
            outDb.resize (freqs.size());
            for (size_t k = 0; k < freqs.size(); ++k)
            {
                const double bin = freqs[k] / rate * size;
                const int b0 = juce::jlimit (1, size / 2 - 1, (int) bin);
                const float m = data[(size_t) b0] * (1.0f - (float) (bin - b0)) + data[(size_t) juce::jmin (size / 2 - 1, b0 + 1)] * (float) (bin - b0);
                const float db = juce::Decibels::gainToDecibels (m * 4.0f / (float) size, -120.0f);
                if (smooth.size() != freqs.size()) smooth.assign (freqs.size(), -120.0f);
                smooth[k] = db > smooth[k] ? db : smooth[k] - 1.5f;
                outDb[k] = smooth[k];
            }
        }

        /** The region of pitch that carries what is sounding now, for a display's colours (0 to 7; -1 in silence). */
        double region (double rate)
        {
            const int w = writePos.load (std::memory_order_acquire);
            return ear.hear (rate, [&] (int i) { return ring[(size_t) ((w - spectral::Measurer::size + i + size) & (size - 1))].load (std::memory_order_relaxed); });
        }

    private:
        spectral::Ear ear;
        std::array<std::atomic<float>, size> ring {};      // read by the panel while the audio thread writes (relaxed: plain loads and stores)
        std::atomic<int> writePos { 0 };
        juce::dsp::FFT fft { order };
        std::vector<float> smooth;
    };
}

namespace tonkori::fx
{
    using namespace ui;   // the processors' panels use these controls directly
}

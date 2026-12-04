#pragma once

#include <JuceHeader.h>

/*  Tonkori visual language: dark, quiet surfaces; colour only where it carries meaning
    (blue = selection/active, red = record, green = play, amber = warning). */
namespace tonkori::ui
{
    //==============================================================================
    /** An interface colour theme. */
    struct Palette
    {
        const char* name;
        bool light;
        juce::uint32 bg, panel, panelHi, lane, laneAlt, line, lineStrong, text, textDim, textFaint,
                     accent, record, play, warn, playhead, gain;
        std::array<juce::uint32, 10> tracks;
    };

    inline const std::vector<Palette>& palettes()
    {
        static const std::vector<Palette> p {
            { "Tonkori Night", false,
              0xff15171b, 0xff1c1f25, 0xff242830, 0xff1a1d22, 0xff1d2026, 0xff2c3139, 0xff3a404a, 0xffe4e7eb, 0xff8f97a3, 0xff5d6470,
              0xff4c9aff, 0xffe5484d, 0xff3dd68c, 0xffffb224, 0xfff2f4f7, 0xfff5d76e,
              { 0xff5b8def, 0xff4fb6a5, 0xffd2a24c, 0xffc9677a, 0xff8f79d9, 0xff6fae5e, 0xffd17f4f, 0xff5aa6c8, 0xffb7739d, 0xff9a9f4f } },
            { "Lichen", false,     // grey-green stone, sage, a lichen-yellow accent
              0xff181c19, 0xff1f2420, 0xff28302a, 0xff1c211d, 0xff1f2520, 0xff2f3830, 0xff3e4a40, 0xffe3e8dc, 0xff9aa596, 0xff667064,
              0xffbcd065, 0xffd4644f, 0xff7fc98a, 0xffe2b74e, 0xfff0f3e6, 0xffe8d98a,
              { 0xffa3b18a, 0xff7f9c7a, 0xffc9b46a, 0xffb98b6e, 0xff8aa3a0, 0xffbcd065, 0xff9c8fae, 0xff6f8f6a, 0xffcfa58a, 0xff8c9a5b } },
            { "Grey-Blue", false,  // slate and dusty blue
              0xff181c22, 0xff1f252d, 0xff283039, 0xff1c2128, 0xff1f252c, 0xff2e3640, 0xff3d4754, 0xffdde4ec, 0xff929eae, 0xff626d7c,
              0xff82acd4, 0xffe06c6c, 0xff6cc7a2, 0xffe6b766, 0xfff2f5f9, 0xffe9d78c,
              { 0xff82acd4, 0xff7fb5b0, 0xffc3b07c, 0xffc08a92, 0xff9a93c9, 0xff8db38a, 0xffc99a7a, 0xff6f9dbd, 0xffb08fae, 0xffa3a782 } },
            { "Tidepool", false,   // petrol and sea-glass
              0xff0f1a1d, 0xff142226, 0xff1b2d32, 0xff11201f, 0xff132424, 0xff21373b, 0xff2d4a4f, 0xffd8eeee, 0xff8fb3b3, 0xff5b7c7d,
              0xff4fd1c5, 0xffe86a5c, 0xff69d48c, 0xfff0c05a, 0xffeefcfa, 0xfff0e08c,
              { 0xff4fd1c5, 0xff5aa6c8, 0xffe0b25c, 0xffe07b6a, 0xff9d8fe0, 0xff74c486, 0xffe08f55, 0xff4f9fd1, 0xffc982b4, 0xffb7c45a } },
            { "Ochre & Indigo", false,  // unconventional: indigo night with an ochre accent
              0xff17162a, 0xff1f1d36, 0xff292742, 0xff1b1a2f, 0xff1e1c33, 0xff302d4c, 0xff3f3b5f, 0xffece6d8, 0xffa59fb8, 0xff6e6888,
              0xffd9a441, 0xffe0605a, 0xff6fcf97, 0xfff2c45a, 0xfffaf3e3, 0xfff0d27a,
              { 0xffd9a441, 0xff7f8ce0, 0xffc96f5a, 0xff5fb3a8, 0xffb88ad6, 0xff9fbf6a, 0xffe08f55, 0xff6aa6d9, 0xffd47fa6, 0xffc7c26a } },
            { "Oxblood", false,    // unconventional: oxblood and copper
              0xff1b1313, 0xff241919, 0xff2f2121, 0xff1f1616, 0xff231818, 0xff3a2828, 0xff4b3434, 0xffefe3dc, 0xffb39e96, 0xff7d6862,
              0xffd98c5f, 0xffe24f4f, 0xff7fc98a, 0xffe7b65a, 0xfffbf1ea, 0xffeed48a,
              { 0xffd98c5f, 0xffc9a86a, 0xffa86a6a, 0xff8fa38a, 0xffb58fb8, 0xffd4b48a, 0xff9a7fa6, 0xff7f9cb3, 0xffc78a8a, 0xffa3a06a } },
            { "Lavender Dusk", false,
              0xff1b1a22, 0xff23212c, 0xff2c2a37, 0xff1e1d26, 0xff21202a, 0xff33303f, 0xff433f52, 0xffebe7f2, 0xffa29db3, 0xff6f6a82,
              0xffb9a3e3, 0xffe5677a, 0xff7fd1a8, 0xffeec16b, 0xfff8f5fd, 0xffefdc93,
              { 0xffb9a3e3, 0xff8fb8e0, 0xffe0bf8a, 0xffe08fa3, 0xff9fd1c0, 0xffc8a3d9, 0xffe0a37f, 0xff7fa3d9, 0xffd99fc8, 0xffb8c48a } },
            { "Persimmon", false,  // charcoal with a persimmon accent
              0xff161617, 0xff1e1e20, 0xff28282b, 0xff1a1a1c, 0xff1d1d20, 0xff2e2e32, 0xff3d3d42, 0xffeeeae6, 0xff9d9a96, 0xff6a6865,
              0xffff7a45, 0xffe5484d, 0xff3dd68c, 0xffffb224, 0xfff7f4f0, 0xfff5d76e,
              { 0xffff7a45, 0xff5fb3a8, 0xffe8c15a, 0xffd16a8a, 0xff8f86e0, 0xff7fbf6a, 0xffe0a050, 0xff5aa6d8, 0xffc77fb8, 0xffb0b55a } },
            { "Paper", true,       // light: warm paper, ink-blue accent
              0xffefebe3, 0xffe6e1d6, 0xffdcd6c8, 0xfff3f0ea, 0xffece8df, 0xffcfc8b8, 0xffb8b09e, 0xff26241f, 0xff5d584e, 0xff8c8678,
              0xff2f63a3, 0xffc8333a, 0xff1f9a5c, 0xffb7791f, 0xff1f1d19, 0xffa67c00,
              { 0xff3f6fb5, 0xff2f8f80, 0xffa77d1f, 0xffad4a5f, 0xff6a55b5, 0xff4f8a3f, 0xffb35f2f, 0xff2f80a6, 0xff954f80, 0xff7a7f2f } },
            { "Moss & Bone", true, // light: bone and moss
              0xffece9df, 0xffe2ded1, 0xffd7d2c2, 0xfff1eee6, 0xffe9e6dc, 0xffcbc6b4, 0xffb3ad98, 0xff2b2e27, 0xff5e6355, 0xff8a8e80,
              0xff5f7f3f, 0xffb8433a, 0xff2f8a4f, 0xffa8741f, 0xff22251f, 0xff8f7a1f,
              { 0xff5f7f3f, 0xff3f7f7a, 0xff9f7f2f, 0xffa0524f, 0xff6a5f9f, 0xff7a8f3f, 0xffa8652f, 0xff3f6f8f, 0xff8f4f7a, 0xff6f6f2f } },
            { "Fog", true,         // light: fog grey-blue
              0xffe6eaee, 0xffdce1e7, 0xffd0d7df, 0xffeef1f4, 0xffe6eaef, 0xffc3cbd5, 0xffa9b3bf, 0xff1f2933, 0xff52606d, 0xff7b8794,
              0xff3d6fa5, 0xffc63d45, 0xff21945d, 0xffb07a1a, 0xff15202b, 0xff9a7a10,
              { 0xff3d6fa5, 0xff2f8a85, 0xffa1801f, 0xffaa4a62, 0xff6650b0, 0xff4f8a40, 0xffad5f30, 0xff2f7fa8, 0xff944f84, 0xff767b2f } },
        };
        return p;
    }

    /** "Auto" pairs: one theme for macOS dark mode, one for light mode. */
    struct AutoPair { const char* name; const char* dark; const char* light; };
    inline const std::vector<AutoPair>& autoPairs()
    {
        static const std::vector<AutoPair> a {
            { "Auto: Tonkori Night / Paper", "Tonkori Night", "Paper" },
            { "Auto: Lichen / Moss & Bone", "Lichen", "Moss & Bone" },
            { "Auto: Grey-Blue / Fog", "Grey-Blue", "Fog" },
        };
        return a;
    }

    inline const Palette* findPalette (const juce::String& name)
    {
        for (auto& p : palettes()) if (name == p.name) return &p;
        return nullptr;
    }

    namespace colours
    {
        // Set by the current theme (applyPalette); read at paint time.
        inline juce::Colour bg         { 0xff15171b };
        inline juce::Colour panel      { 0xff1c1f25 };
        inline juce::Colour panelHi    { 0xff242830 };
        inline juce::Colour lane       { 0xff1a1d22 };
        inline juce::Colour laneAlt    { 0xff1d2026 };
        inline juce::Colour line       { 0xff2c3139 };
        inline juce::Colour lineStrong { 0xff3a404a };
        inline juce::Colour text       { 0xffe4e7eb };
        inline juce::Colour textDim    { 0xff8f97a3 };
        inline juce::Colour textFaint  { 0xff5d6470 };
        inline juce::Colour accent     { 0xff4c9aff };
        inline juce::Colour record     { 0xffe5484d };
        inline juce::Colour play       { 0xff3dd68c };
        inline juce::Colour warn       { 0xffffb224 };
        inline juce::Colour selection  { 0x334c9aff };
        inline juce::Colour playhead   { 0xfff2f4f7 };
        inline juce::Colour gain       { 0xfff5d76e };   // clip gain lines
        inline bool lightTheme = false;
        inline std::array<juce::uint32, 10> trackPalette { 0xff5b8def, 0xff4fb6a5, 0xffd2a24c, 0xffc9677a, 0xff8f79d9,
                                                          0xff6fae5e, 0xffd17f4f, 0xff5aa6c8, 0xffb7739d, 0xff9a9f4f };

        inline juce::Colour trackColour (int index)
        {
            return juce::Colour (trackPalette[(size_t) (((index % 10) + 10) % 10)]);
        }

        /** Text that reads on a coloured fill (clip headers, markers). */
        inline juce::Colour onFill (juce::Colour fill)
        {
            return fill.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff15171b) : juce::Colour (0xfff4f4f4);
        }
    }

    /** Sets the theme's colours (paint-time colours change at once). */
    inline void applyPalette (const Palette& p)
    {
        using namespace colours;
        bg = juce::Colour (p.bg); panel = juce::Colour (p.panel); panelHi = juce::Colour (p.panelHi);
        lane = juce::Colour (p.lane); laneAlt = juce::Colour (p.laneAlt); line = juce::Colour (p.line); lineStrong = juce::Colour (p.lineStrong);
        text = juce::Colour (p.text); textDim = juce::Colour (p.textDim); textFaint = juce::Colour (p.textFaint);
        accent = juce::Colour (p.accent); record = juce::Colour (p.record); play = juce::Colour (p.play); warn = juce::Colour (p.warn);
        playhead = juce::Colour (p.playhead); gain = juce::Colour (p.gain);
        selection = accent.withAlpha (p.light ? 0.25f : 0.2f);
        lightTheme = p.light;
        trackPalette = p.tracks;
    }

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain));
    }

    //==============================================================================
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel() { refreshColours(); }

        /** Re-reads the theme colours (after applyPalette). */
        void refreshColours()
        {
            using namespace colours;
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::DocumentWindow::backgroundColourId, bg);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, accent);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::Label::textColourId, text);
            setColour (juce::TextEditor::backgroundColourId, bg);
            setColour (juce::TextEditor::outlineColourId, line);
            setColour (juce::TextEditor::focusedOutlineColourId, accent);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.4f));
            setColour (juce::CaretComponent::caretColourId, accent);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
            setColour (juce::PopupMenu::headerTextColourId, textDim);
            setColour (juce::Slider::trackColourId, accent);
            setColour (juce::Slider::backgroundColourId, line);
            setColour (juce::Slider::thumbColourId, text);
            setColour (juce::Slider::rotarySliderFillColourId, accent);
            setColour (juce::Slider::rotarySliderOutlineColourId, line);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::ScrollBar::thumbColourId, lineStrong);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, accent);
            setColour (juce::ToggleButton::tickDisabledColourId, textFaint);
            setColour (juce::TooltipWindow::backgroundColourId, panelHi);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, line);
            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, line);
            setColour (juce::ListBox::backgroundColourId, bg);
            setColour (juce::TreeView::backgroundColourId, bg);
            setColour (juce::BubbleComponent::backgroundColourId, panelHi);
            setColour (juce::BubbleComponent::outlineColourId, line);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgColour,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            auto base = on ? b.findColour (juce::TextButton::buttonOnColourId) : bgColour;
            if (! b.isEnabled()) base = base.withMultipliedAlpha (0.4f);
            if (down) base = base.brighter (0.15f);
            else if (highlighted) base = base.brighter (0.07f);

            g.setColour (base);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? base.brighter (0.2f) : colours::line);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int h) override
        {
            return font (juce::jmin (13.0f, (float) h * 0.55f));
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override             { return font (12.5f); }
        juce::Font getPopupMenuFont() override                           { return font (13.0f); }
        juce::Font getLabelFont (juce::Label& l) override                { return l.getFont(); }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::line);
            g.drawRect (0, 0, w, h);
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style == juce::Slider::LinearHorizontal || style == juce::Slider::LinearBar)
            {
                auto r = juce::Rectangle<float> ((float) x, (float) y + (float) h * 0.5f - 2.0f, (float) w, 4.0f);
                g.setColour (colours::line);
                g.fillRoundedRectangle (r, 2.0f);
                g.setColour (s.findColour (juce::Slider::trackColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f));
                g.fillRoundedRectangle (r.withRight (pos), 2.0f);
                g.setColour (colours::text);
                g.fillEllipse (pos - 5.0f, (float) y + (float) h * 0.5f - 5.0f, 10.0f, 10.0f);
                return;
            }

            if (style == juce::Slider::LinearVertical)
            {
                // Fader: groove + cap
                const float cx = (float) x + (float) w * 0.5f;
                g.setColour (colours::bg);
                g.fillRoundedRectangle (cx - 2.5f, (float) y, 5.0f, (float) h, 2.5f);
                g.setColour (colours::line);
                g.drawRoundedRectangle (cx - 2.5f, (float) y, 5.0f, (float) h, 2.5f, 1.0f);

                auto cap = juce::Rectangle<float> (cx - 13.0f, pos - 7.0f, 26.0f, 14.0f);
                g.setColour (colours::panelHi.brighter (0.25f));
                g.fillRoundedRectangle (cap, 3.0f);
                g.setColour (colours::text);
                g.fillRect (cap.withSizeKeepingCentre (18.0f, 1.5f));
                return;
            }

            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider&) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
            const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
            const auto c = r.getCentre();
            const float angle = startAngle + pos * (endAngle - startAngle);
            const float mid = startAngle + 0.5f * (endAngle - startAngle);

            juce::Path track;
            track.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, startAngle, endAngle, true);
            g.setColour (colours::line);
            g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path val;
            val.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, juce::jmin (mid, angle), juce::jmax (mid, angle), true);
            g.setColour (colours::accent);
            g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (colours::text);
            g.drawLine (c.x, c.y, c.x + (radius - 5) * std::sin (angle), c.y - (radius - 5) * std::cos (angle), 1.5f);
        }
    };

    //==============================================================================
    /** Small flat button that draws a vector icon (transport). */
    class IconButton : public juce::Button
    {
    public:
        using Drawer = std::function<void (juce::Graphics&, juce::Rectangle<float>, juce::Colour)>;

        IconButton (const juce::String& name, Drawer d, juce::Colour onColour = colours::accent)
            : Button (name), drawer (std::move (d)), onCol (onColour)
        {
            setWantsKeyboardFocus (false);
        }

        void paintButton (juce::Graphics& g, bool hi, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            const bool on = getToggleState();
            g.setColour (on ? onCol.withAlpha (0.22f) : (hi ? colours::panelHi.brighter (0.06f) : colours::panelHi));
            if (down) g.setColour (colours::panelHi.brighter (0.15f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? onCol.withAlpha (0.7f) : colours::line);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
            drawer (g, r.reduced (r.getHeight() * 0.26f), on ? onCol : colours::text);
        }

    private:
        Drawer drawer;
        juce::Colour onCol;
    };

    namespace icons
    {
        inline void play (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            juce::Path p;
            const float s = juce::jmin (r.getWidth(), r.getHeight());
            auto b = r.withSizeKeepingCentre (s * 0.9f, s);
            p.addTriangle (b.getX(), b.getY(), b.getX(), b.getBottom(), b.getRight(), b.getCentreY());
            g.setColour (c); g.fillPath (p);
        }
        inline void stop (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.85f;
            g.setColour (c); g.fillRoundedRectangle (r.withSizeKeepingCentre (s, s), 1.5f);
        }
        inline void record (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour)
        {
            const float s = juce::jmin (r.getWidth(), r.getHeight());
            g.setColour (colours::record); g.fillEllipse (r.withSizeKeepingCentre (s, s));
        }
        inline void toStart (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            const float s = juce::jmin (r.getWidth(), r.getHeight());
            auto b = r.withSizeKeepingCentre (s, s);
            juce::Path p;
            p.addRectangle (b.getX(), b.getY(), s * 0.16f, s);
            p.addTriangle (b.getRight(), b.getY(), b.getRight(), b.getBottom(), b.getX() + s * 0.2f, b.getCentreY());
            g.setColour (c); g.fillPath (p);
        }
        inline void loop (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            auto b = r.withSizeKeepingCentre (r.getWidth() * 1.1f, r.getHeight() * 0.75f);
            juce::Path p;
            p.addRoundedRectangle (b, b.getHeight() * 0.45f);
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.8f));
            juce::Path a;
            a.addTriangle (b.getCentreX() + 1, b.getY() - 3.5f, b.getCentreX() + 1, b.getY() + 3.5f, b.getCentreX() + 5.5f, b.getY());
            g.fillPath (a);
        }
        inline void punch (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            g.setColour (c);
            const float w = r.getWidth(), h = r.getHeight();
            juce::Path p;
            p.startNewSubPath (r.getX() + w * 0.25f, r.getY()); p.lineTo (r.getX(), r.getY()); p.lineTo (r.getX(), r.getBottom()); p.lineTo (r.getX() + w * 0.25f, r.getBottom());
            p.startNewSubPath (r.getRight() - w * 0.25f, r.getY()); p.lineTo (r.getRight(), r.getY()); p.lineTo (r.getRight(), r.getBottom()); p.lineTo (r.getRight() - w * 0.25f, r.getBottom());
            g.strokePath (p, juce::PathStrokeType (1.8f));
            g.fillEllipse (r.withSizeKeepingCentre (h * 0.4f, h * 0.4f));
        }
        inline void metronome (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            juce::Path p;
            p.addTriangle (r.getCentreX(), r.getY(), r.getX() + r.getWidth() * 0.12f, r.getBottom(), r.getRight() - r.getWidth() * 0.12f, r.getBottom());
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f));
            g.drawLine (r.getCentreX(), r.getBottom() - 2, r.getRight(), r.getY() + 2, 1.6f);
        }
        inline void follow (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            g.setColour (c);
            g.drawLine (r.getX(), r.getCentreY(), r.getRight() - 2, r.getCentreY(), 1.8f);
            juce::Path p;
            p.addTriangle (r.getRight() - 6, r.getCentreY() - 4.5f, r.getRight() - 6, r.getCentreY() + 4.5f, r.getRight() + 1, r.getCentreY());
            g.fillPath (p);
            g.drawLine (r.getX(), r.getY(), r.getX(), r.getBottom(), 1.8f);
        }
    }
}

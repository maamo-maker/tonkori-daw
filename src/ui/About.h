#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Logo.h"
#include "TonkoriBrand.h"

/*  Tonkori DAW > About Tonkori DAW (docs/TRADEMARKS.md). The tree with the word TONKORI, the app's name and version,
    the credit, the copyright, and the trademark notice. The trademark owner is one constant, set in CMakeLists.txt
    (TONKORI_TRADEMARK_OWNER), which also writes the macOS bundle's copyright; it is a placeholder until the
    applicant is confirmed.

    The ™ sign appears only here, in the bundle's copyright and in release notes: never in menus, insert slots,
    window headers or automation lanes (group 143 checks the names those show). */

namespace tonkori::brand
{
    /** Who owns the marks. */
    inline juce::String owner() { return juce::String::fromUTF8 (TONKORI_TRADEMARK_OWNER_TEXT); }
    /** The year in the copyright (the year the app was built). */
    inline int copyrightYear() { return TONKORI_COPYRIGHT_YEAR_VALUE; }

    inline juce::String tm()        { return juce::String::fromUTF8 ("\xe2\x84\xa2"); }
    inline juce::String copyright() { return juce::String::fromUTF8 ("\xc2\xa9"); }

    /** Triple Point's name for people outside the app (the README, release-notes headings, this window): the mark
        is TONKORI TRIPLE POINT, because Triple Point alone is someone else's mark. In the app it stays Triple Point. */
    inline juce::String triplePointOutside() { return "Tonkori Triple Point"; }

    inline juce::String trademarkLine()
    {
        return "TONKORI" + tm() + ", the Tonkori tree logo, " + triplePointOutside() + tm() + " and Parhelion" + tm()
             + " are trademarks of " + owner() + ".";
    }

    /** NSHumanReadableCopyright in the macOS bundle (CMakeLists.txt writes the same text through PLIST_TO_MERGE). */
    inline juce::String bundleCopyright()
    {
        return copyright() + " " + juce::String (copyrightYear()) + " " + owner() + ". TONKORI is a trademark of " + owner() + ".";
    }

    inline juce::String copyrightLine() { return copyright() + " " + juce::String (copyrightYear()) + " " + owner() + "."; }
    inline juce::String credit()        { return "Created by Mamoru Kobayakawa"; }
}

namespace tonkori::ui::about
{
    inline constexpr int width = 560, height = 280;

    /** A paragraph wrapped to its width, every line whole (a Label squeezes or cuts a long line instead). Screen
        readers read it as its title. */
    class Paragraph : public juce::Component
    {
    public:
        void set (const juce::String& t, juce::Font f, juce::Colour c)
        {
            text = t; font = f; colour = c;
            setTitle (t);
            repaint();
        }
        const juce::String& getText() const { return text; }
        const juce::Font& getFont() const { return font; }

        juce::TextLayout layoutFor (float w) const
        {
            juce::AttributedString s;
            s.append (text, font, colour);
            s.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout l;
            l.createLayout (s, w);
            return l;
        }
        /** The height that holds every line at width `w`. */
        int heightFor (int w) const { return (int) std::ceil (layoutFor ((float) w).getHeight()) + 1; }
        int lines() const { return layoutFor ((float) getWidth()).getNumLines(); }

        void paint (juce::Graphics& g) override { layoutFor ((float) getWidth()).draw (g, getLocalBounds().toFloat()); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::staticText);
        }

    private:
        juce::String text;
        juce::Font font { juce::FontOptions (12.0f) };
        juce::Colour colour;
    };

    /** The window's content: the tree and TONKORI on the left; the name, version, credit, copyright and the trademark
        notice on the right. Text is in labels and a paragraph, so screen readers and the checks read it as shown. */
    class Panel : public juce::Component
    {
    public:
        explicit Panel (const juce::String& version)
        {
            setTitle ("About Tonkori DAW");
            auto& t = Typefaces::get();
            auto face = [&t] (juce::Typeface::Ptr p, float size, juce::Font fallback)
            {
                return p != nullptr ? juce::Font (juce::FontOptions (p).withHeight (size)) : fallback.withHeight (size);
            };
            const juce::Font sans (juce::FontOptions (13.0f));

            auto setUp = [this] (juce::Label& l, const juce::String& text, juce::Font f, juce::Colour c)
            {
                l.setText (text, juce::dontSendNotification);
                l.setFont (f);
                l.setColour (juce::Label::textColourId, c);
                l.setJustificationType (juce::Justification::topLeft);
                l.setBorderSize ({});
                l.setMinimumHorizontalScale (1.0f);              // never squeezed: each line has the room it needs
                addAndMakeVisible (l);
            };
            setUp (wordmark, "TONKORI", face (t.semibold, 15.0f, sans).withExtraKerningFactor (0.34f), colours::text);
            wordmark.setJustificationType (juce::Justification::centredTop);
            setUp (name, "Tonkori DAW", face (t.semibold, 26.0f, sans), colours::text);
            setUp (versionLabel, "Version " + version, face (t.mono, 11.5f, sans), colours::textDim);
            setUp (creditLabel, brand::credit(), face (t.regular, 13.0f, sans), colours::text);
            setUp (copyrightLabel, brand::copyrightLine(), face (t.regular, 12.0f, sans), colours::textDim);
            notice.set (brand::trademarkLine(), face (t.regular, 11.5f, sans), colours::textDim);
            addAndMakeVisible (notice);
            setSize (width, height);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            // the tree, centred over the wordmark, in ink
            g.setColour (colours::text);
            g.fillPath (treeMarkPath(), juce::RectanglePlacement (juce::RectanglePlacement::centred)
                                            .getTransformToFit ({ 0.0f, 0.0f, treeMarkWidth, treeMarkHeight }, treeArea()));
            // a hairline between the column of facts and the notice
            g.setColour (colours::line);
            g.fillRect (juce::Rectangle<float> (232.0f, (float) notice.getY() - 14.0f, (float) width - 232.0f - 32.0f, 1.0f));
        }

        void resized() override
        {
            const int left = 232, right = getWidth() - 32, w = right - left;
            wordmark.setBounds (32, 220, 168, 22);
            name.setBounds (left, 40, w, 34);
            versionLabel.setBounds (left, 80, w, 18);
            creditLabel.setBounds (left, 118, w, 18);
            copyrightLabel.setBounds (left, 140, w, 18);
            notice.setBounds (left, 192, w, notice.heightFor (w));
        }

        /** Where the tree is drawn: 168 px wide, 160 px tall, above the wordmark. */
        juce::Rectangle<float> treeArea() const { return { 32.0f, 48.0f, 168.0f, 160.0f }; }

        const Paragraph& noticeText() const       { return notice; }
        const juce::Label& wordmarkLabel() const  { return wordmark; }
        const juce::Label& nameLabel() const      { return name; }
        const juce::Label& copyrightText() const  { return copyrightLabel; }

    private:
        juce::Label wordmark, name, versionLabel, creditLabel, copyrightLabel;
        Paragraph notice;
    };

    class Window : public juce::DocumentWindow
    {
    public:
        Window (const juce::String& version, bool onDesktop = true)
            : juce::DocumentWindow ("About Tonkori DAW", colours::panel, juce::DocumentWindow::closeButton, onDesktop)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new Panel (version), true);
            setResizable (false, false);
            if (onDesktop) centreWithSize (getWidth(), getHeight());
        }

        void closeButtonPressed() override { setVisible (false); }

        Panel* panel() { return dynamic_cast<Panel*> (getContentComponent()); }
    };
}

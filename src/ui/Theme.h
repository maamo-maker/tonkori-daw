#pragma once

#include <JuceHeader.h>
#include <BinaryData.h>
#include "../util/NumberText.h"

/*  Tonkori visual language: "The Fourth Pavilion" (Le Corbusier, Toyo Ito, Peter Zumthor).
    Eight schemes in four track claviers; every size from the Modulor ladders; colour only where it
    has a job (vermilion = record and overs, ochre = the reference zone and warnings).
    Text colours are tuned so ink and ink 2 reach 7:1 and ink 3 4.6:1 (WCAG) on every surface. */
namespace tonkori::ui
{
    //==============================================================================
    /** Measures: two ladders after the Modulor (red from the navel height, blue its double). */
    namespace measure
    {
        inline constexpr int red[]  = { 4, 6, 10, 16, 27, 43, 70, 113, 183, 296 };
        inline constexpr int blue[] = { 8, 13, 20, 33, 53, 86, 140, 226, 366 };
        inline constexpr int gutter = 6, hit = 16, roof = 43, ribbon = 27, ruler = 53, plinth = 70, status = 27;
        inline constexpr int header = 226, inspector = 296, strip = 86, stripNarrow = 70, master = 140, fader = 226, faderTall = 366;
        inline constexpr int trackCompact = 33, track = 53, trackComfort = 86, trackFocus = 140;
        inline constexpr int toolbarTop = 53, toolbarBottom = 33;                 // 53 + 33 = 86
        inline constexpr int mixerDock = 296;
        /** The ladder value nearest to v (either series). */
        inline int nearest (int v)
        {
            int best = red[0];
            for (int x : red)  if (std::abs (x - v) < std::abs (best - v)) best = x;
            for (int x : blue) if (std::abs (x - v) < std::abs (best - v)) best = x;
            return best;
        }
    }

    //==============================================================================
    /** An interface colour scheme. */
    struct Palette
    {
        const char* name;
        const char* role;              // when to use it
        bool light;
        const char* clavier;           // the track-colour set
        juce::uint32 bg, panel, panelHi, lane, laneAlt, line, lineStrong, text, textDim, textFaint,
                     accent, record, play, warn, playhead, gain;
        std::array<juce::uint32, 10> tracks;
        juce::uint32 lightFill, lightEdge, meterLo, meterRef, dotOff;
    };

    inline const std::vector<Palette>& palettes()
    {
        static const std::vector<Palette> p {
            { "Paper", "Day", true, "Terre",
              0xFFE6E1D7, 0xFFF3F0E9, 0xFFECE8DF, 0xFFE9E5DC, 0xFFE4E0D7, 0xFFC4C0B7, 0xFFA5A29B, 0xFF1C1D1A, 0xFF494843, 0xFF65635C,
              0xFF1C1D1A, 0xFFC4432C, 0xFF4F6A3C, 0xFF7C5D21, 0xFF1C1D1A, 0xFF1C1D1A,
              { 0xFF5C75B9, 0xFF947129, 0xFF608049, 0xFFA16A4B, 0xFF2D8197, 0xFFA56471, 0xFF8A735E, 0xFF6D7982, 0xFF7B7A3E, 0xFF936A8D },
              0x73FFFDF6, 0x4D1C1D1A, 0xFF3B3C37, 0xFFB0832F, 0x211C1D1A },
            { "Concrete", "Picture", true, "Sable",
              0xFFD3D3D3, 0xFFE2E2E2, 0xFFDADADA, 0xFFD7D7D7, 0xFFD2D2D2, 0xFFB3B3B3, 0xFF979797, 0xFF161616, 0xFF3F3F3F, 0xFF5A5A5A,
              0xFF161616, 0xFFC4432C, 0xFF505D4D, 0xFF73551F, 0xFF161616, 0xFF161616,
              { 0xFF606B81, 0xFF9B8C74, 0xFF5F6F5C, 0xFFA3887D, 0xFF4E7079, 0xFFA6868A, 0xFF77685B, 0xFF878F96, 0xFF78948A, 0xFF756677 },
              0x73FFFFFF, 0x4D161616, 0xFF3A3A3A, 0xFFB0832F, 0x21161616 },
            { "Glass", "Day, cool", true, "Ciel",
              0xFFDEE4E7, 0xFFEEF2F4, 0xFFE5EAED, 0xFFE2E7EA, 0xFFDDE2E5, 0xFFBBC3C7, 0xFF9DA5AB, 0xFF13202A, 0xFF3D4A54, 0xFF5B656E,
              0xFF13202A, 0xFFC4432C, 0xFF336F58, 0xFF7E5E22, 0xFF13202A, 0xFF13202A,
              { 0xFF5B76B3, 0xFF877640, 0xFF3D8469, 0xFF976D62, 0xFF3C7E9E, 0xFF8A6D95, 0xFF75758A, 0xFF687A7E, 0xFF28828E, 0xFF847560 },
              0x73FFFFFF, 0x4D13202A, 0xFF3B3C37, 0xFFB0832F, 0x2113202A },
            { "Dusk", "Evening", false, "Terre",
              0xFF34322D, 0xFF3E3C36, 0xFF393731, 0xFF36342F, 0xFF3B3833, 0xFF484640, 0xFF605D57, 0xFFEDE7DA, 0xFFD3CEC5, 0xFFACA89F,
              0xFFEDE7DA, 0xFFE0583C, 0xFF9CBA85, 0xFFD19F4D, 0xFFF6EEDC, 0xFFEDE7DA,
              { 0xFF9DAEF0, 0xFFD1AB69, 0xFF9CBA85, 0xFFDCA586, 0xFF77BACF, 0xFFDFA0AB, 0xFFC3AD98, 0xFFA7B2BB, 0xFFB6B37A, 0xFFCCA4C6 },
              0x1CFFECC8, 0x57FFECC8, 0xFFEDE7DA, 0xFFD19E4B, 0x17EDE7DA },
            { "Larch", "Evening, warm", false, "Terre",
              0xFF2A221B, 0xFF352B22, 0xFF30271F, 0xFF2D241D, 0xFF322922, 0xFF40382F, 0xFF5A5147, 0xFFF2E6D3, 0xFFC9B9A2, 0xFFA19382,
              0xFFF2E6D3, 0xFFE5543A, 0xFF9CBA85, 0xFFD19E4B, 0xFFF7ECDA, 0xFFF2E6D3,
              { 0xFF9DAEF0, 0xFFD1AB69, 0xFF9CBA85, 0xFFDCA586, 0xFF77BACF, 0xFFDFA0AB, 0xFFC3AD98, 0xFFA7B2BB, 0xFFB6B37A, 0xFFCCA4C6 },
              0x1AFFE2B4, 0x52FFE2B4, 0xFFF2E6D3, 0xFFD19E4B, 0x17F2E6D3 },
            { "Ink", "Night", false, "Terre",
              0xFF121311, 0xFF1B1C19, 0xFF171815, 0xFF151614, 0xFF1A1B19, 0xFF2A2A27, 0xFF454541, 0xFFE8E4DA, 0xFFAAA69B, 0xFF89857B,
              0xFFE8E4DA, 0xFFE5543A, 0xFF9CBA85, 0xFFD19E4B, 0xFFF3EBDA, 0xFFE8E4DA,
              { 0xFF9DAEF0, 0xFFD1AB69, 0xFF9CBA85, 0xFFDCA586, 0xFF77BACF, 0xFFDFA0AB, 0xFFC3AD98, 0xFFA7B2BB, 0xFFB6B37A, 0xFFCCA4C6 },
              0x16FFF0D4, 0x4DFFF0D4, 0xFFE8E4DA, 0xFFD19E4B, 0x17E8E4DA },
            { "Slate", "Dark by day", false, "Ciel",
              0xFF161A1E, 0xFF1F252A, 0xFF1B2025, 0xFF191D21, 0xFF1E2226, 0xFF2D3135, 0xFF474B4F, 0xFFE3E8EB, 0xFFA6B0B7, 0xFF848E96,
              0xFFE3E8EB, 0xFFE5543A, 0xFF7EBDA3, 0xFFD19E4B, 0xFFEEF3F6, 0xFFE3E8EB,
              { 0xFF9BAFEA, 0xFFC2AF7C, 0xFF7EBDA3, 0xFFD1A79C, 0xFF81B8D7, 0xFFC4A7CD, 0xFFAEAFC3, 0xFFA3B4B7, 0xFF74BCC6, 0xFFBEAE9A },
              0x14DCECFF, 0x4DDCECFF, 0xFFE3E8EB, 0xFFD19E4B, 0x17E3E8EB },
            { "Signal", "High contrast", false, "Vif",
              0xFF0A0A0A, 0xFF151515, 0xFF111111, 0xFF0D0D0D, 0xFF131313, 0xFF353535, 0xFF686868, 0xFFFFFFFF, 0xFFD6D6D6, 0xFFABABAB,
              0xFFFFFFFF, 0xFFFF5B3D, 0xFF7DC778, 0xFFD19E4B, 0xFFFFFFFF, 0xFFFFFFFF,
              { 0xFF9DB3FF, 0xFFE1AE45, 0xFF7DC778, 0xFFFF95C6, 0xFF11C8DF, 0xFFD8A1F8, 0xFFBBBB59, 0xFF81BDE4, 0xFFE3AA7B, 0xFF4FCAA7 },
              0x1FFFFFFF, 0x8CFFFFFF, 0xFFFFFFFF, 0xFFD19E4B, 0x17FFFFFF },
        };
        return p;
    }

    /** "Auto" choices: by the hour (Paper, Dusk, Ink), or one scheme each for macOS light and dark mode. */
    struct AutoPair { const char* name; const char* dark; const char* light; bool byHour; };
    inline const std::vector<AutoPair>& autoPairs()
    {
        static const std::vector<AutoPair> a {
            { "Auto: by the hour", "Ink", "Paper", true },
            { "Auto: Paper / Ink (follows macOS)", "Ink", "Paper", false },
            { "Auto: Glass / Slate (follows macOS)", "Slate", "Glass", false },
        };
        return a;
    }

    /** Auto by the hour: Paper 07:00, Dusk 17:00, Ink 21:30. */
    inline const char* schemeForTime (int hour, int minute)
    {
        const int m = hour * 60 + minute;
        if (m >= 7 * 60 && m < 17 * 60) return "Paper";
        if (m >= 17 * 60 && m < 21 * 60 + 30) return "Dusk";
        return "Ink";
    }

    /** Schemes from before the redesign, mapped to their nearest new scheme. */
    inline juce::String migrateSchemeName (const juce::String& n)
    {
        static const std::pair<const char*, const char*> map[] = {
            { "Tonkori Night", "Ink" }, { "Lichen", "Dusk" }, { "Grey-Blue", "Slate" }, { "Tidepool", "Slate" },
            { "Ochre & Indigo", "Ink" }, { "Oxblood", "Larch" }, { "Lavender Dusk", "Dusk" }, { "Persimmon", "Ink" },
            { "Moss & Bone", "Paper" }, { "Fog", "Glass" },
            { "Auto: Tonkori Night / Paper", "Auto: Paper / Ink (follows macOS)" }, { "Auto: Lichen / Moss & Bone", "Auto: Paper / Ink (follows macOS)" },
            { "Auto: Grey-Blue / Fog", "Auto: Glass / Slate (follows macOS)" } };
        for (auto& [from, to] : map) if (n == from) return to;
        return n;
    }

    inline const Palette* findPalette (const juce::String& name)
    {
        const auto n = migrateSchemeName (name);
        for (auto& p : palettes()) if (n == p.name) return &p;
        return nullptr;
    }

    /** "  ·  " as a proper UTF-8 string (a bare literal would be read as Latin-1). */
    inline juce::String sep() { return juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")); }

    /** WCAG 2 contrast ratio between two colours (1 to 21). */
    inline double contrastRatio (juce::Colour a, juce::Colour b)
    {
        auto lum = [] (juce::Colour c)
        {
            auto f = [] (float v) { return v <= 0.04045f ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
            return 0.2126 * f (c.getFloatRed()) + 0.7152 * f (c.getFloatGreen()) + 0.0722 * f (c.getFloatBlue());
        };
        const double x = lum (a), y = lum (b);
        return (juce::jmax (x, y) + 0.05) / (juce::jmin (x, y) + 0.05);
    }

    namespace colours
    {
        /** The Edit window's grid lines (View > Grid Lines; build 50): brightness 0 dim, 1 standard, 2 bright;
            opacity 0..3 = 25, 50, 75, 100 %. Set from the settings at launch and when changed. */
        struct GridLook { int brightness = 1, opacity = 3; };
        inline GridLook& gridLook() { static GridLook g; return g; }
        inline float gridOpacity (int step) { return 0.25f * (float) (juce::jlimit (0, 3, step) + 1); }

        // Set by the current scheme (applyPalette); read at paint time.
        inline juce::Colour bg         { 0xff121311 };
        inline juce::Colour panel      { 0xff1b1c19 };   // plate: raised surfaces (inspector, menus, dialogs)
        inline juce::Colour panelHi    { 0xff171815 };   // plate 2: controls
        inline juce::Colour lane       { 0xff151614 };   // floor
        inline juce::Colour laneAlt    { 0xff191a17 };
        inline juce::Colour line       { 0xff2d2e2b };
        inline juce::Colour lineStrong { 0xff464641 };
        inline juce::Colour text       { 0xffe8e4da };   // ink
        inline juce::Colour textDim    { 0xffaaa69b };   // ink 2
        inline juce::Colour textFaint  { 0xff89857b };   // ink 3
        inline juce::Colour accent     { 0xffe8e4da };   // active states: ink, never a hue
        inline juce::Colour record     { 0xffe5543a };   // vermilion: record and overs only
        inline juce::Colour play       { 0xff93a676 };   // "ok" states
        inline juce::Colour warn       { 0xffd19e4b };   // ochre
        inline juce::Colour selection  { 0x16fff0d4 };   // light on things
        inline juce::Colour lightEdge  { 0x4dfff0d4 };
        inline juce::Colour playhead   { 0xfff3ebda };
        inline juce::Colour gain       { 0xffe8e4da };   // clip gain lines
        inline juce::Colour meterLo    { 0xffe8e4da }, meterRef { 0xffd19e4b }, meterHot { 0xffe5543a }, dotOff { 0x17e8e4da };
        inline bool lightTheme = false;
        inline juce::String schemeName { "Ink" };
        inline std::array<juce::uint32, 10> trackPalette { 0xff8197d0, 0xffd2a65a, 0xff93a676, 0xffc97c57, 0xff96b1c2,
                                                          0xffd3a095, 0xffae9076, 0xff909ca6, 0xffabab6e, 0xffb58faa };

        inline juce::Colour trackColour (int index)
        {
            return juce::Colour (trackPalette[(size_t) (((index % 10) + 10) % 10)]);
        }

        /** A track's colour: its clavier slot (re-mixed for the current scheme), else a custom colour, else its position. */
        inline juce::Colour trackColourFor (juce::Colour stored, int slot, int index)
        {
            if (slot >= 0) return trackColour (slot);
            return stored.isTransparent() || stored == juce::Colour() ? trackColour (index) : stored;
        }

        /** Text that reads on a coloured fill (clip headers, markers, lit buttons). */
        inline juce::Colour onFill (juce::Colour fill)
        {
            const auto dark = lightTheme ? text : bg, light = lightTheme ? bg : text;
            return contrastRatio (fill, dark) >= contrastRatio (fill, light) ? dark : light;
        }

        /** A hue moved in lightness (darker on a light body, lighter on a dark one) until it reads against the body:
            the notes drawn inside a MIDI clip. */
        inline juce::Colour inkOn (juce::Colour hue, juce::Colour body, float minContrast = 4.5f)
        {
            const bool darkInk = contrastRatio (body, juce::Colours::black) > contrastRatio (body, juce::Colours::white);
            auto ink = hue.withAlpha (1.0f);
            for (int i = 0; i < 60 && contrastRatio (ink, body) < minContrast; ++i)
                ink = darkInk ? ink.darker (0.12f) : ink.brighter (0.12f);
            if (contrastRatio (ink, body) < minContrast) ink = darkInk ? juce::Colours::black : juce::Colours::white;
            return ink;
        }

        /** A MIDI note inside a clip of this track colour: the body is the lane floor tinted by the track colour, the
            note is ink on it, and a soft note (velocity 0..1) is lighter in weight but still reads. */
        inline juce::Colour clipBody (juce::Colour base, juce::Colour floor) { return floor.interpolatedWith (base, 0.28f); }
        inline juce::Colour midiNoteColour (juce::Colour base, juce::Colour floor, float velocity)
        {
            const auto body = clipBody (base, floor);
            return inkOn (base, body, 6.0f).interpolatedWith (body, 0.25f * (1.0f - juce::jlimit (0.0f, 1.0f, velocity)));
        }

        /** Meter colour for a level in dBFS: warm ink up to the reference (-18), ochre to -3, vermilion above. */
        inline juce::Colour forLevel (float db)
        {
            return db > -3.0f ? meterHot : db > -18.0f ? meterRef : meterLo;
        }
    }

    /** Sets the scheme's colours (paint-time colours change at once). */
    inline void applyPalette (const Palette& p)
    {
        using namespace colours;
        bg = juce::Colour (p.bg); panel = juce::Colour (p.panel); panelHi = juce::Colour (p.panelHi);
        lane = juce::Colour (p.lane); laneAlt = juce::Colour (p.laneAlt); line = juce::Colour (p.line); lineStrong = juce::Colour (p.lineStrong);
        text = juce::Colour (p.text); textDim = juce::Colour (p.textDim); textFaint = juce::Colour (p.textFaint);
        accent = juce::Colour (p.accent); record = juce::Colour (p.record); play = juce::Colour (p.play); warn = juce::Colour (p.warn);
        playhead = juce::Colour (p.playhead); gain = juce::Colour (p.gain);
        selection = juce::Colour (p.lightFill); lightEdge = juce::Colour (p.lightEdge);
        meterLo = juce::Colour (p.meterLo); meterRef = juce::Colour (p.meterRef); meterHot = record; dotOff = juce::Colour (p.dotOff);
        lightTheme = p.light;
        schemeName = p.name;
        trackPalette = p.tracks;
    }

    //==============================================================================
    /** The bundled faces: Instrument Sans for the interface, Geist Mono for numbers (both SIL OFL). */
    struct Typefaces
    {
        juce::Typeface::Ptr regular, medium, semibold, condensed, mono, monoMedium;
        static Typefaces& get()
        {
            static Typefaces t;
            return t;
        }
        bool loaded() const { return regular != nullptr && mono != nullptr; }
    private:
        Typefaces()
        {
            auto load = [] (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); };
            regular    = load (BinaryData::InstrumentSansRegular_ttf, BinaryData::InstrumentSansRegular_ttfSize);
            medium     = load (BinaryData::InstrumentSansMedium_ttf, BinaryData::InstrumentSansMedium_ttfSize);
            semibold   = load (BinaryData::InstrumentSansSemiBold_ttf, BinaryData::InstrumentSansSemiBold_ttfSize);
            condensed  = load (BinaryData::InstrumentSansSemiCondensedMedium_ttf, BinaryData::InstrumentSansSemiCondensedMedium_ttfSize);
            mono       = load (BinaryData::GeistMonoRegular_ttf, BinaryData::GeistMonoRegular_ttfSize);
            monoMedium = load (BinaryData::GeistMonoMedium_ttf, BinaryData::GeistMonoMedium_ttfSize);
        }
    };

    /** A name field opens ready to type: focused, its text selected; Return confirms, Escape
        cancels (the dialog's buttons carry those keys). Call before the dialog is shown. */
    /** The dialog's text field gets the keyboard with its text selected, ready to type over.
        Tried again for a moment: on the Mac the dialog's window becomes key a little after it shows. */
    inline void focusField (juce::AlertWindow& aw, const juce::String& field, int attempt = 0)
    {
        juce::Timer::callAfterDelay (attempt == 0 ? 0 : 60, [safe = juce::Component::SafePointer<juce::AlertWindow> (&aw), field, attempt]
        {
            if (safe == nullptr) return;
            auto* ed = safe->getTextEditor (field);
            if (ed == nullptr) return;
            if (attempt == 0) ed->selectAll();
            if (! ed->hasKeyboardFocus (true))
            {
                safe->toFront (true);
                ed->grabKeyboardFocus();
                ed->selectAll();
            }
            if (! ed->hasKeyboardFocus (true) && attempt < 8) focusField (*safe, field, attempt + 1);
        });
    }

    /** Room between a dialog's last field and its buttons. (JUCE stands the buttons at 95 % of the height, so in a tall
        dialog they climbed onto the last field.) Call before the dialog is shown. */
    inline void roomForButtons (juce::AlertWindow& aw, int gap = 16)
    {
        int fields = 0, buttons = std::numeric_limits<int>::max();
        for (auto* c : aw.getChildren())
        {
            if (dynamic_cast<juce::TextButton*> (c) != nullptr) buttons = juce::jmin (buttons, c->getY());
            else if (dynamic_cast<juce::ComboBox*> (c) != nullptr || dynamic_cast<juce::TextEditor*> (c) != nullptr) fields = juce::jmax (fields, c->getBottom());
        }
        const int lower = fields + gap - buttons;
        if (buttons == std::numeric_limits<int>::max() || lower <= 0) return;
        for (auto* c : aw.getChildren()) if (dynamic_cast<juce::TextButton*> (c) != nullptr) c->setTopLeftPosition (c->getX(), c->getY() + lower);
        aw.setBounds (aw.getBounds().withHeight (aw.getHeight() + lower).translated (0, -lower / 2));
    }

    //==============================================================================
    /** Text size (Settings > Appearance, Window > Text Size): every size below is multiplied by
        it. Standard 1.0, Large 1.12 (the default), Larger 1.25, Largest 1.4. */
    inline float textScale = 1.12f;
    inline const std::array<float, 4>& textScaleSteps() { static const std::array<float, 4> s { 1.0f, 1.12f, 1.25f, 1.4f }; return s; }
    inline const char* textScaleName (int step) { static const char* n[] { "Standard", "Large", "Larger", "Largest" }; return n[juce::jlimit (0, 3, step)]; }
    inline int textScaleStep()
    {
        int best = 0;
        for (int i = 0; i < 4; ++i) if (std::abs (textScaleSteps()[(size_t) i] - textScale) < std::abs (textScaleSteps()[(size_t) best] - textScale)) best = i;
        return best;
    }
    /** A height that holds text: grows with the text size, never below the measure. */
    inline int textRoom (int measureHeight) { return std::max (measureHeight, juce::roundToInt ((float) measureHeight * (0.55f + 0.45f * textScale))); }

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size * textScale, bold ? juce::Font::bold : juce::Font::plain));
    }

    /** Medium weight: names and values that should read a step above body text. */
    inline juce::Font fontMedium (float size)
    {
        auto& t = Typefaces::get();
        return t.medium != nullptr ? juce::Font (juce::FontOptions (t.medium).withHeight (size * textScale)) : font (size);
    }

    /** Semi-condensed: long names in narrow places, same family. */
    inline juce::Font fontCondensed (float size)
    {
        auto& t = Typefaces::get();
        return t.condensed != nullptr ? juce::Font (juce::FontOptions (t.condensed).withHeight (size * textScale)) : font (size);
    }

    inline juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size * textScale, bold ? juce::Font::bold : juce::Font::plain));
    }

}   // namespace tonkori::ui

#include "Relief.h"      // depth: one light from above, three heights, shadow joints, lit apertures
#include "FaderLaw.h"    // the Tonkori fader: its law, its cap, what its colour says

namespace tonkori::ui
{
    //==============================================================================
    /** Every knob and fader in the app. Beyond a plain slider: Option-drag moves the value in steps of
        0.1, Option-Command-drag in steps of 0.01 (where the control's own resolution allows), starting
        from where it was, so the value never jumps on the click. A small read-out follows the drag. */
    class FineSlider : public juce::Slider
    {
    public:
        using juce::Slider::Slider;

        static constexpr float pixelsPerStep = 4.0f;

        /** The step a drag takes with these keys held: 0.1 with Option, 0.01 with Option and Command, 0 otherwise. */
        static double stepFor (const juce::ModifierKeys& m)
        {
            if (! m.isAltDown()) return 0.0;
            return m.isCommandDown() ? 0.01 : 0.1;
        }

        /** Right-click: this instead of the slider's own handling (which would move it to the click). */
        std::function<void (const juce::MouseEvent&)> onRightClick;

        /** When set, a Shift-drag moves the value this much for each point of travel (the mixer's faders: 0.05 dB). */
        double shiftFineStep = 0.0;

        void mouseDown (const juce::MouseEvent& e) override
        {
            rightClicked = e.mods.isPopupMenu() && onRightClick != nullptr;
            if (rightClicked) { onRightClick (e); return; }
            fineStep = isEnabled() && e.mods.isLeftButtonDown() ? stepFor (e.mods) : 0.0;
            shiftFine = fineStep <= 0.0 && shiftFineStep > 0.0 && isEnabled() && e.mods.isLeftButtonDown() && e.mods.isShiftDown();
            if (shiftFine) fineStep = shiftFineStep;
            if (fineStep <= 0.0) { juce::Slider::mouseDown (e); return; }
            startValue = getValue();
            startPos = e.position;
            notification = std::make_unique<juce::Slider::ScopedDragNotification> (*this);       // a gesture, for automation and undo
            showReadout();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (rightClicked) return;
            if (fineStep <= 0.0) { juce::Slider::mouseDrag (e); return; }
            // the step can change mid-drag (press or let go of Command); the value carries on from where it is
            const double now = shiftFine ? shiftFineStep : stepFor (e.mods);
            if (now > 0.0 && now != fineStep) { startValue = getValue(); startPos = e.position; fineStep = now; }
            const auto d = e.position - startPos;
            const bool horizontal = getSliderStyle() == LinearHorizontal || getSliderStyle() == LinearBar;
            const bool vertical = getSliderStyle() == LinearVertical || getSliderStyle() == LinearBarVertical;
            const float travel = horizontal ? d.x : vertical ? -d.y : d.x - d.y;
            const double steps = std::trunc (travel / (shiftFine ? 1.0f : pixelsPerStep));
            setValue (startValue + steps * fineStep, juce::sendNotificationSync);
            showReadout();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (rightClicked) { rightClicked = false; return; }
            if (fineStep <= 0.0) { juce::Slider::mouseUp (e); return; }
            fineStep = 0.0;
            shiftFine = false;
            notification = nullptr;
            readout = nullptr;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (stepFor (e.mods) > 0.0) return;                 // a quick second Option-click is still a fine drag, not a reset
            juce::Slider::mouseDoubleClick (e);
        }

        bool isFineDragging() const noexcept { return fineStep > 0.0; }

    private:
        double fineStep = 0.0, startValue = 0.0;
        bool rightClicked = false, shiftFine = false;
        juce::Point<float> startPos;
        std::unique_ptr<juce::Slider::ScopedDragNotification> notification;

        struct Readout : public juce::Component
        {
            juce::String text;
            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (0.5f);
                g.setColour (juce::Colour (0xee17171a));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.92f));
                g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain)));
                g.drawText (text, getLocalBounds(), juce::Justification::centred);
            }
        };
        std::unique_ptr<Readout> readout;

        void showReadout()
        {
            auto* top = getTopLevelComponent();
            if (top == nullptr) return;
            if (readout == nullptr)
            {
                readout = std::make_unique<Readout>();
                readout->setInterceptsMouseClicks (false, false);
                readout->setAlwaysOnTop (true);
                top->addAndMakeVisible (*readout);
            }
            const double v = getValue();
            const int decimals = fineStep < 0.1 ? 2 : 1;
            readout->text = getTextFromValue (v);
            if (readout->text.isEmpty() || readout->text == juce::String (v)) readout->text = tonkori::numbers::fixed (v, decimals);
            readout->text << "   " << juce::String (fineStep, fineStep < 0.1 ? 2 : 1);
            const auto at = top->getLocalArea (this, getLocalBounds());
            const int w = juce::jmax (90, readout->text.length() * 7 + 12);
            readout->setBounds (juce::Rectangle<int> (w, 18).withCentre ({ at.getCentreX(), at.getY() - 12 }).constrainedWithin (top->getLocalBounds()));
            readout->repaint();
        }
    };

    //==============================================================================
    /** The app's tooltips: one window of its own on the desktop, for every window. (As a child of the main window it
        answered only there: the plug-in windows, the floating mixer and Settings had tooltips that never showed.) */
    struct Tooltips : public juce::TooltipWindow
    {
        Tooltips() : juce::TooltipWindow (nullptr, 600) {}
    };

    //==============================================================================
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel() { refreshColours(); }

        /** The interface face for the default sans-serif, the mono face for monospaced text. */
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
        {
            auto& t = Typefaces::get();
            const auto name = f.getTypefaceName();
            if (name == juce::Font::getDefaultMonospacedFontName() && t.mono != nullptr) return f.isBold() ? t.monoMedium : t.mono;
            if (name == juce::Font::getDefaultSansSerifFontName() && t.regular != nullptr)
            {
                if (f.isBold()) return t.semibold;
                if (f.getTypefaceStyle() == "Medium") return t.medium;
                return t.regular;
            }
            return LookAndFeel_V4::getTypefaceForFont (f);
        }

        /** Re-reads the theme colours (after applyPalette). */
        void refreshColours()
        {
            using namespace colours;
            // whatever is not named below takes the scheme's colours too (JUCE's own are a dark blue-grey: it showed in the
            // plug-in windows' title bars, in the lists of Settings > Audio and Shortcuts, in every scheme)
            setColourScheme ({ bg, panel, panel, line, text, panelHi, text, text.withAlpha (0.16f), text });
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::DocumentWindow::backgroundColourId, bg);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, accent);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, bg);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::Label::textColourId, text);
            setColour (juce::TextEditor::backgroundColourId, bg);
            setColour (juce::TextEditor::outlineColourId, line);
            setColour (juce::TextEditor::focusedOutlineColourId, textDim);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::highlightColourId, text.withAlpha (0.22f));
            setColour (juce::TextEditor::highlightedTextColourId, text);
            setColour (juce::CaretComponent::caretColourId, text);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, text.withAlpha (lightTheme ? 0.10f : 0.12f));
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::PopupMenu::headerTextColourId, textDim);
            setColour (juce::Slider::trackColourId, accent);
            setColour (juce::Slider::backgroundColourId, line);
            setColour (juce::Slider::thumbColourId, text);
            setColour (juce::Slider::rotarySliderFillColourId, textDim);
            setColour (juce::Slider::rotarySliderOutlineColourId, line);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::ScrollBar::thumbColourId, lineStrong);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, text);
            setColour (juce::ToggleButton::tickDisabledColourId, textFaint);
            setColour (juce::TooltipWindow::backgroundColourId, panelHi);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, line);
            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, line);
            setColour (juce::ListBox::backgroundColourId, bg);
            setColour (juce::ListBox::textColourId, text);
            setColour (juce::ListBox::outlineColourId, line);
            setColour (juce::TreeView::backgroundColourId, bg);
            setColour (juce::BubbleComponent::backgroundColourId, panelHi);
            setColour (juce::BubbleComponent::outlineColourId, line);
            setColour (juce::TabbedButtonBar::tabOutlineColourId, line);
            setColour (juce::TabbedButtonBar::frontOutlineColourId, lineStrong);
            setColour (juce::TabbedButtonBar::tabTextColourId, textDim);
            setColour (juce::TabbedButtonBar::frontTextColourId, text);
            setColour (juce::TabbedComponent::backgroundColourId, panel);
            setColour (juce::TabbedComponent::outlineColourId, line);
            setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
            setColour (juce::ProgressBar::foregroundColourId, text);
            setColour (juce::ProgressBar::backgroundColourId, panelHi);
            setColour (0x100ad00, bg);       // juce::KeyMappingEditorComponent::backgroundColourId and textColourId
            setColour (0x100ad01, text);     // (juce_gui_extra: Settings > Shortcuts)
        }

        /** Buttons are plates: a matte fill and a hairline, rounded on the 6 px gutter; lit (toggled)
            buttons take their on-colour (ink unless a job colour is given) and text chosen by contrast. */
        static juce::Colour buttonFill (juce::Button& b, juce::Colour bgColour, bool highlighted, bool down)
        {
            auto base = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgColour;
            if (! b.isEnabled()) base = colours::panel.overlaidWith (base.withMultipliedAlpha (0.4f));      // its plate shows through (as one tone, so its words are inked for what is seen)
            const auto towards = colours::lightTheme ? juce::Colours::black : juce::Colours::white;
            if (down) base = base.interpolatedWith (towards, 0.12f);
            else if (highlighted) base = base.interpolatedWith (towards, 0.06f);
            return base;
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgColour,
                                   bool highlighted, bool down) override
        {
            const auto base = buttonFill (b, bgColour, highlighted, down);
            if (! relief::on())
            {
                auto r = b.getLocalBounds().toFloat().reduced (0.5f);
                const float radius = juce::jmin ((float) measure::gutter, r.getHeight() * 0.5f);
                g.setColour (base);
                g.fillRoundedRectangle (r, radius);
                g.setColour (b.getToggleState() ? base : colours::line);
                g.drawRoundedRectangle (r, radius, 1.0f);
                return;
            }
            // A button stands on its plate (lit along the top, a short shadow under it); pushed, it
            // sits flush; on, it is a lamp: its colour, sunk, giving a little light around itself.
            auto r = b.getLocalBounds().toFloat().reduced (1.5f, 1.0f).withTrimmedBottom (1.5f);
            const float radius = juce::jmin ((float) measure::gutter - 1.0f, r.getHeight() * 0.5f);
            if (b.getProperties().contains ("tkBay") && ! b.getToggleState())
            {
                // an empty bay or a read-out: an aperture in the plate, lighter under the pointer
                auto bay = b.getLocalBounds().toFloat().reduced (0.5f, 0.5f).withTrimmedBottom (1.0f);
                auto fill = colours::bg.interpolatedWith (juce::Colours::black, colours::lightTheme ? 0.03f : 0.18f);
                if (highlighted || down) fill = fill.interpolatedWith (colours::text, down ? 0.10f : 0.05f);
                relief::well (g, bay, juce::jmin (4.0f, bay.getHeight() * 0.5f), fill);
                return;
            }
            if (b.getToggleState())
            {
                relief::glow (g, r, radius, base, 1.5f);
                relief::pressed (g, r, radius, base);
            }
            else if (down) relief::pressed (g, r.translated (0.0f, 1.0f), radius, relief::turn (relief::controlFill (base), -0.6f));
            else           relief::raised (g, r, radius, relief::controlFill (base), b.getHeight() > 24 ? 1.25f : 1.0f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool down) override
        {
            const auto fill = buttonFill (b, b.findColour (juce::TextButton::buttonColourId), highlighted, down);
            const auto seen = colours::panel.overlaidWith (fill);
            auto col = b.getToggleState() ? colours::onFill (seen) : b.findColour (juce::TextButton::textColourOffId);
            if (! b.getToggleState() && contrastRatio (col, seen) < 3.0) col = colours::onFill (seen);
            if (! b.isEnabled())
            {
                // faint, and never too faint to read
                float strength = 0.5f;
                while (strength < 1.0f && contrastRatio (seen.overlaidWith (col.withMultipliedAlpha (strength)), seen) < 2.4) strength += 0.05f;
                col = col.withMultipliedAlpha (juce::jmin (1.0f, strength));
            }
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.setColour (col);
            const int yIndent = juce::jmin (4, b.proportionOfHeight (0.3f));
            const int cornerSize = juce::jmin (b.getHeight(), b.getWidth()) / 2;
            const int fontHeight = juce::roundToInt (getTextButtonFont (b, b.getHeight()).getHeight() * 0.6f);
            const int leftIndent = juce::jmin (fontHeight, 2 + cornerSize / (b.isConnectedOnLeft() ? 4 : 2));
            const int rightIndent = juce::jmin (fontHeight, 2 + cornerSize / (b.isConnectedOnRight() ? 4 : 2));
            const int textWidth = b.getWidth() - leftIndent - rightIndent;
            if (textWidth > 0)
                g.drawFittedText (b.getButtonText(), leftIndent, yIndent, textWidth, b.getHeight() - yIndent * 2, juce::Justification::centred, 2);
        }

        /** The buttons of a title bar the app draws itself (the plug-in windows): thin strokes in the scheme's ink. */
        juce::Button* createDocumentWindowButton (int type) override
        {
            struct Stroke : public juce::Button
            {
                Stroke (const juce::String& n, juce::Path p) : juce::Button (n), shape (std::move (p)) {}
                void paintButton (juce::Graphics& g, bool over, bool down) override
                {
                    const auto r = getLocalBounds().toFloat();
                    if (over || down) { g.setColour (colours::text.withAlpha (down ? 0.18f : 0.10f)); g.fillRect (r); }
                    const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.36f;
                    g.setColour (over ? colours::text : colours::textDim);
                    g.strokePath (shape, juce::PathStrokeType (1.5f), juce::AffineTransform::scale (s).translated (r.getCentreX() - s * 0.5f, r.getCentreY() - s * 0.5f));
                }
                juce::Path shape;
            };
            juce::Path p;
            if (type == juce::DocumentWindow::closeButton) { p.startNewSubPath (0, 0); p.lineTo (1, 1); p.startNewSubPath (1, 0); p.lineTo (0, 1); return new Stroke ("close", p); }
            p.startNewSubPath (0, 0.5f); p.lineTo (1, 0.5f);
            if (type == juce::DocumentWindow::minimiseButton) return new Stroke ("minimise", p);
            p.startNewSubPath (0.5f, 0); p.lineTo (0.5f, 1);
            return new Stroke ("maximise", p);
        }

        void drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g, int w, int h, int spaceX, int spaceW, const juce::Image*, bool) override
        {
            if (w * h == 0) return;
            g.fillAll (colours::panel);
            g.setColour (colours::line);
            g.fillRect (0, h - 1, w, 1);
            g.setFont (font (12.5f, true));
            g.setColour (window.isActiveWindow() ? colours::text : colours::textDim);
            const int textW = juce::jmin (spaceW, 2 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (12.5f, true), window.getName())));
            g.drawText (window.getName(), juce::jlimit (spaceX, spaceX + spaceW - textW, (w - textW) / 2), 0, textW, h - 1, juce::Justification::centred, true);
        }

        /** Progress: a sunk track, the part done in ink, and the words in whichever ink reads on each of the two. */
        void drawProgressBar (juce::Graphics& g, juce::ProgressBar& bar, int w, int h, double progress, const juce::String& words) override
        {
            if (progress < 0.0 || progress > 1.0 || bar.getResolvedStyle() != juce::ProgressBar::Style::linear)
            {
                LookAndFeel_V4::drawProgressBar (g, bar, w, h, progress, words);
                return;
            }
            const auto ground = bar.findColour (juce::ProgressBar::backgroundColourId), ink = bar.findColour (juce::ProgressBar::foregroundColourId);
            const auto r = juce::Rectangle<float> ((float) w, (float) h);
            const float radius = (float) h * 0.5f;
            g.setColour (ground);
            g.fillRoundedRectangle (r, radius);
            const int done = juce::roundToInt ((double) w * progress);
            const auto wordsFont = font (juce::jmin (13.0f, (float) h * 0.62f / textScale), true);
            auto part = [&] (juce::Rectangle<int> clip, juce::Colour wordsColour, bool filled)
            {
                juce::Graphics::ScopedSaveState ss (g);
                if (! g.reduceClipRegion (clip)) return;
                if (filled) { g.setColour (ink); g.fillRoundedRectangle (r, radius); }
                g.setColour (wordsColour);
                g.setFont (wordsFont);
                g.drawText (words, r, juce::Justification::centred, false);
            };
            part ({ 0, 0, done, h }, colours::onFill (ink), true);
            part ({ done, 0, w - done, h }, contrastRatio (colours::text, ground) >= 4.5 ? colours::text : colours::onFill (ground), false);
        }

        /** A tab as wide as its name in the tab font, with room either side (the default measured a smaller font, so
            the names ran into each other). */
        int getTabButtonBestWidth (juce::TabBarButton& b, int) override
        {
            return juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (12.5f, true), b.getButtonText())) + 36;
        }

        void drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool) override
        {
            auto r = b.getActiveArea().toFloat();
            const bool front = b.isFrontTab();
            if (front) { g.setColour (colours::panel); g.fillRect (r); }
            g.setColour (front ? colours::text : (over ? colours::text : colours::textDim));
            g.setFont (font (12.5f, front));
            g.drawText (b.getButtonText(), r, juce::Justification::centred, true);
            if (front) { g.setColour (colours::text); g.fillRect (r.removeFromBottom (2.0f).reduced (r.getWidth() * 0.18f, 0.0f)); }
        }

        juce::Font getTextButtonFont (juce::TextButton&, int h) override
        {
            return font (juce::jmin (13.0f, (float) h * 0.62f / textScale));     // grows with the text size, within the button
        }

        // tooltips at the text size (the default layout has a fixed size)
        static juce::TextLayout tooltipLayout (const juce::String& text, juce::Colour c)
        {
            juce::AttributedString s;
            s.setJustification (juce::Justification::centred);
            s.append (text, font (12.5f), c);
            juce::TextLayout tl;
            tl.createLayoutWithBalancedLineLengths (s, 420.0f * textScale);
            return tl;
        }

        juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent) override
        {
            const auto tl = tooltipLayout (tip, juce::Colours::black);
            const int w = (int) (tl.getWidth() + 16.0f), h = (int) (tl.getHeight() + 8.0f);
            return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                         pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
        {
            const auto r = juce::Rectangle<int> (width, height).toFloat();
            g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (findColour (juce::TooltipWindow::outlineColourId));
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
            tooltipLayout (text, findColour (juce::TooltipWindow::textColourId)).draw (g, r.reduced (8.0f, 4.0f));
        }

        //==============================================================================
        /** Where an alert's icon stands, and where its words begin: beside each other. (JUCE draws an icon of 130 points
            and starts the words after 80, so the one lay over the other.) */
        static juce::Rectangle<int> alertIcon (const juce::AlertWindow&)  { return { 21, 26, 42, 42 }; }
        static int alertWordsLeft (const juce::AlertWindow& aw)           { return aw.getAlertType() == juce::MessageBoxIconType::NoIcon ? 1 : 81; }

        void drawAlertBox (juce::Graphics& g, juce::AlertWindow& aw, const juce::Rectangle<int>&, juce::TextLayout& words) override
        {
            const auto bounds = aw.getLocalBounds();
            g.fillAll (aw.findColour (juce::AlertWindow::backgroundColourId));
            g.setColour (aw.findColour (juce::AlertWindow::outlineColourId));
            g.drawRect (bounds, 1);
            if (aw.getAlertType() != juce::MessageBoxIconType::NoIcon)
            {
                const bool warning = aw.getAlertType() == juce::MessageBoxIconType::WarningIcon;
                const auto r = alertIcon (aw).toFloat().reduced (1.5f);
                juce::Path sign;
                if (warning) { sign.addTriangle (r.getCentreX(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getBottom()); sign = sign.createPathWithRoundedCorners (4.0f); }
                else sign.addEllipse (r);
                const auto ink = warning ? colours::inkOn (colours::warn, colours::panel, 3.0f) : colours::textDim;
                g.setColour (ink.withAlpha (0.10f));
                g.fillPath (sign);
                g.setColour (ink);
                g.strokePath (sign, juce::PathStrokeType (1.6f));
                g.setFont (font (22.0f, true));
                g.drawText (warning ? "!" : aw.getAlertType() == juce::MessageBoxIconType::QuestionIcon ? "?" : "i",
                            warning ? r.withTrimmedTop (9.0f) : r, juce::Justification::centred, false);
            }
            g.setColour (aw.findColour (juce::AlertWindow::textColourId));
            words.draw (g, juce::Rectangle<int> (alertWordsLeft (aw), 30, bounds.getWidth() - 2, bounds.getHeight() - getAlertWindowButtonHeight() - 22).toFloat());
        }

        juce::Font getAlertWindowTitleFont() override   { return font (15.0f, true); }
        juce::Font getAlertWindowMessageFont() override { return font (13.5f); }
        juce::Font getAlertWindowFont() override        { return font (13.0f); }
        juce::Font getSliderPopupFont (juce::Slider&) override { return mono (12.0f); }

        juce::Font getComboBoxFont (juce::ComboBox&) override             { return font (12.5f); }
        juce::Font getPopupMenuFont() override                           { return font (13.0f); }
        juce::Font getLabelFont (juce::Label& l) override                { return l.getFont(); }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::line);
            g.drawRect (0, 0, w, h);
        }

        /** A table's header is a band of the plate over the rows: lit along its top, a shadow joint under it,
            the columns parted by engraved joints. */
        void drawTableHeaderBackground (juce::Graphics& g, juce::TableHeaderComponent& h) override
        {
            if (! relief::on()) { LookAndFeel_V4::drawTableHeaderBackground (g, h); return; }
            const float w = (float) h.getWidth(), ht = (float) h.getHeight();
            g.fillAll (colours::panel);
            g.setColour (relief::lit (0.8f));
            g.fillRect (0.0f, 0.0f, w, 1.0f);
            g.setColour (relief::shade (0.95f));
            g.fillRect (0.0f, ht - 1.0f, w, 1.0f);
        }

        void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent& h, const juce::String& name, int id, int w, int ht,
                                    bool over, bool down, int flags) override
        {
            if (! relief::on()) { LookAndFeel_V4::drawTableHeaderColumn (g, h, name, id, w, ht, over, down, flags); return; }
            if (over || down) { g.setColour (colours::text.withAlpha (down ? 0.10f : 0.05f)); g.fillRect (0, 1, w, ht - 2); }
            auto area = juce::Rectangle<int> (0, 0, w, ht - 1).reduced (8, 0);
            if ((flags & (juce::TableHeaderComponent::sortedForwards | juce::TableHeaderComponent::sortedBackwards)) != 0)
            {
                auto arrow = area.removeFromRight (10).toFloat().withSizeKeepingCentre (7.0f, 4.0f);
                juce::Path p;
                if ((flags & juce::TableHeaderComponent::sortedForwards) != 0) p.addTriangle (arrow.getX(), arrow.getBottom(), arrow.getRight(), arrow.getBottom(), arrow.getCentreX(), arrow.getY());
                else p.addTriangle (arrow.getX(), arrow.getY(), arrow.getRight(), arrow.getY(), arrow.getCentreX(), arrow.getBottom());
                g.setColour (colours::textDim);
                g.fillPath (p);
            }
            g.setColour (colours::textDim);
            g.setFont (font (11.5f, true));
            g.drawFittedText (name, area, juce::Justification::centredLeft, 1);
            relief::jointV (g, (float) w - 2.0f, 5.0f, (float) ht - 11.0f);
        }

        /** A text field is a window in the plate. */
        void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& ed) override
        {
            if (! relief::on() || ed.getHeight() < 14)
            { LookAndFeel_V4::fillTextEditorBackground (g, w, h, ed); return; }
            relief::well (g, juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h - 1.0f), 3.0f, ed.findColour (juce::TextEditor::backgroundColourId));
        }

        void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& ed) override
        {
            if (! relief::on()) { LookAndFeel_V4::drawTextEditorOutline (g, w, h, ed); return; }
            if (ed.hasKeyboardFocus (true) && ! ed.isReadOnly())
            {
                g.setColour (ed.findColour (juce::TextEditor::focusedOutlineColourId));
                g.drawRoundedRectangle (juce::Rectangle<float> (0.5f, 0.5f, (float) w - 1.0f, (float) h - 2.0f), 3.0f, 1.2f);
            }
        }

        /** A pop-up selector is a key with a chevron. */
        void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
        {
            if (! relief::on()) { LookAndFeel_V4::drawComboBox (g, w, h, down, 0, 0, 0, 0, box); return; }
            auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f, 1.0f).withTrimmedBottom (1.5f);
            const float radius = juce::jmin (5.0f, r.getHeight() * 0.5f);
            const auto fill = relief::controlFill (box.findColour (juce::ComboBox::backgroundColourId));
            if (down) relief::pressed (g, r.translated (0.0f, 1.0f), radius, relief::turn (fill, -0.6f));
            else      relief::raised (g, r, radius, box.isMouseOver (true) ? relief::turn (fill, 0.6f) : fill);
            juce::Path chevron;
            const float cx = r.getRight() - 12.0f, cy = r.getCentreY() + (down ? 1.0f : 0.0f);
            chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
            chevron.lineTo (cx, cy + 2.0f);
            chevron.lineTo (cx + 4.0f, cy - 2.0f);
            g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.9f : 0.3f));
            g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style == juce::Slider::LinearHorizontal || style == juce::Slider::LinearBar)
            {
                auto r = juce::Rectangle<float> ((float) x, (float) y + (float) h * 0.5f - 2.0f, (float) w, 4.0f);
                if (relief::on()) relief::well (g, r, 2.0f, colours::bg.interpolatedWith (juce::Colours::black, colours::lightTheme ? 0.10f : 0.35f));
                else { g.setColour (colours::line); g.fillRoundedRectangle (r, 2.0f); }
                g.setColour (s.findColour (juce::Slider::trackColourId).withMultipliedAlpha (s.isEnabled() ? (relief::on() ? 0.85f : 1.0f) : 0.4f));
                g.fillRoundedRectangle (r.withRight (pos).reduced (0.0f, relief::on() ? 1.0f : 0.0f), 1.5f);     // the lit part of the slot
                if (relief::on()) relief::knob (g, { pos, (float) y + (float) h * 0.5f }, 6.0f, 0.0f);
                else { g.setColour (colours::text); g.fillEllipse (pos - 5.0f, (float) y + (float) h * 0.5f - 5.0f, 10.0f, 10.0f); }
                return;
            }

            if (style == juce::Slider::LinearVertical && faderlaw::isTonkoriFader (s))
            {
                faderlaw::draw (g, { (float) x, (float) y, (float) w, (float) h }, pos, (float) s.getPositionOfValue (0.0),
                                faderlaw::roleOf (s), s.isMouseButtonDown());
                return;
            }

            if (style == juce::Slider::LinearVertical)
            {
                // Fader: groove + cap
                const float cx = (float) x + (float) w * 0.5f;
                if (relief::on())
                {
                    relief::slot (g, cx, (float) y - 4.0f, (float) h + 8.0f);
                    const float capW = juce::jmin (28.0f, (float) w - 4.0f);
                    relief::faderCap (g, { cx - capW * 0.5f, pos - 11.0f, capW, 22.0f });
                    return;
                }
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

        int getSliderThumbRadius (juce::Slider& s) override
        {
            if (s.getSliderStyle() == juce::Slider::LinearVertical && faderlaw::isTonkoriFader (s))
                return juce::roundToInt (faderlaw::capHeight ((float) s.getWidth()) * 0.5f);
            return LookAndFeel_V4::getSliderThumbRadius (s);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& slider) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
            const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
            const auto c = r.getCentre();
            const float angle = startAngle + pos * (endAngle - startAngle);
            const float mid = startAngle + 0.5f * (endAngle - startAngle);
            // a knob that belongs to a band (the console's modules) wears its pigment: faint in the ring, full where it is turned
            const bool banded = slider.getProperties().contains ("tkBand");
            const auto band = banded ? juce::Colour ((juce::uint32) (juce::int64) slider.getProperties()["tkBand"]) : colours::accent;

            if (relief::on())
            {
                // a turned cap inside a fine ring: the ring is dark, and lit from the centre to the value
                const float ring = radius - 1.2f;
                juce::Path track, val;
                track.addCentredArc (c.x, c.y, ring, ring, 0, startAngle, endAngle, true);
                g.setColour (banded ? band.withAlpha (0.38f) : relief::shade (0.9f).interpolatedWith (colours::line, 0.5f));
                g.strokePath (track, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                val.addCentredArc (c.x, c.y, ring, ring, 0, juce::jmin (mid, angle), juce::jmax (mid, angle), true);
                g.setColour (band);
                g.strokePath (val, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                relief::knob (g, c, juce::jmax (4.0f, radius - 4.5f), angle);
                return;
            }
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
            : Button (name), drawer (std::move (d)), onCol (onColour),
              role (onColour == colours::accent ? Role::accent : onColour == colours::play ? Role::ok : onColour == colours::record ? Role::record : Role::fixed)
        {
            setWantsKeyboardFocus (false);
        }

        void paintButton (juce::Graphics& g, bool hi, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            const bool on = getToggleState();
            const auto onCol = role == Role::accent ? colours::accent : role == Role::ok ? colours::play : role == Role::record ? colours::record : this->onCol;
            if (relief::on())
            {
                // a transport key: tall, standing on the roof; held down and lit from inside when on
                r = r.reduced (1.0f, 0.5f).withTrimmedBottom (2.0f);
                const auto plate = relief::controlFill (colours::panelHi);
                if (on)
                {
                    const auto fill = plate.interpolatedWith (onCol, 0.26f);
                    relief::glow (g, r.translated (0.0f, 1.0f), 5.0f, onCol.withMultipliedAlpha (0.55f), 2.0f);
                    relief::pressed (g, r.translated (0.0f, 1.0f), 5.0f, fill);
                    drawer (g, r.translated (0.0f, 1.0f).reduced (r.getHeight() * 0.27f), onCol);
                }
                else if (down)
                {
                    relief::pressed (g, r.translated (0.0f, 1.0f), 5.0f, relief::turn (plate, -0.6f));
                    drawer (g, r.translated (0.0f, 1.0f).reduced (r.getHeight() * 0.27f), colours::text);
                }
                else
                {
                    relief::raised (g, r, 5.0f, hi ? relief::turn (plate, 0.6f) : plate, 1.5f);
                    drawer (g, r.reduced (r.getHeight() * 0.27f), colours::text);
                }
                return;
            }
            g.setColour (on ? onCol.withAlpha (0.22f) : (hi ? colours::panelHi.brighter (0.06f) : colours::panelHi));
            if (down) g.setColour (colours::panelHi.brighter (0.15f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? onCol.withAlpha (0.7f) : colours::line);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
            drawer (g, r.reduced (r.getHeight() * 0.26f), on ? onCol : colours::text);
        }

    private:
        enum class Role { accent, ok, record, fixed };
        Drawer drawer;
        juce::Colour onCol;
        Role role;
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

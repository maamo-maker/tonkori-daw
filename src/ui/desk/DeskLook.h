#pragma once

#include "../Theme.h"
#include "../../engine/DeskMeter.h"

/*  The mixer's look (Build 67): what a strip is made of, where each part sits, and the colours that carry meaning.

    One state vocabulary, defined once here. Each scheme supplies the hues; each hue means one thing everywhere:
        mute        the mute family only
        monitor     anything that changes what you hear without changing the mix: solo, PFL, AFL, dim, mono,
                    talkback, listenback, input monitoring
        cue         cue, on output strips only
        record      record arm and the recorder
        group       a temporary fader group, while it is held
        busBand     the buses and returns band: its label and its strips' edge, nothing else
        outputBand  the outputs band: its label and its strips' edge, nothing else
    Selected has no hue: a brighter tile and a light rim. Off keeps its shape and turns grey; lit is a luminous fill
    with a lighter rim, so colour is never the only cue. One light, from above: wells, slots and displays are sunk,
    tiles, caps and pills stand up.

    Every edge lands on a whole device pixel at any scale (Pixels), and nothing a strip draws uses a colour that is
    not in its scheme's table here (the lint in group 173 reads these files). */

namespace tonkori::ui::desk
{
    //==============================================================================
    // The vocabulary
    enum class Role { mute, monitor, cue, record, group, busBand, outputBand };
    inline constexpr int numRoles = 7;

    inline juce::String roleName (Role r)
    {
        static const char* names[] { "mute", "monitor", "cue", "record", "group", "busBand", "outputBand" };
        return names[(int) r];
    }

    /** The words one of which must stand on any line of the mixer's code that uses a state colour (the lint). */
    inline juce::StringArray roleKeywords (Role r)
    {
        switch (r)
        {
            case Role::mute:       return { "mute" };
            case Role::monitor:    return { "solo", "pfl", "afl", "dim", "mono", "talk", "listen", "monitor" };
            case Role::cue:        return { "cue" };
            case Role::record:     return { "rec", "arm" };
            case Role::group:      return { "group" };
            case Role::busBand:    return { "bus" };
            case Role::outputBand: return { "output" };
        }
        return {};
    }

    /** The files that hold colour tables; only between their "lint: table" markers may a colour be typed in. */
    inline juce::StringArray lintThemeFiles() { return { "DeskLook.h", "AzureDisplay.h" }; }

    namespace table
    {
        // lint: table begins
        /** The seven state hues of a scheme. Most come from its clavier and its own record and ochre; Concrete, a
            grey scheme, takes a bluer mute and a rose output so its seven stay apart. */
        inline std::array<juce::Colour, numRoles> stateHues (const Palette& p)
        {
            const juce::String n (p.name);
            if (n == "Concrete")
                return { juce::Colour (0xff6878a8), juce::Colour (p.warn), juce::Colour (p.play), juce::Colour (p.record),
                         juce::Colour (p.tracks[8]), juce::Colour (p.tracks[4]), juce::Colour (0xffa6868a) };
            return { juce::Colour (p.tracks[0]), juce::Colour (p.warn), juce::Colour (p.play), juce::Colour (p.record),
                     juce::Colour (p.tracks[8]), juce::Colour (p.tracks[4]), juce::Colour (p.tracks[9]) };
        }
        inline juce::Colour black()      { return juce::Colour (0xff000000); }
        inline juce::Colour white()      { return juce::Colour (0xffffffff); }
        inline juce::Colour light()      { return juce::Colour (0xfffff0d4); }      // the light from above, warm
        inline juce::Colour capTop()     { return juce::Colour (0xffefebe2); }      // a fader cap: ivory, lit from above
        inline juce::Colour capBottom()  { return juce::Colour (0xffbcb7ac); }
        inline juce::Colour capIndex()   { return juce::Colour (0xff121311); }
        // lint: table ends
    }

    inline juce::Colour hue (Role r, const Palette& p) { return table::stateHues (p)[(size_t) r]; }

    /** The palette now on screen. */
    inline const Palette& current()
    {
        if (auto* p = findPalette (colours::schemeName)) return *p;
        return palettes().front();
    }

    inline bool isSignal (const Palette& p) { return juce::String (p.name) == "Signal"; }
    inline double contrastNeeded (const Palette& p) { return isSignal (p) ? 7.0 : 4.5; }

    /** Text that reads on a ground: the colour wanted, moved in lightness only as far as it must. */
    inline juce::Colour inkOn (juce::Colour wanted, juce::Colour ground, const Palette& p)
    {
        const double need = contrastNeeded (p) + 0.05;
        return contrastRatio (wanted, ground) >= need ? wanted : colours::inkOn (wanted, ground, (float) need);
    }

    //==============================================================================
    // Materials: flat colours, so every edge is crisp
    inline juce::Colour opaque (juce::Colour over, juce::Colour under) { return under.overlaidWith (over).withAlpha (1.0f); }

    inline juce::Colour ground (const Palette& p)  { return juce::Colour (p.bg); }               // the window
    inline juce::Colour band (const Palette& p)    { return juce::Colour (p.panel); }            // a band, and the strips on it
    /** A tile standing on the band (a name tile, a pill): a step toward the light. */
    inline juce::Colour stripTile (const Palette& p, bool selected)
    {
        const auto b = band (p);
        const auto towards = p.light ? table::white() : juce::Colour (p.text);
        const auto tile = b.interpolatedWith (towards, p.light ? 0.55f : 0.035f);
        if (! selected) return tile;
        // selected: brightness only (darker by day, lighter by night), the hue kept
        return p.light ? tile.interpolatedWith (table::black(), 0.07f) : tile.interpolatedWith (juce::Colour (p.text), 0.07f);
    }
    /** A well sunk into the band (routing, inserts, sends, the fader slot, the meter). */
    inline juce::Colour well (const Palette& p)
    {
        return p.light ? band (p).interpolatedWith (table::black(), 0.045f) : ground (p).interpolatedWith (table::black(), 0.28f);
    }
    inline juce::Colour wellShade (const Palette& p) { return opaque (table::black().withAlpha (p.light ? 0.10f : 0.55f), well (p)); }   // the well's top edge
    inline juce::Colour wellLip (const Palette& p)   { return opaque (table::light().withAlpha (p.light ? 0.65f : 0.07f), band (p)); }   // the band's edge under it
    inline juce::Colour tileLight (const Palette& p, bool selected) { return opaque (table::light().withAlpha (p.light ? 0.85f : 0.16f), stripTile (p, selected)); }
    inline juce::Colour tileShade (const Palette& p) { return opaque (table::black().withAlpha (p.light ? 0.10f : 0.55f), band (p)); }
    inline juce::Colour selectedRim (const Palette& p) { return opaque (table::light().withAlpha (p.light ? 0.0f : 0.42f), stripTile (p, true)).interpolatedWith (table::black(), p.light ? 0.35f : 0.0f); }
    /** The ground under a strip: the band's, a step lighter (by night) or darker (by day) when the strip is selected. */
    inline juce::Colour stripGround (const Palette& p, bool selected)
    {
        if (! selected) return band (p);
        return p.light ? band (p).interpolatedWith (table::black(), 0.035f) : band (p).interpolatedWith (juce::Colour (p.text), 0.025f);
    }
    inline juce::Colour tick (const Palette& p)      { return juce::Colour (p.lineStrong); }
    inline juce::Colour divider (const Palette& p)   { return ground (p); }

    /** The fill of a lit control, and the ink on it: the role's hue, lifted until dark ink reads on it. */
    inline juce::Colour litInk (const Palette& p) { return p.light ? juce::Colour (p.text) : ground (p); }
    inline juce::Colour litFill (Role r, const Palette& p)
    {
        auto f = hue (r, p);
        const double need = contrastNeeded (p) + 0.05;
        for (int i = 0; i < 40 && contrastRatio (f, litInk (p)) < need; ++i) f = f.interpolatedWith (table::white(), 0.06f);
        return f;
    }
    inline juce::Colour litRim (Role r, const Palette& p) { return litFill (r, p).interpolatedWith (table::white(), 0.35f); }

    /** Band labels and strip edges in the band's hue, readable on the band. */
    inline juce::Colour bandInk (Role r, const Palette& p) { return inkOn (hue (r, p), band (p), p); }

    // the inks of the strip's text
    inline juce::Colour labelInk (const Palette& p)     { return inkOn (juce::Colour (p.text), stripTile (p, false), p); }
    inline juce::Colour selectedInk (const Palette& p)  { return inkOn (juce::Colour (p.playhead), stripTile (p, true), p); }
    inline juce::Colour figureInk (const Palette& p)    { return inkOn (juce::Colour (p.text), band (p), p); }
    inline juce::Colour figureDimInk (const Palette& p) { return inkOn (juce::Colour (p.textDim), band (p), p); }
    inline juce::Colour scaleInk (const Palette& p)     { return inkOn (juce::Colour (p.textFaint), band (p), p); }
    inline juce::Colour wellInk (const Palette& p)      { return inkOn (juce::Colour (p.text), well (p), p); }
    inline juce::Colour wellDimInk (const Palette& p)   { return inkOn (juce::Colour (p.textFaint), well (p), p); }
    inline juce::Colour pillInk (const Palette& p)      { return inkOn (juce::Colour (p.textDim), stripTile (p, false), p); }

    // meter colours: the scheme's ink to -18 dBFS, ochre to -6, vermilion above; the peak line; the gain reduction
    // line in the mute family's hue, as the plan draws it
    inline juce::Colour meterInk (const Palette& p)  { return juce::Colour (p.meterLo); }
    inline juce::Colour meterRef (const Palette& p)  { return juce::Colour (p.meterRef); }
    inline juce::Colour meterHot (const Palette& p)  { return juce::Colour (p.record); }
    inline juce::Colour meterPeak (const Palette& p) { return juce::Colour (p.playhead); }
    // gain reduction: drawn in the mute family's hue, as the plan has it (the one hue a meter shares with a state)
    inline juce::Colour meterGr (const Palette& p)   { return hue (Role::mute, p); }        // the mute family's periwinkle

    /** Every text and the ground it stands on, as the mixer draws it (group 174 holds each to 4.5:1, 7:1 in Signal). */
    inline std::vector<std::tuple<juce::String, juce::Colour, juce::Colour>> textPairs (const Palette& p)
    {
        std::vector<std::tuple<juce::String, juce::Colour, juce::Colour>> v {
            { "name on its tile", labelInk (p), stripTile (p, false) },
            { "selected name", selectedInk (p), stripTile (p, true) },
            { "level figures", figureInk (p), band (p) },
            { "peak figures", figureDimInk (p), band (p) },
            { "fader scale", scaleInk (p), band (p) },
            { "insert name", wellInk (p), well (p) },
            { "bypassed insert, routing", wellDimInk (p), well (p) },
            { "pill letters", pillInk (p), stripTile (p, false) },
            { "band label", figureInk (p), band (p) },
            { "band note", scaleInk (p), band (p) },
            { "bus band label", bandInk (Role::busBand, p), band (p) },
            { "output band label", bandInk (Role::outputBand, p), band (p) },
            { "window title", inkOn (juce::Colour (p.text), ground (p), p), ground (p) } };
        for (auto r : { Role::mute, Role::monitor, Role::cue, Role::record })       // lit mute, solo (monitor), cue and record letters
            v.push_back ({ "lit " + roleName (r) + " letter", litInk (p), litFill (r, p) });
        return v;
    }

    //==============================================================================
    namespace sizes
    {
        inline constexpr int stripNormal = 64, stripWide = 88, stripFolded = 20;
        inline constexpr int nameTile = 20, routing = 18, insert = 16, insertSlots = 4, send = 16, pan = 28;
        inline constexpr int pillWidth = 56, pillHeight = 18, faderTravel = 200, meterBar = 4, collapse = 12;
        inline constexpr int capWidth = 20, capHeight = 12, readouts = 12, gap = 4, smallGap = 2;
        inline constexpr int foldedBandHeight = 66, bandHeader = 26;
        inline constexpr float labelPoints = 10.5f, readoutPoints = 10.5f, scalePoints = 10.0f, wellPoints = 10.0f, pillPoints = 10.0f;
        inline float smallestText() { return std::min ({ labelPoints, readoutPoints, scalePoints, wellPoints, pillPoints }); }
    }

    /** Window > Text Size grows the whole mixer (text, parts, strips) by this much: 0 Standard, 1 Large, 2 Larger, 3 Largest. */
    /** The desk is drawn as designed at Standard and Large (its text is never under 10 points), then grows as a whole,
        so every part keeps its proportions and its text stays inside it. On a Mac (1 or 2 device pixels a point) every
        edge stays on a whole pixel but at Larger on a screen of 1 pixel a point. */
    inline float growthFor (int textSizeStep)
    {
        static const float steps[] { 1.0f, 1.0f, 1.25f, 1.5f };
        return steps[juce::jlimit (0, 3, textSizeStep)];
    }
    inline float growth() { return growthFor (textScaleStep()); }

    inline juce::Font labelFont (float pts)   { return fontCondensed (pts / textScale); }
    inline juce::Font numberFont (float pts)
    {
        auto& t = Typefaces::get();
        return t.mono != nullptr ? juce::Font (juce::FontOptions (t.mono).withHeight (pts)) : juce::Font (juce::FontOptions (pts));
    }
    inline juce::Font numberFontMedium (float pts)
    {
        auto& t = Typefaces::get();
        return t.monoMedium != nullptr ? juce::Font (juce::FontOptions (t.monoMedium).withHeight (pts)) : numberFont (pts);
    }

    //==============================================================================
    /** Whole device pixels: positions and widths rounded at the scale the graphics context draws at. */
    struct Pixels
    {
        explicit Pixels (float s) : scale (s > 0.0f ? s : 1.0f) {}
        explicit Pixels (juce::Graphics& g) : Pixels (g.getInternalContext().getPhysicalPixelScaleFactor()) {}
        float scale;

        float snap (float v) const { return std::round (v * scale) / scale; }
        juce::Rectangle<float> snap (juce::Rectangle<float> r) const
        {
            const float x0 = snap (r.getX()), y0 = snap (r.getY()), x1 = snap (r.getRight()), y1 = snap (r.getBottom());
            return { x0, y0, std::max (x1 - x0, 1.0f / scale), std::max (y1 - y0, 1.0f / scale) };
        }
        /** A line of this width in points, as a whole number of device pixels (one at least). */
        float line (float points) const { return std::max (1.0f, std::round (points * scale)) / scale; }
        /** A rectangle filled on whole pixels. */
        void fill (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c) const
        {
            const auto s = snap (r);
            if (s.isEmpty()) return;
            g.setColour (c);
            g.fillRect (s);
        }
        /** A rounded rectangle: its straight edges on whole pixels, only its corners blended. */
        void fillRounded (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c) const
        {
            g.setColour (c);
            g.fillRoundedRectangle (snap (r), std::min (radius, std::min (r.getWidth(), r.getHeight()) * 0.5f));
        }
        /** A horizontal hairline across [x0, x1] whose top is at y. */
        void hline (juce::Graphics& g, float x0, float x1, float y, juce::Colour c, float points = 1.0f) const
        {
            fill (g, { x0, snap (y), x1 - x0, line (points) }, c);
        }
        void vline (juce::Graphics& g, float x, float y0, float y1, juce::Colour c, float points = 1.0f) const
        {
            fill (g, { snap (x), y0, line (points), y1 - y0 }, c);
        }
    };

    //==============================================================================
    // Geometry
    enum class StripKind { track, bus, output };
    enum class StripWidth { normal, wide, folded };

    struct StripSpec
    {
        StripKind kind = StripKind::track;
        StripWidth width = StripWidth::normal;
        bool recordable = false;
        int sends = 0;
        bool insertsFolded = false, sendsFolded = false;
        int faderTravel = sizes::faderTravel;
        bool pan = true;              // an output strip has none
        bool pills = true;            // nor mute and solo
        bool compact = false;         // folded inside a folded band: a short meter under its initials

        bool operator== (const StripSpec& o) const
        {
            return kind == o.kind && width == o.width && recordable == o.recordable && sends == o.sends && insertsFolded == o.insertsFolded
                   && sendsFolded == o.sendsFolded && faderTravel == o.faderTravel && pan == o.pan && pills == o.pills && compact == o.compact;
        }
        bool operator!= (const StripSpec& o) const { return ! (*this == o); }
    };

    struct StripGeometry
    {
        int width = 0, height = 0;
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> parts;
        juce::Rectangle<int> part (const juce::String& n) const { for (auto& p : parts) if (p.first == n) return p.second; return {}; }
        void add (const juce::String& n, juce::Rectangle<int> r) { parts.push_back ({ n, r }); }
    };

    inline int stripWidthFor (StripWidth w) { return w == StripWidth::wide ? sizes::stripWide : w == StripWidth::folded ? sizes::stripFolded : sizes::stripNormal; }

    /** Every part of a strip, top to bottom, at 100 percent (the window's scale multiplies them all). */
    inline StripGeometry layoutStrip (const StripSpec& s)
    {
        using namespace sizes;
        StripGeometry g;
        g.width = stripWidthFor (s.width);
        const int W = g.width;
        int y = 0;
        if (s.width == StripWidth::folded && s.compact)
        {
            // in a folded band: the initials, a short meter
            g.add ("nameTile", { 0, 0, W, 16 });
            g.add ("meter", { (W - (2 * meterBar + 1)) / 2, 19, 2 * meterBar + 1, foldedBandHeight - 22 });
            g.height = foldedBandHeight;
            return g;
        }
        if (s.width == StripWidth::folded)
        {
            // folded: the colour and the initials, the meter for the whole travel, the arrow to open it again
            g.add ("nameTile", { 0, y, W, nameTile });
            y += nameTile + gap;
            const int top = y;
            y = top + routing + gap + insertSlots * insert + (insertSlots - 1) * smallGap + gap;          // keep the meter level with its neighbours'
            g.add ("meter", { (W - (2 * meterBar + 1)) / 2, y + capHeight / 2, 2 * meterBar + 1, s.faderTravel });
            y += s.faderTravel + capHeight + smallGap + readouts + smallGap;
            g.add ("collapse", { 0, y, W, collapse });
            y += collapse + gap;
            g.height = y;
            return g;
        }

        g.add ("nameTile", { 0, y, W, nameTile });            y += nameTile + gap;
        g.add ("routing", { 0, y, W, routing });              y += routing + gap;
        const int slots = s.insertsFolded ? 1 : insertSlots;
        for (int i = 0; i < slots; ++i)
        {
            g.add ("insert" + juce::String (i), { 0, y, W, insert });
            y += insert + (i + 1 < slots ? smallGap : 0);
        }
        y += gap;
        if (! s.sendsFolded && s.sends > 0)
        {
            for (int i = 0; i < s.sends; ++i)
            {
                g.add ("send" + juce::String (i), { 0, y, W, send });
                y += send + (i + 1 < s.sends ? smallGap : 0);
            }
            y += gap;
        }
        if (s.pan)
        {
            g.add ("pan", { (W - pan) / 2, y, pan, pan });
            y += pan + gap;
        }
        const int pillX = (W - std::min (pillWidth, W - 8)) / 2, pillW = std::min (pillWidth, W - 8);
        if (s.pills)
        {
            g.add ("muteSolo", { pillX, y, pillW, pillHeight });
            y += pillHeight + gap;
        }
        if (s.recordable && s.kind == StripKind::track)
        {
            g.add ("recMonitor", { pillX, y, pillW, pillHeight });
            y += pillHeight + gap;
        }
        y += smallGap;
        // the fader: its scale on the left, the slot, the cap's overhang above and below the travel; the meter on the right
        const int faderTop = y;
        g.add ("fader", { 0, faderTop, W, s.faderTravel + capHeight });
        const int travelTop = faderTop + capHeight / 2;
        const int meterX = W - 3 - (2 * meterBar + 1);
        g.add ("meter", { meterX, travelTop, 2 * meterBar + 1, s.faderTravel });
        const int slotCentre = W == stripNormal ? 32 : (meterX - 2) / 2 + 9;
        g.add ("faderSlot", { slotCentre - 2, travelTop, 4, s.faderTravel });
        g.add ("faderTravel", { slotCentre - capWidth / 2, travelTop, capWidth, s.faderTravel });
        g.add ("scale", { 1, travelTop, slotCentre - capWidth / 2 - 2, s.faderTravel });
        y = faderTop + s.faderTravel + capHeight + smallGap;
        g.add ("readouts", { 4, y, W - 7, readouts });         y += readouts + smallGap;
        g.add ("collapse", { 0, y, W, collapse });              y += collapse + gap;
        g.height = y;
        return g;
    }

    struct BandSpec { int strips = 0; bool folded = false; int faderTravel = sizes::faderTravel; };
    struct BandGeometry { int height = 0, stripWidth = 0; };

    /** A band's row of strips: unfolded, as tall as a strip; folded, a row of short meters 20 wide. */
    inline BandGeometry layoutBand (const BandSpec& b)
    {
        if (b.folded) return { sizes::foldedBandHeight, sizes::stripFolded };
        StripSpec s;
        s.faderTravel = b.faderTravel;
        return { layoutStrip (s).height, sizes::stripNormal };
    }

    //==============================================================================
    // The meter's scale: the top 30 dB take 60 percent of the height, -60 dBFS at the bottom
    inline float meterFraction (float db)
    {
        if (db >= -30.0f) return juce::jlimit (0.0f, 1.0f, 0.4f + 0.6f * (db + 30.0f) / 30.0f);
        return juce::jlimit (0.0f, 1.0f, 0.4f * (db + 60.0f) / 30.0f);
    }
    enum class MeterZone { ink, reference, hot };
    inline MeterZone meterZone (float db) { return db > -6.0f ? MeterZone::hot : db > -18.0f ? MeterZone::reference : MeterZone::ink; }

    //==============================================================================
    /** Figures twice a second; bars every display frame. */
    struct ReadoutPace
    {
        static constexpr double numbersPerSecond = 2.0;
        double next = -1.0;
        bool numbersDue (double now) noexcept
        {
            if (next >= 0.0 && now + 1e-9 < next) return false;
            next = (next < 0.0 ? now : next) + 1.0 / numbersPerSecond;
            if (next <= now) next = now + 1.0 / numbersPerSecond;
            return true;
        }
    };

    inline juce::String minusSign() { return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")); }

    /** dB as the mixer writes it: one decimal, a real minus sign, -inf at the floor. */
    inline juce::String formatDb (double db, int decimals = 1)
    {
        if (db <= -95.95) return minusSign() + "inf";
        const auto t = tonkori::numbers::fixed (std::abs (db), decimals);
        if (t.getDoubleValue() == 0.0) return t;
        return (db < 0 ? minusSign() : (db > 0 ? juce::String ("+") : juce::String())) + t;
    }

    /** A level typed in: either minus sign, a plus, "dB" or not, "-inf" or "inf"; to 0.01 dB. */
    inline double parseLevel (const juce::String& typed)
    {
        auto t = typed.trim().replace (minusSign(), "-").replace (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e")), "inf").toLowerCase();
        t = t.upToFirstOccurrenceOf ("db", false, true).trim();
        if (t.contains ("inf")) return -96.0;
        const double v = std::round (t.getDoubleValue() * 100.0) / 100.0;
        return juce::jlimit (-96.0, 6.0, v);
    }

    /** A fine (Shift) drag: 0.05 dB a step, the same at unity and everywhere. */
    inline double fineDrag (double startDb, int steps) { return juce::jlimit (-96.0, 6.0, startDb + 0.05 * steps); }

    /** What a strip's meter shows: bars from the reading every frame, the peak line held then falling, the over
        latched until clicked, and the peak figure rewritten twice a second with the largest peak of its half second. */
    struct MeterDisplay
    {
        bool rmsPlus3 = false;
        float barDb[2] { -120.0f, -120.0f }, peakDb[2] { -120.0f, -120.0f };
        bool overLit[2] {};
        double peakHoldUntil[2] {};
        int textUpdates = 0, barUpdates = 0;
        juce::String peakText;
        ReadoutPace pace;
        float largestSinceText = 0.0f;
        double lastFrame = -1.0;

        void frame (const tonkori::deskmeter::Reading& r, double now)
        {
            const double dt = lastFrame < 0.0 ? 0.0 : std::max (0.0, now - lastFrame);
            lastFrame = now;
            for (int c = 0; c < 2; ++c)
            {
                barDb[c] = (float) tonkori::deskmeter::rmsDb (r.meanSquare[c], rmsPlus3);
                const float pk = std::max (r.peak[c], r.truePeak[c]);
                const float pkDb = juce::Decibels::gainToDecibels (pk, -120.0f);
                if (pkDb >= peakDb[c] || now > peakHoldUntil[c]) { peakDb[c] = std::max (pkDb, peakDb[c] - (float) (20.0 / 1.7 * dt)); }
                if (pkDb >= peakDb[c] - 1e-6f) peakHoldUntil[c] = now + 1.5;
                if (r.over[c]) overLit[c] = true;
                largestSinceText = std::max (largestSinceText, pk);
            }
            ++barUpdates;
            if (pace.numbersDue (now))
            {
                peakText = largestSinceText > 0.0f ? formatDb (juce::Decibels::gainToDecibels (largestSinceText, -120.0f)) : juce::String();
                largestSinceText = 0.0f;
                ++textUpdates;
            }
        }
        void clearOvers() { overLit[0] = overLit[1] = false; }
    };

    //==============================================================================
    /** Everything a strip shows, read from the session (the mixer fills it; the tests make one up). */
    struct StripModel
    {
        struct Insert { juce::String name; bool enabled = true; };
        struct Send { juce::String name; float db = 0; bool preFader = false; bool muted = false; };
        juce::String name, route;
        juce::Colour colour;
        bool routeIsSource = false;                 // an input: the routing well shows where it comes from
        std::vector<Insert> inserts;
        int insertsHidden = 0;
        std::vector<Send> sends;
        float pan = 0.0f;
        bool mute = false, solo = false, rec = false, monitor = false, selected = false, recordable = false, frozen = false;
        double faderDb = 0.0;
        MeterDisplay meter;
        int channels = 2;
        float grDb = 0.0f;                          // gain reduction on the strip now (0 or negative)
        juce::String levelText;                     // the fader's level
    };

    //==============================================================================
    // Painters: one for each part, used by the live strip's pieces and, put together, by paintStrip

    /** A sunk well: flat fill, its top edge in shade, the band's lit lip under its bottom edge. */
    inline void paintWell (juce::Graphics& g, juce::Rectangle<float> r, const Palette& p, float radius = 3.0f)
    {
        const Pixels px (g);
        const auto s = px.snap (r);
        px.hline (g, s.getX() + radius, s.getRight() - radius, s.getBottom(), wellLip (p));
        px.fillRounded (g, s, radius, well (p));
        px.hline (g, s.getX() + radius, s.getRight() - radius, s.getY(), wellShade (p));
    }

    /** A tile standing on the band: its top lit, a shade under it. */
    inline void paintTile (juce::Graphics& g, juce::Rectangle<float> r, const Palette& p, bool selected, float radius = 4.0f)
    {
        const Pixels px (g);
        const auto s = px.snap (r);
        px.hline (g, s.getX() + radius, s.getRight() - radius, s.getBottom(), tileShade (p));
        px.fillRounded (g, s, radius, stripTile (p, selected));
        px.hline (g, s.getX() + radius, s.getRight() - radius, s.getY(), tileLight (p, selected));
    }

    inline void drawText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Font f, juce::Colour c,
                          juce::Justification j = juce::Justification::centredLeft)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j, true);
    }

    /** The name tile: the track's colour as a band along its top, the name on it; selected, brighter with a light rim. */
    inline void paintNameTile (juce::Graphics& g, juce::Rectangle<float> r, const StripModel& m, const Palette& p, bool folded)
    {
        const Pixels px (g);
        paintTile (g, r, p, m.selected, 3.0f);
        const auto s = px.snap (r);
        px.fill (g, { s.getX() + 2.0f, s.getY(), s.getWidth() - 4.0f, 3.0f }, m.colour.withAlpha (1.0f));
        if (m.selected)
        {
            const auto rim = selectedRim (p);
            px.hline (g, s.getX() + 3.0f, s.getRight() - 3.0f, s.getBottom() - px.line (1.0f), rim);
            px.vline (g, s.getX(), s.getY() + 3.0f, s.getBottom() - 3.0f, rim);
            px.vline (g, s.getRight() - px.line (1.0f), s.getY() + 3.0f, s.getBottom() - 3.0f, rim);
        }
        const auto ink = m.selected ? selectedInk (p) : labelInk (p);
        if (folded)
            drawText (g, m.name.substring (0, 2), s.withTrimmedTop (3.0f), labelFont (sizes::labelPoints), ink, juce::Justification::centred);
        else
            drawText (g, m.name, s.withTrimmedTop (4.0f).withTrimmedLeft (4.0f).withTrimmedRight (3.0f), labelFont (sizes::labelPoints), ink, juce::Justification::bottomLeft);
    }

    /** The routing well: where the strip goes (an arrow out), or for an input where it comes from (an arrow in). */
    inline void paintRouting (juce::Graphics& g, juce::Rectangle<float> r, const StripModel& m, const Palette& p)
    {
        paintWell (g, r, p);
        const auto arrow = juce::String (juce::CharPointer_UTF8 (m.routeIsSource ? "\xe2\x86\x90 " : "\xe2\x86\x92 "));
        drawText (g, arrow + m.route, r.reduced (4.0f, 0.0f), labelFont (sizes::wellPoints), wellDimInk (p));
    }

    /** An insert slot: the plug-in's name; bypassed, the same shape in grey; empty, a short rule. */
    inline void paintInsert (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name, bool enabled, bool empty, const Palette& p)
    {
        paintWell (g, r, p);
        const Pixels px (g);
        if (empty)
        {
            px.hline (g, r.getX() + 5.0f, r.getX() + 12.0f, r.getCentreY(), wellDimInk (p).withAlpha (1.0f).interpolatedWith (well (p), 0.45f));
            return;
        }
        drawText (g, name, r.reduced (4.0f, 0.0f), labelFont (sizes::wellPoints), enabled ? wellInk (p) : wellDimInk (p));
    }

    /** A send: its name, and its level as a thin bar along the well's foot (pre-fader marked). */
    inline void paintSend (juce::Graphics& g, juce::Rectangle<float> r, const StripModel::Send& s, const Palette& p)
    {
        paintWell (g, r, p);
        const Pixels px (g);
        const float frac = juce::jlimit (0.0f, 1.0f, meterFraction (s.db));
        const auto bar = juce::Rectangle<float> (r.getX() + 3.0f, r.getBottom() - 3.0f, (r.getWidth() - 6.0f) * frac, 1.0f);
        if (! s.muted && frac > 0.0f) px.fill (g, { bar.getX(), bar.getY(), bar.getWidth(), px.line (1.0f) }, wellDimInk (p));
        drawText (g, s.name + (s.preFader ? " pre" : ""), r.reduced (4.0f, 0.0f).withTrimmedBottom (2.0f), labelFont (sizes::wellPoints), s.muted ? wellDimInk (p) : wellInk (p));
    }

    /** The pan dome: a ring, the value as an arc from the centre, a raised knob with its pointer. */
    inline void paintPan (juce::Graphics& g, juce::Rectangle<float> r, float pan, const Palette& p)
    {
        const auto c = r.getCentre();
        const float R = r.getWidth() * 0.5f - 1.5f;
        juce::Path ring;
        ring.addCentredArc (c.x, c.y, R, R, 0.0f, -2.356f, 2.356f, true);
        g.setColour (juce::Colour (p.line));
        g.strokePath (ring, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float a = juce::jlimit (-1.0f, 1.0f, pan) * 2.356f;
        if (std::abs (pan) > 0.005f)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, R, R, 0.0f, std::min (0.0f, a), std::max (0.0f, a), true);
            g.setColour (figureInk (p));
            g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour (figureInk (p));
            g.fillRect (c.x - 0.75f, c.y - R - 1.0f, 1.5f, 2.0f);
        }
        const float k = R * 0.68f;
        g.setColour (stripTile (p, false).interpolatedWith (juce::Colour (p.text), 0.04f));
        g.fillEllipse (c.x - k, c.y - k, 2 * k, 2 * k);
        g.setColour (tileLight (p, false));
        juce::Path hi;
        hi.addCentredArc (c.x, c.y, k - 0.5f, k - 0.5f, 0.0f, -1.2f, 1.2f, true);
        g.strokePath (hi, juce::PathStrokeType (1.0f));
        g.setColour (figureInk (p));
        g.drawLine (c.x, c.y, c.x + std::sin (a) * (k - 1.5f), c.y - std::cos (a) * (k - 1.5f), 1.25f);
    }

    /** One segmented pill of two halves; a lit half takes its meaning's colour, an off half keeps its shape in grey. */
    inline void paintPill (juce::Graphics& g, juce::Rectangle<float> r, const char* left, bool leftLit, Role leftRole,
                           const char* right, bool rightLit, Role rightRole, const Palette& p)
    {
        const Pixels px (g);
        const auto s = px.snap (r);
        paintTile (g, s, p, false, 4.0f);
        const float half = px.snap (s.getX() + s.getWidth() * 0.5f);
        auto halfRect = [&] (bool l) { return l ? juce::Rectangle<float> (s.getX(), s.getY(), half - s.getX(), s.getHeight())
                                                : juce::Rectangle<float> (half, s.getY(), s.getRight() - half, s.getHeight()); };
        for (bool l : { true, false })
        {
            const bool lit = l ? leftLit : rightLit;
            const Role role = l ? leftRole : rightRole;
            const auto hr = halfRect (l);
            if (lit)
            {
                // lit: the luminous fill, its rim lighter along the top
                g.saveState();
                g.reduceClipRegion (hr.toNearestInt());
                px.fillRounded (g, s, 4.0f, litFill (role, p));
                px.hline (g, s.getX() + 4.0f, s.getRight() - 4.0f, s.getY(), litRim (role, p));
                g.restoreState();
            }
            drawText (g, l ? left : right, hr, labelFont (sizes::pillPoints).boldened(), lit ? litInk (p) : pillInk (p), juce::Justification::centred);
        }
        px.vline (g, half - px.line (1.0f) * 0.5f, s.getY() + 1.0f, s.getBottom() - 1.0f, divider (p));
    }

    /** The fader's printed scale: the law's figures and ticks, on the plate beside the slot. */
    inline void paintScale (juce::Graphics& g, juce::Rectangle<float> scale, juce::Rectangle<float> travel, const Palette& p)
    {
        const Pixels px (g);
        static const std::pair<double, const char*> marks[] { { 6.0, "+6" }, { 0.0, "0" }, { -10.0, "10" }, { -20.0, "20" }, { -30.0, "30" }, { -40.0, "40" }, { -60.0, "60" } };
        const auto f = numberFont (sizes::scalePoints);
        float lastLabel = -1000.0f;
        for (auto& m : marks)
        {
            const float y = travel.getBottom() - (float) faderlaw::toPosition (m.first) * travel.getHeight();
            px.hline (g, scale.getRight() - 4.0f, scale.getRight(), y, tick (p));
            if (y - lastLabel < 11.0f) continue;              // a short fader keeps the figures that have room
            lastLabel = y;
            const auto box = juce::Rectangle<float> (scale.getX(), juce::jlimit (travel.getY() - 6.0f, travel.getBottom() - 5.0f, y - 5.0f), scale.getWidth() - 5.0f, 10.0f);
            drawText (g, m.second, box, f, scaleInk (p), juce::Justification::centredRight);
        }
    }

    /** The fader cap: raised, ivory lit from above, one dark index line; a bus's and an output's cap carry their band's hue. */
    inline void paintCap (juce::Graphics& g, juce::Rectangle<float> cap, StripKind kind, const Palette& p)
    {
        const Pixels px (g);
        const auto s = px.snap (cap);
        auto top = table::capTop(), bottom = table::capBottom();
        if (kind == StripKind::bus)    { top = top.interpolatedWith (hue (Role::busBand, p), 0.25f); bottom = bottom.interpolatedWith (hue (Role::busBand, p), 0.45f); }      // bus cap
        if (kind == StripKind::output) { top = top.interpolatedWith (hue (Role::outputBand, p), 0.25f); bottom = bottom.interpolatedWith (hue (Role::outputBand, p), 0.45f); }  // output cap
        px.fill (g, s.translated (0.0f, px.line (1.0f)).withTrimmedLeft (1.0f).withTrimmedRight (1.0f), tileShade (p));
        g.setGradientFill (juce::ColourGradient (top, 0.0f, s.getY(), bottom, 0.0f, s.getBottom(), false));
        g.fillRoundedRectangle (s, 3.0f);
        px.hline (g, s.getX() + 3.0f, s.getRight() - 3.0f, s.getCentreY() - px.line (1.0f) * 0.5f, table::capIndex());
    }

    /** The meter: two bars in a sunk slot, RMS as the bar in its zone colours, the peak a one-point line, an over lit
        as a cap along the top, gain reduction a two-point line down from the top between the bars. */
    inline void paintMeter (juce::Graphics& g, juce::Rectangle<float> m, const MeterDisplay& d, int channels, float grDb, const Palette& p)
    {
        const Pixels px (g);
        paintWell (g, m.expanded (1.0f, 1.0f), p, 2.0f);
        const float barW = (m.getWidth() - 1.0f) * 0.5f;
        for (int c = 0; c < 2; ++c)
        {
            const int src = channels > 1 ? c : 0;
            const auto bar = juce::Rectangle<float> (m.getX() + c * (barW + 1.0f), m.getY(), barW, m.getHeight());
            const float level = d.barDb[src];
            const float top = bar.getBottom() - meterFraction (level) * bar.getHeight();
            if (level > -60.0f)
            {
                // the bar, in its zones: ink to -18, ochre to -6, vermilion above
                const float y18 = bar.getBottom() - meterFraction (-18.0f) * bar.getHeight();
                const float y6 = bar.getBottom() - meterFraction (-6.0f) * bar.getHeight();
                px.fill (g, { bar.getX(), std::max (top, y18), barW, bar.getBottom() - std::max (top, y18) }, meterInk (p));
                if (top < y18) px.fill (g, { bar.getX(), std::max (top, y6), barW, y18 - std::max (top, y6) }, meterRef (p));
                if (top < y6)  px.fill (g, { bar.getX(), top, barW, y6 - top }, meterHot (p));
            }
            if (d.peakDb[src] > -60.0f)
                px.hline (g, bar.getX(), bar.getRight(), bar.getBottom() - meterFraction (d.peakDb[src]) * bar.getHeight(), meterPeak (p));
            if (d.overLit[src])
                px.fill (g, { bar.getX(), bar.getY() - 1.0f, barW, 3.0f }, meterHot (p));
        }
        if (grDb < -0.05f)
        {
            const float len = (1.0f - meterFraction (grDb)) * m.getHeight();
            px.fill (g, { m.getCentreX() - 1.0f, m.getY(), 2.0f, len }, meterGr (p));
        }
    }

    inline void paintReadouts (juce::Graphics& g, juce::Rectangle<float> r, const StripModel& m, const Palette& p)
    {
        drawText (g, m.levelText.isNotEmpty() ? m.levelText : formatDb (m.faderDb), r, numberFont (sizes::readoutPoints), figureInk (p), juce::Justification::centredLeft);
        drawText (g, m.meter.peakText, r, numberFont (sizes::readoutPoints), figureDimInk (p), juce::Justification::centredRight);
    }

    /** The fold arrow: a small chevron, pointing in when it would fold the strip, out when it would open it. */
    inline void paintCollapse (juce::Graphics& g, juce::Rectangle<float> r, bool folded, const Palette& p)
    {
        const auto c = r.getCentre();
        juce::Path chevron;
        const float d = folded ? 1.0f : -1.0f;
        chevron.startNewSubPath (c.x - 1.5f * d, c.y - 3.0f);
        chevron.lineTo (c.x + 1.5f * d, c.y);
        chevron.lineTo (c.x - 1.5f * d, c.y + 3.0f);
        g.setColour (scaleInk (p));
        g.strokePath (chevron, juce::PathStrokeType (1.25f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }

    /** A bus's and an output's strips carry their band's hue along their left edge. */
    inline void paintStripEdge (juce::Graphics& g, juce::Rectangle<float> r, StripKind kind, const Palette& p)
    {
        if (kind == StripKind::track) return;
        const Pixels px (g);
        const auto edge = kind == StripKind::bus ? bandInk (Role::busBand, p) : bandInk (Role::outputBand, p);       // the bus or output band's edge
        px.vline (g, r.getX(), r.getY() + 3.0f, r.getBottom() - 3.0f, edge, 1.0f);
    }

    /** The whole strip, every part where layoutStrip put it. */
    inline void paintStrip (juce::Graphics& g, const StripModel& m, const StripSpec& spec, const StripGeometry& geo, const Palette& p)
    {
        auto part = [&] (const char* n) { return geo.part (n).toFloat(); };
        Pixels (g).fill (g, { 0.0f, 0.0f, (float) geo.width, (float) geo.height }, band (p));
        const bool folded = spec.width == StripWidth::folded;
        paintNameTile (g, part ("nameTile"), m, p, folded);
        if (folded)
        {
            paintMeter (g, part ("meter"), m.meter, m.channels, m.grDb, p);
            if (! part ("collapse").isEmpty()) paintCollapse (g, part ("collapse"), true, p);
            return;
        }
        paintRouting (g, part ("routing"), m, p);
        for (int i = 0; i < sizes::insertSlots; ++i)
        {
            const auto r = geo.part ("insert" + juce::String (i)).toFloat();
            if (r.isEmpty()) break;
            if (spec.insertsFolded)
            {
                juce::String all;
                for (auto& in : m.inserts) all << (all.isEmpty() ? "" : ", ") << in.name;
                paintInsert (g, r, all, true, m.inserts.empty(), p);
            }
            else if (i < (int) m.inserts.size()) paintInsert (g, r, m.inserts[(size_t) i].name, m.inserts[(size_t) i].enabled, false, p);
            else paintInsert (g, r, {}, true, true, p);
        }
        for (int i = 0; i < (int) m.sends.size(); ++i)
        {
            const auto r = geo.part ("send" + juce::String (i)).toFloat();
            if (! r.isEmpty()) paintSend (g, r, m.sends[(size_t) i], p);
        }
        if (! part ("pan").isEmpty()) paintPan (g, part ("pan"), m.pan, p);
        if (! part ("muteSolo").isEmpty())
            paintPill (g, part ("muteSolo"), "M", m.mute, Role::mute, "S", m.solo, Role::monitor, p);          // mute | solo (monitor)
        if (! part ("recMonitor").isEmpty())
            paintPill (g, part ("recMonitor"), "R", m.rec, Role::record, "I", m.monitor, Role::monitor, p);   // record arm | input monitor
        const auto travel = part ("faderTravel");
        paintScale (g, part ("scale"), travel, p);
        paintWell (g, part ("faderSlot"), p, 2.0f);
        const float capY = travel.getBottom() - (float) faderlaw::toPosition (m.faderDb) * travel.getHeight();
        paintCap (g, { travel.getX(), capY - sizes::capHeight * 0.5f, (float) sizes::capWidth, (float) sizes::capHeight }, spec.kind, p);
        paintMeter (g, part ("meter"), m.meter, m.channels, m.grDb, p);
        paintReadouts (g, part ("readouts"), m, p);
        paintCollapse (g, part ("collapse"), false, p);
        paintStripEdge (g, { 0.0f, 0.0f, (float) geo.width, (float) geo.height }, spec.kind, p);
    }

    /** The flat colours a quiet strip is made of (nothing lit, no level): every pixel off a curve or a letter is one. */
    inline std::vector<juce::Colour> flatColours (const Palette& p)
    {
        return { band (p), ground (p), stripTile (p, false), stripTile (p, true), well (p), wellShade (p), wellLip (p),
                 tileLight (p, false), tileLight (p, true), tileShade (p), selectedRim (p), tick (p), divider (p),
                 wellDimInk (p).interpolatedWith (well (p), 0.45f) };
    }
}

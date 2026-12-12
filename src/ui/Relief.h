// Included by Theme.h, after the colours (it reads them). Include Theme.h, not this file.

/*  Relief: how the interface gets its depth. Four rules, and nothing that is not one of them.

    1. One light, from above (Le Corbusier: volumes brought together in light). A raised thing
       catches it along its top edge and leaves a short shadow under itself; a sunk thing is
       shaded under its upper edge and catches the light on its lower lip.
    2. Three heights only: the floor (lanes), the plate (panels, strips), the control (buttons,
       knobs, fader caps). A plate shades the floor beside it.
    3. Parts meet at a shadow joint (Zumthor): a dark hairline with a lit lip, never a drawn border.
    4. What is on gives light (Ito's Tower of Winds): meters, lamps, the lit edge of a selection.
       What is off is a dark aperture.

    Reduce (Maeda): no ornament, no second light, no gradient the light does not explain.
    Settings > Appearance > Relief sets how much: Flat, Soft or Full. */

namespace tonkori::ui::relief
{
    /** 0 flat, 0.55 soft, 1 full. */
    inline float& amount() { static float a = 1.0f; return a; }
    inline const std::array<float, 3>& steps() { static const std::array<float, 3> s { 0.0f, 0.55f, 1.0f }; return s; }
    inline const char* stepName (int i) { static const char* n[] { "Flat", "Soft", "Full" }; return n[juce::jlimit (0, 2, i)]; }
    inline int step()
    {
        int best = 0;
        for (int i = 0; i < 3; ++i) if (std::abs (steps()[(size_t) i] - amount()) < std::abs (steps()[(size_t) best] - amount())) best = i;
        return best;
    }
    inline bool on() { return amount() > 0.01f; }

    /** The light where it lands: nearly white on a pale scheme (it needs to be, to read), a
        little warm light on a dark one. */
    inline juce::Colour lit (float strength = 1.0f)
    {
        const float a = (colours::lightTheme ? 0.80f : 0.105f) * strength * amount();
        return (colours::lightTheme ? juce::Colours::white : juce::Colour (0xfffff3dc)).withAlpha (juce::jlimit (0.0f, 1.0f, a));
    }

    /** Shade: where the light does not reach. */
    inline juce::Colour shade (float strength = 1.0f)
    {
        const float a = (colours::lightTheme ? 0.16f : 0.44f) * strength * amount();
        return juce::Colours::black.withAlpha (juce::jlimit (0.0f, 1.0f, a));
    }

    /** A colour turned towards the light (amount > 0) or away from it (amount < 0). */
    inline juce::Colour turn (juce::Colour c, float towardsLight)
    {
        const float k = towardsLight * amount();
        if (k >= 0.0f) return c.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 1.0f, k * (colours::lightTheme ? 0.55f : 0.05f)));
        return c.interpolatedWith (juce::Colours::black, juce::jlimit (0.0f, 1.0f, -k * (colours::lightTheme ? 0.055f : 0.13f)));
    }

    /** The fill of a control standing on a plate: a shade nearer the light than the plate. */
    inline juce::Colour controlFill (juce::Colour plate)
    {
        if (! on()) return plate;
        return colours::lightTheme ? plate.interpolatedWith (juce::Colours::white, 0.55f * amount())
                                   : plate.interpolatedWith (colours::text, 0.075f * amount());
    }

    /** Knob and fader caps: ink on a pale scheme, a pale metal on a dark one (figure against ground). */
    inline juce::Colour capColour()
    {
        return colours::panel.interpolatedWith (colours::text, colours::lightTheme ? 0.84f : 0.24f);
    }
    inline juce::Colour capMark()
    {
        return colours::lightTheme ? colours::panel : colours::text;
    }

    //==============================================================================
    /** The short shadow a raised thing leaves under itself. */
    inline void contactShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float reach = 2.0f)
    {
        if (! on() || reach <= 0.0f) return;
        const int layers = juce::jlimit (1, 5, juce::roundToInt (reach));
        for (int i = layers; i >= 1; --i)
        {
            g.setColour (shade (0.34f * (float) (layers - i + 1) / (float) layers));
            g.fillRoundedRectangle (r.translated (0.0f, (float) i * reach / (float) layers), radius);
        }
    }

    /** A raised plate or control. */
    inline void raised (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill, float lift = 1.0f)
    {
        if (! on()) { g.setColour (fill); g.fillRoundedRectangle (r, radius); return; }
        contactShadow (g, r, radius, 2.0f * lift);
        g.setGradientFill (juce::ColourGradient (turn (fill, 1.0f), 0.0f, r.getY(), turn (fill, -0.8f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
        const float inset = juce::jmax (1.0f, radius * 0.7f);
        g.setColour (lit (1.0f));
        g.fillRect (r.getX() + inset, r.getY() + 0.5f, r.getWidth() - 2.0f * inset, 1.0f);       // the top edge catches the light
        g.setColour (shade (0.45f));
        g.fillRect (r.getX() + inset, r.getBottom() - 1.0f, r.getWidth() - 2.0f * inset, 1.0f);  // the underside turns away
    }

    /** Pushed in, or lit from inside (a toggled button): flush with the plate, shaded under its upper edge. */
    inline void pressed (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);
        if (! on()) return;
        const float inset = juce::jmax (1.0f, radius * 0.7f);
        g.setColour (shade (0.75f));
        g.fillRect (r.getX() + inset, r.getY() + 0.5f, r.getWidth() - 2.0f * inset, 1.0f);
        g.setColour (shade (0.30f));
        g.fillRect (r.getX() + inset * 0.6f, r.getY() + 1.5f, r.getWidth() - 1.2f * inset, 1.0f);
    }

    /** A sunk aperture: a slot, a window, a field. Leave a pixel under it for the lit lip. */
    inline void well (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);
        if (! on()) return;
        const float depth = juce::jmin (5.0f, r.getHeight() * 0.5f);
        g.setGradientFill (juce::ColourGradient (shade (0.95f), 0.0f, r.getY(), shade (0.0f), 0.0f, r.getY() + depth, false));
        g.fillRoundedRectangle (r.withHeight (juce::jmin (r.getHeight(), depth + radius)), radius);
        const float inset = juce::jmax (1.0f, radius * 0.7f);
        g.setColour (lit (0.9f));
        g.fillRect (r.getX() + inset, r.getBottom(), r.getWidth() - 2.0f * inset, 1.0f);
    }

    /** A shadow joint across (two parts meeting): a dark hairline, its lower lip lit. */
    inline void jointH (juce::Graphics& g, float x, float y, float w)
    {
        if (! on()) { g.setColour (colours::line); g.fillRect (x, y, w, 1.0f); return; }
        g.setColour (shade (0.85f)); g.fillRect (x, y, w, 1.0f);
        g.setColour (lit (0.85f));   g.fillRect (x, y + 1.0f, w, 1.0f);
    }

    /** A shadow joint down: the gap `weight` wide, the plate beyond it lit along its edge. */
    inline void jointV (juce::Graphics& g, float x, float y, float h, float weight = 1.0f)
    {
        if (! on()) { g.setColour (colours::lineStrong.withMultipliedAlpha (0.6f)); g.fillRect (x, y, weight, h); return; }
        g.setColour (shade (0.95f)); g.fillRect (x, y, weight, h);
        g.setColour (lit (0.7f));    g.fillRect (x + weight, y, 1.0f, h);
    }

    enum class From { above, left, below, right };

    /** The shade a plate throws onto the floor beside it: darkest at the plate, gone in `reach`. */
    inline void cast (juce::Graphics& g, juce::Rectangle<float> floor, From from, float reach = 9.0f, float strength = 1.0f)
    {
        if (! on()) return;
        const auto dark = shade (0.62f * strength), none = shade (0.0f);
        juce::Rectangle<float> r;
        juce::ColourGradient grad;
        switch (from)
        {
            case From::above: r = floor.withHeight (reach);                                   grad = { dark, 0.0f, r.getY(), none, 0.0f, r.getBottom(), false }; break;
            case From::below: r = floor.withTop (floor.getBottom() - reach);                  grad = { dark, 0.0f, r.getBottom(), none, 0.0f, r.getY(), false }; break;
            case From::left:  r = floor.withWidth (reach);                                    grad = { dark, r.getX(), 0.0f, none, r.getRight(), 0.0f, false }; break;
            case From::right: r = floor.withLeft (floor.getRight() - reach);                  grad = { dark, r.getRight(), 0.0f, none, r.getX(), 0.0f, false }; break;
        }
        g.setGradientFill (grad);
        g.fillRect (r);
    }

    /** Light given off by something that is on (keep `reach` pixels free around it). */
    inline void glow (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour colour, float reach = 2.0f)
    {
        if (! on()) return;
        const int layers = juce::jlimit (1, 4, juce::roundToInt (reach));
        for (int i = layers; i >= 1; --i)
        {
            const float e = (float) i * reach / (float) layers;
            g.setColour (colour.withAlpha (0.20f * amount() * (float) (layers - i + 1) / (float) layers));
            g.fillRoundedRectangle (r.expanded (e), radius + e);
        }
    }

    //==============================================================================
    /** A fader's slot. */
    inline void slot (juce::Graphics& g, float cx, float y, float h, float width = 5.0f)
    {
        well (g, { cx - width * 0.5f, y, width, h }, width * 0.5f, colours::bg.interpolatedWith (juce::Colours::black, colours::lightTheme ? 0.10f : 0.35f));
    }

    /** A fader cap: a block with a finger dip across it and an index line, standing tallest. */
    inline void faderCap (juce::Graphics& g, juce::Rectangle<float> cap, juce::Colour base = capColour())
    {
        const float radius = 2.5f;
        if (! on())
        {
            g.setColour (base); g.fillRoundedRectangle (cap, radius);
            g.setColour (capMark()); g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 8.0f, 1.5f));
            return;
        }
        contactShadow (g, cap.reduced (1.0f, 0.0f), radius, 4.0f);
        juce::ColourGradient face (turn (base, 2.2f), 0.0f, cap.getY(), turn (base, -1.4f), 0.0f, cap.getBottom(), false);
        face.addColour (0.10, turn (base, 0.9f));
        face.addColour (0.46, turn (base, -1.1f));       // the dip: its upper slope turns away from the light
        face.addColour (0.54, turn (base, 1.3f));        // its lower slope faces it
        face.addColour (0.90, turn (base, -0.3f));
        g.setGradientFill (face);
        g.fillRoundedRectangle (cap, radius);
        g.setColour (shade (0.9f));
        g.fillRect (cap.getX() + 2.5f, cap.getCentreY() - 1.5f, cap.getWidth() - 5.0f, 1.0f);
        g.setColour (capMark());
        g.fillRect (cap.getX() + 2.5f, cap.getCentreY() - 0.5f, cap.getWidth() - 5.0f, 1.5f);
        g.setColour (shade (0.55f));
        g.drawRoundedRectangle (cap.reduced (0.5f), radius, 1.0f);
        g.setColour (lit (1.4f));
        g.fillRect (cap.getX() + 2.5f, cap.getY() + 0.5f, cap.getWidth() - 5.0f, 1.0f);
    }

    /** A knob's cap: a turned disc, a dished face, one engraved line. Angle 0 points up. */
    inline void knob (juce::Graphics& g, juce::Point<float> c, float radius, float angle)
    {
        const auto base = capColour();
        const auto disc = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c);
        if (on())
        {
            for (int i = 3; i >= 1; --i)
            {
                g.setColour (shade (0.26f));
                g.fillEllipse (disc.translated (0.0f, (float) i * 1.0f).expanded ((float) i * 0.25f));
            }
            g.setGradientFill (juce::ColourGradient (turn (base, 2.0f), c.x, disc.getY(), turn (base, -1.5f), c.x, disc.getBottom(), false));
            g.fillEllipse (disc);
            // the dished face: shaded under its upper rim, lit towards its lower one
            const auto face = disc.reduced (radius * 0.24f);
            g.setGradientFill (juce::ColourGradient (turn (base, -0.9f), c.x, face.getY(), turn (base, 0.9f), c.x, face.getBottom(), false));
            g.fillEllipse (face);
            g.setColour (shade (0.6f));
            g.drawEllipse (disc.reduced (0.5f), 1.0f);
            juce::Path rim;
            rim.addCentredArc (c.x, c.y, radius - 1.3f, radius - 1.3f, 0.0f, -1.05f, 1.05f, true);
            g.setColour (lit (1.5f));
            g.strokePath (rim, juce::PathStrokeType (1.0f));
        }
        else
        {
            g.setColour (base);
            g.fillEllipse (disc);
        }
        const float s = std::sin (angle), k = std::cos (angle);
        g.setColour (capMark());
        g.drawLine (c.x + s * radius * 0.28f, c.y - k * radius * 0.28f, c.x + s * radius * 0.88f, c.y - k * radius * 0.88f, 1.7f);
    }

    /** Build 63: a lamp part-way between off and on (0 to 1): an incandescent lamp's afterglow as it fades. */
    inline void lampGlowing (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour colour, float level)
    {
        level = juce::jlimit (0.0f, 1.0f, level);
        const auto off = colours::bg.interpolatedWith (juce::Colours::black, colours::lightTheme ? 0.12f : 0.3f);
        if (level > 0.0f) glow (g, r, r.getHeight() * 0.5f, colour.withMultipliedAlpha (level), 2.0f * level);
        g.setColour (off.interpolatedWith (colour, level));
        g.fillRoundedRectangle (r, juce::jmin (r.getWidth(), r.getHeight()) * 0.5f);
        if (level > 0.0f && on()) { g.setColour (juce::Colours::white.withAlpha (0.35f * level)); g.fillRoundedRectangle (r.reduced (r.getWidth() * 0.25f, r.getHeight() * 0.25f), juce::jmin (r.getWidth(), r.getHeight()) * 0.25f); }
    }

    /** A small lamp: dark when off, giving light when on. */
    inline void lamp (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour colour, bool lit_)
    {
        if (lit_) glow (g, r, r.getHeight() * 0.5f, colour, 2.0f);
        g.setColour (lit_ ? colour : colours::bg.interpolatedWith (juce::Colours::black, colours::lightTheme ? 0.12f : 0.3f));
        g.fillRoundedRectangle (r, juce::jmin (r.getWidth(), r.getHeight()) * 0.5f);
        if (lit_ && on()) { g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillRoundedRectangle (r.reduced (r.getWidth() * 0.25f, r.getHeight() * 0.25f).translated (0.0f, -r.getHeight() * 0.08f), r.getHeight() * 0.25f); }
    }
}

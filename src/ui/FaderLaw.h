// Included by Theme.h, after Relief.h. Include Theme.h, not this file.

/*  The Tonkori fader (Classic Console brief, 5.3).

    What the study found (docs/FADER-STUDY.md): console faders travel 100 mm or a little more, and longer travel
    is finer control; unity sits about three quarters of the way up, and the law is logarithmic so that the
    region around unity, where a mix is ridden, is the finest; digital desks calibrate at -inf, -20, 0 and +10 dB;
    a cap has a recessed top for the finger and one high-contrast index line; a fader's job is told by the colour
    of its cap (a VCA master's cap is red on several desks) and by a scribble strip under it.

    The law here: 0 dB at 75 % of the travel; +6 dB (the engine's ceiling) at the top; then 10 dB steps that
    shorten as the level falls (20 %, 15 %, 11 %, 9 % of the travel), -60 dB at 9 % and -inf at the bottom.
    Piecewise linear in dB between those points, as a printed console scale is. Around unity one percent of
    travel is half a dB; at -50 dB it is nearly two. */

namespace tonkori::ui::faderlaw
{
    constexpr double minusInf = -96.0;                 // the strip's floor; shown as -inf

    struct Knot { double position, db; };
    inline const std::array<Knot, 8>& knots()
    {
        static const std::array<Knot, 8> k { { { 0.0, minusInf }, { 0.09, -60.0 }, { 0.20, -40.0 }, { 0.29, -30.0 },
                                               { 0.40, -20.0 }, { 0.55, -10.0 }, { 0.75, 0.0 }, { 1.0, 6.0 } } };
        return k;
    }

    /** dB for a position on the travel (0 bottom, 1 top). */
    inline double toDb (double position)
    {
        const auto& k = knots();
        position = juce::jlimit (0.0, 1.0, position);
        for (size_t i = 1; i < k.size(); ++i)
            if (position <= k[i].position)
                return juce::jmap (position, k[i - 1].position, k[i].position, k[i - 1].db, k[i].db);
        return k.back().db;
    }

    /** The position on the travel for a level in dB. */
    inline double toPosition (double db)
    {
        const auto& k = knots();
        db = juce::jlimit (minusInf, k.back().db, db);
        for (size_t i = 1; i < k.size(); ++i)
            if (db <= k[i].db)
                return juce::jmap (db, k[i - 1].db, k[i].db, k[i - 1].position, k[i].position);
        return 1.0;
    }

    /** For a juce::Slider (setNormalisableRange): the law, and steps of a tenth of a dB (a whole dB below -60). */
    inline juce::NormalisableRange<double> range()
    {
        return { minusInf, knots().back().db,
                 [] (double, double, double p) { return toDb (p); },
                 [] (double, double, double db) { return toPosition (db); },
                 [] (double, double, double db)
                 {
                     if (db <= minusInf + 0.5) return minusInf;
                     return db < -60.0 ? std::round (db) : std::round (db * 10.0) / 10.0;
                 } };
    }

    /** What a fader is for, told by the colour of its cap: a channel, a bus (a subgroup), the master. */
    enum class Role { channel, bus, master };
    inline Role roleOf (const juce::Component& c)
    {
        const auto r = c.getProperties()["tkFader"].toString();
        return r == "master" ? Role::master : r == "bus" ? Role::bus : Role::channel;
    }
    inline bool isTonkoriFader (const juce::Component& c) { return c.getProperties().contains ("tkFader"); }

    inline juce::Colour capFor (Role r)
    {
        const auto base = relief::capColour();
        if (r == Role::bus)    return base.interpolatedWith (colours::warn, colours::lightTheme ? 0.55f : 0.50f);
        if (r == Role::master) return base.interpolatedWith (colours::record, colours::lightTheme ? 0.55f : 0.50f);
        return base;
    }

    /** The cap's size for a fader of this width: a little taller than wide, as the finger lies along the travel. */
    inline float capWidth (float faderWidth)  { return juce::jmin (30.0f, faderWidth - 4.0f); }
    inline float capHeight (float faderWidth) { return juce::jlimit (24.0f, 36.0f, std::round (capWidth (faderWidth) * 1.18f)); }

    /** The whole fader: the slot (with unity lit in it, as a detent), the cap, and the reading line that carries
        the cap's index out to the scale printed on its left. pos is the cap's centre; unityY the slot's 0 dB. */
    inline void draw (juce::Graphics& g, juce::Rectangle<float> area, float pos, float unityY, Role role, bool held)
    {
        const float cx = std::round (area.getCentreX()) + 0.5f;
        const float capW = capWidth (area.getWidth()), capH = capHeight (area.getWidth());
        const auto cap = juce::Rectangle<float> (cx - capW * 0.5f, pos - capH * 0.5f, capW, capH);
        const auto base = capFor (role);
        if (relief::on())
        {
            relief::slot (g, cx, area.getY() - capH * 0.5f + 3.0f, area.getHeight() + capH - 6.0f);
            g.setColour (relief::lit (1.6f));
            g.fillRect (cx - 6.0f, std::round (unityY) - 0.5f, 12.0f, 1.0f);               // unity, lit across the slot
            g.setColour (colours::text.withAlpha (held ? 0.85f : 0.45f));
            g.fillRect (area.getX(), std::round (pos) - 0.5f, cap.getX() - area.getX() - 1.0f, 1.0f);     // the reading line
            relief::faderCap (g, cap, base);
            return;
        }
        g.setColour (colours::bg);
        g.fillRoundedRectangle (cx - 2.5f, area.getY(), 5.0f, area.getHeight(), 2.5f);
        g.setColour (colours::line);
        g.drawRoundedRectangle (cx - 2.5f, area.getY(), 5.0f, area.getHeight(), 2.5f, 1.0f);
        g.setColour (colours::text.withAlpha (0.6f));
        g.fillRect (cx - 6.0f, std::round (unityY) - 0.5f, 12.0f, 1.0f);
        g.setColour (colours::text.withAlpha (held ? 0.85f : 0.45f));
        g.fillRect (area.getX(), std::round (pos) - 0.5f, cap.getX() - area.getX() - 1.0f, 1.0f);
        g.setColour (role == Role::channel ? colours::panelHi.brighter (0.25f) : base);
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (colours::text);
        g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 8.0f, 1.5f));
    }
}

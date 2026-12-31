#pragma once

#include <JuceHeader.h>
#include <optional>

namespace te = tracktion;

/*  Session timecode: a frame rate (drop-frame counted properly) and a start (the timecode at
    session time 0, e.g. 01:00:00:00 for picture), stored in the session. Used by every time
    display and entry, AAF/OMF exchange and timecode sync (MTC, LTC, MMC).

    Frame counts are real frames since 00:00:00:00. Drop-frame rates skip frame labels 00 and 01
    (00-03 at 59.94) at the start of every minute except every tenth: the label, not the count. */

namespace tonkori::tc
{
    struct Rate
    {
        const char* name;
        int nominal;            // frames per labelled second (30 for 29.97)
        bool drop;
        int num, den;           // real rate as a fraction (30000/1001)
        double fps() const noexcept { return (double) num / (double) den; }
        int dropPerMinute() const noexcept { return drop ? nominal / 15 : 0; }     // 2 at 30, 4 at 60, 8 at 120
    };

    // Sessions store the rate by name (Rate::name), so this list can grow.
    enum Index { r23976 = 0, r24, r25, r2997ndf, r2997df, r30, r30df, r47952, r48, r50, r5994ndf, r5994df, r60, r60df,
                 r100, r11988ndf, r11988df, r120, r120df, numRates };

    inline const Rate& rate (int i)
    {
        static const Rate table[numRates] {
            { "23.976",       24, false, 24000,  1001 },
            { "24",           24, false, 24,     1 },
            { "25",           25, false, 25,     1 },
            { "29.97",        30, false, 30000,  1001 },
            { "29.97 drop",   30, true,  30000,  1001 },
            { "30",           30, false, 30,     1 },
            { "30 drop",      30, true,  30,     1 },
            { "47.952",       48, false, 48000,  1001 },
            { "48",           48, false, 48,     1 },
            { "50",           50, false, 50,     1 },
            { "59.94",        60, false, 60000,  1001 },
            { "59.94 drop",   60, true,  60000,  1001 },
            { "60",           60, false, 60,     1 },
            { "60 drop",      60, true,  60,     1 },
            { "100",         100, false, 100,    1 },
            { "119.88",      120, false, 120000, 1001 },
            { "119.88 drop", 120, true,  120000, 1001 },
            { "120",         120, false, 120,    1 },
            { "120 drop",    120, true,  120,    1 },
        };
        return table[juce::jlimit (0, (int) numRates - 1, i)];
    }

    inline int indexOfName (const juce::String& name, int fallback)
    {
        for (int i = 0; i < numRates; ++i) if (name == rate (i).name) return i;
        return fallback;
    }

    inline juce::StringArray rateNames()
    {
        juce::StringArray a;
        for (int i = 0; i < numRates; ++i) a.add (juce::String (rate (i).name) + " fps");
        return a;
    }

    /** The rate closest to a real frame rate (e.g. an AAF edit rate of 30000/1001), drop-frame as
        asked where that rate has a drop-frame form. */
    inline int closestRate (double fps, bool drop)
    {
        int best = r25;
        double bestErr = 1e9;
        for (int i = 0; i < numRates; ++i)
        {
            const auto& r = rate (i);
            const double err = std::abs (r.fps() - fps) + (r.drop != drop ? 1.0e-3 : 0.0);
            if (err < bestErr) { bestErr = err; best = i; }
        }
        return best;
    }

    //==============================================================================
    struct Fields { int h = 0, m = 0, s = 0, f = 0; bool negative = false; };

    /** Real frame count -> labelled fields. */
    inline Fields fieldsFromFrames (juce::int64 frames, const Rate& r)
    {
        Fields x;
        if (frames < 0) { x.negative = true; frames = -frames; }
        if (r.drop)
        {
            const juce::int64 d = r.dropPerMinute();
            const juce::int64 per10 = r.nominal * 600 - d * 9, perMin = (juce::int64) r.nominal * 60 - d;
            const juce::int64 tens = frames / per10, rem = frames % per10;
            frames += d * 9 * tens + (rem > d ? d * ((rem - d) / perMin) : 0);
        }
        x.f = (int) (frames % r.nominal);
        x.s = (int) ((frames / r.nominal) % 60);
        x.m = (int) ((frames / ((juce::int64) r.nominal * 60)) % 60);
        x.h = (int) (frames / ((juce::int64) r.nominal * 3600));
        return x;
    }

    /** Labelled fields -> real frame count. */
    inline juce::int64 framesFromFields (const Fields& x, const Rate& r)
    {
        const juce::int64 minutes = (juce::int64) x.h * 60 + x.m;
        juce::int64 frames = (((juce::int64) x.h * 3600 + (juce::int64) x.m * 60 + x.s) * r.nominal) + x.f;
        if (r.drop) frames -= r.dropPerMinute() * (minutes - minutes / 10);
        return x.negative ? -frames : frames;
    }

    inline juce::int64 framesFromSeconds (double seconds, const Rate& r)
    {
        return (juce::int64) std::floor (seconds * r.num / r.den + 1e-7);
    }

    inline double secondsFromFrames (juce::int64 frames, const Rate& r)
    {
        return (double) frames * r.den / r.num;
    }

    /** "01:00:00:00", or "01:00:00;00" for drop-frame (the SMPTE convention). */
    inline juce::String toString (juce::int64 frames, const Rate& r)
    {
        const auto x = fieldsFromFrames (frames, r);
        return juce::String (x.negative ? "-" : "")
             + juce::String::formatted ("%02d:%02d:%02d", x.h, x.m, x.s) + (r.drop ? ";" : ":")
             + juce::String (x.f).paddedLeft ('0', 2);
    }

    /** "01:00:00:00", "1:00:00;00", "01000000", "10:00" (mm:ss), with or without leading fields. */
    inline std::optional<juce::int64> parse (juce::String text, const Rate& r)
    {
        text = text.trim();
        const bool negative = text.startsWithChar ('-');
        if (negative) text = text.substring (1);
        juce::StringArray parts;
        if (text.containsAnyOf (":;."))
            parts = juce::StringArray::fromTokens (text, ":;.", "");
        else if (text.containsOnly ("0123456789") && text.length() > 0)
        {
            text = text.paddedLeft ('0', ((text.length() + 1) / 2) * 2);
            for (int i = 0; i < text.length(); i += 2) parts.add (text.substring (i, i + 2));
        }
        parts.removeEmptyStrings();
        if (parts.isEmpty() || parts.size() > 4) return std::nullopt;
        for (auto& p : parts) if (! p.containsOnly ("0123456789")) return std::nullopt;
        while (parts.size() < 4) parts.insert (0, "0");
        Fields x { parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue(), parts[3].getIntValue(), negative };
        if (x.m > 59 || x.s > 59 || x.f >= r.nominal) return std::nullopt;
        if (r.drop && x.s == 0 && x.m % 10 != 0 && x.f < r.dropPerMinute()) x.f = r.dropPerMinute();   // a dropped label: the next one
        return framesFromFields (x, r);
    }

    //==============================================================================
    // The session's timecode (stored in the session file)
    namespace ids
    {
        inline const juce::Identifier rate { "tkTcRate" }, start { "tkTcStart" };
    }

    /** Rate for sessions that don't have one yet (Settings). */
    inline int defaultRate (juce::PropertiesFile* props)
    {
        return props != nullptr ? indexOfName (props->getValue ("tkTcRateDefault", rate (r30).name), r30) : r30;
    }

    inline int rateIndex (const te::Edit& e, juce::PropertiesFile* props = nullptr)
    {
        if (e.state.hasProperty (ids::rate)) return indexOfName (e.state[ids::rate].toString(), defaultRate (props));
        return defaultRate (props);
    }

    inline const Rate& rateOf (const te::Edit& e, juce::PropertiesFile* props = nullptr) { return rate (rateIndex (e, props)); }

    /** The timecode at session time 0, in seconds (01:00:00:00 = 3600 s at non-drop rates). */
    inline double startSeconds (const te::Edit& e) { return (double) e.state.getProperty (ids::start, 0.0); }

    inline void setRate (te::Edit& e, int index, juce::UndoManager* um)  { e.state.setProperty (ids::rate, juce::String (rate (index).name), um); }
    inline void setStart (te::Edit& e, double seconds, juce::UndoManager* um) { e.state.setProperty (ids::start, seconds, um); }

    /** Session time -> the label's fields. */
    inline Fields fieldsAt (const te::Edit& e, te::TimePosition t, juce::PropertiesFile* props = nullptr)
    {
        const auto& r = rateOf (e, props);
        return fieldsFromFrames (framesFromSeconds (t.inSeconds() + startSeconds (e), r), r);
    }

    /** Session time -> timecode label. */
    inline juce::String format (const te::Edit& e, te::TimePosition t, juce::PropertiesFile* props = nullptr)
    {
        const auto& r = rateOf (e, props);
        return toString (framesFromSeconds (t.inSeconds() + startSeconds (e), r), r);
    }

    /** Timecode label -> session time (none if it can't be read). */
    inline std::optional<te::TimePosition> parseToSession (const te::Edit& e, const juce::String& text, juce::PropertiesFile* props = nullptr)
    {
        const auto& r = rateOf (e, props);
        if (auto f = parse (text, r))
            return te::TimePosition::fromSeconds (secondsFromFrames (*f, r) - startSeconds (e));
        return std::nullopt;
    }
}

#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

/*  Numbers for people to read.

    juce::String (x, 0) does not mean "no decimals": with 0 the class writes as many digits as it has (up to six), so
    a drum read "83.3333 Hz" and a meter's ring "-14.4166 dB". Use these instead (self-test group 207 looks for the old
    form in the source). */
namespace tonkori::numbers
{
    /** The nearest whole number: 83.3333 is "83". */
    inline juce::String whole (double v)
    {
        if (! std::isfinite (v)) return juce::String (v);
        return juce::String ((juce::int64) std::llround (v));
    }

    /** So many decimals, and with 0 none ("440.12" with 0 is "440"): for a number of decimals that is worked out. */
    inline juce::String fixed (double v, int decimals)   { return decimals <= 0 ? whole (v) : juce::String (v, decimals); }

    /** At most so many decimals, none that say nothing: 33.30 is "33.3", 40.0 is "40". */
    inline juce::String upTo (double v, int decimals)
    {
        if (decimals <= 0 || ! std::isfinite (v)) return whole (v);
        auto s = juce::String (v, decimals);
        if (s.containsChar ('.')) s = s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        return s == "-0" ? juce::String ("0") : s;
    }

    /** A text whose first number runs on past three decimals, with that number rounded to three: "0.707107" is "0.707". */
    inline juce::String tidy (const juce::String& text)
    {
        const int dot = text.indexOfChar ('.');
        if (dot < 0) return text;
        int from = dot, to = dot + 1;
        while (from > 0 && (juce::CharacterFunctions::isDigit (text[from - 1]) || text[from - 1] == '-')) --from;
        while (to < text.length() && juce::CharacterFunctions::isDigit (text[to])) ++to;
        if (to - dot <= 4) return text;
        return text.substring (0, from) + upTo (text.substring (from, to).getDoubleValue(), 3) + text.substring (to);
    }
}

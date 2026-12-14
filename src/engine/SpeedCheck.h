#pragma once

#include <JuceHeader.h>
#include <functional>
#include <map>

/*  The slower-release check (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.4).

    Test first: this stub compares nothing; group 202 says what it must do. */

namespace tonkori::speed
{
    struct Baseline
    {
        juce::String platform, build;
        std::map<juce::String, double> figures;          // each piece of work as a ratio to the reference work
    };

    struct Verdict
    {
        enum class Kind { same, slower, faster, added, gone };
        juce::String name;
        double now = 0, then = 0, change = 0;            // change: now / then - 1
        Kind kind = Kind::same;
    };

    inline std::vector<double> quickest (int rounds, int ways, const std::function<double (int way, int round)>& timeOnce)
    {
        std::vector<double> best ((size_t) ways, 0.0);
        for (int w = 0; w < ways; ++w) best[(size_t) w] = timeOnce (w, 0);
        juce::ignoreUnused (rounds);
        return best;
    }

    inline std::vector<Verdict> compare (const std::map<juce::String, double>&, const Baseline&, double = 0.15) { return {}; }
    inline bool anySlower (const std::vector<Verdict>&) { return false; }
    inline juce::String describe (const std::vector<Verdict>&) { return {}; }

    inline juce::String platform() { return {}; }
    inline Baseline readBaseline (const juce::File&) { return {}; }
    inline bool writeBaseline (const juce::File&, const Baseline&) { return false; }
    inline double reference() { return 0.0; }
}

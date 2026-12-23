#pragma once

#include "Gate.h"

/*  Downloads, all of them: Tonkori LLM's models, the speech model, the stem model. Through the gate; resumed after an
    interruption; kept only if the file is the expected one.

    A file comes in under another name (its own and ".part"). Stopped, or cut off, the part stays, and the next time goes on
    from its last byte. The whole file is read back and checked before it takes its name: a wrong one is thrown away. */

namespace tonkori::net
{
    struct Wanted
    {
        What what = What::llmModel;
        juce::StringArray addresses;                             // tried in order
        juce::File to;
        juce::int64 bytes = 0;                                   // 0: not known beforehand
        juce::String sha256;                                     // or, for what is published another way:
        std::function<juce::String (const juce::File&)> check;   // empty when the file is right, else what is wrong
        int retryMs = 1000;                                      // before going on after the line was cut; doubled each time nothing came
    };
    struct Progress
    {
        juce::int64 done = 0, total = 0;                         // total 0: not known
        double secondsLeft = -1.0;                               // below 0: not known yet
        bool checking = false;                                   // all here; read back and checked
        juce::String from;                                       // where it comes from
    };

    inline juce::File partOf (const juce::File& to) { return to.getSiblingFile (to.getFileName() + ".part"); }

    /** Empty when the file is in place; "cancelled" when `step` returned false; else what went wrong, for each address. */
    juce::String fetch (const Wanted&, const std::function<bool (const Progress&)>& step);

    /** "3 min", "1 h 20 min", "40 s"; empty when not known. */
    juce::String timeWords (double seconds);
}

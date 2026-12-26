#pragma once

#include <JuceHeader.h>
#include <optional>

/*  Where Play and Record start, one rule for both (Build 71: "Recording should start where the cursor is and not always
    restart from the beginning"; and the owner, 23 Dec: Play starts where the cursor is, with Loop on or off).
    MainComponent asks this; group 195 holds the engine to Record's part of it, group 228 to the loop's.

    The cursor is the insert marker: a click on the ruler, on an empty lane or inside a clip puts it there, a click on a
    clip's bar puts it at the clip's start, a time selection at its own.

        Play    from the cursor, less the pre-roll when that is on
        Record  the same; a count-in plays before it, the click alone, and records nothing
        Loop    shapes the pass and never moves the start: from before the loop it is rolled into, from inside it goes
                round, from after it it is passed by. A take begins at the cursor too: its first pass runs to the loop's
                end, each later one is the loop, each kept
        Punch   only the loop range is written. From before the range playing starts at the cursor (that is the lead-in);
                from inside it or after it, at its start less the pre-roll. It stops after the post-roll when that is on
        both    only the loop range is written, pass after pass
*/
namespace tonkori::recordstart
{
    namespace te = tracktion;

    struct Options
    {
        bool punch = false, loop = false;
        bool preRollOn = false;      double preRollSeconds = 0.0;
        bool postRollOn = false;     double postRollSeconds = 0.0;
    };

    struct Plan
    {
        te::TimePosition from;                    // where the transport is put before Record
        std::optional<te::TimePosition> stopAt;   // where Record stops by itself (Punch with post-roll)
        te::TimePosition takeBegins;              // where the take will begin
        bool loopTooShort = false;                // a take cannot go round a loop under two seconds (the engine refuses it)
    };

    inline te::TimePosition lessPreRoll (te::TimePosition t, const Options& o)
    {
        return o.preRollOn ? juce::jmax (te::TimePosition(), t - te::TimeDuration::fromSeconds (o.preRollSeconds)) : t;
    }

    inline Plan plan (te::TimeRange loopRange, te::TimePosition cursor, const Options& o)
    {
        Plan p;
        if (o.punch)
        {
            p.from = cursor < loopRange.getStart() ? cursor : lessPreRoll (loopRange.getStart(), o);
            p.takeBegins = loopRange.getStart();
            if (o.postRollOn && ! o.loop) p.stopAt = loopRange.getEnd() + te::TimeDuration::fromSeconds (o.postRollSeconds);
        }
        else p.from = p.takeBegins = lessPreRoll (cursor, o);
        p.loopTooShort = o.loop && p.from < loopRange.getEnd() && loopRange.getLength() < te::TimeDuration::fromSeconds (2.0);
        return p;
    }
}

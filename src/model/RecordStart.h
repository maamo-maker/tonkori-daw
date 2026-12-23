#pragma once

#include <JuceHeader.h>
#include <optional>

/*  Where Record starts when the transport is stopped (Build 71; the owner, 20 Dec: "Recording should start where the
    cursor is and not always restart from the beginning"). MainComponent::toggleRecord asks this, and group 195 holds
    the engine to it.

    The cursor is the insert marker (a click on the ruler, on an empty lane or on a clip puts it there). Record starts
    at the cursor, less the pre-roll when that is on; a count-in plays before it and records nothing. Two modes start
    by their own rule:
        Punch   records only inside the loop range: from its start (less the pre-roll), stopping after the post-roll
        Loop    the engine records whole passes of the loop, from its start; the window says so when the cursor is
                elsewhere. Starting a loop recording from the cursor is the transport study's (Build 72).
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
        bool loopMovesIt = false;                 // the loop's rule puts the take somewhere else than the cursor
    };

    inline Plan plan (te::TimeRange loopRange, te::TimePosition cursor, const Options& o)
    {
        Plan p { cursor, std::nullopt, cursor, false };
        if (o.punch)
        {
            p.from = loopRange.getStart();
            p.takeBegins = loopRange.getStart();
            if (o.postRollOn) p.stopAt = loopRange.getEnd() + te::TimeDuration::fromSeconds (o.postRollSeconds);
        }
        else if (o.loop)
        {
            p.takeBegins = loopRange.getStart();
            p.loopMovesIt = cursor != loopRange.getStart();
        }
        if (o.preRollOn) p.from = juce::jmax (te::TimePosition(), p.from - te::TimeDuration::fromSeconds (o.preRollSeconds));
        if (o.preRollOn && ! o.punch && ! o.loop) p.takeBegins = p.from;
        return p;
    }
}

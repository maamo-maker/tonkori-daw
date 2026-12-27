#pragma once

#include "ViewState.h"
#include "GridPull.h"

namespace tonkori::ui
{
    /** The pull of the arrangement's grid on what is dragged there (GridPull.h, in the session's time). */
    class Magnet
    {
    public:
        struct Pull { te::TimePosition shown, lands; };

        void begin (const ViewState& vs, te::TimePosition at)
        {
            pull.end();
            line.reset();
            if (vs.isSnapping()) pull.begin (vs.edit.tempoSequence.toBeats (at).inBeats(), vs.gridBeats (at).inBeats());
        }

        Pull to (const ViewState& vs, te::TimePosition raw)
        {
            raw = juce::jmax (te::TimePosition(), raw);
            if (! vs.isSnapping()) { end(); return { raw, raw }; }
            auto& ts = vs.edit.tempoSequence;
            auto time = [&ts] (double beat) { return juce::jmax (te::TimePosition(), ts.toTime (te::BeatPosition::fromBeats (beat))); };
            const double beat = ts.toBeats (raw).inBeats(), g = vs.gridBeats (raw).inBeats();
            const auto p = pull.to (beat, g, std::abs (vs.durationToWidth (time (beat + g) - time (beat))));
            line = time (p.lands);
            return { time (p.shown), *line };
        }

        void end() { pull.end(); line.reset(); }
        int taken() const { return pull.taken; }

        std::optional<te::TimePosition> line;        // the line it is on, to be lit

        /** What the grid is set to, as it shows by the pointer. */
        static juce::String name (const ViewState& vs)
        {
            if (! vs.isSnapping()) return "Free";
            return juce::String (gridDivisions()[(size_t) juce::jlimit (0, (int) gridDivisions().size() - 1, vs.gridIndex)].name) + (vs.triplet ? " T" : "");
        }

    private:
        GridPull pull;
    };
}

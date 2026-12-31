#pragma once
#include "notes/NotesCore.h"

/*  A MIDI clip as the guide of what was sung: each note goes to the note of the guide that it is, by when it sounds and by how high it is.
    A singer an octave under what is written stays in that octave. */
namespace tonkori::notes
{
    struct GuideNote { double from = 0, to = 0; double pitch = 60; };                        // in the session's time

    /** For each note (when it sounds, and its pitch), which of the guide's it is; -1: none is near. */
    inline std::vector<int> guidedBy (const std::vector<GuideNote>& sung, const std::vector<GuideNote>& guide, double& octaves)
    {
        octaves = 0;
        std::vector<int> of (sung.size(), -1);
        const auto choose = [&] (bool byPitch)
        {
            for (size_t i = 0; i < sung.size(); ++i)
            {
                const auto& n = sung[i];
                double best = -1.0e9;
                of[i] = -1;
                for (size_t k = 0; k < guide.size(); ++k)
                {
                    const auto& g = guide[k];
                    const double both = juce::jmin (n.to, g.to) - juce::jmax (n.from, g.from);
                    if (both < -0.15) continue;                                              // (sung a little beside it)
                    const double share = both / juce::jmax (0.02, juce::jmin (n.to - n.from, g.to - g.from)), begins = std::abs (n.from - g.from);
                    const double worth = juce::jlimit (-1.0, 1.0, share) - 0.5 * juce::jmin (1.0, begins) - (byPitch ? 0.12 * juce::jmin (12.0, std::abs (n.pitch - g.pitch - octaves)) : 0.0);
                    if (worth > best) { best = worth; of[i] = (int) k; }
                }
            }
        };
        choose (false);
        std::vector<double> off;
        for (size_t i = 0; i < sung.size(); ++i) if (of[i] >= 0) off.push_back (sung[i].pitch - guide[(size_t) of[i]].pitch);
        if (off.empty()) return of;
        std::nth_element (off.begin(), off.begin() + (long) off.size() / 2, off.end());
        octaves = 12.0 * std::round (off[off.size() / 2] / 12.0);
        choose (true);
        return of;
    }

    /** When each note sounds, laid on its note of the guide. Several that are one note of it share its time as they shared their own. */
    inline std::vector<std::pair<double, double>> timedBy (const std::vector<GuideNote>& sung, const std::vector<GuideNote>& guide, const std::vector<int>& of)
    {
        std::vector<std::pair<double, double>> to;
        for (auto& n : sung) to.push_back ({ n.from, n.to });
        for (int k = 0; k < (int) guide.size(); ++k)
        {
            double from = 1.0e12, until = -1.0e12;
            for (size_t i = 0; i < sung.size(); ++i) if (of[i] == k) { from = juce::jmin (from, sung[i].from); until = juce::jmax (until, sung[i].to); }
            if (until <= from) continue;
            const auto& g = guide[(size_t) k];
            const auto map = [&] (double t) { return g.from + (t - from) / (until - from) * (g.to - g.from); };
            for (size_t i = 0; i < sung.size(); ++i) if (of[i] == k) to[i] = { map (sung[i].from), map (sung[i].to) };
        }
        return to;
    }
}

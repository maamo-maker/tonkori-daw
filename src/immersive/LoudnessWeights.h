#pragma once

#include <JuceHeader.h>
#include <vector>
#include "Layouts.h"

/*  Tonkori Immersive, phase 8 (Build 55): loudness on any speaker layout. docs/DESIGN-IMMERSIVE.md.

    ITU-R BS.1770-5's channel weights for advanced sound systems, from each channel's position:
      - 1.41 (+1.5 dB) when the azimuth is from 60 to 120 degrees, either side, and the elevation is below 30 degrees;
      - 1.0 everywhere else: the front, the rear (beyond 120 degrees), and every height at 30 degrees or more;
      - 0 for LFE channels, which are left out.
    For 5.1 this is BS.1770's original table (L R C 1.0, LFE out, Ls Rs at 110 degrees 1.41). With no layout given,
    the channel count picks the preset of that size (2, 6, 8, 10, 12, 14, 16 or 24 channels); any other count is
    weighed 1.0 throughout, as before. The loudness core measures up to 24 channels (22.2). */

namespace tonkori::immersive
{
    inline double loudnessWeight (const Speaker& s)
    {
        if (s.lfe) return 0.0;
        const double az = std::abs (s.azimuth), el = std::abs (s.elevation);
        return el < 30.0 && az >= 60.0 && az <= 120.0 ? 1.41 : 1.0;
    }

    inline std::vector<double> loudnessWeights (const Layout& l)
    {
        std::vector<double> w;
        for (auto& s : l.speakers) w.push_back (loudnessWeight (s));
        return w;
    }

    /** The preset of this channel count, or nullptr. */
    inline const Layout* presetForChannels (int n)
    {
        for (auto& l : presets()) if (l.channels() == n) return &l;
        return nullptr;
    }

    inline std::vector<double> loudnessWeightsForChannels (int n)
    {
        if (n <= 0) return {};
        if (auto* l = presetForChannels (n)) return loudnessWeights (*l);
        return std::vector<double> ((size_t) n, 1.0);
    }
}

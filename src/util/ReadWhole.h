#pragma once

#include <JuceHeader.h>

namespace tonkori
{
    /** A whole file into memory, a few seconds at a time so that `progress` can stop it. Empty when stopped or unreadable. */
    inline juce::AudioBuffer<float> readWhole (juce::AudioFormatReader& r, const std::function<bool (double)>& progress)
    {
        if (r.lengthInSamples <= 0 || r.lengthInSamples > std::numeric_limits<int>::max() - 65536) return {};
        juce::AudioBuffer<float> all ((int) r.numChannels, (int) r.lengthInSamples);
        constexpr int piece = 1 << 18;
        for (int at = 0; at < all.getNumSamples(); at += piece)
        {
            if (progress && ! progress ((double) at / all.getNumSamples())) return {};
            r.read (&all, at, juce::jmin (piece, all.getNumSamples() - at), at, true, true);
        }
        return all;
    }
}

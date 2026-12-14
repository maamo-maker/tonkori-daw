#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

// The mixer's strip meters (Build 67). Stub: the API the tests are written against.
namespace tonkori::deskmeter
{
    inline constexpr float fullScale = 8388607.0f / 8388608.0f;

    struct Design { int factor = 1; int tapsPerPhase = 1; };
    inline Design designFor (double) { return {}; }

    class TruePeak
    {
    public:
        using Sample = double;
        static std::vector<double> coefficientsFor (double) { return std::vector<double> (1, 1.0); }
        void prepare (double) {}
        int length() const noexcept { return 1; }
        int factor() const noexcept { return 1; }
        double tick (float x) noexcept { return std::abs ((double) x); }
    };

    struct Reading { int channels = 0; float peak[2] {}; float truePeak[2] {}; double meanSquare[2] {}; bool over[2] {}; };

    inline double rmsDb (double, bool) { return 0.0; }

    class Core
    {
    public:
        static constexpr int maxChannels = 2;
        void prepare (double) {}
        void setTruePeak (bool) noexcept {}
        void setOverSamples (int) noexcept {}
        void process (const juce::AudioBuffer<float>&, int, int) noexcept {}
        Reading take() noexcept { return {}; }
    };

    struct Tap : te::LevelMeasurer::AudioTap
    {
        explicit Tap (Core& c) : core (c) {}
        void tapAudio (const juce::AudioBuffer<float>& b, int start, int n) noexcept override { core.process (b, start, n); }
        Core& core;
    };
}

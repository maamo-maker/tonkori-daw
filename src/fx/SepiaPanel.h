#pragma once
#include "FxUI.h"
#include "SepiaDsp.h"
namespace tonkori::fx::sepia3d
{
    struct Live { std::array<std::atomic<float>, sepia::bands> others {}, own {}, left {}, right {}; std::atomic<float> background { 0 }, hidden { 0 }, ink { 0 }, side { 0 }, peak { 0 }; std::atomic<int> hits { 0 }; std::atomic<bool> key { false }; };
    struct Panel : juce::Component { static constexpr int width = 1120, height = 640; Panel (Processor&, Live&) {} };
}

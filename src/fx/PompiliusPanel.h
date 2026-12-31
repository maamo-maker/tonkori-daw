#pragma once
#include "FxUI.h"
#include "PompiliusDsp.h"
namespace tonkori::fx::pompilius3d
{
    struct Live { std::array<std::atomic<float>, 32> level {}, full {}, there {}; std::atomic<float> squeezed { 1.0f }, hood { 0.0f }, collapse { 0.0f }, grown { 1.0f }, peak { 0.0f }; std::atomic<int> chambers { 0 }, implosions { 0 }; };
    struct Panel : juce::Component { static constexpr int width = 1120, height = 640; Panel (Processor&, Live&) {} };
}

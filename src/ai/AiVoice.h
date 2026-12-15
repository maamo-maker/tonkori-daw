#pragma once

#include "ai/AiCore.h"
#include "speech/Recognizer.h"

/*  Claude by voice (Branch 1, item 9, Phase 4). Stubs: the tests of group 213 come first. */

namespace tonkori::ai::voice
{
    class Listener : public juce::AudioIODeviceCallback
    {
    public:
        explicit Listener (double maxSeconds = 60.0) { juce::ignoreUnused (maxSeconds); }
        void prepare (double) {}
        void setInput (int) {}
        std::vector<float> take() { return {}; }
        double sampleRate() const { return 0.0; }
        float peak() const { return 0.0f; }
        bool isFull() const { return false; }
        bool inputThere() const { return true; }
        double limitSeconds() const { return 0.0; }

        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override {}
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
        void audioDeviceStopped() override {}
    };

    enum class Route { nothing, box, send };
    inline Route routeFor (Mode, const juce::String&) { return Route::nothing; }
    inline juce::String cleanHeard (const juce::String& s) { return s; }

    struct Heard { juce::String text, error; };
    inline Heard hear (const std::vector<float>&, double, const tonkori::speech::Model&, const juce::File&, const juce::String&) { return {}; }
}

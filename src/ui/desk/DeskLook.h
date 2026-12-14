#pragma once

#include "../Theme.h"
#include "../../engine/DeskMeter.h"

// The mixer's look (Build 67). Stub: the API the tests are written against.
namespace tonkori::ui::desk
{
    enum class Role { mute, monitor, cue, record, group, busBand, outputBand };
    inline constexpr int numRoles = 7;
    inline juce::String roleName (Role) { return "mute"; }
    inline juce::StringArray roleKeywords (Role) { return {}; }
    inline juce::Colour hue (Role, const Palette&) { return {}; }
    inline juce::StringArray lintThemeFiles() { return {}; }
    inline juce::Colour stripTile (const Palette&, bool) { return {}; }
    inline std::vector<std::tuple<juce::String, juce::Colour, juce::Colour>> textPairs (const Palette&) { return {}; }

    namespace sizes
    {
        inline constexpr float labelPoints = 0.0f, readoutPoints = 0.0f;
        inline constexpr int foldedBandHeight = 0;
        inline float smallestText() { return 0.0f; }
    }

    struct Pixels
    {
        explicit Pixels (float s) : scale (s) {}
        float scale;
        juce::Rectangle<float> snap (juce::Rectangle<float> r) const { return r; }
        float line (float w) const { return w; }
    };

    enum class StripKind { track, bus, output };
    enum class StripWidth { normal, wide, folded };
    struct StripSpec { StripKind kind = StripKind::track; StripWidth width = StripWidth::normal; bool recordable = false; int sends = 0; bool insertsFolded = false, sendsFolded = false; int faderTravel = 200; };
    struct StripGeometry
    {
        int width = 0, height = 0;
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> parts;
        juce::Rectangle<int> part (const juce::String& n) const { for (auto& p : parts) if (p.first == n) return p.second; return {}; }
    };
    inline StripGeometry layoutStrip (const StripSpec&) { return {}; }
    struct BandSpec { int strips = 0; bool folded = false; int faderTravel = 0; };
    struct BandGeometry { int height = 0, stripWidth = 0; };
    inline BandGeometry layoutBand (const BandSpec&) { return {}; }

    inline float meterFraction (float) { return 0.5f; }
    enum class MeterZone { ink, reference, hot };
    inline MeterZone meterZone (float) { return MeterZone::ink; }

    struct StripModel
    {
        struct Insert { juce::String name; bool enabled = true; };
        struct Send { juce::String name; float db = 0; bool preFader = false; };
        juce::String name, route;
        juce::Colour colour;
        std::vector<Insert> inserts;
        std::vector<Send> sends;
        double faderDb = 0.0;
        bool recordable = false;
    };
    inline void paintStrip (juce::Graphics&, const StripModel&, const StripSpec&, const StripGeometry&, const Palette&) {}
    inline std::vector<juce::Colour> flatColours (const Palette&) { return {}; }

    struct ReadoutPace { static constexpr double numbersPerSecond = 0.0; };
    struct MeterDisplay
    {
        void frame (const tonkori::deskmeter::Reading&, double) {}
        int textUpdates = 0, barUpdates = 0;
        juce::String peakText;
    };

    inline double parseLevel (const juce::String&) { return 0.0; }
    inline double fineDrag (double, int) { return 0.0; }
}

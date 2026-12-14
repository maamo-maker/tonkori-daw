#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

// The session's pan law (Build 67). Stub.
namespace tonkori::panlaw
{
    enum class Law { linear, minus3, minus4point5, minus6 };
    inline Law get (te::Edit&) { return Law::minus3; }
    inline void set (te::Edit&, Law) {}
    inline Law stored (const juce::ValueTree&) { return Law::linear; }
    inline juce::String name (Law) { return {}; }
    struct Keeper { explicit Keeper (te::Edit&) {} };
}

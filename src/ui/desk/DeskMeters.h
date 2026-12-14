#pragma once

#include <JuceHeader.h>
#include "../../engine/DeskMeter.h"

namespace te = tracktion;

// Where the mixer's meters listen (Build 67). Stub.
namespace tonkori::ui::desk
{
    enum class Placement { preFader, postFader };
    inline Placement placementFor (te::Track&) { return Placement::postFader; }
    inline te::VolumeAndPanPlugin* preFaderPlugin (te::Track&) { return nullptr; }
    inline te::VolumeAndPanPlugin* postFaderPlugin (te::Track&) { return nullptr; }
}

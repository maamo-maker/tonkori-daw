#pragma once

#include <JuceHeader.h>
#include "Groups.h"
#include "Takes.h"
#include "ClipGroups.h"

namespace te = tracktion;

/*  Cmd-D, Duplicate, as Ableton Live does it (the owner's ask, 13 Dec).  Stub: written with its tests first. */

namespace tonkori::duplicate
{
    enum class What { none, tracks, time, clips };

    inline What choose (bool, bool, bool, bool) { return What::none; }
    inline juce::Array<te::AudioTrack*> tracks (te::Edit&, juce::Array<te::AudioTrack*>) { return {}; }
    inline juce::Array<te::Clip*> clips (juce::Array<te::Clip*>) { return {}; }
    inline juce::Array<te::Clip*> time (juce::Array<te::Track*>, te::TimeRange) { return {}; }
}

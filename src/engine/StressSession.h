#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  The 128-track stress session (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.3): made by code, so it
    is the same on every Mac, for the benchmark, the slower-release self-test and anyone who wants a big session.

    Test first: this stub makes nothing; group 201 says what it must make. */

namespace tonkori::stress
{
    struct Spec
    {
        int audioTracks = 96, midiTracks = 24, buses = 8, groups = 8;
        int automated = 32;          // audio tracks with fader and pan automation
        int echoes = 16;             // audio tracks with an Echo on them
        double minutes = 10.0, clipSeconds = 20.0, rate = 48000.0;
        int materials = 8;           // generated audio files the audio clips play
    };

    /** What was made, counted from the session. */
    struct Made
    {
        int audio = 0, midi = 0, buses = 0, groups = 0, audioClips = 0, midiClips = 0, notes = 0, inserts = 0, echoes = 0,
            sends = 0, automatedTracks = 0, automationPoints = 0, markers = 0, materials = 0;
        double seconds = 0;
        int channels() const { return audio + midi + buses; }
    };

    /** Counts what a session holds, as the stress session's checks see it. */
    inline Made count (te::Edit&) { return {}; }

    /** Makes the stress session in an empty edit; its audio files go in `folder` (made if missing). */
    inline Made build (te::Edit& edit, const juce::File& folder, const Spec& spec = {})
    {
        juce::ignoreUnused (edit, folder, spec);
        return {};
    }
}

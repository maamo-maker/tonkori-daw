#pragma once

#include <JuceHeader.h>
#include "notes/NotePreview.h"

namespace tonkori::notes
{
    /** The same on the audio device, beside the session (the device mixes both): not through the track's effects. */
    class NotePreview
    {
    public:
        explicit NotePreview (juce::AudioDeviceManager& d) : devices (d) { player.setSource (&note); devices.addAudioCallback (&player); }
        ~NotePreview() { devices.removeAudioCallback (&player); player.setSource (nullptr); }
        HeldNote note;

    private:
        juce::AudioDeviceManager& devices;
        juce::AudioSourcePlayer player;
    };
}

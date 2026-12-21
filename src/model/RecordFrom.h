#pragma once

#include <JuceHeader.h>
#include "Routing.h"
#include "Groups.h"
#include "LinkGroups.h"
#include "SessionFiles.h"

/*  Recording one track into another (the owner, 15 Dec: "in the input drop down on the channel can we have, like in
    Ableton, the possibility of having access to the session tracks in case I want to record one track into another
    track"). Tested in group 192.

    A track's input can be another track of the session, as Ableton's "Audio From", from one of three places:
        Pre FX      as it plays, before its plug-ins
        Post FX     after its plug-ins, before its fader (and before a VCA's gain stage)
        Post Mixer  after its fader, pan and mute
    The engine records a track through the track's own input device (one audio, one MIDI); where that device takes its
    sound is the source track's "tkRecordTap" property, which the engine reads (patches/0027). So the place belongs to
    the source: two tracks that record the same source record it from the same place, and choosing another place for
    one changes it for both (the menu shows the place it is at).

    A MIDI track's input can be another MIDI track's MIDI. An instrument track is offered from Post FX and Post Mixer
    (before its plug-ins there is no sound yet). Buses and groups are sources; VCAs and basic folders pass no sound.
    A track never records a track its own sound reaches (routing::feeds): that would be a loop. */

namespace tonkori::recordfrom
{
    namespace te = tracktion;

    enum class Tap { postMixer = 0, preFx = 1, postFx = 2 };

    /** On the source track: where other tracks record it from (the engine reads it; 0 or none is Post Mixer). */
    inline const juce::Identifier tapProp ("tkRecordTap");

    inline juce::String tapName (Tap t)
    {
        switch (t)
        {
            case Tap::preFx:     return "Pre FX";
            case Tap::postFx:    return "Post FX";
            case Tap::postMixer: break;
        }
        return "Post Mixer";
    }

    inline juce::String tapHint (Tap t)
    {
        switch (t)
        {
            case Tap::preFx:     return "as it plays, before its plug-ins";
            case Tap::postFx:    return "after its plug-ins, before its fader";
            case Tap::postMixer: break;
        }
        return "after its fader, pan and mute";
    }

    inline Tap tapOf (const te::AudioTrack& source)
    {
        const int v = source.state.getProperty (tapProp, 0);
        return v == 1 ? Tap::preFx : (v == 2 ? Tap::postFx : Tap::postMixer);
    }

    inline bool hasInstrument (te::AudioTrack& t)
    {
        for (auto* p : t.pluginList.getPlugins()) if (p->isSynth()) return true;
        return false;
    }

    //==============================================================================
    struct Current { te::AudioTrack* source = nullptr; bool midi = false; Tap tap = Tap::postMixer; };

    /** The track `dest` records, if its input is a track. */
    inline Current currentFor (te::AudioTrack& dest)
    {
        for (auto* in : dest.edit.getEditInputDevices().getDevicesForTargetTrack (dest))
            if (auto* s = routing::recordedFrom (dest.edit, in->getInputDevice()))
            {
                const bool midi = in->getInputDevice().getDeviceType() == te::InputDevice::trackMidiDevice;
                return { s, midi, tapOf (*s) };
            }
        return {};
    }

    /** The input button's text when the input is a track ("Bass · Post FX", "Keys (MIDI)"), else empty. */
    inline juce::String inputLabel (te::AudioTrack& dest)
    {
        const auto c = currentFor (dest);
        if (c.source == nullptr) return {};
        if (c.midi) return c.source->getName() + " (MIDI)";
        return c.source->getName() + juce::String::fromUTF8 (" \xc2\xb7 ") + tapName (c.tap);
    }

    /** A MIDI track records MIDI: its input menu lists the other MIDI tracks; an audio track's lists tracks' sound. */
    inline bool isMidiDestination (te::AudioTrack& t)   { return session::isMidiTrack (t); }

    //==============================================================================
    /** One line of the input menu's "Session tracks": a track `dest` could record, from which places, and whether it
        may (not when `dest`'s own sound already reaches it: the reason is in `why`). */
    struct Candidate
    {
        te::AudioTrack* track = nullptr;
        bool midi = false;
        bool allowed = true;
        juce::String why;
        std::vector<Tap> taps;
    };

    inline std::vector<Candidate> candidatesFor (te::AudioTrack& dest)
    {
        std::vector<Candidate> r;
        const bool midiDest = isMidiDestination (dest);
        for (auto* t : te::getAudioTracks (dest.edit))
        {
            if (t == &dest || links::isVca (*t) || groups::isBasic (*t)) continue;
            const bool midiSource = session::isMidiTrack (*t);
            Candidate c;
            c.track = t;
            if (midiDest)
            {
                if (! midiSource) continue;                       // a MIDI track records MIDI
                c.midi = true;
            }
            else
            {
                if (midiSource && ! hasInstrument (*t)) continue;   // MIDI with no instrument: no sound to record
                if (midiSource) c.taps = { Tap::postFx, Tap::postMixer };
                else            c.taps = { Tap::preFx, Tap::postFx, Tap::postMixer };
            }
            if (routing::feeds (dest, *t))
            {
                c.allowed = false;
                c.why = "it already hears " + dest.getName();
            }
            r.push_back (c);
        }
        return r;
    }

    //==============================================================================
    /** Makes `source` (from `tap`, or its MIDI) `dest`'s only input. Nothing, and false, when it would make a loop.
        The caller opens the undo transaction. */
    inline bool setSource (te::AudioTrack& dest, te::AudioTrack& source, Tap tap, bool midi, juce::UndoManager* um)
    {
        if (routing::feeds (dest, source)) return false;
        auto& e = dest.edit;
        for (auto* in : e.getEditInputDevices().getDevicesForTargetTrack (dest))
            [[maybe_unused]] auto res = in->removeTarget (dest.itemID, um);
        if (! midi && tapOf (source) != tap)
            source.state.setProperty (tapProp, (int) tap, um);

        te::InputDevice& device = midi ? static_cast<te::InputDevice&> (source.getMidiInputDevice())
                                       : static_cast<te::InputDevice&> (source.getWaveInputDevice());
        e.getTransport().ensureContextAllocated();
        e.getEditInputDevices().getInstanceStateForInputDevice (device);
        auto* context = e.getCurrentPlaybackContext();
        auto* instance = context != nullptr ? context->getInputFor (&device) : nullptr;
        if (instance == nullptr) return false;
        return instance->setTarget (dest.itemID, false, um, 0).has_value();
    }
}

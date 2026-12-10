#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Build 50, rows 7 and 8: safes and RecordLock.

    Solo safe (Pro Tools; Tracktion's solo isolate): the track stays audible while another track is soloed.
    Mute safe: the track cannot be muted until the safe is taken off. Record safe: the track cannot be armed,
    and is disarmed when the safe goes on. RecordLock, per track: its arm state cannot be changed (an armed track
    stays armed, an unarmed one unarmed). RecordLock on the transport: recording cannot be entered at all.
    All are saved with the session; each change is one undo step. */

namespace tonkori::safe
{
    inline const juce::Identifier muteSafeProp ("tkMuteSafe"), recSafeProp ("tkRecSafe"), armLockProp ("tkArmLock"), transportLockProp ("tkRecordLock");

    inline bool soloSafe (const te::Track& t)      { return t.isSoloIsolate (false); }
    inline bool muteSafe (const te::Track& t)      { return (bool) t.state.getProperty (muteSafeProp, false); }
    inline bool recordSafe (const te::Track& t)    { return (bool) t.state.getProperty (recSafeProp, false); }
    inline bool armLocked (const te::Track& t)     { return (bool) t.state.getProperty (armLockProp, false); }
    inline bool transportLocked (const te::Edit& e) { return (bool) e.state.getProperty (transportLockProp, false); }

    inline bool isArmed (te::AudioTrack& t)
    {
        for (auto* in : t.edit.getEditInputDevices().getDevicesForTargetTrack (t))
            if (in->isRecordingEnabled (t.itemID)) return true;
        return false;
    }

    inline void disarm (te::AudioTrack& t)
    {
        for (auto* in : t.edit.getEditInputDevices().getDevicesForTargetTrack (t))
            if (in->isRecordingEnabled (t.itemID)) in->setRecordingEnabled (t.itemID, false);
    }

    /** May the track's arm state be changed to `arm`? Empty if so; else the reason, for the status bar. */
    inline juce::String whyNotArm (const te::Track& t, bool arm)
    {
        if (armLocked (t)) return t.getName() + ": its record arm is locked (right-click the track > Safe and lock)";
        if (arm && recordSafe (t)) return t.getName() + " is record safe: it cannot be armed (right-click the track > Safe and lock)";
        return {};
    }

    inline void setSoloSafe (te::Track& t, bool on)    { t.setSoloIsolate (on); }
    inline void setMuteSafe (te::Track& t, bool on, juce::UndoManager* um)
    {
        if (on) { if (t.isMuted (false)) t.state.setProperty (te::IDs::mute, false, um); t.state.setProperty (muteSafeProp, true, um); }
        else t.state.removeProperty (muteSafeProp, um);
    }
    inline void setRecordSafe (te::AudioTrack& t, bool on, juce::UndoManager* um)
    {
        if (on) { disarm (t); t.state.setProperty (recSafeProp, true, um); }
        else t.state.removeProperty (recSafeProp, um);
    }
    inline void setArmLocked (te::Track& t, bool on, juce::UndoManager* um)
    {
        if (on) t.state.setProperty (armLockProp, true, um); else t.state.removeProperty (armLockProp, um);
    }
    inline void setTransportLocked (te::Edit& e, bool on, juce::UndoManager* um)
    {
        if (on) e.state.setProperty (transportLockProp, true, um); else e.state.removeProperty (transportLockProp, um);
    }

    /** Mute on or off as a button or a command asks; a mute-safe track is left unmuted. True if it changed. */
    inline bool toggleMute (te::Track& t)
    {
        const bool now = t.isMuted (false);
        if (! now && muteSafe (t)) return false;
        t.setMute (! now);
        return true;
    }
}

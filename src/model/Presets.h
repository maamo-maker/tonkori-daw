#pragma once

#include <JuceHeader.h>
#include "Library.h"
#include "Routing.h"

namespace te = tracktion;

/*  Build 51, row 4: track presets and mixer presets, stored in the library (Library.h) like every named item.

    A track preset holds a track's whole chain: its inserts in order, its sends (bus, level, before or after the
    fader), its fader and pan, and where it plays (the master, or a track named so). Automation comes along only
    when asked. A VCA's hidden gain stage is not part of a track (VCA membership stays with the session).
    Recalled on a track, the preset replaces that track's chain, so a track with the same clips sounds the same.

    A mixer preset holds every strip's settings: fader, pan, mute, solo and send levels, and the master's fader
    and pan. Recalled, each strip is matched by name (by position when no name matches) and set as it was. */

namespace tonkori::presets
{
    inline const char* trackKind = "trackPreset";
    inline const char* mixerKind = "mixerPreset";
    inline const juce::Identifier withAutoProp ("withAutomation"), destProp ("destination"), vcaGainProp ("tkVcaGain");

    inline void stripAutomation (juce::ValueTree v)
    {
        for (int i = v.getNumChildren(); --i >= 0;)
        {
            auto c = v.getChild (i);
            if (c.hasType (te::IDs::AUTOMATIONCURVE)) v.removeChild (i, nullptr);
            else stripAutomation (c);
        }
    }

    /** The track's chain as a preset payload. */
    inline juce::ValueTree trackPayload (te::AudioTrack& t, bool withAutomation)
    {
        juce::ValueTree p ("TRACKPRESET");
        p.setProperty (withAutoProp, withAutomation, nullptr);
        for (auto* pl : t.pluginList)
        {
            if (pl->state.hasProperty (vcaGainProp)) continue;
            auto s = pl->state.createCopy();
            if (! withAutomation) stripAutomation (s);
            p.appendChild (s, nullptr);
        }
        auto& out = t.getOutput();
        if (auto* d = out.getDestinationTrack()) p.setProperty (destProp, "track:" + d->getName(), nullptr);
        else if (out.usesDefaultAudioOut()) p.setProperty (destProp, "default", nullptr);
        else p.setProperty (destProp, "device:" + out.getOutputName(), nullptr);
        return p;
    }

    /** Puts the preset's chain on the track, in place of its own (a VCA's gain stage on it stays). */
    inline void recallTrack (te::AudioTrack& t, const juce::ValueTree& payload, juce::UndoManager* um)
    {
        auto& e = t.edit;
        juce::Array<te::Plugin*> old;
        for (auto* pl : t.pluginList) if (! pl->state.hasProperty (vcaGainProp)) old.add (pl);
        for (auto* pl : old) pl->deleteFromParent();
        int at = 0;
        for (auto c : payload)
        {
            auto s = c.createCopy();
            te::EditItemID::remapIDs (s, nullptr, [&e] { return e.createNewItemID(); });
            t.pluginList.insertPlugin (s, at++);
        }
        // a VCA's stage, if the track has one, goes back just before the fader
        for (auto* pl : t.pluginList)
            if (pl->state.hasProperty (vcaGainProp))
            {
                te::Plugin::Ptr keep (pl);
                const int fader = t.pluginList.indexOf (t.getVolumePlugin());
                if (fader >= 0 && t.pluginList.indexOf (pl) != fader - 1) { pl->removeFromParent(); t.pluginList.insertPlugin (keep, t.pluginList.indexOf (t.getVolumePlugin()), nullptr); }
                break;
            }
        const auto dest = payload[destProp].toString();
        auto& out = t.getOutput();
        if (dest.startsWith ("track:"))
        {
            te::AudioTrack* found = nullptr;
            for (auto* o : te::getAudioTracks (e)) if (o != &t && o->getName() == dest.fromFirstOccurrenceOf (":", false, false)) { found = o; break; }
            if (found != nullptr) out.setOutputToTrack (found); else out.setOutputToDefaultDevice (false);
        }
        else if (dest.startsWith ("device:")) out.setOutputToDeviceID (dest.fromFirstOccurrenceOf (":", false, false));
        else if (dest == "default") out.setOutputToDefaultDevice (false);
        juce::ignoreUnused (um);         // plug-in inserts and removals are steps of the edit's undo history themselves
    }

    //==============================================================================
    inline juce::ValueTree mixerPayload (te::Edit& e)
    {
        juce::ValueTree p ("MIXERPRESET");
        int index = 0;
        for (auto* t : te::getAudioTracks (e))
        {
            juce::ValueTree s ("STRIP");
            s.setProperty ("name", t->getName(), nullptr);
            s.setProperty ("index", index++, nullptr);
            if (auto* v = t->getVolumePlugin()) { s.setProperty ("volume", v->getSliderPos(), nullptr); s.setProperty ("pan", v->getPan(), nullptr); }
            s.setProperty ("mute", t->isMuted (false), nullptr);
            s.setProperty ("solo", t->isSolo (false), nullptr);
            for (auto& send : routing::sendsOf (*t))
            {
                juce::ValueTree sv ("SEND");
                sv.setProperty ("bus", send.plugin->busNumber.get(), nullptr);
                sv.setProperty ("gain", send.plugin->getGainDb(), nullptr);
                sv.setProperty ("pre", send.preFader, nullptr);
                s.appendChild (sv, nullptr);
            }
            p.appendChild (s, nullptr);
        }
        if (auto mv = e.getMasterVolumePlugin())
        {
            p.setProperty ("masterVolume", mv->getSliderPos(), nullptr);
            p.setProperty ("masterPan", mv->getPan(), nullptr);
        }
        return p;
    }

    /** Sets every strip the preset knows as it was. Returns how many strips were set. */
    inline int recallMixer (te::Edit& e, const juce::ValueTree& payload, juce::UndoManager* um)
    {
        auto tracks = te::getAudioTracks (e);
        int set = 0;
        for (auto s : payload)
        {
            te::AudioTrack* t = nullptr;
            for (auto* o : tracks) if (o->getName() == s["name"].toString()) { t = o; break; }
            if (t == nullptr) t = tracks[(int) s["index"]];
            if (t == nullptr) continue;
            if (auto* v = t->getVolumePlugin())
            {
                if (s.hasProperty ("volume")) v->setSliderPos ((float) s["volume"]);
                if (s.hasProperty ("pan")) v->setPan ((float) s["pan"]);
            }
            if (t->isMuted (false) != (bool) s["mute"]) t->state.setProperty (te::IDs::mute, (bool) s["mute"], um);
            if (t->isSolo (false) != (bool) s["solo"]) t->setSolo ((bool) s["solo"]);
            for (auto sv : s)
            {
                const int bus = (int) sv["bus"];
                auto* send = routing::findSend (*t, bus);
                if (send == nullptr) send = routing::addSend (*t, bus, (bool) sv["pre"], (float) sv["gain"]);
                if (send != nullptr) send->setGainDb ((float) sv["gain"]);
            }
            ++set;
        }
        if (auto mv = e.getMasterVolumePlugin())
        {
            if (payload.hasProperty ("masterVolume")) mv->setSliderPos ((float) payload["masterVolume"]);
            if (payload.hasProperty ("masterPan")) mv->setPan ((float) payload["masterPan"]);
        }
        return set;
    }
}

#pragma once
// Build 61, music tools (lane C): the clip launcher. Scenes are rows and tracks are columns, on the engine's own
// launcher model (SceneList, a ClipSlotList per track, a LaunchHandle per slot clip). A scene, a slot or Stop All
// takes effect at the next quantised position (a bar by default), the way the engine's launcher plays it: launching
// a scene starts its clips there and stops, at the same moment, whatever else plays on the tracks it covers, a track
// whose slot in that scene is empty included. The Sketch window keeps its ideas in the slots of a hidden track of
// its own, which the launcher's grid and scenes leave out.

#include <JuceHeader.h>
#include "SameClip.h"
#include "../midi/ClipTime.h"

namespace te = tracktion;

namespace tonkori::launcher
{
    inline const juce::Identifier sketchProp ("tkSketch");          // the Sketch window's hidden track

    inline bool isSketchTrack (const te::Track& t) { return (bool) t.state.getProperty (sketchProp, false); }

    /** The tracks the launcher's grid shows: the session's audio and MIDI tracks, the Sketch track left out. */
    inline juce::Array<te::AudioTrack*> gridTracks (te::Edit& edit)
    {
        juce::Array<te::AudioTrack*> v;
        for (auto* t : te::getAudioTracks (edit)) if (! isSketchTrack (*t)) v.add (t);
        return v;
    }

    inline int numScenes (te::Edit& edit) { return edit.getSceneList().getNumScenes(); }

    /** At least `scenes` scenes, and a slot for each on every track. */
    inline void ensureGrid (te::Edit& edit, int scenes)
    {
        edit.getSceneList().ensureNumberOfScenes (std::max (scenes, numScenes (edit)));
        const int n = numScenes (edit);
        for (auto* t : te::getAudioTracks (edit)) t->getClipSlotList().ensureNumberOfSlots (n);
    }

    inline te::ClipSlot* slot (te::AudioTrack& t, int scene)
    {
        auto slots = t.getClipSlotList().getClipSlots();
        return scene >= 0 && scene < slots.size() ? slots[scene] : nullptr;
    }

    inline juce::String sceneName (te::Edit& edit, int scene)
    {
        auto scenes = edit.getSceneList().getScenes();
        if (scene < 0 || scene >= scenes.size()) return {};
        const auto n = scenes[scene]->name.get();
        return n.isNotEmpty() ? n : "Scene " + juce::String (scene + 1);
    }

    /** An arrangement clip in a slot, looping over what it plays there: its audio region or its notes. It is the same clip in
        both places (SameClip.h), or, when asked for, a copy. Returns the slot's clip. */
    inline te::Clip* putInSlot (te::Clip& source, te::ClipSlot& s, bool asCopy = false)
    {
        auto& edit = source.edit;
        auto* um = &edit.getUndoManager();
        auto& ts = edit.tempoSequence;
        const auto pos = source.getPosition();
        const double startBeat = ts.toBeats (pos.getStart()).inBeats(), endBeat = ts.toBeats (pos.getEnd()).inBeats();
        const auto length = ts.toTime (te::BeatPosition::fromBeats (endBeat - startBeat)) - ts.toTime (te::BeatPosition());
        auto share = [&] (te::Clip& c) { if (asCopy) same::copyContent (source.state, c.state, um); else same::join (source, c, um); };
        if (auto* wave = dynamic_cast<te::WaveAudioClip*> (&source))
        {
            auto c = te::insertWaveClip (s, wave->getName(), wave->getAudioFile().getFile(), { { te::TimePosition(), te::TimePosition() + length }, pos.getOffset() },
                                         te::DeleteExistingClips::yes);
            if (c == nullptr) return nullptr;
            share (*c);
            same::placeAudio (*c, *wave);
            same::copyEnvelopes (source, *c);
            return c.get();
        }
        if (auto* midi = dynamic_cast<te::MidiClip*> (&source))
        {
            auto c = te::insertMIDIClip (s, midi->getName(), { te::TimePosition(), te::TimePosition() + length });
            if (c == nullptr) return nullptr;
            // the whole content, of which the slot repeats what the arrangement's clip plays: its notes outside that are there
            // too, and come into play as soon as either place is made longer
            c->setMidiChannel (midi->getMidiChannel());
            const auto heard = midi::heard (*midi);
            share (*c);
            midi::setLoop (*c, heard);
            same::copyEnvelopes (source, *c);
            return c.get();
        }
        return nullptr;
    }

    inline te::Clip* putInSlot (te::Clip& source, te::AudioTrack& track, int scene, bool asCopy = false)
    {
        ensureGrid (track.edit, scene + 1);
        auto* s = slot (track, scene);
        return s != nullptr ? putInSlot (source, *s, asCopy) : nullptr;
    }

    inline void setQuantisation (te::Edit& edit, te::LaunchQType q) { edit.getLaunchQuantisation().type = q; }
    inline te::LaunchQType quantisation (te::Edit& edit) { return edit.getLaunchQuantisation().type.get(); }

    struct LaunchPoint { te::MonotonicBeat monotonic; te::BeatPosition beat; };

    /** Where a launch made now lands: the next quantised position after the playhead (now, with no quantisation). Empty
        when the transport has no playback context. */
    inline std::optional<LaunchPoint> nextLaunch (te::Edit& edit)
    {
        auto* epc = edit.getTransport().getCurrentPlaybackContext();
        if (epc == nullptr) return {};
        const auto sync = epc->getSyncPoint();
        if (! sync) return {};
        const auto q = quantisation (edit);
        const auto beat = q == te::LaunchQType::none ? sync->beat : te::getNext (q, edit.tempoSequence, sync->beat);
        return LaunchPoint { te::MonotonicBeat { sync->monotonicBeat.v + (beat - sync->beat) }, beat };
    }

    inline std::optional<te::BeatPosition> nextLaunchBeat (te::Edit& edit)
    {
        if (auto p = nextLaunch (edit)) return p->beat;
        return {};
    }

    /** Starts the transport if it is stopped, so a launch has a playhead to land on. */
    inline void ensurePlaying (te::Edit& edit)
    {
        auto& t = edit.getTransport();
        if (! t.isPlaying()) { t.ensureContextAllocated(); t.play (false); }
    }

    inline void stopTrack (te::AudioTrack& t, std::optional<te::MonotonicBeat> at, te::Clip* except = nullptr)
    {
        for (auto* s : t.getClipSlotList().getClipSlots())
            if (auto* c = s->getClip(); c != nullptr && c != except)
                if (auto h = c->getLaunchHandle())
                    if (h->getPlayingStatus() == te::LaunchHandle::PlayState::playing || h->getQueuedStatus() == te::LaunchHandle::QueueState::playQueued)
                        h->stop (at);
    }

    /** The track plays its slots rather than its arrangement. Set as a launch is made, so the switch is in place before
        the launch lands (the engine would otherwise switch only once a slot clip is already playing, a little late). A Back
        to Arrangement the engine hasn't seen yet is over: it would cancel the launch. */
    inline void playSlots (te::AudioTrack& t)
    {
        t.returnToArrangementRequested = false;
        if (! t.playSlotClips.get()) t.playSlotClips = true;
    }

    /** The clip in one slot starts at the next launch position; whatever else plays on its track stops there. */
    inline bool launchSlot (te::AudioTrack& t, int scene)
    {
        auto* s = slot (t, scene);
        auto* c = s != nullptr ? s->getClip() : nullptr;
        if (c == nullptr || c->getLaunchHandle() == nullptr) return false;
        ensurePlaying (t.edit);
        playSlots (t);
        const auto at = nextLaunch (t.edit);
        const std::optional<te::MonotonicBeat> pos = at ? std::optional<te::MonotonicBeat> (at->monotonic) : std::nullopt;
        stopTrack (t, pos, c);
        c->getLaunchHandle()->play (pos);
        return true;
    }

    /** A scene: its clips start at the next launch position, and every other clip playing on the grid's tracks stops
        there (a track whose slot in the scene is empty stops). Returns the clips launched. */
    inline int launchScene (te::Edit& edit, int scene)
    {
        if (scene < 0 || scene >= numScenes (edit)) return 0;
        ensurePlaying (edit);
        const auto at = nextLaunch (edit);
        const std::optional<te::MonotonicBeat> pos = at ? std::optional<te::MonotonicBeat> (at->monotonic) : std::nullopt;
        int n = 0;
        for (auto* t : gridTracks (edit))
        {
            auto* s = slot (*t, scene);
            auto* c = s != nullptr ? s->getClip() : nullptr;
            playSlots (*t);
            stopTrack (*t, pos, c);
            if (c != nullptr && c->getLaunchHandle() != nullptr) { c->getLaunchHandle()->play (pos); ++n; }
        }
        return n;
    }

    /** Every slot clip on the grid's tracks stops at the next launch position. */
    inline void stopAll (te::Edit& edit)
    {
        const auto at = nextLaunch (edit);
        const std::optional<te::MonotonicBeat> pos = at ? std::optional<te::MonotonicBeat> (at->monotonic) : std::nullopt;
        for (auto* t : gridTracks (edit)) stopTrack (*t, pos);
    }

    /** Back to the arrangement, at once: the slot clips stop and the tracks play their arrangement again (the engine
        crossfades the change). */
    inline void backToArrangement (te::Edit& edit)
    {
        for (auto* t : gridTracks (edit))
        {
            stopTrack (*t, std::nullopt);
            t->returnToArrangementRequested = true;          // so the engine doesn't switch back while the clips stop
            if (t->playSlotClips.get()) t->playSlotClips = false;
        }
    }

    /** True when the track plays its slots rather than its arrangement. */
    inline bool playingSlots (te::AudioTrack& t) { return t.playSlotClips.get(); }

    /** What a slot shows: 0 empty, 1 stopped, 2 queued to play, 3 playing, 4 queued to stop. */
    inline int slotState (te::AudioTrack& t, int scene)
    {
        auto* s = slot (t, scene);
        auto* c = s != nullptr ? s->getClip() : nullptr;
        if (c == nullptr) return 0;
        auto h = c->getLaunchHandle();
        if (h == nullptr) return 1;
        const auto q = h->getQueuedStatus();
        if (q == te::LaunchHandle::QueueState::stopQueued) return 4;
        if (q == te::LaunchHandle::QueueState::playQueued) return 2;
        return h->getPlayingStatus() == te::LaunchHandle::PlayState::playing ? 3 : 1;
    }
}

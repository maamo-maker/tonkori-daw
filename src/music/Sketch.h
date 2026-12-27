#pragma once
// Build 61, music tools (lane C): the Sketch window's model. Loose ideas, MIDI or audio loops of whole bars, kept with
// the session in the clip slots of a hidden track of their own ("Sketch"), so they play through the engine's launcher
// in time with everything else, start on the next bar, and survive saving. An idea goes to the arrangement (a clip
// looping it for as many passes as asked, on a chosen track or a new one) or into a slot of the clip launcher.

#include <JuceHeader.h>
#include "Launcher.h"
#include "../model/Groups.h"

namespace tonkori::sketch
{
    using launcher::isSketchTrack;

    struct Idea
    {
        juce::String name;
        bool midi = false;
        double bars = 0;
    };

    /** The hidden Sketch track; made (last, hidden, marked) when `create`. */
    inline te::AudioTrack* track (te::Edit& edit, bool create)
    {
        for (auto* t : te::getAudioTracks (edit)) if (isSketchTrack (*t)) return t;
        if (! create) return nullptr;
        auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), nullptr);
        if (t == nullptr) return nullptr;
        t->setName ("Sketch");
        t->state.setProperty (launcher::sketchProp, true, &edit.getUndoManager());
        tonkori::groups::setHidden (*t, true, &edit.getUndoManager());
        return t.get();
    }

    inline double beatsPerBar (te::Edit& edit) { return (double) std::max (1, edit.tempoSequence.getTimeSig (0)->numerator.get()); }

    /** The slots holding ideas, in order. */
    inline std::vector<te::ClipSlot*> ideaSlots (te::Edit& edit)
    {
        std::vector<te::ClipSlot*> v;
        if (auto* t = track (edit, false))
            for (auto* s : t->getClipSlotList().getClipSlots()) if (s->getClip() != nullptr) v.push_back (s);
        return v;
    }

    inline te::Clip* ideaClip (te::Edit& edit, int idea)
    {
        const auto v = ideaSlots (edit);
        return idea >= 0 && idea < (int) v.size() ? v[(size_t) idea]->getClip() : nullptr;
    }

    inline std::vector<Idea> ideas (te::Edit& edit)
    {
        std::vector<Idea> v;
        for (auto* s : ideaSlots (edit))
        {
            auto* c = s->getClip();
            Idea i;
            i.name = c->getName();
            i.midi = dynamic_cast<te::MidiClip*> (c) != nullptr;
            const auto r = c->getLoopRangeBeats();
            i.bars = (r.getLength().inBeats() > 0 ? r.getLength().inBeats() : c->getLengthInBeats().inBeats()) / beatsPerBar (edit);
            v.push_back (i);
        }
        return v;
    }

    /** A free slot after the last idea. */
    inline te::ClipSlot* nextFreeSlot (te::Edit& edit)
    {
        auto* t = track (edit, true);
        if (t == nullptr) return nullptr;
        auto& list = t->getClipSlotList();
        int last = -1;
        auto slots = list.getClipSlots();
        for (int i = 0; i < slots.size(); ++i) if (slots[i]->getClip() != nullptr) last = i;
        list.ensureNumberOfSlots (last + 2);
        return list.getClipSlots()[last + 1];
    }

    inline te::TimeDuration durationOfBeats (te::Edit& edit, double beats)
    {
        return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beats)) - edit.tempoSequence.toTime (te::BeatPosition());
    }

    /** A MIDI idea of `bars` bars from notes in beats from 0. Returns its index. */
    inline int addMidiIdea (te::Edit& edit, const juce::String& name, const te::MidiList& notes, double bars)
    {
        auto* s = nextFreeSlot (edit);
        if (s == nullptr) return -1;
        const double beats = std::max (1.0, bars) * beatsPerBar (edit);
        auto c = te::insertMIDIClip (*s, name, { te::TimePosition(), te::TimePosition() + durationOfBeats (edit, beats) });
        if (c == nullptr) return -1;
        for (auto* n : notes.getNotes())
            if (n->getStartBeat().inBeats() < beats)
                c->getSequence().addNote (n->getNoteNumber(), n->getStartBeat(), te::BeatDuration::fromBeats (std::min (n->getLengthBeats().inBeats(), beats - n->getStartBeat().inBeats())),
                                          n->getVelocity(), 0, nullptr);
        c->setLoopRangeBeats ({ te::BeatPosition(), te::BeatPosition::fromBeats (beats) });
        return (int) ideaSlots (edit).size() - 1;
    }

    /** An idea from a clip, audio or MIDI: a copy of what it plays, with all that belongs to its notes, rounded up to whole bars.
        Returns its index. */
    inline int addIdea (te::Edit& edit, te::Clip& clip)
    {
        auto* s = nextFreeSlot (edit);
        auto* c = s != nullptr ? launcher::putInSlot (clip, *s, true) : nullptr;
        if (c == nullptr) return -1;
        const auto loop = c->getLoopRangeBeats();
        const double bar = beatsPerBar (edit), beats = std::max (1.0, std::ceil (loop.getLength().inBeats() / bar - 1e-6)) * bar;
        c->setLoopRangeBeats ({ loop.getStart(), te::BeatDuration::fromBeats (beats) });
        c->setLength (durationOfBeats (edit, beats), true);
        return (int) ideaSlots (edit).size() - 1;
    }

    /** An audio loop: the file from its start, the loop rounded up to whole bars at the session's tempo. Returns its index. */
    inline int addAudioIdea (te::Edit& edit, const juce::File& file, const juce::String& name)
    {
        te::AudioFile af (edit.engine, file);
        if (! af.isValid()) return -1;
        auto* s = nextFreeSlot (edit);
        if (s == nullptr) return -1;
        const double fileBeats = edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (af.getLength())).inBeats();
        const double beats = std::max (1.0, std::ceil (fileBeats / beatsPerBar (edit) - 1e-9)) * beatsPerBar (edit);
        auto c = te::insertWaveClip (*s, name, file, { { te::TimePosition(), te::TimePosition() + durationOfBeats (edit, beats) } }, te::DeleteExistingClips::yes);
        if (c == nullptr) return -1;
        // at its own speed at the session's tempo now, and following it from then on
        same::placeAudio (*c, file, 0.0, edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beats)).inSeconds(), 1.0, te::TimePosition());
        c->setTimeStretchMode (te::TimeStretcher::rubberbandMelodic);
        return (int) ideaSlots (edit).size() - 1;
    }

    /** The idea plays from the next bar (the transport starts if it was stopped); any other idea stops there. */
    inline bool play (te::Edit& edit, int idea)
    {
        auto* t = track (edit, false);
        const auto slots = ideaSlots (edit);
        if (t == nullptr || idea < 0 || idea >= (int) slots.size()) return false;
        return launcher::launchSlot (*t, slots[(size_t) idea]->getIndex());
    }

    inline void stop (te::Edit& edit)
    {
        if (auto* t = track (edit, false))
        {
            const auto at = launcher::nextLaunch (edit);
            launcher::stopTrack (*t, at ? std::optional<te::MonotonicBeat> (at->monotonic) : std::nullopt);
        }
    }

    /** The idea playing or about to: its index, or -1. */
    inline int playingIdea (te::Edit& edit)
    {
        const auto slots = ideaSlots (edit);
        for (size_t i = 0; i < slots.size(); ++i)
            if (auto h = slots[i]->getClip()->getLaunchHandle())
                if ((h->getPlayingStatus() == te::LaunchHandle::PlayState::playing && h->getQueuedStatus() != te::LaunchHandle::QueueState::stopQueued)
                    || h->getQueuedStatus() == te::LaunchHandle::QueueState::playQueued)
                    return (int) i;
        return -1;
    }

    /** The idea in the arrangement: a clip looping it `passes` times from `at`, on `target` or a new track under the
        last one. The caller opens the undo transaction. */
    inline te::Clip* sendToArrangement (te::Edit& edit, int idea, te::AudioTrack* target, te::TimePosition at, int passes)
    {
        auto* c = ideaClip (edit, idea);
        if (c == nullptr) return nullptr;
        passes = std::max (1, passes);
        if (target == nullptr || isSketchTrack (*target))
        {
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), nullptr);
            if (t == nullptr) return nullptr;
            t->setName (c->getName());
            target = t.get();
        }
        auto& ts = edit.tempoSequence;
        const double loopBeats = ideas (edit)[(size_t) idea].bars * beatsPerBar (edit);
        const double startBeat = ts.toBeats (at).inBeats();
        const auto end = ts.toTime (te::BeatPosition::fromBeats (startBeat + loopBeats * passes));
        if (auto* midi = dynamic_cast<te::MidiClip*> (c))
        {
            auto made = target->insertMIDIClip (c->getName(), { at, end }, nullptr);
            if (made == nullptr) return nullptr;
            made->setMidiChannel (midi->getMidiChannel());
            // (each note whole: its own bend, slide, pressure and chance come with it)
            const auto loop = midi->getLoopRangeBeats();
            for (int p = 0; p < passes; ++p)
                for (auto* n : midi->getSequence().getNotes())
                    if (loop.contains (n->getStartBeat()))
                    {
                        auto t = n->state.createCopy();
                        t.setProperty (te::IDs::b, (n->getStartBeat() - loop.getStart()).inBeats() + p * loopBeats, nullptr);
                        made->getSequence().state.appendChild (t, &edit.getUndoManager());
                    }
            return made.get();
        }
        if (auto* wave = dynamic_cast<te::WaveAudioClip*> (c))
        {
            auto made = target->insertWaveClip (c->getName(), wave->getAudioFile().getFile(), { { at, end }, te::TimeDuration() }, false);
            if (made == nullptr) return nullptr;
            const auto loop = durationOfBeats (edit, loopBeats);
            made->setAutoTempo (false);
            const double from = wave->getLoopRangeBeats().getStart().inBeats() / juce::jmax (1.0e-6, wave->getLoopInfo().getBeatsPerSecond (wave->getWaveInfo()));
            made->setLoopRange ({ te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (from) + loop });
            same::copyContent (wave->state, made->state, &edit.getUndoManager());
            return made.get();
        }
        return nullptr;
    }

    /** A copy of the idea in a slot of the clip launcher. */
    inline te::Clip* sendToLauncher (te::Edit& edit, int idea, te::AudioTrack& track, int scene)
    {
        auto* c = ideaClip (edit, idea);
        if (c == nullptr || isSketchTrack (track)) return nullptr;
        launcher::ensureGrid (edit, scene + 1);
        auto* s = launcher::slot (track, scene);
        if (s == nullptr) return nullptr;
        if (auto* midi = dynamic_cast<te::MidiClip*> (c))
        {
            auto made = te::insertMIDIClip (*s, c->getName(), { te::TimePosition(), te::TimePosition() + c->getPosition().getLength() });
            if (made == nullptr) return nullptr;
            same::copyContent (midi->state, made->state, nullptr);
            made->setLoopRangeBeats (midi->getLoopRangeBeats());
            return made.get();
        }
        if (auto* wave = dynamic_cast<te::WaveAudioClip*> (c))
        {
            auto made = te::insertWaveClip (*s, c->getName(), wave->getAudioFile().getFile(), { { te::TimePosition(), te::TimePosition() + c->getPosition().getLength() } },
                                            te::DeleteExistingClips::yes);
            if (made == nullptr) return nullptr;
            same::placeAudio (*made, *wave);
            return made.get();
        }
        return nullptr;
    }

    inline void rename (te::Edit& edit, int idea, const juce::String& name)
    {
        if (auto* c = ideaClip (edit, idea)) c->setName (name);
    }

    /** The idea goes; Undo brings it back. */
    inline void remove (te::Edit& edit, int idea, juce::UndoManager*)
    {
        if (auto* c = ideaClip (edit, idea)) c->removeFromParent();
    }
}

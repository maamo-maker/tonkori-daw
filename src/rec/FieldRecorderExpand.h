#pragma once

#include <JuceHeader.h>
#include "rec/FieldRecorder.h"
#include "model/ClipFades.h"

/*  The field-recorder workflow in a session: each selected clip of a guide track is matched with the
    original recordings that hold it (FieldRecorder.h), and every channel of the best match goes onto
    a track of its own below the guide track: one track per channel name (the recorder's "Boom",
    "Lav 1"...) or per channel number, shared by all the clips expanded together. Each new clip has
    the guide clip's position, length, fades, fade shapes, gain and mute, and plays its channel from
    the same moment of the take (the guide's source timecode). One undo step. */

namespace tonkori::rec::field
{
    enum class TrackBy { channelName, channelNumber };

    /** Where a clip of the guide track sits in its source's timecode. False if its file carries none. */
    inline bool guideSpanOf (tracktion::WaveAudioClip& c, GuideSpan& g)
    {
        if (! read (c.getOriginalFile(), g.guide) || ! g.guide.hasTimecode()) return false;
        const auto pos = c.getPosition();
        g.sourceStart = g.guide.startSeconds() + pos.getOffset().inSeconds();
        g.length = pos.getLength().inSeconds();
        return g.length > 0;
    }

    struct ExpandResult
    {
        int clipsExpanded = 0, clipsWithoutMatch = 0, clipsWithoutTimecode = 0, newTracks = 0, newClips = 0;
        juce::StringArray notes;

        juce::String describe() const
        {
            juce::String s;
            if (clipsExpanded > 0)
                s << "Expanded " << clipsExpanded << " clip" << (clipsExpanded == 1 ? "" : "s") << " to " << newClips << " clip"
                  << (newClips == 1 ? "" : "s") << " on " << newTracks << " new track" << (newTracks == 1 ? "" : "s");
            if (clipsWithoutMatch > 0)
                s << (s.isEmpty() ? "" : "; ") << clipsWithoutMatch << " clip" << (clipsWithoutMatch == 1 ? " has" : "s have") << " no matching recording";
            if (clipsWithoutTimecode > 0)
                s << (s.isEmpty() ? "" : "; ") << clipsWithoutTimecode << " clip" << (clipsWithoutTimecode == 1 ? "'s" : "s'") << " file carries no timecode";
            return s.isEmpty() ? juce::String ("Nothing to expand") : s;
        }
    };

    inline ExpandResult expand (tracktion::Edit& edit, const juce::Array<tracktion::WaveAudioClip*>& guides, Index& index,
                                const juce::File& folder, const Criteria& criteria, TrackBy by)
    {
        namespace te = tracktion;
        ExpandResult res;
        if (guides.isEmpty()) return res;
        index.scan (folder);

        // tracks made in this call, by channel name or number, in the order they were first needed
        std::map<juce::String, te::AudioTrack*> made;
        te::Track* after = guides.getFirst()->getTrack();
        auto trackFor = [&] (const juce::String& key) -> te::AudioTrack*
        {
            if (auto it = made.find (key); it != made.end()) return it->second;
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (after != nullptr ? after->getParentTrack() : nullptr, after), nullptr);
            if (t == nullptr) return nullptr;
            t->setName (key);
            after = t.get();
            made[key] = t.get();
            ++res.newTracks;
            return t.get();
        };

        for (auto* c : guides)
        {
            GuideSpan g;
            if (! guideSpanOf (*c, g)) { ++res.clipsWithoutTimecode; continue; }
            const auto found = index.find (g, criteria);
            if (found.empty()) { ++res.clipsWithoutMatch; continue; }
            if (found.size() > 1)
                res.notes.addIfNotAlreadyThere (juce::String ((int) found.size()) + " recordings matched " + c->getName() + "; the first (" + found.front().file.getFileName() + ") was used");
            const auto& r = found.front();
            const auto pos = c->getPosition();
            // the same moment of the take: in the recording's own samples, so equal rates stay sample-exact
            const auto guideStartInR = (juce::int64) std::llround (g.sourceStart * r.rate);
            const auto offsetSamples = guideStartInR - r.timeReference;
            const auto offset = te::TimeDuration::fromSeconds ((double) offsetSamples / r.rate);

            for (int ch = 0; ch < r.channels; ++ch)
            {
                const auto key = by == TrackBy::channelName ? r.channelName (ch) : "Channel " + juce::String (ch + 1);
                auto* t = trackFor (key);
                if (t == nullptr) continue;
                auto nc = t->insertWaveClip (c->getName() + " " + r.channelName (ch), r.file, { pos.time, offset }, false);
                auto* wc = dynamic_cast<te::WaveAudioClip*> (nc.get());
                if (wc == nullptr) continue;
                if (r.channels > 1) wc->setActiveChannelConfiguration (te::ChannelConfiguration::mono (ch));
                wc->setGainDB (c->getGainDB());
                wc->setMuted (c->isMuted());
                wc->setFadeInType (c->getFadeInType());
                wc->setFadeOutType (c->getFadeOutType());
                wc->setFadeIn (c->getFadeIn());
                wc->setFadeOut (c->getFadeOut());
                for (auto* id : { &ids::fadeInSpec, &ids::fadeOutSpec, &ids::fadesOn })
                    if (c->state.hasProperty (*id)) wc->state.setProperty (*id, c->state.getProperty (*id), &edit.getUndoManager());
                wc->state.setProperty ("tkFieldRecording", r.file.getFullPathName(), &edit.getUndoManager());
                ++res.newClips;
            }
            ++res.clipsExpanded;
        }
        return res;
    }
}

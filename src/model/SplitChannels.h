#pragma once
// A clip's channels onto tracks of their own (Clip > Split Channels), and a movie's sound the same way (File > Import
// Video). Each new clip plays its channels of the same file: nothing is copied or rendered, and every setting of the
// clip (its place, fades, gain, speed, pitch) goes with it. Call inside one undo step.

#include <JuceHeader.h>
#include <map>
#include "ChannelNames.h"
#include "ClipGroups.h"
#include "Takes.h"
#include "TrackOps.h"

namespace te = tracktion;

namespace tonkori::splitchannels
{
    using channelnames::Part;
    using channelnames::Split;

    inline te::ChannelConfiguration configFor (const Part& p)
    {
        return p.channels.size() == 2 ? te::ChannelConfiguration::stereo (p.channels.front()) : te::ChannelConfiguration::mono (p.channels.front());
    }

    /** Where a part's track sits in the stereo mix: at the side its speaker is on, as loud as that speaker plays it. A
        channel that both sides share (C, LFE, one with no side) is 3 dB down in each, so that the two together are as
        loud as the one speaker; a side's fader makes up for the pan's own gain at the end of its travel. The front pair
        is as it was. */
    inline void place (te::AudioTrack& t, const Part& p, float faderDb)
    {
        auto* vp = t.getVolumePlugin();
        if (vp == nullptr) return;
        float db = 0.0f;
        if (p.channels.size() == 1)
        {
            float l = 1.0f, r = 1.0f;
            te::getGainsFromVolumeFaderPositionAndPan (te::decibelsToVolumeFaderPosition (0.0f), p.pan, vp->getPanLaw(), l, r);
            const float heard = p.pan < 0.0f ? l : p.pan > 0.0f ? r : juce::jmax (l, r);
            const float wanted = p.pan == 0.0f ? juce::MathConstants<float>::sqrt2 * 0.5f : 1.0f;
            if (heard > 0.0f) db = juce::Decibels::gainToDecibels (wanted / heard);
        }
        vp->setPan (p.pan);
        vp->setVolumeDb (faderDb + db);
    }

    /** How many channels its file has: asked of the file itself. A clip just reversed plays a copy that is still being
        made, and says it has none. */
    inline int channelsInFile (te::AudioClipBase& c)
    {
        return te::AudioFile (c.edit.engine, c.getOriginalFile()).getInfo().numChannels;
    }

    /** The clip's channels in its file, those it plays. */
    inline std::vector<int> channelsOf (te::AudioClipBase& c)
    {
        std::vector<int> r;
        const int inFile = channelsInFile (c);
        const auto chosen = c.state[te::IDs::channels].toString().trim();
        if (chosen.isEmpty())
            for (int ch = 0; ch < inFile; ++ch) r.push_back (ch);
        else if (chosen.equalsIgnoreCase ("l") || chosen.equalsIgnoreCase ("r"))
            r.push_back (chosen.equalsIgnoreCase ("l") ? 0 : 1);
        else
            for (auto& ch : chosen.equalsIgnoreCase ("L R") ? te::ChannelConfiguration::stereo() : te::ChannelConfiguration::fromString (chosen.toStdString()))
                r.push_back (ch.indexInDevice);
        r.erase (std::remove_if (r.begin(), r.end(), [inFile] (int ch) { return ch < 0 || ch >= inFile; }), r.end());
        return r;
    }

    /** Has the clip play this part of its file (written as the engine writes it, which itself first asks the copy). */
    inline void play (te::AudioClipBase& c, const Part& p)
    {
        c.state.setProperty (te::IDs::channels, juce::String (configFor (p).toString()), &c.edit.getUndoManager());
    }

    inline std::vector<Part> partsOf (te::AudioClipBase& c, Split how)
    {
        const auto channels = channelsOf (c);
        return channels.empty() ? std::vector<Part>() : channelnames::parts (channelnames::of (c.getOriginalFile(), channelsInFile (c)), channels, how);
    }

    struct Result
    {
        int clips = 0, newTracks = 0, single = 0;        // split; made; left as they are, with one part only
        juce::Array<te::Clip*> made;
        juce::StringArray names;                         // of the parts, in the order of their tracks

        juce::String describe() const
        {
            if (clips == 0) return {};
            return "Split " + juce::String (clips) + (clips == 1 ? " clip" : " clips") + " onto " + juce::String (newTracks) + " tracks (" + names.joinIntoString (", ")
                   + "). The original " + (clips == 1 ? "stays where it is, muted" : "clips stay where they are, muted");
        }
    };

    /** Splits the clips. Those of one track share the new tracks under it, one for each name; a part a later clip
        alone has goes after the others. The new tracks play to where the clip's track plays, at its level. */
    inline Result split (te::Edit& edit, const juce::Array<te::AudioClipBase*>& clips, Split how, std::function<bool (te::AudioTrack&)> playsToMaster = {})
    {
        Result res;
        auto* um = &edit.getUndoManager();
        juce::Array<te::AudioTrack*> tracks;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : clips) if (c != nullptr && c->getTrack() == t) tracks.addIfNotAlreadyThere (t);

        for (auto* source : tracks)
        {
            std::map<juce::String, te::AudioTrack*> byName;
            te::Track* after = source;
            const float fader = source->getVolumePlugin() != nullptr ? source->getVolumePlugin()->getVolumeDb() : 0.0f;
            auto trackFor = [&] (const Part& p) -> te::AudioTrack*
            {
                if (auto it = byName.find (p.name); it != byName.end()) return it->second;
                auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (source->getParentTrack(), after), nullptr);
                if (t == nullptr) return nullptr;
                t->setName (source->getName() + " " + p.name);
                t->setColour (source->getColour());
                if (playsToMaster != nullptr && playsToMaster (*source))         t->getOutput().setOutputToDefaultDevice (false);
                else if (auto* dst = source->getOutput().getDestinationTrack())  t->getOutput().setOutputToTrack (dst);
                else                                                             t->getOutput().setOutputToDeviceID (source->getOutput().getOutputDeviceID());
                if (auto g = source->state.getProperty ("tkGroupId").toString(); g.isNotEmpty()) t->state.setProperty ("tkGroupId", g, um);
                place (*t, p, fader);
                after = t.get();
                byName[p.name] = t.get();
                res.names.addIfNotAlreadyThere (p.name);
                ++res.newTracks;
                return t.get();
            };

            for (auto* c : clips)
            {
                if (c == nullptr || c->getTrack() != source || takes::isTake (*c)) continue;
                const auto parts = partsOf (*c, how);
                if (parts.size() < 2) { ++res.single; continue; }
                for (auto& p : parts)
                {
                    auto* t = trackFor (p);
                    if (t == nullptr) continue;
                    auto state = c->state.createCopy();
                    te::EditItemID::remapIDs (state, nullptr, edit);
                    auto* n = dynamic_cast<te::AudioClipBase*> (te::insertClipCopy (*t, te::ClipCopy::fromClipboardState (state, false)));
                    if (n == nullptr) continue;
                    play (*n, p);
                    n->setName (c->getName() + " " + p.name);
                    res.made.add (n);
                }
                c->setMuted (true);
                ++res.clips;
            }
        }
        clipgroups::regroup (res.made, um);
        return res;
    }
}

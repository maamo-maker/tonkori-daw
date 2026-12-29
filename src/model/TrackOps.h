#pragma once

#include <JuceHeader.h>
#include "ClipGroups.h"
#include "Routing.h"
#include "TempoWarp.h"

namespace te = tracktion;

/*  Build 50, row 1 and row 11: what a track carries besides its clips and plug-ins, and how a copy of it is made.

    Track comments (Pro Tools' Comments): a line of text per track, saved in the session, changed as one undo step.
    Duplicate Tracks with options: comments, warp settings (Pro Tools' Elastic Audio) and ARA assignments can be
    left out of the copy; with every option on, the copy is what Duplicate track made before (its clips, plug-ins,
    sends and output, in its group). The Missing Plug-ins report: every plug-in of the session that could not be
    found on this Mac, by track and slot, as plain text. */

namespace tonkori::trackops
{
    inline const juce::Identifier commentProp ("tkComment");

    inline juce::String comment (const te::Track& t)      { return t.state.getProperty (commentProp).toString(); }

    /** Sets (or, with empty text, removes) a track's comment, as one step of the edit's undo history. */
    inline void setComment (te::Track& t, const juce::String& text, juce::UndoManager* um)
    {
        const auto clean = text.trim();
        if (clean == comment (t)) return;
        if (clean.isEmpty()) t.state.removeProperty (commentProp, um);
        else t.state.setProperty (commentProp, clean, um);
    }

    /** Mutes a track as one step of the undo history (the engine's own setMute is outside it). */
    inline void muteUndoably (te::Track& t, bool mute)
    {
        if (t.isMuted (false) != mute) t.state.setProperty (te::IDs::mute, mute, &t.edit.getUndoManager());
    }

    struct DuplicateOptions
    {
        bool comments = true;     // the track's comment
        bool warp = true;         // its clips' warp markers, warped audio and tempo following
        bool ara = true;          // its clips' ARA editors (Melodyne, Tonkori Notes, ...)
    };

    /** A copy of the track right under it, named "<name> copy", made as the options say. Call inside an undo
        transaction. */
    inline te::Track::Ptr duplicate (te::Track& t, const DuplicateOptions& o)
    {
        auto& edit = t.edit;
        auto* um = &edit.getUndoManager();
        auto copy = edit.copyTrack (&t, te::TrackInsertPoint (nullptr, &t));
        if (copy == nullptr) return nullptr;
        copy->setName (t.getName() + " copy");
        if (! o.comments) copy->state.removeProperty (commentProp, um);
        // what is sent to a track goes on being sent to that track, not to its copy as well (a bus's copy hears the bus's sends)
        if (routing::receives (*copy) && ! routing::isBus (*copy)) routing::stopReceiving (*copy);
        if (auto* ct = dynamic_cast<te::ClipTrack*> (copy.get()))
            for (auto* c : ct->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    if (! o.warp)
                    {
                        // back to the original audio, without its markers, at its own tempo
                        if (ac->state.hasProperty (tempo::warpSourceProp))
                        {
                            ac->getSourceFileReference().setToFile (juce::File (ac->state.getProperty (tempo::warpSourceProp).toString()),
                                                                     te::SourceFileReference::PathStyle::chooseBest, false);
                            ac->state.removeProperty (tempo::warpSourceProp, um);
                        }
                        ac->state.removeProperty (tempo::warpProp, um);
                        ac->state.removeProperty (tempo::warpPlayedProp, um);
                        if (ac->getAutoTempo()) ac->setAutoTempo (false);
                    }
                    if (! o.ara && ac->isUsingARA())
                        ac->setTimeStretchMode (te::TimeStretcher::defaultMode);
                }
        // its clips in clip groups form groups of their own, apart from the original track's (build 51)
        if (auto* ct = dynamic_cast<te::ClipTrack*> (copy.get()))
        {
            juce::Array<te::Clip*> clips;
            for (auto* c : ct->getClips()) clips.add (c);
            clipgroups::regroup (clips, um);
        }
        return copy;
    }

    /** Commit's second half: a new track right under `source` with the rendered file at `range`, playing to the
        same place (and in the same group). The fader and pan are in the audio, so the copy's sit at unity and
        centre. The source is muted only when asked. Call inside an undo transaction. */
    inline te::AudioTrack* placeCommit (te::AudioTrack& source, const juce::File& rendered, te::TimeRange range, bool muteSource)
    {
        auto& edit = source.edit;
        auto copy = edit.insertNewAudioTrack (te::TrackInsertPoint (source.getParentTrack(), &source), nullptr);
        if (copy == nullptr) return nullptr;
        copy->setName (source.getName() + " commit");
        copy->setColour (source.getColour());
        if (auto* dst = source.getOutput().getDestinationTrack()) copy->getOutput().setOutputToTrack (dst);
        else copy->getOutput().setOutputToDeviceID (source.getOutput().getOutputDeviceID());
        if (auto g = source.state.getProperty ("tkGroupId").toString(); g.isNotEmpty()) copy->state.setProperty ("tkGroupId", g, &edit.getUndoManager());
        if (auto* vp = copy->getVolumePlugin()) { vp->setVolumeDb (0.0f); vp->setPan (0.0f); }
        copy->insertWaveClip (source.getName() + " commit", rendered, { range, {} }, false);
        if (muteSource) muteUndoably (source, true);
        return copy.get();
    }

    struct MissingPlugin
    {
        juce::String track, name, vendor, format;
        int slot = 0;             // 1-based, in the track's insert list
    };

    /** Every plug-in in the session that could not be found on this Mac (tracks, then the master). */
    inline std::vector<MissingPlugin> missingPlugins (te::Edit& edit)
    {
        std::vector<MissingPlugin> out;
        auto scan = [&out] (const juce::String& where, te::PluginList& list)
        {
            int slot = 0;
            for (auto* p : list)
            {
                ++slot;
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p); ext != nullptr && ext->isMissing())
                    {
                    // the format, from the description or (when the engine could not fill it in) from the file's name
                    auto format = ext->desc.pluginFormatName;
                    const auto id = ext->desc.fileOrIdentifier;
                    if (format.isEmpty()) format = id.endsWithIgnoreCase (".vst3") ? "VST3" : id.endsWithIgnoreCase (".component") || id.startsWith ("AudioUnit") ? "AudioUnit" : "";
                    out.push_back ({ where, ext->getName(), ext->getVendor(), format, slot });
                }
            }
        };
        for (auto* t : te::getAudioTracks (edit)) scan (t->getName(), t->pluginList);
        scan ("Master", edit.getMasterPluginList());
        return out;
    }

    /** The report as plain text: one line per missing plug-in, ready to copy. */
    inline juce::String missingReport (const std::vector<MissingPlugin>& m, const juce::String& sessionName)
    {
        if (m.empty()) return "Every plug-in in " + sessionName + " was found on this Mac.";
        juce::String s;
        s << "Plug-ins in " << sessionName << " not found on this Mac (" << (int) m.size() << "):\n\n";
        for (auto& x : m)
        {
            s << x.track << ", insert " << x.slot << ": " << x.name;
            if (x.vendor.isNotEmpty()) s << " (" << x.vendor;
            if (x.format.isNotEmpty()) s << (x.vendor.isNotEmpty() ? ", " : " (") << x.format;
            if (x.vendor.isNotEmpty() || x.format.isNotEmpty()) s << ")";
            s << "\n";
        }
        s << "\nTheir settings are kept in the session: install the plug-in and open the session again to hear it.";
        return s;
    }
}

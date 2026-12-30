#pragma once

#include "stems/LayerJob.h"

/*  A clip's layers as clips of their own, each on a track under the clip's, in a group: for mixing them on strips. Each is the clip itself on
    the layer's file, so it lies, stretches, fades and plays as the clip does; its level and its pan are the layer's. The clip they came
    from is muted. All inside the caller's step of Undo. */
namespace tonkori::layers
{
    struct Tracks { te::AudioTrack* group = nullptr; juce::Array<te::AudioTrack*> all; juce::String error; };

    inline Tracks toTracks (te::AudioClipBase& clip, juce::UndoManager* um)
    {
        Tracks r;
        auto& edit = clip.edit;
        auto* track = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        const auto l = of (clip);
        if (track == nullptr || l.all.empty()) { r.error = "the clip has no layers"; return r; }
        auto& fm = edit.engine.getAudioFileFormatManager().readFormatManager;
        const auto folder = consolidate::audioFolder (edit);
        // the files first: when one cannot be made the session is as it was
        std::vector<juce::File> files;
        for (auto& x : l.all)
        {
            files.push_back (stems::freeFile (folder, clip.getName() + " - " + x.name));
            juce::String wrong;
            if (x.cuts.empty()) wrong = x.file.copyFileTo (files.back()) ? juce::String() : files.back().getFullPathName() + " could not be written";
            else
            {
                Layers one;
                one.start = 0;
                Layer y; y.name = x.name; y.file = x.file; y.cuts = x.cuts;
                for (auto& c : y.cuts) { c.from = juce::jmax (0.0, c.from - l.start); c.to -= l.start; }
                one.all.push_back (y);
                wrong = render (x.file, one, files.back(), fm, {});
            }
            if (wrong.isEmpty()) continue;
            for (auto& f : files) f.deleteFile();
            r.error = wrong;
            return r;
        }
        te::Track* after = track;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const auto& x = l.all[i];
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (track->getParentTrack(), after), nullptr);
            auto made = t != nullptr ? te::duplicateClip (clip) : te::Clip::Ptr();
            auto* c = dynamic_cast<te::AudioClipBase*> (made.get());
            if (c == nullptr) { r.error = "could not make a track"; return r; }
            t->setName (track->getName() + " - " + x.name);
            c->moveTo (*t);
            c->setName (clip.getName() + " - " + x.name);
            for (auto& type : { spectral::layersType, spectral::treeType, spectral::notesType }) if (auto old = c->state.getChildWithName (type); old.isValid()) c->state.removeChild (old, um);
            const bool warped = spectral::isWarped (*c);
            if (warped) c->state.setProperty (tempo::warpSourceProp, files[i].getFullPathName(), um);
            c->getSourceFileReference().setToFile (files[i], te::SourceFileReference::PathStyle::chooseBest, false);
            if (l.start > 0) c->setOffset (te::TimeDuration::fromSeconds (juce::jmax (0.0, clip.getPosition().getOffset().inSeconds() - l.start / juce::jmax (0.01, clip.getSpeedRatio()))));
            if (warped) tempo::applyWarp (*c, folder.getSiblingFile ("Warped Audio"));
            c->setGainDB (clip.getGainDB() + (float) x.gainDb);
            c->setPan (juce::jlimit (-1.0f, 1.0f, clip.getPan() + (float) x.pan));
            c->setMuted (! l.heard (x));
            r.all.add (t.get());
            after = t.get();
        }
        if ((r.group = groups::group (edit, r.all)) != nullptr) r.group->setName (clip.getName() + " layers");
        clip.setMuted (true);
        return r;
    }
}

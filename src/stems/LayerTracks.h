#pragma once

#include "stems/LayerJob.h"
#include "notes/NoteRender.h"

/*  A clip's layers as clips of their own, each on a track under the clip's, in a group: for mixing them on strips. Each is the clip itself on
    the layer's file, so it lies, stretches, fades and plays as the clip does; its level and its pan are the layer's. The clip they came
    from is muted. All inside the caller's step of Undo. */
namespace tonkori::layers
{
    struct Tracks { te::AudioTrack* group = nullptr; juce::Array<te::AudioTrack*> all; juce::String error; };

    /** A clip that plays a layer's file, which begins `start` seconds into the recording the clip was laid out for: the same sound at the same
        time. The clip begins later when the layer does. */
    inline void begin (te::AudioClipBase& c, const juce::File& file, double start, juce::UndoManager* um)
    {
        const double speed = juce::jmax (0.01, c.getSpeedRatio()), length = te::AudioFile (c.edit.engine, file).getLength();
        const auto was = spectral::isWarped (c) ? tempo::markers (c) : std::vector<tempo::Marker>();
        const double before = tempo::warpedTime (was, start), after = tempo::warpedTime (was, start + length);
        const double whole = c.getIsReversed() ? spectral::TimeMap (c).played : 0.0;
        if (! was.empty())
        {
            std::vector<tempo::Marker> now { { 0.0, 0.0 } };
            for (auto& m : was) if (m.source > start + 1.0e-6 && m.source < start + length - 1.0e-6) now.push_back ({ m.source - start, m.target - before });
            now.push_back ({ length, after - before });
            tempo::setMarkers (c, now, um);
        }
        const auto p = c.getPosition();
        const double offset = p.getOffset().inSeconds() - (c.getIsReversed() ? whole - after : before) / speed;
        if (offset >= 0) { c.setOffset (te::TimeDuration::fromSeconds (offset)); return; }
        const auto from = p.getStart() + te::TimeDuration::fromSeconds (-offset);
        if (from < p.getEnd()) c.setPosition ({ { from, p.getEnd() }, {} });
    }

    inline Tracks toTracks (te::AudioClipBase& clip, juce::UndoManager* um)
    {
        Tracks r;
        auto& edit = clip.edit;
        auto* track = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        auto l = of (clip);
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
                // (its notes come before its stretches: with both, they are part of the new file)
                Layer y; y.name = x.name; y.file = x.file; y.cuts = x.cuts;
                if (x.notes.isValid() && l.heard (x))
                {
                    x.sung = files.back().getSiblingFile (files.back().getFileName() + ".notes");
                    notes::MadeFile what;
                    const auto heard = notes::findIn (x.file, fm, notes::AnalysisStore::usual(), {}, nullptr, {}, notes::kindIn (x.notes));
                    notes::Changes changes;
                    wrong = heard == nullptr ? x.file.getFileName() + " could not be read" : notes::makeFileFor (x.file, *heard, x.notes, nullptr, x.sung, fm, {}, what, changes);
                    y.sung = x.sung;
                }
                for (auto& c : y.cuts) { c.from = juce::jmax (0.0, c.from - l.start); c.to -= l.start; }
                one.all.push_back (y);
                if (wrong.isEmpty()) wrong = render (x.file, one, files.back(), fm, {});
                if (x.sung != juce::File()) x.sung.deleteFile();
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
            // the clip again, without its lists from the start: taken away later, they would have it play its recording again
            auto state = clip.state.createCopy();
            for (auto& type : { spectral::layersType, spectral::treeType, spectral::notesType }) if (auto old = state.getChildWithName (type); old.isValid()) state.removeChild (old, nullptr);
            te::EditItemID::remapIDs (state, nullptr, edit);
            auto made = t != nullptr ? te::insertClipCopy (*t, te::ClipCopy::fromClipboardState (state, false)) : (te::Clip*) nullptr;
            auto* c = dynamic_cast<te::AudioClipBase*> (made);
            if (c == nullptr) { r.error = "could not make a track"; return r; }
            t->setName (track->getName() + " - " + x.name);
            c->setName (clip.getName() + " - " + x.name);
            if (x.notes.isValid() && x.cuts.empty())
            {
                // still to be edited, now as the clip's own
                auto own = x.notes.createCopy();
                own.setProperty (spectral::originalProp, te::SourceFileReference::findPathFromFile (edit, files[i], true), nullptr);
                c->state.appendChild (own, um);
            }
            const bool warped = spectral::isWarped (*c);
            if (l.start > 0) begin (*c, files[i], l.start, um);           // (while it still plays what it was laid out for)
            if (warped) c->state.setProperty (tempo::warpSourceProp, files[i].getFullPathName(), um);
            c->getSourceFileReference().setToFile (files[i], te::SourceFileReference::PathStyle::chooseBest, false);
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

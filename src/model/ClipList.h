#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Build 51, row 3: the Clip List (Pro Tools' Clip List) and Replace Clip.

    The list holds every clip in the session (each one a subclip: a stretch of its file) and every audio file the
    session plays, whole. A filter keeps the entries whose name, track or file contain the typed text (any case).

    Replace Clip swaps the selected clips' audio for another entry's: the clip keeps its position, length, fades,
    gain and the rest of its settings, and takes the entry's file (and, for a subclip, where in the file it starts).
    One undo step puts the sources back. */

namespace tonkori::cliplist
{
    struct Entry
    {
        juce::String name, track, file;
        te::EditItemID clip;              // invalid for a whole file
        juce::File source;
        double start = 0, length = 0, offset = 0;
        bool wholeFile() const { return ! clip.isValid(); }
    };

    /** Every clip on every track (take lanes too), then every audio file played, whole, then the files processed
        clips played before (Build 52). */
    inline std::vector<Entry> entries (te::Edit& e)
    {
        std::vector<Entry> r;
        juce::Array<juce::File> files, originals;
        for (auto* t : te::getClipTracks (e))
        {
            if (dynamic_cast<te::AudioTrack*> (t) == nullptr) continue;      // markers and chords are clips to the engine, not to a person
            for (auto* c : t->getClips())
            {
                Entry x;
                x.name = c->getName();
                x.track = t->getName();
                x.clip = c->itemID;
                x.start = c->getPosition().getStart().inSeconds();
                x.length = c->getPosition().getLength().inSeconds();
                x.offset = c->getPosition().getOffset().inSeconds();
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    x.source = ac->getSourceFileReference().getFile();
                    x.file = x.source.getFileName();
                    if (x.source != juce::File()) files.addIfNotAlreadyThere (x.source);
                }
                // the files processed clips played before (Build 52: Process with Plug-in keeps them)
                for (auto rec : c->state)
                    if (rec.hasType ("TKPROCESS"))
                        if (auto f = te::SourceFileReference::findFileFromString (e, rec["original"].toString()); f.existsAsFile()) originals.addIfNotAlreadyThere (f);
                r.push_back (x);
            }
        }
        for (auto& f : files)
        {
            Entry x;
            x.name = f.getFileNameWithoutExtension();
            x.file = f.getFileName();
            x.source = f;
            r.push_back (x);
        }
        for (auto& f : originals)
        {
            if (files.contains (f)) continue;
            Entry x;
            x.name = f.getFileNameWithoutExtension() + " (before processing)";
            x.file = f.getFileName();
            x.source = f;
            r.push_back (x);
        }
        return r;
    }

    /** The entries whose name, track or file contain `text` (any case); all when it is empty. */
    inline std::vector<Entry> filter (const std::vector<Entry>& all, const juce::String& text)
    {
        if (text.trim().isEmpty()) return all;
        std::vector<Entry> r;
        const auto t = text.trim();
        for (auto& x : all)
            if (x.name.containsIgnoreCase (t) || x.track.containsIgnoreCase (t) || x.file.containsIgnoreCase (t)) r.push_back (x);
        return r;
    }

    /** Replace Clip: the clip plays `with`'s audio from now on, keeping its position, length, fades, gain and
        settings. Returns false for a clip that has no audio file. */
    inline bool replace (te::AudioClipBase& clip, const Entry& with, juce::UndoManager* um)
    {
        if (with.source == juce::File() || ! with.source.existsAsFile()) return false;
        auto& e = clip.edit;
        clip.state.setProperty (te::IDs::source, te::SourceFileReference::findPathFromFile (e, with.source, true), um);
        if (! with.wholeFile())
            clip.state.setProperty (te::IDs::offset, with.offset, um);      // a subclip: from where it starts in its file
        return true;
    }
}

#pragma once

#include <JuceHeader.h>
#include "TempoWarp.h"
#include "SessionFiles.h"

namespace te = tracktion;

/*  Build 50, row 2: Batch Rename (Pro Tools' Batch Clip Rename, with its file option).

    Selected clips get new names by find and replace, a prefix, a suffix and numbering, in timeline order. With
    "Rename the files too", each audio file the clips play is renamed on disk to its clip's new name, and every
    clip of the session that plays that file (and every warp that started from it) follows. Only files inside
    the session's own folder are renamed, so another session that uses a file elsewhere is never broken.
    Everything, names and files, is one undo step. */

namespace tonkori::rename
{
    struct Rule
    {
        juce::String find, replace, prefix, suffix;
        bool ignoreCase = true;
        bool number = false;
        int start = 1, digits = 2;
        bool files = false;
    };

    /** A clip's new name: find and replace, then the prefix and suffix, then the number (index from 0). */
    inline juce::String apply (const Rule& r, const juce::String& name, int index)
    {
        auto s = name;
        if (r.find.isNotEmpty())
        {
            if (r.ignoreCase)
            {
                juce::String out;
                int from = 0;
                for (;;)
                {
                    const int at = s.indexOfIgnoreCase (from, r.find);
                    if (at < 0) { out << s.substring (from); break; }
                    out << s.substring (from, at) << r.replace;
                    from = at + r.find.length();
                }
                s = out;
            }
            else s = s.replace (r.find, r.replace);
        }
        s = r.prefix + s + r.suffix;
        if (r.number) s << (s.isEmpty() ? "" : " ") << juce::String (r.start + index).paddedLeft ('0', juce::jlimit (1, 6, r.digits));
        return s.trim();
    }

    /** A file name made safe for the Mac and for other sessions' tools: no slashes or colons, no leading dot. */
    inline juce::String safeFileName (juce::String s)
    {
        s = juce::File::createLegalFileName (s.replace ("/", "-").replace (":", "-")).trim();
        while (s.startsWith (".")) s = s.substring (1);
        return s.isEmpty() ? juce::String ("Audio") : s;
    }

    /** One file renamed on disk, as an undoable step: undo puts the name back. */
    struct FileMove : public juce::UndoableAction
    {
        FileMove (juce::File f, juce::File t) : from (std::move (f)), to (std::move (t)) {}
        bool perform() override { return from.existsAsFile() && ! to.exists() && from.moveFileTo (to); }
        bool undo() override    { return to.existsAsFile() && ! from.exists() && to.moveFileTo (from); }
        int getSizeInUnits() override { return 1; }
        juce::File from, to;
    };

    struct Result { int clips = 0, files = 0; juce::StringArray skipped; };

    /** Renames the clips (in timeline order, then track order) and, if asked, their files. Call inside an undo
        transaction; `sessionFolder` bounds which files may be renamed. */
    inline Result run (te::Edit& edit, juce::Array<te::Clip*> clips, const Rule& rule, const juce::File& sessionFolder)
    {
        Result res;
        auto* um = &edit.getUndoManager();
        std::stable_sort (clips.begin(), clips.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
        std::map<juce::String, juce::File> fileTo;      // original path -> new file
        for (int i = 0; i < clips.size(); ++i)
        {
            auto* c = clips[i];
            const auto name = apply (rule, c->getName(), i);
            if (name.isEmpty()) { res.skipped.add (c->getName() + ": the new name would be empty"); continue; }
            if (name != c->getName()) { c->setName (name); ++res.clips; }
            if (! rule.files) continue;
            auto* ac = dynamic_cast<te::AudioClipBase*> (c);
            if (ac == nullptr) continue;
            const auto file = ac->getSourceFileReference().getFile();
            if (! file.existsAsFile() || fileTo.count (file.getFullPathName())) continue;
            if (sessionFolder == juce::File() || ! file.isAChildOf (sessionFolder))
            {
                res.skipped.add (file.getFileName() + ": outside the session's folder, left as it is");
                continue;
            }
            auto dest = file.getSiblingFile (safeFileName (name) + file.getFileExtension());
            if (dest == file) continue;
            if (dest.exists()) dest = dest.getNonexistentSibling (true);
            if (! um->perform (new FileMove (file, dest)))
            {
                res.skipped.add (file.getFileName() + ": could not be renamed on disk");
                continue;
            }
            fileTo[file.getFullPathName()] = dest;
            ++res.files;
        }
        if (fileTo.empty()) return res;
        // every clip of the session that plays a renamed file follows it (the selection's and any other)
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    if (auto it = fileTo.find (ac->getSourceFileReference().getFile().getFullPathName()); it != fileTo.end())
                        ac->getSourceFileReference().setToFile (it->second, te::SourceFileReference::PathStyle::chooseBest, false);
        // and so does what was made of it: a warp, a process, the lists of regions, notes and layers
        session::forEachSource (edit.state, [&] (juce::ValueTree& v, const juce::Identifier& id)
        {
            const auto path = v[id].toString();
            if (id == te::IDs::source || path.isEmpty()) return;
            if (auto it = fileTo.find (te::SourceFileReference::findFileFromString (edit, path).getFullPathName()); it != fileTo.end())
                v.setProperty (id, id == tempo::warpSourceProp ? it->second.getFullPathName() : te::SourceFileReference::findPathFromFile (edit, it->second, true), um);
        });
        return res;
    }
}

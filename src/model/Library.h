#pragma once

#include <JuceHeader.h>
#include "Consolidate.h"

namespace te = tracktion;

/*  Build 51, row 1: the library layer. One store for named items (clip groups, track presets, mixer presets),
    so each kind is saved the same way and the .tki holds one format for them.

    An item has an id, a kind, a name, a creation date and a version, and holds its content as a ValueTree (the
    payload). Items live inside the session (TKLIBRARY in the edit). An item can be exported to a shared folder,
    as a .tkitem file with the audio it plays copied beside it, and imported into any session: its audio is copied
    into that session's Audio Files folder and the item points there, so it loads with no missing files.

    The audio an item plays is every "source" property in its payload (a clip's source file). */

namespace tonkori::library
{
    inline const juce::Identifier libType ("TKLIBRARY"), itemType ("LIBITEM"), idProp ("id"), kindProp ("kind"),
        nameProp ("name"), createdProp ("created"), versionProp ("version"), sourceProp ("source");
    inline constexpr int currentVersion = 1;
    inline const char* fileExtension = ".tkitem";

    inline juce::ValueTree list (te::Edit& e, bool create)
    {
        auto v = e.state.getChildWithName (libType);
        if (! v.isValid() && create) { v = juce::ValueTree (libType); e.state.appendChild (v, nullptr); }
        return v;
    }

    /** The session's items, of one kind or all. */
    inline juce::Array<juce::ValueTree> items (te::Edit& e, const juce::String& kind = {})
    {
        juce::Array<juce::ValueTree> r;
        for (auto v : list (e, false))
            if (v.hasType (itemType) && (kind.isEmpty() || v[kindProp].toString() == kind)) r.add (v);
        return r;
    }

    inline juce::ValueTree find (te::Edit& e, const juce::String& id)
    {
        for (auto v : items (e)) if (v[idProp].toString() == id) return v;
        return {};
    }

    inline juce::ValueTree payloadOf (const juce::ValueTree& item) { return item.getChild (0); }

    /** A new item holding a copy of `payload` (one undo step's change with the edit's undo manager). */
    inline juce::ValueTree add (te::Edit& e, const juce::String& kind, const juce::String& name, const juce::ValueTree& payload, juce::UndoManager* um)
    {
        juce::ValueTree v (itemType);
        v.setProperty (idProp, juce::Uuid().toString(), nullptr);
        v.setProperty (kindProp, kind, nullptr);
        v.setProperty (nameProp, name.isNotEmpty() ? name : "Untitled", nullptr);
        v.setProperty (createdProp, juce::Time::getCurrentTime().toISO8601 (true), nullptr);
        v.setProperty (versionProp, currentVersion, nullptr);
        v.appendChild (payload.createCopy(), nullptr);
        list (e, true).appendChild (v, um);
        return v;
    }

    inline void remove (te::Edit& e, juce::ValueTree item, juce::UndoManager* um)
    {
        if (auto l = list (e, false); l.isValid() && item.getParent() == l) l.removeChild (item, um);
    }

    /** The folder items are exported to and imported from: Settings can change it; by default
        Music/Tonkori DAW/Library. */
    inline juce::File& sharedFolderOverride() { static juce::File f; return f; }
    inline juce::File sharedFolder()
    {
        if (sharedFolderOverride() != juce::File()) return sharedFolderOverride();
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Tonkori DAW").getChildFile ("Library");
    }

    /** Every node of the payload that names a source file. */
    inline void visitSources (juce::ValueTree v, const std::function<void (juce::ValueTree&)>& fn)
    {
        if (v.hasProperty (sourceProp)) fn (v);
        for (auto c : v) visitSources (c, fn);
    }

    /** The audio files an item plays, found as the session would find them. */
    inline juce::Array<juce::File> filesOf (te::Edit& e, const juce::ValueTree& item)
    {
        juce::Array<juce::File> r;
        visitSources (payloadOf (item), [&] (juce::ValueTree& n)
        {
            const auto f = te::SourceFileReference::findFileFromString (e, n[sourceProp].toString());
            if (f != juce::File()) r.addIfNotAlreadyThere (f);
        });
        return r;
    }

    /** Writes the item to `folder` as <name>.tkitem, its audio copied into <name> Audio beside it (the item names
        them relative to itself). Returns the file, or none if it could not be written. */
    inline juce::File exportItem (te::Edit& e, const juce::ValueTree& item, const juce::File& folder)
    {
        if (! folder.createDirectory()) return {};
        const auto base = juce::File::createLegalFileName (item[nameProp].toString());
        const auto file = folder.getNonexistentChildFile (base, fileExtension, false);
        const auto audio = folder.getChildFile (file.getFileNameWithoutExtension() + " Audio");
        auto copy = item.createCopy();
        bool ok = true;
        visitSources (payloadOf (copy), [&] (juce::ValueTree& n)
        {
            const auto src = te::SourceFileReference::findFileFromString (e, n[sourceProp].toString());
            if (! src.existsAsFile()) { ok = false; return; }
            audio.createDirectory();
            auto dest = audio.getChildFile (src.getFileName());
            if (! dest.existsAsFile() && ! src.copyFileTo (dest)) { ok = false; return; }
            n.setProperty (sourceProp, dest.getRelativePathFrom (folder), nullptr);
        });
        if (! ok) return {};
        if (auto xml = copy.createXml(); xml == nullptr || ! xml->writeTo (file)) return {};
        return file;
    }

    /** Reads a .tkitem into the session: its audio is copied into the session's Audio Files folder and the item
        points there. Returns the new item, or an invalid tree with the reason in `error`. */
    inline juce::ValueTree importItem (te::Edit& e, const juce::File& file, juce::UndoManager* um, juce::String* error = nullptr)
    {
        auto fail = [&] (const juce::String& why) { if (error) *error = why; return juce::ValueTree(); };
        auto xml = juce::parseXML (file);
        if (xml == nullptr) return fail (file.getFileName() + " is not a library item");
        auto v = juce::ValueTree::fromXml (*xml);
        if (! v.hasType (itemType)) return fail (file.getFileName() + " is not a library item");
        if ((int) v[versionProp] > currentVersion) return fail (file.getFileName() + " was made by a newer Tonkori (version " + v[versionProp].toString() + ")");
        const auto folder = consolidate::audioFolder (e);
        bool ok = true;
        juce::String missing;
        visitSources (payloadOf (v), [&] (juce::ValueTree& n)
        {
            const auto src = file.getParentDirectory().getChildFile (n[sourceProp].toString());
            if (! src.existsAsFile()) { ok = false; missing = src.getFileName(); return; }
            auto dest = folder.getChildFile (src.getFileName());
            if (dest.existsAsFile() && dest.getSize() != src.getSize()) dest = folder.getNonexistentChildFile (src.getFileNameWithoutExtension(), src.getFileExtension(), false);
            if (! dest.existsAsFile() && ! src.copyFileTo (dest)) { ok = false; missing = src.getFileName(); return; }
            n.setProperty (sourceProp, dest.getFullPathName(), nullptr);
        });
        if (! ok) return fail ("The item's audio is missing: " + missing);
        v.setProperty (idProp, juce::Uuid().toString(), nullptr);       // a new item here, whatever it was elsewhere
        list (e, true).appendChild (v, um);
        return v;
    }
}

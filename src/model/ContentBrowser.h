#pragma once

#include <JuceHeader.h>
#include "Library.h"
#include "../util/NumberText.h"

/*  Build 52, default 2: the content browser and the global library.

    The library is one folder the owner chooses in Settings > Library (Music/Tonkori DAW/Library until then): audio,
    MIDI and library items (.tkitem: clip groups, track presets, mixer presets), in folders of the owner's own.
    Window > Content Browser shows it: a folder at a time, or every file beneath it whose name has the typed text.
    A file is used where it lies: the session refers to it and does not copy it (an item's audio too). File > Save a
    Copy with All Audio collects everything a session uses, library files included, beside the copy. */

namespace tonkori::content
{
    enum class Kind { folder, audio, midi, item, other };

    struct Entry
    {
        juce::File file;
        Kind kind = Kind::other;
        juce::String name;
        juce::String itemKind;          // a library item's kind (clipGroup, trackPreset, mixerPreset)
    };

    inline const juce::StringArray& audioExtensions()
    {
        static const juce::StringArray e { "wav", "wave", "bwf", "aif", "aiff", "aifc", "flac", "caf", "mp3", "m4a", "ogg", "opus", "dsf", "dff", "w64", "rf64" };
        return e;
    }

    inline Kind kindOf (const juce::File& f)
    {
        if (f.isDirectory()) return Kind::folder;
        const auto ext = f.getFileExtension().trimCharactersAtStart (".").toLowerCase();
        if (audioExtensions().contains (ext)) return Kind::audio;
        if (ext == "mid" || ext == "midi") return Kind::midi;
        if (("." + ext) == juce::String (library::fileExtension)) return Kind::item;
        return Kind::other;
    }

    inline Entry entryFor (const juce::File& f)
    {
        Entry e;
        e.file = f;
        e.kind = kindOf (f);
        e.name = e.kind == Kind::folder ? f.getFileName() : f.getFileNameWithoutExtension();
        if (e.kind == Kind::item)
            if (auto xml = juce::parseXMLIfTagMatches (f, library::itemType.toString())) e.itemKind = xml->getStringAttribute (library::kindProp.toString());
        return e;
    }

    inline juce::String kindName (const Entry& e)
    {
        switch (e.kind)
        {
            case Kind::folder: return "Folder";
            case Kind::audio:  return "Audio";
            case Kind::midi:   return "MIDI";
            case Kind::item:   return e.itemKind == "clipGroup" ? "Clip group" : e.itemKind == "trackPreset" ? "Track preset" : e.itemKind == "mixerPreset" ? "Mixer preset" : "Library item";
            case Kind::other:  break;
        }
        return {};
    }

    /** What the browser shows of a folder: with no text, its folders then its files (what Tonkori can use), by name;
        with text, every such file or folder beneath it whose name has the text (any case), up to `limit`. Hidden
        files and folders, and items' own audio folders, are left out. */
    inline std::vector<Entry> list (const juce::File& folder, const juce::String& text, int limit = 2000)
    {
        std::vector<Entry> out;
        auto usable = [] (const juce::File& f)
        {
            if (f.isHidden() || f.getFileName().startsWithChar ('.')) return false;
            if (f.isDirectory() && f.getFileName().endsWith (" Audio") && f.getSiblingFile (f.getFileName().dropLastCharacters (6) + library::fileExtension).existsAsFile()) return false;
            return kindOf (f) != Kind::other;
        };
        const auto t = text.trim();
        if (t.isEmpty())
        {
            auto all = folder.findChildFiles (juce::File::findFilesAndDirectories, false);
            std::vector<Entry> folders, files;
            for (auto& f : all) if (usable (f)) (f.isDirectory() ? folders : files).push_back (entryFor (f));
            auto byName = [] (const Entry& a, const Entry& b) { return a.name.compareNatural (b.name) < 0; };
            std::sort (folders.begin(), folders.end(), byName);
            std::sort (files.begin(), files.end(), byName);
            out = folders;
            out.insert (out.end(), files.begin(), files.end());
            return out;
        }
        for (const auto& it : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFilesAndDirectories))
        {
            const auto f = it.getFile();
            bool inside = true;                      // nothing inside hidden folders or items' audio
            for (auto p = f.getParentDirectory(); p != folder && p.isAChildOf (folder); p = p.getParentDirectory())
                if (! usable (p)) { inside = false; break; }
            if (! inside || ! usable (f)) continue;
            if (f.getFileName().containsIgnoreCase (t))
            {
                out.push_back (entryFor (f));
                if ((int) out.size() >= limit) break;
            }
        }
        std::sort (out.begin(), out.end(), [] (const Entry& a, const Entry& b) { return a.name.compareNatural (b.name) < 0; });
        return out;
    }

    /** "2.40 s, 48 kHz, stereo" (or the reason it cannot be read). */
    inline juce::String audioInfo (const juce::File& f, juce::AudioFormatManager& fm)
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        const double s = (double) r->lengthInSamples / r->sampleRate;
        const auto rate = r->sampleRate >= 1000 ? tonkori::numbers::fixed (r->sampleRate / 1000.0, r->sampleRate == std::floor (r->sampleRate / 1000.0) * 1000.0 ? 0 : 1) + " kHz" : tonkori::numbers::whole (r->sampleRate) + " Hz";
        const auto ch = r->numChannels == 1 ? juce::String ("mono") : r->numChannels == 2 ? juce::String ("stereo") : juce::String ((int) r->numChannels) + " ch";
        return (s < 60 ? juce::String (s, 2) + " s" : juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2)) + ", " + rate + ", " + ch;
    }
}

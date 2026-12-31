#pragma once

#include <JuceHeader.h>
#include "notes/Settle.h"
#include "notes/Voices.h"
#include "spectral/SpectralEdit.h"

/*  The notes of a clip, in the clip: its state holds the list, so they are saved, copied and undone with it, and the clip plays a file
    made from the recording and the notes (spectral/SpectralEdit.h's Keeper sees to that, after the regions and before the warp).

    A list is there from the first edit on. Until then the notes that were found are shown, and the clip plays its recording. Each note
    has a number of its own that stays with it, so what is selected stays selected, and a command can name it. */
namespace tonkori::notes
{
    inline const juce::Identifier noteType ("NOTE"), rootProp ("root"), scaleProp ("scale"), versionProp ("version"), engineProp ("engine"), kindProp ("kind"), voicesProp ("voices");

    constexpr int renderVersion = 1;                   // of how edits are made: files that were made another way are made again

    /** A number as a saved session gives it back: to a billionth. */
    inline double kept (double v) { return std::round (v * 1.0e9) / 1.0e9; }

    /** Points along a note as a line of numbers, and back. */
    inline juce::String written (const std::vector<std::pair<double, double>>& points)
    {
        juce::String s;
        for (auto& [x, y] : points) s << (s.isEmpty() ? "" : " ") << juce::String (x, 6) << " " << juce::String (y, 4);
        return s;
    }
    inline std::vector<std::pair<double, double>> pointsIn (const juce::String& s, double least, double most)
    {
        std::vector<std::pair<double, double>> v;
        const auto all = juce::StringArray::fromTokens (s, " ", {});
        for (int i = 0; i + 1 < all.size() && i < 20000; i += 2)
        {
            const double x = juce::jlimit (0.0, 1.0, all[i].getDoubleValue()), y = juce::jlimit (least, most, all[i + 1].getDoubleValue());
            if (v.empty() || x > v.back().first) v.push_back ({ x, y });
        }
        return v;
    }

    inline juce::ValueTree toState (const Note& n)
    {
        juce::ValueTree t (noteType);
        t.setProperty ("n", n.id, nullptr).setProperty ("s", kept (n.start), nullptr).setProperty ("e", kept (n.end), nullptr).setProperty ("c", kept (n.centre), nullptr)
         .setProperty ("f0", n.firstFrame, nullptr).setProperty ("f1", n.lastFrame, nullptr);
        if (n.pitchOffset != 0) t.setProperty ("po", kept (n.pitchOffset), nullptr);
        if (n.driftAmount != 1) t.setProperty ("da", kept (n.driftAmount), nullptr);
        if (n.modulationAmount != 1) t.setProperty ("ma", kept (n.modulationAmount), nullptr);
        if (n.formantShift != 0) t.setProperty ("fs", kept (n.formantShift), nullptr);
        if (n.gainDb != 0) t.setProperty ("g", kept (n.gainDb), nullptr);
        if (n.newStart >= 0) t.setProperty ("ns", kept (n.newStart), nullptr);
        if (n.newEnd >= 0) t.setProperty ("ne", kept (n.newEnd), nullptr);
        if (n.mute) t.setProperty ("m", true, nullptr);
        if (n.fadeIn > 0) t.setProperty ("fi", kept (n.fadeIn), nullptr);
        if (n.fadeOut > 0) t.setProperty ("fo", kept (n.fadeOut), nullptr);
        if (n.hissDb != 0) t.setProperty ("h", kept (n.hissDb), nullptr);
        if (n.glide >= 0) t.setProperty ("gl", kept (n.glide), nullptr);
        if (n.apart) t.setProperty ("ap", true, nullptr);
        if (n.copy) t.setProperty ("cp", true, nullptr);
        if (n.voice > 0) t.setProperty ("vc", n.voice, nullptr);
        if (n.seat != 0) t.setProperty ("st", kept (n.seat), nullptr);
        if (! n.inside.empty()) t.setProperty ("in", written (n.inside), nullptr);
        if (! n.drawn.empty()) t.setProperty ("dr", written (n.drawn), nullptr);
        return t;
    }

    inline Note noteFrom (const juce::ValueTree& t)
    {
        Note n;
        n.id = t["n"]; n.start = t["s"]; n.end = t["e"]; n.centre = t["c"]; n.firstFrame = t["f0"]; n.lastFrame = t["f1"];
        n.pitchOffset = juce::jlimit (-48.0, 48.0, (double) t.getProperty ("po", 0.0));
        n.driftAmount = juce::jlimit (-1.0, 2.0, (double) t.getProperty ("da", 1.0));
        n.modulationAmount = juce::jlimit (-1.0, 2.0, (double) t.getProperty ("ma", 1.0));
        n.formantShift = juce::jlimit (-24.0, 24.0, (double) t.getProperty ("fs", 0.0));
        n.gainDb = juce::jlimit (-120.0, 24.0, (double) t.getProperty ("g", 0.0));
        n.newStart = t.getProperty ("ns", -1.0); n.newEnd = t.getProperty ("ne", -1.0);
        n.mute = t["m"]; n.apart = t["ap"]; n.copy = t["cp"]; n.voice = juce::jmax (0, (int) t["vc"]);
        n.fadeIn = juce::jlimit (0.0, 60.0, (double) t.getProperty ("fi", 0.0)); n.fadeOut = juce::jlimit (0.0, 60.0, (double) t.getProperty ("fo", 0.0));
        n.hissDb = juce::jlimit (-60.0, 24.0, (double) t.getProperty ("h", 0.0));
        n.glide = juce::jlimit (-1.0, 0.5, (double) t.getProperty ("gl", -1.0));
        n.seat = juce::jlimit (-60.0, 60.0, (double) t.getProperty ("st", 0.0));
        n.inside = pointsIn (t["in"], 0.0, 1.0);
        for (size_t i = 1; i < n.inside.size();) if (n.inside[i].second <= n.inside[i - 1].second) n.inside.erase (n.inside.begin() + (std::ptrdiff_t) i); else ++i;      // (time does not go back)
        n.drawn = pointsIn (t["dr"], -60.0, 60.0);
        if (n.copy && (n.newStart < 0 || n.newEnd <= n.newStart)) { n.newStart = juce::jmax (0.0, n.newStart); n.newEnd = n.newStart + n.end - n.start; }
        return n;
    }

    /** The clip's list, or nothing. `layer`: that of one of its layers (its place among them, from 0; stems/LayerModel.h), whose notes are edited
        in that layer alone. */
    inline juce::ValueTree listOf (const te::Clip& c, int layer = -1)
    {
        return (layer < 0 ? c.state : c.state.getChildWithName (spectral::layersType).getChild (layer)).getChildWithName (spectral::notesType);
    }

    inline std::vector<Note> notesIn (const juce::ValueTree& list)
    {
        std::vector<Note> v;
        for (auto t : list) if (t.hasType (noteType)) v.push_back (noteFrom (t));
        inOrder (v);
        return v;
    }

    inline Scale scaleIn (const juce::ValueTree& list) { Scale s; s.root = juce::jlimit (0, 11, (int) list.getProperty (rootProp, s.root)); s.type = list.getProperty (scaleProp, s.type); return s; }

    /** What a list's notes are of: one voice at a time, or every voice of a chord (Voices.h). */
    enum class Kind { one, every };
    inline Kind kindIn (const juce::ValueTree& list) { return (int) list.getProperty (kindProp, 0) == 1 ? Kind::every : Kind::one; }

    /** Which finding of the voices a list's notes were written down from (`voicesVersion`; the first did not say). A note of every voice names its
        voice by its number, and another finding numbers them otherwise: see `notesFor`. */
    inline int voicesIn (const juce::ValueTree& list) { return (int) list.getProperty (voicesProp, 1); }
    inline bool ofOtherVoices (const juce::ValueTree& list) { return kindIn (list) == Kind::every && voicesIn (list) != voicesVersion; }

    inline Engine engineIn (const juce::ValueTree& list) { return (int) list.getProperty (engineProp, 0) == 1 ? Engine::voice : Engine::stretcher; }

    inline bool anyEdited (const std::vector<Note>& notes) { return std::any_of (notes.begin(), notes.end(), [] (const Note& n) { return n.edited() || n.copy; }); }

    /** Whether any note of a list is other than it was found, without reading them: what is as it was found is not written down. */
    inline bool anyEdited (const juce::ValueTree& list)
    {
        for (const auto& t : list)
            for (int i = 0; i < t.getNumProperties(); ++i)
                if (const auto name = t.getPropertyName (i).toString(); name != "n" && name != "s" && name != "e" && name != "c" && name != "f0" && name != "f1" && name != "st" && name != "ap" && name != "vc") return true;
        return false;
    }

    /** What a list asks for, as a line: all of its notes (where a moved note stops is its neighbour's doing), and all that is saved of each. */
    inline juce::String markOf (const juce::ValueTree& list)
    {
        juce::MemoryOutputStream s;
        s << detectorVersion << "|" << renderVersion << (engineIn (list) == Engine::voice ? "|voice 1" : "") << (kindIn (list) == Kind::every ? "|every " + juce::String (voicesIn (list)) : juce::String());
        for (auto& n : notesIn (list))
        {
            const auto t = toState (n);
            for (int i = 0; i < t.getNumProperties(); ++i) s << t.getPropertyName (i).toString() << "=" << t[t.getPropertyName (i)].toString() << ";";
            s << "|";
        }
        return s.toString();
    }

    /** Makes the clip's list what `notes` is. Only what differs is touched, so one Undo of many notes costs what was changed. `um` null: not a
        step of Undo. The list is made when there is none; `scale` goes into it when given. `layer`: as in listOf. */
    inline void setNotes (te::AudioClipBase& c, std::vector<Note> notes, juce::UndoManager* um, const Scale* scale = nullptr, int layer = -1)
    {
        number (notes);
        juce::ValueTree list;
        if (layer < 0) list = spectral::makeListOf (c, spectral::notesType, um);
        else if (auto l = c.state.getChildWithName (spectral::layersType).getChild (layer); l.isValid()) list = l.getOrCreateChildWithName (spectral::notesType, um);
        else return;
        if (scale != nullptr)
        {
            if ((int) list.getProperty (rootProp, -1) != scale->root) list.setProperty (rootProp, scale->root, um);
            if ((int) list.getProperty (scaleProp, -1) != scale->type) list.setProperty (scaleProp, scale->type, um);
        }
        if (! list.hasProperty (versionProp)) list.setProperty (versionProp, 1, um);
        std::map<int, juce::ValueTree> there;
        for (int i = list.getNumChildren(); --i >= 0;)
            if (auto t = list.getChild (i); t.hasType (noteType)) there[(int) t["n"]] = t;
        for (auto& n : notes)
        {
            const auto want = toState (n);
            const auto it = there.find (n.id);
            if (it == there.end()) { list.appendChild (want, um); continue; }
            auto t = it->second;
            for (int i = t.getNumProperties(); --i >= 0;) if (const auto name = t.getPropertyName (i); ! want.hasProperty (name)) t.removeProperty (name, um);
            for (int i = 0; i < want.getNumProperties(); ++i) if (const auto name = want.getPropertyName (i); ! t.hasProperty (name) || t[name] != want[name]) t.setProperty (name, want[name], um);
            there.erase (it);
        }
        for (auto& [id, t] : there) list.removeChild (t, um);
    }
}

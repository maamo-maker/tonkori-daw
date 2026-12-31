#pragma once

#include <JuceHeader.h>
#include "notes/NoteModel.h"

/*  The layers of a clip: what Find Layers took its recording apart into (drums, bass, vocals and so on, and the Rest, which is what none
    of them took), each with its own level, pan, mute and solo, inside the one clip.

    The list is in the clip's state, so it is saved, copied and undone with it. The clip plays a file made of the recording and the
    differences: for each layer, what it is to be less what it is. So with nothing changed there is no such file and the clip plays the
    recording itself; and a layer that is taken out is the recording less that layer, not a new mix of the others.

    It is the first thing that is done to a recording: the Spectral Editor's regions, the notes and the warp come after it
    (spectral/SpectralEdit.h's Keeper makes them all). */
namespace tonkori::layers
{
    inline const juce::Identifier layerType ("LAYER"), nameProp ("name"), fileProp ("file"), gainProp ("gain"), muteProp ("mute"), soloProp ("solo"), panProp ("pan"), cutsProp ("cuts"),
                                  startProp ("start"), markProp ("mark"), shownProp ("shown");

    /** A stretch of a layer at another level, in the recording's time: silent at -120 dB and under. */
    struct Cut
    {
        double from = 0, to = 0, gainDb = -120;
        bool operator== (const Cut& o) const { return from == o.from && to == o.to && gainDb == o.gainDb; }
    };

    struct Layer
    {
        juce::String name;
        juce::File file;                                             // its sound: stereo, at the recording's rate, from the list's `start` on
        double gainDb = 0, pan = 0;                                  // pan: -1 left, 1 right
        bool mute = false, solo = false;
        std::vector<Cut> cuts;                                       // in order, apart
        juce::ValueTree notes;                                       // its notes, when any of them is edited (notes/NoteModel.h): they are the first thing that is done to it
        juce::File sung;                                             // and then its sound with those, for `render`
    };

    struct Layers
    {
        double start = 0;                                            // where the files begin in the recording (s)
        juce::String mark;                                           // of the recording, and how it was taken apart
        std::vector<Layer> all;

        bool anySolo() const { return std::any_of (all.begin(), all.end(), [] (const Layer& l) { return l.solo; }); }
        bool heard (const Layer& l) const { return ! l.mute && (l.solo || ! anySolo()); }
        /** Whether the clip plays anything but its recording for them. */
        bool changed() const { return std::any_of (all.begin(), all.end(), [this] (const Layer& l) { return ! heard (l) || std::abs (l.gainDb) > 1.0e-6 || std::abs (l.pan) > 1.0e-6 || ! l.cuts.empty() || l.notes.isValid(); }); }
    };

    /** The clip's list, or nothing. */
    inline juce::ValueTree listOf (const te::Clip& c) { return c.state.getChildWithName (spectral::layersType); }

    inline juce::String written (const std::vector<Cut>& cuts)
    {
        juce::String s;
        for (auto& c : cuts) s << (s.isEmpty() ? "" : " ") << juce::String (c.from, 6) << " " << juce::String (c.to, 6) << " " << juce::String (c.gainDb, 2);
        return s;
    }

    inline Layers layersIn (te::Edit& edit, const juce::ValueTree& list)
    {
        Layers r;
        r.start = juce::jmax (0.0, (double) list.getProperty (startProp, 0.0));
        r.mark = list[markProp].toString();
        for (auto t : list)
        {
            if (! t.hasType (layerType)) continue;
            Layer l;
            l.name = t[nameProp].toString();
            l.file = te::SourceFileReference::findFileFromString (edit, t[fileProp].toString());
            l.gainDb = juce::jlimit (-120.0, 24.0, (double) t.getProperty (gainProp, 0.0));
            l.pan = juce::jlimit (-1.0, 1.0, (double) t.getProperty (panProp, 0.0));
            l.mute = t[muteProp]; l.solo = t[soloProp];
            if (const auto n = t.getChildWithName (spectral::notesType); notes::anyEdited (n)) l.notes = n;
            const auto n = juce::StringArray::fromTokens (t[cutsProp].toString(), " ", {});
            for (int i = 0; i + 2 < n.size(); i += 3)
                if (const Cut c { juce::jmax (0.0, n[i].getDoubleValue()), n[i + 1].getDoubleValue(), juce::jlimit (-120.0, 24.0, n[i + 2].getDoubleValue()) }; c.to > c.from && (l.cuts.empty() || c.from >= l.cuts.back().to)) l.cuts.push_back (c);
            r.all.push_back (l);
        }
        return r;
    }
    inline Layers of (te::AudioClipBase& c) { return layersIn (c.edit, listOf (c)); }

    /** Gives a clip its layers, all as they are: it sounds as before. */
    inline juce::ValueTree give (te::AudioClipBase& c, const Layers& l, juce::UndoManager* um)
    {
        auto list = spectral::makeListOf (c, spectral::layersType, um);
        list.removeAllChildren (um);
        list.setProperty (startProp, l.start, um);
        list.setProperty (markProp, l.mark, um);
        list.setProperty (shownProp, true, um);
        for (auto& x : l.all)
        {
            juce::ValueTree t (layerType);
            t.setProperty (nameProp, x.name, nullptr).setProperty (fileProp, te::SourceFileReference::findPathFromFile (c.edit, x.file, true), nullptr);
            list.appendChild (t, um);
        }
        return list;
    }

    /** One layer's settings, as one more step of whatever `um` is in the middle of. Only what differs is touched. */
    inline void set (te::AudioClipBase& c, int index, const Layer& l, juce::UndoManager* um)
    {
        auto t = listOf (c).getChild (index);
        if (! t.isValid()) return;
        const auto put = [&] (const juce::Identifier& name, const juce::var& v, bool usual)
        {
            if (usual) { if (t.hasProperty (name)) t.removeProperty (name, um); }
            else if (! t.hasProperty (name) || t[name] != v) t.setProperty (name, v, um);
        };
        put (gainProp, l.gainDb, l.gainDb == 0.0);
        put (panProp, l.pan, l.pan == 0.0);
        put (muteProp, true, ! l.mute);
        put (soloProp, true, ! l.solo);
        put (cutsProp, written (l.cuts), l.cuts.empty());
    }

    /** A stretch of a layer at another level: over what was said of it before. 0 dB: as it is. */
    inline void cut (Layer& l, double from, double to, double gainDb)
    {
        if (to <= from) return;
        std::vector<Cut> r;
        for (auto& c : l.cuts)
        {
            if (c.to <= from || c.from >= to) { r.push_back (c); continue; }
            if (c.from < from) r.push_back ({ c.from, from, c.gainDb });
            if (c.to > to) r.push_back ({ to, c.to, c.gainDb });
        }
        if (std::abs (gainDb) > 1.0e-6) r.push_back ({ from, to, gainDb });
        std::sort (r.begin(), r.end(), [] (const Cut& a, const Cut& b) { return a.from < b.from; });
        // two that meet at one level are one
        l.cuts.clear();
        for (auto& c : r) if (! l.cuts.empty() && std::abs (l.cuts.back().to - c.from) < 1.0e-6 && std::abs (l.cuts.back().gainDb - c.gainDb) < 1.0e-6) l.cuts.back().to = c.to; else l.cuts.push_back (c);
    }

    /** A mark of what the clip's layers ask for: another one, another file. */
    inline juce::String markOf (const juce::File& original, const Layers& l)
    {
        juce::MemoryOutputStream s;
        s << original.getFullPathName() << "|" << juce::String (original.getSize()) << "|" << l.mark << "|" << juce::String (l.start, 6) << "|1";
        for (auto& x : l.all) s << "|" << x.file.getFileName() << " " << (l.heard (x) ? juce::String (x.gainDb, 4) + " " + juce::String (x.pan, 4) + " " + written (x.cuts) + (x.notes.isValid() ? " " + notes::markOf (x.notes) : juce::String()) : juce::String ("-"));
        return juce::SHA256 (s.getData(), s.getDataSize()).toHexString().substring (0, 16);
    }

    /** The recording with its layers as they are asked for, as a file of 32-bit floats. Empty when it went well, else why not ("cancelled"). */
    juce::String render (const juce::File& original, const Layers&, const juce::File& to, juce::AudioFormatManager&, const std::function<bool (double)>& go);
}

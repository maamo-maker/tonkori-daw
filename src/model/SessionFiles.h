#pragma once
// Session file operations behind the File menu: backups, save a copy (with or without its
// media), templates, MIDI file import, importing tracks from another session, marker export,
// and the session's facts.

#include "../midi/Mpe.h"
#include "../engine/Power.h"
#include "BackupNames.h"
#include "Timecode.h"
#include <JuceHeader.h>

namespace te = tracktion;

namespace tonkori::session
{
    // (asked of the session itself: an EditFileOperations made only to ask owns a writing thread, and letting go of the last one
    // waits for it to end, up to a second. The menus ask this many times over, each time they are made)
    inline juce::File editFile (te::Edit& e) { return e.editFileRetriever ? e.editFileRetriever() : juce::File(); }

    /** An audio file as it is on disk now. The engine remembers what it found at each path: a file that was
        missing when a session pointed at it (an old session reopened, a drive not yet mounted) stays "unreadable"
        after it reappears, until the engine looks again. Importing looks again first. */
    inline te::AudioFile freshAudioFile (te::Engine& engine, const juce::File& f)
    {
        te::AudioFile file (engine, f);
        engine.getAudioFileManager().checkFileForChanges (file);
        return file;
    }

    //==============================================================================
    // Session files are "Name.tki" (XML). Sessions saved before build 21 end in .tracktionedit:
    // they open, and are converted to a .tki beside the original (which is kept).
    inline const juce::String extension { ".tki" };
    inline const juce::String legacyExtension { ".tracktionedit" };
    inline juce::String openPattern() { return "*.tki;*.tracktionedit"; }
    inline bool isSessionFile (const juce::File& f) { return f.hasFileExtension ("tki") || f.hasFileExtension ("tracktionedit"); }

    /** How many undo steps a session keeps (the owner's choice, 22 Dec 2026; the engine's own default is 30). */
    constexpr int undoSteps = 200;

    /** Sets a session's undo depth: past 1,000 units a step the oldest steps go, down to undoSteps (group 223). */
    inline void keepUndoSteps (te::Edit& edit)
    {
        edit.getUndoManager().setMaxNumberOfStoredUnits (1000 * undoSteps, undoSteps);
    }

    /** The most recently saved session in a folder (either extension), or none. */
    inline juce::File newestIn (const juce::File& dir)
    {
        juce::File best;
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, openPattern()))
            if (best == juce::File() || f.getLastModificationTime() > best.getLastModificationTime()) best = f;
        return best;
    }

    //==============================================================================
    // backups: every save keeps the previous version (like Pro Tools' Session File Backups)
    inline juce::File backupFolder (const juce::File& f) { return f.getParentDirectory().getChildFile ("Session File Backups"); }

    inline juce::Array<juce::File> backups (const juce::File& f)
    {
        return backupnames::list (backupFolder (f), f.getFileNameWithoutExtension(), f.getFileExtension());
    }

    inline void backupBeforeSave (const juce::File& f, int keep = 30)
    {
        if (! f.existsAsFile()) return;
        auto dir = backupFolder (f);
        dir.createDirectory();
        f.copyFileTo (backupnames::next (dir, f.getFileNameWithoutExtension(), f.getFileExtension()));
        auto list = backups (f);
        for (int i = keep; i < list.size(); ++i) list[i].deleteFile();
    }

    //==============================================================================
    /** What names a file in a session: what a clip plays, and what that was made from and can go back to: its recording under its
        layers, regions and notes, the layers themselves, what it played before a process or a warp. */
    inline bool namesFile (const juce::ValueTree& v, const juce::Identifier& id)
    {
        static const juce::Identifier warped ("tkWarpSource"), original ("original"), made ("made"), file ("file"), result ("result"),
                                      spectral ("TKSPECTRAL"), notes ("TKNOTES"), layers ("TKLAYERS"), layer ("LAYER"), process ("TKPROCESS");
        if (id == te::IDs::source || id == warped) return true;
        if (id == original) return v.hasType (spectral) || v.hasType (notes) || v.hasType (layers) || v.hasType (process);
        if (id == made)     return v.hasType (spectral) || v.hasType (notes) || v.hasType (layers);
        if (id == file)     return v.hasType (layer);
        return id == result && v.hasType (process);
    }

    /** Every audio file the session uses, with the property that points at it. */
    inline void forEachSource (juce::ValueTree v, const std::function<void (juce::ValueTree&, const juce::Identifier&)>& f)
    {
        for (int i = 0; i < v.getNumProperties(); ++i)
            if (const auto id = v.getPropertyName (i); namesFile (v, id)) f (v, id);
        for (auto c : v) forEachSource (c, f);
    }

    /** Points every audio reference that resolves to an existing file at its full path (without
        undo: it changes how the file is named, not which file). Used before the session moves to
        another folder, where paths relative to the old one would no longer resolve. */
    inline int makeSourcesAbsolute (te::Edit& edit)
    {
        int changed = 0;
        forEachSource (edit.state, [&] (juce::ValueTree& v, const juce::Identifier& id)
        {
            const auto src = v.getProperty (id).toString();
            if (src.isEmpty() || juce::File::isAbsolutePath (src)) return;
            const auto file = te::SourceFileReference::findFileFromString (edit, src);
            if (! file.existsAsFile()) return;
            v.setProperty (id, file.getFullPathName(), nullptr);
            ++changed;
        });
        return changed;
    }

    /** Writes the session to another file and keeps working on this one. With media, the audio is
        copied into "Audio Files" beside the copy and the copy points there (collect / consolidate). */
    inline bool saveCopy (te::Edit& edit, const juce::File& dest, bool withMedia, int* filesCopied = nullptr)
    {
        edit.flushState();
        auto copy = edit.state.createCopy();
        int copied = 0;
        auto mediaDir = dest.getParentDirectory().getChildFile ("Audio Files");
        std::map<juce::String, juce::String> done;
        forEachSource (copy, [&] (juce::ValueTree& v, const juce::Identifier& id)
        {
            const auto src = v.getProperty (id).toString();
            if (src.isEmpty()) return;
            const auto file = te::SourceFileReference::findFileFromString (edit, src);
            if (! file.existsAsFile()) return;
            if (! withMedia) { v.setProperty (id, file.getFullPathName(), nullptr); return; }
            auto it = done.find (file.getFullPathName());
            if (it == done.end())
            {
                mediaDir.createDirectory();
                auto target = mediaDir.getChildFile (file.getFileName());
                if (target.exists() && ! target.hasIdenticalContentTo (file)) target = target.getNonexistentSibling();
                if (! target.exists()) { file.copyFileTo (target); ++copied; }
                it = done.emplace (file.getFullPathName(), target.getFullPathName()).first;
            }
            v.setProperty (id, it->second, nullptr);
        });
        if (filesCopied) *filesCopied = copied;
        if (auto xml = copy.createXml()) return xml->writeTo (dest);
        return false;
    }

    //==============================================================================
    // templates: the tracks, routing, plug-ins, tempo and metre, without clips
    inline juce::File templatesFolder()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Tonkori DAW").getChildFile ("Templates");
        d.createDirectory();
        return d;
    }

    inline juce::Array<juce::File> templates()
    {
        auto list = templatesFolder().findChildFiles (juce::File::findFiles, false, openPattern());
        list.sort();
        return list;
    }

    inline void stripClips (juce::ValueTree v)
    {
        for (int i = v.getNumChildren(); --i >= 0;)
        {
            auto c = v.getChild (i);
            const auto t = c.getType().toString();
            if (t.endsWithIgnoreCase ("CLIP") || t == "MARKERCLIP") v.removeChild (i, nullptr);
            else stripClips (c);
        }
    }

    inline bool saveTemplate (te::Edit& edit, const juce::File& dest)
    {
        edit.flushState();
        auto copy = edit.state.createCopy();
        stripClips (copy);
        if (auto xml = copy.createXml()) return xml->writeTo (dest);
        return false;
    }

    /** A new session from a template: a fresh copy with new IDs. */
    inline bool newFromTemplate (const juce::File& templ, const juce::File& dest)
    {
        if (! templ.existsAsFile()) return false;
        return templ.copyFileTo (dest);
    }

    //==============================================================================
    /** A track that plays MIDI: it holds MIDI clips, or it holds no audio and has an instrument. */
    inline bool isMidiTrack (te::AudioTrack& t)
    {
        bool midi = false, audio = false;
        for (auto* c : t.getClips())
        {
            if (dynamic_cast<te::MidiClip*> (c) != nullptr) midi = true;
            else if (dynamic_cast<te::AudioClipBase*> (c) != nullptr) audio = true;
        }
        if (midi) return true;
        if (audio) return false;
        for (auto* p : t.pluginList.getPlugins())
            if (p->isSynth()) return true;
        return false;
    }

    /** A MIDI file read once: one list per track in the file, with its tempo and metre. */
    struct MidiFileContent
    {
        juce::OwnedArray<te::MidiList> lists;
        juce::Array<bool> mpe;                      // per list: an MPE controller's track (Build 52), played as MPE
        juce::Array<te::BeatPosition> tempoBeats;
        juce::Array<double> bpms;
        juce::Array<int> nums, dens;
        te::BeatDuration songLength;

        bool read (const juce::File& file)
        {
            if (! te::MidiList::readSeparateTracksFromFile (file, lists, tempoBeats, bpms, nums, dens, songLength, false)) return false;
            mpe.clear();
            for (int i = 0; i < lists.size(); ++i) mpe.add (false);
            // a track played on an MPE controller: one list whose notes carry their own expression, not one per channel
            juce::MidiFile mf;
            if (juce::FileInputStream in (file); in.openedOk() && mf.readFrom (in) && tonkori::mpe::fileHasMpe (mf))
            {
                tonkori::mpe::TrackLists read;
                if (tonkori::mpe::readFile (file, read, songLength))
                {
                    lists.clear();
                    mpe.clear();
                    for (int i = 0; i < read.lists.size(); ++i) { mpe.add (read.mpe[i]); lists.add (read.lists[i]); }
                    read.lists.clear (false);
                }
            }
            for (int i = lists.size(); --i >= 0;)
                if (lists[i]->getNumNotes() == 0 && lists[i]->getControllerEvents().isEmpty()) { lists.remove (i); mpe.remove (i); }
            return true;
        }

        void adoptTempo (te::Edit& edit) const
        {
            auto& ts = edit.tempoSequence;
            if (bpms.isEmpty()) return;
            if (auto* t0 = ts.getTempo (0)) t0->setBpm (bpms[0]);
            if (auto* s0 = ts.getTimeSig (0); s0 != nullptr && ! nums.isEmpty()) { s0->numerator = nums[0]; s0->denominator = dens[0]; }
            for (int i = 1; i < bpms.size(); ++i) ts.insertTempo (tempoBeats[i], bpms[i], 0.0f);
        }

        /** The list's notes as a MIDI clip on the track at `at`, whole bars long (at least the file's own length). */
        te::MidiClip* place (te::Edit& edit, te::AudioTrack& track, const te::MidiList& list, te::TimePosition at, const juce::String& name) const
        {
            auto& ts = edit.tempoSequence;
            const auto startBeat = ts.toBeats (at);
            double lastBeat = 0;
            for (auto* n : list.getNotes()) lastBeat = juce::jmax (lastBeat, n->getEndBeat().inBeats());
            const auto len = juce::jmax (songLength.inBeats(), std::ceil (lastBeat / 4.0) * 4.0, 1.0);
            auto clip = track.insertMIDIClip (name, { at, ts.toTime (startBeat + te::BeatDuration::fromBeats (len)) }, nullptr);
            if (clip == nullptr) return nullptr;
            clip->getSequence().copyFrom (list, nullptr);
            if (mpe[lists.indexOf (&list)]) clip->setMPEMode (true);
            return clip.get();
        }

        juce::String nameOf (const te::MidiList& l, const juce::File& file) const
        {
            return l.getImportedMidiTrackName().isNotEmpty() ? l.getImportedMidiTrackName() : file.getFileNameWithoutExtension();
        }
    };

    /** Standard MIDI file: one track (with an instrument) per MIDI track in the file, after the last track. */
    inline int importMidiFile (te::Edit& edit, const juce::File& file, te::TimePosition at, bool adoptTempo,
                               std::function<void (te::AudioTrack&)> addInstrument)
    {
        MidiFileContent content;
        if (! content.read (file)) return 0;
        if (adoptTempo) content.adoptTempo (edit);
        int made = 0;
        for (auto* l : content.lists)
        {
            auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), nullptr);
            if (track == nullptr) continue;
            track->setName (content.nameOf (*l, file));
            if (content.place (edit, *track, *l, at, track->getName()) == nullptr) continue;
            if (addInstrument) addInstrument (*track);
            ++made;
        }
        return made;
    }

    /** A MIDI file dropped onto a track. Onto a MIDI track (or one the caller says may take it, such as a new session's
        empty track): the file's first track goes on it, where it was dropped. Onto an audio track: on a new MIDI track
        right under it. Any further tracks in the file go on new tracks under those. `addInstrument` is called for each
        track given notes that has no instrument yet. Returns the clips placed; `last` is the last track given notes. */
    inline int importMidiFileOnto (te::Edit& edit, const juce::File& file, te::TimePosition at, te::AudioTrack& dropTarget,
                                   bool targetMayTakeIt, std::function<void (te::AudioTrack&)> addInstrument,
                                   te::AudioTrack** last = nullptr)
    {
        MidiFileContent content;
        if (! content.read (file) || content.lists.isEmpty()) return 0;
        auto hasInstrument = [] (te::AudioTrack& t) { for (auto* p : t.pluginList.getPlugins()) if (p->isSynth()) return true; return false; };
        int made = 0;
        te::Track* after = &dropTarget;
        for (int i = 0; i < content.lists.size(); ++i)
        {
            auto& l = *content.lists[i];
            te::AudioTrack* track = nullptr;
            if (i == 0 && (targetMayTakeIt || isMidiTrack (dropTarget))) track = &dropTarget;
            else
            {
                auto made = edit.insertNewAudioTrack (te::TrackInsertPoint (after->getParentTrack(), after), nullptr);
                if (made == nullptr) continue;
                made->setName (content.nameOf (l, file));
                track = made.get();
            }
            after = track;
            if (content.place (edit, *track, l, at, content.nameOf (l, file)) == nullptr) continue;
            if (addInstrument && ! hasInstrument (*track)) addInstrument (*track);
            if (last != nullptr) *last = track;
            ++made;
        }
        return made;
    }

    //==============================================================================
    /** Copies the tracks of another session (with their clips, plug-ins and automation) into this one. */
    inline int importTracks (te::Edit& edit, const juce::File& otherFile)
    {
        auto other = te::loadEditFromFile (edit.engine, otherFile, te::Edit::forExamining);
        if (other == nullptr) return 0;
        other->flushState();
        int n = 0;
        for (auto* t : te::getAudioTracks (*other))
        {
            auto v = t->state.createCopy();
            // point clips at absolute paths (the other session's relative paths would not resolve here)
            forEachSource (v, [&] (juce::ValueTree& node, const juce::Identifier& id)
            {
                const auto f = te::SourceFileReference::findFileFromString (*other, node.getProperty (id).toString());
                if (f.existsAsFile()) node.setProperty (id, f.getFullPathName(), nullptr);
            });
            te::EditItemID::remapIDs (v, nullptr, edit);
            if (edit.insertTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), v, nullptr) != nullptr) ++n;
        }
        return n;
    }

    //==============================================================================
    inline juce::String csvField (juce::String s)
    {
        return s.containsAnyOf (",\"\n") ? "\"" + s.replace ("\"", "\"\"") + "\"" : s;
    }

    /** Markers as CSV: number, name, bars|beats, timecode (the session's own rate and start, as the counter shows it),
        seconds, length. */
    inline bool exportMarkersCsv (te::Edit& edit, const juce::File& dest, juce::PropertiesFile* props = nullptr)
    {
        juce::String out = "#,Name,Bar|Beat,Timecode,Seconds,Length (s)\n";
        int i = 0;
        auto& ts = edit.tempoSequence;
        for (auto* m : edit.getMarkerManager().getMarkers())
        {
            const auto t = m->getPosition().getStart();
            const auto bb = ts.toBarsAndBeats (t);
            const double sec = t.inSeconds();
            out << ++i << "," << csvField (m->getName()) << "," << (bb.bars + 1) << "|" << (bb.getWholeBeats() + 1) << ","
                << tonkori::tc::format (edit, t, props) << "," << juce::String (sec, 3) << ","
                << juce::String (m->getPosition().getLength().inSeconds(), 3) << "\n";
        }
        return dest.replaceWithText (out);
    }

    /** Tracks and clips as text (a simple edit list: track, clip, source, in, out, offset, gain). */
    inline bool exportClipList (te::Edit& edit, const juce::File& dest)
    {
        juce::String out = "Track,Clip,Source,Start (s),End (s),Source offset (s),Gain (dB)\n";
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
            {
                juce::String src, gain;
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) { src = ac->getOriginalFile().getFileName(); gain = juce::String (ac->getGainDB(), 2); }
                else if (dynamic_cast<te::MidiClip*> (c)) src = "(MIDI)";
                const auto p = c->getPosition();
                out << csvField (t->getName()) << "," << csvField (c->getName()) << "," << csvField (src) << "," << juce::String (p.getStart().inSeconds(), 4) << ","
                    << juce::String (p.getEnd().inSeconds(), 4) << "," << juce::String (p.getOffset().inSeconds(), 4) << "," << gain << "\n";
            }
        return dest.replaceWithText (out);
    }

    //==============================================================================
    /** Facts about the session, for Session Info. */
    inline juce::String info (te::Edit& edit, double deviceRate, juce::PropertiesFile* props = nullptr)
    {
        const auto f = editFile (edit);
        int audioClips = 0, midiClips = 0, tracks = 0, plugins = 0;
        std::set<juce::String> files;
        juce::int64 bytes = 0;
        for (auto* t : te::getAudioTracks (edit))
        {
            ++tracks;
            for (auto* p : t->pluginList) if (tonkori::power::isUserPlugin (p)) ++plugins;      // (not the fader, the meter and the sends every track has)
            for (auto* c : t->getClips())
            {
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    ++audioClips;
                    const auto of = ac->getOriginalFile();
                    if (files.insert (of.getFullPathName()).second) bytes += of.getSize();
                }
                if (dynamic_cast<te::MidiClip*> (c)) ++midiClips;
            }
        }
        auto& ts = edit.tempoSequence;
        juce::String s;
        s << "Session: " << f.getFileNameWithoutExtension() << "\n"
          << "File: " << f.getFullPathName() << "\n"
          << "Saved: " << (f.existsAsFile() ? f.getLastModificationTime().toString (true, true) : juce::String ("not yet")) << "\n\n"
          << "Length: " << juce::String (edit.getLength().inSeconds(), 1) << " s\n"
          << "Tempo: " << juce::String (ts.getTempo (0) ? ts.getTempo (0)->getBpm() : 120.0, 2) << " BPM"
          << (ts.getNumTempos() > 1 ? " (" + juce::String (ts.getNumTempos()) + " tempo changes)" : juce::String()) << "\n"
          << "Metre: " << ts.getTimeSig (0)->getStringTimeSig() << (ts.getNumTimeSigs() > 1 ? " (with changes)" : "") << "\n"
          << "Timecode: " << tonkori::tc::rateOf (edit, props).name << " fps, from " << tonkori::tc::format (edit, te::TimePosition(), props) << "\n"
          << "Audio device: " << juce::String (deviceRate / 1000.0, 1) << " kHz\n\n"
          << "Tracks: " << tracks << "   Plug-ins on tracks: " << plugins << "\n"
          << "Audio clips: " << audioClips << " from " << (int) files.size() << " files (" << juce::File::descriptionOfSizeInBytes (bytes) << ")\n"
          << "MIDI clips: " << midiClips << "\n"
          << "Markers: " << edit.getMarkerManager().getMarkers().size() << "\n"
          << "Backups kept: " << backups (f).size() << "\n";
        return s;
    }
}

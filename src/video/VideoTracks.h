#pragma once

#include <JuceHeader.h>
#include "Video.h"

namespace te = tracktion;

/*  Build 57: video tracks, each with playlists of video clips.

    The session holds any number of video tracks (TKVIDEOTRACKS in the edit). A track has playlists, one of them
    active (Pro Tools' and Pyramix's alternate takes of a picture edit); a playlist has clips, each a stretch of a
    video file: where it sits on the timeline (start), where it starts in the file (in), its length. Clips on one
    track may come from files of any codec: each clip's file is decoded by its own decoder.

    A track can be a satellite track: its picture is played elsewhere (a video satellite machine following the
    session's timecode, or media not on this computer). Tonkori keeps its clips and edits, decodes nothing for it
    and shows a slate with the clip name and the source timecode instead. A clip whose file is missing is offline in
    the same way until it is relinked.

    Every change goes through the undo manager it is given. The session's first picture (SessionVideo, Build 22's
    picture track) becomes track V1's first clip when the session first opens its video tracks, and V1's first clip
    is mirrored back to it, so the picture row in the arrange window, the video window and Export Video still show it. */

namespace tonkori::video::tracks
{
    inline const juce::Identifier rootType ("TKVIDEOTRACKS"), trackType ("TKVTRACK"), playlistType ("TKVPLAYLIST"), clipType ("TKVCLIP");

    struct Clip
    {
        juce::String id, name;
        juce::File file;
        double start = 0, in = 0, length = 0;      // timeline seconds; seconds into the file; seconds
        double sourceLength = 0;                   // the file's duration, which bounds trims (0: unknown)
        double end() const { return start + length; }
    };

    struct Playlist
    {
        juce::String name;
        std::vector<Clip> clips;                   // sorted by start, never overlapping
    };

    struct Track
    {
        juce::String id, name;
        int active = 0;
        bool satellite = false, mute = false;
        std::vector<Playlist> playlists;
        const Playlist* current() const { return playlists.empty() ? nullptr : &playlists[(size_t) juce::jlimit (0, (int) playlists.size() - 1, active)]; }
    };

    //==============================================================================
    inline juce::ValueTree root (te::Edit& e, bool create = false, juce::UndoManager* um = nullptr)
    {
        auto r = e.state.getChildWithName (rootType);
        if (! r.isValid() && create) { r = juce::ValueTree (rootType); e.state.appendChild (r, um); }
        return r;
    }
    inline juce::ValueTree root (const te::Edit& e) { return e.state.getChildWithName (rootType); }

    inline Clip clipFrom (const juce::ValueTree& c)
    {
        Clip x;
        x.id = c["id"].toString(); x.name = c["name"].toString();
        x.file = juce::File (c["file"].toString());
        x.start = (double) c["start"]; x.in = (double) c["in"]; x.length = (double) c["length"];
        x.sourceLength = (double) c.getProperty ("sourceLength", 0.0);
        return x;
    }

    inline std::vector<Track> read (const te::Edit& e)
    {
        std::vector<Track> out;
        for (const auto& t : root (e))
        {
            if (! t.hasType (trackType)) continue;
            Track tr;
            tr.id = t["id"].toString(); tr.name = t["name"].toString();
            tr.active = (int) t.getProperty ("active", 0);
            tr.satellite = (bool) t.getProperty ("satellite", false);
            tr.mute = (bool) t.getProperty ("mute", false);
            for (const auto& p : t)
            {
                if (! p.hasType (playlistType)) continue;
                Playlist pl;
                pl.name = p["name"].toString();
                for (const auto& c : p) if (c.hasType (clipType)) pl.clips.push_back (clipFrom (c));
                std::sort (pl.clips.begin(), pl.clips.end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
                tr.playlists.push_back (std::move (pl));
            }
            out.push_back (std::move (tr));
        }
        return out;
    }

    inline juce::ValueTree findTrack (te::Edit& e, const juce::String& id)
    {
        for (const auto& t : root (e)) if (t.hasType (trackType) && t["id"].toString() == id) return t;
        return {};
    }

    inline juce::ValueTree activePlaylist (const juce::ValueTree& track)
    {
        int i = 0;
        const int active = (int) track.getProperty ("active", 0);
        juce::ValueTree first;
        for (const auto& p : track)
            if (p.hasType (playlistType)) { if (! first.isValid()) first = p; if (i++ == active) return p; }
        return first;
    }

    inline juce::ValueTree findClip (te::Edit& e, const juce::String& clipId)
    {
        for (const auto& t : root (e))
            for (const auto& p : t)
                for (const auto& c : p)
                    if (c.hasType (clipType) && c["id"].toString() == clipId) return c;
        return {};
    }

    inline juce::String newId() { return juce::Uuid().toString().substring (0, 12); }

    //==============================================================================
    /** Adds a video track with one empty playlist; returns its id. */
    inline juce::String addTrack (te::Edit& e, const juce::String& name, juce::UndoManager* um)
    {
        auto r = root (e, true, um);
        juce::ValueTree t (trackType);
        const auto id = newId();
        int n = 0;
        for (const auto& c : r) n += c.hasType (trackType) ? 1 : 0;
        t.setProperty ("id", id, nullptr);
        t.setProperty ("name", name.isNotEmpty() ? name : "V" + juce::String (n + 1), nullptr);
        t.setProperty ("active", 0, nullptr);
        juce::ValueTree p (playlistType);
        p.setProperty ("name", "Main", nullptr);
        t.appendChild (p, nullptr);
        r.appendChild (t, um);
        return id;
    }

    inline void removeTrack (te::Edit& e, const juce::String& trackId, juce::UndoManager* um)
    {
        auto t = findTrack (e, trackId);
        if (t.isValid()) t.getParent().removeChild (t, um);
    }

    /** Removes what lies in [from, to) of a playlist: clips inside go, clips across are trimmed or split. */
    inline void clearRange (juce::ValueTree playlist, double from, double to, juce::UndoManager* um, const juce::String& keepId = {})
    {
        if (to <= from) return;
        for (int i = playlist.getNumChildren(); --i >= 0;)
        {
            auto c = playlist.getChild (i);
            if (! c.hasType (clipType) || c["id"].toString() == keepId) continue;
            const double s = (double) c["start"], len = (double) c["length"], en = s + len, in = (double) c["in"];
            if (en <= from + 1e-9 || s >= to - 1e-9) continue;
            if (s >= from - 1e-9 && en <= to + 1e-9) { playlist.removeChild (c, um); continue; }
            if (s < from && en > to)
            {
                // across both ends: the left part stays, a copy keeps the right part
                auto right = c.createCopy();
                right.setProperty ("id", newId(), nullptr);
                right.setProperty ("start", to, nullptr);
                right.setProperty ("in", in + (to - s), nullptr);
                right.setProperty ("length", en - to, nullptr);
                c.setProperty ("length", from - s, um);
                playlist.appendChild (right, um);
                continue;
            }
            if (s < from) c.setProperty ("length", from - s, um);
            else
            {
                c.setProperty ("in", in + (to - s), um);
                c.setProperty ("start", to, um);
                c.setProperty ("length", en - to, um);
            }
        }
    }

    /** Places a stretch of `file` on the track's active playlist, over whatever was there; returns the clip's id. */
    inline juce::String addClip (te::Edit& e, const juce::String& trackId, const juce::File& file, double start, double in, double length,
                                 double sourceLength, juce::UndoManager* um)
    {
        auto t = findTrack (e, trackId);
        auto p = activePlaylist (t);
        if (! p.isValid() || length <= 0) return {};
        clearRange (p, start, start + length, um);
        juce::ValueTree c (clipType);
        const auto id = newId();
        c.setProperty ("id", id, nullptr);
        c.setProperty ("name", file.getFileNameWithoutExtension(), nullptr);
        c.setProperty ("file", file.getFullPathName(), nullptr);
        c.setProperty ("start", start, nullptr);
        c.setProperty ("in", in, nullptr);
        c.setProperty ("length", length, nullptr);
        if (sourceLength > 0) c.setProperty ("sourceLength", sourceLength, nullptr);
        p.appendChild (c, um);
        return id;
    }

    //==============================================================================
    // Editing: each is one undoable step when the caller begins a transaction first.

    /** Moves a clip to a new start, over whatever is there. */
    inline bool moveClip (te::Edit& e, const juce::String& clipId, double newStart, juce::UndoManager* um)
    {
        auto c = findClip (e, clipId);
        if (! c.isValid()) return false;
        newStart = juce::jmax (0.0, newStart);
        clearRange (c.getParent(), newStart, newStart + (double) c["length"], um, clipId);
        c.setProperty ("start", newStart, um);
        return true;
    }

    /** Moves a clip by whole frames at `fps`. */
    inline bool nudge (te::Edit& e, const juce::String& clipId, int frames, double fps, juce::UndoManager* um)
    {
        auto c = findClip (e, clipId);
        if (! c.isValid() || fps <= 0) return false;
        return moveClip (e, clipId, (double) c["start"] + frames / fps, um);
    }

    /** Moves a clip's left edge (its content stays where it is on the timeline), within its file. */
    inline bool trimStart (te::Edit& e, const juce::String& clipId, double newStart, juce::UndoManager* um)
    {
        auto c = findClip (e, clipId);
        if (! c.isValid()) return false;
        const double s = (double) c["start"], in = (double) c["in"], en = s + (double) c["length"];
        newStart = juce::jlimit (juce::jmax (0.0, s - in), en - 1e-3, newStart);
        if (newStart < s) clearRange (c.getParent(), newStart, s, um, clipId);
        c.setProperty ("in", in + (newStart - s), um);
        c.setProperty ("start", newStart, um);
        c.setProperty ("length", en - newStart, um);
        return true;
    }

    /** Moves a clip's right edge, within its file. */
    inline bool trimEnd (te::Edit& e, const juce::String& clipId, double newEnd, juce::UndoManager* um)
    {
        auto c = findClip (e, clipId);
        if (! c.isValid()) return false;
        const double s = (double) c["start"], in = (double) c["in"], src = (double) c.getProperty ("sourceLength", 0.0);
        const double maxEnd = src > 0 ? s + (src - in) : 1e12;
        newEnd = juce::jlimit (s + 1e-3, maxEnd, newEnd);
        const double en = s + (double) c["length"];
        if (newEnd > en) clearRange (c.getParent(), en, newEnd, um, clipId);
        c.setProperty ("length", newEnd - s, um);
        return true;
    }

    /** Splits a clip at timeline time `at`; returns the right part's id. */
    inline juce::String split (te::Edit& e, const juce::String& clipId, double at, juce::UndoManager* um)
    {
        auto c = findClip (e, clipId);
        if (! c.isValid()) return {};
        const double s = (double) c["start"], len = (double) c["length"], in = (double) c["in"];
        if (at <= s + 1e-6 || at >= s + len - 1e-6) return {};
        auto right = c.createCopy();
        const auto id = newId();
        right.setProperty ("id", id, nullptr);
        right.setProperty ("start", at, nullptr);
        right.setProperty ("in", in + (at - s), nullptr);
        right.setProperty ("length", s + len - at, nullptr);
        c.setProperty ("length", at - s, um);
        c.getParent().appendChild (right, um);
        return id;
    }

    inline bool deleteClip (te::Edit& e, const juce::String& clipId, juce::UndoManager* um)
    {
        auto c = findClip (e, clipId);
        if (! c.isValid()) return false;
        c.getParent().removeChild (c, um);
        return true;
    }

    /** A new playlist on the track (empty, or a copy of the active one), made active; returns its index. */
    inline int newPlaylist (te::Edit& e, const juce::String& trackId, const juce::String& name, bool duplicate, juce::UndoManager* um)
    {
        auto t = findTrack (e, trackId);
        if (! t.isValid()) return -1;
        juce::ValueTree p (playlistType);
        if (duplicate)
        {
            p = activePlaylist (t).createCopy();
            for (auto c : p) c.setProperty ("id", newId(), nullptr);
        }
        int count = 0;
        for (const auto& x : t) count += x.hasType (playlistType) ? 1 : 0;
        p.setProperty ("name", name.isNotEmpty() ? name : (duplicate ? activePlaylist (t)["name"].toString() + " copy" : "Playlist " + juce::String (count + 1)), nullptr);
        t.appendChild (p, um);
        t.setProperty ("active", count, um);
        return count;
    }

    inline void setActivePlaylist (te::Edit& e, const juce::String& trackId, int index, juce::UndoManager* um)
    {
        auto t = findTrack (e, trackId);
        if (t.isValid()) t.setProperty ("active", juce::jmax (0, index), um);
    }

    inline void setSatellite (te::Edit& e, const juce::String& trackId, bool on, juce::UndoManager* um) { auto t = findTrack (e, trackId); if (t.isValid()) t.setProperty ("satellite", on, um); }
    inline void setMute (te::Edit& e, const juce::String& trackId, bool on, juce::UndoManager* um)      { auto t = findTrack (e, trackId); if (t.isValid()) t.setProperty ("mute", on, um); }
    inline void rename (te::Edit& e, const juce::String& trackId, const juce::String& name, juce::UndoManager* um) { auto t = findTrack (e, trackId); if (t.isValid()) t.setProperty ("name", name, um); }

    /** Points every clip of `from` at `to` (a moved or reconnected file); returns how many. */
    inline int relink (te::Edit& e, const juce::File& from, const juce::File& to, juce::UndoManager* um)
    {
        int n = 0;
        for (const auto& t : root (e))
            for (const auto& p : t)
                for (auto c : p)
                    if (c.hasType (clipType) && juce::File (c["file"].toString()) == from) { c.setProperty ("file", to.getFullPathName(), um); ++n; }
        return n;
    }

    //==============================================================================
    /** What a track shows at timeline time t. */
    struct At
    {
        enum class What { nothing, picture, offline, satellite, muted };
        What what = What::nothing;
        Clip clip;
        double source = 0;                 // seconds into the clip's file
    };

    inline At resolve (const Track& track, double t)
    {
        At a;
        const auto* p = track.current();
        if (p == nullptr) return a;
        for (const auto& c : p->clips)
            if (t >= c.start - 1e-9 && t < c.end() - 1e-9)
            {
                a.clip = c;
                a.source = c.in + (t - c.start);
                if (track.mute) a.what = At::What::muted;
                else if (track.satellite) a.what = At::What::satellite;
                else if (! c.file.existsAsFile() && ! c.file.getFileName().contains ("%")) a.what = At::What::offline;
                else a.what = At::What::picture;
                return a;
            }
        return a;
    }

    /** The end of the last clip of any track's active playlist. */
    inline double end (const std::vector<Track>& tracks)
    {
        double e = 0;
        for (auto& t : tracks) if (auto* p = t.current()) for (auto& c : p->clips) e = juce::jmax (e, c.end());
        return e;
    }

    //==============================================================================
    /** Brings Build 22's single picture in as V1 (once), so older sessions open with their video on a track. */
    inline void adoptSessionVideo (te::Edit& e, double durationSeconds, juce::UndoManager* um)
    {
        if (root (e).isValid()) return;
        const auto sv = SessionVideo::get (e);
        root (e, true, um);
        if (sv.file == juce::File() || durationSeconds <= 0) return;
        const auto id = addTrack (e, "V1", um);
        addClip (e, id, sv.file, sv.start, 0.0, durationSeconds, durationSeconds, um);
    }

    /** Mirrors V1's first clip into SessionVideo (the picture row, the video window and Export Video read it). */
    inline void mirrorToSessionVideo (te::Edit& e)
    {
        const auto tracks = read (e);
        auto sv = SessionVideo::get (e);
        const Clip* first = nullptr;
        if (! tracks.empty()) if (auto* p = tracks.front().current()) if (! p->clips.empty()) first = &p->clips.front();
        if (first == nullptr) { if (sv.file != juce::File()) SessionVideo::clear (e); return; }
        const double start = first->start - first->in;
        if (sv.file == first->file && std::abs (sv.start - start) < 1e-9) return;
        sv.file = first->file;
        sv.start = start;
        SessionVideo::set (e, sv);
    }
}

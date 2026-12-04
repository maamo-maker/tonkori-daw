#pragma once

#include <JuceHeader.h>
#include "../engine/Ddp.h"

namespace te = tracktion;

/*  The session's CD layout: the PQ code a mastering engineer places on the timeline (Pyramix CD
    mode). Stored in the edit, undoable, saved with the session:

        TKCD  upc, masterId, end (seconds, absent = the session's end), cdText, t0..t5 (disc text)
          CDTRACK  start (INDEX 01, seconds), pregap (seconds of INDEX 00 before it), indexes
                   ("12.5 40.25": INDEX 02, 03 ... as absolute seconds), isrc, pre, dcp, scms,
                   fourCh, t0..t5 (CD-Text)

    Track 1's pregap is at least 2 s, and the disc's time 00:00:00 is where it begins. map()
    turns the layout into a cd::Disc on the 1/75 s frame grid counted from there. */

namespace tonkori::cdlayout
{
    namespace cd = tonkori::cd;

    namespace ids
    {
        inline const juce::Identifier root ("TKCD"), track ("CDTRACK"), start ("start"), pregap ("pregap"), indexes ("indexes"),
            isrc ("isrc"), pre ("pre"), dcp ("dcp"), scms ("scms"), fourCh ("fourCh"), upc ("upc"), masterId ("masterId"),
            end ("end"), cdText ("cdText");
        inline juce::Identifier text (int field) { return juce::Identifier ("t" + juce::String (field)); }
    }

    constexpr double firstPregap = 2.0;

    struct TrackData
    {
        juce::ValueTree state;
        double start = 0, pregap = 0;
        std::vector<double> indexes;          // INDEX 02 ... (absolute seconds)
        juce::String isrc;
        cd::Flags flags;
        cd::Text text;
    };

    struct Data
    {
        juce::ValueTree state;
        juce::String upc, masterId;
        cd::Text text;
        bool cdText = true;
        std::optional<double> end;
        std::vector<TrackData> tracks;        // by start time
        bool exists() const { return state.isValid(); }
    };

    inline juce::UndoManager* um (te::Edit& e) { return &e.getUndoManager(); }
    inline juce::ValueTree find (te::Edit& e) { return e.state.getChildWithName (ids::root); }
    inline juce::ValueTree getOrCreate (te::Edit& e) { return e.state.getOrCreateChildWithName (ids::root, um (e)); }

    inline std::vector<double> parseTimes (const juce::String& s)
    {
        std::vector<double> v;
        for (auto& t : juce::StringArray::fromTokens (s, " ", {})) if (t.isNotEmpty()) v.push_back (t.getDoubleValue());
        std::sort (v.begin(), v.end());
        return v;
    }

    inline juce::String formatTimes (std::vector<double> v)
    {
        std::sort (v.begin(), v.end());
        juce::StringArray a;
        for (auto t : v) a.add (juce::String (t, 6));
        return a.joinIntoString (" ");
    }

    inline TrackData readTrack (const juce::ValueTree& t)
    {
        TrackData d;
        d.state = t;
        d.start = (double) t.getProperty (ids::start, 0.0);
        d.pregap = juce::jmax (0.0, (double) t.getProperty (ids::pregap, 0.0));
        d.indexes = parseTimes (t.getProperty (ids::indexes).toString());
        d.isrc = t.getProperty (ids::isrc).toString();
        d.flags.pre = t.getProperty (ids::pre, false);
        d.flags.dcp = t.getProperty (ids::dcp, false);
        d.flags.scms = t.getProperty (ids::scms, false);
        d.flags.fourChannel = t.getProperty (ids::fourCh, false);
        for (int f = 0; f < cd::numFields; ++f) d.text[(size_t) f] = t.getProperty (ids::text (f)).toString();
        return d;
    }

    inline Data read (te::Edit& e)
    {
        Data d;
        d.state = find (e);
        if (! d.state.isValid()) return d;
        d.upc = d.state.getProperty (ids::upc).toString();
        d.masterId = d.state.getProperty (ids::masterId).toString();
        d.cdText = d.state.getProperty (ids::cdText, true);
        if (d.state.hasProperty (ids::end)) d.end = (double) d.state.getProperty (ids::end);
        for (int f = 0; f < cd::numFields; ++f) d.text[(size_t) f] = d.state.getProperty (ids::text (f)).toString();
        for (auto t : d.state)
            if (t.hasType (ids::track)) d.tracks.push_back (readTrack (t));
        std::stable_sort (d.tracks.begin(), d.tracks.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        if (! d.tracks.empty()) d.tracks.front().pregap = juce::jmax (firstPregap, d.tracks.front().pregap);
        return d;
    }

    inline double sessionEnd (te::Edit& e) { return e.getLength().inSeconds(); }
    inline double endOf (te::Edit& e, const Data& d) { return d.end ? *d.end : sessionEnd (e); }

    /** Disc time 00:00:00 on the timeline: track 1's pregap start (may be before 0). */
    inline double originOf (const Data& d) { return d.tracks.empty() ? 0.0 : d.tracks.front().start - d.tracks.front().pregap; }

    inline int toFrame (double t, double origin) { return (int) std::llround ((t - origin) * cd::framesPerSecond); }
    inline double toTime (int frame, double origin) { return origin + frame / (double) cd::framesPerSecond; }
    /** Snaps a time to the CD frame grid of a layout. */
    inline double snapToFrame (double t, double origin) { return toTime (toFrame (t, origin), origin); }

    struct Mapped
    {
        cd::Disc disc;
        double origin = 0, end = 0;
        double renderStart = 0;                 // the session time the render starts at (>= 0)
        juce::int64 leadSilence = 0;            // 44.1 kHz frames of silence before it (CD starts before 0)
        std::vector<juce::ValueTree> trackStates;
        juce::int64 totalFrames() const { return (juce::int64) disc.leadOut * cd::samplesPerFrame; }
    };

    inline Mapped map (te::Edit& e, const Data& d)
    {
        Mapped m;
        m.origin = originOf (d);
        m.end = endOf (e, d);
        m.renderStart = juce::jmax (0.0, m.origin);
        m.leadSilence = (juce::int64) std::llround (juce::jmax (0.0, -m.origin) * cd::sampleRate);
        if (const auto raw = d.upc.trim(); raw.isNotEmpty())
            m.disc.upc = raw.containsOnly ("0123456789 -") ? cd::normaliseUpc (raw) : raw;     // anything else: validation says so
        m.disc.masterId = d.masterId;
        if (d.cdText) m.disc.text = d.text;
        for (size_t i = 0; i < d.tracks.size(); ++i)
        {
            const auto& t = d.tracks[i];
            cd::Track c;
            const int start = toFrame (t.start, m.origin);
            if (i == 0) c.pregap = 0;
            else if (t.pregap > 0) c.pregap = toFrame (t.start - t.pregap, m.origin);
            c.indexes.push_back (start);
            for (auto x : t.indexes) c.indexes.push_back (toFrame (x, m.origin));
            c.isrc = cd::normaliseIsrc (t.isrc);
            c.flags = t.flags;
            if (d.cdText) c.text = t.text;
            m.disc.tracks.push_back (c);
            m.trackStates.push_back (t.state);
        }
        m.disc.leadOut = juce::jmax (0, toFrame (m.end, m.origin));
        return m;
    }

    inline Mapped map (te::Edit& e) { return map (e, read (e)); }

    //==============================================================================
    // Edits (each a step of the edit's undo history when a transaction is open)

    inline juce::ValueTree addTrack (te::Edit& e, double start, double pregap = 0.0)
    {
        auto root = getOrCreate (e);
        juce::ValueTree t (ids::track);
        t.setProperty (ids::start, juce::jmax (0.0, start), nullptr);
        t.setProperty (ids::pregap, juce::jmax (0.0, pregap), nullptr);
        root.appendChild (t, um (e));
        return t;
    }

    inline void removeTrack (te::Edit& e, juce::ValueTree t)
    {
        if (auto p = t.getParent(); p.isValid()) p.removeChild (t, um (e));
    }

    inline void setStart (te::Edit& e, juce::ValueTree t, double start) { t.setProperty (ids::start, juce::jmax (0.0, start), um (e)); }

    inline void setPregap (te::Edit& e, juce::ValueTree t, double seconds) { t.setProperty (ids::pregap, juce::jmax (0.0, seconds), um (e)); }

    inline void setIndexes (te::Edit& e, juce::ValueTree t, const std::vector<double>& v)
    {
        if (v.empty()) t.removeProperty (ids::indexes, um (e));
        else t.setProperty (ids::indexes, formatTimes (v), um (e));
    }

    inline void addIndex (te::Edit& e, juce::ValueTree t, double time)
    {
        auto v = parseTimes (t.getProperty (ids::indexes).toString());
        v.push_back (time);
        setIndexes (e, t, v);
    }

    inline void setEnd (te::Edit& e, std::optional<double> end)
    {
        auto root = getOrCreate (e);
        if (end) root.setProperty (ids::end, juce::jmax (0.0, *end), um (e));
        else root.removeProperty (ids::end, um (e));
    }

    inline void clear (te::Edit& e)
    {
        if (auto r = find (e); r.isValid()) e.state.removeChild (r, um (e));
    }

    inline void setText (te::Edit& e, juce::ValueTree t, int field, const juce::String& v)
    {
        if (v.isEmpty()) t.removeProperty (ids::text (field), um (e));
        else t.setProperty (ids::text (field), v, um (e));
    }

    /** The layout track whose span (pregap start up to the next track) contains a time, or invalid. */
    inline int trackIndexAt (const Data& d, double time)
    {
        for (int i = (int) d.tracks.size() - 1; i >= 0; --i)
            if (time >= d.tracks[(size_t) i].start - d.tracks[(size_t) i].pregap) return i;
        return -1;
    }

    /** Replaces the tracks with one per marker (in time order); the marker names become titles. */
    inline int tracksFromMarkers (te::Edit& e)
    {
        auto markers = e.getMarkerManager().getMarkers();
        if (markers.isEmpty()) return 0;
        auto root = getOrCreate (e);
        for (int i = root.getNumChildren(); --i >= 0;)
            if (root.getChild (i).hasType (ids::track)) root.removeChild (i, um (e));
        std::vector<std::pair<double, juce::String>> v;
        for (auto* m : markers) v.push_back ({ m->getPosition().getStart().inSeconds(), m->getName() });
        std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        for (auto& [t, name] : v)
        {
            auto tr = addTrack (e, t, root.getNumChildren() == 0 ? firstPregap : 0.0);
            if (name.isNotEmpty() && ! name.startsWithIgnoreCase ("Marker")) setText (e, tr, cd::title, name);
        }
        return (int) v.size();
    }

    /** Replaces the tracks with one per run of clips (clips closer than `joinGap` form one song).
        Each track starts `offset` before its audio; the silence before it becomes the pregap. */
    inline int tracksFromClips (te::Edit& e, const juce::Array<te::Track*>& from, double joinGap = 0.5, double offset = 0.2)
    {
        std::vector<std::pair<double, double>> spans;
        for (auto* t : from)
            if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
                for (auto* c : ct->getClips())
                {
                    auto r = c->getEditTimeRange();
                    spans.push_back ({ r.getStart().inSeconds(), r.getEnd().inSeconds() });
                }
        if (spans.empty()) return 0;
        std::sort (spans.begin(), spans.end());
        std::vector<std::pair<double, double>> songs;
        for (auto s : spans)
        {
            if (! songs.empty() && s.first <= songs.back().second + joinGap) songs.back().second = juce::jmax (songs.back().second, s.second);
            else songs.push_back (s);
        }
        auto root = getOrCreate (e);
        for (int i = root.getNumChildren(); --i >= 0;)
            if (root.getChild (i).hasType (ids::track)) root.removeChild (i, um (e));
        double previousEnd = -1;
        for (size_t i = 0; i < songs.size(); ++i)
        {
            const double start = i == 0 ? juce::jmax (0.0, songs[i].first - offset)
                                        : juce::jmax (previousEnd, songs[i].first - offset);
            const double pregap = i == 0 ? firstPregap : juce::jmax (0.0, start - previousEnd);
            addTrack (e, start, pregap);
            previousEnd = songs[i].second;
        }
        return (int) songs.size();
    }
}

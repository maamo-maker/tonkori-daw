#pragma once

#include <JuceHeader.h>
#include "../model/Timecode.h"

/*  The session as the interchange lists see it (lane C): tracks of clips placed in samples at one
    rate, with their sources, fades and gain, plus markers and the timecode. CMX EDL, Final Cut
    XML (FCP 7 and FCPXML) and AES31 ADL are each written from it and read into it, and
    TimelineSession puts it into a session or takes it from one. Nothing here touches the engine,
    so the formats can be tested on their own.

    Positions are samples since session time 0 at Timeline::sampleRate. The timecode of session
    time 0 is Timeline::startSamples (samples since 00:00:00:00 at the same rate), so a clip's
    record timecode is startSamples + start. */

namespace tonkori::exchange::tl
{
    struct Fade
    {
        juce::int64 length = 0;              // samples
        juce::String shape = "linear";       // a FadeSpec string ("linear", "equalPower", "sCurve 0.35"...)
    };

    struct Clip
    {
        juce::String name;                   // the clip's name in the session
        juce::File file;                     // its source, where it is (or should be: may not exist yet)
        juce::String sourceName;             // the source as the list names it (file name, reel, clip name)
        std::vector<int> channels;           // source channels it plays, 0-based; empty: all of them
        juce::int64 start = 0, length = 0;   // samples on the timeline
        juce::int64 offset = 0;              // samples into the source
        Fade fadeIn, fadeOut;
        double gainDb = 0;
        bool muted = false;
        bool offline = false;                // import: its media wasn't found (placed anyway)
        bool offsetIsSourceTimecode = false; // read from a list: `offset` is the source timecode in samples,
                                             // made into an offset once the file (and its BWF timestamp) is found

        juce::int64 end() const noexcept { return start + length; }
    };

    struct Track
    {
        juce::String name;
        int channels = 1;                    // mono 1, stereo 2...
        double volumeDb = 0, pan = 0;        // pan -1..1
        bool muted = false;
        std::vector<Clip> clips;             // in start order
    };

    struct Marker
    {
        juce::String name;
        juce::int64 position = 0, length = 0;
    };

    struct Timeline
    {
        juce::String title;
        int sampleRate = 48000;
        int rateIndex = tc::r25;             // the frame rate (tonkori::tc)
        juce::int64 startSamples = 0;        // timecode of session time 0, in samples since 00:00:00:00
        std::vector<Track> tracks;
        std::vector<Marker> markers;

        const tc::Rate& rate() const { return tc::rate (rateIndex); }
        int numClips() const { int n = 0; for (auto& t : tracks) n += (int) t.clips.size(); return n; }
    };

    /** What reading or writing a list did, for the window that follows and for the tests. */
    struct Report
    {
        bool ok = false;
        juce::String format, error;
        int tracks = 0, clips = 0, fades = 0, crossfades = 0, markers = 0, mediaFiles = 0, offline = 0;
        int movedToFrames = 0;               // clips a frame-based list had to move onto a frame boundary
        juce::int64 mostMoved = 0;           // samples, the furthest any of them moved
        juce::StringArray missing, notes;

        void note (const juce::String& n) { if (notes.size() < 40) notes.addIfNotAlreadyThere (n); }

        juce::String summary() const
        {
            if (! ok) return format + ": " + (error.isNotEmpty() ? error : juce::String ("failed"));
            juce::String s;
            s << tracks << " track" << (tracks == 1 ? "" : "s") << ", " << clips << " clip" << (clips == 1 ? "" : "s");
            if (fades > 0) s << ", " << fades << " fade" << (fades == 1 ? "" : "s");
            if (crossfades > 0) s << ", " << crossfades << " crossfade" << (crossfades == 1 ? "" : "s");
            if (markers > 0) s << ", " << markers << " marker" << (markers == 1 ? "" : "s");
            if (mediaFiles > 0) s << ", " << mediaFiles << " media file" << (mediaFiles == 1 ? "" : "s");
            if (offline > 0) s << "; " << offline << " clip" << (offline == 1 ? "" : "s") << " offline";
            if (movedToFrames > 0) s << "; " << movedToFrames << " clip" << (movedToFrames == 1 ? "" : "s") << " moved onto frames";
            return s;
        }
    };

    //==============================================================================
    /** Frames and samples at one sample rate and frame rate, exactly: frame f starts at sample
        round (f * sampleRate * den / num), so at 29.97 fps and 48 kHz frames are 1601 or 1602
        samples long and never drift. */
    struct Clock
    {
        juce::int64 sampleRate = 48000;
        juce::int64 num = 25, den = 1;       // frames per second as a fraction

        Clock() = default;
        Clock (int sr, const tc::Rate& r) : sampleRate (sr), num (r.num), den (r.den) {}

        juce::int64 frameStart (juce::int64 frame) const
        {
            const juce::int64 a = frame * sampleRate * den * 2 + num;      // round half up
            const juce::int64 b = 2 * num;
            return a >= 0 ? a / b : -((-a + b - 1) / b);
        }

        /** The frame a sample position falls in, and how far into it. */
        juce::int64 frameOf (juce::int64 samples) const
        {
            juce::int64 f = (juce::int64) std::floor ((double) samples * (double) num / ((double) sampleRate * (double) den));
            while (frameStart (f) > samples) --f;
            while (frameStart (f + 1) <= samples) ++f;
            return f;
        }

        /** The nearest frame boundary. */
        juce::int64 nearestFrame (juce::int64 samples) const
        {
            const auto f = frameOf (samples);
            return samples - frameStart (f) <= frameStart (f + 1) - samples ? f : f + 1;
        }

        bool onFrame (juce::int64 samples) const { return frameStart (frameOf (samples)) == samples; }
    };

    /** One track's clips as lanes a list can hold: a clip follows a lane's last clip when it starts
        after it ends, or crossfades with it (they overlap by exactly the outgoing clip's fade-out and
        the incoming clip's fade-in); otherwise it starts a lane of its own. Lane clips keep their order. */
    struct LaneClip { const Clip* clip; bool crossfadeIn = false, crossfadeOut = false; };

    inline std::vector<std::vector<LaneClip>> lanesOf (const Track& t, bool skipMuted = false)
    {
        std::vector<const Clip*> order;
        for (auto& c : t.clips) if (c.length > 0 && ! (skipMuted && c.muted)) order.push_back (&c);
        std::stable_sort (order.begin(), order.end(), [] (const Clip* a, const Clip* b) { return a->start != b->start ? a->start < b->start : a->end() < b->end(); });
        std::vector<std::vector<LaneClip>> lanes;
        for (auto* c : order)
        {
            bool placed = false;
            for (auto& lane : lanes)
            {
                auto& last = lane.back();
                if (last.clip->end() <= c->start) { lane.push_back ({ c }); placed = true; break; }
                const auto overlap = last.clip->end() - c->start;
                if (! last.crossfadeOut && ! last.clip->muted && ! c->muted && c->end() > last.clip->end()
                    && std::abs (last.clip->fadeOut.length - overlap) <= 1 && std::abs (c->fadeIn.length - overlap) <= 1)
                {
                    last.crossfadeOut = true;
                    lane.push_back ({ c, true, false });
                    placed = true;
                    break;
                }
            }
            if (! placed) lanes.push_back ({ { c } });
        }
        return lanes;
    }

    /** Samples <-> seconds at a rate, rounded to the nearest sample. */
    inline juce::int64 samplesOf (double seconds, int rate) { return (juce::int64) std::llround (seconds * rate); }
    inline double secondsOf (juce::int64 samples, int rate) { return rate > 0 ? (double) samples / rate : 0.0; }

    /** Text as it goes inside a quoted field of a list (no quotes or line breaks). */
    inline juce::String plain (const juce::String& s)
    {
        return s.replaceCharacters ("\"\r\n\t", "'   ").trim();
    }

    /** A path as a file:// URL (file://localhost/Users/...), spaces and the like escaped. */
    inline juce::String fileUrl (const juce::File& f, bool withLocalhost = true)
    {
        juce::String path = f.getFullPathName().replaceCharacter ('\\', '/');
        juce::String out;
        for (auto c : path)
        {
            if (juce::CharacterFunctions::isLetterOrDigit (c) || juce::String ("/-_.~").containsChar (c) || c > 127)
                out << juce::String::charToString (c);
            else
                out << "%" << juce::String::toHexString ((int) c).paddedLeft ('0', 2).toUpperCase();
        }
        if (! out.startsWithChar ('/')) out = "/" + out;
        return (withLocalhost ? "file://localhost" : "file://") + out;
    }

    /** A file:// URL (with or without localhost, escaped or not) back to a path on this computer;
        Windows paths ("C:/...") come back as their path, for finding by name. */
    inline juce::String pathFromUrl (juce::String url)
    {
        url = url.trim().unquoted();
        if (url.startsWithIgnoreCase ("URL:")) url = url.substring (4);
        url = url.replaceCharacter ('\\', '/');
        if (url.startsWithIgnoreCase ("file://")) url = url.substring (7);
        if (url.startsWithIgnoreCase ("localhost/")) url = url.substring (9);
        url = juce::URL::removeEscapeChars (url);
        if (url.length() > 2 && url[0] == '/' && url[2] == ':') url = url.substring (1);      // "/C:/..." (Windows)
        return url;
    }
}

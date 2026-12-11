#include "Edl.h"

namespace tonkori::exchange::edl
{
namespace
{
    juce::String channelName (int k) { return k == 1 ? juce::String ("A") : "A" + juce::String (k); }

    juce::String pad (const juce::String& s, int n) { return s.length() >= n ? s : s + juce::String::repeatedString (" ", n - s.length()); }

    /** An event line without its number: reel, channels, transition, duration and the four timecodes. */
    juce::String eventBody (const juce::String& reel, const juce::String& chan, const juce::String& trans, int dur,
                            juce::int64 srcIn, juce::int64 srcOut, juce::int64 recIn, juce::int64 recOut, const tc::Rate& r)
    {
        juce::String s;
        s << pad (reel, 8) << " " << pad (chan, 5) << " " << pad (trans, 4) << " "
          << (dur >= 0 ? juce::String (dur).paddedLeft ('0', 3) : juce::String ("   ")) << " "
          << tc::toString (srcIn, r) << " " << tc::toString (srcOut, r) << " " << tc::toString (recIn, r) << " " << tc::toString (recOut, r);
        return s;
    }

    bool isBlack (const juce::String& reel)
    {
        const auto u = reel.toUpperCase();
        return u == "BL" || u == "BLK" || u == "BLACK" || u == "BLACK0";
    }

    /** "A", "B", "A2", "AA", "AA/V", "A3", "A12"... -> audio channels (1-based); video and NONE give none. */
    std::vector<int> channelsOf (const juce::String& field)
    {
        std::vector<int> v;
        for (auto part : juce::StringArray::fromTokens (field.toUpperCase(), "/", ""))
        {
            part = part.trim();
            if (part == "A") v.push_back (1);
            else if (part == "B") v.push_back (2);
            else if (part == "AA") { v.push_back (1); v.push_back (2); }
            else if (part.startsWithChar ('A') && part.substring (1).containsOnly ("0123456789") && part.length() > 1)
                v.push_back (juce::jmax (1, part.substring (1).getIntValue()));
        }
        return v;
    }

    /** The rate of the same speed with the drop flag the EDL's FCM line gives (29.97 <-> 29.97 drop). */
    int withDrop (int rateIndex, bool drop)
    {
        const auto& r = tc::rate (rateIndex);
        if (r.drop == drop) return rateIndex;
        for (int i = 0; i < tc::numRates; ++i)
        {
            const auto& o = tc::rate (i);
            if (o.num == r.num && o.den == r.den && o.drop == drop) return i;
        }
        return rateIndex;
    }
}

//==============================================================================
juce::String write (const tl::Timeline& t, const WriteOptions& o, tl::Report& report)
{
    report.format = "CMX EDL";
    const auto& r = t.rate();
    const tl::Clock clock (t.sampleRate, r);
    auto frameAt = [&] (juce::int64 absSamples) { return clock.nearestFrame (absSamples); };

    std::map<juce::String, juce::int64> fileTc;
    auto fileStart = [&] (const juce::File& f)
    {
        const auto k = f.getFullPathName();
        if (fileTc.count (k) == 0) fileTc[k] = o.fileTimecode ? o.fileTimecode (f) : 0;
        return fileTc[k];
    };
    auto fileOf = [] (const tl::Clip& c) { return tl::plain (c.file.getFileName().isNotEmpty() ? c.file.getFileName() : c.sourceName); };

    std::set<const tl::Clip*> moved;
    auto noteMove = [&] (const tl::Clip* c, juce::int64 absSamples)
    {
        const auto d = std::abs (clock.frameStart (frameAt (absSamples)) - absSamples);
        if (d > 0) { moved.insert (c); report.mostMoved = juce::jmax (report.mostMoved, d); }
    };

    struct Line { bool event; juce::String text; };
    struct Event { juce::int64 recIn; int channel; std::vector<Line> lines; };
    std::vector<Event> events;
    juce::StringArray header;
    int channel = 0, muted = 0, lostFades = 0;

    for (auto& tr : t.tracks)
    {
        for (auto& c : tr.clips) if (c.muted) ++muted;
        auto lanes = tl::lanesOf (tr, true);
        if (! lanes.empty()) ++report.tracks;
        for (size_t l = 0; l < lanes.size(); ++l)
        {
            const int ch = ++channel;
            const auto chan = channelName (ch);
            header.add ("* TRACK " + chan + ": " + tl::plain (tr.name) + (l > 0 ? " (" + juce::String ((int) l + 1) + ")" : juce::String()));
            const auto& lane = lanes[l];
            for (size_t i = 0; i < lane.size(); ++i)
            {
                const auto& c = *lane[i].clip;
                const bool xIn = lane[i].crossfadeIn;
                const bool xOut = i + 1 < lane.size() && lane[i + 1].crossfadeIn;
                const auto absStart = t.startSamples + c.start;
                const auto cutAt = xOut ? lane[i + 1].clip->start : c.end() - c.fadeOut.length;
                const auto recIn = frameAt (absStart);
                const auto recOut = juce::jmax (recIn, frameAt (t.startSamples + cutAt));
                const auto srcIn = frameAt (fileStart (c.file) + c.offset);
                const auto srcOut = srcIn + (recOut - recIn);
                noteMove (&c, absStart);
                noteMove (&c, t.startSamples + c.end());
                noteMove (&c, fileStart (c.file) + c.offset);

                Event e { recIn, ch, {} };
                int fadeFrames = 0;
                if (xIn)
                {
                    const auto& p = *lane[i - 1].clip;
                    fadeFrames = (int) (frameAt (t.startSamples + p.end()) - recIn);
                    const auto pSrc = frameAt (fileStart (p.file) + p.offset + (c.start - p.start));
                    if (fadeFrames > 0)
                    {
                        e.lines.push_back ({ true, eventBody ("AX", chan, "C", -1, pSrc, pSrc, recIn, recIn, r) });
                        e.lines.push_back ({ true, eventBody ("AX", chan, "D", fadeFrames, srcIn, srcOut, recIn, recOut, r) });
                        e.lines.push_back ({ false, "* FROM CLIP NAME: " + tl::plain (p.name) });
                        e.lines.push_back ({ false, "* SOURCE FILE: " + fileOf (p) });
                        e.lines.push_back ({ false, "* TO CLIP NAME: " + tl::plain (c.name) });
                        e.lines.push_back ({ false, "* SOURCE FILE: " + fileOf (c) });
                        ++report.crossfades;
                    }
                    else ++lostFades;
                }
                else if (c.fadeIn.length > 0)
                {
                    fadeFrames = (int) (frameAt (absStart + c.fadeIn.length) - recIn);
                    if (fadeFrames > 0)
                    {
                        e.lines.push_back ({ true, eventBody ("BL", chan, "C", -1, 0, 0, recIn, recIn, r) });
                        e.lines.push_back ({ true, eventBody ("AX", chan, "D", fadeFrames, srcIn, srcOut, recIn, recOut, r) });
                        e.lines.push_back ({ false, "* TO CLIP NAME: " + tl::plain (c.name) });
                        e.lines.push_back ({ false, "* SOURCE FILE: " + fileOf (c) });
                        ++report.fades;
                    }
                    else ++lostFades;
                }
                if (e.lines.empty())
                {
                    e.lines.push_back ({ true, eventBody ("AX", chan, "C", -1, srcIn, srcOut, recIn, recOut, r) });
                    e.lines.push_back ({ false, "* FROM CLIP NAME: " + tl::plain (c.name) });
                    e.lines.push_back ({ false, "* SOURCE FILE: " + fileOf (c) });
                }
                if (std::abs (c.gainDb) > 0.005)
                    e.lines.push_back ({ false, "* AUDIO LEVEL AT " + tc::toString (recIn, r) + " IS " + juce::String (c.gainDb, 2)
                                                  + " DB  (REEL AX " + (ch == 1 ? juce::String ("A1") : chan) + ")" });
                events.push_back (std::move (e));
                ++report.clips;

                if (! xOut && c.fadeOut.length > 0)
                {
                    const auto endF = frameAt (t.startSamples + c.end());
                    const int outFrames = (int) (endF - recOut);
                    if (outFrames > 0)
                    {
                        Event f { recOut, ch, {} };
                        f.lines.push_back ({ true, eventBody ("AX", chan, "C", -1, srcOut, srcOut, recOut, recOut, r) });
                        f.lines.push_back ({ true, eventBody ("BL", chan, "D", outFrames, 0, outFrames, recOut, endF, r) });
                        f.lines.push_back ({ false, "* FROM CLIP NAME: " + tl::plain (c.name) });
                        f.lines.push_back ({ false, "* SOURCE FILE: " + fileOf (c) });
                        events.push_back (std::move (f));
                        ++report.fades;
                    }
                    else ++lostFades;
                }
            }
        }
    }

    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.recIn != b.recIn ? a.recIn < b.recIn : a.channel < b.channel; });

    juce::String s;
    const juce::String nl ("\r\n");
    s << "TITLE: " << tl::plain (o.title.isNotEmpty() ? o.title : t.title).toUpperCase().substring (0, 70) << nl;
    s << "FCM: " << (r.drop ? "DROP FRAME" : "NON-DROP FRAME") << nl;
    for (auto& h : header) s << h << nl;
    s << nl;
    const int width = events.size() > 999 ? 4 : 3;
    for (size_t i = 0; i < events.size(); ++i)
    {
        const auto num = juce::String ((int) i + 1).paddedLeft ('0', width);
        for (auto& line : events[i].lines) s << (line.event ? num + "  " + line.text : line.text) << nl;
        s << nl;
    }

    report.movedToFrames = (int) moved.size();
    if (report.movedToFrames > 0)
        report.note (juce::String (report.movedToFrames) + " clip" + (report.movedToFrames == 1 ? " wasn't" : "s weren't") + " on a frame boundary and moved to the nearest frame (by up to "
                     + juce::String (report.mostMoved) + " samples): an EDL counts in frames");
    if (muted > 0) report.note (juce::String (muted) + " muted clip" + (muted == 1 ? " was" : "s were") + " left out (an EDL has no clip mute)");
    if (lostFades > 0) report.note (juce::String (lostFades) + " fade" + (lostFades == 1 ? " is" : "s are") + " shorter than a frame and became a cut");
    if (! t.markers.empty()) report.note ("Markers aren't part of an EDL: File > Export > Markers writes them");
    report.ok = true;
    return s;
}

//==============================================================================
bool looksLikeEdl (const juce::String& text)
{
    for (auto line : juce::StringArray::fromLines (text.substring (0, 20000)))
    {
        line = line.trim();
        if (line.startsWithIgnoreCase ("TITLE:") || line.startsWithIgnoreCase ("FCM:")) return true;
        auto tok = juce::StringArray::fromTokens (line, " \t", "");
        tok.removeEmptyStrings();
        if (tok.size() >= 8 && tok[0].containsOnly ("0123456789") && tok[tok.size() - 1].containsOnly ("0123456789:;.")) return true;
    }
    return false;
}

bool read (const juce::String& text, int sampleRate, int rateIndex, tl::Timeline& out, tl::Report& report)
{
    report.format = "CMX EDL";
    struct Line
    {
        juce::String reel, trans;
        std::vector<int> chans;
        int dur = 0;
        juce::int64 srcIn = 0, srcOut = 0, recIn = 0, recOut = 0;
    };
    struct Event
    {
        int num = 0;
        std::vector<Line> lines;
        juce::String fromName, toName, fromFile, toFile;
        double gainDb = 0;
        bool hasGain = false;
    };

    std::vector<Event> events;
    std::map<int, juce::String> trackNames;
    bool drop = tc::rate (rateIndex).drop;
    bool lastWasTo = false;
    int speedChanges = 0, unreadable = 0;
    juce::String title;

    for (auto raw : juce::StringArray::fromLines (text))
    {
        auto line = raw.trim();
        if (line.isEmpty()) continue;
        if (line.startsWithIgnoreCase ("TITLE:")) { title = line.substring (6).trim(); continue; }
        if (line.startsWithIgnoreCase ("FCM:"))
        {
            drop = ! line.containsIgnoreCase ("NON") && line.containsIgnoreCase ("DROP");
            continue;
        }
        if (line.startsWithChar ('*'))
        {
            auto body = line.substring (1).trim();
            auto after = [&body] (const char* key) { return body.fromFirstOccurrenceOf (key, false, true).trim(); };
            const auto upper = body.toUpperCase();
            if (upper.startsWith ("TRACK "))
            {
                const auto chans = channelsOf (body.substring (6).upToFirstOccurrenceOf (":", false, false).trim());
                if (chans.size() == 1) trackNames[chans[0]] = body.fromFirstOccurrenceOf (":", false, false).trim();
                continue;
            }
            if (events.empty()) continue;
            auto& e = events.back();
            if (upper.startsWith ("FROM CLIP NAME:")) { e.fromName = after ("FROM CLIP NAME:"); lastWasTo = false; }
            else if (upper.startsWith ("TO CLIP NAME:")) { e.toName = after ("TO CLIP NAME:"); lastWasTo = true; }
            else if (upper.startsWith ("SOURCE FILE:") || upper.startsWith ("FROM FILE:") || upper.startsWith ("TO FILE:"))
            {
                const auto f = body.fromFirstOccurrenceOf (":", false, false).trim();
                if (upper.startsWith ("TO FILE:") || (upper.startsWith ("SOURCE FILE:") && lastWasTo)) e.toFile = f;
                else e.fromFile = f;
            }
            else if (upper.startsWith ("AUDIO LEVEL AT"))
            {
                // "AUDIO LEVEL AT 01:00:00:00 IS -3.00 DB (REEL AX A1)"
                const auto v = body.fromFirstOccurrenceOf (" IS ", false, true).upToFirstOccurrenceOf ("DB", false, true).trim();
                if (v.containsAnyOf ("0123456789")) { e.gainDb = v.getDoubleValue(); e.hasGain = true; }
            }
            continue;
        }
        if (line.startsWithIgnoreCase ("AUD") && ! events.empty() && ! events.back().lines.empty())
        {
            // "AUD  3" or "AUD 3 4": audio channels 3 and 4 of the event above
            for (auto tok : juce::StringArray::fromTokens (line.substring (3), " \t", ""))
                if (tok.trim().containsOnly ("0123456789") && tok.trim().isNotEmpty())
                    events.back().lines.back().chans.push_back (tok.getIntValue());
            continue;
        }
        if (line.startsWithIgnoreCase ("M2")) { ++speedChanges; continue; }

        auto tok = juce::StringArray::fromTokens (line, " \t", "");
        tok.removeEmptyStrings();
        if (tok.size() < 8 || ! tok[0].containsOnly ("0123456789")) continue;

        const auto& rate = tc::rate (withDrop (rateIndex, drop));
        std::array<juce::int64, 4> tcs {};
        bool ok = true;
        for (int k = 0; k < 4; ++k)
        {
            const auto v = tc::parse (tok[tok.size() - 4 + k], rate);
            if (! v) { ok = false; break; }
            tcs[(size_t) k] = *v;
        }
        if (! ok) { ++unreadable; continue; }

        Line ln;
        ln.reel = tok[1];
        ln.chans = channelsOf (tok[2]);
        ln.trans = tok[3].toUpperCase();
        if (tok.size() >= 9 && tok[4].containsOnly ("0123456789")) ln.dur = tok[4].getIntValue();
        ln.srcIn = tcs[0]; ln.srcOut = tcs[1]; ln.recIn = tcs[2]; ln.recOut = tcs[3];

        // a dissolve's second line has the same event number as its first
        const int num = tok[0].getIntValue();
        const bool transition = ln.trans.startsWith ("D") || ln.trans.startsWith ("W") || ln.trans.startsWith ("K");
        if (transition && ! events.empty() && events.back().num == num && events.back().lines.size() == 1)
            events.back().lines.push_back (ln);
        else
        {
            events.push_back ({});
            events.back().num = num;
            events.back().lines.push_back (ln);
            lastWasTo = false;
        }
    }

    const int ri = withDrop (rateIndex, drop);
    out.sampleRate = sampleRate;
    out.rateIndex = ri;
    out.title = title;
    const tl::Clock clock (sampleRate, tc::rate (ri));

    std::map<int, std::vector<tl::Clip>> perChannel;
    auto clipFrom = [&] (const Line& ln, juce::int64 recIn, juce::int64 recOut, const juce::String& name, const juce::String& file)
    {
        tl::Clip c;
        c.start = clock.frameStart (recIn);
        c.length = clock.frameStart (recOut) - c.start;
        c.offset = clock.frameStart (ln.srcIn);
        c.offsetIsSourceTimecode = true;
        if (file.startsWithChar ('/')) c.file = juce::File (file);            // a full path (Resolve writes them)
        c.sourceName = file.isNotEmpty() ? file.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false) : ln.reel;
        c.name = name.isNotEmpty() ? name : c.sourceName.upToLastOccurrenceOf (".", false, false);
        if (c.name.isEmpty()) c.name = c.sourceName;
        return c;
    };

    for (auto& e : events)
    {
        const auto& a = e.lines[0];
        if (e.lines.size() == 1)
        {
            if (isBlack (a.reel) || a.chans.empty() || a.recOut <= a.recIn) continue;
            for (auto ch : a.chans)
            {
                auto c = clipFrom (a, a.recIn, a.recOut, e.fromName, e.fromFile);
                if (e.hasGain) c.gainDb = e.gainDb;
                perChannel[ch].push_back (std::move (c));
            }
            continue;
        }

        const auto& b = e.lines[1];
        const auto chans = ! b.chans.empty() ? b.chans : a.chans;
        const auto fadeLen = clock.frameStart (b.recIn + b.dur) - clock.frameStart (b.recIn);
        for (auto ch : chans)
        {
            auto& list = perChannel[ch];
            if (isBlack (b.reel))
            {
                // to black: the clip playing on this channel runs on through the dissolve, fading out
                if (! list.empty() && list.back().end() == clock.frameStart (b.recIn))
                {
                    auto& p = list.back();
                    p.length = clock.frameStart (b.recOut) - p.start;
                    p.fadeOut = { clock.frameStart (b.recOut) - clock.frameStart (b.recIn), "linear" };
                    ++report.fades;
                }
                continue;
            }
            if (b.recOut <= b.recIn && b.dur <= 0) continue;
            auto incoming = clipFrom (b, b.recIn, b.recOut, e.toName.isNotEmpty() ? e.toName : (isBlack (a.reel) ? e.fromName : juce::String()),
                                      e.toFile.isNotEmpty() ? e.toFile : (isBlack (a.reel) ? e.fromFile : juce::String()));
            if (e.hasGain) incoming.gainDb = e.gainDb;
            if (fadeLen > 0)
            {
                incoming.fadeIn = { fadeLen, isBlack (a.reel) ? "linear" : "equalPower" };
                if (isBlack (a.reel)) ++report.fades;
                else
                {
                    // a crossfade: the outgoing clip runs on through it
                    if (! list.empty() && list.back().end() == clock.frameStart (b.recIn))
                    {
                        auto& p = list.back();
                        p.length += fadeLen;
                        p.fadeOut = { fadeLen, "equalPower" };
                    }
                    else
                    {
                        auto p = clipFrom (a, a.recIn, a.recIn, e.fromName, e.fromFile);
                        p.length = fadeLen;
                        p.fadeOut = { fadeLen, "equalPower" };
                        list.push_back (std::move (p));
                    }
                    ++report.crossfades;
                }
            }
            list.push_back (std::move (incoming));
        }
    }

    // the session's start: the hour the list starts in (01:00:00:00 for most programmes)
    juce::int64 first = std::numeric_limits<juce::int64>::max();
    for (auto& [ch, list] : perChannel) for (auto& c : list) first = juce::jmin (first, c.start);
    const auto& rate = tc::rate (ri);
    if (first == std::numeric_limits<juce::int64>::max()) first = 0;
    const auto firstFields = tc::fieldsFromFrames (clock.frameOf (first), rate);
    out.startSamples = clock.frameStart (tc::framesFromFields ({ firstFields.h, 0, 0, 0, false }, rate));

    for (auto& [ch, list] : perChannel)
    {
        tl::Track tr;
        tr.name = trackNames.count (ch) > 0 ? trackNames[ch] : channelName (ch);
        for (auto& c : list) { c.start -= out.startSamples; tr.clips.push_back (c); }
        report.clips += (int) tr.clips.size();
        out.tracks.push_back (std::move (tr));
    }
    report.tracks = (int) out.tracks.size();

    if (speedChanges > 0) report.note (juce::String (speedChanges) + " speed change" + (speedChanges == 1 ? "" : "s") + " (M2) were not applied");
    if (unreadable > 0) report.note (juce::String (unreadable) + " event line" + (unreadable == 1 ? "" : "s") + " had timecode Tonkori couldn't read");
    if (out.tracks.empty()) { report.error = "it has no audio events"; return false; }
    report.ok = true;
    return true;
}
}

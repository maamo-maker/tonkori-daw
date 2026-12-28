#include "Adl.h"

namespace tonkori::exchange::adl
{
namespace
{
    /** The nominal frame count an ADL states for a session's rate: 24, 25 or 30. */
    int nominalFor (const tc::Rate& r)
    {
        if (r.nominal % 25 == 0) return 25;
        if (r.nominal % 24 == 0 && r.nominal % 30 != 0) return 24;
        return 30;
    }

    juce::int64 frameStartInSecond (juce::int64 frame, int sr, int fps) { return frame * sr / fps; }

    juce::String q (const juce::String& s) { return "\"" + tl::plain (s) + "\""; }

    /** "1", "1~2", "3~4" */
    juce::String range (int first, int count) { return count <= 1 ? juce::String (first) : juce::String (first) + "~" + juce::String (first + count - 1); }

    std::vector<int> parseRange (const juce::String& s)
    {
        std::vector<int> v;
        if (s.containsChar ('~'))
        {
            const int a = s.upToFirstOccurrenceOf ("~", false, false).getIntValue(), b = s.fromFirstOccurrenceOf ("~", false, false).getIntValue();
            for (int i = a; i <= b && i - a < 64; ++i) v.push_back (i);
        }
        else if (s.containsOnly ("0123456789") && s.isNotEmpty()) v.push_back (s.getIntValue());
        return v;
    }

    /** Tokens of an ADL line: words, and "quoted strings" kept whole (without the quotes). */
    juce::StringArray tokens (const juce::String& line)
    {
        juce::StringArray t;
        juce::String cur;
        bool inQuote = false, wasQuoted = false;
        for (auto c : line)
        {
            if (c == '"') { inQuote = ! inQuote; wasQuoted = true; continue; }
            if (! inQuote && (c == ' ' || c == '\t'))
            {
                if (cur.isNotEmpty() || wasQuoted) t.add (cur);
                cur.clear();
                wasQuoted = false;
                continue;
            }
            cur << juce::String::charToString (c);
        }
        if (cur.isNotEmpty() || wasQuoted) t.add (cur);
        return t;
    }

    /** "Vocals.L" -> ("Vocals", 0); "Pad.3" -> ("Pad", 2); "Kick" -> ("Kick", -1) */
    std::pair<juce::String, int> channelSuffix (const juce::String& name)
    {
        const auto base = name.upToLastOccurrenceOf (".", false, false);
        const auto suffix = name.fromLastOccurrenceOf (".", false, false);
        if (base.isEmpty() || ! name.containsChar ('.')) return { name, -1 };
        if (suffix == "L") return { base, 0 };
        if (suffix == "R") return { base, 1 };
        if (suffix.containsOnly ("0123456789") && suffix.isNotEmpty()) return { base, suffix.getIntValue() - 1 };
        return { name, -1 };
    }

    double gainOf (const juce::StringArray& tok)
    {
        for (int i = tok.size() - 1; i > 0; --i)
            if (tok[i].containsAnyOf ("0123456789") && tok[i].retainCharacters ("0123456789.-+") == tok[i]) return tok[i].getDoubleValue();
        return 0.0;
    }
}

//==============================================================================
juce::String tcf (juce::int64 samples, int sr, int fps)
{
    samples = juce::jmax ((juce::int64) 0, samples);
    const auto secs = samples / sr, within = samples % sr;
    juce::int64 ff = within * fps / sr;
    while (ff > 0 && frameStartInSecond (ff, sr, fps) > within) --ff;
    while (ff + 1 < fps && frameStartInSecond (ff + 1, sr, fps) <= within) ++ff;
    const auto ssss = within - frameStartInSecond (ff, sr, fps);
    const char sep = fps == 25 ? '.' : fps == 24 ? '|' : ':';
    return juce::String::formatted ("%02d%c%02d%c%02d%c%02d/%04d", (int) (secs / 3600), sep, (int) ((secs / 60) % 60), sep, (int) (secs % 60), sep, (int) ff, (int) ssss);
}

bool parseTcf (const juce::String& s, int sr, int fps, juce::int64& samples)
{
    juce::StringArray groups;
    juce::String cur;
    for (auto c : s)
    {
        if (c >= '0' && c <= '9') cur << juce::String::charToString (c);
        else if (cur.isNotEmpty()) { groups.add (cur); cur.clear(); }
    }
    if (cur.isNotEmpty()) groups.add (cur);
    if (groups.isEmpty()) return false;
    juce::int64 v[5] {};
    if (groups.size() >= 5) for (int i = 0; i < 5; ++i) v[i] = groups[i].getLargeIntValue();
    else if (groups.size() == 4) for (int i = 0; i < 4; ++i) v[i] = groups[i].getLargeIntValue();
    else
    {
        // "0/0000" and the like: only zero is meaningful
        for (auto& g : groups) if (g.getLargeIntValue() != 0) return false;
        samples = 0;
        return true;
    }
    samples = (v[0] * 3600 + v[1] * 60 + v[2]) * (juce::int64) sr + frameStartInSecond (v[3], sr, juce::jmax (1, fps)) + v[4];
    return true;
}

bool looksLikeAdl (const juce::String& text)
{
    const auto head = text.substring (0, 4000);
    return head.contains ("<ADL>") || head.contains ("(ADL_ID)") || head.contains ("<EVENT_LIST>");
}

//==============================================================================
juce::String write (const tl::Timeline& t, const WriteOptions& o, tl::Report& report)
{
    report.format = "AES31 ADL";
    const int sr = t.sampleRate;
    const int fps = nominalFor (t.rate());
    auto T = [&] (juce::int64 s) { return tcf (s, sr, fps); };
    const juce::String nl ("\r\n"), tab ("\t");

    // list tracks: one per track channel
    struct ListTrack { int first = 1, count = 1; };
    std::vector<ListTrack> placed;
    juce::StringArray trackLines;
    int next = 1;
    std::vector<std::vector<std::vector<tl::LaneClip>>> lanesPerTrack;
    for (auto& tr : t.tracks)
    {
        auto lanes = tl::lanesOf (tr, true);
        lanesPerTrack.push_back (lanes);
        for (size_t l = 0; l < lanes.size(); ++l)
        {
            const int n = juce::jmax (1, tr.channels);
            const auto base = tl::plain (tr.name) + (l > 0 ? " (" + juce::String ((int) l + 1) + ")" : juce::String());
            for (int k = 0; k < n; ++k)
            {
                const auto suffix = n == 1 ? juce::String() : n == 2 ? juce::String (k == 0 ? ".L" : ".R") : "." + juce::String (k + 1);
                trackLines.add (tab + "(Track)" + tab + juce::String (next + k) + tab + q (base + suffix));
            }
            placed.push_back ({ next, n });
            next += n;
        }
    }

    // sources
    std::map<juce::String, int> indexOf;
    juce::StringArray sourceLines;
    auto sourceIndex = [&] (const tl::Clip& c)
    {
        const auto key = c.file.getFullPathName();
        if (auto it = indexOf.find (key); it != indexOf.end()) return it->second;
        const int idx = (int) indexOf.size() + 1;
        indexOf[key] = idx;
        const auto info = o.fileInfo ? o.fileInfo (c.file) : std::pair<int, juce::int64> { 1, c.offset + c.length };
        const auto start = o.fileTimecode ? o.fileTimecode (c.file) : 0;
        sourceLines.add (tab + "(Index)" + tab + juce::String (idx).paddedLeft ('0', 4) + tab + "(F)" + tab
                         + q ("URL:" + tl::fileUrl (c.file)) + tab + "_" + tab + T (start) + tab + T (juce::jmax ((juce::int64) 0, info.second))
                         + tab + q (c.file.getFileName().isNotEmpty() ? c.file.getFileName() : c.sourceName) + tab + "N");
        return idx;
    };

    juce::StringArray eventLines;
    int entry = 0, muted = 0;
    auto curve = [] (const juce::String& shape) { return shape.startsWithIgnoreCase ("linear") ? juce::String ("LIN") : juce::String ("CURVE"); };
    size_t laneNo = 0;
    for (size_t ti = 0; ti < t.tracks.size(); ++ti)
    {
        const auto& tr = t.tracks[ti];
        for (auto& c : tr.clips) if (c.muted) ++muted;
        const auto& lanes = lanesPerTrack[ti];
        if (! lanes.empty()) ++report.tracks;
        for (auto& lane : lanes)
        {
            const auto dest = placed[laneNo++];
            for (auto& lc : lane)
            {
                const auto& c = *lc.clip;
                const int idx = sourceIndex (c);
                const auto info = o.fileInfo ? o.fileInfo (c.file) : std::pair<int, juce::int64> { 1, 0 };
                const int srcCount = c.channels.empty() ? juce::jmax (1, info.first) : (int) c.channels.size();
                const int srcFirst = c.channels.empty() ? 1 : c.channels[0] + 1;
                bool contiguous = true;
                for (size_t k = 1; k < c.channels.size(); ++k) if (c.channels[k] != c.channels[k - 1] + 1) contiguous = false;
                const auto srcIn = (o.fileTimecode ? o.fileTimecode (c.file) : 0) + c.offset;

                // which source channels go to which list tracks
                std::vector<std::pair<juce::String, juce::String>> routes;     // (source channels, destination channels)
                if (srcCount == dest.count && contiguous) routes.push_back ({ range (srcFirst, srcCount), range (dest.first, dest.count) });
                else if (srcCount == 1)
                    for (int k = 0; k < dest.count; ++k) routes.push_back ({ juce::String (srcFirst), juce::String (dest.first + k) });  // mono on every channel of the track
                else
                    for (int k = 0; k < juce::jmin (srcCount, dest.count); ++k)
                        routes.push_back ({ juce::String ((c.channels.empty() ? k : c.channels[(size_t) k]) + 1), juce::String (dest.first + k) });

                for (auto& [src, dst] : routes)
                {
                    eventLines.add (tab + "(Entry)" + tab + juce::String (++entry).paddedLeft ('0', 4) + tab + "(Cut)" + tab + "I" + tab
                                    + juce::String (idx).paddedLeft ('0', 4) + tab + src + tab + dst + tab
                                    + T (srcIn) + tab + T (t.startSamples + c.start) + tab + T (t.startSamples + c.end()) + tab + "R");
                    eventLines.add (tab + tab + "(Rem)" + tab + "NAME" + tab + q (c.name));
                    if (c.fadeIn.length > 0) eventLines.add (tab + tab + "(Infade)" + tab + T (c.fadeIn.length) + tab + curve (c.fadeIn.shape) + tab + "_" + tab + "_" + tab + "_");
                    if (c.fadeOut.length > 0) eventLines.add (tab + tab + "(Outfade)" + tab + T (c.fadeOut.length) + tab + curve (c.fadeOut.shape) + tab + "_" + tab + "_" + tab + "_");
                    if (std::abs (c.gainDb) > 0.005) eventLines.add (tab + tab + "(Gain)" + tab + "_" + tab + juce::String (c.gainDb, 2));
                }
                ++report.clips;
                if (lc.crossfadeIn) ++report.crossfades;
                else if (c.fadeIn.length > 0) ++report.fades;
                if (c.fadeOut.length > 0 && ! (lc.crossfadeOut)) ++report.fades;
            }
        }
    }

    const auto now = juce::Time::getCurrentTime();
    const auto offsetMinutes = (int) (now.getUTCOffsetSeconds() / 60);
    const auto date = now.formatted ("%Y-%m-%dT%H:%M:%S") + (offsetMinutes < 0 ? "-" : "+")
                      + juce::String::formatted ("%02d:%02d", std::abs (offsetMinutes) / 60, std::abs (offsetMinutes) % 60);
    const auto title = o.title.isNotEmpty() ? o.title : t.title;

    juce::String s;
    s << "<ADL>" << nl << nl;
    s << "<VERSION>" << nl
      << tab << "(ADL_ID)" << tab << "\"\"" << nl
      << tab << "(ADL_UID)" << tab << juce::Uuid().toDashedString() << nl
      << tab << "(VER_ADL_VERSION)" << tab << "01.02" << nl
      << tab << "(VER_CREATOR)" << tab << "\"Tonkori DAW\"" << nl
      << tab << "(VER_CRTR)" << tab << (o.creatorVersion.isNotEmpty() ? o.creatorVersion.upToFirstOccurrenceOf (" ", false, false) : juce::String ("0.5")) << nl
      << "</VERSION>" << nl << nl;
    s << "<PROJECT>" << nl
      << tab << "(PROJ_TITLE)" << tab << q (title) << nl
      << tab << "(PROJ_ORIGINATOR)" << tab << "\"Tonkori DAW\"" << nl
      << tab << "(PROJ_CREATE_DATE)" << tab << date << nl
      << tab << "(PROJ_NOTES)" << tab << "\"\"" << nl
      << tab << "(PROJ_CLIENT_DATA)" << tab << "\"\"" << nl
      << "</PROJECT>" << nl << nl;
    s << "<SYSTEM>" << nl
      << tab << "(SYS_SRC_OFFSET)" << tab << T (0) << nl
      << tab << "(SYS_BIT_DEPTH)" << tab << "24" << nl
      << "</SYSTEM>" << nl << nl;
    s << "<SEQUENCE>" << nl
      << tab << "(SEQ_TITLE)" << tab << q (title) << nl
      << tab << "(SEQ_SAMPLE_RATE)" << tab << "S" << sr << nl
      << tab << "(SEQ_FRAME_RATE)" << tab << fps << nl
      << tab << "(SEQ_ADL_LEVEL)" << tab << "1" << nl
      << tab << "(SEQ_CLEAN)" << tab << "FALSE" << nl
      << tab << "(SEQ_SORT)" << tab << "1" << nl
      << tab << "(SEQ_MULTICHAN)" << tab << "TRUE" << nl
      << tab << "(SEQ_DEST_START)" << tab << T (t.startSamples) << nl
      << "</SEQUENCE>" << nl << nl;
    s << "<TRACKLIST>" << nl << trackLines.joinIntoString (nl) << nl << "</TRACKLIST>" << nl << nl;
    s << "<SOURCE_INDEX>" << nl << sourceLines.joinIntoString (nl) << nl << "</SOURCE_INDEX>" << nl << nl;
    s << "<EVENT_LIST>" << nl << eventLines.joinIntoString (nl) << nl << "</EVENT_LIST>" << nl << nl;
    s << "</ADL>" << nl;

    if (muted > 0) report.note (juce::String (muted) + " muted clip" + (muted == 1 ? " was" : "s were") + " left out");
    if (! t.markers.empty()) report.note ("Markers aren't written to the ADL: File > Export > Markers writes them");
    if (t.rate().den == 1001)
        report.note ("The ADL counts clock time in " + juce::String (fps) + "-frame seconds: positions are exact to the sample, and an application reading it as "
                     + juce::String (t.rate().name) + " timecode may show times a little apart");
    report.ok = true;
    return s;
}

//==============================================================================
bool read (const juce::String& text, tl::Timeline& out, tl::Report& report)
{
    report.format = "AES31 ADL";
    int sr = 48000, fps = 25;
    juce::String destStart;
    std::map<int, juce::String> trackNames;
    struct Source { juce::String path, name; juce::String fileIn; };
    std::map<int, Source> sources;
    struct Entry { int src = 0; std::vector<int> srcCh, destCh; juce::String srcIn, destIn, destOut, name, fadeIn, fadeOut, inShape, outShape; double gain = 0; };
    std::vector<Entry> entries;

    for (auto raw : juce::StringArray::fromLines (text))
    {
        const auto line = raw.trim();
        if (line.isEmpty()) continue;
        if (line.startsWithChar ('<')) continue;                 // <SEQUENCE>, </EVENT_LIST> ...
        const auto tok = tokens (line);
        if (tok.isEmpty()) continue;
        const auto key = tok[0];
        if (key == "(SEQ_SAMPLE_RATE)") sr = juce::jmax (8000, tok[1].retainCharacters ("0123456789").getIntValue());
        else if (key == "(SEQ_FRAME_RATE)") fps = juce::jmax (1, juce::roundToInt (tok[1].retainCharacters ("0123456789.").getDoubleValue()));
        else if (key == "(SEQ_DEST_START)") destStart = tok[1];
        else if (key == "(PROJ_TITLE)" && out.title.isEmpty()) out.title = tok[1];
        else if (key == "(SEQ_TITLE)" && tok[1].isNotEmpty()) out.title = tok[1];
        else if (key == "(Track)" && tok.size() >= 2) trackNames[tok[1].getIntValue()] = tok.size() > 2 ? tok[2].trim() : juce::String();
        else if (key == "(Index)" && tok.size() >= 4)
        {
            Source s;
            s.path = tl::pathFromUrl (tok[3]);
            s.name = tok.size() > 7 && tok[7] != "_" ? tok[7] : juce::String();
            s.fileIn = tok.size() > 5 ? tok[5] : juce::String();
            sources[tok[1].getIntValue()] = s;
        }
        else if (key == "(Entry)")
        {
            // (Entry) n (Cut) I src srcCh destCh srcIn destIn destOut [status]
            if (tok.size() < 10 || tok[2] != "(Cut)") { entries.push_back ({}); entries.back().src = -1; continue; }
            Entry e;
            e.src = tok[4].getIntValue();
            e.srcCh = parseRange (tok[5]);
            e.destCh = parseRange (tok[6]);
            e.srcIn = tok[7]; e.destIn = tok[8]; e.destOut = tok[9];
            entries.push_back (e);
        }
        else if (! entries.empty() && entries.back().src >= 0)
        {
            auto& e = entries.back();
            if (key == "(Rem)" && tok.size() >= 3 && tok[1] == "NAME") e.name = tok[2];
            else if ((key == "(Infade)" || key == "(InFade)") && tok.size() >= 2) { e.fadeIn = tok[1]; e.inShape = tok.size() > 2 ? tok[2] : juce::String ("LIN"); }
            else if ((key == "(Outfade)" || key == "(OutFade)") && tok.size() >= 2) { e.fadeOut = tok[1]; e.outShape = tok.size() > 2 ? tok[2] : juce::String ("LIN"); }
            else if (key == "(Gain)") e.gain = gainOf (tok);
        }
    }

    out.sampleRate = sr;
    out.rateIndex = tc::closestRate (fps, false);
    juce::int64 start = 0;
    if (destStart.isNotEmpty()) parseTcf (destStart, sr, fps, start);
    out.startSamples = start;

    // list tracks grouped into session tracks: "Vocals.L" + "Vocals.R" -> one stereo track
    struct Group { juce::String name; int first = 0, count = 0; };
    std::vector<Group> groups;
    std::map<int, size_t> groupOf;
    for (auto& [num, name] : trackNames)
    {
        const auto [base, ch] = channelSuffix (name);
        if (ch > 0 && ! groups.empty() && groups.back().name == base && groups.back().first + groups.back().count == num && ch == groups.back().count)
            ++groups.back().count;
        else
            groups.push_back ({ ch >= 0 ? base : (name.isNotEmpty() ? name : "Track " + juce::String (num)), num, 1 });
        groupOf[num] = groups.size() - 1;
    }
    std::map<size_t, tl::Track> tracks;
    int bad = 0;
    std::set<juce::String> seen;                // a mono clip routed to both sides of a stereo track is one clip
    for (auto& e : entries)
    {
        if (e.src < 0 || e.destCh.empty()) { ++bad; continue; }
        juce::int64 srcIn = 0, dIn = 0, dOut = 0;
        if (! parseTcf (e.srcIn, sr, fps, srcIn) || ! parseTcf (e.destIn, sr, fps, dIn) || ! parseTcf (e.destOut, sr, fps, dOut) || dOut <= dIn) { ++bad; continue; }
        const int firstDest = e.destCh.front();
        if (groupOf.count (firstDest) == 0)
        {
            groups.push_back ({ "Track " + juce::String (firstDest), firstDest, 1 });
            groupOf[firstDest] = groups.size() - 1;
        }
        const auto g = groupOf[firstDest];
        const auto dedupe = juce::String ((int) g) + "|" + juce::String (e.src) + "|" + (e.srcCh.empty() ? juce::String() : juce::String (e.srcCh[0]))
                            + "|" + juce::String (e.srcCh.size()) + "|" + juce::String (srcIn) + "|" + juce::String (dIn) + "|" + juce::String (dOut);
        if (! seen.insert (dedupe).second) continue;

        tl::Clip c;
        const auto& s = sources[e.src];
        if (s.path.startsWithChar ('/')) c.file = juce::File (s.path);
        c.sourceName = s.name.isNotEmpty() ? s.name : s.path.fromLastOccurrenceOf ("/", false, false);
        c.name = e.name.isNotEmpty() ? e.name : c.sourceName.upToLastOccurrenceOf (".", false, false);
        c.start = dIn - start;
        c.length = dOut - dIn;
        juce::int64 fileIn = 0;
        if (s.fileIn.isNotEmpty() && parseTcf (s.fileIn, sr, fps, fileIn)) c.offset = srcIn - fileIn;
        else { c.offset = srcIn; c.offsetIsSourceTimecode = true; }
        for (auto ch : e.srcCh) c.channels.push_back (ch - 1);
        juce::int64 f = 0;
        if (e.fadeIn.isNotEmpty() && parseTcf (e.fadeIn, sr, fps, f) && f > 0) c.fadeIn = { f, e.inShape.equalsIgnoreCase ("LIN") ? "linear" : "equalPower" };
        if (e.fadeOut.isNotEmpty() && parseTcf (e.fadeOut, sr, fps, f) && f > 0) c.fadeOut = { f, e.outShape.equalsIgnoreCase ("LIN") ? "linear" : "equalPower" };
        c.gainDb = e.gain;
        auto& tr = tracks[g];
        tr.name = groups[g].name;
        tr.channels = groups[g].count;
        tr.clips.push_back (std::move (c));
    }

    for (auto& [g, tr] : tracks)
    {
        std::stable_sort (tr.clips.begin(), tr.clips.end(), [] (const tl::Clip& a, const tl::Clip& b) { return a.start < b.start; });
        for (size_t i = 0; i < tr.clips.size(); ++i)
        {
            const auto& c = tr.clips[i];
            const bool xIn = i > 0 && tr.clips[i - 1].end() > c.start && c.fadeIn.length > 0;
            if (xIn) ++report.crossfades;
            else if (c.fadeIn.length > 0) ++report.fades;
            const bool xOut = i + 1 < tr.clips.size() && c.end() > tr.clips[i + 1].start && c.fadeOut.length > 0;
            if (c.fadeOut.length > 0 && ! xOut) ++report.fades;
        }
        report.clips += (int) tr.clips.size();
        out.tracks.push_back (std::move (tr));
    }
    report.tracks = (int) out.tracks.size();
    if (bad > 0) report.note (juce::String (bad) + " entr" + (bad == 1 ? "y" : "ies") + " that aren't cuts, or that Tonkori couldn't read, were left out");
    if (out.tracks.empty()) { report.error = "it has no events"; return false; }
    report.ok = true;
    return true;
}
}

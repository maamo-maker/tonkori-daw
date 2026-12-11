// Included by EngineSelfTest.cpp. Lane C, interchange: CMX EDL, Final Cut XML (FCP 7 and FCPXML) and AES31
// ADL written from a session and read back into a new one, MXF audio written and read, and the AAF for
// Media Composer with its OP-Atom media. Each format must give back every clip within one sample of where
// it was, at the session's rate (the "done when" of the interchange build); the frame-based formats (EDL,
// FCP 7 XML) on a session whose clips sit on frames, and they must say which clips they moved otherwise.

#include "exchange/Timeline.h"
#include "exchange/TimelineSession.h"
#include "exchange/Edl.h"
#include "exchange/FcpXml.h"
#include "exchange/Adl.h"
#include "exchange/Mxf.h"
#include <libaaf.h>

namespace interchangetest
{
    namespace tl = tonkori::exchange::tl;
    using aafexport::noise;

    constexpr int sr = 48000;
    constexpr juce::int64 frame = sr / 25;          // 1920 samples: the test session runs at 25 fps

    struct Media { juce::File mono, stereo, stamped; };

    inline Media makeMedia (const juce::File& dir)
    {
        Media m;
        dir.createDirectory();
        m.mono = dir.getChildFile ("Dialog A.wav");
        m.stereo = dir.getChildFile ("Music Bed.wav");
        m.stamped = dir.getChildFile ("Boom 2.wav");          // a BWF timestamp of 10:00:00:00
        writeWav (m.mono, noise (1, sr * 8, 11, 0.3f), sr, 24);
        writeWav (m.stereo, noise (2, sr * 8, 12, 0.25f), sr, 24);
        {
            m.stamped.deleteFile();
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (m.stamped);
            std::unordered_map<juce::String, juce::String> meta;
            meta[juce::WavAudioFormat::bwavTimeReference] = juce::String ((juce::int64) sr * 36000);
            juce::WavAudioFormat wav;
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24).withMetadataValues (meta));
            const auto b = noise (1, sr * 6, 13, 0.3f);
            if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        return m;
    }

    inline te::WaveAudioClip* place (te::AudioTrack& t, const juce::File& f, juce::int64 start, juce::int64 len, juce::int64 offset)
    {
        auto c = t.insertWaveClip (f.getFileNameWithoutExtension(), f,
                                   { { te::TimePosition::fromSeconds ((double) start / sr), te::TimePosition::fromSeconds ((double) (start + len) / sr) },
                                     te::TimeDuration::fromSeconds ((double) offset / sr) }, false);
        return c.get();
    }

    inline void fade (te::WaveAudioClip& c, bool in, juce::int64 len, const char* shape)
    {
        tonkori::fades::setLength (c, in, te::TimeDuration::fromSeconds ((double) len / sr));
        tonkori::fades::setSpec (c, in, tonkori::FadeSpec::fromString (shape));
    }

    /** The test session, 25 fps from 01:00:00:00: a mono dialog track (fade in, clip gain, a clip
        crossfading into the next, a fade out, a clip from a time-stamped file), a stereo music track
        with a crossfade, and a mono track whose clips overlap without a crossfade (two layers).
        `nudge` moves every position off the frame grid by that many samples (0: all on frames). */
    inline std::unique_ptr<te::Edit> makeSession (te::Engine& engine, const juce::File& file, const Media& m, juce::int64 nudge)
    {
        auto edit = aaftest::freshEdit (engine, file);
        tonkori::fades::setAutoFade (*edit, false, 3.0);
        tonkori::tc::setRate (*edit, tonkori::tc::r25, nullptr);
        tonkori::tc::setStart (*edit, 3600.0, nullptr);
        const auto n = nudge;

        auto* dialog = aafexport::track (*edit, "Dialog");
        auto* d1 = place (*dialog, m.mono, 25 * frame + n, 40 * frame + 3 * n, 10 * frame + 5 * n);
        fade (*d1, true, 5 * frame + n, "linear");
        d1->setGainDB (-3.0f);
        auto* d2 = place (*dialog, m.mono, 70 * frame + 2 * n, 30 * frame, 60 * frame + n);
        fade (*d2, false, 4 * frame, "equalPower");                                       // crossfades into d3
        auto* d3 = place (*dialog, m.mono, 96 * frame + 2 * n, 20 * frame + n, 2 * frame);
        fade (*d3, true, 4 * frame, "equalPower");
        fade (*d3, false, 6 * frame, "linear");
        place (*dialog, m.stamped, 130 * frame + n, 25 * frame, 3 * frame + 7 * n);

        auto* music = aafexport::track (*edit, "Music");
        auto* b1 = place (*music, m.stereo, 0, 60 * frame + n, 0);
        fade (*b1, false, 8 * frame, "linear");
        auto* b2 = place (*music, m.stereo, 52 * frame + n, 50 * frame, 70 * frame);
        fade (*b2, true, 8 * frame, "linear");

        auto* fx = aafexport::track (*edit, "FX");
        place (*fx, m.mono, 10 * frame, 30 * frame, 0);
        place (*fx, m.mono, 20 * frame + n, 30 * frame, 100 * frame);                        // overlaps the first: a second layer

        if (auto mk = edit->getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (2.0), te::TimeDuration(), nullptr))
            mk->setName ("Scene 2");
        te::EditFileOperations (*edit).save (true, true, false);
        return edit;
    }

    /** First samples of a clip's audio as it plays from its source, for comparing media. */
    inline std::vector<float> head (const tl::Clip& c, int n = 4096)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (c.file));
        std::vector<float> v;
        if (r == nullptr) return v;
        juce::AudioBuffer<float> b ((int) r->numChannels, n);
        r->read (&b, 0, n, c.offset, true, true);
        const int ch = c.channels.empty() ? 0 : c.channels[0];
        for (int i = 0; i < n; ++i) v.push_back (b.getSample (juce::jlimit (0, (int) r->numChannels - 1, ch), i));
        return v;
    }

    struct Compare
    {
        int clips = 0, missing = 0, offMedia = 0;
        juce::int64 worstStart = 0, worstLength = 0, worstOffset = 0, worstFade = 0;
        double worstGain = 0;
        juce::StringArray problems;
    };

    /** Every clip of `a` found in `b` (same track name and order of start), positions compared in samples. */
    inline Compare compare (const tl::Timeline& a, const tl::Timeline& b, bool fades, bool gain, bool media)
    {
        Compare r;
        std::map<juce::String, std::vector<const tl::Clip*>> byTrack;
        for (auto& t : b.tracks)
        {
            auto name = t.name.upToFirstOccurrenceOf (" (", false, false);
            for (auto& c : t.clips) byTrack[name].push_back (&c);
        }
        for (auto& [name, list] : byTrack)
            std::sort (list.begin(), list.end(), [] (auto* x, auto* y) { return x->start != y->start ? x->start < y->start : x->offset < y->offset; });
        for (auto& t : a.tracks)
        {
            std::vector<const tl::Clip*> mine;
            for (auto& c : t.clips) if (! c.muted) mine.push_back (&c);
            std::sort (mine.begin(), mine.end(), [] (auto* x, auto* y) { return x->start != y->start ? x->start < y->start : x->offset < y->offset; });
            auto& theirs = byTrack[t.name];
            if (theirs.size() != mine.size()) r.problems.add (t.name + ": " + juce::String ((int) mine.size()) + " clips, read back " + juce::String ((int) theirs.size()));
            for (size_t i = 0; i < std::min (mine.size(), theirs.size()); ++i)
            {
                const auto& x = *mine[i];
                const auto& y = *theirs[i];
                ++r.clips;
                r.worstStart = std::max (r.worstStart, std::abs (x.start - y.start));
                r.worstLength = std::max (r.worstLength, std::abs (x.length - y.length));
                r.worstOffset = std::max (r.worstOffset, std::abs (x.offset - y.offset));
                if (fades)
                {
                    r.worstFade = std::max (r.worstFade, std::abs (x.fadeIn.length - y.fadeIn.length));
                    r.worstFade = std::max (r.worstFade, std::abs (x.fadeOut.length - y.fadeOut.length));
                }
                if (gain) r.worstGain = std::max (r.worstGain, std::abs (x.gainDb - y.gainDb));
                if (media)
                {
                    if (! y.file.existsAsFile()) ++r.missing;
                    else if (head (x) != head (y)) ++r.offMedia;
                }
            }
        }
        return r;
    }

    juce::String describe (const Compare& c)
    {
        juce::String s;
        s << c.clips << " clips; worst start " << c.worstStart << ", length " << c.worstLength << ", offset " << c.worstOffset << " samples";
        if (c.worstFade > 0) s << ", fades " << c.worstFade;
        if (c.worstGain > 0.0001) s << ", gain " << juce::String (c.worstGain, 3) << " dB";
        if (c.missing > 0) s << "; " << c.missing << " without media";
        if (c.offMedia > 0) s << "; " << c.offMedia << " playing other audio";
        if (! c.problems.isEmpty()) s << "; " << c.problems.joinIntoString ("; ");
        return s;
    }

    enum class Fmt { edl, xmeml, fcpxml, adl };
    const char* nameOf (Fmt f) { return f == Fmt::edl ? "CMX EDL" : f == Fmt::xmeml ? "FCP 7 XML" : f == Fmt::fcpxml ? "FCPXML" : "AES31 ADL"; }
    const char* extOf (Fmt f) { return f == Fmt::edl ? "edl" : f == Fmt::xmeml ? "xml" : f == Fmt::fcpxml ? "fcpxml" : "adl"; }

    /** Writes a session as `f` (media copied beside it) and reads it back into a fresh session: what the
        session holds afterwards, as a timeline, and the two reports. */
    struct RoundTrip { tl::Timeline before, after; tl::Report written, read; std::unique_ptr<te::Edit> edit; juce::File list; juce::String text; };

    inline RoundTrip roundTrip (te::Engine& engine, te::Edit& edit, Fmt f, const juce::File& dir, const juce::String& tag)
    {
        RoundTrip rt;
        rt.before = tl::snapshot (edit, sr, nullptr, rt.written);
        auto t = rt.before;
        rt.list = dir.getChildFile (tag + "." + extOf (f));
        tl::MediaOptions mo;
        mo.folder = dir.getChildFile (tag + " Media");
        mo.folder.deleteRecursively();
        if (! tl::collectMedia (t, mo, rt.written)) return rt;
        auto info = [] (const juce::File& file) -> std::pair<int, juce::int64>
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
            return r != nullptr ? std::pair<int, juce::int64> { (int) r->numChannels, r->lengthInSamples } : std::pair<int, juce::int64> { 1, 0 };
        };
        auto stamp = [] (const juce::File& file) { return tl::fileTimecodeSamples (file, sr); };
        switch (f)
        {
            case Fmt::edl:    rt.text = tonkori::exchange::edl::write (t, { tag, stamp }, rt.written); break;
            case Fmt::xmeml:  rt.text = tonkori::exchange::fcpxml::writeXmeml (t, { tag, info }, rt.written); break;
            case Fmt::fcpxml: rt.text = tonkori::exchange::fcpxml::writeFcpxml (t, { tag, info }, rt.written); break;
            case Fmt::adl:    rt.text = tonkori::exchange::adl::write (t, { tag, "self-test", info, stamp }, rt.written); break;
        }
        rt.list.replaceWithText (rt.text);

        tl::Timeline back;
        const auto text = rt.list.loadFileAsString();
        bool ok = false;
        switch (f)
        {
            case Fmt::edl:    ok = tonkori::exchange::edl::read (text, sr, tonkori::tc::r25, back, rt.read); break;
            case Fmt::xmeml:
            case Fmt::fcpxml: ok = tonkori::exchange::fcpxml::read (text, sr, back, rt.read); break;
            case Fmt::adl:    ok = tonkori::exchange::adl::read (text, back, rt.read); break;
        }
        if (! ok) return rt;

        tl::ImportOptions io;
        io.listFile = rt.list;
        io.mediaFolder = dir.getChildFile (tag + " (imported media)");
        io.takeTimecode = true;
        tl::Importer imp (back, io);
        if (! imp.prepare()) { rt.read.error = imp.getReport().error; return rt; }
        rt.edit = aaftest::freshEdit (engine, dir.getChildFile (tag + " read back.tracktionedit"));
        const auto applied = imp.apply (*rt.edit);
        rt.read.offline = applied.offline;
        tl::Report again;
        rt.after = tl::snapshot (*rt.edit, sr, nullptr, again);
        return rt;
    }

    //==============================================================================
    static void listTests (te::Engine& engine, const juce::File& root)
    {
        const auto dir = root.getChildFile ("interchange");
        dir.deleteRecursively();
        dir.createDirectory();
        const auto media = makeMedia (dir.getChildFile ("sources"));

        // 1. every format, a session on frames: every clip back within one sample, fades, gain, media
        {
            auto edit = makeSession (engine, dir.getChildFile ("on frames.tracktionedit"), media, 0);
            for (auto f : { Fmt::edl, Fmt::xmeml, Fmt::fcpxml, Fmt::adl })
            {
                const auto tag = juce::String ("frames ") + extOf (f);
                auto rt = roundTrip (engine, *edit, f, dir, tag);
                if (rt.edit == nullptr)
                {
                    check (false, juce::String (nameOf (f)) + " round trip: " + (rt.written.error.isNotEmpty() ? rt.written.error : rt.read.error));
                    continue;
                }
                const auto c = compare (rt.before, rt.after, true, true, true);
                const bool tcBack = std::abs (tonkori::tc::startSeconds (*rt.edit) - 3600.0) < 1.0e-9 && tonkori::tc::rateIndex (*rt.edit) == tonkori::tc::r25;
                check (c.problems.isEmpty() && c.clips == 8 && c.worstStart <= 1 && c.worstLength <= 1 && c.worstOffset <= 1 && c.worstFade <= 1
                         && c.worstGain < 0.01 && c.missing == 0 && c.offMedia == 0 && tcBack && rt.written.movedToFrames == 0,
                       juce::String (nameOf (f)) + ", a 25 fps session on frames written and read back: " + describe (c)
                         + "; timecode " + (tcBack ? "25 fps from 01:00:00:00" : "lost") + "; " + rt.written.summary());
            }
        }

        // 2. off the frame grid: the sample-accurate formats keep every sample; the frame-based ones move clips onto
        //    frames, say so, and move none by more than half a frame
        {
            auto edit = makeSession (engine, dir.getChildFile ("off frames.tracktionedit"), media, 7);
            for (auto f : { Fmt::adl, Fmt::fcpxml, Fmt::edl, Fmt::xmeml })
            {
                const auto tag = juce::String ("samples ") + extOf (f);
                auto rt = roundTrip (engine, *edit, f, dir, tag);
                if (rt.edit == nullptr) { check (false, juce::String (nameOf (f)) + " off frames: " + rt.read.error); continue; }
                const auto c = compare (rt.before, rt.after, false, false, false);
                if (f == Fmt::adl || f == Fmt::fcpxml)
                    check (c.problems.isEmpty() && c.worstStart <= 1 && c.worstLength <= 1 && c.worstOffset <= 1,
                           juce::String (nameOf (f)) + " keeps clips off the frame grid to the sample: " + describe (c));
                else
                    check (c.problems.isEmpty() && rt.written.movedToFrames > 0 && c.worstStart <= frame / 2 && c.worstOffset <= frame / 2,
                           juce::String (nameOf (f)) + " moves clips off the frame grid onto frames and says so (" + juce::String (rt.written.movedToFrames)
                             + " clips, by up to " + juce::String (rt.written.mostMoved) + " samples): " + describe (c));
            }
        }

        // 3. the EDL as conform tools and other editors write it: Avid's AA/V, A3 and A4 through AUD, a dissolve,
        //    a fade from black, drop-frame timecode, a speed change it says it skipped
        {
            const juce::String edlText =
                "TITLE: REEL 1 CONFORM\r\nFCM: DROP FRAME\r\n\r\n"
                "001  AX       AA/V  C        00:00:10;00 00:00:15;00 01:00:00;00 01:00:05;00\r\n"
                "* FROM CLIP NAME: Scene 4 Take 2\r\n* SOURCE FILE: S04T02.wav\r\n"
                "002  AX       NONE  C        00:00:20;00 00:00:22;00 01:00:05;00 01:00:07;00\r\n"
                "AUD  3    4\r\n* FROM CLIP NAME: Wild Track\r\n"
                "003  AX       A     C        00:00:15;00 00:00:15;00 01:00:05;00 01:00:05;00\r\n"
                "003  AX       A     D    030 00:01:00;00 00:01:04;00 01:00:05;00 01:00:09;00\r\n"
                "* FROM CLIP NAME: Scene 4 Take 2\r\n* TO CLIP NAME: Scene 5 Take 1\r\n* SOURCE FILE: S05T01.wav\r\n"
                "004  BL       A2    C        00:00:00;00 00:00:00;00 01:00:09;00 01:00:09;00\r\n"
                "004  AX       A2    D    015 00:02:00;00 00:02:03;00 01:00:09;00 01:00:12;00\r\n"
                "M2   AX       050.0                00:02:00;00\r\n"
                "* TO CLIP NAME: Room Tone\r\n";
            tl::Timeline t;
            tl::Report r;
            const bool ok = tonkori::exchange::edl::read (edlText, sr, tonkori::tc::r2997ndf, t, r);
            std::map<juce::String, const tl::Track*> tracks;
            for (auto& tr : t.tracks) tracks[tr.name] = &tr;
            const bool dropRate = t.rateIndex == tonkori::tc::r2997df;
            const bool fourChannels = tracks.count ("A") && tracks.count ("A2") && tracks.count ("A3") && tracks.count ("A4");
            const tl::Clock clock (sr, tonkori::tc::rate (tonkori::tc::r2997df));
            bool crossfade = false, fadeIn = false;
            if (tracks.count ("A"))
            {
                const auto& a = tracks["A"]->clips;
                crossfade = a.size() == 2 && a[0].fadeOut.length == a[1].fadeIn.length && std::abs (a[1].fadeIn.length - clock.frameStart (30)) <= 1 && a[0].end() > a[1].start
                            && a[1].name == "Scene 5 Take 1" && a[1].sourceName == "S05T01.wav";
            }
            if (tracks.count ("A2"))
            {
                const auto& a2 = tracks["A2"]->clips;
                fadeIn = a2.size() == 2 && a2[1].name == "Room Tone" && std::abs (a2[1].fadeIn.length - clock.frameStart (15)) <= 1;
            }
            const bool hour = t.startSamples == clock.frameStart (*tonkori::tc::parse ("01:00:00;00", tonkori::tc::rate (tonkori::tc::r2997df)));
            check (ok && dropRate && fourChannels && crossfade && fadeIn && hour && r.notes.joinIntoString (" ").contains ("speed"),
                   "CMX EDL as Avid writes it: drop-frame from FCM, channels A to A4 (AA/V, NONE with AUD 3 4), a 30-frame dissolve as a crossfade, a fade from black, "
                   "the M2 speed change noted, the session at 01:00:00;00 (" + r.summary() + ")");
        }

        // 4. FCP 7 XML as Premiere writes it: a centred crossfade (clips at -1), Audio Levels, a disabled clip
        {
            const juce::String xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE xmeml>
<xmeml version="4"><sequence id="sequence-1"><name>Cut 3</name><rate><timebase>24</timebase><ntsc>TRUE</ntsc></rate>
<timecode><rate><timebase>24</timebase><ntsc>TRUE</ntsc></rate><string>00:59:58:00</string><frame>86352</frame><displayformat>NDF</displayformat></timecode>
<media><video><track><clipitem id="v1"><name>Picture</name><start>0</start><end>100</end></clipitem></track></video>
<audio><track MZ.TrackName="Dialogue" premiereTrackType="Mono">
<clipitem id="clipitem-1"><name>Line 1</name><enabled>TRUE</enabled><start>48</start><end>-1</end><in>24</in><out>96</out>
<file id="file-1"><name>line1.wav</name><pathurl>file://localhost/Volumes/Edit/line1.wav</pathurl><media><audio><channelcount>1</channelcount></audio></media></file>
<filter><effect><name>Audio Levels</name><effectid>audiolevels</effectid><parameter><parameterid>level</parameterid><value>0.5</value></parameter></effect></filter></clipitem>
<transitionitem><start>110</start><end>130</end><alignment>center</alignment><effect><name>Constant Power</name><effectid>KGAudioTransCrossFade3dB</effectid></effect></transitionitem>
<clipitem id="clipitem-2"><name>Line 2</name><enabled>FALSE</enabled><start>-1</start><end>200</end><in>300</in><out>370</out><file id="file-1"/></clipitem>
</track></audio></media></sequence></xmeml>)";
            tl::Timeline t;
            tl::Report r;
            const bool ok = tonkori::exchange::fcpxml::read (xml, sr, t, r);
            const tl::Clock clock (sr, tonkori::tc::rate (tonkori::tc::r23976));
            bool good = ok && t.rateIndex == tonkori::tc::r23976 && t.tracks.size() == 1 && t.tracks[0].name == "Dialogue" && t.tracks[0].clips.size() == 2;
            juce::String why;
            if (good)
            {
                const auto& a = t.tracks[0].clips[0];
                const auto& b = t.tracks[0].clips[1];
                const auto f0 = clock.frameOf (t.startSamples);
                auto rel = [&] (juce::int64 fr) { return clock.frameStart (f0 + fr) - t.startSamples; };
                good = a.start == rel (48) && a.end() == rel (130) && a.offset == clock.frameStart (24) && a.fadeOut.length == rel (130) - rel (110)
                       && std::abs (a.gainDb + 6.0206) < 0.01 && b.start == rel (110) && b.end() == rel (200) && b.offset == clock.frameStart (300 - 10)
                       && b.fadeIn.length == a.fadeOut.length && b.muted && ! a.muted && a.sourceName == "line1.wav" && a.file.getFullPathName() == "/Volumes/Edit/line1.wav";
                why << "a " << a.start << "-" << a.end() << " off " << a.offset << ", b " << b.start << "-" << b.end() << " off " << b.offset;
            }
            check (good && r.notes.joinIntoString (" ").contains ("video"),
                   "FCP 7 XML as Premiere writes it: 23.976 fps, a centred crossfade between clips at -1, Audio Levels as clip gain, a disabled clip muted, the file's path, video counted (" + why + ")");
        }

        // 5. FCPXML as Final Cut writes it: a clip wrapping its audio, connected clips, a gap, rational times
        {
            const juce::String xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE fcpxml>
<fcpxml version="1.11"><resources>
<format id="r1" frameDuration="1001/30000s" width="1920" height="1080"/>
<asset id="r2" name="VO" start="0s" duration="480000/48000s" hasAudio="1" audioChannels="1" audioRate="48000"><media-rep kind="original-media" src="file:///Users/me/VO.wav"/></asset>
<asset id="r3" name="Bed" start="3600s" duration="960000/48000s" hasAudio="1" audioChannels="2" audioRate="48000"><media-rep kind="original-media" src="file:///Users/me/Bed%20Mix.wav"/></asset>
</resources><library><event name="E"><project name="Spot"><sequence format="r1" tcStart="0s" tcFormat="DF" duration="3003/300s">
<spine><gap name="Gap" offset="0s" start="3600s" duration="3003/300s">
<marker start="3601s" duration="1001/30000s" value="Hit"/>
<clip name="Wrapped" lane="-1" offset="3602s" start="10s" duration="96077/48000s"><audio ref="r2" offset="10s" start="1s" duration="5s"/></clip>
<asset-clip ref="r3" lane="-2" offset="7201/2s" name="Bed" start="3601s" duration="4s" enabled="0"><adjust-volume amount="-6dB"><param name="amount"><fadeIn type="linear" duration="24000/48000s"/></param></adjust-volume></asset-clip>
</gap></spine></sequence></project></event></library></fcpxml>)";
            tl::Timeline t;
            tl::Report r;
            const bool ok = tonkori::exchange::fcpxml::read (xml, sr, t, r);
            bool good = ok && t.rateIndex == tonkori::tc::r2997df && t.tracks.size() == 2 && t.markers.size() == 1;
            juce::String why;
            if (good)
            {
                const auto& vo = t.tracks[0].clips.at (0);
                const auto& bed = t.tracks[1].clips.at (0);
                good = vo.start == (juce::int64) sr * 2 && vo.length == 96077 && vo.offset == (juce::int64) sr * 1 && vo.sourceName == "VO.wav"
                       && bed.start == sr / 2
                       && bed.offset == (juce::int64) sr * 1 && bed.length == (juce::int64) sr * 4 && bed.muted && std::abs (bed.gainDb + 6.0) < 1.0e-6
                       && bed.fadeIn.length == sr / 2 && bed.file.getFullPathName() == "/Users/me/Bed Mix.wav" && t.markers[0].position == (juce::int64) sr;
                why << "VO " << vo.start << " len " << vo.length << " off " << vo.offset << "; Bed " << bed.start << " off " << bed.offset;
            }
            check (good, "FCPXML as Final Cut writes it: 29.97 drop, a clip wrapping its audio and a connected asset clip on lanes under a gap, "
                         "rational times to the sample, volume and fade, a disabled clip, a marker (" + why + ")");
        }

        // 6. an ADL as broadcast systems write it (Netia's form): '.' time code at 25 fps, stereo sources by "1~2",
        //    no source timestamps in the index (the file's BWF timestamp counts)
        {
            const auto boom = media.stamped;
            const juce::String adlText = "<ADL>\n<VERSION>\n\t(ADL_ID)\t\"\"\n\t(VER_ADL_VERSION)\t01.02\n</VERSION>\n<SEQUENCE>\n"
                "\t(SEQ_SAMPLE_RATE)\tS48000\n\t(SEQ_FRAME_RATE)\t25\n\t(SEQ_DEST_START)\t00.00.00.00/0000\n</SEQUENCE>\n"
                "<TRACKLIST>\n\t(Track)\t1\t\" Chn 1\"\n\t(Track)\t2\t\" Chn 2\"\n</TRACKLIST>\n<SOURCE_INDEX>\n"
                "\t(Index)\t0000 (F) \"URL:file://localhost" + boom.getFullPathName().replace (" ", "%20") + "\"\n</SOURCE_INDEX>\n<EVENT_LIST>\n"
                "(Entry) 0001 (Cut) I 0000 1  1   10.00.01.00/0000  00.00.04.11/1152  00.00.09.00/0000  R\n"
                "\t(Infade)\t00.00.00.10/0000\tLIN\t_\t_\t_\n"
                "</EVENT_LIST>\n</ADL>\n";
            tl::Timeline t;
            tl::Report r;
            const bool ok = tonkori::exchange::adl::read (adlText, t, r);
            bool good = ok && t.tracks.size() == 1 && ! t.tracks[0].clips.empty();
            juce::String why;
            if (good)
            {
                tl::ImportOptions io;
                io.listFile = dir.getChildFile ("netia.adl");
                io.mediaFolder = dir.getChildFile ("netia media");
                tl::Importer imp (t, io);
                imp.prepare();
                const auto& c = imp.getTimeline().tracks[0].clips[0];
                good = c.start == (juce::int64) sr * 4 + 11 * frame + 1152 && c.end() == (juce::int64) sr * 9 && c.offset == (juce::int64) sr && c.fadeIn.length == 10 * frame
                       && c.file == boom;
                why << "at " << c.start << ", offset " << c.offset << " (the source timecode less the file's 10:00:00:00)";
            }
            check (good, "AES31 ADL as Netia writes it: '.' time code at 25 fps with samples, its fade, the source in counted from the file's BWF timestamp (" + why + ")");
        }

        // 7. the time code character form, exact for every sample at 44.1 kHz and 24, 25, 30 frames
        {
            bool all = true;
            juce::String bad;
            for (int fps : { 24, 25, 30 })
                for (juce::int64 s : { (juce::int64) 0, (juce::int64) 1, (juce::int64) 1837, (juce::int64) 1838, (juce::int64) 44099, (juce::int64) 44100 * 3600 + 12345, (juce::int64) 44100 * 86399 + 44099 })
                {
                    juce::int64 back = -1;
                    const auto text = tonkori::exchange::adl::tcf (s, 44100, fps);
                    if (! tonkori::exchange::adl::parseTcf (text, 44100, fps, back) || back != s) { all = false; bad << text << " "; }
                }
            check (all, "AES31 time code character form round-trips every sample at 44.1 kHz, 24, 25 and 30 frames " + bad);
        }

        // 8. a list whose media isn't there: the clips are placed offline, where the files belong
        {
            tl::Timeline t;
            tl::Report r;
            const juce::String edlText = "TITLE: MISSING\nFCM: NON-DROP FRAME\n001  AX       A     C        00:00:00:00 00:00:02:00 01:00:00:00 01:00:02:00\n* FROM CLIP NAME: Gone\n* SOURCE FILE: Gone.wav\n";
            tonkori::exchange::edl::read (edlText, sr, tonkori::tc::r25, t, r);
            tl::ImportOptions io;
            io.listFile = dir.getChildFile ("missing.edl");
            io.mediaFolder = dir.getChildFile ("missing media");
            tl::Importer imp (t, io);
            const bool prepared = imp.prepare();
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("missing.tracktionedit"));
            const auto rep = imp.apply (*edit);
            const auto clips = te::getAudioTracks (*edit).isEmpty() ? 0 : te::getAudioTracks (*edit)[0]->getClips().size();
            check (prepared && rep.ok && rep.offline == 1 && clips == 1 && imp.getReport().missing.size() == 1,
                   "A list whose media is missing: the clip is placed offline and the file named as missing (" + rep.summary() + ")");
        }
    }

    //==============================================================================
    static void mxfTests (te::Engine& engine, const juce::File& root)
    {
        namespace mxf = tonkori::exchange::mxf;
        const auto dir = root.getChildFile ("mxf");
        dir.deleteRecursively();
        dir.createDirectory();

        // 1. OP-Atom out and back, 24 and 16-bit: bit for bit, 48 kHz mono, UMIDs, timecode
        for (int bits : { 24, 16 })
        {
            const auto src = dir.getChildFile ("stereo " + juce::String (bits) + ".wav");
            writeWav (src, noise (2, sr * 3 + 77, 21 + bits, 0.4f), sr, bits);
            double r0 = 0;
            const auto ref = readAll (src, r0);
            bool exact = true, probed = true;
            juce::StringArray umids;
            for (int ch = 0; ch < 2; ++ch)
            {
                mxf::Written w;
                const auto out = dir.getChildFile ("ch" + juce::String (ch + 1) + "_" + juce::String (bits) + ".mxf");
                const auto res = mxf::writeOpAtom (src, ch, out, "Test " + juce::String (ch + 1), "01:00:00:00", 25, 1, bits, w);
                if (res.failed()) { exact = false; probed = false; std::cout << "        " << res.getErrorMessage() << std::endl; continue; }
                umids.add (w.materialUmid);
                umids.add (w.fileUmid);
                const auto info = mxf::probe (out);
                probed = probed && info.opened && info.rate == sr && info.channels == 1 && info.audioStreams == 1 && info.videoStreams == 0
                         && info.bits == bits && info.timecode.startsWith ("01:00:00") && mxf::isMxf (out) && mxf::isAudioOnly (out);
                const auto back = dir.getChildFile ("back" + juce::String (ch + 1) + "_" + juce::String (bits) + ".wav");
                const auto dec = mxf::decodeToWav (out, back, 25.0);
                double r1 = 0;
                const auto got = readAll (back, r1);
                // FFmpeg's OP-Atom muxer writes whole edit units: the last frame is padded with silence
                if (dec.failed() || got.getNumChannels() != 1 || got.getNumSamples() < ref.getNumSamples() || got.getNumSamples() >= ref.getNumSamples() + (int) frame)
                { exact = false; continue; }
                for (int i = 0; i < ref.getNumSamples(); ++i) if (got.getSample (0, i) != ref.getSample (ch, i)) { exact = false; break; }
                for (int i = ref.getNumSamples(); i < got.getNumSamples(); ++i) if (got.getSample (0, i) != 0.0f) { exact = false; break; }
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rr (fm.createReaderFor (back));
                const auto stamp = rr != nullptr ? rr->metadataValues.getValue (juce::WavAudioFormat::bwavTimeReference, {}).getLargeIntValue() : 0;
                probed = probed && stamp == (juce::int64) sr * 3600;
            }
            bool distinct = umids.size() == 4;
            for (int i = 0; i < umids.size(); ++i)
                for (int j = 0; j < umids.size(); ++j) distinct = distinct && umids[i].length() == 66 && (i == j || umids[i] != umids[j]);
            check (exact && probed && distinct, "MXF OP-Atom, " + juce::String (bits) + "-bit: each channel written as a 48 kHz mono file with 01:00:00:00 and its own UMIDs, "
                                                  "read back bit for bit (the last edit unit padded with silence) with the timecode as the BWF timestamp");
        }
        check (! mxf::isMxf (dir.getChildFile ("stereo 24.wav")) && ! mxf::isAudioOnly (dir.getChildFile ("stereo 24.wav")), "A WAV isn't taken for an MXF");

        // 2. not 48 kHz: refused with a reason, nothing left behind
        {
            const auto src = dir.getChildFile ("441.wav");
            writeWav (src, noise (1, 44100, 31, 0.3f), 44100, 24);
            mxf::Written w;
            const auto out = dir.getChildFile ("441.mxf");
            const auto r = mxf::writeOpAtom (src, 0, out, "x", {}, 25, 1, 24, w);
            check (r.failed() && r.getErrorMessage().contains ("48 kHz") && ! out.exists(), "MXF OP-Atom at 44.1 kHz is refused, and no file is left");
        }

        // 3. the AAF for Media Composer: OP-Atom media in Avid MediaFiles, mobs named by the MXF's own UMIDs,
        //    read back through LibAAF with every clip within one sample and its audio bit for bit
        {
            const auto media = makeMedia (dir.getChildFile ("sources"));
            auto edit = makeSession (engine, dir.getChildFile ("mc.tracktionedit"), media, 7);
            const auto aaf = dir.getChildFile ("MC Turnover.aaf");
            auto o = aafexport::optionsFor (*edit, aaf, false);
            o.mediaComposer = true;
            tonkori::exchange::AafExporter ex (*edit, o);
            const bool ran = ex.run();
            const auto& rep = ex.getReport();
            const auto folder = dir.getChildFile ("Avid MediaFiles").getChildFile ("MXF").getChildFile ("MC Turnover");
            const auto files = folder.findChildFiles (juce::File::findFiles, false, "*.mxf");
            // every MXF file is a source mob of the AAF, and its material package the master mob, by UMID (read with LibAAF)
            int matched = 0;
            {
                std::vector<std::pair<std::array<uint8_t, 32>, std::array<uint8_t, 32>>> ids;      // (file, material)
                for (auto& f : files)
                {
                    const auto info = mxf::probe (f);
                    std::array<uint8_t, 32> fileId {}, materialId {};
                    if (tonkori::exchange::aafMobIdFromUmid (info.fileUmid, fileId) && tonkori::exchange::aafMobIdFromUmid (info.materialUmid, materialId))
                        ids.push_back ({ fileId, materialId });
                }
                if (auto* aafi = aafi_alloc (nullptr))
                {
                    if (aafi_load_file (aafi, aaf.getFullPathName().toRawUTF8()) == 0 && aafi->Audio != nullptr)
                        for (auto* ef = aafi->Audio->essenceFiles; ef != nullptr; ef = ef->next)
                            for (auto& [fileId, materialId] : ids)
                                if (ef->sourceMobID != nullptr && ef->masterMobID != nullptr
                                    && std::memcmp (ef->sourceMobID, fileId.data(), 32) == 0 && std::memcmp (ef->masterMobID, materialId.data(), 32) == 0)
                                    ++matched;
                    aafi_release (&aafi);
                }
            }
            tonkori::exchange::AafOptions io;
            io.mediaFolder = dir.getChildFile ("mc imported media");
            auto back = aaftest::freshEdit (engine, dir.getChildFile ("mc back.tracktionedit"));
            const auto ir = tonkori::exchange::importAaf (*back, aaf, io);
            tl::Report r1, r2;
            const auto before = tl::snapshot (*edit, sr, nullptr, r1);
            auto after = tl::snapshot (*back, sr, nullptr, r2);
            // the AAF splits stereo tracks into mono tracks (.L, .R) and layers into "Name (2)": compare by clip, per track name stem
            for (auto& t : after.tracks) t.name = t.name.upToFirstOccurrenceOf (".", false, false);
            tl::Timeline merged;
            std::map<juce::String, tl::Track> byName;
            for (auto& t : after.tracks)
            {
                auto& m = byName[t.name];
                m.name = t.name;
                for (auto& c : t.clips)
                {
                    bool dup = false;
                    for (auto& e : m.clips) dup = dup || (e.start == c.start && e.offset == c.offset && e.length == c.length);
                    if (! dup) m.clips.push_back (c);
                }
            }
            for (auto& [n, t] : byName) merged.tracks.push_back (t);
            merged.startSamples = after.startSamples;
            const auto c = compare (before, merged, false, true, false);
            const bool tc = std::abs (tonkori::tc::startSeconds (*back) - 3600.0) < 1.0e-6;
            check (ran && ir.ok && ! files.isEmpty() && matched == files.size() && c.problems.isEmpty() && c.clips == 8 && c.worstStart <= 1 && c.worstLength <= 1
                     && c.worstOffset <= 1 && ir.notes.joinIntoString (" ").contains ("MXF") && tc && ! dir.getChildFile (".MC Turnover media (writing)").exists(),
                   "AAF for Media Composer: " + juce::String (files.size()) + " OP-Atom files in Avid MediaFiles/MXF, read back through LibAAF: " + describe (c)
                     + (ran ? juce::String() : " (export: " + rep.error + ")") + (ir.ok ? juce::String() : " (import: " + ir.error + ")"));

            // the media plays what the session played: each read-back clip's first samples against the session's
            bool same = true;
            juce::String differs;
            for (auto& tb : merged.tracks)
                for (auto& cb : tb.clips)
                {
                    const tl::Clip* orig = nullptr;
                    const auto stem = tb.name.upToFirstOccurrenceOf (" (", false, false);
                    for (auto& ta : before.tracks)
                        if (ta.name == stem)
                            for (auto& ca : ta.clips) if (std::abs (ca.start - cb.start) <= 1 && std::abs (ca.offset - cb.offset) <= 1) orig = &ca;
                    if (orig == nullptr) { same = false; differs << tb.name << " at " << cb.start << ": no clip there in the session; "; continue; }
                    // the AAF's media is mono per channel: compare the first channel
                    auto x = head (*orig), y = head (cb);
                    if (x.size() != y.size() || x.empty()) { same = false; differs << tb.name << " at " << cb.start << ": " << (int) y.size() << " samples read; "; continue; }
                    for (size_t i = 0; i < x.size(); ++i)
                        if (std::abs (x[i] - y[i]) > 1.0e-6f)
                        {
                            same = false;
                            differs << tb.name << " at " << cb.start << ": sample " << (int) i << " is " << y[i] << ", not " << x[i] << " (" << cb.file.getFileName() << "); ";
                            break;
                        }
                }
            check (same, "AAF for Media Composer: the MXF media plays the session's audio, sample for sample (24-bit) " + differs);
        }
    }
}

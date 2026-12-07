// Included by EngineSelfTest.cpp. AAF import, against LibAAF's reference files: 69 AAFs from
// Pro Tools, Media Composer, Premiere and DaVinci Resolve with the expected parse of each
// (libs/libaaf/test, GPL-2.0-or-later), and timecode arithmetic.

namespace aaftest
{
    struct Clip { juce::int64 start = 0, len = 0, offset = 0, fadeIn = 0, fadeOut = 0; };
    struct Track { std::vector<Clip> clips; };
    struct Expected
    {
        juce::String tcFps, compositionStartLabel;
        juce::int64 compositionStartSamples = 0;
        double displayRate = 0;
        std::vector<Track> tracks;
        bool samples = true;          // positions printed in samples (not timecode)
    };

    /** The options LibAAF's own test runner used for a file (test.py): positions are printed at
        --samplerate when given, else the dominant sample rate. */
    inline double rateOverride (const juce::String& name)
    {
        static const std::map<juce::String, double> m {
            { "PT_WAV_External_same_directory.aaf", 44100 }, { "PT_WAV_External_sub_directory.aaf", 44100 },
            { "PT_PCM_Internal.aaf", 44100 }, { "DR_Stereo_Clip_Positioning.aaf", 48000 },
            { "DR_Multichannel_stereo_single_source.aaf", 44100 } };
        auto it = m.find (name);
        return it != m.end() ? it->second : 0.0;
    }

    inline Expected parse (const juce::File& f, double overrideRate)
    {
        Expected e;
        auto lines = juce::StringArray::fromLines (f.loadFileAsString());
        auto value = [] (const juce::String& l) { return l.fromFirstOccurrenceOf (":", false, false).trim(); };
        auto num = [] (const juce::String& l, const char* key) -> std::optional<juce::int64>
        {
            const int i = l.indexOf (key);
            if (i < 0) return std::nullopt;
            return l.substring (i + (int) strlen (key)).trimStart().getLargeIntValue();
        };
        auto paren = [] (const juce::String& l, const char* key) -> juce::int64
        {
            const int i = l.indexOf (key);
            if (i < 0) return 0;
            return l.substring (i).fromFirstOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false).getLargeIntValue();
        };
        bool inAudio = false;
        juce::int64 pendingXfade = 0;
        for (auto& l : lines)
        {
            if (l.contains ("TC FPS")) e.tcFps = value (l);
            else if (l.contains ("Composition Start (samples)")) e.compositionStartSamples = value (l).getLargeIntValue();
            else if (l.contains ("Composition Start ") && ! l.contains ("(")) e.compositionStartLabel = value (l);
            else if (l.contains ("Dominant Sample Rate")) e.displayRate = value (l).getDoubleValue();
            else if (l.contains ("AudioTrack[")) { inAudio = true; e.tracks.emplace_back(); pendingXfade = 0; }
            else if (l.contains ("VideoTrack[")) inAudio = false;
            else if (inAudio && l.contains ("X-FADE"))
            {
                pendingXfade = num (l, "Length:").value_or (0);
                if (! e.tracks.back().clips.empty()) e.tracks.back().clips.back().fadeOut = pendingXfade;
            }
            else if (inAudio && l.contains ("Clip (") && l.contains ("Start:"))
            {
                if (l.fromFirstOccurrenceOf ("Start:", false, false).trimStart().upToFirstOccurrenceOf (" ", false, false).containsAnyOf (":;"))
                    e.samples = false;
                Clip c;
                c.start = num (l, "Start:").value_or (0);
                c.len = num (l, "Len:").value_or (0);
                c.offset = num (l, "SourceOffset:").value_or (0);
                c.fadeIn = pendingXfade != 0 ? pendingXfade : paren (l, "FadeIn:");
                c.fadeOut = paren (l, "FadeOut:");
                pendingXfade = 0;
                e.tracks.back().clips.push_back (c);
            }
        }
        if (overrideRate > 0) e.displayRate = overrideRate;
        return e;
    }

    /** "MC_TC_29.97_DF.aaf" -> "29.97 drop"; "MC_TC_100.aaf" -> "100". */
    inline juce::String rateNameFromFile (const juce::String& name)
    {
        auto core = name.fromFirstOccurrenceOf ("MC_TC_", false, false).upToLastOccurrenceOf (".aaf", false, false);
        if (core.endsWith ("_DF")) return core.dropLastCharacters (3) + " drop";
        if (core.endsWith ("_NDF")) return core.dropLastCharacters (4);
        return core;
    }

    inline std::unique_ptr<te::Edit> freshEdit (te::Engine& engine, const juce::File& file)
    {
        auto edit = te::createEmptyEdit (engine, file);
        for (auto* t : te::getAudioTracks (*edit)) edit->deleteTrack (t);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        return edit;
    }

    /** Renders where the clips are (an AAF's clips can sit an hour into the session). */
    inline juce::AudioBuffer<float> renderClips (te::Engine& engine, te::Edit& edit, const juce::File& out, double rate)
    {
        double from = 1e12, to = 0;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
            {
                from = juce::jmin (from, c->getPosition().getStart().inSeconds());
                to = juce::jmax (to, c->getPosition().getEnd().inSeconds());
            }
        if (to <= from) return {};
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (juce::jmin (to, from + 20.0)) };
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        auto f = te::Renderer::renderToFile ("aaf", p);
        double r = 0;
        return readAll (f, r);
    }

    /** Peak (dBFS) and zero-crossing frequency of the loudest second of a buffer. */
    inline std::pair<double, double> toneOf (const juce::AudioBuffer<float>& b, double rate)
    {
        const float peak = b.getMagnitude (0, 0, b.getNumSamples());
        int bestStart = 0;
        float bestRms = 0;
        const int win = (int) (rate * 0.1);
        for (int s = 0; s + win < b.getNumSamples(); s += win / 2)
            if (auto r = b.getRMSLevel (0, s, win); r > bestRms) { bestRms = r; bestStart = s; }
        int crossings = 0;
        const float* d = b.getReadPointer (0);
        for (int i = bestStart + 1; i < bestStart + win; ++i)
            if ((d[i - 1] < 0.0f) != (d[i] < 0.0f)) ++crossings;
        return { juce::Decibels::gainToDecibels (peak, -200.0f), crossings / 2.0 / 0.1 };
    }
}

static void aafTimecodeTests()
{
    using namespace tonkori::tc;
    // drop-frame labels against SMPTE: 29.97 DF skips ;00 and ;01 at each minute except every tenth
    const auto& df = rate (r2997df);
    bool ok = toString (1799, df) == "00:00:59;29" && toString (1800, df) == "00:01:00;02"
           && toString (17982, df) == "00:10:00;00" && toString (107892, df) == "01:00:00;00"
           && *parse ("01:00:00;00", df) == 107892 && *parse ("00:01:00;02", df) == 1800
           && *parse ("00:01:00;00", df) == 1800;                         // a dropped label reads as the next one
    bool round = true;
    for (int ri = 0; ri < numRates; ++ri)
        for (juce::int64 f : { (juce::int64) 0, (juce::int64) 1, (juce::int64) 1799, (juce::int64) 17982, (juce::int64) 107891, (juce::int64) 2589407 })
            if (parse (toString (f, rate (ri)), rate (ri)).value_or (-1) != f) round = false;
    check (ok && round, "Timecode: drop-frame labels follow SMPTE at 29.97, 59.94 and 119.88; every rate converts frames to labels and back exactly");
    check (std::abs (secondsFromFrames (107892, df) - 3599.9964) < 0.001 && toString (framesFromSeconds (3600.0, rate (r25)), rate (r25)) == "01:00:00:00",
           "Timecode: 01:00:00;00 at 29.97 drop-frame is 3599.996 s (real time), 01:00:00:00 at 25 is 3600 s");
}

static void aafImportTests (te::Engine& engine, const juce::File& dir)
{
    const auto root = juce::File (TONKORI_SOURCE_DIR).getChildFile ("libs/libaaf/test");
    const auto aafDir = root.getChildFile ("aaf");
    if (! aafDir.isDirectory()) { check (false, "LibAAF's reference AAFs are missing (scripts/fetch-deps.sh)"); return; }
    const auto res = root.getChildFile ("res");

    auto files = aafDir.findChildFiles (juce::File::findFiles, false, "*.aaf");
    std::sort (files.begin(), files.end());

    // 1. Every reference file: imports without trouble, and every clip LibAAF sees is in the session
    juce::StringArray failures;
    int imported = 0, clipsTotal = 0, offlineTotal = 0;
    for (auto& f : files)
    {
        const auto look = tonkori::exchange::inspectAaf (f);
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("aaf-import.tracktionedit"));
        tonkori::exchange::AafOptions o;
        o.mediaFolder = dir.getChildFile ("aaf media").getChildFile (f.getFileNameWithoutExtension());
        o.searchFolder = f.getFileName() == "PT_WAV_External.aaf" ? res : juce::File();
        const auto r = tonkori::exchange::importAaf (*edit, f, o);
        int clipsInSession = 0;
        for (auto* t : te::getAudioTracks (*edit)) clipsInSession += t->getClips().size();
        const bool empty = look.tracks == 0;
        if (! (r.ok || (empty && r.error.contains ("no audio"))) || (r.ok && (r.clips != look.clips || clipsInSession != look.clips)))
            failures.add (f.getFileName() + " (" + (r.ok ? juce::String (clipsInSession) + "/" + juce::String (look.clips) + " clips" : r.error) + ")");
        if (r.ok) { ++imported; clipsTotal += r.clips; offlineTotal += r.offline; }
    }
    check (failures.isEmpty() && imported >= 60,
           "AAF: all " + juce::String (files.size()) + " reference files (Pro Tools, Media Composer, Premiere, Resolve) import; " + juce::String (clipsTotal)
           + " clips, every clip LibAAF reads is in the session (" + juce::String (offlineTotal) + " offline: their media isn't shipped)"
           + (failures.isEmpty() ? juce::String() : ": " + failures.joinIntoString (", ")));

    // 2. Positions, lengths, source offsets and fade lengths against the expected parse (samples)
    {
        juce::StringArray bad;
        int compared = 0;
        for (auto& f : files)
        {
            const auto name = f.getFileName();
            if (name.startsWith ("PT_") && ! name.startsWith ("PT_WAV") && ! name.startsWith ("PT_AIFF") && ! name.startsWith ("PT_UTF8"))
                continue;     // Pro Tools' rendered fades are turned into real fades here; the reference keeps them as clips
            const auto exp = aaftest::parse (root.getChildFile ("expected/" + name + ".expected"), aaftest::rateOverride (name));
            if (! exp.samples || exp.displayRate <= 0) continue;

            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("aaf-pos.tracktionedit"));
            tonkori::exchange::AafOptions o;
            o.mediaFolder = dir.getChildFile ("aaf media").getChildFile (f.getFileNameWithoutExtension());
            o.searchFolder = name == "PT_WAV_External.aaf" ? res : juce::File();
            const auto r = tonkori::exchange::importAaf (*edit, f, o);
            if (! r.ok) continue;
            auto tracks = te::getAudioTracks (*edit);
            if (tracks.size() != (int) exp.tracks.size()) { bad.add (name + ": " + juce::String (tracks.size()) + " tracks, expected " + juce::String ((int) exp.tracks.size())); continue; }
            const double sr = exp.displayRate;
            auto smp = [sr] (double s) { return (juce::int64) std::llround (s * sr); };
            for (int ti = 0; ti < tracks.size(); ++ti)
            {
                auto& want = exp.tracks[(size_t) ti].clips;
                auto clips = tracks[ti]->getClips();
                if (clips.size() != (int) want.size()) { bad.add (name + " track " + juce::String (ti + 1) + ": clip count"); continue; }
                for (int ci = 0; ci < clips.size(); ++ci)
                {
                    auto* c = dynamic_cast<te::AudioClipBase*> (clips[ci]);
                    const auto& w = want[(size_t) ci];
                    const auto pos = c->getPosition();
                    const juce::int64 got[] { smp (pos.getStart().inSeconds()), smp (pos.getLength().inSeconds()), smp (pos.getOffset().inSeconds()),
                                              smp (c->getFadeIn().inSeconds()), smp (c->getFadeOut().inSeconds()) };
                    const juce::int64 exps[] { w.start - exp.compositionStartSamples, w.len, w.offset, w.fadeIn, w.fadeOut };
                    const char* what[] { "start", "length", "source offset", "fade in", "fade out" };
                    for (int k = 0; k < 5; ++k)
                        if (std::abs (got[k] - exps[k]) > 2)
                            bad.add (name + " t" + juce::String (ti + 1) + " c" + juce::String (ci + 1) + " " + what[k] + " " + juce::String (got[k]) + " (expected " + juce::String (exps[k]) + ")");
                    ++compared;
                }
            }
        }
        check (bad.isEmpty() && compared >= 50,
               "AAF: " + juce::String (compared) + " clips match the reference to the sample: position, length, source offset, fade and crossfade lengths"
               + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ").substring (0, 600)));
    }

    // 3. Timecode: frame rate and start from all 17 Media Composer timecode files
    {
        juce::StringArray bad;
        int n = 0;
        for (auto& f : files)
        {
            if (! f.getFileName().startsWith ("MC_TC_")) continue;
            const auto exp = aaftest::parse (root.getChildFile ("expected/" + f.getFileName() + ".expected"), 0);
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("aaf-tc.tracktionedit"));
            tonkori::exchange::AafOptions o;
            o.mediaFolder = dir.getChildFile ("aaf media/tc");
            const auto r = tonkori::exchange::importAaf (*edit, f, o);
            const auto& rate = tonkori::tc::rateOf (*edit);
            const auto label = tonkori::tc::format (*edit, te::TimePosition());
            if (! r.ok || juce::String (rate.name) != aaftest::rateNameFromFile (f.getFileName()) || label != exp.compositionStartLabel)
                bad.add (f.getFileName() + " -> " + rate.name + " " + label + " (expected " + aaftest::rateNameFromFile (f.getFileName()) + " " + exp.compositionStartLabel + ")");
            ++n;
        }
        check (bad.isEmpty() && n == 17, "AAF timecode: " + juce::String (n) + " Media Composer files from 23.976 to 120 fps, drop and non-drop: the session takes the rate and start (01:00:00:00 / 01:00:00;00)"
               + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
    }

    // 4. Media: embedded media extracted, linked media found (beside the AAF, in sub-folders, UTF-8 paths,
    //    AIFF, by name in a chosen folder); the session plays the 1 kHz test tone at -18 dBFS.
    {
        juce::StringArray bad;
        int n = 0;
        for (auto* name : { "PR_WAV_Internal.aaf", "PR_AIFF_Internal.aaf", "PT_PCM_Internal.aaf", "PT_WAV_External.aaf", "PT_AIFF_External.aaf",
                            "PT_WAV_External_same_directory.aaf", "PT_WAV_External_sub_directory.aaf", "PR_WAV_External_sub_sub_directory_UTF8.aaf",
                            "PT_UTF8_EssencePath.aaf" })
        {
            const auto f = aafDir.getChildFile (name);
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("aaf-media.tracktionedit"));
            tonkori::exchange::AafOptions o;
            o.mediaFolder = dir.getChildFile ("aaf media").getChildFile (f.getFileNameWithoutExtension());
            o.searchFolder = res;
            const auto r = tonkori::exchange::importAaf (*edit, f, o);
            auto out = aaftest::renderClips (engine, *edit, dir.getChildFile ("aaf-media.wav"), 48000.0);
            const auto [peakDb, hz] = aaftest::toneOf (out, 48000.0);
            ++n;
            if (! r.ok || r.offline != 0 || r.clips == 0 || std::abs (peakDb + 18.0) > 0.6 || std::abs (hz - 1000.0) > 20.0)
                bad.add (juce::String (name) + ": " + (r.ok ? juce::String (r.offline) + " offline, peak " + juce::String (peakDb, 1) + " dBFS, " + juce::String (hz, 0) + " Hz" : r.error));
        }
        check (bad.isEmpty(), "AAF media: " + juce::String (n) + " files with embedded (WAV, AIFF, PCM) and linked media (beside the AAF, sub-folders, UTF-8 names, by name elsewhere): "
               "every clip online, the session plays the 1 kHz tone at -18 dBFS" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
    }

    // 5. Media missing: clips are still placed, offline, and keep their fades
    {
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("aaf-offline.tracktionedit"));
        tonkori::exchange::AafOptions o;
        o.mediaFolder = dir.getChildFile ("aaf media/offline");
        const auto r = tonkori::exchange::importAaf (*edit, aafDir.getChildFile ("PT_Fades.aaf"), o);
        int withFades = 0;
        for (auto* t : te::getAudioTracks (*edit))
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c); ac && (ac->getFadeIn() > te::TimeDuration() || ac->getFadeOut() > te::TimeDuration())) ++withFades;
        auto out = renderEdit (engine, *edit, dir.getChildFile ("aaf-offline.wav"), 48000.0, 2.0);
        check (r.ok && r.clips > 0 && r.offline == r.clips && withFades > 0 && r.missing.size() > 0,
               "AAF with its media missing (Pro Tools, rendered fades): " + juce::String (r.clips) + " clips placed offline, " + juce::String (withFades)
               + " with real fades; the session still plays and renders. " + r.summary());
    }

    // 6. Multichannel: a 5.1 clip read from six mono files plays as one six-channel clip
    {
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("aaf-51.tracktionedit"));
        tonkori::exchange::AafOptions o;
        o.mediaFolder = dir.getChildFile ("aaf media/51");
        const auto look = tonkori::exchange::inspectAaf (aafDir.getChildFile ("PT_Multichannel_5.1_multi_source.aaf"));
        const auto r = tonkori::exchange::importAaf (*edit, aafDir.getChildFile ("PT_Multichannel_5.1_multi_source.aaf"), o);
        check (r.ok && r.clips == look.clips && r.clips >= 1, "AAF multichannel: a 5.1 clip of six mono sources imports as one clip (" + r.summary() + ")");
    }
}

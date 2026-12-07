// Included by EngineSelfTest.cpp. AAF export: a session using every exported feature is written
// (linked and embedded media), read back with LibAAF through the importer and compared: structure,
// clip positions and source offsets to the sample, fades and crossfades with their curves, clip
// gain and gain lines, muted clips and tracks, track levels and pan, markers, timecode, the media
// (bit for bit), and a null test of the mix rendered from both sessions.

namespace aafexport
{
    inline juce::AudioBuffer<float> noise (int channels, int samples, int seed, float level)
    {
        juce::Random r (seed);
        juce::AudioBuffer<float> b (channels, samples);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
                b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * level);
        return b;
    }

    inline te::WaveAudioClip* add (te::AudioTrack& t, const juce::File& f, double start, double len, double offset)
    {
        auto c = t.insertWaveClip (f.getFileNameWithoutExtension(), f,
                                   { { te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (start + len) }, te::TimeDuration::fromSeconds (offset) },
                                   false);
        return c.get();
    }

    inline te::AudioTrack* track (te::Edit& e, const juce::String& name)
    {
        auto tracks = te::getAudioTracks (e);
        auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);
        t->setName (name);
        return t.get();
    }

    inline juce::int64 smp (double seconds) { return (juce::int64) std::llround (seconds * 48000.0); }

    struct Sources { juce::File toneA, stereoB, floatC, rate441, missing; };

    inline Sources makeSources (const juce::File& dir)
    {
        Sources s;
        dir.createDirectory();
        s.toneA = dir.getChildFile ("Dialog Take 1.wav");     // mono 24-bit
        s.stereoB = dir.getChildFile ("Music Stem.wav");      // stereo 24-bit
        s.floatC = dir.getChildFile ("Room Tone.wav");        // mono 32-bit float
        s.rate441 = dir.getChildFile ("Spot FX.wav");         // mono 16-bit at 44.1 kHz (resampled)
        s.missing = dir.getChildFile ("Not Here.wav");
        writeWav (s.toneA, noise (1, 48000 * 6, 1, 0.25f), 48000, 24);
        writeWav (s.stereoB, noise (2, 48000 * 6, 2, 0.2f), 48000, 24);
        writeWav (s.floatC, noise (1, 48000 * 4, 3, 0.3f), 48000, 32);
        writeWav (s.rate441, noise (1, 44100 * 4, 4, 0.3f), 44100, 16);
        s.missing.deleteFile();
        return s;
    }

    /** The test session: dialog with a crossfade, clip gain and a gain line; a stereo music track
        with balance, overlapping clips and a mono clip; a muted FX track with a muted clip; markers;
        29.97 drop-frame timecode starting at 01:00:00;00. */
    inline std::unique_ptr<te::Edit> makeSession (te::Engine& engine, const juce::File& file, const Sources& s)
    {
        auto edit = aaftest::freshEdit (engine, file);
        tonkori::fades::setAutoFade (*edit, false, 3.0);
        const auto& rate = tonkori::tc::rate (tonkori::tc::r2997df);
        tonkori::tc::setRate (*edit, tonkori::tc::r2997df, nullptr);
        tonkori::tc::setStart (*edit, tonkori::tc::secondsFromFrames (*tonkori::tc::parse ("01:00:00;00", rate), rate), nullptr);

        auto* dialog = track (*edit, "Dialog");
        auto* a1 = add (*dialog, s.toneA, 1.0, 1.5, 0.25);
        tonkori::fades::setLength (*a1, true, te::TimeDuration::fromSeconds (0.01));
        tonkori::fades::setSpec (*a1, true, tonkori::FadeSpec::fromString ("linear"));
        tonkori::fades::setLength (*a1, false, te::TimeDuration::fromSeconds (0.1));        // crossfades into a2
        tonkori::fades::setSpec (*a1, false, tonkori::FadeSpec::fromString ("equalPower"));
        auto* a2 = add (*dialog, s.toneA, 2.4, 1.0, 2.0);
        tonkori::fades::setLength (*a2, true, te::TimeDuration::fromSeconds (0.1));
        tonkori::fades::setSpec (*a2, true, tonkori::FadeSpec::fromString ("equalPower"));
        a2->setGainDB (-6.0f);
        auto* a3 = add (*dialog, s.floatC, 4.0, 1.0, 0.5);
        tonkori::gainline::setPoints (*a3, { { 0.7, -9.0 }, { 1.1, 0.0 }, { 1.3, -2.5 } });
        dialog->getVolumePlugin()->setVolumeDb (-3.0f);
        dialog->getVolumePlugin()->setPan (0.3f);

        auto* music = track (*edit, "Music");
        auto* b1 = add (*music, s.stereoB, 0.5, 3.0, 1.0);
        tonkori::fades::setLength (*b1, true, te::TimeDuration::fromSeconds (0.05));
        tonkori::fades::setSpec (*b1, true, tonkori::FadeSpec::fromString ("sCurve 0.35"));
        tonkori::fades::setLength (*b1, false, te::TimeDuration::fromSeconds (0.2));
        tonkori::fades::setSpec (*b1, false, tonkori::FadeSpec::fromString ("exponential -0.6"));
        add (*music, s.stereoB, 2.0, 1.0, 0.0);                                             // overlaps b1: a second lane
        add (*music, s.toneA, 4.0, 1.0, 0.0);                                               // mono on a stereo track
        music->getVolumePlugin()->setVolumeDb (2.0f);
        music->getVolumePlugin()->setPan (-0.4f);

        auto* fx = track (*edit, "FX");
        add (*fx, s.toneA, 0.2, 0.5, 0.0)->setMuted (true);
        add (*fx, s.rate441, 1.0, 2.0, 0.0);
        fx->setMute (true);

        auto& mm = edit->getMarkerManager();
        if (auto m = mm.createMarker (-1, te::TimePosition::fromSeconds (1.0), te::TimeDuration(), nullptr)) m->setName ("Verse");
        if (auto m = mm.createMarker (-1, te::TimePosition::fromSeconds (3.0), te::TimeDuration::fromSeconds (2.0), nullptr))
        {
            m->setName ("Chorus");
            m->setColour (juce::Colour (0xffcc3322));
        }
        te::EditFileOperations (*edit).save (true, true, false);
        return edit;
    }

    inline tonkori::exchange::AafExportOptions optionsFor (te::Edit& edit, const juce::File& dest, bool embed)
    {
        tonkori::exchange::AafExportOptions o;
        o.destination = dest;
        o.embedMedia = embed;
        o.sampleRate = 48000;
        o.rateIndex = tonkori::tc::rateIndex (edit);
        o.timecodeStartSeconds = tonkori::tc::startSeconds (edit);
        o.productVersion = "self-test";
        return o;
    }

    inline std::vector<te::WaveAudioClip*> clipsOf (te::AudioTrack& t)
    {
        std::vector<te::WaveAudioClip*> r;
        for (auto* c : t.getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) r.push_back (w);
        std::sort (r.begin(), r.end(), [] (auto* x, auto* y) { return x->getPosition().getStart() < y->getPosition().getStart(); });
        return r;
    }

    /** Where two renders first differ, for the failure message. */
    inline juce::String whereDiffers (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
            return "sizes " + juce::String (a.getNumChannels()) + "x" + juce::String (a.getNumSamples()) + " vs " + juce::String (b.getNumChannels()) + "x" + juce::String (b.getNumSamples());
        juce::String s;
        for (int c = 0; c < a.getNumChannels(); ++c)
        {
            int first = -1, last = -1;
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (std::abs (a.getSample (c, i) - b.getSample (c, i)) > 1.0e-5f) { if (first < 0) first = i; last = i; }
            if (first >= 0)
                s << " ch" << c << " " << juce::String (first / 48000.0, 4) << "-" << juce::String (last / 48000.0, 4) << " s (rms "
                  << juce::String (juce::Decibels::gainToDecibels (a.getRMSLevel (c, first, juce::jmax (1, last - first)), -200.0f), 1) << " vs "
                  << juce::String (juce::Decibels::gainToDecibels (b.getRMSLevel (c, first, juce::jmax (1, last - first)), -200.0f), 1) << ")";
        }
        return s;
    }

    inline float peakDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1.0e9f;
        float m = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                m = juce::jmax (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return m;
    }

    /** Everything that should survive the round trip, checked against the session it came from. */
    inline void compare (te::Edit& original, te::Edit& back, const tonkori::exchange::AafReport& ir, const juce::String& label)
    {
        juce::StringArray bad;
        auto tracks = te::getAudioTracks (back);
        juce::StringArray names;
        for (auto* t : tracks) names.add (t->getName());
        const juce::StringArray want { "Dialog", "Music.L", "Music.R", "Music (2).L", "Music (2).R", "FX" };
        if (names != want) bad.add ("tracks " + names.joinIntoString (", "));
        if (! ir.notes.isEmpty()) bad.add ("import notes: " + ir.notes.joinIntoString ("; "));
        if (bad.isEmpty())
        {
            auto o = te::getAudioTracks (original);
            struct Want { int track; int origTrack; int origClip; };
            // (back track, original track, original clip) in start order
            const Want map[] { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0, 2 }, { 1, 1, 0 }, { 1, 1, 2 }, { 2, 1, 0 }, { 2, 1, 2 },
                               { 3, 1, 1 }, { 4, 1, 1 }, { 5, 2, 0 }, { 5, 2, 1 } };
            std::map<int, int> seen;
            for (auto& w : map)
            {
                auto bc = clipsOf (*tracks[w.track]);
                auto oc = clipsOf (*o[w.origTrack]);
                const int i = seen[w.track]++;
                if (i >= (int) bc.size()) { bad.add (names[w.track] + ": missing clip " + juce::String (i + 1)); continue; }
                auto* b = bc[(size_t) i];
                auto* c = oc[(size_t) w.origClip];
                const auto bp = b->getPosition(), cp = c->getPosition();
                auto same = [&] (const char* what, double x, double y, juce::int64 tol)
                {
                    if (std::abs (smp (x) - smp (y)) > tol) bad.add (names[w.track] + " clip " + juce::String (i + 1) + " " + what + " " + juce::String (smp (x)) + " vs " + juce::String (smp (y)));
                };
                same ("start", bp.getStart().inSeconds(), cp.getStart().inSeconds(), 0);
                same ("length", bp.getLength().inSeconds(), cp.getLength().inSeconds(), 0);
                same ("offset", bp.getOffset().inSeconds(), cp.getOffset().inSeconds(), 0);
                for (bool in : { true, false })
                {
                    const auto eb = tonkori::fades::effective (*b, in), ec = tonkori::fades::effective (*c, in);
                    same (in ? "fade in" : "fade out", eb.first.inSeconds(), ec.first.inSeconds(), 1);
                    if (ec.first.inSeconds() > 0 && eb.second.toString() != ec.second.toString())
                        bad.add (names[w.track] + " clip " + juce::String (i + 1) + (in ? " fade-in" : " fade-out") + " curve " + eb.second.toString() + " vs " + ec.second.toString());
                }
                if (std::abs (b->getGainDB() - c->getGainDB()) > 0.001f) bad.add (names[w.track] + " clip gain " + juce::String (b->getGainDB()));
                if (b->isMuted() != c->isMuted()) bad.add (names[w.track] + " clip mute");
                const auto lb = tonkori::gainline::getPoints (*b), lc = tonkori::gainline::getPoints (*c);
                if (lb.empty() != lc.empty()) bad.add (names[w.track] + " gain line missing");
                else if (! lc.empty())
                    for (double t = cp.getOffset().inSeconds(); t <= cp.getOffset().inSeconds() + cp.getLength().inSeconds(); t += 0.01)
                        if (std::abs (tonkori::gainline::dbAt (lb, t) - tonkori::gainline::dbAt (lc, t)) > 0.01)
                        { bad.add (names[w.track] + " gain line at " + juce::String (t, 2) + " s: " + juce::String (tonkori::gainline::dbAt (lb, t), 3) + " dB"); break; }
            }

            // what each track plays on each side (volume, pan and pan law together)
            auto sides = [] (te::AudioTrack& t)
            {
                float l = 0, r = 0;
                auto* vp = t.getVolumePlugin();
                te::getGainsFromVolumeFaderPositionAndPan (vp->getSliderPos(), vp->getPan(), vp->getPanLaw(), l, r);
                return std::pair<float, float> { l, r };
            };
            const auto dO = sides (*o[0]), mO = sides (*o[1]);
            const auto d = sides (*tracks[0]), ml = sides (*tracks[1]), mr = sides (*tracks[2]);
            auto near = [] (float x, float y) { return std::abs (x - y) < 1.0e-5f; };
            if (! near (d.first, dO.first) || ! near (d.second, dO.second)) bad.add ("Dialog level/pan " + juce::String (d.first) + "/" + juce::String (d.second));
            if (! near (ml.first, mO.first) || ! near (ml.second, 0.0f)) bad.add ("Music.L plays " + juce::String (ml.first) + "/" + juce::String (ml.second) + ", wants " + juce::String (mO.first) + "/0");
            if (! near (mr.second, mO.second) || ! near (mr.first, 0.0f)) bad.add ("Music.R plays " + juce::String (mr.first) + "/" + juce::String (mr.second));
            if (! tracks[5]->isMuted (false) || tracks[0]->isMuted (false)) bad.add ("track mute");

            if (tonkori::tc::rateIndex (back) != tonkori::tc::r2997df || std::abs (tonkori::tc::startSeconds (back) - tonkori::tc::startSeconds (original)) > 1.0e-6)
                bad.add ("timecode " + juce::String (tonkori::tc::rateOf (back).name) + " " + juce::String (tonkori::tc::startSeconds (back), 6));

            auto mk = back.getMarkerManager().getMarkers();
            if (mk.size() != 2) bad.add (juce::String (mk.size()) + " markers");
            else
            {
                if (mk[0]->getName() != "Verse" || smp (mk[0]->getPosition().getStart().inSeconds()) != smp (1.0)) bad.add ("marker Verse");
                if (mk[1]->getName() != "Chorus" || smp (mk[1]->getPosition().getStart().inSeconds()) != smp (3.0)
                    || smp (mk[1]->getPosition().getLength().inSeconds()) != smp (2.0) || mk[1]->getColour().getARGB() != 0xffcc3322)
                    bad.add ("marker Chorus " + mk[1]->getName() + " " + mk[1]->getColour().toDisplayString (false));
            }
        }
        check (bad.isEmpty(), "AAF export " + label + ": read back with LibAAF, every track, clip (position, length and source offset to the sample), fade and curve, "
                               "crossfade, clip gain, gain line, mute, track level and pan, marker and the 29.97 DF timecode match"
                              + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ").substring (0, 700)));
    }
}

static void aafExportTests (te::Engine& engine, const juce::File& dir)
{
    using namespace aafexport;
    const auto root = dir.getChildFile ("aaf export");
    root.deleteRecursively();
    const auto src = makeSources (root.getChildFile ("sources"));
    auto session = makeSession (engine, root.getChildFile ("Session.tracktionedit"), src);
    const auto outDir = root.getChildFile ("out");
    outDir.createDirectory();
    const auto mix = renderEdit (engine, *session, root.getChildFile ("mix original.wav"), 48000.0, 6.0);

    // 1. Linked media
    const auto linked = outDir.getChildFile ("Session.aaf");
    tonkori::exchange::AafExporter ex (*session, optionsFor (*session, linked, false));
    const bool ok = ex.run();
    const auto& r = ex.getReport();
    check (ok && r.tracks == 3 && r.aafTracks == 6 && r.clips == 8 && r.crossfades == 1 && r.fades == 3 && r.clipGains == 1 && r.gainLines == 1
             && r.mutedClips == 1 && r.markers == 2 && r.mediaFiles == 5 && r.offline == 0,
           "AAF export: 3 tracks as 6 AAF tracks (stereo split, overlapping clips on a second lane), 8 clips, 1 crossfade, 3 fades, clip gain, "
           "a gain line, a muted clip, 2 markers, 5 mono media files: " + (ok ? r.summary() + " (" + juce::String (r.crossfades) + " xf, "
           + juce::String (r.fades) + " fades, " + juce::String (r.offline) + " offline)" : r.error));

    // the media: bit for bit when the rate matches; resampled to the export rate otherwise
    {
        double rate = 0, rate2 = 0;
        const auto media = r.mediaFolder;
        const auto a = readAll (src.toneA, rate), am = readAll (media.getChildFile ("Dialog Take 1.wav"), rate2);
        const auto b = readAll (src.stereoB, rate), bl = readAll (media.getChildFile ("Music Stem.L.wav"), rate2), br = readAll (media.getChildFile ("Music Stem.R.wav"), rate2);
        const auto c = readAll (src.floatC, rate), cm = readAll (media.getChildFile ("Room Tone.wav"), rate2);
        juce::AudioBuffer<float> bL (1, b.getNumSamples()), bR (1, b.getNumSamples());
        bL.copyFrom (0, 0, b, 0, 0, b.getNumSamples());
        bR.copyFrom (0, 0, b, 1, 0, b.getNumSamples());
        double fxRate = 0;
        const auto fx = readAll (media.getChildFile ("Spot FX.wav"), fxRate);
        const bool exact = peakDiff (a, am) == 0.0f && peakDiff (bL, bl) == 0.0f && peakDiff (bR, br) == 0.0f && peakDiff (c, cm) == 0.0f;
        check (exact && fxRate == 48000.0 && std::abs (fx.getNumSamples() - 48000 * 4) <= 1,
               "AAF export media: 24-bit and 32-bit float sources written bit for bit (stereo as .L/.R), the 44.1 kHz source converted to 48 kHz ("
               + juce::String (fx.getNumSamples()) + " samples at " + juce::String (fxRate) + ")");
    }

    // read back through LibAAF
    {
        auto back = aaftest::freshEdit (engine, root.getChildFile ("Back linked.tracktionedit"));
        tonkori::exchange::AafOptions io;
        io.mediaFolder = root.getChildFile ("linked import media");
        const auto ir = tonkori::exchange::importAaf (*back, linked, io);
        check (ir.ok && ir.clips == 11 && ir.offline == 0 && ir.extracted == 0,
               "AAF export (linked): LibAAF reads it with no errors, 11 AAF clips, all media found: " + (ir.ok ? ir.summary() : ir.error)
               + (ir.notes.isEmpty() ? juce::String() : " | " + ir.notes.joinIntoString ("; ")));
        if (ir.ok)
        {
            compare (*session, *back, ir, "(linked)");
            const auto mixBack = renderEdit (engine, *back, root.getChildFile ("mix linked.wav"), 48000.0, 6.0);
            const auto diff = peakDiff (mix, mixBack);
            check (mix.getNumSamples() > 0 && diff < 1.0e-5f,
                   "AAF export (linked) null test: the mix rendered from the AAF matches the session's (residual "
                   + juce::String (juce::Decibels::gainToDecibels (diff, -200.0f), 1) + " dBFS)" + (diff < 1.0e-5f ? juce::String() : whereDiffers (mix, mixBack)));
        }
    }

    // 2. Embedded media
    {
        const auto embedded = outDir.getChildFile ("Embedded.aaf");
        tonkori::exchange::AafExporter ee (*session, optionsFor (*session, embedded, true));
        const bool eok = ee.run();
        const auto& er = ee.getReport();
        const bool clean = ! outDir.getChildFile ("Embedded Media").exists() && ! outDir.getChildFile (".Embedded media (writing)").exists();
        check (eok && er.mediaFiles == 5 && clean && embedded.getSize() > 48000 * 6 * 3 * 2,
               "AAF export (embedded): the media goes inside the AAF (" + juce::File::descriptionOfSizeInBytes (embedded.getSize()) + "), nothing left beside it"
               + (eok ? juce::String() : ": " + er.error));
        auto back = aaftest::freshEdit (engine, root.getChildFile ("Back embedded.tracktionedit"));
        tonkori::exchange::AafOptions io;
        io.mediaFolder = root.getChildFile ("embedded import media");
        const auto ir = tonkori::exchange::importAaf (*back, embedded, io);
        check (ir.ok && ir.clips == 11 && ir.offline == 0 && ir.extracted == 5,
               "AAF export (embedded): LibAAF extracts all 5 embedded media files: " + (ir.ok ? ir.summary() : ir.error)
               + (ir.notes.isEmpty() ? juce::String() : " | " + ir.notes.joinIntoString ("; ")));
        if (ir.ok)
        {
            compare (*session, *back, ir, "(embedded)");
            const auto mixBack = renderEdit (engine, *back, root.getChildFile ("mix embedded.wav"), 48000.0, 6.0);
            const auto diff = peakDiff (mix, mixBack);
            check (mix.getNumSamples() > 0 && diff < 1.0e-5f,
                   "AAF export (embedded) null test: residual " + juce::String (juce::Decibels::gainToDecibels (diff, -200.0f), 1) + " dBFS"
                   + (diff < 1.0e-5f ? juce::String() : whereDiffers (mix, mixBack)));
        }
    }

    // 3. Missing media: the clip is exported offline, pointing where the media should be
    {
        auto e = aaftest::freshEdit (engine, root.getChildFile ("Offline.tracktionedit"));
        add (*track (*e, "Gone"), src.missing, 1.0, 2.0, 0.5);
        add (*track (*e, "Here"), src.toneA, 1.0, 1.0, 0.0);
        const auto dest = outDir.getChildFile ("Offline.aaf");
        tonkori::exchange::AafExporter oe (*e, optionsFor (*e, dest, false));
        const bool ook = oe.run();
        auto back = aaftest::freshEdit (engine, root.getChildFile ("Back offline.tracktionedit"));
        tonkori::exchange::AafOptions io;
        io.mediaFolder = root.getChildFile ("offline import media");
        const auto ir = tonkori::exchange::importAaf (*back, dest, io);
        bool placed = false;
        for (auto* t : te::getAudioTracks (*back))
            for (auto* c : clipsOf (*t))
                if (t->getName() == "Gone" && smp (c->getPosition().getStart().inSeconds()) == smp (1.0) && smp (c->getPosition().getLength().inSeconds()) == smp (2.0)
                    && smp (c->getPosition().getOffset().inSeconds()) == smp (0.5))
                    placed = true;
        check (ook && oe.getReport().offline == 1 && ir.ok && ir.clips == 2 && ir.offline == 1 && placed,
               "AAF export: a clip whose media is missing is exported offline and imports in place, offline (" + oe.getReport().summary() + ")");
    }

    // 4. Cancelling leaves nothing behind
    {
        const auto dest = outDir.getChildFile ("Cancelled.aaf");
        tonkori::exchange::AafExporter ce (*session, optionsFor (*session, dest, false));
        const bool cok = ce.run ([] (double) { return false; });
        check (! cok && ce.getReport().error == "cancelled" && ! dest.exists() && ! outDir.getChildFile ("Cancelled Media").exists(),
               "AAF export: cancelling removes everything it wrote");
    }
}

/** A mono clip plays at the same level whatever else is on its track (engine patch 0006: with a
    stereo clip on the track it used to play 6 dB hot on both sides). */
static void monoClipLevelTests (te::Engine& engine, const juce::File& dir)
{
    using namespace aafexport;
    const auto root = dir.getChildFile ("mono level");
    root.deleteRecursively();
    const auto src = makeSources (root.getChildFile ("sources"));
    double r = 0;
    const auto s = readAll (src.toneA, r);
    const float ref = s.getRMSLevel (0, 48000, 48000);
    juce::String levels;
    bool ok = true;
    const float wantL[] { 0.0f, 0.0f, juce::Decibels::gainToDecibels (1.4f) }, wantR[] { 0.0f, 0.0f, juce::Decibels::gainToDecibels (0.6f) };
    for (int variant = 0; variant < 3; ++variant)
    {
        auto e = aaftest::freshEdit (engine, root.getChildFile ("Probe" + juce::String (variant) + ".tracktionedit"));
        auto* t = track (*e, "T");
        if (variant >= 1) add (*t, src.stereoB, 0.0, 0.5, 0.0);          // a stereo clip elsewhere on the track
        add (*t, src.toneA, 1.0, 1.0, 1.0);
        if (variant == 2) t->getVolumePlugin()->setPan (-0.4f);
        te::EditFileOperations (*e).save (true, true, false);
        const auto out = renderEdit (engine, *e, root.getChildFile ("probe" + juce::String (variant) + ".wav"), 48000.0, 2.0);
        const float l = juce::Decibels::gainToDecibels (out.getRMSLevel (0, 48000, 48000) / ref);
        const float rr = juce::Decibels::gainToDecibels (out.getRMSLevel (1, 48000, 48000) / ref);
        ok = ok && std::abs (l - wantL[variant]) < 0.01f && std::abs (rr - wantR[variant]) < 0.01f;
        levels << (variant > 0 ? ", " : "") << juce::String (l, 2) << "/" << juce::String (rr, 2);
    }
    check (ok, "Mono clips play at the same level on a mono track and beside stereo clips (L/R dB: alone, beside stereo, beside stereo panned -0.4: " + levels + ")");
}

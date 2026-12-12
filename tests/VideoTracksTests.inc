// Included by EngineSelfTest.cpp. Build 57: video. Written before the code.
// 107: video tracks, playlists, several codecs on a track, satellite and offline tracks, picture in sync with sound
// 108: the timecode overlay, the Video Universe, video editing
// 109: broadcast MXF: IMX (D-10) and DNxHD 440 written and read back; AVC-Intra's encoder declined with the reason

#include "../src/video/VideoTracks.h"
#include "../src/video/VideoTrackReader.h"
#include "../src/video/BroadcastMxf.h"
#ifndef TONKORI_VIDEO_NO_UI
 #include "../src/ui/VideoTracksPanel.h"
#endif

namespace videotrackstest
{
    namespace V = tonkori::video;
    namespace vt = tonkori::video::tracks;

    /** A frame carrying its number in 8 blocks across the top (white = 1). */
    inline juce::Image codedFrame (int code, int w, int h)
    {
        juce::Image img (juce::Image::RGB, w, h, true);
        juce::Graphics g (img);
        g.fillAll (juce::Colour (40, 40, 40));
        for (int bit = 0; bit < 8; ++bit)
        {
            g.setColour ((code >> bit) & 1 ? juce::Colours::white : juce::Colours::black);
            g.fillRect (bit * w / 8, 0, w / 8, h / 4);
        }
        return img;
    }

    inline int frameCode (const juce::Image& img, int top = 0)
    {
        if (! img.isValid()) return -1;
        int code = 0;
        const int h = img.getHeight() - top;
        for (int bit = 0; bit < 8; ++bit)
        {
            const int cx = (int) ((bit + 0.5) * img.getWidth() / 8.0), cy = top + h / 8;
            if (img.getPixelAt (cx, cy).getBrightness() > 0.5f) code |= 1 << bit;
        }
        return code;
    }

    struct Sources
    {
        juce::File png, prores, dnxhr, mix;
        bool ok = false;
        juce::String why;
    };

    /** 200 coded frames at 25 fps (8 s) as a PNG sequence, a ProRes 422 HQ .mov and a DNxHR SQ .mxf, and a mix. */
    inline Sources makeSources (const juce::File& dir)
    {
        Sources s;
        auto frames = dir.getChildFile ("vt_frames");
        frames.deleteRecursively();
        frames.createDirectory();
        juce::PNGImageFormat png;
        for (int i = 0; i < 200; ++i)
        {
            juce::FileOutputStream os (frames.getChildFile ("f" + juce::String (i).paddedLeft ('0', 4) + ".png"));
            png.writeImageToStream (codedFrame (i, 320, 180), os);
        }
        s.png = juce::File (frames.getFullPathName() + "/f%04d.png");
        s.mix = dir.getChildFile ("vt_mix.wav");
        {
            juce::AudioBuffer<float> b (2, 48000 * 8);
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.316f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / 48000.0); b.setSample (0, i, v); b.setSample (1, i, v); }
            s.mix.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (s.mix.createOutputStream().release());
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24);
            if (auto w = wav.createWriterFor (os, opts)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        juce::String err;
        V::ExportParams p;
        p.source = s.png; p.rangeStart = 0; p.rangeEnd = 8.0; p.audioWav = s.mix; p.timecode = "01:00:00:00";
        p.codec = V::Codec::proresHQ; p.output = s.prores = dir.getChildFile ("vt_prores.mov");
        s.prores.deleteFile();
        bool ok = V::exportVideo (p, {}, err);
        if (! ok) s.why = "ProRes: " + err;
        p.codec = V::Codec::dnxhrSQ; p.width = 1280; p.height = 720; p.output = s.dnxhr = dir.getChildFile ("vt_dnxhr.mxf");
        s.dnxhr.deleteFile();
        if (ok && ! (ok = V::exportVideo (p, {}, err))) s.why = "DNxHR: " + err;
        s.ok = ok;
        return s;
    }

    inline std::unique_ptr<te::Edit> edit (te::Engine& engine, const juce::File& dir, const juce::String& name)
    {
        auto f = dir.getChildFile (name + ".tracktionedit");
        f.deleteFile();
        return te::createEmptyEdit (engine, f);
    }

    //==============================================================================
    inline void tracksTests (te::Engine& engine, const juce::File& dir, const Sources& src)
    {
        auto e = edit (engine, dir, "vt_tracks");
        auto* um = &e->getUndoManager();

        // three tracks; V1 has two playlists, and clips of two codecs on its first
        um->beginNewTransaction ("tracks");
        const auto v1 = vt::addTrack (*e, "V1", um), v2 = vt::addTrack (*e, "V2", um), v3 = vt::addTrack (*e, "V3", um);
        vt::addClip (*e, v1, src.prores, 0.0, 0.0, 2.0, 8.0, um);           // ProRes: frames 0..49 at 0..2 s
        vt::addClip (*e, v1, src.dnxhr, 2.0, 3.0, 2.0, 8.0, um);            // DNxHR: source 3..5 s (frames 75..124) at 2..4 s
        vt::newPlaylist (*e, v1, "Alt", false, um);                           // V1's second playlist, active
        vt::addClip (*e, v1, src.png, 0.0, 1.0, 4.0, 8.0, um);              // PNG: source 1..5 s at 0..4 s
        vt::setActivePlaylist (*e, v1, 0, um);
        vt::addClip (*e, v2, src.png, 1.0, 0.0, 4.0, 8.0, um);              // source 0..4 at 1..5
        vt::addClip (*e, v3, src.dnxhr, 0.5, 2.0, 3.0, 8.0, um);            // source 2..5 at 0.5..3.5

        auto tracks = vt::read (*e);
        check (tracks.size() == 3 && tracks[0].playlists.size() == 2 && tracks[0].current()->clips.size() == 2 && tracks[0].current()->name == "Main",
               "Video tracks: three tracks, V1 with two playlists, its active one holding a ProRes and a DNxHR clip");

        // every track shows the frame of its own clip at each time: the picture each track would play
        auto expected = [] (const vt::Track& t, double time) -> int
        {
            const auto at = vt::resolve (t, time);
            return at.what == vt::At::What::picture ? (int) std::floor (at.source * 25.0 + 1e-6) : -1;
        };
        vt::Reader reader;
        int checked = 0, wrong = 0;
        juce::String firstWrong;
        auto playThrough = [&] (const std::vector<vt::Track>& ts)
        {
            for (double t = 0.03; t < 5.0; t += 0.16)
                for (auto& tr : ts)
                {
                    const int want = expected (tr, t);
                    const auto img = reader.frame (tr, t, 320, 180);
                    const int got = want >= 0 ? frameCode (img) : (img.isValid() ? -2 : -1);
                    ++checked;
                    if (got != (want & 0xff) && ! (want < 0 && got == -1))
                    {
                        ++wrong;
                        if (firstWrong.isEmpty()) firstWrong = tr.name + " at " + juce::String (t, 2) + " s: frame " + juce::String (got) + ", expected " + juce::String (want);
                    }
                }
        };
        playThrough (tracks);
        check (checked > 80 && wrong == 0 && reader.decodersOpened() == 3,
               "Video tracks: three tracks play together, every track's picture the frame of its own clip at that time, ProRes, DNxHR and PNG clips decoded side by side ("
                   + juce::String (checked) + " pictures, " + juce::String (wrong) + " wrong, " + juce::String (reader.decodersOpened()) + " decoders" + (firstWrong.isEmpty() ? juce::String() : "; " + firstWrong) + ")");

        // V1's other playlist: one step, and the picture follows it
        um->beginNewTransaction ("playlist");
        vt::setActivePlaylist (*e, v1, 1, um);
        tracks = vt::read (*e);
        wrong = 0; checked = 0; firstWrong.clear();
        playThrough (tracks);
        const bool altShown = tracks[0].current()->name == "Alt" && expected (tracks[0], 1.0) == 50;
        um->undo();
        tracks = vt::read (*e);
        check (altShown && wrong == 0 && tracks[0].current()->name == "Main",
               "Video tracks: switching V1 to its Alt playlist plays Alt's clips (frame 50 at 1 s), and Undo goes back to Main" + (firstWrong.isEmpty() ? juce::String() : " (" + firstWrong + ")"));

        // in sync with sound: the picture is the one at the time being heard
        const double heard = vt::pictureTime (true, 2.0, 0.010, 0.0), offset = vt::pictureTime (false, 2.0, 0.010, 40.0);
        check (std::abs (heard - 1.99) < 1e-12 && std::abs (offset - 1.96) < 1e-12 && expected (tracks[2], vt::pictureTime (false, 1.5, 0.0, 40.0)) == 74,
               "Video tracks: the picture shown is the one at the time being heard (the transport less the output latency while playing, less the picture offset)");

        // persistence: the tracks, playlists and clips come back with the session
        {
            auto copy = e->state.createCopy();
            auto e2 = edit (engine, dir, "vt_tracks_reload");
            e2->state.appendChild (copy.getChildWithName (vt::rootType).createCopy(), nullptr);
            const auto back = vt::read (*e2);
            bool same = back.size() == 3;
            for (size_t i = 0; same && i < 3; ++i)
            {
                same = back[i].name == tracks[i].name && back[i].playlists.size() == tracks[i].playlists.size();
                for (size_t p = 0; same && p < back[i].playlists.size(); ++p)
                    for (size_t c = 0; same && c < back[i].playlists[p].clips.size(); ++c)
                    {
                        const auto &a = back[i].playlists[p].clips[c], &b = tracks[i].playlists[p].clips[c];
                        same = a.file == b.file && a.start == b.start && a.in == b.in && a.length == b.length;
                    }
            }
            check (same, "Video tracks: tracks, playlists and clips come back with the session");
        }

        // satellite and offline: kept, edited, never decoded; a slate instead, until the file is back
        {
            vt::Reader r2;
            um->beginNewTransaction ("satellite");
            vt::setSatellite (*e, v3, true, um);
            auto ts = vt::read (*e);
            vt::At at;
            const auto img = r2.frame (ts[2], 1.0, 320, 180, "01:00:01:00", &at);
            const bool satellite = at.what == vt::At::What::satellite && img.isValid() && r2.decodersOpened() == 0;
            // a clip whose file is not on this computer, then relinked
            auto moved = dir.getChildFile ("vt_moved.mov");
            moved.deleteFile();
            src.prores.copyFileTo (moved);
            um->beginNewTransaction ("offline");
            const auto v4 = vt::addTrack (*e, "V4", um);
            vt::addClip (*e, v4, dir.getChildFile ("vt_missing.mov"), 0.0, 0.0, 2.0, 8.0, um);
            ts = vt::read (*e);
            vt::At off;
            const auto slate = r2.frame (ts[3], 0.5, 320, 180, {}, &off);
            const int relinked = vt::relink (*e, dir.getChildFile ("vt_missing.mov"), moved, um);
            ts = vt::read (*e);
            vt::At back;
            const auto pic = r2.frame (ts[3], 0.5, 320, 180, {}, &back);
            check (satellite && off.what == vt::At::What::offline && slate.isValid() && relinked == 1 && back.what == vt::At::What::picture && frameCode (pic) == 12,
                   "Video tracks: a satellite track keeps its clips and decodes nothing (a slate with the clip and timecode); an offline clip shows a slate until relinked, then its picture (frame 12 at 0.5 s)");
        }

        // Build 22's picture: an older session's video becomes V1, and V1's first clip stays mirrored to it
        {
            auto old = edit (engine, dir, "vt_legacy");
            V::SessionVideo sv; sv.file = src.prores; sv.start = 3.0;
            V::SessionVideo::set (*old, sv);
            vt::adoptSessionVideo (*old, 8.0, nullptr);
            auto ts = vt::read (*old);
            const bool adopted = ts.size() == 1 && ts[0].current()->clips.size() == 1 && ts[0].current()->clips[0].start == 3.0 && ts[0].current()->clips[0].file == src.prores;
            vt::trimStart (*old, ts[0].current()->clips[0].id, 4.0, nullptr);
            vt::mirrorToSessionVideo (*old);
            const auto after = V::SessionVideo::get (*old);
            check (adopted && after.file == src.prores && std::abs (after.start - 3.0) < 1e-9,
                   "Video tracks: an older session's picture opens as V1, and V1's first clip is what the picture row and Export Video see");
        }
    }

    //==============================================================================
    inline void overlayUniverseEditingTests (te::Engine& engine, const juce::File& dir, const Sources& src)
    {
        auto e = edit (engine, dir, "vt_overlay");
        auto* um = &e->getUndoManager();

        // the overlay is the session's timecode, as every counter shows it, at every rate and start
        int compared = 0, differ = 0;
        juce::String example;
        for (int rate : { tonkori::tc::r25, tonkori::tc::r2997df, tonkori::tc::r23976, tonkori::tc::r5994ndf })
        {
            tonkori::tc::setRate (*e, rate, nullptr);
            tonkori::tc::setStart (*e, 3600.0, nullptr);
            for (int i = 0; i < 300; ++i)
            {
                const double t = i * 7.37;
                const auto overlay = vt::overlayText (*e, t);
                ++compared;
                if (overlay != tonkori::tc::format (*e, te::TimePosition::fromSeconds (t))) ++differ;
                if (rate == tonkori::tc::r2997df && i == 9) example = overlay;
            }
        }
        // and it is drawn on the picture: the burned-in box carries light text over a dark ground
        juce::Image img (juce::Image::RGB, 640, 360, true);
        {
            juce::Graphics g (img);
            g.fillAll (juce::Colours::grey);
            vt::drawOverlay (g, img.getBounds(), "01:00:10:00");
        }
        int bright = 0, dark = 0;
        for (int x = 200; x < 440; ++x) for (int y = 300; y < 350; ++y) { const float b = img.getPixelAt (x, y).getBrightness(); bright += b > 0.9f; dark += b < 0.2f; }
        check (differ == 0 && compared == 1200 && bright > 50 && dark > 500,
               "Video overlay: the timecode on the picture equals the session's timecode at 1,200 times across 25, 29.97 drop, 23.976 and 59.94 (e.g. " + example + "), drawn as a burn-in box");

        // the Video Universe: the whole session across the window, a click is a time and back
        um->beginNewTransaction ("u");
        const auto a = vt::addTrack (*e, "A", um), b = vt::addTrack (*e, "B", um);
        vt::addClip (*e, a, src.prores, 0.0, 0.0, 6.0, 8.0, um);
        vt::addClip (*e, b, src.png, 10.0, 0.0, 8.0, 8.0, um);
        const auto ts = vt::read (*e);
        const auto lay = vt::universe::layoutFor (ts, 12.0, 900);
        double roundTrip = 0;
        for (float x = 0; x <= 900; x += 7.5f) roundTrip = std::max (roundTrip, (double) std::abs (lay.timeToX (lay.xToTime (x)) - x));
        const auto tiles = lay.tileTimes (90);
        check (std::abs (lay.length - 18.0) < 1e-9 && roundTrip < 1e-3 && tiles.size() == 10 && std::abs (tiles.front() - 0.9) < 1e-9,
               "Video Universe: the whole session (to the end of the last clip, 18 s) across the window; a position is a time and back; ten tiles of 90 pixels");

        // editing: split, trim, move over a neighbour, nudge by frames, delete; each one undoable step
        auto e2 = edit (engine, dir, "vt_edit");
        auto* u2 = &e2->getUndoManager();
        u2->beginNewTransaction ("setup");
        const auto t = vt::addTrack (*e2, "V1", u2);
        const auto c1 = vt::addClip (*e2, t, src.prores, 0.0, 0.0, 4.0, 8.0, u2);
        auto clips = [&] { return vt::read (*e2)[0].current()->clips; };
        u2->beginNewTransaction ("split");
        const auto c2 = vt::split (*e2, c1, 1.5, u2);
        auto cs = clips();
        const bool split = cs.size() == 2 && cs[0].length == 1.5 && cs[1].start == 1.5 && cs[1].in == 1.5 && cs[1].length == 2.5;
        u2->beginNewTransaction ("trim");
        vt::trimEnd (*e2, c2, 99.0, u2);                    // to the file's end: source 1.5 + 6.5 = 8
        cs = clips();
        const bool trimmed = cs[1].end() == 8.0;
        vt::trimStart (*e2, c1, -5.0, u2);                   // never before the file's start
        cs = clips();
        const bool bounded = cs[0].start == 0.0 && cs[0].in == 0.0;
        auto byId = [&] (const juce::String& id) { for (auto& c : clips()) if (c.id == id) return c; return vt::Clip(); };
        u2->beginNewTransaction ("move");
        vt::moveClip (*e2, c1, 2.0, u2);                     // into the second clip: it is cut to make room, both sides kept
        cs = clips();
        const bool overwrote = cs.size() == 3 && cs[0].start == 1.5 && std::abs (cs[0].length - 0.5) < 1e-9 && cs[1].id == c1 && cs[1].start == 2.0
                               && std::abs (cs[2].start - 3.5) < 1e-9 && std::abs (cs[2].in - 3.5) < 1e-9 && std::abs (cs[2].end() - 8.0) < 1e-9;
        u2->beginNewTransaction ("nudge");
        vt::nudge (*e2, c1, -3, 25.0, u2);
        const bool nudged = std::abs (byId (c1).start - 1.88) < 1e-9 && std::abs (clips()[0].end() - 1.88) < 1e-9;
        u2->beginNewTransaction ("delete");
        vt::deleteClip (*e2, c1, u2);
        const bool deleted = clips().size() == 2 && byId (c1).id.isEmpty();
        // one Undo a step: the clip back where the nudge left it, then where the move put it
        u2->undo();
        const bool undoDelete = std::abs (byId (c1).start - 1.88) < 1e-9;
        u2->undo();
        const bool undoNudge = std::abs (byId (c1).start - 2.0) < 1e-9 && clips().size() == 3;
        int undos = 0;
        while (u2->canUndo() && undos < 20) { u2->undo(); ++undos; }
        const bool undone = undoDelete && undoNudge && vt::read (*e2).empty();
        check (split && trimmed && bounded && overwrote && nudged && deleted && undone,
               "Video editing: split at 1.5 s, trim to the file's end and never before its start, move over a neighbour (it makes room), nudge 3 frames, delete, all undone step by step");

        // a playlist duplicated keeps the edit, and editing it leaves the original as it was
        auto e3 = edit (engine, dir, "vt_dup");
        const auto d = vt::addTrack (*e3, "V1", nullptr);
        const auto orig = vt::addClip (*e3, d, src.prores, 0.0, 0.0, 4.0, 8.0, nullptr);
        vt::newPlaylist (*e3, d, {}, true, nullptr);
        auto dup = vt::read (*e3)[0];
        vt::split (*e3, dup.current()->clips[0].id, 2.0, nullptr);
        dup = vt::read (*e3)[0];
        check (dup.playlists.size() == 2 && dup.active == 1 && dup.playlists[1].clips.size() == 2 && dup.playlists[0].clips.size() == 1 && dup.playlists[0].clips[0].id == orig,
               "Video editing: a duplicated playlist starts as the original's edit and changes on its own");
    }

    //==============================================================================
    inline void mxfTests (const juce::File& dir, const Sources& src)
    {
        namespace B = tonkori::video::broadcast;
        auto contains = [] (const juce::File& f, const std::vector<uint8_t>& needle)
        {
            juce::MemoryBlock mb;
            f.loadFileAsData (mb);
            const auto* d = static_cast<const uint8_t*> (mb.getData());
            return std::search (d, d + mb.getSize(), needle.begin(), needle.end()) != d + mb.getSize();
        };

        // IMX 50, 625/50: D-10's essence container, MPEG-2 at 720 x 608, every frame in place under the blanking, four audio channels
        {
            juce::String why;
            const bool available = B::isAvailable (B::Format::imx50, why);
            B::Params p;
            p.source = src.prores; p.rangeStart = 0.0; p.rangeEnd = 2.0; p.audioWav = src.mix; p.format = B::Format::imx50; p.timecode = "10:00:00:00";
            p.output = dir.getChildFile ("vt_imx50.mxf");
            p.output.deleteFile();
            juce::String err;
            const bool ok = available && B::exportMxf (p, {}, err);
            auto o = ok ? V::VideoFile::open (p.output, err) : nullptr;
            int bad = 0;
            if (o != nullptr) for (int i = 0; i < 50; i += 4) if (frameCode (o->frameAt ((i + 0.5) / 25.0, 720, 608), 32) != i) ++bad;
            const bool d10 = ok && contains (p.output, { 0x06, 0x0E, 0x2B, 0x34, 0x04, 0x01, 0x01, 0x01, 0x0D, 0x01, 0x03, 0x01, 0x02, 0x01, 0x01, 0x01 });
            const auto info = o != nullptr ? o->getInfo() : V::Info();
            std::cout << "        IMX 50: " << (o != nullptr ? info.describe() : (available ? err : why)) << ", frames off: " << bad << std::endl;
            const int channels = info.audio.empty() ? 0 : info.audio[0].channels;
            check (ok && o != nullptr && d10 && (info.codec.containsIgnoreCase ("mpeg2") || info.codec.containsIgnoreCase ("MPEG-2")) && info.width == 720 && info.height == 608
                       && bad == 0 && channels == 4 && info.timecode == "10:00:00:00",
                   "Broadcast MXF: IMX 50 written as D-10 (its essence container" + juce::String (d10 ? "" : ": missing") + "), MPEG-2 4:2:2 at 720 x 608 (" + info.codec + "), every frame in place, "
                       + juce::String (channels) + " audio channels (D-10 has 4), timecode " + info.timecode + (ok ? juce::String() : " (" + (available ? err : why) + ")"));
        }

        // DNxHD 440x: 1080p59.94, 10-bit, CID 1235 frames of 917,504 bytes; each output frame the source frame at its time
        {
            juce::String why;
            const bool available = B::isAvailable (B::Format::dnxhd440x, why);
            B::Params p;
            p.source = src.prores; p.rangeStart = 0.0; p.rangeEnd = 0.5; p.audioWav = src.mix; p.format = B::Format::dnxhd440x; p.timecode = "10:00:00:00";
            p.output = dir.getChildFile ("vt_dnxhd440.mxf");
            p.output.deleteFile();
            juce::String err;
            const bool ok = available && B::exportMxf (p, {}, err);
            auto o = ok ? V::VideoFile::open (p.output, err) : nullptr;
            int bad = 0;
            const double fps = 60000.0 / 1001.0;
            if (o != nullptr) for (int k = 0; k < 29; k += 3) if (frameCode (o->frameAt ((k + 0.5) / fps, 640, 360)) != (int) std::floor ((k + 1e-6 * fps) / fps * 25.0 + 1e-6)) ++bad;
            const auto info = o != nullptr ? o->getInfo() : V::Info();
            const juce::int64 frames = (juce::int64) std::llround (0.5 * fps);
            const double perFrame = ok ? (double) p.output.getSize() / (double) frames : 0.0;
            std::cout << "        DNxHD 440x: " << (o != nullptr ? info.describe() : (available ? err : why)) << ", " << juce::String (perFrame, 0) << " bytes a frame, frames off: " << bad << std::endl;
            check (ok && o != nullptr && info.codec.containsIgnoreCase ("dnxhd") && info.width == 1920 && info.height == 1080 && std::abs (info.fps - fps) < 0.01
                       && perFrame > 917504.0 && perFrame < 917504.0 * 1.2 && bad == 0,
                   "Broadcast MXF: DNxHD 440x written at 1080p59.94, frames of 917,504 bytes (440 Mb/s), each the source frame at its time" + (ok ? juce::String() : " (" + (available ? err : why) + ")"));
        }

        // AVC-Intra: the encoder is declined, with the reason
        {
            juce::String why;
            const bool available = B::isAvailable (B::Format::avcIntra100, why);
            B::Params p;
            p.source = src.prores; p.rangeEnd = 1.0; p.format = B::Format::avcIntra100; p.output = dir.getChildFile ("vt_avci.mxf");
            juce::String err;
            const bool ok = B::exportMxf (p, {}, err);
            check (! available && ! ok && why.contains ("GPL") && err == why && ! p.output.existsAsFile(),
                   "Broadcast MXF: AVC-Intra export is declined with the reason (no AVC-Intra encoder that Tonkori can ship); nothing is written");
        }
    }

    /** The three windows drawn with three tracks in them, at once: no crash, something drawn. */
    inline void uiTests (te::Engine& engine, const juce::File& dir, const Sources& src)
    {
       #ifndef TONKORI_VIDEO_NO_UI
        auto e = edit (engine, dir, "vt_ui");
        for (int i = 0; i < 3; ++i)
        {
            const auto t = vt::addTrack (*e, {}, nullptr);
            vt::addClip (*e, t, i == 1 ? src.dnxhr : src.prores, i * 0.5, 0.0, 4.0, 8.0, nullptr);
        }
        tonkori::ui::VideoTracksPanel panel (*e, {});
        tonkori::ui::VideoUniverse universe (*e, [] { return te::TimePosition::fromSeconds (1.0); }, {});
        tonkori::ui::VideoMonitor monitor (*e, [] { return 0.0; }, [] { return te::TimePosition::fromSeconds (1.0); });
        panel.setSize (900, 260); universe.setSize (900, 240); monitor.setSize (960, 540);
        // let the decoders run, then draw
        for (int i = 0; i < 20; ++i) { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); }
        auto lit = [] (const juce::Image& img)
        {
            int n = 0;
            for (int y = 0; y < img.getHeight(); y += 4) for (int x = 0; x < img.getWidth(); x += 4) n += img.getPixelAt (x, y).getBrightness() > 0.6f;
            return n;
        };
        const auto a = panel.createComponentSnapshot (panel.getLocalBounds()), b = universe.createComponentSnapshot (universe.getLocalBounds()),
                   c = monitor.createComponentSnapshot (monitor.getLocalBounds());
        check (lit (a) > 50 && lit (b) > 50 && lit (c) > 50,
               "Video windows: the video tracks window, the Video Universe and the monitor draw three tracks (" + juce::String (lit (a)) + ", " + juce::String (lit (b)) + ", " + juce::String (lit (c)) + " light points)");
       #else
        juce::ignoreUnused (engine, dir, src);
       #endif
    }

    inline Sources& sources (const juce::File& dir)
    {
        static Sources s;
        if (! s.ok && s.why.isEmpty()) s = makeSources (dir);
        return s;
    }

    inline void group107 (te::Engine& engine, const juce::File& dir)
    {
        auto& src = sources (dir);
        check (src.ok, "Video tracks: the coded test pictures as a PNG sequence, ProRes 422 HQ and DNxHR SQ" + (src.ok ? juce::String() : " (" + src.why + ")"));
        if (src.ok) tracksTests (engine, dir, src);
    }
    inline void group108 (te::Engine& engine, const juce::File& dir)
    {
        auto& src = sources (dir);
        if (! src.ok) { check (false, "Video overlay: no test pictures (" + src.why + ")"); return; }
        overlayUniverseEditingTests (engine, dir, src);
        uiTests (engine, dir, src);
    }
    inline void group109 (const juce::File& dir)                    { auto& src = sources (dir); if (src.ok) mxfTests (dir, src); else check (false, "Broadcast MXF: no test pictures (" + src.why + ")"); }
}

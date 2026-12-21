// Included by EngineSelfTest.cpp. Timecode sync: MTC and MMC codecs at every session rate, the MTC
// the engine sends, LTC at every rate with its timing, and chasing (simulated transport and source).

namespace synctest
{
    using namespace tonkori::sync;

    /** Quarter frames from 'from' for 'seconds', read back: every reading must sit exactly on the
        time its message was sent. */
    inline juce::String mtcRoundTrip (int rateIndex, double from, double seconds, double day)
    {
        const auto f = mtcFormatFor (rateIndex);
        MtcReader rd;
        rd.sessionRateIndex = rateIndex;
        int readings = 0;
        double worst = 0, last = -1;
        bool monotonic = true;
        int wraps = 0;
        rd.onReading = [&] (const MtcReader::Reading& r)
        {
            ++readings;
            // timecode wraps at 24:00:00:00
            const double d = std::abs (r.tcSeconds - std::fmod (r.at, day));
            worst = juce::jmax (worst, juce::jmin (d, std::abs (d - day)));
            if (r.tcSeconds <= last) { if (last - r.tcSeconds > day * 0.5) ++wraps; else monotonic = false; }
            last = r.tcSeconds;
        };
        int sent = 0;
        quarterFrames (f, from, from + seconds, [&] (const juce::MidiMessage& m, double t) { ++sent; rd.handle (m, t); });
        const int expected = sent - 7 - (int) (std::ceil (from * f.rate().fps() * 4.0 - 1.0e-7)) % 8;   // the first full set completes at piece 7
        if (readings < sent - 16 || readings > sent) return "readings " + juce::String (readings) + " of " + juce::String (sent) + " (" + juce::String (expected) + ")";
        if (! monotonic || wraps > 1) return "not monotonic";
        if (worst > 1.0e-6) return "off by " + juce::String (worst * 1000.0, 3) + " ms";
        return {};
    }

    //==============================================================================
    /** A transport as the engine behaves: commands take effect at the start of the block after the
        next one, the audible position steps once per block, and its clock may run fast or slow. */
    struct SimTransport : Chase::Transport
    {
        double now = 0, pos = 0, ppm = 0, block = 256.0 / 48000.0, heard = 0;
        double wobble = 0;                  // how far a reading of the position may be off either way (a stalled machine, a late block)
        juce::Random wobbles { 7 };
        // an engine whose position reads where it was sent for a while after a start or jump, then where it is heard,
        // this far behind (Build 70: the build Mac held 22 to 30 ms off through four fine trims). Heard = pos - latency
        double latency = 0, lateAfter = 0.4, lastCmd = -1.0;
        bool playing = false;
        struct Cmd { double due; int what; double arg; };
        std::vector<Cmd> cmds;

        double due() const { return (std::floor (now / block) + 2.0) * block; }
        double heardAt = 0;
        // the engine's audible time steps once per block; the controller extends it by the time since that block
        double position() override
        {
            return (playing ? heard + (now - heardAt) : heard) - (latency > 0 && now - lastCmd > lateAfter ? latency : 0.0)
                   + (wobble > 0 ? (wobbles.nextDouble() * 2.0 - 1.0) * wobble : 0.0);
        }
        bool isPlaying() override { return playing || std::any_of (cmds.begin(), cmds.end(), [] (const Cmd& c) { return c.what == 1; }); }
        void play() override { cmds.push_back ({ due(), 1, 0 }); }
        void stop() override { cmds.erase (std::remove_if (cmds.begin(), cmds.end(), [] (const Cmd& c) { return c.what == 1; }), cmds.end()); playing = false; }
        void locate (double s) override { cmds.push_back ({ due(), 3, s }); }

        void advance (double dt)
        {
            const double next = now + dt, speed = 1.0 + ppm * 1.0e-6;
            double cur = now;
            std::stable_sort (cmds.begin(), cmds.end(), [] (const Cmd& a, const Cmd& b) { return a.due < b.due; });
            while (! cmds.empty() && cmds.front().due <= next)
            {
                const auto c = cmds.front();
                cmds.erase (cmds.begin());
                if (playing) pos += (c.due - cur) * speed;
                cur = juce::jmax (cur, c.due);
                if (c.what == 1) playing = true;
                else pos = c.arg;
                lastCmd = c.due;
            }
            if (playing) pos += (next - cur) * speed;
            if (std::floor (next / block) != std::floor (now / block)) { heard = pos; heardAt = std::floor (next / block) * block; }
            now = next;
        }
    };

    struct Scenario
    {
        double rateFps = 25.0;
        int rateIndex = tonkori::tc::r25;
        bool ltc = false;                 // a reading per frame instead of per quarter frame
        double jitter = 0.0005;           // reading arrival jitter (s)
        double ppm = 0;                   // transport clock against the source
        double startTc = 3600.0;          // where the source starts (timecode clock)
        double sessionStart = 3600.0;     // the session's start timecode
        double offset = 0;
        double runFrom = 0.5, runFor = 20.0;
        double dropoutAt = -1, dropoutFor = 0;
        double jumpAt = -1, jumpBy = 0;
        double stopAt = -1;
        double nudgeAt = -1, nudgeBy = 0;   // the transport is put off by this much, once, after it has locked (its trims spent)
        double wobble = 0;                  // readings of the transport's position that jitter by this much
        double latency = 0;                 // the position reads where it was sent at first, then where it is heard, this far behind
    };

    struct Result
    {
        double lockTime = -1, maxErr = 0, meanErr = 0, lateErr = 0;      // lateErr: the largest in the last four seconds of running
        int relocks = 0, stops = 0, fineTrims = 0;
        bool stoppedAtEnd = false;
        double parkedError = 0;
        juce::String text() const
        {
            return "lock " + juce::String (lockTime, 2) + " s, error max " + juce::String (maxErr * 1000.0, 1) + " ms mean "
                   + juce::String (meanErr * 1000.0, 1) + " ms, " + juce::String (relocks) + " relocks";
        }
    };

    inline Result runChase (const Scenario& s)
    {
        Chase c;
        c.settings.startSeconds = s.sessionStart;
        c.settings.offsetSeconds = s.offset;
        c.settings.frameSeconds = 1.0 / s.rateFps;
        SimTransport t;
        t.ppm = s.ppm;
        t.wobble = s.wobble;
        t.latency = s.latency;
        bool nudged = false;
        juce::Random rnd (42);
        Result r;
        const double step = 0.001, interval = s.ltc ? 1.0 / s.rateFps : 0.25 / s.rateFps;
        double nextReading = s.runFrom, nextUpdate = 0, sumErr = 0;
        int nErr = 0;
        bool wasPlaying = false, jumped = false;
        double jump = 0;
        const double end = s.runFrom + s.runFor + 1.5;
        c.reading (s.startTc, 0.0, false);                  // parked before it starts (a full frame)

        for (double now = 0; now < end; now += step)
        {
            t.advance (step);
            if (s.nudgeAt > 0 && now >= s.nudgeAt && ! nudged) { nudged = true; t.pos += s.nudgeBy; }
            const bool running = now >= s.runFrom && now < s.runFrom + s.runFor && ! (s.stopAt > 0 && now >= s.stopAt);
            if (s.jumpAt > 0 && now >= s.jumpAt && ! jumped) { jumped = true; jump = s.jumpBy; }
            const double sourceTc = s.startTc + jump + (now - s.runFrom);
            const bool inDropout = s.dropoutAt > 0 && now >= s.dropoutAt && now < s.dropoutAt + s.dropoutFor;

            while (running && nextReading <= now)
            {
                if (! inDropout)
                {
                    const double tcAt = s.startTc + jump + (nextReading - s.runFrom);
                    c.reading (tcAt, nextReading + (rnd.nextDouble() * 2.0 - 1.0) * s.jitter, true);
                }
                nextReading += interval;
            }
            if (s.stopAt > 0 && now >= s.stopAt && now < s.stopAt + step * 1.5)
                c.reading (s.startTc + jump + (s.stopAt - s.runFrom), now, false);
            if (! running) nextReading = juce::jmax (nextReading, now);

            if (now >= nextUpdate) { c.update (t, now); nextUpdate += 0.01; }

            if (t.playing && ! wasPlaying && r.lockTime < 0) {}
            if (! t.playing && wasPlaying) ++r.stops;
            wasPlaying = t.playing;

            const double err = t.pos - s.latency - (sourceTc - s.sessionStart + s.offset);      // where it is heard
            if (running && t.playing && r.lockTime < 0 && std::abs (err) < 0.25 / s.rateFps && c.state == Chase::State::locked)
                r.lockTime = now - s.runFrom;
            // steady state: from two seconds after the start (and after any jump or dropout)
            const bool settling = (s.jumpAt > 0 && now >= s.jumpAt && now < s.jumpAt + 1.0)
                               || (s.dropoutAt > 0 && now >= s.dropoutAt && now < s.dropoutAt + s.dropoutFor + 1.5);
            if (running && now > s.runFrom + 2.0 && ! settling && t.playing)
            {
                r.maxErr = juce::jmax (r.maxErr, std::abs (err));
                if (now > s.runFrom + s.runFor - 4.0) r.lateErr = juce::jmax (r.lateErr, std::abs (err));
                sumErr += std::abs (err);
                ++nErr;
            }
        }
        r.meanErr = nErr > 0 ? sumErr / nErr : 1.0;
        r.relocks = c.relocks;
        r.fineTrims = c.fineTrims;
        r.stoppedAtEnd = ! t.playing;
        if (s.stopAt > 0) r.parkedError = t.pos - (s.startTc + jump + (s.stopAt - s.runFrom) - s.sessionStart + s.offset);
        return r;
    }
}

static void syncTests (const juce::File& dir)
{
    using namespace synctest;
    namespace tc = tonkori::tc;

    // 1. MTC round trips at every session rate, across a minute, an hour and midnight
    {
        juce::StringArray bad;
        for (int i = 0; i < tc::numRates; ++i)
        {
            const auto& r = tc::rate (i);
            const auto& base = mtcFormatFor (i).rate();
            const double day = tc::secondsFromFrames (tc::framesFromFields ({ 24, 0, 0, 0, false }, base), base);   // 24:00:00:00 in that rate's labels
            for (double at : { 59.0, 3599.0, day - 1.0 })
                if (auto e = mtcRoundTrip (i, at, 3.0, day); e.isNotEmpty()) bad.add (juce::String (r.name) + " at " + juce::String (at) + ": " + e);
        }
        check (bad.isEmpty(), "MTC: quarter frames read back exactly at all 19 session rates (23.976 to 120 drop, sent as 24/25/30 drop/30) across minute, hour "
                              "and midnight rollovers" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ").substring (0, 400)));
    }

    // 2. Drop-frame labels on the wire: 00:00:59;29 is followed by 00:01:00;02
    {
        const auto f = mtcFormatFor (tc::r2997df);
        const double t = tc::secondsFromFrames (tc::framesFromFields ({ 0, 1, 0, 2, false }, f.rate()), f.rate());
        const auto ff = fullFrame (f, t);
        const auto* d = ff.getRawData();
        const auto before = fullFrame (f, t - 1.0 / f.rate().fps());
        const auto* b = before.getRawData();
        check ((d[5] >> 5) == 2 && d[6] == 1 && d[7] == 0 && d[8] == 2 && b[7] == 59 && b[8] == 29,
               "MTC: 29.97 drop-frame travels as type 2 with drop-frame labels (00:00:59;29 then 00:01:00;02)");
    }

    // 3. MTC type and the session's rate: 29.97 reads at 29.97, a 25 fps source into a 29.97 session is flagged
    {
        MtcReader rd;
        rd.sessionRateIndex = tc::r2997ndf;
        MtcReader::Reading got;
        rd.onReading = [&] (const MtcReader::Reading& r) { got = r; };
        rd.handle (fullFrame (mtcFormatFor (tc::r2997ndf), 3600.0), 1.0);
        const bool same = got.rateIndex == tc::r2997ndf && std::abs (got.tcSeconds - tc::secondsFromFrames (tc::framesFromSeconds (3600.0, tc::rate (tc::r2997ndf)), tc::rate (tc::r2997ndf))) < 1.0e-9;
        rd.handle (fullFrame (mtcFormatFor (tc::r25), 3600.0), 2.0);
        const bool other = got.rateIndex == tc::r25 && got.type == 1 && std::abs (got.tcSeconds - 3600.0) < 1.0e-9;
        check (same && other && ! got.running, "MTC: 29.97 non-drop reads at 29.97 in a 29.97 session; a 25 fps source is read as 25 (type 1)");
    }

    // 4. MMC: commands and locate (with hundredths of a frame) round trip
    {
        bool ok = true;
        for (int i : { (int) tc::r24, (int) tc::r25, (int) tc::r2997df, (int) tc::r30, (int) tc::r5994df })
        {
            const auto f = mtcFormatFor (i);
            const double t = 3723.5 + 0.37 / f.rate().fps();
            const auto x = mmc::parse (mmc::locateTo (0x10, f, t), i);
            ok = ok && x.ok && x.deviceId == 0x10 && x.command == mmc::locate && std::abs (x.tcSeconds - t) < 0.011 / f.rate().fps();
        }
        const auto p = mmc::parse (mmc::command (mmc::allCall, mmc::play), tc::r25), s = mmc::parse (mmc::command (3, mmc::stop), tc::r25);
        ok = ok && p.ok && p.command == mmc::play && p.deviceId == 0x7F && s.ok && s.command == mmc::stop && s.deviceId == 3;
        ok = ok && ! mmc::parse (juce::MidiMessage::noteOn (1, 60, 1.0f), tc::r25).ok;
        check (ok, "MMC: play, stop and locate (to the hundredth of a frame, drop-frame included) round trip; other messages are ignored");
    }

    // 5. The MTC the engine sends (patch 0007): quarter frames on time while playing, a full frame on stop and locate
    {
        auto& clock = SessionClock::get();
        const int savedRate = clock.rateIndex.load();
        const double savedStart = clock.startSeconds.load();
        clock.rateIndex.store (tc::r2997df);
        clock.startSeconds.store (tc::secondsFromFrames (tc::framesFromFields ({ 1, 0, 0, 0, false }, tc::rate (tc::r2997df)), tc::rate (tc::r2997df)));
        MtcReader rd;
        rd.sessionRateIndex = tc::r2997df;
        double worst = 0;
        int readings = 0, fulls = 0;
        rd.onReading = [&] (const MtcReader::Reading& r) { if (r.running) { ++readings; worst = juce::jmax (worst, std::abs (r.tcSeconds - r.at)); } else ++fulls; };
        const double block = 512.0 / 48000.0, start = clock.startSeconds.load();
        te::MidiOutputDevice::TimecodeState state;          // the output's, kept across its blocks
        auto runBlock = [&] (bool playing, double editStart)
        {
            te::MidiMessageArray out;                         // a fresh list each block (an address of its own each time)
            mtcForBlock (playing, false, editStart, editStart + block, out, state);
            for (auto& m : out) rd.handle (m, editStart + start + m.getTimeStamp());
        };
        for (int b = 0; b < 400; ++b) runBlock (true, 10.0 + b * block);
        runBlock (false, 30.0);           // stopped: a full frame
        runBlock (false, 30.0);           // unchanged: nothing
        runBlock (false, 45.0);           // located: another
        // a second output, with a state of its own, parked: its first block sends a full frame of its own, and
        // the first output's state is not touched by it
        te::MidiOutputDevice::TimecodeState other;
        {
            te::MidiMessageArray out;
            mtcForBlock (false, false, 45.0, 45.0 + block, out, other);
            for (auto& m : out) rd.handle (m, 45.0 + start);
        }
        runBlock (false, 45.0);           // the first output, unchanged: nothing
        clock.rateIndex.store (savedRate);
        clock.startSeconds.store (savedStart);
        check (readings > 480 && worst < 1.0e-6 && fulls == 3,
               "MTC out: the engine's blocks carry quarter frames read back exactly (" + juce::String (readings) + " readings at 29.97 drop from 01:00:00;00), "
               "a full frame on stop and on each locate, and one for a second output, each output's state its own (" + juce::String (fulls) + " full frames, 3 expected)");
    }

    // 6. LTC at every rate (23.976 and 30 drop added): frames decode in sequence, each on time
    {
        juce::StringArray bad;
        struct Case { int rateIndex; double sampleRate; };
        for (auto c : { Case { tc::r23976, 48000.0 }, Case { tc::r24, 44100.0 }, Case { tc::r25, 48000.0 }, Case { tc::r2997df, 96000.0 },
                        Case { tc::r2997ndf, 48000.0 }, Case { tc::r30, 48000.0 }, Case { tc::r30df, 48000.0 }, Case { tc::r5994df, 48000.0 } })
        {
            const auto r = ltcRateFor (c.rateIndex);
            tonkori::ltc::Encoder enc; enc.prepare (c.sampleRate); enc.fpsRate = r; enc.level = 0.5f;
            tonkori::ltc::Decoder dec; dec.prepare (c.sampleRate);
            const double t0 = 3599.0;           // crosses the hour
            int frames = 0;
            double worst = 0;
            dec.onFrame = [&] (const tonkori::ltc::Timecode& t, int idx, bool)
            {
                ++frames;
                const double tcSeconds = (double) (tonkori::ltc::toFrameCount (t, r) + 1) / tonkori::ltc::framesPerSecond (r);
                worst = juce::jmax (worst, std::abs (tcSeconds - (t0 + idx / c.sampleRate)));
            };
            const int n = (int) (c.sampleRate * 2.0);
            std::vector<float> buf ((size_t) n);
            enc.render (buf.data(), n, t0);
            dec.process (buf.data(), n);
            const int expect = (int) (2.0 * tonkori::ltc::framesPerSecond (r)) - 2;
            if (frames < expect || worst > 0.0002) bad.add (juce::String (tc::rate (c.rateIndex).name) + ": " + juce::String (frames) + " frames, off by " + juce::String (worst * 1000.0, 3) + " ms");
        }
        check (bad.isEmpty(), "LTC: every rate decodes in sequence across the hour, each frame timed within 0.2 ms (23.976, 24, 25, 29.97 drop and non-drop, 30, 30 drop, 59.94 drop as 29.97)"
                              + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
    }

    // 7. Chasing
    {
        Scenario s;
        auto r = runChase (s);
        check (r.lockTime > 0 && r.lockTime < 1.0 && r.maxErr < 0.006 && r.meanErr < 0.003 && r.relocks == 0,
               "Chase MTC 25 fps: locks within a second, then within 6 ms of the timecode (" + r.text() + ")");

        Scenario d;
        d.rateFps = 30000.0 / 1001.0; d.rateIndex = tc::r2997df; d.ltc = true; d.jitter = 0.0002;
        r = runChase (d);
        check (r.lockTime > 0 && r.lockTime < 1.2 && r.maxErr < 0.006 && r.relocks == 0,
               "Chase LTC 29.97 drop-frame: locks within 1.2 s, then within 6 ms (" + r.text() + ")");

        Scenario drift;
        drift.ppm = 3000; drift.runFor = 30.0;
        r = runChase (drift);
        check (r.relocks >= 2 && r.maxErr < 0.04 + 0.012,
               "Chase with the transport clock 3000 ppm fast: relocates whenever it drifts a frame, never further (" + r.text() + ")");

        // an offset that stands still inside a frame (the trims after the start spent on spoiled readings): corrected, once
        Scenario nudged;
        nudged.nudgeAt = 4.0; nudged.nudgeBy = 0.025; nudged.runFor = 14.0;
        r = runChase (nudged);
        check (r.fineTrims == 1 && r.relocks == 0 && r.maxErr > 0.02 && r.lateErr < 0.006,
               "Chase: put 25 ms off after locking (inside a frame, where it used to stay for good), it corrects itself once and is back within 6 ms ("
               + r.text() + ", " + juce::String (r.fineTrims) + " fine trim, late error " + juce::String (r.lateErr * 1000.0, 1) + " ms)");
        // position readings that jitter by 15 ms either way, the true position right: nothing is moved
        Scenario shaky;
        shaky.wobble = 0.015; shaky.runFor = 14.0;
        r = runChase (shaky);
        check (r.fineTrims == 0 && r.relocks == 0 && r.maxErr < 0.012,
               "Chase: readings of the position that jitter 15 ms either way move nothing (" + r.text() + ", " + juce::String (r.fineTrims) + " fine trims)");
        // Build 47 on the build Mac: locked 14.4 ms off, and stayed there. Readings that jitter as much as a busy machine's
        // (12 ms either way) spread wider than the old rule allowed, so it never trimmed; the median of the readings shows
        // the offset all the same, and now decides
        Scenario busy;
        busy.nudgeAt = 4.0; busy.nudgeBy = 0.015; busy.runFor = 14.0; busy.wobble = 0.012;
        r = runChase (busy);
        check (r.fineTrims == 1 && r.relocks == 0 && r.lateErr < 0.006,
               "Chase: 15 ms off after locking, with readings that jitter 12 ms either way (a busy machine): it corrects itself once and is back within 6 ms ("
               + r.text() + ", " + juce::String (r.fineTrims) + " fine trim, late error " + juce::String (r.lateErr * 1000.0, 1) + " ms)");
        // Build 70: the position reads where the transport was sent for 0.4 s after a start or jump, then where it is
        // heard, 25 ms behind. The jumps learnt their delay from their first readings, which said nothing was wrong:
        // every fine trim landed 25 ms behind again. Now a fine trim learns the delay from its second and a half of
        // readings, and lands
        Scenario late;
        late.latency = 0.025; late.runFor = 14.0;
        r = runChase (late);
        check (r.lateErr < 0.006 && r.fineTrims <= 2 && r.relocks == 0,
               "Chase: with a position that reads where it was sent at first and 25 ms behind once settled, it lands within 6 ms ("
               + r.text() + ", " + juce::String (r.fineTrims) + " fine trims, late error " + juce::String (r.lateErr * 1000.0, 1) + " ms)");
        late.wobble = 0.007;                  // and as jittery as the build Mac's readings
        r = runChase (late);
        check (r.lateErr < 0.008 && r.fineTrims <= 3 && r.relocks == 0,
               "Chase: the same with readings that jitter 7 ms either way: it lands, the heard error within 8 ms ("
               + r.text() + ", " + juce::String (r.fineTrims) + " fine trims, late error " + juce::String (r.lateErr * 1000.0, 1) + " ms)");
        // and a clock that runs fast is still left to the frame rule (tested above): no fine trims on a slide
        check (runChase (drift).fineTrims == 0, "Chase: a sliding error (a fast clock) gets no fine trims, only the relocation at a frame");

        Scenario gap;
        gap.dropoutAt = 5.0; gap.dropoutFor = 0.3;
        r = runChase (gap);
        const bool rodeThrough = r.stops == 0 + (r.stoppedAtEnd ? 1 : 0) && r.maxErr < 0.006;
        Scenario loss;
        loss.dropoutAt = 5.0; loss.dropoutFor = 1.5;
        const auto r2 = runChase (loss);
        check (rodeThrough && r2.stops >= 2 && r2.maxErr < 0.006,
               "Chase through a dropout: 0.3 s keeps playing (freewheel); 1.5 s stops, then relocks when the timecode returns ("
               + r.text() + "; " + r2.text() + ")");

        Scenario jump;
        jump.jumpAt = 6.0; jump.jumpBy = 42.0;
        r = runChase (jump);
        check (r.maxErr < 0.006, "Chase: the source jumps 42 s, the transport follows within a second and is back within 6 ms (" + r.text() + ")");

        Scenario stop;
        stop.stopAt = 8.0;
        r = runChase (stop);
        check (r.stoppedAtEnd && std::abs (r.parkedError) < 1.0 / 25.0,
               "Chase: the source stops (full frame); the transport stops and parks there (off by " + juce::String (r.parkedError * 1000.0, 1) + " ms)");

        Scenario off;
        off.offset = 2.0; off.sessionStart = 3602.0;
        r = runChase (off);
        check (r.lockTime > 0 && r.maxErr < 0.006, "Chase with an offset and another session start: holds within 6 ms (" + r.text() + ")");
    }
    // 8. The Generator's LTC follows the session timecode (rate and start), and every processor's
    //    panel builds with every parameter it reads (a missing one used to crash the panel's timer)
    {
        struct Head : juce::AudioPlayHead
        {
            double t = 0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p;
                p.setTimeInSeconds (t);
                p.setIsPlaying (true);
                return p;
            }
        } head;
        auto& clock = SessionClock::get();
        const int savedRate = clock.rateIndex.load();
        const double savedStart = clock.startSeconds.load();
        clock.rateIndex.store (tc::r2997df);
        clock.startSeconds.store (tc::secondsFromFrames (tc::framesFromFields ({ 10, 0, 0, 0, false }, tc::rate (tc::r2997df)), tc::rate (tc::r2997df)));

        bool ltcOk = false;
        juce::String ltcText = "no generator";
        if (auto g = tonkori::fx::create ("gen.function"))
        {
            auto setParam = [&] (const char* id, float v)
            {
                if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (g->apvts.getParameter (id))) p->setValueNotifyingHost (p->convertTo0to1 (v));
            };
            setParam ("wave", 8.0f);
            setParam ("session", 1.0f);
            setParam ("level", -6.0f);
            g->setPlayHead (&head);
            g->setPlayConfigDetails (2, 2, 48000.0, 480);
            g->prepareToPlay (48000.0, 480);
            tonkori::ltc::Decoder dec;
            dec.prepare (48000.0);
            std::vector<tonkori::ltc::Timecode> got;
            dec.onFrame = [&] (const tonkori::ltc::Timecode& t, int, bool) { got.push_back (t); };
            juce::AudioBuffer<float> b (2, 480);
            juce::MidiBuffer midi;
            head.t = 5.0;                                   // five seconds into the session
            for (int i = 0; i < 100; ++i)
            {
                b.clear();
                g->processBlock (b, midi);
                dec.process (b.getReadPointer (0), 480);
                head.t += 0.01;
            }
            g->releaseResources();
            if (! got.empty())
            {
                const auto r = tonkori::ltc::Rate::fps2997df;
                const auto first = tonkori::ltc::toFrameCount (got.front(), r);
                const auto want = tc::framesFromSeconds (clock.startSeconds.load() + 5.0, tc::rate (tc::r2997df));
                ltcOk = got.front().drop && got.front().hours == 10 && std::abs (first - want) <= 2;
                ltcText = got.front().toString() + " (" + juce::String (got.size()) + " frames)";
            }
        }
        clock.rateIndex.store (savedRate);
        clock.startSeconds.store (savedStart);
        check (ltcOk, "Generator LTC follows the session timecode: a 29.97 drop session starting at 10:00:00;00, five seconds in, sends " + ltcText);

        int panels = 0, made = 0;
        juce::StringArray failed;
        for (auto& e : tonkori::fx::catalogue())
            if (auto p = e.create())
            {
                ++made;
                if (auto panel = p->createPanel()) ++panels;
                else failed.add (e.info.name);
            }
            else failed.add (e.info.name + " (not created)");
        check (failed.isEmpty() && panels == made && made == (int) tonkori::fx::catalogue().size(),
               "Every Tonkori processor builds its panel (" + juce::String (panels) + " of " + juce::String ((int) tonkori::fx::catalogue().size()) + ")"
                                                + (failed.isEmpty() ? juce::String() : ": " + failed.joinIntoString (", ")));
    }
    juce::ignoreUnused (dir);
}

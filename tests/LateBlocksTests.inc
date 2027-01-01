/*  Group 282: chasing LTC on a sound card whose blocks come late.

    The controller itself, through its audio callback: LTC made by the encoder goes in block by block, on a clock the test
    holds, and a transport that behaves as the engine's does (a command takes two blocks, the audible position steps once
    per block and is carried on by the time since) is chased. What is measured is where the transport plays against the
    timecode in the same block, in samples, which no clock can blur. */
namespace lateblockstest
{
    namespace ts = tonkori::sync;

    /** The engine's transport, as SyncController::EditTransport sees it. */
    struct Player : ts::Chase::Transport
    {
        double pos = 0, heard = 0, heardAt = 0;     // where it plays; what was heard at the last block, and when that came
        bool playing = false, starting = false;
        std::vector<std::pair<int, double>> jumps;  // blocks to wait, where to
        int startIn = -1;
        int moved = 0;                              // how often it was moved while it played: each is heard
        std::function<double()> wall, since;
        double position() override { return heard + (playing ? since() : 0.0); }
        bool isPlaying() override { return playing || starting; }
        void play() override { starting = true; startIn = 2; }
        void stop() override { playing = starting = false; startIn = -1; }
        void locate (double s) override { jumps.push_back ({ 2, s }); if (playing) ++moved; }
        /** One block of n samples plays, and is heard. */
        void block (int n, double rate)
        {
            for (auto& j : jumps) if (--j.first == 0) pos = j.second;
            jumps.erase (std::remove_if (jumps.begin(), jumps.end(), [] (const auto& j) { return j.first <= 0; }), jumps.end());
            if (startIn > 0 && --startIn == 0) { playing = true; starting = false; }
            if (playing) pos += n / rate;
            heard = pos; heardAt = wall();
        }
    };

    struct Card
    {
        double late = 0;            // the thread wakes up to this late (s), and runs what is overdue back to back
        int block = 256;
        double rate = 48000.0;
        double stopAt = -1, stopFor = 0;    // no blocks at all for a while, and what was played in to it is lost
        double seconds = 14.0;
        double nudgeAt = -1, nudge = 0;     // the transport is moved by hand
        int seed = 1;
    };
    struct Heard { double median = 1.0, worst = 1.0; int moves = 0, moved = 0, lateBlocks = 0, stops = 0; bool played = false; };

    inline Heard chase (te::Engine& engine, juce::PropertiesFile& props, const Card& card)
    {
        double wall = 1000.0;
        ts::SyncController sync (engine, props);
        // the test is its card: the engine's own is not to call it, and says nothing of the rate
        engine.getDeviceManager().deviceManager.removeAudioCallback (&sync);
        tonkori::audio::VirtualAudioDevice device;
        device.open (1, 3, card.rate, card.block);
        sync.audioDeviceAboutToStart (&device);
        sync.clock = [&wall] { return wall; };
        auto owned = std::make_unique<Player>();
        auto& player = *owned;
        player.wall = sync.clock;
        player.since = [&sync] { return sync.sinceLastBlock(); };
        sync.setTransport (std::move (owned));
        ts::SyncController::Settings s;
        s.chase = ts::SyncController::Source::ltc;
        sync.setSettings (s);
        sync.sessionTimecodeChanged();

        tonkori::ltc::Encoder enc;
        enc.prepare (card.rate); enc.fpsRate = tonkori::ltc::Rate::fps25; enc.level = 0.5f;
        std::vector<float> in ((size_t) card.block), outL ((size_t) card.block), outR ((size_t) card.block);
        const float* ins[] = { in.data() };
        float* outs[] = { outL.data(), outR.data() };
        const juce::AudioIODeviceCallbackContext context;

        juce::Random rnd (card.seed);
        const double start = wall, period = card.block / card.rate;
        double due = start + period, wake = due, played = 0, nextTick = wall + 0.01, lost = 0;
        bool wasPlaying = false, nudged = false;
        std::vector<double> errors;
        Heard h;
        while (wall < start + card.seconds)
        {
            if (wake <= nextTick)
            {
                wall = juce::jmax (wall, wake);
                if (card.stopAt > 0 && wall - start > card.stopAt && lost == 0) { lost = card.stopFor; due += lost; wake = due; played += lost; continue; }
                if (wall - due >= period) ++h.lateBlocks;
                if (card.nudgeAt > 0 && wall - start > card.nudgeAt && ! nudged) { nudged = true; player.pos += card.nudge; player.moved = 0; }
                enc.render (in.data(), card.block, 3610.0 + played);
                player.block (card.block, card.rate);
                sync.audioDeviceIOCallbackWithContext (ins, 1, outs, 2, card.block, context);
                played += card.block / card.rate;
                if (wasPlaying && ! player.isPlaying()) ++h.stops;
                wasPlaying = player.isPlaying();
                // where it plays against the timecode of the same block's end
                if (player.playing && wall - start > card.seconds - 6.0) errors.push_back (player.pos - (10.0 + played));
                due += period;
                // still overdue: at once. Caught up: it sleeps, and may wake late
                wake = due < wall ? wall + 0.0001 : due + (card.late > 0 && rnd.nextInt (6) == 0 ? rnd.nextDouble() * card.late : 0.0);
            }
            else
            {
                wall = juce::jmax (wall, nextTick);
                nextTick += 0.01;
                sync.tick (wall);
            }
        }
        const auto st = sync.getStatus();
        h.moves = st.relocks + st.fineTrims;
        h.moved = player.moved;
        h.played = player.playing && ! errors.empty();
        if (h.played)
        {
            for (auto& e : errors) e = std::abs (e);
            h.worst = *std::max_element (errors.begin(), errors.end());
            std::nth_element (errors.begin(), errors.begin() + (long) errors.size() / 2, errors.end());
            h.median = errors[errors.size() / 2];
        }
        return h;
    }

    static void tests (te::Engine& engine, const juce::File& dir)
    {
        auto& session = tonkori::sync::SessionClock::get();
        const int rateBefore = session.rateIndex.load(); const double startBefore = session.startSeconds.load();
        session.rateIndex.store (tonkori::tc::r25); session.startSeconds.store (3600.0);
        {
            juce::PropertiesFile::Options opt;
            opt.applicationName = "late-blocks-test"; opt.filenameSuffix = "settings"; opt.folderName = dir.getFullPathName();
            juce::PropertiesFile p (dir.getChildFile ("late-blocks.settings"), opt);
            auto ms = [] (double x) { return juce::String (x * 1000.0, 1) + " ms"; };
            {
                const auto h = chase (engine, p, {});
                check (h.played && h.worst < 0.005, "LTC chase on a card whose blocks come evenly: within 5 ms of the timecode (the worst " + ms (h.worst) + ", " + juce::String (h.moves) + " moves)");
            }
            {
                // the build Mac's simulated card, 31 Dec: 746 blocks late by a block or more in nine seconds, the worst 34 ms, held 22.6 ms off
                double worst = 0; int moves = 0, late = 0; bool played = true; juce::StringArray each;
                for (int seed = 1; seed <= 8; ++seed)
                {
                    Card c; c.late = 0.034; c.seed = seed;
                    const auto h = chase (engine, p, c);
                    played = played && h.played; worst = juce::jmax (worst, h.worst); moves = juce::jmax (moves, h.moves); late = juce::jmax (late, h.lateBlocks); each.add (juce::String (h.worst * 1000.0, 1));
                }
                check (played && worst < 0.005, "LTC chase on a card whose blocks come up to 34 ms late and then back to back (up to " + juce::String (late) + " of them a block late or more): within 5 ms of the timecode, eight times of eight (the worst "
                                                    + each.joinIntoString (", ") + " ms)");
                check (played && moves == 0, "  and it is not moved once for it, for each move is heard (the most in one go: " + juce::String (moves) + ")");
            }
            {
                // moved by hand on such a card: a jump takes effect with the card's next block, whenever the thread comes to run it. Aimed
                // by the wall clock it landed up to 34 ms from where it was sent, and was sent again (the build Mac, 31 Dec: 16 in six seconds)
                double worst = 0; int moved = 0; bool played = true; juce::StringArray each;
                for (int seed = 1; seed <= 12; ++seed)
                {
                    Card c; c.late = 0.034; c.seed = seed; c.nudgeAt = 6.0; c.nudge = seed % 2 == 0 ? 0.05 : -0.05;
                    const auto h = chase (engine, p, c);
                    played = played && h.played; worst = juce::jmax (worst, h.worst); moved = juce::jmax (moved, h.moved); each.add (juce::String (h.worst * 1000.0, 1) + "/" + juce::String (h.moved));
                }
                check (played && worst < 0.005 && moved <= 2, "LTC chase on the late card, and the transport moved by hand by 50 ms: back within 5 ms of the timecode in two moves at the most, twelve times of twelve (the worst in ms / moves: "
                                                    + each.joinIntoString (", ") + ")");
            }
            {
                Card c; c.late = 0.034; c.block = 1024; c.rate = 96000.0; c.seed = 3;
                const auto h = chase (engine, p, c);
                check (h.played && h.worst < 0.005 && h.moves == 0, "  the same at 96 kHz in blocks of 1024 (the worst " + ms (h.worst) + ", " + juce::String (h.moves) + " moves)");
            }
            {
                // a card that misses 60 ms: what came in is gone, and the transport is behind by as much. That is a real error, and is
                // put right (by a stop and a new start, as it was before)
                Card c; c.stopAt = 5.0; c.stopFor = 0.06;
                const auto h = chase (engine, p, c);
                check (h.played && h.worst < 0.005 && h.moves + h.stops >= 1, "LTC chase through 60 ms the card lost: it is put back where the timecode is (the worst after it " + ms (h.worst) + ", " + juce::String (h.moves) + " moves, " + juce::String (h.stops) + " stops)");
            }
            {
                // a card that stops for three seconds and comes back
                Card c; c.stopAt = 4.0; c.stopFor = 3.0; c.seconds = 16.0;
                const auto h = chase (engine, p, c);
                check (h.played && h.worst < 0.005, "LTC chase through three seconds without the card: it is back on the timecode afterwards (the worst " + ms (h.worst) + ")");
            }
        }
        session.rateIndex.store (rateBefore); session.startSeconds.store (startBefore);
    }
}

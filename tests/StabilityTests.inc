// Lane D, stability (lane-stability): three faults Build 52's notes left open, each with its regression test.
// Included by tests/EngineSelfTest.cpp.
//
// Group 113: Beat Detective's Conform while the session plays (the 15-minute soak's crash, seed 52, at 290 s).
//   The session plays on an audio thread of its own (the engine's hosted device, called the way a sound card calls
//   it) while the message thread conforms four drum tracks over and over, with the soak's other edits in between:
//   clips moved, split, duplicated, deleted, faded, stretched; loops, locates, play and stop. Every round is undone
//   to the start and redone. Checks: the audio thread keeps running, no clip is ever empty, undo always gives back
//   the session as it was and redo the session as it became.
// Group 114: what a control sends.
//   - A fader or pan drag is one undo step (the engine writes a track's volume and pan outside the undo history,
//     so a drag used to leave nothing to undo); a typed level is one step; a drag that ends where it began adds
//     nothing; the undo still finds a track that was deleted and brought back.
//   - MIDI timecode: every quarter frame carries its own time in the session, which is what the engine's MIDI
//     dispatcher waits for. Stamped from the block's start instead, the dispatcher sent a block's quarter frames
//     together, at once.

#include "../src/model/BeatDetective.h"
#include "../src/model/ParamUndo.h"
#include "../src/sync/SessionClock.h"
#include <thread>

namespace stabilitytest
{
    using namespace tracktion::literals;

    // a loose drum performance heard by one mic: a sharp attack and a 40 ms decay at each hit
    inline juce::File hitsFile (const juce::File& f, double fs, double seconds, const std::vector<double>& at, float level)
    {
        juce::AudioBuffer<float> b (1, (int) (fs * seconds));
        b.clear();
        for (auto t : at)
        {
            const int i0 = (int) std::llround (t * fs);
            for (int k = 0; k < (int) (0.04 * fs) && i0 + k < b.getNumSamples(); ++k)
                b.setSample (0, i0 + k, level * (float) std::exp (-k / (0.006 * fs)) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 180.0 * k / fs + 1.2));
        }
        juce::WavAudioFormat fmt;
        f.deleteFile();
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), fs, 1, 32, {}, 0)); w != nullptr)
            { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        return f;
    }

    /** Every clip of every audio track, by value, in order: what undo has to give back. */
    inline juce::String layout (te::Edit& edit)
    {
        juce::String s;
        auto r = [] (double v) { return juce::String (std::round (v * 1.0e7) / 1.0e7, 7); };
        for (auto* t : te::getAudioTracks (edit))
        {
            juce::StringArray clips;
            for (auto* c : t->getClips())
            {
                juce::String one;
                const auto p = c->getPosition();
                one << r (p.getStart().inSeconds()) << "+" << r (p.getLength().inSeconds()) << "@" << r (p.getOffset().inSeconds());
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    one << " x" << r (ac->getSpeedRatio()) << " in" << r (ac->getFadeIn().inSeconds()) << " out" << r (ac->getFadeOut().inSeconds())
                        << " g" << r (ac->getGainDB());
                clips.add (one);
            }
            clips.sort (false);
            s << t->getName() << ": " << clips.joinIntoString (", ") << "\n";
        }
        return s;
    }

    /** Where two layouts first differ, track by track (for the report). */
    inline juce::String firstDifference (const juce::String& want, const juce::String& got)
    {
        const auto a = juce::StringArray::fromLines (want), b = juce::StringArray::fromLines (got);
        for (int i = 0; i < std::max (a.size(), b.size()); ++i)
            if (a[i] != b[i]) return "wanted [" + a[i] + "], got [" + b[i] + "]";
        return {};
    }

    /** A clip no edit should ever leave behind: empty, or somewhere that isn't a time. */
    inline juce::String badClip (te::Edit& edit)
    {
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
            {
                const auto p = c->getPosition();
                if (! std::isfinite (p.getStart().inSeconds()) || ! std::isfinite (p.getLength().inSeconds()) || p.getStart() < 0_tp)
                    return t->getName() + ": a clip at " + juce::String (p.getStart().inSeconds());
                if (p.getLength() <= 0_td)
                    return t->getName() + ": an empty clip at " + juce::String (p.getStart().inSeconds(), 6);
            }
        return {};
    }

    /** The session's audio callback on a thread of its own, as a sound card's would be. */
    struct AudioThread
    {
        AudioThread (te::HostedAudioDeviceInterface& h, int block) : hosted (h), blockSize (block)
        {
            thread = std::thread ([this]
            {
                juce::AudioBuffer<float> buf (2, blockSize);
                juce::MidiBuffer midi;
                while (running.load())
                {
                    buf.clear();
                    hosted.processBlock (buf, midi);
                    for (int ch = 0; ch < 2; ++ch)
                        if (! std::isfinite (buf.getMagnitude (ch, 0, blockSize))) nonFinite.store (true);
                    blocks.fetch_add (1);
                    std::this_thread::sleep_for (std::chrono::microseconds (1500));      // a little faster than real time
                }
            });
        }
        ~AudioThread() { stop(); }
        void stop() { running.store (false); if (thread.joinable()) thread.join(); }

        te::HostedAudioDeviceInterface& hosted;
        const int blockSize;
        std::atomic<bool> running { true }, nonFinite { false };
        std::atomic<int> blocks { 0 };
        std::thread thread;
    };

    inline void conformWhilePlaying (te::Engine& engine, const juce::File& dir)
    {
        namespace bd = tonkori::beatdetective;
        const double fs = 48000.0;
        const int block = 512;
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        hosted.prepareToPlay (fs, block);

        const auto folder = dir.getChildFile ("conform-while-playing");
        folder.deleteRecursively();
        folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Conform while playing.tracktionedit"));
        edit->ensureNumberOfAudioTracks (4);
        tonkori::EngineProfile::applyToEdit (*edit);
        tonkori::tempo::setSessionTempo (*edit, 120.0);
        te::EditFileOperations (*edit).save (true, true, false);

        // four mics on one loose 16-beat performance (each a little later than the kick), as two clips each
        juce::Random take (113);
        std::vector<double> hits;
        for (int k = 0; k < 16; ++k) hits.push_back (0.25 + 0.5 * k + (take.nextDouble() - 0.5) * 0.04);
        const char* names[] { "Kick", "Snare", "Hat", "Room" };
        auto tracks = te::getAudioTracks (*edit);
        for (int t = 0; t < 4; ++t)
        {
            std::vector<double> at;
            for (auto h : hits) at.push_back (h + 0.0007 * t);
            auto f = hitsFile (folder.getChildFile (juce::String (names[t]) + ".wav"), fs, 8.5, at, 0.5f - 0.08f * (float) t);
            tracks[t]->setName (names[t]);
            tracks[t]->insertWaveClip (names[t], f, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, 0_td }, false);
            tracks[t]->insertWaveClip (names[t], f, { { te::TimePosition::fromSeconds (4.0), te::TimePosition::fromSeconds (8.5) }, te::TimeDuration::fromSeconds (4.0) }, false);
        }

        auto& um = edit->getUndoManager();
        um.clearUndoHistory();
        auto& transport = edit->getTransport();
        transport.ensureContextAllocated();
        transport.looping = true;
        transport.setLoopRange ({ 0_tp, te::TimePosition::fromSeconds (8.0) });
        transport.play (false);

        const double seconds = juce::SystemStats::getEnvironmentVariable ("TONKORI_STRESS_SECONDS", "20").getDoubleValue();
        const auto seedText = juce::SystemStats::getEnvironmentVariable ("TONKORI_STRESS_SEED", "52");
        juce::Random rng (seedText.getLargeIntValue());
        const bool verbose = juce::SystemStats::getEnvironmentVariable ("TONKORI_STRESS_VERBOSE", {}).isNotEmpty();
        auto pump = [&] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (std::max (1, ms)); };
        auto pickClip = [&]() -> te::AudioClipBase*
        {
            juce::Array<te::AudioClipBase*> all;
            for (auto* t : te::getAudioTracks (*edit))
                for (auto* c : t->getClips())
                    if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) all.add (ac);
            return all.isEmpty() ? nullptr : all[rng.nextInt (all.size())];
        };
        auto clipCount = [&] { int n = 0; for (auto* t : te::getAudioTracks (*edit)) n += t->getClips().size(); return n; };

        const auto start = layout (*edit);
        int conforms = 0, beatsSeen = 0, edits = 0, rounds = 0, undoMismatches = 0, redoMismatches = 0, transportMoves = 0;
        juce::String firstProblem, bad;
        const double began = juce::Time::getMillisecondCounterHiRes();
        {
            AudioThread audio (hosted, block);
            while ((juce::Time::getMillisecondCounterHiRes() - began) / 1000.0 < seconds && bad.isEmpty())
            {
                ++rounds;
                int transactions = 0;
                juce::StringArray roundLog;
                for (int step = 0; step < 10; ++step)
                {
                    const int what = rng.nextInt (14);
                    if (what >= 11)
                    {
                        // the transport, as the soak moves it: play or stop, a new loop, a locate
                        ++transportMoves;
                        if (what == 11) { if (transport.isPlaying()) transport.stop (false, false); else transport.play (false); }
                        else if (what == 12)
                        {
                            const double a = rng.nextDouble() * 6.0;
                            transport.setLoopRange ({ te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (a + 0.5 + rng.nextDouble() * 3.0) });
                            if (! transport.isPlaying()) transport.play (false);
                        }
                        else transport.setPosition (te::TimePosition::fromSeconds (rng.nextDouble() * 8.0));
                        pump (rng.nextInt (12));
                        continue;
                    }
                    um.beginNewTransaction ("stress " + juce::String (rounds) + "." + juce::String (step));
                    roundLog.add (juce::StringArray { "conform", "conform", "conform", "conform", "conform", "move", "split", "duplicate", "delete", "gain and fades", "stretch" }[what]);
                    ++transactions;
                    ++edits;
                    if (what <= 4)
                    {
                        // Beat Detective: some of the tracks, the whole session or a part of it, any grid, strength and swing
                        juce::Array<te::AudioTrack*> group;
                        for (auto* t : te::getAudioTracks (*edit)) if (rng.nextInt (3) != 0) group.add (t);
                        if (group.isEmpty()) group.add (te::getAudioTracks (*edit).getFirst());
                        te::TimeRange range { 0_tp, edit->getLength() + 1_td };
                        if (rng.nextBool())
                        {
                            const double a = rng.nextDouble() * 6.0;
                            range = { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (a + 0.5 + rng.nextDouble() * 4.0) };
                        }
                        bd::Settings s;
                        s.gridBeats = bd::gridChoices[rng.nextInt (5)];
                        s.strength = std::array<double, 4> { 1.0, 0.75, 0.5, 0.25 }[(size_t) rng.nextInt (4)];
                        s.swing = std::array<double, 4> { 0.0, 0.25, 0.5, 0.66 }[(size_t) rng.nextInt (4)];
                        const auto beats = bd::analyse (group, range);
                        beatsSeen += (int) beats.size();
                        if (verbose)
                        {
                            juce::StringArray names, b;
                            for (auto* t : group) names.add (t->getName());
                            for (auto x : beats) b.add (juce::String (x, 6));
                            std::cout << "        conform " << names.joinIntoString ("+") << " over " << range.getStart().inSeconds() << "-" << range.getEnd().inSeconds()
                                      << ", grid " << s.gridBeats << ", strength " << s.strength << ", swing " << s.swing << ", beats " << b.joinIntoString (" ") << "\n" << layout (*edit) << std::endl;
                        }
                        bd::conform (*edit, group, beats, s);
                        if (verbose) std::cout << "        after:\n" << layout (*edit) << std::endl;
                        ++conforms;
                    }
                    else if (auto* c = pickClip())
                    {
                        switch (what)
                        {
                            case 5: c->setStart (std::max (0_tp, c->getPosition().getStart() + te::TimeDuration::fromSeconds (rng.nextDouble() * 1.0 - 0.5)), false, true); break;
                            case 6:
                            {
                                const auto r = c->getEditTimeRange();
                                if (r.getLength().inSeconds() > 0.05)
                                    if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack()))
                                        ct->splitClip (*c, r.getStart() + te::TimeDuration::fromSeconds (r.getLength().inSeconds() * (0.2 + 0.6 * rng.nextDouble())));
                                break;
                            }
                            case 7: if (clipCount() < 160) if (auto n = te::duplicateClip (*c)) n->setStart (te::TimePosition::fromSeconds (rng.nextDouble() * 7.0), false, true); break;
                            case 8: if (clipCount() > 8) c->removeFromParent(); break;
                            case 9:
                            {
                                const double len = c->getPosition().getLength().inSeconds();
                                c->setGainDB ((float) (rng.nextDouble() * 12.0 - 9.0));
                                c->setFadeIn (te::TimeDuration::fromSeconds (rng.nextDouble() * len * 0.4));
                                c->setFadeOut (te::TimeDuration::fromSeconds (rng.nextDouble() * len * 0.4));
                                break;
                            }
                            default: c->setSpeedRatio (0.8 + rng.nextDouble() * 0.45); break;     // stretched: Conform reads its attacks without the audio
                        }
                    }
                    if (const auto b = badClip (*edit); b.isNotEmpty() && bad.isEmpty())
                        bad = b + " (round " + juce::String (rounds) + ", step " + juce::String (step) + ", action " + juce::String (what) + ")";
                    pump (rng.nextInt (15));
                }

                // the round undone to the start, redone to its end, undone again: each way gives the session exactly.
                // (All the way: the engine may file a late change of its own, a stretched clip's length, say, as a
                // step of its own, so the round can hold more steps than it made.)
                const auto end = layout (*edit);
                int undone = 0;
                while (um.canUndo()) { um.undo(); ++undone; pump (rng.nextInt (6)); }
                if (layout (*edit) != start)
                {
                    ++undoMismatches;
                    if (firstProblem.isEmpty()) firstProblem = "undo in round " + juce::String (rounds) + " (" + juce::String (undone) + " of " + juce::String (transactions) + " steps): "
                                                               + firstDifference (start, layout (*edit)) + "; the round: " + roundLog.joinIntoString (", ");
                }
                int redone = 0;
                while (um.canRedo() && um.redo()) { ++redone; pump (rng.nextInt (6)); }
                if (redone == undone && layout (*edit) != end)
                {
                    ++redoMismatches;
                    if (firstProblem.isEmpty()) firstProblem = "redo in round " + juce::String (rounds) + ": " + firstDifference (end, layout (*edit)) + "; the round: " + roundLog.joinIntoString (", ");
                }
                while (um.canUndo()) { um.undo(); pump (1); }
                um.clearUndoHistory();
            }
            transport.stop (false, true);
            pump (20);
            audio.stop();
            std::cout << "        " << rounds << " rounds in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - began) / 1000.0, 1) << " s: "
                      << conforms << " Conforms (" << beatsSeen << " beats), " << edits << " edits, " << transportMoves << " transport moves, "
                      << audio.blocks.load() << " audio blocks on their own thread" << std::endl;
            check (audio.blocks.load() > 200 && ! audio.nonFinite.load(),
                   "Beat Detective while playing: the session plays on its own audio thread through every Conform ("
                   + juce::String (conforms) + " Conforms, " + juce::String (audio.blocks.load()) + " blocks, every sample a number)");
        }
        check (bad.isEmpty(), "Beat Detective while playing: no edit leaves an empty clip or one at no time" + (bad.isEmpty() ? juce::String() : " (" + bad + ")"));
        check (undoMismatches == 0 && redoMismatches == 0 && rounds > 0,
               "Beat Detective while playing: each of " + juce::String (rounds) + " rounds undone gives the session back as it was, and redone as it became"
               + (firstProblem.isEmpty() ? juce::String() : " (first problem: " + firstProblem + ")"));
        hosted.prepareToPlay (fs, block);
    }

    /** Two clips on a track that overlap by more than a crossfade (seconds), or none. */
    inline juce::String overlap (te::AudioTrack& t, double allowed)
    {
        std::vector<std::pair<double, double>> spans;
        for (auto* c : t.getClips()) spans.push_back ({ c->getPosition().getStart().inSeconds(), c->getPosition().getEnd().inSeconds() });
        std::sort (spans.begin(), spans.end());
        for (size_t i = 0; i + 1 < spans.size(); ++i)
            if (spans[i].second - spans[i + 1].first > allowed + 1.0e-9)
                return juce::String (spans[i].first, 4) + "-" + juce::String (spans[i].second, 4) + " under " + juce::String (spans[i + 1].first, 4);
        return {};
    }

    /** The edit's audio, rendered (float). */
    inline juce::AudioBuffer<float> renderAll (te::Engine& engine, te::Edit& edit, const juce::File& out, double seconds)
    {
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { 0_tp, te::TimePosition::fromSeconds (seconds) };
        p.canRenderInMono = false;
        const auto f = te::Renderer::renderToFile ("render", p);
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        return b;
    }

    /** The seed-55 case, as a plain one: the first beat's grid line is the session's start, at 100%. Its piece (cut
        5 ms before the attack) would start before 0, and the piece before it would lie under it: the engine clamped
        the first to 0 and left the second in place, so a Conform left two clips on top of each other, and the next
        Conform an empty one. */
    inline void conformAtTheStart (te::Engine& engine, const juce::File& dir)
    {
        namespace bd = tonkori::beatdetective;
        const double fs = 48000.0;
        const auto folder = dir.getChildFile ("conform-at-start");
        folder.deleteRecursively();
        folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Conform at the start.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        tonkori::tempo::setSessionTempo (*edit, 120.0);
        te::EditFileOperations (*edit).save (true, true, false);
        std::vector<double> hits { 0.23, 0.754, 1.266, 1.757, 2.006, 2.488, 3.012, 3.497 };
        auto* t = te::getAudioTracks (*edit)[0];
        t->insertWaveClip ("Kick", hitsFile (folder.getChildFile ("Kick.wav"), fs, 4.0, hits, 0.5f), { { 0_tp, te::TimePosition::fromSeconds (4.0) }, 0_td }, false);
        juce::Array<te::AudioTrack*> group { t };
        juce::String problem;
        for (int pass = 0; pass < 3 && problem.isEmpty(); ++pass)                 // and again, on what the last one left
        {
            bd::Settings s;
            s.gridBeats = pass == 1 ? 0.5 : 1.0;
            edit->getUndoManager().beginNewTransaction ("Conform " + juce::String (pass));
            bd::conform (*edit, group, bd::analyse (group, { 0_tp, te::TimePosition::fromSeconds (4.0) }), s);
            if (auto b = badClip (*edit); b.isNotEmpty()) problem = "pass " + juce::String (pass + 1) + ": " + b;
            else if (auto o = overlap (*t, s.fadeSeconds); o.isNotEmpty()) problem = "pass " + juce::String (pass + 1) + ": clips on top of each other (" + o + ")";
        }
        // the first attack on the session's start, the others on their quarter notes
        const auto out = renderAll (engine, *edit, folder.getChildFile ("out.wav"), 4.0);
        double worst = 0;
        for (int k = 0; k < 8 && out.getNumSamples() > 0; ++k)
        {
            const int a = std::max (0, (int) ((0.5 * k - 0.05) * fs)), z = std::min (out.getNumSamples(), (int) ((0.5 * k + 0.05) * fs));
            float peak = 0;
            for (int i = a; i < z; ++i) peak = std::max (peak, std::abs (out.getSample (0, i)));
            for (int i = a; i < z; ++i) if (peak > 0 && std::abs (out.getSample (0, i)) >= 0.25f * peak) { worst = std::max (worst, std::abs (i / fs - 0.5 * k)); break; }
        }
        check (problem.isEmpty() && out.getNumSamples() > 0 && worst <= 0.001,
               "Beat Detective: a first beat whose grid line is the session's start: Conform leaves no clip under another and none empty, three times over, "
               "every attack within 1 ms of its grid line (worst " + juce::String (worst * 1000.0, 3) + " ms)" + (problem.isEmpty() ? juce::String() : " (" + problem + ")"));
    }

    /** Found by the sanitizer workflow on the Mac (the conform robot, seed 53): a session closed while the engine was
        recording automation. The edit lets its parameters' plug-ins go before its automation recorder, and once the
        edit is going a parameter can no longer tell the recorder it is deleted: the recorder then let go of parameters
        already freed (AddressSanitizer: heap-use-after-free in ~AutomationRecordManager, from ~Edit, from New Session).
        Here a fader is recorded in latch while the session plays, and the session is closed without stopping; under
        AddressSanitizer this read freed memory. */
    inline void automationAcrossClose (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("automation-across-close.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        auto tracks = te::getAudioTracks (*edit);
        for (auto* t : tracks) t->automationMode = te::AutomationMode::latch;
        auto& arm = edit->getAutomationRecordManager();
        auto& transport = edit->getTransport();
        transport.ensureContextAllocated();
        arm.setWritingAutomation (true);
        transport.play (false);
        // as a hand does: a touch on each fader while the transport plays and writes (as group 51's Touch test does,
        // before the transport's timer would stop it here, with no sound card to move the playhead)
        bool recording = false;
        if (transport.getCurrentPlaybackContext() != nullptr && transport.getCurrentPlaybackContext()->isPlaying())
        {
            for (auto* t : tracks)
            {
                auto* p = t->getVolumePlugin()->volParam.get();
                p->parameterChangeGestureBegin();
                t->getVolumePlugin()->setVolumeDb (-9.0f);
            }
            recording = arm.isRecordingAutomation();
        }
        edit.reset();                                            // New Session, Open Session or quitting, while it records
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        check (recording, "Session closed while automation records: the edit goes with two faders being recorded in latch, and lets go of them before their plug-ins "
                          "(under AddressSanitizer this used freed memory)");
    }

    //==============================================================================
    inline void faderUndo (te::Engine& engine, const juce::File& dir)
    {
        namespace pu = tonkori::paramundo;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("fader-undo.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        auto& um = edit->getUndoManager();
        auto tr = te::getAudioTracks (*edit);
        auto* vp = tr[0]->getVolumePlugin();
        auto near = [] (float a, float b) { return std::abs (a - b) < 1.0e-4f; };
        vp->setVolumeDb (0.0f);
        vp->setPan (0.0f);
        um.clearUndoHistory();

        // the engine's own behaviour, which is why the fix is needed: Undo puts back the level the session stores, but
        // the fader the session plays (the parameter) stays where the drag left it
        auto stored = [&] (te::VolumeAndPanPlugin& v) { return te::volumeFaderPositionToDB ((float) v.state.getProperty (te::IDs::volume, te::decibelsToVolumeFaderPosition (0.0f))); };
        um.beginNewTransaction ("bare");
        vp->setVolumeDb (-12.0f);
        um.undo();
        const bool engineKeepsIt = near (vp->getVolumeDb(), -12.0f) && near (stored (*vp), 0.0f);
        vp->setVolumeDb (0.0f);
        um.clearUndoHistory();
        check (engineKeepsIt, "Fader undo: on its own, Undo puts back the level the session stores but not the fader it plays (why a drag needs its own undo step)");

        // a drag: many values, one step; undo gives 0 dB back, redo the drag's end
        um.beginNewTransaction ("Fader");
        pu::Gesture drag;
        drag.begin (*vp->volParam);
        for (int i = 0; i <= 30; ++i) vp->setVolumeDb (-0.5f * (float) i);
        const bool recorded = drag.end (um);
        const float dragged = vp->getVolumeDb();
        um.undo();
        const float undone = vp->getVolumeDb();
        um.redo();
        const float redone = vp->getVolumeDb();
        um.undo();
        const bool storedUndone = near (stored (*vp), vp->getVolumeDb());
        um.redo();
        const bool storedRedone = near (stored (*vp), vp->getVolumeDb());
        check (recorded && near (dragged, -15.0f) && near (undone, 0.0f) && near (redone, -15.0f) && storedUndone && storedRedone,
               "Fader undo: a drag through 31 levels is one undo step: Undo gives 0 dB back (" + juce::String (undone, 2) + " dB), Redo -15 dB ("
               + juce::String (redone, 2) + " dB), the stored level the same as the fader each time");

        // pan, the same
        um.beginNewTransaction ("Pan");
        pu::Gesture panDrag;
        panDrag.begin (*vp->panParam);
        for (int i = 0; i <= 10; ++i) vp->setPan (-0.07f * (float) i);
        panDrag.end (um);
        um.undo();
        const float panUndone = vp->getPan();
        um.redo();
        check (near (panUndone, 0.0f) && near (vp->getPan(), -0.7f), "Fader undo: a pan drag is one undo step, undone to the centre and redone to -70");

        // a drag that ends where it began adds no move of its own, and its Undo leaves the fader where it is
        um.clearUndoHistory();
        um.beginNewTransaction ("Fader");
        pu::Gesture still;
        still.begin (*vp->volParam);
        vp->setVolumeDb (-3.0f);
        vp->setVolumeDb (-15.0f);
        const bool stillRecorded = still.end (um);
        um.undo();
        check (! stillRecorded && near (vp->getVolumeDb(), -15.0f) && near (stored (*vp), -15.0f),
               "Fader undo: a drag that ends where it began adds no move, and Undo leaves the fader where it is");

        // a typed level (or a menu's "Fader to 0 dB"): one step
        um.beginNewTransaction ("Fader");
        pu::set (*vp->volParam, te::decibelsToVolumeFaderPosition (-6.0f), um);
        const float typed = vp->getVolumeDb();
        um.undo();
        check (near (typed, -6.0f) && near (vp->getVolumeDb(), -15.0f), "Fader undo: a typed level is one undo step");

        // the step finds its track again after the track was deleted and brought back by undo
        auto* vp2 = tr[1]->getVolumePlugin();
        vp2->setVolumeDb (0.0f);
        um.clearUndoHistory();
        um.beginNewTransaction ("Fader");
        pu::Gesture second;
        second.begin (*vp2->volParam);
        vp2->setVolumeDb (-9.0f);
        second.end (um);
        const auto id = tr[1]->itemID;
        um.beginNewTransaction ("Delete track");
        edit->deleteTrack (tr[1]);
        um.undo();                                     // the track is back, a new object
        um.undo();                                     // the fader move, on that new object
        float back = 99.0f;
        if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit, id)))
            if (auto* v = t->getVolumePlugin()) back = v->getVolumeDb();
        check (near (back, 0.0f), "Fader undo: undone after its track was deleted and brought back, the move still reaches the track (" + juce::String (back, 2) + " dB)");

        // a gesture whose track goes away before it ends records nothing and does no harm
        edit->ensureNumberOfAudioTracks (3);
        auto* gone = te::getAudioTracks (*edit).getLast();
        um.clearUndoHistory();
        pu::Gesture orphan;
        orphan.begin (*gone->getVolumePlugin()->volParam);
        gone->getVolumePlugin()->setVolumeDb (-20.0f);
        edit->deleteTrack (gone);
        um.clearUndoHistory();
        check (! orphan.end (um) && ! um.canUndo(), "Fader undo: a drag whose track is deleted before the drag ends records nothing");
    }

    //==============================================================================
    inline void mtcStamps (te::Engine& engine, const juce::File& dir)
    {
        using namespace tonkori::sync;
        namespace tc = tonkori::tc;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("mtc-stamps.tracktionedit"));
        auto& clock = SessionClock::get();
        const int savedRate = clock.rateIndex.load();
        const double savedStart = clock.startSeconds.load();
        clock.rateIndex.store (tc::r25);
        clock.startSeconds.store (3600.0);                          // 01:00:00:00

        // blocks of 2048 samples at 48 kHz (42.7 ms): about four quarter frames each at 25 fps (one every 10 ms)
        const double block = 2048.0 / 48000.0;
        te::MidiOutputDevice::TimecodeState state;
        MtcReader rd;
        rd.sessionRateIndex = tc::r25;
        double worst = 0;
        int readings = 0, outside = 0, quarters = 0, blocksWithSeveral = 0, sharedStamp = 0;
        rd.onReading = [&] (const MtcReader::Reading& r) { if (r.running) { ++readings; worst = std::max (worst, std::abs (r.tcSeconds - r.at)); } };
        for (int b = 0; b < 200; ++b)
        {
            const double from = 20.0 + b * block, to = from + block;
            te::MidiMessageArray out;
            mtcSource (*edit, true, false, { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) }, out, state);
            int inBlock = 0;
            double last = -1.0;
            for (auto& m : out)
            {
                const double at = m.getTimeStamp();                // the session's time, as the dispatcher reads it
                if (at < from - 1.0e-9 || at >= to + 1.0e-9) ++outside;
                if (m.isQuarterFrame()) { ++quarters; ++inBlock; if (at == last) ++sharedStamp; last = at; }
                rd.handle (m, at + clock.startSeconds.load());
            }
            if (inBlock > 1) ++blocksWithSeveral;
        }
        // stopped: one full frame, at the block's own time
        te::MidiMessageArray parked;
        mtcSource (*edit, false, false, { te::TimePosition::fromSeconds (40.0), te::TimePosition::fromSeconds (40.0 + block) }, parked, state);
        const bool fullAtItsTime = parked.size() == 1 && std::abs (parked[0].getTimeStamp() - 40.0) < 1.0e-9;
        clock.rateIndex.store (savedRate);
        clock.startSeconds.store (savedStart);
        check (outside == 0 && quarters > 700 && blocksWithSeveral > 150 && sharedStamp == 0 && readings > 150 && worst < 1.0e-6,
               "MTC out: each quarter frame carries its own time in the session (the dispatcher's clock), inside its block and apart from the others: "
               + juce::String (quarters) + " quarter frames in 200 blocks of 2048 samples, " + juce::String (outside) + " outside their block, "
               + juce::String (sharedStamp) + " sharing a time, read back within " + juce::String (worst * 1.0e6, 3) + " us");
        check (fullAtItsTime, "MTC out: stopped, the full frame carries the block's time in the session");
    }

    inline void tests (te::Engine& engine, const juce::File& dir, int group)
    {
        if (group == 113) { conformAtTheStart (engine, dir); automationAcrossClose (engine, dir); conformWhilePlaying (engine, dir); }
        if (group == 114) { faderUndo (engine, dir); mtcStamps (engine, dir); }
    }
}

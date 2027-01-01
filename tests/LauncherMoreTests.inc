// Included by EngineSelfTest.cpp. Group 248: the clip launcher, further. Written with the code, before the window.
//   Follow actions: what a clip does once it has played, on the beat, to the sample; two of them with their chances; Undo.
//   Recording into a slot: from the launch position asked for to the one it is stopped at, and heard again from that very sample,
//   with nothing left out (the clip is made before the recording is finished: SlotRecorder.h). From a standstill, for a set number
//   of bars, round the session's loop, called off, undone, saved. Notes as well as sound.
//   Pads: a grid learnt from three presses, for devices numbered in four ways; what they take and what they let by; their lights.
//   Envelopes: a launched clip moves the fader as it does in the arrangement, from its own start, round its own loop.
#include "../src/music/FollowActions.h"
#include "../src/music/PadLauncher.h"

namespace launchermoretest
{
    namespace la = tonkori::launcher;
    namespace fo = tonkori::launcher::follow;
    namespace rf = tonkori::recordfrom;
    using What = te::FollowAction;
    static constexpr double rate = 48000.0;
    static constexpr int block = 256;
    inline void pumpFor (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    inline te::TimePosition sec (double s) { return te::TimePosition::fromSeconds (s); }

    /** Plays the session at the pace of a sound card, and keeps what came out by the time that passed (the session's loop does
        not turn it back). */
    struct Card : juce::Thread
    {
        Card (te::Edit& e) : Thread ("test sound card"), edit (e), hosted (e.engine.getDeviceManager().getHostedAudioDeviceInterface())
        {
            if (! startRealtimeThread (RealtimeOptions().withApproximateAudioProcessingTime (block, rate))) startThread (Priority::highest);
        }
        ~Card() override { stopThread (3000); }

        double now() const
        {
            if (auto* epc = edit.getTransport().getCurrentPlaybackContext()) if (auto sp = epc->getSyncPoint()) return sp->monotonicBeat.v.inBeats() * 0.5;      // (120 beats a minute)
            return 0.0;
        }

        void run() override
        {
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double next = juce::Time::getMillisecondCounterHiRes();
            while (! threadShouldExit())
            {
                const double before = now();
                buf.clear();
                hosted.processBlock (buf, midi);
                if (const double after = now(); std::abs ((after - before) * rate - block) < 0.5)
                {
                    const std::lock_guard<std::mutex> g (lock);
                    const auto at = (size_t) juce::jmax (0LL, std::llround (before * rate));
                    if (out.size() < at + (size_t) block) { out.resize (at + (size_t) block, 0.0f); played.resize (at + (size_t) block, 0); }
                    for (int i = 0; i < block; ++i) { out[at + (size_t) i] = buf.getSample (0, i); played[at + (size_t) i] = 1; }
                }
                next += block * 1000.0 / rate;
                const double t = juce::Time::getMillisecondCounterHiRes();
                if (next > t) std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) ((next - t) * 1000.0))); else next = t;
            }
        }
        void runTo (double s) { for (int i = 0; i < 8000 && now() < s; ++i) pumpFor (5); }

        float at (double s) { const std::lock_guard<std::mutex> g (lock); const auto k = (size_t) std::llround (s * rate); return k < out.size() ? out[k] : 0.0f; }
        std::optional<double> firstFrom (double s, std::function<bool (float)> pred)
        {
            const std::lock_guard<std::mutex> g (lock);
            for (auto k = (size_t) std::llround (s * rate); k < out.size(); ++k) if (played[k] != 0 && pred (out[k])) return (double) k / rate;
            return {};
        }
        /** The largest difference, in samples from `from` for `length`, from a signal; samples in no played block are counted apart. */
        struct Off { double worst = 0.0; double where = 0.0; int missing = 0, wrong = 0; juce::StringArray runs; };
        /** (Wrong is over -100 dB. It was -70: where the clip goes over from the beginning of the recording to the whole of it, some 90
            samples were off, by up to -69.5 as the sound happened to be there, and now and then that was over. The resampler began
            there with nothing before it; engine patch 0050. `round`: how long the clip is, in seconds. A start and the place where it comes round are smoothed by the engine for up
            to 2.5 ms either side: those are not judged.) */
        Off against (double from, double length, double round, const std::function<float (juce::int64)>& want)
        {
            const std::lock_guard<std::mutex> g (lock);
            Off o;
            const auto a = std::llround (from * rate), n = std::llround (length * rate), turn = std::llround (round * rate), seam = std::llround (0.0025 * rate);
            juce::int64 began = -1, last = -1;
            double most = 0.0;
            auto end = [&] { if (began >= 0 && o.runs.size() < 12) o.runs.add (juce::String ((double) (a + began) / rate, 5) + " s for " + juce::String (last - began + 1) + " at " + juce::String (juce::Decibels::gainToDecibels (most, -200.0), 1) + " dB"); began = -1; most = 0.0; };
            for (juce::int64 i = 0; i < n; ++i)
            {
                if (a + i >= (juce::int64) out.size() || played[(size_t) (a + i)] == 0) { ++o.missing; continue; }
                if (i % turn < seam || i % turn >= turn - seam) continue;
                const double d = std::abs ((double) out[(size_t) (a + i)] - want (i));
                if (d > 1.0e-5) { ++o.wrong; if (began >= 0 && i - last > 48) end(); if (began < 0) began = i; last = i; most = std::max (most, d); }
                if (d > o.worst) { o.worst = d; o.where = (double) (a + i) / rate; }
            }
            end();
            return o;
        }

        te::Edit& edit;
        te::HostedAudioDeviceInterface& hosted;
        std::mutex lock;
        std::vector<float> out;
        std::vector<char> played;
    };

    inline juce::String text (std::optional<double> v) { return v ? juce::String (*v, 6) + " s" : juce::String ("never"); }

    inline std::unique_ptr<te::Edit> session (te::Engine& engine, const juce::File& dir, const juce::String& name, int tracks)
    {
        auto e = newEdit (engine, dir, name, tracks);
        e->tempoSequence.getTempo (0)->setBpm (120.0);                       // a bar of 4/4 is 2 s
        recordfromtest::prepareDevice (engine, *e);
        engine.getDeviceManager().getHostedAudioDeviceInterface().prepareToPlay (rate, block);
        pumpFor (100);
        la::setQuantisation (*e, te::LaunchQType::bar);
        return e;
    }

    inline juce::File level (const juce::File& dir, float v, double seconds)
    {
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), v, b.getNumSamples());
        const auto f = dir.getChildFile ("level " + juce::String (v) + " " + juce::String (seconds) + ".wav");
        writeWav (f, b, rate, 32);
        return f;
    }

    //==============================================================================
    inline void followTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = session (engine, dir, "follow", 1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto& um = edit->getUndoManager();
        la::ensureGrid (*edit, 6);
        // slots 1, 2 and 3 are a group; 4 is empty; 5 is another
        std::vector<te::Clip*> c;
        const float levels[] = { 0.5f, 0.25f, 0.125f, 0.0625f };
        const int scenes[] = { 0, 1, 2, 4 };
        for (int i = 0; i < 4; ++i)
        {
            auto a = t->insertWaveClip ("L" + juce::String (i + 1), level (dir, levels[i], 2.0), { { sec (100), sec (102) }, {} }, false);
            c.push_back (la::putInSlot (*a, *t, scenes[i]));
            a->removeFromParent();
        }

        // kept, told, undone
        um.beginNewTransaction ("Follow Action");
        fo::Follow f;
        f.after = 2.0; f.actions = { { What::currentGroupNext, 0.75 }, { What::globalStop, 0.25 } };
        fo::set (*c[0], f, &um);
        const auto got = fo::get (*c[0]);
        const bool kept = got.isOn() && got.after == 2.0 && got.actions.size() == 2 && got.actions[0].what == What::currentGroupNext && std::abs (got.actions[1].chance - 0.25) < 1e-9
                          && fo::describe (got) == "After 2 loops: next clip, and stop after the last (75 %), or stop (25 %)";
        um.undo();
        const bool gone = ! fo::get (*c[0]).isOn() && fo::describe (fo::get (*c[0])) == "Goes round until it is stopped";
        um.redo();
        const bool again = fo::get (*c[0]).actions.size() == 2;
        um.undo();
        um.beginNewTransaction ("Follow Action");
        f.actions = { { What::globalPlayAgain, 1.0 } };
        fo::set (*c[0], f, &um);
        const bool afterUndo = fo::get (*c[0]).actions.size() == 1;
        check (kept && gone && again && afterUndo, "Follow action: kept with its clip and told in words (" + fo::describe (got) + "); Undo, Redo, and set again after an Undo");

        // its number changed while it does nothing, then an action chosen, then Undo: what the panel does
        {
            fo::Follow n;
            n.after = 3.0;
            um.beginNewTransaction ("Follow Action");
            fo::set (*c[1], n, &um);
            const bool still = fo::get (*c[1]).actions.empty();
            n.actions = { { What::currentGroupRoundRobin, 1.0 } };
            um.beginNewTransaction ("Follow Action");
            fo::set (*c[1], n, &um);
            const bool on = fo::get (*c[1]).isOn() && fo::get (*c[1]).after == 3.0;
            um.undo();
            const bool offAgain = fo::get (*c[1]).actions.empty();
            n.unit = fo::Follow::Unit::beats; n.after = 6.0;
            fo::set (*c[1], n, nullptr);
            const bool beats = fo::get (*c[1]).unit == fo::Follow::Unit::beats && fo::get (*c[1]).after == 6.0 && fo::get (*c[1]).actions.size() == 1;
            fo::set (*c[1], {}, nullptr);
            check (still && on && offAgain && beats && fo::get (*c[1]).actions.empty(), "Follow action: a number alone chooses none, Undo takes the chosen one off, and off is off");
        }

        // round and round the group, one loop each: 0.5, 0.25, 0.125, 0.5
        fo::Follow round;
        round.actions = { { What::currentGroupRoundRobin, 1.0 } };
        for (int i = 0; i < 3; ++i) fo::set (*c[(size_t) i], round, nullptr);
        recordfromtest::settle (*edit);
        Card card (*edit);
        auto& transport = edit->getTransport();
        transport.setPosition (te::TimePosition());
        transport.play (false);
        pumpFor (50);
        const double t0 = card.now();
        juce::ignoreUnused (t0);
        card.runTo (0.6);
        la::launchSlot (*t, 0);
        card.runTo (10.5);
        const auto start = card.firstFrom (0.3, [] (float v) { return std::abs (v) > 1e-6f; });
        const double s0 = start.value_or (0.0);
        const auto second = card.firstFrom (s0 + 1.0, [] (float v) { return std::abs (v - 0.5f) > 1e-3f; });
        const float a = card.at (s0 + 1.0), b = card.at (s0 + 3.0), d = card.at (s0 + 5.0), e = card.at (s0 + 7.0);
        check (start && second && std::abs (*second - s0 - 2.0) < 1.5 / rate && std::abs (a - 0.5f) < 1e-4f && std::abs (b - 0.25f) < 1e-4f && std::abs (d - 0.125f) < 1e-4f && std::abs (e - 0.5f) < 1e-4f,
               "Follow action: three clips one after another, a loop each, then round again (" + juce::String (a, 4) + ", " + juce::String (b, 4) + ", " + juce::String (d, 4) + ", " + juce::String (e, 4)
               + "), the change at the end of the bar to the sample (" + text (second) + ", launched at " + text (start) + ")");

        // changed while it plays: after 3 beats, stop
        fo::Follow stop;
        stop.unit = fo::Follow::Unit::beats; stop.after = 3.0; stop.actions = { { What::globalStop, 1.0 } };
        fo::set (*c[1], stop, nullptr);
        la::stopAll (*edit);
        card.runTo (card.now() + 2.1);
        const double from = card.now();
        la::launchSlot (*t, 1);
        card.runTo (from + 5.0);
        const auto began = card.firstFrom (from, [] (float v) { return std::abs (v - 0.25f) < 1e-4f; });
        const auto ended = began ? card.firstFrom (*began + 0.5, [] (float v) { return std::abs (v - 0.25f) > 1e-3f; }) : std::nullopt;
        check (began && ended && std::abs (*ended - *began - 1.5) < 0.004 && std::abs (card.at (*ended + 0.1)) < 1e-6f, "Follow action: after 3 beats, stop (played for " + juce::String (began && ended ? *ended - *began : 0.0, 4) + " s)");

        // over the empty slot to the next group; and of two choices the one with all the chance
        fo::Follow jump;
        jump.actions = { { What::globalPlayAgain, 0.0 }, { What::nextGroupFirst, 1.0 } };
        fo::set (*c[2], jump, nullptr);
        const double from2 = card.now();
        la::launchSlot (*t, 2);
        card.runTo (from2 + 5.0);
        const auto other = card.firstFrom (from2, [] (float v) { return std::abs (v - 0.0625f) < 1e-4f; });
        const auto third = card.firstFrom (from2, [] (float v) { return std::abs (v - 0.125f) < 1e-4f; });
        check (other && third && std::abs (*other - *third - 2.0) < 0.004, "Follow action: past the empty slot to the next group's first clip, the choice that has all the chance (" + juce::String (other && third ? *other - *third : 0.0, 4) + " s later)");

        // back to the arrangement
        auto arr = t->insertWaveClip ("Arr", level (dir, 0.03f, 200.0), { { sec (0), sec (200) }, {} }, false);
        fo::Follow back;
        back.actions = { { What::globalReturnToArrangement, 1.0 } };
        fo::set (*c[3], back, nullptr);
        const double from3 = card.now();
        la::launchSlot (*t, 4);
        card.runTo (from3 + 6.0);
        pumpFor (300);
        const float arrangement = card.at (card.now() - 0.2);
        check (arr != nullptr && std::abs (arrangement - 0.03f) < 1e-4f && ! la::playingSlots (*t), "Follow action: back to the arrangement (level " + juce::String (arrangement, 4) + ")");
        transport.stop (false, false);
    }

    //==============================================================================
    /** A sound of its own at every sample: three tones that never line up. */
    inline float tune (juce::int64 k)
    {
        const double t = (double) k / rate, w = juce::MathConstants<double>::twoPi;
        return (float) (0.2 * std::sin (w * 233.1 * t) + 0.15 * std::sin (w * 97.7 * t + 1.0) + 0.1 * std::sin (w * 611.3 * t + 0.4));
    }

    inline juce::String told (const Card::Off& o, double length)
    {
        return juce::String (o.wrong) + " samples wrong, " + juce::String (o.missing) + " not played, of " + juce::String (std::llround (length * rate)) + "; the largest difference " + juce::String (juce::Decibels::gainToDecibels (o.worst, -200.0), 1)
               + " dB" + (o.wrong > 0 ? " at " + juce::String (o.where, 4) + " s: " + o.runs.joinIntoString ("; ") : juce::String());
    }

    inline void recordTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = session (engine, dir, "slot-record", 2);
        auto tr = te::getAudioTracks (*edit);
        auto* source = tr[0]; auto* dest = tr[1];
        source->setName ("Source"); dest->setName ("Looper");
        juce::AudioBuffer<float> song (2, (int) (rate * 90.0));
        for (int i = 0; i < song.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) song.setSample (c, i, tune (i));
        const auto songFile = dir.getChildFile ("song.wav");
        writeWav (songFile, song, rate, 32);
        source->insertWaveClip ("Song", songFile, { { sec (0), sec (90) }, {} }, false);
        source->getVolumePlugin()->setVolumeDb (-200.0f);                        // it is recorded before its fader, and heard only from the slot
        rf::setSource (*dest, *source, rf::Tap::preFx, false, nullptr);
        la::ensureGrid (*edit, 8);
        la::SlotRecorder recorder (*edit);
        juce::String problem;
        recorder.onProblem = [&] (const juce::String& s) { problem = s; };
        auto& transport = edit->getTransport();
        transport.looping = false;
        transport.ensureContextAllocated (true);
        recordfromtest::settle (*edit);
        auto slotOf = [&] (int s) { return la::slot (*dest, s)->itemID; };
        auto clipOf = [&] (int s) { return la::slot (*dest, s)->getClip(); };
        auto arm = [&] (bool on) { for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest)) { in->owner.setMonitorMode (te::InputDevice::MonitorMode::off); in->setRecordingEnabled (dest->itemID, on); } recordfromtest::settle (*edit); };
        const auto refused = recorder.record (*dest, 0);
        check (refused.failed() && refused.getErrorMessage().contains ("Arm"), "Record into a slot: refused on a track that is not armed, and it says why");
        arm (true);

        Card card (*edit);
        transport.setPosition (te::TimePosition());
        transport.play (false);
        pumpFor (50);
        card.runTo (1.3);
        // the session's own time and the time that passed are the same here: it began at 0 (what differs is told by `zero`)
        auto zeroNow = [&] { auto sp = edit->getTransport().getCurrentPlaybackContext()->getSyncPoint(); return sp->monotonicBeat.v.inBeats() * 0.5 - sp->time.inSeconds(); };
        const double zero = zeroNow();
        const auto went = recorder.record (*dest, 0);
        const bool waits = recorder.stateOf (slotOf (0)) == la::SlotRecorder::State::waiting;
        card.runTo (zero + 3.0);
        const bool records = recorder.stateOf (slotOf (0)) == la::SlotRecorder::State::recording && clipOf (0) == nullptr;
        card.runTo (zero + 5.1);
        recorder.stop (slotOf (0));
        const bool ends = recorder.stateOf (slotOf (0)) == la::SlotRecorder::State::ending;
        card.runTo (zero + 6.2);
        pumpFor (200);
        const bool done = recorder.stateOf (slotOf (0)) == la::SlotRecorder::State::none && la::slotState (*dest, 0) == 3;
        card.runTo (zero + 14.3);
        auto* clip = dynamic_cast<te::WaveAudioClip*> (clipOf (0));
        const auto o = card.against (zero + 6.0, 8.0, 4.0, [] (juce::int64 i) { return tune (96000 + i % 192000); });
        check (went.wasOk() && waits && records && ends && done && problem.isEmpty() && clip != nullptr && std::abs (clip->getPosition().getLength().inSeconds() - 4.0) < 1e-6,
               "Record into a slot: asked for at 1.3 s it begins at bar 2, asked to stop at 5.1 s it ends at bar 4: two bars, in the slot, playing" + (went.failed() ? " (" + went.getErrorMessage() + ")" : juce::String()) + (problem.isNotEmpty() ? " (" + problem + ")" : juce::String()));
        check (o.wrong == 0 && o.missing == 0, "Record into a slot: heard again from the very sample it ended on, twice round, each sample the one that was played (" + told (o, 8.0) + ")");
        const bool whole = clip != nullptr && ! clip->getSourceFileReference().getFile().getFileName().startsWith ("slot") && std::abs (te::AudioFile (engine, clip->getSourceFileReference().getFile()).getLength() - 4.0) < 0.02;
        check (whole, "Record into a slot: the clip plays the recording itself, in the session's audio folder (" + (clip != nullptr ? clip->getSourceFileReference().getFile().getFileName() : juce::String ("no clip")) + ")");

        // one bar, by itself; pressed twice in the same bar
        const double from = card.now();
        recorder.record (*dest, 1, 1.0);
        for (int i = 0; i < 2000 && recorder.isBusy(); ++i) pumpFor (5);
        card.runTo (card.now() + 2.5);
        auto* one = clipOf (1);
        const double bar = std::ceil ((from - zero) / 2.0) * 2.0;                 // the session's time of the bar it began on
        const auto o2 = card.against (zero + bar + 2.0, 2.0, 2.0, [&] (juce::int64 i) { return tune (std::llround (bar * rate) + i); });
        check (one != nullptr && std::abs (one->getPosition().getLength().inSeconds() - 2.0) < 1e-6 && o2.wrong == 0 && o2.missing == 0 && la::slotState (*dest, 0) == 1,
               "Record into a slot for one bar: it ends by itself and goes round; the clip that played there before made way (" + told (o2, 2.0) + ")");

        // called off before it began
        const auto filesBefore = dir.findChildFiles (juce::File::findFiles, true, "*.wav").size();
        for (int i = 0; i < 400 && std::fmod (card.now() - zero, 2.0) > 1.0; ++i) pumpFor (5);
        recorder.record (*dest, 2);
        pumpFor (60);
        recorder.stop (slotOf (2));
        pumpFor (300);
        check (! recorder.isBusy() && clipOf (2) == nullptr && dir.findChildFiles (juce::File::findFiles, true, "*.wav").size() == filesBefore, "Record into a slot: stopped before it began, nothing is left of it, no file either");

        // Undo and Redo; the session kept
        auto& um = edit->getUndoManager();
        um.undo();
        const bool undone = clipOf (1) == nullptr && clipOf (0) != nullptr;
        um.redo();
        auto* redone = dynamic_cast<te::WaveAudioClip*> (clipOf (1));
        check (undone && redone != nullptr && redone->getSourceFileReference().getFile().existsAsFile() && ! redone->getSourceFileReference().getFile().getFileName().startsWith ("slot"),
               "Record into a slot: one Undo takes the clip away" + juce::String (undone ? "" : " (NO)") + ", Redo brings it back with its whole recording ("
               + (redone != nullptr ? redone->getSourceFileReference().getFile().getFileName() : juce::String ("no clip")) + ")");
        transport.stop (false, false);
        pumpFor (100);
        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto back = te::loadEditFromFile (engine, edit->editFileRetriever(), te::Edit::forExamining);
            auto* c = dynamic_cast<te::WaveAudioClip*> (la::slot (*te::getAudioTracks (*back)[1], 0)->getClip());
            check (c != nullptr && c->getSourceFileReference().getFile().existsAsFile() && c->isLooping(), "Record into a slot: saved with the session and opened again");
        }

        // from a standstill, at 20 s: it begins as the session does; Stop in the middle keeps what there is
        transport.setPosition (sec (20.0));
        pumpFor (50);
        const auto still = recorder.record (*dest, 3);
        pumpFor (100);
        const double zero2 = zeroNow();
        card.runTo (zero2 + 23.4);
        recorder.stop (slotOf (3));
        card.runTo (zero2 + 27.0);
        const auto o3 = card.against (zero2 + 24.0, 2.8, 4.0, [] (juce::int64 i) { return tune (20 * 48000 + i); });
        check (still.wasOk() && clipOf (3) != nullptr && o3.wrong == 0 && o3.missing == 0, "Record into a slot from a standstill at 20 s: it begins as the session does (" + told (o3, 2.8) + ")");
        recorder.record (*dest, 4);
        for (int i = 0; i < 1000 && recorder.stateOf (slotOf (4)) != la::SlotRecorder::State::recording; ++i) pumpFor (5);
        pumpFor (700);
        transport.stop (false, false);
        pumpFor (200);
        const double keptFor = clipOf (4) != nullptr ? clipOf (4)->getPosition().getLength().inSeconds() : 0.0;
        check (keptFor > 0.5 && keptFor < 1.2 && ! recorder.isBusy(), "Record into a slot: the session stopped in the middle of it, what there is is kept (" + juce::String (keptFor, 3) + " s)");

        // round the session's loop: from 0 to 8 s; recorded from 6 s to 8 and on from 0 to 2
        transport.setLoopRange ({ sec (0.0), sec (8.0) });
        transport.looping = true;
        transport.setPosition (sec (3.0));
        recordfromtest::settle (*edit);
        transport.play (false);
        pumpFor (80);
        const double zero3 = zeroNow();
        card.runTo (zero3 + 4.5);
        const auto looped = recorder.record (*dest, 5);
        card.runTo (zero3 + 8.5);
        recorder.stop (slotOf (5));
        card.runTo (zero3 + 14.5);
        auto want = [] (juce::int64 i) { const auto k = i % 192000; return tune ((6 * 48000 + k) % (8 * 48000)); };
        const auto o4 = card.against (zero3 + 10.0, 4.4, 4.0, want);
        check (looped.wasOk() && clipOf (5) != nullptr && o4.wrong <= 480 && o4.missing == 0, "Record into a slot across the end of the session's loop: 6 to 8 s and on from the loop's start (" + told (o4, 4.4) + "; the engine's own fade where the session's loop comes round is allowed for)");
        transport.stop (false, false);
        transport.looping = false;
        pumpFor (100);
        arm (false);
    }

    /** Notes: a track that plays a MIDI clip, recorded into another's slot. */
    inline void noteTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = session (engine, dir, "slot-notes", 2);
        auto tr = te::getAudioTracks (*edit);
        auto* source = tr[0]; auto* dest = tr[1];
        auto m = source->insertMIDIClip ("Notes", { sec (0), sec (40) }, nullptr);
        // on every half beat a note, a semitone up each time, half a beat long but for a little
        for (int i = 0; i < 80; ++i) m->getSequence().addNote (36 + i % 80, te::BeatPosition::fromBeats (i * 0.5), te::BeatDuration::fromBeats (0.4), 100, 0, nullptr);
        edit->getTransport().ensureContextAllocated (true);
        recordfromtest::settle (*edit);
        (void) te::assignTrackAsInput (*dest, *source, te::InputDevice::trackMidiDevice);
        la::ensureGrid (*edit, 3);
        la::SlotRecorder recorder (*edit);
        for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest)) in->setRecordingEnabled (dest->itemID, true);
        recordfromtest::settle (*edit);
        auto& transport = edit->getTransport();
        Card card (*edit);
        transport.setPosition (te::TimePosition());
        transport.play (false);
        pumpFor (50);
        card.runTo (1.2);
        const auto r = recorder.record (*dest, 0);
        card.runTo (3.2);
        recorder.stop (la::slot (*dest, 0)->itemID);
        card.runTo (3.85);
        auto* early = dynamic_cast<te::MidiClip*> (la::slot (*dest, 0)->getClip());
        const int before = early != nullptr ? early->getSequence().getNumNotes() : 0;
        card.runTo (4.6);
        auto* c = dynamic_cast<te::MidiClip*> (la::slot (*dest, 0)->getClip());
        double worst = 0.0;
        juce::StringArray notes;
        if (c != nullptr)
            for (auto* n : c->getSequence().getNotes())
            {
                notes.add (juce::String (n->getNoteNumber()) + " at " + juce::String (n->getStartBeat().inBeats(), 3));
                worst = std::max (worst, std::abs (n->getStartBeat().inBeats() - (n->getNoteNumber() - 44) * 0.5));
            }
        check (r.wasOk() && c != nullptr && c == early && before >= 5 && notes.size() == 8 && worst < 0.03 && la::slotState (*dest, 0) == 3 && std::abs (c->getLoopLengthBeats().inBeats() - 4.0) < 1e-6,
               "Record notes into a slot: the clip is there and playing before the bar is over (" + juce::String (before) + " notes), and has them all after it, on their beats: " + notes.joinIntoString (", ") + (r.failed() ? " (" + r.getErrorMessage() + ")" : juce::String()));

        // nothing played: an empty clip that goes round
        source->setMute (true);
        m->removeFromParent();
        recordfromtest::settle (*edit);
        (void) recorder.record (*dest, 1, 1.0);
        for (int i = 0; i < 2000 && recorder.isBusy(); ++i) pumpFor (5);
        pumpFor (200);
        auto* empty = dynamic_cast<te::MidiClip*> (la::slot (*dest, 1)->getClip());
        check (empty != nullptr && empty->getSequence().getNumNotes() == 0 && ! recorder.isBusy(), "Record notes into a slot: with none played, an empty clip of its length is there to be written in");
        transport.stop (false, false);
    }

    //==============================================================================
    inline void padTests()
    {
        namespace pd = tonkori::pads;
        auto note = [] (int n, int v = 100, int ch = 1) { return v > 0 ? juce::MidiMessage::noteOn (ch, n, (juce::uint8) v) : juce::MidiMessage::noteOff (ch, n); };
        pd::LaunchPads p;
        std::vector<juce::String> did;
        p.onPad = [&] (int c, int r) { did.push_back ("pad " + juce::String (c) + "." + juce::String (r)); };
        p.onScene = [&] (int s) { did.push_back ("scene " + juce::String (s)); };
        p.onStopAll = [&] { did.push_back ("stop"); };
        auto press = [&] (const juce::String& in, const juce::MidiMessage& on) { const bool t = pd::LaunchPads::take (in, on); p.now(); return t; };

        // rows of 8 going down by 16, by 10 and by 8 up from the bottom, and 4 by 4 from the bottom left
        struct Device { const char* what; int first, right, below, columns, rows, last; };
        const Device devices[] = { { "eight by eight, 16 to a row", 0, 1, 16, 8, 8, 119 }, { "eight by eight, 10 to a row, from the bottom", 81, 82, 71, 8, 8, 18 },
                                   { "eight by eight, 8 to a row, from the bottom", 56, 57, 48, 8, 8, 7 }, { "four by four, from the bottom", 48, 49, 44, 4, 4, 39 } };
        bool all = true;
        juce::StringArray grids;
        for (auto& d : devices)
        {
            p.learn();
            for (int n : { d.first, d.right, d.below }) { press ("Pads", note (n)); press ("Pads", note (n, 0)); }
            p.endLearning();
            const auto& l = p.getLayout();
            did.clear();
            press ("Pads", note (d.last));
            const bool ok = l.columns == d.columns && l.rows == d.rows && p.isOn() && did.size() == 1 && did[0] == "pad " + juce::String (d.columns - 1) + "." + juce::String (d.rows - 1);
            all = all && ok;
            grids.add (juce::String (d.what) + ": " + juce::String (l.columns) + " by " + juce::String (l.rows) + (ok ? "" : " (WRONG)"));
        }
        check (all, "Pads: a grid is known from three presses (" + grids.joinIntoString ("; ") + ")");

        // the same pad twice waits for another; three that are no grid are said to be none
        p.learn();
        press ("Pads", note (36)); press ("Pads", note (36));
        const bool waits = p.getStep() == pd::LaunchPads::Step::toTheRight;
        press ("Pads", note (37)); press ("Other", note (38, 100, 2));
        check (waits && p.getStep() == pd::LaunchPads::Step::topLeft && p.problem.isNotEmpty(), "Pads: the same pad twice is waited out, and three that make no grid are refused with the reason");
        p.endLearning();

        // scenes and Stop All, one of them a controller; what is taken and what is let by
        p.learn();
        for (int n : { 81, 82, 71 }) press ("Pads", note (n));
        press ("Pads", juce::MidiMessage::controllerEvent (1, 89, 127)); press ("Pads", juce::MidiMessage::controllerEvent (1, 79, 127)); press ("Pads", juce::MidiMessage::controllerEvent (1, 95, 127));
        const bool finished = p.getStep() == pd::LaunchPads::Step::none;
        did.clear();
        const bool taken = press ("Pads", note (72)) && press ("Pads", note (72, 0)) && press ("Pads", juce::MidiMessage::controllerEvent (1, 69, 127)) && press ("Pads", juce::MidiMessage::controllerEvent (1, 69, 0))
                           && press ("Pads", juce::MidiMessage::controllerEvent (1, 95, 127));
        const bool letBy = ! press ("Keys", note (72)) && ! press ("Pads", note (72, 100, 2)) && ! press ("Pads", juce::MidiMessage::controllerEvent (1, 1, 64)) && ! press ("Pads", juce::MidiMessage::pitchWheel (1, 9000)) && ! press ("Pads", note (90));
        check (finished && taken && letBy && did == std::vector<juce::String> { "pad 1.1", "scene 2", "stop" }, "Pads: scene buttons and Stop All learnt too; a pad's press and release are taken, another key's, input's and channel's go on to the tracks");
        p.setOn (false);
        check (! press ("Pads", note (72)), "Pads: off, they are notes again");
        p.setOn (true);

        // kept as text
        const auto l = p.getLayout();
        const auto m = pd::Layout::fromText (l.toText());
        check (m.input == l.input && m.first == l.first && m.right == l.right && m.down == l.down && m.columns == l.columns && m.rows == l.rows && m.scene == l.scene && m.nextScene == l.nextScene && m.stopAll == l.stopAll && m.lights == l.lights,
               "Pads: what was learnt is kept and read back");

        // lights: all once, then only what changed; the two sets of colours
        auto shown = [] (int c, int r) { return c == 0 && r == 0 ? pd::Shown::playing : c == 1 && r == 0 ? pd::Shown::recording : pd::Shown::empty; };
        const auto first = p.lightsFor (shown, true);
        const auto second = p.lightsFor (shown, true);
        const auto third = p.lightsFor ([] (int, int) { return pd::Shown::empty; }, true);
        check (first.size() == 64 && first[0].getNoteNumber() == 81 && first[0].getVelocity() == 21 && first[1].getVelocity() == 5 && second.empty() && third.size() == 2 && third[0].getVelocity() == 0
               && pd::velocityFor (pd::Lights::three, pd::Shown::playing, true) == 1 && pd::velocityFor (pd::Lights::three, pd::Shown::waiting, false) == 0,
               "Pads: the lights are sent once, and after that only those that change (" + juce::String ((int) first.size()) + ", " + juce::String ((int) second.size()) + ", " + juce::String ((int) third.size()) + ")");
    }

    /** A press as the app answers it. */
    inline void pressTests (te::Engine& engine, const juce::File& dir)
    {
        namespace pd = tonkori::pads;
        auto edit = session (engine, dir, "pads", 3);
        auto tr = te::getAudioTracks (*edit);
        auto a = tr[1]->insertWaveClip ("A", level (dir, 0.5f, 2.0), { { sec (100), sec (102) }, {} }, false);
        la::ensureGrid (*edit, 4);
        la::putInSlot (*a, *tr[1], 2);
        la::SlotRecorder recorder (*edit);
        la::PadLauncher pads ([&] { return edit.get(); }, [&] { return &recorder; });
        std::vector<juce::MidiMessage> sent;
        pads.send = [&] (const juce::MidiMessage& m) { sent.push_back (m); };
        auto l = pd::Layout::learn ("No such device", { 0, 1, false }, { 1, 1, false }, { 16, 1, false });
        pads.pads.setLayout (*l);
        pads.pads.setOn (true);
        pads.firstTrack = 1; pads.firstScene = 1;                                   // the window has been moved: the pads show what it shows
        Card card (*edit);
        edit->getTransport().ensureContextAllocated (true);
        edit->getTransport().play (false);
        pumpFor (100);
        pads.light();
        auto lightOf = [&] (int n) { int v = -1; for (auto& m : sent) if (m.getNoteNumber() == n) v = m.getVelocity(); return v; };
        const int stopped = lightOf (16);
        pd::LaunchPads::take ("No such device", juce::MidiMessage::noteOn (1, 16, (juce::uint8) 90));       // track 2, scene 3
        pads.pads.now();
        const int state = la::slotState (*tr[1], 2);
        for (int i = 0; i < 1000 && la::slotState (*tr[1], 2) != 3; ++i) pumpFor (5);
        pads.light();
        check (stopped == 13 && state == 2 && la::slotState (*tr[1], 2) == 3 && lightOf (16) == 21, "Pads: a press launches the slot the window shows there, at the next bar; its light goes from what is stopped to what plays (" + juce::String (stopped) + ", " + juce::String (lightOf (16)) + ")");
        edit->getTransport().stop (false, false);
    }

    //==============================================================================
    inline void envelopeTests (te::Engine& engine, const juce::File& dir)
    {
        namespace ce = tonkori::clipenv;
        auto edit = session (engine, dir, "slot-envelopes", 2);
        auto tr = te::getAudioTracks (*edit);
        auto& um = edit->getUndoManager();
        auto mirror = std::make_unique<tonkori::same::Mirror> (*edit);
        // a bar of level at 40 s with an envelope on the fader: full for two beats, then a quarter
        auto a = tr[0]->insertWaveClip ("Env", level (dir, 0.5f, 2.0), { { sec (40), sec (42) }, {} }, false);
        auto vol = tr[0]->getVolumePlugin()->volParam;
        const float full = vol->getCurrentBaseValue();
        const float quarter = te::decibelsToVolumeFaderPosition (-12.0412f);
        um.beginNewTransaction ("Envelope");
        auto env = ce::envelopeFor (*a, *vol, true);
        for (auto [t, v] : std::initializer_list<std::pair<double, float>> { { 40.0, full }, { 40.999, full }, { 41.0, quarter }, { 41.999, quarter } }) ce::addPoint (*a, *env, *vol, sec (t), v);
        um.beginNewTransaction ("Put Clip in Slot");
        auto* s = la::putInSlot (*a, *tr[0], 0);
        auto* s2 = la::putInSlot (*a, *tr[1], 0);
        auto points = [&] (te::Clip* c, te::AutomatableParameter& p) { auto e = c != nullptr ? ce::envelopeFor (*c, p, false) : nullptr; return e != nullptr ? ce::curveOf (*e).getNumPoints() : 0; };
        auto vol2 = tr[1]->getVolumePlugin()->volParam;
        check (points (s, *vol) == 4 && points (s2, *vol2) == 4 && points (s2, *vol) == 0, "Envelopes in the launcher: a clip in a slot has its envelopes; on another track they move that track's fader");

        recordfromtest::settle (*edit);
        {
            Card card (*edit);
            auto& transport = edit->getTransport();
            transport.setPosition (te::TimePosition());
            transport.play (false);
            pumpFor (50);
            card.runTo (0.7);
            la::launchSlot (*tr[0], 0);
            card.runTo (6.8);
            const auto start = card.firstFrom (0.3, [] (float v) { return std::abs (v) > 1e-6f; });
            const double t0 = start.value_or (0.0);
            const float v1 = card.at (t0 + 0.5), v2 = card.at (t0 + 1.5), v3 = card.at (t0 + 2.5), v4 = card.at (t0 + 3.5);
            check (start && std::abs (v1 - 0.5f) < 0.005f && std::abs (v2 - 0.125f) < 0.005f && std::abs (v3 - 0.5f) < 0.005f && std::abs (v4 - 0.125f) < 0.005f,
                   "Envelopes in the launcher: launched, the clip moves the fader from its own start and round its own loop (" + juce::String (v1, 3) + ", " + juce::String (v2, 3) + ", " + juce::String (v3, 3) + ", " + juce::String (v4, 3) + ")");
            la::stopAll (*edit);
            card.runTo (card.now() + 2.5);
            const float after = vol->getCurrentValue();
            check (std::abs (after - full) < 1e-4f, "Envelopes in the launcher: once it has stopped the fader is where it was set (" + juce::String (after, 4) + ")");
            transport.stop (false, false);
        }

        // drawn on in the arrangement: the slots have it, and Undo takes it from both
        um.beginNewTransaction ("Envelope point");
        ce::addPoint (*a, *env, *vol, sec (40.5), quarter);
        mirror->now();
        const bool added = points (s, *vol) == 5 && points (s2, *vol2) == 5;
        um.undo();
        mirror->now();
        const bool undone = points (a.get(), *vol) == 4 && points (s, *vol) == 4 && points (s2, *vol2) == 4;
        const bool redo = um.canRedo();
        um.beginNewTransaction ("Remove envelope");
        ce::remove (*a, *env);
        mirror->now();
        check (added && undone && redo && points (s, *vol) == 0 && points (s2, *vol2) == 0, "Envelopes in the launcher: a point added, undone and an envelope removed in the arrangement are so in the slots, and Redo is still there after the Undo");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("launcher-more");
        folder.deleteRecursively();
        folder.createDirectory();
        padTests();
        pressTests (engine, folder);
        followTests (engine, folder);
        envelopeTests (engine, folder);
        recordTests (engine, folder);
        noteTests (engine, folder);
    }
}

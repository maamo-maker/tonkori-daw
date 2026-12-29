// Included by EngineSelfTest.cpp. Build 61, music tools (lane C), self-test groups 110 to 112. Written before the code.
// Done when (the Build 50 prompt): a launched scene starts on the next bar; a score edit changes the MIDI clip and
// prints to PDF. 110: the clip launcher, played through the engine's hosted device, the start found in the audio to the
// sample. 111: the Sketch window's ideas (MIDI and audio loops kept with the session). 112: score editing (note entry,
// note values, staff steps in the key) and printing the score to PDF.

#include "music/Launcher.h"
#include "music/Sketch.h"
#include "music/ScoreEdit.h"
#include "music/ScorePdf.h"

namespace musictoolstest
{
    namespace la = tonkori::launcher;
    namespace sk = tonkori::sketch;
    namespace se = tonkori::scoreedit;
    namespace sp = tonkori::scorepdf;
    namespace sc = tonkori::score;

    inline juce::File dc (const juce::File& dir, const juce::String& name, float level, double seconds, double rate)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), level, b.getNumSamples());
        const auto f = dir.getChildFile (name + ".wav");
        writeWav (f, b, rate, 32);
        return f;
    }

    inline void pumpFor (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** Plays the edit through the engine's hosted device on an audio thread of its own (as a sound card would), keeping
        the left output and the session time each block started at, while the message thread stays free to launch. */
    struct Player
    {
        te::Edit& edit;
        double rate;
        int block;
        std::mutex lock;
        std::vector<float> out;
        std::vector<double> blockStart;       // session seconds at each block's first sample
        std::atomic<bool> stopping { false }, held { false };       // held: no block is played, as with a large buffer or a busy Mac
        std::thread audio;

        Player (te::Edit& e, double r, int b) : edit (e), rate (r), block (b)
        {
            auto& hosted = edit.engine.getDeviceManager().getHostedAudioDeviceInterface();
            hosted.prepareToPlay (rate, block);
            pumpFor (50);
            audio = std::thread ([this, &hosted]
            {
                juce::AudioBuffer<float> buf (2, block);
                juce::MidiBuffer midi;
                while (! stopping.load())
                {
                    if (held.load()) { std::this_thread::sleep_for (std::chrono::milliseconds (1)); continue; }
                    const double before = now();
                    buf.clear();
                    hosted.processBlock (buf, midi);
                    {
                        const std::lock_guard<std::mutex> g (lock);
                        blockStart.push_back (before);
                        for (int i = 0; i < block; ++i) out.push_back (buf.getSample (0, i));
                    }
                    std::this_thread::sleep_for (std::chrono::microseconds ((int) (block / rate * 1.0e6 * 0.5)));
                }
            });
        }

        ~Player() { stopping = true; if (audio.joinable()) audio.join(); }

        /** The session time of the next sample the engine plays: its sync point, set at the end of each block. */
        double now() const
        {
            if (auto* epc = edit.getTransport().getCurrentPlaybackContext())
                if (auto sp = epc->getSyncPoint()) return sp->time.inSeconds();
            return 0.0;
        }

        /** Lets the audio play on until the session reaches `seconds` (30 s of waiting at most). */
        void runTo (double seconds)
        {
            for (int i = 0; i < 6000 && now() < seconds; ++i) pumpFor (5);
        }

        /** A block the engine played: its playhead moved on by exactly one block (the hosted device hands back a silent
            block, without playing, while the session's graph is rebuilt). */
        bool played (size_t k) const
        {
            return k + 1 < blockStart.size() && std::abs ((blockStart[k + 1] - blockStart[k]) * rate - block) < 0.5;
        }

        /** The session time of the first played sample from `fromSeconds` on where `pred` holds. */
        std::optional<double> firstWhere (double fromSeconds, std::function<bool (float)> pred)
        {
            const std::lock_guard<std::mutex> g (lock);
            for (size_t k = 0; k < blockStart.size(); ++k)
                if (played (k))
                    for (int i = 0; i < block; ++i)
                    {
                        const double t = blockStart[k] + (double) i / rate;
                        if (t + 0.5 / rate < fromSeconds) continue;
                        if (pred (out[k * (size_t) block + (size_t) i])) return t;
                    }
            return {};
        }

        /** Whether a played block holds session time t. (While the session is built again the device hands back a silent block
            that is part of no session time; what was played before and after it is what counts.) */
        bool holds (double t)
        {
            const std::lock_guard<std::mutex> g (lock);
            for (size_t k = 0; k < blockStart.size(); ++k)
                if (played (k) && t >= blockStart[k] - 0.5 / rate && t < blockStart[k] + (block - 0.5) / rate) return true;
            return false;
        }

        /** The level played at session time t (0 when no played block holds it). */
        float valueAt (double t)
        {
            const std::lock_guard<std::mutex> g (lock);
            for (size_t k = 0; k < blockStart.size(); ++k)
                if (played (k) && t >= blockStart[k] - 0.5 / rate && t < blockStart[k] + (block - 0.5) / rate)
                    return out[k * (size_t) block + (size_t) juce::jlimit (0, block - 1, juce::roundToInt ((t - blockStart[k]) * rate))];
            return 0.0f;
        }

        float last()
        {
            const std::lock_guard<std::mutex> g (lock);
            return out.empty() ? 0.0f : out.back();
        }
    };

    //==============================================================================
    // 110: the clip launcher
    inline void launcherTests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 96000.0;           // the self-test's hosted device
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("launcher.tracktionedit"));
        edit->tempoSequence.getTempo (0)->setBpm (120.0);            // a bar of 4/4 is 2 s
        edit->ensureNumberOfAudioTracks (2);
        auto tr = te::getAudioTracks (*edit);
        tr[0]->setName ("Keys"); tr[1]->setName ("Bass");
        auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        auto a1 = tr[0]->insertWaveClip ("A1", dc (dir, "a1", 0.5f, 4.0, rate), { { sec (40), sec (44) }, {} }, false);
        auto b1 = tr[1]->insertWaveClip ("B1", dc (dir, "b1", 0.25f, 4.0, rate), { { sec (40), sec (44) }, {} }, false);
        auto a2 = tr[0]->insertWaveClip ("A2", dc (dir, "a2", 0.125f, 4.0, rate), { { sec (48), sec (52) }, {} }, false);

        la::ensureGrid (*edit, 2);
        const bool grid = la::numScenes (*edit) == 2 && tr[0]->getClipSlotList().getClipSlots().size() == 2 && tr[1]->getClipSlotList().getClipSlots().size() == 2;
        auto* s1 = la::putInSlot (*a1, *tr[0], 0);
        auto* s2 = la::putInSlot (*b1, *tr[1], 0);
        auto* s3 = la::putInSlot (*a2, *tr[0], 1);
        const bool copied = s1 != nullptr && s2 != nullptr && s3 != nullptr && s1->isLooping() && la::slot (*tr[0], 0)->getClip() == s1
                            && std::abs (s1->getPosition().getLength().inSeconds() - 4.0) < 1e-9;
        for (auto* c : { a1.get(), b1.get(), a2.get() }) c->removeFromParent();      // the arrangement stays silent
        check (grid && copied, "Clip launcher: two scenes with a slot per track; arrangement clips copied into slots, looping over their length");

        // play, launch scene 1 half way through bar 2: it starts at bar 3 (4.0 s), to the sample
        la::setQuantisation (*edit, te::LaunchQType::bar);
        Player p (*edit, rate, 512);                 // the device first: preparing it later would stop the transport
        auto& transport = edit->getTransport();
        transport.ensureContextAllocated();
        transport.setPosition (te::TimePosition());
        transport.play (false);
        pumpFor (50);
        p.runTo (2.75);
        const auto next = la::nextLaunchBeat (*edit);
        const int launched = la::launchScene (*edit, 0);
        const bool queued = s1->getLaunchHandle()->getQueuedStatus() == te::LaunchHandle::QueueState::playQueued
                            && s2->getLaunchHandle()->getQueuedStatus() == te::LaunchHandle::QueueState::playQueued;
        p.runTo (5.0);
        // launches and stops fade in and out over a few milliseconds, from the quantised point on: a start is the first
        // sound after silence, a change or a stop the first sample that leaves the level held before it
        const auto start = p.firstWhere (2.75, [] (float v) { return std::abs (v) > 1e-6f; });
        const float both = p.valueAt (4.5);
        const bool playing = s1->getLaunchHandle()->getPlayingStatus() == te::LaunchHandle::PlayState::playing && both > 0.7f && both < 0.8f;
        const double tol = 1.5 / rate;
        check (launched == 2 && queued && next.has_value() && std::abs (next->inBeats() - 8.0) < 1e-9 && start.has_value()
               && std::abs (*start - 4.0) < tol && playing,
               "A launched scene starts on the next bar: launched at 2.75 s (bar 2, beat 2.5), queued for beat 8, both clips heard together from "
               + (start ? juce::String (*start, 6) : juce::String ("never")) + " s, the next bar at 4.000000 s, to the sample at 96 kHz");

        // scene 2: the Keys slot changes clip and the Bass track, empty in that scene, stops, both at the next bar (6.0 s)
        la::launchScene (*edit, 1);
        p.runTo (7.0);
        const auto change = p.firstWhere (5.0, [both] (float v) { return std::abs (v - both) > 1e-3f; });
        const float keysOnly = p.valueAt (6.5);
        check (change.has_value() && std::abs (*change - 6.0) < tol && keysOnly > 0.1f && keysOnly < 0.15f,
               "Launching the second scene at 5.0 s: Keys changes clip and Bass (empty in that scene) stops, both at the next bar, 6.0 s ("
               + (change ? juce::String (*change, 6) : juce::String ("never")) + " s), the Keys clip alone after it");

        // stop all at the next bar; a quarter-note quantisation starts the next launch on the next beat
        la::stopAll (*edit);
        p.runTo (8.25);
        const auto stopped = p.firstWhere (7.0, [keysOnly] (float v) { return std::abs (v - keysOnly) > 1e-3f; });
        const bool silent = std::abs (p.valueAt (8.2)) < 1e-6f;
        la::setQuantisation (*edit, te::LaunchQType::quarter);
        la::launchScene (*edit, 0);
        p.runTo (9.0);
        const auto again = p.firstWhere (8.25, [] (float v) { return std::abs (v) > 1e-6f; });
        check (stopped.has_value() && std::abs (*stopped - 8.0) < tol && silent && again.has_value() && std::abs (*again - 8.5) < tol,
               "Stop All stops at the next bar (" + (stopped ? juce::String (*stopped, 6) : juce::String ("never")) + " s), and with quarter-note "
               "quantisation a launch at 8.25 s starts on the next beat (" + (again ? juce::String (*again, 6) : juce::String ("never")) + " s)");

        // Back to Arrangement: the slots stop at once and the tracks play their arrangement again
        auto arr = tr[0]->insertWaveClip ("Arrangement", dc (dir, "arr", 0.0625f, 30.0, rate), { { sec (0), sec (30) }, {} }, false);
        p.runTo (9.5);
        const float slotsLevel = p.valueAt (9.45);
        la::backToArrangement (*edit);
        p.runTo (10.2);
        pumpFor (300);                                           // the engine's own switching timer has run
        const float arrLevel = p.valueAt (10.1);
        const bool switched = ! la::playingSlots (*tr[0]) && ! la::playingSlots (*tr[1]) && la::slotState (*tr[0], 0) == 1 && la::slotState (*tr[1], 0) == 1;
        check (arr != nullptr && slotsLevel > 0.7f && switched && arrLevel > 0.055f && arrLevel < 0.07f,
               "Back to Arrangement: the slot clips stop and the tracks play their arrangement again (level " + juce::String (slotsLevel, 3)
               + " from the slots, then " + juce::String (arrLevel, 4) + " from the arrangement clip" + (switched ? "" : ", but a track still plays its slots")
               + (p.holds (10.1) ? "" : ", and nothing was played at that moment") + ")");

        // The same with no block played for a third of a second after it (a large buffer, a long rebuild, a busy Mac). The engine
        // looks ten times a second whether a slot plays: it saw the clips still waiting for their stop, and gave the track back to
        // its slots, which then stopped. The track stayed silent (seen once on the build Mac, 29 December)
        la::launchScene (*edit, 0);
        for (int i = 0; i < 400 && la::slotState (*tr[0], 0) != 3; ++i) pumpFor (5);
        const bool playingAgain = la::slotState (*tr[0], 0) == 3 && la::playingSlots (*tr[0]);
        p.held = true;
        pumpFor (30);
        la::backToArrangement (*edit);
        pumpFor (350);
        p.held = false;
        const double from = p.now();
        p.runTo (from + 0.6);
        pumpFor (250);
        const float lateLevel = p.valueAt (from + 0.5);
        const bool bothBack = ! la::playingSlots (*tr[0]) && ! la::playingSlots (*tr[1]);
        check (playingAgain && bothBack && lateLevel > 0.055f && lateLevel < 0.07f,
               "Back to Arrangement while no audio is played for a third of a second: both tracks play their arrangement afterwards (level "
               + juce::String (lateLevel, 4) + (bothBack ? "" : ", a track went back to its slots") + ")");

        // and a clip launched straight after Back to Arrangement plays: the request that is still waiting doesn't cancel it
        la::launchScene (*edit, 0);
        for (int i = 0; i < 400 && la::slotState (*tr[0], 0) != 3; ++i) pumpFor (5);
        la::backToArrangement (*edit);
        const int relaunched = la::launchScene (*edit, 0);
        const double again2 = p.now();
        p.runTo (again2 + 1.2);
        pumpFor (150);
        const float relaunchLevel = p.valueAt (again2 + 1.1);
        check (relaunched == 2 && relaunchLevel > 0.7f && la::playingSlots (*tr[0]) && la::slotState (*tr[0], 0) == 3,
               "A scene launched straight after Back to Arrangement plays (level " + juce::String (relaunchLevel, 3) + ")");
        la::backToArrangement (*edit);
        pumpFor (250);
        transport.stop (false, false);

        // the launcher is part of the session
        te::EditFileOperations (*edit).save (true, true, false);
        const auto file = edit->editFileRetriever();
        auto back = te::loadEditFromFile (engine, file, te::Edit::forExamining);
        auto bt = te::getAudioTracks (*back);
        const bool kept = back != nullptr && la::numScenes (*back) == 2 && bt.size() == 2 && la::slot (*bt[0], 1) != nullptr
                          && la::slot (*bt[0], 1)->getClip() != nullptr && la::slot (*bt[1], 1)->getClip() == nullptr;
        check (kept, "The launcher's scenes and slot clips are saved with the session and come back");
    }

    //==============================================================================
    // 110, second part: one clip in two places (SameClip.h). Written before the code it tests was finished: the launcher held copies.
    inline juce::String contentOf (te::Clip& c)
    {
        // everything the two places share, as text
        juce::StringArray lines;
        for (int i = 0; i < c.state.getNumProperties(); ++i)
            if (const auto p = c.state.getPropertyName (i); tonkori::same::isContentProperty (p)) lines.add (p.toString() + "=" + c.state[p].toString());
        lines.sort (false);
        juce::StringArray parts;
        for (auto child : c.state) if (tonkori::same::isContentChild (child) && (child.getNumChildren() > 0 || child.getNumProperties() > 0)) parts.add (child.toXmlString());
        parts.sort (false);
        return lines.joinIntoString ("\n") + parts.joinIntoString ("\n");
    }

    inline void sameClipTests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 96000.0;
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("same clip.tracktionedit"));
        edit->tempoSequence.getTempo (0)->setBpm (120.0);
        edit->ensureNumberOfAudioTracks (2);
        auto tr = te::getAudioTracks (*edit);
        auto& um = edit->getUndoManager();
        auto mirror = std::make_unique<tonkori::same::Mirror> (*edit);
        auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        auto beat = [] (double b) { return te::BeatPosition::fromBeats (b); };
        auto beats = [] (double b) { return te::BeatDuration::fromBeats (b); };

        // a clip of two bars at bar 5, that begins a bar into its content: 8 notes from beat 0 to 8, those at 4 to 8 heard (and up to 12)
        auto a = tr[0]->insertMIDIClip ("Riff", { sec (8), sec (12) }, nullptr);
        a->setOffset (te::TimeDuration::fromSeconds (2.0));
        for (int i = 0; i < 12; ++i) a->getSequence().addNote (60 + i, beat (i), beats (0.5), 100, 0, nullptr);
        a->state.setProperty ("tkKey", 2, nullptr);
        um.beginNewTransaction ("Put Clip in Slot");
        auto* s = dynamic_cast<te::MidiClip*> (la::putInSlot (*a, *tr[1], 0));
        const auto window = s != nullptr ? tonkori::midi::loopOf (*s) : std::nullopt;
        check (s != nullptr && s->getSequence().getNumNotes() == 12 && contentOf (*a) == contentOf (*s) && window && std::abs (window->getStart() - 4.0) < 1e-9
               && std::abs (window->getLength() - 8.0) < 1e-9 && tonkori::same::others (*a).size() == 1 && tonkori::same::others (*a)[0] == s && tonkori::same::others (*s)[0] == a.get(),
               "A clip put in a slot is the same clip: all 12 of its notes and its key, of which the slot repeats the 8 beats the arrangement plays (from "
               + juce::String (window ? window->getStart() : -1.0, 2) + ")");
        if (s == nullptr) return;

        // what is done in one place is done in the other
        auto oneContent = [&] { return contentOf (*a) == contentOf (*s); };
        auto noteAt = [] (te::MidiClip& c, int i) { return c.getSequence().getNote (i); };
        auto step = [&] (const juce::String& name, std::function<void()> change)
        {
            const auto before = contentOf (*a);
            um.beginNewTransaction (name);
            change();
            const auto after = contentOf (*a);
            const bool did = oneContent() && after != before;
            um.undo();
            const bool undone = oneContent() && contentOf (*a) == before;
            um.redo();
            const bool redone = oneContent() && contentOf (*a) == after;
            if (! (did && undone && redone)) std::cout << "    " << name << ": done " << did << ", undone " << undone << ", redone " << redone << std::endl;
            return did && undone && redone;
        };
        bool all = true;
        all = step ("a note added in the arrangement", [&] { a->getSequence().addNote (90, beat (6.25), beats (0.25), 80, 0, &um); }) && all;
        all = step ("a note added in the slot", [&] { s->getSequence().addNote (91, beat (7.25), beats (0.25), 81, 0, &um); }) && all;
        all = step ("a note moved in the slot", [&] { noteAt (*s, 5)->setStartAndLength (beat (5.5), beats (1.0), &um); }) && all;
        all = step ("a velocity in the arrangement", [&] { noteAt (*a, 6)->setVelocity (33, &um); }) && all;
        all = step ("a note taken away in the slot", [&] { s->getSequence().removeNote (*noteAt (*s, 0), &um); }) && all;
        all = step ("every note moved up in the arrangement", [&] { for (auto* n : a->getSequence().getNotes()) n->setNoteNumber (n->getNoteNumber() + 1, &um); }) && all;
        all = step ("a controller in the slot", [&] { s->getSequence().addControllerEvent (beat (4.0), te::MidiControllerEvent::pitchWheelType, 9000, &um); }) && all;
        all = step ("the name in the arrangement", [&] { a->state.setProperty (te::IDs::name, "Hook", &um); }) && all;
        all = step ("the key in the slot", [&] { s->state.setProperty ("tkKey", 7, &um); }) && all;
        all = step ("the scale taken off again", [&] { a->state.setProperty ("tkScale", 3, &um); }) && all;
        all = step ("every note taken away", [&] { a->getSequence().clear (&um); }) && all;
        um.undo();
        check (all && oneContent() && a->getSequence().getNumNotes() == 13, "Eleven kinds of edit, in either place, are in both at once, and Undo and Redo take them back and forth in both");

        // the engine's own objects follow, not only the session's text
        std::vector<int> pa, ps;
        for (auto* n : a->getSequence().getNotes()) pa.push_back (n->getNoteNumber());
        for (auto* n : s->getSequence().getNotes()) ps.push_back (n->getNoteNumber());
        check (pa == ps && pa.size() == 13 && s->getName() == "Hook", "Both clips hold the same notes, as they are played");

        // the place is its own
        a->setEnd (sec (10), true);
        tonkori::midi::setLoop (*s, { 4.0, 6.0 });
        const bool own = std::abs (a->getPosition().getLength().inSeconds() - 2.0) < 1e-9 && ! a->isLooping() && std::abs (tonkori::midi::loopOf (*s)->getLength() - 2.0) < 1e-9
                         && std::abs (s->getPosition().getStart().inSeconds()) < 1e-9;
        a->setMuted (true);
        check (own && ! s->isMuted(), "Where it lies, how long, its loop and its mute are each place's own");
        a->setMuted (false);

        // a split, a copy and a copied track are clips of their own; the first keeps the slot
        a->setEnd (sec (12), true);
        um.beginNewTransaction ("Split");
        auto* right = dynamic_cast<te::MidiClip*> (te::split (*a, sec (10)));
        const auto held = contentOf (*s);
        if (right != nullptr) right->getSequence().addNote (20, beat (0), beats (1), 100, 0, &um);
        const bool splitOwn = right != nullptr && ! tonkori::same::isShared (*right) && contentOf (*s) == held && oneContent();
        if (right != nullptr) { a->getSequence().addNote (21, beat (0), beats (1), 100, 0, &um); }
        const bool leftKeeps = oneContent() && contentOf (*s) != held;
        auto pasted = te::insertClipWithState (*tr[0], [&] { auto t = a->state.createCopy(); edit->createNewItemID().writeID (t, nullptr); return t; }());
        const bool pasteOwn = pasted != nullptr && ! tonkori::same::isShared (*pasted) && tonkori::same::isShared (*a);
        auto twoAgain = la::putInSlot (*a, *tr[0], 0);           // two slots, one clip: three places
        a->getSequence().addNote (22, beat (1), beats (1), 100, 0, &um);
        const bool three = twoAgain != nullptr && contentOf (*twoAgain) == contentOf (*a) && oneContent() && tonkori::same::others (*a).size() == 2;
        auto copied = edit->copyTrack (tr[0], te::TrackInsertPoint (*tr[0], false));
        auto* ct = dynamic_cast<te::AudioTrack*> (copied.get());
        te::Clip* ca = nullptr;
        if (ct != nullptr) for (auto* c : ct->getClips()) if (tonkori::same::isShared (*c)) ca = c;
        auto* cs = ct != nullptr && la::slot (*ct, 0) != nullptr ? la::slot (*ct, 0)->getClip() : nullptr;
        const bool trackOwn = ca != nullptr && cs != nullptr && ca->state[tonkori::same::prop] == cs->state[tonkori::same::prop] && ca->state[tonkori::same::prop] != a->state[tonkori::same::prop];
        check (splitOwn && leftKeeps && pasteOwn && three && trackOwn,
               juce::String ("The right part of a split and a pasted copy are clips of their own, the first keeps its slots (three places at once); on a copied track the copy and its slot are one with each other")
               + (splitOwn ? "" : " [split]") + (leftKeeps ? "" : " [left]") + (pasteOwn ? "" : " [paste]") + (three ? "" : " [three]") + (trackOwn ? "" : " [track]"));

        // separated: from then on each is its own
        um.beginNewTransaction ("Make Clip Its Own");
        tonkori::same::separate (*s, &um);
        const auto alone = contentOf (*s);
        a->getSequence().addNote (23, beat (2), beats (1), 100, 0, &um);
        check (! tonkori::same::isShared (*s) && contentOf (*s) == alone && ! oneContent() && tonkori::same::isShared (*a), "Made a clip of its own, the slot's clip no longer follows");

        // a copy, asked for, was never one with it
        auto* copy = la::putInSlot (*a, *tr[1], 1, true);
        check (copy != nullptr && ! tonkori::same::isShared (*copy) && contentOf (*copy) == contentOf (*a), "A copy put in a slot is the same to begin with, and its own");

        // saved and opened again they are still one
        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto back = te::loadEditFromFile (engine, edit->editFileRetriever(), te::Edit::forEditing);
            tonkori::same::Mirror m2 (*back);
            auto bt = te::getAudioTracks (*back);
            te::MidiClip* ba = nullptr;
            for (auto* c : bt[0]->getClips()) if (tonkori::same::isShared (*c)) ba = dynamic_cast<te::MidiClip*> (c);
            auto* bs = la::slot (*bt[0], 0) != nullptr ? la::slot (*bt[0], 0)->getClip() : nullptr;
            const bool before = ba != nullptr && bs != nullptr && contentOf (*ba) == contentOf (*bs);
            if (ba != nullptr) ba->getSequence().addNote (24, beat (3), beats (1), 100, 0, &back->getUndoManager());
            check (before && contentOf (*ba) == contentOf (*bs) && m2.written == 1, "Saved and opened again they are still one clip: an edit in one place is one change in the other");
        }

        // what it costs: 4,000 notes moved, in a clip of one place and in one of two
        {
            auto big = tr[0]->insertMIDIClip ("Long", { sec (100), sec (400) }, nullptr);
            for (int i = 0; i < 4000; ++i) big->getSequence().addNote (40 + i % 40, beat (i * 0.125), beats (0.1), 90, 0, nullptr);
            auto turn = [&] { const double t0 = juce::Time::getMillisecondCounterHiRes(); for (auto* n : big->getSequence().getNotes()) n->setVelocity (juce::jlimit (1, 127, n->getVelocity() ^ 1), nullptr);
                              return juce::Time::getMillisecondCounterHiRes() - t0; };
            double one = 1.0e9, two = 1.0e9;
            for (int i = 0; i < 5; ++i) one = juce::jmin (one, turn());
            la::ensureGrid (*edit, 3);
            la::putInSlot (*big, *tr[1], 2);
            for (int i = 0; i < 5; ++i) two = juce::jmin (two, turn());
            check (two < one + 40.0, "4,000 notes changed one by one: " + juce::String (one, 1) + " ms in one place, " + juce::String (two, 1) + " ms in two (each note under 10 us more)");
        }

        // audio: the slot plays the part of the file the arrangement plays, at its speed, and repeats it
        {
            // a file of 4 s with a click at 1.5 s and a softer one at 2.25 s
            const auto f = dir.getChildFile ("clicks.wav");
            juce::AudioBuffer<float> b (1, (int) (4.0 * rate));
            b.clear();
            for (int i = 0; i < 480; ++i) { b.setSample (0, (int) (1.5 * rate) + i, 0.8f); b.setSample (0, (int) (2.25 * rate) + i, 0.4f); }
            writeWav (f, b, rate, 32);
            auto w = tr[0]->insertWaveClip ("Clicks", f, { { sec (500), sec (502) }, te::TimeDuration::fromSeconds (1.0) }, false);        // 1.0 to 3.0 s of it
            auto* slot = dynamic_cast<te::AudioClipBase*> (la::putInSlot (*w, *tr[1], 0));
            auto heardAt = [&]
            {
                // launched on bar 2 (2.0 s): the time of each click in the four seconds after it, and its level
                std::vector<std::pair<double, float>> v;
                la::setQuantisation (*edit, te::LaunchQType::bar);
                Player p (*edit, rate, 512);
                auto& t = edit->getTransport();
                t.ensureContextAllocated();
                t.setPosition (te::TimePosition());
                t.play (false);
                pumpFor (50);
                p.runTo (0.5);
                la::launchSlot (*tr[1], 0);
                p.runTo (6.2);
                double from = 2.0 - 0.01;
                while (auto x = p.firstWhere (from, [] (float y) { return std::abs (y) > 0.2f; }))
                {
                    if (*x > 6.0) break;
                    float top = 0.0f;
                    for (double q = 0.001; q < 0.004; q += 0.0005) top = juce::jmax (top, std::abs (p.valueAt (*x + q)));
                    v.push_back ({ *x - 2.0, top });
                    from = *x + 0.1;                              // (a stretched click has soft edges: one click still)
                }
                la::stopAll (*edit);
                t.stop (false, false);
                la::backToArrangement (*edit);
                pumpFor (100);
                return v;
            };
            auto matches = [] (const std::vector<std::pair<double, float>>& v, std::vector<double> times, double tolerance)
            {
                if (v.size() != times.size()) return false;
                for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i].first - times[i]) > tolerance) return false;
                return true;
            };
            auto said = [] (const std::vector<std::pair<double, float>>& v) { juce::StringArray t; for (auto& x : v) t.add (juce::String (x.first, 3) + " s (" + juce::String (x.second, 2) + ")"); return t.joinIntoString (", "); };
            const auto first = slot != nullptr ? heardAt() : std::vector<std::pair<double, float>>();
            check (matches (first, { 0.5, 1.25, 2.5, 3.25 }, 0.003), "Audio in a slot plays the part of its file the arrangement plays (1.0 to 3.0 s of it), over and over: clicks at " + said (first)
                   + " after the launch (0.5, 1.25, 2.5, 3.25)");

            // stretched to half speed in the arrangement: its two seconds now show one second of the file
            um.beginNewTransaction ("Stretch");
            w->setSpeedRatio (0.5);
            w->setOffset (te::TimeDuration::fromSeconds (2.0));
            mirror->now();
            const auto slow = heardAt();
            check (matches (slow, { 1.0, 3.0 }, 0.025), "Stretched to half speed in the arrangement, it is heard so in the slot: clicks at " + said (slow) + " (1.0, 3.0)");
            um.undo();
            mirror->now();

            // reversed: the second click comes first
            um.beginNewTransaction ("Reverse");
            w->setIsReversed (true);
            for (int i = 0; i < 300 && ! w->getPlaybackFile().getFile().existsAsFile(); ++i) pumpFor (20);
            mirror->now();
            pumpFor (300);
            const auto back = heardAt();
            check (slot->getIsReversed() && matches (back, { 0.745, 1.495, 2.745, 3.495 }, 0.02) && back[0].second < back[1].second,
                   "Reversed in the arrangement, it is reversed in the slot: clicks at " + said (back) + " (0.745, 1.495, 2.745, 3.495, the softer first; the slot's file is "
                   + (slot->getPlaybackFile().getFile().existsAsFile() ? "there" : "not there") + (slot->getPlaybackFile().isValid() ? " and read)" : " and not read)"));
            um.undo();
            mirror->now();

            // its gain and gain line are one
            um.beginNewTransaction ("Gain");
            w->setGainDB (-6.0f);
            check (std::abs (slot->getGainDB() + 6.0f) < 0.01f && ! slot->getIsReversed(), "Its gain is the same in both places");
        }
        mirror = nullptr;
    }

    //==============================================================================
    /** Two clips of one long recording, reversed while the session plays, the second when the first's file is just there: each is
        heard again as soon as its file is made. (The engine tried to open the file before it was there, and then waited four to
        seven seconds to try again: engine patch 0043.) */
    inline void reversedWhilePlayingTests (te::Engine& engine, const juce::File& dir)
    {
        constexpr double rate = 48000.0;
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("reversed-playing.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        auto tr = te::getAudioTracks (*edit);
        const auto f = dir.getChildFile ("four minutes.wav");
        {
            juce::AudioBuffer<float> b (1, (int) (240.0 * rate));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.25f);
            writeWav (f, b, rate, 16);
        }
        auto put = [&] (te::AudioTrack& t, const char* n) { return t.insertWaveClip (n, f, { { te::TimePosition(), te::TimePosition::fromSeconds (60.0) }, {} }, false); };
        auto a = put (*tr[0], "First"), b = put (*tr[1], "Second");
        Player p (*edit, rate, 512);
        auto& t = edit->getTransport();
        t.ensureContextAllocated();
        t.setPosition (te::TimePosition());
        t.play (false);
        p.runTo (0.5);
        const float before = p.valueAt (0.4);
        // the machine is busy: the engine's background threads have other work for a second, and the file is made after it
        struct Busy : juce::ThreadPoolJob
        {
            explicit Busy (std::atomic<bool>& d) : ThreadPoolJob ("busy"), done (d) {}
            JobStatus runJob() override { while (! done && ! shouldExit()) juce::Thread::sleep (2); return jobHasFinished; }
            std::atomic<bool>& done;
        };
        std::atomic<bool> free { false };
        auto& pool = engine.getBackgroundJobs().getPool();
        for (int i = 0; i < pool.getNumThreads(); ++i) pool.addJob (new Busy (free), true);
        a->setIsReversed (true);
        const auto made = a->getAudioFile().getFile();
        pumpFor (1000);                        // the session is built again, and tries the file, before it is there
        const bool early = made.existsAsFile();
        free = true;
        // (no message runs until the file is there: the second clip finds it before the engine has read what it is)
        for (int i = 0; i < 20000 && ! made.existsAsFile(); ++i) juce::Thread::sleep (1);
        b->setIsReversed (true);
        const double there = p.now();
        p.runTo (there + 2.0);
        // when each is heard again: the sum of both, for good; and what was heard instead, for the report
        double back = -1.0;
        juce::StringArray gaps;
        for (double x = there; x < there + 1.9; x += 0.02)
        {
            if (! p.holds (x)) continue;
            const float v = p.valueAt (x);
            if (std::abs (v - before) > 0.01f) { back = -1.0; gaps.add (juce::String (x - there, 2) + ": " + juce::String (v, 2)); }
            else if (back < 0.0) back = x - there;
        }
        t.stop (false, false);
        pumpFor (50);
        check (before > 0.3f && ! early && made.existsAsFile() && back >= 0.0 && back < 1.0, "Two clips of one recording reversed while it plays are heard again as soon as the new file is there ("
               + (back < 0.0 ? juce::String ("not within two seconds") : juce::String (back, 2) + " s") + " after it; level " + juce::String (before, 2) + " before, " + juce::String (p.valueAt (there + 1.8), 2) + " after" + (gaps.isEmpty() ? juce::String() : "; " + juce::String (gaps.size()) + " readings in between, " + gaps[0] + " to " + gaps[gaps.size() - 1]) + ")");
    }

    /** A file asked for before it was made (a clip was built while its reversed file was being written) is read, with its rate and
        length, by the next clip that asks once it is there: engine patch 0043. (Only the thread that maps files knew before,
        and a clip built before it came round found a file of 0 Hz and stayed silent for good.) */
    inline void askedForBeforeItWasThereTests (te::Engine& engine, const juce::File& dir)
    {
        auto& manager = engine.getAudioFileManager();
        int unread = 0, early = 0;
        for (int i = 0; i < 40; ++i)
        {
            const te::AudioFile af (engine, dir.getChildFile ("not yet there " + juce::String (i) + ".wav"));
            af.getFile().deleteFile();
            auto before = manager.cache.createReader (af);
            if (before != nullptr && before->getSampleRate() > 0.0) ++early;
            juce::AudioBuffer<float> b (1, 4800);
            b.clear();
            writeWav (af.getFile(), b, 48000.0, 16);
            manager.checkFileForChanges (af);
            auto after = manager.cache.createReader (af);
            if (after == nullptr || after->getSampleRate() != 48000.0) ++unread;
        }
        check (early == 0 && unread == 0, "A file asked for before it was made is read by the clip that asks once it is there (" + juce::String (unread) + " of 40 found no rate)");
    }

    //==============================================================================
    // 111: the Sketch window
    inline void sketchTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("sketch.tracktionedit"));
        edit->tempoSequence.getTempo (0)->setBpm (120.0);
        edit->ensureNumberOfAudioTracks (1);
        auto* um = &edit->getUndoManager();
        te::MidiList notes;
        notes.addNote (60, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
        notes.addNote (64, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (0.5), 90, 0, nullptr);
        notes.addNote (67, te::BeatPosition::fromBeats (5), te::BeatDuration::fromBeats (2), 80, 0, nullptr);
        const int m = sk::addMidiIdea (*edit, "Riff", notes, 2);
        const int a = sk::addAudioIdea (*edit, dc (dir, "loop", 0.3f, 3.2, 48000.0), "Pad loop");      // 3.2 s at 120 bpm: 2 bars
        auto ideas = sk::ideas (*edit);
        auto* track = sk::track (*edit, false);
        const bool listed = m == 0 && a == 1 && ideas.size() == 2 && ideas[0].name == "Riff" && ideas[0].midi && std::abs (ideas[0].bars - 2) < 1e-9
                            && ideas[1].name == "Pad loop" && ! ideas[1].midi && std::abs (ideas[1].bars - 2) < 1e-9;
        const bool hidden = track != nullptr && tonkori::groups::isHidden (*track) && sk::isSketchTrack (*track)
                            && te::getAudioTracks (*edit).size() == 2;
        check (listed && hidden, "Sketch: a MIDI idea (2 bars) and an audio loop (3.2 s, rounded up to 2 bars at 120 bpm) kept as ideas, on a hidden "
                                 "Sketch track of their own");

        // they are part of the session
        te::EditFileOperations (*edit).save (true, true, false);
        auto back = te::loadEditFromFile (engine, edit->editFileRetriever(), te::Edit::forExamining);
        const auto ideasBack = sk::ideas (*back);
        check (ideasBack.size() == 2 && ideasBack[0].name == "Riff" && ideasBack[1].name == "Pad loop", "Sketch ideas are saved with the session and come back");

        // to the arrangement: the riff twice from bar 3 on a new track, its notes repeated; the loop once on the existing track
        auto* first = te::getAudioTracks (*edit)[0];
        const auto bar3 = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (8));
        um->beginNewTransaction ("Send to Arrangement");
        auto* riff = dynamic_cast<te::MidiClip*> (sk::sendToArrangement (*edit, m, nullptr, bar3, 2));
        int notesThere = 0;
        bool repeated = riff != nullptr;
        if (riff != nullptr)
        {
            notesThere = riff->getSequence().getNumNotes();
            for (auto* n : riff->getSequence().getNotes())
                repeated = repeated && (n->getStartBeat().inBeats() < 8.0 + 1e-9 || std::abs (n->getStartBeat().inBeats() - 8.0 - 5.0) < 1e-9
                                        || std::abs (n->getStartBeat().inBeats() - 8.0 - 1.5) < 1e-9 || std::abs (n->getStartBeat().inBeats() - 8.0) < 1e-9);
        }
        const bool riffPlaced = riff != nullptr && std::abs (riff->getPosition().getStart().inSeconds() - 4.0) < 1e-9
                                && std::abs (riff->getPosition().getLength().inSeconds() - 8.0) < 1e-9 && notesThere == 6 && repeated
                                && riff->getTrack() != first && ! sk::isSketchTrack (*dynamic_cast<te::AudioTrack*> (riff->getTrack()));
        auto* pad = dynamic_cast<te::WaveAudioClip*> (sk::sendToArrangement (*edit, a, first, te::TimePosition::fromSeconds (20.0), 1));
        const bool padPlaced = pad != nullptr && pad->getTrack() == first && std::abs (pad->getPosition().getLength().inSeconds() - 4.0) < 1e-9
                               && pad->getAudioFile().getFile().getFileName() == "loop.wav";
        check (riffPlaced && padPlaced, "Send to Arrangement: the riff twice from bar 3 on a new track (8 s, its 3 notes played twice), the pad loop for "
                                        "its 2 bars on the chosen track (its 3.2 s of audio, then silence to the bar)");

        // to the clip launcher, and played from the Sketch window: it starts on the next bar
        la::ensureGrid (*edit, 1);
        auto* inSlot = sk::sendToLauncher (*edit, m, *first, 0);
        const bool slotted = inSlot != nullptr && la::slot (*first, 0)->getClip() == inSlot
                             && dynamic_cast<te::MidiClip*> (inSlot)->getSequence().getNumNotes() == 3;
        Player p (*edit, 96000.0, 512);
        auto& transport = edit->getTransport();
        transport.ensureContextAllocated();
        transport.setPosition (te::TimePosition());
        transport.play (false);
        pumpFor (50);
        p.runTo (0.5);
        const bool played = sk::play (*edit, a);
        auto* idea = la::slot (*sk::track (*edit, false), a)->getClip();
        const bool queuedNext = played && idea != nullptr && idea->getLaunchHandle()->getQueuedStatus() == te::LaunchHandle::QueueState::playQueued
                                && sk::playingIdea (*edit) == a;
        p.runTo (2.5);
        const auto heard = p.firstWhere (0.5, [] (float v) { return std::abs (v) > 1e-6f; });
        sk::stop (*edit);
        transport.stop (false, false);
        check (slotted && queuedNext && heard.has_value() && std::abs (*heard - 2.0) < 1.5 / 96000.0,
               "An idea sent to the clip launcher lands in its slot; played from the Sketch window it starts on the next bar ("
               + (heard ? juce::String (*heard, 6) : juce::String ("never")) + " s)");

        // an idea from a clip keeps all that belongs to its notes, takes only what the clip plays, and gives it all back
        {
            auto src = first->insertMIDIClip ("Phrase", { te::TimePosition::fromSeconds (60), te::TimePosition::fromSeconds (63) }, nullptr);      // 6 beats, from beat 2 of its content
            src->setOffset (te::TimeDuration::fromSeconds (1.0));
            src->getSequence().addNote (50, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 90, 0, nullptr);                         // before what is heard
            auto* n1 = src->getSequence().addNote (51, te::BeatPosition::fromBeats (3), te::BeatDuration::fromBeats (1), 90, 0, nullptr);
            n1->state.setProperty ("tkChance", 0.5, nullptr);
            um->beginNewTransaction ("Idea");
            const int k = sk::addIdea (*edit, *src);
            const auto all = sk::ideas (*edit);
            auto* back2 = dynamic_cast<te::MidiClip*> (sk::sendToArrangement (*edit, k, first, te::TimePosition::fromSeconds (80), 2));
            const bool kept = k == (int) all.size() - 1 && std::abs (all[(size_t) k].bars - 2) < 1e-9 && back2 != nullptr && back2->getSequence().getNumNotes() == 2
                              && std::abs (back2->getSequence().getNote (0)->getStartBeat().inBeats() - 1.0) < 1e-9 && std::abs (back2->getSequence().getNote (1)->getStartBeat().inBeats() - 9.0) < 1e-9
                              && std::abs ((double) back2->getSequence().getNote (1)->state.getProperty ("tkChance", 1.0) - 0.5) < 1e-9 && ! tonkori::same::isShared (*src);
            auto audio = first->insertWaveClip ("Part", dir.getChildFile ("loop.wav"), { { te::TimePosition::fromSeconds (100), te::TimePosition::fromSeconds (102) }, te::TimeDuration::fromSeconds (1.0) }, false);
            const int q = sk::addIdea (*edit, *audio);
            auto* made = dynamic_cast<te::WaveAudioClip*> (sk::sendToArrangement (*edit, q, first, te::TimePosition::fromSeconds (120), 1));
            const bool part = q == k + 1 && made != nullptr && std::abs (made->getLoopRange().getStart().inSeconds() - 1.0) < 1e-6 && std::abs (made->getPosition().getLength().inSeconds() - 2.0) < 1e-6;
            check (kept && part, "An idea from a clip is what the clip plays, whole bars of it, each note with its chance and its bends; back in the arrangement it is the same");
            sk::remove (*edit, q, nullptr);
            sk::remove (*edit, k, nullptr);
        }

        // deleting an idea is undoable
        um->beginNewTransaction ("Delete idea");
        sk::remove (*edit, 0, um);
        const bool gone = sk::ideas (*edit).size() == 1 && sk::ideas (*edit)[0].name == "Pad loop";
        um->undo();
        check (gone && sk::ideas (*edit).size() == 2 && sk::ideas (*edit)[0].name == "Riff", "Deleting a Sketch idea takes it away, and Undo brings it back");
    }

    //==============================================================================
    // 112: score editing and printing
    inline std::vector<int> pitches (te::MidiClip& c)
    {
        std::vector<int> v;
        for (auto* n : c.getSequence().getNotes()) v.push_back (n->getNoteNumber());
        return v;
    }

    struct PdfInfo { bool ok = false; int pages = 0; int width = 0, height = 0; juce::MemoryBlock firstImage; juce::String error; };

    /** Reads back the PDF's structure: header, cross-reference offsets, pages, and the first page's image (inflated). */
    inline PdfInfo readPdf (const juce::File& f)
    {
        PdfInfo info;
        juce::MemoryBlock mb;
        f.loadFileAsData (mb);
        const std::string all ((const char*) mb.getData(), mb.getSize());
        const auto size = all.size();
        if (all.rfind ("%PDF-1.4", 0) != 0) { info.error = "no %PDF-1.4 header"; return info; }
        const auto eof = all.rfind ("%%EOF");
        if (eof == std::string::npos || size - eof > 8) { info.error = "no %%EOF at the end"; return info; }
        const auto sx = all.rfind ("startxref");
        const auto xrefAt = (size_t) std::atol (all.c_str() + sx + 9);
        if (sx == std::string::npos || xrefAt == 0 || xrefAt >= size || all.compare (xrefAt, 4, "xref") != 0) { info.error = "startxref does not point at xref"; return info; }
        auto lines = juce::StringArray::fromLines (juce::String (all.substr (xrefAt, std::min<size_t> (size - xrefAt, 20000))));
        const int count = lines[1].fromFirstOccurrenceOf (" ", false, false).getIntValue();
        for (int i = 1; i < count; ++i)
        {
            const auto off = (size_t) lines[2 + i].substring (0, 10).getLargeIntValue();
            const auto head = std::to_string (i) + " 0 obj";
            if (off == 0 || off >= size || all.compare (off, head.size(), head) != 0) { info.error = "object " + juce::String (i) + " offset wrong"; return info; }
        }
        const auto kids = all.find ("/Kids");
        const auto cnt = all.find ("/Count ");
        info.pages = kids != std::string::npos && cnt != std::string::npos ? std::atoi (all.c_str() + cnt + 7) : 0;
        const auto im = all.find ("/Subtype /Image");
        if (im == std::string::npos) { info.error = "no image"; return info; }
        const auto st = all.find ("stream", im);
        const auto dict = all.substr (im, st - im);
        auto num = [&dict] (const char* key) { const auto k = dict.find (key); return k == std::string::npos ? 0 : std::atoi (dict.c_str() + k + std::strlen (key)); };
        info.width = num ("/Width "); info.height = num ("/Height ");
        const int len = num ("/Length ");
        const size_t dataAt = st + 6 + (all[st + 6] == '\r' ? 2 : 1);
        juce::MemoryInputStream raw (all.data() + dataAt, (size_t) len, false);
        juce::GZIPDecompressorInputStream z (&raw, false, juce::GZIPDecompressorInputStream::zlibFormat);
        z.readIntoMemoryBlock (info.firstImage);
        info.ok = info.firstImage.getSize() == (size_t) (info.width * info.height) && info.pages > 0;
        if (! info.ok && info.error.isEmpty()) info.error = "image is " + juce::String ((int) info.firstImage.getSize()) + " bytes, not " + juce::String (info.width * info.height);
        return info;
    }

    inline void scoreTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("score.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* um = &edit->getUndoManager();
        auto clip = te::getAudioTracks (*edit)[0]->insertMIDIClip ("Melody", { te::TimePosition(), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (8)) }, nullptr);
        auto& seq = clip->getSequence();
        seq.addNote (64, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 100, 0, nullptr);      // E4
        seq.addNote (69, te::BeatPosition::fromBeats (1), te::BeatDuration::fromBeats (1), 100, 0, nullptr);      // A4
        seq.addNote (72, te::BeatPosition::fromBeats (2), te::BeatDuration::fromBeats (2), 100, 0, nullptr);      // C5
        tonkori::midiedit::EditorState st (*clip);

        // a staff step in the key: E4 up is F4 in C; A4 up is Bb4 in two flats; C5 down three steps is G4; seven is an octave
        um->beginNewTransaction ("Step");
        se::stepPitch (st, { 0 }, 1, 0);
        const bool f4 = pitches (*clip)[0] == 65;
        se::stepPitch (st, { 1 }, 1, -2);
        const bool bb4 = pitches (*clip)[1] == 70;
        se::stepPitch (st, { 2 }, -3, 0);
        const bool g4 = pitches (*clip)[2] == 67;
        se::stepPitch (st, { 2 }, 7, 0);
        const bool octave = pitches (*clip)[2] == 79;
        // the score shows it: F4 sits on the treble staff's bottom space
        std::vector<sc::InNote> in;
        for (int i = 0; i < seq.getNumNotes(); ++i) in.push_back ({ seq.getNotes()[i]->getNoteNumber(), seq.getNotes()[i]->getStartBeat().inBeats(), seq.getNotes()[i]->getLengthBeats().inBeats(), i });
        const auto L = sc::layout (in, 4, 4, 0);
        bool shown = false;
        for (auto& mm : L.measures) for (auto& e : mm.staff[0]) for (auto& h : e.heads) shown = shown || (h.pitch == 65 && h.staffPos == 1);
        um->undo();
        const bool undone = pitches (*clip) == std::vector<int> { 64, 69, 72 };
        check (f4 && bb4 && g4 && octave && shown && undone, "Score: a staff step moves a note to the next line or space in the key (E4 to F4 in C, A4 to "
                                                              "B-flat 4 in two flats, C5 three steps down to G4, seven steps an octave), the score shows it, Undo restores");

        // note values: a half note is two beats in 4/4; in 6/8 a dotted quarter is three eighth-note beats
        um->beginNewTransaction ("Value");
        se::setValue (st, { 0 }, sc::Value::half, false);
        const bool half = std::abs (seq.getNotes()[0]->getLengthBeats().inBeats() - 2.0) < 1e-9;
        if (auto sig = edit->tempoSequence.insertTimeSig (te::BeatPosition::fromBeats (8))) { sig->numerator = 6; sig->denominator = 8; }
        auto clip8 = te::getAudioTracks (*edit)[0]->insertMIDIClip ("Jig", { edit->tempoSequence.toTime (te::BeatPosition::fromBeats (8)),
                                                                               edit->tempoSequence.toTime (te::BeatPosition::fromBeats (20)) }, nullptr);
        clip8->getSequence().addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
        tonkori::midiedit::EditorState st8 (*clip8);
        se::setValue (st8, { 0 }, sc::Value::quarter, true);
        const bool dotted = std::abs (clip8->getSequence().getNotes()[0]->getLengthBeats().inBeats() - 3.0) < 1e-9;
        check (half && dotted, "Score: setting a note value gives its length through the metre (a half note, 2 beats in 4/4; a dotted quarter, 3 eighth-note beats in 6/8)");

        // note entry at the step cursor: letters put the nearest such note in, at the current value, and move on
        st.stepCursor = st.editBeatOf (4.0);
        se::setEntryValue (st, sc::Value::eighth, false);
        um->beginNewTransaction ("Enter");
        const bool keys = se::handleKey (st, juce::KeyPress ('g')) && se::handleKey (st, juce::KeyPress ('a')) && se::handleKey (st, juce::KeyPress ('r'))
                          && se::handleKey (st, juce::KeyPress ('c'));
        std::vector<std::pair<int, double>> entered;
        for (auto* n : seq.getNotes()) if (n->getStartBeat().inBeats() >= 4.0 - 1e-9) entered.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats() });
        const bool entry = keys && entered.size() == 3 && entered[0] == std::make_pair (67, 4.0) && entered[1] == std::make_pair (69, 4.5)
                           && entered[2] == std::make_pair (72, 5.5) && std::abs (st.stepCursor - st.editBeatOf (6.0)) < 1e-9;
        const bool valueKey = se::handleKey (st, juce::KeyPress ('6')) && std::abs (se::entryValueBeats (st) - 2.0) < 1e-9;
        um->undo();
        check (entry && valueKey, "Score note entry: G, A, R (a rest) and C at the step cursor in eighths go in as G4, A4 and C5, each at the next eighth, "
                                  "the cursor moving on; 6 makes the next value a half note");

        // printing: a PDF with the score on pages, and a score edit changes what prints
        const auto pdf = dir.getChildFile ("score.pdf");
        juce::String err;
        const bool wrote = sp::printClip (*clip, pdf, "Melody", sp::Options(), err);
        const auto info = readPdf (pdf);
        int dark = 0, staffRows = 0;
        if (info.ok)
        {
            auto* px = (const juce::uint8*) info.firstImage.getData();
            for (int y = 0; y < info.height; ++y)
            {
                // a staff line is one unbroken dark run across the row (a short score's staff need not fill the page)
                int rowDark = 0, run = 0, longest = 0;
                for (int x = 0; x < info.width; ++x)
                {
                    const bool d = px[y * info.width + x] < 128;
                    rowDark += d ? 1 : 0;
                    run = d ? run + 1 : 0;
                    longest = std::max (longest, run);
                }
                dark += rowDark;
                if (longest > info.width / 6) ++staffRows;
            }
        }
        check (wrote && info.ok && info.pages == 1 && dark > 1000 && staffRows >= 5,
               "Print Score to PDF: a PDF 1.4 file, its cross-references right, one page holding the score as an image (" + juce::String (info.width) + " x "
               + juce::String (info.height) + "), staff lines and notes in it (" + juce::String (info.pages) + " page, " + juce::String (dark) + " dark pixels, "
               + juce::String (staffRows) + " staff-line rows)" + (info.error.isEmpty() ? juce::String() : " (" + info.error + err + ")"));

        um->beginNewTransaction ("Step");
        se::stepPitch (st, { 1 }, 2, 0);
        const auto pdf2 = dir.getChildFile ("score edited.pdf");
        sp::printClip (*clip, pdf2, "Melody", sp::Options(), err);
        const auto info2 = readPdf (pdf2);
        check (info2.ok && pitches (*clip)[1] == 72 && info2.firstImage != info.firstImage,
               "A score edit changes the MIDI clip (A4 two steps up to C5) and prints to PDF: the printed page changes with it");

        // a long score runs over pages, cutting only between systems
        auto longClip = te::getAudioTracks (*edit)[0]->insertMIDIClip ("Long", { edit->tempoSequence.toTime (te::BeatPosition::fromBeats (40)),
                                                                                 edit->tempoSequence.toTime (te::BeatPosition::fromBeats (40 + 4 * 64)) }, nullptr);
        for (int i = 0; i < 4 * 64; ++i)
            longClip->getSequence().addNote (55 + (i * 7) % 24, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
        const auto pdf3 = dir.getChildFile ("score long.pdf");
        const auto pages = sp::pages (*longClip, "Long", sp::Options());
        bool cleanCuts = pages.size() > 1;
        for (auto& pg : pages)
        {
            int inkTop = 0, inkBottom = 0;
            for (int x = 0; x < pg.getWidth(); ++x)
            {
                if (pg.getPixelAt (x, 0).getBrightness() < 0.5f) ++inkTop;
                if (pg.getPixelAt (x, pg.getHeight() - 1).getBrightness() < 0.5f) ++inkBottom;
            }
            cleanCuts = cleanCuts && inkTop == 0 && inkBottom == 0;
        }
        const bool longOk = sp::writePdf (pages, pdf3, sp::Options(), err) && readPdf (pdf3).pages == (int) pages.size();
        check (cleanCuts && longOk, "A 64-bar score prints on " + juce::String ((int) pages.size()) + " pages, each cut between systems (no ink on a page's edge)");
    }

    inline void tests (te::Engine& engine, const juce::File& dir, const juce::StringArray& only, bool all)
    {
        const auto d = dir.getChildFile ("music tools");
        d.deleteRecursively();
        d.createDirectory();
        if (all || only.contains ("110")) { std::cout << "[110] Clip launcher: scenes and slots, a launched scene starts on the next bar" << std::endl; launcherTests (engine, d); sameClipTests (engine, d); reversedWhilePlayingTests (engine, d); askedForBeforeItWasThereTests (engine, d); }
        if (all || only.contains ("111")) { std::cout << "[111] Sketch window: MIDI and audio ideas, kept, sent and played" << std::endl; sketchTests (engine, d); }
        if (all || only.contains ("112")) { std::cout << "[112] Score editing and printing to PDF" << std::endl; scoreTests (engine, d); }
    }
}

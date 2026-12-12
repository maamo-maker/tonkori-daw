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
        std::atomic<bool> stopping { false };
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

        /** The level played at session time t (0 when no played block holds it). */
        float valueAt (double t)
        {
            const std::lock_guard<std::mutex> g (lock);
            for (size_t k = 0; k < blockStart.size(); ++k)
                if (played (k) && t >= blockStart[k] && t < blockStart[k] + block / rate)
                    return out[k * (size_t) block + (size_t) std::min (block - 1, (int) ((t - blockStart[k]) * rate))];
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
        transport.stop (false, false);
        check (arr != nullptr && slotsLevel > 0.7f && switched && arrLevel > 0.055f && arrLevel < 0.07f,
               "Back to Arrangement: the slot clips stop and the tracks play their arrangement again (level " + juce::String (slotsLevel, 3)
               + " from the slots, then " + juce::String (arrLevel, 4) + " from the arrangement clip)");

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
        if (all || only.contains ("110")) { std::cout << "[110] Clip launcher: scenes and slots, a launched scene starts on the next bar" << std::endl; launcherTests (engine, d); }
        if (all || only.contains ("111")) { std::cout << "[111] Sketch window: MIDI and audio ideas, kept, sent and played" << std::endl; sketchTests (engine, d); }
        if (all || only.contains ("112")) { std::cout << "[112] Score editing and printing to PDF" << std::endl; scoreTests (engine, d); }
    }
}

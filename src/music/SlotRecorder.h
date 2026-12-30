#pragma once
// Recording into a slot of the clip launcher. A slot that is empty, on a track that is armed, records: from the next launch
// position until it is asked to stop, or for a set number of bars. It ends on a launch position too, and the clip goes round from
// that very beat: what was played is heard again with no gap.
//   The sound is still being written when it has to be heard: the end of the bar is the moment the recording stops. So the clip is
//   made a little before, from what is on the disk by then (its beginning, which is what is heard first), and when the recording
//   is finished it takes the whole of it, while it plays (engine patch 0047). A MIDI clip likewise, from the notes played so far.
//   It takes it once the engine has the new file at hand (a file it has not read yet is silent for some 30 ms), and outside Undo:
//   the recording is one step, the clip's coming, and Redo brings the clip back as it had become.
//   Undo takes the clip away again; the sound file stays in the session's folder, as with any recording.

#include <JuceHeader.h>
#include "Launcher.h"
#include "../EngineProfile.h"
#include "../util/FloatWav.h"

namespace te = tracktion;

namespace tonkori::launcher
{
    /** What is on the disk of a WAV that is still being written: its header gives the kind of samples, not yet how many. */
    struct GrowingWav
    {
        int channels = 0, bits = 0, dataAt = 0;
        bool isFloat = false;
        double rate = 0.0;
        juce::int64 frames = 0;

        bool open (const juce::File& f)
        {
            juce::FileInputStream in (f);
            if (! in.openedOk()) return false;
            char id[4];
            if (in.read (id, 4) != 4 || (std::memcmp (id, "RIFF", 4) != 0 && std::memcmp (id, "RF64", 4) != 0)) return false;
            in.setPosition (12);
            while (! in.isExhausted())
            {
                if (in.read (id, 4) != 4) return false;
                const auto size = (juce::uint32) in.readInt();
                const auto at = in.getPosition();
                if (std::memcmp (id, "fmt ", 4) == 0)
                {
                    int tag = (juce::uint16) in.readShort();
                    channels = in.readShort();
                    rate = in.readInt();
                    in.readInt(); in.readShort();
                    bits = in.readShort();
                    if (tag == 0xfffe) { in.setPosition (at + 24); tag = (juce::uint16) in.readShort(); }
                    isFloat = tag == 3;
                }
                else if (std::memcmp (id, "data", 4) == 0)
                {
                    dataAt = (int) at;
                    const int frame = channels * bits / 8;
                    if (frame <= 0 || rate <= 0.0) return false;
                    frames = (f.getSize() - at) / frame;
                    return true;
                }
                in.setPosition (at + size + (size & 1));
            }
            return false;
        }

        /** The first `n` of its samples; false for a kind of WAV that is not read here. */
        bool read (const juce::File& f, juce::AudioBuffer<float>& into, int n) const
        {
            const int frame = channels * bits / 8;
            if (! ((isFloat && bits == 32) || (! isFloat && (bits == 16 || bits == 24 || bits == 32)))) return false;
            juce::FileInputStream in (f);
            juce::MemoryBlock raw ((size_t) n * (size_t) frame);
            if (! in.openedOk() || ! in.setPosition (dataAt) || in.read (raw.getData(), (int) raw.getSize()) != (int) raw.getSize()) return false;
            into.setSize (channels, n);
            const auto* p = static_cast<const juce::uint8*> (raw.getData());
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < channels; ++c, p += bits / 8)
                    into.setSample (c, i, isFloat ? juce::ByteOrder::littleEndianInt (p) == 0 ? 0.0f : asFloat (juce::ByteOrder::littleEndianInt (p))
                                        : bits == 16 ? (float) (juce::int16) juce::ByteOrder::littleEndianShort (p) / 32768.0f
                                        : bits == 24 ? (float) juce::ByteOrder::littleEndian24Bit (p) / 8388608.0f
                                                     : (float) (juce::int32) juce::ByteOrder::littleEndianInt (p) / 2147483648.0f);
            return true;
        }

    private:
        static float asFloat (juce::uint32 v) { float f; std::memcpy (&f, &v, 4); return f; }
    };

    /** The inputs of a track that are ready to record. */
    inline std::vector<te::InputDeviceInstance*> armedInputs (te::AudioTrack& t)
    {
        std::vector<te::InputDeviceInstance*> v;
        for (auto* in : t.edit.getEditInputDevices().getDevicesForTargetTrack (t))
            if (in->isRecordingEnabled (t.itemID)) v.push_back (in);
        return v;
    }

    class SlotRecorder : private juce::Timer, private te::TransportControl::Listener
    {
    public:
        explicit SlotRecorder (te::Edit& e) : edit (e)
        {
            current() = this;
            EngineBehaviour::soundForSlot = [] (te::ClipSlot& s, const juce::File& f, te::TimeRange at)                 { return place (s, f, at); };
            EngineBehaviour::notesForSlot = [] (te::ClipSlot& s, const juce::MidiMessageSequence& m, te::TimeRange at)  { return place (s, m, at); };
            edit.getTransport().addListener (this);
        }
        ~SlotRecorder() override
        {
            stopTimer();
            for (auto& s : swaps) take (s);
            edit.getTransport().removeListener (this);
            if (current() == this) current() = nullptr;
        }

        enum class State { none, waiting, recording, ending };

        /** Records into an empty slot of an armed track, from the next launch position; with `bars` over 0, for so many. */
        juce::Result record (te::AudioTrack& track, int scene, double bars = 0.0)
        {
            auto* s = slot (track, scene);
            if (s == nullptr) return juce::Result::fail ("There is no such slot");
            if (s->getClip() != nullptr) return juce::Result::fail ("The slot has a clip already");
            if (find (s->itemID) != nullptr) return juce::Result::ok();
            auto& transport = edit.getTransport();
            if (transport.isRecording()) return juce::Result::fail ("The session is recording: stop that first");
            transport.ensureContextAllocated();
            auto inputs = armedInputs (track);
            if (inputs.empty()) return juce::Result::fail ("Arm the track first, so that it has something to record");
            auto* epc = transport.getCurrentPlaybackContext();
            if (epc == nullptr) return juce::Result::fail ("The audio device is not running");
            // sound and notes are different clips: a track that has both kinds of input armed records the sound
            const bool audio = std::any_of (inputs.begin(), inputs.end(), [] (auto* in) { return ! in->owner.isMidi(); });
            inputs.erase (std::remove_if (inputs.begin(), inputs.end(), [audio] (auto* in) { return in->owner.isMidi() == audio; }), inputs.end());
            if (audio) inputs.resize (1);

            Rec r;
            r.track = track.itemID;
            r.slot = s->itemID;
            r.audio = audio;
            r.waiting = (int) inputs.size();
            auto& ts = edit.tempoSequence;
            const auto q = quantisation (edit);
            if (transport.isPlaying())
            {
                const auto at = nextLaunch (edit);
                if (! at) return juce::Result::fail ("The session is not playing yet");
                r.startBeat = at->beat.inBeats();
                r.startMono = at->monotonic.v.inBeats();
                r.start = unlooped (*epc, ts.toTime (at->beat));
            }
            else
            {
                // from a standstill: it begins as the session does, or on the launch position after that
                const auto here = ts.toBeats (transport.getPosition());
                const auto on = q == te::LaunchQType::none ? here : te::getNext (q, ts, here - te::BeatDuration::fromBeats (1.0e-6));
                r.startBeat = (std::abs ((on - here).inBeats()) < 1.0e-5 ? here : on).inBeats();
                r.start = ts.toTime (te::BeatPosition::fromBeats (r.startBeat));
            }
            if (bars > 0.0)
            {
                // (a beat of the session is one of its time signature's: a bar has as many as the number on top)
                r.length = bars * ts.getTimeSigAt (te::BeatPosition::fromBeats (r.startBeat)).numerator.get();
            }

            // what plays on the track makes way for it, and its arrangement too
            playSlots (track);
            stopTrack (track, r.startMono ? std::optional<te::MonotonicBeat> (te::MonotonicBeat { te::BeatPosition::fromBeats (*r.startMono) }) : std::nullopt);

            te::InputDeviceInstance::RecordingParameters p;
            p.punchRange = { r.start, te::Edit::getMaximumEditTimeRange().getEnd() };
            p.targets = { r.slot };
            std::vector<std::pair<te::InputDeviceInstance*, std::vector<std::unique_ptr<te::InputDeviceInstance::RecordingContext>>>> ready;
            for (auto* in : inputs)
            {
                std::vector<std::unique_ptr<te::InputDeviceInstance::RecordingContext>> contexts;
                for (auto& c : in->prepareToRecord (p))
                {
                    if (! c) return juce::Result::fail (c.error());
                    contexts.push_back (std::move (*c));
                }
                ready.push_back ({ in, std::move (contexts) });
            }
            recs.push_back (std::move (r));
            for (auto& [in, contexts] : ready) (void) in->startRecording (std::move (contexts));        // (plays, if nothing does)
            auto& mine = recs.back();
            if (! mine.audio)
                for (auto* in : inputs) if (auto f = in->getRecordingNotes (mine.slot)) mine.live.push_back (f);
            startTimer (15);
            return juce::Result::ok();
        }

        /** It ends at the next launch position and goes round from there. One that hasn't begun is called off. */
        void stop (te::EditItemID slotID)
        {
            auto* r = find (slotID);
            if (r == nullptr || r->length.has_value()) return;
            const auto now = beatNow();
            if (! now || *now < r->startBeat) { cancel (slotID); return; }
            const auto q = quantisation (edit);
            const auto in = *now - r->startBeat;
            double end = *now;
            if (q != te::LaunchQType::none)
            {
                // the launch position in the session's own bars, counted on from where it began
                const auto from = te::BeatPosition::fromBeats (*now);
                end = te::getNext (q, edit.tempoSequence, from).inBeats();
            }
            r->length = std::max (end - r->startBeat, std::min (0.25, std::max (0.01, in)));
            tick();
        }

        /** Nothing is kept of it. */
        void cancel (te::EditItemID slotID)
        {
            if (find (slotID) == nullptr) return;
            te::InputDeviceInstance::StopRecordingParameters p;
            p.targetsToStop = { slotID };
            p.discardRecordings = true;
            if (auto* epc = edit.getTransport().getCurrentPlaybackContext())
            {
                p.unloopedTimeToEndRecording = epc->getUnloopedPosition();
                for (auto* in : epc->getAllInputs())
                    if (in->isRecording (slotID)) { in->prepareToStopRecording (p.targetsToStop); (void) in->stopRecording (p); }
            }
            recs.erase (std::remove_if (recs.begin(), recs.end(), [&] (const Rec& r) { return r.slot == slotID; }), recs.end());
        }

        State stateOf (te::EditItemID slotID) const
        {
            for (auto& r : recs)
                if (r.slot == slotID)
                {
                    const auto now = beatNow();
                    if (! now || *now < r.startBeat) return State::waiting;
                    return r.length.has_value() && r.asked ? State::ending : State::recording;
                }
            return State::none;
        }

        /** Beats recorded so far (0 before it begins). */
        double beatsOf (te::EditItemID slotID) const
        {
            for (auto& r : recs) if (r.slot == slotID) if (const auto now = beatNow()) return std::max (0.0, *now - r.startBeat);
            return 0.0;
        }

        bool isBusy() const { return ! recs.empty(); }

        /** Called when a recording could not be kept (the message thread). */
        std::function<void (const juce::String&)> onProblem;

        //==============================================================================
        /** The engine has a recording for a slot (engine patch 0047): the clip that waits there takes it. */
        static te::Clip* place (te::ClipSlot& s, const juce::File& f, te::TimeRange at)                          { return current() != nullptr ? current()->placed (s, &f, nullptr, at) : nullptr; }
        static te::Clip* place (te::ClipSlot& s, const juce::MidiMessageSequence& m, te::TimeRange at)           { return current() != nullptr ? current()->placed (s, nullptr, &m, at) : nullptr; }

    private:
        struct Rec
        {
            te::EditItemID track, slot;
            bool audio = false, asked = false, started = false;          // asked: the engine knows its end
            double startBeat = 0.0;                                      // in the session's beats, not wrapped at the loop's end
            std::optional<double> startMono, length;                     // beats
            te::TimePosition start;                                      // as the inputs count: on past the loop's end
            int waiting = 0;                                             // recordings still to come in
            te::Clip::Ptr clip;
            juce::File head;
            double covered = 0.0;                                        // seconds of sound in it; the rest is silence
            std::vector<std::shared_ptr<choc::fifo::SingleReaderSingleWriterFIFO<juce::MidiMessage>>> live;
            juce::MidiMessageSequence notes;                             // seconds, as the inputs count
        };

        te::Edit& edit;
        std::vector<Rec> recs;
        /** A clip that plays the beginning of its recording, and the whole of it, which it takes when the engine has it at hand. */
        struct Swap
        {
            te::Clip::Ptr clip;
            juce::File whole, head;
            double covered = 0.0, length = 0.0, beats = 0.0, loop = 0.0, from = 0.0;       // s, s, the file's length in beats; the loop's in beats, and where it began (monotonic)
            te::AudioFileCache::Reader::Ptr reader;                      // holds the file's part that comes next in memory
            bool taken = false;
            juce::uint32 since = 0;
        };
        std::vector<Swap> swaps;
        std::vector<std::pair<juce::File, juce::uint32>> litter;         // beginnings no longer needed, and since when

        static SlotRecorder*& current() { static SlotRecorder* s = nullptr; return s; }

        Rec* find (te::EditItemID s) { for (auto& r : recs) if (r.slot == s) return &r; return nullptr; }

        /** The time a place in the session has as the inputs count it, which goes on past the loop's end. */
        te::TimePosition unlooped (te::EditPlaybackContext& epc, te::TimePosition t) const
        {
            if (! epc.isLooping()) return t;
            const auto loop = epc.getLoopTimes();
            const double length = loop.getLength().inSeconds();
            if (length <= 0.0) return t;
            const double passes = std::round ((epc.getUnloopedPosition() - epc.getPosition()).inSeconds() / length);
            return t + te::TimeDuration::fromSeconds (passes * length);
        }

        /** The time of a note just played, as the inputs count it. */
        double countedOn (te::EditPlaybackContext& epc, double t) const
        {
            if (epc.isLooping())
                if (const double length = epc.getLoopTimes().getLength().inSeconds(); length > 0.0)
                    t += length * std::floor ((epc.getUnloopedPosition().inSeconds() + 0.05 - t) / length);
            const double rate = edit.engine.getDeviceManager().getSampleRate();
            return t - (rate > 0.0 ? epc.getLatencySamples() / rate : 0.0);
        }

        /** The beat now, counted on past the loop's end as startBeat is. */
        std::optional<double> beatNow() const
        {
            auto* epc = edit.getTransport().getCurrentPlaybackContext();
            if (epc == nullptr || ! edit.getTransport().isPlaying()) return {};
            const auto sync = epc->getSyncPoint();
            if (! sync) return {};
            for (auto& r : recs) if (r.startMono) return r.startBeat + sync->monotonicBeat.v.inBeats() - *r.startMono;
            return sync->beat.inBeats();
        }

        void timerCallback() override { tick(); }

        void tick()
        {
            auto* epc = edit.getTransport().getCurrentPlaybackContext();
            const auto sync = epc != nullptr ? epc->getSyncPoint() : std::nullopt;
            for (auto& r : recs)
            {
                for (auto& f : r.live)
                {
                    // (they come at the session's own time, back at its start each time round the loop, and not yet moved by the
                    // time the plug-ins take, as the finished recording is)
                    juce::MidiMessage m;
                    while (f->pop (m)) if (epc != nullptr) r.notes.addEvent (m, countedOn (*epc, m.getTimeStamp()) - m.getTimeStamp());
                }
                if (epc == nullptr || ! sync || ! edit.getTransport().isPlaying()) continue;
                r.started = true;
                if (! r.startMono) r.startMono = sync->monotonicBeat.v.inBeats() + (r.startBeat - sync->beat.inBeats());
                if (! r.length) continue;
                if (! r.asked) askToStop (*epc, r);
                // its clip is made this long before it is heard: time for the engine to take it in, in a large session too
                const double left = (endTime (r) - epc->getUnloopedPosition()).inSeconds();
                if (r.clip == nullptr && left < 0.4 && left > 0.05) makeClip (r, true);
            }
            for (auto& s : swaps) look (s, sync);
            swaps.erase (std::remove_if (swaps.begin(), swaps.end(), [] (const Swap& s) { return s.taken && juce::Time::getMillisecondCounter() - s.since > 1500; }), swaps.end());
            const auto now = juce::Time::getMillisecondCounter();
            for (auto& l : litter) if (now - l.second > 5000) { te::AudioFile (edit.engine, l.first).deleteFile(); l.first = juce::File(); }
            litter.erase (std::remove_if (litter.begin(), litter.end(), [] (auto& l) { return l.first == juce::File(); }), litter.end());
            if (recs.empty() && swaps.empty() && litter.empty()) stopTimer();
        }

        /** Has the engine the part of the whole recording that is to be heard next? Then the clip plays from it. */
        void look (Swap& s, const std::optional<te::SyncPoint>& sync)
        {
            const bool playing = sync && edit.getTransport().isPlaying() && s.loop > 0.0;
            if (s.taken && ! playing) return;
            const double into = playing ? std::fmod (std::max (0.0, sync->monotonicBeat.v.inBeats() - s.from), s.loop) / s.loop * s.length : 0.0;       // seconds into the clip
            if (s.reader == nullptr) s.reader = edit.engine.getAudioFileManager().cache.createReader (te::AudioFile (edit.engine, s.whole));
            bool ready = false;
            if (s.reader != nullptr && s.reader->getSampleRate() > 0.0)
            {
                const double rate = s.reader->getSampleRate();
                juce::AudioBuffer<float> b (std::max (1, s.reader->getNumChannels()), 64);
                const auto channels = te::ChannelConfiguration::canonical (b.getNumChannels());
                ready = true;
                for (const double ahead : { 0.6, 0.3, 0.0 })             // (the last asked for is where the file is held)
                {
                    s.reader->setReadPosition ((te::SampleCount) (std::fmod (into + ahead, std::max (0.01, s.length - 0.01)) * rate));
                    ready = s.reader->readSamples (64, b, channels, 0, channels, 0) && ready;
                }
            }
            if (s.taken) return;
            // or it has to be, because what the clip has runs out
            if (ready || ! playing || into > s.covered - 0.25) take (s);
        }

        void take (Swap& s)
        {
            if (std::exchange (s.taken, true)) return;
            s.since = juce::Time::getMillisecondCounter();
            litter.push_back ({ s.head, s.since });
            auto& state = s.clip->state;
            if (auto info = state.getChildWithName (te::IDs::LOOPINFO); info.isValid()) info.setProperty (te::IDs::numBeats, s.beats, nullptr);
            state.setProperty (te::IDs::source, te::SourceFileReference::findPathFromFile (edit, s.whole, true), nullptr);
        }

        te::TimeDuration lengthTime (const Rec& r) const
        {
            auto& ts = edit.tempoSequence;
            return ts.toTime (te::BeatPosition::fromBeats (r.startBeat + r.length.value_or (0.0))) - ts.toTime (te::BeatPosition::fromBeats (r.startBeat));
        }
        te::TimePosition endTime (const Rec& r) const { return r.start + lengthTime (r); }

        void askToStop (te::EditPlaybackContext& epc, Rec& r)
        {
            r.asked = true;
            te::InputDeviceInstance::StopRecordingParameters p;
            p.targetsToStop = { r.slot };
            p.unloopedTimeToEndRecording = endTime (r);
            const auto id = r.slot;
            const juce::WeakReference<SlotRecorder> weak (this);
            for (auto* in : epc.getAllInputs())
                if (in->isRecording (r.slot))
                    in->stopRecording (p, [weak, id] (tl::expected<te::Clip::Array, juce::String> res)
                    {
                        if (weak == nullptr) return;
                        if (! res && weak->onProblem) weak->onProblem (res.error());
                        weak->finished (id);
                    });
        }

        /** The clip that plays from the moment the recording ends: with what there is of it so far, or, for the whole of it, empty. */
        void makeClip (Rec& r, bool launch)
        {
            auto* s = te::findClipSlotForID (edit, r.slot);
            auto* t = s != nullptr ? dynamic_cast<te::AudioTrack*> (&s->track) : nullptr;
            if (t == nullptr || s->getClip() != nullptr) return;
            auto* um = &edit.getUndoManager();
            const auto length = lengthTime (r);
            const auto name = nameFor (*t);
            if (r.audio)
            {
                juce::File recording;
                if (auto* epc = edit.getTransport().getCurrentPlaybackContext())
                    for (auto* in : epc->getAllInputs()) if (in->isRecording (r.slot)) recording = in->getRecordingFile (r.slot);
                GrowingWav g;
                juce::AudioBuffer<float> b;
                const bool known = recording.existsAsFile() && g.open (recording);
                const int total = known ? (int) std::llround (length.inSeconds() * g.rate) : 0;
                // less than this of it could run out before the whole recording is there: then it waits for that
                if (! known || g.frames < (juce::int64) (0.35 * g.rate) || ! g.read (recording, b, (int) std::min<juce::int64> (g.frames, total))) return;
                r.head = edit.getTempDirectory (true).getChildFile ("slot " + juce::Uuid().toString() + ".wav");        // (the engine remembers a file by its name, one that is gone too)
                tonkori::FloatWav w (r.head, g.rate, g.channels);
                bool ok = w.ok() && w.write (b.getArrayOfReadPointers(), b.getNumSamples());
                b.setSize (g.channels, 4096); b.clear();
                for (int left = total - (int) std::min<juce::int64> (g.frames, total); ok && left > 0; left -= 4096) ok = w.write (b.getArrayOfReadPointers(), std::min (left, 4096));
                if (! w.close() || ! ok) { r.head.deleteFile(); r.head = juce::File(); return; }
                r.covered = std::min<juce::int64> (g.frames, total) / g.rate;
                um->beginNewTransaction ("Record into Slot");
                insertAudio (r, *s, name, r.head, length);
            }
            else
            {
                um->beginNewTransaction ("Record into Slot");
                insertNotes (r, *s, name, length);
                if (auto* m = dynamic_cast<te::MidiClip*> (r.clip.get())) writeNotes (*m, r.notes, r, r.start, um);
            }
            asOneStep (r, *s);
            if (r.clip != nullptr && launch) launchIt (r, *t);
        }

        /** The clip made so far comes into the slot in one action, whole. It was put together by many, and a Redo would do them all
            again: the clip would be back as it was at its beginning. What is done to it from here on is outside Undo. */
        void asOneStep (Rec& r, te::ClipSlot& s)
        {
            if (r.clip == nullptr) return;
            auto* um = &edit.getUndoManager();
            const auto made = r.clip->state.createCopy();
            r.clip = nullptr;
            um->undoCurrentTransactionOnly();
            if (auto* c = s.getClip()) c->state.getParent().removeChild (c->state, nullptr);      // (had it been begun in an earlier step)
            um->beginNewTransaction ("Record into Slot");
            s.state.addChild (made, -1, um);
            r.clip = s.getClip();
        }

        void insertAudio (Rec& r, te::ClipSlot& s, const juce::String& name, const juce::File& f, te::TimeDuration length)
        {
            auto c = te::insertWaveClip (s, name, f, { { te::TimePosition(), te::TimePosition() + length }, {} }, te::DeleteExistingClips::yes);
            r.clip = c.get();
            if (c != nullptr) settle (*c, f, r, length);
        }

        void settle (te::WaveAudioClip& c, const juce::File& f, const Rec& r, te::TimeDuration length)
        {
            same::placeAudio (c, f, 0.0, length.inSeconds(), 1.0, edit.tempoSequence.toTime (te::BeatPosition::fromBeats (r.startBeat)));
            c.setTimeStretchMode (te::TimeStretcher::rubberbandMelodic);
        }

        void insertNotes (Rec& r, te::ClipSlot& s, const juce::String& name, te::TimeDuration length)
        {
            auto c = te::insertMIDIClip (s, name, { te::TimePosition(), te::TimePosition() + length });
            r.clip = c.get();
            if (c != nullptr) midi::setLoop (*c, { 0.0, r.length.value_or (1.0) });
        }

        /** Notes and controllers, `seconds` from `zero`, in the clip's beats. A note still down at the end lasts to the end. */
        void writeNotes (te::MidiClip& c, const juce::MidiMessageSequence& from, const Rec& r, te::TimePosition zero, juce::UndoManager* um)
        {
            auto& ts = edit.tempoSequence;
            const auto t0 = ts.toTime (te::BeatPosition::fromBeats (r.startBeat));
            const double length = r.length.value_or (0.0);
            auto beatOf = [&] (double seconds) { return ts.toBeats (t0 + te::TimeDuration::fromSeconds (seconds - zero.inSeconds())).inBeats() - r.startBeat; };
            juce::MidiMessageSequence m (from);
            m.updateMatchedPairs();
            auto& list = c.getSequence();
            for (int i = 0; i < m.getNumEvents(); ++i)
            {
                const auto* e = m.getEventPointer (i);
                const auto& msg = e->message;
                double b = beatOf (msg.getTimeStamp());
                if (b < 0.0 && b > -0.06) b = 0.0;                        // played a hair before the bar: on it
                if (b < 0.0 || b >= length - 1.0e-6) continue;
                if (msg.isNoteOn())
                {
                    const double off = e->noteOffObject != nullptr ? beatOf (e->noteOffObject->message.getTimeStamp()) : length;
                    list.addNote (msg.getNoteNumber(), te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (std::max (1.0 / 64.0, std::min (off, length) - b)), msg.getVelocity(), 0, um);
                }
                else if (msg.isController())      list.addControllerEvent (te::BeatPosition::fromBeats (b), msg.getControllerNumber(), msg.getControllerValue() << 7, um);
                else if (msg.isPitchWheel())      list.addControllerEvent (te::BeatPosition::fromBeats (b), te::MidiControllerEvent::pitchWheelType, msg.getPitchWheelValue(), um);
                else if (msg.isChannelPressure()) list.addControllerEvent (te::BeatPosition::fromBeats (b), te::MidiControllerEvent::channelPressureType, msg.getChannelPressureValue() << 7, um);
            }
        }

        void launchIt (Rec& r, te::AudioTrack& t)
        {
            if (! r.startMono || ! r.length) return;
            const te::MonotonicBeat at { te::BeatPosition::fromBeats (*r.startMono + *r.length) };
            playSlots (t);
            stopTrack (t, at, r.clip.get());
            if (auto h = r.clip->getLaunchHandle()) h->play (at);
        }

        juce::String nameFor (te::AudioTrack& t) const
        {
            std::set<juce::String> taken;
            for (auto* c : t.getClips()) taken.insert (c->getName());
            for (auto* s : t.getClipSlotList().getClipSlots()) if (auto* c = s->getClip()) taken.insert (c->getName());
            for (int i = 1;; ++i) if (const auto n = t.getName() + " " + juce::String (i); taken.count (n) == 0) return n;
        }

        /** The engine has the whole of it: `at` as the inputs count, its start being where the sound begins. */
        te::Clip* placed (te::ClipSlot& s, const juce::File* f, const juce::MidiMessageSequence* m, te::TimeRange at)
        {
            auto* r = find (s.itemID);
            auto* t = dynamic_cast<te::AudioTrack*> (&s.track);
            if (r == nullptr || t == nullptr) return nullptr;
            const bool cutShort = ! r->length.has_value();                   // the session was stopped in the middle of it
            auto& ts = edit.tempoSequence;
            if (cutShort)
            {
                const auto from = ts.toTime (te::BeatPosition::fromBeats (r->startBeat));
                r->length = std::max (0.05, (ts.toBeats (from + at.getLength()) - te::BeatPosition::fromBeats (r->startBeat)).inBeats());
            }
            auto* um = &edit.getUndoManager();
            if (s.getClip() != nullptr && s.getClip() != r->clip.get()) return nullptr;
            if (r->clip == nullptr)
            {
                um->beginNewTransaction ("Record into Slot");
                if (f != nullptr) insertAudio (*r, s, nameFor (*t), *f, lengthTime (*r)); else insertNotes (*r, s, nameFor (*t), lengthTime (*r));
                if (m != nullptr) if (auto* c = dynamic_cast<te::MidiClip*> (r->clip.get())) { writeNotes (*c, *m, *r, te::TimePosition(), nullptr); finalNotes.insert (r->slot); }
                asOneStep (*r, s);
                if (r->clip == nullptr) return nullptr;
                if (! cutShort && edit.getTransport().isPlaying()) launchIt (*r, *t);
                return r->clip.get();
            }
            else if (s.getClip() == nullptr) return nullptr;                 // taken away meanwhile (Undo): not put back
            else if (f != nullptr)
            {
                Swap w;
                w.clip = r->clip; w.whole = *f; w.head = std::exchange (r->head, juce::File()); w.covered = r->covered;
                w.length = lengthTime (*r).inSeconds(); w.loop = *r->length; w.from = r->startMono.value_or (0.0) + *r->length;
                // (the file's own length in beats, as SameClip.h has it)
                w.beats = te::AudioFile (edit.engine, *f).getLength() * ts.getBeatsPerSecondAt (ts.toTime (te::BeatPosition::fromBeats (r->startBeat)));
                swaps.push_back (std::move (w));
            }
            else if (auto* c = dynamic_cast<te::MidiClip*> (r->clip.get()); c != nullptr && ! wrote (*r))
                c->getSequence().clear (nullptr);
            if (m != nullptr)
                if (auto* c = dynamic_cast<te::MidiClip*> (r->clip.get())) { writeNotes (*c, *m, *r, te::TimePosition(), nullptr); finalNotes.insert (r->slot); }
            return r->clip.get();
        }

        std::set<te::EditItemID> finalNotes;                             // slots that have had one input's finished notes: another's are added
        bool wrote (const Rec& r) const { return finalNotes.count (r.slot) > 0; }

        void finished (te::EditItemID id)
        {
            auto* r = find (id);
            if (r == nullptr || --r->waiting > 0) return;
            auto* s = te::findClipSlotForID (edit, id);
            // notes: none were played. The clip is there all the same, empty, and goes round
            if (! r->audio && r->clip == nullptr && s != nullptr && r->length && edit.getTransport().isPlaying()) makeClip (*r, true);
            if (r->head != juce::File()) { litter.push_back ({ r->head, juce::Time::getMillisecondCounter() }); }
            finalNotes.erase (id);
            recs.erase (std::remove_if (recs.begin(), recs.end(), [&] (const Rec& x) { return x.slot == id; }), recs.end());
        }

        // the session stopped: the engine ends every recording itself, and gives what there is to placed()
        void playbackContextChanged() override
        {
            if (edit.getTransport().getCurrentPlaybackContext() == nullptr) { recs.clear(); finalNotes.clear(); }
        }
        void recordingFinished (te::InputDeviceInstance&, te::EditItemID target, const juce::ReferenceCountedArray<te::Clip>&) override
        {
            // one that was asked to stop has its own word for it (askToStop), after this
            if (auto* r = find (target); r != nullptr && ! r->asked) finished (target);
        }

        JUCE_DECLARE_WEAK_REFERENCEABLE (SlotRecorder)
    };
}

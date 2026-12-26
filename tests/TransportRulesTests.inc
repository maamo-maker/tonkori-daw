// Included by EngineSelfTest.cpp. One rule for the transport (group 228): the owner, 23 Dec: Play starts where the cursor
// is, whether Loop is on or off; Record takes the loop from the cursor, each pass kept; Loop and Punch both on; a
// count-in is the click alone. Written before the code.
//
//   A track plays noise, so every sample names its own moment. The engine's own device is driven block by block: where the
//   playhead is, what is heard there, and what a second track recorded from the first are compared with that noise.

#include "model/TakeAbsorber.h"

namespace transportrulestest
{
    namespace rf = tonkori::recordfrom;
    using recordfromtest::settle;

    static constexpr double rate = 48000.0, sourceSeconds = 24.0;
    static constexpr int block = 512;

    inline te::TimePosition secs (double s) { return te::TimePosition::fromSeconds (s); }

    struct Desk
    {
        Desk (te::Engine& e, const juce::File& dir) : engine (e), hosted (e.getDeviceManager().getHostedAudioDeviceInterface())
        {
            edit = newEdit (engine, dir, "transportrules", 2);
            auto tracks = te::getAudioTracks (*edit);
            source = tracks[0]; source->setName ("Source");
            dest = tracks[1];   dest->setName ("Dest");
            juce::Random rng (228);
            noise.setSize (2, (int) (sourceSeconds * rate));
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (c, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.4f);
            const auto file = dir.getChildFile ("transportrules-noise.wav");
            writeWav (file, noise, rate, 32);
            source->insertWaveClip ("noise", file, { { te::TimePosition(), secs (sourceSeconds) }, {} }, false);
            rf::setSource (*dest, *source, rf::Tap::preFx, false, nullptr);
            recordfromtest::prepareDevice (engine, *edit);
        }

        te::TransportControl& transport() { return edit->getTransport(); }

        void loop (double from, double to, bool on)
        {
            transport().setLoopRange ({ secs (from), secs (to) });
            transport().looping = on;
        }

        struct Heard { std::vector<juce::int64> at; std::vector<float> out; };      // where each block played from, and what came out

        /** Plays blocks through the device, for so many seconds; keeps where the playhead was in each. */
        void run (double seconds, Heard* keep = nullptr)
        {
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            const int blocks = (int) std::ceil (seconds * rate / block);
            for (int b = 0; b < blocks; ++b)
            {
                buf.clear();
                hosted.processBlock (buf, midi);
                if (keep != nullptr)
                {
                    keep->at.push_back (std::llround (transport().getCurrentPlaybackContext()->getPosition().inSeconds() * rate));
                    keep->out.insert (keep->out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
                }
                if (b % 8 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }
        }

        /** Play from `from`, as the app starts it. */
        void play (double from)
        {
            settle (*edit);
            transport().setPosition (secs (from));
            transport().play (false);
        }
        void stop() { transport().stop (false, false); juce::MessageManager::getInstance()->runDispatchLoopUntil (30); }

        /** A take on the second track, started from `from` as the app starts one, `seconds` long: its clips as the engine
            hands them over, in order. */
        juce::ReferenceCountedArray<te::Clip> record (double from, double seconds, std::function<void()> begin = {}, Heard* keep = nullptr)
        {
            for (auto* c : dest->getClips()) c->removeFromParent();
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest)) in->setRecordingEnabled (dest->itemID, true);
            settle (*edit);
            transport().ensureContextAllocated();
            if (begin) begin();
            else { transport().setPosition (secs (from)); transport().record (false); }
            started = transport().isRecording();
            run (seconds, keep);
            struct Finished : te::TransportControl::Listener
            {
                void recordingFinished (te::InputDeviceInstance&, te::EditItemID, const juce::ReferenceCountedArray<te::Clip>& c) override { clips.addArray (c); }
                juce::ReferenceCountedArray<te::Clip> clips;
            } finished;
            transport().addListener (&finished);
            transport().stop (false, true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            transport().removeListener (&finished);
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest)) in->setRecordingEnabled (dest->itemID, false);
            return finished.clips;
        }

        /** (Its first 2 ms are left out: what starts in the middle of a sound fades in over them.)
            How far a recorded file, played from `from` seconds on the timeline, is from the noise that was there (dB), and its length. */
        std::pair<double, double> against (const juce::File& f, double from)
        {
            double r = 0;
            const auto got = readAll (f, r);
            const auto start = (int) std::llround (from * rate);
            double worst = 0;
            for (int i = 100; i < got.getNumSamples() && start + i < noise.getNumSamples(); ++i)
                worst = juce::jmax (worst, (double) std::abs (got.getSample (0, i) - noise.getSample (0, start + i)));
            late = 0;
            if (worst > 1.0e-4 && got.getNumSamples() > 8192)                  // where it is instead, within twelve seconds
                for (int lag = -(int) (rate * 12); lag <= (int) (rate * 12) && late == 0; ++lag)
                {
                    bool same = true;
                    for (int i = 5000; i < 5032 && same; ++i) same = start + i - lag >= 0 && start + i - lag < noise.getNumSamples() && std::abs (got.getSample (0, i) - noise.getSample (0, start + i - lag)) < 1.0e-4;
                    if (same) late = lag;
                }
            return { juce::Decibels::gainToDecibels (worst, -200.0), got.getNumSamples() / rate };
        }

        te::Engine& engine;
        te::HostedAudioDeviceInterface& hosted;
        std::unique_ptr<te::Edit> edit;
        te::AudioTrack* source = nullptr;
        te::AudioTrack* dest = nullptr;
        juce::AudioBuffer<float> noise;
        bool started = false;
        int late = 0;
    };

    /** Whether the blocks follow one another, going round [from, to) when they reach its end if `loops`; where they do not.
        (The engine plays a block the loop's end falls in as two, and says where the second began: the loop's start.) */
    inline juce::String broken (const std::vector<juce::int64>& at, double from, double to, bool loops)
    {
        const auto a = (juce::int64) std::llround (from * rate), b = (juce::int64) std::llround (to * rate);
        auto p = at.empty() ? 0 : at[0];
        for (size_t i = 1; i < at.size(); ++i)
        {
            const bool inLoop = loops && p < b;
            p += block;
            if (inLoop && p >= b) p = a + (p - b);
            const auto want = loops && p < b && p + block > b ? a : p;
            if (at[i] != want) return "block " + juce::String ((int) i) + " at " + juce::String ((double) at[i] / rate, 4) + " s, not " + juce::String ((double) want / rate, 4) + " s";
        }
        return {};
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        Desk d (engine, dir);
        auto& tc = d.transport();
        { d.play (0.0); d.run (0.5); d.stop(); }                          // a pass not checked: the first sets up its files and threads

        auto startsAt = [] (const Desk::Heard& h, double s) { return ! h.at.empty() && std::abs ((double) h.at.front() / rate - s) < 1.5 / rate; };
        auto first = [] (const Desk::Heard& h) { return h.at.empty() ? juce::String ("nowhere") : juce::String ((double) h.at.front() / rate, 4) + " s"; };

        // ---- Play starts at the cursor; the loop shapes the pass and does not move the start
        {
            d.loop (2.0, 4.0, true);
            Desk::Heard h;
            d.play (1.0); d.run (6.0, &h); d.stop();
            const auto b = broken (h.at, 2.0, 4.0, true);
            check (startsAt (h, 1.0) && b.isEmpty(), "Loop 2 to 4 s on, the cursor before it at 1 s: Play starts at the cursor (" + first (h) + "), plays into the loop and goes round" + (b.isEmpty() ? juce::String() : " (" + b + ")"));
        }
        {
            Desk::Heard h;
            d.play (3.0); d.run (4.0, &h); d.stop();
            const auto b = broken (h.at, 2.0, 4.0, true);
            check (startsAt (h, 3.0) && b.isEmpty(), "Loop on, the cursor inside it at 3 s: Play starts there (" + first (h) + ") and goes round" + (b.isEmpty() ? juce::String() : " (" + b + ")"));
        }
        {
            Desk::Heard h;
            d.play (5.0); d.run (3.0, &h); d.stop();
            const auto b = broken (h.at, 2.0, 4.0, false);
            check (startsAt (h, 5.0) && b.isEmpty(), "Loop on, the cursor after it at 5 s: Play starts there (" + first (h) + ") and plays on" + (b.isEmpty() ? juce::String() : " (" + b + ")"));
        }

        // ---- the loop switched, moved or left while playing never makes the playhead jump
        auto change = [&] (const juce::String& what, bool onAtFirst, double from, double before, std::function<void()> f, double after, double loopFrom, double loopTo, bool loopsAfter)
        {
            d.loop (2.0, 4.0, onAtFirst);
            Desk::Heard h;
            d.play (from);
            d.run (before, &h);
            f();
            const auto firstPart = h.at.size();
            d.run (after, &h);
            d.stop();
            std::vector<juce::int64> rest (h.at.begin() + (long) firstPart - 1, h.at.end());
            const auto b = broken (rest, loopFrom, loopTo, loopsAfter);
            // and the sound: what is heard is the noise at the playhead, block after block, with no gap or fade in it
            double worst = 0;
            const auto pan = [&]
            {
                double num = 0, den = 0;
                for (size_t i = 8; i < 24 && i < h.at.size(); ++i)
                    for (int k = 0; k < block; ++k) { const double n = d.noise.getSample (0, (int) h.at[i] + k); num += n * h.out[i * block + (size_t) k]; den += n * n; }
                return den > 0 ? num / den : 1.0;
            }();
            const auto wrapAt = (juce::int64) std::llround (loopTo * rate), wrapTo = (juce::int64) std::llround (loopFrom * rate);
            for (size_t i = 8; i < h.at.size(); ++i)
                for (int k = 0; k < block; ++k)
                {
                    auto p = h.at[i] + k;
                    if (loopsAfter && i >= firstPart && h.at[i] < wrapAt && p >= wrapAt) continue;          // (the wrap is group 236's)
                    juce::ignoreUnused (wrapTo);
                    if (loopsAfter && i >= firstPart && h.at[i] - wrapTo < block && h.at[i] >= wrapTo) continue;
                    if (p < d.noise.getNumSamples()) worst = juce::jmax (worst, std::abs (h.out[i * block + (size_t) k] - pan * d.noise.getSample (0, (int) p)));
                }
            const double db = juce::Decibels::gainToDecibels (worst, -200.0);
            check (b.isEmpty() && db < -60.0, "While playing, " + what + ": the playhead carries on and so does the sound (largest difference " + juce::String (db, 1) + " dB"
                                                + (b.isEmpty() ? juce::String() : "; " + b) + ")");
        };
        change ("Loop turned on after its end", false, 5.0, 0.6, [&] { tc.looping = true; }, 1.2, 2.0, 4.0, false);
        change ("Loop turned on before its start: it rolls in and goes round", false, 1.0, 0.6, [&] { tc.looping = true; }, 3.6, 2.0, 4.0, true);
        change ("Loop turned off inside it: it plays past the end", true, 3.0, 0.4, [&] { tc.looping = false; }, 1.4, 2.0, 4.0, false);
        change ("the loop moved behind the playhead", true, 3.0, 0.4, [&] { tc.setLoopRange ({ secs (0.0), secs (2.0) }); }, 1.4, 0.0, 2.0, false);
        change ("the loop moved ahead of the playhead: it rolls in", true, 3.0, 0.4, [&] { tc.setLoopRange ({ secs (4.0), secs (5.0) }); }, 2.6, 4.0, 5.0, true);

        // ---- a jump goes where it is sent, Loop on or off
        for (double to : { 5.0, 1.0, 2.5 })
        {
            d.loop (2.0, 4.0, true);
            d.play (3.0);
            d.run (0.3);
            tc.setPosition (secs (to));
            Desk::Heard h;
            d.run (3.6, &h);
            d.stop();
            size_t landed = 0;
            for (; landed < h.at.size() && landed < 4; ++landed) if (std::abs (h.at[landed] - (juce::int64) std::llround (to * rate)) <= 1) break;
            std::vector<juce::int64> rest (h.at.begin() + (long) juce::jmin (landed, h.at.size()), h.at.end());
            const auto b = broken (rest, 2.0, 4.0, to < 4.0);
            check (landed < 4 && b.isEmpty(), "Playing round a loop from 2 to 4 s, a jump to " + juce::String (to, 1) + " s lands there" + (to >= 4.0 ? " and plays on" : to < 2.0 ? " and rolls in" : " and goes round")
                                               + (landed < 4 ? juce::String() : " (it did not)") + (b.isEmpty() ? juce::String() : " (" + b + ")"));
        }

        // ---- Record with Loop on: from the cursor, every pass kept, each in its place, sample for sample
        auto files = [] (te::Clip* c)
        {
            juce::Array<juce::File> f;
            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
            {
                for (auto& pass : tonkori::takes::loopPasses (*w)) f.add (pass);
                if (f.isEmpty()) f.add (w->getAudioFile().getFile());
            }
            return f;
        };
        struct Want { double from, length; };
        auto passes = [&] (const juce::ReferenceCountedArray<te::Clip>& clips, const std::vector<Want>& want, const juce::String& what)
        {
            juce::StringArray got;
            size_t n = 0;
            bool ok = d.started;
            for (auto* c : clips)
            {
                const double at = c->getPosition().getStart().inSeconds() - c->getPosition().getOffset().inSeconds();
                for (auto& f : files (c))
                {
                    const auto [db, length] = d.against (f, at);
                    got.add (juce::String (at, 3) + " s, " + juce::String (length, 2) + " s long, " + juce::String (db, 0) + " dB" + (d.late != 0 ? ", " + juce::String (d.late) + " samples late" : juce::String()));
                    ok = ok && n < want.size() && std::abs (at - want[n].from) < 1.5 / rate && std::abs (length - want[n].length) < 0.03 && db < -100.0;
                    ++n;
                }
            }
            check (ok && n == want.size(), what + " (" + (d.started ? got.joinIntoString ("; ") : juce::String ("it did not record")) + ")");
        };
        d.loop (2.0, 5.0, true);
        passes (d.record (4.0, 8.5), { { 4.0, 1.0 }, { 2.0, 3.0 }, { 2.0, 3.0 }, { 2.0, 1.5 } },
                "Record with Loop on from 2 to 5 s, the cursor inside it at 4 s: the first pass runs from the cursor to the loop's end, each later one is the loop, each the source sample for sample");
        passes (d.record (1.0, 7.5), { { 1.0, 4.0 }, { 2.0, 3.0 }, { 2.0, 0.5 } },
                "Record with Loop on, the cursor before it at 1 s: it records from the cursor, into the loop, and round");
        passes (d.record (2.0, 6.5), { { 2.0, 3.0 }, { 2.0, 3.0 }, { 2.0, 0.5 } }, "Record with Loop on from its very start: whole passes, as before");
        passes (d.record (3.0, 1.0), { { 3.0, 1.0 } }, "Record with Loop on, stopped inside the first pass: one take");
        passes (d.record (6.0, 1.0), { { 6.0, 1.0 } }, "Record with Loop on, the cursor after it at 6 s: it records there, straight on");
        {
            // pressed while playing, Loop off: what was there before the press is not in the take, and the rest is in its place
            d.loop (2.0, 5.0, false);
            auto clips = d.record (0.0, 2.0, [&] { tc.setPosition (secs (6.0)); tc.play (false); d.run (1.0); tc.record (false); });
            const double start = clips.isEmpty() ? -1.0 : clips.getFirst()->getPosition().getStart().inSeconds();
            passes (clips, { { start, 2.0 } }, "Record pressed while playing, Loop off");
            d.loop (2.0, 5.0, true);
        }
        {
            // pressed while the loop is going round (its third time): the take begins where the playhead was
            double at = 0.0;
            auto clips = d.record (0.0, 4.0, [&]
            {
                tc.setPosition (secs (2.0));
                tc.play (false);
                d.run (7.0);
                at = tc.getCurrentPlaybackContext()->getPosition().inSeconds();
                tc.record (false);
            });
            const double start = clips.isEmpty() ? -1.0 : clips[0]->getPosition().getStart().inSeconds();
            passes (clips, { { start, 5.0 - start }, { 2.0, 4.0 - (5.0 - start) } },
                    "Record pressed in the loop's third time round, at " + juce::String (at, 2) + " s: the first pass runs from there to the loop's end, the next from its start");
            check (std::abs (start - at) < 0.05, "Record pressed while looping: the take begins where the playhead was (" + juce::String (start, 3) + " s, " + juce::String (at, 3) + " s)");
        }

        // ---- Loop and Punch both on: only the loop range is written, pass after pass
        {
            d.edit->recordingPunchInOut = true;
            Desk::Heard h;
            auto clips = d.record (1.0, 8.5, {}, &h);
            passes (clips, { { 2.0, 3.0 }, { 2.0, 3.0 }, { 2.0, 1.5 } }, "Record with Loop and Punch both on, the cursor before the range: nothing before it is written, then every pass");
            check (startsAt (h, 1.0), "Record with Loop and Punch both on: playing starts at the cursor (" + first (h) + ")");
            d.edit->recordingPunchInOut = false;
        }

        // ---- the passes on take lanes: each on its own, the last whole one on the main lane
        {
            tonkori::takes::Absorber absorber (*d.edit);
            auto clips = d.record (4.0, 8.5);                              // 4 to 5 s, twice the loop, and 1.5 s of it
            absorber.flush();
            juce::StringArray lanes, main, files_;
            bool right = true;
            const std::vector<Want> want { { 4.0, 1.0 }, { 2.0, 3.0 }, { 2.0, 3.0 }, { 2.0, 1.5 } };
            const int n = tonkori::takes::numLanes (*d.dest);
            for (int l = 1; l <= n; ++l)
                for (auto* c : tonkori::takes::clipsOnLane (*d.dest, l))
                {
                    const auto p = c->getPosition();
                    const double db = d.against (dynamic_cast<te::WaveAudioClip*> (c)->getAudioFile().getFile(), p.getStart().inSeconds()).first;
                    lanes.add (juce::String (p.getStart().inSeconds(), 2) + " to " + juce::String (p.getEnd().inSeconds(), 2) + ", " + juce::String (db, 0) + " dB");
                    files_.addIfNotAlreadyThere (dynamic_cast<te::WaveAudioClip*> (c)->getAudioFile().getFile().getFullPathName());
                    right = right && db < -100.0 && (size_t) (l - 1) < want.size() && std::abs (p.getStart().inSeconds() - want[(size_t) l - 1].from) < 0.001
                                  && std::abs (p.getLength().inSeconds() - want[(size_t) l - 1].length) < 0.03;
                }
            double worst = -200.0;
            for (auto* c : tonkori::takes::clipsOnLane (*d.dest, 0))
            {
                const auto p = c->getPosition();
                main.add (juce::String (p.getStart().inSeconds(), 2) + " to " + juce::String (p.getEnd().inSeconds(), 2));
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) worst = juce::jmax (worst, d.against (w->getAudioFile().getFile(), p.getStart().inSeconds()).first, std::abs (d.against (w->getAudioFile().getFile(), p.getStart().inSeconds()).second - 3.0) < 0.03 ? -200.0 : 0.0);
            }
            check (right && n == 4 && files_.size() == 4, "A loop recording from the cursor on take lanes: each pass its own, with its own sound (" + lanes.joinIntoString ("; ") + ")");
            check (main.size() == 1 && worst < -100.0, "A loop recording on the main lane: the last whole pass, not the cut-off one after it (" + main.joinIntoString ("; ") + ")");
            tonkori::takes::Absorber none (*d.edit);
            for (auto* c : d.dest->getClips()) c->removeFromParent();
        }

        // ---- MIDI round the loop: a note names its own moment by its pitch
        {
            d.edit->ensureNumberOfAudioTracks (4);
            auto tracks = te::getAudioTracks (*d.edit);
            auto* from = tracks[2]; from->setName ("Notes");
            auto* to = tracks[3];   to->setName ("Notes taken");
            auto clip = from->insertMIDIClip ({ te::TimePosition(), secs (12.0) }, nullptr);
            for (int k = 0; k < 24; ++k)
                clip->getSequence().addNote (36 + k, te::BeatPosition::fromBeats (k + 0.25), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
            rf::setSource (*to, *from, rf::Tap::preFx, true, nullptr);
            d.loop (2.0, 5.0, true);
            auto* wave = d.dest;
            d.dest = to;
            for (const auto& [cursor, wantFirst] : std::vector<std::pair<double, double>> { { 4.0, 2.0 }, { 1.0, 1.0 } })
            {
                auto clips = d.record (cursor, cursor < 2.0 ? 7.5 : 7.5);
                int notes = 0, wrong = 0;
                juce::StringArray where;
                auto look = [&] (te::MidiClip& c, te::MidiList& list)
                {
                    const double start = c.getPosition().getStartOfSource().inSeconds();
                    where.add (juce::String (c.getPosition().getStart().inSeconds(), 2) + " to " + juce::String (c.getPosition().getEnd().inSeconds(), 2) + ": " + juce::String (list.getNumNotes()) + " notes");
                    for (auto* n : list.getNotes())
                    {
                        ++notes;
                        const double at = start + n->getStartBeat().inBeats() * 0.5, want = (n->getNoteNumber() - 36 + 0.25) * 0.5;
                        if (std::abs (at - want) > 0.012) ++wrong;
                    }
                };
                for (auto* c : clips)
                    if (auto* m = dynamic_cast<te::MidiClip*> (c))
                    {
                        if (m->getNumTakes (true) > 1) for (int i = 0; i < m->getNumTakes (true); ++i) { if (auto* l = m->getTakeSequence (i)) look (*m, *l); }
                        else look (*m, m->getSequence());
                    }
                const double first = clips.isEmpty() ? -1.0 : clips.getFirst()->getPosition().getStart().inSeconds();
                // 7.5 s: two notes a second, less those the cursor and the stop fall on
                check (d.started && wrong == 0 && notes >= 13 && std::abs (first - wantFirst) < 0.001,
                       "MIDI recorded with Loop on from 2 to 5 s, the cursor at " + juce::String (cursor, 0) + " s: every note of every pass is kept, in its place (" + where.joinIntoString ("; ") + "; "
                         + juce::String (notes) + " notes, " + juce::String (wrong) + " out of place)");
            }
            d.dest = wave;
            from->state.setProperty (te::IDs::mute, true, nullptr);
        }

        // ---- a count-in is the click alone
        {
            d.loop (2.0, 5.0, false);
            d.edit->setCountInMode (te::Edit::CountIn::oneBar);
            settle (*d.edit);
            Desk::Heard h;
            auto clips = d.record (4.0, 3.5, {}, &h);                      // a bar is 2 s at 120 bpm
            double before = 0, after = 0;
            int looked = 0;
            for (size_t i = 0; i < h.at.size(); ++i)
            {
                const double t = (double) h.at[i] / rate, beat = t * 2.0, into = beat - std::floor (beat);
                double peak = 0;
                for (int k = 0; k < block; ++k) peak = juce::jmax (peak, (double) std::abs (h.out[i * block + (size_t) k]));
                if (t + 0.012 < 4.0 && into > 0.4 && into < 0.95) { before = juce::jmax (before, peak); ++looked; }        // between the clicks
                if (t > 4.05 && t < 4.4) after = juce::jmax (after, peak);
            }
            check (looked > 20 && before < 3.2e-5 && after > 0.1, "Count-in: the session is silent while it counts, only the click is heard, and it plays from the cursor on (between the clicks "
                                                                    + juce::String (juce::Decibels::gainToDecibels (before, -200.0), 0) + " dB, after the cursor " + juce::String (juce::Decibels::gainToDecibels (after, -200.0), 0) + " dB)");
            passes (clips, { { 4.0, 1.25 } }, "Count-in: the take still begins at the cursor");
            d.edit->setCountInMode (te::Edit::CountIn::none);
            settle (*d.edit);
        }
    }
}

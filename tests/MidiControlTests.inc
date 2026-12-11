// Lane D, Build 52 part: MIDI learn and MIDI clock out. Group 103.
//   MIDI learn: the parser (7-bit and 14-bit CC, NRPN, pitch bend, notes), learning (which control, which mode),
//   the value maths (ranges, relative encoders, toggles, pick-up), the map and its file form; then on an Edit of
//   the test's own: learning by touching a fader or a plug-in parameter, a mapped control taken from the tracks,
//   one undo step per move, mute by a pad, the mappings saved with the session and reopened, a deleted target.
//   MIDI clock out: the clock for a block, against the tempo map: 24 per quarter note, each at its own time within
//   a sample; Start, Continue and Song Position; tempo changes and ramps; loops; the offset; 6/8; stopping.

#include "../src/midi/ControllerMap.h"
#include "../src/midi/MidiLearn.h"
#include "../src/sync/MidiClock.h"

namespace midicontroltest
{
    namespace mc = tonkori::midictl;
    namespace ck = tonkori::sync::clock;

    inline std::vector<mc::Event> parse (mc::Parser& p, const juce::String& input, std::initializer_list<juce::MidiMessage> messages)
    {
        std::vector<mc::Event> out;
        for (auto& m : messages)
            p.feed (input, m, [&out] (const mc::Event& e) { out.push_back (e); });
        return out;
    }

    inline const mc::Event* firstOf (const std::vector<mc::Event>& events, mc::Kind k)
    {
        for (auto& e : events) if (e.control.kind == k) return &e;
        return nullptr;
    }

    inline juce::MidiMessage cc (int ch, int n, int v) { return juce::MidiMessage::controllerEvent (ch, n, v); }

    //==============================================================================
    inline void parserTests()
    {
        mc::Parser p;
        {
            auto e = parse (p, "Keys", { cc (2, 7, 100) });
            auto* c = firstOf (e, mc::Kind::cc7);
            check (c != nullptr && c->control.channel == 2 && c->control.number == 7 && c->raw == 100 && c->control.input == "Keys" && c->type == mc::Event::Type::value,
                   "MIDI learn parser: CC 7 on channel 2, value 100, from Keys, is a 7-bit controller event");
        }
        {
            auto a = parse (p, "Keys", { cc (1, 1, 64) });
            auto b = parse (p, "Keys", { cc (1, 33, 5) });
            auto* msb = firstOf (a, mc::Kind::cc14);
            auto* lsb = firstOf (b, mc::Kind::cc14);
            check (msb != nullptr && lsb != nullptr && msb->control.number == 1 && lsb->control.number == 1
                   && msb->raw == 64 * 128 && lsb->raw == 64 * 128 + 5,
                   "MIDI learn parser: CC 1 then CC 33 read as one 14-bit controller (the MSB alone sets the LSB to 0, as the MIDI spec says)");
        }
        {
            auto e = parse (p, "Keys", { cc (3, 99, 1), cc (3, 98, 2), cc (3, 6, 64), cc (3, 38, 5) });
            int nrpn = 0, plain = 0, last = -1, number = -1;
            for (auto& x : e)
            {
                if (x.control.kind == mc::Kind::nrpn) { ++nrpn; last = x.raw; number = x.control.number; }
                else ++plain;
            }
            check (nrpn == 2 && plain == 0 && number == 130 && last == 64 * 128 + 5,
                   "MIDI learn parser: NRPN 130 (99 = 1, 98 = 2) with data 64 and 5 is a 14-bit NRPN event, and its selection and data CCs are no controls of their own");
            auto inc = parse (p, "Keys", { cc (3, 96, 0) });
            auto dec = parse (p, "Keys", { cc (3, 97, 0) });
            check (inc.size() == 1 && inc[0].type == mc::Event::Type::delta && inc[0].delta == 1 && dec.size() == 1 && dec[0].delta == -1 && dec[0].control.number == 130,
                   "MIDI learn parser: NRPN increment and decrement are steps of +1 and -1 on the selected NRPN");
            auto rpn = parse (p, "Keys", { cc (3, 101, 0), cc (3, 100, 0), cc (3, 6, 12) });
            check (rpn.empty(), "MIDI learn parser: an RPN (pitch-bend range) is no control");
        }
        {
            auto e = parse (p, "Keys", { juce::MidiMessage::pitchWheel (4, 8192) });
            check (e.size() == 1 && e[0].control.kind == mc::Kind::pitchBend && e[0].raw == 8192 && e[0].control.channel == 4,
                   "MIDI learn parser: pitch bend is a 14-bit controller per channel");
        }
        {
            auto on = parse (p, "Pads", { juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100) });
            auto zero = parse (p, "Pads", { juce::MidiMessage::noteOn (10, 36, (juce::uint8) 0) });
            auto off = parse (p, "Pads", { juce::MidiMessage::noteOff (10, 36) });
            check (on.size() == 1 && on[0].type == mc::Event::Type::press && on[0].control.kind == mc::Kind::note && on[0].control.number == 36
                   && zero.size() == 1 && zero[0].type == mc::Event::Type::release && off.size() == 1 && off[0].type == mc::Event::Type::release,
                   "MIDI learn parser: note on is a press; note off, and note on at velocity 0, are a release");
        }
        {
            auto e = parse (p, "Keys", { juce::MidiMessage::midiClock(), juce::MidiMessage::programChange (1, 4), juce::MidiMessage::channelPressureChange (1, 30) });
            check (e.empty(), "MIDI learn parser: clock, program change and aftertouch are no controls");
        }
    }

    //==============================================================================
    inline mc::Proposal learnFrom (std::initializer_list<juce::MidiMessage> messages, const juce::String& input = "Keys")
    {
        mc::Parser p;
        mc::Learner l;
        std::optional<mc::Proposal> got;
        for (auto& m : messages)
            p.feed (input, m, [&] (const mc::Event& e) { if (auto r = l.feed (e)) got = r; });
        return got.value_or (mc::Proposal {});
    }

    inline void learnerTests()
    {
        auto a = learnFrom ({ cc (1, 7, 64) });
        check (a.valid && a.control.kind == mc::Kind::cc7 && a.control.number == 7 && a.control.channel == 1 && a.control.input == "Keys" && a.mode == mc::Mode::absolute,
               "MIDI learn: one move of CC 7 learns a 7-bit absolute control on that input and channel");
        auto b = learnFrom ({ cc (1, 1, 64), cc (1, 33, 3), cc (1, 1, 65), cc (1, 33, 9) });
        check (b.valid && b.control.kind == mc::Kind::cc14 && b.control.number == 1, "MIDI learn: CC 1 with CC 33 learns one 14-bit control");
        check (learnFrom ({ cc (1, 20, 1), cc (1, 20, 1), cc (1, 20, 1) }).mode == mc::Mode::relativeTwos, "MIDI learn: 1, 1, 1 is a relative encoder (two's complement)");
        check (learnFrom ({ cc (1, 20, 127), cc (1, 20, 127), cc (1, 20, 1) }).mode == mc::Mode::relativeTwos, "MIDI learn: 127, 127, 1 is relative, two's complement");
        check (learnFrom ({ cc (1, 20, 65), cc (1, 20, 65), cc (1, 20, 1) }).mode == mc::Mode::relativeSigned, "MIDI learn: 65, 65, 1 is relative, signed bit");
        check (learnFrom ({ cc (1, 20, 63), cc (1, 20, 63), cc (1, 20, 65) }).mode == mc::Mode::relativeOffset, "MIDI learn: 63, 63, 65 is relative, offset from 64");
        check (learnFrom ({ cc (1, 20, 10), cc (1, 20, 11), cc (1, 20, 12), cc (1, 20, 13) }).mode == mc::Mode::absolute, "MIDI learn: a knob turning 10, 11, 12, 13 stays absolute");
        check (learnFrom ({ cc (1, 64, 127), cc (1, 64, 0), cc (1, 64, 127) }).mode == mc::Mode::toggle, "MIDI learn: a button sending only 127 and 0 learns as a toggle");
        auto n = learnFrom ({ juce::MidiMessage::noteOn (10, 36, (juce::uint8) 90), juce::MidiMessage::noteOff (10, 36) }, "Pads");
        check (n.valid && n.control.kind == mc::Kind::note && n.control.number == 36 && n.control.channel == 10 && n.mode == mc::Mode::toggle,
               "MIDI learn: a pad (note 36, channel 10) learns as a toggle");
        auto r = learnFrom ({ cc (2, 99, 0), cc (2, 98, 7), cc (2, 6, 10), cc (2, 38, 0) });
        check (r.valid && r.control.kind == mc::Kind::nrpn && r.control.number == 7 && r.mode == mc::Mode::absolute, "MIDI learn: an NRPN learns as one 14-bit control");
        auto pb = learnFrom ({ juce::MidiMessage::pitchWheel (1, 9000) });
        check (pb.valid && pb.control.kind == mc::Kind::pitchBend && pb.mode == mc::Mode::absolute, "MIDI learn: pitch bend learns as an absolute 14-bit control");
        auto last = learnFrom ({ cc (1, 7, 64), cc (1, 7, 65), cc (1, 10, 30) });
        check (last.control.number == 10, "MIDI learn: when a second control moves, the last one moved is the one learnt");
    }

    //==============================================================================
    inline mc::Event valueEvent (mc::Kind k, int raw) { mc::Event e; e.control.kind = k; e.type = mc::Event::Type::value; e.raw = raw; return e; }
    inline mc::Event pressEvent (bool down) { mc::Event e; e.control.kind = mc::Kind::note; e.type = down ? mc::Event::Type::press : mc::Event::Type::release; e.raw = down ? 100 : 0; return e; }

    inline void valueTests()
    {
        mc::Mapping m;
        m.control.kind = mc::Kind::cc7;
        m.pickup = false;
        mc::Follow f;
        auto apply = [&] (const mc::Event& e, double current) { return mc::apply (m, f, e, current); };

        check (apply (valueEvent (mc::Kind::cc7, 127), 0.3) == 1.0 && apply (valueEvent (mc::Kind::cc7, 0), 0.3) == 0.0
               && std::abs (*apply (valueEvent (mc::Kind::cc7, 64), 0.3) - 64.0 / 127.0) < 1e-12,
               "MIDI learn values: 7-bit absolute, 0 to 127 over the whole range (64 is 64/127)");
        m.min = 0.25; m.max = 0.75; m.invert = true;
        check (std::abs (*apply (valueEvent (mc::Kind::cc7, 127), 0.5) - 0.25) < 1e-12 && std::abs (*apply (valueEvent (mc::Kind::cc7, 0), 0.5) - 0.75) < 1e-12,
               "MIDI learn values: a range of 0.25 to 0.75, inverted");
        m.min = 0; m.max = 1; m.invert = false; m.control.kind = mc::Kind::cc14;
        const auto x = *apply (valueEvent (mc::Kind::cc14, 8192), 0.0), y = *apply (valueEvent (mc::Kind::cc14, 8193), 0.0);
        check (std::abs (x - 8192.0 / 16383.0) < 1e-12 && std::abs ((y - x) - 1.0 / 16383.0) < 1e-12, "MIDI learn values: 14-bit absolute has 16384 steps (8192 is 8192/16383)");

        m.control.kind = mc::Kind::cc7;
        m.mode = mc::Mode::relativeTwos;
        const double step = 1.0 / 128.0;
        check (std::abs (*apply (valueEvent (mc::Kind::cc7, 1), 0.5) - (0.5 + step)) < 1e-12 && std::abs (*apply (valueEvent (mc::Kind::cc7, 127), 0.5) - (0.5 - step)) < 1e-12
               && std::abs (*apply (valueEvent (mc::Kind::cc7, 3), 0.5) - (0.5 + 3 * step)) < 1e-12,
               "MIDI learn values: relative, two's complement: 1 is one step up (1/128 of the range), 127 one down, 3 three up");
        m.mode = mc::Mode::relativeSigned;
        check (std::abs (*apply (valueEvent (mc::Kind::cc7, 65), 0.5) - (0.5 - step)) < 1e-12, "MIDI learn values: relative, signed bit: 65 is one step down");
        m.mode = mc::Mode::relativeOffset;
        check (std::abs (*apply (valueEvent (mc::Kind::cc7, 63), 0.5) - (0.5 - step)) < 1e-12 && std::abs (*apply (valueEvent (mc::Kind::cc7, 66), 0.5) - (0.5 + 2 * step)) < 1e-12,
               "MIDI learn values: relative, offset: 63 is one step down, 66 two up");
        m.mode = mc::Mode::relativeTwos;
        check (*apply (valueEvent (mc::Kind::cc7, 10), 0.99) == 1.0 && *apply (valueEvent (mc::Kind::cc7, 120), 0.01) == 0.0, "MIDI learn values: relative steps stop at the ends of the range");

        m.mode = mc::Mode::toggle;
        f = {};
        auto t1 = apply (valueEvent (mc::Kind::cc7, 127), 0.0);
        auto t2 = apply (valueEvent (mc::Kind::cc7, 127), 1.0);
        auto t3 = apply (valueEvent (mc::Kind::cc7, 0), 1.0);
        auto t4 = apply (valueEvent (mc::Kind::cc7, 127), 1.0);
        check (t1 == 1.0 && ! t2 && ! t3 && t4 == 0.0, "MIDI learn values: toggle flips on each press (a rise to 64 or more), not on a held value or a release");
        m.control.kind = mc::Kind::note;
        f = {};
        check (apply (pressEvent (true), 0.0) == 1.0 && ! apply (pressEvent (false), 1.0) && apply (pressEvent (true), 1.0) == 0.0, "MIDI learn values: a pad toggles on each press");
        m.mode = mc::Mode::momentary;
        check (apply (pressEvent (true), 0.0) == 1.0 && apply (pressEvent (false), 1.0) == 0.0, "MIDI learn values: momentary is on while held");

        // pick-up: an absolute control doesn't make the parameter jump
        m = {};
        m.control.kind = mc::Kind::cc7;
        f = {};
        double p = 0.5;
        auto move = [&] (int v) { if (auto r = mc::apply (m, f, valueEvent (mc::Kind::cc7, v), p)) { p = *r; return true; } return false; };
        const bool held = ! move (13) && ! move (25) && ! move (57);
        const bool caught = move (70) && std::abs (p - 70.0 / 127.0) < 1e-12 && move (80) && std::abs (p - 80.0 / 127.0) < 1e-12;
        p = 0.9;                                   // the fader moved by the mouse
        const bool letGo = ! move (85) && ! move (90) && move (116) && std::abs (p - 116.0 / 127.0) < 1e-12;
        check (held && caught && letGo, "MIDI learn values: pick-up: the parameter waits until the control passes it, and again after the mouse moves it");
    }

    //==============================================================================
    inline void mapTests()
    {
        mc::ControllerMap map;
        mc::Mapping a;
        a.control = { "Keys", 1, mc::Kind::cc7, 7 };
        a.target = { mc::Target::Type::parameter, "1001", "1002", "volume", {}, "Audio 1: Volume" };
        a.mode = mc::Mode::absolute; a.min = 0.1; a.max = 0.9; a.invert = true; a.pickup = false;
        mc::Mapping b;
        b.control = { "", 0, mc::Kind::note, 36 };
        b.target = { mc::Target::Type::mute, "1003", {}, {}, {}, "Audio 2: Mute" };
        b.mode = mc::Mode::toggle;
        map.set (a);
        map.set (b);

        mc::Event e; e.control = { "Pads", 1, mc::Kind::cc7, 7 }; e.type = mc::Event::Type::value;
        mc::Event g; g.control = { "Keys", 1, mc::Kind::cc7, 7 }; g.type = mc::Event::Type::value;
        mc::Event n; n.control = { "Pads", 10, mc::Kind::note, 36 }; n.type = mc::Event::Type::press;
        check (map.find (e).empty() && map.find (g).size() == 1 && map.find (n).size() == 1,
               "MIDI learn map: a control learnt on Keys doesn't answer the same CC from Pads; one set to any input and channel answers every one");

        mc::Mapping c = a;
        c.target.param = "pan"; c.target.name = "Audio 1: Pan";
        map.set (c);
        check (map.size() == 2 && map.find (g).size() == 1 && map.mappings()[(size_t) map.find (g)[0]].target.param == "pan",
               "MIDI learn map: learning a control again moves it to the new target (one control, one target)");

        auto tree = map.toValueTree();
        mc::ControllerMap back;
        back.fromValueTree (tree);
        bool same = back.size() == map.size();
        for (int i = 0; same && i < map.size(); ++i)
            same = back.mappings()[(size_t) i] == map.mappings()[(size_t) i];
        check (same && tree.hasType ("TKMIDIMAP") && (int) tree["schema"] == 1, "MIDI learn map: every field survives its session form (TKMIDIMAP, schema 1)");
    }

    //==============================================================================
    inline void learnInEditTests (te::Engine& engine, const juce::File& dir)
    {
        auto file = dir.getChildFile ("midilearn.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        auto tracks = te::getAudioTracks (*edit);
        auto* t1 = tracks[0];
        auto* t2 = tracks[1];
        t1->setName ("Lead");
        t2->setName ("Bass");
        auto lowPass = edit->getPluginCache().createNewPlugin (te::LowPassPlugin::xmlTypeName, {});
        t1->pluginList.insertPlugin (lowPass, 0, nullptr);
        auto* cutoff = lowPass->getAutomatableParameterByID ("frequency").get();
        lowPass = nullptr;                                 // the track holds it (nothing may outlive the Edit)
        auto* vol = t1->getVolumePlugin()->volParam.get();

        mc::MidiLearn learn;
        learn.setEdit (edit.get());
        check (te::MidiInputDevice::controlFilter().load() != nullptr, "MIDI learn: the engine's MIDI inputs ask MIDI learn first (patch 0018 filter installed)");

        // learn: touch the fader, then move the knob
        learn.setLearning (true);
        vol->setNormalisedParameter (0.4f, juce::sendNotification);
        const bool takenWhileLearning = learn.handle ("Test Keys", cc (1, 7, 64));
        learn.processPending();
        const auto* m1 = learn.map().findTarget (mc::MidiLearn::targetFor (*vol));
        check (takenWhileLearning && m1 != nullptr && m1->control.kind == mc::Kind::cc7 && m1->control.number == 7 && m1->control.input == "Test Keys"
               && std::abs (vol->getCurrentNormalisedValue() - 0.4f) < 1e-6f,
               "MIDI learn in a session: touch Lead's fader, move CC 7: mapped (and learning moves nothing)");

        // the other way round: move the knob, then touch the plug-in's parameter
        learn.handle ("Test Keys", cc (1, 74, 30));
        learn.processPending();
        cutoff->setNormalisedParameter (0.5f, juce::sendNotification);
        learn.processPending();
        const auto* m2 = learn.map().findTarget (mc::MidiLearn::targetFor (*cutoff));
        check (m2 != nullptr && m2->control.number == 74, "MIDI learn in a session: move CC 74 first, then touch the plug-in's cutoff: mapped");

        // a pad to mute
        t2->setMute (true);
        learn.handle ("Test Pads", juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100));
        learn.handle ("Test Pads", juce::MidiMessage::noteOff (10, 36));
        learn.processPending();
        const auto* m3 = learn.map().findTarget ({ mc::Target::Type::mute, t2->itemID.toString(), {}, {}, {}, {} });
        check (m3 != nullptr && m3->control.kind == mc::Kind::note && m3->mode == mc::Mode::toggle, "MIDI learn in a session: click Bass's mute, hit pad 36: mapped as a toggle");
        learn.setLearning (false);
        t2->setMute (false);

        // play the controls
        check (! learn.handle ("Test Keys", cc (1, 10, 50)) && ! learn.handle ("Test Keys", juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)),
               "MIDI learn: controls that aren't mapped, and notes, go on to the tracks");
        edit->getUndoManager().beginNewTransaction();
        const float before = vol->getCurrentNormalisedValue();
        bool allTaken = true;
        for (int v = 40; v <= 127; v += 3) allTaken = learn.handle ("Test Keys", cc (1, 7, v)) && allTaken;
        allTaken = learn.handle ("Test Keys", cc (1, 7, 127)) && allTaken;
        learn.processPending();
        learn.endGestures();
        check (allTaken && std::abs (vol->getCurrentNormalisedValue() - 1.0f) < 1e-6f,
               "MIDI learn: CC 7 swept up takes Lead's fader with it (picked up on the way) to the top; every message taken from the tracks");
        check (learn.gesturesBegun() == 1 && learn.gesturesEnded() == 1, "MIDI learn: one sweep is one touch of the fader (gesture begun and ended once), as automation recording needs");
        const auto undoName = edit->getUndoManager().getUndoDescription();
        edit->getUndoManager().undo();
        check (std::abs (vol->getCurrentNormalisedValue() - before) < 1e-6f, "MIDI learn: one undo takes the whole sweep back (" + undoName + ": "
               + juce::String (before, 3) + " before, " + juce::String (vol->getCurrentNormalisedValue(), 3) + " after the undo)");

        learn.handle ("Test Keys", cc (1, 74, 127));
        learn.processPending();
        learn.endGestures();
        check (std::abs (cutoff->getCurrentNormalisedValue() - 0.5f) < 1e-5f, "MIDI learn: CC 74 at the far end leaves the cutoff where it is until picked up");
        for (int v = 60; v <= 127; v += 1) learn.handle ("Test Keys", cc (1, 74, v));
        learn.processPending();
        learn.endGestures();
        check (std::abs (cutoff->getCurrentNormalisedValue() - 1.0f) < 1e-5f, "MIDI learn: CC 74 moves the plug-in's cutoff once picked up");

        learn.handle ("Test Pads", juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100));
        learn.handle ("Test Pads", juce::MidiMessage::noteOff (10, 36));
        learn.processPending();
        const bool on = t2->isMuted (false);
        learn.handle ("Test Pads", juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100));
        learn.handle ("Test Pads", juce::MidiMessage::noteOff (10, 36));
        learn.processPending();
        check (on && ! t2->isMuted (false), "MIDI learn: pad 36 mutes Bass, and again unmutes it");

        // saved with the session and reopened
        te::EditFileOperations (*edit).save (false, true, false);
        const auto mappingsBefore = learn.map().size();
        learn.setEdit (nullptr);
        edit.reset();
        auto reopened = te::loadEditFromFile (engine, file);
        learn.setEdit (reopened.get());
        auto* vol2 = te::getAudioTracks (*reopened)[0]->getVolumePlugin()->volParam.get();
        vol2->setNormalisedParameter (0.0f, juce::sendNotification);
        for (int v = 0; v <= 64; v += 2) learn.handle ("Test Keys", cc (1, 7, v));
        learn.processPending();
        learn.endGestures();
        check (mappingsBefore == 3 && learn.map().size() == 3 && std::abs (vol2->getCurrentNormalisedValue() - 64.0f / 127.0f) < 1e-5f,
               "MIDI learn: the three mappings are saved with the session; reopened, CC 7 moves Lead's fader");

        // a deleted target
        {
            auto plugins = te::getAudioTracks (*reopened)[0]->pluginList.getPlugins();
            for (auto& pl : plugins)
                if (dynamic_cast<te::LowPassPlugin*> (pl) != nullptr) pl->deleteFromParent();
        }
        bool missing = false;
        for (auto& m : learn.map().mappings())
            if (m.control.number == 74) missing = ! learn.isTargetPresent (m.target);
        const bool calm = learn.handle ("Test Keys", cc (1, 74, 90));
        learn.processPending();
        check (missing && calm && learn.map().size() == 3, "MIDI learn: when the plug-in is deleted its mapping is shown as missing, kept, and moving the knob does nothing");

        learn.setEdit (nullptr);
        reopened.reset();
    }

    //==============================================================================
    struct Sent { juce::MidiMessage m; double t; };

    /** Runs the clock over [from, to) in blocks of 'block' samples at 48 kHz, as the engine would. */
    inline std::vector<Sent> runClock (te::Edit& edit, te::MidiOutputDevice::ClockState& st, double from, double to, double offset, int block = 512, bool playing = true)
    {
        std::vector<Sent> out;
        const double sr = 48000.0;
        edit.tempoSequence.toTime (te::BeatPosition());          // brings the engine's copy of the tempo map up to date, as the message thread does
        for (double t = from; t < to - 1e-12; )
        {
            const double end = std::min (to, t + block / sr);
            ck::block (st, playing, t, end, offset, edit.tempoSequence, [&out] (const juce::MidiMessage& m, double at) { out.push_back ({ m, at }); });
            t = end;
        }
        return out;
    }

    inline std::vector<double> clocksOf (const std::vector<Sent>& s)
    {
        std::vector<double> c;
        for (auto& x : s) if (x.m.getRawData()[0] == 0xf8) c.push_back (x.t);
        return c;
    }

    inline double beatTime (te::Edit& edit, double quarterNotes) { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (quarterNotes)).inSeconds(); }

    inline void clockTests (te::Engine& engine, const juce::File& dir)
    {
        const double sample = 1.0 / 48000.0;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("midiclock.tracktionedit"));
        edit->tempoSequence.getTempo (0)->setBpm (120.0);

        {
            te::MidiOutputDevice::ClockState st;
            auto s = runClock (*edit, st, 0.0, 4.0, 0.0);
            auto c = clocksOf (s);
            double worst = 0;
            for (size_t k = 0; k < c.size(); ++k) worst = std::max (worst, std::abs (c[k] - k / 48.0));
            const bool startFirst = s.size() >= 3 && s[0].m.isSongPositionPointer() && s[0].m.getSongPositionPointerMidiBeat() == 0 && s[1].m.isMidiStart() && s[2].m.getRawData()[0] == 0xf8;
            check (startFirst && c.size() == 192 && worst < sample,
                   "MIDI clock: from the top at 120 BPM: Song Position 0, Start, then 24 clocks per quarter note (192 in 4 s), each within a sample of its time (worst "
                   + juce::String (worst * 1e6, 3) + " us)");
            auto stop = runClock (*edit, st, 4.0, 4.1, 0.0, 512, false);
            auto more = runClock (*edit, st, 4.1, 4.2, 0.0, 512, false);
            check (stop.size() == 1 && stop[0].m.isMidiStop() && std::abs (stop[0].t - 4.0) < 1e-9 && more.empty(), "MIDI clock: stopping sends Stop once, at the stop, and no clocks");
        }
        {
            te::MidiOutputDevice::ClockState st;
            const double from = beatTime (*edit, 1.3);
            auto s = runClock (*edit, st, from, from + 1.0, 0.0);
            auto c = clocksOf (s);
            check (s.size() > 3 && s[0].m.isSongPositionPointer() && s[0].m.getSongPositionPointerMidiBeat() == 6 && s[1].m.isMidiContinue()
                   && ! c.empty() && std::abs (c[0] - beatTime (*edit, 1.5)) < sample,
                   "MIDI clock: from beat 1.3: Song Position 6 (the next sixteenth), Continue, and the first clock on that sixteenth");
        }
        {
            edit->tempoSequence.insertTempo (te::BeatPosition::fromBeats (4.0), 90.0, 0.0f);
            te::MidiOutputDevice::ClockState st;
            auto c = clocksOf (runClock (*edit, st, 0.0, 8.0, 0.0));
            double worst = 0;
            for (size_t k = 0; k < c.size(); ++k) worst = std::max (worst, std::abs (c[k] - beatTime (*edit, k / 24.0)));
            check (! c.empty() && worst < sample && std::abs ((c[100] - c[99]) - 60.0 / 90.0 / 24.0) < sample,
                   "MIDI clock: a tempo change to 90 BPM at bar 2: every clock on the tempo map within a sample (worst " + juce::String (worst * 1e6, 3) + " us)");
            edit->tempoSequence.getTempo (1)->setBpm (140.0);
            edit->tempoSequence.getTempo (0)->setBpm (100.0);
            edit->tempoSequence.getTempo (0)->setCurve (0.5f);
            te::MidiOutputDevice::ClockState st2;
            c = clocksOf (runClock (*edit, st2, 0.0, 6.0, 0.0, 256));
            worst = 0;
            for (size_t k = 0; k < c.size(); ++k) worst = std::max (worst, std::abs (c[k] - beatTime (*edit, k / 24.0)));
            check (c.size() > 100 && worst < sample, "MIDI clock: a tempo ramp from 100 to 140 BPM: every clock within a sample (worst " + juce::String (worst * 1e6, 3) + " us)");
            edit->tempoSequence.removeTempo (1, false);
            edit->tempoSequence.getTempo (0)->setBpm (120.0);
            edit->tempoSequence.getTempo (0)->setCurve (1.0f);
        }
        {
            te::MidiOutputDevice::ClockState st;
            auto first = runClock (*edit, st, 2.0, 4.0, 0.0);
            auto second = runClock (*edit, st, 2.0, 4.0, 0.0);       // the loop goes round
            const bool wrap = second.size() > 3 && second[0].m.isMidiStop() && second[1].m.isSongPositionPointer() && second[1].m.getSongPositionPointerMidiBeat() == 16
                              && second[2].m.isMidiContinue();
            auto c1 = clocksOf (first), c2 = clocksOf (second);
            bool same = c1.size() == c2.size() && c1.size() == 96;
            for (size_t k = 0; same && k < c1.size(); ++k) same = std::abs (c1[k] - c2[k]) < 1e-9;
            check (wrap && same, "MIDI clock: a loop from bar 2 to bar 3: at the wrap Stop, Song Position 16, Continue; the second pass's 96 clocks fall where the first's did");
        }
        {
            te::MidiOutputDevice::ClockState st;
            auto s = runClock (*edit, st, 1.0, 3.0, 0.005);
            auto c = clocksOf (s);
            bool early = c.size() > 90 && s[0].m.isSongPositionPointer() && s[0].m.getSongPositionPointerMidiBeat() == 9;
            for (size_t k = 0; early && k < c.size(); ++k)
            {
                const double grid = (c[k] + 0.005) * 48.0;          // a clock is due every 1/48 s at 120 BPM
                early = std::abs (grid - std::round (grid)) < 48.0 * sample && c[k] >= 1.0 - 1e-12;
            }
            check (early, "MIDI clock: an offset of 5 ms sends every clock 5 ms (240 samples) early, and Song Position counts from the time 5 ms ahead");
        }
        {
            edit->tempoSequence.getTimeSig (0)->setStringTimeSig ("6/8");
            te::MidiOutputDevice::ClockState st;
            const double bar = edit->tempoSequence.toTime (te::tempo::BarsAndBeats { 1, {} }).inSeconds();
            auto c = clocksOf (runClock (*edit, st, 0.0, bar * 2.0 - 1e-6, 0.0));
            check (c.size() == 144, "MIDI clock: in 6/8 a bar is three quarter notes: 72 clocks a bar (" + juce::String ((int) c.size()) + " in two bars)");
            edit->tempoSequence.getTimeSig (0)->setStringTimeSig ("4/4");
        }
        {
            te::MidiOutputDevice::ClockState st;
            auto s = runClock (*edit, st, 0.0, 0.5, 0.0);
            auto scrub = runClock (*edit, st, 0.5, 0.6, 0.0, 512, false);
            auto far = runClock (*edit, st, 3000.0, 3000.05, 0.0);
            check (! s.empty() && scrub.size() == 1 && scrub[0].m.isMidiStop() && ! far.empty() && far[0].m.isSongPositionPointer()
                   && far[0].m.getSongPositionPointerMidiBeat() == 16383,
                   "MIDI clock: scrubbing counts as stopped; a position past Song Position's end (1024 bars of 4/4) is sent as its last value, 16383");
        }
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        parserTests();
        learnerTests();
        valueTests();
        mapTests();
        learnInEditTests (engine, dir);
        clockTests (engine, dir);
    }
}

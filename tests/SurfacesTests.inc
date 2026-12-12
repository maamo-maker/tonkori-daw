// Build 56: control surfaces over MIDI. Groups 104 to 106.
//   [104] HUI: an emulated HUI moves faders (with touch, one undo step a move), mutes, solos, pans and runs the
//         transport; it gets the motors' positions, the LEDs, the meters, the four-character names and its ping
//   [105] Mackie Control: the same through an emulated MCU (pitch-bend faders, touch notes, the master fader, the
//         display's names), a move with no touch, and an Extender banking with it
//   [106] both: banking over the Mixer's strips (hidden tracks left out), renames and deleted tracks, the motors not
//         fighting a touched fader, the surfaces' settings, and their ports taken from the tracks
// The surfaces run on an Edit of the test's own; the emulators are tests/SurfaceEmulators.h.

#include "SurfaceEmulators.h"
#include "../src/surfaces/Surfaces.h"

namespace surfacetest
{
    namespace sf = tonkori::surfaces;

    static const char* trackNames[] = { "Kick", "Snare", "Hat", "Tom 1", "Tom 2", "OH L", "OH R", "Room", "Bass", "Gtr", "Keys", "Vox" };

    struct Rig
    {
        std::unique_ptr<te::Edit> edit;
        std::vector<sf::Button> transport;
        std::map<te::EditItemID, double> levels;
        bool playing = false;

        explicit Rig (te::Engine& engine, const juce::File& dir, const juce::String& name)
        {
            edit = te::createEmptyEdit (engine, dir.getChildFile (name + ".tracktionedit"));
            edit->ensureNumberOfAudioTracks (12);
            auto tracks = te::getAudioTracks (*edit);
            for (int i = 0; i < 12; ++i) tracks[i]->setName (trackNames[i]);
        }

        te::AudioTrack* track (int i) { return te::getAudioTracks (*edit)[i]; }
        te::AutomatableParameter& volume (int i) { return *track (i)->getVolumePlugin()->volParam; }
        te::AutomatableParameter& pan (int i) { return *track (i)->getVolumePlugin()->panParam; }

        sf::Surface::Host host (std::function<void (const juce::MidiMessage&)> toSurface)
        {
            sf::Surface::Host h;
            h.send = std::move (toSurface);
            h.transport = [this] (sf::Button b) { transport.push_back (b); if (b == sf::Button::play) playing = true; if (b == sf::Button::stop) playing = false; };
            h.transportLit = [this] (sf::Button b) { return (b == sf::Button::play && playing) || (b == sf::Button::stop && ! playing); };
            h.levelDb = [this] (te::AudioTrack& t) { auto it = levels.find (t.itemID); return it != levels.end() ? it->second : -200.0; };
            return h;
        }
    };

    template <typename Emu>
    inline void play (sf::Surface& s, const Messages& m)
    {
        for (auto& x : m) s.receive (x);
        s.processPending();
    }

    //==============================================================================
    inline void huiTests (te::Engine& engine, const juce::File& dir)
    {
        Rig rig (engine, dir, "hui");
        HuiEmulator hui;
        sf::Surface s (sf::makeProtocol ("hui"), rig.host ([&hui] (const juce::MidiMessage& m) { hui.receive (m); }));
        s.setEdit (rig.edit.get());
        s.refresh (true);

        check (hui.names[0] == "Kick" && hui.names[1] == "Snar" && hui.names[3] == "Tom " && hui.names[7] == "Room",
               "HUI: the scribble strips name the first eight tracks, four characters each (" + juce::String (hui.names[0]) + ", " + hui.names[1] + ", " + hui.names[3] + ")");
        check (std::abs (hui.fader[2] - rig.volume (2).getCurrentNormalisedValue()) < 1.0 / 16383.0 && ! hui.lit (2, 2) && ! hui.lit (2, 3),
               "HUI: the motors go to the tracks' volume; mute and solo LEDs dark");
        s.getProtocol().keepAlive ([&hui] (const juce::MidiMessage& m) { hui.receive (m); });
        play<HuiEmulator> (s, HuiEmulator::pong());
        check (hui.pings == 1, "HUI: the host pings (note 0, velocity 0) and the HUI's answer is not taken as a control");

        // a fader moved with its touch: the volume, one touch, one undo step
        const float before = rig.volume (1).getCurrentNormalisedValue();
        rig.edit->getUndoManager().beginNewTransaction();
        play<HuiEmulator> (s, HuiEmulator::touch (1, true));
        for (double p = 0.3; p <= 0.61; p += 0.05) play<HuiEmulator> (s, HuiEmulator::move (1, p));
        play<HuiEmulator> (s, HuiEmulator::move (1, 0.6));
        play<HuiEmulator> (s, HuiEmulator::touch (1, false));
        check (std::abs (rig.volume (1).getCurrentNormalisedValue() - 0.6f) < 1.0f / 16383.0f && s.touchesBegun() == 1 && s.touchesEnded() == 1,
               "HUI: Snare's fader touched and moved to 0.6: its volume follows, one touch begun and ended (automation's touch)");
        rig.edit->getUndoManager().undo();
        check (std::abs (rig.volume (1).getCurrentNormalisedValue() - before) < 1.0e-6f, "HUI: one Undo puts Snare's volume back where the fader found it");

        // mute, solo
        play<HuiEmulator> (s, HuiEmulator::press (2, 2, true));
        play<HuiEmulator> (s, HuiEmulator::press (2, 2, false));
        play<HuiEmulator> (s, HuiEmulator::press (0, 3, true));
        play<HuiEmulator> (s, HuiEmulator::press (0, 3, false));
        s.refresh();
        check (rig.track (2)->isMuted (false) && rig.track (0)->isSolo (false) && hui.lit (2, 2) && hui.lit (0, 3) && ! hui.lit (1, 2),
               "HUI: Mute on strip 3 mutes Hat, Solo on strip 1 solos Kick, and their LEDs light");

        // V-pot: pan, and the ring
        play<HuiEmulator> (s, HuiEmulator::turn (0, 5));
        s.refresh();
        check (std::abs (rig.pan (0).getCurrentValue() - 0.1f) < 1.0e-4f && hui.ring[0] == 7,
               "HUI: V-pot 1 turned 5 clockwise pans Kick to 0.1 (1/50 a step); its ring shows it (LED 7 of 11)");
        play<HuiEmulator> (s, HuiEmulator::turn (0, -10));
        check (std::abs (rig.pan (0).getCurrentValue() + 0.1f) < 1.0e-4f, "HUI: and 10 counter-clockwise to -0.1");

        // transport
        play<HuiEmulator> (s, HuiEmulator::press (0x0e, 4, true));
        play<HuiEmulator> (s, HuiEmulator::press (0x0e, 4, false));
        play<HuiEmulator> (s, HuiEmulator::press (0x0e, 3, true));
        play<HuiEmulator> (s, HuiEmulator::press (0x0e, 5, true));
        play<HuiEmulator> (s, HuiEmulator::press (0x0e, 1, true));
        play<HuiEmulator> (s, HuiEmulator::press (0x0e, 2, true));
        play<HuiEmulator> (s, HuiEmulator::press (0x0f, 0, true));
        const std::vector<sf::Button> expect { sf::Button::play, sf::Button::stop, sf::Button::record, sf::Button::rewind, sf::Button::fastForward, sf::Button::returnToZero };
        check (rig.transport == expect, "HUI: Play, Stop, Record, Rewind, Fast Forward and Return to Zero reach the transport, once each (on press)");
        rig.playing = true;
        s.refresh();
        check (hui.lit (0x0e, 4) && ! hui.lit (0x0e, 3), "HUI: while playing, the Play LED is lit and Stop's dark");

        // meters
        rig.levels[rig.track (0)->itemID] = -3.0;
        rig.levels[rig.track (1)->itemID] = -100.0;
        s.refresh();
        check (hui.meter[0][0] == 10 && hui.meter[0][1] == 10 && hui.meter[1][0] == 0, "HUI: Kick at -3 dBFS lights ten of the twelve LEDs on both sides; Snare at -100 none");

        // banking
        play<HuiEmulator> (s, HuiEmulator::press (0x0a, 3, true));
        check (s.bank() == 8 && hui.names[0] == "Bass" && hui.names[3] == "Vox " && hui.names[4] == "    " && hui.fader[5] == 0.0,
               "HUI: Bank Right shows tracks 9 to 12 (Bass to Vox); strips 5 to 8 go blank and their faders down");
        play<HuiEmulator> (s, HuiEmulator::press (0x0a, 3, true));
        play<HuiEmulator> (s, HuiEmulator::press (0x0a, 0, true));
        check (s.bank() == 7 && hui.names[0] == "Room", "HUI: Bank Right at the end stays; Channel Left steps one back (Room on strip 1)");
        play<HuiEmulator> (s, HuiEmulator::press (0x0a, 1, true));
        check (s.bank() == 0 && hui.names[0] == "Kick", "HUI: Bank Left goes back to the start");
        s.setEdit (nullptr);
    }

    //==============================================================================
    inline void mackieTests (te::Engine& engine, const juce::File& dir)
    {
        Rig rig (engine, dir, "mcu");
        McuEmulator mcu;
        sf::Surface s (sf::makeProtocol ("mcu"), rig.host ([&mcu] (const juce::MidiMessage& m) { mcu.receive (m); }));
        s.setEdit (rig.edit.get());
        s.refresh (true);
        check (mcu.nameOn (0) == "Kick  " && mcu.nameOn (1) == "Snare " && mcu.nameOn (3) == "Tom 1 " && mcu.nameOn (7) == "Room  ",
               "Mackie Control: the display's top row names the first eight tracks, six characters each");
        check (std::abs (mcu.fader[4] - rig.volume (4).getCurrentNormalisedValue()) < 1.0 / 16383.0
               && std::abs (mcu.fader[8] - rig.edit->getMasterVolumePlugin()->volParam->getCurrentNormalisedValue()) < 1.0 / 16383.0,
               "Mackie Control: the motors (pitch bend, channels 1-8) go to the tracks' volume, and the master's (channel 9) to the master's");

        rig.edit->getUndoManager().beginNewTransaction();
        play<McuEmulator> (s, McuEmulator::touch (2, true));
        play<McuEmulator> (s, McuEmulator::move (2, 0.25));
        play<McuEmulator> (s, McuEmulator::touch (2, false));
        play<McuEmulator> (s, McuEmulator::touch (8, true));
        play<McuEmulator> (s, McuEmulator::move (8, 0.5));
        play<McuEmulator> (s, McuEmulator::touch (8, false));
        check (std::abs (rig.volume (2).getCurrentNormalisedValue() - 0.25f) < 1.0f / 16383.0f
               && std::abs (rig.edit->getMasterVolumePlugin()->volParam->getCurrentNormalisedValue() - 0.5f) < 1.0f / 16383.0f && s.touchesEnded() == 2,
               "Mackie Control: Hat's fader to 0.25 and the master fader to 0.5, each a touch");

        // a surface that sends no touch: the move is a touch of its own, ended 300 ms after the last message
        const int begunBefore = s.touchesBegun();
        play<McuEmulator> (s, McuEmulator::move (5, 0.4));
        play<McuEmulator> (s, McuEmulator::move (5, 0.45));
        const bool implied = s.touchesBegun() == begunBefore + 1;
        s.endAllTouches();
        check (implied && std::abs (rig.volume (5).getCurrentNormalisedValue() - 0.45f) < 1.0f / 16383.0f && s.touchesEnded() == 3,
               "Mackie Control: a fader moved with no touch message is one touch from its first move (ended after it)");

        play<McuEmulator> (s, McuEmulator::press (16 + 1, true));        // mute 2
        play<McuEmulator> (s, McuEmulator::press (16 + 1, false));
        play<McuEmulator> (s, McuEmulator::press (8 + 4, true));         // solo 5
        play<McuEmulator> (s, McuEmulator::press (8 + 4, false));
        play<McuEmulator> (s, McuEmulator::turn (3, 25));
        play<McuEmulator> (s, McuEmulator::press (32 + 6, true));        // V-select 7
        rig.pan (6).setParameter (0.7f, juce::sendNotification);
        play<McuEmulator> (s, McuEmulator::press (32 + 6, true));
        s.refresh();
        check (rig.track (1)->isMuted (false) && rig.track (4)->isSolo (false) && mcu.lit (17) && mcu.lit (12) && std::abs (rig.pan (3).getCurrentValue() - 0.5f) < 1.0e-4f
               && mcu.ring[3] == 9 && std::abs (rig.pan (6).getCurrentValue()) < 1.0e-6f,
               "Mackie Control: Mute 2 and Solo 5 with their LEDs; V-pot 4 pans Tom 1 to 0.5 (ring LED 9); V-Select centres Room's pan");

        play<McuEmulator> (s, McuEmulator::press (94, true));
        play<McuEmulator> (s, McuEmulator::press (93, true));
        play<McuEmulator> (s, McuEmulator::press (95, true));
        play<McuEmulator> (s, McuEmulator::press (86, true));
        const std::vector<sf::Button> expect { sf::Button::play, sf::Button::stop, sf::Button::record, sf::Button::loop };
        rig.playing = true;
        s.refresh();
        check (rig.transport == expect && mcu.lit (94) && ! mcu.lit (93), "Mackie Control: Play, Stop, Record and Cycle reach the transport; Play's LED lit while playing");

        rig.levels[rig.track (6)->itemID] = -12.0;
        s.refresh();
        check (mcu.meter[6] == 6 && mcu.meter[0] == 0, "Mackie Control: OH R at -12 dBFS lights six meter LEDs (channel pressure 0x66)");

        // an Extender banks with it
        McuEmulator xt (0x15);
        sf::Surface x (sf::makeProtocol ("mcu-xt"), rig.host ([&xt] (const juce::MidiMessage& m) { xt.receive (m); }));
        x.setStripBase (8);
        x.setEdit (rig.edit.get());
        s.onOffsetChanged = [&x] (int o) { x.followOffset (o); };
        x.onOffsetChanged = [&s] (int o) { s.followOffset (o); };
        x.refresh (true);
        const bool beside = xt.nameOn (0) == "Bass  " && xt.nameOn (3) == "Vox   " && xt.nameOn (4) == "      ";
        play<McuEmulator> (s, McuEmulator::press (49, true));            // Channel Right on the main unit
        check (beside && x.bank() == 1 && xt.nameOn (0) == "Gtr   " && mcu.nameOn (7) == "Bass  ",
               "Mackie Control Extender: it shows tracks 9 to 12 beside the main unit, and banks with it (Channel Right: Gtr on its first strip)");
        x.setEdit (nullptr);
        s.setEdit (nullptr);
    }

    //==============================================================================
    inline void sharedTests (te::Engine& engine, const juce::File& dir)
    {
        Rig rig (engine, dir, "shared");
        HuiEmulator hui;
        sf::Surface s (sf::makeProtocol ("hui"), rig.host ([&hui] (const juce::MidiMessage& m) { hui.receive (m); }));
        s.setEdit (rig.edit.get());
        s.refresh (true);

        tonkori::groups::setHidden (*rig.track (1), true, nullptr);
        s.refresh();
        check (hui.names[1] == "Hat " && hui.names[7] == "Bass", "Surfaces: a hidden track (Snare) leaves the strips, as it leaves the Mixer: Hat moves to strip 2");
        tonkori::groups::setHidden (*rig.track (1), false, nullptr);

        rig.track (0)->setName ("Kick In");
        s.refresh();
        const bool renamed = hui.names[0] == "Kick";
        rig.track (3)->setName ("Floor");
        s.refresh();
        check (renamed && hui.names[3] == "Floo", "Surfaces: a renamed track's strip shows its new name (" + hui.names[3] + ")");

        // the motors don't fight a hand on the fader
        const double shown = hui.fader[4];
        play<HuiEmulator> (s, HuiEmulator::touch (4, true));
        play<HuiEmulator> (s, HuiEmulator::move (4, 0.3));
        rig.volume (4).setNormalisedParameter (0.9f, juce::sendNotification);   // automation, or the mouse
        s.refresh();
        const bool held = hui.fader[4] == shown;
        play<HuiEmulator> (s, HuiEmulator::touch (4, false));
        s.refresh();
        check (held && std::abs (hui.fader[4] - 0.9) < 1.0 / 16383.0, "Surfaces: while a fader is touched its motor isn't sent the volume; let go, it goes there");

        // a deleted track
        play<HuiEmulator> (s, HuiEmulator::touch (0, true));
        rig.edit->deleteTrack (rig.track (0));
        play<HuiEmulator> (s, HuiEmulator::move (0, 0.2));
        play<HuiEmulator> (s, HuiEmulator::touch (0, false));
        s.refresh();
        check (hui.names[0] == "Snar" && std::abs (rig.volume (0).getCurrentNormalisedValue() - 0.2f) > 0.01f,
               "Surfaces: a track deleted while its fader is touched: the rest of the move goes nowhere (Snare, now on strip 1, doesn't move), and the strips close up");

        // settings
        std::vector<sf::Config> list { { "hui", "Port A", "Port A", true }, { "mcu", "MCU In", "MCU Out", true }, { "mcu-xt", "XT In", "XT Out", false } };
        const auto back = sf::Config::listFromText (sf::Config::listToText (list));
        check (back == list, "Surfaces: the list of surfaces (type, ports, on) survives its saved form");

        // a surface's port is taken from the tracks (MIDI learn's input filter)
        tonkori::midictl::MidiLearn learn;
        auto& dm = engine.getDeviceManager();
        std::shared_ptr<te::MidiInputDevice> dev;
        for (int i = 0; i < dm.getNumMidiInDevices(); ++i) if (auto d = dm.getMidiInDevice (i)) { dev = d; break; }
        if (dev != nullptr)
        {
            auto filter = te::MidiInputDevice::controlFilter().load();
            const auto note = juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100);
            const bool before = filter != nullptr && filter (*dev, note);
            tonkori::midictl::MidiLearn::setSurfacePorts ({ dev->getName() });
            const bool taken = filter != nullptr && filter (*dev, note);
            tonkori::midictl::MidiLearn::setSurfacePorts ({});
            check (! before && taken, "Surfaces: a MIDI input set up as a surface's is taken from the tracks (" + dev->getName() + "); otherwise its notes play");
        }
        else check (false, "Surfaces: no MIDI input in the engine to try the port filter on");
        s.setEdit (nullptr);
    }

    inline void tests (te::Engine& engine, const juce::File& dir, int group)
    {
        if (group == 104) huiTests (engine, dir);
        if (group == 105) mackieTests (engine, dir);
        if (group == 106) sharedTests (engine, dir);
    }
}

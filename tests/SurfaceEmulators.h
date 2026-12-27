#pragma once

#include <JuceHeader.h>
#include <map>

/*  Build 56's test hardware: a HUI and a Mackie Control, emulated from the protocols' published descriptions
    (see src/surfaces/Protocol.h for the sources), written apart from Tonkori's own codecs so that each checks the
    other. An emulator sends what the hardware sends when its faders, buttons and knobs are used, and keeps what
    the host shows on it: the motors' positions, the LEDs, the meters, the scribble strips, the V-pot rings. */

namespace surfacetest
{
    using Messages = std::vector<juce::MidiMessage>;

    struct HuiEmulator
    {
        // shown
        std::array<double, 8> fader {};
        std::map<std::pair<int, int>, bool> led;                  // (zone, port) -> lit
        std::array<std::array<int, 2>, 8> meter {};               // strip, side -> 0..12
        std::array<juce::String, 8> names;
        std::array<int, 8> ring {};
        int pings = 0;

        void receive (const juce::MidiMessage& m)
        {
            const auto* d = m.getRawData();
            if (m.isSysEx())
            {
                const auto* s = m.getSysExData();
                if (m.getSysExDataSize() == 11 && s[0] == 0 && s[1] == 0 && s[2] == 0x66 && s[3] == 0x05 && s[4] == 0 && s[5] == 0x10 && s[6] < 8)
                    names[(size_t) s[6]] = juce::String::fromUTF8 ((const char*) s + 7, 4);
                return;
            }
            const int status = d[0] & 0xf0;
            if (status == 0x90 && d[1] == 0 && d[2] == 0) { ++pings; return; }
            if (status == 0xa0 && d[1] < 8) { meter[d[1]][(size_t) ((d[2] >> 4) & 1)] = d[2] & 0x0f; return; }
            if (status != 0xb0) return;
            const int cc = d[1], v = d[2];
            if (cc == 0x0c) { zone = v; return; }
            if (cc == 0x2c) { led[{ zone, v & 0x0f }] = (v & 0x40) != 0; return; }
            if (cc < 8) { hi[(size_t) cc] = v; return; }
            if (cc >= 0x20 && cc < 0x28) { fader[(size_t) (cc - 0x20)] = ((hi[(size_t) (cc - 0x20)] << 7) | v) / 16383.0; return; }
            if (cc >= 0x10 && cc < 0x18) ring[(size_t) (cc - 0x10)] = v & 0x3f;
        }

        bool lit (int zone_, int port) const { auto it = led.find ({ zone_, port }); return it != led.end() && it->second; }

        // sent
        static Messages press (int zone_, int port, bool down)
        {
            return { juce::MidiMessage::controllerEvent (1, 0x0f, zone_), juce::MidiMessage::controllerEvent (1, 0x2f, (down ? 0x40 : 0) | port) };
        }
        static Messages touch (int strip, bool down) { return press (strip, 0, down); }
        static Messages move (int strip, double pos)
        {
            const int v = juce::jlimit (0, 16383, juce::roundToInt (pos * 16383.0));
            return { juce::MidiMessage::controllerEvent (1, strip, v >> 7), juce::MidiMessage::controllerEvent (1, 0x20 + strip, v & 0x7f) };
        }
        static Messages turn (int strip, int delta) { return { juce::MidiMessage::controllerEvent (1, 0x40 + strip, delta > 0 ? 0x40 + delta : -delta) }; }
        static Messages pong() { return { juce::MidiMessage::noteOn (1, 0, (juce::uint8) 127) }; }

    private:
        int zone = -1;
        std::array<int, 8> hi {};
    };

    struct McuEmulator
    {
        explicit McuEmulator (int deviceId = 0x14) : id (deviceId) { top.fill (' '); }

        std::array<double, 9> fader {};
        std::map<int, bool> led;                                  // note -> lit
        std::array<int, 8> meter {};
        std::array<char, 56> top;                                 // the display's top row
        std::array<int, 8> ring {};

        void receive (const juce::MidiMessage& m)
        {
            if (m.isSysEx())
            {
                const auto* s = m.getSysExData();
                const int n = m.getSysExDataSize();
                if (n > 6 && s[0] == 0 && s[1] == 0 && s[2] == 0x66 && s[3] == id && s[4] == 0x12)
                    for (int i = 6; i < n; ++i)
                        if (s[5] + i - 6 < 56) top[(size_t) (s[5] + i - 6)] = (char) s[i];
                return;
            }
            if (m.isPitchWheel()) { fader[(size_t) (m.getChannel() - 1)] = m.getPitchWheelValue() / 16383.0; return; }
            if (m.isNoteOnOrOff()) { led[m.getNoteNumber()] = m.isNoteOn() && m.getVelocity() > 0; return; }
            if (m.isChannelPressure()) { const int v = m.getChannelPressureValue(); meter[(size_t) (v >> 4) & 7] = v & 0x0f; return; }
            if (m.isController() && m.getControllerNumber() >= 0x30 && m.getControllerNumber() < 0x38) ring[(size_t) (m.getControllerNumber() - 0x30)] = m.getControllerValue() & 0x0f;
        }

        juce::String nameOn (int strip) const { return juce::String (top.data() + strip * 7, 6); }
        bool lit (int note) const { auto it = led.find (note); return it != led.end() && it->second; }

        static Messages press (int note, bool down) { return { juce::MidiMessage::noteOn (1, note, (juce::uint8) (down ? 127 : 0)) }; }
        static Messages touch (int strip, bool down) { return press (0x68 + strip, down); }
        static Messages move (int strip, double pos) { return { juce::MidiMessage::pitchWheel (strip + 1, juce::jlimit (0, 16383, juce::roundToInt (pos * 16383.0))) }; }
        static Messages turn (int strip, int delta) { return { juce::MidiMessage::controllerEvent (1, 0x10 + strip, delta > 0 ? delta : 0x40 | -delta) }; }

    private:
        int id;
    };
}

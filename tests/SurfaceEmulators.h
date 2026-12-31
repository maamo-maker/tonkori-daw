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
        std::array<char, 80> screen;                              // the plug-in section's display, two rows of forty
        std::array<int, 4> plugRing {};
        std::array<int, 8> digits {};                             // the clock, the left one first; +16 a point after it
        int pings = 0;

        HuiEmulator() { screen.fill (' '); digits.fill (-1); }

        void receive (const juce::MidiMessage& m)
        {
            const auto* d = m.getRawData();
            if (m.isSysEx())
            {
                const auto* s = m.getSysExData();
                if (m.getSysExDataSize() == 11 && s[0] == 0 && s[1] == 0 && s[2] == 0x66 && s[3] == 0x05 && s[4] == 0 && s[5] == 0x10 && s[6] < 8)
                    names[(size_t) s[6]] = juce::String::fromUTF8 ((const char*) s + 7, 4);
                if (m.getSysExDataSize() == 17 && s[3] == 0x05 && s[5] == 0x12 && s[6] < 8)
                    for (int i = 0; i < 10; ++i) screen[(size_t) (s[6] * 10 + i)] = (char) s[7 + i];
                if (m.getSysExDataSize() > 6 && s[3] == 0x05 && s[5] == 0x11)
                    for (int i = 6; i < m.getSysExDataSize() && i < 14; ++i) digits[(size_t) (7 - (i - 6))] = s[i];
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
            if (cc >= 0x18 && cc < 0x1c) plugRing[(size_t) (cc - 0x18)] = v & 0x3f;
        }

        /** What the clock reads, a full stop where a point is lit. */
        juce::String clock() const
        {
            juce::String s;
            for (auto d : digits) { s << (d < 0 ? juce::String ("_") : juce::String::toHexString (d & 15)); if (d >= 0 && (d & 16) != 0) s << "."; }
            return s;
        }
        juce::String plugName (int i) const  { return juce::String (screen.data() + i * 10, 10).trim(); }
        juce::String plugValue (int i) const { return juce::String (screen.data() + 40 + i * 10, 10).trim(); }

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
        static Messages turnPlug (int i, int delta) { return turn (8 + i, delta); }
        static Messages scroll (int delta) { return turn (12, delta); }
        static Messages jog (int delta) { return { juce::MidiMessage::controllerEvent (1, 0x0d, delta > 0 ? 0x40 + delta : -delta) }; }
        static Messages pong() { return { juce::MidiMessage::noteOn (1, 0, (juce::uint8) 127) }; }

    private:
        int zone = -1;
        std::array<int, 8> hi {};
    };

    struct McuEmulator
    {
        explicit McuEmulator (int deviceId = 0x14) : id (deviceId) { top.fill (' '); bottom.fill (' '); digits.fill (' '); points.fill (false); sign.fill (' '); }

        std::array<double, 9> fader {};
        std::map<int, bool> led;                                  // note -> lit
        std::array<int, 8> meter {};
        std::array<char, 56> top, bottom;                         // the display's rows
        std::array<char, 10> digits;                              // the clock, the left one first
        std::array<bool, 10> points;
        std::array<char, 2> sign;                                 // the two digits that say what the knobs do
        std::array<int, 8> ring {}, ringMode {};

        void receive (const juce::MidiMessage& m)
        {
            if (m.isSysEx())
            {
                const auto* s = m.getSysExData();
                const int n = m.getSysExDataSize();
                if (n > 6 && s[0] == 0 && s[1] == 0 && s[2] == 0x66 && s[3] == id && s[4] == 0x12)
                    for (int i = 6; i < n; ++i)
                    {
                        const int at = s[5] + i - 6;
                        if (at < 56) top[(size_t) at] = (char) s[i]; else if (at < 112) bottom[(size_t) (at - 56)] = (char) s[i];
                    }
                return;
            }
            if (m.isPitchWheel()) { fader[(size_t) (m.getChannel() - 1)] = m.getPitchWheelValue() / 16383.0; return; }
            if (m.isNoteOnOrOff()) { led[m.getNoteNumber()] = m.isNoteOn() && m.getVelocity() > 0; return; }
            if (m.isChannelPressure()) { const int v = m.getChannelPressureValue(); meter[(size_t) (v >> 4) & 7] = v & 0x0f; return; }
            if (! m.isController()) return;
            const int cc = m.getControllerNumber(), v = m.getControllerValue();
            const auto read = [] (int x) { x &= 63; return (char) (x < 32 ? x + 64 : x); };          // letters are 1 to 26, digits as they are
            if (cc >= 0x30 && cc < 0x38) { ring[(size_t) (cc - 0x30)] = v & 0x0f; ringMode[(size_t) (cc - 0x30)] = (v >> 4) & 3; }
            if (cc >= 64 && cc < 74) { digits[(size_t) (73 - cc)] = read (v); points[(size_t) (73 - cc)] = (v & 64) != 0; }
            if (cc == 74) sign[1] = read (v);
            if (cc == 75) sign[0] = read (v);
        }

        juce::String clock() const
        {
            juce::String s;
            for (size_t i = 0; i < 10; ++i) { s << juce::String::charToString ((juce::juce_wchar) digits[i]); if (points[i]) s << "."; }
            return s;
        }
        juce::String says() const { return juce::String (sign.data(), 2); }
        juce::String valueOn (int strip) const { return juce::String (bottom.data() + strip * 7, 6).trim(); }

        juce::String nameOn (int strip) const { return juce::String (top.data() + strip * 7, 6); }
        bool lit (int note) const { auto it = led.find (note); return it != led.end() && it->second; }

        static Messages press (int note, bool down) { return { juce::MidiMessage::noteOn (1, note, (juce::uint8) (down ? 127 : 0)) }; }
        static Messages touch (int strip, bool down) { return press (0x68 + strip, down); }
        static Messages move (int strip, double pos) { return { juce::MidiMessage::pitchWheel (strip + 1, juce::jlimit (0, 16383, juce::roundToInt (pos * 16383.0))) }; }
        static Messages turn (int strip, int delta) { return { juce::MidiMessage::controllerEvent (1, 0x10 + strip, delta > 0 ? delta : 0x40 | -delta) }; }
        static Messages jog (int delta) { return { juce::MidiMessage::controllerEvent (1, 60, delta > 0 ? delta : 64 - delta) }; }

    private:
        int id;
    };
}

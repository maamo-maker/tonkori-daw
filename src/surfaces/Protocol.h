#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>

/*  Build 56: control surfaces over MIDI. The two protocols, as codecs with no engine in them.

    A surface sends Input (a fader moved or touched, a V-pot turned, a button pressed); the host sends it feedback
    (fader positions for the motors, LEDs, meters, the scribble strips' names, the V-pot rings). Strips are 0 to 7;
    strip 8 is the master fader where there is one.

    HUI (Mackie, 1997), as the published reverse-engineered descriptions give it (no vendor documentation used):
      - ping: the host sends note-on 0, velocity 0, about once a second; the surface answers velocity 127
      - switches: CC 15 (0x0F) chooses a zone, CC 47 (0x2F) gives the port, +0x40 when pressed;
        LEDs back the same way on CC 12 (0x0C) and CC 44 (0x2C)
      - zones 0-7 are the strips: port 0 fader touch, 1 select, 2 mute, 3 solo, 4 auto, 5 V-select, 6 insert,
        7 record ready; zone 10 (0x0A): channel left, bank left, channel right, bank right;
        zone 14 (0x0E), the transport: 1 rewind, 2 fast forward, 3 stop, 4 play, 5 record;
        zone 15 (0x0F): 0 return to zero, 3 loop
      - faders: CC 0-7 (high 7 bits) and CC 32-39 (low 7 bits), 14 bits
      - V-pots: CC 64-71 (0x40-0x47), above 64 clockwise by value - 64, below 64 counter-clockwise by value
      - V-pot rings: CC 16-23 (0x10-0x17), 1 to 11 a single LED, +0x40 the LED under the knob
      - meters: polyphonic aftertouch, note = strip, value = side * 16 + level (0 off to 12 clip)
      - scribble strips: SysEx F0 00 00 66 05 00 10 strip c1 c2 c3 c4 F7 (four characters)
    Mackie Control (MCU and its Extender, and the many surfaces that speak it):
      - faders: pitch bend, MIDI channel 1-8 for the strips and 9 for the master; touch: notes 104-112
        (0x68-0x70), velocity 127 touched, 0 released
      - buttons and their LEDs: notes, 127 pressed or lit, 0 released or dark (1 flashes): record ready 0-7,
        solo 8-15, mute 16-23, select 24-31, V-select 32-39, bank left/right 46/47, channel left/right 48/49,
        cycle 86, rewind 91, fast forward 92, stop 93, play 94, record 95
      - V-pots: CC 16-23 (0x10-0x17), 1-63 clockwise, 65-127 counter-clockwise (by value - 64)
      - V-pot rings: CC 48-55 (0x30-0x37): mode * 16 + position (0-11), +0x40 the centre LED
      - meters: channel pressure, value = strip * 16 + level (0 to 12); level 14 sets the overload LED
      - the display: SysEx F0 00 00 66 14 12 offset text F7 (Extender: 15), 56 characters a row, 7 a strip;
        names go on the top row */

namespace tonkori::surfaces
{
    enum class Button
    {
        none, select, mute, solo, arm, vSelect, faderTouch,
        bankLeft, bankRight, channelLeft, channelRight,
        rewind, fastForward, stop, play, record, loop, returnToZero
    };

    inline juce::String buttonName (Button b)
    {
        switch (b)
        {
            case Button::select: return "Select";        case Button::mute: return "Mute";
            case Button::solo: return "Solo";            case Button::arm: return "Record Ready";
            case Button::vSelect: return "V-Select";     case Button::faderTouch: return "Fader Touch";
            case Button::bankLeft: return "Bank Left";   case Button::bankRight: return "Bank Right";
            case Button::channelLeft: return "Channel Left"; case Button::channelRight: return "Channel Right";
            case Button::rewind: return "Rewind";        case Button::fastForward: return "Fast Forward";
            case Button::stop: return "Stop";            case Button::play: return "Play";
            case Button::record: return "Record";        case Button::loop: return "Loop";
            case Button::returnToZero: return "Return to Zero";
            case Button::none: break;
        }
        return "None";
    }

    /** True for the buttons that belong to a strip. */
    inline bool isStripButton (Button b) { return b == Button::select || b == Button::mute || b == Button::solo || b == Button::arm || b == Button::vSelect || b == Button::faderTouch; }

    struct Input
    {
        enum class Type { fader, button, vpot, pong };
        Type type = Type::button;
        int strip = -1;           // 0-7, 8 the master; -1 for buttons that belong to no strip
        double value = 0;         // fader: 0..1
        int delta = 0;            // V-pot: ticks, + clockwise
        Button button = Button::none;
        bool pressed = false;
    };

    using Out = std::function<void (const juce::MidiMessage&)>;

    //==============================================================================
    class Protocol
    {
    public:
        virtual ~Protocol() = default;
        virtual juce::String name() const = 0;
        virtual int strips() const = 0;               // channel strips (8)
        virtual bool hasMaster() const = 0;
        virtual int nameLength() const = 0;           // characters per scribble strip

        /** Reads one message from the surface; emit is called for each input it makes. Keeps the state a protocol
            needs between messages (HUI's zone, a fader's high byte). */
        virtual void parse (const juce::MidiMessage&, const std::function<void (const Input&)>& emit) = 0;

        virtual void fader (int strip, double position, const Out&) = 0;           // 0..1
        virtual void led (Button, int strip, bool on, const Out&) = 0;
        virtual void meter (int strip, double db, const Out&) = 0;                  // the strip's level, dBFS
        virtual void name (int strip, const juce::String&, const Out&) = 0;
        virtual void ring (int strip, double pan, const Out&) = 0;                  // pan -1..1
        /** Called about once a second (HUI's ping). */
        virtual void keepAlive (const Out&) {}

        /** 0 (off) to 12 (clip): the twelve LEDs of a HUI or Mackie meter. */
        static int meterLevel (double db)
        {
            static const double steps[] = { -60, -50, -40, -30, -20, -14, -10, -8, -6, -4, -2, 0 };
            int level = 0;
            for (int i = 0; i < 12; ++i) if (db >= steps[i]) level = i + 1;
            return level;
        }

        /** Characters a surface can show: printable ASCII, the rest as spaces. */
        static juce::String displayable (const juce::String& s, int length)
        {
            juce::String r;
            for (auto c : s)
            {
                if ((int) r.length() >= length) break;
                r << (c >= 32 && c < 127 ? juce::String::charToString (c) : juce::String (" "));
            }
            return r.paddedRight (' ', length);
        }
    };

    //==============================================================================
    class Hui : public Protocol
    {
    public:
        juce::String name() const override { return "HUI"; }
        int strips() const override { return 8; }
        bool hasMaster() const override { return false; }
        int nameLength() const override { return 4; }

        void parse (const juce::MidiMessage& m, const std::function<void (const Input&)>& emit) override
        {
            if (m.isNoteOn() && m.getNoteNumber() == 0) { Input i; i.type = Input::Type::pong; emit (i); return; }
            if (! m.isController() || m.getChannel() != 1) return;
            const int cc = m.getControllerNumber(), v = m.getControllerValue();
            if (cc == 0x0f) { zone = v; return; }
            if (cc == 0x2f)
            {
                const int port = v & 0x0f;
                const bool down = (v & 0x40) != 0;
                Input i;
                i.type = Input::Type::button;
                i.pressed = down;
                if (zone >= 0 && zone < 8)
                {
                    static const Button strip[] = { Button::faderTouch, Button::select, Button::mute, Button::solo, Button::none, Button::vSelect, Button::none, Button::arm };
                    if (port < 8) { i.button = strip[port]; i.strip = zone; }
                }
                else if (zone == 0x0a)
                {
                    static const Button nav[] = { Button::channelLeft, Button::bankLeft, Button::channelRight, Button::bankRight };
                    if (port < 4) i.button = nav[port];
                }
                else if (zone == 0x0e)
                {
                    static const Button tr[] = { Button::none, Button::rewind, Button::fastForward, Button::stop, Button::play, Button::record };
                    if (port < 6) i.button = tr[port];
                }
                else if (zone == 0x0f)
                {
                    if (port == 0) i.button = Button::returnToZero;
                    if (port == 3) i.button = Button::loop;
                }
                if (i.button != Button::none) emit (i);
                return;
            }
            if (cc < 8) { hi[(size_t) cc] = v; return; }
            if (cc >= 0x20 && cc < 0x28)
            {
                const int s = cc - 0x20;
                Input i;
                i.type = Input::Type::fader;
                i.strip = s;
                i.value = (double) ((hi[(size_t) s] << 7) | v) / 16383.0;
                emit (i);
                return;
            }
            if (cc >= 0x40 && cc < 0x48)
            {
                Input i;
                i.type = Input::Type::vpot;
                i.strip = cc - 0x40;
                i.delta = v > 0x40 ? v - 0x40 : -v;
                if (i.delta != 0) emit (i);
            }
        }

        void fader (int strip, double position, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            const int v = juce::jlimit (0, 16383, juce::roundToInt (position * 16383.0));
            out (juce::MidiMessage::controllerEvent (1, strip, v >> 7));
            out (juce::MidiMessage::controllerEvent (1, 0x20 + strip, v & 0x7f));
        }

        void led (Button b, int strip, bool on, const Out& out) override
        {
            int z = -1, p = -1;
            switch (b)
            {
                case Button::select: z = strip; p = 1; break;
                case Button::mute:   z = strip; p = 2; break;
                case Button::solo:   z = strip; p = 3; break;
                case Button::vSelect: z = strip; p = 5; break;
                case Button::arm:    z = strip; p = 7; break;
                case Button::rewind: z = 0x0e; p = 1; break;
                case Button::fastForward: z = 0x0e; p = 2; break;
                case Button::stop:   z = 0x0e; p = 3; break;
                case Button::play:   z = 0x0e; p = 4; break;
                case Button::record: z = 0x0e; p = 5; break;
                case Button::loop:   z = 0x0f; p = 3; break;
                default: break;
            }
            if (z < 0 || p < 0 || (isStripButton (b) && (strip < 0 || strip > 7))) return;
            out (juce::MidiMessage::controllerEvent (1, 0x0c, z));
            out (juce::MidiMessage::controllerEvent (1, 0x2c, (on ? 0x40 : 0) | p));
        }

        void meter (int strip, double db, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            const int level = meterLevel (db);
            for (int side = 0; side < 2; ++side)
                out (juce::MidiMessage::aftertouchChange (1, strip, side * 16 + level));
        }

        void name (int strip, const juce::String& text, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            const auto t = displayable (text, 4);
            juce::uint8 d[] = { 0x00, 0x00, 0x66, 0x05, 0x00, 0x10, (juce::uint8) strip, 0, 0, 0, 0 };
            for (int i = 0; i < 4; ++i) d[7 + i] = (juce::uint8) t[i];
            out (juce::MidiMessage::createSysExMessage (d, (int) sizeof (d)));
        }

        void ring (int strip, double pan, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            const int pos = 1 + juce::jlimit (0, 10, juce::roundToInt ((pan + 1.0) * 5.0));     // 1..11, 6 the centre
            out (juce::MidiMessage::controllerEvent (1, 0x10 + strip, pos));
        }

        void keepAlive (const Out& out) override { out (juce::MidiMessage::noteOn (1, 0, (juce::uint8) 0)); }

    private:
        int zone = -1;
        std::array<int, 8> hi {};
    };

    //==============================================================================
    class Mackie : public Protocol
    {
    public:
        explicit Mackie (bool extender = false) : isExtender (extender) {}

        juce::String name() const override { return isExtender ? "Mackie Control Extender" : "Mackie Control"; }
        int strips() const override { return 8; }
        bool hasMaster() const override { return ! isExtender; }
        int nameLength() const override { return 6; }

        void parse (const juce::MidiMessage& m, const std::function<void (const Input&)>& emit) override
        {
            if (m.isPitchWheel())
            {
                const int ch = m.getChannel() - 1;
                if (ch < 0 || ch > (hasMaster() ? 8 : 7)) return;
                Input i;
                i.type = Input::Type::fader;
                i.strip = ch;
                i.value = (double) m.getPitchWheelValue() / 16383.0;
                emit (i);
                return;
            }
            if (m.isNoteOnOrOff())
            {
                const int n = m.getNoteNumber();
                const bool down = m.isNoteOn() && m.getVelocity() > 0;
                Input i;
                i.type = Input::Type::button;
                i.pressed = down;
                if (n < 8)       { i.button = Button::arm; i.strip = n; }
                else if (n < 16) { i.button = Button::solo; i.strip = n - 8; }
                else if (n < 24) { i.button = Button::mute; i.strip = n - 16; }
                else if (n < 32) { i.button = Button::select; i.strip = n - 24; }
                else if (n < 40) { i.button = Button::vSelect; i.strip = n - 32; }
                else if (n >= 0x68 && n <= 0x70) { i.button = Button::faderTouch; i.strip = n - 0x68; }
                else
                {
                    switch (n)
                    {
                        case 46: i.button = Button::bankLeft; break;
                        case 47: i.button = Button::bankRight; break;
                        case 48: i.button = Button::channelLeft; break;
                        case 49: i.button = Button::channelRight; break;
                        case 86: i.button = Button::loop; break;
                        case 91: i.button = Button::rewind; break;
                        case 92: i.button = Button::fastForward; break;
                        case 93: i.button = Button::stop; break;
                        case 94: i.button = Button::play; break;
                        case 95: i.button = Button::record; break;
                        default: break;
                    }
                }
                if (i.button != Button::none) emit (i);
                return;
            }
            if (m.isController())
            {
                const int cc = m.getControllerNumber(), v = m.getControllerValue();
                if (cc >= 0x10 && cc < 0x18)
                {
                    Input i;
                    i.type = Input::Type::vpot;
                    i.strip = cc - 0x10;
                    i.delta = (v & 0x40) ? -(v & 0x3f) : (v & 0x3f);
                    if (i.delta != 0) emit (i);
                }
            }
        }

        void fader (int strip, double position, const Out& out) override
        {
            if (strip < 0 || strip > (hasMaster() ? 8 : 7)) return;
            out (juce::MidiMessage::pitchWheel (strip + 1, juce::jlimit (0, 16383, juce::roundToInt (position * 16383.0))));
        }

        static int noteFor (Button b, int strip)
        {
            switch (b)
            {
                case Button::arm: return strip;
                case Button::solo: return 8 + strip;
                case Button::mute: return 16 + strip;
                case Button::select: return 24 + strip;
                case Button::vSelect: return 32 + strip;
                case Button::bankLeft: return 46;
                case Button::bankRight: return 47;
                case Button::channelLeft: return 48;
                case Button::channelRight: return 49;
                case Button::loop: return 86;
                case Button::rewind: return 91;
                case Button::fastForward: return 92;
                case Button::stop: return 93;
                case Button::play: return 94;
                case Button::record: return 95;
                default: return -1;
            }
        }

        void led (Button b, int strip, bool on, const Out& out) override
        {
            if (isStripButton (b) && (strip < 0 || strip > 7)) return;
            if (isExtender && ! isStripButton (b)) return;
            const int n = noteFor (b, strip);
            if (n >= 0) out (juce::MidiMessage::noteOn (1, n, (juce::uint8) (on ? 127 : 0)));
        }

        void meter (int strip, double db, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            out (juce::MidiMessage::channelPressureChange (1, strip * 16 + meterLevel (db)));
        }

        void name (int strip, const juce::String& text, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            const auto t = displayable (text, 6) + " ";
            juce::uint8 d[13] = { 0x00, 0x00, 0x66, (juce::uint8) (isExtender ? 0x15 : 0x14), 0x12, (juce::uint8) (strip * 7) };
            for (int i = 0; i < 7; ++i) d[6 + i] = (juce::uint8) t[i];
            out (juce::MidiMessage::createSysExMessage (d, (int) sizeof (d)));
        }

        void ring (int strip, double pan, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            const int pos = 1 + juce::jlimit (0, 10, juce::roundToInt ((pan + 1.0) * 5.0));   // single LED, 1..11
            out (juce::MidiMessage::controllerEvent (1, 0x30 + strip, pos));
        }

    private:
        bool isExtender = false;
    };

    inline std::unique_ptr<Protocol> makeProtocol (const juce::String& type)
    {
        if (type == "hui") return std::make_unique<Hui>();
        if (type == "mcu-xt") return std::make_unique<Mackie> (true);
        return std::make_unique<Mackie> (false);
    }
}

#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <set>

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
      - what the knobs do, zone 11 (0x0B): 2 pan, 3 to 7 send E, D, C, B, A; the cursor's zone 13 (0x0D): 1 left, 3 right,
        5 scrub, 6 shuttle; the plug-in section, zone 28 (0x1C): 0 insert/parameter, 2 to 5 its four buttons, 6 bypass
      - faders: CC 0-7 (high 7 bits) and CC 32-39 (low 7 bits), 14 bits
      - V-pots: CC 64-71 (0x40-0x47), above 64 clockwise by value - 64, below 64 counter-clockwise by value
      - the plug-in section's four knobs: CC 72-75 (0x48-0x4B), its scroll knob: CC 76 (0x4C), read as a V-pot
      - V-pot rings: CC 16-23 (0x10-0x17), 1 to 11 a single LED, +0x20 lit up to it, +0x40 the LED under the knob;
        the plug-in section's: CC 24-27 (0x18-0x1B)
      - the jog wheel: CC 13 (0x0D), above 64 forwards by value - 64, below 64 back by value
      - the timecode display: SysEx F0 00 00 66 05 00 11 d0 d1 ... F7, eight digits, the last one first; +0x10 a point
        after the digit; its lights, zone 22 (0x16): 0 timecode, 1 feet, 2 beats, 3 rude solo
      - the plug-in section's display (2 rows of 40): SysEx F0 00 00 66 05 00 12 zone c1 ... c10 F7, zones 0-3 the top row
      - meters: polyphonic aftertouch, note = strip, value = side * 16 + level (0 off to 12 clip)
      - scribble strips: SysEx F0 00 00 66 05 00 10 strip c1 c2 c3 c4 F7 (four characters)
    Mackie Control (MCU and its Extender, and the many surfaces that speak it):
      - faders: pitch bend, MIDI channel 1-8 for the strips and 9 for the master; touch: notes 104-112
        (0x68-0x70), velocity 127 touched, 0 released
      - buttons and their LEDs: notes, 127 pressed or lit, 0 released or dark (1 flashes): record ready 0-7,
        solo 8-15, mute 16-23, select 24-31, V-select 32-39, bank left/right 46/47, channel left/right 48/49,
        cycle 86, rewind 91, fast forward 92, stop 93, play 94, record 95; what the knobs do: send 41, pan 42,
        plug-in 43; SMPTE/beats 53; the cursor's up 96, down 97, left 98, right 99; scrub 101
      - the jog wheel: CC 60 (0x3C), 1-63 forwards, 65-127 back (by value - 64)
      - the timecode display: CC 64-73 (0x40-0x49), ten digits from the right, six-bit characters, +0x40 a point after
        it; its lights: notes 113 (SMPTE), 114 (beats), and 115 rude solo. The two-digit display beside it, which says
        what the knobs do: CC 75 (0x4B) the first digit, 74 (0x4A) the second
      - V-pots: CC 16-23 (0x10-0x17), 1-63 clockwise, 65-127 counter-clockwise (by value - 64)
      - V-pot rings: CC 48-55 (0x30-0x37): mode * 16 + position (0-11), +0x40 the centre LED
      - meters: channel pressure, value = strip * 16 + level (0 to 12); level 14 sets the overload LED
      - the display: SysEx F0 00 00 66 14 12 offset text F7 (Extender: 15), 56 characters a row, 7 a strip;
        names go on the top row (offset 0), what the knobs are set to on the second (offset 56) */

namespace tonkori::surfaces
{
    enum class Button
    {
        none, select, mute, solo, arm, vSelect, faderTouch,
        bankLeft, bankRight, channelLeft, channelRight,
        rewind, fastForward, stop, play, record, loop, returnToZero,
        knobsPan, knobsSend, knobsPlugin,             // what the strips' knobs do (HUI: a button for each send, its number in Input::index)
        left, right, up, down, scrub, shuttle, timeFormat,
        plugList, plugSelect, plugBypass,             // HUI's plug-in section (its four buttons: Input::index)
        ledTimecode, ledBeats, ledRudeSolo            // lights that are no buttons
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
            case Button::knobsPan: return "Pan";         case Button::knobsSend: return "Send";
            case Button::knobsPlugin: return "Plug-in";  case Button::left: return "Left";
            case Button::right: return "Right";          case Button::up: return "Up";
            case Button::down: return "Down";            case Button::scrub: return "Scrub";
            case Button::shuttle: return "Shuttle";      case Button::timeFormat: return "SMPTE/Beats";
            case Button::plugList: return "Insert/Param"; case Button::plugSelect: return "Plug-in Select";
            case Button::plugBypass: return "Bypass";    case Button::ledTimecode: return "Timecode";
            case Button::ledBeats: return "Beats";       case Button::ledRudeSolo: return "Rude Solo";
            case Button::none: break;
        }
        return "None";
    }

    /** True for the buttons that belong to a strip. */
    inline bool isStripButton (Button b) { return b == Button::select || b == Button::mute || b == Button::solo || b == Button::arm || b == Button::vSelect || b == Button::faderTouch; }

    struct Input
    {
        enum class Type { fader, button, vpot, pong, jog, plugKnob, plugScroll };
        Type type = Type::button;
        int strip = -1;           // 0-7, 8 the master; -1 for buttons that belong to no strip
        double value = 0;         // fader: 0..1
        int delta = 0;            // knobs and the wheel: ticks, + clockwise
        int index = -1;           // which send, or which of a HUI's four plug-in knobs or buttons
        Button button = Button::none;
        bool pressed = false;
    };

    using Out = std::function<void (const juce::MidiMessage&)>;

    /** The time as a surface shows it: up to four groups of digits (hours, minutes, seconds and frames; bars, beats and ticks). */
    struct Time
    {
        enum class Kind { none, timecode, beats };
        Kind kind = Kind::none;
        std::array<int, 4> parts {};                  // timecode: h m s f; beats: bar, beat, ticks
        bool negative = false;
        bool operator== (const Time& o) const { return kind == o.kind && parts == o.parts && negative == o.negative; }
    };

    /** How a knob's ring shows where it is. */
    enum class Ring { off, single, level };           // dark; one light (pan); lit up to it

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
        virtual void ring (int strip, double position, Ring, const Out&) = 0;        // 0..1
        /** What the strip's knob is set to, where there is a second row for it. */
        virtual void value (int, const juce::String&, const Out&) {}
        virtual void time (const Time&, const Out&) {}
        /** What the knobs do, in two characters, where there is a display for it. */
        virtual void assignment (const juce::String&, const Out&) {}
        /** A plug-in's parameters have knobs of their own (a HUI's four), or take the strips' (0). */
        virtual int plugKnobs() const { return 0; }
        virtual void plug (int, const juce::String& /*name*/, const juce::String& /*value*/, double /*position*/, Ring, const Out&) {}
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
        static int ringValue (double position, Ring r)
        {
            if (r == Ring::off) return 0;
            const int at = 1 + juce::jlimit (0, 10, juce::roundToInt (position * 10.0));      // 1..11, 6 the centre
            return r == Ring::level ? 0x20 + at : at;
        }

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
                else if (zone == 0x0b)
                {
                    if (port == 2) i.button = Button::knobsPan;
                    if (port >= 3 && port < 8) { i.button = Button::knobsSend; i.index = 7 - port; }
                }
                else if (zone == 0x0d)
                {
                    static const Button cursor[] = { Button::down, Button::left, Button::none, Button::right, Button::up, Button::scrub, Button::shuttle };
                    if (port < 7) i.button = cursor[port];
                }
                else if (zone == 0x1c)
                {
                    if (port == 0) i.button = Button::plugList;
                    if (port >= 2 && port < 6) { i.button = Button::plugSelect; i.index = port - 2; }
                    if (port == 6) i.button = Button::plugBypass;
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
            if ((cc >= 0x40 && cc < 0x4d) || cc == 0x0d)
            {
                Input i;
                i.type = cc == 0x0d ? Input::Type::jog : cc < 0x48 ? Input::Type::vpot : cc < 0x4c ? Input::Type::plugKnob : Input::Type::plugScroll;
                if (i.type == Input::Type::vpot) i.strip = cc - 0x40;
                if (i.type == Input::Type::plugKnob) i.index = cc - 0x48;
                i.delta = v > 0x40 ? v - 0x40 : v < 0x40 ? -v : 0;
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
                case Button::knobsPan: z = 0x0b; p = 2; break;
                case Button::knobsSend: z = 0x0b; p = 7 - juce::jlimit (0, 4, strip); break;      // (its number in the strip's place)
                case Button::scrub:  z = 0x0d; p = 5; break;
                case Button::shuttle: z = 0x0d; p = 6; break;
                case Button::plugList: z = 0x1c; p = 0; break;
                case Button::plugBypass: z = 0x1c; p = 6; break;
                case Button::ledTimecode: z = 0x16; p = 0; break;
                case Button::ledBeats: z = 0x16; p = 2; break;
                case Button::ledRudeSolo: z = 0x16; p = 3; break;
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

        void ring (int strip, double position, Ring r, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            out (juce::MidiMessage::controllerEvent (1, 0x10 + strip, ringValue (position, r)));
        }

        void time (const Time& t, const Out& out) override
        {
            // eight digits, the last one first: HH.MM.SS.FF, or BBB.bb.ttt
            juce::String s;
            std::set<int> points;
            if (t.kind == Time::Kind::timecode)
            {
                for (int k = 0; k < 4; ++k) s << juce::String (t.parts[(size_t) k] % 100).paddedLeft ('0', 2);
                points = { 1, 3, 5 };
            }
            else if (t.kind == Time::Kind::beats)
            {
                s << juce::String (t.parts[0] % 1000).paddedLeft ('0', 3) << juce::String (t.parts[1] % 100).paddedLeft ('0', 2) << juce::String (t.parts[2] % 1000).paddedLeft ('0', 3);
                points = { 2, 4 };
            }
            else s = "00000000";
            juce::uint8 d[] = { 0x00, 0x00, 0x66, 0x05, 0x00, 0x11, 0, 0, 0, 0, 0, 0, 0, 0 };
            for (int k = 0; k < 8; ++k) d[6 + k] = (juce::uint8) ((s[7 - k] - '0') | (points.count (7 - k) > 0 ? 0x10 : 0));
            out (juce::MidiMessage::createSysExMessage (d, (int) sizeof (d)));
        }

        int plugKnobs() const override { return 4; }

        void plug (int i, const juce::String& nm, const juce::String& v, double position, Ring r, const Out& out) override
        {
            if (i < 0 || i > 3) return;
            for (int row = 0; row < 2; ++row)
            {
                const auto t = displayable (row == 0 ? nm : v, 9) + " ";
                juce::uint8 d[17] = { 0x00, 0x00, 0x66, 0x05, 0x00, 0x12, (juce::uint8) (row * 4 + i) };
                for (int k = 0; k < 10; ++k) d[7 + k] = (juce::uint8) t[k];
                out (juce::MidiMessage::createSysExMessage (d, (int) sizeof (d)));
            }
            out (juce::MidiMessage::controllerEvent (1, 0x18 + i, ringValue (position, r)));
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
                        case 41: i.button = Button::knobsSend; break;
                        case 42: i.button = Button::knobsPan; break;
                        case 43: i.button = Button::knobsPlugin; break;
                        case 53: i.button = Button::timeFormat; break;
                        case 86: i.button = Button::loop; break;
                        case 91: i.button = Button::rewind; break;
                        case 92: i.button = Button::fastForward; break;
                        case 93: i.button = Button::stop; break;
                        case 94: i.button = Button::play; break;
                        case 95: i.button = Button::record; break;
                        case 96: i.button = Button::up; break;
                        case 97: i.button = Button::down; break;
                        case 98: i.button = Button::left; break;
                        case 99: i.button = Button::right; break;
                        case 101: i.button = Button::scrub; break;
                        default: break;
                    }
                }
                if (i.button != Button::none) emit (i);
                return;
            }
            if (m.isController())
            {
                const int cc = m.getControllerNumber(), v = m.getControllerValue();
                if ((cc >= 0x10 && cc < 0x18) || cc == 0x3c)
                {
                    Input i;
                    i.type = cc == 0x3c ? Input::Type::jog : Input::Type::vpot;
                    i.strip = cc == 0x3c ? -1 : cc - 0x10;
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
                case Button::knobsSend: return 41;
                case Button::knobsPan: return 42;
                case Button::knobsPlugin: return 43;
                case Button::loop: return 86;
                case Button::rewind: return 91;
                case Button::fastForward: return 92;
                case Button::stop: return 93;
                case Button::play: return 94;
                case Button::record: return 95;
                case Button::scrub: return 101;
                case Button::ledTimecode: return 113;
                case Button::ledBeats: return 114;
                case Button::ledRudeSolo: return 115;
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

        void name (int strip, const juce::String& text, const Out& out) override  { write (strip * 7, strip, text, out); }
        void value (int strip, const juce::String& text, const Out& out) override { write (56 + strip * 7, strip, text, out); }

        void ring (int strip, double position, Ring r, const Out& out) override
        {
            if (strip < 0 || strip > 7) return;
            out (juce::MidiMessage::controllerEvent (1, 0x30 + strip, ringValue (position, r)));
        }

        void time (const Time& t, const Out& out) override
        {
            if (isExtender) return;
            // ten digits: three for the hours or the bar, two for the minutes or the beat, two for the seconds, three for the frames or the ticks
            juce::String s;
            std::set<int> points;
            const auto two = [] (int v) { return juce::String (v % 100).paddedLeft ('0', 2); };
            if (t.kind == Time::Kind::timecode)
            {
                s << (t.negative ? "-" : " ") << two (t.parts[0]) << two (t.parts[1]) << two (t.parts[2]) << juce::String (t.parts[3]).paddedLeft ('0', 2).paddedLeft (' ', 3);
                points = { 2, 4, 6 };
            }
            else if (t.kind == Time::Kind::beats)
            {
                s << juce::String (t.parts[0] % 1000).paddedLeft (' ', 3) << two (t.parts[1]) << "  " << juce::String (t.parts[2] % 1000).paddedLeft ('0', 3);
                points = { 2, 4 };
            }
            else s = "          ";
            for (int k = 0; k < 10; ++k) out (juce::MidiMessage::controllerEvent (1, 0x40 + k, digit (s[9 - k], points.count (9 - k) > 0)));
        }

        void assignment (const juce::String& text, const Out& out) override
        {
            if (isExtender) return;
            const auto t = displayable (text, 2);
            out (juce::MidiMessage::controllerEvent (1, 0x4b, digit (t[0], false)));
            out (juce::MidiMessage::controllerEvent (1, 0x4a, digit (t[1], false)));
        }

    private:
        bool isExtender = false;

        /** A character of the seven-segment displays: letters are 1 to 26, the rest as in ASCII. */
        static int digit (juce::juce_wchar c, bool point)
        {
            c = juce::CharacterFunctions::toUpperCase (c);
            const int v = c >= 'A' && c <= 'Z' ? c - 'A' + 1 : c >= 0x20 && c < 0x40 ? (int) c : 0x20;
            return v | (point ? 0x40 : 0);
        }

        void write (int offset, int strip, const juce::String& text, const Out& out)
        {
            if (strip < 0 || strip > 7) return;
            const auto t = displayable (text, 6) + " ";
            juce::uint8 d[13] = { 0x00, 0x00, 0x66, (juce::uint8) (isExtender ? 0x15 : 0x14), 0x12, (juce::uint8) offset };
            for (int i = 0; i < 7; ++i) d[6 + i] = (juce::uint8) t[i];
            out (juce::MidiMessage::createSysExMessage (d, (int) sizeof (d)));
        }
    };

    inline std::unique_ptr<Protocol> makeProtocol (const juce::String& type)
    {
        if (type == "hui") return std::make_unique<Hui>();
        if (type == "mcu-xt") return std::make_unique<Mackie> (true);
        return std::make_unique<Mackie> (false);
    }
}

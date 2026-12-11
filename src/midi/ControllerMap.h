#pragma once

#include <JuceHeader.h>
#include <optional>
#include <vector>

/*  MIDI learn, the parts with no engine in them: what a MIDI message says as a control (the parser), which control
    and which kind of encoder a few messages are (the learner), what a control's value does to its target (the value
    maths, with pick-up), and the map of controls to targets with its session form.

    Controls:
      - 7-bit CC (0 to 127), and 14-bit CC: CC 0 to 31 as the MSB with CC 32 to 63 as its LSB (the MSB alone sets
        the LSB to 0, as the MIDI 1.0 spec says);
      - NRPN: CC 99 and 98 select the parameter, CC 6 and 38 carry its 14-bit value, CC 96 and 97 step it;
        RPNs (CC 101 and 100: pitch-bend range and tuning) are no controls;
      - pitch bend (14-bit), and notes (a pad or a key: a press and a release).
    Modes: absolute; relative encoders in their three common forms (two's complement: 1 up, 127 down; signed bit:
    1 up, 65 down; offset: 65 up, 63 down), a step being 1/128 of the range; toggle (each press flips);
    momentary (on while held). */

namespace tonkori::midictl
{
    enum class Kind { cc7, cc14, nrpn, pitchBend, note };
    enum class Mode { absolute, relativeTwos, relativeSigned, relativeOffset, toggle, momentary };

    inline juce::String kindKey (Kind k)
    {
        switch (k)
        {
            case Kind::cc7:       return "cc";
            case Kind::cc14:      return "cc14";
            case Kind::nrpn:      return "nrpn";
            case Kind::pitchBend: return "pitchbend";
            case Kind::note:      return "note";
        }
        return "cc";
    }

    inline Kind kindFromKey (const juce::String& s)
    {
        for (auto k : { Kind::cc7, Kind::cc14, Kind::nrpn, Kind::pitchBend, Kind::note })
            if (kindKey (k) == s) return k;
        return Kind::cc7;
    }

    inline juce::String modeKey (Mode m)
    {
        switch (m)
        {
            case Mode::absolute:       return "absolute";
            case Mode::relativeTwos:   return "relative-twos";
            case Mode::relativeSigned: return "relative-signed";
            case Mode::relativeOffset: return "relative-offset";
            case Mode::toggle:         return "toggle";
            case Mode::momentary:      return "momentary";
        }
        return "absolute";
    }

    inline Mode modeFromKey (const juce::String& s)
    {
        for (auto m : { Mode::absolute, Mode::relativeTwos, Mode::relativeSigned, Mode::relativeOffset, Mode::toggle, Mode::momentary })
            if (modeKey (m) == s) return m;
        return Mode::absolute;
    }

    inline juce::String modeName (Mode m)
    {
        switch (m)
        {
            case Mode::absolute:       return "Absolute";
            case Mode::relativeTwos:   return "Relative (1 up, 127 down)";
            case Mode::relativeSigned: return "Relative (1 up, 65 down)";
            case Mode::relativeOffset: return "Relative (65 up, 63 down)";
            case Mode::toggle:         return "Toggle";
            case Mode::momentary:      return "Momentary";
        }
        return {};
    }

    inline bool isRelative (Mode m) { return m == Mode::relativeTwos || m == Mode::relativeSigned || m == Mode::relativeOffset; }

    //==============================================================================
    /** A control on a MIDI device. In a mapping, an empty input means any input and channel 0 means any channel. */
    struct Control
    {
        juce::String input;
        int channel = 1;          // 1 to 16
        Kind kind = Kind::cc7;
        int number = 0;           // the CC (the MSB's for 14-bit), the NRPN, the note; 0 for pitch bend

        bool operator== (const Control& o) const
        {
            return input == o.input && channel == o.channel && kind == o.kind && number == o.number;
        }

        /** True if an event's concrete control is this one (with this one's "any" input and channel). */
        bool answers (const Control& e) const
        {
            return kind == e.kind && number == e.number && (channel == 0 || channel == e.channel) && (input.isEmpty() || input == e.input);
        }

        juce::String describe() const
        {
            juce::String s;
            switch (kind)
            {
                case Kind::cc7:       s = "CC " + juce::String (number); break;
                case Kind::cc14:      s = "CC " + juce::String (number) + "/" + juce::String (number + 32) + " (14-bit)"; break;
                case Kind::nrpn:      s = "NRPN " + juce::String (number); break;
                case Kind::pitchBend: s = "Pitch bend"; break;
                case Kind::note:      s = "Note " + juce::MidiMessage::getMidiNoteName (number, true, true, 3); break;
            }
            s << ", " << (channel == 0 ? juce::String ("any channel") : "ch " + juce::String (channel));
            s << " (" << (input.isEmpty() ? juce::String ("any input") : input) << ")";
            return s;
        }
    };

    /** What one MIDI message says about a control. */
    struct Event
    {
        enum class Type { value, delta, press, release };
        Control control;
        Type type = Type::value;
        int raw = 0;              // value: 0-127 or 0-16383; press: the velocity
        int delta = 0;            // NRPN increment (+1) or decrement (-1)

        int maxRaw() const { return control.kind == Kind::cc7 ? 127 : 16383; }
    };

    //==============================================================================
    /** Reads MIDI messages as control events. Keeps the 14-bit MSBs and the NRPN selection of each input and channel.
        Not thread-safe: one caller at a time. */
    class Parser
    {
    public:
        /** Calls emit (const Event&) for each event the message makes. Returns true if the message was part of an
            NRPN or RPN (a selection or a value) and made no event of its own. */
        template <typename Emit>
        bool feed (const juce::String& input, const juce::MidiMessage& m, Emit&& emit)
        {
            const int ch = m.getChannel();
            if (ch < 1 || ch > 16) return false;
            auto& st = stateFor (input, ch);

            auto make = [&] (Kind k, int number, Event::Type t, int raw, int delta = 0)
            {
                Event e;
                e.control = { input, ch, k, number };
                e.type = t;
                e.raw = raw;
                e.delta = delta;
                emit (e);
            };

            if (m.isController())
            {
                const int n = m.getControllerNumber(), v = m.getControllerValue();
                switch (n)
                {
                    case 99: st.nrpnMsb = v; st.selected = Selected::nrpn; if (v == 127 && st.nrpnLsb == 127) st.selected = Selected::none; return true;
                    case 98: st.nrpnLsb = v; st.selected = Selected::nrpn; if (v == 127 && st.nrpnMsb == 127) st.selected = Selected::none; return true;
                    case 101: case 100: st.selected = Selected::rpn; return true;
                    default: break;
                }
                if (st.selected != Selected::none && (n == 6 || n == 38 || n == 96 || n == 97))
                {
                    if (st.selected == Selected::rpn) return true;
                    const int param = st.nrpnMsb * 128 + st.nrpnLsb;
                    if (n == 6)  { st.dataMsb = v; st.dataLsb = 0; make (Kind::nrpn, param, Event::Type::value, st.dataMsb * 128); }
                    if (n == 38) { st.dataLsb = v; make (Kind::nrpn, param, Event::Type::value, st.dataMsb * 128 + st.dataLsb); }
                    if (n == 96) make (Kind::nrpn, param, Event::Type::delta, 0, 1);
                    if (n == 97) make (Kind::nrpn, param, Event::Type::delta, 0, -1);
                    return false;
                }
                make (Kind::cc7, n, Event::Type::value, v);
                if (n < 32)
                {
                    st.msb[(size_t) n] = v;
                    make (Kind::cc14, n, Event::Type::value, v * 128);
                }
                else if (n < 64)
                {
                    make (Kind::cc14, n - 32, Event::Type::value, st.msb[(size_t) (n - 32)] * 128 + v);
                }
                return false;
            }
            if (m.isPitchWheel())
            {
                make (Kind::pitchBend, 0, Event::Type::value, m.getPitchWheelValue());
                return false;
            }
            if (m.isNoteOn())
            {
                make (Kind::note, m.getNoteNumber(), Event::Type::press, m.getVelocity());
                return false;
            }
            if (m.isNoteOff())          // a note on at velocity 0 is a note off here too
            {
                make (Kind::note, m.getNoteNumber(), Event::Type::release, 0);
                return false;
            }
            return false;
        }

    private:
        enum class Selected { none, nrpn, rpn };
        struct State
        {
            std::array<int, 32> msb {};
            int nrpnMsb = 0, nrpnLsb = 0, dataMsb = 0, dataLsb = 0;
            Selected selected = Selected::none;
        };
        struct Slot { juce::String input; std::array<State, 16> channels; };
        std::vector<Slot> slots;

        State& stateFor (const juce::String& input, int ch)
        {
            for (auto& s : slots)
                if (s.input == input) return s.channels[(size_t) (ch - 1)];
            if (slots.size() >= 64) slots.erase (slots.begin());     // a bound: devices come and go
            slots.push_back ({ input, {} });
            return slots.back().channels[(size_t) (ch - 1)];
        }
    };

    //==============================================================================
    /** A control and the mode to read it in, as the learner proposes them. */
    struct Proposal
    {
        bool valid = false;
        Control control;
        Mode mode = Mode::absolute;
    };

    /** Watches the events of a learn and settles which control was moved and how it encodes its moves. The last
        control moved is the one learnt; its LSB makes a 7-bit CC a 14-bit one. */
    class Learner
    {
    public:
        void reset() { p = {}; values.clear(); }

        const Proposal& proposal() const { return p; }

        /** True if the event comes from the control this learner holds (an LSB to its MSB counts). */
        bool sameControl (const Event& e) const
        {
            if (! p.valid || e.control.input != p.control.input || e.control.channel != p.control.channel) return false;
            const auto& c = p.control;
            switch (e.control.kind)
            {
                case Kind::cc7:
                    if (c.kind == Kind::cc7)  return e.control.number == c.number || (c.number < 32 && e.control.number == c.number + 32);
                    if (c.kind == Kind::cc14) return e.control.number == c.number || e.control.number == c.number + 32;
                    return false;
                case Kind::cc14: return (c.kind == Kind::cc14 || (c.kind == Kind::cc7 && c.number < 32)) && e.control.number == c.number;
                case Kind::nrpn: case Kind::note: case Kind::pitchBend:
                    return c.kind == e.control.kind && c.number == e.control.number;
            }
            return false;
        }

        /** Returns the proposal after this event, or nothing if the event says nothing new. */
        std::optional<Proposal> feed (const Event& e)
        {
            const auto& c = e.control;
            switch (c.kind)
            {
                case Kind::cc14:
                    return std::nullopt;                          // 14-bit is read from the pair of 7-bit events
                case Kind::note:
                    if (! sameControl (e)) start (c, Mode::toggle);
                    return p;
                case Kind::pitchBend:
                    if (! sameControl (e)) start (c, Mode::absolute);
                    return p;
                case Kind::nrpn:
                    if (! sameControl (e)) start (c, Mode::absolute);
                    return p;
                case Kind::cc7:
                    break;
            }

            if (p.valid && p.control.input == c.input && p.control.channel == c.channel)
            {
                if (p.control.kind == Kind::cc14 && (c.number == p.control.number || c.number == p.control.number + 32))
                    return p;
                if (p.control.kind == Kind::cc7 && p.control.number < 32 && c.number == p.control.number + 32)
                {
                    p.control.kind = Kind::cc14;
                    p.mode = Mode::absolute;
                    return p;
                }
                if (p.control.kind == Kind::cc7 && c.number == p.control.number)
                {
                    values.push_back (e.raw);
                    if (values.size() > 16) values.erase (values.begin());
                    p.mode = modeFromValues();
                    return p;
                }
            }
            start (c, Mode::absolute);
            values.push_back (e.raw);
            return p;
        }

    private:
        Proposal p;
        std::vector<int> values;

        void start (const Control& c, Mode m)
        {
            p.valid = true;
            p.control = c;
            p.mode = m;
            values.clear();
        }

        Mode modeFromValues() const
        {
            if (values.size() >= 2 && std::all_of (values.begin(), values.end(), [] (int v) { return v == 0 || v == 127; })
                && std::any_of (values.begin(), values.end(), [] (int v) { return v == 0; }))
                return Mode::toggle;
            if (values.size() < 3) return Mode::absolute;

            auto in = [] (int v, int lo, int hi) { return v >= lo && v <= hi; };
            bool low = false, twosDown = false, signedDown = false, offsetDown = false;
            for (auto v : values)
            {
                if (in (v, 1, 15)) low = true;
                else if (in (v, 113, 127)) twosDown = true;
                else if (in (v, 65, 79)) signedDown = true;     // 65 up: signed's down, offset's up
                else if (in (v, 49, 63)) offsetDown = true;
                else return Mode::absolute;                     // a value in the middle: a knob, not an encoder
            }
            bool repeats = false;
            for (size_t i = 1; i < values.size() && ! repeats; ++i) repeats = values[i] == values[i - 1];
            const int groups = (int) low + (int) twosDown + (int) signedDown + (int) offsetDown;
            if (! repeats && groups < 2) return Mode::absolute;

            if (twosDown) return Mode::relativeTwos;
            if (offsetDown) return Mode::relativeOffset;
            if (signedDown && low) return Mode::relativeSigned;
            if (signedDown) return Mode::relativeOffset;
            return Mode::relativeTwos;
        }
    };

    //==============================================================================
    /** What a control drives: a parameter (a fader, a pan, a send, any plug-in parameter), a track's mute or solo,
        or a transport command. IDs are the engine's item IDs as text, so a mapping finds its target again when the
        session is reopened. */
    struct Target
    {
        enum class Type { parameter, mute, solo, command };
        Type type = Type::parameter;
        juce::String track;       // the track's item ID ("" for the master)
        juce::String plugin;      // the plug-in's item ID (parameters)
        juce::String param;       // the parameter's ID (parameters)
        juce::String command;     // e.g. "transport.playStop"
        juce::String name;        // as shown: "Lead: Volume"

        bool sameAs (const Target& o) const
        {
            if (type != o.type) return false;
            switch (type)
            {
                case Type::parameter: return plugin == o.plugin && param == o.param;
                case Type::mute: case Type::solo: return track == o.track;
                case Type::command: return command == o.command;
            }
            return false;
        }
        bool operator== (const Target& o) const { return sameAs (o) && track == o.track && name == o.name; }

        bool isSwitch() const { return type != Type::parameter; }

        static juce::String typeKey (Type t)
        {
            switch (t)
            {
                case Type::parameter: return "parameter";
                case Type::mute:      return "mute";
                case Type::solo:      return "solo";
                case Type::command:   return "command";
            }
            return "parameter";
        }
        static Type typeFromKey (const juce::String& s)
        {
            for (auto t : { Type::parameter, Type::mute, Type::solo, Type::command })
                if (typeKey (t) == s) return t;
            return Type::parameter;
        }
    };

    struct Mapping
    {
        juce::String id;
        Control control;
        Target target;
        Mode mode = Mode::absolute;
        double min = 0.0, max = 1.0;  // of the target's normalised range
        bool invert = false;
        bool pickup = true;           // absolute controls wait until they pass the parameter's value

        bool operator== (const Mapping& o) const
        {
            return id == o.id && control == o.control && target == o.target && mode == o.mode && min == o.min && max == o.max
                   && invert == o.invert && pickup == o.pickup;
        }
    };

    /** What a mapping remembers between messages: whether it has picked its parameter up, and the last press. */
    struct Follow
    {
        bool pickedUp = false;
        double lastTarget = -1.0;     // where the control last pointed
        double lastSet = -1.0;        // what it last set
        int lastRaw = -1;
    };

    /** The value an event gives the target, from the target's current normalised value; nothing to leave it. */
    inline std::optional<double> apply (const Mapping& m, Follow& f, const Event& e, double current)
    {
        const double lo = std::min (m.min, m.max), hi = std::max (m.min, m.max);
        const bool press = e.type == Event::Type::press || (e.type == Event::Type::value && e.raw * 2 > e.maxRaw() && (f.lastRaw < 0 || f.lastRaw * 2 <= e.maxRaw()));
        const bool release = e.type == Event::Type::release || (e.type == Event::Type::value && e.raw * 2 <= e.maxRaw() && f.lastRaw * 2 > e.maxRaw());
        if (e.type == Event::Type::value) f.lastRaw = e.raw;

        if (m.mode == Mode::toggle)
        {
            if (! press) return std::nullopt;
            return current >= (lo + hi) * 0.5 ? lo : hi;
        }
        if (m.mode == Mode::momentary)
        {
            if (press) return hi;
            if (release) return lo;
            return std::nullopt;
        }
        if (e.type == Event::Type::press) return m.target.isSwitch() ? std::optional<double> (current >= 0.5 ? 0.0 : 1.0) : std::optional<double> (hi);
        if (e.type == Event::Type::release) return std::nullopt;

        const double stepSize = (hi - lo) / 128.0;
        if (e.type == Event::Type::delta || isRelative (m.mode))
        {
            int d = e.delta;
            if (e.type == Event::Type::value)
            {
                const int v = e.control.kind == Kind::cc7 ? e.raw : e.raw / 128;
                if (m.mode == Mode::relativeTwos)        d = v < 64 ? v : v - 128;
                else if (m.mode == Mode::relativeSigned) d = v < 64 ? v : -(v - 64);
                else                                     d = v - 64;
            }
            if (m.invert) d = -d;
            return juce::jlimit (lo, hi, current + d * stepSize);
        }

        double v = (double) e.raw / (double) e.maxRaw();
        if (m.invert) v = 1.0 - v;
        if (m.target.isSwitch()) return v >= 0.5 ? 1.0 : 0.0;
        const double t = m.min + v * (m.max - m.min);
        if (! m.pickup) return t;

        if (f.lastSet >= 0.0 && std::abs (current - f.lastSet) > 1.0e-4) f.pickedUp = false;   // moved by something else
        if (! f.pickedUp)
        {
            const double tolerance = 1.5 * (hi - lo) / e.maxRaw() + 1.0e-9;
            const bool near = std::abs (t - current) <= tolerance;
            const bool crossed = f.lastTarget >= 0.0 && (f.lastTarget - current) * (t - current) <= 0.0;
            f.lastTarget = t;
            if (! near && ! crossed) return std::nullopt;
            f.pickedUp = true;
        }
        f.lastTarget = t;
        f.lastSet = t;
        return t;
    }

    //==============================================================================
    /** The mappings of a session: one target per control and one control per target. */
    class ControllerMap
    {
    public:
        static constexpr int schema = 1;

        const std::vector<Mapping>& mappings() const { return list; }
        int size() const { return (int) list.size(); }
        void clear() { list.clear(); }

        /** Adds a mapping, or replaces the one with its control or its target (or its id). */
        void set (Mapping m)
        {
            if (m.id.isEmpty()) m.id = juce::Uuid().toString();
            for (auto it = list.begin(); it != list.end();)
            {
                if (it->id != m.id && (it->control == m.control || it->target.sameAs (m.target))) it = list.erase (it);
                else ++it;
            }
            for (auto& x : list)
                if (x.id == m.id) { x = m; return; }
            list.push_back (m);
        }

        bool remove (const juce::String& id)
        {
            for (auto it = list.begin(); it != list.end(); ++it)
                if (it->id == id) { list.erase (it); return true; }
            return false;
        }

        const Mapping* findId (const juce::String& id) const
        {
            for (auto& m : list) if (m.id == id) return &m;
            return nullptr;
        }

        const Mapping* findTarget (const Target& t) const
        {
            for (auto& m : list) if (m.target.sameAs (t)) return &m;
            return nullptr;
        }

        /** The indexes of the mappings an event drives. */
        std::vector<int> find (const Event& e) const
        {
            std::vector<int> r;
            for (int i = 0; i < (int) list.size(); ++i)
                if (list[(size_t) i].control.answers (e.control)) r.push_back (i);
            return r;
        }

        /** True if any mapping listens to this kind on this input and channel (for the NRPN selection messages). */
        bool listensTo (const juce::String& input, int channel, Kind k) const
        {
            for (auto& m : list)
                if (m.control.kind == k && (m.control.channel == 0 || m.control.channel == channel) && (m.control.input.isEmpty() || m.control.input == input))
                    return true;
            return false;
        }

        juce::ValueTree toValueTree() const
        {
            juce::ValueTree t ("TKMIDIMAP");
            t.setProperty ("schema", schema, nullptr);
            for (auto& m : list)
            {
                juce::ValueTree c ("MAPPING");
                c.setProperty ("id", m.id, nullptr);
                c.setProperty ("input", m.control.input, nullptr);
                c.setProperty ("channel", m.control.channel, nullptr);
                c.setProperty ("kind", kindKey (m.control.kind), nullptr);
                c.setProperty ("number", m.control.number, nullptr);
                c.setProperty ("mode", modeKey (m.mode), nullptr);
                c.setProperty ("min", m.min, nullptr);
                c.setProperty ("max", m.max, nullptr);
                c.setProperty ("invert", m.invert, nullptr);
                c.setProperty ("pickup", m.pickup, nullptr);
                c.setProperty ("target", Target::typeKey (m.target.type), nullptr);
                c.setProperty ("track", m.target.track, nullptr);
                c.setProperty ("plugin", m.target.plugin, nullptr);
                c.setProperty ("param", m.target.param, nullptr);
                c.setProperty ("command", m.target.command, nullptr);
                c.setProperty ("name", m.target.name, nullptr);
                t.appendChild (c, nullptr);
            }
            return t;
        }

        void fromValueTree (const juce::ValueTree& t)
        {
            list.clear();
            if (! t.hasType ("TKMIDIMAP")) return;
            for (auto c : t)
            {
                if (! c.hasType ("MAPPING")) continue;
                Mapping m;
                m.id = c["id"].toString();
                m.control.input = c["input"].toString();
                m.control.channel = juce::jlimit (0, 16, (int) c.getProperty ("channel", 1));
                m.control.kind = kindFromKey (c["kind"].toString());
                m.control.number = (int) c["number"];
                m.mode = modeFromKey (c["mode"].toString());
                m.min = juce::jlimit (0.0, 1.0, (double) c.getProperty ("min", 0.0));
                m.max = juce::jlimit (0.0, 1.0, (double) c.getProperty ("max", 1.0));
                m.invert = (bool) c["invert"];
                m.pickup = (bool) c.getProperty ("pickup", true);
                m.target.type = Target::typeFromKey (c["target"].toString());
                m.target.track = c["track"].toString();
                m.target.plugin = c["plugin"].toString();
                m.target.param = c["param"].toString();
                m.target.command = c["command"].toString();
                m.target.name = c["name"].toString();
                if (m.id.isEmpty()) m.id = juce::Uuid().toString();
                list.push_back (m);
            }
        }

    private:
        std::vector<Mapping> list;
    };
}

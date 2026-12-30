#pragma once
// Pads that launch the clip launcher's slots. A grid of pads is learnt from three presses: the pad at the top left, the one to its
// right and the one under it. That gives its first note and the steps from pad to pad, whatever the device, eight by eight or four
// by four. Buttons for the scenes and for Stop All can be learnt too, notes or controllers.
//   The messages of learnt pads are taken before they reach a track or a recording (as MIDI Learn's are), press and release; those
//   of every other pad and key go on as before. A press is handed to the message thread, which launches; a launch lands on the
//   launch position chosen in the window, so when it was pressed inside the bar does not matter.
//   Pads with lights show the slots: what is in them, what waits, plays and records. The lights are note-ons, their velocity the
//   colour. Pads differ in their colours, so there are two sets to choose from.

#include <JuceHeader.h>
#include <array>
#include <atomic>

namespace tonkori::pads
{
    /** What a pad or button sends: a note or a controller, on a channel. */
    struct Key
    {
        int number = -1, channel = 1;
        bool controller = false;
        bool isSet() const { return number >= 0; }
        bool operator== (const Key& o) const { return number == o.number && channel == o.channel && controller == o.controller; }

        static Key of (const juce::MidiMessage& m)
        {
            if (m.isNoteOnOrOff()) return { m.getNoteNumber(), m.getChannel(), false };
            if (m.isController())  return { m.getControllerNumber(), m.getChannel(), true };
            return {};
        }
        juce::String text() const { return isSet() ? (controller ? "c" : "n") + juce::String (channel) + "." + juce::String (number) : juce::String(); }
        static Key from (const juce::String& s)
        {
            if (s.length() < 4) return {};
            return { s.fromFirstOccurrenceOf (".", false, false).getIntValue(), juce::jlimit (1, 16, s.substring (1).getIntValue()), s[0] == 'c' };
        }
    };

    enum class Lights { off, many, three };

    /** The pads of one device, as they were learnt. */
    struct Layout
    {
        juce::String input;                                 // the MIDI input's name
        Key first;                                          // the pad at the top left
        int right = 1, down = 0;                            // from one pad to the next
        int columns = 0, rows = 0;
        Key scene, nextScene, stopAll;                      // the buttons for scene 1 and 2 (the others follow), and for Stop All
        Lights lights = Lights::many;

        bool isSet() const { return input.isNotEmpty() && first.isSet() && columns > 0 && rows > 0; }

        /** From the three presses; empty when they are no grid (the same pad twice, two devices' channels). */
        static std::optional<Layout> learn (const juce::String& input, Key topLeft, Key toTheRight, Key below)
        {
            Layout l;
            l.input = input;
            l.first = topLeft;
            l.right = toTheRight.number - topLeft.number;
            l.down = below.number - topLeft.number;
            if (! topLeft.isSet() || l.right == 0 || l.down == 0 || l.right == l.down) return {};
            if (toTheRight.channel != topLeft.channel || below.channel != topLeft.channel || toTheRight.controller != topLeft.controller || below.controller != topLeft.controller) return {};
            // as many as fit between a pad and the one under it (4 where a row is 4 notes long, 8 at most), and as many rows as there are notes for
            const int a = std::abs (l.right), b = std::abs (l.down);
            l.columns = a < b ? std::min (8, b / a) : 8;
            l.rows = b < a ? std::min (8, a / b) : l.columns <= 4 ? 4 : 8;
            while (l.rows > 1 && ! inRange (l.first.number + (l.rows - 1) * l.down)) --l.rows;
            while (l.columns > 1 && ! inRange (l.first.number + (l.columns - 1) * l.right + (l.rows - 1) * l.down)) --l.columns;
            return l;
        }

        struct Cell { int column = 0, row = 0; };
        std::optional<Cell> cellOf (const Key& k) const
        {
            if (! isSet() || k.controller != first.controller || k.channel != first.channel) return {};
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < columns; ++c)
                    if (first.number + c * right + r * down == k.number) return Cell { c, r };
            return {};
        }
        Key keyOf (int column, int row) const { return { first.number + column * right + row * down, first.channel, first.controller }; }

        /** Scene buttons go on by the step from the first to the second (one alone: it is scene 1's only). */
        std::optional<int> sceneOf (const Key& k) const
        {
            if (! scene.isSet() || k.controller != scene.controller || k.channel != scene.channel) return {};
            if (k.number == scene.number) return 0;
            if (! nextScene.isSet() || nextScene.number == scene.number) return {};
            const int step = nextScene.number - scene.number, n = k.number - scene.number;
            if (n % step != 0 || n / step < 0 || n / step >= std::max (rows, 2)) return {};
            return n / step;
        }

        juce::String toText() const
        {
            juce::DynamicObject::Ptr o (new juce::DynamicObject());
            o->setProperty ("input", input); o->setProperty ("first", first.text()); o->setProperty ("right", right); o->setProperty ("down", down);
            o->setProperty ("columns", columns); o->setProperty ("rows", rows); o->setProperty ("scene", scene.text()); o->setProperty ("nextScene", nextScene.text());
            o->setProperty ("stopAll", stopAll.text()); o->setProperty ("lights", (int) lights);
            return juce::JSON::toString (juce::var (o.get()), true);
        }
        static Layout fromText (const juce::String& s)
        {
            Layout l;
            const auto v = juce::JSON::parse (s);
            if (! v.isObject()) return l;
            l.input = v["input"].toString(); l.first = Key::from (v["first"].toString()); l.right = v["right"]; l.down = v["down"];
            l.columns = juce::jlimit (0, 8, (int) v["columns"]); l.rows = juce::jlimit (0, 8, (int) v["rows"]);
            l.scene = Key::from (v["scene"].toString()); l.nextScene = Key::from (v["nextScene"].toString()); l.stopAll = Key::from (v["stopAll"].toString());
            l.lights = (Lights) juce::jlimit (0, 2, (int) v["lights"]);
            return l;
        }

    private:
        static bool inRange (int n) { return n >= 0 && n <= 127; }
    };

    /** What a pad's light can say. */
    enum class Shown { empty, stopped, waiting, playing, readyToRecord, recording };

    /** The velocity that lights a pad so. `on` goes on and off a few times a second, for what waits. */
    inline int velocityFor (Lights set, Shown s, bool on)
    {
        if (set == Lights::off) return 0;
        const bool many = set == Lights::many;              // 128 colours: 1 grey, 5 red, 7 dim red, 13 yellow, 21 green. Three: 1 green, 3 red, 5 yellow
        switch (s)
        {
            case Shown::empty:          return 0;
            case Shown::stopped:        return many ? 13 : 5;
            case Shown::waiting:        return on ? (many ? 21 : 1) : 0;
            case Shown::playing:        return many ? 21 : 1;
            case Shown::readyToRecord:  return many ? 7 : 0;
            case Shown::recording:      return many ? 5 : 3;
        }
        return 0;
    }

    class LaunchPads : private juce::AsyncUpdater
    {
    public:
        LaunchPads() { current().store (this); }
        ~LaunchPads() override
        {
            LaunchPads* self = this;
            current().compare_exchange_strong (self, nullptr);
            { const juce::SpinLock::ScopedLockType sl (lock); }         // a message being looked at is done with first
            cancelPendingUpdate();
        }

        /** Asked by MIDI Learn's filter for every message of every input, on the MIDI thread: true if a pad's, which is then taken. */
        static bool take (const juce::String& input, const juce::MidiMessage& m)
        {
            auto* p = current().load (std::memory_order_acquire);
            return p != nullptr && p->handle (input, m);
        }

        // what they do (the message thread)
        std::function<void (int column, int row)> onPad;
        std::function<void (int scene)> onScene;
        std::function<void()> onStopAll;
        std::function<void()> onChange;                     // learning went on, or the pads are others

        //==============================================================================
        void setLayout (const Layout& l) { { const juce::SpinLock::ScopedLockType sl (lock); layout = l; } lit.fill (-1); if (onChange) onChange(); }
        const Layout& getLayout() const { return layout; }
        void setOn (bool b) { on.store (b); lit.fill (-1); if (onChange) onChange(); }
        bool isOn() const { return on.load(); }

        //==============================================================================
        enum class Step { none, topLeft, toTheRight, below, scene, nextScene, stopAll };
        Step getStep() const { return step; }
        juce::String prompt() const
        {
            switch (step)
            {
                case Step::none:       return {};
                case Step::topLeft:    return "Press the pad at the top left";
                case Step::toTheRight: return "Now the pad to the right of it";
                case Step::below:      return "Now the pad under the first one";
                case Step::scene:      return "Press the button for the first scene, or Done";
                case Step::nextScene:  return "And the button for the second scene";
                case Step::stopAll:    return "Press a button for Stop All, or Done";
            }
            return {};
        }
        juce::String problem;                               // why the last grid was not one

        void learn() { problem.clear(); pressed.clear(); step = Step::topLeft; learning.store (true); if (onChange) onChange(); }
        void endLearning() { step = Step::none; learning.store (false); if (onChange) onChange(); }

        /** The MIDI thread's part. */
        bool handle (const juce::String& input, const juce::MidiMessage& m)
        {
            const auto k = Key::of (m);
            if (! k.isSet()) return false;
            const bool down = m.isNoteOn() || (m.isController() && m.getControllerValue() > 0);
            const juce::SpinLock::ScopedLockType sl (lock);
            const bool learningNow = learning.load();
            if (! learningNow && (! on.load() || layout.input != input || ! mine (k))) return false;
            if (! down) return true;
            if (learningNow) input.copyToUTF8 (learntFrom.data(), learntFrom.size());
            int a, b, c, d;
            fifo.prepareToWrite (1, a, b, c, d);
            if (b + d > 0)
            {
                queue[(size_t) (b > 0 ? a : c)] = k;
                fifo.finishedWrite (1);
                triggerAsyncUpdate();
            }
            return true;
        }

        /** Presses waiting are acted on now (the self-test; otherwise with the next message). */
        void now() { handleUpdateNowIfNeeded(); }

        //==============================================================================
        /** The lights that have to change to show this; `shown` gives each cell's. */
        std::vector<juce::MidiMessage> lightsFor (const std::function<Shown (int column, int row)>& shown, bool blink)
        {
            std::vector<juce::MidiMessage> out;
            if (! layout.isSet() || layout.first.controller) return out;
            for (int r = 0; r < layout.rows; ++r)
                for (int c = 0; c < layout.columns; ++c)
                {
                    const int v = on.load() ? velocityFor (layout.lights, shown (c, r), blink) : 0;
                    auto& was = lit[(size_t) (r * 8 + c)];
                    if (v == was) continue;
                    was = v;
                    out.push_back (juce::MidiMessage::noteOn (layout.first.channel, layout.keyOf (c, r).number, (juce::uint8) v));
                }
            return out;
        }
        /** As if no light were known: all are sent again. */
        void lightsUnknown() { lit.fill (-1); }

    private:
        juce::SpinLock lock;
        Layout layout;
        std::atomic<bool> on { false }, learning { false };
        Step step = Step::none;
        std::vector<Key> pressed;
        std::array<Key, 256> queue;
        juce::AbstractFifo fifo { 256 };
        std::array<char, 256> learntFrom {};
        std::array<int, 64> lit { [] { std::array<int, 64> a {}; a.fill (-1); return a; }() };

        static std::atomic<LaunchPads*>& current() { static std::atomic<LaunchPads*> p { nullptr }; return p; }
        bool mine (const Key& k) const { return layout.cellOf (k).has_value() || layout.sceneOf (k).has_value() || (layout.stopAll.isSet() && layout.stopAll == k); }

        void handleAsyncUpdate() override
        {
            for (;;)
            {
                int a, b, c, d;
                fifo.prepareToRead (1, a, b, c, d);
                if (b + d == 0) break;
                const auto k = queue[(size_t) (b > 0 ? a : c)];
                fifo.finishedRead (1);
                if (step != Step::none) { learnt (k); continue; }
                if (const auto cell = layout.cellOf (k)) { if (onPad) onPad (cell->column, cell->row); }
                else if (const auto s = layout.sceneOf (k)) { if (onScene) onScene (*s); }
                else if (layout.stopAll == k && onStopAll) onStopAll();
            }
        }

        void learnt (const Key& k)
        {
            if (std::find (pressed.begin(), pressed.end(), k) != pressed.end()) return;       // held, or pressed twice
            pressed.push_back (k);
            juce::String input;
            { const juce::SpinLock::ScopedLockType sl (lock); input = juce::String::fromUTF8 (learntFrom.data()); }
            auto change = [this] (const std::function<void (Layout&)>& f) { auto l = layout; f (l); const juce::SpinLock::ScopedLockType sl (lock); layout = l; };
            switch (step)
            {
                case Step::topLeft:    step = Step::toTheRight; break;
                case Step::toTheRight: step = Step::below; break;
                case Step::below:
                    if (auto l = Layout::learn (input, pressed[0], pressed[1], pressed[2]))
                    {
                        l->lights = layout.lights;
                        change ([&] (Layout& x) { x = *l; });
                        on.store (true);
                        step = Step::scene;
                    }
                    else { problem = "Those three are no grid. Once more, from the top left"; pressed.clear(); step = Step::topLeft; }
                    break;
                case Step::scene:      change ([&] (Layout& x) { x.scene = k; }); step = Step::nextScene; break;
                case Step::nextScene:  change ([&] (Layout& x) { x.nextScene = k; }); step = Step::stopAll; break;
                case Step::stopAll:    change ([&] (Layout& x) { x.stopAll = k; }); endLearning(); break;
                case Step::none:       break;
            }
            lit.fill (-1);
            if (onChange) onChange();
        }
    };
}

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <map>
#include "ControllerMap.h"
#include "LaunchPads.h"

namespace te = tracktion;

/*  MIDI learn for a session: the controls of any MIDI device mapped to Tonkori's faders, pans, sends, plug-in
    parameters, mutes, solos and a few transport commands.

    - Every MIDI input asks MidiLearn first (engine patch 0018). A message that a mapping answers, or any control
      while learning, is taken: it moves its target and reaches no track and no recording. Everything else goes
      on as before. That runs on the MIDI thread, under a spin lock, with no allocation; the events go through a
      lock-free queue to the message thread, where targets are moved.
    - Learning: touch a target in Tonkori (a fader, a knob in a plug-in window, a mute or solo button) and move a
      control, in either order. The next messages of the same control refine what was learnt (an LSB makes it
      14-bit; repeated small values make it a relative encoder). Learning moves nothing.
    - Moving a parameter is a touch, as a mouse drag is: a gesture begins with the first message and ends 250 ms
      after the last, so automation in touch, latch or write records it, and one move is one undo step.
    - Absolute controls pick their parameter up (they don't make it jump): it follows once the control passes its
      value, and again after the mouse or automation moves it.
    - The mappings are part of the session (a TKMIDIMAP child of the Edit, schema 1). A mapping whose target is
      gone (a deleted plug-in or track) is kept and shown as missing; its control does nothing. */

namespace tonkori::midictl
{
    class MidiLearn : private juce::AsyncUpdater,
                      private juce::Timer,
                      private te::ParameterChangeHandler::Listener,
                      private juce::ValueTree::Listener
    {
    public:
        /** The transport commands a control can drive (the app runs them). */
        static const juce::StringArray& commands()
        {
            static const juce::StringArray c { "transport.playStop", "transport.record", "transport.returnToStart", "transport.loop" };
            return c;
        }
        static juce::String commandName (const juce::String& c)
        {
            if (c == "transport.playStop")      return "Play / Stop";
            if (c == "transport.record")        return "Record";
            if (c == "transport.returnToStart") return "Return to Start";
            if (c == "transport.loop")          return "Loop On / Off";
            return c;
        }

        /** The MIDI inputs a control surface uses (Build 56). Everything from them is taken from the tracks, as
            Pro Tools does with a port assigned to a surface. */
        static void setSurfacePorts (const juce::StringArray& names)
        {
            const juce::SpinLock::ScopedLockType sl (portLock());
            surfacePortList() = names;
        }
        static bool isSurfacePort (const juce::String& name)
        {
            const juce::SpinLock::ScopedLockType sl (portLock());
            return surfacePortList().contains (name);
        }

        MidiLearn()
        {
            current().store (this);
            te::MidiInputDevice::controlFilter().store (&filter, std::memory_order_release);
            startTimer (50);
        }

        ~MidiLearn() override
        {
            MidiLearn* self = this;
            if (current().compare_exchange_strong (self, nullptr))
                te::MidiInputDevice::controlFilter().store (nullptr, std::memory_order_release);
            {
                const juce::SpinLock::ScopedLockType sl (lock);   // a filter call in flight finishes first
            }
            setEdit (nullptr);
            cancelPendingUpdate();
        }

        /** Runs the transport commands (the app sets it). */
        std::function<bool (const juce::String& command)> runCommand;
        /** Called on the message thread when mappings, learning or the status change. */
        std::function<void()> onChange;

        //==============================================================================
        void setEdit (te::Edit* e)
        {
            if (edit == e) return;
            endGestures();
            if (edit != nullptr)
            {
                edit->getParameterChangeHandler().removeListener (*this);
                edit->state.removeListener (this);
            }
            edit = e;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                controllerMap.clear();
                if (edit != nullptr)
                    controllerMap.fromValueTree (edit->state.getChildWithName ("TKMIDIMAP"));
                follows.clear();
            }
            learnTarget.reset();
            pending.reset();
            learnt.reset();
            if (edit != nullptr)
            {
                edit->getParameterChangeHandler().addListener (*this);
                edit->state.addListener (this);
            }
            changed();
        }

        te::Edit* getEdit() const { return edit; }

        const ControllerMap& map() const { return controllerMap; }

        //==============================================================================
        void setLearning (bool on)
        {
            if (learning.load() == on) return;
            processPending();
            learning.store (on);
            learnTarget.reset();
            pending.reset();
            learnt.reset();
            status = on ? juce::String ("Touch a fader, knob or button in Tonkori, then move a control on your MIDI device (or the other way round).") : juce::String();
            changed();
        }
        bool isLearning() const { return learning.load(); }
        juce::String getStatus() const { return status; }

        /** Chooses what the next control moved is mapped to, as touching it would (the window's Map To menu). */
        void setLearnTarget (const Target& t)
        {
            if (! isLearning()) setLearning (true);
            targetTouched (t);
        }
        std::optional<Target> getLearnTarget() const { return learnTarget; }

        //==============================================================================
        void update (const Mapping& m)
        {
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                controllerMap.set (m);
                follows.erase (m.id);
            }
            save();
            changed();
        }

        void remove (const juce::String& id)
        {
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                controllerMap.remove (id);
                follows.erase (id);
            }
            save();
            changed();
        }

        void removeAll()
        {
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                controllerMap.clear();
                follows.clear();
            }
            save();
            changed();
        }

        //==============================================================================
        /** The filter's work (any thread): true if the message is taken. */
        bool handle (const juce::String& input, const juce::MidiMessage& m)
        {
            if (! (m.isController() || m.isPitchWheel() || m.isNoteOnOrOff())) return false;
            bool taken = false;
            const bool learningNow = learning.load (std::memory_order_acquire);
            const juce::SpinLock::ScopedLockType sl (lock);
            const bool plumbing = parser.feed (input, m, [&] (const Event& e)
            {
                if (learningNow || ! controllerMap.find (e).empty())
                {
                    taken = true;
                    push (e);
                }
            });
            if (plumbing && (learningNow || controllerMap.listensTo (input, m.getChannel(), Kind::nrpn)))
                taken = true;
            if (taken) triggerAsyncUpdate();
            return taken;
        }

        /** Moves the targets of the queued events now (the message thread; the self-test calls it). */
        void processPending()
        {
            jassert (juce::MessageManager::existsAndIsCurrentThread());
            Event e;
            while (pop (e))
            {
                if (learning.load()) learnFrom (e);
                else play (e);
            }
        }

        /** Ends every touch now (the self-test; otherwise 250 ms after a control's last message). */
        void endGestures()
        {
            for (auto& [key, g] : gestures) endGesture (g);
            gestures.clear();
        }
        int gesturesBegun() const { return begun; }
        int gesturesEnded() const { return ended; }

        //==============================================================================
        static Target targetFor (te::AutomatableParameter& p)
        {
            Target t;
            t.type = Target::Type::parameter;
            t.param = p.paramID;
            if (auto* pl = p.getPlugin())
            {
                t.plugin = pl->itemID.toString();
                if (auto* tr = pl->getOwnerTrack()) t.track = tr->itemID.toString();
                t.name = (pl->getOwnerTrack() != nullptr ? pl->getOwnerTrack()->getName() : juce::String ("Master")) + ": "
                         + (dynamic_cast<te::VolumeAndPanPlugin*> (pl) != nullptr ? p.getParameterName() : pl->getName() + " " + p.getParameterName());
            }
            return t;
        }

        te::AutomatableParameter* parameterFor (const Target& t) const
        {
            if (edit == nullptr || t.type != Target::Type::parameter) return nullptr;
            auto pl = edit->getPluginCache().getPluginFor (te::EditItemID::fromString (t.plugin));
            if (pl == nullptr || ! pl->state.getParent().isValid()) return nullptr;
            return pl->getAutomatableParameterByID (t.param).get();
        }

        te::Track* trackFor (const Target& t) const
        {
            if (edit == nullptr || t.track.isEmpty()) return nullptr;
            return te::findTrackForID (*edit, te::EditItemID::fromString (t.track));
        }

        bool isTargetPresent (const Target& t) const
        {
            switch (t.type)
            {
                case Target::Type::parameter: return parameterFor (t) != nullptr;
                case Target::Type::mute: case Target::Type::solo: return trackFor (t) != nullptr;
                case Target::Type::command: return commands().contains (t.command);
            }
            return false;
        }

        /** The target's value, normalised (switches 0 or 1). */
        double valueOf (const Target& t) const
        {
            switch (t.type)
            {
                case Target::Type::parameter: if (auto* p = parameterFor (t)) return p->getCurrentNormalisedValue(); break;
                case Target::Type::mute: if (auto* tr = trackFor (t)) return tr->isMuted (false) ? 1.0 : 0.0; break;
                case Target::Type::solo: if (auto* tr = trackFor (t)) return tr->isSolo (false) ? 1.0 : 0.0; break;
                case Target::Type::command: break;
            }
            return 0.0;
        }

        /** The live name of a target (a renamed track shows its new name). */
        juce::String nameOf (const Target& t) const
        {
            switch (t.type)
            {
                case Target::Type::parameter: if (auto* p = parameterFor (t)) return targetFor (*p).name; break;
                case Target::Type::mute: if (auto* tr = trackFor (t)) return tr->getName() + ": Mute"; break;
                case Target::Type::solo: if (auto* tr = trackFor (t)) return tr->getName() + ": Solo"; break;
                case Target::Type::command: return "Transport: " + commandName (t.command);
            }
            return t.name;
        }

    private:
        te::Edit* edit = nullptr;
        ControllerMap controllerMap;
        Parser parser;
        juce::SpinLock lock;
        std::atomic<bool> learning { false };

        // the queue from the MIDI thread
        static constexpr int queueSize = 4096;
        std::array<Event, queueSize> queue;
        juce::AbstractFifo fifo { queueSize };

        // learning (message thread)
        std::optional<Target> learnTarget;
        std::optional<Learner> pending;                                 // a control moved before a target was touched
        struct Learnt { Learner learner; Target target; juce::String id; };
        std::optional<Learnt> learnt;                                   // the last mapping made, still being refined
        juce::String status;

        // playing (message thread)
        std::map<juce::String, Follow> follows;
        struct Gesture { Target target; double last = 0; float from = 0, to = 0; };

        /** A move of a parameter by a control, as one undo step. (The engine keeps parameter values out of the undo
            history; the move puts the value it started from back.) It finds its parameter by its IDs when undone. */
        struct ParamMove : public juce::UndoableAction
        {
            ParamMove (MidiLearn& o, te::Edit& e, Target t, float a, float b) : owner (o), edit (e), target (std::move (t)), from (a), to (b) {}
            bool perform() override { return set (to); }
            bool undo() override    { return set (from); }
            int getSizeInUnits() override { return 16; }

            bool set (float v)
            {
                if (owner.edit != &edit) return true;               // another session: nothing of this one to move
                if (auto* p = owner.parameterFor (target))
                {
                    const juce::ScopedValueSetter<bool> svs (owner.applying, true);
                    p->setNormalisedParameter (v, juce::sendNotification);
                }
                return true;
            }

            MidiLearn& owner;
            te::Edit& edit;
            Target target;
            float from, to;
        };
        std::map<juce::String, Gesture> gestures;
        int begun = 0, ended = 0;
        bool applying = false;

        static std::atomic<MidiLearn*>& current() { static std::atomic<MidiLearn*> c { nullptr }; return c; }
        static juce::SpinLock& portLock() { static juce::SpinLock l; return l; }
        static juce::StringArray& surfacePortList() { static juce::StringArray a; return a; }

        static bool filter (te::MidiInputDevice& device, const juce::MidiMessage& m)
        {
            const auto name = device.getName();
            if (isSurfacePort (name)) return true;                 // a control surface's port (Build 56): never a track's input
            if (pads::LaunchPads::take (name, m)) return true;     // the pads that launch the clip launcher's slots
            if (auto* self = current().load (std::memory_order_acquire))
                return self->handle (name, m);
            return false;
        }

        void push (const Event& e)
        {
            int s1, n1, s2, n2;
            fifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) queue[(size_t) s1] = e;
            else if (n2 > 0) queue[(size_t) s2] = e;
            fifo.finishedWrite (n1 + n2);
        }

        bool pop (Event& e)
        {
            int s1, n1, s2, n2;
            fifo.prepareToRead (1, s1, n1, s2, n2);
            if (n1 + n2 == 0) return false;
            e = queue[(size_t) (n1 > 0 ? s1 : s2)];
            fifo.finishedRead (n1 + n2);
            return true;
        }

        void handleAsyncUpdate() override { processPending(); }

        void changed() { if (onChange) onChange(); }

        void save()
        {
            if (edit == nullptr) return;
            auto old = edit->state.getChildWithName ("TKMIDIMAP");
            if (old.isValid()) edit->state.removeChild (old, nullptr);
            if (controllerMap.size() > 0) edit->state.appendChild (controllerMap.toValueTree(), nullptr);
        }

        //==============================================================================
        void learnFrom (const Event& e)
        {
            if (learnt && learnt->learner.sameControl (e))
            {
                if (auto p = learnt->learner.feed (e)) map (*p, learnt->target, learnt->id);
                return;
            }
            if (learnTarget)
            {
                Learner l;
                if (auto p = l.feed (e))
                {
                    const auto t = *learnTarget;
                    learnTarget.reset();
                    learnt = Learnt { l, t, {} };
                    learnt->id = map (*p, t, {});
                }
                return;
            }
            if (! pending || ! pending->sameControl (e)) pending = Learner();
            if (pending->feed (e))
            {
                status = pending->proposal().control.describe() + ": now touch what it should move in Tonkori.";
                changed();
            }
        }

        juce::String map (const Proposal& p, const Target& t, juce::String id)
        {
            Mapping m;
            if (const auto* existing = id.isNotEmpty() ? controllerMap.findId (id) : nullptr) m = *existing;
            m.id = id;
            m.control = p.control;
            m.target = t;
            m.target.name = nameOf (t);
            m.mode = p.mode;
            if (t.isSwitch() && p.mode == Mode::absolute && p.control.kind == Kind::note) m.mode = Mode::toggle;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                controllerMap.set (m);
                for (auto& x : controllerMap.mappings())
                    if (x.control == m.control) { m.id = x.id; break; }
                follows.erase (m.id);
            }
            save();
            status = m.control.describe() + " moves " + m.target.name + ".";
            changed();
            return m.id;
        }

        void targetTouched (const Target& t)
        {
            if (! isLearning()) return;
            if (pending && pending->proposal().valid)
            {
                learnt = Learnt { *pending, t, {} };
                learnt->id = map (pending->proposal(), t, {});
                pending.reset();
                learnTarget.reset();
                return;
            }
            if (! learnTarget || ! learnTarget->sameAs (t))
            {
                learnTarget = t;
                learnt.reset();
                status = nameOf (t) + ": now move a control on your MIDI device.";
                changed();
            }
        }

        //==============================================================================
        void play (const Event& e)
        {
            std::vector<Mapping> hits;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                for (auto i : controllerMap.find (e)) hits.push_back (controllerMap.mappings()[(size_t) i]);
            }
            for (auto& m : hits)
            {
                if (! isTargetPresent (m.target)) continue;
                auto& f = follows[m.id];
                const double now = valueOf (m.target);
                if (m.target.type == Target::Type::command)
                {
                    const bool press = e.type == Event::Type::press || (e.type == Event::Type::value && e.raw * 2 > e.maxRaw() && f.lastRaw * 2 <= e.maxRaw());
                    if (e.type == Event::Type::value) f.lastRaw = e.raw;
                    if (press && runCommand) runCommand (m.target.command);
                    continue;
                }
                const auto v = apply (m, f, e, now);
                if (! v) continue;
                setValue (m, *v);
            }
        }

        void setValue (const Mapping& m, double v)
        {
            const juce::ScopedValueSetter<bool> svs (applying, true);
            if (m.target.type == Target::Type::parameter)
            {
                auto* p = parameterFor (m.target);
                if (p == nullptr) return;
                const auto key = m.target.plugin + "/" + m.target.param;
                auto g = gestures.find (key);
                if (g == gestures.end())
                {
                    p->parameterChangeGestureBegin();
                    ++begun;
                    g = gestures.emplace (key, Gesture { m.target, 0.0, p->getCurrentNormalisedValue(), 0.0f }).first;
                }
                g->second.last = juce::Time::getMillisecondCounterHiRes();
                p->setNormalisedParameter ((float) v, juce::sendNotification);
                g->second.to = p->getCurrentNormalisedValue();
                return;
            }
            auto* tr = trackFor (m.target);
            if (tr == nullptr) return;
            edit->getUndoManager().beginNewTransaction ("MIDI control: " + m.target.name);
            if (m.target.type == Target::Type::mute) tr->setMute (v >= 0.5);
            if (m.target.type == Target::Type::solo) tr->setSolo (v >= 0.5);
        }

        void endGesture (const Gesture& g)
        {
            auto* p = parameterFor (g.target);
            if (p == nullptr) return;
            p->parameterChangeGestureEnd();
            ++ended;
            if (edit != nullptr && g.from != g.to)
            {
                auto& um = edit->getUndoManager();
                um.beginNewTransaction ("MIDI control: " + nameOf (g.target));
                um.perform (new ParamMove (*this, *edit, g.target, g.from, g.to));
            }
        }

        void timerCallback() override
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            for (auto it = gestures.begin(); it != gestures.end();)
            {
                if (now - it->second.last > 250.0)
                {
                    endGesture (it->second);
                    it = gestures.erase (it);
                }
                else ++it;
            }
        }

        //==============================================================================
        void pluginParameterChanged (te::AutomatableParameter& p, bool isFollowingAutomation) override
        {
            if (isFollowingAutomation || applying || ! isLearning() || ! juce::MessageManager::existsAndIsCurrentThread()) return;
            if (p.getPlugin() == nullptr) return;
            targetTouched (targetFor (p));
        }

        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            if (applying || ! isLearning() || ! juce::MessageManager::existsAndIsCurrentThread()) return;
            if ((id != te::IDs::mute && id != te::IDs::solo) || ! te::TrackList::isTrack (v)) return;
            Target t;
            t.type = id == te::IDs::mute ? Target::Type::mute : Target::Type::solo;
            t.track = te::EditItemID::fromID (v).toString();
            targetTouched (t);
        }
    };
}

#pragma once

#include <JuceHeader.h>
#include <map>
#include <optional>
#include "../engine/Power.h"
#include "../model/Bypass.h"
#include "../model/Routing.h"
#include "../util/NumberText.h"
#include "Protocol.h"

/*  What a control surface's knobs turn: each strip's pan, one of its sends, or the parameters of a plug-in.

    A knob holds on to nothing: what it turns is looked up by the session's own IDs each time, so a track, a send or a plug-in
    that goes away is no longer turned. A turn is one touch of the parameter (automation in touch, latch and write records it)
    from its first step to half a second after its last, and one undo step. */

namespace te = tracktion;

namespace tonkori::surfaces
{
    /** What the knobs do. A Mackie Control and its Extenders share it. */
    struct Knobs
    {
        enum class What { pan, send, plugin };
        What what = What::pan;
        int send = 0;                          // which of each strip's sends, in the order the Mixer shows them
        // the plug-in section
        te::EditItemID track, plugin;          // whose plug-ins; which one is open (none: the list of them)
        int first = 0;                         // the first parameter, or plug-in, shown
        bool operator== (const Knobs& o) const { return what == o.what && send == o.send && track == o.track && plugin == o.plugin && first == o.first; }
        bool operator!= (const Knobs& o) const { return ! (*this == o); }

        /** For the two-digit display. */
        juce::String shortName() const { return what == What::pan ? "PN" : what == What::plugin ? "PL" : "S" + juce::String (send + 1); }
    };

    /** A parameter, by where it is in the session. */
    struct ParamPlace
    {
        te::EditItemID plugin;
        juce::String param;

        bool isValid() const { return plugin.isValid(); }
        bool operator== (const ParamPlace& o) const { return plugin == o.plugin && param == o.param; }

        static ParamPlace of (te::AutomatableParameter* p)
        {
            ParamPlace w;
            if (p != nullptr && p->getPlugin() != nullptr) { w.plugin = p->getPlugin()->itemID; w.param = p->paramID; }
            return w;
        }
        te::AutomatableParameter* find (te::Edit& e) const
        {
            if (! isValid()) return nullptr;
            if (auto p = te::findPluginForID (e, plugin)) return p->getAutomatableParameterByID (param).get();
            return nullptr;
        }
    };

    /** A knob's or a fader's move as one undo step: the value it started from. (The engine keeps parameters out of the undo history.) */
    struct ParamMove : public juce::UndoableAction
    {
        ParamMove (te::Edit& e, ParamPlace w, float a, float b) : edit (e), where (std::move (w)), from (a), to (b) {}
        bool perform() override { return set (to); }
        bool undo() override    { return set (from); }
        int getSizeInUnits() override { return 24; }

    private:
        bool set (float v)
        {
            if (auto* p = where.find (edit)) p->setNormalisedParameter (v, juce::sendNotification);
            return true;
        }
        te::Edit& edit;
        ParamPlace where;
        float from, to;
    };

    //==============================================================================
    /** What one knob is on just now. */
    struct KnobView
    {
        juce::String name, value;              // for a display that has room for them
        double position = 0.0;                 // 0..1
        Ring ring = Ring::off;
        te::AutomatableParameter* param = nullptr;
        te::AuxSendPlugin* send = nullptr;     // when it is a send's level
        std::optional<float> home;             // where a press puts it
        te::Plugin* opens = nullptr;           // when a press opens a plug-in
    };

    /** The knobs of one surface. */
    class KnobSet
    {
    public:
        void setEdit (te::Edit* e) { endAll(); edit = e; }

        static KnobView pan (te::AudioTrack* t)
        {
            KnobView k;
            if (t == nullptr) return k;
            if (auto vp = t->getVolumePlugin())
            {
                k.param = vp->panParam.get();
                const double v = k.param->getCurrentValue();
                k.position = (v + 1.0) * 0.5;
                k.ring = Ring::single;
                const int at = juce::roundToInt (std::abs (v) * 100.0);
                k.value = at == 0 ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String (at);
                k.name = "Pan";
                k.home = 0.0f;
            }
            return k;
        }

        static KnobView send (te::AudioTrack* t, int which)
        {
            KnobView k;
            if (t == nullptr) return k;
            const auto all = routing::sendsOf (*t);
            if (! juce::isPositiveAndBelow (which, (int) all.size())) return k;
            auto* s = all[(size_t) which].plugin;
            k.send = s;
            k.param = s->gain.get();
            const double db = s->getGainDb();
            k.position = k.param->getCurrentNormalisedValue();
            k.ring = Ring::level;
            k.value = s->isMute() ? juce::String ("Off") : numbers::fixed (db, 1);
            auto* to = routing::busTrack (t->edit, s->busNumber.get());
            k.name = to != nullptr ? to->getName() : s->getBusName();
            return k;
        }

        //==============================================================================
        // The plug-in section
        static std::vector<te::Plugin*> pluginsOf (te::Track* t)
        {
            std::vector<te::Plugin*> r;
            if (t != nullptr) for (auto* p : t->pluginList) if (power::isUserPlugin (p)) r.push_back (p);
            return r;
        }

        /** The parameters worth a knob: those that can be automated, in the plug-in's order. */
        static std::vector<te::AutomatableParameter*> paramsOf (te::Plugin& p)
        {
            std::vector<te::AutomatableParameter*> r;
            for (auto* x : p.getAutomatableParameters()) if (x != nullptr && x->isParameterActive()) r.push_back (x);
            return r;
        }

        te::Track* trackOf (const Knobs& k) const     { return edit != nullptr && k.track.isValid() ? te::findTrackForID (*edit, k.track) : nullptr; }

        /** The open plug-in, when it is still on that track. */
        te::Plugin* pluginOf (const Knobs& k) const
        {
            for (auto* p : pluginsOf (trackOf (k))) if (p->itemID == k.plugin) return p;
            return nullptr;
        }

        int countOf (const Knobs& k) const
        {
            if (auto* p = pluginOf (k)) return (int) paramsOf (*p).size();
            return (int) pluginsOf (trackOf (k)).size();
        }

        /** The plug-in section's knob i (0 the first one shown). */
        KnobView plugin (const Knobs& k, int i) const
        {
            KnobView v;
            i += k.first;
            if (auto* p = pluginOf (k))
            {
                const auto all = paramsOf (*p);
                if (! juce::isPositiveAndBelow (i, (int) all.size())) return v;
                auto* x = all[(size_t) i];
                v.param = x;
                v.home = x->getDefaultValue();
                v.name = x->getParameterShortName (9);
                v.value = shown (*x);
                v.position = juce::jlimit (0.0, 1.0, (double) x->getCurrentNormalisedValue());
                v.ring = x->isDiscrete() ? Ring::single : Ring::level;
                return v;
            }
            const auto all = pluginsOf (trackOf (k));
            if (! juce::isPositiveAndBelow (i, (int) all.size())) return v;
            v.opens = all[(size_t) i];
            v.name = v.opens->getName();
            v.value = bypass::isBypassed (*v.opens) ? "Off" : "On";
            return v;
        }

        static juce::String shown (te::AutomatableParameter& p)
        {
            auto s = p.getCurrentValueAsString().trim();
            // "0.7071068": as many digits as mean something
            if (s.length() > 6 && s.containsOnly ("-0123456789.") && s.containsChar ('.')) s = numbers::upTo (s.getDoubleValue(), 2);
            return s;
        }

        //==============================================================================
        /** Turns what the view is on by so many steps. `id` is the knob: its touch lasts while it is turned. */
        void turn (int id, const KnobView& v, int steps)
        {
            if (edit == nullptr || v.param == nullptr || steps == 0) return;
            auto& p = *v.param;
            const auto where = ParamPlace::of (&p);
            if (const auto it = turning.find (id); it != turning.end() && ! (it->second.where == where)) end (id);     // it is on another now
            auto& t = turning[id];
            if (! t.where.isValid())
            {
                t.where = where;
                t.from = p.getCurrentNormalisedValue();
                p.parameterChangeGestureBegin();
                ++begun;
            }
            t.last = juce::Time::getMillisecondCounterHiRes();
            if (v.send != nullptr)
            {
                // half a decibel a step; from silence it comes in at -60 dB
                const float db = v.send->getGainDb();
                const float to = db < -60.0f ? (steps > 0 ? -60.0f + 0.5f * (float) (steps - 1) : -100.0f) : db + 0.5f * (float) steps;
                p.setParameter (te::decibelsToVolumeFaderPosition (to < -60.0f ? -100.0f : juce::jmin (6.0f, to)), juce::sendNotification);
            }
            else if (p.isDiscrete() && p.getNumberOfStates() > 1)
            {
                const int s = juce::jlimit (0, p.getNumberOfStates() - 1, p.getStateForValue (p.getCurrentValue()) + steps);
                p.setParameter (p.getValueForState (s), juce::sendNotification);
            }
            else p.setNormalisedParameter (juce::jlimit (0.0f, 1.0f, p.getCurrentNormalisedValue() + 0.01f * (float) steps), juce::sendNotification);
        }

        /** Pressed: pan to the centre; a send off, or on again; a parameter to its default, or over to its other state. */
        void press (int id, const KnobView& v)
        {
            if (edit == nullptr || v.param == nullptr) return;
            end (id);
            auto& p = *v.param;
            const auto where = ParamPlace::of (&p);
            const float from = p.getCurrentNormalisedValue();
            p.parameterChangeGestureBegin();
            if (v.send != nullptr) v.send->setMute (! v.send->isMute());
            else if (p.isDiscrete() && p.getNumberOfStates() == 2) p.setParameter (p.getValueForState (1 - juce::jlimit (0, 1, p.getStateForValue (p.getCurrentValue()))), juce::sendNotification);
            else if (v.home) p.setParameter (*v.home, juce::sendNotification);
            p.parameterChangeGestureEnd();
            keep (where, from, p.getCurrentNormalisedValue());
        }

        /** Ends the turns that stopped half a second ago (called now and then). */
        void tick()
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            std::vector<int> over;
            for (auto& [id, t] : turning) if (now - t.last > 500.0) over.push_back (id);
            for (int id : over) end (id);
        }

        void endAll()
        {
            while (! turning.empty()) end (turning.begin()->first);
        }

        int turnsBegun() const { return begun; }
        int turnsEnded() const { return ended; }

    private:
        struct Turn { ParamPlace where; float from = 0; double last = 0; };
        te::Edit* edit = nullptr;
        std::map<int, Turn> turning;
        int begun = 0, ended = 0;

        void end (int id)
        {
            const auto it = turning.find (id);
            if (it == turning.end()) return;
            const auto t = it->second;
            turning.erase (it);
            ++ended;
            if (edit == nullptr) return;
            if (auto* p = t.where.find (*edit))
            {
                p->parameterChangeGestureEnd();
                keep (t.where, t.from, p->getCurrentNormalisedValue());
            }
        }

        void keep (const ParamPlace& where, float from, float to)
        {
            if (from == to) return;
            auto& um = edit->getUndoManager();
            um.beginNewTransaction ("Knob (control surface)");
            um.perform (new ParamMove (*edit, where, from, to));
        }
    };
}

#pragma once

#include <JuceHeader.h>
#include "../engine/Power.h"

namespace te = tracktion;

/*  Clip envelopes (Ableton Live's clip envelopes): a curve that belongs to a clip and moves any of its track's
    parameters (volume, pan, any parameter of any insert) while the clip plays. It moves, trims, splits and is
    copied with the clip, because it is the clip's: the engine keeps it in the clip's state (an
    AutomationCurveModifier, "absolute", which sets the parameter's value outright while the clip plays and lets
    the track's own automation take over again where the clip ends).

    Its points are in beats from the clip's content start (the start of its source), so they stay locked to the
    audio when the clip is moved or trimmed. One envelope at a time is drawn on a clip: the one its tkClipEnv
    property names (the parameter's plug-in and id). The clip gain line (TKGAIN) is a different thing: gain in dB,
    applied in the clip itself, before any plug-in. */

namespace tonkori::clipenv
{
    inline const juce::Identifier shownProp ("tkClipEnv");

    struct Target { te::AutomatableParameter::Ptr param; juce::String group, name; };

    inline te::AudioTrack* trackOf (te::Clip& c) { return dynamic_cast<te::AudioTrack*> (c.getTrack()); }

    /** What a clip's envelope can move: the track's volume and pan, then every parameter of every insert. */
    inline std::vector<Target> targetsFor (te::Clip& c)
    {
        std::vector<Target> out;
        auto* t = trackOf (c);
        if (t == nullptr) return out;
        if (auto* vp = t->getVolumePlugin())
        {
            out.push_back ({ vp->volParam, "Mixer", "Volume" });
            out.push_back ({ vp->panParam, "Mixer", "Pan" });
        }
        for (auto* p : t->pluginList)
            if (tonkori::power::isUserPlugin (p))
                for (auto* a : p->getAutomatableParameters())
                    if (a->paramID != "dry level" && a->paramID != "wet level")       // the engine's older pair: Dry/Wet replaces it
                        out.push_back ({ a, p->getName(), a->getParameterName() });
        return out;
    }

    inline juce::String keyOf (te::AutomatableParameter& a)
    {
        auto* p = a.getPlugin();
        return (p != nullptr ? p->itemID.toString() : juce::String()) + "/" + a.paramID;
    }

    inline te::AutomatableParameter::Ptr paramForKey (te::Clip& c, const juce::String& key)
    {
        if (key.isEmpty()) return {};
        for (auto& t : targetsFor (c)) if (keyOf (*t.param) == key) return t.param;
        return {};
    }

    /** The clip's envelope for a parameter (made if asked for and there is none). */
    inline te::AutomationCurveModifier::Ptr envelopeFor (te::Clip& c, te::AutomatableParameter& a, bool create)
    {
        auto* list = c.getAutomationCurveList (create);
        if (list == nullptr) return {};
        for (auto& m : list->getItems()) if (te::getParameter (*m).get() == &a) return m;
        return create ? list->addCurve (a) : nullptr;
    }

    inline te::AutomationCurve& curveOf (te::AutomationCurveModifier& m) { return m.getCurve (te::CurveModifierType::absolute).curve; }

    /** The envelope drawn on the clip, if any. */
    inline te::AutomatableParameter::Ptr shownParam (te::Clip& c) { return paramForKey (c, c.state[shownProp].toString()); }
    inline te::AutomationCurveModifier::Ptr shown (te::Clip& c)
    {
        auto p = shownParam (c);
        return p != nullptr ? envelopeFor (c, *p, false) : nullptr;
    }
    inline void show (te::Clip& c, te::AutomatableParameter* a)
    {
        c.state.setProperty (shownProp, a != nullptr ? keyOf (*a) : juce::String(), nullptr);    // a view: not an undo step
    }

    //==============================================================================
    // between the timeline and the curve: beats from the clip's content start
    inline double contentStartBeat (te::Clip& c)
    {
        return c.edit.tempoSequence.toBeats (c.getPosition().getStartOfSource()).inBeats();
    }
    inline te::BeatPosition curvePosition (te::Clip& c, te::TimePosition t)
    {
        return te::BeatPosition::fromBeats (c.edit.tempoSequence.toBeats (t).inBeats() - contentStartBeat (c));
    }
    inline te::TimePosition timelineTime (te::Clip& c, te::EditPosition p)
    {
        return c.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (contentStartBeat (c) + te::toBeats (p, c.edit.tempoSequence).inBeats()));
    }

    /** The value the envelope sets at a time on the timeline (the parameter's own value where it has no points). */
    inline float valueAt (te::Clip& c, te::AutomationCurveModifier& m, te::AutomatableParameter& a, te::TimePosition t)
    {
        auto& curve = curveOf (m);
        return curve.getNumPoints() == 0 ? a.getCurrentBaseValue() : curve.getValueAt (te::EditPosition (curvePosition (c, t)), a.getCurrentBaseValue());
    }

    /** Adds a point at a time on the timeline; returns its index. One undo step is the caller's. */
    inline int addPoint (te::Clip& c, te::AutomationCurveModifier& m, te::AutomatableParameter& a, te::TimePosition t, float value)
    {
        const auto range = a.getValueRange();
        return curveOf (m).addPoint (te::EditPosition (curvePosition (c, t)), juce::jlimit (range.getStart(), range.getEnd(), value), 0.0f, &c.edit.getUndoManager());
    }

    inline int movePoint (te::Clip& c, te::AutomationCurveModifier& m, te::AutomatableParameter& a, int index, te::TimePosition t, float value)
    {
        const auto range = a.getValueRange();
        return curveOf (m).movePoint (index, te::EditPosition (curvePosition (c, t)), juce::jlimit (range.getStart(), range.getEnd(), value), range, false, &c.edit.getUndoManager());
    }

    inline void removePoint (te::Clip& c, te::AutomationCurveModifier& m, int index) { curveOf (m).removePoint (index, &c.edit.getUndoManager()); }

    /** Takes the envelope off the clip altogether. */
    inline void remove (te::Clip& c, te::AutomationCurveModifier& m)
    {
        if (auto* list = c.getAutomationCurveList (false))
        {
            auto items = list->getItems();
            for (int i = 0; i < (int) items.size(); ++i) if (items[(size_t) i].get() == &m) { list->removeCurve (i); break; }
        }
    }

    /** The parameters a clip has envelopes for (with points), for its menu. */
    inline juce::StringArray envelopeNames (te::Clip& c)
    {
        juce::StringArray out;
        if (auto* list = c.getAutomationCurveList (false))
            for (auto& m : list->getItems())
                if (te::hasAnyPoints (*m))
                    if (auto p = te::getParameter (*m)) out.add ((p->getPlugin() != nullptr ? p->getPlugin()->getName() + ": " : juce::String()) + p->getParameterName());
        return out;
    }
}

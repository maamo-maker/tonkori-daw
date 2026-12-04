#pragma once
// Automation lanes: which parameters a track shows as lanes (saved with the session), and the
// point operations the lanes use. Values on screen are 0..1 along the parameter's own range.

#include <JuceHeader.h>

namespace te = tracktion;

namespace tonkori::automation
{
    inline const juce::Identifier lanesProp { "tkAutomationLanes" };

    inline juce::String keyOf (const te::AutomatableParameter& p)
    {
        return (p.getPlugin() != nullptr ? p.getPlugin()->itemID.toString() : juce::String()) + "/" + p.paramID;
    }

    inline te::AutomatableParameter* find (te::Track& t, const juce::String& key)
    {
        for (auto* p : t.getAllAutomatableParams()) if (keyOf (*p) == key) return p;
        return nullptr;
    }

    inline juce::StringArray laneKeys (te::Track& t)
    {
        return juce::StringArray::fromTokens (t.state.getProperty (lanesProp).toString(), ";", {});
    }

    /** The parameters shown as lanes under the track (missing ones are skipped). */
    inline juce::Array<te::AutomatableParameter*> lanes (te::Track& t)
    {
        juce::Array<te::AutomatableParameter*> out;
        for (auto& k : laneKeys (t)) if (auto* p = find (t, k)) out.add (p);
        return out;
    }

    inline void setLaneKeys (te::Track& t, const juce::StringArray& keys)
    {
        t.state.setProperty (lanesProp, keys.joinIntoString (";"), nullptr);
    }

    inline bool isShown (te::Track& t, const te::AutomatableParameter& p) { return laneKeys (t).contains (keyOf (p)); }

    inline void show (te::Track& t, te::AutomatableParameter& p, bool shouldShow)
    {
        auto keys = laneKeys (t);
        keys.removeString (keyOf (p));
        if (shouldShow) keys.add (keyOf (p));
        setLaneKeys (t, keys);
    }

    inline void replace (te::Track& t, int laneIndex, te::AutomatableParameter& p)
    {
        auto keys = laneKeys (t);
        // keep only resolvable keys so the index matches what is shown
        juce::StringArray live;
        for (auto& k : keys) if (find (t, k)) live.add (k);
        live.removeString (keyOf (p));
        if (laneIndex >= 0 && laneIndex < live.size()) live.set (laneIndex, keyOf (p)); else live.add (keyOf (p));
        setLaneKeys (t, live);
    }

    inline te::AutomatableParameter* volumeOf (te::Track& t)
    {
        if (auto* at = dynamic_cast<te::AudioTrack*> (&t))
            if (auto* vp = at->getVolumePlugin()) return vp->volParam.get();
        return nullptr;
    }

    inline te::AutomatableParameter* panOf (te::Track& t)
    {
        if (auto* at = dynamic_cast<te::AudioTrack*> (&t))
            if (auto* vp = at->getVolumePlugin()) return vp->panParam.get();
        return nullptr;
    }

    /** Name for menus and lane headers: "Volume", or "EQ: Gain 1". */
    inline juce::String displayName (te::AutomatableParameter& p)
    {
        if (auto* pl = p.getPlugin(); pl != nullptr && dynamic_cast<te::VolumeAndPanPlugin*> (pl) == nullptr)
            return pl->getName() + ": " + p.getParameterName();
        return p.getParameterName();
    }

    //==============================================================================
    inline float toNorm (te::AutomatableParameter& p, float v)   { return p.valueRange.convertTo0to1 (juce::jlimit (p.valueRange.start, p.valueRange.end, v)); }
    inline float fromNorm (te::AutomatableParameter& p, float n) { return p.valueRange.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n)); }

    inline float valueAt (te::AutomatableParameter& p, te::TimePosition t)
    {
        auto& c = p.getCurve();
        return c.getNumPoints() > 0 ? c.getValueAt (t, p.getCurrentBaseValue()) : p.getCurrentBaseValue();
    }

    inline int addPoint (te::AutomatableParameter& p, te::TimePosition t, float value, juce::UndoManager* um, float curve = 0.0f)
    {
        auto& c = p.getCurve();
        // the first point keeps the level before it: start from the current value
        if (c.getNumPoints() == 0 && t > te::TimePosition()) c.addPoint (te::TimePosition(), p.getCurrentBaseValue(), 0.0f, um);
        return c.addPoint (t, value, curve, um);
    }

    /** Freehand: replaces the points in a range with points every step. */
    inline void drawRange (te::AutomatableParameter& p, te::TimeRange range, std::function<float (te::TimePosition)> valueAtTime,
                           te::TimeDuration step, juce::UndoManager* um)
    {
        auto& c = p.getCurve();
        c.removePointsInRegion (range.expanded (te::TimeDuration::fromSeconds (1e-6)), um);
        for (auto t = range.getStart(); t <= range.getEnd(); t = t + step) addPoint (p, t, valueAtTime (t), um);
    }

    /** A straight ramp across a time range (keeps the curve outside it). */
    inline void ramp (te::AutomatableParameter& p, te::TimeRange range, float from, float to, juce::UndoManager* um)
    {
        auto& c = p.getCurve();
        const float before = valueAt (p, range.getStart()), after = valueAt (p, range.getEnd());
        c.removePointsInRegion (range, um);
        const auto eps = te::TimeDuration::fromSeconds (0.001);
        if (range.getStart() > te::TimePosition() + eps) addPoint (p, range.getStart() - eps, before, um);
        addPoint (p, range.getStart(), from, um);
        addPoint (p, range.getEnd(), to, um);
        addPoint (p, range.getEnd() + eps, after, um);
    }

    /** Thins out points that a straight line would reproduce within a tolerance (0..1 of the range). */
    inline void simplify (te::AutomatableParameter& p, te::TimeRange range, float tolerance, juce::UndoManager* um)
    {
        p.getCurve().simplify (range, 0.01, tolerance * (p.valueRange.end - p.valueRange.start), um);
    }
}

#pragma once
// Automation lanes: which parameters a track shows as lanes (saved with the session), and the
// point operations the lanes use. Values on screen are 0..1 along the parameter's own range.

#include <JuceHeader.h>

namespace te = tracktion;

#include <optional>

namespace tonkori::automation
{
    inline const juce::Identifier lanesProp { "tkAutomationLanes" };

    inline juce::String keyOf (const te::AutomatableParameter& p)
    {
        return (p.getPlugin() != nullptr ? p.getPlugin()->itemID.toString() : juce::String()) + "/" + p.paramID;
    }

    /** The engine's older pair of dry and wet levels, which every effect's Dry/Wet replaces (the owner, 14 Dec). */
    inline bool isOldDryWetPair (const te::AutomatableParameter& p) { return p.paramID == "dry level" || p.paramID == "wet level"; }

    /** Parameters a person automates: not a VCA's hidden gain stage (build 50), which follows its VCA's lane, and not
        the engine's older dry and wet levels (each effect's Dry/Wet is the one to use). */
    inline bool isOwn (const te::AutomatableParameter& p)
    {
        auto* pl = p.getPlugin();
        return (pl == nullptr || ! pl->state.hasProperty ("tkVcaGain")) && ! isOldDryWetPair (p);
    }

    /** An effect's Dry/Wet (engine patch 0023), if it has one. */
    inline te::AutomatableParameter* dryWetOf (te::Plugin& p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p); ext != nullptr && ext->hasDryWet()) return ext->dryWetMix.get();
        return nullptr;
    }

    inline juce::Array<te::AutomatableParameter*> ownParams (te::Track& t)
    {
        juce::Array<te::AutomatableParameter*> r;
        for (auto* p : t.getAllAutomatableParams()) if (isOwn (*p)) r.add (p);
        return r;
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

    /** Build 51, row 6: isolate. An isolated lane is protected from writing: the engine never records it in a pass
        (engine patch 0015 reads this list), a Latch, Write or Trim pass leaves it, and recalling an automation
        snapshot skips it. Drawing on it by hand still works. Kept on the plug-in, so it saves with the session. */
    inline const juce::Identifier isolatedProp { "tkIsolated" };

    inline bool canIsolate (const te::AutomatableParameter& p) { return p.getPlugin() != nullptr; }

    inline bool isolated (const te::AutomatableParameter& p)
    {
        auto* pl = p.getPlugin();
        return pl != nullptr && pl->state.hasProperty (isolatedProp)
            && juce::StringArray::fromTokens (pl->state[isolatedProp].toString(), ";", {}).contains (p.paramID);
    }

    inline void setIsolated (te::AutomatableParameter& p, bool on, juce::UndoManager* um)
    {
        auto* pl = p.getPlugin();
        if (pl == nullptr || isolated (p) == on) return;
        auto ids = juce::StringArray::fromTokens (pl->state[isolatedProp].toString(), ";", {});
        if (on) ids.addIfNotAlreadyThere (p.paramID); else ids.removeString (p.paramID);
        if (ids.isEmpty()) pl->state.removeProperty (isolatedProp, um);
        else pl->state.setProperty (isolatedProp, ids.joinIntoString (";"), um);
    }

    /** Folded: the lanes are kept (which parameters, in which order) but not drawn; the track's A button folds and unfolds them. */
    inline const juce::Identifier foldedProp { "tkAutomationFolded" };
    inline bool folded (te::Track& t)                { return (bool) t.state.getProperty (foldedProp, false); }
    inline void setFolded (te::Track& t, bool f)     { t.state.setProperty (foldedProp, f, nullptr); }

    inline void show (te::Track& t, te::AutomatableParameter& p, bool shouldShow)
    {
        auto keys = laneKeys (t);
        keys.removeString (keyOf (p));
        if (shouldShow) { keys.add (keyOf (p)); setFolded (t, false); }
        setLaneKeys (t, keys);
    }

    /** The A button: folds the lanes away, or unfolds them; with none chosen yet, opens a lane for each parameter
        that holds automation (the volume when none does). */
    inline void toggleLanes (te::Track& t)
    {
        if (! lanes (t).isEmpty()) { setFolded (t, ! folded (t)); return; }
        juce::Array<te::AutomatableParameter*> automated;
        for (auto* p : ownParams (t)) if (p->hasAutomationPoints()) automated.add (p);
        if (automated.isEmpty())
            if (auto* at = dynamic_cast<te::AudioTrack*> (&t))
                if (auto* vp = at->getVolumePlugin()) if (auto v = vp->volParam) automated.add (v.get());
        for (auto* p : automated) show (t, *p, true);
        setFolded (t, false);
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
    //==============================================================================
    // Shapes drawn into a time range (Ableton draws these into a selection), steps for the pencil
    // on the grid, and a segment moved up or down. Values are 0..1 along the parameter's range.

    enum class Shape { rise, fall, sCurve, sine, triangle, square, saw };

    inline const juce::StringArray& shapeNames()
    {
        static const juce::StringArray n { "Rise", "Fall", "S-curve", "Sine", "Triangle", "Square", "Saw" };
        return n;
    }

    /** The shape's value (0..1) at a place in it (0..1 across the range), for some cycles. */
    inline float shapeAt (Shape s, double x, int cycles)
    {
        const double pi = juce::MathConstants<double>::pi;
        const double ph = x * juce::jmax (1, cycles);
        const double f = ph - std::floor (ph);
        switch (s)
        {
            case Shape::rise:     return (float) x;
            case Shape::fall:     return (float) (1.0 - x);
            case Shape::sCurve:   return (float) (0.5 - 0.5 * std::cos (pi * x));
            case Shape::sine:     return (float) (0.5 + 0.5 * std::sin (2.0 * pi * ph));
            case Shape::triangle: return (float) (f < 0.5 ? 2.0 * f : 2.0 - 2.0 * f);
            case Shape::square:   return f < 0.5 ? 1.0f : 0.0f;
            case Shape::saw:      return (float) f;
        }
        return 0.0f;
    }

    /** Replaces the points in a range with a shape between two values (0..1). The curve keeps its
        value just before and just after the range, as ramp() does. Lines are kept straight where the
        shape is straight; curves get enough points to look smooth at any zoom. */
    inline void drawShape (te::AutomatableParameter& p, te::TimeRange range, Shape s, float lowNorm, float highNorm, int cycles, juce::UndoManager* um)
    {
        auto& c = p.getCurve();
        // the values just outside the range (a shape drawn again in the same place replaces the last one's edges too)
        const auto eps = te::TimeDuration::fromSeconds (0.001);
        const float before = valueAt (p, range.getStart() - eps - eps), after = valueAt (p, range.getEnd() + eps + eps);
        c.removePointsInRegion ({ range.getStart() - eps * 1.5, range.getEnd() + eps * 1.5 }, um);
        if (range.getStart() > te::TimePosition() + eps) addPoint (p, range.getStart() - eps, before, um);
        const double len = range.getLength().inSeconds();
        auto at = [&] (double x) { return range.getStart() + te::TimeDuration::fromSeconds (x * len); };
        auto val = [&] (float n) { return fromNorm (p, lowNorm + (highNorm - lowNorm) * n); };
        cycles = juce::jmax (1, cycles);
        std::vector<double> xs;
        switch (s)
        {
            case Shape::rise: case Shape::fall: xs = { 0.0, 1.0 }; break;
            case Shape::triangle: for (int k = 0; k <= 2 * cycles; ++k) xs.push_back ((double) k / (2 * cycles)); break;
            case Shape::sCurve: for (int k = 0; k <= 24; ++k) xs.push_back (k / 24.0); break;
            case Shape::sine: for (int k = 0; k <= 24 * cycles; ++k) xs.push_back ((double) k / (24 * cycles)); break;
            case Shape::square:
            case Shape::saw:
                for (int k = 0; k < cycles; ++k)
                {
                    const double a = (double) k / cycles, b = (double) (k + 1) / cycles, edge = 0.0005 / juce::jmax (1e-6, len);
                    if (s == Shape::square) { xs.push_back (a); xs.push_back ((a + b) * 0.5 - edge); xs.push_back ((a + b) * 0.5); xs.push_back (b - edge); }
                    else { xs.push_back (a); xs.push_back (b - edge); }
                }
                xs.push_back (1.0);
                break;
        }
        for (auto x : xs)
        {
            float n = shapeAt (s, juce::jmin (x, 1.0), cycles);
            if (s == Shape::saw && x >= 1.0) n = 0.0f;                    // each tooth falls back at its end
            if (s == Shape::square && x >= 1.0) n = 0.0f;                 // the last low half runs to the end
            addPoint (p, at (x), val (n), um);
        }
        addPoint (p, range.getEnd() + eps, after, um);
    }

    /** The pencil on the grid: a flat step for each grid cell from start to end, at its value (0..1). */
    inline void drawSteps (te::AutomatableParameter& p, const std::vector<te::TimeRange>& cells, const std::vector<float>& norms, juce::UndoManager* um)
    {
        if (cells.empty()) return;
        auto& c = p.getCurve();
        const te::TimeRange all (cells.front().getStart(), cells.back().getEnd());
        const auto eps = te::TimeDuration::fromSeconds (0.0005);
        const float before = valueAt (p, all.getStart() - eps - eps), after = valueAt (p, all.getEnd() + eps + eps);
        c.removePointsInRegion ({ all.getStart() - eps * 1.5, all.getEnd() + eps * 1.5 }, um);
        if (all.getStart() > te::TimePosition() + eps) addPoint (p, all.getStart() - eps, before, um);   // a step up, not a ramp into it
        for (size_t i = 0; i < cells.size() && i < norms.size(); ++i)
        {
            const float v = fromNorm (p, norms[i]);
            addPoint (p, cells[i].getStart(), v, um);
            addPoint (p, cells[i].getEnd() - eps, v, um);
        }
        addPoint (p, all.getEnd(), after, um);
    }

    /** Moves the segment from point index to the next up or down by a step (0..1 of the range): both ends together. */
    inline void moveSegment (te::AutomatableParameter& p, int index, float deltaNorm, const std::pair<float, float>& startNorms, juce::UndoManager* um)
    {
        auto& c = p.getCurve();
        if (index < 0 || index + 1 >= c.getNumPoints()) return;
        // keep the shape: the move stops where either end would leave the range
        const float d = juce::jlimit (-juce::jmin (startNorms.first, startNorms.second), 1.0f - juce::jmax (startNorms.first, startNorms.second), deltaNorm);
        c.movePoint (p, index, c.getPointTime (index), fromNorm (p, startNorms.first + d), false, um);
        c.movePoint (p, index + 1, c.getPointTime (index + 1), fromNorm (p, startNorms.second + d), false, um);
    }
    /** A value typed as the lane shows it ("-6", "-6 dB", "40 %", "2.5 kHz"): found by searching the parameter's own
        read-out, so it works for any parameter whose figure rises or falls steadily along its range. */
    inline std::optional<float> valueFromText (te::AutomatableParameter& p, const juce::String& typed)
    {
        auto numberIn = [] (const juce::String& s) -> std::optional<double>
        {
            auto t = s.trim().retainCharacters ("0123456789.-+eEkK");
            const bool kilo = t.containsAnyOf ("kK");
            t = t.removeCharacters ("kK");
            if (t.isEmpty() || ! t.containsAnyOf ("0123456789")) return {};
            double v = t.getDoubleValue();
            if (kilo || s.containsIgnoreCase ("khz")) v *= 1000.0;
            return v;
        };
        const auto target = numberIn (typed);
        if (! target)
        {
            if (p.stringToValueFunction) return juce::jlimit (p.valueRange.start, p.valueRange.end, p.stringToValue (typed));
            return {};
        }
        auto shown = [&] (float n) -> double
        {
            const auto text = p.valueToString (fromNorm (p, n));
            if (text.containsIgnoreCase ("-inf")) return -1.0e9;
            auto v = numberIn (text);
            return v ? *v : std::numeric_limits<double>::quiet_NaN();
        };
        const double lo = shown (0.0f), hi = shown (1.0f);
        if (std::isnan (lo) || std::isnan (hi) || lo == hi) return {};
        const bool rising = hi > lo;
        if ((rising && *target <= lo) || (! rising && *target >= lo)) return fromNorm (p, 0.0f);
        if ((rising && *target >= hi) || (! rising && *target <= hi)) return fromNorm (p, 1.0f);
        float a = 0.0f, b = 1.0f;
        for (int k = 0; k < 48; ++k)
        {
            const float m = 0.5f * (a + b);
            const double v = shown (m);
            if (std::isnan (v)) return {};
            if ((v < *target) == rising) a = m; else b = m;
        }
        return fromNorm (p, 0.5f * (a + b));
    }
    //==============================================================================
    /** Edit > Automation Moves with Clips (on unless turned off; kept in the app's settings by the app). */
    inline bool& followsClips() { static bool on = true; return on; }

    /** Transport > Envelopes on Clips: a track whose lanes are folded shows its first lane over its clips. */
    inline bool& onClips() { static bool on = true; return on; }

    /** Automation that goes with a clip: the points of 'from' (on 'src') land 'by' later (on 'dst', which may be the
        same parameter), moved or copied. The curve around the old place and around the new one keeps its value;
        what was where it lands is replaced. Returns the number of points carried (0: nothing there to carry). */
    inline int carry (te::AutomatableParameter& src, te::AutomatableParameter& dst, te::TimeRange from, te::TimeDuration by, bool copy, juce::UndoManager* um)
    {
        auto& sc = src.getCurve();
        if (sc.getNumPoints() == 0) return 0;
        struct P { te::TimePosition t; float v, c; };
        std::vector<P> pts;
        for (int i = 0; i < sc.getNumPoints(); ++i)
            if (from.containsInclusive (sc.getPointTime (i))) pts.push_back ({ sc.getPointTime (i), sc.getPointValue (i), sc.getPointCurve (i) });
        const float startV = valueAt (src, from.getStart()), endV = valueAt (src, from.getEnd());

        const auto eps = te::TimeDuration::fromSeconds (0.001);
        auto clear = [&] (te::AutomatableParameter& p, te::TimeRange r)
        {
            auto& c = p.getCurve();
            const float before = valueAt (p, r.getStart() - eps - eps), after = valueAt (p, r.getEnd() + eps + eps);
            c.removePointsInRegion ({ r.getStart() - eps * 1.5, r.getEnd() + eps * 1.5 }, um);
            if (r.getStart() > te::TimePosition() + eps) addPoint (p, r.getStart() - eps, before, um);
            addPoint (p, r.getEnd() + eps, after, um);
        };
        if (! copy) clear (src, from);
        const te::TimeRange to (from.getStart() + by, from.getEnd() + by);
        clear (dst, to);
        addPoint (dst, to.getStart(), startV, um);
        for (auto& q : pts)
            if (q.t > from.getStart() && q.t < from.getEnd()) addPoint (dst, q.t + by, q.v, um, q.c);
        addPoint (dst, to.getEnd(), endV, um);
        return (int) pts.size() + 2;
    }
}

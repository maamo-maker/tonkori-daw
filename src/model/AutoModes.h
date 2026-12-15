#pragma once

#include <JuceHeader.h>
#include "Automation.h"

namespace te = tracktion;

/*  Build 50, row 15: automation modes (Pro Tools' Off / Read / Touch / Latch / Write / Trim), per session.

    The engine records Touch: a control's moves are written while it is held, and the lane glides back to what was
    there when it is let go. Latch, Write and Trim are Touch's recording, finished when the pass stops:
      Latch: after the last release, the last value is held to the end of the pass.
      Write: the whole pass is written. Before the first touch, the value the control had when the pass began;
             after the last release, the last value. Every lane shown on a track is written, touched or not.
      Trim:  a move is an offset. Under the touched span, the lane keeps its shape and is raised or lowered by
             how far the control moved from where it was taken (in dB on a volume lane).
    A pass begins its own undo step, so one Undo removes all it wrote. */

namespace tonkori::automodes
{
    enum class Mode { read = 0, touch, latch, write, trim };
    inline const juce::Identifier modeProp ("tkAutoMode");

    /** The session's mode. A session nobody set one in plays its automation back and writes none (Read): the owner,
        14 Dec, "fader settings don't save". It used to be Touch, with the engine's writing on by default, so a fader
        moved while playing was recorded and glided back when let go, and the lane then set the level for good. */
    inline Mode mode (const te::Edit& e) { return (Mode) juce::jlimit (0, 4, (int) e.state.getProperty (modeProp, (int) Mode::read)); }
    inline const char* modeName (Mode m) { static const char* n[] { "Read", "Touch", "Latch", "Write", "Trim" }; return n[(int) m]; }

    /** Sets the mode; the engine records in every mode but Read. */
    inline void setMode (te::Edit& e, Mode m)
    {
        e.state.setProperty (modeProp, (int) m, nullptr);
        e.getAutomationRecordManager().setWritingAutomation (m != Mode::read);
    }

    /** As a session opens (new or saved): the engine writes in the session's mode. With no mode chosen, that is
        Read, whatever an earlier build left in the engine's own setting (on, unless someone had turned it off). A
        mode chosen with Automation Write or the Mode menu is kept. */
    inline void settleOnOpen (te::Edit& e)
    {
        if (! e.state.hasProperty (modeProp)) setMode (e, Mode::read);
        else e.getAutomationRecordManager().setWritingAutomation (mode (e) != Mode::read);
    }

    /** What to say when a fader (or pan) is moved with the session stopped and its lane will take it back on
        playback: the lane has points, is not bypassed, and automation is read. Empty when the move will stay. */
    inline juce::String followsLane (te::Track& t, te::AutomatableParameter& p)
    {
        auto& c = p.getCurve();
        const int n = c.getNumPoints();
        if (n < 2 || c.bypass.get() || ! t.edit.getAutomationRecordManager().isReadingAutomation()) return {};
        return t.getName() + "'s " + p.getParameterName().toLowerCase() + " follows its automation lane (" + juce::String (n)
             + " points): when the session plays, the fader goes back to the lane. To keep a fixed level, right-click the track"
               " > Automation > Clear This Track's Automation, or turn Automation On (this track) off.";
    }

    struct Point { double t; float v, curve; };

    inline std::vector<Point> pointsOf (te::AutomationCurve& c)
    {
        std::vector<Point> p;
        for (int i = 0; i < c.getNumPoints(); ++i) p.push_back ({ c.getPointTime (i).inSeconds(), c.getPointValue (i), c.getPointCurve (i) });
        return p;
    }

    /** The value of a list of points at t, as the curve would give it (linear between points). */
    inline float valueOf (const std::vector<Point>& p, double t, float fallback)
    {
        if (p.empty()) return fallback;
        if (t <= p.front().t) return p.front().v;
        for (size_t i = 1; i < p.size(); ++i)
            if (t <= p[i].t)
            {
                const double span = p[i].t - p[i - 1].t;
                return span > 0 ? p[i - 1].v + (float) ((t - p[i - 1].t) / span) * (p[i].v - p[i - 1].v) : p[i].v;
            }
        return p.back().v;
    }

    /** Holds `v` from t0 to t1 on the curve (the points between go). */
    inline void hold (te::AutomationCurve& c, double t0, double t1, float v, juce::UndoManager* um)
    {
        if (t1 <= t0) return;
        c.removePointsInRegion (te::TimeRange (te::TimePosition::fromSeconds (t0), te::TimePosition::fromSeconds (t1 + 1.0e-6)), um);
        c.addPoint (te::TimePosition::fromSeconds (t0), v, 0.0f, um);
        c.addPoint (te::TimePosition::fromSeconds (t1), v, 0.0f, um);
    }

    /** Latch: after the last release (at `release`, value `v`), hold `v` to the end of the pass. */
    inline void finishLatch (te::AutomationCurve& c, double release, float v, double passEnd, juce::UndoManager* um)
    {
        hold (c, release, passEnd, v, um);
    }

    /** Write: hold the starting value from the pass start to the first touch, and latch the last value to the end. */
    inline void finishWrite (te::AutomationCurve& c, double passStart, float startValue, std::optional<double> firstTouch,
                             std::optional<std::pair<double, float>> lastRelease, double passEnd, juce::UndoManager* um)
    {
        if (! firstTouch) { hold (c, passStart, passEnd, startValue, um); return; }
        hold (c, passStart, *firstTouch, startValue, um);
        if (lastRelease) finishLatch (c, lastRelease->first, lastRelease->second, passEnd, um);
    }

    /** Trim: under each touched span, the lane as it was before the pass plus how far the control moved from where it
        was taken. `before` is the lane before the pass; the curve holds the engine's absolute recording. On a volume
        lane the offset is in dB. */
    inline void finishTrim (te::AutomationCurve& c, const std::vector<Point>& before, const std::vector<std::pair<double, double>>& spans,
                            float fallback, bool volume, juce::UndoManager* um, juce::Range<float> range = { 0.0f, 1.0f })
    {
        auto toDb = [] (float pos) { return (double) te::volumeFaderPositionToDB (pos); };
        auto fromDb = [] (double db) { return te::decibelsToVolumeFaderPosition ((float) db); };
        for (auto [t0, t1] : spans)
        {
            const auto now = pointsOf (c);
            const float grabbed = valueOf (before, t0, fallback);          // where the control was taken
            std::vector<Point> out;
            std::set<double> times;
            for (auto& p : now)    if (p.t >= t0 && p.t <= t1) times.insert (p.t);
            for (auto& p : before) if (p.t >= t0 && p.t <= t1) times.insert (p.t);
            times.insert (t0); times.insert (t1);
            for (double t : times)
            {
                const float moved = valueOf (now, t, grabbed), old = valueOf (before, t, fallback);
                const float v = volume ? fromDb (toDb (old) + (toDb (moved) - toDb (grabbed)))
                                       : range.clipValue (old + (moved - grabbed));   // the parameter's own range (X, Y, Z: -1 to 1)
                out.push_back ({ t, v, 0.0f });
            }
            // after the span, the lane as it was (no glide of the engine's absolute value left behind)
            const double tail = t1 + (double) te::AutomationRecordManager::getGlideSeconds (c.edit.engine).inSeconds() + 0.001;
            c.removePointsInRegion (te::TimeRange (te::TimePosition::fromSeconds (t0), te::TimePosition::fromSeconds (tail)), um);
            for (auto& p : out) c.addPoint (te::TimePosition::fromSeconds (p.t), p.v, 0.0f, um);
            for (auto& p : before) if (p.t > t1 && p.t <= tail) c.addPoint (te::TimePosition::fromSeconds (p.t), p.v, p.curve, um);
            c.addPoint (te::TimePosition::fromSeconds (tail), valueOf (before, tail, fallback), 0.0f, um);
        }
    }

    /** One pass of the transport in Latch, Write or Trim: listens to every parameter's touches, then finishes. */
    class Pass : private te::AutomatableParameter::Listener
    {
    public:
        Pass (te::Edit& e, Mode m) : edit (e), passMode (m)
        {
            start = edit.getTransport().getPosition().inSeconds();
            edit.getUndoManager().beginNewTransaction ("Automation " + juce::String (modeName (m)) + " pass");
            for (auto* p : edit.getAllAutomatableParams (true))
            {
                p->addListener (this);
                watched[p] = te::Selectable::WeakRef (p);
                if (passMode == Mode::write) startValues[p] = p->getCurrentValue();
            }
        }
        ~Pass() override { detach(); }

        /** The pass is over (the transport stopped at `stopTime`): Latch, Write or Trim finish the lanes. */
        void finish (double stopTime)
        {
            detach();
            auto* um = &edit.getUndoManager();
            std::set<te::AutomatableParameter*> done;
            for (auto& [p, s] : state)
            {
                if (! alive (p) || automation::isolated (*p)) continue;
                auto& c = p->getCurve();
                if (passMode == Mode::latch && s.lastRelease) finishLatch (c, s.lastRelease->first, s.lastRelease->second, stopTime, um);
                if (passMode == Mode::write) finishWrite (c, start, startValues.count (p) ? startValues[p] : p->getCurrentValue(), s.firstTouch, s.lastRelease, stopTime, um);
                if (passMode == Mode::trim) finishTrim (c, s.before, s.spans, p->getCurrentBaseValue(), p->getParameterName().containsIgnoreCase ("volume"), um, p->getValueRange());
                done.insert (p);
            }
            if (passMode == Mode::write)
                for (auto* t : te::getAudioTracks (edit))
                    for (auto* p : automation::lanes (*t))
                        if (! done.count (p) && startValues.count (p) && ! automation::isolated (*p)) finishWrite (p->getCurve(), start, startValues[p], {}, {}, stopTime, um);
        }

        // what the listeners hear, for tests (a person's touch arrives here the same way)
        void touched (te::AutomatableParameter& p)  { parameterChangeGestureBegin (p); }
        void released (te::AutomatableParameter& p) { parameterChangeGestureEnd (p); }

    private:
        struct State
        {
            std::optional<double> firstTouch, touchStart;
            std::optional<std::pair<double, float>> lastRelease;
            std::vector<Point> before;
            std::vector<std::pair<double, double>> spans;
            bool snapped = false;
        };
        te::Edit& edit;
        Mode passMode;
        double start = 0;
        // each parameter listened to, weakly: one deleted with its track (its plug-in freed) goes from here by itself,
        // and one still there after its track was deleted is still let go of; none is kept alive by the pass
        std::map<te::AutomatableParameter*, te::Selectable::WeakRef> watched;
        bool listening = true;
        std::map<te::AutomatableParameter*, float> startValues;
        std::map<te::AutomatableParameter*, State> state;

        double now() const { return edit.getTransport().getPosition().inSeconds(); }
        bool alive (te::AutomatableParameter* p) const
        {
            auto it = watched.find (p);
            return it != watched.end() && it->second != nullptr && edit.getAllAutomatableParams (true).contains (p);
        }
        void detach()
        {
            if (! listening) return;
            listening = false;
            for (auto& [p, ref] : watched)
                if (ref != nullptr) p->removeListener (this);       // every one that still exists, in the session or not
        }
        void curveHasChanged (te::AutomatableParameter&) override {}
        void parameterChangeGestureBegin (te::AutomatableParameter& p) override
        {
            auto& s = state[&p];
            if (! s.snapped) { s.before = pointsOf (p.getCurve()); s.snapped = true; }     // the lane before this pass touched it
            const double t = now();
            if (! s.firstTouch) s.firstTouch = t;
            s.touchStart = t;
        }
        void parameterChangeGestureEnd (te::AutomatableParameter& p) override
        {
            auto& s = state[&p];
            const double t = now();
            s.lastRelease = std::pair<double, float> { t, p.getCurrentValue() };
            if (s.touchStart) s.spans.push_back ({ *s.touchStart, t });
            s.touchStart.reset();
        }
    };
}

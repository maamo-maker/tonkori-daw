#pragma once

#include <JuceHeader.h>

/*  Build 63 (main line), "Feel": motion driven by the display's own refresh (juce::VBlankAttachment) rather than by
    timers at their own rates, so what moves moves every frame, evenly.

    - Glide: the playhead drawn every frame from the transport's last position and the time it was seen, corrected
      gently toward each new report (so uneven audio blocks never show), snapping at a locate or a loop.
    - Spring: eases a value to where it is sent (critically damped: no overshoot), or with a little settle.
    - Glow: lit at once, fading over about 150 ms (an LED's afterglow).
    - KeyboardMotion: the MIDI editor's keys, down with each sounding note by its velocity, back with a small settle,
      held by the sustain pedal.
    - soundingAt: which of a clip's notes sound at a beat, and whether its sustain pedal is down.
    - mode(): Smooth, or Reduced (Settings > Appearance > Motion), where everything goes straight to its end. */

namespace tonkori::ui::motion
{
    enum class Mode { smooth, reduced };
    inline Mode& mode() { static Mode m = Mode::smooth; return m; }
    inline bool reduced() { return mode() == Mode::reduced; }

    //==============================================================================
    struct Spring
    {
        double value = 0.0, velocity = 0.0, target = 0.0;
        double omega = 48.6;     // rad/s: 98 % of a step in about 120 ms when critically damped
        double zeta = 1.0;

        void snap (double v) { value = target = v; velocity = 0.0; }

        void step (double dt)
        {
            if (reduced() || dt <= 0.0) { if (reduced()) snap (target); return; }
            // semi-implicit Euler in steps of at most 2 ms: stable for the stiff springs used here
            const int n = juce::jmax (1, (int) std::ceil (dt / 0.002));
            const double h = dt / n;
            for (int i = 0; i < n; ++i)
            {
                const double a = omega * omega * (target - value) - 2.0 * zeta * omega * velocity;
                velocity += a * h;
                value += velocity * h;
            }
            if (std::abs (target - value) < 1.0e-6 && std::abs (velocity) < 1.0e-5) snap (target);
        }

        bool moving() const { return value != target || velocity != 0.0; }
    };

    //==============================================================================
    struct Glow
    {
        double level = 0.0, target = 0.0, fall = 0.15;   // seconds: the afterglow's time constant

        void set (double v) { target = v; if (v > level) level = v; }

        void step (double dt)
        {
            if (reduced()) { level = target; return; }
            if (level > target) level = target + (level - target) * std::exp (-dt / fall);
            if (level - target < 1.0e-4) level = target;
        }
    };

    //==============================================================================
    /** The playhead's position for each frame. `update` with the transport's position, the time it was read (seconds,
        any steady clock), whether it plays and its speed; `at` gives the position to draw at a frame's time. */
    struct Glide
    {
        double basePos = 0.0, baseTime = 0.0, speed = 1.0;
        bool playing = false;
        double snapBeyond = 0.05;      // seconds: a bigger difference is a locate or a loop
        double correction = 0.1;       // the share of the difference taken at each report

        void update (double pos, double now, bool isPlaying, double rate)
        {
            if (! isPlaying || ! playing)
            {
                basePos = pos; baseTime = now; speed = rate; playing = isPlaying;
                return;
            }
            const double predicted = basePos + (now - baseTime) * speed;
            const double error = pos - predicted;
            if (std::abs (error) > snapBeyond) { basePos = pos; baseTime = now; }
            else { basePos = predicted + error * correction; baseTime = now; }
            speed = rate;
        }

        double at (double now) const { return playing ? basePos + (now - baseTime) * speed : basePos; }
    };

    //==============================================================================
    /** One key: its travel (0 at rest, 1 fully down) and its glow. */
    struct KeyMotion
    {
        Spring depth;
        Glow glow;
        bool held = false, sustained = false;

        KeyMotion() { depth.omega = 90.0; depth.zeta = 1.0; glow.fall = 0.12; }

        void press (int velocity)
        {
            const double v = juce::jlimit (1, 127, velocity) / 127.0;
            held = true; sustained = false;
            depth.target = 0.35 + 0.65 * v;
            depth.omega = 90.0; depth.zeta = 1.0;          // quick and firm on the way down
            glow.set (0.5 + 0.5 * v);
        }

        void release (bool pedalDown)
        {
            held = false;
            if (pedalDown) { sustained = true; depth.target *= 0.6; glow.set (0.45); return; }
            letGo();
        }

        void letGo()
        {
            sustained = false;
            depth.target = 0.0;
            depth.omega = 45.0; depth.zeta = 0.7;          // back up with a small settle
            glow.set (0.0);
        }

        void step (double dt) { depth.step (dt); glow.step (dt); }
        bool moving() const { return depth.moving() || glow.level != glow.target; }
    };

    /** The whole keyboard. Tell it each frame which notes sound (velocity, 0 for silent) and whether the sustain pedal
        is down; step it by the frame's time. */
    class KeyboardMotion
    {
    public:
        void set (const std::array<juce::uint8, 128>& velocities, bool pedalDown)
        {
            for (int p = 0; p < 128; ++p)
            {
                auto& k = keys[(size_t) p];
                const int v = velocities[(size_t) p];
                if (v > 0 && ! k.held) k.press (v);
                else if (v == 0 && k.held) k.release (pedalDown);
                else if (v == 0 && k.sustained && ! pedalDown) k.letGo();
            }
            pedal = pedalDown;
        }

        void step (double dt) { for (auto& k : keys) k.step (dt); }

        double depth (int pitch) const { return pitch >= 0 && pitch < 128 ? keys[(size_t) pitch].depth.value : 0.0; }
        double glow (int pitch) const  { return pitch >= 0 && pitch < 128 ? keys[(size_t) pitch].glow.level : 0.0; }
        bool moving() const { for (auto& k : keys) if (k.moving()) return true; return false; }
        bool anyDown() const { for (auto& k : keys) if (k.depth.value != 0.0 || k.held || k.sustained) return true; return false; }

    private:
        std::array<KeyMotion, 128> keys;
        bool pedal = false;
    };

    //==============================================================================
    /** A zoom or a page turn that a view eases through. A zoom moves the scale in equal ratios (its logarithm) and keeps
        the moment under its anchor where it is; a page turn moves the view's start. `step` writes the frame's scale and
        start; `active` is false once it has arrived (at once with motion reduced). */
    class ViewEase
    {
    public:
        void zoom (double fromPps, double toPps, double anchorX, double viewStart)
        {
            kind = Kind::zoom;
            logFrom = std::log (fromPps); logTo = std::log (toPps); ppsTo = toPps;
            anchor = anchorX; anchorTime = viewStart + anchorX / fromPps;
            begin();
        }

        void scrollTo (double fromStart, double toStart)
        {
            kind = Kind::scroll;
            startFrom = fromStart; startTo = toStart;
            begin();
        }

        bool active() const { return kind != Kind::none; }

        void step (double dt, double& pps, double& viewStart)
        {
            if (kind == Kind::none) return;
            progress.step (dt);
            const double u = reduced() ? 1.0 : juce::jlimit (0.0, 1.0, progress.value);
            const bool done = reduced() || progress.value >= 0.999 || ! progress.moving();   // within a thousandth: arrived
            if (kind == Kind::zoom)
            {
                pps = done ? ppsTo : std::exp (logFrom + (logTo - logFrom) * u);
                viewStart = juce::jmax (0.0, anchorTime - anchor / pps);
            }
            else viewStart = done ? startTo : startFrom + (startTo - startFrom) * u;
            if (done) kind = Kind::none;
        }

    private:
        enum class Kind { none, zoom, scroll } kind = Kind::none;
        Spring progress;
        double logFrom = 0, logTo = 0, ppsTo = 1, anchor = 0, anchorTime = 0, startFrom = 0, startTo = 0;

        void begin() { progress.snap (0.0); progress.target = 1.0; progress.omega = 48.6; progress.zeta = 1.0; }
    };

    //==============================================================================
    struct Sounding
    {
        std::array<juce::uint8, 128> velocity {};
        bool pedal = false;
    };

    /** The clip's notes sounding at `beat` (clip beats) and its sustain pedal (CC 64 at 64 or more). */
    inline Sounding soundingAt (const tracktion::MidiList& list, double beat)
    {
        Sounding s;
        for (auto* n : list.getNotes())
        {
            if (n->isMute()) continue;
            const double a = n->getStartBeat().inBeats(), b = n->getEndBeat().inBeats();
            if (beat >= a && beat < b)
                s.velocity[(size_t) juce::jlimit (0, 127, n->getNoteNumber())] = (juce::uint8) juce::jlimit (1, 127, n->getVelocity());
        }
        double lastPedalBeat = -1.0e9;
        for (auto* c : list.getControllerEvents())
        {
            if (c->getType() != 64) continue;
            const double at = c->getBeatPosition().inBeats();
            if (at <= beat && at >= lastPedalBeat) { lastPedalBeat = at; s.pedal = (c->getControllerValue() >> 7) >= 64; }
        }
        return s;
    }
}

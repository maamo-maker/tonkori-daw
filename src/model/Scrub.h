#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Build 50, row 6: scrub and shuttle (Pro Tools' Scrubber, Scrub Trim and numeric-keypad Shuttle; Back and Play).

    Both use the engine's own cueing, the one its rewind and fast-forward buttons use: while the user "drags", the
    play head plays short looped blocks at the position given, so the audio is heard wherever the position is put,
    forwards or backwards, playing or stopped. Nothing new runs on the audio thread.

    Scrubbing: a drag puts the position under the mouse. Shuttle: a timer moves the position at a chosen speed
    (1/4x to 4x, either way) until Stop. Each start and stop is idempotent, so no run of key presses can leave the
    transport dragging. */

namespace tonkori::scrub
{
    /** A scrub drag: begin, then `at` for each mouse position, then end. */
    struct Scrubber
    {
        explicit Scrubber (te::TransportControl& t) : tc (t) {}

        void begin()
        {
            if (active) return;
            active = true;
            if (tc.isPlaying()) tc.stop (false, false);     // a scrub takes over from playback, as in Pro Tools
            tc.setUserDragging (true);
        }
        void at (te::TimePosition t)
        {
            if (! active) begin();
            tc.setPosition (std::max (te::TimePosition(), t));
        }
        void end()
        {
            if (! active) return;
            active = false;
            tc.setUserDragging (false);
        }
        bool isActive() const { return active; }

    private:
        te::TransportControl& tc;
        bool active = false;
    };

    /** Shuttle: plays (cues) at a speed until stopped. Speeds are signed: -4 is four times backwards. */
    class Shuttle : private juce::Timer
    {
    public:
        explicit Shuttle (te::TransportControl& t) : tc (t) {}
        ~Shuttle() override { stop(); }

        void start (double newSpeed)
        {
            if (std::abs (newSpeed) < 1.0e-6) { stop(); return; }
            if (tc.isPlaying()) tc.stop (false, false);
            speed = newSpeed;
            if (! isTimerRunning())
            {
                tc.setUserDragging (true);
                last = juce::Time::getMillisecondCounterHiRes();
                startTimer (30);
            }
        }
        void stop()
        {
            const bool was = isTimerRunning();
            stopTimer();
            speed = 0.0;
            if (was || tc.isUserDragging()) tc.setUserDragging (false);
        }
        double getSpeed() const { return speed; }
        bool isRunning() const  { return isTimerRunning(); }

        /** For tests: moves the position as one timer tick would after `seconds`. */
        void tick (double seconds) { advance (seconds); }

    private:
        te::TransportControl& tc;
        double speed = 0.0, last = 0.0;

        void advance (double seconds)
        {
            auto t = tc.getPosition() + te::TimeDuration::fromSeconds (speed * seconds);
            if (t < te::TimePosition()) { t = te::TimePosition(); tc.setPosition (t); stop(); return; }   // the start: stop there
            tc.setPosition (t);
        }
        void timerCallback() override
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            advance (juce::jlimit (0.0, 0.2, (now - last) / 1000.0));
            last = now;
        }
    };

    /** A wheel's scrub: each step goes on by 1/25 s and is heard, and it lets go a quarter of a second after the last. */
    class Wheel : private juce::Timer
    {
    public:
        explicit Wheel (te::TransportControl& t) : tc (t), scrubber (t) {}
        ~Wheel() override { stop(); }

        /** The time it comes to. */
        te::TimePosition by (int steps)
        {
            if (! scrubber.isActive()) at = tc.getPosition();
            at = std::max (te::TimePosition(), at + te::TimeDuration::fromSeconds (steps / 25.0));
            scrubber.at (at);
            startTimer (250);
            return at;
        }
        void stop() { stopTimer(); scrubber.end(); }
        bool isActive() const { return scrubber.isActive(); }

    private:
        te::TransportControl& tc;
        Scrubber scrubber;
        te::TimePosition at;

        void timerCallback() override { stop(); }
    };

    /** Pro Tools' Back and Play: back by `seconds` from the insert point, then play. */
    inline void backAndPlay (te::TransportControl& tc, te::TimePosition from, double seconds)
    {
        if (tc.isUserDragging()) tc.setUserDragging (false);
        if (tc.isPlaying()) tc.stop (false, false);
        tc.setPosition (std::max (te::TimePosition(), from - te::TimeDuration::fromSeconds (seconds)));
        tc.play (false);
    }
}

#pragma once

#include <JuceHeader.h>
#include <deque>

/*  Chase: the session's transport follows incoming timecode (MTC or LTC).

    Readings (where the timecode was, and when) come from the readers. Position and speed are
    estimated by a line through the recent readings, so jitter in arrival times averages out.
    When the timecode moves, the transport is cued a little ahead and started as the timecode
    reaches it; once playing, it is trimmed once and then relocated only if it drifts more than a
    threshold (a frame by default), since a relocation is audible. Through a dropout the transport
    keeps going (freewheel); when the timecode stops, it stops and parks where the timecode stopped.

    The delays between telling the transport to start or jump and it doing so are learned from the
    errors measured after each, so the next start or jump lands closer.

    All times are seconds: 'tc' on the timecode clock (0 = 00:00:00:00), 'at'/'now' on any
    monotonic clock shared by the readings and update(). */

namespace tonkori::sync
{
    class Chase
    {
    public:
        struct Transport
        {
            virtual ~Transport() = default;
            virtual double position() = 0;          // session seconds being heard now
            virtual bool isPlaying() = 0;
            virtual void play() = 0;
            virtual void stop() = 0;
            virtual void locate (double sessionSeconds) = 0;
        };

        struct Settings
        {
            double startSeconds = 0;        // the session's start timecode, on the timecode clock
            double offsetSeconds = 0;       // added to the incoming timecode
            double frameSeconds = 0.04;     // a frame of the incoming timecode
            double relockFrames = 1.0;      // relocate when playing drifts further than this
            double trimFrames = 0.1;        // the one correction after starting
            double freewheelSeconds = 0.5;  // keep playing through a dropout this long
            double prerollSeconds = 0.3;    // cue this far ahead of the timecode
        };

        enum class State { off, parked, cueing, locked, freewheel };

        Settings settings;
        State state = State::parked;
        double incoming = 0;                // the latest incoming timecode (timecode clock)
        bool incomingRunning = false;
        double error = 0;                   // transport minus timecode, smoothed, while locked
        int relocks = 0;                    // relocations while playing (not counting the trim)

        void reset()
        {
            recent.clear();
            lastAt = -1.0e9;
            parked = false;
            state = State::parked;
            errN = 0;
        }

        /** A reading from MTC or LTC. Running readings move forward; parked ones are a position
            (an MTC full frame, an MMC locate). */
        void reading (double tc, double at, bool running)
        {
            if (! running)
            {
                recent.clear();
                parkedTc = tc;
                parked = true;
                incoming = tc;
                incomingRunning = false;
                return;
            }
            if (! recent.empty() && (at < recent.back().at - 0.01 || std::abs (tc - predictAt (at)) > 0.5))
                recent.clear();                     // a jump, or the clock went back
            recent.push_back ({ tc, at });
            while (recent.size() > 48 || (recent.size() > 3 && at - recent.front().at > 0.5)) recent.pop_front();
            lastAt = at;
            parked = false;
        }

        /** Called regularly (every 10 ms or so) on the thread that owns the transport. */
        void update (Transport& t, double now)
        {
            double tc = 0, speed = 0;
            const bool fresh = now - lastAt < settings.freewheelSeconds;
            const bool moving = fresh && estimate (now, tc, speed) && speed > 0.9 && speed < 1.1;
            incomingRunning = moving;
            if (moving) incoming = tc;
            const double target = tc - settings.startSeconds + settings.offsetSeconds;

            if (! moving)
            {
                if (t.isPlaying() && state != State::parked) t.stop();
                if (state == State::cueing && ! t.isPlaying()) state = State::parked;
                if (parked && ! t.isPlaying())
                {
                    t.locate (juce::jmax (0.0, parkedTc - settings.startSeconds + settings.offsetSeconds));
                    parked = false;
                }
                if (! t.isPlaying()) state = State::parked;
                return;
            }

            if (! t.isPlaying())
            {
                if (state != State::cueing || target > cueTarget + settings.prerollSeconds)
                {
                    cueTarget = juce::jmax (0.0, target + settings.prerollSeconds);
                    t.locate (cueTarget);
                    state = State::cueing;
                }
                else if (target + playLead >= cueTarget)
                {
                    t.play();
                    state = State::locked;
                    settleUntil = now + settle;
                    errN = 0;
                    trims = 0;
                    pending = Pending::play;
                }
                return;
            }

            if (state == State::cueing || state == State::parked) { state = State::locked; settleUntil = now + settle; errN = 0; trims = 0; }
            state = now - lastAt > 4.0 * settings.frameSeconds ? State::freewheel : State::locked;
            if (now < settleUntil) return;

            const double e = t.position() - target;
            errAvg = errN == 0 ? e : errAvg + (e - errAvg) * 0.25;
            ++errN;
            error = errAvg;
            if (errN < 4) return;

            // learn how far the last start or jump landed from where it was meant to
            if (pending != Pending::none)
            {
                if (pending == Pending::play) playLead = juce::jlimit (-0.1, 0.25, playLead - errAvg);
                else locateLead = juce::jlimit (-0.1, 0.25, locateLead - errAvg);
                pending = Pending::none;
            }

            // After starting, up to four trims bring it close (each also teaches the jump's delay);
            // after that it moves only when it drifts past the relock threshold.
            const bool trimming = trims < maxTrims;
            const double limit = (trimming ? settings.trimFrames : settings.relockFrames) * settings.frameSeconds;
            if (std::abs (errAvg) > juce::jmax (0.002, limit))
            {
                t.locate (juce::jmax (0.0, target + locateLead));
                if (trimming) ++trims; else ++relocks;
                pending = Pending::locate;
                settleUntil = now + settle;
                errN = 0;
            }
            else trims = maxTrims;
        }

        /** The learned delays (for the status display and the tests). */
        double playDelay() const { return playLead; }
        double locateDelay() const { return locateLead; }

    private:
        struct Obs { double tc, at; };
        std::deque<Obs> recent;
        double lastAt = -1.0e9, parkedTc = 0, cueTarget = 0, settleUntil = 0, errAvg = 0;
        double playLead = 0.0, locateLead = 0.0;
        int errN = 0;
        bool parked = false;
        int trims = 0;
        static constexpr int maxTrims = 4;
        enum class Pending { none, play, locate } pending = Pending::none;
        static constexpr double settle = 0.15;

        double predictAt (double at) const
        {
            double tc = 0, speed = 0;
            return estimate (at, tc, speed) ? tc : recent.back().tc + (at - recent.back().at);
        }

        /** Where the timecode is at 'now', and its speed: a least-squares line through the recent readings. */
        bool estimate (double now, double& tc, double& speed) const
        {
            if (recent.size() < 2) return false;
            const double a0 = recent.front().at, t0 = recent.front().tc;
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (auto& o : recent)
            {
                const double x = o.at - a0, y = o.tc - t0;
                sx += x; sy += y; sxx += x * x; sxy += x * y;
            }
            const double n = (double) recent.size(), d = n * sxx - sx * sx;
            if (d <= 1.0e-12) return false;
            speed = (n * sxy - sx * sy) / d;
            const double icpt = (sy - speed * sx) / n;
            tc = t0 + icpt + speed * (now - a0);
            return true;
        }
    };
}

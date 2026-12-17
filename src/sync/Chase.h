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
        int fineTrims = 0;                  // later corrections of an offset that stood still (see update)

        void reset()
        {
            recent.clear();
            lastAt = -1.0e9;
            parked = false;
            state = State::parked;
            errN = 0;
            steady.clear();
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
                    lastJump = Pending::play;
                    lastJumpAt = now;
                }
                return;
            }

            if (state == State::cueing || state == State::parked) { state = State::locked; settleUntil = now + settle; errN = 0; trims = 0; steady.clear(); }
            state = now - lastAt > 4.0 * settings.frameSeconds ? State::freewheel : State::locked;
            if (now < settleUntil) return;

            const double e = t.position() - target;
            steady.push_back ({ e, now });
            while (! steady.empty() && now - steady.front().at > steadyWindow) steady.pop_front();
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
                lastJump = Pending::locate;
                lastJumpAt = now;
                settleUntil = now + settle;
                errN = 0;
                steady.clear();
            }
            else
            {
                trims = maxTrims;
                // The trims after a start can be spent on readings that a hiccup spoiled (a late audio block, a stalled
                // machine), leaving it anywhere inside a frame, where the rule above would leave it for good. So an offset
                // that then stands still is corrected once more: more than a quarter of a frame out, for a second and a
                // half, and surely so: the median of the readings is out by more than four times its own uncertainty
                // (readings that jitter a great deal, as on a busy machine, still show a standing offset plainly; it is
                // their median that is out, not one of them). Not when it slides, beyond what the jitter explains: a clock
                // running fast or slow is left to the frame rule.
                double median = 0, sigma = 0, slide = 0;
                int n = 0;
                if (steadyOffset (now, median, sigma, slide, n))
                {
                    const double medianSe = 1.2533 * sigma / std::sqrt ((double) n);      // the median's standard error
                    const double slideSe = sigma * std::sqrt (4.0 / (double) n);          // of the difference of the two halves' means
                    fineCheck = { median, sigma, slide, n };
                    if (std::abs (median) > juce::jmax (0.003, 0.25 * settings.frameSeconds)
                        && std::abs (median) > 4.0 * medianSe
                        && sigma < settings.frameSeconds
                        && std::abs (slide) < juce::jmax (0.0015, 3.0 * slideSe))
                    {
                        // The last jump landed this far off: a second and a half of readings say so, surely. What it
                        // learnt of its own delay came from its first four readings after the settle, and an engine can
                        // report those differently from the second after (where it was sent, then where it is heard:
                        // Build 70, the build Mac held 22 to 30 ms off through four fine trims that each learnt nothing).
                        // So the jump's delay is learnt again from this median, and not once more from the first
                        // readings after this jump: when this is the first look since a jump, so the offset has stood
                        // since it landed (one that came later, a nudge, says nothing of the jump). After a start, or
                        // later, it is learnt as before
                        const bool fromMedian = lastJump == Pending::locate && now - lastJumpAt < 2.0 * steadyWindow + settle;
                        if (fromMedian) locateLead = juce::jlimit (-0.1, 0.25, locateLead - median);
                        t.locate (juce::jmax (0.0, target + locateLead));
                        ++fineTrims;
                        pending = fromMedian ? Pending::none : Pending::locate;
                        lastJump = Pending::locate;
                        lastJumpAt = now;
                        settleUntil = now + settle;
                        errN = 0;
                        steady.clear();
                    }
                }
            }
        }

        /** The last look at a standing offset (for the robot's report): the readings' median and spread (as a standard
            deviation), how far they slid, and how many there were. */
        struct FineCheck { double median = 0, sigma = 0, slide = 0; int n = 0; };
        FineCheck fineCheck;

        /** The learned delays (for the status display and the tests). */
        double playDelay() const { return playLead; }
        double locateDelay() const { return locateLead; }

    private:
        struct Obs { double tc, at; };
        std::deque<Obs> recent;
        struct Err { double e, at; };
        std::deque<Err> steady;                             // the error itself, unsmoothed, over the last second and a half
        static constexpr double steadyWindow = 1.5;

        /** The error over the window, once the window is full: its median, its spread as a standard deviation (from the
            middle three fifths of the readings, so a few wild ones do not count), how far it slid from the window's first
            half to its second, and how many readings there were. */
        bool steadyOffset (double now, double& median, double& sigma, double& slide, int& n) const
        {
            if (steady.size() < 20 || now - steady.front().at < steadyWindow * 0.95) return false;
            std::vector<double> v;
            v.reserve (steady.size());
            double a = 0, b = 0;
            const size_t half = steady.size() / 2;
            for (size_t i = 0; i < steady.size(); ++i) { v.push_back (steady[i].e); (i < half ? a : b) += steady[i].e; }
            std::sort (v.begin(), v.end());
            median = v[v.size() / 2];
            sigma = (v[v.size() * 4 / 5] - v[v.size() / 5]) / 1.683;          // the 20th to 80th percentile of a normal spread
            slide = b / (double) (steady.size() - half) - a / (double) half;
            n = (int) v.size();
            return true;
        }
        double lastAt = -1.0e9, parkedTc = 0, cueTarget = 0, settleUntil = 0, errAvg = 0;
        double playLead = 0.0, locateLead = 0.0;
        int errN = 0;
        bool parked = false;
        int trims = 0;
        static constexpr int maxTrims = 4;
        enum class Pending { none, play, locate } pending = Pending::none;
        Pending lastJump = Pending::none;                   // the transport's last start or jump, and when, for the fine trim
        double lastJumpAt = -1.0e9;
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

#pragma once

#include <JuceHeader.h>
#include <array>
#include "../util/NumberText.h"

/*  Clock watch: the audio interface's sample clock timed against the Mac's own clock.

    Every audio callback records (host time, samples so far); Core Audio stamps each buffer with
    the host time of its first sample, so the slope of samples against time is the rate the
    interface's clock really runs at. Against the nominal rate this shows:
      - a master at the wrong rate (the interface slaved to MADI or word clock running at
        44.1 kHz while it is set to 48 kHz): off by percent;
      - a master off speed (pull-up/down, varispeed, a drifting external clock): off by more
        than the 200 ppm two free-running crystals can differ by;
      - lost lock or dropouts: buffers arriving out of step with the samples they carry.
    The Mac's own crystal is part of the comparison: a few tens of ppm either way is normal. */

namespace tonkori::audio
{
    class ClockWatch : public juce::AudioIODeviceCallback
    {
    public:
        struct Status
        {
            enum class Kind { idle, measuring, ok, offSpeed, wrongRate, unstable };
            Kind kind = Kind::idle;
            double nominal = 0, measured = 0, ppm = 0, seconds = 0;
            int jumps = 0;               // in the last minute

            bool isProblem() const { return kind == Kind::offSpeed || kind == Kind::wrongRate || kind == Kind::unstable; }

            juce::String text() const
            {
                const auto hz = [] (double r) { return juce::String (r, r < 1000 ? 3 : 1) + " Hz"; };
                switch (kind)
                {
                    case Kind::idle:       return "No audio device running.";
                    case Kind::measuring:  return "Measuring the interface's clock (" + juce::String ((int) seconds) + " s of the 10 needed)...";
                    case Kind::ok:         return "Clock steady: " + hz (measured) + " (" + juce::String (ppm, 1) + " ppm against this Mac's clock; set to "
                                                  + juce::String (nominal / 1000.0, 1) + " kHz).";
                    case Kind::offSpeed:   return "Clock off speed: " + hz (measured) + ", " + tonkori::numbers::whole (ppm) + " ppm from " + juce::String (nominal / 1000.0, 1)
                                                  + " kHz. The interface follows an external clock that isn't at the right speed (pull-up/down, varispeed, or a drifting master).";
                    case Kind::wrongRate:  return "Wrong clock rate: the interface runs at about " + juce::String (measured / 1000.0, 2) + " kHz but is set to "
                                                  + juce::String (nominal / 1000.0, 1) + " kHz. Its clock master (MADI or word clock) is at another rate.";
                    case Kind::unstable:   return juce::String (jumps) + " interruption" + (jumps == 1 ? "" : "s") + " in the last minute: the interface lost lock "
                                                  "(check the clock source and the MADI or word clock cable) or the computer couldn't keep up. Rate "
                                                  + hz (measured) + ".";
                }
                return {};
            }
        };

        void audioDeviceAboutToStart (juce::AudioIODevice* d) override
        {
            nominal = d != nullptr ? d->getCurrentSampleRate() : 0.0;
            bufferSize = d != nullptr ? d->getCurrentBufferSizeSamples() : 512;
            total = 0;
            lastKept = 0;
            generation.fetch_add (1);
            count = 0;
        }

        void audioDeviceStopped() override { nominal = 0; }

        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outs, int numOuts, int n,
                                               const juce::AudioIODeviceCallbackContext& ctx) override
        {
            for (int c = 0; c < numOuts; ++c)
                if (outs[c] != nullptr) juce::FloatVectorOperations::clear (outs[c], n);
            const juce::uint64 ns = ctx.hostTimeNs != nullptr ? *ctx.hostTimeNs
                                                             : (juce::uint64) ((double) juce::Time::getHighResolutionTicks()
                                                                               / (double) juce::Time::getHighResolutionTicksPerSecond() * 1.0e9);
            feed (ns, n);
        }

        /** One callback's timing (the audio callback; tests call it directly). A point is kept
            every 10 ms at most, so the ring spans minutes at any buffer size. */
        void feed (juce::uint64 ns, int n)
        {
            if (count.load() == 0 || ns - lastKept >= 10000000ull)
            {
                const auto c = count.load();
                ring[c % ring.size()] = { ns, total };
                count.store (c + 1);
                lastKept = ns;
            }
            total += n;
        }
        void start (double rate, int buffer) { nominal = rate; bufferSize = buffer; total = 0; count = 0; lastKept = 0; generation.fetch_add (1); }

        /** Message thread: the clock over the last 30 s. */
        Status analyse() const
        {
            Status s;
            s.nominal = nominal;
            const auto c = count.load();
            if (nominal <= 0 || c < 2) return s;
            const size_t n = (size_t) std::min<juce::uint64> (c, (juce::uint64) ring.size() - 64);   // clear of the slot being written
            std::vector<Point> pts (n);
            for (size_t i = 0; i < n; ++i) pts[i] = ring[(c - n + i) % ring.size()];
            if (pts.back().samples < pts.front().samples) return s;      // a restart mid-copy

            const auto t0 = pts.back().ns;
            size_t first = 0;
            while (first + 2 < pts.size() && (double) (t0 - pts[first].ns) > 60.0e9) ++first;
            pts.erase (pts.begin(), pts.begin() + (long) first);

            // interruptions: buffers out of step with the samples they carry (the last minute)
            const double slack = juce::jmax (1.5 * (double) bufferSize / nominal, 0.004);
            for (size_t i = 1; i < pts.size(); ++i)
            {
                const double dt = (double) (pts[i].ns - pts[i - 1].ns) * 1.0e-9;
                const double ds = (double) (pts[i].samples - pts[i - 1].samples) / nominal;
                if (std::abs (dt - ds) > slack) ++s.jumps;
            }

            // the rate: the last 30 s
            first = 0;
            while (first + 2 < pts.size() && (double) (t0 - pts[first].ns) > 30.0e9) ++first;
            pts.erase (pts.begin(), pts.begin() + (long) first);
            s.seconds = (double) (pts.back().ns - pts.front().ns) * 1.0e-9;

            // least squares: samples = rate * t + b
            double st = 0, ss = 0, stt = 0, sts = 0;
            const double base = (double) pts.front().ns, sbase = (double) pts.front().samples;
            for (auto& p : pts)
            {
                const double t = ((double) p.ns - base) * 1.0e-9, x = (double) p.samples - sbase;
                st += t; ss += x; stt += t * t; sts += t * x;
            }
            const double m = (double) pts.size(), den = m * stt - st * st;
            if (s.seconds < 10.0 || den <= 0)
            {
                s.kind = Status::Kind::measuring;
                return s;
            }
            s.measured = (m * sts - st * ss) / den;
            s.ppm = (s.measured / nominal - 1.0) * 1.0e6;
            if (std::abs (s.ppm) >= 10000.0)    s.kind = Status::Kind::wrongRate;
            else if (s.jumps > 0)               s.kind = Status::Kind::unstable;
            else if (std::abs (s.ppm) > 200.0)  s.kind = Status::Kind::offSpeed;
            else                                s.kind = Status::Kind::ok;
            return s;
        }

    private:
        struct Point { juce::uint64 ns = 0; juce::int64 samples = 0; };
        std::array<Point, 16384> ring {};
        std::atomic<juce::uint64> count { 0 };
        std::atomic<int> generation { 0 };
        double nominal = 0;
        int bufferSize = 512;
        juce::int64 total = 0;
        juce::uint64 lastKept = 0;
    };
}

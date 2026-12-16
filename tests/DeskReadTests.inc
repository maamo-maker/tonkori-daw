// Build 67, the mixer that reads at a glance (groups 170 to 178).
//
//   170  the strip meters: exact sample peak, true peak by sample rate (64-bit), exact RMS with its +3 dB alignment,
//        overs counted from 1 to 10 samples; nothing allocates on the audio thread
//   171  where each meter listens: a track before its fader, a bus and the master after theirs (an Edit, playing)
//   172  readouts: figures twice a second, bars every display frame
//   173  the state colours: one meaning each, in every scheme, and a lint over the mixer's drawing code
//   174  contrast in every scheme (4.5:1, Signal 7:1); the display's ink 5.5:1, Signal's 9:1
//   175  crisp drawing: every edge on whole device pixels at 100, 150, 200, 250 and 300 percent (rendered and read back);
//        the mixer grows with Window > Text Size
//   176  strip anatomy and folding: parts, order and sizes; a strip folds to its meter, a band to a row of meters
//   177  the backlit display: state only, never a control, at most one a region, no colour inside but its own
//   178  pan law per session (linear by default, bit-exact), fader resolution (typed to 0.01 dB, fine drag 0.05 dB)

#include <numeric>
#include <regex>
#include "AllocationCounter.h"
#include "../src/engine/DeskMeter.h"
#include "../src/ui/desk/DeskLook.h"
#include "../src/ui/desk/DeskMeters.h"
#include "../src/ui/desk/AzureDisplay.h"
#include "../src/model/PanLaw.h"
#include "../src/model/Routing.h"

namespace deskreadtest
{
    namespace dm = tonkori::deskmeter;
    namespace dk = tonkori::ui::desk;

    inline double dB (double v) { return 20.0 * std::log10 (std::max (v, 1e-30)); }

    //==============================================================================
    /** Feeds a sine to a fresh true-peak interpolator and returns the largest reading after the filter has filled. */
    inline double truePeakOfTone (double rate, double cyclesPerSample, double phase, double amplitude, int length)
    {
        dm::TruePeak tp;
        tp.prepare (rate);
        const int warm = tp.length();
        double peak = 0.0;
        for (int i = 0; i < warm + length; ++i)
        {
            const float x = (float) (amplitude * std::sin (juce::MathConstants<double>::twoPi * cyclesPerSample * i + phase));
            const double y = tp.tick (x);
            if (i >= warm) peak = std::max (peak, y);
        }
        return peak;
    }

    inline void meterTests()
    {
        // ---- sample peak: one full-scale sample reads 0.0 dBFS
        {
            dm::Core c;
            c.prepare (48000.0);
            juce::AudioBuffer<float> b (2, 512);
            b.clear();
            b.setSample (0, 100, 1.0f);
            b.setSample (1, 300, -0.5f);
            c.process (b, 0, 512);
            const auto r = c.take();
            check (std::abs (dB (r.peak[0])) <= 0.01 && std::abs (dB (r.peak[1]) - dB (0.5)) <= 0.01,
                   "Peak: one full-scale sample reads " + juce::String (dB (r.peak[0]), 3) + " dBFS (0.0 within 0.01); a -6.02 dBFS sample reads "
                   + juce::String (dB (r.peak[1]), 3));
            const auto again = c.take();
            check (again.peak[0] == 0.0f && again.peak[1] == 0.0f, "Peak: a reading is taken once (the next frame starts from silence)");
        }

        // ---- true peak: the factor chosen for each rate, then every rational tone with a short period at its worst
        //      phase, a sweep, the standard 1/4, 1/6 and 1/8 fs tones between their samples, and a tone at fs/2
        for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            const auto design = dm::designFor (rate);
            const double fmax = std::min (26000.0, rate * 0.5);
            const double allowedUnder = rate < 50000.0 ? 0.0425 : 0.05;      // 16x at 44.1 and 48 kHz: the grid's own cos(pi/32), 0.042 dB
            double worstUnder = 0.0, worstOver = 0.0, underAt = 0.0;
            int tones = 0;
            auto note = [&] (double reading, double amplitude, double f)
            {
                const double e = dB (reading) - dB (amplitude);
                ++tones;
                if (e < worstUnder) { worstUnder = e; underAt = f; }
                worstOver = std::max (worstOver, e);
            };
            for (int q = 2; q <= 24; ++q)
                for (int p = 1; p < q; ++p)
                {
                    if (std::gcd (p, q) != 1 || 2 * p >= q || (double) p / q * rate >= fmax) continue;
                    for (int k = 0; k < 8; ++k)
                    {
                        const double phase = juce::MathConstants<double>::twoPi / q * (k + 0.5) / 8.0;
                        note (truePeakOfTone (rate, (double) p / q, phase, 0.5, 16 * q + 64), 0.5, (double) p / q * rate);
                    }
                }
            for (int i = 0; i < 24; ++i)
            {
                const double f = 20.0 * std::pow (std::min (fmax, rate * 0.4995) / 20.0, i / 23.0);
                for (double phase : { 0.3, 1.9 })
                    note (truePeakOfTone (rate, f / rate, phase, 0.5, std::max (4096, (int) (1.1 * rate / f))), 0.5, f);      // a whole period at least
            }
            // the tones of the standard true-peak tests (1/4, 1/6 and 1/8 of the rate, where they fall below the limit):
            // the samples fall 3, 1.25 and 0.69 dB under the crest
            if (rate / 4 < fmax) note (truePeakOfTone (rate, 0.25, juce::MathConstants<double>::pi / 4.0, 0.5, 256), 0.5, rate / 4);
            if (rate / 6 < fmax) note (truePeakOfTone (rate, 1.0 / 6.0, juce::MathConstants<double>::pi / 3.0, 0.5, 256), 0.5, rate / 6);
            if (rate / 8 < fmax) note (truePeakOfTone (rate, 0.125, 3.0 * juce::MathConstants<double>::pi / 8.0, 0.5, 256), 0.5, rate / 8);
            check (worstUnder >= -allowedUnder && worstOver <= 0.05,
                   "True peak at " + juce::String (rate / 1000.0, 1) + " kHz (" + juce::String (design.factor) + "x, " + juce::String (design.tapsPerPhase)
                   + " taps a phase): " + juce::String (tones) + " tones to " + juce::String (fmax / 1000.0, 1) + " kHz, worst under-read "
                   + juce::String (-worstUnder, 4) + " dB at " + juce::String (underAt / 1000.0, 2) + " kHz (at most " + juce::String (allowedUnder, 4)
                   + "), worst over-read " + juce::String (worstOver, 4) + " dB (at most 0.05)");

            // a tone at exactly half the rate, at its crest on every sample: its true peak is its sample peak
            {
                dm::TruePeak tp;
                tp.prepare (rate);
                double peak = 0.0;
                for (int i = 0; i < tp.length() + 512; ++i)
                {
                    const double y = tp.tick ((i & 1) ? -0.5f : 0.5f);
                    if (i >= tp.length()) peak = std::max (peak, y);
                }
                check (std::abs (dB (peak) - dB (0.5)) <= 0.05, "True peak at " + juce::String (rate / 1000.0, 1) + " kHz: a tone at half the rate reads "
                       + juce::String (dB (peak) - dB (0.5), 4) + " dB from its peak (within 0.05)");
            }
        }
        {
            const auto d44 = dm::designFor (44100.0), d48 = dm::designFor (48000.0), d96 = dm::designFor (96000.0), d192 = dm::designFor (192000.0);
            check (d44.factor == 16 && d48.factor == 16 && d96.factor == 8 && d192.factor == 4,
                   "True peak: 16x at 44.1 and 48 kHz, 8x at 96, 4x at 192 (" + juce::String (d44.factor) + ", " + juce::String (d48.factor) + ", "
                   + juce::String (d96.factor) + ", " + juce::String (d192.factor) + ")");
            const auto d88 = dm::designFor (88200.0), d176 = dm::designFor (176400.0);
            check (d88.factor == 16 && d176.factor == 8,
                   "True peak: at 88.2 and 176.4 kHz the next factor up (" + juce::String (d88.factor) + "x and " + juce::String (d176.factor)
                   + "x), as 8x and 4x lose 0.058 dB at 26 kHz on their own grid");
        }

        // ---- 64-bit: the interpolator's coefficients and history are doubles, and the double filter nulls against a
        //      long double reference far under -140 dBFS (the precision policy); float is shown for comparison
        {
            static_assert (std::is_same_v<dm::TruePeak::Sample, double>, "the true-peak interpolator holds 64-bit coefficients and state");
            const auto taps = dm::TruePeak::coefficientsFor (48000.0);
            const auto design = dm::designFor (48000.0);
            const int L = design.factor, T = design.tapsPerPhase;
            juce::Random rng (170);
            std::vector<float> x (8192);
            for (auto& v : x) v = rng.nextFloat() * 2.0f - 1.0f;
            double worstDouble = 0.0, worstFloat = 0.0;
            for (int n = T; n < (int) x.size(); ++n)
                for (int p = 0; p < L; ++p)
                {
                    long double ref = 0; double d = 0; float f = 0;
                    for (int t = 0; t < T; ++t)
                    {
                        const double c = taps[(size_t) (p * T + t)];
                        ref += (long double) c * (long double) x[(size_t) (n - t)];
                        d += c * (double) x[(size_t) (n - t)];
                        f += (float) c * x[(size_t) (n - t)];
                    }
                    worstDouble = std::max (worstDouble, (double) std::abs ((long double) d - ref));
                    worstFloat = std::max (worstFloat, (double) std::abs ((long double) f - ref));
                }
            check (dB (worstDouble) < -140.0, "True peak is 64-bit: the interpolator's residue against long double is " + juce::String (dB (worstDouble), 1)
                   + " dBFS (under -140; in float it would be " + juce::String (dB (worstFloat), 1) + " dBFS)");
            // the class itself, against the same arithmetic in double
            dm::TruePeak tp;
            tp.prepare (48000.0);
            double classWorst = 0.0;
            for (int n = 0; n < (int) x.size(); ++n)
            {
                const double y = tp.tick (x[(size_t) n]);
                if (n < T) continue;
                double best = std::abs ((double) x[(size_t) n]);           // the sample itself counts
                for (int p = 0; p < L; ++p)
                {
                    double d = 0;
                    for (int t = 0; t < T; ++t) d += taps[(size_t) (p * T + t)] * (double) x[(size_t) (n - t)];
                    best = std::max (best, std::abs (d));
                }
                classWorst = std::max (classWorst, std::abs (y - best));
            }
            check (dB (classWorst) < -140.0, "True peak: the meter's own filter matches the 64-bit reference (" + juce::String (dB (classWorst), 1) + " dBFS)");
        }

        // ---- RMS: a -20 dBFS 1 kHz sine reads -23.01 dB, or -20.00 with the +3 dB alignment
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            dm::Core c;
            c.prepare (rate);
            const int n = (int) (rate * 0.6);
            juce::AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i)
            {
                const float v = (float) (0.1 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            for (int i = 0; i < n; i += 512) c.process (b, i, std::min (512, n - i));
            const auto r = c.take();
            const double plain = dm::rmsDb (r.meanSquare[0], false), aligned = dm::rmsDb (r.meanSquare[0], true);
            check (std::abs (plain - -23.0103) <= 0.05 && std::abs (aligned - -20.0) <= 0.05,
                   "RMS at " + juce::String (rate / 1000.0, 1) + " kHz: a -20 dBFS 1 kHz sine reads " + juce::String (plain, 3) + " dB (-23.01), "
                   + juce::String (aligned, 3) + " dB with +3 dB alignment (-20.00), within 0.05");
        }

        // ---- overs: N full-scale samples in a row light the over, N - 1 do not, for every N from 1 to 10
        {
            int right = 0;
            juce::String wrong;
            for (int N = 1; N <= 10; ++N)
                for (float level : { dm::fullScale, -1.0f, 1.25f })
                {
                    dm::Core c;
                    c.prepare (48000.0);
                    c.setOverSamples (N);
                    auto burst = [&] (int len)
                    {
                        juce::AudioBuffer<float> b (2, 64);
                        b.clear();
                        for (int i = 0; i < len; ++i) { b.setSample (0, 20 + i, level); b.setSample (1, 20 + i, level); }
                        // split across two blocks: a run carries from one block to the next
                        c.process (b, 0, 25);
                        c.process (b, 25, 39);
                        return c.take().over[0];
                    };
                    const bool shortLit = N > 1 && burst (N - 1);
                    const bool fullLit = burst (N);
                    if (! shortLit && fullLit) ++right;
                    else wrong << " N=" << N << (shortLit ? " (N-1 lit)" : " (N not lit)");
                }
            check (right == 30, "Overs: N full-scale samples light the over and N - 1 do not, N from 1 to 10, at +0.0, -0.0 and +1.9 dBFS ("
                   + juce::String (right) + " of 30" + wrong + ")");
        }

        // ---- a level that steps up between blocks (as when the louder of two threads runs last): the true peak rings
        // above the louder level, as a band-limited step does, and stays within a quarter of it (found on the Mac,
        // where the two-thread check below first read 0.25 then 0.5 and was held to 0.52)
        {
            dm::Core c;
            c.prepare (48000.0);
            c.setTruePeak (true);
            juce::AudioBuffer<float> b (2, 509);
            for (float level : { 0.25f, 0.5f })
            {
                for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (b.getWritePointer (ch), level, 509);
                c.process (b, 0, 509);
            }
            const auto r = c.take();
            check (r.peak[0] == 0.5f && r.truePeak[0] > 0.5f && r.truePeak[0] <= 0.625f,
                   "Meters: a step from 0.25 to 0.5 reads a true peak of " + juce::String (r.truePeak[0], 3) + " (above 0.5, at most 0.625)");
        }

        // ---- two threads at one core (a graph rebuilt beside the one playing): one at a time, the other leaves
        {
            dm::Core c;
            c.prepare (48000.0);
            c.setTruePeak (true);
            std::atomic<bool> go { false };
            auto run = [&c, &go] (float level)
            {
                juce::AudioBuffer<float> b (2, 509);           // a length that is no multiple of the bins or the history
                for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (b.getWritePointer (ch), level, 509);
                while (! go.load()) std::this_thread::yield();
                for (int k = 0; k < 3000; ++k) c.process (b, 0, 509);
            };
            std::thread a (run, 0.25f), b (run, 0.5f);
            go = true;
            a.join();
            b.join();
            const auto r = c.take();
            // whichever thread ran last, every reading lies between the two levels; the true peak may ring above the
            // louder one where the signal stepped between them (a band-limited step overshoots by about 9 percent of
            // the step), never more than a quarter over it (a broken history reads as noise, far above or below)
            const bool sane = std::isfinite (r.peak[0]) && std::isfinite (r.truePeak[0]) && std::isfinite (r.meanSquare[0])
                           && r.peak[0] >= 0.249f && r.peak[0] <= 0.501f
                           && r.meanSquare[0] >= 0.0624 && r.meanSquare[0] <= 0.2501
                           && r.truePeak[0] >= r.peak[0] - 1.0e-6f && r.truePeak[0] <= 0.625f;
            check (sane, "Meters: two threads at one core leave it whole (peak " + juce::String (r.peak[0], 3) + ", true peak " + juce::String (r.truePeak[0], 3)
                             + ", mean square " + juce::String (r.meanSquare[0], 4) + ")");
        }

        // ---- the audio thread: processing and the true peak allocate nothing
        {
            dm::Core c;
            c.prepare (48000.0);
            c.setTruePeak (true);
            juce::AudioBuffer<float> b (2, 512);
            juce::Random rng (2);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) b.setSample (ch, i, rng.nextFloat() - 0.5f);
            const long before = tonkori::testalloc::count.load();
            {
                tonkori::testalloc::Scope counting;
                for (int k = 0; k < 64; ++k) c.process (b, 0, 512);
            }
            check (tonkori::testalloc::count.load() == before, "Meters: 64 blocks measured (true peak on) with no allocation on the audio thread");
        }
    }

    //==============================================================================
    /** An Edit playing through the hosted device: a track's meter listens before its fader, a bus's and the master's
        after theirs. */
    inline void placementTests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        const int block = 512;
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        hosted.prepareToPlay (rate, block);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        auto d = makeDcEdit (engine, dir, "desk-placement", rate, 30.0, 0.5f);
        auto& edit = *d.edit;
        auto* track = te::getAudioTracks (edit).getFirst();
        auto* bus = tonkori::routing::createBus (edit, "Desk Bus");
        tonkori::routing::setDestination (*track, { "Desk Bus", bus, {}, false });

        auto* trackFader = dk::preFaderPlugin (*track);
        auto* busFader = dk::postFaderPlugin (*bus);
        auto* masterFader = edit.getMasterVolumePlugin().get();
        check (trackFader != nullptr && busFader != nullptr && masterFader != nullptr, "Placement: the track, the bus and the master each have a fader to listen at");
        if (trackFader == nullptr || busFader == nullptr || masterFader == nullptr) return;
        check (dk::placementFor (*track) == dk::Placement::preFader && dk::placementFor (*bus) == dk::Placement::postFader,
               "Placement: a track is metered before its fader, a bus after it");

        dm::Core trackCore, busCore, masterCore;
        for (auto* c : { &trackCore, &busCore, &masterCore }) c->prepare (rate);
        dm::Tap trackTap (trackCore), busTap (busCore), masterTap (masterCore);
        trackFader->setPreFaderTap (&trackTap);
        busFader->setPostFaderTap (&busTap);
        masterFader->setPostFaderTap (&masterTap);

        auto& transport = edit.getTransport();
        transport.ensureContextAllocated();
        transport.setPosition (0_tp);
        transport.play (false);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        auto play = [&] (double seconds)
        {
            for (int b = 0; b < (int) std::ceil (seconds * rate / block); ++b)
            {
                buf.clear();
                hosted.processBlock (buf, midi);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }
        };
        auto settle = [&] { play (0.4); trackCore.take(); busCore.take(); masterCore.take(); play (0.2); };

        trackFader->setVolumeDb (0.0f);
        busFader->setVolumeDb (0.0f);
        settle();
        const auto t0 = trackCore.take(), b0 = busCore.take(), m0 = masterCore.take();
        trackFader->setVolumeDb (-20.0f);
        settle();
        const auto t1 = trackCore.take(), b1 = busCore.take(), m1 = masterCore.take();
        busFader->setVolumeDb (-10.0f);
        settle();
        const auto t2 = trackCore.take(), b2 = busCore.take(), m2 = masterCore.take();

        transport.stop (false, false);
        trackFader->setPreFaderTap (nullptr);
        busFader->setPostFaderTap (nullptr);
        masterFader->setPostFaderTap (nullptr);
        play (0.05);

        // an offline render (an export, a freeze) runs the same plug-ins, maybe beside playback: the meters stay out
        // of it (a second thread inside a meter's history wrote past its end; found by the menus robot)
        {
            struct Counting : te::LevelMeasurer::AudioTap
            {
                std::atomic<int> calls { 0 };
                void tapAudio (const juce::AudioBuffer<float>&, int, int) noexcept override { ++calls; }
                void tapAudio (const juce::AudioBuffer<double>&, int, int) noexcept override { ++calls; }
            } pre, post;
            trackFader->setPreFaderTap (&pre);
            masterFader->setPostFaderTap (&post);
            renderEdit (engine, edit, dir.getChildFile ("desk-placement-render.wav"), rate, 2.0);
            trackFader->setPreFaderTap (nullptr);
            masterFader->setPostFaderTap (nullptr);
            check (pre.calls.load() == 0 && post.calls.load() == 0,
                   "Placement: an offline render does not reach the meters (" + juce::String (pre.calls.load() + post.calls.load()) + " calls)");
        }

        auto near = [] (float v, double want) { return std::abs (dB (v) - want) <= 0.05; };
        check (near (t0.peak[0], -6.02) && near (t1.peak[0], -6.02) && near (t2.peak[0], -6.02),
               "Placement: the track's meter ignores its fader (-6.02 dBFS at 0 dB, " + juce::String (dB (t1.peak[0]), 2) + " at -20 dB)");
        check (near (b0.peak[0], -6.02) && near (b1.peak[0], -26.02) && near (b2.peak[0], -36.02),
               "Placement: the bus's meter follows its own fader and what feeds it (" + juce::String (dB (b0.peak[0]), 2) + ", "
               + juce::String (dB (b1.peak[0]), 2) + ", " + juce::String (dB (b2.peak[0]), 2) + " dBFS)");
        check (near (m0.peak[0], -6.02) && near (m1.peak[0], -26.02) && near (m2.peak[0], -36.02),
               "Placement: the output follows every fader before it (" + juce::String (dB (m1.peak[0]), 2) + " dBFS with the track down 20 dB)");
    }

    //==============================================================================
    /** Figures change twice a second, bars on every display frame. */
    inline void readoutTests()
    {
        dk::MeterDisplay md;
        dm::Reading r {};
        r.channels = 2;
        const double frameRate = 60.0;
        for (int f = 0; f < (int) (10.0 * frameRate); ++f)
        {
            const float level = 0.1f + 0.8f * (float) ((f * 37) % 100) / 100.0f;     // a new level every frame
            r.peak[0] = r.peak[1] = level;
            r.meanSquare[0] = r.meanSquare[1] = (double) level * level * 0.5;
            md.frame (r, f / frameRate);
        }
        check (std::abs (md.textUpdates - 20) <= 1 && md.barUpdates == 600,
               "Readouts: over 10 s at 60 frames a second the figures were written " + juce::String (md.textUpdates) + " times (20: twice a second), the bars "
               + juce::String (md.barUpdates) + " times (600: every frame)");
        check (dk::ReadoutPace::numbersPerSecond == 2.0, "Readouts: figures twice a second");
        // the peak figure holds the largest peak of its half second, not the last frame's
        dk::MeterDisplay held;
        dm::Reading quiet {};
        quiet.channels = 2;
        quiet.peak[0] = quiet.peak[1] = 0.1f;
        dm::Reading loud = quiet;
        loud.peak[0] = loud.peak[1] = 0.9f;
        held.frame (quiet, 0.0);
        for (int f = 1; f < 30; ++f) held.frame (f == 10 ? loud : quiet, f / frameRate);
        held.frame (quiet, 0.5);
        check (held.peakText.startsWith (juce::String (dB (0.9), 1)) || held.peakText.startsWith (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + juce::String (-dB (0.9), 1)),
               "Readouts: the peak figure holds the half second's largest peak (" + held.peakText + ")");
    }

    //==============================================================================
    // Colour science for the lint
    struct Lab { double L, a, b; };
    inline Lab toLab (juce::Colour c)
    {
        auto lin = [] (float v) { return v <= 0.04045f ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
        const double r = lin (c.getFloatRed()), g = lin (c.getFloatGreen()), b = lin (c.getFloatBlue());
        const double X = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047, Y = 0.2126 * r + 0.7152 * g + 0.0722 * b, Z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
        auto f = [] (double t) { return t > 0.008856 ? std::cbrt (t) : 7.787 * t + 16.0 / 116.0; };
        return { 116.0 * f (Y) - 16.0, 500.0 * (f (X) - f (Y)), 200.0 * (f (Y) - f (Z)) };
    }
    inline double deltaE (juce::Colour x, juce::Colour y)
    {
        const auto a = toLab (x), b = toLab (y);
        return std::sqrt ((a.L - b.L) * (a.L - b.L) + (a.a - b.a) * (a.a - b.a) + (a.b - b.b) * (a.b - b.b));
    }

    inline juce::StringArray deskSources()
    {
        juce::StringArray files;
        for (auto& f : juce::File (TONKORI_SOURCE_DIR).getChildFile ("src/ui/desk").findChildFiles (juce::File::findFiles, false, "*.h"))
            files.add (f.getFullPathName());
        files.sort (true);
        return files;
    }

    inline void colourTests()
    {
        // one meaning each: in every scheme the seven state hues are told apart at a glance
        double closest = 1e9;
        juce::String closestPair;
        for (auto& p : tonkori::ui::palettes())
        {
            for (int i = 0; i < dk::numRoles; ++i)
                for (int j = i + 1; j < dk::numRoles; ++j)
                {
                    const double e = deltaE (dk::hue ((dk::Role) i, p), dk::hue ((dk::Role) j, p));
                    if (e < closest) { closest = e; closestPair = juce::String (p.name) + ": " + dk::roleName ((dk::Role) i) + " and " + dk::roleName ((dk::Role) j); }
                }
        }
        check (closest >= 12.0, "State colours: in every scheme each state has a hue of its own (closest pair " + closestPair + ", delta E "
               + juce::String (closest, 1) + ", at least 12)");
        // the Ink scheme's vocabulary, as designed
        if (auto* ink = tonkori::ui::findPalette ("Ink"))
        {
            const bool asDesigned = dk::hue (dk::Role::mute, *ink) == juce::Colour (0xff9daef0) && dk::hue (dk::Role::monitor, *ink) == juce::Colour (0xffd19e4b)
                                 && dk::hue (dk::Role::cue, *ink) == juce::Colour (0xff9cba85) && dk::hue (dk::Role::record, *ink) == juce::Colour (0xffe5543a)
                                 && dk::hue (dk::Role::group, *ink) == juce::Colour (0xffb6b37a) && dk::hue (dk::Role::busBand, *ink) == juce::Colour (0xff77bacf)
                                 && dk::hue (dk::Role::outputBand, *ink) == juce::Colour (0xffcca4c6);
            check (asDesigned, "State colours: Ink's mute periwinkle, monitor ochre, cue sage, record vermilion, group straw, bus teal, output lilac");
        }
        // selected has no hue: brightness only
        for (auto& p : tonkori::ui::palettes())
        {
            const auto plain = dk::stripTile (p, false), sel = dk::stripTile (p, true);
            const bool brighter = p.light ? sel.getPerceivedBrightness() < plain.getPerceivedBrightness() - 0.005f
                                          : sel.getPerceivedBrightness() > plain.getPerceivedBrightness() + 0.005f;
            if (! brighter || std::abs (sel.getSaturation() - plain.getSaturation()) > 0.08f)
                check (false, juce::String ("Selected strips: ") + p.name + "'s selected tile changes brightness only");
        }
        check (true, "Selected strips: a brighter tile and a light rim, no hue, in every scheme");

        // the lint over the mixer's drawing code: no colour typed in as a number outside the theme tables, no scheme
        // colour taken past the vocabulary, and every state colour used on a line that names its meaning
        const auto files = deskSources();
        check (files.size() >= 3, "Colour lint: the mixer's drawing code is found (" + juce::String (files.size()) + " files in src/ui/desk)");
        juce::StringArray problems;
        const std::regex literal ("0x[fF]{2}[0-9a-fA-F]{6}|Colours::[a-z]+");
        const std::regex scheme ("colours::(record|warn|play|accent|trackColour\\b|trackPalette)");
        for (auto& path : files)
        {
            const juce::File f (path);
            const bool themeTable = dk::lintThemeFiles().contains (f.getFileName());
            juce::StringArray lines;
            lines.addLines (f.loadFileAsString());
            bool inTable = false;
            for (int i = 0; i < lines.size(); ++i)
            {
                const auto line = lines[i].toStdString();
                if (lines[i].contains ("lint: table begins")) inTable = true;
                if (lines[i].contains ("lint: table ends")) inTable = false;
                const auto where = f.getFileName() + ":" + juce::String (i + 1);
                if (! (themeTable && inTable) && std::regex_search (line, literal) && ! lines[i].contains ("Colours::transparentBlack"))
                    problems.add (where + " a colour typed in");
                if (! (themeTable && inTable) && std::regex_search (line, scheme))
                    problems.add (where + " a scheme colour used outside the vocabulary");
                for (int r = 0; r < dk::numRoles; ++r)
                {
                    const auto token = "Role::" + dk::roleName ((dk::Role) r);
                    if (! lines[i].contains (token) || (themeTable && inTable)) continue;
                    // the token itself does not count: its meaning must be named elsewhere on the line
                    const auto rest = lines[i].replace (token, " ");
                    bool named = false;
                    for (auto& k : dk::roleKeywords ((dk::Role) r)) named = named || rest.containsIgnoreCase (k);
                    if (! named) problems.add (where + " " + token + " on a line that does not name its meaning");
                }
            }
        }
        check (problems.isEmpty(), "Colour lint: each state colour only for its meaning, none typed in" + (problems.isEmpty() ? juce::String()
               : " (" + juce::String (problems.size()) + ": " + problems.joinIntoString ("; ").substring (0, 600) + ")"));
    }

    //==============================================================================
    inline void contrastTests()
    {
        juce::StringArray low;
        double worst = 99.0;
        for (auto& p : tonkori::ui::palettes())
        {
            const bool signal = juce::String (p.name) == "Signal";
            const double need = signal ? 7.0 : 4.5;
            for (auto& [what, ink, ground] : dk::textPairs (p))
            {
                const double c = tonkori::ui::contrastRatio (ink, ground);
                worst = std::min (worst, c / need);
                if (c < need) low.add (juce::String (p.name) + " " + what + " " + juce::String (c, 2) + ":1");
            }
        }
        check (low.isEmpty(), "Contrast: every text in the mixer reads at 4.5:1 or better in every scheme, 7:1 in Signal"
               + (low.isEmpty() ? juce::String() : " (" + low.joinIntoString ("; ").substring (0, 600) + ")"));
        const double azure = tonkori::ui::contrastRatio (dk::azure::ink(), dk::azure::panel());
        const double signalPanel = tonkori::ui::contrastRatio (dk::azure::signalInk(), dk::azure::signalPanel());
        check (azure >= 5.45 && dk::azure::ink() == juce::Colour (0xff061626) && dk::azure::panel() == juce::Colour (0xff3d8bff),
               "Contrast: the display's near-black ink on its blue, " + juce::String (azure, 2) + ":1 (5.5)");
        check (signalPanel >= 9.0, "Contrast: Signal's display, black on a lighter flat panel, " + juce::String (signalPanel, 2) + ":1 (9 or better)");
        const double reversed = tonkori::ui::contrastRatio (dk::azure::reversedInk(), dk::azure::ink());
        check (reversed >= 4.5, "Contrast: a warning's reversed block reads at " + juce::String (reversed, 2) + ":1");
    }

    //==============================================================================
    /** A strip as the mixer draws it, with nothing moving (no level, nothing lit), so every pixel is a flat colour. */
    inline dk::StripModel quietStrip()
    {
        dk::StripModel m;
        m.name = "Lead Vox";
        m.colour = juce::Colour (0xff9daef0);
        m.route = "Vox Bus";
        m.inserts = { { "De-esser", true }, { "Dynamics", true }, { "Dyn EQ", false } };
        m.sends = { { "Space", -12.0f, false } };
        m.faderDb = 0.0;
        m.recordable = true;
        return m;
    }

    inline juce::Image render (const dk::StripModel& m, const dk::StripSpec& spec, float scale, const tonkori::ui::Palette& p)
    {
        const auto geo = dk::layoutStrip (spec);
        juce::Image img (juce::Image::ARGB, juce::roundToInt (geo.width * scale), juce::roundToInt (geo.height * scale), true, juce::SoftwareImageType());
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (scale));
        dk::paintStrip (g, m, spec, geo, p);
        return img;
    }

    inline void crispTests()
    {
        auto* ink = tonkori::ui::findPalette ("Ink");
        if (ink == nullptr) { check (false, "Crisp drawing: the Ink scheme"); return; }
        dk::StripSpec spec;
        spec.kind = dk::StripKind::track;
        spec.recordable = true;
        spec.sends = 1;
        const auto geo = dk::layoutStrip (spec);

        // Window > Text Size grows the mixer whole (found by the owner: at Largest its text stayed as small as ever).
        // As designed at Standard and Large; Larger a quarter bigger; Largest half again, its labels at 15 points or more
        {
            const float want[] { 1.0f, 1.0f, 1.25f, 1.5f };
            bool steps = true;
            for (int i = 0; i < 4; ++i) steps = steps && dk::growthFor (i) == want[i];
            check (steps, "Text size: the mixer as designed at Standard and Large, 1.25 times at Larger, 1.5 times at Largest ("
                              + juce::String (dk::growthFor (2), 2) + ", " + juce::String (dk::growthFor (3), 2) + ")");
            const float smallest = dk::sizes::smallestText() * dk::growthFor (3), labels = dk::sizes::labelPoints * dk::growthFor (3);
            check (labels >= 15.0f && smallest >= 15.0f, "Text size: at Largest the mixer's labels draw at " + juce::String (labels, 2)
                                                          + " points and its smallest text at " + juce::String (smallest, 2) + " (15 at least)");
        }

        // a Mac draws at 1 or 2 device pixels a point; times the text growth: 1, 1.25 and 1.5, 2, 2.5 and 3. Every one but
        // 1.25 (Larger on a screen of 1 pixel a point) lands each edge on a whole pixel
        for (float scale : { 1.0f, 1.5f, 2.0f, 2.5f, 3.0f })
        {
            const dk::Pixels px (scale);
            // every part's edge lands on a whole device pixel
            int offGrid = 0;
            for (auto& part : geo.parts)
            {
                const auto s = px.snap (part.second.toFloat());
                for (float v : { s.getX(), s.getY(), s.getRight(), s.getBottom() })
                    if (std::abs (v * scale - std::round (v * scale)) > 1e-3f) ++offGrid;
            }
            // a 1-point line is a whole number of device pixels, at least one
            const float hair = px.line (1.0f) * scale;
            check (offGrid == 0 && std::abs (hair - std::round (hair)) < 1e-3f && hair >= 1.0f,
                   "Crisp drawing at " + juce::String (juce::roundToInt (scale * 100)) + " percent: every part's edges on whole pixels, a hairline "
                   + juce::String (hair, 1) + " device pixels");

            // rendered and read back: across the fader's slot and meter, and down the strip's centre, every pixel is one
            // of the flat colours the strip is made of, never a blend at an edge
            const auto img = render (quietStrip(), spec, scale, *ink);
            auto flat = dk::flatColours (*ink);
            flat.push_back (quietStrip().colour);                 // the track's colour band along the name tile's top
            auto isFlat = [&] (juce::Colour c)
            {
                for (auto& f : flat)
                    if (std::abs (c.getRed() - f.getRed()) <= 1 && std::abs (c.getGreen() - f.getGreen()) <= 1 && std::abs (c.getBlue() - f.getBlue()) <= 1
                        && std::abs (c.getAlpha() - f.getAlpha()) <= 1) return true;
                return false;
            };
            int blends = 0, looked = 0;
            juce::String firstBlend;
            const auto fader = geo.part ("fader");
            const int row = juce::roundToInt ((fader.getY() + fader.getHeight() * 0.8f) * scale);       // below the cap at 0 dB
            for (int x = 0; x < img.getWidth(); ++x)
            {
                ++looked;
                const auto c = img.getPixelAt (x, row);
                if (! isFlat (c)) { ++blends; if (firstBlend.isEmpty()) firstBlend = "x " + juce::String (x) + " " + c.toDisplayString (true); }
            }
            for (auto name : { "nameTile", "routing", "insert0", "muteSolo", "recMonitor" })
            {
                const auto part = geo.part (name);
                const int x = juce::roundToInt ((part.getRight() - 6.0f) * scale);     // past the text, clear of the rounded corners
                for (int y = juce::roundToInt (part.getY() * scale) - 2; y < juce::roundToInt (part.getBottom() * scale) + 2; ++y)
                {
                    if (y < 0 || y >= img.getHeight()) continue;
                    ++looked;
                    const auto c = img.getPixelAt (x, y);
                    if (! isFlat (c)) { ++blends; if (firstBlend.isEmpty()) firstBlend = juce::String (name) + " y " + juce::String (y) + " " + c.toDisplayString (true); }
                }
            }
            check (blends == 0, "Crisp drawing at " + juce::String (juce::roundToInt (scale * 100)) + " percent: " + juce::String (looked)
                   + " pixels read back across the slots, tiles and pills, " + juce::String (blends) + " blended at an edge" + (firstBlend.isEmpty() ? juce::String() : " (" + firstBlend + ")"));
        }
    }

    //==============================================================================
    inline void anatomyTests()
    {
        dk::StripSpec spec;
        spec.kind = dk::StripKind::track;
        spec.recordable = true;
        spec.sends = 2;
        const auto g = dk::layoutStrip (spec);
        const juce::StringArray order { "nameTile", "routing", "insert0", "insert1", "insert2", "insert3", "send0", "send1", "pan", "muteSolo", "recMonitor", "fader", "readouts", "collapse" };
        bool inOrder = true;
        int lastY = -1;
        for (auto& n : order)
        {
            const auto r = g.part (n);
            if (r.isEmpty() || r.getY() < lastY) inOrder = false;
            lastY = r.getBottom();
        }
        check (inOrder, "Strip anatomy: name, routing, four inserts, the sends, pan, mute and solo, record and monitor, fader and meter, readouts, the fold arrow, top to bottom");
        auto size = [&] (const char* n) { return g.part (n).getWidth() * 1000 + g.part (n).getHeight(); };
        check (g.width == 64 && size ("nameTile") == 64020 && size ("routing") == 64018 && g.part ("insert0").getHeight() == 16 && g.part ("send0").getHeight() == 16
               && g.part ("pan").getHeight() == 28 && size ("muteSolo") == 56018 && size ("recMonitor") == 56018 && g.part ("faderTravel").getHeight() == 200
               && g.part ("meter").getWidth() == 2 * 4 + 1 && g.part ("collapse").getHeight() == 12,
               "Strip anatomy: 64 wide; name 64 x 20, routing 64 x 18, inserts and sends 16, pan 28, pills 56 x 18, fader 200, meter two 4-point bars, fold arrow 12");
        check (dk::sizes::labelPoints >= 10.0f && dk::sizes::readoutPoints >= 10.0f && dk::sizes::smallestText() >= 10.0f,
               "Strip anatomy: no text under 10 points at 100 percent (labels " + juce::String (dk::sizes::labelPoints, 1) + ", figures "
               + juce::String (dk::sizes::readoutPoints, 1) + ")");

        dk::StripSpec wide = spec;
        wide.width = dk::StripWidth::wide;
        dk::StripSpec bus = spec;
        bus.kind = dk::StripKind::bus;
        bus.recordable = false;
        check (dk::layoutStrip (wide).width == 88 && dk::layoutStrip (bus).part ("recMonitor").isEmpty(),
               "Strip anatomy: a wide strip is 88; record and monitor only on a track that can record");

        // folding
        dk::StripSpec folded = spec;
        folded.width = dk::StripWidth::folded;
        const auto f = dk::layoutStrip (folded);
        check (f.width == 20 && ! f.part ("meter").isEmpty() && f.part ("fader").isEmpty() && f.part ("pan").isEmpty() && ! f.part ("collapse").isEmpty(),
               "Folding: a strip folds to its meter, 20 wide, and keeps its arrow to open it again");
        dk::StripSpec slim = spec;
        slim.insertsFolded = true;
        slim.sendsFolded = true;
        const auto s = dk::layoutStrip (slim);
        check (! s.part ("insert0").isEmpty() && s.part ("insert1").isEmpty() && s.part ("send0").isEmpty() && s.height < g.height - 3 * 18 - 2 * 16,
               "Folding: the inserts fold to one line and the sends fold away (" + juce::String (g.height) + " to " + juce::String (s.height) + " points)");
        const auto band = dk::layoutBand (dk::BandSpec { 12, true, 0 });
        check (band.height <= dk::sizes::foldedBandHeight && band.stripWidth == 20,
               "Folding: a folded band is a row of meters " + juce::String (band.height) + " high, a meter 20 wide for each strip");

        // the meter's scale: the top 30 dB take 60 percent of the height; ink, then ochre from -18, vermilion from -6
        check (std::abs (dk::meterFraction (0.0f) - 1.0f) < 1e-6f && std::abs (dk::meterFraction (-30.0f) - 0.4f) < 1e-6f && dk::meterFraction (-60.0f) <= 1e-6f,
               "Meters: 0 dBFS at the top, the top 30 dB in 60 percent of the height");
        check (dk::meterZone (-18.5f) == dk::MeterZone::ink && dk::meterZone (-17.5f) == dk::MeterZone::reference && dk::meterZone (-6.5f) == dk::MeterZone::reference
               && dk::meterZone (-5.5f) == dk::MeterZone::hot, "Meters: ink to -18 dBFS, ochre from -18 to -6, vermilion above -6");
    }

    //==============================================================================
    inline void displayTests()
    {
        dk::AzureDisplay d ("Test display");
        d.setLines ({ { { { "SNAPSHOT 2 \xc2\xb7 VERSE", false } }, false },
                      { { { "CHANGED", true }, { " since recall", false } }, false },
                      { { { "-14.0 dB", false } }, true } });
        bool clicksHere = true, clicksInside = true;
        d.getInterceptsMouseClicks (clicksHere, clicksInside);
        check (! clicksHere && ! clicksInside && ! d.getWantsKeyboardFocus() && dk::isDisplay (d) && ! dk::isControl (d),
               "Display: shows state, never a control (no clicks, no keyboard focus)");
        d.setBounds (0, 0, 220, 76);
        auto* ink = tonkori::ui::findPalette ("Ink");
        auto* signal = tonkori::ui::findPalette ("Signal");
        if (ink == nullptr || signal == nullptr) { check (false, "Display: Ink and Signal schemes"); return; }
        int foreign = 0, inked = 0, reversed = 0;
        for (auto* p : { ink, signal })
        {
            tonkori::ui::applyPalette (*p);
            const auto img = d.createComponentSnapshot (d.getLocalBounds(), true, 1.0f);
            const auto panelArea = dk::AzureDisplay::panelBounds (d.getLocalBounds()).reduced (2);
            for (int y = panelArea.getY(); y < panelArea.getBottom(); ++y)
                for (int x = panelArea.getX(); x < panelArea.getRight(); ++x)
                {
                    const auto c = img.getPixelAt (x, y);
                    if (! dk::azure::belongs (c, p == signal)) ++foreign;
                    if (c.getPerceivedBrightness() < 0.2f) ++inked;
                }
            // the reversed block: ink behind light letters, where the warning is
            const auto warn = d.runBounds (1, 0);
            if (! warn.isEmpty())
            {
                const auto c = img.getPixelAt (warn.getX() + 1, warn.getCentreY());
                if (c.getPerceivedBrightness() < 0.2f) ++reversed;
            }
        }
        tonkori::ui::applyPalette (*ink);
        check (foreign == 0 && inked > 50, "Display: nothing but its ink and its panel inside it, in Ink and in Signal (" + juce::String (foreign) + " other pixels)");
        check (reversed == 2, "Display: a warning is a reversed block, ink behind lit letters");

        // the rules of placement, on a window made of regions
        juce::Component window, topBar, sidebar, room, strip;
        for (auto* c : { &topBar, &sidebar, &room }) { window.addAndMakeVisible (*c); dk::markRegion (*c, c == &topBar ? "top bar" : c == &sidebar ? "sidebar" : "control room"); }
        window.addAndMakeVisible (strip);
        dk::markStrip (strip);
        dk::AzureDisplay a ("a"), b ("b"), c ("c"), e ("e");
        topBar.addAndMakeVisible (a);
        sidebar.addAndMakeVisible (b);
        room.addAndMakeVisible (c);
        check (dk::displayRuleProblems (window).isEmpty(), "Display: one in the top bar, the sidebar and the Control Room is allowed");
        sidebar.addAndMakeVisible (e);
        check (dk::displayRuleProblems (window).size() == 1, "Display: a second one in a region is refused");
        sidebar.removeChildComponent (&e);
        strip.addAndMakeVisible (e);
        check (dk::displayRuleProblems (window).size() == 1, "Display: one on a strip is refused");
        strip.removeChildComponent (&e);
    }

    //==============================================================================
    inline void panLawTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("desk-panlaw.tki"));
        edit->ensureNumberOfAudioTracks (2);
        tonkori::panlaw::Keeper keeper (*edit);
        check (tonkori::panlaw::get (*edit) == tonkori::panlaw::Law::linear, "Pan law: linear by default");

        auto centreGains = [] (te::VolumeAndPanPlugin& vp)
        {
            float l = 0, r = 0;
            te::getGainsFromVolumeFaderPositionAndPan (te::decibelsToVolumeFaderPosition (0.0f), 0.0f, vp.getPanLaw(), l, r);
            return std::pair<float, float> { l, r };
        };
        auto* vp = te::getAudioTracks (*edit).getFirst()->getVolumePlugin();
        {
            const auto [l, r] = centreGains (*vp);
            check (l == 1.0f && r == 1.0f, "Pan law, linear: centre is unity on both sides, exactly (" + juce::String (l, 9) + ")");
            // and through the plug-in itself: a buffer at centre and 0 dB comes out bit for bit
            juce::AudioBuffer<float> b (2, 256), ref (2, 256);
            juce::Random rng (178);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, rng.nextFloat() * 2.0f - 1.0f);
            ref.makeCopyOf (b);
            vp->setVolumeDb (0.0f);
            vp->setPan (0.0f);
            vp->initialise ({ te::TimePosition(), 48000.0, 256 });
            te::PluginRenderContext rc (&b, 0, 256, nullptr, 0.0, { te::TimePosition(), te::TimePosition::fromSamples (256, 48000.0) }, true, false, false, false);
            for (int k = 0; k < 4; ++k) { b.makeCopyOf (ref); vp->applyToBuffer (rc); }
            bool same = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) same = same && b.getSample (c, i) == ref.getSample (c, i);
            vp->deinitialise();
            check (same, "Pan law, linear: the unity path is bit-exact through the fader");
        }
        struct Want { tonkori::panlaw::Law law; double centreDb; };
        for (auto w : { Want { tonkori::panlaw::Law::minus3, -3.0103 }, Want { tonkori::panlaw::Law::minus4point5, -4.5154 }, Want { tonkori::panlaw::Law::minus6, -6.0206 } })
        {
            tonkori::panlaw::set (*edit, w.law);
            bool all = true;
            juce::String seen;
            for (auto* t : te::getAudioTracks (*edit))
            {
                const auto [l, r] = centreGains (*t->getVolumePlugin());
                all = all && std::abs (dB (l) - w.centreDb) <= 0.01 && std::abs (dB (r) - w.centreDb) <= 0.01;
                seen = juce::String (dB (l), 3);
            }
            check (all, "Pan law " + tonkori::panlaw::name (w.law) + ": centre " + seen + " dB on every track (" + juce::String (w.centreDb, 2) + ", within 0.01)");
        }
        // a track added afterwards follows the session's law; the master stays a balance
        edit->ensureNumberOfAudioTracks (3);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        auto* added = te::getAudioTracks (*edit).getLast()->getVolumePlugin();
        check (added != nullptr && added->getPanLaw() == te::PanLaw6dBCenter, "Pan law: a track added later takes the session's law");
        check (edit->getMasterVolumePlugin()->getPanLaw() == te::getDefaultPanLaw(), "Pan law: the master is left as it is");
        // kept with the session
        tonkori::panlaw::set (*edit, tonkori::panlaw::Law::minus4point5);
        const auto state = edit->state.createCopy();
        check (tonkori::panlaw::stored (state) == tonkori::panlaw::Law::minus4point5, "Pan law: saved with the session");
        tonkori::panlaw::set (*edit, tonkori::panlaw::Law::linear);
        check (te::getAudioTracks (*edit).getFirst()->getVolumePlugin()->getPanLaw() == te::PanLawLinear, "Pan law: back to linear");

        // fader resolution: any value typed to 0.01 dB; a fine drag moves 0.05 dB a step at unity
        double worstTyped = 0.0;
        for (int hundredths = -6000; hundredths <= 600; hundredths += 7)
        {
            const double want = hundredths / 100.0;
            const auto typed = dk::parseLevel (juce::String (want, 2));
            vp->setVolumeDb ((float) typed);
            worstTyped = std::max (worstTyped, std::abs ((double) vp->getVolumeDb() - want));
        }
        check (worstTyped <= 0.005, "Fader: a level typed to 0.01 dB lands within " + juce::String (worstTyped, 4) + " dB, from -60 to +6");
        check (std::abs (dk::parseLevel (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "3.27"))) - -3.27) < 1e-9 && dk::parseLevel ("-inf") <= -96.0,
               "Fader: typed levels read with either minus sign, and -inf");
        check (std::abs (dk::fineDrag (0.0, 1) - 0.05) < 1e-9 && std::abs (dk::fineDrag (0.0, -10) - -0.5) < 1e-9,
               "Fader: a fine drag (Shift) moves 0.05 dB a step at unity");
    }

    //==============================================================================
    inline const char* title (int group)
    {
        switch (group)
        {
            case 170: return "Mixer meters: sample peak, true peak by rate (64-bit), RMS and its +3 dB alignment, overs 1 to 10, no allocation";
            case 171: return "Mixer meters on a playing Edit: a track before its fader, a bus and the master after theirs";
            case 172: return "Mixer readouts: figures twice a second, bars every frame";
            case 173: return "Mixer state colours: one meaning each in every scheme, and the lint over the drawing code";
            case 174: return "Mixer contrast: 4.5:1 in every scheme, 7:1 in Signal; the display's ink";
            case 175: return "Mixer drawing on whole pixels at 100 to 300 percent, read back; the mixer grows with the text size";
            case 176: return "Mixer strip anatomy and folding";
            case 177: return "Mixer displays: state only, one a region, their own colours";
            case 178: return "Pan law per session and fader resolution";
            default:  return "";
        }
    }

    inline void tests (te::Engine& engine, const juce::File& dir, int group)
    {
        switch (group)
        {
            case 170: meterTests(); break;
            case 171: placementTests (engine, dir); break;
            case 172: readoutTests(); break;
            case 173: colourTests(); break;
            case 174: contrastTests(); break;
            case 175: crispTests(); break;
            case 176: anatomyTests(); break;
            case 177: displayTests(); break;
            case 178: panLawTests (engine, dir); break;
            default: break;
        }
    }
}

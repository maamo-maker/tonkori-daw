// Included by EngineSelfTest.cpp. Build 40: the new processors.
//   - Compressor, Limiter, Echo: curve, timing, key, look-ahead; the limiter's ceiling on
//     material that peaks between samples, read by an estimator of its own; its loudness
//     figure; echo timing, ping-pong, tempo, tape staying bounded
//   - Bridge, Valve, Opto: the published ratios, recoveries and program dependence
//   - Passive EQ, Desk: ranges, the low boost and cut that overlap, filters, dynamics
//   - all eight: reported latency is the measured latency, 32-bit and 64-bit agree,
//     every preset loads and runs

namespace newfx
{
    using namespace fxt;

    inline std::unique_ptr<fx::Processor> make (const char* id) { return fx::create (id); }

    /** The same run in 64-bit. */
    inline juce::AudioBuffer<double> runD (fx::Processor& p, const juce::AudioBuffer<float>& in, double rate, int block = 256)
    {
        const int ch = in.getNumChannels(), n = in.getNumSamples();
        p.setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        juce::AudioBuffer<double> out (ch, n), io (juce::jmax (ch, p.getTotalNumInputChannels()), block);
        juce::MidiBuffer midi;
        for (int s = 0; s < n; s += block)
        {
            const int len = juce::jmin (block, n - s);
            juce::AudioBuffer<double> view (io.getArrayOfWritePointers(), io.getNumChannels(), len);
            view.clear();
            for (int c = 0; c < ch; ++c) for (int i = 0; i < len; ++i) view.setSample (c, i, (double) in.getSample (c, s + i));
            p.processBlock (view, midi);
            for (int c = 0; c < ch; ++c) out.copyFrom (c, s, view, c, 0, len);
        }
        p.setProcessingPrecision (juce::AudioProcessor::singlePrecision);
        return out;
    }

    /** A 1 kHz sine, loud for a while and then quiet (both in dBFS peak). */
    inline juce::AudioBuffer<float> loudThenQuiet (double rate, double loudDb, double loudSeconds, double quietDb, double quietSeconds, double hz = 1000.0)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * (loudSeconds + quietSeconds)));
        const int turn = (int) (rate * loudSeconds);
        const float a1 = juce::Decibels::decibelsToGain ((float) loudDb), a2 = juce::Decibels::decibelsToGain ((float) quietDb);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = (i < turn ? a1 : a2) * (float) std::sin (2.0 * fd::pi * hz * i / rate);
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    }

    /** Gain (dB) of out over in around a moment, over two cycles of 1 kHz. */
    inline double gainNear (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, double rate, double seconds, int latency = 0)
    {
        const int w = (int) (rate * 0.002), a = juce::jlimit (0, in.getNumSamples() - w - 1, (int) (rate * seconds));
        if (a + latency + w >= out.getNumSamples()) return 0.0;
        return rmsDb (out, 0, a + latency, a + latency + w) - rmsDb (in, 0, a, a + w);
    }

    /** Seconds after the loud part ends until the gain reduction has fallen to `fraction` of what it was (-1: never). */
    inline double recovery (fx::Processor& p, double rate, double loudDb, double loudSeconds, double quietDb, double fraction, double maxSeconds, double* depth = nullptr)
    {
        auto in = loudThenQuiet (rate, loudDb, loudSeconds, quietDb, maxSeconds);
        auto out = run (p, in, rate);
        const double before = gainNear (in, out, rate, loudSeconds - 0.004);
        if (depth != nullptr) *depth = before;
        if (before > -0.5) return -1.0;
        for (double t = 0.001; t < maxSeconds - 0.01; t += 0.001)
            if (gainNear (in, out, rate, loudSeconds + t) >= before * fraction) return t;
        return -1.0;
    }

    /** Level (dB re full scale, as a peak) of one frequency in a stretch of a buffer. */
    inline double toneDb (const juce::AudioBuffer<float>& b, int ch, int from, int to, double hz, double rate)
    {
        double re = 0, im = 0;
        for (int i = from; i < to; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * fd::pi * (i - from) / (to - from));
            re += w * b.getSample (ch, i) * std::cos (2.0 * fd::pi * hz * i / rate);
            im += w * b.getSample (ch, i) * std::sin (2.0 * fd::pi * hz * i / rate);
        }
        return fd::gainToDb (2.0 * std::sqrt (re * re + im * im) / (0.5 * (to - from)));
    }

    /** The peak of the signal between samples: 16 points per sample through a sinc 96 samples long.
        Written here, apart from the limiter's own detector, so one checks the other. */
    inline double truePeakDb (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    {
        constexpr int factor = 16, half = 48;
        static std::vector<double> kernel;
        if (kernel.empty())
        {
            kernel.resize ((size_t) (factor * 2 * half));
            for (int k = 0; k < factor; ++k)
            {
                double sum = 0;
                for (int j = 0; j < 2 * half; ++j)
                {
                    const double t = (double) (j - half + 1) - (double) k / factor;
                    const double v = (std::abs (t) < 1e-12 ? 1.0 : std::sin (fd::pi * t) / (fd::pi * t)) * (0.5 + 0.5 * std::cos (fd::pi * juce::jlimit (-1.0, 1.0, t / half)));
                    kernel[(size_t) (k * 2 * half + j)] = v; sum += v;
                }
                for (int j = 0; j < 2 * half; ++j) kernel[(size_t) (k * 2 * half + j)] /= sum;
            }
        }
        double m = 0;
        const float* d = b.getReadPointer (ch);
        for (int i = juce::jmax (from, half); i < juce::jmin (to, b.getNumSamples() - half); ++i)
            for (int k = 0; k < factor; ++k)
            {
                double acc = 0;
                const double* h = &kernel[(size_t) (k * 2 * half)];
                for (int j = 0; j < 2 * half; ++j) acc += h[j] * d[i - half + 1 + j];
                m = juce::jmax (m, std::abs (acc));
            }
        return fd::gainToDb (m);
    }

    inline juce::AudioBuffer<float> impulse (double rate, double seconds, int at = 100)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds)); b.clear();
        b.setSample (0, at, 1.0f); b.setSample (1, at, 1.0f);
        return b;
    }
    inline int peakIndex (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    {
        int best = from; float m = -1;
        for (int i = from; i < to; ++i) if (std::abs (b.getSample (ch, i)) > m) { m = std::abs (b.getSample (ch, i)); best = i; }
        return best;
    }
    inline juce::String f1 (double v) { return juce::String (v, 1); }
    inline juce::String f2 (double v) { return juce::String (v, 2); }

    //==============================================================================
    inline void modern()
    {
        const double rate = 48000.0;

        // --- Compressor
        {
            auto p = make ("dyn.compressor");
            setP (*p, "thr", -18); setP (*p, "ratio", 3); setP (*p, "knee", 0); setP (*p, "autoMakeup", 0); setP (*p, "attack", 5); setP (*p, "release", 100);
            auto in = sine (1000, 0.5012f, rate, 1.0);
            auto out = run (*p, in, rate);
            const double g = gainNear (in, out, rate, 0.8);
            check (std::abs (g + 8.0) < 0.15, "Compressor: 12 dB over the threshold at 3:1 comes down 8 dB (" + f2 (g) + " dB)");

            setP (*p, "knee", 12);
            auto atThr = sine (1000, juce::Decibels::decibelsToGain (-18.0f), rate, 1.0);
            const double k = gainNear (atThr, run (*p, atThr, rate), rate, 0.8);
            check (std::abs (k + 1.0) < 0.15, "Compressor: a 12 dB knee takes 1 dB at the threshold (" + f2 (k) + " dB)");

            setP (*p, "knee", 0); setP (*p, "det", 1); setP (*p, "release", 200);
            const double r = recovery (*p, rate, -6, 0.5, -40, 1.0 / std::exp (1.0), 1.5);
            check (r > 0.17 && r < 0.23, "Compressor: a 200 ms release lets go of 63 % in 200 ms (" + juce::String (r * 1000, 0) + " ms)");

            setP (*p, "autoRel", 1);
            const double brief = recovery (*p, rate, -6, 0.03, -40, 0.37, 3.0), lasting = recovery (*p, rate, -6, 3.0, -40, 0.37, 4.0);
            check (brief > 0.17 && brief < 0.25 && lasting > 0.85 && lasting < 1.15, "Compressor: automatic release is quick after a peak and slower after sustained level ("
                                                           + juce::String (brief * 1000, 0) + " ms, " + juce::String (lasting * 1000, 0) + " ms)");
            setP (*p, "autoRel", 0);

            // look-ahead: the gain is down before the step arrives
            setP (*p, "thr", -20); setP (*p, "ratio", 20); setP (*p, "attack", 0.3f); setP (*p, "release", 100);
            auto step = loudThenQuiet (rate, -60, 0.2, 0, 0.3);
            auto peakAfter = [&] (float lookMs)
            {
                setP (*p, "look", lookMs);
                auto o = run (*p, step, rate);
                const int lat = (int) std::round (lookMs * 0.001 * rate), turn = (int) (rate * 0.2);
                return std::pair<double, double> { fd::gainToDb (o.getMagnitude (0, turn + lat, (int) (rate * 0.004))), fd::gainToDb (o.getMagnitude (0, turn + lat + (int) (rate * 0.2), 480)) };
            };
            const auto without = peakAfter (0), with = peakAfter (5);
            check (without.first - without.second > 6.0 && with.first - with.second < 1.0,
                   "Compressor: without look-ahead the step overshoots by " + f1 (without.first - without.second) + " dB; with 5 ms it overshoots by " + f1 (with.first - with.second) + " dB");
            check (p->getLatencySamples() == 240, "Compressor: 5 ms of look-ahead is reported as 240 samples of latency (" + juce::String (p->getLatencySamples()) + ")");
            setP (*p, "look", 0);

            // the key input
            setP (*p, "keyExt", 1); setP (*p, "thr", -30); setP (*p, "ratio", 6); setP (*p, "det", 0);
            auto quiet = sine (440, 0.05f, rate, 1.0);
            auto loudKey = sine (100, 0.7f, rate, 1.0);
            juce::AudioBuffer<float> noKey (2, quiet.getNumSamples()); noKey.clear();
            const double ducked = gainNear (quiet, run (*p, quiet, rate, 256, &loudKey), rate, 0.8), open = gainNear (quiet, run (*p, quiet, rate, 256, &noKey), rate, 0.8);
            check (ducked < -15.0 && std::abs (open) < 0.1, "Compressor: a loud key ducks a quiet signal by " + f1 (-ducked) + " dB; a silent key leaves it alone");
            setP (*p, "keyExt", 0);

            // parallel mix at zero is the input
            setP (*p, "mix", 0); setP (*p, "thr", -30);
            auto dry = run (*p, in, rate);
            double diff = 0;
            for (int i = 0; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (dry.getSample (0, i) - in.getSample (0, i)));
            check (diff < 1.0e-6, "Compressor: with the mix at 0 % the input passes untouched");
            check (std::abs (fx::compressorAutoMakeupForTest (-20.0, 4.0, 0.0) - 7.5) < 1.0e-9, "Compressor: automatic make-up is half of what full scale would lose (7.5 dB at -20 dB and 4:1)");
        }

        // --- Limiter
        {
            auto p = make ("dyn.limiter");
            setP (*p, "ceiling", -1.0f); setP (*p, "gain", 6.0f);
            struct Case { const char* name; juce::AudioBuffer<float> b; };
            std::vector<Case> cases;
            const int n = (int) (rate * 2.0);
            {   // a quarter of the sample rate, 45 degrees off the samples: the samples read 3 dB under the wave
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i) { const float v = (float) std::sin (fd::pi * 0.5 * i + fd::pi * 0.25); b.setSample (0, i, v); b.setSample (1, i, v); }
                cases.push_back ({ "fs/4 between the samples", b });
            }
            {
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i) { const float v = 0.9f * (float) std::sin (2.0 * fd::pi * 0.37 * i + 0.3); b.setSample (0, i, v); b.setSample (1, i, v); }
                cases.push_back ({ "0.37 fs", b });
            }
            {
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i / rate;
                    const float v = (float) (0.4 * std::sin (2 * fd::pi * 1000 * t) + 0.35 * std::sin (2 * fd::pi * 7300 * t + 1.0) + 0.3 * std::sin (2 * fd::pi * 15100 * t + 2.0));
                    b.setSample (0, i, v); b.setSample (1, i, -v * 0.8f);
                }
                cases.push_back ({ "three tones", b });
            }
            {
                juce::Random rng (40);
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i)
                    for (int c = 0; c < 2; ++c) b.setSample (c, i, juce::jlimit (-1.0f, 1.0f, (rng.nextFloat() * 2.0f - 1.0f) * 3.0f) * (0.3f + 0.7f * (float) ((i / 6000) & 1)));
                cases.push_back ({ "clipped noise in bursts", b });
            }
            {
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i) { const float v = std::fmod (i * 3000.0 / rate, 1.0) < 0.5 ? 0.9f : -0.9f; b.setSample (0, i, v); b.setSample (1, i, v); }
                cases.push_back ({ "a 3 kHz square", b });
            }
            {
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i) { const float v = 0.9f * (float) std::sin (2.0 * fd::pi * 0.46 * i + 0.3); b.setSample (0, i, v); b.setSample (1, i, v); }
                cases.push_back ({ "0.46 fs", b });
            }
            {   // the worst a sample grid can hold: full-scale samples alternating, the pattern turning over every 37
                juce::AudioBuffer<float> b (2, n);
                for (int i = 0; i < n; ++i) { const float v = ((i & 1) ? 0.9f : -0.9f) * (((i / 37) & 1) ? 1.0f : -1.0f); b.setSample (0, i, v); b.setSample (1, i, v); }
                cases.push_back ({ "alternating full scale", b });
            }
            double worst = -200.0; juce::String worstName, all;
            for (auto& c : cases)
            {
                auto out = run (*p, c.b, rate);
                const double tp = juce::jmax (truePeakDb (out, 0, 0, n), truePeakDb (out, 1, 0, n));
                const double before = juce::jmax (truePeakDb (c.b, 0, 0, n), truePeakDb (c.b, 1, 0, n)) + 6.0;
                all << c.name << " " << f1 (before) << " -> " << f2 (tp) << "; ";
                if (tp > worst) { worst = tp; worstName = c.name; }
            }
            check (worst <= -1.0 + 0.02, "Limiter: with the ceiling at -1 dBTP nothing leaves above it, read at 16 points per sample (" + all + "worst: " + worstName + ")");

            // and the read-out on its own panel (the loudness meter's true peak, 4 points per sample) agrees
            double shown = -200.0;
            for (auto& c : cases) { auto q = make ("dyn.limiter"); setP (*q, "ceiling", -1.0f); setP (*q, "gain", 6.0f); run (*q, c.b, rate); shown = juce::jmax (shown, fx::limiterTruePeakForTest (*q)); }
            check (shown <= -1.0 + 0.02 && shown > -1.5, "Limiter: its own true-peak read-out never shows more than the ceiling on that material (" + f2 (shown) + " dBTP)");

            setP (*p, "tp", 0);
            double worstSample = -200.0;
            for (auto& c : cases) { auto out = run (*p, c.b, rate); worstSample = juce::jmax (worstSample, fd::gainToDb (out.getMagnitude (0, n))); }
            check (worstSample <= -1.0 + 1.0e-4, "Limiter: with true peak off, no sample is above the ceiling (" + f2 (worstSample) + " dBFS)");
            setP (*p, "tp", 1);

            // under the ceiling nothing is touched: the output is the input, later by the reported latency
            setP (*p, "gain", 0);
            auto soft = sine (700, 0.4f, rate, 1.0);
            auto out = run (*p, soft, rate);
            const int lat = p->getLatencySamples();
            double diff = 0;
            for (int i = 0; i + lat < soft.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i + lat) - soft.getSample (0, i)));
            check (diff < 1.0e-6 && lat == 240 + 48, "Limiter: a signal under the ceiling passes untouched, " + juce::String (lat) + " samples later (5 ms of look-ahead and the detector's 48)");

            // steady over the ceiling: held at it; then the gain comes back
            setP (*p, "gain", 6); setP (*p, "release", 200);
            auto hot = loudThenQuiet (rate, -1.0, 1.0, -30.0, 2.0);
            out = run (*p, hot, rate);
            const double held = fd::gainToDb (out.getMagnitude (0, (int) (rate * 0.5), (int) (rate * 0.4)));
            const double back = gainNear (hot, out, rate, 2.5, lat) - 6.0;
            check (held <= -1.0 && held > -1.6 && std::abs (back) < 0.1,
                   "Limiter: 6 dB over the ceiling is held at " + f2 (held) + " dBFS; 1.5 s after it stops the gain is back within " + f2 (std::abs (back)) + " dB");

            // loudness of what leaves: a 1 kHz sine at -20 dBFS on both channels reads -20 LUFS
            auto p2 = make ("dyn.limiter");
            auto tone = sine (1000, 0.1f, rate, 6.0);
            run (*p2, tone, rate);
            const double lufs = fx::limiterLoudnessForTest (*p2);
            check (std::abs (lufs + 20.0) < 0.15, "Limiter: the loudness read-out gives " + f2 (lufs) + " LUFS for a stereo 1 kHz sine at -20 dBFS");
        }

        // --- Echo
        {
            auto p = make ("fx.echo");
            setP (*p, "time", 100); setP (*p, "fb", 50); setP (*p, "mix", 100); setP (*p, "lowCut", 20); setP (*p, "highCut", 20000);
            auto in = impulse (rate, 1.0);
            auto out = run (*p, in, rate);
            const int first = peakIndex (out, 0, 0, 7000), second = peakIndex (out, 0, 7000, 12000);
            const float a1 = std::abs (out.getSample (0, first)), a2 = std::abs (out.getSample (0, second));
            check (first == 100 + 4800 && std::abs (a1 - 1.0f) < 1.0e-4f && std::abs (second - (100 + 9600)) <= 1 && a2 > 0.3f && a2 < 0.5f,
                   "Echo: 100 ms is 4800 samples to the sample; the second repeat follows at half the level (" + juce::String (first - 100) + ", " + juce::String (second - 100) + ", " + f2 (a2) + ")");

            setP (*p, "ping", 1);
            out = run (*p, in, rate);
            const float l1 = out.getMagnitude (0, 4850, 100), r1 = out.getMagnitude (1, 4850, 100), l2 = out.getMagnitude (0, 9650, 100), r2 = out.getMagnitude (1, 9650, 100);
            check (l1 > 0.9f && r1 < 1.0e-6f && r2 > 0.3f && l2 < 1.0e-6f, "Echo: ping-pong sends the first repeat left and the second right");
            setP (*p, "ping", 0);

            setP (*p, "sync", 1); setP (*p, "note", 8);
            out = run (*p, in, rate);
            const int quarter = peakIndex (out, 0, 0, 40000) - 100;
            setP (*p, "note", 6);
            out = run (*p, in, rate);
            const int dotted = peakIndex (out, 0, 0, 40000) - 100;
            check (quarter == 24000 && dotted == 18000, "Echo: to the tempo, a quarter note at 120 bpm is 500 ms and a dotted eighth 375 ms (" + juce::String (quarter) + ", " + juce::String (dotted) + " samples)");
            setP (*p, "sync", 0);

            setP (*p, "time", 500); setP (*p, "fb", 50);
            const double tail = p->getTailLengthSeconds();
            check (tail > 5.0 && tail < 6.0, "Echo: 500 ms at 50 % feedback reports a tail of " + f1 (tail) + " s (to -60 dB)");

            // tape: full level in, feedback at its top: it saturates and stays bounded; and it is not the digital echo
            setP (*p, "char", 1); setP (*p, "time", 120); setP (*p, "fb", 95); setP (*p, "drive", 100); setP (*p, "flutter", 100);
            setP (*p, "mix", 100); setP (*p, "lowCut", 20); setP (*p, "highCut", 20000);
            auto loud = sine (250, 1.0f, rate, 12.0);            // 30 whole cycles in 120 ms: every repeat lands on the last
            out = run (*p, loud, rate);
            bool finite = true;
            for (int i = 0; i < out.getNumSamples(); i += 7) finite = finite && std::isfinite (out.getSample (0, i));
            const float tapePeak = out.getMagnitude (0, (int) (rate * 6.0), (int) (rate * 6.0));
            setP (*p, "char", 0);
            const float digitalPeak = run (*p, loud, rate).getMagnitude (0, (int) (rate * 6.0), (int) (rate * 6.0));
            check (finite && tapePeak < 1.5f && digitalPeak > tapePeak * 2.0f,
                   "Echo: tape at 95 % feedback saturates and stays bounded (peak " + f2 (tapePeak) + "; the digital echo reaches " + f1 (digitalPeak) + ")");
        }
    }

    //==============================================================================
    inline void vintage()
    {
        const double rate = 48000.0;
        auto level = [&] (fx::Processor& p, double db, double seconds = 1.2)
        {
            auto in = sine (1000, juce::Decibels::decibelsToGain ((float) db), rate, seconds);
            auto out = run (p, in, rate);
            return rmsDb (out, 0, (int) (rate * (seconds - 0.2)), (int) (rate * seconds) - 1) + 3.0103;
        };

        // --- Bridge
        {
            auto p = make ("dyn.bridge");
            setP (*p, "color", 0); setP (*p, "thr", -30);
            juce::String slopes; bool ok = true;
            const double ratios[] { 1.5, 2, 3, 4, 6 };
            for (int i = 0; i < 5; ++i)
            {
                setP (*p, "ratio", (float) i);
                const double rise = level (*p, -6) - level (*p, -16);       // both more than 8 dB over the threshold: past the knee
                slopes << f2 (10.0 / rise) << " ";
                ok = ok && std::abs (10.0 / rise - ratios[i]) < ratios[i] * 0.04;
            }
            check (ok, "Bridge: the five ratios measure 1.5, 2, 3, 4 and 6 to 1 past the knee (" + slopes.trim() + ")");

            setP (*p, "ratio", 2);       // (the third position: 3 : 1)
            const double atThr = level (*p, -30) + 30.0, early = level (*p, -28) - level (*p, -30), late = level (*p, -20) - level (*p, -22);
            check (atThr > -0.3 && early > 1.6 && std::abs (late - 2.0 / 3.0) < 0.08,
                   "Bridge: the knee opens at the threshold (" + f2 (atThr) + " dB there; the next 2 dB in give " + f2 (early) + " out) and has reached 3:1 8 dB above it (2 dB in give " + f2 (late) + ")");

            juce::String times; ok = true;
            const double recs[] { 0.4, 0.8, 1.5 };
            for (int i = 0; i < 3; ++i)
            {
                setP (*p, "rec", (float) i);
                const double r = recovery (*p, rate, -6, 0.6, -50, 1.0 / std::exp (1.0), 4.0);
                times << juce::String (r * 1000, 0) << " ";
                ok = ok && std::abs (r - recs[i]) < recs[i] * 0.08;
            }
            check (ok, "Bridge: recovery of 400 ms, 800 ms and 1.5 s (63 % released in " + times.trim() + " ms)");

            setP (*p, "rec", 3);
            const double brief = recovery (*p, rate, -6, 0.03, -50, 0.37, 6.0), lasting = recovery (*p, rate, -6, 4.0, -50, 0.37, 8.0);
            check (brief > 0 && brief < 0.25 && lasting > 1.0, "Bridge: automatic recovery lets a lone peak go in " + juce::String (brief * 1000, 0) + " ms and sustained level in " + f1 (lasting) + " s");

            // attack: 5 ms, or 1.5 ms fast (time to two thirds of the reduction after a step)
            auto attackTime = [&]
            {
                auto in = loudThenQuiet (rate, -50, 0.2, -6, 0.4);     // (quiet, then loud)
                auto out = run (*p, in, rate);
                const double settled = fd::gainToDb (out.getMagnitude (0, (int) (rate * 0.5), 480)) + 6.0;
                for (int i = (int) (rate * 0.2); i < (int) (rate * 0.3); ++i)
                    if (fd::gainToDb (out.getMagnitude (0, i, 48)) + 6.0 <= settled * 0.63) return (i - (int) (rate * 0.2)) / rate * 1000.0;
                return -1.0;
            };
            setP (*p, "rec", 1);
            const double slow = attackTime();
            setP (*p, "fast", 1);
            const double fast = attackTime();
            setP (*p, "fast", 0);
            check (slow > 3.0 && slow < 9.0 && fast > 0.7 && fast < 3.0, "Bridge: the attack takes " + f1 (slow) + " ms; fast, " + f1 (fast) + " ms");

            setP (*p, "thr", 0); setP (*p, "limOn", 1); setP (*p, "limLevel", -6);
            const double limited = level (*p, 0);
            check (limited < -5.4 && limited > -6.8, "Bridge: the limiter holds full scale at " + f2 (limited) + " dBFS with its level at -6");
            setP (*p, "limOn", 0);

            // the amplifier's tone: second harmonic as published, 0.03 % at 0 dBu and about 0.2 % at +15 dBu (0 dBu taken as -18 dBFS)
            setP (*p, "color", 100);
            auto thd = [&] (double db)
            {
                auto in = sine (1000, juce::Decibels::decibelsToGain ((float) db), rate, 1.0);
                auto out = run (*p, in, rate);
                const int a = (int) (rate * 0.5), b = (int) rate - 1;
                return std::pow (10.0, (toneDb (out, 0, a, b, 2000, rate) - toneDb (out, 0, a, b, 1000, rate)) / 20.0) * 100.0;
            };
            const double low = thd (-18), high = thd (-3);
            setP (*p, "color", 0);
            const double none = thd (-3);
            check (std::abs (low - 0.03) < 0.006 && std::abs (high - 0.18) < 0.04 && none < 1.0e-4,
                   "Bridge: second harmonic of " + juce::String (low, 3) + " % at -18 dBFS and " + juce::String (high, 2) + " % at -3 dBFS; none with Color at 0");
        }

        // --- Valve
        {
            auto p = make ("dyn.valve");
            setP (*p, "color", 0); setP (*p, "thr", -30);
            juce::String times; bool ok = true;
            const double want[] { 0.3, 0.8, 2.0, 5.0 };
            for (int i = 0; i < 4; ++i)
            {
                setP (*p, "time", (float) i);
                const double r = recovery (*p, rate, -6, 0.5, -60, 1.0 / std::exp (1.0), want[i] * 2.5);
                times << f2 (r) << " ";
                ok = ok && std::abs (r - want[i]) < want[i] * 0.08;
            }
            check (ok, "Valve: positions 1 to 4 recover in 0.3, 0.8, 2 and 5 s (63 % released in " + times.trim() + " s)");

            // the attacks: 0.2 ms in position 1, 0.8 ms in position 4 (time to 63 % of the reduction a step asks for)
            auto attackOf = [&] (int position)
            {
                setP (*p, "time", (float) position);
                juce::AudioBuffer<float> in (2, (int) (rate * 0.3)); in.clear();
                for (int i = (int) (rate * 0.1); i < in.getNumSamples(); ++i) { in.setSample (0, i, 0.5f); in.setSample (1, i, 0.5f); }       // a step, so the level is there at once
                auto out = run (*p, in, rate);
                const double settled = fd::gainToDb (std::abs (out.getSample (0, (int) (rate * 0.28)))) + 6.0206;
                for (int i = (int) (rate * 0.1); i < (int) (rate * 0.15); ++i)
                    if (fd::gainToDb (std::abs (out.getSample (0, i))) + 6.0206 <= settled * 0.63) return (i - (int) (rate * 0.1)) / rate * 1000.0;
                return -1.0;
            };
            const double a1 = attackOf (0), a4 = attackOf (3);
            check (a1 > 0.1 && a1 < 0.3 && a4 > 0.6 && a4 < 1.0, "Valve: the attack is " + f2 (a1) + " ms in position 1 and " + f2 (a4) + " ms in position 4");

            setP (*p, "time", 5);
            const double peak = recovery (*p, rate, -6, 0.05, -60, 0.37, 3.0);
            double depth = 0;
            const double program = recovery (*p, rate, -6, 25.0, -60, 0.5, 30.0, &depth);
            check (peak > 0.2 && peak < 0.45 && program > 4.0, "Valve: position 6 lets a lone peak go in " + f2 (peak) + " s; after 25 s of program, half the reduction is still there " + f1 (program) + " s later");
            setP (*p, "time", 4);
            const double peak5 = recovery (*p, rate, -6, 0.05, -60, 0.37, 6.0), program5 = recovery (*p, rate, -6, 12.0, -60, 0.37, 30.0);
            check (peak5 > 1.6 && peak5 < 2.4 && program5 > 6.0, "Valve: position 5 recovers in " + f1 (peak5) + " s after a peak and " + f1 (program5) + " s after sustained program");

            setP (*p, "time", 0);
            const double nearThr = level (*p, -27) - level (*p, -29), far = level (*p, 5 - 0.0) - level (*p, -5);
            check (nearThr > 1.3 && far < 1.1 && far > 0.4, "Valve: no fixed ratio: just over the threshold 2 dB in gives " + f2 (nearThr) + " dB out; 30 dB over, 10 dB in gives " + f2 (far) + " dB");

            // mid-side: a loud middle leaves the sides alone
            auto sideAfter = [&] (int mode)
            {
                setP (*p, "mode", (float) mode);
                juce::AudioBuffer<float> in (2, (int) rate);
                for (int i = 0; i < in.getNumSamples(); ++i)
                {
                    const float mid = 0.7f * (float) std::sin (2 * fd::pi * 100.0 * i / rate), side = 0.02f * (float) std::sin (2 * fd::pi * 3000.0 * i / rate);
                    in.setSample (0, i, mid + side); in.setSample (1, i, mid - side);
                }
                auto out = run (*p, in, rate);
                juce::AudioBuffer<float> s (1, in.getNumSamples());
                for (int i = 0; i < in.getNumSamples(); ++i) s.setSample (0, i, 0.5f * (out.getSample (0, i) - out.getSample (1, i)));
                return toneDb (s, 0, (int) (rate * 0.5), (int) rate - 1, 3000, rate) - fd::gainToDb (0.02);
            };
            const double stereo = sideAfter (0), ms = sideAfter (2);
            check (stereo < -6.0 && std::abs (ms) < 0.1, "Valve: in stereo a loud middle takes the sides down with it (" + f1 (stereo) + " dB); in mid-side they stay (" + f2 (ms) + " dB)");
        }

        // --- Opto
        {
            auto p = make ("dyn.opto");
            setP (*p, "color", 0); setP (*p, "reduction", 75);       // threshold -30 dBFS
            double depth = 0;
            const double half = recovery (*p, rate, -6, 3.0, -70, 0.5, 2.0, &depth);
            check (half > 0.035 && half < 0.085 && depth < -8.0, "Opto: half of " + f1 (-depth) + " dB of reduction is released in " + juce::String (half * 1000, 0) + " ms (published: about 60)");
            const double brief = recovery (*p, rate, -6, 0.15, -70, 0.1, 8.0), longLit = recovery (*p, rate, -6, 30.0, -70, 0.1, 12.0);
            check (brief > 0 && brief < 0.7 && longLit > 2.0 && longLit < 6.0,
                   "Opto: the rest takes " + f2 (brief) + " s after a short phrase and " + f1 (longLit) + " s after 30 s of level (published: 0.5 to 5 s)");

            const double compress = level (*p, -4, 3.0) - level (*p, -14, 3.0);
            setP (*p, "mode", 1);
            const double limit = level (*p, -4, 3.0) - level (*p, -14, 3.0);
            setP (*p, "mode", 0);
            check (std::abs (10.0 / compress - 3.0) < 0.2 && 10.0 / limit > 9.0, "Opto: compress measures " + f1 (10.0 / compress) + " : 1, limit " + f1 (10.0 / limit) + " : 1");

            auto bright = [&] (float emph)
            {
                setP (*p, "emph", emph);
                auto in = sine (6000, 0.1f, rate, 2.0);
                auto out = run (*p, in, rate);
                return rmsDb (out, 0, (int) (rate * 1.5), (int) (rate * 2.0) - 1) - rmsDb (in, 0, (int) (rate * 1.5), (int) (rate * 2.0) - 1);
            };
            const double flat = bright (0), emphasised = bright (100);
            check (emphasised < flat - 2.5, "Opto: with HF emphasis a 6 kHz tone is reduced " + f1 (flat - emphasised) + " dB more");
        }

        // --- Passive EQ
        {
            auto p = make ("eq.passive");
            p->prepareToPlay (96000.0, 256);
            auto at = [&] (double hz) { return fx::passiveEqResponseForTest (*p, hz); };
            double flat = 0;
            for (double hz = 20; hz < 20000; hz *= 1.3) flat = juce::jmax (flat, std::abs (at (hz)));
            check (flat < 1.0e-6, "Passive EQ: flat with everything at zero");

            setP (*p, "lowFreq", 0); setP (*p, "lowBoost", 10);
            const double deep = at (1.0), marked = at (20.0);
            setP (*p, "lowBoost", 0); setP (*p, "lowAtten", 10);
            const double cut = at (1.0);
            check (std::abs (deep - 13.5) < 0.2 && marked > 11.3 && marked < 12.7 && std::abs (cut + 17.5) < 0.2,
                   "Passive EQ: the low boost reaches " + f1 (deep) + " dB (" + f1 (marked) + " dB at the marked 20 Hz), the low cut " + f1 (cut) + " dB");

            setP (*p, "lowFreq", 1); setP (*p, "lowBoost", 7); setP (*p, "lowAtten", 4);
            double dip = 0, dipHz = 0;
            for (double hz = 80; hz < 800; hz *= 1.03) if (at (hz) < dip) { dip = at (hz); dipHz = hz; }
            check (at (20.0) > 1.5 && dip < -0.6 && std::abs (at (5000.0)) < 0.15,
                   "Passive EQ: boost and cut together at 30 Hz lift the bottom (" + f1 (at (20.0)) + " dB at 20 Hz) and dip above it (" + f2 (dip) + " dB at " + juce::String (dipHz, 0) + " Hz)");
            setP (*p, "lowBoost", 0); setP (*p, "lowAtten", 0);

            setP (*p, "highFreq", 4); setP (*p, "highBoost", 10); setP (*p, "bandwidth", 0);
            const double peak = at (10000.0), sharpSkirt = at (5000.0);
            setP (*p, "bandwidth", 10);
            const double broadSkirt = at (5000.0);
            setP (*p, "highBoost", 0);
            check (std::abs (peak - 18.0) < 0.3 && broadSkirt > sharpSkirt + 3.0,
                   "Passive EQ: the high peak reaches " + f1 (peak) + " dB at 10 kHz; an octave below, sharp gives " + f1 (sharpSkirt) + " dB and broad " + f1 (broadSkirt) + " dB");

            setP (*p, "attenFreq", 0); setP (*p, "highAtten", 10);
            const double top = at (40000.0);
            check (std::abs (top + 16.0) < 0.8 && at (500.0) > -0.5, "Passive EQ: the high cut reaches " + f1 (top) + " dB above the band and leaves 500 Hz alone");
            setP (*p, "highAtten", 0);

            // what is computed is what is heard
            setP (*p, "color", 0); setP (*p, "lowFreq", 2); setP (*p, "lowBoost", 6); setP (*p, "highFreq", 3); setP (*p, "highBoost", 5);
            const double heardLow = gainAt (*p, 60, 96000.0), heardHigh = gainAt (*p, 8000, 96000.0);
            check (std::abs (heardLow - at (60)) < 0.1 && std::abs (heardHigh - at (8000)) < 0.1,
                   "Passive EQ: measured through the audio, 60 Hz and 8 kHz match the drawn curve (" + f2 (heardLow) + " / " + f2 (at (60)) + ", " + f2 (heardHigh) + " / " + f2 (at (8000)) + " dB)");
        }

        // --- Desk
        {
            auto p = make ("strip.desk");
            auto in = sine (1000, 0.5f, rate, 0.5);
            auto out = run (*p, in, rate);
            double diff = 0;
            for (int i = 0; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (0, i) - in.getSample (0, i)));
            check (diff < 1.0e-6, "Desk: as inserted it changes nothing");

            p->prepareToPlay (96000.0, 256);
            auto at = [&] (double hz) { return fx::deskResponseForTest (*p, hz); };
            setP (*p, "hp", 100); setP (*p, "lp", 8000);
            check (std::abs (at (100) + 3.0) < 0.3 && std::abs (at (50) + 18.0) < 1.5 && std::abs (at (8000) + 3.0) < 0.5 && std::abs (at (16000) + 12.0) < 1.5,
                   "Desk: the high-pass falls 18 dB per octave (" + f1 (at (100)) + " dB at the corner, " + f1 (at (50)) + " dB an octave under), the low-pass 12 ("
                       + f1 (at (8000)) + " dB, " + f1 (at (16000)) + " dB)");
            setP (*p, "hp", 16); setP (*p, "lp", 22000);

            setP (*p, "lfGain", 10); setP (*p, "lfFreq", 100);
            const double shelf = at (15);
            setP (*p, "lfBell", 1);
            const double bell = at (15), bellTop = at (100);
            setP (*p, "lfGain", 0); setP (*p, "lfBell", 0);
            setP (*p, "hmGain", 12); setP (*p, "hmFreq", 3000);
            const double mid = at (3000);
            setP (*p, "hmGain", 0);
            check (std::abs (shelf - 10.0) < 0.6 && bell < 2.0 && std::abs (bellTop - 10.0) < 0.2 && std::abs (mid - 12.0) < 0.2,
                   "Desk: the low band is a shelf (" + f1 (shelf) + " dB at 15 Hz) or a bell (" + f1 (bell) + " dB there, " + f1 (bellTop) + " at 100 Hz); a mid band gives " + f1 (mid) + " dB");

            // dynamics
            p->prepareToPlay (rate, 256);
            setP (*p, "cRatio", 4); setP (*p, "cThr", -30); setP (*p, "cHard", 1);
            const double rise = level (*p, -6) - level (*p, -16);
            setP (*p, "cRatio", 20);
            const double wall = level (*p, -6) - level (*p, -16);
            check (std::abs (10.0 / rise - 4.0) < 0.2 && wall < 0.2, "Desk: the compressor measures " + f1 (10.0 / rise) + " : 1 at 4, and at the top of the knob 10 dB in gives " + f2 (wall) + " dB out");

            // attack is a rate: 20 dB in 30 ms, or in 3 ms fast
            setP (*p, "cRatio", 20); setP (*p, "cThr", -26);
            auto settle = [&]
            {
                auto step = loudThenQuiet (rate, -60, 0.2, -6, 0.4);
                auto o = run (*p, step, rate);
                const double settled = fd::gainToDb (o.getMagnitude (0, (int) (rate * 0.5), 480));
                for (int i = (int) (rate * 0.2); i < (int) (rate * 0.4); ++i)
                    if (fd::gainToDb (o.getMagnitude (0, i, 48)) <= settled + 1.0) return (i - (int) (rate * 0.2)) / rate * 1000.0;
                return -1.0;
            };
            const double normal = settle();
            setP (*p, "cFast", 1);
            const double quick = settle();
            setP (*p, "cFast", 0); setP (*p, "cRatio", 1);
            check (normal > 22.0 && normal < 34.0 && quick > 2.0 && quick < 4.5, "Desk: 20 dB of reduction arrives in " + f1 (normal) + " ms, or " + f1 (quick) + " ms fast");

            setP (*p, "gThr", -30); setP (*p, "gRange", 30); setP (*p, "gGate", 1);
            const double shut = level (*p, -50, 2.0) + 50.0, openLevel = level (*p, -10) + 10.0;
            setP (*p, "gGate", 0);
            const double expanded = level (*p, -40, 2.0) + 40.0;
            setP (*p, "gRange", 0);
            check (std::abs (shut + 30.0) < 0.5 && std::abs (openLevel) < 0.05 && std::abs (expanded + 10.0) < 0.5,
                   "Desk: the gate shuts by its range (" + f1 (shut) + " dB) and opens fully; the expander takes " + f1 (-expanded) + " dB from a signal 10 dB under its threshold");

            setP (*p, "cRatio", 4); setP (*p, "cThr", -30); setP (*p, "lfGain", 12); setP (*p, "lfFreq", 200);
            auto bass = sine (60, 0.25f, rate, 1.0);
            const double eqFirst = rmsDb (run (*p, bass, rate), 0, 30000, 47000);
            setP (*p, "dynFirst", 1);
            const double dynFirst = rmsDb (run (*p, bass, rate), 0, 30000, 47000);
            check (dynFirst - eqFirst > 5.0, "Desk: the order matters: a 12 dB bass boost after the compressor leaves " + f1 (dynFirst - eqFirst) + " dB more than the same boost before it");
        }
    }

    //==============================================================================
    /** For a set of processors: 32-bit and 64-bit agree, the reported latency is the measured one, every preset loads and plays. */
    inline void common (const std::vector<const char*>& ids, const juce::String& what, int minPresets, const juce::StringArray& allPass = {})
    {
        const double rate = 48000.0;

        // program: tones in bursts, different on each side
        juce::AudioBuffer<float> program (2, (int) (rate * 1.5));
        for (int i = 0; i < program.getNumSamples(); ++i)
        {
            const double t = i / rate, env = 0.15 + 0.8 * (((i / 4800) % 3) == 0 ? 1.0 : 0.2);
            program.setSample (0, i, (float) (env * (0.6 * std::sin (2 * fd::pi * 220 * t) + 0.3 * std::sin (2 * fd::pi * 3100 * t))));
            program.setSample (1, i, (float) (env * (0.5 * std::sin (2 * fd::pi * 330 * t + 1.0) + 0.3 * std::sin (2 * fd::pi * 5200 * t))));
        }

        juce::StringArray precision, latency, presets;
        int presetCount = 0;
        for (auto* id : ids)
        {
            auto p = make (id);
            if (p == nullptr) { precision.add (juce::String (id) + " missing"); continue; }
            if (juce::String (id) == "dyn.compressor") { setP (*p, "look", 5); setP (*p, "thr", -24); }
            if (juce::String (id) == "dyn.limiter") setP (*p, "gain", 9);
            if (juce::String (id) == "strip.desk") { setP (*p, "cRatio", 4); setP (*p, "cThr", -24); setP (*p, "lfGain", 4); setP (*p, "gRange", 12); setP (*p, "gThr", -20); }
            if (juce::String (id) == "eq.passive") { setP (*p, "lowBoost", 5); setP (*p, "highBoost", 4); }
            if (juce::String (id) == "master.multiband") { setP (*p, "t1", -24); setP (*p, "t3", -30); setP (*p, "g4", 3); }
            if (juce::String (id) == "master.imager") { setP (*p, "w1", 0); setP (*p, "w4", 150); }
            if (juce::String (id) == "master.exciter") { setP (*p, "a2", 60); setP (*p, "a4", 40); }

            // 32-bit and 64-bit: the same arithmetic, the same result to 32-bit accuracy
            auto f = run (*p, program, rate);
            p->reset();
            auto d = runD (*p, program, rate);
            double diff = 0, peak = 0;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < f.getNumSamples(); ++i) { diff = juce::jmax (diff, std::abs ((double) f.getSample (c, i) - d.getSample (c, i))); peak = juce::jmax (peak, std::abs (d.getSample (c, i))); }
            if (! p->supportsDoublePrecisionProcessing() || diff > peak * 2.0e-6 || peak < 0.01)
                precision.add (p->info.name + " (" + juce::String (fd::gainToDb (diff / juce::jmax (1e-12, peak)), 0) + " dB)");

            // latency: where an impulse comes out is where the processor says it will
            auto q = make (id);
            if (juce::String (id) == "dyn.compressor") setP (*q, "look", 7.5f);
            if (juce::String (id) == "fx.echo") setP (*q, "mix", 0);
            auto imp = impulse (rate, 0.25, 1000);
            imp.applyGain (0.25f);
            auto out = run (*q, imp, rate);
            int measured = peakIndex (out, 0, 0, out.getNumSamples()) - 1000;
            if (allPass.contains (id))          // a crossover's all-pass spreads an impulse without delaying it: latency is where the output begins
                for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 1.0e-7f) { measured = i - 1000; break; }
            if (measured != q->getLatencySamples()) latency.add (q->info.name + " (says " + juce::String (q->getLatencySamples()) + ", is " + juce::String (measured) + ")");

            // every preset loads, runs and gives sound
            for (auto& pr : q->factoryPresets())
            {
                ++presetCount;
                q->applyPreset (pr);
                auto o = run (*q, program, rate);
                bool fine = o.getMagnitude (0, o.getNumSamples()) > 0.01f && o.getMagnitude (0, o.getNumSamples()) < 8.0f;
                for (int i = 0; i < o.getNumSamples(); i += 11) fine = fine && std::isfinite (o.getSample (0, i));
                for (auto& [name, value] : pr.values)
                    if (q->apvts.getParameter (name) == nullptr) { fine = false; break; }
                if (! fine) presets.add (q->info.name + ": " + pr.name);
            }
        }
        check (precision.isEmpty(), what + ": all " + juce::String ((int) ids.size()) + " render in 64-bit, and their 32-bit result agrees to 32-bit accuracy" + (precision.isEmpty() ? juce::String() : ": " + precision.joinIntoString (", ")));
        check (latency.isEmpty(), what + ": the latency each reports is the latency measured with an impulse" + (latency.isEmpty() ? juce::String() : ": " + latency.joinIntoString (", ")));
        check (presets.isEmpty() && presetCount >= minPresets, what + ": all " + juce::String (presetCount) + " presets load, name only parameters that exist, and play" + (presets.isEmpty() ? juce::String() : ": " + presets.joinIntoString (", ")));

    }

    inline void slidingMin()
    {
        // the sliding minimum the limiters stand on keeps working when its sample counter wraps
        {
            fd::SlidingMin s; s.prepare (64);
            s.index = 0xffffffffu - 300u;
            juce::Random rng (7);
            std::vector<double> seen;
            bool ok = true;
            for (int i = 0; i < 1000; ++i)
            {
                const double v = rng.nextDouble();
                seen.push_back (v);
                double m = 1.0;
                for (int k = juce::jmax (0, (int) seen.size() - 64); k < (int) seen.size(); ++k) m = juce::jmin (m, seen[(size_t) k]);
                ok = ok && s.push (v) == m;
            }
            check (ok, "Limiters: the sliding minimum is right across the wrap of its sample counter (every 12 hours at 48 kHz)");
        }
    }

    inline void tests()
    {
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        modern();
        vintage();
        common ({ "dyn.compressor", "dyn.limiter", "fx.echo", "dyn.bridge", "dyn.valve", "dyn.opto", "eq.passive", "strip.desk" }, "New processors", 40);
        slidingMin();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
}

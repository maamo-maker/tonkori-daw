// Group 116's reference loops and measurements (lane B, Build 57 presets): the dynamics presets' intent, measured.
// Included by EngineSelfTest.cpp through PresetsDynamicsTests.inc (group 116). Signals are made here, at 48 kHz, so every machine
// measures the same audio: drums, a voice with sibilants, a bass line, a mix, dialogue with pauses, and single hits.

namespace presetdyn
{
    using Buffer = std::vector<std::vector<double>>;          // [channel][sample], stereo
    constexpr double rate = 48000.0;
    constexpr double pi = 3.14159265358979323846;

    inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
    inline double gainToDb (double g)  { return g > 1.0e-12 ? 20.0 * std::log10 (g) : -240.0; }

    /** A seeded random generator, the same on every machine (not std's distributions, which differ). */
    struct Rng
    {
        uint64_t s;
        explicit Rng (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 1) {}
        double next()  { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double) (s >> 11) * (1.0 / 9007199254740992.0); }
        double bi()    { return next() * 2.0 - 1.0; }
    };

    /** One-pole low-pass / high-pass in place (for shaping noise). */
    inline void onePole (std::vector<double>& x, double fc, bool highPass)
    {
        const double a = std::exp (-2.0 * pi * fc / rate);
        double z = 0;
        for (auto& v : x) { z = (1.0 - a) * v + a * z; v = highPass ? v - z : z; }
    }

    /** A biquad band-pass (RBJ, constant 0 dB peak) in place. */
    inline void bandPass (std::vector<double>& x, double f0, double q)
    {
        const double w = 2.0 * pi * f0 / rate, alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
        const double b0 = alpha, b2 = -alpha, a0 = 1.0 + alpha, a1 = -2.0 * c, a2 = 1.0 - alpha;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : x)
        {
            const double y = (b0 * v + b2 * x2 - a1 * y1 - a2 * y2) / a0;
            x2 = x1; x1 = v; y2 = y1; y1 = y; v = y;
        }
    }

    inline Buffer stereo (const std::vector<double>& m) { return { m, m }; }

    inline double rmsDb (const Buffer& b, size_t from, size_t to)
    {
        double s = 0; size_t n = 0;
        for (auto& c : b) for (size_t i = from; i < std::min (to, c.size()); ++i) { s += c[i] * c[i]; ++n; }
        return n > 0 ? gainToDb (std::sqrt (s / (double) n)) : -240.0;
    }

    inline double peakDb (const Buffer& b, size_t from = 0, size_t to = SIZE_MAX)
    {
        double p = 0;
        for (auto& c : b) { const size_t end = std::min (to, c.size()); for (size_t i = from; i < end; ++i) p = std::max (p, std::abs (c[i])); }
        return gainToDb (p);
    }

    /** True peak as BS.1770 measures it: 4 times oversampled (a 48-tap windowed-sinc interpolator per phase). */
    inline double truePeakDb (const Buffer& b)
    {
        constexpr int taps = 12;                                   // each side
        double peak = 0;
        for (auto& c : b)
            for (size_t i = 0; i < c.size(); ++i)
            {
                peak = std::max (peak, std::abs (c[i]));
                for (int ph = 1; ph < 4; ++ph)
                {
                    const double frac = ph / 4.0;
                    double v = 0;
                    for (int k = -taps + 1; k <= taps; ++k)
                    {
                        const long j = (long) i + k;
                        if (j < 0 || j >= (long) c.size()) continue;
                        const double t = frac - k, sinc = std::sin (pi * t) / (pi * t);
                        const double win = 0.5 + 0.5 * std::cos (pi * t / (taps + 0.5));
                        v += c[(size_t) j] * sinc * win;
                    }
                    peak = std::max (peak, std::abs (v));
                }
            }
        return gainToDb (peak);
    }

    //==============================================================================
    // the loops (all 8 s unless noted), levels as tracks are commonly gain-staged: peaks near -6 dBFS, RMS near -18 dBFS

    /** Drums at 120 bpm: kick on 1 and 3, snare on 2 and 4, closed hats on the eighths, ghost notes; peaks near -4 dBFS. */
    inline Buffer drums (double seconds = 8.0)
    {
        const size_t n = (size_t) (seconds * rate);
        std::vector<double> m (n, 0.0);
        Rng rng (116);
        const double beat = 0.5;
        auto addHit = [&] (double at, auto&& shape, double length)
        {
            const size_t s0 = (size_t) (at * rate), len = (size_t) (length * rate);
            for (size_t i = 0; i < len && s0 + i < n; ++i) m[s0 + i] += shape ((double) i / rate);
        };
        for (int b = 0; b < (int) (seconds / beat); ++b)
        {
            const double t = b * beat;
            if (b % 2 == 0)                                            // kick: a falling sine with a click
                addHit (t, [] (double s) { const double f = 50.0 + 90.0 * std::exp (-s / 0.03);
                                           return 0.62 * std::exp (-s / 0.18) * std::sin (2.0 * pi * f * s) + (s < 0.002 ? 0.25 * (1.0 - s / 0.002) : 0.0); }, 0.6);
            else                                                       // snare: a tone and a noise burst
            {
                std::vector<double> nz ((size_t) (0.35 * rate));
                for (auto& v : nz) v = rng.bi();
                onePole (nz, 1200.0, true);
                addHit (t, [&nz] (double s) { const size_t i = (size_t) (s * rate);
                                              return 0.30 * std::exp (-s / 0.06) * std::sin (2.0 * pi * 190.0 * s) + 0.42 * std::exp (-s / 0.09) * nz[std::min (i, nz.size() - 1)]; }, 0.35);
            }
            for (int h = 0; h < 2; ++h)                                // closed hats
            {
                std::vector<double> nz ((size_t) (0.05 * rate));
                for (auto& v : nz) v = rng.bi();
                onePole (nz, 7000.0, true);
                const double lvl = h == 0 ? 0.16 : 0.09;
                addHit (t + h * beat / 2.0, [&nz, lvl] (double s) { return lvl * std::exp (-s / 0.012) * nz[std::min ((size_t) (s * rate), nz.size() - 1)]; }, 0.05);
            }
            if (b % 4 == 3)                                            // a ghost note before the next bar
            {
                std::vector<double> nz ((size_t) (0.2 * rate));
                for (auto& v : nz) v = rng.bi();
                onePole (nz, 1200.0, true);
                addHit (t + 0.375, [&nz] (double s) { return 0.10 * std::exp (-s / 0.05) * nz[std::min ((size_t) (s * rate), nz.size() - 1)]; }, 0.2);
            }
        }
        return stereo (m);
    }

    /** A voice: a voiced tone (100-300 Hz with harmonics to 4 kHz) in syllables that vary over 14 dB, and sibilant
        bursts (noise centred on 6.5 kHz) at word starts; the voiced part near -18 dBFS RMS. */
    inline Buffer voice (double seconds = 8.0, double sibilantHz = 6500.0, bool pauses = false)
    {
        const size_t n = (size_t) (seconds * rate);
        std::vector<double> m (n, 0.0), ess (n, 0.0);
        Rng rng (6);
        for (auto& v : ess) v = rng.bi();
        bandPass (ess, sibilantHz, 1.4);
        double t = 0.05;
        int word = 0;
        while (t < seconds - 0.4)
        {
            const double syl = 0.12 + 0.18 * rng.next(), lvlDb = -14.0 * rng.next(), f0 = 120.0 + 140.0 * rng.next();
            const bool sibilant = word % 3 == 0;
            const size_t s0 = (size_t) (t * rate);
            if (sibilant)                                              // an ess of 70 ms before the syllable
            {
                const size_t len = (size_t) (0.07 * rate);
                for (size_t i = 0; i < len && s0 + i < n; ++i)
                {
                    const double e = std::sin (pi * (double) i / (double) len);
                    m[s0 + i] += 0.55 * e * ess[s0 + i];
                }
                t += 0.07;
            }
            const size_t v0 = (size_t) (t * rate), len = (size_t) (syl * rate);
            const double g = 0.32 * dbToGain (lvlDb);
            for (size_t i = 0; i < len && v0 + i < n; ++i)
            {
                const double s = (double) i / rate, env = std::sin (pi * (double) i / (double) len);
                double v = 0;
                for (int h = 1; h * f0 < 4000.0; ++h) v += std::sin (2.0 * pi * h * f0 * s) / h;
                m[v0 + i] += g * env * v;
            }
            t += syl + 0.03 + 0.05 * rng.next();
            if (++word % 6 == 0) t += pauses ? 0.9 : 0.15;
        }
        if (pauses)                                                    // room tone, -62 dBFS, through the whole take
        {
            Rng r2 (62);
            std::vector<double> room (n);
            for (auto& v : room) v = r2.bi();
            onePole (room, 400.0, false);
            const double g = dbToGain (-62.0) / 0.35;
            for (size_t i = 0; i < n; ++i) m[i] += g * room[i];
        }
        return stereo (m);
    }

    /** A bass line: eighth notes, 41-98 Hz, a rounded saw, levels varying over 10 dB; near -16 dBFS RMS. */
    inline Buffer bass (double seconds = 8.0)
    {
        const size_t n = (size_t) (seconds * rate);
        std::vector<double> m (n, 0.0);
        Rng rng (41);
        const double notes[] { 41.2, 55.0, 61.7, 73.4, 82.4, 98.0 };
        for (double t = 0; t < seconds - 0.25; t += 0.25)
        {
            const double f = notes[(size_t) (rng.next() * 5.999)], g = 0.42 * dbToGain (-10.0 * rng.next());
            const size_t s0 = (size_t) (t * rate), len = (size_t) (0.24 * rate);
            for (size_t i = 0; i < len && s0 + i < n; ++i)
            {
                const double s = (double) i / rate, env = std::min (1.0, s / 0.004) * std::exp (-s / 0.35) * std::min (1.0, (0.24 - s) / 0.01);
                double v = 0;
                for (int h = 1; h <= 12; ++h) v += std::sin (2.0 * pi * h * f * s) / h * (h == 1 ? 1.0 : 0.6);
                m[s0 + i] += g * env * v;
            }
        }
        return stereo (m);
    }

    /** A mix: the drums, the bass and the voice together, then a quieter bridge (2 s at -10 dB) so a bus compressor
        has passages under its threshold; near -14 dBFS RMS in the loud part. */
    inline Buffer mix (double seconds = 10.0)
    {
        auto d = drums (seconds), b = bass (seconds), v = voice (seconds);
        Buffer out (2, std::vector<double> ((size_t) (seconds * rate), 0.0));
        const size_t quietFrom = (size_t) (6.0 * rate), quietTo = (size_t) (8.0 * rate);
        for (int c = 0; c < 2; ++c)
            for (size_t i = 0; i < out[0].size(); ++i)
            {
                const double side = c == 0 ? 0.9 : 1.1;           // a little width
                double s = 0.85 * d[(size_t) c][i] + 0.8 * b[(size_t) c][i] + side * 0.9 * v[(size_t) c][i];
                if (i >= quietFrom && i < quietTo) s *= dbToGain (-10.0);
                out[(size_t) c][i] = s;
            }
        return out;
    }

    /** Dialogue: the voice with pauses and room tone under it. */
    inline Buffer dialogue (double seconds = 10.0) { return voice (seconds, 5200.0, true); }

    /** Single hits for the attack test: a snare-like hit every 0.5 s, nothing else; peaks near -6 dBFS. */
    inline Buffer hits (double seconds = 4.0)
    {
        const size_t n = (size_t) (seconds * rate);
        std::vector<double> m (n, 0.0);
        Rng rng (9);
        for (double t = 0.1; t < seconds - 0.4; t += 0.5)
        {
            const size_t s0 = (size_t) (t * rate);
            for (size_t i = 0; i < (size_t) (0.4 * rate) && s0 + i < n; ++i)
            {
                const double s = (double) i / rate;
                m[s0 + i] = 0.5 * (std::exp (-s / 0.004) * rng.bi() + 0.6 * std::exp (-s / 0.12) * std::sin (2.0 * pi * 180.0 * s));
            }
        }
        return stereo (m);
    }

    /** A close drum mic with spill, for gates: a tight hit (peaks near -6 dBFS, its body gone in about 150 ms) every
        0.75 s from 0.1 s, over steady spill from the rest of the kit (noise above 1 kHz, -50 dBFS RMS). */
    constexpr double spillPeriod = 0.75;
    inline Buffer spill (double seconds = 6.0)
    {
        const size_t n = (size_t) (seconds * rate);
        std::vector<double> m (n, 0.0), bleed (n);
        Rng rng (12), r2 (13);
        for (auto& v : bleed) v = r2.bi();
        onePole (bleed, 1000.0, true);
        const double bleedGain = dbToGain (-50.0) / std::max (1.0e-9, dbToGain (rmsDb (stereo (bleed), 0, n)));
        for (size_t i = 0; i < n; ++i) m[i] = bleedGain * bleed[i];
        for (double t = 0.1; t < seconds - 0.4; t += spillPeriod)
        {
            const size_t s0 = (size_t) (t * rate);
            for (size_t i = 0; i < (size_t) (0.3 * rate) && s0 + i < n; ++i)
            {
                const double s = (double) i / rate;
                m[s0 + i] += 0.5 * (std::exp (-s / 0.004) * rng.bi() + 0.6 * std::exp (-s / 0.05) * std::sin (2.0 * pi * 180.0 * s));
            }
        }
        return stereo (m);
    }

    //==============================================================================
    /** Runs a processor as a host would: double precision where it supports it, float otherwise; the output moved back
        by the processor's reported latency so it lines up with the input. With a key, the processor's key input (its
        second input bus) is switched on and fed. */
    inline Buffer run (tonkori::fx::Processor& p, const Buffer& in, const Buffer* key = nullptr, int block = 512)
    {
        if (key != nullptr && p.getBusCount (true) > 1)
        {
            auto layout = p.getBusesLayout();
            layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            p.setBusesLayout (layout);
        }
        const int keyCh = key != nullptr && p.getBusCount (true) > 1 ? 2 : 0;
        p.setRateAndBufferSizeDetails (rate, block);
        const bool dbl = p.supportsDoublePrecisionProcessing();
        p.setProcessingPrecision (dbl ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
        p.prepareToPlay (rate, block);
        const int latency = std::max (0, p.getLatencySamples());
        const int n = (int) in[0].size();
        Buffer padded (2 + (size_t) keyCh, std::vector<double> ((size_t) (n + latency), 0.0));
        for (int c = 0; c < 2; ++c) std::copy (in[(size_t) c].begin(), in[(size_t) c].end(), padded[(size_t) c].begin());
        for (int c = 0; c < keyCh; ++c)
            std::copy ((*key)[(size_t) c].begin(), (*key)[(size_t) c].begin() + std::min ((*key)[(size_t) c].size(), (size_t) n), padded[(size_t) (2 + c)].begin());
        const int chans = 2 + keyCh;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> fb (chans, block);
        for (int i = 0; i < n + latency; i += block)
        {
            const int m = std::min (block, n + latency - i);
            if (dbl)
            {
                double* ptr[4] { padded[0].data() + i, padded[1].data() + i, keyCh > 0 ? padded[2].data() + i : nullptr, keyCh > 0 ? padded[3].data() + i : nullptr };
                juce::AudioBuffer<double> b (ptr, chans, m);
                p.processBlock (b, midi);
            }
            else
            {
                fb.setSize (chans, m, false, false, true);
                for (int c = 0; c < chans; ++c) for (int k = 0; k < m; ++k) fb.setSample (c, k, (float) padded[(size_t) c][(size_t) (i + k)]);
                p.processBlock (fb, midi);
                for (int c = 0; c < 2; ++c) for (int k = 0; k < m; ++k) padded[(size_t) c][(size_t) (i + k)] = fb.getSample (c, k);
            }
        }
        Buffer out (2);
        for (int c = 0; c < 2; ++c) out[(size_t) c].assign (padded[(size_t) c].begin() + latency, padded[(size_t) c].begin() + latency + n);
        return out;
    }

    inline Buffer scaled (const Buffer& b, double db)
    {
        Buffer o = b;
        const double g = dbToGain (db);
        for (auto& c : o) for (auto& v : c) v *= g;
        return o;
    }

    //==============================================================================
    // measurements

    /** Level per 20 ms window, dB RMS over both channels. */
    inline std::vector<double> windows (const Buffer& b, double ms = 20.0)
    {
        const size_t w = (size_t) (ms * 0.001 * rate);
        std::vector<double> out;
        for (size_t i = 0; i + w <= b[0].size(); i += w) out.push_back (rmsDb (b, i, i + w));
        return out;
    }

    struct Reduction { double mean = 0, peak = 0, staticGain = 0; };

    /** Gain reduction from the audio: the output's gain over the input's per 20 ms window; the static gain (make-up,
        input and output trims) is the 98th percentile of the gains windows above -70 dBFS saw, where nothing was reduced. The mean
        is over windows within 18 dB of the loudest; the peak is their 95th percentile. */
    inline Reduction reduction (const Buffer& in, const Buffer& out)
    {
        const auto a = windows (in), b = windows (out);
        double loudest = -240.0;
        for (auto v : a) loudest = std::max (loudest, v);
        std::vector<double> gains;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) if (a[i] > -70.0) gains.push_back (b[i] - a[i]);
        if (gains.empty()) return {};
        std::sort (gains.begin(), gains.end());
        const double staticGain = gains[(size_t) (0.98 * (double) (gains.size() - 1))];      // the 98th percentile: what was not reduced
        std::vector<double> gr;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i)
            if (a[i] > loudest - 18.0) gr.push_back (staticGain - (b[i] - a[i]));
        Reduction r;
        r.staticGain = staticGain;
        if (gr.empty()) return r;
        double s = 0; for (auto g : gr) s += g;
        r.mean = s / (double) gr.size();
        std::sort (gr.begin(), gr.end());
        r.peak = gr[(size_t) (0.95 * (double) (gr.size() - 1))];
        return r;
    }

    /** The attack test: for each hit, the output's level in its first 3 ms against the level 30-60 ms in, less the
        same for the input, averaged (dB). Positive: the front passes or grows against the body (slow attack, transient
        up); negative: the front is caught (fast attack, transient down). */
    inline double frontAgainstBody (const Buffer& in, const Buffer& out, double period = 0.5)
    {
        double sum = 0; int count = 0;
        for (double t = 0.1; t < (double) in[0].size() / rate - 0.4; t += period)
        {
            const size_t s0 = (size_t) (t * rate);
            auto fb = [s0] (const Buffer& x) { return rmsDb (x, s0, s0 + (size_t) (0.003 * rate)) - rmsDb (x, s0 + (size_t) (0.03 * rate), s0 + (size_t) (0.06 * rate)); };
            sum += fb (out) - fb (in);
            ++count;
        }
        return count > 0 ? sum / count : 0.0;
    }

    /** The tail test: the output's level 120-300 ms after each hit against its first 20 ms, less the same for the
        input (dB). Negative: a shorter tail; positive: a longer one. */
    inline double tailAgainstFront (const Buffer& in, const Buffer& out, double period = 0.5)
    {
        double sum = 0; int count = 0;
        for (double t = 0.1; t < (double) in[0].size() / rate - 0.4; t += period)
        {
            const size_t s0 = (size_t) (t * rate);
            auto tf = [s0] (const Buffer& x) { return rmsDb (x, s0 + (size_t) (0.12 * rate), s0 + (size_t) (0.3 * rate)) - rmsDb (x, s0, s0 + (size_t) (0.02 * rate)); };
            sum += tf (out) - tf (in);
            ++count;
        }
        return count > 0 ? sum / count : 0.0;
    }

    /** A band's level (dB) through a band-pass at f0 (Q 2), over the given sample spans. */
    inline double bandDb (const Buffer& b, double f0, const std::vector<std::pair<size_t, size_t>>& spans)
    {
        Buffer f = b;
        for (auto& c : f) bandPass (c, f0, 2.0);
        double s = 0; size_t n = 0;
        for (auto& c : f) for (auto [a, z] : spans) for (size_t i = a; i < std::min (z, c.size()); ++i) { s += c[i] * c[i]; ++n; }
        return n > 0 ? gainToDb (std::sqrt (s / (double) n)) : -240.0;
    }

    /** The voice's sibilant and voiced spans: windows whose 6.5 kHz band is strong (esses) or weak (vowels). */
    inline void voiceSpans (const Buffer& in, double essHz, std::vector<std::pair<size_t, size_t>>& esses, std::vector<std::pair<size_t, size_t>>& vowels)
    {
        Buffer hi = in, lo = in;
        for (auto& c : hi) bandPass (c, essHz, 2.0);
        for (auto& c : lo) onePole (c, 1500.0, false);
        const size_t w = (size_t) (0.01 * rate);
        for (size_t i = 0; i + w <= in[0].size(); i += w)
        {
            const double h = rmsDb (hi, i, i + w), l = rmsDb (lo, i, i + w);
            if (h > -40.0 && h > l + 6.0) esses.push_back ({ i, i + w });
            else if (l > -36.0 && h < l - 12.0) vowels.push_back ({ i, i + w });
        }
    }
}

// Stem separation benchmark: a known multitrack (real drums, guitar and synth recordings from the engine's and
// JUCE's example resources; a synthesised bass, voice and piano), mixed, separated, and each stem measured
// against its source. TonkoriSelfTest --stem-bench <models folder> [fast|best] [seconds]

#include "../src/stems/Separator.h"

namespace stembench
{
    inline juce::AudioBuffer<float> readFile (const juce::File& f, double& rate)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        rate = r->sampleRate;
        return b;
    }

    /** A file looped (and resampled with the 140 dB converter) to n samples of stereo at 44.1 kHz. */
    inline juce::AudioBuffer<float> loopFile (const juce::File& f, int n)
    {
        double rate = 44100.0;
        auto b = readFile (f, rate);
        juce::AudioBuffer<float> out (2, n);
        out.clear();
        if (b.getNumSamples() == 0) return out;
        if (std::abs (rate - 44100.0) > 0.5)
        {
            tonkori::src::Resampler r;
            r.prepare ((int) rate, 44100, b.getNumChannels());
            std::vector<std::vector<float>> o;
            std::vector<const float*> p;
            for (int c = 0; c < b.getNumChannels(); ++c) p.push_back (b.getReadPointer (c));
            r.process (p.data(), b.getNumSamples(), o);
            r.finish (o);
            juce::AudioBuffer<float> rb (b.getNumChannels(), (int) o[0].size());
            for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < rb.getNumSamples(); ++i) rb.setSample (c, i, o[(size_t) c][(size_t) i]);
            b = rb;
        }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) out.setSample (c, i, b.getSample (juce::jmin (c, b.getNumChannels() - 1), i % b.getNumSamples()));
        return out;
    }

    inline void normalise (juce::AudioBuffer<float>& b, double rmsDb)
    {
        double s = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) s += (double) b.getSample (c, i) * b.getSample (c, i);
        const double rms = std::sqrt (s / (b.getNumChannels() * (double) b.getNumSamples()) + 1e-30);
        b.applyGain ((float) (juce::Decibels::decibelsToGain (rmsDb) / rms));
    }

    inline juce::AudioBuffer<float> bass (int n)
    {
        juce::AudioBuffer<float> b (2, n);
        const double fs = 44100.0, beat = 0.5;          // 120 bpm, eighths
        const int line[] = { 28, 28, 40, 28, 33, 33, 45, 33, 38, 38, 50, 38, 31, 31, 43, 35 };
        double phase = 0, lp = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const int k = (int) (t / (beat * 0.5));
            const double tin = t - k * beat * 0.5;
            const double f = 440.0 * std::pow (2.0, (line[k % 16] - 69) / 12.0);
            phase += f / fs; phase -= std::floor (phase);
            const double saw = 2.0 * phase - 1.0;
            const double env = std::exp (-tin * 5.0) * juce::jmin (1.0, tin / 0.004);
            const double cutoff = 300.0 + 1500.0 * std::exp (-tin * 12.0);
            const double a = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cutoff / fs);
            lp += a * (saw * env - lp);
            b.setSample (0, i, (float) lp); b.setSample (1, i, (float) lp);
        }
        return b;
    }

    inline juce::AudioBuffer<float> piano (int n)
    {
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        const double fs = 44100.0;
        const std::vector<std::vector<int>> chords { { 64, 67, 71 }, { 64, 69, 72 }, { 62, 66, 69 }, { 62, 67, 71 } };
        for (int bar = 0; bar * 2.0 < n / fs; ++bar)
            for (int note : chords[(size_t) bar % 4])
                for (double hit : { 0.0, 0.75, 1.5 })
                {
                    const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0), B = 0.0004;
                    const int s0 = (int) ((bar * 2.0 + hit) * fs);
                    for (int i = s0; i < juce::jmin (n, s0 + (int) (1.5 * fs)); ++i)
                    {
                        const double t = (i - s0) / fs;
                        double v = 0;
                        for (int h = 1; h <= 12; ++h)
                        {
                            const double fh = f0 * h * std::sqrt (1.0 + B * h * h);
                            if (fh > 16000) break;
                            v += std::sin (2.0 * juce::MathConstants<double>::pi * fh * t) * std::exp (-t * (1.5 + 0.6 * h)) / h;
                        }
                        v *= juce::jmin (1.0, t / 0.002);
                        b.addSample (0, i, (float) (v * 0.9)); b.addSample (1, i, (float) (v * 1.1));
                    }
                }
        return b;
    }

    inline juce::AudioBuffer<float> voice (int n)
    {
        std::vector<notetest::SynthNote> line;
        const int mel[] = { 67, 69, 71, 72, 71, 69, 67, 64 };
        for (int k = 0; k * 1.0 < n / 44100.0 - 0.6; ++k)
            line.push_back ({ k * 1.0 + 0.1, k * 1.0 + 0.9, (double) mel[k % 8], 45, 5.6, 0, k % 3 == 0 ? -80.0 : 0.0 });
        auto m = notetest::voice (44100.0, line, n / 44100.0);
        juce::AudioBuffer<float> b (2, n);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, m, 0, 0, juce::jmin (n, m.getNumSamples()));
        return b;
    }

    inline double sdr (const juce::AudioBuffer<float>& ref, const juce::AudioBuffer<float>& est)
    {
        double s = 0, e = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < juce::jmin (ref.getNumSamples(), est.getNumSamples()); ++i)
            {
                const double r = ref.getSample (c, i), d = r - est.getSample (c, i);
                s += r * r; e += d * d;
            }
        return 10.0 * std::log10 ((s + 1e-12) / (e + 1e-12));
    }

    /** Target, interference and artefacts by least squares on the true stems (BSS Eval's split, with gains only):
        SIR is how far the other stems' bleed sits below the target, SAR how far the separator's own artefacts do. */
    struct Split { double sdr, sir, sar; };
    inline Split split (const std::vector<juce::AudioBuffer<float>>& truth, size_t j, const juce::AudioBuffer<float>& est)
    {
        const size_t J = truth.size();
        const int n = est.getNumSamples();
        // normal equations G a = b, G_kl = <s_k, s_l>, b_k = <s_k, est>
        std::vector<double> G (J * J, 0.0), b (J, 0.0);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const double e = est.getSample (c, i);
                for (size_t k = 0; k < J; ++k)
                {
                    const double sk = truth[k].getSample (c, i);
                    b[k] += sk * e;
                    for (size_t l = k; l < J; ++l) G[k * J + l] += sk * truth[l].getSample (c, i);
                }
            }
        for (size_t k = 0; k < J; ++k) for (size_t l = 0; l < k; ++l) G[k * J + l] = G[l * J + k];
        // solve (Gaussian elimination, small)
        std::vector<double> A = G, x = b;
        for (size_t p = 0; p < J; ++p)
        {
            size_t piv = p;
            for (size_t r = p + 1; r < J; ++r) if (std::abs (A[r * J + p]) > std::abs (A[piv * J + p])) piv = r;
            for (size_t c = 0; c < J; ++c) std::swap (A[p * J + c], A[piv * J + c]);
            std::swap (x[p], x[piv]);
            for (size_t r = p + 1; r < J; ++r)
            {
                const double f = A[r * J + p] / (A[p * J + p] + 1e-30);
                for (size_t c = p; c < J; ++c) A[r * J + c] -= f * A[p * J + c];
                x[r] -= f * x[p];
            }
        }
        std::vector<double> a (J, 0.0);
        for (size_t p = J; p-- > 0;)
        {
            double s = x[p];
            for (size_t c = p + 1; c < J; ++c) s -= A[p * J + c] * a[c];
            a[p] = s / (A[p * J + p] + 1e-30);
        }
        double target = 0, interf = 0, artef = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const double t = a[j] * truth[j].getSample (c, i);
                double in = 0;
                for (size_t k = 0; k < J; ++k) if (k != j) in += a[k] * truth[k].getSample (c, i);
                const double ar = est.getSample (c, i) - t - in;
                target += t * t; interf += in * in; artef += ar * ar;
            }
        auto db = [] (double x, double y) { return 10.0 * std::log10 ((x + 1e-20) / (y + 1e-20)); };
        return { db (target, interf + artef), db (target, interf), db (target + interf, artef) };
    }

    /** A strummed acoustic-style guitar: Karplus-Strong strings (six, standard tuning) strumming G, C, D, Em,
        each string 12 ms after the last (down, then up), through a small body resonance. The earlier bench used a
        looped amp recording the 6-stem model does not hear as guitar; plucked strings are what it learned. */
    inline juce::AudioBuffer<float> guitarStrums (int n)
    {
        const double fs = 44100.0, beat = 60.0 / 100.0;
        // frets per chord, low E to high E (-1: not played)
        const int chords[4][6] = { { 3, 2, 0, 0, 0, 3 }, { -1, 3, 2, 0, 1, 0 }, { -1, -1, 0, 2, 3, 2 }, { 0, 2, 2, 0, 0, 0 } };
        const int open[6] = { 40, 45, 50, 55, 59, 64 };
        std::vector<double> out ((size_t) n, 0.0);
        juce::Random r (21);
        for (int strum = 0; ; ++strum)
        {
            const double t0 = strum * beat;              // a strum on every beat, the chord changes every bar
            if (t0 * fs >= n) break;
            const auto& ch = chords[(strum / 4) % 4];
            const bool down = strum % 2 == 0;
            for (int s = 0; s < 6; ++s)
            {
                const int string = down ? s : 5 - s;
                if (ch[string] < 0) continue;
                const double hz = 440.0 * std::pow (2.0, (open[string] + ch[string] - 69) / 12.0);
                const int L = juce::jmax (2, (int) std::lround (fs / hz));
                std::vector<double> line ((size_t) L);
                for (auto& v : line) v = r.nextDouble() * 2.0 - 1.0;
                const auto start = (juce::int64) ((t0 + 0.012 * s) * fs);
                const double amp = (down ? 0.9 : 0.6) * (0.8 + 0.2 * r.nextDouble());
                double prev = 0;
                for (juce::int64 i = start, k = 0; i < std::min<juce::int64> (n, start + (juce::int64) (beat * 1.8 * fs)); ++i, ++k)
                {
                    const size_t idx = (size_t) (k % L);
                    const double y = line[idx];
                    line[idx] = 0.996 * 0.5 * (y + prev);      // the string's loss: higher harmonics fade first
                    prev = y;
                    out[(size_t) i] += amp * y;
                }
            }
        }
        // the body: two resonances (about 100 and 220 Hz) under the strings, and a gentle top-end roll-off
        juce::IIRFilter b1, b2, lp;
        b1.setCoefficients (juce::IIRCoefficients::makeBandPass (fs, 100.0, 2.0));
        b2.setCoefficients (juce::IIRCoefficients::makeBandPass (fs, 220.0, 2.5));
        lp.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, 6000.0));
        juce::AudioBuffer<float> g (2, n);
        for (int i = 0; i < n; ++i)
        {
            const float x = (float) out[(size_t) i];
            const float y = lp.processSingleSampleRaw (x + 0.6f * b1.processSingleSampleRaw (x) + 0.4f * b2.processSingleSampleRaw (x));
            g.setSample (0, i, y);
            g.setSample (1, i, y * 0.92f);
        }
        return g;
    }

    struct Bench { juce::StringArray names; std::vector<juce::AudioBuffer<float>> truth; juce::AudioBuffer<float> mix; };

    inline Bench make (tonkori::stems::Quality q, double seconds, const juce::File& resources)
    {
        const int n = (int) (seconds * 44100.0);
        auto drums = loopFile (resources.getChildFile ("tracktion_engine/examples/DemoRunner/resources/drum_loop.wav"), n);
        auto guitar = guitarStrums (n);
        auto other = loopFile (resources.getChildFile ("tracktion_engine/examples/DemoRunner/resources/synth_loop.wav"), n);
        auto ba = bass (n), pi = piano (n), vo = voice (n);
        normalise (drums, -18); normalise (ba, -20); normalise (vo, -19); normalise (guitar, -24); normalise (pi, -24); normalise (other, -24);
        Bench b;
        if (q == tonkori::stems::Quality::fast)
        {
            juce::AudioBuffer<float> rest (2, n);
            rest.clear();
            for (auto* s : { &guitar, &pi, &other }) for (int c = 0; c < 2; ++c) rest.addFrom (c, 0, *s, c, 0, n);
            b.names = { "Drums", "Bass", "Vocals", "Other" };
            b.truth = { drums, ba, vo, rest };
        }
        else
        {
            b.names = { "Drums", "Bass", "Vocals", "Guitar", "Piano", "Other" };
            b.truth = { drums, ba, vo, guitar, pi, other };
        }
        b.mix.setSize (2, n);
        b.mix.clear();
        for (auto& t : b.truth) for (int c = 0; c < 2; ++c) b.mix.addFrom (c, 0, t, c, 0, n);
        return b;
    }

    inline int run (const juce::StringArray& args, int at)
    {
        const juce::File models (args[at + 1]);
        const auto q = args[at + 2] == "best" ? tonkori::stems::Quality::best : tonkori::stems::Quality::fast;
        const double seconds = args.size() > at + 3 ? args[at + 3].getDoubleValue() : 12.0;
        const auto resources = juce::File::getCurrentWorkingDirectory().getChildFile ("libs");
        auto b = make (q, seconds, resources);
        std::cout << "stem bench: " << (q == tonkori::stems::Quality::best ? "best" : "fast") << ", " << seconds << " s" << std::endl;
        auto res = tonkori::stems::separate (b.mix, 44100.0, q, models, [] (double p) { std::cout << "\r  " << juce::String (p * 100.0, 0) << " %   " << std::flush; return true; });
        std::cout << std::endl;
        if (res.error.isNotEmpty()) { std::cout << "error: " << res.error << std::endl; return 1; }
        std::cout << "  separated in " << juce::String (res.seconds, 1) << " s (" << juce::String (res.seconds / seconds, 2) << " x real time)" << std::endl;
        double sum = 0;
        for (int i = 0; i < b.names.size(); ++i)
        {
            const double v = sdr (b.truth[(size_t) i], res.audio[(size_t) i]);
            sum += v;
            std::cout << "  " << b.names[i].paddedRight (' ', 8) << " SDR " << juce::String (v, 2) << " dB" << std::endl;
        }
        std::cout << "  mean SDR " << juce::String (sum / b.names.size(), 2) << " dB" << std::endl;
        const auto out = juce::File ("/tmp/stem-bench");
        out.createDirectory();
        writeWav (out.getChildFile ("mix.wav"), b.mix, 44100.0, 32);
        for (int i = 0; i < b.names.size(); ++i)
        {
            writeWav (out.getChildFile (b.names[i] + " truth.wav"), b.truth[(size_t) i], 44100.0, 32);
            writeWav (out.getChildFile (b.names[i] + " est.wav"), res.audio[(size_t) i], 44100.0, 32);
        }
        return 0;
    }
}

#include "../src/stems/Purify.h"

namespace stembench
{
    /** TonkoriSelfTest --purify-bench <folder written by --stem-bench> <fast|best>: each purity, each stem's SDR. */
    inline int purifyRun (const juce::StringArray& args, int at)
    {
        const juce::File dir (args[at + 1]);
        const auto q = args[at + 2] == "best" ? tonkori::stems::Quality::best : tonkori::stems::Quality::fast;
        const auto names = tonkori::stems::stemNames (q);
        double rate = 44100;
        auto mix = readFile (dir.getChildFile ("mix.wav"), rate);
        std::vector<juce::AudioBuffer<float>> truth, est;
        for (auto& n : names) { truth.push_back (readFile (dir.getChildFile (n + " truth.wav"), rate)); est.push_back (readFile (dir.getChildFile (n + " est.wav"), rate)); }
        // the transform alone must give the signal back
        {
            namespace pu = tonkori::stems::purify;
            const auto x = pu::Source::of (mix);
            juce::AudioBuffer<float> back (2, mix.getNumSamples());
            back.clear();
            pu::Analyser in (16);
            pu::Synthesiser out (16);
            std::vector<pu::Bin> l ((size_t) 16 * pu::bins), r (l);
            pu::Bin* to[2] = { l.data(), r.data() };
            for (juce::int64 at = -pu::fftSize; at < mix.getNumSamples(); at += 16 * pu::hop)
            {
                in.next (x, 16, to);
                out.add (to, 16);
                for (int i = 0; i < 16 * pu::hop; ++i)
                    if (at + i >= 0 && at + i < mix.getNumSamples())
                        for (int ch = 0; ch < 2; ++ch) back.setSample (ch, (int) (at + i), out.audio (ch)[i]);
                out.taken (16);
            }
            std::cout << "  STFT round trip: SDR " << juce::String (sdr (mix, back), 1) << " dB" << std::endl;
        }
        juce::String header = "  mode         ";
        for (auto& n : names) header << n.paddedRight (' ', 22);
        std::cout << header << "residual   (SDR / SIR / SAR, dB)" << std::endl;
        for (bool remix : { false, true })
            for (double purity : { 0.0, 0.5, 1.0 })
                for (bool gate : { false, true })
                {
                    if (purity == 0.0 && (gate || remix)) continue;
                    auto stems = est;
                    juce::AudioBuffer<float> residual;
                    tonkori::stems::purify::Options o;
                    o.purity = purity;
                    o.gate = gate;
                    o.remix = remix;
                    tonkori::stems::purify::process (mix, stems, names, rate, o, residual);
                    juce::String line = juce::String ("  ") + (remix ? "mix " : "own ") + juce::String (purity, 2) + (gate ? " g  " : "    ");
                    for (size_t i = 0; i < stems.size(); ++i)
                    {
                        const auto sp = split (truth, i, stems[i]);
                        line << (juce::String (sp.sdr, 1) + "/" + juce::String (sp.sir, 1) + "/" + juce::String (sp.sar, 1)).paddedRight (' ', 22);
                    }
                    double re = 0, me = 0;
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < mix.getNumSamples(); ++i) { re += (double) residual.getSample (c, i) * residual.getSample (c, i); me += (double) mix.getSample (c, i) * mix.getSample (c, i); }
                    line << juce::String (10.0 * std::log10 (re / me + 1e-30), 1) << " dB";
                    std::cout << line << std::endl;
                }
        return 0;
    }
}

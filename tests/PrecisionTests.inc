// Included by EngineSelfTest.cpp. Main line, the owner's precision policy of 13 Dec (group 128), written before the
// audit's changes: "32-bit float buffers between processors. 64-bit for filter state and coefficients, feedback paths,
// oscillators, time counters and the mix-bus accumulator. Prove each choice with a null test: if float32's residue is
// below -140 dBFS, float stays."
//
// Each check runs the same work in 32-bit float and in 64-bit against an exact (long double) reference and reports the
// largest difference in dBFS. Where float32's residue is under -140 dBFS, float is enough; where it is over, the work
// is done in 64-bit in Tonkori, and the 64-bit version is shown to be under -140 dBFS. Where a class can be run on its
// own (the delay line, the binaural convolver) the test runs Tonkori's own code; where it can't (a meter's private
// coefficients) it runs the same filter at the same size and then checks the class declares 64-bit storage.
// docs/PRECISION.md has the audit table.
//
// Superseded in part, 16 Dec: the owner asked for "all 64 bit processing", "Whole engine, end to end". The buffers
// between processors and every gain ramp are now 64-bit as well (group 193 proves it on the running engine). The two
// checks below that once concluded "float stays" still measure what 32-bit would leave; their conclusion is now that
// 64-bit replaced it.

#include "../src/fx/dsp/Filters.h"
#include "../src/immersive/Binaural.h"

namespace precisiontest
{
    inline double dbfs (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-300)); }
    /** A residue as the report shows it: "exact" when there is none. */
    inline juce::String shown (double x) { return x == 0.0 ? juce::String ("exact (no difference)") : "off by " + juce::String (dbfs (x), 1) + " dBFS"; }

    template <typename T> struct Residue { double worst = 0; void add (T a, long double ref) { worst = std::max (worst, (double) std::abs ((long double) a - ref)); } };

    /** Deterministic test noise, -20 dBFS RMS-ish, with a 30 Hz tone under it: what stresses low filters. */
    inline std::vector<long double> signal (int n, double rate, unsigned seed)
    {
        std::vector<long double> x ((size_t) n);
        juce::Random r ((juce::int64) seed);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = 0.1L * (long double) (r.nextFloat() * 2.0f - 1.0f) + 0.25L * std::sin (2.0L * 3.14159265358979323846L * 30.0L * (long double) i / (long double) rate);
        return x;
    }

    /** RBJ high-pass, transposed direct form II, in T (coefficients and state). */
    template <typename T> struct HighPass
    {
        T b0, b1, b2, a1, a2, s1 = 0, s2 = 0;
        HighPass (double f, double rate, double q = 0.70710678118654752)
        {
            const long double w = 2.0L * 3.14159265358979323846L * (long double) f / (long double) rate;
            const long double alpha = std::sin (w) / (2.0L * (long double) q), cw = std::cos (w), a0 = 1.0L + alpha;
            b0 = (T) (((1.0L + cw) / 2.0L) / a0); b1 = (T) (-(1.0L + cw) / a0); b2 = b0;
            a1 = (T) ((-2.0L * cw) / a0); a2 = (T) ((1.0L - alpha) / a0);
        }
        T process (T x) { const T y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
    };

    inline juce::String source (const char* path) { return juce::File (TONKORI_SOURCE_DIR).getChildFile (path).loadFileAsString(); }

    /** The class at 'path' declares 'text' (its 64-bit storage), so the measured filter is the one that ships. */
    inline void declares (const char* path, const char* text, const juce::String& what)
    {
        check (source (path).contains (text), what + " (" + juce::String (path) + ")");
    }

    /** Interpolation by L through an N-tap Kaiser-windowed sinc, coefficients and sums in C, against long double:
        the true-peak meters', the DSD interpolators' and the resampler's filters at their own sizes. */
    template <typename C> double firResidue (int N, long double fc, long double beta, int L)
    {
        auto i0 = [] (long double x) { long double sum = 1, t = 1; for (int k = 1; k < 60; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); sum += t; } return sum; };
        std::vector<long double> h ((size_t) N);
        const long double c = (N - 1) / 2.0L;
        long double total = 0;
        for (int n = 0; n < N; ++n)
        {
            const long double t = n - c, x = 2 * fc * t;
            const long double si = std::abs (x) < 1e-12L ? 1.0L : std::sin (3.14159265358979323846L * x) / (3.14159265358979323846L * x);
            const long double r = t / (c + 0.5L);
            h[(size_t) n] = 2 * fc * si * i0 (beta * std::sqrt (std::max (0.0L, 1 - r * r))) / i0 (beta);
            total += h[(size_t) n];
        }
        std::vector<C> hc ((size_t) N);
        for (int n = 0; n < N; ++n) { h[(size_t) n] = h[(size_t) n] / total * L; hc[(size_t) n] = (C) h[(size_t) n]; }
        // near full scale: a tone at -6 dBFS and noise under it, float-representable (what the meters and converters get)
        std::vector<long double> x (48000);
        juce::Random r (7);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = (long double) (float) (0.45 * (r.nextDouble() * 2.0 - 1.0) + 0.5 * std::sin (2.0 * 3.14159265358979323846 * 997.0 * (double) i / 48000.0));
        double worst = 0;
        const int M = (int) x.size() * L, step = M > 200000 ? 7 : 1;
        for (int m = N; m < M; m += step)
        {
            C a = 0; long double ref = 0;
            for (int k = m % L; k < N; k += L)
            {
                const long double v = x[(size_t) ((m - k) / L)];
                a += hc[(size_t) k] * (C) v;
                ref += h[(size_t) k] * v;
            }
            worst = std::max (worst, (double) std::abs ((long double) a - ref));
        }
        return worst;
    }

    /** Overlap-save convolution in 32-bit float with JUCE's FFT: the binaural convolver as it was before 13 Dec. */
    inline double floatConvolverResidue (const std::vector<std::vector<float>>& h, const std::vector<std::vector<float>>& x,
                                         const std::vector<long double>& ref, int latency)
    {
        const int P = 128, F = 256, bins = P + 1, n = (int) x[0].size();
        int hl = 0; for (auto& v : h) hl = std::max (hl, (int) v.size());
        const int parts = (hl + P - 1) / P;
        juce::dsp::FFT fft (8);
        std::vector<float> buf ((size_t) F * 2);
        float scale;
        { std::fill (buf.begin(), buf.end(), 0.0f); buf[0] = 1.0f; fft.performRealOnlyForwardTransform (buf.data(), true); fft.performRealOnlyInverseTransform (buf.data()); scale = 1.0f / buf[0]; }
        std::vector<std::vector<float>> H (h.size(), std::vector<float> ((size_t) (parts * bins * 2))), fdl (h.size(), std::vector<float> ((size_t) (parts * bins * 2)));
        for (size_t s = 0; s < h.size(); ++s)
            for (int p = 0; p < parts; ++p)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int k = 0; k < P && p * P + k < (int) h[s].size(); ++k) buf[(size_t) k] = h[s][(size_t) (p * P + k)];
                fft.performRealOnlyForwardTransform (buf.data(), true);
                std::copy (buf.begin(), buf.begin() + bins * 2, H[s].begin() + p * bins * 2);
            }
        double worst = 0;
        int head = 0;
        for (int blk = 0; (blk + 1) * P <= n; ++blk)
        {
            head = (head + parts - 1) % parts;
            std::vector<float> acc ((size_t) bins * 2, 0.0f);
            for (size_t s = 0; s < h.size(); ++s)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int k = 0; k < F; ++k) { const int at = (blk - 1) * P + k; buf[(size_t) k] = at >= 0 ? x[s][(size_t) at] : 0.0f; }
                fft.performRealOnlyForwardTransform (buf.data(), true);
                std::copy (buf.begin(), buf.begin() + bins * 2, fdl[s].begin() + head * bins * 2);
                for (int p = 0; p < parts; ++p)
                {
                    const float* a = fdl[s].data() + ((head + p) % parts) * bins * 2;
                    const float* b = H[s].data() + p * bins * 2;
                    for (int k = 0; k < bins; ++k)
                    {
                        acc[(size_t) (2 * k)]     += a[2 * k] * b[2 * k] - a[2 * k + 1] * b[2 * k + 1];
                        acc[(size_t) (2 * k + 1)] += a[2 * k] * b[2 * k + 1] + a[2 * k + 1] * b[2 * k];
                    }
                }
            }
            std::fill (buf.begin(), buf.end(), 0.0f);
            std::copy (acc.begin(), acc.end(), buf.begin());
            fft.performRealOnlyInverseTransform (buf.data());
            for (int k = 0; k < P; ++k)
            {
                const int i = blk * P + k;               // output sample i is input time i (no latency in this model)
                if (i - latency >= 0) worst = std::max (worst, (double) std::abs ((long double) (buf[(size_t) (P + k)] * scale) - ref[(size_t) i]));
            }
        }
        return worst;
    }

    inline void tests (te::Engine& engine)
    {
        const double rate = 192000.0;

        // ---- buffers between processors: the audio itself held in 32-bit float ----
        {
            auto x = signal (192000, rate, 1);
            Residue<float> r;
            for (auto v : x) r.add ((float) v, v);
            check (dbfs (r.worst) < -140.0, "Buffers between processors: a signal held in 32-bit float differs from exact by "
                                            + juce::String (dbfs (r.worst), 1) + " dBFS (since 16 Dec the buffers are 64-bit: group 193)");
        }

        // ---- filter state and coefficients: a 20 Hz high-pass at 192 kHz ----
        {
            auto x = signal (192000 * 5, rate, 2);
            HighPass<float> f32 (20.0, rate); HighPass<double> f64 (20.0, rate); HighPass<long double> ref (20.0, rate);
            Residue<float> r32; Residue<double> r64;
            for (auto v : x)
            {
                const long double y = ref.process (v);
                r32.add (f32.process ((float) v), y);
                r64.add (f64.process ((double) v), y);
            }
            check (dbfs (r32.worst) > -140.0, "Filter state and coefficients in 32-bit float: a 20 Hz high-pass at 192 kHz is off by "
                                              + juce::String (dbfs (r32.worst), 1) + " dBFS, over -140: filters run in 64-bit");
            check (dbfs (r64.worst) < -140.0, "Filter state and coefficients in 64-bit: off by " + juce::String (dbfs (r64.worst), 1) + " dBFS");

            // Tonkori's own biquad (Filters.h) is 64-bit: the same filter through it
            tonkori::fx::dsp::Biquad b;
            HighPass<long double> ref2 (20.0, rate);
            b.c.b0 = (double) ref2.b0; b.c.b1 = (double) ref2.b1; b.c.b2 = (double) ref2.b2; b.c.a1 = (double) ref2.a1; b.c.a2 = (double) ref2.a2;
            Residue<double> rt;
            for (auto v : x) rt.add (b.process ((double) v), ref2.process (v));
            check (dbfs (rt.worst) < -140.0, "Tonkori's biquad (src/fx/dsp/Filters.h) holds 64-bit state and coefficients: off by "
                                             + juce::String (dbfs (rt.worst), 1) + " dBFS");
        }

        // ---- feedback paths: a comb with 0.995 feedback, 10 s ----
        {
            const int d = 1499;
            auto x = signal (48000 * 10, 48000.0, 3);
            std::vector<float> b32 ((size_t) d, 0.0f); std::vector<double> b64 ((size_t) d, 0.0); std::vector<long double> bref ((size_t) d, 0.0L);
            Residue<float> r32; Residue<double> r64;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const size_t k = i % (size_t) d;
                const long double yr = x[i] + 0.995L * bref[k]; bref[k] = yr;
                const float y32 = (float) x[i] + 0.995f * b32[k]; b32[k] = y32;
                const double y64 = (double) x[i] + 0.995 * b64[k]; b64[k] = y64;
                r32.add (y32, yr); r64.add (y64, yr);
            }
            check (dbfs (r32.worst) > -140.0, "Feedback in 32-bit float (0.995, 10 s) drifts by " + juce::String (dbfs (r32.worst), 1)
                                              + " dBFS, over -140: feedback paths run in 64-bit");
            check (dbfs (r64.worst) < -140.0, "Feedback in 64-bit: off by " + juce::String (dbfs (r64.worst), 1) + " dBFS");

            // Tonkori's delay line (Delay, Chorus, look-ahead) as the same comb: it was float until 13 Dec
            tonkori::fx::dsp::DelayLine line;
            line.prepare (1, 2048);
            std::vector<long double> ref2 ((size_t) d, 0.0L);
            Residue<double> rt;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const size_t k = i % (size_t) d;
                const long double yr = x[i] + 0.995L * ref2[k]; ref2[k] = yr;
                const double y = (double) x[i] + 0.995 * line.read (0, (double) d);
                line.buf[0][(size_t) line.pos] = y;
                line.advance();
                rt.add (y, yr);
            }
            check (dbfs (rt.worst) < -140.0, "Tonkori's delay line (src/fx/dsp/Filters.h) carries feedback in 64-bit: off by "
                                             + juce::String (dbfs (rt.worst), 1) + " dBFS after 10 s at 0.995");
        }

        // ---- FIR filters: the true-peak meters, the DSD interpolators, the resampler ----
        {
            struct Fir { const char* what; int taps; long double fc, beta; int L; const char* path; const char* decl; };
            const Fir firs[] = {
                { "The meters' 4x true-peak filter (12 taps a phase)",     48, 0.125L, 6.0L, 4, "src/engine/Meters.h",   "std::array<double, 48> phases" },
                { "Loudness's 4x true-peak filter (24 taps a phase)",      96, 0.120L, 8.0L, 4, "src/engine/Loudness.h", "std::vector<double> phases" },
                { "The DSD encoder's first interpolator (64 taps a phase)", 129, 0.25L, 9.0L, 2, "src/dsd/DsdCore.h",     "std::vector<double> phase, history" },
                { "The DSD encoder's second interpolator (24 taps, x8)",   193, 0.0625L, 7.0L, 8, "src/dsd/DsdCore.h",    "std::vector<double> phase, history" },
                { "The resampler's filter, 44.1 to 48 kHz (199 taps)",     199, 0.47675L, 12.25L, 1, "src/engine/Resample.h", "std::vector<double> coeffs" },
            };
            for (const auto& f : firs)
            {
                const double w32 = firResidue<float> (f.taps, f.fc, f.beta, f.L), w64 = firResidue<double> (f.taps, f.fc, f.beta, f.L);
                check (dbfs (w32) > -140.0 && dbfs (w64) < -140.0, juce::String (f.what) + ": in 32-bit float off by " + juce::String (dbfs (w32), 1)
                                                                   + " dBFS, in 64-bit by " + juce::String (dbfs (w64), 1) + ": it runs in 64-bit");
                declares (f.path, f.decl, juce::String (f.what) + " holds its coefficients in 64-bit");
            }
        }

        // ---- convolution: the binaural monitor, 7.1.4 into two ears, Tonkori's own renderer ----
        {
            const double rate = 48000.0;
            auto shipped = tonkori::immersive::binaural::loadShipped (rate);
            if (! shipped.ok()) check (false, "Binaural convolution: no shipped HRTF set: " + shipped.error);
            else
            {
                const auto& layout = tonkori::immersive::preset ("7.1.4");
                tonkori::immersive::binaural::Renderer r;
                r.prepare (layout, *shipped.set, rate);
                const int spk = layout.channels(), n = 24000, lat = r.latency();
                std::vector<std::vector<float>> hl ((size_t) spk), hr ((size_t) spk), x ((size_t) spk, std::vector<float> ((size_t) n));
                for (int s2 = 0; s2 < spk; ++s2)
                {
                    const auto& sp = layout.speakers[(size_t) s2];
                    if (sp.lfe) { hl[(size_t) s2] = { 1.0f }; hr[(size_t) s2] = { 1.0f }; }
                    else shipped.set->filter (sp.azimuth, sp.elevation, hl[(size_t) s2], hr[(size_t) s2]);
                    juce::Random rnd (40 + s2);
                    for (auto& v : x[(size_t) s2]) v = 0.08f * (rnd.nextFloat() * 2.0f - 1.0f);      // each speaker peaking at -22 dBFS: the ears near full scale
                }
                std::vector<long double> refL ((size_t) n, 0.0L), refR ((size_t) n, 0.0L);
                for (int s2 = 0; s2 < spk; ++s2)
                    for (int i = 0; i < n; ++i)
                    {
                        long double a = 0, b = 0;
                        const auto& L2 = hl[(size_t) s2]; const auto& R2 = hr[(size_t) s2]; const auto& X = x[(size_t) s2];
                        for (int k = 0; k < (int) L2.size() && k <= i; ++k) a += (long double) L2[(size_t) k] * X[(size_t) (i - k)];
                        for (int k = 0; k < (int) R2.size() && k <= i; ++k) b += (long double) R2[(size_t) k] * X[(size_t) (i - k)];
                        refL[(size_t) i] += a; refR[(size_t) i] += b;
                    }
                std::vector<float> L, R;
                binauraltest::render (r, x, L, R, 512);
                Residue<float> rt;
                for (int i = lat; i < n; ++i) { rt.add (L[(size_t) i], refL[(size_t) (i - lat)]); rt.add (R[(size_t) i], refR[(size_t) (i - lat)]); }
                long double peak = 0; for (int i = 0; i < n; ++i) peak = std::max ({ peak, std::abs (refL[(size_t) i]), std::abs (refR[(size_t) i]) });
                const double w32 = floatConvolverResidue (hl, x, refL, 0);
                check (dbfs (w32) > -140.0, "Binaural convolution in 32-bit float (JUCE's FFT, as before 13 Dec) is off by " + juce::String (dbfs (w32), 1)
                                            + " dBFS on 7.1.4 (ears peaking at " + juce::String (dbfs ((double) peak), 1) + " dBFS): it runs in 64-bit");
                check (dbfs (rt.worst) < -140.0, "Tonkori's binaural convolver (src/immersive/Binaural.h) in 64-bit, 7.1.4 into two ears: off by "
                                                 + juce::String (dbfs (rt.worst), 1) + " dBFS (the float output's own rounding included)");
            }
        }

        // ---- oscillators: a 997 Hz sine from an accumulated phase, one hour at 48 kHz ----
        {
            const long double inc = 997.0L / 48000.0L;
            float p32 = 0; double p64 = 0;
            Residue<float> r32; Residue<double> r64;
            const juce::int64 n = (juce::int64) 48000 * 3600;
            for (juce::int64 i = 0; i < n; ++i)
            {
                if (i % 4801 == 0 || i > n - 48000)          // measured along the hour and over its last second
                {
                    const long double exact = std::sin (2.0L * 3.14159265358979323846L * std::fmod ((long double) i * inc, 1.0L));
                    r32.add (std::sin (6.2831853f * p32), exact);
                    r64.add (std::sin (6.283185307179586 * p64), exact);
                }
                p32 += (float) inc; if (p32 >= 1.0f) p32 -= 1.0f;
                p64 += (double) inc; if (p64 >= 1.0) p64 -= 1.0;
            }
            check (dbfs (r32.worst) > -140.0, "An oscillator's phase in 32-bit float is off by " + juce::String (dbfs (r32.worst), 1)
                                              + " dBFS after an hour: oscillators keep 64-bit phase");
            check (dbfs (r64.worst) < -140.0, "An oscillator's phase in 64-bit, after an hour: off by " + juce::String (dbfs (r64.worst), 1) + " dBFS");
        }

        // ---- time and sample counters: one hour at 192 kHz ----
        {
            // samples counted one at a time, as a playhead is, then turned into seconds
            const juce::int64 n = (juce::int64) 192000 * 3600;
            float c32 = 0; double c64 = 0;
            for (juce::int64 i = 0; i < n; ++i) { c32 += 1.0f; c64 += 1.0; }
            const double s32 = (double) c32 / 192000.0, s64 = c64 / 192000.0, exact = 3600.0;
            check (std::abs (s32 - exact) > 1.0e-3, "A sample counter in 32-bit float stops at 2^24 and is " + juce::String (std::abs (s32 - exact), 3)
                                                    + " s out after an hour at 192 kHz: counters are 64-bit");
            check (std::abs (s64 - exact) < 1.0e-12, "A sample counter in 64-bit is exact after an hour at 192 kHz");
        }

        // ---- the mix-bus accumulator: 128 tracks summed ----
        {
            const int tracks = 128, n = 48000;
            std::vector<std::vector<float>> t ((size_t) tracks);
            for (int k = 0; k < tracks; ++k)
            {
                juce::Random r ((juce::int64) (100 + k));
                t[(size_t) k].resize ((size_t) n);
                for (auto& v : t[(size_t) k]) v = 0.03125f * (r.nextFloat() * 2.0f - 1.0f);      // -30 dBFS peaks: the sum stays near full scale
            }
            Residue<float> r32; Residue<double> r64;
            for (int i = 0; i < n; ++i)
            {
                float a32 = 0; double a64 = 0; long double ref = 0;
                for (int k = 0; k < tracks; ++k) { const float v = t[(size_t) k][(size_t) i]; a32 += v; a64 += v; ref += v; }
                r32.add (a32, ref); r64.add (a64, ref);
            }
            check (dbfs (r32.worst) > -140.0, "128 tracks summed in 32-bit float are off by " + juce::String (dbfs (r32.worst), 1)
                                              + " dBFS: the mix bus sums in 64-bit");
            {
                // the monitor's fold-down: 24 channels (22.2) into one, gains from a fold-down matrix
                Residue<float> f32; Residue<double> f64;
                for (int i = 0; i < n; ++i)
                {
                    float a = 0; double b = 0; long double ref2 = 0;
                    for (int k = 0; k < 24; ++k)
                    {
                        const long double gk = 0.70710678118654752L / (1 + k % 3);
                        const float v = 8.0f * t[(size_t) k][(size_t) i];      // a hot mix: each channel peaks at -12 dBFS
                        a += (float) gk * v; b += (double) gk * v; ref2 += gk * v;
                    }
                    f32.add (a, ref2); f64.add (b, ref2);
                }
                check (dbfs (f32.worst) > -140.0 && dbfs (f64.worst) < -140.0, "A 24-channel fold-down summed in 32-bit float is off by " + juce::String (dbfs (f32.worst), 1)
                                                                               + " dBFS, in 64-bit by " + juce::String (dbfs (f64.worst), 1) + ": the monitor folds down in 64-bit");
                declares ("src/immersive/Monitor.h", "std::vector<double> matrix, sum", "The monitor's fold-down holds its matrix and its sum in 64-bit");
            }
            check (dbfs (r64.worst) < -140.0, "128 tracks summed in 64-bit: " + shown (r64.worst));
            check (tonkori::EngineProfile::sums64Bit (engine), "The engine sums every bus and the master in 64-bit (SettingID::use64Bit)");
            const auto main = source ("src/Main.cpp") + source ("src/MainComponent.cpp");
            check (main.contains ("EngineProfile::applyToEngine"), "The app turns that 64-bit summing on at start (EngineProfile::applyToEngine)");
        }

        // ---- parameter smoothing: a gain ramp over a block, in float ----
        {
            Residue<float> r;
            const int n = 4096;
            for (int i = 0; i < n; ++i)
            {
                const long double g = 0.25L + 0.5L * (long double) i / (long double) n;
                const float g32 = 0.25f + 0.5f * (float) i / (float) n;
                r.add (g32 * 0.9f, g * (long double) 0.9f);
            }
            check (dbfs (r.worst) < -140.0, "A gain ramp in 32-bit float is off by " + juce::String (dbfs (r.worst), 1) + " dBFS (since 16 Dec the ramps are 64-bit: group 193)");
        }
    }
}

#pragma once

#include <JuceHeader.h>
#include <array>
#include <complex>
#include "../engine/Acoustics.h"

/*  DSP for the space processors, in double precision throughout.

      Fdn         algorithmic reverb: 16 modulated delay lines through a Hadamard matrix, each
                  with a three-band absorption filter set from the low, mid and high decay times
                  (provably stable: every line's loop gain is bounded below one), input
                  diffusion, early reflections, freeze
      Convolver   zero-latency convolution: a direct head, then uniformly partitioned FFT
                  stages of growing block size; the largest stage is computed in slices over a
                  block period, so no single audio callback carries it
      Strings     sympathetic strings: tuned waveguides (fractional delay, loss filter,
                  dispersion all-passes) excited by the input; a chroma listener for retuning */

namespace tonkori::fx::space
{
    constexpr double pi = 3.14159265358979323846;

    //==============================================================================
    struct OnePole
    {
        double a = 0, z = 0;
        void setCutoff (double hz, double rate) { a = std::exp (-2.0 * pi * juce::jlimit (1.0, rate * 0.49, hz) / rate); }
        double lp (double x) { z = x * (1.0 - a) + z * a; return z; }
        void reset() { z = 0; }
    };

    /** RBJ biquad (low-pass / high-pass / peaking / high shelf), transposed direct form II. */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        enum class Kind { lowPass, highPass, peak, highShelf, lowShelf, bandPass };
        void set (Kind k, double f, double q, double gainDb, double rate)
        {
            f = juce::jlimit (5.0, rate * 0.49, f);
            const double A = std::pow (10.0, gainDb / 40.0), w = 2 * pi * f / rate, c = std::cos (w), s = std::sin (w), al = s / (2 * q);
            double B0, B1, B2, A0, A1, A2;
            switch (k)
            {
                case Kind::lowPass:  B0 = (1 - c) / 2; B1 = 1 - c; B2 = (1 - c) / 2; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
                case Kind::highPass: B0 = (1 + c) / 2; B1 = -(1 + c); B2 = (1 + c) / 2; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
                case Kind::bandPass: B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;
                case Kind::peak:     B0 = 1 + al * A; B1 = -2 * c; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * c; A2 = 1 - al / A; break;
                case Kind::highShelf:
                {
                    const double sq = 2 * std::sqrt (A) * al;
                    B0 = A * ((A + 1) + (A - 1) * c + sq); B1 = -2 * A * ((A - 1) + (A + 1) * c); B2 = A * ((A + 1) + (A - 1) * c - sq);
                    A0 = (A + 1) - (A - 1) * c + sq; A1 = 2 * ((A - 1) - (A + 1) * c); A2 = (A + 1) - (A - 1) * c - sq; break;
                }
                case Kind::lowShelf:
                default:
                {
                    const double sq = 2 * std::sqrt (A) * al;
                    B0 = A * ((A + 1) - (A - 1) * c + sq); B1 = 2 * A * ((A - 1) - (A + 1) * c); B2 = A * ((A + 1) - (A - 1) * c - sq);
                    A0 = (A + 1) + (A - 1) * c + sq; A1 = -2 * ((A - 1) + (A + 1) * c); A2 = (A + 1) + (A - 1) * c - sq; break;
                }
            }
            b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
        }
        double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() { z1 = z2 = 0; }
    };

    /** A delay line read at a fractional position (4-point Hermite). */
    struct Line
    {
        std::vector<double> buf;
        int mask = 0, pos = 0;
        void prepare (int maxDelay)
        {
            int n = 16;
            while (n < maxDelay + 8) n <<= 1;
            buf.assign ((size_t) n, 0.0);
            mask = n - 1;
            pos = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }   // the write position too, as prepare() leaves it: a reset line reads as a fresh one, bit for bit
        void push (double x) { pos = (pos + 1) & mask; buf[(size_t) pos] = x; }
        double at (int d) const { return buf[(size_t) ((pos - d) & mask)]; }
        double read (double d) const
        {
            const int i = (int) d;
            const double f = d - i;
            const double ym1 = at (i - 1), y0 = at (i), y1 = at (i + 1), y2 = at (i + 2);
            const double c1 = 0.5 * (y1 - ym1), c2 = ym1 - 2.5 * y0 + 2 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym1) + 1.5 * (y0 - y1);
            return ((c3 * f + c2) * f + c1) * f + y0;
        }
    };

    /** A Schroeder all-pass (input diffusion). */
    struct Allpass
    {
        Line line;
        int delay = 1;
        double g = 0.6;
        void prepare (int maxDelay) { line.prepare (maxDelay); }
        double process (double x)
        {
            const double d = line.at (delay - 1);
            const double v = x + g * d;
            line.push (v);
            return d - g * v;
        }
    };

    //==============================================================================
    class Fdn
    {
    public:
        static constexpr int N = 16;

        struct Params
        {
            double size = 1.0, decay = 2.0, lowMult = 1.2, highMult = 0.5, lowCross = 250, highCross = 4000;
            double diffusion = 0.7, modulation = 0.3, preDelayMs = 20, early = 0.5, late = 1.0, width = 1.0;
            double lowCut = 30, highCut = 16000;
            bool freeze = false;
        };

        void prepare (double sampleRate)
        {
            rate = sampleRate;
            const int maxLine = (int) (rate * 0.110 * 2.6) + 64;
            for (auto& l : lines) l.prepare (maxLine);
            for (auto& c : input) for (auto& a : c) a.prepare ((int) (rate * 0.02 * 2.6) + 8);
            pre.prepare ((int) (rate * 0.52) + 8);
            sidePre.prepare ((int) (rate * 0.52) + 8);
            for (auto& e : earlyLine) e.prepare ((int) (rate * 0.1 * 2.6) + 8);
            reset();
            applied = Params();
            applied.size = -1;          // forces set() to compute
        }

        void reset()
        {
            for (int i = 0; i < N; ++i) phase[(size_t) i] = 2 * pi * i / N;     // the lines' modulation from the start too (group 224)
            for (auto& l : lines) l.clear();
            for (auto& c : input) for (auto& a : c) a.line.clear();
            pre.clear();
            sidePre.clear();
            for (auto& e : earlyLine) e.clear();
            for (auto& b : bands) { b[0].reset(); b[1].reset(); }
            for (auto& f : wetFilters) for (auto& q : f) q.reset();
        }

        void set (const Params& p)
        {
            const bool geometry = std::abs (p.size - applied.size) > 1e-9;
            if (geometry)
            {
                static const double ms[N] { 29.3, 31.7, 35.1, 37.9, 41.3, 43.7, 47.9, 53.1, 57.3, 61.7, 67.1, 71.3, 79.3, 83.9, 89.1, 97.7 };
                for (int i = 0; i < N; ++i) len[(size_t) i] = juce::jmax (8.0, std::round (ms[i] * 0.001 * rate * juce::jlimit (0.2, 2.5, p.size)));
                static const double ap[2][4] { { 1.31, 2.73, 4.11, 6.31 }, { 1.53, 2.91, 4.43, 6.73 } };
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < 4; ++k)
                        input[(size_t) c][(size_t) k].delay = juce::jmax (1, (int) std::round (ap[c][k] * 0.001 * rate * juce::jlimit (0.3, 2.5, p.size)));
                static const double er[2][8] { { 7.1, 11.3, 16.9, 19.7, 25.1, 31.3, 37.9, 43.3 }, { 8.3, 13.7, 15.1, 22.9, 27.7, 29.3, 39.1, 47.3 } };
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < 8; ++k)
                        erTap[(size_t) c][(size_t) k] = juce::jmax (1, (int) std::round (er[c][k] * 0.001 * rate * juce::jlimit (0.2, 2.5, p.size)));
            }
            for (int c = 0; c < 2; ++c)
                for (auto& a : input[(size_t) c]) a.g = 0.75 * juce::jlimit (0.0, 1.0, p.diffusion);

            // absorption per line, from the three decay times; bounded so the loop can't gain
            const double rtMid = juce::jlimit (0.05, 100.0, p.decay);
            const double rtLow = rtMid * juce::jlimit (0.1, 4.0, p.lowMult), rtHigh = rtMid * juce::jlimit (0.05, 2.0, p.highMult);
            for (int i = 0; i < N; ++i)
            {
                const double t = len[(size_t) i] / rate;
                auto g = [t] (double rt) { return std::pow (10.0, -3.0 * t / rt); };
                double gl = g (rtLow), gm = g (rtMid), gh = g (rtHigh);
                if (p.freeze) gl = gm = gh = 1.0;
                const double bound = std::abs (gh) + std::abs (gm - gh) + std::abs (gl - gm);
                const double cap = p.freeze ? 1.0 : 0.99999;
                if (bound > cap) { const double s = cap / bound; gl *= s; gm *= s; gh *= s; }
                gain[(size_t) i] = { gl, gm, gh };
                bands[(size_t) i][0].setCutoff (p.lowCross, rate);
                bands[(size_t) i][1].setCutoff (p.highCross, rate);
            }
            for (int c = 0; c < 2; ++c)
            {
                wetFilters[(size_t) c][0].set (Biquad::Kind::highPass, p.lowCut, 0.7071, 0, rate);
                wetFilters[(size_t) c][1].set (Biquad::Kind::lowPass, p.highCut, 0.7071, 0, rate);
            }
            modDepth = juce::jlimit (0.0, 1.0, p.modulation) * 0.0006 * rate;   // up to 0.6 ms
            for (int i = 0; i < N; ++i) modRate[(size_t) i] = (0.11 + 0.07 * i) * 2 * pi / rate;
            preDelay = juce::jlimit (0.0, rate * 0.5, p.preDelayMs * 0.001 * rate);
            applied = p;
        }

        /** One stereo sample in, the wet stereo sample out (dry not included). */
        void process (double inL, double inR, double& outL, double& outR)
        {
            const auto& p = applied;
            if (p.freeze) { inL = 0; inR = 0; }
            pre.push (0.5 * (inL + inR));
            const double side = 0.5 * (inL - inR);
            sidePre.push (side);
            const double m = preDelay < 1 ? 0.5 * (inL + inR) : pre.read (preDelay);
            const double sd = preDelay < 1 ? side : sidePre.read (preDelay);
            const double l = m + sd, r = m - sd;

            // early reflections
            earlyLine[0].push (l);
            earlyLine[1].push (r);
            double eL = 0, eR = 0, sign = 1, amp = 0.85;
            for (int k = 0; k < 8; ++k)
            {
                eL += sign * amp * earlyLine[0].at (erTap[0][(size_t) k]) + 0.3 * amp * earlyLine[1].at (erTap[1][(size_t) k] + 3);
                eR += sign * amp * earlyLine[1].at (erTap[1][(size_t) k]) + 0.3 * amp * earlyLine[0].at (erTap[0][(size_t) k] + 5);
                sign = -sign;
                amp *= 0.82;
            }

            // diffusion into the network
            double dl = l, dr = r;
            for (auto& a : input[0]) dl = a.process (dl);
            for (auto& a : input[1]) dr = a.process (dr);

            // read the lines (modulated), absorb, mix through the Hadamard matrix, feed back
            std::array<double, N> v;
            for (int i = 0; i < N; ++i)
            {
                phase[(size_t) i] += modRate[(size_t) i];
                if (phase[(size_t) i] > 2 * pi) phase[(size_t) i] -= 2 * pi;
                const double d = len[(size_t) i] - modDepth * (1.0 + std::sin (phase[(size_t) i])) - 1.0;
                const double y = lines[(size_t) i].read (juce::jmax (1.0, d));
                const double lo = bands[(size_t) i][0].lp (y), mid = bands[(size_t) i][1].lp (y) - lo, hi = y - lo - mid;
                const auto& g = gain[(size_t) i];
                v[(size_t) i] = g[0] * lo + g[1] * mid + g[2] * hi;
            }
            double lateL = 0, lateR = 0;
            for (int i = 0; i < N; ++i)
            {
                lateL += (i & 1 ? -1.0 : 1.0) * v[(size_t) i];
                lateR += ((i >> 1) & 1 ? -1.0 : 1.0) * v[(size_t) i];
            }
            hadamard (v);
            for (int i = 0; i < N; ++i)
                lines[(size_t) i].push (v[(size_t) i] + (i < N / 2 ? dl : dr) * 0.35);

            double wl = p.early * eL * 0.5 + p.late * lateL * 0.25;
            double wr = p.early * eR * 0.5 + p.late * lateR * 0.25;
            const double mid = 0.5 * (wl + wr), sideW = 0.5 * (wl - wr) * p.width;
            wl = mid + sideW; wr = mid - sideW;
            for (auto& f : wetFilters[0]) wl = f.process (wl);
            for (auto& f : wetFilters[1]) wr = f.process (wr);
            outL = wl; outR = wr;
        }

        double tailSeconds() const
        {
            return applied.freeze ? 30.0 : juce::jmin (30.0, applied.decay * juce::jmax (1.0, applied.lowMult) * 1.2 + applied.preDelayMs * 0.001);
        }

    private:
        double rate = 48000, modDepth = 0, preDelay = 0;
        std::array<Line, N> lines;
        std::array<double, N> len {}, modRate {}, phase {};
        std::array<std::array<double, 3>, N> gain {};
        std::array<std::array<OnePole, 2>, N> bands {};
        std::array<std::array<Allpass, 4>, 2> input;
        std::array<Line, 2> earlyLine;
        std::array<std::array<int, 8>, 2> erTap {};
        Line pre, sidePre;
        std::array<std::array<Biquad, 2>, 2> wetFilters {};
        Params applied;

        static void hadamard (std::array<double, N>& v)
        {
            for (int h = 1; h < N; h <<= 1)
                for (int i = 0; i < N; i += h * 2)
                    for (int j = i; j < i + h; ++j)
                    {
                        const double a = v[(size_t) j], b = v[(size_t) (j + h)];
                        v[(size_t) j] = a + b;
                        v[(size_t) (j + h)] = a - b;
                    }
            for (auto& x : v) x *= 0.25;     // 1 / sqrt (16): orthonormal
        }

    };

    //==============================================================================
    /** Zero-latency partitioned convolution of one channel with one impulse response. */
    class Convolver
    {
    public:
        void prepare (const std::vector<double>& ir)
        {
            stages.clear();
            head.assign ((size_t) headLen, 0.0);
            for (int i = 0; i < headLen && i < (int) ir.size(); ++i) head[(size_t) i] = ir[(size_t) i];
            history.assign ((size_t) headLen, 0.0);
            hpos = 0;
            // stage: block B, starting at tap S (S = B: computed at the block boundary; S = 2B:
            // computed in slices during the following block period)
            const struct { int block, start, end; bool sliced; } plan[] {
                { 128, 128, 1024, false }, { 1024, 1024, 8192, false }, { 4096, 8192, INT_MAX, true }
            };
            for (auto& pl : plan)
            {
                if ((int) ir.size() <= pl.start) break;
                auto st = std::make_unique<Stage>();
                st->block = pl.block;
                st->start = pl.start;
                st->sliced = pl.sliced;
                const int end = juce::jmin ((int) ir.size(), pl.end);
                const int parts = (end - pl.start + pl.block - 1) / pl.block;
                st->fft = std::make_unique<acoustics::Fft> (pl.block * 2);
                std::vector<double> seg ((size_t) pl.block * 2);
                for (int p = 0; p < parts; ++p)
                {
                    std::fill (seg.begin(), seg.end(), 0.0);
                    for (int k = 0; k < pl.block; ++k)
                    {
                        const int t = pl.start + p * pl.block + k;
                        if (t < end) seg[(size_t) k] = ir[(size_t) t];
                    }
                    std::vector<acoustics::cd> H ((size_t) pl.block + 1);
                    st->fft->forward (seg.data(), H.data());
                    st->filters.push_back (std::move (H));
                }
                st->fdl.assign ((size_t) parts, std::vector<acoustics::cd> ((size_t) pl.block + 1));
                st->inBuf.assign ((size_t) pl.block * 2, 0.0);
                st->accum.assign ((size_t) pl.block + 1, {});
                st->work.assign ((size_t) pl.block * 2, 0.0);
                st->out.assign ((size_t) pl.block, 0.0);
                st->next.assign ((size_t) pl.block, 0.0);
                stages.push_back (std::move (st));
            }
            counter = 0;
        }

        void process (const double* in, double* out, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const double x = in[i];
                // the head, directly
                history[(size_t) hpos] = x;
                double y = 0;
                int h = hpos;
                for (int k = 0; k < headLen; ++k)
                {
                    y += head[(size_t) k] * history[(size_t) h];
                    h = h == 0 ? headLen - 1 : h - 1;
                }
                hpos = hpos + 1 == headLen ? 0 : hpos + 1;

                for (auto& s : stages)
                {
                    const int ph = (int) (counter % (juce::uint64) s->block);
                    s->inBuf[(size_t) (s->block + ph)] = x;
                    y += s->out[(size_t) ph];
                    if (s->sliced && s->slice >= 0) runSlice (*s, ph);
                    if (ph == s->block - 1) blockDone (*s);
                }
                out[i] = y;
                ++counter;
            }
        }

        void reset()
        {
            std::fill (history.begin(), history.end(), 0.0);
            for (auto& s : stages)
            {
                for (auto& f : s->fdl) std::fill (f.begin(), f.end(), acoustics::cd());
                std::fill (s->inBuf.begin(), s->inBuf.end(), 0.0);
                std::fill (s->out.begin(), s->out.end(), 0.0);
                std::fill (s->next.begin(), s->next.end(), 0.0);
                s->slice = -1;
            }
            counter = 0;
        }

    private:
        static constexpr int headLen = 128, slices = 16;
        struct Stage
        {
            int block = 0, start = 0, fdlPos = 0, slice = -1;
            bool sliced = false;
            std::unique_ptr<acoustics::Fft> fft;
            std::vector<std::vector<acoustics::cd>> filters, fdl;
            std::vector<double> inBuf, work, out, next;
            std::vector<acoustics::cd> accum;
        };
        std::vector<double> head, history;
        int hpos = 0;
        std::vector<std::unique_ptr<Stage>> stages;
        juce::uint64 counter = 0;

        static void forward (Stage& s)
        {
            s.fdlPos = (s.fdlPos + 1) % (int) s.fdl.size();
            s.fft->forward (s.work.data(), s.fdl[(size_t) s.fdlPos].data());
        }
        static void accumulate (Stage& s, int from, int to)
        {
            const int P = (int) s.fdl.size(), K = s.block + 1;
            for (int p = from; p < to; ++p)
            {
                const auto& X = s.fdl[(size_t) ((s.fdlPos - p + P) % P)];
                const auto& H = s.filters[(size_t) p];
                for (int k = 0; k < K; ++k) s.accum[(size_t) k] += X[(size_t) k] * H[(size_t) k];
            }
        }
        static void inverse (Stage& s, std::vector<double>& dest)
        {
            s.fft->inverse (s.accum.data(), s.work.data());
            for (int k = 0; k < s.block; ++k) dest[(size_t) k] = s.work[(size_t) (s.block + k)];
        }

        /** A block of input is complete: [previous block, this block] goes in. */
        void blockDone (Stage& s)
        {
            std::copy (s.inBuf.begin(), s.inBuf.end(), s.work.begin());
            std::copy (s.inBuf.begin() + s.block, s.inBuf.end(), s.inBuf.begin());       // this block becomes "previous"
            if (! s.sliced)
            {
                forward (s);
                std::fill (s.accum.begin(), s.accum.end(), acoustics::cd());
                accumulate (s, 0, (int) s.fdl.size());
                inverse (s, s.out);                     // for the next block period
            }
            else
            {
                // the result computed during the period that ends now plays next; start the next one
                if (s.slice >= 0) finishSlices (s);
                std::swap (s.out, s.next);
                s.slice = 0;
                forward (s);
                std::fill (s.accum.begin(), s.accum.end(), acoustics::cd());
            }
        }

        /** Spread over the block period: the partitions' products in 'slices' pieces, then the inverse. */
        void runSlice (Stage& s, int phaseInBlock)
        {
            const int step = s.block / slices;
            if (phaseInBlock % step != 0 || phaseInBlock == 0) return;
            const int k = phaseInBlock / step;               // 1 .. slices - 1
            const int P = (int) s.fdl.size();
            const int from = (k - 1) * P / (slices - 2), to = juce::jmin (P, k * P / (slices - 2));
            if (k <= slices - 2) accumulate (s, from, to);
            if (k == slices - 1) { inverse (s, s.next); s.slice = -1; }
        }

        void finishSlices (Stage& s)
        {
            // (only if a period was cut short, e.g. the first block): complete what is missing
            inverse (s, s.next);
            s.slice = -1;
        }
    };

    //==============================================================================
    /** One tuned string: a waveguide with a fractional-delay all-pass, a loss filter and a
        dispersion pair; excited by the input, ringing at its harmonics. */
    struct StringVoice
    {
        Line line;
        double length = 100, target = 100;          // loop delay in samples (gliding to target)
        double gain = 0.99, lossA = 0.3, disp = 0.0;
        double lossZ = 0, ap1x = 0, ap1y = 0, ap2x = 0, ap2y = 0, fracX = 0, fracY = 0;
        double energy = 0;

        void prepare (double rate) { line.prepare ((int) (rate / 18.0) + 8); clear(); }
        void clear() { line.clear(); lossZ = ap1x = ap1y = ap2x = ap2y = fracX = fracY = 0; energy = 0; }

        /** Loop delay for f0 net of the filters' phase delay at f0 (so the pitch is exact). */
        static double loopDelay (double f0, double rate, double lossA, double disp)
        {
            const double w = 2 * pi * f0 / rate;
            // one-pole loss filter y = (1 - a) x + a y[-1]: phase delay at w
            const std::complex<double> z1 = std::polar (1.0, -w);
            const auto H = (1.0 - lossA) / (1.0 - lossA * z1);
            double pd = -std::arg (H) / w;
            // two first-order all-passes (a - z^-1)/(1 - a z^-1) with a = -disp
            if (disp > 1e-9)
            {
                const double a = -disp;
                const auto A = (a + z1) / (1.0 + a * z1);
                pd += 2 * (-std::arg (A) / w);
            }
            return rate / f0 - pd;
        }

        /** The loop length that rings at exactly f0: the filters' phase delay at f0 taken out, and
            the fractional all-pass's own phase delay at f0 (not just at DC) solved for. */
        static double tunedLength (double f0, double rate, double lossA, double disp)
        {
            const double net = loopDelay (f0, rate, lossA, disp);
            const double w = 2 * pi * f0 / rate;
            double L = net;
            for (int it = 0; it < 4; ++it)
            {
                const int I = juce::jmax (1, (int) std::floor (L - 0.5));
                const double D = L - I, eta = (1.0 - D) / (1.0 + D);
                const std::complex<double> z1 = std::polar (1.0, -w);
                const double pd = -std::arg ((eta + z1) / (1.0 + eta * z1)) / w;
                L = net - (pd - D);
            }
            return L;
        }

        double process (double x)
        {
            // glide the length (retuning without clicks)
            length += (target - length) * 0.0015;
            // integer part I and a fraction D in [0.5, 1.5), where a first-order Thiran all-pass is accurate
            const int I = juce::jmax (1, (int) std::floor (length - 0.5));
            const double D = length - I;
            const double eta = (1.0 - D) / (1.0 + D);
            const double raw = line.at (I - 1);                  // I samples ago (at(0) is the last push)
            const double yfrac = eta * raw + fracX - eta * fracY;
            fracX = raw; fracY = yfrac;
            // dispersion: two all-passes
            double y = yfrac;
            if (disp > 1e-9)
            {
                const double a = -disp;
                const double y1 = a * y + ap1x - a * ap1y; ap1x = y; ap1y = y1;
                const double y2 = a * y1 + ap2x - a * ap2y; ap2x = y1; ap2y = y2;
                y = y2;
            }
            // loss
            lossZ = (1.0 - lossA) * y + lossA * lossZ;
            const double fb = gain * lossZ;
            line.push (fb + x);
            energy = energy * 0.9995 + fb * fb * 0.0005;
            return fb;
        }
    };

    /** Equal-tempered frequency of a MIDI note. */
    inline double midiHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
}

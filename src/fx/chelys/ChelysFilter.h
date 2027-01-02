#pragma once

#include "../../engine/Fft.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

/*  Chelys' long filters, in 64-bit and with no delay of their own: the instrument's body (one sound in, one out), the plate as
    two near microphones hear it (one in, two out), and a hall (two in, four microphones of two out).

    The first `block` taps of a filter are worked out sample by sample, so nothing is late; the rest in blocks, on spectra, one
    block ahead of when they are heard. A hall is long: its late part goes in blocks sixteen times as long, and the work of each
    is spread over the time there is for it, so that no block of the host's costs more than its neighbours.

    A filter's taps are worked out once (Taps) and shared by every instance that plays with them; what each instance has of its
    own is the sound that has come in. Nothing here allocates once it is prepared. */

namespace tonkori::chelys
{
    using acoustics::cd;
    using acoustics::Fft;

    /** One block's spectrum, or a run of them: the real parts of a block, then its imaginary parts. */
    using Lanes = std::vector<double>;

    inline void addProduct (double* __restrict to, const double* __restrict x, const double* __restrict h, int bins) noexcept
    {
        double* __restrict tr = to; double* __restrict ti = to + bins;
        const double* __restrict xr = x; const double* __restrict xi = x + bins;
        const double* __restrict hr = h; const double* __restrict hi = h + bins;
        for (int b = 0; b < bins; ++b)
        {
            tr[b] += xr[b] * hr[b] - xi[b] * hi[b];
            ti[b] += xr[b] * hi[b] + xi[b] * hr[b];
        }
    }
    inline void split (const std::vector<cd>& from, double* to, int bins) noexcept
    {
        for (int b = 0; b < bins; ++b) { to[b] = from[(size_t) b].real(); to[bins + b] = from[(size_t) b].imag(); }
    }
    inline void join (const double* from, std::vector<cd>& to, int bins) noexcept
    {
        for (int b = 0; b < bins; ++b) to[(size_t) b] = cd (from[b], from[bins + b]);
    }

    //==============================================================================
    /** A filter's taps: the first block as they are, the blocks after it as spectra. */
    struct Taps
    {
        int block = 0, parts = 0;
        std::vector<double> head;
        Lanes spectra;                      // parts of 2 (block + 1)
        std::vector<char> silent;           // a part with nothing in it (before the sound arrives) is passed over

        Taps() = default;
        /** ir: n taps, of which the ones from `from` on are taken, at their own times. */
        Taps (const double* ir, int n, int blockSize, int from = 0) : block (blockSize)
        {
            if (from == 0) head.assign (ir, ir + std::min (n, block));
            while (! head.empty() && head.back() == 0.0) head.pop_back();
            const int first = from == 0 ? block : from, left = std::max (0, n - first), bins = block + 1;
            parts = (left + block - 1) / block;
            spectra.assign ((size_t) parts * 2u * (size_t) bins, 0.0);
            silent.assign ((size_t) parts, 0);
            Fft fft (2 * block);
            std::vector<double> t ((size_t) (2 * block));
            std::vector<cd> s ((size_t) bins);
            for (int p = 0; p < parts; ++p)
            {
                std::fill (t.begin(), t.end(), 0.0);
                bool any = false;
                for (int k = 0; k < block && first + p * block + k < n; ++k) { t[(size_t) k] = ir[first + p * block + k]; any = any || t[(size_t) k] != 0.0; }
                silent[(size_t) p] = ! any;
                if (! any) continue;
                fft.forward (t.data(), s.data());
                split (s, spectra.data() + (size_t) p * 2u * (size_t) bins, bins);
            }
        }
        const double* part (int p) const noexcept { return spectra.data() + (size_t) p * 2u * (size_t) (block + 1); }
    };

    /** out[i] += the last taps' worth of x, for n samples; x has the past before it. Written so that the samples go side by side. */
    inline void addDirect (const std::vector<double>& head, const double* x, double* __restrict out, int n) noexcept
    {
        const int taps = (int) head.size(); const double* h = head.data();
        int k = 0;
        for (; k + 4 <= taps; k += 4)
        {
            const double a = h[k], b = h[k + 1], c = h[k + 2], d = h[k + 3];
            const double* __restrict xa = x - k; const double* __restrict xb = xa - 1; const double* __restrict xc = xa - 2; const double* __restrict xd = xa - 3;
            for (int i = 0; i < n; ++i) out[i] += a * xa[i] + b * xb[i] + c * xc[i] + d * xd[i];
        }
        for (; k < taps; ++k) { const double a = h[k]; const double* __restrict xa = x - k; for (int i = 0; i < n; ++i) out[i] += a * xa[i]; }
    }

    //==============================================================================
    /** One sound through one or two filters that share it. */
    class Filter
    {
    public:
        static constexpr int most = 2;

        void prepare (int blockSize, int outputs, int longest)
        {
            B = blockSize; outs = outputs; room = (longest + B - 1) / B + 1;
            fft = std::make_unique<Fft> (2 * B);
            x.assign ((size_t) (2 * B), 0.0); heard.assign ((size_t) room * 2u * (size_t) (B + 1), 0.0);
            sum.assign (2u * (size_t) (B + 1), 0.0); time.assign ((size_t) (2 * B), 0.0); bins.assign ((size_t) (B + 1), cd());
            for (auto& t : tail) t.assign ((size_t) B, 0.0);
            for (auto& t : tailNext) t.assign ((size_t) B, 0.0);
            for (auto& t : head) t.assign ((size_t) B, 0.0);
            used = true; clear();
        }
        /** The filters from here on. The sound goes over to them within a block when `smoothly`, at once otherwise. */
        void set (const std::array<const Taps*, most>& t, bool smoothly) noexcept
        {
            if (! smoothly || now[0] == nullptr) { now = t; next = after = {}; crossing = false; }
            else if (crossing) after = t;
            else next = t;
        }
        /** Whether the filters before the ones set last are still wanted. */
        bool changing() const noexcept { return next[0] != nullptr; }
        /** Where in its block it begins, from the next clear() on: several filters then do their work at several moments. The sound is the same. */
        void startAt (int sample) noexcept { first = std::clamp (sample, 0, B - 1); }
        void clear() noexcept
        {
            if (used)
            {
                // (not the spectra: none of them is looked at until it is a new one, so that clearing takes no time to speak of)
                std::fill (x.begin(), x.end(), 0.0);
                for (auto& t : tail) std::fill (t.begin(), t.end(), 0.0);
            }
            used = false; pos = first; newest = known = 0; crossing = false;
            for (auto* t : { &next, &after }) if ((*t)[0] != nullptr) { now = *t; *t = {}; }
        }
        /** Adds to out[0 .. outs - 1]. */
        void run (const double* in, double* const* out, int n) noexcept
        {
            used = true;
            while (n > 0)
            {
                const int m = std::min (n, B - pos); double* const at = x.data() + B + pos;
                std::copy (in, in + m, at);
                for (int o = 0; o < outs; ++o)
                {
                    if (! crossing)
                    {
                        for (int i = 0; i < m; ++i) out[o][i] += tail[(size_t) o][(size_t) (pos + i)];
                        addDirect (now[(size_t) o]->head, at, out[o], m);
                        continue;
                    }
                    double* h = head[0].data(); double* g = head[1].data();
                    std::fill (h, h + m, 0.0); std::fill (g, g + m, 0.0);
                    addDirect (now[(size_t) o]->head, at, h, m); addDirect (next[(size_t) o]->head, at, g, m);
                    for (int i = 0; i < m; ++i)
                    {
                        const double a = (pos + i + 1.0) / B;
                        out[o][i] += (1.0 - a) * (h[i] + tail[(size_t) o][(size_t) (pos + i)]) + a * (g[i] + tailNext[(size_t) o][(size_t) (pos + i)]);
                    }
                }
                pos += m; in += m; n -= m;
                shift[0] = out[0] + m; if (outs > 1) shift[1] = out[1] + m;
                out = shift.data();
                if (pos == B) { step(); pos = 0; }
            }
        }

    private:
        int B = 128, outs = 1, room = 1, pos = 0, first = 0, newest = 0, known = 0;
        bool used = false, crossing = false;
        std::array<const Taps*, most> now {}, next {}, after {};
        std::array<double*, most> shift {};
        std::unique_ptr<Fft> fft;
        std::vector<double> x, time;
        Lanes heard, sum;
        std::vector<cd> bins;
        std::array<std::vector<double>, most> tail, tailNext, head;

        void tails (const Taps& t, std::vector<double>& to) noexcept
        {
            std::fill (sum.begin(), sum.end(), 0.0);
            for (int p = 0; p < std::min (t.parts, known); ++p)
                if (! t.silent[(size_t) p]) addProduct (sum.data(), heard.data() + (size_t) ((newest + p) % room) * 2u * (size_t) (B + 1), t.part (p), B + 1);
            join (sum.data(), bins, B + 1);
            fft->inverse (bins.data(), time.data());
            std::copy (time.begin() + B, time.end(), to.begin());
        }
        void step() noexcept
        {
            newest = (newest + room - 1) % room; known = std::min (known + 1, room);
            fft->forward (x.data(), bins.data());
            split (bins, heard.data() + (size_t) newest * 2u * (size_t) (B + 1), B + 1);
            if (crossing) { now = next; next = after; after = {}; }
            crossing = next[0] != nullptr;
            for (int o = 0; o < outs; ++o)
            {
                tails (*now[(size_t) o], tail[(size_t) o]);
                if (crossing) tails (*next[(size_t) o], tailNext[(size_t) o]);
            }
            std::copy (x.begin() + B, x.end(), x.begin());
        }
    };

    //==============================================================================
    /** A hall's filters: four microphones, each of two sides, each hearing both sides of the player. */
    struct HallTaps
    {
        static constexpr int mics = 4, paths = 4;              // left to left, left to right, right to left, right to right
        int block = 128, big = 2048, length = 0;
        std::array<std::array<Taps, paths>, mics> early;       // the taps before 2 * big
        /** From there on the hall is the same everywhere and has forgotten where the sound came from: the left side of the player
            goes to the left and the right to the right, each as loud as the two together would be. Half the work. */
        std::array<std::array<Taps, 2>, mics> late;
    };

    class Hall
    {
    public:
        static constexpr int mics = HallTaps::mics;

        void prepare (int blockSize, int longest)
        {
            B = blockSize; big = 16 * B; slices = big / B;
            earlyRoom = 2 * slices; lateRoom = std::max (1, (longest - 2 * big + big - 1) / big + 1);
            fft = std::make_unique<Fft> (2 * B); bigFft = std::make_unique<Fft> (2 * big);
            for (int c = 0; c < 2; ++c)
            {
                auto& s = side[(size_t) c];
                s.x.assign ((size_t) (2 * B), 0.0); s.heard.assign ((size_t) earlyRoom * 2u * (size_t) (B + 1), 0.0);
                for (auto& q : s.bigX) q.assign ((size_t) big, 0.0);
                s.bigHeard.assign ((size_t) lateRoom * 2u * (size_t) (big + 1), 0.0);
            }
            sum.assign (2u * (size_t) (B + 1), 0.0); time.assign ((size_t) (2 * B), 0.0); bins.assign ((size_t) (B + 1), cd());
            bigTime.assign ((size_t) (2 * big), 0.0); bigBins.assign ((size_t) (big + 1), cd()); mix.assign ((size_t) B, 0.0);
            for (auto& m : mic) for (auto& o : m)
            {
                o.tail.assign ((size_t) B, 0.0); o.bigSum.assign (2u * (size_t) (big + 1), 0.0);
                o.bigNow.assign ((size_t) big, 0.0); o.bigNext.assign ((size_t) big, 0.0);
            }
            used = true; clear();
        }
        void set (const HallTaps* t) noexcept { taps = t; clear(); }
        const HallTaps* current() const noexcept { return taps; }
        /** Each microphone's level: where it goes from here, over the block that follows. */
        void level (int m, double to) noexcept { gainTo[(size_t) m] = to; }
        void levelsAtOnce() noexcept { gain = gainTo; }
        bool heardAnything() const noexcept { return used; }

        void clear() noexcept
        {
            if (used)
            {
                for (auto& s : side)
                {
                    std::fill (s.x.begin(), s.x.end(), 0.0);
                    for (auto& q : s.bigX) std::fill (q.begin(), q.end(), 0.0);
                }
                for (auto& m : mic) for (auto& o : m)
                {
                    std::fill (o.tail.begin(), o.tail.end(), 0.0);
                    std::fill (o.bigNow.begin(), o.bigNow.end(), 0.0); std::fill (o.bigNext.begin(), o.bigNext.end(), 0.0);
                }
            }
            used = false; pos = newest = bigNewest = slice = writing = quiet = known = bigKnown = 0;
        }

        /** Adds what the microphones hear of l and r to outL and outR. */
        void run (const double* l, const double* r, double* outL, double* outR, int n) noexcept
        {
            if (taps == nullptr) return;
            bool any = false;
            for (int i = 0; i < n && ! any; ++i) { any = std::abs (l[i]) > 1.0e-12 || std::abs (r[i]) > 1.0e-12; }
            if (any) quiet = 0;
            else if (! used) { gain = gainTo; return; }                                 // at rest: nothing in, nothing left to come out
            else if (quiet > taps->length + 2 * big + B) { clear(); return; }
            else quiet += n;
            used = true;
            const double* in[2] { l, r }; double* out[2] { outL, outR };
            for (int at = 0; at < n;)
            {
                const int m = std::min (n - at, B - pos);
                for (int c = 0; c < 2; ++c) std::copy (in[c] + at, in[c] + at + m, side[(size_t) c].x.data() + B + pos);
                for (int k = 0; k < mics; ++k)
                {
                    const double g0 = gain[(size_t) k], g1 = gainTo[(size_t) k];
                    if (g0 == 0.0 && g1 == 0.0) continue;
                    // (a level moves the whole of its way in about 5 ms)
                    const double g2 = std::abs (g1 - g0) < 1.0e-6 ? g1 : g0 + (g1 - g0) * (1.0 - std::exp (-(double) m / (2.0 * B)));
                    for (int o = 0; o < 2; ++o)
                    {
                        auto& q = mic[(size_t) k][(size_t) o];
                        for (int i = 0; i < m; ++i) mix[(size_t) i] = q.tail[(size_t) (pos + i)] + q.bigNow[(size_t) (slice * B + pos + i)];
                        for (int c = 0; c < 2; ++c) addDirect (taps->early[(size_t) k][(size_t) (2 * c + o)].head, side[(size_t) c].x.data() + B + pos, mix.data(), m);
                        const double s = (g2 - g0) / m; double* to = out[o] + at;
                        for (int i = 0; i < m; ++i) to[i] += mix[(size_t) i] * (g0 + s * (i + 1));
                    }
                    gain[(size_t) k] = g2;
                }
                at += m; pos += m;
                if (pos == B) { step(); pos = 0; }
            }
        }

    private:
        struct Side { std::vector<double> x; std::array<std::vector<double>, 3> bigX; Lanes heard, bigHeard; };      // (three long blocks: two to work on, one coming in)
        struct Output { std::vector<double> tail, bigNow, bigNext; Lanes bigSum; };

        int B = 128, big = 2048, slices = 16, earlyRoom = 32, lateRoom = 1, pos = 0, newest = 0, bigNewest = 0, slice = 0, writing = 0, quiet = 0, known = 0, bigKnown = 0;
        bool used = false;
        std::array<bool, mics> working {};
        const HallTaps* taps = nullptr;
        std::unique_ptr<Fft> fft, bigFft;
        std::array<Side, 2> side;
        std::array<std::array<Output, 2>, mics> mic;
        std::array<double, mics> gain {}, gainTo {};
        std::vector<double> time, bigTime, mix;
        Lanes sum;
        std::vector<cd> bins, bigBins;

        bool listening (int k) const noexcept { return gain[(size_t) k] != 0.0 || gainTo[(size_t) k] != 0.0; }

        void step() noexcept
        {
            newest = (newest + earlyRoom - 1) % earlyRoom; known = std::min (known + 1, earlyRoom);
            const size_t lane = 2u * (size_t) (B + 1);
            for (auto& s : side)
            {
                fft->forward (s.x.data(), bins.data());
                split (bins, s.heard.data() + (size_t) newest * lane, B + 1);
                std::copy (s.x.begin() + B, s.x.end(), s.bigX[(size_t) writing].begin() + slice * B);
                std::copy (s.x.begin() + B, s.x.end(), s.x.begin());
            }
            for (int k = 0; k < mics; ++k)
            {
                if (! listening (k)) { for (auto& o : mic[(size_t) k]) std::fill (o.tail.begin(), o.tail.end(), 0.0); continue; }
                for (int o = 0; o < 2; ++o)
                {
                    std::fill (sum.begin(), sum.end(), 0.0);
                    for (int c = 0; c < 2; ++c)
                    {
                        const auto& t = taps->early[(size_t) k][(size_t) (2 * c + o)];
                        for (int p = 0; p < std::min (t.parts, known); ++p)
                            if (! t.silent[(size_t) p]) addProduct (sum.data(), side[(size_t) c].heard.data() + (size_t) ((newest + p) % earlyRoom) * lane, t.part (p), B + 1);
                    }
                    join (sum.data(), bins, B + 1);
                    fft->inverse (bins.data(), time.data());
                    std::copy (time.begin() + B, time.end(), mic[(size_t) k][(size_t) o].tail.begin());
                }
            }
            lateWork();
            if (++slice == slices)
            {
                // a long block is full, and what the one before it gave is ready: it is heard from the next sample on
                slice = 0;
                writing = (writing + 1) % 3;
                for (auto& m : mic) for (auto& o : m) std::swap (o.bigNow, o.bigNext);
            }
        }

        /** The long blocks' work, a sixteenth at a time while the next one comes in: the two spectra, then the products, then
            each microphone's sound back from its spectrum. */
        void lateWork() noexcept
        {
            const size_t lane = 2u * (size_t) (big + 1);
            if (slice == 0)
            {
                bigNewest = (bigNewest + lateRoom - 1) % lateRoom; bigKnown = std::min (bigKnown + 1, lateRoom);
                for (int k = 0; k < mics; ++k)
                {
                    working[(size_t) k] = listening (k);
                    for (auto& o : mic[(size_t) k]) std::fill (o.bigSum.begin(), o.bigSum.end(), 0.0);
                }
            }
            if (slice < 2)
            {
                auto& s = side[(size_t) slice];
                const auto& before = s.bigX[(size_t) ((writing + 1) % 3)]; const auto& last = s.bigX[(size_t) ((writing + 2) % 3)];
                std::copy (before.begin(), before.end(), bigTime.begin()); std::copy (last.begin(), last.end(), bigTime.begin() + big);
                bigFft->forward (bigTime.data(), bigBins.data());
                split (bigBins, s.bigHeard.data() + (size_t) bigNewest * lane, big + 1);
                return;
            }
            const int products = slices - 6;
            if (slice < 2 + products)
            {
                for (int k = 0; k < mics; ++k)
                {
                    if (! working[(size_t) k]) continue;
                    for (int o = 0; o < 2; ++o)
                    {
                        const auto& t = taps->late[(size_t) k][(size_t) o]; const int parts = std::min (t.parts, bigKnown), u = slice - 2;
                        auto& to = mic[(size_t) k][(size_t) o].bigSum;
                        for (int p = parts * u / products; p < parts * (u + 1) / products; ++p)
                            if (! t.silent[(size_t) p]) addProduct (to.data(), side[(size_t) o].bigHeard.data() + (size_t) ((bigNewest + p) % lateRoom) * lane, t.part (p), big + 1);
                    }
                }
                return;
            }
            const int k = slice - 2 - products;
            for (auto& o : mic[(size_t) k])
            {
                if (! working[(size_t) k]) { std::fill (o.bigNext.begin(), o.bigNext.end(), 0.0); continue; }
                join (o.bigSum.data(), bigBins, big + 1);
                bigFft->inverse (bigBins.data(), bigTime.data());
                std::copy (bigTime.begin() + big, bigTime.end(), o.bigNext.begin());
            }
        }
    };
}

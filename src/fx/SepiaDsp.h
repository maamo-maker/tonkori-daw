#pragma once

#include "Fx64.h"
#include "../engine/Fft.h"

/*  Sepia's sound (64-bit throughout): a cuttlefish. Its skin is a few million cells that open and close, and with them it
    takes on what is around it, or stands out from it. This does it to sound: it listens to the other tracks on its key input.

    The parts:

      hide or show  In 40 bands two levels are followed, its own and the others'. Hiding, it lets nothing of itself stand
                    higher than so far under the others: what sticks out is drawn in, up to Range. Showing, it goes where the
                    others leave room: it gives up the places they fill and grows where they are thin, and is no louder on the
                    whole than it was. With no others to hear, both rest, and it is heard as it is.
      the pattern   A cuttlefish has three. Uniform: one level for all of it (hiding, under them as a whole; showing, up and
                    down as they go). Mottle: in patches, as wide as Cell size says. Disruptive: patches too, and its outline is
                    broken: in each patch the beginning of a sound is set to one side and the rest of it to the other, in the
                    next patch the other way about.
      the wave      Dark bands that pass over its skin: a dip in level that travels through the pitches, up, down, against
                    each other left and right, or out from the middle; at a speed, or with the song. It stays as loud.
      the ink       Each hit leaves a dark copy of itself where it was, that fades, its high end first; and the sound itself
                    darts away to one side and comes back.

    Tested by group 279 (tests/SepiaTests.inc). */

namespace tonkori::fx::sepia
{
    using cd = std::complex<double>;
    static constexpr int bands = 40;

    struct Controls
    {
        double show = 0.0;                  // -1 hidden, 0 as it is, 1 shown
        double rangeDb = 18.0;              // the most any place is changed by
        double underDb = 6.0;               // hidden, it lies this far under the others
        double quickMs = 150.0;             // over how long both are listened to
        int pattern = 1;                    // 0 uniform, 1 mottle, 2 disruptive
        double cell = 0.5;                  // a patch's width, octaves
        double outline = 0.6;               // disruptive: how far a sound's beginning and the rest of it are set apart
        double wave = 0.0, waveHz = 0.7;    // the passing bands: how dark; how many a second
        double waveAt = -1.0, wavePerSample = 0.0;      // the song's place in bands at this block's first sample; under 0: a clock of its own
        int way = 0;                        // up, down, left against right, out from the middle
        double ink = 0.0, inkSeconds = 2.0, jet = 0.5;  // jet: how far it darts from its ink
    };

    /** What it is doing, for its window and its test. Levels and gains in dB. */
    struct State
    {
        std::array<double, bands> others {}, own {}, left {}, right {};
        double background = 0.0;            // 0: there are no others to hear; 1: there are
        double hidden = 0.0;                // how much of it lies under the others, 0 to 1
        double ink = 0.0;                   // how much of it hangs there
        double side = 0.0;                  // where it has darted to: -1 left, 1 right
        double wave = 0.0;                  // where the passing band is, 0 to 1
        int hits = 0;
    };

    //==============================================================================
    class Engine
    {
    public:
        void prepare (double r, int channels)
        {
            rate = r; chans = juce::jlimit (1, 64, channels);
            const int m = juce::jmax (1, juce::nextPowerOfTwo (juce::roundToInt (rate / 48000.0)));
            n = 2048 * m; hop = n / 4; lead = hop / 2; bins = n / 2 + 1;
            fft = std::make_unique<acoustics::Fft> (n);
            window.resize ((size_t) n); for (int i = 0; i < n; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * i / n);
            cap = 2 * n;
            ring.assign ((size_t) chans, std::vector<double> ((size_t) cap, 0.0)); wet = ring;
            keyRing.assign (2, std::vector<double> ((size_t) cap, 0.0));
            spec.assign ((size_t) chans, std::vector<cd> ((size_t) bins)); before = spec; keySpec.assign (2, std::vector<cd> ((size_t) bins));
            inkSize.assign ((size_t) chans, std::vector<double> ((size_t) bins, 0.0)); inkTurn = inkStep = inkSize;
            frame.assign ((size_t) n, 0.0); blend.assign ((size_t) bins, cd {}); for (auto& g : gains) g.assign ((size_t) bins, 1.0);
            dark.resize ((size_t) bins); for (int k = 0; k < bins; ++k) dark[(size_t) k] = 1.0 / (1.0 + k * rate / n / 700.0);

            // the bands: each a little wider than the last, but never narrower than one bin
            const double top = juce::jmin (20000.0, 0.45 * rate) * n / rate; double lo = 1.02, hi = 1.6;
            auto last = [] (double ratio) { double at = 2.0; for (int b = 1; b < bands; ++b) at = juce::jmax (at + 1.0, at * ratio); return at; };
            for (int i = 0; i < 60; ++i) { const double mid = 0.5 * (lo + hi); (last (mid) > top ? hi : lo) = mid; }
            centre[0] = 2.0; for (size_t b = 1; b < (size_t) bands; ++b) centre[b] = juce::jmax (centre[b - 1] + 1.0, centre[b - 1] * hi);
            for (size_t b = 0; b < (size_t) bands; ++b)
            {
                const double hz = centre[b] * rate / n; octave[b] = std::log2 (hz / 40.0);
                // how loud a band is to the ear, about: less in the deep, more above 2 kHz (as loudness meters have it)
                weight[b] = std::pow (hz * hz / (hz * hz + 38.0 * 38.0), 2.0) * (1.0 + 1.5 * std::pow (hz / 1700.0, 2.0) / (1.0 + std::pow (hz / 1700.0, 2.0)));
            }
            bandOf.resize ((size_t) bins); bandPart.resize ((size_t) bins);
            for (int k = 0; k < bins; ++k)
            {
                int b = 0; while (b < bands - 2 && centre[(size_t) b + 1] <= k) ++b;
                bandOf[(size_t) k] = b; bandPart[(size_t) k] = juce::jlimit (0.0, 1.0, (k - centre[(size_t) b]) / (centre[(size_t) b + 1] - centre[(size_t) b]));
            }
            reset();
        }

        void reset()
        {
            for (auto* s : { &ring, &wet, &keyRing, &inkSize, &inkTurn, &inkStep }) for (auto& q : *s) std::fill (q.begin(), q.end(), 0.0);
            for (auto* s : { &spec, &before, &keySpec }) for (auto& q : *s) std::fill (q.begin(), q.end(), cd {});
            for (auto& g : gains) std::fill (g.begin(), g.end(), 1.0);
            own.fill (0.0); others.fill (0.0); late.fill (0.0); law.fill (0.0); for (auto& g : now) g.fill (0.0);
            t = 0; task = tasks = 0; frameAt = 0; warm = 0; wetPart = 0.0; first = true; heardKey = false;
            fast = slow = 0.0; hits = 0; for (auto& h : hitAt) h = never; side = 0.0; away = 0.0; turnTo = 1.0;
            background = 0.0; keyLast = never; keyLong = keyFor = 0.0; hidden = 0.0; clock = 0.0; phase = 0.0; inkNow = 0.0; inkThere = false; seed = 0x5365706961ull;
        }

        int latency() const noexcept { return n + lead; }

        void set (const Controls& q) noexcept
        {
            c = q;
            if (first) { show.put (c.show); outline.put (c.pattern == 2 ? c.outline : 0.0); wave.put (c.wave); ink.put (c.ink); jet.put (c.jet); first = false; }
        }

        /** The sound, in place, and the others (or null). At most 32 samples at a time. */
        void process (double* const* io, int ch, const double* const* key, int keyChannels, int len) noexcept
        {
            ch = juce::jmin (ch, chans); keyChannels = key == nullptr ? 0 : juce::jmin (2, keyChannels); const int D = latency();
            const bool busy = c.show != 0.0 || show != 0.0 || c.wave > 0.0 || wave > 0.0 || c.ink > 0.0 || ink > 0.0 || (c.pattern == 2 && c.outline > 0.0) || outline > 0.0;
            for (int i = 0; i < len; ++i)
            {
                const auto w = (size_t) (t % cap); double in = 0.0;
                for (int k = 0; k < ch; ++k) { ring[(size_t) k][w] = io[k][i]; in = juce::jmax (in, std::abs (io[k][i])); }
                for (int k = ch; k < chans; ++k) ring[(size_t) k][w] = 0.0;
                for (int k = 0; k < 2; ++k) keyRing[(size_t) k][w] = k < keyChannels ? key[k][i] : 0.0;
                listen (in); ++t;
                // the frames, their work spread over the samples that follow
                if (t % hop == 0)
                {
                    if (busy) { task = 0; tasks = 2 * chans + 3; frameAt = t; heardKey = keyChannels > 0; keySides = juce::jmax (1, keyChannels); songAt = c.waveAt >= 0.0 ? c.waveAt + c.wavePerSample * (i + 1 - n / 2) : -1.0; ++warm; }
                    else { warm = 0; tasks = 0; background = 0.0; keyFor = 0.0; if (inkThere) forgetInk(); }
                }
                if (task < tasks) { const int due = (int) ((t - frameAt + 1) * tasks / lead) + 1; while (task < juce::jmin (tasks, due)) work (task++); }

                const bool ready = busy && warm > n / hop + 1;
                if (ready) { if (wetPart < 1.0) wetPart = juce::jmin (1.0, wetPart + 1.0 / (0.020 * rate)); } else if (wetPart > 0.0) wetPart = juce::jmax (0.0, wetPart - 1.0 / (0.020 * rate));
                const std::int64_t from = t - 1 - D; const auto at = (size_t) (((from % cap) + cap) % cap); const double part = wetPart * wetPart * (3.0 - 2.0 * wetPart);
                for (int k = 0; k < ch; ++k)
                {
                    double v = from >= 0 ? ring[(size_t) k][at] : 0.0; if (wetPart > 0.0) v += (wet[(size_t) k][at] - v) * part;
                    io[k][i] = v;
                }
                for (auto& q : wet) q[at] = 0.0;
            }
        }

        State state() const noexcept
        {
            State s; for (size_t b = 0; b < (size_t) bands; ++b) { s.others[b] = dbOf (others[b]); s.own[b] = dbOf (own[b]); s.left[b] = now[0][b]; s.right[b] = now[1][b]; }
            s.background = background; s.hidden = hidden; s.ink = inkNow * ink; s.side = side * away; s.wave = phase - std::floor (phase); s.hits = hits; return s;
        }

    private:
        static constexpr std::int64_t never = -((std::int64_t) 1 << 40);
        double rate = 48000.0; int chans = 2, n = 2048, hop = 512, lead = 256, bins = 1025; std::int64_t cap = 4096, t = 0;
        Controls c; bool first = true;
        /** A control on its way, a step each frame: it sets off gently and arrives gently. */
        struct Slow
        {
            double v = 0.0, u = 0.0; operator double() const noexcept { return v; }
            void put (double x) noexcept { v = u = x; }
            void go (double to, double by) noexcept { if (v == to && u == to) return; u += (to - u) * by; v += (u - v) * by; if (std::abs (v - to) < 1.0e-6 && std::abs (u - to) < 1.0e-6) v = u = to; }
        };
        Slow show, outline, wave, ink, jet;
        std::unique_ptr<acoustics::Fft> fft; std::vector<double> window, frame, dark, bandPart; std::vector<int> bandOf;
        std::vector<std::vector<double>> ring, wet, keyRing; std::vector<std::vector<cd>> spec, before, keySpec;
        std::array<double, bands> centre {}, octave {}, weight {}, own {}, others {}, late {}, law {}; std::array<std::array<double, bands>, 2> now {};
        std::array<std::vector<double>, 2> gains;
        int task = 0, tasks = 0, warm = 0, keySides = 1; std::int64_t frameAt = 0; double wetPart = 0.0, songAt = -1.0; bool heardKey = false;
        double background = 0.0, keyLong = 0.0, keyFor = 0.0, hidden = 0.0, clock = 0.0, phase = 0.0; std::int64_t keyLast = never;
        double fast = 0.0, slow = 0.0, side = 0.0, away = 0.0, turnTo = 1.0; int hits = 0; std::array<std::int64_t, 4> hitAt {};
        std::vector<std::vector<double>> inkSize, inkTurn, inkStep; double inkNow = 0.0; bool inkThere = false; std::uint64_t seed = 1;

        double random() noexcept { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (double) (seed >> 11) * 0x1.0p-53; }
        static double dbOf (double p) noexcept { return 10.0 * std::log10 (juce::jmax (1.0e-24, p)); }
        static double powerOf (double db) noexcept { return std::pow (10.0, 0.1 * db); }
        static double smooth (double a, double b, double x) noexcept { const double q = juce::jlimit (0.0, 1.0, (x - a) / (b - a)); return q * q * (3.0 - 2.0 * q); }

        void listen (double in) noexcept
        {
            fast = in > fast ? fast + (in - fast) * juce::jmin (1.0, 2200.0 / rate) : fast * (1.0 - 33.0 / rate);
            const bool hit = fast > 2.2 * slow && fast > 1.0e-3 && t - hitAt[0] > (std::int64_t) (0.09 * rate);
            slow = in > slow ? slow + (in - slow) * (28.0 / rate) : slow * (1.0 - 4.0 / rate);
            if (hit) { for (size_t k = hitAt.size() - 1; k > 0; --k) hitAt[k] = hitAt[k - 1]; hitAt[0] = t; ++hits; slow = juce::jmax (slow, fast * 0.6); }
        }

        //==============================================================================
        void work (int which) noexcept
        {
            auto hear = [&] (const std::vector<double>& from, std::vector<cd>& to) { auto at = (size_t) ((((frameAt - n) % cap) + cap) % cap); for (int i = 0; i < n; ++i) { frame[(size_t) i] = from[at] * window[(size_t) i]; if (++at == (size_t) cap) at = 0; } fft->forward (frame.data(), to.data()); };
            if (which < chans) { auto k = (size_t) which; if (c.ink > 0.0 || ink > 0.0) std::swap (spec[k], before[k]); hear (ring[k], spec[k]); return; }
            which -= chans; if (which < 2) { if (which < keySides && heardKey) hear (keyRing[(size_t) which], keySpec[(size_t) which]); return; }
            which -= 2; if (which == 0) { weigh(); return; }
            const auto k = (size_t) (which - 1); auto& s = spec[k]; const auto& g = gains[k & 1];
            if (inkThere || c.ink > 0.0 || ink > 0.0) { if (k == 0) startInk(); bleed (k); for (int q = 0; q < bins; ++q) { const auto a = (size_t) q; blend[a] = s[a] * g[a] + (inkSize[k][a] > 0.0 ? std::polar (inkSize[k][a] * inkGain, inkTurn[k][a]) : cd {}); } if (k + 1 == (size_t) chans) endInk(); fft->inverse (blend.data(), frame.data()); }
            else { for (int q = 0; q < bins; ++q) s[(size_t) q] *= g[(size_t) q]; fft->inverse (s.data(), frame.data()); }
            auto& to = wet[k]; auto at = (size_t) ((((frameAt - n) % cap) + cap) % cap); for (int i = 0; i < n; ++i) { to[at] += frame[(size_t) i] * window[(size_t) i] * (1.0 / 1.5); if (++at == (size_t) cap) at = 0; }
        }

        /** Each band's level, of power with a full-scale sine as 1: the mean of these channels. */
        std::array<double, bands> levels (const std::vector<std::vector<cd>>& of, int count) const noexcept
        {
            std::array<double, bands> p {}; const double unit = 32.0 / (3.0 * n * (double) n) / juce::jmax (1, count);
            for (int k = 1; k < bins; ++k) { double q = 0.0; for (int s = 0; s < count; ++s) q += std::norm (of[(size_t) s][(size_t) k]); const auto b = (size_t) bandOf[(size_t) k]; const double f = bandPart[(size_t) k]; p[b] += q * unit * (1.0 - f); p[b + 1] += q * unit * f; }
            return p;
        }
        /** What is done to each band in this frame. */
        void weigh() noexcept
        {
            const double each = hop / rate, step = 1.0 - std::exp (-each / 0.030); show.go (c.show, step); outline.go (c.pattern == 2 ? c.outline : 0.0, step); wave.go (c.wave, step); ink.go (c.ink, step); jet.go (c.jet, step);
            const auto mine = levels (spec, chans); std::array<double, bands> its {}; if (heardKey) its = levels (keySpec, keySides);

            // how loud both are: up a good deal sooner than down
            const double tau = juce::jmax (0.004, c.quickMs * 0.001), up = 1.0 - std::exp (-each / (0.2 * tau)), down = 1.0 - std::exp (-each / tau);
            double keyAll = 0.0, keyNow = 0.0, ownAll = 0.0, most = 0.0; const bool begins = warm <= 1;
            for (size_t b = 0; b < (size_t) bands; ++b)
            {
                auto follow = [&] (double& v, double to) { v = begins ? to : v + (to - v) * (to > v ? up : down); if (v < 1.0e-24) v = 0.0; }; follow (own[b], mine[b]); follow (others[b], its[b]);
                keyAll += others[b] * weight[b]; ownAll += own[b] * weight[b]; keyNow += its[b]; most = juce::jmax (most, own[b]);
            }
            // are there others? They may be silent for a bar's worth of time before it comes out
            if (keyNow > 1.0e-7) { keyLast = frameAt; }
            const bool there = frameAt - keyLast < (std::int64_t) (1.5 * rate); background += ((there ? 1.0 : 0.0) - background) * (1.0 - std::exp (-each / (there ? 0.06 : 0.6))); if (! there && background < 1.0e-4) { background = 0.0; keyFor = 0.0; }
            // (how loud they have been: over all there has been of them at first, then over the last four seconds)
            if (keyNow > 1.0e-7) { const double is = dbOf (keyAll); keyLong = keyFor > 0.0 ? keyLong + (is - keyLong) * juce::jmax (1.0 - std::exp (-each / 4.0), each / (keyFor + each)) : is; keyFor += each; }

            // ---- hide or show
            std::array<double, bands> want {}; const double range = c.rangeDb, x = show;
            if (background > 0.0 && x != 0.0 && ownAll > 1.0e-14)
            {
                if (c.pattern == 0)
                {
                    const double g = x < 0.0 ? juce::jlimit (-range, 0.0, dbOf (keyAll) - c.underDb - dbOf (ownAll)) : juce::jlimit (-range, range, dbOf (keyAll) - keyLong); want.fill (g);
                }
                else
                {
                    std::array<double, bands> k {}, s {}; const double wide = 0.5 * juce::jmax (0.05, c.cell), least = keyAll * 1.0e-6 + 1.0e-14;
                    for (size_t b = 0; b < (size_t) bands; ++b) for (size_t q = 0; q < (size_t) bands; ++q) { const double w = 1.0 - std::abs (octave[q] - octave[b]) / wide; if (w > 0.0 || q == b) { k[b] += others[q] * juce::jmax (w, 1.0e-3); s[b] += own[q] * juce::jmax (w, 1.0e-3); } }
                    if (x < 0.0) for (size_t b = 0; b < (size_t) bands; ++b) want[b] = juce::jlimit (-range, 0.0, dbOf (k[b]) - c.underDb - dbOf (s[b] + 1.0e-14));
                    else
                    {
                        // where it is strong beside them it grows, where it is weak it gives way: about a middle that leaves it as loud
                        std::array<double, bands> d {}, grows {}; for (size_t b = 0; b < (size_t) bands; ++b) { d[b] = dbOf (s[b] + 1.0e-16) - dbOf (juce::jmax (k[b], least)); grows[b] = smooth (-66.0, -46.0, dbOf (own[b]) - dbOf (most)); }
                        auto at = [&] (size_t b, double mid) { const double g = range * std::tanh ((d[b] - mid) / (range + 6.0)); return g > 0.0 ? g * grows[b] : g; };
                        double lo = -260.0, hi = 260.0; for (int i = 0; i < 40; ++i) { const double mid = 0.5 * (lo + hi); double p = 0.0; for (size_t b = 0; b < (size_t) bands; ++b) p += own[b] * weight[b] * powerOf (at (b, mid)); (p > ownAll ? lo : hi) = mid; }
                        for (size_t b = 0; b < (size_t) bands; ++b) want[b] = at (b, 0.5 * (lo + hi));
                    }
                }
            }
            const double settle = begins ? 1.0 : 1.0 - std::exp (-each / 0.015); for (size_t b = 0; b < (size_t) bands; ++b) { law[b] += (want[b] * std::abs (x) * background - law[b]) * settle; if (std::abs (law[b]) < 1.0e-9) law[b] = 0.0; }

            // ---- the passing bands: a dip that travels, made up for so it stays as loud
            clock += c.waveHz * each; phase = songAt >= 0.0 ? songAt : clock; const double deep = 24.0 * wave; double raise = 0.0;
            auto dip = [] (double at) { const double h = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * at); return h * std::sqrt (h); };
            if (deep > 0.0) { double p = 0.0; for (int i = 0; i < 32; ++i) p += powerOf (-deep * dip (i / 32.0)) / 32.0; raise = -dbOf (p); }

            // ---- where it has darted to
            const std::int64_t middle = frameAt - n / 2; double age = 1.0e9; int which = 0; for (size_t k = 0; k < hitAt.size(); ++k) if (hitAt[k] <= middle && hitAt[k] != never) { age = (double) (middle - hitAt[k]) / rate; which = hits - (int) k; break; }
            const double darts = c.ink > 0.0 || ink > 0.0 ? 1.0 : 0.0, to = age > 0.010 && age < 0.130 ? darts : 0.0; if (to > 0.0) turnTo = which & 1 ? 1.0 : -1.0;
            away += (to - away) * (1.0 - std::exp (-each / (to > away ? 0.018 : juce::jlimit (0.12, 2.0, 0.22 * c.inkSeconds)))); if (away < 1.0e-6) away = 0.0; if (away == 0.0) side = turnTo; else side += (turnTo - side) * (1.0 - std::exp (-each / 0.03));
            inkGain = ink; const double gone = away * jet * juce::jmin (1.0, 4.0 * ink);

            double over = 0.0, whole = 0.0;
            for (size_t b = 0; b < (size_t) bands; ++b)
            {
                // the beginning of a sound: a patch that is suddenly louder than it has been
                const double wasP = late[b]; late[b] += (mine[b] - late[b]) * (begins ? 1.0 : 1.0 - std::exp (-each / 0.070)); const double begin = outline > 0.0 ? smooth (2.5, 8.0, dbOf (mine[b] + 1.0e-14) - dbOf (wasP + 1.0e-14)) : 0.0;
                const double patch = juce::jlimit (-1.0, 1.0, 1.6 * std::cos (acoustics::pi * octave[b] / juce::jmax (0.05, c.cell))), apart = outline * patch * (2.0 * begin - 1.0), x9 = octave[b] / 9.0;
                for (size_t s = 0; s < 2; ++s)
                {
                    double g = law[b];
                    if (deep > 0.0) { const double at = c.way == 0 ? 1.5 * x9 - phase : (c.way == 1 ? 1.5 * x9 + phase : (c.way == 2 ? (s == 0 ? 1.5 * x9 - phase : 1.5 * x9 + phase) : 3.0 * std::abs (x9 - 0.5) - phase)); g += raise - deep * dip (at); }
                    const double way = s == 0 ? -1.0 : 1.0;
                    if (chans > 1) { if (apart != 0.0) g += dbOf (1.0 + way * 0.98 * apart); if (gone > 0.0) g += dbOf (1.0 + way * 0.94 * side * gone) - 7.0 * gone; }
                    else { g += 6.0 * apart; g -= 10.0 * gone; }
                    now[s][b] = juce::jlimit (-90.0, 30.0, g);
                }
                const double out = own[b] * weight[b] * powerOf (law[b]); whole += out; over += out * smooth (-3.0, 6.0, dbOf (out + 1.0e-14) - dbOf (others[b] * weight[b] + 1.0e-14));
            }
            hidden += ((background > 0.0 && whole > 1.0e-13 ? background * (1.0 - over / whole) : 0.0) - hidden) * (1.0 - std::exp (-each / 0.12));
            for (size_t s = 0; s < 2; ++s) for (int k = 0; k < bins; ++k) { const auto b = (size_t) bandOf[(size_t) k]; gains[s][(size_t) k] = std::exp ((now[s][b] + (now[s][b + 1] - now[s][b]) * bandPart[(size_t) k]) * 0.11512925464970228); }
        }

        //==============================================================================
        // the ink: how much of it hangs in each bin, how it turns from frame to frame, and that it loses its way as it goes
        std::vector<cd> blend; double inkGain = 0.0, inkMost = 0.0; bool takes = false;
        void forgetInk() noexcept { for (auto* s : { &inkSize, &inkTurn, &inkStep }) for (auto& q : *s) std::fill (q.begin(), q.end(), 0.0); inkThere = false; inkNow = 0.0; }
        void startInk() noexcept
        {
            const std::int64_t middle = frameAt - n / 2; takes = false; for (auto h : hitAt) if (h != never && middle >= h && middle < h + (std::int64_t) (0.060 * rate)) takes = c.ink > 0.0; inkMost = 0.0;
        }
        void bleed (size_t k) noexcept
        {
            const double each = hop / rate, life = juce::jmax (0.05, c.inkSeconds); auto &size = inkSize[k], &turn = inkTurn[k], &step = inkStep[k]; const auto &is = spec[k], &was = before[k]; double most = 0.0;
            for (int q = 1; q < bins; ++q)
            {
                const auto a = (size_t) q; double& s = size[a]; if (s > 0.0) { s *= std::exp (-6.907755 * each * (1.0 + q * rate / n / 2500.0) / life); if (s < 1.0e-9 * n) s = 0.0; }
                turn[a] = std::remainder (turn[a] + step[a] + (random() - 0.5) * 0.9, 2.0 * acoustics::pi);
                if (takes) { const double here = std::abs (is[a]) * dark[a]; if (here > s && here > 1.0e-7 * n) { s = here; const cd by = is[a] * std::conj (was[a]); step[a] = std::norm (by) > 0.0 ? std::arg (by) : 0.0; turn[a] = std::arg (is[a]); } }
                most = juce::jmax (most, s);
            }
            inkMost = juce::jmax (inkMost, most);
        }
        void endInk() noexcept { inkThere = inkMost > 0.0; inkNow = juce::jlimit (0.0, 1.0, 1.0 + dbOf (inkMost * inkMost * 16.0 / ((double) n * n)) / 60.0); }

    };
}

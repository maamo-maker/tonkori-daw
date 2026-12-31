#pragma once

#include "Fx64.h"
#include "../engine/Fft.h"

/*  Pallium's sound (64-bit throughout): a vampire squid. In danger it draws its arms and web back over its body and is
    inside out; it has no ink, and lets go a cloud of light; its lights go on after it has gone. This does it to sound.

    The parts, in the order the sound meets them:

      the cloak     Turn. In each of 30 bands two levels are followed: how loud it is now, and how loud it has been. Up to half
                    way the quiet is raised to the loud; from there the loud sinks, until what was loudest is as quiet as the
                    quietest and the gaps, the room and the breath stand where the hits were. What is below Air is not brought
                    forward, so silence stays silent. On the whole it stays as loud as it was, and no band comes out more than 6 dB
                    over the loudest it has been. At 0 the input itself is heard, to the bit.
      the lights    Glow. Up to 160 partials of what is heard are found, their pitch from how far each turns between two
                    frames; each keeps its own oscillator. While its partial sounds, a light only makes up what is missing of
                    it, so nothing is heard twice; when the sound has gone the light rings on, for as long as Glow time says,
                    the high ones less long. However many
                    are left, together they are no louder than the loudest the sound has been. A light begins a few cents wide and narrows to a pure tone as it dies, as the
                    animal's shrink while they fade. They can pulse, one to three times a second or on the song's notes.
      the cloud     Each hit lets go up to 1,000 sparks: grains of the hit itself, scattered over the time after it, each
                    with a place, a pitch and a fading of its own.
      the snow      What the hits leave (tails, breath, noise) is gathered and rolled together, over up to eight bars; then
                    the ball falls, an octave down as it goes.

    Tested by group 277 (tests/PalliumTests.inc). */

namespace tonkori::fx::pallium
{
    using cd = std::complex<double>;

    struct Controls
    {
        double turn = 0.0;                  // 0 as it is, 1 inside out
        double quickMs = 80.0;              // how soon after a hit the quiet comes forward
        double airDb = -70.0;               // the quietest it still works on
        double glow = 0.0, glowSeconds = 6.0;
        double flashHz = 0.0;               // 0 steady
        double flashAt = -1.0;              // the song's place in pulses at this block's first sample; under 0: a clock of its own
        double cloud = 0.0, cloudSeconds = 3.0;
        int sparks = 0;                     // their pitch: as it was, an octave up, octaves, fifths and octaves, anywhere
        double snow = 0.0;
        double fallsAt = -1.0;              // the song's place, in stretches of gathering
        double stretchSeconds = 4.0, barSeconds = 2.0;
        double body = 1.0;                  // the sound itself, turned or not
    };

    /** What it is doing, for its window and its test. */
    struct State
    {
        double turn = 0.0;
        std::array<double, 8> lights {};    // how bright, by pitch: the lowest first
        double glow = 0.0;                  // all of them together
        int ringing = 0;                    // how many lights are lit
        int hits = 0, sparks = 0;           // hits so far; sparks still to come or sounding
        double gathered = 0.0;              // 0 to 1: how large the ball is
        double falling = 0.0;               // 0: no ball falls; else how far it has fallen, to 1
    };

    //==============================================================================
    class Engine
    {
    public:
        static constexpr int bands = 30, mostLights = 160, mostSparks = 4096, sparksAHit = 1000;
        static constexpr double cloudMost = 10.0, snowSeconds = 2.5;

        void prepare (double r, int channels)
        {
            rate = r; chans = juce::jlimit (1, 64, channels);
            const int m = juce::jmax (1, juce::nextPowerOfTwo (juce::roundToInt (rate / 48000.0)));
            n = 1024 * m; hop = n / 4; lead = hop / 2; bins = n / 2 + 1;
            na = 4096 * m; hopA = na / 4; binsA = na / 2 + 1;
            fft = std::make_unique<acoustics::Fft> (n); fftA = std::make_unique<acoustics::Fft> (na);
            auto hann = [] (std::vector<double>& w, int size) { w.resize ((size_t) size); for (int i = 0; i < size; ++i) w[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * i / size); };
            hann (window, n); hann (windowA, na);

            // the memory: as long as a cloud lasts (less with very many channels: 96 MB at most)
            const auto wanted = (std::int64_t) ((cloudMost + 1.0) * rate) + na, most = (std::int64_t) (96 << 20) / 8 / chans;
            cap = std::max<std::int64_t> (4 * na, std::min (wanted, most));
            ring.assign ((size_t) chans, std::vector<double> ((size_t) cap, 0.0));
            wet.assign ((size_t) chans, std::vector<double> ((size_t) (2 * n), 0.0));
            spec.assign ((size_t) chans, std::vector<cd> ((size_t) bins));
            now.assign ((size_t) chans, std::vector<cd> ((size_t) binsA)); before = now;
            power.assign ((size_t) binsA, 0.0); frame.assign ((size_t) na, 0.0); gains.assign ((size_t) bins, 1.0);
            snowLen = (int) (snowSeconds * rate); hearing = 1.0 - std::exp (-1.0 / (0.1 * rate));
            for (auto& b : ball) b.assign ((size_t) chans, std::vector<double> ((size_t) snowLen, 0.0));
            for (auto& l : light) { l.at.assign ((size_t) chans, {}); l.to = l.at; }
            sum.assign ((size_t) chans, 0.0); low.assign ((size_t) chans, 0.0); cloudOut.assign ((size_t) chans, std::array<double, 32> {}); lightOut = cloudOut;

            // the bands: a third of an octave each, or a bin where that is narrower
            const double top = juce::jmin (20000.0, 0.45 * rate), each = std::pow (top / 45.0, 1.0 / (bands - 1));
            for (int b = 0; b < bands; ++b) centre[(size_t) b] = 45.0 * std::pow (each, b) * n / rate;
            bandOf.resize ((size_t) bins); bandPart.resize ((size_t) bins); norm.fill (0.0);
            for (int k = 0; k < bins; ++k)
            {
                int b = 0; while (b < bands - 2 && centre[(size_t) b + 1] <= k) ++b;
                bandOf[(size_t) k] = b; bandPart[(size_t) k] = juce::jlimit (0.0, 1.0, (k - centre[(size_t) b]) / (centre[(size_t) b + 1] - centre[(size_t) b]));
            }
            reset();
        }

        void reset()
        {
            for (auto& q : ring) std::fill (q.begin(), q.end(), 0.0);
            for (auto& q : wet) std::fill (q.begin(), q.end(), 0.0);
            for (auto* s : { &now, &before }) for (auto& q : *s) std::fill (q.begin(), q.end(), cd {});
            std::fill (gains.begin(), gains.end(), 1.0); std::fill (low.begin(), low.end(), 0.0);
            loud.fill (-200.0); level.fill (-200.0);
            t = 0; task = tasks = 0; taskA = tasksA = 0; frameAt = frameAtA = 0; warm = 0; wetPart = wasIn = wasOut = 0.0; framesA = 0;
            turn.put (c.turn); body.put (c.body); glow.put (c.glow); cloud.put (c.cloud); snow.put (c.snow); first = true;
            for (auto& l : light) l.on = false;
            waiting = 0; playing = 0; hits = 0; fast = slow = 0.0; lastHit = -((std::int64_t) 1 << 40); seed = 0x50616C6C69756Dull;
            peak = -200.0; envelope = 0.0; gather = 0.0; lift = 0.0; writing = 0; writeAt = filled = 0; falls = false; fallAge = 0; stretch = -1.0e18; flashClock = 0.0; pulse = 1.0; shone = heard = loudest_ = 0.0; room = 1.0; settling = setTo = wasRaw = up = make = hearingLong = 0.0; unlift = unmake = 1.0; stretchEnd = 0;
        }

        int latency() const noexcept { return n + lead; }

        void set (const Controls& q) noexcept
        {
            c = q;
            if (first) { turn.put (c.turn); body.put (c.body); glow.put (c.glow); cloud.put (c.cloud); snow.put (c.snow); first = false; }
            slide = 1.0 - std::exp (-1.0 / (0.007 * rate));
            // the snow falls when the song passes from one stretch to the next
            const double s = std::floor (c.fallsAt);
            if (c.fallsAt >= 0.0 && s != stretch) { if (stretch > -1.0e17 && c.snow > 0.0) letFall(); stretch = s; }
        }

        /** At most 32 samples at a time. */
        void process (double* const* io, int ch, int len) noexcept
        {
            ch = juce::jmin (ch, chans);
            const int D = latency();
            const bool turns = c.turn > 0.0 || turn > 0.0 || wetPart > 0.0, glows = c.glow > 0.0 || glow > 0.0;
            for (int k = 0; k < ch; ++k) { std::fill_n (cloudOut[(size_t) k].begin(), len, 0.0); std::fill_n (lightOut[(size_t) k].begin(), len, 0.0); }
            // the lights and the sparks, a short stretch at a time
            stretchEnd = t + len;
            if (glows) shine (ch, len);
            for (int i = 0; i < len; ++i)
            {
                double in = 0.0;
                for (int k = 0; k < ch; ++k) { ring[(size_t) k][(size_t) (t % cap)] = io[k][i]; in = juce::jmax (in, std::abs (io[k][i])); }
                heard += (in * in - heard) * hearing;
                listen (io, ch, i, in);
                ++t;
                // the frames, their work spread over the samples that follow
                if (t % hop == 0) { if (turns) { task = 0; tasks = 2 * chans + 1; frameAt = t; ++warm; } else { warm = 0; tasks = 0; } }
                if (task < tasks) { const int due = (int) ((t - frameAt + 1) * tasks / lead) + 1; while (task < juce::jmin (tasks, due)) cloakWork (task++); }
                if (t % hopA == 0) { if (glows) { taskA = 0; tasksA = chans + 1; frameAtA = t; } else { framesA = 0; tasksA = 0; } }
                if (taskA < tasksA) { const int due = (int) ((t - frameAtA) * tasksA / (hopA / 2)) + 1; while (taskA < juce::jmin (tasksA, due)) lightWork (taskA++); }

                turn.go (c.turn, slide); body.go (c.body, slide); glow.go (c.glow, slide); cloud.go (c.cloud, slide); snow.go (c.snow, slide);
                // the cloak is heard once its frames are whole, and until it has turned all the way back
                const bool ready = warm > n / hop + 1 && (c.turn > 0.0 || turn > 0.0);
                if (ready) { if (wetPart < 1.0) wetPart = juce::jmin (1.0, wetPart + 1.0 / (0.020 * rate)); } else if (wetPart > 0.0) wetPart = juce::jmax (0.0, wetPart - 1.0 / (0.020 * rate));

                const std::int64_t from = t - 1 - D;
                const size_t w = (size_t) (((from % (2 * n)) + 2 * n) % (2 * n));
                double was = 0.0, is = 0.0;
                for (int k = 0; k < ch; ++k)
                {
                    double v = from >= 0 ? ring[(size_t) k][(size_t) (from % cap)] : 0.0;
                    if (wetPart > 0.0) { was = juce::jmax (was, std::abs (v)); is = juce::jmax (is, std::abs (wet[(size_t) k][w])); }
                    if (wetPart > 0.0) v += (wet[(size_t) k][w] - v) * wetPart * wetPart * (3.0 - 2.0 * wetPart);
                    wet[(size_t) k][w] = 0.0;
                    sum[(size_t) k] = v * body;
                }
                if (wetPart > 0.0) { wasIn += (was * was - wasIn) * hearingLong; wasOut += (is * is * unmake - wasOut) * hearingLong; wasRaw += (is * is * unmake * unlift - wasRaw) * hearingLong; } else wasIn = wasOut = wasRaw = up = make = 0.0;
                if (falls) fall (ch);
                for (int k = 0; k < ch; ++k) io[k][i] = sum[(size_t) k];
            }
            if (glows) for (int k = 0; k < ch; ++k) for (int i = 0; i < len; ++i) io[k][i] += lightOut[(size_t) k][(size_t) i];
            if (waiting + playing > 0)
            {
                scatter (ch, len);
                const double a = 1.0 - std::exp (-2.0 * acoustics::pi * 250.0 / rate);
                for (int k = 0; k < ch; ++k) for (int i = 0; i < len; ++i) { auto& l = low[(size_t) k]; const double x = cloudOut[(size_t) k][(size_t) i]; l += (x - l) * a; io[k][i] += (x - l) * cloud; }
            }
        }

        State state() const noexcept
        {
            State s; s.turn = turn.v; s.hits = hits; s.sparks = waiting + playing;
            for (auto& l : light) if (l.on && l.out > 1.0e-6)
            {
                ++s.ringing;
                const int b = juce::jlimit (0, 7, (int) std::floor (std::log2 (juce::jmax (1.0, l.hz) / 90.0) * 1.15));
                s.lights[(size_t) b] = juce::jmax (s.lights[(size_t) b], l.out * glow * pulse); s.glow = juce::jmax (s.glow, l.out * glow * pulse);
            }
            s.gathered = (double) filled / juce::jmax (1, snowLen);
            s.falling = falls ? juce::jmax (0.001, (double) fallAge / (double) std::max<std::int64_t> (1, fallLen)) : 0.0;
            return s;
        }

    private:
        double rate = 48000.0, slide = 0.01, hearing = 0.001;
        int chans = 2, n = 1024, hop = 256, lead = 128, bins = 513, na = 4096, hopA = 1024, binsA = 2049;
        std::int64_t cap = 0, t = 0;
        Controls c; bool first = true;
        /** A control on its way: it sets off gently and arrives gently. */
        struct Slow
        {
            double v = 0.0, u = 0.0;
            operator double() const noexcept { return v; }
            void put (double x) noexcept { v = u = x; }
            void go (double to, double by) noexcept { if (v == to && u == to) return; u += (to - u) * by; v += (u - v) * by; if (std::abs (v - to) < 1.0e-7 && std::abs (u - to) < 1.0e-7) v = u = to; }
        };
        Slow turn, body, glow, cloud, snow;
        std::vector<std::vector<double>> ring; std::vector<double> sum;
        std::uint64_t seed = 1;

        double random() noexcept { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (double) (seed >> 11) * 0x1.0p-53; }
        static double dbOf (double p) noexcept { return 10.0 * std::log10 (juce::jmax (1.0e-24, p)); }
        static double linear (double db) noexcept { return std::pow (10.0, db * 0.05); }

        //==============================================================================
        // the cloak
        std::unique_ptr<acoustics::Fft> fft;
        std::vector<double> window, gains, frame, bandPart; std::vector<int> bandOf;
        std::vector<std::vector<double>> wet; std::vector<std::vector<cd>> spec;
        std::array<double, bands> centre {}, loud {}, level {}, norm {};
        int task = 0, tasks = 0, warm = 0; std::int64_t frameAt = 0; double wetPart = 0.0, wasIn = 0.0, wasOut = 0.0, settling = 0.0, setTo = 0.0, wasRaw = 0.0, up = 0.0, make = 0.0, unlift = 1.0, unmake = 1.0, hearingLong = 0.0;       // up: what has sunk is raised by, make: all of it, dB; un-: that taken off again, in power

        void cloakWork (int which) noexcept
        {
            if (which < chans)
            {
                const auto& from = ring[(size_t) which]; std::int64_t at = (((frameAt - n) % cap) + cap) % cap;
                for (int i = 0; i < n; ++i) { frame[(size_t) i] = from[(size_t) at] * window[(size_t) i]; if (++at == cap) at = 0; }
                fft->forward (frame.data(), spec[(size_t) which].data());
                return;
            }
            if (which == chans) { weigh(); return; }
            auto& s = spec[(size_t) (which - chans - 1)]; auto& to = wet[(size_t) (which - chans - 1)];
            for (int k = 0; k < bins; ++k) s[(size_t) k] *= gains[(size_t) k];
            fft->inverse (s.data(), frame.data());
            size_t at = (size_t) ((((frameAt - n) % (2 * n)) + 2 * n) % (2 * n));
            for (int i = 0; i < n; ++i) { to[at] += frame[(size_t) i] * window[(size_t) i] * (1.0 / 1.5); if (++at == (size_t) (2 * n)) at = 0; }
        }
        /** Each band's level now and lately, and what the cloak does to it. All channels by one gain, so the image stays. */
        void weigh() noexcept
        {
            std::array<double, bands> p {};
            for (int k = 1; k < bins; ++k)
            {
                double q = 0.0; for (auto& s : spec) q = juce::jmax (q, std::norm (s[(size_t) k]));
                const int b = bandOf[(size_t) k]; const double f = bandPart[(size_t) k];
                p[(size_t) b] += q * (1.0 - f); p[(size_t) b + 1] += q * f;
            }
            const double unit = 32.0 / (3.0 * n * (double) n), fallNow = 1.0 - std::exp (-(double) hop / (rate * juce::jmax (0.001, c.quickMs * 0.001))), fallLate = 2.0 * hop / rate;
            const double tn = turn; std::array<double, bands> g {};
            for (size_t b = 0; b < (size_t) bands; ++b)
            {
                const double l = dbOf (p[b] * unit);
                level[b] = l > level[b] ? l : level[b] + (l - level[b]) * fallNow;
                loud[b] = juce::jmax (loud[b] - fallLate, level[b]);
                const double quiet = juce::jmax (c.airDb, loud[b] - 90.0), span = loud[b] - quiet;
                if (span <= 0.0) { g[b] = 0.0; continue; }
                const double raise = span * juce::jmin (tn, 1.0 - tn), at = juce::jmax (level[b], quiet);
                g[b] = tn * (loud[b] + quiet - 2.0 * at) + raise - 2.0 * juce::jmin (60.0, at - level[b]) * juce::jmin (1.0, 4.0 * tn);
            }
            // turned, it is as loud on the whole as it was, slowly (sooner while Turn or Air is on its way). What has sunk is raised until
            // the whole is within 6 dB, but no band by that over the loudest it has been; the rest is made up all alike
            const double set = tn + c.airDb * 0.01; settling = std::abs (set - setTo) > 1.0e-4 ? 1.0 : juce::jmax (0.0, settling - hop / rate); setTo = set;
            hearingLong = 1.0 - std::exp (-1.0 / ((settling > 0.0 ? 0.06 : 3.0) * rate));
            // (it lets go at once and takes hold gently, so nothing that is moved makes it jump)
            auto go = [&] (double& v, double to) { v += (to - v) * (1.0 - std::exp (-(double) hop / ((to > v ? 0.35 : 0.03) * rate))); }; const bool sounds = wasIn > 0.0 && wasOut > 0.0 && wasRaw > 0.0;
            go (up, juce::jlimit (0.0, 60.0, sounds ? dbOf (wasIn / wasRaw) - 6.0 : 0.0)); go (make, juce::jlimit (0.0, 6.0, sounds ? dbOf (wasIn / wasOut) : 0.0));
            unlift = std::pow (10.0, -0.1 * up); unmake = std::pow (10.0, -0.1 * make);
            if (up > 0.0) for (size_t b = 0; b < (size_t) bands; ++b) g[b] = juce::jmax (g[b], juce::jmin (g[b] + up * juce::jmin (1.0, 4.0 * tn), loud[b] - level[b]));
            for (int k = 0; k < bins; ++k) { const auto b = (size_t) bandOf[(size_t) k]; gains[(size_t) k] = linear (g[b] + (g[b + 1] - g[b]) * bandPart[(size_t) k] + make); }
        }
        /** How loud the sound itself is at a pitch, after the cloak. */
        double heardAt (double hz) const noexcept
        {
            const double wetG = gains[(size_t) juce::jlimit (0, bins - 1, juce::roundToInt (hz * n / rate))];
            return body * (1.0 + (wetG - 1.0) * wetPart);
        }

        //==============================================================================
        // the lights
        struct Light
        {
            bool on = false;
            double hz = 0.0, amp = 0.0, present = 0.0, out = 0.0, startAmp = 0.0, sway = 0.0, swaySpeed = 1.0, since = 0.0;
            double slip = 0.0;              // how far its turn is from the sound's, still to be made up
            cd z { 1.0, 0.0 };
            std::vector<cd> at, to;         // each channel's share, and its turn against the loudest's; and where they are going
            int sure = 0;                   // in how many frames it was there: a partial lasts, a peak in noise does not
            bool seen = false;
        };
        std::unique_ptr<acoustics::Fft> fftA;
        std::vector<double> windowA, power;
        std::vector<std::vector<cd>> now, before;
        std::array<Light, mostLights> light;
        int taskA = 0, tasksA = 0, framesA = 0; std::int64_t frameAtA = 0, stretchEnd = 0;
        double pulse = 1.0, flashClock = 0.0, shone = 0.0, heard = 0.0, loudest_ = 0.0, room = 1.0;      // room: how much of themselves they may be, all together
        std::vector<std::array<double, 32>> lightOut, cloudOut;

        void lightWork (int which) noexcept
        {
            if (which < chans)
            {
                std::swap (now[(size_t) which], before[(size_t) which]);
                const auto& from = ring[(size_t) which]; std::int64_t at = (((frameAtA - na) % cap) + cap) % cap;
                for (int i = 0; i < na; ++i) { frame[(size_t) i] = from[(size_t) at] * windowA[(size_t) i]; if (++at == cap) at = 0; }
                fftA->forward (frame.data(), now[(size_t) which].data());
                return;
            }
            ++framesA;
            findLights();
        }
        void findLights() noexcept
        {
            double top = 0.0;
            for (int k = 0; k < binsA; ++k) { double p = 0.0; for (auto& s : now) p = juce::jmax (p, std::norm (s[(size_t) k])); power[(size_t) k] = p; top = juce::jmax (top, p); }
            for (auto& l : light) l.seen = false;
            if (framesA < 2) return;
            const double whole = na / 4.0, least = juce::jmax (std::pow (10.0, c.airDb * 0.1) * whole * whole, top * 1.0e-6);
            const int lowest = juce::jmax (3, (int) (40.0 * na / rate)), highest = juce::jmin (binsA - 4, (int) (16000.0 * na / rate));
            for (int k = lowest; k < highest; ++k)
            {
                const double p = power[(size_t) k];
                if (p < least || p < power[(size_t) k - 1] || p <= power[(size_t) k + 1] || p < power[(size_t) k - 2] || p < power[(size_t) k + 2]) continue;
                // a partial stands clear of what is beside it; noise does not
                if (0.5 * (power[(size_t) k - 3] + power[(size_t) k + 3]) > 0.12 * p) continue;
                // its pitch, by how far it turned since the last frame; and it must be where the peak's shape says, or it is noise
                size_t loudest = 0; for (size_t q = 1; q < now.size(); ++q) if (std::norm (now[q][(size_t) k]) > std::norm (now[loudest][(size_t) k])) loudest = q;
                const cd a = now[loudest][(size_t) k], b = before[loudest][(size_t) k];
                if (std::norm (b) < p * 0.02) continue;
                const double turned = std::arg (a * std::conj (b)) - 0.5 * acoustics::pi * (k % 4), off = std::remainder (turned, 2.0 * acoustics::pi) * 2.0 / acoustics::pi;
                const double l0 = 0.5 * std::log (juce::jmax (1.0e-300, power[(size_t) k - 1])), l1 = 0.5 * std::log (p), l2 = 0.5 * std::log (juce::jmax (1.0e-300, power[(size_t) k + 1])), shape = 0.5 * (l0 - l2) / (l0 - 2.0 * l1 + l2);
                if (std::abs (off - shape) > 0.10 || std::abs (off) > 0.75) continue;
                const double hz = (k + off) * rate / na, amp = std::sqrt (p) / (whole * dipAt (off));
                take (hz, amp, k, loudest);
            }
            // how much of each light's partial still sounds: what the spectrum holds at its pitch, whether or not it stands clear
            for (auto& l : light)
            {
                if (! l.on || l.seen) continue;
                if (l.sure < enough) { l.on = false; continue; }
                const double at = l.hz * na / rate; const int k = juce::jlimit (1, binsA - 2, juce::roundToInt (at));
                l.present = juce::jmin (l.amp, std::sqrt (power[(size_t) k]) / (whole * dipAt (at - k)));
            }
        }
        /** How much lower a partial reads that lies this far (in bins) beside the middle of one. */
        static double dipAt (double off) noexcept { return std::abs (off) < 1.0e-6 ? 1.0 : std::sin (acoustics::pi * off) / (acoustics::pi * off) / (1.0 - off * off); }
        static constexpr int enough = 4;
        void take (double hz, double amp, int k, size_t loudest) noexcept
        {
            const double reach = juce::jmax (0.5 * rate / na, hz * 0.018);
            Light* own = nullptr; double nearest = reach; Light* free_ = nullptr; Light* weakest = &light[0];
            for (auto& l : light)
            {
                if (! l.on) { if (free_ == nullptr) free_ = &l; continue; }
                if (l.amp < weakest->amp || ! weakest->on) weakest = &l;
                if (const double d = std::abs (l.hz - hz); d < nearest) { nearest = d; own = &l; }
            }
            if (own == nullptr)
            {
                own = free_ != nullptr ? free_ : (weakest->amp < amp ? weakest : nullptr);
                if (own == nullptr) return;
                own->on = true; own->amp = own->present = own->out = own->slip = 0.0; own->sure = 0; own->sway = random(); own->swaySpeed = 0.7 + 1.9 * random();
            }
            own->seen = true; own->present = amp; ++own->sure;
            if (amp < own->amp) return;
            // as loud as the light or louder: the light takes its pitch, its level and its turn from the sound
            own->hz = hz; own->amp = own->startAmp = amp; own->since = 0.0;
            const cd lead_ = now[loudest][(size_t) k] * ((k & 1) ? -1.0 : 1.0); const double size = std::abs (lead_);
            for (size_t q = 0; q < now.size(); ++q) own->to[q] = now[q][(size_t) k] * ((k & 1) ? -1.0 : 1.0) * std::conj (lead_) / (size * size);
            const double at = 2.0 * acoustics::pi * hz / rate * (double) ((stretchEnd - latency()) - (frameAtA - na / 2)) + std::arg (lead_);     // (the next stretch begins with the memory's sample a latency before this one's end)
            const cd z = std::polar (1.0, std::remainder (at, 2.0 * acoustics::pi));
            // (one that is heard slides to where the sound is; one that is not is simply put there)
            if (own->out > 1.0e-7) own->slip = std::arg (z * std::conj (own->z)); else { own->z = z; own->slip = 0.0; own->at = own->to; }
        }
        /** What each light gives over the next stretch: what is missing of its partial. */
        void shine (int ch, int len) noexcept
        {
            const double dt = len / rate;
            // the pulse: a flash that is short and dark for longer
            double p0 = pulse; const double share = juce::jmin (1.0, dt / 0.012);
            if (c.flashHz > 0.0) { const double at = c.flashAt >= 0.0 ? c.flashAt + c.flashHz * dt : (flashClock += c.flashHz * dt); const double q = 0.5 + 0.5 * std::cos (2.0 * acoustics::pi * at); pulse = q * q * q; }
            else { pulse += (1.0 - pulse) * juce::jmin (1.0, dt * 40.0); if (pulse > 0.9999) pulse = 1.0; }
            // however many are left glowing, together they are no louder than the loudest the sound has been, as long ago as they last
            loudest_ = juce::jmax (heard, loudest_ * std::exp (-13.8155 * dt / (1.4 * juce::jmax (0.05, c.glowSeconds))));
            double all = 0.0; for (auto& l : light) if (l.on) all += 0.5 * l.out * l.out * glow * glow;
            const double room0 = room, may = 1.26 * loudest_; room += ((all > may ? std::sqrt (may / all) : 1.0) - room) * juce::jmin (1.0, dt / 0.03);
            for (auto& l : light)
            {
                if (! l.on) continue;
                const bool rings = l.present < l.amp;
                if (l.sure < enough) { l.out = 0.0; l.z *= std::polar (1.0, std::remainder (2.0 * acoustics::pi * l.hz * dt, 2.0 * acoustics::pi)); continue; }
                if (rings)
                {
                    l.since += dt;
                    const double life = juce::jmax (0.05, c.glowSeconds) * juce::jlimit (0.4, 1.4, std::pow (500.0 / juce::jmax (60.0, l.hz), 0.25));
                    l.amp *= std::exp (-6.9078 * dt / life);
                    if (l.amp < 1.0e-7) { l.on = false; continue; }
                }
                const double was = l.out, missing = juce::jmax (0.0, l.amp - l.present * heardAt (l.hz));
                l.out += (missing - l.out) * juce::jmin (1.0, dt / 0.006);
                if (was < 1.0e-9 && l.out < 1.0e-9) { const double w = 2.0 * acoustics::pi * l.hz * dt; l.z *= std::polar (1.0, std::remainder (w, 2.0 * acoustics::pi)); continue; }
                // a few cents wide when the sound has left it, narrower as it dies
                l.sway += l.swaySpeed * dt; if (l.sway > 1.0) l.sway -= 1.0;
                const double wide = rings ? 0.0035 * juce::jmin (1.0, l.since / 0.25) * juce::jlimit (0.0, 1.0, (dbOf (l.amp * l.amp) - dbOf (l.startAmp * l.startAmp) + 30.0) / 30.0) : 0.0;
                const cd turnBy = std::polar (1.0, 2.0 * acoustics::pi * l.hz * (1.0 + wide * std::sin (2.0 * acoustics::pi * l.sway)) / rate + l.slip * share / len);
                l.slip -= l.slip * share;
                for (int k = 0; k < ch; ++k) l.at[(size_t) k] += (l.to[(size_t) k] - l.at[(size_t) k]) * share;
                const double g0 = was * p0 * shone * room0, gs = (l.out * pulse * glow * room - g0) / len;
                cd z = l.z;
                for (int k = 0; k < ch; ++k)
                {
                    auto& o = lightOut[(size_t) k]; const double re = l.at[(size_t) k].real(), im = l.at[(size_t) k].imag(); z = l.z; double g = g0;
                    double zr = z.real(), zi = z.imag(); const double wr = turnBy.real(), wi = turnBy.imag();
                    for (int i = 0; i < len; ++i) { o[(size_t) i] += (re * zr - im * zi) * g; const double q = zr * wr - zi * wi; zi = zr * wi + zi * wr; zr = q; g += gs; }
                    z = { zr, zi };
                }
                const double size = std::abs (z); l.z = size > 0.0 ? z / size : cd { 1.0, 0.0 };
            }
            shone = glow;
        }

        //==============================================================================
        // the hits, and the cloud they let go
        struct Spark { std::int64_t start = 0; double from = 0.0, speed = 1.0, left = 0.0, right = 0.0; int len = 0, age = 0; };
        std::array<Spark, mostSparks> spark; int waiting = 0, playing = 0;      // the playing first, then the waiting
        double fast = 0.0, slow = 0.0; std::int64_t lastHit = 0; int hits = 0;
        std::vector<double> low;

        void listen (double* const* io, int ch, int i, double in) noexcept
        {
            fast = in > fast ? fast + (in - fast) * juce::jmin (1.0, 2200.0 / rate) : fast * (1.0 - 33.0 / rate);
            const bool hit = fast > 2.2 * slow && fast > 4.0 * linear (c.airDb) && fast > 1.0e-4 && t - lastHit > (std::int64_t) (0.07 * rate);
            slow = in > slow ? slow + (in - slow) * (28.0 / rate) : slow * (1.0 - 4.0 / rate);
            if (hit) { lastHit = t; ++hits; slow = juce::jmax (slow, fast * 0.6); if (c.cloud > 0.0) letGo(); }
            // the leftovers: what is well under the loudest there has been, and over Air
            envelope = juce::jmax (in, envelope * (1.0 - 18.0 / rate));
            const double e = 20.0 * std::log10 (juce::jmax (1.0e-12, envelope));
            peak = juce::jmax (peak - 2.0 / rate, e);
            if (c.snow <= 0.0) { if (snow <= 0.0) { filled = writeAt = 0; gather = 0.0; } return; }
            const double under = juce::jlimit (0.0, 1.0, (peak - 14.0 - e) / 10.0), over = juce::jlimit (0.0, 1.0, (e - c.airDb) / 6.0), want = under * over;
            gather += (want - gather) * (120.0 / rate);
            lift += (juce::jlimit (0.0, 48.0, peak - 12.0 - e) - lift) * (60.0 / rate);
            if (gather < 0.004) return;
            const double g = gather * linear (lift), most = linear (peak - 5.0);           // (rolled tight, it is never louder than this)
            for (int k = 0; k < ch; ++k) { auto& b = ball[(size_t) writing][(size_t) k][(size_t) writeAt]; b = most * std::tanh (((writeAt < filled ? b * 0.6 : 0.0) + io[k][i] * g) / most); }
            for (int k = ch; k < chans; ++k) ball[(size_t) writing][(size_t) k][(size_t) writeAt] = 0.0;
            filled = juce::jmax (filled, writeAt + 1);
            if (++writeAt >= snowLen) writeAt = 0;
        }
        void letGo() noexcept
        {
            const int count = juce::jmin (mostSparks - waiting - playing, juce::jmax (4, juce::roundToInt (sparksAHit * c.cloud * c.cloud)));
            const double life = juce::jlimit (0.05, cloudMost, c.cloudSeconds), D = latency();
            // how many sound at once at the beginning: the more, the quieter each
            const double crowd = juce::jmax (1.0, count * 3.0 / life * 0.018);
            for (int k = 0; k < count; ++k)
            {
                Spark s;
                const double own = life * (0.35 + 0.65 * random()), after = juce::jmin (own, 0.012 + own * -std::log (1.0 - 0.95 * random()) / 3.0);
                static constexpr double octaves[4] { 1.0, 2.0, 2.0, 0.5 }, fifths[5] { 1.0, 1.5, 2.0, 3.0, 0.5 };
                const double r = random();
                s.speed = c.sparks == 1 ? 2.0 : c.sparks == 2 ? octaves[(int) (r * 4.0)] : c.sparks == 3 ? fifths[(int) (r * 5.0)] : c.sparks == 4 ? std::pow (2.0, 3.0 * r - 1.0) : 1.0;
                const double grain = juce::jmin (D + 0.2 * after * rate, (0.006 + 0.034 * random() * random()) * rate) / juce::jmax (1.0, s.speed);
                s.len = juce::jmax (16, (int) grain);
                s.from = (double) (t - 1) - 0.002 * rate + random() * juce::jmin (0.16, 0.8 * after) * rate;
                s.start = t + (std::int64_t) (D + after * rate);
                const double side = random(), level = 1.5 * std::exp (-3.0 * after / own) / std::sqrt (crowd);
                s.left = level * std::cos (0.5 * acoustics::pi * side) * 1.41421356; s.right = level * std::sin (0.5 * acoustics::pi * side) * 1.41421356;
                spark[(size_t) (playing + waiting++)] = s;
            }
        }
        void scatter (int ch, int len) noexcept
        {
            // (this stretch's samples leave at t - len to t - 1)
            const std::int64_t from = t - len;
            for (int k = playing; k < playing + waiting; ++k)
                if (spark[(size_t) k].start < t) { std::swap (spark[(size_t) k], spark[(size_t) playing]); ++playing; --waiting; }
            for (int k = 0; k < playing;)
            {
                auto& s = spark[(size_t) k];
                const int i0 = (int) std::max<std::int64_t> (0, s.start - from), i1 = juce::jmin (len, i0 + s.len - s.age);
                if (i1 > i0)
                {
                    // where it reads from, once round the memory; its window by turning, not by sines
                    const double whole = std::floor (s.from), part = s.from - whole; const auto base = (std::int64_t) (((std::int64_t) whole % cap + cap) % cap);
                    const double step = 2.0 * acoustics::pi / s.len, cs = std::cos (step), sn = std::sin (step), at0 = step * (s.age + 0.5), c0 = std::cos (at0), s0 = std::sin (at0);
                    const int first = s.from >= 0.0 ? s.age : juce::jmax (s.age, (int) std::ceil (-s.from / s.speed));          // (nothing was heard before the beginning)
                    for (int q = 0; q < ch; ++q)
                    {
                        const double* mem = ring[(size_t) q].data(); double* o = cloudOut[(size_t) q].data(); const double g = 0.5 * ((q & 1) ? s.right : s.left);
                        double cw = c0, sw = s0; int age = s.age;
                        for (int i = i0; i < i1; ++i, ++age)
                        {
                            if (age >= first)
                            {
                                const double at = part + s.speed * age; const auto n0 = (std::int64_t) at; const double f = at - (double) n0;
                                std::int64_t a0 = base + n0; if (a0 >= cap) a0 -= cap; std::int64_t a1 = a0 + 1; if (a1 >= cap) a1 = 0;
                                o[i] += (mem[a0] + (mem[a1] - mem[a0]) * f) * (1.0 - cw) * g;
                            }
                            const double w = cw * cs - sw * sn; sw = cw * sn + sw * cs; cw = w;
                        }
                    }
                }
                s.age += juce::jmax (0, i1 - i0);
                if (s.age >= s.len) { const int last = playing - 1; std::swap (spark[(size_t) k], spark[(size_t) last]); std::swap (spark[(size_t) last], spark[(size_t) (last + waiting)]); --playing; }
                else ++k;
            }
        }

        //==============================================================================
        // the snow
        std::array<std::vector<std::vector<double>>, 2> ball;
        int snowLen = 1, writing = 0, writeAt = 0, filled = 0, fallSize = 0; bool falls = false; std::int64_t fallAge = 0, fallLen = 1;
        double peak = -200.0, envelope = 0.0, gather = 0.0, lift = 0.0, stretch = -1.0e18, fallPlace = 0.0;

        void letFall() noexcept
        {
            if (falls || filled < (int) (0.06 * rate)) return;
            falls = true; fallAge = 0; fallPlace = 0.0; fallSize = filled;
            fallLen = (std::int64_t) (juce::jlimit (0.3, 6.0, juce::jmin (0.92 * c.stretchSeconds, 1.5 * c.barSeconds)) * rate);
            writing = 1 - writing; writeAt = filled = 0;
        }
        void fall (int ch) noexcept
        {
            const double x = (double) fallAge / (double) fallLen, speed = std::pow (2.0, -x), env = juce::jmin (1.0, fallAge / (0.008 * rate)) * (1.0 - x) * (1.0 - x) * snow;
            const auto& from = ball[(size_t) (1 - writing)];
            const int join = juce::jmin (fallSize / 4, (int) (0.012 * rate));
            const double at = fallPlace; const int a = (int) at; const double f = at - a;
            // where the ball comes round to its beginning again, its end is laid over it
            const double over = at < join ? at / join : 1.0; const bool round = fallAge > fallSize / 2 && at < join;
            for (int k = 0; k < ch; ++k)
            {
                const auto& b = from[(size_t) k];
                double v = b[(size_t) a] + (b[(size_t) juce::jmin (fallSize - 1, a + 1)] - b[(size_t) a]) * f;
                if (round) { const int e = juce::jmin (fallSize - 1, fallSize - join + a); v = v * over + b[(size_t) e] * (1.0 - over); }
                else if (at < join) v *= over;
                sum[(size_t) k] += v * env;
            }
            fallPlace += speed; if (fallPlace >= fallSize - join) fallPlace -= fallSize - join;
            if (++fallAge >= fallLen) falls = false;
        }
    };
}

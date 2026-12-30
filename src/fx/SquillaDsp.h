#pragma once

#include <JuceHeader.h>
#include "Fx64.h"
#include "dsp/DynamicsDsp.h"
#include "dsp/Filters.h"

/*  Squilla: the mantis shrimp's strike, as sound. Stage 1 of four (the strike; the eye, the picture and the drawn
    panel follow). Everything here is 64-bit and allocates nothing while it plays.

    The animal, and what stands for each part:

      Saddle      a spring in the arm, loaded slowly and let go at once      a charge that fills over Load; a hit spends it
      Dactyl      the club: the blow itself                                  the attack of the hit, raised by what the spring held
      Cavitation  the water behind the club boils and collapses: a           a short ring at the bubble's own pitch, after the blow
                  second blow, half a millisecond after the first
      Rumble      the low voice some species make in their burrows           20 to 60 Hz with a strong second harmonic, in groups
      Fluoresce   markings that take in blue light and give back green       the top of the sound, given back an octave or two lower
      Helicoid    the club's layers of fibre, each turned a little from      all-pass layers: phase turned, level untouched, so a
                  the last, which spread a crack instead of letting it run   peak is spread out in time
      Telson      the tail plate that takes a rival's blows                  a true-peak ceiling

    The bubble's pitch is Minnaert's: a gas bubble of radius R metres in water rings at 3.26 / R hertz at the surface,
    and higher by the square root of the pressure as it goes down (one atmosphere more every 10 m).

    The order: the hit is found on the sound as it arrives; the sound itself is 3 ms behind, so a Spearer's blow can be
    up before the hit is (a Smasher's starts with it). What the strike adds (the raised attack, the ring, the lower
    octaves) is dulled by Depth; the low voice is added; then the layers; then the ceiling. With Strike at 0 and
    Fluoresce at 0, no layers and nothing over the ceiling, what leaves is what came in, to the bit, later by latency(). */

namespace tonkori::fx::squilla
{
    constexpr int maxLayers = 12;
    constexpr double maxBoostDb = 12.0;          // the blow at Strike 100 % from a full spring
    constexpr double secondBlowGain = 0.5;       // the collapse beside the hit it follows, at Strike 100 %
    constexpr double rumbleGain = 0.7;           // the low voice beside its hit, at Rumble 100 %
    constexpr double secondHarmonic = 0.6;       // the low voice's second harmonic beside its first
    constexpr double fluoresceHz = 5000.0;       // the band above this is what is taken in

    /** Minnaert's frequency (Hz) of a bubble of this radius (mm) under this much water (m). */
    inline double bubbleHz (double radiusMm, double depthM) noexcept
    {
        return 3.26 / (juce::jmax (1.0e-6, radiusMm) * 0.001) * std::sqrt (1.0 + juce::jmax (0.0, depthM) / 10.0);
    }

    /** A key's note (0 = C to 11 = B) where it falls from 20.6 Hz (E0) up to 38.9 Hz (D#1): the low voice in tune. */
    inline double keyHz (int key) noexcept
    {
        int midi = 12 + juce::jlimit (0, 11, key);            // C0 to B0
        if (midi < 16) midi += 12;                            // C, C#, D, Eb: an octave up, over 20 Hz
        return 440.0 * std::pow (2.0, (midi - 69) / 12.0);
    }

    /** Each layer's frequency: twelve from 120 Hz to 7 kHz, in an order that covers the range from the first few on. */
    inline double layerHz (int layer) noexcept
    {
        static constexpr int order[maxLayers] { 5, 2, 8, 0, 10, 3, 7, 1, 9, 4, 11, 6 };
        return 120.0 * std::pow (7000.0 / 120.0, (double) order[juce::jlimit (0, maxLayers - 1, layer)] / (maxLayers - 1));
    }

    /** A second-order all-pass: every frequency at the level it came in, its phase turned once round about hz. */
    inline dsp::Coeffs allPass (double hz, double q, double rate) noexcept
    {
        const double w = 2.0 * dsp::pi * juce::jlimit (10.0, rate * 0.4, hz) / rate;
        const double alpha = std::sin (w) / (2.0 * juce::jmax (0.05, q)), a0 = 1.0 + alpha;
        dsp::Coeffs c;
        c.b0 = (1.0 - alpha) / a0; c.b1 = -2.0 * std::cos (w) / a0; c.b2 = 1.0;
        c.a1 = c.b1; c.a2 = c.b0;
        return c;
    }

    struct Controls
    {
        double strike = 0.5;            // 0 to 1: how much of the spring goes into the blow
        double loadMs = 250.0;          // the spring is 95 % full after this long
        bool spearer = false;           // thin, and up before the hit; no second blow
        double secondMs = 0.5;          // the collapse this long after the blow; 0 or less: none
        double bubbleMm = 1.0, depthM = 0.0;
        double rumble = 0.0, rumbleHz = 40.0;
        int group = 1;                  // how many times the low voice answers a hit
        double groupGapMs = 125.0;      // and how far apart (a sixteenth at the tempo)
        double fluoresce = 0.0;         // 0 to 1
        int layers = 0;                 // 0 to 12
        double turn = 0.5;              // 0 to 1: how sharply each layer turns
        double ceilingDb = -1.0;        // dBTP
    };

    class Engine
    {
    public:
        static constexpr int guard = 12;            // samples either side of a peak held at its gain (the true-peak filter's reach)
        static constexpr int pool = 40;             // second blows on their way at once
        static constexpr int chunk = 32;            // the pitch, the dulling and the layers are set this often
        static constexpr double marginDb = 0.1;     // kept back for what lies between the eight points a sample the true peak is read at
                                                    // (a lone peak midway between two of them stands 0.06 dB over both)

        void prepare (double sampleRate, int channels)
        {
            rate = sampleRate;
            ch = juce::jlimit (1, maxChannels, channels);
            look = juce::jmax (1, (int) std::lround (0.003 * rate));
            limLook = juce::jmax (1, (int) std::lround (0.002 * rate));
            pre.prepare (ch, look + 8);
            post.prepare (ch, limLook + TruePeak::delay() + guard + 8);
            held.prepare (juce::jmax (1, (int) std::lround (0.010 * rate)));
            tpFresh.prepare (ch, rate);
            tp = tpFresh;
            smin.prepare (limLook + 1 + 2 * guard);
            avg.assign ((size_t) limLook, 1.0);
            state.assign ((size_t) ch, {});
            amps.assign ((size_t) (pool * ch), 0.0);

            fastAtt = dsp::coefFor (0.1, rate); slowAtt = dsp::coefFor (8.0, rate); fall = dsp::coefFor (15.0, rate);
            refractory = (int) std::lround (0.012 * rate);
            smoothK = 1.0 - std::exp (-1.0 / (0.010 * rate));
            chunkK = 1.0 - std::exp (-(double) chunk / (0.020 * rate));
            layerStep = 1.0 / (0.004 * rate);
            ampK = 1.0 - std::exp (-1.0 / (0.005 * rate));
            rumbleAttK = 1.0 - std::exp (-1.0 / (0.008 * rate));
            rumbleDec = std::exp (-1.0 / (0.090 * rate));
            crackDec = std::exp (-1.0 / (0.0003 * rate));
            velK = dsp::coefFor (200.0, rate);
            high = butterworth (true, fluoresceHz, rate);
            low1 = butterworth (false, fluoresceHz * 0.9, rate);
            low2 = butterworth (false, fluoresceHz * 0.45, rate);
            reset();
        }

        /** As just prepared, nothing allocated. */
        void reset() noexcept
        {
            pre.clear(); post.clear(); held.clear(); smin.clear();
            tp = tpFresh;
            std::fill (avg.begin(), avg.end(), 1.0);
            avgSum = (double) limLook; avgPos = 0; env = 1.0; grAvg = 0.0;
            for (auto& s : state) { s = {}; s.hp.c = high; s.lp1.c = low1; s.lp2.c = low2; }
            std::fill (amps.begin(), amps.end(), 0.0);
            for (auto& e : eventIn) e = -1;
            pending = 0;
            onFast = onSlow = {};
            armed = true; sinceHit = 0; charge = 1.0; energy = 0.0;
            strikeIn = -1; boost = 0.0; blowTarget = 0.0; blowHold = 0; blowAttK = 0.0; blowDec = 0.0;
            pulsesLeft = 0; nextPulse = 0; rumbleHold = 0; rumbleEnv = 0.0; phase = 0.0;
            cracking = 0; seed = 0x5EED1E55u;
            untilUpdate = 0; fresh = true;
            layersNow = 0.0;
            hits = 0;
        }

        /** The controls, each held to what it can be (the host's parameters keep them there already). */
        void set (const Controls& c) noexcept
        {
            ctl = c;
            ctl.strike = juce::jlimit (0.0, 1.0, c.strike);
            ctl.loadMs = juce::jlimit (1.0, 5000.0, c.loadMs);
            ctl.secondMs = juce::jmin (2000.0, c.secondMs);
            ctl.bubbleMm = juce::jlimit (0.05, 100.0, c.bubbleMm);
            ctl.depthM = juce::jlimit (0.0, 100.0, c.depthM);
            ctl.rumble = juce::jlimit (0.0, 1.0, c.rumble);
            ctl.rumbleHz = juce::jlimit (10.0, 120.0, c.rumbleHz);
            ctl.group = juce::jlimit (1, 8, c.group);
            ctl.groupGapMs = juce::jlimit (20.0, 2000.0, c.groupGapMs);
            ctl.fluoresce = juce::jlimit (0.0, 1.0, c.fluoresce);
            ctl.layers = juce::jlimit (0, maxLayers, c.layers);
            ctl.turn = juce::jlimit (0.0, 1.0, c.turn);
            ctl.ceilingDb = juce::jlimit (-24.0, 0.0, c.ceilingDb);
        }

        int latency() const noexcept { return look + limLook + TruePeak::delay() + guard; }

        /** How full the spring is (0 to 1), the blow's gain now (dB), the ceiling's gain now (dB, zero or less),
            and the hits found since the reset: for the panel and the tests. */
        double spring() const noexcept          { return charge; }
        double blowDb() const noexcept          { return boost; }
        double ceilingGainDb() const noexcept   { return dsp::gainToDb (env); }
        int hitCount() const noexcept           { return hits; }
        /** What the spring held at the last hit (0 to 1), and how loud the low voice is now (0 to 1). */
        double lastEnergy() const noexcept      { return energy; }
        double lowVoice() const noexcept        { return rumbleEnv; }

        /** In place. perFrame (blow dB, ceiling's gain dB) is called once a frame. */
        template <typename PerFrame>
        void process (double* const* io, int channels, int n, PerFrame&& perFrame) noexcept
        {
            const int cn = juce::jmin (ch, channels);
            if (cn <= 0) return;
            int done = 0;
            while (done < n)
            {
                if (untilUpdate <= 0) { update(); untilUpdate = chunk; }
                const int m = juce::jmin (n - done, untilUpdate);
                for (int i = done; i < done + m; ++i) { frame (io, cn, i); perFrame (boost, env); }
                done += m; untilUpdate -= m;
            }
        }
        void process (double* const* io, int channels, int n) noexcept { process (io, channels, n, [] (double, double) {}); }

    private:
        struct Follower
        {
            double z = 0.0;
            inline double run (double x, double rise, double drop) noexcept { z = x + (z - x) * (x > z ? rise : drop); return z; }
        };

        /** Every second cycle upside down: what comes out is an octave lower. The turn is made where the wave crosses
            zero, so the wave stays in one piece. */
        struct Halver
        {
            double sign = 1.0;
            bool below = false;
            inline double run (double x) noexcept
            {
                if (x < 0.0) below = true;
                else if (x > 0.0 && below) { below = false; sign = -sign; }
                return x * sign;
            }
        };

        struct Channel
        {
            double sincePeak = 0.0;             // the loudest of this channel since the hit was found
            double ringRe = 0.0, ringIm = 0.0;  // the bubble: a vector that turns and shrinks, so its length can only fall
            double crack = 0.0;
            double rumbleAmp = 0.0, rumbleWant = 0.0;
            dsp::Biquad hp, lp1, lp2;
            Halver half1, half2;
            OnePole dull;
            std::array<dsp::Biquad, maxLayers> layer;
        };

        Controls ctl;
        double rate = 48000.0;
        int ch = 2, look = 144, limLook = 96;

        Ring pre, post;
        dsp::SlidingMin held, smin;
        TruePeak tp, tpFresh;
        std::vector<double> avg, amps;
        std::vector<Channel> state;
        std::array<int, pool> eventIn {};
        int pending = 0;

        // finding the hit
        Follower onFast, onSlow;
        double fastAtt = 0, slowAtt = 0, fall = 0;
        bool armed = true;
        int sinceHit = 0, refractory = 576, hits = 0;
        static constexpr double hitRatio = 1.6788;      // 4.5 dB: the quick reading over the slow one
        static constexpr double rearmRatio = 1.1885;    // 1.5 dB
        static constexpr double quiet = 1.0e-4;         // -80 dBFS: nothing under this is a hit

        // the spring and the blow
        double charge = 1.0, energy = 0.0, loadK = 0.0;      // the spring is 95 % full after Load
        int strikeIn = -1;
        double boost = 0.0, blowTarget = 0.0, blowAttK = 0.0, blowDec = 0.0;
        int blowHold = 0;

        // the bubble
        double ringNowHz = 3260.0, ringCos = 1.0, ringSin = 0.0, ringShrink = 0.0, crackDec = 0.0;
        int cracking = 0;
        juce::uint32 seed = 0x5EED1E55u;

        // the low voice
        int pulsesLeft = 0, nextPulse = 0, rumbleHold = 0;
        double rumbleEnv = 0.0, rumbleAttK = 0.0, rumbleDec = 0.0, phase = 0.0, phaseInc = 0.0, ampK = 0.0;

        // what is set a few times a millisecond, and what glides
        int untilUpdate = 0;
        bool fresh = true;
        double smoothK = 0.0, chunkK = 0.0, layerStep = 0.0;
        double fluorNow = 0.0, dullNow = 0.0, depthNow = 0.0, dullA = 0.0, turnNow = 0.5, layersNow = 0.0;
        double ceilNow = 1.0;
        dsp::Coeffs high, low1, low2;

        // the ceiling
        double avgSum = 0.0, env = 1.0, grAvg = 0.0, velK = 0.0;
        int avgPos = 0;

        inline double noise() noexcept
        {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            return (double) seed * (2.0 / 4294967295.0) - 1.0;
        }

        static inline double glide (double now, double want, double k) noexcept
        {
            return std::abs (want - now) < 1.0e-9 ? want : now + (want - now) * k;
        }

        void setLayers() noexcept
        {
            const double q = 0.5 + 1.5 * juce::jlimit (0.0, 1.0, turnNow);
            for (int k = 0; k < maxLayers; ++k)
            {
                const auto c = allPass (layerHz (k), q, rate);
                for (auto& s : state) s.layer[(size_t) k].c = c;
            }
        }

        void update() noexcept
        {
            // the bubble's pitch (never over the top of the band), and how long it rings: five cycles to 1/e
            const double wantHz = juce::jlimit (20.0, 0.45 * rate, bubbleHz (ctl.bubbleMm, ctl.depthM));
            ringNowHz = fresh ? wantHz : ringNowHz * std::pow (wantHz / ringNowHz, chunkK);
            const double w = 2.0 * dsp::pi * ringNowHz / rate;
            ringCos = std::cos (w); ringSin = std::sin (w);
            ringShrink = std::exp (-1.0 / (juce::jlimit (0.0002, 0.040, 5.0 / ringNowHz) * rate));

            // depth: the top of what the strike adds dulls, from 18 kHz at the surface to 2.5 kHz at 100 m
            depthNow = fresh ? ctl.depthM : glide (depthNow, ctl.depthM, chunkK);
            dullA = OnePole::coef (juce::jmin (0.45 * rate, 18000.0 * std::pow (2500.0 / 18000.0, depthNow / 100.0)), rate);

            phaseInc = juce::jlimit (10.0, 120.0, ctl.rumbleHz) / rate;
            loadK = 1.0 - std::exp (-3.0 / (juce::jlimit (1.0, 5000.0, ctl.loadMs) * 0.001 * rate));

            const double turnWas = turnNow;
            turnNow = fresh ? ctl.turn : glide (turnNow, ctl.turn, chunkK);
            if (fresh || turnNow != turnWas) setLayers();

            if (fresh)
            {
                fluorNow = ctl.fluoresce;
                dullNow = ctl.depthM / 100.0;
                ceilNow = dsp::dbToGain (ctl.ceilingDb - marginDb);
                layersNow = (double) juce::jlimit (0, maxLayers, ctl.layers);
                fresh = false;
            }
        }

        void startBlow (double amount) noexcept
        {
            blowTarget = maxBoostDb * amount;
            if (ctl.spearer)
            {
                // thin: up while the hit is still on its way, held across it for a millisecond, gone in a few more
                blowAttK = 1.0 - std::exp (-1.0 / (0.25 * (double) look));
                blowHold = look + (int) std::lround (0.001 * rate);
                blowDec = std::exp (-1.0 / (0.004 * rate));
            }
            else
            {
                // blunt: it starts with the hit, is up in a millisecond or two, and stays for the body of the sound
                blowAttK = 1.0 - std::exp (-1.0 / (0.0005 * rate));
                blowHold = (int) std::lround (0.002 * rate);
                blowDec = std::exp (-1.0 / (0.025 * rate));
            }
        }

        /** The hit leaves the delay: the blow lands, and what follows it is set going. */
        void land (int cn) noexcept
        {
            const double amount = juce::jlimit (0.0, 1.0, ctl.strike) * energy;
            if (amount <= 0.0) return;
            if (! ctl.spearer) startBlow (amount);

            if (! ctl.spearer && ctl.secondMs > 0.0 && pending < pool)
                for (int e = 0; e < pool; ++e)
                    if (eventIn[(size_t) e] < 0)
                    {
                        eventIn[(size_t) e] = juce::jmax (1, (int) std::lround (ctl.secondMs * 0.001 * rate));
                        for (int c = 0; c < cn; ++c) amps[(size_t) (e * ch + c)] = state[(size_t) c].sincePeak * amount * secondBlowGain;
                        ++pending;
                        break;
                    }

            if (ctl.rumble > 0.0)
            {
                for (int c = 0; c < cn; ++c) state[(size_t) c].rumbleWant = state[(size_t) c].sincePeak * amount * ctl.rumble * rumbleGain;
                pulsesLeft = juce::jlimit (1, 8, ctl.group);
                nextPulse = 0;
            }
        }

        inline void frame (double* const* io, int cn, int i) noexcept
        {
            // what arrives: its level, and whether a sound starts
            double level = 0.0;
            for (int c = 0; c < cn; ++c)
            {
                const double x = io[c][i], a = std::abs (x);
                pre.write (c, x);
                level = juce::jmax (level, a);
                auto& s = state[(size_t) c];
                s.sincePeak = juce::jmax (s.sincePeak, a);
            }
            const double h = -held.push (-level);                     // the loudest of the last 10 ms: a low note is no row of hits
            const double quick = onFast.run (h, fastAtt, fall), slow = onSlow.run (h, slowAtt, fall);
            charge += (1.0 - charge) * loadK;
            if (sinceHit < refractory) ++sinceHit;
            if (armed)
            {
                if (h > quiet && quick > slow * hitRatio)
                {
                    armed = false; sinceHit = 0; ++hits;
                    energy = charge; charge = 0.0;                     // the latch lets go: the blow takes what the spring held
                    for (int c = 0; c < cn; ++c) state[(size_t) c].sincePeak = std::abs (io[c][i]);
                    strikeIn = look;
                    if (ctl.spearer && ctl.strike > 0.0) startBlow (juce::jlimit (0.0, 1.0, ctl.strike) * energy);
                }
            }
            else if (quick < slow * rearmRatio && sinceHit >= refractory) armed = true;

            if (strikeIn >= 0 && strikeIn-- == 0) land (cn);

            // the blow
            if (blowHold > 0) { boost += (blowTarget - boost) * blowAttK; --blowHold; }
            else if (boost != 0.0) { boost *= blowDec; if (boost < 1.0e-6) boost = 0.0; }
            const double added = boost > 0.0 ? std::exp (boost * 0.11512925464970229) - 1.0 : 0.0;     // ln 10 / 20

            // second blows that are due
            if (pending > 0)
                for (int e = 0; e < pool; ++e)
                    if (eventIn[(size_t) e] >= 0 && eventIn[(size_t) e]-- == 0)
                    {
                        --pending;
                        for (int c = 0; c < cn; ++c)
                        {
                            const double a = amps[(size_t) (e * ch + c)];
                            state[(size_t) c].ringRe += a;
                            state[(size_t) c].crack = 0.35 * a;
                        }
                        cracking = (int) std::lround (0.003 * rate);
                    }
            double hiss = 0.0;
            if (cracking > 0) { hiss = noise(); --cracking; }

            // the low voice
            if (pulsesLeft > 0 && nextPulse-- <= 0)
            {
                --pulsesLeft;
                const int gap = juce::jmax (1, (int) std::lround (juce::jlimit (20.0, 2000.0, ctl.groupGapMs) * 0.001 * rate));
                rumbleHold = juce::jmin ((int) std::lround (0.060 * rate), gap / 2);
                nextPulse = gap - 1;
            }
            if (rumbleHold > 0) { rumbleEnv += (1.0 - rumbleEnv) * rumbleAttK; --rumbleHold; }
            else if (rumbleEnv != 0.0) { rumbleEnv *= rumbleDec; if (rumbleEnv < 1.0e-7) rumbleEnv = 0.0; }
            phase += phaseInc; if (phase >= 1.0) phase -= 1.0;
            const double voice = rumbleEnv > 0.0
                               ? rumbleEnv * (std::sin (2.0 * dsp::pi * phase) + secondHarmonic * std::sin (4.0 * dsp::pi * phase)) / (1.0 + secondHarmonic)
                               : 0.0;

            fluorNow = glide (fluorNow, ctl.fluoresce, smoothK);
            dullNow = glide (dullNow, ctl.depthM / 100.0, smoothK);
            ceilNow = glide (ceilNow, dsp::dbToGain (ctl.ceilingDb - marginDb), smoothK);
            const double wantLayers = (double) juce::jlimit (0, maxLayers, ctl.layers);
            if (layersNow != wantLayers)
                layersNow = std::abs (wantLayers - layersNow) <= layerStep ? wantLayers : layersNow + (wantLayers > layersNow ? layerStep : -layerStep);
            const int below = (int) layersNow;
            const double part = layersNow - (double) below;

            double peak = 0.0;
            for (int c = 0; c < cn; ++c)
            {
                auto& s = state[(size_t) c];
                const double x = pre.tap (c, look);

                // the top of the sound, given back an octave and two octaves lower
                const double top = s.hp.process (x);
                const double octave = s.lp1.process (s.half1.run (top));
                const double two = s.lp2.process (s.half2.run (octave));

                // the bubble: read, then turned and shrunk for the next frame
                const double ring = s.ringRe;
                const double re = (s.ringRe * ringCos - s.ringIm * ringSin) * ringShrink, im = (s.ringRe * ringSin + s.ringIm * ringCos) * ringShrink;
                s.ringRe = re; s.ringIm = im;
                if (std::abs (re) + std::abs (im) < 1.0e-18) s.ringRe = s.ringIm = 0.0;
                const double crack = s.crack * hiss;
                if (s.crack != 0.0) { s.crack *= crackDec; if (s.crack < 1.0e-12) s.crack = 0.0; }

                // what the strike adds, dulled by the depth; then the low voice
                const double wet = x * added + (octave + 0.7 * two) * fluorNow + ring + crack;
                const double dulled = s.dull.lp (wet, dullA);
                s.rumbleAmp += (s.rumbleWant - s.rumbleAmp) * ampK;
                double y = x + wet + (dulled - wet) * dullNow + s.rumbleAmp * voice;

                // the layers: all twelve always run, and what leaves is read after the one asked for
                double through = y, before = y, after = y;
                for (int k = 0; k < maxLayers; ++k)
                {
                    through = s.layer[(size_t) k].process (through);
                    if (k + 1 == below) before = through;
                    if (k == below) after = through;
                }
                y = before + (after - before) * part;

                post.write (c, y);
                peak = juce::jmax (peak, tp.push (c, y, ceilNow * 0.98));
            }
            tp.advance();

            // the ceiling: the least gain any peak in the look-ahead needs, averaged over the same length, has reached
            // each peak's need by the time that peak leaves the delay
            const double need = peak > ceilNow ? ceilNow / peak : 1.0;
            const double least = smin.push (need);
            avgSum += least - avg[(size_t) avgPos];
            avg[(size_t) avgPos] = least;
            avgPos = (avgPos + 1) % limLook;
            const double smooth = juce::jmin (1.0, avgSum / (double) limLook);
            const double grDb = -dsp::gainToDb (smooth);
            grAvg = grDb + (grAvg - grDb) * velK;
            const double release = 80.0 * (0.15 + 0.85 * juce::jlimit (0.0, 1.0, grAvg / 4.0));
            if (smooth < env) env = smooth;
            else env = smooth + (env - smooth) * dsp::coefFor (release, rate);

            const int total = limLook + TruePeak::delay() + guard;
            const double lid = ceilNow * 1.0116;                        // the margin given back: the ceiling itself
            for (int c = 0; c < cn; ++c)
                io[c][i] = juce::jlimit (-lid, lid, post.tap (c, total) * env);
            pre.advance(); post.advance();
        }
    };
}

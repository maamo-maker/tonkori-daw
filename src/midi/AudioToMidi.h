#pragma once
// Audio to MIDI: melody (one voice), harmony (chords, several voices) and drums (kick, snare, hi-hat).
// Pure DSP on mono audio read a stretch at a time, so a clip of any length can be converted: what is kept of it is its
// pitch, its levels or the strength of each note, a small record a frame (28 Dec 2026: the spectra of a whole clip took
// about 140 MB a minute). The app turns the results into a MIDI clip on a new instrument track.

#include "notes/NotesCore.h"

namespace tonkori::a2m
{
    namespace tn = tonkori::notes;

    struct Event
    {
        double start = 0, end = 0;   // seconds from the start of the analysed audio
        int pitch = 60, velocity = 100;
    };

    enum class Kind { melody, harmony, drums };

    inline juce::String kindName (Kind k)
    {
        return k == Kind::melody ? "Melody" : k == Kind::harmony ? "Harmony" : "Drums";
    }

    //==============================================================================
    /** Short-time spectra of a stream, one frame after another, shared by the analysers. */
    struct Spectra
    {
        int size = 0, hop = 0, numFrames = 0, bins = 0;
        double fs = 48000;

        double binHz (double k) const    { return k * fs / size; }
        double frameTime (int f) const   { return ((double) f * hop + size * 0.5) / fs; }   // window centre

        /** The frames whose centres can lie between two times, a frame to spare each side. */
        juce::Range<int> framesIn (double t0, double t1) const
        {
            const auto at = [this] (double t) { return (t * fs - size * 0.5) / hop; };
            const int from = (int) juce::jlimit (0.0, (double) numFrames, std::floor (at (t0)) - 1.0);
            return { from, juce::jmax (from, (int) juce::jlimit (0.0, (double) numFrames, std::ceil (at (t1)) + 2.0)) };
        }

        Spectra (juce::int64 n, double sampleRate, int order, int hopSize)
            : size (1 << order), hop (hopSize), fs (sampleRate), fftOrder (order)
        {
            bins = size / 2 + 1;
            numFrames = n >= size ? (int) ((n - size) / hop + 1) : (n > 0 ? 1 : 0);
        }

        /** Gives each frame's magnitudes (linear, `bins` of them) in turn. False if stopped. */
        template <typename Frame>
        bool each (const tn::MonoSource& x, const tn::KeepGoing& keepGoing, Frame&& frame) const
        {
            juce::dsp::FFT fft (fftOrder);
            std::vector<float> win ((size_t) size), buf ((size_t) size * 2);
            for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
            const int stretch = juce::jmax (1, 65536 / hop);
            std::vector<float> audio ((size_t) (stretch - 1) * (size_t) hop + (size_t) size);
            for (int from = 0; from < numFrames; from += stretch)
            {
                if (keepGoing && ! keepGoing()) return false;
                const int count = juce::jmin (stretch, numFrames - from);
                x.read ((juce::int64) from * hop, (count - 1) * hop + size, audio.data());
                for (int f = 0; f < count; ++f)
                {
                    const auto* a = audio.data() + (size_t) f * (size_t) hop;
                    for (int i = 0; i < size; ++i) buf[(size_t) i] = a[i] * win[(size_t) i];
                    std::fill (buf.begin() + size, buf.end(), 0.0f);
                    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                    frame (from + f, buf.data());
                }
            }
            return true;
        }

    private:
        int fftOrder;
    };

    /** Onset times (seconds) from positive spectral flux, with an adaptive threshold. False if stopped. */
    inline bool onsets (const tn::MonoSource& x, double fs, double minGapSeconds, std::vector<double>& out, const tn::KeepGoing& keepGoing = {})
    {
        out.clear();
        const Spectra s (x.length, fs, fs > 60000 ? 12 : 11, fs > 60000 ? 512 : 256);
        std::vector<float> flux ((size_t) s.numFrames, 0.0f);
        std::vector<double> before ((size_t) s.bins, 0.0);          // the last frame's levels
        if (! s.each (x, keepGoing, [&] (int f, const float* a)
            {
                double sum = 0;
                for (int k = 1; k < s.bins; ++k)
                {
                    const double now = std::log1p (100.0 * a[k]);
                    sum += juce::jmax (0.0, now - before[(size_t) k]);
                    before[(size_t) k] = now;
                }
                if (f > 0) flux[(size_t) f] = (float) sum;
            })) return false;
        float peak = 0;
        for (auto v : flux) peak = juce::jmax (peak, v);
        if (peak <= 0) return true;
        const int w = 16;
        double last = -1e9;
        for (int f = 1; f + 1 < s.numFrames; ++f)
        {
            const float v = flux[(size_t) f];
            if (v < flux[(size_t) f - 1] || v < flux[(size_t) f + 1]) continue;
            double mean = 0; int c = 0;
            for (int j = juce::jmax (0, f - w); j <= juce::jmin (s.numFrames - 1, f + w); ++j) { mean += flux[(size_t) j]; ++c; }
            mean /= juce::jmax (1, c);
            if (v < 0.12f * peak || v < 1.5 * mean) continue;
            const double t = (double) f * s.hop / fs + s.size * 0.75 / fs;   // flux peaks as the attack crosses the window's rising slope
            if (t - last < minGapSeconds) continue;
            out.push_back (juce::jmax (0.0, t));
            last = t;
        }
        return true;
    }

    //==============================================================================
    /** One voice: the Tonkori Notes pitch tracker and note segmentation. */
    inline bool melody (const tn::MonoSource& x, double fs, std::vector<Event>& out, const tn::KeepGoing& keepGoing = {})
    {
        out.clear();
        tn::Analysis a;
        if (! tn::trackPitch (x, fs, a, keepGoing)) return false;
        const auto notes = tn::segment (a, keepGoing);
        if (keepGoing && ! keepGoing()) return false;
        for (auto& note : notes)
        {
            float peak = -120.0f;
            for (int f = note.firstFrame; f <= note.lastFrame && f < (int) a.frames.size(); ++f) peak = juce::jmax (peak, a.frames[(size_t) f].levelDb);
            Event e;
            e.start = note.start;
            e.end = note.end;
            e.pitch = juce::jlimit (0, 127, (int) std::lround (note.centre));
            e.velocity = juce::jlimit (12, 127, (int) std::lround (127.0 * (1.0 + juce::jlimit (-48.0, 0.0, (double) peak + 3.0) / 48.0)));
            out.push_back (e);
        }
        return true;
    }

    //==============================================================================
    /** Several voices: iterative harmonic-sum pitch estimation with spectral subtraction per frame
        (after Klapuri), then note tracking, with note starts snapped to detected onsets. Looks for notes from `from` to `to`:
        a bass guitar's open E to the piano's highest C, unless told otherwise (it was C2 to C7: a bass's lowest octave was missing). */
    inline bool harmony (const tn::MonoSource& x, double fs, std::vector<Event>& out, const tn::KeepGoing& keepGoing = {}, int maxVoices = 6, int from = 28, int to = 108)
    {
        out.clear();
        int order = 14;                                         // ~340 ms, at any rate: semitones resolved down to C2
        for (int s = tn::spread (fs); s > 1; s /= 2) ++order;
        const int hop = (1 << order) / 16;
        const Spectra s (x.length, fs, order, hop);
        constexpr int most = 81, harmonics = 10;                // notes looked for at the most
        const int lowP = juce::jlimit (0, 127, from), highP = juce::jlimit (lowP, juce::jmin (127, lowP + most - 1), to), numP = highP - lowP + 1;
        std::vector<std::array<float, most>> act ((size_t) s.numFrames), raw ((size_t) s.numFrames);
        std::vector<float> y ((size_t) s.bins);
        float globalMax = 0;

        auto salience = [&] (int p, const std::vector<float>& spec)
        {
            const double f0 = tn::midiToHz (p);
            double sum = 0;
            for (int h = 1; h <= harmonics; ++h)
            {
                const double k = h * f0 * s.size / fs;
                if (k >= s.bins - 2) break;
                const int k0 = juce::jmax (1, (int) std::floor (k * 0.985)), k1 = juce::jmin (s.bins - 1, (int) std::ceil (k * 1.015));
                float m = 0;
                for (int j = k0; j <= k1; ++j) m = juce::jmax (m, spec[(size_t) j]);
                sum += m / std::pow ((double) h, 0.75);
            }
            return (float) sum;
        };

        const auto voices = [&] (int f, const float* m)
        {
            auto& a = act[(size_t) f];
            a.fill (0.0f);
            for (int k = 0; k < s.bins; ++k) y[(size_t) k] = std::pow (m[k], 0.6f);   // compressed magnitude
            for (int p = lowP; p <= highP; ++p) raw[(size_t) f][(size_t) (p - lowP)] = salience (p, y);
            float first = 0;
            for (int voice = 0; voice < maxVoices; ++voice)
            {
                int best = -1; float bestS = 0;
                for (int p = lowP; p <= highP; ++p)
                {
                    const float sv = salience (p, y);
                    if (sv > bestS) { bestS = sv; best = p; }
                }
                if (best < 0 || bestS <= 0) break;
                if (voice == 0) first = bestS;
                else if (bestS < 0.38f * first) break;
                a[(size_t) (best - lowP)] = bestS;
                globalMax = juce::jmax (globalMax, bestS);
                // remove this note's partials
                const double f0 = tn::midiToHz (best);
                for (int h = 1; h <= harmonics; ++h)
                {
                    const double k = h * f0 * s.size / fs;
                    if (k >= s.bins - 2) break;
                    const int k0 = juce::jmax (1, (int) std::floor (k * 0.985) - 1), k1 = juce::jmin (s.bins - 1, (int) std::ceil (k * 1.015) + 1);
                    for (int j = k0; j <= k1; ++j) y[(size_t) j] *= 0.1f;
                }
            }
        };
        if (! s.each (x, keepGoing, voices)) return false;
        if (globalMax <= 0) return true;

        // Notes live between onsets: in each stretch between two onsets, a pitch is on if it is
        // present through the stretch's middle (where the long window sees only that stretch); it
        // starts a new note if it was off before, or if it got stronger at the onset (struck again).
        const float gate = 0.08f * globalMax;
        std::vector<double> ons;
        if (! onsets (x, fs, 0.08, ons, keepGoing)) return false;
        const double total = (double) x.length / fs;
        if (ons.empty() || ons.front() > 0.05) ons.insert (ons.begin(), 0.0);
        ons.push_back (total);
        const double half = (double) s.size * 0.5 / fs;
        auto meanAct = [&] (int p, double t0, double t1, int* activeOut = nullptr, int* countOut = nullptr, bool useRaw = false)
        {
            double sum = 0; int c = 0, active = 0;
            const auto near = s.framesIn (t0, t1);                     // (looking through every frame took hours on a long clip)
            for (int f = near.getStart(); f < near.getEnd(); ++f)
            {
                const double t = s.frameTime (f);
                if (t < t0 || t > t1) continue;
                const float v = (useRaw ? raw : act)[(size_t) f][(size_t) p];
                sum += v; ++c;
                if (v >= gate) ++active;
            }
            if (activeOut) *activeOut = active;
            if (countOut) *countOut = c;
            return c > 0 ? (float) (sum / c) : 0.0f;
        };

        // whether a pitch got louder at `at`: its first harmonics over 60 ms before it and after it
        std::vector<float> around;
        auto struck = [&] (int pitch, double at)
        {
            const int n = (int) (0.06 * fs), gap = (int) (0.01 * fs);
            around.resize ((size_t) n);
            double level[2] {};
            for (int side = 0; side < 2; ++side)
            {
                x.read ((juce::int64) (at * fs) + (side == 0 ? -gap - n : gap), n, around.data());
                for (int h = 1; h <= 4; ++h)
                {
                    const double w = juce::MathConstants<double>::twoPi * h * tn::midiToHz (pitch) / fs;
                    if (w > 3.0) break;
                    double re = 0, im = 0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double g = (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (i + 0.5) / n)) * around[(size_t) i];
                        re += g * std::cos (w * i); im += g * std::sin (w * i);
                    }
                    level[side] += re * re + im * im;
                }
            }
            return level[1] > 1.5 * level[0];                            // (1.8 dB)
        };

        const int segs = (int) ons.size() - 1;
        for (int p = 0; p < numP; ++p)
        {
            if (keepGoing && ! keepGoing()) return false;
            Event cur; bool open = false; float curPeak = 0;
            bool prevOn = false;
            for (int si = 0; si < segs; ++si)
            {
                const double a = ons[(size_t) si], b = ons[(size_t) si + 1];
                double m0 = a + half * 0.9, m1 = b - half * 0.9;
                if (m1 <= m0) { m0 = m1 = 0.5 * (a + b); m0 -= 0.02; m1 += 0.02; }
                int active = 0, count = 0;
                const float mid = meanAct (p, m0, m1, &active, &count);
                const bool on = count > 0 && active * 2 >= count;
                bool fresh = on && ! prevOn;
                if (on && prevOn)
                {
                    // compare the window just after the onset with the one just before (raw strength)
                    const double e1 = juce::jmin (b, a + half + 0.12), l0 = juce::jmax (ons[(size_t) si - 1], a - half - 0.12);
                    const float early = meanAct (p, a + half * 0.9, juce::jmax (a + half * 0.9 + 0.02, e1), nullptr, nullptr, true);
                    const float late = meanAct (p, juce::jmin (a - half * 0.9 - 0.02, l0), a - half * 0.9, nullptr, nullptr, true);
                    fresh = early > 1.25f * late;
                    // the long window looks past a stretch that is shorter than it, to before the note began: a short one says whether
                    // this pitch was struck again (the beats of a bass's lowest notes were taken for attacks, each for a new note)
                    if (fresh && a - ons[(size_t) si - 1] < half * 0.9 + 0.12) fresh = struck (lowP + p, a);
                }
                if (open && (! on || fresh))
                {
                    // ends where the activity ends (or at this onset)
                    double end = a;
                    if (! on)
                    {
                        const auto near = s.framesIn (a, b);
                        for (int f = near.getStart(); f < near.getEnd(); ++f)
                        {
                            const double t = s.frameTime (f);
                            if (t >= a && t <= b && act[(size_t) f][(size_t) p] >= gate) end = juce::jmin (b, t + half * 0.6);
                        }
                    }
                    cur.end = juce::jmax (cur.start + 0.05, end);
                    cur.velocity = juce::jlimit (12, 127, (int) std::lround (127.0 * std::sqrt (curPeak / globalMax)));
                    out.push_back (cur);
                    open = false;
                }
                if (on && (fresh || ! open))
                {
                    cur = {};
                    cur.pitch = lowP + p;
                    cur.start = a;
                    curPeak = 0;
                    open = true;
                }
                if (on) curPeak = juce::jmax (curPeak, mid);
                prevOn = on;
            }
            if (open)
            {
                cur.end = total;
                for (int f = s.numFrames - 1; f >= 0; --f)
                    if (act[(size_t) f][(size_t) p] >= gate) { cur.end = juce::jmin (total, s.frameTime (f) + half * 0.6); break; }
                cur.velocity = juce::jlimit (12, 127, (int) std::lround (127.0 * std::sqrt (curPeak / globalMax)));
                out.push_back (cur);
            }
        }
        std::sort (out.begin(), out.end(), [] (const Event& a, const Event& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
        return true;
    }

    //==============================================================================
    /** Drums: band envelopes (filters, 1 ms resolution), attacks found per band, each hit classified
        as kick (36), snare (38) or closed hi-hat (42). Several can sound at once (kick + hat). */
    struct DrumSettings { int kick = 36, snare = 38, hat = 42; };

    inline bool drums (const tn::MonoSource& x, double fs, std::vector<Event>& out, const tn::KeepGoing& keepGoing = {}, DrumSettings ds = {})
    {
        out.clear();
        const auto n = x.length;
        enum { L, B, W, H, numBands };
        // band filters: 24 dB/octave edges
        auto design = [fs] (int band)
        {
            std::vector<juce::IIRCoefficients> c;
            auto lp = [&] (double f) { c.push_back (juce::IIRCoefficients::makeLowPass (fs, f, 0.54)); c.push_back (juce::IIRCoefficients::makeLowPass (fs, f, 1.31)); };
            auto hp = [&] (double f) { c.push_back (juce::IIRCoefficients::makeHighPass (fs, f, 0.54)); c.push_back (juce::IIRCoefficients::makeHighPass (fs, f, 1.31)); };
            switch (band)
            {
                case L: lp (100.0); break;                 // kick fundamental
                case B: hp (150.0); lp (400.0); break;     // snare / tom body
                case W: hp (1500.0); lp (5000.0); break;   // snare wires, beater click
                case H: hp (8000.0); break;                // hats, cymbals
                default: break;
            }
            return c;
        };
        const int step = juce::jmax (1, (int) std::lround (fs / 1000.0));     // 1 ms
        const int frames = (int) (n / step);
        if (frames < 40) return true;
        std::vector<std::array<float, numBands>> env ((size_t) frames);
        {
            // each band's RMS over 5 ms, every 1 ms; the audio goes by a stretch at a time through filters that remember
            const int win = 5 * step, stretch = 64 * juce::jmax (win, 1024);
            std::vector<juce::IIRFilter> filters[numBands];
            for (int b = 0; b < numBands; ++b) for (auto& c : design (b)) { filters[b].emplace_back(); filters[b].back().setCoefficients (c); }
            std::vector<float> audio ((size_t) stretch), band[numBands];         // band: the filtered audio from sample `held` on
            for (auto& b : band) b.reserve ((size_t) stretch + (size_t) win);
            juce::int64 held = 0;
            int fr = 0;
            for (juce::int64 at = 0; at < n; at += stretch)
            {
                if (keepGoing && ! keepGoing()) return false;
                const int now = (int) juce::jmin ((juce::int64) stretch, n - at);
                x.read (at, now, audio.data());
                for (int b = 0; b < numBands; ++b)
                {
                    const auto from = band[b].size();
                    band[b].insert (band[b].end(), audio.begin(), audio.begin() + now);
                    for (auto& f : filters[b]) f.processSamples (band[b].data() + from, now);
                }
                const auto here = at + now;
                for (; fr < frames && ((juce::int64) fr * step + win <= here || here >= n); ++fr)
                {
                    const auto s0 = (juce::int64) fr * step;
                    for (int b = 0; b < numBands; ++b)
                    {
                        double sum = 0;
                        const auto* d = band[b].data() + (s0 - held);
                        for (int i = 0; i < win && s0 + i < n; ++i) sum += (double) d[i] * d[i];
                        env[(size_t) fr][(size_t) b] = (float) (10.0 * std::log10 (sum / win + 1e-14));
                    }
                }
                const auto keepFrom = juce::jmin (here, (juce::int64) fr * step);
                for (auto& b : band) b.erase (b.begin(), b.begin() + (std::ptrdiff_t) (keepFrom - held));
                held = keepFrom;
            }
        }
        float peak[numBands];
        for (int b = 0; b < numBands; ++b) { peak[b] = -200.0f; for (auto& e : env) peak[b] = juce::jmax (peak[b], e[(size_t) b]); }

        // attacks per band: a rise of 10 dB within 10 ms, at its steepest point
        constexpr int after = 25;
        std::vector<std::vector<int>> attacks (numBands);
        for (int b = 0; b < numBands; ++b)
        {
            // low frequencies build up more slowly (and the filter rings in): a longer, gentler rise
            const int look = b == L ? 20 : 10;
            const float need = b == L ? 8.0f : 10.0f;
            int last = -1000;
            for (int fr = look + 1; fr + 1 < frames; ++fr)
            {
                auto rise = [&] (int k) { return env[(size_t) k][(size_t) b] - env[(size_t) (k - look)][(size_t) b]; };
                const float r = rise (fr);
                if (r < need || r < rise (fr - 1) || r < rise (fr + 1)) continue;
                float post = -200.0f;
                for (int j = fr; j < juce::jmin (frames, fr + after); ++j) post = juce::jmax (post, env[(size_t) j][(size_t) b]);
                if (post < peak[b] - 32.0f) continue;
                if (fr - last < 40) continue;
                attacks[(size_t) b].push_back (fr);
                last = fr;
            }
        }

        // group attacks within 12 ms into hits, then say what sounded
        std::vector<int> all;
        for (auto& a : attacks) all.insert (all.end(), a.begin(), a.end());
        std::sort (all.begin(), all.end());
        size_t i = 0;
        while (i < all.size())
        {
            size_t j = i;
            while (j + 1 < all.size() && all[j + 1] - all[i] <= 15) ++j;
            const int t0 = all[i], t1 = all[j];
            auto has = [&] (int b) { auto& a = attacks[(size_t) b]; const auto it = std::lower_bound (a.begin(), a.end(), t0); return it != a.end() && *it <= t1; };
            float post[numBands];
            for (int b = 0; b < numBands; ++b)
            {
                post[b] = -200.0f;
                for (int k = t0; k < juce::jmin (frames, t1 + after); ++k) post[b] = juce::jmax (post[b], env[(size_t) k][(size_t) b]);
            }
            const double time = juce::jmax (0.0, (t0 * step) / fs - 0.004);
            auto add = [&] (int pitch, float level, float pk)
            {
                Event e;
                e.start = time; e.end = time + 0.1; e.pitch = pitch;
                e.velocity = juce::jlimit (12, 127, (int) std::lround (127.0 * (1.0 + juce::jlimit (-36.0, 0.0, (double) (level - pk)) / 36.0)));
                out.push_back (e);
            };
            const bool kick = has (L) && post[L] > post[B] - 3.0f;
            // a snare needs its wires: noise at 1.5-5 kHz not far below its body (a kick's click is far below)
            const bool snare = (has (B) || has (W)) && post[W] > post[H] - 6.0f && juce::jmax (post[B], post[W]) > post[L] - 12.0f
                               && post[W] > juce::jmax (post[L], post[B]) - 18.0f;
            const bool hat = has (H) && post[H] > post[W] - 2.0f;
            if (kick)  add (ds.kick, post[L], peak[L]);
            if (snare) add (ds.snare, juce::jmax (post[B], post[W]), juce::jmax (peak[B], peak[W]));
            if (hat)   add (ds.hat, post[H], peak[H]);
            i = j + 1;
        }
        return true;
    }

    /** Converts audio of any length. False if stopped (keepGoing is asked about five times a second or more). */
    inline bool convert (Kind k, const tn::MonoSource& x, double fs, std::vector<Event>& out, const tn::KeepGoing& keepGoing = {})
    {
        switch (k)
        {
            case Kind::melody:  return melody (x, fs, out, keepGoing);
            case Kind::harmony: return harmony (x, fs, out, keepGoing);
            case Kind::drums:   return drums (x, fs, out, keepGoing);
        }
        return true;
    }

    // the same for audio in memory
    inline std::vector<double> onsets (const float* x, juce::int64 n, double fs, double minGapSeconds = 0.03)
    {
        std::vector<double> out;
        onsets (tn::MonoSource::of (x, n), fs, minGapSeconds, out);
        return out;
    }
    inline std::vector<Event> melody (const float* x, juce::int64 n, double fs)                      { std::vector<Event> e; melody (tn::MonoSource::of (x, n), fs, e); return e; }
    inline std::vector<Event> harmony (const float* x, juce::int64 n, double fs, int maxVoices = 6)  { std::vector<Event> e; harmony (tn::MonoSource::of (x, n), fs, e, {}, maxVoices); return e; }
    inline std::vector<Event> drums (const float* x, juce::int64 n, double fs, DrumSettings ds = {}) { std::vector<Event> e; drums (tn::MonoSource::of (x, n), fs, e, {}, ds); return e; }

    inline std::vector<Event> convert (Kind k, const float* x, juce::int64 n, double fs)
    {
        std::vector<Event> out;
        convert (k, tn::MonoSource::of (x, n), fs, out);
        return out;
    }
}

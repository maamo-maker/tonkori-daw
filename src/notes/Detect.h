#pragma once

#include "notes/NotesCore.h"
#include "engine/Fft.h"
#include <array>
#include <deque>

/*  The pitch of a single voice, in 64-bit, from 27.5 Hz to 4.2 kHz at any sample rate.

    How it works, for every 5 ms:
      1. Several periods the sound could have are read from how well it repeats: over 43 ms for most pitches, and over
         128 ms for the lowest two octaves, which need longer to repeat at all. Each has a cost: how badly it repeats, and
         a little for every octave it lies lower, since what repeats after one period repeats after two.
      2. One path is chosen through the whole recording, the one with the least cost in all, where a leap costs something
         too. So one frame, or one note, cannot stand an octave out for want of a strong fundamental.
      3. The period on the path is measured again over just two or three of its own cycles, centred on the frame's own
         time: a vibrato keeps its depth and its place.

    Beside it, at 2.5 ms steps, the moments something begins (the spectrum grows in many bands at once), and what lies
    between the notes: sibilants, breaths, other noise and silence.

    It reads the recording a few seconds at a time, in the same memory for any length, and says how far it has come, so an
    editor can show the first notes while the rest is found. */
namespace tonkori::notes
{
    constexpr int detectorVersion = 1;                 // of what is found: kept analyses of another version are made again

    /** A moment at which something begins. */
    struct Attack
    {
        double time = 0;                               // seconds
        float strength = 0;                            // dB the spectrum grew by, on average over its bands
    };

    /** What a stretch of the recording is. */
    struct Span
    {
        enum class Kind { silence, tone, sibilant, breath, noise };
        Kind kind = Kind::silence;
        double start = 0, end = 0;
    };

    struct Detected
    {
        Analysis analysis;
        std::vector<Attack> attacks;
        std::vector<Span> spans;
    };

    namespace detail
    {
        /** Lets through what is under `pass`, stops what is over `stop` (both as parts of the rate), 80 dB down. Symmetrical:
            nothing moves in time. */
        inline std::vector<double> lowPass (double pass, double stop)
        {
            const double pi = juce::MathConstants<double>::pi, width = juce::jmax (1.0e-4, stop - pass), beta = 7.857;
            const int half = (int) std::ceil ((80.0 - 7.95) / (2.285 * 2.0 * pi * width) / 2.0);
            auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
            std::vector<double> h ((size_t) half * 2 + 1);
            const double mid = 0.5 * (pass + stop);
            double sum = 0;
            for (int i = -half; i <= half; ++i)
            {
                const double r = (double) i / (half + 1);
                const double v = (i == 0 ? 2.0 * mid : std::sin (2.0 * pi * mid * i) / (pi * i)) * bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta);
                h[(size_t) (i + half)] = v; sum += v;
            }
            for (auto& v : h) v /= sum;
            return h;
        }

        /** Could be the pitch here, at a cost. */
        struct Candidate { float midi = 0, cost = 1; };

        constexpr int most = 9;                        // candidates a frame
        constexpr double perOctave = 0.008;            // what each octave lower costs

        struct Cell
        {
            std::array<Candidate, most> c;
            std::array<juce::int8, most + 1> back {};  // from which of the frame before (the last: no pitch)
            juce::int8 n = 0;
            float quiet = 0.36f;                       // the cost of there being no pitch
        };

        /** How well a frame repeats, at every distance. One thread's own. */
        class Repeats
        {
        public:
            /** rate: of the signal given. size: of the frame. lowest, highest: Hz. */
            Repeats (double rate_, int size_, double lowest, double highest)
                : rate (rate_), size (size_), minLag (juce::jmax (2, (int) std::floor (rate_ / highest))), maxLag (juce::jmin (size_ - 8, (int) std::ceil (rate_ / lowest) + 1)),
                  fft (juce::nextPowerOfTwo (size_ + maxLag + 2)), in ((size_t) fft.size()), bins ((size_t) fft.size() / 2 + 1), energy ((size_t) size_ + 1), like ((size_t) maxLag + 2)
            {}

            /** Adds the frame's candidates to `cell`. `x` holds `size` samples. */
            void find (const double* x, Cell& cell)
            {
                double mean = 0;
                for (int i = 0; i < size; ++i) mean += x[i];
                mean /= size;
                energy[0] = 0;
                for (int i = 0; i < size; ++i) { const double v = x[i] - mean; in[(size_t) i] = v; energy[(size_t) i + 1] = energy[(size_t) i] + v * v; }
                std::fill (in.begin() + size, in.end(), 0.0);
                const double all = energy[(size_t) size];
                if (all < 1.0e-12 * size) return;
                fft.forward (in.data(), bins.data());
                for (auto& b : bins) b = std::norm (b);
                fft.inverse (bins.data(), in.data());
                for (int lag = 0; lag <= maxLag + 1; ++lag)
                {
                    const double both = energy[(size_t) (size - lag)] + all - energy[(size_t) lag];
                    like[(size_t) lag] = both > 0 ? 2.0 * in[(size_t) lag] / both : 0.0;
                }
                // after it has once turned against itself, the best place of every stretch in which it is like itself
                int lag = 1;
                while (lag <= maxLag && like[(size_t) lag] > 0) ++lag;
                while (lag <= maxLag)
                {
                    while (lag <= maxLag && like[(size_t) lag] <= 0) ++lag;
                    int best = -1;
                    for (; lag <= maxLag && like[(size_t) lag] > 0; ++lag)
                        if (lag >= minLag && like[(size_t) lag] >= like[(size_t) lag - 1] && like[(size_t) lag] > like[(size_t) lag + 1] && (best < 0 || like[(size_t) lag] > like[(size_t) best])) best = lag;
                    if (best < 0 || like[(size_t) best] < 0.5) continue;
                    const double a = like[(size_t) best - 1], b = like[(size_t) best], c = like[(size_t) best + 1], bend = a + c - 2.0 * b;
                    const double off = std::abs (bend) > 1.0e-15 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / bend) : 0.0;
                    const double top = juce::jmin (1.0, b - 0.25 * (a - c) * off), hz = rate / (best + off);
                    add (cell, { (float) hzToMidi (hz), (float) (1.0 - top + perOctave * std::log2 (5000.0 / hz)) });
                }
            }

            static void add (Cell& cell, Candidate c)
            {
                for (int i = 0; i < cell.n; ++i)
                    if (std::abs (cell.c[(size_t) i].midi - c.midi) < 0.4f) { if (c.cost < cell.c[(size_t) i].cost) cell.c[(size_t) i] = c; return; }
                if (cell.n < most) { cell.c[(size_t) cell.n++] = c; return; }
                int worst = 0;
                for (int i = 1; i < most; ++i) if (cell.c[(size_t) i].cost > cell.c[(size_t) worst].cost) worst = i;
                if (c.cost < cell.c[(size_t) worst].cost) cell.c[(size_t) worst] = c;
            }

            const double rate;
            const int size, minLag, maxLag;

        private:
            acoustics::Fft fft;
            std::vector<double> in;
            std::vector<acoustics::cd> bins;
            std::vector<double> energy, like;
        };

        /** The path of least cost, given out as soon as nothing that follows can change it. */
        class Path
        {
        public:
            void add (Cell cell)
            {
                std::array<double, most + 1> now;
                now.fill (never);
                const int none = most;
                if (waiting.empty() && ! started)
                {
                    for (int i = 0; i < cell.n; ++i) now[(size_t) i] = cell.c[(size_t) i].cost;
                    now[(size_t) none] = cell.quiet;
                    started = true;
                }
                else
                {
                    auto arrive = [&] (int to, double cost, float midi)
                    {
                        double best = never; int from = none;
                        for (int k = 0; k < last.n; ++k)
                        {
                            double leap = turn;
                            if (to != none)
                            {
                                const double far = std::abs ((double) last.c[(size_t) k].midi - midi);
                                leap = 0.5 * far / 12.0 + (std::abs (far - 12.0) < 0.7 ? octave : 0.0);
                            }
                            if (const double v = score[(size_t) k] + leap; v < best) { best = v; from = k; }
                        }
                        if (const double v = score[(size_t) none] + (to == none ? 0.0 : turn); v < best) { best = v; from = none; }
                        now[(size_t) to] = best + cost;
                        cell.back[(size_t) to] = (juce::int8) from;
                    };
                    for (int i = 0; i < cell.n; ++i) arrive (i, cell.c[(size_t) i].cost, cell.c[(size_t) i].midi);
                    arrive (none, cell.quiet, 0);
                }
                double least = never;
                for (double v : now) least = juce::jmin (least, v);
                for (auto& v : now) v -= least;
                score = now;
                last = cell;
                waiting.push_back (std::move (cell));
            }

            /** The pitches that are settled (0: none), in order. all: every one there is. */
            void take (std::vector<float>& to, bool all)
            {
                const int none = most, n = (int) waiting.size();
                if (n == 0) return;
                int best = none;
                for (int i = 0; i < last.n; ++i) if (score[(size_t) i] < score[(size_t) best]) best = i;
                int settled = all ? n : 0;                                   // how many of them, from the first
                if (! all)
                {
                    // all the paths that are still in the race, followed back until they are one
                    std::array<bool, most + 1> on {}, before {};
                    for (int i = 0; i < last.n; ++i) on[(size_t) i] = true;
                    on[(size_t) none] = true;
                    for (int f = n - 1; f > 0; --f)
                    {
                        before.fill (false);
                        int kinds = 0;
                        for (int i = 0; i <= most; ++i)
                            if (on[(size_t) i]) { auto& b = before[(size_t) waiting[(size_t) f].back[(size_t) i]]; if (! b) { b = true; ++kinds; } }
                        on = before;
                        if (kinds == 1) { settled = f; break; }
                    }
                    if (settled == 0 && n > longest) settled = n - longest / 4;   // (a hum without a break: decided all the same)
                }
                if (settled <= 0) return;
                std::vector<float> back ((size_t) settled);
                int at = best;
                for (int f = n - 1; f >= 0; --f)
                {
                    const auto& w = waiting[(size_t) f];
                    if (f < settled) back[(size_t) f] = at == none ? 0.0f : w.c[(size_t) at].midi;
                    at = w.back[(size_t) at];
                }
                to.insert (to.end(), back.begin(), back.end());
                waiting.erase (waiting.begin(), waiting.begin() + settled);
            }

            int pending() const { return (int) waiting.size(); }

        private:
            static constexpr double never = 1.0e30, turn = 0.12, octave = 0.8;   // (an octave with nothing between is rarely sung, and often mistaken)
            static constexpr int longest = 4096;                             // frames (22 s)
            std::deque<Cell> waiting;
            Cell last;
            std::array<double, most + 1> score {};
            bool started = false;
        };

        /** How far to each side of the middle two or three periods go. */
        inline int reachOf (double lag, double rate) { return (int) std::round (juce::jlimit (0.005 * rate, 0.030 * rate, lag)); }

        /** How unlike the sound on one side of `centre` is to the sound `d` later, about it alike: 0 the same, 1 nothing in common.
            window: a falling Hann window in 512 steps. */
        inline double unlike (const double* centre, int d, int half, const std::vector<double>& window)
        {
            const double* a = centre - d / 2;
            const double* b = a + d;
            const double step = 512.0 / (half + 1);
            double diff = 0, both = 0;
            for (int j = -half; j <= half; ++j)
            {
                const double g = window[(size_t) (std::abs (j) * step)], u = a[j], v = b[j];
                diff += g * (u - v) * (u - v); both += g * (u * u + v * v);
            }
            return both > 0 ? diff / both : 1.0;
        }

        /** What a frame's candidates cost, judged for the greater part on the frame's own few cycles: a glide or a vibrato does
            not repeat well over a whole window, and does over two periods. */
        inline void judge (Cell& cell, const double* centre, double rate, const std::vector<double>& window)
        {
            for (int i = 0; i < cell.n; ++i)
            {
                auto& c = cell.c[(size_t) i];
                const double lag = rate / midiToHz (c.midi), low = perOctave * std::log2 (5000.0 / midiToHz (c.midi));
                const int at = (int) std::round (lag), half = reachOf (lag, rate);
                double v[5], least = 1.0; int k = 0;
                for (int d = 0; d < 5; ++d) { v[d] = at - 2 + d > 1 ? unlike (centre, at - 2 + d, half, window) : 1.0; if (v[d] < least) { least = v[d]; k = d; } }
                if (k > 0 && k < 4)
                    if (const double bend = v[k - 1] + v[k + 1] - 2.0 * v[k]; bend > 1.0e-15)
                    { const double off = juce::jlimit (-0.5, 0.5, 0.5 * (v[k - 1] - v[k + 1]) / bend); least = juce::jmax (0.0, v[k] - 0.25 * (v[k - 1] - v[k + 1]) * off); }
                c.cost = (float) (0.25 * (c.cost - low) + 0.75 * least + low);
            }
        }

        /** The period near `lag`, measured where the frame is: over a few of its own cycles, both sides of `centre` alike.
            x: the signal, with room on both sides. Returns the period in samples and how well it repeats. */
        inline std::pair<double, double> periodAt (const double* centre, double rate, double lag, const std::vector<double>& room)
        {
            const int times = juce::jmax (1, (int) std::round (0.0055 * rate / lag));               // of a high note, several periods at once: the finer for it
            const double far = lag * times;
            const int half = reachOf (far, rate);
            auto apart = [&] (int d) { return unlike (centre, d, half, room); };
            int at = (int) std::round (far);
            const int reach = juce::jmax (3, (int) std::ceil (far * 0.03)), stop = juce::jmax (4, (int) std::ceil (lag * 0.3));
            double here = apart (at);
            for (int d = at - reach; d <= at + reach; ++d) if (d > 1) if (const double v = apart (d); v < here) { here = v; at = d; }
            double less = apart (at - 1), more = apart (at + 1);
            const int began = (int) std::round (far);
            while (less < here && at - 1 > 2 && began - at < stop) { more = here; here = less; --at; less = apart (at - 1); }
            while (more < here && at - began < stop) { less = here; here = more; ++at; more = apart (at + 1); }
            const double bend = less + more - 2.0 * here;
            const double off = bend > 1.0e-15 ? juce::jlimit (-0.5, 0.5, 0.5 * (less - more) / bend) : 0.0;
            return { (at + off) / times, 1.0 - juce::jmax (0.0, here - 0.25 * (less - more) * off) };
        }
    }

    //==============================================================================
    /** Finds the pitch of each frame, the attacks and what lies between. False if stopped. `heard` is told how many frames are
        settled, from time to time, and may read that many of them. */
    inline bool detect (const MonoSource& x, double fs, Detected& found, const KeepGoing& keepGoing = {}, Crew* crew = nullptr, const std::function<void (int)>& heard = {})
    {
        using namespace detail;
        found = {};
        auto& a = found.analysis;
        const int by = spread (fs);
        a.sampleRate = fs; a.numSamples = x.length; a.fine = true; a.hop = notes::hop * by; a.window = notes::window * by;
        const int numFrames = (int) juce::jmax ((juce::int64) 0, (x.length - a.window) / a.hop + 1);
        a.frames.resize ((size_t) numFrames);
        if (numFrames == 0) return true;

        const double rate = fs / by;                                          // 25 to 50 kHz (or less, when the recording has less)
        const int hop1 = notes::hop, mid1 = notes::window / 2;                // of a frame, at that rate: the same instants as in `a`
        const int size1 = juce::jmin (notes::window, 2 * (int) std::round (0.0214 * rate)), quarter = 4;
        const double rate2 = rate / quarter;
        const int size2 = 2 * (int) std::round (0.064 * rate2), half2 = size2 / 2 * quarter;
        const double pass = juce::jmin (4400.0, rate * 0.40) / fs, stop = juce::jmin (5500.0, rate * 0.49) / fs;
        const auto h = lowPass (pass, stop);
        const int hHalf = (int) h.size() / 2;
        const int side = juce::jmax (half2, size1 / 2, (int) std::ceil (0.090 * rate)) + 8;   // what a frame needs on each side of its middle, at `rate`

        const int parts = crew != nullptr ? crew->size() : 1, stretch = 512;
        struct Hand { Repeats near, far; std::vector<double> room, slow; };
        std::vector<std::unique_ptr<Hand>> hands;
        std::vector<double> hann (514);
        for (int i = 0; i < 514; ++i) hann[(size_t) i] = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * juce::jmin (1.0, i / 512.0));
        for (int p = 0; p < parts; ++p) hands.push_back (std::unique_ptr<Hand> (new Hand { Repeats (rate, size1, 58.0, 4400.0), Repeats (rate2, size2, 25.5, 160.0), hann, std::vector<double> ((size_t) size2) }));
        auto together = [&] (int count, const std::function<void (int, int)>& each)            // (which hand, which one)
        {
            const std::function<void (int)> part = [&] (int p) { for (int k = (int) ((juce::int64) count * p / parts); k < (int) ((juce::int64) count * (p + 1) / parts); ++k) each (p, k); };
            if (crew != nullptr && parts > 1) crew->run (parts, part); else for (int p = 0; p < parts; ++p) part (p);
        };

        // the signal under 5 kHz at `rate`, from the first frame whose pitch is not settled yet
        std::vector<double> low;
        juce::int64 lowFrom = -(juce::int64) side;                                            // the place of low[0], at `rate`
        std::vector<float> audio;
        auto lowUpTo = [&] (juce::int64 end)                                                  // makes low reach to `end`
        {
            const juce::int64 from = lowFrom + (juce::int64) low.size();
            const int n = (int) (end - from);
            if (n <= 0) return;
            const juce::int64 first = from * by - hHalf;
            audio.resize ((size_t) ((juce::int64) (n - 1) * by + 2 * hHalf + 1));
            x.read (first, (int) audio.size(), audio.data());
            const auto at = low.size();
            low.resize (at + (size_t) n);
            const int blocks = juce::jmax (1, n / 256);
            together (blocks, [&] (int, int b)
            {
                for (int i = (int) ((juce::int64) n * b / blocks); i < (int) ((juce::int64) n * (b + 1) / blocks); ++i)
                {
                    const float* s = audio.data() + (size_t) ((juce::int64) i * by) + hHalf;
                    double v = h[(size_t) hHalf] * s[0];
                    for (int k = 1; k <= hHalf; ++k) v += h[(size_t) (hHalf + k)] * ((double) s[k] + s[-k]);
                    low[at + (size_t) i] = v;
                }
            });
        };
        auto lowAt = [&] (juce::int64 i) { return low.data() + (size_t) (i - lowFrom); };

        Path path;
        std::vector<Cell> cells ((size_t) stretch);
        std::vector<float> settled, level;
        int done = 0;                                                                         // frames whose pitch is settled and measured
        for (int from = 0; from < numFrames; from += stretch)
        {
            if (keepGoing && ! keepGoing()) return false;
            const int count = juce::jmin (stretch, numFrames - from);
            lowUpTo ((juce::int64) (from + count - 1) * hop1 + mid1 + side);
            // levels as they are heard, of the whole sound
            level.resize ((size_t) ((count - 1) * a.hop + a.window));
            x.read ((juce::int64) from * a.hop, (int) level.size(), level.data());
            together (count, [&] (int p, int k)
            {
                auto& f = a.frames[(size_t) (from + k)];
                const float* w = level.data() + (size_t) k * (size_t) a.hop;
                double e = 0, c = 0;
                for (int i = 0; i < a.window; ++i) e += (double) w[i] * w[i];
                const float* m = w + a.window / 2 - a.hop / 2;
                for (int i = 0; i < a.hop; ++i) c += (double) m[i] * m[i];
                f.levelDb = (float) (10.0 * std::log10 (e / a.window + 1.0e-12));
                f.fineDb = (float) (10.0 * std::log10 (c / a.hop + 1.0e-12));
                auto& cell = cells[(size_t) k];
                cell = {};
                if (f.levelDb < -60.0f) { cell.quiet = 0; return; }
                auto& hand = *hands[(size_t) p];
                const auto* mid = lowAt ((juce::int64) (from + k) * hop1 + mid1);
                hand.near.find (mid - size1 / 2, cell);
                for (int i = 0; i < size2; ++i) hand.slow[(size_t) i] = mid[(i - size2 / 2) * quarter];
                hand.far.find (hand.slow.data(), cell);
                judge (cell, mid, rate, hand.room);
            });
            for (int k = 0; k < count; ++k) path.add (cells[(size_t) k]);
            settled.clear();
            path.take (settled, from + count >= numFrames);
            const int now = (int) settled.size(), began = done;
            together (now, [&] (int p, int k)
            {
                auto& f = a.frames[(size_t) (began + k)];
                const float m = settled[(size_t) k];
                f.midi = 0; f.confidence = 0;
                if (m <= 0) return;
                const auto* mid = lowAt ((juce::int64) (began + k) * hop1 + mid1);
                const auto r = periodAt (mid, rate, rate / midiToHz (m), hands[(size_t) p]->room);
                if (r.second < 0.64) return;                        // (the window reached a note that is not there yet, or no longer)
                f.midi = (float) hzToMidi (rate / r.first);
                f.confidence = (float) juce::jlimit (0.0, 1.0, r.second);
                // a period longer than the step: the level over 5 ms goes up and down with each beat of it, over a whole one it does not
                if (r.first > hop1)
                {
                    const auto mean = [mid] (int n) { double e = 0; for (int i = 0; i < n; ++i) { const double v = mid[i - n / 2]; e += v * v; } return e / n + 1.0e-14; };
                    f.fineDb += (float) (10.0 * std::log10 (mean ((int) std::lround (r.first)) / mean (hop1)));
                }
            });
            done += now;
            // what is no longer needed goes
            const auto keep = (juce::int64) done * hop1 + mid1 - side;
            if (keep > lowFrom) { low.erase (low.begin(), low.begin() + (std::ptrdiff_t) juce::jmin ((juce::int64) low.size(), keep - lowFrom)); lowFrom = keep; }
            if (heard && now > 0) heard (done);
        }
        return true;
    }

    //==============================================================================
    /** A voice can slip into half its rate for a moment (every second beat of it a little different) without the note going
        anywhere: such a stretch, an octave under what goes before and after it, goes back up. The other way round, an octave
        up, only for a few frames. A leap with a breath or a new attack at it is a leap. */
    inline void mendOctaves (Analysis& a)
    {
        auto& f = a.frames;
        const int n = (int) f.size();
        const double step = a.hop / a.sampleRate;
        const int down = (int) (0.5 / step), up = (int) (0.08 / step), near = juce::jmax (2, (int) (0.03 / step));
        auto last = [&] (int i) { for (int k = 0; k <= near && i - k >= 0; ++k) if (f[(size_t) (i - k)].midi > 0) return i - k; return -1; };
        auto next = [&] (int i) { for (int k = 0; k <= near && i + k < n; ++k) if (f[(size_t) (i + k)].midi > 0) return i + k; return -1; };
        auto steady = [&] (int from, int to)                                   // no dip on the way
        {
            float least = 200, first = f[(size_t) from].fineDb, then = f[(size_t) to].fineDb;
            for (int i = from; i <= to; ++i) least = juce::jmin (least, f[(size_t) i].fineDb);
            return juce::jmin (first, then) - least < 6.0f;
        };
        for (int s = 1; s < n;)
        {
            if (f[(size_t) s].midi <= 0) { ++s; continue; }
            const int before = last (s - 1);
            const float leap = before >= 0 ? f[(size_t) s].midi - f[(size_t) before].midi : 0.0f;
            if (std::abs (std::abs (leap) - 12.0f) > 1.0f || ! steady (before, s)) { ++s; continue; }
            // where it comes back
            const int most = leap < 0 ? down : up;
            int e = s, after = -1;
            while (e < n && e - s <= most)
            {
                const int k = next (e + 1);
                if (k < 0) break;
                if (std::abs (f[(size_t) k].midi - f[(size_t) e].midi + (leap < 0 ? -12.0f : 12.0f)) < 1.0f) { after = k; break; }
                if (std::abs (f[(size_t) k].midi - f[(size_t) e].midi) > 1.5f) break;
                e = k;
            }
            if (after < 0 || ! steady (e, after)) { ++s; continue; }
            for (int i = s; i <= e; ++i) if (f[(size_t) i].midi > 0) f[(size_t) i].midi += leap < 0 ? 12.0f : -12.0f;
            s = after;
        }
    }

    //==============================================================================
    /** The attacks, and what each stretch is. After `detect`'s pitches. False if stopped. */
    inline bool listen (const MonoSource& x, Detected& found, const KeepGoing& keepGoing = {}, Crew* crew = nullptr)
    {
        const auto& a = found.analysis;
        const double fs = a.sampleRate;
        const int step = juce::jmax (1, (int) std::round (fs * 0.0025)), size = juce::nextPowerOfTwo ((int) (fs * 0.0145));       // 2.5 ms, about 21 ms
        const int steps = (int) (x.length / step);
        found.attacks.clear(); found.spans.clear();
        if (steps < 8) return true;
        // bands, each about a quarter of an octave or a bin wide
        std::vector<int> edge;
        for (double hz = 150.0; hz < juce::jmin (16000.0, fs * 0.45); hz *= 1.26)
            if (const int bin = (int) std::round (hz * size / fs); edge.empty() || bin > edge.back()) edge.push_back (bin);
        const int bands = (int) edge.size() - 1, high = (int) std::ceil (4500.0 * size / fs);
        std::vector<float> grew ((size_t) steps), loud ((size_t) steps), bright ((size_t) steps);
        const int parts = crew != nullptr ? crew->size() : 1, stretch = 2048, back = 4;
        struct Hand { acoustics::Fft fft; std::vector<double> in; std::vector<acoustics::cd> out; };
        std::vector<std::unique_ptr<Hand>> hands;
        for (int p = 0; p < parts; ++p) hands.push_back (std::unique_ptr<Hand> (new Hand { acoustics::Fft (size), std::vector<double> ((size_t) size), std::vector<acoustics::cd> ((size_t) size / 2 + 1) }));
        std::vector<double> window ((size_t) size);
        double power = 0;
        for (int i = 0; i < size; ++i) { window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i + 0.5) / size); power += window[(size_t) i] * window[(size_t) i]; }
        std::vector<float> audio, level;
        for (int from = 0; from < steps; from += stretch)
        {
            if (keepGoing && ! keepGoing()) return false;
            const int count = juce::jmin (stretch, steps - from), first = from - back;               // (the steps before it are needed to see what grew)
            audio.resize ((size_t) (count + back - 1) * (size_t) step + (size_t) size);
            x.read ((juce::int64) first * step - size / 2, (int) audio.size(), audio.data());
            level.assign ((size_t) (count + back) * (size_t) bands, 0.0f);
            const std::function<void (int)> part = [&] (int p)
            {
                auto& h = *hands[(size_t) p];
                for (int k = (count + back) * p / parts; k < (count + back) * (p + 1) / parts; ++k)
                {
                    const float* w = audio.data() + (size_t) k * (size_t) step;
                    for (int i = 0; i < size; ++i) h.in[(size_t) i] = w[i] * window[(size_t) i];
                    h.fft.forward (h.in.data(), h.out.data());
                    double all = 0, top = 0;
                    for (int b = 1; b <= size / 2; ++b) { const double e = std::norm (h.out[(size_t) b]); all += e; if (b >= high) top += e; }
                    for (int b = 0; b < bands; ++b)
                    {
                        double e = 0;
                        for (int i = edge[(size_t) b]; i < edge[(size_t) b + 1]; ++i) e += std::norm (h.out[(size_t) i]);
                        level[(size_t) (k * bands + b)] = (float) (10.0 * std::log10 (2.0 * e / (power * size) + 3.0e-8));       // (-75 dB: under it nothing grows)
                    }
                    if (k >= back) { loud[(size_t) (first + k)] = (float) (10.0 * std::log10 (2.0 * all / (power * size) + 1.0e-12)); bright[(size_t) (first + k)] = (float) (all > 0 ? top / all : 0.0); }
                }
            };
            if (crew != nullptr) crew->run (parts, part); else part (0);
            for (int k = back; k < count + back; ++k)
            {
                double s = 0;
                const float* now = level.data() + (size_t) k * (size_t) bands;
                const float* then = now - (size_t) back * (size_t) bands;
                for (int b = 0; b < bands; ++b)
                {
                    float was = then[b];                                                        // (or in the band beside it: a glide is no attack)
                    if (b > 0) was = juce::jmax (was, then[b - 1]);
                    if (b + 1 < bands) was = juce::jmax (was, then[b + 1]);
                    s += juce::jmax (0.0f, now[b] - was);
                }
                grew[(size_t) (first + k)] = (float) (s / bands);
            }
        }

        // the attacks: where it grew most, well over what it does around there
        std::vector<double> sum ((size_t) steps + 1, 0.0);
        for (int i = 0; i < steps; ++i) sum[(size_t) i + 1] = sum[(size_t) i] + grew[(size_t) i];
        const int ms = juce::jmax (1, (int) std::round (fs * 0.001));
        for (int i = 0; i < steps; ++i)
        {
            const float g = grew[(size_t) i];
            if (g < 3.0f) continue;
            bool top = true;
            for (int k = juce::jmax (0, i - 10); top && k <= juce::jmin (steps - 1, i + 10); ++k) top = grew[(size_t) k] < g || (grew[(size_t) k] == g && k >= i);
            if (! top) continue;
            const int l = juce::jmax (0, i - 60), r = juce::jmin (steps, i + 61);
            if (g < 2.0 * (sum[(size_t) r] - sum[(size_t) l]) / (r - l) + 1.0) continue;
            // the moment itself: where the level leaves the lowest point before it
            const double at = i * step / fs;
            constexpr int before = 60, after = 20;
            audio.resize ((size_t) (before + after) * (size_t) ms);
            x.read ((juce::int64) i * step - (juce::int64) before * ms, (int) audio.size(), audio.data());
            std::array<double, before + after> e;
            for (int k = 0; k < before + after; ++k)
            {
                double v = 0;
                for (int q = 0; q < ms; ++q) { const double y = audio[(size_t) (k * ms + q)]; v += y * y; }
                e[(size_t) k] = v / ms + 1.0e-10;
            }
            auto around = [&] (int k) { double v = 0; int c = 0; for (int q = juce::jmax (0, k - 3); q <= juce::jmin (before + after - 1, k + 3); ++q) { v += e[(size_t) q]; ++c; } return v / c; };
            int low = before; double least = around (before), most = 0;
            for (int k = before; k >= before - 45; --k) if (const double v = around (k); v < least) { least = v; low = k; }
            for (int k = before - 5; k < before + after; ++k) most = juce::jmax (most, around (k));
            double when = at;
            if (const double rise = 10.0 * std::log10 (most / least); rise > 4.0)
            {
                const double over = least * std::pow (10.0, 0.1 * juce::jmin (8.0, 0.4 * rise));
                for (int k = low; k < before + after; ++k) if (e[(size_t) k] > over) { when = at + (k - before) * ms / fs; break; }
            }
            found.attacks.push_back ({ juce::jmax (0.0, when), g });
        }

        // what each step is, then stretches of 20 ms or more
        double tone = 0; int tones = 0;
        auto voiced = [&] (int i) { return ! a.frames.empty() && a.frames[(size_t) a.frameAt (i * step / fs)].midi > 0 && i * step / fs > a.frameTime (0) - 0.02; };
        for (int i = 0; i < steps; i += 4) if (voiced (i)) { tone += loud[(size_t) i]; ++tones; }
        const double usual = tones > 0 ? tone / tones : -20.0;
        std::vector<Span::Kind> kinds ((size_t) steps);
        for (int i = 0; i < steps; ++i)
        {
            const float l = loud[(size_t) i];
            kinds[(size_t) i] = voiced (i) ? Span::Kind::tone
                              : l < -62.0f || l < usual - 45.0 ? Span::Kind::silence
                              : bright[(size_t) i] > 0.5f && l > usual - 26.0 ? Span::Kind::sibilant
                              : l < usual - 15.0 ? Span::Kind::breath : Span::Kind::noise;
        }
        const double end = x.length / fs;
        for (int i = 0; i < steps;)
        {
            int e = i;
            while (e < steps && kinds[(size_t) e] == kinds[(size_t) i]) ++e;
            const double t0 = i == 0 ? 0.0 : (i - 0.5) * step / fs, t1 = e == steps ? end : (e - 0.5) * step / fs;
            if (! found.spans.empty() && (t1 - t0 < 0.02 || found.spans.back().kind == kinds[(size_t) i])) found.spans.back().end = t1;
            else found.spans.push_back ({ kinds[(size_t) i], t0, t1 });
            i = e;
        }
        return true;
    }
}

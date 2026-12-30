#pragma once

#include "notes/NotesCore.h"
#include "midi/nets/Nets.h"
#include "util/Crew.h"

/*  What Convert to MIDI's two networks are given to hear (nets/Nets.h), and how a clip of any length goes past them.

    A clip is read a stretch at a time, brought to the rate a network learnt at, turned into frames of levels (decibels of
    a kind) in bands that follow the ear, and handed over in windows that overlap, several at once on as many cores. What
    is kept of a frame is the network's answers, a byte each: a two-hour film takes under 130 MB.

    The bands must be what the training made (tools/midi-training/pfeat.py and dfeat.py): self-test group 270 holds the
    two to each other. */

namespace tonkori::a2m
{
    namespace tn = tonkori::notes;

    //==============================================================================
    /** A sound at another rate: a windowed sinc (ten zero crossings each side, Kaiser), its cut-off at the lower rate's
        half. Any stretch may be asked for, in any order; what lies outside the sound is silence. */
    class AtRate
    {
    public:
        AtRate (const tn::MonoSource& s, double from, double to) : source (s), ratio (from / to), same (std::abs (from - to) < 1.0e-6)
        {
            length = (juce::int64) std::floor ((double) s.length / ratio);
            const double widen = juce::jmax (1.0, ratio);
            reach = zeros * widen;
            table.resize ((size_t) (zeros * steps) + 2);
            const double beta = 6.0, whole = bessel (beta);
            for (size_t i = 0; i < table.size(); ++i)
            {
                const double x = (double) i / steps, w = x < zeros ? bessel (beta * std::sqrt (1.0 - x * x / (zeros * zeros))) / whole : 0.0;
                table[i] = (float) ((i == 0 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x)) * w / widen);
            }
            scale = steps / widen;
        }

        juce::int64 length = 0;

        void read (juce::int64 start, int n, float* to) const
        {
            if (same) { source.read (start, n, to); return; }
            const auto first = (juce::int64) std::floor ((double) start * ratio - reach) - 1;
            const int count = (int) ((juce::int64) std::ceil ((double) (start + n) * ratio + reach) + 2 - first);
            held.resize ((size_t) count);
            source.read (first, count, held.data());
            for (int i = 0; i < n; ++i)
            {
                const double at = (double) (start + i) * ratio - (double) first;
                const int a = juce::jmax (0, (int) std::ceil (at - reach)), b = juce::jmin (count - 1, (int) std::floor (at + reach));
                double sum = 0;
                for (int k = a; k <= b; ++k)
                {
                    const double x = std::abs ((double) k - at) * scale;
                    const auto j = (size_t) x;
                    const float f = (float) (x - (double) j);
                    sum += (double) held[(size_t) k] * (table[j] + f * (table[j + 1] - table[j]));
                }
                to[i] = (float) sum;
            }
        }

    private:
        static constexpr int zeros = 10, steps = 512;
        static double bessel (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / 2 / k) * (x / 2 / k); s += t; } return s; }
        const tn::MonoSource& source;
        double ratio, reach = 0, scale = 1;
        bool same;
        std::vector<float> table;
        mutable std::vector<float> held;
    };

    //==============================================================================
    /** One length of window read into a set of bands: each band is a triangle over the spectrum's levels. */
    struct Bands
    {
        int order = 11;
        struct Band { int to = 0, first = 0; std::vector<float> weight; };
        std::vector<Band> bands;

        int size() const { return 1 << order; }
        void add (int band, double low, double centre, double high, double rate)
        {
            const double binHz = rate / size();
            Band b;
            b.to = band;
            b.first = juce::jlimit (0, size() / 2, (int) std::ceil (low / binHz));
            double sum = 0;
            for (int k = b.first; k <= size() / 2 && k * binHz < high; ++k)
            {
                const double w = juce::jmax (0.0, juce::jmin ((k * binHz - low) / (centre - low), (high - k * binHz) / (high - centre)));
                b.weight.push_back ((float) w);
                sum += w;
            }
            for (auto& w : b.weight) w = (float) (w / sum);
            bands.push_back (std::move (b));
        }
    };

    /** Turns audio into a network's frames. Its own memory and transforms, so one for each thread. */
    class Ear
    {
    public:
        /** `audio` holds frames * hop samples and `before()` more on each side; frame t is centred on sample t * hop. */
        static constexpr int before() { return 4096; }

        /** For the note finder: 22,050 Hz, 50 frames a second. */
        static Ear forNotes()
        {
            Ear e;
            e.rate = 22050.0; e.hop = 441; e.lines = spectrumBands; e.views = 2; e.loud = 1000.0f; e.floor = 3.0e-2f; e.slope = 0.6f;
            for (int order : { 13, 12, 11, 10, 9 }) { e.sets.push_back ({ {}, {}, 0 }); e.sets.back().bands.order = order; }
            const auto levels = [] (double hz) { return hz < 190 ? 0 : hz < 420 ? 1 : hz < 900 ? 2 : 3; };       // long windows low down
            for (int view = 0; view < 2; ++view)
                for (int b = 0; b < spectrumBands; ++b)
                {
                    const double hz = tn::midiToHz (21.0 - 1.0 / 3.0 + b / 3.0);
                    const int set = view == 0 ? levels (hz) : juce::jmin (levels (hz) + 2, 4);
                    const double half = juce::jmax (e.rate / (1 << e.sets[(size_t) set].bands.order), hz * (std::pow (2.0, 1.0 / 36.0) - 1.0));
                    e.sets[(size_t) set].bands.add (b * 2 + view, hz - half, hz, hz + half, e.rate);
                }
            e.prepare();
            return e;
        }

        /** For the drum finder: 44,100 Hz, 100 frames a second. */
        static Ear forDrums()
        {
            Ear e;
            e.rate = 44100.0; e.hop = 441; e.lines = nets::Drums::bands; e.views = 2; e.loud = 300.0f; e.floor = 1.0e-2f; e.slope = 0.7f;
            for (int view = 0; view < 2; ++view)
            {
                e.sets.push_back ({ {}, {}, 0 });
                auto& set = e.sets.back().bands;
                set.order = view == 0 ? 11 : 9;
                const double binHz = e.rate / set.size();
                const auto edge = [&] (int i) { return 28.0 * std::pow (17500.0 / 28.0, (double) i / (e.lines + 1)); };
                for (int b = 0; b < e.lines; ++b)
                    set.add (b * 2 + view, juce::jmin (edge (b), edge (b + 1) - binHz), edge (b + 1), juce::jmax (edge (b + 2), edge (b + 1) + binHz), e.rate);
            }
            e.prepare();
            return e;
        }

        double rate = 0;
        int hop = 0;

        /** `to` gets frames x lines x 2 levels. */
        void levels (const float* audio, int frames, float* to)
        {
            const int width = lines * views;
            for (int t = 0; t < frames; ++t)
            {
                auto* row = to + (size_t) t * (size_t) width;
                for (auto& s : sets)
                {
                    const int n = s.bands.size();
                    const auto* a = audio + before() + t * hop - n / 2;
                    for (int i = 0; i < n; ++i) work[(size_t) i] = a[i] * s.window[(size_t) i];
                    std::fill (work.begin() + n, work.begin() + 2 * n, 0.0f);
                    s.fft->performFrequencyOnlyForwardTransform (work.data(), true);
                    for (auto& b : s.bands.bands)
                    {
                        float sum = 0;
                        for (size_t k = 0; k < b.weight.size(); ++k) sum += work[(size_t) b.first + k] * b.weight[k];
                        row[b.to] = std::log10 (sum * loud + floor) * slope;
                    }
                }
            }
        }

        /** How loud each key is in a frame of those views (dB: its first three harmonics together), and after the 88 keys, how
            loud everything is. */
        static void loudness (const float* given, std::array<float, nets::Notes::keys + 1>& dB)
        {
            const auto power = [] (float level) { const float a = juce::jmax (0.0f, std::pow (10.0f, level / 0.6f) - 3.0e-2f); return (double) a * a; };
            double all = 1.0e-3;
            for (int b = 0; b < nets::Notes::bands; ++b) all += power (given[b * nets::Notes::views + 9]);
            for (int k = 0; k < nets::Notes::keys; ++k)
            {
                const auto* at = given + (3 * k + 1) * nets::Notes::views;                 // the key's middle band
                dB[(size_t) k] = (float) (10.0 * std::log10 (1.0e-3 + power (at[1]) + power (at[2]) + power (at[3])));
            }
            dB[nets::Notes::keys] = (float) (10.0 * std::log10 (all));
        }

        /** The note finder's twelve views of each of its 264 bands: the band, and what stands an octave below and at its
            harmonics, in the levels sharp in pitch (nine) and in those sharp in time (three). */
        static void harmonics (const float* levels, int frames, float* to)
        {
            static const std::array<int, nets::Notes::views> away = []
            {
                std::array<int, nets::Notes::views> a {};
                const double of[] = { 0.5, 1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3 };
                for (size_t i = 0; i < a.size(); ++i) a[i] = (int) std::lround (36.0 * std::log2 (of[i]));
                return a;
            }();
            static const float quiet = std::log10 (3.0e-2f) * 0.6f;
            for (int t = 0; t < frames; ++t)
                for (int b = 0; b < nets::Notes::bands; ++b)
                    for (int v = 0; v < nets::Notes::views; ++v)
                    {
                        const int from = b + away[(size_t) v];
                        *to++ = from >= 0 && from < spectrumBands ? levels[((size_t) t * spectrumBands + (size_t) from) * 2 + (v < 9 ? 0 : 1)] : quiet;
                    }
        }

        static constexpr int spectrumBands = 311;            // up to the top of what 22,050 Hz holds

    private:
        struct Set { Bands bands; std::vector<float> window; std::unique_ptr<juce::dsp::FFT> fft; };
        std::vector<Set> sets;
        std::vector<float> work;
        int lines = 0, views = 2;
        float loud = 1, floor = 0, slope = 1;

        void prepare()
        {
            for (auto& s : sets)
            {
                const int n = s.bands.size();
                s.window.resize ((size_t) n);
                for (int i = 0; i < n; ++i) s.window[(size_t) i] = (float) ((1.0 - std::cos (juce::MathConstants<double>::twoPi * i / n)) / n);
                s.fft = std::make_unique<juce::dsp::FFT> (s.bands.order);
                work.resize (juce::jmax (work.size(), (size_t) n * 2));
            }
        }
    };

    //==============================================================================
    /** How loud a clip is where it is loud, so that a quiet recording is heard as a loud one is: the level that one tenth
        of a second in fifty goes over. One click does not set it. 0 for silence; false if stopped. */
    inline bool loudness (const tn::MonoSource& x, double fs, float& level, const tn::KeepGoing& keepGoing = {})
    {
        level = 0;
        const int block = juce::jmax (1, (int) (fs / 10.0)), stretch = juce::jmax (1, 131072 / block) * block;
        std::vector<float> audio ((size_t) stretch), peaks;
        for (juce::int64 at = 0; at < x.length; at += stretch)
        {
            if (keepGoing && ! keepGoing()) return false;
            const int n = (int) juce::jmin ((juce::int64) stretch, x.length - at);
            x.read (at, n, audio.data());
            for (int i = 0; i < n; i += block)
            {
                float p = 0;
                for (int k = i; k < juce::jmin (n, i + block); ++k) { const float v = std::abs (audio[(size_t) k]); if (v > p && v < 1.0e6f) p = v; }
                peaks.push_back (p);
            }
        }
        if (peaks.empty()) return true;
        const auto at = peaks.begin() + (std::ptrdiff_t) ((double) (peaks.size() - 1) * 0.98);
        std::nth_element (peaks.begin(), at, peaks.end());
        level = *at > 1.0e-5f ? *at : 0.0f;
        return true;
    }

    /** A clip past a network. `answer (frame, values, given)` has every frame's answers in order, and what the network was
        given for it, on the calling thread.
        `heard` (0..1) is asked about five times a second whether to go on. */
    template <typename Hear, typename Answer>
    inline bool listen (const tn::MonoSource& x, double fs, bool drums, float gain, int perFrameIn, int perFrameOut, Hear&& hear, Answer&& answer,
                        const std::function<bool (double)>& heard)
    {
        constexpr int core = 256, spare = 64, window = core + 2 * spare;
        auto makeEar = [drums] { return drums ? Ear::forDrums() : Ear::forNotes(); };
        Crew crew;
        std::vector<Ear> ears;
        for (int i = 0; i < crew.size(); ++i) ears.push_back (makeEar());
        const double rate = ears[0].rate;
        const int hop = ears[0].hop;
        const AtRate source (x, fs, rate);
        const int total = (int) juce::jmin ((juce::int64) std::numeric_limits<int>::max() / 2, source.length / hop + 1);
        const int samples = window * hop + 2 * Ear::before();
        struct Slot { std::vector<float> audio, levels, in, out; };
        std::vector<Slot> slots ((size_t) crew.size());
        for (int from = 0; from < total;)
        {
            if (heard && ! heard ((double) from / total)) return false;
            int used = 0;
            for (; used < crew.size() && from + used * core < total; ++used)
            {
                auto& s = slots[(size_t) used];
                s.audio.resize ((size_t) samples);
                source.read ((juce::int64) (from + used * core - spare) * hop - Ear::before(), samples, s.audio.data());
                for (auto& v : s.audio) v = std::isfinite (v) ? juce::jlimit (-8.0f, 8.0f, v * gain) : 0.0f;
            }
            crew.run (used, [&] (int i)
            {
                auto& s = slots[(size_t) i];
                s.in.resize ((size_t) window * (size_t) perFrameIn);
                s.out.resize ((size_t) window * (size_t) perFrameOut);
                if (drums) ears[(size_t) i].levels (s.audio.data(), window, s.in.data());
                else
                {
                    s.levels.resize ((size_t) window * (size_t) Ear::spectrumBands * 2);
                    ears[(size_t) i].levels (s.audio.data(), window, s.levels.data());
                    Ear::harmonics (s.levels.data(), window, s.in.data());
                }
            });
            if (heard && ! heard (juce::jmin (1.0, ((double) from + 0.5 * used * core) / total))) return false;
            crew.run (used, [&] (int i) { hear (slots[(size_t) i].in.data(), window, slots[(size_t) i].out.data()); });
            for (int i = 0; i < used; ++i)
                for (int t = 0; t < core && from + i * core + t < total; ++t)
                    answer (from + i * core + t, slots[(size_t) i].out.data() + (size_t) (spare + t) * (size_t) perFrameOut,
                            slots[(size_t) i].in.data() + (size_t) (spare + t) * (size_t) perFrameIn);
            from += used * core;
        }
        return ! heard || heard (1.0);
    }
}

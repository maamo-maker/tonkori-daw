#pragma once

#include <JuceHeader.h>
#include "notes/NotesCore.h"
#include "util/Crew.h"

/*  Stem purification: what a separator leaves in a stem that belongs to another (bleed), and the noise between
    notes, moved out by what each kind of instrument is.

    A fixed EQ curve per instrument cannot do it: the bleed sits at the same frequencies as the instrument
    (a guitar's mids in the vocal, a hi-hat's air in the guitar). What tells them apart is behaviour:
      - drums are transients and noise: in the drum stem, energy that is steady and tonal (a held note
        bleeding in) is weighed down;
      - bass and voice are one pitch at a time: their energy belongs on the harmonics of the pitch Tonkori
        Notes tracks in the stem; between the harmonics it is weighed down (a voice's consonants, above
        4 kHz, are left alone);
      - each instrument keeps to its range: bass above a few kHz is weighed down gently.
    The weights are priors on each stem's spectrum; the stems are then re-made from the mix by soft masks
    (Wiener filtering), so energy weighed down in one stem goes to the stem that claims it, nothing is
    thrown away, and the stems add up to the mix exactly. A noise gate per stem then takes out its own
    floor (learned from its quietest moments) and puts it in a Residual, so stems + Residual = mix.

    Purity 0 leaves the separator's stems as they are; 1 is the strongest. A reference recording of an
    instrument can be given as its profile: its long-term spectrum then weights that stem too.

    A clip of any length is cleaned in the same memory (28 Dec 2026: a film's stems took 1.2 GB a minute, reached
    129 GB, and restarted the Mac). The audio is read, cleaned and handed on a few seconds at a time. What has to be
    known of the whole clip first is learned in passes that keep only a summary:
      - the pitch of each one-voice stem, over the whole stem: one small record a frame (11 MB an hour);
      - each stem's floor, over the whole clip: how often each level occurs at each frequency (a histogram, the same
        size for any clip). A short clip's levels are kept as they are, so it comes out exactly as it always did. */

namespace tonkori::stems::purify
{
    enum class Kind { drums, bass, vocals, guitar, piano, strings, other };

    inline Kind kindOf (const juce::String& name)
    {
        const auto n = name.toLowerCase();
        if (n.contains ("drum")) return Kind::drums;
        if (n.contains ("bass")) return Kind::bass;
        if (n.contains ("vocal") || n.contains ("voice")) return Kind::vocals;
        if (n.contains ("guitar")) return Kind::guitar;
        if (n.contains ("piano") || n.contains ("keys")) return Kind::piano;
        if (n.contains ("string")) return Kind::strings;
        return Kind::other;
    }

    struct Options
    {
        double purity = 0.6;                       // 0 = the separator's stems, 1 = strongest
        bool gate = true;                          // the per-stem noise floor goes to the Residual
        bool remix = false;                        // re-make the stems from the mix with soft masks (else: each from its own estimate)
        std::map<int, std::vector<float>> profiles; // stem index -> long-term spectrum (fftSize/2+1 bins) of a reference
    };

    constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hop = fftSize / 4, bins = fftSize / 2 + 1;
    constexpr int reach = 8;                       // the harmonic / percussive split looks 8 frames and 8 bins each way

    /** Frames for a signal of n samples: they start one window before it. */
    inline juce::int64 framesFor (juce::int64 n) { return (n + fftSize) / hop + 1; }

    inline const std::vector<float>& window()
    {
        static const std::vector<float> w = []
        {
            std::vector<float> v ((size_t) fftSize);
            for (int i = 0; i < fftSize; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);
            return v;
        }();
        return w;
    }

    using Bin = std::complex<float>;

    //==============================================================================
    /** Stereo audio read a stretch at a time; outside it is silence. `read` returns false when the audio cannot be read. */
    struct Source
    {
        juce::int64 length = 0;
        std::function<bool (juce::int64 start, int n, float* left, float* right)> read;

        static Source of (const juce::AudioBuffer<float>& b)
        {
            return { b.getNumSamples(), [&b] (juce::int64 start, int n, float* l, float* r)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto* x = b.getReadPointer (juce::jmin (ch, b.getNumChannels() - 1));
                    auto* to = ch == 0 ? l : r;
                    for (int i = 0; i < n; ++i) { const auto k = start + i; to[i] = k >= 0 && k < b.getNumSamples() ? x[k] : 0.0f; }
                }
                return true;
            } };
        }
    };

    /** The cleaned stems, in order from the first sample: channels[2 * stem + channel]. False when they cannot be kept
        (the disk is full, say): the work then stops. */
    using Sink = std::function<bool (const float* const* channels, int n)>;

    enum class End { done, cancelled, failed };

    //==============================================================================
    /** The spectra of a stream, a block of frames after another. */
    class Analyser
    {
    public:
        explicit Analyser (int mostFrames) : left ((size_t) fftSize + (size_t) mostFrames * hop, 0.0f), right (left.size(), 0.0f), buf ((size_t) fftSize * 2) {}

        /** The next `count` frames into to[0] and to[1] (count x bins each). */
        bool next (const Source& x, int count, Bin* const* to)
        {
            // the last window's audio is still here; each frame adds a hop
            if (! x.read (at, count * hop, left.data() + fftSize - hop, right.data() + fftSize - hop)) return false;
            const auto& w = window();
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& audio = ch == 0 ? left : right;
                for (int f = 0; f < count; ++f)
                {
                    const auto* x0 = audio.data() + (size_t) f * hop;
                    for (int i = 0; i < fftSize; ++i) buf[(size_t) i] = x0[i] * w[(size_t) i];
                    std::fill (buf.begin() + fftSize, buf.end(), 0.0f);
                    fft.performRealOnlyForwardTransform (buf.data(), true);
                    auto* y = to[ch] + (size_t) f * bins;
                    for (int k = 0; k < bins; ++k) y[k] = { buf[(size_t) (2 * k)], buf[(size_t) (2 * k + 1)] };
                }
                std::copy (audio.begin() + (long) count * hop, audio.begin() + (long) count * hop + fftSize - hop, audio.begin());
            }
            at += count * hop;
            return true;
        }

    private:
        juce::dsp::FFT fft { fftOrder };
        juce::int64 at = -hop;                     // frame 0 covers [-fftSize, 0): what it needs beyond the zeros here
        std::vector<float> left, right, buf;
    };

    /** Audio from spectra, a block of frames after another (Hann analysis and synthesis at a quarter hop: the squared
        windows sum to 1.5). */
    class Synthesiser
    {
    public:
        explicit Synthesiser (int mostFrames) : buf ((size_t) fftSize * 2) { for (auto& o : out) o.assign ((size_t) fftSize + (size_t) mostFrames * hop, 0.0f); }

        /** Adds `count` frames. The first count x hop samples of audio (0) and audio (1) are then finished; read them,
            then call taken(). */
        void add (const Bin* const* from, int count)
        {
            const auto& w = window();
            const float norm = 1.0f / 1.5f;
            for (int ch = 0; ch < 2; ++ch)
                for (int f = 0; f < count; ++f)
                {
                    const auto* y = from[ch] + (size_t) f * bins;
                    for (int k = 0; k < bins; ++k) { buf[(size_t) (2 * k)] = y[k].real(); buf[(size_t) (2 * k + 1)] = y[k].imag(); }
                    for (int k = bins; k < fftSize; ++k) { buf[(size_t) (2 * k)] = y[fftSize - k].real(); buf[(size_t) (2 * k + 1)] = -y[fftSize - k].imag(); }
                    fft.performRealOnlyInverseTransform (buf.data());
                    auto* d = out[ch].data() + (size_t) f * hop;
                    for (int i = 0; i < fftSize; ++i) d[i] += buf[(size_t) i] * w[(size_t) i] * norm;
                }
        }

        const float* audio (int ch) const { return out[ch].data(); }

        void taken (int count)
        {
            for (auto& o : out)
            {
                std::copy (o.begin() + (long) count * hop, o.begin() + (long) count * hop + fftSize, o.begin());
                std::fill (o.begin() + fftSize, o.end(), 0.0f);
            }
        }

    private:
        juce::dsp::FFT fft { fftOrder };
        std::vector<float> out[2], buf;
    };

    /** A few numbers kept in order, for a running median. */
    struct Sorted
    {
        float v[2 * reach + 1];
        int n = 0;

        void put (float x) noexcept
        {
            int i = n++;
            while (i > 0 && v[i - 1] > x) { v[i] = v[i - 1]; --i; }
            v[i] = x;
        }
        void drop (float x) noexcept
        {
            int i = 0;
            while (i < n - 1 && v[i] != x) ++i;
            for (--n; i < n; ++i) v[i] = v[i + 1];
        }
        float median() const noexcept { return n > 0 ? v[n / 2] : 0.0f; }
    };

    /** Harmonic / percussive split by median filtering (Fitzgerald): for each bin, how much of it is steady in time
        (harmonic, near 1) rather than spread across frequency in a moment (percussive, near 0). Frames in order; each
        needs the eight after it. */
    class Harmonicity
    {
    public:
        /** Frame f's row, from the magnitudes of frames f - 8 ... f + 8 (row (g) gives frame g's); `frames` in all. */
        template <typename Row>
        void frame (juce::int64 f, juce::int64 frames, Row&& row, float* out)
        {
            if (f == 0) for (juce::int64 g = 0; g < juce::jmin (frames, (juce::int64) reach); ++g) enter (row (g));
            if (f - reach - 1 >= 0) leave (row (f - reach - 1));
            if (f + reach < frames) enter (row (f + reach));
            const float* m = row (f);
            Sorted across;
            for (int k = 0; k < juce::jmin (bins, reach); ++k) across.put (m[k]);
            for (int k = 0; k < bins; ++k)
            {
                if (k - reach - 1 >= 0) across.drop (m[k - reach - 1]);
                if (k + reach < bins) across.put (m[k + reach]);
                const float h = along[(size_t) k].median(), p = across.median();
                out[k] = (h * h) / (h * h + p * p + 1.0e-20f);
            }
        }

    private:
        void enter (const float* m) { for (int k = 0; k < bins; ++k) along[(size_t) k].put (m[k]); }
        void leave (const float* m) { for (int k = 0; k < bins; ++k) along[(size_t) k].drop (m[k]); }
        std::vector<Sorted> along = std::vector<Sorted> ((size_t) bins);
    };

    /** Weights for a one-voice stem: 1 on the harmonics of its tracked pitch, lower between them, 1 where no pitch is
        heard (silence, consonants, noise). */
    inline void harmonicComb (const tonkori::notes::Analysis& a, double rate, juce::int64 f, float between, double keepAboveHz, float* w)
    {
        // the frame's centre in the signal, and the pitch frame nearest it
        const double binHz = rate / fftSize, t = ((double) f * hop - fftSize + fftSize * 0.5) / rate;
        if (t < 0 || a.frames.empty()) return;
        const auto& pf = a.frames[(size_t) a.frameAt (t)];
        if (pf.midi <= 0 || pf.confidence < 0.6f) return;
        const double f0 = 440.0 * std::pow (2.0, (pf.midi - 69.0) / 12.0);
        for (int k = 1; k < bins; ++k)
        {
            const double hz = k * binHz;
            if (hz >= keepAboveHz) break;
            const double h = hz / f0;
            const double dist = std::abs (h - std::round (h)) * f0;       // Hz from the nearest harmonic
            const double tol = juce::jmax (1.5 * binHz, 0.035 * hz);       // a bin and a half, or vibrato's reach
            if (h < 0.5 || dist > tol) w[k] = between;                     // below the fundamental, or between harmonics
        }
    }

    //==============================================================================
    /** Each stem's floor at each frequency: the level a fifth of the clip's moments stay under. Learned over the whole
        clip in the same memory for any length: how often each level occurs (sixteen steps an octave of power, 0.19 dB,
        and the value read between them). A clip short enough for that memory keeps its levels, and its floor is exact. */
    class Floors
    {
    public:
        Floors (int stems, juce::int64 numFrames) : frames (numFrames), exact (numFrames <= juce::jmax ((juce::int64) steps, (juce::int64) 512))
        {
            for (int j = 0; j < stems; ++j)
                if (exact) levels.emplace_back ((size_t) numFrames * bins, 0.0f);
                else       counts.emplace_back ((size_t) steps * bins, 0u);
        }

        void add (int stem, juce::int64 frame, const float* power)
        {
            if (exact) std::copy (power, power + bins, levels[(size_t) stem].begin() + (std::ptrdiff_t) (frame * bins));
            else for (int k = 0; k < bins; ++k) ++counts[(size_t) stem][(size_t) k * steps + (size_t) stepOf (power[k])];
        }

        std::vector<float> of (int stem) const
        {
            std::vector<float> out ((size_t) bins);
            const auto rank = frames / 5;
            if (exact)
            {
                std::vector<float> col ((size_t) frames);
                for (int k = 0; k < bins; ++k)
                {
                    for (juce::int64 f = 0; f < frames; ++f) col[(size_t) f] = levels[(size_t) stem][(size_t) (f * bins + k)];
                    std::nth_element (col.begin(), col.begin() + (std::ptrdiff_t) rank, col.end());
                    out[(size_t) k] = col[(size_t) rank];
                }
                return out;
            }
            for (int k = 0; k < bins; ++k)
            {
                const auto* c = counts[(size_t) stem].data() + (size_t) k * steps;
                juce::int64 before = 0;
                int s = 0;
                while (s < steps - 1 && before + c[s] <= rank) before += c[s++];
                const double lo = levelAt (s), hi = levelAt (s + 1);
                out[(size_t) k] = s == 0 ? 0.0f : (float) (lo + (hi - lo) * ((double) (rank - before) + 0.5) / juce::jmax (1.0, (double) c[s]));
            }
            return out;
        }

        bool isExact() const { return exact; }

    private:
        // a float's own exponent and the top four bits of its mantissa: from 2^-80 to 2^32
        static constexpr int perOctave = 16, lowest = -80, octaves = 112, steps = perOctave * octaves + 1;
        static int stepOf (float p) noexcept
        {
            if (! (p > 0.0f)) return 0;                                     // nothing at all (or not a number)
            juce::uint32 bitsOf;
            std::memcpy (&bitsOf, &p, sizeof (bitsOf));
            return juce::jlimit (1, steps - 1, (int) (bitsOf >> 19) - (lowest + 127) * perOctave + 1);
        }
        static double levelAt (int step)
        {
            if (step <= 0) return 0.0;
            const int s = step - 1;
            return std::ldexp (1.0 + (double) (s % perOctave) / perOctave, lowest + s / perOctave);
        }

        juce::int64 frames;
        bool exact;
        std::vector<std::vector<float>> levels;
        std::vector<std::vector<juce::uint32>> counts;
    };

    //==============================================================================
    /** Cleans stems of any length: reads them and the mix from their sources, hands the cleaned stems to `sink` in
        order. What the cleaning takes out of them is the mix less their sum: the caller's Residual. `progress` gets
        0...1 a few times a second and returns false to cancel. Every source is read forwards, up to three times. */
    class Cleaner
    {
    public:
        Cleaner (const Source& mixAudio, const std::vector<Source>& stemAudio, const juce::StringArray& stemNames, double sampleRate, const Options& options,
                 std::function<bool (double)> report = {}, int threads = 0)
            : mix (mixAudio), stems (stemAudio), names (stemNames), rate (sampleRate), o (options), progress (std::move (report)),
              purity ((float) juce::jlimit (0.0, 1.0, options.purity)), floorW (1.0f - 0.85f * purity),       // the most a prior takes away: to 15 % at full purity
              n (mixAudio.length), frames (framesFor (n)), crew (threads > 0 ? threads : juce::jlimit (1, 8, juce::SystemStats::getNumPhysicalCpus()))
        {}

        End run (const Sink& sink)
        {
            const int S = (int) stems.size();
            if (S == 0 || n <= 0) return End::done;
            if (o.purity <= 0.0) return copy (sink);

            // 1: the pitch of the one-voice stems, over the whole of each
            pitch.resize ((size_t) S);
            int voices = 0, voice = 0;
            for (int j = 0; j < S; ++j) voices += tracked (j) ? 1 : 0;
            bool readable = true;
            for (int j = 0; j < S; ++j)
                if (tracked (j))
                {
                    std::vector<float> l, r;
                    tonkori::notes::MonoSource mono { stems[(size_t) j].length, [&] (juce::int64 start, int count, float* to)
                    {
                        l.resize ((size_t) count); r.resize ((size_t) count);
                        readable = stems[(size_t) j].read (start, count, l.data(), r.data()) && readable;
                        for (int i = 0; i < count; ++i) to[i] = (l[(size_t) i] + r[(size_t) i]) * 0.5f;
                        reached = juce::jmax (reached, start + count);
                    } };
                    reached = 0;
                    if (! tonkori::notes::trackPitch (mono, rate, pitch[(size_t) j],
                                                      [&] { return readable && step (pitchShare * (voice + (double) reached / (double) n) / voices); }, &crew))
                        return readable ? End::cancelled : End::failed;
                    ++voice;
                }

            // 2: each stem's floor, learned from its quietest moments over the whole clip
            std::vector<std::vector<float>> floors;
            if (o.gate)
            {
                Floors learned (S, frames);
                if (const auto e = pass (nullptr, &learned, nullptr, pitchShare, learnShare); e != End::done) return e;
                for (int j = 0; j < S; ++j) floors.push_back (learned.of (j));
            }

            // 3: the cleaning itself
            const double from = pitchShare + learnShare;
            if (const auto e = pass (&floors, nullptr, &sink, from, 1.0 - from); e != End::done) return e;
            return step (1.0) ? End::done : End::cancelled;
        }

        static constexpr int block = 64;                    // frames at a time: 1.4 s at 48 kHz

    private:
        static constexpr double pitchShare = 0.2, learnShare = 0.35;

        bool step (double p) { return ! progress || progress (p); }
        bool tracked (int j) const { const auto k = kindOf (names[j]); return k == Kind::bass || k == Kind::vocals; }

        /** The separator's stems as they are. */
        End copy (const Sink& sink)
        {
            constexpr int count = 65536;
            std::vector<std::vector<float>> audio (stems.size() * 2, std::vector<float> ((size_t) count));
            std::vector<const float*> channels;
            for (auto& a : audio) channels.push_back (a.data());
            for (juce::int64 at = 0; at < n; at += count)
            {
                if (! step ((double) at / (double) n)) return End::cancelled;
                const int now = (int) juce::jmin ((juce::int64) count, n - at);
                for (size_t j = 0; j < stems.size(); ++j) if (! stems[j].read (at, now, audio[2 * j].data(), audio[2 * j + 1].data())) return End::failed;
                if (! sink (channels.data(), now)) return End::failed;
            }
            return step (1.0) ? End::done : End::cancelled;
        }

        /** What one stem needs while the clip goes by: the frames in hand (the block, and eight each side of it). */
        struct Track
        {
            Track() : in (block + reach), out (block + 2 * reach)
            {
                for (auto& s : spectra) s.resize (held);
                for (auto& c : cleaned) c.resize (most);
                power.resize (held); weight.resize (held); mask.resize (most); kept.resize (most); last.assign ((size_t) bins, 0.0f);
            }
            static constexpr size_t held = (size_t) (block + 3 * reach + 2) * bins, most = (size_t) (block + 2 * reach) * bins;
            Analyser in;
            Synthesiser out;
            std::vector<Bin> spectra[2], cleaned[2];
            std::vector<float> power, magnitude, weight;    // the frames held
            std::vector<float> mask, kept;                  // the frames being finished: what each bin is multiplied by, and the power that leaves
            std::vector<float> last;                        // the gate, one frame ago
            std::unique_ptr<Harmonicity> steady;
            std::vector<float> fixed;                       // the weights that are the same in every frame (range, profile)
        };

        /** One pass over the clip: learns the floors, or cleans with them. */
        End pass (const std::vector<std::vector<float>>* floors, Floors* learn, const Sink* sink, double shareFrom, double share)
        {
            const int S = (int) stems.size();
            std::vector<std::unique_ptr<Track>> tracks;
            for (int j = 0; j < S; ++j)
            {
                auto t = std::make_unique<Track>();
                if (kindOf (names[j]) == Kind::drums) { t->steady = std::make_unique<Harmonicity>(); t->magnitude.resize (Track::held); }
                t->fixed = fixedWeights (j);
                tracks.push_back (std::move (t));
            }
            std::unique_ptr<Track> whole;                   // the mix's own spectra, when the stems are re-made from it
            if (o.remix) whole = std::make_unique<Track>();
            std::vector<const float*> channels ((size_t) S * 2);
            std::atomic<bool> unreadable { false };

            juce::int64 first = 0, loaded = 0, given = 0;   // frame held first; frames read; frames finished
            while (given < frames)
            {
                if (! step (shareFrom + share * (double) given / (double) frames)) return End::cancelled;

                const int fresh = (int) juce::jmin ((juce::int64) block, frames - loaded), at = (int) (loaded - first);
                crew.run (S + (whole != nullptr ? 1 : 0), [&] (int j)
                {
                    auto& t = j < S ? *tracks[(size_t) j] : *whole;
                    Bin* to[2] = { t.spectra[0].data() + (size_t) at * bins, t.spectra[1].data() + (size_t) at * bins };
                    if (! t.in.next (j < S ? stems[(size_t) j] : mix, fresh, to)) { unreadable = true; return; }
                    auto* p = t.power.data() + (size_t) at * bins;
                    for (size_t c = 0; c < (size_t) fresh * bins; ++c) p[c] = 0.5f * (std::norm (to[0][c]) + std::norm (to[1][c]));    // both channels averaged
                    if (t.steady != nullptr) for (size_t c = 0; c < (size_t) fresh * bins; ++c) t.magnitude[(size_t) at * bins + c] = std::sqrt (p[c]);
                });
                if (unreadable) return End::failed;
                loaded += fresh;

                // each stem's own weights for the frames whose neighbours are all here
                const auto until = loaded == frames ? frames : juce::jmax (given, loaded - reach);
                const int count = (int) (until - given), from = (int) (given - first);
                if (count > 0)
                {
                    crew.run (S, [&] (int j) { weigh (j, *tracks[(size_t) j], first, from, count); });
                    crew.run (S, [&] (int j)
                    {
                        auto& t = *tracks[(size_t) j];
                        shareOut (j, tracks, whole.get(), from, count);
                        if (learn != nullptr) for (int f = 0; f < count; ++f) learn->add (j, given + f, t.kept.data() + (size_t) f * bins);
                        else clean (t, floors->empty() ? nullptr : (*floors)[(size_t) j].data(), count, given == 0);
                    });
                    if (sink != nullptr)
                    {
                        // sample 0 is one window after frame 0's start; the last frame ends what is left
                        const auto begins = given * hop - fftSize, ends = until == frames ? n : juce::jmin (n, until * hop - fftSize);
                        const auto a = juce::jlimit ((juce::int64) 0, n, begins);
                        if (ends > a)
                        {
                            for (int j = 0; j < S; ++j) for (int ch = 0; ch < 2; ++ch) channels[(size_t) (2 * j + ch)] = tracks[(size_t) j]->out.audio (ch) + (a - begins);
                            if (! (*sink) (channels.data(), (int) (ends - a))) return End::failed;
                        }
                        for (auto& t : tracks) t->out.taken (count);
                    }
                    given = until;
                }

                // keep the frames the next ones look back at
                if (const auto keepFrom = juce::jmax (first, given - reach - 1); keepFrom > first)
                {
                    const auto drop = (std::ptrdiff_t) (keepFrom - first) * bins, keep = (std::ptrdiff_t) (loaded - keepFrom) * bins;
                    auto slide = [&] (auto& v) { if (! v.empty()) std::copy (v.begin() + drop, v.begin() + drop + keep, v.begin()); };
                    for (int j = 0; j < S + (whole != nullptr ? 1 : 0); ++j)
                    {
                        auto& t = j < S ? *tracks[(size_t) j] : *whole;
                        slide (t.spectra[0]); slide (t.spectra[1]); slide (t.power); slide (t.magnitude);
                    }
                    first = keepFrom;
                }
            }
            return End::done;
        }

        /** What an instrument's range and a given profile weigh down, the same at every moment. */
        std::vector<float> fixedWeights (int j) const
        {
            std::vector<float> w ((size_t) bins, 1.0f);
            const double binHz = rate / fftSize;
            if (kindOf (names[j]) == Kind::bass)
                for (int k = 0; k < bins; ++k)
                    if (const double hz = k * binHz; hz > 1500.0) w[(size_t) k] = (float) juce::jmax ((double) floorW, 1.0 - purity * juce::jmin (1.0, (hz - 1500.0) / 4500.0));
            if (auto it = o.profiles.find (j); it != o.profiles.end() && (int) it->second.size() == bins)
            {
                // a reference's long-term spectrum, relative to its loudest bin: a soft extra weight
                const float peak = *std::max_element (it->second.begin(), it->second.end()) + 1.0e-20f;
                for (int k = 0; k < bins; ++k)
                    w[(size_t) k] *= juce::jmax (floorW, 1.0f - purity * (1.0f - std::pow (it->second[(size_t) k] / peak, 0.25f)));
            }
            return w;
        }

        void weigh (int j, Track& t, juce::int64 first, int from, int count)
        {
            const auto kind = kindOf (names[j]);
            for (int f = 0; f < count; ++f)
            {
                auto* w = t.weight.data() + (size_t) (from + f) * bins;
                const auto frame = first + from + f;
                std::fill (w, w + bins, 1.0f);
                if (kind == Kind::drums)
                {
                    float h[bins];
                    t.steady->frame (frame, frames, [&] (juce::int64 g) { return t.magnitude.data() + (size_t) (g - first) * bins; }, h);
                    for (int k = 0; k < bins; ++k) w[k] = juce::jmax (floorW, 1.0f - purity * h[k] * h[k]);                 // steady tones weighed down
                }
                else if (kind == Kind::bass || kind == Kind::vocals)
                    harmonicComb (pitch[(size_t) j], rate, frame, floorW, kind == Kind::vocals ? 4000.0 : 6000.0, w);
                for (int k = 0; k < bins; ++k) w[k] *= t.fixed[(size_t) k];
            }
        }

        /** One stem's weights for a frame, once the others are looked at. Bleed needs a source: a prior only takes away
            where another stem is loud at the same moment and frequency (energy no other stem claims stays: it is this
            instrument's own, however it behaves). */
        void weighAgainstOthers (int j, const std::vector<std::unique_ptr<Track>>& tracks, size_t row, float* out) const
        {
            float other[bins];
            std::fill (other, other + bins, 0.0f);
            for (size_t q = 0; q < tracks.size(); ++q)
                if ((int) q != j)
                {
                    const auto* p = tracks[q]->power.data() + row;
                    for (int k = 0; k < bins; ++k) other[k] = juce::jmax (other[k], p[k]);
                }
            const auto* w = tracks[(size_t) j]->weight.data() + row;
            const auto* p = tracks[(size_t) j]->power.data() + row;
            for (int k = 0; k < bins; ++k)
            {
                const float r = other[k] / (p[k] + 1.0e-20f);
                const float evidence = r / (1.0f + r);                      // 0: nobody else there; 1: another stem dominates
                out[k] = w[k] >= 1.0f ? w[k] : 1.0f - (1.0f - w[k]) * evidence;
            }
        }

        /** What each stem gets of each bin, into t.mask, the audio that makes (before the gate) into t.cleaned, and its
            power into t.kept. */
        void shareOut (int j, const std::vector<std::unique_ptr<Track>>& tracks, const Track* whole, int from, int count) const
        {
            auto& t = *tracks[(size_t) j];
            const int S = (int) tracks.size();
            for (int f = 0; f < count; ++f)
            {
                const size_t row = (size_t) (from + f) * bins, to = (size_t) f * bins;
                auto* m = t.mask.data() + to;
                if (whole == nullptr) weighAgainstOthers (j, tracks, row, m);           // from its own estimate: what the priors weigh down is taken out of it
                else
                {
                    // soft masks from the weighted spectra: each bin of the mix shared out, all of it (equally when nobody claims it)
                    double total[bins], mine[bins];
                    float w[bins];
                    std::fill (total, total + bins, 0.0);
                    for (int q = 0; q < S; ++q)
                    {
                        weighAgainstOthers (q, tracks, row, w);
                        const auto* p = tracks[(size_t) q]->power.data() + row;
                        for (int k = 0; k < bins; ++k) { const double part = (double) w[k] * p[k]; total[k] += part; if (q == j) mine[k] = part; }
                    }
                    for (int k = 0; k < bins; ++k) m[k] = total[k] <= 1.0e-30 ? 1.0f / (float) S : (float) (mine[k] / total[k]);
                }
                const auto& s = whole != nullptr ? whole->spectra : t.spectra;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto* x = s[ch].data() + row;
                    auto* y = t.cleaned[ch].data() + to;
                    for (int k = 0; k < bins; ++k) y[k] = x[k] * m[k];
                }
                const auto *y0 = t.cleaned[0].data() + to, *y1 = t.cleaned[1].data() + to;
                auto* kept = t.kept.data() + to;
                for (int k = 0; k < bins; ++k) kept[k] = 0.5f * (std::norm (y0[k]) + std::norm (y1[k]));
            }
        }

        /** The gate: the stem's own floor goes out of it (to the Residual), smoothed across three bins and with a
            release of three frames (no musical noise from single cells). Then the audio. */
        void clean (Track& t, const float* floor, int count, bool start) const
        {
            const float beta = 2.0f * purity;
            if (floor != nullptr)
                for (int f = 0; f < count; ++f)
                {
                    const size_t to = (size_t) f * bins;
                    const auto* kept = t.kept.data() + to;
                    float g[bins];
                    for (int k = 0; k < bins; ++k) g[k] = juce::jlimit (0.0f, 1.0f, 1.0f - beta * floor[k] / (kept[k] + 1.0e-20f));
                    for (int k = 0; k < bins; ++k)
                    {
                        float sum = 0; int m = 0;
                        for (int d = -1; d <= 1; ++d) if (k + d >= 0 && k + d < bins) { sum += g[k + d]; ++m; }
                        auto& now = t.last[(size_t) k];
                        now = start && f == 0 ? sum / (float) m : juce::jmax (sum / (float) m, now * 0.6f);
                    }
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        auto* y = t.cleaned[ch].data() + to;
                        for (int k = 0; k < bins; ++k) y[k] *= t.last[(size_t) k];
                    }
                }
            const Bin* y[2] = { t.cleaned[0].data(), t.cleaned[1].data() };
            t.out.add (y, count);
        }

        const Source& mix;
        const std::vector<Source>& stems;
        juce::StringArray names;
        double rate;
        const Options& o;
        std::function<bool (double)> progress;
        float purity, floorW;
        juce::int64 n, frames, reached = 0;
        Crew crew;
        std::vector<tonkori::notes::Analysis> pitch;
    };

    /** Purifies stems held in memory, in place; `residual` receives what was taken out, so that stems + residual is the
        mix. For short audio (a test, a plug-in's own clip); Separate Stems streams through Cleaner. False if cancelled. */
    inline bool process (const juce::AudioBuffer<float>& mix, std::vector<juce::AudioBuffer<float>>& stems, const juce::StringArray& names,
                         double rate, const Options& o, juce::AudioBuffer<float>& residual, std::function<bool (double)> progress = {}, int threads = 0)
    {
        const int n = mix.getNumSamples();
        const auto whole = Source::of (mix);
        std::vector<Source> sources;
        for (auto& s : stems) sources.push_back (Source::of (s));
        int at = 0;
        const Sink sink = [&] (const float* const* channels, int count)
        {
            // what is written here has been read: a frame's audio is finished one window after the last frame that needs it
            for (size_t j = 0; j < stems.size(); ++j) for (int ch = 0; ch < 2; ++ch) stems[j].copyFrom (ch, at, channels[2 * j + (size_t) ch], count);
            at += count;
            return true;
        };
        if (Cleaner (whole, sources, names, rate, o, std::move (progress), threads).run (sink) != End::done) return false;
        residual.setSize (2, n);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* r = residual.getWritePointer (ch);
            std::fill (r, r + n, 0.0f);
            for (auto& s : stems) juce::FloatVectorOperations::add (r, s.getReadPointer (ch), n);
            const auto* m = mix.getReadPointer (juce::jmin (ch, mix.getNumChannels() - 1));
            for (int i = 0; i < n; ++i) r[i] = m[i] - r[i];
        }
        return true;
    }

    /** A reference recording's long-term spectrum, for Options::profiles. */
    inline std::vector<float> profileOf (const juce::AudioBuffer<float>& ref)
    {
        const auto x = Source::of (ref);
        Analyser a (1);
        std::vector<Bin> l ((size_t) bins), r ((size_t) bins);
        std::vector<float> lt ((size_t) bins, 0.0f);
        Bin* to[2] = { l.data(), r.data() };
        for (juce::int64 f = 0; f < framesFor (x.length); ++f)
        {
            a.next (x, 1, to);
            for (int k = 0; k < bins; ++k) lt[(size_t) k] += 0.5f * (std::norm (l[(size_t) k]) + std::norm (r[(size_t) k]));
        }
        return lt;
    }
}

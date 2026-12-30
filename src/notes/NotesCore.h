#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
 #include <juce_dsp/juce_dsp.h>
#endif
#include <rubberband/rubberband/RubberBandStretcher.h>
#include "util/Crew.h"
#include "notes/EditedAudio.h"
#include <set>

/*  Tonkori Notes: the engine behind the note editor (no UI, no plug-in code; tested headless).

    Analysis
      Pitch: YIN (de Cheveigne & Kawahara 2002) on windows of 43 ms every 5 ms (2048 and 256 samples at 48 kHz),
        difference function computed by FFT, parabolic refinement, voicing from the
        aperiodicity and level, median smoothing and octave-jump repair. Range 50-1500 Hz.
      Notes: voiced runs split where the pitch settles on a new value or the level re-attacks;
        each note keeps its centre pitch (median of its middle), its drift (slow pitch movement,
        < 4 Hz) and its modulation (vibrato), as separate curves.

    Editing (per note): pitch offset, drift amount, modulation amount, formant shift, gain,
      new start / end (timing and length), split, merge; macros: correct pitch toward the
      centre or the scale, quantise time to a grid.

    Rendering is transparent until touched: only the stretches of audio around edited notes
    are processed (Rubber Band R3, formant-preserving, pitch and time ratio driven every 256
    samples), with 10 ms crossfades at the seams; everything else is the source itself, bit for bit. The work goes
    through the audio a stretch at a time, from a working file to a working file (EditedAudio.h), so a clip of any length
    takes the same memory. */

namespace tonkori::notes
{
    constexpr int hop = 256, window = 2048;              // at 44.1 and 48 kHz

    /** So many times that at a higher rate, so that a frame is as long in time at every rate and the same notes are found. (It was
        256 and 2048 samples whatever the rate: at 96 kHz nothing under 94 Hz was a note, at 192 nothing under 188.) */
    inline int spread (double sampleRate) { return sampleRate <= 50000.0 ? 1 : sampleRate <= 100000.0 ? 2 : sampleRate <= 200000.0 ? 4 : 8; }

    inline double hzToMidi (double hz)  { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
    inline double midiToHz (double m)   { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

    inline juce::String noteName (double midi)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int n = (int) std::round (midi);
        return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }

    /** "C4", "F#2", "Eb5", "C-2" (the same octaves as noteName: C4 = 60), or a number; -1 if neither. */
    inline int parseNoteName (const juce::String& text)
    {
        auto t = text.trim();
        if (t.isEmpty()) return -1;
        if (t.containsOnly ("0123456789")) return juce::jlimit (0, 127, t.getIntValue());
        static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };       // A B C D E F G
        const auto c = juce::CharacterFunctions::toUpperCase (t[0]);
        if (c < 'A' || c > 'G') return -1;
        int pc = base[c - 'A'];
        int i = 1;
        while (i < t.length() && (t[i] == '#' || t[i] == 'b' || t[i] == 's'))
        {
            pc += t[i] == 'b' ? -1 : 1;
            ++i;
        }
        const auto oct = t.substring (i).trim();
        if (oct.isEmpty() || ! oct.containsOnly ("-0123456789")) return -1;
        return juce::jlimit (0, 127, (oct.getIntValue() + 1) * 12 + pc);
    }

    //==============================================================================
    struct PitchFrame
    {
        float midi = 0;          // 0 = unvoiced
        float confidence = 0;    // 1 - aperiodicity
        float levelDb = -120;
        float fineDb = -120;     // over one hop at the frame's centre (5 ms): shows the short dip of a note played again
    };

    struct Analysis
    {
        double sampleRate = 48000;
        juce::int64 numSamples = 0;
        int hop = notes::hop, window = notes::window;
        bool fine = false;                       // by the detector (Detect.h): each pitch is the one at its frame's middle, so what is made of it can be exact
        std::vector<PitchFrame> frames;          // one per hop

        double frameTime (int i) const          { return (i * hop + window / 2) / sampleRate; }
        int frameAt (double t) const            { return juce::jlimit (0, juce::jmax (0, (int) frames.size() - 1), (int) std::round ((t * sampleRate - window / 2) / hop)); }
    };

    /** One YIN pitch estimate over a frame of `size()` samples; all memory is allocated up front, so it is
        safe on the audio thread (live correction) as well as in offline analysis. */
    class FramePitch
    {
    public:
        explicit FramePitch (double sampleRate)
            : fs (sampleRate), window (notes::window * spread (sampleRate)), fftOrder (12 + (int) std::log2 (spread (sampleRate))), fftSize (1 << fftOrder), fft (fftOrder),
              spec ((size_t) fftSize), tmp ((size_t) fftSize), ref ((size_t) fftSize),
              d (window / 2), cm (window / 2), energy ((size_t) window + 1),
              minLag ((int) std::floor (sampleRate / 1500.0)), maxLag (juce::jmin (window / 2 - 1, (int) std::ceil (sampleRate / 50.0)))
        {}

        int size() const noexcept { return window; }

        /** Fills level (dB), midi (0 = unvoiced) and confidence for the frame starting at w. */
        void analyse (const float* w, float& levelDb, float& midi, float& confidence) noexcept
        {
            midi = 0; confidence = 0;
            double e = 0;
            for (int i = 0; i < window; ++i) e += (double) w[i] * w[i];
            levelDb = (float) (10.0 * std::log10 (e / window + 1e-12));
            if (levelDb < -60.0f) return;

            // autocorrelation r(tau) of the first half against the window, by FFT
            for (int i = 0; i < fftSize; ++i) tmp[(size_t) i] = { i < window ? w[i] : 0.0f, 0.0f };
            fft.perform (tmp.data(), spec.data(), false);
            for (int i = 0; i < fftSize; ++i) tmp[(size_t) i] = { i < window / 2 ? w[i] : 0.0f, 0.0f };
            fft.perform (tmp.data(), ref.data(), false);
            for (int i = 0; i < fftSize; ++i) spec[(size_t) i] = spec[(size_t) i] * std::conj (ref[(size_t) i]);
            fft.perform (spec.data(), tmp.data(), true);    // tmp[tau] = sum_j w[j] w[j + tau], j < W/2

            // d(tau) = sum (x_j - x_{j+tau})^2 = E0 + E_tau - 2 r(tau)
            energy[0] = 0;
            for (int i = 0; i < window; ++i) energy[(size_t) i + 1] = energy[(size_t) i] + w[i] * w[i];
            const float e0 = energy[window / 2];
            float running = 0;
            int best = -1;
            float bestVal = 1.0f;
            for (int tau = 1; tau < window / 2; ++tau)
            {
                const float et = energy[(size_t) (tau + window / 2)] - energy[(size_t) tau];
                d[(size_t) tau] = juce::jmax (0.0f, e0 + et - 2.0f * tmp[(size_t) tau].real());
                running += d[(size_t) tau];
                cm[(size_t) tau] = running > 0 ? d[(size_t) tau] * tau / running : 1.0f;
            }
            // first dip under the threshold, then its local minimum
            const float threshold = 0.15f;
            for (int tau = juce::jmax (2, minLag); tau < maxLag; ++tau)
            {
                if (cm[(size_t) tau] < threshold)
                {
                    while (tau + 1 < maxLag && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                    best = tau; bestVal = cm[(size_t) tau];
                    break;
                }
            }
            if (best < 0)
            {
                // no dip under the threshold: take the global minimum, but call it unvoiced if poor
                for (int tau = juce::jmax (2, minLag); tau < maxLag; ++tau)
                    if (cm[(size_t) tau] < bestVal) { bestVal = cm[(size_t) tau]; best = tau; }
                if (best < 0 || bestVal > 0.35f) return;
            }
            // parabolic interpolation on d
            double t = best;
            if (best > 1 && best < window / 2 - 1)
            {
                const double s0 = d[(size_t) best - 1], s1 = d[(size_t) best], s2 = d[(size_t) best + 1];
                const double den = s0 + s2 - 2.0 * s1;
                if (std::abs (den) > 1e-12) t = best + 0.5 * (s0 - s2) / den;
            }
            midi = (float) hzToMidi (fs / t);
            confidence = 1.0f - bestVal;
        }

    private:
        double fs;
        const int window, fftOrder, fftSize;                            // fftSize is twice the window: 4096 at 48 kHz
        juce::dsp::FFT fft;
        std::vector<std::complex<float>> spec, tmp, ref;
        std::vector<float> d, cm, energy;
        int minLag, maxLag;
    };

    /** Mono audio read a stretch at a time, so that a clip of any length can be analysed without being held in memory.
        What lies outside it reads as silence. Read from one thread at a time. */
    struct MonoSource
    {
        juce::int64 length = 0;
        std::function<void (juce::int64 start, int n, float* to)> read;

        static MonoSource of (const float* x, juce::int64 n)
        {
            return { n, [x, n] (juce::int64 start, int count, float* to)
            {
                for (int i = 0; i < count; ++i) { const auto k = start + i; to[i] = k >= 0 && k < n ? x[k] : 0.0f; }
            } };
        }
    };

    /** The pitch of a whole signal. It is read a few seconds at a time and only the pitch of each frame is kept (about
        11 MB an hour at 48 kHz). False if stopped. */
    inline bool trackPitch (const MonoSource& x, double fs, Analysis& a, const KeepGoing& keepGoing = {}, Crew* crew = nullptr)
    {
        const auto n = x.length;
        a = {};
        a.sampleRate = fs;
        a.numSamples = n;
        a.hop = notes::hop * spread (fs);
        a.window = notes::window * spread (fs);
        const int hop = a.hop, window = a.window;
        const int numFrames = (int) juce::jmax ((juce::int64) 0, (n - window) / hop + 1);
        a.frames.resize ((size_t) numFrames);
        const int parts = crew != nullptr ? crew->size() : 1, stretch = 512;       // frames read at a time (2.7 s at 48 kHz)
        std::vector<std::unique_ptr<FramePitch>> trackers;
        for (int p = 0; p < parts; ++p) trackers.push_back (std::make_unique<FramePitch> (fs));
        std::vector<float> audio ((size_t) (stretch - 1) * hop + window);
        for (int from = 0; from < numFrames; from += stretch)
        {
            if (keepGoing && ! keepGoing()) return false;
            const int count = juce::jmin (stretch, numFrames - from);
            x.read ((juce::int64) from * hop, (count - 1) * hop + window, audio.data());
            const std::function<void (int)> part = [&] (int p)
            {
                for (int k = count * p / parts; k < count * (p + 1) / parts; ++k)
                {
                    auto& fr = a.frames[(size_t) (from + k)];
                    const auto* w = audio.data() + (size_t) k * hop;
                    trackers[(size_t) p]->analyse (w, fr.levelDb, fr.midi, fr.confidence);
                    const auto* c = w + window / 2 - hop / 2;
                    double e = 0;
                    for (int i = 0; i < hop; ++i) e += (double) c[i] * c[i];
                    fr.fineDb = (float) (10.0 * std::log10 (e / hop + 1.0e-12));
                    // of a note whose period is longer than that, over one whole period: over less, it goes up and down with each beat of
                    // it (which was taken for the note being played again: a low E came out as fifteen)
                    const int period = fr.midi > 0 ? juce::jmin (window, (int) std::lround (fs / midiToHz (fr.midi))) : 0;
                    if (period > hop)
                    {
                        const auto* q = w + window / 2 - period / 2;
                        e = 0;
                        for (int i = 0; i < period; ++i) e += (double) q[i] * q[i];
                        fr.fineDb = (float) (10.0 * std::log10 (e / period + 1.0e-12));
                    }
                }
            };
            if (crew != nullptr) crew->run (parts, part); else part (0);
        }

        // repair: isolated octave jumps and single-frame dropouts; then a 5-frame median
        auto& fs_ = a.frames;
        for (size_t i = 2; i + 2 < fs_.size(); ++i)
        {
            float nb[4] = { fs_[i - 2].midi, fs_[i - 1].midi, fs_[i + 1].midi, fs_[i + 2].midi };
            std::sort (nb, nb + 4);
            const float ref = 0.5f * (nb[1] + nb[2]);
            if (fs_[i].midi > 0 && ref > 0)
            {
                if (std::abs (fs_[i].midi - ref - 12.0f) < 0.7f) fs_[i].midi -= 12.0f;
                else if (std::abs (fs_[i].midi - ref + 12.0f) < 0.7f) fs_[i].midi += 12.0f;
            }
            if (fs_[i].midi == 0 && fs_[i - 1].midi > 0 && fs_[i + 1].midi > 0 && std::abs (fs_[i - 1].midi - fs_[i + 1].midi) < 1.0f)
                fs_[i].midi = 0.5f * (fs_[i - 1].midi + fs_[i + 1].midi);
        }
        std::vector<float> med (fs_.size());
        for (size_t i = 0; i < fs_.size(); ++i)
        {
            float v[5]; int k = 0;
            for (int j = -2; j <= 2; ++j)
            {
                const auto idx = (int) i + j;
                if (idx >= 0 && idx < (int) fs_.size() && fs_[(size_t) idx].midi > 0) v[k++] = fs_[(size_t) idx].midi;
            }
            if (fs_[i].midi > 0 && k >= 3) { std::sort (v, v + k); med[i] = v[k / 2]; } else med[i] = fs_[i].midi;
        }
        for (size_t i = 0; i < fs_.size(); ++i) fs_[i].midi = med[i];
        return true;
    }

    inline Analysis trackPitch (const float* x, juce::int64 n, double fs)
    {
        Analysis a;
        trackPitch (MonoSource::of (x, n), fs, a);
        return a;
    }

    //==============================================================================
    /** A detected note and the user's edits to it. Times in seconds of the source. */
    struct Note
    {
        int id = 0;                    // its own as long as it is there (0: it has none yet)

        // detected
        double start = 0, end = 0;     // original
        double centre = 60;            // MIDI, median of the note's middle
        int firstFrame = 0, lastFrame = 0;

        // edits
        double pitchOffset = 0;        // semitones
        double driftAmount = 1;        // 1 = as sung, 0 = straight
        double modulationAmount = 1;   // vibrato depth, 1 = as sung
        double formantShift = 0;       // semitones
        double gainDb = 0;
        double newStart = -1, newEnd = -1;   // timing; < 0 = unchanged

        double editedStart() const { return newStart >= 0 ? newStart : start; }
        double editedEnd() const   { return newEnd >= 0 ? newEnd : end; }
        double editedCentre() const { return centre + pitchOffset; }

        bool pitchEdited() const   { return std::abs (pitchOffset) > 1e-6 || std::abs (driftAmount - 1) > 1e-6 || std::abs (modulationAmount - 1) > 1e-6 || std::abs (formantShift) > 1e-6; }
        bool timeEdited() const    { return (newStart >= 0 && std::abs (newStart - start) > 1e-6) || (newEnd >= 0 && std::abs (newEnd - end) > 1e-6); }
        bool edited() const        { return pitchEdited() || timeEdited() || std::abs (gainDb) > 1e-6; }

        void resetEdits() { pitchOffset = 0; driftAmount = modulationAmount = 1; formantShift = 0; gainDb = 0; newStart = newEnd = -1; }
    };

    /** Splits the pitch track into notes.
        A note changes where the pitch moves to another semitone and stays there, judged on a moving median over
        about one vibrato cycle (180 ms): a sung or bowed vibrato of a semitone or more, scoops into a note and slow
        drift stay inside one note, while any note of 90 ms or more still has its own median. A note of the same pitch
        played again is found by its re-attack (the level dips, then rises). */
    inline std::vector<Note> segment (const Analysis& a, const KeepGoing& keepGoing = {})
    {
        std::vector<Note> notes;
        const auto& fr = a.frames;
        const int n = (int) fr.size();
        const double frameSec = a.hop / a.sampleRate;
        const int minFrames = juce::jmax (3, (int) std::round (0.06 / frameSec));
        const int look = juce::jmax (2, (int) std::round (0.04 / frameSec));
        const int half = juce::jmax (2, (int) std::round (0.09 / frameSec));
        const int hold = juce::jmax (2, (int) std::round (0.03 / frameSec));

        auto medianOf = [&] (int from, int to)
        {
            std::vector<float> v;
            for (int i = juce::jmax (0, from); i < juce::jmin (n, to); ++i) if (fr[(size_t) i].midi > 0) v.push_back (fr[(size_t) i].midi);
            if (v.empty()) return 0.0f;
            std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
            return v[v.size() / 2];
        };

        auto emit = [&] (int s, int e, bool joinsPrevious)
        {
            if (e - s < minFrames)
            {
                // too short to be a note of its own: a scoop or a step through on the way, so it joins the note before
                if (joinsPrevious && ! notes.empty() && notes.back().lastFrame == s - 1)
                {
                    notes.back().lastFrame = e - 1;
                    notes.back().end = a.frameTime (e - 1) + 0.5 * frameSec;
                }
                return;
            }
            Note note;
            note.firstFrame = s; note.lastFrame = e - 1;
            note.start = juce::jmax (0.0, a.frameTime (s) - 0.5 * frameSec);
            note.end = a.frameTime (e - 1) + 0.5 * frameSec;
            const int len = e - s;
            note.centre = medianOf (s + len / 5, e - len / 5);
            notes.push_back (note);
        };

        int i = 0;
        while (i < n)
        {
            if (keepGoing && ! keepGoing()) return notes;          // stopped: the caller asks again and drops what there is
            while (i < n && fr[(size_t) i].midi <= 0) ++i;
            if (i >= n) break;
            int runStart = i;
            int gap = 0, lastVoiced = i;
            int j = i;
            for (; j < n; ++j)
            {
                if (fr[(size_t) j].midi <= 0) { if (++gap > 2) break; }
                else { gap = 0; lastVoiced = j; }
            }
            const int runEnd = lastVoiced + 1;   // exclusive: a run is at least its one voiced frame
            if (runEnd - runStart < minFrames) { i = j; continue; }

            // the slow pitch: a moving median inside this run
            std::vector<float> slow ((size_t) (runEnd - runStart), 0.0f);
            for (int k = runStart; k < runEnd; ++k)
            {
                if (keepGoing && (k & 4095) == 0 && ! keepGoing()) return notes;
                slow[(size_t) (k - runStart)] = medianOf (juce::jmax (runStart, k - half), juce::jmin (runEnd, k + half + 1));
            }
            auto slowAt = [&] (int k) { return slow[(size_t) (k - runStart)]; };

            int segStart = runStart;
            float state = std::round (slowAt (juce::jmin (runEnd - 1, runStart + minFrames / 2)));
            int streak = 0, streakStart = -1;
            bool joinNext = false;
            for (int k = runStart + 1; k < runEnd; ++k)
            {
                const float sp = slowAt (k);
                const bool away = sp > 0 && std::abs (sp - state) > 0.6f && std::round (sp) != state;
                if (away) { if (streak++ == 0) streakStart = k; }
                else streak = 0;

                float lvMin = fr[(size_t) juce::jmax (runStart, k - look)].levelDb;
                for (int q = juce::jmax (runStart, k - look); q < k; ++q) lvMin = juce::jmin (lvMin, fr[(size_t) q].levelDb);
                const float lvNow = fr[(size_t) k].levelDb;
                // a re-attack: the level jumps (a plucked or struck note over the last one's decay), or it dips 8 dB
                // below the note on both sides for a moment (a bow change, a consonant, a note sung again)
                bool dip = false;
                if (k + 1 < runEnd && k - segStart >= minFrames && runEnd - k >= minFrames)
                {
                    const float here = fr[(size_t) k].fineDb;
                    if (here <= fr[(size_t) k - 1].fineDb && here < fr[(size_t) k + 1].fineDb)
                    {
                        float before = -200.0f, after = -200.0f;
                        for (int q = juce::jmax (runStart, k - 2 * look); q < k; ++q) before = juce::jmax (before, fr[(size_t) q].fineDb);
                        for (int q = k + 1; q <= juce::jmin (runEnd - 1, k + 2 * look); ++q) after = juce::jmax (after, fr[(size_t) q].fineDb);
                        dip = before - here >= 8.0f && after - here >= 8.0f;
                    }
                }
                const bool reattack = k - segStart >= minFrames && (dip || (lvNow - lvMin > 9.0f && fr[(size_t) k - 1].levelDb < lvNow - 3.0f));

                if (streak >= hold)
                {
                    // the note changed where the slow pitch passed halfway between the old note and the new
                    const float target = std::round (slowAt (k));
                    int cut = streakStart;
                    while (cut > segStart + 1 && std::abs (slowAt (cut - 1) - target) < std::abs (slowAt (cut - 1) - state)) --cut;
                    if (! joinNext && cut - segStart < minFrames)
                    {
                        // just after an attack, too short for a note: a scoop or fall into this note, so it is the note's start
                        state = target;
                        streak = 0;
                        continue;
                    }
                    emit (segStart, cut, joinNext);
                    joinNext = true;
                    segStart = cut;
                    state = target;
                    streak = 0;
                }
                else if (reattack)
                {
                    emit (segStart, k, joinNext);
                    joinNext = false;            // a played note: a short one before it stays its own
                    segStart = k;
                    state = std::round (slowAt (juce::jmin (runEnd - 1, k + minFrames / 2)));
                    streak = 0;
                }
            }
            emit (segStart, runEnd, joinNext);
            i = j;
        }
        return notes;
    }

    //==============================================================================
    /** Slow (drift) and fast (modulation) parts of a note's pitch, per frame, relative to centre. */
    /** How long one turn of a line's vibrato takes, in steps, between `least` and `most`; 0 when it has none to speak of. */
    inline double turnOf (const std::vector<double>& line, double least, double most)
    {
        const int n = (int) line.size();
        if (n < 2 * (int) least) return 0;
        // without its slow part: less the average over the longest turn there could be
        std::vector<double> x ((size_t) n), sum ((size_t) n + 1, 0.0);
        for (int i = 0; i < n; ++i) sum[(size_t) i + 1] = sum[(size_t) i] + line[(size_t) i];
        const int half = (int) most / 2;
        double all = 0;
        for (int i = 0; i < n; ++i)
        {
            const int h = juce::jmin (half, i, n - 1 - i), l = h < half / 2 ? juce::jmax (0, i - half) : i - h, r = h < half / 2 ? juce::jmin (n - 1, i + half) : i + h;
            x[(size_t) i] = line[(size_t) i] - (sum[(size_t) r + 1] - sum[(size_t) l]) / (r - l + 1);
            all += x[(size_t) i] * x[(size_t) i];
        }
        if (all / n < 1.0e-4) return 0;                       // (under a cent: nothing to find)
        auto like = [&] (int lag)
        {
            double u = 0, v = 0, w = 0;
            for (int i = 0; i + lag < n; ++i) { u += x[(size_t) i] * x[(size_t) (i + lag)]; v += x[(size_t) i] * x[(size_t) i]; w += x[(size_t) (i + lag)] * x[(size_t) (i + lag)]; }
            return v > 0 && w > 0 ? u / std::sqrt (v * w) : 0.0;
        };
        const int from = juce::jmax (2, (int) least), to = juce::jmin (n * 2 / 3, (int) std::ceil (most));
        double best = 0.35; int at = 0;
        for (int lag = from; lag <= to; ++lag) if (const double v = like (lag); v > best && v >= like (lag - 1) && v >= like (lag + 1)) { best = v; at = lag; }
        if (at == 0) return 0;
        const double l = like (at - 1), m = like (at), r = like (at + 1), bend = l + r - 2.0 * m;
        return at + (std::abs (bend) > 1.0e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (l - r) / bend) : 0.0);
    }

    /** The slow line under a note's pitch: averaged over whole turns of its vibrato, which leaves none of it (over a fixed 120 ms, four
        tenths of a vibrato were taken for drift: "without vibrato" had half of it left). Near the ends, where there is less than a turn
        to average over, a line and a wave of that turn are fitted together. */
    inline std::vector<double> slowLine (const std::vector<double>& p, double stepsASecond)
    {
        const int n = (int) p.size();
        if (n < 3) return p;
        const double turn = turnOf (p, stepsASecond / 9.0, stepsASecond / 3.4), wide = turn > 0 ? turn : 0.16 * stepsASecond;
        // the average over `wide` steps about each place, twice, the ends of the window counted in part
        auto over = [n, wide] (const std::vector<double>& x, int first, int last)
        {
            std::vector<double> sum ((size_t) n + 1, 0.0), y = x;
            for (int i = 0; i < n; ++i) sum[(size_t) i + 1] = sum[(size_t) i] + x[(size_t) i];
            const double half = 0.5 * wide - 0.5;
            const int whole = (int) std::floor (half);
            const double part = half - whole;
            for (int i = first; i <= last; ++i)
                y[(size_t) i] = (sum[(size_t) (i + whole + 1)] - sum[(size_t) (i - whole)] + part * (x[(size_t) (i - whole - 1)] + x[(size_t) (i + whole + 1)])) / (2 * whole + 1 + 2.0 * part);
            return y;
        };
        const int reach = (int) std::floor (0.5 * wide - 0.5) + 1;
        if (n < 2 * reach + 3)
        {
            // too short for one turn: its straight line
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (int i = 0; i < n; ++i) { sx += i; sy += p[(size_t) i]; sxx += (double) i * i; sxy += i * p[(size_t) i]; }
            const double slope = (n * sxy - sx * sy) / juce::jmax (1.0e-9, n * sxx - sx * sx), base = (sy - slope * sx) / n;
            std::vector<double> y ((size_t) n);
            for (int i = 0; i < n; ++i) y[(size_t) i] = base + slope * i;
            return y;
        }
        auto y = over (p, reach, n - 1 - reach);
        // the ends: 1, i, cos, sin fitted to a turn and a half (without a vibrato: 1 and i)
        const int span = juce::jmin (n, (int) std::ceil (1.5 * wide));
        const int terms = turn > 0 ? 4 : 2;
        for (bool end : { false, true })
        {
            const int from = end ? n - span : 0;
            double m[4][5] {};
            const double w = turn > 0 ? juce::MathConstants<double>::twoPi / turn : 0.0;
            auto base = [&] (int i, int k) { const double u = i - from - 0.5 * (span - 1); return k == 0 ? 1.0 : k == 1 ? u / span : k == 2 ? std::cos (w * u) : std::sin (w * u); };
            for (int i = from; i < from + span; ++i)
                for (int r = 0; r < terms; ++r) { for (int c = 0; c < terms; ++c) m[r][c] += base (i, r) * base (i, c); m[r][4] += base (i, r) * p[(size_t) i]; }
            for (int c = 0; c < terms; ++c)
            {
                int best = c;
                for (int r = c + 1; r < terms; ++r) if (std::abs (m[r][c]) > std::abs (m[best][c])) best = r;
                std::swap (m[c], m[best]);
                if (std::abs (m[c][c]) < 1.0e-12) continue;
                for (int r = 0; r < terms; ++r) if (r != c) { const double f = m[r][c] / m[c][c]; for (int k = c; k < 5; ++k) m[r][k] -= f * m[c][k]; }
            }
            const double b0 = m[0][4] / m[0][0], b1 = m[1][4] / m[1][1];
            const int edge = end ? n - 1 - reach : reach;                                        // the last place that has its average: from there on, what the fit adds to it
            const double at = b0 + b1 * base (edge, 1), off = y[(size_t) edge] - at;
            for (int i = end ? edge + 1 : 0; i < (end ? n : edge); ++i) y[(size_t) i] = b0 + b1 * base (i, 1) + off;
        }
        return y;
    }

    inline void decompose (const Analysis& a, const Note& note, std::vector<float>& drift, std::vector<float>& modulation)
    {
        if (a.fine)
        {
            // the pitch without its holes, then its slow line
            const int s = juce::jmax (0, note.firstFrame), n = juce::jmax (0, juce::jmin ((int) a.frames.size() - 1, note.lastFrame) - s + 1), all = juce::jmax (0, note.lastFrame - note.firstFrame + 1);
            std::vector<double> p ((size_t) n);
            int last = -1;
            for (int i = 0; i < n; ++i)
                if (const float m = a.frames[(size_t) (s + i)].midi; m > 0)
                {
                    p[(size_t) i] = m;
                    for (int k = last + 1; k < i; ++k) p[(size_t) k] = last < 0 ? m : p[(size_t) last] + (m - p[(size_t) last]) * (k - last) / (double) (i - last);
                    last = i;
                }
            for (int k = last + 1; k < n; ++k) p[(size_t) k] = last < 0 ? note.centre : p[(size_t) last];
            const auto slow = slowLine (p, a.sampleRate / a.hop);
            drift.assign ((size_t) all, 0.0f);
            modulation.assign ((size_t) all, 0.0f);
            for (int i = 0; i < n; ++i) { drift[(size_t) i] = (float) (slow[(size_t) i] - note.centre); modulation[(size_t) i] = (float) (p[(size_t) i] - slow[(size_t) i]); }
            return;
        }
        const int s = note.firstFrame, e = note.lastFrame + 1, len = juce::jmax (0, e - s);
        drift.assign ((size_t) len, 0.0f);
        modulation.assign ((size_t) len, 0.0f);
        const int half = juce::jmax (1, (int) std::round (0.06 * a.sampleRate / a.hop));   // ~120 ms moving average: < 4 Hz
        for (int i = 0; i < len; ++i)
        {
            double sum = 0; int cnt = 0;
            for (int j = i - half; j <= i + half; ++j)
                if (j >= 0 && j < len && a.frames[(size_t) (s + j)].midi > 0) { sum += a.frames[(size_t) (s + j)].midi; ++cnt; }
            const double slow = cnt > 0 ? sum / cnt : note.centre;
            const double m = a.frames[(size_t) (s + i)].midi > 0 ? a.frames[(size_t) (s + i)].midi : slow;
            drift[(size_t) i] = (float) (slow - note.centre);
            modulation[(size_t) i] = (float) (m - slow);
        }
    }

    //==============================================================================
    // Scales

    struct Scale
    {
        int root = 0;           // 0 = C
        int type = 0;           // index into types()
        static const juce::StringArray& types()
        {
            static const juce::StringArray t { "Chromatic", "Major", "Natural minor", "Harmonic minor", "Melodic minor", "Dorian", "Phrygian",
                                               "Lydian", "Mixolydian", "Locrian", "Major pentatonic", "Minor pentatonic", "Blues", "Whole tone" };
            return t;
        }
        std::vector<int> steps() const
        {
            static const std::vector<std::vector<int>> s {
                { 0,1,2,3,4,5,6,7,8,9,10,11 }, { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 }, { 0,2,3,5,7,8,11 }, { 0,2,3,5,7,9,11 },
                { 0,2,3,5,7,9,10 }, { 0,1,3,5,7,8,10 }, { 0,2,4,6,7,9,11 }, { 0,2,4,5,7,9,10 }, { 0,1,3,5,6,8,10 },
                { 0,2,4,7,9 }, { 0,3,5,7,10 }, { 0,3,5,6,7,10 }, { 0,2,4,6,8,10 } };
            return s[(size_t) juce::jlimit (0, (int) s.size() - 1, type)];
        }
        /** Nearest pitch (MIDI, integer) of the scale. */
        double snap (double midi) const
        {
            double best = std::round (midi), bestDist = 1e9;
            for (int octave = -1; octave <= 1; ++octave)
                for (int st : steps())
                {
                    const double cand = std::floor ((midi - root) / 12.0 + octave) * 12.0 + root + st;
                    if (std::abs (cand - midi) < bestDist) { bestDist = std::abs (cand - midi); best = cand; }
                }
            return best;
        }
    };

    /** Correct pitch: move each note's centre toward the nearest scale pitch (amount 0-1) and
        straighten its drift (driftAmount = 1 - straighten). Modulation (vibrato) is kept. With the analysis given, a note this
        would not change (within half a cent of its pitch, and drifting by less than 2 cents) is left as it is: what is not edited
        is played bit for bit, and takes no time to make. */
    inline void correctPitch (std::vector<Note>& notes, const Scale& scale, double centreAmount, double straighten, const std::vector<int>& which = {},
                              const Analysis* a = nullptr)
    {
        std::vector<float> drift, modulation;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            if (! which.empty() && std::find (which.begin(), which.end(), (int) i) == which.end()) continue;
            auto& n = notes[i];
            const double target = scale.snap (n.centre + n.pitchOffset);
            if (a != nullptr && ! n.edited() && std::abs (target - n.centre) * centreAmount < 0.005)
            {
                decompose (*a, n, drift, modulation);
                float most = 0.0f;
                for (auto v : drift) most = juce::jmax (most, std::abs (v));
                if (most * std::abs (straighten) < 0.02) continue;
            }
            n.pitchOffset += (target - (n.centre + n.pitchOffset)) * centreAmount;
            n.driftAmount = juce::jlimit (0.0, 2.0, 1.0 - straighten);
        }
    }

    /** Quantise note starts toward a grid (seconds), keeping each note's length. */
    inline void quantiseTime (std::vector<Note>& notes, double gridSeconds, double gridOffset, double amount, const std::vector<int>& which = {})
    {
        if (gridSeconds <= 0) return;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            if (! which.empty() && std::find (which.begin(), which.end(), (int) i) == which.end()) continue;
            auto& n = notes[i];
            const double s = n.editedStart(), len = n.editedEnd() - s;
            const double q = std::round ((s - gridOffset) / gridSeconds) * gridSeconds + gridOffset;
            n.newStart = s + (q - s) * amount;
            n.newEnd = n.newStart + len;
        }
    }

    /** Splits note i at time t (both halves keep the edits). */
    inline bool splitNote (std::vector<Note>& notes, const Analysis& a, size_t i, double t)
    {
        if (i >= notes.size()) return false;
        auto n = notes[i];
        if (t <= n.start + 0.03 || t >= n.end - 0.03) return false;
        Note left = n, right = n;
        const int f = a.frameAt (t);
        left.end = t; left.lastFrame = juce::jmax (left.firstFrame, f - 1);
        right.start = t; right.firstFrame = juce::jmin (right.lastFrame, f);
        // in a note that was moved, the place it is split at has moved with it
        const double moved = n.timeEdited() ? n.editedStart() + (t - n.start) * (n.editedEnd() - n.editedStart()) / (n.end - n.start) : -1.0;
        left.newStart = n.newStart; left.newEnd = moved; right.newStart = moved; right.newEnd = n.newEnd;
        auto centreOf = [&] (const Note& x)
        {
            std::vector<float> v;
            for (int k = x.firstFrame; k <= x.lastFrame; ++k) if (a.frames[(size_t) k].midi > 0) v.push_back (a.frames[(size_t) k].midi);
            if (v.empty()) return x.centre;
            std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
            return (double) v[v.size() / 2];
        };
        left.centre = centreOf (left); right.centre = centreOf (right);
        notes[i] = left;
        notes.insert (notes.begin() + (long) i + 1, right);
        return true;
    }

    /** Merges note i with the next one. */
    inline bool mergeWithNext (std::vector<Note>& notes, const Analysis& a, size_t i)
    {
        if (i + 1 >= notes.size()) return false;
        auto n = notes[i];
        const auto& m = notes[i + 1];
        n.end = m.end; n.lastFrame = m.lastFrame; n.newEnd = m.newEnd;
        std::vector<float> v;
        for (int k = n.firstFrame; k <= n.lastFrame; ++k) if (a.frames[(size_t) k].midi > 0) v.push_back (a.frames[(size_t) k].midi);
        if (! v.empty()) { std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); n.centre = v[v.size() / 2]; }
        notes[i] = n;
        notes.erase (notes.begin() + (long) i + 1);
        return true;
    }

    /** A selection is places in the list: they follow their notes when note `at` is split (both halves are selected if it was)
        or merged with the next one (selected if either was). */
    inline void followSplit (std::set<int>& selection, int at)
    {
        std::set<int> s;
        for (int i : selection) { s.insert (i > at ? i + 1 : i); if (i == at) s.insert (i + 1); }
        selection = std::move (s);
    }

    inline void followMerge (std::set<int>& selection, int at)
    {
        std::set<int> s;
        for (int i : selection) s.insert (i > at ? i - 1 : i);
        selection = std::move (s);
    }

    //==============================================================================
    // Rendering

    /** Edited pitch minus original pitch (semitones) at frame f, and the formant shift. */
    struct PitchPlan
    {
        std::vector<float> shift, formant;    // per frame
    };

    inline PitchPlan planPitch (const Analysis& a, const std::vector<Note>& notes)
    {
        PitchPlan p;
        const size_t n = a.frames.size();
        p.shift.assign (n, 0.0f);
        p.formant.assign (n, 0.0f);
        std::vector<char> owned (n, 0);
        std::vector<float> drift, mod;
        for (auto& note : notes)
        {
            if (! note.pitchEdited()) continue;
            decompose (a, note, drift, mod);
            for (int f = note.firstFrame; f <= note.lastFrame; ++f)
            {
                const auto k = (size_t) (f - note.firstFrame);
                // edited = centre + offset + driftAmount * drift + modAmount * mod; original = centre + drift + mod
                p.shift[(size_t) f] = (float) (note.pitchOffset + (note.driftAmount - 1.0) * drift[k] + (note.modulationAmount - 1.0) * mod[k]);
                p.formant[(size_t) f] = (float) note.formantShift;
                owned[(size_t) f] = 1;
            }
        }
        // glide between edited and unedited neighbours over ~25 ms instead of jumping
        const int ramp = juce::jmax (1, (int) std::round (0.025 * a.sampleRate / a.hop));
        std::vector<float> s = p.shift;
        for (size_t f = 0; f < n; ++f)
            if (! owned[f])
            {
                float best = 0; int dist = ramp + 1;
                for (int d = 1; d <= ramp; ++d)
                {
                    if (f >= (size_t) d && owned[f - (size_t) d] && d < dist) { dist = d; best = p.shift[f - (size_t) d]; }
                    if (f + (size_t) d < n && owned[f + (size_t) d] && d < dist) { dist = d; best = p.shift[f + (size_t) d]; }
                }
                if (dist <= ramp) s[f] = best * (1.0f - (float) dist / (float) (ramp + 1));
            }
        p.shift = s;
        return p;
    }

    /** Piecewise-linear time map (original source time -> edited time) from the notes' timing edits. */
    struct TimeMap
    {
        std::vector<std::pair<double, double>> anchors;   // sorted by original time
        std::vector<double> reach;                        // the furthest first of anchors 0 to i (prepare): long clips have thousands
        void prepare()
        {
            reach.clear();
            for (auto& [x, y] : anchors) reach.push_back (reach.size() < 2 ? x : juce::jmax (reach.back(), x));
        }
        double map (double t) const
        {
            if (anchors.empty()) return t;
            if (t <= anchors.front().first) return t + (anchors.front().second - anchors.front().first);
            size_t first = 1;
            if (reach.size() == anchors.size()) first = (size_t) (std::lower_bound (reach.begin() + 1, reach.end(), t) - reach.begin());
            for (size_t i = first; i < anchors.size(); ++i)
                if (t <= anchors[i].first)
                {
                    const auto [a0, b0] = anchors[i - 1];
                    const auto [a1, b1] = anchors[i];
                    return a1 > a0 ? b0 + (t - a0) * (b1 - b0) / (a1 - a0) : b1;
                }
            return t + (anchors.back().second - anchors.back().first);
        }
        double slope (double t) const { return (map (t + 0.001) - map (t - 0.001)) / 0.002; }
        TimeMap inverted() const
        {
            TimeMap inv;
            for (auto [x, y] : anchors) inv.anchors.push_back ({ y, x });
            inv.prepare();
            return inv;
        }
        double inverse (double u) const { return inverted().map (u); }
    };

    /** Where each note really sounds, from what was asked of it: the one answer, for the view and for the render.
        Notes keep their order. An edge that was not moved stays where it is, and a moved one stops short of it (a note moved as a
        whole stops at its full length). Two notes that touch share an edge: when one of them is moved the other's side of it comes
        along, and the other is that much longer or shorter. The last note stops at the end of the audio, when `total` (seconds)
        says where that is. (The render had limits of its own, which the view did not show: a note dragged across its neighbour was
        drawn there and heard elsewhere, and of two neighbours that both moved one was not moved at all.) */
    inline std::vector<std::pair<double, double>> placed (const std::vector<Note>& notes, double total = 0)
    {
        constexpr double touching = 0.005, shortest = 0.02, apart = 0.002, same = 1.0e-6;
        const size_t n = notes.size();
        std::vector<std::pair<double, double>> out;
        out.reserve (n);
        const auto startMoved = [] (const Note& x) { return x.newStart >= 0 && std::abs (x.newStart - x.start) > same; };
        const auto endMoved = [] (const Note& x) { return x.newEnd >= 0 && std::abs (x.newEnd - x.end) > same; };
        bool any = false;
        for (auto& x : notes) { out.push_back ({ x.start, x.end }); any = any || startMoved (x) || endMoved (x); }
        if (! any) return out;

        // the edges in order: where each was and is asked to be, how far it stays from the one before, and whether it moves at all
        struct Edge { double was, want, gap; bool fixed; };
        std::vector<Edge> edges;
        std::vector<std::pair<size_t, size_t>> of (n);
        for (size_t i = 0; i < n; ++i)
        {
            const auto& x = notes[i];
            if (i > 0 && x.start - notes[i - 1].end < touching)
            {
                auto& e = edges.back();
                if (startMoved (x)) { e.want = e.was + (x.newStart - x.start); e.fixed = false; }
            }
            else edges.push_back ({ x.start, startMoved (x) ? x.newStart : x.start, juce::jmin (apart, i > 0 ? x.start - notes[i - 1].end : x.start), ! startMoved (x) });
            of[i].first = edges.size() - 1;
            const double own = i > 0 && of[i].first == of[i - 1].second ? x.start - notes[i - 1].end : 0.0;       // (after the edge it shares, by a hair)
            edges.push_back ({ x.end, endMoved (x) ? x.newEnd : x.end, own + juce::jmin (shortest, x.end - x.start), ! endMoved (x) });
            of[i].second = edges.size() - 1;
        }
        const auto m = edges.size();
        std::vector<double> low (m), high (m), at (m);
        for (size_t k = 0; k < m; ++k) low[k] = juce::jmax ((k > 0 ? low[k - 1] : 0.0) + edges[k].gap, edges[k].fixed ? edges[k].was : 0.0);
        for (size_t k = m; k-- > 0;)
        {
            high[k] = k + 1 < m ? high[k + 1] - edges[k + 1].gap : total > 0 ? juce::jmax (total, edges[k].was) : 1.0e12;
            if (edges[k].fixed) high[k] = juce::jmin (high[k], edges[k].was);
        }
        // a note moved as a whole keeps its length up to where it can go no further
        for (size_t i = 0; i < n; ++i)
        {
            auto& s = edges[of[i].first];
            auto& e = edges[of[i].second];
            const double by = s.want - s.was;
            if (s.fixed || e.fixed || std::abs ((e.want - e.was) - by) > same) continue;
            const double goes = juce::jlimit (juce::jmin (0.0, low[of[i].first] - s.was), juce::jmax (0.0, high[of[i].second] - e.was), by);
            s.want = s.was + goes;
            e.want = e.was + goes;
        }
        for (size_t k = 0; k < m; ++k)
            at[k] = juce::jlimit (juce::jmin (low[k], high[k]), high[k], juce::jmax (edges[k].want, (k > 0 ? at[k - 1] : 0.0) + edges[k].gap));
        for (size_t i = 0; i < n; ++i)
        {
            const auto& s = edges[of[i].first];
            const auto& e = edges[of[i].second];
            const double sm = at[of[i].first] - s.was, em = at[of[i].second] - e.was;
            if (std::abs (sm) > same) out[i].first = notes[i].start + sm;           // (one nobody moved is where it was, to the bit)
            if (std::abs (em) > same) out[i].second = notes[i].end + em;
        }
        return out;
    }

    /** Whether a note is somewhere else than it was, or longer or shorter: it may be by its neighbour's move alone. */
    inline bool isMoved (const Note& n, const std::pair<double, double>& to) { return to.first != n.start || to.second != n.end; }

    inline TimeMap planTime (const std::vector<Note>& notes, double total = 0)
    {
        TimeMap m;
        const auto to = placed (notes, total);
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            if (! isMoved (n, to[i])) continue;
            // the gap before the note, and the one after it, take up the move: they are pinned at the neighbours, or 50 ms away
            if (i == 0) m.anchors.push_back ({ juce::jmax (0.0, juce::jmin (n.start, to[i].first) - 0.05), juce::jmax (0.0, juce::jmin (n.start, to[i].first) - 0.05) });
            else if (! isMoved (notes[i - 1], to[i - 1])) m.anchors.push_back ({ notes[i - 1].end, notes[i - 1].end });
            m.anchors.push_back ({ n.start, to[i].first });
            // a note made longer or shorter begins as it did: only what follows its attack is stretched
            constexpr double attack = 0.04;
            const double was = n.end - n.start, is = to[i].second - to[i].first;
            if (std::abs (is - was) > 1.0e-6 && was > 3.0 * attack && is > 3.0 * attack) m.anchors.push_back ({ n.start + attack, to[i].first + attack });
            m.anchors.push_back ({ n.end, to[i].second });
            if (i + 1 == notes.size()) m.anchors.push_back ({ juce::jmax (n.end, to[i].second) + 0.05, juce::jmax (n.end, to[i].second) + 0.05 });
            else if (! isMoved (notes[i + 1], to[i + 1])) m.anchors.push_back ({ notes[i + 1].start, notes[i + 1].start });
        }
        std::sort (m.anchors.begin(), m.anchors.end());
        m.anchors.erase (std::unique (m.anchors.begin(), m.anchors.end(), [] (auto& x, auto& y) { return std::abs (x.first - y.first) < 1e-9; }), m.anchors.end());
        m.prepare();
        return m;
    }

    /** A stretch of the clip with its notes in their new places (`to` is as long as it, and starts at sample `s0` of the clip).
        What keeps its length is moved as it is, sample for sample: a note put somewhere else is the note that was sung. Only what
        gets longer or shorter is stretched: the gaps the moves leave, and notes whose length was changed. (All of it went through
        the stretcher, whose view is 85 ms wide: attacks were smeared, and heard up to 40 ms early.) False when stopped or when the
        disk is full. */
    inline bool moveNotes (const DiskAudio& source, juce::int64 s0, const std::vector<Note>& notes, const TimeMap& time, DiskAudio& to, const KeepGoing& keepGoing)
    {
        using juce::int64;
        const double fs = source.getRate();
        const int nch = source.getNumChannels(), fade = juce::jmax (1, (int) (0.010 * fs)), context = 3 * fade;
        constexpr int piece = 16384;
        const int64 len = to.getNumSamples();

        // the pieces between the places that are pinned: what each was, and where it goes
        struct Piece { int64 x0, x1, y0, y1; bool whole, note; };                    // whole: moved as it is. note: sounds to both its ends
        std::vector<Piece> pieces;
        {
            std::vector<std::pair<int64, int64>> pins { { 0, 0 } };
            for (auto& [x, y] : time.anchors)
            {
                const auto a = (int64) std::llround (x * fs) - s0, b = juce::jlimit (pins.back().second, len, (int64) std::llround (y * fs) - s0);
                if (a > pins.back().first && a < len) pins.push_back ({ a, b });
                else if (a == pins.back().first && a > 0) pins.back().second = b;
            }
            pins.push_back ({ len, len });
            size_t n = 0;
            for (size_t i = 0; i + 1 < pins.size(); ++i)
            {
                Piece p { pins[i].first, pins[i + 1].first, pins[i].second, pins[i + 1].second, false, false };
                const double mid = (double) (s0 + (p.x0 + p.x1) / 2) / fs;
                while (n < notes.size() && notes[n].end < mid) ++n;
                p.note = n < notes.size() && notes[n].start <= mid;
                p.whole = std::abs ((p.x1 - p.x0) - (p.y1 - p.y0)) <= 1;
                if (p.whole && ! pieces.empty() && pieces.back().whole && std::abs ((p.y0 - p.x0) - (pieces.back().y0 - pieces.back().x0)) <= 1)
                { pieces.back().x1 = p.x1; pieces.back().y1 = p.y1; pieces.back().note = pieces.back().note || p.note; }
                else pieces.push_back (p);
            }
        }

        // puts sound in its place; outside [a, z) it comes in and goes out over what is there already
        juce::AudioBuffer<float> there (nch, piece);
        auto lay = [&] (int64 at, const float* const* x, int n, int64 a, int64 z, int in, int away) -> bool
        {
            const auto first = juce::jmax ((int64) 0, at, a - in), last = juce::jmin (len, at + n, z + away);
            for (auto y = first; y < last; y += piece)
            {
                const int count = (int) juce::jmin ((int64) piece, last - y);
                if ((y < a || y + count > z) && ! to.read (y, count, there)) return false;
                for (int c = 0; c < nch; ++c)
                {
                    auto* o = there.getWritePointer (c);
                    const float* s = x[c] + (y - at);
                    for (int i = 0; i < count; ++i)
                    {
                        const auto k = y + i;
                        if (k >= a && k < z) { o[i] = s[i]; continue; }
                        const double g = k < a ? (double) (k - (a - in) + 1) / (in + 1) : 1.0 - (double) (k - z + 1) / (away + 1);
                        o[i] = (float) (o[i] + (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * g)) * (s[i] - o[i]));
                    }
                }
                if (! to.write (y, there, 0, count)) return false;
            }
            return true;
        };
        auto stopped = [&keepGoing] { return keepGoing && ! keepGoing(); };

        // the sound of samples [x0, x1) of the stretch made to last `many`, with `more` on both sides as it was; handed on from -more on
        auto stretch = [&] (int64 x0, int64 x1, int64 many, int more, const std::function<bool (int64, const float* const*, int)>& put) -> bool
        {
            using RB = RubberBand::RubberBandStretcher;
            const auto in = x1 - x0 + 2 * more, all = many + 2 * more;
            RB rb ((size_t) fs, (size_t) nch, RB::OptionEngineFiner | RB::OptionFormantPreserved | RB::OptionChannelsTogether);
            rb.setExpectedInputDuration ((size_t) in);
            rb.setTimeRatio ((double) all / (double) in);
            if (more > 0) rb.setKeyFrameMap ({ { (size_t) more, (size_t) more }, { (size_t) (in - more), (size_t) (all - more) } });
            Glide glide (source);
            const auto from = s0 + x0 - more;
            for (int64 at = 0; at < in; at += piece)
            {
                const int n = (int) juce::jmin ((int64) piece, in - at);
                const auto* const* p = glide.at (from + at, n);
                if (p == nullptr) return false;
                rb.study (p, (size_t) n, at + n >= in);
            }
            juce::AudioBuffer<float> got (nch, piece);
            std::vector<float*> w ((size_t) nch);
            int64 pos = 0;
            bool good = true;
            auto drain = [&]
            {
                for (int av = (int) rb.available(); av > 0; av = (int) rb.available())
                {
                    const int k = juce::jmin (av, piece);
                    for (int c = 0; c < nch; ++c) w[(size_t) c] = got.getWritePointer (c);
                    rb.retrieve (w.data(), (size_t) k);
                    if (const int keep = (int) juce::jmin ((int64) k, all - pos); keep > 0) good = good && put (pos - more, w.data(), keep);
                    pos += k;
                }
            };
            for (int64 fed = 0; fed < in;)
            {
                const int want = (int) juce::jlimit ((int64) 1, in - fed, (int64) std::max ((size_t) 256, rb.getSamplesRequired()));
                const auto* const* p = glide.at (from + fed, want);
                if (p == nullptr || ! good || stopped()) return false;
                fed += want;
                rb.process (p, (size_t) want, fed >= in);
                drain();
            }
            for (int guard = 0; guard < 1000 && rb.available() >= 0; ++guard) { drain(); if (rb.available() == 0) juce::Thread::sleep (0); }
            return good;
        };

        // how far a note reaches into a gap beside it: its breath before and after, 20 ms of it as it was and then a fade, both within
        // half of the gap
        auto into = [&] (const Piece& gap) -> std::pair<int, int>
        {
            const int room = (int) juce::jmin ((int64) context, juce::jmin (gap.x1 - gap.x0, gap.y1 - gap.y0) / 2), same = juce::jmin (2 * fade, 2 * room / 3);
            return { same, juce::jmin (fade, room - same) };
        };

        // first the gaps, then the notes that changed their length, then what is as it was
        for (int round = 0; round < 3; ++round)
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                const auto& p = pieces[i];
                if ((p.whole ? 2 : p.note ? 1 : 0) != round || p.y1 <= p.y0) continue;
                if (stopped()) return false;
                const auto was = p.x1 - p.x0, is = p.y1 - p.y0;
                if (round == 0)
                {
                    if (juce::jmin (was, is) >= 4 * fade)
                    {
                        // (without what the notes keep of it, and cut off there: with a note in view, the stretcher lets it be heard in the
                        // gap already)
                        const int l = i > 0 ? into (p).first : 0, r = i + 1 < pieces.size() ? into (p).first : 0;
                        if (! stretch (p.x0 + l, p.x1 - r, is - l - r, 0, [&] (int64 at, const float* const* x, int n) { return lay (p.y0 + l + at, x, n, p.y0 + l, p.y1 - r, 0, 0); })) return false;
                    }
                    else
                    {
                        // too short to stretch, or to be stretched to: the note before dies away in it, the one after comes in
                        Glide glide (source);
                        const int part = (int) juce::jmin (was, (int64) fade);
                        for (bool end : { false, true })
                            if (const int n = (int) juce::jmin ((int64) part, is); n > 0)
                            {
                                const auto* const* x = glide.at (s0 + (end ? p.x1 - n : p.x0), n);
                                if (x == nullptr) return false;
                                const auto at = end ? p.y1 - n : p.y0;
                                if (! (end ? lay (at, x, n, p.y1, p.y1, n, 0) : lay (at, x, n, p.y0, p.y0, 0, n))) return false;
                            }
                    }
                    continue;
                }
                auto reach = [&] (bool before) -> std::pair<int, int>
                {
                    if (before ? i == 0 : i + 1 == pieces.size()) return { 0, 0 };
                    const auto& o = pieces[before ? i - 1 : i + 1];
                    return o.note ? std::pair<int, int> { 0, fade } : into (o);
                };
                const auto [ownIn, in] = reach (true);
                const auto [ownAway, away] = reach (false);
                const auto a = p.y0 - ownIn, z = p.y1 + ownAway;
                if (round == 1)
                {
                    if (! stretch (p.x0, p.x1, is, context, [&] (int64 at, const float* const* x, int n) { return lay (p.y0 + at, x, n, a, z, in, away); })) return false;
                    continue;
                }
                Glide glide (source);
                for (int64 at = -(ownIn + in); at < is + ownAway + away; at += piece)
                {
                    if (stopped()) return false;
                    const int n = (int) juce::jmin ((int64) piece, is + ownAway + away - at);
                    const auto* const* x = glide.at (s0 + p.x0 + at, n);
                    if (x == nullptr || ! lay (p.y0 + at, x, n, a, z, in, away)) return false;
                }
            }
        return true;
    }

    inline double& pitchLeadRef() { static double v = 0; return v; }   // test hook: extra lead (s)

    /** Where a clip's edits have the sound worked out anew: around every note with a pitch or a time edit, the gaps that take up its move
        with it. `to`: where the notes are (placed). In seconds, in order, apart. */
    inline std::vector<std::pair<double, double>> islandsOf (const std::vector<Note>& notes, const std::vector<std::pair<double, double>>& to, double total)
    {
        std::vector<std::pair<double, double>> islands;
        const double pad = 0.06;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            if (! n.pitchEdited() && ! isMoved (n, to[i])) continue;
            // into half of a gap that is wide enough, so that the note beyond it is another render; a narrow one is crossed
            const double before = i > 0 ? n.start - notes[i - 1].end : 1.0, after = i + 1 < notes.size() ? notes[i + 1].start - n.end : 1.0;
            double s = n.start - (before >= 0.04 ? juce::jmin (pad, 0.499 * before) : pad), e = n.end + (after >= 0.04 ? juce::jmin (pad, 0.499 * after) : pad);
            if (isMoved (n, to[i]))
            {
                s = juce::jmin (s, (i > 0 ? notes[i - 1].end : juce::jmin (n.start, to[i].first) - 0.05) - pad);
                e = juce::jmax (e, (i + 1 < notes.size() ? notes[i + 1].start : juce::jmax (n.end, to[i].second) + 0.05) + pad);
            }
            s = juce::jmax (0.0, s); e = juce::jmin (total, e);
            if (! islands.empty() && s <= islands.back().second) islands.back().second = juce::jmax (islands.back().second, e);
            else islands.push_back ({ s, e });
        }
        return islands;
    }

    /** A stretch the edits change, and a mark of all that decides how: the same stretch with the same mark sounds the same. */
    struct Touched
    {
        double start = 0, end = 0;
        juce::uint64 mark = 0;
        bool operator== (const Touched& o) const { return start == o.start && end == o.end && mark == o.mark; }
    };

    /** The stretches the edits change (islands, and notes at another level), each a render of its own: with all of them known, a new edit
        makes only those that are not there yet. */
    inline std::vector<Touched> touched (const Analysis& a, const std::vector<Note>& notes)
    {
        const double total = (double) a.numSamples / a.sampleRate;
        const auto to = placed (notes, total);
        std::vector<Touched> all;
        for (auto& [s, e] : islandsOf (notes, to, total)) all.push_back ({ s, e, 0 });
        for (size_t i = 0; i < notes.size(); ++i)
            if (std::abs (notes[i].gainDb) >= 1e-6 && to[i].second > to[i].first) all.push_back ({ juce::jmax (0.0, to[i].first - 0.006), juce::jmin (total, to[i].second + 0.006), 0 });
        std::sort (all.begin(), all.end(), [] (const Touched& x, const Touched& y) { return x.start < y.start; });
        std::vector<Touched> joined;
        for (auto& t : all) if (! joined.empty() && t.start <= joined.back().end) joined.back().end = juce::jmax (joined.back().end, t.end); else joined.push_back (t);
        size_t from = 0;
        for (auto& t : joined)
        {
            juce::uint64 h = 14695981039346656037ull;
            auto mix = [&h] (double v) { juce::uint64 b; std::memcpy (&b, &v, 8); h = (h ^ b) * 1099511628211ull; h ^= h >> 29; };
            while (from < notes.size() && juce::jmax (notes[from].end, to[from].second) < t.start - 0.03) ++from;
            for (size_t i = from; i < notes.size(); ++i)
            {
                const auto& n = notes[i];
                if (juce::jmin (n.start, to[i].first) > t.end + 0.03) break;       // (further than a glide from one note to the next reaches)
                for (double v : { n.start, n.end, n.centre, (double) n.firstFrame, (double) n.lastFrame, n.pitchOffset, n.driftAmount, n.modulationAmount, n.formantShift, n.gainDb, to[i].first, to[i].second }) mix (v);
            }
            t.mark = h;
        }
        return joined;
    }

    /** Renders the edits of a clip of any length. Null when `keepGoing` stopped it or, with `why`, when the disk is full. `only`: nothing
        but what lies in these stretches (of `touched`). */
    inline std::shared_ptr<const EditedAudio> render (std::shared_ptr<const DiskAudio> audio, const Analysis& a, const std::vector<Note>& notes,
                                                      const KeepGoing& keepGoing = {}, juce::String* why = nullptr, const std::vector<Touched>* only = nullptr)
    {
        const auto wanted = [only] (double s, double e) { return only == nullptr || std::any_of (only->begin(), only->end(), [s, e] (const Touched& t) { return s < t.end && e > t.start; }); };
        const auto full = [why] { if (why != nullptr && why->isEmpty()) *why = "The Mac's own disk is full"; return std::shared_ptr<const EditedAudio>(); };
        const auto stopped = [&keepGoing] { return keepGoing && ! keepGoing(); };
        Editing out (audio, why);
        if (! out.ok()) return full();
        const auto& source = *audio;
        const double fs = source.getRate();
        const int nch = source.getNumChannels();
        const auto total = source.getNumSamples();
        const auto pitch = planPitch (a, notes);
        const auto time = planTime (notes, (double) total / fs);
        const auto to = placed (notes, (double) total / fs);
        const auto back = time.inverted();

        const auto islands = islandsOf (notes, to, (double) total / fs);

        const int fade = (int) (0.010 * fs);
        constexpr int piece = 16384;
        juce::AudioBuffer<float> got (nch, piece), original (nch, piece);
        std::vector<float*> outPtr ((size_t) nch);
        for (auto [is, ie] : islands)
        {
            if (! wanted (is, ie)) continue;
            if (stopped()) return {};
            const auto s0 = (juce::int64) (is * fs), s1 = juce::jmin (total, (juce::int64) (ie * fs));
            if (s1 - s0 < 4 * hop) continue;
            using RB = RubberBand::RubberBandStretcher;
            const auto len = s1 - s0;

            // 1. timing, into a working file of its own
            std::shared_ptr<DiskAudio> warped;
            bool anyTime = false;
            for (auto& [x, y] : time.anchors) if (x > is && x < ie && std::abs (x - y) > 1e-6) anyTime = true;
            if (anyTime)
            {
                warped = DiskAudio::create (nch, len, fs, why);
                if (warped == nullptr) return full();
                if (! moveNotes (source, s0, notes, time, *warped, keepGoing)) return stopped() ? std::shared_ptr<const EditedAudio>() : full();
            }
            const DiskAudio& moved = warped != nullptr ? *warped : source;
            const auto m0 = warped != nullptr ? (juce::int64) 0 : s0;

            // 3. (as 2 hands it over) spliced in with crossfades at both ends (the pads are unedited, so both sides agree)
            juce::int64 placed = 0;
            const auto splice = [&] (juce::AudioBuffer<float>& b, int n)
            {
                n = (int) juce::jmin ((juce::int64) n, len - placed);
                if (n <= 0) return true;
                if (! source.read (s0 + placed, n, original)) return false;
                for (int c = 0; c < nch; ++c)
                {
                    auto* x = b.getWritePointer (c);
                    const auto* o = original.getReadPointer (c);
                    for (int k = 0; k < n; ++k)
                    {
                        const auto i = placed + k;
                        float g = 1.0f;
                        if (i < fade) g = (float) i / fade;
                        else if (i >= len - fade) g = (float) (len - 1 - i) / fade;
                        else continue;                                       // (what was moved as it is stays so, to the bit)
                        x[k] = o[k] + g * (x[k] - o[k]);
                    }
                }
                if (! out.write (s0 + placed, b, 0, n)) return false;
                placed += n;
                return true;
            };

            // 2. pitch: realtime-mode stretcher driven by the pitch curve, looked up through the time map
            bool anyPitch = false;
            for (auto& n : notes) if (n.pitchEdited() && n.end > is && n.start < ie) { anyPitch = true; break; }
            if (anyPitch)
            {
                RB rb ((size_t) fs, (size_t) nch, RB::OptionProcessRealTime | RB::OptionEngineFiner | RB::OptionFormantPreserved
                                                  | RB::OptionPitchHighConsistency | RB::OptionChannelsTogether);
                const int pre = (int) rb.getPreferredStartPad();
                const int delay = (int) rb.getStartDelay();
                int discard = delay;                                    // output samples to leave out first
                std::vector<const float*> inPtr ((size_t) nch);
                juce::AudioBuffer<float> zeros (nch, juce::jmax (pre, 4 * hop));
                zeros.clear();

                auto pull = [&]
                {
                    for (;;)
                    {
                        const int av = (int) rb.available();
                        if (av <= 0) return true;
                        const int k = juce::jmin (av, piece);
                        for (int c = 0; c < nch; ++c) outPtr[(size_t) c] = got.getWritePointer (c);
                        rb.retrieve (outPtr.data(), (size_t) k);
                        const int skip = juce::jmin (discard, k);
                        discard -= skip;
                        if (k > skip)
                        {
                            for (int c = 0; c < nch; ++c) outPtr[(size_t) c] = got.getWritePointer (c, skip);
                            juce::AudioBuffer<float> rest (outPtr.data(), nch, k - skip);
                            if (! splice (rest, k - skip)) return false;
                        }
                    }
                };

                if (pre > 0)
                {
                    for (int c = 0; c < nch; ++c) inPtr[(size_t) c] = zeros.getReadPointer (c);
                    rb.setPitchScale (1.0);
                    rb.process (inPtr.data(), (size_t) pre, false);
                    if (! pull()) return full();
                }
                // Ratios set now act on audio that entered Rubber Band earlier (its start delay plus
                // most of its analysis window): look the pitch curve up that far back.
                // Measured: a +/-40 cent vibrato cancels to under 2 cents with this lead.
                // (With the detector's pitches, which are of their frame's own time, 11.5 ms further, at every rate.)
                const double lead = -(delay + 0.7 * pre) / fs - (a.fine ? 0.0115 : fs > 60000.0 ? 0.010 : 0.0) + pitchLeadRef();
                Glide in (moved), on (source);
                // on past the end of the stretch, with the sound that follows it, until all of it has come out: the pitch is looked up as far
                // back as what is still in the stretcher. (It was given silence there, all at the last pitch: what came after a note was
                // moved with it for 60 ms.)
                int blk = 0, passed = 0;
                for (juce::int64 p = 0; placed < len && p < len + 4 * (juce::int64) (delay + pre) + 64 * hop; p += blk)
                {
                    if (++passed % 64 == 1 && stopped()) return {};
                    blk = p < len ? (int) juce::jmin ((juce::int64) hop, len - p) : hop;
                    double tw = is + ((double) p + 0.5 * blk) / fs + lead;            // time in the warped audio
                    int f = a.frameAt (back.map (tw));                      // where that came from
                    double semis = f < (int) pitch.shift.size() ? pitch.shift[(size_t) f] : 0.0;
                    if (a.fine)
                    {
                        // between two frames it is in between. And a stretcher that makes a note higher hears further ahead by as much
                        // as it is higher, one that makes it lower less far (up a fifth, 13 ms: enough to leave a third of a vibrato)
                        auto between = [&] (double time_)
                        {
                            const double at = (back.map (time_) * a.sampleRate - a.window / 2) / a.hop;
                            const int k = (int) std::floor (at);
                            return k >= 0 && k + 1 < (int) pitch.shift.size() ? pitch.shift[(size_t) k] + (at - k) * (pitch.shift[(size_t) k + 1] - pitch.shift[(size_t) k]) : semis;
                        };
                        const double more = 1900.0 * spread (fs) / fs, first = tw;
                        for (int again = 0; again < 2; ++again) { semis = between (tw); tw = first + more * (1.0 - std::pow (2.0, -semis / 12.0)); }
                        semis = between (tw);
                        f = a.frameAt (back.map (tw));
                    }
                    const double form = f < (int) pitch.formant.size() ? pitch.formant[(size_t) f] : 0.0;
                    rb.setPitchScale (std::pow (2.0, semis / 12.0));
                    rb.setFormantScale (form != 0.0 ? std::pow (2.0, form / 12.0) / std::pow (2.0, semis / 12.0) : 0.0);
                    const auto* const* x = p < len ? in.at (m0 + p, blk) : on.at (s0 + p, blk);
                    if (x == nullptr) return full();
                    rb.process (x, (size_t) blk, false);
                    if (! pull()) return full();
                }
                while (placed < len) { got.clear(); if (! splice (got, piece)) return full(); }
            }
            else
                while (placed < len)
                {
                    if (stopped()) return {};
                    const int n = (int) juce::jmin ((juce::int64) piece, len - placed);
                    if (! moved.read (m0 + placed, n, got) || ! splice (got, n)) return full();
                }
        }

        // levels, at the notes' edited positions: one curve through all of them. It leaves and comes back to the source's level over
        // 5 ms inside a note that stands alone; between two that touch it goes from the one's level to the other's. (Each note had a
        // curve of its own: two neighbours turned down were at full level for a moment where they met.)
        const int ramp = (int) (0.005 * fs);
        struct Level { juce::int64 a0, a1; float g, before; bool on; };
        std::vector<Level> levels;
        for (auto& n : notes)
        {
            const bool set = std::abs (n.gainDb) >= 1e-6;
            const auto a0 = juce::jmax ((juce::int64) 0, (juce::int64) (time.map (n.start) * fs)), a1 = juce::jmin (total, (juce::int64) (time.map (n.end) * fs));
            if (! set || a1 <= a0 || ! wanted ((double) a0 / fs, (double) a1 / fs)) continue;
            Level l { a0, a1, juce::Decibels::decibelsToGain ((float) n.gainDb), 1.0f, false };
            if (! levels.empty() && a0 - levels.back().a1 < ramp)
            {
                auto& b = levels.back();
                b.on = true;                                    // goes on at its level up to this one
                b.a1 = juce::jmax (b.a0, a0);
                l.before = b.g;
            }
            levels.push_back (l);
        }
        for (auto& l : levels)
        {
            if (stopped()) return {};
            for (auto at = l.a0; at < l.a1; at += piece)
            {
                const int count = (int) juce::jmin ((juce::int64) piece, l.a1 - at);
                if (! out.read (at, count, got)) return full();
                for (int q = 0; q < count; ++q)
                {
                    const auto i = at + q;
                    float in = 1.0f, away = 1.0f;
                    if (i - l.a0 < ramp) in = (float) (i - l.a0) / ramp;
                    if (! l.on && l.a1 - 1 - i < ramp) away = (float) (l.a1 - 1 - i) / ramp;
                    const float k = away < in ? 1.0f + (l.g - 1.0f) * away : l.before + (l.g - l.before) * in;
                    for (int c = 0; c < nch; ++c) got.setSample (c, q, got.getSample (c, q) * k);
                }
                if (! out.write (at, got, 0, count)) return full();
            }
        }
        return out.finish();
    }

    /** The same for audio that is in memory: a buffer the size of `source`; untouched regions are exact copies. */
    inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& source, double fs, const Analysis& a, const std::vector<Note>& notes)
    {
        juce::AudioBuffer<float> out;
        out.makeCopyOf (source);
        if (const auto disk = onDisk (source, fs); disk != nullptr)
            if (const auto e = render (disk, a, notes); e != nullptr) e->read (0, out.getNumSamples(), out);
        return out;
    }

    //==============================================================================
    // Persistence: notes and edits as XML (the analysis is recomputed, it is deterministic)

    inline std::unique_ptr<juce::XmlElement> toXml (const std::vector<Note>& notes, const Scale& scale)
    {
        auto x = std::make_unique<juce::XmlElement> ("TONKORINOTES");
        x->setAttribute ("version", 2);           // 2: frames of the same length in time at every rate
        x->setAttribute ("root", scale.root);
        x->setAttribute ("scale", scale.type);
        for (auto& n : notes)
        {
            auto* e = x->createNewChildElement ("N");
            e->setAttribute ("s", n.start); e->setAttribute ("e", n.end); e->setAttribute ("c", n.centre);
            e->setAttribute ("f0", n.firstFrame); e->setAttribute ("f1", n.lastFrame);
            if (n.pitchOffset != 0) e->setAttribute ("po", n.pitchOffset);
            if (n.driftAmount != 1) e->setAttribute ("da", n.driftAmount);
            if (n.modulationAmount != 1) e->setAttribute ("ma", n.modulationAmount);
            if (n.formantShift != 0) e->setAttribute ("fs", n.formantShift);
            if (n.gainDb != 0) e->setAttribute ("g", n.gainDb);
            if (n.newStart >= 0) e->setAttribute ("ns", n.newStart);
            if (n.newEnd >= 0) e->setAttribute ("ne", n.newEnd);
        }
        return x;
    }

    /** Which frames each note's times are in: for notes stored before the frames were spread at high rates (version 1). */
    inline void placeFrames (std::vector<Note>& notes, const Analysis& a)
    {
        const int last = (int) a.frames.size() - 1;
        const double half = 0.5 * a.hop / a.sampleRate;
        for (auto& n : notes)
        {
            n.firstFrame = juce::jlimit (0, juce::jmax (0, last), a.frameAt (n.start + half));
            n.lastFrame = juce::jlimit (n.firstFrame - 1, last, a.frameAt (n.end - half));
        }
    }

    inline std::vector<Note> fromXml (const juce::XmlElement& x, Scale& scale, int* version = nullptr)
    {
        std::vector<Note> notes;
        if (version != nullptr) *version = x.getIntAttribute ("version", 1);
        scale.root = x.getIntAttribute ("root", 0);
        scale.type = x.getIntAttribute ("scale", 0);
        for (auto* e : x.getChildWithTagNameIterator ("N"))
        {
            Note n;
            n.start = e->getDoubleAttribute ("s"); n.end = e->getDoubleAttribute ("e"); n.centre = e->getDoubleAttribute ("c");
            n.firstFrame = e->getIntAttribute ("f0"); n.lastFrame = e->getIntAttribute ("f1");
            n.pitchOffset = e->getDoubleAttribute ("po", 0); n.driftAmount = e->getDoubleAttribute ("da", 1);
            n.modulationAmount = e->getDoubleAttribute ("ma", 1); n.formantShift = e->getDoubleAttribute ("fs", 0);
            n.gainDb = e->getDoubleAttribute ("g", 0); n.newStart = e->getDoubleAttribute ("ns", -1); n.newEnd = e->getDoubleAttribute ("ne", -1);
            notes.push_back (n);
        }
        return notes;
    }
}

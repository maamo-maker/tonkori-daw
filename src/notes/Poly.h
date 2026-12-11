#pragma once

#include "notes/NotesCore.h"
#include "midi/AudioToMidi.h"
#include <array>

/*  Tonkori Notes, polyphonic: the notes of a chord, a piano part or a whole mix, each one editable inside the
    sound it sits in (the idea RipX and Melodyne DNA made known; this engine is Tonkori's own).

    Finding the notes: the harmony detector (iterative harmonic-sum estimation with spectral subtraction, after
    Klapuri; midi/AudioToMidi.h) gives each note's start, end and pitch. Then, in a finer spectrum (4096-point
    Hann, hop 512), each note's fundamental is followed frame by frame (within half a semitone, so vibrato and
    slides are kept) and the level of each of its first 24 harmonics measured (parabolic peak interpolation).

    A note's share of the sound: in each frame, every note expects energy around each of its harmonics, shaped by
    the analysis window's main lobe. Where notes overlap (a C's third harmonic and a G's second), a bin is shared
    in proportion to what each expects; energy no note claims (a drum, noise, breath) stays where it is. The note's
    mask is its share.

    Editing (per note): level, each harmonic's level (its colour), mute, and pitch.
      - Level, harmonics and mute act on the note's own share of the spectrum: the rest of the sound is untouched.
      - A new pitch takes the note's share out and plays it again from its harmonics at the new pitch, with its
        timbre kept (each harmonic's level read off the note's spectral envelope at its new frequency, so the
        formants stay where they were) and its vibrato kept.
    Rendering adds only the difference: where no edited note sounds, the output is the input, bit for bit. */

namespace tonkori::notes::poly
{
    constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hopSize = fftSize / 8, bins = fftSize / 2 + 1, maxHarm = 24;

    struct PolyNote
    {
        double start = 0, end = 0;       // seconds
        int pitch = 60;
        int velocity = 100;
        int layer = 0;                   // which stem it came from (0 when there are none)
        // analysis: per frame from firstFrame, the fundamental (Hz) and each harmonic's peak magnitude
        int firstFrame = 0;
        std::vector<float> f0;
        std::vector<std::array<float, maxHarm>> amp;
        // edits
        double shift = 0.0;              // semitones
        float gainDb = 0.0f;
        std::array<float, maxHarm> harmDb {};
        bool muted = false;

        bool edited() const
        {
            if (muted || std::abs (shift) > 1.0e-6 || std::abs (gainDb) > 1.0e-4f) return true;
            for (auto h : harmDb) if (std::abs (h) > 1.0e-4f) return true;
            return false;
        }
        int lastFrame() const { return firstFrame + (int) f0.size() - 1; }
        double meanLevelDb() const
        {
            double e = 0;
            for (auto& a : amp) for (auto v : a) e += (double) v * v;
            return amp.empty() ? -120.0 : 10.0 * std::log10 (e / (double) amp.size() + 1.0e-20);
        }
    };

    struct Analysis
    {
        double fs = 48000.0;
        int frames = 0;
        std::vector<PolyNote> notes;
        /** The time of frame f's window centre, and the (fractional) frame whose centre is at t. */
        double frameTime (int f) const;
        double frameAt (double t) const;
    };

    //==============================================================================
    inline const std::vector<float>& hann()
    {
        static const std::vector<float> w = []
        {
            std::vector<float> v ((size_t) fftSize);
            for (int i = 0; i < fftSize; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);
            return v;
        }();
        return w;
    }

    /** Complex spectra of one channel: frames x bins, interleaved re/im (JUCE's real-only layout). */
    struct Spectra
    {
        int frames = 0;
        std::vector<float> data;    // frames * fftSize * 2
        float* frame (int f)             { return data.data() + (size_t) f * fftSize * 2; }
        const float* frame (int f) const { return data.data() + (size_t) f * fftSize * 2; }
    };

    inline int numFrames (juce::int64 n) { return n <= 0 ? 0 : (int) ((n + hopSize - 1) / hopSize) + fftSize / hopSize; }

    /** Frame f covers samples [f * hop - fftSize + hop, ...): frames start before the audio so every sample is
        covered by the full overlap (perfect reconstruction to the first sample). */
    inline juce::int64 frameStart (int f) { return (juce::int64) f * hopSize - (fftSize - hopSize); }

    inline double Analysis::frameTime (int f) const { return ((double) frameStart (f) + fftSize * 0.5) / fs; }
    inline double Analysis::frameAt (double t) const { return (t * fs - fftSize * 0.5 + (fftSize - hopSize)) / hopSize; }

    inline Spectra forward (const float* x, juce::int64 n)
    {
        Spectra s;
        s.frames = numFrames (n);
        s.data.assign ((size_t) s.frames * fftSize * 2, 0.0f);
        juce::dsp::FFT fft (fftOrder);
        const auto& w = hann();
        for (int f = 0; f < s.frames; ++f)
        {
            float* b = s.frame (f);
            const auto s0 = frameStart (f);
            for (int i = 0; i < fftSize; ++i)
                if (const auto k = s0 + i; k >= 0 && k < n) b[i] = x[k] * w[(size_t) i];
            fft.performRealOnlyForwardTransform (b, true);
        }
        return s;
    }

    /** Weighted overlap-add (analysis and synthesis Hann, divided by the summed squared window). */
    inline void inverseAdd (const Spectra& s, float* out, juce::int64 n, const std::vector<char>& onlyFrames)
    {
        juce::dsp::FFT fft (fftOrder);
        const auto& w = hann();
        // the overlapped squared windows add up to a constant (the hop divides the window): their sum over a hop
        static const float norm = []
        {
            double sum = 0;
            for (auto v : hann()) sum += (double) v * v;
            return (float) (sum / hopSize);
        }();
        std::vector<float> b ((size_t) fftSize * 2);
        for (int f = 0; f < s.frames; ++f)
        {
            if (! onlyFrames.empty() && ! onlyFrames[(size_t) f]) continue;
            std::copy (s.frame (f), s.frame (f) + fftSize * 2, b.begin());
            fft.performRealOnlyInverseTransform (b.data());
            const auto s0 = frameStart (f);
            for (int i = 0; i < fftSize; ++i)
                if (const auto k = s0 + i; k >= 0 && k < n) out[k] += b[(size_t) i] * w[(size_t) i] / norm;
        }
    }

    inline float magAt (const float* fr, int k)       { return std::hypot (fr[2 * k], fr[2 * k + 1]); }

    /** The magnitude of a sinusoid near fractional bin `pos`: the highest of the bins around it, refined by
        parabolic interpolation in dB. Returns the peak magnitude and writes its fractional bin. */
    inline float peakNear (const float* fr, double pos, double* where = nullptr)
    {
        const int k0 = juce::jlimit (1, bins - 2, (int) std::floor (pos - 1.0)), k1 = juce::jlimit (1, bins - 2, (int) std::ceil (pos + 1.0));
        int best = k0; float bm = 0;
        for (int k = k0; k <= k1; ++k) if (const float m = magAt (fr, k); m > bm) { bm = m; best = k; }
        const double a = 20.0 * std::log10 (magAt (fr, best - 1) + 1e-12), b = 20.0 * std::log10 (bm + 1e-12), c = 20.0 * std::log10 (magAt (fr, best + 1) + 1e-12);
        const double den = a - 2.0 * b + c;
        const double d = std::abs (den) > 1e-9 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0;
        if (where) *where = best + d;
        return (float) std::pow (10.0, (b - 0.25 * (a - c) * d) / 20.0);
    }

    /** The Hann window's main lobe, relative: 1 at the centre, 0.5 one bin away, 0 at two. */
    inline float lobe (double d)
    {
        d = std::abs (d);
        if (d < 1.0e-6) return 1.0f;
        if (d >= 2.0) return 0.0f;
        const double pd = juce::MathConstants<double>::pi * d;
        if (std::abs (d - 1.0) < 1.0e-6) return 0.5f;
        return (float) std::abs (std::sin (pd) / (pd * (1.0 - d * d)));
    }

    //==============================================================================
    /** Finds the notes in mono audio and measures each one's fundamental and harmonics per frame. */
    inline Analysis analyse (const float* x, juce::int64 n, double fs, int maxVoices = 6)
    {
        Analysis a;
        a.fs = fs;
        const auto events = a2m::harmony (x, n, fs, maxVoices);
        const auto S = forward (x, n);
        a.frames = S.frames;
        const double binHz = fs / fftSize;
        for (auto& e : events)
        {
            PolyNote note;
            note.start = e.start; note.end = e.end; note.pitch = e.pitch; note.velocity = e.velocity;
            // frames whose window centre is inside the note
            const int f0 = juce::jmax (0, (int) std::ceil (a.frameAt (note.start)));
            const int f1 = juce::jmin (S.frames - 1, (int) std::floor (a.frameAt (note.end)));
            if (f1 < f0) continue;
            note.firstFrame = f0;
            for (int f = f0; f <= f1; ++f)
            {
                const float* fr = S.frame (f);
                // the fundamental, within half a semitone of the note: the frequency whose harmonics are strongest
                const double nominal = midiToHz (note.pitch);
                double bestF = nominal, bestS = -1;
                for (int c = -50; c <= 50; c += 4)
                {
                    const double f0hz = nominal * std::pow (2.0, c / 1200.0);
                    double sc = 0;
                    for (int h = 1; h <= 8; ++h)
                    {
                        const double pos = h * f0hz / binHz;
                        if (pos >= bins - 3) break;
                        const int k = (int) std::lround (pos);
                        sc += magAt (fr, k) / std::sqrt ((double) h);
                    }
                    if (sc > bestS) { bestS = sc; bestF = f0hz; }
                }
                // refine on the strongest of the first harmonics
                double where = 0;
                peakNear (fr, bestF / binHz, &where);
                if (std::abs (where * binHz / bestF - 1.0) < 0.03) bestF = where * binHz;
                std::array<float, maxHarm> amps {};
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const double pos = h * bestF / binHz;
                    if (pos >= bins - 3) break;
                    amps[(size_t) h - 1] = peakNear (fr, pos);
                }
                note.f0.push_back ((float) bestF);
                note.amp.push_back (amps);
            }
            // the fundamental smoothed (a 5-frame median): steady where it should be, vibrato kept
            if (note.f0.size() >= 5)
            {
                auto raw = note.f0;
                for (size_t i = 2; i + 2 < raw.size(); ++i)
                {
                    std::array<float, 5> v { raw[i - 2], raw[i - 1], raw[i], raw[i + 1], raw[i + 2] };
                    std::nth_element (v.begin(), v.begin() + 2, v.end());
                    note.f0[i] = v[2];
                }
            }
            if (! note.f0.empty()) a.notes.push_back (std::move (note));
        }
        std::sort (a.notes.begin(), a.notes.end(), [] (auto& p, auto& q) { return p.start != q.start ? p.start < q.start : p.pitch < q.pitch; });
        return a;
    }

    /** What a note expects at bin k in frame f (its harmonics through the window's lobe), with which harmonic
        it is mostly. */
    inline float expected (const PolyNote& n, int f, int k, double binHz, int* harmonic = nullptr)
    {
        const int i = f - n.firstFrame;
        if (i < 0 || i >= (int) n.f0.size()) return 0.0f;
        const double f0 = n.f0[(size_t) i];
        const double h0 = k * binHz / f0;
        float total = 0, best = 0;
        for (int h = juce::jmax (1, (int) std::floor (h0 - 1.0)); h <= juce::jmin (maxHarm, (int) std::ceil (h0 + 1.0)); ++h)
        {
            const float e = n.amp[(size_t) i][(size_t) h - 1] * lobe (k - h * f0 / binHz);
            total += e;
            if (e > best) { best = e; if (harmonic) *harmonic = h; }
        }
        return total;
    }

    /** The note's spectral envelope at a frequency: its harmonics' levels in that frame, interpolated in dB. */
    inline float envelopeAt (const PolyNote& n, int i, double hz)
    {
        const double f0 = n.f0[(size_t) i];
        const double h = hz / f0;
        if (h <= 1.0) return n.amp[(size_t) i][0];
        const int lo = juce::jmin (maxHarm, (int) std::floor (h)), hi = juce::jmin (maxHarm, lo + 1);
        const double t = juce::jlimit (0.0, 1.0, h - lo);
        const double a = 20.0 * std::log10 (n.amp[(size_t) i][(size_t) lo - 1] + 1e-9), b = 20.0 * std::log10 (n.amp[(size_t) i][(size_t) hi - 1] + 1e-9);
        return (float) std::pow (10.0, (a + (b - a) * t) / 20.0);
    }

    //==============================================================================
    /** Renders the edits into `channels` (in place): each channel gets the difference the edited notes make.
        Unedited audio is left bit for bit. The analysis comes from the channels' mono mix. */
    inline void render (juce::AudioBuffer<float>& audio, const Analysis& a)
    {
        std::vector<const PolyNote*> edited;
        for (auto& n : a.notes) if (n.edited()) edited.push_back (&n);
        if (edited.empty()) return;
        const auto len = (juce::int64) audio.getNumSamples();
        const double fs = a.fs, binHz = fs / fftSize;
        const int chans = audio.getNumChannels();

        // the frames where an edited note sounds
        const int frames = numFrames (len);
        std::vector<char> active ((size_t) frames, 0);
        for (auto* n : edited)
            for (int f = n->firstFrame; f <= n->lastFrame() && f < frames; ++f) if (f >= 0) active[(size_t) f] = 1;

        // per channel: the difference spectra (masked share, scaled or taken out), then back to time
        for (int ch = 0; ch < chans; ++ch)
        {
            auto S = forward (audio.getReadPointer (ch), len);
            Spectra D;
            D.frames = S.frames;
            D.data.assign (S.data.size(), 0.0f);
            std::vector<const PolyNote*> sounding;
            for (int f = 0; f < S.frames; ++f)
            {
                if (! active[(size_t) f]) continue;
                sounding.clear();
                for (auto& n : a.notes) if (f >= n.firstFrame && f <= n.lastFrame()) sounding.push_back (&n);
                const float* X = S.frame (f);
                float* out = D.frame (f);
                // JUCE's real-only layout: bin k at [2k, 2k+1] for k = 0..fftSize/2, mirrored above
                for (int k = 1; k < bins - 1; ++k)
                {
                    const float mag = magAt (X, k);
                    float claimed = 0;
                    for (auto* n : sounding) claimed += expected (*n, f, k, binHz);
                    if (claimed <= 0) continue;
                    const float denom = juce::jmax (mag, claimed);
                    float delta = 0;                    // the factor the bin changes by (output = X * (1 + delta))
                    for (auto* n : edited)
                    {
                        int h = 1;
                        const float e = expected (*n, f, k, binHz, &h);
                        if (e <= 0) continue;
                        const float share = juce::jlimit (0.0f, 1.0f, e / denom);
                        float g;
                        if (n->muted || std::abs (n->shift) > 1.0e-6) g = 0.0f;     // taken out (a new pitch plays it again)
                        else g = juce::Decibels::decibelsToGain (n->gainDb + n->harmDb[(size_t) juce::jlimit (1, maxHarm, h) - 1]);
                        delta += share * (g - 1.0f);
                    }
                    out[2 * k] = X[2 * k] * delta;
                    out[2 * k + 1] = X[2 * k + 1] * delta;
                    // the mirrored half
                    out[2 * (fftSize - k)] = out[2 * k];
                    out[2 * (fftSize - k) + 1] = -out[2 * k + 1];
                }
            }
            inverseAdd (D, audio.getWritePointer (ch), len, active);
        }

        // notes at a new pitch: played again from their harmonics, timbre and vibrato kept
        std::vector<double> mono;
        for (auto* n : edited)
        {
            if (n->muted || std::abs (n->shift) < 1.0e-6) continue;
            const double ratio = std::pow (2.0, n->shift / 12.0);
            const float gain = juce::Decibels::decibelsToGain (n->gainDb);
            std::array<double, maxHarm> phase {};
            const int nf = (int) n->f0.size();
            // samples from the first frame's centre to the last's
            const auto centre = [&] (int i) { return (double) frameStart (n->firstFrame + i) + fftSize * 0.5; };
            const auto s0 = (juce::int64) std::ceil (centre (0)), s1 = (juce::int64) std::floor (centre (nf - 1));
            for (juce::int64 t = std::max<juce::int64> (0, s0); t <= s1 && t < len; ++t)
            {
                const double pos = ((double) t - centre (0)) / hopSize;
                const int i = juce::jlimit (0, nf - 1, (int) std::floor (pos));
                const int j = juce::jmin (nf - 1, i + 1);
                const double u = juce::jlimit (0.0, 1.0, pos - i);
                const double f0 = (1.0 - u) * n->f0[(size_t) i] + u * n->f0[(size_t) j];
                // fade in and out over the first and last two frames, as the analysis window does
                const double edge = juce::jlimit (0.0, 1.0, juce::jmin (pos, (double) (nf - 1) - pos) / 2.0);
                double v = 0;
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const double hz = h * f0 * ratio;
                    if (hz >= fs * 0.45) break;
                    // the level the note's envelope has at the new frequency (formants kept)
                    const double ai = envelopeAt (*n, i, hz), aj = envelopeAt (*n, j, hz);
                    const double amp = ((1.0 - u) * ai + u * aj) * 4.0 / fftSize * gain * juce::Decibels::decibelsToGain (n->harmDb[(size_t) h - 1]);
                    phase[(size_t) h - 1] += juce::MathConstants<double>::twoPi * hz / fs;
                    v += amp * std::sin (phase[(size_t) h - 1]);
                }
                v *= edge * edge * (3.0 - 2.0 * edge);   // smoothstep
                // spread over the channels as the note sat in them (equal here: the analysis is the mono mix)
                for (int ch = 0; ch < chans; ++ch) audio.getWritePointer (ch)[t] += (float) v;
            }
        }
    }

    /** Mono mix of a buffer, for the analysis. */
    inline std::vector<float> monoOf (const juce::AudioBuffer<float>& b)
    {
        std::vector<float> m ((size_t) b.getNumSamples(), 0.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const float* p = b.getReadPointer (ch);
            for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] += p[i] / (float) b.getNumChannels();
        }
        return m;
    }
}

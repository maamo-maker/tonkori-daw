#pragma once

#include "notes/NotesCore.h"
#include "midi/AudioToMidi.h"
#include <array>

/*  Tonkori Notes, polyphonic: the notes of a chord, a piano part or a whole mix, each one editable inside the
    sound it sits in (the idea RipX and Melodyne DNA made known; this engine is Tonkori's own).

    Finding the notes: the note finder of Convert to MIDI (midi/AudioToMidi.h) gives each note's start, end and pitch. Then, in a finer spectrum (4096-point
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
    Rendering adds only the difference: where no edited note sounds, the output is the input, bit for bit.

    Both go through the audio frame by frame and hold the spectrum of the frame they are at (the whole recording's took 64
    bytes for every sample of every channel: over 40 GB for two hours in stereo). */

namespace tonkori::notes::poly
{
    constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hopSize = fftSize / 8, bins = fftSize / 2 + 1, maxHarm = 24;

    /** A list that is made once and then shared by everything that copies the note it belongs to. */
    template <typename T>
    class Shared
    {
    public:
        Shared() = default;
        Shared (std::vector<T> v) : list (std::make_shared<const std::vector<T>> (std::move (v))) {}
        size_t size() const                    { return list != nullptr ? list->size() : 0; }
        bool empty() const                     { return size() == 0; }
        const T& operator[] (size_t i) const   { return (*list)[i]; }
        const T* begin() const                 { return list != nullptr ? list->data() : nullptr; }
        const T* end() const                   { return begin() + size(); }

    private:
        std::shared_ptr<const std::vector<T>> list;
    };

    struct PolyNote
    {
        double start = 0, end = 0;       // seconds
        int pitch = 60;
        int velocity = 100;
        int layer = 0;                   // which stem it came from (0 when there are none)
        // analysis: per frame from firstFrame, the fundamental (Hz) and each harmonic's peak magnitude
        int firstFrame = 0;
        Shared<float> f0;
        Shared<std::array<float, maxHarm>> amp;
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

    inline int numFrames (juce::int64 n) { return n <= 0 ? 0 : (int) ((n + hopSize - 1) / hopSize) + fftSize / hopSize; }

    /** Frame f covers samples [f * hop - fftSize + hop, ...): frames start before the audio so every sample is
        covered by the full overlap (perfect reconstruction to the first sample). */
    inline juce::int64 frameStart (int f) { return (juce::int64) f * hopSize - (fftSize - hopSize); }

    inline double Analysis::frameTime (int f) const { return ((double) frameStart (f) + fftSize * 0.5) / fs; }
    inline double Analysis::frameAt (double t) const { return (t * fs - fftSize * 0.5 + (fftSize - hopSize)) / hopSize; }

    /** One frame's spectrum, in place: fftSize samples in b (which has room for twice as many), interleaved re/im after it
        (JUCE's real-only layout). */
    inline void forward (juce::dsp::FFT& fft, float* b)
    {
        const auto& w = hann();
        for (int i = 0; i < fftSize; ++i) b[i] *= w[(size_t) i];
        std::fill (b + fftSize, b + 2 * fftSize, 0.0f);
        fft.performRealOnlyForwardTransform (b, true);
    }

    /** And back: weighted overlap-add (analysis and synthesis Hann, divided by the summed squared window) onto `out`. */
    inline void inverseAdd (juce::dsp::FFT& fft, float* b, float* out)
    {
        // the overlapped squared windows add up to a constant (the hop divides the window): their sum over a hop
        static const float norm = []
        {
            double sum = 0;
            for (auto v : hann()) sum += (double) v * v;
            return (float) (sum / hopSize);
        }();
        const auto& w = hann();
        fft.performRealOnlyInverseTransform (b);
        for (int i = 0; i < fftSize; ++i) out[i] += b[i] * w[(size_t) i] / norm;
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
    /** Finds the notes in mono audio and measures each one's fundamental and harmonics per frame. False if stopped. */
    inline bool analyse (const MonoSource& x, double fs, Analysis& a, const KeepGoing& keepGoing = {}, int maxVoices = 0)
    {
        a = {};
        a.fs = fs;
        std::vector<a2m::Event> events;
        if (! a2m::harmony (x, fs, events, keepGoing ? a2m::Going ([&] (double) { return keepGoing(); }) : a2m::Going(), maxVoices)) return false;
        a.frames = numFrames (x.length);
        const double binHz = fs / fftSize;

        // the frames whose window centre is inside each note; then the audio once through, each frame measured for the notes in it
        struct Open { PolyNote note; int last = 0; std::vector<float> f0; std::vector<std::array<float, maxHarm>> amp; };
        std::vector<Open> notes;
        for (auto& e : events)
        {
            Open o;
            o.note.start = e.start; o.note.end = e.end; o.note.pitch = e.pitch; o.note.velocity = e.velocity;
            const int f0 = juce::jmax (0, (int) std::ceil (a.frameAt (o.note.start)));
            const int f1 = juce::jmin (a.frames - 1, (int) std::floor (a.frameAt (o.note.end)));
            if (f1 < f0) continue;
            o.note.firstFrame = f0; o.last = f1;
            notes.push_back (std::move (o));
        }
        std::vector<size_t> byStart (notes.size());
        for (size_t i = 0; i < byStart.size(); ++i) byStart[i] = i;
        std::stable_sort (byStart.begin(), byStart.end(), [&] (size_t p, size_t q) { return notes[p].note.firstFrame < notes[q].note.firstFrame; });
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> spectrum ((size_t) fftSize * 2);
        std::vector<size_t> now;
        size_t next = 0;
        for (int f = byStart.empty() ? a.frames : notes[byStart[0]].note.firstFrame; f < a.frames; ++f)
        {
            if (f % 32 == 0 && keepGoing && ! keepGoing()) return false;
            now.erase (std::remove_if (now.begin(), now.end(), [&] (size_t i) { return notes[i].last < f; }), now.end());
            while (next < byStart.size() && notes[byStart[next]].note.firstFrame <= f) now.push_back (byStart[next++]);
            if (now.empty())
            {
                if (next >= byStart.size()) break;
                f = notes[byStart[next]].note.firstFrame - 1;
                continue;
            }
            float* fr = spectrum.data();
            x.read (frameStart (f), fftSize, fr);
            forward (fft, fr);
            for (const auto i : now)
            {
                auto& note = notes[i];
                // the fundamental, within half a semitone of the note: the frequency whose harmonics are strongest
                const double nominal = midiToHz (note.note.pitch);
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
        }
        for (auto& o : notes)
        {
            // the fundamental smoothed (a 5-frame median): steady where it should be, vibrato kept
            if (o.f0.size() >= 5)
            {
                auto raw = o.f0;
                for (size_t i = 2; i + 2 < raw.size(); ++i)
                {
                    std::array<float, 5> v { raw[i - 2], raw[i - 1], raw[i], raw[i + 1], raw[i + 2] };
                    std::nth_element (v.begin(), v.begin() + 2, v.end());
                    o.f0[i] = v[2];
                }
            }
            if (o.f0.empty()) continue;
            o.note.f0 = std::move (o.f0);
            o.note.amp = std::move (o.amp);
            a.notes.push_back (std::move (o.note));
        }
        std::sort (a.notes.begin(), a.notes.end(), [] (auto& p, auto& q) { return p.start != q.start ? p.start < q.start : p.pitch < q.pitch; });
        return true;
    }

    inline Analysis analyse (const float* x, juce::int64 n, double fs, int maxVoices = 0)
    {
        Analysis a;
        analyse (MonoSource::of (x, n), fs, a, {}, maxVoices);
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
    /** Goes through the stretches where edited notes sound, frame by frame, and hands on what they become (`put`: in order, a few
        thousand samples at a time). The audio everywhere else is not touched. `get` reads the unedited audio. False when either
        of them or `keepGoing` said so. The analysis comes from the channels' mono mix. */
    inline bool render (const Analysis& a, int chans, juce::int64 len, const std::function<bool (juce::int64 start, int n, juce::AudioBuffer<float>& to)>& get,
                        const std::function<bool (juce::int64 start, juce::AudioBuffer<float>&, int n)>& put, const KeepGoing& keepGoing = {})
    {
        std::vector<const PolyNote*> edited;
        for (auto& n : a.notes) if (n.edited() && ! n.f0.empty()) edited.push_back (&n);
        if (edited.empty() || len <= 0) return true;
        const double fs = a.fs, binHz = fs / fftSize;
        const int frames = numFrames (len);

        // the runs of frames where an edited note sounds: their windows overlap inside a run, and not from one to the next
        std::vector<char> active ((size_t) frames, 0);
        for (auto* n : edited)
            for (int f = juce::jmax (0, n->firstFrame); f <= n->lastFrame() && f < frames; ++f) active[(size_t) f] = 1;

        // the notes by where they begin, each with its place in the analysis: what sounds in a frame is summed in that order
        std::vector<int> byStart (a.notes.size());
        for (size_t i = 0; i < byStart.size(); ++i) byStart[i] = (int) i;
        std::stable_sort (byStart.begin(), byStart.end(), [&] (int p, int q) { return a.notes[(size_t) p].firstFrame < a.notes[(size_t) q].firstFrame; });
        size_t next = 0;
        std::vector<int> now;                                   // sounding in this frame, in the analysis's order

        // a note at a new pitch is played again from its harmonics: how far each has got
        struct Voice { const PolyNote* n; juce::int64 from, to; std::array<double, maxHarm> phase {}; };
        std::vector<Voice> voices;
        const auto centre = [] (const PolyNote& n, int i) { return (double) frameStart (n.firstFrame + i) + fftSize * 0.5; };
        for (auto* n : edited)
            if (! n->muted && std::abs (n->shift) >= 1.0e-6)
                voices.push_back ({ n, juce::jmax ((juce::int64) 0, (juce::int64) std::ceil (centre (*n, 0))),
                                    juce::jmin (len - 1, (juce::int64) std::floor (centre (*n, (int) n->f0.size() - 1))), {} });

        juce::dsp::FFT fft (fftOrder);
        constexpr int hold = fftSize + 16 * hopSize;            // what is worked on at a time: a window, and what is finished behind it
        juce::AudioBuffer<float> dry (chans, hold), wet (chans, hold);
        std::vector<float> spectrum ((size_t) fftSize * 2), difference ((size_t) fftSize * 2);
        std::vector<const PolyNote*> sounding, changing;

        for (int first = 0; first < frames;)
        {
            if (! active[(size_t) first]) { ++first; continue; }
            // one run: up to where the next active frame's window no longer touches this one's
            int last = first;
            for (int f = first + 1; f < frames && f - last <= fftSize / hopSize; ++f) if (active[(size_t) f]) last = f;

            juce::int64 base = frameStart (first);              // the sample at the buffers' beginning (before the audio's own, it is silence)
            juce::int64 done = base;                            // up to here it has been handed on
            int filled = 0;
            const auto fill = [&] (int upTo)
            {
                if (upTo <= filled) return true;
                juce::AudioBuffer<float> part (dry.getArrayOfWritePointers(), chans, filled, upTo - filled);
                if (! get (base + filled, upTo - filled, part)) return false;
                for (int ch = 0; ch < chans; ++ch) wet.copyFrom (ch, filled, dry, ch, filled, upTo - filled);
                filled = upTo;
                return true;
            };
            // hands on what no later frame reaches: with the notes at a new pitch played into it
            const auto finish = [&] (juce::int64 upTo)
            {
                const auto from = juce::jmax (done, (juce::int64) 0), end = juce::jmin (upTo, len);
                if (end > from)
                {
                    for (auto& v : voices)
                    {
                        if (v.from > v.to || v.from >= end || v.to < from) continue;
                        const auto* n = v.n;
                        const double ratio = std::pow (2.0, n->shift / 12.0);
                        const float gain = juce::Decibels::decibelsToGain (n->gainDb);
                        const int nf = (int) n->f0.size();
                        const double begins = centre (*n, 0);
                        for (auto t = juce::jmax (from, v.from); t <= v.to && t < end; ++t)
                        {
                            const double pos = ((double) t - begins) / hopSize;
                            const int i = juce::jlimit (0, nf - 1, (int) std::floor (pos));
                            const int j = juce::jmin (nf - 1, i + 1);
                            const double u = juce::jlimit (0.0, 1.0, pos - i);
                            const double f0 = (1.0 - u) * n->f0[(size_t) i] + u * n->f0[(size_t) j];
                            // fade in and out over the first and last two frames, as the analysis window does
                            const double edge = juce::jlimit (0.0, 1.0, juce::jmin (pos, (double) (nf - 1) - pos) / 2.0);
                            double x = 0;
                            for (int h = 1; h <= maxHarm; ++h)
                            {
                                const double hz = h * f0 * ratio;
                                if (hz >= fs * 0.45) break;
                                // the level the note's envelope has at the new frequency (formants kept)
                                const double ai = envelopeAt (*n, i, hz), aj = envelopeAt (*n, j, hz);
                                const double amp = ((1.0 - u) * ai + u * aj) * 4.0 / fftSize * gain * juce::Decibels::decibelsToGain (n->harmDb[(size_t) h - 1]);
                                v.phase[(size_t) h - 1] += juce::MathConstants<double>::twoPi * hz / fs;
                                x += amp * std::sin (v.phase[(size_t) h - 1]);
                            }
                            x *= edge * edge * (3.0 - 2.0 * edge);   // smoothstep
                            // spread over the channels as the note sat in them (equal here: the analysis is the mono mix)
                            for (int ch = 0; ch < chans; ++ch) wet.getWritePointer (ch)[t - base] += (float) x;
                        }
                    }
                    juce::AudioBuffer<float> part (wet.getArrayOfWritePointers(), chans, (int) (from - base), (int) (end - from));
                    if (! put (from, part, (int) (end - from))) return false;
                }
                done = juce::jmax (done, upTo);
                return true;
            };

            for (int f = first; f <= last; ++f)
            {
                if (keepGoing && f % 32 == 0 && ! keepGoing()) return false;
                const auto s0 = frameStart (f);
                if (s0 - base + fftSize > hold)
                {
                    if (! finish (s0)) return false;
                    const int keep = filled - (int) (s0 - base);
                    for (auto* b : { &dry, &wet })
                        for (int ch = 0; ch < chans; ++ch) std::memmove (b->getWritePointer (ch), b->getReadPointer (ch, (int) (s0 - base)), (size_t) juce::jmax (0, keep) * sizeof (float));
                    base = s0;
                    filled = juce::jmax (0, keep);
                }
                const int at = (int) (s0 - base);
                if (! fill (at + fftSize)) return false;
                if (! active[(size_t) f]) continue;

                now.erase (std::remove_if (now.begin(), now.end(), [&] (int i) { return a.notes[(size_t) i].lastFrame() < f; }), now.end());
                while (next < byStart.size() && a.notes[(size_t) byStart[next]].firstFrame <= f)
                {
                    const int i = byStart[next++];
                    if (a.notes[(size_t) i].lastFrame() >= f) now.insert (std::upper_bound (now.begin(), now.end(), i), i);
                }
                sounding.clear(); changing.clear();
                for (int i : now) { const auto& n = a.notes[(size_t) i]; sounding.push_back (&n); if (n.edited()) changing.push_back (&n); }

                // per channel: the difference spectrum (masked share, scaled or taken out), then back to time
                for (int ch = 0; ch < chans; ++ch)
                {
                    std::copy (dry.getReadPointer (ch, at), dry.getReadPointer (ch, at) + fftSize, spectrum.begin());
                    forward (fft, spectrum.data());
                    const float* X = spectrum.data();
                    float* out = difference.data();
                    std::fill (difference.begin(), difference.end(), 0.0f);
                    // JUCE's real-only layout: bin k at [2k, 2k+1] for k = 0..fftSize/2, mirrored above
                    for (int k = 1; k < bins - 1; ++k)
                    {
                        const float mag = magAt (X, k);
                        float claimed = 0;
                        for (auto* n : sounding) claimed += expected (*n, f, k, binHz);
                        if (claimed <= 0) continue;
                        const float denom = juce::jmax (mag, claimed);
                        float delta = 0;                    // the factor the bin changes by (output = X * (1 + delta))
                        for (auto* n : changing)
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
                    inverseAdd (fft, out, wet.getWritePointer (ch, at));
                }
            }
            if (! finish (frameStart (last) + fftSize)) return false;
            first = last + 1;
        }
        return true;
    }

    /** Renders the edits into audio that is in memory (in place): each channel gets the difference the edited notes make.
        Unedited audio is left bit for bit. */
    inline void render (juce::AudioBuffer<float>& audio, const Analysis& a)
    {
        juce::AudioBuffer<float> dry;
        dry.makeCopyOf (audio);
        render (a, audio.getNumChannels(), audio.getNumSamples(), [&dry] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
        {
            return AudioPull::of (dry, 1.0).read (start, n, to);
        },
        [&audio] (juce::int64 start, juce::AudioBuffer<float>& b, int n)
        {
            for (int ch = 0; ch < audio.getNumChannels(); ++ch) audio.copyFrom (ch, (int) start, b, ch, 0, n);
            return true;
        });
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

    /** The same, read a stretch at a time from a working file, which it keeps. */
    inline MonoSource monoOf (std::shared_ptr<const DiskAudio> a)
    {
        return { a->getNumSamples(), [a, b = juce::AudioBuffer<float>()] (juce::int64 start, int n, float* to) mutable
        {
            b.setSize (a->getNumChannels(), n, false, false, true);
            a->read (start, n, b);
            std::fill (to, to + n, 0.0f);
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const float* p = b.getReadPointer (ch);
                for (int i = 0; i < n; ++i) to[i] += p[i] / (float) b.getNumChannels();
            }
        } };
    }
}

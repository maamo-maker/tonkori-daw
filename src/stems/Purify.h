#pragma once

#include <JuceHeader.h>
#include "notes/NotesCore.h"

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
    instrument can be given as its profile: its long-term spectrum then weights that stem too. */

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

    /** A stereo signal as frames of spectra. */
    struct Spectrogram
    {
        int frames = 0;
        std::vector<std::complex<float>> data[2];    // frames x bins per channel
        std::complex<float>& at (int ch, int f, int k) { return data[ch][(size_t) f * bins + (size_t) k]; }
    };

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

    inline Spectrogram stft (const juce::AudioBuffer<float>& x)
    {
        Spectrogram s;
        const int n = x.getNumSamples();
        s.frames = (n + fftSize) / hop + 1;
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> buf ((size_t) fftSize * 2);
        const auto& w = window();
        for (int ch = 0; ch < 2; ++ch)
        {
            s.data[ch].resize ((size_t) s.frames * bins);
            const int src = juce::jmin (ch, x.getNumChannels() - 1);
            for (int f = 0; f < s.frames; ++f)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                const int start = f * hop - fftSize;                // frames start one window before the signal
                for (int i = 0; i < fftSize; ++i)
                {
                    const int j = start + i;
                    if (j >= 0 && j < n) buf[(size_t) i] = x.getSample (src, j) * w[(size_t) i];
                }
                fft.performRealOnlyForwardTransform (buf.data(), true);
                for (int k = 0; k < bins; ++k) s.at (ch, f, k) = { buf[(size_t) (2 * k)], buf[(size_t) (2 * k + 1)] };
            }
        }
        return s;
    }

    inline juce::AudioBuffer<float> istft (Spectrogram& s, int n)
    {
        juce::AudioBuffer<float> y (2, n);
        y.clear();
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> buf ((size_t) fftSize * 2);
        const auto& w = window();
        // Hann analysis and synthesis at a quarter hop: the squared windows sum to 1.5
        const float norm = 1.0f / 1.5f;
        for (int ch = 0; ch < 2; ++ch)
            for (int f = 0; f < s.frames; ++f)
            {
                for (int k = 0; k < bins; ++k)
                {
                    const auto v = s.at (ch, f, k);
                    buf[(size_t) (2 * k)] = v.real(); buf[(size_t) (2 * k + 1)] = v.imag();
                }
                for (int k = bins; k < fftSize; ++k)
                {
                    const auto v = std::conj (s.at (ch, f, fftSize - k));
                    buf[(size_t) (2 * k)] = v.real(); buf[(size_t) (2 * k + 1)] = v.imag();
                }
                fft.performRealOnlyInverseTransform (buf.data());
                const int start = f * hop - fftSize;
                auto* d = y.getWritePointer (ch);
                for (int i = 0; i < fftSize; ++i)
                {
                    const int j = start + i;
                    if (j >= 0 && j < n) d[j] += buf[(size_t) i] * w[(size_t) i] * norm;
                }
            }
        return y;
    }

    /** Power, both channels averaged. */
    inline std::vector<float> power (Spectrogram& s)
    {
        std::vector<float> p ((size_t) s.frames * bins);
        for (int f = 0; f < s.frames; ++f)
            for (int k = 0; k < bins; ++k)
                p[(size_t) f * bins + (size_t) k] = 0.5f * (std::norm (s.at (0, f, k)) + std::norm (s.at (1, f, k)));
        return p;
    }

    /** Harmonic / percussive split by median filtering (Fitzgerald): for each bin, how much of it is steady in time
        (harmonic, near 1) rather than spread across frequency in a moment (percussive, near 0). */
    inline std::vector<float> harmonicity (const std::vector<float>& p, int frames)
    {
        const int ht = 8, pf = 8;            // +/- 8 frames (about 0.2 s), +/- 8 bins (about 90 Hz)
        std::vector<float> mag (p.size()), out (p.size());
        for (size_t i = 0; i < p.size(); ++i) mag[i] = std::sqrt (p[i]);
        std::vector<float> tmp;
        for (int f = 0; f < frames; ++f)
            for (int k = 0; k < bins; ++k)
            {
                tmp.clear();
                for (int g = juce::jmax (0, f - ht); g <= juce::jmin (frames - 1, f + ht); ++g) tmp.push_back (mag[(size_t) g * bins + (size_t) k]);
                std::nth_element (tmp.begin(), tmp.begin() + (long) tmp.size() / 2, tmp.end());
                const float h = tmp[tmp.size() / 2];
                tmp.clear();
                for (int j = juce::jmax (0, k - pf); j <= juce::jmin (bins - 1, k + pf); ++j) tmp.push_back (mag[(size_t) f * bins + (size_t) j]);
                std::nth_element (tmp.begin(), tmp.begin() + (long) tmp.size() / 2, tmp.end());
                const float pc = tmp[tmp.size() / 2];
                out[(size_t) f * bins + (size_t) k] = (h * h) / (h * h + pc * pc + 1.0e-20f);
            }
        return out;
    }

    /** Weights for a one-voice stem: 1 on the harmonics of its tracked pitch, lower between them, 1 where no
        pitch is heard (silence, consonants, noise). */
    inline std::vector<float> harmonicComb (const juce::AudioBuffer<float>& stem, double rate, int frames, float between, double keepAboveHz)
    {
        std::vector<float> w ((size_t) frames * bins, 1.0f);
        juce::AudioBuffer<float> mono (1, stem.getNumSamples());
        mono.copyFrom (0, 0, stem, 0, 0, stem.getNumSamples());
        if (stem.getNumChannels() > 1) { mono.addFrom (0, 0, stem, 1, 0, stem.getNumSamples()); mono.applyGain (0.5f); }
        const auto a = tonkori::notes::trackPitch (mono.getReadPointer (0), mono.getNumSamples(), rate);
        const double binHz = rate / fftSize;
        for (int f = 0; f < frames; ++f)
        {
            // the frame's centre in the signal, and the pitch frame nearest it
            const double t = ((double) f * hop - fftSize + fftSize * 0.5) / rate;
            if (t < 0 || a.frames.empty()) continue;
            const auto& pf = a.frames[(size_t) a.frameAt (t)];
            if (pf.midi <= 0 || pf.confidence < 0.6f) continue;
            const double f0 = 440.0 * std::pow (2.0, (pf.midi - 69.0) / 12.0);
            for (int k = 1; k < bins; ++k)
            {
                const double hz = k * binHz;
                if (hz >= keepAboveHz) break;
                const double h = hz / f0;
                const double dist = std::abs (h - std::round (h)) * f0;       // Hz from the nearest harmonic
                const double tol = juce::jmax (1.5 * binHz, 0.035 * hz);       // a bin and a half, or vibrato's reach
                if (h < 0.5) w[(size_t) f * bins + (size_t) k] = between;      // below the fundamental
                else if (dist > tol) w[(size_t) f * bins + (size_t) k] = between;
            }
        }
        return w;
    }

    struct Report { juce::StringArray lines; };

    /** Purifies the stems in place (purity > 0); `residual` receives what the gates took, so that stems + residual
        is the mix. Returns false if cancelled. */
    inline bool process (const juce::AudioBuffer<float>& mix, std::vector<juce::AudioBuffer<float>>& stems, const juce::StringArray& names,
                         double rate, const Options& o, juce::AudioBuffer<float>& residual, std::function<bool (double)> progress = {})
    {
        const int n = mix.getNumSamples();
        residual.setSize (2, n);
        residual.clear();
        if (o.purity <= 0.0 || stems.empty())
        {
            // the separator's stems as they are; the residual is what they leave of the mix
            for (int ch = 0; ch < 2; ++ch)
            {
                residual.copyFrom (ch, 0, mix, juce::jmin (ch, mix.getNumChannels() - 1), 0, n);
                for (auto& s : stems) residual.addFrom (ch, 0, s, ch, 0, n, -1.0f);
            }
            return true;
        }
        auto step = [&] (double p) { return ! progress || progress (p); };
        const float purity = (float) juce::jlimit (0.0, 1.0, o.purity);
        auto X = stft (mix);
        const int frames = X.frames;
        const size_t cells = (size_t) frames * bins;
        std::vector<std::vector<float>> prior (stems.size());
        std::vector<std::vector<float>> P (stems.size());
        const double binHz = rate / fftSize;

        for (size_t j = 0; j < stems.size(); ++j)
        {
            if (! step (0.6 * (double) j / (double) stems.size())) return false;
            auto S = stft (stems[j]);
            P[j] = power (S);
            auto& w = prior[j];
            w.assign (cells, 1.0f);
            const auto kind = kindOf (names[(int) j]);
            const float floorW = 1.0f - 0.85f * purity;           // the most a prior takes away: to 15 % at full purity
            if (kind == Kind::drums)
            {
                const auto h = harmonicity (P[j], frames);
                for (size_t c = 0; c < cells; ++c) w[c] = juce::jmax (floorW, 1.0f - purity * h[c] * h[c]);   // steady tones weighed down
            }
            else if (kind == Kind::bass || kind == Kind::vocals)
            {
                const auto comb = harmonicComb (stems[j], rate, frames, floorW, kind == Kind::vocals ? 4000.0 : 6000.0);
                for (size_t c = 0; c < cells; ++c) w[c] = comb[c];
                if (kind == Kind::bass)
                    for (int f = 0; f < frames; ++f)
                        for (int k = 0; k < bins; ++k)
                        {
                            const double hz = k * binHz;
                            if (hz > 1500.0) w[(size_t) f * bins + (size_t) k] *= (float) juce::jmax ((double) floorW, 1.0 - purity * juce::jmin (1.0, (hz - 1500.0) / 4500.0));
                        }
            }
            if (auto it = o.profiles.find ((int) j); it != o.profiles.end() && (int) it->second.size() == bins)
            {
                // a reference's long-term spectrum, relative to its loudest bin: a soft extra weight
                const float peak = *std::max_element (it->second.begin(), it->second.end()) + 1.0e-20f;
                for (int k = 0; k < bins; ++k)
                {
                    const float r = std::pow (it->second[(size_t) k] / peak, 0.25f);
                    const float wk = juce::jmax (floorW, 1.0f - purity * (1.0f - r));
                    for (int f = 0; f < frames; ++f) w[(size_t) f * bins + (size_t) k] *= wk;
                }
            }
        }

        // Bleed needs a source: a prior only takes away where another stem is loud at the same moment and frequency
        // (energy no other stem claims stays: it is this instrument's own, however it behaves)
        for (size_t j = 0; j < stems.size(); ++j)
            for (size_t c = 0; c < cells; ++c)
            {
                if (prior[j][c] >= 1.0f) continue;
                float other = 0;
                for (size_t k = 0; k < stems.size(); ++k) if (k != j) other = juce::jmax (other, P[k][c]);
                const float r = other / (P[j][c] + 1.0e-20f);
                const float evidence = r / (1.0f + r);                      // 0: nobody else there; 1: another stem dominates
                prior[j][c] = 1.0f - (1.0f - prior[j][c]) * evidence;
            }

        std::vector<Spectrogram> Y (stems.size());
        for (auto& y : Y) { y.frames = frames; for (int ch = 0; ch < 2; ++ch) y.data[ch].assign (cells, {}); }
        if (! o.remix)
        {
            // each stem from its own estimate: what the priors weigh down is taken out of it (to the residual)
            for (size_t j = 0; j < stems.size(); ++j)
            {
                auto S = stft (stems[j]);
                for (size_t c = 0; c < cells; ++c)
                    for (int ch = 0; ch < 2; ++ch) Y[j].data[ch][c] = S.data[ch][c] * prior[j][c];
            }
        }
        // or soft masks from the weighted spectra: each bin of the mix shared out, all of it
        else for (size_t c = 0; c < cells; ++c)
        {
            double total = 0;
            for (size_t j = 0; j < stems.size(); ++j) total += (double) prior[j][c] * P[j][c];
            if (total <= 1.0e-30)
            {
                // nobody claims it: share it equally
                for (size_t j = 0; j < stems.size(); ++j)
                    for (int ch = 0; ch < 2; ++ch) Y[j].data[ch][c] = X.data[ch][c] / (float) stems.size();
                continue;
            }
            for (size_t j = 0; j < stems.size(); ++j)
            {
                const float m = (float) ((double) prior[j][c] * P[j][c] / total);
                for (int ch = 0; ch < 2; ++ch) Y[j].data[ch][c] = X.data[ch][c] * m;
            }
        }
        if (! step (0.75)) return false;

        // the gate: each stem's own floor, learned from its quietest moments, goes to the residual
        Spectrogram R;
        R.frames = frames;
        for (int ch = 0; ch < 2; ++ch) R.data[ch].assign (cells, {});
        if (o.gate)
            for (size_t j = 0; j < stems.size(); ++j)
            {
                auto Py = power (Y[j]);
                std::vector<float> floorP ((size_t) bins);
                std::vector<float> col ((size_t) frames);
                for (int k = 0; k < bins; ++k)
                {
                    for (int f = 0; f < frames; ++f) col[(size_t) f] = Py[(size_t) f * bins + (size_t) k];
                    std::nth_element (col.begin(), col.begin() + frames / 5, col.end());
                    floorP[(size_t) k] = col[(size_t) frames / 5];
                }
                const float beta = 2.0f * purity;
                std::vector<float> g (cells);
                for (int f = 0; f < frames; ++f)
                    for (int k = 0; k < bins; ++k)
                    {
                        const size_t c = (size_t) f * bins + (size_t) k;
                        g[c] = juce::jlimit (0.0f, 1.0f, 1.0f - beta * floorP[(size_t) k] / (Py[c] + 1.0e-20f));
                    }
                // smooth: across three bins, and a release of three frames (no musical noise from single cells)
                std::vector<float> gs (cells);
                for (int f = 0; f < frames; ++f)
                    for (int k = 0; k < bins; ++k)
                    {
                        float s = 0; int m = 0;
                        for (int d = -1; d <= 1; ++d) if (k + d >= 0 && k + d < bins) { s += g[(size_t) f * bins + (size_t) (k + d)]; ++m; }
                        gs[(size_t) f * bins + (size_t) k] = s / (float) m;
                    }
                for (int k = 0; k < bins; ++k)
                    for (int f = 1; f < frames; ++f)
                    {
                        auto& cur = gs[(size_t) f * bins + (size_t) k];
                        const float prev = gs[(size_t) (f - 1) * bins + (size_t) k];
                        cur = juce::jmax (cur, prev * 0.6f);
                    }
                for (size_t c = 0; c < cells; ++c)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const auto keep = Y[j].data[ch][c] * gs[c];
                        R.data[ch][c] += Y[j].data[ch][c] - keep;
                        Y[j].data[ch][c] = keep;
                    }
            }
        if (! step (0.85)) return false;

        for (size_t j = 0; j < stems.size(); ++j) stems[j] = istft (Y[j], n);
        residual = istft (R, n);
        // what the transforms leave at the very ends goes to the residual too: stems + residual = mix, to the sample
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::AudioBuffer<float> sum (1, n);
            sum.clear();
            for (auto& s : stems) sum.addFrom (0, 0, s, ch, 0, n);
            sum.addFrom (0, 0, residual, ch, 0, n);
            auto* r = residual.getWritePointer (ch);
            const auto* m = mix.getReadPointer (juce::jmin (ch, mix.getNumChannels() - 1));
            const auto* s = sum.getReadPointer (0);
            for (int i = 0; i < n; ++i) r[i] += m[i] - s[i];
        }
        step (1.0);
        return true;
    }

    /** A reference recording's long-term spectrum, for Options::profiles. */
    inline std::vector<float> profileOf (const juce::AudioBuffer<float>& ref)
    {
        auto S = stft (ref);
        auto p = power (S);
        std::vector<float> lt ((size_t) bins, 0.0f);
        for (int f = 0; f < S.frames; ++f)
            for (int k = 0; k < bins; ++k) lt[(size_t) k] += p[(size_t) f * bins + (size_t) k];
        return lt;
    }
}

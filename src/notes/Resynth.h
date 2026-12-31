#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
#endif
#include <complex>

/*  A sung note at another pitch, made by Tonkori itself, in 64 bits throughout.

    A voice is taken apart into its harmonics and all that is not one: breath, noise, the click of a consonant. The harmonics are found
    against the pitch that was tracked, however it moves: how loud each is, and where it stands in its turn. A new pitch has harmonics of
    its own, and each takes its level and its place from what the voice has at that frequency, so the colour of the voice stays. The rest
    is left where it is. Where nothing is changed what comes out is the recording, to the last bit; and where a change ends, each harmonic
    turns back to where the recording has it by the shorter way, so there is no seam.

    One voice at a time: what does not follow the pitch it is given stays in the rest. */
namespace tonkori::notes
{
    class Resynth
    {
    public:
        using cd = std::complex<double>;

        /** The voice, moment by moment: in samples of the sound that is given. */
        struct Plan
        {
            std::function<double (double)> hertz;                    // as it was sung; 0 where there is no pitch
            std::function<double (double)> semitones;                // how far from there it is to be; 0: as it is
            std::function<double (double)> formant;                  // how far its colour moves, in semitones
        };

        /** `x`: the sound with a margin on both sides, changed in place between `from` and `to`. False when it was stopped. */
        /** `voice`: told how much of the sound that was moved was the voice, 0 to 1: under 0.7 it is not one voice, or not at this pitch. */
        static bool run (std::vector<std::vector<double>>& x, double fs, const Plan& plan, int from, int to, const std::function<bool()>& go = {}, double* voice = nullptr)
        {
            double all_ = 0, left = 0;
            const int all = x.empty() ? 0 : (int) x[0].size();
            // the stretches with a pitch
            const int step = juce::jmax (1, (int) (0.001 * fs));
            for (int i = from; i < to;)
            {
                if (plan.hertz (i) <= 0) { i += step; continue; }
                int end = i;
                while (end < to && plan.hertz (end) > 0) end += step;
                end = juce::jmin (end, to);
                if (end - i > (int) (0.012 * fs) && ! voiced (x, fs, plan, i, end, all, go, all_, left)) return false;
                i = end + step;
            }
            if (voice != nullptr) *voice = all_ > 0 ? juce::jlimit (0.0, 1.0, 1.0 - left / all_) : 1.0;
            return true;
        }

    private:
        static constexpr double pi = juce::MathConstants<double>::pi;

        /** Of every channel, frame by frame: each harmonic's level and place, as one complex number (0: the first harmonic). */
        struct Frames
        {
            int first = 0, hop = 0, count = 0, most = 0, channels = 0;
            std::vector<cd> all;
            cd* at (int frame, int channel) { return all.data() + ((size_t) frame * (size_t) channels + (size_t) channel) * (size_t) most; }
            const cd* at (int frame, int channel) const { return all.data() + ((size_t) frame * (size_t) channels + (size_t) channel) * (size_t) most; }
        };

        static bool voiced (std::vector<std::vector<double>>& x, double fs, const Plan& plan, int from, int to, int all, const std::function<bool()>& go, double& energy, double& left)
        {
            const int channels = (int) x.size(), n = to - from;
            // is there anything to do in it?
            const int look = juce::jmax (1, (int) (0.001 * fs));
            int firstChange = -1, lastChange = -1;
            for (int i = from; i < to; i += look) if (plan.semitones (i) != 0.0 || plan.formant (i) != 0.0) { if (firstChange < 0) firstChange = i; lastChange = i; }
            if (firstChange < 0) return true;

            // the pitch at every sample, and the turn it has come to
            std::vector<double> hz ((size_t) n), turn ((size_t) n), move ((size_t) n);
            double least = 1.0e9, sum = 0;
            {
                const int every = 16;
                for (int a = 0; a < n; a += every)
                {
                    const int b = juce::jmin (n - 1, a + every);
                    double h0 = plan.hertz (from + a), h1 = plan.hertz (from + b);
                    if (h0 <= 0) h0 = h1; if (h1 <= 0) h1 = h0; if (h0 <= 0) h0 = h1 = a > 0 ? hz[(size_t) a - 1] : 100.0;
                    const double m0 = plan.semitones (from + a), m1 = plan.semitones (from + b);
                    for (int i = a; i < juce::jmin (n, a + every); ++i) { const double w = (double) (i - a) / juce::jmax (1, b - a); hz[(size_t) i] = h0 + w * (h1 - h0); move[(size_t) i] = m0 + w * (m1 - m0); }
                }
            }
            double phase = 0;
            for (int i = 0; i < n; ++i) { least = juce::jmin (least, hz[(size_t) i]); sum += hz[(size_t) i]; phase += 2.0 * pi * hz[(size_t) i] / fs; turn[(size_t) i] = phase; }
            const double middle = sum / n, top = juce::jmin (20000.0, 0.46 * fs);

            Frames f;
            f.channels = channels;
            f.most = juce::jlimit (1, 2000, (int) (top / least));
            const double wide = juce::jlimit (3.0 / middle, 6.0 / middle, 0.022);                               // how much of it is looked at at once (s)
            f.hop = juce::jmax (8, (int) (wide * fs / 4.0));
            f.count = (n - 1) / f.hop + 2;
            f.all.assign ((size_t) f.count * (size_t) channels * (size_t) f.most, cd());

            // what is a harmonic, and in a second look what of it was missed
            std::vector<std::vector<double>> rest ((size_t) channels);
            for (int c = 0; c < channels; ++c) rest[(size_t) c].assign (x[(size_t) c].begin() + juce::jmax (0, from), x[(size_t) c].begin() + to);
            const int half = (int) (0.5 * wide * fs);
            std::vector<double> window ((size_t) (2 * half + 1));
            for (int i = -half; i <= half; ++i) window[(size_t) (i + half)] = 0.5 + 0.5 * std::cos (pi * i / (half + 1.0));
            constexpr int looks = 3;
            for (int l = 0; l < looks; ++l)
            {
                for (int k = 0; k < f.count; ++k)
                {
                    if ((k & 15) == 0 && go && ! go()) return false;
                    analyse (rest, x, from, all, l == 0, turn, hz, window, half, k * f.hop, fs, top, f, k);
                }
                if (l + 1 < looks)
                    for (int c = 0; c < channels; ++c)
                    {
                        std::copy (x[(size_t) c].begin() + from, x[(size_t) c].begin() + to, rest[(size_t) c].begin());
                        lay (f, c, turn, rest[(size_t) c], -1.0, 0, n);
                    }
            }

            int loudest = 0;
            double loudness = -1;
            for (int c = 0; c < channels; ++c)
            {
                double e = 0;
                for (int i = 0; i < n; ++i) e += juce::square (x[(size_t) c][(size_t) (from + i)]);
                if (e > loudness) { loudness = e; loudest = c; }
            }
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < n; ++i) { energy += juce::square (x[(size_t) c][(size_t) (from + i)]); left += juce::square (rest[(size_t) c][(size_t) i]); }

            // where the pulse of the voice is: the turn at which its harmonics stand together. From there on each has a place of its own, that
            // hardly moves
            const int ref = juce::jlimit (0, f.count - 1, (firstChange - from) / f.hop);
            double pulse = 0;
            {
                double most = -1;
                for (int q = 0; q < 720; ++q)
                {
                    const double t = 2.0 * pi * q / 720.0;
                    double re = 0;
                    for (int c = 0; c < channels; ++c) { const auto* a = f.at (ref, c); for (int h = 0; h < juce::jmin (40, f.most); ++h) re += (a[h] * std::polar (1.0, -(h + 1) * t)).real(); }
                    if (re > most) { most = re; pulse = t; }
                }
            }

            // the new voice, frame by frame
            Frames g;
            double lowest = 1.0e9;
            for (int i = 0; i < n; ++i) lowest = juce::jmin (lowest, hz[(size_t) i] * std::pow (2.0, move[(size_t) i] / 12.0));
            g.channels = channels; g.hop = f.hop; g.count = f.count; g.most = juce::jlimit (1, 4000, (int) (top / lowest));
            g.all.assign ((size_t) g.count * (size_t) channels * (size_t) g.most, cd());
            std::vector<double> own ((size_t) n);                                                                 // the turn of the new pitch
            std::vector<std::vector<double>> level ((size_t) channels), place ((size_t) channels);
            for (auto& v : level) v.assign ((size_t) f.most, -300.0);
            for (auto& v : place) v.assign ((size_t) f.most, 0.0);
            std::vector<std::vector<double>> beside ((size_t) channels, std::vector<double> ((size_t) f.most, 0.0));
            // what each is turned by besides: nothing, until a change ends. Then it turns to where the recording has it, the shorter way
            std::vector<double> back ((size_t) g.most, 0.0), backFrom ((size_t) g.most, 0.0), backTo ((size_t) g.most, 0.0);
            int since = -1, settle = 1;
            double at = 0, other = 0;                                                                             // own turn less the sung one
            bool changed = false;
            int done = 0;
            for (int k = 0; k < g.count; ++k)
            {
                const int here = juce::jmin (n - 1, k * f.hop);
                // the turn up to here
                for (; done <= here; ++done)
                {
                    const double m = move[(size_t) done];
                    if (m != 0.0) { other += 2.0 * pi * hz[(size_t) done] / fs * (std::pow (2.0, m / 12.0) - 1.0); changed = true; }
                    own[(size_t) done] = turn[(size_t) done] + other;
                }
                at = here;
                const bool still = move[(size_t) here] == 0.0 && move[(size_t) juce::jmin (n - 1, here + f.hop - 1)] == 0.0;
                if (! still) since = -1;
                else if (changed)
                {
                    changed = false;
                    since = here; settle = juce::jlimit ((int) (0.01 * fs), (int) (0.07 * fs), n - (int) (0.012 * fs) - f.hop - here);
                    for (int h = 0; h < g.most; ++h) { backFrom[(size_t) h] = back[(size_t) h]; backTo[(size_t) h] = back[(size_t) h] + std::remainder (-(h + 1) * other - back[(size_t) h], 2.0 * pi); }
                }
                if (since >= 0)
                {
                    const double w = juce::jlimit (0.0, 1.0, (here - since) / (double) settle), s = w * w * (3.0 - 2.0 * w);
                    for (int h = 0; h < g.most; ++h) back[(size_t) h] = w >= 1.0 ? backTo[(size_t) h] : backFrom[(size_t) h] + s * (backTo[(size_t) h] - backFrom[(size_t) h]);
                }
                const double m = move[(size_t) here], form = plan.formant (from + at), ratio = std::pow (2.0, m / 12.0), colour = std::pow (2.0, -form / 12.0), loud = std::sqrt (ratio);
                const int there = juce::jmin (f.most, (int) (top / hz[(size_t) here]));
                for (int o = 0; o < channels; ++o)
                {
                    const int c = (loudest + o) % channels;                                                        // the loudest first: the others' places are told from its
                    const auto* a = f.at (k, c);
                    const auto* lead = f.at (k, loudest);
                    auto* b = g.at (k, c);
                    if (m == 0.0 && form == 0.0)
                    {
                        for (int h = 0; h < juce::jmin (f.most, g.most); ++h) b[h] = back[(size_t) h] == 0.0 ? a[h] : a[h] * std::polar (1.0, back[(size_t) h]);
                        // (their places go on being followed)
                    }
                    auto& L = level[(size_t) c];
                    auto& P = place[(size_t) c];
                    for (int h = 0; h < f.most; ++h)
                    {
                        const double r = std::abs (a[h]);
                        L[(size_t) h] = h < there && r > 1.0e-12 ? std::log (r) : -30.0;
                        if (r <= 1.0e-12) continue;
                        if (o > 0)
                        {
                            // as far from where the loudest channel has it as it is in the recording: it stays where it is between left and right
                            auto& D = beside[(size_t) c][(size_t) h];
                            if (std::abs (lead[h]) > 1.0e-12) D += std::remainder (std::arg (a[h] * std::conj (lead[h])) - D, 2.0 * pi);
                            P[(size_t) h] = place[(size_t) loudest][(size_t) h] + D;
                        }
                        else
                        {
                            const double p = std::arg (a[h]) - (h + 1) * pulse;
                            // the first time next to its neighbour's place, from then on next to where it was
                            const double near = k == 0 ? (h > 0 ? P[(size_t) h - 1] : 0.0) : P[(size_t) h];
                            P[(size_t) h] = near + std::remainder (p - near, 2.0 * pi);
                        }
                    }
                    if (m == 0.0 && form == 0.0) continue;
                    const int high = juce::jmin (g.most, (int) (top / (hz[(size_t) here] * ratio)));
                    for (int h = 0; h < high; ++h)
                    {
                        const double q = (h + 1) * ratio * colour - 1.0;                                           // which of the sung ones it would be, from 0
                        double l, p;
                        if (q <= 0) { l = L[0]; p = P[0]; }
                        else if (q >= there - 1) { if (q >= there) continue; l = L[(size_t) there - 1]; p = P[(size_t) there - 1]; }
                        else
                        {
                            const int i = (int) q;
                            const double w = q - i;
                            const double l0 = L[(size_t) juce::jmax (0, i - 1)], l1 = L[(size_t) i], l2 = L[(size_t) i + 1], l3 = L[(size_t) juce::jmin (there - 1, i + 2)];
                            const double s1 = 0.5 * (l2 - l0), s2 = 0.5 * (l3 - l1), w2 = w * w, w3 = w2 * w;
                            l = (2 * w3 - 3 * w2 + 1) * l1 + (w3 - 2 * w2 + w) * s1 + (3 * w2 - 2 * w3) * l2 + (w3 - w2) * s2;
                            l = juce::jmin (l, juce::jmax (l1, l2) + 0.35);
                            p = P[(size_t) i] + w * (P[(size_t) i + 1] - P[(size_t) i]);
                        }
                        b[h] = std::polar (loud * std::exp (l), p + (h + 1) * pulse + back[(size_t) h]);
                    }
                }
            }
            for (; done < n; ++done) { if (move[(size_t) done] != 0.0) other += 2.0 * pi * hz[(size_t) done] / fs * (std::pow (2.0, move[(size_t) done] / 12.0) - 1.0); own[(size_t) done] = turn[(size_t) done] + other; }

            // the sung harmonics out, the new ones in: over 6 ms at the ends of the voice, and only from where something changes on
            const int begin = juce::jlimit (0, n, ((firstChange - from) / f.hop - 1) * f.hop), ramp = juce::jmax (1, (int) (0.006 * fs));
            std::vector<double> d ((size_t) n);
            for (int c = 0; c < channels; ++c)
            {
                if (go && ! go()) return false;
                std::fill (d.begin(), d.end(), 0.0);
                lay (f, c, turn, d, -1.0, begin, n);
                lay (g, c, own, d, 1.0, begin, n);
                auto* o = x[(size_t) c].data() + from;
                for (int i = juce::jmax (0, begin); i < n; ++i)
                {
                    const double e = juce::jmin (1.0, (i + 1.0) / ramp, (double) (n - i) / ramp);
                    o[i] += e * d[(size_t) i];
                }
            }
            juce::ignoreUnused (lastChange);
            return true;
        }

        /** Frame k of f: each harmonic round sample `mid` of the stretch, added to what is there. */
        static void analyse (const std::vector<std::vector<double>>& rest, const std::vector<std::vector<double>>& x, int from, int all, bool first, const std::vector<double>& turn, const std::vector<double>& hz,
                             const std::vector<double>& window, int half, int mid, double fs, double top, Frames& f, int k)
        {
            const int n = (int) turn.size(), len = 2 * half + 1;
            const int c0 = juce::jmin (mid, n - 1);
            std::vector<double> zr ((size_t) len), zi ((size_t) len), pr ((size_t) len), pi_ ((size_t) len);
            std::vector<double> w ((size_t) len);
            const double h0 = 2.0 * pi * hz.front() / fs, h1 = 2.0 * pi * hz.back() / fs;
            double sum = 0;
            for (int i = 0; i < len; ++i)
            {
                const int s = c0 - half + i;
                const double p = s < 0 ? turn.front() + s * h0 : s >= n ? turn.back() + (s - n + 1) * h1 : turn[(size_t) s];                 // (past the ends the pitch goes on)
                zr[(size_t) i] = std::cos (p); zi[(size_t) i] = -std::sin (p);
                w[(size_t) i] = window[(size_t) i];
                sum += w[(size_t) i];
            }
            const int harmonics = juce::jmin (f.most, (int) (top / hz[(size_t) c0]));
            std::vector<double> y ((size_t) len);
            for (int c = 0; c < f.channels; ++c)
            {
                for (int i = 0; i < len; ++i)
                {
                    const int s = c0 - half + i;
                    // past the ends of the stretch: the sound itself, but nothing of it in a second look
                    const double v = s >= 0 && s < n ? rest[(size_t) c][(size_t) s] : first && from + s >= 0 && from + s < all ? x[(size_t) c][(size_t) (from + s)] : 0.0;
                    y[(size_t) i] = w[(size_t) i] * v;
                }
                std::fill (pr.begin(), pr.end(), 1.0); std::fill (pi_.begin(), pi_.end(), 0.0);
                auto* a = f.at (k, c);
                for (int h = 0; h < harmonics; ++h)
                {
                    double re[4] {}, im[4] {};
                    double* __restrict p = pr.data(); double* __restrict q = pi_.data();
                    const double* __restrict zr_ = zr.data(); const double* __restrict zi_ = zi.data(); const double* __restrict y_ = y.data();
                    int i = 0;
                    for (; i + 4 <= len; i += 4)
                        for (int j = 0; j < 4; ++j)
                        {
                            const double r = p[i + j] * zr_[i + j] - q[i + j] * zi_[i + j], m = p[i + j] * zi_[i + j] + q[i + j] * zr_[i + j];
                            p[i + j] = r; q[i + j] = m;
                            re[j] += y_[i + j] * r; im[j] += y_[i + j] * m;
                        }
                    for (; i < len; ++i) { const double r = p[i] * zr_[i] - q[i] * zi_[i], m = p[i] * zi_[i] + q[i] * zr_[i]; p[i] = r; q[i] = m; re[0] += y_[i] * r; im[0] += y_[i] * m; }
                    a[h] += cd (re[0] + re[1] + re[2] + re[3], im[0] + im[1] + im[2] + im[3]) * (2.0 / sum);
                }
            }
        }

        /** Adds `gain` times the harmonics of channel c to `to`, from sample a to z. Between two frames each goes from the one's to the other's. */
        static void lay (const Frames& f, int c, const std::vector<double>& turn, std::vector<double>& to, double gain, int a, int z)
        {
            std::vector<double> zr ((size_t) f.hop), zi ((size_t) f.hop), pr ((size_t) f.hop), pi_ ((size_t) f.hop), sum ((size_t) f.hop);
            for (int k = 0; k + 1 < f.count; ++k)
            {
                const int s = k * f.hop, count = juce::jmin (f.hop, (int) turn.size() - s);
                if (count <= 0 || s + count <= a || s >= z) continue;
                for (int i = 0; i < count; ++i) { zr[(size_t) i] = std::cos (turn[(size_t) (s + i)]); zi[(size_t) i] = std::sin (turn[(size_t) (s + i)]); }
                std::fill (pr.begin(), pr.end(), 1.0); std::fill (pi_.begin(), pi_.end(), 0.0); std::fill (sum.begin(), sum.end(), 0.0);
                const auto *u = f.at (k, c), *v = f.at (k + 1, c);
                double* __restrict p = pr.data(); double* __restrict q = pi_.data(); double* __restrict o = sum.data();
                const double* __restrict zr_ = zr.data(); const double* __restrict zi_ = zi.data();
                const double part = 1.0 / f.hop;
                for (int h = 0; h < f.most; ++h)
                {
                    const double r0 = u[h].real(), i0 = u[h].imag(), dr = (v[h].real() - r0) * part, di = (v[h].imag() - i0) * part;
                    for (int i = 0; i < count; ++i)
                    {
                        const double r = p[i] * zr_[i] - q[i] * zi_[i], m = p[i] * zi_[i] + q[i] * zr_[i];
                        p[i] = r; q[i] = m;
                        o[i] += (r0 + dr * i) * r - (i0 + di * i) * m;
                    }
                }
                for (int i = 0; i < count; ++i) if (s + i >= a && s + i < z) to[(size_t) (s + i)] += gain * sum[(size_t) i];
            }
        }
    };
}

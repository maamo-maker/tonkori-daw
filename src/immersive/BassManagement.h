#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

/*  Tonkori Immersive, phase 6 (Build 54; docs/DESIGN-IMMERSIVE.md): bass management.

    Each managed speaker is split at the crossover by a 4th-order Linkwitz-Riley pair (two 2nd-order Butterworth
    sections in a row, each way): the speaker keeps the highs, and the lows go to the sub (the layout's LFE channel; with
    two, as in 22.2, each side's to its own and the centre's half to each). The LFE channel's own content joins them at
    its LFE gain. The low and high bands of a Linkwitz-Riley pair sum to an all-pass, so a speaker and the sub together
    are flat in level through the crossover.

    configure() runs on the message thread and allocates; process() runs on the audio thread and does not. */

namespace tonkori::immersive::bass
{
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

        /** 2nd-order Butterworth (Q = 1/sqrt 2), bilinear, prewarped to fc. */
        static Biquad butterworth (bool highpass, double fc, double fs)
        {
            const double pi = 3.14159265358979323846;
            const double w = 2.0 * pi * fc / fs, cw = std::cos (w), alpha = std::sin (w) / (2.0 * 0.70710678118654752);
            const double a0 = 1.0 + alpha;
            Biquad q;
            if (highpass) { q.b0 = (1.0 + cw) / 2.0; q.b1 = -(1.0 + cw); q.b2 = (1.0 + cw) / 2.0; }
            else          { q.b0 = (1.0 - cw) / 2.0; q.b1 = 1.0 - cw;    q.b2 = (1.0 - cw) / 2.0; }
            q.b0 /= a0; q.b1 /= a0; q.b2 /= a0;
            q.a1 = -2.0 * cw / a0;
            q.a2 = (1.0 - alpha) / a0;
            return q;
        }

        /** |H| at frequency f. */
        double magnitude (double f, double fs) const
        {
            const double pi = 3.14159265358979323846, w = 2.0 * pi * f / fs;
            const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
            const double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i;
            const double dr = 1.0 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
            return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
        }
    };

    /** Transposed direct form II state. */
    struct State
    {
        double z1 = 0, z2 = 0;
        double run (const Biquad& q, double x)
        {
            const double y = q.b0 * x + z1;
            z1 = q.b1 * x - q.a1 * y + z2;
            z2 = q.b2 * x - q.a2 * y;
            return y;
        }
    };

    class BassManager
    {
    public:
        static constexpr int chunk = 1024;

        /** `lfe`: the sub channels; `route[c]`: channel c's low band to each sub (empty: c is not managed). */
        void configure (int channelCount, const std::vector<int>& lfeChannels, const std::vector<std::vector<double>>& route, double crossoverHz, double sampleRate, double lfeGain)
        {
            n = channelCount;
            lfe = lfeChannels;
            routes = route;
            routes.resize ((size_t) n);
            lowpass = Biquad::butterworth (false, crossoverHz, sampleRate);
            highpass = Biquad::butterworth (true, crossoverHz, sampleRate);
            lfeLevel = lfeGain;
            states.assign ((size_t) n * 4, State());
            sums.assign (lfe.size(), std::vector<double> ((size_t) chunk, 0.0));
            active = ! lfe.empty();
        }

        bool isActive() const { return active; }
        void reset() { for (auto& s : states) s = State(); }

        /** In place, on the layout's channels. */
        template<typename SampleType>   // the engine's 64-bit block (main line, 16 Dec), or a 32-bit one
        void process (SampleType* const* ch, int numSamples)
        {
            if (! active) return;
            for (int start = 0; start < numSamples; start += chunk)
            {
                const int len = std::min (chunk, numSamples - start);
                for (auto& s : sums) std::fill (s.begin(), s.begin() + len, 0.0);
                for (int c = 0; c < n; ++c)
                {
                    const auto& r = routes[(size_t) c];
                    if (r.empty()) continue;
                    SampleType* x = ch[c] + start;
                    State* st = states.data() + (size_t) c * 4;
                    for (int i = 0; i < len; ++i)
                    {
                        const double in = (double) x[i];
                        const double low = st[1].run (lowpass, st[0].run (lowpass, in));
                        const double high = st[3].run (highpass, st[2].run (highpass, in));
                        x[i] = (SampleType) high;
                        for (size_t k = 0; k < lfe.size() && k < r.size(); ++k) if (r[k] != 0.0) sums[k][(size_t) i] += r[k] * low;
                    }
                }
                for (size_t k = 0; k < lfe.size(); ++k)
                {
                    SampleType* s = ch[lfe[k]] + start;
                    for (int i = 0; i < len; ++i) s[i] = (SampleType) (lfeLevel * (double) s[i] + sums[k][(size_t) i]);
                }
            }
        }

        const Biquad& low() const  { return lowpass; }
        const Biquad& high() const { return highpass; }

    private:
        int n = 0;
        bool active = false;
        std::vector<int> lfe;
        std::vector<std::vector<double>> routes, sums;
        std::vector<State> states;
        Biquad lowpass, highpass;
        double lfeLevel = 1.0;
    };
}

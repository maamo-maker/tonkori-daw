#pragma once

#include "PointSourcePanner.h"
#include "Layouts.h"
#include "HoaDesign.h"

/*  Tonkori Immersive, phase 9 (Build 55; docs/DESIGN-IMMERSIVE.md): ambisonics to third order.

    ambiX throughout: ACN channel order, SN3D normalisation, no Condon-Shortley phase, ADM directions (azimuth positive
    to the left). Encoding gives a direction's spherical harmonics. Decoding to a speaker layout is BS.2127's HOA path
    (section 8): an AllRAD decoder, the layout's point-source panner (phase 2) sampled at the 5200 virtual speakers of
    EAR's spherical design, normalised to unit mean power over the sphere, LFE silent. After Build 55, as EAR's options:
    maxRE weighting (off by default, as EAR; applied before the mean-power normalisation, so EAR's maxRE_scale choices
    make no difference), and a decoder for any set of components, as a mixed-order file holds (designed for exactly the
    components present, as EAR designs for the orders and degrees it is given).

    Ported from EAR's ear/core/hoa.py and scenebased/design.py (BSD-3-Clause-Clear, Copyright (c) 2018 British
    Broadcasting Corporation and EBU) and libear's src/hoa (Apache-2.0, Copyright 2019 The libear Authors).

    A Decoder is designed off the audio thread (it allocates); process() never allocates. */

namespace tonkori::immersive::ambi
{
    enum class Norm { sn3d, n3d, fuma };
    constexpr int maxOrder = 3;

    inline int channelsForOrder (int order) { return (order + 1) * (order + 1); }
    /** The order whose full sphere has `channels` channels, or -1. */
    inline int orderForChannels (int channels)
    {
        for (int n = 0; n <= 7; ++n) if (channelsForOrder (n) == channels) return n;
        return -1;
    }
    inline void acnToDegree (int acn, int& n, int& m)
    {
        n = (int) std::sqrt ((double) acn);
        while ((n + 1) * (n + 1) <= acn) ++n;
        while (n * n > acn) --n;
        m = acn - n * n - n;
    }
    inline int acn (int n, int m) { return n * n + n + m; }

    inline double factorial (int k) { double f = 1; for (int i = 2; i <= k; ++i) f *= i; return f; }

    /** FuMa's weight against SN3D, to third order (EAR's norm_FuMa). */
    inline double fumaWeight (int n, int absM)
    {
        if (n == 0) return 1.0 / std::sqrt (2.0);
        if (n == 1) return 1.0;
        if (n == 2) return absM == 0 ? 1.0 : 2.0 / std::sqrt (3.0);
        if (n == 3)
        {
            if (absM == 0) return 1.0;
            if (absM == 1) return std::sqrt (45.0 / 32.0);
            if (absM == 2) return 3.0 / std::sqrt (5.0);
            return std::sqrt (8.0 / 5.0);
        }
        return 1.0;
    }

    /** The normalisation of order n, degree |m| (EAR's norm_SN3D, norm_N3D and norm_FuMa). */
    inline double normalisation (int n, int absM, Norm norm)
    {
        const double sn3d = std::sqrt (factorial (n - absM) / factorial (n + absM));
        if (norm == Norm::n3d) return std::sqrt (2.0 * n + 1.0) * sn3d;
        if (norm == Norm::fuma) return sn3d * fumaWeight (n, absM);
        return sn3d;
    }

    /** P_n^m(x) without the Condon-Shortley phase. */
    inline double legendre (int n, int m, double x)
    {
        const double s = std::sqrt (std::max (0.0, 1.0 - x * x));
        double pmm = 1.0;
        for (int i = 1; i <= m; ++i) pmm *= (2.0 * i - 1.0) * s;
        if (n == m) return pmm;
        double pm1 = x * (2.0 * m + 1.0) * pmm;
        if (n == m + 1) return pm1;
        double pn = 0;
        for (int k = m + 2; k <= n; ++k)
        {
            pn = ((2.0 * k - 1.0) * x * pm1 - (k + m - 1.0) * pmm) / (k - m);
            pmm = pm1; pm1 = pn;
        }
        return pn;
    }

    /** EAR's sph_harm: Y_n^m at azimuth and elevation in radians (ADM convention). */
    inline double sphericalHarmonic (int n, int m, double az, double el, Norm norm)
    {
        const int a = std::abs (m);
        double scale = 1.0;
        if (m > 0) scale = std::sqrt (2.0) * std::cos (m * az);
        else if (m < 0) scale = -std::sqrt (2.0) * std::sin (m * az);
        return normalisation (n, a, norm) * legendre (n, a, std::sin (el)) * scale;
    }

    /** ambiX gains (ACN, SN3D) for a source at azimuth and elevation in degrees, into out[channelsForOrder (order)]. */
    inline void encode (double azDeg, double elDeg, int order, double* out)
    {
        const double az = render::radians (azDeg), el = render::radians (elDeg);
        for (int c = 0; c < channelsForOrder (order); ++c)
        {
            int n, m;
            acnToDegree (c, n, m);
            out[c] = sphericalHarmonic (n, m, az, el, Norm::sn3d);
        }
    }

    //==============================================================================
    /** The Legendre polynomial P_n (x). */
    inline double legendreP (int n, double x)
    {
        double p0 = 1.0, p1 = x;
        if (n == 0) return p0;
        for (int k = 2; k <= n; ++k) { const double p2 = ((2.0 * k - 1.0) * x * p1 - (k - 1.0) * p0) / k; p0 = p1; p1 = p2; }
        return p1;
    }

    /** maxRE weights for orders 0 to maxOrder: EAR's ApproxMaxRECoefficients (Zotter and Frank, 2012), P_n (r_E) with
        r_E = cos (137.9 degrees / (N + 1.51)). */
    inline std::vector<double> maxReWeights (int maxOrder)
    {
        const double rE = std::cos (juce::degreesToRadians (137.9 / (maxOrder + 1.51)));
        std::vector<double> w ((size_t) maxOrder + 1);
        for (int n = 0; n <= maxOrder; ++n) w[(size_t) n] = legendreP (n, rE);
        return w;
    }

    /** The ACN channels of every component to an order (0, 1, ... (order + 1)^2 - 1). */
    inline std::vector<int> fullSet (int order)
    {
        std::vector<int> v ((size_t) channelsForOrder (std::clamp (order, 0, maxOrder)));
        for (size_t c = 0; c < v.size(); ++c) v[c] = (int) c;
        return v;
    }

    /** The components a FuMa .amb of this many channels holds, as ACN channels in the file's order: the full orders (4, 9,
        16) and the mixed ones the .amb convention names by their count (3 W X Y; 5 W X Y U V; 6 W X Y Z U V; 7 W X Y U V
        P Q; 8 W X Y Z U V P Q; 11 W X Y Z R S T U V P Q). Empty for any other count. */
    inline std::vector<int> fumaMixedSet (int channels)
    {
        switch (channels)
        {
            case 3:  return { 0, 3, 1 };
            case 4:  return { 0, 3, 1, 2 };
            case 5:  return { 0, 3, 1, 8, 4 };
            case 6:  return { 0, 3, 1, 2, 8, 4 };
            case 7:  return { 0, 3, 1, 8, 4, 15, 9 };
            case 8:  return { 0, 3, 1, 2, 8, 4, 15, 9 };
            case 9:  return { 0, 3, 1, 2, 6, 7, 5, 8, 4 };
            case 11: return { 0, 3, 1, 2, 6, 7, 5, 8, 4, 15, 9 };
            case 16: return { 0, 3, 1, 2, 6, 7, 5, 8, 4, 12, 13, 11, 14, 10, 15, 9 };
            default: return {};
        }
    }

    struct DecoderOptions
    {
        bool maxRE = false;           // EAR's default: off
    };

    //==============================================================================
    class Decoder
    {
    public:
        Decoder (const Layout& layout, int order, Norm norm = Norm::sn3d, DecoderOptions options = {})
            : Decoder (layout, fullSet (order), norm, options) {}

        /** A decoder for the components `acn` (ACN channels, each at most third order), its inputs in that order. */
        Decoder (const Layout& layout, const std::vector<int>& acn, Norm norm = Norm::sn3d, DecoderOptions options = {})
            : outs (layout.channels()), ins ((int) acn.size()), set (acn)
        {
            for (auto& a : set) a = std::clamp (a, 0, channelsForOrder (maxOrder) - 1);
            matrixData.assign ((size_t) (outs * ins), 0.0);
            std::vector<render::ChannelPosition> chans;
            std::vector<int> index;
            for (int i = 0; i < outs; ++i)
            {
                const auto& s = layout.speakers[(size_t) i];
                if (s.lfe) continue;
                chans.push_back ({ s.label, s.azimuth, s.elevation, s.azimuth, s.elevation });
                index.push_back (i);
            }
            const int l = (int) chans.size();
            if (l == 0) return;
            render::PointSourcePanner psp;
            psp.configure (chans, layout.bs2051 == "0+2+0");

            // the design's virtual speakers, their panning gains (G_virt) and harmonics
            const int k = design::points;
            std::vector<double> az ((size_t) k), el ((size_t) k), gv ((size_t) (l * k), 0.0);
            std::vector<double> scratch ((size_t) psp.scratchSize() + 8), g ((size_t) l);
            for (int p = 0; p < k; ++p)
            {
                const double phi = design::phiTheta[p][0], theta = design::phiTheta[p][1];
                const render::V3 v { std::sin (theta) * std::cos (phi), std::sin (theta) * std::sin (phi), std::cos (theta) };
                az[(size_t) p] = -std::atan2 (v.x, v.y);
                el[(size_t) p] = std::atan2 (v.z, std::hypot (v.x, v.y));
                if (! psp.handle (v, g.data(), scratch.data())) std::fill (g.begin(), g.end(), 0.0);
                for (int o = 0; o < l; ++o) gv[(size_t) (o * k + p)] = g[(size_t) o];
            }
            std::vector<int> ns ((size_t) ins), ms ((size_t) ins);
            int topOrder = 0;
            for (int c = 0; c < ins; ++c) { acnToDegree (set[(size_t) c], ns[(size_t) c], ms[(size_t) c]); topOrder = std::max (topOrder, ns[(size_t) c]); }
            std::vector<double> yN3d ((size_t) (ins * k)), yNorm ((size_t) (ins * k));
            for (int c = 0; c < ins; ++c)
                for (int p = 0; p < k; ++p)
                {
                    const double base = sphericalHarmonic (ns[(size_t) c], ms[(size_t) c], az[(size_t) p], el[(size_t) p], Norm::n3d);
                    yN3d[(size_t) (c * k + p)] = base;
                    yNorm[(size_t) (c * k + p)] = base / normalisation (ns[(size_t) c], std::abs (ms[(size_t) c]), Norm::n3d) * normalisation (ns[(size_t) c], std::abs (ms[(size_t) c]), norm);
                }

            // AllRAD: D = G_virt . Y_virt^T / k, scaled so that ||D . Y_virt|| = sqrt (k), then to the input's normalisation
            std::vector<double> d ((size_t) (l * ins), 0.0);
            for (int o = 0; o < l; ++o)
                for (int c = 0; c < ins; ++c)
                {
                    double s = 0;
                    for (int p = 0; p < k; ++p) s += gv[(size_t) (o * k + p)] * yN3d[(size_t) (c * k + p)];
                    d[(size_t) (o * ins + c)] = s / k;
                }
            auto frobenius = [&] (const std::vector<double>& y)
            {
                double sum = 0;
                for (int o = 0; o < l; ++o)
                    for (int p = 0; p < k; ++p)
                    {
                        double v = 0;
                        for (int c = 0; c < ins; ++c) v += d[(size_t) (o * ins + c)] * y[(size_t) (c * k + p)];
                        sum += v * v;
                    }
                return sum;
            };
            const double scale = std::sqrt ((double) k) / std::sqrt (frobenius (yN3d));
            for (int o = 0; o < l; ++o)
                for (int c = 0; c < ins; ++c)
                {
                    const int a = std::abs (ms[(size_t) c]);
                    d[(size_t) (o * ins + c)] *= scale * normalisation (ns[(size_t) c], a, Norm::n3d) / normalisation (ns[(size_t) c], a, norm);
                }
            // maxRE: each order weighted by P_n (r_E), before the mean-power normalisation (EAR's order)
            if (options.maxRE)
            {
                const auto w = maxReWeights (topOrder);
                for (int o = 0; o < l; ++o)
                    for (int c = 0; c < ins; ++c) d[(size_t) (o * ins + c)] *= w[(size_t) ns[(size_t) c]];
            }
            // unit mean power over the sphere, for this normalisation
            const double meanPower = frobenius (yNorm) / k;
            const double norm2 = meanPower > 0 ? 1.0 / std::sqrt (meanPower) : 0.0;
            for (int o = 0; o < l; ++o)
                for (int c = 0; c < ins; ++c) matrixData[(size_t) (index[(size_t) o] * ins + c)] = d[(size_t) (o * ins + c)] * norm2;
        }

        int outputs() const { return outs; }
        int inputs() const  { return ins; }
        /** The ACN channel each input is. */
        const std::vector<int>& components() const { return set; }
        double gain (int out, int in) const { return matrixData[(size_t) (out * ins + in)]; }

        /** Adds the decoded inputs (inputs() channels) into the 64-bit speaker bus (outputs() channels). No allocation. */
        template <typename SampleType>   // 64-bit components (main line, 16 Dec) or 32-bit
        void process (const SampleType* const* in, int numSamples, double* const* bus) const
        {
            for (int o = 0; o < outs; ++o)
            {
                const double* row = matrixData.data() + (size_t) (o * ins);
                double* out = bus[o];
                for (int c = 0; c < ins; ++c)
                {
                    const double g = row[c];
                    if (g == 0.0) continue;
                    const SampleType* x = in[c];
                    for (int i = 0; i < numSamples; ++i) out[i] += g * (double) x[i];
                }
            }
        }

    private:
        int outs = 0, ins = 0;
        std::vector<int> set;
        std::vector<double> matrixData;
    };

    //==============================================================================
    /** FuMa's channel order (W X Y Z R S T U V K L M N O P Q): the ACN channel of each FuMa channel. */
    inline int acnOfFuma (int fumaChannel)
    {
        static const int table[16] { 0, 3, 1, 2, 6, 7, 5, 8, 4, 12, 13, 11, 14, 10, 15, 9 };
        return table[fumaChannel];
    }

    /** FuMa channels (full sphere to third order) to ambiX, in place. */
    inline void fumaToAmbix (juce::AudioBuffer<float>& b)
    {
        const int ch = b.getNumChannels();
        juce::AudioBuffer<float> copy;
        copy.makeCopyOf (b);                                // (a copy of a buffer that borrows its audio would borrow it too)
        for (int k = 0; k < ch; ++k)
        {
            int n, m;
            const int a = acnOfFuma (k);
            acnToDegree (a, n, m);
            b.copyFrom (a, 0, copy, k, 0, b.getNumSamples());
            b.applyGain (a, 0, b.getNumSamples(), (float) (1.0 / fumaWeight (n, std::abs (m))));
        }
    }

    /** ambiX channels to FuMa (to third order), in place. */
    inline void ambixToFuma (juce::AudioBuffer<float>& b)
    {
        const int ch = b.getNumChannels();
        juce::AudioBuffer<float> copy;
        copy.makeCopyOf (b);                                // (a copy of a buffer that borrows its audio would borrow it too)
        for (int k = 0; k < ch; ++k)
        {
            int n, m;
            const int a = acnOfFuma (k);
            acnToDegree (a, n, m);
            b.copyFrom (k, 0, copy, a, 0, b.getNumSamples());
            b.applyGain (k, 0, b.getNumSamples(), (float) fumaWeight (n, std::abs (m)));
        }
    }
}

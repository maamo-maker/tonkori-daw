#pragma once

#include <JuceHeader.h>

/*  Word-length reduction (redithering), as used at the end of a master and when exporting to
    16 or 24 bit.

    Quantise to the target grid with TPDF dither (two independent uniform sources, 2 LSB peak to
    peak: no noise modulation, no distortion) and, optionally, error-feedback noise shaping that
    moves the requantisation noise to where hearing is least sensitive:
        Flat      plain TPDF
        Gentle    first-order (noise rises 6 dB/oct; the safest for further processing)
        Moderate  3-tap psychoacoustic (Lipshitz, Vanderkooy, Wannamaker E-weighted)
        Strong    9-tap psychoacoustic (Wannamaker F-weighted)
    The shaping filters are designed for 44.1 / 48 kHz. Auto-black mutes the dither while the
    input is digital silence, so fades end in true zeros. Output values are exactly on the
    target grid (a 16-bit result written as 16-bit is bit-exact). */

namespace tonkori::dither
{
    enum class Shape { none, flat, gentle, moderate, strong, rectangular };

    inline juce::StringArray shapeNames()
    {
        return { "None (truncate)", "TPDF flat", "Noise-shaped: gentle", "Noise-shaped: moderate", "Noise-shaped: strong", "Rectangular (RPDF)" };
    }

    class Quantiser
    {
    public:
        void prepare (int channels, int bits, Shape s, bool autoBlack = true, juce::uint32 seed = 0x1234567u)
        {
            numCh = juce::jlimit (1, 64, channels);
            shape = s;
            black = autoBlack;
            setBits (bits);
            err.assign ((size_t) numCh, {});
            silentRun.assign ((size_t) numCh, blackAfter + 1);     // a stream starts silent: zeros stay zeros from the first sample
            rng.assign ((size_t) numCh, 0u);
            for (int c = 0; c < numCh; ++c) rng[(size_t) c] = seed + 0x9e3779b9u * (juce::uint32) (c + 1);   // one stream per channel: any block size gives the same result
            static const double e3[] { 1.623, -0.982, 0.109 };
            static const double f9[] { 2.412, -3.370, 3.937, -4.174, 3.353, -2.205, 1.281, -0.569, 0.0847 };
            static const double g1[] { 1.0 };
            taps.clear();
            if (s == Shape::gentle) taps.assign (std::begin (g1), std::end (g1));
            if (s == Shape::moderate) taps.assign (std::begin (e3), std::end (e3));
            if (s == Shape::strong) taps.assign (std::begin (f9), std::end (f9));
        }

        /** As just prepared, nothing allocated (the engine's reset, group 224): the error held, the silence count and
            each channel's noise stream from its seed again. */
        void reset (juce::uint32 seed = 0x1234567u) noexcept
        {
            for (auto& e : err) e.fill (0.0);
            std::fill (silentRun.begin(), silentRun.end(), blackAfter + 1);
            for (size_t c = 0; c < rng.size(); ++c) rng[c] = seed + 0x9e3779b9u * (juce::uint32) (c + 1);
        }

        void setBits (int bits)
        {
            wordBits = juce::jlimit (2, 32, bits);
            q = std::ldexp (1.0, -(wordBits - 1));      // LSB size, full scale = 1.0
            maxPos = 1.0 - q;
        }

        int bits() const { return wordBits; }

        /** Quantises in place: the noise shaping in 64-bit, on a 64-bit block or a 32-bit one. */
        template<typename SampleType>
        void process (juce::AudioBuffer<SampleType>& b)
        {
            const int n = b.getNumSamples(), ch = juce::jmin (numCh, b.getNumChannels());
            for (int c = 0; c < ch; ++c)
            {
                auto* d = b.getWritePointer (c);
                for (int i = 0; i < n; ++i) d[i] = (SampleType) quantise (c, (double) d[i]);
            }
        }

        inline double quantise (int c, double x) noexcept
        {
            if (wordBits >= 32) return x;
            auto& e = err[(size_t) c];
            if (black)
            {
                if (x == 0.0) { if (++silentRun[(size_t) c] > blackAfter) { e.fill (0.0); return 0.0; } }
                else silentRun[(size_t) c] = 0;
            }
            // error feedback: subtract the filtered past errors
            double fb = 0;
            for (size_t k = 0; k < taps.size(); ++k) fb += taps[k] * e[k];
            const double v = x - fb;
            double d = 0;
            switch (shape)
            {
                case Shape::none: break;
                case Shape::rectangular: d = (uniform (c) - 0.5) * q; break;
                default: { const double u1 = uniform (c), u2 = uniform (c); d = (u1 - u2) * q; break; }   // TPDF, +-1 LSB
            }
            double y = std::floor ((v + d) / q + 0.5) * q;
            y = juce::jlimit (-1.0, maxPos, y);
            // the error the shaping filter feeds back (requantisation error, dither excluded)
            if (! taps.empty())
            {
                for (size_t k = taps.size() - 1; k > 0; --k) e[k] = e[k - 1];
                e[0] = y - v;
            }
            return y;
        }

    private:
        static constexpr int blackAfter = 64;     // zero samples in a row before auto-black mutes the dither
        int numCh = 2, wordBits = 24;
        double q = 1.0 / 8388608.0, maxPos = 1.0;
        Shape shape = Shape::flat;
        bool black = true;
        std::vector<double> taps;
        std::vector<std::array<double, 9>> err;
        std::vector<int> silentRun;
        std::vector<juce::uint32> rng;

        inline double uniform (int c) noexcept
        {
            // xorshift32: fast, good enough for dither, repeatable
            auto& r = rng[(size_t) c];
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            return (r >> 8) * (1.0 / 16777216.0);
        }
    };

    /** Converts a 32-bit float file into the target word length with the chosen dither. */
    inline bool requantiseFile (const juce::File& in, const juce::File& out, int bits, Shape s, juce::AudioFormatManager& fm,
                                std::function<bool (double)> progress = {})
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (in));
        if (r == nullptr) return false;
        out.deleteFile();
        auto os = out.createOutputStream();
        if (os == nullptr) return false;
        juce::WavAudioFormat wav;
        auto meta = r->metadataValues;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), r->sampleRate, r->numChannels, bits, meta, 0));
        if (w == nullptr) return false;
        os.release();
        Quantiser qz;
        qz.prepare ((int) r->numChannels, bits, s);
        const int block = 65536;
        juce::AudioBuffer<float> buf ((int) r->numChannels, block);
        for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block)
        {
            const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
            r->read (&buf, 0, n, pos, true, true);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), n);
            qz.process (view);
            w->writeFromAudioSampleBuffer (view, 0, n);
            if (progress && ! progress ((double) (pos + n) / (double) juce::jmax ((juce::int64) 1, r->lengthInSamples))) return false;
        }
        return true;
    }
}

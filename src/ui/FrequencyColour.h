#pragma once
// The colours of what is sounding, for everything in Tonkori that shows sound: the waveforms, the Spectral Editor, the plug-ins'
// spectra, bands and histories, the goniometers, the meter bridge. One palette, eight regions of pitch: blue for sub-bass, magenta
// for bass, red for lows, orange for low mids, then yellow, green and cyan, up to white for air. (The idea is Comparisonics Corp.'s;
// their US patent 6,184,898 expired in 2018.)

#include <JuceHeader.h>
#include "Theme.h"

namespace tonkori::ui::spectral
{
    constexpr int numBands = 8;
    inline const std::array<double, numBands + 1>& bandEdges()
    {
        static const std::array<double, numBands + 1> e { 20, 60, 150, 400, 1000, 2500, 6000, 12000, 22000 };
        return e;
    }

    /** What a moment of sound is made of. */
    struct Segment
    {
        std::array<uint8_t, numBands> band {};    // dB + 100, clamped 0..120
        uint8_t level = 0;                        // RMS dB + 100
        uint8_t flatness = 0;                     // 0 tonal ... 255 noise
    };

    inline juce::Colour lerpPalette (const std::vector<juce::Colour>& p, double pos)
    {
        pos = juce::jlimit (0.0, (double) p.size() - 1.0, pos);
        const int i = (int) pos;
        if (i >= (int) p.size() - 1) return p.back();
        return p[(size_t) i].interpolatedWith (p[(size_t) i + 1], (float) (pos - i));
    }

    /** The eight regions' colours, from sub-bass to air. */
    inline const std::vector<juce::Colour>& regionColours()
    {
        static const std::vector<juce::Colour> palette {
            juce::Colour (0xff3a5cff), juce::Colour (0xffc048e0), juce::Colour (0xffe8383c), juce::Colour (0xffff8a24),
            juce::Colour (0xfff2dc3a), juce::Colour (0xff4ed268), juce::Colour (0xff42d4e6), juce::Colour (0xffeef0ff) };
        return palette;
    }

    /** Where a pitch lies among them: 0 in the middle of the lowest region, 7 in the middle of the highest, and between two of them
        in between. A tone alone has this colour on a waveform too. */
    inline double regionOfPitch (double hz)
    {
        const auto& e = bandEdges();
        auto middle = [&e] (int b) { return 0.5 * (std::log2 (e[(size_t) b]) + std::log2 (e[(size_t) b + 1])); };
        const double at = std::log2 (juce::jmax (1.0, hz));
        for (int b = 0; b + 1 < numBands; ++b)
            if (at < middle (b + 1)) return juce::jmax (0.0, b + (at - middle (b)) / (middle (b + 1) - middle (b)));
        return numBands - 1.0;
    }
    inline juce::Colour colourOfPitch (double hz) { return lerpPalette (regionColours(), regionOfPitch (hz)); }

    /** Weighted position (0 = lowest band, 7 = highest) of the region carrying the energy. */
    inline double spectralPosition (const Segment& s)
    {
        int maxDb = 0;
        for (auto b : s.band) maxDb = juce::jmax (maxDb, (int) b);
        double w = 0, sum = 0;
        for (int b = 0; b < numBands; ++b)
        {
            // only the regions within 24 dB of the loudest one: the dominant part sets the colour
            const double weight = juce::jmax (0, (int) s.band[(size_t) b] - (maxDb - 24));
            w += weight * weight;
            sum += weight * weight * b;
        }
        return w > 0 ? sum / w : 0.0;
    }

    /** Takes 2048 samples apart into the eight regions. (Its own to each thread that uses it.) */
    class Measurer
    {
    public:
        static constexpr int fftOrder = 11, size = 1 << fftOrder;

        Measurer() { for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (size - 1)); }

        void setRate (double fs)
        {
            if (fs == rate) return;
            rate = fs;
            for (int b = 0; b <= numBands; ++b) binEdge[(size_t) b] = juce::jlimit (1, size / 2, (int) std::round (bandEdges()[(size_t) b] * size / fs));
        }

        /** at (i): the i-th of the 2048 samples, the oldest first. */
        template <typename SampleAt>
        Segment measure (SampleAt&& at)
        {
            double energy = 0;
            for (int i = 0; i < size; ++i)
            {
                const float v = at (i);
                energy += (double) v * v;
                data[(size_t) i] = v * window[(size_t) i];
            }
            std::fill (data.begin() + size, data.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (data.data());

            Segment seg;
            for (int b = 0; b < numBands; ++b)
            {
                double e = 0;
                for (int k = binEdge[(size_t) b]; k < binEdge[(size_t) b + 1]; ++k) e += (double) data[(size_t) k] * data[(size_t) k];
                const double db = 10.0 * std::log10 (e * 4.0 / ((double) size * size) + 1e-12);
                seg.band[(size_t) b] = (uint8_t) juce::jlimit (0, 120, (int) std::round (db + 100.0));
            }
            const double rmsDb = 10.0 * std::log10 (energy / size + 1e-12);
            seg.level = (uint8_t) juce::jlimit (0, 120, (int) std::round (rmsDb + 100.0));

            // spectral flatness between the 150 Hz and 6 kHz band edges
            double logSum = 0, linSum = 0;
            int n = 0;
            for (int k = binEdge[2]; k < binEdge[6]; ++k)
            {
                const double m = (double) data[(size_t) k] + 1e-9;
                logSum += std::log (m); linSum += m; ++n;
            }
            const double flat = n > 0 ? std::exp (logSum / n) / (linSum / n) : 1.0;
            seg.flatness = (uint8_t) juce::jlimit (0, 255, (int) std::round (flat * 255.0));
            return seg;
        }

    private:
        double rate = 0.0;
        std::array<int, numBands + 1> binEdge {};
        std::array<float, (size_t) size> window {};
        std::array<float, (size_t) size * 2> data {};
        juce::dsp::FFT fft { fftOrder };
    };

    /** Listens for a moving display: which region carries what is sounding now, gliding from one to the next. -1 in silence. */
    class Ear
    {
    public:
        template <typename SampleAt>
        double hear (double rate, SampleAt&& at)
        {
            measurer.setRate (rate > 0 ? rate : 48000.0);
            const auto s = measurer.measure (at);
            if (s.level < 30) return last = -1.0;
            const double now = spectralPosition (s);
            return last = last < 0.0 ? now : last + (now - last) * 0.5;
        }
        double heard() const { return last; }

    private:
        Measurer measurer;
        double last = -1.0;
    };

    //==============================================================================
    /** View > Waveform Colours > In Spectra, Meters and Plug-ins Too: whether they are drawn in these colours. (The waveforms' own
        choice, and the Spectral Editor's, are theirs.) */
    inline std::atomic<bool>& inSpectra() { static std::atomic<bool> on { true }; return on; }

    /** A region's colour, or a pitch's, moved in lightness only as far as it must be to stand out from this ground: exactly as far, so
        that one runs into the next without a step (colours::inkOn goes by steps, which show as stripes along an axis). */
    inline juce::Colour regionOn (double region, juce::Colour ground, float contrast = 3.0f)
    {
        const auto hue = lerpPalette (regionColours(), region);
        if (contrastRatio (hue, ground) >= contrast) return hue;
        const auto end = contrastRatio (ground, juce::Colours::black) > contrastRatio (ground, juce::Colours::white) ? juce::Colours::black : juce::Colours::white;
        float a = 0.0f, b = 1.0f;
        for (int i = 0; i < 9; ++i) { const float m = 0.5f * (a + b); if (contrastRatio (hue.interpolatedWith (end, m), ground) < contrast) a = m; else b = m; }
        return hue.interpolatedWith (end, b);
    }
    inline juce::Colour pitchOn (double hz, juce::Colour ground, float contrast = 3.0f)      { return regionOn (regionOfPitch (hz), ground, contrast); }

    /** The regions' colours on a ground, an eighth of a region apart, worked out once for each ground: a waveform is drawn in hundreds of
        strips, and an arrangement in hundreds of waveforms. (The interface's thread.) */
    class Inks
    {
    public:
        static constexpr int steps = 8;
        using Row = std::array<juce::Colour, (size_t) ((numBands - 1) * steps + 1)>;

        const Row& on (juce::Colour ground, float contrast)
        {
            const auto key = std::pair (ground.getARGB(), contrast);
            if (const auto i = rows.find (key); i != rows.end()) return i->second;
            if (rows.size() >= 256) rows.clear();
            auto& r = rows[key];
            for (size_t i = 0; i < r.size(); ++i) r[i] = regionOn ((double) i / steps, ground, contrast);
            return r;
        }
        static juce::Colour at (const Row& r, double region) { return r[(size_t) juce::jlimit (0, (int) r.size() - 1, juce::roundToInt (region * steps))]; }

    private:
        std::map<std::pair<juce::uint32, float>, Row> rows;
    };

    /** The colours along a pitch axis that runs from x0 to x1; hzAt (u): the pitch at u of the way (0 to 1). */
    template <typename HzAt>
    juce::ColourGradient along (float x0, float x1, HzAt&& hzAt, juce::Colour ground, float alpha, float contrast = 3.0f)
    {
        juce::ColourGradient g;
        g.point1 = { x0, 0.0f }; g.point2 = { x1, 0.0f }; g.isRadial = false;
        constexpr int stops = 32;
        for (int i = 0; i <= stops; ++i) g.addColour ((double) i / stops, pitchOn (hzAt ((double) i / stops), ground, contrast).withAlpha (alpha));
        return g;
    }
    /** The usual axis: from lo to hi in equal octaves. */
    inline juce::ColourGradient octaves (float x0, float x1, double lo, double hi, juce::Colour ground, float alpha, float contrast = 3.0f)
    {
        return along (x0, x1, [lo, hi] (double u) { return lo * std::pow (hi / lo, u); }, ground, alpha, contrast);
    }

    /** What lies under a line on such an axis, in the colours of its pitches; and in the plain ink given, with them switched off. */
    inline void fillUnder (juce::Graphics& g, const juce::Path& p, const juce::ColourGradient& hues, juce::Colour plain)
    {
        if (inSpectra()) g.setGradientFill (hues); else g.setColour (plain);
        g.fillPath (p);
    }

    /** The key: a thin line of the colours along the foot of the axis. */
    inline void key (juce::Graphics& g, juce::Rectangle<float> strip, const juce::ColourGradient& hues)
    {
        if (! inSpectra()) return;
        g.setGradientFill (hues);
        g.fillRect (strip);
    }
}

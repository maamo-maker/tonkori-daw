#pragma once

#include "FxUI.h"
#include "../engine/Meters.h"

/*  Shared metering for the Tonkori meters: a multichannel core (every channel gets the VU, PPM
    and RMS ballistics of engine/Meters.h, sample and true peak), a scope ring for one channel
    pair with its correlation, and the displays (bars on any scale with peak hold and scale
    marks, goniometer, correlation bar). */

namespace tonkori::fx
{
    namespace tm = tonkori::meters;

    class MultiMeter
    {
    public:
        static constexpr int maxCh = 16;

        void prepare (double rate, int channels)
        {
            numCh = juce::jlimit (1, maxCh, channels);
            scopeRate.store (rate);
            for (auto& c : ch) c.prepare (rate);
            for (auto& t : tp) t.prepare();
            kCorr = 1.0 - std::exp (-1.0 / (0.3 * rate));
            lr = ll = rr = 0;
        }

        std::atomic<int> pairA { 0 }, pairB { 1 };

        template<typename SampleType>   // the engine's 64-bit block (main line, 16 Dec), or a 32-bit one
        void process (const juce::AudioBuffer<SampleType>& b)
        {
            const int n = b.getNumSamples(), nc = juce::jmin (numCh, b.getNumChannels());
            channelCount.store (nc);
            const int a = juce::jlimit (0, nc - 1, pairA.load()), bb = juce::jlimit (0, nc - 1, pairB.load());
            for (int c = 0; c < nc; ++c)
            {
                const SampleType* d = b.getReadPointer (c);
                float pk = 0, tpk = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float x = (float) d[i];      // the ballistics drive a display
                    pk = juce::jmax (pk, ch[(size_t) c].tick (x));
                    tpk = juce::jmax (tpk, tp[(size_t) c].tick (x));
                }
                atomicMax (peak[(size_t) c], pk);
                atomicMax (truePk[(size_t) c], juce::jmax (pk, tpk));
                vu[(size_t) c].store ((float) ch[(size_t) c].vu());
                ppmI[(size_t) c].store ((float) ch[(size_t) c].ppmI());
                ppmII[(size_t) c].store ((float) ch[(size_t) c].ppmII());
                rms[(size_t) c].store ((float) ch[(size_t) c].rms());
            }
            const SampleType* L = b.getReadPointer (a);
            const SampleType* R = b.getReadPointer (bb);
            int w = scopeWrite.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                lr += ((double) L[i] * R[i] - lr) * kCorr;
                ll += ((double) L[i] * L[i] - ll) * kCorr;
                rr += ((double) R[i] * R[i] - rr) * kCorr;
                scopeL[(size_t) w].store ((float) L[i], std::memory_order_relaxed); scopeR[(size_t) w].store ((float) R[i], std::memory_order_relaxed);
                w = (w + 1) & (scopeSize - 1);
            }
            scopeWrite.store (w, std::memory_order_release);
            const double den = std::sqrt (ll * rr);
            correlation.store (den > 1e-12 ? (float) juce::jlimit (-1.0, 1.0, lr / den) : 0.0f);
        }

        // UI side ---------------------------------------------------------------------
        std::array<std::atomic<float>, maxCh> peak {}, truePk {}, vu {}, ppmI {}, ppmII {}, rms {};
        std::atomic<float> correlation { 0 };
        std::atomic<int> channelCount { 2 };
        static constexpr int scopeSize = 8192;
        std::array<std::atomic<float>, scopeSize> scopeL {}, scopeR {};     // read by the panel while the audio thread writes (relaxed: plain loads and stores)
        std::atomic<int> scopeWrite { 0 };
        std::atomic<double> scopeRate { 48000.0 };

        /** dB on a scale (sine-peak equivalent), peaks taken since the last call. */
        float readDb (tm::Scale s, int c)
        {
            auto db = [] (float v) { return juce::Decibels::gainToDecibels (v, -120.0f); };
            switch (s)
            {
                case tm::Scale::digitalPeak: return db (peak[(size_t) c].exchange (0.0f));
                case tm::Scale::truePeak:    return db (truePk[(size_t) c].exchange (0.0f));
                case tm::Scale::vu:          return db (vu[(size_t) c].load());
                case tm::Scale::ppmTypeI: case tm::Scale::ppmNordic: return db (ppmI[(size_t) c].load());
                case tm::Scale::ppmBbc: case tm::Scale::ppmEbu:      return db (ppmII[(size_t) c].load());
                default:                     return db (rms[(size_t) c].load());
            }
        }

    private:
        int numCh = 2;
        std::array<tm::ChannelMeter, maxCh> ch;
        std::array<tm::TruePeak, maxCh> tp;
        double kCorr = 0, lr = 0, ll = 0, rr = 0;

        static void atomicMax (std::atomic<float>& a, float v) noexcept
        {
            float cur = a.load (std::memory_order_relaxed);
            while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
        }
    };

    //==============================================================================
    /** Vertical bars, one per channel, with a dB scale on the left, peak hold and colour zones. */
    class BarMeters : public juce::Component
    {
    public:
        float minDb = -60.0f, maxDb = 6.0f;
        float warnDb = -9.0f, overDb = 0.0f;       // colour changes
        float markDb = 1000.0f;                     // nominal mark (drawn if inside)
        juce::StringArray labels;
        juce::String unit = "dBFS";
        bool showScale = true;

        /** values in dB; holds are drawn as lines. */
        void set (const std::vector<float>& v, const std::vector<float>& holds, const std::vector<float>& second = {})
        {
            values = v; holdValues = holds; secondary = second;
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            auto scale = r.removeFromLeft (showScale ? 34.0f : 2.0f);
            g.setFont (mono (9.0f));
            const float range = maxDb - minDb;
            const float step = range > 50 ? 6.0f : (range > 24 ? 3.0f : 1.0f);
            // (six points above the top of the scale: its number is as tall as the others)
            constexpr float head = 6.0f;
            auto yFor = [&] (float db) { return r.getBottom() - 14 - (r.getHeight() - 14 - head) * juce::jlimit (0.0f, 1.0f, (db - minDb) / range); };
            for (float d = std::ceil (minDb / step) * step; d <= maxDb + 0.01f; d += step)
            {
                const float y = yFor (d);
                g.setColour (col::textFaint);
                if (showScale) g.drawText (tonkori::numbers::upTo (d, 1), juce::Rectangle<float> (scale.getX(), y - 6, 30, 12), juce::Justification::centredRight);
                g.setColour (col::line.withAlpha (0.35f));
                g.drawHorizontalLine (juce::roundToInt (y), r.getX(), r.getRight());
            }
            const int n = (int) values.size();
            if (n == 0) return;
            const float gap = 3.0f, w = (r.getWidth() - gap * (n - 1)) / n;
            for (int c = 0; c < n; ++c)
            {
                auto b = juce::Rectangle<float> (r.getX() + c * (w + gap), r.getY() + head, w, r.getHeight() - 14 - head);
                g.setColour (col::bg);
                g.fillRect (b);
                const float v = values[(size_t) c];
                const float top = yFor (v);
                // zones
                auto fillZone = [&] (float from, float to, juce::Colour cc)
                {
                    const float y1 = yFor (juce::jmin (v, to)), y0 = yFor (from);
                    if (v > from) { g.setColour (cc); g.fillRect (b.getX(), y1, b.getWidth(), y0 - y1); }
                };
                fillZone (minDb, warnDb, col::play.withAlpha (0.85f));
                fillZone (warnDb, overDb, col::warn.withAlpha (0.9f));
                fillZone (overDb, maxDb, col::record);
                juce::ignoreUnused (top);
                if (c < (int) secondary.size() && secondary[(size_t) c] > minDb)
                {
                    const float y2 = yFor (secondary[(size_t) c]);
                    g.setColour (juce::Colours::white.withAlpha (0.85f));
                    g.fillRect (b.getX() + b.getWidth() * 0.3f, y2 - 1.0f, b.getWidth() * 0.4f, 2.0f);
                }
                if (c < (int) holdValues.size() && holdValues[(size_t) c] > minDb)
                {
                    const float yh = yFor (holdValues[(size_t) c]);
                    g.setColour (holdValues[(size_t) c] >= overDb ? col::record : col::text);
                    g.fillRect (b.getX(), yh - 1.0f, b.getWidth(), 2.0f);
                }
                if (markDb > minDb && markDb < maxDb)
                {
                    g.setColour (col::accent.withAlpha (0.8f));
                    g.drawHorizontalLine (juce::roundToInt (yFor (markDb)), b.getX(), b.getRight());
                }
                g.setColour (col::textDim);
                g.setFont (font (10.0f));
                g.drawText (c < labels.size() ? labels[c] : juce::String (c + 1), juce::Rectangle<float> (b.getX(), r.getBottom() - 13, b.getWidth(), 12), juce::Justification::centred);
            }
        }

    private:
        std::vector<float> values, holdValues, secondary;
    };

    /** Lissajous display of the scope pair (mid up), with persistence. */
    class Goniometer : public juce::Component
    {
    public:
        explicit Goniometer (MultiMeter& m) : meter (m) {}
        bool lines = false;   // connect the points (interpolated look)
        int mode = 0;         // 0 = phase oscillo, 1 = stereo meter (polar density)

        void refresh()
        {
            const int w = meter.scopeWrite.load (std::memory_order_acquire);
            const int count = 2048;
            pts.clear();
            float peak = 1e-6f;
            for (int i = 0; i < count; ++i)
            {
                const int k = (w - count + i) & (MultiMeter::scopeSize - 1);
                const float l = meter.scopeL[(size_t) k].load (std::memory_order_relaxed), r = meter.scopeR[(size_t) k].load (std::memory_order_relaxed);
                pts.push_back ({ (r - l) * 0.70710678f, (l + r) * 0.70710678f });
                peak = juce::jmax (peak, std::abs (l), std::abs (r));
            }
            gainSmoothed = juce::jmax (peak, gainSmoothed * 0.97f);
            ear.hear (meter.scopeRate.load(), [&] (int i) { const int k = (w - spectral::Measurer::size + i) & (MultiMeter::scopeSize - 1); return 0.5f * (meter.scopeL[(size_t) k].load (std::memory_order_relaxed) + meter.scopeR[(size_t) k].load (std::memory_order_relaxed)); });
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::bg.darker (0.2f));
            g.fillRoundedRectangle (r, 5.0f);
            const auto c = r.getCentre();
            const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.46f;
            g.setColour (col::line);
            g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.0f);
            g.drawLine (c.x, c.y - rad, c.x, c.y + rad, 0.6f);
            g.drawLine (c.x - rad, c.y, c.x + rad, c.y, 0.6f);
            g.drawLine (c.x - rad * 0.707f, c.y - rad * 0.707f, c.x + rad * 0.707f, c.y + rad * 0.707f, 0.5f);
            g.drawLine (c.x + rad * 0.707f, c.y - rad * 0.707f, c.x - rad * 0.707f, c.y + rad * 0.707f, 0.5f);
            g.setColour (col::textFaint);
            g.setFont (font (10.0f));
            g.drawText ("M", juce::Rectangle<float> (c.x - 8, c.y - rad - 14, 16, 12), juce::Justification::centred);
            g.drawText ("L", juce::Rectangle<float> (c.x - rad * 0.74f - 14, c.y - rad * 0.74f - 12, 12, 12), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (c.x + rad * 0.74f + 2, c.y - rad * 0.74f - 12, 12, 12), juce::Justification::centred);
            g.drawText ("S", juce::Rectangle<float> (c.x + rad + 2, c.y - 6, 12, 12), juce::Justification::centred);

            const float sc = rad / juce::jmax (0.05f, gainSmoothed * 1.1f);
            // the trace in the colour of what is sounding
            const auto trace = spectral::inSpectra() && ear.heard() >= 0.0 ? spectral::regionOn (ear.heard(), col::bg.darker (0.2f)) : col::play;
            if (mode == 0)
            {
                if (lines)
                {
                    juce::Path p;
                    for (size_t i = 0; i < pts.size(); ++i)
                    {
                        const juce::Point<float> q (c.x + pts[i].x * sc, c.y - pts[i].y * sc);
                        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                    }
                    g.setColour (trace.withAlpha (0.55f));
                    g.strokePath (p, juce::PathStrokeType (0.8f));
                }
                else
                {
                    g.setColour (trace.withAlpha (0.6f));
                    for (auto& p : pts) g.fillRect (c.x + p.x * sc, c.y - p.y * sc, 1.5f, 1.5f);
                }
            }
            else
            {
                // stereo meter: direction histogram on the upper half circle, length = level
                std::array<float, 64> bins {};
                for (auto& p : pts)
                {
                    const float a = std::atan2 (p.x, std::abs (p.y) + 1e-9f);   // -pi/2..pi/2
                    const int b = juce::jlimit (0, 63, (int) ((a / juce::MathConstants<float>::pi + 0.5f) * 63.0f));
                    bins[(size_t) b] = juce::jmax (bins[(size_t) b], std::hypot (p.x, p.y));
                }
                juce::Path p;
                for (int b = 0; b < 64; ++b)
                {
                    const float a = ((float) b / 63.0f - 0.5f) * juce::MathConstants<float>::pi;
                    const float len = bins[(size_t) b] * sc;
                    const juce::Point<float> q (c.x + len * std::sin (a), c.y - len * std::cos (a));
                    if (b == 0) p.startNewSubPath (c); p.lineTo (q);
                }
                p.closeSubPath();
                g.setColour (trace.withAlpha (0.45f));
                g.fillPath (p);
            }
        }

    private:
        MultiMeter& meter;
        spectral::Ear ear;
        std::vector<juce::Point<float>> pts;
        float gainSmoothed = 0.1f;
    };

    /** Correlation: -1 .. +1 bar. */
    class CorrelationBar : public juce::Component
    {
    public:
        void set (float v) { value = v; repaint(); }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::bg);
            g.fillRoundedRectangle (r, 3.0f);
            const float cx = r.getCentreX();
            const float x = cx + value * r.getWidth() * 0.5f;
            g.setColour (value < 0 ? col::record : col::play);
            g.fillRect (juce::jmin (cx, x), r.getY() + 3, std::abs (x - cx), r.getHeight() - 6);
            g.setColour (col::textFaint);
            g.setFont (mono (9.0f));
            g.drawText ("-1", r.reduced (4, 0), juce::Justification::centredLeft);
            g.drawText ("+1", r.reduced (4, 0), juce::Justification::centredRight);
            plated (g, juce::String (value, 2), r, juce::Justification::centred, col::text, col::bg);
        }
    private:
        float value = 0;
    };

    inline juce::StringArray channelLabels (const juce::AudioChannelSet& set, int n)
    {
        juce::StringArray s;
        for (int i = 0; i < n; ++i)
        {
            const auto t = set.getTypeOfChannel (i);
            auto name = juce::AudioChannelSet::getAbbreviatedChannelTypeName (t);
            s.add (name.isNotEmpty() && name != "?" ? name : juce::String (i + 1));
        }
        if (n == 2) { s.set (0, "L"); s.set (1, "R"); }
        return s;
    }
}

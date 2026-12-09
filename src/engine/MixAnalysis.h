#pragma once

#include "Loudness.h"

/*  What a mix measures: loudness (BS.1770), true and sample peak, crest factor, how alike left
    and right are, and how the level sits across ten octaves. The figures the Assistant works
    from, in Local mode on this Mac and as numbers (never audio) for Claude. */

namespace tonkori::mix
{
    struct Figures
    {
        tonkori::loudness::Result loud {};
        double samplePeakDb = -200, rmsDb = -200, crestDb = 0, correlation = 0, seconds = 0, sampleRate = 0;
        std::array<double, 10> octaveDb {};          // RMS in dBFS of the octaves centred on 31.5 Hz ... 16 kHz
        bool complete = false;
    };

    inline const std::array<double, 10>& octaveCentres()
    {
        static const std::array<double, 10> c { 31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 };
        return c;
    }

    /** progress (0..1) returns false to stop: the result then has complete = false. */
    inline Figures analyse (const juce::File& file, juce::AudioFormatManager& fm, std::function<bool (double)> progress = {})
    {
        Figures f;
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0) return f;
        f.sampleRate = reader->sampleRate;
        f.seconds = (double) reader->lengthInSamples / reader->sampleRate;

        constexpr int order = 13, N = 1 << order, hop = N / 2;
        juce::dsp::FFT fft (order);
        std::vector<float> window ((size_t) N), frame ((size_t) (2 * N));
        double windowPower = 0;
        for (int i = 0; i < N; ++i) { window[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * juce::MathConstants<double>::pi * i / N); windowPower += window[(size_t) i] * window[(size_t) i]; }
        std::vector<double> power ((size_t) (N / 2 + 1), 0.0);
        const int channels = juce::jmin (2, (int) reader->numChannels);
        juce::AudioBuffer<float> block (2, N);
        double ll = 0, rr = 0, lr = 0, peak = 0;
        int frames = 0;

        for (juce::int64 at = 0; at < reader->lengthInSamples; at += hop)
        {
            if (progress && ! progress (0.5 * (double) at / (double) reader->lengthInSamples)) return f;
            const int n = (int) juce::jmin ((juce::int64) N, reader->lengthInSamples - at);
            block.clear();
            reader->read (&block, 0, n, at, true, true);
            if (channels == 1) block.copyFrom (1, 0, block, 0, 0, n);
            const float* L = block.getReadPointer (0); const float* R = block.getReadPointer (1);
            const int count = (int) juce::jmin ((juce::int64) hop, reader->lengthInSamples - at);        // each sample counted once
            for (int i = 0; i < count; ++i)
            {
                ll += (double) L[i] * L[i]; rr += (double) R[i] * R[i]; lr += (double) L[i] * R[i];
                peak = juce::jmax (peak, (double) std::abs (L[i]), (double) std::abs (R[i]));
            }
            // the spectrum of each side, summed as power
            for (int c = 0; c < 2; ++c)
            {
                const float* s = block.getReadPointer (c);
                std::fill (frame.begin(), frame.end(), 0.0f);
                for (int i = 0; i < N; ++i) frame[(size_t) i] = s[i] * window[(size_t) i];
                fft.performFrequencyOnlyForwardTransform (frame.data());
                for (int k = 0; k <= N / 2; ++k) power[(size_t) k] += 0.5 * (double) frame[(size_t) k] * frame[(size_t) k];      // the mean of the two sides
            }
            ++frames;
        }
        if (frames == 0) return f;

        const double total = (double) reader->lengthInSamples;
        f.samplePeakDb = juce::Decibels::gainToDecibels (peak, -200.0);
        f.rmsDb = 10.0 * std::log10 (juce::jmax (1.0e-20, 0.5 * (ll + rr) / total));
        f.crestDb = f.samplePeakDb - f.rmsDb;
        f.correlation = ll > 0 && rr > 0 ? lr / std::sqrt (ll * rr) : 0.0;
        const double binHz = reader->sampleRate / N, scale = 2.0 / (windowPower * N * frames);       // one-sided, per frame
        for (size_t b = 0; b < 10; ++b)
        {
            const double lo = octaveCentres()[b] / std::sqrt (2.0), hi = octaveCentres()[b] * std::sqrt (2.0);
            double sum = 0;
            for (int k = juce::jmax (1, (int) std::ceil (lo / binHz)); k <= N / 2 && k * binHz < hi; ++k) sum += power[(size_t) k];
            f.octaveDb[b] = 10.0 * std::log10 (juce::jmax (1.0e-20, sum * scale));
        }
        reader.reset();
        f.loud = tonkori::loudness::analyse (file, fm, [&] (double p) { return ! progress || progress (0.5 + 0.5 * p); });
        f.complete = f.loud.complete;
        return f;
    }

    inline juce::var toVar (const Figures& f)
    {
        auto r1 = [] (double v) { return std::isfinite (v) ? std::round (v * 10.0) / 10.0 : -200.0; };
        juce::Array<juce::var> octaves;
        for (size_t b = 0; b < 10; ++b)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("centre_hz", octaveCentres()[b]); o->setProperty ("rms_dbfs", r1 (f.octaveDb[b]));
            octaves.add (juce::var (o));
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("seconds", r1 (f.seconds));
        o->setProperty ("integrated_lufs", r1 (f.loud.integrated)); o->setProperty ("short_term_max_lufs", r1 (f.loud.shortTermMax));
        o->setProperty ("momentary_max_lufs", r1 (f.loud.momentaryMax)); o->setProperty ("loudness_range_lu", r1 (f.loud.lra));
        o->setProperty ("true_peak_dbtp", r1 (f.loud.truePeakDb)); o->setProperty ("sample_peak_dbfs", r1 (f.samplePeakDb));
        o->setProperty ("rms_dbfs", r1 (f.rmsDb)); o->setProperty ("crest_db", r1 (f.crestDb));
        o->setProperty ("left_right_correlation", std::round (f.correlation * 100.0) / 100.0);
        o->setProperty ("octaves", juce::var (octaves));
        return juce::var (o);
    }

    inline juce::String describe (const Figures& f, const juce::String& what)
    {
        auto d = [] (double v) { return std::isfinite (v) && v > -150.0 ? juce::String (v, 1) : juce::String ("--"); };
        juce::String s;
        s << "Measured " << what << " (" << juce::String (f.seconds, 1) << " s)\n"
          << "Loudness: " << d (f.loud.integrated) << " LUFS integrated, " << d (f.loud.shortTermMax) << " short-term max, range " << d (f.loud.lra) << " LU\n"
          << "Peaks: " << d (f.loud.truePeakDb) << " dBTP true, " << d (f.samplePeakDb) << " dBFS sample; crest " << d (f.crestDb) << " dB\n"
          << "Left and right: correlation " << juce::String (f.correlation, 2) << (f.correlation < 0.0 ? " (parts cancel in mono)" : f.correlation > 0.95 ? " (nearly mono)" : "") << "\n"
          << "By octave, against the loudest:";
        static const char* names[] { "31", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
        double top = -400.0;
        for (auto v : f.octaveDb) top = juce::jmax (top, v);
        for (size_t b = 0; b < 10; ++b) s << "  " << names[b] << " " << juce::String (juce::jmax (-99.0, f.octaveDb[b] - top), 1);
        return s;
    }
}

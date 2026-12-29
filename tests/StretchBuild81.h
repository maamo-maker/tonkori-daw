#pragma once

#include <JuceHeader.h>
#include "model/TempoWarp.h"
#include "model/TimePitch.h"

/*  Detect Tempo, the warp and the offline time and pitch as they were in Build 81, word for word: each with its whole clip in
    memory. Self-test group 242 holds what they give today, a stretch at a time, to these. Nothing in the app uses them. */
namespace build81
{
    struct Stft
    {
        int size = 0, hop = 0, numFrames = 0, bins = 0;
        double fs = 48000;
        std::vector<float> mag;   // numFrames x bins, linear magnitude

        float* frame (int f)             { return mag.data() + (size_t) f * (size_t) bins; }
        const float* frame (int f) const { return mag.data() + (size_t) f * (size_t) bins; }
        double binHz (double k) const    { return k * fs / size; }
        double frameTime (int f) const   { return ((double) f * hop + size * 0.5) / fs; }   // window centre

        Stft (const float* x, juce::int64 n, double sampleRate, int order, int hopSize)
            : size (1 << order), hop (hopSize), fs (sampleRate)
        {
            bins = size / 2 + 1;
            numFrames = n >= size ? (int) ((n - size) / hop + 1) : (n > 0 ? 1 : 0);
            mag.assign ((size_t) numFrames * (size_t) bins, 0.0f);
            juce::dsp::FFT fft (order);
            std::vector<float> win ((size_t) size), buf ((size_t) size * 2);
            for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
            for (int f = 0; f < numFrames; ++f)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                const auto s0 = (juce::int64) f * hop;
                for (int i = 0; i < size; ++i)
                    if (s0 + i < n) buf[(size_t) i] = x[s0 + i] * win[(size_t) i];
                fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                std::copy (buf.begin(), buf.begin() + bins, frame (f));
            }
        }
    };

    namespace tempo
    {
        using Marker = tonkori::tempo::Marker;
        namespace a2m = build81;
    struct Estimate { double bpm = 0, firstBeat = 0, confidence = 0; };

    /** Onset strength (positive spectral flux, local mean removed), one value per hop. */
    inline std::vector<float> onsetEnvelope (const float* x, juce::int64 n, double fs, int& hopOut)
    {
        const int order = fs > 60000 ? 12 : 11;
        const int hop = (1 << order) / 8;
        a2m::Stft s (x, n, fs, order, hop);
        std::vector<float> e ((size_t) s.numFrames, 0.0f);
        for (int f = 1; f < s.numFrames; ++f)
        {
            double sum = 0;
            for (int k = 1; k < s.bins; ++k) sum += juce::jmax (0.0, std::log1p (100.0 * s.frame (f)[k]) - std::log1p (100.0 * s.frame (f - 1)[k]));
            e[(size_t) f] = (float) sum;
        }
        // remove the slow average (about one second), keep the rises
        const int w = juce::jmax (4, (int) (fs / hop * 0.5));
        std::vector<float> out (e.size(), 0.0f);
        double run = 0;
        std::deque<float> win;
        for (size_t i = 0; i < e.size(); ++i)
        {
            win.push_back (e[i]); run += e[i];
            if ((int) win.size() > 2 * w) { run -= win.front(); win.pop_front(); }
            out[i] = juce::jmax (0.0f, e[i] - (float) (run / (double) win.size()));
        }
        hopOut = hop;
        return out;
    }

    /** Tempo (BPM) and the time of the first beat. Prefers 80-160 BPM (an octave choice when ambiguous). */
    inline Estimate detect (const float* x, juce::int64 n, double fs)
    {
        Estimate est;
        int hop = 256;
        const auto e = onsetEnvelope (x, n, fs, hop);
        const double frameRate = fs / hop;
        if (e.size() < 64) return est;

        // 1. coarse: autocorrelation over 60-200 BPM with a gentle preference for ~120
        auto acf = [&] (int lag)
        {
            double s = 0;
            for (size_t i = (size_t) lag; i < e.size(); ++i) s += (double) e[i] * e[i - (size_t) lag];
            return s / (double) (e.size() - (size_t) lag);
        };
        double bestScore = -1, bestBpm = 120;
        for (double bpm = 60; bpm <= 200; bpm += 0.5)
        {
            const double lag = frameRate * 60.0 / bpm;
            const int l0 = (int) std::floor (lag);
            const double fr = lag - l0;
            const double r = (1 - fr) * acf (l0) + fr * acf (l0 + 1);
            const double r2 = (1 - fr) * acf (2 * l0) + fr * acf (2 * l0 + 1);
            const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 0.8, 2.0));
            const double score = (r + 0.5 * r2) * prior;
            if (score > bestScore) { bestScore = score; bestBpm = bpm; }
        }

        // 2. fine: comb of pulses, period and phase, interpolating the envelope
        auto at = [&] (double frame)
        {
            if (frame < 0 || frame >= (double) e.size() - 1) return 0.0f;
            const int i = (int) frame;
            const float f = (float) (frame - i);
            return e[(size_t) i] * (1 - f) + e[(size_t) i + 1] * f;
        };
        double bestComb = -1, bestPeriod = 60.0 / bestBpm, bestPhase = 0;
        const double total = (double) e.size() / frameRate;
        for (double period = 60.0 / bestBpm * 0.97; period <= 60.0 / bestBpm * 1.03; period += 0.0002)
            for (double phase = 0; phase < period; phase += 0.004)
            {
                double s = 0; int k = 0;
                for (double t = phase; t < total; t += period, ++k) s += at (t * frameRate) + 0.5 * at (t * frameRate + 1) + 0.5 * at (t * frameRate - 1);
                s /= juce::jmax (1, k);
                if (s > bestComb) { bestComb = s; bestPeriod = period; bestPhase = phase; }
            }
        // envelope frames are indexed by window start; the flux peaks as an attack crosses
        // the window's rising slope, three quarters of a window in
        const double latency = (double) (hop * 8) * 0.75 / fs;
        est.bpm = 60.0 / bestPeriod;
        est.firstBeat = bestPhase + latency;
        while (est.firstBeat - bestPeriod >= 0) est.firstBeat -= bestPeriod;
        double mean = 0;
        for (auto v : e) mean += v;
        mean /= (double) e.size();
        est.confidence = mean > 0 ? juce::jlimit (0.0, 1.0, (bestComb / mean - 1.0) / 4.0) : 0.0;
        return est;
    }

    /** Offline Rubber Band render of a whole buffer through the markers (pins at both ends). */
    inline juce::AudioBuffer<float> renderWarp (const juce::AudioBuffer<float>& in, double fs, std::vector<Marker> m)
    {
        const int len = in.getNumSamples(), nch = juce::jmax (1, in.getNumChannels());
        const double dur = len / fs;
        // pin the ends where they are (relative to the nearest marker's shift)
        if (m.empty() || m.front().source > 1e-6) m.insert (m.begin(), { 0.0, m.empty() ? 0.0 : juce::jmax (0.0, m.front().target - m.front().source) });
        if (m.back().source < dur - 1e-6) m.push_back ({ dur, dur + (m.back().target - m.back().source) });
        const double outDur = juce::jmax (0.01, m.back().target);
        const int outLen = (int) std::round (outDur * fs);
        using RB = RubberBand::RubberBandStretcher;
        RB rb ((size_t) fs, (size_t) nch, RB::OptionProcessOffline | RB::OptionEngineFiner | RB::OptionChannelsTogether);
        rb.setExpectedInputDuration ((size_t) len);
        rb.setTimeRatio ((double) outLen / (double) len);
        std::map<size_t, size_t> keys;
        for (auto& x : m)
        {
            const auto a = (size_t) juce::jlimit (0, len, (int) std::round (x.source * fs));
            const auto b = (size_t) juce::jlimit (0, outLen, (int) std::round (x.target * fs));
            if (a > 0 && a < (size_t) len) keys[a] = b;
        }
        rb.setKeyFrameMap (keys);
        std::vector<const float*> ip ((size_t) nch);
        for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1));
        rb.study (ip.data(), (size_t) len, true);
        juce::AudioBuffer<float> out (nch, outLen + 32768);
        out.clear();
        int pos = 0;
        std::vector<float*> op ((size_t) nch);
        auto drain = [&]
        {
            for (int av = (int) rb.available(); av > 0; av = (int) rb.available())
            {
                const int k = juce::jmin (av, out.getNumSamples() - pos);
                if (k <= 0) { juce::AudioBuffer<float> sink (nch, av); std::vector<float*> sp ((size_t) nch); for (int c = 0; c < nch; ++c) sp[(size_t) c] = sink.getWritePointer (c); rb.retrieve (sp.data(), (size_t) av); continue; }
                for (int c = 0; c < nch; ++c) op[(size_t) c] = out.getWritePointer (c, pos);
                rb.retrieve (op.data(), (size_t) k);
                pos += k;
            }
        };
        for (int fed = 0; fed < len;)
        {
            const int want = juce::jlimit (1, len - fed, (int) std::max ((size_t) 1024, rb.getSamplesRequired()));
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            fed += want;
            rb.process (ip.data(), (size_t) want, fed >= len);
            drain();
        }
        for (int guard = 0; guard < 2000 && rb.available() >= 0; ++guard) { drain(); if (rb.available() == 0) juce::Thread::sleep (1); }
        out.setSize (nch, outLen, true);
        return out;
    }

    }
    namespace timepitch
    {
        using Settings = tonkori::timepitch::Settings;
        using RB = RubberBand::RubberBandStretcher;
        using tonkori::timepitch::optionsFor;
    /** Processes a whole buffer. progress (0..1) may return false to cancel. */
    inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, double fs, const Settings& s,
                                            std::function<bool (double)> progress = {})
    {
        const int len = in.getNumSamples(), nch = juce::jmax (1, in.getNumChannels());
        const int outLen = (int) std::round (len * s.stretch);
        RB rb ((size_t) fs, (size_t) nch, optionsFor (s));
        rb.setExpectedInputDuration ((size_t) len);
        rb.setTimeRatio (s.stretch);
        rb.setPitchScale (std::pow (2.0, s.semitones / 12.0));
        std::vector<const float*> ip ((size_t) nch);
        const int chunk = 16384;
        for (int fed = 0; fed < len; fed += chunk)
        {
            const int n = juce::jmin (chunk, len - fed);
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            rb.study (ip.data(), (size_t) n, fed + n >= len);
            if (progress && ! progress (0.3 * (fed + n) / juce::jmax (1, len))) return {};
        }
        juce::AudioBuffer<float> out (nch, outLen + 65536);
        out.clear();
        int pos = 0;
        std::vector<float*> op ((size_t) nch);
        auto drain = [&]
        {
            for (int av = (int) rb.available(); av > 0; av = (int) rb.available())
            {
                const int k = juce::jmin (av, out.getNumSamples() - pos);
                if (k <= 0)
                {
                    juce::AudioBuffer<float> sink (nch, av);
                    std::vector<float*> sp ((size_t) nch);
                    for (int c = 0; c < nch; ++c) sp[(size_t) c] = sink.getWritePointer (c);
                    rb.retrieve (sp.data(), (size_t) av);
                    continue;
                }
                for (int c = 0; c < nch; ++c) op[(size_t) c] = out.getWritePointer (c, pos);
                rb.retrieve (op.data(), (size_t) k);
                pos += k;
            }
        };
        for (int fed = 0; fed < len;)
        {
            const int want = juce::jlimit (1, len - fed, (int) std::max ((size_t) 4096, rb.getSamplesRequired()));
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            fed += want;
            rb.process (ip.data(), (size_t) want, fed >= len);
            drain();
            if (progress && ! progress (0.3 + 0.7 * fed / juce::jmax (1, len))) return {};
        }
        for (int guard = 0; guard < 4000; ++guard)
        {
            drain();
            if (rb.available() < 0) break;
            juce::Thread::sleep (1);
        }
        out.setSize (nch, outLen, true);
        return out;
    }
    }
}

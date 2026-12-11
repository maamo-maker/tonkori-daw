#pragma once
// Tonkori Immersive, phase 7 (Build 55, lane C): an ADM document rendered to a speaker layout, as BS.2127 renders a
// file, with phase 2's object renderer (ObjectRenderer.h) for the objects' gains. It exists to hold Tonkori's ADM to
// EAR's render of the same file (self-test group 76, within -80 dB RMS); the session's own render is the speaker bus.
//
// Objects, as EAR's InterpretObjectMetadata does: a block that starts where the last one ended ramps from that
// block's gains to its own over the whole block, or over its jumpPosition's interpolationLength (0: a step), then
// holds; a sample s plays in a span from start to end when ceil(start) <= s < ceil(end), in samples. Times are
// snapped to the sample they fall on first (EAR's are exact fractions; 0.2 s * 48 kHz is not exact in double).
// Beds: BS.2127's direct-speakers path (phase 3's DirectSpeakersMatrix, main line): the mapping rules for an ITU bed,
// then the speaker with the channel's label, the one inside its bounds, LFE to LFE1, and else the point-source panner.

#include "Adm.h"
#include "ObjectRenderer.h"
#include "DirectSpeakers.h"

namespace tonkori::immersive::adm
{
    inline juce::AudioBuffer<float> render (const Document& d, const juce::AudioBuffer<float>& tracks, const Layout& layout, double gainDb,
                                            juce::StringArray& remarks)
    {
        juce::ignoreUnused (remarks);                       // every bed channel has a place now (phase 3's rules)
        const int n = layout.channels(), frames = tracks.getNumSamples();
        const double fs = d.sampleRate, outGain = juce::Decibels::decibelsToGain (gainDb, -1000.0);
        std::vector<std::vector<double>> out ((size_t) n, std::vector<double> ((size_t) frames, 0.0));

        for (auto& bed : d.beds)
        {
            const render::DirectSpeakersMatrix m (bed.layout, layout);
            for (int i = 0; i < m.inputs() && i < (int) bed.tracks.size(); ++i)
            {
                if (bed.tracks[(size_t) i] >= tracks.getNumChannels()) continue;
                const float* in = tracks.getReadPointer (bed.tracks[(size_t) i]);
                for (int c = 0; c < n; ++c)
                {
                    const double g = m.gain (i, c);
                    if (g == 0.0) continue;
                    auto& o = out[(size_t) c];
                    for (int s = 0; s < frames; ++s) o[(size_t) s] += (double) in[s] * g;
                }
            }
        }

        render::ObjectRenderer renderer (layout);
        auto state = renderer.makeState();
        std::vector<double> from ((size_t) n, 0.0), to ((size_t) n, 0.0);
        auto samplesOf = [fs] (double t) { const double x = t * fs; return std::abs (x - std::round (x)) < 1e-6 ? std::round (x) : x; };
        auto firstAt = [] (double x) { return (int) std::ceil (x); };
        const double fileEnd = (double) frames / fs;
        for (auto& o : d.objects)
        {
            if (o.track >= tracks.getNumChannels()) continue;
            const float* in = tracks.getReadPointer (o.track);
            double lastEnd = -1;
            bool haveLast = false;
            for (auto& b : o.blocks)
            {
                const double start = b.rtime, end = b.duration > 0 ? b.rtime + b.duration : fileEnd;
                double target = start + (b.jump ? b.interpolationLength : end - start);
                const bool ramp = haveLast && std::abs (start - lastEnd) < 1e-9;
                if (! ramp) target = start;
                renderer.gains (b.meta, *state, to.data());
                const double s0 = samplesOf (start), s1 = samplesOf (target), s2 = samplesOf (end);
                if (s1 != s0)
                {
                    const int a = std::max (0, firstAt (s0)), z = std::min (frames, firstAt (s1));
                    for (int s = a; s < z; ++s)
                    {
                        const double p = ((double) s - s0) / (s1 - s0);
                        for (int c = 0; c < n; ++c) out[(size_t) c][(size_t) s] += in[s] * ((1.0 - p) * from[(size_t) c] + p * to[(size_t) c]);
                    }
                }
                const int a = std::max (0, firstAt (s1)), z = std::min (frames, firstAt (s2));
                for (int s = a; s < z; ++s)
                    for (int c = 0; c < n; ++c) out[(size_t) c][(size_t) s] += in[s] * to[(size_t) c];
                from = to;
                lastEnd = end;
                haveLast = true;
            }
        }

        juce::AudioBuffer<float> result (n, frames);
        for (int c = 0; c < n; ++c)
            for (int s = 0; s < frames; ++s) result.setSample (c, s, (float) (out[(size_t) c][(size_t) s] * outGain));
        return result;
    }
}

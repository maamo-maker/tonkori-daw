#pragma once

#include "Layouts.h"
#include "PointSourcePanner.h"

/*  Tonkori Immersive, phase 3 (Build 53; docs/DESIGN-IMMERSIVE.md): beds, BS.2127's direct-speakers path.

    A bed is a group of channels in a layout. Each of its channels goes to the output layout's speakers:
    - a bed in the output layout itself maps channel to channel (an identity, so a 7.1.4 bed on 7.1.4 is bit for bit);
    - otherwise each channel takes, in this order, the first that applies (BS.2127 section 8, as EAR has it):
        1. the mapping rules for an ITU input layout (M+090 to M+030 and M+110 at sqrt 1/2 each, and so on);
        2. the output speaker with the same label (and the same LFE-ness);
        3. the one output speaker at the channel's position, if exactly one is (within 1e-5);
        4. an LFE channel to LFE1 (or nowhere if the output has none);
        5. any other channel through the point-source panner, at its position.

    Ported from EAR's ear/core/direct_speakers/panner.py (BSD-3-Clause-Clear, Copyright (c) 2018 British Broadcasting
    Corporation and EBU), the mapping rules transcribed with their symmetric counterparts. Positions are the
    channels' nominal ones. Step 3 honours an ADM channel's bounds (Speaker::bounded: the speakers inside its azimuth,
    elevation and distance ranges, the closest one if several); Tonkori's own beds have no bounds. No screen edge lock.

    A matrix (bed channels by output channels) is built once per bed layout and output layout, off the audio thread;
    applying it is a multiply-add per channel pair, as for objects. */

namespace tonkori::immersive::render
{
    namespace directspeakers
    {
        struct Rule
        {
            const char* label;
            std::vector<std::pair<const char*, double>> gains;
            std::vector<const char*> inputs, outputs;          // empty: any
        };

        inline juce::String opposite (const juce::String& name)
        {
            if (name.endsWith ("000") || name.endsWith ("180")) return name;
            return name.contains ("+") ? name.replace ("+", "-") : name.replace ("-", "+");
        }

        inline const std::vector<Rule>& baseRules()
        {
            const double h = std::sqrt (0.5), t = std::sqrt (1.0 / 3.0), tt = std::sqrt (2.0 / 3.0), q = std::sqrt (0.25);
            static const std::vector<Rule> r {
                { "M+000", { { "M+000", 1.0 } } },
                { "M+000", { { "M+030", h }, { "M-030", h } } },
                { "M+060", { { "M+060", 1.0 } } },
                { "M+060", { { "M+030", tt }, { "M+110", t } } },
                { "M+060", { { "M+030", h }, { "M+090", h } } },
                { "M+060", { { "M+030", 1.0 } } },
                { "M+090", { { "M+090", 1.0 } } },
                { "M+090", { { "M+030", t }, { "M+110", tt } }, { "9+10+3" } },
                { "M+090", { { "M+030", h }, { "M+110", h } } },
                { "M+090", { { "M+030", h } } },
                { "M+110", { { "M+110", 1.0 } } },
                { "M+110", { { "M+135", 1.0 } } },
                { "M+110", { { "M+030", h } } },
                { "M+135", { { "M+135", 1.0 } } },
                { "M+135", { { "M+110", 1.0 } } },
                { "M+135", { { "M+030", h } } },
                { "M+180", { { "M+180", 1.0 } } },
                { "M+180", { { "M+135", h }, { "M-135", h } } },
                { "M+180", { { "M+110", h }, { "M-110", h } } },
                { "M+180", { { "M+030", q }, { "M-030", q } } },
                { "U+000", { { "U+000", 1.0 } } },
                { "U+000", { { "U+030", h }, { "U-030", h } } },
                { "U+000", { { "U+045", h }, { "U-045", h } } },
                { "U+000", { { "M+000", 1.0 } } },
                { "U+000", { { "M+030", h }, { "M-030", h } } },
                { "U+030", { { "U+030", 1.0 } } },
                { "U+030", { { "U+045", 1.0 } } },
                { "U+030", { { "M+030", 1.0 } } },
                { "U+045", { { "U+045", 1.0 } } },
                { "U+045", { { "U+030", 1.0 } } },
                { "U+045", { { "M+030", 1.0 } } },
                { "U+090", { { "U+090", 1.0 } } },
                { "U+090", { { "U+045", tt }, { "UH+180", t } }, { "9+10+3" } },
                { "U+090", { { "U+030", h }, { "U+110", h } } },
                { "U+090", { { "U+045", h }, { "U+135", h } } },
                { "U+090", { { "M+090", 1.0 } } },
                { "U+090", { { "U+030", h }, { "M+110", h } } },
                { "U+090", { { "M+030", h }, { "M+110", h } } },
                { "U+090", { { "M+030", h } } },
                { "U+110", { { "U+110", 1.0 } } },
                { "U+110", { { "U+135", 1.0 } } },
                { "U+110", { { "U+045", h }, { "UH+180", h } } },
                { "U+110", { { "M+110", 1.0 } } },
                { "U+110", { { "M+135", 1.0 } } },
                { "U+110", { { "M+030", h } } },
                { "U+135", { { "U+135", 1.0 } } },
                { "U+135", { { "U+110", 1.0 } } },
                { "U+135", { { "U+045", t }, { "UH+180", tt } }, { "9+10+3" } },
                { "U+135", { { "U+045", h }, { "UH+180", h } } },
                { "U+135", { { "M+135", 1.0 } } },
                { "U+135", { { "M+110", 1.0 } } },
                { "U+135", { { "M+030", h } } },
                { "U+180", { { "U+180", 1.0 } } },
                { "U+180", { { "UH+180", 1.0 } } },
                { "U+180", { { "U+135", h }, { "U-135", h } } },
                { "U+180", { { "U+110", h }, { "U-110", h } } },
                { "U+180", { { "M+135", h }, { "M-135", h } } },
                { "U+180", { { "M+110", h }, { "M-110", h } } },
                { "U+180", { { "M+030", q }, { "M-030", q } } },
                { "UH+180", { { "UH+180", 1.0 } } },
                { "UH+180", { { "U+180", 1.0 } } },
                { "UH+180", { { "U+135", h }, { "U-135", h } } },
                { "UH+180", { { "U+110", h }, { "U-110", h } } },
                { "UH+180", { { "M+135", h }, { "M-135", h } } },
                { "UH+180", { { "M+110", h }, { "M-110", h } } },
                { "UH+180", { { "M+030", q }, { "M-030", q } } },
                { "T+000", { { "T+000", 1.0 } } },
                { "T+000", { { "U+045", q }, { "U-045", q }, { "U+135", q }, { "U-135", q } } },
                { "T+000", { { "U+030", q }, { "U-030", q }, { "U+110", q }, { "U-110", q } } },
                { "T+000", { { "U+045", t }, { "U-045", t }, { "UH+180", t } } },
                { "T+000", { { "U+045", q }, { "U-045", q }, { "M+135", q }, { "M-135", q } } },
                { "T+000", { { "U+030", q }, { "U-030", q }, { "M+110", q }, { "M-110", q } } },
                { "T+000", { { "M+030", q }, { "M-030", q }, { "M+135", q }, { "M-135", q } } },
                { "T+000", { { "M+030", q }, { "M-030", q }, { "M+110", q }, { "M-110", q } } },
                { "T+000", { { "M+030", q }, { "M-030", q } } },
                { "B+000", { { "B+000", 1.0 } } },
                { "B+000", { { "M+000", 1.0 } } },
                { "B+000", { { "M+030", h }, { "M-030", h } } },
                { "B+045", { { "B+045", 1.0 } } },
                { "B+045", { { "M+030", 1.0 } } },
                { "LFE1", { { "LFE1", 1.0 } }, { "9+10+3", "3+7+0" }, { "9+10+3", "3+7+0" } },
                { "LFE2", { { "LFE2", 1.0 } }, { "9+10+3", "3+7+0" }, { "9+10+3", "3+7+0" } },
                { "LFE1", { { "LFE1", h } }, { "9+10+3", "3+7+0" } },
                { "LFE2", { { "LFE1", h } }, { "9+10+3", "3+7+0" } },
                { "LFE1", { { "LFE1", 1.0 } } },
            };
            return r;
        }

        /** EAR's rule list: each rule followed by its mirror image (+ and - swapped), unless that is the same rule. */
        struct ExpandedRule
        {
            juce::String label;
            std::vector<std::pair<juce::String, double>> gains;
            juce::StringArray inputs, outputs;
        };

        inline const std::vector<ExpandedRule>& rules()
        {
            static const std::vector<ExpandedRule> all = []
            {
                std::vector<ExpandedRule> out;
                for (auto& r : baseRules())
                {
                    ExpandedRule e;
                    e.label = r.label;
                    for (auto& g : r.gains) e.gains.push_back ({ g.first, g.second });
                    for (auto* i : r.inputs) e.inputs.add (i);
                    for (auto* o : r.outputs) e.outputs.add (o);
                    out.push_back (e);
                    ExpandedRule m = e;
                    m.label = opposite (e.label);
                    for (auto& g : m.gains) g.first = opposite (g.first);
                    auto sorted = [] (std::vector<std::pair<juce::String, double>> v) { std::sort (v.begin(), v.end()); return v; };
                    if (m.label != e.label || sorted (m.gains) != sorted (e.gains)) out.push_back (m);
                }
                return out;
            }();
            return all;
        }

        /** The ITU layouts EAR applies the rules to (its common-definition packs). */
        /** EAR's inside_angle_range: whether azimuth x is in the range anticlockwise from start to end, within tol. */
        inline bool insideAngleRange (double x, double start, double end, double tol)
        {
            while (end - 360.0 > start) end -= 360.0;
            while (end < start) end += 360.0;
            const double startTol = start - tol;
            while (x - 360.0 >= startTol) x -= 360.0;
            while (x < startTol) x += 360.0;
            return x <= end + tol;
        }

        inline bool isItuLayout (const juce::String& bs2051)
        {
            static const juce::StringArray itu { "0+1+0", "0+2+0", "0+5+0", "2+5+0", "4+5+0", "4+5+1", "3+7+0", "4+9+0", "9+10+3", "0+7+0", "4+7+0" };
            return itu.contains (bs2051);
        }
    }

    /** Gains from a bed layout's channels to an output layout's: rows are bed channels, columns output channels. */
    class DirectSpeakersMatrix
    {
    public:
        DirectSpeakersMatrix() = default;

        DirectSpeakersMatrix (const Layout& bed, const Layout& output) { configure (bed, output); }

        void configure (const Layout& bed, const Layout& output)
        {
            rows = bed.channels();
            cols = output.channels();
            gains.assign ((size_t) (rows * cols), 0.0);
            identity = bed.speakers.size() == output.speakers.size();
            for (size_t i = 0; identity && i < bed.speakers.size(); ++i)
                identity = bed.speakers[i].label == output.speakers[i].label && bed.speakers[i].lfe == output.speakers[i].lfe;
            if (identity) { for (int i = 0; i < rows; ++i) at (i, i) = 1.0; return; }

            // the point-source panner over the output's non-LFE speakers
            std::vector<ChannelPosition> chans;
            std::vector<int> outIndex;
            for (int i = 0; i < cols; ++i)
            {
                const auto& s = output.speakers[(size_t) i];
                if (s.lfe) continue;
                outIndex.push_back (i);
                chans.push_back ({ s.label, s.azimuth, s.elevation, s.azimuth, s.elevation });
            }
            PointSourcePanner psp;
            psp.configure (chans, output.bs2051 == "0+2+0");
            std::vector<double> pv ((size_t) std::max (1, (int) chans.size())), scratch ((size_t) psp.scratchSize() + 16);

            const bool itu = directspeakers::isItuLayout (bed.bs2051);
            for (int r = 0; r < rows; ++r)
            {
                const auto& ch = bed.speakers[(size_t) r];
                // 1. the mapping rules, for an ITU bed
                bool done = false;
                if (itu)
                    for (auto& rule : directspeakers::rules())
                    {
                        if (! rule.inputs.isEmpty() && ! rule.inputs.contains (bed.bs2051)) continue;
                        if (! rule.outputs.isEmpty() && ! rule.outputs.contains (output.bs2051)) continue;
                        if (rule.label != ch.label) continue;
                        bool all = true;
                        for (auto& g : rule.gains) all = all && output.indexOf (g.first) >= 0;
                        if (! all) continue;
                        for (auto& g : rule.gains) at (r, output.indexOf (g.first)) = g.second;
                        done = true;
                        break;
                    }
                if (done) continue;
                // 2. the speaker with its label
                if (const int i = output.indexOf (ch.label); i >= 0 && output.speakers[(size_t) i].lfe == ch.lfe) { at (r, i) = 1.0; continue; }
                // 3. the one speaker inside its bounds (its position, when it has none); the closest if several are
                {
                    const auto p = cart (ch.azimuth, ch.elevation, 1.0);
                    const double tol = 1e-5;
                    int closest = -1, within = 0;
                    double best = 1e30;
                    std::vector<double> dist;
                    for (int i = 0; i < cols; ++i)
                    {
                        const auto& s = output.speakers[(size_t) i];
                        const bool azOk = directspeakers::insideAngleRange (s.azimuth, ch.azMin(), ch.azMax(), tol) || std::abs (s.elevation) >= 90.0 - tol;
                        const bool elOk = s.elevation >= ch.elMin() - tol && s.elevation <= ch.elMax() + tol;
                        const bool distOk = s.distance >= ch.distMin() - tol && s.distance <= ch.distMax() + tol;
                        if (s.lfe != ch.lfe || ! azOk || ! elOk || ! distOk) continue;
                        const auto q = cart (s.azimuth, s.elevation, 1.0);
                        const double d = std::sqrt ((q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y) + (q.z - p.z) * (q.z - p.z));
                        dist.push_back (d);
                        if (d < best) { best = d; closest = i; }
                    }
                    for (auto d : dist) if (std::abs (d - best) < tol) ++within;
                    if (closest >= 0 && within == 1) { at (r, closest) = 1.0; continue; }
                }
                // 4. LFE to LFE1, or nowhere
                if (ch.lfe)
                {
                    if (const int i = output.indexOf ("LFE1"); i >= 0) at (r, i) = 1.0;
                    continue;
                }
                // 5. the point-source panner
                std::fill (pv.begin(), pv.end(), 0.0);
                if (! chans.empty() && psp.handle (cart (ch.azimuth, ch.elevation, 1.0), pv.data(), scratch.data()))
                    for (size_t k = 0; k < outIndex.size(); ++k) at (r, outIndex[k]) = pv[k];
            }
        }

        int inputs() const  { return rows; }
        int outputs() const { return cols; }
        bool isIdentity() const { return identity; }
        double gain (int in, int out) const { return gains[(size_t) (in * cols + out)]; }

        /** Adds the bed onto the 64-bit speaker bus: channel to channel when it is the output layout. */
        template<typename SampleType>
        void addTo (const SampleType* const* bed, int numSamples, double* const* bus) const
        {
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c)
                {
                    const double g = gain (r, c);
                    if (g == 0.0) continue;
                    double* o = bus[c];
                    const SampleType* in = bed[r];
                    if (g == 1.0) for (int i = 0; i < numSamples; ++i) o[i] += (double) in[i];
                    else for (int i = 0; i < numSamples; ++i) o[i] += (double) in[i] * g;
                }
        }

    private:
        int rows = 0, cols = 0;
        bool identity = false;
        std::vector<double> gains;
        double& at (int r, int c) { return gains[(size_t) (r * cols + c)]; }
    };
}

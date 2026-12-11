#pragma once

#include <juce_core/juce_core.h>
#include <memory>
#include "RenderGeometry.h"

/*  Tonkori Immersive, phase 2 (Build 53): BS.2127's point-source panner (section 6.1).

    Ported from EAR's ear/core/point_source.py (BSD-3-Clause-Clear, Copyright (c) 2018 British Broadcasting Corporation
    and EBU) and libear's src/common/point_source_panner.cpp (Apache-2.0, Copyright 2019 The libear Authors):

    - configure (off the audio thread; allocates): extra speakers fill the gaps in the upper and lower layers, virtual
      speakers go above and below, the convex hull of the nominal positions is cut into triplets (VBAP), quads and
      virtual n-gons; 0+2+0 pans as 0+5+0 with BS.775's downmix, as BS.2127 says.
    - handle (per block; never allocates): the region that holds the direction, its gains, the extra speakers mixed
      down, normalised.

    Tonkori's own addition: a layout BS.2127 cannot triangulate (one or two speakers, or speakers that do not enclose
    the listener) pans by direction, each speaker's gain (1 + cos angle)^2, power normalised. */

namespace tonkori::immersive::render
{
    struct ChannelPosition
    {
        juce::String label;
        double nominalAz = 0, nominalEl = 0;      // the layout's nominal positions (BS.2051's), which set the triangulation
        double realAz = 0, realEl = 0;            // where the speakers are, which set the gains
    };

    class PointSourcePanner
    {
    public:
        /** `channels`: the layout without its LFE channels. `stereo`: the layout is BS.2051's 0+2+0. */
        void configure (const std::vector<ChannelPosition>& channels, bool stereo)
        {
            numOut = (int) channels.size();
            regions.clear(); tris.clear(); quads.clear(); ngons.clear(); internalToOut.clear(); fallbackPositions.clear();
            mode = Mode::none;
            if (numOut == 0) return;

            if (stereo)
            {
                int l = -1, r = -1;
                for (int i = 0; i < numOut; ++i)
                {
                    if (channels[(size_t) i].label == "M+030") l = i;
                    if (channels[(size_t) i].label == "M-030") r = i;
                }
                if (l >= 0 && r >= 0)
                {
                    left = l; right = r;
                    inner = std::make_unique<PointSourcePanner>();
                    std::vector<ChannelPosition> five;
                    for (auto [label, az] : { std::pair<const char*, double> { "M+030", 30 }, { "M-030", -30 }, { "M+000", 0 }, { "M+110", 110 }, { "M-110", -110 } })
                        five.push_back ({ label, az, 0, az, 0 });
                    inner->configure (five, false);
                    mode = Mode::stereo;
                    return;
                }
            }
            if (configureFull (channels)) mode = Mode::full;
            else configureFallback (channels);
        }

        int numChannels() const      { return numOut; }
        bool isFallback() const      { return mode == Mode::fallback; }
        /** Doubles of scratch that handle needs. */
        int scratchSize() const      { return 2 * numInternal + 8 + (inner != nullptr ? inner->scratchSize() + 8 : 0); }

        /** The gains for direction `p` (any length) into `out` (numChannels()); false when no region holds it. */
        bool handle (const V3& p, double* out, double* scratch) const
        {
            switch (mode)
            {
                case Mode::full:     return handleFull (p, out, scratch);
                case Mode::stereo:   return handleStereo (p, out, scratch);
                case Mode::fallback: handleFallback (p, out); return true;
                case Mode::none:     return false;
            }
            return false;
        }

    private:
        enum class Mode { none, full, stereo, fallback };
        enum class Kind { triplet, quad, ngon };

        struct Triplet
        {
            int channels[3] {};
            double basis[9] {};      // inverse of the speaker matrix (rows: speakers)

            bool set (const V3& a, const V3& b, const V3& c)
            {
                const double m[9] { a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z };
                const double det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
                if (std::abs (det) < 1e-14) return false;
                const double id = 1.0 / det;
                basis[0] = (m[4] * m[8] - m[5] * m[7]) * id; basis[1] = (m[2] * m[7] - m[1] * m[8]) * id; basis[2] = (m[1] * m[5] - m[2] * m[4]) * id;
                basis[3] = (m[5] * m[6] - m[3] * m[8]) * id; basis[4] = (m[0] * m[8] - m[2] * m[6]) * id; basis[5] = (m[2] * m[3] - m[0] * m[5]) * id;
                basis[6] = (m[3] * m[7] - m[4] * m[6]) * id; basis[7] = (m[1] * m[6] - m[0] * m[7]) * id; basis[8] = (m[0] * m[4] - m[1] * m[3]) * id;
                return true;
            }

            /** pv (3) for p, or false. */
            bool handle (const V3& p, double* pv) const
            {
                for (int j = 0; j < 3; ++j) pv[j] = p.x * basis[j] + p.y * basis[3 + j] + p.z * basis[6 + j];
                const double epsilon = -1e-11;
                if (! (pv[0] >= epsilon && pv[1] >= epsilon && pv[2] >= epsilon)) return false;
                const double n = std::sqrt (pv[0] * pv[0] + pv[1] * pv[1] + pv[2] * pv[2]);
                for (int j = 0; j < 3; ++j) pv[j] = std::clamp (pv[j] / n, 0.0, 1.0);
                return true;
            }
        };

        struct Quad
        {
            int channels[4] {};
            int order[4] {};
            V3 positions[4];
            V3 polyX[3], polyY[3];

            static void panAxis (const V3* s, V3* poly)
            {
                const V3 &a = s[0], &b = s[1], &c = s[2], &d = s[3];
                poly[0] = cross (b - a, c - d);
                poly[1] = cross (a, c - d) + cross (b - a, d);
                poly[2] = cross (a, d);
            }

            static bool solve (const V3* poly, const V3& p, double& out)
            {
                const double A = dot (poly[0], p), B = dot (poly[1], p), C = dot (poly[2], p);
                double re[2], im[2];
                int count = 0;
                if (A == 0.0)
                {
                    if (B == 0.0) return false;
                    re[0] = -C / B; im[0] = 0; count = 1;
                }
                else
                {
                    const double disc = B * B - 4.0 * A * C;
                    if (disc >= 0)
                    {
                        const double s = std::sqrt (disc);
                        const double q = -0.5 * (B + (B >= 0 ? s : -s));
                        re[0] = q != 0 ? q / A : 0.0; im[0] = 0;
                        re[1] = q != 0 ? C / q : 0.0; im[1] = 0;
                    }
                    else
                    {
                        re[0] = re[1] = -B / (2.0 * A);
                        im[0] = std::sqrt (-disc) / (2.0 * std::abs (A)); im[1] = -im[0];
                    }
                    count = 2;
                }
                const double eps = 1e-10;
                for (int i = 0; i < count; ++i)
                    if (std::abs (im[i]) < eps && -eps < re[i] && re[i] < 1.0 + eps) { out = std::clamp (re[i], 0.0, 1.0); return true; }
                return false;
            }

            void set (const V3* pos)
            {
                for (int i = 0; i < 4; ++i) positions[i] = pos[i];
                ngonVertexOrder (positions, 4, order);
                V3 ordered[4], shifted[4];
                for (int i = 0; i < 4; ++i) ordered[i] = positions[order[i]];
                for (int i = 0; i < 4; ++i) shifted[i] = ordered[(i + 1) % 4];
                panAxis (ordered, polyX);
                panAxis (shifted, polyY);
            }

            bool handle (const V3& p, double* pv) const
            {
                double x = 0, y = 0;
                if (! solve (polyX, p, x) || ! solve (polyY, p, y)) return false;
                pv[order[0]] = (1 - x) * (1 - y);
                pv[order[1]] = x * (1 - y);
                pv[order[2]] = x * y;
                pv[order[3]] = (1 - x) * y;
                V3 v;
                for (int i = 0; i < 4; ++i) v = v + positions[i] * pv[i];
                if (dot (v, p) <= 0) return false;
                const double n = std::sqrt (pv[0] * pv[0] + pv[1] * pv[1] + pv[2] * pv[2] + pv[3] * pv[3]);
                for (int i = 0; i < 4; ++i) pv[i] /= n;
                return true;
            }
        };

        struct Ngon
        {
            std::vector<int> channels;            // internal channels of the real speakers
            std::vector<Triplet> triplets;        // local channels: 0..n-1 the real speakers (in `channels`' order), n the centre
            double centreDownmix = 0;

            bool handle (const V3& p, double* pv, double* local) const
            {
                const int n = (int) channels.size();
                for (const auto& t : triplets)
                {
                    double tv[3];
                    if (! t.handle (p, tv)) continue;
                    for (int i = 0; i <= n; ++i) local[i] = 0;
                    for (int k = 0; k < 3; ++k) local[t.channels[k]] = tv[k];
                    double s = 0;
                    for (int i = 0; i < n; ++i) { local[i] += local[n] * centreDownmix; s += local[i] * local[i]; }
                    s = std::sqrt (s);
                    for (int i = 0; i < n; ++i) pv[i] = local[i] / s;
                    return true;
                }
                return false;
            }
        };

        bool configureFull (std::vector<ChannelPosition> ch)
        {
            // M+SC and M-SC: nominal azimuth 45 if wider than 30, else 15, so that the triangulation suits both
            for (auto& c : ch)
                if (c.label == "M+SC" || c.label == "M-SC")
                {
                    const double s = c.realAz > 0 ? 1.0 : (c.realAz < 0 ? -1.0 : 0.0);
                    c.nominalAz = s * (std::abs (c.realAz) > 30 ? 45.0 : 15.0);
                    c.nominalEl = 0.0;
                }

            // extra speakers above and below the mid layer where the upper and lower layers leave gaps
            const int n = (int) ch.size();
            std::vector<ChannelPosition> all = ch;
            internalToOut.clear();
            for (int i = 0; i < n; ++i) internalToOut.push_back (i);
            const double layers[2][3] { { -30, -70, -10 }, { 30, 10, 70 } };
            for (auto& layer : layers)
            {
                double azLimit = 0, realEl = layer[0], sumEl = 0, maxAz = 0;
                int count = 0;
                for (auto& c : ch)
                    if (layer[1] <= c.nominalEl && c.nominalEl <= layer[2]) { ++count; sumEl += c.realEl; maxAz = std::max (maxAz, std::abs (c.nominalAz)); }
                if (count > 0) { azLimit = maxAz + 40.0; realEl = sumEl / count; }
                for (int i = 0; i < n; ++i)
                {
                    const auto& c = ch[(size_t) i];
                    if (! (-10 <= c.nominalEl && c.nominalEl <= 10)) continue;
                    if (std::abs (c.nominalAz) >= azLimit - 1e-5)
                    {
                        all.push_back ({ "extra", c.nominalAz, layer[0], c.realAz, realEl });
                        internalToOut.push_back (i);
                    }
                }
            }

            // virtual speakers below, and above unless T+000 or UH+180 may be overhead
            std::vector<V3> nominal, real;
            for (auto& c : all) { nominal.push_back (cart (c.nominalAz, c.nominalEl, 1.0)); real.push_back (cart (c.realAz, c.realEl, 1.0)); }
            const int firstVirtual = (int) all.size();
            nominal.push_back ({ 0, 0, -1 }); real.push_back ({ 0, 0, -1 });
            bool top = true;
            for (auto& c : ch) if (c.label == "T+000" || c.label == "UH+180") top = false;
            if (top) { nominal.push_back ({ 0, 0, 1 }); real.push_back ({ 0, 0, 1 }); }
            const int numPoints = (int) nominal.size();
            numInternal = firstVirtual;

            bool ok = false;
            const auto facets = hullFacets (nominal, ok);
            if (! ok) return false;
            for (auto& f : facets) if (f.offset > -1e-6) return false;      // the listener must be inside

            regions.clear();
            for (int v = firstVirtual; v < numPoints; ++v)
            {
                std::vector<int> adjacent;
                for (auto& f : facets)
                    if (std::find (f.verts.begin(), f.verts.end(), v) != f.verts.end())
                        for (int u : f.verts) if (u != v && std::find (adjacent.begin(), adjacent.end(), u) == adjacent.end()) adjacent.push_back (u);
                std::sort (adjacent.begin(), adjacent.end());
                if (adjacent.size() < 3) return false;
                for (int u : adjacent) if (u >= firstVirtual) return false;
                Ngon g;
                g.channels = adjacent;
                const int m = (int) adjacent.size();
                std::vector<V3> pos;
                for (int u : adjacent) pos.push_back (real[(size_t) u]);
                std::vector<int> order ((size_t) m);
                if (m > 64) return false;
                ngonVertexOrder (pos.data(), m, order.data());
                for (int i = 0; i < m; ++i)
                {
                    const int j = (i + 1) % m;
                    Triplet t;
                    if (! t.set (pos[(size_t) order[(size_t) i]], pos[(size_t) order[(size_t) j]], real[(size_t) v])) continue;
                    t.channels[0] = order[(size_t) i]; t.channels[1] = order[(size_t) j]; t.channels[2] = m;
                    g.triplets.push_back (t);
                }
                g.centreDownmix = 1.0 / std::sqrt ((double) m);
                ngons.push_back (std::move (g));
                regions.push_back ({ Kind::ngon, (int) ngons.size() - 1 });
            }

            for (auto& f : facets)
            {
                bool virtualCorner = false;
                for (int u : f.verts) if (u >= firstVirtual) virtualCorner = true;
                if (virtualCorner) continue;
                if (f.verts.size() == 4)
                {
                    Quad q;
                    V3 pos[4];
                    for (int i = 0; i < 4; ++i) { q.channels[i] = f.verts[(size_t) i]; pos[i] = real[(size_t) f.verts[(size_t) i]]; }
                    q.set (pos);
                    quads.push_back (q);
                    regions.push_back ({ Kind::quad, (int) quads.size() - 1 });
                }
                else
                {
                    // three corners: a triplet. More (a custom layout BS.2127 does not cover): a fan of triplets.
                    std::vector<V3> pos;
                    for (int u : f.verts) pos.push_back (real[(size_t) u]);
                    const int m = (int) f.verts.size();
                    std::vector<int> order ((size_t) m);
                    if (m == 3) { order = { 0, 1, 2 }; }
                    else if (m <= 64) ngonVertexOrder (pos.data(), m, order.data());
                    else return false;
                    for (int i = 1; i + 1 < m; ++i)
                    {
                        Triplet t;
                        const int a = order[0], b = order[(size_t) i], c = order[(size_t) i + 1];
                        if (! t.set (pos[(size_t) a], pos[(size_t) b], pos[(size_t) c])) continue;
                        t.channels[0] = f.verts[(size_t) a]; t.channels[1] = f.verts[(size_t) b]; t.channels[2] = f.verts[(size_t) c];
                        tris.push_back (t);
                        regions.push_back ({ Kind::triplet, (int) tris.size() - 1 });
                    }
                }
            }
            return true;
        }

        void configureFallback (const std::vector<ChannelPosition>& ch)
        {
            mode = Mode::fallback;
            for (auto& c : ch) fallbackPositions.push_back (cart (c.realAz, c.realEl, 1.0));
            numInternal = numOut;
        }

        bool handleFull (const V3& p, double* out, double* scratch) const
        {
            double* internal = scratch;                       // numInternal
            double* local = scratch + numInternal;            // an n-gon's speakers and its centre (n + 1 <= numInternal + 1)
            for (const auto& r : regions)
            {
                for (int i = 0; i < numInternal; ++i) internal[i] = 0;
                bool found = false;
                if (r.kind == Kind::triplet)
                {
                    const auto& t = tris[(size_t) r.index];
                    double pv[3];
                    if ((found = t.handle (p, pv))) for (int k = 0; k < 3; ++k) internal[t.channels[k]] = pv[k];
                }
                else if (r.kind == Kind::quad)
                {
                    const auto& q = quads[(size_t) r.index];
                    double pv[4];
                    if ((found = q.handle (p, pv))) for (int k = 0; k < 4; ++k) internal[q.channels[k]] = pv[k];
                }
                else
                {
                    const auto& g = ngons[(size_t) r.index];
                    double pv[64];
                    if ((found = g.handle (p, pv, local))) for (size_t k = 0; k < g.channels.size(); ++k) internal[g.channels[k]] = pv[k];
                }
                if (! found) continue;
                // the extra speakers mixed down into the speakers they stand for, then power normalised
                for (int o = 0; o < numOut; ++o) out[o] = 0;
                for (int i = 0; i < numInternal; ++i) out[internalToOut[(size_t) i]] += internal[i];
                double s = 0;
                for (int o = 0; o < numOut; ++o) s += out[o] * out[o];
                s = std::sqrt (s);
                for (int o = 0; o < numOut; ++o) out[o] /= s;
                return true;
            }
            return false;
        }

        bool handleStereo (const V3& p, double* out, double* scratch) const
        {
            double pv[5];
            if (! inner->handle (p, pv, scratch)) return false;
            // BS.775's downmix with the centre adjusted to keep the velocity vector, then power normalised
            const double c = std::sqrt (3.0) / 3.0, s = std::sqrt (0.5);
            double l = pv[0] + c * pv[2] + s * pv[3];
            double r = pv[1] + c * pv[2] + s * pv[4];
            const double n = std::sqrt (l * l + r * r);
            l /= n; r /= n;
            // 0 dB at the front to -3 dB at the back
            const double front = std::max ({ pv[0], pv[1], pv[2] }), back = std::max (pv[3], pv[4]);
            const double g = std::pow (0.5, 0.5 * back / (front + back));
            for (int o = 0; o < numOut; ++o) out[o] = 0;
            out[left] = l * g;
            out[right] = r * g;
            return true;
        }

        void handleFallback (const V3& p, double* out) const
        {
            if (numOut == 1) { out[0] = 1.0; return; }
            const V3 u = safeNorm (p);
            double s = 0;
            for (int i = 0; i < numOut; ++i)
            {
                const double w = 1.0 + dot (u, fallbackPositions[(size_t) i]);
                out[i] = w * w;
                s += out[i] * out[i];
            }
            if (s <= 1e-300) { for (int i = 0; i < numOut; ++i) out[i] = 1.0 / std::sqrt ((double) numOut); return; }
            s = std::sqrt (s);
            for (int i = 0; i < numOut; ++i) out[i] /= s;
        }

        struct Region { Kind kind; int index; };
        Mode mode = Mode::none;
        int numOut = 0, numInternal = 0, left = 0, right = 1;
        std::vector<Region> regions;
        std::vector<Triplet> tris;
        std::vector<Quad> quads;
        std::vector<Ngon> ngons;
        std::vector<int> internalToOut;
        std::vector<V3> fallbackPositions;
        std::unique_ptr<PointSourcePanner> inner;
    };
}

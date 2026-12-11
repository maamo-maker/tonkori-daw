#pragma once

#include "RenderGeometry.h"
#include "Scene.h"

/*  Tonkori Immersive, phase 2 (Build 53): BS.2127's zone exclusion (section 7.3.12) and channel lock (7.3.6).

    Ported from EAR's ear/core/objectbased/zone.py and gain_calc.py (ZoneExclusionHandler, ChannelLockHandlerBase;
    BSD-3-Clause-Clear, Copyright (c) 2018 British Broadcasting Corporation and EBU). libear leaves both out.

    Configure (allocates) ranks, for every speaker, the others it would hand its energy to: same layer first, then
    staying in front of or behind the listener, then the nearest. Per block (no allocation), an excluded speaker's energy
    goes, split evenly, to the first group of that ranking with a speaker left in play. */

namespace tonkori::immersive::render
{
    struct ZoneSpeaker { V3 nominal; double az = 0, el = 0; };

    class ZoneExclusion
    {
    public:
        void configure (const std::vector<ZoneSpeaker>& speakers)
        {
            spk = speakers;
            n = (int) speakers.size();
            groups.assign ((size_t) n, {});
            const double epsilon = 1e-6;
            auto sign = [&] (double x) { return x > epsilon ? 1 : (x < -epsilon ? -1 : 0); };
            static const int layerPrio[4][4] { { 0, 1, 2, 3 }, { 3, 0, 1, 2 }, { 3, 2, 0, 1 }, { 3, 2, 1, 0 } };
            auto layer = [] (double el) { return el < -10 ? 0 : (el < 10 ? 1 : (el < 75 ? 2 : 3)); };
            for (int i = 0; i < n; ++i)
            {
                struct G { double key[4]; std::vector<int> members; };
                std::vector<G> uniq;
                for (int j = 0; j < n; ++j)
                {
                    const auto &a = spk[(size_t) i], &b = spk[(size_t) j];
                    const double key[4] { (double) layerPrio[layer (a.el)][layer (b.el)], (double) std::abs (sign (a.nominal.y) - sign (b.nominal.y)),
                                          norm (a.nominal - b.nominal), std::abs (a.nominal.y - b.nominal.y) };
                    bool placed = false;
                    for (auto& g : uniq)
                    {
                        bool same = true;
                        for (int k = 0; k < 4; ++k) same = same && std::abs (key[k] - g.key[k]) < epsilon;
                        if (same) { g.members.push_back (j); placed = true; break; }
                    }
                    if (! placed) { G g; std::copy (key, key + 4, g.key); g.members.push_back (j); uniq.push_back (g); }
                }
                std::stable_sort (uniq.begin(), uniq.end(), [] (const G& a, const G& b) { return std::lexicographical_compare (a.key, a.key + 4, b.key, b.key + 4); });
                for (auto& g : uniq) groups[(size_t) i].push_back (g.members);
            }
        }

        /** EAR's get_excluded: the speakers inside any of the zones (zones with a non-finite bound are ignored). */
        void excludedBy (const std::vector<Zone>& zones, bool* excluded) const
        {
            for (int i = 0; i < n; ++i) excluded[i] = false;
            const double epsilon = 1e-6;
            for (const auto& z : zones)
            {
                if (! (std::isfinite (z.minX) && std::isfinite (z.maxX) && std::isfinite (z.minY) && std::isfinite (z.maxY)
                       && (! z.cartesian || (std::isfinite (z.minZ) && std::isfinite (z.maxZ)))))
                    continue;
                for (int i = 0; i < n; ++i)
                {
                    const auto& s = spk[(size_t) i];
                    bool in;
                    if (z.cartesian)
                        in = s.nominal.x - epsilon < z.maxX && s.nominal.y - epsilon < z.maxY && s.nominal.z - epsilon < z.maxZ
                             && s.nominal.x + epsilon > z.minX && s.nominal.y + epsilon > z.minY && s.nominal.z + epsilon > z.minZ;
                    else
                        in = s.el - epsilon < z.maxY && s.el + epsilon > z.minY
                             && (std::abs (s.el) > 90.0 - epsilon || insideAngleRange (s.az, z.minX, z.maxX, epsilon));
                    excluded[i] = excluded[i] || in;
                }
            }
        }

        /** EAR's ZoneExclusionHandler.handle: power moved away from the excluded speakers. `gains` in place; `tmp` n doubles. */
        void apply (double* gains, const bool* excluded, double* tmp) const
        {
            bool any = false, all = true;
            for (int i = 0; i < n; ++i) { any = any || excluded[i]; all = all && excluded[i]; }
            if (! any || all) return;
            for (int i = 0; i < n; ++i) tmp[i] = 0;
            for (int i = 0; i < n; ++i)
            {
                const double p = gains[i] * gains[i];
                for (const auto& g : groups[(size_t) i])
                {
                    int left = 0;
                    for (int j : g) left += excluded[j] ? 0 : 1;
                    if (left == 0) continue;
                    for (int j : g) if (! excluded[j]) tmp[j] += p / left;
                    break;
                }
            }
            for (int i = 0; i < n; ++i) gains[i] = std::sqrt (tmp[i]);
        }

    private:
        int n = 0;
        std::vector<ZoneSpeaker> spk;
        std::vector<std::vector<std::vector<int>>> groups;
    };

    /** Channel lock: the nearest speaker's position, ties broken by BS.2127's priority (lowest absolute elevation, then
        elevation, absolute azimuth, azimuth). Allocentric distances are weighted (1/16, 4, 32). */
    class ChannelLock
    {
    public:
        void configure (const std::vector<V3>& positions, const std::vector<double>& az, const std::vector<double>& el, bool allocentric)
        {
            pos = positions;
            allo = allocentric;
            const int n = (int) positions.size();
            std::vector<int> order ((size_t) n);
            for (int i = 0; i < n; ++i) order[(size_t) i] = i;
            // numpy.lexsort ((az, |az|, el, |el|)): |el| first
            std::stable_sort (order.begin(), order.end(), [&] (int a, int b)
            {
                const double ka[4] { std::abs (el[(size_t) a]), el[(size_t) a], std::abs (az[(size_t) a]), az[(size_t) a] };
                const double kb[4] { std::abs (el[(size_t) b]), el[(size_t) b], std::abs (az[(size_t) b]), az[(size_t) b] };
                return std::lexicographical_compare (ka, ka + 4, kb, kb + 4);
            });
            priority.assign ((size_t) n, 0);
            for (int i = 0; i < n; ++i) priority[(size_t) order[(size_t) i]] = i;
        }

        /** The locked position, or `p` when no speaker is within maxDistance (or every speaker is excluded). */
        V3 handle (const V3& p, double maxDistance, const bool* excluded) const
        {
            const double tol = 1e-5;
            const int n = (int) pos.size();
            double minW = std::numeric_limits<double>::infinity();
            bool anyPossible = false;
            for (int i = 0; i < n; ++i)
            {
                if (excluded != nullptr && excluded[i]) continue;
                if (! (norm (p - pos[(size_t) i]) < maxDistance + tol)) continue;
                anyPossible = true;
                minW = std::min (minW, weighted (p, pos[(size_t) i]));
            }
            if (! anyPossible) return p;
            int best = -1;
            for (int i = 0; i < n; ++i)
            {
                if (excluded != nullptr && excluded[i]) continue;
                if (! (norm (p - pos[(size_t) i]) < maxDistance + tol)) continue;
                if (weighted (p, pos[(size_t) i]) < minW + tol && (best < 0 || priority[(size_t) i] < priority[(size_t) best])) best = i;
            }
            return pos[(size_t) best];
        }

    private:
        double weighted (const V3& p, const V3& c) const
        {
            if (! allo) return norm (p - c);
            const V3 d = p - c;
            return std::sqrt (d.x * d.x / 16.0 + 4.0 * d.y * d.y + 32.0 * d.z * d.z);
        }

        std::vector<V3> pos;
        std::vector<int> priority;
        bool allo = false;
    };
}

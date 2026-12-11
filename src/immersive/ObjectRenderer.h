#pragma once

#include "Scene.h"
#include "PolarExtent.h"
#include "Allocentric.h"
#include "ZoneExclusion.h"

/*  Tonkori Immersive, phase 2 (Build 53; docs/DESIGN-IMMERSIVE.md): the renderer core, BS.2127's object path.

    An object's metadata (Scene.h's ObjectMeta) to one gain per speaker of the output layout, as BS.2127 section 7.3
    renders it, checked against EAR's gains (self-test group 71, tests/immersive/):

        polar:      position (or the locked speaker) -> divergence -> extent (point source below 10 degrees) -> zones
        Cartesian:  position -> zones (which speakers play) -> channel lock -> divergence -> allocentric extent or point
        both:       screen reference, NaN cleaned, gain, LFE silent

    BS.2127's allocentric path is defined for BS.2051's layouts only. On any other (9.1.6, a custom layout) a Cartesian
    object is converted to polar with BS.2127's conversion functions (section 10) and rendered by the polar path, as
    docs/DESIGN-IMMERSIVE.md decides; cartesianAsPolar() says so, for the panner to show.

    Ported from EAR (BSD-3-Clause-Clear, Copyright (c) 2018 British Broadcasting Corporation and EBU) and libear
    (Apache-2.0, Copyright 2019 The libear Authors); see each file's header for which parts come from which.

    Two stages, as docs/DESIGN-IMMERSIVE.md sets out:
    - Configure: the ObjectRenderer is built for one layout off the audio thread (it allocates), and is then shared,
      read-only, by every object rendering to that layout.
    - Calculate: gains() and addObject() never allocate. Each object (each caller) owns a State, made by makeState()
      off the audio thread, which holds its working storage and its last valid position.

    Screen reference: Tonkori has no reproduction screen yet, so both screens are BS.2127's default; scaling between
    them is the identity, and the Cartesian path's compensation for U+045 layouts still applies, as in EAR. */

namespace tonkori::immersive::render
{
    class ObjectRenderer
    {
    public:
        static constexpr int maxSpeakers = 128;      // speakers that render (LFE apart); a custom layout's beyond are silent

        explicit ObjectRenderer (const Layout& layout)
        {
            total = layout.channels();
            std::vector<ChannelPosition> chans;
            std::vector<ZoneSpeaker> zone;
            std::vector<V3> norms, allos;
            std::vector<double> azs, els;
            for (int i = 0; i < total; ++i)
            {
                const auto& s = layout.speakers[(size_t) i];
                if (s.lfe || (int) chans.size() >= maxSpeakers) continue;
                speakerIndex.push_back (i);
                chans.push_back ({ s.label, s.azimuth, s.elevation, s.azimuth, s.elevation });
                zone.push_back ({ cart (s.azimuth, s.elevation, 1.0), s.azimuth, s.elevation });
                norms.push_back (cart (s.azimuth, s.elevation, 1.0));
                allos.push_back (allocentric::position (s.label, s.azimuth, s.elevation));
                azs.push_back (s.azimuth); els.push_back (s.elevation);
                if (s.label == "U+045") compensateU045 = true;
            }
            n = (int) chans.size();
            alloPositions = allos;
            asPolar = layout.bs2051.isEmpty();
            panner.configure (chans, layout.bs2051 == "0+2+0");
            if (n > 0) extent.configure (panner);
            zones.configure (zone);
            egoLock.configure (norms, azs, els, false);
            alloLock.configure (allos, azs, els, true);
        }

        ObjectRenderer (const ObjectRenderer&) = delete;
        ObjectRenderer& operator= (const ObjectRenderer&) = delete;

        /** The layout's channel count, LFE included: the length of every gain vector. */
        int channels() const { return total; }
        /** True when the layout is one BS.2127 cannot triangulate, and objects pan by direction (Tonkori's rule). */
        bool fallbackPanning() const { return panner.isFallback(); }
        /** True when Cartesian objects render by the polar path, the layout being outside BS.2051. */
        bool cartesianAsPolar() const { return asPolar; }

        /** One object's working storage and its last valid position; made off the audio thread. */
        struct State
        {
            Position last;
            bool reference = false;          // the self-test: the extents evaluated in full, as phase 2 did (group 79 compares)
            std::vector<double> a, b, c, d, scratch;
            std::unique_ptr<bool[]> excluded, alloExcluded;
            allocentric::Scratch allo;
        };

        std::unique_ptr<State> makeState() const
        {
            auto s = std::make_unique<State>();
            const size_t m = (size_t) std::max (1, n);
            s->a.assign (m, 0.0); s->b.assign (m, 0.0); s->c.assign (m, 0.0); s->d.assign (m, 0.0);
            s->scratch.assign ((size_t) (n > 0 ? extent.scratchSize() + panner.scratchSize() + 16 : 16), 0.0);
            s->excluded.reset (new bool[m] ()); s->alloExcluded.reset (new bool[m] ());
            s->allo.prepare (n);
            return s;
        }

        /** The object's gain for every channel into `out` (channels() doubles). Never allocates. */
        void gains (const ObjectMeta& metaIn, State& st, double* out) const
        {
            for (int i = 0; i < total; ++i) out[i] = 0.0;
            if (n == 0) return;

            // clean the metadata: non-finite values never reach the panners
            Position pos = clamped (metaIn.position, st.last);
            st.last = pos;
            auto finiteOr = [] (double v, double fallback) { return std::isfinite (v) ? v : fallback; };
            const double gain = finiteOr (metaIn.gain, 0.0);
            const double maxExtent = pos.cartesian ? 1.0 : 360.0;
            double width = std::clamp (finiteOr (metaIn.width, 0.0), 0.0, maxExtent);
            double height = std::clamp (finiteOr (metaIn.height, 0.0), 0.0, maxExtent);
            double depth = std::clamp (finiteOr (metaIn.depth, 0.0), 0.0, pos.cartesian ? 1.0 : 2.0);
            const double divergence = std::clamp (finiteOr (metaIn.divergence, 0.0), 0.0, 1.0);
            double divRange = std::clamp (finiteOr (metaIn.divergenceRange, pos.cartesian ? 0.0 : 45.0), 0.0, pos.cartesian ? 1.0 : 180.0);
            if (pos.cartesian && asPolar)
            {
                // outside BS.2051: BS.2127's conversion to polar (position, extent; divergence's range as the azimuth it spans)
                const V3 c { pos.x, pos.y, pos.z };
                double az, el, dist, w, h, d;
                conversion::extentCartToPolar (c, width, depth, height, az, el, dist, w, h, d);
                if (divergence > 0)
                {
                    double laz, lel, ld;
                    conversion::cartToPolar (clip (c + V3 { divRange, 0, 0 }, -1.0, 1.0), laz, lel, ld);
                    double span = std::abs (laz - az);
                    divRange = std::clamp (std::min (span, 360.0 - span), 0.0, 180.0);
                }
                pos.cartesian = false;
                pos.azimuth = az; pos.elevation = el; pos.distance = std::clamp (dist, 0.0, 1.0);
                width = std::clamp (w, 0.0, 360.0); height = std::clamp (h, 0.0, 360.0); depth = std::clamp (d, 0.0, 2.0);
            }
            const bool cartesian = pos.cartesian;
            const bool lock = metaIn.channelLock && ! std::isnan (metaIn.channelLockMaxDistance);
            const double lockMax = std::max (0.0, metaIn.channelLockMaxDistance);

            double* g = st.a.data();
            bool* excluded = st.excluded.get();
            zones.excludedBy (metaIn.zones, excluded);

            if (! cartesian)
            {
                V3 p = cart (pos.azimuth, pos.elevation, pos.distance);
                // screen reference: the identity between BS.2127's default screens
                if (lock) p = egoLock.handle (p, lockMax, nullptr);
                renderDiverged (p, divergence, divRange, false, [&] (const V3& q, double* o) { extent.handle (q, width, height, depth, o, st.scratch.data(), ! st.reference); }, g, st);
                zones.apply (g, excluded, st.d.data());
            }
            else
            {
                V3 p = clip (V3 { pos.x, pos.y, pos.z }, -1.0, 1.0);
                if (metaIn.screenRef)
                {
                    double az, el, dist;
                    conversion::cartToPolar (p, az, el, dist);
                    compensate (az, el);
                    p = conversion::polarToCart (az, el, dist);
                }
                // which speakers play: the zones, widened to whole rows as BS.2127's allocentric panner needs
                bool* allowed = st.alloExcluded.get();
                for (int i = 0; i < n; ++i) allowed[i] = excluded[i];
                allocentric::extendExcluded (alloPositions.data(), n, allowed);
                if (lock) p = alloLock.handle (p, lockMax, allowed);
                prepareAllocentric (st, allowed);
                const bool point = width == 0 && height == 0 && depth == 0;
                renderDiverged (p, divergence, divRange, true, [&] (const V3& q, double* o)
                {
                    double* local = st.d.data();
                    if (point) allocentric::pointGains (st.allo, q, local);
                    else allocentric::extentGains (st.allo, q, width, height, depth, local, ! st.reference);
                    for (int i = 0; i < n; ++i) o[i] = 0;
                    for (int k = 0; k < st.allo.count; ++k) o[st.allo.active[(size_t) k]] = local[k];
                }, g, st);
            }

            for (int i = 0; i < n; ++i)
            {
                const double v = std::isfinite (g[i]) ? g[i] * gain : 0.0;
                out[speakerIndex[(size_t) i]] = std::isfinite (v) ? v : 0.0;
            }
        }

    private:
        /** EAR's diverge, then each position panned and the powers summed with the divergence weights. */
        template <typename Pan>
        void renderDiverged (const V3& p, double divergence, double range, bool cartesian, Pan&& pan, double* g, State& st) const
        {
            if (divergence <= 0.0) { pan (p, g); return; }
            const double gs = divergence / (divergence + 1.0), gc = (1.0 - divergence) / (divergence + 1.0);
            V3 q[3];
            if (cartesian)
            {
                q[0] = clip (p + V3 { range, 0, 0 }, -1.0, 1.0);
                q[1] = clip (p, -1.0, 1.0);
                q[2] = clip (p - V3 { range, 0, 0 }, -1.0, 1.0);
            }
            else
            {
                const double distance = norm (p);
                V3 basis[3];
                localCoordinateSystem (azimuth (p), elevation (p), basis);
                const V3 l = cart (range, 0, distance), r = cart (-range, 0, distance);
                q[0] = basis[0] * l.x + basis[1] * l.y + basis[2] * l.z;
                q[1] = p;
                q[2] = basis[0] * r.x + basis[1] * r.y + basis[2] * r.z;
            }
            const double w[3] { gs, gc, gs };
            double* each = st.b.data();
            for (int i = 0; i < n; ++i) g[i] = 0;
            for (int k = 0; k < 3; ++k)
            {
                pan (q[k], each);
                for (int i = 0; i < n; ++i) g[i] += w[k] * each[i] * each[i];
            }
            for (int i = 0; i < n; ++i) g[i] = std::sqrt (g[i]);
        }

        void prepareAllocentric (State& st, const bool* allowedExcluded) const
        {
            auto& s = st.allo;
            bool same = s.cacheValid;
            for (int i = 0; i < n && same; ++i) same = (s.cachedMask[(size_t) i] != 0) == allowedExcluded[i];
            if (same) return;
            allocentric::setActive (s, alloPositions.data(), n, allowedExcluded);
            allocentric::prepareGrid (s);
            for (int i = 0; i < n; ++i) s.cachedMask[(size_t) i] = allowedExcluded[i] ? 1 : 0;
            s.cacheValid = true;
        }

        /** EAR's compensate_position: vertical Cartesian movement stays vertical on layouts with U+045. */
        void compensate (double& az, double& el) const
        {
            if (! compensateU045) return;
            const double rightAz = interp (el, { 0.0, 30.0, 90.0 }, { 30.0, 30.0 * (30.0 / 45.0), 30.0 });
            az = interp (az, { -180.0, -30.0, 30.0, 180.0 }, { -180.0, -rightAz, rightAz, 180.0 });
        }

        int total = 0, n = 0;
        bool compensateU045 = false, asPolar = false;
        std::vector<int> speakerIndex;          // renderable speaker -> channel
        std::vector<V3> alloPositions;
        PointSourcePanner panner;
        PolarExtent extent;
        ZoneExclusion zones;
        ChannelLock egoLock, alloLock;
    };

    //==============================================================================
    /** Adds a mono object into the 64-bit speaker bus, each gain moving linearly across the block from `from` (the last
        block's) to `to` (this block's), reached on the last sample. Never allocates. */
    inline void addObject (const float* in, int numSamples, const double* from, const double* to, double* const* bus, int channels)
    {
        if (numSamples <= 0) return;
        const double step = 1.0 / numSamples;
        for (int ch = 0; ch < channels; ++ch)
        {
            const double a = from[ch], b = to[ch];
            if (a == 0.0 && b == 0.0) continue;
            double* o = bus[ch];
            if (a == b) { for (int i = 0; i < numSamples; ++i) o[i] += (double) in[i] * b; continue; }
            const double d = b - a;
            for (int i = 0; i < numSamples; ++i) o[i] += (double) in[i] * (a + d * ((i + 1) * step));
        }
    }

    /** The 64-bit bus to float at the speaker outputs, once; values below float's smallest normal become exact zero. */
    inline void busToFloat (const double* const* bus, float* const* out, int channels, int numSamples)
    {
        const double smallest = (double) std::numeric_limits<float>::min();
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < numSamples; ++i)
            {
                const double v = bus[ch][i];
                out[ch][i] = std::abs (v) < smallest || ! std::isfinite (v) ? 0.0f : (float) v;
            }
    }
}

#pragma once

#include "figure/Figure.h"
#include "BenthosDsp.h"
#include <atomic>

/*  The picture of Rumbling in the Benthos: a piece of sea bed on a stand.

    The sea bed is drawn as what its wave is: a skin, the border between the water above and the mud below. It is of glass, so that one sees
    who lives under it. The burrows hang from it as their casts: that is how they are really seen, resin is poured in and the mud
    washed away. The lower a voice, the deeper its burrow. On the skin stand a weight, which falls with every hit that comes in, and two
    ears on stems. The rings engraved in it are times: everything on one ring is heard together. Round it all goes the hour, a lamp
    on a track, above for the day and below for the night.

    The wave that runs over the skin is the one that is heard: from the weight at a hit, from a burrow when it rumbles, at the ground's
    own speed. Standard C++ only, no JUCE. */

namespace tonkori::fx::benthos3d
{
    using namespace figure;
    namespace be = benthos;

    /** What happened in the sound, written by the audio thread. A mark is a hit (who is -1) or a rumble. */
    struct Live
    {
        struct Mark { std::atomic<double> at { -1.0e9 }; std::atomic<int> who { -1 }; std::atomic<float> lasts { 0.1f }, loud { 0.0f }; };
        static constexpr int many = 96;
        std::array<Mark, many> marks; std::atomic<unsigned> count { 0 };
        std::atomic<double> clock { 0.0 };                                          // seconds of sound so far
        std::array<std::atomic<float>, be::burrows> loud {};
        std::atomic<int> knocks { 0 };                                              // burrows knocked on in the window, for the audio thread to take
        std::atomic<float> unit { 0.0f };                                           // seconds to a ring, in the song's time; 0: the ground's own
        void mark (double at, int who, float lasts, float loud_) { auto& m = marks[count.load (std::memory_order_relaxed) % many]; m.at.store (at, std::memory_order_relaxed); m.who.store (who, std::memory_order_relaxed); m.lasts.store (lasts, std::memory_order_relaxed); m.loud.store (loud_, std::memory_order_relaxed); count.fetch_add (1, std::memory_order_release); }
    };

    class Bed : public Figure
    {
    public:
        static constexpr float S = 0.5f;                                            // one metre
        static constexpr int nx = 104, nz = 78;
        enum Part { none, weight, ears_, height, lamp, skin, cast0 = 20 };           // (and one for each burrow's cast)

        static const char* id (int b, int which)
        {
            static const char* const all[be::burrows][4] { { "b1x", "b1y", "b1v", "b1on" }, { "b2x", "b2y", "b2v", "b2on" }, { "b3x", "b3y", "b3v", "b3on" }, { "b4x", "b4y", "b4v", "b4on" }, { "b5x", "b5y", "b5v", "b5on" }, { "b6x", "b6y", "b6v", "b6on" }, { "b7x", "b7y", "b7v", "b7on" }, { "b8x", "b8y", "b8v", "b8on" }, { "b9x", "b9y", "b9v", "b9on" } };
            return all[b][which];
        }

        explicit Bed (Live& l) : live (l)
        {
            says = "A piece of sea bed, twelve metres by nine. Your sound strikes it; the ground carries the wave to nine burrows, and each answers when it gets there";
            scene.view = front (0.0f, 0.43f, 1.76f, { 0, -0.20f, 0 }, 11.0f); scene.floor = -1.62f; scene.pool = 7.0f; scene.gloss = 0.0f; rests = 0.8f; sharpest = 1.4f;
            handles = { { weight, "sy", "Where it strikes", 1.3f, "sx" }, { ears_, "ey", "The ears", 1.3f, "ex" }, { height, "height", "Height of the ears" }, { lamp, "hour", "Hour", 1, "hour" } };
            static const char* const name[be::burrows] { "Burrow 1", "Burrow 2", "Burrow 3", "Burrow 4", "Burrow 5", "Burrow 6", "Burrow 7", "Burrow 8", "Burrow 9" };
            for (int b = 0; b < be::burrows; ++b) handles.push_back ({ cast0 + b, id (b, 1), name[b], 1.3f, id (b, 0) });

            // the stand: four posts of steel with brass at their ends, and a frame below
            { auto m = scene.still (of::gun()); for (float x : { -1.0f, 1.0f }) for (float z : { -1.0f, 1.0f }) m.rod ({ x * (W + 0.05f), -1.58f, z * (D + 0.05f) }, { x * (W + 0.05f), 0.10f, z * (D + 0.05f) }, 0.022f, 22, 0.004f);
              for (float z : { -1.0f, 1.0f }) m.rod ({ -W - 0.05f, -1.56f, z * (D + 0.05f) }, { W + 0.05f, -1.56f, z * (D + 0.05f) }, 0.016f, 18, 0.003f); for (float x : { -1.0f, 1.0f }) m.rod ({ x * (W + 0.05f), -1.56f, -D - 0.05f }, { x * (W + 0.05f), -1.56f, D + 0.05f }, 0.016f, 18, 0.003f); }
            { auto m = scene.still (of::polished (of::brass())); for (float x : { -1.0f, 1.0f }) for (float z : { -1.0f, 1.0f }) { m.ball ({ x * (W + 0.05f), 0.125f, z * (D + 0.05f) }, 0.040f, 26); m.at (put ({ x * (W + 0.05f), -1.60f, z * (D + 0.05f) })); m.turned ({ { 0, 0 }, { 0.085f, 0 }, { 0.085f, 0.018f }, { 0.040f, 0.045f }, { 0.030f, 0.09f }, { 0, 0.09f } }, 40, 0.006f); m.x = {}; } }
            // a steel rule along the front, in metres and tenths
            { Stuff r = of::scale (of::brushed (0.26f), { 0.02f, 0.02f, 0.02f }, 120); auto m = scene.still (r); m.sheet (120, 1, [] (float u, float v, Vtx& q) { q.p = { -W + 2 * W * u, -1.52f + 0.085f * v, D + 0.075f }; q.n = { 0, 0, 1 }; }); auto e = scene.still (of::steel()); e.block ({ 0, -1.4775f, D + 0.064f }, { W, 0.0425f, 0.009f }, 0.003f); }
            // the hours: a track round it all, twenty-four marks, every sixth one longer
            { auto m = scene.still (of::polished (of::brass()), lamp); m.bent (260, 10, [] (float t) { return onTrack (t * 24.0f); }, [] (float) { return 0.0075f; }, false); for (int h = 0; h < 24; ++h) { const V3 p = onTrack ((float) h), n = unit (p - V3 { 0, TY, TZ }); const float l = h % 6 == 0 ? 0.085f : 0.040f; m.rod (p - n * (0.5f * l), p + n * (0.5f * l), h % 6 == 0 ? 0.0085f : 0.0055f, 12, 0.001f); } }

            Stuff g = of::glass ({ 0.80f, 0.90f, 0.88f }, 0.86f); g.rough = 0.17f; g.grain = Grain::rings; g.second = hue (0xd9a85a); g.count = 1; bed = scene.add (g, skin, true); scene[bed].thin = true; scene[bed].casts = false; scene[bed].part = none;
            { Stuff e = of::glass ({ 0.62f, 0.84f, 0.80f }, 0.55f); rim = scene.add (e, none, true); scene[rim].casts = false; }
            for (int b = 0; b < be::burrows; ++b)
            {
                Stuff c = of::enamel (resin()); c.rough = 0.26f; c.grain = Grain::stone; c.depth = 0.10f; cast[(size_t) b] = scene.add (c, cast0 + b, true);
                Stuff r = of::enamel ({ 0.30f, 0.016f, 0.012f }); spots[(size_t) b] = scene.add (r, cast0 + b, true); { auto m = scene.make (spots[(size_t) b]); m.turned ({ { 0.060f, 0.0f }, { 0.084f, -0.006f }, { 0.097f, 0.010f }, { 0.088f, 0.028f }, { 0.066f, 0.030f }, { 0.060f, 0.0f } }, 40, 0.004f); }
                deep[(size_t) b] = -1;
            }
            // the weight that falls: a rod to slide on, a plate to fall on, and itself
            stand = scene.add (of::polished (of::brass()), weight, true); { auto m = scene.make (stand); m.turned ({ { 0, 0.004f }, { 0.215f, 0.004f }, { 0.215f, 0.024f }, { 0.170f, 0.040f }, { 0, 0.040f } }, 56, 0.006f); m.rod ({ 0, 0.03f, 0 }, { 0, 0.76f, 0 }, 0.0150f, 18, 0.002f); m.ball ({ 0, 0.775f, 0 }, 0.034f, 24); }
            mass = scene.add (of::steel (0.20f), weight, true); { auto m = scene.make (mass); m.turned ({ { 0.018f, 0 }, { 0.100f, 0 }, { 0.140f, 0.040f }, { 0.140f, 0.205f }, { 0.100f, 0.240f }, { 0.018f, 0.240f } }, 52, 0.012f); m.x = {}; }
            // the ears: a stem through the skin, and a hydrophone on it
            for (int e = 0; e < 2; ++e)
            {
                stem[e] = scene.add (of::steel (0.16f), ears_, true); { auto m = scene.make (stem[e]); m.rod ({ 0, -0.52f, 0 }, { 0, 0.78f, 0 }, 0.0140f, 16, 0.002f); m.ball ({ 0, 0.79f, 0 }, 0.026f, 20); m.turned ({ { 0.010f, 0.005f }, { 0.060f, 0.005f }, { 0.060f, 0.017f }, { 0.024f, 0.028f }, { 0.010f, 0.028f } }, 40, 0.003f); }
                ear[e] = scene.add (of::enamel (hue (0xd6562a) * 0.8f), height, true); { auto m = scene.make (ear[e]); m.turned ({ { 0.014f, -0.135f }, { 0.052f, -0.135f }, { 0.072f, -0.100f }, { 0.072f, 0.085f }, { 0.048f, 0.130f }, { 0.014f, 0.135f } }, 40, 0.006f); }
                band[e] = scene.add (of::polished (of::brass()), height, true); { auto m = scene.make (band[e]); m.turned ({ { 0.070f, -0.018f }, { 0.0775f, -0.018f }, { 0.0775f, 0.018f }, { 0.070f, 0.018f } }, 40, 0.002f); }
            }
            bead = light_(); scene[bead].part = lamp; scene.make (bead).ball ({}, 0.052f, 30); halo = beam_ (2.2f); scene[halo].part = none; scene.make (halo).ball ({}, 0.17f, 24);
            scene.lamps = { { { 0, 1, 0 }, { 1, 1, 1 }, 2.6f, 0 }, { { 0, 0, 0 }, hue (0xff5a30), 0.9f, 0 }, { { 0, 0, 0 }, hue (0xff5a30), 0.9f, 0 } };
        }

        void move (const figure::Live& l) override
        {
            const double now = live.clock.load (std::memory_order_relaxed); if (now != clockSeen) { clockSeen = now; at_ = now; } else if (l.running) at_ += l.dt;
            auto go = [&] (float& v, float to) { v = std::abs (v - to) < 0.0004f || first ? to : follow (v, to, l.dt, 0.06f, 0.06f); };
            go (sx, l.raw ("sx") * S); go (sy, -l.raw ("sy") * S); go (ex, l.raw ("ex") * S); go (ey, -l.raw ("ey") * S); go (apart, l.raw ("apart") * S); go (tall, l.raw ("height") * S); go (hour, l.raw ("hour"));
            const float unit_ = live.unit.load(); soil = be::Soil::of (l.raw ("soil") * 0.01); speed = unit_ > 0 ? (float) be::ring / unit_ : (float) soil.group (l.raw ("pitch")); const float every = unit_ > 0 ? (float) be::ring : speed * 0.05f;         // (a ring: in the song's time a note; else fifty thousandths of a second)
            const float lively = (float) be::liveliness (hour);

            // what has happened lately
            waves.clear(); const unsigned c = live.count.load (std::memory_order_acquire); fall_ = std::max (0.0f, fall_ - l.dt); bool runs = false; std::array<float, be::burrows> glow {};
            for (unsigned k = 0; k < (unsigned) Live::many; ++k) { auto& m = live.marks[k]; const float age = (float) (at_ - m.at.load (std::memory_order_relaxed)); if (age < -0.05f || age > 1.6f || k >= c) continue; const int who = m.who.load (std::memory_order_relaxed); const float lasts = m.lasts.load (std::memory_order_relaxed), loud = m.loud.load (std::memory_order_relaxed);
                waves.push_back ({ who, age, lasts, loud }); runs = true; if (who < 0) { if (age < 0.30f) fall_ = std::max (fall_, 0.30f - age); } else if (age >= 0 && age < lasts + 0.05f) glow[(size_t) who] = std::max (glow[(size_t) who], loud * std::sin (pi * clamp01 (age / (lasts + 0.05f)))); }
            if (! l.running) { waves.clear(); runs = false; glow.fill (0.0f); }
            crest += l.dt * 15.0f; if (! runs) crest = 0;

            // the burrows: where, how deep, who is at home
            for (int b = 0; b < be::burrows; ++b)
            {
                const auto k = (size_t) b; go (bx[k], l.raw (id (b, 0)) * S); go (bz[k], -l.raw (id (b, 1)) * S); const bool home = l.raw (id (b, 3)) > 0.5f; go (here[k], home ? 1.0f : 0.0f);
                float to = depthOf (l.raw (id (b, 2))); to = std::round (to * 60.0f) / 60.0f; if (deep[k] != to) { deep[k] = to; pour (b, to); } shine_[k] = follow (shine_[k], glow[k], l.dt, 0.015f, 0.10f); if (shine_[k] < 0.004f) shine_[k] = 0;
            }

            // the skin, and its edge
            { auto& q = scene[bed]; q.stuff.base = l.pale ? V3 { 0.86f, 0.92f, 0.90f } : V3 { 0.80f, 0.90f, 0.88f }; q.stuff.second = l.pale ? hue (0x6b4a1c) : hue (0xd9a85a); weave (q.shape, every); } edge (scene[rim].shape);
            for (int b = 0; b < be::burrows; ++b)
            {
                const auto k = (size_t) b; const float y = lift (bx[k], bz[k]), g = shine_[k], shake = g > 0 ? 0.006f * g * std::sin (at_f() * 260.0f + (float) b) : 0.0f; auto& q = scene[cast[k]]; q.x = put ({ bx[k] + shake, y, bz[k] }); q.stuff.base = mix (V3 { 0.10f, 0.11f, 0.12f }, resin(), here[k]); q.glow = V3 { 1.55f, 0.44f, 0.075f } * (0.85f * g * here[k]);
                auto& r = scene[spots[k]]; r.x = put ({ bx[k] + shake, y, bz[k] }); r.glow = V3 { 1.9f, 0.16f, 0.07f } * (0.05f * here[k] * (0.3f + lively) + 1.6f * g); r.stuff.base = mix (V3 { 0.09f, 0.09f, 0.095f }, V3 { 0.30f, 0.016f, 0.012f }, here[k]);
            }
            // the two loudest light up what is round them
            { int one = -1, two = -1; for (int b = 0; b < be::burrows; ++b) { const float g = shine_[(size_t) b]; if (g <= 0) continue; if (one < 0 || g > shine_[(size_t) one]) { two = one; one = b; } else if (two < 0 || g > shine_[(size_t) two]) two = b; } int i = 1; for (int b : { one, two }) { auto& q = scene.lamps[(size_t) i++]; q.bright = b < 0 ? 0.0f : 1.9f * shine_[(size_t) b]; if (b >= 0) q.at = { bx[(size_t) b], -0.35f * deep[(size_t) b], bz[(size_t) b] + 0.12f }; } }

            const float h0 = lift (sx, sy), up = fall_ > 0 ? 0.30f * smooth (0.30f, 0.0f, fall_) * smooth (0.30f, 0.0f, fall_) : 0.30f; scene[stand].x = put ({ sx, h0, sy }); scene[mass].x = put ({ sx, h0 + 0.042f + up * 1.35f, sy });
            for (int e = 0; e < 2; ++e) { const float x = ex + (e == 0 ? -0.5f : 0.5f) * apart, y = lift (x, ey); scene[stem[e]].x = put ({ x, y, ey }); scene[ear[e]].x = scene[band[e]].x = put ({ x, y + tall * 1.0f, ey }); }

            // the hour: gold at dawn and dusk, white at noon, a dull blue at night
            const V3 p = onTrack (hour); const float day = smooth (5.2f, 7.0f, hour) * smooth (20.6f, 18.6f, hour), noon = smooth (8.0f, 11.0f, hour) * smooth (17.5f, 14.5f, hour); const V3 sun = mix (mix (V3 { 0.30f, 0.42f, 0.75f }, V3 { 1.6f, 0.80f, 0.30f }, day), V3 { 1.35f, 1.28f, 1.12f }, noon); scene[bead].x = put (p); scene[bead].glow = sun * 1.5f; scene[halo].x = put (p); scene[halo].glow = sun * 0.16f; scene.lamps[0].at = p + V3 { 0, 0, 0.30f }; scene.lamps[0].colour = sun; scene.lamps[0].bright = 0.25f + 0.75f * day;

            // what is written: whose burrow, which ear, which ring is which time, and the hours
            written.clear(); const int time = (int) (l.raw ("time") + 0.5f); for (int b = 0; b < be::burrows; ++b) { const auto k = (size_t) b; written.push_back ({ { bx[k] - 0.175f, 0.03f, bz[k] + 0.01f }, std::to_string (b + 1), true, 0.45f + 0.55f * here[k] }); }
            for (int e = 0; e < 2; ++e) written.push_back ({ { ex + (e == 0 ? -0.5f : 0.5f) * apart, 0.90f, ey }, e == 0 ? "L" : "R" });
            // (each ring's time stands on it, all of them one behind the other, where no burrow's mouth is in the way)
            {
                const float mx = 0.5f * (sx + ex), mz = 0.5f * (sy + ey), c = 0.5f * std::hypot (ex - sx, ey - sy), axis = std::atan2 (ey - sy, ex - sx); float way_ = 1.12f, clear = -1; auto on = [&] (float w, float a) { const float e = a > 0 ? c / a : 0, k = std::cos (w - axis), d = a * std::sqrt (std::max (0.0f, (1 - e * e) / (1 - e * e * k * k))); return V3 { mx + d * std::cos (w), 0.0f, mz + d * std::sin (w) }; };
                for (float w : { 1.12f, 1.45f, 2.02f, 0.80f, 1.75f, 2.35f }) { float least = 9; for (int k = 1; k < 20; ++k) { const float a = 0.5f * every * (float) k * S; if (a <= c + 0.01f) continue; const V3 p = on (w, a); if (p.z > D - 0.03f || std::abs (p.x) > W) break; for (int b = 0; b < be::burrows; ++b) least = std::min (least, std::hypot (p.x - bx[(size_t) b] + 0.08f, 1.5f * (p.z - bz[(size_t) b]))); } if (least > clear + 0.02f) { clear = least; way_ = w; if (clear > 0.30f) break; } }
                for (int k = 1; k <= 24; ++k) { const float a = 0.5f * every * (float) k * S; if (a <= c + 0.01f) continue; V3 p = on (way_, a); if (p.z > D - 0.03f || std::abs (p.x) > W) break; p.z += 0.075f; written.push_back ({ p, time > 0 ? be::inNotes (k, time) : std::to_string (k * 50) + " ms", false, 1.0f }); }
            }
            for (int h : { 6, 12, 18 }) { const V3 p = onTrack ((float) h), n = unit (p - V3 { 0, TY, TZ }); written.push_back ({ p + n * (h == 12 ? 0.12f : 0.15f), std::to_string (h), false, 0.9f }); }

            state.assign ({ (float) time, sx, sy, ex, ey, apart, tall, hour, every, up, (float) unit_, crest, l.pale ? 1.0f : 0.0f }); for (int b = 0; b < be::burrows; ++b) { const auto k = (size_t) b; state.insert (state.end(), { bx[k], bz[k], deep[k], here[k], shine_[k] }); } first = false;
        }

        // ---- put where the pointer is (on the window's thread: it asks the controls, and nothing that move() writes)
        bool meets (int part, const figure::Live&, V3 eye, V3 toward, float& value, float& across) const override
        {
            if ((part != weight && part != ears_ && part < cast0) || toward.y > -0.02f) return false; const V3 p = eye + toward * (-eye.y / toward.y); across = p.x / S; value = -p.z / S; return true;
        }
        void settle (int part, const figure::Live& l, float& value, float& across) const override
        {
            if (part < cast0 || l.raw ("time") < 0.5f) return; double x = across, y = value; if (be::toNearestRing (l.raw ("sx"), l.raw ("sy"), l.raw ("ex"), l.raw ("ey"), x, y)) { across = (float) x; value = (float) y; }
        }
        std::string tells (int part, const figure::Live& l) const override
        {
            if (part < cast0) return {}; const int b = part - cast0; if (b < 0 || b >= be::burrows) return {}; if (l.raw (id (b, 3)) < 0.5f) return "nobody at home";
            const double metres = be::way (l.raw ("sx"), l.raw ("sy"), l.raw ("ex"), l.raw ("ey"), l.raw (id (b, 0)), l.raw (id (b, 1))), u = live.unit.load (std::memory_order_relaxed); const int time = (int) (l.raw ("time") + 0.5f);
            const double late = time > 0 && u > 0 ? metres / be::ring * u : metres / be::Soil::of (l.raw ("soil") * 0.01).group (l.raw ("pitch") * std::exp2 (l.raw (id (b, 2)) / 12.0));
            return "heard after " + (time > 0 ? be::inNotes (metres / be::ring, time) + ", " : std::string()) + std::to_string ((int) std::lround (late * 1000.0)) + " ms";
        }
        void tapped (int part) override { if (part >= cast0 && part < cast0 + be::burrows) live.knocks.fetch_or (1 << (part - cast0)); }

        /** Where a burrow's mouth is on the skin, for the tests. */
        V3 mouth (int b) const { return { bx[(size_t) b], 0, bz[(size_t) b] }; }
        static V3 resin() { return hue (0xcdbd9c) * 0.90f; }
        static float depthOf (float voice) { return mix (1.02f, 0.36f, clamp01 ((voice + 12.0f) / 36.0f)); }

    private:
        static constexpr float W = (float) be::wide * 0.5f * S, D = (float) be::deep * 0.5f * S, TY = -0.12f, TZ = -D - 0.16f;
        /** The hours' track: up over the sea bed at noon, and under it at midnight. */
        static V3 onTrack (float h) { const float a = (h - 6.0f) / 24.0f * 2 * pi; return { -(W + 0.34f) * std::cos (a), TY + 0.80f * std::sin (a), TZ }; }
        float at_f() const { return (float) std::fmod (at_, 64.0); }

        /** Ripples in the sand, which stay. */
        static float sand (float x, float z) { const float w = noise ({ x * 1.1f + 7.0f, 0.0f, z * 1.1f }), a = std::sin ((z * 1.0f + 0.35f * x + 1.1f * w) * 11.0f); return 0.0045f * a * (0.35f + 0.65f * noise ({ x * 0.8f, 3.0f, z * 0.8f })) + 0.05f * (noise ({ x * 0.55f, 9.0f, z * 0.55f }) - 0.5f); }
        /** How high the skin stands: the sand, and every wave that is on its way. */
        float lift (float x, float z) const
        {
            float y = 0; for (auto& w : waves)
            {
                const float ox = w.who < 0 ? sx : bx[(size_t) w.who], oz = w.who < 0 ? sy : bz[(size_t) w.who], r = std::sqrt ((x - ox) * (x - ox) + (z - oz) * (z - oz)) / S, t = w.age - r / speed; if (t < 0) continue;
                const float lasts = w.who < 0 ? 0.10f : w.lasts, tail = 0.13f, e = smooth (0.0f, 0.060f, t) * (t < lasts ? 1.0f : std::exp (-(t - lasts) / tail)); if (e < 0.01f) continue;
                y += (w.who < 0 ? 0.050f : 0.020f) * w.loud * e / std::sqrt (1.0f + 0.9f * r) * std::cos (r * 4.4f - crest);
            }
            return 0.085f * std::tanh (y / 0.085f);
        }
        void weave (figure::Shape& s, float every)
        {
            const size_t n = (size_t) ((nx + 1) * (nz + 1)); if (still.size() != n) { still.resize (n); for (int j = 0; j <= nz; ++j) for (int i = 0; i <= nx; ++i) still[(size_t) (j * (nx + 1) + i)] = sand (-W + 2 * W * (float) i / nx, -D + 2 * D * (float) j / nz); }
            if (s.t.empty()) { s.v.resize (n); for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) { const auto a = (std::uint32_t) (j * (nx + 1) + i), b = a + 1, c = a + nx + 1, d = c + 1; s.t.push_back ({ a, d, b }); s.t.push_back ({ a, c, d }); } }
            // (a ring as long as the way from weight to ears itself is no ring but a line between them: it is left out)
            const float straight = std::hypot (ex - sx, ey - sy) / (S * every), none_ = std::abs (straight - std::round (straight)) < 0.06f ? std::round (straight) + 0.25f : 0.0f;
            for (int j = 0; j <= nz; ++j) for (int i = 0; i <= nx; ++i)
            {
                const float x = -W + 2 * W * (float) i / nx, z = -D + 2 * D * (float) j / nz; auto& q = s.v[(size_t) (j * (nx + 1) + i)]; q.p = { x, still[(size_t) (j * (nx + 1) + i)] + (waves.empty() ? 0.0f : lift (x, z)), z };
                const float mid = 0.5f * (ex + ex), path = (std::hypot (x - sx, z - sy) + std::hypot (x - mid, z - ey)) / S; q.u = std::max (none_, path / every); q.v = 0.5f;
            }
            const float dx = 2 * W / nx, dz = 2 * D / nz; auto h = [&] (int i, int j) { return s.v[(size_t) (std::min (nz, std::max (0, j)) * (nx + 1) + std::min (nx, std::max (0, i)))].p.y; };
            for (int j = 0; j <= nz; ++j) for (int i = 0; i <= nx; ++i) s.v[(size_t) (j * (nx + 1) + i)].n = unit ({ -(h (i + 1, j) - h (i - 1, j)) / (2 * dx), 1, -(h (i, j + 1) - h (i, j - 1)) / (2 * dz) });
        }
        /** The cut edge of the skin, along the front and the two sides. */
        void edge (figure::Shape& s)
        {
            s.clear(); Maker m (s); const auto& top = scene[bed].shape.v; auto along = [&] (int n, auto&& of_, V3 out) { m.sheet (n, 1, [&] (float u, float v, Vtx& q) { const V3 p = of_ ((int) std::lround (u * (float) n)); q.p = p + V3 { 0, -0.055f * (1 - v), 0 }; q.n = out; }); };
            along (nx, [&] (int i) { return top[(size_t) (nz * (nx + 1) + i)].p; }, { 0, 0, 1 }); along (nz, [&] (int j) { return top[(size_t) ((nz - j) * (nx + 1) + nx)].p; }, { 1, 0, 0 }); along (nz, [&] (int j) { return top[(size_t) (j * (nx + 1))].p; }, { -1, 0, 0 });
        }
        /** One burrow's cast: a tube that goes down, runs along, and comes up again, wider at the bottom where one can turn round. Each by its own number. */
        void pour (int b, float d)
        {
            auto& s = scene[cast[(size_t) b]].shape; s.clear(); Maker m (s); auto r = [b] (int k) { return hash (b * 977 + 5, k * 131, 7); };
            const float turn = -0.55f + 1.1f * r (1) + (r (7) > 0.5f ? pi : 0.0f), span = 0.26f + 0.14f * r (2) + 0.16f * d, bend = 0.020f + 0.030f * r (3); far_[(size_t) b] = { std::cos (turn) * span, 0, std::sin (turn) * span };
            auto line = [=] (float t) { const float c = std::cos (pi * t), q = std::sin (pi * t), x = 0.5f - 0.5f * std::copysign (std::pow (std::abs (c), 0.62f), c), y = -d * std::pow (std::max (0.0f, q), 0.62f), w = bend * std::sin (t * 2 * pi * 1.5f + (float) b) * std::sin (pi * t); return V3 { std::cos (turn) * span * x - std::sin (turn) * w, y, std::sin (turn) * span * x + std::cos (turn) * w }; };
            m.bent (64, 16, line, [=] (float t) { const float mid = 1.0f - std::abs (2 * t - 1); return 0.032f + 0.030f * smooth (0.62f, 1.0f, mid) + 0.0030f * std::sin (t * 37.0f + (float) b) * std::sin (t * 23.0f + 2.0f * (float) b) + 0.022f * smooth (0.06f, 0.0f, t) - 0.008f * smooth (0.70f, 1.0f, t); }, false);
        }

        struct Wave { int who; float age, lasts, loud; };
        Live& live; be::Soil soil; std::vector<Wave> waves; std::vector<float> still; double clockSeen = -1, at_ = 0;
        int bed = 0, rim = 0, stand = 0, mass = 0, stem[2] {}, ear[2] {}, band[2] {}, bead = 0, halo = 0; std::array<int, be::burrows> cast {}, spots {};
        float sx = 0, sy = 0, ex = 0, ey = 0, apart = 0.6f, tall = 0, hour = 18, speed = 40, fall_ = 0, crest = 0; std::array<V3, be::burrows> far_ {}; std::array<float, be::burrows> bx {}, bz {}, deep {}, here {}, shine_ {}; bool first = true;
    };
}

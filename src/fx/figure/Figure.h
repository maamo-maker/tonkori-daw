#pragma once

#include "FigurePainter.h"
#include <string>

/*  What a figure is: a scene, what it does with the sound (move), and which of its parts are which controls. Standard C++
    only. The machines themselves are in Figures*.h, one family to a file; FigureStage.h puts one in a window. */

namespace tonkori::fx::figure
{
    /** What the sound is doing now, and where the controls stand. */
    struct Live
    {
        double seconds = 0; float dt = 1.0f / 30.0f;
        float in = -90, out = -90, inL = -90, inR = -90, outL = -90, outR = -90;      // dB, as they are this moment
        float turn = 0;                                                             // how much the plug-in says it changes the gain now, dB (0 or less)
        bool running = true;                                                        // false when nothing has been played for a moment: what the plug-in last told of its sound is then over
        float told (int k) const { return running ? of[(size_t) k] : 0.0f; }
        bool pale = false;                                                          // the window's ground is a light one
        float together = 1;                                                         // how alike left and right are, -1 to 1
        std::array<float, 10> band {}, bandOut {};                                  // 0 to 1: how loud each tenth of what can be heard is, before and after
        const float* wave = nullptr; const float* waveIn = nullptr; const float* waveL = nullptr; const float* waveR = nullptr; int waves = 0;  // the last moment of the sound itself
        std::array<float, 32> of {};                                                // what the plug-in tells about itself
        const void* ctx = nullptr; float (*rawOf) (const void*, const char*) = nullptr; float (*placeOf) (const void*, const char*) = nullptr; float (*curveOf) (const void*, float) = nullptr;
        /** A control's value in its own units; and where it stands between its ends, 0 to 1. */
        float raw (const char* id) const { return rawOf != nullptr ? rawOf (ctx, id) : 0.0f; }
        float at (const char* id) const { return placeOf != nullptr ? placeOf (ctx, id) : 0.5f; }
        /** What it does to a pitch, dB; a place from 0 (20 Hz) to 1 (20 kHz). */
        float curve (float place) const { return curveOf != nullptr ? curveOf (ctx, 20.0f * std::pow (1000.0f, place)) : 0.0f; }
        static float placeOfHz (float hz) { return clamp01 (std::log (std::max (1.0f, hz) / 20.0f) / 6.9077553f); }
        static float loud (float db, float floor = -54.0f) { return clamp01 (1.0f - db / floor); }
    };

    class Figure
    {
    public:
        virtual ~Figure() = default;
        /** Puts every moving part where it is now. True while anything still moves. */
        virtual void move (const Live&) = 0;
        /** A part that is a control: dragged up, the control goes up (or down, for sense -1). */
        struct Handle { int part; const char* param; const char* name; float sense = 1.0f; const char* across = nullptr; };       // across: the control that goes with the hand sideways, if any (the same one, for a part that slides along). A sense of 0: it is held, on while it is pressed
        std::vector<Handle> handles;
        Scene scene; const char* says = "";
        /** What it was last drawn with: when nothing of it has changed, nothing is drawn. */
        std::vector<float> state;
        /** Words that stand at a place in the picture: a number on a part, a time on a ring. Put there by move(). */
        struct Word { V3 at; std::string text; bool strong = false; float bright = 1.0f; };
        std::vector<Word> written;
        /** How long it rests after a picture, by what that took; and how many points of its picture to one of the window, at the most. */
        float rests = 1.9f, sharpest = 1.75f;

        // For parts that lie on a plane, and so can be put where the pointer is. These are asked on the window's thread, not move()'s: they may look at the controls (through where), and at nothing that move() writes.
        /** Where the line from the eye meets a part's plane, in the values of its two controls. False: it is not such a part. */
        virtual bool meets (int part, const Live& where, V3 eye, V3 toward, float& value, float& across) const { (void) part; (void) where; (void) eye; (void) toward; (void) value; (void) across; return false; }
        /** Draws it to a place near by that means something. */
        virtual void settle (int part, const Live& where, float& value, float& across) const { (void) part; (void) where; (void) value; (void) across; }
        /** What is written by the pointer while it is held. Nothing: its control's own value. */
        virtual std::string tells (int part, const Live& where) const { (void) part; (void) where; return {}; }
        /** It was clicked, and not moved. */
        virtual void tapped (int part) { (void) part; }

    protected:
        /** Follows a value as a thing with weight does: quick to rise or slow, as told. */
        static float follow (float now, float to, float dt, float up, float down) { return now + (to - now) * (1.0f - std::exp (-dt / std::max (0.001f, to > now ? up : down))); }
        void say (std::initializer_list<float> s) { state.assign (s); }
        static View front (float yaw, float pitch, float half, V3 target, float far = 9.0f) { View v; v.yaw = pi + yaw; v.pitch = pitch; v.distance = far; v.zoom = far / half; v.target = target; return v; }
        static Xf put (V3 p) { Xf x; x.t = p; return x; }
        static Xf turnX (float a) { return Xf::about ({}, { 1, 0, 0 }, a); } static Xf turnY (float a) { return Xf::about ({}, { 0, 1, 0 }, a); } static Xf turnZ (float a) { return Xf::about ({}, { 0, 0, 1 }, a); }
        /** From one point to another, for a rod made from (0,0,0) along y with length 1. */
        static Xf reachTo (V3 a, V3 b) { Xf f = Maker::along (a, b - a); f.cy = f.cy * length (b - a); return f; }
        /** The colour of a pitch, from blue for the lowest to white for air, as everywhere in the app; from 0 (20 Hz) to 1 (20 kHz). */
        static V3 tone (float place)
        {
            static const V3 c[8] { hue (0x3a5cff), hue (0xc048e0), hue (0xe8383c), hue (0xff8a24), hue (0xf2dc3a), hue (0x4ed268), hue (0x42d4e6), hue (0xeef0ff) }; const float x = clamp01 (place) * 7.0f; const int i = std::min (6, (int) x); return mix (c[i], c[i + 1], x - (float) i);
        }
        static V3 amber() { return hue (0xffb35c); }
        /** A plain base: a slab with a smaller one on it, and a screw in each corner. */
        void base (Stuff s, float half, float deep, float x = 0)
        {
            { auto m = scene.still (s); m.block ({ x, 0.07f, 0 }, { half, 0.07f, deep }, 0.03f); m.block ({ x, 0.165f, 0 }, { half - 0.12f, 0.03f, deep - 0.11f }, 0.018f); }
            auto m = scene.still (of::steel()); for (float a : { -1.0f, 1.0f }) for (float b : { -1.0f, 1.0f }) screw (m, { x + a * (half - 0.28f), 0.195f, b * (deep - 0.24f) }, { 0, 1, 0 }, 0.05f);
        }
        /** A body that is only light: it casts no shadow, and its glow is set for every picture. */
        int light_() { const int b = scene.add (of::matt ({ 0.01f, 0.01f, 0.01f }), 0, true); scene[b].casts = false; return b; }
        /** Light in the air: a beam, whose glow is set for every picture. */
        int beam_ (float edge = 1.5f, float fade = 0.0f) { const int b = scene.add (of::air (edge, fade), 0, true); scene[b].casts = false; return b; }
        /** An open cone of it from one point to another. */
        void shine (int body, V3 a, V3 b, float r0, float r1, V3 glow, int round = 28) { auto& q = scene[body]; q.shape.clear(); q.glow = glow; q.shown = glow.x + glow.y + glow.z > 0.004f; if (! q.shown) return; Maker m (q.shape); m.at (Maker::along (a, b - a)); m.turned ({ { r0, 0 }, { r1, length (b - a) } }, round, 0); m.x = {}; }
        /** A strip of steel standing on its edge along a line: two faces and two edges. */
        template <typename Line> static void strip (Maker& m, int n, Line&& line, V3 up, float thick, float tall)
        {
            auto at = [&] (float u, V3& c, V3& s) { const float e = 0.5f / (float) n; c = line (u); s = unit (cross (line (std::min (1.0f, u + e)) - line (std::max (0.0f, u - e)), up)); };
            for (float k : { -1.0f, 1.0f }) { m.sheet (n, 1, [&] (float u, float v, Vtx& q) { V3 c, s; at (u, c, s); q.p = c + s * (k * thick) + up * ((2 * v - 1) * tall); q.n = s * k; }); m.sheet (n, 1, [&] (float u, float v, Vtx& q) { V3 c, s; at (u, c, s); q.p = c + s * ((2 * v - 1) * thick) + up * (k * tall); q.n = up * k; }); }
        }
        /** How loud a pitch is now: a place from 0 to 1 among the ten bands. */
        static float bandAt (const std::array<float, 10>& b, float place) { const float x = std::max (0.0f, std::min (8.999f, place * 10.0f - 0.5f)); const int i = (int) x; return mix (b[(size_t) i], b[(size_t) i + 1], x - (float) i); }
        /** A round knob with a white line, standing up from where it is put; it turns with x. */
        static void knob (Maker& m, float r, float tall) { m.cut ([r] (float a) { return r * (1 + 0.05f * std::cos (a * 20)); }, 0, 0, tall, 200, 0.12f * r); m.disc (r * 0.74f, tall, tall + 0.10f * r, 48, 0.05f * r); }
        /** A hexagon-headed screw standing on a face. */
        static void screw (Maker& m, V3 at, V3 up, float r) { m.at (Maker::along (at, up)); m.cut ([r] (float a) { const float k = std::fmod (a, pi / 3) - pi / 6; return r * 0.88f / std::cos (k); }, 0, 0, r * 0.75f, 48, r * 0.12f); m.disc (r * 1.25f, 0, r * 0.16f, 30, r * 0.05f); m.x = {}; }
    };
}

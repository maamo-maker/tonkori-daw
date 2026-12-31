#pragma once

#include "FigurePainter.h"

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
        float together = 1;                                                         // how alike left and right are, -1 to 1
        std::array<float, 10> band {}, bandOut {};                                  // 0 to 1: how loud each tenth of what can be heard is, before and after
        const float* wave = nullptr; const float* waveIn = nullptr; const float* waveL = nullptr; const float* waveR = nullptr; int waves = 0;  // the last moment of the sound itself
        std::array<float, 16> of {};                                                // what the plug-in tells about itself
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
        struct Handle { int part; const char* param; const char* name; float sense = 1.0f; const char* across = nullptr; };       // across: the control that goes with the hand sideways, if any
        std::vector<Handle> handles;
        Scene scene; const char* says = "";
        /** What it was last drawn with: when nothing of it has changed, nothing is drawn. */
        std::vector<float> state;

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
        /** A hexagon-headed screw standing on a face. */
        static void screw (Maker& m, V3 at, V3 up, float r) { m.at (Maker::along (at, up)); m.cut ([r] (float a) { const float k = std::fmod (a, pi / 3) - pi / 6; return r * 0.88f / std::cos (k); }, 0, 0, r * 0.75f, 48, r * 0.12f); m.disc (r * 1.25f, 0, r * 0.16f, 30, r * 0.05f); m.x = {}; }
    };
}

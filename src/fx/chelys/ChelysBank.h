#pragma once

#include "ChelysFilter.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

/*  What was taken from the recordings of one instrument (docs/CHELYS.md says which recordings, and how): a bank.

    - For every semitone of every string, soft, middling and loud: how strong each of 256 harmonics is at the bridge.
    - Takes: the bow's own noise, lined up with the string's periods so that it can be played at any pitch, and how the stroke's
      ten bands of harmonics, its pitch and its vibrato move from moment to moment.
    - Shorts: staccato, plucked notes, knocks and slides, as recorded.
    - The body: its resonances, worked out from all the notes together. How long each string rings after the bow has left it.

    A bank is read once and never changed; every instance that plays the instrument plays from the same one. */

namespace tonkori::chelys
{
    enum Kind { violin, viola, cello, contrabass, kinds };

    constexpr int harmonics = 256, bands = 10, strings = 4, layers = 3;
    constexpr double framesPerSecond = 200.0;          // of a take's movements

    /** What sets the four apart besides their recordings. */
    struct Trait
    {
        double wolf;                                   // the note the body fights
        double muteShelf, mutePeak, muteLow;           // what a mute on the bridge does, and where
        double toneHigh, toneLow;                      // the two shelves of Tone
        double bowTime;                                // how long a bow lasts, next to the other three
        double bodyTail;                               // seconds the body rings
        double spiccato;                               // how long the bow stays on a bounced note, next to the cello
        double sympathy[strings];                      // seconds for an open string to ring away
    };
    inline constexpr Trait traits[kinds] {
        { 72.0, 1900, 1350, 520, 2600, 330, 1.00, 0.12, 0.76, { 1.5, 1.3, 1.1, 0.9 } },
        { 65.0, 1500, 1050, 420, 2000, 250, 1.00, 0.14, 0.86, { 2.2, 1.9, 1.6, 1.3 } },
        { 53.6, 1150,  780, 310, 1500, 180, 1.00, 0.18, 1.00, { 3.6, 3.0, 2.5, 2.1 } },
        { 44.0,  820,  560, 220, 1100,  95, 0.72, 0.30, 1.35, { 5.0, 4.4, 3.8, 3.2 } } };

    inline double toGain (double db) noexcept                            { return std::exp (db * 0.11512925464970229); }
    inline double clamp (double x, double lo, double hi) noexcept        { return x < lo ? lo : (x > hi ? hi : x); }
    inline double mix (double a, double b, double t) noexcept            { return a + (b - a) * t; }
    inline double ease (double x) noexcept                               { x = clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
    inline double noteHz (double note) noexcept                          { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }

    struct Chance
    {
        std::uint64_t s = 0x9E3779B97F4A7C15ull;
        double unit() noexcept          { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double) (s >> 11) * (1.0 / 9007199254740992.0); }
        double normal() noexcept        { double a = 0.0; for (int i = 0; i < 6; ++i) a += unit(); return (a - 3.0) * 1.4142; }
        int below (int n) noexcept      { return n <= 1 ? 0 : std::min (n - 1, (int) (unit() * n)); }
    };

    //==============================================================================
    /** A recorded stroke. */
    struct Take
    {
        int string = 0, note = 0, layer = 0, attackOnly = 0, frames = 0, perPeriod = 0, periods = 0;
        int loopFrom = 0, loopTo = 0, frameFrom = 0, frameTo = 0;      // what is gone round when the note outlasts the recording: periods, frames
        int vibratoFrames = 0;
        double vibratoHz = 0.0, scale = 0.0;
        const std::int16_t* movement = nullptr, * pitch = nullptr, * vibrato = nullptr, * noise = nullptr;
        int at20 = 0, at12 = 0, at8 = 0;                               // the frames where the stroke has come within so many dB of its level
    };
    /** A recorded short note, 24-bit at 44.1 kHz. */
    struct Short
    {
        int what = 0, note = 0, layer = 0, length = 0, before = 0;     // before: samples of it that come before the note speaks
        double cents = 0.0, scale = 0.0;
        const std::uint8_t* x = nullptr;
    };
    enum ShortKind { staccatoNote, pluckedNote, knock, slideNote };

    class Bank
    {
    public:
        Kind kind = cello;
        int lowest = 36, notes = 49, top = 84, staccatoTop = 0, pluckedTop = 0, bodyPoints = 0;
        double open[strings] {}, reach[strings] {};                    // each string's own note, and how far up it was recorded
        double level = 0.0, staccatoLevel[4] {}, bodyFrom = 55.0, bodyStep = 10.0;
        const std::int16_t* spectra = nullptr;
        const float* noiseLevel = nullptr, * bodyCurve = nullptr, * ringTimes = nullptr;
        std::vector<Take> takes;
        std::vector<Short> shorts;
        std::vector<int> byString[strings][layers], accents[layers], vibratos[strings];
        bool small = false;                                            // the set that comes with the app, not all the recordings

        const Trait& trait() const noexcept { return traits[kind]; }

        /** The body's gain at a frequency, dB. */
        double body (double hz) const noexcept
        {
            const double g = clamp (1200.0 / bodyStep * std::log2 (std::max (hz, 10.0) / bodyFrom), 0.0, bodyPoints - 1.001); const int i = (int) g;
            return mix (bodyCurve[i], bodyCurve[i + 1], g - i);
        }

        /** Takes a bank's file as it is. Nothing, and why, if it is not one, or points outside itself. */
        static std::shared_ptr<const Bank> read (std::vector<std::uint8_t>&& file, std::string& why)
        {
            auto b = std::make_shared<Bank>(); b->data = std::move (file);
            why = b->parse();
            return why.empty() ? b : nullptr;
        }

    private:
        std::vector<std::uint8_t> data;

        template <typename T> static T at (const std::uint8_t* p) noexcept { T v; std::memcpy (&v, p, sizeof (T)); return v; }

        std::string parse()
        {
            const auto* d = data.data(); const size_t n = data.size();
            if (n < 128 || std::memcmp (d, "CHELYS02", 8) != 0) return "not an instrument's recordings";
            std::uint32_t h[12]; std::memcpy (h, d + 8, 48);
            if (h[3] != (std::uint32_t) harmonics || h[4] != (std::uint32_t) bands) return "recordings of another version";
            const size_t numTakes = h[1], numShorts = h[2], blob = at<std::uint32_t> (d + 120);
            bodyPoints = (int) h[5]; bodyFrom = at<float> (d + 56); bodyStep = at<float> (d + 60);
            float tops[strings]; for (int i = 0; i < strings; ++i) { open[i] = at<float> (d + 64 + 4 * i); tops[i] = at<float> (d + 80 + 4 * i); reach[i] = tops[i] - open[i]; }
            top = (int) tops[strings - 1]; lowest = (int) at<std::uint32_t> (d + 96); notes = (int) at<std::uint32_t> (d + 100); kind = (Kind) (at<std::uint32_t> (d + 104) & 3u);
            level = at<float> (d + 108); const double soft = at<float> (d + 112), middling = at<float> (d + 116);
            staccatoLevel[0] = soft + 7.0; staccatoLevel[1] = (soft + middling) / 2.0 + 9.0; staccatoLevel[2] = middling + 10.0; staccatoLevel[3] = level - 24.5 + 6.0;
            if (blob > n || blob < 128 + numTakes * 80 + numShorts * 40 || notes < 2 || notes > 128 || lowest < 0 || lowest > 127 || bodyPoints < 2 || bodyPoints > 100000 || ! (bodyStep > 0.0) || ! (bodyFrom > 0.0)) return "recordings that are not whole";

            bool whole = true;
            auto inside = [&] (size_t offset, size_t bytes, size_t step) { const bool ok = (blob + offset) % step == 0 && offset <= n - blob && bytes <= n - blob - offset; whole = whole && ok; return ok ? d + blob + offset : d; };
            spectra = reinterpret_cast<const std::int16_t*> (inside (h[6], (size_t) strings * (size_t) notes * layers * harmonics * 2, 2));
            noiseLevel = reinterpret_cast<const float*> (inside (h[7], (size_t) strings * (size_t) notes * layers * 4, 4));
            bodyCurve = reinterpret_cast<const float*> (inside (h[8], (size_t) bodyPoints * 4, 4));
            ringTimes = reinterpret_cast<const float*> (inside (h[9], strings * 5 * 4, 4));

            const auto* p = d + 128;
            for (size_t i = 0; i < numTakes && whole; ++i, p += 80)
            {
                std::int32_t v[14]; std::memcpy (v, p, 56); std::uint32_t o[4]; std::memcpy (o, p + 64, 16);
                Take t; t.string = v[0]; t.note = v[1]; t.layer = v[2]; t.attackOnly = v[3]; t.frames = v[4]; t.perPeriod = v[5]; t.periods = v[6];
                t.loopFrom = v[7]; t.loopTo = v[8]; t.frameFrom = v[9]; t.frameTo = v[10]; t.vibratoFrames = v[11]; t.vibratoHz = at<float> (p + 56); t.scale = at<float> (p + 60);
                if (t.string < 0 || t.string >= strings || t.layer < 0 || t.layer >= layers || t.frames < 2 || t.perPeriod < 2 || t.periods < 4 || t.vibratoFrames < 0) return "recordings that are not whole";
                if (t.attackOnly == 0 && ! (t.loopFrom >= 0 && t.loopFrom < t.loopTo && t.loopTo <= t.periods && t.frameFrom >= 0 && t.frameFrom < t.frameTo && t.frameTo <= t.frames)) return "recordings that are not whole";
                t.movement = reinterpret_cast<const std::int16_t*> (inside (o[0], (size_t) t.frames * bands * 2, 2));
                t.pitch = reinterpret_cast<const std::int16_t*> (inside (o[1], (size_t) t.frames * 2, 2));
                t.vibrato = reinterpret_cast<const std::int16_t*> (inside (o[2], (size_t) t.vibratoFrames * 2, 2));
                t.noise = reinterpret_cast<const std::int16_t*> (inside (o[3], (size_t) t.periods * (size_t) t.perPeriod * 2, 2));
                if (! whole) break;
                t.at20 = t.at12 = t.at8 = -1;
                for (int k = 0; k < t.frames && t.at8 < 0; ++k)
                {
                    double e = 0.0; for (int b = 0; b < 7; ++b) e += std::pow (10.0, t.movement[k * bands + b] * 0.001);
                    e = 10.0 * std::log10 (e / 7.0 + 1.0e-9);
                    if (t.at20 < 0 && e > -20.0) t.at20 = k;
                    if (t.at12 < 0 && e > -12.0) t.at12 = k;
                    if (t.at8 < 0 && e > -8.0) t.at8 = k;
                }
                if (t.at20 < 0) t.at20 = 0;
                if (t.at12 < 0) t.at12 = t.at20;
                if (t.at8 < 0) t.at8 = t.at12;
                const int id = (int) takes.size(); takes.push_back (t);
                if (t.attackOnly != 0) { accents[t.layer].push_back (id); continue; }
                byString[t.string][t.layer].push_back (id);
                if (t.vibratoFrames > 100) vibratos[t.string].push_back (id);
            }
            for (size_t i = 0; i < numShorts && whole; ++i, p += 40)
            {
                std::int32_t v[7]; std::memcpy (v, p, 28);
                Short s; s.what = v[0]; s.note = v[1]; s.layer = v[2]; s.length = v[4]; s.before = v[5]; s.cents = at<float> (p + 28); s.scale = at<float> (p + 32);
                if (s.length < 1 || s.before < 0) return "recordings that are not whole";
                s.x = inside (at<std::uint32_t> (p + 36), (size_t) s.length * 3, 1);
                shorts.push_back (s);
                if (s.what == staccatoNote) staccatoTop = std::max (staccatoTop, s.note);
                if (s.what == pluckedNote) pluckedTop = std::max (pluckedTop, s.note);
            }
            if (! whole) return "recordings that are not whole";
            for (auto& s : byString) for (auto& l : s) if (l.empty()) return "recordings that are not whole";
            return {};
        }
    };
}

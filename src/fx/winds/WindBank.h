#pragma once

#include "../chelys/ChelysDsp.h"

/*  What was taken from the recordings of one wind instrument (docs/DONAX.md says which, and how): a bank.

    - For every semitone, soft, middling and loud: how strong each of 256 harmonics is in front of the instrument.
    - Takes: how each tongued note begins and moves (ten bands of harmonics, and its pitch), and its breath, lined up with the
      note's periods so that it can be played at any pitch.
    - How fast each band dies when the breath stops.
    - Shorts: staccato, as recorded.

    The file is laid out as a string instrument's is (chelys/ChelysBank.h), with one string and no body: a wind instrument is
    heard as its harmonics were recorded, and nothing has to be taken off them first. */

namespace tonkori::winds
{
    using chelys::harmonics; using chelys::bands; using chelys::layers; using chelys::framesPerSecond;
    using chelys::Take; using chelys::Short; using chelys::Reader; using chelys::Recorded; using chelys::Period; using chelys::Second;
    using chelys::Taps; using chelys::Filter; using chelys::Chance;
    using chelys::toGain; using chelys::clamp; using chelys::mix; using chelys::ease; using chelys::noteHz;

    /** What was recorded. */
    enum Bore { flute, oboe, clarinet, bassoon, horn, trumpet, trombone, tuba, bores };

    /** What can be played. An instrument twice as long as another and otherwise the same is the same instrument an octave lower:
        its harmonics at a fingering are the other's at that fingering. So the five that no open library has are made from the
        four that were recorded, each `shift` semitones from the fingering to what sounds. (How near that comes, where it can be
        held against the real one: docs/DONAX.md.) */
    struct Instrument
    {
        const char* name; Bore bore; int shift;        // the fingering is this far above what sounds
        int lowest, highest;                           // what it is written for, as it sounds
        bool recorded;                                 // or made longer or shorter
        double swayCents, swayDb, swayHz, swayAfter;   // the vibrato it is usually played with
        double highShelf, lowShelf;                    // the two shelves of Tone
        double level;                                  // next to the flute, dB
        int pedal = 0;                                 // brass: the note of its whole tube with no valve down and the slide in, as it sounds; 0 for a woodwind
        double slurTime = 1.0, slurDip = 0.0;          // next to a woodwind's: how long a slur takes, and how many decibels deeper it dips
        bool isBrass() const noexcept { return pedal > 0; }
    };
    inline constexpr Instrument instruments[] {
        { "Piccolo",        flute,   -12, 74, 108, false, 11.0, 1.7, 5.4, 0.16, 4200.0, 620.0, -1.0 },
        { "Flute",          flute,     0, 59,  98, true,  12.6, 2.3, 5.0, 0.18, 2600.0, 380.0,  0.0 },
        { "Alto flute",     flute,     5, 55,  91, false, 11.0, 2.4, 4.7, 0.20, 2000.0, 290.0, -1.0 },
        { "Oboe",           oboe,      0, 58,  93, true,   5.5, 1.6, 5.3, 0.18, 2800.0, 420.0,  0.0 },
        { "Cor anglais",    oboe,      7, 52,  81, false,  5.0, 1.5, 5.0, 0.22, 2000.0, 290.0,  0.0 },
        { "Clarinet",       clarinet,  0, 50,  91, true,   3.0, 0.6, 5.0, 0.35, 2400.0, 330.0,  0.0 },
        { "Bass clarinet",  clarinet, 12, 34,  77, false,  3.0, 0.6, 4.6, 0.38, 1300.0, 170.0,  0.5 },
        { "Bassoon",        bassoon,   0, 34,  75, true,   7.8, 0.9, 4.6, 0.24, 1600.0, 200.0,  0.0 },
        { "Contrabassoon",  bassoon,  12, 22,  58, false,  6.0, 0.8, 4.2, 0.30,  900.0, 110.0,  1.5 },
        // the brass (docs/CHARONIA.md): four recorded, and three made longer or shorter
        { "Piccolo trumpet", trumpet, -12, 66,  93, false, 5.0, 0.7, 5.4, 0.25, 4200.0, 560.0, -1.0, 60, 1.0, -3.0 },
        { "Trumpet",         trumpet,   0, 54,  86, true,  4.0, 0.6, 5.1, 0.28, 3000.0, 380.0,  0.0, 48, 1.0, -3.3 },
        { "Horn",            horn,      0, 34,  77, true,  1.7, 0.4, 4.6, 0.40, 1800.0, 220.0,  0.0, 29, 1.9, -3.4 },
        { "Trombone",        trombone,  0, 34,  72, true,  3.0, 0.4, 4.6, 0.35, 1900.0, 220.0,  0.0, 34, 2.4, -5.2 },
        { "Bass trombone",   trombone,  5, 29,  65, false, 2.6, 0.4, 4.3, 0.38, 1500.0, 170.0,  0.5, 29, 2.6, -5.2 },
        { "Tuba",            tuba,      0, 30,  65, true,  1.9, 0.3, 4.2, 0.42, 1100.0, 130.0,  0.0, 29, 1.2, -3.4 },
        { "Contrabass tuba", tuba,      7, 23,  58, false, 1.6, 0.3, 4.0, 0.45,  850.0,  95.0,  1.0, 22, 1.4, -3.4 } };
    constexpr int numInstruments = (int) std::size (instruments), numWoodwinds = 9, numBrass = numInstruments - numWoodwinds;

    /** What stands in a brass instrument's bell. What each does to its sound, at six points to the octave from 60 Hz, was measured on the same
        notes with it and without (VSCO 2: a straight mute and a harmon on a trumpet, a stopping mute on a horn). A larger bell's is that
        of the smaller one at lower frequencies, in proportion. */
    enum Mute { noMute, straightMute, harmonMute, stopped, mutes };
    inline constexpr int mutePoints = 52;
    inline constexpr double muteCurve[mutes][mutePoints] { { 0.0 },
        { -30.8, -30.8, -30.8, -30.8, -30.8, -30.8, -30.8, -30.8, -30.8, -30.8, -30.9, -31.0, -30.8, -29.9, -28.3, -26.4, -24.4, -23.3, -22.8, -22.2, -21.2, -19.8, -18.5, -17.5, -17.1, -16.7, -15.5, -13.4, -10.8, -7.8, -4.7, -2.5, -1.7, -0.8, 0.9, 2.6, 3.3, 3.5, 3.2, 2.5, 1.9, 2.0, 1.9, 1.3, -0.3, -2.0, -2.0, -0.8, 0.4, 0.9, 1.0, 1.0 },
        { -8.0, -8.0, -8.0, -8.0, -8.0, -8.0, -8.0, -8.0, -8.0, -8.0, -7.9, -7.9, -8.1, -9.2, -11.1, -13.0, -14.9, -17.0, -19.2, -21.8, -24.2, -26.5, -28.6, -30.5, -32.0, -33.0, -33.0, -31.3, -25.4, -18.4, -11.7, -6.2, -2.5, -1.4, -2.7, -3.5, -0.7, 3.5, 6.0, 6.3, 5.4, 4.2, 3.0, 4.2, 6.7, 7.5, 6.9, 7.6, 9.9, 10.0, 10.0, 10.0 },
        { 2.0, 2.0, 2.0, 2.0, 2.0, 1.8, 1.2, -1.1, -4.5, -6.1, -5.2, -3.4, -1.2, 1.2, 2.9, 2.8, 2.1, 2.0, 2.2, 2.4, 2.4, 2.3, 3.2, 5.8, 10.4, 15.9, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 20.0, 19.2, 13.4, 8.4, 4.3, 2.4, 1.2, 0.4, 0.2, 0.2 } };
    /** How much lower a mute's curve stands for this instrument than for the one it was measured on. */
    inline double muteScale (const Instrument& what, int mute) noexcept
    {
        const double own = mute == stopped ? 1.0 : (what.bore == horn ? 1.9 : (what.bore == trombone ? 2.0 : (what.bore == tuba ? 3.4 : 1.0)));
        return own * std::exp2 (what.shift / 12.0) * (mute == stopped && what.bore == trumpet ? 0.6 : 1.0);
    }

    /** How a brass player has a note: on which of the tube's harmonics, and by how many semitones the valves or the slide make the tube longer.
        The 7th, the 11th and the 13th are out of tune and are left out, as players leave them out. */
    struct Blown { int harmonic = 2, longer = 0; };
    inline Blown blownAs (const Instrument& what, double pitch) noexcept
    {
        for (int n = pitch < what.pedal + 0.6 ? 1 : 2; n <= 24; ++n)
        {
            if (n == 7 || n == 11 || n == 13 || n == 14) continue;
            const double open = what.pedal + 12.0 * std::log2 ((double) n); if (open >= pitch - 0.6) return { n, std::clamp ((int) std::lround (open - pitch), 0, 11) };       // (six semitones by three valves or seven positions; more with a fourth)
        }
        return { 24, 0 };
    }
    inline const Instrument& instrumentAt (int i) noexcept { return instruments[std::clamp (i, 0, numInstruments - 1)]; }

    class Bank
    {
    public:
        Bore bore = flute;
        int lowest = 59, notes = 40, shortsTop = -1;
        double level[layers] {};                                       // the middle of the range at each loudness, dB
        const std::int16_t* spectra = nullptr;
        const float* noiseLevel = nullptr, * dying = nullptr;          // dB; seconds for a band to fall by 60 dB
        std::vector<Take> takes;
        std::vector<Short> shorts;
        std::vector<int> byLayer[layers];
        std::vector<double> power;                                     // every note's loudness at every layer, all its harmonics together, dB
        bool small = false;                                            // the set that comes with the app, not all the recordings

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
            const auto* d = data.data(); const size_t n = data.size(); const std::string broken = "recordings that are not whole";
            if (n < 128 || std::memcmp (d, "CHELYS02", 8) != 0) return "not an instrument's recordings";
            std::uint32_t h[12]; std::memcpy (h, d + 8, 48);
            if (h[0] != 101u || h[3] != (std::uint32_t) harmonics || h[4] != (std::uint32_t) bands) return "recordings of another version";
            const size_t numTakes = h[1], numShorts = h[2], blob = at<std::uint32_t> (d + 120);
            lowest = (int) at<std::uint32_t> (d + 56); notes = (int) at<std::uint32_t> (d + 60); const auto what = at<std::uint32_t> (d + 64);
            for (int k = 0; k < layers; ++k) level[k] = at<float> (d + 68 + 4 * k);
            if (what >= (std::uint32_t) bores || numTakes > 100000 || numShorts > 100000 || blob > n || blob < 128 + numTakes * 80 + numShorts * 40 || notes < 2 || notes > 128 || lowest < 0 || lowest > 127) return broken;
            for (double l : level) if (! std::isfinite (l) || l < -120.0 || l > 20.0) return broken;
            bore = (Bore) what;

            bool whole = true;
            auto inside = [&] (size_t offset, size_t bytes, size_t step) { const bool ok = (blob + offset) % step == 0 && offset <= n - blob && bytes <= n - blob - offset; whole = whole && ok; return ok ? d + blob + offset : d; };
            spectra = reinterpret_cast<const std::int16_t*> (inside (h[6], (size_t) notes * layers * harmonics * 2, 2));
            noiseLevel = reinterpret_cast<const float*> (inside (h[7], (size_t) notes * layers * 4, 4));
            dying = reinterpret_cast<const float*> (inside (h[9], layers * bands * 4, 4));
            if (! whole) return broken;
            for (int i = 0; i < notes * layers; ++i) if (! std::isfinite (noiseLevel[i]) || noiseLevel[i] > 40.0f) return broken;
            for (int i = 0; i < layers * bands; ++i) if (! (dying[i] > 0.0f && dying[i] < 30.0f)) return broken;

            const auto* p = d + 128;
            for (size_t i = 0; i < numTakes; ++i, p += 80)
            {
                std::int32_t v[14]; std::memcpy (v, p, 56); std::uint32_t o[4]; std::memcpy (o, p + 64, 16);
                Take t; t.note = v[1]; t.layer = v[2]; t.frames = v[4]; t.perPeriod = v[5]; t.periods = v[6]; t.loopFrom = v[7]; t.loopTo = v[8]; t.frameFrom = v[9]; t.frameTo = v[10]; t.scale = at<float> (p + 60);
                if (t.note < 0 || t.note > 127 || t.layer < 0 || t.layer >= layers || t.frames < 2 || t.frames > 1000000 || t.perPeriod < 2 || t.perPeriod > 100000 || t.periods < 4 || t.periods > 10000000 || ! std::isfinite (t.scale) || std::abs (t.scale) > 1.0
                    || ! (t.loopFrom >= 0 && t.loopFrom < t.loopTo && t.loopTo <= t.periods && t.frameFrom >= 0 && t.frameFrom < t.frameTo && t.frameTo <= t.frames)) return broken;
                t.movement = reinterpret_cast<const std::int16_t*> (inside (o[0], (size_t) t.frames * bands * 2, 2));
                t.pitch = reinterpret_cast<const std::int16_t*> (inside (o[1], (size_t) t.frames * 2, 2));
                t.noise = reinterpret_cast<const std::int16_t*> (inside (o[3], (size_t) t.periods * (size_t) t.perPeriod * 2, 2));
                if (! whole) return broken;
                t.at20 = t.at12 = t.at8 = -1;
                for (int k = 0; k < t.frames && t.at8 < 0; ++k)
                {
                    double e = 0.0; for (int b = 0; b < 5; ++b) e += std::pow (10.0, t.movement[k * bands + b] * 0.001);
                    e = 10.0 * std::log10 (e / 5.0 + 1.0e-9);
                    if (t.at20 < 0 && e > -24.0) t.at20 = k;
                    if (t.at12 < 0 && e > -12.0) t.at12 = k;
                    if (t.at8 < 0 && e > -5.0) t.at8 = k;
                }
                if (t.at20 < 0) t.at20 = 0;
                if (t.at12 < 0) t.at12 = t.at20;
                if (t.at8 < 0) t.at8 = t.at12;
                byLayer[t.layer].push_back ((int) takes.size()); takes.push_back (t);
            }
            for (size_t i = 0; i < numShorts; ++i, p += 40)
            {
                std::int32_t v[7]; std::memcpy (v, p, 28);
                Short s; s.what = v[0]; s.note = v[1]; s.layer = v[2]; s.length = v[4]; s.before = v[5]; s.cents = at<float> (p + 28); s.scale = at<float> (p + 32);
                if (s.length < 1 || s.length > 100000000 || s.before < 0 || s.before >= s.length || s.note < 0 || s.note > 127 || s.layer < 0 || s.layer > 3 || ! std::isfinite (s.cents) || std::abs (s.cents) > 200.0 || ! std::isfinite (s.scale) || std::abs (s.scale) > 4.0) return broken;
                s.x = inside (at<std::uint32_t> (p + 36), (size_t) s.length * 3, 1); if (! whole) return broken;
                shorts.push_back (s); shortsTop = std::max (shortsTop, s.note);
            }
            for (auto& l : byLayer) if (l.empty()) return broken;

            power.resize ((size_t) notes * layers);
            for (size_t i = 0; i < power.size(); ++i) { double e = 0.0; for (int k = 0; k < harmonics; ++k) e += std::pow (10.0, spectra[i * harmonics + (size_t) k] * 0.001); power[i] = 10.0 * std::log10 (e + 1.0e-20); }
            return {};
        }
    };
}

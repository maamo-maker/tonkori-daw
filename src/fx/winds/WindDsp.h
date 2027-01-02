#pragma once

#include "WindBank.h"

/*  A column of air and the breath that keeps it sounding. docs/DONAX.md tells how each number here was measured.

    As with the strings (chelys/ChelysDsp.h) a note is not a recording played back. Its harmonics are set every 2.7 ms from what
    the recordings say they are at this fingering and this loudness, and the sound goes from one set to the next; so a breath goes
    on through any number of notes, a swell brightens as it grows, and a slur is a change of fingers in one breath. How a tongued
    note begins, how it moves and the sound of the breath itself are recorded. Short notes are the recordings themselves.

    The same promises hold: a note at sample k sounds from sample k, the host's block size changes nothing, all of it is 64-bit,
    nothing allocates, locks or waits once prepare() has returned, and the same notes give the same sound to the bit. */

namespace tonkori::winds
{
    enum Setting
    {
        dynamics, expression, vibrato, vibratoSpeed, vibratoDelay, vibratoSwells, edge, breath, tongue, attackSpeed, releasing, tightness, slides, slurSpeed,
        phrasing, intonation, players, looseness, stageWidth, tuning, transpose, bend, bendRange, touch, trillWidth, trillSpeed, flutterSpeed, tonguingSpeed,
        human, velocityCurve, sustain, tone, size, chords, mute, swellTime, settings
    };
    enum Articulation { legato, longNotes, portato, accent, echo, flutter, growl, trill, bisbigliando, staccato, doubleTongue, glissando, fall, breathOnly, rip, fortepiano, swell, articulations };

    inline double ordinary (int setting) noexcept
    {
        switch (setting)
        {
            case dynamics: return 0.6;         case expression: return 1.0;    case vibrato: return 1.0;       case vibratoSpeed: return 1.0;
            case vibratoDelay: return 1.0;     case vibratoSwells: return 1.0; case breath: return 1.0;        case tongue: return 1.0;
            case releasing: return 1.0;        case tightness: return 0.6;     case phrasing: return 0.5;      case intonation: return 0.5;
            case players: return 1.0;          case looseness: return 0.5;     case stageWidth: return 0.5;    case bendRange: return 2.0;
            case trillWidth: return 2.0;       case trillSpeed: return 7.0;    case flutterSpeed: return 24.0; case tonguingSpeed: return 9.0;
            case human: return 1.0;            case velocityCurve: return 1.0; case swellTime: return 1.5;        default: return 0.0;
        }
    }

    constexpr int mostPlayers = 12, mostInLine = 4;

    /** Whether notes that touch are one breath: the fingers change, and the tongue stays out of it. */
    inline bool isSlurred (int art) noexcept { return art != longNotes && art != portato && art != accent && art != staccato && art != doubleTongue && art != rip && art != fortepiano && art != swell; }

    //==============================================================================
    /** How each of up to twelve players is heard, left and right: an instrument is a hand's length to a man's length of holes, and every
        hole sounds, each a little later than its neighbour. No two players' instruments are the same, and each has a colour. */
    struct Voices
    {
        struct One { Taps left, right; };
        std::array<One, mostPlayers> of;

        static int blockFor (double rate) noexcept { return chelys::Bodies::blockFor (rate); }
        static int length (double rate) noexcept   { return (int) (1024.0 * std::max (1.0, rate / 48000.0)); }

        Voices (const Instrument& what, double rate, double width)
        {
            const int block = blockFor (rate), n = acoustics::nextPow2 ((int) (4096.0 * rate / 50000.0)), half = n / 2; acoustics::Fft fft (n);
            const double low = noteHz (what.lowest), holes = what.isBrass() ? 0.3 : 1.0, perBin = n * 48000.0 / (4096.0 * rate); std::vector<acoustics::cd> own ((size_t) half + 1), bins ((size_t) half + 1); std::vector<double> x ((size_t) n);
            for (int which = 0; which < mostPlayers; ++which)
            {
                // the colour: a slow curve of a decibel or two, as soon as it can answer (minimum phase). The soloist's is the recorded one
                Chance c; c.s = 0xA24BAED4963EE407ull * (std::uint64_t) (which + 3) + 9ull; for (int i = 0; i < 20; ++i) c.unit();
                double node[14]; for (double& v : node) v = which == 0 ? 0.0 : clamp (c.normal(), -2.0, 2.0) * 1.2;
                for (int i = 0; i <= half; ++i) { const double o = clamp (std::log2 (std::max (i * rate / n, 40.0) / 80.0) * 1.5, 0.0, 12.999); const int k = (int) o; own[(size_t) i] = acoustics::cd (mix (node[k], node[k + 1], ease (o - k)) * 0.11512925464970229, 0.0); }
                fft.inverse (own.data(), x.data());
                for (int i = 1; i < half; ++i) { x[(size_t) i] *= 2.0; x[(size_t) (n - i)] = 0.0; }
                fft.forward (x.data(), own.data());

                for (int side = 0; side < 2; ++side)
                {
                    Chance both, alone; both.s = 0x1234567ull * (std::uint64_t) (which * 2 + 3) + 177ull; alone.s = 0x9876543ull * (std::uint64_t) (which * 2 + side + 5) + 113ull;
                    for (int i = 0; i < 20; ++i) { both.unit(); alone.unit(); }
                    double phase = 0.0, a = 0.0, b = 0.0, a1 = 0.5, b1 = 0.5; int drawn = -1; const double turn = 1.0 - std::pow (0.65, 1.0 / perBin);
                    for (int i = 0; i <= half; ++i)
                    {
                        const double hz = i * rate / n; for (const int step = (int) (i / perBin); drawn < step;) if (++drawn % 3 == 0) { a1 = both.unit(); b1 = alone.unit(); }
                        a += (a1 - a) * turn; b += (b1 - b) * turn;
                        const double late = 0.0004 + 0.0022 * holes * a * ease ((hz - low * 1.4) / (low * 4.6)) + width * 0.0024 * b * ease ((hz - low * 2.0) / (low * 3.0 + 500.0));
                        phase -= 2.0 * acoustics::pi * late * rate / n;
                        bins[(size_t) i] = std::polar (std::exp (own[(size_t) i].real()), own[(size_t) i].imag() + phase);
                    }
                    bins[0] = acoustics::cd (std::abs (bins[0]), 0.0); bins[(size_t) half] = acoustics::cd (bins[(size_t) half].real(), 0.0);
                    fft.inverse (bins.data(), x.data());
                    const int taps = length (rate);
                    for (int i = 0; i < taps; ++i) if (i > taps * 0.7) x[(size_t) i] *= 0.5 + 0.5 * std::cos (acoustics::pi * (i - taps * 0.7) / (taps * 0.3));
                    (side == 0 ? of[(size_t) which].left : of[(size_t) which].right) = Taps (x.data(), taps, block);
                }
            }
        }
    };

    //==============================================================================
    /** What the players have in common. */
    struct Shared
    {
        const Bank* bank = nullptr; const Instrument* what = &instruments[1];
        double rate = 48000.0;
        int hop = 128;
        std::array<double, settings> set {};
        int bandOf[harmonics + 1] {};
        double bandPart[harmonics + 1] {}, octaves[harmonics + 1] {};
        Period period;

        Shared()
        {
            static constexpr double centre[bands] { 1, 2, 3, 4, 5.5, 8, 12, 18.5, 31, 75 };
            for (int k = 1; k <= harmonics; ++k)
            {
                octaves[k] = std::log2 ((double) k);
                int b = 0; while (b + 1 < bands && centre[b + 1] <= k) ++b;
                bandOf[k] = b; bandPart[k] = b + 1 < bands ? clamp (std::log (k / centre[b]) / std::log (centre[b + 1] / centre[b]), 0.0, 1.0) : 0.0;
            }
            for (int i = 0; i < settings; ++i) set[(size_t) i] = ordinary (i);
        }
        double operator[] (Setting s) const noexcept { return set[(size_t) s]; }
        /** The fingering of a note that sounds at `pitch`: where in the recordings it stands. A larger bore than usual is fingered higher. */
        double fingering (double pitch) const noexcept { return clamp (pitch + what->shift + set[size] * 5.0 - bank->lowest, 0.0, bank->notes - 1.001); }
        /** How loud a note is, all its harmonics together, at a loudness between the recorded ones. */
        double power (double finger, double loud) const noexcept
        {
            const int i = (int) finger; const double f = finger - i; const int l = loud < 1.0 ? 0 : 1; const auto* p = bank->power.data() + i * layers + l;
            const double a = mix (p[0], p[layers], f), b = mix (p[1], p[layers + 1], f); return a + (b - a) * (loud - l);
        }
        /** What the mute in the bell does at so many octaves over 60 Hz, dB. */
        double muted (int which, double octave) const noexcept
        {
            const double x = clamp ((octave - muteDown) * 6.0, 0.0, mutePoints - 1.001); const int i = (int) x; return muteCurve[which][i] + (muteCurve[which][i + 1] - muteCurve[which][i]) * (x - i);
        }
        double muteDown = 0.0;           // how many octaves lower the curve stands for this instrument
        /** A flute is twelve decibels louder at its top than at its bottom, and a player evens out a part of that: a third of it here. */
        double evened (double finger) const noexcept { return -0.35 * (power (finger, 2.0) - bank->level[2]); }
    };

    //==============================================================================
    class Column
    {
    public:
        enum class From { silence, tongued };

        void belongTo (Shared& s, Chance& c) noexcept { shared = &s; chance = &c; }
        void rest() noexcept
        {
            active = blowing = hasPeriod = trillUp = inHop = false; note = -1; articulation = legato; target = from = pitch = 69.0; glide = 1.0; glideTime = 0.012; glideShape = 0.0;
            phase = hz = hzFrom = hzTo = loudness = age = sinceNote = sway = 0.0; u = 1.0; stroke = {}; now = tableNow = 0; vibratoAt = vibratoDepth = vibratoWander = cents = 0.0;
            dipAge = 9.0; dipWidth = 0.012; dipDepth = offAtFirst = offAfter = bendBy = trillAt = drift = burst = accentBy = noteGain = gainBy = 0.0; burstTime = 0.03; strokeAge = 9.0;
            offAfterSeconds = -1.0; fallAge = -1.0; fallTime = 0.4; fallBy = 4.0; muteIn = mutedBy = 0.0; ripFrom = ripTo = 1; flutterAt = growlAt = growlNow = growlTo = repeatAt = 0.0; repeats = 0;
            for (auto& j : noiseNow) j.fill (0.0);
            for (auto& j : noiseTo) j.fill (0.0);
        }

        // what the player asks about it
        bool active = false, blowing = false;
        int note = -1, articulation = legato;
        double target = 69.0, pitch = 69.0, cents = 0.0, sway = 0.0, bendBy = 0.0, sinceNote = 0.0, loudness = 0.0, vibratoDepth = 0.0;
        // what the player sets on it
        double offAfterSeconds = -1.0, gainBy = 0.0, accentBy = 0.0;

        void dip (double width, double db) noexcept { dipAge = 0.0; dipWidth = width; dipDepth = db; }

        /** A note with the tongue. */
        void begin (int key, double at, double loud, From how, double speed, int art) noexcept
        {
            const bool was = active; const double old = pitch;
            articulation = art; note = key; target = at; active = blowing = true; if (! was) age = 0.0;
            sinceNote = 0.0; offAfterSeconds = -1.0; fallAge = -1.0; bendBy = (*shared)[bend] * (*shared)[bendRange]; aim();
            if (was) { from = old; glide = 0.0; glideTime = 0.006; glideShape = 0.0; }
            else { from = pitch = at; glide = 1.0; phase = chance->unit(); hasPeriod = false; hz = 0.0; u = loud; for (auto& q : stroke) q.on = false; }
            if (how == From::silence) { vibratoDepth = 0.0; vibratoAt = chance->unit() * 0.25; } else vibratoDepth *= 0.3;
            blow (loud, how, speed); trillAt = 0.0; trillUp = false; dipDepth = 0.0; drift = 0.0; flutterAt = 0.0; repeatAt = 0.0; repeats = 0;
            if (how == From::tongued) tongueStops (art == portato ? 0.5 : 1.0);
        }
        /** Another fingering in the same breath. */
        void slur (int key, double at, double seconds, double shape, double width, double dipDb) noexcept
        {
            from = pitch; note = key; target = at; glide = 0.0; glideTime = seconds; glideShape = shape; dip (width, dipDb); vibratoDepth *= 0.45; sinceNote = 0.0; fallAge = -1.0; blowing = true; aim();
            burst = std::max (burst, 2.5 + 2.0 * chance->unit()); burstTime = 0.012;
            noteGain = noteGain * 0.5 + chance->normal() * 0.35 * (*shared)[human]; trillAt = 0.0; trillUp = false;
        }
        /** The tongue again, on the same note. */
        void tongueAgain (double loud, double speed, double weight) noexcept { blow (loud, From::tongued, speed); tongueStops (weight); }
        void release (double longer) noexcept
        {
            blowing = false;
            for (auto& q : stroke) if (q.on && ! q.ending) { q.ending = true; q.longer = longer; }
        }
        /** The breath comes back before the note has died. */
        void breatheOn() noexcept { blowing = true; for (auto& q : stroke) if (q.on && q.ending) { q.gainTo = 0.0; q.gainRate = 1.0 / 0.03; } }
        /** Up through the tube's own harmonics before it settles on the note. */
        void ripUp() noexcept { const auto b = blownAs (*shared->what, target); ripTo = b.harmonic; ripFrom = std::max (b.harmonic > 3 ? 2 : 1, b.harmonic / 2); ripTime = 0.05 + 0.036 * (ripTo - ripFrom); glide = 1.0; }
        void letFall (double semitones, double seconds) noexcept { fallAge = 0.0; fallTime = seconds; fallBy = semitones; }

        void beginHop (double loud) noexcept;
        /** n samples of it: its harmonics, and its breath. */
        void write (int at, int n, double* toTone, double* toNoise) noexcept;
        void endHop() noexcept;
        void cutHop (int at) noexcept;

    private:
        struct Stroke
        {
            bool on = false, ending = false;
            std::array<Reader, layers> layer;
            double age = 0.0, gain = 0.0, gainTo = 1.0, gainRate = 1.0, speed = 1.0, loud = 1.0, longer = 1.0, noise = 1.0;
            std::array<double, bands> fallen {};
        };
        Shared* shared = nullptr; Chance* chance = nullptr;
        double from = 69.0, glide = 1.0, glideTime = 0.012, glideShape = 0.0, phase = 0.0, hz = 0.0, u = 1.0, age = 0.0;
        std::array<Stroke, 2> stroke; int now = 0;
        std::array<std::array<double, Period::longest + 4>, 2> table {}; std::array<int, 2> tableSize { 2048, 2048 }; int tableNow = 0; bool hasPeriod = false;
        double vibratoAt = 0.0, vibratoWander = 0.0, dipAge = 9.0, dipWidth = 0.012, dipDepth = 0.0, offAtFirst = 0.0, offAfter = 0.0;
        double trillAt = 0.0, drift = 0.0, burst = 0.0, burstTime = 0.03, noteGain = 0.0, strokeAge = 9.0, fallAge = -1.0, fallTime = 0.4, fallBy = 4.0, flutterAt = 0.0, repeatAt = 0.0;
        int repeats = 0, ripFrom = 1, ripTo = 1; double ripTime = 0.1, muteIn = 0.0, mutedBy = 0.0; int muteNow = noMute; bool trillUp = false;
        // the hop being written
        bool inHop = false; double hzFrom = 0.0, hzTo = 0.0, growlAt = 0.0, growlNow = 0.0, growlTo = 0.0;
        std::array<std::array<double, layers>, 2> noiseNow {}, noiseTo {};
        std::array<double, harmonics + 1> amplitude {};

        static double weight (int layer, double loud) noexcept { return std::max (0.0, 1.0 - std::abs (clamp (loud, 0.0, 2.0) - layer)); }
        void aim() noexcept { const double k = (*shared)[intonation]; offAtFirst = chance->normal() * 5.0 * k; offAfter = chance->normal() * 2.8 * k; }
        void tongueStops (double weight) noexcept { dip (0.013, -17.0 * weight); burst = std::max (burst, 4.0 * (*shared)[tongue]); burstTime = 0.020; }

        /** The recorded beginning to take: this fingering's, or, so that no two notes are one, a neighbour's. */
        const Take& nearest (int layer, double besides) const noexcept
        {
            const auto& bank = *shared->bank; const double want = shared->fingering (target) + bank.lowest + besides; int best = bank.byLayer[layer][0]; double far = 1.0e9;
            for (int id : bank.byLayer[layer]) if (const double d = std::abs (bank.takes[(size_t) id].note - want); d < far) { far = d; best = id; }
            return bank.takes[(size_t) best];
        }
        void blow (double loud, From how, double speed) noexcept
        {
            now ^= 1; Stroke& a = stroke[(size_t) now]; Stroke& b = stroke[(size_t) (now ^ 1)];
            if (b.on) { b.gainTo = 0.0; b.gainRate = 1.0 / (b.ending ? 0.025 : 0.010); }
            a = {}; a.on = true; a.loud = loud; a.speed = speed; const double besides = (chance->unit() * 2.0 - 1.0) * 2.4 * std::min (1.0, (*shared)[human]);
            for (int k = 0; k < layers; ++k) { const Take& t = nearest (k, besides); a.layer[(size_t) k].start (t, how == From::silence ? std::max (0, t.at20 - 2) : t.at12); }
            a.gain = how == From::silence ? 0.6 : 0.0; a.gainRate = 1.0 / (how == From::silence ? 0.005 : 0.010); strokeAge = 0.0;
            burst = (how == From::silence ? 2.0 : 3.5) * (*shared)[tongue] * mix (0.6, 1.3, clamp (loud / 2.0, 0.0, 1.0)); burstTime = 0.035; noteGain = chance->normal() * 0.7 * (*shared)[human];
        }
    };

    inline void Column::beginHop (double loud) noexcept
    {
        inHop = false;
        if (! active) return;
        const auto& set = *shared; const auto& bank = *shared->bank; const auto& what = *shared->what; const double dt = shared->hop / shared->rate;
        age += dt; sinceNote += dt;
        if (articulation == echo) loud = std::min (loud, 0.9) - 0.55;
        // loud at once and then soft; and from soft to loud over as long as it is told
        if (articulation == fortepiano) loud = mix (std::max (loud, 1.0) + 0.35, std::min (loud, 1.3) - 0.95, ease ((sinceNote - 0.07) / 0.22));
        if (articulation == swell) { const double x = clamp (sinceNote / std::max (0.1, set[swellTime]), 0.0, 1.0); loud = mix (-0.35, std::max (loud, 1.0) + 0.45, std::pow (x, 1.6)); }

        // ---- the tongue, when it goes on by itself
        if (articulation == doubleTongue && blowing)
        {
            const double one = 1.0 / std::max (1.0, set[tonguingSpeed]); repeatAt += dt;
            if (repeatAt >= one) { repeatAt -= one; ++repeats; tongueAgain (loud + (repeats % 2 == 0 ? 0.0 : -0.12), 2.4, repeats % 2 == 0 ? 1.0 : 0.85); }      // (ta, ka: the second is softer)
        }

        // ---- the pitch: the fingers, the trill, the fall, the vibrato, how far off it is
        if (glide < 1.0) glide = std::min (1.0, glide + dt / glideTime);
        double at = mix (from, target, glideShape > 0.0 ? std::pow (ease (glide), 1.0 + glideShape * 0.4) : ease (glide)), colour = 0.0, other = 0.0;
        if ((articulation == trill || articulation == bisbigliando) && blowing && sinceNote > 0.04)
        {
            const double r = set[trillSpeed] * mix (0.72, 1.0, ease (sinceNote / 0.6)); trillAt += dt * r * 2.0;              // (it gathers speed)
            if (trillAt >= 1.0) { trillAt -= 1.0; trillAt += chance->normal() * 0.05; trillUp = ! trillUp; }
            const double k = ease (trillAt / (r * 2.0) / 0.009), up = trillUp ? k : 1.0 - k;
            if (articulation == trill) at += up * set[trillWidth]; else { colour = up * -0.35; other = up * -9.0; }               // (one note, two fingerings of it)
        }
        double fallDb = 0.0;
        if (articulation == rip && blowing && sinceNote < ripTime && ripTo > ripFrom)
        {
            // (the lips pass from one harmonic to the next, each a little before the last has gone)
            const double x = std::pow (sinceNote / ripTime, 0.85) * (ripTo - ripFrom); const int k = ripFrom + (int) x; const double f = x - std::floor (x), a = std::log2 ((double) k / ripTo), b = std::log2 ((double) std::min (k + 1, ripTo) / ripTo);
            at = target + 12.0 * mix (a, b, ease ((f - 0.55) / 0.45)); fallDb = -3.0 * (1.0 - sinceNote / ripTime);
        }
        if (fallAge >= 0.0)
        {
            fallAge += dt; const double k = fallAge / fallTime; at -= fallBy * std::pow (clamp (k, 0.0, 1.0), 1.5); fallDb = -20.0 * k * k;
            if (k >= 1.0) { fallAge = -1.0; target = at; from = at; glide = 1.0; release (0.3); }
        }
        // the mute goes in and comes out in a twentieth of a second
        if (const int m = std::clamp ((int) std::lround (set[mute]), 0, mutes - 1); m != muteNow) { muteIn = std::max (0.0, muteIn - dt / 0.05); if (muteIn <= 0.0) muteNow = m; } else if (muteNow != noMute && muteIn < 1.0) muteIn = age < 0.01 ? 1.0 : std::min (1.0, muteIn + dt / 0.05);
        const bool still = articulation == trill || articulation == bisbigliando || articulation == flutter || articulation == doubleTongue || articulation == echo;
        double swell = 1.0; if (set[vibratoSwells] > 0.5) swell = mix (0.62, 1.22, clamp (u / 2.0, 0.0, 1.0));
        const double wait = set[vibratoDelay] * what.swayAfter, depthTo = still || ! blowing ? 0.0 : ease ((sinceNote - wait * 0.6) / (wait * 1.1 + 0.12));
        vibratoDepth += (depthTo - vibratoDepth) * (1.0 - std::exp (-dt / (depthTo > vibratoDepth ? 0.10 : 0.05)));
        vibratoWander += -vibratoWander * 1.5 * dt + chance->normal() * std::sqrt (dt) * 0.12 * set[human];
        vibratoAt += dt * what.swayHz * set[vibratoSpeed] * mix (0.95, 1.06, clamp (u / 2.0, 0.0, 1.0)) * (1.0 + 0.35 * vibratoWander) * mix (0.90, 1.0, ease (sinceNote / 0.9)); vibratoAt -= std::floor (vibratoAt);
        const double depth = set[vibrato] * vibratoDepth * swell * (1.0 + 0.5 * vibratoWander), turn = 2.0 * acoustics::pi * vibratoAt;
        const double push = depth * what.swayDb * (std::sin (turn) + 0.14 * std::sin (2.0 * turn + 0.7));                  // (the breath pushes: louder, brighter, and a little later higher)
        sway = depth * std::sin (turn); cents = depth * what.swayCents * std::sin (turn - 0.5);
        drift += (-drift * 0.6 * dt) + chance->normal() * std::sqrt (dt) * 1.3 * set[human];
        const double off = offAtFirst * std::exp (-sinceNote / 0.07) + offAfter;

        // ---- the strokes of the tongue: how loud each band of harmonics is, as the recorded notes begin and move
        u += (loud - u) * (1.0 - std::exp (-dt / 0.014));
        const double finger = shared->fingering (at + bendBy);
        const double slope = std::max (4.0, shared->power (finger, std::floor (clamp (u, 0.0, 1.0)) + 1.0) - shared->power (finger, std::floor (clamp (u, 0.0, 1.0)))), heard = u + push / slope;
        std::array<double, bands> bandGain {}; double strokeCents = 0.0, strokesSum = 0.0; double part[2][layers] {};
        double noiseLevel[layers]; for (int k = 0; k < layers; ++k) noiseLevel[k] = bank.noiseLevel[(int) finger * layers + k];
        for (size_t j = 0; j < 2; ++j)
        {
            Stroke& q = stroke[j]; if (! q.on) continue;
            q.age += dt;
            const double way = q.gainTo > q.gain ? 1.0 : -1.0; q.gain += way * q.gainRate * dt;
            if ((way > 0.0 && q.gain > q.gainTo) || (way < 0.0 && q.gain < q.gainTo)) q.gain = q.gainTo;
            if (q.gainTo == 0.0 && q.gain <= 0.0) { q.on = false; continue; }
            if (q.ending)
            {
                double most = -1.0e9; const int layer = std::clamp ((int) std::lround (clamp (u, 0.0, 2.0)), 0, layers - 1);
                for (size_t b = 0; b < (size_t) bands; ++b)
                {
                    const double t = clamp ((double) bank.dying[layer * bands + (int) b], 0.09, 0.55) * clamp (std::exp2 (what.shift / 24.0), 0.8, 1.5);
                    q.fallen[b] -= 60.0 * dt / std::max (0.03, t * q.longer); most = std::max (most, q.fallen[b]);
                }
                q.noise *= std::exp (-dt / 0.03);
                if (most < -72.0) { q.on = false; continue; }
            }
            const double own = ease ((q.age - 0.08) / 0.14), loudHere = mix (q.loud, heard, own), onset = q.age < 0.5 ? q.speed : 1.0;
            double sum[bands] {}, moved[bands], c = 0.0, sumCents = 0.0, weights = 0.0;
            for (int k = 0; k < layers; ++k)
            {
                auto& r = q.layer[(size_t) k]; const double w = weight (k, loudHere);
                r.movement (moved, c); r.advance (dt * framesPerSecond * (r.frame < r.take->frameFrom ? onset : 1.0));
                if (w > 0.0) { for (int b = 0; b < bands; ++b) sum[b] += w * moved[b]; sumCents += w * c; weights += w; }
                part[j][k] = std::sqrt (w);
            }
            const double lively = set[human];
            for (double& s : sum) { s /= weights; if (s > -5.0) s *= mix (1.0, lively, own); s = std::max (s, -60.0); }
            sumCents /= weights;
            const double g = q.gain * q.gain * (3.0 - 2.0 * q.gain);
            for (size_t b = 0; b < (size_t) bands; ++b) bandGain[b] += g * toGain (sum[b] + q.fallen[b]);
            strokeCents += g * sumCents; strokesSum += g;
            for (int k = 0; k < layers; ++k) part[j][k] *= g * q.noise;
        }
        if (! stroke[0].on && ! stroke[1].on) { active = false; note = -1; loudness = sway = 0.0; for (auto& j : noiseNow) j.fill (0.0); return; }
        if (strokesSum > 1.0e-9) strokeCents /= std::max (strokesSum, 0.25);
        pitch = at;
        const double sounds = pitch + (cents + other + off + drift + strokeCents * 0.7 * set[human]) * 0.01 + bendBy;
        hzTo = noteHz (sounds) * std::exp2 (set[tuning] / 1200.0); hzFrom = hz > 0.0 ? hz : hzTo;

        // ---- how loud: the accent, the shape of the note, the gap the tongue or the fingers leave, the flutter
        strokeAge += dt; burst *= std::exp (-dt / burstTime); accentBy *= std::exp (-dt / 0.15);
        double db = gainBy + accentBy + noteGain + fallDb + shared->evened (finger) + (blowing ? 1.4 * set[phrasing] * (0.5 - ease (strokeAge / 0.55)) : 0.0), noiseBy = 0.0;
        if (dipAge < 9.0) { dipAge += dt; const double x = (dipAge - dipWidth * 0.7) / dipWidth; db += dipDepth * std::exp (-x * x * 1.6); if (dipAge > dipWidth * 4.0) dipAge = 9.0; }
        if (articulation == flutter && blowing)
        {
            flutterAt += dt * set[flutterSpeed] * (1.0 + 0.10 * drift * 0.3); flutterAt -= std::floor (flutterAt);
            const double open = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * flutterAt), in = ease ((sinceNote - 0.015) / 0.05); db += in * (-13.0 * (1.0 - open) * (1.0 - open) + 2.0); noiseBy += in * (8.0 * open + 3.0); other += in * (open - 0.5) * 10.0;
        }
        growlTo = articulation == growl && blowing ? 0.62 * ease (sinceNote / 0.12) : 0.0; if (articulation == growl) noiseBy += 5.0;
        if (articulation == breathOnly) { db -= 36.0; noiseBy += 50.0; }
        if (articulation == echo) noiseBy -= 3.0;

        // ---- the harmonics, for this fingering and this loudness. Edge takes their shape from a louder or a softer breath, and leaves the loudness where it was
        const int count = std::min (harmonics, (int) (std::min (18000.0, shared->rate * 0.46) / hzTo));
        const int below = (int) finger; const double above = finger - below;
        const double l = clamp (heard, -0.8, 2.4), shaped = clamp (l + set[edge] * 0.95 + colour, -0.9, 2.7); const int layer = shaped < 1.0 ? 0 : 1; double louder = shaped - layer;
        if (louder < 0.0) louder *= 0.85;
        if (louder > 1.0) louder = 1.0 + (louder - 1.0) * 0.8;
        const double levelOff = shared->power (finger, l) - shared->power (finger, layer + louder), tilt = set[edge] * 1.1 - (articulation == echo ? 1.6 : 0.0);
        const auto* a0 = bank.spectra + ((size_t) below * layers + (size_t) layer) * harmonics; const auto* a1 = a0 + harmonics; const auto* b0 = a0 + layers * harmonics; const auto* b1 = b0 + harmonics;
        const double octave = std::log2 (hzTo / 60.0), in = ease (muteIn); double power = 0.0, before = 0.0;
        for (int k = 1; k <= count; ++k)
        {
            const double s0 = a0[k - 1] * (1.0 - above) + b0[k - 1] * above, s1 = a1[k - 1] * (1.0 - above) + b1[k - 1] * above, f = k * hzTo;
            const double d = (s0 + (s1 - s0) * louder) * 0.01 + levelOff + db + tilt * (shared->octaves[k] - 0.6);
            const int b = shared->bandOf[k]; const double w = shared->bandPart[k];
            double a = toGain (d) * (b + 1 < bands ? bandGain[(size_t) b] * (1.0 - w) + bandGain[(size_t) b + 1] * w : bandGain[(size_t) b]);
            if (f > 15500.0) a *= clamp ((18000.0 - f) / 2500.0, 0.0, 1.0);
            if (in > 0.0) { before += a * a; a *= toGain (in * shared->muted (muteNow, octave + shared->octaves[k])); }
            amplitude[(size_t) k] = a; power += a * a;
        }
        // (players blow harder into a mute: half of what it takes away comes back. A hand in the bell adds edge, and no loudness)
        if (in > 0.0 && power > 0.0) { const double lost = 10.0 * std::log10 (before / power), back = clamp (lost > 0.0 ? 0.5 * lost : lost - 2.0, -24.0, 12.0) * in, g = toGain (back); for (int k = 1; k <= count; ++k) amplitude[(size_t) k] *= g; power *= g * g; mutedBy = 10.0 * std::log10 (power / before); } else mutedBy = 0.0;
        loudness = std::sqrt (power) * toGain (-bank.level[2]);
        const size_t next = (size_t) (tableNow ^ 1); tableSize[next] = Period::sizeFor (count); shared->period.make (amplitude.data(), count, tableSize[next], table[next].data());
        if (! hasPeriod) { table[(size_t) tableNow].fill (0.0); tableSize[(size_t) tableNow] = tableSize[next]; hasPeriod = true; }

        // ---- the breath, between the recorded layers
        const double n = clamp (heard, -0.6, 2.4); const int n0 = n < 1.0 ? 0 : 1;
        const double noiseDb = noiseLevel[n0] + (noiseLevel[n0 + 1] - noiseLevel[n0]) * (n - n0) + db * 0.8 + noiseBy + burst + 20.0 * std::log10 (std::max (0.001, set[breath])) + set[edge] * 1.5 + mutedBy * 0.6;
        for (size_t j = 0; j < 2; ++j)
        {
            const Stroke& q = stroke[j];
            for (size_t k = 0; k < (size_t) layers; ++k) noiseTo[j][k] = q.on ? part[j][k] * toGain (noiseDb - noiseLevel[k]) : 0.0;
            if (! q.on) noiseNow[j].fill (0.0);
        }
        inHop = true;
    }

    inline void Column::write (int at, int n, double* toTone, double* toNoise) noexcept
    {
        if (! inHop) return;
        const int hop = shared->hop; const double step = 1.0 / hop, perSample = 1.0 / shared->rate;
        const double* t0 = table[(size_t) tableNow].data(); const double* t1 = table[(size_t) (tableNow ^ 1)].data(); const int n0 = tableSize[(size_t) tableNow], n1 = tableSize[(size_t) (tableNow ^ 1)];
        double turns[512];
        for (int i = 0; i < n; ++i)
        {
            const double a = (at + i + 1) * step, on = (hzFrom + (hzTo - hzFrom) * a) * perSample;
            phase += on; if (phase >= 1.0) phase -= 1.0;
            double y = Period::at (t0, phase * n0) * (1.0 - a) + Period::at (t1, phase * n1) * a; turns[i] = on;
            if (growlNow > 0.0 || growlTo > 0.0)
            {
                // the voice hums while the breath blows: a low note of its own, and the two beat with each other
                growlAt += 118.0 * perSample; if (growlAt >= 1.0) growlAt -= 1.0;
                y *= 1.0 + (growlNow + (growlTo - growlNow) * a) * std::sin (2.0 * acoustics::pi * growlAt);
            }
            toTone[i] += y;
        }
        for (size_t j = 0; j < 2; ++j)
        {
            Stroke& q = stroke[j]; if (! q.on) continue;
            for (size_t k = 0; k < (size_t) layers; ++k)
            {
                Reader& r = q.layer[k]; const double g0 = noiseNow[j][k], g1 = noiseTo[j][k];
                if (g0 < 1.0e-8 && g1 < 1.0e-8) { double all = 0.0; for (int i = 0; i < n; ++i) all += turns[i]; r.skip (all); continue; }
                for (int i = 0; i < n; ++i) toNoise[i] += r.noise (turns[i]) * (g0 + (g1 - g0) * (at + i + 1) * step);
            }
        }
    }

    inline void Column::endHop() noexcept
    {
        if (! inHop) return;
        inHop = false; noiseNow = noiseTo; hz = hzTo; growlNow = growlTo; tableNow ^= 1;
        if (offAfterSeconds >= 0.0 && blowing && sinceNote > offAfterSeconds) { release (0.45); offAfterSeconds = -1.0; }
    }

    inline void Column::cutHop (int at) noexcept
    {
        if (! inHop) return;
        const double a = (double) at / shared->hop; const size_t was = (size_t) tableNow, next = was ^ 1;
        // the period as it sounds here, part of the one and part of the other, is where the next hop starts from
        auto& t0 = table[was]; auto& t1 = table[next]; const int length = tableSize[next]; const double scale = (double) tableSize[was] / length;
        if (tableSize[was] == length) for (int i = 0; i < length + 3; ++i) t1[(size_t) i] = t0[(size_t) i] * (1.0 - a) + t1[(size_t) i] * a;
        else
        {
            for (int i = 0; i < length; ++i) t1[(size_t) i + 1] = Period::at (t0.data(), i * scale) * (1.0 - a) + t1[(size_t) i + 1] * a;
            t1[0] = t1[(size_t) length]; t1[(size_t) length + 1] = t1[1]; t1[(size_t) length + 2] = t1[2];
        }
        for (size_t j = 0; j < 2; ++j) for (size_t k = 0; k < (size_t) layers; ++k) noiseTo[j][k] = mix (noiseNow[j][k], noiseTo[j][k], a);
        hzTo = mix (hzFrom, hzTo, a); growlTo = mix (growlNow, growlTo, a);
        endHop();
    }
}

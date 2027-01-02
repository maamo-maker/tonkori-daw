#pragma once

#include "../chelys/ChelysPlayers.h"
#include "../winds/WindPlayers.h"

/*  An orchestra: thirteen sections of players, each in its seat, and who of them plays which of the keys that are held. The players
    are Chelys' and Donax' and Charonia's own, so the promises are the same: 64-bit, nothing allocated once prepare() has returned,
    the host's block size changes nothing, the same notes give the same sound. In one thing it differs: nobody in an orchestra is
    exactly on the beat, so a note comes within some milliseconds of its sample and not at it. docs/PRAYA.md tells the rest. */

namespace tonkori::orchestra
{
    using chelys::clamp; using chelys::mix; using chelys::ease; using chelys::toGain;

    enum Family { strings, woodwinds, brass, families };
    struct Section
    {
        const char* name; Family family; int instrument;       // chelys' kind, or winds' number
        int lowest, highest;                                   // what a section is asked to play, as it sounds
        double place, distance;                                // -1 the far left to 1 the far right, as the conductor sees it; metres from the conductor
        int players[3];                                        // in a chamber orchestra, a studio's, a symphony's
        bool low;                                              // of more notes than it can share out, it takes the lowest
        int under;                                             // where it usually sounds: 0, or -1 an octave under what is written
        double level;                                          // dB, so that the orchestra is balanced as it sits
        double opens;                                          // dB more from nothing to fff than a string section: soft brass sits in the strings, loud brass over them
    };
    inline constexpr Section sections[] {
        { "Violins I",  strings,   chelys::violin,     55, 100, -0.80,  5.4, { 2, 4, 6 }, false,  0,  -0.5,  0.0 },
        { "Violins II", strings,   chelys::violin,     55,  93, -0.46,  6.2, { 2, 4, 6 }, false,  0, -0.5,  0.0 },
        { "Violas",     strings,   chelys::viola,      48,  84,  0.42,  6.2, { 2, 3, 5 }, false,  0, -1.5,  0.0 },
        { "Cellos",     strings,   chelys::cello,      36,  77,  0.76,  5.6, { 2, 3, 5 }, true,   0,  1.5,  0.0 },
        { "Basses",     strings,   chelys::contrabass, 28,  58,  0.96,  7.8, { 1, 2, 4 }, true,  -1,  3.5,  0.0 },
        { "Flutes",     woodwinds, 1,                  59,  96, -0.15,  8.4, { 1, 2, 2 }, false,  0, -3.5,  0.0 },
        { "Oboes",      woodwinds, 3,                  58,  90,  0.15,  8.4, { 1, 2, 2 }, false,  0, -4.0,  0.0 },
        { "Clarinets",  woodwinds, 5,                  50,  89, -0.36, 10.0, { 1, 2, 2 }, false,  0, -4.0,  0.0 },
        { "Bassoons",   woodwinds, 7,                  34,  72,  0.36, 10.0, { 1, 2, 2 }, true,   0, -2.0,  0.0 },
        { "Trumpets",   brass,     10,                 54,  84,  0.00, 12.6, { 1, 2, 3 }, false,  0,  0.5, 14.0 },
        { "Horns",      brass,     11,                 34,  77, -0.66, 11.2, { 1, 2, 4 }, false,  0,  0.0,  7.0 },
        { "Trombones",  brass,     12,                 34,  70,  0.46, 12.8, { 1, 2, 3 }, true,   0,  1.0, 14.0 },
        { "Tuba",       brass,     14,                 30,  60,  0.72, 12.4, { 1, 1, 1 }, true,  -1,  -0.5, 12.0 } };
    constexpr int numSections = (int) std::size (sections), numStrings = 5, numWinds = numSections - numStrings, mostParts = 4;
    inline const char* const sizeNames[3] { "Chamber", "Studio", "Symphony" };

    enum Way { legato, longNotes, marcato, hushed, tremolo, trill, staccato, pizzicato, fortepiano, swell, ways };
    inline const char* const wayNames[ways] { "Legato", "Long", "Marcato", "Hushed", "Tremolo", "Trill", "Staccato", "Pizzicato", "Fortepiano", "Swell" };
    /** What each family does of it. (Brass does not tremble: it holds.) */
    inline constexpr int stringWays[ways] { chelys::legato, chelys::longNotes, chelys::marcato, chelys::flautando, chelys::tremolo, chelys::trill, chelys::spiccato, chelys::pizzicato, chelys::marcato, chelys::longNotes };
    inline constexpr int woodWays[ways]   { winds::legato, winds::longNotes, winds::accent, winds::echo, winds::flutter, winds::trill, winds::staccato, winds::staccato, winds::accent, winds::longNotes };
    inline constexpr int brassWays[ways]  { winds::legato, winds::longNotes, winds::accent, winds::longNotes, winds::longNotes, winds::longNotes, winds::staccato, winds::staccato, winds::accent, winds::longNotes };
    inline int wayOf (Family f, int way) noexcept { return f == strings ? stringWays[way] : (f == woodwinds ? woodWays[way] : brassWays[way]); }

    /** How the keys are dealt out: to everyone who has them in range, or a chord's notes among each family, the top to the highest. */
    enum Dealing { toAll, divided, dealings };

    //==============================================================================
    /** One or several players of a section who always play the same note. */
    struct Part
    {
        std::unique_ptr<chelys::Ensemble> bowed; std::unique_ptr<winds::Ensemble> blown;
        int key = -1, sounding = -1; std::int64_t since = 0;         // the key it was given, and the note it plays for it
        int members = 0;

        template <typename Do> void each (Do&& what) { if (bowed != nullptr) what (*bowed); if (blown != nullptr) what (*blown); }
        bool isAwake() const noexcept { return bowed != nullptr ? bowed->isAwake() : (blown != nullptr && blown->isAwake()); }
        double level() const noexcept { return bowed != nullptr ? bowed->level() : (blown != nullptr ? blown->level() : 0.0); }
        void note (int n, double velocity, bool on, int art) noexcept { if (bowed != nullptr) bowed->note (n, velocity, on, art); else if (blown != nullptr) blown->note (n, velocity, on, art); }
    };

    /** Where a section sits: to the side, and further back a little softer at the top. */
    struct Seat
    {
        double left[2] { 1.0, 0.0 }, right[2] { 0.0, 1.0 }, gain = 1.0, gainTo = 1.0, air[2] {}, airBy = 1.0, smooth = 0.002;
        void sit (double place, double width, double distance, double rate) noexcept
        {
            // the middle of what the section plays goes to its place, and what differs left and right stays about it
            const double a = (clamp (place * width, -1.0, 1.0) * 0.92 + 1.0) * acoustics::pi / 4.0, l = std::cos (a) * 0.70710678, r = std::sin (a) * 0.70710678, side = 0.30;
            left[0] = l + side * 0.5; left[1] = l - side * 0.5; right[0] = r - side * 0.5; right[1] = r + side * 0.5;
            airBy = 1.0 - std::exp (-2.0 * acoustics::pi * (26000.0 / (1.0 + 0.16 * std::max (0.0, distance - 5.0))) / rate); smooth = 0.002 * 48000.0 / rate;
        }
        void rest() noexcept { air[0] = air[1] = 0.0; gain = gainTo; }
        /** Takes the section to its seat, and adds it. */
        double play (const double* l, const double* r, double* toLeft, double* toRight, int n) noexcept
        {
            double most = 0.0;
            for (int i = 0; i < n; ++i)
            {
                gain += (gainTo - gain) * smooth; const double a = l[i] * left[0] + r[i] * left[1], b = l[i] * right[0] + r[i] * right[1]; air[0] += (a - air[0]) * airBy; air[1] += (b - air[1]) * airBy;
                const double x = air[0] * gain, y = air[1] * gain; toLeft[i] += x; toRight[i] += y; most = std::max (most, std::max (std::abs (x), std::abs (y)));
            }
            return most;
        }
    };

    //==============================================================================
    class Orchestra
    {
    public:
        struct Group { std::array<Part, mostParts> parts; int numParts = 0, people = 0, seat = 0; Seat place; bool on = true; int octave = 0; double level = 0.0, peak = 0.0, gate = 1.0, gateTo = 1.0; bool ready = false; };

        static int hopFor (double rate) noexcept { return chelys::Ensemble::hopFor (rate); }
        static int partsFor (const Section& s, int players) noexcept { return std::min (players, s.family == strings ? 2 : mostParts); }

        void prepare (double rate, int longest)
        {
            sampleRate = rate; for (auto& b : mixing) b.assign ((size_t) longest, 0.0);
            int seat = 1;
            for (int s = 0; s < numSections; ++s)
            {
                auto& g = groups[(size_t) s]; const auto& what = sections[s]; const int most = what.players[2], parts = partsFor (what, most); g.seat = seat; g.ready = false;
                for (int p = 0; p < mostParts; ++p)
                {
                    auto& x = g.parts[(size_t) p]; x = {}; if (p >= parts) continue;
                    const int members = (most + parts - 1 - p) / parts;
                    // (everybody's chair in the orchestra is their own: who they are, and when they do their sums, goes by it)
                    if (what.family == strings) { x.bowed = std::make_unique<chelys::Ensemble>(); x.bowed->prepare (rate, seat, members, true); } else { x.blown = std::make_unique<winds::Ensemble>(); x.blown->prepare (rate, seat, members, true); }
                    seat += members;
                }
            }
            size = -1; resize (1); rest();
        }

        void take (int s, const chelys::Bank& bank, const chelys::Bodies& b) noexcept { auto& g = groups[(size_t) s]; for (auto& p : g.parts) if (p.bowed != nullptr) { p.bowed->take (bank, b); p.key = p.sounding = -1; } g.ready = redeal = true; g.place.rest(); }
        void take (int s, const winds::Bank& bank, const winds::Instrument& what, const winds::Voices& v) noexcept { auto& g = groups[(size_t) s]; for (auto& p : g.parts) if (p.blown != nullptr) { p.blown->take (bank, what, v); p.key = p.sounding = -1; } g.ready = redeal = true; g.place.rest(); }

        void rest() noexcept
        {
            for (auto& g : groups) { for (auto& p : g.parts) { p.each ([] (auto& e) { if (e.ready()) e.rest(); }); p.key = p.sounding = -1; } g.place.rest(); g.peak = 0.0; g.gate = g.gateTo; }
            numHeld = numPending = 0; clock = lastAttack = 0; pedal = false; if (touched) loud = 0.6;
            if (size >= 0) { balance(); for (auto& g : groups) g.place.gain = g.place.gainTo; }
        }

        // ---- who there is, and where
        void resize (int which) noexcept
        {
            if (which == size) return;
            stop(); size = which;
            for (int s = 0; s < numSections; ++s)
            {
                auto& g = groups[(size_t) s]; const auto& what = sections[s]; g.people = what.players[which]; g.numParts = partsFor (what, g.people);
                for (int p = 0; p < mostParts; ++p) { auto& x = g.parts[(size_t) p]; x.members = p < g.numParts ? (g.people + g.numParts - 1 - p) / g.numParts : 0; const int n = std::max (1, x.members); if (x.bowed != nullptr) x.bowed->set (chelys::players, n); if (x.blown != nullptr) x.blown->set (winds::players, n); }
            }
            balance();
        }
        void sit (double width, double depth) noexcept { if (width == wide && depth == deep) return; wide = width; deep = depth; for (int s = 0; s < numSections; ++s) groups[(size_t) s].place.sit (sections[s].place, width, 5.0 + (sections[s].distance - 5.0) * depth, sampleRate); }
        void section (int s, bool on, double levelDb, int octave) noexcept
        {
            auto& g = groups[(size_t) s]; if (g.on == on && g.level == levelDb && g.octave == octave) return;
            if (g.on && ! on) silence (g); const bool other = g.octave != octave || g.on != on; g.on = on; g.level = levelDb; g.octave = octave; balance(); if (other) redeal = true;
        }
        /** How loud they are asked to play, 0 to 1; or, when each note's touch says it, that of the last ones struck. */
        void drive (double how, bool byTouch) noexcept { touched = byTouch; if (! byTouch && how != loud) { loud = how; balance(); } }
        void deal (Dealing d) noexcept { if (d != dealing) { dealing = d; redeal = true; } }
        template <typename Do> void everyString (Do&& what) { for (int s = 0; s < numStrings; ++s) for (auto& p : groups[(size_t) s].parts) if (p.bowed != nullptr) what (*p.bowed, sections[s]); }
        template <typename Do> void everyWind (Do&& what)   { for (int s = numStrings; s < numSections; ++s) for (auto& p : groups[(size_t) s].parts) if (p.blown != nullptr) what (*p.blown, sections[s]); }

        // ---- the keys. What comes at one sample is one chord, and is dealt out when the time goes on
        void note (int key, double velocity, bool on, int way) noexcept { if (numPending < (int) pending.size()) pending[(size_t) numPending++] = { key, velocity, on }; wayNow = way; }
        void sustain (bool down) noexcept
        {
            if (pedal == down) return;
            settle(); pedal = down; if (down) return;
            for (int i = 0; i < numHeld; ++i) if (! held[(size_t) i].down) note (held[(size_t) i].key, 0.0, false, wayNow);
        }
        void stop() noexcept { numHeld = numPending = 0; for (auto& g : groups) silence (g); }

        /** How the dynamics go of themselves since the last attack: 1 where they are set. A fortepiano falls, a swell rises. */
        double shape (int way, double swellSeconds, bool begins = false) const noexcept
        {
            const double t = begins ? 0.0 : (double) (clock - lastAttack) / sampleRate;
            if (way == fortepiano) return mix (1.12, 0.36, ease ((t - 0.10) / 0.30));
            if (way == swell) return mix (0.05, 1.12, std::pow (clamp (t / std::max (0.1, swellSeconds), 0.0, 1.0), 1.5));
            return 1.0;
        }

        /** Adds them all, n samples: as they are heard from the conductor's place. */
        void render (double* l, double* r, int n) noexcept
        {
            if (n <= 0) return;
            settle();
            for (int s = 0; s < numSections; ++s)
            {
                auto& g = groups[(size_t) s]; if (! g.ready) { if (g.gateTo == 0.0) g.gate = 0.0; continue; }
                bool any = false; for (auto& p : g.parts) any = any || p.isAwake();
                if (! any) { for (auto& p : g.parts) p.each ([&] (auto& e) { e.render (l, r, n); }); g.place.rest(); g.peak = 0.0; g.gate = g.gateTo; continue; }
                auto& a = mixing[0]; auto& b = mixing[1]; std::fill (a.begin(), a.begin() + n, 0.0); std::fill (b.begin(), b.begin() + n, 0.0);
                for (auto& p : g.parts) p.each ([&] (auto& e) { e.render (a.data(), b.data(), n); });
                if (g.gate != 1.0 || g.gateTo != 1.0) { const double step = 1.0 / (0.012 * sampleRate); for (int i = 0; i < n; ++i) { g.gate = g.gateTo > g.gate ? std::min (g.gateTo, g.gate + step) : std::max (g.gateTo, g.gate - step); a[(size_t) i] *= g.gate; b[(size_t) i] *= g.gate; } }
                g.peak = std::max (g.place.play (a.data(), b.data(), l, r, n), g.peak * std::exp (-(double) n / (0.09 * sampleRate)));
            }
            clock += n;
        }

        // ---- for the window, and for whoever brings the instruments
        const Group& group (int s) const noexcept { return groups[(size_t) s]; }
        void fade (int s, bool out) noexcept { groups[(size_t) s].gateTo = out ? 0.0 : 1.0; }
        bool isStill (int s) const noexcept { const auto& g = groups[(size_t) s]; if (g.gate <= 0.0) return true; for (auto& p : g.parts) if (p.isAwake()) return false; return true; }
        bool changing (int s) const noexcept { for (auto& p : groups[(size_t) s].parts) if ((p.bowed != nullptr && p.bowed->changing()) || (p.blown != nullptr && p.blown->changing())) return true; return false; }
        bool awake() const noexcept { for (auto& g : groups) for (auto& p : g.parts) if (p.isAwake()) return true; return false; }
        int people() const noexcept { int n = 0; for (auto& g : groups) if (g.on) n += g.people; return n; }

    private:
        struct Key { int key = 0; double velocity = 0.5; std::int64_t since = 0; bool down = true; };
        struct Event { int key = 0; double velocity = 0.0; bool on = false; };

        std::array<Group, numSections> groups; double sampleRate = 48000.0; int size = -1; double wide = -1.0, deep = -1.0, loud = 0.6; bool touched = false;
        std::array<std::vector<double>, 2> mixing;
        std::array<Key, 32> held {}; int numHeld = 0; std::array<Event, 128> pending {}; int numPending = 0;
        std::int64_t clock = 0, lastAttack = 0; bool pedal = false, redeal = false; int wayNow = legato; Dealing dealing = toAll;

        void silence (Group& g) noexcept { for (auto& p : g.parts) { p.each ([] (auto& e) { e.stop(); }); p.key = p.sounding = -1; } }
        /** A section is louder than one of its players, and not as many times as it has them (theirs is the same law: chelys/ChelysPlayers.h). */
        void balance() noexcept { for (int s = 0; s < numSections; ++s) { auto& g = groups[(size_t) s]; g.place.gainTo = toGain (sections[s].level + g.level + sections[s].opens * std::max (-0.25, loud - 0.5) - 16.0) * std::pow ((double) std::max (1, g.people), 0.40) / std::max (1, g.numParts); } }

        int find (int key) const noexcept { for (int i = 0; i < numHeld; ++i) if (held[(size_t) i].key == key) return i; return -1; }
        /** The note a section plays for a key: in its octave if it has it there, or else where it has it; or none. */
        static int soundingIn (const Section& s, int key, int octave) noexcept { for (int o : { octave, 0 }) if (const int n = key + 12 * o; n >= s.lowest && n <= s.highest) return n; return -1; }

        void settle() noexcept;
        void dealTo (std::array<std::array<int, mostParts>, numSections>& wanted) const noexcept;
    };

    /** Which of the held keys each part of each section is to play, as if they had all come at once. */
    inline void Orchestra::dealTo (std::array<std::array<int, mostParts>, numSections>& wanted) const noexcept
    {
        for (auto& w : wanted) w.fill (-1);
        // from the top down
        std::array<int, 32> keys {}; int count = numHeld; for (int i = 0; i < numHeld; ++i) keys[(size_t) i] = held[(size_t) i].key;
        std::sort (keys.begin(), keys.begin() + count, [] (int a, int b) { return a > b; }); if (count == 0) return;
        auto within = [&] (int s, std::array<int, 32>& mine) { int n = 0; for (int i = 0; i < count; ++i) if (soundingIn (sections[s], keys[(size_t) i], groups[(size_t) s].octave) >= 0) mine[(size_t) n++] = keys[(size_t) i]; return n; };
        if (dealing == toAll)
        {
            for (int s = 0; s < numSections; ++s)
            {
                const auto& g = groups[(size_t) s]; if (! g.on || ! g.ready) continue;
                std::array<int, 32> mine {}; const int n = within (s, mine), parts = g.numParts; if (n == 0) continue;
                for (int p = 0; p < parts; ++p)
                {
                    // fewer notes than parts: they share them; more: the outer ones, or the lowest of a low section
                    int i = n <= parts ? p * n / parts : (parts == 1 ? (sections[s].low ? n - 1 : 0) : (int) std::lround ((double) p * (n - 1) / (parts - 1)));
                    if (n > parts && sections[s].low && parts > 1) i = n - parts + p;
                    wanted[(size_t) s][(size_t) p] = mine[(size_t) i];
                }
            }
            return;
        }
        for (int f = 0; f < families; ++f)
        {
            // the basses and the tuba double the lowest note; the others share out all of them
            auto doubles = [] (const Section& s) { return s.under < 0; };
            int all = 0; for (int s = 0; s < numSections; ++s) if (const auto& g = groups[(size_t) s]; sections[s].family == f && g.on && g.ready) { if (doubles (sections[s])) { for (int p = 0; p < g.numParts; ++p) if (soundingIn (sections[s], keys[(size_t) count - 1], g.octave) >= 0) wanted[(size_t) s][(size_t) p] = keys[(size_t) count - 1]; } else all += g.numParts; }
            int at = 0; if (all == 0) continue;
            for (int s = 0; s < numSections; ++s)
            {
                const auto& g = groups[(size_t) s]; if (sections[s].family != f || ! g.on || ! g.ready || doubles (sections[s])) continue;
                for (int p = 0; p < g.numParts; ++p, ++at)
                {
                    const int share = count >= all ? (all == 1 ? 0 : (int) std::lround ((double) at * (count - 1) / (all - 1))) : at * count / all;
                    // the note that falls to it, or the nearest that it has
                    for (int away = 0; away < count && wanted[(size_t) s][(size_t) p] < 0; ++away) for (int i : { share + away, share - away }) if (i >= 0 && i < count && soundingIn (sections[s], keys[(size_t) i], g.octave) >= 0) { wanted[(size_t) s][(size_t) p] = keys[(size_t) i]; break; }
                }
            }
        }
    }

    inline void Orchestra::settle() noexcept
    {
        if (numPending == 0 && ! redeal) return;
        std::array<int, 128> begun {}; int numBegun = 0;
        for (int i = 0; i < numPending; ++i)
        {
            const auto e = pending[(size_t) i]; int k = find (e.key);
            if (e.on)
            {
                if (k < 0) { if (numHeld == (int) held.size()) continue; k = numHeld++; }
                held[(size_t) k] = { e.key, e.velocity, clock, true }; begun[(size_t) numBegun++] = e.key;
            }
            else if (k >= 0) { if (pedal) held[(size_t) k].down = false; else { for (int j = k; j + 1 < numHeld; ++j) held[(size_t) j] = held[(size_t) j + 1]; --numHeld; } }
        }
        numPending = 0; const bool all = redeal; redeal = false;
        if (numBegun > 0) lastAttack = clock;
        if (touched && numBegun > 0) { double most = 0.0; for (int i = 0; i < numBegun; ++i) if (const int k = find (begun[(size_t) i]); k >= 0) most = std::max (most, held[(size_t) k].velocity); if (most != loud) { loud = most; balance(); } }
        std::array<std::array<int, mostParts>, numSections> wanted; dealTo (wanted); const auto soon = (std::int64_t) (0.35 * sampleRate), moment = (std::int64_t) (0.040 * sampleRate);
        auto isNew = [&] (int key) { for (int i = 0; i < numBegun; ++i) if (begun[(size_t) i] == key) return true; return false; };
        for (int s = 0; s < numSections; ++s)
        {
            auto& g = groups[(size_t) s]; if (! g.on || ! g.ready) continue;
            const int art = wayOf (sections[s].family, wayNow); const bool slurs = wayNow == legato || wayNow == hushed || wayNow == tremolo || wayNow == trill;
            for (int p = 0; p < g.numParts; ++p)
            {
                auto& x = g.parts[(size_t) p]; const int to = wanted[(size_t) s][(size_t) p], k = to >= 0 ? find (to) : -1; const bool has = x.key >= 0, still = has && find (x.key) >= 0, again = has && isNew (x.key);
                const int sounds = to >= 0 ? soundingIn (sections[s], to, g.octave) : -1;
                bool go = false;                                       // whether it takes the note that falls to it
                if (k >= 0)
                {
                    if (to == x.key && sounds == x.sounding) go = again;                                                     // (the same key struck again)
                    else if (still && ! again) go = isNew (to) || all;                                                         // it leaves a note that is still held only for one that has just come
                    else if (again) go = true;
                    else go = isNew (to) || all || (has && clock - held[(size_t) k].since < soon);                             // what it played is let go of: on to what came a moment ago, as in a line that is slurred
                }
                if (! go) { if (has && ! still) { x.note (x.sounding, 0.0, false, art); x.key = x.sounding = -1; } continue; }
                const double hard = held[(size_t) k].velocity; const int was = x.sounding;
                if (was >= 0 && (! slurs || was == sounds || clock - x.since < moment)) { x.note (was, 0.0, false, art); x.note (sounds, hard, true, slurs ? wayOf (sections[s].family, longNotes) : art); }        // (begun a moment ago and wanted elsewhere: nobody has heard it yet)
                else { x.note (sounds, hard, true, art); if (was >= 0 && was != sounds) x.note (was, 0.0, false, art); }
                x.key = to; x.sounding = sounds; x.since = clock;
            }
            for (int p = g.numParts; p < mostParts; ++p) g.parts[(size_t) p].key = -1;
        }
    }

    //==============================================================================
    /** From the rate the orchestra is worked out at to the host's, twice or four times that: nobody in it sounds above 20 kHz, so at 96
        kHz half of the sums would be spent on nothing. Each sample that goes in comes out 24 later as it was, and those between are
        drawn through 48 of them (everything that is not of the sound itself is 120 dB under it). */
    class Raise
    {
    public:
        static constexpr int reach = 48, mostTimes = 4;
        static int timesFor (double rate) noexcept { return rate > 170000.0 ? 4 : (rate > 80000.0 ? 2 : 1); }

        void prepare (int howMany)
        {
            times = howMany; auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 60; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; } return sum; };
            constexpr double beta = 12.3;
            for (int p = 0; p < times; ++p)
            {
                double all = 0.0;
                for (int k = 0; k < reach; ++k)
                {
                    const double at = k - reach / 2 + (double) p / times, edge = at / (reach / 2.0), window = std::abs (edge) < 1.0 ? bessel (beta * std::sqrt (1.0 - edge * edge)) / bessel (beta) : 0.0;
                    weight[(size_t) p][(size_t) k] = (at == 0.0 ? 1.0 : std::sin (acoustics::pi * at) / (acoustics::pi * at)) * window; all += weight[(size_t) p][(size_t) k];
                }
                for (double& w : weight[(size_t) p]) w /= all;
            }
            if (times > 0) { weight[0].fill (0.0); weight[0][(size_t) reach / 2] = 1.0; }
            rest();
        }
        void rest() noexcept { left.fill (0.0); right.fill (0.0); at = 0; }
        void push (double l, double r) noexcept { at = at == 0 ? reach - 1 : at - 1; left[(size_t) at] = left[(size_t) (at + reach)] = l; right[(size_t) at] = right[(size_t) (at + reach)] = r; }
        void read (int phase, double& l, double& r) const noexcept
        {
            if (phase == 0) { l = left[(size_t) (at + reach / 2)]; r = right[(size_t) (at + reach / 2)]; return; }
            const auto& w = weight[(size_t) phase]; double a = 0.0, b = 0.0; for (int k = 0; k < reach; ++k) { a += w[(size_t) k] * left[(size_t) (at + k)]; b += w[(size_t) k] * right[(size_t) (at + k)]; } l = a; r = b;
        }
    private:
        int times = 1, at = 0; std::array<std::array<double, reach>, mostTimes> weight {}; std::array<double, reach * 2> left {}, right {};
    };
}

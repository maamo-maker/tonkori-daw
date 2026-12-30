#pragma once
/*  Nomos: the line. A wave is read by a playhead; where it is high the note is high. Four small sequencers say which
    steps sound, which hold, where in the wave's table to read and how hard; a scale says which notes there are. Over
    that, a tongue: the language of a musician (NomosTables.h), which fills the same time with its own rhythms and its
    own choice of intervals, and lets the wave say only where the line is going.

    Everything here is a function of the bar: Score::make() writes one chapter (Form's length) from the settings, the
    harmony and the chapter's number alone. The same bar plays the same notes however playback got there, so a loop
    repeats and a bounce is what was heard. Nothing is allocated. Standard C++ doubles, no JUCE. */

#include "NomosTables.h"
#include "NomosWaves.h"
#include <cstring>

namespace tonkori::fx::nomos
{
    //==============================================================================
    // The settings, in one array (a memory key is a copy of it). New ones go before kF1's block's end, never between.
    enum Setting
    {
        kWave, kFrame, kCycle, kNudgeX, kNudgeY,                                            // Wave
        kVelocity, kLength, kSwing, kForm, kAgain, kRun,                                    // Play
        kGate, kGateSteps, kGateRate,                                                       // Gate
        kTie, kTieSteps, kTieRate,                                                          // Tie
        kFrameSteps, kFrameRate, kFrameSmooth,                                              // Frame
        kModSteps, kModRate, kModTo,                                                        // Mod
        kRoot, kScale, kOctave, kLow, kHigh, kInput,                                        // Quantizer
        kTongue, kTongueB, kBlend, kSpeak, kFollow, kOutside, kPace, kBreath, kTake, kOwnScale, kProcess, kVoices, kBend,     // Tongue
        kF1, kM1 = kF1 + 16, numSettings = kM1 + 16
    };
    enum Section { sWave, sPlay, sGate, sTie, sFrame, sMod, sQuantizer, sTongue, numSections };
    inline constexpr const char* sectionNames[] = { "Wave", "Play", "Gate", "Tie", "Frame", "Mod", "Quantizer", "Tongue" };
    inline constexpr Section sectionOf (int k) noexcept
    {
        return k <= kNudgeY ? sWave : k <= kRun ? sPlay : k <= kGateRate ? sGate : k <= kTieRate ? sTie : k <= kFrameSmooth ? sFrame : k <= kModTo ? sMod
             : k <= kInput ? sQuantizer : k <= kBend ? sTongue : k < kM1 ? sFrame : sMod;
    }

    enum Input { inThrough, inBefore, inAfter, inMemory, inQuantizer };
    enum ModTo { toVelocity, toProbability, toLength };
    enum Pace { paceTempo, paceAsPlayed, paceHalf, paceDouble };

    struct Rate { const char* name; double quarters; };
    inline constexpr Rate rates[] = { { "1/1", 4.0 }, { "1/2.", 3.0 }, { "1/2", 2.0 }, { "1/2T", 4.0 / 3.0 }, { "1/4.", 1.5 }, { "1/4", 1.0 }, { "1/4T", 2.0 / 3.0 }, { "1/8.", 0.75 },
                                      { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 }, { "1/16.", 0.375 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 }, { "1/32T", 1.0 / 12.0 } };
    inline constexpr int numRates = 15;
    /** The playhead's time through one cycle of the wave: quarters, or bars where the count is negative. */
    inline constexpr Rate cycles[] = { { "1/4", 1.0 }, { "1/2", 2.0 }, { "3/4", 3.0 }, { "1 bar", -1.0 }, { "1.5 bars", -1.5 }, { "2 bars", -2.0 }, { "3 bars", -3.0 }, { "4 bars", -4.0 }, { "6 bars", -6.0 }, { "8 bars", -8.0 }, { "16 bars", -16.0 } };
    inline constexpr int numCycles = 11;
    inline constexpr int forms[] = { 1, 2, 4, 8, 16 };
    inline constexpr int agains[] = { 1, 2, 4, 8, 0 };         // 0: for ever

    //==============================================================================
    inline unsigned rotate12 (unsigned mask, int by) noexcept { by = ((by % 12) + 12) % 12; return ((mask << by) | (mask >> (12 - by))) & 0xfffu; }
    inline bool has (unsigned mask, int pc) noexcept { return ((mask >> (((pc % 12) + 12) % 12)) & 1u) != 0; }
    /** 0 major, 1 minor, 2 dominant: what a set of degrees over a root sounds as. */
    inline int familyOf (unsigned degrees) noexcept
    {
        const bool major = has (degrees, 4), minor = has (degrees, 3), seventh = has (degrees, 10), leading = has (degrees, 11);
        if (major && seventh && ! leading) return 2;
        if (major) return 0;
        return minor ? 1 : 0;
    }

    /** What the line may play: a root and its degrees going up and down (absolute pitch classes), and their tuning. */
    struct Harmony
    {
        int root = 0, family = 0;
        unsigned up = 0xfff, down = 0xfff;
        std::array<signed char, 12> cents {};          // by degree over the root
        bool held = false;                             // the keys held are the only notes there are

        static Harmony fromScale (int scale, int root) noexcept
        {
            const auto& s = scales[(size_t) std::clamp (scale, 0, numScales - 1)];
            Harmony h; h.root = root; h.family = familyOf (s.up | s.down);
            h.up = rotate12 (s.up, root); h.down = rotate12 (s.down, root);
            for (int i = 0; i < 12; ++i) h.cents[(size_t) i] = s.cents[i];
            return h;
        }

        /** The chord the held keys make: its root is where most of it stacks up in thirds, the lowest key favoured. */
        static Harmony fromKeys (unsigned classes, int lowest) noexcept
        {
            Harmony h; h.held = true; h.up = h.down = classes;
            double best = -1.0;
            for (int r = 0; r < 12; ++r)
            {
                if (! has (classes, r)) continue;
                const unsigned d = rotate12 (classes, -r);
                double s = (has (d, 7) ? 2.0 : 0.0) + (has (d, 4) || has (d, 3) ? 2.0 : 0.0) + (has (d, 10) || has (d, 11) ? 1.0 : 0.0) + (has (d, 2) ? 0.3 : 0.0) - (has (d, 1) ? 0.5 : 0.0) - (has (d, 8) ? 0.4 : 0.0) + (((lowest % 12) == r) ? 1.6 : 0.0);
                if (s > best) { best = s; h.root = r; }
            }
            h.family = familyOf (rotate12 (classes, -h.root));
            return h;
        }

        int nearest (double pitch, unsigned mask) const noexcept
        {
            // the closest note there is; of two as close, the lower
            const int base = (int) std::floor (pitch);
            int best = base; double d = 1e9;
            for (int p = base - 12; p <= base + 13; ++p)
                if (has (mask, p)) { const double e = std::abs (p - pitch); if (e < d - 1e-4) { d = e; best = p; } }
            return best;
        }
        /** n notes of the scale away from pitch (which is brought into it first if it is outside). */
        int step (int pitch, int n) const noexcept
        {
            const unsigned mask = n >= 0 ? up : down;
            if (mask == 0) return pitch;
            int p = pitch;
            for (int k = std::abs (n); k > 0; --k) { int guard = 0; do { p += n > 0 ? 1 : -1; } while (! has (mask, p) && ++guard < 12); }
            return p;
        }
    };

    //==============================================================================
    struct Settings
    {
        std::array<float, numSettings> v {};
        double beatsPerBar = 4.0;                      // in quarters
        double tempo = 120.0;
        unsigned keys = 0; int lowestKey = 60;         // held keys' pitch classes (Input: Quantizer)
        int transpose = 0;                             // the key held, from middle C (Input: Transpose)
        std::array<const UserWave*, 8> imported {};

        double get (int k) const noexcept { return (double) v[(size_t) k]; }
        int whole (int k) const noexcept { return (int) std::lround (v[(size_t) k]); }
        bool on (int k) const noexcept { return v[(size_t) k] > 0.5f; }

        double chapterLength() const noexcept { return forms[std::clamp (whole (kForm), 0, 4)] * beatsPerBar; }
        double cycleLength() const noexcept { const double q = cycles[std::clamp (whole (kCycle), 0, numCycles - 1)].quarters; return q > 0.0 ? q : -q * beatsPerBar; }
        static double rate (int index) noexcept { return rates[std::clamp (index, 0, numRates - 1)].quarters; }
        static std::int64_t stepAt (double t, double len) noexcept { return (std::int64_t) std::floor (t / len + 1.0e-7); }
        static int turn (std::int64_t k, int n) noexcept { return (int) (((k % n) + n) % n); }

        bool gateOn (std::int64_t k) const noexcept { return (((unsigned) whole (kGate)) >> turn (k, std::clamp (whole (kGateSteps), 2, 16)) & 1u) != 0; }
        bool tieAt (double t) const noexcept { return (((unsigned) whole (kTie)) >> turn (stepAt (t, rate (whole (kTieRate))), std::clamp (whole (kTieSteps), 2, 16)) & 1u) != 0; }
        double modAt (double t) const noexcept { return get (kM1 + turn (stepAt (t, rate (whole (kModRate))), std::clamp (whole (kModSteps), 2, 16))) * 0.01; }
        /** The place in the wave's table: the knob and the Frame sequencer together. */
        double frameAt (double t) const noexcept
        {
            const int n = std::clamp (whole (kFrameSteps), 2, 16); const double len = rate (whole (kFrameRate));
            const auto k = stepAt (t, len);
            double a = get (kF1 + turn (k, n));
            if (on (kFrameSmooth)) a += (get (kF1 + turn (k + 1, n)) - a) * std::clamp (t / len - (double) k, 0.0, 1.0);
            return std::clamp ((get (kFrame) + a) * 0.01, 0.0, 1.0);
        }
        double wave (double frame, double phase) const noexcept
        {
            const int w = whole (kWave);
            if (w >= numWaves) { const auto* u = imported[(size_t) std::min (w - numWaves, 7)]; return u != nullptr ? u->at (frame, phase) : waveAt (0, frame, phase); }
            return waveAt (w, frame, phase);
        }
        double phaseAt (double t) const noexcept { return wrap01 (t / cycleLength() + 1.0e-9 + get (kNudgeX) * 0.01); }
        /** The wave's height where the playhead is at t, 0 to 1 over the note range. */
        double heightAt (double t) const noexcept { return std::clamp (0.5 + 0.5 * (wave (frameAt (t), phaseAt (t)) + get (kNudgeY) * 0.01), 0.0, 1.0); }

        double velocityAt (double t) const noexcept { return whole (kModTo) == toVelocity ? modAt (t) : get (kVelocity) * 0.01; }
        double lengthAt (double t) const noexcept { return std::clamp (whole (kModTo) == toLength ? modAt (t) : get (kLength) * 0.01, 0.01, 1.0); }
        double chanceAt (double t) const noexcept { return whole (kModTo) == toProbability ? modAt (t) : 1.0; }

        int low() const noexcept { return std::min (whole (kLow), whole (kHigh)); }
        int high() const noexcept { return std::max (whole (kLow), whole (kHigh)); }

        const Tongue& tongue (bool second) const noexcept { return tongues[(size_t) std::clamp (whole (second ? kTongueB : kTongue), 0, numTongues - 1)]; }
        /** The tongue that decides what cannot be mixed: scale, manner of ending, chords. */
        const Tongue& leading() const noexcept { return tongue (get (kBlend) > 50.0); }
        Harmony harmony() const noexcept
        {
            if (whole (kInput) == inQuantizer) return Harmony::fromKeys (keys, lowestKey);
            const auto& t = leading();
            const bool own = get (kSpeak) > 0.0 && on (kOwnScale) && t.scale >= 0;
            return Harmony::fromScale (own ? t.scale : whole (kScale), whole (kRoot));
        }
        /** The wave's own note at t: through the transposition, the scale and the octave. */
        int waveNote (double t, const Harmony& h) const noexcept
        {
            const int in = whole (kInput);
            const double raw = low() + heightAt (t) * (high() - low()) + (in == inBefore ? transpose : 0);
            return std::clamp (h.nearest (raw, h.up | h.down) + 12 * whole (kOctave) + (in == inAfter ? transpose : 0), 0, 127);
        }
    };

    //==============================================================================
    struct Event
    {
        double on = 0.0, off = 0.0;                    // quarters
        double velocity = 0.8, cents = 0.0, slide = 0.0;      // slide: semitones it starts away from its pitch
        std::uint8_t pitch = 60, voice = 0;            // voice 0 is the line; the others are what a process adds
        bool spoken = false;                           // the tongue's (else the wave's)
        bool legato = false;                           // runs into the next note
    };

    class Score
    {
    public:
        static constexpr int maxEvents = 4096, maxLine = 1100;
        std::array<Event, maxEvents> events;
        int count = 0;
        std::int64_t chapter = 0;
        double start = 0.0, end = 0.0;
        Harmony harmony;

        void make (const Settings& s, std::int64_t c) noexcept
        {
            set = &s; chapter = c; count = 0; num = 0;
            const double L = s.chapterLength();
            start = (double) c * L; end = start + L;
            harmony = s.harmony();
            if (harmony.held && harmony.up == 0) return;                       // no key held: silence
            const int again = agains[std::clamp (s.whole (kAgain), 0, 4)];
            auto epochOf = [&] (std::int64_t k) { return again == 0 ? (std::int64_t) 0 : (std::int64_t) std::floor ((double) k / again); };
            seed = hash (0x4E4F4D4Full, (std::uint64_t) s.whole (kTake), (std::uint64_t) epochOf (c));
            seedBefore = hash (0x4E4F4D4Full, (std::uint64_t) s.whole (kTake), (std::uint64_t) epochOf (c - 1));
            const double speak = s.get (kSpeak) * 0.01;
            if (speak <= 0.0) { waveSpan (start, end); return; }
            blend();
            outsideNow = set->get (kOutside) <= 0.0 && ! (s.on (kOwnScale) && lead->scale >= 0) ? 0.0 : harmony.held ? outside() : 1.0;
            speakChapter (speak);
            std::sort (events.begin(), events.begin() + count, [] (const Event& a, const Event& b) { return a.on < b.on || (a.on == b.on && a.voice < b.voice); });
        }

        /** The first event at or after t. */
        int from (double t) const noexcept
        {
            int a = 0, b = count;
            while (a < b) { const int m = (a + b) / 2; if (events[(size_t) m].on < t) a = m + 1; else b = m; }
            return a;
        }

    private:
        const Settings* set = nullptr;
        std::uint64_t seed = 0, seedBefore = 0;

        // ===== the tongue in force: the two chosen, mixed
        double ivl[7][25] {}, pc[3][2][12] {}, cell[numCells] {}, dev[numDevices] {}, devSum = 0.0;
        double stay = 1.0, phraseQ[3] {}, restQ[3] {}, swing = 1.0, touch = 0.9, accent = 0.0, glide = 0.0, soft = 1.0, handmade = 0.0;
        const Tongue* lead = nullptr, * maker = nullptr;     // maker: whose process
        int process = pNone;
        double beat = 1.0;                                   // the tongue's beat, in quarters (Pace)

        void blend() noexcept
        {
            const auto& s = *set; const auto& a = s.tongue (false); const auto& b = s.tongue (true);
            const double y = std::clamp (s.get (kBlend) * 0.01, 0.0, 1.0), x = 1.0 - y;
            auto mixRow = [&] (const std::uint8_t* p, const std::uint8_t* q, double* to, int n)
            {
                double sp = 0.0, sq = 0.0;
                for (int i = 0; i < n; ++i) { sp += p[i]; sq += q[i]; }
                for (int i = 0; i < n; ++i) to[i] = x * p[i] / std::max (1.0, sp) + y * q[i] / std::max (1.0, sq);
            };
            for (int k = 0; k < 7; ++k) mixRow (a.ivl[k], b.ivl[k], ivl[k], 25);
            for (int f = 0; f < 3; ++f) for (int g = 0; g < 2; ++g) mixRow (a.pc[f][g], b.pc[f][g], pc[f][g], 12);
            mixRow (a.cell, b.cell, cell, numCells);
            auto m = [&] (float p, float q) { return x * p + y * q; };
            devSum = 0.0;
            for (int i = 0; i < numDevices; ++i) { dev[i] = m (a.dev[i], b.dev[i]); if (i != dTihai) devSum += dev[i]; }
            stay = m (a.stay, b.stay); swing = m (a.swing, b.swing); touch = m (a.touch, b.touch); accent = m (a.accent, b.accent); glide = m (a.glide, b.glide); soft = m (a.soft, b.soft);
            for (int i = 0; i < 3; ++i) { phraseQ[i] = m (a.phrase[i], b.phrase[i]); restQ[i] = m (a.rest[i], b.rest[i]); }
            handmade = x * (a.measured ? 0.0 : 1.0) + y * (b.measured ? 0.0 : 1.0);
            lead = &s.leading();
            const int from = s.whole (kProcess);             // Off, First, Second
            maker = from == 2 ? &b : &a;
            process = from == 0 ? (int) pNone : maker->process;
            // With the Tempo: a player who was measured at 180 plays twice as many notes to a beat at 90, not half as fast
            const int pace = s.whole (kPace); const double at = lead->tempo > 0.0f ? s.tempo / lead->tempo : 1.0;
            beat = pace == paceHalf ? 2.0 : pace == paceDouble ? 0.5 : pace == paceTempo ? (at < 0.7 ? 0.5 : at > 2.0 ? 2.0 : 1.0) : 1.0;
        }

        // ===== the wave's own notes (the sequencer without a tongue)
        void waveSpan (double a, double b) noexcept
        {
            const auto& s = *set;
            const double len = Settings::rate (s.whole (kGateRate)), push = (s.get (kSwing) - 50.0) * 0.02 * len;
            auto at = [&] (std::int64_t k) { return (double) k * len + ((k & 1) != 0 ? push : 0.0); };
            auto sounds = [&] (std::int64_t k) { return s.gateOn (k) && unit (hash (seed, 0xC4A9CEull, (std::uint64_t) k)) < s.chanceAt ((double) k * len) + 1.0e-9; };
            for (auto k = Settings::stepAt (a + len * 0.999999, len); (double) k * len < b - 1.0e-9 && count < maxEvents; ++k)
            {
                if (! sounds (k)) continue;
                const double g = (double) k * len;
                auto& e = events[(size_t) count++];
                e = {};
                e.on = at (k);
                e.pitch = (std::uint8_t) s.waveNote (g, harmony);
                e.velocity = std::clamp (s.velocityAt (g), 0.01, 1.0);
                e.cents = harmony.cents[(size_t) (((e.pitch - harmony.root) % 12 + 12) % 12)];
                if (s.tieAt (g))
                {
                    // held into the next step; where that step is silent, through it, and on while the tie is
                    auto n = k + 1;
                    while (! sounds (n) && s.tieAt ((double) n * len) && n - k < 64) ++n;
                    e.off = sounds (n) ? at (n) : at (n + 1);
                    e.legato = sounds (n);
                }
                else e.off = e.on + (at (k + 1) - e.on) * s.lengthAt (g);
            }
        }

        // ===== the skeleton of a spoken line: when, how strong
        struct Note { double on = 0.0, until = 0.0; int phrase = 0; bool strong = false, first = false, last = false, low = false; double push = 0.0; int pitch = 60; double slide = 0.0; };
        std::array<Note, maxLine> line;
        int num = 0;

        static double quantile (const double* q, double u) noexcept
        {
            // through the 20th, 50th and 80th percentiles, with an end each way
            if (u < 0.2) return q[0] * (0.45 + 0.55 * u / 0.2);
            if (u < 0.5) return q[0] + (q[1] - q[0]) * (u - 0.2) / 0.3;
            if (u < 0.8) return q[1] + (q[2] - q[1]) * (u - 0.5) / 0.3;
            return q[2] * (1.0 + 0.5 * (u - 0.8) / 0.2);
        }

        int chooseCell (double u, int wasDiv, bool mustStart, bool ending) const noexcept
        {
            double w[numCells], sum = 0.0;
            for (int i = 0; i < numCells; ++i)
            {
                double x = cell[i];
                if (cells[i].div == wasDiv && wasDiv > 1) x *= stay;
                if (mustStart && cells[i].mask == 0) x = 0.0;
                if (ending) x *= cells[i].mask == 0 ? 0.6 : (cells[i].mask & 1u) != 0 && cells[i].div <= 2 ? 2.0 : 0.5;
                w[i] = x; sum += x;
            }
            if (sum <= 0.0) return 1;
            double t = u * sum;
            for (int i = 0; i < numCells; ++i) { t -= w[i]; if (t < 0.0) return i; }
            return numCells - 1;
        }

        Note* add (double on, int phrase) noexcept
        {
            if (num >= maxLine || on >= end - 1.0e-6) return nullptr;
            auto& n = line[(size_t) num++]; n = {}; n.on = on; n.phrase = phrase;
            return &n;
        }

        void addCell (int which, double at, int phrase) noexcept
        {
            const auto& c = cells[which];
            for (int i = 0; i < c.div; ++i)
                if (((c.mask >> i) & 1u) != 0)
                {
                    double x = (double) i / c.div;
                    if (c.div == 2 && i == 1) x = swing / (1.0 + swing);
                    if (auto* n = add (at + x * beat, phrase)) n->strong = i == 0;
                }
        }

        bool gateOpen (double at) const noexcept
        {
            // a beat speaks where the Gate sequencer has any step on in it
            const double len = Settings::rate (set->whole (kGateRate));
            for (auto k = Settings::stepAt (at, len); (double) k * len < at + beat - 1.0e-9; ++k) if (set->gateOn (k)) return true;
            return false;
        }

        // ===== a chapter
        void speakChapter (double speak) noexcept
        {
            const auto& s = *set;
            const bool looping = process == pPhase || process == pAdditive || process == pInterlock;
            if (looping) { patternChapter(); return; }

            double t = start; int phrase = 0;
            const bool land = tihai (seedBefore, chapter - 1);          // the last chapter's three lead here
            for (int guard = 0; t < end - 1.0e-6 && guard < 256; ++guard, ++phrase)
            {
                const auto h = hash (seed, 0x9114ull, (std::uint64_t) phrase);
                double length = std::max (1.0, std::round (quantile (phraseQ, unit (hash (h, 1))))) * beat;
                if (process == pPalindrome) { int d[7]; double total = 0.0; mirrored (h, d, total); length = std::max (2.0, std::round (length / (total * 0.25 * beat))) * total * 0.25 * beat; }
                double rest = std::max (0.0, quantile (restQ, unit (hash (h, 2)))) * beat * s.get (kBreath) * 0.01;
                rest = std::max (rest > 0.2 * beat ? 1.0 : 0.0, std::floor (rest / beat + 0.25)) * beat;                 // the next begins on a beat: its rhythm may still start after it
                const double stop = std::min (end, t + length), next = std::min (end, t + std::ceil ((std::max (t + beat, stop + rest) - t) / beat - 1.0e-6) * beat);
                if (unit (hash (h, 3)) < speak || speak >= 1.0) { const int first = num; speakPhrase (t, stop, next, phrase, h, land && phrase == 0); closePhrase (first, stop, next); }
                else waveSpan (t, next);
                t = next;
            }
            if (tihai (seed, chapter)) threeTimes();
            pitches (0, num, seed);
            emit();
            voices();
        }

        void speakPhrase (double a, double b, double next, int phrase, std::uint64_t h, bool landing) noexcept
        {
            const auto& s = *set;
            if (landing) { if (auto* n = add (a, phrase)) { n->strong = true; n->push = 0.25; } }
            if (process == pStochastic) { stochastic (a, b, phrase, h); return; }
            if (process == pChance) { chance (a, next, phrase, h); return; }
            if (process == pPalindrome) { palindrome (a, b, phrase, h); return; }
            if (process == pDrift) { drift (a, next, phrase, h); return; }
            const int moduleBeats = process == pModules ? std::max (1, (int) std::lround (1.0 + unit (hash (h, 11)) * maker->pa)) : 0;
            const int moduleTimes = std::max (1, (int) std::lround (maker->pb));
            int was = 0;
            for (int k = 0; a + k * beat < b - 1.0e-6; ++k)
            {
                const double at = a + k * beat;
                std::uint64_t hk = hash (h, 0xBEA7ull, (std::uint64_t) k);
                if (moduleBeats > 0) hk = hash (seed, 0x40Dull, (std::uint64_t) (k / (moduleBeats * moduleTimes)), (std::uint64_t) (k % moduleBeats));
                if (landing && k == 0) continue;
                const bool last = at + beat >= b - 1.0e-6;
                const int c = chooseCell (unit (hash (hk, 5)), was, k == 0, last);
                was = cells[c].div;
                if (! gateOpen (at)) continue;
                if (unit (hash (hk, 6)) >= s.chanceAt (at) + 1.0e-9) continue;
                addCell (c, at, phrase);
            }
            if (process == pGroups) groupAccents();
        }

        void closePhrase (int first, double stop, double next) noexcept
        {
            if (first >= num) return;
            line[(size_t) first].first = true; line[(size_t) num - 1].last = true;
            const double most = std::max (stop, std::min (next, stop + beat * 0.5));
            for (int i = first; i < num; ++i) line[(size_t) i].until = i + 1 < num ? line[(size_t) i + 1].on : most;
        }

        /** Accents that count in their own groups (3+3+2, 2+2+3 ...) whatever the bar does. */
        void groupAccents() noexcept
        {
            static constexpr int g5[] { 2, 3 }, g7[] { 2, 2, 3 }, g8[] { 3, 3, 2 }, g11[] { 3, 3, 3, 2 }, g12[] { 3, 3, 2, 2, 2 }, g13[] { 3, 5, 5 };
            const int n = (int) std::lround (maker->pa);
            const int* g = n == 5 ? g5 : n == 7 ? g7 : n == 11 ? g11 : n == 12 ? g12 : n == 13 ? g13 : g8;
            const int parts = n == 5 ? 2 : n == 7 || n == 8 || n == 13 ? 3 : n == 11 ? 4 : n == 12 ? 5 : 3, total = n == 5 || n == 7 || n == 11 || n == 12 || n == 13 ? n : 8;
            const double u = (maker->pb > 0.5f ? 0.5 : 0.25) * beat;
            for (int i = 0; i < num; ++i)
            {
                auto& e = line[(size_t) i];
                if (e.phrase < 0) continue;
                const auto k = Settings::stepAt (e.on + 1.0e-6, u); int x = Settings::turn (k, total), at = 0; bool head = false;
                for (int j = 0; j < parts; ++j) { if (x == at && std::abs (e.on - (double) k * u) < 1.0e-3) head = true; at += g[j]; }
                e.strong = head; e.push = head ? 0.22 : -0.08;
            }
        }

        void stochastic (double a, double b, int phrase, std::uint64_t h) noexcept
        {
            // times between notes drawn from an exponential law; its density changes with each cloud. As groups (pa 1): one speed each
            const double mean = beat * std::exp (std::log (0.09) + unit (hash (h, 21)) * std::log (0.9 / 0.09));
            double t = a;
            for (int k = 0; t < b - 1.0e-6 && k < 256; ++k)
            {
                if (auto* n = add (t, phrase)) { n->strong = unit (hash (h, 22, (std::uint64_t) k)) < 0.3; n->push = (0.35 * (unit (hash (h, 23, (std::uint64_t) (maker->pa > 0.5f ? 0 : k))) - 0.5)); }
                const double gap = maker->pa > 0.5f ? mean * 0.6 : -mean * std::log (1.0 - 0.98 * unit (hash (h, 24, (std::uint64_t) k)));
                t += std::max (beat / 12.0, gap);
            }
        }

        void chance (double a, double next, int phrase, std::uint64_t h) noexcept
        {
            // each half beat throws for one of 64: most of them are silence
            for (int k = 0; a + k * beat * 0.5 < next - 1.0e-6; ++k)
            {
                const int hexagram = (int) (unit (hash (h, 31, (std::uint64_t) k)) * 64.0);
                if (hexagram >= 9) continue;
                if (auto* n = add (a + (k + (hexagram % 3) / 3.0) * beat * 0.5, phrase)) { n->strong = (hexagram & 1) != 0; n->push = ((hexagram % 8) / 8.0 - 0.45); }
            }
        }

        /** Lengths that read the same from either end (in quarters of a beat; the middle one has half as much again of one
            added). Returns how many; total is how long they last. */
        static int mirrored (std::uint64_t h, int* d, double& total) noexcept
        {
            static constexpr int lengths[] { 1, 2, 3, 5, 7 };
            const int half = 2 + (int) (unit (hash (h, 41)) * 2.0), n = 2 * half + 1; total = 0.5;
            for (int i = 0; i <= half; ++i) d[i] = d[n - 1 - i] = lengths[(size_t) (unit (hash (h, 42, (std::uint64_t) i)) * (i == half ? 5.0 : 3.6))];
            for (int i = 0; i < n; ++i) total += d[i];
            return n;
        }

        void palindrome (double a, double b, int phrase, std::uint64_t h) noexcept
        {
            // over and over against the bar, each time whole
            int d[7]; double total = 0.0; const int n = mirrored (h, d, total), half = n / 2;
            double t = a; const double u = beat * 0.25; int k = 0;
            while (t < b - 1.0e-6 && k < 512)
            {
                const int i = k % n;
                if (auto* e = add (t, phrase)) { e->strong = i == 0 || i == half; e->push = i == half ? 0.18 : 0.0; }
                t += d[i] * u + (i == half ? u * 0.5 : 0.0); ++k;
            }
        }

        void drift (double a, double next, int phrase, std::uint64_t h) noexcept
        {
            // three to five slow notes, the same again and again; one note of them is not quite where it was
            const int n = 3 + (int) (unit (hash (seed, 51)) * 3.0);
            double t = a;
            for (int k = 0; t < next - 1.0e-6 && k < 64; ++k)
            {
                if (auto* e = add (t, phrase)) { e->strong = k % n == 0; e->low = false; e->push = -0.05; }
                const double d = 0.75 + 0.5 * std::floor (unit (hash (seed, 52, (std::uint64_t) (k % n))) * 4.0);
                t += beat * (d + (unit (hash (h, 53, (std::uint64_t) k)) < 0.2 ? 0.25 : 0.0));
            }
        }

        // ===== a phrase three times, its last note on the next downbeat
        bool tihai (std::uint64_t sd, std::int64_t) const noexcept { return dev[dTihai] > 0.0 && set->whole (kProcess) != 0 && unit (hash (sd, 0x71AAull)) < dev[dTihai] * set->get (kSpeak) * 0.01; }
        void threeTimes() noexcept
        {
            const int k = 3 + (int) (unit (hash (seed, 0x71ABull)) * 3.0), g = 1 + (int) (unit (hash (seed, 0x71ACull)) * 3.0);
            const double u = beat * 0.25, first = end - (3 * k + 2 * g) * u;
            if (first < start + beat) return;
            while (num > 0 && line[(size_t) num - 1].on >= first - 1.0e-6) --num;
            for (int i = 0; i < count; ++i) if (events[(size_t) i].on >= first - 1.0e-6) { events[(size_t) i] = events[(size_t) --count]; --i; }
            if (num > 0) line[(size_t) num - 1].until = std::min (line[(size_t) num - 1].until, first);
            for (int r = 0; r < 3; ++r)
                for (int i = 0; i < k; ++i)
                    if (auto* n = add (first + (r * (k + g) + i) * u, 1000 + r)) { n->strong = i == 0; n->push = 0.1; n->first = i == 0; n->last = i == k - 1; n->until = n->on + (i == k - 1 ? (g + 1) * u : u); }
        }

        // ===== patterns: a few beats that go round, and what is done to them
        void patternChapter() noexcept
        {
            const auto& s = *set;
            const int beats = std::max (1, maker->loop);
            const double loop = beats * beat, u = beat * 0.25;
            // the pattern, once, from time 0
            if (process == pAdditive)
            {
                const int most = std::clamp ((int) std::lround (maker->pb), 3, 16);
                for (int i = 0; i < most; ++i) if (auto* n = add (i * u, 0)) { n->strong = i % 2 == 0; n->until = (i + 1) * u; }
            }
            else if (process == pInterlock)
            {
                // about half the sixteenths, never more than two together, never two empty: the other hand takes the rest
                int full = 0, empty = 1;
                for (int i = 0; i < beats * 4; ++i)
                {
                    bool yes = unit (hash (seed, 61, (std::uint64_t) i)) < 0.55;
                    if (full >= 2) yes = false; if (empty >= 1 && ! yes && i > 0 && full == 0) yes = true;
                    if (yes) { if (auto* n = add (i * u, 0)) { n->strong = i % 4 == 0; n->until = (i + 1) * u; } ++full; empty = 0; } else { full = 0; ++empty; }
                }
            }
            else
            {
                int was = 0;
                for (int k = 0; k < beats; ++k) { const int c = chooseCell (unit (hash (seed, 62, (std::uint64_t) k)), was, k == 0, false); was = cells[c].div; addCell (c, k * beat, 0); }
                for (int i = 0; i < num; ++i) line[(size_t) i].until = i + 1 < num ? line[(size_t) i + 1].on : loop;
            }
            if (num == 0) return;
            line[0].first = true;
            pitches (0, num, seed);

            auto put = [&] (int i, double on, double length, int voice, int move)
            {
                if (on < start - 1.0e-9 || on >= end - 1.0e-9) return;
                if (! gateOpen (std::floor (on / beat + 1e-7) * beat) || unit (hash (seed, 63, (std::uint64_t) std::llround (on * 96.0))) >= s.chanceAt (on) + 1.0e-9) return;
                say (line[(size_t) i], on, on + length, voice, move);
            };
            const bool more = s.on (kVoices) && ! bending();
            if (process == pAdditive)
            {
                // lengths 3, 4, ... and back again, each played twice, from bar 1 of the session
                const int lo = std::clamp ((int) std::lround (maker->pa), 1, num), hi = num;
                std::int64_t whole = 0; for (int m = lo; m <= hi; ++m) whole += 2 * m; for (int m = hi - 1; m > lo; --m) whole += 2 * m;
                const auto k0 = Settings::stepAt (start, u), k1 = Settings::stepAt (end - 1.0e-6, u);
                for (auto k = k0; k <= k1; ++k)
                {
                    int x = (int) (((k % whole) + whole) % whole), m = lo, up = 1;
                    while (x >= 2 * m) { x -= 2 * m; m += up; if (m > hi) { m = std::max (lo, hi - 1); up = -1; } if (m < lo) { m = lo; up = 1; } }
                    put (x % m, (double) k * u, u, 0, 0);
                }
                return;
            }
            const auto r0 = (std::int64_t) std::floor (start / loop) - 2, r1 = (std::int64_t) std::ceil (end / loop) + 1;
            const double hold = std::max (1.0, (double) maker->pa) * loop, slip = std::max (1.0, (double) maker->pb) * loop;
            auto ahead = [&] (double t) { const double x = std::max (0.0, t), q = std::floor (x / hold), r = x - q * hold; return (q + shape::smooth ((r - (hold - slip)) / slip)) * u; };
            for (auto r = r0; r <= r1; ++r)
                for (int i = 0; i < num; ++i)
                {
                    const double at = (double) r * loop + line[(size_t) i].on, length = line[(size_t) i].until - line[(size_t) i].on;
                    put (i, at, length, 0, 0);
                    if (process == pPhase && more)
                    {
                        // the second player is ahead by a sixteenth more each time round `hold`: where was it when it played this?
                        const double lap = std::floor (std::max (0.0, at) / hold) * u, turns = std::floor (lap / loop) * loop;
                        for (double extra : { 0.0, loop })
                        {
                            double t = at + turns + extra;
                            for (int j = 0; j < 24; ++j) t = at + turns + extra - ahead (t);
                            if (t >= start - 1.0e-9 && t < end - 1.0e-9 && ! alreadyAt (t, 1)) put (i, t, length, 1, 0);
                        }
                    }
                }
            if (process == pInterlock && more)
            {
                // the other hand: every sixteenth the first leaves, on the neighbour note
                const auto k0 = Settings::stepAt (start, u), k1 = Settings::stepAt (end - 1.0e-6, u); const int n = beats * 4;
                for (auto k = k0; k <= k1; ++k)
                {
                    const int x = Settings::turn (k, n); bool taken = false; int near = 0; double best = 1e9;
                    for (int i = 0; i < num; ++i) { const double d = line[(size_t) i].on / u - x; if (std::abs (d) < 0.01) taken = true; if (std::abs (d) < best) { best = std::abs (d); near = i; } }
                    if (! taken) put (near, (double) k * u, u, 1, 1);
                }
            }
        }
        bool alreadyAt (double t, int voice) const noexcept { for (int i = count - 1, n = 0; i >= 0 && n < 64; --i, ++n) if (events[(size_t) i].voice == voice && std::abs (events[(size_t) i].on - t) < 1.0e-6) return true; return false; }

        // ===== pitches
        bool bending() const noexcept { return set->get (kBend) > 0.0; }

        double outside() const noexcept
        {
            // how a note that is not in the scale weighs beside one that is
            if (harmony.held) return set->get (kOutside) > 50.0 ? (set->get (kOutside) - 50.0) * 0.01 : 0.0;
            const double o = set->get (kOutside) * 0.01;
            if (set->on (kOwnScale) && lead->scale >= 0) return o <= 0.5 ? 0.0 : (o - 0.5) * 0.6;       // its scale is its law
            const double c = o <= 0.5 ? 2.0 * o : 1.0 + 4.0 * (o - 0.5);
            return c * (1.0 - 0.75 * handmade);
        }

        static int kindOf (int i) noexcept { return i <= -5 ? 0 : i <= -3 ? 1 : i < 0 ? 2 : i == 0 ? 3 : i <= 2 ? 4 : i <= 4 ? 5 : 6; }

        /** The twelve notes in their order, made by the kind of row its composer made, never by copying one. */
        void makeRow (int kind, std::uint64_t h, std::array<int, 12>& row) const noexcept
        {
            unsigned used = 0; auto put = [&] (int i, int p) { p = ((p % 12) + 12) % 12; row[(size_t) i] = p; used |= 1u << p; };
            if (kind == 2)
            {
                // three notes, and their mirror, their reverse and the reverse of their mirror, until all twelve are there
                static constexpr int seeds[][2] { { 1, 4 }, { 1, 3 }, { 1, 5 }, { 2, 6 } };
                for (int attempt = 0; attempt < 64; ++attempt)
                {
                    used = 0; const auto g = hash (h, 71, (std::uint64_t) attempt);
                    const auto& c = seeds[(size_t) (unit (hash (g, 1)) * 4.0)]; const int a = (int) (unit (hash (g, 2)) * 12.0), order = (int) (unit (hash (g, 3)) * 3.0);
                    int m[3] { 0, order == 0 ? c[0] : order == 1 ? -c[0] : c[1], order == 2 ? c[0] : order == 0 ? -(c[1] - c[0]) : c[1] - c[0] };
                    if (m[1] == m[2] || m[2] == 0) continue;
                    bool ok = true; for (int i = 0; i < 3; ++i) put (i, a + m[i]);
                    for (int q = 1; q < 4 && ok; ++q)
                    {
                        ok = false;
                        for (int tr = 0; tr < 12 && ! ok; ++tr)
                        {
                            const int shift = (tr * 7 + (int) (unit (hash (g, 4, (std::uint64_t) q)) * 12.0)) % 12;
                            int v[3]; unsigned mask = 0;
                            for (int i = 0; i < 3; ++i) { const int j = q == 1 || q == 2 ? 2 - i : i; v[i] = (((q == 1 || q == 3 ? -m[j] : m[j]) + shift) % 12 + 12) % 12; mask |= 1u << v[i]; }
                            if ((mask & used) == 0 && mask != 0) { for (int i = 0; i < 3; ++i) put (q * 3 + i, v[i]); ok = true; }
                        }
                    }
                    if (ok && used == 0xfff) return;
                }
            }
            if (kind == 1)
            {
                // thirds, minor and major in turn, climbing through triads that share two notes; whole tones at the end
                for (int attempt = 0; attempt < 24; ++attempt)
                {
                    used = 0; int p = (int) (unit (hash (h, 72, (std::uint64_t) attempt)) * 12.0), n = 0; bool minor = attempt % 2 == 0;
                    while (n < 9 && (used & (1u << (p % 12))) == 0) { put (n++, p); p += minor ? 3 : 4; minor = ! minor; }
                    if (n < 6) continue;
                    int q = row[(size_t) n - 1];
                    while (n < 12) { int k = 2; while (k < 14 && (used & (1u << ((q + k) % 12))) != 0) k += k < 12 ? 2 : 1; if (k >= 14) { k = 1; while ((used & (1u << ((q + k) % 12))) != 0) ++k; } q = (q + k) % 12; put (n++, q); }
                    return;
                }
            }
            // six notes whose mirror, moved, is the other six; the second half follows the first upside down
            for (int attempt = 0; attempt < 256; ++attempt)
            {
                int six[6]; used = 0;
                for (int i = 0; i < 6; ++i) { int p; int tries = 0; do p = (int) (unit (hash (h, 73, (std::uint64_t) attempt, (std::uint64_t) (i * 40 + tries))) * 12.0); while ((used & (1u << p)) != 0 && ++tries < 39); six[i] = p; used |= 1u << p; }
                for (int tr = 0; tr < 12; ++tr)
                {
                    unsigned other = 0; for (int x : six) other |= 1u << (((tr - x) % 12 + 12) % 12);
                    if ((other & used) == 0 && (other | used) == 0xfff) { for (int i = 0; i < 6; ++i) { put (i, six[i]); } for (int i = 0; i < 6; ++i) put (6 + i, tr - six[i]); return; }
                }
            }
            for (int i = 0; i < 12; ++i) row[(size_t) i] = (i * 7) % 12;
        }

        /** Where the wave would have the line at t, in semitones. */
        double target (double t) const noexcept { const auto& s = *set; return s.low() + s.heightAt (t) * (s.high() - s.low()) + (s.whole (kInput) == inBefore ? s.transpose : 0); }

        void pitches (int from, int to, std::uint64_t h) noexcept
        {
            const auto& s = *set;
            const int lo = s.low(), hi = std::max (s.high(), lo + 1);
            const double follow = std::clamp (s.get (kFollow) * 0.01, 0.0, 1.0), sigma = 2.0 + 16.0 * (1.0 - follow) * (1.0 - follow) + 5.0 * (1.0 - follow), out = outside();
            const bool own = s.on (kOwnScale) && lead->scale >= 0;

            std::array<int, 12> row {}; const bool rows = process == pRow && ! harmony.held;
            if (rows) makeRow ((int) std::lround (maker->pa), h, row);
            int rowAt = 0;

            int prev = 60, kind = 3, prevLow = 48; bool anyLow = false;
            int queue[16], queued = 0, taken = 0; double slides[16] {};
            int drifting[8] {}; int driftN = 0;
            if (process == pDrift) driftN = 3 + (int) (unit (hash (seed, 51)) * 3.0);
            const bool free = lead->free;
            int centre = harmony.root;
            Harmony here = harmony;

            for (int i = from; i < to; ++i)
            {
                auto& n = line[(size_t) i];
                const auto hn = hash (h, 0x9017ull, (std::uint64_t) i);
                const double aim = target (n.on);
                if (n.first)
                {
                    queued = taken = 0; kind = 3;
                    // a free tongue starts each phrase in a key of its own (unless kept inside)
                    centre = harmony.root;
                    if (free && out > 0.0 && ! harmony.held && ! own) { static constexpr int away[] { 0, 0, 7, 5, 2, 10, 0, 9 }; centre = (harmony.root + away[(size_t) (unit (hash (h, 0xF4EEull, (std::uint64_t) n.phrase)) * 8.0)]) % 12; }
                    here = harmony; if (centre != harmony.root) { here.root = centre; here.up = rotate12 (harmony.up, centre - harmony.root); here.down = rotate12 (harmony.down, centre - harmony.root); }
                }
                const int beatIndex = (int) Settings::stepAt (n.on + 1.0e-6, beat);

                if (rows)
                {
                    // one note after another in the row's order, forwards, upside down, backwards, both; the wave says how high
                    const int form = (rowAt / 12) % 4, k = rowAt % 12, moved = (int) (unit (hash (h, 74, (std::uint64_t) (rowAt / 12))) * 12.0); ++rowAt;
                    int p = row[(size_t) (form >= 2 ? 11 - k : k)]; if ((form & 1) != 0) p = 2 * row[0] - p;
                    p = (((p + moved + harmony.root) % 12) + 12) % 12;
                    const double scatter = maker->pb * (unit (hash (hn, 75)) - 0.5) * 2.0;
                    int q = (int) std::lround (aim + scatter); q += (((p - q) % 12) + 18) % 12 - 6;
                    n.pitch = prev = foldTo (q, lo, hi); continue;
                }
                if (process == pDrift && driftN > 0)
                {
                    const int k = (i - from) % driftN;
                    if (i - from < driftN) { int p = here.nearest (aim, here.up); if (k > 0) { p = drifting[k - 1] + (unit (hash (hn, 76)) < 0.5 ? -1 : 1) * (unit (hash (hn, 77)) < 0.55 ? 1 : 11 + 2 * (k & 1)); } drifting[k] = foldTo (p, lo, hi); }
                    else if (k == ((i - from) / driftN) % driftN && unit (hash (hn, 78)) < 0.6) drifting[k] = foldTo (drifting[k] + (unit (hash (hn, 79)) < 0.5 ? -1 : 1), lo, hi);
                    n.pitch = drifting[k]; prev = n.pitch; continue;
                }

                // one line that is two: every few notes the low voice has its say
                const bool lower = process == pTwo && (maker->pa <= 2.5f ? ! n.strong && ((int) std::lround ((n.on / beat - beatIndex) * 4.0) % 2 == 0) : (i - from) % (int) std::lround (maker->pa) == 0);
                Harmony at = here;
                if (process == pTwo && maker->pb > 0.5f && ! harmony.held)
                {
                    // the roots fall by fifths within the scale, one a beat
                    int r = here.root; const int turns = ((beatIndex % 7) + 7) % 7;
                    for (int k = 0; k < turns; ++k) for (int j = 0; j < 3; ++j) r = here.step (r + 60, 1) - 60;
                    at.root = ((r % 12) + 12) % 12; at.family = familyOf (rotate12 (here.up, -at.root));
                }
                n.low = lower;
                if (lower)
                {
                    const double want = lo + 0.22 * (hi - lo);
                    int best = prevLow; double bw = -1.0;
                    for (int p = lo; p <= hi; ++p) if (has (here.up, p)) { const int d = ((p - at.root) % 12 + 12) % 12; const double w = pc[at.family][1][d] * std::exp (-0.5 * (p - want) * (p - want) / 20.0) * (anyLow ? std::exp (-0.12 * std::abs (p - prevLow)) : 1.0) * (0.6 + 0.4 * unit (hash (hn, 81, (std::uint64_t) p))); if (w > bw) { bw = w; best = p; } }
                    n.pitch = prevLow = best; anyLow = true; continue;
                }

                if (n.first && taken >= queued)
                {
                    n.pitch = choose (at, -1, 3, aim, 3.0, out, own, 1, n.last, hash (hn, 1), lo, hi);
                    prev = n.pitch; kind = 3; continue;
                }
                if (taken >= queued && ! n.last && devSum > 0.0 && process != pPhase && process != pAdditive && process != pBells && process != pCloud && i + 2 < to && line[(size_t) i + 2].phrase == n.phrase
                    && unit (hash (hn, 2)) < std::min (0.75, devSum) * (0.22 + 0.38 * handmade))       // (a measured player's tables have his devices in them already)
                {
                    device (at, prev, aim, follow, out, i, from, hash (hn, 3), queue, slides, queued); taken = 0;
                }
                if (taken < queued)
                {
                    int p = queue[taken]; n.slide = slides[taken]; ++taken;
                    if (out <= 0.0) p = at.nearest (p + (p >= prev ? 0.01 : -0.01), p >= prev ? at.up : at.down);
                    p = foldTo (p, lo, hi);
                    // a device the wave has left behind is given up
                    if (std::abs (p - aim) > 3.0 * sigma) queued = taken = 0;
                    kind = kindOf (std::clamp (p - prev, -12, 12)); n.pitch = prev = p; continue;
                }
                const int p = choose (at, prev, kind, aim, sigma, out, own, n.strong ? 1 : 0, n.last, hash (hn, 4), lo, hi);
                kind = kindOf (std::clamp (p - prev, -12, 12)); n.pitch = prev = p;
            }
        }

        static int foldTo (int p, int lo, int hi) noexcept
        {
            while (p > hi) p -= 12; while (p < lo) p += 12;
            return p > hi ? (p - hi < lo - (p - 12) ? hi : lo) : p;
        }

        /** The next note: how often this tongue goes this way from here, how often it sits on that degree of this chord,
            and how far that is from where the wave points. prev -1: a first note, by the degree and the wave alone. */
        int choose (const Harmony& h, int prev, int kind, double aim, double sigma, double out, bool own, int strong, bool last, std::uint64_t r, int lo, int hi) const noexcept
        {
            double w[128]; double sum = 0.0;
            const int a = prev < 0 ? lo : std::max (lo, prev - 12), b = prev < 0 ? hi : std::min (hi, prev + 12);
            const bool looking = set->get (kFollow) > 0.0 || prev < 0;
            for (int p = a; p <= b; ++p)
            {
                const int d = ((p - h.root) % 12 + 12) % 12, i = prev < 0 ? 0 : p - prev;
                double x = prev < 0 ? 1.0 : ivl[kind][i + 12];
                x *= pc[h.family][strong][d];
                if (! has (i >= 0 ? h.up : h.down, p)) x *= out;
                if (looking) { const double z = (p - aim) / sigma; x *= std::exp (-0.5 * z * z) + 1.0e-7; }
                if (last)
                {
                    // where a phrase ends: the tongue's resting notes, or the chord's
                    const bool rest = lead->land != 0 && (own || lead->scale < 0) ? has (lead->land, d) : (d == 0 || d == 7 || d == (h.family == 1 ? 3 : 4) || d == 2);
                    x *= rest ? 1.0 : 0.12;
                }
                w[p] = x; sum += x;
            }
            if (sum <= 1.0e-300) return std::clamp (h.nearest (aim, h.up | h.down), 0, 127);
            double t = unit (r) * sum;
            for (int p = a; p <= b; ++p) { t -= w[p]; if (t < 0.0 && w[p] > 0.0) return p; }
            for (int p = b; p >= a; --p) if (w[p] > 0.0) return p;
            return prev < 0 ? lo : prev;
        }

        // ===== the devices: what a hand has learned to do
        void device (const Harmony& h, int prev, double aim, double follow, double out, int i, int from, std::uint64_t r, int* q, double* sl, int& n) const noexcept
        {
            n = 0; for (int k = 0; k < 16; ++k) sl[k] = 0.0;
            double t = unit (hash (r, 1)) * devSum; int d = 0;
            for (; d < numDevices; ++d) { if (d == dTihai) continue; t -= dev[d]; if (t < 0.0) break; }
            if (d >= numDevices) return;
            const int dir = unit (hash (r, 2)) < follow ? (aim >= prev ? 1 : -1) : (unit (hash (r, 3)) < 0.5 ? 1 : -1);
            const double u = unit (hash (r, 4)), v = unit (hash (r, 5));
            const bool minor = h.family == 1, colour = out > 0.0;
            auto push = [&] (int p) { if (n < 16) q[n++] = p; };
            auto rootNear = [&] (int p) { return p - (((p - h.root) % 12) + 12) % 12; };
            auto pentatonic = [&] (int index, int base) { static constexpr int ma[] { 0, 2, 4, 7, 9 }, mi[] { 0, 3, 5, 7, 10 }; const int o = (int) std::floor (index / 5.0); return base + 12 * o + (minor ? mi : ma)[index - 5 * o]; };
            auto pentaIndex = [&] (int p) { const int base = rootNear (p); int best = 0, e = 99; for (int k = 0; k < 6; ++k) if (std::abs (pentatonic (k, base) - p) < e) { e = std::abs (pentatonic (k, base) - p); best = k; } return best; };
            switch (d)
            {
                case dRun:       { int p = prev; const int len = 4 + (int) (u * 5.0); for (int k = 0; k < len; ++k) push (p = h.step (p, dir)); break; }
                case dArp:       { int p = prev; const int len = 3 + (int) (u * 2.0); for (int k = 0; k < len; ++k) push (p = h.step (p, 2 * dir)); if (v < 0.6) { push (p = h.step (p, -dir)); push (h.step (p, -dir)); } break; }
                case dDigital:   { const int base = rootNear (prev) + (dir < 0 && u < 0.5 ? -12 : 0); const int c[] { 0, 2, minor ? 3 : 4, 7 }; for (int k = 0; k < 4; ++k) push (base + c[dir > 0 ? k : 3 - k]); break; }
                case dThirds:
                {
                    // 1 2 3 5 in three keys a major third apart, each entered by the nearest way
                    if (! colour) break;
                    int base = rootNear (prev); const int cells3 = 2 + (int) (u * 2.0); const bool down = v < 0.7;
                    for (int c = 0; c < cells3; ++c) { const int x[] { 0, 2, 4, 7 }; for (int k = 0; k < 4; ++k) push (base + x[(c & 1) != 0 ? 3 - k : k]); base += down ? -4 : 8 - 12 * (c & 1); }
                    break;
                }
                case dEnclosure:
                {
                    // the target from above by the scale and from below by a half step
                    int g = prev + dir * (2 + (int) (u * 4.0)); const int chord[] { 0, minor ? 3 : 4, 7, h.family == 0 ? 11 : 10 }; int best = g, e = 99;
                    for (int c : chord) for (int o = -1; o <= 1; ++o) { const int p = rootNear (g) + c + 12 * o; if (std::abs (p - g) < e) { e = std::abs (p - g); best = p; } }
                    if (v < 0.7) { push (h.step (best, 1)); push (colour ? best - 1 : h.step (best, -1)); } else { push (colour ? best - 1 : h.step (best, -1)); push (h.step (best, 1)); }
                    push (best); break;
                }
                case dChrom:     { if (! colour) break; const int len = 3 + (int) (u * 4.0); for (int k = 1; k <= len; ++k) push (prev + dir * k); break; }
                case dQuartal:   { int p = prev; push (p += 5 * dir); push (p += 5 * dir); if (u < 0.6) { push (p -= 2 * dir); push (p -= 5 * dir); } break; }
                case dPenta:     { const int base = rootNear (prev), a = pentaIndex (prev); const int pat[2][8] { { 1, 2, 3, 1, 2, 3, 4, 2 }, { 1, 0, 2, 1, 3, 2, 4, 3 } }; const int len = u < 0.5 ? 4 : 8; for (int k = 0; k < len; ++k) push (pentatonic (a + dir * pat[v < 0.6 ? 0 : 1][k], base)); break; }
                case dSide:
                {
                    const int base = rootNear (prev), a = pentaIndex (prev), away = u < 0.7 ? 1 : -1;
                    for (int k = 1; k <= 3; ++k) push (pentatonic (a + dir * k, base));
                    if (colour) for (int k = 3; k >= 0; --k) push (pentatonic (a + dir * k, base) + away);
                    for (int k = 0; k < 3; ++k) push (pentatonic (a + dir * k, base)); break;
                }
                case dSequence:
                {
                    // the last few notes again, a step along
                    const int len = 3 + (int) (u * 2.0); if (i - from < len) break;
                    for (int k = 0; k < len; ++k) if (line[(size_t) (i - 1 - k)].phrase != line[(size_t) i].phrase) return;
                    const int by = dir * (v < 0.6 ? 1 : 2), times = unit (hash (r, 6)) < 0.45 ? 2 : 1;
                    for (int m = 1; m <= times; ++m) for (int k = 0; k < len; ++k) push (h.step (line[(size_t) (i - len + k)].pitch, by * m));
                    break;
                }
                case dRepeat:    { const int len = 1 + (int) (u * 3.0); for (int k = 0; k < len; ++k) push (prev); break; }
                case dTurn:      { if (v < 0.5) { push (h.step (prev, 1)); push (prev); push (h.step (prev, -1)); push (prev); } else { push (h.step (prev, dir)); push (prev); push (h.step (prev, dir)); } break; }
                case dOctave:    { int p = prev + 12 * dir; push (p); p = h.step (p, -dir); push (p); if (u < 0.5) push (h.step (p, -dir)); break; }
                case dPairs:
                {
                    const int base = rootNear (prev); const int t1[] { 0, minor ? 3 : 4, 7 }, t2[] { 2, 6, 9 }, t3[] { 5, 9, 12 }; const int* second = minor || h.family == 2 ? t3 : t2;
                    for (int k = 0; k < 3; ++k) push (base + t1[dir > 0 ? k : 2 - k]); for (int k = 0; k < 3; ++k) push (base + second[dir > 0 ? k : 2 - k]); break;
                }
                case dZigzag:    { int p = prev; const int len = 4 + (int) (u * 3.0); for (int k = 0; k < len; ++k) { p = (k & 1) == 0 ? h.step (p, 3 * dir) : h.step (p, -(v < 0.5 ? 2 : 1) * dir); push (p); } break; }
                case dCurl:
                {
                    // a blue note leaned on, and let go
                    const int base = rootNear (prev); const int which = (int) (u * 3.0); const int a = which == 0 ? 3 : which == 1 ? 6 : 10, b = which == 0 ? (minor ? 5 : 4) : which == 1 ? 7 : 12;
                    if (! colour) { push (h.step (prev, dir)); push (prev); break; }
                    push (base + a); sl[n - 1] = -1.0; push (base + b); push (base + (which == 2 ? 7 : which == 1 ? 3 : 0)); break;
                }
                case dDim:       { if (! colour) break; int p = prev; static constexpr int s4[] { 1, 3, 4, 3 }; const int len = 2; for (int m = 0; m < len; ++m) { for (int x : s4) push (p + dir * x); p += 3 * dir; } break; }
                case dWhole:     { if (! colour) break; const int len = 4 + (int) (u * 3.0); for (int k = 1; k <= len; ++k) push (prev + 2 * dir * k); break; }
                default: break;
            }
        }

        // ===== from the skeleton to notes
        void say (const Note& n, double on, double off, int voice, int move) noexcept
        {
            if (count >= maxEvents) return;
            const auto& s = *set;
            int p = keepIn (n.pitch); if (move != 0) p = harmony.step (p, move);
            const auto h = hash (seed, 0xEEull, (std::uint64_t) std::llround (on * 960.0), (std::uint64_t) voice);
            auto& e = events[(size_t) count++]; e = {};
            e.on = on; e.voice = (std::uint8_t) voice; e.spoken = true;
            const int in = s.whole (kInput);
            e.pitch = (std::uint8_t) std::clamp (p + 12 * s.whole (kOctave) + (in == inAfter ? s.transpose : 0), 0, 127);
            const double level = s.velocityAt (on) * soft * (1.0 + (n.strong ? -0.04 : 0.04) * accent + n.push + 0.10 * (unit (hash (h, 1)) - 0.5) + 0.12 * ((p - s.low()) / std::max (1.0, (double) (s.high() - s.low())) - 0.5)) * (voice == 0 ? 1.0 : 0.86) * (n.low ? 0.9 : 1.0);
            e.velocity = std::clamp (level, 0.02, 1.0);
            const double part = touch * std::min (1.0, s.lengthAt (on) / 0.8);
            e.legato = part >= 0.97 && ! n.last;
            e.off = e.legato ? off : on + std::max (0.02, (off - on) * std::min (1.0, n.last ? std::max (part, 0.85) : part));
            e.cents = harmony.cents[(size_t) (((p - harmony.root) % 12 + 12) % 12)];
            e.slide = n.slide;
            if (voice == 0 && glide > 0.0 && ! n.first && n.slide == 0.0 && unit (hash (h, 2)) < glide * 0.6) e.slide = unit (hash (h, 3)) < 0.5 ? -1.0 : -2.0;
        }

        /** With Outside at 0, or a chord held by hand, nothing at all is outside: neither a device's note nor an added voice's. */
        int keepIn (int p) const noexcept { return outsideNow > 0.0 || has (harmony.up | harmony.down, p) ? p : harmony.nearest (p, harmony.up | harmony.down); }
        double outsideNow = 1.0;

        void emit() noexcept { for (int i = 0; i < num; ++i) say (line[(size_t) i], line[(size_t) i].on, std::max (line[(size_t) i].until, line[(size_t) i].on + 0.03), 0, 0); }

        void extra (double on, double off, int pitch, int voice, double velocity) noexcept
        {
            if (count >= maxEvents || on < start - 1.0e-9 || on >= end - 1.0e-9) return;
            auto& e = events[(size_t) count++]; e = {};
            e.on = on; e.off = off; e.voice = (std::uint8_t) voice; e.spoken = true; e.velocity = std::clamp (velocity, 0.02, 1.0);
            const int up = 12 * set->whole (kOctave) + (set->whole (kInput) == inAfter ? set->transpose : 0);
            e.pitch = (std::uint8_t) std::clamp (keepIn (pitch - up) + up, 0, 127);
        }

        /** What a process adds beside the line: bells, a second speed, chords, a drone. */
        void voices() noexcept
        {
            const auto& s = *set;
            if (! s.on (kVoices) || bending()) return;
            const int first = 0, last = count, up = 12 * s.whole (kOctave) + (s.whole (kInput) == inAfter ? s.transpose : 0);
            const int n = last - first;
            auto spoken = [&] (int i) { return events[(size_t) i].spoken && events[(size_t) i].voice == 0; };
            const unsigned triad = rotate12 ((1u << 0) | (1u << (harmony.family == 1 ? 3 : 4)) | (1u << 7), harmony.root);
            switch (process)
            {
                case pBells:
                    // the triad's nearest note under the line, then over it, turn about
                    for (int i = 0; i < n; ++i) if (spoken (i)) { const auto e = events[(size_t) i]; int p = e.pitch; const int d = (Settings::stepAt (e.on + 1e-6, beat) & 1) == 0 ? -1 : 1; do p += d; while (! has (triad, p)); extra (e.on, e.off, p, 1, e.velocity * 0.85); }
                    break;
                case pCanon:
                {
                    // the same line faster, begun late so that both arrive together at the chapter's end
                    const double r = (double) maker->pb / std::max (1.0f, maker->pa);
                    for (int i = 0; i < n; ++i) if (spoken (i)) { const auto e = events[(size_t) i]; extra (end - (end - e.on) * r, end - (end - e.off) * r, foldTo (harmony.step (e.pitch - up, 4), s.low(), std::max (s.high(), s.low() + 12)) + up, 1, e.velocity * 0.9); }
                    break;
                }
                case pCloud:
                    // three more, each at its own speed and a half step away
                    for (int v = 1; v <= 3; ++v) { static constexpr double speed[] { 1.0, 8.0 / 7.0, 9.0 / 8.0, 7.0 / 8.0 }; static constexpr int by[] { 0, -1, 1, 2 }; for (int i = 0; i < n; ++i) if (spoken (i)) { const auto e = events[(size_t) i]; extra (start + (e.on - start) * speed[v], start + (e.off - start) * speed[v], e.pitch + by[v], v, e.velocity * 0.7); } }
                    break;
                case pPlaning:
                    // the chord moves with the tune, all of it together
                    for (int i = 0; i < n; ++i) if (spoken (i) && events[(size_t) i].off - events[(size_t) i].on > 0.3 * beat)
                    {
                        const auto e = events[(size_t) i];
                        if (maker->pa > 0.5f) { extra (e.on, e.off, e.pitch - 2, 1, e.velocity * 0.7); extra (e.on, e.off, e.pitch - 5, 2, e.velocity * 0.7); extra (e.on, e.off, e.pitch - 8, 3, e.velocity * 0.7); }
                        else { extra (e.on, e.off, harmony.step (e.pitch, -2), 1, e.velocity * 0.7); extra (e.on, e.off, harmony.step (e.pitch, -4), 2, e.velocity * 0.7); }
                    }
                    break;
                case pDrone:
                {
                    int p = s.low() - (((s.low() - harmony.root) % 12) + 12) % 12; 
                    const double every = 2.0 * s.beatsPerBar;
                    for (double t = std::floor (start / every) * every; t < end - 1e-6; t += every) extra (std::max (t, start), std::max (t, start) + every - 0.02, p + up, 1, 0.6 * s.get (kVelocity) * 0.01);
                    break;
                }
                default: break;
            }
            if (lead->chord == cNone || process == pPlaning) return;
            for (int i = 0; i < n; ++i)
            {
                const auto e = events[(size_t) i];
                if (! spoken (i) || (lead->chord != cOctave && e.off - e.on < 0.3 * beat) || unit (hash (seed, 0xC0ull, (std::uint64_t) std::llround (e.on * 960.0))) >= lead->chordAmount) continue;
                const double v = e.velocity * 0.75; auto below = [&] (int d) { return harmony.step (e.pitch, -d); };
                switch (lead->chord)
                {
                    case cOctave:   extra (e.on, e.off, e.pitch - 12, 1, v); break;
                    case cThirds:   extra (e.on, e.off, below (2), 1, v); extra (e.on, e.off, below (4), 2, v); break;
                    case cSevenths: extra (e.on, e.off, below (2), 1, v); extra (e.on, e.off, below (4), 2, v); extra (e.on, e.off, below (6), 3, v); break;
                    case cRootless: { int p = e.pitch - 3; int found = 0; const int want[] { harmony.family == 1 ? 3 : 4, harmony.family == 0 ? 11 : 10, 2 }; for (int k = 0; k < 14 && found < 3; ++k, --p) for (int w : want) if ((((p - harmony.root) % 12) + 12) % 12 == w) { extra (e.on, e.off, p, ++found, v); break; } break; }
                    case cQuartal:  extra (e.on, e.off, e.pitch - 5, 1, v); extra (e.on, e.off, e.pitch - 10, 2, v); break;
                    case cCluster:  extra (e.on, e.off, e.pitch - 1, 1, v); if (v > 0.45) extra (e.on, e.off, e.pitch - 7, 2, v); break;
                    default:        extra (e.on, e.off, below (3), 1, v); extra (e.on, e.off, below (5), 2, v); break;
                }
            }
        }
    };
}

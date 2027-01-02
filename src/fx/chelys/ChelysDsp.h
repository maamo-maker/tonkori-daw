#pragma once

#include "ChelysBank.h"

/*  Chelys: the violin, the viola, the cello and the contrabass, played by one musician or up to ten. docs/CHELYS.md tells how
    each number here was measured.

    A note is not a recording played back. The string's harmonics are set moment by moment from what the recordings say they are
    at this pitch, on this string, this loud; so one bow goes on through any number of notes, louder and softer, as a hand does
    it. What moves them is recorded: each stroke takes its shape, its pitch and its vibrato from a stroke of a real player. The
    bow's noise is recorded too, and follows the string's period. Both go through the instrument's body. Short and plucked notes
    are the recordings themselves.

    - Harmonics are worked out every `hop` samples (2.7 ms) and the sound goes from one set to the next. A note, or anything
      else that is told to the player, cuts the hop short where it stands, so a note at sample k sounds from sample k, and the
      host's block size changes nothing.
    - All of it is 64-bit. Nothing allocates, locks or waits once prepare() has returned.
    - The same notes from a fresh start give the same sound to the bit: what is left to chance is drawn from one seed. */

namespace tonkori::chelys
{
    /** What can be set while it plays, as the engine has it (FxChelys.cpp has the window's units). */
    enum Setting
    {
        dynamics, expression, vibrato, vibratoSpeed, vibratoDelay, vibratoSwells, bowPlace, bowWeight, bowNoise, attackSpeed, ringing, tightness, slides, slurSpeed,
        bowChanges, avoidOpen, onString, sympathy, mute, phrasing, intonation, players, looseness, stageWidth, tuning, transpose, bend, bendRange, touch,
        tremoloSpeed, trillWidth, trillSpeed, human, bowLength, velocityCurve, sustain, wolfNote, tone, bite, chordRoll, settings
    };
    enum Articulation { legato, longNotes, marcato, flautando, ponticello, tremolo, trill, harmonicNotes, staccato, spiccato, pizzicato, snapPizzicato, colLegno, slideNotes, bodyTaps, articulations };

    inline double ordinary (int setting) noexcept
    {
        switch (setting)
        {
            case dynamics: return 0.6;          case expression: return 1.0;    case vibrato: return 0.42;      case vibratoSpeed: return 5.6;
            case vibratoDelay: return 0.18;     case vibratoSwells: return 1.0; case bowNoise: return 1.0;      case ringing: return 1.0;
            case tightness: return 0.6;         case slides: return 0.5;        case avoidOpen: return 1.0;     case sympathy: return 0.5;
            case phrasing: return 0.5;          case intonation: return 0.5;    case players: return 1.0;       case looseness: return 0.5;
            case stageWidth: return 0.5;        case bendRange: return 2.0;     case tremoloSpeed: return 12.5; case trillWidth: return 2.0;
            case trillSpeed: return 6.6;        case human: return 1.0;         case bowLength: return 1.0;     case velocityCurve: return 1.0;
            case tone: return -0.35;            case bite: return 1.0;          case chordRoll: return 1.0;     default: return 0.0;
        }
    }

    constexpr int mostPlayers = 10;

    //==============================================================================
    /** The bodies of up to ten instruments of a kind: a maker never made the same one twice. */
    struct Bodies
    {
        struct One { Taps plate, left, right; };
        std::array<One, mostPlayers> of;
        double size = 0.0, width = 0.5;

        static int blockFor (double rate) noexcept { return rate > 100000.0 ? 512 : (rate > 50000.0 ? 256 : 128); }
        static int longest (double rate) noexcept  { double s = 0.0; for (auto& t : traits) s = std::max (s, t.bodyTail); return (int) (rate * s) + 1; }

        /** size: -1 smaller to 1 larger. width: how differently the two near microphones hear the plate, 0 to 1. */
        Bodies (const Bank& bank, double rate, double sizeWanted, double widthWanted) : size (sizeWanted), width (widthWanted)
        {
            static constexpr double own[mostPlayers] { 1.0, 1.022, 0.981, 1.012, 0.97, 1.031, 0.99, 1.006, 0.976, 1.017 };
            const int block = blockFor (rate);
            for (int i = 0; i < mostPlayers; ++i)
            {
                plate (of[(size_t) i], bank, rate, block, own[i] * std::exp2 (-size * 0.18));
                sides (of[(size_t) i], bank, rate, block, i);
            }
        }

    private:
        /** The resonance curve as a filter that answers as soon as it can (minimum phase), as a struck body does. */
        static void plate (One& o, const Bank& bank, double rate, int block, double scale)
        {
            const int n = acoustics::nextPow2 ((int) (32768.0 * rate / 50000.0)), half = n / 2; Fft fft (n);
            std::vector<cd> bins ((size_t) half + 1); std::vector<double> x ((size_t) n);
            const double lowest = noteHz (bank.lowest) * 0.62;
            for (int i = 0; i <= half; ++i)
            {
                const double hz = i * rate / n; double db = bank.body (hz * scale);
                if (hz < lowest) db -= 18.0 * std::log2 (lowest / std::max (hz, 6.0));
                bins[(size_t) i] = cd (db * 0.11512925464970229, 0.0);
            }
            fft.inverse (bins.data(), x.data());
            for (int i = 1; i < half; ++i) { x[(size_t) i] *= 2.0; x[(size_t) (n - i)] = 0.0; }
            fft.forward (x.data(), bins.data());
            for (auto& b : bins) b = std::polar (std::exp (b.real()), b.imag());
            bins[0] = cd (bins[0].real(), 0.0); bins[(size_t) half] = cd (bins[(size_t) half].real(), 0.0);
            fft.inverse (bins.data(), x.data());
            const int length = (int) (rate * bank.trait().bodyTail);
            for (int i = 0; i < length; ++i) if (i > length * 0.6) x[(size_t) i] *= 0.5 + 0.5 * std::cos (acoustics::pi * (i - length * 0.6) / (length * 0.4));
            o.plate = Taps (x.data(), length, block);
        }
        /** A plate seen from two places close to it: every frequency as loud as it was, each a little later than its neighbour, and above the
            lowest notes not the same on the left as on the right. */
        void sides (One& o, const Bank& bank, double rate, int block, int which) const
        {
            const int n = acoustics::nextPow2 ((int) (4096.0 * rate / 50000.0)), half = n / 2; Fft fft (n); const double low = noteHz (bank.lowest);
            const double perBin = n * 48000.0 / (4096.0 * rate);
            for (int side = 0; side < 2; ++side)
            {
                Chance both, own; both.s = 0x1234567ull * (std::uint64_t) (which * 2 + 3) + 77ull; own.s = 0x9876543ull * (std::uint64_t) (which * 2 + side + 5) + 13ull;
                for (int i = 0; i < 20; ++i) { both.unit(); own.unit(); }
                std::vector<cd> bins ((size_t) half + 1); std::vector<double> x ((size_t) n);
                double phase = 0.0, a = 0.0, b = 0.0, a1 = 0.5, b1 = 0.5; int drawn = -1;
                for (int i = 0; i <= half; ++i)
                {
                    const double hz = i * rate / n;
                    // (a new delay is aimed at every 35 Hz, whatever the rate)
                    for (const int step = (int) (i / perBin); drawn < step;) if (++drawn % 3 == 0) { a1 = both.unit(); b1 = own.unit(); }
                    const double turn = 1.0 - std::pow (0.65, 1.0 / perBin); a += (a1 - a) * turn; b += (b1 - b) * turn;
                    const double late = 0.0005 + 0.0045 * a * ease ((hz - low * 1.4) / (low * 4.6)) + width * 0.0032 * b * ease ((hz - low * 5.4) / 900.0);
                    phase -= 2.0 * acoustics::pi * late * rate / n;
                    bins[(size_t) i] = std::polar (1.0, phase);
                }
                bins[0] = cd (1.0, 0.0); bins[(size_t) half] = cd (bins[(size_t) half].real(), 0.0);
                fft.inverse (bins.data(), x.data());
                const int length = (int) (1024.0 * std::max (1.0, rate / 48000.0));
                for (int i = 0; i < length; ++i) if (i > length * 0.7) x[(size_t) i] *= 0.5 + 0.5 * std::cos (acoustics::pi * (i - length * 0.7) / (length * 0.3));
                (side == 0 ? o.left : o.right) = Taps (x.data(), length, block);
            }
        }
    };

    //==============================================================================
    /** One period of a string, made of its harmonics. */
    class Period
    {
    public:
        static constexpr int longest = 4096;
        Period() : tiny (512), small (1024), middling (2048), large (4096), bins (longest / 2 + 1) {}
        /** The shortest that holds k harmonics with some eighteen points to the highest one's period. */
        static int sizeFor (int k) noexcept { return k > 110 ? 4096 : (k > 55 ? 2048 : (k > 28 ? 1024 : 512)); }
        /** amplitude[1 .. k] to a table of `size` and the points its reader looks at on either side. */
        void make (const double* amplitude, int k, int size, double* table) noexcept
        {
            const double scale = 0.5 * size;
            std::fill (bins.begin(), bins.begin() + size / 2 + 1, cd());
            for (int i = 1; i <= k && i < size / 2; ++i) bins[(size_t) i] = cd (0.0, -amplitude[i] * scale);
            (size == 512 ? tiny : (size == 1024 ? small : (size == 2048 ? middling : large))).inverse (bins.data(), table + 1);
            table[0] = table[size]; table[size + 1] = table[1]; table[size + 2] = table[2];
        }
        static double at (const double* table, double x) noexcept          // (table + 1 is the period's first point)
        {
            const int i = (int) x; const double f = x - i, before = table[i], y0 = table[i + 1], y1 = table[i + 2], y2 = table[i + 3];
            const double c1 = 0.5 * (y1 - before), c2 = before - 2.5 * y0 + 2.0 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - before) + 1.5 * (y0 - y1);
            return ((c3 * f + c2) * f + c1) * f + y0;
        }
    private:
        Fft tiny, small, middling, large;
        std::vector<cd> bins;
    };

    /** What the strings of every player have in common. */
    struct Shared
    {
        const Bank* bank = nullptr;
        double rate = 48000.0;
        int hop = 128;
        std::array<double, settings> set {};
        double ring[strings][bands] {};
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
        void playing (const Bank& b) noexcept
        {
            bank = &b;
            for (int s = 0; s < strings; ++s)
                for (int k = 0; k < bands; ++k)
                {
                    const double x = k / 2.0; const int i = std::min (3, (int) x);
                    ring[s][k] = std::min (mix (b.ringTimes[s * 5 + i], b.ringTimes[s * 5 + i + 1], std::min (1.0, x - i)), 0.75) * (k > 6 ? 0.6 : 1.0);
                }
        }
    };

    //==============================================================================
    /** A take being read: the noise by the string's own periods, the movements by time. */
    struct Reader
    {
        const Take* take = nullptr; double period = 0.0, frame = 0.0;

        void start (const Take& t, double atFrame) noexcept
        {
            take = &t; frame = atFrame;
            period = clamp (atFrame / framesPerSecond * noteHz (t.note), 0.0, t.periods - 3.0);
        }
        double sample (double at) const noexcept
        {
            const double x = std::max (0.0, at) * take->perPeriod; const int i = std::min ((int) x, take->periods * take->perPeriod - 2); const double f = x - (int) x;
            return take->noise[i] * (1.0 - f) + take->noise[i + 1] * f;
        }
        double noise (double periodsOn) noexcept
        {
            const Take& t = *take; double v = 0.0;
            if (t.attackOnly != 0) { v = period < t.periods - 2 ? sample (period) : 0.0; period += periodsOn; return v * t.scale; }
            const int over = std::max (8, std::min ((t.loopTo - t.loopFrom) / 3, (int) (t.periods * 0.2)));
            if (period > t.loopTo - over)
            {
                // the end of the loop goes over into its beginning, as loud all the way
                const double a = (period - (t.loopTo - over)) / over, again = period - (t.loopTo - over) + t.loopFrom;
                v = sample (period) * std::sqrt (std::max (0.0, 1.0 - a)) + sample (again) * std::sqrt (a);
                period += periodsOn; if (period >= t.loopTo - 1) period = again + periodsOn;
            }
            else { v = sample (period); period += periodsOn; }
            return v * t.scale;
        }
        /** The noise passed over unheard. */
        void skip (double periodsOn) noexcept { period += periodsOn; if (take->attackOnly == 0 && period >= take->loopTo - 1) period = take->loopFrom + (period - take->loopTo + 1); }

        void movement (double* band, double& cents) const noexcept
        {
            frameAt (frame, band, cents);
            const Take& t = *take; const int over = std::max (10, (t.frameTo - t.frameFrom) / 4);
            if (t.attackOnly == 0 && frame > t.frameTo - over)
            {
                const double a = (frame - (t.frameTo - over)) / over; double o[bands], c = 0.0; frameAt (frame - (t.frameTo - over) + t.frameFrom, o, c);
                for (int b = 0; b < bands; ++b) band[b] = mix (band[b], o[b], a);
                cents = mix (cents, c, a);
            }
        }
        void advance (double frames) noexcept
        {
            const Take& t = *take; frame += frames;
            if (t.attackOnly == 0 && frame >= t.frameTo - 1) { const int over = std::max (10, (t.frameTo - t.frameFrom) / 4); frame = frame - (t.frameTo - over) + t.frameFrom; }
            else if (t.attackOnly != 0 && frame > t.frames - 2) frame = t.frames - 2;
        }
    private:
        void frameAt (double q, double* band, double& cents) const noexcept
        {
            const Take& t = *take; const int i = (int) clamp (q, 0.0, t.frames - 2.0); const double f = clamp (q - i, 0.0, 1.0);
            for (int b = 0; b < bands; ++b) band[b] = (t.movement[i * bands + b] * (1.0 - f) + t.movement[(i + 1) * bands + b] * f) * 0.01;
            cents = (t.pitch[i] * (1.0 - f) + t.pitch[i + 1] * f) * 0.1;
        }
    };

    //==============================================================================
    /** One string, and the bow on it. */
    class String
    {
    public:
        enum class From { silence, aBowChange, anotherString };

        void belongTo (Shared& s, Chance& c, int which) noexcept { shared = &s; chance = &c; index = which; }
        void rest() noexcept
        {
            // (not the tables: a string that starts from silence starts from an empty one)
            active = bowing = open = hasPeriod = trillUp = inHop = false; note = -1; target = from = pitch = 60.0; glide = 1.0; glideTime = 0.02; glideShape = 0.0;
            phase = hz = hzFrom = hzTo = loudness = age = sinceNote = 0.0; u = 1.0; stroke = {}; now = tableNow = 0; vibratoTake = nullptr; vibratoAt = vibratoDepth = cents = 0.0;
            dipAge = 9.0; dipWidth = 0.04; dipDepth = offAtFirst = offAfter = sliding = bendBy = tremoloAt = trillAt = wolf = drift = burst = accent = noteGain = gainBy = anew = strokeBend = strokeOff = 0.0; side = 1.0; shade.fill (0.0); shadeTo.fill (0.0);
            tremoloLength = 0.08; tremoloWeight = tremoloNow = 1.0; offAfterSeconds = -1.0; burstTime = 0.05; strokeAge = 9.0; shortRing = 0.7; articulation = legato;
            for (auto& j : noiseNow) j.fill (0.0);
            for (auto& j : noiseTo) j.fill (0.0);
            accentNow.fill (0.0); accentTo.fill (0.0);
        }

        // what the player asks about a string
        bool active = false, bowing = false, open = false;
        int note = -1, articulation = legato;
        double target = 60.0, pitch = 60.0, cents = 0.0, bendBy = 0.0, sinceNote = 0.0, loudness = 0.0, vibratoDepth = 0.0;
        // what the player sets on it
        double offAfterSeconds = -1.0, shortRing = 0.7, gainBy = 0.0, accent = 0.0;

        void dip (double width, double db) noexcept { dipAge = 0.0; dipWidth = width; dipDepth = db; }

        void begin (int key, double at, double loud, int direction, From how, double speed, bool accented, int art) noexcept
        {
            const bool was = active; const double old = pitch;
            articulation = art; setNote (key, at); active = bowing = true; if (! was) age = 0.0;
            sinceNote = 0.0; offAfterSeconds = -1.0; bendBy = (*shared)[bend] * (*shared)[bendRange]; aim();
            if (was) { from = old; glide = 0.0; glideTime = 0.010; glideShape = 0.0; }
            else
            {
                from = pitch = at; glide = 1.0; phase = chance->unit(); hasPeriod = false; hz = 0.0; vibratoDepth = 0.0; u = loud;
                for (auto& q : stroke) q.on = false;
            }
            if (how == From::silence) vibratoDepth = 0.0; else vibratoDepth *= 0.4;
            bow (loud, direction, how, speed, accented); freshVibrato();
            tremoloAt = 0.0; tremoloLength = 0.07; tremoloNow = 0.5; trillAt = 0.0; trillUp = false; dipDepth = 0.0; sliding = 0.0; drift = 0.0;
        }
        /** Another note in the same bow. */
        void slur (int key, double at, double seconds, double shape, double dipDb) noexcept
        {
            from = pitch; setNote (key, at); glide = 0.0; glideTime = seconds; glideShape = shape; dip (std::max (0.030, seconds * 0.55), dipDb); vibratoDepth *= 0.35; sinceNote = 0.0;
            sliding = seconds > 0.08 ? 1.0 : 0.0; aim();
            burst = std::max (burst, (4.0 + 2.0 * chance->unit()) * (*shared)[bite]); burstTime = 0.020;
            noteGain = noteGain * 0.5 + chance->normal() * 0.55 * (*shared)[human]; trillAt = 0.0; trillUp = false;
            if (chance->unit() < 0.5) freshVibrato();
        }
        void changeBow (double loud, int direction, double speed) noexcept
        {
            bow (loud, direction, From::aBowChange, speed, false);
            dip (0.046, -6.6 - 2.6 * chance->unit());
        }
        void release (double longer) noexcept
        {
            bowing = false;
            for (auto& q : stroke) if (q.on) { q.ringingOn = true; q.ringLonger = longer; }
        }
        /** The bow comes back to a string that has only just begun to ring. */
        void bowAgain() noexcept
        {
            bowing = true;
            for (auto& q : stroke) if (q.on && q.ringingOn) { q.gainTo = 0.0; q.gainRate = 1.0 / 0.04; }
        }

        /** What the string does in the hop that begins here. */
        void beginHop (double loud) noexcept;
        /** n samples of it: what reaches the bridge, and the bow's noise (the body is in that already). */
        void write (int at, int n, double* bridge, double* noise) noexcept;
        void endHop() noexcept;
        /** Something happens at sample `at` of the hop: it ends here, as it sounds now. */
        void cutHop (int at) noexcept;

    private:
        struct Stroke
        {
            bool on = false, ringingOn = false, accented = false;
            std::array<Reader, layers> layer; Reader attack;
            double age = 0.0, gain = 0.0, gainTo = 1.0, gainRate = 1.0, speed = 1.0, loud = 1.0, ringLonger = 1.0, noise = 1.0, attackPart = 0.0;
            std::array<double, bands> ring {};
        };
        Shared* shared = nullptr; Chance* chance = nullptr; int index = 0;
        double from = 60.0, glide = 1.0, glideTime = 0.02, glideShape = 0.0, phase = 0.0, hz = 0.0, u = 1.0, age = 0.0;
        std::array<Stroke, 2> stroke; int now = 0;
        std::array<std::array<double, Period::longest + 4>, 2> table {}; std::array<int, 2> tableSize { 2048, 2048 }; int tableNow = 0; bool hasPeriod = false;
        const Take* vibratoTake = nullptr; double vibratoAt = 0.0, dipAge = 9.0, dipWidth = 0.04, dipDepth = 0.0, offAtFirst = 0.0, offAfter = 0.0, sliding = 0.0;
        double tremoloAt = 0.0, tremoloLength = 0.08, tremoloWeight = 1.0, tremoloNow = 1.0, trillAt = 0.0, wolf = 0.0, drift = 0.0, burst = 0.0, burstTime = 0.05, noteGain = 0.0, strokeAge = 9.0;
        bool trillUp = false; double side = 1.0, anew = 0.0;            // which way the bow pulls the string; and where in its period the string starts again, if the bow turns in this hop
        double strokeBend = 0.0, strokeOff = 0.0; std::array<double, bands> shade {}, shadeTo {};      // a tremolo's stroke: how far off it begins, how far off it stays, and its own colour
        // the hop being written
        bool inHop = false; double hzFrom = 0.0, hzTo = 0.0;
        std::array<std::array<double, layers>, 2> noiseNow {}, noiseTo {}; std::array<double, 2> accentNow {}, accentTo {};
        std::array<double, harmonics + 1> amplitude {};

        static double weight (int layer, double loud) noexcept { return std::max (0.0, 1.0 - std::abs (clamp (loud, 0.0, 2.0) - layer)); }
        void setNote (int key, double at) noexcept { note = key; target = at; open = std::abs (at - shared->bank->open[index]) < 0.01; }
        /** How far from the note the finger lands, and how far off it stays once it has heard itself. */
        void aim() noexcept { const double k = (*shared)[intonation]; offAtFirst = chance->normal() * 9.0 * k; offAfter = chance->normal() * 2.6 * k; }

        const Take& nearest (int layer, int besides) const noexcept
        {
            const auto& bank = *shared->bank; const auto& list = bank.byString[index][layer];
            const double want = clamp (target, bank.open[index], bank.open[index] + 40.0) + besides * 3.0;       // (a take every three semitones: now this one, now its neighbour)
            int best = list[0]; double far = 1.0e9;
            for (int id : list) if (const double d = std::abs (bank.takes[(size_t) id].note - want); d < far) { far = d; best = id; }
            return bank.takes[(size_t) best];
        }
        void freshVibrato() noexcept
        {
            const auto& list = shared->bank->vibratos[index];
            vibratoTake = list.empty() ? nullptr : &shared->bank->takes[(size_t) list[(size_t) chance->below ((int) list.size())]];
            vibratoAt = vibratoTake != nullptr ? chance->below (std::max (1, vibratoTake->vibratoFrames / 2)) : 0;
            if (vibratoTake == nullptr) return;
            int k = (int) vibratoAt; const auto* v = vibratoTake->vibrato; const int last = vibratoTake->vibratoFrames - 1;      // from where it crosses the note on its way up
            while (k < last && ! (v[k] <= 0 && v[k + 1] > 0)) ++k;
            vibratoAt = k >= last ? 0 : k;
        }
        void bow (double loud, int, From how, double speed, bool accented) noexcept
        {
            now ^= 1; Stroke& a = stroke[(size_t) now]; Stroke& b = stroke[(size_t) (now ^ 1)];
            if (b.on) { b.gainTo = 0.0; b.gainRate = 1.0 / (b.ringingOn ? 0.03 : (how == From::aBowChange ? 0.038 : 0.018)); }
            a = {}; a.on = true; a.loud = loud; a.speed = speed; a.accented = accented;
            const int besides = chance->below (5) - 2;
            for (int k = 0; k < layers; ++k)
            {
                const Take& t = nearest (k, besides);
                a.layer[(size_t) k].start (t, how == From::silence ? (accented ? t.at12 : std::max (0, t.at20 - 3)) : (how == From::aBowChange && speed <= 1.9 ? t.at8 : t.at12));
            }
            a.gain = how == From::silence ? 0.5 : 0.0; a.gainRate = 1.0 / (how == From::silence ? 0.006 : (how == From::aBowChange ? 0.030 : 0.014));
            strokeAge = 0.0;
            burst = (how == From::silence ? (accented ? 8.0 : 2.5) : (how == From::aBowChange ? 8.5 : 7.0)) * (*shared)[bite] * mix (0.6, 1.25, clamp (loud / 2.0, 0.0, 1.0));
            burstTime = how == From::silence ? 0.05 : 0.034; noteGain = chance->normal() * 1.15 * (*shared)[human];
            if (! accented) return;
            const auto& bank = *shared->bank; int best = -1; double far = 1.0e9;
            for (int id : bank.accents[loud > 1.3 ? 2 : 1]) if (const double d = std::abs (bank.takes[(size_t) id].note - target) + chance->unit() * 4.0; d < far) { far = d; best = id; }
            if (best < 0) { a.accented = false; return; }
            const Take& t = bank.takes[(size_t) best]; a.attack.start (t, std::max (0, t.at12 - 2)); a.attackPart = 1.0;
        }
    };

    inline void String::beginHop (double loud) noexcept
    {
        inHop = false;
        if (! active) return;
        const auto& set = *shared; const auto& bank = *shared->bank; const double dt = shared->hop / shared->rate;
        age += dt; sinceNote += dt;

        // ---- the pitch: where the finger is, the trill, the vibrato, how far off it is
        if (glide < 1.0) glide = std::min (1.0, glide + dt / glideTime);
        double at = mix (from, target, glideShape > 0.0 ? std::pow (ease (glide), 1.0 + glideShape * 0.6) : ease (glide));
        if (articulation == trill && bowing && sinceNote > 0.05)
        {
            const double r = set[trillSpeed] * mix (0.72, 1.0, ease (sinceNote / 0.7)); trillAt += dt * r * 2.0;      // (it gathers speed)
            if (trillAt >= 1.0) { trillAt -= 1.0; trillAt += chance->normal() * 0.05; trillUp = ! trillUp; }
            const double k = ease (trillAt * (1.0 / (r * 2.0)) / 0.016); at += (trillUp ? k : 1.0 - k) * set[trillWidth];
        }
        const bool still = open || articulation == trill || articulation == harmonicNotes || articulation == tremolo || articulation == colLegno;
        double depth = set[vibrato] * 48.0; const double wait = set[vibratoDelay];
        if (set[vibratoSwells] > 0.5) depth *= mix (0.62, 1.18, clamp (u / 2.0, 0.0, 1.0)) * mix (0.88, 1.15, clamp ((target - bank.lowest - 4.0) / 36.0, 0.0, 1.0));
        const double depthTo = still || ! bowing ? 0.0 : ease ((sinceNote - wait * 0.55) / (wait * 0.9 + 0.10));
        vibratoDepth += (depthTo - vibratoDepth) * (1.0 - std::exp (-dt / (depthTo > vibratoDepth ? 0.09 : 0.05)));
        if (! bowing && ! still) vibratoDepth *= std::exp (-dt / 0.25);
        double sway = 0.0;
        if (vibratoTake != nullptr)
        {
            const int i = (int) vibratoAt; const double f = vibratoAt - i;
            if (i + 1 < vibratoTake->vibratoFrames) sway = (vibratoTake->vibrato[i] * (1.0 - f) + vibratoTake->vibrato[i + 1] * f) / 8000.0;
            vibratoAt += dt * framesPerSecond * set[vibratoSpeed] * mix (0.97, 1.05, clamp (u / 2.0, 0.0, 1.0)) / std::max (4.0, vibratoTake->vibratoHz);
            if (vibratoAt >= vibratoTake->vibratoFrames - 1) vibratoAt -= vibratoTake->vibratoFrames - 1;
        }
        cents = (sway - 0.12) * depth * vibratoDepth;                     // (the ear hears the note near the top of the sway, so the finger plays under it)
        const double off = (offAtFirst * std::exp (-sinceNote / 0.09) + offAfter) * (open ? 0.15 : 1.0);
        drift += (-drift * 0.6 * dt) + chance->normal() * std::sqrt (dt) * 1.6 * set[human];

        // ---- the strokes: how loud each band of harmonics is, as the recorded strokes move
        u += (loud - u) * (1.0 - std::exp (-dt / 0.016));
        std::array<double, bands> bandGain {}; double strokeCents = 0.0, strokesSum = 0.0; double part[2][layers + 1] {};
        double noiseLevel[layers]; { const int i = (int) clamp (pitch - bank.lowest, 0.0, bank.notes - 1.0); for (int k = 0; k < layers; ++k) noiseLevel[k] = bank.noiseLevel[(index * bank.notes + i) * layers + k]; }
        for (size_t j = 0; j < 2; ++j)
        {
            Stroke& q = stroke[j]; if (! q.on) continue;
            q.age += dt;
            const double way = q.gainTo > q.gain ? 1.0 : -1.0; q.gain += way * q.gainRate * dt;
            if ((way > 0.0 && q.gain > q.gainTo) || (way < 0.0 && q.gain < q.gainTo)) q.gain = q.gainTo;
            if (q.gainTo == 0.0 && q.gain <= 0.0) { q.on = false; continue; }
            if (q.ringingOn)
            {
                double most = -1.0e9;
                for (size_t b = 0; b < (size_t) bands; ++b) { q.ring[b] -= 60.0 * dt / std::max (0.03, shared->ring[index][b] * q.ringLonger * (open ? 2.6 : 1.0)); most = std::max (most, q.ring[b]); }
                q.noise *= std::exp (-dt / 0.022);
                if (most < -66.0) { q.on = false; continue; }
            }
            const double own = ease ((q.age - 0.10) / 0.16), loudHere = mix (q.loud, u, own), onset = q.age < 0.6 ? q.speed : 1.0;
            double sum[bands] {}, moved[bands], c = 0.0, sumCents = 0.0, weights = 0.0;
            for (int k = 0; k < layers; ++k)
            {
                auto& r = q.layer[(size_t) k]; const double w = weight (k, loudHere);
                r.movement (moved, c); r.advance (dt * framesPerSecond * (r.frame < r.take->frameFrom ? onset : 1.0));
                if (w > 0.0) { for (int b = 0; b < bands; ++b) sum[b] += w * moved[b]; sumCents += w * c; weights += w; }
                part[j][k] = std::sqrt (w);
            }
            if (open) sumCents *= 0.25;
            const double lively = set[human] * (open ? 0.55 : 1.0);
            for (double& s : sum) { s /= weights; if (s > -6.0) s *= mix (1.0, lively, own); s = std::max (s, -60.0); }
            sumCents /= weights;
            if (q.accented && q.attackPart > 0.0) { q.attack.movement (moved, c); q.attack.advance (dt * framesPerSecond); q.attackPart = 1.0 - ease ((q.age - 0.12) / 0.20); }
            const double g = q.gain * q.gain * (3.0 - 2.0 * q.gain);
            for (size_t b = 0; b < (size_t) bands; ++b) bandGain[b] += g * toGain (sum[b] + q.ring[b]);
            strokeCents += g * sumCents; strokesSum += g;
            for (int k = 0; k < layers; ++k) part[j][k] *= g * q.noise;
            part[j][layers] = g * q.noise;
        }
        if (! stroke[0].on && ! stroke[1].on) { active = false; note = -1; loudness = 0.0; for (auto& j : noiseNow) j.fill (0.0); accentNow.fill (0.0); return; }
        if (strokesSum > 1.0e-9) strokeCents /= std::max (strokesSum, 0.25);
        pitch = at;
        const double turned = articulation == tremolo && bowing ? strokeBend * std::exp (-tremoloAt / 0.024) + strokeOff : 0.0;
        const double sounds = pitch + (cents + off + drift + turned + strokeCents * 0.55 * set[human]) * 0.01 + bendBy;
        hzTo = noteHz (sounds) * std::exp2 (set[tuning] / 1200.0); hzFrom = hz > 0.0 ? hz : hzTo;

        // ---- how loud: the accent, the swell into the note, the dip where the bow turns, the tremolo's own strokes
        strokeAge += dt; burst *= std::exp (-dt / burstTime); accent *= std::exp (-dt / 0.17);
        const bool deep = bank.kind == contrabass;
        double db = gainBy + accent + noteGain + clamp ((pitch - bank.lowest - 21.0) * (deep ? 0.22 : 0.14), 0.0, deep ? 7.0 : 5.0)
                  + (bowing && articulation != tremolo ? 2.7 * set[phrasing] * (1.0 - 1.7 * ease (strokeAge / 0.50)) : 0.0), noiseBy = 0.0;
        if (dipAge < 9.0) { dipAge += dt; const double x = (dipAge - dipWidth * 0.7) / dipWidth; db += dipDepth * std::exp (-x * x * 1.6); if (dipAge > dipWidth * 4.0) dipAge = 9.0; }
        if (sliding > 0.0) { db -= 2.5 * std::sin (acoustics::pi * glide); if (glide >= 1.0) sliding = 0.0; }
        anew = 0.0;
        if (articulation == tremolo && bowing)
        {
            tremoloAt += dt;
            // at each turn of the bow the string is pulled the other way, and its corner sets out again when it will, not where it was:
            // so no stroke goes on where the last one ended, and a trembling section is a rustle and not a chord with its loudness shaken
            if (tremoloAt >= tremoloLength)
            {
                side = -side; anew = chance->unit(); tremoloAt -= tremoloLength; tremoloLength = (1.0 / set[tremoloSpeed]) * clamp (1.0 + chance->normal() * 0.13, 0.6, 1.5); tremoloWeight = toGain (chance->normal() * 1.5);
                strokeBend = chance->normal() * 24.0 * set[human]; strokeOff = chance->normal() * 5.0 * set[human]; for (double& s : shadeTo) s = chance->normal() * 3.2 * set[human];
            }
            const double x = tremoloAt / tremoloLength, e = ease (x / 0.30) * mix (1.0, 0.45, ease ((x - 0.35) / 0.65));
            for (size_t b = 0; b < (size_t) bands; ++b) { shade[b] += (shadeTo[b] - shade[b]) * (1.0 - std::exp (-dt / 0.008)); bandGain[b] *= toGain (shade[b]); }
            tremoloNow += ((0.10 + 0.90 * e) * tremoloWeight - tremoloNow) * (1.0 - std::exp (-dt / 0.003));
            db += 20.0 * std::log10 (std::max (0.05, tremoloNow)) + 1.5; noiseBy = 4.0 * (1.0 - e) + 4.0;
        }

        // ---- the harmonics at the bridge, for this pitch and this loudness, with the bow where it is
        const int count = std::min (harmonics, (int) (std::min (17500.0, shared->rate * 0.46) / hzTo));
        const double where = clamp (pitch + bendBy - bank.lowest, 0.0, bank.notes - 1.001); const int below = (int) where; const double above = where - below;
        const double l = clamp (u, -0.6, 2.3); const int layer = l < 1.0 ? 0 : 1; double louder = l - layer; if (louder < 0.0) louder *= 0.8; if (louder > 1.0) louder = 1.0 + (louder - 1.0) * 0.8;
        const auto* a0 = bank.spectra + (((size_t) index * (size_t) bank.notes + (size_t) below) * layers + (size_t) layer) * harmonics; const auto* a1 = a0 + harmonics; const auto* b0 = a0 + layers * harmonics; const auto* b1 = a1 + layers * harmonics;
        double place = set[bowPlace];
        if (articulation == flautando) place = std::min (place, -0.75);
        if (articulation == ponticello) place = std::max (place, 0.85);
        if (articulation == harmonicNotes) place = -0.2;
        const double weightOnBow = set[bowWeight], node = place < 0.0 ? 0.19 : 0.10; double howl = 0.0;
        if (set[wolfNote] > 0.0)
        {
            const double near = (pitch - bank.trait().wolf) / 0.8; wolf += dt * (6.2 + 0.8 * std::sin (age)); wolf -= std::floor (wolf);
            howl = std::exp (-near * near) * (index <= 1 ? 1.0 : 0.35) * set[wolfNote] * 5.5 * (std::sin (2.0 * acoustics::pi * wolf) - 0.5);
        }
        double power = 0.0;
        for (int k = 1; k <= count; ++k)
        {
            const double s0 = a0[k - 1] * (1.0 - above) + b0[k - 1] * above, s1 = a1[k - 1] * (1.0 - above) + b1[k - 1] * above, octave = shared->octaves[k], f = k * hzTo;
            double d = (s0 + (s1 - s0) * louder) * 0.01 + db;
            if (place > 0.0) d += place * (-9.0 * std::exp (-(k - 1) * 0.45) + 11.0 * clamp ((std::log2 (f) - 9.3) / 2.2, 0.0, 1.0) - 2.0);
            else if (place < 0.0) { const double c = std::abs (std::sin (acoustics::pi * k * node)); d -= place * (-2.1 * octave * (f > 900.0 ? 1.35 : 1.0) + 5.0 * std::log10 (c * c * 0.9 + 0.1) + 1.0); }
            if (weightOnBow != 0.0) d += weightOnBow * (1.55 * octave - 2.2);
            if (articulation == harmonicNotes) d += k == 1 ? 1.0 : -4.2 * std::min (k - 1, 7);
            if (k == 1) d += howl; else if (k == 2) d += howl * 0.4;
            const int b = shared->bandOf[k]; const double w = shared->bandPart[k];
            double a = toGain (d) * (b + 1 < bands ? bandGain[(size_t) b] * (1.0 - w) + bandGain[(size_t) b + 1] * w : bandGain[(size_t) b]);
            if (f > 15000.0) a *= clamp ((17500.0 - f) / 2500.0, 0.0, 1.0);
            amplitude[(size_t) k] = a * side; power += a * a;
        }
        loudness = std::sqrt (power);
        const size_t next = (size_t) (tableNow ^ 1); tableSize[next] = Period::sizeFor (count); shared->period.make (amplitude.data(), count, tableSize[next], table[next].data());
        if (! hasPeriod) { table[(size_t) tableNow].fill (0.0); tableSize[(size_t) tableNow] = tableSize[next]; hasPeriod = true; }

        // ---- the bow's noise, between the recorded layers
        const double n = clamp (u, -0.5, 2.3); const int n0 = n < 1.0 ? 0 : 1;
        const double noiseDb = noiseLevel[n0] + (noiseLevel[n0 + 1] - noiseLevel[n0]) * (n - n0) + db * 0.7 + noiseBy + burst + 20.0 * std::log10 (std::max (0.001, set[bowNoise]))
                             + (place > 0.0 ? 7.0 * place : -place * 1.5) + weightOnBow * 1.5 + (articulation == harmonicNotes ? 5.0 : 0.0) + (sliding > 0.0 ? 1.5 : 0.0);
        for (size_t j = 0; j < 2; ++j)
        {
            const Stroke& q = stroke[j]; const double w = q.on && q.accented ? q.attackPart : 0.0;
            for (size_t k = 0; k < (size_t) layers; ++k) noiseTo[j][k] = q.on ? part[j][k] * toGain (noiseDb - noiseLevel[k]) * std::sqrt (1.0 - w) : 0.0;
            accentTo[j] = w > 0.0 ? part[j][layers] * std::sqrt (w) * toGain (noiseDb - noiseLevel[std::clamp (q.attack.take->layer, 0, layers - 1)]) : 0.0;
            if (! q.on) { noiseNow[j].fill (0.0); accentNow[j] = 0.0; }
        }
        inHop = true;
    }

    inline void String::write (int at, int n, double* bridge, double* noise) noexcept
    {
        if (! inHop) return;
        const int hop = shared->hop; const double step = 1.0 / hop, perSample = 1.0 / shared->rate;
        const double* t0 = table[(size_t) tableNow].data(); const double* t1 = table[(size_t) (tableNow ^ 1)].data(); const int n0 = tableSize[(size_t) tableNow], n1 = tableSize[(size_t) (tableNow ^ 1)];
        double turns[512];
        for (int i = 0; i < n; ++i)
        {
            const double a = (at + i + 1) * step, on = (hzFrom + (hzTo - hzFrom) * a) * perSample;
            phase += on; if (phase >= 1.0) phase -= 1.0;
            double there = phase + anew; if (there >= 1.0) there -= 1.0;
            bridge[i] += Period::at (t0, phase * n0) * (1.0 - a) + Period::at (t1, there * n1) * a; turns[i] = on;
        }
        for (size_t j = 0; j < 2; ++j)
        {
            Stroke& q = stroke[j]; if (! q.on) continue;
            auto add = [&] (Reader& r, double g0, double g1)
            {
                if (g0 < 1.0e-7 && g1 < 1.0e-7) { double all = 0.0; for (int i = 0; i < n; ++i) all += turns[i]; r.skip (all); return; }
                for (int i = 0; i < n; ++i) noise[i] += r.noise (turns[i]) * (g0 + (g1 - g0) * (at + i + 1) * step);
            };
            for (size_t k = 0; k < (size_t) layers; ++k) add (q.layer[k], noiseNow[j][k], noiseTo[j][k]);
            if (q.accented && (accentTo[j] > 1.0e-7 || accentNow[j] > 1.0e-7)) add (q.attack, accentNow[j], accentTo[j]);
        }
    }

    inline void String::endHop() noexcept
    {
        if (! inHop) return;
        inHop = false; noiseNow = noiseTo; accentNow = accentTo; hz = hzTo; tableNow ^= 1; phase += anew; if (phase >= 1.0) phase -= 1.0; anew = 0.0;
        if (offAfterSeconds >= 0.0 && bowing && sinceNote > offAfterSeconds) { release (shortRing); offAfterSeconds = -1.0; }
    }

    inline void String::cutHop (int at) noexcept
    {
        if (! inHop) return;
        const double a = (double) at / shared->hop; const size_t was = (size_t) tableNow, next = was ^ 1;
        // the period as it sounds here, part of the one and part of the other, is where the next hop starts from
        auto& t0 = table[was]; auto& t1 = table[next]; const int size = tableSize[next]; const double scale = (double) tableSize[was] / size;
        if (tableSize[was] == size && anew == 0.0) for (int i = 0; i < size + 3; ++i) t1[(size_t) i] = t0[(size_t) i] * (1.0 - a) + t1[(size_t) i] * a;
        else
        {
            // (the bow turns in this hop: the next starts from where the string starts again, so what it was is taken there)
            for (int i = 0; i < size; ++i) { double there = i - anew * size; if (there < 0.0) there += size; t1[(size_t) i + 1] = Period::at (t0.data(), there * scale) * (1.0 - a) + t1[(size_t) i + 1] * a; }
            t1[0] = t1[(size_t) size]; t1[(size_t) size + 1] = t1[1]; t1[(size_t) size + 2] = t1[2];
        }
        for (size_t j = 0; j < 2; ++j) { for (size_t k = 0; k < (size_t) layers; ++k) noiseTo[j][k] = mix (noiseNow[j][k], noiseTo[j][k], a); accentTo[j] = mix (accentNow[j], accentTo[j], a); }
        hzTo = mix (hzFrom, hzTo, a);
        endHop();
    }

    //==============================================================================
    /** A short note as it was recorded. */
    struct Recorded
    {
        const Short* s = nullptr; int note = -1; bool on = false, held = false;
        double at = 0.0, rate = 1.0, gain = 1.0, rise = 0.0, riseBy = 0.01, letGo = 0.0, low = 0.0, lowBy = 1.0, age = 0.0, semitones = 0.0;

        double read (int i) const noexcept
        {
            if (i < 0 || i >= s->length) return 0.0;
            const auto* b = s->x + i * 3; return (double) ((std::int32_t) ((std::uint32_t) b[0] << 8 | (std::uint32_t) b[1] << 16 | (std::uint32_t) b[2] << 24) >> 8);
        }
        void write (double* out, int n, double sampleRate) noexcept
        {
            double g = gain * s->scale / 8388000.0;
            for (int i = 0; i < n; ++i)
            {
                const int k = (int) at; if (k >= s->length) { on = false; break; }
                const double f = at - k, before = read (k - 1), y0 = read (k), y1 = read (k + 1), y2 = read (k + 2);
                const double c1 = 0.5 * (y1 - before), c2 = before - 2.5 * y0 + 2.0 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - before) + 1.5 * (y0 - y1);
                if (rise < 1.0) rise = std::min (1.0, rise + riseBy);
                if (letGo > 0.0) { gain *= letGo; g *= letGo; if (gain < 1.0e-5) { on = false; break; } }
                low += lowBy * ((((c3 * f + c2) * f + c1) * f + y0) * g * rise - low); out[i] += low; at += rate;
            }
            age += n / sampleRate;
        }
    };

    /** A string that rings by itself: an open one that answers the others, or one struck with the wood. */
    class FreeString
    {
    public:
        void prepare (double sampleRate) { rate = sampleRate; line.assign ((size_t) (sampleRate / 20.0) + 8, 0.0); rest(); }
        void rest() noexcept { if (used) std::fill (line.begin(), line.end(), 0.0); used = false; write = 0; low = 0.0; kept = keep; }
        void tune (double hz, double seconds, double bright) noexcept
        {
            damp = 1.0 - std::pow (1.0 - bright, 48000.0 / rate); length = rate / hz - (1.0 - damp) / damp; keep = std::pow (10.0, -3.0 / (hz * seconds)); turn = 0.002 * 48000.0 / rate; kept = keep;
        }
        void touched() noexcept { kept *= 1.0 - 0.0005 * 48000.0 / rate; }
        double tick (double x) noexcept
        {
            const int n = (int) line.size(); double r = write - length; if (r < 0.0) r += n; const int i = (int) r; const double f = r - i;
            auto at = [&] (int k) { if (k >= n) k -= n; else if (k < 0) k += n; return line[(size_t) k]; };
            const double v = -f * (f - 1.0) * (f - 2.0) / 6.0 * at (i - 1) + (f + 1.0) * (f - 1.0) * (f - 2.0) / 2.0 * at (i) - (f + 1.0) * f * (f - 2.0) / 2.0 * at (i + 1) + (f + 1.0) * f * (f - 1.0) / 6.0 * at (i + 2);
            low += damp * (v - low); kept += (keep - kept) * turn; const double o = low * kept + x; line[(size_t) write] = o; if (++write == n) write = 0; used = true; return o;
        }
        double swing() const noexcept { return std::abs (low); }
    private:
        std::vector<double> line; int write = 0; bool used = true;
        double rate = 48000.0, length = 100.0, kept = 0.0, keep = 0.0, damp = 0.4, low = 0.0, turn = 0.002;
    };

    /** A second-order filter. */
    struct Second
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        void rest() noexcept { x1 = x2 = y1 = y2 = 0.0; }
        double tick (double x) noexcept { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
        void bell (double rate, double hz, double q, double db) noexcept
        {
            const double a = std::pow (10.0, db / 40.0), w = 2.0 * acoustics::pi * hz / rate, s = std::sin (w) / (2.0 * q), n = 1.0 / (1.0 + s / a);
            b0 = (1.0 + s * a) * n; b1 = -2.0 * std::cos (w) * n; b2 = (1.0 - s * a) * n; a1 = b1; a2 = (1.0 - s / a) * n;
        }
        void shelf (double rate, double hz, double db, bool high) noexcept
        {
            const double a = std::pow (10.0, db / 40.0), w = 2.0 * acoustics::pi * hz / rate, c = (high ? 1.0 : -1.0) * std::cos (w), q = 2.0 * std::sqrt (a) * std::sin (w) * 0.5 * std::sqrt (2.0), s = high ? 1.0 : -1.0;
            const double n = 1.0 / ((a + 1.0) - (a - 1.0) * c + q);
            b0 = a * ((a + 1.0) + (a - 1.0) * c + q) * n; b1 = -2.0 * s * a * ((a - 1.0) + (a + 1.0) * c) * n; b2 = a * ((a + 1.0) + (a - 1.0) * c - q) * n;
            a1 = 2.0 * s * ((a - 1.0) - (a + 1.0) * c) * n; a2 = ((a + 1.0) - (a - 1.0) * c - q) * n;
        }
    };
}

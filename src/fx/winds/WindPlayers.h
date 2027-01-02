#pragma once

#include "WindDsp.h"

/*  Who plays the wind instruments: one player with one breath, and up to twelve of them. A player has one note at a time; a chord
    is a player for each of its notes. */

namespace tonkori::winds
{
    class Player
    {
    public:
        Column column;
        std::array<Recorded, 8> recorded;
        double loud = 1.0;

        void prepare (Shared& s, int which, bool leads, bool onTime)
        {
            shared = &s; seed = 0x9E3779B97F4A7C15ull * (std::uint64_t) (which + 1) + 54321ull; column.belongTo (s, chance);
            // each works out their next hop, and each side of each instrument its next block, at a moment of their own (chelys/ChelysPlayers.h says why)
            auto moment = [&] (double from) { const double x = which * 0.6180339887498949 + from; return (int) ((x - std::floor (x)) * s.hop); };
            first = leads; exact = onTime; turn = moment (0.0); sides.prepare (Voices::blockFor (s.rate), 2, Voices::length (s.rate)); sides.startAt (moment (0.45) % Voices::blockFor (s.rate));
            for (auto* v : { &tone, &noise }) v->assign ((size_t) s.hop, 0.0);
            for (auto& v : out) v.assign ((size_t) s.hop, 0.0);
            rest();
        }
        void rest() noexcept
        {
            chance.s = seed; for (int i = 0; i < 9; ++i) chance.unit();
            column.rest(); for (auto& r : recorded) r = {};
            sides.clear(); waitingCount = heldCount = 0; clock = 0; reached = until = shared->hop; loud = heldLoud = 1.0; lastOff = -(std::int64_t) (9.0 * shared->rate); phrase = 0.0;
            lastShort = -1; recent.fill (-1); recentAt = 0;
        }
        void voices (const Voices::One& o, bool smoothly) noexcept { sides.set ({ &o.left, &o.right }, smoothly); }
        bool sounding() const noexcept { if (waitingCount > 0 || column.active) return true; for (auto& r : recorded) if (r.on) return true; return false; }
        bool busy() const noexcept { return heldCount > 0 || waitingCount > 0; }
        void sleep (int samples) noexcept { clock += samples; }
        void wake() noexcept { phrase = 9.0; loud = loudNow(); }
        bool changing() const noexcept { return sides.changing(); }
        void restFilters() noexcept { sides.clear(); }

        /** A note that is played a little later: each of several players comes in when they do. */
        void later (double seconds, int key, double velocity, bool on, int art) noexcept
        {
            double when = (double) here() + seconds * shared->rate;
            // (let go of no sooner than it was begun: a very short note would hang)
            if (! on) for (int i = 0; i < waitingCount; ++i) if (waiting[(size_t) i].on && waiting[(size_t) i].key == key) when = std::max (when, waiting[(size_t) i].when + 0.02 * shared->rate);
            for (int i = 0; i < waitingCount; ++i) when = std::max (when, waiting[(size_t) i].when);         // (nobody plays what comes later sooner)
            if (waitingCount < (int) waiting.size()) waiting[(size_t) waitingCount++] = { when, on, key, art, velocity };
        }
        void noteOn (int key, double velocity, int art) noexcept;
        void noteOff (int key) noexcept;
        void bendNote (int key, double semitones) noexcept { if (column.active && column.note == key) column.bendBy = semitones + (*shared)[bend] * (*shared)[bendRange]; }
        void bendAll() noexcept { column.bendBy = (*shared)[bend] * (*shared)[bendRange]; }
        /** Whatever was played is forgotten: this player is asked for another note. */
        void forget() noexcept { waitingCount = heldCount = 0; }
        void stop() noexcept
        {
            forget(); if (column.active) column.release (0.5);
            for (auto& r : recorded) if (r.on) r.letGo = std::exp (-1.0 / (0.03 * shared->rate));
        }
        void pedalUp() noexcept { if (column.active && column.blowing && ! isHeld (column.note)) { column.release ((*shared)[releasing]); lastOff = clock; } }

        void begin() noexcept
        {
            beginHop(); reached = 0; until = shared->hop;
            if (first) return;
            const int hop = shared->hop, left = (int) (((turn - here()) % hop + hop) % hop);         // (back to this player's own moment, by a hop or two that are shorter)
            if (left != 0) until = left < hop / 4 ? (left + hop) / 2 : left;
        }
        /** Ends the hop where it stands, so that what comes next begins at this sample. */
        void cut() noexcept
        {
            if (reached == shared->hop) return;
            column.cutHop (reached); clock -= shared->hop - reached; reached = until = shared->hop;
        }
        void write (int n) noexcept
        {
            std::fill (tone.begin(), tone.begin() + n, 0.0); std::fill (noise.begin(), noise.begin() + n, 0.0);
            for (int done = 0; done < n;)
            {
                if (! first && exact && reached < shared->hop && reached >= shared->hop / 4 && due() <= here()) cut();
                if (reached == shared->hop) begin();
                int m = std::min (n - done, until - reached);
                if (! first && exact) if (const int next = (int) std::max<std::int64_t> (std::min<std::int64_t> (due() - here(), m), shared->hop / 4 - reached); next < m) m = std::max (1, next);
                column.write (reached, m, tone.data() + done, noise.data() + done);
                for (auto& r : recorded) if (r.on) r.write (noise.data() + done, m, shared->rate);
                reached += m; done += m;
                if (reached == shared->hop) column.endHop(); else if (reached == until) cut();
            }
            for (auto& o : out) std::fill (o.begin(), o.begin() + n, 0.0);
            for (int i = 0; i < n; ++i) tone[(size_t) i] += noise[(size_t) i];
            double* two[2] { out[0].data(), out[1].data() }; sides.run (tone.data(), two, n);
        }

        std::array<std::vector<double>, 2> out; std::array<double, 2> gain {}, gainTo {};       // to the left and the right

    private:
        struct Waiting { double when = 0.0; bool on = false; int key = 0, art = 0; double velocity = 0.0; };

        Shared* shared = nullptr; Chance chance; std::uint64_t seed = 1; Filter sides; std::vector<double> tone, noise;
        std::array<Waiting, 128> waiting; int waitingCount = 0;
        std::array<int, 32> held {}; std::array<double, 32> heldHard {}; int heldCount = 0;
        std::int64_t clock = 0, lastOff = 0;                                // in samples; it stands at the end of the hop
        int reached = 128, until = 128, turn = 0; bool first = true, exact = true;        // where in the hop, where it is to end, and when in the ensemble's time this player's hops begin
        double heldLoud = 1.0, phrase = 0.0; int lastShort = -1; std::array<int, 6> recent {}; int recentAt = 0;

        std::int64_t here() const noexcept { return clock - (shared->hop - reached); }
        std::int64_t due() const noexcept { double when = 9.0e15; for (int i = 0; i < waitingCount; ++i) when = std::min (when, waiting[(size_t) i].when); return (std::int64_t) std::ceil (when); }
        bool isHeld (int key) const noexcept { for (int i = 0; i < heldCount; ++i) if (held[(size_t) i] == key) return true; return false; }
        /** Where the dynamics are, and the phrase over them: a note swells a little as it begins and eases as it goes on. */
        double loudNow() const noexcept
        {
            const double aimed = (*shared)[touch] > 0.5 ? heldLoud : -0.3 + 2.5 * (*shared)[dynamics], shape = (*shared)[phrasing];
            return clamp (aimed + shape * (0.24 * ease (phrase / 0.70) - 0.20 * ease ((phrase - 1.0) / 2.5) - 0.06), -0.5, 2.3);
        }
        double loudnessOf (double velocity) const noexcept { return clamp (-0.25 + 2.45 * std::pow (velocity, (*shared)[velocityCurve]), -0.3, 2.2); }
        void playRecorded (double at, double velocity, int key) noexcept;
        void beginHop() noexcept;
    };

    /** The staccato nearest in fingering and in loudness, and seldom the same one twice. */
    inline void Player::playRecorded (double at, double velocity, int key) noexcept
    {
        const auto& bank = *shared->bank; const auto& set = *shared; const double finger = at + shared->what->shift + set[size] * 5.0, want = loudnessOf (velocity); int id = -1; double far = 1.0e9;
        for (int i = 0; i < (int) bank.shorts.size(); ++i)
        {
            const auto& s = bank.shorts[(size_t) i];
            const double d = std::abs (s.note - finger) + std::abs (std::min (s.layer, 2) - clamp (want, 0.0, 2.0)) * 3.2 + (s.layer == 3 ? 1.0 : 0.0) + chance.unit() * 1.35 + (i == lastShort ? 6.0 : 0.0) + (std::find (recent.begin(), recent.end(), i) != recent.end() ? 1.0 : 0.0);
            if (d < far) { far = d; id = i; }
        }
        if (id < 0) return;
        const auto& s = bank.shorts[(size_t) id]; lastShort = id; recent[(size_t) recentAt] = id; recentAt = (recentAt + 1) % (int) recent.size();
        size_t free = 0; double oldest = -1.0;
        for (size_t i = 0; i < recorded.size(); ++i) { if (! recorded[i].on) { free = i; break; } if (recorded[i].age > oldest) { oldest = recorded[i].age; free = i; } }
        // (one breath: a short note ends the one before it)
        for (auto& r : recorded) if (r.on) r.letGo = std::exp (-1.0 / (0.012 * shared->rate));
        auto& r = recorded[free]; r = {}; r.on = r.held = true; r.s = &s; r.note = key; r.semitones = at - s.note;
        r.rate = 44100.0 / shared->rate * std::exp2 (((at + set[bend] * set[bendRange] - s.note) * 100.0 - s.cents + chance.normal() * 3.0 * set[intonation] + set[tuning]) / 1200.0);
        r.at = s.before * set[tightness]; r.riseBy = 1.0 / ((set[tightness] > 0.05 ? 0.004 : 0.0012) * shared->rate);
        const double f = shared->fingering (at), is = std::min (2, s.layer) + (s.layer == 3 ? 0.25 : 0.0);
        r.gain = toGain (shared->power (f, clamp (want, -0.3, 2.3)) - shared->power (f, is) + shared->evened (f) + chance.normal() * 0.5 * set[human]);
        r.lowBy = clamp (1.0 - std::exp (-2.0 * acoustics::pi * mix (2500.0, 21000.0, clamp ((want - is) * 0.5 + 1.0, 0.0, 1.0)) / shared->rate), 0.0, 1.0);
    }

    inline void Player::noteOn (int key, double velocity, int art) noexcept
    {
        const auto& set = *shared; const auto& what = *shared->what; const double at = key + set[transpose];
        if (at < what.lowest - 2 || at > what.highest + 5) return;
        const bool byTouch = set[touch] > 0.5; const double struck = loudnessOf (velocity), push = byTouch ? 0.0 : clamp ((velocity - 0.55) * 6.0, -2.0, 3.0);
        if (art == staccato && ! shared->bank->shorts.empty() && at + what.shift <= shared->bank->shortsTop + 5) { if (column.active && column.blowing) column.release (0.3); playRecorded (at, byTouch ? velocity : clamp (set[dynamics] * 0.75 + velocity * 0.25, 0.0, 1.0), key); return; }

        const double sinceOff = (double) (clock - lastOff) / shared->rate;
        const bool over = heldCount > 0 && column.active && column.blowing, close = ! over && column.active && ! column.blowing && sinceOff < 0.05;       // (the last key is still down, or was a moment ago)
        if (heldCount < (int) held.size()) { held[(size_t) heldCount] = key; heldHard[(size_t) heldCount] = velocity; ++heldCount; }
        if (byTouch) heldLoud = struck;
        const double speed = mix (0.9, 2.2, clamp (velocity, 0.0, 1.0)) * std::exp2 (set[attackSpeed] * 1.6);
        for (auto& r : recorded) if (r.on) r.letGo = std::exp (-1.0 / (0.015 * shared->rate));

        if ((over || close) && isSlurred (art))
        {
            const double apart = std::abs (at - column.target); double seconds, shape = 0.0, width, dip;
            const bool slide = art == glissando || (set[slides] > 0.01 && velocity < 0.36 * (set[slides] * 1.4 + 0.3));
            if (slide) { seconds = art == glissando ? clamp (apart * 0.050 * std::exp2 (-set[slurSpeed]), 0.05, 0.9) : mix (0.06, 0.22, set[slides]) * (1.0 + apart * 0.03); shape = 0.4; width = 0.02; dip = -0.8; }
            else
            {
                // the fingers: ten to twenty milliseconds, longer and with more of a gap the further the note is, and on the way up
                seconds = clamp ((0.0095 + 0.0006 * std::min (apart, 14.0)) * std::exp (chance.normal() * 0.30) * (at > column.target ? 1.15 : 0.95) * std::exp2 (-set[slurSpeed]), 0.004, 0.08);
                width = clamp (0.0085 + 0.0005 * std::min (apart, 14.0), 0.006, 0.02); dip = -1.3 - 0.16 * std::min (apart, 14.0) - chance.unit() * 1.2 + what.slurDip;
                // (a brass player's lips, a trombone's slide: slower, and the sound all but goes)
                seconds = std::min (0.09, seconds * what.slurTime); width *= std::sqrt (what.slurTime);
            }
            if (close) column.breatheOn();
            column.articulation = art; column.slur (key, at, seconds, shape, width, dip); column.accentBy = push * 0.6;
            if (close) column.tongueAgain (struck, speed, 0.35);
            phrase *= 0.6; return;
        }

        const bool again = over || close; const double hard = art == accent ? std::max (1.1, struck) : struck;
        column.begin (key, at, byTouch || art == accent ? hard : loudNow(), again ? Column::From::tongued : Column::From::silence, art == accent ? 3.2 : (art == portato ? speed * 0.7 : speed), art);
        column.gainBy = art == accent ? -1.0 : 0.0; column.accentBy = push + (art == accent ? 4.0 : 0.0);
        if (art == staccato) column.offAfterSeconds = mix (0.10, 0.06, velocity);
        if (art == rip) column.ripUp();
        phrase = 0.0; if (byTouch) loud = struck; else if (! again) loud = loudNow();
    }

    inline void Player::noteOff (int key) noexcept
    {
        bool was = false; for (int i = heldCount; --i >= 0;)
            if (held[(size_t) i] == key) { was = true; for (int k = i; k + 1 < heldCount; ++k) { held[(size_t) k] = held[(size_t) k + 1]; heldHard[(size_t) k] = heldHard[(size_t) k + 1]; } --heldCount; break; }
        for (auto& r : recorded) if (r.on && r.note == key) r.held = false;
        if (! was || (*shared)[sustain] > 0.5 || ! column.active || ! column.blowing || column.note != key) return;
        if (heldCount > 0)
        {
            // a key let go with another still down: back to that one, in the same breath
            const int back = held[(size_t) heldCount - 1]; const double hard = heldHard[(size_t) heldCount - 1]; const int art = column.articulation; held[(size_t) heldCount - 1] = -1;
            noteOn (back, std::max (0.45, hard), art); for (int i = 0; i < heldCount;) if (held[(size_t) i] < 0) { for (int k = i; k + 1 < heldCount; ++k) { held[(size_t) k] = held[(size_t) k + 1]; heldHard[(size_t) k] = heldHard[(size_t) k + 1]; } --heldCount; } else ++i;
            return;
        }
        lastOff = clock;
        if (column.articulation == fall) { column.letFall (3.5 + 2.5 * chance.unit() + 2.0 * clamp (loud - 1.0, 0.0, 1.0), 0.34 * (*shared)[releasing] + 0.06 * chance.unit()); return; }
        column.release ((*shared)[releasing] * (column.articulation == portato ? 0.8 : 1.0));
    }

    inline void Player::beginHop() noexcept
    {
        const double dt = shared->hop / shared->rate, upTo = (double) (first ? clock + shared->hop : clock); clock += shared->hop;
        for (int i = 0; i < waitingCount;)
        {
            if (waiting[(size_t) i].when > upTo) { ++i; continue; }
            const auto w = waiting[(size_t) i]; for (int k = i; k + 1 < waitingCount; ++k) waiting[(size_t) k] = waiting[(size_t) k + 1];
            --waitingCount; if (w.on) noteOn (w.key, w.velocity, w.art); else noteOff (w.key);
        }
        phrase += dt; loud += (loudNow() - loud) * (1.0 - std::exp (-dt / 0.012));
        column.beginHop (loud);
    }

    //==============================================================================
    /** The players together: in one line, or a note each. */
    class Ensemble
    {
    public:
        static int hopFor (double rate) noexcept { return Voices::blockFor (rate); }

        /** `seat` and `among`: when they are some of an orchestra (chelys/ChelysPlayers.h says what that changes). */
        void prepare (double rate, int seat = 0, int most = mostPlayers, bool amongOthers = false)
        {
            shared.rate = rate; firstSeat = seat; among = amongOthers; shared.hop = among ? std::min (512, 2 * hopFor (rate)) : hopFor (rate);
            people.clear(); for (int i = 0; i < std::min (most, mostPlayers); ++i) { people.push_back (std::make_unique<Player>()); people.back()->prepare (shared, i + seat, i == 0 && ! among, ! among); }
            smoothing = 0.002 * 48000.0 / rate;
        }
        /** The instrument in their hands from here on, everything at rest. Both are kept by the caller for as long as they are used. */
        void take (const Bank& bank, const Instrument& what, const Voices& v) noexcept
        {
            shared.bank = &bank; shared.what = &what; muteStands();
            for (int i = 0; i < (int) people.size(); ++i) people[(size_t) i]->voices (v.of[(size_t) ((i + firstSeat) % mostPlayers)], false);
            outGain = toGain (-bank.level[2] - 12.0 + what.level); rest();
        }
        void become (const Voices& v) noexcept { for (size_t i = 0; i < people.size(); ++i) people[i]->voices (v.of[(i + (size_t) firstSeat) % (size_t) mostPlayers], awake && playing[i] != nullptr); }
        bool changing() const noexcept { for (auto* m : playing) if (m != nullptr && m->changing()) return true; return false; }
        bool ready() const noexcept { return shared.bank != nullptr; }

        void rest() noexcept
        {
            for (auto& m : people) m->rest();
            for (auto& ch : tones) for (auto& f : ch) f.rest();
            chance.s = 0x9E3779B97F4A7C15ull ^ 0x13579Bull; at = shared.hop; awake = sameMoment = false; quiet = 0; peak = 0.0; keys.fill (-1); since.fill (0); counted = 0;
            expressed = shared[expression] * shared[expression]; toneNow = 99.0; playing.fill (nullptr); seats (true);
        }

        void set (Setting s, double v) noexcept
        {
            auto& h = shared.set[(size_t) s]; const double was = h; if (v == was) return;
            h = v;
            if (s == players || s == chords) { stop(); seats (false); }
            else if (s == mute) muteStands();
            else if (s == bend || s == bendRange) for (auto& m : people) m->bendAll();
            else if (s == sustain && v < 0.5 && was > 0.5) { cut(); for (auto& m : people) m->pedalUp(); }
        }
        double get (Setting s) const noexcept { return shared[s]; }

        void note (int key, double velocity, bool on, int art) noexcept
        {
            if (! ready()) return;
            const bool each = shared[chords] > 0.5; const int n = count();
            if (! awake)
            {
                if (! on) { for (auto& m : people) m->noteOff (key); for (int& k : keys) if (k == key) k = -1; return; }
                awake = true; for (auto& m : people) m->wake();
            }
            if (! among) cut (! each && n == 1); const double loose = shared[looseness]; ++counted;
            // what comes at one moment, a chord or a change from one to the next, is one breath of each player's
            if (! sameMoment) for (size_t i = 0; i < waits.size(); ++i) waits[i] = i == 0 && ! among ? 0.0 : std::abs (chance.normal()) * 0.014 * loose * 1.5 + chance.unit() * 0.008 * loose;
            sameMoment = true;
            if (! each)
            {
                for (int i = 0; i < n; ++i)
                {
                    auto& m = *people[(size_t) i]; const double hard = n == 1 ? velocity : clamp (velocity + chance.normal() * 0.035 * loose, 0.02, 1.0);
                    if (n > 1 || among) m.later (waits[(size_t) i], key, hard, on, art); else if (on) m.noteOn (key, hard, art); else m.noteOff (key);
                }
            }
            else if (on)
            {
                // a player for each note, or as many as are asked for: whoever is free, then whoever let go longest ago, then whoever has held longest
                for (int k = 0; k < n; ++k)
                {
                    int best = 0; double least = 1.0e18;
                    for (int i = 0; i < (int) people.size(); ++i)
                    {
                        const auto& m = *people[(size_t) i]; const double cost = (keys[(size_t) i] >= 0 ? 2.0e15 : (m.sounding() ? 1.0e15 : 0.0)) + (double) since[(size_t) i] * (m.sounding() || keys[(size_t) i] >= 0 ? 1.0 : 1.0e-6) + i * 1.0e-9;
                        if (cost < least) { least = cost; best = i; }
                    }
                    auto& m = *people[(size_t) best]; if (keys[(size_t) best] >= 0) m.forget();
                    keys[(size_t) best] = key; since[(size_t) best] = counted; m.gainTo = seat (best, mostPlayers, n); if (! m.sounding()) m.gain = m.gainTo;
                    m.later (k == 0 && n == 1 ? 0.0 : waits[(size_t) best] * (n == 1 ? 0.5 : 1.0), key, n == 1 ? velocity : clamp (velocity + chance.normal() * 0.035 * loose, 0.02, 1.0), true, art);
                }
            }
            else for (int i = 0; i < (int) people.size(); ++i) if (keys[(size_t) i] == key) { keys[(size_t) i] = -1; since[(size_t) i] = counted; people[(size_t) i]->later (waits[(size_t) i] * 0.5, key, 0.0, false, art); }
            quiet = 0;
        }
        void bendNote (int key, double semitones) noexcept { cut (false); for (auto& m : people) m->bendNote (key, semitones); }
        void stop() noexcept { if (! ready()) return; cut(); for (auto& m : people) m->stop(); keys.fill (-1); }

        /** Adds the instruments, n samples of them. */
        void render (double* l, double* r, int n) noexcept
        {
            if (! ready()) return;
            if (n > 0) sameMoment = false;
            if (! awake) { for (auto& m : people) m->sleep (n); expressed = shared[expression] * shared[expression]; return; }
            while (n > 0)
            {
                if (at == shared.hop) { begin(); at = 0; }
                const int m = std::min (n, shared.hop - at); write (l, r, m); l += m; r += m; n -= m; at += m;
                if (at == shared.hop && quiet > (int) (shared.rate * 0.3)) { fallAsleep(); for (auto& p : people) p->sleep (n); return; }
            }
        }

        // ---- for the window: the player whose note is the newest
        const Player& shown() const noexcept { int best = 0; if (shared[chords] > 0.5) for (int i = 1; i < (int) people.size(); ++i) if (people[(size_t) i]->sounding() && (since[(size_t) i] > since[(size_t) best] || ! people[(size_t) best]->sounding())) best = i; return *people[(size_t) best]; }
        const Player& person (int i) const noexcept { return *people[(size_t) i]; }
        double level() const noexcept { return peak; }
        bool isAwake() const noexcept { return awake; }

    private:
        Shared shared;
        std::vector<std::unique_ptr<Player>> people; std::array<Player*, mostPlayers> playing {};
        Chance chance; std::array<std::array<Second, 2>, 2> tones;
        int at = 128, quiet = 0; bool awake = false, sameMoment = false; std::array<double, mostPlayers> waits {};
        int firstSeat = 0; bool among = false; std::array<int, mostPlayers> keys {}; std::array<std::int64_t, mostPlayers> since {}; std::int64_t counted = 0;          // in chords: whose key is whose, and since when
        double outGain = 1.0, expressed = 1.0, toneNow = 99.0, smoothing = 0.002, peak = 0.0;

        void muteStands() noexcept { if (shared.what != nullptr) shared.muteDown = -std::log2 (muteScale (*shared.what, std::clamp ((int) std::lround (shared[mute]), 0, mutes - 1))); }
        int count() const noexcept { return std::clamp ((int) shared[players], 1, std::min (mostInLine, (int) people.size())); }
        /** Where one of `of` sits, and how loud each of `together` is, so that four are a section and not four times as loud. */
        std::array<double, 2> seat (int i, int of, int together) const noexcept
        {
            const int k = of == mostPlayers ? (i * 5) % mostPlayers : i;
            const double place = of == 1 ? 0.0 : (k - (of - 1) * 0.5) / ((of - 1) * 0.5) * 0.45 * (0.25 + shared[stageWidth]), a = (place + 1.0) * acoustics::pi / 4.0, g = 1.41421356 / std::pow ((double) together, 0.42);
            return { std::cos (a) * g, std::sin (a) * g };
        }
        void seats (bool atOnce) noexcept
        {
            const int n = count(); const bool each = shared[chords] > 0.5;
            for (int i = 0; i < (int) people.size(); ++i)
            {
                auto& m = *people[(size_t) i]; if (! atOnce && ! each && m.sounding() && i >= n) continue;
                m.gainTo = each ? seat (i, mostPlayers, n) : seat (std::min (i, n - 1), n, n); if (atOnce) m.gain = m.gainTo;
            }
        }
        void cut (bool everyone = true) noexcept
        {
            if (! awake) return;
            for (size_t i = 0; i < people.size(); ++i) if (playing[i] != nullptr && (i == 0 || everyone)) playing[i]->cut();
            at = shared.hop;
        }
        void begin() noexcept
        {
            const int n = count(); const bool each = shared[chords] > 0.5; bool any = false;
            for (int i = 0; i < (int) people.size(); ++i)
            {
                auto& m = *people[(size_t) i]; const bool has = i == 0 || (! each && i < n) || m.sounding();
                if (! has && playing[(size_t) i] != nullptr) { m.cut(); m.restFilters(); }
                playing[(size_t) i] = has ? &m : nullptr;
                if (i == 0 && ! among) m.begin();
                any = any || (has && m.sounding());
            }
            seats (false);
            quiet = any ? 0 : quiet + shared.hop;
            if (const double to = shared[tone]; toneNow != to)
            {
                toneNow = toneNow > 2.0 ? to : toneNow + clamp (to - toneNow, -0.08, 0.08);
                for (auto& ch : tones) { ch[0].shelf (shared.rate, shared.what->highShelf, 11.0 * toneNow, true); ch[1].shelf (shared.rate, shared.what->lowShelf, -6.0 * toneNow, false); }
            }
        }
        void write (double* l, double* r, int n) noexcept
        {
            double* out[2] { l, r }; double sum[2][512]; for (auto& w : sum) std::fill (w, w + n, 0.0);
            for (size_t i = 0; i < people.size(); ++i)
            {
                if (playing[i] == nullptr) { people[i]->sleep (n); continue; }
                auto& m = *playing[i]; m.write (n);
                for (size_t ch = 0; ch < 2; ++ch) for (int j = 0; j < n; ++j) { m.gain[ch] += (m.gainTo[ch] - m.gain[ch]) * smoothing; sum[ch][j] += m.out[ch][(size_t) j] * m.gain[ch]; }
            }
            const double to = shared[expression] * shared[expression]; double most = 0.0;
            for (int j = 0; j < n; ++j)
            {
                expressed += (to - expressed) * smoothing;
                for (size_t ch = 0; ch < 2; ++ch) { const double v = tones[ch][1].tick (tones[ch][0].tick (sum[ch][j])) * outGain * expressed; out[ch][j] += v; most = std::max (most, std::abs (v)); }
            }
            peak = std::max (most, peak * std::exp (-(double) n / (0.065 * shared.rate)));
        }
        void fallAsleep() noexcept
        {
            for (auto& m : people) { m->cut(); m->restFilters(); }
            for (auto& ch : tones) for (auto& f : ch) f.rest();
            awake = false; quiet = 0; peak = 0.0; playing.fill (nullptr); at = shared.hop;
        }
    };
}

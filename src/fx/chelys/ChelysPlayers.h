#pragma once

#include "ChelysDsp.h"

/*  Who plays: a musician (which string a note goes on, when the bow turns, what is slurred, rolled, bounced or slid to), and up
    to ten of them together, each with an instrument, a hand and a sense of time of their own. */

namespace tonkori::chelys
{
    inline bool oneNoteAtATime (int art) noexcept { return art == legato || art == flautando || art == ponticello || art == trill || art == harmonicNotes; }

    //==============================================================================
    class Musician
    {
    public:
        std::array<String, strings> string;
        std::array<Recorded, 20> recorded;
        double bowAt = 0.02, loud = 1.0, hand = 3.0; int direction = 1, last = 1;      // where on the bow (0 the heel, 1 the tip), how loud now, which fret the hand is at

        void prepare (Shared& s, int which, bool leads, bool onTime)
        {
            shared = &s; seed = 0x9E3779B97F4A7C15ull * (std::uint64_t) (which + 1) + 12345ull;
            for (int i = 0; i < strings; ++i) string[(size_t) i].belongTo (s, chance, i);
            for (auto& w : wood) w.line.prepare (s.rate);
            const int block = Bodies::blockFor (s.rate);
            plate.prepare (block, 1, Bodies::longest (s.rate)); sides.prepare (block, 2, (int) (1024.0 * std::max (1.0, s.rate / 48000.0)));
            // Ten players who all work out their next hop at one sample are ten times the work in one of a host's blocks: each has a
            // moment of their own, as far from the others' as a golden step makes them, and so has each filter of each body.
            auto moment = [&] (double from) { const double x = which * 0.6180339887498949 + from; return (int) ((x - std::floor (x)) * s.hop); };
            first = leads; exact = onTime; turn = moment (0.0); plate.startAt (moment (0.5) % block); sides.startAt (moment (0.25) % block);
            for (auto* v : { &bridge, &noise, &body }) v->assign ((size_t) s.hop, 0.0);
            for (auto& v : out) v.assign ((size_t) s.hop, 0.0);
            rest();
        }
        void rest() noexcept
        {
            chance.s = seed; for (int i = 0; i < 9; ++i) chance.unit();
            for (auto& s : string) s.rest();
            for (auto& r : recorded) r = {};
            for (auto& w : wood) { w.age = 9.0; w.struckFor = w.force = 0.0; w.line.rest(); }
            plate.clear(); sides.clear();
            waitingCount = heldCount = 0; clock = 0; reached = until = shared->hop; bowAt = 0.02; hand = 3.0; loud = heldLoud = struckLoud = 1.0; lastOff = lastOn = -(std::int64_t) (9.0 * shared->rate); phrase = 0.0; direction = last = 1;
            lastShort = -1; recent.fill (-1); recentAt = woodAt = 0;
        }
        void bodies (const Bodies::One& o, bool smoothly) noexcept { plate.set ({ &o.plate, nullptr }, smoothly); sides.set ({ &o.left, &o.right }, smoothly); }

        bool sounding() const noexcept
        {
            if (waitingCount > 0) return true;
            for (auto& s : string) if (s.active) return true;
            for (auto& r : recorded) if (r.on) return true;
            for (auto& w : wood) if (w.age < 2.5) return true;
            return false;
        }
        void sleep (int samples) noexcept { clock += samples; }
        /** After a rest: the dynamics are where they are set, whatever they were when the last note died. */
        void wake() noexcept { phrase = 9.0; loud = loudNow(); }
        bool changing() const noexcept { return plate.changing() || sides.changing(); }
        void restFilters() noexcept { plate.clear(); sides.clear(); for (auto& w : wood) w.line.rest(); }

        //==============================================================================
        /** A note that is played a little later: each of several players comes in when they do. */
        void later (double seconds, int key, double velocity, bool on, int art) noexcept
        {
            double when = (double) here() + seconds * shared->rate;
            // (let go of no sooner than it was begun: a very short note would hang)
            if (! on) for (int i = 0; i < waitingCount; ++i) if (waiting[(size_t) i].what == Waiting::on && waiting[(size_t) i].key == key) when = std::max (when, waiting[(size_t) i].when + 0.02 * shared->rate);
            for (int i = 0; i < waitingCount; ++i) if (waiting[(size_t) i].what != Waiting::roll) when = std::max (when, waiting[(size_t) i].when);      // (nobody plays what comes later sooner)
            wait ({ when, on ? Waiting::on : Waiting::off, key, art, velocity });
        }
        void noteOn (int key, double velocity, int art, bool rolled = false) noexcept;
        void noteOff (int key) noexcept;
        void bendNote (int key, double semitones) noexcept { for (auto& s : string) if (s.active && s.note == key) s.bendBy = semitones + (*shared)[bend] * (*shared)[bendRange]; }
        void bendAll() noexcept { for (auto& s : string) s.bendBy = (*shared)[bend] * (*shared)[bendRange]; }
        void stop() noexcept
        {
            waitingCount = heldCount = 0;
            for (auto& s : string) if (s.active) s.release (0.4);
            for (auto& r : recorded) if (r.on) r.letGo = std::exp (-1.0 / (0.03 * shared->rate));
        }
        void pedalUp() noexcept
        {
            for (auto& s : string)
                if (s.active && s.bowing && ! isHeld (s.note)) { s.release ((*shared)[ringing]); lastOff = clock; }
        }

        //==============================================================================
        /** The next hop begins. The first player's do as the ensemble's own; the others' each at their own moment. */
        void begin() noexcept
        {
            beginHop(); reached = 0; until = shared->hop;
            if (first) return;
            // a note has moved it: back to this player's own moment, by a hop or two that are shorter
            const int hop = shared->hop, left = (int) (((turn - here()) % hop + hop) % hop);
            if (left != 0) until = left < hop / 4 ? (left + hop) / 2 : left;
        }
        /** Ends the hop where it stands, so that what comes next begins at this sample. */
        void cut() noexcept
        {
            if (reached == shared->hop) return;
            for (auto& s : string) s.cutHop (reached);
            clock -= shared->hop - reached; reached = until = shared->hop;
        }
        /** n samples of the strings: what reaches the bridge, and the noise. */
        void write (int n) noexcept
        {
            std::fill (bridge.begin(), bridge.begin() + n, 0.0); std::fill (noise.begin(), noise.begin() + n, 0.0);
            for (int done = 0; done < n;)
            {
                if (! first && exact && reached < shared->hop && reached >= shared->hop / 4 && due() <= here()) cut();        // (to within 0.7 ms, so that notes close together are one)
                if (reached == shared->hop) begin();
                int m = std::min (n - done, until - reached);
                if (! first && exact) if (const int next = (int) std::max<std::int64_t> (std::min<std::int64_t> (due() - here(), m), shared->hop / 4 - reached); next < m) m = std::max (1, next);
                piece (m, bridge.data() + done, noise.data() + done); reached += m; done += m;
                if (reached == shared->hop) { if (! first) endHop(); }
                else if (reached == until) cut();
            }
        }
        void endHop() noexcept { for (auto& s : string) s.endHop(); }
        void piece (int n, double* toBridge, double* toNoise) noexcept
        {
            for (auto& s : string) s.write (reached, n, toBridge, toNoise);
            for (auto& r : recorded) if (r.on) r.write (toNoise, n, shared->rate);
            for (auto& w : wood)
            {
                if (w.age >= 2.5) continue;
                w.age += n / shared->rate;
                for (int i = 0; i < n; ++i)
                {
                    w.struckFor += 1.0 / shared->rate;
                    toBridge[i] += w.line.tick (w.struckFor < 0.004 ? (w.hiss.unit() - 0.5) * w.force * (1.0 - w.struckFor / 0.004) : 0.0) * 0.5;
                }
            }
        }
        /** And out of the instrument, to the left and the right. */
        void throughBody (int n) noexcept
        {
            std::fill (body.begin(), body.begin() + n, 0.0); for (auto& o : out) std::fill (o.begin(), o.begin() + n, 0.0);
            double* one[1] { body.data() }; double* two[2] { out[0].data(), out[1].data() };
            plate.run (bridge.data(), one, n);
            for (int i = 0; i < n; ++i) body[(size_t) i] += noise[(size_t) i];
            sides.run (body.data(), two, n);
        }

        std::vector<double> bridge, noise, body; std::array<std::vector<double>, 2> out;
        std::array<double, 2> gain {}, gainTo {};       // to the left and the right

    private:
        struct Waiting { enum What { off, on, roll }; double when = 0.0; What what = off; int key = 0, art = 0; double velocity = 0.0; };
        struct Wood { FreeString line; Chance hiss; double age = 9.0, struckFor = 0.0, force = 0.0; };

        Shared* shared = nullptr; Chance chance; std::uint64_t seed = 1;
        std::array<Wood, 4> wood; int woodAt = 0;
        Filter plate, sides;
        std::array<Waiting, 128> waiting; int waitingCount = 0;
        std::array<int, 32> held {}; std::array<double, 32> heldHard {}; int heldCount = 0;
        std::int64_t clock = 0, lastOff = 0, lastOn = 0;                    // in samples, so that a host's blocks add up to the same moment whatever their size. It stands at the end of the hop
        int reached = 128, until = 128, turn = 0; bool first = true, exact = true;        // where in the hop, where it is to end, and when in the ensemble's time this player's hops begin

        std::int64_t here() const noexcept { return clock - (shared->hop - reached); }
        /** The sample at which the next thing that waits is to happen. */
        std::int64_t due() const noexcept
        {
            double when = 9.0e15; for (int i = 0; i < waitingCount; ++i) when = std::min (when, waiting[(size_t) i].when);
            return (std::int64_t) std::ceil (when);
        }
        void beginHop() noexcept;
        double heldLoud = 1.0, struckLoud = 1.0, phrase = 0.0;
        int lastShort = -1; std::array<int, 6> recent {}; int recentAt = 0;

        void wait (const Waiting& w) noexcept { if (waitingCount < (int) waiting.size()) waiting[(size_t) waitingCount++] = w; }
        void dropWaiting (int i) noexcept { for (int k = i; k + 1 < waitingCount; ++k) waiting[(size_t) k] = waiting[(size_t) k + 1]; --waitingCount; }
        bool isHeld (int key) const noexcept { for (int i = 0; i < heldCount; ++i) if (held[(size_t) i] == key) return true; return false; }
        bool wasRecent (int id) const noexcept { return std::find (recent.begin(), recent.end(), id) != recent.end(); }

        /** The string a hand would choose: low on the neck, near where it is, near the string it was on. */
        int choose (double at, int prefer, unsigned busy, bool slurred) const noexcept
        {
            const auto& bank = *shared->bank;
            if (const int asked = (int) (*shared)[onString]; asked >= 1 && asked <= strings) { const int s = strings - asked; if (at >= bank.open[s] - 0.01 && at <= bank.open[s] + 40.0) return s; }
            int best = -1; double least = 1.0e9;
            for (int s = 0; s < strings; ++s)
            {
                const double up = at - bank.open[s]; if (up < -0.01 || up > bank.reach[s] + 8.0) continue;
                double cost = up * 0.16 + std::abs (up - hand) * 0.11 + std::abs ((double) (s - prefer)) * (slurred ? 0.75 : 0.35);
                if (up < 0.01 && (*shared)[avoidOpen] > 0.5) cost += 3.2;
                if (up > 12.0 && s < strings - 1) cost += (up - 12.0) * 0.5;
                if ((busy >> s & 1u) != 0) cost += 50.0;
                if (cost < least) { least = cost; best = s; }
            }
            return best;
        }
        void handGoesTo (double at) noexcept { if (const double up = at - shared->bank->open[last < 0 ? 1 : last]; up > 0.5) hand += (up - hand) * 0.7; }
        /** The bow turns: from wherever it is, or, after a rest, from the heel again. */
        void turnBow (bool fromHeel) noexcept
        {
            if (fromHeel) { direction = 1; bowAt = 0.03; return; }
            direction = -direction; bowAt = clamp (bowAt > 0.55 ? 1.0 - bowAt : bowAt * 0.6 + 0.02, 0.02, 0.45);
        }
        /** Where the dynamics are, and the phrase over them: a note swells a little as it begins and eases as it goes on. */
        double loudNow() const noexcept
        {
            const double aimed = (*shared)[touch] > 0.5 ? heldLoud : -0.3 + 2.5 * (*shared)[dynamics], shape = (*shared)[phrasing];
            const double swell = shape * (0.34 * ease (phrase / 0.75) - 0.24 * ease ((phrase - 0.9) / 2.2) - 0.10) + shape * 0.10 * (direction > 0 ? 0.5 - bowAt : bowAt - 0.4);
            return clamp (aimed + swell, -0.45, 2.25);
        }
        double loudnessOf (double velocity) const noexcept { return clamp (-0.25 + 2.45 * std::pow (velocity, (*shared)[velocityCurve]), -0.3, 2.2); }
        void playRecorded (int what, double at, double velocity, int key, double db, double skip, double lowPass) noexcept;
    };

    inline void Musician::playRecorded (int what, double at, double velocity, int key, double db, double skip, double lowPass) noexcept
    {
        const auto& bank = *shared->bank; const int want = velocity < 0.30 ? 0 : (velocity < 0.55 ? 1 : (velocity < 0.80 ? 2 : 3)); int id = -1; double far = 1.0e9;
        for (int i = 0; i < (int) bank.shorts.size(); ++i)
        {
            const auto& s = bank.shorts[(size_t) i]; if (s.what != what) continue;
            double d = std::abs (s.note - at) + (what <= pluckedNote ? std::abs (s.layer - want) * 2.6 : 0.0);
            if (what == slideNote && s.note > at) d += 20.0;
            d += chance.unit() * 1.35 + (i == lastShort ? 6.0 : 0.0) + (wasRecent (i) ? 1.0 : 0.0);       // (seldom the same one twice)
            if (d < far) { far = d; id = i; }
        }
        if (id < 0) return;
        const auto& s = bank.shorts[(size_t) id]; lastShort = id; recent[(size_t) recentAt] = id; recentAt = (recentAt + 1) % (int) recent.size();
        size_t free = 0; double oldest = -1.0;
        for (size_t i = 0; i < recorded.size(); ++i) { if (! recorded[i].on) { free = i; break; } if (recorded[i].age > oldest) { oldest = recorded[i].age; free = i; } }
        auto& r = recorded[free]; r = {}; r.on = r.held = true; r.s = &s; r.note = key;
        r.semitones = what == knock ? (at - s.note) * 0.15 : (what == slideNote ? 0.0 : at - s.note);
        r.rate = 44100.0 / shared->rate * std::exp2 ((r.semitones * 100.0 - (what <= pluckedNote ? s.cents : 0.0) + chance.normal() * 3.0 * (*shared)[intonation] + (*shared)[tuning]) / 1200.0);
        r.at = s.before * skip; r.riseBy = 1.0 / ((skip > 0.05 && what == staccatoNote ? 0.007 : 0.0015) * shared->rate);
        const double level = what == staccatoNote ? mix (bank.staccatoLevel[0] - 2.0, bank.staccatoLevel[3] + 3.0, std::pow (velocity, 0.9)) - bank.staccatoLevel[s.layer & 3]
                                                  : (what == pluckedNote ? mix (-22.0, -1.0, velocity) : mix (-14.0, 2.0, velocity));
        r.gain = toGain (level + db + chance.normal() * 0.5 * (*shared)[human]); r.lowBy = clamp (1.0 - std::exp (-2.0 * acoustics::pi * lowPass / shared->rate), 0.0, 1.0);
    }

    inline void Musician::noteOn (int key, double velocity, int art, bool rolled) noexcept
    {
        const auto& set = *shared; const auto& bank = *shared->bank;
        const double at = key + set[transpose]; if (at < bank.lowest || at > bank.top + 8) return;
        const bool byTouch = set[touch] > 0.5; struckLoud = loudnessOf (velocity);
        const double accent = byTouch ? 0.0 : clamp ((velocity - 0.55) * 7.0, -2.2, 3.2), since = (double) (clock - lastOn) / shared->rate; lastOn = clock;
        switch (art)
        {
            case staccato:
                if (at > bank.staccatoTop + 4) { noteOn (key, velocity, spiccato); return; }
                handGoesTo (at); playRecorded (staccatoNote, at, velocity, key, -8.5, set[tightness], 20000.0); return;
            case pizzicato:     if (at <= bank.pluckedTop + 12) playRecorded (pluckedNote, at, velocity, key, 0.0, 0.0, mix (2200.0, 20000.0, velocity * velocity)); return;
            case snapPizzicato: playRecorded (pluckedNote, at, std::min (1.0, velocity + 0.2), key, -2.5, 0.0, 20000.0); playRecorded (knock, 36 + chance.below (4), velocity, key, -14.0, 0.0, 20000.0); return;
            case bodyTaps:      playRecorded (knock, 36 + key % 12 + (key >= 60 ? 5 : 0), velocity, key, -7.0, 0.0, 20000.0); return;
            case slideNotes:    playRecorded (slideNote, at, velocity, key, 0.0, 0.0, 20000.0); return;
            case colLegno:
            {
                if (choose (at, last, 0, false) < 0) return;
                auto& w = wood[(size_t) woodAt]; woodAt = (woodAt + 1) % (int) wood.size(); w.age = 0.0; w.struckFor = 0.0; w.hiss.s = (chance.s * 0x2545F4914F6CDD1Dull) | 1ull;
                w.line.tune (noteHz (at) * std::exp2 (chance.normal() * 3.0 * set[intonation] / 1200.0), 0.34, 0.62); w.force = toGain (mix (-15.0, 3.0, velocity));
                playRecorded (knock, 47 + chance.below (3), velocity * 0.8, key, -13.0, 0.0, 9000.0); return;
            }
            default: break;
        }

        const bool single = oneNoteAtATime (art); const double sinceOff = (double) (clock - lastOff) / shared->rate;
        int before = -1; for (int s = 0; s < strings; ++s) if (string[(size_t) s].active && string[(size_t) s].bowing) before = s;
        const bool over = single && heldCount > 0 && before >= 0;                                                            // the last key is still down
        const bool close = ! over && single && before < 0 && sinceOff < 0.09 && last >= 0 && string[(size_t) last].active;    // or was a moment ago
        if (heldCount < (int) held.size()) { held[(size_t) heldCount] = key; heldHard[(size_t) heldCount] = velocity; ++heldCount; }
        const bool afterRest = sinceOff > 0.45 && heldCount == 1;
        const double speed = mix (1.0, 2.6, clamp (velocity, 0.0, 1.0)) * std::exp2 (set[attackSpeed] * 1.6);
        if (byTouch) heldLoud = struckLoud;

        if (art == spiccato)
        {
            const int s = choose (at, last, 0, false); if (s < 0) return;
            direction = -direction; auto& x = string[(size_t) s]; x.begin (key, at, struckLoud, direction, String::From::silence, 3.2, velocity > 0.5, spiccato);
            x.offAfterSeconds = (mix (0.030, 0.062, 1.0 - velocity) + (at < bank.lowest + 12 ? 0.022 : 0.0)) * bank.trait().spiccato; x.shortRing = 0.62; x.gainBy = 5.5;
            handGoesTo (at); last = s; phrase = 0.0; loud = heldLoud = struckLoud; return;
        }

        if (over || close)
        {
            const int s0 = over ? before : last; int s = choose (at, s0, 0, true); if (s < 0) return;
            const double apart = std::abs (at - string[(size_t) s0].target), sliding = set[slides], changes = set[bowChanges];
            const bool newBow = changes > 1.5 || (changes < 0.5 && (bowAt > 0.80 || close)) || close || velocity > 0.93;
            const bool slide = sliding > 0.01 && (velocity < 0.36 * (sliding * 1.4 + 0.3) || set[slurSpeed] < -0.95) && apart > 0.7 && apart < 13.0;
            if (const double up = at - bank.open[s0]; slide && up > -0.01 && up < bank.reach[s0] + 6.0) s = s0;
            auto& x = string[(size_t) s];
            if (s == s0)
            {
                x.articulation = art; double seconds = 0.0, shape = 0.0, dip = -2.0;
                if (slide) { seconds = mix (0.09, 0.34, clamp (sliding * (1.0 - velocity * 1.6), 0.0, 1.0)) * (1.0 + apart * 0.035); shape = 0.7; }
                else
                {
                    seconds = clamp (std::exp (std::log (0.021) + chance.normal() * 0.38) * (1.0 + std::max (0.0, apart - 2.0) * 0.12), 0.008, 0.09) * std::exp2 (-set[slurSpeed]);
                    dip = -2.2 - chance.unit() * 1.6;
                }
                if (close) x.bowAgain();
                x.slur (key, at, seconds, shape, dip); x.accent = accent * 0.6;
                if (newBow) { turnBow (false); x.changeBow (struckLoud, direction, speed); phrase *= 0.5; }
            }
            else
            {
                string[(size_t) s0].release (0.30); if (newBow || chance.unit() < 0.25) turnBow (false);
                const double swaying = string[(size_t) s0].vibratoDepth; x.begin (key, at, struckLoud, direction, String::From::anotherString, speed * 1.3, false, art);
                x.vibratoDepth = swaying * 0.35; x.gainBy = 0.0; x.accent = accent; x.dip (0.034, newBow ? -7.0 : -4.5); phrase *= 0.6;
            }
            last = s; handGoesTo (at); return;
        }

        // notes apart, two strings together, and chords: a bow reaches two strings at a time, so three or four are rolled
        if (! rolled && ! single && set[chordRoll] > 0.02 && since < 0.030)
        {
            int already = 0;
            for (auto& x : string) already += x.active && x.bowing && x.sinceNote < 0.12;
            for (int i = 0; i < waitingCount; ++i) already += waiting[(size_t) i].what == Waiting::roll;
            if (already >= 2) { wait ({ (double) clock + 0.055 * set[chordRoll] * (already - 1) * 1.6 * shared->rate, Waiting::roll, key, art, velocity }); --heldCount; return; }
        }
        unsigned busy = 0; int together = 0;
        for (int s = 0; s < strings; ++s)
            if (auto& x = string[(size_t) s]; x.active && x.bowing) { if (single) x.release (0.5); else { busy |= 1u << s; ++together; } }
        int s = choose (at, last, busy, false); if (s < 0) return;
        if ((busy >> s & 1u) != 0)
            for (int k = 0; k < strings; ++k) if (const double up = at - bank.open[k]; (busy >> k & 1u) == 0 && up > -0.01 && up < bank.reach[k] + 8.0) s = k;
        const bool chord = together > 0 && (since < 0.035 || rolled);
        if (rolled) for (int k = 0; k < s - 1; ++k) if (auto& x = string[(size_t) k]; x.active && x.bowing && x.sinceNote < 0.4 && x.offAfterSeconds < 0.0) { x.offAfterSeconds = x.sinceNote + 0.05; x.shortRing = 1.1; }
        if (! chord) turnBow (afterRest);
        const bool accented = art == marcato || (velocity > 0.9 && art != flautando && art != harmonicNotes && art != tremolo);
        auto& x = string[(size_t) s];
        x.begin (key, at, art == marcato ? std::max (1.2, struckLoud) : struckLoud, direction, String::From::silence, art == marcato ? 3.6 : speed, accented, art);
        x.gainBy = (together > 1 ? -2.0 : 0.0) - (art == marcato ? 1.5 : 0.0); x.accent = accent + (art == marcato ? 5.0 : (accented ? 2.0 : 0.0));
        if (! chord) phrase = 0.0;
        if (together == 0 && ! x.open) handGoesTo (at);
        last = s;
        if (! chord && byTouch) loud = struckLoud;
    }

    inline void Musician::noteOff (int key) noexcept
    {
        for (int i = heldCount; --i >= 0;)
            if (held[(size_t) i] == key) { for (int k = i; k + 1 < heldCount; ++k) { held[(size_t) k] = held[(size_t) k + 1]; heldHard[(size_t) k] = heldHard[(size_t) k + 1]; } --heldCount; break; }
        for (int i = 0; i < waitingCount;) if (waiting[(size_t) i].what == Waiting::roll && waiting[(size_t) i].key == key) dropWaiting (i); else ++i;
        for (auto& r : recorded) if (r.on && r.note == key && r.held) { r.held = false; if (r.s->what == slideNote) r.letGo = std::exp (-1.0 / (0.10 * shared->rate)); }
        if ((*shared)[sustain] > 0.5) return;
        for (auto& x : string)
        {
            if (! x.active || ! x.bowing || x.note != key || x.articulation == spiccato) continue;
            if (oneNoteAtATime (x.articulation) && heldCount > 0)
            {
                // a key let go with another still down: back to that one, in the same bow
                const int back = held[(size_t) heldCount - 1]; const double hard = heldHard[(size_t) heldCount - 1]; --heldCount;
                noteOn (back, std::max (0.45, hard), x.articulation); return;
            }
            x.release ((*shared)[ringing]); lastOff = clock;
        }
    }

    inline void Musician::beginHop() noexcept
    {
        const auto& set = *shared; const double dt = shared->hop / shared->rate; const double upTo = (double) (first ? clock + shared->hop : clock); clock += shared->hop;
        for (int i = 0; i < waitingCount;)
        {
            if (waiting[(size_t) i].when > upTo) { ++i; continue; }
            const auto w = waiting[(size_t) i]; dropWaiting (i);
            if (w.what == Waiting::off) noteOff (w.key); else noteOn (w.key, w.velocity, w.art, w.what == Waiting::roll);
        }
        bool bowing = false; for (auto& x : string) bowing = bowing || (x.active && x.bowing);
        phrase += dt; loud += (loudNow() - loud) * (1.0 - std::exp (-dt / 0.012));
        if (bowing)
        {
            const double seconds = std::max (0.4, mix (8.0, 2.1, ease (loud / 2.1)) * set[bowLength] * shared->bank->trait().bowTime);
            bowAt += dt / seconds * (set[bowPlace] < 0.0 ? 1.0 - 0.5 * set[bowPlace] : 1.0);
            if (bowAt > 0.97)
            {
                // the bow has an end
                bool turned = false;
                for (auto& x : string) if (x.active && x.bowing && x.articulation != tremolo) { if (! turned) turnBow (false); turned = true; x.changeBow (loud, direction, 1.7); }
                if (turned) phrase = 0.3; else bowAt = 0.97;
            }
        }
        for (auto& x : string) x.beginHop (loud);
    }

    //==============================================================================
    /** The players together. */
    class Ensemble
    {
    public:
        static int hopFor (double rate) noexcept { return Bodies::blockFor (rate); }

        /** `seat`: who they are, of all that there can be, when several ensembles play together. `among`: they are some of an orchestra, and nobody
            in an orchestra is exactly on the beat: the first of them comes in when they do, as the others. They work half as often then (every
            5 ms and not 2.7), begin a note when they next do, and share one instrument's body among them: a dozen such ensembles have as many bodies as an orchestra needs. */
        void prepare (double rate, int seat = 0, int most = mostPlayers, bool amongOthers = false)
        {
            shared.rate = rate; firstSeat = seat; among = amongOthers; shared.hop = among ? std::min (512, 2 * hopFor (rate)) : hopFor (rate);
            musicians.clear(); for (int i = 0; i < std::min (most, mostPlayers); ++i) { musicians.push_back (std::make_unique<Musician>()); musicians.back()->prepare (shared, i + seat, i == 0 && ! among, ! among); }
            for (auto& s : open) s.prepare (rate);
            smoothing = 0.002 * 48000.0 / rate;
        }
        /** The instrument in their hands from here on, everything at rest. Both are kept by the caller for as long as they are used. */
        void take (const Bank& bank, const Bodies& b) noexcept
        {
            shared.playing (bank);
            for (int s = 0; s < strings; ++s) open[(size_t) s].tune (noteHz (bank.open[s]), bank.trait().sympathy[s], 0.55);
            for (auto& ch : mutes) { ch[0].shelf (shared.rate, bank.trait().muteShelf, -11.5, true); ch[1].bell (shared.rate, bank.trait().mutePeak, 1.1, -4.0); ch[2].bell (shared.rate, bank.trait().muteLow, 1.0, 2.2); }
            for (int i = 0; i < (int) musicians.size(); ++i) musicians[(size_t) i]->bodies (b.of[(size_t) ((i + firstSeat) % mostPlayers)], false);
            outGain = 3.5 * toGain (-bank.level); rest();
        }
        /** Another size or width of the same instruments, while they play. */
        void become (const Bodies& b) noexcept { for (size_t i = 0; i < musicians.size(); ++i) musicians[i]->bodies (b.of[(i + (size_t) firstSeat) % (size_t) mostPlayers], awake && playing[i] != nullptr); }
        /** Whether the bodies before these are still heard, going over into them: they are kept until then. */
        bool changing() const noexcept { for (auto* m : playing) if (m != nullptr && m->changing()) return true; return false; }
        bool ready() const noexcept { return shared.bank != nullptr; }
        const Bank* bank() const noexcept { return shared.bank; }

        void rest() noexcept
        {
            for (auto& m : musicians) m->rest();
            for (auto& s : open) s.rest();
            for (auto& ch : mutes) for (auto& f : ch) f.rest();
            for (auto& ch : tones) for (auto& f : ch) f.rest();
            chance.s = 0x9E3779B97F4A7C15ull ^ 0xABCDEFull; at = shared.hop; awake = false; quiet = 0; peak = 0.0;
            muted = shared[mute]; expressed = shared[expression] * shared[expression]; answering = sympathyNow(); toneNow = 99.0; playing.fill (nullptr); seats (true);
        }

        void set (Setting s, double v) noexcept
        {
            auto& here = shared.set[(size_t) s]; const double was = here; if (v == was) return;
            here = v;
            if (s == players) { stop(); seats (false); }
            else if (s == bend || s == bendRange) for (auto& m : musicians) m->bendAll();
            else if (s == sustain && v < 0.5 && was > 0.5) { cut(); for (auto& m : musicians) m->pedalUp(); }
        }
        double get (Setting s) const noexcept { return shared[s]; }

        void note (int key, double velocity, bool on, int art) noexcept
        {
            if (! ready()) return;
            if (! awake)
            {
                if (! on) { for (auto& m : musicians) m->noteOff (key); return; }        // (a key may be held long after its sound has died)
                awake = true; for (auto& m : musicians) m->wake();
            }
            const int n = count(); if (! among) cut (n == 1); const double loose = shared[looseness];      // (several each end their own hop, at the sample they come in)
            // what comes at one moment, a chord or a change from one to the next, is one movement of each player's arm
            if (! sameMoment) for (size_t i = among ? 0 : 1; i < waits.size(); ++i) waits[i] = std::abs (chance.normal()) * 0.016 * loose * 1.5 + chance.unit() * 0.008 * loose;
            sameMoment = true;
            for (int i = 0; i < n; ++i)
            {
                auto& m = *musicians[(size_t) i]; const double wait = n == 1 && ! among ? 0.0 : waits[(size_t) i];
                const double hard = n == 1 ? velocity : clamp (velocity + chance.normal() * 0.035 * loose, 0.02, 1.0);
                if (n > 1 || among) m.later (wait, key, hard, on, art); else if (on) m.noteOn (key, hard, art); else m.noteOff (key);
            }
            quiet = 0;
        }
        void bendNote (int key, double semitones) noexcept { cut (false); for (auto& m : musicians) m->bendNote (key, semitones); }
        void stop() noexcept { if (! ready()) return; cut(); for (auto& m : musicians) m->stop(); }

        /** Adds the instrument, n samples of it. */
        void render (double* l, double* r, int n) noexcept
        {
            if (! ready()) return;
            if (n > 0) sameMoment = false;
            if (! awake)
            {
                for (auto& m : musicians) m->sleep (n);
                muted = shared[mute]; expressed = shared[expression] * shared[expression]; answering = sympathyNow(); return;
            }
            while (n > 0)
            {
                if (at == shared.hop) { begin(); at = 0; }
                const int m = std::min (n, shared.hop - at); write (l, r, m); l += m; r += m; n -= m; at += m;
                if (at != shared.hop) continue;
                if (! among) musicians[0]->endHop();          // (not sooner: what its strings do in this hop is what the open ones listen to)
                if (quiet > (int) (shared.rate * 0.5)) { fallAsleep(); for (auto& p : musicians) p->sleep (n); return; }
            }
        }

        // ---- for the window
        struct StringSeen { int state = 0; double note = 0.0, loudness = 0.0, sway = 0.0; };                       // 0 still, 1 ringing, 2 bowed
        StringSeen seen (int s) const noexcept { const auto& x = musicians[0]->string[(size_t) s]; if (! x.active) return {}; return { x.bowing ? 2 : 1, x.pitch + x.cents * 0.01 + x.bendBy, x.loudness, x.cents }; }
        const Musician& first() const noexcept { return *musicians[0]; }
        double swingOf (int s) const noexcept { return open[(size_t) s].swing(); }
        double level() const noexcept { return peak; }
        bool isAwake() const noexcept { return awake; }

    private:
        Shared shared;
        std::vector<std::unique_ptr<Musician>> musicians; std::array<Musician*, mostPlayers> playing {};
        Chance chance;
        std::array<FreeString, strings> open; std::array<std::array<Second, 3>, 2> mutes; std::array<std::array<Second, 2>, 2> tones;
        int at = 128, quiet = 0, firstSeat = 0; bool awake = false, sameMoment = false, among = false; std::array<double, mostPlayers> waits {};      // (how long after the first each of the others comes in)
        double outGain = 1.0, muted = 0.0, expressed = 1.0, answering = 0.0, answeringTo = 0.0, toneNow = 99.0, smoothing = 0.002, peak = 0.0;

        int count() const noexcept { return std::clamp ((int) shared[players], 1, (int) musicians.size()); }
        double sympathyNow() const noexcept { return shared[sympathy] * shared[sympathy] * 0.06; }

        /** Where each of them sits, and how loud each is so that ten are a section and not ten times as loud. */
        void seats (bool atOnce) noexcept
        {
            const int n = count();
            for (int i = 0; i < (int) musicians.size(); ++i)
            {
                auto& m = *musicians[(size_t) i]; if (! atOnce && m.sounding() && i >= n) continue;
                const double place = n == 1 ? 0.0 : (i - (n - 1) * 0.5) / ((n - 1) * 0.5) * 0.55 * (0.3 + shared[stageWidth]), a = (place + 1.0) * acoustics::pi / 4.0, g = 1.41421356 / std::pow ((double) n, 0.42);
                m.gainTo = { std::cos (a) * g, std::sin (a) * g }; if (atOnce) m.gain = m.gainTo;
            }
        }
        /** Ends the hop where it stands, so that what comes next begins at this sample. */
        void cut (bool everyone = true) noexcept
        {
            if (! awake) return;
            for (size_t i = 0; i < musicians.size(); ++i) if (playing[i] != nullptr && (i == 0 || everyone)) playing[i]->cut();
            at = shared.hop;
        }
        void begin() noexcept
        {
            const int n = count(); bool any = false;
            for (int i = 0; i < (int) musicians.size(); ++i)
            {
                auto& m = *musicians[(size_t) i]; const bool has = i < n || m.sounding();
                if (! has && playing[(size_t) i] != nullptr) { m.cut(); m.restFilters(); }
                playing[(size_t) i] = has ? &m : nullptr;
                if (i == 0 && ! among) m.begin();
                any = any || (has && m.sounding());
            }
            seats (false);
            // nothing sounds, and what rings has rung away: to sleep, to the last bit
            if (any) quiet = 0;
            else
            {
                double swing = 0.0; for (auto& s : open) swing = std::max (swing, s.swing());
                quiet = swing < 1.0e-9 ? quiet + shared.hop : 0;
            }
            answeringTo = sympathyNow();
            const double to = shared[tone];
            if (toneNow != to)
            {
                toneNow = toneNow > 2.0 ? to : toneNow + clamp (to - toneNow, -0.08, 0.08);
                for (auto& ch : tones) { ch[0].shelf (shared.rate, shared.bank->trait().toneHigh, 12.0 * toneNow, true); ch[1].shelf (shared.rate, shared.bank->trait().toneLow, -7.0 * toneNow, false); }
            }
        }
        void write (double* l, double* r, int n) noexcept
        {
            double* out[2] { l, r }; double wet[2][512]; for (auto& w : wet) std::fill (w, w + n, 0.0);
            if (among) together (wet, n);
            else for (size_t i = 0; i < musicians.size(); ++i)
            {
                if (playing[i] == nullptr) { musicians[i]->sleep (n); continue; }
                auto& m = *playing[i]; m.write (n);
                if (i == 0)
                {
                    // the open strings answer the one that is played, each at its own notes; one under the bow or a finger does not
                    bool held[strings]; for (int s = 0; s < strings; ++s) held[s] = m.string[(size_t) s].active && m.string[(size_t) s].bowing;
                    for (int j = 0; j < n; ++j)
                    {
                        answering += (answeringTo - answering) * smoothing; const double x = (m.bridge[(size_t) j] + m.noise[(size_t) j] * 0.35) * answering; double y = 0.0;
                        for (int s = 0; s < strings; ++s) { y += open[(size_t) s].tick (held[s] ? 0.0 : x); if (held[s]) open[(size_t) s].touched(); }
                        m.bridge[(size_t) j] += y * 0.5;
                    }
                }
                m.throughBody (n);
                for (size_t ch = 0; ch < 2; ++ch)
                    for (int j = 0; j < n; ++j) { m.gain[ch] += (m.gainTo[ch] - m.gain[ch]) * smoothing; wet[ch][j] += m.out[ch][(size_t) j] * m.gain[ch]; }
            }
            const double muteTo = shared[mute], expressTo = shared[expression] * shared[expression]; double most = 0.0;
            for (int j = 0; j < n; ++j)
            {
                muted += (muteTo - muted) * smoothing; expressed += (expressTo - expressed) * smoothing;
                for (size_t ch = 0; ch < 2; ++ch)
                {
                    const double x = wet[ch][j], y = mutes[ch][2].tick (mutes[ch][1].tick (mutes[ch][0].tick (x)));
                    const double v = tones[ch][1].tick (tones[ch][0].tick (mix (x, y * 1.12, muted))) * outGain * expressed; out[ch][j] += v; most = std::max (most, std::abs (v));
                }
            }
            peak = std::max (most, peak * std::exp (-(double) n / (0.065 * shared.rate)));
        }
        /** What they all play, through one body: the first one's. */
        void together (double (&wet)[2][512], int n) noexcept
        {
            double bridge[512], noise[512]; std::fill (bridge, bridge + n, 0.0); std::fill (noise, noise + n, 0.0);
            for (size_t i = 0; i < musicians.size(); ++i)
            {
                if (playing[i] == nullptr) { musicians[i]->sleep (n); continue; }
                auto& m = *playing[i]; m.write (n); const double to = 0.70710678 * std::sqrt (m.gainTo[0] * m.gainTo[0] + m.gainTo[1] * m.gainTo[1]);
                for (int j = 0; j < n; ++j) { m.gain[0] += (to - m.gain[0]) * smoothing; bridge[j] += m.bridge[(size_t) j] * m.gain[0]; noise[j] += m.noise[(size_t) j] * m.gain[0]; }
            }
            auto& first = *musicians[0]; std::copy (bridge, bridge + n, first.bridge.begin()); std::copy (noise, noise + n, first.noise.begin()); first.throughBody (n);
            for (size_t ch = 0; ch < 2; ++ch) std::copy (first.out[ch].begin(), first.out[ch].begin() + n, wet[ch]);
        }
        void fallAsleep() noexcept
        {
            for (auto& m : musicians) { m->cut(); m->restFilters(); }
            for (auto& s : open) s.rest();
            for (auto& ch : mutes) for (auto& f : ch) f.rest();
            for (auto& ch : tones) for (auto& f : ch) f.rest();
            awake = false; quiet = 0; peak = 0.0; playing.fill (nullptr); at = shared.hop;
        }
    };
}

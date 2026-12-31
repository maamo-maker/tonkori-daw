#pragma once

#include "Fx64.h"
#include "../engine/Fft.h"

/*  Milnesium's sound (64-bit throughout): a tardigrade. A dry tardigrade pulls in its legs, gives up nearly all its water
    and stops; a drop of water, and it goes on from where it was. This does it to sound.

    The parts, in the order the sound meets them:

      the memory      Everything that comes in is kept, 20 seconds of it. The place being heard is a place in the memory, so
                      time can slow, stop and hurry. While it sleeps the memory fills; when it is full it stops taking more,
                      so the place where it stopped is never written over, however long the sleep.
      the reader      Two frames of the memory, a quarter of a frame apart, give each partial's turn from one to the next; the
                      frame that leaves turns by as much, whatever pace the place moves at. At pace 1 that is the sound as it
                      was; at 0 it is one moment, held, at its own pitch; at 1.5 it hurries, and nothing goes sharp. (The
                      phase vocoder with its phases locked to the peaks: Puckette, 1995; Laroche and Dolson, 1999.) When
                      the place runs at pace 1 and nothing is dried, the memory itself is heard: the input, to the bit.
                      Put to sleep before it has heard anything, it waits for the first sound.
      the water       The drier it is, the fewer partials are kept, the strongest first, and the narrower it is: the sides
                      come down by 40 %, as the animal shrinks by nearly 40 %.
      the legs        Eight of them, each holding a moment of its own from the stretch before it stopped. They step in the
                      animal's order: a wave from back to front, each leg a third of a round after the one behind it, opposite
                      legs half a round apart. That makes six footfalls a round, left and right in turn. As in the animal,
                      the swing takes the same time at any pace: a faster walk only shortens the stance (Nirody and
                      others, PNAS, 2021).
      the radiation   Pits the sound: holes, and scraps of what was heard a moment before, some of them backwards. The shield
                      keeps it off the attacks.

    Tested by group 275 (tests/MilnesiumTests.inc). */

namespace tonkori::fx::milnesium
{
    using cd = std::complex<double>;

    enum Wake { staysLate = 0, catchesUp, inThePresent };

    struct Controls
    {
        double water = 1.0;             // 0.05 to 1: how much is wanted. At a tenth and under it sleeps
        double dryMs = 350.0;           // from full of water to dry, and from running to stopped
        double reviveMs = 600.0;        // and back
        int wake = catchesUp;
        double partials = 48.0;         // how many the driest sound keeps
        double present = 0.0;           // 0 to 1: how much of what plays now is let through over the sleeper
        bool walks = false;
        double roundSeconds = 2.0;      // one round of the eight legs: six footfalls
        double walkAt = -1.0;           // the song's place in rounds at this block's first sample; under 0: its own pace
        double strideMs = 500.0;        // how much of what it heard before it stopped the legs reach over
        double ground = 0.6;            // 0 hard: separate grains; 1 soft: one unbroken sound
        double radiation = 0.0, shield = 0.5;
        bool dries() const noexcept { return water <= 0.1005; }
    };

    /** What it is doing, for its window and its test. */
    struct State
    {
        bool asleep = false;
        double dryness = 0.0;           // 0 full of water, 1 dry
        double pace = 1.0;              // how fast the place moves: 0 stopped
        double lag = 0.0;               // seconds behind the present
        double walk = 0.0;              // 0 not walking, 1 walking
        double round = 0.0;             // where in its round, 0 to 1
        int hits = 0;                   // the radiation's
    };

    /** When a leg lands, as a share of the round. side 0 left, 1 right; pair 0 the front, 3 the rear. */
    inline double landsAt (int side, int pair) noexcept
    {
        const double t = (double) ((3 - pair) % 3) / 3.0 + (side == 1 ? 0.5 : 0.0);
        return t - std::floor (t);
    }

    //==============================================================================
    class Engine
    {
    public:
        static constexpr int legs = 8;
        static constexpr double sleepSeconds = 20.0, longestStride = 2.0;

        void prepare (double r, int channels)
        {
            rate = r; chans = juce::jlimit (1, 64, channels);
            n = 4096 * juce::jmax (1, juce::nextPowerOfTwo (juce::roundToInt (rate / 48000.0)));
            hop = n / 4; lead = hop / 4; bins = n / 2 + 1;
            fft = std::make_unique<acoustics::Fft> (n);
            window.resize ((size_t) n);
            for (int i = 0; i < n; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * i / n);
            taper.assign ((size_t) n, 0.0);
            for (int j = 0; j < n; ++j) { for (int m = 0; m * hop + j < n; ++m) taper[(size_t) j] += window[(size_t) (m * hop + j)] * window[(size_t) (m * hop + j)]; taper[(size_t) j] /= 1.5; }
            frameIn.assign ((size_t) n, 0.0);
            shaped.assign ((size_t) bins, {}); power.assign ((size_t) bins, 0.0);

            // the memory: 20 s of sleep and the longest stride behind it (less with very many channels: 96 MB at most)
            reach = (std::int64_t) (longestStride * rate) + n + hop;
            const auto wanted = (std::int64_t) (sleepSeconds * rate) + reach + 2 * n;
            const auto most = (std::int64_t) (96 << 20) / 8 / chans;
            cap = juce::jmax (reach + 4 * (std::int64_t) n, juce::jmin (wanted, most));
            memory.assign ((size_t) chans, std::vector<double> ((size_t) cap, 0.0));
            lately.assign ((size_t) chans, std::vector<double> ((size_t) (2 * n), 0.0));
            body.prepare (chans, bins, n);
            for (auto& l : leg) l.sound.prepare (chans, bins, n);
            sum.assign ((size_t) chans, 0.0);
            swing = 5.5 * hop / rate;
            reset();
        }

        void reset()
        {
            written = 0; tick = 0; recording = true; fadeIn = 0; heard = 0;
            for (auto& l : lately) std::fill (l.begin(), l.end(), 0.0);
            body.silence();
            for (auto& l : leg) l.clear();
            sleep = dry = 0.0; wasAsleep = false; leaving = false; reading = false; settled = 0; sinceStart = 0;
            readGain = 0.0; plainGain = 1.0; presentGain = 0.0; hurry = 0.0; bed = 0.0; legsGain = 0.0;
            plain = -(std::int64_t) latency(); place = (double) plain; pace = 1.0; roundAt = 0.0; walkedYet = false; walking = false;
            fast = slow = 0.0; lastOnset = -(std::int64_t) 1 << 40; onsets.fill (-((std::int64_t) 1 << 40)); onsetAt = 0;
            hit = {}; seed = 0x7A4D696C6E657369ull; budget = exponential(); hits = 0;
        }

        /** A frame, and the time its work is spread over. */
        int latency() const noexcept { return n + lead; }
        double memorySeconds() const noexcept { return (double) (cap - reach) / rate; }
        /** The share of a round a leg is in the air. */
        double swingShare (double roundSeconds) const noexcept { return juce::jmin (0.5, swing / juce::jmax (1.0e-6, roundSeconds)); }

        void set (const Controls& c) { ctl = c; }

        State state() const noexcept
        {
            State s;
            s.asleep = wasAsleep; s.dryness = dry; s.pace = pace;
            const double next = (double) presentPlace() + (recording ? 1.0 : 0.0);          // (the place has moved on to the next sample already)
            s.lag = leaving ? 0.0 : juce::jmax (0.0, next - (reading ? place : (double) plain)) / rate;
            s.walk = walking ? 1.0 : 0.0; s.round = roundAt - std::floor (roundAt); s.hits = hits;
            return s;
        }

        void process (double* const* io, int channels, int count)
        {
            const int ch = juce::jmin (chans, channels);
            const double drier = 1000.0 / (juce::jmax (1.0, ctl.dryMs) * rate), wetter = 1000.0 / (juce::jmax (1.0, ctl.reviveMs) * rate);
            const double driest = juce::jlimit (0.0, 1.0, (1.0 - ctl.water) / 0.95);
            const double cross = 1.0 / (rate * juce::jlimit (0.005, 0.040, ctl.dryMs * 0.0005));
            const double roundS = juce::jmax (2.0 * swing, ctl.roundSeconds), perSample = 1.0 / (roundS * rate), inAir = swingShare (roundS);
            const double doseEach = ctl.radiation > 0.0 ? 0.4 * std::pow (45.0, ctl.radiation) / rate : 0.0;
            const double quick = 1.0 - std::exp (-1.0 / (0.0015 * rate)), steady = 1.0 - std::exp (-1.0 / (0.060 * rate)), slew = 1.0 / (0.020 * rate);
            if (ctl.walkAt >= 0.0) roundAt = ctl.walkAt;

            for (int i = 0; i < count; ++i)
            {
                take (io, ch, i, quick, steady);
                const bool wants = ctl.dries() && heard >= wakeful();
                const double dryTo = ctl.dries() && ! wants ? 0.0 : driest;

                // ===== asleep or awake
                if (wants != wasAsleep) { if (wants) fallAsleep(); else awake(); wasAsleep = wants; }
                sleep = wants ? juce::jmin (1.0, sleep + drier) : juce::jmax (0.0, sleep - wetter);
                dry = dry < dryTo ? juce::jmin (dryTo, dry + drier) : juce::jmax (dryTo, dry - wetter);
                if (! wants && ! leaving && sleep <= 0.0 && ctl.wake == inThePresent && lagNow() > 0.0) jumpToPresent();

                // ===== the pace of time
                double p = 1.0 - eased (sleep);
                const double behind = lagNow();
                const bool hurries = ! wants && ! leaving && sleep <= 0.0 && ctl.wake == catchesUp && behind > 0.0;
                hurry = hurries ? juce::jmin (1.0, hurry + 1.0 / (0.15 * rate)) : 0.0;
                if (hurries) p = 1.0 + 0.5 * hurry * juce::jmin (1.0, std::sqrt (behind / (0.1 * rate)));
                if (leaving) p = 0.0;
                pace = p;

                const bool needed = wants || leaving || sleep > 0.0 || dry > 0.0 || dryTo > 0.0 || hurries;
                if (needed) { settled = 0; if (! reading) startReading(); }

                if (leaving)
                {
                    const double e = eased (sleep), up = std::sin (0.5 * acoustics::pi * e), down = std::cos (0.5 * acoustics::pi * e);
                    readGain = towards (readGain, up, cross); plainGain = towards (plainGain, down, cross);
                    presentGain = towards (presentGain, ctl.present * (1.0 - plainGain), slew);
                    if (sleep <= 0.0)
                    {
                        leaving = false; readGain = 0.0; plainGain = 1.0; presentGain = 0.0; reading = false;
                        pace = 1.0;                                 // (time runs from this sample on)
                        if (dry > 0.0 || dryTo > 0.0) startReading();
                    }
                }
                else
                {
                    const double to = reading && settled < settleHops ? 1.0 : 0.0, by = to > 0.0 ? cross : 1.0 / (0.040 * rate);
                    readGain = towards (readGain, to, by); plainGain = towards (plainGain, 1.0 - to, by);
                    presentGain = towards (presentGain, ctl.present * eased (sleep), slew);
                    if (reading && to == 0.0 && readGain <= 0.0) reading = false;
                }

                // ===== the frames
                if (reading)
                {
                    const int into = (int) (sinceStart % hop);
                    if (into == 0 && sinceStart > 0) finish (body);
                    if (into == hop - lead)
                    {
                        // the frame that begins `lead` samples from now: its place then, and its work spread over the time till then
                        const bool rests = ! needed;
                        if (rests && settled == 0) { place = (double) std::llround (place); plain = (std::int64_t) place; }       // from here the place is a whole sample, and stays one
                        const auto from = juce::jmin (presentPlace() + lead, (std::int64_t) std::llround (place + pace * lead));
                        const bool open = ctl.shield > 0.0 && pace > 0.5 && onsetIn (from + n / 8, from + 5 * n / 8);
                        start (body, from, kept(), rests ? 1.0 / (double) juce::jmax (1, settleHops - 5 - settled) : 0.0, open ? 0.9 * ctl.shield : 0.0, true, lead);
                        if (rests) ++settled;
                    }
                    work (body);
                    ++sinceStart;
                }
                walk (wants, perSample, inAir, roundS);

                // ===== what is heard
                const int slot = (int) (tick & (n - 1));
                const double narrow = 1.0 - 0.4 * dry, core = readGain * std::cos (0.5 * acoustics::pi * bed);
                for (int c = 0; c < ch; ++c)
                {
                    double y = plainGain > 0.0 ? plainGain * at (c, plain) : 0.0;
                    if (reading) y += core * take (body, c, slot, narrow, ch);
                    if (presentGain > 0.0) y += presentGain * lately[(size_t) c][(size_t) ((tick - latency()) & (2 * n - 1))];
                    sum[(size_t) c] = y;
                }
                if (reading) for (int c = 0; c < chans; ++c) body.ola[(size_t) c][(size_t) slot] = 0.0;
                if (legsGain > 0.0) addLegs (ch, slot);
                irradiate (ch, doseEach);
                for (int c = 0; c < ch; ++c) io[c][i] = sum[(size_t) c];

                // ===== the place moves on
                const double step = recording ? 1.0 : 0.0;
                if (reading && ! leaving) place = juce::jmin ((double) presentPlace() + step, place + pace);
                plain = reading && ! leaving && readGain >= 1.0 ? (std::int64_t) std::llround (place) : juce::jmin (presentPlace() + (std::int64_t) step, plain + 1);
                ++tick;
                if ((tick & 63) == 0) mindMemory();
            }
        }

    private:
        //==============================================================================
        /** Two frames of the memory, what leaves of them, and where it is added up. */
        struct Reader
        {
            std::vector<std::vector<cd>> before, after, out;        // a frame, the frame a quarter later, and that one turned: per channel
            std::vector<std::vector<double>> ola;
            std::vector<double> gain, strength, crest;              // a bin's; a peak's, all its bins; and the top of it, by which they are ordered
            std::vector<int> peak, edge, order;                     // where the peaks are, where each one's bins begin, and the strongest first
            std::int64_t place = never;
            int peaks = 0;
            double whole = 0.0, makeup = 1.0;
            bool begins = true, first = false;                      // its first frame is not turned; its first follows the memory itself
            std::int64_t firstPlace = never;
            std::vector<std::vector<double>> next;                  // the frame being made, per channel

            /** The making of a frame, a piece at a time. */
            struct Work { enum Stage { idle, out0, earlier, later, turn, back, ready } stage = idle; int c = 0, wait = 0, gap = 1; std::int64_t from = 0; double keep = 1.0, home = 0.0, least = 0.0; bool glides = false; } job;

            void prepare (int channels, int bins, int n)
            {
                for (auto* s : { &before, &after, &out }) s->assign ((size_t) channels, std::vector<cd> ((size_t) bins));
                ola.assign ((size_t) channels, std::vector<double> ((size_t) n, 0.0));
                next.assign ((size_t) channels, std::vector<double> ((size_t) n, 0.0));
                gain.assign ((size_t) bins, 1.0);
                strength.assign ((size_t) bins, 0.0); crest.assign ((size_t) bins, 0.0); peak.assign ((size_t) bins, 0); edge.assign ((size_t) bins + 1, 0); order.assign ((size_t) bins, 0);
            }
            void silence() { for (auto& o : ola) std::fill (o.begin(), o.end(), 0.0); begin(); }
            void begin() { place = never; begins = true; first = false; job = {}; peaks = 0; makeup = 1.0; std::fill (gain.begin(), gain.end(), 1.0); }
        };
        struct Leg
        {
            Reader sound;
            bool there = false, inAir = false, catches = false, ready = false, stands = false, lifts = false;
            int rounds = 0;
            double t = 0.0, lift = 0.0, level = 1.0, attack = 1.0, fall = 1.0, liftStep = 1.0, now = 0.0;
            void clear() { sound.silence(); there = inAir = catches = ready = stands = lifts = false; rounds = 0; t = lift = now = 0.0; }
        };
        /** One hit of the radiation. */
        struct Hit { int at = 0, length = 0, edge = 1; int side = 2; bool hole = false, backwards = false; std::int64_t from = 0; };

        static constexpr std::int64_t never = std::numeric_limits<std::int64_t>::min();
        static constexpr int settleHops = 14;           // nine to turn the partials home, and five until only such frames are heard

        Controls ctl;
        double rate = 48000.0;
        int chans = 2, n = 4096, hop = 1024, lead = 256, bins = 2049;
        std::unique_ptr<acoustics::Fft> fft;
        std::vector<double> window, taper, frameIn, power, sum;
        std::vector<cd> shaped;

        std::vector<std::vector<double>> memory, lately;
        std::int64_t cap = 1, reach = 0, written = 0, tick = 0;
        bool recording = true; int fadeIn = 0, heard = 0;        // heard: samples since the first sound

        Reader body;
        std::array<Leg, legs> leg;
        double sleep = 0.0, dry = 0.0, pace = 1.0, place = 0.0, readGain = 0.0, plainGain = 1.0, presentGain = 0.0, hurry = 0.0, bed = 0.0, legsGain = 0.0, swing = 0.1;
        std::int64_t plain = 0, sinceStart = 0;
        bool wasAsleep = false, leaving = false, reading = false, walking = false, walkedYet = false;
        int settled = 0;
        double roundAt = 0.0;

        double fast = 0.0, slow = 0.0;
        std::int64_t lastOnset = 0; std::array<std::int64_t, 64> onsets {}; int onsetAt = 0;

        Hit hit; double budget = 1.0; int hits = 0; std::uint64_t seed = 1;

        //==============================================================================
        static double eased (double x) noexcept { return x * x * (3.0 - 2.0 * x); }
        static double towards (double from, double to, double by) noexcept { return from < to ? juce::jmin (to, from + by) : juce::jmax (to, from - by); }
        double random() noexcept
        {
            seed += 0x9E3779B97F4A7C15ull;
            auto z = seed; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; z ^= z >> 31;
            return (double) (z >> 11) * 0x1.0p-53;
        }
        /** It does not fall asleep in the silence before a song: it waits until a frame of the first sound is there to hold. */
        int wakeful() const noexcept { return latency() + latency() / 2; }
        double exponential() noexcept { return -std::log (1.0 - random()); }

        std::int64_t presentPlace() const noexcept { return written - 1 - (std::int64_t) latency(); }
        double lagNow() const noexcept { return juce::jmax (0.0, (double) presentPlace() - (reading ? place : (double) plain)); }
        double at (int c, std::int64_t k) const noexcept { return k < 0 || k >= written ? 0.0 : memory[(size_t) c][(size_t) (k % cap)]; }

        //==============================================================================
        /** One sample in: into the memory, unless it is full, and an ear kept on where hits begin. */
        void take (double* const* io, int ch, int i, double quick, double steady) noexcept
        {
            double e = 0.0;
            for (int c = 0; c < ch; ++c) { const double x = io[c][i]; lately[(size_t) c][(size_t) (tick & (2 * n - 1))] = x; e += x * x; }
            fast += (e - fast) * quick;
            if (recording)
            {
                const double k = fadeIn > 0 ? 1.0 - (double) fadeIn-- / 256.0 : 1.0;
                const auto slot = (size_t) (written % cap);
                for (int c = 0; c < ch; ++c) memory[(size_t) c][slot] = io[c][i] * k;
                if (fast > 6.0 * slow + 1.0e-7 && written - lastOnset > (std::int64_t) (0.040 * rate)) { lastOnset = written; onsets[(size_t) onsetAt] = written; onsetAt = (onsetAt + 1) & 63; }
                ++written;
            }
            slow += (e - slow) * steady;
            if (heard > 0 || e > 1.0e-9) heard = juce::jmin (heard + 1, 1 << 24);
        }

        /** The memory takes no more when the next sample would be written over what may still be needed. */
        void mindMemory() noexcept
        {
            const auto lowest = leaving || ! reading ? plain : juce::jmin (plain, (std::int64_t) std::floor (place));
            const auto room = cap - (written - (lowest - reach));
            if (recording && room < 256)
            {
                recording = false;
                for (int k = 0; k < 256; ++k) { const auto q = written - 1 - k; if (q >= 0) for (auto& m : memory) m[(size_t) (q % cap)] *= (double) k / 256.0; }
            }
            else if (! recording && room > (std::int64_t) (0.5 * rate)) { recording = true; fadeIn = 256; }
        }

        bool onsetIn (std::int64_t from, std::int64_t to) const noexcept { for (auto o : onsets) if (o >= from && o < to) return true; return false; }

        //==============================================================================
        void fallAsleep()
        {
            if (leaving) { leaving = false; place = (double) presentPlace(); plain = presentPlace(); }      // it had not gone yet: it stops at the present, out of the moment it still holds
            walkedYet = false;
        }
        void awake() { if (ctl.wake == inThePresent && reading) leave(); }
        void jumpToPresent()
        {
            if (! reading) { startReading(); readGain = 1.0; plainGain = 0.0; }
            sleep = 1.0;
            leave();
        }
        /** The moment held fades while the present comes up. */
        void leave()
        {
            leaving = true;
            if (! recording)            // what is playing now, into the memory: from here it runs on without a gap
            {
                const int back = latency() + hop;
                for (int k = back; k >= 0; --k, ++written)
                    for (int c = 0; c < chans; ++c) memory[(size_t) c][(size_t) (written % cap)] = lately[(size_t) c][(size_t) ((tick - k) & (2 * n - 1))];
                recording = true; fadeIn = 0;
            }
            plain = presentPlace(); plainGain = 0.0;
        }

        /** The reader takes over from the memory without a seam: the frames that would have begun before now, and the one that
            begins now, are the memory itself through their windows. The first of its own comes a quarter of a frame later. */
        void startReading()
        {
            reading = true; sinceStart = 0; settled = 0;
            place = (double) plain;
            body.silence();
            body.begins = false; body.first = true; body.firstPlace = plain;
            for (int c = 0; c < chans; ++c)
            {
                const auto& m = memory[(size_t) c]; auto& o = body.ola[(size_t) c];
                std::int64_t k = plain; int j = 0;
                for (; j < n && k < 0; ++j, ++k) {}
                for (auto slot = (size_t) (j < n ? k % cap : 0); j < n && k < written; ++j, ++k) { o[(size_t) ((tick + j) & (n - 1))] = taper[(size_t) j] * m[slot]; if (++slot == (size_t) cap) slot = 0; }
            }
        }

        /** How many partials there is water for. */
        double kept() const noexcept { return dry <= 0.0 ? 1.0e9 : juce::jmax (1.0, ctl.partials) + 520.0 * std::pow (1.0 - dry, 2.6); }

        //==============================================================================
        void transform (int c, std::int64_t from, std::vector<cd>& out)
        {
            const auto& m = memory[(size_t) c];
            std::int64_t k = from;
            int i = 0;
            for (; i < n && k < 0; ++i, ++k) frameIn[(size_t) i] = 0.0;
            for (auto slot = (size_t) (i < n ? k % cap : 0); i < n; ++i, ++k)
            {
                frameIn[(size_t) i] = k < written ? m[slot] * window[(size_t) i] : 0.0;
                if (++slot == (size_t) cap) slot = 0;
            }
            fft->forward (frameIn.data(), out.data());
        }

        /** A frame to be made: the place's own, its partials turned on from where the last frame left them. `home` takes that
            share of the turn away, until they are the memory's own; `least` is kept of every partial. Its work (two
            transforms a channel in, one out, and the peaks) is done a piece at a time over the next `over` samples. */
        void start (Reader& r, std::int64_t from, double keep, double home, double least, bool glides, int over)
        {
            using W = typename Reader::Work;
            auto& j = r.job;
            j = {}; j.from = from; j.keep = keep; j.home = home; j.least = least; j.glides = glides;
            j.stage = r.first ? W::out0 : W::earlier;
            if (! r.first) arrive (r);
            const int pieces = (r.first ? chans : 0) + (j.stage == W::turn ? 0 : 2 * chans) + 1 + chans;
            j.gap = juce::jmax (1, over / (pieces + 1)); j.wait = 1;
        }
        /** At the frames in: none to read if the place has not moved; one if it has moved by just a quarter of a frame. */
        void arrive (Reader& r) noexcept
        {
            using W = typename Reader::Work;
            auto& j = r.job; j.c = 0;
            if (r.place == j.from) j.stage = W::turn;
            else if (r.place != never && j.from - hop == r.place) { std::swap (r.before, r.after); j.stage = W::later; }
            else j.stage = W::earlier;
        }
        void work (Reader& r) { if (r.job.stage != Reader::Work::idle && r.job.stage != Reader::Work::ready && --r.job.wait <= 0) { piece (r); r.job.wait = r.job.gap; } }
        void piece (Reader& r)
        {
            using W = typename Reader::Work;
            auto& j = r.job; const auto c = (size_t) j.c;
            switch (j.stage)
            {
                case W::out0:    transform (j.c, r.firstPlace, r.out[c]); if (++j.c == chans) { r.first = false; arrive (r); } break;
                case W::earlier: transform (j.c, j.from - hop, r.before[c]); if (++j.c == chans) { j.c = 0; j.stage = W::later; } break;
                case W::later:   transform (j.c, j.from, r.after[c]); if (++j.c == chans) { j.c = 0; j.stage = W::turn; } break;
                case W::turn:    analyse (r); turn (r); j.stage = W::back; break;
                case W::back:
                {
                    const auto* o = r.out[c].data(); auto* to = r.next[c].data();
                    for (int b = 0; b < bins; ++b) shaped[(size_t) b] = o[b] * r.gain[(size_t) b];
                    fft->inverse (shaped.data(), to);
                    const double k = r.makeup / 1.5;
                    for (int i = 0; i < n; ++i) to[i] *= k * window[(size_t) i];
                    if (++j.c == chans) j.stage = W::ready;
                    break;
                }
                case W::ready: case W::idle: break;
            }
        }
        /** The frame begins at the sample now being played: what is left of its work, and it is added. */
        void finish (Reader& r)
        {
            using W = typename Reader::Work;
            if (r.job.stage == W::idle) return;
            while (r.job.stage != W::ready) piece (r);
            const int slot = (int) (tick & (n - 1));
            for (int c = 0; c < chans; ++c)
            {
                const auto* f = r.next[(size_t) c].data(); auto* o = r.ola[(size_t) c].data();
                for (int i = 0; i < n - slot; ++i) o[slot + i] += f[i];
                for (int i = n - slot; i < n; ++i) o[i - (n - slot)] += f[i];
            }
            r.job.stage = W::idle;
        }

        /** Finds the peaks in the later frame and orders them. */
        void analyse (Reader& r)
        {
            if (r.place == r.job.from) return;
            r.place = r.job.from;

            std::fill (power.begin(), power.end(), 0.0);
            for (int c = 0; c < chans; ++c) { const auto* a = r.after[(size_t) c].data(); for (int b = 0; b < bins; ++b) power[(size_t) b] += std::norm (a[b]); }
            r.peaks = 0; r.whole = 0.0;
            for (int b = 0; b < bins; ++b)
            {
                const double p = power[(size_t) b];
                r.whole += p;
                if (p <= 1.0e-26) continue;
                auto over = [&] (int o) { return o < 0 || o >= bins || p > power[(size_t) o] || (p == power[(size_t) o] && o > b); };
                if (over (b - 1) && over (b + 1) && over (b - 2) && over (b + 2)) r.peak[(size_t) r.peaks++] = b;
            }
            // each peak has the bins as far as the lowest one between it and the next
            for (int k = 0; k < r.peaks; ++k)
            {
                if (k == 0) { r.edge[0] = 0; continue; }
                int low = r.peak[(size_t) k - 1] + 1;
                for (int b = low; b < r.peak[(size_t) k]; ++b) if (power[(size_t) b] < power[(size_t) low]) low = b;
                r.edge[(size_t) k] = low;
            }
            r.edge[(size_t) r.peaks] = bins;
            for (int k = 0; k < r.peaks; ++k)
            {
                double s = 0.0;
                for (int b = r.edge[(size_t) k]; b < r.edge[(size_t) k + 1]; ++b) s += power[(size_t) b];
                r.strength[(size_t) k] = s;
                double top = 0.0;                                       // (its three middle bins: the skirts are a neighbour's as much as its own)
                for (int b = juce::jmax (0, r.peak[(size_t) k] - 1); b <= juce::jmin (bins - 1, r.peak[(size_t) k] + 1); ++b) top += power[(size_t) b];
                r.crest[(size_t) k] = top;
                r.order[(size_t) k] = k;
            }
            // one that was kept keeps its place over an equal: they do not flicker
            std::sort (r.order.begin(), r.order.begin() + r.peaks, [&] (int a, int b)
            {
                const double x = r.crest[(size_t) a] * (1.0 + 0.4 * r.gain[(size_t) r.peak[(size_t) a]]), y = r.crest[(size_t) b] * (1.0 + 0.4 * r.gain[(size_t) r.peak[(size_t) b]]);
                return x != y ? x > y : a < b;
            });
        }

        void turn (Reader& r)
        {
            const double keep = r.job.keep, home = r.job.home, least = r.job.least; const bool glides = r.job.glides;
            if (r.begins || r.peaks == 0) for (int c = 0; c < chans; ++c) r.out[(size_t) c] = r.after[(size_t) c];
            else
                for (int k = 0; k < r.peaks; ++k)
                {
                    const int b0 = r.peak[(size_t) k];
                    cd turn (0.0, 0.0);
                    for (int c = 0; c < chans; ++c) turn += r.out[(size_t) c][(size_t) b0] * std::conj (r.before[(size_t) c][(size_t) b0]);
                    double m = std::abs (turn);
                    turn = m > 1.0e-30 ? turn / m : cd (1.0, 0.0);
                    if (home > 0.0) turn = home >= 1.0 ? cd (1.0, 0.0) : std::polar (1.0, std::arg (turn) * (1.0 - home));
                    for (int c = 0; c < chans; ++c)
                    {
                        const auto* a = r.after[(size_t) c].data(); auto* o = r.out[(size_t) c].data();
                        for (int b = r.edge[(size_t) k]; b < r.edge[(size_t) k + 1]; ++b) o[b] = cd (a[b].real() * turn.real() - a[b].imag() * turn.imag(), a[b].real() * turn.imag() + a[b].imag() * turn.real());
                    }
                }

            // the partials there is water for, each let in or out over a few frames
            double held = 0.0;
            for (int q = 0; q < r.peaks; ++q)
            {
                const int k = r.order[(size_t) q];
                const double to = juce::jmax (least, juce::jlimit (0.0, 1.0, keep - (double) q));
                const double was = r.gain[(size_t) r.peak[(size_t) k]], is = glides && ! (r.begins && keep > 1.0e8) ? was + (to - was) * 0.55 : to;
                const double g = std::abs (is - to) < 1.0e-6 ? to : is;
                for (int b = r.edge[(size_t) k]; b < r.edge[(size_t) k + 1]; ++b) r.gain[(size_t) b] = g;
                held += g * g * r.strength[(size_t) k];
            }
            const double lift = held > 0.0 && keep < 1.0e8 ? juce::jmin (1.3, std::pow (r.whole / held, 0.25)) : 1.0;
            r.makeup = glides && ! r.begins ? r.makeup + (lift - r.makeup) * 0.4 : (glides ? 1.0 : lift);
            if (std::abs (r.makeup - lift) < 1.0e-9) r.makeup = lift;

            r.begins = false;
        }

        /** A reader's sample, its sides drawn in (channels in pairs, left and right). */
        double take (const Reader& r, int c, int slot, double narrow, int ch) const noexcept
        {
            const double x = r.ola[(size_t) c][(size_t) slot];
            const int other = c ^ 1;
            if (other >= ch) return x;
            const double y = r.ola[(size_t) other][(size_t) slot];
            return 0.5 * (x + y) + 0.5 * (x - y) * narrow;
        }

        //==============================================================================
        /** The eight legs: which are in the air, which land, and what each will stand on next. */
        void walk (bool wants, double perSample, double inAir, double roundS)
        {
            roundAt += perSample;
            const bool goes = ctl.walks && wants && ! leaving && sleep >= 1.0;
            if (goes && ! walking) { walking = true; if (legsGain <= 0.0) for (auto& l : leg) l.clear(); }
            if (! goes) walking = false;
            if (walking) legsGain = 1.0;
            else if (legsGain > 0.0)
            {
                legsGain = juce::jmax (0.0, legsGain - 1000.0 / (juce::jlimit (20.0, 200.0, ctl.reviveMs) * rate));
                if (legsGain <= 0.0) for (auto& l : leg) l.clear();
            }
            bed = walking ? (walkedYet ? juce::jmin (1.0, bed + perSample) : bed) : juce::jmin (bed, legsGain);
            if (legsGain <= 0.0) return;

            for (int k = 0; k < legs; ++k)
            {
                auto& l = leg[(size_t) k];
                const int side = k & 1, pair = k >> 1;
                double phase = roundAt - landsAt (side, pair);
                phase -= std::floor (phase);
                const bool air = phase >= 1.0 - inAir;
                if (air && ! l.inAir) { l.catches = walking; if (l.stands) { l.stands = false; l.lifts = true; l.lift = 1.0; } }
                if (! air && l.inAir && l.ready && walking) land (l, roundS, inAir);
                l.inAir = air;
                if (l.lifts) { l.lift -= l.liftStep; if (l.lift <= 0.0) { l.lifts = false; l.lift = 0.0; } }

                const int into = (int) ((tick + (std::int64_t) k * hop / legs) % hop), over = hop / legs;           // each leg's work at a time of its own
                if (into == over) finish (l.sound);
                if (into == 0)
                {
                    if (l.catches)
                    {
                        // where the foot goes: the rear foot's next place is where the one before it stood. Four places along the stride, the right side's halfway between the left's
                        double u = (double) (3 - pair) * 0.25 + (double) side * 0.125 + (double) (l.rounds & 3) * 0.25;
                        u -= std::floor (u);
                        const auto from = (std::int64_t) std::llround (place - juce::jlimit (0.0, longestStride, ctl.strideMs * 0.001) * rate * (1.0 - u));
                        l.sound.begin();
                        start (l.sound, from, kept(), 0.0, 0.0, false, over);
                        ++l.rounds; l.catches = false; l.ready = true; l.there = true;
                    }
                    else if (l.there) start (l.sound, l.sound.place, kept(), 0.0, 0.0, false, over);
                }
                work (l.sound);
            }
        }
        void land (Leg& l, double roundS, double inAir)
        {
            const double g = juce::jlimit (0.0, 1.0, ctl.ground), stance = roundS * (1.0 - inAir);
            const double falls = 0.030 * std::pow (400.0, g);                                   // seconds for the grain to die away: 30 ms to 12 s
            l.t = 0.0; l.stands = true; l.lifts = false; l.lift = 1.0;
            l.attack = rate * (0.003 + 0.067 * g * g);
            l.fall = std::exp (-1.0 / (falls * rate));
            l.liftStep = 1.0 / (rate * (0.006 + 0.034 * g));
            // eight that overlap are as loud together as the sound they hold
            const double each = 0.5 * falls * (1.0 - std::exp (-2.0 * stance / falls)) / roundS;
            l.level = 1.0 / std::sqrt (juce::jmax (1.0, (double) legs * each * 0.62));
            l.now = 1.0; walkedYet = true;
        }
        void addLegs (int ch, int slot) noexcept
        {
            for (int k = 0; k < legs; ++k)
            {
                auto& l = leg[(size_t) k];
                if (! l.there) continue;
                double e = 0.0;
                if (l.stands || l.lifts)
                {
                    const double up = l.t < l.attack ? 0.5 - 0.5 * std::cos (acoustics::pi * l.t / l.attack) : 1.0;
                    e = up * l.now * (l.lifts ? eased (l.lift) : 1.0) * l.level * legsGain;
                    l.t += 1.0; l.now *= l.fall;
                }
                const int side = k & 1;
                for (int c = 0; c < ch; ++c)
                {
                    if (e > 0.0) sum[(size_t) c] += e * (ch == 1 ? 1.0 : ((c & 1) == side ? 1.28 : 0.10)) * take (l.sound, c, slot, 0.6, ch);
                }
                for (int c = 0; c < chans; ++c) l.sound.ola[(size_t) c][(size_t) slot] = 0.0;
            }
        }

        //==============================================================================
        /** The radiation: at moments no one can tell, a hole, or a scrap of what was heard before. */
        void irradiate (int ch, double doseEach) noexcept
        {
            if (hit.at >= hit.length)
            {
                if (doseEach <= 0.0) return;
                budget -= doseEach;
                if (budget > 0.0) return;
                budget = exponential();
                strike();
                if (hit.length <= 0) return;
            }
            const double t = (double) hit.at, left = (double) (hit.length - 1 - hit.at), e = juce::jmin (1.0, juce::jmin (t, left) / (double) hit.edge), in = eased (e);
            for (int c = 0; c < ch; ++c)
            {
                if (hit.side < 2 && ch > 1 && (c & 1) != hit.side) continue;
                const double scrap = hit.hole ? 0.0 : 0.85 * at (c, hit.backwards ? hit.from + hit.length - 1 - hit.at : hit.from + hit.at);
                sum[(size_t) c] = sum[(size_t) c] * (1.0 - in) + scrap * in;
            }
            ++hit.at;
        }
        void strike() noexcept
        {
            hit = {};
            const double long_ = random(), kind = random(), where = random(), which = random();
            const auto now = reading && ! leaving ? (std::int64_t) std::floor (place) : plain;
            auto length = (std::int64_t) (rate * 0.006 * std::pow (12.0, long_));                    // 6 to 72 ms
            if (ctl.shield > 0.0 && pace > 0.5)
            {
                const auto guard = (std::int64_t) (ctl.shield * 0.2 * rate), lead = (std::int64_t) (0.002 * rate);
                for (auto o : onsets)
                {
                    if (now >= o - lead && now < o + guard) return;
                    if (o - lead > now) length = juce::jmin (length, o - lead - now);
                }
                if (length < (std::int64_t) (0.003 * rate)) return;
            }
            hit.length = (int) length; hit.edge = (int) juce::jmax (1.0, 0.0015 * rate);
            hit.hole = kind < 0.35; hit.backwards = kind > 0.70;
            hit.side = which < 0.4 ? 2 : (which < 0.7 ? 0 : 1);
            hit.from = now - (std::int64_t) (rate * (0.080 + 0.8 * where));
            ++hits;
        }
    };
}

// Included by EngineSelfTest.cpp. Group 275: Milnesium, a tardigrade: the sound that stops, is held, and comes back.
//
//   What is held, each against a number:
//     the null        full of water and no radiation: what leaves is what came in, to the bit
//     drying          less water keeps fewer partials, the strongest first, and draws the sound in; time runs on
//     the tun         at the bottom time stops: one moment is held, at its own pitch and level, for as long as you like
//     the drop        it carries on from the exact place it stopped, even after a sleep longer than its memory; then it
//                     stays late, catches up at its own pitch, or wakes in the present: each to the bit in the end
//     the walk        six footfalls a round, left and right in turn, even in time, free or on the song's grid; a faster walk
//                     shortens the stance and never the swing
//     the ground      hard: separate grains; soft: one unbroken sound
//     radiation       pits the sound, more of it as it is turned up; the shield keeps every attack as it was
//     dry spells      asleep and awake on the beats of the song
//     and             no click, the latency reported, 32-bit against 64-bit, reset, block size, channels, silence, every control moved
//
// Written with the effect, before its first run; fxt and newfx are M11Tests.inc's and M22Tests.inc's helpers.

#include "../src/fx/MilnesiumDsp.h"
#include "../src/fx/FxProcessors.h"

namespace milnesiumtest
{
    using namespace fxt;
    namespace mn = tonkori::fx::milnesium;
    static constexpr double rate = 48000.0;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("fx.milnesium"); }
    inline double eased (double x) { return x * x * (3.0 - 2.0 * x); }
    inline double db (double ratio) { return 20.0 * std::log10 (juce::jmax (1.0e-30, ratio)); }

    /** A song's position, moved on by whoever runs the blocks. */
    struct Song : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0; bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i;
            i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return i;
        }
    };

    /** One run in 64-bit, with something done at chosen moments (rounded to the block they fall in). */
    inline juce::AudioBuffer<double> play (fx::Processor& p, const juce::AudioBuffer<double>& in, std::vector<std::pair<double, std::function<void()>>> acts = {}, int block = 256, Song* song = nullptr, double r = rate)
    {
        const int ch = in.getNumChannels(), n = in.getNumSamples();
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = juce::AudioChannelSet::canonicalChannelSet (ch);
        p.setBusesLayout (layout);
        p.setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        p.setRateAndBufferSizeDetails (r, block);
        p.setPlayHead (song);
        p.prepareToPlay (r, block);
        juce::AudioBuffer<double> out (ch, n), io (juce::jmax (ch, p.getTotalNumInputChannels()), block);
        juce::MidiBuffer midi;
        size_t next = 0;
        for (int s = 0; s < n; s += block)
        {
            while (next < acts.size() && acts[next].first * r <= s) acts[next++].second();
            const int len = juce::jmin (block, n - s);
            juce::AudioBuffer<double> view (io.getArrayOfWritePointers(), io.getNumChannels(), len);
            view.clear();
            for (int c = 0; c < ch; ++c) view.copyFrom (c, 0, in, c, s, len);
            p.processBlock (view, midi);
            for (int c = 0; c < ch; ++c) out.copyFrom (c, s, view, c, 0, len);
            if (song != nullptr && song->playing) song->ppq += len / r * song->bpm / 60.0;
        }
        p.setPlayHead (nullptr);
        return out;
    }

    inline juce::AudioBuffer<double> tones (double seconds, std::vector<std::pair<double, double>> parts, int ch = 2, double r = rate)
    {
        juce::AudioBuffer<double> b (ch, (int) (seconds * r));
        b.clear();
        for (size_t k = 0; k < parts.size(); ++k)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double v = parts[k].second * std::sin (2.0 * fd::pi * parts[k].first * i / r + 0.7 * (double) k * (double) k);
                for (int c = 0; c < ch; ++c) b.addSample (c, i, v);
            }
        return b;
    }

    /** Notes one after the other, `each` seconds long, every one its own pitch. */
    inline double noteHz (int k) { return 330.0 * std::pow (2.0, (double) (k % 40) / 13.0); }
    inline juce::AudioBuffer<double> notes (double seconds, double each = 0.25, double level = 0.4)
    {
        juce::AudioBuffer<double> b (2, (int) (seconds * rate));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / rate; const int k = (int) (t / each); const double u = t - k * each;
            const double edge = juce::jlimit (0.0, 1.0, juce::jmin (u, each - u) / 0.008);
            const double v = level * (0.5 - 0.5 * std::cos (fd::pi * edge)) * std::sin (2.0 * fd::pi * noteHz (k) * u);
            b.setSample (0, i, v); b.setSample (1, i, 0.8 * v);
        }
        return b;
    }

    inline juce::AudioBuffer<double> drums (double seconds, double everyMs, double level, int ch = 2, double firstMs = 100.0)
    {
        juce::AudioBuffer<double> b (ch, (int) (rate * seconds));
        b.clear();
        juce::Random g (275);
        const int every = (int) std::lround (everyMs * 0.001 * rate), first = (int) std::lround (firstMs * 0.001 * rate);
        for (int at = first; at < b.getNumSamples(); at += every)
            for (int i = 0; i < every && at + i < b.getNumSamples(); ++i)
            {
                const double t = i / rate, v = level * std::exp (-t / 0.030) * (0.6 * std::cos (2.0 * fd::pi * 180.0 * t) + 0.4 * (g.nextDouble() * 2.0 - 1.0));
                for (int c = 0; c < ch; ++c) b.setSample (c, at + i, v);
            }
        return b;
    }

    inline double rmsOf (const juce::AudioBuffer<double>& b, int ch, double from, double to)
    {
        const int a = juce::jmax (0, (int) (from * rate)), z = juce::jmin (b.getNumSamples(), (int) (to * rate));
        double s = 0.0;
        for (int i = a; i < z; ++i) s += b.getSample (ch, i) * b.getSample (ch, i);
        return std::sqrt (s / juce::jmax (1, z - a));
    }
    inline double peakOf (const juce::AudioBuffer<double>& b, int ch, double from, double to)
    {
        double m = 0.0;
        for (int i = juce::jmax (0, (int) (from * rate)); i < juce::jmin (b.getNumSamples(), (int) (to * rate)); ++i) m = juce::jmax (m, std::abs (b.getSample (ch, i)));
        return m;
    }

    /** The amplitude of one frequency over a stretch, through a Hann window (a sine of amplitude 1 reads 1). */
    inline double tone (const juce::AudioBuffer<double>& b, int ch, double from, double to, double hz)
    {
        const int a = (int) (from * rate), z = juce::jmin (b.getNumSamples(), (int) (to * rate));
        double re = 0.0, im = 0.0;
        for (int i = a; i < z; ++i)
        {
            const double w = 2.0 * fd::pi * hz * i / rate, x = b.getSample (ch, i) * (0.5 - 0.5 * std::cos (2.0 * fd::pi * (i - a) / (z - a)));
            re += x * std::cos (w); im += x * std::sin (w);
        }
        return 4.0 * std::sqrt (re * re + im * im) / juce::jmax (1, z - a);
    }
    /** Where the tone near a pitch is, in cents from it (the highest reading round it, found by halving). */
    inline double centsOff (const juce::AudioBuffer<double>& b, int ch, double from, double to, double hz, double reach = 40.0)
    {
        double lo = -reach, hi = reach;
        auto at = [&] (double c) { return tone (b, ch, from, to, hz * std::pow (2.0, c / 1200.0)); };
        double best = 0.0, most = -1.0;
        for (int k = 0; k <= 20; ++k) { const double c = lo + (hi - lo) * k / 20.0, v = at (c); if (v > most) { most = v; best = c; } }
        for (double step = reach / 10.0; step > 0.005; step *= 0.5)
            for (double c : { best - step, best + step }) if (const double v = at (c); v > most) { most = v; best = c; }
        return best;
    }
    /** Which of the notes is loudest over a stretch. */
    inline int noteAt (const juce::AudioBuffer<double>& b, double from, double to, int first, int last)
    {
        int best = -1; double most = 0.002;
        for (int k = first; k <= last; ++k) if (const double v = tone (b, 0, from, to, noteHz (k)); v > most) { most = v; best = k; }
        return best;
    }
    /** How far the output is from the input moved by so many samples, over a stretch: the largest difference. */
    inline double apart (const juce::AudioBuffer<double>& out, const juce::AudioBuffer<double>& in, int by, double from, double to)
    {
        double worst = 0.0;
        for (int c = 0; c < out.getNumChannels(); ++c)
            for (int i = (int) (from * rate); i < juce::jmin (out.getNumSamples(), (int) (to * rate)); ++i)
                worst = juce::jmax (worst, std::abs (out.getSample (c, i) - (i - by >= 0 ? in.getSample (c, i - by) : 0.0)));
        return worst;
    }
    inline mn::State state (fx::Processor& p) { mn::State s; milnesiumStateForTest (p, s); return s; }

    /** The moments a sound begins again after a quiet, on a channel: over `level`, having been under a tenth of it. */
    inline std::vector<double> starts (const juce::AudioBuffer<double>& b, int ch, double from, double to, double level)
    {
        std::vector<double> t; bool open = true; double env = 0.0;
        for (int i = (int) (from * rate); i < (int) (to * rate) && i < b.getNumSamples(); ++i)
        {
            env = juce::jmax (std::abs (b.getSample (ch, i)), env * 0.9985);
            if (open && env > level) { t.push_back (i / rate); open = false; }
            if (env < level * 0.25) open = true;
        }
        return t;
    }

    inline void tests()
    {
        auto probe = make();
        if (probe == nullptr) { check (false, "Milnesium: in the catalogue (fx.milnesium)"); return; }
        probe->setRateAndBufferSizeDetails (rate, 256);
        probe->prepareToPlay (rate, 256);
        const int L = probe->getLatencySamples();

        // ===== it is there, with its controls
        {
            juce::StringArray missing;
            for (auto* id : { "water", "dry", "revive", "wake", "spell", "spellPart", "partials", "present", "steps", "pace", "stride", "ground", "radiation", "shield" })
                if (probe->apvts.getParameter (id) == nullptr) missing.add (id);
            check (probe->info.name == "Milnesium" && probe->info.category == "Creative & Multi-FX" && missing.isEmpty() && probe->supportsDoublePrecisionProcessing(),
                   "Milnesium: in the catalogue under Creative & Multi-FX, a 64-bit processor with its 14 controls" + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
        }

        // ===== the null
        {
            auto in = drums (2.0, 250.0, 0.5);
            auto p = make();
            auto out = play (*p, in);
            const double worst = apart (out, in, L, 0.0, 2.0);
            check (worst == 0.0, "Milnesium: full of water, no radiation: the output is the input, to the bit, " + juce::String (L) + " samples later (the largest difference: " + juce::String (worst, 14) + ")");
        }

        // ===== the latency at each rate, and where an impulse leaves
        {
            juce::StringArray wrong;
            for (double r : { 44100.0, 48000.0, 96000.0, 192000.0 })
            {
                auto p = make();
                p->setRateAndBufferSizeDetails (r, 256);
                p->prepareToPlay (r, 256);
                const int lat = p->getLatencySamples();
                juce::AudioBuffer<double> in (2, lat + 4000);
                in.clear(); in.setSample (0, 1000, 0.5); in.setSample (1, 1000, 0.5);
                auto out = play (*p, in, {}, 256, nullptr, r);
                int at = -1;
                for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 0.25) { at = i; break; }
                if (at - 1000 != lat || lat > (int) (0.1 * r)) wrong.add (juce::String (r) + " Hz: says " + juce::String (lat) + ", an impulse takes " + juce::String (at - 1000));
            }
            check (wrong.isEmpty(), "Milnesium: the latency it reports is what an impulse takes, at 44.1, 48, 96 and 192 kHz, and under 100 ms" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== drying: fewer partials, the strongest first; time runs on
        {
            std::vector<std::pair<double, double>> parts;
            for (int k = 0; k < 40; ++k) parts.push_back ({ 600.0 * std::pow (1.085, (double) k), 0.05 * std::pow (0.95, (double) ((k * 17) % 40)) });      // their order of level is not their order of pitch
            auto in = tones (3.0, parts);
            juce::Array<int> kept; juce::StringArray wrong;
            for (float water : { 90.0f, 70.0f, 50.0f, 30.0f, 15.0f })
            {
                auto p = make();
                setP (*p, "water", water); setP (*p, "dry", 50.0f); setP (*p, "partials", 4.0f);
                auto out = play (*p, in);
                int n = 0; double weakestKept = 9.0, strongestLost = 0.0;
                for (auto& [hz, amp] : parts)
                {
                    const double v = tone (out, 0, 1.5, 2.9, hz);
                    if (v > amp * 0.7) { ++n; weakestKept = juce::jmin (weakestKept, amp); }
                    else if (v < amp * 0.1) strongestLost = juce::jmax (strongestLost, amp);
                }
                kept.add (n);
                if (weakestKept < strongestLost * 0.70) wrong.add (juce::String (water) + " %: one of " + juce::String (db (weakestKept), 1) + " dB kept and one of " + juce::String (db (strongestLost), 1) + " dB lost");
                if (state (*p).lag != 0.0 || state (*p).pace != 1.0) wrong.add (juce::String (water) + " %: time does not run on");
            }
            bool falling = kept[0] >= 36 && kept.getLast() >= 4 && kept.getLast() <= 12;
            for (int k = 1; k < kept.size(); ++k) falling = falling && kept[k] <= kept[k - 1];
            juce::String list; for (int n : kept) list << (list.isEmpty() ? "" : ", ") << n;
            check (falling && wrong.isEmpty(), "Milnesium: of 40 partials, " + list + " are left at 90, 70, 50, 30 and 15 % of water, the strongest, and time runs on" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== it draws in: the sides come down by 40 %
        {
            auto in = tones (4.0, { { 220.0, 0.2 } });
            for (int i = 0; i < in.getNumSamples(); ++i) { const double s = 0.1 * std::sin (2.0 * fd::pi * 1500.0 * i / rate); in.addSample (0, i, s); in.addSample (1, i, -s); }
            auto p = make();
            setP (*p, "partials", 40.0f); setP (*p, "dry", 200.0f);
            auto out = play (*p, in, { { 1.0, [&] { setP (*p, "water", 5.0f); } } });
            juce::AudioBuffer<double> side (1, out.getNumSamples());
            for (int i = 0; i < out.getNumSamples(); ++i) side.setSample (0, i, 0.5 * (out.getSample (0, i) - out.getSample (1, i)));
            const double before = tone (side, 0, 0.3, 0.9, 1500.0), after = tone (side, 0, 2.0, 3.9, 1500.0), mid = tone (out, 0, 2.0, 3.9, 220.0);
            check (std::abs (after / before / (mid / 0.2) - 0.6) < 0.03, "Milnesium: asleep it has drawn in: the sides are at " + juce::String (100.0 * after / before / (mid / 0.2), 1) + " % of what they were (60)");
        }

        // ===== the tun: held at its pitch and level for as long as you like
        {
            auto in = tones (3.0, { { 261.63, 0.2 }, { 329.63, 0.14 }, { 392.0, 0.1 }, { 1046.5, 0.05 } });
            juce::AudioBuffer<double> longer (2, (int) (40.0 * rate));
            longer.clear();
            for (int c = 0; c < 2; ++c) longer.copyFrom (c, 0, in, c, 0, in.getNumSamples());
            auto p = make();
            setP (*p, "dry", 300.0f); setP (*p, "partials", 60.0f);
            auto out = play (*p, longer, { { 2.0, [&] { setP (*p, "water", 5.0f); } } });
            juce::StringArray wrong; double worstCents = 0.0, worstLevel = 0.0, wander = 0.0;
            for (auto [hz, amp] : { std::pair<double, double> { 261.63, 0.2 }, { 329.63, 0.14 }, { 392.0, 0.1 }, { 1046.5, 0.05 } })
            {
                worstCents = juce::jmax (worstCents, std::abs (centsOff (out, 0, 6.0, 12.0, hz)));
                worstLevel = juce::jmax (worstLevel, std::abs (db (tone (out, 0, 6.0, 12.0, hz) / amp)));
                wander = juce::jmax (wander, std::abs (db (tone (out, 0, 6.0, 12.0, hz) / tone (out, 0, 33.0, 39.0, hz))));
            }
            check (worstCents < 0.2 && worstLevel < 0.5 && wander < 0.01 && state (*p).pace == 0.0,
                   "Milnesium: asleep, a chord is held after it has stopped: each note within " + juce::String (worstCents, 3) + " cents and " + juce::String (worstLevel, 2) + " dB of what it was, and " + juce::String (wander, 4) + " dB from itself half a minute later");

            setP (*p, "water", 100.0f); setP (*p, "partials", 1.0f); setP (*p, "wake", 2.0f);
            auto one = play (*p, longer, { { 2.0, [&] { setP (*p, "water", 5.0f); } } });
            const double first = tone (one, 0, 6.0, 12.0, 261.63), rest = juce::jmax (tone (one, 0, 6.0, 12.0, 329.63), tone (one, 0, 6.0, 12.0, 392.0), tone (one, 0, 6.0, 12.0, 1046.5));
            check (first > 0.15 && db (rest / first) < -60.0, "Milnesium: with one partial kept, only the strongest is left (the next is " + juce::String (db (rest / first), 1) + " dB under it)");
        }

        // ===== the drop: it carries on from where it stopped. Then it stays late, to the bit
        {
            auto in = notes (14.0);
            auto p = make();
            setP (*p, "dry", 60.0f); setP (*p, "revive", 100.0f); setP (*p, "wake", 0.0f); setP (*p, "partials", 200.0f);
            auto out = play (*p, in, { { 2.10, [&] { setP (*p, "water", 5.0f); } }, { 5.0, [&] { setP (*p, "water", 100.0f); } } });
            const double late = L / rate;
            const int held = noteAt (out, 3.0, 4.8, 0, 30);
            // which notes follow: read every note's length after it wakes
            juce::Array<int> follow;
            const double lag = state (*p).lag;                                                // seconds behind the present, now that it is awake
            for (int k = held + 1; k < held + 9; ++k) { const double mid = (k + 0.5) * 0.25 + lag + late; follow.add (noteAt (out, mid - 0.08, mid + 0.08, 0, 39)); }
            bool inOrder = true;
            for (int k = 0; k < follow.size(); ++k) inOrder = inOrder && follow[k] == held + 1 + k;
            const int by = L + juce::roundToInt (lag * rate);
            const double worst = apart (out, in, by, 7.0, 13.9);
            const int stoppedIn = (int) ((2.10 + 0.045 - late) / 0.25);
            check (std::abs (held - stoppedIn) <= 1 && inOrder && lag > 2.6 && lag < 3.2 && worst == 0.0,
                   "Milnesium: put to sleep in note " + juce::String (stoppedIn) + ", it holds note " + juce::String (held) + "; three seconds later a drop, and the notes follow on from there in order; staying late, it is then the input to the bit, "
                       + juce::String (lag, 2) + " s behind (the largest difference: " + juce::String (worst, 14) + ")");
        }

        // ===== it catches up, at its own pitch, and is the present again to the bit
        {
            auto in = notes (16.0, 0.5);
            auto p = make();
            setP (*p, "dry", 60.0f); setP (*p, "revive", 100.0f); setP (*p, "wake", 1.0f); setP (*p, "partials", 200.0f);
            double fastest = 0.0;
            std::vector<std::pair<double, std::function<void()>>> acts { { 2.1, [&] { setP (*p, "water", 5.0f); } }, { 4.1, [&] { setP (*p, "water", 100.0f); } } };
            for (int k = 0; k < 60; ++k) acts.push_back ({ 4.3 + 0.1 * k, [&] { fastest = juce::jmax (fastest, state (*p).pace); } });
            auto out = play (*p, in, acts);
            // while it hurries: the notes there are the song's notes, none sharp
            double sharp = 0.0; int read = 0;
            for (double t = 4.8; t < 7.2; t += 0.05)
            {
                const int k = noteAt (out, t, t + 0.20, 0, 39);
                if (k < 0 || tone (out, 0, t, t + 0.20, noteHz (k)) < 0.36) continue;           // (between two notes)
                ++read; sharp = juce::jmax (sharp, std::abs (centsOff (out, 0, t, t + 0.20, noteHz (k), 30.0)));
            }
            const double worst = apart (out, in, L, 11.0, 15.9);
            check (fastest > 1.45 && fastest <= 1.5001 && read > 6 && sharp < 4.0 && state (*p).lag == 0.0 && worst == 0.0,
                   "Milnesium: after two seconds asleep it makes up the time at " + juce::String (fastest, 2) + " times the speed, every note within " + juce::String (sharp, 1) + " cents (" + juce::String (read)
                       + " readings), and is then the input again, to the bit (the largest difference: " + juce::String (worst, 14) + ")");
        }

        // ===== it wakes in the present
        {
            auto in = notes (8.0);
            auto p = make();
            setP (*p, "dry", 60.0f); setP (*p, "revive", 400.0f); setP (*p, "wake", 2.0f);
            auto out = play (*p, in, { { 2.1, [&] { setP (*p, "water", 5.0f); } }, { 4.1, [&] { setP (*p, "water", 100.0f); } } });
            const double worst = apart (out, in, L, 4.6, 7.9), held = apart (out, in, L, 2.5, 4.0);
            check (worst == 0.0 && held > 0.1 && state (*p).lag == 0.0, "Milnesium: waking in the present, half a second after the drop it is the input again, to the bit (the largest difference: " + juce::String (worst, 14) + ")");
        }

        // ===== a sleep longer than its memory: the place it stopped is kept
        {
            auto in = notes (44.0, 0.5);
            auto p = make();
            setP (*p, "dry", 60.0f); setP (*p, "revive", 100.0f); setP (*p, "wake", 0.0f); setP (*p, "partials", 200.0f);
            auto out = play (*p, in, { { 2.1, [&] { setP (*p, "water", 5.0f); } }, { 34.1, [&] { setP (*p, "water", 100.0f); } } });
            const int held = noteAt (out, 20.0, 30.0, 0, 39);
            juce::Array<int> follow;
            for (double t = 34.4; t < 40.0; t += 0.1) { const int k = noteAt (out, t, t + 0.2, 0, 39); if (k >= 0 && (follow.isEmpty() || follow.getLast() != k)) follow.add (k); }
            bool inOrder = follow.size() >= 9;
            for (int k = 0; k < juce::jmin (9, follow.size()); ++k) inOrder = inOrder && std::abs (follow[k] - (held + k)) <= 1 && (k == 0 || follow[k] == follow[k - 1] + 1);
            juce::String list; for (int k : follow) list << (list.isEmpty() ? "" : " ") << k;
            check (held >= 3 && held <= 4 && inOrder, "Milnesium: asleep for 32 seconds in note " + juce::String (held) + ", it still carries on from there (the notes after it: " + list + ")");
        }

        // ===== put to sleep before there is anything to hear, it waits, and holds the first sound
        {
            auto in = tones (6.0, { { 440.0, 0.3 } });
            in.clear (0, (int) (2.0 * rate)); in.clear ((int) (3.0 * rate), in.getNumSamples() - (int) (3.0 * rate));
            juce::StringArray wrong;
            for (float dry : { 20.0f, 500.0f })
            {
                auto p = make();
                setP (*p, "water", 5.0f); setP (*p, "dry", dry); setP (*p, "partials", 100.0f);
                bool early = false;
                auto out = play (*p, in, { { 1.9, [&] { early = state (*p).asleep; } } });
                const double held = tone (out, 0, 4.0, 5.9, 440.0);
                if (early || held < 0.27) wrong.add ("dry " + juce::String (dry) + ": " + (early ? "asleep in the silence, " : "") + juce::String (held, 3) + " held of 0.3");
            }
            check (wrong.isEmpty(), "Milnesium: with its water out before the song begins it stays awake through the silence and holds the first sound it hears" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== how fast it dries and revives
        {
            juce::StringArray wrong;
            for (auto [dry, revive] : { std::pair<float, float> { 100.0f, 300.0f }, { 1000.0f, 2000.0f } })
            {
                auto p = make();
                setP (*p, "dry", dry); setP (*p, "revive", revive); setP (*p, "wake", 0.0f);
                double stopped = -1.0, going = -1.0, now = 0.0;
                std::vector<std::pair<double, std::function<void()>>> acts { { 1.0, [&] { setP (*p, "water", 5.0f); } } };
                for (int k = 1; k < 190; ++k) acts.push_back ({ 1.0 + 0.01 * k, [&, k] { now = 0.01 * k; if (stopped < 0.0 && state (*p).pace == 0.0) stopped = now; } });
                acts.push_back ({ 3.0, [&] { setP (*p, "water", 100.0f); } });
                for (int k = 1; k < 290; ++k) acts.push_back ({ 3.0 + 0.01 * k, [&, k] { now = 0.01 * k; if (going < 0.0 && state (*p).pace == 1.0) going = now; } });
                play (*p, tones (6.0, { { 500.0, 0.2 } }), acts, 64);
                if (std::abs (stopped - dry * 0.001) > 0.02) wrong.add ("dry " + juce::String (dry) + " ms took " + juce::String (stopped * 1000.0) + " ms");
                if (std::abs (going - revive * 0.001) > 0.02) wrong.add ("revive " + juce::String (revive) + " ms took " + juce::String (going * 1000.0) + " ms");
            }
            check (wrong.isEmpty(), "Milnesium: time stops after the drying time and runs again after the reviving time, within 20 ms" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== the walk: six footfalls a round, left and right in turn, even in time
        {
            auto in = tones (12.0, { { 700.0, 0.3 } });
            auto p = make();
            setP (*p, "dry", 100.0f); setP (*p, "steps", 1.0f); setP (*p, "pace", 3.0f); setP (*p, "ground", 0.0f);
            auto out = play (*p, in, { { 1.0, [&] { setP (*p, "water", 5.0f); } } });
            const double top = juce::jmax (peakOf (out, 0, 5.0, 11.0), peakOf (out, 1, 5.0, 11.0));
            auto l = starts (out, 0, 5.0, 11.5, top * 0.45), r = starts (out, 1, 5.0, 11.5, top * 0.45);
            std::vector<std::pair<double, char>> all;
            for (double t : l) all.push_back ({ t, 'L' });
            for (double t : r) all.push_back ({ t, 'R' });
            std::sort (all.begin(), all.end());
            double worst = 0.0; bool turns = all.size() > 14;
            for (size_t k = 1; k < all.size(); ++k) { worst = juce::jmax (worst, std::abs (all[k].first - all[k - 1].first - 1.0 / 3.0)); turns = turns && all[k].second != all[k - 1].second; }
            check (turns && worst < 0.004, "Milnesium: walking at 3 footfalls a second, " + juce::String ((int) all.size()) + " footfalls fall left and right in turn, a third of a second apart within " + juce::String (worst * 1000.0, 1) + " ms");
        }

        // ===== the order of the legs, from the animal: a wave from back to front, a third of a round apart; opposite legs half a round
        {
            bool wave = true;
            for (int side = 0; side < 2; ++side)
                for (int seg = 0; seg < 3; ++seg)
                {
                    const double ahead = mn::landsAt (side, seg), behind = mn::landsAt (side, seg + 1);     // seg 0 is the front pair, 3 the rear
                    wave = wave && std::abs (std::fmod (ahead - behind + 2.0, 1.0) - 1.0 / 3.0) < 1.0e-9;
                }
            for (int seg = 0; seg < 4; ++seg) wave = wave && std::abs (std::fmod (mn::landsAt (1, seg) - mn::landsAt (0, seg) + 2.0, 1.0) - 0.5) < 1.0e-9;
            mn::Engine e; e.prepare (rate, 2);
            const double slow = e.swingShare (4.0) * 4.0, mid = e.swingShare (1.0) * 1.0, quick = e.swingShare (0.4) * 0.4;     // rounds of 4, 1 and 0.4 s: the swing in seconds
            check (wave && std::abs (slow - mid) < 1.0e-9 && std::abs (mid - quick) < 1.0e-9 && slow > 0.08 && slow < 0.16,
                   "Milnesium: the legs step in a wave from back to front, each a third of a round after the one behind it, opposite legs half a round apart; the swing takes " + juce::String (juce::roundToInt (slow * 1000.0)) + " ms at any pace, so a faster walk only shortens the stance");
        }

        // ===== on the song's grid
        {
            auto in = tones (12.0, { { 700.0, 0.3 } });
            auto p = make();
            Song song; song.bpm = 100.0; song.ppq = 3.37;
            setP (*p, "dry", 100.0f); setP (*p, "steps", 4.0f); setP (*p, "ground", 0.0f);                       // an eighth note a footfall
            auto out = play (*p, in, { { 1.0, [&] { setP (*p, "water", 5.0f); } } }, 256, &song);
            const double top = juce::jmax (peakOf (out, 0, 5.0, 11.0), peakOf (out, 1, 5.0, 11.0));
            auto all = starts (out, 0, 5.0, 11.5, top * 0.3); { auto r = starts (out, 1, 5.0, 11.5, top * 0.3); all.insert (all.end(), r.begin(), r.end()); }
            double worst = 0.0;
            for (double t : all)
            {
                const double beats = 3.37 + (t - L / rate) * 100.0 / 60.0, eighths = beats * 2.0;               // what is heard now left the song a latency ago
                worst = juce::jmax (worst, std::abs (eighths - std::round (eighths)) * 0.3);
            }
            check (all.size() > 14 && worst < 0.006, "Milnesium: a footfall each 1/8 note at 100 BPM: " + juce::String ((int) all.size()) + " of them, each on the song's grid within " + juce::String (worst * 1000.0, 1) + " ms");
        }

        // ===== it walks over what it heard: with a long stride the feet find different notes
        {
            // notes a third apart, so a short footfall of one is not taken for its neighbour
            auto hz = [] (int k) { return 300.0 * std::pow (2.0, (double) k / 4.0); };
            juce::AudioBuffer<double> in (2, (int) (10.0 * rate));
            for (int i = 0; i < in.getNumSamples(); ++i)
            {
                const double t = i / rate; const int k = juce::jmin (18, (int) (t / 0.25)); const double u = std::fmod (t, 0.25), v = 0.4 * std::sin (2.0 * fd::pi * hz (k) * u) * eased (juce::jlimit (0.0, 1.0, juce::jmin (u, 0.25 - u) / 0.010));
                in.setSample (0, i, v); in.setSample (1, i, v);
            }
            auto p = make();
            setP (*p, "dry", 60.0f); setP (*p, "steps", 1.0f); setP (*p, "pace", 3.0f); setP (*p, "ground", 30.0f); setP (*p, "stride", 2000.0f); setP (*p, "partials", 100.0f);
            auto out = play (*p, in, { { 2.6, [&] { setP (*p, "water", 5.0f); } } });
            std::set<int> found;
            for (double t = 5.0; t < 9.8; t += 1.0 / 12.0)          // every note heard in each twelfth of a second, not only the loudest: two feet land together
            {
                double top = 0.0; std::array<double, 19> level {};
                for (int k = 0; k < 19; ++k) top = juce::jmax (top, level[(size_t) k] = tone (out, 0, t, t + 0.12, hz (k)));
                for (int k = 0; k < 19; ++k) if (top > 0.01 && level[(size_t) k] > top * 0.4) found.insert (k);
            }
            int last = found.empty() ? -1 : *found.rbegin(), first = found.empty() ? -1 : *found.begin();
            check (found.size() >= 6 && last <= 10 && first >= 1, "Milnesium: with a stride of 2 s the feet find " + juce::String ((int) found.size()) + " of the notes it had just heard (from note " + juce::String (first) + " to " + juce::String (last) + "), and none that came after");
        }

        // ===== the ground
        {
            auto in = tones (9.0, { { 700.0, 0.3 }, { 1130.0, 0.2 } });
            double low[2] {}, level[2] {};
            for (int soft = 0; soft < 2; ++soft)
            {
                auto p = make();
                setP (*p, "dry", 100.0f); setP (*p, "steps", 1.0f); setP (*p, "pace", 3.0f); setP (*p, "ground", soft ? 100.0f : 0.0f); setP (*p, "stride", 1000.0f);
                auto out = play (*p, in, { { 1.0, [&] { setP (*p, "water", 5.0f); } } });
                double least = 9.0, most = 0.0;
                for (double t = 4.0; t < 8.9; t += 0.02) { const double v = std::hypot (rmsOf (out, 0, t, t + 0.02), rmsOf (out, 1, t, t + 0.02)); least = juce::jmin (least, v); most = juce::jmax (most, v); }
                low[soft] = db (least / most); level[soft] = db (std::hypot (rmsOf (out, 0, 4.0, 8.9), rmsOf (out, 1, 4.0, 8.9)) / std::hypot (rmsOf (in, 0, 4.0, 8.9), rmsOf (in, 1, 4.0, 8.9)));
            }
            check (low[0] < -30.0 && low[1] > -16.0 && std::abs (level[1]) < 4.0, "Milnesium: on hard ground the steps are separate (" + juce::String (low[0], 1) + " dB between them); on soft ground they are one sound (" + juce::String (low[1], 1)
                       + " dB at its thinnest, " + juce::String (level[1], 1) + " dB from the level it had)");
        }

        // ===== the present over the sleeper
        {
            auto in = tones (6.0, { { 300.0, 0.2 } });
            for (int i = (int) (2.5 * rate); i < in.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.2 * std::sin (2.0 * fd::pi * 1700.0 * i / rate));
            auto run = [&] (float present) { auto p = make(); setP (*p, "present", present); setP (*p, "dry", 50.0f); return play (*p, in, { { 2.0, [&] { setP (*p, "water", 5.0f); } } }); };
            auto none = run (0.0f), all = run (100.0f);
            check (tone (none, 0, 3.5, 5.9, 1700.0) < 1.0e-6 && std::abs (db (tone (all, 0, 3.5, 5.9, 1700.0) / 0.2)) < 0.05 && tone (all, 0, 3.5, 5.9, 300.0) > 0.15,
                   "Milnesium: Present lets what plays now through over what is held: at 0 none of it, at 100 % all of it (" + juce::String (db (tone (all, 0, 3.5, 5.9, 1700.0) / 0.2), 3) + " dB)");
        }

        // ===== radiation and its shield
        {
            auto in = drums (12.0, 300.0, 0.5);
            juce::Array<double> hurt;
            for (float dose : { 0.0f, 25.0f, 60.0f, 100.0f })
            {
                auto p = make();
                setP (*p, "radiation", dose); setP (*p, "shield", 0.0f);
                auto out = play (*p, in);
                int n = 0, all = 0;
                for (int i = L + 4800; i < out.getNumSamples(); ++i) { ++all; if (out.getSample (0, i) != in.getSample (0, i - L) || out.getSample (1, i) != in.getSample (1, i - L)) ++n; }
                hurt.add (100.0 * n / all);
            }
            check (hurt[0] == 0.0 && hurt[1] > 0.3 && hurt[2] > hurt[1] * 1.5 && hurt[3] > hurt[2] * 1.3 && hurt[3] < 80.0,
                   "Milnesium: radiation changes " + juce::String (hurt[1], 1) + ", " + juce::String (hurt[2], 1) + " and " + juce::String (hurt[3], 1) + " % of the sound at 25, 60 and 100 %, and leaves the rest as it was, to the bit; at 0 it changes nothing");

            auto worst = [&] (float shield)
            {
                auto p = make();
                setP (*p, "radiation", 100.0f); setP (*p, "shield", shield);
                auto out = play (*p, in);
                double w = 0.0;
                for (double t = 0.1; t < 11.5; t += 0.3) w = juce::jmax (w, apart (out, in, L, t + L / rate, t + 0.10 + L / rate));      // each hit's first tenth of a second
                return w;
            };
            const double open = worst (0.0f), kept = worst (100.0f);
            check (open > 0.05 && kept == 0.0, "Milnesium: at full radiation the shield keeps the first tenth of a second of every hit as it was, to the bit; without it they are hurt (by " + juce::String (open, 2) + ")");
        }

        // ===== dry spells: asleep and awake on the song's beats
        {
            auto in = notes (10.0, 0.25);
            auto p = make();
            Song song; song.bpm = 120.0; song.ppq = 0.0;
            setP (*p, "water", 100.0f); setP (*p, "spell", 3.0f); setP (*p, "spellPart", 50.0f); setP (*p, "dry", 20.0f); setP (*p, "revive", 50.0f); setP (*p, "wake", 2.0f);       // every bar, its second half
            int wrong = 0, seen = 0;
            std::vector<std::pair<double, std::function<void()>>> acts;
            for (int k = 1; k < 190; ++k)
                acts.push_back ({ 0.05 * k + 0.012, [&, k]
                {
                    const double into = std::fmod (0.05 * k + 0.012 - L / rate + 2.0, 2.0);          // on the song as it is heard: a latency later
                    if (std::abs (into - 1.0) < 0.03 || into < 0.03 || into > 1.97) return;
                    ++seen; if (state (*p).asleep != (into > 1.0)) ++wrong;
                } });
            auto out = play (*p, in, acts, 128, &song);
            double awake = 0.0, asleep = 99.0;
            for (int bar = 1; bar < 4; ++bar) { awake = juce::jmax (awake, apart (out, in, L, 2.0 * bar + 0.10 + L / rate, 2.0 * bar + 0.95)); asleep = juce::jmin (asleep, apart (out, in, L, 2.0 * bar + 1.3 + L / rate, 2.0 * bar + 1.9)); }
            check (wrong == 0 && seen > 150 && awake == 0.0 && asleep > 0.05, "Milnesium: a dry spell in the second half of every bar: asleep there and only there (" + juce::String (seen) + " looks), and the first half of each bar is the input, to the bit");
        }

        // ===== no click, whatever it goes through
        {
            auto in = tones (9.0, { { 300.0, 0.4 } });
            auto rough = [] (const juce::AudioBuffer<double>& b, double from, double to)
            {
                double m = 0.0;
                for (int c = 0; c < 2; ++c) for (int i = (int) (from * rate); i < (int) (to * rate); ++i) m = juce::jmax (m, std::abs (b.getSample (c, i) - 3.0 * b.getSample (c, i - 1) + 3.0 * b.getSample (c, i - 2) - b.getSample (c, i - 3)));
                return m;
            };
            const double smooth = rough (in, 1.0, 8.0);
            juce::StringArray bad; double worst = 0.0;
            for (int wake = 0; wake < 3; ++wake)
                for (float dry : { 20.0f, 400.0f })
                {
                    auto p = make();
                    setP (*p, "dry", dry); setP (*p, "revive", dry * 2.0f); setP (*p, "wake", (float) wake);
                    auto out = play (*p, in, { { 1.0, [&] { setP (*p, "water", 5.0f); } }, { 3.0, [&] { setP (*p, "water", 100.0f); } }, { 5.0, [&] { setP (*p, "water", 50.0f); } }, { 6.0, [&] { setP (*p, "water", 5.0f); } }, { 6.3, [&] { setP (*p, "water", 100.0f); } } });
                    const double r = rough (out, 0.5, 8.9) / smooth;
                    worst = juce::jmax (worst, r);
                    if (r > 6.0) bad.add ("wake " + juce::String (wake) + ", dry " + juce::String (dry) + ": " + juce::String (r, 1));
                }
            check (bad.isEmpty(), "Milnesium: a steady tone put to sleep, revived, thinned, put to sleep and revived again has no click in it, whichever way it wakes (its sharpest bend is " + juce::String (worst, 2) + " times the tone's own; a step of -40 dB would be "
                       + juce::String (juce::roundToInt (0.01 * 0.4 * 3.0 / smooth)) + ")" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ") + ")"));
        }

        // ===== everything on, for what follows
        auto busy = []
        {
            auto p = make();
            setP (*p, "water", 60.0f); setP (*p, "spell", 2.0f); setP (*p, "spellPart", 60.0f); setP (*p, "dry", 80.0f); setP (*p, "revive", 200.0f); setP (*p, "wake", 1.0f); setP (*p, "partials", 90.0f);
            setP (*p, "present", 30.0f); setP (*p, "steps", 1.0f); setP (*p, "pace", 6.0f); setP (*p, "stride", 700.0f); setP (*p, "ground", 40.0f); setP (*p, "radiation", 50.0f); setP (*p, "shield", 40.0f);
            return p;
        };

        // ===== 32-bit against 64-bit, and whatever the block
        {
            auto in = drums (6.0, 170.0, 0.6);
            auto a = busy(), b = busy();
            auto wide = play (*a, in);
            juce::AudioBuffer<float> f (2, in.getNumSamples());
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) f.setSample (c, i, (float) in.getSample (c, i));
            juce::AudioBuffer<double> fd2 (2, in.getNumSamples());
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) fd2.setSample (c, i, (double) f.getSample (c, i));
            b->setProcessingPrecision (juce::AudioProcessor::singlePrecision);
            auto narrow = fxt::run (*b, f, rate);
            auto same = play (*busy(), fd2);
            double d = 0.0;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < f.getNumSamples(); ++i) d = juce::jmax (d, std::abs ((double) narrow.getSample (c, i) - (double) (float) same.getSample (c, i)));
            juce::ignoreUnused (wide);
            check (d == 0.0, "Milnesium: a 32-bit block gives the 64-bit result, rounded once at the way out (the largest difference: " + juce::String (d, 14) + ")");

            // (a spell begins where the beat is, looked at every 32 samples from the start of a block: blocks of whole 32s agree)
            auto small = play (*busy(), in, {}, 64), large = play (*busy(), in, {}, 1024);
            double e = 0.0;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) e = juce::jmax (e, std::abs (small.getSample (c, i) - large.getSample (c, i)));
            check (e == 0.0, "Milnesium: with every part on, blocks of 64 and of 1,024 samples give the same output, to the bit (the largest difference: " + juce::String (e, 14) + ")");
        }

        // ===== reset
        {
            auto in = drums (3.0, 170.0, 0.6);
            auto fresh = play (*busy(), in);
            auto p = busy();
            p->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
            play (*p, drums (5.0, 90.0, 0.9));
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            p->reset();
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            juce::AudioBuffer<double> out (2, in.getNumSamples()), io (2, 256); juce::MidiBuffer midi;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256)
            {
                for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, s, 256);
                p->processBlock (io, midi);
                for (int c = 0; c < 2; ++c) out.copyFrom (c, s, io, c, 0, 256);
            }
            double d = 0.0;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples() / 256 * 256; ++i) d = juce::jmax (d, std::abs (out.getSample (c, i) - fresh.getSample (c, i)));
            check (d == 0.0 && took < 2.0, "Milnesium: after a reset it plays as a fresh one, to the bit, and the reset takes " + juce::String (took, 2) + " ms (under 2)");
        }

        // ===== one channel, two and six
        {
            juce::StringArray wrong;
            for (int ch : { 1, 2, 6 })
            {
                auto in = drums (3.0, 170.0, 0.6, ch);
                auto p = busy();
                auto out = play (*p, in);
                bool ok = true;
                for (int c = 0; c < ch; ++c) for (int i = 0; i < out.getNumSamples(); ++i) ok = ok && std::isfinite (out.getSample (c, i));
                for (int c = 0; c < ch; ++c) if (rmsOf (out, c, 1.0, 2.9) < 0.002) ok = false;
                if (! ok) wrong.add (juce::String (ch));
            }
            check (wrong.isEmpty(), "Milnesium: one channel, two and six all sound, every sample finite" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString (", ") + ")"));
        }

        // ===== silence
        {
            juce::AudioBuffer<double> z (2, (int) (4.0 * rate)); z.clear();
            auto out = play (*busy(), z);
            check (peakOf (out, 0, 0.0, 4.0) == 0.0 && peakOf (out, 1, 0.0, 4.0) == 0.0, "Milnesium: silence in, silence out, with every part on");
        }

        // ===== every control thrown end to end while drums play with every part on. (Present at 30 % over what is held, and the
        //       lift that makes up for the partials gone, can add 4.6 dB between them: 6 dB is over that, and under a runaway)
        {
            juce::StringArray bad; double most = 0.0; int moved = 0;
            auto in = drums (4.0, 170.0, 0.6);
            const double top = peakOf (in, 0, 0.0, 4.0);
            for (auto* id : { "water", "dry", "revive", "wake", "spell", "spellPart", "partials", "present", "steps", "pace", "stride", "ground", "radiation", "shield" })
            {
                auto p = busy();
                auto* rp = p->apvts.getParameter (id);
                if (rp == nullptr) { bad.add (id); continue; }
                ++moved;
                std::vector<std::pair<double, std::function<void()>>> acts;
                for (int k = 1; k < 40; ++k) acts.push_back ({ 0.1 * k, [rp, k] { rp->setValueNotifyingHost (k % 2 ? 1.0f : 0.0f); } });
                auto out = play (*p, in, acts);
                bool finite = true;
                for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i)) && std::isfinite (out.getSample (1, i));
                const double peak = finite ? juce::jmax (peakOf (out, 0, 0.0, 4.0), peakOf (out, 1, 0.0, 4.0)) : 1.0e9;
                most = juce::jmax (most, peak);
                if (! finite) bad.add (juce::String (id) + " (not finite)");
                else if (peak > top * 2.0) bad.add (juce::String (id) + " (" + juce::String (db (peak / top), 1) + " dB over)");
            }
            check (bad.isEmpty() && moved == 14, "Milnesium: each of " + juce::String (moved) + " controls thrown end to end, again and again, on drums with every part on: finite, and the loudest sample is " + juce::String (db (most / top), 1) + " dB from the drums' own"
                       + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }

        // ===== its window
        {
            auto p = make();
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
            int knobs = 0, menus = 0; juce::StringArray outside;
            if (ed != nullptr)
            {
                std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                {
                    const bool knob = dynamic_cast<juce::Slider*> (&c) != nullptr, menu = dynamic_cast<juce::ComboBox*> (&c) != nullptr;
                    knobs += knob; menus += menu;
                    if ((knob || menu) && c.isVisible()) { const auto r = ed->getLocalArea (&c, c.getLocalBounds()); if (! ed->getLocalBounds().contains (r) || r.isEmpty()) outside.add (c.getName()); }
                    for (auto* k : c.getChildren()) walk (*k);
                };
                walk (*ed);
                p->editorBeingDeleted (ed.get());
            }
            check (knobs >= 11 && menus >= 3 && outside.isEmpty(), "Milnesium: its window opens with every control inside it (" + juce::String (knobs) + " knobs, " + juce::String (menus) + " menus)");
        }
    }
}

#include "MilnesiumWindowTests.inc"

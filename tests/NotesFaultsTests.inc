// Included by EngineSelfTest.cpp. The note editor, made right (group 261): work that belongs to somebody, an export that waits,
// any sample rate, notes that sit where they are drawn, one level curve, every note in its own channels, edits that are kept.

#include "../src/notes/NotesWork.h"
#include "../src/notes/PolyEdits.h"

namespace notesfaults
{
    namespace tn = tonkori::notes;
    namespace pl = tonkori::notes::poly;
    using Synth = notetest::SynthNote;
    using tonkori::DiskAudio;

    inline juce::String two (double x) { return juce::String (x, 2); }

    inline double rmsDb (const juce::AudioBuffer<float>& b, int ch, int from, int n)
    {
        double e = 0;
        for (int i = juce::jmax (0, from); i < juce::jmin (b.getNumSamples(), from + n); ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return 10.0 * std::log10 (e / juce::jmax (1, n) + 1.0e-20);
    }

    inline double off (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int ch)
    {
        double worst = 0;
        for (int i = 0; i < a.getNumSamples(); ++i) worst = juce::jmax (worst, (double) std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return worst;
    }

    inline juce::AudioBuffer<float> read (const tn::EditedAudio& e)
    {
        juce::AudioBuffer<float> b (e.getNumChannels(), (int) e.getNumSamples());
        e.read (0, b.getNumSamples(), b);
        return b;
    }

    //==============================================================================
    /** Pitch at every rate: the lowest notes, and the same notes. */
    inline void rates()
    {
        for (auto [rate, midi, what] : { std::tuple<double, double, const char*> { 88200.0, 40.0, "a guitar's low E (82 Hz) at 88.2 kHz" }, { 96000.0, 40.0, "a guitar's low E (82 Hz) at 96 kHz" },
                                         { 192000.0, 45.0, "a low A (110 Hz) at 192 kHz" }, { 192000.0, 32.0, "52 Hz at 192 kHz" } })
        {
            const auto b = notetest::voice (rate, { Synth { 0.2, 1.2, midi, 0, 0, 0 } }, 1.4);
            const auto a = tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), rate);
            const auto n = tn::segment (a);
            const double off = n.size() == 1 ? (n[0].centre - midi) * 100.0 : 1000.0;
            check (std::abs (off) < 3.0, "Notes: " + juce::String (what) + " is found (" + (n.size() == 1 ? two (off) + " cents off" : juce::String ((int) n.size()) + " notes") + ")");
        }
        const std::vector<Synth> phrase { { 0.3, 1.0, 45, 30, 5.5, 20 }, { 1.1, 1.8, 52, 0, 5, 0 }, { 1.85, 2.8, 57, 40, 6, -30 }, { 3.0, 3.6, 69, 0, 5, 0 } };
        std::vector<tn::Note> first;
        bool same = true;
        juce::String said;
        for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            const auto b = notetest::voice (rate, phrase, 4.0);
            const auto a = tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), rate);
            const auto n = tn::segment (a);
            if (first.empty()) first = n;
            double apart = 0, cents = 0;
            for (size_t i = 0; i < n.size() && i < first.size(); ++i)
            {
                apart = juce::jmax (apart, std::abs (n[i].start - first[i].start), std::abs (n[i].end - first[i].end));
                cents = juce::jmax (cents, 100.0 * std::abs (n[i].centre - first[i].centre));
            }
            same = same && n.size() == phrase.size() && apart < 0.015 && cents < 4.0;
            said << " " << juce::String (rate / 1000.0, 1) << ": " << (int) n.size() << ", " << juce::String (apart * 1000.0, 0) << " ms, " << two (cents) << " ct;";
        }
        check (same, "Notes: a phrase has the same notes at every rate from 44.1 to 192 kHz (" + said.trim() + ")");
        // the frame that follows the pitch live is as long in time too
        check (tn::FramePitch (48000.0).size() == 2048 && tn::FramePitch (96000.0).size() == 4096 && tn::FramePitch (192000.0).size() == 8192, "Notes: live correction listens as long at every rate");

        // stored before, at 96 kHz: the frames were half as long
        {
            const double rate = 96000.0;
            const auto b = notetest::voice (rate, phrase, 4.0);
            const auto a = tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), rate);
            const auto n = tn::segment (a);
            auto old = n;
            for (auto& x : old) { x.firstFrame *= 2; x.lastFrame = 2 * x.lastFrame + 1; x.pitchOffset = 1.0; }
            tn::Scale scale;
            auto xml = tn::toXml (old, scale);
            xml->setAttribute ("version", 1);
            int version = 0;
            auto got = tn::fromXml (*xml, scale, &version);
            tn::placeFrames (got, a);
            int off = 0;
            for (size_t i = 0; i < got.size(); ++i) off = juce::jmax (off, std::abs (got[i].firstFrame - n[i].firstFrame), std::abs (got[i].lastFrame - n[i].lastFrame));
            int now = 0;
            tn::fromXml (*tn::toXml (n, scale), scale, &now);
            check (version == 1 && now == 2 && got.size() == n.size() && off <= 1 && got[0].pitchOffset == 1.0, "Notes stored at 96 kHz by an earlier build find their frames again (" + juce::String (off) + " off at the most)");
        }
    }

    //==============================================================================
    /** Where a moved note is drawn is where it sounds. */
    inline void placing()
    {
        const double fs = 48000.0;
        const auto sung = notetest::voice (fs, { Synth { 0.3, 0.9, 57, 0, 5, 0 }, { 1.2, 1.8, 60, 0, 5, 0 }, { 2.4, 3.0, 64, 0, 5, 0 }, { 3.6, 4.2, 67, 0, 5, 0 } }, 5.0);
        const auto a = tn::trackPitch (sung.getReadPointer (0), sung.getNumSamples(), fs);
        const auto found = tn::segment (a);
        if (found.size() != 4) { check (false, "Notes: the four notes to move are found (" + juce::String ((int) found.size()) + ")"); return; }
        const double total = 5.0;
        const auto onsets = [&] (const juce::AudioBuffer<float>& b)
        {
            std::vector<std::pair<double, double>> at;
            for (auto& n : tn::segment (tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), fs))) at.push_back ({ n.start, n.end });
            return at;
        };
        struct Case { const char* what; std::function<void (std::vector<tn::Note>&)> edit; };
        for (auto& c : std::vector<Case> {
                 { "a note dragged a second later, across the next one", [] (auto& n) { n[1].newStart = n[1].start + 1.0; n[1].newEnd = n[1].end + 1.0; } },
                 { "two neighbours both moved", [] (auto& n) { for (int i : { 1, 2 }) { n[(size_t) i].newStart = n[(size_t) i].start + 0.25; n[(size_t) i].newEnd = n[(size_t) i].end + 0.25; } } },
                 { "two neighbours moved towards each other", [] (auto& n) { n[1].newStart = n[1].start + 0.4; n[1].newEnd = n[1].end + 0.4; n[2].newStart = n[2].start - 0.1; n[2].newEnd = n[2].end - 0.1; } },
                 { "every start moved", [] (auto& n) { for (auto& x : n) x.newStart = x.start + 0.06; } },
                 { "the last note made longer", [] (auto& n) { n[3].newEnd = n[3].end + 0.4; } },
                 { "the first note moved to the beginning", [] (auto& n) { n[0].newStart = 0.02; n[0].newEnd = 0.02 + n[0].end - n[0].start; } } })
        {
            auto n = found;
            c.edit (n);
            const auto at = tn::placed (n, total);
            const auto out = tn::render (sung, fs, a, n);
            const auto heard = onsets (out);
            double worst = heard.size() == at.size() ? 0.0 : 9.0;
            juce::String said;
            for (size_t i = 0; i < at.size() && i < heard.size(); ++i)
            {
                worst = juce::jmax (worst, std::abs (heard[i].first - at[i].first), std::abs (heard[i].second - at[i].second));
                said << " " << two (heard[i].first) << "-" << two (heard[i].second) << " for " << two (at[i].first) << "-" << two (at[i].second) << ";";
            }
            check (worst < 0.022, "Notes: " + juce::String (c.what) + ": each sounds where it is drawn (within " + juce::String (worst * 1000.0, 0) + " ms:" + said + ")");
        }
        // a note put somewhere else is the note that was sung, to the bit; and so is the one after it
        {
            auto n = found;
            n[1].newStart = n[1].start + 0.3; n[1].newEnd = n[1].end + 0.3;
            const auto out = tn::render (sung, fs, a, n);
            const int from = (int) std::llround (n[1].start * fs), to = (int) std::llround (n[1].end * fs), by = (int) std::llround ((n[1].start + 0.3) * fs) - from;
            double worst = 0, rest = 0;
            for (int i = from; i < to; ++i) worst = juce::jmax (worst, (double) std::abs (out.getSample (0, i + by) - sung.getSample (0, i)));
            for (int i = (int) (n[2].start * fs) + 1; i < sung.getNumSamples(); ++i) rest = juce::jmax (rest, (double) std::abs (out.getSample (0, i) - sung.getSample (0, i)));
            check (worst == 0 && rest == 0, "Notes: a note moved in time is moved as it is, sample for sample (" + juce::String (worst) + " off)");
        }
        // whatever is asked: in order, apart, inside the audio, and the render uses the same places
        juce::Random r (11);
        int bad = 0;
        for (int round = 0; round < 3000; ++round)
        {
            std::vector<tn::Note> n;
            double t = r.nextDouble() * 0.3;
            for (int i = 0; i < 6; ++i)
            {
                tn::Note x;
                x.start = t; x.end = t + 0.05 + r.nextDouble() * 0.6;
                t = x.end + (r.nextInt (3) == 0 ? 0.0 : r.nextInt (3) == 0 ? 0.003 : r.nextDouble() * 0.5);
                const int how = r.nextInt (5);
                const double by = (r.nextDouble() - 0.5) * 2.0;
                if (how == 0) { x.newStart = juce::jmax (0.0, x.start + by); x.newEnd = x.newStart + x.end - x.start; }
                if (how == 1) x.newStart = juce::jmax (0.0, x.start + by);
                if (how == 2) x.newEnd = juce::jmax (0.0, x.end + by);
                n.push_back (x);
            }
            const double end = t + 0.1;
            const auto at = tn::placed (n, end);
            const auto map = tn::planTime (n, end);
            for (size_t i = 0; i < n.size(); ++i)
            {
                const bool touches = i > 0 && n[i].start - n[i - 1].end < 0.005;
                if (at[i].second - at[i].first < 0.0199 || at[i].first < 0.0 || at[i].second > end + 1.0e-9) ++bad;
                if (i > 0 && at[i].first < at[i - 1].second - 1.0e-9) ++bad;
                if (touches && std::abs ((at[i].first - at[i - 1].second) - (n[i].start - n[i - 1].end)) > 1.0e-6) ++bad;
                if (std::abs (map.map (n[i].start) - at[i].first) > 1.0e-6 && ! touches) ++bad;
                if (std::abs (map.map (n[i].end) - at[i].second) > 1.0e-6) ++bad;
            }
            for (double q = 0; q < end; q += 0.01) if (map.map (q + 0.01) < map.map (q) - 1.0e-9) { ++bad; break; }
        }
        check (bad == 0, "Notes: 3000 random moves: the notes stay in order, apart, at least 20 ms long and inside the audio, and are played where they are drawn (" + juce::String (bad) + " not)");

        // a moved note split: its two halves are where the one was
        {
            auto n = found;
            n[1].newStart = n[1].start + 0.3; n[1].newEnd = n[1].end + 0.3;
            const auto was = tn::placed (n, total);
            const double t = 0.5 * (n[1].start + n[1].end);
            const bool split = tn::splitNote (n, a, 1, t);
            const auto at = tn::placed (n, total);
            check (split && at.size() == 5 && std::abs (at[1].first - was[1].first) < 1.0e-6 && std::abs (at[2].second - was[1].second) < 1.0e-6 && std::abs (at[1].second - (t + 0.3)) < 1.0e-6
                       && std::abs (at[2].first - at[1].second) < 1.0e-6, "Notes: a moved note split in two stays where it was");
            std::set<int> s { 1, 2 };
            tn::followSplit (s, 0);
            const bool after = s == std::set<int> { 2, 3 };
            tn::followSplit (s, 2);
            const bool both = s == std::set<int> { 2, 3, 4 };
            tn::followMerge (s, 0);
            const bool back = s == std::set<int> { 1, 2, 3 };
            tn::followMerge (s, 1);
            check (after && both && back && s == std::set<int> { 1, 2 }, "Notes: what is selected stays selected when another note is split or merged");
        }
        // a pitch that is right already
        {
            const auto level = notetest::voice (fs, { Synth { 0.3, 0.9, 57, 0, 5, 0 }, { 1.2, 1.8, 60.3, 0, 5, 0 }, { 2.4, 3.0, 64, 0, 5, 30 } }, 3.5);
            const auto la = tn::trackPitch (level.getReadPointer (0), level.getNumSamples(), fs);
            auto n = tn::segment (la);
            tn::Scale chromatic;
            tn::correctPitch (n, chromatic, 1.0, 0.5, {}, &la);
            check (n.size() == 3 && ! n[0].edited() && n[1].edited() && n[2].edited(), "Correct Pitch: a note in tune and steady stays as it was recorded; one that is off, and one that drifts, are corrected");
        }
    }

    /** What comes after a note that was moved is not moved with it. */
    inline void after()
    {
        const double fs = 48000.0;
        juce::AudioBuffer<float> b (1, (int) (2.0 * fs));
        b.clear();
        double phase = 0;
        for (int i = (int) (0.3 * fs); i < (int) (1.7 * fs); ++i)                                                   // A3, then C4 in the same breath
        {
            const double t = i / fs, hz = tn::midiToHz (t < 1.0 ? 57.0 : 60.0);
            phase += juce::MathConstants<double>::twoPi * hz / fs;
            double y = 0;
            for (int h = 1; h <= 12; ++h) y += std::sin (h * phase) / h;
            b.setSample (0, i, (float) (0.2 * y * juce::jmin (1.0, (t - 0.3) / 0.02, (1.7 - t) / 0.02)));
        }
        const auto a = tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), fs);
        auto n = tn::segment (a);
        check (n.size() == 2 && n[1].start - n[0].end < 0.005, "Notes: two notes in one breath (" + juce::String ((int) n.size()) + ")");
        if (n.size() != 2) return;
        n[0].pitchOffset = 4.0;
        const auto out = tn::render (b, fs, a, n);
        const auto is = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
        double most = 0;
        for (double t = n[1].start + 0.045; t < n[1].start + 0.12; t += 0.005) most = juce::jmax (most, (double) std::abs (is.frames[(size_t) is.frameAt (t)].midi - 60.0f));
        check (most < 0.3, "Notes: the first moments of the note after one that was moved up 4 keep their pitch (" + two (most) + " semitones off at most)");
    }

    //==============================================================================
    inline void levels()
    {
        const double fs = 48000.0;
        const auto tone = notetest::voice (fs, { Synth { 0.2, 2.2, 57, 0, 5, 0 } }, 2.5);
        const auto a = tn::trackPitch (tone.getReadPointer (0), tone.getNumSamples(), fs);
        auto n = tn::segment (a);
        if (n.size() != 1 || ! tn::splitNote (n, a, 0, 1.2)) { check (false, "Notes: a held tone is one note, and splits"); return; }
        n[0].gainDb = n[1].gainDb = -12.0;
        const auto both = tn::render (tone, fs, a, n);
        const int period = (int) std::lround (fs / 220.0);
        double least = 0, most = -100;
        for (int i = (int) (1.1 * fs); i < (int) (1.3 * fs); i += 24)
        {
            const double d = rmsDb (both, 0, i, period) - rmsDb (tone, 0, i, period);
            least = juce::jmin (least, d); most = juce::jmax (most, d);
        }
        check (least > -12.5 && most < -11.5, "Notes: two notes that touch, both 12 dB down, are 12 dB down where they meet too (" + two (least) + " to " + two (most) + " dB)");
        n[1].gainDb = -6.0;
        const auto step = tn::render (tone, fs, a, n);
        double up = -100;
        for (int i = (int) (1.1 * fs); i < (int) (1.3 * fs); i += 24) up = juce::jmax (up, rmsDb (step, 0, i, period) - rmsDb (tone, 0, i, period));
        check (up < -5.5 && std::abs (rmsDb (step, 0, (int) (1.1 * fs), period) - rmsDb (tone, 0, (int) (1.1 * fs), period) + 12.0) < 0.3, "And from 12 dB down to 6 dB down it goes straight there (highest " + two (up) + " dB)");
    }

    //==============================================================================
    /** Every voice: a note on one side. */
    inline void sides()
    {
        for (const double fs : { 48000.0, 96000.0 })
        {
            // a chord: its lowest note hard left, the others in both
            juce::AudioBuffer<float> chord (2, (int) (2.0 * fs));
            chord.clear();
            const double f[] = { 261.6256, 329.6276, 391.9954 };
            for (int i = (int) (0.1 * fs); i < (int) (1.9 * fs); ++i)
            {
                const double t = i / fs, env = juce::jmin (1.0, (t - 0.1) / 0.01) * juce::jmin (1.0, (1.9 - t) / 0.05);
                for (int k = 0; k < 3; ++k)
                    for (int h = 1; h <= 10; ++h)
                    {
                        const auto v = (float) (env * 0.08 / h * std::sin (juce::MathConstants<double>::twoPi * f[k] * h * t + k * 0.7 + h * 0.3));
                        chord.addSample (0, i, v);
                        if (k > 0) chord.addSample (1, i, v);
                    }
            }
            const auto mono = pl::monoOf (chord);
            const auto a = pl::analyse (mono.data(), (juce::int64) mono.size(), fs);
            const juce::String at = " (" + juce::String (fs / 1000.0, 0) + " kHz)";
            if (a.notes.size() != 3 || a.notes[0].pitch != 60) { check (false, "Every voice: the three notes of a chord with one on the left are found, " + juce::String ((int) a.notes.size()) + at); continue; }
            const auto side = [&] (const juce::AudioBuffer<float>& b, int ch, double hz)
            {
                juce::AudioBuffer<float> one (1, b.getNumSamples());
                one.copyFrom (0, 0, b, ch, 0, b.getNumSamples());
                return polytest::levelAt (one, fs, hz, 0.6, 1.4);
            };
            {
                auto e = a; e.notes[0].muted = true;
                auto o = chord; pl::render (o, e);
                double least = 1000, others = 0;
                for (int h : { 1, 2, 4 }) least = juce::jmin (least, side (chord, 0, h * f[0]) - side (o, 0, h * f[0]));       // (its third harmonic is the G's second, its fifth the E's fourth)
                for (int ch : { 0, 1 }) for (int k : { 1, 2 }) others = juce::jmax (others, std::abs (side (o, ch, f[k]) - side (chord, ch, f[k])));
                check (least > 34.0 && others < 0.6, "Every voice: a note on the left, muted, falls " + juce::String (least, 1) + " dB there; the others move " + two (others) + " dB" + at);
                double held = 0;
                for (int i = (int) (0.4 * fs); i < (int) (1.7 * fs); ++i) held = juce::jmax (held, (double) std::abs (o.getSample (1, i) - chord.getSample (1, i)));
                check (held == 0 && off (o, chord, 1) < 0.012, "And the right, where it was not, stays as it was, bit for bit (at the attack, " + juce::String (juce::Decibels::gainToDecibels (off (o, chord, 1)), 0) + " dB)" + at);
            }
            {
                auto e = a; e.notes[0].shift = -2.0;
                auto o = chord; pl::render (o, e);
                const double to = f[0] * std::pow (2.0, -2.0 / 12.0);
                const double left = side (o, 0, to) - side (chord, 0, f[0]), right = side (o, 1, to) - side (chord, 0, f[0]);
                check (std::abs (left) < 3.0 && right < -40.0, "Every voice: moved down a tone it sounds on the left, as loud (" + two (left) + " dB), and not on the right (" + juce::String (right, 0) + " dB)" + at);
            }
        }
    }

    /** The lowest and the highest notes of a chord. */
    inline void range()
    {
        const double fs = 48000.0;
        for (auto [midi, what] : { std::pair<int, const char*> { 28, "a bass's open E" }, { 33, "a bass's open A" }, { 100, "the piano's E7" } })
        {
            juce::AudioBuffer<float> b (1, (int) (2.0 * fs));
            b.clear();
            const double f0 = tn::midiToHz (midi);
            for (int i = (int) (0.2 * fs); i < (int) (1.8 * fs); ++i)
            {
                const double t = i / fs, env = juce::jmin (1.0, (t - 0.2) / 0.01) * juce::jmin (1.0, (1.8 - t) / 0.05);
                double v = 0;
                for (int h = 1; h <= 12 && h * f0 < 20000.0; ++h) v += std::sin (juce::MathConstants<double>::twoPi * f0 * h * t + h) / h;
                b.setSample (0, i, (float) (0.2 * env * v));
            }
            const auto n = tonkori::a2m::harmony (b.getReadPointer (0), b.getNumSamples(), fs);
            juce::StringArray got;
            for (auto& e : n) got.add (tn::noteName (e.pitch));
            check (n.size() == 1 && n[0].pitch == midi, "Every voice and Convert to MIDI: " + juce::String (what) + " is found (" + got.joinIntoString (" ") + ")");
        }
    }

    //==============================================================================
    /** The edits of every voice, whatever is found. */
    inline void kept()
    {
        const auto found = [] (std::vector<std::vector<std::pair<int, double>>> layers)
        {
            std::vector<pl::Analysis> a;
            for (size_t l = 0; l < layers.size(); ++l)
            {
                pl::Analysis x;
                for (auto& [pitch, start] : layers[l]) { pl::PolyNote n; n.pitch = pitch; n.start = start; n.end = start + 0.5; n.layer = (int) l; x.notes.push_back (n); }
                a.push_back (x);
            }
            return a;
        };
        const auto four = found ({ { { 40, 1.0 } }, { { 45, 1.0 }, { 45, 2.0 } }, { { 60, 1.0 }, { 62, 1.5 } }, { { 72, 1.0 } } });
        const auto mix = found ({ { { 40, 1.0 }, { 45, 1.0 }, { 60, 1.0 }, { 72, 1.0 } } });
        pl::PolyEdits e;
        e.found (four, true);
        e.notes[4].muted = true;                            // layer 2, D4
        e.notes[2].shift = 2.0;                             // layer 1, the second A
        e.gains[3] = -100.0f;
        const auto save = [] (const pl::PolyEdits& x) { return x.toXml()->toString(); };
        const auto load = [] (const juce::String& s) { pl::PolyEdits x; x.fromXml (*juce::parseXML (s), true); return x; };
        // saved, opened without the stem models (the mix as one), saved there, opened with them again
        auto there = load (save (e));
        const bool anyThere = there.any();
        there.found (mix, false);
        const int waiting = there.unheard();
        there.notes[0].gainDb = -3.0f;                      // and something changed there
        auto back = load (save (there));
        back.found (four, true);
        bool right = back.notes.size() == 6 && back.notes[4].muted && back.notes[2].shift == 2.0 && back.gains[3] == -100.0f;
        int others = 0;
        for (size_t i = 0; i < back.notes.size(); ++i) if (i != 4 && i != 2 && back.notes[i].edited()) ++others;
        check (anyThere && waiting == 2 && right && others == 0 && back.unheard() == 1,
               "Every voice: the edits of the layers outlive a Mac without the stem models, and what was changed in the mix waits for the mix (" + juce::String (waiting) + " waited there)");
        back.found (mix, false);
        check (back.notes[0].gainDb == -3.0f && back.unheard() == 2, "And it is heard again in the mix as one");
        // a note that is not found this time, and is the next
        auto fewer = load (save (e));
        fewer.found (found ({ { { 40, 1.0 } }, { { 45, 1.0 } }, { { 60, 1.0 }, { 62, 1.51 } }, { { 72, 1.0 } } }), true);
        const bool one = fewer.unheard() == 1 && fewer.notes[3].muted;
        auto all = load (save (fewer));
        all.found (four, true);
        check (one && all.unheard() == 0 && all.notes[2].shift == 2.0, "Every voice: an edit whose note is not found is kept, and saved, until it is");
        auto none = all;
        none.reset();
        check (! none.any() && ! load (save (none)).any(), "And Reset all lets go of all of it");
        // stored by an earlier build: no word of what it was made in
        const auto older = load ("<PolyEdits layerGains=\"0.00,0.00,-100.00,0.00\"><E layer=\"2\" pitch=\"62\" start=\"1.5\" shift=\"0\" gain=\"0\" muted=\"1\" harm=\"0,0\"/></PolyEdits>");
        auto o = older;
        o.found (four, true);
        const auto mixed = load ("<PolyEdits layerGains=\"0.00\"><E layer=\"0\" pitch=\"45\" start=\"1.0\" shift=\"1\" gain=\"0\" muted=\"0\" harm=\"0,0\"/></PolyEdits>");
        auto m = mixed;
        m.found (mix, false);
        check (o.notes[4].muted && o.gains[2] == -100.0f && o.unheard() == 0 && m.notes[1].shift == 1.0 && m.unheard() == 0, "Every voice: a session of an earlier build keeps its edits");

        // Find layers cuts the clip the same way however many threads there is room for
        {
            const double fs = 44100.0;
            const auto n = (juce::int64) (100 * fs);
            juce::Random r (3);
            juce::AudioBuffer<float> noise (2, (int) n);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (ch, i, 0.2f * (r.nextFloat() - 0.5f));
            const auto run = [&] (int threads, int cutFor)
            {
                namespace st = tonkori::stems;
                const auto work = st::WorkFolder::make (juce::File::getSpecialLocation (juce::File::tempDirectory));
                std::vector<juce::AudioBuffer<float>> out (4, juce::AudioBuffer<float> (2, (int) n));
                std::vector<int> at (4, 0);
                st::StreamJob job;
                job.length = n; job.sampleRate = fs; job.work = work->get(); job.threads = threads; job.cutFor = cutFor;
                job.model = stemslongtest::standIns();
                job.read = [&] (juce::int64 start, int count, float* l, float* q) { std::copy_n (noise.getReadPointer (0, (int) start), count, l); std::copy_n (noise.getReadPointer (1, (int) start), count, q); return true; };
                job.write = [&] (int s, const float* l, const float* q, int count)
                {
                    count = juce::jmin (count, (int) n - at[(size_t) s]);
                    out[(size_t) s].copyFrom (0, at[(size_t) s], l, count); out[(size_t) s].copyFrom (1, at[(size_t) s], q, count);
                    at[(size_t) s] += count;
                    return true;
                };
                const auto res = st::separate (job, st::Quality::fast, {});
                return std::pair (res.error, out);
            };
            const auto one = run (1, 8), three = run (3, 8);
            bool same = one.first.isEmpty() && three.first.isEmpty();
            for (size_t s = 0; same && s < 4; ++s) for (int ch : { 0, 1 }) same = off (one.second[s], three.second[s], ch) == 0.0;
            check (same, "Find layers: the same layers, to the last bit, with one thread and with three" + (one.first.isEmpty() ? juce::String() : " (" + one.first + ")"));
        }
    }

    //==============================================================================
    /** Whose work is whose, and the sound of the last edit. */
    inline void working()
    {
        {
            tn::Worker w (1);
            int A = 0, B = 0;
            std::atomic<bool> started { false }, stopped { false }, done { false };
            w.add (&A, [&] { started = true; while (tn::Worker::goingOn()) juce::Thread::sleep (1); stopped = true; });
            w.add (&B, [&] { done = true; });
            w.add (&A, [&] { done = false; });
            while (! started) juce::Thread::sleep (1);
            const bool went = w.stop (&A);
            for (int i = 0; i < 1000 && ! done; ++i) juce::Thread::sleep (1);
            juce::Thread::sleep (20);
            check (went && stopped && done, "Notes: a clip that goes stops its own work, and another clip's goes on");
        }
        const double fs = 48000.0;
        juce::AudioBuffer<float> b (1, 4800);
        b.clear();
        const auto source = tn::onDisk (b, fs);
        const auto sound = [source] (float v)
        {
            tn::Editing e (source);
            juce::AudioBuffer<float> x (1, 100);
            for (int i = 0; i < 100; ++i) x.setSample (0, i, v);
            e.write (1000, x, 0, 100);
            return e.finish();
        };
        const auto level = [] (const tn::SoundOfEdits& s) { float v = 0; if (const auto e = s.get()) e->add (&v, 0, 1050, 1); return v; };
        {
            // an edit while the one before is being made: the last one's is heard, whoever makes it
            auto s = std::make_shared<tn::SoundOfEdits>();
            tn::Worker w (2);
            int owner = 0;
            std::atomic<int> stoppedEarly { 0 };
            const bool quiet = ! s->behind() && ! s->wasAsked();
            for (int k = 1; k <= 20; ++k)
            {
                s->ask ([&, k] (const tn::KeepGoing& goingOn, juce::String&) -> std::shared_ptr<const tn::EditedAudio>
                {
                    for (int i = 0; i < 10; ++i) { if (! goingOn()) { ++stoppedEarly; return {}; } juce::Thread::sleep (1); }
                    return sound ((float) k);
                });
                w.add (&owner, [s] { s->make (tn::Worker::goingOn); });
                juce::Thread::sleep (k % 3);
            }
            for (int i = 0; i < 3000 && s->behind(); ++i) juce::Thread::sleep (1);
            check (quiet && ! s->behind() && level (*s) == 20.0f && stoppedEarly > 0, "Notes: twenty quick edits: the last one is what is heard, and the others' work was given up (" + juce::String (stoppedEarly.load()) + ")");
            // its maker stopped half way (its clip's window of work closed): somebody else can still make it
            std::atomic<bool> begun { false };
            s->ask ([&] (const tn::KeepGoing& goingOn, juce::String&) -> std::shared_ptr<const tn::EditedAudio>
            {
                begun = true;
                for (int i = 0; i < 100; ++i) { if (! goingOn()) return {}; juce::Thread::sleep (1); }
                return sound (50.0f);
            });
            w.add (&owner, [s] { s->make (tn::Worker::goingOn); });
            while (! begun) juce::Thread::sleep (1);
            w.stop (&owner);
            const bool still = s->behind() && level (*s) == 20.0f;
            const bool made = s->make();
            check (still && made && ! s->behind() && level (*s) == 50.0f, "Notes: work that was stopped is still to be done, and is not taken for done");
            s->ask ([] (const tn::KeepGoing&, juce::String& why) -> std::shared_ptr<const tn::EditedAudio> { why = "No room"; return {}; });
            s->make();
            check (! s->behind() && s->problem() == "No room" && s->get() == nullptr, "Notes: when it cannot be made, that is said");
        }
        // another rate: all of it, and only what changed, the same
        {
            juce::AudioBuffer<float> tone (2, 44100 * 3);
            for (int i = 0; i < tone.getNumSamples(); ++i) { tone.setSample (0, i, 0.5f * (float) std::sin (i * 0.0627)); tone.setSample (1, i, 0.3f * (float) std::sin (i * 0.21)); }
            for (auto [from, to] : { std::pair<double, double> { 44100.0, 48000.0 }, { 48000.0, 44100.0 }, { 96000.0, 48000.0 }, { 44100.0, 96000.0 } })
            {
                const auto src = tn::onDisk (tone, from);
                tn::Editing e (src);
                juce::AudioBuffer<float> x (2, 700);
                juce::Random r (4);
                for (auto at : { 0, 40123, 40900, 90001, tone.getNumSamples() - 700 })
                {
                    for (int i = 0; i < 700; ++i) for (int ch : { 0, 1 }) x.setSample (ch, i, r.nextFloat() - 0.5f);
                    e.write (at, x, 0, 700);
                }
                const auto edited = e.finish();
                const auto whole = tn::AtRate::whole (*src, to);
                const auto part = tn::AtRate::edited (edited.get(), whole, {}, nullptr);
                const auto all = tn::AtRate::whole (*tn::onDisk (read (*edited), from), to);
                juce::AudioBuffer<float> want (2, (int) all->getNumSamples());
                all->read (0, want.getNumSamples(), want);
                const auto got = read (*part);
                juce::int64 changed = 0;
                for (auto& q : part->where()) changed += q.getLength();
                check (got.getNumSamples() == want.getNumSamples() && off (got, want, 0) == 0.0 && off (got, want, 1) == 0.0 && changed < got.getNumSamples() / 4 && part->getRate() == to,
                       "Notes: a clip at " + juce::String (from / 1000.0, 1) + " kHz played at " + juce::String (to / 1000.0, 1) + ": only what an edit changes is worked out again, and it is the same, to the last bit");
            }
        }
    }

    //==============================================================================
   #if TRACKTION_ENABLE_ARA
    /** A clip in the note editor, through the engine. */
    struct Opened
    {
        std::unique_ptr<te::Edit> edit;
        te::WaveAudioClip::Ptr clip;
    };

    inline void wait (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** What the note editor has stored in the session: each clip's state, by its name there. */
    inline std::vector<std::pair<juce::String, juce::String>> stored (te::Edit& edit)
    {
        edit.getARADocument().flushStateToValueTree();
        std::vector<std::pair<juce::String, juce::String>> all;
        for (auto plugin : edit.state.getChildWithName (te::IDs::ARADOCUMENT))
        {
            juce::MemoryBlock m;
            m.fromBase64Encoding (plugin["data"].toString());
            juce::MemoryInputStream in (m, false);
            for (auto n = in.readInt64(); n > 0; --n) { const auto id = in.readString(), state = in.readString(); all.push_back ({ id, state }); }
        }
        return all;
    }

    inline void store (te::Edit& edit, const std::vector<std::pair<juce::String, juce::String>>& all)
    {
        juce::MemoryBlock m;
        { juce::MemoryOutputStream out (m, false); out.writeInt64 ((juce::int64) all.size()); for (auto& [id, state] : all) { out.writeString (id); out.writeString (state); } }
        for (auto plugin : edit.state.getChildWithName (te::IDs::ARADOCUMENT)) plugin.setProperty ("data", m.toBase64Encoding(), nullptr);
    }

    inline double pitchOf (const juce::AudioBuffer<float>& b, double fs, double t0, double t1)
    {
        if (b.getNumSamples() == 0) return 0;
        return notetest::medianPitch (tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), fs), t0, t1);
    }

    inline void inTheEngine (te::Engine& engine, const juce::File& folder)
    {
        const auto file = findNotesPlugin();
        if (! file.exists()) { std::cout << "        (plug-in not built here)" << std::endl; return; }
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> types;
        vst3.findAllTypesForFile (types, file.getFullPathName());
        if (types.isEmpty()) { check (false, "Notes plug-in: loads"); return; }
        const auto desc = *types[0];
        engine.getPluginManager().knownPluginList.addType (desc);
        const auto dir = folder.getChildFile ("notes-faults");
        dir.createDirectory();
        // what was found before is not to help here: each is looked through anew
        const auto keptThere = dir.getChildFile ("kept");
        setenv ("TONKORI_NOTES_KEPT", keptThere.getFullPathName().toRawUTF8(), 1);
        struct Back { juce::File f; ~Back() { unsetenv ("TONKORI_NOTES_KEPT"); f.deleteRecursively(); } } back { keptThere };

        const auto put = [&] (te::Edit& edit, int track, const juce::File& f, double seconds)
        {
            auto clip = te::getAudioTracks (edit)[track]->insertWaveClip (f.getFileNameWithoutExtension(), f, { { 0_tp, te::TimePosition::fromSeconds (seconds) } }, false);
            if (clip != nullptr)
            {
                clip->araPluginDescription = desc;
                clip->setTimeStretchMode (te::TimeStretcher::ara);
                clip->setupARA (true);
            }
            return clip;
        };
        const auto phrase = [&] (double fs, double seconds, const juce::String& name)
        {
            // a held note at the end is what is edited: the longer the clip, the longer its notes take to be found
            std::vector<Synth> notes;
            for (double t = 0.2; t < seconds - 0.8; t += 0.9) notes.push_back ({ t, t + 0.8, 57.0 + ((int) (t / 0.9)) % 5, 0, 5, 0 });
            const auto b = notetest::voice (fs, notes, seconds);
            const auto f = dir.getChildFile (name + ".wav");
            writeWav (f, b, fs, 32);
            return f;
        };
        const auto shifted = [] (const juce::String& state, double by)
        {
            auto x = juce::parseXML (state);
            if (x == nullptr) return state;
            for (auto* e : x->getChildWithTagNameIterator ("N")) e->setAttribute ("po", by);
            return x->toString (juce::XmlElement::TextFormat().singleLine());
        };

        // 1. an export begun as soon as the session is open has the edits in it
        {
            const double fs = 48000.0, seconds = 40.0;
            const auto wav = phrase (fs, seconds, "forty seconds");
            const auto session = dir.getChildFile ("export at once.tracktionedit");
            bool kept = false;
            {
                auto edit = newEdit (engine, dir, "export at once", 1);
                put (*edit, 0, wav, seconds);
                for (int i = 0; i < 400 && ! kept; ++i)
                {
                    wait (50);
                    if (i % 10 == 9) for (auto& [id, s] : stored (*edit)) kept = kept || s.contains ("<N ");
                }
                auto all = stored (*edit);
                for (auto& [id, s] : all) s = shifted (s, 2.0);
                store (*edit, all);
                edit->state.createCopy().createXml()->writeTo (session);
            }
            keptThere.deleteRecursively();
            auto edit = te::loadEditFromFile (engine, session, te::Edit::forRendering);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto out = renderEdit (engine, *edit, dir.getChildFile ("export at once.wav"), fs, seconds);
            const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            const double first = pitchOf (out, fs, 0.4, 0.9), last = pitchOf (out, fs, 38.2 - 0.9 + 0.2, 38.2);
            check (kept && std::abs (first - 59.0) < 0.1, "Notes: a session exported as soon as it is open has its edits in it, from the first note (" + two (first) + " for 59, " + juce::String (took, 1) + " s)");
            check (last > 58.9, "To the last (" + two (last) + ")");
        }
        // 2. a clip deleted while another is being looked through
        {
            const double fs = 48000.0;
            const auto a = phrase (fs, 6.0, "short"), b = phrase (fs, 60.0, "long");
            auto edit = newEdit (engine, dir, "two clips", 2);
            auto one = put (*edit, 0, a, 6.0);
            auto other = put (*edit, 1, b, 60.0);
            wait (30);
            one->removeFromParent();
            one = nullptr;
            juce::String state;
            for (int i = 0; i < 600 && ! state.contains ("<N "); ++i)
            {
                wait (50);
                if (i % 10 == 9) for (auto& [id, s] : stored (*edit)) if (s.contains ("<N ")) state = s;
            }
            check (state.contains ("<N "), "Notes: a clip deleted while another is being looked through: the other's notes are found all the same");
        }
        // 3. a recording at another rate than the session, as it is and edited; and an export at another rate
        for (auto [own, played, name] : { std::tuple<double, double, const char*> { 44100.0, 48000.0, "44 in 48" }, { 48000.0, 44100.0, "48 out at 44" } })
        {
            const auto wav = phrase (own, 4.0, name);
            auto edit = newEdit (engine, dir, name, 1);
            put (*edit, 0, wav, 4.0);
            for (int i = 0; i < 40; ++i) wait (50);
            const auto plain = renderEdit (engine, *edit, dir.getChildFile (juce::String (name) + " plain.wav"), played, 4.0);
            const double level = rmsDb (plain, 0, (int) (0.4 * played), (int) (0.4 * played)), pitch = pitchOf (plain, played, 0.4, 0.9), last = pitchOf (plain, played, 2.2, 2.7);
            check (level > -30.0 && std::abs (pitch - 57.0) < 0.05 && std::abs (last - 59.0) < 0.05,
                   "Notes: a recording at " + juce::String (own / 1000.0, 1) + " kHz played at " + juce::String (played / 1000.0, 1) + " sounds, at its own pitch and pace (" + juce::String (level, 1) + " dB, " + two (pitch) + ", " + two (last) + ")");
            auto all = stored (*edit);
            for (auto& [id, s] : all) s = shifted (s, -3.0);
            store (*edit, all);
            const auto session = dir.getChildFile (juce::String (name) + " edited.tracktionedit");
            edit->state.createCopy().createXml()->writeTo (session);
            edit = te::loadEditFromFile (engine, session, te::Edit::forRendering);
            const auto out = renderEdit (engine, *edit, dir.getChildFile (juce::String (name) + " edited.wav"), played, 4.0);
            const double down = pitchOf (out, played, 0.4, 0.9);
            check (std::abs (down - 54.0) < 0.1, "And with its notes moved down three semitones, exported at once: " + two (down) + " for 54");
        }
    }
   #endif

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        rates();
        placing();
        after();
        levels();
        sides();
        range();
        kept();
        working();
       #if TRACKTION_ENABLE_ARA
        inTheEngine (engine, dir);
       #else
        juce::ignoreUnused (engine, dir);
       #endif
    }
}

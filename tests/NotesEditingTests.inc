// Included by EngineSelfTest.cpp, after NotesDetectTests.inc. Group 264: what can be done to a note: the way from one to the next, a pitch
// drawn by hand, vibrato turned over, fades, mute, the s against the tone, places moved inside it, notes held together or free of each
// other, copies, and loud and quiet ones brought nearer.

#include "notes/NoteRender.h"
#include "notes/NotePreview.h"
#include "ui/NotesDock.h"

namespace notesediting
{
    namespace tn = tonkori::notes;
    using notesdetect::Sung;

    inline juce::String two (double x) { return juce::String (x, 2); }

    struct Song
    {
        double fs; juce::AudioBuffer<float> audio; notesdetect::Heard heard;
        Song (double rate, const juce::AudioBuffer<float>& b) : fs (rate), audio (b), heard (notesdetect::hear (b, rate)) { hisses(); }
        void hisses() { for (auto& s : heard.all.spans) if (s.kind == tn::Span::Kind::sibilant) heard.all.analysis.hisses.push_back ({ s.start, s.end }); }
        const tn::Analysis& a() const { return heard.all.analysis; }
        juce::AudioBuffer<float> with (const std::vector<tn::Note>& n) const { return tn::render (audio, fs, a(), n); }
    };

    /** Its pitch as it is heard in `b`, at a moment (0: none). */
    struct Line
    {
        tn::Detected d;
        Line (const juce::AudioBuffer<float>& b, double fs) { tn::detect (tn::MonoSource::of (b.getReadPointer (0), b.getNumSamples()), fs, d); }
        double at (double t) const
        {
            const auto& a = d.analysis;
            const double x = (t * a.sampleRate - a.window / 2) / a.hop;
            const int k = (int) std::floor (x);
            if (k < 0 || k + 1 >= (int) a.frames.size()) return 0;
            const double p = a.frames[(size_t) k].midi, q = a.frames[(size_t) k + 1].midi;
            return p > 0 && q > 0 ? p + (x - k) * (q - p) : juce::jmax (p, q);
        }
    };

    /** One breath: a voice whose pitch is `midi (t)`, from `start` to `end`. */
    inline juce::AudioBuffer<float> legato (double fs, double start, double end, double total, const std::function<double (double)>& midi)
    {
        juce::AudioBuffer<float> b (1, (int) (total * fs));
        b.clear();
        double phase = 0;
        for (int i = (int) (start * fs); i < (int) (end * fs); ++i)
        {
            const double t = i / fs, f0 = tn::midiToHz (midi (t));
            phase += juce::MathConstants<double>::twoPi * f0 / fs;
            double y = 0;
            for (int h = 1; h <= 30; ++h) { const double d = (h * f0 - 700.0) / 300.0; y += (0.1 + 1.0 / (1.0 + d * d)) * std::sin (h * phase) / h; }
            b.setSample (0, i, (float) (0.25 * y * juce::jmin (1.0, (t - start) / 0.02, (end - t) / 0.02)));
        }
        return b;
    }

    inline double levelDb (const juce::AudioBuffer<float>& b, double fs, double from, double to)
    {
        double s = 0; const int i0 = juce::jmax (0, (int) (from * fs)), i1 = juce::jmin (b.getNumSamples(), (int) (to * fs));
        for (int i = i0; i < i1; ++i) s += juce::square ((double) b.getSample (0, i));
        return 10.0 * std::log10 (juce::jmax (1.0e-20, s / juce::jmax (1, i1 - i0)));
    }
    inline double apart (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double fs, double from, double to, double later = 0)             // most two of them differ (b `later` on)
    {
        double most = 0;
        const int by = (int) std::llround (later * fs);
        for (int i = (int) (from * fs); i < (int) (to * fs); ++i)
            if (i >= 0 && i < a.getNumSamples() && i + by >= 0 && i + by < b.getNumSamples()) most = juce::jmax (most, (double) std::abs (a.getSample (0, i) - b.getSample (0, i + by)));
        return most;
    }

    inline void slides()
    {
        const double fs = 48000.0;
        // C4, gliding up to E4 in 80 ms, and holding it
        const Song s (fs, legato (fs, 0.3, 1.7, 2.0, [] (double t) { return 60.0 + 4.0 * juce::jlimit (0.0, 1.0, (t - 0.96) / 0.08); }));
        check (s.heard.notes.size() == 2 && tn::meets (s.heard.notes[0], s.heard.notes[1]), "Notes: two notes sung in one breath touch (" + juce::String ((int) s.heard.notes.size()) + " found)");
        if (s.heard.notes.size() != 2) return;
        auto n = s.heard.notes;
        const Line was (s.audio, fs);
        n[1].pitchOffset = 3.0;
        const Line is (s.with (n), fs);
        double most = 0, step = 0;
        for (double t = 0.9; t < 1.25; t += 0.005)
        {
            const double p = was.at (t), want = 60.0 + (p - 60.0) * 7.0 / 4.0;
            most = juce::jmax (most, std::abs (is.at (t) - want));
            step = juce::jmax (step, std::abs (is.at (t + 0.005) - is.at (t)));
        }
        check (most < 1.2 && step < 1.2, "Notes: a note moved up 3 is reached by the way that was sung, as much steeper as the step is wider (off by " + two (most) + " semitones at most in a step of 7; 5 ms change it by " + two (step) + " at most)");
        const double held0 = 100.0 * std::abs (is.at (0.8) - 60.0), held1 = 100.0 * std::abs (is.at (1.4) - 67.0);
        check (held0 < 3 && held1 < 3, "Notes: both hold their pitch beside it (" + two (held0) + " and " + two (held1) + " cents off)");
        // a way of its own length
        for (double long_ : { 0.0, 0.2 })
        {
            auto m = s.heard.notes;
            m[0].glide = long_;
            const Line l (s.with (m), fs);
            double from = 0, to = 0;
            for (double t = 0.7; t < 1.5; t += 0.001) { const double p = l.at (t); if (p < 60.4) from = t; if (to == 0 && p > 63.6) to = t; }
            const double wide = to - from, want = long_ * 0.608;                              // (from a tenth of the way to nine tenths)
            check (std::abs (wide - want) < (long_ > 0 ? 0.03 : 0.045) && std::abs (0.5 * (from + to) - m[1].start) < 0.02,
                   "Notes: a slide of " + juce::String (juce::roundToInt (1000 * long_)) + " ms goes from a tenth to nine tenths of the way in " + juce::String (juce::roundToInt (1000 * wide)) + " ms (wanted " + juce::String (juce::roundToInt (1000 * want)) + "), around where the notes meet");
            check (std::abs (l.at (0.75) - 60) < 0.03 && std::abs (l.at (1.45) - 64) < 0.03, "Notes: and leaves both notes where they were");
        }
        // only where it is needed
        auto m = s.heard.notes;
        check (tn::touched (s.a(), m).empty(), "Notes: nothing changed, nothing made");
        m[0].glide = 0.1;
        const auto t = tn::touched (s.a(), m);

        check (t.size() == 1 && t[0].start > 0.7 && t[0].end < 1.3, "Notes: a slide alone makes only what lies around it");
    }

    inline void pitches()
    {
        const double fs = 48000.0;
        const Song s (fs, notesdetect::sing (fs, { { 0.3, 1.8, 57, 60 }, { 2.2, 3.0, 59 } }, 3.4).audio);
        check (s.heard.notes.size() == 2, "Notes: a note with vibrato and one without");
        if (s.heard.notes.size() != 2) return;
        const Line was (s.audio, fs);
        // turned over
        {
            auto n = s.heard.notes;
            n[0].modulationAmount = -1.0;
            const Line is (s.with (n), fs);
            double with = 0, beside = 0; int many = 0;
            for (double t = 0.6; t < 1.507; t += 0.002, ++many) { const double w = juce::MathConstants<double>::twoPi * 5.5 * (t - 0.3), p = 200.0 * (is.at (t) - 57.0); with += p * std::sin (w); beside += p * std::cos (w); }
            with /= many; beside /= many;
            check (std::abs (with + 60) < 5 && std::abs (beside) < 7, "Notes: vibrato at -100 % is the vibrato turned over (" + two (with) + " cents along with what was sung, " + two (beside) + " beside it; sung with 60)");
        }
        // drawn
        {
            auto n = s.heard.notes;
            const auto y = [] (double x) { return 2.0 * std::sin (x * 6.0); };
            for (double x = 0.1; x <= 0.9001; x += 0.02) n[0].drawn.push_back ({ x, y (x) });
            const auto b = s.with (n);
            const Line is (b, fs);
            std::vector<double> away;
            for (double x = 0.15; x < 0.85; x += 0.01) away.push_back (100.0 * std::abs (is.at (n[0].start + x * (n[0].end - n[0].start)) - n[0].centre - y (x)));
            std::sort (away.begin(), away.end());
            check (away[away.size() / 2] < 4 && away.back() < 12, "Notes: a pitch drawn by hand is the pitch that is heard, whatever was sung there (" + two (away[away.size() / 2]) + " cents off in the middle, " + two (away.back()) + " at most; a line of 4 semitones over a vibrato)");
            check (std::abs (is.at (2.6) - 59.0) < 0.02 && apart (s.audio, b, fs, 2.0, 3.4) == 0.0, "Notes: and nothing else is touched, to the bit");
            // it moves with the note, and stays where it is when the note is cut or put together again
            n[0].pitchOffset = 2.0;
            auto cut = n;
            check (tn::splitNote (cut, s.a(), 0, 1.0) && ! cut[0].drawn.empty() && ! cut[1].drawn.empty(), "Notes: a drawn note is cut in two");
            const Line higher (s.with (n), fs), both (s.with (cut), fs);
            double off = 0, moved = 0;
            for (double t = 0.55; t < 1.6; t += 0.005) { moved = juce::jmax (moved, std::abs (higher.at (t) - is.at (t) - 2.0)); if (std::abs (t - 1.0) > 0.04) off = juce::jmax (off, std::abs (both.at (t) - higher.at (t))); }
            check (100 * moved < 15 && 100 * off < 15, "Notes: moved up 2 the line goes with it (within " + two (100 * moved) + " cents), and cut in two it is the same line (" + two (100 * off) + ")");
            check (tn::mergeWithNext (cut, s.a(), 0) && cut.size() == 2, "Notes: put together again");
            const Line again (s.with (cut), fs);
            off = 0;
            for (double t = 0.55; t < 1.6; t += 0.005) off = juce::jmax (off, std::abs (again.at (t) - higher.at (t)));
            check (100 * off < 8, "Notes: it is the same line still (" + two (100 * off) + " cents)");
        }
        // an octave that was heard wrongly is put right without a sound changing
        {
            auto n = s.heard.notes;
            n[1].seat = 12; n[1].centre += 12;
            check (tn::touched (s.a(), n).empty() && ! n[1].edited(), "Notes: correcting what was heard changes nothing that sounds");
            std::vector<float> slow, fast;
            tn::decompose (s.a(), n[1], slow, fast);
            check (std::abs (slow[slow.size() / 2]) < 0.05, "Notes: and its line lies on it, an octave higher");
        }
    }

    inline void levels()
    {
        const double fs = 48000.0;
        auto t = notesdetect::sing (fs, { { 0.3, 0.9, 60 }, { 0.9, 1.5, 62, 0, 5.5, 0, 0.0005 }, { 2.0, 2.6, 64 } }, 3.0);
        for (int i = (int) (2.0 * fs); i < (int) (2.6 * fs); ++i) t.audio.setSample (0, i, 0.25f * t.audio.getSample (0, i));                                          // 12 dB quieter
        notesdetect::hiss (t.audio, fs, 1.85, 1.98, 0.2f, 5000);                                                                                                          // "s", and the third note
        const Song s (fs, t.audio);
        check (s.heard.notes.size() == 3 && s.a().hisses.size() == 1, "Notes: three notes and an s (" + juce::String ((int) s.heard.notes.size()) + ", " + juce::String ((int) s.a().hisses.size()) + ")");
        if (s.heard.notes.size() != 3 || s.a().hisses.size() != 1) return;
        check (tn::hissesOf (s.a(), s.heard.notes) == std::vector<int> { 2 }, "Notes: the s belongs to the note it leads into");
        {
            auto n = s.heard.notes;
            n[1].mute = true;
            const auto b = s.with (n);
            check (levelDb (b, fs, 0.93, 1.45) < -150 && apart (s.audio, b, fs, 0, 0.89) == 0.0 && apart (s.audio, b, fs, 1.55, 3.0) == 0.0, "Notes: a note that is muted is silent, and nothing else is");
        }
        {
            auto n = s.heard.notes;
            n[0].fadeOut = 0.3; n[1].fadeIn = 0.2;
            const auto b = s.with (n);
            const auto by = [&] (double at) { return levelDb (b, fs, at - 0.01, at + 0.01) - levelDb (s.audio, fs, at - 0.01, at + 0.01); };
            check (std::abs (by (n[0].end - 0.15) + 6.02) < 0.4 && by (n[0].end - 0.02) < -25 && std::abs (by (n[1].start + 0.1) + 6.02) < 0.4 && std::abs (by (1.3)) < 0.05 && std::abs (by (0.5)) < 0.05,
                   "Notes: fades: 6 dB down half way (" + two (by (n[0].end - 0.15)) + " and " + two (by (n[1].start + 0.1)) + "), the rest of the notes as it was");
            double jump = 0;
            for (int i = (int) (0.85 * fs); i < (int) (0.95 * fs); ++i) jump = juce::jmax (jump, (double) std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
            check (jump < 0.05, "Notes: and no click where the one fade meets the other (" + juce::String (jump, 3) + ")");
        }
        {
            auto n = s.heard.notes;
            n[2].hissDb = -6.0;
            const auto b = s.with (n);
            const double by = levelDb (b, fs, 1.88, 1.95) - levelDb (s.audio, fs, 1.88, 1.95);
            check (std::abs (by + 6.0) < 0.1 && apart (s.audio, b, fs, 2.05, 3.0) == 0.0 && apart (s.audio, b, fs, 0, 1.8) == 0.0, "Notes: the s 6 dB down (" + two (by) + "), the tone as it was");
            const auto touched = tn::touched (s.a(), n);
            check (touched.size() == 1 && touched[0].end < 2.1, "Notes: and only the s is made again");
        }
        {
            auto n = s.heard.notes;
            const auto l = [&] (const std::vector<tn::Note>& v, int i) { return tn::loudnessOf (s.a(), v[(size_t) i]) + v[(size_t) i].gainDb; };
            const double before = l (n, 0) - l (n, 2);
            tn::levelNotes (n, s.a(), 0.5);
            const double after = l (n, 0) - l (n, 2);
            const auto b = s.with (n);
            const double heard = levelDb (b, fs, 0.4, 0.8) - levelDb (b, fs, 2.1, 2.5);
            check (before > 9 && std::abs (after - 0.5 * before) < 0.1 && std::abs (heard - after) < 1.5, "Notes: brought half way to each other they differ by half as much (" + two (before) + " dB, then " + two (after) + ", heard " + two (heard) + ")");
        }
    }

    inline void times()
    {
        const double fs = 48000.0;
        // a note with a tick in its middle, and one that touches it
        auto audio = legato (fs, 0.4, 2.0, 4.0, [] (double t) { return t < 1.4 ? 60.0 : 63.0; });
        const auto third = legato (fs, 2.6, 3.0, 4.0, [] (double) { return 60.0; });
        audio.addFrom (0, 0, third, 0, 0, audio.getNumSamples());
        for (int i = 0; i < (int) (0.02 * fs); ++i) audio.setSample (0, (int) (0.9 * fs) + i, 0.0f);                                  // 20 ms of nothing, at 0.9
        const Song s (fs, audio);
        std::vector<tn::Note> n;
        for (auto x : s.heard.notes) n.push_back (x);
        // (the gap may have made two of it: put together, as a user would)
        while (n.size() > 3 && tn::mergeWithNext (n, s.a(), 0)) {}
        check (n.size() == 3 && std::abs (n[0].end - 1.4) < 0.02, "Notes: a long note, one that touches it and one apart (" + juce::String ((int) n.size()) + ")");
        if (n.size() != 3) return;
        const auto quiet = [&] (const juce::AudioBuffer<float>& b, double from, double to) { double at = 0, least = 1e9; for (double x = from; x < to; x += 0.001) if (const double l = levelDb (b, fs, x, x + 0.012); l < least) { least = l; at = x + 0.006; } return at; };
        const double was = quiet (s.audio, 0.6, 1.2);
        {
            auto m = n;
            const double u = (was - m[0].start) / (m[0].end - m[0].start);
            m[0].inside = { { u, u + 0.15 } };
            const auto b = s.with (m);
            const double is = quiet (b, 0.6, 1.3), want = was + 0.15 * (m[0].end - m[0].start);
            check (std::abs (is - want) < 0.008, "Notes: a place in a note goes where it is put (" + juce::String (juce::roundToInt (1000 * (is - want))) + " ms off)");
            const Line l (b, fs);
            check (apart (s.audio, b, fs, 0, 0.3) == 0.0 && apart (s.audio, b, fs, 1.46, 4.0) == 0.0 && std::abs (l.at (0.6) - 60) < 0.05 && std::abs (l.at (1.3) - 60) < 0.05, "Notes: its two ends stay, and its pitch");
            // cut there, both halves are where they were
            auto cut = m;
            check (tn::splitNote (cut, s.a(), 0, m[0].start + 0.3 * (m[0].end - m[0].start)) && cut[0].inside.empty() && cut[1].inside.size() == 1, "Notes: cut before that place");
            const double again = quiet (s.with (cut), 0.6, 1.3);
            check (std::abs (again - is) < 0.004, "Notes: it is still there");
        }
        // held together, and free
        {
            auto m = n;
            m[1].newStart = m[1].start + 0.2; m[1].newEnd = m[1].end;
            const auto together = tn::placed (m, 4.0);
            check (std::abs (together[0].second - together[1].first) < 1.0e-6 && together[0].second > 1.55, "Notes: an edge between two notes that touch is one edge");
            m[0].apart = true;
            const auto free = tn::placed (m, 4.0);
            check (free[0].second == m[0].end && std::abs (free[1].first - m[1].start - 0.2) < 1.0e-6, "Notes: when they are free of each other the other stays");
            const auto b = s.with (m);
            check (levelDb (b, fs, 1.43, 1.56) < -100, "Notes: and there is silence between them (" + two (levelDb (b, fs, 1.43, 1.56)) + " dB)");
            check (apart (s.audio, b, fs, 0.0, 1.38) == 0.0, "Notes: the one before is as it was, to the bit");
            double jump = 0;
            for (int i = (int) (1.39 * fs); i < (int) (1.44 * fs); ++i) jump = juce::jmax (jump, (double) std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
            check (jump < 0.12, "Notes: it dies away without a click (" + juce::String (jump, 3) + ")");
            m[1].newStart = m[1].start - 0.2;
            check (tn::placed (m, 4.0)[1].first >= m[0].end - 1.0e-9, "Notes: free or not, they do not cross");
        }
        // copies
        {
            auto m = n;
            auto c = n[2];
            c.copy = true; c.newStart = 3.3; c.newEnd = 3.3 + c.end - c.start; c.id = 99;
            m.push_back (c);
            const auto b = s.with (m);
            check (apart (s.audio, b, fs, c.start + 0.001, c.end - 0.001, 3.3 - c.start) < 1.0e-7 && apart (s.audio, b, fs, 0, 3.28) == 0.0 && apart (s.audio, b, fs, c.newEnd + 0.02, 4.0) == 0.0,
                   "Notes: a copy is the note it was made of, somewhere else, and nothing else is touched");
            m.back().pitchOffset = 4; m.back().newEnd = m.back().newStart + 0.6;
            const auto b2 = s.with (m);
            const Line l (b2, fs);
            check (std::abs (l.at (3.6) - 64) < 0.03 && std::abs (l.at (3.8) - 64) < 0.03 && std::abs (l.at (2.8) - 60) < 0.03, "Notes: moved up and made longer it is that, and the one it was made of stays");
            // over another note it takes its place
            m.back() = c; m.back().newStart = 0.6; m.back().newEnd = 0.6 + c.end - c.start;
            const auto b3 = s.with (m);
            check (apart (s.audio, b3, fs, c.start + 0.001, c.end - 0.001, 0.6 - c.start) < 1.0e-7, "Notes: put over another note it is heard in its place");
            const auto t1 = tn::touched (s.a(), m);
            m[0].pitchOffset = 1;
            const auto t2 = tn::touched (s.a(), m);
            check (t1.size() == 1 && t2.size() == 1 && ! (t1[0] == t2[0]), "Notes: what lies under a copy is part of what is made with it");
            auto cut = m;
            check (tn::splitNote (cut, s.a(), 3, 2.8) && cut[4].copy && std::abs (cut[4].newStart - (0.6 + 2.8 - c.start)) < 1.0e-9 && ! tn::mergeWithNext (cut, s.a(), 3), "Notes: a copy can be cut");
        }
    }

    /** A note in the hand: heard with the next block, at the pitch it is dragged to, in its own colour. */
    inline void held()
    {
        for (const double fs : { 48000.0, 96000.0 })
        {
            const double out = 48000.0;
            const Song s (fs, legato (fs, 0.3, 1.9, 2.2, [] (double t) { return 55.0 + 0.3 * std::sin (t * 34.0); }));
            const auto& n = s.heard.notes.front();
            const auto disk = tn::onDisk (s.audio, fs);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto sound = tn::HeldNote::of (*disk, s.a(), n, 1.0);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            check (sound != nullptr && sound->periods.size() > 200, "Notes: a note is ready to be held (" + juce::String (sound != nullptr ? (int) sound->periods.size() : 0) + " periods, " + two (took) + " ms)");
            if (sound == nullptr) return;
            const auto centroid = [&] (const juce::AudioBuffer<float>& b, double rate, double from)                      // where its loudest part of the spectrum is, over 350 Hz: the colour
            {
                const int len = (int) (0.2 * rate), at = (int) (from * rate);
                double sum = 0, all = 0;
                for (double hz = 350; hz < 1600; hz += 5)
                {
                    double re = 0, im = 0;
                    for (int i = 0; i < len; ++i) { const double w = juce::MathConstants<double>::twoPi * hz * i / rate, h = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / len), v = h * b.getSample (0, at + i); re += v * std::cos (w); im += v * std::sin (w); }
                    const double p = re * re + im * im;
                    sum += hz * p; all += p;
                }
                return sum / juce::jmax (1.0e-20, all);
            };
            const double own = centroid (s.audio, fs, 0.9), loud = levelDb (s.audio, fs, 0.8, 1.2);
            for (const double by : { 0.0, 5.0, -4.0, 12.0 })
            {
                tn::HeldNote h;
                h.prepareToPlay (256, out);
                h.hold (sound, 1.0, by, 0.0, 0.0);
                juce::AudioBuffer<float> b (1, (int) (1.0 * out));
                b.clear();
                for (int i = 0; i + 256 <= b.getNumSamples(); i += 256) { if (i > 0.7 * out) h.letGo(); h.getNextAudioBlock ({ &b, i, 256 }); }
                const Line l (b, out);
                double most = 0;
                for (double t = 0.1; t < 0.65; t += 0.005) most = juce::jmax (most, std::abs (l.at (t) - 55.0 - by));
                check (most < 0.45, "Notes: held " + juce::String (by, 0) + " semitones away it sounds there (within " + two (100 * most) + " cents, 30 of them its vibrato; " + juce::String (fs / 1000, 0) + " kHz)");
                const double colour = centroid (b, out, 0.3), level = levelDb (b, out, 0.2, 0.6);
                check (std::abs (level - loud) < 3.5 && std::abs (colour / own - 1.0) < 0.25, "Notes: as loud (" + two (level - loud) + " dB) and with the colour of the voice (" + juce::String (juce::roundToInt (colour)) + " Hz, sung " + juce::String (juce::roundToInt (own)) + ")");
                check (levelDb (b, out, 0.0, 0.03) > loud - 12 && levelDb (b, out, 0.8, 0.98) < -150 && ! h.isSounding(), "Notes: it is there within 30 ms and gone when it is let go");
            }
        }
    }

    inline void saved()
    {
        tn::Note n;
        n.id = 7; n.start = 1; n.end = 2; n.centre = 60.5; n.firstFrame = 10; n.lastFrame = 40;
        n.mute = n.apart = n.copy = true; n.fadeIn = 0.1; n.fadeOut = 0.2; n.hissDb = -4; n.glide = 0.12; n.seat = -12; n.newStart = 5; n.newEnd = 6.5;
        n.inside = { { 0.25, 0.4 }, { 0.75, 0.8 } }; n.drawn = { { 0.1, -1.5 }, { 0.3, 2.25 } };
        const auto x = tn::toState (n);
        const auto m = tn::noteFrom (juce::ValueTree::fromXml (*x.createXml()));
        check (tn::toState (m).isEquivalentTo (tn::toState (tn::noteFrom (tn::toState (m)))) && m.mute && m.apart && m.copy && m.fadeIn == 0.1 && m.fadeOut == 0.2 && m.hissDb == -4 && m.glide == 0.12 && m.seat == -12
                   && m.inside == n.inside && m.drawn == n.drawn && m.newEnd == 6.5, "Notes: all of it is saved with the clip and comes back");
        const auto old = tn::noteFrom (juce::ValueTree::fromXml ("<NOTE n=\"1\" s=\"0.5\" e=\"1\" c=\"60\" f0=\"1\" f1=\"9\"/>"));
        check (! old.edited() && old.glide < 0 && ! old.copy, "Notes: a list that was saved before opens as it was");
        const auto bad = tn::noteFrom (juce::ValueTree::fromXml ("<NOTE n=\"1\" s=\"0.5\" e=\"1\" c=\"60\" cp=\"1\" in=\"0.5 0.9 0.6 0.2 x\" dr=\"9 9\"/>"));
        check (bad.inside.size() == 1 && bad.newEnd > bad.newStart && bad.drawn.size() == 1, "Notes: and one that is damaged does no harm");
    }

    /** The editor itself, with the mouse and the keys: what each gesture does, one step of Undo each. */
    inline void inTheHand (te::Engine& engine, const juce::File& dir)
    {
        namespace sp = tonkori::spectral;
        using E = tonkori::ui::NotesEditor;
        const double fs = 48000.0;
        const auto d = dir.getChildFile ("notes in the hand");
        d.deleteRecursively(); d.createDirectory();
        setenv ("TONKORI_NOTES_KEPT", d.getChildFile ("kept").getFullPathName().toRawUTF8(), 1);
        // A3, C4 and E4 in one breath, a D4 that is flat by 30 cents, and an s before the last
        auto b = legato (fs, 0.3, 2.1, 4.6, [] (double t) { return t < 0.9 ? 57.0 : t < 1.5 ? 60.0 : 64.0; });
        for (auto& [s, e, m] : { std::tuple<double, double, double> { 2.4, 3.0, 61.7 }, { 3.3, 4.2, 57.0 } }) { const auto x = legato (fs, s, e, 4.6, [m] (double) { return m; }); b.addFrom (0, 0, x, 0, 0, b.getNumSamples()); }
        notesdetect::hiss (b, fs, 3.14, 3.28, 0.2f, 5000);
        const auto file = d.getChildFile ("five notes.wav");
        writeWav (file, b, fs, 24);
        auto edit = aaftest::freshEdit (engine, d.getChildFile ("hand.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("five notes", file, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (5.6) }, {} }, false);
        auto& um = edit->getUndoManager();
        sp::Keeper keeper (*edit);
        tn::HeldNote voice;
        voice.prepareToPlay (256, fs);
        const auto sounds = [&] { juce::AudioBuffer<float> x (2, 1024); x.clear(); voice.getNextAudioBlock ({ &x, 0, 1024 }); return x.getMagnitude (0, 1024) > 0.01f; };
        bool playing = false;
        double head = 0;
        juce::String said;
        E::Hooks h;
        h.edit = [&] { return edit.get(); };
        h.selectedClip = [&] { return (te::AudioClipBase*) c.get(); };
        h.keeper = [&] { return &keeper; };
        h.playhead = [&] { return head; };
        h.snap = [] (double t, bool force) { const double g = std::round (t * 4.0) / 4.0; return force || std::abs (g - t) < 0.03 ? g : t; };                      // a grid of 250 ms
        h.say = [&] (const juce::String& s) { said = s; };
        h.voice = [&] { return &voice; };
        h.playing = [&] { return playing; };
        {
            E e (std::move (h));
            e.setSize (1200, 420);
            for (int i = 0; i < 400 && (e.isLooking() || e.all().empty()); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            e.setFollowing (false);
            e.fit();
            check (e.all().size() == 5, "The note editor shows five notes (" + juce::String ((int) e.all().size()) + ")");
            if (e.all().size() == 5)
            {
                std::vector<int> ids;
                for (auto& n : e.all()) ids.push_back (n.id);
                const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
                const auto event = [&] (juce::Point<float> at, juce::Point<float> from, bool dragged, int clicks, juce::ModifierKeys mods)
                {
                    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &e, &e, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), clicks, dragged);
                };
                bool heard = false;
                const auto drag = [&] (juce::Point<float> a, juce::Point<float> z, int more = 0)
                {
                    const auto mods = left.withFlags (more);
                    heard = false;
                    e.mouseDown (event (a, a, false, 1, mods));
                    for (int i = 1; i <= 10; ++i) { e.mouseDrag (event (a + (z - a) * (0.1f * (float) i), a, true, 1, mods)); if (i == 4) heard = sounds(); }
                    e.mouseUp (event (z, a, true, 1, mods));
                };
                const auto twice = [&] (juce::Point<float> a) { e.mouseDown (event (a, a, false, 1, left)); e.mouseUp (event (a, a, false, 1, left)); e.mouseDown (event (a, a, false, 2, left)); e.mouseDoubleClick (event (a, a, false, 2, left)); e.mouseUp (event (a, a, false, 2, left)); };
                const auto key = [&] (int code, int mods = 0, juce::juce_wchar text = 0) { return e.keyPressed (juce::KeyPress (code, juce::ModifierKeys (mods), text)); };
                const auto note = [&] (int k) { for (auto& n : e.all()) if (n.id == ids[(size_t) k]) return n; return tn::Note(); };
                const auto row = [&] { return e.boundsOf (ids[0]).getHeight(); };
                const auto undoes = [&] { um.undo(); juce::MessageManager::getInstance()->runDispatchLoopUntil (5); e.showAgain(); return ! tn::listOf (*c).isValid(); };                     // one step, and it is as it was

                // its middle, a tone up: heard on the way
                e.setScale (0, 0);
                drag (e.placeOf (ids[1]), e.placeOf (ids[1]).translated (0, -2 * row()));
                check (std::abs (note (1).pitchOffset - 2.0) < 0.02 && heard && ! voice.isHeld(), "Dragged up two rows a note is 2 higher (" + two (note (1).pitchOffset) + "), and it was heard on the way");
                check (undoes(), "One Undo takes it back");
                playing = true; sounds(); voice.letGo(); for (int i = 0; i < 20; ++i) sounds();
                drag (e.placeOf (ids[1]), e.placeOf (ids[1]).translated (0, -2 * row()));
                check (! heard, "While the session plays, it is the session that is heard");
                playing = false;
                undoes();

                // to the scale, in one double-click; all of it with one key
                twice (e.placeOf (ids[3]).translated (0, 0.2f * row()));
                check (std::abs (note (3).editedCentre() - 62.0) < 0.01 && e.all().size() == 5, "A double-click brings a note to the scale (" + two (note (3).editedCentre()) + ")");
                check (undoes(), "One Undo takes it back");
                e.select ({});
                key (juce::KeyPress::returnKey);
                check (std::abs (note (3).editedCentre() - 62.0) < 0.01 && ! note (0).edited(), "Return brings every note to the scale, and leaves those that are there alone");
                undoes();
                // in its upper third: split
                twice (e.placeOf (ids[4]).translated (0, -0.3f * row()));
                check (e.all().size() == 6, "A double-click in the upper third of a note splits it");
                undoes();

                // the ring between two notes
                const auto ring = e.ringOf (ids[0]);
                check (ring.has_value() && ! e.ringOf (ids[3]).has_value() && e.under (*ring).second == E::Zone::slide, "There is a ring between two notes that touch, and none where there is a gap");
                if (ring)
                {
                    drag (*ring, ring->translated (30, 0));
                    const double was = note (0).glide;
                    check (was > 0.1, "Pulled aside, the way to the next note is longer (" + juce::String (juce::roundToInt (1000 * was)) + " ms)");
                    twice (*ring);
                    check (note (0).glide < 0, "A double-click on it: as it was sung");
                    undoes(); undoes();
                }

                // a top corner
                const auto box = e.boundsOf (ids[4]);
                drag (box.getTopRight().translated (-4, 0.2f * row()), box.getTopRight().translated (-64, 0.2f * row()));
                check (note (4).fadeOut > 0.1 && note (4).fadeIn == 0, "Its top right corner pulled in is a fade out (" + juce::String (juce::roundToInt (1000 * note (4).fadeOut)) + " ms)");
                check (undoes(), "One Undo takes it back");

                // an end: the neighbour's comes with it, or stays when they are free
                const auto second = e.boundsOf (ids[1]);
                drag (juce::Point<float> (second.getX() + 2, second.getCentreY() + 0.2f * row()), juce::Point<float> (second.getX() + 42, second.getCentreY() + 0.2f * row()));
                check (e.boundsOf (ids[0]).getRight() > second.getX() + 20 && std::abs (e.boundsOf (ids[0]).getRight() - e.boundsOf (ids[1]).getX()) < 1.0f, "Its beginning pulled later, the note before it is that much longer");
                undoes();

                // Option leaves a copy
                drag (e.placeOf (ids[4]), e.placeOf (ids[4]).translated (-120, 0), juce::ModifierKeys::altModifier);
                check (e.all().size() == 6 && e.all().back().copy && ! note (4).edited() && e.chosen().size() == 1 && *e.chosen().begin() == e.all().back().id && e.all().back().newStart < note (4).start - 0.2, "Dragged with Option it stays, and a copy of it goes");
                check (undoes(), "One Undo takes it away");
                e.select ({ ids[0], ids[1] });
                check (key ('c', juce::ModifierKeys::commandModifier), "Copied");
                head = 1.0 + 2.2;
                check (key ('v', juce::ModifierKeys::commandModifier) && e.all().size() == 7 && std::abs (e.all()[5].newStart - 2.2) < 0.001 && e.chosen().size() == 2, "Pasted at the cursor, both, and chosen");
                key (juce::KeyPress::deleteKey);
                check (e.all().size() == 5, "Delete: a copy goes");
                undoes(); undoes();
                e.select ({ ids[3] });
                check (key ('d', juce::ModifierKeys::commandModifier) && e.all().size() == 6 && std::abs (e.all().back().newStart - note (3).end) < 0.001, "Duplicated, it follows itself");
                undoes();

                // the pen
                e.setTool (E::Tool::draw);
                const auto last = e.boundsOf (ids[4]);
                drag ({ last.getX() + 0.3f * last.getWidth(), last.getCentreY() - row() }, { last.getX() + 0.7f * last.getWidth(), last.getCentreY() + row() }, juce::ModifierKeys::shiftModifier);
                {
                    const auto n = note (4);
                    check (n.drawn.size() == 2 && std::abs (n.drawn[0].first - 0.3) < 0.02 && std::abs (n.drawn[1].first - 0.7) < 0.02 && std::abs (n.drawn[0].second - 1.0) < 0.1 && std::abs (n.drawn[1].second + 1.0) < 0.1 && heard, "Drawn with Shift the pitch is a straight line, and heard as it is drawn (" + tn::written (n.drawn) + ")");
                    check (keeper.finish (30000), "It is made");
                    const Line l (spectraltest::readAll (sp::beforeWarp (*c)), fs);
                    check (std::abs (l.at (n.start + 0.4 * (n.end - n.start)) - 57.5) < 0.06, "And it is what the clip plays (" + two (l.at (n.start + 0.4 * (n.end - n.start))) + ")");
                }
                twice (e.placeOf (ids[4]));
                check (note (4).drawn.empty(), "A double-click with it: as it was sung");
                undoes(); undoes();

                // a place in a note
                e.setTool (E::Tool::inside);
                drag (e.placeOf (ids[4]), e.placeOf (ids[4]).translated (30, 0));
                check (note (4).inside.size() == 1 && note (4).inside[0].second > note (4).inside[0].first + 0.05 && note (4).newStart < 0, "A place in a note is pulled later, and its ends stay (" + tn::written (note (4).inside) + ")");
                undoes();

                // the level of its s
                e.setTool (E::Tool::level);
                const auto hiss_ = juce::Point<float> (e.xOfSession (1.0 + 3.21), e.placeOf (ids[4]).y);
                check (e.under (hiss_).first == ids[4], "Its s is part of the note");
                drag (hiss_, hiss_.translated (0, 60));
                check (note (4).hissDb < -4 && note (4).gainDb == 0, "On its s the level is that of the s (" + two (note (4).hissDb) + " dB)");
                undoes();

                // keys
                e.setTool (E::Tool::pitchTime);
                e.select ({ ids[1] });
                key ('0', 0, '0'); const bool muted = note (1).mute; key ('0', 0, '0');
                check (muted && ! note (1).mute, "0 mutes a note, and brings it back");
                key ('v', 0, 'v'); const double flat = note (1).modulationAmount; key ('v', 0, 'v');
                key ('d', 0, 'd'); const double straight = note (1).driftAmount; key ('d', 0, 'd');
                check (flat == 0 && straight == 0 && ! note (1).edited(), "V and D take its vibrato and its drift out, and bring them back");
                key ('3', 0, '3');
                check (e.under (e.placeOf (ids[1])).second != E::Zone::slide && said == "Draw", "3 is the pen");
                key ('1', 0, '1');
                for (int i = 0; i < 6; ++i) um.undo();
                e.showAgain();
                e.select ({ ids[3] });
                key (juce::KeyPress::rightKey);
                check (std::abs (e.placesOf (ids[3]).first - 2.5) < 0.002, "The right arrow brings its beginning to the next line of the grid (" + two (e.placesOf (ids[3]).first) + ")");
                key (juce::KeyPress::rightKey, juce::ModifierKeys::commandModifier);
                check (std::abs (e.placesOf (ids[3]).first - 2.501) < 0.0005, "With Cmd by a millisecond");
                undoes(); undoes();
                key (juce::KeyPress::rightKey, juce::ModifierKeys::altModifier);
                check (e.chosen() == std::set<int> { ids[4] }, "With Option the next note is chosen");

                // everything a note can have is heard: each of these alone makes another file than the one before
                {
                    e.select ({ ids[4] });
                    e.transpose (1.0, false);
                    keeper.finish (30000);
                    std::set<juce::String> files { sp::beforeWarp (*c).getFullPathName() };
                    const std::vector<std::pair<const char*, std::function<void (tn::Note&)>>> each { { "mute", [] (auto& n) { n.mute = true; } }, { "loud again", [] (auto& n) { n.mute = false; n.fadeIn = 0.1; } }, { "fade out", [] (auto& n) { n.fadeOut = 0.1; } },
                        { "the s", [] (auto& n) { n.hissDb = -9; } }, { "drawn", [] (auto& n) { n.drawn = { { 0.2, 1.0 }, { 0.6, -1.0 } }; } }, { "a handle", [] (auto& n) { n.inside = { { 0.5, 0.6 } }; } } };
                    juce::String same;
                    for (auto& [what, how] : each) { e.change ("Note", how); keeper.finish (30000); if (! files.insert (sp::beforeWarp (*c).getFullPathName()).second) same << " " << what; }
                    e.select ({ ids[0] });
                    e.change ("Note", [] (auto& n) { n.glide = 0.15; }); keeper.finish (30000);
                    if (! files.insert (sp::beforeWarp (*c).getFullPathName()).second) same << " slide";
                    e.duplicateChosen(); keeper.finish (30000);
                    if (! files.insert (sp::beforeWarp (*c).getFullPathName()).second) same << " copy";
                    check (same.isEmpty(), "Whatever is changed of a note is heard: each makes the clip play another file" + (same.isEmpty() ? juce::String() : " (not:" + same + ")"));
                    for (int i = 0; i < 9; ++i) um.undo();
                    keeper.finish (30000);
                    e.showAgain();
                    check (! tn::listOf (*c).isValid() && sp::beforeWarp (*c) == file, "Nine Undos, and the clip plays its recording");
                }

                // figures, both ways
                using F = tonkori::ui::NoteFigures::Figure;
                e.select ({ ids[3] });
                const bool set = e.setFigure (F::pitch, "D4 +10") && e.setFigure (F::level, "-3") && e.setFigure (F::vibrato, "-50 %") && e.setFigure (F::fadeIn, "40");
                check (set && std::abs (note (3).editedCentre() - 62.1) < 0.001 && note (3).gainDb == -3 && note (3).modulationAmount == -0.5 && note (3).fadeIn == 0.04 && e.figure (F::pitch) == "D4 +10" && e.figure (F::level) == "-3.0 dB",
                       "Its figures can be typed (" + e.figure (F::pitch) + ", " + e.figure (F::level) + ", " + e.figure (F::vibrato) + ")");
                check (! e.setFigure (F::pitch, "x") && e.setFigure (F::level, "mute") && note (3).mute && e.figure (F::level) == "muted", "What cannot be read changes nothing; 'mute' mutes");
                e.select ({ ids[3], ids[4] });
                check (e.figure (F::pitch) == "-" && e.figuresCount() == 2, "Where they differ there is a dash");
                for (int i = 0; i < 5; ++i) um.undo();
                e.showAgain();
                check (! tn::listOf (*c).isValid(), "Each was one step of Undo");
                // all of it drawn
                e.select ({ ids[1], ids[4] });
                const auto picture = e.createComponentSnapshot (e.getLocalBounds());
                check (picture.isValid(), "It is drawn");
            }
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        d.deleteRecursively();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        std::cout << "[264] Notes: what can be done to a note" << std::endl;
        slides();
        pitches();
        levels();
        times();
        held();
        saved();
        inTheHand (engine, dir);
    }
}

#pragma once

#include "notes/Detect.h"
#include <optional>

/*  From pitches to notes that are where they were sung: each starts on its attack, or where the pitch passes from one note to the
    next, and its pitch is the one it holds, not the scoop into it nor the fall out of it. And the key a take is in, and what it
    is tuned to. */
namespace tonkori::notes
{
    /** The pitch a note holds: the slow line of it (a vibrato averages out), weighed by how loud it is and how still. */
    inline double heldPitch (const Analysis& a, const Note& note)
    {
        const auto& f = a.frames;
        const int from = juce::jmax (0, note.firstFrame), to = juce::jmin ((int) f.size() - 1, note.lastFrame), n = to - from + 1;
        if (n <= 0) return note.centre;
        const double step = a.hop / a.sampleRate;
        const int half = juce::jmax (1, (int) std::round (0.09 / step)), side = juce::jmax (1, (int) std::round (0.04 / step));
        std::vector<double> sum ((size_t) n + 1, 0.0), count ((size_t) n + 1, 0.0), slow ((size_t) n, 0.0);
        for (int i = 0; i < n; ++i)
        {
            const float m = f[(size_t) (from + i)].midi;
            sum[(size_t) i + 1] = sum[(size_t) i] + (m > 0 ? m : 0.0f); count[(size_t) i + 1] = count[(size_t) i] + (m > 0 ? 1.0 : 0.0);
        }
        for (int i = 0; i < n; ++i)
        {
            const int h = juce::jmin (half, i, n - 1 - i);                             // both sides alike, so that a slope does not lean on it
            const double c = count[(size_t) (i + h + 1)] - count[(size_t) (i - h)];
            slow[(size_t) i] = c > 0 ? (sum[(size_t) (i + h + 1)] - sum[(size_t) (i - h)]) / c : 0.0;
        }
        struct Said { double pitch, weight; };
        std::vector<Said> said;
        double all = 0;
        for (int i = 0; i < n; ++i)
        {
            const auto& fr = f[(size_t) (from + i)];
            if (fr.midi <= 0 || slow[(size_t) i] <= 0) continue;
            const int l = juce::jmax (0, i - side), r = juce::jmin (n - 1, i + side);
            const double slope = r > l && slow[(size_t) l] > 0 && slow[(size_t) r] > 0 ? (slow[(size_t) r] - slow[(size_t) l]) / ((r - l) * step) : 0.0;      // semitones a second
            const double edge = juce::jmin (1.0, (i + 1) * step / 0.1, (n - i) * step / 0.1);         // (near the ends the average is over less than a vibrato's turn)
            const double w = std::pow (10.0, 0.05 * fr.levelDb) * fr.confidence * edge * edge / (1.0 + juce::square (slope / 2.0));
            if (w <= 0) continue;
            said.push_back ({ slow[(size_t) i], w });
            all += w;
        }
        if (said.empty()) return note.centre;
        std::sort (said.begin(), said.end(), [] (const Said& x, const Said& y) { return x.pitch < y.pitch; });
        double middle = said.back().pitch, run = 0;
        for (auto& s : said) if ((run += s.weight) >= 0.5 * all) { middle = s.pitch; break; }
        double top = 0, under = 0;
        for (auto& s : said) if (std::abs (s.pitch - middle) < 0.3) { top += s.pitch * s.weight; under += s.weight; }
        return under > 0 ? top / under : middle;
    }

    /** The way into a note, out of it, or from one to the next is not a note: a short stretch whose pitch is on the move all the
        time, with no attack at the end that touches, goes with the note it leads to (or came from). */
    inline void joinGlides (std::vector<Note>& notes, const Detected& found)
    {
        const auto& a = found.analysis;
        const double step = a.hop / a.sampleRate;
        auto attackAt = [&] (double t)
        {
            auto i = std::lower_bound (found.attacks.begin(), found.attacks.end(), t - 0.04, [] (const Attack& k, double v) { return k.time < v; });
            return i != found.attacks.end() && i->time <= t + 0.04;
        };
        auto touch = [&] (const Note& l, const Note& r) { return r.start - l.end < 1.5 * step; };
        auto moving = [&] (const Note& n)                                      // the way its pitch goes, semitones; 0 when it rests somewhere
        {
            const int len = n.lastFrame - n.firstFrame + 1;
            if ((n.end - n.start) > 0.13 || len < 4) return 0.0;
            auto at = [&] (double part) { const auto& f = a.frames[(size_t) juce::jlimit (0, (int) a.frames.size() - 1, n.firstFrame + (int) std::lround (part * (len - 1)))]; return (double) f.midi; };
            const double p = at (0.15), q = at (0.5), r = at (0.85);
            return p > 0 && q > 0 && r > 0 && (q - p) * (r - q) > 0 && std::abs (r - p) > 0.6 && juce::jmin (std::abs (q - p), std::abs (r - q)) > 0.2 ? r - p : 0.0;
        };
        std::vector<Note> out;
        out.reserve (notes.size());
        std::optional<Note> way;                                               // a stretch on its way to the next note
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto n = notes[i];
            const double goes = moving (n);
            const bool leads = i + 1 < notes.size() && touch (n, notes[i + 1]) && ! attackAt (notes[i + 1].start) && (notes[i + 1].centre - n.centre) * goes > 0;
            const bool came = ! leads && ! way && ! out.empty() && touch (out.back(), n) && ! attackAt (n.start) && (n.centre - out.back().centre) * goes > 0;
            if (goes != 0 && leads) { if (! way) way = n; continue; }
            if (goes != 0 && came) { out.back().end = n.end; out.back().lastFrame = n.lastFrame; continue; }
            if (way) { n.start = way->start; n.firstFrame = way->firstFrame; way.reset(); }
            out.push_back (n);
        }
        notes = std::move (out);
    }

    /** Puts each note's start on its attack, or where the pitch crosses over from the note before; and its centre on what it holds. */
    inline void settle (std::vector<Note>& notes, const Detected& found)
    {
        const auto& a = found.analysis;
        const double step = a.hop / a.sampleRate;
        for (auto& n : notes) n.centre = heldPitch (a, n);
        size_t next = 0;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto& n = notes[i];
            const bool touches = i > 0 && n.start - notes[i - 1].end < 1.5 * step;
            const double early = touches ? 0.045 : 0.06, late = 0.045;
            while (next < found.attacks.size() && found.attacks[next].time < n.start - early) ++next;
            const Attack* best = nullptr;
            for (size_t k = next; k < found.attacks.size() && found.attacks[k].time <= n.start + late; ++k)
                if (best == nullptr || found.attacks[k].strength > best->strength) best = &found.attacks[k];
            double at = n.start;
            if (best != nullptr) at = best->time;
            else if (touches)
            {
                // the crossing nearest to where it was cut
                const double half = 0.5 * (notes[i - 1].centre + n.centre), up = n.centre > notes[i - 1].centre ? 1.0 : -1.0;
                double nearest = 0.06;
                for (int k = n.firstFrame - (int) (0.06 / step); k <= n.firstFrame + (int) (0.06 / step); ++k)
                {
                    if (k < 0 || k + 1 >= (int) a.frames.size()) continue;
                    const double p = a.frames[(size_t) k].midi, q = a.frames[(size_t) k + 1].midi;
                    if (p <= 0 || q <= 0 || (p - half) * up > 0 || (q - half) * up <= 0) continue;
                    const double t = a.frameTime (k) + step * (half - p) / (q - p);
                    if (std::abs (t - n.start) < nearest) { nearest = std::abs (t - n.start); at = t; }
                }
            }
            const double least = i > 0 ? notes[i - 1].start + 0.03 : 0.0;
            at = juce::jlimit (juce::jmin (least, n.start), juce::jmax (n.start, n.end - 0.03), at);
            if (i > 0 && (touches || at < notes[i - 1].end)) notes[i - 1].end = at;
            n.start = at;
        }
    }

    //==============================================================================
    /** What a take is in, and tuned to. */
    struct KeyFound
    {
        int root = -1;                         // 0 C ... 11 B; -1: there are no notes to tell by
        bool minor = false;
        double reference = 440.0;              // Hz of its A4
        double sure = 0;                       // how far ahead of the next best key, 0 to 1
    };

    inline KeyFound findKey (const std::vector<Note>& notes)
    {
        KeyFound k;
        // what it is tuned to: where between the semitones its notes lie
        double x = 0, y = 0, all = 0;
        for (auto& n : notes)
        {
            const double w = juce::jmin (2.0, n.end - n.start), t = 2.0 * juce::MathConstants<double>::pi * (n.centre - std::floor (n.centre));
            x += w * std::cos (t); y += w * std::sin (t); all += w;
        }
        if (all <= 0) return k;
        const double off = std::atan2 (y, x) / (2.0 * juce::MathConstants<double>::pi);         // semitones, -0.5 to 0.5
        if (std::hypot (x, y) > 0.3 * all) k.reference = midiToHz (69.0 + off);
        else k.reference = 440.0;                                                                // (they lie anywhere: it says nothing)
        const double shift = k.reference == 440.0 ? 0.0 : off;
        // how long each pitch class sounds; the note it ends on counts twice
        std::array<double, 12> long_ {};
        for (size_t i = 0; i < notes.size(); ++i)
            long_[(size_t) ((((int) std::lround (notes[i].centre - shift)) % 12 + 12) % 12)] += juce::jmin (2.0, notes[i].end - notes[i].start) * (i + 1 == notes.size() ? 2.0 : 1.0);
        // against what is expected of a key's degrees: the first, the fifth and the third most, those outside it hardly
        static const double major[12] = { 5.0, 0.2, 2.2, 0.2, 3.6, 2.4, 0.3, 4.0, 0.2, 2.2, 0.3, 1.8 }, minor[12] = { 5.0, 0.3, 2.2, 3.6, 0.2, 2.4, 0.3, 4.0, 2.0, 0.6, 2.0, 1.2 };
        auto like = [&] (const double* p, int root)
        {
            double mp = 0, ml = 0, up = 0, pp = 0, ll = 0;
            for (int i = 0; i < 12; ++i) { mp += p[i] / 12; ml += long_[(size_t) i] / 12; }
            for (int i = 0; i < 12; ++i) { const double u = p[i] - mp, v = long_[(size_t) ((i + root) % 12)] - ml; up += u * v; pp += u * u; ll += v * v; }
            return ll > 0 ? up / std::sqrt (pp * ll) : 0.0;
        };
        double best = -2, second = -2;
        for (int r = 0; r < 12; ++r)
            for (bool m : { false, true })
            {
                const double v = like (m ? minor : major, r);
                if (v > best) { second = best; best = v; k.root = r; k.minor = m; } else second = juce::jmax (second, v);
            }
        k.sure = juce::jlimit (0.0, 1.0, 4.0 * (best - second));
        return k;
    }

    //==============================================================================
    /** All of it: the notes of a single voice, where they were sung. False if stopped. */
    inline bool findNotes (const MonoSource& x, double fs, Detected& found, std::vector<Note>& notes, const KeepGoing& keepGoing = {}, Crew* crew = nullptr, const std::function<void (int)>& heard = {})
    {
        notes.clear();
        if (! detect (x, fs, found, keepGoing, crew, heard)) return false;
        mendOctaves (found.analysis);
        if (! listen (x, found, keepGoing, crew)) return false;
        notes = segment (found.analysis, keepGoing);
        if (keepGoing && ! keepGoing()) return false;
        joinGlides (notes, found);
        settle (notes, found);
        return true;
    }
}

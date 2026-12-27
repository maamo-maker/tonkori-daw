#pragma once

#include "midi/Mpe.h"
#include <cmath>
#include <vector>

/*  Each note's own bend, slide and pressure as lines to draw (editing feel, 2). A line is a few points, straight or curved
    between them. What plays is steps: the points, and between them as many more as the ear needs, kept in the note where the
    engine looks for them (Mpe.h). The points themselves are marked, so a line drawn is the same line when it is opened again;
    a line that was played in has no marks and is read as the fewest points that follow it closely. */

namespace tonkori::expression
{
    enum class Kind { bend, slide, pressure };
    inline const char* nameOf (Kind k) { return k == Kind::bend ? "Note bend" : k == Kind::slide ? "Note slide" : "Note pressure"; }
    inline const juce::Identifier& listId (Kind k) { return k == Kind::bend ? te::IDs::PITCHBEND : k == Kind::slide ? te::IDs::TIMBRE : te::IDs::PRESSURE; }
    inline const juce::Identifier& startId (Kind k) { return k == Kind::bend ? te::IDs::bend : k == Kind::slide ? te::IDs::timb : te::IDs::pres; }
    inline const juce::Identifier pointId { "tkP" }, curveId { "tkC" };
    /** Where a line lies when nothing was drawn: no bend, the slide's middle, no pressure. */
    inline float rest (Kind k) { return k == Kind::slide ? 0.5f : 0.0f; }
    inline float lowest (Kind k) { return k == Kind::bend ? (float) -mpe::noteBendRange : 0.0f; }
    inline float highest (Kind k) { return k == Kind::bend ? (float) mpe::noteBendRange : 1.0f; }

    struct Point
    {
        double beat = 0; float value = 0; float curve = 0;          // beats into the note; how the way to the next one bends, -1 to 1
        bool operator== (const Point& o) const { return beat == o.beat && value == o.value && curve == o.curve; }
    };
    using Line = std::vector<Point>;

    inline double bent (double u, float curve) { return curve == 0.0f ? u : curve > 0.0f ? std::pow (u, 1.0 + 4.0 * curve) : 1.0 - std::pow (1.0 - u, 1.0 - 4.0 * curve); }
    inline float valueAt (const Line& l, double beat, Kind k)
    {
        if (l.empty()) return rest (k);
        if (beat <= l.front().beat) return l.front().value;
        for (size_t i = 1; i < l.size(); ++i)
            if (beat <= l[i].beat)
            {
                const auto& a = l[i - 1]; const auto& b = l[i];
                const double w = b.beat - a.beat;
                return w <= 1.0e-9 ? b.value : a.value + (b.value - a.value) * (float) bent ((beat - a.beat) / w, a.curve);
            }
        return l.back().value;
    }

    /** The fewest points a line needs to stay this close to what it was. */
    inline Line fewer (const Line& l, float close)
    {
        if (l.size() < 3) return l;
        std::vector<bool> keep (l.size(), false);
        keep.front() = keep.back() = true;
        std::vector<std::pair<size_t, size_t>> todo { { 0, l.size() - 1 } };
        while (! todo.empty())
        {
            const auto [a, b] = todo.back(); todo.pop_back();
            float far = 0.0f; size_t at = a;
            for (size_t i = a + 1; i < b; ++i)
            {
                const double u = (l[i].beat - l[a].beat) / juce::jmax (1.0e-9, l[b].beat - l[a].beat);
                const float d = std::abs (l[i].value - (l[a].value + (l[b].value - l[a].value) * (float) u));
                if (d > far) { far = d; at = i; }
            }
            if (far > close) { keep[at] = true; todo.push_back ({ a, at }); todo.push_back ({ at, b }); }
        }
        Line out;
        for (size_t i = 0; i < l.size(); ++i) if (keep[i]) out.push_back (l[i]);
        return out;
    }

    inline bool has (const te::MidiNote& n, Kind k)
    {
        if (n.state.hasProperty (startId (k)) && std::abs ((float) n.state[startId (k)] - rest (k)) > 1.0e-4f) return true;
        return n.state.getChildWithName (listId (k)).isValid();
    }

    /** The note's line: the points drawn, or the fewest that follow what was played. Empty when it has none. */
    inline Line read (const te::MidiNote& n, Kind k)
    {
        Line all, drawn;
        for (const auto& c : n.state)
        {
            if (! c.hasType (listId (k))) continue;
            const Point p { (double) c[te::IDs::b], (float) c[te::IDs::v], (float) c.getProperty (curveId, 0.0f) };
            all.push_back (p);
            if (c.hasProperty (pointId)) drawn.push_back (p);
        }
        auto byBeat = [] (const Point& a, const Point& b) { return a.beat < b.beat; };
        std::stable_sort (all.begin(), all.end(), byBeat);
        std::stable_sort (drawn.begin(), drawn.end(), byBeat);
        if (! drawn.empty())
        {
            if (all.front().beat < drawn.front().beat - 1.0e-9) drawn.insert (drawn.begin(), all.front());          // (cut there since)
            return drawn;
        }
        if (all.empty()) { if (has (n, k)) all.push_back ({ 0.0, (float) n.state[startId (k)] }); return all; }
        if (all.front().beat > 1.0e-6 && n.state.hasProperty (startId (k))) all.insert (all.begin(), { 0.0, (float) n.state[startId (k)] });
        return fewer (all, k == Kind::bend ? 0.08f : 0.02f);
    }

    /** The line written into the note, with the steps that play it. Empty: the note has none. */
    inline void write (te::MidiNote& n, Kind k, Line l, juce::UndoManager* um)
    {
        auto v = n.state;
        for (int i = v.getNumChildren(); --i >= 0;) if (v.getChild (i).hasType (listId (k))) v.removeChild (i, um);
        if (l.empty()) { v.removeProperty (startId (k), um); return; }
        std::stable_sort (l.begin(), l.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        auto add = [&] (double beat, float value, bool point, float curve)
        {
            juce::ValueTree c (listId (k));
            c.setProperty (te::IDs::b, beat, nullptr);
            c.setProperty (te::IDs::v, juce::jlimit (lowest (k), highest (k), value), nullptr);
            if (point) c.setProperty (pointId, 1, nullptr);
            if (point && curve != 0.0f) c.setProperty (curveId, curve, nullptr);
            v.addChild (c, -1, um);
        };
        v.setProperty (startId (k), juce::jlimit (lowest (k), highest (k), valueAt (l, 0.0, k)), um);
        const float least = k == Kind::bend ? 0.02f : 0.004f;                      // two hundredths of a semitone; half a step of 127
        for (size_t i = 0; i < l.size(); ++i)
        {
            add (l[i].beat, l[i].value, true, l[i].curve);
            if (i + 1 == l.size()) break;
            const double w = l[i + 1].beat - l[i].beat, each = juce::jmax (1.0 / 64.0, w / 256.0);
            float last = l[i].value;
            for (double b = l[i].beat + each; b < l[i + 1].beat - each * 0.5; b += each)
                if (const float x = valueAt (l, b, k); std::abs (x - last) >= least) { add (b, x, false, 0.0f); last = x; }
        }
    }

    /** A note made longer or shorter by stretching time takes its lines with it. */
    inline void stretch (te::MidiNote& n, double factor, juce::UndoManager* um)
    {
        if (std::abs (factor - 1.0) < 1.0e-9) return;
        for (auto k : { Kind::bend, Kind::slide, Kind::pressure })
            if (auto l = read (n, k); l.size() > 1 || (l.size() == 1 && l.front().beat > 0.0)) { for (auto& p : l) p.beat *= factor; write (n, k, l, um); }
    }
    inline void clear (te::MidiNote& n, juce::UndoManager* um) { for (auto k : { Kind::bend, Kind::slide, Kind::pressure }) if (has (n, k)) write (n, k, {}, um); }

    /** Larger or smaller about where it rests. */
    inline Line scaled (Line l, Kind k, float by) { for (auto& p : l) p.value = juce::jlimit (lowest (k), highest (k), rest (k) + (p.value - rest (k)) * by); return l; }

    //==============================================================================
    // Tools
    /** Each note glides up or down to the next one: from a place in the note (0 to 1) to its end. */
    inline int glide (te::MidiClip& c, std::vector<te::MidiNote*> notes, double from, float curve, juce::UndoManager* um)
    {
        juce::ignoreUnused (c);
        std::sort (notes.begin(), notes.end(), [] (auto* a, auto* b) { return a->getStartBeat() < b->getStartBeat() || (a->getStartBeat() == b->getStartBeat() && a->getNoteNumber() < b->getNoteNumber()); });
        int made = 0;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            // the next one: the first that begins later, of those that begin together the nearest in pitch
            te::MidiNote* next = nullptr;
            for (size_t j = i + 1; j < notes.size(); ++j)
            {
                if (notes[j]->getStartBeat() <= notes[i]->getStartBeat()) continue;
                if (next != nullptr && notes[j]->getStartBeat() > next->getStartBeat()) break;
                if (next == nullptr || std::abs (notes[j]->getNoteNumber() - notes[i]->getNoteNumber()) < std::abs (next->getNoteNumber() - notes[i]->getNoteNumber())) next = notes[j];
            }
            if (next == nullptr) continue;
            const double len = notes[i]->getLengthBeats().inBeats(), a = len * juce::jlimit (0.0, 0.98, from);
            const auto to = (float) (next->getNoteNumber() - notes[i]->getNoteNumber());
            Line l { { 0.0, 0.0f } };
            if (a > 1.0e-6) l.push_back ({ a, 0.0f, curve }); else l.front().curve = curve;
            l.push_back ({ len, to });
            write (*notes[i], Kind::bend, l, um);
            ++made;
        }
        return made;
    }

    enum class Wave { sine, triangle, sawUp, sawDown, square, random };
    struct WaveOptions { Kind kind = Kind::bend; Wave wave = Wave::sine; double beats = 0.25, attack = 0.0, decay = 0.0, shift = 0.0; float amount = 0.5f, base = 0.0f; int seed = 1; };
    /** A wave along each note: vibrato, tremolo of the pressure, a slide that swings. It can grow in and die away. */
    inline void wave (std::vector<te::MidiNote*> notes, const WaveOptions& o, juce::UndoManager* um)
    {
        juce::Random r (o.seed);
        for (auto* n : notes)
        {
            const double len = n->getLengthBeats().inBeats(), each = juce::jmax (1.0 / 16.0, o.beats);
            const int perCycle = o.wave == Wave::sine ? 8 : 4, steps = juce::jlimit (1, 1024, (int) std::ceil (len / each * perCycle));
            Line l;
            float dice = r.nextFloat() * 2.0f - 1.0f;
            int cycle = 0;
            for (int i = 0; i <= steps; ++i)
            {
                const double beat = juce::jmin (len, i * each / perCycle), phase = beat / each + o.shift, f = phase - std::floor (phase);
                if ((int) std::floor (phase) != cycle) { cycle = (int) std::floor (phase); dice = r.nextFloat() * 2.0f - 1.0f; }
                double x = 0;
                switch (o.wave)
                {
                    case Wave::sine:     x = std::sin (juce::MathConstants<double>::twoPi * f); break;
                    case Wave::triangle: x = f < 0.25 ? f * 4.0 : f < 0.75 ? 2.0 - f * 4.0 : f * 4.0 - 4.0; break;
                    case Wave::sawUp:    x = f * 2.0 - 1.0; break;
                    case Wave::sawDown:  x = 1.0 - f * 2.0; break;
                    case Wave::square:   x = f < 0.5 ? 1.0 : -1.0; break;
                    case Wave::random:   x = dice; break;
                }
                double loud = 1.0;
                if (o.attack > 0.0) loud *= juce::jlimit (0.0, 1.0, beat / (len * o.attack));
                if (o.decay > 0.0) loud *= juce::jlimit (0.0, 1.0, (len - beat) / (len * o.decay));
                const float v = juce::jlimit (lowest (o.kind), highest (o.kind), o.base + o.amount * (float) (x * loud));
                // (a corner stays a corner: what jumps gets both its ends)
                if ((o.wave == Wave::square || o.wave == Wave::random || o.wave == Wave::sawUp || o.wave == Wave::sawDown) && ! l.empty() && std::abs (v - l.back().value) > 1.0e-6f
                     && (o.wave == Wave::square || o.wave == Wave::random || f < 1.0e-6)) l.push_back ({ juce::jmax (l.back().beat, beat - 1.0 / 256.0), o.wave == Wave::sawUp ? o.base + o.amount * (float) loud : o.wave == Wave::sawDown ? o.base - o.amount * (float) loud : l.back().value });
                l.push_back ({ beat, v });
                if (beat >= len - 1.0e-9) break;
            }
            write (*n, o.kind, l, um);
        }
    }
}

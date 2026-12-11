#pragma once
// MusicXML import and export (Build 52, lane C; Build 61's score tools reuse it). MusicXML is the W3C Music
// Notation Community Group's open format (MusicXML 4.0). This is Tonkori's own code: no library.
//
// A Score is notes in quarter notes from the first barline, with tempos (quarter notes per minute), metres
// and keys. write() lays them out as notation: measures from the metres, a grand staff for a wide part,
// chords, voices, ties over barlines, triplets, accidentals, percussion as <unpitched> with one instrument
// per drum. Positions go onto a grid of 1/64 notes and 1/32-note triplets (48 divisions per quarter); a note
// off it moves to the nearer point and the report counts it. read() takes what MuseScore, Finale, Sibelius
// and Dorico write: partwise or timewise, plain or compressed (.mxl), voices through <backup> and <forward>,
// chords, ties, tuplets, transposing instruments (sounding pitch), percussion, repeats with endings played
// out, tempo from <sound> or a metronome mark, velocity from dynamics. Grace and cue notes are left out.

#include <JuceHeader.h>
#include <map>
#include <set>
#include <vector>
#include "Score.h"

namespace tonkori::musicxml
{
    struct Note { int pitch = 60; double start = 0, length = 1; int velocity = 80; };          // quarters from the first barline
    struct Part { juce::String name; int channel = 1; int program = -1; bool drums = false; std::vector<Note> notes; };
    struct Tempo { double at = 0, bpm = 120; };                                                   // quarter notes per minute
    struct Metre { double at = 0; int num = 4, den = 4; };
    struct Key { double at = 0; int fifths = 0; bool minor = false; };                            // at concert pitch

    struct Score
    {
        juce::String title;
        std::vector<Part> parts;
        std::vector<Tempo> tempos;
        std::vector<Metre> metres;
        std::vector<Key> keys;

        double end() const
        {
            double e = 0;
            for (auto& p : parts) for (auto& n : p.notes) e = std::max (e, n.start + n.length);
            return e;
        }
        int numNotes() const { int n = 0; for (auto& p : parts) n += (int) p.notes.size(); return n; }
    };

    struct Report
    {
        bool ok = false;
        juce::String error;
        int parts = 0, notes = 0, measures = 0, tempos = 0, metres = 0;
        int moved = 0;                 // written: notes moved onto the notation grid
        double mostMoved = 0;          // by up to (quarters)
        int graceSkipped = 0, cueSkipped = 0, repeatsUnfolded = 0, jumpsNotFollowed = 0, tupletNotes = 0;
        juce::StringArray remarks;

        juce::String summary() const
        {
            juce::StringArray s;
            s.add (juce::String (parts) + (parts == 1 ? " part" : " parts") + ", " + juce::String (notes) + (notes == 1 ? " note" : " notes"));
            if (measures > 0) s.add (juce::String (measures) + " measures");
            s.add (juce::String (tempos) + (tempos == 1 ? " tempo" : " tempos") + ", " + juce::String (metres) + (metres == 1 ? " metre" : " metres"));
            if (moved > 0) s.add (juce::String (moved) + " moved onto the notation grid, by up to " + juce::String (mostMoved * 960.0, 1) + " ticks at 960 per quarter");
            if (tupletNotes > 0) s.add (juce::String (tupletNotes) + " in tuplets");
            if (graceSkipped > 0) s.add (juce::String (graceSkipped) + " grace " + (graceSkipped == 1 ? "note" : "notes") + " left out");
            if (cueSkipped > 0) s.add (juce::String (cueSkipped) + " cue " + (cueSkipped == 1 ? "note" : "notes") + " left out");
            if (repeatsUnfolded > 0) s.add (juce::String (repeatsUnfolded) + (repeatsUnfolded == 1 ? " repeat" : " repeats") + " played out");
            if (jumpsNotFollowed > 0) s.add (juce::String (jumpsNotFollowed) + " D.C./D.S./coda " + (jumpsNotFollowed == 1 ? "jump" : "jumps") + " not followed");
            for (auto& r : remarks) s.add (r);
            return s.joinIntoString ("; ");
        }
    };

    namespace detail
    {
        constexpr int U = 48;          // divisions per quarter: a 1/64 note is 3, a 1/32-note triplet 4

        struct Value { int units; const char* type; int dots; bool triplet; int align; };
        inline const std::vector<Value>& values()
        {
            static const std::vector<Value> v = {
                { 192, "whole", 0, false, 192 }, { 144, "half", 1, false, 96 }, { 96, "half", 0, false, 96 }, { 72, "quarter", 1, false, 48 },
                { 64, "half", 0, true, 64 }, { 48, "quarter", 0, false, 48 }, { 36, "eighth", 1, false, 24 }, { 32, "quarter", 0, true, 32 },
                { 24, "eighth", 0, false, 24 }, { 18, "16th", 1, false, 12 }, { 16, "eighth", 0, true, 16 }, { 12, "16th", 0, false, 12 },
                { 9, "32nd", 1, false, 6 }, { 8, "16th", 0, true, 8 }, { 6, "32nd", 0, false, 6 }, { 4, "32nd", 0, true, 4 },
                { 3, "64th", 0, false, 3 }, { 2, "64th", 0, true, 2 }, { 1, "128th", 0, true, 1 } };
            return v;
        }

        /** A span split into values that sit well in the measure (a compound metre's beat is a dotted quarter). */
        inline std::vector<const Value*> decompose (juce::int64 pos, juce::int64 len, bool compound)
        {
            std::vector<const Value*> out;
            while (len > 0)
            {
                for (auto& v : values())
                {
                    const bool aligned = pos % v.align == 0 || (compound && (v.units == 72 || v.units == 144) && pos % v.units == 0);
                    if (v.units <= len && aligned) { out.push_back (&v); pos += v.units; len -= v.units; break; }
                }
            }
            return out;
        }

        /** The nearer point of the two grids (1/64 notes, 1/32-note triplets), in divisions. */
        inline juce::int64 snap (double quarters, double& moved)
        {
            const double x = quarters * U;
            const double a = std::round (quarters * 16.0) * 3.0, b = std::round (quarters * 12.0) * 4.0;
            const double best = std::abs (a - x) <= std::abs (b - x) ? a : b;
            moved = std::abs (best - x) / U;
            return (juce::int64) best;
        }

        inline juce::String num (double v)
        {
            if (std::abs (v - std::round (v)) < 1e-9) return juce::String ((juce::int64) std::llround (v));
            auto s = juce::String (v, 4);
            while (s.endsWithChar ('0')) s = s.dropLastCharacters (1);
            return s;
        }

        inline int fifthsOf (int rootPc, bool minor)
        {
            static const int sharps[] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
            const int major = minor ? (rootPc + 3) % 12 : rootPc;
            return sharps[((major % 12) + 12) % 12];
        }

        inline const char* stepName (int letter) { static const char* n[] = { "C", "D", "E", "F", "G", "A", "B" }; return n[juce::jlimit (0, 6, letter)]; }
        inline int stepSemis (const juce::String& step)
        {
            static const int s[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
            const auto c = step.trim().toUpperCase();
            return c.isEmpty() || c[0] < 'A' || c[0] > 'G' ? 0 : s[c[0] - 'A'];
        }

        inline const char* accidentalName (int alt)
        {
            switch (alt) { case -2: return "flat-flat"; case -1: return "flat"; case 0: return "natural"; case 1: return "sharp"; case 2: return "double-sharp"; }
            return "natural";
        }

        inline juce::XmlElement* add (juce::XmlElement& parent, const juce::String& tag, const juce::String& text = {})
        {
            auto* e = parent.createNewChildElement (tag);
            if (text.isNotEmpty()) e->addTextElement (text);
            return e;
        }

        inline const char* drumName (int pitch)
        {
            switch (pitch)
            {
                case 35: return "Acoustic Bass Drum"; case 36: return "Bass Drum"; case 37: return "Side Stick"; case 38: return "Snare";
                case 39: return "Hand Clap"; case 40: return "Electric Snare"; case 41: return "Low Floor Tom"; case 42: return "Closed Hi-Hat";
                case 43: return "High Floor Tom"; case 44: return "Pedal Hi-Hat"; case 45: return "Low Tom"; case 46: return "Open Hi-Hat";
                case 47: return "Low-Mid Tom"; case 48: return "Hi-Mid Tom"; case 49: return "Crash Cymbal"; case 50: return "High Tom";
                case 51: return "Ride Cymbal"; case 53: return "Ride Bell"; case 54: return "Tambourine"; case 55: return "Splash Cymbal";
                case 56: return "Cowbell"; case 57: return "Crash Cymbal 2"; case 59: return "Ride Cymbal 2";
                default: return nullptr;
            }
        }
    }

    //==============================================================================
    /** The score as MusicXML 4.0 (partwise). */
    inline juce::String write (const Score& score, Report& report)
    {
        using namespace detail;
        report = {};
        juce::XmlElement root ("score-partwise");
        root.setAttribute ("version", "4.0");
        if (score.title.isNotEmpty()) add (*add (root, "work"), "work-title", score.title);
        {
            auto* id = add (root, "identification");
            auto* enc = add (*id, "encoding");
            add (*enc, "software", "Tonkori DAW");
            add (*enc, "encoding-date", juce::Time::getCurrentTime().formatted ("%Y-%m-%d"));
            auto* sup = add (*enc, "supports");          // every accidental needed is written: none missing means none shown
            sup->setAttribute ("element", "accidental");
            sup->setAttribute ("type", "yes");
        }

        // snap every note; chords are notes of one staff that start and end together
        struct SNote { int pitch, vel; juce::int64 s, e; int staff; };
        std::vector<std::vector<SNote>> snapped (score.parts.size());
        std::vector<bool> grand (score.parts.size(), false);
        std::vector<bool> trebleClef (score.parts.size(), true);
        juce::int64 endUnits = 0;
        for (size_t p = 0; p < score.parts.size(); ++p)
        {
            auto& part = score.parts[p];
            int lo = 127, hi = 0; double sum = 0;
            for (auto& n : part.notes) { lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); sum += n.pitch; }
            grand[p] = ! part.drums && ! part.notes.empty() && lo < 55 && hi > 64;
            trebleClef[p] = part.notes.empty() || sum / (double) part.notes.size() >= 60.0;
            for (auto& n : part.notes)
            {
                double m1 = 0, m2 = 0;
                auto s = snap (n.start, m1), e = snap (n.start + n.length, m2);
                if (s < 0) { s = 0; m1 = n.start; }
                if (e <= s) { e = s + (s % 3 == 0 ? 3 : 4); m2 = std::abs ((double) e / U - (n.start + n.length)); }
                const double moved = std::max (m1, m2);
                if (moved > 1e-9) { ++report.moved; report.mostMoved = std::max (report.mostMoved, moved); }
                snapped[p].push_back ({ juce::jlimit (0, 127, n.pitch), juce::jlimit (1, 127, n.velocity), s, e, grand[p] && n.pitch < 60 ? 2 : 1 });
                endUnits = std::max (endUnits, e);
            }
        }

        // measures from the metres
        std::vector<Metre> metres = score.metres;
        std::sort (metres.begin(), metres.end(), [] (const Metre& a, const Metre& b) { return a.at < b.at; });
        if (metres.empty() || metres.front().at > 1e-9) metres.insert (metres.begin(), { 0.0, 4, 4 });
        for (auto& t : score.tempos) endUnits = std::max (endUnits, (juce::int64) std::llround (t.at * U) + 1);
        for (auto& m : metres) endUnits = std::max (endUnits, (juce::int64) std::llround (m.at * U) + 1);
        struct Measure { juce::int64 a, b; int metre; };
        std::vector<Measure> measures;
        {
            juce::int64 a = 0;
            int mi = 0;
            bool moved = false;
            while (a < std::max<juce::int64> (endUnits, 1) && measures.size() < 100000)
            {
                while (mi + 1 < (int) metres.size() && (juce::int64) std::llround (metres[(size_t) mi + 1].at * U) <= a)
                {
                    if ((juce::int64) std::llround (metres[(size_t) mi + 1].at * U) < a) moved = true;
                    ++mi;
                }
                auto& m = metres[(size_t) mi];
                const auto len = std::max<juce::int64> (1, (juce::int64) std::llround (m.num * 4.0 / m.den * U));
                measures.push_back ({ a, a + len, mi });
                a += len;
            }
            if (moved) report.remarks.add ("a metre change inside a measure moved to the next barline");
        }
        report.measures = (int) measures.size();

        std::vector<Key> keys = score.keys;
        std::sort (keys.begin(), keys.end(), [] (const Key& a, const Key& b) { return a.at < b.at; });
        auto keyAt = [&keys] (juce::int64 u) -> Key
        {
            Key k;
            for (auto& x : keys) if ((juce::int64) std::llround (x.at * U) <= u) k = x;
            return k;
        };

        // the part list
        auto* list = add (root, "part-list");
        for (size_t p = 0; p < score.parts.size(); ++p)
        {
            auto& part = score.parts[p];
            const auto pid = "P" + juce::String ((int) p + 1);
            auto* sp = add (*list, "score-part");
            sp->setAttribute ("id", pid);
            add (*sp, "part-name", part.name.isNotEmpty() ? part.name : "Part " + juce::String ((int) p + 1));
            if (part.drums)
            {
                std::set<int> drums;
                for (auto& n : snapped[p]) drums.insert (n.pitch);
                for (int d : drums)
                {
                    auto* si = add (*sp, "score-instrument");
                    si->setAttribute ("id", pid + "-I" + juce::String (d + 1));
                    add (*si, "instrument-name", drumName (d) != nullptr ? juce::String (drumName (d)) : "Drum " + juce::String (d));
                }
                for (int d : drums)
                {
                    auto* mi = add (*sp, "midi-instrument");
                    mi->setAttribute ("id", pid + "-I" + juce::String (d + 1));
                    add (*mi, "midi-channel", "10");
                    add (*mi, "midi-unpitched", juce::String (d + 1));
                }
            }
            else
            {
                auto* si = add (*sp, "score-instrument");
                si->setAttribute ("id", pid + "-I1");
                add (*si, "instrument-name", part.name.isNotEmpty() ? part.name : "Part " + juce::String ((int) p + 1));
                auto* mi = add (*sp, "midi-instrument");
                mi->setAttribute ("id", pid + "-I1");
                add (*mi, "midi-channel", juce::String (juce::jlimit (1, 16, part.channel)));
                if (part.program >= 0) add (*mi, "midi-program", juce::String (juce::jlimit (0, 127, part.program) + 1));
            }
        }

        // the parts
        for (size_t p = 0; p < score.parts.size(); ++p)
        {
            auto& part = score.parts[p];
            const auto pid = "P" + juce::String ((int) p + 1);
            auto* pe = add (root, "part");
            pe->setAttribute ("id", pid);
            const int staves = grand[p] ? 2 : 1;

            // chords, then voices per staff (greedy, highest notes first, so the top line is voice 1)
            struct Chord { juce::int64 s, e; int staff; std::vector<std::pair<int, int>> heads; int voice = 0; };
            std::vector<Chord> chords;
            for (auto& n : snapped[p])
            {
                bool merged = false;
                for (auto& c : chords)
                    if (c.s == n.s && c.e == n.e && c.staff == n.staff)
                    {
                        bool dup = false;
                        for (auto& h : c.heads) dup = dup || h.first == n.pitch;
                        if (! dup) c.heads.push_back ({ n.pitch, n.vel });
                        merged = true;
                        break;
                    }
                if (! merged) chords.push_back ({ n.s, n.e, n.staff, { { n.pitch, n.vel } } });
            }
            for (auto& c : chords) std::sort (c.heads.begin(), c.heads.end(), [] (auto& a, auto& b) { return a.first > b.first; });
            std::sort (chords.begin(), chords.end(), [] (const Chord& a, const Chord& b)
            {
                if (a.s != b.s) return a.s < b.s;
                return a.heads.front().first > b.heads.front().first;
            });
            std::vector<std::vector<int>> voicesOfStaff (3);       // voice numbers per staff
            {
                std::vector<std::vector<juce::int64>> lastEnd (3);
                std::vector<std::vector<int>> local (3);
                for (auto& c : chords)
                {
                    auto& ends = lastEnd[(size_t) c.staff];
                    size_t v = 0;
                    while (v < ends.size() && ends[v] > c.s) ++v;
                    if (v == ends.size()) ends.push_back (0);
                    ends[v] = c.e;
                    c.voice = (int) v;
                }
                int next = 1;
                for (int s = 1; s <= staves; ++s)
                {
                    const size_t count = std::max<size_t> (1, lastEnd[(size_t) s].size());
                    for (size_t v = 0; v < count; ++v) voicesOfStaff[(size_t) s].push_back (next++);
                }
                for (auto& c : chords) c.voice = voicesOfStaff[(size_t) c.staff][(size_t) c.voice];
            }

            int lastMetre = -1, lastFifths = 1000;
            for (size_t m = 0; m < measures.size(); ++m)
            {
                const auto& M = measures[m];
                const auto& metre = metres[(size_t) M.metre];
                const bool compound = metre.den == 8 && metre.num % 3 == 0 && metre.num > 3;
                auto* me = add (*pe, "measure");
                me->setAttribute ("number", (int) m + 1);

                const auto key = keyAt (M.a);
                const bool newMetre = M.metre != lastMetre, newKey = ! part.drums && key.fifths != lastFifths;
                if (m == 0 || newMetre || newKey)
                {
                    auto* at = add (*me, "attributes");
                    if (m == 0) add (*at, "divisions", juce::String (U));
                    if (newKey)
                    {
                        auto* k = add (*at, "key");
                        add (*k, "fifths", juce::String (key.fifths));
                        add (*k, "mode", key.minor ? "minor" : "major");
                        lastFifths = key.fifths;
                    }
                    if (newMetre)
                    {
                        auto* t = add (*at, "time");
                        add (*t, "beats", juce::String (metre.num));
                        add (*t, "beat-type", juce::String (metre.den));
                        lastMetre = M.metre;
                    }
                    if (m == 0)
                    {
                        if (staves == 2) add (*at, "staves", "2");
                        if (part.drums) add (*add (*at, "clef"), "sign", "percussion");
                        else if (staves == 2)
                        {
                            auto* c1 = add (*at, "clef"); c1->setAttribute ("number", 1); add (*c1, "sign", "G"); add (*c1, "line", "2");
                            auto* c2 = add (*at, "clef"); c2->setAttribute ("number", 2); add (*c2, "sign", "F"); add (*c2, "line", "4");
                        }
                        else
                        {
                            auto* c = add (*at, "clef");
                            add (*c, "sign", trebleClef[p] ? "G" : "F");
                            add (*c, "line", trebleClef[p] ? "2" : "4");
                        }
                    }
                }

                // tempos, in the first part
                if (p == 0)
                    for (auto& t : score.tempos)
                    {
                        const auto u = (juce::int64) std::llround (t.at * U);
                        if (u < M.a || u >= M.b) continue;
                        auto* d = add (*me, "direction");
                        d->setAttribute ("placement", "above");
                        auto* metro = add (*add (*d, "direction-type"), "metronome");
                        add (*metro, "beat-unit", "quarter");
                        add (*metro, "per-minute", num (t.bpm));
                        if (u > M.a) { auto* o = add (*d, "offset", juce::String (u - M.a)); o->setAttribute ("sound", "yes"); }
                        add (*d, "sound")->setAttribute ("tempo", num (t.bpm));
                    }

                juce::int64 cursor = M.a;
                std::map<int, int> accidentalsInForce[3];       // per staff: diatonic step -> alteration
                for (int staff = 1; staff <= staves; ++staff)
                {
                    const auto& vs = voicesOfStaff[(size_t) staff];
                    for (size_t vi = 0; vi < vs.size(); ++vi)
                    {
                        const int voice = vs[vi];
                        const bool first = vi == 0;
                        struct Piece { juce::int64 s, e; const Chord* c; bool tieStop, tieStart; };
                        std::vector<Piece> pieces;
                        for (auto& c : chords)
                            if (c.staff == staff && c.voice == voice && c.e > M.a && c.s < M.b)
                                pieces.push_back ({ std::max (c.s, M.a), std::min (c.e, M.b), &c, c.s < M.a, c.e > M.b });
                        if (pieces.empty() && ! first) continue;

                        auto backupTo = [&] (juce::int64 to)
                        {
                            if (cursor > to) add (*add (*me, "backup"), "duration", juce::String (cursor - to));
                            cursor = to;
                        };
                        backupTo (M.a);

                        if (pieces.empty())
                        {
                            auto* n = add (*me, "note");
                            add (*n, "rest")->setAttribute ("measure", "yes");
                            add (*n, "duration", juce::String (M.b - M.a));
                            add (*n, "voice", juce::String (voice));
                            if (staves == 2) add (*n, "staff", juce::String (staff));
                            cursor = M.b;
                            continue;
                        }

                        int tupletOpen = 0;
                        juce::XmlElement* lastTuplet = nullptr;
                        auto closeTuplet = [&]
                        {
                            if (tupletOpen > 0 && lastTuplet != nullptr)
                            {
                                auto* nt = lastTuplet->getChildByName ("notations");
                                if (nt == nullptr) nt = add (*lastTuplet, "notations");
                                add (*nt, "tuplet")->setAttribute ("type", "stop");
                            }
                            tupletOpen = 0;
                            lastTuplet = nullptr;
                        };

                        // one value (of a chord or a rest) as <note> elements
                        auto emit = [&] (const Chord* c, const Value& v, bool tieStop, bool tieStart)
                        {
                            juce::XmlElement* firstNote = nullptr;
                            const size_t heads = c != nullptr ? c->heads.size() : 1;
                            for (size_t h = 0; h < heads; ++h)
                            {
                                auto* n = add (*me, "note");
                                if (h == 0) firstNote = n;
                                if (c != nullptr)
                                {
                                    const int pitch = c->heads[h].first;
                                    n->setAttribute ("dynamics", num (std::round (c->heads[h].second / 0.9 * 100.0) / 100.0));
                                    if (h > 0) add (*n, "chord");
                                    const auto sp = score::spell (pitch, part.drums ? 0 : key.fifths);
                                    const int octave = (pitch - sp.second) / 12 - 1;
                                    if (part.drums)
                                    {
                                        auto* u = add (*n, "unpitched");
                                        add (*u, "display-step", stepName (sp.first));
                                        add (*u, "display-octave", juce::String (octave));
                                    }
                                    else
                                    {
                                        auto* pt = add (*n, "pitch");
                                        add (*pt, "step", stepName (sp.first));
                                        if (sp.second != 0) add (*pt, "alter", juce::String (sp.second));
                                        add (*pt, "octave", juce::String (octave));
                                    }
                                    add (*n, "duration", juce::String (v.units));
                                    if (tieStop) add (*n, "tie")->setAttribute ("type", "stop");
                                    if (tieStart) add (*n, "tie")->setAttribute ("type", "start");
                                    if (part.drums) add (*n, "instrument")->setAttribute ("id", pid + "-I" + juce::String (pitch + 1));
                                    add (*n, "voice", juce::String (voice));
                                    add (*n, "type", v.type);
                                    for (int d = 0; d < v.dots; ++d) add (*n, "dot");
                                    if (! part.drums)
                                    {
                                        auto& inForce = accidentalsInForce[staff];
                                        const int dia = (octave + 1) * 7 + sp.first;
                                        const auto it = inForce.find (dia);
                                        const int current = it != inForce.end() ? it->second : score::keyAlteration (sp.first, key.fifths);
                                        if (! tieStop && current != sp.second)
                                        {
                                            add (*n, "accidental", accidentalName (sp.second));
                                            inForce[dia] = sp.second;
                                        }
                                    }
                                }
                                else
                                {
                                    add (*n, "rest");
                                    add (*n, "duration", juce::String (v.units));
                                    add (*n, "voice", juce::String (voice));
                                    add (*n, "type", v.type);
                                    for (int d = 0; d < v.dots; ++d) add (*n, "dot");
                                }
                                if (v.triplet)
                                {
                                    auto* tm = add (*n, "time-modification");
                                    add (*tm, "actual-notes", "3");
                                    add (*tm, "normal-notes", "2");
                                }
                                if (staves == 2) add (*n, "staff", juce::String (staff));
                                if (c != nullptr && (tieStop || tieStart))
                                {
                                    auto* nt = add (*n, "notations");
                                    if (tieStop) add (*nt, "tied")->setAttribute ("type", "stop");
                                    if (tieStart) add (*nt, "tied")->setAttribute ("type", "start");
                                }
                            }
                            if (v.triplet)
                            {
                                if (c != nullptr) report.tupletNotes += (int) heads;
                                if (tupletOpen == 0)
                                {
                                    auto* nt = firstNote->getChildByName ("notations");
                                    if (nt == nullptr) nt = add (*firstNote, "notations");
                                    add (*nt, "tuplet")->setAttribute ("type", "start");
                                }
                                tupletOpen += v.units;
                                lastTuplet = firstNote;
                                if (tupletOpen % 48 == 0) closeTuplet();
                            }
                            else closeTuplet();
                            cursor += v.units;
                        };

                        auto gap = [&] (juce::int64 to)
                        {
                            if (to <= cursor) return;
                            if (first)
                                for (auto* v : decompose (cursor - M.a, to - cursor, compound)) emit (nullptr, *v, false, false);
                            else
                            {
                                closeTuplet();
                                auto* f = add (*me, "forward");
                                add (*f, "duration", juce::String (to - cursor));
                                add (*f, "voice", juce::String (voice));
                                if (staves == 2) add (*f, "staff", juce::String (staff));
                                cursor = to;
                            }
                        };

                        for (auto& pc : pieces)
                        {
                            gap (pc.s);
                            const auto vals = decompose (pc.s - M.a, pc.e - pc.s, compound);
                            for (size_t i = 0; i < vals.size(); ++i)
                                emit (pc.c, *vals[i], i > 0 || pc.tieStop, i + 1 < vals.size() || pc.tieStart);
                        }
                        if (first) gap (M.b);
                        closeTuplet();
                    }
                }
            }
        }

        for (auto& p : score.parts) report.notes += (int) p.notes.size();
        report.parts = (int) score.parts.size();
        report.tempos = (int) score.tempos.size();
        report.metres = (int) metres.size();
        report.ok = true;

        juce::XmlElement::TextFormat fmt;
        fmt.dtd = "<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">";
        return root.toString (fmt);
    }

    //==============================================================================
    namespace detail
    {
        inline juce::String partName (const juce::XmlElement* e)
        {
            if (e == nullptr) return {};
            juce::String s;
            for (auto* c : e->getChildIterator())
            {
                if (c->isTextElement()) s << c->getText();
                else if (c->hasTagName ("accidental-text"))
                {
                    const auto a = c->getAllSubText().trim();
                    s << (a == "flat" ? "b" : a == "sharp" ? "#" : a == "double-flat" ? "bb" : a == "double-sharp" ? "x" : "");
                }
                else s << c->getAllSubText();
            }
            return s.trim();
        }

        inline std::unique_ptr<juce::XmlElement> timewiseToPartwise (const juce::XmlElement& tw)
        {
            auto pw = std::make_unique<juce::XmlElement> ("score-partwise");
            pw->setAttribute ("version", tw.getStringAttribute ("version", "4.0"));
            for (auto* c : tw.getChildIterator())
                if (! c->hasTagName ("measure")) pw->addChildElement (new juce::XmlElement (*c));
            std::map<juce::String, juce::XmlElement*> parts;
            for (auto* m : tw.getChildWithTagNameIterator ("measure"))
                for (auto* p : m->getChildWithTagNameIterator ("part"))
                {
                    const auto id = p->getStringAttribute ("id");
                    auto*& part = parts[id];
                    if (part == nullptr) { part = pw->createNewChildElement ("part"); part->setAttribute ("id", id); }
                    auto* nm = part->createNewChildElement ("measure");
                    for (int i = 0; i < m->getNumAttributes(); ++i) nm->setAttribute (m->getAttributeName (i), m->getAttributeValue (i));
                    for (auto* c : p->getChildIterator()) nm->addChildElement (new juce::XmlElement (*c));
                }
            return pw;
        }

        inline bool hasRepeat (const juce::XmlElement* m, const juce::String& direction, int* times = nullptr)
        {
            for (auto* b : m->getChildWithTagNameIterator ("barline"))
                if (auto* r = b->getChildByName ("repeat"); r != nullptr && r->getStringAttribute ("direction") == direction)
                {
                    if (times != nullptr) *times = std::max (2, r->getIntAttribute ("times", 2));
                    return true;
                }
            return false;
        }

        inline bool endingOf (const juce::XmlElement* m, const juce::String& type, juce::Array<int>* numbers = nullptr)
        {
            for (auto* b : m->getChildWithTagNameIterator ("barline"))
                if (auto* e = b->getChildByName ("ending"); e != nullptr && e->getStringAttribute ("type") == type)
                {
                    if (numbers != nullptr)
                        for (auto& t : juce::StringArray::fromTokens (e->getStringAttribute ("number").replace ("-", ","), ", ", ""))
                            if (t.trim().isNotEmpty()) numbers->add (t.trim().getIntValue());
                    return true;
                }
            return false;
        }

        /** The order measures are played in: repeats taken, first and second endings chosen. */
        inline std::vector<int> playingOrder (const std::vector<juce::XmlElement*>& ms, Report& report)
        {
            std::vector<int> order;
            std::map<int, int> done;
            int repeatStart = 0, pass = 1;
            const int n = (int) ms.size();
            for (int i = 0; i < n && order.size() < 50000;)
            {
                auto* m = ms[(size_t) i];
                if (hasRepeat (m, "forward") && repeatStart != i) { repeatStart = i; }
                juce::Array<int> numbers;
                if (endingOf (m, "start", &numbers) && ! numbers.isEmpty() && ! numbers.contains (pass))
                {
                    int j = i;
                    while (j < n && ! endingOf (ms[(size_t) j], "stop") && ! endingOf (ms[(size_t) j], "discontinue")) ++j;
                    i = j + 1;
                    continue;
                }
                order.push_back (i);
                int times = 2;
                if (hasRepeat (m, "backward", &times))
                {
                    if (done[i] + 1 < times) { ++done[i]; pass = done[i] + 1; ++report.repeatsUnfolded; i = repeatStart; continue; }
                    done[i] = 0; pass = 1; repeatStart = i + 1;
                }
                else if (endingOf (m, "stop") || endingOf (m, "discontinue")) pass = 1;
                ++i;
            }
            return order;
        }

        inline int markVelocity (const juce::String& mark)
        {
            static const std::map<juce::String, int> v = { { "pppp", 8 }, { "ppp", 16 }, { "pp", 33 }, { "p", 49 }, { "mp", 64 }, { "mf", 80 }, { "f", 96 },
                                                           { "ff", 112 }, { "fff", 126 }, { "ffff", 127 }, { "sf", 112 }, { "sfz", 112 }, { "fz", 112 }, { "sffz", 120 } };
            const auto it = v.find (mark);
            return it != v.end() ? it->second : -1;
        }
    }

    /** MusicXML text into a score: notes at sounding pitch, in quarters from the first barline, repeats played out. */
    inline bool read (const juce::String& text, Score& out, Report& report)
    {
        using namespace detail;
        report = {};
        out = {};
        std::unique_ptr<juce::XmlElement> xml (juce::parseXML (text));
        if (xml == nullptr) { report.error = "this is not a MusicXML file (it is not XML)"; return false; }
        if (xml->hasTagName ("score-timewise")) xml = timewiseToPartwise (*xml);
        if (! xml->hasTagName ("score-partwise"))
        {
            report.error = "this XML file is not a MusicXML score (its root is <" + xml->getTagName() + ">)";
            return false;
        }
        if (auto* w = xml->getChildByName ("work"))
            if (auto* t = w->getChildByName ("work-title")) out.title = t->getAllSubText().trim();
        if (out.title.isEmpty())
            if (auto* t = xml->getChildByName ("movement-title")) out.title = t->getAllSubText().trim();

        struct PartInfo { juce::String id; Part part; std::map<juce::String, int> unpitched; };
        std::vector<PartInfo> infos;
        if (auto* list = xml->getChildByName ("part-list"))
            for (auto* sp : list->getChildWithTagNameIterator ("score-part"))
            {
                PartInfo pi;
                pi.id = sp->getStringAttribute ("id");
                pi.part.name = partName (sp->getChildByName ("part-name"));
                bool firstMidi = true;
                for (auto* mi : sp->getChildWithTagNameIterator ("midi-instrument"))
                {
                    const auto id = mi->getStringAttribute ("id");
                    if (auto* c = mi->getChildByName ("midi-channel"); c != nullptr && firstMidi) pi.part.channel = juce::jlimit (1, 16, c->getAllSubText().getIntValue());
                    if (auto* pr = mi->getChildByName ("midi-program"); pr != nullptr && firstMidi) pi.part.program = juce::jlimit (0, 127, pr->getAllSubText().getIntValue() - 1);
                    if (auto* u = mi->getChildByName ("midi-unpitched")) pi.unpitched[id] = juce::jlimit (0, 127, u->getAllSubText().getIntValue() - 1);
                    if (auto* c = mi->getChildByName ("midi-channel"); c != nullptr && c->getAllSubText().getIntValue() == 10) pi.part.drums = true;
                    firstMidi = false;
                }
                if (pi.part.name.isEmpty())
                    if (auto* si = sp->getChildByName ("score-instrument"))
                        if (auto* nm = si->getChildByName ("instrument-name")) pi.part.name = nm->getAllSubText().trim();
                if (pi.part.name.isEmpty()) pi.part.name = pi.id;
                infos.push_back (pi);
            }

        std::vector<juce::XmlElement*> partEls;
        for (auto& pi : infos)
        {
            juce::XmlElement* found = nullptr;
            for (auto* p : xml->getChildWithTagNameIterator ("part")) if (p->getStringAttribute ("id") == pi.id) { found = p; break; }
            partEls.push_back (found);
        }
        // parts with no entry in the part list still count
        for (auto* p : xml->getChildWithTagNameIterator ("part"))
            if (std::find (partEls.begin(), partEls.end(), p) == partEls.end())
            {
                PartInfo pi;
                pi.id = p->getStringAttribute ("id");
                pi.part.name = pi.id;
                infos.push_back (pi);
                partEls.push_back (p);
            }
        for (int i = (int) infos.size(); --i >= 0;)
            if (partEls[(size_t) i] == nullptr) { infos.erase (infos.begin() + i); partEls.erase (partEls.begin() + i); }
        if (infos.empty()) { report.error = "the score has no parts"; return false; }

        // the playing order, from the first part's barlines
        std::vector<std::vector<juce::XmlElement*>> measuresOf;
        for (auto* p : partEls)
        {
            std::vector<juce::XmlElement*> ms;
            for (auto* m : p->getChildWithTagNameIterator ("measure")) ms.push_back (m);
            measuresOf.push_back (ms);
        }
        const auto order = playingOrder (measuresOf[0], report);
        for (auto* m : measuresOf[0])
            for (auto* s : m->getChildWithTagNameIterator ("sound"))
                if (s->hasAttribute ("dacapo") || s->hasAttribute ("dalsegno") || s->hasAttribute ("tocoda")) ++report.jumpsNotFollowed;
        for (auto* m : measuresOf[0])
            for (auto* d : m->getChildWithTagNameIterator ("direction"))
                if (auto* s = d->getChildByName ("sound"); s != nullptr && (s->hasAttribute ("dacapo") || s->hasAttribute ("dalsegno") || s->hasAttribute ("tocoda")))
                    ++report.jumpsNotFollowed;

        // each part, occurrence by occurrence
        struct ONote { double pos, dur; int pitch, vel; bool tieStart, tieStop; };
        struct Occ
        {
            double length = 0;
            std::vector<ONote> notes;
            std::vector<std::pair<double, double>> tempos;
            bool hasTime = false; int num = 4, den = 4;
            bool hasKey = false; int fifths = 0; bool minor = false;
        };
        std::vector<std::vector<Occ>> occs (infos.size());
        for (size_t p = 0; p < infos.size(); ++p)
        {
            int divisions = 1, chromatic = 0, octaveChange = 0, vel = 80;
            double lastStart = 0, lastTimeLength = 4;
            for (int mi : order)
            {
                Occ occ;
                if (mi >= (int) measuresOf[p].size()) { occs[p].push_back (occ); continue; }
                double cursor = 0;
                auto dur = [&] (const juce::XmlElement* e) { auto* d = e->getChildByName ("duration"); return d != nullptr ? d->getAllSubText().getDoubleValue() / std::max (1, divisions) : 0.0; };
                auto soundAt = [&] (const juce::XmlElement* s, double at)
                {
                    if (s == nullptr) return false;
                    bool tempo = false;
                    if (s->hasAttribute ("tempo")) { const double t = s->getDoubleAttribute ("tempo"); if (t > 0) { occ.tempos.push_back ({ at, t }); tempo = true; } }
                    if (s->hasAttribute ("dynamics")) vel = juce::jlimit (1, 127, (int) std::lround (s->getDoubleAttribute ("dynamics") * 0.9));
                    return tempo;
                };
                for (auto* e : measuresOf[p][(size_t) mi]->getChildIterator())
                {
                    if (e->hasTagName ("attributes"))
                    {
                        if (auto* d = e->getChildByName ("divisions")) divisions = std::max (1, d->getAllSubText().getIntValue());
                        if (auto* k = e->getChildByName ("key"); k != nullptr && k->getChildByName ("fifths") != nullptr)
                        {
                            occ.hasKey = true;
                            occ.fifths = k->getChildByName ("fifths")->getAllSubText().getIntValue();
                            auto* mode = k->getChildByName ("mode");
                            occ.minor = mode != nullptr && mode->getAllSubText().trim() == "minor";
                        }
                        if (auto* t = e->getChildByName ("time"); t != nullptr && t->getChildByName ("beats") != nullptr)
                        {
                            int beats = 0;
                            for (auto& b : juce::StringArray::fromTokens (t->getChildByName ("beats")->getAllSubText(), "+", "")) beats += b.trim().getIntValue();
                            const int type = t->getChildByName ("beat-type") != nullptr ? t->getChildByName ("beat-type")->getAllSubText().getIntValue() : 4;
                            if (beats > 0 && type > 0) { occ.hasTime = true; occ.num = beats; occ.den = type; lastTimeLength = beats * 4.0 / type; }
                        }
                        if (auto* tr = e->getChildByName ("transpose"))
                        {
                            chromatic = tr->getChildByName ("chromatic") != nullptr ? tr->getChildByName ("chromatic")->getAllSubText().getIntValue() : 0;
                            octaveChange = tr->getChildByName ("octave-change") != nullptr ? tr->getChildByName ("octave-change")->getAllSubText().getIntValue() : 0;
                        }
                        if (auto* c = e->getChildByName ("clef"))
                            if (auto* s = c->getChildByName ("sign"); s != nullptr && s->getAllSubText().trim() == "percussion") infos[p].part.drums = true;
                    }
                    else if (e->hasTagName ("direction"))
                    {
                        double at = cursor;
                        if (auto* o = e->getChildByName ("offset"); o != nullptr && o->getStringAttribute ("sound") == "yes")
                            at += o->getAllSubText().getDoubleValue() / std::max (1, divisions);
                        const bool tempo = soundAt (e->getChildByName ("sound"), at);
                        auto* sound = e->getChildByName ("sound");
                        for (auto* dt : e->getChildWithTagNameIterator ("direction-type"))
                        {
                            if (auto* metro = dt->getChildByName ("metronome"); metro != nullptr && ! tempo)
                            {
                                auto* unit = metro->getChildByName ("beat-unit");
                                auto* pm = metro->getChildByName ("per-minute");
                                if (unit != nullptr && pm != nullptr && pm->getAllSubText().getDoubleValue() > 0)
                                {
                                    static const std::map<juce::String, double> q = { { "whole", 4 }, { "half", 2 }, { "quarter", 1 }, { "eighth", 0.5 }, { "16th", 0.25 }, { "32nd", 0.125 } };
                                    const auto it = q.find (unit->getAllSubText().trim());
                                    double perUnit = it != q.end() ? it->second : 1.0;
                                    if (metro->getChildByName ("beat-unit-dot") != nullptr) perUnit *= 1.5;
                                    occ.tempos.push_back ({ at, pm->getAllSubText().getDoubleValue() * perUnit });
                                }
                            }
                            if (auto* dyn = dt->getChildByName ("dynamics"); dyn != nullptr && (sound == nullptr || ! sound->hasAttribute ("dynamics")))
                                if (auto* mark = dyn->getFirstChildElement()) { const int v = markVelocity (mark->getTagName()); if (v > 0) vel = v; }
                        }
                    }
                    else if (e->hasTagName ("sound")) soundAt (e, cursor);
                    else if (e->hasTagName ("backup")) cursor = std::max (0.0, cursor - dur (e));
                    else if (e->hasTagName ("forward")) cursor += dur (e);
                    else if (e->hasTagName ("note"))
                    {
                        if (e->getChildByName ("grace") != nullptr) { ++report.graceSkipped; continue; }
                        const bool chord = e->getChildByName ("chord") != nullptr;
                        const double d = dur (e);
                        const double start = chord ? lastStart : cursor;
                        if (! chord) { lastStart = cursor; cursor += d; }
                        occ.length = std::max (occ.length, cursor);
                        if (e->getChildByName ("cue") != nullptr) { ++report.cueSkipped; continue; }
                        if (e->getChildByName ("rest") != nullptr) continue;
                        int pitch = -1;
                        if (auto* pt = e->getChildByName ("pitch"))
                        {
                            auto* st = pt->getChildByName ("step"); auto* oc = pt->getChildByName ("octave"); auto* al = pt->getChildByName ("alter");
                            if (st != nullptr && oc != nullptr)
                                pitch = (oc->getAllSubText().getIntValue() + 1) * 12 + stepSemis (st->getAllSubText())
                                        + (al != nullptr ? (int) std::lround (al->getAllSubText().getDoubleValue()) : 0) + chromatic + 12 * octaveChange;
                        }
                        else if (auto* up = e->getChildByName ("unpitched"))
                        {
                            infos[p].part.drums = true;
                            if (auto* ins = e->getChildByName ("instrument"))
                            {
                                const auto it = infos[p].unpitched.find (ins->getStringAttribute ("id"));
                                if (it != infos[p].unpitched.end()) pitch = it->second;
                            }
                            if (pitch < 0)
                            {
                                auto* st = up->getChildByName ("display-step"); auto* oc = up->getChildByName ("display-octave");
                                if (st != nullptr && oc != nullptr) pitch = (oc->getAllSubText().getIntValue() + 1) * 12 + stepSemis (st->getAllSubText());
                            }
                        }
                        if (pitch < 0 || pitch > 127 || d <= 0) continue;
                        bool tieStart = false, tieStop = false;
                        for (auto* t : e->getChildWithTagNameIterator ("tie"))
                        {
                            tieStart = tieStart || t->getStringAttribute ("type") == "start";
                            tieStop = tieStop || t->getStringAttribute ("type") == "stop";
                        }
                        if (auto* nt = e->getChildByName ("notations"))
                            for (auto* t : nt->getChildWithTagNameIterator ("tied"))
                            {
                                tieStart = tieStart || t->getStringAttribute ("type") == "start";
                                tieStop = tieStop || t->getStringAttribute ("type") == "stop";
                            }
                        if (e->getChildByName ("time-modification") != nullptr) ++report.tupletNotes;
                        const int v = e->hasAttribute ("dynamics") ? juce::jlimit (1, 127, (int) std::lround (e->getDoubleAttribute ("dynamics") * 0.9)) : vel;
                        occ.notes.push_back ({ start, d, pitch, v, tieStart, tieStop });
                    }
                    occ.length = std::max (occ.length, cursor);
                }
                if (occ.length < 1e-12) occ.length = lastTimeLength;
                occs[p].push_back (occ);
            }
        }

        // one length per occurrence (the longest part's), then notes in place, ties joined
        std::vector<double> starts;
        double at = 0;
        for (size_t k = 0; k < order.size(); ++k)
        {
            starts.push_back (at);
            double len = 0;
            for (auto& po : occs) len = std::max (len, po[k].length);
            at += len;
        }
        for (size_t p = 0; p < infos.size(); ++p)
        {
            auto& part = infos[p].part;
            if (part.drums) part.channel = 10;
            std::map<int, std::vector<size_t>> open;          // pitch -> notes waiting for their tie's end
            for (size_t k = 0; k < order.size(); ++k)
            {
                auto ns = occs[p][k].notes;
                std::stable_sort (ns.begin(), ns.end(), [] (const ONote& a, const ONote& b) { return a.pos < b.pos - 1e-12; });
                for (auto& n : ns)
                {
                    const double s = starts[k] + n.pos;
                    size_t idx = part.notes.size();
                    if (n.tieStop)
                    {
                        auto& w = open[n.pitch];
                        for (size_t i = 0; i < w.size(); ++i)
                        {
                            auto& prev = part.notes[w[i]];
                            if (std::abs (prev.start + prev.length - s) < 1e-6) { idx = w[i]; w.erase (w.begin() + (long) i); break; }
                        }
                    }
                    if (idx < part.notes.size()) part.notes[idx].length = s + n.dur - part.notes[idx].start;
                    else part.notes.push_back ({ n.pitch, s, n.dur, n.vel });
                    if (n.tieStart) open[n.pitch].push_back (idx);
                }
            }
            std::stable_sort (part.notes.begin(), part.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start - 1e-12; });
            out.parts.push_back (part);
        }

        // tempos (first part first), metres and keys (the first part's), each where it changes
        int lastChromatic = 0;
        for (size_t p = 0; p < infos.size(); ++p)
            for (size_t k = 0; k < order.size(); ++k)
                for (auto& t : occs[p][k].tempos)
                {
                    const double pos = starts[k] + t.first;
                    bool known = false;
                    for (auto& x : out.tempos) known = known || std::abs (x.at - pos) < 1e-9;
                    if (! known) out.tempos.push_back ({ pos, t.second });
                }
        std::sort (out.tempos.begin(), out.tempos.end(), [] (const Tempo& a, const Tempo& b) { return a.at < b.at; });
        for (size_t i = 1; i < out.tempos.size();)
            if (std::abs (out.tempos[i].bpm - out.tempos[i - 1].bpm) < 1e-9) out.tempos.erase (out.tempos.begin() + (long) i); else ++i;
        {
            // the first part's transposition, for its key at concert pitch
            for (auto* m : measuresOf[0])
                if (auto* a = m->getChildByName ("attributes"))
                    if (auto* tr = a->getChildByName ("transpose")) { if (auto* c = tr->getChildByName ("chromatic")) lastChromatic = c->getAllSubText().getIntValue(); break; }
        }
        for (size_t k = 0; k < order.size(); ++k)
        {
            auto& o = occs[0][k];
            if (o.hasTime && (out.metres.empty() || out.metres.back().num != o.num || out.metres.back().den != o.den))
                out.metres.push_back ({ starts[k], o.num, o.den });
            if (o.hasKey)
            {
                int f = o.fifths + lastChromatic * 7;
                f = ((f % 12) + 12) % 12;
                if (f > 6) f -= 12;
                if (out.keys.empty() || out.keys.back().fifths != f || out.keys.back().minor != o.minor) out.keys.push_back ({ starts[k], f, o.minor });
            }
        }

        report.parts = (int) out.parts.size();
        report.notes = out.numNotes();
        report.measures = (int) order.size();
        report.tempos = (int) out.tempos.size();
        report.metres = (int) out.metres.size();
        report.ok = true;
        return true;
    }

    //==============================================================================
    inline bool isCompressed (const juce::File& f)
    {
        if (f.hasFileExtension ("mxl")) return true;
        juce::FileInputStream in (f);
        char magic[4] = {};
        return in.openedOk() && in.read (magic, 4) == 4 && magic[0] == 'P' && magic[1] == 'K' && magic[2] == 3 && magic[3] == 4;
    }

    inline bool readFile (const juce::File& f, Score& out, Report& report)
    {
        report = {};
        if (! f.existsAsFile()) { report.error = "the file is not there"; return false; }
        if (! isCompressed (f)) return read (f.loadFileAsString(), out, report);

        juce::ZipFile zip (f);
        if (zip.getNumEntries() == 0) { report.error = "the compressed MusicXML file (.mxl) cannot be opened"; return false; }
        juce::String path;
        if (auto* c = zip.getEntry ("META-INF/container.xml"))
            if (std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*c)); in != nullptr)
                if (auto x = juce::parseXML (in->readEntireStreamAsString()))
                    if (auto* rfs = x->getChildByName ("rootfiles"))
                        if (auto* rf = rfs->getChildByName ("rootfile")) path = rf->getStringAttribute ("full-path");
        const juce::ZipFile::ZipEntry* entry = path.isNotEmpty() ? zip.getEntry (path) : nullptr;
        for (int i = 0; entry == nullptr && i < zip.getNumEntries(); ++i)
        {
            auto* e = zip.getEntry (i);
            if (! e->filename.startsWith ("META-INF") && (e->filename.endsWithIgnoreCase (".xml") || e->filename.endsWithIgnoreCase (".musicxml"))) entry = e;
        }
        if (entry == nullptr) { report.error = "the compressed MusicXML file (.mxl) holds no score"; return false; }
        std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*entry));
        if (in == nullptr) { report.error = "the compressed MusicXML file (.mxl) cannot be read"; return false; }
        return read (in->readEntireStreamAsString(), out, report);
    }

    /** Writes .mxl (compressed, with META-INF/container.xml) for that extension, else plain MusicXML. */
    inline bool writeFile (const Score& score, const juce::File& f, Report& report)
    {
        const auto text = write (score, report);
        f.deleteFile();
        if (! f.hasFileExtension ("mxl"))
        {
            report.ok = f.replaceWithText (text, false, false, "\n");
            if (! report.ok) report.error = "the file cannot be written";
            return report.ok;
        }
        const auto inner = f.getFileNameWithoutExtension().replaceCharacters ("/\\:", "---") + ".musicxml";
        juce::ZipFile::Builder zip;
        const juce::String mime ("application/vnd.recordare.musicxml");
        zip.addEntry (new juce::MemoryInputStream (mime.toRawUTF8(), mime.getNumBytesAsUTF8(), true), 0, "mimetype", juce::Time::getCurrentTime());
        juce::XmlElement cont ("container");
        auto* rf = cont.createNewChildElement ("rootfiles")->createNewChildElement ("rootfile");
        rf->setAttribute ("full-path", inner);
        rf->setAttribute ("media-type", "application/vnd.recordare.musicxml+xml");
        const auto container = cont.toString();
        zip.addEntry (new juce::MemoryInputStream (container.toRawUTF8(), container.getNumBytesAsUTF8(), true), 9, "META-INF/container.xml", juce::Time::getCurrentTime());
        zip.addEntry (new juce::MemoryInputStream (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 9, inner, juce::Time::getCurrentTime());
        juce::FileOutputStream out (f);
        report.ok = out.openedOk() && zip.writeToStream (out, nullptr);
        if (! report.ok) report.error = "the file cannot be written";
        return report.ok;
    }
}

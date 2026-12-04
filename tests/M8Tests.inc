// Included by EngineSelfTest.cpp. MIDI tools and score layout.

#include "midi/MidiTools.h"
#include "midi/Score.h"

namespace midittest
{
    struct N { int p; double s, l; int v; };

    inline te::MidiClip* makeClip (te::Edit& edit, const std::vector<N>& notes, double startBeat = 0.0)
    {
        auto* t = te::getAudioTracks (edit)[0];
        for (auto* c : t->getClips()) if (dynamic_cast<te::MidiClip*> (c)) c->removeFromParent();
        auto& ts = edit.tempoSequence;
        auto mc = t->insertMIDIClip ("test", { ts.toTime (te::BeatPosition::fromBeats (startBeat)), ts.toTime (te::BeatPosition::fromBeats (startBeat + 16)) }, nullptr);
        for (auto& n : notes) mc->getSequence().addNote (n.p, te::BeatPosition::fromBeats (n.s), te::BeatDuration::fromBeats (n.l), n.v, 0, nullptr);
        return mc.get();
    }

    inline std::vector<N> read (te::MidiClip& c)
    {
        std::vector<N> out;
        for (auto* n : c.getSequence().getNotes()) out.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats(), n->getLengthBeats().inBeats(), n->getVelocity() });
        std::sort (out.begin(), out.end(), [] (const N& a, const N& b) { return a.s != b.s ? a.s < b.s : a.p < b.p; });
        return out;
    }

    inline bool near (double a, double b, double tol = 1e-6) { return std::abs (a - b) <= tol; }
}

static void midiToolsTests (te::Engine& engine, const juce::File& dir)
{
    using namespace midittest;
    namespace mt = tonkori::midi;
    auto edit = newEdit (engine, dir, "midi_tools", 1);

    // quantise: to 1/16, full strength; and swing on 1/8
    {
        auto* c = makeClip (*edit, { { 60, 0.07, 0.4, 100 }, { 62, 0.52, 0.4, 100 }, { 64, 1.23, 0.4, 100 } });
        mt::QuantiseOptions o; o.grid = 0.25;
        mt::quantise (*c, {}, o);
        auto r = read (*c);
        check (near (r[0].s, 0.0) && near (r[1].s, 0.5) && near (r[2].s, 1.25) && near (r[0].l, 0.4), "MIDI: quantise to 1/16 moves starts, keeps lengths");
        auto* c2 = makeClip (*edit, { { 60, 0.0, 0.2, 100 }, { 60, 0.5, 0.2, 100 }, { 60, 1.0, 0.2, 100 }, { 60, 1.5, 0.2, 100 } });
        o.grid = 0.5; o.swing = 1.0;
        mt::quantise (*c2, {}, o);
        r = read (*c2);
        check (near (r[0].s, 0.0) && near (r[1].s, 0.5 + 0.5 / 3.0) && near (r[2].s, 1.0) && near (r[3].s, 1.5 + 0.5 / 3.0),
               "MIDI: 100 % swing on 1/8 gives the triplet feel (off-beats at 2/3)");
        auto* c3 = makeClip (*edit, { { 60, 0.1, 0.5, 100 } });
        o = {}; o.grid = 0.25; o.strength = 0.5;
        mt::quantise (*c3, {}, o);
        check (near (read (*c3)[0].s, 0.05), "MIDI: 50 % quantise moves half way");
    }

    // legato, fixed length, transpose, scale snap
    {
        auto* c = makeClip (*edit, { { 60, 0, 0.25, 100 }, { 64, 0, 0.25, 100 }, { 62, 1, 0.25, 100 }, { 65, 3, 0.25, 100 } });
        mt::legato (*c, {});
        auto r = read (*c);
        check (near (r[0].l, 1.0) && near (r[1].l, 1.0) && near (r[2].l, 2.0) && near (r[3].l, 0.25), "MIDI: legato fills to the next onset (chords together, last unchanged)");
        mt::transpose (*c, {}, 12);
        r = read (*c);
        check (r[0].p == 72 && r[3].p == 77, "MIDI: transpose an octave");
        auto* d = makeClip (*edit, { { 61, 0, 1, 100 }, { 66, 1, 1, 100 }, { 63, 2, 1, 100 } });
        tonkori::notes::Scale sc; sc.root = 0; sc.type = 1;   // C major
        mt::snapToScale (*d, {}, sc);
        r = read (*d);
        check ((r[0].p == 60 || r[0].p == 62) && (r[1].p == 65 || r[1].p == 67) && (r[2].p == 62 || r[2].p == 64), "MIDI: snap to C major moves C#, F#, Eb onto the scale");
    }

    // velocity tools
    {
        auto* c = makeClip (*edit, { { 60, 0, 1, 40 }, { 60, 1, 1, 80 }, { 60, 2, 1, 120 } });
        mt::scaleVelocity (*c, {}, 0.5);
        auto r = read (*c);
        check (r[0].v == 60 && r[1].v == 80 && r[2].v == 100, "MIDI: compress velocity halves the spread around the average");
        mt::rampVelocity (*c, {}, 20, 120);
        r = read (*c);
        check (r[0].v == 20 && r[1].v == 70 && r[2].v == 120, "MIDI: crescendo 20 to 120 in a straight line");
    }

    // reverse, invert, stretch, strum
    {
        auto* c = makeClip (*edit, { { 60, 0, 1, 100 }, { 62, 1, 1, 100 }, { 67, 2, 2, 100 } });
        mt::reverse (*c, {});
        auto r = read (*c);
        check (r[0].p == 67 && near (r[0].s, 0) && near (r[0].l, 2) && r[2].p == 60 && near (r[2].s, 3), "MIDI: reverse plays the line backwards");
        mt::invert (*c, {});
        r = read (*c);
        check (r[0].p == 60 && r[2].p == 67 && r[1].p == 65, "MIDI: invert mirrors the pitches inside their range");
        mt::stretch (*c, {}, 2.0);
        r = read (*c);
        check (near (r[2].s, 6) && near (r[0].l, 4), "MIDI: twice as long doubles positions and lengths");
        auto* s = makeClip (*edit, { { 64, 0, 1, 100 }, { 60, 0, 1, 100 }, { 67, 0, 1, 100 } });
        mt::strum (*s, {}, 0.0625, true);
        r = read (*s);
        check (r[0].p == 60 && near (r[0].s, 0) && r[1].p == 64 && near (r[1].s, 0.0625) && r[2].p == 67 && near (r[2].s, 0.125) && near (r[2].s + r[2].l, 1.0),
               "MIDI: strum down spreads a chord low to high, keeping the chord's end");
    }

    // chords and arpeggios
    {
        auto* c = makeClip (*edit, { { 62, 0, 1, 90 } });
        tonkori::notes::Scale sc; sc.root = 0; sc.type = 1;   // C major: D minor triad D F A
        mt::chordify (*c, {}, mt::ChordType::triad, sc);
        auto r = read (*c);
        check (r.size() == 3 && r[0].p == 62 && r[1].p == 65 && r[2].p == 69, "MIDI: a triad on D in C major is D-F-A");
        mt::arpeggiate (*c, {}, 0.25, mt::ArpPattern::up);
        r = read (*c);
        check (r.size() == 4 && r[0].p == 62 && r[1].p == 65 && r[2].p == 69 && r[3].p == 62 && near (r[3].s, 0.75),
               "MIDI: arpeggiate up at 1/16 cycles the chord through its length");
    }

    // chop, glue, clean-up, euclid
    {
        auto* c = makeClip (*edit, { { 38, 0, 1, 100 } });
        mt::chop (*c, {}, 0.25);
        check (read (*c).size() == 4, "MIDI: chop a beat at 1/16 makes four notes");
        mt::glue (*c, {});
        auto r = read (*c);
        check (r.size() == 1 && near (r[0].l, 1.0), "MIDI: glue joins them again");
        auto* d = makeClip (*edit, { { 60, 0, 1, 100 }, { 60, 0, 0.5, 90 }, { 60, 0.5, 1, 100 }, { 62, 2, 0.01, 100 } });
        const int removed = mt::cleanUp (*d, {}, 1.0 / 16.0);
        r = read (*d);
        check (removed == 2 && r.size() == 2 && near (r[0].l, 0.5), "MIDI: clean-up removes the double and the tiny note, trims the overlap");
        auto e = mt::euclid (3, 8);
        check (e == std::vector<bool> { true, false, false, true, false, false, true, false }, "MIDI: Euclidean 3 in 8 is the tresillo");
    }

    // score layout
    {
        namespace sc = tonkori::score;
        check (sc::keySignature (7, 1) == 1 && sc::keySignature (5, 1) == -1 && sc::keySignature (9, 2) == 0 && sc::keySignature (2, 5) == 0
                   && sc::keySignature (4, 2) == 1, "Score: key signatures (G major 1#, F major 1b, A minor, D dorian, E minor 1#)");
        // 4/4: C4 dotted quarter, D4 eighth, E4 half; then F#4 whole note tied over the bar into a quarter
        std::vector<sc::InNote> in { { 60, 0, 1.5, 0 }, { 62, 1.5, 0.5, 1 }, { 64, 2, 2, 2 }, { 66, 4, 5, 3 } };
        auto L = sc::layout (in, 4, 4, 0);
        const auto& m0 = L.measures[0].staff[0];
        bool ok = L.measures.size() == 3 && L.trebleOnly && m0.size() == 3
               && m0[0].value == sc::Value::quarter && m0[0].dotted && m0[1].value == sc::Value::eighth && m0[2].value == sc::Value::half;
        const auto& m1 = L.measures[1].staff[0];
        const auto& m2 = L.measures[2].staff[0];
        ok = ok && m1.size() == 1 && m1[0].value == sc::Value::whole && m1[0].tieToNext && m1[0].heads[0].accidental == 1
                && m2.size() >= 2 && ! m2[0].rest && m2[0].value == sc::Value::quarter && m2[0].heads[0].accidental == 99 && m2.back().rest;
        check (ok, "Score: dotted quarter + eighth + half; a long F# tied over the bar (sharp once), then rests");
        // positions: middle C one ledger line below the treble staff; G4 on the second line
        auto L2 = sc::layout ({ { 60, 0, 1, 0 }, { 67, 1, 1, 1 }, { 43, 2, 1, 2 } }, 4, 4, 0);
        int bassPos = 99;
        for (auto& e : L2.measures[0].staff[1]) if (! e.rest) { bassPos = e.heads[0].staffPos; break; }
        check (L2.grand && L2.measures[0].staff[0][0].heads[0].staffPos == -2 && L2.measures[0].staff[0][1].heads[0].staffPos == 2 && bassPos == 0
                   && L2.measures[0].staff[1][0].rest && L2.measures[0].staff[1][0].value == sc::Value::half,
               "Score: staff positions (C4 ledger, G4 second line, G2 bass bottom line), a half rest before it");
        // an off-beat eighth after an eighth rest
        auto L3 = sc::layout ({ { 72, 0.5, 0.5, 0 } }, 4, 4, 0);
        const auto& e3 = L3.measures[0].staff[0];
        check (e3.size() >= 3 && e3[0].rest && e3[0].value == sc::Value::eighth && ! e3[1].rest && e3[1].value == sc::Value::eighth,
               "Score: an off-beat eighth note follows an eighth rest");
        // F major: B flat needs no accidental, B natural does
        auto L4 = sc::layout ({ { 70, 0, 1, 0 }, { 71, 1, 1, 1 } }, 4, 4, -1);
        check (L4.measures[0].staff[0][0].heads[0].accidental == 99 && L4.measures[0].staff[0][1].heads[0].accidental == 0,
               "Score: in F major, B flat is in the key and B natural gets a natural sign");
    }
}

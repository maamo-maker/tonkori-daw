// Included by EngineSelfTest.cpp. Build 52, MusicXML import and export (lane C), self-test group 97.
// Written before the code it tests. A score written by Tonkori must read back with every note's pitch,
// start, length and velocity unchanged (on the notation grid), with its tempos, metres and key; notes off
// the grid are moved onto it and counted. Files as other applications write them (MuseScore: voices,
// chords, ties, triplets, grace notes, repeats with endings; Finale: a pickup, a change of divisions, a
// transposing clarinet, <forward>, a metronome mark with no <sound>; Dorico: percussion through
// <unpitched> and <midi-unpitched>; a timewise file) must read as a musician reads them. In a session,
// MIDI clips go out and come back through the session's tempo map and metres (a 6/8 section included).

#include "midi/MusicXml.h"
#include "midi/MusicXmlSession.h"

namespace musicxmltest
{
    namespace mx = tonkori::musicxml;

    struct Flat { int part, pitch, velocity; double start, length; };

    inline std::vector<Flat> flat (const mx::Score& s)
    {
        std::vector<Flat> v;
        for (int p = 0; p < (int) s.parts.size(); ++p)
            for (auto& n : s.parts[(size_t) p].notes) v.push_back ({ p, n.pitch, n.velocity, n.start, n.length });
        std::sort (v.begin(), v.end(), [] (const Flat& a, const Flat& b)
        {
            if (a.part != b.part) return a.part < b.part;
            if (std::abs (a.start - b.start) > 1e-9) return a.start < b.start;
            if (a.pitch != b.pitch) return a.pitch < b.pitch;
            return a.length < b.length;
        });
        return v;
    }

    /** "" when the two scores hold the same notes (within tol quarters), else the first difference. */
    inline juce::String sameNotes (const mx::Score& a, const mx::Score& b, double tol = 1e-9)
    {
        auto x = flat (a), y = flat (b);
        if (x.size() != y.size()) return juce::String ((int) x.size()) + " notes against " + juce::String ((int) y.size());
        for (size_t i = 0; i < x.size(); ++i)
        {
            auto& p = x[i]; auto& q = y[i];
            if (p.part != q.part || p.pitch != q.pitch || p.velocity != q.velocity
                || std::abs (p.start - q.start) > tol || std::abs (p.length - q.length) > tol)
                return "note " + juce::String ((int) i) + ": part " + juce::String (p.part) + " pitch " + juce::String (p.pitch) + " vel " + juce::String (p.velocity)
                       + " at " + juce::String (p.start, 6) + " len " + juce::String (p.length, 6) + ", read back part " + juce::String (q.part) + " pitch "
                       + juce::String (q.pitch) + " vel " + juce::String (q.velocity) + " at " + juce::String (q.start, 6) + " len " + juce::String (q.length, 6);
        }
        return {};
    }

    inline juce::String sameMaps (const mx::Score& a, const mx::Score& b)
    {
        if (a.tempos.size() != b.tempos.size()) return juce::String ((int) a.tempos.size()) + " tempos against " + juce::String ((int) b.tempos.size());
        for (size_t i = 0; i < a.tempos.size(); ++i)
            if (std::abs (a.tempos[i].at - b.tempos[i].at) > 1e-9 || std::abs (a.tempos[i].bpm - b.tempos[i].bpm) > 1e-6)
                return "tempo " + juce::String ((int) i) + ": " + juce::String (a.tempos[i].bpm) + " at " + juce::String (a.tempos[i].at)
                       + ", read back " + juce::String (b.tempos[i].bpm) + " at " + juce::String (b.tempos[i].at);
        if (a.metres.size() != b.metres.size()) return juce::String ((int) a.metres.size()) + " metres against " + juce::String ((int) b.metres.size());
        for (size_t i = 0; i < a.metres.size(); ++i)
            if (std::abs (a.metres[i].at - b.metres[i].at) > 1e-9 || a.metres[i].num != b.metres[i].num || a.metres[i].den != b.metres[i].den)
                return "metre " + juce::String ((int) i) + " differs";
        return {};
    }

    inline mx::Note N (int pitch, double start, double length, int vel = 80) { return { pitch, start, length, vel }; }

    /** Three parts over 4/4, 3/4 and 6/8 with a tempo change and two flats: chords, a second voice, ties
        across barlines, triplets, dotted values, a 64th, a note over two bars, a bass line and a drum kit. */
    inline mx::Score writtenScore()
    {
        mx::Score s;
        s.title = "Round Trip";
        s.tempos = { { 0.0, 96.0 }, { 8.0, 120.0 } };
        s.metres = { { 0.0, 4, 4 }, { 8.0, 3, 4 }, { 14.0, 6, 8 } };
        s.keys = { { 0.0, -2, false } };

        mx::Part piano;
        piano.name = "Piano"; piano.channel = 1; piano.program = 0;
        piano.notes = { N (60, 0, 1, 70), N (64, 0, 1, 70), N (67, 0, 1, 70),      // a chord
                        N (72, 0, 2, 85),                                           // over it, in a second voice
                        N (74, 2, 3, 90),                                           // over the barline: tied
                        N (76, 5, 1.0 / 3, 100), N (77, 5 + 1.0 / 3, 1.0 / 3, 101), N (79, 5 + 2.0 / 3, 1.0 / 3, 102),   // triplets
                        N (48, 0, 4, 60),                                           // the bass staff
                        N (49, 4, 0.25, 61), N (51, 4.25, 0.75, 62),                // a sixteenth, a dotted eighth
                        N (53, 6, 1.0 / 16, 63),                                    // a 64th
                        N (43, 8, 6, 64),                                           // over both bars of 3/4: tied
                        N (70, 14, 1.5, 110), N (69, 15.5, 1.5, 111) };             // dotted quarters in 6/8
        mx::Part bass;
        bass.name = "Bass"; bass.channel = 2; bass.program = 33;
        for (int i = 0; i < 8; ++i) bass.notes.push_back (N (28 + (i % 3), i * 0.5, 0.5, 64 + i));
        mx::Part kit;
        kit.name = "Drums"; kit.channel = 10; kit.drums = true;
        for (int i = 0; i < 4; ++i) kit.notes.push_back (N (36, i, 0.25, 100));
        kit.notes.push_back (N (38, 1, 0.25, 90)); kit.notes.push_back (N (38, 3, 0.25, 90));
        for (int i = 0; i < 8; ++i) kit.notes.push_back (N (42, i * 0.5, 0.25, 70));
        s.parts = { piano, bass, kit };
        return s;
    }

    //==============================================================================
    // Files as other applications write them. Each is valid MusicXML 4.0 (or 3.1, as these applications write).

    inline const char* museScoreStyle()
    {
        return R"(<?xml version="1.0" encoding="UTF-8" standalone="no"?>
<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">
<score-partwise version="4.0">
  <work><work-title>Repeat Test</work-title></work>
  <identification><encoding><software>MuseScore 4.4.4</software><encoding-date>2026-12-01</encoding-date></encoding></identification>
  <part-list>
    <score-part id="P1"><part-name>Flute</part-name>
      <score-instrument id="P1-I1"><instrument-name>Flute</instrument-name></score-instrument>
      <midi-device id="P1-I1" port="1"></midi-device>
      <midi-instrument id="P1-I1"><midi-channel>1</midi-channel><midi-program>74</midi-program><volume>78.7402</volume><pan>0</pan></midi-instrument>
    </score-part>
    <score-part id="P2"><part-name>Piano</part-name>
      <score-instrument id="P2-I1"><instrument-name>Piano</instrument-name></score-instrument>
      <midi-instrument id="P2-I1"><midi-channel>2</midi-channel><midi-program>1</midi-program></midi-instrument>
    </score-part>
  </part-list>
  <part id="P1">
    <measure number="1" width="300">
      <attributes><divisions>12</divisions><key><fifths>1</fifths><mode>major</mode></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
      <direction placement="above"><direction-type><metronome parentheses="no"><beat-unit>quarter</beat-unit><per-minute>100</per-minute></metronome></direction-type><sound tempo="100"/></direction>
      <direction placement="below"><direction-type><dynamics><mf/></dynamics></direction-type><sound dynamics="88.89"/></direction>
      <note><pitch><step>G</step><octave>4</octave></pitch><duration>12</duration><voice>1</voice><type>quarter</type><stem>up</stem></note>
      <note><grace slash="yes"/><pitch><step>A</step><octave>4</octave></pitch><voice>1</voice><type>eighth</type><stem>up</stem></note>
      <note><pitch><step>A</step><octave>4</octave></pitch><duration>4</duration><voice>1</voice><type>eighth</type><time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><stem>up</stem><beam number="1">begin</beam><notations><tuplet type="start" bracket="no"/></notations></note>
      <note><pitch><step>B</step><octave>4</octave></pitch><duration>4</duration><voice>1</voice><type>eighth</type><time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><stem>down</stem><beam number="1">continue</beam></note>
      <note><pitch><step>C</step><octave>5</octave></pitch><duration>4</duration><voice>1</voice><type>eighth</type><time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><stem>down</stem><beam number="1">end</beam><notations><tuplet type="stop"/></notations></note>
      <note><pitch><step>D</step><octave>5</octave></pitch><duration>24</duration><tie type="start"/><voice>1</voice><type>half</type><stem>down</stem><notations><tied type="start"/></notations></note>
    </measure>
    <measure number="2" width="250">
      <barline location="left"><bar-style>heavy-light</bar-style><repeat direction="forward"/></barline>
      <note><pitch><step>D</step><octave>5</octave></pitch><duration>12</duration><tie type="stop"/><voice>1</voice><type>quarter</type><stem>down</stem><notations><tied type="stop"/></notations></note>
      <note><pitch><step>E</step><octave>5</octave></pitch><duration>12</duration><voice>1</voice><type>quarter</type><stem>down</stem></note>
      <note><chord/><pitch><step>G</step><octave>5</octave></pitch><duration>12</duration><voice>1</voice><type>quarter</type><stem>down</stem></note>
      <note><rest/><duration>24</duration><voice>1</voice><type>half</type></note>
    </measure>
    <measure number="3" width="200">
      <barline location="left"><ending number="1" type="start">1.</ending></barline>
      <direction placement="above"><direction-type><metronome parentheses="no"><beat-unit>quarter</beat-unit><per-minute>120</per-minute></metronome></direction-type><sound tempo="120"/></direction>
      <note><pitch><step>F</step><alter>1</alter><octave>5</octave></pitch><duration>48</duration><voice>1</voice><type>whole</type></note>
      <barline location="right"><bar-style>light-heavy</bar-style><ending number="1" type="stop"/><repeat direction="backward"/></barline>
    </measure>
    <measure number="4" width="200">
      <barline location="left"><ending number="2" type="start">2.</ending></barline>
      <direction placement="below"><direction-type><dynamics><f/></dynamics></direction-type><sound dynamics="106.67"/></direction>
      <note><pitch><step>G</step><octave>5</octave></pitch><duration>48</duration><voice>1</voice><type>whole</type></note>
      <barline location="right"><bar-style>light-heavy</bar-style><ending number="2" type="discontinue"/></barline>
    </measure>
  </part>
  <part id="P2">
    <measure number="1">
      <attributes><divisions>12</divisions><key><fifths>1</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><staves>2</staves>
        <clef number="1"><sign>G</sign><line>2</line></clef><clef number="2"><sign>F</sign><line>4</line></clef></attributes>
      <note><pitch><step>C</step><octave>5</octave></pitch><duration>48</duration><voice>1</voice><type>whole</type><staff>1</staff></note>
      <backup><duration>48</duration></backup>
      <note><pitch><step>E</step><octave>4</octave></pitch><duration>24</duration><voice>2</voice><type>half</type><stem>down</stem><staff>1</staff></note>
      <note><pitch><step>G</step><octave>4</octave></pitch><duration>24</duration><voice>2</voice><type>half</type><stem>down</stem><staff>1</staff></note>
      <backup><duration>48</duration></backup>
      <note><pitch><step>C</step><octave>3</octave></pitch><duration>48</duration><voice>5</voice><type>whole</type><staff>2</staff></note>
      <note><chord/><pitch><step>G</step><octave>3</octave></pitch><duration>48</duration><voice>5</voice><type>whole</type><staff>2</staff></note>
    </measure>
    <measure number="2">
      <barline location="left"><repeat direction="forward"/></barline>
      <forward><duration>24</duration><voice>1</voice><staff>1</staff></forward>
      <note><pitch><step>C</step><octave>5</octave></pitch><duration>24</duration><voice>1</voice><type>half</type><staff>1</staff></note>
      <backup><duration>48</duration></backup>
      <note><rest measure="yes"/><duration>48</duration><voice>5</voice><staff>2</staff></note>
    </measure>
    <measure number="3">
      <barline location="left"><ending number="1" type="start"/></barline>
      <note><rest measure="yes"/><duration>48</duration><voice>1</voice><staff>1</staff></note>
      <backup><duration>48</duration></backup>
      <note><rest measure="yes"/><duration>48</duration><voice>5</voice><staff>2</staff></note>
      <barline location="right"><ending number="1" type="stop"/><repeat direction="backward"/></barline>
    </measure>
    <measure number="4">
      <barline location="left"><ending number="2" type="start"/></barline>
      <note><rest measure="yes"/><duration>48</duration><voice>1</voice><staff>1</staff></note>
      <backup><duration>48</duration></backup>
      <note><rest measure="yes"/><duration>48</duration><voice>5</voice><staff>2</staff></note>
      <barline location="right"><ending number="2" type="discontinue"/></barline>
    </measure>
  </part>
</score-partwise>
)";
    }

    inline const char* finaleStyle()
    {
        return R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 3.1 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">
<score-partwise version="3.1">
  <identification><encoding><software>Finale v27.4 for Mac</software><encoding-date>2026-11-20</encoding-date><supports attribute="new-system" element="print" type="yes" value="yes"/></encoding></identification>
  <part-list>
    <score-part id="P1"><part-name>Clarinet in B<accidental-text>flat</accidental-text></part-name><part-name-display><display-text>Clarinet in B</display-text><accidental-text>flat</accidental-text></part-name-display>
      <score-instrument id="P1-I1"><instrument-name>Clarinet in Bb</instrument-name></score-instrument>
      <midi-instrument id="P1-I1"><midi-channel>3</midi-channel><midi-program>72</midi-program></midi-instrument>
    </score-part>
  </part-list>
  <part id="P1">
    <measure number="0" implicit="yes" width="120">
      <print><system-layout><top-system-distance>200</top-system-distance></system-layout></print>
      <attributes><divisions>1</divisions><key><fifths>2</fifths><mode>major</mode></key><time><beats>3</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
        <transpose><diatonic>-1</diatonic><chromatic>-2</chromatic></transpose></attributes>
      <direction placement="above"><direction-type><metronome parentheses="no"><beat-unit>half</beat-unit><per-minute>40</per-minute></metronome></direction-type><voice>1</voice><staff>1</staff></direction>
      <note><pitch><step>D</step><octave>5</octave></pitch><duration>1</duration><voice>1</voice><type>quarter</type><stem>down</stem></note>
    </measure>
    <measure number="1" width="220">
      <attributes><divisions>4</divisions></attributes>
      <note dynamics="111.11"><pitch><step>E</step><octave>5</octave></pitch><duration>2</duration><voice>1</voice><type>eighth</type><stem>down</stem></note>
      <forward><duration>2</duration><voice>1</voice><staff>1</staff></forward>
      <note><pitch><step>F</step><alter>1</alter><octave>5</octave></pitch><duration>4</duration><voice>1</voice><type>quarter</type><stem>down</stem></note>
      <note><rest/><duration>4</duration><voice>1</voice><type>quarter</type></note>
    </measure>
    <measure number="2" width="180">
      <note><rest measure="yes"/><duration>12</duration><voice>1</voice></note>
      <barline location="right"><bar-style>light-heavy</bar-style></barline>
    </measure>
  </part>
</score-partwise>
)";
    }

    inline const char* doricoPercussion()
    {
        return R"(<?xml version="1.0" encoding="UTF-8" standalone="no"?>
<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">
<score-partwise version="4.0">
  <identification><encoding><software>Dorico 5.1.81.2225</software><encoding-date>2026-10-02</encoding-date></encoding></identification>
  <part-list>
    <score-part id="P1"><part-name>Drum Set</part-name>
      <score-instrument id="P1-I36"><instrument-name>Bass Drum</instrument-name></score-instrument>
      <score-instrument id="P1-I39"><instrument-name>Snare</instrument-name></score-instrument>
      <score-instrument id="P1-I43"><instrument-name>Hi-Hat Closed</instrument-name></score-instrument>
      <midi-instrument id="P1-I36"><midi-channel>10</midi-channel><midi-unpitched>36</midi-unpitched></midi-instrument>
      <midi-instrument id="P1-I39"><midi-channel>10</midi-channel><midi-unpitched>39</midi-unpitched></midi-instrument>
      <midi-instrument id="P1-I43"><midi-channel>10</midi-channel><midi-unpitched>43</midi-unpitched></midi-instrument>
    </score-part>
  </part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>2</divisions><time><beats>2</beats><beat-type>4</beat-type></time><clef><sign>percussion</sign></clef></attributes>
      <sound tempo="132"/>
      <note><unpitched><display-step>G</display-step><display-octave>5</display-octave></unpitched><duration>1</duration><instrument id="P1-I43"/><voice>1</voice><type>eighth</type><notehead>x</notehead></note>
      <note><chord/><unpitched><display-step>F</display-step><display-octave>4</display-octave></unpitched><duration>1</duration><instrument id="P1-I36"/><voice>1</voice><type>eighth</type></note>
      <note><unpitched><display-step>G</display-step><display-octave>5</display-octave></unpitched><duration>1</duration><instrument id="P1-I43"/><voice>1</voice><type>eighth</type><notehead>x</notehead></note>
      <note><unpitched><display-step>C</display-step><display-octave>5</display-octave></unpitched><duration>2</duration><instrument id="P1-I39"/><voice>1</voice><type>quarter</type></note>
      <note><chord/><unpitched><display-step>E</display-step><display-octave>4</display-octave></unpitched><duration>2</duration><voice>1</voice><type>quarter</type></note>
    </measure>
  </part>
</score-partwise>
)";
    }

    inline juce::String partwisePair()
    {
        return R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <part-list><score-part id="A"><part-name>Violin</part-name></score-part><score-part id="B"><part-name>Cello</part-name></score-part></part-list>
  <part id="A">
    <measure number="1"><attributes><divisions>2</divisions><time><beats>2</beats><beat-type>4</beat-type></time></attributes>
      <note><pitch><step>A</step><octave>4</octave></pitch><duration>2</duration></note><note><pitch><step>B</step><octave>4</octave></pitch><duration>2</duration></note></measure>
    <measure number="2"><note><pitch><step>C</step><alter>1</alter><octave>5</octave></pitch><duration>4</duration></note></measure>
  </part>
  <part id="B">
    <measure number="1"><attributes><divisions>2</divisions><time><beats>2</beats><beat-type>4</beat-type></time><clef><sign>F</sign><line>4</line></clef></attributes>
      <note><pitch><step>A</step><octave>2</octave></pitch><duration>4</duration></note></measure>
    <measure number="2"><note><rest/><duration>1</duration></note><note><pitch><step>E</step><octave>3</octave></pitch><duration>3</duration></note></measure>
  </part>
</score-partwise>
)";
    }

    inline juce::String timewisePair()
    {
        return R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE score-timewise PUBLIC "-//Recordare//DTD MusicXML 4.0 Timewise//EN" "http://www.musicxml.org/dtds/timewise.dtd">
<score-timewise version="4.0">
  <part-list><score-part id="A"><part-name>Violin</part-name></score-part><score-part id="B"><part-name>Cello</part-name></score-part></part-list>
  <measure number="1">
    <part id="A"><attributes><divisions>2</divisions><time><beats>2</beats><beat-type>4</beat-type></time></attributes>
      <note><pitch><step>A</step><octave>4</octave></pitch><duration>2</duration></note><note><pitch><step>B</step><octave>4</octave></pitch><duration>2</duration></note></part>
    <part id="B"><attributes><divisions>2</divisions><time><beats>2</beats><beat-type>4</beat-type></time><clef><sign>F</sign><line>4</line></clef></attributes>
      <note><pitch><step>A</step><octave>2</octave></pitch><duration>4</duration></note></part>
  </measure>
  <measure number="2">
    <part id="A"><note><pitch><step>C</step><alter>1</alter><octave>5</octave></pitch><duration>4</duration></note></part>
    <part id="B"><note><rest/><duration>1</duration></note><note><pitch><step>E</step><octave>3</octave></pitch><duration>3</duration></note></part>
  </measure>
</score-timewise>
)";
    }

    //==============================================================================
    inline void fileTests (const juce::File& dir)
    {
        // a score written by Tonkori reads back unchanged
        {
            const auto score = writtenScore();
            mx::Report wr, rr;
            const auto text = mx::write (score, wr);
            mx::Score back;
            const bool ok = mx::read (text, back, rr);
            auto diff = ok ? sameNotes (score, back) : rr.error;
            if (diff.isEmpty()) diff = sameMaps (score, back);
            bool partsSame = back.parts.size() == score.parts.size();
            for (size_t i = 0; partsSame && i < score.parts.size(); ++i)
                partsSame = back.parts[i].name == score.parts[i].name && back.parts[i].channel == score.parts[i].channel
                            && back.parts[i].program == score.parts[i].program && back.parts[i].drums == score.parts[i].drums;
            const bool keyBack = back.keys.size() == 1 && back.keys[0].fifths == -2 && ! back.keys[0].minor;
            check (ok && diff.isEmpty() && partsSame && keyBack && wr.moved == 0 && back.title == "Round Trip",
                   "MusicXML written and read back: " + juce::String ((int) flat (score).size()) + " notes in 3 parts (a chord, a second voice, ties over barlines, triplets, "
                   "a dotted value, a 64th, drums), every pitch, start, length and velocity the same; 4/4, 3/4 and 6/8, 96 and 120 bpm, two flats"
                   + (diff.isEmpty() ? juce::String() : " (" + diff + ")") + (partsSame ? "" : " (parts differ)") + (keyBack ? "" : " (key lost)")
                   + " [" + wr.summary() + "]");

            // the text says what it is, and what MusicXML readers need: one measure count in every part, notes in voices
            const bool valid = text.contains ("<score-partwise version=\"4.0\">") && text.contains ("<divisions>")
                               && text.contains ("<time-modification>") && text.contains ("<tied type=\"start\"/>")
                               && text.contains ("<unpitched>") && text.contains ("<midi-unpitched>37</midi-unpitched>")
                               && text.contains ("<fifths>-2</fifths>") && text.contains ("<sound tempo=\"120\"/>")
                               && text.contains ("<beats>6</beats>") && text.contains ("<chord/>") && text.contains ("<backup>");
            int measures[3] = { 0, 0, 0 };
            if (auto xml = juce::parseXML (text))
            {
                int i = 0;
                for (auto* p : xml->getChildWithTagNameIterator ("part")) if (i < 3) measures[i++] = p->getNumChildElements();
            }
            check (valid && measures[0] > 0 && measures[0] == measures[1] && measures[1] == measures[2],
                   "The MusicXML holds tuplets, ties, chords, voices (backup), percussion (unpitched, midi-unpitched), the key, tempos and metres, "
                   "and every part has the same " + juce::String (measures[0]) + " measures");
        }

        // compressed (.mxl) and plain files
        {
            const auto score = writtenScore();
            mx::Report wr, rr, wr2, rr2;
            const auto mxl = dir.getChildFile ("round trip.mxl"), plain = dir.getChildFile ("round trip.musicxml");
            mx::Score back, back2;
            const bool w = mx::writeFile (score, mxl, wr), r = w && mx::readFile (mxl, back, rr);
            const bool w2 = mx::writeFile (score, plain, wr2), r2 = w2 && mx::readFile (plain, back2, rr2);
            juce::ZipFile zip (mxl);
            const bool container = zip.getEntry ("META-INF/container.xml") != nullptr && zip.getNumEntries() >= 2;
            const auto d1 = r ? sameNotes (score, back) : rr.error, d2 = r2 ? sameNotes (score, back2) : rr2.error;
            check (w && r && container && d1.isEmpty() && w2 && r2 && d2.isEmpty() && plain.loadFileAsString().startsWith ("<?xml"),
                   "Compressed MusicXML (.mxl, with META-INF/container.xml) and plain MusicXML (.musicxml) both read back note for note"
                   + (d1.isEmpty() ? juce::String() : " (mxl: " + d1 + ")") + (d2.isEmpty() ? juce::String() : " (plain: " + d2 + ")"));
        }

        // notes off the notation grid move onto it, and the report says how many and by how much
        {
            mx::Score s;
            s.tempos = { { 0, 120 } };
            s.metres = { { 0, 4, 4 } };
            mx::Part p; p.name = "Played"; p.channel = 1;
            p.notes = { N (60, 0.01, 0.98), N (62, 1.2, 0.3), N (64, 2.0, 0.001), N (65, 3.0, 1.0) };
            s.parts = { p };
            mx::Report wr, rr;
            mx::Score back;
            const bool ok = mx::read (mx::write (s, wr), back, rr);
            bool onGrid = ok && back.parts.size() == 1 && back.parts[0].notes.size() == 4;
            if (onGrid)
                for (auto& n : back.parts[0].notes)
                {
                    const double a = n.start * 48.0, b = (n.start + n.length) * 48.0;
                    onGrid = onGrid && std::abs (a - std::round (a)) < 1e-6 && std::abs (b - std::round (b)) < 1e-6 && n.length > 0;
                }
            const bool exact = ok && onGrid && std::abs (back.parts[0].notes[3].start - 3.0) < 1e-9 && std::abs (back.parts[0].notes[3].length - 1.0) < 1e-9;
            check (exact && wr.moved == 3 && wr.mostMoved > 0 && wr.mostMoved <= 1.0 / 16 + 1e-9,      // a note too short to write becomes a 64th
                   "Notes off the notation grid (1/64 and 1/32-triplet) move onto it and are counted, and one too short to write becomes a 64th: " + juce::String (wr.moved) + " of 4 moved, by up to "
                   + juce::String (wr.mostMoved * 960.0, 1) + " ticks at 960 per quarter; the note on the grid is untouched");
        }

        // MuseScore: voices, a chord, a tie over the barline, triplets, a grace note, a repeat with first and second endings
        {
            mx::Score s;
            mx::Report r;
            const bool ok = mx::read (museScoreStyle(), s, r);
            mx::Score want;
            mx::Part flute, piano;
            flute.notes = { N (67, 0, 1), N (69, 1, 1.0 / 3), N (71, 1 + 1.0 / 3, 1.0 / 3), N (72, 1 + 2.0 / 3, 1.0 / 3), N (74, 2, 3),
                            N (76, 5, 1), N (79, 5, 1), N (78, 8, 4),
                            N (74, 12, 1), N (76, 13, 1), N (79, 13, 1), N (79, 16, 4, 96) };
            piano.notes = { N (72, 0, 4), N (64, 0, 2), N (67, 2, 2), N (48, 0, 4), N (55, 0, 4), N (72, 6, 2), N (72, 14, 2) };
            want.parts = { flute, piano };
            const auto diff = ok ? sameNotes (want, s, 1e-9) : r.error;
            const bool maps = s.tempos.size() == 2 && std::abs (s.tempos[0].bpm - 100) < 1e-9 && std::abs (s.tempos[1].at - 8) < 1e-9
                              && std::abs (s.tempos[1].bpm - 120) < 1e-9 && s.metres.size() == 1 && s.metres[0].num == 4;
            const bool parts = s.parts.size() == 2 && s.parts[0].name == "Flute" && s.parts[0].program == 73 && s.parts[1].channel == 2;
            check (ok && diff.isEmpty() && maps && parts && r.graceSkipped == 1 && r.repeatsUnfolded == 1 && s.title == "Repeat Test",
                   "MusicXML as MuseScore writes it: the repeat played with its first and second endings (measures 1 2 3 2 4), a tie over the barline, "
                   "a chord, triplets, a second voice and a second staff (backup, forward), a grace note left out, mf and f as velocities 80 and 96, "
                   "100 then 120 bpm" + (diff.isEmpty() ? juce::String() : " (" + diff + ")") + (maps ? "" : " (tempo or metre)") + (parts ? "" : " (parts)")
                   + " [" + r.summary() + "]");
        }

        // Finale: a pickup, divisions changing, a Bb clarinet written a tone up, <forward>, a metronome mark alone
        {
            mx::Score s;
            mx::Report r;
            const bool ok = mx::read (finaleStyle(), s, r);
            mx::Score want;
            mx::Part cl;
            cl.notes = { N (72, 0, 1), N (74, 1, 0.5, 100), N (76, 2, 1) };
            want.parts = { cl };
            const auto diff = ok ? sameNotes (want, s, 1e-9) : r.error;
            const bool maps = s.tempos.size() == 1 && std::abs (s.tempos[0].bpm - 80) < 1e-9 && s.metres.size() == 1 && s.metres[0].num == 3
                              && s.metres[0].den == 4 && s.keys.size() == 1 && s.keys[0].fifths == 0;    // written D major is concert C
            check (ok && diff.isEmpty() && maps && s.parts.size() == 1 && s.parts[0].name == "Clarinet in Bb" && s.parts[0].channel == 3,
                   "MusicXML as Finale writes it: the pickup bar starts at the first beat, divisions change from 1 to 4, the Bb clarinet sounds a tone "
                   "below its written notes (and its D major key is concert C), <forward> leaves a gap, a half note = 40 mark alone sets 80 quarter-note bpm, a note's own dynamics sets its velocity"
                   + (diff.isEmpty() ? juce::String() : " (" + diff + ")") + (maps ? "" : " (tempo, metre or key)"));
        }

        // Dorico: percussion through <unpitched>, <instrument> and <midi-unpitched>
        {
            mx::Score s;
            mx::Report r;
            const bool ok = mx::read (doricoPercussion(), s, r);
            mx::Score want;
            mx::Part kit;
            kit.notes = { N (42, 0, 0.5), N (35, 0, 0.5), N (42, 0.5, 0.5), N (38, 1, 1), N (64, 1, 1) };
            want.parts = { kit };
            const auto diff = ok ? sameNotes (want, s, 1e-9) : r.error;
            check (ok && diff.isEmpty() && s.parts.size() == 1 && s.parts[0].drums && s.parts[0].channel == 10
                   && s.tempos.size() == 1 && std::abs (s.tempos[0].bpm - 132) < 1e-9,
                   "MusicXML percussion as Dorico writes it: each note's instrument gives its drum (midi-unpitched less one), a note with no instrument "
                   "plays its displayed pitch, the part is a drum part on channel 10, a lone <sound tempo> sets 132 bpm"
                   + (diff.isEmpty() ? juce::String() : " (" + diff + ")"));
        }

        // timewise reads as its partwise twin
        {
            mx::Score a, b;
            mx::Report ra, rb;
            const bool ok = mx::read (partwisePair(), a, ra) && mx::read (timewisePair(), b, rb);
            const auto diff = ok ? sameNotes (a, b) : ra.error + rb.error;
            check (ok && diff.isEmpty() && b.parts.size() == 2 && b.parts[1].name == "Cello" && flat (b).size() == 5,
                   "A timewise MusicXML file reads as its partwise twin" + (diff.isEmpty() ? juce::String() : " (" + diff + ")"));
        }

        // what is not MusicXML is refused, with a message
        {
            mx::Score s;
            mx::Report r1, r2, r3, r4;
            const auto junk = dir.getChildFile ("junk.mxl");
            junk.replaceWithText ("PK this is not a zip");
            const bool a = mx::read ("<html><body>Not a score</body></html>", s, r1);
            const bool b = mx::read ("\x01\x02 binary", s, r2);
            const bool c = mx::read ("<score-partwise version=\"4.0\"><part-list/></score-partwise>", s, r3);
            const bool d = mx::readFile (junk, s, r4);
            check (! a && ! b && ! c && ! d && r1.error.isNotEmpty() && r2.error.isNotEmpty() && r3.error.isNotEmpty() && r4.error.isNotEmpty(),
                   "What is not a MusicXML score is refused with a message: an HTML page ('" + r1.error + "'), bytes ('" + r2.error + "'), a score with no parts ('"
                   + r3.error + "'), a damaged .mxl ('" + r4.error + "')");
        }
    }

    //==============================================================================
    inline te::MidiClip* midiClip (te::Edit& edit, te::AudioTrack& t, double fromBeat, double toBeat, double offsetBeats = 0)
    {
        auto& ts = edit.tempoSequence;
        const auto s = ts.toTime (te::BeatPosition::fromBeats (fromBeat)), e = ts.toTime (te::BeatPosition::fromBeats (toBeat));
        auto c = t.insertMIDIClip ("clip", { s, e }, nullptr);
        if (c == nullptr) return nullptr;
        if (offsetBeats != 0)     // the content starts offsetBeats before the clip
            c->setPosition ({ { s, e }, s - ts.toTime (te::BeatPosition::fromBeats (fromBeat - offsetBeats)) });
        return c.get();
    }

    struct EditNote { juce::String track; int pitch, velocity; double beat, length; };

    /** The notes heard in the edit, in session beats, by track name. */
    inline std::vector<EditNote> heard (te::Edit& edit)
    {
        std::vector<EditNote> v;
        auto& ts = edit.tempoSequence;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    const auto range = mc->getEditTimeRange();
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        if (n->isMute()) continue;
                        auto s = n->getEditStartTime (*mc), e = n->getEditEndTime (*mc);
                        if (e <= range.getStart() || s >= range.getEnd()) continue;
                        s = juce::jmax (s, range.getStart()); e = juce::jmin (e, range.getEnd());
                        const double sb = ts.toBeats (s).inBeats(), eb = ts.toBeats (e).inBeats();
                        v.push_back ({ t->getName(), n->getNoteNumber(), n->getVelocity(), sb, eb - sb });
                    }
                }
        std::sort (v.begin(), v.end(), [] (const EditNote& a, const EditNote& b)
        {
            if (a.track != b.track) return a.track < b.track;
            if (std::abs (a.beat - b.beat) > 1e-6) return a.beat < b.beat;
            return a.pitch < b.pitch;
        });
        return v;
    }

    inline juce::String sameHeard (const std::vector<EditNote>& a, const std::vector<EditNote>& b, double shiftBeats = 0)
    {
        if (a.size() != b.size()) return juce::String ((int) a.size()) + " notes against " + juce::String ((int) b.size());
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].track != b[i].track || a[i].pitch != b[i].pitch || a[i].velocity != b[i].velocity
                || std::abs (a[i].beat + shiftBeats - b[i].beat) > 1e-6 || std::abs (a[i].length - b[i].length) > 1e-6)
                return "note " + juce::String ((int) i) + " (" + a[i].track + " " + juce::String (a[i].pitch) + " at beat " + juce::String (a[i].beat, 4)
                       + " len " + juce::String (a[i].length, 4) + ") came back as " + b[i].track + " " + juce::String (b[i].pitch) + " at beat "
                       + juce::String (b[i].beat, 4) + " len " + juce::String (b[i].length, 4) + " vel " + juce::String (b[i].velocity);
        return {};
    }

    inline void sessionTests (te::Engine& engine, const juce::File& dir)
    {
        // a session: 4/4 for two bars at 90 bpm, then 6/8, 140 bpm from beat 20 (an eighth-note beat)
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("musicxml source.tracktionedit"));
        auto& ts = edit->tempoSequence;
        ts.getTempo (0)->setBpm (90);
        ts.getTempo (0)->setCurve (1.0f);
        if (auto sig = ts.insertTimeSig (te::BeatPosition::fromBeats (8))) { sig->numerator = 6; sig->denominator = 8; }
        ts.insertTempo (te::BeatPosition::fromBeats (20), 140.0, 1.0f);
        edit->ensureNumberOfAudioTracks (2);
        auto tracks = te::getAudioTracks (*edit);
        tracks[0]->setName ("Keys");
        tracks[1]->setName ("Kit");
        auto* um = &edit->getUndoManager();
        if (auto* a = midiClip (*edit, *tracks[0], 0, 8))
        {
            auto& q = a->getSequence();
            q.addNote (60, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 70, 0, um);
            q.addNote (64, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 71, 0, um);
            q.addNote (67, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (3), 72, 0, um);      // over the barline
            q.addNote (72, te::BeatPosition::fromBeats (6), te::BeatDuration::fromBeats (4), 73, 0, um);        // past the clip's end: cut at beat 8
            auto* muted = q.addNote (74, te::BeatPosition::fromBeats (5), te::BeatDuration::fromBeats (1), 74, 0, um);
            if (muted != nullptr) muted->setMute (true, um);
        }
        if (auto* b = midiClip (*edit, *tracks[0], 8, 20, 2))     // its content starts 2 beats before the clip
        {
            auto& q = b->getSequence();
            q.addNote (62, te::BeatPosition::fromBeats (1), te::BeatDuration::fromBeats (1), 80, 0, um);        // before the clip: not heard
            q.addNote (65, te::BeatPosition::fromBeats (2), te::BeatDuration::fromBeats (3), 81, 0, um);        // beat 8 in 6/8
            q.addNote (69, te::BeatPosition::fromBeats (5 + 1.0 / 3), te::BeatDuration::fromBeats (2.0 / 3), 82, 0, um);
            q.addNote (71, te::BeatPosition::fromBeats (12), te::BeatDuration::fromBeats (6), 83, 0, um);       // after the tempo change
        }
        if (auto* k = midiClip (*edit, *tracks[1], 0, 8))
        {
            k->setMidiChannel (te::MidiChannel (10));
            for (int i = 0; i < 8; ++i) k->getSequence().addNote (i % 2 ? 38 : 36, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (0.5), 100, 0, um);
        }
        const auto before = heard (*edit);

        // out: the notes in quarters, through the metres; the 6/8 section's eighth-note beats are half quarters
        mx::Report sr;
        juce::Array<te::AudioTrack*> both { tracks[0], tracks[1] };
        const auto score = mx::snapshot (*edit, both, sr);
        bool quarters = score.parts.size() == 2 && score.parts[1].drums && score.parts[1].channel == 10 && score.parts[0].name == "Keys";
        double at69 = -1;
        if (quarters) for (auto& n : score.parts[0].notes) if (n.pitch == 69) at69 = n.start;
        quarters = quarters && std::abs (at69 - (8 + (8 + 3 + 1.0 / 3 - 8) * 0.5)) < 1e-9
                   && score.metres.size() == 2 && score.metres[1].den == 8 && std::abs (score.metres[1].at - 8) < 1e-9
                   && score.tempos.size() == 2 && std::abs (score.tempos[1].at - 14) < 1e-9 && std::abs (score.tempos[1].bpm - 140) < 1e-9;
        check (quarters && before.size() == 15,
               "A session's MIDI clips as a score: 2 parts (the kit on channel 10 as drums), notes counted in quarter notes through the metres "
               "(a 6/8 eighth-note beat is half a quarter), what the clips hide or mute left out, 90 and 140 bpm, 4/4 and 6/8 (" + juce::String ((int) before.size()) + " notes heard)");

        // through a file, into a new empty session: the same notes at the same beats, and the session takes the tempo map and metres
        const auto file = dir.getChildFile ("session.musicxml");
        mx::Report wr, rr, pr;
        mx::Score back;
        const bool io = mx::writeFile (score, file, wr) && mx::readFile (file, back, rr);
        auto fresh = aaftest::freshEdit (engine, dir.getChildFile ("musicxml back.tracktionedit"));
        fresh->getUndoManager().beginNewTransaction ("Import MusicXML");
        const int made = io ? mx::place (*fresh, back, te::TimePosition(), true, {}, pr) : 0;
        const auto after = heard (*fresh);
        const auto diff = sameHeard (before, after);
        auto& fts = fresh->tempoSequence;
        const bool maps = fts.getNumTimeSigs() == 2 && fts.getTimeSig (1)->denominator.get() == 8
                          && std::abs (fts.getTimeSig (1)->startBeatNumber.get().inBeats() - 8) < 1e-9
                          && fts.getNumTempos() == 2 && std::abs (fts.getTempo (1)->getStartBeat().inBeats() - 20) < 1e-6
                          && std::abs (fts.getTempo (1)->getBpm() - 140) < 1e-9 && std::abs (fts.getTempo (0)->getBpm() - 90) < 1e-9;
        const bool sameTime = maps && std::abs (fts.toTime (te::BeatPosition::fromBeats (30)).inSeconds() - ts.toTime (te::BeatPosition::fromBeats (30)).inSeconds()) < 1e-9;
        check (io && made == 2 && diff.isEmpty() && sameTime && wr.moved == 0,
               "Session to MusicXML to an empty session: 2 tracks, every note at the same beat with the same length and velocity, and the new session "
               "takes 4/4 then 6/8 at beat 8 and 90 then 140 bpm at beat 20, so beat 30 falls at the same second"
               + (diff.isEmpty() ? juce::String() : " (" + diff + ")") + (maps ? "" : " (tempo map or metres not taken)") + " [" + pr.summary() + "]");

        // into a session with music in it: its own tempo stays, the notes land from the insertion point, and one undo takes it all away
        {
            auto busy = aaftest::freshEdit (engine, dir.getChildFile ("musicxml busy.tracktionedit"));
            busy->tempoSequence.getTempo (0)->setBpm (100);
            busy->ensureNumberOfAudioTracks (1);
            midiClip (*busy, *te::getAudioTracks (*busy)[0], 0, 4)->getSequence().addNote (50, te::BeatPosition(), te::BeatDuration::fromBeats (1), 90, 0, nullptr);
            const int tracksBefore = te::getAudioTracks (*busy).size();
            busy->getUndoManager().beginNewTransaction ("Import MusicXML");
            mx::Report r;
            const auto at = busy->tempoSequence.toTime (te::BeatPosition::fromBeats (4));
            const int n = mx::place (*busy, back, at, false, {}, r);
            const bool kept = std::abs (busy->tempoSequence.getTempo (0)->getBpm() - 100) < 1e-9 && busy->tempoSequence.getNumTempos() == 1
                              && busy->tempoSequence.getNumTimeSigs() == 1;
            double first = -1;
            for (auto& h : heard (*busy)) if (h.track == "Keys" && (first < 0 || h.beat < first)) first = h.beat;
            const bool landed = std::abs (first - 4) < 1e-9;
            busy->getUndoManager().undo();
            const bool undone = te::getAudioTracks (*busy).size() == tracksBefore;
            check (n == 2 && kept && landed && undone,
                   "MusicXML into a session with music: its 100 bpm and metre stay, the score starts at the insertion point (beat 4), and one undo removes it");
        }
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("musicxml");
        d.deleteRecursively();
        d.createDirectory();
        fileTests (d);
        sessionTests (engine, d);
    }
}

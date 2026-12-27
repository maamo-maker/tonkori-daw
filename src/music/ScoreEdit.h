#pragma once
// Build 61, music tools (lane C): score editing. Edits the MIDI clip the MIDI editor holds, in notation's terms:
// - a staff step: the note moves to the next line or space, spelled in the key (E to F in C, A to B-flat in two
//   flats), seven steps an octave;
// - a note value: whole to 32nd, dotted or not, as a length through the metre (a dotted quarter is three eighth-note
//   beats in 6/8);
// - note entry at the step cursor: the letters A to G put in that note, in the octave nearest the last note, at the
//   current value, and move the cursor on; R is a rest; 2 to 7 choose the value (32nd to whole, as MuseScore numbers
//   them) and '.' the dot; Alt-Up and Alt-Down move the selected notes a staff step.
// The editor's own keys (Delete, Up and Down, Shift for an octave) work in the score as everywhere.

#include <JuceHeader.h>
#include <map>
#include "../midi/MidiEditorCore.h"
#include "../midi/Score.h"

namespace tonkori::scoreedit
{
    using EditorState = tonkori::midiedit::EditorState;
    namespace sc = tonkori::score;

    inline int keyOf (EditorState& st) { return sc::keySignature (st.scale.root, st.scale.type); }

    /** A pitch moved `steps` lines and spaces, spelled in the key. */
    inline int steppedPitch (int pitch, int steps, int keySharps)
    {
        static const int semis[] = { 0, 2, 4, 5, 7, 9, 11 };
        const auto sp = sc::spell (pitch, keySharps);
        const int octave = (pitch - sp.second) / 12 - 1;
        const int dia = (octave + 1) * 7 + sp.first + steps;
        const int letter = ((dia % 7) + 7) % 7, oct = (dia - letter) / 7 - 1;
        return juce::jlimit (0, 127, (oct + 1) * 12 + semis[letter] + sc::keyAlteration (letter, keySharps));
    }

    inline std::vector<te::MidiNote*> notesAt (EditorState& st, const std::vector<int>& idx)
    {
        std::vector<te::MidiNote*> v;
        const auto& ns = st.seq().getNotes();
        for (int i : idx) if (i >= 0 && i < ns.size()) v.push_back (ns[i]);
        return v;
    }

    inline bool stepPitch (EditorState& st, const std::vector<int>& notes, int steps, int keySharps)
    {
        bool any = false;
        for (auto* n : notesAt (st, notes)) { n->setNoteNumber (steppedPitch (n->getNoteNumber(), steps, keySharps), st.um()); any = true; }
        return any;
    }

    /** A value's length in session beats where it starts (the metre's denominator counts the beat). */
    inline double valueBeats (EditorState& st, double editBeat, sc::Value v, bool dotted)
    {
        const auto& sig = st.edit.tempoSequence.getTimeSigAt (st.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (editBeat)));
        return sc::quarters (v) * (dotted ? 1.5 : 1.0) * sig.denominator.get() / 4.0;
    }

    inline bool setValue (EditorState& st, const std::vector<int>& notes, sc::Value v, bool dotted)
    {
        bool any = false;
        for (auto* n : notesAt (st, notes))
        {
            n->setStartAndLength (n->getStartBeat(), te::BeatDuration::fromBeats (valueBeats (st, st.editBeatOf (n->getStartBeat().inBeats()), v, dotted)), st.um());
            any = true;
        }
        return any;
    }

    // what the next entered note is: its value, and the last pitch (for the octave)
    struct Entry { sc::Value value = sc::Value::quarter; bool dotted = false; int lastPitch = -1; };
    inline Entry& entry (EditorState& st)
    {
        static std::map<const EditorState*, Entry> all;
        return all[&st];
    }

    inline void setEntryValue (EditorState& st, sc::Value v, bool dotted) { entry (st).value = v; entry (st).dotted = dotted; }
    inline double entryValueBeats (EditorState& st) { return valueBeats (st, st.stepCursor, entry (st).value, entry (st).dotted); }

    /** The pitch a letter enters: the one nearest the last note entered (or the last note before the cursor). */
    inline int pitchForLetter (EditorState& st, int letter)
    {
        static const int semis[] = { 0, 2, 4, 5, 7, 9, 11 };
        int ref = entry (st).lastPitch;
        if (ref < 0)
        {
            double best = -1e9;
            for (auto* n : st.seq().getNotes())
            {
                const double s = st.editBeatOf (n->getStartBeat().inBeats());
                if (s < st.stepCursor - 1e-9 && s > best) { best = s; ref = n->getNoteNumber(); }
            }
            if (ref < 0) ref = 71;                       // B4: the middle of the treble staff
        }
        const int pc = (semis[letter] + sc::keyAlteration (letter, keyOf (st)) + 12) % 12;
        int p = ref - ((ref - pc) % 12 + 12) % 12;      // at or below the reference
        if (ref - p > 6) p += 12;
        return juce::jlimit (0, 127, p);
    }

    inline void enterNote (EditorState& st, int pitch)
    {
        const double len = entryValueBeats (st);
        st.seq().addNote (pitch, te::BeatPosition::fromBeats (st.contentBeatOf (st.stepCursor)), te::BeatDuration::fromBeats (len), 100, 0, st.um());
        entry (st).lastPitch = pitch;
        st.stepCursor += len;
    }

    /** The score view's keys. True when the key was one of them. */
    inline bool handleKey (EditorState& st, const juce::KeyPress& k)
    {
        const auto mods = k.getModifiers();
        const int code = k.getKeyCode();
        if (mods.isAltDown() && (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey))
        {
            std::vector<int> idx;
            const auto& ns = st.seq().getNotes();
            for (int i = 0; i < ns.size(); ++i) if (st.selected.count (ns[i])) idx.push_back (i);
            return stepPitch (st, idx, code == juce::KeyPress::upKey ? 1 : -1, keyOf (st)) || true;
        }
        if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return false;
        auto ch = k.getTextCharacter();
        if (ch == 0) ch = (juce::juce_wchar) k.getKeyCode();                 // a key made from its code alone
        const auto c = juce::CharacterFunctions::toLowerCase (ch);
        if (c >= 'a' && c <= 'g')
        {
            static const int letterOf[] = { 5, 6, 0, 1, 2, 3, 4 };          // a..g -> A=5 .. G=4 (C = 0)
            enterNote (st, pitchForLetter (st, letterOf[c - 'a']));
            return true;
        }
        if (c == 'r') { st.stepCursor += entryValueBeats (st); return true; }
        if (c >= '2' && c <= '7')
        {
            static const sc::Value byKey[] = { sc::Value::thirtySecond, sc::Value::sixteenth, sc::Value::eighth, sc::Value::quarter, sc::Value::half, sc::Value::whole };
            entry (st).value = byKey[c - '2'];
            std::vector<int> idx;
            const auto& ns = st.seq().getNotes();
            for (int i = 0; i < ns.size(); ++i) if (st.selected.count (ns[i])) idx.push_back (i);
            setValue (st, idx, entry (st).value, entry (st).dotted);
            return true;
        }
        if (c == '.')
        {
            entry (st).dotted = ! entry (st).dotted;
            std::vector<int> idx;
            const auto& ns = st.seq().getNotes();
            for (int i = 0; i < ns.size(); ++i) if (st.selected.count (ns[i])) idx.push_back (i);
            setValue (st, idx, entry (st).value, entry (st).dotted);
            return true;
        }
        return false;
    }
}

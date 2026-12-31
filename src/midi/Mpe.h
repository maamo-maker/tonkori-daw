#pragma once

#include <JuceHeader.h>
#include <array>
#include <set>

namespace te = tracktion;

/*  MPE (MIDI Polyphonic Expression), Build 52. An MPE controller plays each note on a channel of its own (2 to 16, the
    lower zone), so a note's pitch bend, pressure and slide (CC 74) belong to that note alone.

    - Live: the channels pass through untouched to the track's plug-ins.
    - Recording: an input set to MPE records each note's bend, pressure and slide into the note itself (the engine's note
      expression), and the clip plays back as MPE.
    - Playback: an MPE clip spreads its notes over channels 2 to 16 again, after the MPE Configuration Message, so a
      synth in MPE mode reads each note's bend over the MPE default of 48 semitones, the range the notes were stored in.
    - Files: a MIDI file track an MPE controller played imports as one MPE clip; export writes the configuration first.
    The editor keeps each note's expression when notes are copied, pasted, duplicated, split or consolidated, and draws
    its pitch bend as a line through the note. Each note's lines are drawn in lanes of their own (NoteExpression.h). */

namespace tonkori::mpe
{
    constexpr int memberChannels = 15;          // the lower zone: master channel 1, notes on 2 to 16
    constexpr int noteBendRange = 48;           // semitones; the MPE default, and what the engine plays notes at

    /** MPE controllers, by the names they give their MIDI ports. An input left on Auto is MPE when its name has one. */
    inline const juce::StringArray& knownControllers()
    {
        static const juce::StringArray names { "Seaboard", "LUMI", "LinnStrument", "Osmose", "Continuum", "ContinuuMini", "EaganMatrix",
                                               "Sensel Morph", "Joue", juce::String::fromUTF8 ("Jou\xc3\xa9"), "ERAE", "Striso", "Eigenharp", "Roli Blocks", "Lightpad" };
        return names;
    }

    inline bool isKnownController (const juce::String& portName)
    {
        for (auto& n : knownControllers())
            if (portName.containsIgnoreCase (n)) return true;
        return false;
    }

    /** Settings > MIDI: per input, Auto (by name), On or Off. */
    enum class InputMode { automatic = 0, on = 1, off = 2 };
    inline bool resolves (InputMode m, const juce::String& portName)
    {
        return m == InputMode::on || (m == InputMode::automatic && isKnownController (portName));
    }

    /** An input set to MPE keeps each note's channel and records its expression into the note. */
    inline bool applyToInput (te::MidiInputDevice& in, bool mpe)
    {
        if (in.recordToNoteAutomation == mpe && (! mpe || in.getChannelToUse().getChannelNumber() == 0)) return false;
        in.recordToNoteAutomation = mpe;
        if (mpe) in.setChannelToUse (0);            // a fixed channel would fold every note onto one
        in.saveProps();
        return true;
    }

    //==============================================================================
    /** The MPE Configuration Message for the lower zone with 15 note channels, the note channels' bend range (48) and the
        master channel's (2), as messages at time 0. */
    inline juce::Array<juce::MidiMessage> configuration()
    {
        juce::Array<juce::MidiMessage> out;
        for (const auto meta : juce::MPEMessages::setLowerZone (memberChannels, noteBendRange, 2))
            out.add (meta.getMessage().withTimeStamp (0.0));
        return out;
    }

    /** True if the sequence holds an MPE Configuration Message (RPN 6 on channel 1 or 16). */
    inline bool hasConfiguration (const juce::MidiMessageSequence& s)
    {
        std::array<int, 17> msb, lsb;
        msb.fill (-1); lsb.fill (-1);
        for (auto* e : s)
        {
            const auto& m = e->message;
            if (! m.isController()) continue;
            const int ch = m.getChannel(), cc = m.getControllerNumber(), v = m.getControllerValue();
            if (cc == 101) msb[(size_t) ch] = v;
            else if (cc == 100) lsb[(size_t) ch] = v;
            else if (cc == 6 && msb[(size_t) ch] == 0 && lsb[(size_t) ch] == 6 && (ch == 1 || ch == 16) && v > 0) return true;
        }
        return false;
    }

    /** True if a MIDI file track was played by an MPE controller: it says so (the configuration message), or its notes
        move from channel to channel among 2 to 16, at most one sounding on a channel at a time, with pitch bend, pressure or
        slide on the notes' channels and no program changes on more than one channel. A General MIDI file (chords on a
        channel, a program per part) is not. */
    inline bool looksLikeMpe (const juce::MidiMessageSequence& s)
    {
        if (hasConfiguration (s)) return true;
        std::set<int> noteChannels, expressionChannels, programChannels;
        std::array<int, 17> sounding {};
        int notes = 0, overlaps = 0;
        for (auto* e : s)
        {
            const auto& m = e->message;
            const int ch = m.getChannel();
            if (ch < 1) continue;
            if (m.isNoteOn())
            {
                noteChannels.insert (ch);
                if (sounding[(size_t) ch] > 0) ++overlaps;
                ++sounding[(size_t) ch];
                ++notes;
            }
            else if (m.isNoteOff()) sounding[(size_t) ch] = std::max (0, sounding[(size_t) ch] - 1);
            else if (m.isPitchWheel() || m.isChannelPressure() || (m.isController() && m.getControllerNumber() == 74)) expressionChannels.insert (ch);
            else if (m.isProgramChange()) programChannels.insert (ch);
        }
        if (noteChannels.size() < 2 || noteChannels.count (1) > 0 || programChannels.size() > 1) return false;
        if (overlaps * 20 > notes) return false;
        int expressive = 0;
        for (auto ch : noteChannels) if (expressionChannels.count (ch) > 0) ++expressive;
        return expressive >= 2;
    }

    //==============================================================================
    /** True if the note carries per-note expression (its own bend, pressure or slide). */
    inline bool hasExpression (const te::MidiNote& n)
    {
        const auto& v = n.state;
        if (v.hasProperty (te::IDs::bend) || v.hasProperty (te::IDs::pres) || v.hasProperty (te::IDs::timb)) return true;
        for (const auto& c : v)
            if (c.hasType (te::IDs::PITCHBEND) || c.hasType (te::IDs::PRESSURE) || c.hasType (te::IDs::TIMBRE)) return true;
        return false;
    }

    inline bool hasExpression (const te::MidiList& l)
    {
        for (auto* n : l.getNotes()) if (hasExpression (*n)) return true;
        return false;
    }

    /** A clip that plays as MPE: in MPE mode, or holding notes with expression. */
    inline bool isMpe (te::MidiClip& c) { return c.getMPEMode() || hasExpression (c.getSequence()); }

    /** The tracks with an MPE clip: the ones whose instruments are sent the configuration when the transport starts. */
    inline juce::Array<te::AudioTrack*> tracksPlayingMpe (te::Edit& edit)
    {
        juce::Array<te::AudioTrack*> out;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && mc->getMPEMode()) { out.add (t); break; }
        return out;
    }

    /** A copy of the note (its expression with it) at another start, in the same list. */
    inline te::MidiNote* copyNote (te::MidiList& seq, const te::MidiNote& from, te::BeatPosition start, juce::UndoManager* um)
    {
        auto* made = seq.addNote (from, um);
        if (made != nullptr) made->setStartAndLength (start, from.getLengthBeats(), um);
        return made;
    }

    /** The value of the note's expression of one kind at a beat into the note (the last point at or before it). */
    inline std::optional<float> valueAt (const te::MidiNote& n, const juce::Identifier& kind, double beatIntoNote)
    {
        std::optional<float> v;
        double best = -1.0;
        for (const auto& c : n.state)
            if (c.hasType (kind))
            {
                const double b = c[te::IDs::b];
                if (b <= beatIntoNote + 1e-9 && b >= best) { best = b; v = (float) c[te::IDs::v]; }
            }
        return v;
    }

    /** Splitting a note at `beatIntoNote`: the first part keeps the expression before the split; the second starts at the
        values the note had there and carries the rest, moved to its own start. `second` is a copy of the whole note. */
    inline void splitExpression (te::MidiNote& first, te::MidiNote& second, double beatIntoNote, juce::UndoManager* um)
    {
        auto v1 = first.state, v2 = second.state;
        for (auto kind : { te::IDs::PITCHBEND, te::IDs::PRESSURE, te::IDs::TIMBRE })
        {
            const auto at = valueAt (first, kind, beatIntoNote);
            for (int i = v1.getNumChildren(); --i >= 0;)
                if (v1.getChild (i).hasType (kind) && (double) v1.getChild (i)[te::IDs::b] > beatIntoNote + 1e-9) v1.removeChild (i, um);
            for (int i = v2.getNumChildren(); --i >= 0;)
            {
                auto c = v2.getChild (i);
                if (! c.hasType (kind)) continue;
                const double b = c[te::IDs::b];
                if (b <= beatIntoNote + 1e-9) v2.removeChild (i, um);
                else c.setProperty (te::IDs::b, b - beatIntoNote, um);
            }
            if (at.has_value())
            {
                juce::ValueTree p (kind);
                p.setProperty (te::IDs::b, 0.0, nullptr);
                p.setProperty (te::IDs::v, *at, nullptr);
                v2.addChild (p, 0, um);
            }
        }
        // the second part's starting values are what the first had at the split
        if (auto b = valueAt (first, te::IDs::PITCHBEND, beatIntoNote)) v2.setProperty (te::IDs::bend, *b, um);
        if (auto p = valueAt (first, te::IDs::PRESSURE, beatIntoNote))  v2.setProperty (te::IDs::pres, *p, um);
        if (auto t = valueAt (first, te::IDs::TIMBRE, beatIntoNote))    v2.setProperty (te::IDs::timb, *t, um);
    }

    /** The note's pitch-bend points (beats into the note, semitones), for drawing. */
    inline std::vector<std::pair<double, float>> bendPoints (const te::MidiNote& n)
    {
        std::vector<std::pair<double, float>> out;
        for (const auto& c : n.state)
            if (c.hasType (te::IDs::PITCHBEND)) out.push_back ({ (double) c[te::IDs::b], (float) c[te::IDs::v] });
        std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        return out;
    }

    //==============================================================================
    /** A MIDI file track as a list: an MPE track as one list whose notes carry their expression (`isMpe` set); any other
        track gives a list per channel, as the engine reads them. Timestamps in the sequence are beats. */
    struct TrackLists
    {
        juce::OwnedArray<te::MidiList> lists;
        juce::Array<bool> mpe;
    };

    inline void readTrack (juce::MidiMessageSequence track, const juce::String& fileName, TrackLists& out, te::BeatDuration& songLength)
    {
        track.sort();
        track.updateMatchedPairs();
        if (looksLikeMpe (track))
        {
            auto l = std::make_unique<te::MidiList>();
            l->setImportedFileName (fileName);
            l->importFromEditTimeSequenceWithNoteExpression (track, nullptr, te::TimePosition(), nullptr);
            songLength = std::max (songLength, te::BeatDuration::fromBeats (track.getEndTime()));
            if (! l->isEmpty()) { out.lists.add (l.release()); out.mpe.add (true); }
            return;
        }
        for (int channel = 0; channel <= 16; ++channel)
        {
            juce::MidiMessageSequence part;
            if (channel == 0) track.extractSysExMessages (part);
            else track.extractMidiChannelMessages (channel, part, true);
            if (part.getNumEvents() == 0) continue;
            part.sort();
            part.updateMatchedPairs();
            songLength = std::max (songLength, te::BeatDuration::fromBeats (part.getEndTime()));
            auto l = std::make_unique<te::MidiList>();
            l->setMidiChannel (te::MidiChannel ((uint8_t) std::max (1, channel)));
            l->setImportedFileName (fileName);
            l->importMidiSequence (part, nullptr, te::TimePosition(), nullptr);
            if (! l->isEmpty()) { out.lists.add (l.release()); out.mpe.add (false); }
        }
    }

    /** True if any track of the file was played by an MPE controller. */
    inline bool fileHasMpe (const juce::MidiFile& f)
    {
        for (int t = 0; t < f.getNumTracks(); ++t)
            if (looksLikeMpe (*f.getTrack (t))) return true;
        return false;
    }

    /** Reads every track of a MIDI file (timestamps converted to beats). False if the file cannot be read. */
    inline bool readFile (const juce::File& file, TrackLists& out, te::BeatDuration& songLength)
    {
        juce::MidiFile mf;
        {
            juce::FileInputStream in (file);
            if (! in.openedOk() || ! mf.readFrom (in)) return false;
        }
        const auto format = mf.getTimeFormat();
        const double tickLen = 1.0 / (format > 0 ? format & 0x7fff : ((format & 0x7fff) >> 8) * (format & 0xff));
        for (int t = 0; t < mf.getNumTracks(); ++t)
        {
            juce::MidiMessageSequence track (*mf.getTrack (t));
            for (auto* e : track) e->message.setTimeStamp (e->message.getTimeStamp() * tickLen);
            readTrack (track, file.getFileName(), out, songLength);
        }
        return true;
    }

    /** After a MIDI export: puts the configuration message first in the file's note track, so a synth or another DAW
        reads the notes' channels as MPE. */
    inline bool addConfigurationToFile (const juce::File& file)
    {
        juce::MidiFile mf;
        {
            juce::FileInputStream in (file);
            if (! in.openedOk() || ! mf.readFrom (in)) return false;
        }
        juce::MidiFile out;
        out.setTicksPerQuarterNote (mf.getTimeFormat());
        for (int t = 0; t < mf.getNumTracks(); ++t)
        {
            const auto& s = *mf.getTrack (t);
            bool notes = false;
            for (auto* e : s) notes = notes || e->message.isNoteOn();
            juce::MidiMessageSequence withConfig;
            if (notes && ! hasConfiguration (s))
                for (auto& m : configuration()) withConfig.addEvent (m);     // first: before any note at time 0
            withConfig.addSequence (s, 0.0);
            withConfig.updateMatchedPairs();
            out.addTrack (withConfig);
        }
        juce::TemporaryFile tmp (file);
        {
            juce::FileOutputStream os (tmp.getFile());
            if (! os.openedOk() || ! out.writeTo (os)) return false;
        }
        return tmp.overwriteTargetFileWithTemporary();
    }
}

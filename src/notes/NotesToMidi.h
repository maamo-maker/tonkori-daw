#pragma once

#include "notes/NoteRender.h"
#include "midi/ConvertToMidi.h"

/*  The notes of a recording as a MIDI clip: as they are now, with every edit, on a track under the clip's, with an instrument that plays them
    at once. How loud each is comes from how loud it is sung; its pitch is the nearest key, or, with its bends, the line it is sung along
    (per-note pitch bend, MPE). */
namespace tonkori::notes
{
    /** Puts them there, inside the caller's step of Undo. `map`: from the notes' time to the session's. Null when there is nothing to put. */
    inline te::MidiClip* toMidi (te::AudioClipBase& clip, const Analysis& a, const std::vector<Note>& notes, const std::vector<std::pair<double, double>>& at, const spectral::TimeMap& map, bool bends, const juce::String& name)
    {
        double loudest = -200;
        for (size_t i = 0; i < notes.size(); ++i) if (! notes[i].mute) loudest = juce::jmax (loudest, loudnessOf (a, notes[i]) + notes[i].gainDb);
        const auto span = clip.getPosition().time;
        struct Out { double from, to; int key, velocity; size_t note; };
        std::vector<Out> all;
        for (size_t i = 0; i < notes.size() && i < at.size(); ++i)
        {
            const auto& n = notes[i];
            if (n.mute) continue;
            double s = map.toSession (at[i].first), e = map.toSession (at[i].second);
            if (s > e) std::swap (s, e);                                 // (turned round, its end is heard first)
            // what the clip does not play is not put
            s = juce::jmax (s, span.getStart().inSeconds()); e = juce::jmin (e, span.getEnd().inSeconds());
            if (e - s < 0.01) continue;
            const double under = loudest - loudnessOf (a, n) - n.gainDb;
            all.push_back ({ s, e, juce::jlimit (0, 127, (int) std::lround (n.editedCentre())), juce::jlimit (12, 120, (int) std::lround (112.0 - under * 82.0 / 36.0)), i });
        }
        if (all.empty()) return nullptr;
        std::sort (all.begin(), all.end(), [] (const Out& x, const Out& y) { return x.from < y.from; });
        const bool chords = std::any_of (notes.begin(), notes.end(), [] (const Note& n) { return n.voice > 0; });
        auto* m = a2m::apply (clip, chords ? a2m::Kind::harmony : a2m::Kind::melody, {}, {}, nullptr, name);
        if (m == nullptr) return nullptr;
        m->setName (name);
        auto& um = clip.edit.getUndoManager();
        const auto& tempo = clip.edit.tempoSequence;
        const double zero = tempo.toBeats (span.getStart()).inBeats();
        const auto beats = [&] (double t) { return tempo.toBeats (te::TimePosition::fromSeconds (t)).inBeats() - zero; };
        auto& seq = m->getSequence();
        for (auto& o : all)
        {
            const double b0 = beats (o.from), b1 = beats (o.to);
            auto* made = seq.addNote (o.key, te::BeatPosition::fromBeats (b0), te::BeatDuration::fromBeats (juce::jmax (0.01, b1 - b0)), o.velocity, 0, &um);
            if (made == nullptr || ! bends) continue;
            std::vector<std::pair<double, double>> line;
            for (auto& [t, p] : lineOf (a, notes[o.note], at[o.note])) if (const double s = map.toSession (t); s >= o.from - 1.0e-6 && s <= o.to + 1.0e-6) line.push_back ({ beats (s) - b0, p - o.key });
            std::sort (line.begin(), line.end());
            bool first = true;
            for (auto& [b, v] : simplified (line, 0.02))
            {
                if (first) made->state.setProperty (te::IDs::bend, v, &um);
                juce::ValueTree p (te::IDs::PITCHBEND);
                p.setProperty (te::IDs::b, first ? 0.0 : juce::jmax (0.0, b), nullptr).setProperty (te::IDs::v, v, nullptr);
                made->state.appendChild (p, &um);
                first = false;
            }
        }
        if (bends) m->setMPEMode (true);
        return m;
    }
}

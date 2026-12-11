#pragma once
// MusicXML in a session (Build 52, lane C): the notes the session's MIDI clips play, as a score, and a score
// as new MIDI tracks. A score counts quarter notes; a session counts beats of each metre's denominator (an
// eighth in 6/8) at a quarter-note tempo, so positions go through the session's metres both ways.

#include <JuceHeader.h>
#include "MusicXml.h"

namespace te = tracktion;

namespace tonkori::musicxml
{
    /** Session beats and quarter notes, through the metres of a tempo sequence. */
    struct BeatMap
    {
        struct Seg { double beat, quarter; int den; };
        std::vector<Seg> segs;

        explicit BeatMap (const te::TempoSequence& ts)
        {
            double q = 0, lastBeat = 0;
            int lastDen = 4;
            for (int i = 0; i < ts.getNumTimeSigs(); ++i)
            {
                auto* s = ts.getTimeSig (i);
                const double b = s->startBeatNumber.get().inBeats();
                if (! segs.empty()) q += (b - lastBeat) * 4.0 / lastDen;
                lastBeat = b;
                lastDen = std::max (1, s->denominator.get());
                segs.push_back ({ b, q, lastDen });
            }
            if (segs.empty()) segs.push_back ({ 0, 0, 4 });
        }

        double quarters (double beat) const
        {
            const Seg* s = &segs.front();
            for (auto& x : segs) if (x.beat <= beat + 1e-9) s = &x;
            return s->quarter + (beat - s->beat) * 4.0 / s->den;
        }

        double beats (double quarter) const
        {
            const Seg* s = &segs.front();
            for (auto& x : segs) if (x.quarter <= quarter + 1e-9) s = &x;
            return s->beat + (quarter - s->quarter) * s->den / 4.0;
        }
    };

    /** The notes the tracks' MIDI clips play (what a clip hides and muted notes left out), as a score from beat 0. */
    inline Score snapshot (te::Edit& edit, const juce::Array<te::AudioTrack*>& tracks, Report& report)
    {
        report = {};
        Score score;
        score.title = edit.getName();
        auto& ts = edit.tempoSequence;
        const BeatMap map (ts);

        bool ramps = false;
        for (int i = 0; i < ts.getNumTempos(); ++i)
        {
            auto* t = ts.getTempo (i);
            score.tempos.push_back ({ map.quarters (t->getStartBeat().inBeats()), t->getBpm() });
            if (i + 1 < ts.getNumTempos() && t->getCurve() != 1.0f && t->getCurve() != -1.0f && std::abs (ts.getTempo (i + 1)->getBpm() - t->getBpm()) > 1e-9) ramps = true;
        }
        if (ramps) report.remarks.add ("tempo ramps written as steps");
        for (int i = 0; i < ts.getNumTimeSigs(); ++i)
        {
            auto* s = ts.getTimeSig (i);
            score.metres.push_back ({ map.quarters (s->startBeatNumber.get().inBeats()), s->numerator.get(), s->denominator.get() });
        }
        for (auto* p : edit.pitchSequence.getPitches())
        {
            const auto sc = p->getScale();
            const bool minor = sc == te::Scale::minor || sc == te::Scale::aeolian || sc == te::Scale::melodicMinor || sc == te::Scale::harmonicMinor;
            static const std::map<int, int> toMajor = { { te::Scale::dorian, -2 }, { te::Scale::phrygian, -4 }, { te::Scale::lydian, -5 },
                                                         { te::Scale::mixolydian, -7 }, { te::Scale::locrian, -11 } };
            const auto it = toMajor.find ((int) sc);
            const int root = ((p->getPitch() + (it != toMajor.end() ? it->second : 0)) % 12 + 12) % 12;
            const auto at = map.quarters (p->getStartBeatNumber().inBeats());
            const int fifths = detail::fifthsOf (root, minor);
            if (score.keys.empty() || score.keys.back().fifths != fifths || score.keys.back().minor != minor) score.keys.push_back ({ at, fifths, minor });
        }

        int looped = 0;
        for (auto* t : tracks)
        {
            if (t == nullptr) continue;
            Part part;
            part.name = t->getName();
            bool first = true;
            for (auto* c : t->getClips())
            {
                auto* mc = dynamic_cast<te::MidiClip*> (c);
                if (mc == nullptr || mc->isMuted()) continue;
                const int ch = mc->getMidiChannel().getChannelNumber();
                if (ch == 10) part.drums = true;
                if (first && ch >= 1 && ch <= 16) part.channel = ch;
                first = false;
                if (mc->isLooping()) ++looped;
                const auto range = mc->getEditTimeRange();
                for (auto* n : mc->getSequence().getNotes())
                {
                    if (n->isMute()) continue;
                    auto s = n->getEditStartTime (*mc), e = n->getEditEndTime (*mc);
                    if (e <= range.getStart() || s >= range.getEnd()) continue;
                    s = std::max (s, range.getStart());
                    e = std::min (e, range.getEnd());
                    const double qs = map.quarters (ts.toBeats (s).inBeats()), qe = map.quarters (ts.toBeats (e).inBeats());
                    part.notes.push_back ({ n->getNoteNumber(), qs, qe - qs, n->getVelocity() });
                }
            }
            if (part.drums) part.channel = 10;
            std::stable_sort (part.notes.begin(), part.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
            score.parts.push_back (part);
        }
        if (looped > 0) report.remarks.add (juce::String (looped) + " looped " + (looped == 1 ? "clip" : "clips") + " written as one pass");
        report.parts = (int) score.parts.size();
        report.notes = score.numNotes();
        report.tempos = (int) score.tempos.size();
        report.metres = (int) score.metres.size();
        report.ok = true;
        return score;
    }

    /** The score as new MIDI tracks after the last track, one per part, starting at `at`. With `adopt` (an empty
        session) the session first takes the score's tempos and metres. Returns the tracks made. The caller opens
        the undo transaction. */
    inline int place (te::Edit& edit, const Score& score, te::TimePosition at, bool adopt,
                      std::function<void (te::AudioTrack&)> addInstrument, Report& report)
    {
        auto& ts = edit.tempoSequence;
        auto* um = &edit.getUndoManager();
        if (adopt)
        {
            for (int i = ts.getNumTempos(); --i > 0;) ts.removeTempo (i, false);
            for (int i = ts.getNumTimeSigs(); --i > 0;) ts.removeTimeSig (i);
            if (! score.metres.empty() && score.metres.front().at < 1e-9)
            {
                auto* s0 = ts.getTimeSig (0);
                s0->numerator = score.metres.front().num;
                s0->denominator = score.metres.front().den;
            }
            for (auto& m : score.metres)
            {
                if (m.at < 1e-9) continue;
                const BeatMap map (ts);
                if (auto sig = ts.insertTimeSig (te::BeatPosition::fromBeats (map.beats (m.at)))) { sig->numerator = m.num; sig->denominator = m.den; }
            }
            if (auto* t0 = ts.getTempo (0))
            {
                if (! score.tempos.empty() && score.tempos.front().at < 1e-9) t0->setBpm (score.tempos.front().bpm);
                t0->setCurve (1.0f);
            }
            const BeatMap map (ts);
            for (auto& t : score.tempos)
                if (t.at >= 1e-9) ts.insertTempo (te::BeatPosition::fromBeats (map.beats (t.at)), t.bpm, 1.0f);
        }

        const BeatMap map (ts);
        const double startBeat = ts.toBeats (at).inBeats();
        const double q0 = map.quarters (startBeat);
        auto endTime = ts.toTime (te::BeatPosition::fromBeats (map.beats (q0 + std::max (score.end(), 1.0))));
        {
            auto bb = ts.toBarsAndBeats (endTime);
            if (bb.beats.inBeats() > 1e-6) endTime = ts.toTime (te::tempo::BarsAndBeats { bb.bars + 1, {} });
        }
        int made = 0, notes = 0;
        for (auto& part : score.parts)
        {
            auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), nullptr);
            if (track == nullptr) continue;
            track->setName (part.name);
            auto clip = track->insertMIDIClip (part.name, { at, endTime }, nullptr);
            if (clip == nullptr) continue;
            clip->setMidiChannel (te::MidiChannel (part.drums ? 10 : juce::jlimit (1, 16, part.channel)));
            auto& seq = clip->getSequence();
            for (auto& n : part.notes)
            {
                const double b = map.beats (q0 + n.start), e = map.beats (q0 + n.start + n.length);
                seq.addNote (juce::jlimit (0, 127, n.pitch), te::BeatPosition::fromBeats (b - startBeat), te::BeatDuration::fromBeats (std::max (1.0e-6, e - b)),
                             juce::jlimit (1, 127, n.velocity), 0, um);
                ++notes;
            }
            if (addInstrument) addInstrument (*track);
            ++made;
        }
        report.parts = made;
        report.notes = notes;
        report.tempos = (int) score.tempos.size();
        report.metres = (int) score.metres.size();
        if (! adopt && (score.tempos.size() > 1 || score.metres.size() > 1)) report.remarks.add ("the session keeps its own tempo and metres");
        report.ok = true;
        return made;
    }
}

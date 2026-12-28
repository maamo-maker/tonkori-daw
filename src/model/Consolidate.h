#pragma once

#include <JuceHeader.h>
#include "Takes.h"
#include "../midi/Mpe.h"

namespace te = tracktion;

/*  Consolidate (Ableton Live's Cmd-J, Pro Tools' Consolidate Clip).

    The selected clips of a track become one clip, from the first one's start to the last one's end (or over
    the time selection), gaps included as silence:
      - audio: rendered as it plays (clip gain, fades, crossfades, warp and pitch), before the track's
        plug-ins and fader, 32-bit float at the session's rate, into the session's "Audio Files" folder;
      - MIDI: the notes and controllers merged into one MIDI clip, nothing rendered.
    Pieces of one recording split apart and still touching are joined without a render (Heal Separation),
    so nothing is rewritten when nothing needs to be. Each track is consolidated on its own, and it is
    one undo step; the rendered file stays on disk.

    Over a time selection (Build 71): every main-lane clip the range covers, on every track it covers, clicked or
    not; the clips are rendered as they play over the range, then cut at its edges, and only the parts inside are
    replaced: the parts outside stay where they were. A fade the range cuts through can't be cut (the engine fits a
    fade into its clip), so that side of the clip is consolidated whole: the new clip reaches back (or on) to where
    the fade starts (ends). */

namespace tonkori::consolidate
{
    struct Plan
    {
        te::ClipTrack* track = nullptr;
        te::TimeRange range;
        juce::Array<te::Clip*> audio, midi;
    };

    /** The clips grouped by track (main lane only), each track's range the span of its clips, or the time selection. */
    inline std::vector<Plan> plan (const juce::Array<te::Clip*>& clips, std::optional<te::TimeRange> timeSelection = {})
    {
        std::vector<Plan> plans;
        for (auto* c : clips)
        {
            auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack());
            if (ct == nullptr || tonkori::takes::laneOf (*c) != 0) continue;
            auto it = std::find_if (plans.begin(), plans.end(), [ct] (const Plan& p) { return p.track == ct; });
            if (it == plans.end()) { plans.push_back ({ ct, c->getEditTimeRange(), {}, {} }); it = plans.end() - 1; }
            it->range = it->range.getUnionWith (c->getEditTimeRange());
            if (dynamic_cast<te::MidiClip*> (c) != nullptr) it->midi.add (c);
            else if (dynamic_cast<te::AudioClipBase*> (c) != nullptr) it->audio.add (c);
        }
        if (timeSelection && timeSelection->getLength() > te::TimeDuration())
            for (auto& p : plans) p.range = *timeSelection;
        return plans;
    }

    /** True when the clips are pieces of one recording, end to end in time and in the source, alike in gain,
        speed and direction: they join without a render. */
    inline bool joinsWithoutRender (const juce::Array<te::Clip*>& clips)
    {
        if (clips.size() < 2) return false;
        juce::Array<te::WaveAudioClip*> w;
        for (auto* c : clips) if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c)) w.add (wc); else return false;
        std::sort (w.begin(), w.end(), [] (te::WaveAudioClip* a, te::WaveAudioClip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
        for (int i = 1; i < w.size(); ++i)
        {
            auto* a = w[i - 1]; auto* b = w[i];
            const auto pa = a->getPosition(), pb = b->getPosition();
            const bool touching = std::abs ((pb.getStart() - pa.getEnd()).inSeconds()) < 1.0e-6;
            const bool sameSource = a->getOriginalFile() == b->getOriginalFile() && a->getSpeedRatio() == b->getSpeedRatio()
                                    && a->getGainDB() == b->getGainDB() && a->getIsReversed() == b->getIsReversed()
                                    && a->getPitchChange() == b->getPitchChange() && ! a->getAutoTempo() && ! b->getAutoTempo();
            const bool contiguous = std::abs ((pb.getOffset() - (pa.getOffset() + pa.getLength())).inSeconds()) < 1.0e-6;
            const bool noInnerFades = a->getFadeOut() <= te::TimeDuration() && b->getFadeIn() <= te::TimeDuration();
            if (! (touching && sameSource && contiguous && noInnerFades)) return false;
        }
        return true;
    }

    /** The engine splits a clip only more than 1 ms inside it (te::split). */
    inline te::TimeDuration cutMargin()      { return te::TimeDuration::fromSeconds (0.001); }

    /** What Consolidate works on. With a time selection: every main-lane clip that sounds inside it (any overlap,
        a clip only touching an edge is not under it) on the tracks the range covers (the selected clips' tracks
        when none are recorded); without one, the selected clips. */
    inline juce::Array<te::Clip*> gather (const juce::Array<te::Clip*>& selected, std::optional<te::TimeRange> range,
                                          const juce::Array<te::Track*>& rangeTracks)
    {
        if (! range || range->getLength() <= te::TimeDuration()) return selected;
        juce::Array<te::ClipTrack*> tracks;
        for (auto* t : rangeTracks) if (auto* ct = dynamic_cast<te::ClipTrack*> (t)) tracks.addIfNotAlreadyThere (ct);
        if (tracks.isEmpty())
            for (auto* c : selected) if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack())) tracks.addIfNotAlreadyThere (ct);
        juce::Array<te::Clip*> out;
        for (auto* ct : tracks)
            for (auto* c : ct->getClips())
                if (tonkori::takes::laneOf (*c) == 0 && c->getEditTimeRange().getIntersectionWith (*range).getLength() > te::TimeDuration())
                    out.add (c);
        return out;
    }

    /** A track's clips over the range: which of them take part, and the span the new clip covers. A clip that
        reaches into the range by no more than the engine's cut margin stays outside, whole (its sliver is not in
        the render, so nothing plays twice); a clip that starts or ends within the margin outside the range, or
        whose fade the range cuts through, widens the span to that edge. */
    struct Span { te::TimeRange range; juce::Array<te::Clip*> clips; };

    inline Span spanFor (const juce::Array<te::Clip*>& clips, te::TimeRange range)
    {
        Span s { range, {} };
        const auto m = cutMargin();
        for (auto* c : clips)
        {
            const auto t = c->getPosition().time;
            if (t.getEnd() - range.getStart() <= m || range.getEnd() - t.getStart() <= m) continue;    // barely in: stays outside
            s.clips.add (c);
        }
        // widen until it holds (one clip widening can put another's fade under an edge)
        for (bool again = true; again;)
        {
            again = false;
            for (auto* c : s.clips)
            {
                const auto t = c->getPosition().time;
                auto* ac = dynamic_cast<te::AudioClipBase*> (c);
                const auto fadeIn = ac != nullptr ? ac->getFadeIn() : te::TimeDuration();
                const auto fadeOut = ac != nullptr ? ac->getFadeOut() : te::TimeDuration();
                const auto a = s.range.getStart(), b = s.range.getEnd();
                if (t.getStart() < a && (a - t.getStart() <= m || a < t.getStart() + fadeIn))   { s.range = s.range.withStart (t.getStart()); again = true; }
                if (t.getEnd() > b && (t.getEnd() - b <= m || b > t.getEnd() - fadeOut))         { s.range = s.range.withEnd (t.getEnd()); again = true; }
            }
        }
        return s;
    }

    /** The clips cut at the span's edges (te::split: the fade at a cut is cleared, so the part outside runs into the
        consolidated audio with no dip); returns the parts inside. */
    inline juce::Array<te::Clip*> cutTo (const juce::Array<te::Clip*>& clips, te::TimeRange span)
    {
        juce::Array<te::Clip*> inside;
        for (auto* c : clips)
        {
            auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack());
            if (ct == nullptr) continue;
            te::Clip* piece = c;
            if (piece->getPosition().time.reduced (cutMargin()).contains (span.getStart()))
                if (auto* right = ct->splitClip (*piece, span.getStart())) piece = right;
            if (piece->getPosition().time.reduced (cutMargin()).contains (span.getEnd()))
                ct->splitClip (*piece, span.getEnd());                                  // piece keeps the part inside
            inside.add (piece);
        }
        return inside;
    }

    /** MIDI clips into one: every note, controller and SysEx at the same time in the session. */
    inline te::MidiClip* mergeMidi (te::ClipTrack& track, const juce::Array<te::Clip*>& clips, te::TimeRange range)
    {
        auto& edit = track.edit;
        auto& tempo = edit.tempoSequence;
        if (clips.isEmpty()) return nullptr;
        const auto name = clips.getFirst()->getName();
        // the notes, in session beats, before the clips go
        struct N { int pitch, vel; double start, len; juce::ValueTree note; double cut = 0; };   // the note itself when it carries MPE expression; beats cut off its front
        struct Cc { int type; double beat; int value; };
        std::vector<N> notes;
        std::vector<Cc> ccs;
        bool anyMpe = false;                    // read before the clips go
        for (auto* c : clips)
        {
            auto* mc = dynamic_cast<te::MidiClip*> (c);
            if (mc == nullptr) continue;
            anyMpe = anyMpe || mc->getMPEMode();
            const auto clipRange = mc->getEditTimeRange();
            auto& played = mc->isLooping() ? mc->getSequenceLooped() : mc->getSequence();        // a clip that repeats is written out
            for (auto* n : played.getNotes())
            {
                const auto s = n->getEditStartTime (*mc), e = n->getEditEndTime (*mc);
                if (e <= clipRange.getStart() || s >= clipRange.getEnd()) continue;      // outside the clip's window: not heard, not kept
                const auto s2 = juce::jmax (s, clipRange.getStart()), e2 = juce::jmin (e, clipRange.getEnd());
                const double sb = tempo.toBeats (s2).inBeats(), eb = tempo.toBeats (e2).inBeats();
                notes.push_back ({ n->getNoteNumber(), n->getVelocity(), sb, juce::jmax (0.001, eb - sb),
                                   mpe::hasExpression (*n) ? n->state.createCopy() : juce::ValueTree(), sb - tempo.toBeats (s).inBeats() });
            }
            for (auto* ev : played.getControllerEvents())
            {
                const auto at = tempo.toTime (tempo.toBeats (mc->getPosition().getStartOfSource()) + te::toDuration (ev->getBeatPosition()));
                if (at < clipRange.getStart() || at >= clipRange.getEnd()) continue;
                ccs.push_back ({ ev->getType(), tempo.toBeats (at).inBeats(), ev->getControllerValue() });
            }
        }
        for (auto* c : clips) c->removeFromParent();
        auto made = track.insertMIDIClip (name, range, nullptr);
        if (made == nullptr) return nullptr;
        auto& seq = made->getSequence();
        const double base = tempo.toBeats (range.getStart()).inBeats();
        for (auto& n : notes)
        {
            if (n.note.isValid())
            {
                if (auto* made2 = mpe::copyNote (seq, te::MidiNote (n.note), te::BeatPosition::fromBeats (n.start - base), &edit.getUndoManager()))
                {
                    made2->setStartAndLength (te::BeatPosition::fromBeats (n.start - base), te::BeatDuration::fromBeats (n.len), &edit.getUndoManager());
                    if (n.cut > 1e-9) { te::MidiNote before (n.note.createCopy()); mpe::splitExpression (before, *made2, n.cut, &edit.getUndoManager()); }
                }
            }
            else seq.addNote (n.pitch, te::BeatPosition::fromBeats (n.start - base), te::BeatDuration::fromBeats (n.len), n.vel, 0, &edit.getUndoManager());
        }
        if (anyMpe) made->setMPEMode (true);
        for (auto& c : ccs)
            seq.addControllerEvent (te::BeatPosition::fromBeats (c.beat - base), c.type, c.value, &edit.getUndoManager());
        return made.get();
    }

    /** Where consolidated audio goes: "Audio Files" beside the session (as Collect makes it). */
    inline juce::File audioFolder (te::Edit& edit)
    {
        auto session = edit.editFileRetriever ? edit.editFileRetriever() : juce::File();
        auto dir = session != juce::File() ? session.getParentDirectory().getChildFile ("Audio Files")
                                           : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Tonkori DAW").getChildFile ("Audio Files");
        dir.createDirectory();
        return dir;
    }

    /** The clips over the range rendered as they play (clips only, before the track's plug-ins), 32-bit float.
        Returns the file, or none (cancelled or failed). */
    inline juce::File renderFile (te::ClipTrack& track, const juce::Array<te::Clip*>& clips, te::TimeRange range, double rate, const juce::File& dest)
    {
        auto& edit = track.edit;
        if (clips.isEmpty() || range.getLength() <= te::TimeDuration()) return {};
        const auto name = clips.getFirst()->getName();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        for (auto* c : clips) p.allowedClips.add (c);
        p.tracksByThemselves.add (track.itemID);       // what is on it, though it is muted or another is soloed (engine patch 0041)
        p.destFile = dest;
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.ditheringEnabled = false;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = range;
        p.usePlugins = false;              // the clips as they play (gain, fades, warp), not the track's processing
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.mustRenderInMono = false;
        dest.deleteFile();
        const auto out = te::Renderer::renderToFile ("Consolidating " + name, p);
        return out.existsAsFile() ? out : juce::File();
    }

    /** Audio clips into one: the span rendered as it plays, then put in their place. Returns the new clip, or nothing
        (cancelled or failed: then nothing changed). */
    inline te::WaveAudioClip* renderAudio (te::ClipTrack& track, const juce::Array<te::Clip*>& clips, te::TimeRange range, double rate,
                                           const juce::File& dest)
    {
        const auto name = clips.isEmpty() ? juce::String() : clips.getFirst()->getName();
        const auto out = renderFile (track, clips, range, rate, dest);
        if (! out.existsAsFile()) return nullptr;
        for (auto* c : clips) c->removeFromParent();
        auto made = track.insertWaveClip (name, out, { range, te::TimeDuration() }, false);
        return made.get();
    }

    struct Result
    {
        juce::Array<te::Clip*> made;
        int tracks = 0;
        bool cancelled = false;
    };

    /** Consolidate, as the command does it (inside the caller's undo transaction): per track, the clips' span (or
        the range's, widened by spanFor) rendered from the clips as they are, then the clips cut at its edges and
        the parts inside replaced by one clip. MIDI is cut first and merged (nothing to render). */
    inline Result run (const juce::Array<te::Clip*>& clips, std::optional<te::TimeRange> range, double rate, const juce::File& folder,
                       std::function<bool()> cancelled = {})
    {
        Result r;
        if (range && range->getLength() <= te::TimeDuration()) range.reset();
        for (auto& p : plan (clips, range))
        {
            bool any = false;
            if (! p.midi.isEmpty())
            {
                auto s = range ? spanFor (p.midi, *range) : Span { p.range, p.midi };
                auto pieces = range ? cutTo (s.clips, s.range) : s.clips;
                if (! pieces.isEmpty())
                    if (auto* mc = mergeMidi (*p.track, pieces, s.range)) { r.made.add (mc); any = true; }
            }
            if (! p.audio.isEmpty())
            {
                auto s = range ? spanFor (p.audio, *range) : Span { p.range, p.audio };
                if (! s.clips.isEmpty())
                {
                    const auto name = s.clips.getFirst()->getName();
                    const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (p.track->getName() + " consolidated"), ".wav", false);
                    const auto out = renderFile (*p.track, s.clips, s.range, rate, file);
                    if (! out.existsAsFile())
                    {
                        r.cancelled = cancelled != nullptr && cancelled();
                        if (r.cancelled) break;
                    }
                    else
                    {
                        auto pieces = range ? cutTo (s.clips, s.range) : s.clips;
                        for (auto* c : pieces) c->removeFromParent();
                        if (auto made = p.track->insertWaveClip (name, out, { s.range, te::TimeDuration() }, false)) { r.made.add (made.get()); any = true; }
                    }
                }
            }
            if (any) ++r.tracks;
        }
        return r;
    }
}

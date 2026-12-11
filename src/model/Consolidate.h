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
    one undo step; the rendered file stays on disk. */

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
            for (auto* n : mc->getSequence().getNotes())
            {
                const auto s = n->getEditStartTime (*mc), e = n->getEditEndTime (*mc);
                if (e <= clipRange.getStart() || s >= clipRange.getEnd()) continue;      // outside the clip's window: not heard, not kept
                const auto s2 = juce::jmax (s, clipRange.getStart()), e2 = juce::jmin (e, clipRange.getEnd());
                const double sb = tempo.toBeats (s2).inBeats(), eb = tempo.toBeats (e2).inBeats();
                notes.push_back ({ n->getNoteNumber(), n->getVelocity(), sb, juce::jmax (0.001, eb - sb),
                                   mpe::hasExpression (*n) ? n->state.createCopy() : juce::ValueTree(), sb - tempo.toBeats (s).inBeats() });
            }
            for (auto* ev : mc->getSequence().getControllerEvents())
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

    /** Audio clips into one: the span rendered as it plays (clips only, before the track's plug-ins), then put in
        their place. Returns the new clip, or nothing (cancelled or failed: then nothing changed). */
    inline te::WaveAudioClip* renderAudio (te::ClipTrack& track, const juce::Array<te::Clip*>& clips, te::TimeRange range, double rate,
                                           const juce::File& dest)
    {
        auto& edit = track.edit;
        if (clips.isEmpty() || range.getLength() <= te::TimeDuration()) return nullptr;
        const auto name = clips.getFirst()->getName();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        for (auto* c : clips) p.allowedClips.add (c);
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
        if (! out.existsAsFile()) return nullptr;
        for (auto* c : clips) c->removeFromParent();
        auto made = track.insertWaveClip (name, out, { range, te::TimeDuration() }, false);
        return made.get();
    }
}

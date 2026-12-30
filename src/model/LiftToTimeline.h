#pragma once

#include <JuceHeader.h>
#include "BuiltInUndo.h"
#include "../fx/Nomos.h"

namespace te = tracktion;

/*  Lift to Timeline (Palimpsest, Build 64, lane D): audio a processor hands over becomes a clip on the track the
    processor is on, written as a 32-bit float WAV file in the session's audio folder. It goes where it played when the
    processor knows (the transport ran through all of it), else at the insert marker. One step of Edit > Undo. The main
    window installs it as fx::liftToTimelineHook() (MainMiniatures.inc); the self-test calls it directly. */

namespace tonkori::lift
{
    /** Puts `audio` on the processor's track. Returns the clip (null if it could not) and says what it did. */
    inline te::WaveAudioClip* place (te::Edit& edit, fx::Processor& p, const juce::AudioBuffer<float>& audio, double rate, double timeline,
                                     const juce::String& name, const juce::File& folder, te::TimePosition insertMarker, juce::String& said)
    {
        said = {};
        auto* holder = builtinundo::holderOf (edit, p);
        auto* track = holder != nullptr ? dynamic_cast<te::AudioTrack*> (holder->getOwnerTrack()) : nullptr;
        if (track == nullptr || audio.getNumSamples() == 0 || rate <= 0.0) { said = "Lift to Timeline: the processor is not on an audio track"; return nullptr; }
        folder.createDirectory();
        const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav", false);
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (audio.getNumChannels()).withBitsPerSample (32)
                            .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            auto w = os != nullptr ? wav.createWriterFor (os, opts) : nullptr;
            if (w == nullptr || ! w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples())) { said = "Lift to Timeline: could not write " + file.getFileName(); return nullptr; }
        }
        const auto start = timeline >= 0.0 ? te::TimePosition::fromSeconds (timeline) : insertMarker;
        const auto len = te::TimeDuration::fromSeconds (audio.getNumSamples() / rate);
        edit.getUndoManager().beginNewTransaction ("Lift to Timeline");
        auto clip = track->insertWaveClip (name, file, { { start, start + len }, {} }, false);
        if (clip == nullptr) { said = "Lift to Timeline: the clip could not be made"; return nullptr; }
        said = "Lifted " + juce::String (audio.getNumSamples() / rate, 2) + " s onto " + track->getName()
               + (timeline >= 0.0 ? " where it played" : " at the insert marker");
        return clip.get();
    }

    /** Nomos' Write to Track: the notes as a MIDI clip on a new track under the processor's, with a copy of what comes
        after the processor there (its instrument), muted, since the processor is still playing the same line. start and
        length are in quarters from the session's start. One step of Edit > Undo. Returns the clip (null if it could
        not) and says what it did. */
    inline te::MidiClip* write (te::Edit& edit, fx::Processor& p, const std::vector<fx::WrittenNote>& notes, double start, double length, const juce::String& name, juce::String& said)
    {
        said = {};
        auto* holder = builtinundo::holderOf (edit, p);
        auto* from = holder != nullptr ? dynamic_cast<te::AudioTrack*> (holder->getOwnerTrack()) : nullptr;
        if (from == nullptr || notes.empty()) { said = "Write to Track: the processor is not on a track"; return nullptr; }
        const int place = from->pluginList.indexOf (holder);
        edit.getUndoManager().beginNewTransaction ("Write to Track");
        auto track = dynamic_cast<te::AudioTrack*> (edit.copyTrack (from, te::TrackInsertPoint (from->getParentTrack(), from)).get());
        if (track == nullptr) { said = "Write to Track: the track could not be made"; return nullptr; }
        for (auto* c : juce::Array<te::Clip*> (track->getClips())) c->removeFromParent();
        if (place >= 0 && place < track->pluginList.size()) if (auto* copy = track->pluginList[place]) copy->deleteFromParent();
        track->setName (name); track->setMute (true); track->setSolo (false);
        // quarters to the session's own beats: a beat is the signature's lower figure
        auto& seq = edit.tempoSequence;
        const double beats = seq.getTimeSig (0) != nullptr ? seq.getTimeSig (0)->denominator / 4.0 : 1.0;
        const auto a = te::BeatPosition::fromBeats (juce::jmax (0.0, start) * beats), b = te::BeatPosition::fromBeats ((juce::jmax (0.0, start) + length) * beats);
        auto clip = track->insertMIDIClip (name, { seq.toTime (a), seq.toTime (b) }, nullptr);
        if (clip == nullptr) { said = "Write to Track: the clip could not be made"; return nullptr; }
        for (auto& n : notes) clip->getSequence().addNote (n.pitch, te::BeatPosition::fromBeats (n.at * beats), te::BeatDuration::fromBeats (n.length * beats), n.velocity, 0, &edit.getUndoManager());
        // (no new step is begun here: the engine sets the new track up a moment later, and that is part of this one)
        said = "Wrote " + juce::String ((int) notes.size()) + " notes to " + track->getName() + ", muted while Nomos plays them";
        return clip.get();
    }
}

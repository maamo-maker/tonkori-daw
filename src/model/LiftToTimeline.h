#pragma once

#include <JuceHeader.h>
#include "BuiltInUndo.h"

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
}

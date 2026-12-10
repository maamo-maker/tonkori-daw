#pragma once
// Convert Melody / Harmony / Drums to MIDI: analyses an audio clip and puts the notes on a new
// instrument track right under it, with an instrument that plays them straight away
// (Tonkori's synth for melody and harmony, a small drum kit for drums).

#include <JuceHeader.h>
#include "midi/AudioToMidi.h"

namespace te = tracktion;

namespace tonkori::a2m
{
    /** The clip's audible audio as mono, plus the factor from source seconds to timeline seconds. */
    struct ClipAudio
    {
        juce::AudioBuffer<float> mono;
        double sampleRate = 48000.0;
        double timelineStart = 0.0;     // seconds
        double speed = 1.0;             // source seconds per timeline second
    };

    inline bool readClip (te::AudioClipBase& clip, ClipAudio& out)
    {
        auto file = clip.getAudioFile();
        auto& fm = clip.edit.engine.getAudioFileFormatManager().readFormatManager;
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file.getFile()));
        if (reader == nullptr) return false;
        const auto pos = clip.getPosition();
        out.sampleRate = reader->sampleRate;
        out.speed = juce::jmax (0.01, clip.getSpeedRatio());
        out.timelineStart = pos.getStart().inSeconds();
        const auto start = (juce::int64) (pos.getOffset().inSeconds() * out.speed * reader->sampleRate);
        const auto len = (juce::int64) (pos.getLength().inSeconds() * out.speed * reader->sampleRate);
        const auto n = (int) juce::jlimit<juce::int64> (0, reader->lengthInSamples - start, len);
        if (n <= 0) return false;
        juce::AudioBuffer<float> all ((int) reader->numChannels, n);
        reader->read (&all, 0, n, start, true, true);
        out.mono.setSize (1, n);
        out.mono.clear();
        for (int c = 0; c < all.getNumChannels(); ++c)
            out.mono.addFrom (0, 0, all, c, 0, n, 1.0f / (float) all.getNumChannels());
        if (clip.getIsReversed()) out.mono.reverse (0, n);
        return true;
    }

    //==============================================================================
    /** A small synthesised drum kit (kick, snare, closed hat), written once into the session folder. */
    inline juce::File drumKitFolder (te::Edit& edit)
    {
        auto base = te::EditFileOperations (edit).getEditFile().getParentDirectory();
        if (! base.isDirectory()) base = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        return base.getChildFile ("Tonkori Kit");
    }

    inline void writeDrumKit (const juce::File& folder)
    {
        folder.createDirectory();
        const double fs = 48000.0;
        auto write = [&] (const juce::String& name, std::function<float (double, juce::Random&)> f, double seconds)
        {
            auto file = folder.getChildFile (name + ".wav");
            if (file.existsAsFile()) return;
            juce::AudioBuffer<float> b (1, (int) (seconds * fs));
            juce::Random r (name.hashCode());
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, f (i / fs, r));
            juce::WavAudioFormat wav;
            if (auto os = file.createOutputStream())
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), fs, 1, 24, {}, 0)))
                {
                    os.release();
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
        };
        double ph = 0;
        write ("Kick", [&ph, fs] (double t, juce::Random&)
        {
            const double f = 48.0 + 110.0 * std::exp (-t * 28.0);
            ph += juce::MathConstants<double>::twoPi * f / fs;
            const double click = std::exp (-t * 900.0) * 0.3;
            return (float) (0.9 * (std::sin (ph) * std::exp (-t * 7.0) + click) * juce::jmin (1.0, t / 0.0008));
        }, 0.6);
        double lp = 0, hp = 0, prev = 0;
        write ("Snare", [&lp, &hp, &prev] (double t, juce::Random& r)
        {
            const double noise = r.nextFloat() * 2.0 - 1.0;
            lp += 0.45 * (noise - lp);
            hp = 0.92 * (hp + lp - prev); prev = lp;
            const double body = std::sin (juce::MathConstants<double>::twoPi * 185.0 * t) * std::exp (-t * 22.0)
                              + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 330.0 * t) * std::exp (-t * 30.0);
            return (float) (0.7 * (0.7 * body + 1.3 * hp * std::exp (-t * 14.0)) * juce::jmin (1.0, t / 0.0008));
        }, 0.4);
        double hpv = 0, pv = 0;
        write ("Hat", [&hpv, &pv] (double t, juce::Random& r)
        {
            const double noise = r.nextFloat() * 2.0 - 1.0;
            hpv = 0.25 * (hpv + noise - pv); pv = noise;
            return (float) (0.9 * hpv * 2.2 * std::exp (-t * 45.0));
        }, 0.15);
    }

    //==============================================================================
    /** Puts the events on a new track right under the clip's track, or onto `into` (the track made for an earlier clip
        of the same track, so a whole track converts to one MIDI track); returns the new clip. `trackName` names a new track. */
    inline te::MidiClip* apply (te::AudioClipBase& clip, Kind kind, const std::vector<Event>& events, const ClipAudio& audio,
                                te::AudioTrack* into = nullptr, juce::String trackName = {})
    {
        auto& edit = clip.edit;
        auto* srcTrack = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        if (srcTrack == nullptr) return nullptr;

        const bool fresh = into == nullptr;
        if (fresh)
        {
            auto made = edit.insertNewAudioTrack (te::TrackInsertPoint (srcTrack->getParentTrack(), srcTrack), nullptr);
            if (made == nullptr) return nullptr;
            into = made.get();
            into->setName (trackName.isNotEmpty() ? trackName : clip.getName() + " - " + kindName (kind) + " MIDI");
            into->setColour (srcTrack->getColour());
            into->state.setProperty ("tkColourSlot", srcTrack->state.getProperty ("tkColourSlot", -1), nullptr);
        }
        auto* newTrack = into;

        const auto pos = clip.getPosition();
        auto mc = newTrack->insertMIDIClip (clip.getName() + " (" + kindName (kind) + ")", pos.time, nullptr);
        if (mc == nullptr) return nullptr;

        auto& tempo = edit.tempoSequence;
        const auto clipStartBeats = tempo.toBeats (pos.getStart());
        auto& seq = mc->getSequence();
        for (auto& e : events)
        {
            const double t0 = audio.timelineStart + e.start / audio.speed;
            const double t1 = audio.timelineStart + juce::jmax (e.start + 0.02, e.end) / audio.speed;
            const auto b0 = tempo.toBeats (te::TimePosition::fromSeconds (t0)) - clipStartBeats;
            const auto b1 = tempo.toBeats (te::TimePosition::fromSeconds (t1)) - clipStartBeats;
            seq.addNote (e.pitch, te::BeatPosition::fromBeats (b0.inBeats()), te::BeatDuration::fromBeats (juce::jmax (0.01, (b1 - b0).inBeats())),
                         e.velocity, 0, &edit.getUndoManager());
        }

        // an instrument, so it plays at once (once per track)
        if (! fresh) return mc.get();
        if (kind == Kind::drums)
        {
            const auto folder = drumKitFolder (edit);
            writeDrumKit (folder);
            if (auto p = edit.getPluginCache().createNewPlugin (te::SamplerPlugin::xmlTypeName, {}))
                if (auto* sampler = dynamic_cast<te::SamplerPlugin*> (p.get()))
                {
                    const std::pair<const char*, int> kit[] = { { "Kick", 36 }, { "Snare", 38 }, { "Hat", 42 } };
                    int i = 0;
                    for (auto& [name, key] : kit)
                    {
                        const auto f = folder.getChildFile (juce::String (name) + ".wav");
                        if (sampler->addSound (f.getFullPathName(), name, 0.0, 0.0, -6.0f).isEmpty())
                        {
                            sampler->setSoundParams (i, key, key, key);
                            sampler->setSoundOpenEnded (i, true);
                            ++i;
                        }
                    }
                    newTrack->pluginList.insertPlugin (p, 0, nullptr);
                }
        }
        else if (auto p = edit.getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {}))
        {
            if (auto* fo = dynamic_cast<te::FourOscPlugin*> (p.get()))
            {
                if (kind == Kind::harmony)
                {
                    fo->ampAttackValue = 0.06f;
                    fo->ampReleaseValue = 0.8f;
                    fo->chorusOnValue = true;
                    fo->reverbOnValue = true;
                }
                else
                {
                    fo->ampReleaseValue = 0.15f;
                    fo->reverbOnValue = true;
                }
            }
            newTrack->pluginList.insertPlugin (p, 0, nullptr);
        }
        return mc.get();
    }
}

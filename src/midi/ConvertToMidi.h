#pragma once
// Convert Melody / Harmony / Drums to MIDI: analyses an audio clip and puts the notes on a new
// instrument track right under it, with an instrument that plays them straight away
// (Tonkori's synth for melody and harmony, a drum kit of twelve sounds for drums).

#include <JuceHeader.h>
#include "midi/AudioToMidi.h"

namespace te = tracktion;

namespace tonkori::a2m
{
    /** Where a clip's audio lies on the timeline. (Its audio: ClipStream.h.) */
    struct ClipAudio
    {
        double sampleRate = 48000.0;
        double timelineStart = 0.0;     // seconds
        double speed = 1.0;             // source seconds per timeline second
    };

    //==============================================================================
    /** A synthesised drum kit, one sound for each part the drum finder hears, written once into the session folder. */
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

        // the rest of the kit: metal is six square waves that agree on no pitch, with hiss, through a high-pass
        const double twoPi = juce::MathConstants<double>::twoPi;
        struct HighPass { double x = 0, y = 0, a; double operator() (double v) { y = a * (y + v - x); x = v; return y; } };
        const auto metal = [twoPi] (double t, double tune)
        {
            double m = 0;
            for (double f : { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 }) m += std::sin (twoPi * f * tune * t) >= 0 ? 1.0 : -1.0;
            return m / 6.0;
        };
        const auto cymbal = [&] (const char* name, double tune, double hiss, double cut, double level, std::function<double (double)> shape, double seconds)
        {
            HighPass one { 0, 0, cut }, two { 0, 0, cut };
            write (name, [&, one, two] (double t, juce::Random& r) mutable
            {
                const double v = two (one (metal (t, tune) * (1.0 - hiss) + (r.nextFloat() * 2.0 - 1.0) * hiss));
                return (float) (level * v * shape (t) * juce::jmin (1.0, t / 0.0005) * juce::jmin (1.0, (seconds - t) / 0.02));
            }, seconds);
        };
        cymbal ("Open hat", 1.0, 0.55, 0.45, 1.3, [] (double t) { return std::exp (-t * 5.0); }, 0.8);
        cymbal ("Pedal hat", 0.95, 0.5, 0.45, 0.9, [] (double t) { return std::exp (-t * 38.0); }, 0.15);
        cymbal ("Crash", 1.35, 0.75, 0.6, 1.1, [] (double t) { return 0.6 * std::exp (-t * 2.2) + 0.4 * std::exp (-t * 14.0); }, 2.4);
        cymbal ("Ride", 1.75, 0.3, 0.55, 0.65, [] (double t) { return 0.35 * std::exp (-t * 2.4) + 0.65 * std::exp (-t * 26.0); }, 1.6);
        const auto tom = [&] (const char* name, double hz)
        {
            double phase = 0;
            write (name, [&, phase] (double t, juce::Random& r) mutable
            {
                phase += twoPi * hz * (1.0 + 0.7 * std::exp (-t * 32.0)) / fs;
                return (float) (0.8 * (std::sin (phase) * std::exp (-t * 6.5) + 0.12 * (r.nextFloat() * 2.0 - 1.0) * std::exp (-t * 90.0)) * juce::jmin (1.0, t / 0.0008) * juce::jmin (1.0, (0.7 - t) / 0.02));
            }, 0.7);
        };
        tom ("Low tom", 82.0);
        tom ("Mid tom", 118.0);
        tom ("High tom", 165.0);
        write ("Side stick", [twoPi] (double t, juce::Random&)
        {
            return (float) (0.55 * (std::sin (twoPi * 1720.0 * t) * std::exp (-t * 150.0) + 0.6 * std::sin (twoPi * 480.0 * t) * std::exp (-t * 95.0)) * juce::jmin (1.0, t / 0.0004));
        }, 0.12);
        double low = 0, band = 0;
        write ("Clap", [&low, &band, twoPi, fs] (double t, juce::Random& r)
        {
            double hands = 0;
            for (double at : { 0.0, 0.010, 0.021 }) if (t >= at) hands = juce::jmax (hands, std::exp (-(t - at) * 190.0));
            if (t >= 0.031) hands = juce::jmax (hands, 0.8 * std::exp (-(t - 0.031) * 20.0));
            const double f = 2.0 * std::sin (0.5 * twoPi * 1150.0 / fs), v = r.nextFloat() * 2.0 - 1.0;      // a band around 1.2 kHz
            low += f * band;
            band += f * (v - low - 0.7 * band);
            return (float) (0.9 * band * hands);
        }, 0.4);
    }

    /** The kit's sounds and the key each is on, in the drum finder's order. */
    inline const std::vector<std::pair<const char*, int>>& drumKit()
    {
        static const std::vector<std::pair<const char*, int>> kit = []
        {
            const char* files[] = { "Kick", "Snare", "Side stick", "Clap", "Hat", "Open hat", "Pedal hat", "Low tom", "Mid tom", "High tom", "Crash", "Ride" };
            const DrumSettings ds;
            std::vector<std::pair<const char*, int>> k;
            for (int d = 0; d < drumKinds; ++d) k.push_back ({ files[d], ds.key[(size_t) d] });
            return k;
        }();
        return kit;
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
                    int i = 0;
                    for (auto& [name, key] : drumKit())
                    {
                        const auto f = folder.getChildFile (juce::String (name) + ".wav");
                        if (sampler->addSound (f.getFullPathName(), name, 0.0, 0.0, -6.0f).isEmpty())
                        {
                            sampler->setSoundParams (i, key, key, key);
                            sampler->setSoundOpenEnded (i, key != 46);       // an open hat stops when the hat is closed: its note says when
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

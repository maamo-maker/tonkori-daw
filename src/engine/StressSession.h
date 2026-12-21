#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"
#include "../model/Routing.h"
#include "../model/Groups.h"

namespace te = tracktion;

/*  The 128-track stress session (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.3): made by code, so it
    is the same on every Mac, for the benchmark, the slower-release self-test and anyone who wants a big session.

    - 96 audio tracks in 8 groups of 12, each playing one of 8 generated materials (drums, bass, pad, hats, lead, voice,
      room, plucks) in clips back to back. The 12 tracks of a material start at 12 different points of it, so no two
      play the same sample at the same moment (12 copies in step would add up 21.6 dB).
    - On every audio track an EQ, a compressor and a post-fader send to one of the 8 buses; on 16 of them an Echo too.
      32 tracks have their fader and pan automated, a point every 2 s.
    - 24 MIDI tracks on the engine's own synthesizer, with an EQ, playing 8-bar clips of notes.
    - 8 buses: 4 with a Reverb, 4 with an Echo. A Limiter on the master at -1 dBTP.
    - A marker every 30 s. 10 minutes at 120 BPM unless the Spec says otherwise. */

namespace tonkori::stress
{
    struct Spec
    {
        int audioTracks = 96, midiTracks = 24, buses = 8, groups = 8;
        int automated = 32;          // audio tracks with fader and pan automation
        int echoes = 16;             // audio tracks with an Echo on them
        double minutes = 10.0, clipSeconds = 20.0, rate = 48000.0;
        int materials = 8;           // generated audio files the audio clips play
    };

    /** What was made, counted from the session. */
    struct Made
    {
        int audio = 0, midi = 0, buses = 0, groups = 0, audioClips = 0, midiClips = 0, notes = 0, inserts = 0, echoes = 0,
            sends = 0, automatedTracks = 0, automationPoints = 0, markers = 0, materials = 0, filled = 0;
        double seconds = 0;
        int channels() const { return audio + midi + buses; }
    };

    namespace detail
    {
        inline bool isTonkori (te::Plugin& p, const juce::String& id = {})
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
                if (ext->desc.fileOrIdentifier.startsWith (tonkori::fx::idPrefix))
                    return id.isEmpty() || ext->desc.fileOrIdentifier == tonkori::fx::idPrefix + id;
            return false;
        }

        inline bool isMidiTrack (te::AudioTrack& t)
        {
            for (auto* p : t.pluginList) if (dynamic_cast<te::FourOscPlugin*> (p) != nullptr) return true;
            for (auto* c : t.getClips()) if (dynamic_cast<te::MidiClip*> (c) != nullptr) return true;
            return false;
        }

        /** One of Tonkori's processors, before the fader. */
        inline te::Plugin* insert (te::Edit& e, te::PluginList& list, const juce::String& id)
        {
            auto proc = tonkori::fx::create (id);
            if (proc == nullptr) return nullptr;
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto p = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            if (p == nullptr) return nullptr;
            int at = -1;
            const auto all = list.getPlugins();
            for (int i = 0; i < all.size(); ++i) if (dynamic_cast<te::VolumeAndPanPlugin*> (all[i].get()) != nullptr) { at = i; break; }
            list.insertPlugin (p, at, nullptr);
            return p.get();
        }

        inline const char* materialName (int kind)
        {
            static const char* n[] { "Drums", "Bass", "Pad", "Hats", "Lead", "Voice", "Room", "Plucks" };
            return n[juce::jlimit (0, 7, kind)];
        }

        /** A material, stereo, 24-bit: something like what a session holds, its peak at -12 dBFS. */
        inline bool writeMaterial (const juce::File& f, int kind, double seconds, double rate)
        {
            const int n = (int) std::ceil (seconds * rate);
            juce::AudioBuffer<float> b (2, n);
            b.clear();
            juce::Random rnd (1000 + kind);
            const double pi2 = juce::MathConstants<double>::twoPi, beat = 0.5;          // 120 BPM
            std::vector<double> ks (512, 0.0);                                           // plucks: a Karplus-Strong line
            size_t kp = 0;
            double lp = 0, phase = 0, a1 = 0, b1 = 0, a2 = 0, b2 = 0;
            auto reson = [&] (double x, double hz, double& a, double& bb)
            {
                const double w = pi2 * hz / rate, q = 0.995;
                const double y = x + 2.0 * q * std::cos (w) * a - q * q * bb;
                bb = a; a = y;
                return y;
            };
            for (int i = 0; i < n; ++i)
            {
                const double t = i / rate, inBeat = std::fmod (t, beat), beatNo = std::floor (t / beat);
                double l = 0, r = 0;
                switch (kind)
                {
                    case 0:                                                              // drums: a kick on every beat, a snare on 2 and 4
                    {
                        const double kick = std::exp (-inBeat * 18.0) * std::sin (pi2 * (50.0 + 90.0 * std::exp (-inBeat * 40.0)) * inBeat);
                        const double snare = (int) beatNo % 2 == 1 ? std::exp (-inBeat * 30.0) * (rnd.nextDouble() * 2.0 - 1.0) * 0.6 : 0.0;
                        l = r = kick + snare;
                        break;
                    }
                    case 1:                                                              // bass: a line of eighths, six harmonics
                    {
                        static const double notes[] { 55.0, 55.0, 65.41, 73.42, 55.0, 82.41, 73.42, 65.41 };
                        phase += notes[(int) (t / (beat * 0.5)) % 8] / rate;
                        double s = 0;
                        for (int h = 1; h <= 6; ++h) s += std::sin (pi2 * phase * h) / h;
                        l = r = s * (1.0 - std::exp (-std::fmod (t, beat * 0.5) * 60.0));
                        break;
                    }
                    case 2:                                                              // pad: a chord with a slow swell, wide
                        l = (std::sin (pi2 * 220.0 * t) + std::sin (pi2 * 277.18 * t) + std::sin (pi2 * 329.63 * t)) * (0.6 + 0.4 * std::sin (pi2 * 0.25 * t));
                        r = (std::sin (pi2 * 220.3 * t + 0.4) + std::sin (pi2 * 277.5 * t + 0.9) + std::sin (pi2 * 329.9 * t + 1.3)) * (0.6 + 0.4 * std::cos (pi2 * 0.25 * t));
                        break;
                    case 3:                                                              // hats: high noise on the eighths
                    {
                        const double x = rnd.nextDouble() * 2.0 - 1.0;
                        lp = 0.3 * x + 0.7 * lp;
                        l = r = (x - lp) * std::exp (-std::fmod (t, beat * 0.5) * 60.0);
                        break;
                    }
                    case 4:                                                              // lead: a melody with vibrato
                    {
                        static const double notes[] { 440.0, 493.88, 523.25, 587.33, 659.25, 587.33, 523.25, 493.88 };
                        phase += notes[(int) (t / beat) % 8] * (1.0 + 0.004 * std::sin (pi2 * 5.5 * t)) / rate;
                        l = r = (std::sin (pi2 * phase) + 0.3 * std::sin (pi2 * phase * 2.0)) * (0.5 + 0.5 * std::min (1.0, inBeat * 20.0));
                        break;
                    }
                    case 5:                                                              // voice: a pulse through two vowel resonances, in phrases
                    {
                        phase += 140.0 * (1.0 + 0.05 * std::sin (pi2 * 0.7 * t)) / rate;
                        const double pulse = phase - std::floor (phase) < 0.02 ? 1.0 : 0.0;
                        const double y = reson (pulse, 700.0, a1, b1) + 0.7 * reson (pulse, 1220.0, a2, b2);
                        l = r = y * ((int) (t / 2.0) % 2 == 0 ? 1.0 : 0.15);
                        break;
                    }
                    case 6:                                                              // room: low noise
                    {
                        const double x = rnd.nextDouble() * 2.0 - 1.0;
                        lp = 0.02 * x + 0.98 * lp;
                        l = lp; r = 0.9 * lp + 0.02 * x;
                        break;
                    }
                    default:                                                             // plucks: a string on each beat
                    {
                        static const double notes[] { 196.0, 246.94, 293.66, 392.0 };
                        const size_t len = (size_t) juce::jlimit (2, 511, (int) (rate / notes[(int) beatNo % 4]));
                        if (inBeat < 1.0 / rate) for (size_t k = 0; k < len; ++k) ks[k] = rnd.nextDouble() * 2.0 - 1.0;
                        const double y = 0.5 * (ks[kp % len] + ks[(kp + 1) % len]) * 0.996;
                        ks[kp % len] = y;
                        ++kp;
                        l = y; r = 0.9 * y;
                        break;
                    }
                }
                b.setSample (0, i, (float) l);
                b.setSample (1, i, (float) r);
            }
            const float peak = b.getMagnitude (0, n);
            if (peak > 0.0f) b.applyGain (0.25f / peak);                                 // -12 dBFS
            f.deleteFile();
            juce::WavAudioFormat w;
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, 2, 24, {}, 0)); wr != nullptr)
                {
                    os.release();
                    return wr->writeFromAudioSampleBuffer (b, 0, n);
                }
            return false;
        }
    }

    /** Counts what a session holds, as the stress session's checks see it. */
    inline Made count (te::Edit& edit)
    {
        Made m;
        m.seconds = edit.getLength().inSeconds();
        juce::StringArray files;
        for (auto* t : te::getAudioTracks (edit))
        {
            if (tonkori::groups::isGroup (*t)) { ++m.groups; continue; }
            const bool bus = tonkori::routing::isBus (*t), midi = ! bus && detail::isMidiTrack (*t);
            if (bus) ++m.buses; else if (midi) ++m.midi; else ++m.audio;
            bool echo = false;
            for (auto* p : t->pluginList)
            {
                if (detail::isTonkori (*p)) ++m.inserts;
                if (detail::isTonkori (*p, "fx.echo")) echo = true;
                if (dynamic_cast<te::AuxSendPlugin*> (p) != nullptr) ++m.sends;
            }
            if (echo && ! bus && ! midi) ++m.echoes;
            double covered = 0;
            for (auto* c : t->getClips())
            {
                covered += c->getPosition().getLength().inSeconds();
                if (auto* mc = dynamic_cast<te::MidiClip*> (c)) { ++m.midiClips; m.notes += mc->getSequence().getNumNotes(); }
                else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c)) { ++m.audioClips; files.addIfNotAlreadyThere (wc->getOriginalFile().getFullPathName()); }
            }
            if (! bus && ! midi && covered > 0.0 && std::abs (covered - m.seconds) < 0.001) ++m.filled;
            if (auto* vp = t->getVolumePlugin())
            {
                const int points = (vp->volParam != nullptr ? vp->volParam->getCurve().getNumPoints() : 0)
                                 + (vp->panParam != nullptr ? vp->panParam->getCurve().getNumPoints() : 0);
                if (points > 0) { ++m.automatedTracks; m.automationPoints += points; }
            }
        }
        m.markers = edit.getMarkerManager().getMarkers().size();
        m.materials = files.size();
        return m;
    }

    /** Makes the stress session in a new edit (its empty tracks are taken away first); its audio files go in `folder`
        (made if missing). */
    inline Made build (te::Edit& edit, const juce::File& folder, const Spec& spec = {})
    {
        Made made;
        const double total = spec.minutes * 60.0;
        // a new session comes with an empty track: the stress session starts without it
        for (auto* t : te::getAudioTracks (edit))
            if (t->getClips().isEmpty() && ! tonkori::groups::isGroup (*t) && ! tonkori::routing::isBus (*t)) edit.deleteTrack (t);
        folder.createDirectory();
        juce::Array<juce::File> materials;
        for (int k = 0; k < spec.materials; ++k)
        {
            const auto f = folder.getChildFile (juce::String ("Stress ") + detail::materialName (k) + ".wav");
            if (detail::writeMaterial (f, k, spec.clipSeconds, spec.rate)) materials.add (f);
        }
        made.materials = materials.size();
        if (materials.isEmpty()) return made;

        // the buses first, so the sends have somewhere to go
        juce::Array<te::AudioTrack*> buses;
        for (int b = 0; b < spec.buses; ++b)
            if (auto* bus = tonkori::routing::createBus (edit, (b % 2 == 0 ? "Reverb " : "Echo ") + juce::String (b / 2 + 1)))
            {
                detail::insert (edit, bus->pluginList, b % 2 == 0 ? "fx.reverb" : "fx.echo");
                buses.add (bus);
            }

        // the audio tracks
        juce::Array<te::AudioTrack*> audio;
        const int copies = juce::jmax (1, spec.audioTracks / materials.size());
        const int echoEvery = juce::jmax (1, spec.audioTracks / juce::jmax (1, spec.echoes));
        const int automateEvery = juce::jmax (1, spec.audioTracks / juce::jmax (1, spec.automated));
        int echoes = 0, automated = 0;
        for (int k = 0; k < spec.audioTracks; ++k)
        {
            auto all = te::getAllTracks (edit);
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, all.isEmpty() ? nullptr : all.getLast()), nullptr);
            if (t == nullptr) break;
            const int kind = k % materials.size(), copy = k / materials.size();
            const auto name = juce::String (detail::materialName (kind));
            t->setName (name + " " + juce::String (copy + 1));
            const auto& file = materials.getReference (kind);
            // the copies of a material start at different points of it, so they never play the same sample together
            const double shift = spec.clipSeconds * (copy % copies) / copies;
            int n = 0;
            if (shift > 0.0)
                t->insertWaveClip (name + " " + juce::String (++n), file,
                                   { { te::TimePosition(), te::TimePosition::fromSeconds (juce::jmin (shift, total)) }, te::TimeDuration::fromSeconds (spec.clipSeconds - shift) }, false);
            for (double at = shift; at < total - 1.0e-6; at += spec.clipSeconds)
                t->insertWaveClip (name + " " + juce::String (++n), file,
                                   { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (juce::jmin (at + spec.clipSeconds, total)) }, te::TimeDuration() }, false);
            detail::insert (edit, t->pluginList, "eq.parametric");
            detail::insert (edit, t->pluginList, "dyn.compressor");
            if (k % echoEvery == 0 && echoes < spec.echoes && detail::insert (edit, t->pluginList, "fx.echo") != nullptr) ++echoes;
            if (auto* vp = t->getVolumePlugin())
            {
                vp->setVolumeDb (-14.0f);
                vp->setPan ((float) (((k * 7) % 11) / 5.0 - 1.0) * 0.8f);
                if (k % automateEvery == 0 && automated < spec.automated && vp->volParam != nullptr && vp->panParam != nullptr)
                {
                    for (double at = 0.0; at <= total + 1.0e-6; at += 2.0)
                    {
                        const double w = juce::MathConstants<double>::twoPi * (at / 32.0 + k * 0.1);
                        vp->volParam->getCurve().addPoint (te::TimePosition::fromSeconds (at), te::decibelsToVolumeFaderPosition ((float) (-13.0 + 5.0 * std::sin (w))), 0.0f, nullptr);
                        vp->panParam->getCurve().addPoint (te::TimePosition::fromSeconds (at), (float) (0.5 * std::cos (w)), 0.0f, nullptr);
                    }
                    ++automated;
                }
            }
            if (! buses.isEmpty())
                tonkori::routing::addSend (*t, tonkori::routing::busNumberOf (*buses[k % buses.size()]), false, -12.0f);
            audio.add (t.get());
        }

        // the MIDI tracks: the engine's synthesizer, 8-bar clips (at 120 BPM)
        const double clipBeats = 32.0, beatSeconds = 0.5;
        for (int k = 0; k < spec.midiTracks; ++k)
        {
            auto all = te::getAllTracks (edit);
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, all.isEmpty() ? nullptr : all.getLast()), nullptr);
            if (t == nullptr) break;
            t->setName ("Synth " + juce::String (k + 1));
            if (auto p = edit.getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) t->pluginList.insertPlugin (p, 0, nullptr);
            detail::insert (edit, t->pluginList, "eq.parametric");
            if (auto* vp = t->getVolumePlugin()) vp->setVolumeDb (-24.0f);
            int n = 0;
            for (double at = 0.0; at < total - 1.0e-6; at += clipBeats * beatSeconds)
                if (auto mc = t->insertMIDIClip ("Synth " + juce::String (k + 1) + "." + juce::String (++n),
                                                 { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (juce::jmin (at + clipBeats * beatSeconds, total)) }, nullptr))
                {
                    auto& seq = mc->getSequence();
                    for (int i = 0; i < 32; ++i)
                        seq.addNote (48 + (k % 4) * 7 + (i * 5 + k) % 12, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (0.8), 70 + (i % 4) * 8, 0, nullptr);
                }
        }

        // the groups: 12 audio tracks each, played through the group
        const int perGroup = juce::jmax (1, audio.size() / juce::jmax (1, spec.groups));
        for (int g = 0; g < spec.groups; ++g)
        {
            juce::Array<te::AudioTrack*> members;
            for (int k = g * perGroup; k < juce::jmin (audio.size(), (g + 1) * perGroup); ++k) members.add (audio[k]);
            if (auto* group = tonkori::groups::group (edit, members, true)) group->setName ("Group " + juce::String (g + 1));
        }

        detail::insert (edit, edit.getMasterPluginList(), "dyn.limiter");
        for (int i = 0; i * 30.0 < total - 1.0e-6; ++i)
            if (auto* m = dynamic_cast<te::MarkerClip*> (edit.getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (i * 30.0), te::TimeDuration::fromSeconds (0.5), nullptr).get()))
                m->setName ("Section " + juce::String (i + 1));

        auto seen = count (edit);
        seen.materials = made.materials;
        return seen;
    }
}

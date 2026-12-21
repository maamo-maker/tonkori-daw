#pragma once

#include "stems/Separator.h"
#include "stems/Purify.h"
#include "midi/ConvertToMidi.h"
#include "model/Groups.h"
#include "model/Consolidate.h"

/*  Separate Stems (Live 12.3, RipX, Logic's Stem Splitter): an audio clip becomes its instruments, each on a new
    track right under the clip's track, inside a group with the clip's name, where the clip played. The clip
    itself is muted (one Undo brings everything back).

    - Fast: drums, bass, vocals, other. Best: drums, bass, vocals, guitar, piano, other (see Separator.h).
    - Purity (Purify.h) cleans what one stem took from another; what the gates take goes to a Residual track,
      so the stems and the Residual add up to the clip exactly.
    - Optionally each stem is also turned into MIDI, the way its instrument plays: drums as drums, bass and
      voice as a melody, guitar, piano and the rest as harmony; each on a MIDI track under its stem. */

namespace tonkori::stems
{
    struct SeparateOptions
    {
        Quality quality = Quality::fast;
        double purity = 0.6;
        bool residual = true;       // a Residual track (what neither the separator nor the gates gave a stem)
        bool toMidi = false;
    };

    /** The clip's audible audio, stereo (a mono file as both sides), at the file's rate. */
    struct ClipStereo
    {
        juce::AudioBuffer<float> audio;
        a2m::ClipAudio forMidi;     // its timing (start, speed), for the MIDI placement
    };

    inline bool readClipStereo (te::AudioClipBase& clip, ClipStereo& out)
    {
        auto file = clip.getAudioFile();
        auto& fm = clip.edit.engine.getAudioFileFormatManager().readFormatManager;
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file.getFile()));
        if (reader == nullptr) return false;
        const auto pos = clip.getPosition();
        auto& m = out.forMidi;
        m.sampleRate = reader->sampleRate;
        m.speed = juce::jmax (0.01, clip.getSpeedRatio());
        m.timelineStart = pos.getStart().inSeconds();
        const auto start = (juce::int64) (pos.getOffset().inSeconds() * m.speed * reader->sampleRate);
        const auto len = (juce::int64) (pos.getLength().inSeconds() * m.speed * reader->sampleRate);
        const auto n = (int) juce::jlimit<juce::int64> (0, reader->lengthInSamples - start, len);
        if (n <= 0) return false;
        juce::AudioBuffer<float> all ((int) reader->numChannels, n);
        reader->read (&all, 0, n, start, true, true);
        out.audio.setSize (2, n);
        for (int ch = 0; ch < 2; ++ch) out.audio.copyFrom (ch, 0, all, juce::jmin (ch, all.getNumChannels() - 1), 0, n);
        if (clip.getIsReversed()) out.audio.reverse (0, n);
        m.mono.setSize (1, n);
        m.mono.clear();
        m.mono.addFrom (0, 0, out.audio, 0, 0, n, 0.5f);
        m.mono.addFrom (0, 0, out.audio, 1, 0, n, 0.5f);
        return true;
    }

    /** Samples that are not numbers (NaN, infinity) in a buffer: one in a stem would silence or wreck the mix it plays
        into, and its MIDI would be noise. */
    inline int nonFinite (const juce::AudioBuffer<float>& b)
    {
        int n = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const auto* d = b.getReadPointer (ch);
            for (int k = 0; k < b.getNumSamples(); ++k) n += std::isfinite (d[k]) ? 0 : 1;
        }
        return n;
    }

    /** How a stem's instrument plays, for MIDI: drums, a melody (one voice), or harmony. */
    inline a2m::Kind midiKindFor (const juce::String& stem)
    {
        const auto s = stem.toLowerCase();
        if (s.contains ("drum")) return a2m::Kind::drums;
        if (s.contains ("bass") || s.contains ("vocal")) return a2m::Kind::melody;
        return a2m::Kind::harmony;
    }

    /** What the work makes: the stems (and Residual), at the clip's rate, and each stem's MIDI if asked. */
    struct Separated
    {
        juce::StringArray names;
        std::vector<juce::AudioBuffer<float>> audio;
        std::vector<std::vector<a2m::Event>> midi;
        double sampleRate = 48000.0;
        juce::String error;
        bool cancelled = false;
    };

    /** The work itself (a background thread): separate, purify, and convert to MIDI. `progress` returns false to cancel. */
    inline Separated separateClip (const ClipStereo& clip, const SeparateOptions& o, const juce::File& models,
                                   std::function<bool (double, const juce::String&)> progress)
    {
        Separated out;
        out.sampleRate = clip.forMidi.sampleRate;
        auto step = [&] (double p, const juce::String& what) { return ! progress || progress (p, what); };
        // samples that are not numbers make stems that are not numbers either: nothing is separated or placed, and the
        // reason is said (Build 70: on the build Mac the robot's stems came out as NaN, and their MIDI as 315 false hits)
        if (const int bad = nonFinite (clip.audio); bad > 0)
        {
            out.error = "The clip has " + juce::String (bad) + " samples that are not numbers: nothing was separated.";
            return out;
        }
        const double midiShare = o.toMidi ? 0.15 : 0.0, purifyShare = o.purity > 0 ? 0.12 : 0.02;
        const double sepShare = 1.0 - midiShare - purifyShare;
        auto r = separate (clip.audio, clip.forMidi.sampleRate, o.quality, models,
                           [&] (double p) { return step (p * sepShare, "Separating (" + juce::String (o.quality == Quality::best ? "Best" : "Fast") + ")"); });
        if (r.cancelled) { out.cancelled = true; return out; }
        if (r.error.isNotEmpty()) { out.error = r.error; return out; }

        juce::AudioBuffer<float> residual;
        purify::Options po;
        po.purity = o.purity;
        if (! purify::process (clip.audio, r.audio, r.names, clip.forMidi.sampleRate, po, residual,
                               [&] (double p) { return step (sepShare + p * purifyShare, "Cleaning the stems"); }))
        {
            out.cancelled = true;
            return out;
        }
        out.names = r.names;
        out.audio = std::move (r.audio);
        if (o.residual) { out.names.add ("Residual"); out.audio.push_back (std::move (residual)); }
        for (size_t i = 0; i < out.audio.size(); ++i)
            if (const int bad = nonFinite (out.audio[i]); bad > 0)
            {
                out.error = "The " + out.names[(int) i] + " stem came out with " + juce::String (bad)
                          + " samples that are not numbers: nothing was placed.";
                out.audio.clear();
                out.names.clear();
                return out;
            }

        out.midi.resize (out.audio.size());
        auto energy = [] (const juce::AudioBuffer<float>& b)
        {
            double e = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int k = 0; k < b.getNumSamples(); ++k) e += (double) b.getSample (ch, k) * b.getSample (ch, k);
            return e;
        };
        const double mixEnergy = energy (clip.audio);
        if (o.toMidi)
            for (size_t i = 0; i < out.audio.size(); ++i)
            {
                if (out.names[(int) i] == "Residual") continue;
                // a stem with next to nothing in it (30 dB under the clip) has no part to write down: its bleed would
                // only make false notes
                if (energy (out.audio[i]) <= mixEnergy * 1.0e-3) continue;     // a silent clip's silent stems too
                if (! step (sepShare + purifyShare + midiShare * (double) i / (double) out.audio.size(), "Converting " + out.names[(int) i] + " to MIDI"))
                {
                    out.cancelled = true;
                    return out;
                }
                const auto& a = out.audio[i];
                juce::AudioBuffer<float> mono (1, a.getNumSamples());
                mono.clear();
                mono.addFrom (0, 0, a, 0, 0, a.getNumSamples(), 0.5f);
                mono.addFrom (0, 0, a, 1, 0, a.getNumSamples(), 0.5f);
                out.midi[i] = a2m::convert (midiKindFor (out.names[(int) i]), mono.getReadPointer (0), mono.getNumSamples(), out.sampleRate);
            }
        step (1.0, "Done");
        return out;
    }

    /** A file name that is free in the folder: "Name.wav", else "Name 2.wav" ... */
    inline juce::File freeFile (const juce::File& folder, const juce::String& name)
    {
        const auto clean = juce::File::createLegalFileName (name);
        auto f = folder.getChildFile (clean + ".wav");
        for (int k = 2; f.exists(); ++k) f = folder.getChildFile (clean + " " + juce::String (k) + ".wav");
        return f;
    }

    inline bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
    {
        juce::WavAudioFormat wav;
        auto os = f.createOutputStream();
        if (os == nullptr) return false;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), 32, {}, 0));
        if (w == nullptr) return false;
        os.release();
        return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    struct Placed
    {
        te::AudioTrack* group = nullptr;
        juce::Array<te::AudioTrack*> stemTracks, midiTracks;
        int notes = 0;
        juce::String error;
    };

    /** Puts the work in the session (inside the caller's undo transaction): the stem files in "Audio Files", a
        track per stem right under the clip's track, each with a clip where the clip played (same length, gain
        and fades), MIDI tracks under their stems, all inside a group named after the clip; the clip muted. */
    inline Placed place (te::AudioClipBase& clip, const ClipStereo& source, const Separated& s)
    {
        Placed p;
        auto& edit = clip.edit;
        auto* srcTrack = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        if (srcTrack == nullptr) { p.error = "the clip is not on an audio track"; return p; }
        const auto folder = consolidate::audioFolder (edit);
        const auto pos = clip.getPosition();
        te::Track* after = srcTrack;
        for (size_t i = 0; i < s.audio.size(); ++i)
        {
            const auto name = clip.getName() + " - " + s.names[(int) i];
            const auto file = freeFile (folder, name);
            if (! writeWav (file, s.audio[i], s.sampleRate)) { p.error = "could not write " + file.getFullPathName(); return p; }
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (srcTrack->getParentTrack(), after), nullptr);
            if (t == nullptr) { p.error = "could not make a track"; return p; }
            t->setName (srcTrack->getName() + " - " + s.names[(int) i]);
            auto c = t->insertWaveClip (name, file, { { pos.getStart(), pos.getEnd() }, te::TimeDuration() }, false);
            if (c != nullptr)
            {
                c->setGainDB (clip.getGainDB());
                c->setFadeIn (clip.getFadeIn());
                c->setFadeOut (clip.getFadeOut());
                if (std::abs (source.forMidi.speed - 1.0) > 1.0e-9) c->setSpeedRatio (source.forMidi.speed);
            }
            p.stemTracks.add (t.get());
            after = t.get();
            if (c != nullptr && ! s.midi.empty() && ! s.midi[i].empty())
            {
                a2m::ClipAudio at = source.forMidi;
                if (auto* mc = a2m::apply (*c, midiKindFor (s.names[(int) i]), s.midi[i], at, nullptr, t->getName() + " MIDI"))
                {
                    p.notes += (int) s.midi[i].size();
                    if (auto* mt = dynamic_cast<te::AudioTrack*> (mc->getTrack())) { p.midiTracks.add (mt); after = mt; }
                }
            }
        }
        // one group for them all, named after the clip; the clip no longer plays on its own
        juce::Array<te::AudioTrack*> all (p.stemTracks);
        all.addArray (p.midiTracks);
        if ((p.group = groups::group (edit, all)) != nullptr) p.group->setName (clip.getName() + " stems");
        clip.setMuted (true);
        return p;
    }
}

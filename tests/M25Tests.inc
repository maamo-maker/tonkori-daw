// Included by EngineSelfTest.cpp. Build 41: Remove Silence (brief 4.4).
//   - the sounds in a file are found where they are: a gap shorter than the minimum stays,
//     each sound keeps its padding
//   - a clip is cut to its sounds without touching the file: positions, offsets, fades
//   - one Undo brings the clip back; Close the gaps packs the pieces
//   - stretched clips are left alone; a cancelled search changes nothing; five presets

#include "model/Silence.h"

namespace silencetest
{
    namespace sl = tonkori::silence;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // 4.5 s: sound at 1.0-1.5, 1.7-2.0 and 3.5-4.5 (-20 dBFS), a noise floor at -70 between
        const double rate = 48000.0;
        auto file = dir.getChildFile ("silences.wav"); file.deleteFile();
        {
            juce::AudioBuffer<float> b (2, (int) (rate * 4.5));
            juce::Random rng (48);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / rate;
                const bool on = (t >= 1.0 && t < 1.5) || (t >= 1.7 && t < 2.0) || t >= 3.5;
                const float v = (on ? 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * t) : 0.0f) + 0.0003f * (rng.nextFloat() - 0.5f);
                b.setSample (0, i, v); b.setSample (1, i, v);
            }
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), rate, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        sl::Options o; o.thresholdDb = -45; o.minSilenceMs = 300; o.prePadMs = 20; o.postPadMs = 100; o.fadeMs = 8;
        auto near = [] (double a, double b) { return std::abs (a - b) < 0.007; };

        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            const auto s = sl::soundIn (*reader, { 0.0, 4.5 }, o);
            check (s.size() == 2 && near (s[0].getStart(), 0.98) && near (s[0].getEnd(), 2.10) && near (s[1].getStart(), 3.48) && near (s[1].getEnd(), 4.5),
                   "Remove Silence: two sounds found, 0.98 to 2.10 s and 3.48 s to the end: the 200 ms gap inside the first stays, each keeps 20 ms before and 100 ms after"
                       + (s.size() == 2 ? juce::String() : " (found " + juce::String ((int) s.size()) + ")"));
            auto tight = o; tight.minSilenceMs = 100;
            check (sl::soundIn (*reader, { 0.0, 4.5 }, tight).size() == 3, "Remove Silence: with a 100 ms minimum the 200 ms gap is silence too (three sounds)");
        }

        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("silence.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*edit).save (true, true, false);          // so the clip's file resolves beside it
        auto* track = te::getAudioTracks (*edit).getFirst();
        auto place = [&]
        {
            for (auto* c : track->getClips()) c->removeFromParent();
            auto clip = track->insertWaveClip ("S", file, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (14.0) }, te::TimeDuration::fromSeconds (0.5) }, false);
            edit->getUndoManager().clearUndoHistory();
            return clip.get();
        };
        auto list = [&]
        {
            juce::String s;
            for (auto* c : track->getClips()) s << juce::String (c->getPosition().getStart().inSeconds(), 2) << "-" << juce::String (c->getPosition().getEnd().inSeconds(), 2) << "@" << juce::String (c->getPosition().getOffset().inSeconds(), 2) << " ";
            return s.trim();
        };

        // the clip plays the file from 0.5 s, at 10 s on the timeline
        {
            auto* clip = place();
            const auto modified = file.getLastModificationTime(); const auto size = file.getSize();
            edit->getUndoManager().beginNewTransaction ("Remove Silence");
            sl::Outcome out;
            sl::cut (*clip, o, out);
            auto clips = track->getClips();
            bool ok = out.pieces == 2 && clips.size() == 2 && near (out.removedSeconds, 4.0 - 1.12 - 1.02);
            if (clips.size() == 2)
            {
                auto* a = dynamic_cast<te::AudioClipBase*> (clips[0]); auto* b = dynamic_cast<te::AudioClipBase*> (clips[1]);
                ok = ok && near (a->getPosition().getStart().inSeconds(), 10.48) && near (a->getPosition().getEnd().inSeconds(), 11.60) && near (a->getPosition().getOffset().inSeconds(), 0.98)
                        && near (b->getPosition().getStart().inSeconds(), 12.98) && near (b->getPosition().getEnd().inSeconds(), 14.0) && near (b->getPosition().getOffset().inSeconds(), 3.48)
                        && near (a->getFadeIn().inSeconds(), 0.008) && near (a->getFadeOut().inSeconds(), 0.008) && near (b->getFadeIn().inSeconds(), 0.008) && b->getFadeOut().inSeconds() < 0.0005;
            }
            check (ok && file.getLastModificationTime() == modified && file.getSize() == size,
                   "Remove Silence: the clip becomes two on the same file, each where its sound was, with 8 ms fades at the cuts; the file is untouched (" + list() + ")");
            edit->getUndoManager().undo();
            check (track->getClips().size() == 1 && list() == "10.00-14.00@0.50", "Remove Silence: one Undo brings the clip back (" + list() + ")");
        }
        {
            auto* clip = place();
            auto packed = o; packed.closeGaps = true;
            sl::Outcome out;
            sl::cut (*clip, packed, out);
            auto clips = track->getClips();
            check (clips.size() == 2 && near (clips[0]->getPosition().getStart().inSeconds(), 10.0) && near (clips[1]->getPosition().getStart().inSeconds(), clips[0]->getPosition().getEnd().inSeconds())
                       && near (clips[1]->getPosition().getEnd().inSeconds(), 10.0 + 1.12 + 1.02),
                   "Remove Silence: Close the gaps slides the pieces together from the clip's start (" + list() + ")");
        }
        {
            auto* clip = place();
            sl::Outcome stopped;
            sl::cut (*clip, o, stopped, [] (double) { return false; });
            const bool untouched = stopped.stopped && list() == "10.00-14.00@0.50";
            clip->setSpeedRatio (0.5);
            sl::Outcome skipped;
            const auto before = list();
            sl::cut (*clip, o, skipped);
            check (untouched && skipped.skipped == 1 && skipped.pieces == 0 && list() == before, "Remove Silence: a cancelled search changes nothing; a stretched clip is left alone");
        }
        {
            auto* clip = place();
            auto none = o; none.thresholdDb = 0.0;
            sl::Outcome out;
            sl::cut (*clip, none, out);
            juce::StringArray names;
            for (auto& p : sl::presets()) names.add (p.name);
            check (track->getClips().isEmpty() && out.pieces == 0 && names.joinIntoString (", ") == "Vocals, Dialogue, Podcast, Instruments, Sound effects",
                   "Remove Silence: a clip that is all silence goes; the presets are " + names.joinIntoString (", "));
        }
    }
}

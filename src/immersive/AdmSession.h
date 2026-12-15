#pragma once
// Tonkori Immersive, phase 7 (Build 55, lane C): ADM BW64 to and from the session's scene.
//
// Export writes each bed and object track's own audio (its clips as placed: position, offset, clip gain and fades;
// no plug-ins and no fader, which belong to the render) with the scene's metadata. Import puts each bed and object
// on a track of its own, its audio written beside the session in Audio Files, and makes it a bed or an object in the
// scene. An object's movement over time is its Object plug-in's X, Y, Z (and Size) lanes (lane D, AdmMotion.h): an
// import writes them from its blocks, an export writes them back one block per segment. Its blocks are also kept in a
// child of the scene's object (TKADMMOTION): while the lanes are still those the import wrote, the export writes those
// blocks, so an imported file exports again unchanged. Its first block is the object's metadata. A bed whose layout
// is not a preset keeps its layout as a child of the bed.

#include <JuceHeader.h>
#include "Adm.h"
#include "AdmMotion.h"                 // lane D: an object's movement as its Object plug-in's lanes
#include "../model/ClipFades.h"
#include "../model/Consolidate.h"

namespace tonkori::immersive::adm
{
    inline const juce::Identifier motionType ("TKADMMOTION"), motionBlockType ("TKADMBLOCK");

    /** A track's clips as they are placed (position, offset, clip gain, fades), summed, at `rate`, from time 0. */
    inline juce::AudioBuffer<float> trackAudio (te::AudioTrack& t, int channels, double rate, juce::int64 frames, juce::StringArray& remarks)
    {
        juce::AudioBuffer<float> out (std::max (1, channels), (int) frames);
        out.clear();
        auto& fm = t.edit.engine.getAudioFileFormatManager().readFormatManager;
        for (auto* c : t.getClips())
        {
            auto* ac = dynamic_cast<te::AudioClipBase*> (c);
            if (ac == nullptr || ac->isMuted()) continue;
            const auto file = ac->getAudioFile().getFile();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr) { remarks.add (t.getName() + ": " + file.getFileName() + " cannot be read"); continue; }
            if (std::abs (ac->getSpeedRatio() - 1.0) > 1e-9 || ac->getAutoTempo() || ac->getWarpTime() || ac->getIsReversed() || ac->isLooping())
                remarks.add (t.getName() + ": " + ac->getName() + " plays stretched, looped or reversed; its audio is written as recorded");
            const auto pos = ac->getPosition();
            const double start = pos.getStart().inSeconds(), end = pos.getEnd().inSeconds(), offset = pos.getOffset().inSeconds();
            const double gain = juce::Decibels::decibelsToGain ((double) ac->getGainDB());
            const auto fin = tonkori::fades::effective (*ac, true), fout = tonkori::fades::effective (*ac, false);
            const double ratio = reader->sampleRate / rate;
            const auto first = (juce::int64) std::llround (start * rate), last = std::min (frames, (juce::int64) std::llround (end * rate));
            if (last <= first) continue;
            const auto n = (int) (last - first);
            const auto srcStart = (juce::int64) std::llround (offset * reader->sampleRate);
            const int srcLen = (int) std::ceil (n * ratio) + 4;
            juce::AudioBuffer<float> src ((int) reader->numChannels, srcLen);
            src.clear();
            reader->read (&src, 0, srcLen, srcStart, true, true);
            juce::AudioBuffer<float> at ((int) reader->numChannels, n);
            if (std::abs (ratio - 1.0) < 1e-12) for (int ch = 0; ch < at.getNumChannels(); ++ch) at.copyFrom (ch, 0, src, ch, 0, n);
            else
                for (int ch = 0; ch < at.getNumChannels(); ++ch)
                {
                    juce::LagrangeInterpolator li;
                    li.process (ratio, src.getReadPointer (ch), at.getWritePointer (ch), n, srcLen, 0);
                }
            for (int i = 0; i < n; ++i)
            {
                const double tc = (double) i / rate, left = (double) (n - i) / rate;
                double g = gain;
                if (fin.first.inSeconds() > 0 && tc < fin.first.inSeconds()) g *= fin.second.gainAt (tc / fin.first.inSeconds());
                if (fout.first.inSeconds() > 0 && left < fout.first.inSeconds()) g *= fout.second.gainAt (left / fout.first.inSeconds());
                for (int ch = 0; ch < out.getNumChannels(); ++ch)
                {
                    float v;
                    if (at.getNumChannels() == out.getNumChannels()) v = at.getSample (ch, i);
                    else if (out.getNumChannels() == 1) { v = 0; for (int s = 0; s < at.getNumChannels(); ++s) v += at.getSample (s, i); v /= (float) at.getNumChannels(); }
                    else v = ch < at.getNumChannels() ? at.getSample (ch, i) : 0.0f;
                    out.addSample (ch, (int) first + i, (float) (v * g));
                }
            }
        }
        return out;
    }

    inline te::AudioTrack* trackFor (te::Edit& edit, const juce::var& id)
    {
        const auto want = te::EditItemID::fromVar (id);
        for (auto* t : te::getAudioTracks (edit)) if (t->itemID == want) return t;
        return nullptr;
    }

    /** The scene's beds and objects, and their tracks' audio, as an ADM document. */
    inline bool fromScene (te::Edit& edit, double rate, Document& d, juce::AudioBuffer<float>& audio, Report& report)
    {
        report = {};
        d = {};
        d.sampleRate = rate;
        d.programme = edit.getName().isNotEmpty() ? edit.getName() : juce::String ("Tonkori Immersive");
        const double length = std::max (edit.getLength().inSeconds(), 1.0 / rate);
        const auto frames = (juce::int64) std::ceil (length * rate);
        std::vector<std::pair<te::AudioTrack*, int>> sources;                  // track, channels
        int next = 0;
        for (auto& b : scene::beds (edit))
        {
            auto* t = trackFor (edit, b[trackProp]);
            if (t == nullptr) continue;
            Bed bed;
            bed.name = t->getName();
            const auto id = b[layoutProp].toString();
            if (isPreset (id)) bed.layout = preset (id);
            else if (auto l = b.getChildWithName (layoutType); l.isValid()) bed.layout = Layout::fromState (l);
            else { report.remarks.add (bed.name + ": its layout '" + id + "' is unknown, so it was left out"); continue; }
            for (int i = 0; i < bed.layout.channels(); ++i) bed.tracks.push_back (next++);
            sources.push_back ({ t, bed.layout.channels() });
            d.beds.push_back (bed);
        }
        for (auto& o : scene::objects (edit))
        {
            auto* t = trackFor (edit, o[trackProp]);
            if (t == nullptr) continue;
            Object obj;
            obj.name = t->getName();
            obj.track = next++;
            // lane D: the movement is the Object plug-in's lanes, one block per segment; while they are still those an
            // import wrote, the object's own blocks, as the file had them
            const auto kept = motion::keptBlocks (o, motionType);
            const auto meta = scene::readMeta (o);
            auto* plug = engine::rendererOn<engine::ObjectPlugin> (*t);
            if (plug != nullptr && motion::hasLanes (*plug) && (kept.empty() || ! motion::lanesAre (*plug, motion::fromBlocks (kept))))
                obj.blocks = motion::toBlocks (*plug, meta, kept, rate);
            else if (! kept.empty())
                obj.blocks = kept;
            else
            {
                Block b;
                b.rtime = 0;
                b.duration = length;
                b.meta = meta;
                // a plug-in moved since (the panner, without lanes): where it is now, beyond the parameters' float rounding
                if (plug != nullptr && plug->xParam != nullptr)
                {
                    const motion::Xyz now { plug->xParam->getCurrentValue(), plug->yParam->getCurrentValue(), plug->zParam->getCurrentValue() };
                    const auto was = motion::toXyz (meta.position);
                    if (std::abs (now.x - was.x) > 1e-6 || std::abs (now.y - was.y) > 1e-6 || std::abs (now.z - was.z) > 1e-6)
                        b.meta.position = motion::fromXyz (now, meta.position.cartesian);
                }
                obj.blocks.push_back (b);
            }
            sources.push_back ({ t, 1 });
            d.objects.push_back (obj);
        }
        if (d.beds.empty() && d.objects.empty()) { report.error = "this session has no Tonkori Immersive beds or objects"; return false; }
        audio.setSize (next, (int) frames);
        audio.clear();
        int ch = 0;
        for (auto& [t, n] : sources)
        {
            const auto a = trackAudio (*t, n, rate, frames, report.remarks);
            for (int c = 0; c < n; ++c) audio.copyFrom (ch + c, 0, a, c, 0, (int) frames);
            ch += n;
        }
        report.beds = (int) d.beds.size();
        report.objects = (int) d.objects.size();
        for (auto& o : d.objects) report.blocks += (int) o.blocks.size();
        report.tracks = next;
        report.ok = true;
        return true;
    }

    /** The document as tracks after the last track, from `at`, each with its audio in `folder` and its place in the scene.
        The caller opens the undo transaction. Returns the tracks made. */
    inline int toScene (te::Edit& edit, const Document& d, const juce::AudioBuffer<float>& audio, const juce::File& folder, const juce::String& stem,
                        te::TimePosition at, Report& report)
    {
        auto* um = &edit.getUndoManager();
        folder.createDirectory();
        int made = 0;
        auto writeWav = [&] (const juce::String& name, const std::vector<int>& tracks) -> juce::File
        {
            auto f = folder.getNonexistentChildFile (juce::File::createLegalFileName (stem + " - " + name), ".wav", false);
            juce::AudioBuffer<float> b ((int) tracks.size(), audio.getNumSamples());
            for (size_t i = 0; i < tracks.size(); ++i)
                if (tracks[i] < audio.getNumChannels()) b.copyFrom ((int) i, 0, audio, tracks[i], 0, audio.getNumSamples());
                else b.clear ((int) i, 0, audio.getNumSamples());
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
            juce::WavAudioFormat wav;
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (d.sampleRate).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
            if (w == nullptr || ! w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples())) return {};
            return f;
        };
        auto newTrack = [&] (const juce::String& name, const juce::File& f) -> te::AudioTrack*
        {
            auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), nullptr);
            if (track == nullptr) return nullptr;
            track->setName (name);
            const auto len = te::TimeDuration::fromSeconds ((double) audio.getNumSamples() / d.sampleRate);
            if (track->insertWaveClip (name, f, { { at, at + len }, te::TimeDuration() }, false) == nullptr) return nullptr;
            return track.get();
        };
        for (auto& b : d.beds)
        {
            const auto f = writeWav (b.name, b.tracks);
            if (f == juce::File()) { report.remarks.add (b.name + ": its audio could not be written"); continue; }
            auto* t = newTrack (b.name, f);
            if (t == nullptr) continue;
            const bool known = isPreset (b.layout.id) && preset (b.layout.id) == b.layout;
            auto bed = scene::addBed (edit, t->itemID, known ? b.layout.id : juce::String ("custom"), um);
            if (! known) bed.appendChild (b.layout.toState(), um);
            ++made;
        }
        for (auto& o : d.objects)
        {
            const auto f = writeWav (o.name, { o.track });
            if (f == juce::File()) { report.remarks.add (o.name + ": its audio could not be written"); continue; }
            auto* t = newTrack (o.name, f);
            if (t == nullptr) continue;
            // lane D: an object that plays (the Object plug-in last on its track, its output to the speaker bus), at its
            // first position, its blocks its X, Y, Z (and Size) lanes
            const auto firstMeta = o.blocks.empty() ? ObjectMeta() : o.blocks.front().meta;
            engine::registerTypes (edit.engine);
            auto* plug = engine::makeObject (edit, *t, firstMeta, um);
            auto node = scene::findFor (edit, t->itemID);
            if (! node.isValid()) node = scene::addObject (edit, t->itemID, firstMeta, um);
            if (plug != nullptr && plug->xParam != nullptr)
            {
                const auto at = motion::toXyz (firstMeta.position);
                plug->xParam->setParameter ((float) at.x, juce::dontSendNotification);
                plug->yParam->setParameter ((float) at.y, juce::dontSendNotification);
                plug->zParam->setParameter ((float) at.z, juce::dontSendNotification);
            }
            if (o.blocks.size() > 1 || (o.blocks.size() == 1 && o.blocks.front().rtime > 0))
            {
                if (plug != nullptr) motion::write (*plug, motion::fromBlocks (o.blocks), um);
                juce::ValueTree motion (motionType);
                for (auto& b : o.blocks)
                {
                    juce::ValueTree mb (motionBlockType);
                    mb.setProperty ("rtime", b.rtime, nullptr);
                    mb.setProperty ("duration", b.duration, nullptr);
                    mb.setProperty ("jump", b.jump, nullptr);
                    mb.setProperty ("interpolationLength", b.interpolationLength, nullptr);
                    scene::writeMeta (mb, b.meta, nullptr);
                    motion.appendChild (mb, nullptr);
                }
                node.appendChild (motion, um);
            }
            ++made;
        }
        report.beds = (int) d.beds.size();
        report.objects = (int) d.objects.size();
        report.tracks = made;
        report.ok = true;
        return made;
    }
}

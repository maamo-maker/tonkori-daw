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
#include "util/AudioPull.h"

namespace tonkori::immersive::adm
{
    inline const juce::Identifier motionType ("TKADMMOTION"), motionBlockType ("TKADMBLOCK");

    /** A track's clips as they are placed (position, offset, clip gain, fades), summed, at `rate`, from time 0. What is needed of
        the session is gathered here (message thread); the audio is then read forwards, a stretch at a time, on any thread. */
    inline AudioPull trackPull (te::AudioTrack& t, int channels, double rate, juce::int64 frames, juce::StringArray& remarks)
    {
        struct Placed
        {
            AudioPull audio;
            juce::int64 first = 0, last = 0;
            double gain = 1.0, fadeIn = 0.0, fadeOut = 0.0;
            std::function<double (double)> in, out;
        };
        auto clips = std::make_shared<std::vector<Placed>>();
        auto& fm = t.edit.engine.getAudioFileFormatManager().readFormatManager;
        for (auto* c : t.getClips())
        {
            auto* ac = dynamic_cast<te::AudioClipBase*> (c);
            if (ac == nullptr || ac->isMuted()) continue;
            const auto file = ac->getAudioFile().getFile();
            std::shared_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr) { remarks.add (t.getName() + ": " + file.getFileName() + " cannot be read"); continue; }
            if (std::abs (ac->getSpeedRatio() - 1.0) > 1e-9 || ac->getAutoTempo() || ac->getWarpTime() || ac->getIsReversed() || ac->isLooping())
                remarks.add (t.getName() + ": " + ac->getName() + " plays stretched, looped or reversed; its audio is written as recorded");
            const auto pos = ac->getPosition();
            const double start = pos.getStart().inSeconds(), end = pos.getEnd().inSeconds(), offset = pos.getOffset().inSeconds();
            const auto fin = tonkori::fades::effective (*ac, true), fout = tonkori::fades::effective (*ac, false);
            Placed p;
            p.gain = juce::Decibels::decibelsToGain ((double) ac->getGainDB());
            p.first = (juce::int64) std::llround (start * rate);
            p.last = std::min (frames, (juce::int64) std::llround (end * rate));
            if (p.last <= p.first) continue;
            p.fadeIn = fin.first.inSeconds(); p.fadeOut = fout.first.inSeconds();
            p.in = [f = fin.second] (double x) { return f.gainAt (x); };
            p.out = [f = fout.second] (double x) { return f.gainAt (x); };
            auto whole = AudioPull::of (reader);
            const auto srcStart = (juce::int64) std::llround (offset * reader->sampleRate);
            p.audio = whole;
            p.audio.length = juce::jmax ((juce::int64) 0, whole.length - srcStart);
            p.audio.read = [whole, srcStart] (juce::int64 at, int n, juce::AudioBuffer<float>& to) { return whole.read (srcStart + at, n, to); };
            if (std::abs (reader->sampleRate / rate - 1.0) >= 1e-12) p.audio = RateReader<juce::LagrangeInterpolator>::pull (p.audio, rate);
            clips->push_back (std::move (p));
        }
        const int outs = std::max (1, channels);
        return { outs, frames, rate, [clips, outs, rate, at = juce::AudioBuffer<float>()] (juce::int64 from, int count, juce::AudioBuffer<float>& out) mutable
        {
            out.clear (0, count);
            for (auto& p : *clips)
            {
                const auto a = juce::jmax (from, p.first), z = juce::jmin (from + count, p.last);
                if (z <= a) continue;
                const int k = (int) (z - a), ins = p.audio.channels;
                at.setSize (ins, k, false, false, true);
                if (! p.audio.read (a - p.first, k, at)) return false;
                const auto n = p.last - p.first;
                for (int j = 0; j < k; ++j)
                {
                    const auto i = a - p.first + j;
                    const double tc = (double) i / rate, left = (double) (n - i) / rate;
                    double g = p.gain;
                    if (p.fadeIn > 0 && tc < p.fadeIn) g *= p.in (tc / p.fadeIn);
                    if (p.fadeOut > 0 && left < p.fadeOut) g *= p.out (left / p.fadeOut);
                    for (int ch = 0; ch < outs; ++ch)
                    {
                        float v;
                        if (ins == outs) v = at.getSample (ch, j);
                        else if (outs == 1) { v = 0; for (int q = 0; q < ins; ++q) v += at.getSample (q, j); v /= (float) ins; }
                        else v = ch < ins ? at.getSample (ch, j) : 0.0f;
                        out.addSample (ch, (int) (a - from) + j, (float) (v * g));
                    }
                }
            }
            return true;
        } };
    }

    inline te::AudioTrack* trackFor (te::Edit& edit, const juce::var& id)
    {
        const auto want = te::EditItemID::fromVar (id);
        for (auto* t : te::getAudioTracks (edit)) if (t->itemID == want) return t;
        return nullptr;
    }

    /** The scene's beds and objects, and their tracks' audio (read forwards, a stretch at a time), as an ADM document. */
    inline bool fromScene (te::Edit& edit, double rate, Document& d, AudioPull& audio, Report& report)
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
        auto tracks = std::make_shared<std::vector<AudioPull>>();
        for (auto& [t, n] : sources) tracks->push_back (trackPull (*t, n, rate, frames, report.remarks));
        audio = { next, frames, rate, [tracks] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
        {
            int ch = 0;
            for (auto& t : *tracks)
            {
                juce::AudioBuffer<float> its (to.getArrayOfWritePointers() + ch, t.channels, n);
                if (! t.read (start, n, its)) return false;
                ch += t.channels;
            }
            return true;
        } };
        report.beds = (int) d.beds.size();
        report.objects = (int) d.objects.size();
        for (auto& o : d.objects) report.blocks += (int) o.blocks.size();
        report.tracks = next;
        report.ok = true;
        return true;
    }

    /** The same with the audio in memory. */
    inline bool fromScene (te::Edit& edit, double rate, Document& d, juce::AudioBuffer<float>& audio, Report& report)
    {
        AudioPull pull;
        if (! fromScene (edit, rate, d, pull, report)) return false;
        audio.setSize (pull.channels, (int) pull.length);
        return pull.read (0, (int) pull.length, audio);
    }

    /** The files of a document's beds and objects, beside the session: written in one pass through its audio, however many there
        are. Any thread. */
    struct SceneFiles
    {
        std::vector<juce::File> beds, objects;              // no file: it could not be written
        juce::int64 length = 0;
        bool cancelled = false;
    };

    inline SceneFiles writeSceneFiles (const Document& d, const AudioPull& audio, const juce::File& folder, const juce::String& stem, const std::function<bool (double)>& progress = {})
    {
        struct Out { juce::File file; std::vector<int> tracks; std::unique_ptr<juce::AudioFormatWriter> writer; juce::AudioBuffer<float> own; };
        folder.createDirectory();
        std::vector<Out> outs;
        const auto begin = [&] (const juce::String& name, std::vector<int> tracks)
        {
            Out o;
            o.file = folder.getNonexistentChildFile (juce::File::createLegalFileName (stem + " - " + name), ".wav", false);
            o.tracks = std::move (tracks);
            auto file = std::make_unique<juce::FileOutputStream> (o.file, 1 << 16);
            if (file->openedOk())
            {
                std::unique_ptr<juce::OutputStream> os = std::move (file);
                juce::WavAudioFormat wav;
                o.writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (d.sampleRate).withNumChannels ((int) o.tracks.size()).withBitsPerSample (24));
            }
            outs.push_back (std::move (o));
        };
        for (auto& b : d.beds) begin (b.name, b.tracks);
        for (auto& o : d.objects) begin (o.name, { o.track });
        bool failed = false;
        const bool whole = audio.each ([&] (const juce::AudioBuffer<float>& b, juce::int64, int n)
        {
            for (auto& o : outs)
            {
                if (o.writer == nullptr) continue;
                o.own.setSize ((int) o.tracks.size(), n, false, false, true);
                for (size_t i = 0; i < o.tracks.size(); ++i)
                    if (o.tracks[i] < audio.channels) o.own.copyFrom ((int) i, 0, b, o.tracks[i], 0, n);
                    else o.own.clear ((int) i, 0, n);
                if (! o.writer->writeFromAudioSampleBuffer (o.own, 0, n)) o.writer = nullptr;
            }
            return true;
        }, progress, &failed);
        SceneFiles r;
        r.length = audio.length;
        r.cancelled = ! whole && ! failed;
        for (size_t i = 0; i < outs.size(); ++i)
        {
            auto& o = outs[i];
            const bool good = whole && o.writer != nullptr && o.writer->flush();
            o.writer = nullptr;
            if (! good) { o.file.deleteFile(); o.file = juce::File(); }
            (i < d.beds.size() ? r.beds : r.objects).push_back (o.file);
        }
        return r;
    }

    /** The document as tracks after the last track, from `at`, each with its file and its place in the scene. The caller opens
        the undo transaction. Returns the tracks made. */
    inline int toScene (te::Edit& edit, const Document& d, const SceneFiles& files, te::TimePosition at, Report& report)
    {
        auto* um = &edit.getUndoManager();
        int made = 0;
        auto newTrack = [&] (const juce::String& name, const juce::File& f) -> te::AudioTrack*
        {
            auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (edit).getLast()), nullptr);
            if (track == nullptr) return nullptr;
            track->setName (name);
            const auto len = te::TimeDuration::fromSeconds ((double) files.length / d.sampleRate);
            if (track->insertWaveClip (name, f, { { at, at + len }, te::TimeDuration() }, false) == nullptr) return nullptr;
            return track.get();
        };
        for (size_t i = 0; i < d.beds.size() && i < files.beds.size(); ++i)
        {
            const auto& b = d.beds[i];
            const auto f = files.beds[i];
            if (f == juce::File()) { report.remarks.add (b.name + ": its audio could not be written"); continue; }
            auto* t = newTrack (b.name, f);
            if (t == nullptr) continue;
            const bool known = isPreset (b.layout.id) && preset (b.layout.id) == b.layout;
            auto bed = scene::addBed (edit, t->itemID, known ? b.layout.id : juce::String ("custom"), um);
            if (! known) bed.appendChild (b.layout.toState(), um);
            ++made;
        }
        for (size_t i = 0; i < d.objects.size() && i < files.objects.size(); ++i)
        {
            const auto& o = d.objects[i];
            const auto f = files.objects[i];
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

    /** The same from audio in memory. */
    inline int toScene (te::Edit& edit, const Document& d, const juce::AudioBuffer<float>& audio, const juce::File& folder, const juce::String& stem,
                        te::TimePosition at, Report& report)
    {
        return toScene (edit, d, writeSceneFiles (d, AudioPull::of (audio, d.sampleRate), folder, stem), at, report);
    }
}

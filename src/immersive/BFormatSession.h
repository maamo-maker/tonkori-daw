#pragma once

#include "AmbisonicBed.h"
#include "BFormatFile.h"
#include "AdmSession.h"

/*  Tonkori Immersive, phase 9 in the session (Build 55, main line): B-format files in and out.

    - Import: an ambiX WAV, a FuMa .amb or an N3D-tagged file of order 1 to 3 (phase 9's reader) is copied into the
      session's audio folder as ambiX (ACN order, SN3D, 32-bit float), placed on a new track at the insertion point, and
      the track made an ambisonic bed of its order. One Undo removes it. Anything else is refused with the reason.
    - Export a track: an ambisonic bed track's own audio (its clips as they are placed: position, offset, clip gain and
      fades; no plug-ins or fader), as ambiX or FuMa .amb.
    - Export the scene: the speaker bus is rendered to 22.2 (BS.2051's densest layout, 22 full-range speakers), and
      each speaker's feed is encoded as a plane wave from its direction (SN3D), to order 1, 2 or 3. LFE channels are
      left out: ambisonics has no LFE. The monitor (trims, delays, mutes, solo, fold-down) is for listening and is left
      out; the session's output layout and its monitor are put back afterwards, outside the undo history. */

namespace tonkori::immersive::bformat
{
    enum class Format { ambiX, fuma };

    struct ImportResult
    {
        te::AudioTrack* track = nullptr;
        juce::String error;
    };

    inline ImportResult importFile (te::Edit& e, const juce::File& src, te::TimePosition at, const juce::File& audioFolder, juce::UndoManager* um)
    {
        ImportResult r;
        File in;
        juce::String err;
        if (! read (src, in, err)) { r.error = src.getFileName() + ": " + err; return r; }
        if (in.order < 1 || in.order > ambi::maxOrder) { r.error = src.getFileName() + ": order " + juce::String (in.order) + " (Tonkori plays orders 1 to 3)"; return r; }
        if (! audioFolder.createDirectory()) { r.error = "Cannot make the folder " + audioFolder.getFullPathName(); return r; }
        const auto dest = audioFolder.getNonexistentChildFile (src.getFileNameWithoutExtension() + " ambiX", ".wav", false);
        if (! writeAmbiX (dest, in.audio, in.sampleRate, 32, err)) { r.error = err; return r; }

        auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (e).getLast()), nullptr);
        if (t == nullptr) { dest.deleteFile(); r.error = "No track could be added."; return r; }
        t->setName (src.getFileNameWithoutExtension());
        const auto length = te::TimeDuration::fromSeconds ((double) in.audio.getNumSamples() / in.sampleRate);
        t->insertWaveClip (src.getFileNameWithoutExtension(), dest, { { at, at + length }, {} }, false);
        juce::String bedError;
        auto* bed = engine::makeAmbisonicBed (e, *t, in.audio.getNumChannels(), um, bedError);
        if (bed == nullptr) { r.error = bedError; return r; }
        // a mixed-order source: decoded for the components it holds (after Build 55, lane B)
        if (in.components.size() != (size_t) ambi::channelsForOrder (in.order))
        {
            juce::StringArray c;
            for (int a : in.components) c.add (juce::String (a));
            bed->components.setValue (c.joinIntoString (","), um);
        }
        r.track = t.get();
        return r;
    }

    /** Writes `acn` (ambiX of order 1 to 3) as `format`; the error, or empty. */
    inline juce::String writeAs (const juce::File& dest, const juce::AudioBuffer<float>& acn, double rate, Format format)
    {
        juce::String err;
        const bool ok = format == Format::fuma ? writeFuMa (dest, acn, rate, err) : writeAmbiX (dest, acn, rate, 32, err);
        return ok ? juce::String() : (err.isNotEmpty() ? err : juce::String ("writing " + dest.getFileName() + " failed"));
    }

    /** An ambisonic bed track's own audio, from the session's start to its last clip's end, at its clips' rate. */
    inline juce::String exportTrack (te::Edit& e, te::AudioTrack& t, const juce::File& dest, Format format)
    {
        juce::ignoreUnused (e);
        auto* bed = engine::rendererOn<engine::AmbisonicBedPlugin> (t);
        if (bed == nullptr) return "\"" + t.getName() + "\" is not an ambisonic bed: Track > Tonkori Immersive > Make Ambisonic Bed makes it one.";
        double rate = 0, end = 0;
        for (auto* c : t.getClips())
        {
            end = std::max (end, c->getPosition().getEnd().inSeconds());
            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c); w != nullptr && rate == 0)
                if (auto info = w->getAudioFile().getInfo(); info.sampleRate > 0) rate = info.sampleRate;
        }
        if (end <= 0) return "\"" + t.getName() + "\" has no audio to export.";
        if (rate <= 0) rate = 48000.0;
        juce::StringArray remarks;
        const auto audio = adm::trackAudio (t, bed->inputChannels(), rate, (juce::int64) std::llround (end * rate), remarks);
        return writeAs (dest, audio, rate, format);
    }

    /** Each speaker's feed (LFE left out) as a plane wave from its direction: ambiX of `order`. */
    inline juce::AudioBuffer<float> encodeSpeakers (const Layout& l, const juce::AudioBuffer<float>& feeds, int order)
    {
        const int n = ambi::channelsForOrder (order), frames = feeds.getNumSamples();
        std::vector<double> acc ((size_t) (n * frames), 0.0), y ((size_t) n);
        for (int s = 0; s < std::min (l.channels(), feeds.getNumChannels()); ++s)
        {
            const auto& sp = l.speakers[(size_t) s];
            if (sp.lfe) continue;
            ambi::encode (sp.azimuth, sp.elevation, order, y.data());
            const float* in = feeds.getReadPointer (s);
            for (int c = 0; c < n; ++c)
            {
                double* a = acc.data() + (size_t) c * (size_t) frames;
                for (int i = 0; i < frames; ++i) a[i] += y[(size_t) c] * (double) in[i];
            }
        }
        juce::AudioBuffer<float> out (n, frames);
        for (int c = 0; c < n; ++c)
            for (int i = 0; i < frames; ++i) out.setSample (c, i, (float) acc[(size_t) c * (size_t) frames + (size_t) i]);
        return out;
    }

    inline juce::String exportScene (te::Edit& edit, const juce::File& dest, int order, Format format, te::TimeRange range, double rate)
    {
        auto* bus = engine::speakerBus (edit);
        if (bus == nullptr) return "This session has no Tonkori Immersive speaker bus yet: select a track and choose Track > Tonkori Immersive > Make Object (or a Make Bed item) first.";
        if (order < 1 || order > ambi::maxOrder) return "The order is 1, 2 or 3.";
        if (range.getLength() <= te::TimeDuration()) return "The range to export is empty.";

        // what the render changes, put back afterwards (none of it through the undo history)
        auto sceneTree = scene::get (edit, true, nullptr);
        const auto savedOutput = sceneTree.getChildWithName (outputType).createCopy();
        std::vector<std::pair<te::Plugin::Ptr, bool>> monitors;
        for (auto* p : bus->pluginList)
            if (dynamic_cast<engine::MonitorPlugin*> (p) != nullptr)
            {
                monitors.push_back ({ p, p->isEnabled() });
                p->state.setProperty (te::IDs::enabled, false, nullptr);
            }
        const auto& dense = preset ("22.2");
        scene::setOutputLayout (edit, dense, nullptr);

        const auto temp = dest.getParentDirectory().getChildFile (".tonkori-bformat-render.wav");
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { bus });
        p.destFile = temp;
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = range;
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.channelConfig = te::ChannelConfiguration::discreteChannels (dense.channels());
        p.ditheringEnabled = false;
        temp.deleteFile();
        const auto rendered = te::Renderer::renderToFile ("Tonkori Immersive: rendering the scene for B-format", p);

        if (auto now = sceneTree.getChildWithName (outputType); now.isValid()) sceneTree.removeChild (now, nullptr);
        if (savedOutput.isValid()) sceneTree.appendChild (savedOutput.createCopy(), nullptr);
        for (auto& [plugin, on] : monitors) plugin->state.setProperty (te::IDs::enabled, on, nullptr);
        edit.restartPlayback();

        juce::AudioBuffer<float> feeds;
        {
            std::unique_ptr<juce::AudioFormatReader> reader (rendered.existsAsFile() ? edit.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (rendered) : nullptr);
            if (reader == nullptr || (int) reader->numChannels != dense.channels())
            {
                temp.deleteFile();
                return "The speaker bus did not render to 22.2" + (reader != nullptr ? " (" + juce::String ((int) reader->numChannels) + " channels came back)" : juce::String()) + ".";
            }
            const auto frames = std::min<juce::int64> (reader->lengthInSamples, (juce::int64) std::llround (range.getLength().inSeconds() * rate));
            feeds.setSize (dense.channels(), (int) frames);
            reader->read (&feeds, 0, (int) frames, 0, true, true);
        }
        temp.deleteFile();
        return writeAs (dest, encodeSpeakers (dense, feeds, order), rate, format);
    }
}

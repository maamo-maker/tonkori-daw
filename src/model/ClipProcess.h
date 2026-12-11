#pragma once

#include <JuceHeader.h>
#include "../EngineProfile.h"
#include "../plugins/Sandbox.h"

namespace te = tracktion;

/*  Build 52, default 1: offline processing with any hosted plug-in (Pro Tools' AudioSuite, Pyramix's offline
    processing), offline first.

    Clip > Process with Plug-in: the selected clips are rendered through the chosen plug-in, as set in its window,
    each into a new file in the session's audio folder. A clip then plays its new file and keeps its place, length,
    fades, gain and the rest of its settings. What is rendered is the clip's stretch of its file with a second of
    handle on each side (as far as the file goes), so the clip can still be trimmed or slid; a clip that is
    stretched, warped or reversed is rendered whole. The plug-in runs in a session of its own, at the file's rate,
    on one track with the Pyramix profile (so the track itself is bit-transparent); its latency is compensated by
    the engine, as on any track. A third-party plug-in runs there in a process of its own (the out-of-process host),
    so a plug-in that crashes stops the processing, not Tonkori.

    The clip keeps a record of each process (TKPROCESS in the clip's own record in the .tki): the plug-in and its
    settings, the file it played before and where in it the clip started, the file made, and when. The file it
    played before stays in the session and in the Clip List. Undo takes a process back; Revert to Unprocessed
    takes back the last one later, and keeps the record of the rest. */

namespace tonkori::clipprocess
{
    inline const juce::Identifier recordType ("TKPROCESS"), pluginProp ("plugin"), originalProp ("original"),
                                  originalOffsetProp ("originalOffset"), resultProp ("result"), startProp ("renderStart"),
                                  whenProp ("when"), ownProcessProp ("ownProcess"), wholeProp ("whole");

    inline constexpr double handleSeconds = 1.0;

    /** The plug-in's settings as the record keeps them: its own state, with the plug-in's current settings in it. */
    inline juce::ValueTree stateOf (te::Plugin& p)
    {
        p.flushPluginStateToValueTree();
        return p.state.createCopy();
    }

    inline juce::String nameOf (const juce::ValueTree& pluginState)
    {
        const auto n = pluginState[te::IDs::name].toString();
        return n.isNotEmpty() ? n : pluginState[te::IDs::type].toString();
    }

    /** Whether the clip's stretch of its file maps to the timeline one to one (else it is rendered whole). */
    inline bool plainTiming (te::AudioClipBase& c)
    {
        return std::abs (c.getSpeedRatio() - 1.0) < 1.0e-9 && ! c.getAutoTempo() && ! c.getWarpTime() && ! c.getIsReversed()
            && std::abs (c.getPitchChange()) < 1.0e-9;
    }

    struct Rendered
    {
        juce::File file;
        double renderStart = 0;        // where in the original file the new one starts (seconds)
        bool whole = false;
        bool ranInOwnProcess = false;  // a third-party plug-in, in the out-of-process host
        juce::String error;
        bool ok() const { return error.isEmpty() && file.existsAsFile(); }
    };

    /** Renders the clip's stretch of its file, with handles, through the plug-in (its state as stateOf gives it),
        into `dest`. Runs a session of its own; the clip and its session are not changed. */
    inline Rendered render (te::AudioClipBase& clip, const juce::ValueTree& pluginState, bool ownProcess, const juce::File& dest)
    {
        Rendered r;
        auto& engine = clip.edit.engine;
        const auto source = clip.getSourceFileReference().getFile();
        std::unique_ptr<juce::AudioFormatReader> reader (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (source));
        if (reader == nullptr) { r.error = clip.getName() + ": its audio file cannot be read"; return r; }
        const double rate = reader->sampleRate, fileSeconds = (double) reader->lengthInSamples / rate;
        reader.reset();

        double from = 0, to = fileSeconds;
        r.whole = ! plainTiming (clip);
        if (! r.whole)
        {
            const double offset = clip.getPosition().getOffset().inSeconds(), length = clip.getPosition().getLength().inSeconds();
            from = std::max (0.0, offset - handleSeconds);
            to = std::min (fileSeconds, offset + length + handleSeconds);
        }
        // whole samples, so the new file lines up with the old one to the sample
        from = std::floor (from * rate) / rate;
        to = std::floor (to * rate) / rate;
        r.renderStart = from;

        const auto scratch = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tonkori process").getNonexistentChildFile ("process", ".tracktionedit");
        scratch.getParentDirectory().createDirectory();
        auto temp = te::createEmptyEdit (engine, scratch);
        temp->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*temp);
        te::EditFileOperations (*temp).save (true, true, false);
        auto* t = te::getAudioTracks (*temp)[0];
        t->insertWaveClip ("source", source, { { te::TimePosition(), te::TimePosition::fromSeconds (to - from) }, te::TimeDuration::fromSeconds (from) }, false);

        auto v = pluginState.createCopy();
        v.setProperty (te::IDs::id, temp->createNewItemID().toVar(), nullptr);
        auto plugin = temp->getPluginCache().createNewPlugin (v);
        if (plugin == nullptr) { r.error = "The plug-in could not be loaded"; temp = nullptr; scratch.deleteFile(); return r; }
        t->pluginList.insertPlugin (plugin, 0, nullptr);
        if (ownProcess && tonkori::sandbox::canRunInOwnProcess (*plugin) && ! tonkori::sandbox::runsInOwnProcess (*plugin))
            if (auto moved = tonkori::sandbox::setOwnProcess (*plugin, true)) plugin = moved;
        r.ranInOwnProcess = tonkori::sandbox::runsInOwnProcess (*plugin);
        // A plug-in from outside opens on the message thread, after this returns to it (in its own process, once its helper
        // has started and loaded it): until then the render would pass the audio through untouched. Wait for it.
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get()))
        {
            const auto until = juce::Time::getMillisecondCounterHiRes() + 60000.0;
            auto ready = [ext]
            {
                auto* inst = ext->getAudioPluginInstance();
                if (inst == nullptr) return false;
                if (auto* remote = dynamic_cast<tonkori::sandbox::RemoteInstance*> (inst)) return remote->isRunning();
                return true;
            };
            while (! ready() && juce::Time::getMillisecondCounterHiRes() < until)
                if (juce::MessageManager::getInstanceWithoutCreating() == nullptr
                    || ! juce::MessageManager::getInstance()->runDispatchLoopUntil (20))
                    juce::Thread::sleep (20);
            if (! ready())
            {
                r.error = nameOf (pluginState) + (r.ranInOwnProcess ? " did not start in its own process" : " did not open");
                plugin = nullptr; temp = nullptr; scratch.deleteFile();
                return r;
            }
        }

        te::Renderer::Parameters p (*temp);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { t });
        p.destFile = dest;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (to - from) };
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = true;
        p.checkNodesForAudio = false;
        dest.deleteFile();
        auto out = te::Renderer::renderToFile ("Processing " + clip.getName() + " with " + nameOf (pluginState), p);
        plugin = nullptr;                 // before its session: a plug-in let go of after its session would reach into it
        temp = nullptr;
        scratch.deleteFile();
        if (! out.existsAsFile()) { r.error = "Processing " + clip.getName() + " stopped"; dest.deleteFile(); return r; }
        r.file = out;
        return r;
    }

    /** The clip plays the rendered file from now on (one step of the undo history is the caller's). */
    inline void apply (te::AudioClipBase& clip, const Rendered& r, const juce::ValueTree& pluginState, bool ownProcess, juce::UndoManager* um)
    {
        auto& e = clip.edit;
        const auto original = clip.getSourceFileReference().getFile();
        const double offset = clip.getPosition().getOffset().inSeconds();
        juce::ValueTree rec (recordType);
        rec.setProperty (pluginProp, nameOf (pluginState), nullptr)
           .setProperty (originalProp, te::SourceFileReference::findPathFromFile (e, original, true), nullptr)
           .setProperty (originalOffsetProp, offset, nullptr)
           .setProperty (resultProp, te::SourceFileReference::findPathFromFile (e, r.file, true), nullptr)
           .setProperty (startProp, r.renderStart, nullptr)
           .setProperty (wholeProp, r.whole, nullptr)
           .setProperty (ownProcessProp, ownProcess, nullptr)
           .setProperty (whenProp, juce::Time::getCurrentTime().toISO8601 (true), nullptr);
        rec.appendChild (pluginState.createCopy(), nullptr);
        clip.state.appendChild (rec, um);
        clip.state.setProperty (te::IDs::source, te::SourceFileReference::findPathFromFile (e, r.file, true), um);
        clip.state.setProperty (te::IDs::offset, offset - r.renderStart, um);
    }

    inline juce::Array<juce::ValueTree> records (const te::Clip& c)
    {
        juce::Array<juce::ValueTree> r;
        for (auto child : c.state) if (child.hasType (recordType)) r.add (child);
        return r;
    }

    inline juce::File fileOf (te::Edit& e, const juce::var& path) { return te::SourceFileReference::findFileFromString (e, path.toString()); }

    /** Revert to Unprocessed: the clip plays what it played before its last process, from where it did. */
    inline bool revertLast (te::AudioClipBase& clip, juce::UndoManager* um)
    {
        auto list = records (clip);
        if (list.isEmpty()) return false;
        auto rec = list.getLast();
        const double nowOffset = clip.getPosition().getOffset().inSeconds();
        clip.state.setProperty (te::IDs::source, rec[originalProp], um);
        // a trim or slide since the process moved the offset in the new file: the same move in the old one
        clip.state.setProperty (te::IDs::offset, nowOffset + (double) rec[startProp], um);
        clip.state.removeChild (rec, um);
        return true;
    }

    /** The files clips played before they were processed (the Clip List keeps them). */
    inline juce::Array<juce::File> originals (te::Edit& e)
    {
        juce::Array<juce::File> r;
        for (auto* t : te::getClipTracks (e))
            for (auto* c : t->getClips())
                for (auto& rec : records (*c)) r.addIfNotAlreadyThere (fileOf (e, rec[originalProp]));
        return r;
    }

    /** A new file for a clip's process, in the session's audio folder: "<clip> <plug-in> 1.wav", "... 2.wav". */
    inline juce::File newFileFor (te::AudioClipBase& clip, const juce::String& pluginName, const juce::File& folder)
    {
        folder.createDirectory();
        const auto base = juce::File::createLegalFileName (clip.getName() + " " + pluginName);
        for (int i = 1;; ++i)
            if (auto f = folder.getChildFile (base + " " + juce::String (i) + ".wav"); ! f.exists()) return f;
    }
}

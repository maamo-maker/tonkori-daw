// Included by EngineSelfTest.cpp. Build 52: the defaults of the Build 50 prompt and Build 51's conditional rows.

#include "../src/model/ClipProcess.h"
#include "../src/model/ContentBrowser.h"
#include "../src/model/SessionFiles.h"
#include "../src/midi/Mpe.h"
#include "../src/engine/ReferenceAB.h"
#include "../src/model/SourceDest.h"
#include "../src/model/ClipGroups.h"
#include "../src/model/WindowConfigs.h"
#include "../src/ui/HardwareInsertPanel.h"

namespace processtest
{
    // 52.1: offline processing with any plug-in. Process a clip through the Limiter (6 dB of gain, ceiling 0 dB,
    // true peak off, 5 ms look-ahead, on a tone at -12 dB, so it never limits): the session plays exactly the gain
    // times what it played, in time (its latency compensated), the clip keeps its place, length, fades and gain;
    // the record holds the plug-in and its settings; the original stays in the Clip List; Undo and Revert to
    // Unprocessed each put it back bit for bit; a trim into the handle after processing still plays processed audio.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace cp = tonkori::clipprocess;
        namespace fx = tonkori::fx;
        const double rate = 48000.0;
        const auto folder = dir.getChildFile ("process");
        folder.deleteRecursively(); folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Process.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto tone = folder.getChildFile ("tone.wav");
        {
            juce::AudioBuffer<float> b (2, (int) (rate * 6));
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                b.setSample (0, i, 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate));
                b.setSample (1, i, 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 660.0 * i / rate + 0.4));
            }
            juce::WavAudioFormat w;
            if (auto os = tone.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, 2, 32, {}, 0)); wr != nullptr)
                { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        }
        auto* t = te::getAudioTracks (*edit)[0];
        // 2 s to 4 s on the timeline, from 1 s into the file
        auto clipPtr = t->insertWaveClip ("Take", tone, { { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (4.0) }, te::TimeDuration::fromSeconds (1.0) }, false);
        auto* clip = clipPtr.get();
        clip->setFadeIn (te::TimeDuration::fromSeconds (0.1));
        clip->setFadeOut (te::TimeDuration::fromSeconds (0.2));
        clip->setGainDB (-3.0f);
        auto render = [&] (const juce::String& name) { return renderTracks (engine, *edit, { t }, folder.getChildFile (name + ".wav"), rate, 6.0); };
        const auto before = render ("before");

        // the Limiter, set in its window (here: its parameters)
        auto proc = fx::makeLimiter();
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto lim = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        auto* inst = fx::asTonkori (dynamic_cast<te::ExternalPlugin*> (lim.get())->getAudioPluginInstance());
        auto set = [&] (const char* id, float v) { if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (inst->apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v)); };
        set ("gain", 6.0f); set ("ceiling", 0.0f); set ("tp", 0.0f); set ("look", 5.0f);
        const auto state = cp::stateOf (*lim);
        inst->prepareToPlay (rate, 512);                 // the latency it reports when it runs
        const int latency = inst->getLatencySamples();

        auto& um = edit->getUndoManager();
        const auto original = clip->getSourceFileReference().getFile();
        auto r = cp::render (*clip, state, true, cp::newFileFor (*clip, cp::nameOf (state), folder.getChildFile ("Audio Files")));
        check (r.ok(), "Process with Plug-in: the clip is rendered through the Limiter into a new file" + (r.error.isNotEmpty() ? " (" + r.error + ")" : juce::String()));
        if (! r.ok()) return;
        um.beginNewTransaction ("Process with Limiter");
        cp::apply (*clip, r, state, true, &um);
        const auto after = render ("after");
        const double g = std::pow (10.0, 6.0 / 20.0);
        double worst = 0, peak = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < before.getNumSamples(); ++i)
            {
                worst = std::max (worst, std::abs ((double) after.getSample (c, i) - g * before.getSample (c, i)));
                peak = std::max (peak, std::abs ((double) before.getSample (c, i)));
            }
        std::cout << "        processed through the Limiter (" << latency << " samples of latency): the session plays " << juce::String (g, 5)
                  << " x what it did, worst " << juce::String (20.0 * std::log10 (std::max (worst, 1e-12) / (g * peak)), 1) << " dB from it" << std::endl;
        check (latency > 0 && worst < 1.0e-5, "Process with Plug-in: the session plays exactly 6 dB more of what it played, in time (the plug-in's "
                                               + juce::String (latency) + "-sample latency compensated)");
        const bool kept = std::abs (clip->getPosition().getStart().inSeconds() - 2.0) < 1e-9 && std::abs (clip->getPosition().getLength().inSeconds() - 2.0) < 1e-9
                        && std::abs (clip->getFadeIn().inSeconds() - 0.1) < 1e-9 && std::abs (clip->getFadeOut().inSeconds() - 0.2) < 1e-9 && std::abs (clip->getGainDB() + 3.0f) < 1e-6f;
        check (kept && clip->getSourceFileReference().getFile() == r.file && r.renderStart == 0.0 /* 1 s offset, 1 s handle */,
               "Process with Plug-in: the clip plays the new file and keeps its place, length, fades and gain");
        auto recs = cp::records (*clip);
        check (recs.size() == 1 && recs[0][cp::pluginProp].toString() == "Limiter" && recs[0].getNumChildren() == 1
               && cp::fileOf (*edit, recs[0][cp::originalProp]) == original,
               "Process with Plug-in: the clip's record holds the plug-in with its settings and the file it played before");
        bool listed = false;
        for (auto& x : tonkori::cliplist::entries (*edit)) listed = listed || (x.wholeFile() && x.source == original);
        check (listed, "Process with Plug-in: the original file is still in the Clip List");

        // a trim into the handle still plays processed audio
        um.beginNewTransaction ("trim");
        clip->setStart (te::TimePosition::fromSeconds (1.5), false, false);
        clip->setOffset (te::TimeDuration::fromSeconds (0.5));      // in sync: the new file starts at the original's 0 s, so 1.5 s plays its 0.5 s
        clip->setLength (te::TimeDuration::fromSeconds (2.5), true);   // the same end, 4 s
        const auto trimmed = render ("trimmed");
        um.undo();
        double tw = 0;
        // 1.5 s to 2.0 s now plays the handle: it is the source's 0.5 s to 1.0 s, at 6 dB more (and -3 dB clip gain, the fade-in now from 1.5 s)
        const int a0 = (int) (1.65 * rate), a1 = (int) (1.95 * rate);
        for (int i = a0; i < a1; ++i)
        {
            const double src = 0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * (i / rate - 1.0));
            tw = std::max (tw, std::abs ((double) trimmed.getSample (0, i) - g * std::pow (10.0, -3.0 / 20.0) * src));
        }
        check (tw < 1.0e-4, "Process with Plug-in: trimmed half a second into its handle, the clip plays processed audio there (worst " + juce::String (tw, 6) + ")");

        // Undo, then Redo and Revert to Unprocessed: each plays exactly what it did before
        um.undo();
        const auto undone = render ("undone");
        double du = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < before.getNumSamples(); ++i) du = std::max (du, (double) std::abs (undone.getSample (c, i) - before.getSample (c, i)));
        check (du == 0.0 && cp::records (*clip).isEmpty() && clip->getSourceFileReference().getFile() == original,
               "Process with Plug-in: one Undo plays exactly what it did before, and the record goes");
        um.redo();
        um.beginNewTransaction ("Revert to Unprocessed");
        cp::revertLast (*clip, &um);
        const auto reverted = render ("reverted");
        double dr = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < before.getNumSamples(); ++i) dr = std::max (dr, (double) std::abs (reverted.getSample (c, i) - before.getSample (c, i)));
        check (dr == 0.0 && cp::records (*clip).isEmpty(), "Process with Plug-in: Revert to Unprocessed plays exactly what it did before");

        // a third-party plug-in runs in the out-of-process host: on a Mac, Apple's AULowpass, its cutoff at its lowest
        {
            juce::AudioPluginFormatManager fm;
            juce::addDefaultFormatsToManager (fm);
            juce::PluginDescription desc;
            for (auto* f : fm.getFormats())
                if (f->getName() == "AudioUnit")
                    for (auto& id : f->searchPathsForPlugins ({}, true, false))
                        if (id.containsIgnoreCase ("aufx,lpas,appl"))
                        {
                            // its full description, as a scan finds it: the engine opens a plug-in only from its known
                            // list (ExternalPlugin::findMatchingPlugin), as the app's own scan fills it
                            juce::OwnedArray<juce::PluginDescription> found;
                            f->findAllTypesForFile (found, id);
                            if (! found.isEmpty()) desc = *found[0];
                            break;
                        }
            if (desc.fileOrIdentifier.isEmpty()) check (true, "Process with Plug-in (Mac): Apple's AULowpass is not on this machine; its part is left out");
            else
            {
                edit->engine.getPluginManager().knownPluginList.addType (desc);
                auto au = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
                auto* ext = dynamic_cast<te::ExternalPlugin*> (au.get());
                // it opens on the message thread: give it the time it needs
                for (int waited = 0; ext != nullptr && ext->getAudioPluginInstance() == nullptr && waited < 20000; waited += 20)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                auto* ai = ext != nullptr ? ext->getAudioPluginInstance() : nullptr;
                check (ai != nullptr, "Process with Plug-in (Mac): Apple's AULowpass opens in this process, to be set");
                if (ai != nullptr)
                {
                    juce::AudioProcessorParameter* cutoff = ai->getParameters()[0];
                    for (auto* prm : ai->getParameters()) if (prm->getName (64).containsIgnoreCase ("cutoff")) { cutoff = prm; break; }
                    cutoff->setValueNotifyingHost (0.0f);
                }
                const auto auState = cp::stateOf (*au);
                auto ar = cp::render (*clip, auState, true, cp::newFileFor (*clip, "AULowpass", folder.getChildFile ("Audio Files")));
                double inDb = -200, outDb = -200;
                if (ar.ok())
                {
                    double ra = 0;
                    const auto outBuf = readAll (ar.file, ra);
                    auto rms = [] (const juce::AudioBuffer<float>& b, int a0, int a1) { double e = 0; for (int i = a0; i < a1; ++i) e += (double) b.getSample (0, i) * b.getSample (0, i); return 10.0 * std::log10 (e / std::max (1, a1 - a0) + 1e-30); };
                    outDb = rms (outBuf, (int) (1.2 * rate), (int) (2.8 * rate));
                    inDb = rms (before, (int) (2.2 * rate), (int) (3.8 * rate)) + 3.0;      // the clip's -3 dB gain taken off
                }
                check (ar.ok() && ar.ranInOwnProcess && outDb < inDb - 20.0,
                       "Process with Plug-in (Mac): Apple's AULowpass runs in the out-of-process host and its settings go with it (the tone "
                           + juce::String (outDb - inDb, 1) + " dB with its cutoff at its lowest)" + (ar.error.isNotEmpty() ? ": " + ar.error : juce::String()));
                ar.file.deleteFile();
            }
        }

        // saved and reopened, the record and its settings come back
        um.undo();
        te::EditFileOperations (*edit).save (true, true, false);
        auto again = te::loadEditFromFile (engine, folder.getChildFile ("Process.tracktionedit"));
        auto* c2 = again != nullptr ? te::getAudioTracks (*again)[0]->getClips()[0] : nullptr;
        check (c2 != nullptr && cp::records (*c2).size() == 1 && cp::records (*c2)[0].getChild (0).getNumProperties() > 0,
               "Process with Plug-in: the record and the plug-in's settings are saved in the session");
    }
}

namespace contenttest
{
    // 52.2: the content browser and the global library. The folder chosen in Settings is the library; the browser
    // lists it (folders first) and finds files beneath it by name; a library item's audio is used where it lies,
    // not copied; Save a Copy with All Audio collects it beside the copy.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace lib = tonkori::library;
        namespace ct = tonkori::content;
        const double rate = 48000.0;
        const auto root = dir.getChildFile ("content");
        root.deleteRecursively();
        const auto library = root.getChildFile ("My Library");
        library.getChildFile ("Drums").createDirectory();
        library.getChildFile (".hidden").createDirectory();
        auto writeTone = [&] (const juce::File& f, double hz, double seconds)
        {
            juce::AudioBuffer<float> b (2, (int) (rate * seconds));
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / rate));
            juce::WavAudioFormat w;
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, 2, 24, {}, 0)); wr != nullptr)
                { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            return f;
        };
        writeTone (library.getChildFile ("Pad.wav"), 220.0, 2.0);
        writeTone (library.getChildFile ("Drums").getChildFile ("Kick 2.wav"), 60.0, 0.5);
        library.getChildFile ("phrase.mid").replaceWithText ("MThd");
        library.getChildFile ("notes.txt").replaceWithText ("not for the browser");

        // the folder chosen in Settings is the library
        const auto keep = lib::configuredFolder();
        lib::configuredFolder() = library;
        check (lib::sharedFolder() == library, "Library: the folder chosen in Settings > Library is the global library");

        // a clip group saved to it from one session, as an item
        auto a = te::createEmptyEdit (engine, root.getChildFile ("A").getChildFile ("A.tracktionedit"));
        root.getChildFile ("A").createDirectory();
        a->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*a);
        te::EditFileOperations (*a).save (true, true, false);
        auto riff = writeTone (root.getChildFile ("A").getChildFile ("Riff.wav"), 330.0, 1.0);
        auto rc = te::getAudioTracks (*a)[0]->insertWaveClip ("Riff", riff, { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        auto rc2 = te::getAudioTracks (*a)[0]->insertWaveClip ("Riff 2", riff, { { te::TimePosition::fromSeconds (1.5), te::TimePosition::fromSeconds (2.5) }, {} }, false);
        juce::Array<te::Clip*> riffClips { rc.get(), rc2.get() };      // a group is two or more
        const auto gid = tonkori::clipgroups::group (riffClips, nullptr);
        auto item = tonkori::clipgroups::saveToLibrary (*a, gid, "Riff group", nullptr);
        const auto itemFile = lib::exportItem (*a, item, lib::sharedFolder());

        // the browser
        const auto top = ct::list (library, {});
        juce::StringArray names;
        for (auto& e : top) names.add (ct::kindName (e) + ":" + e.name);
        check (names.joinIntoString (",") == "Folder:Drums,Audio:Pad,MIDI:phrase,Clip group:Riff group",
               "Content browser: a folder's folders, then its audio, MIDI and library items, by name (hidden folders, other files and items' own audio left out): " + names.joinIntoString (", "));
        const auto found = ct::list (library, "kick");
        check (found.size() == 1 && found[0].file == library.getChildFile ("Drums").getChildFile ("Kick 2.wav"), "Content browser: typing finds a file in a folder beneath");
        auto fm = std::make_unique<juce::AudioFormatManager>();
        fm->registerBasicFormats();
        check (ct::audioInfo (library.getChildFile ("Pad.wav"), *fm) == "2.00 s, 48 kHz, stereo", "Content browser: an audio file's length, rate and channels");

        // the item in another session: its audio is used where it lies
        root.getChildFile ("B").createDirectory();
        auto b = te::createEmptyEdit (engine, root.getChildFile ("B").getChildFile ("B.tracktionedit"));
        b->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*b);
        te::EditFileOperations (*b).save (true, true, false);
        juce::String err;
        auto inB = lib::importItem (*b, itemFile, nullptr, &err);
        auto made = inB.isValid() ? tonkori::clipgroups::insertPayload (*b, lib::payloadOf (inB), te::TimePosition::fromSeconds (2.0), *te::getAudioTracks (*b)[0], nullptr)
                                  : juce::Array<te::Clip*>();
        auto* bc = made.isEmpty() ? nullptr : dynamic_cast<te::AudioClipBase*> (made.getFirst());
        const auto played = bc != nullptr ? bc->getSourceFileReference().getFile() : juce::File();
        check (bc != nullptr && played.isAChildOf (library) && ! tonkori::consolidate::audioFolder (*b).getChildFile ("Riff.wav").existsAsFile(),
               "Library: an item inserted in another session plays its audio where it lies in the library, not a copy (" + played.getFullPathName() + ")" + (err.isNotEmpty() ? " " + err : juce::String()));

        // Save a Copy with All Audio collects it
        te::EditFileOperations (*b).save (true, true, false);
        const auto copyFile = root.getChildFile ("Collected").getChildFile ("B copy.tracktionedit");
        copyFile.getParentDirectory().createDirectory();
        int copied = 0;
        const bool ok = tonkori::session::saveCopy (*b, copyFile, true, &copied);
        auto c = te::loadEditFromFile (engine, copyFile);
        auto* cc = c != nullptr && ! te::getAudioTracks (*c)[0]->getClips().isEmpty() ? dynamic_cast<te::AudioClipBase*> (te::getAudioTracks (*c)[0]->getClips()[0]) : nullptr;
        const auto collected = cc != nullptr ? cc->getSourceFileReference().getFile() : juce::File();
        check (ok && copied >= 1 && collected.isAChildOf (copyFile.getParentDirectory()) && collected.existsAsFile(),
               "Save a Copy with All Audio: the library's file is collected beside the copy, and the copy plays it from there");
        lib::configuredFolder() = keep;
    }
}

namespace mpetest
{
    // 52.3: MPE. A plug-in on the track hears what the track sends it.
    class MidiCapture : public te::Plugin
    {
    public:
        MidiCapture (te::PluginCreationInfo info) : te::Plugin (info) {}
        ~MidiCapture() override { notifyListenersOfDeletion(); }
        static const char* getPluginName() { return "MIDI Capture"; }
        static inline const char* xmlTypeName = "tkMidiCapture";
        static inline juce::CriticalSection lock;
        static inline std::vector<juce::MidiMessage> heard;
        juce::String getName() const override                { return getPluginName(); }
        juce::String getPluginType() override                { return xmlTypeName; }
        juce::String getSelectableDescription() override     { return getName(); }
        bool takesMidiInput() override                       { return true; }
        bool isSynth() override                              { return true; }     // an instrument: the track has audio to render
        bool producesAudioWhenNoAudioInput() override        { return true; }
        int getNumOutputChannelsGivenInputs (int) override   { return 2; }
        BusLayout getBusses() const override                 { BusLayout b; b.outputs.push_back (te::ChannelConfiguration::stereo()); return b; }
        void initialise (const te::PluginInitialisationInfo&) override {}
        void deinitialise() override {}
        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.bufferForMidiMessages == nullptr) return;
            const juce::ScopedLock sl (lock);
            for (auto& m : *rc.bufferForMidiMessages) heard.push_back (juce::MidiMessage (m));
        }
        static std::vector<juce::MidiMessage> take() { const juce::ScopedLock sl (lock); auto h = heard; heard.clear(); return h; }
    };

    inline juce::MidiMessage at (juce::MidiMessage m, double t) { m.setTimeStamp (t); return m; }

    // Three notes an MPE controller played: each on its own channel, bending, pressing and sliding on its own.
    inline juce::MidiMessageSequence played (double scale)          // scale: seconds (or beats) per unit
    {
        juce::MidiMessageSequence s;
        auto bend = [] (float semis) { return juce::MidiMessage::pitchbendToPitchwheelPos (semis, (float) tonkori::mpe::noteBendRange); };
        s.addEvent (at (juce::MidiMessage::noteOn (2, 60, (juce::uint8) 100), 0.0));
        s.addEvent (at (juce::MidiMessage::pitchWheel (2, bend (1.0f)), 0.25 * scale));
        s.addEvent (at (juce::MidiMessage::pitchWheel (2, bend (2.0f)), 0.5 * scale));
        s.addEvent (at (juce::MidiMessage::noteOn (3, 64, (juce::uint8) 90), 0.5 * scale));
        s.addEvent (at (juce::MidiMessage::channelPressureChange (3, 100), 0.75 * scale));
        s.addEvent (at (juce::MidiMessage::controllerEvent (3, 74, 20), 0.8 * scale));
        s.addEvent (at (juce::MidiMessage::noteOff (2, 60), 1.0 * scale));
        s.addEvent (at (juce::MidiMessage::noteOn (4, 67, (juce::uint8) 80), 1.0 * scale));
        s.addEvent (at (juce::MidiMessage::pitchWheel (4, bend (-1.0f)), 1.25 * scale));
        s.addEvent (at (juce::MidiMessage::noteOff (3, 64), 1.5 * scale));
        s.addEvent (at (juce::MidiMessage::noteOff (4, 67), 2.0 * scale));
        s.updateMatchedPairs();
        return s;
    }

    inline std::vector<juce::MidiMessage> render (te::Engine& engine, te::Edit& edit, te::AudioTrack& t, double from, double to, const juce::File& out)
    {
        MidiCapture::take();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &t });
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) };
        p.usePlugins = true;
        out.deleteFile();
        te::Renderer::renderToFile ("mpe", p);
        return MidiCapture::take();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace mpe = tonkori::mpe;
        const auto folder = dir.getChildFile ("mpe");
        folder.deleteRecursively(); folder.createDirectory();

        // which inputs are MPE controllers, and which MIDI is MPE
        check (mpe::isKnownController ("Seaboard RISE 2") && mpe::isKnownController ("LinnStrument MIDI") && mpe::isKnownController ("Osmose")
               && ! mpe::isKnownController ("IAC Driver Bus 1") && ! mpe::isKnownController ("Arturia KeyLab mkII 61 MIDI"),
               "MPE: Auto takes a Seaboard, a LinnStrument and an Osmose as MPE controllers, not a bus or a keyboard");
        juce::MidiMessageSequence gm;
        for (int n : { 60, 64, 67 }) { gm.addEvent (at (juce::MidiMessage::noteOn (1, n, (juce::uint8) 90), 0.0)); gm.addEvent (at (juce::MidiMessage::noteOff (1, n), 1.0)); }
        gm.addEvent (at (juce::MidiMessage::programChange (1, 0), 0.0));
        gm.addEvent (at (juce::MidiMessage::programChange (2, 33), 0.0));
        gm.addEvent (at (juce::MidiMessage::noteOn (2, 36, (juce::uint8) 90), 0.0));
        gm.addEvent (at (juce::MidiMessage::pitchWheel (2, 9000), 0.5));
        gm.addEvent (at (juce::MidiMessage::noteOff (2, 36), 1.0));
        gm.addEvent (at (juce::MidiMessage::noteOn (3, 72, (juce::uint8) 90), 0.0));
        gm.addEvent (at (juce::MidiMessage::pitchWheel (3, 9000), 0.5));
        gm.addEvent (at (juce::MidiMessage::noteOff (3, 72), 1.0));
        gm.updateMatchedPairs();
        juce::MidiMessageSequence configured;
        for (auto& m : mpe::configuration()) configured.addEvent (m);
        configured.addEvent (at (juce::MidiMessage::noteOn (2, 60, (juce::uint8) 90), 0.0));
        configured.addEvent (at (juce::MidiMessage::noteOff (2, 60), 1.0));
        check (mpe::looksLikeMpe (played (1.0)) && ! mpe::looksLikeMpe (gm) && mpe::looksLikeMpe (configured),
               "MPE: a track played on an MPE controller reads as MPE; a General MIDI part (chords, a program per part) does not; the configuration message says so");

        // an input set to MPE keeps every note's channel and records expression into the notes
        {
            auto& dm = engine.getDeviceManager();
            const juce::String name ("Tonkori MPE test");
            (void) dm.createVirtualMidiDevice (name);
            std::shared_ptr<te::MidiInputDevice> in;
            for (int i = 0; i < 40 && in == nullptr; ++i)
            {
                for (auto& d : dm.getMidiInDevices()) if (d->getName() == name) in = d;
                if (in == nullptr) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            }
            if (in == nullptr) check (false, "MPE: the test's virtual MIDI input did not appear");
            else
            {
                in->setChannelToUse (1);
                in->recordToNoteAutomation = false;
                mpe::applyToInput (*in, mpe::resolves (mpe::InputMode::on, in->getName()));
                check (in->recordToNoteAutomation && in->getChannelToUse().getChannelNumber() == 0,
                       "MPE: an input set to MPE records note expression and keeps each note's channel (not folded onto channel 1)");
                mpe::applyToInput (*in, mpe::resolves (mpe::InputMode::automatic, in->getName()));
                check (! in->recordToNoteAutomation, "MPE: on Auto, an input that is not an MPE controller records plain MIDI");
                if (auto* v = dynamic_cast<te::VirtualMidiInputDevice*> (in.get())) dm.deleteVirtualMidiDevice (*v);
            }
        }

        engine.getPluginManager().createBuiltInType<MidiCapture>();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Mpe.tracktionedit"));
        edit->ensureNumberOfAudioTracks (3);
        tonkori::EngineProfile::applyToEdit (*edit);
        edit->tempoSequence.getTempo (0)->setBpm (120.0);              // a beat is half a second
        te::EditFileOperations (*edit).save (true, true, false);
        auto tracks = te::getAudioTracks (*edit);

        // recorded from an MPE input: the recorder's path, as the engine takes it
        auto* rec = tracks[0];
        auto recorded = rec->insertMIDIClip ("Recorded", { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, nullptr);
        {
            auto seq = played (0.5);                                       // seconds, 120 BPM: one unit a beat
            rec->mergeInMidiSequence (seq, te::TimePosition(), recorded.get(), te::MidiList::NoteAutomationType::expression);
            recorded->setMPEMode (true);
        }
        auto& rs = recorded->getSequence();
        float maxBend = 0, maxPressure = 0;
        for (auto* n : rs.getNotes())
            for (const auto& c : n->state)
            {
                if (c.hasType (te::IDs::PITCHBEND)) maxBend = std::max (maxBend, std::abs ((float) c[te::IDs::v]));
                if (c.hasType (te::IDs::PRESSURE)) maxPressure = std::max (maxPressure, (float) c[te::IDs::v]);
            }
        check (rs.getNumNotes() == 3 && std::abs (maxBend - 2.0f) < 0.01f && maxPressure > 0.7f && mpe::isMpe (*recorded),
               "MPE: recorded from an MPE input, 3 notes each carry their own expression (bend to " + juce::String (maxBend, 2)
               + " semitones, pressure " + juce::String (maxPressure, 2) + "); the clip plays as MPE");

        // played back: each note on a channel of its own, after the configuration message, its bend intact
        rec->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (MidiCapture::xmlTypeName, {}), 0, nullptr);
        {
            const auto heard = render (engine, *edit, *rec, 0.0, 2.0, folder.getChildFile ("recorded.wav"));
            int firstNote = -1, configAt = -1, bendsOnNoteChannel = 0;
            std::set<int> noteChannels;
            for (int i = 0; i < (int) heard.size(); ++i)
            {
                const auto& m = heard[(size_t) i];
                if (m.isNoteOn()) { noteChannels.insert (m.getChannel()); if (firstNote < 0) firstNote = i; }
                if (m.isController() && m.getChannel() == 1 && m.getControllerNumber() == 6 && m.getControllerValue() == mpe::memberChannels && configAt < 0) configAt = i;
                if (m.isPitchWheel() && m.getChannel() >= 2 && std::abs (juce::MidiMessage::pitchbendToPitchwheelPos (2.0f, 48.0f) - m.getPitchWheelValue()) <= 2) ++bendsOnNoteChannel;
            }
            check (noteChannels.size() == 3 && ! noteChannels.count (1) && configAt >= 0 && configAt < firstNote && bendsOnNoteChannel >= 1,
                   "MPE: the plug-in hears the 3 notes on 3 note channels, the MPE configuration first, and the bend of 2 semitones on its note's channel");
        }

        // a chord of 15: every note channel, 2 to 16. Played from inside it, every note sounds again, its bend restored
        auto* chordTrack = tracks[1];
        auto chord = chordTrack->insertMIDIClip ("Chord", { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr);
        chord->setMPEMode (true);
        for (int i = 0; i < 15; ++i)
        {
            auto* n = chord->getSequence().addNote (48 + i, te::BeatPosition(), te::BeatDuration::fromBeats (6.0), 100, 0, nullptr);
            auto v = n->state;
            te::MidiExpression::createAndAddExpressionToNote (v, te::IDs::PITCHBEND, te::BeatPosition(), 0.0f, nullptr);
            te::MidiExpression::createAndAddExpressionToNote (v, te::IDs::PITCHBEND, te::BeatPosition::fromBeats (1.0), 0.5f + 0.1f * i, nullptr);
        }
        chordTrack->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (MidiCapture::xmlTypeName, {}), 0, nullptr);
        {
            const auto whole = render (engine, *edit, *chordTrack, 0.0, 3.5, folder.getChildFile ("chord.wav"));
            std::set<int> used;
            for (auto& m : whole) if (m.isNoteOn()) used.insert (m.getChannel());
            const auto inside = render (engine, *edit, *chordTrack, 1.5, 3.5, folder.getChildFile ("chord-inside.wav"));
            std::set<int> resumed;
            for (auto& m : inside) if (m.isNoteOn()) resumed.insert (m.getChannel());
            juce::StringArray missing;
            for (int ch : used) if (! resumed.count (ch)) missing.add (juce::String (ch));
            check (used.size() == 15 && resumed.size() == 15,
                   "MPE: a chord of 15 uses note channels 2 to 16 (" + juce::String ((int) used.size()) + "); played from inside it, all 15 sound again ("
                   + juce::String ((int) resumed.size()) + (missing.isEmpty() ? juce::String() : ", channels " + missing.joinIntoString (", ") + " silent") + ")");
        }

        // MIDI files: an MPE track imports as one MPE clip with its expression; a General MIDI track as before
        {
            juce::MidiFile mf;
            mf.setTicksPerQuarterNote (960);
            juce::MidiMessageSequence mpeTrack, gmTrack;
            mpeTrack.addEvent (juce::MidiMessage::textMetaEvent (3, "Seaboard"));
            for (auto* e : played (960.0)) mpeTrack.addEvent (e->message);
            gmTrack.addEvent (juce::MidiMessage::textMetaEvent (3, "Piano"));
            for (auto* e : gm) { auto m = e->message; m.setTimeStamp (m.getTimeStamp() * 960.0); gmTrack.addEvent (m); }
            mpeTrack.updateMatchedPairs(); gmTrack.updateMatchedPairs();
            mf.addTrack (mpeTrack);
            mf.addTrack (gmTrack);
            const auto file = folder.getChildFile ("played.mid");
            { juce::FileOutputStream os (file); os.setPosition (0); os.truncate(); mf.writeTo (os); }
            const int before = te::getAudioTracks (*edit).size();
            const int made = tonkori::session::importMidiFile (*edit, file, te::TimePosition(), false, {});
            auto all = te::getAudioTracks (*edit);
            int mpeClips = 0, plainClips = 0, withExpression = 0;
            for (int i = before; i < all.size(); ++i)
                for (auto* c : all[i]->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                    {
                        (mc->getMPEMode() ? mpeClips : plainClips)++;
                        for (auto* n : mc->getSequence().getNotes()) if (mpe::hasExpression (*n)) ++withExpression;
                    }
            check (made >= 2 && mpeClips == 1 && plainClips >= 1 && withExpression == 3,
                   "MPE: a MIDI file's MPE track imports as one MPE clip whose 3 notes keep their expression; its General MIDI track as plain clips ("
                   + juce::String (mpeClips) + " MPE, " + juce::String (plainClips) + " plain, " + juce::String (withExpression) + " notes with expression)");
            while (te::getAudioTracks (*edit).size() > before) edit->deleteTrack (te::getAudioTracks (*edit).getLast());

            // exported: the configuration message first, then the notes on their own channels
            const auto out = folder.getChildFile ("exported.mid");
            te::Renderer::Parameters p (*edit);
            p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { rec });
            p.destFile = out;
            p.createMidiFile = true;
            p.time = { te::TimePosition(), te::TimePosition::fromSeconds (2.0) };
            out.deleteFile();
            te::Renderer::renderToFile ("mpe midi", p);
            mpe::addConfigurationToFile (out);
            juce::MidiFile back;
            { juce::FileInputStream is (out); back.readFrom (is); }
            bool configured2 = false, mpeNotes = false;
            for (int t = 0; t < back.getNumTracks(); ++t)
            {
                configured2 = configured2 || mpe::hasConfiguration (*back.getTrack (t));
                mpeNotes = mpeNotes || mpe::looksLikeMpe (*back.getTrack (t));
            }
            check (configured2 && mpeNotes, "MPE: File > Export MIDI File writes the configuration message and each note on its own channel");
        }

        // editing keeps each note's expression: duplicate, split
        {
            auto& seq = recorded->getSequence();
            auto* first = seq.getNotes().getFirst();
            const int pointsBefore = (int) mpe::bendPoints (*first).size();
            auto* copy = mpe::copyNote (seq, *first, te::BeatPosition::fromBeats (4.0), nullptr);
            check (copy != nullptr && (int) mpe::bendPoints (*copy).size() == pointsBefore && std::abs (copy->getStartBeat().inBeats() - 4.0) < 1e-9,
                   "MPE: a duplicated note keeps its " + juce::String (pointsBefore) + " bend points");
            // split at 0.6 beats: the first keeps up to there, the second starts at the bend there (2 semitones) and keeps the rest
            const double len = first->getLengthBeats().inBeats();
            auto* second = mpe::copyNote (seq, *first, first->getStartBeat() + te::BeatDuration::fromBeats (0.6), nullptr);
            second->setStartAndLength (first->getStartBeat() + te::BeatDuration::fromBeats (0.6), te::BeatDuration::fromBeats (len - 0.6), nullptr);
            first->setStartAndLength (first->getStartBeat(), te::BeatDuration::fromBeats (0.6), nullptr);
            mpe::splitExpression (*first, *second, 0.6, nullptr);
            const auto b1 = mpe::bendPoints (*first), b2 = mpe::bendPoints (*second);
            const bool firstOk = ! b1.empty() && b1.back().first <= 0.6 + 1e-9;
            const bool secondOk = ! b2.empty() && b2.front().first == 0.0 && std::abs (b2.front().second - 2.0f) < 0.01f;
            check (firstOk && secondOk, "MPE: a split note's halves keep their own bends (the second starts at 2 semitones, where the first left off)");
        }

        // the transport sends the configuration to the tracks with MPE clips only
        {
            const auto need = mpe::tracksPlayingMpe (*edit);
            check (need.size() == 2 && need.contains (rec) && need.contains (chordTrack) && ! need.contains (tracks[2]),
                   "MPE: the tracks with MPE clips are the ones sent the configuration when the transport starts");
        }
    }
}

namespace referencetest
{
    // 52.7: the reference strip. A reference at -23 LUFS (a 44.1 kHz file, resampled once on load) beside a mix at about
    // -14 LUFS: matched, B is as loud as the mix within 0.1 LU; A is the mix bit for bit; switching never steps; the
    // reference starts where the session asks.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace rf = tonkori::reference;
        const auto folder = dir.getChildFile ("reference");
        folder.deleteRecursively(); folder.createDirectory();
        const double rate = 48000.0, fileRate = 44100.0;
        auto tone = [] (int n, double sr, double hz, float amp)
        {
            juce::AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c) b.setSample (c, i, amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr + c * 0.3));
            return b;
        };
        // the reference: 997 Hz, scaled to -23 LUFS
        auto refAudio = tone ((int) (fileRate * 8), fileRate, 997.0, 0.1f);
        const double raw = tonkori::loudness::analyse (refAudio, fileRate).integrated;
        refAudio.applyGain (juce::Decibels::decibelsToGain ((float) (-23.0 - raw)));
        const auto refFile = folder.getChildFile ("reference.wav");
        {
            juce::WavAudioFormat w;
            if (auto os = refFile.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), fileRate, 2, 24, {}, 0)); wr != nullptr)
                { os.release(); wr->writeFromAudioSampleBuffer (refAudio, 0, refAudio.getNumSamples()); }
        }
        auto track = rf::load (refFile, engine.getAudioFileFormatManager().readFormatManager, rate);
        check (track != nullptr && std::abs (track->rate - rate) < 1e-9 && std::abs (track->seconds() - 8.0) < 0.01 && std::abs (track->lufs + 23.0) < 0.1,
               "Reference strip: a 44.1 kHz reference loads at the session's 48 kHz, 8 s long, measured at " + (track != nullptr ? juce::String (track->lufs, 2) : juce::String ("?")) + " LUFS");
        if (track == nullptr) return;

        // the mix: 440 Hz at about -14 LUFS
        auto mix = tone ((int) (rate * 6), rate, 440.0, 0.25f);
        const double mixLufs = tonkori::loudness::analyse (mix, rate).integrated;
        rf::Player player;
        player.prepare (rate);
        player.setTrack (track);
        player.gainDb = rf::matchDb (mixLufs, track->lufs);
        player.playing = true;
        player.syncTo (0.0);

        // A: the mix untouched
        {
            auto io = mix; io.setSize (2, 4800, true);
            const auto before = io;
            player.process (io, 0, 2);
            bool same = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < io.getNumSamples(); ++i) same = same && io.getSample (c, i) == before.getSample (c, i);
            check (same, "Reference strip: on A the monitored mix passes bit for bit");
        }
        // switch to B in the middle of the mix: no step bigger than the signals' own, then the reference, as loud as the mix
        player.listenB = true;
        juce::AudioBuffer<float> out (2, mix.getNumSamples());
        for (int start = 0; start < mix.getNumSamples(); start += 512)
        {
            const int n = juce::jmin (512, mix.getNumSamples() - start);
            juce::AudioBuffer<float> io (2, n);
            for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, mix, c, start, n);
            player.process (io, 0, 2);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, start, io, c, 0, n);
        }
        float maxStep = 0, ownStep = 0;
        for (int i = 1; i < (int) (rate * 0.05); ++i) maxStep = std::max (maxStep, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
        for (int i = 1; i < mix.getNumSamples(); ++i) ownStep = std::max (ownStep, std::abs (mix.getSample (0, i) - mix.getSample (0, i - 1)));
        const float g = juce::Decibels::decibelsToGain (player.gainDb.load());
        for (int i = 1; i < (int) track->audio->getNumSamples(); ++i) ownStep = std::max (ownStep, g * std::abs (track->audio->sample (0, i) - track->audio->sample (0, i - 1)));
        juce::AudioBuffer<float> tail (2, (int) (rate * 5));
        for (int c = 0; c < 2; ++c) tail.copyFrom (c, 0, out, c, (int) rate, tail.getNumSamples());
        const double bLufs = tonkori::loudness::analyse (tail, rate).integrated;
        check (std::abs (bLufs - mixLufs) < 0.1 && maxStep <= ownStep * 1.05f,
               "Reference strip: on B the reference, turned " + juce::String (player.gainDb.load(), 1) + " dB, reads " + juce::String (bLufs, 2) + " LUFS against the mix's "
               + juce::String (mixLufs, 2) + "; the switch steps no more than the signals do (" + juce::String (maxStep, 4) + ")");

        // the reference follows the session: synced to 1.5 s, its next sample is the file's at 1.5 s (gain applied)
        player.syncTo (1.5);
        juce::AudioBuffer<float> io (2, 16);
        io.clear();
        player.process (io, 0, 2);
        const float expect = track->audio->sample (0, (int) (1.5 * rate)) * juce::Decibels::decibelsToGain (player.gainDb.load());
        check (std::abs (io.getSample (0, 0) - expect) < 1e-6f, "Reference strip: when the session moves to 1.5 s, the reference plays from its 1.5 s");
        check (std::abs (rf::matchDb (-14.0, -23.0) - 9.0f) < 1e-6f && rf::matchDb (-60.0, -6.0) == -24.0f && rf::matchDb (-14.0, -std::numeric_limits<double>::infinity()) == 0.0f,
               "Reference strip: the match is the mix's loudness minus the reference's, within 24 dB, and nothing when either is silent");
    }
}

namespace takelayouttest
{
    // 52.6: the source-destination take layout, a view over groups of takes. Two tracks (two mics) each hold a main lane
    // and takes on lanes 1 and 2; take 2 is grouped across both tracks. A source point set on a take of the group takes
    // its source from that lane on both tracks; the destination is the same tracks' main lanes. A 3-point edit then puts
    // take 2's 1 s - 2 s at 5 s on both main lanes, the takes untouched, and one Undo restores everything.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace sd = tonkori::srcdest;
        namespace tk = tonkori::takes;
        const auto folder = dir.getChildFile ("takelayout");
        folder.deleteRecursively(); folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Takes.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        te::EditFileOperations (*edit).save (true, true, false);
        auto file = [&] (const juce::String& name, double hz)
        {
            const auto f = folder.getChildFile (name + ".wav");
            juce::AudioBuffer<float> b (1, 48000 * 10);
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / 48000.0));
            juce::WavAudioFormat w;
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)); wr != nullptr)
                { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            return f;
        };
        auto tracks = te::getAudioTracks (*edit);
        juce::Array<te::Clip*> take2;
        for (int t = 0; t < 2; ++t)
        {
            const juce::String mic = "Mic" + juce::String (t + 1);
            auto main = tracks[t]->insertWaveClip (mic + " master", file (mic + "-master", 220.0 + t), { { {}, te::TimePosition::fromSeconds (10.0) }, {} }, false);
            juce::ignoreUnused (main);
            for (int lane = 1; lane <= 2; ++lane)
            {
                auto c = tracks[t]->insertWaveClip (mic + " take " + juce::String (lane), file (mic + "-take" + juce::String (lane), 300.0 + 100 * lane + t),
                                                    { { {}, te::TimePosition::fromSeconds (10.0) }, {} }, false);
                tk::setLane (*c, lane);
                if (lane == 2) take2.add (c.get());
            }
        }
        const auto gid = tonkori::clipgroups::group (take2, nullptr);
        check (gid.isNotEmpty(), "Take layout: take 2 grouped across both mics");

        // a source point on one take of the group: both tracks, lane 2 on each
        const auto src = sd::takeSource (*edit, { take2[0] });
        check (src.tracks.size() == 2 && src.lanes.size() == 2 && src.lanes[0] == 2 && src.lanes[1] == 2,
               "Take layout: a source point on one take of a group takes that take on every track of the group (" + juce::String (src.tracks.size()) + " tracks)");

        const auto snapshot = edit->state.createCopy();
        sd::Points p;
        p.srcTracks = src.tracks; p.srcLanes = src.lanes;
        p.dstTracks = src.tracks;
        p.srcIn = 1.0; p.srcOut = 2.0; p.dstIn = 5.0;
        auto plan = sd::perform (*edit, p, sd::Mode::overwrite, 0.0);
        juce::String why;
        if (! plan.ok) why << plan.error << "; ";
        for (int t = 0; t < 2; ++t)
        {
            bool found = false;
            for (auto* c : tk::clipsOnLane (*tracks[t], 0))
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                    if (std::abs (c->getPosition().getStart().inSeconds() - 5.0) < 1e-9 && std::abs (c->getPosition().getLength().inSeconds() - 1.0) < 1e-9
                        && w->getSourceFileReference().getFile().getFileName().contains ("take2") && std::abs (c->getPosition().getOffset().inSeconds() - 1.0) < 1e-9)
                        found = true;
            if (! found) why << "track " << (t + 1) << " has no take 2 at 5 s on its main lane; ";
            if (tk::clipsOnLane (*tracks[t], 2).size() != 1 || tk::clipsOnLane (*tracks[t], 1).size() != 1) why << "track " << (t + 1) << "'s takes changed; ";
        }
        check (why.isEmpty() && p.srcLanes.size() == 2, "Take layout: a 3-point edit puts take 2's 1 s - 2 s at 5 s on both main lanes, the takes as they were; the source stays the take" + (why.isEmpty() ? juce::String() : ": " + why));
        edit->getUndoManager().undo();
        check (edit->state.isEquivalentTo (snapshot), "Take layout: one Undo restores both tracks");
    }
}

namespace windowconfigtest
{
    // Window configurations: stored by slot, kept through their saved form, replaced and removed, and put back on a
    // screen that changed.
    inline void tests()
    {
        namespace wc = tonkori::windowconfigs;
        wc::List list;
        wc::Config mix;
        mix.slot = 2; mix.name = "Mix"; mix.inspector = false; mix.mixer = true; mix.mainBounds = { 0, 25, 1720, 1000 };
        mix.windows = { { "Loudness", { 1300, 60, 380, 420 } }, { "Meter Bridge", { 40, 700, 900, 240 } } };
        wc::Config edit;
        edit.slot = 1; edit.windows = { { "Clip List", { 1200, 80, 480, 600 } } };
        check (list.store (mix) && list.store (edit) && ! list.store (wc::Config()) && list.configs.size() == 2 && list.configs[0].slot == 1
               && list.find (1)->name == "Configuration 1",
               "Window configurations: stored by slot (1 to 10), in slot order; an unnamed one is called Configuration 1; slot 0 is refused");
        const auto back = wc::List::fromXmlString (list.toXmlString());
        check (back.configs == list.configs && back.find (2)->has ("Meter Bridge") && ! back.find (2)->has ("Clip List"),
               "Window configurations: two configurations survive their saved form, windows, places, inspector and mixer");
        auto mix2 = mix; mix2.windows.pop_back();
        list.store (mix2);
        check (list.configs.size() == 2 && list.find (2)->windows.size() == 1 && list.remove (1) && ! list.remove (1) && list.configs.size() == 1,
               "Window configurations: storing into a used slot replaces it; a removed slot is gone");
        const juce::Rectangle<int> display (0, 25, 1440, 875);
        const auto moved = wc::onScreen ({ 1700, 60, 380, 420 }, display), kept = wc::onScreen ({ 100, 100, 400, 300 }, display),
                   shrunk = wc::onScreen ({ 0, 25, 2560, 1400 }, display);
        check (display.contains (moved) && kept == juce::Rectangle<int> (100, 100, 400, 300) && shrunk == display,
               "Window configurations: a window stored on a larger screen comes back inside this one; one that fits stays where it was");
    }
}

namespace hwinserttest
{
    // Hardware inserts: the insert's round trip is what delay compensation is told (the driver's latency plus the extra
    // delay); it keeps its routing and delay through a save; with no send or return chosen it passes the track untouched.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace hw = tonkori::hwinsert;
        check (hw::reportedSamples (2.0, 64, 96, true, true, 48000.0) == 256 && hw::reportedSamples (0.0, 64, 96, true, false, 48000.0) == 64
               && hw::reportedSamples (-50.0, 64, 96, true, true, 48000.0) == 0 && std::abs (hw::extraMsFor (352, 256, 48000.0) - 2.0) < 1e-9,
               "Hardware insert: the compensated round trip is the driver's output and input latency plus the extra delay (64 + 96 + 2 ms at 48 kHz = 256 samples); a measured 352 against a reported 256 is 2 ms extra");
        const auto folder = dir.getChildFile ("hwinsert");
        folder.deleteRecursively(); folder.createDirectory();
        const auto file = folder.getChildFile ("Insert.tracktionedit");
        const double rate = 48000.0;
        juce::AudioBuffer<float> dry;
        {
            auto edit = te::createEmptyEdit (engine, file);
            edit->ensureNumberOfAudioTracks (1);
            tonkori::EngineProfile::applyToEdit (*edit);
            te::EditFileOperations (*edit).save (true, true, false);
            auto src = folder.getChildFile ("src.wav");
            {
                juce::AudioBuffer<float> b (2, (int) rate * 2);
                juce::Random r (52);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, r.nextFloat() * 0.5f - 0.25f);
                juce::WavAudioFormat w;
                if (auto os = src.createOutputStream())
                    if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, 2, 32, {}, 0)); wr != nullptr)
                    { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            }
            auto* t = te::getAudioTracks (*edit)[0];
            t->insertWaveClip ("src", src, { { {}, te::TimePosition::fromSeconds (2.0) }, {} }, false);
            auto render = [&] (const juce::String& name)
            {
                te::Renderer::Parameters p (*edit);
                p.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
                p.destFile = folder.getChildFile (name + ".wav");
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 32; p.sampleRateForAudio = rate; p.blockSizeForAudio = 512;
                p.time = { {}, te::TimePosition::fromSeconds (2.0) };
                p.usePlugins = true; p.canRenderInMono = false;
                p.destFile.deleteFile();
                double r = 0;
                return readAll (te::Renderer::renderToFile ("hw", p), r);
            };
            dry = render ("dry");
            auto plugin = edit->getPluginCache().createNewPlugin (te::InsertPlugin::xmlTypeName, {});
            auto* ins = dynamic_cast<te::InsertPlugin*> (plugin.get());
            check (ins != nullptr, "Hardware insert: the insert can be made");
            if (ins == nullptr) return;
            t->pluginList.insertPlugin (plugin, 0, nullptr);
            const auto through = render ("through");
            bool same = through.getNumSamples() == dry.getNumSamples() && dry.getNumSamples() > 0;
            for (int c = 0; same && c < 2; ++c) for (int i = 0; i < dry.getNumSamples(); ++i) if (through.getSample (c, i) != dry.getSample (c, i)) { same = false; break; }
            check (same, "Hardware insert: with no send or return chosen, the track renders bit for bit as without it");
            ins->outputDevice = "Output 3 + 4";
            ins->inputDevice = "Input 3 + 4";
            ins->manualAdjustMs = 2.5;
            check (hw::describe (*ins) == "Hardware insert: out Output 3 + 4, back Input 3 + 4", "Hardware insert: it names its send and return (" + hw::describe (*ins) + ")");
            te::EditFileOperations (*edit).save (true, true, false);
        }
        auto edit = te::loadEditFromFile (engine, file, te::Edit::forEditing);
        te::InsertPlugin* back = nullptr;
        for (auto* p : te::getAudioTracks (*edit)[0]->pluginList) if (auto* i = dynamic_cast<te::InsertPlugin*> (p)) back = i;
        check (back != nullptr && back->outputDevice.get() == "Output 3 + 4" && back->inputDevice.get() == "Input 3 + 4" && std::abs (back->manualAdjustMs.get() - 2.5) < 1e-9,
               "Hardware insert: its send, return and extra delay come back with the session");
        if (back != nullptr)
        {
            te::PluginInitialisationInfo info { te::TimePosition(), rate, 512 };
            back->baseClassInitialise (info);
            check (back->getLatencyNumSamples() >= (int) std::floor (2.5e-3 * rate) && std::abs (back->getLatencySeconds() - back->getLatencyNumSamples() / rate) < 1e-9,
                   "Hardware insert: 2.5 ms of extra delay is reported to delay compensation (" + juce::String (back->getLatencyNumSamples()) + " samples)");
            back->baseClassDeinitialise();
        }
    }
}

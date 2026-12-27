// Included by EngineSelfTest.cpp. Group 165: Freeze never refuses because of routing (Build 64, item 64.1).
//   - Tonkori places the Freeze Point after the last insert before the track's first send (or a rack that feeds
//     another track), so pre-fader sends, headphone mixes and post-fader sends stay live and hear what they heard
//   - a plug-in after a send stays live, and the status line says so
//   - a track whose output is a bus freezes, rendered as if it played alone, and still plays into the bus
//   - Freeze and Unfreeze are each one undo step; unfreezing puts the chain and every send back as they were
//   - adding a headphone mix to a frozen track re-renders nothing
//   - what Tonkori says is always in its own words, never the engine's
// Each "as heard" render plays the session through the playback graph (the only one that plays freeze files),
// so a frozen track is heard exactly as it plays, not re-rendered from its plug-ins.
#include "engine/Power.h"
#include "model/Routing.h"
#include "hw/TotalMixBridge.h"
#include <tracktion_engine/playback/graph/tracktion_TracktionEngineNode.h>
#include <tracktion_engine/playback/graph/tracktion_EditNodeBuilder.h>

namespace freezeroutingtest
{
    namespace pw = tonkori::power;
    namespace rt = tonkori::routing;

    constexpr double rate = 48000.0;
    constexpr double seconds = 10.0;
    constexpr float nullLimit = 1.0e-6f;                  // −120 dBFS

    inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** Plays 'tracks' through the playback graph, as heard (freeze files included), into a 32-bit float file. */
    inline juce::AudioBuffer<float> asHeard (te::Edit& edit, juce::Array<te::Track*> tracks, const juce::File& out)
    {
        out.deleteFile();
        // A freeze that rewrites a file the cache has read before is mapped again by the cache's own thread; a person
        // can't press Play inside that moment, and nor does this.
        pump (300);
        // at the device's rate and block, as a freeze renders (its file then plays back unresampled)
        auto& dm = edit.engine.getDeviceManager();
        const double sr = dm.getSampleRate() > 0 ? dm.getSampleRate() : rate;
        const int block = dm.getBlockSize() > 0 ? dm.getBlockSize() : 512;
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (tracks);
        p.destFile = out;
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = sr;
        p.blockSizeForAudio = block;
        p.time = { 0_tp, te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        {
            const te::Edit::ScopedRenderStatus srs (edit, true);
            auto playHead = std::make_unique<tracktion::graph::PlayHead>();
            auto playHeadState = std::make_unique<tracktion::graph::PlayHeadState> (*playHead);
            auto processState = std::make_unique<te::ProcessState> (*playHeadState, edit.tempoSequence);
            te::CreateNodeParams cnp { *processState };
            cnp.sampleRate = sr;
            cnp.blockSize = block;
            cnp.allowedTracks = &tracks;
            cnp.forRendering = false;                      // as played: freeze files are used
            cnp.includePlugins = true;
            cnp.includeMasterPlugins = true;
            auto node = te::createNodeForEdit (edit, cnp);
            if (node == nullptr) return {};
            te::Renderer::RenderTask task ("as heard", p, std::move (node), std::move (playHead), std::move (playHeadState),
                                           std::move (processState), nullptr, nullptr);
            while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}
        }
        double r = 0;
        return readAll (out, r);
    }

    inline float largestDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumSamples() == 0 || b.getNumSamples() == 0) return 1.0f;
        float worst = 0.0f;
        const int n = juce::jmin (a.getNumSamples(), b.getNumSamples());
        for (int ch = 0; ch < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++ch)
            for (int i = 0; i < n; ++i)
                worst = std::max (worst, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return worst;
    }

    inline float peakOf (const juce::AudioBuffer<float>& b)
    {
        float p = 0.0f;
        for (int ch = 0; ch < b.getNumChannels(); ++ch) p = std::max (p, b.getMagnitude (ch, 0, b.getNumSamples()));
        return p;
    }

    /** Where two renders part most, in seconds (for a report). */
    inline double whereTheyPart (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double sr)
    {
        float worst = -1.0f; int at = 0;
        const int n = juce::jmin (a.getNumSamples(), b.getNumSamples());
        for (int ch = 0; ch < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++ch)
            for (int i = 0; i < n; ++i)
                if (const float d = std::abs (a.getSample (ch, i) - b.getSample (ch, i)); d > worst) { worst = d; at = i; }
        return at / sr;
    }

    /** A freeze file as it is on disk, read directly (not through the engine's cache): its length and peak. */
    inline juce::String fileOnDisk (te::Engine& engine, const juce::File& f)
    {
        if (! f.existsAsFile()) return "no file";
        std::unique_ptr<juce::AudioFormatReader> r (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
        if (r == nullptr) return "unreadable";
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        return juce::String (r->lengthInSamples / r->sampleRate, 2) + " s, peak " + juce::String (juce::Decibels::gainToDecibels (peakOf (b), -300.0f), 1) + " dBFS";
    }

    inline juce::AudioBuffer<float> minus (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        const int n = juce::jmin (a.getNumSamples(), b.getNumSamples());
        juce::AudioBuffer<float> d (juce::jmin (a.getNumChannels(), b.getNumChannels()), n);
        for (int ch = 0; ch < d.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i)
                d.setSample (ch, i, a.getSample (ch, i) - b.getSample (ch, i));
        return d;
    }

    inline double rmsDb (const juce::AudioBuffer<float>& b)
    {
        double sum = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i) sum += (double) b.getSample (ch, i) * b.getSample (ch, i);
        const double n = (double) juce::jmax (1, b.getNumChannels() * b.getNumSamples());
        return 10.0 * std::log10 (juce::jmax (1.0e-30, sum / n));
    }

    inline juce::String dbfs (float v) { return juce::String (juce::Decibels::gainToDecibels (v, -400.0f), 1) + " dBFS"; }

    inline juce::File noise (const juce::File& dir, int seed)
    {
        // "seed168", not "168": the engine reads a bare number from 51 to 249 in a file's name as its tempo when the
        // length comes to whole bars (168 bpm x 10 s = 28 beats), and a clip made from it then follows the session
        // tempo, stretched, and plays silent until its stretched copy is made (Freeze 165's shared rack, Build 80)
        auto f = dir.getChildFile ("freeze165-noise-seed" + juce::String (seed) + ".wav");
        if (f.existsAsFile()) return f;
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        juce::Random rng (seed);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (ch, i, 0.25f * (rng.nextFloat() * 2.0f - 1.0f));
        writeWav (f, b, rate, 32);
        return f;
    }

    /** A filter: deterministic, so a render and its frozen file can null. */
    inline te::Plugin* addFilter (te::AudioTrack& t, int index, float hz, bool highPass)
    {
        auto p = t.edit.getPluginCache().createNewPlugin (te::LowPassPlugin::xmlTypeName, {});
        if (p == nullptr) return nullptr;
        t.pluginList.insertPlugin (p, index, nullptr);
        if (auto* f = dynamic_cast<te::LowPassPlugin*> (p.get()))
        {
            f->frequencyValue = hz;
            f->mode = highPass ? "highpass" : "lowpass";
        }
        return p.get();
    }

    /** An EQ for what plays after the Freeze Point (live): deterministic, and unlike the engine's filter it has no
        gate that zeroes samples under −108 dBFS, which would turn a −150 dBFS rounding difference into a −108 dB one. */
    inline te::Plugin* addEq (te::AudioTrack& t, int index, float highDb)
    {
        auto p = t.edit.getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {});
        if (p == nullptr) return nullptr;
        t.pluginList.insertPlugin (p, index, nullptr);
        if (auto* eq = dynamic_cast<te::EqualiserPlugin*> (p.get()))
        {
            eq->hiGainValue = highDb;
            eq->loGainValue = 3.0f;
        }
        return p.get();
    }

    inline te::AudioTrack* trackWithClip (te::Edit& edit, const juce::File& dir, const juce::String& name, int seed)
    {
        auto* last = te::getAudioTracks (edit).getLast();
        auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);
        if (t == nullptr) return nullptr;
        t->setName (name);
        auto clip = t->insertWaveClip (name, noise (dir, seed), { { 0_tp, te::TimePosition::fromSeconds (seconds) }, {} }, false);
        // the test's clips play their own files as they are: a stretched clip would be heard only once its copy is made
        if (clip != nullptr && (clip->getAutoTempo() || clip->getPlaybackFile().getFile() != clip->getAudioFile().getFile()))
            check (false, "Freeze 165: " + name + "'s clip plays its own file, unstretched (it follows the tempo: "
                              + juce::String ((int) clip->getAutoTempo()) + ", plays " + clip->getPlaybackFile().getFile().getFileName() + ")");
        return t.get();
    }

    inline std::unique_ptr<te::Edit> newEdit (te::Engine& engine, const juce::File& dir, const juce::String& name)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile (name + ".tracktionedit"));
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        for (auto* t : te::getAudioTracks (*edit)) edit->deleteTrack (t);      // the tests add their own
        return edit;
    }

    /** The chain as a list of names and IDs, the freeze point left out. */
    inline juce::String chainOf (te::AudioTrack& t)
    {
        juce::StringArray s;
        for (auto* p : t.pluginList)
            if (dynamic_cast<te::FreezePointPlugin*> (p) == nullptr)
                s.add (p->getPluginType() + "#" + p->itemID.toString());
        return s.joinIntoString (", ");
    }

    /** Every send of the track: its bus, its level, pre or post, on or off. What TotalMix's headphone mixes follow. */
    inline juce::String sendsOf (te::AudioTrack& t)
    {
        juce::StringArray s;
        for (auto& snd : rt::sendsOf (t))
            s.add ("bus " + juce::String (snd.plugin->busNumber.get()) + " " + juce::String (snd.plugin->getGainDb(), 3) + " dB "
                   + (snd.preFader ? "pre" : "post") + (snd.plugin->isEnabled() ? "" : " off") + (snd.plugin->isFrozen() ? " FROZEN" : ""));
        return s.joinIntoString ("; ");
    }

    inline int indexOfFreezePoint (te::AudioTrack& t)
    {
        for (int i = 0; i < t.pluginList.size(); ++i)
            if (dynamic_cast<te::FreezePointPlugin*> (t.pluginList[i]) != nullptr) return i;
        return -1;
    }

    inline bool mentionsTheEngine (const juce::String& s)
    {
        return s.containsIgnoreCase ("Freeze Point") || s.contains ("XTRKX") || s.containsIgnoreCase ("Rack or aux send")
            || s.containsIgnoreCase ("can't be frozen because") || s.containsIgnoreCase ("outputs to another track so");
    }

    //==============================================================================
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        juce::PropertiesFile::Options po;
        po.applicationName = "TonkoriFreeze165";
        po.filenameSuffix = ".settings";
        po.folderName = dir.getFullPathName();
        juce::PropertiesFile props (dir.getChildFile ("freeze165.settings"), po);

        //======================================================================
        // Freeze with sends: two inserts, a pre-fader send to a headphone-mix bus at −6 dB, a post-fader send to a
        // reverb bus. Both inserts are frozen; both sends stay live; every path nulls against the unfrozen sound.
        {
            auto edit = newEdit (engine, dir, "freeze165-sends");
            auto* bass = trackWithClip (*edit, dir, "Bass", 165);
            auto* cue = rt::createBus (*edit, "Cue: Singer");
            auto* rev = rt::createBus (*edit, "Reverb");
            check (bass != nullptr && cue != nullptr && rev != nullptr, "Freeze 165: a track, a headphone-mix bus and a reverb bus");
            if (bass == nullptr || cue == nullptr || rev == nullptr) return;
            addEq (*rev, 1, -9.0f);                         // an EQ stands in for the reverb: it starts from rest in every render
            auto* hp = addFilter (*bass, 0, 120.0f, true);
            auto* lp = addFilter (*bass, 1, 4000.0f, false);
            auto* pre = rt::addSend (*bass, rt::busNumberOf (*cue), true, -6.0f);
            auto* post = rt::addSend (*bass, rt::busNumberOf (*rev), false, -12.0f);
            check (hp != nullptr && lp != nullptr && pre != nullptr && post != nullptr, "Freeze 165: two inserts, a pre-fader send at −6 dB and a post-fader send");
            if (hp == nullptr || lp == nullptr || pre == nullptr || post == nullptr) return;

            const juce::Array<te::Track*> main { bass }, withCue { bass, cue }, withRev { bass, rev };
            const auto mainLive = asHeard (*edit, main, dir.getChildFile ("f165-main-live.wav"));
            const auto cueLive  = asHeard (*edit, withCue, dir.getChildFile ("f165-cue-live.wav"));
            const auto revLive  = asHeard (*edit, withRev, dir.getChildFile ("f165-rev-live.wav"));
            check (rmsDb (mainLive) > -40.0 && rmsDb (minus (cueLive, mainLive)) > -50.0 && rmsDb (minus (revLive, mainLive)) > -70.0,
                   "Freeze 165: before freezing, the track, its headphone mix and its reverb send all sound (" + juce::String (rmsDb (mainLive), 1) + ", "
                   + juce::String (rmsDb (minus (cueLive, mainLive)), 1) + ", " + juce::String (rmsDb (minus (revLive, mainLive)), 1) + " dB RMS)");

            const auto chainBefore = chainOf (*bass);
            const auto sendsBefore = sendsOf (*bass);
            auto& um = edit->getUndoManager();
            um.beginNewTransaction();
            const auto out = pw::freezeAsStep (*bass, true);
            check (out.error.isEmpty() && pw::isFrozen (*bass),
                   "Freeze 165: a track with a headphone-mix send freezes (no refusal)" + (out.error.isEmpty() ? juce::String() : ": " + out.error));
            check (hp->isFrozen() && lp->isFrozen() && out.frozenPlugins == 2, "Freeze 165: both inserts are rendered and switched off (" + juce::String (out.frozenPlugins) + " frozen)");
            check (! pre->isFrozen() && ! post->isFrozen() && pre->isEnabled() && post->isEnabled(),
                   "Freeze 165: both sends stay live");
            check (indexOfFreezePoint (*bass) == 2, "Freeze 165: the Freeze Point sits after the last insert, before the sends (index "
                                                       + juce::String (indexOfFreezePoint (*bass)) + ")");
            check (sendsOf (*bass) == sendsBefore, "Freeze 165: every send keeps its bus, level and place (" + sendsOf (*bass) + ")");
            check (um.getUndoDescription() == "Freeze Bass", "Freeze 165: Freeze is one undo step, \"Freeze Bass\" (got \"" + um.getUndoDescription() + "\")");
            if (um.getUndoDescription() == "Freeze Bass")          // (never undo what the test itself set up)
            {
                um.undo();
                check (! pw::isFrozen (*bass) && ! hp->isFrozen() && ! lp->isFrozen() && chainOf (*bass) == chainBefore && indexOfFreezePoint (*bass) < 0,
                       "Freeze 165: Edit > Undo takes the Freeze back in one step: unfrozen, the chain as it was (frozen " + juce::String ((int) pw::isFrozen (*bass))
                       + ", Freeze Point at " + juce::String (indexOfFreezePoint (*bass)) + ")");
                um.redo();
                check (pw::isFrozen (*bass) && hp->isFrozen() && lp->isFrozen() && ! pre->isFrozen() && ! post->isFrozen() && indexOfFreezePoint (*bass) == 2,
                       "Freeze 165: Edit > Redo freezes it again, its sends live");
            }

            const auto mainFrozen = asHeard (*edit, main, dir.getChildFile ("f165-main-frozen.wav"));
            const auto cueFrozen  = asHeard (*edit, withCue, dir.getChildFile ("f165-cue-frozen.wav"));
            const auto revFrozen  = asHeard (*edit, withRev, dir.getChildFile ("f165-rev-frozen.wav"));
            const float dMain = largestDifference (mainLive, mainFrozen);
            const float dCue = largestDifference (minus (cueLive, mainLive), minus (cueFrozen, mainFrozen));
            const float dRev = largestDifference (minus (revLive, mainLive), minus (revFrozen, mainFrozen));
            check (dMain < nullLimit, "Freeze 165: the main output nulls against the unfrozen sound over 10 s (" + dbfs (dMain) + ")");
            check (dCue < nullLimit, "Freeze 165: the headphone mix nulls against the unfrozen sound (" + dbfs (dCue) + ")");
            check (dRev < nullLimit, "Freeze 165: the reverb bus nulls against the unfrozen sound (" + dbfs (dRev) + ")");

            // the fader after freezing: the headphone mix does not move (pre-fader), the main output drops 10 dB
            if (auto* vp = bass->getVolumePlugin()) vp->setVolumeDb (-10.0f);
            const auto mainDown = asHeard (*edit, main, dir.getChildFile ("f165-main-down.wav"));
            const auto cueDown  = asHeard (*edit, withCue, dir.getChildFile ("f165-cue-down.wav"));
            const double drop = rmsDb (mainDown) - rmsDb (mainFrozen);
            const float dCueDown = largestDifference (minus (cueDown, mainDown), minus (cueFrozen, mainFrozen));
            check (std::abs (drop + 10.0) < 0.01, "Freeze 165: the frozen track's fader −10 dB takes the main output down 10 dB (" + juce::String (drop, 3) + " dB)");
            check (dCueDown < nullLimit, "Freeze 165: and leaves the headphone mix where it was (" + dbfs (dCueDown) + ")");
            if (auto* vp = bass->getVolumePlugin()) vp->setVolumeDb (0.0f);

            // Unfreeze: the chain and every send exactly as before; one undo puts the frozen state back
            um.beginNewTransaction();
            const auto un = pw::freezeAsStep (*bass, false);
            check (un.error.isEmpty() && ! pw::isFrozen (*bass) && ! hp->isFrozen() && ! lp->isFrozen(), "Freeze 165: Unfreeze switches both inserts on again");
            check (chainOf (*bass) == chainBefore && indexOfFreezePoint (*bass) < 0, "Freeze 165: after Unfreeze the chain is as it was, in order, with no Freeze Point left ("
                                                                                     + chainOf (*bass) + ")");
            check (sendsOf (*bass) == sendsBefore, "Freeze 165: after Unfreeze every send has its level and place (" + sendsOf (*bass) + ")");
            check (um.getUndoDescription() == "Unfreeze Bass", "Freeze 165: Unfreeze is one undo step, \"Unfreeze Bass\" (got \"" + um.getUndoDescription() + "\")");
            if (um.getUndoDescription() == "Unfreeze Bass")
            {
                um.undo();
                check (pw::isFrozen (*bass) && hp->isFrozen() && lp->isFrozen() && ! pre->isFrozen() && ! post->isFrozen(),
                       "Freeze 165: Edit > Undo after Unfreeze makes the track frozen again, its sends live");
                const auto mainUndone = asHeard (*edit, main, dir.getChildFile ("f165-main-undone.wav"));
                check (largestDifference (mainLive, mainUndone) < nullLimit, "Freeze 165: and it sounds as before (" + dbfs (largestDifference (mainLive, mainUndone)) + ")");
            }
            pw::applyFreeze (*bass, false);
        }

        //======================================================================
        // A plug-in after a send stays live, and the status line says so.
        {
            auto edit = newEdit (engine, dir, "freeze165-after-send");
            auto* vox = trackWithClip (*edit, dir, "Vox", 166);
            auto* cue = rt::createBus (*edit, "Cue: Drummer");
            if (vox == nullptr || cue == nullptr) { check (false, "Freeze 165: a track and a bus"); return; }
            auto* a = addFilter (*vox, 0, 150.0f, true);
            rt::addSend (*vox, rt::busNumberOf (*cue), true, 0.0f);
            auto* b = addEq (*vox, rt::faderIndex (*vox), -9.0f);                   // after the send, before the fader
            const juce::Array<te::Track*> main { vox }, withCue { vox, cue };
            const auto mainLive = asHeard (*edit, main, dir.getChildFile ("f165b-main-live.wav"));
            const auto cueLive = asHeard (*edit, withCue, dir.getChildFile ("f165b-cue-live.wav"));
            const auto out = pw::freezeAsStep (*vox, true);
            check (out.error.isEmpty() && a->isFrozen() && ! b->isFrozen() && b->isEnabled() && out.stayedLive == 1,
                   "Freeze 165: a plug-in after a send is not frozen; the one before it is (" + juce::String (out.stayedLive) + " stayed live)");
            const auto line = pw::describeFreeze (*vox, out, true);
            check (line.contains ("1 plug-in") && line.containsIgnoreCase ("live") && ! mentionsTheEngine (line),
                   "Freeze 165: the status line says one plug-in stayed live and why: \"" + line + "\"");
            const auto mainFrozen = asHeard (*edit, main, dir.getChildFile ("f165b-main-frozen.wav"));
            const auto cueFrozen = asHeard (*edit, withCue, dir.getChildFile ("f165b-cue-frozen.wav"));
            check (largestDifference (mainLive, mainFrozen) < nullLimit && largestDifference (cueLive, cueFrozen) < nullLimit,
                   "Freeze 165: and the track and its headphone mix sound as before (" + dbfs (largestDifference (mainLive, mainFrozen)) + ", "
                   + dbfs (largestDifference (cueLive, cueFrozen)) + ")");
            pw::applyFreeze (*vox, false);
        }

        //======================================================================
        // A rack in front of the fader that feeds another track stays live, after the Freeze Point.
        {
            auto edit = newEdit (engine, dir, "freeze165-rack");
            auto* gtr = trackWithClip (*edit, dir, "Guitar", 167);
            auto* other = trackWithClip (*edit, dir, "Other", 168);
            if (gtr == nullptr || other == nullptr) { check (false, "Freeze 165: two tracks"); return; }
            addFilter (*gtr, 0, 200.0f, true);
            te::Plugin::Array wrapped;
            if (auto eq = edit->getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {})) wrapped.add (eq);
            auto rackType = wrapped.isEmpty() ? nullptr : te::RackType::createTypeToWrapPlugins (wrapped, *edit);
            check (rackType != nullptr, "Freeze 165: a rack wrapping an EQ");
            if (rackType == nullptr) return;
            gtr->pluginList.insertPlugin (te::RackInstance::create (*rackType), 1);
            other->pluginList.insertPlugin (te::RackInstance::create (*rackType), 0);
            const juce::Array<te::Track*> both { gtr, other }, gtrOnly { gtr }, otherOnly { other };
            const auto live = asHeard (*edit, both, dir.getChildFile ("f165c-live.wav"));
            // each alone too, so a difference says whose it is (it parted by +2.1 dBFS once on the build Mac, run
            // 51263071591, and passed in every other run there and in 42 here)
            const auto gtrLive = asHeard (*edit, gtrOnly, dir.getChildFile ("f165c-gtr-live.wav"));
            const auto otherLive = asHeard (*edit, otherOnly, dir.getChildFile ("f165c-other-live.wav"));
            const auto out = pw::freezeAsStep (*gtr, true);
            check (out.error.isEmpty() && pw::isFrozen (*gtr) && indexOfFreezePoint (*gtr) == 1,
                   "Freeze 165: a track with a rack shared with another track freezes, its Freeze Point before the rack"
                   + (out.error.isEmpty() ? juce::String() : ": " + out.error));
            const auto frozen = asHeard (*edit, both, dir.getChildFile ("f165c-frozen.wav"));
            const auto gtrFrozen = asHeard (*edit, gtrOnly, dir.getChildFile ("f165c-gtr-frozen.wav"));
            const auto otherFrozen = asHeard (*edit, otherOnly, dir.getChildFile ("f165c-other-frozen.wav"));
            const bool same = largestDifference (live, frozen) < nullLimit;
            auto pk = [] (const juce::AudioBuffer<float>& b) { return juce::String (juce::Decibels::gainToDecibels (peakOf (b), -300.0f), 1); };
            const bool show = juce::SystemStats::getEnvironmentVariable ("TONKORI_FREEZE_REPORT", {}) == "1";   // to look, on a pass
            const juce::String why = same && ! show ? juce::String()
                : ": parted most at " + juce::String (whereTheyPart (live, frozen, engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : rate), 3) + " s; peaks live / frozen: both " + pk (live) + " / " + pk (frozen)
                  + ", Guitar alone " + pk (gtrLive) + " / " + pk (gtrFrozen) + " (differs by " + dbfs (largestDifference (gtrLive, gtrFrozen))
                  + "), Other alone " + pk (otherLive) + " / " + pk (otherFrozen) + " (differs by " + dbfs (largestDifference (otherLive, otherFrozen))
                  + "); the freeze file on disk: " + fileOnDisk (engine, te::TemporaryFileManager::getFreezeFileForTrack (*gtr));
            check (same, "Freeze 165: and both tracks sound as before (" + dbfs (largestDifference (live, frozen)) + ")" + why);
            pw::applyFreeze (*gtr, false);
        }

        //======================================================================
        // A track whose output is a bus freezes; it still plays into the bus.
        {
            auto edit = newEdit (engine, dir, "freeze165-to-bus");
            auto* kick = trackWithClip (*edit, dir, "Kick", 169);
            auto* drums = rt::createBus (*edit, "Drum Bus");
            if (kick == nullptr || drums == nullptr) { check (false, "Freeze 165: a track and a drum bus"); return; }
            addFilter (*kick, 0, 2500.0f, false);
            addEq (*drums, 1, -6.0f);
            kick->getOutput().setOutputToTrack (drums);
            const juce::Array<te::Track*> both { kick, drums };
            const auto live = asHeard (*edit, both, dir.getChildFile ("f165d-live.wav"));
            check (rmsDb (live) > -40.0, "Freeze 165: the kick plays through the drum bus (" + juce::String (rmsDb (live), 1) + " dB RMS)");
            const auto out = pw::freezeAsStep (*kick, true);
            check (out.error.isEmpty() && pw::isFrozen (*kick), "Freeze 165: a track whose output is a bus freezes" + (out.error.isEmpty() ? juce::String() : ": " + out.error));
            check (kick->getOutput().getDestinationTrack() == drums, "Freeze 165: and its output is still the bus");
            const auto frozen = asHeard (*edit, both, dir.getChildFile ("f165d-frozen.wav"));
            check (largestDifference (live, frozen) < nullLimit, "Freeze 165: the bus's output nulls against the unfrozen sound (" + dbfs (largestDifference (live, frozen)) + ")");
            pw::applyFreeze (*kick, false);
            check (kick->getOutput().getDestinationTrack() == drums, "Freeze 165: after Unfreeze its output is still the bus");
        }

        //======================================================================
        // Nothing to freeze: Tonkori's own words. (A bus freezes with what feeds it since 64.3, group 237: one with nothing
        // playing into it has nothing to freeze.)
        {
            auto edit = newEdit (engine, dir, "freeze165-nothing");
            auto* empty = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, nullptr), nullptr).get();
            auto* cue = rt::createBus (*edit, "Cue: Bass Player");
            if (empty == nullptr || cue == nullptr) { check (false, "Freeze 165: an empty track and a bus"); return; }
            empty->setName ("Spare");
            rt::addSend (*empty, rt::busNumberOf (*cue), true, 0.0f);
            const auto out = pw::freezeAsStep (*empty, true);
            check (out.error.isNotEmpty() && ! pw::isFrozen (*empty) && out.error.containsIgnoreCase ("nothing to freeze") && ! mentionsTheEngine (out.error),
                   "Freeze 165: a track with only a send and no clips gets Tonkori's message, not the engine's: \"" + out.error + "\"");
            check (indexOfFreezePoint (*empty) < 0, "Freeze 165: and no Freeze Point is left behind");
            const auto busOut = pw::freezeAsStep (*cue, true);
            check (busOut.error.isNotEmpty() && ! pw::isFrozen (*cue) && busOut.error.containsIgnoreCase ("nothing plays into it") && ! mentionsTheEngine (busOut.error),
                   "Freeze 165: a bus with nothing playing into it says there is nothing to freeze: \"" + busOut.error + "\"");
        }

        //======================================================================
        // The owner's session: eight tracks, two headphone mixes (made as the TotalMix page makes them), a reverb bus
        // fed post-fader, a drum bus two of the tracks output to. Freeze all eight; adding a headphone mix later
        // re-renders nothing; each headphone mix and the main mix null against the unfrozen sound.
        {
            auto edit = newEdit (engine, dir, "freeze165-session");
            juce::Array<te::AudioTrack*> tracks;
            for (int i = 0; i < 8; ++i)
                if (auto* t = trackWithClip (*edit, dir, "Track " + juce::String (i + 1), 170 + i))
                {
                    addFilter (*t, 0, 80.0f + 20.0f * (float) i, true);
                    addFilter (*t, 1, 3000.0f + 500.0f * (float) i, false);
                    tracks.add (t);
                }
            auto* rev = rt::createBus (*edit, "Reverb");
            auto* drums = rt::createBus (*edit, "Drum Bus");
            check (tracks.size() == 8 && rev != nullptr && drums != nullptr, "Freeze 165: eight tracks, a reverb bus and a drum bus");
            if (tracks.size() != 8 || rev == nullptr || drums == nullptr) return;
            addEq (*rev, 1, -9.0f);
            for (auto* t : tracks) rt::addSend (*t, rt::busNumberOf (*rev), false, -12.0f);
            tracks[6]->getOutput().setOutputToTrack (drums);
            tracks[7]->getOutput().setOutputToTrack (drums);

            tonkori::hw::TotalMixBridge bridge (engine, props, [&edit] { return edit.get(); });
            auto* cue1 = bridge.createCue ("Singer", 2);
            auto* cue2 = bridge.createCue ("Drummer", 4);
            check (cue1 != nullptr && cue2 != nullptr, "Freeze 165: two headphone mixes, made as View > RME TotalMix FX > Headphone Mixes makes them");
            if (cue1 == nullptr || cue2 == nullptr) return;

            juce::Array<te::Track*> base;
            for (auto* t : tracks) base.add (t);
            base.add (rev); base.add (drums);
            auto with = [&base] (te::Track* t) { auto a = base; a.add (t); return a; };
            const auto mainLive = asHeard (*edit, base, dir.getChildFile ("f165s-main-live.wav"));
            const auto c1Live = asHeard (*edit, with (cue1), dir.getChildFile ("f165s-c1-live.wav"));
            const auto c2Live = asHeard (*edit, with (cue2), dir.getChildFile ("f165s-c2-live.wav"));

            juce::StringArray sendsBefore;
            for (auto* t : tracks) sendsBefore.add (sendsOf (*t));

            int frozen = 0;
            juce::String firstError;
            for (auto* t : tracks)
            {
                const auto o = pw::freezeAsStep (*t, true);
                if (o.error.isEmpty() && pw::isFrozen (*t)) ++frozen;
                else if (firstError.isEmpty()) firstError = t->getName() + ": " + o.error;
            }
            check (frozen == 8, "Freeze 165: Freeze Selected Tracks on all eight freezes every one (" + juce::String (frozen) + " of 8)"
                               + (firstError.isEmpty() ? juce::String() : "; " + firstError));
            juce::StringArray sendsAfter;
            for (auto* t : tracks) sendsAfter.add (sendsOf (*t));
            check (sendsAfter == sendsBefore, "Freeze 165: no send moved or changed level, so TotalMix's headphone mixes stay as they were");

            const auto mainFrozen = asHeard (*edit, base, dir.getChildFile ("f165s-main-frozen.wav"));
            const auto c1Frozen = asHeard (*edit, with (cue1), dir.getChildFile ("f165s-c1-frozen.wav"));
            const auto c2Frozen = asHeard (*edit, with (cue2), dir.getChildFile ("f165s-c2-frozen.wav"));
            const float dMain = largestDifference (mainLive, mainFrozen);
            const float d1 = largestDifference (minus (c1Live, mainLive), minus (c1Frozen, mainFrozen));
            const float d2 = largestDifference (minus (c2Live, mainLive), minus (c2Frozen, mainFrozen));
            check (dMain < nullLimit && d1 < nullLimit && d2 < nullLimit,
                   "Freeze 165: with all eight frozen, the main mix and both headphone mixes null against the unfrozen sound ("
                   + dbfs (dMain) + ", " + dbfs (d1) + ", " + dbfs (d2) + ")");

            // a third headphone mix on frozen tracks: the sends are added live, nothing re-renders
            auto* t1 = tracks[0];
            const auto freezeFile = te::TemporaryFileManager::getFreezeFileForTrack (*t1);
            const auto stamp = freezeFile.getLastModificationTime();
            const int fpBefore = indexOfFreezePoint (*t1);
            juce::Thread::sleep (1100);
            auto* cue3 = bridge.createCue ("Keys", 6);
            pump (600);
            auto* s3 = cue3 != nullptr ? rt::findSend (*t1, rt::busNumberOf (*cue3)) : nullptr;
            check (s3 != nullptr && ! s3->isFrozen() && s3->isEnabled() && t1->pluginList.indexOf (s3) > fpBefore,
                   "Freeze 165: New Headphone Mix on frozen tracks adds a live send after the Freeze Point");
            check (pw::isFrozen (*t1) && indexOfFreezePoint (*t1) == fpBefore && freezeFile.getLastModificationTime() == stamp,
                   "Freeze 165: the track stays frozen and nothing re-renders (the freeze file is untouched)");
            const auto un = pw::freezeAsStep (*t1, false);
            const auto re = pw::freezeAsStep (*t1, true);
            check (un.error.isEmpty() && re.error.isEmpty() && pw::isFrozen (*t1), "Freeze 165: Unfreeze, then Freeze again: it freezes, with no refusal");
            for (auto* t : tracks) pw::applyFreeze (*t, false);
        }
    }
}

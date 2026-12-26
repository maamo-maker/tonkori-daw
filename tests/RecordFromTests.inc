// Included by EngineSelfTest.cpp. Recording one track into another (group 192): the owner, 15 Dec, "in the input drop
// down on the channel can we have, like in Ableton, the possibility of having access to the session tracks in case I
// want to record one track into another track". Written before the code.
//
//   A track's input menu lists the session's other tracks, each from Ableton's three places:
//     Pre FX      as it plays, before its plug-ins
//     Post FX     after its plug-ins, before its fader (and before a VCA's gain stage)
//     Post Mixer  after its fader, pan and mute
//   An instrument track offers Post FX and Post Mixer (before its plug-ins there is no sound yet); a MIDI track's
//   input menu offers the other MIDI tracks' MIDI. Buses and groups are sources; VCAs and basic folders pass no sound
//   and are not. A track never records itself, nor a track its own sound reaches (an output, a send, a side-chain or
//   another recording that leads back): that would be a loop, so the menu shows it greyed with the reason, the model
//   refuses it, and a send or an output that would close such a loop is refused too.
//   The recordings themselves: each place records sample for sample what is there, in time with the session (the
//   source has a plug-in that delays its sound by 1,000 samples, and the recording still lines up).

namespace recordfromtest
{
    namespace rf = tonkori::recordfrom;
    namespace rt = tonkori::routing;

    /** A plug-in that multiplies its sound by 0.25: Post FX must hear it and Pre FX must not. */
    class GainPlugin : public te::Plugin
    {
    public:
        GainPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
        ~GainPlugin() override { notifyListenersOfDeletion(); }

        static const char* getPluginName() { return "Quarter Gain"; }
        static inline const char* xmlTypeName = "tkQuarterGainTest";
        static constexpr float gain = 0.25f;

        juce::String getName() const override                     { return getPluginName(); }
        juce::String getPluginType() override                     { return xmlTypeName; }
        juce::String getSelectableDescription() override          { return getName(); }
        BusLayout getBusses() const override                      { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override      { return n; }
        void initialise (const te::PluginInitialisationInfo&) override {}
        void deinitialise() override {}
        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBuffer != nullptr)
                for (int c = 0; c < rc.destBuffer->getNumChannels(); ++c)
                    juce::FloatVectorOperations::multiply (rc.destBuffer->getWritePointer (c, rc.bufferStartSample), gain, rc.bufferNumSamples);
        }
    };

    static constexpr double rate = 48000.0, seconds = 3.0, clipStart = 0.5, clipEnd = 2.5;

    /** Lets every change so far reach the playback graph before a pass starts: the engine rebuilds its graph on a timer
        after a change (a place chosen, a clip removed, a track armed), and a rebuild still pending when recording starts
        lands in the middle of the pass. */
    static void settle (te::Edit& edit)
    {
        for (int i = 0; i < 5; ++i)
        {
            edit.dispatchPendingUpdatesSynchronously();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }
        edit.dispatchPendingUpdatesSynchronously();
    }

    /** The engine's test device at this group's rate, once, before any pass. The device starts at 96 kHz; changing it
        is answered asynchronously, and on the build Mac (PR #67's run on e1a30b6) that answer landed in the middle of the
        first pass, which then lost part of its recording. So: change it, wait until the engine runs at the new rate,
        settle, and build the graph again. */
    static void prepareDevice (te::Engine& engine, te::Edit& edit)
    {
        engine.getDeviceManager().getHostedAudioDeviceInterface().prepareToPlay (rate, 512);
        for (int i = 0; i < 100 && std::abs (engine.getDeviceManager().getSampleRate() - rate) > 0.5; ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        edit.getTransport().ensureContextAllocated (true);
        settle (edit);
    }

    /** One pass of recording on `dest`, from 0 s for `seconds`, through the engine's device as the app records; the
        recording laid out on the timeline from 0 s (silence where nothing was recorded). */
    static juce::AudioBuffer<float> recordPass (te::Engine& engine, te::Edit& edit, te::AudioTrack& dest, juce::String& note)
    {
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        const int block = 512;                                                  // the device is at this group's rate already (prepareDevice)
        auto& transport = edit.getTransport();
        transport.ensureContextAllocated();
        for (auto* c : dest.getClips()) c->removeFromParent();                 // each pass on its own
        for (auto* in : edit.getEditInputDevices().getDevicesForTargetTrack (dest)) in->setRecordingEnabled (dest.itemID, true);
        settle (edit);
        transport.setPosition (0_tp);
        transport.record (false);

        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        const int blocks = (int) std::ceil ((seconds + 0.1) * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            hosted.processBlock (buf, midi);
            if (b % 16 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        transport.stop (false, true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        for (auto* in : edit.getEditInputDevices().getDevicesForTargetTrack (dest)) in->setRecordingEnabled (dest.itemID, false);

        juce::AudioBuffer<float> out (2, (int) (rate * seconds));
        out.clear();
        auto* clip = dynamic_cast<te::WaveAudioClip*> (dest.getClips().getLast());
        if (clip == nullptr) { note = "nothing was recorded"; return out; }
        double r = 0;
        const auto audio = readAll (clip->getSourceFileReference().getFile(), r);
        const auto pos = clip->getPosition();
        const auto start = (int) std::llround (pos.getStart().inSeconds() * rate);
        const auto end = (int) std::llround (pos.getEnd().inSeconds() * rate);
        const auto offset = (int) std::llround (pos.getOffset().inSeconds() * rate);
        for (int c = 0; c < 2 && audio.getNumChannels() > 0; ++c)
            for (int i = juce::jmax (0, start); i < juce::jmin (end, out.getNumSamples()); ++i)
                if (const int s = i - start + offset; s >= 0 && s < audio.getNumSamples())
                    out.setSample (c, i, audio.getSample (juce::jmin (c, audio.getNumChannels() - 1), s));
        note = juce::String (audio.getNumChannels()) + " channels, " + juce::String (pos.getLength().inSeconds(), 2) + " s from "
             + juce::String (pos.getStart().inSeconds(), 3) + " s";
        return out;
    }

    /** How far `got` is from `want` at the best alignment within 2,048 samples, and that alignment (0: in time). */
    static std::pair<double, int> compare (const juce::AudioBuffer<float>& got, const juce::AudioBuffer<float>& want)
    {
        auto at = [&] (int lag)
        {
            double worst = 0;
            const int from = (int) (0.1 * rate), to = (int) ((seconds - 0.1) * rate);
            for (int c = 0; c < 2; ++c)
                for (int i = from; i < to; ++i)
                {
                    const int j = i - lag;
                    const float w = j >= 0 && j < want.getNumSamples() ? want.getSample (c, j) : 0.0f;
                    worst = juce::jmax (worst, (double) std::abs (got.getSample (c, i) - w));
                }
            return worst;
        };
        double best = at (0);
        int lag = 0;
        if (best > 1.0e-5)
            for (int l = -2048; l <= 2048; l += 1)
                if (const double d = at (l); d < best) { best = d; lag = l; }
        return { best, lag };
    }

    static juce::String gist (std::pair<double, int> r)
    {
        return "largest difference " + juce::String (juce::Decibels::gainToDecibels (r.first, -200.0), 1) + " dB"
             + (r.second == 0 ? juce::String() : ", " + juce::String (std::abs (r.second)) + (r.second > 0 ? " samples late" : " samples early"));
    }

    static bool lists (const std::vector<rf::Candidate>& cs, te::Track& t, bool allowed)
    {
        for (auto& c : cs) if (c.track == &t) return c.allowed == allowed;
        return false;
    }

    static const rf::Candidate* find (const std::vector<rf::Candidate>& cs, te::Track& t)
    {
        for (auto& c : cs) if (c.track == &t) return &c;
        return nullptr;
    }

    static juce::String tapsOf (const rf::Candidate* c)
    {
        if (c == nullptr) return "not listed";
        juce::StringArray s;
        for (auto t : c->taps) s.add (rf::tapName (t));
        return s.joinIntoString (", ");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = newEdit (engine, dir, "recordfrom", 4);
        auto tracks = te::getAudioTracks (*edit);
        auto* source = tracks[0];   source->setName ("Source");
        auto* dest = tracks[1];     dest->setName ("Dest");
        auto* other = tracks[2];    other->setName ("Other");
        auto* keys = tracks[3];     keys->setName ("Keys");

        // the source: noise from 0.5 to 2.5 s, through a plug-in that delays it by 1,000 samples, one that quarters it,
        // then its fader at -6 dB
        juce::Random rng (192);
        juce::AudioBuffer<float> noise (2, (int) ((clipEnd - clipStart) * rate));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (c, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.5f);
        const auto noiseFile = dir.getChildFile ("recordfrom-noise.wav");
        writeWav (noiseFile, noise, rate, 32);
        source->insertWaveClip ("noise", noiseFile, { { te::TimePosition::fromSeconds (clipStart), te::TimePosition::fromSeconds (clipEnd) }, {} }, false);
        if (auto p = edit->getPluginCache().createNewPlugin (LatencyTestPlugin::xmlTypeName, {})) source->pluginList.insertPlugin (p, 0, nullptr);
        if (auto p = edit->getPluginCache().createNewPlugin (GainPlugin::xmlTypeName, {})) source->pluginList.insertPlugin (p, 1, nullptr);
        if (auto* vp = source->getVolumePlugin()) vp->setVolumeDb (-6.0f);

        // the instrument track: a MIDI clip and an instrument
        {
            const auto beats = edit->tempoSequence.toBeats (te::TimePosition::fromSeconds (clipStart));
            if (auto mc = keys->insertMIDIClip ({ te::TimePosition::fromSeconds (clipStart), te::TimePosition::fromSeconds (clipEnd) }, nullptr))
            {
                for (int n = 0; n < 4; ++n)
                    mc->getSequence().addNote (60 + n, te::BeatPosition::fromBeats (n * 0.5), te::BeatDuration::fromBeats (0.25), 100, 0, nullptr);
                juce::ignoreUnused (beats);
            }
            if (auto p = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) keys->pluginList.insertPlugin (p, 0, nullptr);
        }
        auto* bus = rt::createBus (*edit, "Verb Bus");
        auto* group = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr).get();
        group->setName ("Drums Group");
        group->state.setProperty (tonkori::groups::groupProp, true, nullptr);
        auto* vca = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr).get();
        vca->setName ("VCA 1");
        vca->state.setProperty (tonkori::links::vcaProp, true, nullptr);
        auto* folder = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr).get();
        folder->setName ("Basic Folder");
        folder->state.setProperty (tonkori::groups::groupProp, true, nullptr);
        folder->state.setProperty (tonkori::groups::basicProp, true, nullptr);

        //==============================================================================
        // the menu's list
        {
            const auto cs = rf::candidatesFor (*dest);
            const auto* s = find (cs, *source);
            const auto* k = find (cs, *keys);
            check (s != nullptr && s->allowed && ! s->midi && tapsOf (s) == "Pre FX, Post FX, Post Mixer",
                   "Record from a track: an audio track's input lists another audio track from Pre FX, Post FX and Post Mixer (" + tapsOf (s) + ")");
            check (k != nullptr && k->allowed && tapsOf (k) == "Post FX, Post Mixer",
                   "Record from a track: an instrument track is offered from Post FX and Post Mixer (before its plug-ins there is no sound yet: " + tapsOf (k) + ")");
            check (lists (cs, *bus, true) && lists (cs, *group, true),
                   "Record from a track: buses and groups are listed as sources");
            check (find (cs, *dest) == nullptr && find (cs, *vca) == nullptr && find (cs, *folder) == nullptr,
                   "Record from a track: the track itself, a VCA and a basic folder are not listed (no sound of their own to record)");
            check (rf::tapName (rf::Tap::preFx) == "Pre FX" && rf::tapName (rf::Tap::postFx) == "Post FX" && rf::tapName (rf::Tap::postMixer) == "Post Mixer",
                   "Record from a track: the three places are named as in Ableton (Pre FX, Post FX, Post Mixer)");
        }

        //==============================================================================
        // choosing one: the track's input becomes the source's, the label says so, and it is one undo step
        {
            auto& um = edit->getUndoManager();
            um.beginNewTransaction ("Track input");
            const bool set = rf::setSource (*dest, *source, rf::Tap::postFx, false, &um);
            const auto cur = rf::currentFor (*dest);
            check (set && cur.source == source && ! cur.midi && cur.tap == rf::Tap::postFx && rf::inputLabel (*dest) == juce::String::fromUTF8 ("Source \xc2\xb7 Post FX"),
                   "Record from a track: choosing Source from Post FX makes it Dest's input, labelled '" + rf::inputLabel (*dest) + "'");
            um.beginNewTransaction();
            um.undo();
            edit->dispatchPendingUpdatesSynchronously();
            check (rf::currentFor (*dest).source == nullptr && edit->getEditInputDevices().getDevicesForTargetTrack (*dest).isEmpty(),
                   "Record from a track: undo takes it back (Dest has no input again)");
            um.redo();
            edit->dispatchPendingUpdatesSynchronously();
            check (rf::currentFor (*dest).source == source && rf::currentFor (*dest).tap == rf::Tap::postFx, "Record from a track: redo puts it back");
        }

        //==============================================================================
        // the recordings: each place, sample for sample, in time
        {
            juce::AudioBuffer<float> pre (2, (int) (rate * seconds)), postFx (2, (int) (rate * seconds));
            pre.clear(); postFx.clear();
            for (int c = 0; c < 2; ++c)
            {
                pre.copyFrom (c, (int) (clipStart * rate), noise, c, 0, noise.getNumSamples());
                postFx.copyFrom (c, (int) (clipStart * rate), noise, c, 0, noise.getNumSamples());
            }
            postFx.applyGain (GainPlugin::gain);
            const auto postMixer = renderTracks (engine, *edit, { source }, dir.getChildFile ("recordfrom-postmixer.wav"), rate, seconds, false);

            // the device at this group's rate, and one pass not checked: the first recording of a session sets up its
            // files and threads, and the checked passes are about where each place takes its sound from
            prepareDevice (engine, *edit);
            {
                juce::String warm;
                rf::setSource (*dest, *source, rf::Tap::postMixer, false, nullptr);
                (void) recordPass (engine, *edit, *dest, warm);
            }

            struct Case { rf::Tap tap; const juce::AudioBuffer<float>* want; const char* what; };
            const Case cases[] = { { rf::Tap::preFx, &pre, "Pre FX records the clip as it plays, before the delay and the quarter gain" },
                                   { rf::Tap::postFx, &postFx, "Post FX records it after both plug-ins, before the fader" },
                                   { rf::Tap::postMixer, &postMixer, "Post Mixer records it after the fader and pan, as the track plays" } };
            for (auto& cs : cases)
            {
                edit->getUndoManager().beginNewTransaction ("Track input");
                rf::setSource (*dest, *source, cs.tap, false, &edit->getUndoManager());
                juce::String note;
                const auto got = recordPass (engine, *edit, *dest, note);
                const auto r = compare (got, *cs.want);
                std::cout << "        " << juce::String (rf::tapName (cs.tap)).paddedRight (' ', 11) << note << std::endl;
                check (r.first < 2.0e-6 && r.second == 0,
                       juce::String ("Record from a track: ") + cs.what + ", sample for sample and in time (" + gist (r) + ")");
            }

            // muted, the source still gives Pre FX and Post FX their sound (as in Ableton, muting acts in the mixer), and
            // Post Mixer none
            source->setMute (true);
            juce::String n1, n2, n3;
            rf::setSource (*dest, *source, rf::Tap::preFx, false, nullptr);
            const auto mutedPre = compare (recordPass (engine, *edit, *dest, n1), pre);
            rf::setSource (*dest, *source, rf::Tap::postFx, false, nullptr);
            const auto mutedPostFx = compare (recordPass (engine, *edit, *dest, n2), postFx);
            rf::setSource (*dest, *source, rf::Tap::postMixer, false, nullptr);
            const auto mutedPost = recordPass (engine, *edit, *dest, n3);
            check (mutedPre.first < 2.0e-6 && mutedPostFx.first < 2.0e-6 && mutedPost.getMagnitude (0, mutedPost.getNumSamples()) == 0.0f,
                   "Record from a track: with the source muted, Pre FX (" + gist (mutedPre) + ") and Post FX (" + gist (mutedPostFx)
                   + ") still record it, and Post Mixer records silence (peak " + juce::String (mutedPost.getMagnitude (0, mutedPost.getNumSamples()), 6) + ")");

            // and the muted source stays silent at the speakers while Dest records it from Pre FX (Dest not listening;
            // the instrument track, which would play, muted too)
            keys->setMute (true);
            rf::setSource (*dest, *source, rf::Tap::preFx, false, nullptr);
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest))
                in->getInputDevice().setMonitorMode (te::InputDevice::MonitorMode::off);
            float heard = 0.0f;
            {
                auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
                auto& transport = edit->getTransport();
                transport.ensureContextAllocated();
                settle (*edit);
                transport.setPosition (0_tp);
                transport.play (false);
                juce::AudioBuffer<float> buf (2, 512);
                juce::MidiBuffer midi;
                for (int b = 0; b < (int) (seconds * rate / 512); ++b)
                {
                    buf.clear();
                    hosted.processBlock (buf, midi);
                    heard = juce::jmax (heard, buf.getMagnitude (0, 512));
                    if (b % 16 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
                }
                transport.stop (false, true);
            }
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest))
                in->getInputDevice().setMonitorMode (te::InputDevice::MonitorMode::automatic);
            source->setMute (false);
            keys->setMute (false);
            check (heard == 0.0f, "Record from a track: muted, the source plays nothing to the speakers while another track records it from Pre FX (peak "
                                  + juce::String (heard, 6) + ")");
        }

        //==============================================================================
        // loops: never offered, never made
        {
            // Other records Dest; Dest may not then record Other (Other's sound would come back to it)
            rf::setSource (*other, *dest, rf::Tap::postMixer, false, nullptr);
            const auto cs = rf::candidatesFor (*dest);
            const auto* o = find (cs, *other);
            check (o != nullptr && ! o->allowed && o->why.containsIgnoreCase ("Dest"),
                   "Record from a track: a track that records this one is listed greyed, with the reason ('" + (o ? o->why : juce::String()) + "')");
            const bool refused = ! rf::setSource (*dest, *other, rf::Tap::postMixer, false, nullptr);
            check (refused && rf::currentFor (*dest).source == source,
                   "Record from a track: the model refuses it too, and Dest keeps its input");

            // Dest plays into the bus: the bus is not offered to Dest; and a track that records the bus can't send to it
            rt::setDestination (*dest, { "Verb Bus", bus, {}, false });
            check (lists (rf::candidatesFor (*dest), *bus, false),
                   "Record from a track: a bus the track plays into is greyed in its input menu");
            rt::setDestination (*dest, { "Master", nullptr, {}, true });
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*other)) (void) in->removeTarget (other->itemID, nullptr);
            rf::setSource (*other, *bus, rf::Tap::postMixer, false, nullptr);
            auto* send = rt::addSend (*other, rt::busNumberOf (*bus), false);
            bool offered = false;
            for (auto& d : rt::destinationsFor (*other)) offered = offered || d.track == bus;
            check (rf::currentFor (*other).source == bus && send == nullptr && rt::findSend (*other, rt::busNumberOf (*bus)) == nullptr && ! offered,
                   "Record from a track: a track that records a bus gets no send to it, and the bus is not offered as its output");
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*other)) (void) in->removeTarget (other->itemID, nullptr);

            // a side-chain: Other's compressor listens to Dest, so Dest may not record Other
            if (auto p = edit->getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {}))
            {
                other->pluginList.insertPlugin (p, 0, nullptr);
                p->setSidechainSourceID (dest->itemID);
            }
            check (lists (rf::candidatesFor (*dest), *other, false),
                   "Record from a track: a track whose plug-in listens to this one on its side-chain is greyed");
        }

        //==============================================================================
        // MIDI: a MIDI track's input lists the other MIDI tracks' MIDI, and records their notes
        {
            auto* notes = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr).get();
            notes->setName ("Notes");
            notes->insertMIDIClip ({ 0_tp, te::TimePosition::fromSeconds (0.1) }, nullptr);   // a MIDI track
            const auto cs = rf::candidatesFor (*notes);
            const auto* k = find (cs, *keys);
            check (k != nullptr && k->midi && k->allowed && find (cs, *source) == nullptr,
                   "Record from a track: a MIDI track's input lists the other MIDI tracks (their MIDI), and no audio track");
            for (auto* c : notes->getClips()) c->removeFromParent();
            notes->insertMIDIClip ({ 0_tp, te::TimePosition::fromSeconds (0.1) }, nullptr);
            rf::setSource (*notes, *keys, rf::Tap::postMixer, true, nullptr);
            check (rf::inputLabel (*notes) == "Keys (MIDI)", "Record from a track: its label is '" + rf::inputLabel (*notes) + "'");
        }

        //==============================================================================
        // kept with the session
        {
            rf::setSource (*dest, *source, rf::Tap::preFx, false, nullptr);
            te::EditFileOperations (*edit).save (true, true, false);
            const auto file = edit->editFileRetriever();
            auto again = te::loadEditFromFile (engine, file);
            again->getTransport().ensureContextAllocated();          // as the app does when it opens a session
            again->dispatchPendingUpdatesSynchronously();
            te::AudioTrack* d2 = nullptr;
            te::AudioTrack* s2 = nullptr;
            for (auto* t : te::getAudioTracks (*again)) { if (t->getName() == "Dest") d2 = t; if (t->getName() == "Source") s2 = t; }
            const auto cur = d2 != nullptr ? rf::currentFor (*d2) : rf::Current();
            check (d2 != nullptr && cur.source == s2 && cur.tap == rf::Tap::preFx,
                   "Record from a track: saved and opened again, Dest still records Source from Pre FX");
        }
    }
}

// Included at the end of MainComponent.cpp: the robot tester (see testing/RobotOptions.h).
// It drives the real app: commands, model edits, plug-ins, windows and the app's own dialogs.

class Robot : public tonkori::testing::RobotBase, private juce::Timer
{
public:
    explicit Robot (MainComponent& m) : mc (m), opt (tonkori::testing::robotOptions()), rng (opt.seed)
    {
        logFile = opt.dir.getChildFile ("robot.log");
        logFile.deleteFile();
        logStream = std::make_unique<juce::FileOutputStream> (logFile);
        out = opt.dir.getChildFile ("out");
        out.deleteRecursively();
        out.createDirectory();
        log ("robot " + opt.mode + ", seed " + juce::String (opt.seed) + ", " + juce::String (opt.seconds) + " s, step " + juce::String (opt.stepMs) + " ms");
        makeFixtures();
        buildActions();
        if (opt.mode == "filemenu") buildFileMenuScript();
        if (opt.mode == "menus") buildMenusScript();
        started = now();
        startTimer (opt.stepMs);
    }

    ~Robot() override { stopTimer(); tonkori::ui::insertMenuHook() = nullptr; removeFakeLibrary(); }

    /** The menus robot's stand-in plug-ins leave the library with it. */
    void removeFakeLibrary()
    {
        auto& list = mc.engine.getPluginManager().knownPluginList;
        for (auto& d : list.getTypes())
            if (d.fileOrIdentifier.startsWith ("/Library/Audio/Plug-Ins/Robot/")) list.removeType (d);
    }

private:
    MainComponent& mc;
    tonkori::testing::RobotOptions& opt;
    juce::Random rng;
    juce::File logFile, out, fixtures;
    std::unique_ptr<juce::FileOutputStream> logStream;
    double started = 0;
    bool busy = false, finished = false;
    int steps = 0, failures = 0, passes = 0;
    std::map<juce::String, int> counts;
    juce::StringArray report;

    static double now() { return juce::Time::getMillisecondCounterHiRes(); }

    void log (const juce::String& s)
    {
        const auto line = juce::String ((now() - started) / 1000.0, 2).paddedLeft (' ', 8) + "  " + s;
        std::cout << "[robot] " << line << std::endl;
        if (logStream != nullptr) { logStream->writeText (line + "\n", false, false, nullptr); logStream->flush(); }
    }

    //==============================================================================
    // Fixtures: audio and MIDI files to import
    juce::File tone, drums, midi, mono;

    void makeFixtures()
    {
        fixtures = opt.dir.getChildFile ("fixtures");
        fixtures.createDirectory();
        auto writeWav = [] (const juce::File& f, int channels, double seconds, std::function<float (int, int)> fn)
        {
            f.deleteFile();
            const double rate = 48000.0;
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            if (os == nullptr) return;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned) channels, 24, {}, 0));
            if (w == nullptr) return;
            os.release();
            juce::AudioBuffer<float> b (channels, (int) (seconds * rate));
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, fn (c, i));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        };
        tone = fixtures.getChildFile ("robot tone.wav");
        drums = fixtures.getChildFile ("robot drums.wav");
        mono = fixtures.getChildFile ("robot mono.wav");
        midi = fixtures.getChildFile ("robot notes.mid");
        writeWav (tone, 2, 6.0, [] (int c, int i) { return 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (c == 0 ? 440.0 : 660.0) * i / 48000.0); });
        juce::Random r (7);
        writeWav (drums, 2, 4.0, [&r] (int, int i) { const int k = i % 12000; return k < 2400 ? (r.nextFloat() * 2.0f - 1.0f) * 0.5f * (1.0f - k / 2400.0f) : 0.0f; });
        writeWav (mono, 1, 3.0, [] (int, int i) { return 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / 48000.0); });

        juce::MidiMessageSequence seq;
        const int notes[] { 60, 64, 67, 72, 67, 64, 60, 55 };
        for (int i = 0; i < 8; ++i)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, notes[i], (juce::uint8) 100), i * 240.0);
            seq.addEvent (juce::MidiMessage::noteOff (1, notes[i]), i * 240.0 + 200.0);
        }
        seq.updateMatchedPairs();
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (480);
        mf.addTrack (seq);
        midi.deleteFile();
        juce::FileOutputStream os (midi);
        mf.writeTo (os);
    }

    //==============================================================================
    // Model access
    te::Edit* edit() { return mc.edit.get(); }

    juce::Array<te::AudioTrack*> tracks() { return edit() ? te::getAudioTracks (*edit()) : juce::Array<te::AudioTrack*>(); }

    juce::Array<te::Clip*> clips()
    {
        juce::Array<te::Clip*> r;
        for (auto* t : tracks()) for (auto* c : t->getClips()) r.add (c);
        return r;
    }

    template <typename T> T* pick (const juce::Array<T*>& a) { return a.isEmpty() ? nullptr : a[rng.nextInt (a.size())]; }

    static bool isInternal (te::Plugin* p)
    {
        return dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr || dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr
            || dynamic_cast<te::AuxSendPlugin*> (p) != nullptr || dynamic_cast<te::AuxReturnPlugin*> (p) != nullptr;
    }

    juce::Array<te::Plugin*> userPlugins()
    {
        juce::Array<te::Plugin*> r;
        if (! edit()) return r;
        for (auto* t : tracks()) for (auto* p : t->pluginList) if (! isInternal (p)) r.add (p);
        for (auto* p : edit()->getMasterPluginList()) if (! isInternal (p)) r.add (p);
        return r;
    }

    double length() { return edit() ? juce::jmax (8.0, edit()->getLength().inSeconds()) : 8.0; }
    te::TimePosition randomTime() { return te::TimePosition::fromSeconds (rng.nextDouble() * length()); }

    void transaction (const juce::String& name) { if (edit()) edit()->getUndoManager().beginNewTransaction ("Robot: " + name); }

    void invoke (juce::CommandID id)
    {
        if (auto* def = findCommand (id)) log ("  command: " + juce::String (def->name));
        mc.commandManager.invokeDirectly (id, false);
    }

    //==============================================================================
    // Plug-ins to try: Tonkori's processors, the engine's own, and whatever the library knows
    // (on the Mac that includes Apple's Audio Units, real third-party code).
    struct PluginChoice { juce::String name, type; juce::PluginDescription desc; };
    std::vector<PluginChoice> pluginChoices;

    void collectPluginChoices()
    {
        if (! pluginChoices.empty()) return;
        for (auto& fx : tonkori::fx::catalogue())
        {
            if (auto proc = tonkori::fx::create (fx.info.id))
            {
                juce::PluginDescription d;
                proc->fillInPluginDescription (d);
                pluginChoices.push_back ({ fx.info.name, te::ExternalPlugin::xmlTypeName, d });
            }
        }
        for (auto& b : tonkori::ui::builtIns()) pluginChoices.push_back ({ b.name, b.type, {} });
        int third = 0;
        for (auto& d : mc.engine.getPluginManager().knownPluginList.getTypes())
            if (d.pluginFormatName != tonkori::fx::formatName && ! d.isInstrument && third++ < 40)
                pluginChoices.push_back ({ d.name + " (" + d.pluginFormatName + ")", te::ExternalPlugin::xmlTypeName, d });
       #if JUCE_MAC
        // Apple's Audio Units are on every Mac: real third-party code to host during playback.
        if (third == 0)
        {
            juce::AudioUnitPluginFormat au;
            juce::OwnedArray<juce::PluginDescription> found;
            for (auto& id : au.searchPathsForPlugins ({}, false, false))
                if (id.containsIgnoreCase ("appl") && found.size() < 16)
                    au.findAllTypesForFile (found, id);
            for (auto* d : found)
                if (! d->isInstrument) pluginChoices.push_back ({ d->name + " (AU)", te::ExternalPlugin::xmlTypeName, *d });
        }
       #endif
        log ("plug-ins to try: " + juce::String ((int) pluginChoices.size()));
    }

    te::Plugin::Ptr createPlugin (const PluginChoice& c)
    {
        if (! edit()) return {};
        return edit()->getPluginCache().createNewPlugin (c.type, c.desc);
    }

    //==============================================================================
    // Dialogs: answer file choosers, press alert buttons, wait for progress, close the rest
    struct Answer { juce::File file; bool cancel = false; };
    std::deque<Answer> answers;
    juce::Component* modalSeen = nullptr;
    double modalSince = 0;
    int fileStage = 0;
    Answer currentAnswer;

    template <typename T> static T* findChild (juce::Component* c)
    {
        if (c == nullptr) return nullptr;
        if (auto* t = dynamic_cast<T*> (c)) return t;
        for (auto* k : c->getChildren()) if (auto* t = findChild<T> (k)) return t;
        return nullptr;
    }

    static void collectButtons (juce::Component* c, juce::Array<juce::TextButton*>& r)
    {
        for (auto* k : c->getChildren())
        {
            if (auto* b = dynamic_cast<juce::TextButton*> (k)) r.add (b);
            collectButtons (k, r);
        }
    }

    bool press (juce::Component* box, std::function<bool (const juce::String&)> which)
    {
        juce::Array<juce::TextButton*> buttons;
        collectButtons (box, buttons);
        for (auto* b : buttons)
            if (b->isShowing() && b->isEnabled() && which (b->getButtonText()))
            {
                log ("  dialog '" + box->getName() + "': " + b->getButtonText());
                b->triggerClick();
                return true;
            }
        return false;
    }

    Answer chaosAnswer (const juce::String& title, bool save)
    {
        const auto t = title.toLowerCase();
        auto sessions = MainComponent::getSessionsFolder();
        if (save)
        {
            // "name the folder for the fileset": a new folder, never an existing one (the dialog refuses that)
            if (t.contains ("ddp")) return { out.getNonexistentChildFile ("chaos DDP " + juce::String (steps), {}, false) };
            if (t.contains ("stems") || t.contains ("folder")) return { out };
            return { out.getChildFile ("chaos " + juce::String (steps)) };
        }
        if (t.contains ("folder")) return { out };
        if (t.contains ("aaf"))
        {
            // Files whose clips sit near the session start: others (Pro Tools sessions starting at
            // 00:00:00:00 with clips at one hour) make every later export an hour long.
            static const char* nearStart[] { "PR_WAV_Internal.aaf", "PR_AIFF_Internal.aaf", "PR_Fades.aaf", "PR_Audio_Levels-noBTM.aaf",
                                             "MC_Fades.aaf", "MC_Audio_Levels.aaf", "MC_Markers.aaf", "MC_TC_25.aaf", "MC_TC_29.97_DF.aaf",
                                             "DR_Audio_Levels.aaf", "PR_WAV_External_sub_sub_directory_UTF8.aaf", "PT_UTF8_EssencePath.aaf" };
            const auto f = aafFixtures().getChildFile (nearStart[rng.nextInt ((int) std::size (nearStart))]);
            if (f.existsAsFile()) return { f };
            return { {}, true };
        }
        if (t.contains ("session") || t.contains ("tracks"))
        {
            auto list = sessions.findChildFiles (juce::File::findFiles, false, "*.tki");
            return list.isEmpty() ? Answer { {}, true } : Answer { list[rng.nextInt (list.size())] };
        }
        if (t.contains ("midi")) return { midi };
        if (t.contains ("ddp"))
        {
            auto list = out.findChildFiles (juce::File::findDirectories, false, "*DDP*");
            return list.isEmpty() ? Answer { {}, true } : Answer { list[0] };
        }
        if (t.contains ("video")) return { {}, true };
        if (t.contains ("audio") || t.contains ("import")) return { rng.nextBool() ? tone : (rng.nextBool() ? drums : mono) };
        return { {}, true };
    }

    /** Returns true while a modal dialog is up (no new actions then). */
    bool handleModal()
    {
        auto* mcm = juce::ModalComponentManager::getInstance();
        if (mcm->getNumModalComponents() == 0) { modalSeen = nullptr; return false; }
        auto* top = mcm->getModalComponent (0);
        if (top != modalSeen) { modalSeen = top; modalSince = now(); fileStage = 0; }
        const double age = now() - modalSince;

        // A dialog open for two minutes means something hangs (the robot's sessions are tiny): record it
        // as a failure and move on, so one stall can't end a run.
        if (age > 120000)
        {
            const auto what = "STALL: '" + top->getName() + "' was still open after 2 minutes";
            log (what);
            report.add (what);
            ++failures;
            juce::PopupMenu::dismissAllActiveMenus();
            top->exitModalState (0);
            modalSince = now();
            return true;
        }

        if (findChild<juce::ProgressBar> (top) != nullptr) return true;          // a job is running: wait

        if (auto* browser = findChild<juce::FileBrowserComponent> (top))
        {
            if (age < 150) return true;
            if (fileStage == 0)
            {
                if (! answers.empty()) { currentAnswer = answers.front(); answers.pop_front(); }
                else currentAnswer = opt.mode == "chaos" ? chaosAnswer (top->getName(), browser->isSaveMode()) : Answer { {}, true };
                fileStage = 1;
                if (currentAnswer.cancel || currentAnswer.file == juce::File())
                {
                    log ("  file dialog '" + top->getName() + "': cancel");
                    press (top, [] (const juce::String& s) { return s == "Cancel"; });
                    return true;
                }
                log ("  file dialog '" + top->getName() + "': " + currentAnswer.file.getFullPathName());
                browser->setRoot (currentAnswer.file.getParentDirectory());
                browser->setFileName (currentAnswer.file.getFileName());
                return true;
            }
            if (! browser->isSaveMode())
            {
                if (auto* list = findChild<juce::FileListComponent> (top)) list->setSelectedFile (currentAnswer.file);
                browser->setFileName (currentAnswer.file.getFileName());
            }
            const bool ready = browser->isSaveMode() || browser->getSelectedFile (0) == currentAnswer.file;
            if (age > 6000)
            {
                log ("  file dialog '" + top->getName() + "' didn't accept " + currentAnswer.file.getFullPathName() + ", cancelling");
                if (! press (top, [] (const juce::String& s) { return s == "Cancel"; })) top->exitModalState (0);
            }
            else if (ready && age > 400)
            {
                if (! press (top, [] (const juce::String& s) { return s == "Open" || s == "Save" || s == "OK" || s == "Choose"; }))
                    press (top, [] (const juce::String& s) { return s != "Cancel" && ! s.containsIgnoreCase ("folder"); });
            }
            else if (age > 4000)
            {
                log ("  file dialog: could not select " + currentAnswer.file.getFullPathName() + ", cancelling");
                press (top, [] (const juce::String& s) { return s == "Cancel"; });
            }
            return true;
        }

        if (auto* aw = dynamic_cast<juce::AlertWindow*> (top))
        {
            if (age < 200) return true;
            if (! press (aw, [] (const juce::String& s) { return s == "OK"; }))
                if (! press (aw, [] (const juce::String& s) { return s != "Cancel" && ! s.containsIgnoreCase ("finder") && ! s.containsIgnoreCase ("reveal"); }))
                    aw->exitModalState (0);
            return true;
        }

        if (age > 700)
        {
            log ("  closing modal '" + top->getName() + "'");
            juce::PopupMenu::dismissAllActiveMenus();
            top->exitModalState (0);
        }
        return true;
    }

    //==============================================================================
    void timerCallback() override
    {
        if (finished) return;
        if (handleModal()) { quietSince = now(); return; }
        if (busy) return;                                        // inside an action's nested loop
        const juce::ScopedValueSetter<bool> guard (busy, true);

        if (opt.mode == "filemenu" || opt.mode == "menus") { fileMenuTick(); return; }

        if ((now() - started) / 1000.0 > opt.seconds) { finish(); return; }
        chaosStep();
    }

    void finish()
    {
        finished = true;
        removeFakeLibrary();
        stopTimer();
        juce::String summary;
        summary << "robot " << opt.mode << " done: " << steps << " actions in " << juce::String ((now() - started) / 1000.0, 1) << " s";
        if (opt.mode == "filemenu" || opt.mode == "menus") summary << ", " << passes << " passed, " << failures << " failed";
        log (summary);
        for (auto& [k, n] : counts) log ("  " + juce::String (n).paddedLeft (' ', 5) + "  " + k);
        report.add (summary);
        opt.dir.getChildFile ("robot-report.txt").replaceWithText (report.joinIntoString ("\n") + "\n");
        if (auto* app = juce::JUCEApplicationBase::getInstance())
        {
            app->setApplicationReturnValue (failures);
            juce::MessageManager::callAsync ([] { if (auto* a = juce::JUCEApplicationBase::getInstance()) a->systemRequestedQuit(); });
        }
    }

    //==============================================================================
    // Chaos
    struct Action { juce::String name; double weight; std::function<void()> run; };
    std::vector<Action> actions;
    double totalWeight = 0;
    int recordingSteps = -1;

    void chaosStep()
    {
        ++steps;
        if (recordingSteps >= 0 && --recordingSteps < 0 && edit())
        {
            log ("stop recording");
            edit()->getTransport().stop (false, false);
        }
        double r = rng.nextDouble() * totalWeight;
        for (auto& a : actions)
        {
            r -= a.weight;
            if (r <= 0)
            {
                log ("#" + juce::String (steps) + " " + a.name);
                ++counts[a.name];
                a.run();
                return;
            }
        }
    }

    void add (const juce::String& name, double weight, std::function<void()> fn)
    {
        actions.push_back ({ name, weight, std::move (fn) });
        totalWeight += weight;
    }

    std::vector<juce::CommandID> commandPool()
    {
        static const std::set<juce::CommandID> skip { Cmd::burnCd, Cmd::fullScreen, Cmd::revealSession, Cmd::recLock, Cmd::pluginScanNew,
                                                      Cmd::pluginRescanAll, Cmd::pluginRetryFailed, Cmd::record, Cmd::bgRecSettings,
                                                      Cmd::importVideo, Cmd::exportVideo, Cmd::newSet, Cmd::openSet, Cmd::closeSession,
                                                      Cmd::revertToSaved, Cmd::insertInstrumentTrack, Cmd::pluginSearch,
                                                      Cmd::importAaf,       // an AAF at 01:00:00:00 lands an hour in: hour-long exports (the File menu robot covers it)
                                                      Cmd::exportAaf,       // writes a copy of all the media every time (the File menu robot covers it)
                                                      Cmd::importOmf, Cmd::exportOmf };   // as AAF (the File menu robot covers them)
        std::vector<juce::CommandID> v;
        juce::Array<juce::CommandID> all;
        mc.getAllCommands (all);
        for (auto id : all) if (! skip.count (id)) v.push_back (id);
        return v;
    }

    void buildActions()
    {
        add ("transport: play / stop", 5, [this]
        {
            if (! edit()) return;
            auto& tr = edit()->getTransport();
            if (tr.isPlaying()) { if (rng.nextInt (3) == 0) tr.stop (false, false); }
            else
            {
                if (rng.nextBool())
                {
                    const auto a = randomTime();
                    tr.setLoopRange ({ a, a + te::TimeDuration::fromSeconds (1.0 + rng.nextDouble() * 6.0) });
                    tr.looping = true;
                }
                tr.play (false);
            }
        });
        add ("transport: locate", 4, [this] { if (edit()) edit()->getTransport().setPosition (randomTime()); });
        add ("clip: move in time", 12, [this]
        {
            if (auto* c = pick (clips()))
            {
                transaction ("move clip");
                c->setStart (juce::jmax (0_tp, c->getPosition().getStart() + te::TimeDuration::fromSeconds (rng.nextDouble() * 6.0 - 3.0)), false, true);
            }
        });
        add ("clip: move to another track", 8, [this]
        {
            auto* c = pick (clips());
            auto* t = pick (tracks());
            if (c && t && c->getTrack() != t) { transaction ("move clip to track"); c->moveTo (*t); }
        });
        add ("clip: split", 5, [this]
        {
            if (auto* c = pick (clips()))
                if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack()))
                {
                    const auto r = c->getEditTimeRange();
                    if (r.getLength().inSeconds() > 0.2)
                    {
                        transaction ("split");
                        ct->splitClip (*c, r.getStart() + te::TimeDuration::fromSeconds (r.getLength().inSeconds() * (0.2 + 0.6 * rng.nextDouble())));
                    }
                }
        });
        add ("clip: duplicate", 4, [this]
        {
            if (auto* c = pick (clips()))
            {
                transaction ("duplicate");
                if (auto n = te::duplicateClip (*c)) n->setStart (c->getPosition().getEnd(), false, true);
            }
        });
        add ("clip: delete", 3, [this]
        {
            if (clips().size() < 4) return;
            if (auto* c = pick (clips())) { transaction ("delete clip"); c->removeFromParent(); }
        });
        add ("clip: gain and fades", 5, [this]
        {
            if (auto* c = dynamic_cast<te::AudioClipBase*> (pick (clips())))
            {
                transaction ("clip gain");
                c->setGainDB ((float) (rng.nextDouble() * 12.0 - 9.0));
                const double len = c->getPosition().getLength().inSeconds();
                c->setFadeIn (te::TimeDuration::fromSeconds (rng.nextDouble() * len * 0.4));
                c->setFadeOut (te::TimeDuration::fromSeconds (rng.nextDouble() * len * 0.4));
            }
        });
        add ("import audio", 3, [this]
        {
            auto* t = pick (tracks());
            if (t == nullptr) return;
            mc.importFile (rng.nextBool() ? tone : (rng.nextBool() ? drums : mono), randomTime(), t);
        });
        add ("midi clip with notes", 2, [this]
        {
            auto* t = pick (tracks());
            if (t == nullptr) return;
            transaction ("midi clip");
            const auto at = randomTime();
            if (auto mcl = t->insertMIDIClip ({ at, at + te::TimeDuration::fromSeconds (2.0) }, nullptr))
                for (int i = 0; i < 8; ++i)
                    mcl->getSequence().addNote (48 + rng.nextInt (24), te::BeatPosition::fromBeats (i * 0.5), te::BeatDuration::fromBeats (0.4), 100, 0, nullptr);
        });
        add ("select", 8, [this]
        {
            auto& sm = mc.selectionManager;
            switch (rng.nextInt (4))
            {
                case 0: if (auto* c = pick (clips())) sm.selectOnly (c); break;
                case 1: if (auto* t = pick (tracks())) sm.selectOnly (t); break;
                case 2: if (auto* c = pick (clips())) sm.addToSelection (c); break;
                default: sm.deselectAll(); break;
            }
            if (mc.view != nullptr && rng.nextInt (3) == 0)
            {
                const auto a = randomTime();
                mc.view->timeSelection = te::TimeRange (a, a + te::TimeDuration::fromSeconds (0.5 + rng.nextDouble() * 4));
                mc.view->changed();
            }
        });
        add ("menu command", 16, [this]
        {
            static auto pool = commandPool();
            if (pool.empty()) return;
            if (rng.nextBool()) if (auto* c = pick (clips())) mc.selectionManager.selectOnly (c);
            invoke (pool[(size_t) rng.nextInt ((int) pool.size())]);
        });
        add ("plug-in: insert", 10, [this]
        {
            collectPluginChoices();
            if (pluginChoices.empty() || ! edit()) return;
            const auto& c = pluginChoices[(size_t) rng.nextInt ((int) pluginChoices.size())];
            te::PluginList* list = nullptr;
            if (rng.nextInt (5) == 0) list = &edit()->getMasterPluginList();
            else if (auto* t = pick (tracks())) list = &t->pluginList;
            if (list == nullptr) return;
            log ("  plug-in: " + c.name);
            transaction ("insert plug-in");
            if (auto p = createPlugin (c))
            {
                list->insertPlugin (p, rng.nextInt (juce::jmax (1, list->size())), nullptr);
                if (rng.nextBool()) p->showWindowExplicitly();
            }
        });
        add ("plug-in: remove", 5, [this]
        {
            if (auto* p = pick (userPlugins())) { log ("  " + p->getName()); transaction ("remove plug-in"); p->deleteFromParent(); }
        });
        add ("plug-in: bypass", 4, [this] { if (auto* p = pick (userPlugins())) p->setEnabled (! p->isEnabled()); });
        add ("plug-in: move to another track", 3, [this]
        {
            auto* p = pick (userPlugins());
            auto* t = pick (tracks());
            if (p == nullptr || t == nullptr) return;
            te::Plugin::Ptr keep (p);
            transaction ("move plug-in");
            p->removeFromParent();
            t->pluginList.insertPlugin (keep, 0, nullptr);
        });
        add ("plug-in: parameters", 6, [this]
        {
            if (auto* p = pick (userPlugins()))
            {
                auto params = p->getAutomatableParameters();
                for (int i = 0; i < juce::jmin (4, params.size()); ++i)
                    if (auto* ap = params[rng.nextInt (params.size())])
                        ap->setParameter (ap->valueRange.convertFrom0to1 (rng.nextFloat()), juce::sendNotification);
            }
        });
        add ("plug-in: open editor", 5, [this] { if (auto* p = pick (userPlugins())) p->showWindowExplicitly(); });
        add ("plug-in: close editors", 3, [this]
        {
            for (auto* p : userPlugins()) if (p->windowState != nullptr) p->windowState->closeWindowExplicitly();
        });
        add ("track: add", 3, [this] { invoke (rng.nextBool() ? Cmd::insertAudioTrack : (rng.nextBool() ? Cmd::insertMidiTrack : Cmd::insertBus)); });
        add ("track: delete", 2, [this]
        {
            if (tracks().size() <= 2 || ! edit()) return;
            if (auto* t = pick (tracks())) { transaction ("delete track"); edit()->deleteTrack (t); }
        });
        add ("track: mute / solo / volume / pan", 5, [this]
        {
            if (auto* t = pick (tracks()))
            {
                switch (rng.nextInt (4))
                {
                    case 0: t->setMute (! t->isMuted (false)); break;
                    case 1: t->setSolo (! t->isSolo (false)); break;
                    case 2: if (auto* v = t->getVolumePlugin()) v->setVolumeDb ((float) (rng.nextDouble() * 18.0 - 15.0)); break;
                    default: if (auto* v = t->getVolumePlugin()) v->setPan ((float) (rng.nextDouble() * 2.0 - 1.0)); break;
                }
            }
        });
        add ("automation points", 2, [this]
        {
            if (auto* t = pick (tracks()))
                if (auto* v = t->getVolumePlugin())
                {
                    transaction ("automation");
                    auto& curve = v->volParam->getCurve();
                    for (int i = 0; i < 4; ++i)
                        curve.addPoint (randomTime(), rng.nextFloat(), 0.0f, &edit()->getUndoManager());
                }
        });
        add ("undo", 6, [this]
        {
            if (! edit()) return;
            for (int i = rng.nextInt (5) + 1; --i >= 0;) edit()->getUndoManager().undo();
        });
        add ("redo", 3, [this] { if (edit()) for (int i = rng.nextInt (3) + 1; --i >= 0;) edit()->getUndoManager().redo(); });
        add ("view: mixer / inspector", 3, [this] { invoke (rng.nextBool() ? Cmd::toggleMixer : Cmd::toggleInspector); });
        add ("view: zoom / scroll", 3, [this]
        {
            invoke (rng.nextBool() ? Cmd::zoomIn : (rng.nextBool() ? Cmd::zoomOut : Cmd::fitWidth));
        });
        add ("window: resize", 1, [this]
        {
            if (auto* w = mc.getTopLevelComponent())
                w->setSize (900 + rng.nextInt (700), 520 + rng.nextInt (450));
        });
        add ("window: tool windows", 3, [this]
        {
            const juce::CommandID ids[] { Cmd::meterBridge, Cmd::loudnessWindow, Cmd::cdWindow, Cmd::markerList, Cmd::takeLog, Cmd::showCdStrip, Cmd::showTempoTrack };
            invoke (ids[rng.nextInt ((int) std::size (ids))]);
        });
        add ("cd layout from clips", 1, [this]
        {
            if (! edit()) return;
            transaction ("cd tracks");
            tonkori::cdlayout::tracksFromClips (*edit(), te::getAllTracks (*edit()));
        });
        add ("record a few seconds", 0.7, [this]
        {
            if (! edit() || recordingSteps >= 0) return;
            if (auto* t = pick (tracks()))
            {
                mc.selectionManager.selectOnly (t);
                invoke (Cmd::armSelected);
                invoke (Cmd::record);
                recordingSteps = 20 + rng.nextInt (60);
            }
        });
        add ("session: save", 2, [this] { invoke (Cmd::save); });
        add ("session: reload while playing", 0.6, [this]
        {
            if (! edit()) return;
            const auto f = tonkori::session::editFile (*edit());
            mc.saveCurrentEdit();
            mc.loadEdit (f);
            if (edit()) edit()->getTransport().play (false);
        });
        add ("session: new / open", 0.4, [this]
        {
            if (rng.nextBool())
            {
                answers.push_back ({ MainComponent::getSessionsFolder().getChildFile ("Robot " + juce::String (steps)) });
                invoke (Cmd::newSet);
            }
            else invoke (Cmd::openSet);
        });
        add ("export mix (short range)", 0.3, [this]
        {
            if (! edit() || mc.view == nullptr) return;
            const auto a = randomTime();
            mc.view->timeSelection = te::TimeRange (a, a + te::TimeDuration::fromSeconds (1.0));
            invoke (Cmd::exportAudio);
        });
    }

    //==============================================================================
    // File menu script
    struct Step
    {
        juce::String name;
        std::function<void()> act;
        std::function<juce::String()> check;    // empty: passed
        int waitMs = 1000;
    };
    std::vector<Step> script;
    size_t stepIndex = 0;
    bool stepStarted = false;
    double stepAt = 0, quietSince = 0;

    void answer (const juce::File& f) { answers.push_back ({ f }); }
    juce::File current() { return edit() ? tonkori::session::editFile (*edit()) : juce::File(); }
    juce::File sessions() { return MainComponent::getSessionsFolder(); }

    void S (const juce::String& name, std::function<void()> act, std::function<juce::String()> check, int waitMs = 1000)
    {
        script.push_back ({ name, std::move (act), std::move (check), waitMs });
    }

    static juce::String expectFile (const juce::File& f, const juce::String& what = {})
    {
        return f.existsAsFile() && f.getSize() > 0 ? juce::String() : (what.isNotEmpty() ? what : f.getFileName()) + " was not written";
    }

    int countMidiClips()
    {
        int n = 0;
        for (auto* c : clips()) if (dynamic_cast<te::MidiClip*> (c)) ++n;
        return n;
    }

    /** LibAAF's reference AAFs, in the source tree (the robot runs from the build tree). */
    static juce::File aafFixtures()
    {
       #ifdef TONKORI_SOURCE_DIR
        return juce::File (TONKORI_SOURCE_DIR).getChildFile ("libs/libaaf/test/aaf");
       #else
        return {};
       #endif
    }

    bool hasTrackNamed (const juce::String& name)
    {
        for (auto* t : tracks()) if (t->getName() == name) return true;
        return false;
    }

    bool runMenuItem (const juce::PopupMenu& m, const juce::String& textStart)
    {
        for (juce::PopupMenu::MenuItemIterator it (m, true); it.next();)
        {
            auto& item = it.getItem();
            if (item.isEnabled && item.action && (textStart.isEmpty() || item.text.startsWith (textStart))) { item.action(); return true; }
        }
        return false;
    }

    int tracksBefore = 0;

    void buildFileMenuScript()
    {
        namespace ss = tonkori::session;
        auto stems = out.getChildFile ("stems");
        auto clipsDir = out.getChildFile ("clips");

        S ("New Session (.tki)", [this] { answer (sessions().getChildFile ("FM Session")); invoke (Cmd::newSet); },
           [this] { auto f = current(); return f == sessions().getChildFile ("FM Session.tki") && f.existsAsFile() ? juce::String() : "current session is " + f.getFullPathName(); });
        S ("Import Audio", [this] { answer (tone); invoke (Cmd::importAudio); },
           [this] { return clips().isEmpty() ? juce::String ("no clip after import") : juce::String(); }, 2000);
        S ("Import Audio (mono)", [this] { answer (mono); invoke (Cmd::importAudio); },
           [this] { return clips().size() < 2 ? juce::String ("second clip missing") : juce::String(); }, 2000);
        S ("Import MIDI File", [this] { answer (midi); invoke (Cmd::importMidi); },
           [this] { return countMidiClips() == 0 ? juce::String ("no MIDI clip") : juce::String(); }, 1500);
        S ("Save", [this] { invoke (Cmd::save); },
           [this] { return current().loadFileAsString().contains ("robot tone") ? juce::String() : "the saved file has no clip"; });
        S ("Save again keeps a backup", [this] { invoke (Cmd::save); },
           [this] { return ss::backups (current()).size() >= 1 ? juce::String() : "no backup in Session File Backups"; });
        S ("Save As", [this] { answer (sessions().getChildFile ("FM Save As")); invoke (Cmd::saveAs); },
           [this] { auto f = current(); return f == sessions().getChildFile ("FM Save As.tki") && f.loadFileAsString().contains ("robot tone") ? juce::String() : "current session is " + f.getFullPathName(); }, 2000);
        S ("Save a Copy", [this] { answer (sessions().getChildFile ("FM Copy")); invoke (Cmd::saveCopy); },
           [this] { auto c = sessions().getChildFile ("FM Copy.tki");
                    if (! c.existsAsFile()) return juce::String ("FM Copy.tki missing");
                    return current().getFileName() == "FM Save As.tki" ? juce::String() : "the copy became the current session"; });
        S ("Save a Copy with All Audio", [this] { answer (sessions().getChildFile ("FM Collected")); invoke (Cmd::saveCopyWithMedia); },
           [this] { auto d = sessions().getChildFile ("FM Collected");
                    if (! d.getChildFile ("FM Collected.tki").existsAsFile()) return juce::String ("FM Collected/FM Collected.tki missing");
                    return d.getChildFile ("Audio Files").getChildFile (tone.getFileName()).existsAsFile() ? juce::String() : "audio not collected"; });
        S ("Save as Template", [this] { invoke (Cmd::saveTemplate); },
           [this] { return ss::templatesFolder().getChildFile ("FM Save As template.tki").existsAsFile() ? juce::String() : "template file missing"; });
        S ("New from Template", [this]
           {
               answer (sessions().getChildFile ("FM From Template"));
               if (! runMenuItem (mc.templatesMenu(), "FM Save As template")) log ("  template menu item not found");
           },
           [this] { auto f = current();
                    if (f.getFileName() != "FM From Template.tki") return "current session is " + f.getFileName();
                    return clips().isEmpty() && ! tracks().isEmpty() ? juce::String() : "template session should have tracks and no clips"; }, 2000);
        S ("Open Session", [this] { answer (sessions().getChildFile ("FM Save As.tki")); invoke (Cmd::openSet); },
           [this] { return current().getFileName() == "FM Save As.tki" && ! clips().isEmpty() ? juce::String() : "current session is " + current().getFileName(); }, 2000);
        S ("Import Tracks from Session", [this] { tracksBefore = tracks().size(); answer (sessions().getChildFile ("FM Copy.tki")); invoke (Cmd::importTracks); },
           [this] { return tracks().size() > tracksBefore ? juce::String() : "no tracks imported"; }, 1500);
        S ("Add a marker", [this] { invoke (Cmd::addMarker); },
           [this] { return edit()->getMarkerManager().getMarkers().isEmpty() ? juce::String ("no marker") : juce::String(); });
        S ("Export Markers (CSV)", [this] { answer (out.getChildFile ("FM markers")); invoke (Cmd::exportMarkers); },
           [this] { return expectFile (out.getChildFile ("FM markers.csv")); });
        S ("Export Clip List (CSV)", [this] { answer (out.getChildFile ("FM clips")); invoke (Cmd::exportClipList); },
           [this] { auto f = out.getChildFile ("FM clips.csv");
                    return f.existsAsFile() && juce::StringArray::fromLines (f.loadFileAsString().trim()).size() > 1 ? juce::String() : "clip list empty or missing"; });
        S ("Export MIDI File", [this] { answer (out.getChildFile ("FM midi")); invoke (Cmd::exportMidi); },
           [this] { auto f = out.getChildFile ("FM midi.mid");
                    juce::FileInputStream in (f);
                    juce::MidiFile mf;
                    return in.openedOk() && mf.readFrom (in) && mf.getNumTracks() > 0 ? juce::String() : "MIDI file missing or unreadable"; }, 2500);
        S ("Export Selected Clips as Files", [this, clipsDir]
           {
               clipsDir.createDirectory();
               for (auto* c : clips()) if (dynamic_cast<te::AudioClipBase*> (c)) { mc.selectionManager.selectOnly (c); break; }
               answer (clipsDir);
               invoke (Cmd::exportClips);
           },
           [clipsDir] { return clipsDir.findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty() ? juce::String ("no clip file") : juce::String(); }, 3000);
        S ("Export Mix", [this] { mc.props().setValue ("tkExportRate", 0); if (mc.view) mc.view->timeSelection.reset(); answer (out.getChildFile ("FM Mix")); invoke (Cmd::exportAudio); },
           [this] { return checkWav (out.getChildFile ("FM Mix.wav"), 0); }, 4000);
        S ("Export Mix converted to 44.1 kHz", [this] { mc.props().setValue ("tkExportRate", 1); answer (out.getChildFile ("FM Mix 44k")); invoke (Cmd::exportAudio); },
           [this] { auto r = checkWav (out.getChildFile ("FM Mix 44k.wav"), 44100); mc.props().setValue ("tkExportRate", 0); return r; }, 5000);
        S ("Export Stems", [this, stems] { stems.createDirectory(); answer (stems); invoke (Cmd::exportStems); },
           [stems] { auto f = stems.findChildFiles (juce::File::findFiles, true, "*.wav"); return f.size() >= 2 ? juce::String() : "stems: " + juce::String (f.size()) + " files"; }, 6000);
        S ("Export AAF (linked media)", [this] { answer (out.getChildFile ("FM AAF.aaf")); invoke (Cmd::exportAaf); },
           [this]
           {
               const auto aaf = out.getChildFile ("FM AAF.aaf");
               if (auto e = expectFile (aaf); e.isNotEmpty()) return e;
               const auto look = tonkori::exchange::inspectAaf (aaf);
               if (! look.ok) return "LibAAF can't read it: " + look.error;
               int clips = 0;
               for (auto* t : tracks()) for (auto* c : t->getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr && ! c->isMuted()) ++clips;
               if (look.clips < clips) return "the AAF has " + juce::String (look.clips) + " clips, the session " + juce::String (clips);
               if (out.getChildFile ("FM AAF Media").findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty()) return juce::String ("no media beside it");
               return juce::String();
           }, 8000);
        S ("Export OMF (embedded media)", [this] { mc.props().setValue ("tkOmfEmbed", 1); answer (out.getChildFile ("FM OMF.omf")); invoke (Cmd::exportOmf); },
           [this]
           {
               const auto omf = out.getChildFile ("FM OMF.omf");
               if (auto e = expectFile (omf); e.isNotEmpty()) return e;
               const auto look = tonkori::exchange::inspectOmf (omf);
               if (! look.ok) return "can't read it back: " + look.error;
               int clips = 0;
               for (auto* t : tracks()) for (auto* c : t->getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr && ! c->isMuted()) ++clips;
               if (look.clips < clips) return "the OMF has " + juce::String (look.clips) + " clips, the session " + juce::String (clips);
               if (out.getChildFile ("FM OMF Media").exists()) return juce::String ("media left beside an embedded OMF");
               return juce::String();
           }, 8000);
        S ("Import OMF (the one just exported, embedded media)", [this]
           {
               tracksBefore = tracks().size();
               answer (out.getChildFile ("FM OMF.omf"));
               invoke (Cmd::importOmf);
           },
           [this]
           {
               const auto look = tonkori::exchange::inspectOmf (out.getChildFile ("FM OMF.omf"));
               if (tracks().size() != tracksBefore + look.tracks) return "tracks " + juce::String (tracks().size()) + ", expected " + juce::String (tracksBefore + look.tracks);
               const auto media = current().getParentDirectory().getChildFile ("FM OMF (OMF media)");
               if (media.findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty()) return juce::String ("the embedded media wasn't extracted");
               return juce::String();
           }, 6000);
        S ("Timecode Sync settings, chase LTC with no timecode, then off", [this]
           {
               invoke (Cmd::syncSettings);              // the dialog: Save keeps the settings
               if (mc.sync != nullptr)
               {
                   auto s = mc.sync->getSettings();
                   s.chase = tonkori::sync::SyncController::Source::ltc;
                   s.ltcChannel = 0;
                   mc.sync->setSettings (s);
               }
           },
           [this]
           {
               if (mc.sync == nullptr) return juce::String ("no sync controller");
               const auto st = mc.sync->getStatus();
               const bool waiting = st.state != tonkori::sync::Chase::State::locked && ! mc.edit->getTransport().isPlaying();
               auto s = mc.sync->getSettings();
               s.chase = tonkori::sync::SyncController::Source::off;
               mc.sync->setSettings (s);
               return waiting ? juce::String() : juce::String ("chased a 440 Hz sine as if it were LTC");
           }, 2500);
        S ("Chase LTC from the audio input (25 fps from 01:00:10:00)", [this]
           {
               tonkori::tc::setRate (*edit(), tonkori::tc::r25, nullptr);
               tonkori::tc::setStart (*edit(), 3600.0, nullptr);
               auto enc = std::make_shared<tonkori::ltc::Encoder>();
               auto t0 = std::make_shared<double> (-1.0);
               {
                   const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
                   tonkori::audio::VirtualAudioDevice::inputSource() = [enc, t0] (float* const* ins, int numIns, int n, double rate)
                   {
                       if (*t0 < 0) { enc->prepare (rate); enc->fpsRate = tonkori::ltc::Rate::fps25; enc->level = 0.5f; *t0 = 0; }
                       enc->render (ins[0], n, 3610.0 + *t0);
                       for (int c = 1; c < numIns; ++c) juce::FloatVectorOperations::clear (ins[c], n);
                       *t0 += n / rate;
                   };
               }
               auto s = mc.sync->getSettings();
               s.chase = tonkori::sync::SyncController::Source::ltc;
               s.ltcChannel = 0;
               s.offsetSeconds = 0;
               mc.sync->setSettings (s);
           },
           [this]
           {
               const auto st = mc.sync->getStatus();
               auto& t = mc.edit->getTransport();
               juce::String result;
               if (! st.haveIncoming) result = "no LTC read";
               else if (st.state != tonkori::sync::Chase::State::locked || ! t.isPlaying())
                   result = "not locked (state " + juce::String ((int) st.state) + ", playing " + juce::String ((int) t.isPlaying()) + ")";
               else
               {
                   // where it plays against where the LTC says it should
                   const double expected = st.incoming - 3600.0;
                   const double at = t.getPosition().inSeconds();
                   if (std::abs (st.errorMs) > 20.0 || std::abs (at - expected) > 0.25)
                       result = "locked " + juce::String (st.errorMs, 1) + " ms off; at " + juce::String (at, 3) + " s, LTC says " + juce::String (expected, 3);
               }
               log ("  LTC chase: incoming " + juce::String (st.incoming - 3600.0, 3) + " s, error " + juce::String (st.errorMs, 2) + " ms, relocks " + juce::String (st.relocks));
               {
                   const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
                   tonkori::audio::VirtualAudioDevice::inputSource() = nullptr;
               }
               return result;
           }, 4000);
        S ("Chase stops when the LTC stops", [] {},
           [this]
           {
               const bool stopped = ! mc.edit->getTransport().isPlaying();
               auto s = mc.sync->getSettings();
               s.chase = tonkori::sync::SyncController::Source::off;
               mc.sync->setSettings (s);
               return stopped ? juce::String() : juce::String ("still playing after the LTC stopped");
           }, 1500);
        S ("CD layout from the clips", [this] { transaction ("cd"); tonkori::cdlayout::tracksFromClips (*edit(), te::getAllTracks (*edit())); },
           [this] { return tonkori::cdlayout::read (*edit()).tracks.empty() ? juce::String ("no CD tracks") : juce::String(); }, 300);
        S ("Export DDP Image", [this] { answer (out.getChildFile ("FM DDP")); invoke (Cmd::exportDdp); },
           [this] { auto r = tonkori::cd::readFileset (out.getChildFile ("FM DDP"), true);
                    if (! r.ok()) return "DDP: " + r.error;
                    return r.checksumsOk() ? juce::String() : juce::String ("DDP checksums fail"); }, 6000);
        S ("Export CD Image (WAV + Cue)", [this] { answer (out.getChildFile ("FM CD")); invoke (Cmd::exportCdWav); },
           [this] { if (auto e = expectFile (out.getChildFile ("FM CD.cue")); e.isNotEmpty()) return e;
                    return checkWav (out.getChildFile ("FM CD.wav"), 44100); }, 6000);
        S ("Verify DDP Image", [this] { answer (out.getChildFile ("FM DDP")); invoke (Cmd::verifyDdp); }, [] { return juce::String(); }, 2500);
        S ("Import DDP Image", [this] { answer (out.getChildFile ("FM DDP")); invoke (Cmd::importDdp); },
           [this] { return hasTrackNamed ("FM DDP") ? juce::String() : "no track from the DDP"; }, 3500);
        S ("Burn Audio CD (no drive here: must not crash)", [this] { invoke (Cmd::burnCd); }, [] { return juce::String(); }, 1500);
        S ("Import AAF (Premiere, embedded media)", [this]
           {
               tracksBefore = tracks().size();
               answer (aafFixtures().getChildFile ("PR_WAV_Internal.aaf"));
               invoke (Cmd::importAaf);
           },
           [this]
           {
               if (! aafFixtures().isDirectory()) return juce::String();        // not in a build tree
               const auto media = current().getParentDirectory().getChildFile ("PR_WAV_Internal (AAF media)");
               if (tracks().size() != tracksBefore + 1) return "tracks " + juce::String (tracks().size()) + ", expected " + juce::String (tracksBefore + 1);
               if (media.findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty()) return juce::String ("the embedded media wasn't extracted");
               return juce::String();
           }, 3500);
        S ("Session Info", [this] { invoke (Cmd::sessionInfo); }, [] { return juce::String(); });
        S ("Revert to Saved", [this]
           {
               invoke (Cmd::save);
               tracksBefore = tracks().size();
               invoke (Cmd::insertAudioTrack);
               invoke (Cmd::revertToSaved);
           },
           [this] { return tracks().size() == tracksBefore ? juce::String() : "track count " + juce::String (tracks().size()) + ", saved " + juce::String (tracksBefore); }, 2000);
        S ("Revert to a backup", [this] { if (! runMenuItem (mc.backupsMenu(), {})) log ("  no backup item"); },
           [this] { return current().getFileName() == "FM Save As.tki" ? juce::String() : "current session is " + current().getFileName(); }, 2000);
        S ("New Session from AAF (Media Composer, 29.97 drop-frame)", [this]
           {
               invoke (Cmd::save);
               answer (aafFixtures().getChildFile ("MC_TC_29.97_DF.aaf"));
               invoke (Cmd::newFromAaf);
           },
           [this]
           {
               if (! aafFixtures().isDirectory()) return juce::String();
               if (! current().hasFileExtension ("tki") || ! current().getFileName().startsWithIgnoreCase ("MC_TC")) return "current session is " + current().getFileName();
               const auto& rate = tonkori::tc::rateOf (*mc.edit);
               const auto label = tonkori::tc::format (*mc.edit, te::TimePosition());
               if (juce::String (rate.name) != "29.97 drop" || label != "01:00:00;00") return "timecode " + juce::String (rate.name) + " " + label;
               const auto look = tonkori::exchange::inspectAaf (aafFixtures().getChildFile ("MC_TC_29.97_DF.aaf"));
               int clips = 0;
               for (auto* t : tracks()) clips += t->getClips().size();
               if (tracks().size() != look.tracks || clips != look.clips)
                   return "tracks " + juce::String (tracks().size()) + ", clips " + juce::String (clips) + " (the AAF has "
                          + juce::String (look.tracks) + " and " + juce::String (look.clips) + ")";
               return juce::String();
           }, 3500);
        S ("New Session from OMF (the one exported)", [this]
           {
               invoke (Cmd::save);
               answer (out.getChildFile ("FM OMF.omf"));
               invoke (Cmd::newFromOmf);
           },
           [this]
           {
               if (! current().getFileName().startsWithIgnoreCase ("FM OMF")) return "current session is " + current().getFileName();
               const auto look = tonkori::exchange::inspectOmf (out.getChildFile ("FM OMF.omf"));
               int clips = 0;
               for (auto* t : tracks()) clips += t->getClips().size();
               if (tracks().size() != look.tracks || clips != look.clips)
                   return "tracks " + juce::String (tracks().size()) + ", clips " + juce::String (clips) + " (the OMF has "
                          + juce::String (look.tracks) + " and " + juce::String (look.clips) + ")";
               return juce::String();
           }, 5000);
        S ("Close Session", [this] { invoke (Cmd::closeSession); },
           [this] { auto f = current(); return f.getFileName().startsWith ("Untitled") && f.hasFileExtension ("tki") ? juce::String() : "current session is " + f.getFileName(); }, 1500);
        S ("Open a legacy .tracktionedit session", [this]
           {
               auto legacy = sessions().getChildFile ("FM Legacy.tracktionedit");
               sessions().getChildFile ("FM Save As.tki").copyFileTo (legacy);
               sessions().getChildFile ("FM Legacy.tki").deleteFile();
               answer (legacy);
               invoke (Cmd::openSet);
           },
           [this] { auto f = current();
                    if (f != sessions().getChildFile ("FM Legacy.tki")) return "current session is " + f.getFileName();
                    if (! sessions().getChildFile ("FM Legacy.tracktionedit").existsAsFile()) return juce::String ("the original was not kept");
                    return clips().isEmpty() ? juce::String ("the converted session lost its clips") : juce::String(); }, 2000);
        S ("Settings window", [this] { invoke (Cmd::settings); }, [this] { return closeWindowNamed ("Settings", 0); }, 1200);
        S ("Latency & Sync (Settings, tab 2)", [this] { invoke (Cmd::latencySettings); }, [this] { return closeWindowNamed ("Settings", 1); }, 1200);
        S ("Keyboard Shortcuts (Settings, tab 3)", [this] { invoke (Cmd::shortcutSettings); }, [this] { return closeWindowNamed ("Settings", 2); }, 1200);
        S ("Plug-in Manager window", [this] { invoke (Cmd::pluginList); }, [this] { return closeWindowNamed ("Plug-in"); }, 1200);
        S ("Import Video (cancelled)", [this] { answers.push_back ({ {}, true }); invoke (Cmd::importVideo); }, [] { return juce::String(); }, 1000);
        S ("Save on the way out", [this] { invoke (Cmd::save); }, [this] { return expectFile (current()); });
    }

    juce::String checkWav (const juce::File& f, int rate)
    {
        std::unique_ptr<juce::AudioFormatReader> r (f.existsAsFile() ? mc.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f) : nullptr);
        if (r == nullptr) return f.getFileName() + " missing or unreadable";
        if (r->lengthInSamples <= 0) return f.getFileName() + " is empty";
        if (rate > 0 && (int) r->sampleRate != rate) return f.getFileName() + " is " + juce::String (r->sampleRate) + " Hz, expected " + juce::String (rate);
        return {};
    }

    juce::String closeWindowNamed (const juce::String& part, int tab = -1)
    {
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i))
                if (w->getName().containsIgnoreCase (part) && w->isVisible())
                {
                    if (tab >= 0)
                        if (auto* tabs = findChild<juce::TabbedComponent> (w); tabs != nullptr && tabs->getCurrentTabIndex() != tab)
                            return "opened on tab " + juce::String (tabs->getCurrentTabIndex() + 1) + ", expected " + juce::String (tab + 1);
                    if (auto* dw = dynamic_cast<juce::DocumentWindow*> (w)) dw->closeButtonPressed();
                    else w->setVisible (false);
                    return {};
                }
        return "no window named like '" + part + "'";
    }

    //==============================================================================
    // Menus script: what a person does live, with the session playing: the mixer strips' insert
    // menus (master and tracks, every built-in), then every command in every menu.
    static juce::Button* findButtonIn (juce::Component* c, const juce::String& id)
    {
        if (c == nullptr) return nullptr;
        if (c->getComponentID() == id && c->isShowing())
            if (auto* b = dynamic_cast<juce::Button*> (c)) return b;
        for (auto* k : c->getChildren()) if (auto* b = findButtonIn (k, id)) return b;
        return nullptr;
    }

    /** A showing button by component ID, in any window (the mixer may float in its own). */
    static juce::Button* findButton (juce::Component*, const juce::String& id)
    {
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i)
            if (auto* b = findButtonIn (desktop.getComponent (i), id)) return b;
        return nullptr;
    }

    /** Runs the item at a path of submenu names ("Tonkori Built-in", "Dynamics", "Compressor"). */
    static bool runMenuPath (const juce::PopupMenu& m, juce::StringArray path)
    {
        if (path.isEmpty()) return false;
        for (juce::PopupMenu::MenuItemIterator it (m, false); it.next();)
        {
            auto& item = it.getItem();
            if (item.text != path[0]) continue;
            if (path.size() == 1)
            {
                if (! item.isEnabled || ! item.action) return false;
                item.action();
                return true;
            }
            if (item.subMenu != nullptr) { path.remove (0); return runMenuPath (*item.subMenu, path); }
        }
        return false;
    }

    bool isPlaying() { return edit() != nullptr && edit()->getTransport().isPlaying(); }

    void playLooping()
    {
        if (! edit()) return;
        auto& tr = edit()->getTransport();
        tr.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (6.0) });
        tr.looping = true;
        if (! tr.isPlaying()) tr.play (false);
    }

    int pluginsOn (bool master)
    {
        if (! edit()) return -1;
        if (master) return edit()->getMasterPluginList().size();
        auto t = tracks();
        return t.isEmpty() ? -1 : t[0]->pluginList.size();
    }

    int pluginsBefore = 0;
    bool menuItemRan = false;

    /** Clicks a mixer strip's + button; the menu it builds goes to the hook, and the item is chosen
        afterwards, from the message loop, as when a person picks it. */
    /** Plug-in editors closed, as a person closes one before opening the next (dozens left open
        overwhelmed the build Mac's virtual graphics driver). */
    void closePluginEditors()
    {
        for (auto* p : userPlugins())
            if (p->windowState != nullptr) p->windowState->closeWindowExplicitly();
    }

    void insertFromStrip (bool master, const juce::StringArray& path)
    {
        closePluginEditors();
        pluginsBefore = pluginsOn (master);
        menuItemRan = false;
        auto* b = findButton (&mc, master ? "mixer.addInsert.master" : "mixer.addInsert");
        if (b == nullptr) { log ("  no + button showing"); return; }
        tonkori::ui::insertMenuHook() = [this, path] (const juce::PopupMenu& m)
        {
            auto* self = this;
            const auto where = path;                              // copies: clearing the hook destroys this lambda
            const juce::PopupMenu menu (m);
            tonkori::ui::insertMenuHook() = nullptr;
            juce::MessageManager::callAsync ([self, menu, where] { self->menuItemRan = runMenuPath (menu, where); });
        };
        b->triggerClick();
    }

    /** A library like a studio Mac's: 300 plug-ins, one vendor with 120, several categories over 28.
        The descriptions don't load (no files); they exercise the menus built from them. */
    void fakeLibrary()
    {
        auto& list = mc.engine.getPluginManager().knownPluginList;
        const char* cats[] { "Dynamics", "EQ", "Reverb", "Delay", "Distortion", "Modulation" };
        for (int i = 0; i < 300; ++i)
        {
            juce::PluginDescription d;
            d.manufacturerName = i < 120 ? "Waves" : i < 200 ? "FabFilter" : "Vendor " + juce::String (i % 9);
            d.name = d.manufacturerName + " Robot " + juce::String (i);
            d.descriptiveName = d.name;
            d.pluginFormatName = i % 2 == 0 ? "VST3" : "AudioUnit";
            d.category = i % 10 == 9 ? "Instrument|Synth" : juce::String ("Fx|") + cats[i % 6];
            d.isInstrument = i % 10 == 9;
            d.fileOrIdentifier = "/Library/Audio/Plug-Ins/Robot/" + d.name + (i % 2 == 0 ? ".vst3" : ".component");
            d.uniqueId = d.deprecatedUid = 0x7000 + i;
            d.numInputChannels = d.isInstrument ? 0 : 2;
            d.numOutputChannels = 2;
            list.addType (d);
        }
    }

    int hookedItems = -1;

    void buildMenusScript()
    {
        S ("A studio-sized plug-in library (300, one vendor with 120)", [this] { fakeLibrary(); },
           [this]
           {
               auto* s = tonkori::plugins::Service::get();
               return s != nullptr && s->entries().size() >= 300 ? juce::String() : juce::String ("the library didn't take the plug-ins");
           }, 300);
        S ("New Session", [this] { answer (sessions().getChildFile ("Menus Session")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Menus Session") ? juce::String() : "current session is " + current().getFileName(); });
        S ("Import Audio (stereo)", [this] { answer (tone); invoke (Cmd::importAudio); },
           [this] { return clips().isEmpty() ? juce::String ("no clip") : juce::String(); }, 1500);
        S ("Import Audio (drums)", [this] { answer (drums); invoke (Cmd::importAudio); },
           [this] { return clips().size() < 2 ? juce::String ("no second clip") : juce::String(); }, 1500);
        S ("Import MIDI File", [this] { answer (midi); invoke (Cmd::importMidi); },
           [this] { return countMidiClips() == 0 ? juce::String ("no MIDI clip") : juce::String(); }, 1500);
        S ("Play, looping", [this] { playLooping(); },
           [this] { return isPlaying() ? juce::String() : juce::String ("not playing"); }, 800);
        S ("Show Mixer", [this]
           {
               mc.props().setValue ("tkMixerDocked", false);          // floating, whatever an earlier run left
               if (mc.view && ! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
           },
           [this] { return mc.mixer != nullptr && mc.mixer->isShowing() ? juce::String() : juce::String ("the mixer isn't showing"); }, 600);

        for (bool master : { true, false })
            S (juce::String ("Mixer ") + (master ? "master" : "track 1") + " strip, + opens the insert menu (300 plug-ins)", [this, master]
               {
                   hookedItems = -1;
                   tonkori::ui::insertMenuHook() = [this] (const juce::PopupMenu& m)
                   {
                       int n = 0;
                       for (juce::PopupMenu::MenuItemIterator it (m, true); it.next();) if (it.getItem().action) ++n;
                       auto* self = this;
                       tonkori::ui::insertMenuHook() = nullptr;
                       self->hookedItems = n;
                   };
                   if (auto* b = findButton (&mc, master ? "mixer.addInsert.master" : "mixer.addInsert")) b->triggerClick();
               },
               [this] { return hookedItems >= 300 ? juce::String() : "the menu had " + juce::String (hookedItems) + " plug-in items"; }, 500);

        std::vector<juce::StringArray> items;
        for (auto& fx : tonkori::fx::catalogue()) items.push_back ({ "Tonkori Built-in", fx.info.category, fx.info.name });
        for (auto& b : tonkori::ui::builtIns()) items.push_back ({ "Tonkori Built-in", "Engine classics", b.name });
        for (bool master : { true, false })
            for (auto& path : items)
                S (juce::String ("Mixer ") + (master ? "master" : "track 1") + " strip, + > " + path.joinIntoString (" > "),
                   [this, master, path] { playLooping(); insertFromStrip (master, path); },
                   [this, master]
                   {
                       if (! menuItemRan) return juce::String ("the menu item didn't run");
                       const auto limits = mc.engine.getEngineBehaviour().getEditLimits();
                       const int full = master ? limits.maxNumMasterPlugins : limits.maxPluginsOnTrack;
                       const int expected = pluginsBefore >= full ? pluginsBefore : pluginsBefore + 1;    // a full chain says so and adds nothing
                       if (pluginsOn (master) != expected) return "plug-ins " + juce::String (pluginsBefore) + " -> " + juce::String (pluginsOn (master));
                       return isPlaying() ? juce::String() : juce::String ("playback stopped");
                   }, 500);

        S ("Close the plug-in editors", [this] { closePluginEditors(); }, [] { return juce::String(); }, 300);
        buildWindowSteps();
        buildCommandSteps();
    }

    juce::String mixerState()
    {
        return juce::String ("window ") + (mc.mixerWindow != nullptr ? "open" : "none") + ", showMixer " + (mc.view != nullptr && mc.view->showMixer ? "on" : "off")
               + ", docked " + (mc.mixerDocked() ? "yes" : "no") + ", mixer " + (mc.mixer != nullptr && mc.mixer->isShowing() ? "showing" : "hidden")
               + ", in " + (mc.mixer != nullptr && mc.mixer->getParentComponent() == &mc ? "main window" : "its window");
    }

    tonkori::ui::TransportPanel* transportPanel()
    {
        return mc.transportWindow != nullptr ? dynamic_cast<tonkori::ui::TransportPanel*> (mc.transportWindow->getContentComponent()) : nullptr;
    }

    bool clickId (const juce::String& id)
    {
        if (auto* b = findButton (&mc, id)) { b->triggerClick(); return true; }
        log ("  no button " + id);
        return false;
    }

    /** The close button of a window, as a person clicks it. */
    static void closeWindow (juce::DocumentWindow* w)
    {
        if (w != nullptr) w->closeButtonPressed();
    }

    juce::String barAt (int bar)
    {
        if (! edit()) return {};
        te::tempo::BarsAndBeats bb;
        bb.bars = bar;
        return mc.view->format (edit()->tempoSequence.toTime (bb), tonkori::ui::TimeFormat::barsBeats);
    }

    void buildWindowSteps()
    {
        using D = tonkori::ui::TransportPanel::Display;
        S ("Floating Transport opens", [this] { invoke (Cmd::transportWindow); },
           [this] { return transportPanel() != nullptr && transportPanel()->isShowing() ? juce::String() : juce::String ("no transport window"); }, 600);
        const std::pair<D, const char*> displays[] { { D::timecode, "timecode" }, { D::barsBeats, "bars|beats" }, { D::both, "both" }, { D::minSec, "min:sec" } };
        for (auto& [d, name] : displays)
            S (juce::String ("Floating Transport shows ") + name, [this, d = d] { if (auto* p = transportPanel()) p->setDisplay (d); },
               [this, d = d]
               {
                   auto* p = transportPanel();
                   if (p == nullptr) return juce::String ("no transport window");
                   const auto a = p->primaryText(), b = p->secondaryText();
                   const bool ok = d == D::timecode ? a.containsChar (':') && b.isEmpty()
                                 : d == D::barsBeats ? a.containsChar ('.') && ! a.containsChar (':')
                                 : d == D::both ? a.containsChar (':') && b.containsChar ('.')
                                 : a.containsChar (':') && a.containsChar ('.');
                   return ok ? juce::String() : "shows \"" + a + "\" / \"" + b + "\"";
               }, 400);
        S ("Floating Transport: stop", [this] { clickId ("transport.stop"); },
           [this] { return isPlaying() ? juce::String ("still playing") : juce::String(); }, 500);
        S ("Floating Transport: to start, next bar twice", [this] { clickId ("transport.start"); clickId ("transport.forward"); clickId ("transport.forward"); },
           [this]
           {
               if (auto* p = transportPanel()) p->setDisplay (tonkori::ui::TransportPanel::Display::barsBeats);
               const auto at = mc.view->format (mc.view->insertMarker, tonkori::ui::TimeFormat::barsBeats);
               return at == barAt (2) ? juce::String() : "at " + at + ", expected " + barAt (2);
           }, 500);
        S ("Floating Transport: previous bar", [this] { clickId ("transport.back"); },
           [this]
           {
               const auto at = mc.view->format (mc.view->insertMarker, tonkori::ui::TimeFormat::barsBeats);
               return at == barAt (1) ? juce::String() : "at " + at + ", expected " + barAt (1);
           }, 500);
        S ("Floating Transport: loop and click on", [this] { if (edit()) { edit()->getTransport().looping = false; edit()->clickTrackEnabled = false; } clickId ("transport.loop"); clickId ("transport.click"); },
           [this] { return edit() && edit()->getTransport().looping.get() && edit()->clickTrackEnabled.get() ? juce::String() : juce::String ("loop or click not on"); }, 500);
        S ("Floating Transport: click off", [this] { clickId ("transport.click"); },
           [this] { return edit() && ! edit()->clickTrackEnabled.get() ? juce::String() : juce::String ("click still on"); }, 400);
        S ("Floating Transport: play", [this] { clickId ("transport.play"); },
           [this] { return isPlaying() ? juce::String() : juce::String ("not playing"); }, 600);
        S ("Floating Transport closes with its close button", [this] { closeWindow (mc.transportWindow.get()); },
           [this] { return mc.transportWindow == nullptr ? juce::String() : juce::String ("still open"); }, 500);
        S ("Floating Transport again (Cmd-Opt-1)", [this] { invoke (Cmd::transportWindow); },
           [this] { return transportPanel() != nullptr ? juce::String() : juce::String ("no transport window"); }, 500);
        S ("Mixer window closes with its close button", [this] { log ("  " + mixerState()); closeWindow (mc.mixerWindow.get()); },
           [this] { return mc.mixerWindow == nullptr && ! mc.view->showMixer ? juce::String() : "still open: " + mixerState(); }, 500);
        S ("Show Mixer: floating", [this] { invoke (Cmd::toggleMixer); },
           [this] { return mc.mixerWindow != nullptr && mc.mixer->isShowing() ? juce::String() : juce::String ("not floating"); }, 500);
        S ("Dock Mixer in the Main Window", [this] { invoke (Cmd::dockMixer); },
           [this] { return mc.mixerWindow == nullptr && mc.mixer->isShowing() && mc.mixer->getParentComponent() == &mc ? juce::String() : juce::String ("not docked"); }, 500);
        S ("Mixer + on the docked master strip", [this] { playLooping(); insertFromStrip (true, { "Tonkori Built-in", "EQ", "Parametric EQ" }); },
           [this] { return menuItemRan ? juce::String() : juce::String ("the menu item didn't run"); }, 500);
        S ("Float the Mixer again", [this] { invoke (Cmd::dockMixer); },
           [this] { return mc.mixerWindow != nullptr && mc.mixer->isShowing() ? juce::String() : juce::String ("not floating"); }, 500);
    }

    /** Every command in every menu, three times (a clip selected, a time range, nothing), with the
        session playing: whatever a person might pick live must not bring the app down. */
    void buildCommandSteps()
    {
        static const std::set<juce::CommandID> skip { Cmd::burnCd, Cmd::revealSession, Cmd::fullScreen,   // the system's, not ours
                                                      Cmd::pluginScanNew, Cmd::pluginRescanAll, Cmd::pluginRetryFailed,   // scans every plug-in on the machine
                                                      Cmd::closeSession, Cmd::revertToSaved };            // last, below
        static const std::set<juce::CommandID> twice { Cmd::record, Cmd::engineOnOff, Cmd::recLock, Cmd::bgRecToggle };   // back as they were
        const char* passes[] { "clip selected", "time range selected", "nothing selected" };
        for (int pass = 0; pass < 3; ++pass)
            for (auto& d : commandTable())
            {
                if (skip.count (d.id) > 0) continue;
                const auto id = d.id;
                S (juce::String ("[") + passes[pass] + "] " + d.category + " > " + d.name, [this, pass, id]
                   {
                       playLooping();
                       if (mc.view != nullptr)
                       {
                           auto& sm = mc.selectionManager;
                           sm.deselectAll();
                           mc.view->timeSelection.reset();
                           if (pass == 0) for (auto* c : clips()) if (dynamic_cast<te::AudioClipBase*> (c)) { sm.selectOnly (c); break; }
                           if (pass == 1)
                           {
                               if (! tracks().isEmpty()) sm.selectOnly (tracks()[0]);
                               mc.view->timeSelection = te::TimeRange (te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0));
                           }
                       }
                       invoke (id);
                       if (twice.count (id) > 0)
                           juce::Timer::callAfterDelay (250, [this, id] { invoke (id); });
                   },
                   [this] { return edit() != nullptr ? juce::String() : juce::String ("no session"); }, 250);
            }
        S ("Revert to Saved", [this] { invoke (Cmd::save); invoke (Cmd::revertToSaved); },
           [this] { return edit() != nullptr ? juce::String() : juce::String ("no session"); }, 1500);
        S ("Close Session", [this] { invoke (Cmd::closeSession); },
           [this] { return juce::String(); }, 1500);
    }

    void fileMenuTick()
    {
        if (stepIndex >= script.size()) { finish(); return; }
        auto& s = script[stepIndex];
        if (! stepStarted)
        {
            ++steps;
            log ("STEP " + juce::String ((int) stepIndex + 1) + "/" + juce::String ((int) script.size()) + ": " + s.name);
            stepStarted = true;
            stepAt = now();
            answers.clear();
            s.act();
            quietSince = now();
            return;
        }
        if (now() - stepAt < s.waitMs || now() - quietSince < 300) return;
        const auto problem = s.check ? s.check() : juce::String();
        const auto line = (problem.isEmpty() ? "PASS  " : "FAIL  ") + s.name + (problem.isEmpty() ? juce::String() : ": " + problem);
        log (line);
        report.add (line);
        if (problem.isEmpty()) ++passes; else ++failures;
        ++stepIndex;
        stepStarted = false;
    }
};

namespace tonkori::testing
{
    std::unique_ptr<RobotBase> makeRobot (MainComponent& mc) { return std::make_unique<Robot> (mc); }
}

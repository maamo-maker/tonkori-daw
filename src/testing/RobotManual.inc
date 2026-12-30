// Included inside class Robot. --robot manual: what the user's manual is made from. The app itself writes, into the run's
// folder: plugins.json (every built-in processor: each control's range, default, steps and words, its help text, its
// factory presets, its delay), menus.json (every menu as the app builds it, the submenus it fills in included),
// windows.jsonl (the words in every window and dialog) and pics/ (every window, at twice its size).

    juce::File picsDir()
    {
        auto d = opt.dir.getChildFile ("pics");
        d.createDirectory();
        return d;
    }
    static juce::String safeName (const juce::String& s)
    {
        juce::String o;
        for (auto c : s.toLowerCase()) o << (juce::CharacterFunctions::isLetterOrDigit (c) && c < 128 ? juce::String::charToString (c) : juce::String ("-"));
        while (o.contains ("--")) o = o.replace ("--", "-");
        return o.trimCharactersAtStart ("-").trimCharactersAtEnd ("-").substring (0, 70);
    }

    /** The words in a window: each control, where it is, what it says, what it offers. */
    static juce::var wordsIn (juce::Component& root)
    {
        juce::Array<juce::var> list;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            if (! c.isVisible()) return;
            auto* o = new juce::DynamicObject();
            juce::String type, text;
            juce::StringArray items;
            if (auto* l = dynamic_cast<juce::Label*> (&c)) { type = "label"; text = l->getText(); }
            else if (auto* tb = dynamic_cast<juce::ToggleButton*> (&c)) { type = "tick"; text = tb->getButtonText(); o->setProperty ("on", tb->getToggleState()); }
            else if (auto* b = dynamic_cast<juce::Button*> (&c)) { type = "button"; text = b->getButtonText().isNotEmpty() ? b->getButtonText() : b->getName(); }
            else if (auto* cb = dynamic_cast<juce::ComboBox*> (&c)) { type = "choice"; text = cb->getText(); for (int i = 0; i < cb->getNumItems(); ++i) items.add (cb->getItemText (i)); }
            else if (auto* te_ = dynamic_cast<juce::TextEditor*> (&c)) { type = "field"; text = te_->getText().substring (0, 300); }
            else if (auto* s = dynamic_cast<juce::Slider*> (&c)) { type = "slider"; text = s->getTextFromValue (s->getValue()); o->setProperty ("name", s->getName()); }
            juce::String tip;
            if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (&c)) tip = t->getTooltip();
            else if (auto* t2 = dynamic_cast<juce::TooltipClient*> (&c)) tip = t2->getTooltip();
            if (type.isNotEmpty() || tip.isNotEmpty())
            {
                const auto r = root.getLocalArea (&c, c.getLocalBounds());
                o->setProperty ("type", type.isEmpty() ? juce::String ("part") : type);
                if (text.isNotEmpty()) o->setProperty ("text", text);
                if (tip.isNotEmpty()) o->setProperty ("tip", tip);
                if (c.getComponentID().isNotEmpty()) o->setProperty ("id", c.getComponentID());
                if (! c.getName().isEmpty() && c.getName() != text) o->setProperty ("called", c.getName());
                if (! items.isEmpty()) { juce::Array<juce::var> v; for (auto& i : items) v.add (i); o->setProperty ("items", v); }
                juce::Array<juce::var> box { r.getX(), r.getY(), r.getWidth(), r.getHeight() };
                o->setProperty ("box", box);
                list.add (juce::var (o));
            }
            else delete o;
            for (auto* k : c.getChildren()) walk (*k);
        };
        walk (root);
        return list;
    }

    /** A window's picture at twice its size, and its words. */
    void shoot (juce::Component* w, const juce::String& name, float scale = 2.0f)
    {
        if (w == nullptr || w->getWidth() < 8 || w->getHeight() < 8) return;
        const auto img = w->createComponentSnapshot (w->getLocalBounds(), true, scale);
        juce::FileOutputStream o (picsDir().getChildFile (name + ".png"));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (img, o); }
        auto* rec = new juce::DynamicObject();
        rec->setProperty ("pic", name);
        rec->setProperty ("title", w->getName());
        rec->setProperty ("w", w->getWidth()); rec->setProperty ("h", w->getHeight());
        rec->setProperty ("words", wordsIn (*w));
        opt.dir.getChildFile ("windows.jsonl").appendText (juce::JSON::toString (juce::var (rec), true) + "\n", false, false, nullptr);
    }

    /** Every dialog the robots meet, photographed the first time it is up (TONKORI_MANUAL_PICS=1, any robot). */
    juce::StringArray dialogsShot;
    juce::String dialogTone { juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_TONE", {}) };
    void shootDialog (juce::Component* top)
    {
        static const bool on = juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_PICS", {}) == "1";
        if (! on || top == nullptr) return;
        auto name = safeName (top->getName());
        if (name.isEmpty()) name = "untitled";
        if (auto* aw = dynamic_cast<juce::AlertWindow*> (top)) name << "-" << juce::String (aw->getNumChildComponents());
        if (dialogsShot.contains (name + dialogTone)) return;
        dialogsShot.add (name + dialogTone);
        shoot (top, "dialog-" + name + (dialogTone.isNotEmpty() ? "-" + dialogTone : juce::String()));
    }

    static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** Sound through a processor and its window open for a moment, then its picture. */
    void shootPlugin (const tonkori::fx::Entry& e, const juce::String& tag, juce::DynamicObject* rec, const juce::AudioBuffer<float>& music, int presetIndex,
                      std::function<void (tonkori::fx::Processor&)> adjust = {}, bool openLid = false, const juce::String& suffix = {})
    {
        auto p = tonkori::fx::create (e.info.id);
        if (p == nullptr) return;
        constexpr double rate = 48000.0; constexpr int block = 800;
        auto presets = p->factoryPresets();
        if (presetIndex >= 0 && presetIndex < (int) presets.size()) p->applyFactoryPreset (presets[(size_t) presetIndex]);
        if (adjust) adjust (*p);
        const bool matching = e.info.id == "eq.match";
        p->setPlayConfigDetails (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels(), rate, block);
        p->setRateAndBufferSizeDetails (rate, block);
        p->prepareToPlay (rate, block);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
        if (ed == nullptr) return;
        ed->setTopLeftPosition (20, 20);
        ed->addToDesktop (0);
        ed->setVisible (true);
        const int ch = juce::jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels());
        const bool notes = e.info.kind != tonkori::fx::Info::Kind::effect;
        int at = 0;
        const juce::AudioBuffer<float>* source = &music;
        auto run = [&] (int frames, int wait = 30)
        {
            for (int f = 0; f < frames; ++f)
            {
                for (int k = 0; k < 2; ++k)
                {
                    juce::AudioBuffer<float> b (ch, block);
                    b.clear();
                    if (! notes || e.info.kind == tonkori::fx::Info::Kind::effect)
                        for (int c = 0; c < ch; ++c) b.copyFrom (c, 0, *source, c % source->getNumChannels(), at % juce::jmax (1, source->getNumSamples() - block), block);
                    juce::MidiBuffer midi;
                    if (notes)
                    {
                        static const int chord[] { 48, 55, 60, 64, 67, 71, 74 };
                        const int step = (at / block) % 48;
                        if (step % 6 == 0 && step / 6 < 7) midi.addEvent (juce::MidiMessage::noteOn (1, chord[step / 6], (juce::uint8) (70 + 6 * (step / 6))), 0);
                        if (step == 47) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                    }
                    p->processBlock (b, midi);
                    at += block;
                }
                if (wait > 0) pump (wait);
            }
        };
        juce::AudioBuffer<float> dull;
        if (matching)                       // the source is the same song with its top taken down, so the curve has something to put back
        {
            dull.makeCopyOf (music);
            for (int c = 0; c < dull.getNumChannels(); ++c)
            {
                float z = 0.0f; auto* d = dull.getWritePointer (c);
                for (int k = 0; k < dull.getNumSamples(); ++k) { z += 0.18f * (d[k] - z); d[k] = 0.35f * d[k] + 0.65f * z; }
            }
            source = &dull;
            tonkori::fx::matchEqReferenceFile (*p, juce::File (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_AUDIO", {}) + "/Mix.wav"));
            tonkori::fx::matchEqCapture (*p, 0);
            run (160);
            tonkori::fx::matchEqCapture (*p, -1);
            tonkori::fx::matchEqWait (*p, 4000);
        }
        if (e.info.id == "fx.palimpsest") run (2700, 0);           // a minute and a half of the song in its memory
        if (e.info.id == "meter.loudness") run (1000, 6);           // half a minute measured
        run (50);
        if (openLid)
            if (auto* lid = dynamic_cast<juce::Button*> (findChildById (ed.get(), "mini.lid"))) { lid->triggerClick(); run (8); }
        const auto name = "fx-" + safeName (e.info.id) + suffix + "-" + tag;
        shoot (ed.get(), name);
        if (rec != nullptr)
        {
            rec->setProperty ("editorWidth", ed->getWidth()); rec->setProperty ("editorHeight", ed->getHeight());
            if (presetIndex >= 0 && presetIndex < (int) presets.size()) rec->setProperty ("shownPreset", presets[(size_t) presetIndex].name);
            rec->setProperty ("words", wordsIn (*ed));
        }
        p->editorBeingDeleted (ed.get());
        ed = nullptr;
        p->releaseResources();
        pump (10);
    }

    static juce::var params (tonkori::fx::Processor& p)
    {
        juce::Array<juce::var> list;
        for (auto* ap : p.getParameters())
        {
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ap);
            if (rp == nullptr) continue;
            auto* o = new juce::DynamicObject();
            const auto& r = rp->getNormalisableRange();
            o->setProperty ("id", rp->getParameterID());
            o->setProperty ("name", rp->getName (80));
            o->setProperty ("unit", rp->getLabel());
            o->setProperty ("lo", r.start); o->setProperty ("hi", r.end); o->setProperty ("step", r.interval);
            o->setProperty ("def", r.convertFrom0to1 (rp->getDefaultValue()));
            o->setProperty ("loText", rp->getText (0.0f, 40)); o->setProperty ("hiText", rp->getText (1.0f, 40)); o->setProperty ("defText", rp->getText (rp->getDefaultValue(), 40));
            o->setProperty ("automatable", rp->isAutomatable());
            if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr) o->setProperty ("kind", "switch");
            else if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp)) { o->setProperty ("kind", "choice"); juce::Array<juce::var> v; for (auto& s : c->choices) v.add (s); o->setProperty ("choices", v); }
            else o->setProperty ("kind", "value");
            list.add (juce::var (o));
        }
        return list;
    }

    void dumpPlugins()
    {
        juce::AudioBuffer<float> music (2, 48000 * 6);
        music.clear();
        {
            const juce::File f (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_AUDIO", {}) + "/Mix.wav");
            if (std::unique_ptr<juce::AudioFormatReader> r (mc.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f)); r != nullptr)
                r->read (&music, 0, juce::jmin (music.getNumSamples(), (int) r->lengthInSamples), 0, true, true);
        }
        juce::Array<juce::var> all;
        for (auto& e : tonkori::fx::catalogue())
        {
            auto p = tonkori::fx::create (e.info.id);
            if (p == nullptr) continue;
            log ("  plug-in: " + e.info.name);
            p->setRateAndBufferSizeDetails (48000.0, 512);
            p->prepareToPlay (48000.0, 512);
            auto* o = new juce::DynamicObject();
            const auto& i = e.info;
            o->setProperty ("id", i.id); o->setProperty ("name", i.name); o->setProperty ("fullName", i.fullName()); o->setProperty ("category", i.category);
            o->setProperty ("equivalent", i.equivalent); o->setProperty ("blurb", i.blurb); o->setProperty ("sidechain", i.sidechain); o->setProperty ("inOut", i.hasInOut);
            o->setProperty ("kind", i.kind == tonkori::fx::Info::Kind::instrument ? "instrument" : (i.kind == tonkori::fx::Info::Kind::noteTool ? "note tool" : "effect"));
            o->setProperty ("libraryCategory", i.libraryCategory);
            o->setProperty ("formerly", i.formerly.joinIntoString (", "));
            o->setProperty ("latency", p->getLatencySamples()); o->setProperty ("double", p->processesInDouble()); o->setProperty ("tail", p->getTailLengthSeconds());
            o->setProperty ("ins", p->getTotalNumInputChannels()); o->setProperty ("outs", p->getTotalNumOutputChannels());
            o->setProperty ("params", params (*p));
            juce::Array<juce::var> prs;
            for (auto& pr : p->factoryPresets())
            {
                auto* q = new juce::DynamicObject();
                q->setProperty ("name", pr.name); q->setProperty ("category", pr.category); q->setProperty ("description", pr.description); q->setProperty ("basis", pr.basis);
                juce::Array<juce::var> tg; for (auto& t : pr.tags) tg.add (t);
                q->setProperty ("tags", tg);
                prs.add (juce::var (q));
            }
            o->setProperty ("presets", prs);
            if (auto* m = dynamic_cast<tonkori::fx::Miniature*> (p.get()))
            {
                juce::Array<juce::var> face, lid, hands, tols;
                for (auto& f : m->faceIds()) face.add (f);
                for (auto& f : m->lidIds()) lid.add (f);
                for (auto& h : m->hands()) { auto* q = new juce::DynamicObject(); q->setProperty ("id", h.id); q->setProperty ("name", h.name); q->setProperty ("help", h.what); q->setProperty ("key", juce::String::charToString ((juce::juce_wchar) h.key)); hands.add (juce::var (q)); }
                for (auto& t : m->tolerances()) { auto* q = new juce::DynamicObject(); q->setProperty ("name", juce::String (t.name)); q->setProperty ("unit", juce::String (t.unit)); q->setProperty ("nominal", t.nominal); q->setProperty ("band", t.band); q->setProperty ("relative", t.relative); tols.add (juce::var (q)); }
                o->setProperty ("face", face); o->setProperty ("lid", lid); o->setProperty ("hands", hands); o->setProperty ("tolerances", tols);
                o->setProperty ("serialSetsAlso", m->serialSetsAlso());
            }
            p->releaseResources();
            p = nullptr;
            // a factory preset that does something, so the picture shows the plug-in at work
            const int n = (int) prs.size();
            int choose = n == 0 ? -1 : juce::jmin (n - 1, 1);
            static const std::map<juce::String, juce::String> show { { "fx.preamps", "Warm Vocal, Class A" }, { "fx.kelvin", "Sun Surface Blaze" }, { "meter.loudness", "Streaming -14 LUFS" }, { "gen.function", "Pink Noise -20 dBFS" }, { "note.nomos", "Wave and Answer" }, { "inst.yenisei", "Whistle on the River" } };
            if (auto it = show.find (i.id); it != show.end())
                for (int k = 0; k < n; ++k) if (prs[k].getProperty ("name", {}).toString() == it->second) choose = k;
            for (auto* scheme : { "Paper", "Ink" })
            {
                mc.setTheme (scheme);
                pump (60);
                shootPlugin (e, juce::String (scheme).toLowerCase(), juce::String (scheme) == "Paper" ? o : nullptr, music, choose);
                if (i.id == "fx.space")
                    for (int k = 0; k < n; ++k)
                        if (prs[k].getProperty ("name", {}).toString() == "Stone Church") shootPlugin (e, juce::String (scheme).toLowerCase(), nullptr, music, k, {}, false, "-room");
                if (o->hasProperty ("lid")) shootPlugin (e, juce::String (scheme).toLowerCase(), nullptr, music, choose, {}, true, "-lid");
            }
            all.add (juce::var (o));
            opt.dir.getChildFile ("plugins.json").replaceWithText (juce::JSON::toString (juce::var (all)));
        }
    }

    static juce::var menuItems (const juce::PopupMenu& m, int depth = 0)
    {
        juce::Array<juce::var> list;
        for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
        {
            auto& i = it.getItem();
            auto* o = new juce::DynamicObject();
            if (i.isSeparator) o->setProperty ("sep", true);
            else
            {
                o->setProperty ("text", i.text);
                if (i.isSectionHeader) o->setProperty ("header", true);
                if (i.isTicked) o->setProperty ("ticked", true);
                if (! i.isEnabled) o->setProperty ("dim", true);
                if (i.itemID != 0) o->setProperty ("id", i.itemID);
                if (i.subMenu != nullptr && depth < 6) o->setProperty ("items", menuItems (*i.subMenu, depth + 1));
            }
            list.add (juce::var (o));
        }
        return list;
    }

    void dumpMenus()
    {
        juce::Array<juce::var> list;
        const auto names = mc.getMenuBarNames();
        for (int i = 0; i < names.size(); ++i)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("menu", names[i]);
            o->setProperty ("items", menuItems (mc.getMenuForIndex (i, names[i])));
            list.add (juce::var (o));
        }
        opt.dir.getChildFile ("menus.json").replaceWithText (juce::JSON::toString (juce::var (list)));
        juce::Array<juce::var> cmds;
        juce::Array<juce::CommandID> ids;
        mc.getAllCommands (ids);
        for (auto id : ids)
        {
            juce::ApplicationCommandInfo info (id);
            mc.getCommandInfo (id, info);
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", (int) id); o->setProperty ("name", info.shortName); o->setProperty ("about", info.description); o->setProperty ("category", info.categoryName);
            o->setProperty ("dim", (info.flags & juce::ApplicationCommandInfo::isDisabled) != 0);
            cmds.add (juce::var (o));
        }
        opt.dir.getChildFile ("commands.json").replaceWithText (juce::JSON::toString (juce::var (cmds)));
    }

    /** Every window but the main one that is up, photographed and closed. */
    int shootWindows (const juce::String& tag)
    {
        int n = 0;
        auto& d = juce::Desktop::getInstance();
        juce::Array<juce::Component::SafePointer<juce::Component>> up;
        for (int i = 0; i < d.getNumComponents(); ++i) up.add (d.getComponent (i));
        for (auto& c : up)
        {
            if (c == nullptr || ! c->isVisible() || c == mc.getTopLevelComponent()) continue;
            if (dynamic_cast<juce::TooltipWindow*> (c.getComponent()) != nullptr || c->getWidth() < 60) continue;
            shoot (c, "win-" + tag + (n == 0 ? juce::String() : "-" + juce::String (n + 1)));
            ++n;
            if (c != nullptr && ! c->isCurrentlyModal()) c->setVisible (false);
        }
        return n;
    }

    /** The song playing from `seconds` (it goes round, so it never runs out under the camera). */
    void songFrom (double seconds)
    {
        auto& t = edit()->getTransport();
        t.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (32.0) });
        t.looping = true;
        t.setPosition (te::TimePosition::fromSeconds (seconds));
        if (! t.isPlaying()) t.play (false);
    }
    void wholeSong() { mc.view->viewStart = 0.0; mc.view->pixelsPerSecond = 27.0; mc.view->changed(); }

    /** An engine effect or the hardware insert, on a track of its own, with its window up. */
    void shootEngineEffect (const juce::String& type, const juce::String& name)
    {
        auto* t = tracks()[9];
        auto plug = edit()->getPluginCache().createNewPlugin (type, {});
        if (t == nullptr || plug == nullptr) { log ("    no " + type); return; }
        t->pluginList.insertPlugin (plug, 0, nullptr);
        for (auto* scheme : { "Paper", "Ink" })
        {
            mc.setTheme (scheme);
            plug->showWindowExplicitly();
            pump (450);
            shootWindows ("classic-" + name + "-" + juce::String (scheme).toLowerCase());
            tonkori::ui::hidePluginWindow (*plug);
            pump (60);
        }
        plug->deleteFromParent();
    }

    bool mixerOpened = false;
    juce::String holdName, holdTag;
    bool holdDialogs = false;            // a dialog that is up is only looked at: the step that opened it closes it

    juce::CommandID commandNamed (const juce::String& name)
    {
        juce::Array<juce::CommandID> ids; mc.getAllCommands (ids);
        for (auto id : ids) { juce::ApplicationCommandInfo info (id); mc.getCommandInfo (id, info); if (info.shortName == name) return id; }
        log ("    no command called " + name);
        return 0;
    }

    /** Every command that asks something first, opened, photographed and cancelled. A file chooser is the Mac's own, so it
        is not photographed. */
    juce::StringArray askingCommands()
    {
        static const juce::StringArray windows { "Settings...", "Keyboard Shortcuts...", "Latency & Sync...", "Plug-in Manager...", "Track List...", "Groups...", "Clip List...", "RME TotalMix FX...",
            "Capture a Space...", "Power...", "Performance...", "Assistant...", "Recorders...", "Transcript...", "MIDI Learn...", "MIDI Clock Out...", "Video Tracks...", "Burn Audio CD...",
            "Scan for New Plug-ins...", "Rescan All Plug-ins...", "Retry Failed Plug-ins...", "Measure Loudness (Live Re-render)...", "Beat Detective..." };
        juce::StringArray names;
        juce::Array<juce::CommandID> ids; mc.getAllCommands (ids);
        for (auto id : ids)
        {
            juce::ApplicationCommandInfo info (id); mc.getCommandInfo (id, info);
            if ((info.shortName.endsWith ("...") || info.shortName == "New Session") && ! windows.contains (info.shortName)) names.addIfNotAlreadyThere (info.shortName);
        }
        return names;
    }
    void shootAsking (const juce::String& name, const juce::String& tag)
    {
        auto* top = juce::ModalComponentManager::getInstance()->getModalComponent (0);
        const auto pic = "ask-" + safeName (name) + "-" + tag;
        if (top == nullptr) { if (shootWindows ("tmp-" + tag) == 0) log ("    asks nothing here: " + name); }
        else if (dynamic_cast<juce::FileChooserDialogBox*> (top) != nullptr || findChild<juce::FileBrowserComponent> (top) != nullptr) log ("    a file chooser: " + name);
        else shoot (top, pic);
        if (top == nullptr) for (auto& f : picsDir().findChildFiles (juce::File::findFiles, false, "win-tmp-*.png")) f.moveFileTo (picsDir().getChildFile (pic + ".png"));
        juce::ModalComponentManager::getInstance()->cancelAllModalComponents();
        juce::PopupMenu::dismissAllActiveMenus();
    }

    te::EditItemID manualMidi, manualDrums;
    juce::Array<te::EditItemID> manualTracks;

    /** The room microphones play into the overheads, and the backing voices are sent to the lead. */
    void routesForTheManual()
    {
        auto t = tracks();
        for (auto& d : tonkori::routing::destinationsFor (*t[9])) if (d.track == t[2]) { tonkori::routing::setDestination (*t[9], d); break; }
        tonkori::routing::sendTo (*t[8], *t[7], true, -12.0f);
    }

    /** The spectral editor on the vocal, with a squeak healed and a tone turned down. */
    void spectralForTheManual()
    {
        auto* c = dynamic_cast<te::AudioClipBase*> (tracks()[7]->getClips().getFirst());
        if (c == nullptr) return;
        edit()->getTransport().stop (false, false);
        edit()->getTransport().setPosition (te::TimePosition::fromSeconds (5.2));
        if (tonkori::spectral::regions (*c).empty())
        {
            tonkori::spectral::Region squeak, tone;
            squeak.t0 = 6.9; squeak.t1 = 7.5; squeak.f0 = 2300.0; squeak.f1 = 4200.0; squeak.heal = true;
            tone.t0 = 9.2; tone.t1 = 11.6; tone.f0 = 900.0; tone.f1 = 1150.0; tone.gainDb = -24.0;
            tonkori::spectral::add (*c, squeak, nullptr);
            tonkori::spectral::add (*c, tone, nullptr);
            mc.spectralKeeper->finish (20000);
        }
        mc.selectionManager.selectOnly (c);
        if (mc.spectralWindow == nullptr || ! mc.spectralWindow->isVisible()) mc.showSpectralEditor();
    }

    /** A project of three people, on the robot's own stand-in for GitHub. */
    void sharedForTheManual()
    {
        if (sharedHub == nullptr)
        {
            sharedHub = std::make_unique<sharedtest::Hub>();
            tonkori::net::setStandIns ({ [this] (const juce::URL& u, const juce::URL::InputStreamOptions& o) { return sharedHub->open (u, o); }, nullptr });
            tonkori::shared::holdTokens (true);
            const juce::File audio (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_AUDIO", {}));
            struct D { const char *token, *part, *role, *note; };
            for (auto& d : { D { "own", "Lead Vocal", "sang it", "" }, D { "ben", "Rhodes", "played it", "The left hand is simpler in the verse" }, D { "ben", "Bass", "played it", "" },
                             D { "own", "Lead Vocal", "sang it", "New second verse" } })
            {
                sharedtest::sh::Store store ("anna/song", d.token, opt.dir.getChildFile (juce::String ("cache-") + d.token));
                store.connect();
                if (! store.hasProject()) store.start ("Night Boat");
                sharedtest::sh::Outgoing o;
                o.audio = audio.getChildFile (juce::String (d.part) + ".wav"); o.about.part = d.part; o.about.role = d.role; o.about.tempo = tonkori::shared::tempoMark (*edit());
                std::vector<sharedtest::sh::Outgoing> out { o };
                if (const auto wrong = store.deliver (out, d.note, nullptr); wrong.isNotEmpty()) log ("    " + wrong);
            }
        }
        if (mc.sharedProjectWindow == nullptr || ! mc.sharedProjectWindow->isVisible()) mc.showSharedProject();
        if (auto* p = dynamic_cast<tonkori::ui::SharedProjectPanel*> (mc.sharedProjectWindow->getContentComponent()))
        {
            if (! p->isJoined()) { p->type ("anna/song", "own"); p->connectNow(); }
            for (int i = 0; i < 60 && (p->isBusy() || ! p->isJoined()); ++i) pump (50);
            p->select ("Rhodes");
        }
    }

    /** For a few new pictures without the whole run: TONKORI_MANUAL_ONLY holds words, and of the steps after the session is
        made only those whose name has one of them are kept. */
    void onlyWhatWasAsked (size_t made)
    {
        const auto words = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_ONLY", {}), ",", {});
        if (words.isEmpty() || words[0].isEmpty()) return;
        std::vector<Step> kept;
        for (size_t i = 0; i < script.size(); ++i)
        {
            bool in = i < made;
            for (auto& w : words) in = in || script[i].name.containsIgnoreCase (w.trim());
            if (in) kept.push_back (script[i]);
        }
        script = std::move (kept);
    }

    void buildManualScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Night Boat")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Night Boat") ? juce::String() : juce::String ("no session"); }, 1200);
        S ("A session as a person would have it", [this]
           {
               namespace rt = tonkori::routing;
               transaction ("manual");
               if (auto* w = mc.getTopLevelComponent()) w->setBounds (0, 0, 1440, 900);
               if (const juce::File lib (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_AUDIO", {})); lib.isDirectory()) { mc.props().setValue ("tkLibraryFolder", lib.getFullPathName()); tonkori::library::sharedFolderOverride() = lib; }
               edit()->ensureNumberOfAudioTracks (10);
               const juce::File audio (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_AUDIO", {}));
               struct T { const char* name; float level, pan; int height; };
               const T want[] { { "Kick", -6.0f, 0.0f, 53 }, { "Snare", -8.0f, 0.0f, 53 }, { "Overheads", -12.0f, 0.0f, 53 }, { "Bass", -7.0f, 0.0f, 53 }, { "Rhodes", -13.0f, -0.25f, 86 },
                                { "Guitar", -11.0f, 0.4f, 53 }, { "Tonkori", -10.0f, -0.1f, 86 }, { "Lead Vocal", -5.0f, 0.0f, 86 }, { "Backing Vox", -14.0f, 0.2f, 53 }, { "Room", -19.0f, 0.0f, 53 } };
               auto all = tracks();
               auto place = [&] (te::AudioTrack& t, const juce::File& f, const juce::String& n, double a, double b, double off = 0.0)
               {
                   return t.insertWaveClip (n, f, { { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (b) }, te::TimeDuration::fromSeconds (off) }, false);
               };
               for (int i = 0; i < 10 && i < all.size(); ++i)
               {
                   auto* t = all[i];
                   t->setName (want[i].name);
                   manualTracks.add (t->itemID);
                   const auto f = audio.getChildFile (juce::String (want[i].name) + ".wav");
                   if (i <= 3) { place (*t, f, want[i].name, 0.0, 16.0); place (*t, f, juce::String (want[i].name) + ".2", 16.0, 32.0); }
                   else if (i == 7) { place (*t, f, "Verse 1", 4.0, 15.4, 4.0); place (*t, f, "Pre", 16.6, 23.0, 16.6); place (*t, f, "Chorus 1", 24.0, 32.0, 24.0); }
                   else if (i == 8) place (*t, f, "Chorus BV", 24.0, 32.0, 24.0);
                   else if (i == 5) { place (*t, f, "Gtr A", 8.0, 20.0, 8.0); place (*t, f, "Gtr B", 20.0, 32.0, 20.0); }
                   else place (*t, f, want[i].name, 0.0, 32.0);
                   if (auto* vp = t->getVolumePlugin()) { vp->setVolumeDb (want[i].level); vp->setPan (want[i].pan); }
               }
               auto put = [this] (te::AudioTrack& t, const char* id, const char* preset = nullptr)
               {
                   auto proc = tonkori::fx::create (id);
                   if (proc == nullptr) return;
                   juce::PluginDescription d; proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   if (plug == nullptr) return;
                   t.pluginList.insertPlugin (plug, tonkori::ui::insertIndexFor (t), nullptr);
                   juce::ignoreUnused (preset);
               };
               put (*all[0], "eq.parametric"); put (*all[0], "dyn.compressor");
               put (*all[1], "eq.parametric"); put (*all[1], "dyn.transient");
               put (*all[3], "dyn.opto"); put (*all[4], "fx.earthshine"); put (*all[5], "eq.passive");
               put (*all[7], "eq.parametric"); put (*all[7], "dyn.deesser"); put (*all[7], "dyn.opto"); put (*all[8], "dyn.valve");
               if (auto* bus = rt::createBus (*edit(), "Hall"))
               {
                   const int b = rt::busNumberOf (*bus);
                   rt::addSend (*all[1], b, false, -14.0f); rt::addSend (*all[7], b, false, -10.0f); rt::addSend (*all[8], b, false, -6.0f); rt::addSend (*all[6], b, false, -12.0f);
               }
               edit()->ensureNumberOfAudioTracks (tracks().size() + 1);
               auto* mt = tracks().getLast();
               mt->setName ("Strings (MIDI)");
               if (auto m = mt->insertMIDIClip ("Strings", { 0_tp, te::TimePosition::fromSeconds (16.0) }, nullptr))
               {
                   const int chords[4][4] { { 48, 60, 64, 67 }, { 45, 60, 64, 69 }, { 41, 60, 65, 69 }, { 43, 59, 62, 67 } };
                   for (int c = 0; c < 8; ++c)
                       for (int v = 0; v < 4; ++v)
                           m->getSequence().addNote (chords[c % 4][v], te::BeatPosition::fromBeats (c * 4.0 + v * 0.06), te::BeatDuration::fromBeats (3.7), 62 + 9 * v + (c * 5) % 14, 0, &edit()->getUndoManager());
                   const int line[] { 72, 74, 76, 79, 76, 74, 72, 71, 69, 71, 72, 76, 74, 72, 71, 67 };
                   for (int i = 0; i < 16; ++i)
                       m->getSequence().addNote (line[i], te::BeatPosition::fromBeats (i * 1.0), te::BeatDuration::fromBeats (i % 4 == 3 ? 0.5 : 0.9), 70 + (i * 11) % 45, 0, &edit()->getUndoManager());
                   manualMidi = m->itemID;
               }
               for (int i = 0; i < 4; ++i)
                   if (auto mk = edit()->getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (i * 8.0), te::TimeDuration::fromSeconds (0.5), nullptr))
                       mk->setName (juce::StringArray { "Intro", "Verse", "Pre-chorus", "Chorus" }[i]);
               for (int i = 0; i < 10 && i < all.size(); ++i) mc.view->setTrackHeight (*all[i], want[i].height);
               mc.selectionManager.selectOnly (all[7]);
               mc.view->viewStart = 0.0;
               mc.view->pixelsPerSecond = 27.0;
               mc.view->changed();
           },
           [this] { return tracks().size() >= 11 ? juce::String() : "tracks: " + juce::String (tracks().size()); }, 2500);
        S ("Two groups", [this]
           {
               auto t = tracks();
               mc.selectionManager.deselectAll();
               for (int i = 0; i < 4; ++i) mc.selectionManager.addToSelection (t[i]);
               invoke (commandNamed ("New Mix/Edit Group from Selected Tracks..."));
           }, [] { return juce::String(); }, 1200);
        S ("The second", [this]
           {
               auto t = tracks();
               mc.selectionManager.deselectAll();
               for (int i = 7; i < 9; ++i) mc.selectionManager.addToSelection (t[i]);
               invoke (commandNamed ("New Mix/Edit Group from Selected Tracks..."));
           }, [this] { mc.selectionManager.selectOnly (tracks()[7]); return juce::String(); }, 1200);
        S ("The menus, as the app builds them", [this] { dumpMenus(); }, [] { return juce::String(); }, 300);
        const auto made = script.size();

        for (auto* scheme : { "Paper", "Ink" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            auto main = [this, tag] (const char* what) { shoot (mc.getTopLevelComponent(), "main-" + juce::String (what) + "-" + tag); return juce::String(); };
            S ("Edit window, " + tag, [this, scheme]
               {
                   mc.setTheme (scheme);
                   mc.props().setValue ("tkMixerDocked", false);
                   if (mc.view->showMixer) invoke (Cmd::toggleMixer);
                   wholeSong();
                   songFrom (9.2);
               }, [this, main] { auto r = main ("edit"); shoot (mc.inspector.get(), juce::String ("part-inspector-track-") + (tonkori::ui::colours::lightTheme ? "paper" : "ink")); return r; }, 2600);
            S ("Inspector with a clip, " + tag, [this] { if (auto* c = tracks()[7]->getClips().getFirst()) mc.selectionManager.selectOnly (c); },
               [this, tag] { shoot (mc.inspector.get(), "part-inspector-clip-" + tag); return juce::String(); }, 900);
            S ("Inspector with nothing selected, " + tag, [this] { mc.selectionManager.deselectAll(); },
               [this, tag] { shoot (mc.inspector.get(), "part-inspector-session-" + tag); return juce::String(); }, 900);
            S ("The mixer, " + tag, [this]
               {
                   if (! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
                   if (mc.mixerWindow != nullptr) mc.mixerWindow->setSize (1440, 900);
                   if (! mixerOpened) { mixerOpened = true; invoke (Cmd::deskFoldBuses); invoke (Cmd::deskFoldOutputs); }
                   songFrom (24.5);
               }, [this, tag] { shoot (mc.mixerWindow.get(), "win-mixer-" + tag); return juce::String(); }, 2600);
            S ("The mixer docked, " + tag, [this] { invoke (Cmd::dockMixer); wholeSong(); songFrom (12.0); },
               [this, main] { return main ("mixer-docked"); }, 1600);
            S ("The MIDI editor docked, " + tag, [this]
               {
                   invoke (Cmd::dockMixer);
                   if (mc.view->showMixer) invoke (Cmd::toggleMixer);
                   wholeSong(); songFrom (2.0);
                   if (auto* m = dynamic_cast<te::MidiClip*> (te::findClipForID (*edit(), manualMidi))) mc.openMidiEditor (*m, 0);
               }, [this, main] { return main ("midi-docked"); }, 1600);
            for (int v = 0; v < 3; ++v)
                S ("The MIDI editor, view " + juce::String (v) + ", " + tag, [this, v]
                   {
                       mc.closeMidiEditor();
                       mc.dockMidiEditor (false);
                       songFrom (1.0);
                       if (auto* m = dynamic_cast<te::MidiClip*> (te::findClipForID (*edit(), manualMidi))) mc.openMidiEditor (*m, v);
                       if (mc.midiEditorWindow != nullptr) mc.midiEditorWindow->setSize (1180, 720);
                   }, [this, tag, v] { shoot (mc.currentMidiEditor(), "part-midi-" + juce::String (v == 0 ? "roll" : (v == 1 ? "drums" : "score")) + "-" + tag); return juce::String(); }, 1500);
            S ("MIDI editor closed, " + tag, [this] { mc.closeMidiEditor(); mc.dockMidiEditor (true); }, [] { return juce::String(); }, 300);
            for (int t = 0; t < 7; ++t)
                S ("Settings page " + juce::String (t) + ", " + tag, [this, t] { mc.showSettings (t); if (mc.settingsWindow != nullptr) mc.settingsWindow->setSize (900, 880); },
                   [this, t, tag] { static const char* n[] { "audio", "latency", "shortcuts", "editing", "appearance", "midi", "library" }; shoot (mc.settingsWindow.get(), "win-settings-" + juce::String (n[t]) + "-" + tag); mc.settingsWindow = nullptr; return juce::String(); }, 900);
            struct W { const char* name; std::function<void()> open; };
            const std::vector<W> windows {
                { "about", [this] { mc.showAbout(); } },
                { "loudness", [this] { mc.showLoudness(); } },
                { "markers", [this] { mc.showMarkerList(); } },
                { "power", [this] { mc.showPowerWindow(); } },
                { "performance", [this] { mc.showPerformanceWindow(); } },
                { "assistant", [this] { mc.showAssistantWindow(); } },
                { "meter-bridge", [this] { mc.showMeterBridge(); } },
                { "transport", [this] { mc.showTransportWindow (true); } },
                { "take-log", [this] { mc.showTakeLog(); } },
                { "track-list", [this] { mc.showTrackList(); } },
                { "clip-list", [this] { mc.showClipList(); } },
                { "groups", [this] { mc.showGroupsWindow(); } },
                { "content-browser", [this] { mc.showContentBrowser(); } },
                { "routing", [this] { routesForTheManual(); mc.selectionManager.deselectAll(); mc.showRouting(); if (mc.routingWindow != nullptr) mc.routingWindow->setSize (640, 560); } },
                { "spectral", [this] { spectralForTheManual(); } },
                { "shared", [this] { sharedForTheManual(); } },
                { "reference-strip", [this] { mc.showReferenceStrip(); } },
                { "recorders", [this] { mc.showRecorders(); } },
                { "capture", [this] { mc.showCaptureWindow (true); } },
                { "midi-learn", [this] { mc.showMidiLearn (false); } },
                { "midi-clock", [this] { mc.showMidiClockOut(); } },
                { "totalmix", [this] { mc.showTotalMixWindow (true); } },
                { "video-tracks", [this] { mc.showVideoTracks(); } },
                { "video-universe", [this] { mc.showVideoUniverse(); } },
                { "video-monitor", [this] { mc.showVideoMonitor(); } },
                { "video", [this] { mc.showVideoWindow(); } },
                { "immersive-monitor-section", [this] { mc.showImmersiveMonitorSection(); } },
                { "immersive-monitor", [this] { mc.showImmersiveMonitor(); } },
                { "immersive-panner", [this] { mc.showImmersivePanner(); } },
                { "transcript", [this] { mc.showTranscript (false); } },
                { "plug-in-manager", [this] { mc.showPluginList(); } },
                { "benchmark", [this] { mc.showBenchmark(); } },
                { "immersive-load-test", [this] { mc.showImmersiveLoadTest(); } },
                { "cd", [this] { mc.showCdWindow(); } },
            };
            for (auto& w : windows)
                S ("Window: " + juce::String (w.name) + ", " + tag, [this, w, scheme] { if (juce::SystemStats::getEnvironmentVariable ("TONKORI_MANUAL_ONLY", {}).isNotEmpty()) mc.setTheme (scheme); songFrom (24.2); w.open(); }, [this, w, tag] { const int n = shootWindows (juce::String (w.name) + "-" + tag); if (n == 0) log ("    nothing opened for " + juce::String (w.name)); return juce::String(); }, 1300);
            S ("The CD strip, " + tag, [this] { wholeSong(); songFrom (8.0); mc.showCdStrip (true); }, [this, main] { return main ("cd-strip"); }, 900);
            S ("Automation lanes, " + tag, [this]
               {
                   mc.showCdStrip (false);
                   auto* vp = tracks()[7]->getVolumePlugin();
                   if (vp != nullptr && vp->volParam != nullptr && vp->volParam->getCurve().getNumPoints() == 0)
                   {
                       auto& cv = vp->volParam->getCurve();
                       const float v0 = te::decibelsToVolumeFaderPosition (-5.0f), v1 = te::decibelsToVolumeFaderPosition (-2.0f), v2 = te::decibelsToVolumeFaderPosition (-12.0f);
                       cv.addPoint (te::TimePosition::fromSeconds (4.0), v0, 0.0f, &edit()->getUndoManager()); cv.addPoint (te::TimePosition::fromSeconds (9.0), v1, 0.3f, &edit()->getUndoManager());
                       cv.addPoint (te::TimePosition::fromSeconds (12.0), v1, 0.0f, &edit()->getUndoManager()); cv.addPoint (te::TimePosition::fromSeconds (15.0), v2, 0.0f, &edit()->getUndoManager());
                       cv.addPoint (te::TimePosition::fromSeconds (24.0), v1, 0.0f, &edit()->getUndoManager());
                   }
                   mc.selectionManager.selectOnly (tracks()[7]);
                   wholeSong(); songFrom (10.0);
                   invoke (Cmd::showVolumeAutomation);
               }, [this, main] { auto r = main ("automation"); invoke (Cmd::showVolumeAutomation); return r; }, 1400);
            S ("Close-up of clips, " + tag, [this] { edit()->getTransport().stop (false, false); edit()->getTransport().setPosition (te::TimePosition::fromSeconds (6.0)); mc.view->viewStart = 3.4; mc.view->pixelsPerSecond = 150.0; for (auto* t : tracks()) mc.view->setTrackHeight (*t, 140); mc.view->changed(); },
               [this, main] { return main ("clips-close"); }, 1600);
            S ("The view as it was, " + tag, [this] { static const int h[] { 53, 53, 53, 53, 86, 53, 86, 86, 53, 53 }; auto t = tracks(); for (int i = 0; i < 10; ++i) mc.view->setTrackHeight (*t[i], h[i]); mc.view->viewStart = 0.0; mc.view->pixelsPerSecond = 27.0; mc.view->changed(); }, [] { return juce::String(); }, 500);
        }
        S ("Listen mode", [this] { mc.setTheme ("Ink"); songFrom (24.0); invoke (Cmd::listenMode); }, [this] { shoot (mc.getTopLevelComponent(), "main-listen-ink"); invoke (Cmd::listenMode); return juce::String(); }, 5000);
        for (auto* scheme : { "Paper", "Ink" })
            S ("Beat Detective, " + juce::String (scheme), [this, scheme] { mc.setTheme (scheme); dialogsShot.clear(); dialogTone = juce::String (scheme).toLowerCase(); mc.selectionManager.selectOnly (tracks()[0]); mc.showBeatDetective(); }, [this] { invoke (Cmd::undo); return juce::String(); }, 2500);
        for (auto* scheme : { "Paper", "Ink" })
            for (auto& name : askingCommands())
                S ("Asks: " + name + ", " + juce::String (scheme), [this, scheme, name]
                   {
                       holdDialogs = true; holdName = name; holdTag = juce::String (scheme).toLowerCase();
                       mc.setTheme (scheme);
                       edit()->getTransport().stop (false, false);
                       mc.selectionManager.deselectAll();
                       if (name.contains ("Track") || name.contains ("Mic Positions") || name.contains ("Automation")) { mc.selectionManager.selectOnly (tracks()[7]); }
                       else { for (int k = 0; k < 2 && k < tracks()[7]->getClips().size(); ++k) mc.selectionManager.addToSelection (tracks()[7]->getClips()[k]); }
                       if (auto id = commandNamed (name)) invoke (id);
                   }, [this, scheme, name] { shootAsking (name, juce::String (scheme).toLowerCase()); holdDialogs = false; return juce::String(); }, 800);
        S ("The engine's own effects", [this]
           {
               edit()->getTransport().stop (false, false);
               for (auto& b : tonkori::ui::builtIns()) shootEngineEffect (b.type, safeName (b.name));
               shootEngineEffect (te::InsertPlugin::xmlTypeName, "hardware-insert");
           }, [] { return juce::String(); }, 600);
        for (auto* scheme : { "Paper", "Ink" })
            S ("The Classic Console, " + juce::String (scheme), [this, scheme]
               {
                   mc.setTheme (scheme);
                   if (! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
                   if (! mc.view->consoleView) invoke (Cmd::classicConsole);
                   if (mc.mixerWindow != nullptr) mc.mixerWindow->setSize (1440, 1180);
                   songFrom (24.2);
               }, [this, scheme] { shoot (mc.mixerWindow.get(), "win-classic-console-" + juce::String (scheme).toLowerCase()); return juce::String(); }, 3200);
        S ("Every plug-in: its controls, its presets, its window", [this] { dumpPlugins(); }, [this] { return expectFile (opt.dir.getChildFile ("plugins.json")); }, 1500);
        S ("Saved", [this] { mc.setTheme ("Paper"); invoke (Cmd::save); }, [] { return juce::String(); }, 800);
        onlyWhatWasAsked (made);
    }

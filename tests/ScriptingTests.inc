// Lane D: scripting and Extensions (build 60 in the Build 50 prompt). Groups 100 to 102.
//   [100] action IDs, command numbers that survive a restart, the macro store and the recorder
//   [101] scripts: the engine, its API, its limits; a script runs a macro that adds a track, renames it and bounces
//   [102] Extensions: the example loads and works; a broken one is refused with its reason and the rest load
//
// The scripting layer runs here on an Edit of the test's own, through a Host that does what the app's does:
// Insert Audio Track, Rename (with its value), Export Mix (a bounce, rendered by the engine), the session tools.

#include "../src/script/Scripting.h"
#include "../src/ai/AiDawTools.h"

namespace scripttest
{
    /** For a moment, the machine is where the date is another than Greenwich's: 13 hours ahead of it from 11:00 there, 12 behind before. */
    struct Elsewhere
    {
       #if ! JUCE_WINDOWS
        Elsewhere()
        {
            if (auto* z = std::getenv ("TZ")) had = juce::String (z);
            const auto hour = (juce::Time::currentTimeMillis() / 3600000) % 24;
            ::setenv ("TZ", hour >= 11 ? "TKA-13" : "TKB+12", 1);
            ::tzset();
        }
        ~Elsewhere()
        {
            if (had) ::setenv ("TZ", had->toRawUTF8(), 1); else ::unsetenv ("TZ");
            ::tzset();
        }
        std::optional<juce::String> had;
       #endif
    };

    namespace sc = tonkori::script;

    inline double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

    inline void pump (double ms)
    {
        const auto end = nowMs() + ms;
        while (nowMs() < end) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }

    inline juce::Result waitFor (std::optional<juce::Result>& got, double seconds)
    {
        const auto end = nowMs() + seconds * 1000.0;
        while (! got && nowMs() < end) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        return got ? *got : juce::Result::fail ("did not finish within " + juce::String (seconds, 1) + " s");
    }

    inline juce::Result runAndWait (sc::Scripting& s, const juce::String& id, const juce::var& values = {}, double seconds = 30.0)
    {
        std::optional<juce::Result> got;
        s.run (id, values, [&got] (const juce::Result& r) { got = r; });
        return waitFor (got, seconds);
    }

    inline juce::Result codeAndWait (sc::Scripting& s, const juce::String& code, double seconds = 30.0)
    {
        std::optional<juce::Result> got;
        s.runCode (code, "test script", [&got] (const juce::Result& r) { got = r; });
        return waitFor (got, seconds);
    }

    inline juce::File toneFile (const juce::File& f, double hz, double seconds)
    {
        const double rate = 48000.0;
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (c, i, 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (1.0 + 0.5 * c) * i / rate));
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (2).withBitsPerSample (32)
                                              .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    inline juce::File render (te::Edit& edit, const juce::File& out, double seconds)
    {
        out.deleteFile();
        out.getParentDirectory().createDirectory();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        return te::Renderer::renderToFile ("render", p);
    }

    inline juce::AudioBuffer<float> read (const juce::File& f)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        return b;
    }

    /** The difference of b from a, in dB below a (very low: they null). */
    inline double nullDb (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumSamples() == 0 || a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels()) return 0.0;
        double err = 0, ref = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
            {
                const double d = (double) b.getSample (c, i) - a.getSample (c, i);
                err += d * d;
                ref += (double) a.getSample (c, i) * a.getSample (c, i);
            }
        return ref > 0 ? 10.0 * std::log10 ((err + 1e-30) / ref) : 0.0;
    }

    //==============================================================================
    /** A session and a Host over it that does what the app's does. */
    struct Rig
    {
        te::Engine& engine;
        juce::File dir, data;
        std::unique_ptr<te::Edit> edit;
        std::vector<int> selectedTracks;
        std::unique_ptr<juce::PropertiesFile> props;
        std::unique_ptr<sc::CommandNumbers> numbers;
        int commandsRun = 0, actionsChangedCount = 0;
        std::function<void (const juce::String&)> onCommand;     // what the app's perform() does: tells the recorder
        juce::StringArray messages;
        double seconds = 1.5;

        Rig (te::Engine& e, const juce::File& d) : engine (e), dir (d), data (d.getChildFile ("Tonkori DAW"))
        {
            const auto file = dir.getChildFile ("scripting.tracktionedit");
            file.deleteFile();
            edit = te::createEmptyEdit (engine, file);
            edit->ensureNumberOfAudioTracks (1);
            tonkori::EngineProfile::applyToEdit (*edit);
            te::EditFileOperations (*edit).save (true, true, false);
            auto* t = te::getAudioTracks (*edit)[0];
            t->setName ("Tone");
            t->insertWaveClip ("tone", toneFile (dir.getChildFile ("scripting-tone.wav"), 220.0, seconds), { { te::TimePosition(), te::TimePosition::fromSeconds (seconds) }, {} }, false);
            juce::PropertiesFile::Options o;
            props = std::make_unique<juce::PropertiesFile> (dir.getChildFile ("scripting-prefs.xml"), o);
            numbers = std::make_unique<sc::CommandNumbers> (props.get());
        }

        juce::File exports() const { return dir.getChildFile ("Exports"); }

        std::vector<sc::ActionInfo> commands() const
        {
            return { { "track.insertAudioTrack", "Insert Audio Track", "Track", sc::Kind::command, 0x2001, {}, {} },
                     { "edit.rename", "Rename", "Edit", sc::Kind::command, 0x2002, {}, { "name" } },
                     { "file.exportMix", "Export Mix...", "File", sc::Kind::command, 0x2003, {}, { "name", "format", "bits", "range" } },
                     { "test.slow", "Something Slow", "Test", sc::Kind::command, 0x2004, {}, {} } };
        }

        juce::File bounce (juce::String name)
        {
            if (name.isEmpty()) name = "Mix";
            auto f = exports().getChildFile (juce::File::createLegalFileName (name) + ".wav");
            return render (*edit, f, seconds);
        }

        sc::Host host()
        {
            sc::Host h;
            h.commands = [this] { return commands(); };
            h.runCommand = [this] (const sc::ActionInfo& a, const juce::var& values, juce::String& error)
            {
                jassert (juce::MessageManager::existsAndIsCurrentThread());
                ++commandsRun;
                if (onCommand) onCommand (a.id);
                if (a.id == "track.insertAudioTrack")
                {
                    auto all = te::getAudioTracks (*edit);
                    auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, all.getLast()), nullptr);
                    t->setName ("Audio " + juce::String (all.size() + 1));
                    selectedTracks = { te::getAudioTracks (*edit).indexOf (t.get()) + 1 };
                    return true;
                }
                if (a.id == "edit.rename")
                {
                    const auto name = values["name"].toString().trim();
                    if (name.isEmpty()) { error = "Rename needs a name"; return false; }
                    if (selectedTracks.empty()) { error = "nothing is selected"; return false; }
                    te::getAudioTracks (*edit)[selectedTracks.front() - 1]->setName (name);
                    return true;
                }
                if (a.id == "file.exportMix") return bounce (values["name"].toString()).existsAsFile();
                if (a.id == "test.slow") { juce::Thread::sleep (1500); return true; }
                error = "unknown";
                return false;
            };
            h.tools = [this]
            {
                auto t = tonkori::ai::dawTools ([this] { return edit.get(); });
                tonkori::ai::Tool ex;
                ex.name = "export_mix";
                ex.kind = tonkori::ai::Tool::Kind::changes;
                ex.inputSchema = tonkori::ai::schema ({ { "name", "string", "file name" }, { "bits", "integer", "bits" }, { "format", "string", "wav" } });
                ex.run = [this] (const juce::var& in, juce::String& error) -> juce::var
                {
                    const auto f = bounce (in["name"].toString());
                    if (! f.existsAsFile()) { error = "not rendered"; return {}; }
                    return tonkori::ai::object ({ { "file", f.getFileName() }, { "folder", f.getParentDirectory().getFullPathName() }, { "seconds", seconds } });
                };
                t.push_back (ex);
                return t;
            };
            h.selection = [this]
            {
                juce::Array<juce::var> tracks;
                for (auto n : selectedTracks) tracks.add (n);
                return tonkori::ai::object ({ { "tracks", juce::var (tracks) }, { "clips", juce::var (juce::Array<juce::var>()) } });
            };
            h.select = [this] (const juce::var& what, juce::String&)
            {
                selectedTracks.clear();
                if (auto* a = what["tracks"].getArray()) for (auto& n : *a) selectedTracks.push_back ((int) n);
                return true;
            };
            h.message = [this] (const juce::String& m) { messages.add (m); };
            h.numberFor = [this] (const juce::String& id) { return numbers->numberFor (id); };
            h.actionsChanged = [this] { ++actionsChangedCount; };
            return h;
        }

        juce::StringArray trackNames() const
        {
            juce::StringArray n;
            for (auto* t : te::getAudioTracks (*edit)) n.add (t->getName());
            return n;
        }
    };

    inline sc::Bundle exampleBundle()
    {
       #ifdef TONKORI_SOURCE_DIR
        const auto folder = juce::File (TONKORI_SOURCE_DIR).getChildFile ("resources/extensions/session-tools.tkext");
        auto b = sc::readBundle (folder);
        b.builtIn = true;
        b.folder = juce::File();
        return b;
       #else
        return {};
       #endif
    }

    //==============================================================================
    // [100]
    inline void idsAndStores (const juce::File& dir)
    {
        // IDs as the frozen table was made, and the cases that must not collide
        check (sc::makeId ("File", "Export Mix...") == "file.exportMix" && sc::makeId ("Track", "Insert Audio Track") == "track.insertAudioTrack"
               && sc::makeId ("Edit", "Clip Gain +1 dB") == "edit.clipGainPlus1Db" && sc::makeId ("Edit", "Clip Gain -1 dB") == "edit.clipGainMinus1Db"
               && sc::makeId ("Plug-ins", "Insert Plug-in...") == "plugins.insertPlugIn" && sc::makeId ("Window", "CD / DDP") == "window.cdDdp"
               && sc::makeId ("Transport", "Automation Mode: Read") == "transport.automationModeRead",
               "Action IDs: made from the category and the name (file.exportMix, edit.clipGainPlus1Db and edit.clipGainMinus1Db apart, plugins.insertPlugIn)");

        // command numbers for actions that come and go: the same after a restart
        {
            const auto f = dir.getChildFile ("numbers-prefs.xml");
            f.deleteFile();
            juce::PropertiesFile::Options o;
            juce::CommandID a = 0, b = 0;
            {
                juce::PropertiesFile p (f, o);
                sc::CommandNumbers n (&p);
                a = n.numberFor ("macro.one");
                b = n.numberFor ("ext.studio.example.go");
                n.numberFor ("macro.one");
            }
            juce::PropertiesFile p2 (f, o);
            sc::CommandNumbers again (&p2);
            const auto c = again.numberFor ("script.fresh");
            check (sc::CommandNumbers::isDynamic (a) && b == a + 1 && again.numberFor ("macro.one") == a && again.numberFor ("ext.studio.example.go") == b
                   && again.actionFor (a) == "macro.one" && c == b + 1,
                   "Command numbers for macros, scripts and extension actions: the same after a restart, so a key given to one stays its key; a new one never takes an old one's");
        }

        // the macro store: two macros, read back by a store made again from the folder (a restart)
        const auto folder = dir.getChildFile ("macro-store");
        folder.deleteRecursively();
        {
            sc::MacroStore store (folder);
            sc::Macro m1;
            m1.name = "Add, name and bounce";
            m1.steps = { { "track.insertAudioTrack", {} }, { "edit.rename", tonkori::ai::object ({ { "name", "Lead" } }) },
                         { "file.exportMix", tonkori::ai::object ({ { "name", "Lead bounce" }, { "format", "wav" }, { "bits", 24 } }) } };
            sc::Macro m2;
            m2.name = "Just a track";
            m2.steps = { { "track.insertAudioTrack", {} } };
            juce::String e1, e2;
            check (store.save (m1, e1) && store.save (m2, e2) && store.all().size() == 2, "Macro store: two macros saved as files " + e1 + e2);
            juce::String e3;
            sc::Macro dup;
            dup.name = "Just a track";
            check (! store.save (dup, e3) && e3.contains ("already"), "Macro store: a second macro of the same name is refused (" + e3 + ")");
            check (store.uniqueName ("Just a track") == "Just a track 2", "Macro store: a free name is found for a new one (" + store.uniqueName ("Just a track") + ")");
        }
        folder.getChildFile ("Broken.tkmacro").replaceWithText ("{ this is not json");
        folder.getChildFile ("Future.tkmacro").replaceWithText (R"({ "tonkoriMacro": 99, "uid": "x", "name": "From the future", "steps": [] })");
        sc::MacroStore again (folder);
        const auto* m = again.findByName ("Add, name and bounce");
        const bool same = m != nullptr && m->steps.size() == 3 && m->steps[0].action == "track.insertAudioTrack"
                          && m->steps[1].values["name"].toString() == "Lead" && (int) m->steps[2].values["bits"] == 24
                          && m->steps[2].values["format"].toString() == "wav" && again.findByName ("Just a track") != nullptr;
        check (same && again.all().size() == 2, "Macro store: made again from its folder (a restart), both macros are there with every step and value");
        check (again.unreadable().size() == 2 && again.unreadable().joinIntoString (" ").contains ("newer Tonkori"),
               "Macro store: a damaged file and one from a newer Tonkori are listed with the reason, and the others are read (" + again.unreadable().joinIntoString ("; ") + ")");
        juce::String re;
        const auto uid = m != nullptr ? m->uid : juce::String();
        check (again.rename (uid, "Renamed", re) && again.findByName ("Renamed") != nullptr && again.findByName ("Renamed")->uid == uid
               && ! folder.getChildFile ("Add, name and bounce.tkmacro").exists() && folder.getChildFile ("Renamed.tkmacro").existsAsFile(),
               "Macro store: a renamed macro keeps its uid (and so its key) and its file follows the name");
        check (again.remove (uid) && again.findByUid (uid) == nullptr && ! folder.getChildFile ("Renamed.tkmacro").exists(), "Macro store: a deleted macro's file goes");

        // the recorder
        sc::Recorder r;
        r.ignored.add ("actions.recordMacro");
        r.note ("track.insertAudioTrack");                       // not recording yet: nothing
        r.start();
        r.note ("actions.recordMacro");
        r.note ("track.insertAudioTrack");
        r.note ("edit.rename");
        r.setValues ("edit.rename", tonkori::ai::object ({ { "name", "Lead" } }));
        r.note ("file.exportMix");
        r.dropLast ("file.exportMix");                           // its dialog was cancelled
        r.note ("file.exportMix");
        r.setValues ("file.exportMix", tonkori::ai::object ({ { "name", "Bounce" }, { "bits", 24 } }));
        const auto steps = r.stop();
        r.note ("edit.rename");
        check (steps.size() == 3 && steps[0].action == "track.insertAudioTrack" && steps[1].values["name"].toString() == "Lead"
               && steps[2].values["name"].toString() == "Bounce" && ! r.isRecording() && r.size() == 0,
               "Recorder: the actions run by hand become steps with the values their dialogs were given; a cancelled dialog's step goes; Record Macro itself is not a step");
    }

    //==============================================================================
    // [101]
    inline void scripts (te::Engine& engine, const juce::File& dir)
    {
        const auto base = dir.getChildFile ("scripting-101");
        base.deleteRecursively();
        base.createDirectory();
        Rig rig (engine, base);

        // the macro is made and saved by one Scripting; another, made from the same folder as at launch, runs it
        {
            sc::Scripting first (rig.host(), rig.data);
            sc::Macro m;
            m.name = "Add, name and bounce";
            m.steps = { { "track.insertAudioTrack", {} }, { "edit.rename", tonkori::ai::object ({ { "name", "Script Lead" } }) },
                        { "file.exportMix", tonkori::ai::object ({ { "name", "script bounce" }, { "format", "wav" }, { "bits", 32 } }) } };
            juce::String e;
            const bool saved = first.saveMacro (m, e);
            const auto* kept = first.macros.findByName ("Add, name and bounce");
            check (saved && kept != nullptr && kept->file.existsAsFile() && kept->file.getParentDirectory() == rig.data.getChildFile ("Macros"),
                   "Scripts: the macro is kept as a file in the Macros folder (" + (kept != nullptr ? kept->file.getFileName() : e) + ")");
        }

        sc::Scripting s (rig.host(), rig.data, {}, { 1.0, 1.0, 1.0 });
        rig.onCommand = [&s] (const juce::String& id) { s.noteRunByHand (id); };
        const auto before = te::getAudioTracks (*rig.edit).size();
        const auto t0 = nowMs();
        const auto r = codeAndWait (s, "const before = tonkori.session ().tracks.length;\n"
                                       "tonkori.runMacro (\"Add, name and bounce\");\n"
                                       "const after = tonkori.session ().tracks;\n"
                                       "tonkori.log (\"tracks\", before, \"->\", after.length, after[after.length - 1].name);\n");
        const auto names = rig.trackNames();
        const auto bounced = rig.exports().getChildFile ("script bounce.wav");
        check (r.wasOk() && te::getAudioTracks (*rig.edit).size() == before + 1 && names[names.size() - 1] == "Script Lead" && bounced.existsAsFile(),
               "Scripts: a script runs a macro (made before a restart) that adds a track, renames it Script Lead and bounces the mix to script bounce.wav ("
               + juce::String ((nowMs() - t0) / 1000.0, 2) + " s" + (r.failed() ? ": " + r.getErrorMessage() : juce::String()) + ")");
        check (s.logLines().joinIntoString ("\n").contains ("tracks 1 -> 2 Script Lead"), "Scripts: tonkori.log reaches the console (" + s.logLines().joinIntoString (" | ").substring (0, 160) + ")");
        {
            const auto reference = render (*rig.edit, base.getChildFile ("reference.wav"), rig.seconds);
            const auto a = read (reference), b = read (bounced);
            const double db = nullDb (a, b);
            check (a.getNumSamples() > 0 && db < -100.0, "Scripts: the bounce nulls against the mix rendered on its own (" + juce::String (db, 1) + " dB)");
        }

        // tools, the selection, errors
        {
            const auto rt = codeAndWait (s, "const t = tonkori.tool (\"add_track\", { name: \"Via Tool\" });\n"
                                            "tonkori.tool (\"set_track\", { track: t.track, name: \"Via Tool, renamed\" });\n"
                                            "tonkori.select ({ tracks: [1] });\n"
                                            "if (tonkori.selection ().tracks[0] !== 1) throw new Error (\"selection\");\n");
            check (rt.wasOk() && rig.trackNames().contains ("Via Tool, renamed") && rig.selectedTracks == std::vector<int> { 1 },
                   "Scripts: the session tools with their values (add_track, set_track), and the selection read and set" + (rt.failed() ? ": " + rt.getErrorMessage() : juce::String()));
        }
        {
            const auto bad = codeAndWait (s, "tonkori.run (\"no.such.action\");\ntonkori.log (\"not reached\");");
            check (bad.failed() && bad.getErrorMessage().contains ("no.such.action") && ! s.logLines().joinIntoString (" ").contains ("not reached"),
                   "Scripts: an action that does not exist throws at once, stops the script, and says which (" + bad.getErrorMessage() + ")");
            const auto caught = codeAndWait (s, "try { tonkori.run (\"no.such.action\"); } catch (e) { tonkori.log (\"caught: \" + e.message); }");
            check (caught.wasOk() && s.logLines().joinIntoString (" ").contains ("caught: There is no action no.such.action"), "Scripts: try/catch can handle a failed call");
            const auto syntax = codeAndWait (s, "this is not javascript");
            check (syntax.failed() && syntax.getErrorMessage().contains ("syntax error on line 1"), "Scripts: a syntax error is reported with its line (" + syntax.getErrorMessage() + ")");
            const auto thrown = codeAndWait (s, "const a = 1;\nconst b = 2;\nthrow new Error (\"boom\");");
            check (thrown.failed() && thrown.getErrorMessage().endsWith ("boom (line 3)"), "Scripts: an error is reported with the script's line (" + thrown.getErrorMessage() + ")");
        }

        // a failing step stops a macro, and says which step
        {
            sc::Macro m;
            m.name = "Fails at two";
            m.steps = { { "track.insertAudioTrack", {} }, { "no.such.action", {} }, { "edit.rename", tonkori::ai::object ({ { "name", "Never" } }) } };
            juce::String e;
            s.saveMacro (m, e);
            const auto n = te::getAudioTracks (*rig.edit).size();
            const auto res = runAndWait (s, s.macros.findByName ("Fails at two")->actionId());
            check (res.failed() && res.getErrorMessage().contains ("step 2 of 3") && te::getAudioTracks (*rig.edit).size() == n + 1 && ! rig.trackNames().contains ("Never"),
                   "Macros: a step that fails stops the macro there, and the message names the step (" + res.getErrorMessage() + ")");
        }

        // a macro that runs itself is stopped 16 deep
        {
            sc::Macro m;
            m.name = "Itself";
            juce::String e;
            s.saveMacro (m, e);
            auto saved = *s.macros.findByName ("Itself");
            saved.steps = { { saved.actionId(), {} } };
            s.saveMacro (saved, e);
            const auto res = runAndWait (s, saved.actionId());
            check (res.failed() && res.getErrorMessage().contains ("16 deep"), "Macros: one that runs itself stops 16 deep, with the reason (" + res.getErrorMessage().substring (0, 120) + "...)");
        }

        // the time limit: an endless loop stops by itself; Tonkori's own work does not count; Stop stops
        {
            const auto t1 = nowMs();
            const auto res = codeAndWait (s, "while (true) {}", 60.0);
            const double took = (nowMs() - t1) / 1000.0;
            check (res.failed() && res.getErrorMessage().contains ("of its own time") && took < s.limits.script + 5.0,
                   "Scripts: an endless loop stops by itself after its limit of its own time (" + juce::String (s.limits.script, 1) + " s here, 30 s in the app; it took "
                   + juce::String (took, 1) + " s)");
            const auto after = codeAndWait (s, "tonkori.log (\"alive after the loop\");");
            check (after.wasOk() && s.logLines().joinIntoString (" ").contains ("alive after the loop"), "Scripts: the next script runs as usual after one that was stopped");

            std::optional<juce::Result> got;
            const auto t2 = nowMs();
            s.runCode ("while (true) {}", "loop", [&got] (const juce::Result& x) { got = x; });
            pump (300);
            s.stop();
            const auto stopped = waitFor (got, 10.0);
            check (stopped.failed() && stopped.getErrorMessage().contains ("Stopped") && (nowMs() - t2) / 1000.0 < 5.0,
                   "Scripts: Stop stops a running script at once (" + juce::String ((nowMs() - t2) / 1000.0, 2) + " s)");
        }
        {
            // the same clock, read by the watchdog at any instant: the script's own time only grows, so no reading may be past
            // what it is at the end; the 5 ms in Tonkori's hands, ended 300 times under its eyes, never once show
            sc::Budget b;
            b.started = sc::Budget::now();
            std::atomic<bool> over { false };
            double most = 0.0;
            std::thread watchdog ([&] { while (! over) most = std::max (most, b.scriptSeconds()); });
            for (int i = 0; i < 300; ++i) { sc::Budget::InTonkori scope (&b); juce::Thread::sleep (5); }
            over = true;
            watchdog.join();
            const double own = b.scriptSeconds();
            check (most <= own + 0.001, "Scripts: the end of a slow command is never counted as the script's own time, whenever the watchdog looks (at most " + juce::String (most * 1000.0, 1) + " ms, of " + juce::String (own * 1000.0, 1) + " ms of its own)");
        }
        {
            // three slow commands (1.5 s each in Tonkori's hands) take longer than the limit: none of it is the script's
            const auto res = codeAndWait (s, "for (let i = 0; i < 3; ++i) tonkori.run (\"test.slow\");", 30.0);
            check (res.wasOk(), "Scripts: time spent in Tonkori's own work (4.5 s of slow commands, past the 1 s limit) does not count against the script" + (res.failed() ? ": " + res.getErrorMessage() : juce::String()));
        }

        // a script file is an action; ask() with no one to ask takes each field's value
        {
            juce::String e;
            s.saveScript ("Name the first track", "const a = tonkori.ask (\"Name\", [{ name: \"name\", label: \"Name\", value: \"From a script file\" }]);\n"
                                                  "tonkori.tool (\"set_track\", { track: 1, name: a.name });", e);
            bool listed = false;
            for (auto& a : s.dynamicActions()) listed = listed || (a.id == "script.Name the first track" && a.kind == sc::Kind::script && sc::CommandNumbers::isDynamic (a.command));
            const auto res = runAndWait (s, "script.Name the first track");
            check (listed && res.wasOk() && rig.trackNames()[0] == "From a script file",
                   "Scripts: a .js file in the Scripts folder is an action with a command number (a key can be given to it), and runs; ask() takes its fields' values when no one is asked"
                   + (res.failed() ? ": " + res.getErrorMessage() : juce::String()));
        }

        // the recorder leaves out what scripts and macros do
        {
            s.recorder.start();
            s.noteRunByHand ("track.insertAudioTrack");
            const auto res = codeAndWait (s, "tonkori.run (\"track.insertAudioTrack\");");
            juce::ignoreUnused (res);
            const auto steps = s.recorder.stop();
            check (steps.size() == 1, "Recorder: what a script runs is not recorded as steps of its own (" + juce::String ((int) steps.size()) + " step)");
        }
    }

    //==============================================================================
    // [102]
    inline void extensions (te::Engine& engine, const juce::File& dir)
    {
        const auto base = dir.getChildFile ("scripting-102");
        base.deleteRecursively();
        base.createDirectory();
        Rig rig (engine, base);
        const auto example = exampleBundle();
        check (example.problem.isEmpty() && example.manifest.id == "studio.tonkori.session-tools" && example.manifest.actions.size() == 4 && example.code.isNotEmpty(),
               "Extensions: the example's manifest reads (Session Tools, 4 actions)" + (example.problem.isNotEmpty() ? ": " + example.problem : juce::String()));

        // broken ones, each refused with its reason
        auto make = [&] (const juce::String& folderName, const juce::String& manifest, const juce::String& code)
        {
            const auto f = rig.data.getChildFile ("Extensions").getChildFile (folderName + ".tkext");
            f.createDirectory();
            f.getChildFile ("extension.json").replaceWithText (manifest);
            if (code.isNotEmpty()) f.getChildFile ("main.js").replaceWithText (code);
        };
        auto manifest = [] (const juce::String& id, const juce::String& actions, int api = 1, const juce::String& main = "main.js")
        {
            return "{ \"tonkoriExtension\": " + juce::String (api) + ", \"id\": \"" + id + "\", \"name\": \"" + id + "\", \"main\": \"" + main + "\", \"actions\": [" + actions + "] }";
        };
        const juce::String go = R"({ "id": "go", "name": "Go", "function": "go" })";
        make ("Good", manifest ("test.good", go), "function go (v) { tonkori.tool (\"add_track\", { name: \"From an extension \" + (v.n || 1) }); }\n"
                                                  "function onSessionOpened (s) { extension.settings.set (\"opened\", s.name); }");
        make ("No Id", "{ \"tonkoriExtension\": 1, \"name\": \"No id\" }", "");
        make ("Newer", manifest ("test.newer", go, 2), "function go () {}");
        make ("Missing Function", manifest ("test.missing", go), "function notGo () {}");
        make ("Syntax", manifest ("test.syntax", go), "function go ( {");
        make ("Escapes", manifest ("test.escapes", go, 1, "../x.js"), "");
        make ("Loops", manifest ("test.loops", go), "function go () {}\nwhile (true) {}");
        make ("Same Id", manifest ("test.good", go), "function go () {}");

        sc::Scripting s (rig.host(), rig.data, { example }, { 2.0, 2.0, 2.0 });
        s.waitUntilIdle (60.0);
        pump (50);
        auto stateOf = [&s] (const juce::String& id) -> juce::String
        {
            for (auto& e : s.extensions()) if (e.manifest.id == id) return e.status;
            return "absent";
        };
        auto stateOfFolder = [&s] (const juce::String& name) -> juce::String
        {
            for (auto& e : s.extensions()) if (e.folder.getFileName() == name + ".tkext") return e.status;
            return "absent";
        };
        check (stateOf ("studio.tonkori.session-tools") == "loaded" && stateOfFolder ("Good") == "loaded",
               "Extensions: the example (inside the app) and a good one from the Extensions folder load (" + stateOf ("studio.tonkori.session-tools") + ", " + stateOfFolder ("Good") + ")");
        juce::StringArray why;
        auto refused = [&] (const juce::String& folder, const juce::String& reason)
        {
            const auto st = stateOfFolder (folder);
            why.add (folder + ": " + st);
            return st.startsWith ("not loaded") && st.containsIgnoreCase (reason);
        };
        const bool allRefused = refused ("No Id", "id") && refused ("Newer", "newer") && refused ("Missing Function", "does not define") && refused ("Syntax", "syntax")
                                && refused ("Escapes", ".js file in its own folder") && refused ("Loops", "own time") && refused ("Same Id", "has the id");
        check (allRefused, "Extensions: refused, each with its reason, while the others load: no id, a newer interface, a missing function, a syntax error, a script outside its folder, an endless loop at load, an id taken ("
                           + why.joinIntoString ("; ") + ")");

        // the example's actions are actions with numbers; Number the Selected Tracks works on the session
        bool numbered = true;
        int extActions = 0;
        for (auto& a : s.dynamicActions())
            if (a.kind == sc::Kind::extension && a.id.startsWith ("ext.studio.tonkori.session-tools."))
            { ++extActions; numbered = numbered && sc::CommandNumbers::isDynamic (a.command) && a.available; }
        check (extActions == 4 && numbered, "Extensions: the example's four actions are in the Actions list, each with a command number (so a key)");
        {
            auto* e = rig.edit.get();
            e->ensureNumberOfAudioTracks (3);
            te::getAudioTracks (*e)[1]->setName ("Bass");
            te::getAudioTracks (*e)[2]->setName ("07 Keys");
            rig.selectedTracks = { 2, 3 };
            const auto res = runAndWait (s, "ext.studio.tonkori.session-tools.numberTracks");
            const auto n = rig.trackNames();
            check (res.wasOk() && n[0] == "Tone" && n[1] == "01 Bass" && n[2] == "02 Keys",
                   "Extensions: Session Tools > Number the Selected Tracks: Bass and 07 Keys become 01 Bass and 02 Keys, Tone is left alone (" + n.joinIntoString (", ")
                   + (res.failed() ? "; " + res.getErrorMessage() : juce::String()) + ")");
            const auto before = te::getAudioTracks (*e).size();
            const auto vs = runAndWait (s, "ext.studio.tonkori.session-tools.vocalSet");
            const auto names = rig.trackNames();
            check (vs.wasOk() && te::getAudioTracks (*e).size() == before + 5 && names.contains ("Vocal Bus") && names.contains ("Harmony 2"),
                   "Extensions: Session Tools > Add a Vocal Track Set adds four tracks and their bus" + (vs.failed() ? ": " + vs.getErrorMessage() : juce::String()));
            // in a time zone where the date is not Greenwich's at this hour (from 7 in the evening in Ontario, it isn't)
            const Elsewhere elsewhere;
            const auto bd = runAndWait (s, "ext.studio.tonkori.session-tools.bounceDated");
            const auto today = juce::Time::getCurrentTime().formatted ("%Y-%m-%d");
            check (bd.wasOk() && rig.exports().getChildFile ("Mix " + today + ".wav").existsAsFile(), "Extensions: Session Tools > Bounce the Mix with Today's Date writes Mix " + today + ".wav"
                   + (bd.failed() ? ": " + bd.getErrorMessage() : juce::String()));
        }

        // an extension's action from a macro and from a script, with values; its hook; its settings across a reload
        {
            sc::Macro m;
            m.name = "Extension step";
            m.steps = { { "ext.test.good.go", tonkori::ai::object ({ { "n", 7 } }) } };
            juce::String e;
            s.saveMacro (m, e);
            const auto r1 = runAndWait (s, s.macros.findByName ("Extension step")->actionId());
            const auto r2 = codeAndWait (s, "tonkori.run (\"ext.test.good.go\", { n: 8 });");
            check (r1.wasOk() && r2.wasOk() && rig.trackNames().contains ("From an extension 7") && rig.trackNames().contains ("From an extension 8"),
                   "Extensions: an extension's action runs from a macro and from a script, with the values it is given");
            s.sessionOpened (tonkori::ai::object ({ { "name", "Hook Session" }, { "file", "/tmp/x.tki" } }));
            s.waitUntilIdle (20.0);
            s.reloadExtensions();
            s.waitUntilIdle (60.0);
            pump (50);
            const auto kept = juce::JSON::parse (rig.data.getChildFile ("Extension Data/test.good.json").loadFileAsString());
            check (kept["opened"].toString() == "Hook Session" && stateOfFolder ("Good") == "loaded",
                   "Extensions: onSessionOpened is called with the session; extension.settings keeps what it was given in a file, across a reload (" + kept["opened"].toString() + ")");
        }

        // a copy in the Extensions folder replaces the one inside the app
        {
            const auto copy = rig.data.getChildFile ("Extensions/Session Tools.tkext");
            copy.createDirectory();
            juce::File (TONKORI_SOURCE_DIR).getChildFile ("resources/extensions/session-tools.tkext/extension.json").copyFileTo (copy.getChildFile ("extension.json"));
            copy.getChildFile ("main.js").replaceWithText (example.code + "\nfunction numberTracks () { tonkori.log (\"the copy ran\"); }\n");
            s.reloadExtensions();
            s.waitUntilIdle (60.0);
            pump (50);
            int examples = 0;
            for (auto& e : s.extensions()) if (e.manifest.id == "studio.tonkori.session-tools") ++examples;
            const auto res = runAndWait (s, "ext.studio.tonkori.session-tools.numberTracks");
            check (examples == 1 && res.wasOk() && s.logLines().joinIntoString (" ").contains ("the copy ran"),
                   "Extensions: a copy of the example in the Extensions folder replaces the one inside the app (so it can be read and changed)");
        }
    }
}

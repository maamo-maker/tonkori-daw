// Included at the end of MainComponent.cpp: the robot tester (see testing/RobotOptions.h).
// It drives the real app: commands, model edits, plug-ins, windows and the app's own dialogs.
#include "../fx/Miniature.h"

#include "RobotSettings.h"

/** A stand-in TotalMix FX for the robot: answers /sendall with a small MADI mixer and keeps
    every message it gets, so the robot can see what the DAW sent. */
struct RobotTotalMix : juce::OSCReceiver::Listener<juce::OSCReceiver::RealtimeCallback>
{
    juce::OSCReceiver in;
    juce::OSCSender out;
    juce::CriticalSection lock;
    std::vector<std::pair<juce::String, float>> got;

    bool start (int inPort, int outPort)
    {
        if (! in.connect (inPort)) return false;
        in.addListener (this);
        return out.connect ("127.0.0.1", outPort);
    }
    ~RobotTotalMix() override { in.disconnect(); in.removeListener (this); }

    void oscMessageReceived (const juce::OSCMessage& m) override
    {
        const auto a = m.getAddressPattern().toString();
        {
            const juce::ScopedLock sl (lock);
            got.emplace_back (a, (! m.isEmpty() && m[0].isFloat32()) ? m[0].getFloat32() : -12345.0f);
        }
        if (a == "/sendall") sendState();
        if (a == "/sendstate")                       // TotalMix answers with its status messages
        {
            juce::OSCMessage s { juce::OSCAddressPattern ("/status/dsp") };
            s.addFloat32 (9.0f);
            out.send (s);
        }
    }
    void oscBundleReceived (const juce::OSCBundle&) override {}

    void sendState()
    {
        auto f = [] (const char* a, float v) { juce::OSCMessage m { juce::OSCAddressPattern (a) }; m.addFloat32 (v); return m; };
        auto t = [] (const char* a, const char* v) { juce::OSCMessage m { juce::OSCAddressPattern (a) }; m.addString (v); return m; };
        juce::OSCBundle b;
        for (auto& m : { t ("/status/device", "MADIface XT (12345678)"), t ("/input/0/name", "MADI 1/2"), f ("/input/0/stereo", 1.0f),
                         t ("/output/0/name", "AN 1/2"), f ("/output/0/stereo", 1.0f), f ("/output/0/volume", -6.0f), f ("/output/0/loopback", 0.0f),
                         t ("/output/2/name", "Phones"), f ("/output/2/stereo", 1.0f), f ("/output/2/loopback", 0.0f),
                         f ("/mix/in/0/0/fader", -300.0f), f ("/mix/in/0/2/fader", -300.0f), f ("/controlroom/mainout", 0.0f),
                         f ("/controlroom/phones1", 2.0f), f ("/controlroom/dim", 0.0f) })
            b.addElement (m);
        out.send (b);
        // Room EQ on both Main Out channels (bands 1-9, delay, level trim)
        for (int ch : { 0, 1 })
        {
            juce::OSCBundle r;
            const juce::String base = "/output/" + juce::String (ch) + "/";
            auto add = [&] (const juce::String& a, float v) { juce::OSCMessage m { juce::OSCAddressPattern (a) }; m.addFloat32 (v); r.addElement (m); };
            add (base + "roomeq/enable", 0.0f);
            for (int band = 1; band <= 9; ++band)
            {
                add (base + "roomeq/band" + juce::String (band) + "freq", 100.0f * band);
                add (base + "roomeq/band" + juce::String (band) + "gain", 0.0f);
                add (base + "roomeq/band" + juce::String (band) + "q", 1.0f);
            }
            add (base + "delay", 0.0f);
            add (base + "gain", 0.0f);
            out.send (r);
        }
    }

    bool received (const juce::String& address, float value)
    {
        const juce::ScopedLock sl (lock);
        for (auto& [a, v] : got) if (a == address && std::abs (v - value) < 1.0e-4f) return true;
        return false;
    }
    /** The last value sent to an address (or -12345 if none). */
    float last (const juce::String& address)
    {
        const juce::ScopedLock sl (lock);
        for (auto it = got.rbegin(); it != got.rend(); ++it) if (it->first == address) return it->second;
        return -12345.0f;
    }
    void clear() { const juce::ScopedLock sl (lock); got.clear(); }
};

/** A room for the virtual device: each output through its own delay and modes into input 1
    (input 2 hears the same 6 dB lower), one block late, as a loudspeaker and a microphone would. */
struct RobotRoom
{
    struct Path { tonkori::acoustics::Peak modes[2]; double z[2][2] {}; std::vector<float> line; int delay = 0, pos = 0; float gain = 1; };
    Path path[2];
    std::vector<float> fifo;
    size_t readPos = 0;
    juce::CriticalSection lock;

    RobotRoom()
    {
        path[0].modes[0] = { 60, 9, 5 };  path[0].modes[1] = { 140, 6, 4 };  path[0].delay = 120; path[0].gain = 1.0f;
        path[1].modes[0] = { 60, 8, 5 };  path[1].modes[1] = { 140, 5, 4 };  path[1].delay = 150; path[1].gain = 0.891f;   // farther, 1 dB lower
        for (auto& p : path) p.line.assign (1024, 0.0f);
    }

    float through (Path& p, float x, double rate)
    {
        double v = x;
        for (int m = 0; m < 2; ++m)
        {
            const auto k = p.modes[m].coefs (rate);
            const double y = k.b0 * v + p.z[m][0];
            p.z[m][0] = k.b1 * v - k.a1 * y + p.z[m][1];
            p.z[m][1] = k.b2 * v - k.a2 * y;
            v = y;
        }
        p.line[(size_t) p.pos] = (float) v;
        const float out = p.line[(size_t) ((p.pos - p.delay + 1024) % 1024)];
        p.pos = (p.pos + 1) % 1024;
        return out * p.gain;
    }

    void tap (const float* const* outs, int numOuts, int n, double rate)
    {
        const juce::ScopedLock sl (lock);
        for (int i = 0; i < n; ++i)
            fifo.push_back (through (path[0], numOuts > 0 ? outs[0][i] : 0.0f, rate) + through (path[1], numOuts > 1 ? outs[1][i] : 0.0f, rate));
    }

    void source (float* const* ins, int numIns, int n)
    {
        const juce::ScopedLock sl (lock);
        for (int i = 0; i < n; ++i)
        {
            const float v = readPos < fifo.size() ? fifo[readPos++] : 0.0f;
            if (numIns > 0) ins[0][i] = v;
            if (numIns > 1) ins[1][i] = v * 0.5f;
        }
        if (readPos > 65536) { fifo.erase (fifo.begin(), fifo.begin() + (long) readPos); readPos = 0; }
    }
};

/** On a Mac the menu bar is the system's: every time the commands' state changes, JUCE builds every menu again
    (MenuBarModel::getMenuForIndex for each title) and reads each item, its shortcut included. Elsewhere a menu is
    built only when it is opened. So that the robots run the code a Mac runs, as often as a Mac runs it, this does
    the same on the other systems while a robot runs. */
struct MacLikeMenuBar : juce::MenuBarModel::Listener
{
    MacLikeMenuBar (juce::MenuBarModel& m, juce::ApplicationCommandManager& c) : model (m), commands (c) { model.addListener (this); }
    ~MacLikeMenuBar() override { model.removeListener (this); }

    void menuBarItemsChanged (juce::MenuBarModel*) override
    {
        const auto names = model.getMenuBarNames();
        std::vector<juce::PopupMenu> built;
        for (int i = 0; i < names.size(); ++i)
        {
            built.push_back (model.getMenuForIndex (i, names[i]));
            const auto& menu = built.back();
            for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
            {
                auto& item = it.getItem();
                chars += item.text.length();
                if (item.commandManager != nullptr && item.itemID != 0)
                    keys += item.commandManager->getKeyMappings()->getKeyPressesAssignedToCommand (item.itemID).size();
            }
        }
        held.swap (built);              // the Mac's menu items keep a copy of each item (its action too) until the next build
        ++builds;
    }
    void menuCommandInvoked (juce::MenuBarModel*, const juce::ApplicationCommandTarget::InvocationInfo&) override {}

    juce::MenuBarModel& model;
    juce::ApplicationCommandManager& commands;
    std::vector<juce::PopupMenu> held;
    int builds = 0;
    juce::int64 chars = 0, keys = 0;
};

class Robot : public tonkori::testing::RobotBase, private juce::Timer
{
public:
    explicit Robot (MainComponent& m) : mc (m), opt (tonkori::testing::robotOptions()), rng (opt.seed)
    {
       #if ! JUCE_MAC
        if (juce::SystemStats::getEnvironmentVariable ("TONKORI_ROBOT_NO_MAC_MENUS", {}).isEmpty())
            macMenus = std::make_unique<MacLikeMenuBar> (mc, mc.commandManager);
       #endif
        logFile = opt.dir.getChildFile ("robot.log");
        logFile.deleteFile();
        logStream = std::make_unique<juce::FileOutputStream> (logFile);
        out = opt.dir.getChildFile ("out");
        out.deleteRecursively();
        out.createDirectory();
        log ("robot " + opt.mode + ", seed " + juce::String (opt.seed) + ", " + juce::String (opt.seconds) + " s, step " + juce::String (opt.stepMs) + " ms");
        // before any step reads one: the app's settings as the first robot found them (TONKORI_ROBOT_SETTINGS, which
        // the build Mac's robots step sets). A robot that runs to its end puts back what it changed (below); one the
        // watchdog kills, or that crashes, cannot, and the next robot starts from these all the same (RobotSettings.h)
        if (const auto settingsNote = tonkori::testing::settings::isolate (mc.props()); settingsNote.isNotEmpty())
        {
            log ("  " + settingsNote);
            report.add ("        " + settingsNote);
        }
        makeFixtures();
        if (putsSettingsBack()) noteSettings();
        buildActions();
        buildStabilityActions();                        // lane D: --robot conform (RobotStability.inc)
        if (opt.mode == "filemenu") buildFileMenuScript();
        if (opt.mode == "menus") buildMenusScript();
        if (opt.mode == "shots") buildShotsScript();
        if (opt.mode == "assistant") buildAssistantScript();
        if (opt.mode == "llm") buildLlmScript();
        if (opt.mode == "templates") buildTemplateSteps();
        if (opt.mode == "drop") buildDropScript();
        if (opt.mode == "ownprocess") buildOwnProcessScript();
        if (opt.mode == "midi") buildMidiScript();
        if (opt.mode == "speed") buildSpeedScript();
        if (opt.mode == "feel") buildFeelScript();               // RobotFeel.inc: dragging on the grid and free of it, the whole clip shown as it goes
        if (opt.mode == "transport") buildTransportScript();     // RobotTransport.inc: where Play and Record start, one ruler, nothing ends a take
        if (opt.mode == "tools") buildToolsScript();     // RobotTools.inc: no click when switching tools
        if (opt.mode == "spectral") buildSpectralScript();   // RobotSpectral.inc on its own (it is part of the File menu's robot too)
        if (opt.mode == "nomos") buildNomosScript();     // RobotNomos.inc on its own (it is part of the midi robot too)
        if (opt.mode == "manual") buildManualScript();
        if (opt.only.isNotEmpty())
            script.erase (std::remove_if (script.begin(), script.end(), [this] (const auto& s) { return ! s.name.contains (opt.only); }), script.end());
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
    std::unique_ptr<MacLikeMenuBar> macMenus;              // (not on a Mac, which has the real one)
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

    /** The robots that run a script of steps, each checked (the chaos robot acts at random instead). */
    bool scripted() const
    {
        return opt.mode == "filemenu" || opt.mode == "menus" || opt.mode == "shots" || opt.mode == "assistant" || opt.mode == "templates"
            || opt.mode == "drop" || opt.mode == "ownprocess" || opt.mode == "midi" || opt.mode == "speed" || opt.mode == "manual" || opt.mode == "llm" || opt.mode == "nomos" || opt.mode == "spectral" || opt.mode == "tools" || opt.mode == "transport" || opt.mode == "feel";
    }

    void log (const juce::String& s)
    {
        const auto line = juce::String ((now() - started) / 1000.0, 2).paddedLeft (' ', 8) + "  " + s;
        std::cout << "[robot] " << line << std::endl;
        if (logStream != nullptr) { logStream->writeText (line + "\n", false, false, nullptr); logStream->flush(); }
    }

    //==============================================================================
    // Fixtures: audio and MIDI files to import
    juce::File tone, drums, midi, mono, hiRate, melody;
    juce::StringArray dialogsSeen;                       // every dialog box the robot answered, by title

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
        {
            // a clap made at a spot mic 1.8 m left and 5.2 m out of an AB pair 60 cm wide, heard on both (Compute Spot Mic Positions)
            std::vector<float> burst (1440);
            juce::Random br (11);
            for (size_t k = 0; k < burst.size(); ++k) burst[k] = (br.nextFloat() * 2.0f - 1.0f) * 0.8f * (float) std::exp (-(double) k / 192.0);
            const double c = 331.3 + 0.606 * 20.0, dL = std::sqrt (1.5 * 1.5 + 5.2 * 5.2), dR = std::sqrt (2.1 * 2.1 + 5.2 * 5.2);
            const int t0 = 48000, iL = t0 + juce::roundToInt (dL / c * 48000.0), iR = t0 + juce::roundToInt (dR / c * 48000.0);
            auto at = [&burst] (int i, int start, float g) { const int k = i - start; return k >= 0 && k < (int) burst.size() ? g * burst[(size_t) k] : 0.0f; };
            clapSpot = fixtures.getChildFile ("robot clap spot.wav");
            clapMain = fixtures.getChildFile ("robot clap main.wav");
            writeWav (clapSpot, 1, 3.0, [&] (int, int i) { return at (i, t0, 1.0f); });
            writeWav (clapMain, 2, 3.0, [&] (int ch, int i) { return ch == 0 ? at (i, iL, (float) (1.0 / dL)) : at (i, iR, (float) (1.0 / dR)); });
        }
        {
            // A phrase as an instrument plays it: A3 C4 E4 G4 A4 G4 E4 C4, half a second each, with harmonics (1/n),
            // 5 Hz vibrato of 15 cents, a 10 ms attack and a decay, the right channel 0.4 ms later, and room noise at -60 dB
            melody = fixtures.getChildFile ("robot melody.wav");
            juce::Random noise (11);
            std::vector<double> phase (2, 0.0);
            writeWav (melody, 2, 4.2, [&] (int c, int i)
            {
                const double t = i / 48000.0 - (c == 1 ? 0.0004 : 0.0);
                const int k = (int) std::floor (t / 0.5);
                float v = 0.0f;
                if (t >= 0.0 && k >= 0 && k < 8)
                {
                    const double local = t - k * 0.5;
                    const double hz = tonkori::notes::midiToHz (melodyNotes()[(size_t) k]) * std::pow (2.0, 0.15 / 12.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.0 * t));
                    const double env = juce::jmin (1.0, local / 0.01) * std::exp (-local * 2.5) * (local < 0.46 ? 1.0 : juce::jmax (0.0, 1.0 - (local - 0.46) / 0.04));
                    // the phase is the running sum of the frequency (sin (2 pi f(t) t) would bend the pitch by semitones)
                    if (local < 1.0 / 48000.0) phase[(size_t) c] = 0.0;
                    phase[(size_t) c] += 2.0 * juce::MathConstants<double>::pi * hz / 48000.0;
                    double sum = 0.0;
                    for (int h = 1; h <= 8; ++h) sum += std::sin (phase[(size_t) c] * h) / h;
                    v = (float) (0.22 * env * sum);
                }
                return v + (noise.nextFloat() * 2.0f - 1.0f) * 0.001f;
            });
        }
        {
            // 96 kHz, 90 s: an import that converts its rate for long enough to be cancelled
            hiRate = fixtures.getChildFile ("robot 96k.wav");
            if (! hiRate.existsAsFile())
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (hiRate.createOutputStream().release());
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (os != nullptr ? wav.createWriterFor (os.get(), 96000.0, 2, 24, {}, 0) : nullptr))
                {
                    os.release();
                    juce::AudioBuffer<float> b (2, 96000);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 330.0 * i / 96000.0));
                    for (int sec = 0; sec < 90; ++sec) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
            }
        }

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
            || dynamic_cast<te::AuxSendPlugin*> (p) != nullptr || dynamic_cast<te::AuxReturnPlugin*> (p) != nullptr
            || dynamic_cast<te::FreezePointPlugin*> (p) != nullptr;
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
    double fileSince = 0.0;           // when the file dialog was sent to its folder
    juce::String gaveUp;              // a dialog the robot cancelled because it would not take its file: said with the step that fails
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

    bool chooserShot = false;

    static juce::Component* findChildById (juce::Component* c, const juce::String& id)
    {
        if (c == nullptr) return nullptr;
        if (c->getComponentID() == id) return c;
        for (auto* k : c->getChildren()) if (auto* f = findChildById (k, id)) return f;
        return nullptr;
    }

    bool press (juce::Component* box, std::function<bool (const juce::String&)> which)
    {
        juce::Array<juce::TextButton*> buttons;
        collectButtons (box, buttons);
        for (auto* b : buttons)
            if (b->isShowing() && b->isEnabled() && which (b->getButtonText()))
            {
                log ("  dialog '" + box->getName() + "': " + b->getButtonText());
                dialogsSeen.add (box->getName());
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
        if (top != modalSeen) { modalSeen = top; modalSince = now(); fileStage = 0; cancelledModal = nullptr; }
        if (now() - modalSince > 90) shootDialog (top);
        if (holdDialogs)
        {
            if (busy && now() - modalSince > 2500) { shootAsking (holdName, holdTag); return true; }      // a dialog that waits inside its command
            return false;
        }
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

        if (findChild<juce::ProgressBar> (top) != nullptr)                        // a job is running: wait (or Cancel it, as a person would)
        {
            // a session opened while a job runs behind its window (chaos run 251: Open Session during Export Stems,
            // whose render then used the tracks the open had freed): once, for the File menu robot's step
            if (wrOpen != juce::File() && ! wrOpened && age > 100)
            {
                wrOpened = true;
                wrDuring = top->getName();
                mc.loadEdit (wrOpen);
                wrSameDuring = edit() == wrEditBefore;
            }
            // stem separation takes minutes on a slow machine: only the midi robot's own step lets it finish.
            // Anywhere else it is cancelled after a moment, as a person would, which also checks that a Cancel
            // stops it (build 49's first Cancel waited for the model and ended the app)
            const bool stemJob = top->getName().startsWith ("Separating stems") || top->getName().startsWith ("Fetching the stem models");
            if (top != cancelledModal && ((cancelProgress && age > 150) || (stemJob && ! stemsMayRun && age > 1500)))
            {
                if (press (top, [] (const juce::String& s) { return s == "Cancel"; }))
                {
                    ++progressCancels;
                    cancelledModal = top;
                    lastCancelAt = now();
                    if (stemJob) log ("  cancelled '" + top->getName() + "'");
                }
                else log ("  no Cancel button on '" + top->getName() + "'");
            }
            return true;
        }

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
                fileSince = now();
                return true;
            }
            // (its patience runs from here: leaving the folder it opened in waits until that one is read, and the person's own folder,
            // where the first OMF is looked for, takes a Mac seconds. It ran from the dialog's opening, and a file that had just become
            // ready was cancelled: "Import OMF: tracks 9, expected 18", 31 Dec, twice)
            const double waited = now() - fileSince;
            if (! browser->isSaveMode())
            {
                if (auto* list = findChild<juce::FileListComponent> (top)) list->setSelectedFile (currentAnswer.file);
                browser->setFileName (currentAnswer.file.getFileName());
            }
            const bool ready = browser->isSaveMode() || browser->getSelectedFile (0) == currentAnswer.file;
            if (waited > 20000)
            {
                gaveUp = "the file dialog '" + top->getName() + "' didn't accept " + currentAnswer.file.getFileName() + " in 20 s, and was cancelled";
                log ("  " + gaveUp);
                if (! press (top, [] (const juce::String& s) { return s == "Cancel"; })) top->exitModalState (0);
            }
            else if (ready && age > 400)
            {
                if (! press (top, [] (const juce::String& s) { return s == "Open" || s == "Save" || s == "OK" || s == "Choose"; }))
                    press (top, [] (const juce::String& s) { return s != "Cancel" && ! s.containsIgnoreCase ("folder"); });
            }
            else if (waited > 15000)
            {
                gaveUp = "the file dialog '" + top->getName() + "' did not show " + currentAnswer.file.getFileName() + " in 15 s, and was cancelled";
                log ("  " + gaveUp);
                press (top, [] (const juce::String& s) { return s == "Cancel"; });
            }
            return true;
        }

        if (auto* mx = dynamic_cast<tonkori::ui::MultiExportDialog*> (findChildById (top, "multiexport.panel")))
        {
            // Export Mix in Several Formats: the formats the step asked for, then Export..., as a person would
            if (age < 250) return true;
            if (! multiExportTargets.empty()) mx->setTargets (multiExportTargets);
            multiExportSeen = true;
            mx->confirm();
            return true;
        }

        if (findChildById (top, "tk.templateChooser") != nullptr)
        {
            // New Session's cards: the one remembered is chosen (the robot sets tkNewSessionFrom first)
            if (age < 250) return true;
            if (! chooserShot)
            {
                chooserShot = true;
                juce::FileOutputStream o (opt.dir.getChildFile ("new-session-chooser.png"));
                if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (top->createComponentSnapshot (top->getLocalBounds()), o); }
            }
            if (! press (top, [] (const juce::String& s) { return s == "Choose File..."; })) top->exitModalState (0);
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

        if (scripted()) { fileMenuTick(); return; }

        if ((now() - started) / 1000.0 > opt.seconds) { finish(); return; }
        chaosStep();
    }

    /** The app's saved settings as a robot that runs commands without checking their settings (the menus robot, which
        runs every command three times, and the chaos robot, at random) found them: it puts them back as it finishes,
        so the robots after it start from them. Main's runs 307, 310 and 332: the menus robot had left Mute Source When
        Converting to MIDI on, the chaos robot had or hadn't turned it off again, and the MIDI robot's phrase came out
        muted from Convert to MIDI, so Cmd-J rendered it silent. Only the app's own ("tk...", and the fade presets); the
        engine's (the plug-in list, the audio device) are its own business. */
    juce::StringPairArray settingsFound;

    bool putsSettingsBack() const { return opt.mode == "menus" || ! scripted(); }
    static bool appSetting (const juce::String& key) { return tonkori::testing::settings::isAppSetting (key); }

    void noteSettings()
    {
        settingsFound.clear();
        const auto& all = mc.props().getAllProperties();
        for (auto& k : all.getAllKeys()) if (appSetting (k)) settingsFound.set (k, all[k]);
    }

    /** Puts back what noteSettings() found; returns the settings that had changed. */
    juce::StringArray putSettingsBack()
    {
        auto& p = mc.props();
        const auto now = p.getAllProperties();
        juce::StringArray changed;
        for (auto& k : now.getAllKeys())
            if (appSetting (k) && ! settingsFound.containsKey (k)) { p.removeValue (k); changed.add (k); }
        for (auto& k : settingsFound.getAllKeys())
            if (! now.containsKey (k) || now[k] != settingsFound[k]) { p.setValue (k, settingsFound[k]); changed.add (k); }
        p.saveIfNeeded();
        return changed;
    }

    void finish()
    {
        finished = true;
        removeFakeLibrary();
        stopTimer();
        if (putsSettingsBack())
        {
            const auto changed = putSettingsBack();
            juce::StringArray left;
            const auto& now = mc.props().getAllProperties();
            for (auto& k : now.getAllKeys()) if (appSetting (k) && (! settingsFound.containsKey (k) || now[k] != settingsFound[k])) left.add (k);
            for (auto& k : settingsFound.getAllKeys()) if (! now.containsKey (k)) left.addIfNotAlreadyThere (k);
            const auto line = "the saved settings it changed are put back as it found them (" + juce::String (changed.size()) + ")"
                              + (changed.isEmpty() ? juce::String() : ": " + changed.joinIntoString (", "));
            log (line);
            report.add ((left.isEmpty() ? "PASS  " : "FAIL  ") + line + (left.isEmpty() ? juce::String() : "; still changed: " + left.joinIntoString (", ")));
            if (! left.isEmpty()) ++failures;
        }
        juce::String summary;
        summary << "robot " << opt.mode << " done: " << steps << " actions in " << juce::String ((now() - started) / 1000.0, 1) << " s";
        if (scripted()) summary << ", " << passes << " passed, " << failures << " failed";
        log (summary);
        if (macMenus != nullptr)
            log ("  the menu bar was built " + juce::String (macMenus->builds) + " times, as a Mac's would be (" + juce::String (macMenus->keys) + " shortcuts read)");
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
                                                      Cmd::importOmf, Cmd::exportOmf,     // as AAF (the File menu robot covers them)
                                                      Cmd::importEdl, Cmd::importFcpXml, Cmd::importAdl, Cmd::exportEdl, Cmd::exportXmeml,   // lists and MXF: as AAF
                                                      Cmd::exportFcpxml, Cmd::exportAdl, Cmd::exportAafMediaComposer, Cmd::exportMixMxf,
                                                      Cmd::exportDsd };                   // renders at DXD and writes a DSD file each time (the menu robot covers it)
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
        int patienceMs = 0;                       // after waitMs, the check is tried again until it passes or this runs out
    };
    std::vector<Step> script;
    size_t stepIndex = 0;
    bool stepStarted = false;
    double stepAt = 0, quietSince = 0;

    void answer (const juce::File& f) { answers.push_back ({ f }); }
    std::unique_ptr<sharedtest::Hub> sharedHub;      // RobotShared.inc: a GitHub of the robot's own
    juce::String sharedSaid;
    juce::String routed;                             // RobotRouting.inc: what went wrong in a step
    juce::File movie;                                // RobotMovieSound.inc: a 5.1 movie of the robot's own
    juce::String movieSaid;
    juce::StringArray movieChoices;
    int movieDefault = -1;
    juce::File spectralBefore;                       // RobotShared.inc: what the clip played before its spectrum was edited
    double spectralAt = 0.0;
    float spectralX = 0.0f, spectralTurned = -1.0f;          // where a region was on the picture, and where it was with the clip reversed
    juce::File current() { return edit() ? tonkori::session::editFile (*edit()) : juce::File(); }
    juce::StringArray persistBefore;          // RobotFixList.inc: the session as saved
    juce::File persistFile;
    juce::StringArray consoleBefore;          // RobotFixList.inc: the session as saved with the Classic Console on
    bool consoleWasOn = false, mixerWasShown = false;
    double clickPlayAt = 0.0;                 // when the click-then-Play steps pressed Play (ms, high resolution)
    double clickPlayPos = -1.0;               // and the transport's position just after it (s)
    juce::File sessions() { return MainComponent::getSessionsFolder(); }

    void S (const juce::String& name, std::function<void()> act, std::function<juce::String()> check, int waitMs = 1000)
    {
        script.push_back ({ name, std::move (act), std::move (check), waitMs });
    }

    /** A step whose result arrives on its own time (a timer, another process, a background job): checked after
        waitMs, and again until it passes or patienceMs more have gone (a loaded build Mac is slow, not wrong). */
    void SP (const juce::String& name, std::function<void()> act, std::function<juce::String()> check, int waitMs, int patienceMs)
    {
        script.push_back ({ name, std::move (act), std::move (check), waitMs, patienceMs });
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

    /** A step that reads LibAAF's AAFs fails without them: from main's run 310 to 332 the robots ran in a job of their
        own with no libs/, and the AAF steps passed having imported nothing. */
    static juce::String missingAafFixtures()
    {
        return "LibAAF's test AAFs are not on this machine (" + aafFixtures().getFullPathName() + "): scripts/fetch-fixtures.sh fetches them";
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
    bool launcherRefused = false;
    int clipsBefore = 0;

    void buildFileMenuScript()
    {
        namespace ss = tonkori::session;
        auto stems = out.getChildFile ("stems");
        auto clipsDir = out.getChildFile ("clips");

        S ("New Session (.tki)", [this] { answer (sessions().getChildFile ("FM Session")); invoke (Cmd::newSet); },
           [this] { auto f = current(); return f == sessions().getChildFile ("FM Session.tki") && f.existsAsFile() ? juce::String() : "current session is " + f.getFullPathName(); });
        // the session the app opened keeps 200 undo steps (group 223 tests the setting; this, that the app makes it):
        // 250 large steps on a tree of the robot's own through the session's undo, 200 undone, then the history cleared
        S ("The new session keeps 200 undo steps", [] {},
           [this]
           {
               auto& um = edit()->getUndoManager();
               um.clearUndoHistory();
               juce::ValueTree v ("ROBOTUNDO");
               for (int step = 0; step < 250; ++step)
               {
                   um.beginNewTransaction ("robot step " + juce::String (step + 1));
                   for (int c = 0; c < 300; ++c) v.setProperty ("p" + juce::String (c), step, &um);
               }
               int undone = 0;
               while (um.canUndo() && undone < 260) { um.undo(); ++undone; }
               um.clearUndoHistory();
               return undone == tonkori::session::undoSteps ? juce::String() : juce::String (undone) + " of 250 large steps could be undone (" + juce::String (tonkori::session::undoSteps) + " wanted)";
           });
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
#include "RobotMusicXml.inc"
#include "RobotMusicTools.inc"
#include "RobotShared.inc"
#include "RobotNotes.inc"
#include "RobotLayers.inc"
        #include "RobotSpectral.inc"
#include "RobotRouting.inc"
#include "RobotMovieSound.inc"
#include "RobotAdm.inc"
#include "RobotOwnerFixes.inc"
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
        S ("File > Export > Export Mix in Several Formats (WAV 24-bit 96 kHz, WAV 16-bit 44.1 kHz, MP3): three files and a log with one render pass", [this]
           {
               namespace cd = tonkori::codec;
               multiExportTargets = { { cd::Kind::wav, 24, 0, 96000 }, { cd::Kind::wav, 16, 0, 44100 }, { cd::Kind::mp3, 0, 320, 44100 } };
               multiExportSeen = false;
               if (mc.view) mc.view->timeSelection.reset();
               answer (out.getChildFile ("FM Multi"));
               invoke (Cmd::exportMulti);
           },
           [this]
           {
               juce::String why;
               if (! multiExportSeen) why << "its window did not open; ";
               for (auto [name, rate] : { std::pair<const char*, int> { "FM Multi 24-96.wav", 96000 }, { "FM Multi 16-44.1.wav", 44100 } })
                   if (auto r = checkWav (out.getChildFile (name), rate); r.isNotEmpty()) why << r << "; ";
               const auto mp3 = tonkori::codec::probe (out.getChildFile ("FM Multi 320-44.1.mp3"));
               if (! mp3.opened || mp3.rate != 44100) why << "the MP3 did not open at 44.1 kHz; ";
               const auto log = out.getChildFile ("FM Multi export log.txt").loadFileAsString();
               int passes = 0;
               for (auto& l : juce::StringArray::fromLines (log)) if (l.startsWith ("Render pass")) ++passes;
               if (passes != 1) why << "the log shows " << passes << " render passes; ";
               multiExportTargets.clear();
               return why;
           }, 8000);
        S ("Export Stems", [this, stems] { stems.createDirectory(); answer (stems); invoke (Cmd::exportStems); },
           [stems] { auto f = stems.findChildFiles (juce::File::findFiles, true, "*.wav"); return f.size() >= 2 ? juce::String() : "stems: " + juce::String (f.size()) + " files"; }, 6000);
        S ("Export Stems, and another session opened while they render (as chaos run 251 did): the open waits for the export, every stem is written, nothing crashes", [this]
           {
               wrBack = current();
               wrOpen = wrBack.getSiblingFile ("Robot While Rendering.tki");
               wrBack.copyFileTo (wrOpen);
               wrStems = out.getChildFile ("stems while opening");
               wrStems.deleteRecursively();
               wrStems.createDirectory();
               wrOpened = false;
               wrSameDuring = true;
               wrEditBefore = edit();
               if (mc.view) mc.view->timeSelection.reset();
               answer (wrStems);
               invoke (Cmd::exportStems);
           },
           [this]
           {
               if (! wrOpened) return juce::String ("no progress window came up to open a session behind");
               if (! wrSameDuring) return "the session was replaced while '" + wrDuring + "' was running";
               const auto written = wrStems.findChildFiles (juce::File::findFiles, true, "*.wav").size();
               if (current() != wrOpen) return "the session asked for during the export never opened (" + juce::String (written) + " stems written)";
               return written >= 2 ? juce::String() : "stems: " + juce::String (written) + " files";
           }, 9000);
        S ("Back to the File menu robot's own session", [this] { wrOpen = juce::File(); mc.loadEdit (wrBack); },
           [this] { return current() == wrBack ? juce::String() : "opened " + current().getFileName(); }, 3000);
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
        SP ("Import OMF (the one just exported, embedded media)", [this]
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
           }, 6000, 30000);
        // Interchange (lane C): each list exported with its media and imported back; the AAF for Media Composer; the mix as MXF
        auto listStep = [this] (const juce::String& what, juce::CommandID cmd, const juce::String& fileName)
        {
            S ("Export " + what, [this, cmd, fileName] { mc.props().setValue ("tkListMediaRefer", 0); answer (out.getChildFile (fileName)); invoke (cmd); },
               [this, fileName]
               {
                   const auto f = out.getChildFile (fileName);
                   if (auto e = expectFile (f); e.isNotEmpty()) return e;
                   const auto text = f.loadFileAsString();
                   tonkori::exchange::tl::Timeline t;
                   tonkori::exchange::tl::Report r;
                   bool ok = false;
                   if (f.hasFileExtension ("edl")) ok = tonkori::exchange::edl::read (text, 48000, tonkori::tc::r25, t, r);
                   else if (f.hasFileExtension ("adl")) ok = tonkori::exchange::adl::read (text, t, r);
                   else ok = tonkori::exchange::fcpxml::read (text, 48000, t, r);
                   if (! ok) return "can't read it back: " + r.error;
                   if (t.numClips() == 0) return juce::String ("no clips in it");
                   if (f.getSiblingFile (f.getFileNameWithoutExtension() + " Media").findChildFiles (juce::File::findFiles, false, "*.wav").isEmpty())
                       return juce::String ("no media beside it");
                   return juce::String();
               }, 8000);
        };
        auto importStep = [this] (const juce::String& what, juce::CommandID cmd, const juce::String& fileName)
        {
            S ("Import " + what + " (the one just exported)", [this, cmd, fileName] { tracksBefore = tracks().size(); answer (out.getChildFile (fileName)); invoke (cmd); },
               [this] { return tracks().size() > tracksBefore ? juce::String() : juce::String ("no tracks imported"); }, 6000);
        };
        listStep ("CMX EDL (media copied)", Cmd::exportEdl, "FM EDL.edl");
        importStep ("CMX EDL", Cmd::importEdl, "FM EDL.edl");
        listStep ("XMEML", Cmd::exportXmeml, "FM FCP7.xml");
        importStep ("XMEML", Cmd::importFcpXml, "FM FCP7.xml");
        listStep ("FCPXML", Cmd::exportFcpxml, "FM FCPX.fcpxml");
        importStep ("FCPXML", Cmd::importFcpXml, "FM FCPX.fcpxml");
        listStep ("AES31 ADL", Cmd::exportAdl, "FM ADL.adl");
        importStep ("AES31 ADL", Cmd::importAdl, "FM ADL.adl");
        S ("Export AAF with MXF Media (OP-Atom)", [this] { answer (out.getChildFile ("FM MC.aaf")); invoke (Cmd::exportAafMediaComposer); },
           [this]
           {
               const auto aaf = out.getChildFile ("FM MC.aaf");
               if (auto e = expectFile (aaf); e.isNotEmpty()) return e;
               const auto look = tonkori::exchange::inspectAaf (aaf);
               if (! look.ok) return "LibAAF can't read it: " + look.error;
               const auto mxfs = out.getChildFile ("Avid MediaFiles").getChildFile ("MXF").getChildFile ("FM MC").findChildFiles (juce::File::findFiles, false, "*.mxf");
               if (mxfs.isEmpty()) return juce::String ("no MXF media in Avid MediaFiles/MXF/FM MC");
               const auto info = tonkori::exchange::mxf::probe (mxfs[0]);
               if (! info.opened || info.rate != 48000 || info.channels != 1) return "the MXF media isn't 48 kHz mono: " + juce::String (info.rate) + " Hz, " + juce::String (info.channels) + " ch";
               return juce::String();
           }, 12000);
        S ("Export Mix as MXF (OP-Atom)", [this] { if (mc.view) mc.view->timeSelection.reset(); answer (out.getChildFile ("FM Mix MXF.mxf")); invoke (Cmd::exportMixMxf); },
           [this]
           {
               const auto files = out.findChildFiles (juce::File::findFiles, false, "FM Mix MXF*.mxf");
               if (files.isEmpty()) return juce::String ("no MXF file written");
               for (auto& f : files)
               {
                   const auto info = tonkori::exchange::mxf::probe (f);
                   if (! info.opened || info.rate != 48000 || info.channels != 1 || info.videoStreams != 0)
                       return f.getFileName() + " isn't a 48 kHz mono MXF";
               }
               return juce::String();
           }, 8000);
        S ("Import Audio: an MXF with no picture comes in as audio", [this]
           {
               clipsBefore = clips().size();
               const auto files = out.findChildFiles (juce::File::findFiles, false, "FM Mix MXF*.mxf");
               answer (files.isEmpty() ? out.getChildFile ("FM Mix MXF L.mxf") : files[0]);
               invoke (Cmd::importAudio);
           },
           [this] { return clips().size() > clipsBefore ? juce::String() : juce::String ("no clip from the MXF"); }, 6000);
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
        // twice: on a card whose blocks come as they come here, and on one whose thread wakes up to 34 ms late and then runs
        // what is overdue back to back (the build Mac did so by itself on 31 Dec, and the chase held 22.6 ms off)
        for (const double late : { 0.0, 34.0 })
        {
        S (late > 0 ? "Chase LTC on a card whose blocks come up to 34 ms late" : "Chase LTC from the audio input (25 fps from 01:00:10:00)", [this, late]
           {
               tonkori::tc::setRate (*edit(), tonkori::tc::r25, nullptr);
               tonkori::tc::setStart (*edit(), 3600.0, nullptr);
               auto enc = std::make_shared<tonkori::ltc::Encoder>();
               auto t0 = std::make_shared<double> (-1.0);
               // how much sound the card gave, and how much of it the engine took: it leaves blocks out when it finds the processor too busy
               ltcFed = t0; ltcStreamFrom = mc.engine.getDeviceManager().getCurrentStreamTime();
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
               // the error is read every 100 ms from three seconds in to nine (after the lock), with the count of the
               // chase's corrections at each reading: one reading can catch a stalled machine, their median cannot. The
               // chase corrects a standing offset more than a quarter frame out once it is sure of it (a second and a half
               // of readings), so the readings are judged where it held still: a correction starts a new stretch, and the
               // first readings after one are the error from before it, not yet read again (Build 70: the median of a fixed
               // window spanning a correction failed one run in two on the build Mac)
               chaseErrors = std::make_shared<std::vector<double>>();
               tonkori::audio::VirtualAudioDevice::worstLateMs().store (0.0);     // how evenly the blocks come, for the report
               tonkori::audio::VirtualAudioDevice::lateBlocks().store (0);
               tonkori::audio::VirtualAudioDevice::wakesLateMs().store (late);
               for (int k = 30; k < 90; ++k)
                   juce::Timer::callAfterDelay (k * 100, [this, keep = chaseErrors]
                   {
                       if (mc.sync == nullptr) return;
                       const auto st = mc.sync->getStatus();
                       keep->push_back (st.errorMs);
                       keep->push_back ((double) (st.relocks + st.fineTrims));
                   });
           },
           [this]
           {
               const auto st = mc.sync->getStatus();
               auto& t = mc.edit->getTransport();
               juce::String result;
               auto& dm = mc.engine.getDeviceManager();
               const double leftOut = ltcFed != nullptr ? *ltcFed - (dm.getCurrentStreamTime() - ltcStreamFrom) : 0.0;
               const auto card = " (the card's blocks: " + juce::String (tonkori::audio::VirtualAudioDevice::lateBlocks().load()) + " a block late or more, the worst "
                               + juce::String (tonkori::audio::VirtualAudioDevice::worstLateMs().load(), 1) + " ms; the engine left out " + juce::String (juce::roundToInt (leftOut * 1000.0))
                               + " ms of them; " + juce::String (st.relocks) + " relocks, " + juce::String (st.fineTrims) + " fine trims)";
               // the readings in stretches without a correction, less each stretch's first four (the 150 ms the chase
               // waits after a jump, and its first readings after it); the last stretch of a second and a half or more
               const auto raw = chaseErrors != nullptr ? *chaseErrors : std::vector<double>();
               std::vector<double> errors, stretch;
               int stretches = 0;
               for (size_t i = 0; i + 1 < raw.size(); i += 2)
               {
                   const bool fresh = i == 0 || raw[i + 1] != raw[i - 1];
                   if (fresh) { if (stretch.size() >= 15) errors = stretch; stretch.clear(); ++stretches; }
                   stretch.push_back (raw[i]);
               }
               if (stretch.size() >= 15) errors = stretch;
               if (errors.size() > 4) errors.erase (errors.begin(), errors.begin() + 4);
               std::sort (errors.begin(), errors.end());
               const double median = errors.empty() ? st.errorMs : errors[errors.size() / 2];
               // how sure that median is: the readings' spread (their middle three fifths, so a few wild ones from a
               // stalled machine do not count), as the chase itself judges a standing offset
               const double spread = errors.size() >= 5 ? (errors[errors.size() * 4 / 5] - errors[errors.size() / 5]) / 1.683 : 0.0;
               const double medianSe = errors.empty() ? 0.0 : 1.2533 * spread / std::sqrt ((double) errors.size());
               if (! st.haveIncoming) result = "no LTC read";
               else if (st.state != tonkori::sync::Chase::State::locked || ! t.isPlaying())
                   result = "not locked (state " + juce::String ((int) st.state) + ", playing " + juce::String ((int) t.isPlaying()) + ")";
               else
               {
                   // where it plays against where the LTC says it should
                   const double expected = st.incoming - 3600.0;
                   const double at = t.getPosition().inSeconds();
                   // within a quarter frame (10 ms at 25 fps), or not surely beyond it: two of the median's standard
                   // errors (the chase itself corrects only past four)
                   if (errors.empty())
                       result = "it never held still for a second and a half: " + juce::String (stretches) + " stretches between corrections in six seconds" + card;
                   else if (std::abs (median) - 2.0 * medianSe > 10.0 || std::abs (at - expected) > 0.25)
                       result = "locked " + juce::String (median, 1) + " ms off (the sound card's blocks: " + juce::String (tonkori::audio::VirtualAudioDevice::lateBlocks().load())
                              + " a block late or more, the worst " + juce::String (tonkori::audio::VirtualAudioDevice::worstLateMs().load(), 1) + " ms; median of "
                              + juce::String ((int) errors.size()) + " readings held still, "
                                + (errors.empty() ? juce::String() : juce::String (errors.front(), 1) + " to " + juce::String (errors.back(), 1)) + " ms); at "
                                + juce::String (at, 3) + " s, LTC says " + juce::String (expected, 3) + "; " + juce::String (st.relocks) + " relocks, "
                                + juce::String (st.fineTrims) + " fine trims; its last look: median " + juce::String (st.fineCheck.median * 1000.0, 1)
                                + " ms, spread " + juce::String (st.fineCheck.sigma * 1000.0, 1) + " ms, slide " + juce::String (st.fineCheck.slide * 1000.0, 1)
                                + " ms over " + juce::String (st.fineCheck.n) + " readings";
               }
               log ("  LTC chase: incoming " + juce::String (st.incoming - 3600.0, 3) + " s, error now " + juce::String (st.errorMs, 2) + " ms, median " + juce::String (median, 2)
                    + " ms (its standard error " + juce::String (medianSe, 2) + " ms) over " + juce::String ((int) errors.size()) + " readings held still, of "
                    + juce::String (stretches) + " stretches (" + (errors.empty() ? juce::String() : juce::String (errors.front(), 1) + " to " + juce::String (errors.back(), 1))
                    + ")" + card);
               chaseErrors = nullptr;
               tonkori::audio::VirtualAudioDevice::wakesLateMs().store (0.0);
               {
                   const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
                   tonkori::audio::VirtualAudioDevice::inputSource() = nullptr;
               }
               return result;
           }, 9400);
        S (late > 0 ? "Chase stops when the LTC stops, on that card" : "Chase stops when the LTC stops", [] {},
           [this]
           {
               const bool stopped = ! mc.edit->getTransport().isPlaying();
               auto s = mc.sync->getSettings();
               s.chase = tonkori::sync::SyncController::Source::off;
               mc.sync->setSettings (s);
               return stopped ? juce::String() : juce::String ("still playing after the LTC stopped");
           }, 1500);
        }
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
               if (! aafFixtures().isDirectory()) return missingAafFixtures();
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
           [this]
           {
               if (current().getFileName() != "FM Save As.tki") return "current session is " + current().getFileName();
               // the version before the AAF came in: its clip sits at an hour. (An autosave made since once counted as
               // the newest backup, clip and all: every export after it was an hour long, and the robot ran out of time)
               const double end = edit()->getLength().inSeconds();
               return end < 600.0 ? juce::String() : "it went back to a version made after the last save: the session is " + juce::String (end, 0) + " s long";
           }, 2000);
        S ("New Session from AAF (Media Composer, 29.97 drop-frame)", [this]
           {
               invoke (Cmd::save);
               answer (aafFixtures().getChildFile ("MC_TC_29.97_DF.aaf"));
               invoke (Cmd::newFromAaf);
           },
           [this]
           {
               if (! aafFixtures().isDirectory()) return missingAafFixtures();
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
        #include "RobotFixList.inc"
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
        buildImmersiveStemsSteps();                     // lane D: Tonkori Immersive stems (RobotImmersiveStems.inc)
        // Build 71, item 6: "when trimming a clip the clip itself flashes and disappears". A clip is trimmed, start and
        // end, ten steps a drag; after each step the messages are let run and the canvas is photographed: the clip's area
        // must still show the clip as it did before the drag. Build 79 fixed it for clips played through a proxy (group
        // 222) and this passed at 100 % on the build Mac for a plain clip and the Trim tool; the other ways a clip is
        // trimmed are here too: the Smart tool at an edge, Shuffle and Grid, a clip with fades, and while playing
        S ("Trim: a clip stays drawn through every step of a trim, both edges: Trim and Smart tools, Slip, Shuffle and Grid, with fades, while playing", [this]
           {
               trimWorst = 2.0f; trimReport.clear(); trimMissed.clear();
               auto* canvas = autoCanvas();
               if (canvas == nullptr || tracks().isEmpty()) { trimWorst = -1.0f; return; }
               transaction ("trim frames");
               const auto oldTool = mc.view->tool;
               const auto oldMode = mc.view->mode;
               const bool oldFollow = mc.view->follow;
               auto& transport = edit()->getTransport();

               // one variant: a fresh clip, trimmed at its start and then its end
               auto variant = [&] (const juce::String& label, tui::Tool tool, tui::EditMode mode, double pps, bool fades, bool playing)
               {
                   auto clip = tracks()[0]->insertWaveClip ("Trim Me", tone, { { te::TimePosition::fromSeconds (200.0), te::TimePosition::fromSeconds (206.0) }, {} }, false);
                   if (clip == nullptr) { trimWorst = -1.0f; return; }
                   if (fades) { clip->setFadeIn (te::TimeDuration::fromSeconds (0.5)); clip->setFadeOut (te::TimeDuration::fromSeconds (0.5)); }
                   mc.view->tool = tool;
                   mc.view->mode = mode;
                   mc.view->follow = false;                          // the clip stays where the drag is while playing
                   if (playing) { transport.setPosition (te::TimePosition::fromSeconds (199.0)); transport.play (false); }
                   for (bool startEdge : { true, false })
                   {
                       mc.view->pixelsPerSecond = pps;
                       mc.view->viewStart = clip->getPosition().getStart().inSeconds() - 1.0;
                       mc.view->changed();
                       juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
                       const float still = drawnShare (*canvas, *clip);
                       const auto r = canvas->getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (*clip)).toFloat();
                       // the Trim tool trims from either half; the Smart tool within 7 px of an edge, below the fade corners
                       const float inset = tool == tui::Tool::smart ? 3.0f : juce::jmin (20.0f, r.getWidth() * 0.2f);
                       const float y = tool == tui::Tool::smart ? r.getY() + r.getHeight() * 0.75f : r.getCentreY();
                       const auto at = juce::Point<float> (startEdge ? r.getX() + inset : r.getRight() - inset, y);
                       autoDown = at;
                       const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
                       const auto before = clip->getPosition();
                       canvas->mouseDown (autoEvent (*canvas, at, mods));
                       float worst = 2.0f;
                       auto p = at;
                       for (int k = 1; k <= 10; ++k)
                       {
                           p = at + juce::Point<float> ((startEdge ? 1.0f : -1.0f) * (float) (pps * 0.05 * k), 0.0f);    // 50 ms a step, inward
                           canvas->mouseDrag (autoEvent (*canvas, p, mods));
                           juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
                           worst = juce::jmin (worst, still > 0.0f ? drawnShare (*canvas, *clip) / still : 0.0f);
                       }
                       canvas->mouseUp (autoEvent (*canvas, p, {}));
                       juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
                       worst = juce::jmin (worst, still > 0.0f ? drawnShare (*canvas, *clip) / still : 0.0f);
                       // the drag must have trimmed, or a clip that stayed drawn proves nothing
                       const auto after = clip->getPosition();
                       const double shorter = (before.getLength() - after.getLength()).inSeconds();
                       const bool trimmed = shorter > 0.05 && (startEdge ? after.getStart() > before.getStart() : after.getEnd() < before.getEnd());
                       if (! trimmed) trimMissed.add (label + " " + (startEdge ? "start" : "end"));
                       trimReport.add (label + " " + (startEdge ? "start" : "end") + ": " + juce::String (juce::roundToInt (100.0f * worst)) + "% (" + juce::String (shorter, 2) + " s off)");
                       trimWorst = juce::jmin (trimWorst, worst);
                   }
                   if (playing) transport.stop (false, false);
                   clip->removeFromParent();
               };
               variant ("Trim, Slip, 60 px/s", tui::Tool::trim, tui::EditMode::slip, 60.0, false, false);
               variant ("Trim, Slip, 240 px/s", tui::Tool::trim, tui::EditMode::slip, 240.0, false, false);
               variant ("Smart at the edge, Slip", tui::Tool::smart, tui::EditMode::slip, 240.0, false, false);
               variant ("Trim, Shuffle", tui::Tool::trim, tui::EditMode::shuffle, 240.0, false, false);
               variant ("Trim, Grid", tui::Tool::trim, tui::EditMode::grid, 240.0, false, false);
               variant ("Smart, a clip with fades", tui::Tool::smart, tui::EditMode::slip, 240.0, true, false);
               variant ("Trim, while playing", tui::Tool::trim, tui::EditMode::slip, 240.0, false, true);
               mc.view->tool = oldTool;
               mc.view->mode = oldMode;
               mc.view->follow = oldFollow;
           },
           [this]
           {
               report.add ("        the clip's area drawn during each trim, the worst step against the clip before it: " + trimReport.joinIntoString (", "));
               if (trimWorst < 0.0f) return juce::String ("no canvas or clip");
               if (! trimMissed.isEmpty()) return "these drags did not trim the clip: " + trimMissed.joinIntoString (", ");
               return trimWorst >= 0.6f ? juce::String() : juce::String ("the clip faded to ") + juce::String (juce::roundToInt (100.0f * trimWorst)) + "% of itself during a trim";
           }, 6000);

        S ("Save on the way out", [this] { invoke (Cmd::save); }, [this] { return expectFile (current()); });
    }

    float trimWorst = 2.0f;
    juce::StringArray trimReport, trimMissed;

    /** The share of a clip's area on the canvas that differs from the empty lane beside it (0 when it is not drawn). */
    float drawnShare (juce::Component& canvas, te::Clip& c)
    {
        const auto bounds = canvas.getLocalBounds();
        const auto r = canvas.getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (c)).getIntersection (bounds).reduced (3);
        if (r.getWidth() < 4 || r.getHeight() < 4) return 0.0f;
        auto ref = juce::Rectangle<int> (r.getRight() + 16, r.getY(), 24, r.getHeight()).getIntersection (bounds);
        if (ref.getWidth() < 8) ref = juce::Rectangle<int> (r.getX() - 40, r.getY(), 24, r.getHeight()).getIntersection (bounds);
        if (ref.getWidth() < 8) return 0.0f;
        const auto area = r.getUnion (ref);
        const auto shot = canvas.createComponentSnapshot (area, true, 1.0f);
        const juce::Image::BitmapData px (shot, juce::Image::BitmapData::readOnly);
        const float sx = (float) shot.getWidth() / (float) area.getWidth(), sy = (float) shot.getHeight() / (float) area.getHeight();
        auto at = [&] (int x, int y) { return px.getPixelColour (juce::jlimit (0, shot.getWidth() - 1, (int) ((float) (x - area.getX()) * sx)),
                                                                juce::jlimit (0, shot.getHeight() - 1, (int) ((float) (y - area.getY()) * sy))); };
        double rr = 0, gg = 0, bb = 0; int n = 0;
        for (int y = ref.getY(); y < ref.getBottom(); y += 2)
            for (int x = ref.getX(); x < ref.getRight(); x += 2) { auto col = at (x, y); rr += col.getRed(); gg += col.getGreen(); bb += col.getBlue(); ++n; }
        if (n == 0) return 0.0f;
        rr /= n; gg /= n; bb /= n;
        int differ = 0, total = 0;
        for (int y = r.getY(); y < r.getBottom(); y += 2)
            for (int x = r.getX(); x < r.getRight(); x += 2)
            {
                auto col = at (x, y);
                if (std::abs (col.getRed() - rr) + std::abs (col.getGreen() - gg) + std::abs (col.getBlue() - bb) > 18.0) ++differ;
                ++total;
            }
        return total > 0 ? (float) differ / (float) total : 0.0f;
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
    juce::String stripMissing;                                // why a strip's + couldn't be clicked: said in the report, not only the log
    bool outputsWasFolded = false;

    /** The mixer as it comes, whatever an earlier robot run left in the settings (on the build Mac the robots share
        one set, and the chaos run's random clicks can dock the mixer, fold a band or turn the Classic Console on):
        floating, the desk, nothing folded, no band held open. With room, the desk's bands are laid out as in the
        1400 x 1040 window the desk steps were written for, the column scrolling in the window: the build Mac's
        screen is shorter, and a window cannot be taller than its screen (Build 70). */
    void mixerAsItComes (bool room)
    {
        mc.props().setValue ("tkMixerDocked", false);
        for (auto* key : { "tkDeskFoldTracks", "tkDeskFoldBuses", "tkDeskFoldOutputs", "tkDeskWide", "tkDeskFoldInserts", "tkDeskFoldSends" })
            mc.props().setValue (key, false);
        if (mc.view != nullptr && mc.view->consoleView) invoke (Cmd::classicConsole);
        if (mc.view != nullptr && ! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
        if (mc.mixer != nullptr)
        {
            for (int o = 0; o <= 5; ++o) mc.mixer->setDeskOption (o, false);
            mc.mixer->deskBandsAsTheyCome();
            mc.mixer->setDeskRoomForRobot (room ? 1040 : 0);
        }
    }

    juce::String consolidateProbe;
    bool consolidatePlaying = false;

    /** A track's audio rendered as Consolidate renders it (its clips, before its plug-ins and fader), into a file of its
        own, and the track's state: for the report, to show what silences a render (Build 70). */
    juce::String probeRender (te::AudioTrack& t, const juce::String& label)
    {
        juce::String w;
        w << label << " (" << t.getClips().size() << " clips";
        for (auto* c : t.getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c))
                w << "; " << juce::String (a->getGainDB(), 1) << " dB" << (a->disabled ? ", disabled" : "") << (a->isLooping() ? ", looping" : "")
                  << (a->getAutoTempo() ? ", auto-tempo" : "") << (std::abs (a->getSpeedRatio() - 1.0) > 1e-9 ? ", speed " + juce::String (a->getSpeedRatio(), 3) : juce::String())
                  << (a->getIsReversed() ? ", reversed" : "") << (a->isMuted() ? ", muted" : "") << (a->getPlaybackFile().getFile().existsAsFile() ? "" : ", its file missing");
        w << "; track muted " << (t.isMuted (true) ? "yes" : "no") << ", solo in the session " << (edit()->areAnyTracksSolo() ? "yes" : "no")
          << ", plays " << (t.shouldBePlayed() ? "yes" : "no") << ", processing " << (t.isProcessing (true) ? "yes" : "no") << "): ";
        juce::Array<te::Clip*> clips;
        for (auto* c : t.getClips()) clips.add (c);
        auto peakOf = [this, &t, &clips] (bool plugins, bool onlyThese)
        {
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("robot-consolidate-probe", ".wav");
            te::Renderer::Parameters p (*edit());
            p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &t });
            if (onlyThese) for (auto* c : clips) p.allowedClips.add (c);
            p.destFile = f;
            p.audioFormat = mc.engine.getAudioFileFormatManager().getWavFormat();
            p.bitDepth = 32;
            p.ditheringEnabled = false;
            p.sampleRateForAudio = 48000.0;
            p.blockSizeForAudio = 512;
            p.time = { te::TimePosition(), te::TimePosition::fromSeconds (4.2) };
            p.usePlugins = plugins;
            p.useMasterPlugins = false;
            p.canRenderInMono = false;
            p.mustRenderInMono = false;
            const auto out = te::Renderer::renderToFile ("Robot probe", p);
            float peak = -1.0f;
            if (std::unique_ptr<juce::AudioFormatReader> r (mc.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (out)); r != nullptr)
            {
                juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                peak = b.getMagnitude (0, b.getNumSamples());
            }
            out.deleteFile();
            return peak < 0.0f ? juce::String ("no file") : juce::String (juce::Decibels::gainToDecibels (peak, -200.0f), 1) + " dBFS";
        };
        w << "as Consolidate renders " << peakOf (false, true) << ", with plug-ins " << peakOf (true, true) << ", every clip " << peakOf (false, false);
        return w;
    }

    /** Where the mixer is and how big, for a report line: the screen, the window, the desk. */
    juce::String mixerWhere()
    {
        juce::String w;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            w << "the screen " << juce::roundToInt (d->logicalBounds.getWidth()) << " x " << juce::roundToInt (d->logicalBounds.getHeight())
              << " (" << juce::roundToInt (d->userBounds.getHeight()) << " usable); ";
        if (mc.mixerWindow != nullptr) w << "the mixer floating, " << mc.mixerWindow->getWidth() << " x " << mc.mixerWindow->getHeight();
        else w << (mc.mixer != nullptr && mc.mixer->isShowing() ? "the mixer docked" : "no mixer showing");
        if (mc.mixer != nullptr) w << ", the " << (mc.mixer->deskComponent() != nullptr ? "desk " + juce::String (mc.mixer->deskComponent()->getHeight()) + " tall" : juce::String ("Classic Console"));
        return w;
    }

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
        stripMissing = {};
        auto* b = findButton (&mc, master ? "mixer.addInsert.master" : "mixer.addInsert");
        if (b == nullptr) { stripMissing = juce::String ("no + showing on the ") + (master ? "master" : "track 1") + " strip"; log ("  " + stripMissing); return; }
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
        // the menu bar: a key that isn't held with Command must not become macOS's key equivalent (it would be taken
        // from a text box in a Save dialog: a plain arrow would run Nudge instead of moving the caret)
        S ("Menu bar: the keys a text box needs (arrows, Home, End, Return, Esc) are not given to macOS; every other shortcut is", [] {},
           [this]
           {
               int given = 0, withheld = 0;
               juce::StringArray wrong;
               const auto names = mc.getMenuBarNames();
               for (int i = 0; i < names.size(); ++i)
               {
                   auto menu = mc.getMenuForIndex (i, names[i]);
                   for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                   {
                       auto& item = it.getItem();
                       if (item.itemID == 0 || item.subMenu != nullptr) continue;
                       const auto keys = mc.commandManager.getKeyMappings()->getKeyPressesAssignedToCommand (item.itemID);
                       if (keys.isEmpty()) continue;
                       const bool safe = tonkori::keys::menuBarMayTake (keys[0]);
                       // an item with the command manager behind it becomes a key equivalent of the menu bar on macOS
                       if (item.commandManager != nullptr) { if (safe) ++given; else wrong.add (item.text + " (" + keys[0].getTextDescription() + ") would be the menu bar's key"); }
                       else if (safe) wrong.add (item.text + " (" + keys[0].getTextDescription() + ") lost its place as the menu bar's key");
                       else if (item.action) ++withheld;
                       else wrong.add (item.text + " lost its action");
                   }
               }
               log ("    " + juce::String (given) + " shortcuts are the menu bar's own, " + juce::String (withheld) + " are withheld from it");
               return wrong.isEmpty() && given > 40 && withheld >= 5 ? juce::String()
                    : juce::String (given) + " given, " + juce::String (withheld) + " withheld; " + wrong.joinIntoString ("; ");
           }, 100);
        // Trademarks (group 143 checks the names; this, the menus as the app builds them): no menu item carries the
        // trademark sign, and About Tonkori DAW opens with the notice, then closes
        S ("No menu item carries the trademark sign", [] {},
           [this]
           {
               juce::StringArray carrying;
               const auto names = mc.getMenuBarNames();
               for (int i = 0; i < names.size(); ++i)
               {
                   auto menu = mc.getMenuForIndex (i, names[i]);
                   for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                       if (it.getItem().text.contains (tonkori::brand::tm()) || it.getItem().text.contains (juce::String::fromUTF8 ("\xc2\xae")))
                           carrying.add (names[i] + " > " + it.getItem().text);
               }
               return carrying.isEmpty() ? juce::String() : carrying.joinIntoString ("; ");
           }, 50);
        // The owner, 14 Dec: the notes said "View" before "Classic Console", but it is in the Window menu. Every command
        // carries the menu it is filed under (the Keys window and the Shortcut Booklet group by it), and that was
        // "View" for items the menu bar has always put in Window: the notes were written from it.
        S ("Menu bar: every command is filed under the menu it is in (the Keys window and the Shortcut Booklet go by it)", [] {},
           [this]
           {
               std::map<int, juce::StringArray> menusOf;
               const auto names = mc.getMenuBarNames();
               for (int i = 0; i < names.size(); ++i)
               {
                   auto menu = mc.getMenuForIndex (i, names[i]);
                   for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                       if (it.getItem().commandManager != nullptr && it.getItem().itemID != 0)
                           menusOf[it.getItem().itemID].addIfNotAlreadyThere (names[i]);
               }
               // the four of the app menu (Tonkori DAW) on a Mac, which elsewhere sit in File and Help
               const auto inAppMenu = [] (int id) { return id == Cmd::aboutTonkori || id == Cmd::settings || id == Cmd::latencySettings || id == Cmd::shortcutSettings; };
               juce::StringArray wrong;
               for (auto& [id, menus] : menusOf)
                   if (auto* info = mc.commandManager.getCommandForID (id); info != nullptr && ! menus.contains (info->categoryName)
                                                                           && ! (inAppMenu (id) && info->categoryName == "Tonkori"))
                       wrong.add (info->shortName + ": filed under " + info->categoryName + ", in " + menus.joinIntoString (" and "));
               log ("    " + juce::String ((int) menusOf.size()) + " commands on the menu bar");
               return wrong.isEmpty() && menusOf.size() > 100 ? juce::String()
                                                               : juce::String (wrong.size()) + " misfiled: " + wrong.joinIntoString ("; ");
           }, 100);
        S ("The README and the release notes name the menu each item is in (\"Window > Classic Console\", not View)", [] {},
           [this]
           {
           #ifdef TONKORI_SOURCE_DIR
               // every item and submenu of the menu bar, by its text (without "..."), with the menus it is in
               std::map<juce::String, juce::StringArray> menusOf;
               const auto names = mc.getMenuBarNames();
               for (int i = 0; i < names.size(); ++i)
               {
                   auto menu = mc.getMenuForIndex (i, names[i]);
                   for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                   {
                       auto text = it.getItem().text.trim();
                       if (text.endsWith ("...")) text = text.dropLastCharacters (3).trimEnd();
                       if (text.length() >= 4) menusOf[text].addIfNotAlreadyThere (names[i]);
                   }
               }
               const juce::File root (TONKORI_SOURCE_DIR);
               juce::Array<juce::File> docs { root.getChildFile ("README.md") };
               docs.addArray (root.getChildFile ("docs").findChildFiles (juce::File::findFiles, false, "RELEASE-NOTES*.md"));
               const auto arrow = juce::String::fromUTF8 ("\xe2\x86\x92");
               juce::StringArray wrong;
               int checked = 0;
               for (auto& f : docs)
               {
                   const auto text = f.loadFileAsString().replace ("**", "").replace (arrow, ">");
                   for (auto& menuName : names)
                   {
                       for (int at = text.indexOf (menuName + " >"); at >= 0; at = text.indexOf (at + 1, menuName + " >"))
                       {
                           if (at > 0 && juce::CharacterFunctions::isLetterOrDigit (text[at - 1])) continue;
                           const auto after = text.substring (at + menuName.length() + 2).trimStart();
                           juce::String item;                                // the longest item text it starts with
                           for (auto& [name, menus] : menusOf)
                               if (after.startsWith (name) && name.length() > item.length()
                                   && ! juce::CharacterFunctions::isLetterOrDigit (after[name.length()]))
                                   item = name;
                           if (item.isEmpty()) continue;
                           ++checked;
                           const auto& in = menusOf[item];
                           if (! in.contains (menuName))
                               wrong.addIfNotAlreadyThere (f.getFileName() + ": \"" + menuName + " > " + item + "\" is in " + in.joinIntoString (" and "));
                       }
                       // and "Capture a Space (View menu, ...)": the item named just before the bracket
                       for (int at = text.indexOf ("(" + menuName + " menu"); at >= 0; at = text.indexOf (at + 1, "(" + menuName + " menu"))
                       {
                           const auto before = text.substring (juce::jmax (0, at - 60), at).trimEnd();
                           juce::String item;
                           for (auto& [name, menus] : menusOf)
                               if (before.endsWith (name) && name.length() > item.length()
                                   && ! juce::CharacterFunctions::isLetterOrDigit (before[before.length() - name.length() - 1]))
                                   item = name;
                           if (item.isEmpty()) continue;
                           ++checked;
                           const auto& in = menusOf[item];
                           if (! in.contains (menuName))
                               wrong.addIfNotAlreadyThere (f.getFileName() + ": \"" + item + " (" + menuName + " menu\" is in " + in.joinIntoString (" and "));
                       }
                   }
               }
               log ("    " + juce::String (checked) + " menu paths checked in " + juce::String (docs.size()) + " files");
               return wrong.isEmpty() && checked > 50 ? juce::String() : juce::String (wrong.size()) + " wrong: " + wrong.joinIntoString ("; ");
           #else
               return juce::String ("no source folder");
           #endif
           }, 100);
        // The owner, 23 Dec: the user's manual in the Help menu. The robot opens no browser: it sees the item, first in the
        // menu, and the file it opens, in the app
        S ("Help > User's Manual: first in the Help menu, and its file is in the app", [this] { invoke (Cmd::usersManual); },
           [this]
           {
               auto menu = mc.getMenuForIndex (mc.getMenuBarNames().indexOf ("Help"), "Help");
               juce::PopupMenu::MenuItemIterator it (menu, false);
               if (! it.next() || it.getItem().itemID != Cmd::usersManual || ! it.getItem().isEnabled) return juce::String ("it is not the first item of Help");
               const auto f = tonkori::help::manualFile();
               log ("    " + f.getFullPathName() + ", " + juce::String (f.getSize() / 1024) + " KB");
               return f.getSize() > 5 * 1024 * 1024 ? juce::String() : juce::String ("the manual is not in the app");
           }, 100);
        // The owner, 1 Jan: the plug-ins' booklet in the Help menu. Second in it, and the app carries the whole file
        S ("Help > Plug-ins Booklet: after the manual in the Help menu, and its file is in the app", [this] { invoke (Cmd::plugInsBooklet); },
           [this]
           {
               auto menu = mc.getMenuForIndex (mc.getMenuBarNames().indexOf ("Help"), "Help");
               juce::PopupMenu::MenuItemIterator it (menu, false);
               if (! it.next() || ! it.next() || it.getItem().itemID != Cmd::plugInsBooklet || ! it.getItem().isEnabled) return juce::String ("it is not the second item of Help");
               const auto f = tonkori::help::bookletFile();
               log ("    " + f.getFullPathName() + ", " + juce::String (f.getSize() / 1024) + " KB");
           #ifdef TONKORI_SOURCE_DIR
               const auto made = juce::File (TONKORI_SOURCE_DIR).getChildFile ("docs/booklet").getChildFile (tonkori::help::bookletFileName);
               if (made.existsAsFile() && made.getSize() != f.getSize()) return juce::String ("the one in the app is not the one in docs/booklet");
           #endif
               return f.getSize() > 5 * 1024 * 1024 ? juce::String() : juce::String ("the booklet is not in the app");
           }, 100);
        S ("About Tonkori DAW", [this] { invoke (Cmd::aboutTonkori); },
           [this]
           {
               for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
                   if (auto* w = dynamic_cast<tonkori::ui::about::Window*> (juce::TopLevelWindow::getTopLevelWindow (i)))
                   {
                       if (! w->isVisible()) return juce::String ("the window is hidden");
                       auto* p = w->panel();
                       if (p == nullptr || p->noticeText().getText() != tonkori::brand::trademarkLine()) return juce::String ("the notice is missing");
                       return closeWindowNamed ("About Tonkori DAW");
                   }
               return juce::String ("no About window");
           }, 400);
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
               for (auto* key : { "tkDeskFoldTracks", "tkDeskFoldBuses", "tkDeskFoldOutputs", "tkDeskWide", "tkDeskFoldInserts", "tkDeskFoldSends" })
                   mc.props().setValue (key, false);                      // and the mixer's layout as it comes (Build 67)
               if (mc.view && ! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
               if (mc.mixer != nullptr) for (int o = 0; o <= 5; ++o) mc.mixer->setDeskOption (o, false);
           },
           [this] { return mc.mixer != nullptr && mc.mixer->isShowing() ? juce::String() : juce::String ("the mixer isn't showing"); }, 600);

        // The floating desk takes the screen's height less 80 points. On a short screen (the build Mac's) it folds the
        // Outputs band for room, and a folded band's strips are meters with no + (Build 67). A person opens the band with
        // its Fold button first; so does the robot. Before this step every master-strip insert below failed on the build
        // Mac with "the menu item didn't run" (Build 70).
        S ("Mixer master strip: its + shows (the Outputs band, folded for room, opened with its Fold button)", [this]
           {
               outputsWasFolded = findButton (&mc, "mixer.addInsert.master") == nullptr;
               if (outputsWasFolded && mc.mixer != nullptr)
                   if (auto* b = findButtonIn (mc.mixer->deskComponent(), "mixer.band.outputs")) b->triggerClick();
           },
           [this]
           {
               report.add ("NOTE  Mixer master strip: " + mixerWhere() + "; the Outputs band " + (outputsWasFolded ? "was folded for room" : "was open"));
               if (findButton (&mc, "mixer.addInsert.master") != nullptr)
               {
                   log (outputsWasFolded ? "  the Outputs band was folded for room; its Fold button opened it" : "  the Outputs band was open");
                   return juce::String();
               }
               return juce::String (outputsWasFolded ? "the Outputs band's Fold button didn't open it: still no + on the master strip"
                                                     : "no + on the master strip");
           }, 600);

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
                       if (! menuItemRan) return stripMissing.isNotEmpty() ? stripMissing : juce::String ("the menu item didn't run");
                       const auto limits = mc.engine.getEngineBehaviour().getEditLimits();
                       const int full = master ? limits.maxNumMasterPlugins : limits.maxPluginsOnTrack;
                       const int expected = pluginsBefore >= full ? pluginsBefore : pluginsBefore + 1;    // a full chain says so and adds nothing
                       if (pluginsOn (master) != expected) return "plug-ins " + juce::String (pluginsBefore) + " -> " + juce::String (pluginsOn (master));
                       return isPlaying() ? juce::String() : juce::String ("playback stopped");
                   }, 500);

        S ("Close the plug-in editors", [this] { closePluginEditors(); }, [] { return juce::String(); }, 300);
        // the strips are full now (every built-in on each): take them off, so what follows has room for its own
        S ("Strips emptied of the menu's plug-ins", [this]
           {
               auto clear = [] (te::PluginList& list) { for (auto* p : list.getPlugins()) if (tonkori::power::isUserPlugin (p)) p->deleteFromParent(); };
               if (auto* e = edit()) clear (e->getMasterPluginList());
               if (! tracks().isEmpty()) clear (tracks().getFirst()->pluginList);
           },
           [this]
           {
               int left = 0;
               if (auto* e = edit()) for (auto* p : e->getMasterPluginList().getPlugins()) left += tonkori::power::isUserPlugin (p) ? 1 : 0;
               if (! tracks().isEmpty()) for (auto* p : tracks().getFirst()->pluginList.getPlugins()) left += tonkori::power::isUserPlugin (p) ? 1 : 0;
               return left == 0 ? juce::String() : juce::String (left) + " left";
           }, 500);
        #include "RobotDesk.inc"
        buildWindowSteps();
        buildLocateSteps();
        buildTotalMixSteps();
        buildSpaceSteps();
        buildAppearanceSteps();
        buildBuild36Steps();
        buildPowerSteps();
        buildFreezeRoutingSteps();                      // Build 64, 64.1 (RobotFreeze.inc)
        buildAssistantSteps();
        buildSilenceSteps();
        buildCommandSteps();
        buildTemplateSteps();
        buildDropScript();
    }

    //==============================================================================
    // Files dropped into a new session: a track each, named for the instrument in the file's name; the rest asked for
    juce::Array<juce::File> dropFiles;
    juce::String dropUndoWas, dropUndoNow;

    void buildDropScript()
    {
        S ("New Session (empty)", [this] { mc.props().setValue ("tkNewSessionFrom", "Empty session"); answer (sessions().getChildFile ("Robot Drop")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Robot Drop") ? juce::String() : juce::String ("no session"); }, 2000);
        buildDropSteps();
        buildSplitInspectorSteps();
        buildAutomationPhoto();                         // the automation lanes: drawn, then worked by hand
    }

    /** Automation as it stands: volume and a processor's parameter, shaped, photographed. */
    void buildAutomationPhoto()
    {
        S ("Automation: a track with volume and a filter moving", [this]
           {
               auto* t = splitPieces().isEmpty() ? nullptr : dynamic_cast<te::AudioTrack*> (splitPieces()[0]->getTrack());
               if (t == nullptr) return;
               auto* um = &edit()->getUndoManager();
               if (auto* vol = tonkori::automation::volumeOf (*t))
               {
                   tonkori::automation::show (*t, *vol, true);
                   const float pts[][2] { { 0.0f, 0.0f }, { 1.0f, -6.0f }, { 2.5f, -2.0f }, { 4.0f, -18.0f }, { 5.5f, 0.0f } };
                   for (auto& q : pts) tonkori::automation::addPoint (*vol, te::TimePosition::fromSeconds (q[0]), te::decibelsToVolumeFaderPosition (q[1]), um);
               }
               auto proc = tonkori::fx::create ("fx.echo");
               juce::PluginDescription d; proc->fillInPluginDescription (d);
               if (auto pl = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
               {
                   t->pluginList.insertPlugin (pl, 0, nullptr);
                   for (auto* prm : pl->getAutomatableParameters())
                       if (prm->getParameterName() == "Mix")
                       {
                           tonkori::automation::show (*t, *prm, true);
                           tonkori::automation::drawShape (*prm, { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (5.0) },
                                                           tonkori::automation::Shape::sine, 0.15f, 0.85f, 2, um);
                       }
               }
               mc.view->viewStart = 0.0; mc.view->pixelsPerSecond = 140.0;
               mc.view->changed();
           },
           [] { return juce::String(); }, 800);
        S ("Automation: photographed", [this] { screenshot ("automation-now"); }, [] { return juce::String(); }, 300);

        // the hands on the lanes: a point held (its figures beside it), a segment moved whole, a click on a line, the pencil in steps
        S ("Automation: a point taken and raised shows its value and time while held", [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr || vol->getCurve().getNumPoints() < 5) return;
               autoStart = vol->getCurve().getPointValue (3);
               autoPress (*vol, 4.0, autoStart, {}, 0, -24);
           },
           [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return juce::String ("no volume lane");
               const auto& c = vol->getCurve();
               return c.getPointValue (3) > autoStart && std::abs (c.getPointTime (3).inSeconds() - 4.0) < 0.02 ? juce::String()
                    : "point 3 at " + juce::String (c.getPointTime (3).inSeconds(), 3) + " s, " + juce::String (c.getPointValue (3), 3);
           }, 400);
        S ("Automation: photographed while held", [this] { screenshot ("automation-held"); autoRelease(); }, [] { return juce::String(); }, 300);
        // fine moves, the same rule as every knob: Option a tenth of the speed in 0.1 dB, Option-Command a hundredth in 0.01 dB
        for (int finer = 0; finer < 2; ++finer)
            S (finer == 0 ? "Automation: Option-drag moves a point a tenth as far, in steps of 0.1 dB"
                          : "Automation: Option-Command-drag moves it a hundredth as far, in steps of 0.01 dB", [this, finer]
               {
                   auto* vol = autoVol();
                   if (vol == nullptr || vol->getCurve().getNumPoints() < 5) return;
                   autoStart = tonkori::automation::toNorm (*vol, vol->getCurve().getPointValue (3));
                   const auto mods = finer == 0 ? juce::ModifierKeys (juce::ModifierKeys::altModifier)
                                                : juce::ModifierKeys (juce::ModifierKeys::altModifier | juce::ModifierKeys::commandModifier);
                   autoPress (*vol, vol->getCurve().getPointTime (3).inSeconds(), vol->getCurve().getPointValue (3), mods, 0, 30);
                   autoRelease();
               },
               [this, finer]
               {
                   auto* vol = autoVol();
                   if (vol == nullptr) return juce::String ("no volume lane");
                   const float v = vol->getCurve().getPointValue (3);
                   const float moved = autoStart - tonkori::automation::toNorm (*vol, v);
                   const float want = (finer == 0 ? 0.1f : 0.01f) * 30.0f / 72.0f;
                   const double db = te::volumeFaderPositionToDB (v), step = finer == 0 ? 0.1 : 0.01;
                   const bool onStep = std::abs (db / step - std::round (db / step)) < 0.02;
                   return std::abs (moved - want) < want * 0.25f + 0.002f && onStep ? juce::String()
                        : "moved " + juce::String (moved, 4) + " of the lane (want " + juce::String (want, 4) + "), now " + juce::String (db, 3) + " dB";
               }, 300);
        S ("Automation: a segment taken in the middle moves down whole, its ends in step, not in time", [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return;
               auto& c = vol->getCurve();
               autoNorms = { tonkori::automation::toNorm (*vol, c.getPointValue (1)), tonkori::automation::toNorm (*vol, c.getPointValue (2)) };
               autoCount = c.getNumPoints();
               autoPress (*vol, 1.75, tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (1.75)), {}, 0, 20);
               autoRelease();
           },
           [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return juce::String ("no volume lane");
               auto& c = vol->getCurve();
               const float d1 = tonkori::automation::toNorm (*vol, c.getPointValue (1)) - autoNorms.first, d2 = tonkori::automation::toNorm (*vol, c.getPointValue (2)) - autoNorms.second;
               return c.getNumPoints() == autoCount && d1 < -0.05f && std::abs (d1 - d2) < 0.002f && std::abs (c.getPointTime (1).inSeconds() - 1.0) < 1e-6
                        ? juce::String() : juce::String (c.getNumPoints()) + " points, ends moved " + juce::String (d1, 3) + " and " + juce::String (d2, 3);
           }, 300);
        S ("Automation: one undo puts the segment back", [this] { invoke (Cmd::undo); },
           [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return juce::String ("no volume lane");
               auto& c = vol->getCurve();
               return std::abs (tonkori::automation::toNorm (*vol, c.getPointValue (1)) - autoNorms.first) < 1e-4f ? juce::String() : juce::String ("still moved");
           }, 300);
        S ("Automation: a click on a line without moving places a point on it", [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return;
               autoCount = vol->getCurve().getNumPoints();
               autoStart = tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (4.75));
               autoPress (*vol, 4.75, autoStart, {}, 0, 0);
               autoRelease();
           },
           [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return juce::String ("no volume lane");
               const float now = tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (4.75));
               return vol->getCurve().getNumPoints() == autoCount + 1 && std::abs (now - autoStart) < 0.01f ? juce::String()
                    : juce::String (vol->getCurve().getNumPoints() - autoCount) + " points added, value " + juce::String (autoStart, 3) + " -> " + juce::String (now, 3);
           }, 300);
        S ("Automation: Cmd-drag on the grid draws steps, one value to each sixteenth", [this]
           {
               auto* mix = autoMix();
               if (mix == nullptr) return;
               mc.view->mode = tui::EditMode::grid;
               autoPress (*mix, 5.30, tonkori::automation::fromNorm (*mix, 0.9f), juce::ModifierKeys::commandModifier, 0, 0, false);
               // quick strokes: one event lands in each of two cells further on; the cells in between take the value before them
               autoDragTo (*mix, 5.55, tonkori::automation::fromNorm (*mix, 0.5f), juce::ModifierKeys::commandModifier, 1);
               autoDragTo (*mix, 5.80, tonkori::automation::fromNorm (*mix, 0.2f), juce::ModifierKeys::commandModifier, 1);
               autoRelease();
               mc.view->mode = tui::EditMode::slip;
           },
           [this]
           {
               auto* mix = autoMix();
               if (mix == nullptr) return juce::String ("no mix lane");
               auto n = [&] (double t) { return tonkori::automation::toNorm (*mix, tonkori::automation::valueAt (*mix, te::TimePosition::fromSeconds (t))); };
               // cells of 0.125 s at 120 bpm: 5.25-5.5 high (the skipped cell carries it), 5.5-5.75 middle, 5.75-5.875 low, each flat
               const bool flat = std::abs (n (5.26) - n (5.37)) < 0.01f && std::abs (n (5.51) - n (5.62)) < 0.01f && std::abs (n (5.76) - n (5.87)) < 0.01f;
               const bool order = std::abs (n (5.3) - 0.9f) < 0.03f && std::abs (n (5.44) - 0.9f) < 0.03f && std::abs (n (5.56) - 0.5f) < 0.03f
                                  && std::abs (n (5.69) - 0.5f) < 0.03f && std::abs (n (5.8) - 0.2f) < 0.03f;
               return flat && order ? juce::String() : "steps " + juce::String (n (5.3), 2) + " / " + juce::String (n (5.44), 2) + " / " + juce::String (n (5.56), 2)
                                                        + " / " + juce::String (n (5.69), 2) + " / " + juce::String (n (5.8), 2)
                                                        + (flat ? juce::String() : juce::String (" (not flat)"));
           }, 300);
        S ("Automation: photographed after the edits", [this] { screenshot ("automation-edited"); }, [] { return juce::String(); }, 300);
        S ("Automation: the track's A button folds its lanes away", [this] { if (auto* b = autoButton()) b->triggerClick(); },
           [this] { const int n = allById ("automation.lane.param").size(); return n == 0 ? juce::String() : juce::String (n) + " lane headers still showing"; }, 400);
        S ("Automation: and brings them back, the same two", [this] { if (auto* b = autoButton()) b->triggerClick(); },
           [this] { const int n = allById ("automation.lane.param").size(); return n == 2 ? juce::String() : juce::String (n) + " lane headers"; }, 400);
        // a clip moved takes its automation along (Edit > Automation Moves with Clips, on)
        S ("Automation: the second piece dragged 1 s later takes its volume automation along", [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               auto* canvas = autoCanvas();
               if (p.size() < 2 || vol == nullptr || canvas == nullptr) return;
               mc.view->mode = tui::EditMode::slip;
               mc.selectionManager.deselectAll();
               tonkori::automation::followsClips() = true;                // Edit > Automation Moves with Clips, as it starts
               carriedBefore = tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (4.5));
               carriedStart = p[1]->getPosition().getStart().inSeconds();
               const auto r = mc.arrange->getScreenBoundsOfClip (*p[1]);
               const auto at = canvas->getLocalPoint (nullptr, juce::Point<int> (r.getCentreX(), r.getBottom() - 8)).toFloat();
               autoDown = at;
               const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
               canvas->mouseDown (autoEvent (*canvas, at, mods));
               const float dx = (float) mc.view->pixelsPerSecond * 1.0f;
               for (int k = 1; k <= 8; ++k) canvas->mouseDrag (autoEvent (*canvas, at + juce::Point<float> (dx * k / 8.0f, 0.0f), mods));
               autoLast = at + juce::Point<float> (dx, 0.0f);
               autoRelease();
           },
           [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               if (p.size() < 2 || vol == nullptr) return juce::String ("no pieces");
               const double moved = p[1]->getPosition().getStart().inSeconds() - carriedStart;
               const float now = tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (4.5 + moved));
               return std::abs (moved - 1.0) < 0.05 && std::abs (now - carriedBefore) < 0.01f ? juce::String()
                    : "moved " + juce::String (moved, 3) + " s; volume at its 4.5 s was " + juce::String (carriedBefore, 3) + ", now " + juce::String (now, 3);
           }, 500);
        S ("Automation: one Undo puts the piece and its automation back", [this] { invoke (Cmd::undo); },
           [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               if (p.size() < 2 || vol == nullptr) return juce::String ("no pieces");
               const float now = tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (4.5));
               return std::abs (p[1]->getPosition().getStart().inSeconds() - carriedStart) < 1e-6 && std::abs (now - carriedBefore) < 1e-4f ? juce::String()
                    : "piece at " + juce::String (p[1]->getPosition().getStart().inSeconds(), 3) + ", volume " + juce::String (now, 3);
           }, 400);

        // the envelope over the clips: with the lanes folded away (A), the track's first lane is drawn on its clips and worked there
        S ("Automation on the clips: lanes folded, the volume line lies over the track's clips", [this]
           {
               tonkori::automation::onClips() = true;                     // Transport > Envelopes on Clips, as it starts
               mc.selectionManager.deselectAll();
               if (auto* b = autoButton()) b->triggerClick();
           },
           [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               if (p.isEmpty() || vol == nullptr) return juce::String ("no pieces");
               if (allById ("automation.lane.param").size() != 0) return juce::String ("the lanes are still unfolded");
               const auto s = mc.arrange->getScreenPointOfAutomation (*vol, te::TimePosition::fromSeconds (1.0),
                                                                      tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (1.0)));
               if (! s) return juce::String ("the line is not on screen");
               return mc.arrange->getScreenBoundsOfClip (*p[0]).contains (*s) ? juce::String() : juce::String ("the line is not on the clip");
           }, 500);
        S ("Automation on the clips: photographed", [this] { screenshot ("automation-on-clips"); }, [] { return juce::String(); }, 300);
        S ("Automation on the clips: a point taken there and raised lifts the fader, and the clip stays where it is", [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               if (p.isEmpty() || vol == nullptr) return;
               overlayIndex = -1;
               auto& c = vol->getCurve();
               for (int i = 0; i < c.getNumPoints(); ++i)
                   if (c.getPointTime (i).inSeconds() > 0.4 && c.getPointTime (i).inSeconds() < 2.6) { overlayIndex = i; break; }
               if (overlayIndex < 0) return;
               overlayBefore = c.getPointValue (overlayIndex);
               carriedStart = p[0]->getPosition().getStart().inSeconds();
               autoCount = c.getNumPoints();
               autoPress (*vol, c.getPointTime (overlayIndex).inSeconds(), overlayBefore, {}, 0, -14);
               autoRelease();
           },
           [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               if (p.isEmpty() || vol == nullptr || overlayIndex < 0) return juce::String ("no point to take");
               auto& c = vol->getCurve();
               const float now = c.getPointValue (overlayIndex);
               if (c.getNumPoints() != autoCount) return juce::String (c.getNumPoints()) + " points, were " + juce::String (autoCount);
               if (std::abs (p[0]->getPosition().getStart().inSeconds() - carriedStart) > 1e-9) return juce::String ("the clip moved");
               return now > overlayBefore + 0.01f ? juce::String() : "the point was " + juce::String (overlayBefore, 3) + ", is " + juce::String (now, 3);
           }, 400);
        S ("Automation on the clips: one Undo puts the point back", [this] { invoke (Cmd::undo); },
           [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr || overlayIndex < 0 || overlayIndex >= vol->getCurve().getNumPoints()) return juce::String ("no point");
               const float now = vol->getCurve().getPointValue (overlayIndex);
               return std::abs (now - overlayBefore) < 1e-4f ? juce::String() : "the point is " + juce::String (now, 3) + ", was " + juce::String (overlayBefore, 3);
           }, 400);
        S ("Automation on the clips: a press on the clip away from the line takes the clip, not the envelope", [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               auto* canvas = autoCanvas();
               if (p.isEmpty() || vol == nullptr || canvas == nullptr) return;
               autoCount = vol->getCurve().getNumPoints();
               mc.selectionManager.deselectAll();
               const auto line = autoLocal (*canvas, *vol, 2.0, tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (2.0)));
               const auto r = canvas->getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (*p[0])).toFloat();
               // the lower half of the clip (the Smart Tool's move zone), and at least 14 px from the line
               float y = r.getBottom() - 10.0f;
               if (std::abs (y - line.y) < 14.0f) y = r.getBottom() - 26.0f;
               const auto at = juce::Point<float> (line.x, y);
               autoDown = at;
               canvas->mouseDown (autoEvent (*canvas, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier)));
               autoLast = at;
               autoRelease();
           },
           [this]
           {
               auto p = splitPieces();
               auto* vol = autoVol();
               if (p.isEmpty() || vol == nullptr) return juce::String ("no pieces");
               if (vol->getCurve().getNumPoints() != autoCount) return juce::String ("the envelope took the press: ") + juce::String (vol->getCurve().getNumPoints()) + " points, were " + juce::String (autoCount);
               return mc.selectionManager.isSelected (p[0]) ? juce::String() : juce::String ("the clip was not selected");
           }, 400);
        S ("Automation on the clips: Transport > Envelopes on Clips off takes the line off the clips", [this]
           {
               mc.selectionManager.deselectAll();
               invoke (Cmd::envelopesOnClips);
           },
           [this]
           {
               auto* vol = autoVol();
               if (vol == nullptr) return juce::String ("no volume");
               const bool off = ! tonkori::automation::onClips();
               const auto s = mc.arrange->getScreenPointOfAutomation (*vol, te::TimePosition::fromSeconds (1.0), 0.5f);
               return off && ! s ? juce::String() : juce::String (off ? "the line is still on the clips" : "the switch did not turn off");
           }, 400);
        S ("Automation on the clips: on again, and A unfolds the same two lanes", [this]
           {
               invoke (Cmd::envelopesOnClips);
               if (auto* b = autoButton()) b->triggerClick();
           },
           [this]
           {
               const int n = allById ("automation.lane.param").size();
               return tonkori::automation::onClips() && n == 2 ? juce::String() : juce::String (n) + " lane headers" + (tonkori::automation::onClips() ? "" : ", and the switch is off");
           }, 500);

        // a clip's own envelope (Clip > Clip envelope > Pan): drawn on the clip, a point added on its line and dragged down
        S ("Clip envelope: the first piece shows a pan envelope of its own, drawn on it", [this]
           {
               auto p = splitPieces();
               auto* t = autoTrack();
               if (p.isEmpty() || t == nullptr) return;
               tonkori::clipenv::show (*p[0], t->getVolumePlugin()->panParam.get());
               mc.view->changed();
           },
           [this]
           {
               auto p = splitPieces();
               if (p.isEmpty()) return juce::String ("no pieces");
               auto prm = tonkori::clipenv::shownParam (*p[0]);
               if (prm == nullptr) return juce::String ("nothing shown");
               const auto s = mc.arrange->getScreenPointOfClipEnvelope (*p[0], p[0]->getPosition().getStart() + te::TimeDuration::fromSeconds (0.5), prm->getCurrentBaseValue());
               return s && mc.arrange->getScreenBoundsOfClip (*p[0]).contains (*s) ? juce::String() : juce::String ("the line is not on the clip");
           }, 500);
        S ("Clip envelope: a press on its line adds a point there, and a drag takes it towards the left", [this]
           {
               auto p = splitPieces();
               auto* canvas = autoCanvas();
               auto prm = p.isEmpty() ? nullptr : tonkori::clipenv::shownParam (*p[0]);
               if (canvas == nullptr || prm == nullptr) return;
               const auto t = p[0]->getPosition().getStart() + te::TimeDuration::fromSeconds (0.6);
               const auto s = mc.arrange->getScreenPointOfClipEnvelope (*p[0], t, prm->getCurrentBaseValue());
               if (! s) return;
               autoDown = canvas->getLocalPoint (nullptr, *s).toFloat();
               const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);    // Shift: up and down only
               canvas->mouseDown (autoEvent (*canvas, autoDown, mods));
               const auto to = mc.arrange->getScreenPointOfClipEnvelope (*p[0], t, prm->getValueRange().getStart() + prm->getValueRange().getLength() * 0.75f);
               const auto local = to ? canvas->getLocalPoint (nullptr, *to).toFloat() : autoDown;
               for (int k = 1; k <= 6; ++k) canvas->mouseDrag (autoEvent (*canvas, autoDown + (local - autoDown) * (k / 6.0f), mods));
               autoLast = local;
               autoRelease();
           },
           [this]
           {
               auto p = splitPieces();
               if (p.isEmpty()) return juce::String ("no pieces");
               auto env = tonkori::clipenv::shown (*p[0]);
               auto prm = tonkori::clipenv::shownParam (*p[0]);
               if (env == nullptr || prm == nullptr) return juce::String ("no envelope was made");
               auto& c = tonkori::clipenv::curveOf (*env);
               const float pan = c.getNumPoints() == 1 ? c.getPointValue (0) : -9.0f;
               const double at = c.getNumPoints() == 1 ? tonkori::clipenv::timelineTime (*p[0], c.getPointPosition (0)).inSeconds() - p[0]->getPosition().getStart().inSeconds() : -1.0;
               return c.getNumPoints() == 1 && std::abs (pan - (prm->getValueRange().getStart() + prm->getValueRange().getLength() * 0.75f)) < 0.06f && std::abs (at - 0.6) < 0.05
                          ? juce::String() : juce::String (c.getNumPoints()) + " points; pan " + juce::String (pan, 2) + " at " + juce::String (at, 2) + " s into the clip";
           }, 500);
        S ("Clip envelope: photographed", [this] { screenshot ("clip-envelope"); }, [] { return juce::String(); }, 300);
        S ("Clip envelope: Undo takes the point away, and the envelope is hidden again", [this]
           {
               invoke (Cmd::undo);
               auto p = splitPieces();
               if (! p.isEmpty()) tonkori::clipenv::show (*p[0], nullptr);
               mc.view->changed();
           },
           [this]
           {
               auto p = splitPieces();
               if (p.isEmpty()) return juce::String ("no pieces");
               auto* t = autoTrack();
               auto env = t != nullptr ? tonkori::clipenv::envelopeFor (*p[0], *t->getVolumePlugin()->panParam, false) : nullptr;
               return (env == nullptr || tonkori::clipenv::curveOf (*env).getNumPoints() == 0) && tonkori::clipenv::shownParam (*p[0]) == nullptr ? juce::String() : juce::String ("a point or the envelope is still there");
           }, 500);
    }

    /** The smoothness pass (Branch 1), a robot of its own (--robot speed; one big session at a time, in an app that
        has done nothing else): the 128-track stress session made, played, measured in Window > Performance, then Help >
        Benchmark from a new empty session. */
    void buildSpeedScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Speed Robot")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Speed Robot") ? juce::String() : juce::String ("no session"); }, 1500);
        SP ("Help > New Stress Session (128 Tracks): it is made and opens, 128 channels in 8 groups, 10 minutes long", [this] { mc.newStressSession(); },
            [this]
            {
                if (! current().getFileName().startsWith ("Stress 128")) return "the session open is " + current().getFileName();
                const auto m = tonkori::stress::count (*edit());
                report.add ("        " + juce::String (m.audio) + " audio, " + juce::String (m.midi) + " MIDI, " + juce::String (m.buses) + " buses, " + juce::String (m.groups)
                            + " groups, " + juce::String (m.audioClips) + " audio clips, " + juce::String (m.inserts) + " inserts, " + juce::String (m.seconds, 1) + " s");
                return m.channels() == 128 && m.groups == 8 && std::abs (m.seconds - 600.0) < 0.5 ? juce::String() : juce::String ("not the stress session's shape");
            }, 3000, 90000);
        SP ("Stress session: it plays (10 s on the clock; how far the playhead gets is this machine's speed)", [this]
            {
                // the next steps ask whether playing alone is an edit: start from a clean session
                juce::ApplicationCommandInfo info (Cmd::save);
                mc.getCommandInfo (Cmd::save, info);
                if ((info.flags & juce::ApplicationCommandInfo::isDisabled) == 0)
                {
                    report.add ("        opening it left Save available (with the Classic Console on, main adds its modules on open; Build 63 fixes that): saved first");
                    invoke (Cmd::save);
                }
                treeSpy = std::make_unique<TreeSpy> (edit()->state);                 // what playing writes into the session, if anything
                edit()->getTransport().setPosition (te::TimePosition());
                edit()->getTransport().play (false);
                playStartedMs = juce::Time::getMillisecondCounterHiRes();
            },
            [this]
            {
                // It plays: the transport runs and the playhead moves on. How far it gets in 10 s is the machine's speed, not
                // a fault: the build Macs' virtual sound card waits for each block, so a machine that cannot keep up with
                // 128 tracks plays slower than the clock (run 49663947994: 4.8 s in the time allowed, audio at 114 % of
                // its deadline). The speed itself is judged by group 202, and measured by the next step.
                const double at = edit()->getTransport().getPosition().inSeconds();
                const double wall = (juce::Time::getMillisecondCounterHiRes() - playStartedMs) / 1000.0;
                if (! edit()->getTransport().isPlaying()) return juce::String ("not playing");
                if (at < 2.0) return "the playhead is at " + juce::String (at, 1) + " s";
                report.add ("        played " + juce::String (at, 1) + " s of the session in " + juce::String (wall, 1) + " s on the clock ("
                            + juce::String (juce::roundToInt (100.0 * at / juce::jmax (0.001, wall))) + " % of real time on this machine)");
                return juce::String();
            }, 10000, 20000);
        SP ("Window > Performance while the stress session plays: the audio blocks and the display's refreshes are measured", [this]
            {
                // opened, not toggled (the menus robot's every-command steps may have left it open), and measuring from now
                if (mc.performanceWindow == nullptr || ! mc.performanceWindow->isVisible()) invoke (Cmd::performanceWindow);
                if (auto* w = mc.performanceWindow.get())
                    if (auto* p = dynamic_cast<tonkori::ui::PerformancePanel*> (w->getContentComponent())) p->clear();
            },
            [this]
            {
                auto* w = mc.performanceWindow.get();
                auto* p = w != nullptr ? dynamic_cast<tonkori::ui::PerformancePanel*> (w->getContentComponent()) : nullptr;
                if (p == nullptr || ! w->isVisible()) return juce::String ("the window is not open");
                if (p->audio().columns().size() < 20) return "only " + juce::String ((int) p->audio().columns().size()) + " audio windows measured";
                if (p->frames().frames() < 20) return "only " + juce::String (p->frames().frames()) + " refreshes measured";
                report.add ("        audio: mean " + juce::String (p->audio().meanLoad() * 100.0, 1) + " %, worst " + juce::String (p->audio().worstLoad() * 100.0, 1)
                            + " % of the deadline; drawing: " + juce::String (p->frames().onTimeShare() * 100.0, 1) + " % of " + juce::String (p->frames().frames())
                            + " refreshes on time, worst stall " + juce::String (p->frames().worstStallMs(), 0) + " ms; memory "
                            + juce::String ((double) tonkori::perf::memoryBytes() / 1048576.0, 0) + " MB");
                juce::FileOutputStream out (opt.dir.getChildFile ("performance-window.png"));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), out); }
                return juce::String();
            }, 3000, 15000);
        S ("Stress session: stopped; playing it was no edit (Save stays greyed), and its file holds every track", [this] { edit()->getTransport().stop (false, false); },
           [this]
           {
               juce::ApplicationCommandInfo info (Cmd::save);
               mc.getCommandInfo (Cmd::save, info);
               const auto spied = treeSpy != nullptr ? treeSpy->seen.joinIntoString (", ") : juce::String();
               if (treeSpy != nullptr)
                   for (auto& t : treeSpy->traces) for (auto& line : juce::StringArray::fromLines (t)) { report.add ("          " + line); log ("  " + line); }
               treeSpy = nullptr;
               if (spied.isNotEmpty()) report.add ("        playing changed in the session: " + spied);
               if ((info.flags & juce::ApplicationCommandInfo::isDisabled) == 0)
                   return "Save is offered after only playing" + (spied.isNotEmpty() ? " (it changed " + spied.substring (0, 300) + ")" : juce::String());
               const auto text = current().loadFileAsString();
               for (auto* name : { "Drums 12", "Plucks 12", "Synth 24", "Reverb 4", "Echo 4", "Group 8" })
                   if (! text.contains (name)) return "the saved file has no " + juce::String (name);
               return juce::String();
           }, 2000);
        // every click, scroll step and zoom step had all twelve menus made again, and each asked the session its file in a way
        // that could wait a second for a thread to end (found 27 Dec, sampling a drag)
        auto made = std::make_shared<int> (0);
        S ("The view changed a hundred times in two seconds: the menus are made again once it is quiet, not each time; nothing waits", [this, made]
           {
               const int before = mc.menusMade;
               double longest = 0.0;
               for (int i = 0; i < 100; ++i)
               {
                   mc.view->pixelsPerSecond *= i % 2 == 0 ? 1.01 : 1.0 / 1.01;
                   mc.view->changed();
                   const double t0 = juce::Time::getMillisecondCounterHiRes();
                   juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                   longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
               }
               *made = mc.menusMade - before;
               report.add ("        the menus were made " + juce::String (*made) + " times; the longest turn of the message loop " + juce::String (longest, 0) + " ms");
           },
           [this, made] { return *made <= 2 * mc.getMenuBarNames().size() ? juce::String()          // (twice: a busy Mac may stop for longer than the quiet that is waited for)
                                   : "the menus were made " + juce::String (*made) + " times"; }, 600);
        SP ("New Session for the benchmark (the stress session closed: one big session in memory at a time)",
            [this] { answer (sessions().getChildFile ("Benchmark Robot")); invoke (Cmd::newSet); },
            [this] { return current().getFileName().startsWith ("Benchmark Robot") ? juce::String() : "the session open is " + current().getFileName(); },
            2000, 20000);                                                    // closing 128 tracks can take a while
        SP ("Help > Benchmark, a short run (one minute of the session, 3 s rendered, 5 s played): its paragraph", [this]
            {
                setUpTestLlm();                                             // (with its test model here: once more with it answering)
                mc.showBenchmark();
                if (auto* p = mc.benchmarkWindow != nullptr ? dynamic_cast<tonkori::ui::BenchmarkPanel*> (mc.benchmarkWindow->getContentComponent()) : nullptr)
                    p->startWith (1.0, 3.0, 5.0);
            },
            [this]
            {
                auto* p = mc.benchmarkWindow != nullptr ? dynamic_cast<tonkori::ui::BenchmarkPanel*> (mc.benchmarkWindow->getContentComponent()) : nullptr;
                if (p == nullptr) return juce::String ("the window is not open");
                if (p->running()) return juce::String ("still running");
                const auto text = p->lastParagraph();
                report.add ("        " + text.replace ("\n", "\n        "));
                if (! text.contains ("128-track stress session") || ! text.contains ("times real time")) return "no result: " + text.substring (0, 200);
                if (! text.contains ("not played") && ! text.contains ("Drawing:")) return juce::String ("played, but no drawing figures");
                juce::FileOutputStream out (opt.dir.getChildFile ("benchmark-window.png"));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (mc.benchmarkWindow->createComponentSnapshot (mc.benchmarkWindow->getLocalBounds()), out); }
                if (testLlm().existsAsFile() && ! text.contains ("not played") && ! text.contains ("Tonkori LLM")) return juce::String ("nothing of Tonkori LLM answering beside it");
                return tonkori::bench::history (tonkori::bench::historyFile()).size() >= 1 ? juce::String() : juce::String ("the run was not kept");
            }, 5000, 240000);
        S ("Help > Benchmark: closed; the session open is still the one it was run from, untouched", [this] { mc.benchmarkWindow = nullptr; },
           [this] { return current().getFileName().startsWith ("Benchmark Robot") && te::getAudioTracks (*edit()).size() <= 1 ? juce::String() : "the session open is " + current().getFileName(); }, 1000);
    }

    // Tonkori LLM's test model (scripts/fetch-models.sh llm), when the build Mac has it: too small to judge its answers by
    static juce::File testLlm()
    {
        const auto dir = juce::SystemStats::getEnvironmentVariable ("TONKORI_LLM_MODELS", {});
        const auto* m = tonkori::llm::findModel ("ci");
        return dir.isEmpty() || m == nullptr ? juce::File() : juce::File (dir).getChildFile (m->file);
    }
    void setUpTestLlm()
    {
        if (! testLlm().existsAsFile()) return;
        mc.getLlm()->change ([] (tonkori::llm::Settings& s) { s.folder = testLlm().getParentDirectory(); s.model = "ci"; });
        mc.getLlm()->lookAgain();
    }

    /** Tonkori LLM, a robot of its own (--robot llm): a new session, then its steps. */
    void buildLlmScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Tonkori LLM Robot")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Tonkori LLM Robot") ? juce::String() : juce::String ("no session"); }, 1500);
        S ("Two tracks", [this] { transaction ("llm"); edit()->ensureNumberOfAudioTracks (2); tracks()[0]->setName ("Lead Vocal"); tracks()[1]->setName ("Bass"); },
           [this] { return tracks().size() >= 2 ? juce::String() : juce::String ("no tracks"); }, 600);
        #include "RobotLlm.inc"
    }

    /** Names what changes in a session's tree while it is watched (node type and property), the first 12 of them. */
    struct TreeSpy : private juce::ValueTree::Listener
    {
        explicit TreeSpy (juce::ValueTree t) : tree (t) { tree.addListener (this); }
        ~TreeSpy() override { tree.removeListener (this); }
        juce::StringArray seen;
    private:
        juce::ValueTree tree;
        void note (const juce::String& what) { if (seen.size() < 12) seen.addIfNotAlreadyThere (what); }
        static bool inTransport (juce::ValueTree v)            // as the save point counts edits: the transport is not one
        {
            for (; v.isValid(); v = v.getParent()) if (v.hasType (te::IDs::TRANSPORT)) return true;
            return false;
        }
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            if (inTransport (v) || id == juce::Identifier ("lastSignificantChange")) return;
            const auto what = v.getType().toString() + "." + id.toString();
            if (! seen.contains (what) && traces.size() < 4)                 // who wrote it: the first time each is seen
                traces.add (what + " written from:\n" + juce::SystemStats::getStackBacktrace().trimEnd());
            note (what);
        }
    public:
        juce::StringArray traces;
    private:
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override { note (c.getType().toString() + " added to " + p.getType().toString()); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree& c, int) override { note (c.getType().toString() + " removed from " + p.getType().toString()); }
    };
    std::unique_ptr<TreeSpy> treeSpy;
    double playStartedMs = 0.0;                      // when the stress session started playing (the speed robot)

    int overlayIndex = -1;
    float overlayBefore = 0;

    float autoStart = 0, carriedBefore = 0;
    double carriedStart = 0;
    int autoCount = 0;
    std::pair<float, float> autoNorms;
    juce::Point<float> autoDown;
    te::AudioTrack* autoTrack() { auto p = splitPieces(); return p.isEmpty() ? nullptr : dynamic_cast<te::AudioTrack*> (p[0]->getTrack()); }
    te::AutomatableParameter* autoVol() { auto* t = autoTrack(); return t != nullptr ? tonkori::automation::volumeOf (*t) : nullptr; }
    te::AutomatableParameter* autoMix()
    {
        if (auto* t = autoTrack())
            for (auto* p : tonkori::automation::lanes (*t)) if (p->getParameterName() == "Mix") return p;
        return nullptr;
    }
    juce::Button* autoButton()
    {
        auto* t = autoTrack();
        if (t == nullptr) return nullptr;
        for (auto* h : allById ("arrange.header"))
            if (h->getProperties()["track"].toString() == t->itemID.toString())
                for (auto* c : h->getChildren()) if (c->getComponentID() == "header.automation") return dynamic_cast<juce::Button*> (c);
        return nullptr;
    }
    juce::Component* autoCanvas() { auto c = allById ("arrange.canvas"); return c.isEmpty() ? nullptr : c.getFirst(); }
    juce::MouseEvent autoEvent (juce::Component& canvas, juce::Point<float> at, juce::ModifierKeys mods)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        return juce::MouseEvent (source, at, mods, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &canvas, &canvas,
                                 juce::Time::getCurrentTime(), autoDown, juce::Time::getCurrentTime(), 1, false);
    }
    juce::Point<float> autoLocal (juce::Component& canvas, te::AutomatableParameter& p, double sec, float value)
    {
        auto s = mc.arrange->getScreenPointOfAutomation (p, te::TimePosition::fromSeconds (sec), value);
        return s ? canvas.getLocalPoint (nullptr, *s).toFloat() : juce::Point<float> (-1000.0f, -1000.0f);
    }
    /** Presses on a lane at a time and value, then (if asked) drags by some pixels; the button stays down until autoRelease. */
    void autoPress (te::AutomatableParameter& p, double sec, float value, juce::ModifierKeys extra, int dx, int dy, bool dragNow = true)
    {
        auto* canvas = autoCanvas();
        if (canvas == nullptr) return;
        autoDown = autoLocal (*canvas, p, sec, value);
        const auto mods = extra.withFlags (juce::ModifierKeys::leftButtonModifier);
        canvas->mouseDown (autoEvent (*canvas, autoDown, mods));
        if (dragNow && (dx != 0 || dy != 0))
            for (int k = 1; k <= 4; ++k)
                canvas->mouseDrag (autoEvent (*canvas, autoDown + juce::Point<float> ((float) dx, (float) dy) * (k / 4.0f), mods));
        autoLast = autoDown + juce::Point<float> ((float) (dragNow ? dx : 0), (float) (dragNow ? dy : 0));
    }
    void autoDragTo (te::AutomatableParameter& p, double sec, float value, juce::ModifierKeys extra, int events = 6)
    {
        auto* canvas = autoCanvas();
        if (canvas == nullptr) return;
        const auto to = autoLocal (*canvas, p, sec, value);
        const auto mods = extra.withFlags (juce::ModifierKeys::leftButtonModifier);
        for (int k = 1; k <= events; ++k) canvas->mouseDrag (autoEvent (*canvas, autoLast + (to - autoLast) * ((float) k / (float) events), mods));
        autoLast = to;
    }
    void autoRelease()
    {
        if (auto* canvas = autoCanvas()) canvas->mouseUp (autoEvent (*canvas, autoLast, {}));
    }
    juce::Point<float> autoLast;

    //==============================================================================
    // A split clip, double-clicked: its own gain (knob and figure) in the Inspector
    te::EditItemID splitTrackId;
    juce::Array<te::Clip*> splitPieces()
    {
        juce::Array<te::Clip*> out;
        if (auto* t = edit() != nullptr ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit(), splitTrackId)) : nullptr)
            for (auto* c : t->getClips()) out.add (c);
        return out;
    }
    float gainOf (int piece) { auto p = splitPieces(); auto* a = piece < p.size() ? dynamic_cast<te::AudioClipBase*> (p[piece]) : nullptr; return a != nullptr ? a->getGainDB() : -999.0f; }

    void buildSplitInspectorSteps()
    {
        S ("Split clip: a clip, split at 3 s", [this]
           {
               transaction ("split clip");
               edit()->ensureNumberOfAudioTracks (tracks().size() + 1);
               auto* t = tracks().getLast();
               t->setName ("Robot Split");
               splitTrackId = t->itemID;
               if (auto c = t->insertWaveClip ("Whole", tone, { { 0_tp, te::TimePosition::fromSeconds (6.0) }, {} }, false))
               {
                   te::SelectableList l; l.add (c.get());
                   te::splitClips (l, te::TimePosition::fromSeconds (3.0));
               }
               mc.view->viewStart = 0.0; mc.view->pixelsPerSecond = 80.0;
               if (mc.view->showInspector) invoke (Cmd::toggleInspector);         // hidden: the double-click must bring it
               mc.view->changed();
           },
           [this] { return splitPieces().size() == 2 && ! mc.view->showInspector ? juce::String() : juce::String (splitPieces().size()) + " pieces"; }, 700);
        S ("Split clip: a double-click on the second piece opens its gain in the Inspector", [this]
           {
               auto canvases = allById ("arrange.canvas");
               auto p = splitPieces();
               if (canvases.isEmpty() || p.size() < 2) return;
               auto* canvas = canvases.getFirst();
               const auto screen = mc.arrange->getScreenBoundsOfClip (*p[1]);
               const auto at = canvas->getLocalPoint (nullptr, screen.getCentre()).toFloat();
               auto source = juce::Desktop::getInstance().getMainMouseSource();
               canvas->mouseDoubleClick (juce::MouseEvent (source, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                                           canvas, canvas, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 2, false));
           },
           [this]
           {
               auto p = splitPieces();
               auto knobs = allById ("inspector.clipGainKnob");
               if (! mc.view->showInspector) return juce::String ("the Inspector stayed hidden");
               if (p.size() < 2 || ! mc.selectionManager.isSelected (p[1]) || mc.selectionManager.isSelected (p[0])) return juce::String ("the second piece is not the one selected");
               return ! knobs.isEmpty() && knobs.getFirst()->isShowing() ? juce::String() : juce::String ("no gain knob showing");
           }, 800);
        S ("Split clip: photographed", [this]
           {
               if (mc.inspector == nullptr) return;
               juce::FileOutputStream o (opt.dir.getChildFile ("inspector-split.png"));
               if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (mc.inspector->createComponentSnapshot (mc.inspector->getLocalBounds()), o); }
           },
           [this] { return opt.dir.getChildFile ("inspector-split.png").existsAsFile() ? juce::String() : juce::String ("no picture"); }, 300);
        S ("Split clip: the knob turns the second piece down 6 dB and leaves the first alone", [this]
           {
               auto knobs = allById ("inspector.clipGainKnob");
               if (auto* k = knobs.isEmpty() ? nullptr : dynamic_cast<juce::Slider*> (knobs.getFirst())) k->setValue (-6.0, juce::sendNotificationSync);
           },
           [this] { return std::abs (gainOf (1) + 6.0f) < 0.05f && std::abs (gainOf (0)) < 0.05f ? juce::String() : "gains " + juce::String (gainOf (0), 1) + ", " + juce::String (gainOf (1), 1); }, 500);
        S ("Split clip: one Undo puts the piece's gain back", [this] { invoke (Cmd::undo); },
           [this] { return std::abs (gainOf (1)) < 0.05f && splitPieces().size() == 2 ? juce::String() : "gain " + juce::String (gainOf (1), 1); }, 500);
    }

    void buildDropSteps()
    {
        S ("Drop: five files into the empty session, below its track", [this]
           {
               auto folder = fixtures.getChildFile ("drop");
               folder.createDirectory();
               dropFiles.clear();
               for (auto* n : { "KICK_IN_take03.wav", "gtr2_amp.wav", "Lead Vox comp.wav", "sunset_take04_final.wav" })
               {
                   auto f = folder.getChildFile (n);
                   // the engine looks at the path while nothing is there, as when an old session pointed at it:
                   // the file put there afterwards must still import (build 42 fix)
                   f.deleteFile();
                   (void) te::AudioFile (mc.engine, f).isValid();
                   tone.copyFileTo (f);
                   dropFiles.add (f);
               }
               dropFiles.add (midi);
               juce::StringArray paths;
               for (auto& f : dropFiles) paths.add (f.getFullPathName());
               auto* a = mc.arrange.get();
               a->filesDropped (paths, a->getWidth() / 2, a->getHeight() - 20);
           },
           [this]
           {
               juce::StringArray names;
               for (auto* t : tracks()) names.add (t->getName() + (t->getClips().isEmpty() ? " (empty)" : ""));
               const bool ok = names.contains ("Kick In") && names.contains ("Guitar 2 Amp") && names.contains ("Lead Vocal") && names.contains ("Sunset")
                                && ! names.joinIntoString (",").contains ("(empty)") && tracks().size() >= 5;
               return ok ? juce::String() : "tracks: " + names.joinIntoString (", ");
           }, 2500);
        // saved first, as an autosave would: the undo must still take the drop away, not something the save wrote
        S ("Drop: saved, as an autosave would", [this] { dropUndoWas = edit()->getUndoManager().getUndoDescription(); invoke (Cmd::save); },
           [this] { return edit() != nullptr && ! edit()->hasChangedSinceSaved() ? juce::String() : juce::String ("not saved"); }, 800);
        S ("Drop: one Undo takes all of it away", [this] { dropUndoNow = edit()->getUndoManager().getUndoDescription(); invoke (Cmd::undo); },
           [this]
           {
               int clips = 0;
               for (auto* t : tracks()) clips += t->getClips().size();
               return clips == 0 && tracks().size() <= 1 ? juce::String()
                    : juce::String (tracks().size()) + " tracks, " + juce::String (clips) + " clips (Undo was \"" + dropUndoWas + "\" before the save, \"" + dropUndoNow + "\" after)";
           }, 800);
    }

    //==============================================================================
    // File > New Session from each of Tonkori's templates, through the dialog and the file chooser
    void buildTemplateSteps()
    {
        namespace tp = tonkori::templates;
        for (auto& t : tp::all())
        {
            const juce::String name (t.name);
            S ("New Session from the " + name + " template", [this, name]
               {
                   if (edit() != nullptr) edit()->getTransport().stop (false, false);
                   mc.props().setValue ("tkNewSessionFrom", name);
                   answer (sessions().getChildFile ("Robot " + name.replace ("/", "-")));
                   invoke (Cmd::newSet);
               },
               [this, &t, name]
               {
                   if (edit() == nullptr || ! current().getFileName().startsWith ("Robot " + name.replace ("/", "-"))) return juce::String ("not opened: ") + current().getFileName();
                   auto all = tracks();
                   int buses = 0, plain = 0, named = 0, inserts = 0;
                   for (auto* tr : all) { if (tonkori::routing::isBus (*tr)) ++buses; else ++plain; }
                   for (auto& spec : t.tracks) for (auto* tr : all) if (tr->getName() == spec.name) { ++named; break; }
                   for (auto* tr : all) for (auto* pl : tr->pluginList.getPlugins()) if (dynamic_cast<te::ExternalPlugin*> (pl) != nullptr) ++inserts;
                   int wantInserts = 0;
                   for (auto& b : t.buses) wantInserts += (int) b.inserts.size();
                   for (auto& tr : t.tracks) wantInserts += (int) tr.inserts.size();
                   const bool masterOk = (int) t.master.size() <= edit()->getMasterPluginList().size();
                   const int markers = edit()->getMarkerManager().getMarkers().size();
                   const bool saved = current().existsAsFile();
                   if (plain != (int) t.tracks.size() || buses != (int) t.buses.size() || named != (int) t.tracks.size() || inserts != wantInserts || ! masterOk
                       || markers != (int) t.markers.size() || ! saved || std::abs (mc.meterHub->referenceDbfs - t.meterReference) > 0.01f)
                       return "tracks " + juce::String (plain) + "/" + juce::String ((int) t.tracks.size()) + ", buses " + juce::String (buses) + "/" + juce::String ((int) t.buses.size())
                              + ", named " + juce::String (named) + ", inserts " + juce::String (inserts) + "/" + juce::String (wantInserts) + ", markers " + juce::String (markers)
                              + ", reference " + juce::String (mc.meterHub->referenceDbfs, 1) + (saved ? "" : ", not saved");
                   return edit()->getUndoManager().canUndo() ? "a stray undo step (\"" + edit()->getUndoManager().getUndoDescription() + "\")" : juce::String();
               }, 2500);
        }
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
           [this] { return menuItemRan ? juce::String() : stripMissing.isNotEmpty() ? stripMissing : juce::String ("the menu item didn't run"); }, 500);
        S ("Float the Mixer again", [this] { invoke (Cmd::dockMixer); },
           [this] { return mc.mixerWindow != nullptr && mc.mixer->isShowing() ? juce::String() : juce::String ("not floating"); }, 500);
    }

    double posBefore = 0, startBefore = 0;
    te::EditItemID nudgedId;   // by ID, because a track's clips re-sort by start when one moves (and a held Ptr would outlive the session)
    te::Clip* nudged() { return edit() && nudgedId.isValid() ? te::findClipForID (*edit(), nudgedId) : nullptr; }

    double pos() { return edit() ? edit()->getTransport().getPosition().inSeconds() : -1.0; }

    /** Plays from a point without looping (so a jump can't be mistaken for a loop's wrap). */
    void playFrom (double seconds)
    {
        if (! edit()) return;
        auto& tr = edit()->getTransport();
        tr.looping = false;
        if (tr.isPlaying()) tr.stop (false, false);
        mc.setInsertMarker (te::TimePosition::fromSeconds (seconds));
        tr.setPosition (te::TimePosition::fromSeconds (seconds));
        tr.play (false);
    }

    te::Clip* firstAudioClip()
    {
        for (auto* c : clips()) if (dynamic_cast<te::AudioClipBase*> (c)) return c;
        return nullptr;
    }

    /** Going to the top, the end and the markers while playing, and every kind of nudge. */
    void buildLocateSteps()
    {
        auto playingNear = [this] (double lo, double hi)
        {
            const auto p = pos();
            if (! isPlaying()) return juce::String ("stopped");
            return p >= lo && p < hi ? juce::String() : "at " + juce::String (p, 3) + " s";
        };
        S ("Home while playing: to the top, still playing", [this] { playFrom (4.0); juce::Timer::callAfterDelay (300, [this] { invoke (Cmd::insertMarkerToStart); }); },
           [playingNear] { return playingNear (0.0, 1.0); }, 600);
        S ("Floating Transport's start while playing", [this] { playFrom (4.0); juce::Timer::callAfterDelay (300, [this] { if (mc.transportWindow == nullptr) invoke (Cmd::transportWindow); clickId ("transport.start"); }); },
           [playingNear] { return playingNear (0.0, 1.0); }, 700);
        S ("Play from Session Start while playing", [this] { playFrom (4.0); juce::Timer::callAfterDelay (300, [this] { invoke (Cmd::playFromStart); }); },
           [playingNear] { return playingNear (0.0, 1.0); }, 600);
        S ("Play from Session Start while stopped", [this] { if (edit()) edit()->getTransport().stop (false, false); mc.setInsertMarker (te::TimePosition::fromSeconds (3.0)); invoke (Cmd::playFromStart); },
           [playingNear] { return playingNear (0.0, 1.0); }, 500);
        S ("End while playing: to the end, still playing", [this] { playFrom (1.0); juce::Timer::callAfterDelay (300, [this] { invoke (Cmd::insertMarkerToEnd); }); },
           [this, playingNear] { const double end = edit() ? edit()->getLength().inSeconds() : 0.0; return playingNear (end - 0.05, end + 1.0); }, 500);

        // nudge a clip by exactly 10 ms, and back with Undo
        S ("Nudge by 10 ms: a selected clip moves 10 ms right", [this]
           {
               invoke (Cmd::nudgeBy10ms);
               if (auto* c = firstAudioClip()) { nudgedId = c->itemID; mc.selectionManager.selectOnly (c); startBefore = c->getPosition().getStart().inSeconds(); }
               invoke (Cmd::nudgeRight);
           },
           [this]
           {
               auto* c = nudged();
               const auto moved = c != nullptr ? c->getPosition().getStart().inSeconds() - startBefore : 0.0;
               return std::abs (moved - 0.010) < 1.0e-6 ? juce::String() : "moved " + juce::String (moved * 1000.0, 4) + " ms";
           }, 400);
        S ("Undo puts the nudged clip back exactly", [this] { invoke (Cmd::undo); },
           [this]
           {
               auto* c = nudged();
               const auto at = c != nullptr ? c->getPosition().getStart().inSeconds() : -1.0;
               return std::abs (at - startBefore) < 1.0e-9 ? juce::String() : "at " + juce::String (at, 6) + " s, was " + juce::String (startBefore, 6);
           }, 400);
        S ("Nudge by 1 frame: a selected clip moves one frame right", [this]
           {
               invoke (Cmd::nudgeByFrame);
               if (auto* c = firstAudioClip()) { nudgedId = c->itemID; mc.selectionManager.selectOnly (c); startBefore = c->getPosition().getStart().inSeconds(); }
               invoke (Cmd::nudgeRight);
           },
           [this]
           {
               auto* c = nudged();
               const auto frame = edit() ? 1.0 / tonkori::tc::rateOf (*edit()).fps() : 0.0;
               const auto moved = c != nullptr ? c->getPosition().getStart().inSeconds() - startBefore : 0.0;
               return std::abs (moved - frame) < 1.0e-6 ? juce::String() : "moved " + juce::String (moved * 1000.0, 4) + " ms, a frame is " + juce::String (frame * 1000.0, 4);
           }, 400);
        S ("Nudge by 100 ms: the time selection moves", [this]
           {
               invoke (Cmd::undo);
               invoke (Cmd::nudgeBy100ms);
               mc.selectionManager.deselectAll();
               mc.view->timeSelection = te::TimeRange (te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0));
               invoke (Cmd::nudgeRight);
           },
           [this]
           {
               auto& sel = mc.view->timeSelection;
               if (! sel) return juce::String ("no selection");
               return std::abs (sel->getStart().inSeconds() - 1.1) < 1.0e-6 && std::abs (sel->getEnd().inSeconds() - 3.1) < 1.0e-6
                        ? juce::String() : "selection " + juce::String (sel->getStart().inSeconds(), 4) + " - " + juce::String (sel->getEnd().inSeconds(), 4);
           }, 400);
        S ("Nudge with nothing selected, stopped: the insert marker moves", [this]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               mc.view->timeSelection.reset();
               mc.setInsertMarker (te::TimePosition::fromSeconds (2.0));
               invoke (Cmd::nudgeRight);
           },
           [this] { const auto at = mc.view->insertMarker.inSeconds(); return std::abs (at - 2.1) < 1.0e-6 ? juce::String() : "insert marker at " + juce::String (at, 4); }, 400);
        S ("Nudge with nothing selected, playing: the playhead jumps back, still playing", [this]
           {
               playFrom (3.0);
               juce::Timer::callAfterDelay (300, [this] { posBefore = pos(); invoke (Cmd::nudgeLeft); });
           },
           [this]
           {
               const auto at = mc.view->insertMarker.inSeconds();
               if (! isPlaying()) return juce::String ("stopped");
               return std::abs (at - (posBefore - 0.1)) < 0.06 ? juce::String() : "insert marker " + juce::String (at, 3) + " s, playhead was " + juce::String (posBefore, 3);
           }, 500);
        S ("Nudge back to the grid", [this] { invoke (Cmd::nudgeByGrid); },
           [this] { return mc.nudgeSetting() == 0 ? juce::String() : juce::String ("not on the grid"); }, 300);
    }

    std::unique_ptr<RobotTotalMix> fakeTotalMix;
    std::shared_ptr<RobotRoom> room;
    tonkori::ui::TotalMixPanel* totalMixPanel()
    {
        return mc.totalMixWindow != nullptr ? dynamic_cast<tonkori::ui::TotalMixPanel*> (mc.totalMixWindow->getContentComponent()) : nullptr;
    }

    void stopRoom()
    {
        const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
        tonkori::audio::VirtualAudioDevice::outputTap() = nullptr;
        tonkori::audio::VirtualAudioDevice::inputSource() = nullptr;
    }

    /** A space captured through the simulated room; the three space processors in a playing session. */
    void buildSpaceSteps()
    {
        S ("Capture a Space through the simulated room: a 2-channel IR saved in the library, its direct sound where the room puts it", [this]
           {
               auto lib = tonkori::fx::spaceLibraryFolder();
               lib.getChildFile ("My Room.wav").deleteFile();
               if (edit()) edit()->getTransport().stop (false, false);
               if (mc.captureWindow == nullptr) invoke (Cmd::captureSpace);
               juce::Timer::callAfterDelay (300, [this] { clickId ("capture.start"); });
           },
           [this]
           {
               auto f = tonkori::fx::spaceLibraryFolder().getChildFile ("My Room.wav");
               if (! f.existsAsFile()) return juce::String ("no IR saved");
               juce::AudioFormatManager fm;
               fm.registerBasicFormats();
               std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
               if (r == nullptr || r->numChannels != 2) return juce::String ("unreadable or not 2 channels");
               juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
               r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
               int at = 0;
               for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > std::abs (b.getSample (0, at))) at = i;
               log ("  IR peak at sample " + juce::String (at) + " (one block of the device + the room's 120-sample delay = 376)");
               return std::abs (at - 376) <= 3 ? juce::String() : "peak at " + juce::String (at);
           }, 17000);
        S ("Capture window closed, room disconnected", [this] { stopRoom(); invoke (Cmd::captureSpace); },
           [this] { return mc.captureWindow == nullptr ? juce::String() : juce::String ("still open"); }, 400);

        for (auto id : { "fx.reverb", "fx.space", "fx.halo", "fx.lapidary" })
            S (juce::String ("While playing: ") + id + " on a track, its editor open, running in 64-bit", [this, id]
               {
                   playLooping();
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create (id);
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getFirst()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   juce::Timer::callAfterDelay (400, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this]
               {
                   auto* ext = dynamic_cast<te::ExternalPlugin*> (spacePlugin.get());
                   const bool wide = ext != nullptr && ext->isProcessingInDoublePrecision();
                   const bool playing = isPlaying();
                   if (spacePlugin != nullptr)
                   {
                       if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                       spacePlugin->deleteFromParent();
                   }
                   spacePlugin = nullptr;
                   if (! playing) return juce::String ("stopped playing");
                   return wide ? juce::String() : juce::String ("not in 64-bit");
               }, 1500);

        // the keys the menu bar no longer takes (arrows, Home, End, Return, Esc): a plug-in's window runs their commands
        // while Tonkori has the keyboard there, and leaves them to the plug-in once the plug-in's own view has it
        S ("A plug-in window open", [this]
           {
               auto t = tracks();
               if (t.isEmpty() || edit() == nullptr) return;
               auto proc = tonkori::fx::create ("dyn.compressor");
               juce::PluginDescription d;
               proc->fillInPluginDescription (d);
               auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
               t.getFirst()->pluginList.insertPlugin (plug, 0, nullptr);
               spacePlugin = plug;
               juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
           },
           [this] { return pluginWindow() != nullptr ? juce::String() : juce::String ("no window"); }, 900);
        S ("Home pressed in the plug-in's window, the keyboard with Tonkori's part of it, moves the insert marker to the start", [this]
           {
               tonkori::keys::hostHasKeyboardForTests() = true;
               mc.setInsertMarker (te::TimePosition::fromSeconds (5.0));
               juce::Component::unfocusAllComponents();
               if (auto* w = pluginWindow())
                   if (auto* peer = w->getPeer()) peer->handleKeyPress (juce::KeyPress (juce::KeyPress::homeKey));
           },
           [this]
           {
               const double at = mc.insertMarker().inSeconds();
               // Space and the letters are not this window's business: they are still the menu bar's keys
               const bool leavesSpace = pluginWindow() != nullptr
                                         && ! tonkori::keys::PluginWindowKeys::instance().keyPressed (juce::KeyPress (juce::KeyPress::spaceKey), pluginWindow())
                                         && ! tonkori::keys::PluginWindowKeys::instance().keyPressed (juce::KeyPress ('s'), pluginWindow());
               if (! leavesSpace) return juce::String ("the window took Space or a letter");
               return at < 0.001 ? juce::String() : "the insert marker is at " + juce::String (at, 3) + " s";
           }, 500);
        S ("Home pressed there once the plug-in's own view has the keyboard is left to the plug-in", [this]
           {
               tonkori::keys::hostHasKeyboardForTests() = false;
               mc.setInsertMarker (te::TimePosition::fromSeconds (5.0));
               if (auto* w = pluginWindow())
                   if (auto* peer = w->getPeer()) peer->handleKeyPress (juce::KeyPress (juce::KeyPress::homeKey));
           },
           [this]
           {
               const double at = mc.insertMarker().inSeconds();
               tonkori::keys::hostHasKeyboardForTests().reset();
               if (spacePlugin != nullptr)
               {
                   if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                   spacePlugin->deleteFromParent();
               }
               spacePlugin = nullptr;
               return std::abs (at - 5.0) < 0.001 ? juce::String() : "the insert marker went to " + juce::String (at, 3) + " s";
           }, 500);
    }

    juce::Component* pluginWindow()
    {
        return spacePlugin != nullptr && spacePlugin->windowState != nullptr ? spacePlugin->windowState->pluginWindow.get() : nullptr;
    }

    te::Plugin::Ptr spacePlugin;
    std::shared_ptr<std::vector<double>> chaseErrors;
    std::shared_ptr<double> ltcFed;               // the seconds of LTC the simulated card has given
    double ltcStreamFrom = 0;                     // and the engine's own count when it began

    tonkori::ui::AppearancePage* appearancePage()
    {
        if (mc.settingsWindow == nullptr) return nullptr;
        if (auto* tabs = dynamic_cast<juce::TabbedComponent*> (mc.settingsWindow->getContentComponent()))
            for (int i = 0; i < tabs->getNumTabs(); ++i)
                if (auto* p = dynamic_cast<tonkori::ui::AppearancePage*> (tabs->getTabContentComponent (i))) return p;
        return nullptr;
    }

    /** Settings > Appearance: every scheme applied through the tab, its text contrast measured in the
        running app, and a picture of the main window saved beside the report. */
    void buildAppearanceSteps()
    {
        S ("Appearance: Settings opens on the Appearance tab with 3 Auto choices and 8 schemes", [this]
           { themeBefore = mc.getTheme(); mc.showSettings (4); },
           [this]
           {
               auto* p = appearancePage();
               if (p == nullptr) return juce::String ("no Appearance tab");
               if (auto* w = mc.settingsWindow.get())
               {
                   juce::FileOutputStream out (opt.dir.getChildFile ("appearance-tab.png"));
                   if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), out); }
                   // at its narrowest the tabs still read apart (Build 52: they ran into each other)
                   const auto wide = w->getBounds();
                   w->setSize (780, w->getHeight());                  // the window's smallest
                   juce::FileOutputStream narrow (opt.dir.getChildFile ("settings-narrowest.png"));
                   if (narrow.openedOk()) { narrow.setPosition (0); narrow.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), narrow); }
                   w->setBounds (wide);
               }
               return p->rowNames().size() == 11 ? juce::String() : "rows: " + juce::String (p->rowNames().size());
           }, 600);
        for (auto& pal : tonkori::ui::palettes())
        {
            const juce::String name (pal.name);
            S ("Appearance: " + name + " applied, its text contrast measured", [this, name] { if (auto* p = appearancePage()) p->select (name); },
               [this, name]
               {
                   namespace c = tonkori::ui::colours;
                   if (c::schemeName != name) return "showing " + c::schemeName;
                   auto worst = [] (juce::Colour t) { return juce::jmin (tonkori::ui::contrastRatio (t, c::bg), tonkori::ui::contrastRatio (t, c::panel), tonkori::ui::contrastRatio (t, c::lane)); };
                   const double a = worst (c::text), b = worst (c::textDim), d = worst (c::textFaint);
                   log ("  " + name + ": ink " + juce::String (a, 1) + ", ink 2 " + juce::String (b, 1) + ", ink 3 " + juce::String (d, 1));
                   if (auto* top = mc.getTopLevelComponent())
                   {
                       juce::FileOutputStream out (opt.dir.getChildFile ("scheme-" + name.toLowerCase() + ".png"));
                       if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (top->createComponentSnapshot (top->getLocalBounds()), out); }
                   }
                   return a >= 7.0 && b >= 7.0 && d >= 4.5 ? juce::String() : juce::String ("contrast below 7 / 7 / 4.5");
               }, 700);
        }
        S ("Appearance: Auto by the hour shows the scheme for this time of day", [this] { if (auto* p = appearancePage()) p->select ("Auto: by the hour"); },
           [this]
           {
               const auto now = juce::Time::getCurrentTime();
               const juce::String want (tonkori::ui::schemeForTime (now.getHours(), now.getMinutes()));
               return tonkori::ui::colours::schemeName == want ? juce::String() : "showing " + tonkori::ui::colours::schemeName + ", expected " + want;
           }, 600);
        S ("Appearance: previous choice back, Settings closed", [this] { mc.setTheme (themeBefore); mc.settingsWindow = nullptr; },
           [this] { return mc.settingsWindow == nullptr && mc.getTheme() == themeBefore ? juce::String() : juce::String ("not restored"); }, 400);
        S ("Listen mode while playing: the screen rests, the music keeps playing, the silhouette fills", [this] { playLooping(); invoke (Cmd::listenMode); },
           [this]
           {
               if (mc.listenOverlay == nullptr || ! mc.listenOverlay->isVisible()) return juce::String ("no Listen overlay");
               if (! isPlaying()) return juce::String ("playback stopped");
               if (auto* top = mc.getTopLevelComponent())
               {
                   juce::FileOutputStream out (opt.dir.getChildFile ("listen-mode.png"));
                   if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (top->createComponentSnapshot (top->getLocalBounds()), out); }
               }
               return juce::String();
           }, 1500);
        S ("Skin light: follows the master while playing (slow), overs marked and cleared by a click", [this] { mc.skinLight.clearOvers(); },
           [this]
           {
               const float db = mc.skinLight.smoothedDb();
               log ("  skin light at " + juce::String (db, 1) + " dBFS (smoothed)");
               return db > -90.0f ? juce::String() : juce::String ("no level reached the skin");
           }, 2500);
        S ("Listen mode: Esc returns to the work", [this]
           {
               if (mc.listenOverlay) mc.listenOverlay->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
           },
           [this] { return mc.listenOverlay == nullptr ? juce::String() : juce::String ("still listening"); }, 600);
    }

    juce::String themeBefore;
    te::InputDevice::MonitorMode monitorBefore = te::InputDevice::MonitorMode::automatic;

    te::WaveInputDevice* firstWaveIn()
    {
        auto& dm = mc.engine.getDeviceManager();
        for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
            if (auto* w = dm.getWaveInDevice (i)) if (w->isEnabled()) return w;
        return nullptr;
    }

    /** Arms the first audio track on the first wave input (assigning it first if needed). */
    void armFirstTrack (bool arm)
    {
        auto t = tracks();
        auto* w = firstWaveIn();
        if (t.isEmpty() || w == nullptr || edit() == nullptr) return;
        auto* track = t.getFirst();
        for (auto* in : edit()->getAllInputDevices())
            if (&in->getInputDevice() == w)
            {
                if (! in->getTargets().contains (track->itemID))
                    [[maybe_unused]] auto r = in->setTarget (track->itemID, true, nullptr, 0);
                in->setRecordingEnabled (track->itemID, arm);
            }
    }

    /** Window > RME TotalMix FX against a stand-in TotalMix: connecting, zero-latency monitoring
        following the arm button (and putting everything back), and a control room button. */
    void buildTotalMixSteps()
    {
        const int tmIn = 47204, tmOut = 49204;
        S ("RME TotalMix FX window opens, connected to a stand-in TotalMix", [this, tmIn, tmOut]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               fakeTotalMix = std::make_unique<RobotTotalMix>();
               if (! fakeTotalMix->start (tmIn, tmOut)) log ("  the stand-in TotalMix couldn't open its port");
               mc.props().setValue ("tkTmMonitor", true);
               mc.props().setValue ("tkTmMonitorWhen", 0);
               mc.props().setValue ("tkTmMonitorMain", true);
               mc.props().setValue ("tkTmMonitorLevel", 0.0);
               mc.props().setValue ("tkTmSilenceDaw", true);
               mc.totalMix->setSettings ("127.0.0.1", tmIn, tmOut);
               mc.totalMix->setOn (true);
               if (mc.totalMixWindow == nullptr) invoke (Cmd::totalMixWindow);
           },
           [this]
           {
               if (mc.totalMixWindow == nullptr || ! mc.totalMixWindow->isShowing()) return juce::String ("no window");
               auto& c = mc.totalMix->client;
               return c.isAnswering() && c.hasFullState() && c.model().deviceName() == "MADIface XT (12345678)"
                        ? juce::String() : "not connected: " + c.stateText();
           }, 1500);
        S ("Arming a track: its input raised to 0 dB in TotalMix's Main Out, the DAW's own monitoring off", [this]
           {
               if (auto* w = firstWaveIn()) monitorBefore = w->getMonitorMode();
               fakeTotalMix->clear();
               armFirstTrack (true);
           },
           [this]
           {
               auto* w = firstWaveIn();
               if (! fakeTotalMix->received ("/mix/in/0/0/fader", 0.0f)) return juce::String ("TotalMix got no send");
               if (w == nullptr || w->getMonitorMode() != te::InputDevice::MonitorMode::off) return juce::String ("the DAW still monitors the input");
               return mc.totalMix->monitorRoutes().size() == 1 ? juce::String() : juce::String ("no route");
           }, 900);
        S ("Playing (Auto Input): playback heard, the input's send put back", [this] { fakeTotalMix->clear(); playFrom (0.0); },
           [this] { return fakeTotalMix->received ("/mix/in/0/0/fader", -300.0f) && mc.totalMix->monitorRoutes().empty() ? juce::String() : juce::String ("still monitoring the input"); }, 900);
        SP ("Stopped again: the input heard again", [this] { fakeTotalMix->clear(); if (edit()) edit()->getTransport().stop (false, false); },
            [this] { return fakeTotalMix->received ("/mix/in/0/0/fader", 0.0f) ? juce::String() : juce::String ("no send"); }, 900, 4000);
        S ("Disarming: the send and the DAW's monitoring back as they were", [this] { fakeTotalMix->clear(); armFirstTrack (false); },
           [this]
           {
               auto* w = firstWaveIn();
               if (! fakeTotalMix->received ("/mix/in/0/0/fader", -300.0f)) return juce::String ("the send wasn't put back");
               return w != nullptr && w->getMonitorMode() == monitorBefore ? juce::String() : juce::String ("the DAW's input monitoring wasn't restored");
           }, 900);
        S ("Control room: Dim from the window", [this] { fakeTotalMix->clear(); clickId ("totalmix.dim"); },
           [this] { return fakeTotalMix->received ("/controlroom/dim", 1.0f) ? juce::String() : juce::String ("TotalMix got no Dim"); }, 600);
        S ("Room correction: both speakers measured through a simulated room (modes, 0.63 ms and 1 dB apart)", [this]
           {
               room = std::make_shared<RobotRoom>();
               {
                   const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
                   auto r = room;
                   tonkori::audio::VirtualAudioDevice::outputTap() = [r] (const float* const* o, int no, int n, double rate) { r->tap (o, no, n, rate); };
                   tonkori::audio::VirtualAudioDevice::inputSource() = [r] (float* const* in, int ni, int n, double) { r->source (in, ni, n); };
               }
               if (auto* p = totalMixPanel()) p->showTab (1);
               clickId ("room.measure");
           },
           [this]
           {
               auto* p = totalMixPanel();
               auto* l = p != nullptr ? p->roomPage->measured (0) : nullptr;
               auto* r = p != nullptr ? p->roomPage->measured (1) : nullptr;
               if (l == nullptr || r == nullptr) return juce::String ("not measured");
               const double gap = r->arrivalMs - l->arrivalMs, lvl = l->levelDb - r->levelDb;
               log ("  arrival L " + juce::String (l->arrivalMs, 3) + " ms, R " + juce::String (r->arrivalMs, 3) + " ms; level difference " + juce::String (lvl, 2) + " dB");
               int bad = 0, firstBad = -1;
               for (size_t i = 0; i < l->response.db.size(); ++i) if (! std::isfinite (l->response.db[i])) { ++bad; if (firstBad < 0) firstBad = (int) i; }
               int badIr = 0;
               for (auto v : l->ir) if (! std::isfinite (v)) ++badIr;
               log ("  fit: " + juce::String ((int) l->fitted.peaks.size()) + " bands, max " + juce::String (l->fitted.maxBefore, 2) + " -> " + juce::String (l->fitted.maxAfter, 2)
                    + " dB; non-finite: response " + juce::String (bad) + (firstBad >= 0 ? " (first at " + juce::String (l->response.freq[(size_t) firstBad], 1) + " Hz)" : juce::String())
                    + ", IR " + juce::String (badIr) + " of " + juce::String ((int) l->ir.size()));
               if (std::abs (gap - 30.0 / 48.0) > 0.05) return "arrivals " + juce::String (gap, 3) + " ms apart (expected 0.625)";
               if (std::abs (lvl - 1.0) > 0.25) return "levels " + juce::String (lvl, 2) + " dB apart (expected 1.0)";
               // the 60 Hz and 140 Hz modes found and cut; what is left of each within 1.5 dB of the target
               // (the house curve's +2 dB at 20 Hz stays a dip: the fit doesn't boost dips that small)
               const tonkori::room::Target t;
               for (double mode : { 60.0, 140.0 })
               {
                   bool cut = false;
                   for (auto& k : l->fitted.peaks) cut = cut || (std::abs (std::log2 (k.freq / mode)) < 0.2 && k.gainDb < -2.0);
                   const double left = tonkori::room::predictedDb (l->response, l->fitted, mode, 48000.0) - l->fitted.offsetDb - tonkori::room::targetDb (t, mode);
                   log ("  " + juce::String (mode, 0) + " Hz mode: " + (cut ? "cut" : "not cut") + ", " + juce::String (left, 2) + " dB left");
                   if (! cut || std::abs (left) > 1.5) return juce::String (mode, 0) + " Hz mode not corrected";
               }
               // nothing but the room at the microphone before the sound arrives
               double peak = 0, early = 0;
               for (size_t i = 0; i < l->ir.size(); ++i) peak = juce::jmax (peak, std::abs (l->ir[i]));
               for (size_t i = 0; i < 300 && i < l->ir.size(); ++i) early = juce::jmax (early, std::abs (l->ir[i]));
               log ("  before the arrival: " + juce::String (juce::Decibels::gainToDecibels (early / juce::jmax (1.0e-30, peak), -300.0), 1) + " dB");
               return juce::String();
           }, 12000);
        S ("Room correction written into TotalMix's Room EQ: bands, left delayed 0.63 ms, left trimmed 1 dB, Room EQ on", [this]
           {
               fakeTotalMix->clear();
               clickId ("room.write");
           },
           [this]
           {
               const float en = fakeTotalMix->last ("/output/0/roomeq/enable"), d = fakeTotalMix->last ("/output/0/delay"), g = fakeTotalMix->last ("/output/0/gain");
               const float b2 = fakeTotalMix->last ("/output/0/roomeq/band2gain");
               log ("  written: enable " + juce::String (en) + ", band 2 gain " + juce::String (b2) + ", delay " + juce::String (d) + " ms, trim " + juce::String (g) + " dB");
               if (en != 1.0f || b2 > -0.5f || b2 < -12.5f) return juce::String ("Room EQ bands not written");
               return std::abs (d - 0.63f) < 0.06f && std::abs (g - -1.0f) < 0.3f ? juce::String() : juce::String ("delay or trim wrong");
           }, 800);
        S ("Room correction: put back what TotalMix had", [this] { fakeTotalMix->clear(); clickId ("room.putback"); },
           [this]
           {
               return fakeTotalMix->last ("/output/0/roomeq/enable") == 0.0f && fakeTotalMix->last ("/output/0/delay") == 0.0f
                        ? juce::String() : juce::String ("not put back");
           }, 800);
        S ("Headphone mix: a cue bus for TotalMix's Phones; the armed input goes into the Phones submix at the send level", [this]
           {
               if (auto* p = totalMixPanel()) { p->showTab (2); p->cuePage->createForTest ("Singer", 2); }
               fakeTotalMix->clear();
               armFirstTrack (true);
           },
           [this]
           {
               bool bus = false;
               for (auto* t : tracks()) bus = bus || t->getName() == "Cue: Singer";
               if (! bus) return juce::String ("no cue bus");
               const float v = fakeTotalMix->last ("/mix/in/0/2/fader");
               return v > -64.0f && v <= 6.0f ? juce::String() : "the Phones submix got " + juce::String (v);
           }, 1200);
        S ("Headphone mix: disarmed, the Phones submix back as it was", [this] { fakeTotalMix->clear(); armFirstTrack (false); },
           [this] { return fakeTotalMix->last ("/mix/in/0/2/fader") == -300.0f ? juce::String() : juce::String ("not put back"); }, 1200);
        S ("Disconnect: off, window closed", [this]
           {
               clickId ("totalmix.dim");
               mc.props().setValue ("tkTmMonitor", false);
               mc.totalMix->setOn (false);
               invoke (Cmd::totalMixWindow);
           },
           [this]
           {
               const bool off = mc.totalMix->client.getState() == tonkori::rme::Client::State::off;
               fakeTotalMix = nullptr;
               if (auto* e = edit())                                   // the cue bus goes (its sends with it)
                   for (auto* t : tracks()) if (t->getName() == "Cue: Singer") { e->deleteTrack (t); break; }
               return off && mc.totalMixWindow == nullptr ? juce::String() : juce::String ("still connected or open");
           }, 600);
    }

    /** Every command in every menu, three times (a clip selected, a time range, nothing), with the
        session playing: whatever a person might pick live must not bring the app down. */
    //==============================================================================
    // Build 36: the pointer's own paths, driven with real mouse events on the real components
    static void collectById (juce::Component* c, const juce::String& id, juce::Array<juce::Component*>& out)
    {
        if (c->getComponentID() == id && c->isShowing()) out.add (c);
        for (auto* k : c->getChildren()) collectById (k, id, out);
    }

    /** Showing components with this ID in every window, top to bottom then left to right. */
    static juce::Array<juce::Component*> allById (const juce::String& id)
    {
        juce::Array<juce::Component*> r;
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i) collectById (desktop.getComponent (i), id, r);
        std::sort (r.begin(), r.end(), [] (juce::Component* a, juce::Component* b)
        {
            const auto pa = a->getScreenPosition(), pb = b->getScreenPosition();
            return pa.y != pb.y ? pa.y < pb.y : pa.x < pb.x;
        });
        return r;
    }

    static void collectSlots (juce::Component* c, juce::Array<tonkori::ui::InsertSlot*>& out)
    {
        if (auto* s = dynamic_cast<tonkori::ui::InsertSlot*> (c); s != nullptr && s->isShowing()) out.add (s);
        for (auto* k : c->getChildren()) collectSlots (k, out);
    }

    /** The showing insert slot (mixer) or chip (track header) for a plug-in. */
    tonkori::ui::InsertSlot* slotFor (te::Plugin* p, bool chip)
    {
        juce::Array<tonkori::ui::InsertSlot*> all;
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i) collectSlots (desktop.getComponent (i), all);
        for (auto* sl : all) if (sl->getPlugin() == p && sl->isChip() == chip) return sl;
        return nullptr;
    }

    /** A press, an optional drag along path, and a release, delivered to the component as JUCE would. */
    static void pointer (juce::Component& c, juce::Point<float> from, std::vector<juce::Point<float>> path = {}, juce::ModifierKeys atRelease = {})
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto t0 = juce::Time::getCurrentTime();
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
        auto event = [&] (juce::Point<float> p, juce::ModifierKeys m, bool dragged)
        {
            return juce::MouseEvent (source, p, m, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                     &c, &c, juce::Time::getCurrentTime(), from, t0, 1, dragged);
        };
        juce::Component::SafePointer<juce::Component> safe (&c);
        c.mouseDown (event (from, left, false));
        auto last = from;
        for (auto p : path) { if (safe == nullptr) return; safe->mouseDrag (event (p, left, true)); last = p; }
        if (safe != nullptr) safe->mouseUp (event (last, atRelease.withFlags (juce::ModifierKeys::leftButtonModifier), ! path.empty()));
    }

    /** A right-click on a component, as JUCE delivers it (press and release); the menu it opens is caught here,
        not shown. */
    std::optional<tonkori::ui::ShownMenu> rightClick (juce::Component& c, juce::Point<float> at)
    {
        std::optional<tonkori::ui::ShownMenu> got;
        tonkori::ui::contextMenuHook() = [&got] (tonkori::ui::ShownMenu& m) { got = m; };
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto t0 = juce::Time::getCurrentTime();
        const juce::MouseEvent ev (source, at, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier), juce::MouseInputSource::defaultPressure,
                                   0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t0, at, t0, 1, false);
        juce::Component::SafePointer<juce::Component> safe (&c);
        c.mouseDown (ev);
        if (safe != nullptr) safe->mouseUp (ev);
        tonkori::ui::contextMenuHook() = nullptr;
        return got;
    }

    /** What a right-click menu lacks of the items it should have (paths as "Sub > Item"), and which surface it was. */
    static juce::String menuLacks (const std::optional<tonkori::ui::ShownMenu>& m, const juce::String& surface, std::initializer_list<const char*> paths)
    {
        if (! m) return "no menu opened";
        juce::StringArray lacks;
        if (m->surface != surface) lacks.add ("the " + m->surface + " menu opened, not " + surface + "'s");
        for (auto* p : paths)
        {
            auto parts = juce::StringArray::fromTokens (p, ">", "");
            parts.trim();
            if (tonkori::ui::findItem (m->menu, parts) == nullptr) lacks.add ("no '" + juce::String (p) + "'");
        }
        return lacks.joinIntoString ("; ");
    }

    static bool chooseIn (const std::optional<tonkori::ui::ShownMenu>& m, const char* path)
    {
        if (! m) return false;
        auto parts = juce::StringArray::fromTokens (path, ">", "");
        parts.trim();
        return tonkori::ui::choose (*m, parts);
    }

    juce::String panelPresses;
    juce::String trackIdOf (juce::Component* c) { return c->getProperties()["track"].toString(); }

    juce::String editOrder()
    {
        juce::StringArray ids;
        for (auto* t : tracks()) ids.add (t->itemID.toString());
        return ids.joinIntoString (",");
    }

    juce::String shownOrder (const juce::String& componentId)
    {
        juce::StringArray ids;
        for (auto* c : allById (componentId)) ids.add (trackIdOf (c));
        return ids.joinIntoString (",");
    }

    te::EditItemID dropTrackId, dropXId;
    te::Plugin::Ptr chipPlugin;
    te::AudioTrack* dropTrack() { return edit() ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit(), dropTrackId)) : nullptr; }
    int clipsOnDropTrack (int lane) { return dropTrack() != nullptr ? tonkori::takes::clipsOnLane (*dropTrack(), lane).size() : -1; }

    void screenshot (const juce::String& name)
    {
        if (auto* top = mc.getTopLevelComponent())
        {
            juce::FileOutputStream o (opt.dir.getChildFile (name + ".png"));
            if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (top->createComponentSnapshot (top->getLocalBounds()), o); }
        }
        if (mc.mixerWindow != nullptr && mc.mixerWindow->isShowing())
        {
            juce::FileOutputStream o (opt.dir.getChildFile (name + " (mixer).png"));
            if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (mc.mixerWindow->createComponentSnapshot (mc.mixerWindow->getLocalBounds()), o); }
        }
    }

    /** Drags the Robot Drop track's X clip so it starts at seconds, by the pointer on the canvas. */
    bool dragXTo (double seconds, bool command)
    {
        auto canvases = allById ("arrange.canvas");
        auto* x = edit() ? te::findClipForID (*edit(), dropXId) : nullptr;
        if (canvases.isEmpty() || x == nullptr || mc.arrange == nullptr) return false;
        auto* canvas = canvases.getFirst();
        const auto screen = mc.arrange->getScreenBoundsOfClip (*x);
        if (screen.isEmpty()) { log ("  the X clip is not on screen"); return false; }
        const auto from = canvas->getLocalPoint (nullptr, screen.getCentre()).toFloat();
        const float dx = (float) ((seconds - x->getPosition().getStart().inSeconds()) * mc.view->pixelsPerSecond);
        pointer (*canvas, from, { from.translated (dx * 0.25f, 0.0f), from.translated (dx * 0.75f, 0.0f), from.translated (dx, 0.0f) },
                 command ? juce::ModifierKeys (juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier) : juce::ModifierKeys());
        return true;
    }

    void buildBuild36Steps()
    {
        // a track of our own at the top: A (0 to 6 s) and X (10 to 12 s), the view showing 0 to 16 s
        S ("Build 36: a test track at the top with two clips, the view showing 16 seconds", [this]
           {
               if (! edit()) return;
               transaction ("drop track");
               edit()->ensureNumberOfAudioTracks (tracks().size() + 1);
               auto* t = tracks().getLast();
               t->setName ("Robot Drop");
               dropTrackId = t->itemID;
               t->insertWaveClip ("A", tone, { { 0_tp, te::TimePosition::fromSeconds (6.0) }, {} }, false);
               if (auto x = t->insertWaveClip ("X", drums, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (12.0) }, {} }, false))
                   dropXId = x->itemID;
               tonkori::trackorder::moveToIndex (*edit(), *t, 0);
               edit()->getUndoManager().clearUndoHistory();
               mc.view->tool = tonkori::ui::Tool::grab;
               mc.view->mode = tonkori::ui::EditMode::slip;
               mc.view->viewStart = 0.0;
               mc.view->pixelsPerSecond = 50.0;
               mc.view->scrollY = 0;
               mc.view->setTrackHeight (*t, 110);
               mc.view->changed();
           },
           [this] { return dropTrack() != nullptr && tracks()[0] == dropTrack() && clipsOnDropTrack (0) == 2 ? juce::String() : juce::String ("the test track isn't set up"); }, 700);

        S ("Overwrite on drop: X dragged into A with the pointer splits A around it", [this] { dragXTo (2.0, false); },
           [this]
           {
               const int n = clipsOnDropTrack (0);
               return n == 3 ? juce::String() : juce::String ("clips on the lane: ") + juce::String (n) + " (expected A, X, A)";
           }, 600);
        S ("Overwrite on drop: Undo brings A back whole and X back where it was", [this] { edit()->getUndoManager().undo(); },
           [this]
           {
               auto* x = te::findClipForID (*edit(), dropXId);
               return clipsOnDropTrack (0) == 2 && x != nullptr && std::abs (x->getPosition().getStart().inSeconds() - 10.0) < 1.0e-3
                        ? juce::String() : juce::String ("clips ") + juce::String (clipsOnDropTrack (0));
           }, 500);
        S ("Overwrite on drop: Shift and Command at the release layer X onto a take lane instead", [this] { dragXTo (2.0, true); },
           [this]
           {
               return clipsOnDropTrack (0) == 1 && clipsOnDropTrack (1) == 1 ? juce::String()
                    : "lane 0: " + juce::String (clipsOnDropTrack (0)) + ", lane 1: " + juce::String (clipsOnDropTrack (1));
           }, 600);
        S ("Overwrite on drop: Undo the layer", [this] { edit()->getUndoManager().undo(); mc.view->tool = tonkori::ui::Tool::smart; },
           [this] { return clipsOnDropTrack (0) == 2 && clipsOnDropTrack (1) == 0 ? juce::String() : juce::String ("not undone"); }, 500);

        // click to locate while playing (2.3)
        S ("Click the ruler while playing: playback carries on from there", [this]
           {
               playFrom (12.0);
               auto rulers = allById ("arrange.ruler");
               if (rulers.isEmpty()) return;
               const float x = mc.view->timeToX (te::TimePosition::fromSeconds (4.0));
               pointer (*rulers.getFirst(), { x, (float) tonkori::ui::ArrangeView::rulerBaseHeight - 6.0f });
           },
           [this] { const auto p = pos(); return isPlaying() && p >= 3.9 && p < 5.5 ? juce::String() : "at " + juce::String (p, 2) + (isPlaying() ? "" : ", stopped"); }, 500);
        S ("Click empty timeline while playing: playback carries on from there", [this]
           {
               playFrom (13.0);
               auto canvases = allById ("arrange.canvas");
               auto* t = dropTrack();
               if (canvases.isEmpty() || t == nullptr) return;
               auto headers = allById ("arrange.header");
               juce::Component* h = nullptr;
               for (auto* c : headers) if (trackIdOf (c) == t->itemID.toString()) h = c;
               if (h == nullptr) return;
               const float y = (float) canvases.getFirst()->getLocalPoint (nullptr, h->getScreenBounds().getCentre()).y;
               pointer (*canvases.getFirst(), { mc.view->timeToX (te::TimePosition::fromSeconds (8.0)), y });          // between A and X
           },
           [this] { const auto p = pos(); return isPlaying() && p >= 7.9 && p < 9.5 ? juce::String() : "at " + juce::String (p, 2) + (isPlaying() ? "" : ", stopped"); }, 500);

        // stopped (the case that didn't start where it was clicked): a click, then Play, starts there; with the
        // loop on as well; a click past the loop's end starts at the loop's start
        // (part: how far down the track. On a clip its upper part puts the cursor at the click; its lower part chooses the clip)
        auto clickEmptyAt = [this] (double sec, float part = 0.5f)
        {
            auto canvases = allById ("arrange.canvas");
            auto* t = dropTrack();
            if (canvases.isEmpty() || t == nullptr) return;
            juce::Component* h = nullptr;
            for (auto* c : allById ("arrange.header")) if (trackIdOf (c) == t->itemID.toString()) h = c;
            if (h == nullptr) return;
            const auto row = h->getScreenBounds();
            const float y = (float) canvases.getFirst()->getLocalPoint (nullptr, juce::Point<int> (row.getCentreX(), row.getY() + juce::roundToInt ((float) row.getHeight() * part))).y;
            pointer (*canvases.getFirst(), { mc.view->timeToX (te::TimePosition::fromSeconds (sec)), y });
        };
        // Where Play started, judged two ways, so neither a late check nor a slow start fails a right start:
        // the position read just after Play was pressed, and the position now less the time since Play.
        // (Run 202: "at 12.84" was Play from 11.5, checked 1.3 s after Play. Run 221: 11.50, 1.19 s after Play, the
        // transport not yet moving.) A wrong start still fails both.
        auto playedFrom = [this] (double lo, double hi)
        {
            const auto p = pos();
            const double since = clickPlayAt > 0.0 ? (juce::Time::getMillisecondCounterHiRes() - clickPlayAt) / 1000.0 : 0.0;
            const double byTime = p - since;
            auto near = [lo] (double x) { return x >= lo - 0.1 && x < lo + 0.15; };
            log ("    Play: at " + juce::String (clickPlayPos, 2) + " s just after Play; now " + juce::String (p, 2) + " s, "
                 + juce::String (since, 2) + " s after Play (so from " + juce::String (byTime, 2) + " s by the clock)");
            const bool fromThere = (near (clickPlayPos) || near (byTime)) && p >= lo - 0.1 && p < hi + since;
            return isPlaying() && fromThere ? juce::String()
                 : "started at " + juce::String (clickPlayPos, 2) + " (now " + juce::String (p, 2) + ", " + juce::String (since, 2) + " s after Play)"
                   + (isPlaying() ? "" : ", stopped");
        };
        S ("Stopped: a click in the empty timeline, then Play, plays from there", [this, clickEmptyAt]
           {
               if (edit()) { edit()->getTransport().stop (false, false); edit()->getTransport().looping = false; }
               mc.view->timeSelection.reset();
               // pre-roll would start Play two seconds before the click, as it should: off for these steps (a robot run
               // before this one can have left it on in the settings; that was the one failure seen here, "at 6.53")
               mc.preRollOn = mc.postRollOn = false;
               clickEmptyAt (8.0);
               log ("    after the click: insert marker " + juce::String (mc.insertMarker().inSeconds(), 3) + " s, transport " + juce::String (pos(), 3) + " s, "
                    + (mc.view->timeSelection ? "a time selection" : "no time selection"));
               juce::Timer::callAfterDelay (150, [this] { invoke (Cmd::playStop); clickPlayAt = juce::Time::getMillisecondCounterHiRes(); clickPlayPos = pos(); });
           },
           [playedFrom] { return playedFrom (7.95, 9.2); }, 700);
        S ("Stopped: a click in a clip's upper half, then Play, plays from there", [this, clickEmptyAt]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               mc.view->timeSelection.reset();
               clickEmptyAt (3.0, 0.3f);                                  // inside the clip A (0 to 6 s)
               juce::Timer::callAfterDelay (150, [this] { invoke (Cmd::playStop); clickPlayAt = juce::Time::getMillisecondCounterHiRes(); clickPlayPos = pos(); });
           },
           [playedFrom] { return playedFrom (2.95, 4.2); }, 700);
        // (the owner's rule of 23 Dec: a clip chosen by a click on its body plays from its own start, wherever it was clicked)
        S ("Stopped: a click on a clip's lower half chooses it; Play starts at the clip's own start", [this, clickEmptyAt]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               mc.view->timeSelection.reset();
               clickEmptyAt (3.0, 0.8f);
               juce::Timer::callAfterDelay (150, [this] { invoke (Cmd::playStop); clickPlayAt = juce::Time::getMillisecondCounterHiRes(); clickPlayPos = pos(); });
           },
           [playedFrom] { return playedFrom (0.0, 1.2); }, 700);
        S ("Stopped, pre-roll on: a click, then Play, starts the pre-roll's length before the click", [this, clickEmptyAt]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               mc.view->timeSelection.reset();
               mc.preRollOn = true;
               clickEmptyAt (8.0);
               juce::Timer::callAfterDelay (150, [this] { invoke (Cmd::playStop); clickPlayAt = juce::Time::getMillisecondCounterHiRes(); clickPlayPos = pos(); });
           },
           [this, playedFrom]
           {
               mc.preRollOn = false;
               const double from = juce::jmax (0.0, 8.0 - mc.preRollSeconds);
               return playedFrom (from - 0.05, from + 1.2);
           }, 700);
        S ("Stopped, loop on: a click inside the loop, then Play, plays from there", [this, clickEmptyAt]
           {
               if (edit()) { auto& t = edit()->getTransport(); t.stop (false, false); t.setLoopRange ({ te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (14.0) }); t.looping = true; }
               mc.view->timeSelection.reset();
               clickEmptyAt (11.5, 0.3f);                                 // (upper half: a clip can lie there)
               juce::Timer::callAfterDelay (150, [this] { invoke (Cmd::playStop); clickPlayAt = juce::Time::getMillisecondCounterHiRes(); clickPlayPos = pos(); });
           },
           [playedFrom] { return playedFrom (11.45, 12.7); }, 700);
        S ("Stopped, loop on: a click past the loop's end, then Play, plays from there (the loop shapes the pass, it does not move the start)", [this, clickEmptyAt]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               mc.view->timeSelection.reset();
               clickEmptyAt (15.0);
               juce::Timer::callAfterDelay (150, [this] { invoke (Cmd::playStop); clickPlayAt = juce::Time::getMillisecondCounterHiRes(); clickPlayPos = pos(); });
           },
           [this, playedFrom] { auto r = playedFrom (14.95, 16.2); if (edit()) edit()->getTransport().looping = false; return r; }, 700);

        // Play starts at the selection with a loop on too (it was the loop's start, Build 36's 1.4, until the owner's rule of 23 Dec)
        S ("Loop on: Play starts at the time selection, not at the loop's start or the insert marker", [this]
           {
               auto& tr = edit()->getTransport();
               if (tr.isPlaying()) tr.stop (false, false);
               tr.setLoopRange ({ te::TimePosition::fromSeconds (4.0), te::TimePosition::fromSeconds (6.0) });
               tr.looping = true;
               mc.setInsertMarker (te::TimePosition::fromSeconds (10.0));
               mc.view->timeSelection = te::TimeRange (te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0));
               invoke (Cmd::playStop);
           },
           [this] { const auto p = pos(); return isPlaying() && p >= 1.0 && p < 2.6 ? juce::String() : "at " + juce::String (p, 2) + (isPlaying() ? "" : ", stopped"); }, 500);
        S ("Loop off: Play starts at the insert marker again", [this]
           {
               auto& tr = edit()->getTransport();
               tr.stop (false, false);
               tr.looping = false;
               mc.view->timeSelection.reset();
               mc.setInsertMarker (te::TimePosition::fromSeconds (10.0));
               invoke (Cmd::playStop);
           },
           [this] { const auto p = pos(); return isPlaying() && p >= 7.9 && p < 11.6 ? juce::String() : "at " + juce::String (p, 2) + (isPlaying() ? "" : ", stopped"); }, 500);

        // autosave: written off the interface's thread, a timestamped copy kept, twenty at most (1.5)
        S ("Autosave while playing: a timestamped copy, written in the background, that opens as a session", [this]
           {
               playLooping();
               autosavesBefore = tonkori::safety::rollingAutosaves (current()).size();
               for (int i = 0; i < 22; ++i)            // older ones, so the newest twenty are what stays
               {
                   auto f = tonkori::safety::autosavesFolder (current()).getChildFile (current().getFileNameWithoutExtension() + " 2000-01-01 00-00-" + juce::String (i).paddedLeft ('0', 2) + ".tki");
                   f.getParentDirectory().createDirectory();
                   f.replaceWithText ("<EDIT/>");
                   f.setLastModificationTime (juce::Time (2000, 0, 1, 0, 0, i));
               }
               mc.autosaveNow (false);
           },
           [this]
           {
               auto list = tonkori::safety::rollingAutosaves (current());
               if (list.isEmpty()) return juce::String ("no autosave");
               auto xml = juce::parseXML (list.getFirst());
               if (xml == nullptr || ! xml->hasTagName ("EDIT") || xml->getNumChildElements() == 0) return "the newest autosave isn't a session: " + list.getFirst().getFileName();
               if (list.size() > 20) return "kept " + juce::String (list.size()) + ", more than twenty";
               if (! tonkori::safety::autosaveFor (current()).existsAsFile()) return juce::String ("no (autosave) file");
               return isPlaying() ? juce::String() : juce::String ("playback stopped");
           }, 1500);

        // Cancel on every long job: the progress window's Cancel stops it and leaves nothing behind
        S ("Cancel: Export Audio's render stops, no file is left", [this]
           {
               if (isPlaying()) edit()->getTransport().stop (false, false);
               cancelExport = out.getChildFile ("cancelled mix.wav");
               cancelExport.deleteFile();
               progressCancels = 0;
               cancelProgress = true;
               mc.view->timeSelection = te::TimeRange (0_tp, te::TimePosition::fromSeconds (900.0));
               answer (cancelExport);
               invoke (Cmd::exportAudio);
           },
           [this]
           {
               cancelProgress = false;
               if (progressCancels == 0) return juce::String ("no progress window was cancelled");
               if (cancelExport.existsAsFile()) return juce::String ("the cancelled export left its file");
               if (cancelExport.getSiblingFile ("cancelled mix.float-render.wav").existsAsFile()) return juce::String ("the cancelled export left its float render");
               return mc.statusBar.lastMessage().containsIgnoreCase ("cancelled") ? juce::String() : "status: " + mc.statusBar.lastMessage();
           }, 4000);
        S ("Cancel: Export Stems stops the whole export, no folder is left", [this]
           {
               progressCancels = 0;
               cancelProgress = true;
               mc.view->timeSelection = te::TimeRange (0_tp, te::TimePosition::fromSeconds (900.0));
               cancelStemsParent = out.getChildFile ("cancel stems");
               cancelStemsParent.deleteRecursively();
               cancelStemsParent.createDirectory();
               answer (cancelStemsParent);
               invoke (Cmd::exportStems);
           },
           [this]
           {
               cancelProgress = false;
               if (progressCancels == 0) return juce::String ("no progress window was cancelled");
               const auto left = cancelStemsParent.findChildFiles (juce::File::findFilesAndDirectories, true);
               if (! left.isEmpty()) return "left behind: " + left.getFirst().getFileName();
               return mc.statusBar.lastMessage().containsIgnoreCase ("cancelled") ? juce::String() : "status: " + mc.statusBar.lastMessage();
           }, 4000);
        S ("Cancel: an import's rate conversion stops the import, nothing is placed", [this]
           {
               progressCancels = 0;
               clipsBeforeImport = clips().size();
               cancelProgress = true;
               mc.importFiles ({ hiRate.getFullPathName() });
           },
           [this]
           {
               cancelProgress = false;
               if (progressCancels == 0) return juce::String ("no progress window was cancelled");
               if (clips().size() != clipsBeforeImport) return juce::String ("a clip was placed");
               for (auto& f : mc.getSessionAudioFolder().findChildFiles (juce::File::findFiles, false, "robot 96k*"))
                   return "left behind: " + f.getFileName();
               return mc.statusBar.lastMessage().containsIgnoreCase ("cancelled") ? juce::String() : "status: " + mc.statusBar.lastMessage();
           }, 3000);
        S ("Cancel: after the cancels, export and import still work", [this] { mc.view->timeSelection.reset(); },
           [this] { return edit() != nullptr ? juce::String() : juce::String ("no session"); }, 300);

        // follow pauses on a manual view change and comes back with Play (1.2)
        S ("Follow: a scroll while playing pauses it", [this] { mc.view->follow = true; playLooping(); mc.view->userMovedView(); },
           [this] { return ! mc.view->isFollowing() ? juce::String() : juce::String ("still following"); }, 300);
        S ("Follow: Stop", [this] { invoke (Cmd::playStop); }, [this] { return isPlaying() ? juce::String ("still playing") : juce::String(); }, 300);
        S ("Follow: Play resumes it", [this] { invoke (Cmd::playStop); },
           [this] { return mc.view->isFollowing() && isPlaying() ? juce::String() : juce::String ("not following or not playing"); }, 500);

        // inserts on the track header and the mixer strip: the control that opens a window closes it
        S ("Track header: a plug-in shows as a chip on a tall track", [this]
           {
               collectPluginChoices();
               auto* t = dropTrack();
               if (t == nullptr || pluginChoices.empty()) return;
               transaction ("chip plug-in");
               chipPlugin = createPlugin (pluginChoices.front());
               if (chipPlugin != nullptr) t->pluginList.insertPlugin (chipPlugin, tonkori::ui::insertIndexFor (*t), nullptr);
           },
           [this] { return slotFor (chipPlugin.get(), true) != nullptr ? juce::String() : juce::String ("no chip"); }, 700);
        S ("Track header chip: a click opens the plug-in's window", [this] { if (auto* c = slotFor (chipPlugin.get(), true)) c->click (false); },
           [this] { return chipPlugin != nullptr && tonkori::ui::pluginWindowShowing (*chipPlugin) ? juce::String() : juce::String ("no window"); }, 700);
        S ("Track header chip: the same click closes it", [this] { if (auto* c = slotFor (chipPlugin.get(), true)) c->click (false); },
           [this] { return chipPlugin != nullptr && ! tonkori::ui::pluginWindowShowing (*chipPlugin) ? juce::String() : juce::String ("still open"); }, 500);
        S ("Track header chip: its dot bypasses, and again enables", [this]
           {
               // Build 71: one bypass per plug-in, a Tonkori effect's own Bypass (it stays on the graph), read as the
               // console and the menus read it
               if (auto* c = slotFor (chipPlugin.get(), true)) c->click (true);
               bypassSeen = chipPlugin != nullptr && tonkori::bypass::isBypassed (*chipPlugin);
               if (auto* c = slotFor (chipPlugin.get(), true)) c->click (true);
           },
           [this] { return bypassSeen && ! tonkori::bypass::isBypassed (*chipPlugin) ? juce::String() : juce::String ("bypass didn't toggle"); }, 400);
        S ("Mixer insert slot: the plug-in is on its strip", [this] { mixerAsItComes (true); },
           [this]
           {
               if (slotFor (chipPlugin.get(), false) != nullptr) return juce::String();
               // what there is instead, to say why
               int onTrack = 0, showing = 0;
               if (auto* t = dropTrack()) for (auto* p : t->pluginList) onTrack += tonkori::power::isUserPlugin (p) ? 1 : 0;
               juce::Array<tonkori::ui::InsertSlot*> all;
               auto& desktop = juce::Desktop::getInstance();
               for (int i = 0; i < desktop.getNumComponents(); ++i) collectSlots (desktop.getComponent (i), all);
               for (auto* sl : all) showing += sl->isChip() ? 0 : 1;
               return "no slot (" + juce::String (onTrack) + " plug-ins on its track; " + juce::String (showing) + " mixer slots showing; " + mixerWhere() + ")";
           }, 600);
        S ("Mixer insert slot: a click opens the window", [this] { if (auto* sl = slotFor (chipPlugin.get(), false)) sl->click (false); },
           [this] { return tonkori::ui::pluginWindowShowing (*chipPlugin) ? juce::String() : juce::String ("no window"); }, 600);
        S ("Mixer insert slot: the same click closes it", [this] { if (auto* sl = slotFor (chipPlugin.get(), false)) sl->click (false); },
           [this] { return ! tonkori::ui::pluginWindowShowing (*chipPlugin) ? juce::String() : juce::String ("still open"); }, 500);
        S ("Track header: a short track shows one FX button instead", [this] { if (auto* t = dropTrack()) { mc.view->setTrackHeight (*t, 56); mc.view->changed(); } },
           [this]
           {
               for (auto* c : allById ("header.fx"))
                   if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText() == "FX 1") return juce::String();
               return juce::String ("no FX 1 button");
           }, 700);

        // reorder by dragging (2.4): the arrangement's header, then the mixer's strip, each undoable
        S ("Drag a track header down two places while playing: both views follow", [this]
           {
               playLooping();
               orderBefore = editOrder();
               auto headers = allById ("arrange.header");
               if (headers.size() < 3) { log ("  only " + juce::String (headers.size()) + " tracks"); return; }
               auto* first = headers[0];
               const auto target = headers[2]->getScreenBounds().getBottom() - 3;
               const auto from = juce::Point<float> (60.0f, first->getHeight() * 0.4f);
               const float dy = (float) (target - first->getScreenY()) - from.y;
               pointer (*first, from, { from.translated (0.0f, 10.0f), from.translated (0.0f, dy) });
           },
           [this]
           {
               if (editOrder() == orderBefore) return juce::String ("the order didn't change");
               if (tracks().indexOf (dropTrack()) != 2) return "the track is at " + juce::String (tracks().indexOf (dropTrack()) + 1);
               if (shownOrder ("mixer.strip") != editOrder()) return juce::String ("the mixer shows another order");
               return shownOrder ("arrange.header") == editOrder() ? juce::String() : juce::String ("the arrangement shows another order");
           }, 700);
        S ("Undo the header drag: every track back, in both views", [this] { edit()->getUndoManager().undo(); },
           [this] { return editOrder() == orderBefore && shownOrder ("mixer.strip") == orderBefore ? juce::String() : juce::String ("not restored"); }, 700);
        S ("Drag a mixer strip right two places: both views follow", [this]
           {
               auto stripsNow = allById ("mixer.strip");
               if (stripsNow.size() < 3) return;
               auto* first = stripsNow[0];
               const auto target = stripsNow[2]->getScreenBounds().getRight() - 3;
               const auto from = juce::Point<float> (first->getWidth() * 0.5f, first->getHeight() - 30.0f);
               const float dx = (float) (target - first->getScreenX()) - from.x;
               pointer (*first, from, { from.translated (12.0f, 0.0f), from.translated (dx, 0.0f) });
           },
           [this]
           {
               if (tracks().indexOf (dropTrack()) != 2) return "the track is at " + juce::String (tracks().indexOf (dropTrack()) + 1);
               return shownOrder ("arrange.header") == editOrder() && shownOrder ("mixer.strip") == editOrder() ? juce::String() : juce::String ("a view shows another order");
           }, 700);
        S ("Undo the strip drag", [this] { edit()->getUndoManager().undo(); },
           [this] { return editOrder() == orderBefore ? juce::String() : juce::String ("not restored"); }, 600);

        // the window title (2.2)
        S ("Title: the session's name, marked Edited after a change", [this]
           {
               transaction ("rename");
               if (auto* t = dropTrack()) t->setName ("Robot Drop 2");
               mc.updateWindowTitle();
           },
           [this]
           {
               auto* w = mc.findParentComponentOfClass<juce::DocumentWindow>();
               if (w == nullptr) return juce::String ("no window");
               log ("  title: " + w->getName());
               return w->getName().startsWith (current().getFileNameWithoutExtension()) && w->getName().endsWith ("Edited") ? juce::String() : "title " + w->getName();
           }, 400);
        S ("Title: Save clears Edited", [this] { invoke (Cmd::save); mc.updateWindowTitle(); },
           [this]
           {
               auto* w = mc.findParentComponentOfClass<juce::DocumentWindow>();
               return w != nullptr && w->getName() == current().getFileNameWithoutExtension() ? juce::String() : "title " + (w ? w->getName() : juce::String());
           }, 800);

        // Rename (Option+R): the field has the keyboard and its text is selected
        S ("Rename: the name field takes the keyboard with its text selected", [this]
           {
               if (auto* t = dropTrack()) mc.selectionManager.selectOnly (t);
               renameField = "no dialog";
               invoke (Cmd::rename);
               juce::Timer::callAfterDelay (150, [this]
               {
                   auto* mcm = juce::ModalComponentManager::getInstance();
                   auto* aw = mcm->getNumModalComponents() > 0 ? dynamic_cast<juce::AlertWindow*> (mcm->getModalComponent (0)) : nullptr;
                   auto* ed = aw != nullptr ? aw->getTextEditor ("name") : nullptr;
                   if (ed == nullptr) return;
                   const bool all = ed->getHighlightedRegion().getLength() == ed->getText().length() && ed->getText().isNotEmpty();
                   // a window can only take the keyboard while its app is in front: a robot started
                   // from a script on a build machine may run in the background
                   const bool canFocus = juce::Process::isForegroundProcess();
                   if (! canFocus) log ("  the app is in the background here: only the selection is checked");
                   renameField = (ed->hasKeyboardFocus (true) || ! canFocus) && all ? juce::String()
                               : juce::String ("focused ") + (ed->hasKeyboardFocus (true) ? "yes" : "no") + ", selected " + (all ? "all" : "not all");
               });
           },
           [this] { return renameField; }, 900);

        // reading: every text size, interface zoom and material, while playing with the Mixer open
        S ("Text size: the largest, while playing with the Mixer open", [this]
           {
               playLooping();
               textBefore = mc.getTextSizeStep();
               for (int i = 0; i < 4; ++i) invoke (Cmd::textLarger);
           },
           [this]
           {
               screenshot ("text-largest");
               return tonkori::ui::textScale >= 1.39f && isPlaying() ? juce::String() : "scale " + juce::String (tonkori::ui::textScale, 2);
           }, 1200);
        S ("Text size: the smallest", [this] { for (int i = 0; i < 4; ++i) invoke (Cmd::textSmaller); },
           [this] { screenshot ("text-smallest"); return tonkori::ui::textScale <= 1.01f ? juce::String() : "scale " + juce::String (tonkori::ui::textScale, 2); }, 1200);
        S ("Text size: back as it was", [this] { mc.setTextSizeStep (textBefore); },
           [this] { screenshot ("text-default"); return mc.getTextSizeStep() == textBefore ? juce::String() : juce::String ("not restored"); }, 1000);
        S ("Interface zoom: the largest step, then back", [this] { zoomBefore = mc.getZoomStep(); mc.setZoomStep (3); },
           [this] { screenshot ("zoom-largest"); const bool ok = mc.getZoomStep() == 3; mc.setZoomStep (zoomBefore); return ok ? juce::String() : juce::String ("zoom didn't change"); }, 1200);
        for (int m = 0; m < 3; ++m)
            S ("Material: " + juce::String (m == 0 ? "off" : (m == 1 ? "subtle" : "present")), [this, m] { if (m == 0) materialBefore = mc.getMaterialStep(); mc.setMaterialStep (m); },
               [this, m]
               {
                   screenshot ("material-" + juce::String (m == 0 ? "off" : (m == 1 ? "subtle" : "present")));
                   const bool ok = mc.getMaterialStep() == m;
                   if (m == 2) mc.setMaterialStep (materialBefore);
                   return ok ? juce::String() : juce::String ("didn't change");
               }, 900);

        // tool windows: the command that opens one closes it
        for (auto id : { Cmd::meterBridge, Cmd::takeLog, Cmd::settings })
        {
            const juce::String name (findCommand (id) != nullptr ? findCommand (id)->name : "?");
            S ("Tool window: " + name + " opens", [this, id] { invoke (id); },
               [this, id] { return toolWindowShowing (id) ? juce::String() : juce::String ("not open"); }, 700);
            S ("Tool window: " + name + ", the same command closes it", [this, id] { invoke (id); },
               [this, id] { return ! toolWindowShowing (id) ? juce::String() : juce::String ("still open"); }, 500);
        }

        S ("Build 36: the test track goes", [this]
           {
               closePluginEditors();
               if (auto* t = dropTrack()) { transaction ("remove drop track"); edit()->deleteTrack (t); }
               chipPlugin = nullptr;
           },
           [this] { return dropTrack() == nullptr ? juce::String() : juce::String ("still there"); }, 600);
    }

    //==============================================================================
    // "--robot shots": a small, mixed session with the mixer open, photographed in a dark and a
    // light scheme (the mixer floating, then docked). For looking at the design; a minute's run.
    void buildShotsScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Shots")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Shots") ? juce::String() : juce::String ("no session"); }, 1000);
        S ("Six tracks and a bus, with clips, inserts and sends", [this]
           {
               namespace rt = tonkori::routing;
               transaction ("shots");
               edit()->ensureNumberOfAudioTracks (6);
               const char* names[] { "Lead Vocal", "Guitar", "Bass", "Drums", "Keys", "Room" };
               const double starts[] { 0.5, 0.0, 1.0, 0.0, 2.0, 0.0 }, lens[] { 5.0, 3.5, 4.5, 6.0, 3.0, 6.0 };
               const float levels[] { -3.0f, -8.5f, -6.0f, -2.0f, -11.0f, -18.0f }, pans[] { 0.0f, -0.45f, 0.0f, 0.1f, 0.5f, -0.2f };
               collectPluginChoices();
               auto all = tracks();
               for (int i = 0; i < 6 && i < all.size(); ++i)
               {
                   auto* t = all[i];
                   t->setName (names[i]);
                   t->insertWaveClip (names[i], i == 3 ? drums : (i == 2 ? mono : tone),
                                      { { te::TimePosition::fromSeconds (starts[i]), te::TimePosition::fromSeconds (starts[i] + lens[i]) }, {} }, false);
                   if (i == 1) t->insertWaveClip ("Guitar dbl", tone, { { te::TimePosition::fromSeconds (4.2), te::TimePosition::fromSeconds (6.0) }, {} }, false);
                   if (auto* vp = t->getVolumePlugin()) { vp->setVolumeDb (levels[i]); vp->setPan (pans[i]); }
                   const int inserts = i == 0 ? 3 : (i == 3 ? 2 : (i == 5 ? 0 : 1));
                   for (int k = 0; k < inserts && k < (int) pluginChoices.size(); ++k)
                       if (auto pl = createPlugin (pluginChoices[(size_t) ((i + k * 3) % juce::jmin (9, (int) pluginChoices.size()))]))
                           t->pluginList.insertPlugin (pl, tonkori::ui::insertIndexFor (*t), nullptr);
               }
               if (auto* bus = rt::createBus (*edit(), "Reverb"))
               {
                   juce::ignoreUnused (bus);
                   const int b = rt::busNumberOf (*bus);
                   rt::addSend (*all[0], b, false, -9.0f);
                   rt::addSend (*all[3], b, false, -14.0f);
                   rt::addSend (*all[4], b, true, -6.0f);
               }
               if (auto* p0 = all[0]->pluginList[1]) p0->setEnabled (false);          // one bypassed insert
               all[5]->setMute (true);
               mc.selectionManager.selectOnly (all[1]);
               for (auto* t : tracks()) mc.view->setTrackHeight (*t, t == all[0] ? 104 : 70);
               mc.view->viewStart = 0.0;
               mc.view->pixelsPerSecond = 110.0;
               mc.view->changed();
           },
           [this] { return tracks().size() >= 7 ? juce::String() : "tracks: " + juce::String (tracks().size()); }, 900);
        S ("Play; the mixer floating at a good size", [this]
           {
               playLooping();
               themeBefore = mc.getTheme();
               mc.props().setValue ("tkMixerDocked", false);
               if (mc.view && ! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
               if (mc.mixerWindow != nullptr) mc.mixerWindow->setSize (1400, 980);          // the desk (Build 67) at a studio size
           },
           [this] { return mc.mixerWindow != nullptr ? juce::String() : juce::String ("no mixer window"); }, 1800);
        for (auto* scheme : { "Ink", "Paper", "Slate", "Concrete" })
            S (juce::String ("Photograph: ") + scheme, [this, scheme] { mc.setTheme (scheme); },
               [this, scheme] { screenshot (juce::String ("shot-") + juce::String (scheme).toLowerCase()); return juce::String(); }, 1300);
        S ("Photograph: Ink, flat (as build 39)", [this] { mc.setTheme ("Ink"); reliefBefore = tonkori::ui::relief::amount(); tonkori::ui::relief::amount() = 0.0f; mc.rebuildInterface(); },
           [this] { screenshot ("shot-ink-flat"); tonkori::ui::relief::amount() = reliefBefore; mc.rebuildInterface(); return juce::String(); }, 1300);
        S ("Photograph: the mixer docked", [this] { invoke (Cmd::dockMixer); },
           [this] { screenshot ("shot-ink-docked"); return juce::String(); }, 1300);
        buildConsoleSteps();
        buildWindowShots();
        S ("Theme back; close", [this] { mc.setTheme (themeBefore); invoke (Cmd::save); },
           [this] { return juce::String(); }, 800);
    }
    float reliefBefore = 1.0f;

    /** The Classic Console: on, its modules preloaded and switched out; one switched in and turned; one swapped and undone; off. */
    int textStepBefore = 1;

    /** Every long strip's modules with all their knobs shown, inside the strip; the strips as tall as they need, the
        mixer scrolling to them when it is shorter. Empty when so. */
    juce::String classicKnobsProblem()
    {
        if (mc.mixer == nullptr || ! mc.view->consoleView) return "the Classic Console is not on";
        juce::Array<juce::Component*> knobs;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            if (c.getComponentID().startsWith ("console.knob.")) knobs.add (&c);
            for (auto* ch : c.getChildren()) walk (*ch);
        };
        walk (*mc.mixer);
        std::map<juce::Component*, int> perModule;
        juce::StringArray wrong;
        for (auto* k : knobs)
        {
            auto* module = k->getParentComponent();
            auto* strip = module != nullptr ? module->getParentComponent() : nullptr;
            if (strip == nullptr) continue;
            const bool whole = k->isVisible() && module->isVisible() && module->getLocalBounds().contains (k->getBounds())
                               && strip->getLocalBounds().contains (module->getBounds());
            if (whole) ++perModule[module];
            else if (wrong.size() < 4) wrong.add (k->getComponentID() + (k->isVisible() ? " cut off" : " hidden"));
        }
        const int tracksShown = tracks().size();
        int modulesWithKnobs = 0;
        for (auto& [m, n] : perModule) if (n >= 4) ++modulesWithKnobs;
        juce::Viewport* port = nullptr;
        for (auto* c : mc.mixer->getChildren()) if (auto* v = dynamic_cast<juce::Viewport*> (c); v != nullptr && v->isVisible()) port = v;
        const int contentH = port != nullptr && port->getViewedComponent() != nullptr ? port->getViewedComponent()->getHeight() : 0;
        if (port == nullptr) return juce::String ("no strips");
        if (contentH < mc.mixer->consoleHeightNeeded() - 9) wrong.add ("strips " + juce::String (contentH) + " tall, they need " + juce::String (mc.mixer->consoleHeightNeeded()));
        if (contentH > port->getHeight() && ! port->isVerticalScrollBarShown()) wrong.add ("the strips are taller than the mixer and nothing scrolls");
        if (modulesWithKnobs < 2 * tracksShown) wrong.add (juce::String (modulesWithKnobs) + " of " + juce::String (2 * tracksShown) + " modules show their knobs");
        return wrong.isEmpty() ? juce::String()
                               : "mixer " + juce::String (mc.mixer->getHeight()) + " tall: " + wrong.joinIntoString ("; ");
    }

    juce::Component* consoleModule (te::AudioTrack* t, const char* which)
    {
        if (t == nullptr) return nullptr;
        for (auto* c : allById (which)) if (c->getProperties()["track"].toString() == t->itemID.toString() && c->isShowing()) return c;
        return nullptr;
    }
    juce::String moduleId (te::AudioTrack* t, tonkori::console::Slot s)
    {
        auto* p = t != nullptr ? tonkori::console::moduleOf (*t, s) : nullptr;
        return p != nullptr ? tonkori::console::processorIdOf (*p) : juce::String ("none");
    }
    void buildConsoleSteps()
    {
        namespace cs = tonkori::console;
        S ("Classic Console: on; every channel gets an EQ and a dynamics module at the head of its chain, switched out", [this]
           {
               mc.setTheme ("Ink");
               mc.props().setValue ("tkMixerDocked", false);            // floating, as tall as the screen lets it be
               mc.placeMixer();
               if (mc.view->consoleView) invoke (Cmd::classicConsole);   // left on by an earlier run: off first, so turning it on sizes the window
               invoke (Cmd::classicConsole);
           },
           [this]
           {
               juce::StringArray wrong;
               for (auto* t : tracks())
               {
                   auto* eq = cs::moduleOf (*t, cs::Slot::eq);
                   auto* dyn = cs::moduleOf (*t, cs::Slot::dyn);
                   if (eq == nullptr || dyn == nullptr || eq->isEnabled() || dyn->isEnabled() || t->pluginList.indexOf (eq) != 0 || t->pluginList.indexOf (dyn) != 1)
                       wrong.add (t->getName());
               }
               return wrong.isEmpty() && consoleModule (tracks().getFirst(), "console.eq") != nullptr ? juce::String() : "not as asked on: " + wrong.joinIntoString (", ");
           }, 1500);
        S ("Photograph: the Classic Console, Ink", [] {}, [this] { screenshot ("console-ink"); return juce::String(); }, 600);
        // The owner, 14 Dec: the Classic Console showed its strips "without the long channels exposing the knobs". A
        // short mixer (docked, or a short window, or a larger text size) folded each module to its header. Now the long
        // strips keep their full height and the mixer scrolls; the knobs always show.
        S ("Classic Console, docked and short: every channel's EQ and dynamics knobs show, the strips scroll", [this]
           {
               mc.props().setValue ("tkMixerDocked", true);
               mc.placeMixer();
           },
           [this] { return classicKnobsProblem(); }, 1200);
        S ("Classic Console, docked, at Window > Text Size > Largest: the knobs still show", [this]
           {
               textStepBefore = tonkori::ui::textScaleStep();
               mc.setTextSizeStep (3);
           },
           [this] { return classicKnobsProblem(); }, 1200);
        S ("Classic Console floating again: its window as tall as the long strips need, or the screen", [this]
           {
               mc.setTextSizeStep (textStepBefore);
               mc.props().setValue ("tkMixerDocked", false);
               mc.placeMixer();
               invoke (Cmd::classicConsole);              // off, and on again: turning it on sizes the window
               invoke (Cmd::classicConsole);
           },
           [this]
           {
               if (mc.mixerWindow == nullptr) return juce::String ("no mixer window");
               const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
               const int screen = d != nullptr ? juce::roundToInt (d->userBounds.getHeight()) - 60 : 900;
               const int want = juce::jmin (screen, mc.mixer->consoleHeightNeeded());
               const int got = mc.mixerWindow->getContentComponent() != nullptr ? mc.mixerWindow->getContentComponent()->getHeight() : 0;
               if (got + 2 < want) return "the mixer is " + juce::String (got) + " tall, the strips want " + juce::String (want);
               return classicKnobsProblem();
           }, 1500);
        S ("Classic Console: the Lead Vocal's EQ switched in, and its HF knob turned to +6 dB", [this]
           {
               auto* m = consoleModule (tracks().getFirst(), "console.eq");
               if (m == nullptr) return;
               tonkori::ui::toggleModule (*m);
               // the knob turns the parameter's normalised value: +6 dB on the Desk EQ's -15..+15 dB range
               auto* plug = cs::moduleOf (*tracks().getFirst(), cs::Slot::eq);
               auto* ext = dynamic_cast<te::ExternalPlugin*> (plug);
               float to = 0.7f;
               if (auto* inst = ext != nullptr ? ext->getAudioPluginInstance() : nullptr)
                   for (auto* prm : inst->getParameters())
                       if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() == "hfGain") to = rp->convertTo0to1 (6.0f);
               for (auto* c : allById ("console.knob.hfGain"))
                   if (m->isParentOf (c)) if (auto* k = dynamic_cast<juce::Slider*> (c)) k->setValue (to, juce::sendNotificationSync);
           },
           [this]
           {
               auto* p = cs::moduleOf (*tracks().getFirst(), cs::Slot::eq);
               auto* ext = dynamic_cast<te::ExternalPlugin*> (p);
               auto* inst = ext != nullptr ? ext->getAudioPluginInstance() : nullptr;
               float hf = -99.0f;
               if (inst != nullptr) for (auto* prm : inst->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() == "hfGain") hf = rp->convertFrom0to1 (rp->getValue());
               return p != nullptr && p->isEnabled() && std::abs (hf - 6.0f) < 0.05f ? juce::String() : "in " + juce::String (p != nullptr && p->isEnabled() ? "yes" : "no") + ", HF " + juce::String (hf, 2);
           }, 900);
        S ("Classic Console: the Lead Vocal's dynamics slot given the Opto Leveler, in the same place and still switched out", [this]
           {
               if (auto* m = consoleModule (tracks().getFirst(), "console.dyn")) tonkori::ui::chooseForModule (*m, "dyn.opto");
           },
           [this]
           {
               auto* t = tracks().getFirst();
               auto* p = cs::moduleOf (*t, cs::Slot::dyn);
               return moduleId (t, cs::Slot::dyn) == "dyn.opto" && t->pluginList.indexOf (p) == 1 && ! p->isEnabled() ? juce::String() : "the slot holds " + moduleId (t, cs::Slot::dyn);
           }, 900);
        S ("Photograph: the Classic Console, Paper", [this] { mc.setTheme ("Paper"); }, [this] { screenshot ("console-paper"); return juce::String(); }, 1300);
        S ("Classic Console: one Undo puts the Desk Dynamics back", [this] { invoke (Cmd::undo); },
           [this] { return moduleId (tracks().getFirst(), cs::Slot::dyn) == "strip.deskDyn" ? juce::String() : "the slot holds " + moduleId (tracks().getFirst(), cs::Slot::dyn); }, 900);
        S ("Classic Console: off; the mixer has its usual strips, and the modules stay on as inserts", [this] { mc.setTheme ("Ink"); invoke (Cmd::classicConsole); },
           [this]
           {
               return ! mc.view->consoleView && consoleModule (tracks().getFirst(), "console.eq") == nullptr && moduleId (tracks().getFirst(), cs::Slot::eq) == "strip.deskEq"
                          ? juce::String() : juce::String ("still a console, or the modules went");
           }, 1200);
    }

    /** One window's content as a picture (window-<name>.png in the run's folder). */
    void windowShot (const juce::String& name, juce::Component* w)
    {
        if (w == nullptr) { log ("    no window for " + name); return; }
        juce::FileOutputStream o (opt.dir.getChildFile ("window-" + name + ".png"));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), o); }
    }

    /** Every tool window, opened on the shots session and photographed in Ink and in Paper. */
    void buildWindowShots()
    {
        S ("Windows: a MIDI clip with a phrase in it, two markers", [this]
           {
               transaction ("window shots");
               edit()->ensureNumberOfAudioTracks (tracks().size() + 1);
               auto* t = tracks().getLast();
               t->setName ("Piano");
               if (auto m = t->insertMIDIClip ("Phrase", { 0_tp, te::TimePosition::fromSeconds (8.0) }, nullptr))
               {
                   const int pitches[] { 60, 64, 67, 72, 71, 67, 64, 62, 60, 65, 69, 72, 74, 72, 69, 65 };
                   for (int i = 0; i < 16; ++i)
                       m->getSequence().addNote (pitches[i], te::BeatPosition::fromBeats (i * 0.5), te::BeatDuration::fromBeats (i % 4 == 3 ? 0.25 : 0.5), 60 + (i * 7) % 60, 0, &edit()->getUndoManager());
                   m->getSequence().addNote (48, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (4.0), 80, 0, &edit()->getUndoManager());
                   m->getSequence().addNote (53, te::BeatPosition::fromBeats (4.0), te::BeatDuration::fromBeats (4.0), 80, 0, &edit()->getUndoManager());
                   shotMidiClip = m->itemID;
               }
               edit()->getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (1.0), te::TimeDuration::fromSeconds (0.5), nullptr);
               edit()->getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (4.0), te::TimeDuration::fromSeconds (0.5), nullptr);
           },
           [this] { return edit() != nullptr && te::findClipForID (*edit(), shotMidiClip) != nullptr ? juce::String() : juce::String ("no MIDI clip"); }, 700);
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            S (juce::String ("Windows, ") + scheme + ": the Meter Bridge", [this, scheme]
               {
                   mc.setTheme (scheme);
                   mc.meterBridgeWindow = nullptr;
                   mc.showMeterBridge();
               },
               [this, tag] { windowShot ("meter-bridge-" + tag, mc.meterBridgeWindow.get()); return mc.meterBridgeWindow != nullptr ? juce::String() : juce::String ("not open"); }, 1500);
            S (juce::String ("Windows, ") + scheme + ": the MIDI editor", [this]
               {
                   mc.closeMidiEditor();
                   if (auto* m = dynamic_cast<te::MidiClip*> (te::findClipForID (*edit(), shotMidiClip))) mc.openMidiEditor (*m, 0);
               },
               [this, tag] { windowShot ("midi-editor-" + tag, mc.currentMidiEditor()); return mc.midiEditorShowing() ? juce::String() : juce::String ("not open"); }, 1200);
            S (juce::String ("Windows, ") + scheme + ": Loudness, Markers, Power, Assistant, Take Log", [this]
               {
                   mc.loudnessWindow = nullptr; mc.markerWindow = nullptr; mc.powerWindow = nullptr; mc.assistantWindow = nullptr; mc.takeLogWindow = nullptr;
                   mc.showLoudness(); mc.showMarkerList(); mc.showPowerWindow(); mc.showAssistantWindow(); mc.showTakeLog();
               },
               [this, tag]
               {
                   windowShot ("loudness-" + tag, mc.loudnessWindow.get());
                   windowShot ("markers-" + tag, mc.markerWindow.get());
                   windowShot ("power-" + tag, mc.powerWindow.get());
                   windowShot ("assistant-" + tag, mc.assistantWindow.get());
                   windowShot ("take-log-" + tag, mc.takeLogWindow.get());
                   return mc.loudnessWindow != nullptr && mc.markerWindow != nullptr && mc.powerWindow != nullptr && mc.assistantWindow != nullptr && mc.takeLogWindow != nullptr
                              ? juce::String() : juce::String ("a window did not open");
               }, 1800);
            S (juce::String ("Windows, ") + scheme + ": closed again", [this]
               {
                   mc.meterBridgeWindow = nullptr; mc.closeMidiEditor();
                   mc.loudnessWindow = nullptr; mc.markerWindow = nullptr; mc.powerWindow = nullptr; mc.assistantWindow = nullptr; mc.takeLogWindow = nullptr;
               },
               [] { return juce::String(); }, 300);
        }
       #include "RobotLapidary.inc"
       #include "RobotSquilla.inc"
       #include "RobotMilnesium.inc"
       #include "RobotPallium.inc"
       #include "RobotMesonych.inc"
       #include "RobotSepia.inc"
       #include "RobotPompilius.inc"
       #include "RobotEledone.inc"
       #include "RobotBenthos.inc"
       #include "RobotMachines.inc"
    }
    te::EditItemID shotMidiClip;

    //==============================================================================
    // Build 37: power (freeze, buffer modes, CPU per plug-in, the Power window)
    te::EditItemID freezeTrackId;
    te::Plugin::Ptr freezePlugin;
    te::AudioTrack* freezeTrack() { return edit() ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit(), freezeTrackId)) : nullptr; }
    bool frozenNow() { auto* t = freezeTrack(); return t != nullptr && tonkori::power::isFrozen (*t); }

    //==============================================================================
    // AI: the Assistant window against a scripted Claude (no network, no keychain)
    juce::CriticalSection aiLock;
    std::vector<tonkori::ai::Response> aiScript;
    juce::StringArray aiBodies;
    float aiFaderBefore = 0.0f;
    juce::String aiUndoWas;

    tonkori::ui::AssistantPanel* assistant() const
    {
        return mc.assistantWindow != nullptr ? dynamic_cast<tonkori::ui::AssistantPanel*> (mc.assistantWindow->getContentComponent()) : nullptr;
    }
    static tonkori::ai::Response aiAnswer (const juce::String& content, const char* stop)
    {
        return { 200, "{\"id\":\"msg_r\",\"type\":\"message\",\"role\":\"assistant\",\"model\":\"m\",\"content\":" + content + ",\"stop_reason\":\"" + stop
                          + "\",\"usage\":{\"input_tokens\":1,\"output_tokens\":1}}", {} };
    }
    static tonkori::ai::Response aiWords (const juce::String& text) { return aiAnswer ("[{\"type\":\"text\",\"text\":\"" + text + "\"}]", "end_turn"); }
    static tonkori::ai::Response aiFader (double db)
    {
        return aiAnswer ("[{\"type\":\"tool_use\",\"id\":\"toolu_r\",\"name\":\"set_track\",\"input\":{\"track\":1,\"fader_db\":" + juce::String (db, 1) + "}}]", "tool_use");
    }
    void aiPlay (std::vector<tonkori::ai::Response> script) { const juce::ScopedLock sl (aiLock); aiScript = std::move (script); aiBodies.clear(); }
    int aiSent() { const juce::ScopedLock sl (aiLock); return aiBodies.size(); }
    float aiFader() { auto* vp = tracks().isEmpty() ? nullptr : tracks().getFirst()->getVolumePlugin(); return vp != nullptr ? vp->getVolumeDb() : 0.0f; }

    juce::int64 firstExportSize = 0;
    int aiClipsBefore = 0;
    double aiCutAt = 0.0;
    juce::String aiCutPlan;
    juce::File exportsFolder() { return mc.getSessionsFolder().getParentDirectory().getChildFile ("Exports"); }
    int masterBefore = 0;
    int masterInserts() { return edit() != nullptr ? tonkori::ai::daw::inserts (edit()->getMasterPluginList()).size() : -1; }

    /** The Assistant steps on their own (a short run): a session with two tracks and audio, then the steps. */
    void buildAssistantScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Assistant")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Assistant") ? juce::String() : juce::String ("no session"); }, 1000);
        S ("Two tracks with audio", [this]
           {
               transaction ("assistant");
               edit()->ensureNumberOfAudioTracks (2);
               auto all = tracks();
               all[0]->setName ("Lead Vocal"); all[1]->setName ("Bass");
               all[0]->insertWaveClip ("Vox", tone, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, {} }, false);
               all[1]->insertWaveClip ("Bass", mono, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, {} }, false);
           },
           [this] { return tracks().size() >= 2 ? juce::String() : juce::String ("no tracks"); }, 600);
        if (juce::SystemStats::getEnvironmentVariable ("TONKORI_ROBOT_WITH_POWER", {}).isNotEmpty()) buildPowerSteps();
        buildAssistantSteps();
        buildToolUndoSteps();
        buildSilenceSteps();
    }

    //==============================================================================
    // Remove Silence on a clip of sixteen drum hits with 200 ms of nothing between them
    te::EditItemID silenceTrackId;
    te::AudioTrack* silenceTrack() { return edit() != nullptr ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit(), silenceTrackId)) : nullptr; }

    void buildSilenceSteps()
    {
        S ("Remove Silence: a clip of drum hits, selected", [this]
           {
               transaction ("silence track");
               edit()->ensureNumberOfAudioTracks (tracks().size() + 1);
               auto* t = tracks().getLast();
               t->setName ("Robot Silence");
               silenceTrackId = t->itemID;
               if (auto c = t->insertWaveClip ("Hits", drums, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, {} }, false)) mc.selectionManager.selectOnly (c.get());
           },
           [this] { auto* t = silenceTrack(); return t != nullptr && t->getClips().size() == 1 ? juce::String() : juce::String ("no clip"); }, 600);
        S ("Remove Silence cuts it into its sixteen hits, behind a progress window", [this]
           {
               tonkori::silence::Options o; o.thresholdDb = -45; o.minSilenceMs = 100; o.prePadMs = 5; o.postPadMs = 20; o.fadeMs = 3;
               mc.runRemoveSilence (o);
           },
           [this]
           {
               auto* t = silenceTrack();
               if (t == nullptr) return juce::String ("no track");
               return t->getClips().size() == 16 && mc.statusBar.lastMessage().contains ("16 pieces kept") ? juce::String() : juce::String (t->getClips().size()) + " clips; " + mc.statusBar.lastMessage();
           }, 1200);
        S ("Remove Silence: one Undo brings the clip back", [this] { invoke (Cmd::undo); },
           [this] { auto* t = silenceTrack(); return t != nullptr && t->getClips().size() == 1 ? juce::String() : juce::String ("not one clip"); }, 500);
    }

    /** A fader moved by the Assistant's tool and undone, at many paces, with the mixer and the headers watching. */
    void buildToolUndoSteps()
    {
        S ("Tool undo: the mixer is showing, and it plays", [this] { if (mc.view && ! mc.view->showMixer) invoke (Cmd::toggleMixer); playLooping(); },
           [this] { return isPlaying() ? juce::String() : juce::String ("not playing"); }, 600);
        const int waits[] { 20, 45, 70, 110, 160, 230, 320, 450, 600, 35, 90, 140, 200, 280, 380, 520 };
        for (int w : waits)
        {
            S ("Tool undo: the Assistant's tool moves track 1's fader to -9 (then " + juce::String (w) + " ms)", [this]
               {
                   aiFaderBefore = aiFader();
                   juce::String error;
                   for (auto& t : tonkori::ai::dawTools ([this] { return edit(); }))
                       if (t.name == "set_track") t.run (juce::JSON::parse ("{\"track\":1,\"fader_db\":-9}"), error);
               },
               [this] { return std::abs (aiFader() + 9.0f) < 0.1f ? juce::String() : "fader at " + juce::String (aiFader(), 1); }, w);
            S ("Tool undo: Undo puts it back (after " + juce::String (w) + " ms)", [this]
               {
                   auto& um = edit()->getUndoManager();
                   log ("  undo is " + juce::String (um.canUndo() ? "ready: " : "not ready: ") + um.getUndoDescription());
                   invoke (Cmd::undo);
               },
               [this] { return std::abs (aiFader() - aiFaderBefore) < 0.05f ? juce::String() : "fader at " + juce::String (aiFader(), 1) + ", was " + juce::String (aiFaderBefore, 1); }, w);
        }
    }

    void buildAssistantSteps()
    {
        namespace ai = tonkori::ai;
        S ("Assistant: the window opens with AI off", [this]
           {
               mc.assistantWindow = nullptr;
               mc.props().setValue ("tkAiMode", 0);
               mc.assistantKey = [] { return juce::String ("robot-key"); };
               mc.assistantTransport = [this] (const ai::Request& rq, const std::function<bool()>&)
               {
                   const juce::ScopedLock sl (aiLock);
                   aiBodies.add (rq.body);
                   const int i = aiBodies.size() - 1;
                   return i < (int) aiScript.size() ? aiScript[(size_t) i] : aiWords ("Done.");
               };
               aiPlay ({ aiWords ("Hello.") });
               invoke (Cmd::assistantWindow);
           },
           [this] { auto* a = assistant(); return a != nullptr && a->isShowing() && a->mode() == ai::Mode::off ? juce::String() : juce::String ("not open, or not off"); }, 600);
        S ("Assistant, Off: asking sends nothing", [this] { if (auto* a = assistant()) a->sendText ("How many tracks are there?"); },
           [this] { auto* a = assistant(); return a != nullptr && aiSent() == 0 && ! a->isBusy() ? juce::String() : "requests: " + juce::String (aiSent()); }, 500);
        S ("Assistant, Act: Claude asks to move a fader and the plan waits for a click", [this]
           {
               aiFaderBefore = aiFader();
               aiPlay ({ aiFader (-9.0), aiWords ("Track 1 is down to -9 dB.") });
               if (auto* a = assistant()) { a->setMode (ai::Mode::act); a->sendText ("Bring track 1 down to -9"); }
           },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || ! a->planShowing()) return juce::String ("no plan showing");
               return std::abs (aiFader() - aiFaderBefore) < 0.01f ? juce::String() : juce::String ("the fader moved before the click");
           }, 900);
        S ("Assistant: Apply moves the fader, and Claude says so", [this] { if (auto* a = assistant()) a->decide (true); },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || a->isBusy()) return juce::String ("still busy");
               if (std::abs (aiFader() + 9.0f) > 0.1f) return "fader at " + juce::String (aiFader(), 1);
               return aiSent() == 2 && a->transcriptText().contains ("down to -9 dB") ? juce::String() : juce::String ("the exchange didn't finish");
           }, 1200);
        S ("Assistant: one Undo puts the fader back", [this]
           {
               auto& um = edit()->getUndoManager();
               aiUndoWas = (um.canUndo() ? "undo was \"" : "nothing to undo \"") + um.getUndoDescription() + "\"";
               log ("  " + aiUndoWas);
               invoke (Cmd::undo);
           },
           [this] { return std::abs (aiFader() - aiFaderBefore) < 0.05f ? juce::String() : "fader at " + juce::String (aiFader(), 1) + "; " + aiUndoWas; }, 500);
        S ("Assistant: another change is proposed", [this] { aiPlay ({ aiFader (-20.0), aiWords ("Left as it was.") }); if (auto* a = assistant()) a->sendText ("Now to -20"); },
           [this] { auto* a = assistant(); return a != nullptr && a->planShowing() ? juce::String() : juce::String ("no plan showing"); }, 900);
        S ("Assistant: Don't leaves the fader alone", [this] { if (auto* a = assistant()) a->decide (false); },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || a->isBusy()) return juce::String ("still busy");
               return std::abs (aiFader() - aiFaderBefore) < 0.05f && a->transcriptText().contains ("Left as it was") ? juce::String() : "fader at " + juce::String (aiFader(), 1);
           }, 1200);
        // the newer tools, through the same door: a clip cut in two, and the mix written to a file
        S ("Assistant, Act: Claude asks to cut a clip in two; the plan names the clip and the time, and nothing is cut yet", [this]
           {
               // the first clip of track 1, cut in its middle (whatever the session holds)
               auto clips = tonkori::ai::daw::clipsInOrder (*tracks().getFirst());
               aiClipsBefore = clips.size();
               if (clips.isEmpty()) return;
               const auto r = clips[0]->getPosition().time;
               aiCutAt = std::round ((r.getStart().inSeconds() + r.getLength().inSeconds() * 0.5) * 1000.0) / 1000.0;
               aiCutPlan = "\"" + clips[0]->getName() + "\" on " + tracks().getFirst()->getName() + ": cut at " + juce::String (aiCutAt, 3) + " s";
               aiPlay ({ aiAnswer ("[{\"type\":\"tool_use\",\"id\":\"toolu_s\",\"name\":\"split_clip\",\"input\":{\"track\":1,\"clip\":1,\"time_seconds\":"
                                   + juce::String (aiCutAt, 3) + "}}]", "tool_use"),
                         aiWords ("Cut in the middle.") });
               if (auto* a = assistant()) a->sendText ("Cut the first clip in the middle");
           },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || ! a->planShowing()) return juce::String ("no plan showing");
               return a->planWords().contains (aiCutPlan) && tracks().getFirst()->getClips().size() == aiClipsBefore ? juce::String() : "plan: " + a->planWords();
           }, 900);
        S ("Assistant: Apply cuts it in two there", [this] { if (auto* a = assistant()) a->decide (true); },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || a->isBusy()) return juce::String ("still busy");
               auto clips = tonkori::ai::daw::clipsInOrder (*tracks().getFirst());
               bool cutThere = false;
               juce::StringArray starts;
               for (auto* c : clips)
               {
                   cutThere = cutThere || std::abs (c->getPosition().getStart().inSeconds() - aiCutAt) < 1.0e-3;
                   starts.add (juce::String (c->getPosition().getStart().inSeconds(), 3));
               }
               const bool said = a->transcriptText().contains ("Cut in the middle");
               return clips.size() == aiClipsBefore + 1 && cutThere && said ? juce::String()
                    : juce::String (clips.size()) + " clips (were " + juce::String (aiClipsBefore) + "), starting at " + starts.joinIntoString (", ") + "; cut wanted at "
                          + juce::String (aiCutAt, 3) + (said ? "" : "; Claude's words missing");
           }, 1200);
        S ("Assistant: one Undo joins the clip again", [this] { invoke (Cmd::undo); },
           [this] { return tracks().getFirst()->getClips().size() == aiClipsBefore ? juce::String() : juce::String (tracks().getFirst()->getClips().size()) + " clips"; }, 500);
        S ("Assistant, Act: Claude asks to export the mix; the plan says what and where, and no file is written yet", [this]
           {
               exportsFolder().getChildFile ("Robot Mix.wav").deleteFile();
               exportsFolder().getChildFile ("Robot Mix 2.wav").deleteFile();
               aiPlay ({ aiAnswer ("[{\"type\":\"tool_use\",\"id\":\"toolu_x\",\"name\":\"export_mix\",\"input\":{\"name\":\"../Robot Mix\",\"bits\":24}}]", "tool_use"),
                         aiWords ("The mix is in the Exports folder.") });
               if (auto* a = assistant()) a->sendText ("Export the mix as a 24-bit WAV called Robot Mix");
           },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || ! a->planShowing()) return juce::String ("no plan showing");
               return a->planWords().contains ("Export the mix (the whole session) as 24-bit WAV to the Exports folder") && ! exportsFolder().getChildFile ("Robot Mix.wav").existsAsFile()
                          ? juce::String() : "plan: " + a->planWords();
           }, 900);
        S ("Assistant: Apply writes a 24-bit WAV of the session's length into the Exports folder (the name cannot leave it), and Claude is told its loudness", [this] { if (auto* a = assistant()) a->decide (true); },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr || a->isBusy()) return juce::String ("still busy");
               const auto f = exportsFolder().getChildFile ("Robot Mix.wav");
               if (! f.existsAsFile()) return juce::String ("no file in the Exports folder");
               if (exportsFolder().getParentDirectory().getChildFile ("Robot Mix.wav").existsAsFile()) return juce::String ("the file left the Exports folder");
               std::unique_ptr<juce::AudioFormatReader> r (mc.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
               if (r == nullptr) return juce::String ("the file does not open");
               const double seconds = (double) r->lengthInSamples / r->sampleRate;
               const juce::ScopedLock sl (aiLock);
               const bool told = aiBodies.size() >= 2 && aiBodies[aiBodies.size() - 1].contains ("integrated_lufs") && aiBodies[aiBodies.size() - 1].contains ("Robot Mix.wav");
               log ("    " + f.getFileName() + ": " + juce::String (seconds, 2) + " s, " + juce::String ((int) r->bitsPerSample) + " bit, " + juce::String ((int) r->numChannels) + " ch");
               return r->bitsPerSample == 24 && std::abs (seconds - edit()->getLength().inSeconds()) < 0.05 && told ? juce::String()
                    : juce::String (seconds, 2) + " s at " + juce::String ((int) r->bitsPerSample) + " bit" + (told ? "" : "; Claude was not told");
           }, 12000);
        S ("Assistant: exported again under the same name, the first file stays and the second gets a number", [this]
           {
               firstExportSize = exportsFolder().getChildFile ("Robot Mix.wav").getSize();
               juce::String error;
               for (auto& t : mc.assistantTools())
                   if (t.name == "export_mix")
                   {
                       const auto r = t.run (juce::JSON::parse ("{\"name\":\"Robot Mix\",\"bits\":16}"), error);
                       log ("    export_mix again: " + (error.isNotEmpty() ? "error \"" + error + "\"" : juce::JSON::toString (r, true)));
                   }
           },
           [this]
           {
               const auto second = exportsFolder().getChildFile ("Robot Mix 2.wav");
               std::unique_ptr<juce::AudioFormatReader> r (second.existsAsFile() ? mc.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (second) : nullptr);
               return r != nullptr && r->bitsPerSample == 16 && exportsFolder().getChildFile ("Robot Mix.wav").getSize() == firstExportSize ? juce::String()
                    : juce::String (second.existsAsFile() ? "the second file is not 16 bit, or the first changed" : "no second file");
           }, 12000);
        S ("Assistant, Advise: Claude is handed only the tools that read", [this]
           {
               aiPlay ({ aiWords ("There are tracks.") });
               if (auto* a = assistant()) { a->setMode (ai::Mode::advise); a->sendText ("What is in this session?"); }
           },
           [this]
           {
               const juce::ScopedLock sl (aiLock);
               if (aiBodies.isEmpty()) return juce::String ("nothing was sent");
               const auto body = juce::JSON::parse (aiBodies[0]);
               juce::StringArray names;
               if (auto* t = body["tools"].getArray()) for (auto& tool : *t) names.add (tool["name"].toString());
               names.sort (true);
               return names.joinIntoString (",") == "automation,find_presets,measure_mix,measure_track,midi_notes,plugin_parameters,propose_master,routing,session_overview,track_clips,track_detail" && ! aiBodies[0].contains ("robot-key") ? juce::String() : "tools: " + names.joinIntoString (",");
           }, 900);
        S ("Assistant, Advise: Claude asks for a master proposal and is handed the chain, with nothing changed", [this]
           {
               masterBefore = masterInserts();
               aiPlay ({ aiAnswer ("[{\"type\":\"tool_use\",\"id\":\"toolu_m\",\"name\":\"propose_master\",\"input\":{\"target\":\"streaming\"}}]", "tool_use"),
                         aiWords ("A limiter would do it.") });
               if (auto* a = assistant()) a->sendText ("What would you put on the master for streaming?");
           },
           [this]
           {
               const juce::ScopedLock sl (aiLock);
               if (aiBodies.size() < 2) return juce::String (aiBodies.size()) + " requests";
               const auto& back = aiBodies[1];                            // the second request carries the tool's result
               return back.contains ("Limiter") && back.contains ("Ceiling") && back.contains ("integrated_lufs") && masterInserts() == masterBefore ? juce::String()
                    : juce::String ("the result lacks the chain or its figures, or the master changed");
           }, 9000);
        S ("Assistant, Local: Measure the mix gives figures and contacts nobody", [this]
           {
               aiPlay ({});
               if (auto* a = assistant()) a->setMode (ai::Mode::local);
               if (auto* a = assistant()) if (auto* b = findButton (a, "assistant.measure")) b->triggerClick();
           },
           [this] { auto* a = assistant(); return a != nullptr && aiSent() == 0 && a->transcriptText().contains ("LUFS integrated") ? juce::String() : juce::String ("no figures, or a request was made"); }, 6000);
        // Local: a chain for the master, proposed from the mix as measured; nothing changes until Apply; then it is measured again
        S ("Assistant, Local: Master for streaming shows a plan, changes nothing yet and contacts nobody", [this]
           {
               masterBefore = masterInserts();
               if (auto* a = assistant()) a->proposeMaster (0);
           },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr) return juce::String ("no window");
               const auto said = a->transcriptText();
               return a->localPlanShowing() && said.contains ("Target: Streaming") && masterInserts() == masterBefore && aiSent() == 0 ? juce::String()
                    : juce::String (a->localPlanShowing() ? "" : "no plan; ") + (masterInserts() == masterBefore ? "" : "the master changed already; ") + (aiSent() == 0 ? "" : "a request was made");
           }, 8000);
        S ("Assistant, Local: Don't leaves the master as it was", [this] { if (auto* a = assistant()) a->decide (false); },
           [this] { auto* a = assistant(); return a != nullptr && ! a->planShowing() && masterInserts() == masterBefore ? juce::String() : juce::String ("the plan stayed, or the master changed"); }, 400);
        S ("Assistant, Local: proposed again and applied, the chain is on the master and the mix measures at the target", [this]
           {
               if (auto* a = assistant()) a->proposeMaster (0);
               juce::Timer::callAfterDelay (6000, [this] { if (auto* a = assistant()) if (a->localPlanShowing()) a->decide (true); });
           },
           [this]
           {
               auto* a = assistant();
               if (a == nullptr) return juce::String ("no window");
               const auto said = a->transcriptText().fromLastOccurrenceOf ("Measured again", false, false);
               const double lufs = said.fromFirstOccurrenceOf ("): ", false, false).getDoubleValue();
               const double peak = said.fromFirstOccurrenceOf ("true peak ", false, false).getDoubleValue();
               log ("    measured again: " + juce::String (lufs, 1) + " LUFS, true peak " + juce::String (peak, 1) + " dBTP; master inserts " + juce::String (masterInserts()));
               return said.isNotEmpty() && masterInserts() > masterBefore && std::abs (lufs + 14.0) <= 0.5 && peak <= -0.8 && aiSent() == 0 ? juce::String()
                    : "measured " + juce::String (lufs, 1) + " LUFS, peak " + juce::String (peak, 1) + ", inserts " + juce::String (masterInserts());
           }, 30000);
        S ("Assistant, Local: one Undo takes the whole chain off the master", [this] { invoke (Cmd::undo); },
           [this] { return masterInserts() == masterBefore ? juce::String() : juce::String (masterInserts()) + " inserts on the master, were " + juce::String (masterBefore); }, 700);
        // ---- Claude where you work (Phase 3): Ask Claude about this, and the conversation kept beside the session
        S ("Assistant: right-click a track > Ask Claude about > This track: the next question is about track 1", [this]
           {
               if (mc.view && mc.view->askClaude && ! tracks().isEmpty()) mc.view->askClaude (tracks()[0], nullptr, nullptr);
           },
           [this]
           {
               auto* a = assistant();
               const auto want = tracks().isEmpty() ? juce::String() : "track 1, \"" + tracks()[0]->getName() + "\"";
               return a != nullptr && a->aboutWords() == want ? juce::String() : "about: " + (a != nullptr ? a->aboutWords() : juce::String ("no Assistant"));
           }, 600);
        S ("Assistant: the question goes out saying it is about track 1, and the line clears", [this]
           {
               aiPlay ({ aiWords ("It peaks at -6 dBFS.") });
               if (auto* a = assistant()) { a->setMode (ai::Mode::advise); a->sendText ("Is it too loud?"); }
           },
           [this]
           {
               auto* a = assistant();
               juce::String body;
               { const juce::ScopedLock sl (aiLock); if (! aiBodies.isEmpty()) body = aiBodies[0]; }
               if (body.isEmpty()) return juce::String ("nothing was sent");
               if (a == nullptr || a->isBusy()) return juce::String ("still answering");
               return body.contains ("(About track 1, ") && body.contains ("Is it too loud?") && a->aboutWords().isEmpty() ? juce::String() : juce::String ("the question was not about track 1");
           }, 4000);
        S ("Assistant: the conversation is kept beside the session (Session.assistant.json), without the key", [] {},
           [this]
           {
               const auto f = tonkori::ai::conversationFileFor (current());
               const auto text = f.loadFileAsString();
               return f.existsAsFile() && text.contains ("Is it too loud?") && text.contains ("It peaks at -6 dBFS.") && ! text.contains ("robot-key")
                    ? juce::String() : "kept: " + f.getFileName() + (f.existsAsFile() ? " (without the exchange)" : " (no file)");
           }, 1500);
        S ("Window > Ask Claude... with a clip selected: the next question is about that clip", [this]
           {
               if (auto* c = clips().getFirst()) mc.selectionManager.selectOnly (c);
               invoke (Cmd::askClaude);
           },
           [this]
           {
               auto* a = assistant();
               return a != nullptr && a->aboutWords().startsWith ("clip ") && a->aboutWords().contains (" on track ") ? juce::String() : "about: " + (a != nullptr ? a->aboutWords() : juce::String ("no Assistant"));
           }, 600);
        S ("Assistant: photographed in Act", [this]
           {
               auto* a = assistant();
               if (a == nullptr) return;
               a->setMode (ai::Mode::act);
               juce::FileOutputStream o (opt.dir.getChildFile ("assistant.png"));
               if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (a->createComponentSnapshot (a->getLocalBounds()), o); }
           },
           [this] { return opt.dir.getChildFile ("assistant.png").existsAsFile() ? juce::String() : juce::String ("no picture"); }, 400);
        S ("Assistant: back to Off, and the window closes", [this] { if (auto* a = assistant()) a->setMode (ai::Mode::off); invoke (Cmd::assistantWindow); },
           [this] { return mc.assistantWindow != nullptr && ! mc.assistantWindow->isVisible() && mc.props().getIntValue ("tkAiMode", -1) == 0 ? juce::String() : juce::String ("still open, or not off"); }, 500);
    }

    void buildPowerSteps()
    {
        namespace pw = tonkori::power;
        S ("Power window opens", [this] { if (mc.powerWindow != nullptr && mc.powerWindow->isVisible()) invoke (Cmd::powerWindow); invoke (Cmd::powerWindow); },
           [this] { return mc.powerWindow != nullptr && mc.powerWindow->isVisible() ? juce::String() : juce::String ("not open"); }, 600);
        S ("Power: a track with a plug-in, selected", [this]
           {
               collectPluginChoices();
               transaction ("freeze track");
               edit()->ensureNumberOfAudioTracks (tracks().size() + 1);
               auto* t = tracks().getLast();
               t->setName ("Robot Freeze");
               freezeTrackId = t->itemID;
               t->insertWaveClip ("F", tone, { { 0_tp, te::TimePosition::fromSeconds (6.0) }, {} }, false);
               freezePlugin = pluginChoices.empty() ? nullptr : createPlugin (pluginChoices.front());
               if (freezePlugin != nullptr) t->pluginList.insertPlugin (freezePlugin, tonkori::ui::insertIndexFor (*t), nullptr);
               mc.selectionManager.selectOnly (t);
           },
           [this] { return freezeTrack() != nullptr && freezePlugin != nullptr ? juce::String() : juce::String ("no track or plug-in"); }, 600);
        S ("Power: the plug-in's share of the audio time is measured while playing", [this] { playLooping(); },
           [this] { return freezePlugin != nullptr && freezePlugin->getCpuUsage() > 0.0 ? juce::String() : juce::String ("no CPU figure"); }, 1500);
        S ("Freeze: Track > Freeze renders the track; its plug-in stops", [this] { mc.selectionManager.selectOnly (freezeTrack()); invoke (Cmd::freezeTrack); },
           [this]
           {
               if (! frozenNow()) return "not frozen (" + mc.statusBar.lastMessage() + ")";
               return freezePlugin->isFrozen() ? juce::String() : juce::String ("the plug-in still runs");
           }, 1500);
        S ("Freeze: the Power window lists it as frozen, with Unfreeze", [this] {},
           [this]
           {
               if (auto* w = mc.powerWindow.get())
               {
                   juce::FileOutputStream o (opt.dir.getChildFile ("power-window.png"));
                   if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), o); }
               }
               for (auto* c : allById ("power.freeze"))
                   if (trackIdOf (c) == freezeTrackId.toString())
                       if (auto* b = dynamic_cast<juce::Button*> (c)) return b->getButtonText() == "Unfreeze" ? juce::String() : "button says " + b->getButtonText();
               return juce::String ("no Freeze button for the track");
           }, 600);
        S ("Freeze: moving its clip unfreezes it, and says so", [this]
           {
               if (auto* t = freezeTrack()) if (auto* c = t->getClips().getFirst()) { transaction ("move frozen clip"); c->setStart (te::TimePosition::fromSeconds (1.0), false, true); }
           },
           [this]
           {
               if (frozenNow()) return juce::String ("still frozen");
               if (freezePlugin->isFrozen()) return juce::String ("the plug-in is still off");
               return mc.statusBar.lastMessage().contains ("unfrozen") ? juce::String() : "status: " + mc.statusBar.lastMessage();
           }, 700);
        SP ("Freeze from the Power window's button, then Unfreeze from it", [this]
            {
                for (auto* c : allById ("power.freeze"))
                    if (trackIdOf (c) == freezeTrackId.toString()) if (auto* b = dynamic_cast<juce::Button*> (c)) { b->triggerClick(); break; }
            },
            [this] { return frozenNow() ? juce::String() : juce::String ("the button didn't freeze it"); }, 1500, 6000);
        SP ("Unfreeze from the Power window's button", [this]
            {
                for (auto* c : allById ("power.freeze"))
                    if (trackIdOf (c) == freezeTrackId.toString()) if (auto* b = dynamic_cast<juce::Button*> (c)) { b->triggerClick(); break; }
            },
            [this] { return ! frozenNow() && ! freezePlugin->isFrozen() ? juce::String() : juce::String ("still frozen"); }, 900, 4000);
        SP ("Freeze: Cancel during its render leaves the track live", [this]
           {
               if (auto* t = freezeTrack())
               {
                   if (frozenNow()) tonkori::power::freezeAsStep (*t, false);      // the step before failed: this one still tests its own
                   transaction ("long clip");
                   t->insertWaveClip ("far", tone, { { te::TimePosition::fromSeconds (900.0), te::TimePosition::fromSeconds (906.0) }, {} }, false);
                   mc.selectionManager.selectOnly (t);
               }
               progressCancels = 0;
               cancelProgress = true;
               invoke (Cmd::freezeTrack);
           },
           [this]
           {
               if (progressCancels == 0) return juce::String ("no progress window was cancelled");
               cancelProgress = false;
               if (frozenNow() || freezePlugin->isFrozen()) return juce::String ("frozen after Cancel");
               return mc.statusBar.lastMessage().containsIgnoreCase ("cancelled") ? juce::String() : "status: " + mc.statusBar.lastMessage();
           }, 4000, 8000);
        S ("Buffer: Mixing, then Tracking", [this]
           {
               cancelProgress = false;                       // if the step before never saw its render, no later one is cancelled for it
               bufferBefore = pw::currentBuffer (mc.engine);
               invoke (Cmd::bufferMixing);
               bufferMixingSeen = pw::currentBuffer (mc.engine);
               invoke (Cmd::bufferTracking);
           },
           [this]
           {
               const auto b = pw::buffersFor (mc.engine, mc.props());
               log ("  buffers: tracking " + juce::String (b.tracking) + ", mixing " + juce::String (b.mixing) + ", seen " + juce::String (bufferMixingSeen)
                    + " then " + juce::String (pw::currentBuffer (mc.engine)) + " (status: " + mc.statusBar.lastMessage() + ")");
               if (b.tracking == b.mixing) return juce::String();                   // the device offers one size
               return bufferMixingSeen == b.mixing && pw::currentBuffer (mc.engine) == b.tracking ? juce::String() : juce::String ("the device didn't follow");
           }, 1500);
        S ("Buffer: back as it was", [this] { pw::setBuffer (mc.engine, bufferBefore); },
           [this] { return edit() != nullptr ? juce::String() : juce::String ("no session"); }, 800);
        S ("Power window: the same command closes it; the test track goes", [this]
           {
               invoke (Cmd::powerWindow);
               if (auto* t = freezeTrack()) { transaction ("remove freeze track"); edit()->deleteTrack (t); }
               freezePlugin = nullptr;
           },
           [this] { return (mc.powerWindow == nullptr || ! mc.powerWindow->isVisible()) && freezeTrack() == nullptr ? juce::String() : juce::String ("window open or track left"); }, 700);
    }
    int bufferBefore = 0, bufferMixingSeen = 0;

    bool cancelProgress = false;      // press Cancel on any progress window that appears
    juce::File wrOpen, wrBack, wrStems;   // a session to open while a job's progress window is up (see handleModal)
    bool wrOpened = false, wrSameDuring = true;
    te::Edit* wrEditBefore = nullptr;
    juce::String wrDuring;
    int progressCancels = 0;
    juce::Component* cancelledModal = nullptr;   // the progress window Cancel was last pressed on (pressed once)
    double lastCancelAt = 0.0;        // when (ms) Cancel was last pressed on a progress window
    bool stemsMayRun = false;         // a stem separation runs to its end (else it is cancelled after 1.5 s)
    juce::String orderBefore, renameField;
    int autosavesBefore = 0, clipsBeforeImport = 0;
    juce::File cancelExport, cancelStemsParent;
    bool bypassSeen = false;
    int textBefore = 1, zoomBefore = 0, materialBefore = 1;

    bool toolWindowShowing (juce::CommandID id)
    {
        juce::Component* w = id == Cmd::meterBridge ? (juce::Component*) mc.meterBridgeWindow.get()
                           : id == Cmd::takeLog ? (juce::Component*) mc.takeLogWindow.get() : (juce::Component*) mc.settingsWindow.get();
        return w != nullptr && w->isVisible();
    }

    void buildCommandSteps()
    {
        static const std::set<juce::CommandID> skip { Cmd::burnCd, Cmd::revealSession, Cmd::fullScreen,   // the system's, not ours
                                                      Cmd::pluginScanNew, Cmd::pluginRescanAll, Cmd::pluginRetryFailed,   // scans every plug-in on the machine
                                                      Cmd::closeSession, Cmd::revertToSaved };            // last, below
        static const std::set<juce::CommandID> twice { Cmd::record, Cmd::engineOnOff, Cmd::recLock, Cmd::bgRecToggle, Cmd::automationFollowsClips, Cmd::envelopesOnClips, Cmd::classicConsole,
                                                       Cmd::preRollToggle, Cmd::postRollToggle, Cmd::recordMacro,
                                                       Cmd::deskFoldTracks, Cmd::deskFoldBuses, Cmd::deskFoldOutputs, Cmd::deskWideStrips,       // the mixer's layout (Build 67)
                                                       Cmd::deskFoldInserts, Cmd::deskFoldSends, Cmd::deskRmsPlus3 };   // back as they were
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

    //==============================================================================
    // A plug-in in a process of its own, with this app as its own helper. (The self-test is its own helper; this is
    // the app's turn: its second start, its Dock-less life, its window, its keys, a crash, a hang, a session.)
   #if TONKORI_SANDBOX
    te::Plugin::Ptr ownPlugin;
    int ownOldPid = -1;
    juce::int64 ownBlocks = 0;
    double ownLufsOff = 0.0, ownLufsOn = 0.0;
    float ownIn12 = 0.5f;
    juce::File ownSession;

    tonkori::sandbox::RemoteInstance* ownRemote()
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (ownPlugin.get());
        return ext != nullptr ? dynamic_cast<tonkori::sandbox::RemoteInstance*> (ext->getAudioPluginInstance()) : nullptr;
    }

    /** Empty when the insert runs in a helper. */
    juce::String ownProblem()
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (ownPlugin.get());
        if (ext == nullptr) return "no insert";
        auto* r = ownRemote();
        if (r == nullptr) return "not hosted by a helper" + (ext->getLoadError().isNotEmpty() ? ": " + ext->getLoadError() : juce::String());
        if (! r->isRunning()) return "its helper has stopped: " + r->howItStopped();
        return {};
    }

    double ownExport (const juce::String& name)
    {
        tonkori::loudness::Result m {};
        m.complete = false;
        juce::String error;
        const auto f = mc.exportMixNow ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, name, tonkori::codec::Kind::wav, 24, error, &m);
        if (! f.existsAsFile() || ! m.complete) { log ("    export \"" + name + "\": " + (error.isNotEmpty() ? error : juce::String ("not measured"))); return 0.0; }
        return m.integrated;
    }

    float ownInputValue()
    {
        for (auto* a : ownPlugin != nullptr ? ownPlugin->getAutomatableParameters() : juce::Array<te::AutomatableParameter*>())
            if (a->paramID == "in") return a->getCurrentValue();
        return -1.0f;
    }

    void buildOwnProcessScript()
    {
        namespace sb = tonkori::sandbox;
        S ("New Session", [this] { answer (sessions().getChildFile ("Own Process")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Own Process") ? juce::String() : juce::String ("no session"); }, 1000);
        S ("A track with a tone", [this]
           {
               transaction ("own process");
               edit()->ensureNumberOfAudioTracks (1);
               tracks()[0]->insertWaveClip ("Tone", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
           },
           [this] { return tracks().size() >= 1 && tracks()[0]->getClips().size() == 1 ? juce::String() : juce::String ("no clip"); }, 600);

        S ("Own process: a Limiter is inserted in a process of its own; this app, started a second time, hosts it", [this]
           {
               ::setenv ("TONKORI_SANDBOX_TEST", "1", 1);                 // its helper may be made to crash, to hang, and to press a key
               auto probe = tonkori::fx::create ("dyn.limiter");
               juce::PluginDescription d;
               probe->fillInPluginDescription (d);
               for (auto* prm : probe->getParameters())
                   if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (prm); ranged != nullptr && ranged->getParameterID() == "in")
                       ownIn12 = ranged->convertTo0to1 (-12.0f);
               transaction ("own process insert");
               ownPlugin = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, sb::wrap (d));
               tracks()[0]->pluginList.insertPlugin (ownPlugin, 0, nullptr);
           },
           [this]
           {
               if (const auto problem = ownProblem(); problem.isNotEmpty()) return problem;
               auto* r = ownRemote();
               report.add ("        its helper is process " + juce::String (r->helperPid()) + " (" + sb::helperExecutable().getFileName() + "); its audio thread "
                               + (r->helperAudioIsRealtime() ? "is realtime" : "was not granted realtime priority"));
               return r->helperPid() > 0 && r->helperPid() != (int) ::getpid() ? juce::String() : juce::String ("no process of its own");
           }, 2000);

        S ("Own process: the mix exported with the Limiter's input 12 dB down is 12 LU quieter than with the insert switched off", [this]
           {
               ownPlugin->setEnabled (false);
               ownLufsOff = ownExport ("Own Process Off");
               ownPlugin->setEnabled (true);
               for (auto* a : ownPlugin->getAutomatableParameters())
                   if (a->paramID == "in") a->setParameter (ownIn12, juce::sendNotificationSync);
               ownLufsOn = ownExport ("Own Process On");
           },
           [this]
           {
               const bool ok = ownLufsOff < -1.0 && std::abs ((ownLufsOff - ownLufsOn) - 12.0) < 0.3 && ownProblem().isEmpty();
               return ok ? juce::String() : juce::String (ownLufsOff, 2) + " LUFS off, " + juce::String (ownLufsOn, 2) + " LUFS on " + ownProblem();
           }, 600);

        S ("Own process: while the session plays, its blocks go to the helper and come back", [this]
           {
               if (auto* r = ownRemote()) ownBlocks = r->blocksThrough();
               playLooping();
           },
           [this]
           {
               auto* r = ownRemote();
               const auto through = r != nullptr ? r->blocksThrough() - ownBlocks : 0;
               report.add ("        " + juce::String (through) + " blocks in a second and a half");
               return isPlaying() && through > 20 && ownProblem().isEmpty() ? juce::String() : juce::String (through) + " blocks " + ownProblem();
           }, 1500);

        // its editor opened as any insert's is (the slot's click): Tonkori's own window for it is a note that it runs in a
        // helper, and the plug-in's window is the helper's
        S ("Own process: its editor opened from its slot: the plug-in's window is the helper's, and it shows", [this]
           {
               if (ownPlugin != nullptr) tonkori::ui::togglePluginWindow (*ownPlugin);
           },
           [this]
           {
               auto* r = ownRemote();
               const auto w = r != nullptr ? r->windowState() : juce::ValueTree();
               if (! w.isValid()) return juce::String ("the helper did not say what its window is doing " + ownProblem());
               report.add ("        its window is " + w["width"].toString() + " x " + w["height"].toString() + "; it floats over Tonkori: "
                               + ((bool) w["floating"] ? "yes" : "no") + "; the helper is the application in front: " + ((bool) w["inFront"] ? "yes" : "no"));
               if (! tonkori::ui::pluginWindowShowing (*ownPlugin)) return juce::String ("Tonkori's own window for it is not showing");
               return (bool) w["showing"] && (int) w["width"] > 50 && (int) w["height"] > 30 ? juce::String() : juce::String ("no window");
           }, 1800);

        // Build 71, item 8: one Tonkori in the Dock. The helper is this app started a second time; it ran with a Dock
        // icon of its own until it hid it, and the owner counted three icons. Now a helper is a background process
        // from launch (tonkori::platform::runAsHelper), its window still in front
        S ("Own process: one Tonkori in the Dock while the helper hosts the plug-in and shows its window", [] {},
           [this]
           {
               const int n = tonkori::platform::dockVisibleInstances();
               report.add ("        Tonkori processes in the Dock: " + juce::String (n) + " (this one's policy " + juce::String (tonkori::platform::activationPolicy()) + ", 0 = regular)");
              #if JUCE_MAC
               return n == 1 ? juce::String() : juce::String (n) + " Tonkori icons in the Dock";
              #else
               return juce::String();
              #endif
           }, 600);

        S ("Own process: Space pressed in that window (a key the plug-in does not use) reaches Tonkori: it stops", [this]
           {
               if (auto* r = ownRemote()) r->pressKeyForTest (juce::KeyPress (juce::KeyPress::spaceKey));
           },
           [this] { return ! isPlaying() ? juce::String() : juce::String ("still playing"); }, 900);
        S ("Own process: Space there again: it plays", [this]
           {
               if (auto* r = ownRemote()) r->pressKeyForTest (juce::KeyPress (juce::KeyPress::spaceKey));
           },
           [this] { return isPlaying() ? juce::String() : juce::String ("not playing"); }, 900);

        auto helperWindowShowing = [this]
        {
            auto* r = ownRemote();
            const auto w = r != nullptr ? r->windowState() : juce::ValueTree();
            return w.isValid() && (bool) w["showing"];
        };
        S ("Own process: closed from its slot, the helper's window hides", [this] { if (ownPlugin != nullptr) tonkori::ui::togglePluginWindow (*ownPlugin); },
           [this, helperWindowShowing]
           {
               if (tonkori::ui::pluginWindowShowing (*ownPlugin)) return juce::String ("Tonkori's own window for it is still showing");
               return ! helperWindowShowing() ? juce::String() : juce::String ("the helper's window is still showing " + ownProblem());
           }, 1000);
        S ("Own process: opened again from its slot, it shows again (Tonkori keeps an editor it has closed)", [this] { if (ownPlugin != nullptr) tonkori::ui::togglePluginWindow (*ownPlugin); },
           [this, helperWindowShowing]
           {
               if (! tonkori::ui::pluginWindowShowing (*ownPlugin)) return juce::String ("Tonkori's own window for it is not showing");
               return helperWindowShowing() ? juce::String() : juce::String ("the helper's window is not showing " + ownProblem());
           }, 1200);
        S ("Own process: closed with the plug-in window's own close button, Tonkori's side of it closes too", [this] { if (auto* r = ownRemote()) r->closeWindowForTest(); },
           [this, helperWindowShowing]
           {
               if (helperWindowShowing()) return juce::String ("the helper's window is still showing");
               return ! tonkori::ui::pluginWindowShowing (*ownPlugin) ? juce::String() : juce::String ("Tonkori's own window for it is still showing");
           }, 1200);

        S ("Own process: its helper crashes while the session plays; Tonkori plays on, and the insert says it has stopped", [this]
           {
               playLooping();
               if (auto* r = ownRemote()) { ownOldPid = r->helperPid(); r->crashForTest(); }
           },
           [this]
           {
               auto* r = ownRemote();
               if (r == nullptr) return juce::String ("no insert");
               return r->hasStopped() && isPlaying() ? juce::String() : juce::String (r->hasStopped() ? "not playing" : "its helper is still said to run");
           }, 2500);

        S ("Own process: Restart brings it back in a new helper with its settings (input still 12 dB down)", [this]
           {
               if (auto* r = ownRemote()) { r->restart(); edit()->restartPlayback(); }
           },
           [this]
           {
               if (const auto problem = ownProblem(); problem.isNotEmpty()) return problem;
               auto* r = ownRemote();
               const bool ok = r->helperPid() > 0 && r->helperPid() != ownOldPid && std::abs (ownInputValue() - ownIn12) < 0.001f;
               return ok ? juce::String() : "process " + juce::String (r->helperPid()) + " (was " + juce::String (ownOldPid) + "), input at " + juce::String (ownInputValue(), 3);
           }, 1500);

        S ("Own process: its helper hangs for good while the session plays; it is ended, and Tonkori plays on", [this]
           {
               playLooping();
               if (auto* r = ownRemote()) { ownOldPid = r->helperPid(); r->hangForTest(); }
           },
           [this]
           {
               auto* r = ownRemote();
               if (r == nullptr) return juce::String ("no insert");
               const bool ok = r->hasStopped() && r->howItStopped().contains ("hung") && isPlaying() && ! sb::Reaper::exists (ownOldPid);
               return ok ? juce::String()
                         : juce::String (r->hasStopped() ? "stopped (" + r->howItStopped() + ")" : juce::String ("still said to run")) + (isPlaying() ? "" : ", not playing")
                               + (sb::Reaper::exists (ownOldPid) ? ", its process is still there" : "");
           }, 2500);

        S ("Own process: restarted, then Run inside Tonkori puts the same insert in this process", [this]
           {
               if (auto* r = ownRemote()) { r->restart(); edit()->restartPlayback(); }
               transaction ("run inside");
               if (ownPlugin != nullptr) ownPlugin = sb::setOwnProcess (*ownPlugin, false);
           },
           [this]
           {
               auto* ext = dynamic_cast<te::ExternalPlugin*> (ownPlugin.get());
               if (ext == nullptr || tonkori::fx::asTonkori (ext->getAudioPluginInstance()) == nullptr || sb::runsInOwnProcess (*ownPlugin)) return juce::String ("not inside Tonkori");
               if (tracks()[0]->pluginList.indexOf (ownPlugin.get()) != 0) return juce::String ("not in its place");
               return std::abs (ownInputValue() - ownIn12) < 0.001f ? juce::String() : "its input moved (" + juce::String (ownInputValue(), 3) + ")";
           }, 1200);
        S ("Own process: and Run in its own process puts it back in a helper, settings kept", [this]
           {
               transaction ("run in its own process");
               if (ownPlugin != nullptr) ownPlugin = sb::setOwnProcess (*ownPlugin, true);
           },
           [this]
           {
               if (const auto problem = ownProblem(); problem.isNotEmpty()) return problem;
               return std::abs (ownInputValue() - ownIn12) < 0.001f ? juce::String() : "its input moved (" + juce::String (ownInputValue(), 3) + ")";
           }, 1500);

        // On a Mac: one of Apple's own Audio Units, as a plug-in from anyone else would be, with its own window.
        // (Compiled everywhere, so that it is known to compile; the steps exist where Audio Units do.)
        bool audioUnits = false;
        for (auto* f : mc.engine.getPluginManager().pluginFormatManager.getFormats()) audioUnits |= f->getName() == "AudioUnit";
        if (audioUnits)
        {
        S ("Own process (Mac): Apple's AULowpass, an Audio Unit, is inserted in a process of its own", [this]
           {
               juce::PluginDescription d;
               for (auto* f : mc.engine.getPluginManager().pluginFormatManager.getFormats())
                   if (f->getName() == "AudioUnit")
                       for (auto& id : f->searchPathsForPlugins ({}, true, false))
                           if (id.containsIgnoreCase ("aufx,lpas,appl")) { d.fileOrIdentifier = id; break; }
               if (d.fileOrIdentifier.isEmpty()) return;
               d.pluginFormatName = "AudioUnit";
               d.name = d.descriptiveName = "AULowpass";
               d.manufacturerName = "Apple";
               d.numInputChannels = d.numOutputChannels = 2;
               transaction ("own process audio unit");
               ownAu = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, sb::wrap (d));
               tracks()[0]->pluginList.insertPlugin (ownAu, 1, nullptr);
           },
           [this]
           {
               auto* ext = dynamic_cast<te::ExternalPlugin*> (ownAu.get());
               if (ext == nullptr) return juce::String ("AULowpass was not found on this Mac");
               auto* r = dynamic_cast<sb::RemoteInstance*> (ext->getAudioPluginInstance());
               if (r == nullptr) return "not hosted by a helper" + (ext->getLoadError().isNotEmpty() ? ": " + ext->getLoadError() : juce::String());
               report.add ("        " + juce::String (r->getParameters().size()) + " parameters; helper " + juce::String (r->helperPid()));
               return r->isRunning() && r->getParameters().size() >= 1 ? juce::String() : juce::String ("its helper has stopped: " + r->howItStopped());
           }, 3000);
        S ("Own process (Mac): its editor opened from its slot: the Audio Unit's window is the helper's, and it shows", [this]
           {
               if (ownAu != nullptr) tonkori::ui::togglePluginWindow (*ownAu);
           },
           [this]
           {
               auto* ext = dynamic_cast<te::ExternalPlugin*> (ownAu.get());
               auto* r = ext != nullptr ? dynamic_cast<sb::RemoteInstance*> (ext->getAudioPluginInstance()) : nullptr;
               const auto w = r != nullptr ? r->windowState() : juce::ValueTree();
               if (! w.isValid()) return juce::String ("the helper did not say what its window is doing");
               report.add ("        its window is " + w["width"].toString() + " x " + w["height"].toString() + "; it floats over Tonkori: "
                               + ((bool) w["floating"] ? "yes" : "no") + "; the helper is the application in front: " + ((bool) w["inFront"] ? "yes" : "no"));
               const bool ok = (bool) w["showing"] && (int) w["width"] > 50 && (int) w["height"] > 30 && r->isRunning();
               tonkori::ui::togglePluginWindow (*ownAu);                // closed again, as it was opened
               return ok ? juce::String() : juce::String ("no window");
           }, 3000);
        }

        S ("Own process: saved; a new session closes this one, and every helper leaves by itself", [this]
           {
               if (auto* tr = edit() != nullptr ? &edit()->getTransport() : nullptr) tr->stop (false, false);
               ownPids.clear();
               for (auto* r : ownRemotes()) ownPids.add (r->helperPid());
               invoke (Cmd::save);
               ownSession = current();
               ownPlugin = nullptr;
               ownAu = nullptr;
               answer (sessions().getChildFile ("Own Process Two"));
               invoke (Cmd::newSet);
           },
           [this]
           {
               int left = 0;
               for (auto id : ownPids) left += sb::Reaper::exists (id) ? 1 : 0;
               if (! current().getFileName().startsWith ("Own Process Two")) return juce::String ("the new session did not open");
               return ! ownPids.isEmpty() && left == 0 ? juce::String() : juce::String (left) + " of " + juce::String (ownPids.size()) + " helper processes are still there";
           }, 2500);

        S ("Own process: the saved session opens with what it had in helpers again, settings kept", [this]
           {
               ownHad = ownPids.size();
               answer (ownSession);
               invoke (Cmd::openSet);
           },
           [this]
           {
               if (tracks().isEmpty() || tracks()[0]->pluginList.size() == 0) return juce::String ("the session did not open (" + current().getFileName() + ")");
               auto& list = tracks()[0]->pluginList;
               for (int i = 0; i < list.size(); ++i)
                   if (auto* p = list[i]; p != nullptr && sb::runsInOwnProcess (*p) && p->getName().containsIgnoreCase ("Limiter")) ownPlugin = p;
               if (const auto problem = ownProblem(); problem.isNotEmpty()) return problem;
               int running = 0;
               for (auto* r : ownRemotes()) running += r->isRunning() ? 1 : 0;
               if (running != ownHad) return juce::String (running) + " of " + juce::String (ownHad) + " inserts run in helpers";
               return std::abs (ownInputValue() - ownIn12) < 0.001f ? juce::String() : "its input moved (" + juce::String (ownInputValue(), 3) + ")";
           }, 3500);

        // The engine keeps a removed insert until the session's next change (it holds the playback graph that had it
        // until it builds another), so the helper leaves then: the next edit here is a clip.
        S ("Own process: the Limiter removed; with the session's next change the engine lets it go, and its helper leaves", [this]
           {
               if (auto* r = ownRemote()) ownOldPid = r->helperPid();
               ownRemoved = ownPlugin.get();
               transaction ("remove");
               if (ownPlugin != nullptr) ownPlugin->deleteFromParent();
               ownPlugin = nullptr;
               juce::Timer::callAfterDelay (700, [this]
               {
                   if (tracks().isEmpty()) return;
                   transaction ("next change");
                   tracks()[0]->insertWaveClip ("Tone 2", tone, { { te::TimePosition::fromSeconds (5.0), te::TimePosition::fromSeconds (6.0) }, {} }, false);
               });
           },
           [this]
           {
               if (ownOldPid > 0 && ! sb::Reaper::exists (ownOldPid)) return juce::String();
               auto* still = ownRemoved.get();
               return "its process is still there" + (still != nullptr ? " (the insert is still held: " + juce::String (still->getReferenceCount()) + " references)" : juce::String());
           }, 3500);
    }
    te::Plugin::Ptr ownAu;
    te::SafeSelectable<te::Plugin> ownRemoved;
    juce::Array<int> ownPids;
    int ownHad = 0;

    /** Every insert of the first track that runs in a helper. */
    juce::Array<tonkori::sandbox::RemoteInstance*> ownRemotes()
    {
        juce::Array<tonkori::sandbox::RemoteInstance*> all;
        if (tracks().isEmpty()) return all;
        auto& list = tracks()[0]->pluginList;
        for (int i = 0; i < list.size(); ++i)
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (list[i]))
                if (auto* r = dynamic_cast<tonkori::sandbox::RemoteInstance*> (ext->getAudioPluginInstance())) all.add (r);
        return all;
    }
   #else
    void buildOwnProcessScript() {}
   #endif

    //==============================================================================
    // The MIDI robot (build 49): Convert to MIDI from a clip's right-click, the MIDI editor on the result, and MIDI files
    // dropped onto a MIDI track, onto an audio track and below the tracks.
    static const std::vector<int>& melodyNotes() { static const std::vector<int> n { 57, 60, 64, 67, 69, 67, 64, 60 }; return n; }

    te::MidiClip* midiClipOn (int trackIndex, int clipIndex = 0)
    {
        auto all = tracks();
        if (trackIndex < 0 || trackIndex >= all.size()) return nullptr;
        int k = 0;
        for (auto* c : all[trackIndex]->getClips())
            if (auto* m = dynamic_cast<te::MidiClip*> (c)) { if (k++ == clipIndex) return m; }
        return nullptr;
    }

    int firstPitch = 0, dockHeightBefore = 0;
    void buildSpectralScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Spectral Robot")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Spectral Robot") ? juce::String() : juce::String ("no session"); }, 1000);
        #include "RobotSpectral.inc"
    }

    void buildNomosScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("Nomos Robot")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("Nomos Robot") ? juce::String() : juce::String ("no session"); }, 1000);
        S ("A track", [this] { transaction ("track"); edit()->ensureNumberOfAudioTracks (1); }, [this] { return tracks().isEmpty() ? juce::String ("no track") : juce::String(); }, 600);
        #include "RobotNomos.inc"
    }

    void buildMidiScript()
    {
        S ("New Session", [this] { answer (sessions().getChildFile ("MIDI Robot")); invoke (Cmd::newSet); },
           [this] { return current().getFileName().startsWith ("MIDI Robot") ? juce::String() : juce::String ("no session"); }, 1000);
        S ("A recorded phrase on a track (A3 C4 E4 G4 A4 G4 E4 C4, with harmonics, vibrato and room noise)", [this]
           {
               transaction ("melody");
               edit()->ensureNumberOfAudioTracks (1);
               tracks()[0]->setName ("Phrase");
               tracks()[0]->insertWaveClip ("Phrase", melody, { { te::TimePosition(), te::TimePosition::fromSeconds (4.2) }, {} }, false);
           },
           [this] { return tracks().size() == 1 && tracks()[0]->getClips().size() == 1 ? juce::String() : juce::String ("no clip"); }, 600);

        S ("Right-click the clip > Convert to MIDI > Convert Melody to MIDI: the notes are on a new track right under it", [this]
           {
               dialogsSeen.clear();
               auto* clip = tracks()[0]->getClips().getFirst();
               mc.selectionManager.selectOnly (clip);
               mc.view->runCommand ("Convert Melody to MIDI");
           },
           [this]
           {
               if (tracks().size() != 2) return "tracks: " + juce::String (tracks().size()) + " (2 expected)";
               if (! tracks()[1]->getName().contains ("Melody MIDI")) return "the track under the phrase is '" + tracks()[1]->getName() + "'";
               // the phrase plays on: Mute Source is off here. Main's runs 307, 310 and 332: a robot before this one left
               // it on, this Convert muted the phrase, and every later render of it (Cmd-J, Separate Stems) was silent
               if (auto* src = tracks()[0]->getClips().getFirst(); src != nullptr && (src->isMuted() || tracks()[0]->isMuted (false)))
                   return juce::String ("the phrase was muted by the conversion: Mute Source When Converting to MIDI is ")
                          + (mc.props().getBoolValue ("tkMidiMuteSource", false) ? "on (left on by a robot before this one?)" : "off");
               auto* mcl = midiClipOn (1);
               if (mcl == nullptr) return juce::String ("no MIDI clip on the new track");
               auto& notes = mcl->getSequence().getNotes();
               juce::String found;
               int right = 0;
               std::vector<bool> used (melodyNotes().size(), false);
               for (auto* n : notes)
               {
                   const double t = n->getEditStartTime (*mcl).inSeconds();
                   found << " " << tonkori::notes::noteName (n->getNoteNumber()) << "@" << juce::String (t, 2);
                   const int k = juce::roundToInt (std::floor ((t + 0.08) / 0.5));
                   if (k >= 0 && k < (int) used.size() && ! used[(size_t) k] && std::abs (t - k * 0.5) < 0.08 && n->getNoteNumber() == melodyNotes()[(size_t) k])
                   { used[(size_t) k] = true; ++right; }
               }
               report.add ("        converted:" + found);
               screenshot ("arrange-converted");               // the notes must read on the clip, not look empty
               if (right < 7 || notes.size() > 10)
                   return juce::String (right) + " of 8 notes right, " + juce::String (notes.size()) + " notes in all:" + found;
               return juce::String();
           }, 6000);

        S ("The converted clip opens in the MIDI editor, its notes in view", [this]
           {
               if (auto* mcl = midiClipOn (1)) mc.openMidiEditor (*mcl, 0);
           },
           [this]
           {
               if (! mc.midiEditorShowing()) return juce::String ("no MIDI editor");
               screenshot ("midi-converted");
               return juce::String();
           }, 1500);
        // build 49: the editor, as Live's clip view
        S ("The MIDI editor's panel: Transform, Generate and Notes pressed in turn, ten times round, each page there and the right one lit", [this]
           {
               panelPresses.clear();
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) { panelPresses = "no editor"; return; }
               auto& panel = e->getPanel();
               // as a hand does it: a press and a release on the button (it ended the app, 27 Dec: the owner's report)
               for (int round = 0; round < 10; ++round)
                   for (auto [name, page] : std::vector<std::pair<const char*, int>> { { "Transform", 1 }, { "Generate", 2 }, { "Notes", 0 } })
                   {
                       juce::Button* b = nullptr;
                       for (auto* c : panel.getChildren()) if (auto* x = dynamic_cast<juce::Button*> (c)) if (x->getButtonText() == name) b = x;
                       if (b == nullptr) { panelPresses = juce::String ("no ") + name + " button"; return; }
                       pointer (*b, b->getLocalBounds().getCentre().toFloat());
                       if (panel.getTab() != page || ! b->getToggleState()) { panelPresses = juce::String (name) + " pressed, and the page is " + juce::String (panel.getTab()); return; }
                   }
           },
           [this] { return panelPresses; }, 500);
        S ("The editor opens docked under the arrangement, the clip's length across and its notes in view", [] {},
           [this]
           {
               if (mc.clipDock == nullptr || ! mc.clipDock->isVisible()) return juce::String ("not docked");
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               auto& st = e->getState();
               const auto cb = st.clipBeats();
               const double x0 = (cb.getStart() - st.viewStart) * st.pxPerBeat, x1 = (cb.getEnd() - st.viewStart) * st.pxPerBeat;
               if (x0 < -1 || x1 > st.viewWidth + 1 || x1 - x0 < st.viewWidth * 0.8)
                   return "the clip spans " + juce::String (x0, 0) + " to " + juce::String (x1, 0) + " px of " + juce::String (st.viewWidth, 0);
               screenshot ("midi-docked");
               return juce::String();
           }, 800);
        // Build 63: the keys at the editor's side go down with the clip's notes as it plays, and come back up
        S ("Keyboard: as the clip plays, the keys of its sounding notes go down (photographed), and come up when it stops", [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr || edit() == nullptr) return;
               auto& st = e->getState();
               // play from just inside the clip's first note
               double first = 1.0e9;
               for (auto* n : st.seq().getNotes()) first = juce::jmin (first, n->getStartBeat().inBeats());
               const double beat = st.editBeatOf (first) + 0.05;
               edit()->getTransport().setPosition (edit()->tempoSequence.toTime (te::BeatPosition::fromBeats (beat)));
               edit()->getTransport().play (false);
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               auto& kb = e->keyboard();
               int down = 0;
               double deepest = 0.0;
               for (int p = 0; p < 128; ++p) { const double d = kb.keyDepth (p); if (d > 0.2) ++down; deepest = juce::jmax (deepest, d); }
               {
                   juce::FileOutputStream o (out.getChildFile ("midi-keyboard-playing.png"));
                   if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (kb.createComponentSnapshot (kb.getLocalBounds(), true, 3.0f), o); }
               }
               log ("  " + juce::String (down) + " keys down, the deepest at " + juce::String (deepest, 2) + " of their travel");
               edit()->getTransport().stop (false, false);
               return down > 0 ? juce::String() : juce::String ("no key went down while the clip played");
           }, 900);
        S ("Keyboard: stopped, every key is back up", [] {},
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               for (int p = 0; p < 128; ++p) if (std::abs (e->keyboard().keyDepth (p)) > 0.02) return "key " + juce::String (p) + " still down";
               return juce::String();
           }, 600);
        S ("Keyboard: a key clicked with the mouse goes down and stays down while the button is held", [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               auto& kb = e->keyboard();
               auto source = juce::Desktop::getInstance().getMainMouseSource();
               const auto now = juce::Time::getCurrentTime();
               const juce::Point<float> p (kb.getWidth() * 0.8f, kb.getHeight() * 0.5f);
               kb.mouseDown (juce::MouseEvent (source, p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure,
                                               0.0f, 0.0f, 0.0f, 0.0f, &kb, &kb, now, p, now, 1, false));
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               int down = 0;
               for (int p = 0; p < 128; ++p) if (e->keyboard().keyDepth (p) > 0.2) ++down;
               return down == 1 ? juce::String() : "keys down after 600 ms of holding: " + juce::String (down);
           }, 600);
        S ("Keyboard: released, the key springs back up", [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               auto& kb = e->keyboard();
               auto source = juce::Desktop::getInstance().getMainMouseSource();
               const auto now = juce::Time::getCurrentTime();
               const juce::Point<float> p (kb.getWidth() * 0.8f, kb.getHeight() * 0.5f);
               kb.mouseUp (juce::MouseEvent (source, p, {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &kb, &kb, now, p, now, 1, false));
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               for (int p = 0; p < 128; ++p) if (std::abs (e->keyboard().keyDepth (p)) > 0.02) return "key " + juce::String (p) + " still down";
               return juce::String();
           }, 500);
        S ("Editor keys: Cmd-A, 0 deactivates every note, 0 again brings them back", [this]
           {
               auto* e = mc.currentMidiEditor();
               e->keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 'a'));
               e->keyPressed (juce::KeyPress ('0', 0, '0'));
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               int muted = 0, all = 0;
               for (auto* n : e->getState().seq().getNotes()) { ++all; muted += n->isMute(); }
               e->keyPressed (juce::KeyPress ('0', 0, '0'));
               int after = 0;
               for (auto* n : e->getState().seq().getNotes()) after += n->isMute();
               return muted == all && all > 0 && after == 0 ? juce::String() : juce::String (muted) + " of " + juce::String (all) + " deactivated, then " + juce::String (after);
           }, 500);
        S ("Editor keys: up a semitone, Shift-up an octave, Cmd-Z twice puts them back", [this]
           {
               auto* e = mc.currentMidiEditor();
               firstPitch = e->getState().seq().getNotes()[0]->getNoteNumber();
               e->keyPressed (juce::KeyPress (juce::KeyPress::upKey, 0, 0));
               e->keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               const int moved = e->getState().seq().getNotes()[0]->getNoteNumber();
               e->keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 'z'));
               e->keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 'z'));
               const int back = e->getState().seq().getNotes()[0]->getNoteNumber();
               return moved == firstPitch + 13 && back == firstPitch ? juce::String()
                    : "from " + juce::String (firstPitch) + " to " + juce::String (moved) + ", back to " + juce::String (back);
           }, 500);
        S ("Editor keys: Cmd-G groups the selected notes (one plays each pass), Cmd-Shift-G ungroups", [this]
           {
               auto* e = mc.currentMidiEditor();
               e->keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 'a'));
               e->keyPressed (juce::KeyPress ('g', juce::ModifierKeys::commandModifier, 'g'));
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               bool grouped = true;
               for (auto* n : st.seq().getNotes()) grouped = grouped && tonkori::notevar::groupOf (*n) == 1;
               const bool variants = st.clip->state.hasProperty (tonkori::notevar::variantsProp);
               e->keyPressed (juce::KeyPress ('g', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 'g'));
               bool ungrouped = true;
               for (auto* n : st.seq().getNotes()) ungrouped = ungrouped && tonkori::notevar::groupOf (*n) == 0;
               return grouped && variants && ungrouped && ! st.clip->state.hasProperty (tonkori::notevar::variantsProp) ? juce::String()
                    : juce::String ("grouped ") + (grouped ? "yes" : "no") + ", variations " + (variants ? "yes" : "no") + ", ungrouped " + (ungrouped ? "yes" : "no");
           }, 500);
        S ("Editor: Cmd-Opt-E makes the dock fill most of the window, and back", [this]
           {
               dockHeightBefore = mc.clipDock->getHeight();
               mc.currentMidiEditor()->keyPressed (juce::KeyPress ('e', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier, 'e'));
           },
           [this]
           {
               const int large = mc.clipDock->getHeight();
               screenshot ("midi-dock-large");
               mc.currentMidiEditor()->keyPressed (juce::KeyPress ('e', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier, 'e'));
               const int back = mc.clipDock->getHeight();
               // "most of the window": taller than before and over half the window (a small screen, as on the build
               // Mac, leaves less room to grow than a tall one)
               return large > dockHeightBefore && large * 2 > mc.getHeight() && back == dockHeightBefore ? juce::String()
                    : juce::String (dockHeightBefore) + " px, large " + juce::String (large) + " of a " + juce::String (mc.getHeight()) + " px window, back " + juce::String (back);
           }, 600);
        S ("Editor: Window pops it out into a window of its own, Dock puts it back", [this]
           {
               if (auto* e = mc.currentMidiEditor()) if (e->onPopOut) e->onPopOut();
           },
           [this]
           {
               const bool windowed = mc.midiEditorWindow != nullptr && mc.midiEditorWindow->isVisible() && (mc.clipDock == nullptr || ! mc.clipDock->isVisible());
               mc.dockMidiEditor (true);
               const bool docked = mc.clipDock != nullptr && mc.clipDock->isVisible();
               return windowed && docked ? juce::String() : juce::String ("windowed ") + (windowed ? "yes" : "no") + ", docked again " + (docked ? "yes" : "no");
           }, 1200);
        // build 49: step input (Logic, Cubase): Step on, a chord, a rest, a note; then from the keyboard itself
        S ("Editor: Step input writes a played chord at the step cursor, Right arrow leaves a rest, held keys and Right make a note longer, held keys and Left take it back", [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               stepNotesBefore = st.seq().getNumNotes();
               stepRoutedBefore = false;
               for (auto* in : st.edit.getAllInputDevices())
                   if (in->getInputDevice().getDeviceType() == te::InputDevice::virtualMidiDevice && in->getTargets().contains (st.clip->getTrack()->itemID)) stepRoutedBefore = true;
               e->setStepInput (true);
               stepStart = st.stepCursor;
               e->playNotes ({ 60, 64, 67 }, { 100, 90, 80 });
               e->playNotes ({}, {}, { 60, 64, 67 });
               e->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));                 // a rest
               e->playNotes ({ 72 }, { 110 });                                            // held ...
               e->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));                 // ... and a step longer
               e->playNotes ({}, {}, { 72 });
               e->playNotes ({ 74 }, { 70 });                                             // held ...
               e->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));                  // ... and taken back
               e->playNotes ({}, {}, { 74 });
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               screenshot ("midi-step-input");
               const double g = st.grid();
               int chord = 0, longer = 0, takenBack = 0;
               for (auto* n : st.seq().getNotes())
               {
                   const double at = st.editBeatOf (n->getStartBeat().inBeats());
                   if (std::abs (at - stepStart) < 1e-6 && (n->getNoteNumber() == 60 || n->getNoteNumber() == 64 || n->getNoteNumber() == 67)) ++chord;
                   if (std::abs (at - (stepStart + 2 * g)) < 1e-6 && n->getNoteNumber() == 72 && n->getVelocity() == 110
                        && std::abs (n->getLengthBeats().inBeats() - 1.95 * g) < 1e-6) ++longer;
                   takenBack += n->getNoteNumber() == 74;
               }
               const bool cursor = std::abs (st.stepCursor - (stepStart + 4 * g)) < 1e-6;
               return chord == 3 && longer == 1 && takenBack == 0 && cursor && st.seq().getNumNotes() == stepNotesBefore + 4 ? juce::String()
                    : "chord " + juce::String (chord) + "/3, two-step note after the rest " + juce::String (longer) + "/1, taken back " + (takenBack == 0 ? "yes" : "no")
                      + ", cursor " + juce::String (st.stepCursor - stepStart, 3) + " beats on (" + juce::String (4 * g, 3) + " expected)";
           }, 600);
        S ("Step input from the keyboard itself: a note played on the MIDI input goes in at the cursor; Step off, undo takes them all out", [this]
           {
               auto& dm = mc.engine.getDeviceManager();
               stepDevice = nullptr;
               for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
                   if (auto d = dm.getMidiInDevice (i); d != nullptr && d->isEnabled() && d->getDeviceType() == te::InputDevice::virtualMidiDevice) { stepDevice = d; break; }
               if (stepDevice == nullptr) return;
               stepNotesMid = mc.currentMidiEditor()->getState().seq().getNumNotes();
               auto dev = stepDevice;
               dev->handleIncomingMidiMessage (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 96), dev->getMPESourceID());
               juce::Timer::callAfterDelay (150, [dev] { dev->handleIncomingMidiMessage (juce::MidiMessage::noteOff (1, 62), dev->getMPESourceID()); });
           },
           [this]
           {
               if (stepDevice == nullptr) return juce::String ("no MIDI input in this environment");
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               const int added = st.seq().getNumNotes() - stepNotesMid;
               bool at = false;
               for (auto* n : st.seq().getNotes())
                   at = at || (n->getNoteNumber() == 62 && n->getVelocity() == 96 && std::abs (st.editBeatOf (n->getStartBeat().inBeats()) - (stepStart + 4 * st.grid())) < 1e-6);
               e->setStepInput (false);
               bool routedBack = true;                 // the keyboard plays what it played before Step
               for (auto* in : st.edit.getAllInputDevices())
                   if (in->getInputDevice().getDeviceType() == te::InputDevice::virtualMidiDevice && in->getTargets().contains (st.clip->getTrack()->itemID) && ! stepRoutedBefore)
                       routedBack = false;
               for (int i = 0; i < 12 && st.seq().getNumNotes() != stepNotesBefore; ++i) st.um()->undo();
               const bool undone = st.seq().getNumNotes() == stepNotesBefore;
               return added == 1 && at && ! st.stepInput && routedBack && undone ? juce::String()
                    : "added " + juce::String (added) + (at ? " at the cursor" : " (not at the cursor)") + ", step " + (st.stepInput ? "still on" : "off")
                      + ", input put back " + (routedBack ? "yes" : "no") + ", undo " + (undone ? "yes" : "no");
           }, 800);
        S ("Editor lane: Poly pressure draws a curve inside the selected note, one per key", [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               st.lane = te::MidiControllerEvent::aftertouchType;
               auto* n = st.seq().getNotes().getFirst();
               if (n == nullptr) return;
               st.selectOnly (n);
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               auto* n = st.seq().getNotes().getFirst();
               if (n == nullptr) return juce::String ("no note to draw on");
               auto& lane = e->getLane();
               const double s0 = st.editBeatOf (n->getStartBeat().inBeats()), s1 = s0 + n->getLengthBeats().inBeats();
               st.begin ("Draw poly pressure");
               tonkori::midiedit::Geometry geo { st };
               lane.drawLine ({ geo.xOf (s0) - 20.0f, lane.getHeight() * 0.2f }, { geo.xOf (s1) + 20.0f, lane.getHeight() * 0.8f });
               int mine = 0, others = 0;
               for (auto* c : st.seq().getControllerEvents())
                   if (c->getType() == te::MidiControllerEvent::aftertouchType) (c->getMetadata() == n->getNoteNumber() ? mine : others) += 1;
               screenshot ("midi-poly-pressure");
               const auto ms = st.seq().exportToPlaybackMidiSequence (*st.clip, te::MidiList::TimeBase::beatsRaw, false);
               int played = 0;
               for (auto* m : ms) played += m->message.isAftertouch() && m->message.getNoteNumber() == n->getNoteNumber();
               st.um()->undo();
               st.lane = tonkori::midiedit::EditorState::laneVelocity;
               st.changed();
               return mine >= 2 && others == 0 && played == mine ? juce::String()
                    : juce::String (mine) + " points on the note, " + juce::String (others) + " elsewhere, " + juce::String (played) + " played as poly aftertouch";
           }, 600);
        // build 49: chord names, note colours, drawing shapes, the velocity frame (the best of Cubase, Logic, Studio One)
        S ("Chord names over the notes: C, Am and G/B struck as chords are named over them; clicking Am selects its notes", [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               st.begin ("Chords for the robot");
               st.clip->setEnd (st.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (st.clipBeats().getStart() + 12.0)), true);
               const double at = st.contentBeatOf (st.clipBeats().getStart()) + 8.0;
               for (auto [p, b] : std::vector<std::pair<int, double>> { { 60, 0 }, { 64, 0 }, { 67, 0 }, { 57, 1 }, { 60, 1 }, { 64, 1 }, { 47, 2 }, { 55, 2 }, { 62, 2 }, { 67, 2 } })
                   st.seq().addNote (p, te::BeatPosition::fromBeats (at + b), te::BeatDuration::fromBeats (1.0), 30 + p, 0, st.um());
               st.fitTime();
               e->showChordNames (true);
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               screenshot ("midi-chords");
               juce::StringArray got;
               for (auto& sp : e->getChordStrip().spans()) got.add (sp.name + "@" + juce::String (sp.start - st.clipBeats().getStart(), 1));
               const bool names = got.joinIntoString (" ") == "C@8.0 Am@9.0 G/B@10.0";
               for (auto& sp : e->getChordStrip().spans()) if (sp.name == "Am") e->getChordStrip().selectChord (sp);
               std::set<int> sel;
               for (auto* n : st.selection()) sel.insert (n->getNoteNumber());
               const bool picked = sel == std::set<int> { 57, 60, 64 } && st.selection().size() == 3;
               return names && picked && e->getChordStrip().isVisible() ? juce::String()
                    : "chords " + got.joinIntoString (" ") + (picked ? "" : ", Am did not select its 3 notes") + (e->getChordStrip().isVisible() ? "" : ", strip hidden");
           }, 600);
        S ("Note colours: by velocity, soft notes are blue and loud ones red; by pitch, each note name has its own hue", [this]
           {
               mc.currentMidiEditor()->setNoteColours (1);
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               screenshot ("midi-colours-velocity");
               te::MidiNote* soft = nullptr; te::MidiNote* loud = nullptr; te::MidiNote* c = nullptr; te::MidiNote* g = nullptr;
               for (auto* n : st.seq().getNotes())
               {
                   if (n->getNoteNumber() == 47) soft = n;           // velocity 77
                   if (n->getNoteNumber() == 67) loud = n;           // velocity 97
                   if (n->getNoteNumber() == 60) c = n;
                   if (n->getNoteNumber() == 55) g = n;
               }
               if (soft == nullptr || loud == nullptr || c == nullptr || g == nullptr) return juce::String ("chord notes missing");
               const auto base = tonkori::midiedit::clipColour (st);
               const auto hs = tonkori::midiedit::noteFill (*soft, base, false).getHue(), hl = tonkori::midiedit::noteFill (*loud, base, false).getHue();
               e->setNoteColours (2);
               screenshot ("midi-colours-pitch");
               const auto hc = tonkori::midiedit::noteFill (*c, base, false).getHue(), hg = tonkori::midiedit::noteFill (*g, base, false).getHue();
               e->setNoteColours (0);
               return hs > hl && std::abs (hc - hg) > 0.2f ? juce::String()
                    : "velocity hues " + juce::String (hs, 2) + " (soft) and " + juce::String (hl, 2) + " (loud); pitch hues C " + juce::String (hc, 2) + ", G " + juce::String (hg, 2);
           }, 600);
        S ("Drawing shapes: a sine drawn in the Modulation lane swings about where the drag began, a period every four grid steps", [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               st.lane = 1;
               st.drawShape = tonkori::midi::DrawShape::sine;
               st.changed();
               auto& lane = e->getLane();
               tonkori::midiedit::Geometry geo { st };
               const double b0 = st.clipBeats().getStart() + 8.0;
               st.begin ("Draw a sine");
               lane.drawShape ({ geo.xOf (b0), lane.getHeight() * 0.5f }, { geo.xOf (b0 + 2.0), lane.getHeight() * 0.15f });
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               auto& lane = e->getLane();
               screenshot ("midi-shape-sine");
               std::map<double, int> pts;
               for (auto* c : st.seq().getControllerEvents())
                   if (c->getType() == 1) pts[std::round ((st.editBeatOf (c->getBeatPosition().inBeats()) - st.clipBeats().getStart() - 8.0) * 1000.0) / 1000.0] = c->getControllerValue() >> 7;
               const double period = st.grid() * 4.0;
               const int mid = lane.valueAt (lane.getHeight() * 0.5f) >> 7, top = lane.valueAt (lane.getHeight() * 0.15f) >> 7;
               auto near = [&] (double b, int want) { auto it = pts.find (std::round (b * 1000.0) / 1000.0); return it != pts.end() && std::abs (it->second - want) <= 2; };
               const bool shape = near (0.0, mid) && near (period * 0.25, top) && near (period * 0.5, mid) && near (period * 0.75, mid - (top - mid));
               st.um()->undo();
               st.lane = tonkori::midiedit::EditorState::laneVelocity;
               st.drawShape = tonkori::midi::DrawShape::free;
               st.changed();
               return shape && pts.size() >= 30 ? juce::String()
                    : juce::String ((int) pts.size()) + " points; at 0, 1/4, 1/2, 3/4 of a period: " + juce::String (pts.count (0.0) ? pts[0.0] : -1) + " "
                      + juce::String (pts.count (std::round (period * 250.0) / 1000.0) ? pts[std::round (period * 250.0) / 1000.0] : -1) + " (mid " + juce::String (mid) + ", top " + juce::String (top) + ")";
           }, 600);
        S ("The velocity frame: with notes selected, its top handle scales their velocities, its bottom lifts the soft ones, a corner tilts them", [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               st.lane = tonkori::midiedit::EditorState::laneVelocity;
               // the G/B chord's four notes, 40 60 80 100 from the bottom up, a sixteenth apart (a strum)
               st.begin ("Velocities for the robot");
               std::vector<te::MidiNote*> strum;
               for (auto* n : st.seq().getNotes()) if (std::abs (st.editBeatOf (tonkori::midi::start (n)) - st.clipBeats().getStart() - 10.0) < 1e-6) strum.push_back (n);
               std::sort (strum.begin(), strum.end(), [] (auto* a, auto* b) { return a->getNoteNumber() < b->getNoteNumber(); });
               st.selected.clear();
               for (size_t i = 0; i < strum.size(); ++i)
               {
                   strum[i]->setStartAndLength (te::BeatPosition::fromBeats (strum[i]->getStartBeat().inBeats() + 0.25 * (double) i), strum[i]->getLengthBeats(), st.um());
                   strum[i]->setVelocity (40 + 20 * (int) i, st.um());
                   st.selected.insert (strum[i]);
               }
               st.changed();
               frameNotes = strum;
               e->getLane().transformVelocities (2, 20);
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               auto& st = e->getState();
               auto vels = [this] { juce::StringArray v; for (auto* n : frameNotes) v.add (juce::String (n->getVelocity())); return v.joinIntoString (" "); };
               const auto scaled = vels();
               e->getLane().transformVelocities (4, 20);
               const auto lifted = vels();
               e->getLane().transformVelocities (3, -20);
               screenshot ("midi-velocity-frame");
               const auto tilted = vels();
               for (int i = 0; i < 5; ++i) st.um()->undo();         // tilt, lift, scale, the strum, the chords
               st.selected.clear();
               st.changed();
               return scaled == "40 67 93 120" && lifted == "60 80 100 120" && tilted == "60 73 87 100" ? juce::String()
                    : "scaled " + scaled + " (40 67 93 120), lifted " + lifted + " (60 80 100 120), tilted " + tilted + " (60 73 87 100)";
           }, 600);
        S ("Close the MIDI editor", [this] { mc.closeMidiEditor(); },
           [] { return juce::String(); }, 400);

        S ("A MIDI file dropped onto the MIDI track's timeline lands on that track, where it was dropped", [this]
           {
               dialogsSeen.clear();
               mc.arrange->onFilesDropped ({ midi.getFullPathName() }, te::TimePosition::fromSeconds (6.0), tracks()[1]);
           },
           [this]
           {
               if (dialogsSeen.contains ("Import failed")) return juce::String ("'Import failed' (read as audio)");
               if (tracks().size() != 2) return "tracks: " + juce::String (tracks().size()) + " (the file went to a new track)";
               auto* dropped = midiClipOn (1, 1);
               if (dropped == nullptr) return juce::String ("no second MIDI clip on the MIDI track");
               const double at = dropped->getPosition().getStart().inSeconds();
               if (dropped->getSequence().getNumNotes() != 8 || std::abs (at - 6.0) > 0.01)
                   return juce::String (dropped->getSequence().getNumNotes()) + " notes at " + juce::String (at, 3) + " s (8 at 6 s expected)";
               return juce::String();
           }, 1500);

        S ("A MIDI file dropped onto the audio track goes to a new MIDI track right under it", [this]
           {
               dialogsSeen.clear();
               mc.arrange->onFilesDropped ({ midi.getFullPathName() }, te::TimePosition::fromSeconds (1.0), tracks()[0]);
           },
           [this]
           {
               if (dialogsSeen.contains ("Import failed")) return juce::String ("'Import failed' (read as audio)");
               if (tracks().size() != 3) return "tracks: " + juce::String (tracks().size()) + " (3 expected)";
               auto* m = midiClipOn (1);
               if (m == nullptr || m->getSequence().getNumNotes() != 8) return juce::String ("no new MIDI track with the file's 8 notes right under the audio track");
               if (std::abs (m->getPosition().getStart().inSeconds() - 1.0) > 0.01) return juce::String ("not where it was dropped");
               return juce::String();
           }, 1500);

        S ("A MIDI file dropped below the tracks goes to a new track at the end", [this]
           {
               dialogsSeen.clear();
               mc.arrange->onFilesDropped ({ midi.getFullPathName() }, te::TimePosition::fromSeconds (2.0), nullptr);
           },
           [this]
           {
               if (dialogsSeen.contains ("Import failed")) return juce::String ("'Import failed'");
               if (tracks().size() != 4) return "tracks: " + juce::String (tracks().size()) + " (4 expected)";
               auto* m = midiClipOn (3);
               return m != nullptr && m->getSequence().getNumNotes() == 8 ? juce::String() : juce::String ("no new track at the end with the file's 8 notes");
           }, 1500);

        // build 49: group tracks
        S ("Select the phrase and the MIDI track under it, Cmd-G: a group track above them, both playing into it", [this]
           {
               auto all = tracks();
               mc.selectionManager.selectOnly (all[0]);
               mc.selectionManager.addToSelection (all[1]);
               mc.view->runCommand ("Group Tracks");
           },
           [this]
           {
               auto all = tracks();
               if (all.size() != 5) return "tracks: " + juce::String (all.size()) + " (5 expected: the group and the four)";
               if (! tonkori::groups::isGroup (*all[0])) return "the first track is '" + all[0]->getName() + "', not a group";
               if (tonkori::groups::groupOf (*all[1]) != all[0] || tonkori::groups::groupOf (*all[2]) != all[0] || tonkori::groups::groupOf (*all[3]) != nullptr)
                   return juce::String ("the group does not hold exactly the two chosen tracks");
               if (all[1]->getOutput().getDestinationTrack() != all[0]) return juce::String ("the phrase does not play into the group");
               if (mc.mixer != nullptr) mc.mixer->repaint();
               screenshot ("group");
               return juce::String();
           }, 1200);
        S ("Fold the group: its two tracks hide in the timeline and the mixer, the group shows their clips", [this]
           { mc.view->runCommand ("Fold / Unfold Group"); },
           [this]
           {
               const auto shown = tonkori::groups::visibleTracks (*edit());
               if (shown.size() != 3) return "shown: " + juce::String (shown.size()) + " tracks (3 expected)";
               screenshot ("group-folded");
               return juce::String();
           }, 1000);
        S ("Unfold, then Cmd-Shift-G: the group goes, the tracks play to the master again", [this]
           {
               mc.view->runCommand ("Fold / Unfold Group");
               mc.selectionManager.selectOnly (tracks()[0]);
               mc.view->runCommand ("Ungroup Tracks");
           },
           [this]
           {
               auto all = tracks();
               if (all.size() != 4) return "tracks: " + juce::String (all.size()) + " (4 expected)";
               for (auto* t : all) if (! t->getOutput().usesDefaultAudioOut() || tonkori::groups::isGroup (*t)) return "'" + t->getName() + "' does not play to the master";
               return juce::String();
           }, 1000);

        // build 49: consolidate
        S ("Select both clips on the MIDI track, Cmd-J: one MIDI clip with all 16 notes", [this]
           {
               te::SelectableList l;
               for (auto* c : tracks()[2]->getClips()) l.add (c);
               mc.selectionManager.select (l);
               mc.view->runCommand ("Consolidate");
           },
           [this]
           {
               auto clips = tracks()[2]->getClips();
               if (clips.size() != 1) return juce::String (clips.size()) + " clips on the MIDI track (1 expected)";
               auto* m = dynamic_cast<te::MidiClip*> (clips.getFirst());
               return m != nullptr && m->getSequence().getNumNotes() == 16 ? juce::String() : juce::String ("not one MIDI clip with 16 notes");
           }, 1200);
        S ("Split the phrase twice, turn the middle piece down 6 dB, Cmd-J: one clip, rendered into Audio Files", [this]
           {
               transaction ("split");
               auto* t = tracks()[0];
               // Build 70: on the build Mac this render came out silent (peak -100 dBFS) in every run, and the stems
               // Separate Stems made from it were not numbers; rendered first by the robot (before Cmd-J, whole and
               // split), it came out right, and so did Cmd-J after it. A render stops the transport: so the state is
               // noted here, and the robot renders nothing before Cmd-J
               consolidatePlaying = edit()->getTransport().isPlaying();
               consolidateProbe = juce::String ("the transport ") + (consolidatePlaying ? "playing" : "stopped") + " at Cmd-J";
               te::SelectableList l; l.add (t->getClips().getFirst());
               auto first = te::splitClips (l, te::TimePosition::fromSeconds (1.0));
               juce::Array<te::Clip*> now;
               for (auto* c : t->getClips()) now.add (c);
               if (now.size() == 2) { te::SelectableList l2; l2.add (now[1]); te::splitClips (l2, te::TimePosition::fromSeconds (2.0)); }
               now.clear();
               for (auto* c : t->getClips()) now.add (c);
               std::sort (now.begin(), now.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
               if (now.size() == 3) if (auto* mid = dynamic_cast<te::AudioClipBase*> (now[1])) mid->setGainDB (-6.0f);
               te::SelectableList all;
               for (auto* c : now) all.add (c);
               mc.selectionManager.select (all);
               mc.view->runCommand ("Consolidate");
           },
           [this]
           {
               auto clips = tracks()[0]->getClips();
               if (clips.size() != 1) return juce::String (clips.size()) + " clips on the phrase track (1 expected)";
               auto* w = dynamic_cast<te::WaveAudioClip*> (clips.getFirst());
               if (w == nullptr) return juce::String ("not an audio clip");
               if (w->getOriginalFile() == melody || w->getOriginalFile().getParentDirectory().getFileName() != "Audio Files")
                   return "its audio is " + w->getOriginalFile().getFullPathName();
               if (std::abs (w->getPosition().getStart().inSeconds()) > 1e-6 || std::abs (w->getPosition().getEnd().inSeconds() - 4.2) > 1e-3)
                   return "it spans " + juce::String (w->getPosition().getStart().inSeconds(), 3) + " to " + juce::String (w->getPosition().getEnd().inSeconds(), 3) + " s";
               // the render holds numbers only, and the phrase at the levels it was given (Build 70: Separate Stems found
               // samples that were not numbers in this clip on the build Mac, or made them)
               tonkori::stems::ClipStereo cs;
               if (! tonkori::stems::readClipStereo (*w, cs)) return juce::String ("its audio could not be read");
               if (const int bad = tonkori::stems::nonFinite (cs.audio); bad > 0)
               {
                   int first = -1;
                   for (int i = 0; i < cs.audio.getNumSamples() && first < 0; ++i)
                       for (int ch = 0; ch < cs.audio.getNumChannels(); ++ch) if (! std::isfinite (cs.audio.getSample (ch, i))) { first = i; break; }
                   return juce::String (bad) + " samples of its audio are not numbers, the first at " + juce::String (first / cs.forMidi.sampleRate, 4) + " s";
               }
               const float peak = cs.audio.getMagnitude (0, cs.audio.getNumSamples());
               report.add ("      the render: peak " + juce::String (juce::Decibels::gainToDecibels (peak, -200.0f), 1)
                           + " dBFS, " + juce::String (cs.audio.getNumSamples()) + " samples at " + juce::String (cs.forMidi.sampleRate, 0) + " Hz; " + consolidateProbe);
               if (peak < 0.01f)
               {
                   // silent: undone, the three pieces rendered by the robot as Consolidate renders them, then Cmd-J again
                   // with the transport stopped, to tell what silenced it; the clip that comes out goes on to Separate Stems
                   juce::String again;
                   invoke (Cmd::undo);
                   auto* t = tracks()[0];
                   again << "undone: " << probeRender (*t, "the pieces");
                   // what the engine knows of each piece's file; the files told to the engine again, then rendered; and a
                   // new clip of the same file on a new track, rendered (Run 49986505091: every render of the pieces was
                   // silent, the track playing, unmuted, nothing soloed)
                   for (auto* c : t->getClips())
                       if (auto* a = dynamic_cast<te::AudioClipBase*> (c))
                       {
                           const auto info = a->getAudioFile().getInfo();
                           again << "; at " << juce::String (a->getPosition().getStart().inSeconds(), 3) << " s offset " << juce::String (a->getPosition().getOffset().inSeconds(), 3)
                                 << " length " << juce::String (a->getPosition().getLength().inSeconds(), 3) << ": " << a->getAudioFile().getFile().getFileName()
                                 << (info.wasParsedOk ? "" : " not parsed") << " " << (juce::int64) info.lengthInSamples << " samples at " << juce::String (info.sampleRate, 0)
                                 << ", " << info.numChannels << " ch" << (a->getAudioFile().isValid() ? "" : ", not valid");
                       }
                   for (auto* c : t->getClips())
                       if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) mc.engine.getAudioFileManager().validateFile (a->getAudioFile(), true);
                   again << "; the files told to the engine again: " << probeRender (*t, "the pieces");
                   if (auto fresh = edit()->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (*edit()).getLast()), nullptr))
                   {
                       fresh->insertWaveClip ("fresh", melody, { { te::TimePosition(), te::TimePosition::fromSeconds (4.2) }, te::TimeDuration() }, false);
                       again << "; a new clip of the file on a new track: " << probeRender (*fresh, "fresh");
                       edit()->deleteTrack (fresh.get());
                   }
                   if (edit()->getTransport().isPlaying()) edit()->getTransport().stop (false, false);
                   te::SelectableList all;
                   for (auto* c : t->getClips()) all.add (c);
                   mc.selectionManager.select (all);
                   mc.view->runCommand ("Consolidate");
                   tonkori::stems::ClipStereo cs2;
                   if (auto* w2 = dynamic_cast<te::WaveAudioClip*> (t->getClips().getFirst()); w2 != nullptr && t->getClips().size() == 1 && tonkori::stems::readClipStereo (*w2, cs2))
                       again << "; Cmd-J again, stopped: peak " << juce::String (juce::Decibels::gainToDecibels (cs2.audio.getMagnitude (0, cs2.audio.getNumSamples()), -200.0f), 1) << " dBFS";
                   else
                       again << "; Cmd-J again: " << t->getClips().size() << " clips";
                   report.add ("      " + again);
                   return "the render is silent (peak " + juce::String (juce::Decibels::gainToDecibels (peak, -200.0f), 1) + " dBFS; " + consolidateProbe + "): " + again;
               }
               return juce::String();
           }, 3000);

        // build 49: Capture MIDI (Live's Cmd-Shift-C): a phrase played with the transport stopped becomes a clip
        S ("Play 12 notes on the MIDI input with the transport stopped, then Capture MIDI: a clip of them on the selected track", [this]
           {
               edit()->getTransport().stop (false, false);
               mc.setMidiCaptureLength();
               mc.selectionManager.selectOnly (tracks()[2]);
               std::shared_ptr<te::MidiInputDevice> dev;
               auto& dm = mc.engine.getDeviceManager();
               for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
                   if (auto d = dm.getMidiInDevice (i); d != nullptr && d->isEnabled()
                                                         && (d->getDeviceType() == te::InputDevice::physicalMidiDevice || d->getDeviceType() == te::InputDevice::virtualMidiDevice))
                   { dev = d; if (d->getDeviceType() == te::InputDevice::physicalMidiDevice) break; }      // a keyboard, else the input that hears them all
               capturedDevice = dev != nullptr;
               if (dev == nullptr) return;
               for (int k = 0; k < 12; ++k)
               {
                   const int pitch = 60 + (k * 5) % 12;
                   juce::Timer::callAfterDelay (100 + k * 250, [dev, pitch] { dev->handleIncomingMidiMessage (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) 100), dev->getMPESourceID()); });
                   juce::Timer::callAfterDelay (100 + k * 250 + 180, [dev, pitch] { dev->handleIncomingMidiMessage (juce::MidiMessage::noteOff (1, pitch), dev->getMPESourceID()); });
               }
               juce::Timer::callAfterDelay (3400, [this] { invoke (Cmd::captureMidi); });
           },
           [this]
           {
               if (! capturedDevice) return juce::String ("no MIDI input in this environment");
               for (auto* c : tracks()[2]->getClips())
                   if (c->getName() == "Captured")
                       if (auto* m = dynamic_cast<te::MidiClip*> (c))
                           return tonkori::capture::notesInWindow (*m) == 12 ? juce::String()
                                : "the captured clip plays " + juce::String (tonkori::capture::notesInWindow (*m)) + " notes (of " + juce::String (m->getSequence().getNumNotes()) + ")";
               return juce::String ("no captured clip");
           }, 4200);

        buildStemSteps();
        #include "RobotSoak.inc"
        buildRightClickSteps();
        buildMidiControlSteps();                        // lane D: MIDI learn and MIDI clock out (RobotMidiControl.inc)
        buildSurfaceSteps();                            // Build 56: control surfaces (RobotSurfaces.inc)
        buildStabilitySteps();                          // lane D: a fader drag undone and redone (RobotStability.inc)
        buildFaderKeepsSteps();                         // a fader dragged while playing stays, and is saved (RobotFadersKeep.inc)
        #include "RobotSpeech.inc"
        #include "RobotVoice.inc"                     // Claude by voice: what Talk heard, in Local and Advise
        #include "RobotVideo.inc"
        #include "RobotFoldown.inc"
        #include "RobotImmersiveHeadphones.inc"       // lane D: the monitor section's Headphones output
        S ("Save", [this] { invoke (Cmd::save); }, [] { return juce::String(); }, 800);
    }
    #include "RobotMidiControl.inc"
    #include "RobotManual.inc"
    #include "RobotFreeze.inc"
    #include "RobotSurfaces.inc"
    #include "RobotStability.inc"
    #include "RobotFadersKeep.inc"
    #include "RobotTools.inc"
    #include "RobotTransport.inc"
    #include "RobotFeel.inc"
    #include "RobotImmersiveStems.inc"

    // build 49: the menus a right-click opens, on every surface, and an item chosen from each as a person would
    std::optional<tonkori::ui::ShownMenu> shown;
    int tracksAtMenu = 0;
    double faderAtMenu = 0.0;

    juce::Component* headerOf (te::Track* t)
    {
        for (auto* h : allById ("arrange.header")) if (t != nullptr && trackIdOf (h) == t->itemID.toString()) return h;
        return nullptr;
    }
    te::Clip* firstClipWhere (std::function<bool (te::Clip&)> pred)
    {
        for (auto* t : tracks()) for (auto* c : t->getClips()) if (pred (*c)) return c;
        return nullptr;
    }
    std::optional<tonkori::ui::ShownMenu> rightClickClip (te::Clip& c)
    {
        auto canvases = allById ("arrange.canvas");
        if (canvases.isEmpty()) return std::nullopt;
        const auto screen = mc.arrange->getScreenBoundsOfClip (c);
        if (screen.isEmpty()) return std::nullopt;
        auto* canvas = canvases.getFirst();
        return rightClick (*canvas, canvas->getLocalPoint (nullptr, screen.getCentre()).toFloat());
    }

    // build 49: Separate Stems on the phrase (the fast model, from TONKORI_DEMUCS_MODELS when the machine has it)
    double gridLumaDim = -1.0, gridLumaBright = -1.0, shuttleMoved = 0.0;
    juce::String scrubFails;
    int liveFilesBefore = 0;
    int audioFolderCount()
    {
        const auto session = tonkori::session::editFile (*edit()).getParentDirectory();
        // audio files only: the background autosave writes into the session folder on its own schedule (every 2 minutes)
        return session.isDirectory() ? session.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.caf;*.flac;*.w64;*.rf64").size() : 0;
    }
    int lockClips = 0, pinTracksBefore = 0;
    te::AudioTrack* pinA = nullptr; te::AudioTrack* pinB = nullptr; te::AudioTrack* pinHidden = nullptr;
    te::AudioTrack* folder = nullptr; juce::Array<te::AudioTrack*> folderKids; juce::StringArray folderOuts; int folderTracksBefore = 0;
    juce::Array<te::AudioTrack*> linkKids; int linkTracksBefore = 0; te::AudioTrack* linkVca = nullptr; double linkStarts[2] {};
    juce::Array<te::AudioTrack*> cgTracks; int cgTracksBefore = 0; double cgStarts[3] {};
    te::AudioTrack* clTrack = nullptr; te::EditItemID clTarget; int clTracksBefore = 0;
    int bdTracksBefore = 0; juce::Array<te::AudioTrack*> bdTracks;
    std::vector<tonkori::multiexport::Target> multiExportTargets; bool multiExportSeen = false;
    juce::File clapSpot, clapMain; int spTracksBefore = 0; tonkori::fx::Processor* spProc = nullptr;
    int cpTracksBefore = 0; te::EditItemID cpClip; juce::File cpOriginal;
    tonkori::ui::ProcessPanel* processPanelShown() { auto p = allById ("process.panel"); return p.isEmpty() ? nullptr : dynamic_cast<tonkori::ui::ProcessPanel*> (p.getFirst()); }
    int mpTracksBefore = 0; te::EditItemID mpClip;
    int tlTracksBefore = 0;
    juce::String wcKeep; bool wcMixer = false;
    int imTracksBefore = 0;
    int cbTracksBefore = 0; juce::File cbLibrary, cbKeepFolder, cbKeepOverride, cbKick;
    tonkori::ui::ContentBrowserPanel* contentBrowserShown() { auto p = allById ("content.browser"); return p.isEmpty() ? nullptr : dynamic_cast<tonkori::ui::ContentBrowserPanel*> (p.getFirst()); }
    double linkTempoBefore = 0;
    int asTracksBefore = 0; te::AudioTrack* asTrack = nullptr; std::vector<tonkori::autosnap::Point> asBefore; double asPlayStart = 0;
    te::AudioTrack* prA = nullptr; te::AudioTrack* prB = nullptr; int prTracksBefore = 0;
    juce::String pinFails;
    bool lockRecorded = false;
    int stemTracksMade = 0, stemTracksBefore = 0;
    double stemCancelSecs = -1.0;
    juce::String stemPlanSaid;
    juce::String stemNull, stemLevels, stemAlone;

    void buildStemSteps()
    {
        S ("Separate Stems (Fast, standard purity, Residual, and MIDI): the phrase becomes stem tracks under it, in a group; it is muted", [this]
           {
               stemTracksMade = 0;
               stemNull.clear();
               if (tonkori::stems::missingFor (tonkori::stems::Quality::fast).size() > 0) return;
               te::WaveAudioClip* phrase = nullptr;
               for (auto* c : tracks()[0]->getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c); w != nullptr && ! w->isMuted()) { phrase = w; break; }
               if (phrase == nullptr) return;
               mc.selectionManager.selectOnly (phrase);
               stemsMayRun = true;
               stemTracksMade = mc.runSeparateStems (0, 0.6, true, true);
               stemsMayRun = false;
               // the stems and the Residual add up to the clip: render-free check, from the files
               tonkori::stems::ClipStereo src;
               if (! tonkori::stems::readClipStereo (*phrase, src)) { stemNull = "could not read the phrase"; return; }
               juce::AudioBuffer<float> sum (2, src.audio.getNumSamples());
               sum.clear();
               auto& fm = mc.engine.getAudioFileFormatManager().readFormatManager;
               for (auto* t : tracks())
                   if (t->getName().startsWith (tracks()[0]->getName() + " - ") && ! t->getName().endsWith ("MIDI"))
                       for (auto* c : t->getClips())
                           if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                               if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (w->getOriginalFile())); r != nullptr)
                               {
                                   juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                                   r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                                   for (int ch = 0; ch < 2; ++ch) sum.addFrom (ch, 0, b, ch, 0, juce::jmin (b.getNumSamples(), sum.getNumSamples()));
                               }
               double err = 0, ref = 0;
               for (int ch = 0; ch < 2; ++ch)
                   for (int i = 0; i < sum.getNumSamples(); ++i)
                   {
                       const double d = sum.getSample (ch, i) - src.audio.getSample (ch, i);
                       err += d * d; ref += (double) src.audio.getSample (ch, i) * src.audio.getSample (ch, i);
                   }
               const double db = 10.0 * std::log10 ((err + 1e-30) / (ref + 1e-30));
               if (! std::isfinite (db) || db > -90.0) stemNull = "the stems and the Residual differ from the clip by " + juce::String (db, 1) + " dB";
               // each stem's level against the clip, and the notes of each stem's MIDI (for the report: Separate Stems turns
               // a stem with next to nothing in it, 30 dB under the clip, into no MIDI)
               stemLevels.clear();
               for (auto* t : tracks())
                   if (t->getName().startsWith (tracks()[0]->getName() + " - "))
                   {
                       const auto stem = t->getName().fromFirstOccurrenceOf (tracks()[0]->getName() + " - ", false, false);
                       if (stem.endsWith ("MIDI"))
                       {
                           int notes = 0;
                           for (auto* c : t->getClips()) if (auto* m = dynamic_cast<te::MidiClip*> (c)) notes += m->getSequence().getNumNotes();
                           stemLevels << stem << " " << notes << " notes; ";
                           continue;
                       }
                       double e = 0;
                       for (auto* c : t->getClips())
                           if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                               if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (w->getOriginalFile())); r != nullptr)
                               {
                                   juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                                   r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                                   for (int ch = 0; ch < b.getNumChannels(); ++ch)
                                       for (int i = 0; i < b.getNumSamples(); ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
                               }
                       stemLevels << stem << " " << juce::String (10.0 * std::log10 ((e + 1e-30) / (ref + 1e-30)), 1) << " dB; ";
                   }
               // where the separation goes wrong, step by step, against Linux with the same model and code (Build 70: the
               // melody file separated alone gave Drums -56.2 dB, Bass -62.4, Vocals -59.3, Other -0.0 here, as on Linux,
               // while the stems of the clip were not numbers): the melody file separated, then cleaned; the clip itself,
               // separated, then cleaned
               auto energyOf = [] (const juce::AudioBuffer<float>& b)
               {
                   double e = 0;
                   for (int ch = 0; ch < b.getNumChannels(); ++ch) for (int i = 0; i < b.getNumSamples(); ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
                   return e;
               };
               auto levels = [energyOf] (const juce::AudioBuffer<float>& against, const std::vector<juce::AudioBuffer<float>>& stems, const juce::StringArray& names)
               {
                   juce::String l;
                   for (size_t k = 0; k < stems.size(); ++k)
                   {
                       l << names[(int) k] << " " << juce::String (10.0 * std::log10 ((energyOf (stems[k]) + 1e-30) / (energyOf (against) + 1e-30)), 1) << " dB";
                       if (const int bad = tonkori::stems::nonFinite (stems[k]); bad > 0) l << " (" << bad << " not numbers)";
                       l << "; ";
                   }
                   return l;
               };
               auto separatedThenCleaned = [levels] (const juce::AudioBuffer<float>& b, double rate)
               {
                   auto sep = tonkori::stems::separate (b, rate, tonkori::stems::Quality::fast, tonkori::stems::modelFolder());
                   if (sep.error.isNotEmpty()) return sep.error;
                   juce::String l = levels (b, sep.audio, sep.names);
                   juce::AudioBuffer<float> residual;
                   tonkori::stems::purify::Options po;
                   po.purity = 0.6;
                   tonkori::stems::purify::process (b, sep.audio, sep.names, rate, po, residual, {});
                   auto names = sep.names;
                   names.add ("Residual");
                   sep.audio.push_back (std::move (residual));
                   return l + "| cleaned: " + levels (b, sep.audio, names);
               };
               stemAlone.clear();
               if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (melody)); r != nullptr)
               {
                   juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                   r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                   stemAlone << "the melody file: " << separatedThenCleaned (b, r->sampleRate);
               }
               stemAlone << " || the clip (" << tonkori::stems::nonFinite (src.audio) << " samples not numbers): "
                         << separatedThenCleaned (src.audio, src.forMidi.sampleRate);
           },
           [this]
           {
               if (tonkori::stems::missingFor (tonkori::stems::Quality::fast).size() > 0) return juce::String ("no stem models on this machine (set TONKORI_DEMUCS_MODELS)");
               if (stemTracksMade != 5) return "stem tracks made: " + juce::String (stemTracksMade) + " (drums, bass, vocals, other and the Residual expected)";
               if (stemNull.isNotEmpty()) return stemNull;
               auto* src = tracks()[0];
               bool muted = false;
               for (auto* c : src->getClips()) muted = muted || c->isMuted();
               auto* g = tracks()[1];
               const bool grouped = tonkori::groups::isGroup (*g) && g->getName().endsWith ("stems");
               int midiTracks = 0;
               for (auto* t : tracks()) if (t->getName().startsWith (src->getName() + " - ") && t->getName().endsWith ("MIDI")) ++midiTracks;
               screenshot ("stems");
               report.add ("      " + mc.statusBar.lastMessage());      // how long it took on this machine
               report.add ("      against the clip: " + stemLevels);
               report.add ("      separated by the robot: " + stemAlone);
               // the melody is tonal: it lands in Other, which gets MIDI; the near-empty Drums stem must not make false hits
               bool drumsMidi = false;
               for (auto* t : tracks()) drumsMidi = drumsMidi || t->getName() == src->getName() + " - Drums MIDI";
               if (drumsMidi) return "a MIDI track was made from the near-empty Drums stem (" + stemLevels + ")";
               return muted && grouped && midiTracks >= 1 ? juce::String()
                    : juce::String ("muted ") + (muted ? "yes" : "no") + ", group " + (grouped ? "yes" : "no") + ", MIDI tracks " + juce::String (midiTracks);
           }, 600);
        S ("Undo Separate Stems: the stem tracks go and the phrase plays again", [this] { edit()->getUndoManager().undo(); },
           [this]
           {
               for (auto* t : tracks()) if (t->getName().endsWith ("stems") || t->getName().contains (" - Drums")) return juce::String ("stem tracks are still there");
               for (auto* c : tracks()[0]->getClips()) if (c->isMuted()) return juce::String ("the phrase is still muted");
               return juce::String();
           }, 600);
        S ("Convert to MIDI with Mute Source on: the phrase is muted in the same step, and one Undo unmutes it and removes the MIDI track", [this]
           {
               tracksAtMenu = tracks().size();
               te::WaveAudioClip* phrase = nullptr;
               for (auto* c : tracks()[0]->getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c); w != nullptr && ! w->isMuted()) { phrase = w; break; }
               if (phrase == nullptr) return;
               mc.selectionManager.selectOnly (phrase);
               mc.props().setValue ("tkMidiMuteSource", true);
               invoke (Cmd::melodyToMidi);
           },
           [this]
           {
               mc.props().setValue ("tkMidiMuteSource", false);
               bool muted = false;
               for (auto* c : tracks()[0]->getClips()) muted = muted || c->isMuted();
               const bool made = tracks().size() == tracksAtMenu + 1;
               edit()->getUndoManager().undo();
               bool still = false;
               for (auto* c : tracks()[0]->getClips()) still = still || c->isMuted();
               return muted && made && ! still && tracks().size() == tracksAtMenu ? juce::String()
                    : juce::String ("muted ") + (muted ? "yes" : "no") + ", MIDI track " + (made ? "yes" : "no") + ", muted after Undo " + (still ? "yes" : "no");
           }, 2500);
        S ("View > Grid Lines: dim at 25 % stands out less than bright at 100 %, and the choice is kept as a setting", [this]
           {
               gridLumaDim = gridLumaBright = -1.0;
               auto luma = [this]
               {
                   auto list = allById ("arrange.canvas"); auto* canvas = list.isEmpty() ? nullptr : list.getFirst();
                   if (canvas == nullptr) return -1.0;
                   const auto img = canvas->createComponentSnapshot (canvas->getLocalBounds(), false, 1.0f);
                   // how far the picture stands off its floor: the mean distance of each pixel's brightness from the
                   // median one (the floor). Grid lines that stand out more raise it, in a dark scheme or a light one
                   std::vector<float> v;
                   for (int y = 0; y < img.getHeight(); y += 3)
                       for (int x = 0; x < img.getWidth(); ++x) v.push_back (img.getPixelAt (x, y).getPerceivedBrightness());
                   if (v.empty()) return -1.0;
                   auto sorted = v;
                   std::nth_element (sorted.begin(), sorted.begin() + (long) sorted.size() / 2, sorted.end());
                   const float floor = sorted[sorted.size() / 2];
                   double sum = 0;
                   for (auto x : v) sum += std::abs (x - floor);
                   return sum / (double) v.size();
               };
               invoke (Cmd::gridDim); invoke (Cmd::gridOpacity25);
               gridLumaDim = luma();
               invoke (Cmd::gridBright); invoke (Cmd::gridOpacity100);
               gridLumaBright = luma();
           },
           [this]
           {
               const bool kept = mc.props().getIntValue ("tkGridBrightness", -1) == 2 && mc.props().getIntValue ("tkGridOpacity", -1) == 3;
               invoke (Cmd::gridStandard);
               const bool back = mc.props().getIntValue ("tkGridBrightness", -1) == 1;
               return gridLumaDim >= 0 && gridLumaBright > gridLumaDim && kept && back ? juce::String()
                    : "contrast dim " + juce::String (gridLumaDim, 5) + ", bright " + juce::String (gridLumaBright, 5) + (kept ? "" : ", not kept") + (back ? "" : ", not back to standard");
           }, 600);
        S ("Window > Measure Loudness (Live Re-render): the mix is measured with no file written, and the figure is shown", [this]
           {
               liveFilesBefore = audioFolderCount();
               invoke (Cmd::liveLoudness);
           },
           [this]
           {
               const auto msg = mc.statusBar.lastMessage();
               report.add ("      " + msg);
               const bool none = audioFolderCount() == liveFilesBefore;
               return msg.startsWith ("Loudness of") && msg.contains ("LUFS") && none ? juce::String()
                    : "status: " + msg + (none ? juce::String() : ", and a file was written");
           }, 1500);
        S ("Scrub tool (7): a drag forwards then back puts the transport under the mouse at each point, scrubbing, and lets go at the end", [this]
           {
               scrubFails.clear();
               invoke (Cmd::toolScrub);
               auto list = allById ("arrange.canvas");
               auto* canvas = list.isEmpty() ? nullptr : list.getFirst();
               if (canvas == nullptr || mc.view == nullptr) { scrubFails = "no canvas"; return; }
               auto& tc = edit()->getTransport();
               auto source = juce::Desktop::getInstance().getMainMouseSource();
               const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
               const float y = 40.0f + (float) canvas->getHeight() * 0.3f;
               const juce::Point<float> from (120.0f, y);
               const auto t0 = juce::Time::getCurrentTime();
               auto ev = [&] (float x, bool dragged) { return juce::MouseEvent (source, { x, y }, left, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0,
                                                                                canvas, canvas, juce::Time::getCurrentTime(), from, t0, 1, dragged); };
               canvas->mouseDown (ev (120.0f, false));
               for (float x : { 160.0f, 220.0f, 300.0f, 260.0f, 180.0f, 140.0f })
               {
                   canvas->mouseDrag (ev (x, true));
                   const double want = mc.view->xToTime (x).inSeconds(), got = tc.getPosition().inSeconds();
                   if (std::abs (want - got) > 1.0e-6 || ! tc.isUserDragging())
                       scrubFails << "at x " << x << ": " << juce::String (got, 3) << " s (wanted " << juce::String (want, 3) << ")" << (tc.isUserDragging() ? "" : ", not scrubbing") << "; ";
               }
               canvas->mouseUp (ev (140.0f, true));
               if (tc.isUserDragging()) scrubFails << "still scrubbing after the release";
               invoke (Cmd::toolSmart);
           },
           [this] { return scrubFails; }, 500);
        S ("Shuttle: 80 key presses in a row (Ctrl and the keypad), then Shuttle Stop: the transport is stopped and not left cueing", [this]
           {
               juce::Random r (50);
               const juce::CommandID keys[] { Cmd::shuttleBack4, Cmd::shuttleBack1, Cmd::shuttleBackQuarter, Cmd::shuttleStop, Cmd::shuttleFwdQuarter, Cmd::shuttleFwd1, Cmd::shuttleFwd4 };
               edit()->getTransport().setPosition (te::TimePosition::fromSeconds (4.0));
               for (int i = 0; i < 80; ++i) invoke (keys[r.nextInt (7)]);
               invoke (Cmd::shuttleFwd4);
               shuttleMoved = edit()->getTransport().getPosition().inSeconds();
           },
           [this]
           {
               auto& tc = edit()->getTransport();
               const bool moved = std::abs (tc.getPosition().inSeconds() - shuttleMoved) > 1.0e-3;    // 4x forward, still running
               invoke (Cmd::shuttleStop);
               const bool stuck = tc.isUserDragging() || (mc.shuttle != nullptr && mc.shuttle->isRunning()) || tc.isPlaying();
               invoke (Cmd::backAndPlay);
               const bool played = tc.isPlaying() && ! tc.isUserDragging();
               tc.stop (false, false);
               return moved && ! stuck && played ? juce::String()
                    : juce::String ("moving at 4x ") + (moved ? "yes" : "no") + ", stuck after Stop " + (stuck ? "yes" : "no") + ", Back and Play plays " + (played ? "yes" : "no");
           }, 700);
        S ("Track Pin: in a 40-track session, two pinned tracks stay at the top of the Edit window while it scrolls; a hidden track leaves both windows", [this]
           {
               pinFails.clear();
               edit()->getUndoManager().beginNewTransaction ("robot: 40 tracks");
               pinTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (pinTracksBefore + 40);
               auto all = tracks();
               pinA = all[pinTracksBefore + 12]; pinB = all[pinTracksBefore + 30];
               mc.selectionManager.selectOnly (pinA);
               mc.selectionManager.addToSelection (pinB);
               invoke (Cmd::pinAndReplace);
               mc.view->scrollY = 0; mc.view->changed();
           },
           [this]
           {
               auto* ha = headerOf (pinA); auto* hb = headerOf (pinB);
               if (ha == nullptr || hb == nullptr) return juce::String ("the pinned tracks have no headers");
               const int ya = ha->getY(), yb = hb->getY();
               for (int scroll : { 400, 1500, 3000 })
               {
                   mc.view->scrollY = scroll; mc.view->changed();
                   mc.arrange->resized();
                   if (ha->getY() != ya || hb->getY() != yb || ! ha->isVisible() || ! hb->isVisible())
                       pinFails << "scrolled " << scroll << " px: the pinned headers moved to " << ha->getY() << " and " << hb->getY() << "; ";
               }
               mc.view->scrollY = 0; mc.view->changed();
               return pinFails;
           }, 900);
        S ("Hide a track: it leaves the Edit window and the Mixer, and Show All Tracks brings it back", [this]
           {
               pinHidden = tracks()[pinTracksBefore + 5];
               mc.selectionManager.selectOnly (pinHidden);
               invoke (Cmd::hideTracks);
           },
           [this]
           {
               juce::String why;
               auto* hh = headerOf (pinHidden);
               if (hh != nullptr && hh->isVisible()) why << "a hidden track still has a header; ";
               if (tonkori::groups::visibleTracks (*edit()).contains (pinHidden)) why << "a hidden track is still listed for the mixer; ";
               invoke (Cmd::showAllTracks);
               if (! tonkori::groups::visibleTracks (*edit()).contains (pinHidden)) why << "Show All Tracks left it hidden; ";
               invoke (Cmd::unpinAll);
               while (tracks().size() > pinTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 900);
        S ("Folder Tracks (Basic): two tracks go in a folder that keeps their outputs, has no fader and no mixer strip, and folds them away", [this]
           {
               folderTracksBefore = tracks().size();
               edit()->getUndoManager().beginNewTransaction ("robot: folder tracks");
               edit()->ensureNumberOfAudioTracks (folderTracksBefore + 2);
               folderKids.clear(); folderOuts.clear();
               for (int i = 0; i < 2; ++i) { folderKids.add (tracks()[folderTracksBefore + i]); folderOuts.add (folderKids[i]->getOutput().getOutputName()); }
               mc.selectionManager.selectOnly (folderKids[0]);
               mc.selectionManager.addToSelection (folderKids[1]);
               invoke (Cmd::folderTracks);
               folder = tonkori::groups::groupOf (*folderKids[0]);
           },
           [this]
           {
               juce::String why;
               if (folder == nullptr || ! tonkori::groups::isBasic (*folder)) return juce::String ("no basic folder was made");
               for (int i = 0; i < folderKids.size(); ++i)
                   if (folderKids[i]->getOutput().getOutputName() != folderOuts[i]) why << folderKids[i]->getName() << " now plays to " << folderKids[i]->getOutput().getOutputName() << "; ";
               auto* h = headerOf (folder);
               if (h == nullptr || ! h->isVisible()) why << "the folder has no header; ";
               else for (auto* c : h->getChildren()) if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->isVisible() && s->getSliderStyle() == juce::Slider::LinearHorizontal) why << "the folder header shows a fader; ";
               if (tonkori::groups::mixerTracks (*edit()).contains (folder)) why << "the folder has a mixer strip; ";
               return why;
           }, 900);
        S ("Folder mute from its header mutes the tracks inside it; folding hides them in the Edit window and keeps their mixer strips", [this]
           {
               if (folder == nullptr) return;
               if (auto* h = headerOf (folder))
                   if (auto* b = dynamic_cast<juce::Button*> (findChildById (h, "header.mute"))) b->triggerClick();
           },
           [this]
           {
               juce::String why;
               if (folder == nullptr) return juce::String ("no folder");
               for (auto* t : folderKids) if (! t->isMuted (false)) why << t->getName() << " is not muted; ";
               if (auto* h = headerOf (folder))
                   if (auto* b = dynamic_cast<juce::Button*> (findChildById (h, "header.mute"))) b->triggerClick();
               mc.selectionManager.selectOnly (folder);
               invoke (Cmd::foldGroup);
               return why;
           }, 900);
        S ("Folded folder: its tracks leave the Edit window, keep their mixer strips, and Cmd-Shift-G takes them out of the folder unchanged", [this] {},
           [this]
           {
               juce::String why;
               if (folder == nullptr) return juce::String ("no folder");
               for (auto* t : folderKids)
               {
                   if (t->isMuted (false)) why << t->getName() << " is still muted; ";
                   if (auto* h = headerOf (t); h != nullptr && h->isVisible()) why << t->getName() << " still shows in the Edit window; ";
                   if (! tonkori::groups::mixerTracks (*edit()).contains (t)) why << t->getName() << " lost its mixer strip; ";
               }
               mc.selectionManager.selectOnly (folder);
               invoke (Cmd::ungroupTracks);
               for (int i = 0; i < folderKids.size(); ++i)
                   if (tonkori::groups::groupOf (*folderKids[i]) != nullptr || folderKids[i]->getOutput().getOutputName() != folderOuts[i])
                       why << folderKids[i]->getName() << " is not back as it was; ";
               while (tracks().size() > folderTracksBefore) edit()->deleteTrack (tracks().getLast());
               folder = nullptr;
               return why;
           }, 900);
        S ("Track List and Groups windows open: a track deleted is drawn at once as gone, never read after it went (the soak test's crash)", [this]
           {
               if (mc.trackListWindow == nullptr || ! mc.trackListWindow->isVisible()) invoke (Cmd::trackList);
               if (mc.groupsListWindow == nullptr || ! mc.groupsListWindow->isVisible()) invoke (Cmd::groupsWindow);
               linkTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (linkTracksBefore + 3);
               mc.selectionManager.deselectAll();
               tonkori::links::create (*edit(), { tracks()[linkTracksBefore], tracks()[linkTracksBefore + 1] }, {}, nullptr);
           },
           [this]
           {
               juce::String why;
               auto* list = mc.trackListWindow != nullptr ? dynamic_cast<tracklistwindow::TrackList*> (mc.trackListWindow->getContentComponent()) : nullptr;
               if (list == nullptr) return juce::String ("the Track List did not open");
               if (list->rowsShown() != tracks().size()) why << "the list shows " << list->rowsShown() << " rows for " << tracks().size() << " tracks; ";
               // delete two tracks (one in the group), then draw both windows before their refresh comes round
               edit()->deleteTrack (tracks()[linkTracksBefore + 1]);
               edit()->deleteTrack (tracks()[linkTracksBefore]);
               for (auto* w : { mc.trackListWindow.get(), mc.groupsListWindow.get() })
                   if (w != nullptr && w->getContentComponent() != nullptr)
                   {
                       auto* c = w->getContentComponent();
                       auto img = c->createComponentSnapshot (c->getLocalBounds());
                       juce::ignoreUnused (img);
                   }
               for (auto g : tonkori::links::groups (*edit())) tonkori::links::remove (*edit(), g, nullptr);
               while (tracks().size() > linkTracksBefore) edit()->deleteTrack (tracks().getLast());
               mc.trackListWindow->setVisible (false);
               mc.groupsListWindow->setVisible (false);
               return why;
           }, 700);
        S ("Keyboard shortcuts: in each of the four key sets, no key does two things", [] {},
           []
           {
               juce::String why;
               for (int p = 0; p < 4; ++p)
               {
                   std::map<juce::String, juce::String> owner;
                   for (auto& d : commandTable())
                       for (auto& k : tonkori::keys::keysFor ((tonkori::keys::Profile) p, d.name, d.keys))
                       {
                          #if ! JUCE_MAC
                           // off the Mac, Cmd and Ctrl are one key, so two Mac keys can look the same here: the build Mac
                           // checks those; here, the keys without either
                           if (k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown()) continue;
                          #endif
                           const auto key = k.getTextDescription();
                           if (auto it = owner.find (key); it != owner.end() && it->second != juce::String (d.name))
                               why << tonkori::keys::profileNames()[p] << ": " << key << " is " << it->second << " and " << d.name << "; ";
                           else owner[key] = d.name;
                       }
               }
               return why;
           }, 100);
        S ("New Mix/Edit Group from two selected tracks (its dialog answered): moving one fader by 4 dB moves the other by 4 dB", [this]
           {
               linkTracksBefore = tracks().size();
               edit()->getUndoManager().beginNewTransaction ("robot: link tracks");
               edit()->ensureNumberOfAudioTracks (linkTracksBefore + 2);
               linkKids.clear();
               for (int i = 0; i < 2; ++i)
               {
                   linkKids.add (tracks()[linkTracksBefore + i]);
                   linkKids[i]->insertWaveClip ("L", tone, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0) }, {} }, false);
               }
               linkKids[1]->getVolumePlugin()->setVolumeDb (-6.0f);
               mc.selectionManager.selectOnly (linkKids[0]);
               mc.selectionManager.addToSelection (linkKids[1]);
               invoke (Cmd::newLinkGroup);
           },
           [this]
           {
               auto gs = tonkori::links::groupsOf (*linkKids[0]);
               if (gs.size() != 1 || tonkori::links::members (*edit(), gs[0]).size() != 2) return juce::String ("no group of the two tracks was made");
               linkKids[0]->getVolumePlugin()->setVolumeDb (-4.0f);            // as the fader does: one change, with notification
               const float other = linkKids[1]->getVolumePlugin()->getVolumeDb();
               return std::abs (other - (-10.0f)) < 0.01f ? juce::String() : "the other fader went to " + juce::String (other, 2) + " dB, not -10 dB";
           }, 1500);
        S ("Mix group mute from a header button mutes both; an edit group selects the lined-up clip, and Delete removes both clips", [this]
           {
               if (auto* h = headerOf (linkKids[0]))
                   if (auto* b = dynamic_cast<juce::Button*> (findChildById (h, "header.mute"))) b->triggerClick();
           },
           [this]
           {
               juce::String why;
               for (auto* t : linkKids) if (! t->isMuted (false)) why << t->getName() << " is not muted; ";
               if (auto* h = headerOf (linkKids[0]))
                   if (auto* b = dynamic_cast<juce::Button*> (findChildById (h, "header.mute"))) b->triggerClick();     // (a click lands on the next message)
               mc.selectionManager.selectOnly (linkKids[0]->getClips()[0]);
               return why;
           }, 900);
        S ("Edit group: unmuting one unmutes both; the lined-up clip is selected with it, and Delete takes both", [this] {},
           [this]
           {
               juce::String why;
               for (auto* t : linkKids) if (t->isMuted (false)) why << t->getName() << " stayed muted; ";
               if (linkKids[1]->getClips().isEmpty() || ! mc.selectionManager.isSelected (linkKids[1]->getClips()[0]))
                   return why + "the clip on the other member was not selected";
               if (why.isNotEmpty()) return why;
               invoke (Cmd::deleteSel);
               for (auto* t : linkKids) if (! t->getClips().isEmpty()) why << t->getName() << " still has its clip; ";
               return why;
           }, 900);
        S ("Edit group: dragging one member's clip (not selected before) by 1 s moves the lined-up clip with it", [this]
           {
               edit()->getUndoManager().undo();                          // the clips back
               mc.selectionManager.deselectAll();
               auto* canvas = autoCanvas();
               if (canvas == nullptr || linkKids[0]->getClips().isEmpty() || linkKids[1]->getClips().isEmpty()) return;
               for (int i = 0; i < 2; ++i) linkStarts[i] = linkKids[i]->getClips()[0]->getPosition().getStart().inSeconds();
               mc.view->mode = tui::EditMode::slip;
               mc.view->scrollY = 0; mc.view->changed();
               mc.arrange->resized();
               const auto r = mc.arrange->getScreenBoundsOfClip (*linkKids[0]->getClips()[0]);
               const auto at = canvas->getLocalPoint (nullptr, juce::Point<int> (r.getCentreX(), r.getBottom() - 8)).toFloat();
               autoDown = at;
               const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
               canvas->mouseDown (autoEvent (*canvas, at, mods));
               const float dx = (float) mc.view->pixelsPerSecond * 1.0f;
               for (int k = 1; k <= 8; ++k) canvas->mouseDrag (autoEvent (*canvas, at + juce::Point<float> (dx * k / 8.0f, 0.0f), mods));
               autoLast = at + juce::Point<float> (dx, 0.0f);
               autoRelease();
           },
           [this]
           {
               juce::String why;
               for (int i = 0; i < 2; ++i)
               {
                   if (linkKids[i]->getClips().isEmpty()) { why << linkKids[i]->getName() << " has no clip; "; continue; }
                   const double moved = linkKids[i]->getClips()[0]->getPosition().getStart().inSeconds() - linkStarts[i];
                   if (std::abs (moved - 1.0) > 0.05) why << linkKids[i]->getName() << "'s clip moved " << juce::String (moved, 3) << " s; ";
               }
               return why;
           }, 900);
        S ("New VCA from Selected Tracks: a VCA track that lowers both by exactly 6 dB, their faders unmoved, with a strip in the Mixer", [this]
           {
               mc.selectionManager.selectOnly (linkKids[0]);
               mc.selectionManager.addToSelection (linkKids[1]);
               invoke (Cmd::newVca);
               linkVca = nullptr;
               for (auto* t : tracks()) if (tonkori::links::isVca (*t)) linkVca = t;
               if (linkVca) linkVca->getVolumePlugin()->setVolumeDb (-6.0f);
           },
           [this]
           {
               if (linkVca == nullptr) return juce::String ("no VCA track was made");
               juce::String why;
               const float faders[] = { -4.0f, -10.0f };
               for (int i = 0; i < 2; ++i)
               {
                   auto* g = tonkori::links::gainFor (*linkKids[i], *linkVca);
                   if (g == nullptr) { why << linkKids[i]->getName() << " is not under the VCA; "; continue; }
                   if (std::abs (g->getVolumeDb() + 6.0f) > 0.01f) why << linkKids[i]->getName() << " is lowered " << juce::String (-g->getVolumeDb(), 2) << " dB; ";
                   if (std::abs (linkKids[i]->getVolumePlugin()->getVolumeDb() - faders[i]) > 0.01f) why << linkKids[i]->getName() << "'s fader moved; ";
               }
               if (! tonkori::groups::mixerTracks (*edit()).contains (linkVca)) why << "the VCA has no mixer strip; ";
               if (auto* h = headerOf (linkVca); h == nullptr || ! h->isVisible()) why << "the VCA has no header; ";
               // tidy: the VCA, the group and the two tracks go
               edit()->deleteTrack (linkVca);
               for (auto g : tonkori::links::groupsOf (*linkKids[0])) tonkori::links::remove (*edit(), g, nullptr);
               while (tracks().size() > linkTracksBefore) edit()->deleteTrack (tracks().getLast());
               linkVca = nullptr;
               return why;
           }, 1500);
        S ("Clip > Group Clips: three clips on three tracks become one group", [this]
           {
               cgTracksBefore = tracks().size();
               edit()->getUndoManager().beginNewTransaction ("robot: clip group tracks");
               edit()->ensureNumberOfAudioTracks (cgTracksBefore + 3);
               cgTracks.clear();
               mc.selectionManager.deselectAll();
               for (int i = 0; i < 3; ++i)
               {
                   cgTracks.add (tracks()[cgTracksBefore + i]);
                   cgStarts[i] = 1.0 + 0.5 * i;
                   if (auto c = cgTracks[i]->insertWaveClip ("G" + juce::String (i), tone, { { te::TimePosition::fromSeconds (cgStarts[i]), te::TimePosition::fromSeconds (cgStarts[i] + 2.0) }, {} }, false))
                       mc.selectionManager.addToSelection (c.get());
               }
               invoke (Cmd::groupClips);
           },
           [this]
           {
               juce::StringArray ids;
               for (auto* t : cgTracks) for (auto* c : t->getClips()) ids.addIfNotAlreadyThere (tonkori::clipgroups::idOf (*c));
               return ids.size() == 1 && ids[0].isNotEmpty() ? juce::String() : "the clips carry " + juce::String (ids.size()) + " group ids";
           }, 700);
        S ("Clip group: dragging one clip (not selected before) by 1 s with the mouse moves all three", [this]
           {
               mc.selectionManager.deselectAll();
               auto* canvas = autoCanvas();
               if (canvas == nullptr || cgTracks[1]->getClips().isEmpty()) return;
               mc.view->mode = tui::EditMode::slip;
               mc.view->scrollY = 0; mc.view->changed();
               mc.arrange->resized();
               const auto r = mc.arrange->getScreenBoundsOfClip (*cgTracks[1]->getClips()[0]);
               const auto at = canvas->getLocalPoint (nullptr, juce::Point<int> (r.getCentreX(), r.getBottom() - 8)).toFloat();
               autoDown = at;
               const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
               canvas->mouseDown (autoEvent (*canvas, at, mods));
               const float dx = (float) mc.view->pixelsPerSecond * 1.0f;
               for (int k = 1; k <= 8; ++k) canvas->mouseDrag (autoEvent (*canvas, at + juce::Point<float> (dx * k / 8.0f, 0.0f), mods));
               autoLast = at + juce::Point<float> (dx, 0.0f);
               autoRelease();
           },
           [this]
           {
               juce::String why;
               for (int i = 0; i < 3; ++i)
               {
                   if (cgTracks[i]->getClips().isEmpty()) { why << "track " << i << " lost its clip; "; continue; }
                   const double moved = cgTracks[i]->getClips()[0]->getPosition().getStart().inSeconds() - cgStarts[i];
                   if (std::abs (moved - 1.0) > 0.05) why << "clip " << i << " moved " << juce::String (moved, 3) << " s; ";
               }
               return why;
           }, 900);
        S ("Clip group: Split at the insert marker on one clip splits all three; the pieces after it are a group of their own", [this]
           {
               mc.setInsertMarker (te::TimePosition::fromSeconds (3.6));
               if (! cgTracks[0]->getClips().isEmpty()) mc.selectionManager.selectOnly (cgTracks[0]->getClips()[0]);
               invoke (Cmd::splitClip);
           },
           [this]
           {
               int clips = 0;
               juce::StringArray ids;
               for (auto* t : cgTracks) for (auto* c : t->getClips()) { ++clips; ids.addIfNotAlreadyThere (tonkori::clipgroups::idOf (*c)); }
               return clips == 6 && ids.size() == 2 && ! ids.contains ({}) ? juce::String()
                    : juce::String (clips) + " clips in " + juce::String (ids.size()) + " groups";
           }, 700);
        S ("Save Clip Group to Library (its dialog answered): in the session's library and the shared folder", [this]
           {
               tonkori::library::sharedFolderOverride() = out.getChildFile ("library");
               if (! cgTracks[0]->getClips().isEmpty()) mc.selectionManager.selectOnly (cgTracks[0]->getClips()[0]);
               invoke (Cmd::saveClipGroup);
           },
           [this]
           {
               auto items = tonkori::library::items (*edit(), tonkori::clipgroups::libraryKind);
               const auto files = out.getChildFile ("library").findChildFiles (juce::File::findFiles, false, "*.tkitem");
               return items.size() == 1 && files.size() == 1 ? juce::String()
                    : juce::String (items.size()) + " items in the session, " + juce::String (files.size()) + " in the shared folder";
           }, 1200);
        S ("Clip > Insert from Library: the group lands at the insert marker, from the chosen track down, at the same offsets, as a new group", [this]
           {
               mc.setInsertMarker (te::TimePosition::fromSeconds (20.0));
               mc.selectionManager.selectOnly (cgTracks[0]);
               librarymenu::hook() = [this] (const juce::PopupMenu& m)
               {
                   librarymenu::hook() = nullptr;
                   const juce::PopupMenu menu (m);
                   juce::MessageManager::callAsync ([this, menu] { runMenuItem (menu, "Clip group"); });
               };
               invoke (Cmd::insertLibraryItem);
           },
           [this]
           {
               librarymenu::hook() = nullptr;
               juce::String why;
               juce::Array<te::Clip*> late;
               for (auto* t : cgTracks) for (auto* c : t->getClips()) if (c->getPosition().getStart().inSeconds() >= 19.9) late.add (c);
               if (late.size() != 3) why << late.size() << " clips inserted; ";
               for (int i = 0; i < late.size() && i < 3; ++i)
               {
                   const double expect = 20.0 + 0.5 * cgTracks.indexOf (dynamic_cast<te::AudioTrack*> (late[i]->getTrack()));
                   if (std::abs (late[i]->getPosition().getStart().inSeconds() - expect) > 0.01) why << "a clip at " << juce::String (late[i]->getPosition().getStart().inSeconds(), 2) << " s; ";
               }
               if (late.size() == 3 && (tonkori::clipgroups::idOf (*late[0]).isEmpty() || tonkori::clipgroups::idOf (*late[0]) != tonkori::clipgroups::idOf (*late[2])))
                   why << "the inserted clips are not one group; ";
               while (tracks().size() > cgTracksBefore) edit()->deleteTrack (tracks().getLast());
               for (auto v : tonkori::library::items (*edit())) tonkori::library::remove (*edit(), v, nullptr);
               return why;
           }, 1200);
        S ("Window > Clip List: filtered by name, it shows the matching clips", [this]
           {
               clTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (clTracksBefore + 1);
               clTrack = tracks()[clTracksBefore];
               for (int i = 0; i < 3; ++i)
                   if (auto c = clTrack->insertWaveClip ("ListA " + juce::String (i + 1), tone, { { te::TimePosition::fromSeconds (2.0 * i), te::TimePosition::fromSeconds (2.0 * i + 1.0) }, {} }, false))
                       if (i == 1) clTarget = c->itemID;
               clTrack->insertWaveClip ("ListB", drums, { { te::TimePosition::fromSeconds (8.0), te::TimePosition::fromSeconds (9.0) }, {} }, false);
               if (mc.clipListToolWindow == nullptr || ! mc.clipListToolWindow->isVisible()) invoke (Cmd::clipListWindow);
           },
           [this]
           {
               auto* list = mc.clipListToolWindow != nullptr ? dynamic_cast<cliplistwindow::ClipList*> (mc.clipListToolWindow->getContentComponent()) : nullptr;
               if (list == nullptr) return juce::String ("the Clip List did not open");
               list->setFilter ("lista");
               return list->rowsShown() == 3 ? juce::String() : "filter \"lista\" shows " + juce::String (list->rowsShown()) + " rows, not 3: " + list->rowNames();
           }, 900);
        S ("Clip > Replace Clip with Clip List Selection: the clip plays the chosen file, in place; Undo puts its own back", [this]
           {
               auto* list = dynamic_cast<cliplistwindow::ClipList*> (mc.clipListToolWindow->getContentComponent());
               list->setFilter ("robot drums");
               list->choose (0);
               if (auto* c = te::findClipForID (*edit(), clTarget)) mc.selectionManager.selectOnly (c);
               invoke (Cmd::replaceClip);
           },
           [this]
           {
               juce::String why;
               auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit(), clTarget));
               if (c == nullptr) return juce::String ("the clip is gone");
               if (c->getSourceFileReference().getFile() != drums)
               {
                   auto* list = dynamic_cast<cliplistwindow::ClipList*> (mc.clipListToolWindow->getContentComponent());
                   auto ch = list->chosen();
                   why << "it plays " << c->getSourceFileReference().getFile().getFileName() << " (chosen: " << (ch ? ch->name + " / " + ch->source.getFullPathName() : juce::String ("none"))
                       << "; rows " << list->rowsShown() << "; selected clips " << mc.getSelectedClips().size() << "); ";
               }
               if (std::abs (c->getPosition().getStart().inSeconds() - 2.0) > 1e-6 || std::abs (c->getPosition().getLength().inSeconds() - 1.0) > 1e-6) why << "it moved; ";
               invoke (Cmd::undo);
               if (c->getSourceFileReference().getFile() != tone) why << "Undo left it on " << c->getSourceFileReference().getFile().getFileName() << "; ";
               mc.clipListToolWindow->setVisible (false);
               while (tracks().size() > clTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 900);
        S ("Clip > Beat Detective on two mics of one loose loop (its dialog answered): both are cut at the same beats and moved alike, the 1 ms lag kept; Undo restores", [this]
           {
               bdTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (bdTracksBefore + 2);
               bdTracks = { tracks()[bdTracksBefore], tracks()[bdTracksBefore + 1] };
               // hits every 0.25 s, played 40 ms late against eighth notes at the session tempo; the second mic 1 ms later still
               const double late = 0.04, eighth = 0.5 * 60.0 / edit()->tempoSequence.getTempoAt (te::TimePosition()).getBpm();
               for (int i = 0; i < 2; ++i)
                   bdTracks[i]->insertWaveClip ("BD" + juce::String (i), drums, { { te::TimePosition::fromSeconds (4 * eighth + late + 0.001 * i),
                                                                                   te::TimePosition::fromSeconds (4 * eighth + late + 0.001 * i + 2.0) }, {} }, false);
               mc.props().setValue ("tkBeatDetectiveGrid", 1);
               mc.props().setValue ("tkBeatDetectiveStrength", 0);
               mc.props().setValue ("tkBeatDetectiveSwing", 0);
               if (mc.view) mc.view->timeSelection.reset();
               mc.selectionManager.deselectAll();
               for (auto* t : bdTracks) mc.selectionManager.addToSelection (t);
               invoke (Cmd::beatDetective);
           },
           [this]
           {
               juce::String why;
               auto pieces = [] (te::AudioTrack* t)
               {
                   std::vector<te::Clip*> v;
                   for (auto* c : t->getClips()) v.push_back (c);
                   std::sort (v.begin(), v.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
                   return v;
               };
               auto a = pieces (bdTracks[0]), b = pieces (bdTracks[1]);
               if (a.size() < 4 || a.size() != b.size()) why << "pieces: " << (int) a.size() << " and " << (int) b.size() << "; ";
               else
                   for (size_t i = 1; i < a.size(); ++i)
                   {
                       const double ds = a[i]->getPosition().getStart().inSeconds() - b[i]->getPosition().getStart().inSeconds();
                       const double dof = a[i]->getPosition().getOffset().inSeconds() - b[i]->getPosition().getOffset().inSeconds();
                       if (std::abs (ds) > 1e-6 || std::abs (dof - 0.001) > 1e-6)
                       { why << "piece " << (int) i << " starts " << juce::String (ds * 1000.0, 3) << " ms apart, source " << juce::String (dof * 1000.0, 3) << " ms apart; "; break; }
                   }
               if (why.isEmpty())
               {
                   const double eighth = 0.5 * 60.0 / edit()->tempoSequence.getTempoAt (te::TimePosition()).getBpm();
                   const double start = a[1]->getPosition().getStart().inSeconds() + 0.005;     // the cut is 5 ms before the attack
                   const double off = std::remainder (start, eighth);
                   if (std::abs (off) > 0.001) why << "the second hit lands " << juce::String (off * 1000.0, 2) << " ms off the eighth-note grid; ";
               }
               invoke (Cmd::undo);
               if (bdTracks[0]->getClips().size() != 1 || bdTracks[1]->getClips().size() != 1) why << "Undo left " << bdTracks[0]->getClips().size() << " and " << bdTracks[1]->getClips().size() << " clips; ";
               mc.props().setValue ("tkBeatDetectiveGrid", 0);
               while (tracks().size() > bdTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 2500);
        S ("Automation Touch while playing: a fader held at -12 dB is being recorded", [this]
           {
               asTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (asTracksBefore + 1);
               asTrack = tracks()[asTracksBefore];
               asTrack->insertWaveClip ("AS", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, {} }, false);
               invoke (Cmd::autoModeTouch);
               auto& tr = edit()->getTransport();
               tr.looping = false;
               tr.setPosition (te::TimePosition());
               tr.play (false);
               asPlayStart = tr.getPosition().inSeconds();
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               vol->parameterChangeGestureBegin();
               asTrack->getVolumePlugin()->setVolumeDb (-12.0f);
           },
           [this]
           {
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               const bool rec = edit()->getAutomationRecordManager().isParameterRecording (vol);
               return rec ? juce::String() : juce::String ("the fader is not being recorded (playing ") + (isPlaying() ? "yes" : "no") + ")";
           }, 700);
        S ("Automation Touch: moved on to -18 dB, let go, stopped: the lane holds both moves", [this]
           {
               asTrack->getVolumePlugin()->setVolumeDb (-18.0f);
           },
           [this]
           {
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               vol->parameterChangeGestureEnd();
               const double played = edit()->getTransport().getPosition().inSeconds() - asPlayStart;
               edit()->getTransport().stop (false, true);
               juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
               bool at12 = false, at18 = false;
               for (auto& p : tonkori::autosnap::pointsOf (vol->getCurve()))
               {
                   const float db = te::volumeFaderPositionToDB (p.v);
                   at12 = at12 || std::abs (db + 12.0f) < 0.1f;
                   at18 = at18 || std::abs (db + 18.0f) < 0.1f;
               }
               return at12 && at18 ? juce::String() : "the lane has " + juce::String (vol->getCurve().getNumPoints()) + " points (-12 dB " + (at12 ? "yes" : "no")
                                                      + ", -18 dB " + (at18 ? "yes" : "no") + "; the playhead moved " + juce::String (played, 2) + " s)";
           }, 600);
        S ("Automation lane menu > Isolate this lane: the lane is protected", [this]
           {
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               tonkori::automation::show (*asTrack, *vol, true);
               tonkori::automation::setFolded (*asTrack, false);
               mc.view->changed();
               juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
               asBefore = tonkori::autosnap::pointsOf (vol->getCurve());
               auto* canvas = autoCanvas();
               if (canvas == nullptr) return;
               const auto shown = rightClick (*canvas, autoLocal (*canvas, *vol, 3.0, tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (3.0))));
               chooseIn (shown, "Isolate this lane");
           },
           [this]
           {
               return tonkori::automation::isolated (*asTrack->getVolumePlugin()->volParam) ? juce::String() : juce::String ("not isolated (was the lane menu shown?)");
           }, 500);
        S ("Automation Write pass with the isolated fader moved: its lane is identical, point for point", [this]
           {
               invoke (Cmd::autoModeWrite);
               auto& tr = edit()->getTransport();
               tr.setPosition (te::TimePosition::fromSeconds (0.5));
               tr.play (false);
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               vol->parameterChangeGestureBegin();
               asTrack->getVolumePlugin()->setVolumeDb (-30.0f);
           },
           [this]
           {
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               vol->parameterChangeGestureEnd();
               edit()->getTransport().stop (false, true);
               juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
               const auto now = tonkori::autosnap::pointsOf (vol->getCurve());
               invoke (Cmd::autoModeRead);         // back to the session's default, Read (faders keep what is set)
               return now == asBefore ? juce::String() : "the lane went from " + juce::String ((int) asBefore.size()) + " to " + juce::String ((int) now.size()) + " points or moved";
           }, 700);
        S ("Transport > Automation Snapshots > Take Automation Snapshot (its dialog answered): one version in the list", [this]
           {
               invoke (Cmd::takeAutoSnapshot);
           },
           [this]
           {
               const int n = tonkori::autosnap::versions (*edit()).size();
               return n == 1 ? juce::String() : juce::String (n) + " snapshots";
           }, 800);
        S ("Automation Versions: after the lane is cleared, recalling the snapshot brings it back exactly", [this]
           {
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               tonkori::automation::setIsolated (*vol, false, nullptr);
               edit()->getUndoManager().beginNewTransaction ("robot: clear");
               vol->getCurve().clear (&edit()->getUndoManager());
               librarymenu::hook() = [this] (const juce::PopupMenu& m)
               {
                   librarymenu::hook() = nullptr;
                   const juce::PopupMenu menu (m);
                   juce::MessageManager::callAsync ([this, menu] { runMenuItem (menu, "Snapshot 1"); });
               };
               invoke (Cmd::recallAutoSnapshot);
           },
           [this]
           {
               librarymenu::hook() = nullptr;
               auto* vol = asTrack->getVolumePlugin()->volParam.get();
               const auto now = tonkori::autosnap::pointsOf (vol->getCurve());
               juce::String why;
               if (now != asBefore) why << "the lane has " << (int) now.size() << " points, the snapshot " << (int) asBefore.size() << "; ";
               for (auto v : tonkori::library::items (*edit())) tonkori::library::remove (*edit(), v, nullptr);
               while (tracks().size() > asTracksBefore) edit()->deleteTrack (tracks().getLast());
               asTrack = nullptr;
               return why;
           }, 900);
        S ("Clip > Process with Plug-in: the plug-in menu, then the Limiter's window and the Process panel beside it", [this]
           {
               cpTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (cpTracksBefore + 1);
               auto* t = tracks()[cpTracksBefore];
               auto c = t->insertWaveClip ("To process", tone, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0) }, te::TimeDuration::fromSeconds (1.0) }, false);
               cpClip = c->itemID;
               cpOriginal = tone;
               mc.selectionManager.selectOnly (c.get());
               tonkori::ui::insertMenuHook() = [this] (const juce::PopupMenu& m)
               {
                   tonkori::ui::insertMenuHook() = nullptr;
                   const juce::PopupMenu menu (m);
                   juce::MessageManager::callAsync ([this, menu] { runMenuItem (menu, "Limiter"); });
               };
               invoke (Cmd::processWithPlugin);
           },
           [this]
           {
               tonkori::ui::insertMenuHook() = nullptr;
               return processPanelShown() != nullptr ? juce::String() : juce::String ("no Process panel");
           }, 1200);
        S ("Process with Plug-in: Process pressed: the clip plays a new file, with the Limiter's record; one Undo puts the original back", [this]
           {
               if (auto* p = processPanelShown()) p->run();
           },
           [this]
           {
               juce::String why;
               auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit(), cpClip));
               if (c == nullptr) return juce::String ("the clip is gone");
               const auto recs = tonkori::clipprocess::records (*c);
               if (recs.size() != 1 || recs[0][tonkori::clipprocess::pluginProp].toString() != "Limiter") why << recs.size() << " process records; ";
               if (c->getSourceFileReference().getFile() == cpOriginal) why << "it still plays the original; ";
               if (processPanelShown() != nullptr) why << "the panel is still open; ";
               invoke (Cmd::undo);
               if (c->getSourceFileReference().getFile() != cpOriginal || ! tonkori::clipprocess::records (*c).isEmpty()) why << "Undo left it processed; ";
               return why;
           }, 4000);
        S ("Process with Plug-in again, then Cancel: nothing changes and the plug-in is let go", [this]
           {
               if (auto* c = te::findClipForID (*edit(), cpClip)) mc.selectionManager.selectOnly (c);
               tonkori::ui::insertMenuHook() = [this] (const juce::PopupMenu& m)
               {
                   tonkori::ui::insertMenuHook() = nullptr;
                   const juce::PopupMenu menu (m);
                   juce::MessageManager::callAsync ([this, menu] { runMenuItem (menu, "Limiter"); if (auto* p = processPanelShown()) p->dismiss(); });
               };
               invoke (Cmd::processWithPlugin);
           },
           [this]
           {
               tonkori::ui::insertMenuHook() = nullptr;
               juce::String why;
               auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit(), cpClip));
               if (c == nullptr || c->getSourceFileReference().getFile() != cpOriginal) why << "the clip changed; ";
               if (processPanelShown() != nullptr) why << "the panel is still open; ";
               if (mc.processChain != nullptr && ! mc.processChain->getPlugins().isEmpty()) why << "the plug-in is still held; ";
               while (tracks().size() > cpTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 1500);
        S ("Window > Content Browser: the library folder from Settings > Library, its folders, audio and items listed", [this]
           {
               cbTracksBefore = tracks().size();
               cbLibrary = opt.dir.getChildFile ("library");
               cbLibrary.deleteRecursively();
               cbKick = cbLibrary.getChildFile ("Drums").getChildFile ("kick.wav");
               cbKick.getParentDirectory().createDirectory();
               drums.copyFileTo (cbKick);
               // a clip group saved from this session to the library as an item, then taken out of the session
               edit()->ensureNumberOfAudioTracks (cbTracksBefore + 1);
               auto* t = tracks()[cbTracksBefore];
               auto a = t->insertWaveClip ("Riff", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
               auto b = t->insertWaveClip ("Riff 2", tone, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) }, {} }, false);
               juce::Array<te::Clip*> both { a.get(), b.get() };
               const auto gid = tonkori::clipgroups::group (both, nullptr);
               auto item = tonkori::clipgroups::saveToLibrary (*edit(), gid, "Riff group", nullptr);
               tonkori::library::exportItem (*edit(), item, cbLibrary);
               for (auto v : tonkori::library::items (*edit())) tonkori::library::remove (*edit(), v, nullptr);
               edit()->deleteTrack (t);
               cbKeepFolder = tonkori::library::configuredFolder();
               cbKeepOverride = tonkori::library::sharedFolderOverride();
               tonkori::library::sharedFolderOverride() = juce::File();      // the Settings route, as a user has it
               tonkori::library::configuredFolder() = cbLibrary;
               invoke (Cmd::contentBrowser);
           },
           [this]
           {
               auto* p = contentBrowserShown();
               if (p == nullptr) return juce::String ("no Content Browser");
               juce::String why;
               if (p->root() != cbLibrary) why << "it shows " << p->root().getFullPathName() << "; ";
               if (p->rowOf ("Drums") < 0) why << "no Drums folder; ";
               if (p->rowOf ("Riff group") < 0) why << "no Riff group item; ";
               return why;
           }, 900);
        S ("Content Browser: search \"kick\", Insert: the clip on the selected track plays the library's file where it lies", [this]
           {
               edit()->ensureNumberOfAudioTracks (cbTracksBefore + 1);
               mc.selectionManager.selectOnly (tracks()[cbTracksBefore]);
               if (auto* p = contentBrowserShown()) { p->setSearch ("kick"); p->select (p->rowOf ("kick")); p->insertRow (p->rowOf ("kick")); }
           },
           [this]
           {
               auto* t = tracks()[cbTracksBefore];
               if (t == nullptr) return juce::String ("no track");
               for (auto* c : t->getClips())
                   if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                       if (w->getSourceFileReference().getFile() == cbKick) return juce::String();
               return juce::String ("no clip playing ") + cbKick.getFullPathName() + " (" + juce::String (t->getClips().size()) + " clips)";
           }, 1500);
        S ("Content Browser: Audition plays kick.wav on its own; Audition again stops it", [this]
           {
               if (auto* p = contentBrowserShown()) p->toggleAudition (p->rowOf ("kick"));
           },
           [this]
           {
               auto* p = contentBrowserShown();
               if (p == nullptr || p->auditionPlayer() == nullptr) return juce::String ("no audition");
               juce::String why;
               if (p->auditionPlayer()->playing() != cbKick) why << "it is not playing kick.wav; ";
               p->toggleAudition (p->rowOf ("kick"));
               if (p->auditionPlayer()->isPlaying()) why << "the second press did not stop it; ";
               return why;
           }, 600);
        S ("Content Browser: insert the Riff group item: its two clips, grouped, playing the library's audio where it lies; one Undo takes them away", [this]
           {
               mc.selectionManager.selectOnly (tracks()[cbTracksBefore]);
               if (auto* p = contentBrowserShown()) { p->setSearch (""); p->insertRow (p->rowOf ("Riff group")); }
           },
           [this]
           {
               juce::String why;
               auto* t = tracks()[cbTracksBefore];
               int fromItem = 0, grouped = 0;
               for (auto* c : t->getClips())
                   if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                       if (w->getSourceFileReference().getFile().isAChildOf (cbLibrary) && w->getSourceFileReference().getFile() != cbKick)
                       {
                           ++fromItem;
                           if (tonkori::clipgroups::idOf (*c).isNotEmpty()) ++grouped;
                       }
               if (fromItem != 2 || grouped != 2) why << fromItem << " clips from the item, " << grouped << " grouped; ";
               invoke (Cmd::undo);
               int after = 0;
               for (auto* c : t->getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr && c->getName().startsWith ("Riff")) ++after;
               if (after != 0) why << "Undo left " << after << " clips; ";
               if (mc.contentBrowserWindow != nullptr) mc.contentBrowserWindow->setVisible (false);
               tonkori::library::configuredFolder() = cbKeepFolder;
               tonkori::library::sharedFolderOverride() = cbKeepOverride;
               for (auto v : tonkori::library::items (*edit())) tonkori::library::remove (*edit(), v, nullptr);
               while (tracks().size() > cbTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 1500);
        S ("Settings > MIDI: the MPE page, one row per MIDI input (Auto, MPE, Not MPE)", [this]
           {
               mc.showSettings (0);
               if (mc.settingsWindow != nullptr)
                   if (auto* tabs = dynamic_cast<juce::TabbedComponent*> (mc.settingsWindow->getContentComponent()))
                       for (int i = 0; i < tabs->getNumTabs(); ++i)
                           if (tabs->getTabNames()[i] == "MIDI") tabs->setCurrentTabIndex (i);
           },
           [this]
           {
               juce::String why;
               tonkori::ui::MidiPage* page = nullptr;
               if (mc.settingsWindow != nullptr)
                   if (auto* tabs = dynamic_cast<juce::TabbedComponent*> (mc.settingsWindow->getContentComponent()))
                       page = dynamic_cast<tonkori::ui::MidiPage*> (tabs->getCurrentContentComponent());
               if (page == nullptr) why << "no MIDI tab; ";
               why << closeWindowNamed ("Settings");
               return why;
           }, 900);
        S ("Clip > Play as MPE: a MIDI clip with a bending note plays as MPE; again, as plain MIDI; Undo puts MPE back", [this]
           {
               mpTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (mpTracksBefore + 1);
               auto c = tracks()[mpTracksBefore]->insertMIDIClip ("Bends", { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0) }, nullptr);
               auto* n = c->getSequence().addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr);
               auto v = n->state;
               te::MidiExpression::createAndAddExpressionToNote (v, te::IDs::PITCHBEND, te::BeatPosition(), 0.0f, nullptr);
               te::MidiExpression::createAndAddExpressionToNote (v, te::IDs::PITCHBEND, te::BeatPosition::fromBeats (1.0), 2.0f, nullptr);
               mpClip = c->itemID;
               mc.selectionManager.selectOnly (c.get());
               invoke (Cmd::playAsMpe);
           },
           [this]
           {
               auto* c = dynamic_cast<te::MidiClip*> (te::findClipForID (*edit(), mpClip));
               if (c == nullptr) return juce::String ("the clip is gone");
               juce::String why;
               if (! c->getMPEMode()) why << "not MPE after Play as MPE; ";
               invoke (Cmd::playAsMpe);
               if (c->getMPEMode()) why << "still MPE after the second Play as MPE; ";
               invoke (Cmd::undo);
               if (! c->getMPEMode()) why << "Undo did not put MPE back; ";
               return why;
           }, 900);
        S ("MIDI split: a bending note split in two, each half keeps its own bend (the second starts at the bend there)", [this]
           {
               if (auto* c = dynamic_cast<te::MidiClip*> (te::findClipForID (*edit(), mpClip)))
               {
                   edit()->getUndoManager().beginNewTransaction ("Split notes");
                   tonkori::midi::splitAt (*c, {}, 1.5);
               }
           },
           [this]
           {
               auto* c = dynamic_cast<te::MidiClip*> (te::findClipForID (*edit(), mpClip));
               if (c == nullptr) return juce::String ("the clip is gone");
               juce::String why;
               const auto& notes = c->getSequence().getNotes();
               if (notes.size() != 2) why << notes.size() << " notes; ";
               else
               {
                   const auto a = tonkori::mpe::bendPoints (*notes[0]), b = tonkori::mpe::bendPoints (*notes[1]);
                   const auto& first = notes[0]->getStartBeat() < notes[1]->getStartBeat() ? a : b;
                   const auto& second = notes[0]->getStartBeat() < notes[1]->getStartBeat() ? b : a;
                   if (first.size() != 2) why << "the first half has " << (int) first.size() << " bend points; ";
                   if (second.empty() || std::abs (second.front().second - 2.0f) > 0.01f) why << "the second half does not start at 2 semitones; ";
               }
               while (tracks().size() > mpTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 900);
        S ("Window > Reference Strip: a reference loads, measured, and the session keeps it", [this]
           {
               invoke (Cmd::referenceStrip);
               mc.loadReference (tone, 0.0, true);
           },
           [this]
           {
               juce::String why;
               if (allById ("reference.strip").isEmpty()) why << "no Reference Strip; ";
               auto t = mc.outputTap != nullptr ? mc.outputTap->reference.getTrack() : nullptr;
               if (t == nullptr) why << "the reference did not load; ";
               else if (! std::isfinite (t->lufs)) why << "the reference was not measured; ";
               if (edit()->state.getChildWithName ("TKREFERENCE")["file"].toString() != tone.getFullPathName()) why << "the session does not keep it; ";
               return why;
           }, 2500);
        S ("Window > Reference A/B: B, then A again", [this] { invoke (Cmd::referenceAB); },
           [this]
           {
               juce::String why;
               if (mc.outputTap == nullptr || ! mc.outputTap->reference.listenB.load()) why << "not on B; ";
               invoke (Cmd::referenceAB);
               if (mc.outputTap != nullptr && mc.outputTap->reference.listenB.load()) why << "still on B; ";
               if (mc.referenceWindow != nullptr) mc.referenceWindow->setVisible (false);
               return why;
           }, 600);
        S ("Take layout: Source In and Out on a take, Destination In at 5 s, Ctrl Return: the take's second lands on the main lane", [this]
           {
               tlTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (tlTracksBefore + 1);
               auto* t = tracks()[tlTracksBefore];
               t->insertWaveClip ("Master", tone, { { {}, te::TimePosition::fromSeconds (8.0) }, {} }, false);
               auto take = t->insertWaveClip ("Take 1", drums, { { {}, te::TimePosition::fromSeconds (8.0) }, {} }, false);
               tonkori::takes::setLane (*take, 1);
               mc.selectionManager.selectOnly (take.get());
               invoke (Cmd::sdClear);
               invoke (Cmd::sdTakeLayout);
               mc.setInsertMarker (te::TimePosition::fromSeconds (1.0)); invoke (Cmd::sdSrcIn);
               mc.setInsertMarker (te::TimePosition::fromSeconds (2.0)); invoke (Cmd::sdSrcOut);
               mc.setInsertMarker (te::TimePosition::fromSeconds (5.0)); invoke (Cmd::sdDstIn);
               invoke (Cmd::sdOverwrite);
           },
           [this]
           {
               auto* t = tracks()[tlTracksBefore];
               juce::String why;
               bool found = false;
               for (auto* c : tonkori::takes::clipsOnLane (*t, 0))
                   if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                       if (w->getSourceFileReference().getFile() == drums && std::abs (c->getPosition().getStart().inSeconds() - 5.0) < 0.02) found = true;   // the 10 ms crossfade is centred on the splice
               if (! found) why << "no take material at 5 s on the main lane; ";
               if (! tonkori::takes::lanesShown (*t)) why << "the lanes are not shown; ";
               invoke (Cmd::sdClear);
               while (tracks().size() > tlTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 1200);
        S ("Window configurations: Store 3 with the Clip List open and the mixer shown; both closed; Recall 3 brings them back where they were", [this]
           {
               wcKeep = mc.props().getValue ("tkWindowConfigs");
               // the configurations an earlier robot run stored are set aside (the menus and chaos runs store them too,
               // with whatever windows were open: slot 9 then opened the MIDI Clock Out window, or closed the Clip
               // List, depending on the chaos run's seed); they come back at the end (Build 70)
               mc.props().setValue ("tkWindowConfigs", juce::String());
               wcMixer = mc.view->showMixer;
               if (mc.clipListToolWindow == nullptr || ! mc.clipListToolWindow->isVisible()) invoke (Cmd::clipListWindow);
               if (mc.clipListToolWindow != nullptr) mc.clipListToolWindow->setBounds (120, 140, 500, 420);
               if (! mc.view->showMixer) invoke (Cmd::toggleMixer);
               invoke (Cmd::windowConfigStore1 + 2);
               mc.clipListToolWindow->setBounds (300, 300, 460, 380);
               mc.clipListToolWindow->setVisible (false);
               invoke (Cmd::toggleMixer);
               invoke (Cmd::windowConfigRecall1 + 2);
           },
           [this]
           {
               juce::String why;
               if (mc.clipListToolWindow == nullptr || ! mc.clipListToolWindow->isVisible()) why << "the Clip List did not come back; ";
               else if (mc.clipListToolWindow->getBounds().getWidth() != 500 || mc.clipListToolWindow->getBounds().getHeight() != 420) why << "the Clip List is " << mc.clipListToolWindow->getBounds().toString() << "; ";
               if (! mc.view->showMixer) why << "the mixer did not come back; ";
               const auto list = mc.windowConfigs();
               if (list.find (3) == nullptr || ! list.find (3)->has ("Clip List")) why << "slot 3 does not hold the Clip List; ";
               invoke (Cmd::windowConfigRecall1 + 8);                    // an empty slot: nothing changes
               if (mc.clipListToolWindow == nullptr || ! mc.clipListToolWindow->isVisible()) why << "an empty slot closed the Clip List; ";
               if (mc.clipListToolWindow != nullptr) mc.clipListToolWindow->setVisible (false);
               if (mc.view->showMixer != wcMixer) invoke (Cmd::toggleMixer);
               mc.props().setValue ("tkWindowConfigs", wcKeep);
               return why;
           }, 1200);
        S ("Track > Tonkori Immersive: Make Object and Make Bed (5.1): both play to the speaker bus, in the scene", [this]
           {
               imTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (imTracksBefore + 2);
               auto* a = tracks()[imTracksBefore];
               auto* b = tracks()[imTracksBefore + 1];
               a->insertWaveClip ("object", mono, { { {}, te::TimePosition::fromSeconds (2.0) }, {} }, false);
               mc.selectionManager.selectOnly (a);
               invoke (Cmd::immMakeObject);
               mc.selectionManager.selectOnly (b);
               invoke (Cmd::immMakeBed0 + 1);
           },
           [this]
           {
               namespace ie = tonkori::immersive::engine;
               juce::String why;
               auto* a = tracks()[imTracksBefore];
               auto* b = tracks()[imTracksBefore + 1];
               auto* bus = ie::speakerBus (*edit());
               if (bus == nullptr) return juce::String ("no speaker bus");
               if (ie::rendererOn<ie::ObjectPlugin> (*a) == nullptr) why << "no Object plug-in; ";
               if (ie::rendererOn<ie::BedPlugin> (*b) == nullptr || ie::rendererOn<ie::BedPlugin> (*b)->layoutId.get() != "5.1") why << "no 5.1 Bed plug-in; ";
               if (a->getOutput().getDestinationTrack() != bus || b->getOutput().getDestinationTrack() != bus) why << "they do not play to the speaker bus; ";
               if (tonkori::immersive::scene::objects (*edit()).size() != 1 || tonkori::immersive::scene::beds (*edit()).size() != 1) why << "the scene does not hold them; ";
               return why;
           }, 1200);
        #include "RobotImmersivePanner.inc"
        #include "RobotImmersivePannerExtras.inc"   // lane C's follow-up: the panner's handles, Alt-drag size, polar fields
        #include "RobotPresets.inc"
        #include "RobotMiniatures.inc"
        #include "RobotNomos.inc"
        S ("Track > Tonkori Immersive > Tonkori Immersive Monitor: 5.1.4 chosen, speaker 1 trimmed -3 dB; Undo puts the trim back", [this]
           {
               invoke (Cmd::immMonitor);
               auto p = allById ("immersive.monitor");
               if (auto* m = p.isEmpty() ? nullptr : dynamic_cast<tonkori::ui::ImmersiveMonitorPanel*> (p.getFirst()))
               {
                   m->choose ("5.1.4");
                   m->setTrim (0, -3.0f);
               }
           },
           [this]
           {
               juce::String why;
               if (allById ("immersive.monitor").isEmpty()) return juce::String ("no Monitor window");
               auto l = tonkori::immersive::scene::outputLayout (*edit());
               if (l.channels() != 10 || l.bs2051 != "4+5+0") why << "the layout is " << l.name << "; ";
               if (l.speakers.empty() || std::abs (l.speakers[0].trimDb + 3.0f) > 1e-4f) why << "speaker 1 is not trimmed; ";
               invoke (Cmd::undo);
               l = tonkori::immersive::scene::outputLayout (*edit());
               if (! l.speakers.empty() && l.speakers[0].trimDb != 0.0f) why << "Undo left the trim; ";
               if (mc.immersiveWindow != nullptr) mc.immersiveWindow->setVisible (false);
               return why;
           }, 1500);
        S ("Track > Tonkori Immersive > Remove: the object plays to the master again and leaves the scene", [this]
           {
               mc.selectionManager.selectOnly (tracks()[imTracksBefore]);
               invoke (Cmd::immRemove);
           },
           [this]
           {
               namespace ie = tonkori::immersive::engine;
               juce::String why;
               auto* a = tracks()[imTracksBefore];
               if (ie::rendererOn<ie::ObjectPlugin> (*a) != nullptr) why << "the Object plug-in is still there; ";
               if (a->getOutput().getDestinationTrack() != nullptr) why << "it still plays to a track; ";
               if (! tonkori::immersive::scene::objects (*edit()).isEmpty()) why << "the scene still holds it; ";
               while (tracks().size() > imTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 1200);
        #include "RobotImmersiveAmbi.inc"
        S ("Track > Compute Spot Mic Positions on a clap (Apply pressed): the Spot Aligner's spot is where the clap puts it", [this]
           {
               spTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (spTracksBefore + 2);
               auto* mainT = tracks()[spTracksBefore];
               auto* spotT = tracks()[spTracksBefore + 1];
               mainT->insertWaveClip ("clap main", clapMain, { { te::TimePosition(), te::TimePosition::fromSeconds (3.0) }, {} }, false);
               spotT->insertWaveClip ("clap spot", clapSpot, { { te::TimePosition(), te::TimePosition::fromSeconds (3.0) }, {} }, false);
               auto proc = tonkori::fx::makeSpotAligner();
               juce::PluginDescription d;
               proc->fillInPluginDescription (d);
               auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
               spotT->pluginList.insertPlugin (plug, 0, nullptr);
               plug->setSidechainSourceID (mainT->itemID);
               auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
               spProc = ext != nullptr ? tonkori::fx::asTonkori (ext->getAudioPluginInstance()) : nullptr;
               if (spProc == nullptr) return;
               for (auto [id, v] : { std::pair<const char*, float> { "spacing", 0.6f }, { "z", 0.0f }, { "temp", 20.0f }, { "x", 0.0f }, { "y", 4.0f } })
                   tonkori::spotcompute::setParam (*spProc, id, v);
               if (mc.view) mc.view->timeSelection = te::TimeRange (te::TimePosition::fromSeconds (0.8), te::TimePosition::fromSeconds (1.8));
               invoke (Cmd::computeSpotPositions);
           },
           [this]
           {
               juce::String why;
               if (spProc == nullptr) why << "no Spot Aligner; ";
               else
               {
                   const float x = tonkori::spotcompute::param (*spProc, "x"), y = tonkori::spotcompute::param (*spProc, "y");
                   if (std::abs (x + 1.8f) > 0.1f || std::abs (y - 5.2f) > 0.1f) why << "the spot is at " << juce::String (x, 2) << " m across, " << juce::String (y, 2) << " m out; ";
               }
               if (mc.view) mc.view->timeSelection.reset();
               spProc = nullptr;
               while (tracks().size() > spTracksBefore) edit()->deleteTrack (tracks().getLast());
               return why;
           }, 2500);
        S ("Transport > Ableton Link: on, ticked in the menu; the session keeps its tempo while no other Link app is playing it", [this]
           {
               linkTempoBefore = edit()->tempoSequence.getTempo (0)->getBpm();
               invoke (Cmd::abletonLink);
           },
           [this]
           {
               juce::String why;
               if (mc.abletonLinkSync == nullptr || ! mc.abletonLinkSync->isEnabled()) why << "Link is not on; ";
               juce::ApplicationCommandInfo info (Cmd::abletonLink);
               mc.getCommandInfo (Cmd::abletonLink, info);
               if ((info.flags & juce::ApplicationCommandInfo::isTicked) == 0) why << "the menu item is not ticked; ";
               if (mc.abletonLinkSync != nullptr && mc.abletonLinkSync->peers() == 0 && edit()->tempoSequence.getTempo (0)->getBpm() != linkTempoBefore)
                   why << "alone on the network, the tempo moved to " << edit()->tempoSequence.getTempo (0)->getBpm() << "; ";
               return why;
           }, 900);
        S ("Transport > Ableton Link again: off", [this] { invoke (Cmd::abletonLink); },
           [this] { return mc.abletonLinkSync != nullptr && ! mc.abletonLinkSync->isEnabled() ? juce::String() : juce::String ("Link is still on"); }, 400);
        S ("Track > Presets > Save Track Preset (its dialog answered): the track's chain goes into the library", [this]
           {
               tonkori::library::sharedFolderOverride() = out.getChildFile ("library");
               prTracksBefore = tracks().size();
               edit()->ensureNumberOfAudioTracks (prTracksBefore + 2);
               prA = tracks()[prTracksBefore]; prB = tracks()[prTracksBefore + 1];
               prA->pluginList.insertPlugin (edit()->getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {}), 0, nullptr);
               prA->getVolumePlugin()->setVolumeDb (-5.0f);
               prA->getVolumePlugin()->setPan (0.25f);
               mc.selectionManager.selectOnly (prA);
               invoke (Cmd::saveTrackPreset);
           },
           [this]
           {
               auto items = tonkori::library::items (*edit(), tonkori::presets::trackKind);
               return items.size() == 1 ? juce::String() : juce::String (items.size()) + " track presets in the library";
           }, 1200);
        S ("Recall Track Preset on another track (from its menu): that track now has the same chain, fader and pan", [this]
           {
               mc.selectionManager.selectOnly (prB);
               librarymenu::hook() = [this] (const juce::PopupMenu& m)
               {
                   librarymenu::hook() = nullptr;
                   const juce::PopupMenu menu (m);
                   juce::MessageManager::callAsync ([this, menu] { runMenuItem (menu, "Track Preset"); });
               };
               invoke (Cmd::recallTrackPreset);
           },
           [this]
           {
               librarymenu::hook() = nullptr;
               juce::String why;
               bool eq = false;
               for (auto* p : prB->pluginList) eq = eq || dynamic_cast<te::EqualiserPlugin*> (p) != nullptr;
               if (! eq) why << "no EQ on the track; ";
               if (std::abs (prB->getVolumePlugin()->getVolumeDb() + 5.0f) > 0.01f) why << "fader at " << juce::String (prB->getVolumePlugin()->getVolumeDb(), 2) << " dB; ";
               if (std::abs (prB->getVolumePlugin()->getPan() - 0.25f) > 0.001f) why << "pan at " << juce::String (prB->getVolumePlugin()->getPan(), 3) << "; ";
               return why;
           }, 1200);
        S ("Save Mixer Preset, move a fader, Recall Mixer Preset: the fader is back where it was", [this]
           {
               invoke (Cmd::saveMixerPreset);
           },
           [this]
           {
               if (tonkori::library::items (*edit(), tonkori::presets::mixerKind).size() != 1) return juce::String ("no mixer preset saved");
               prA->getVolumePlugin()->setVolumeDb (0.0f);
               librarymenu::hook() = [this] (const juce::PopupMenu& m)
               {
                   librarymenu::hook() = nullptr;
                   runMenuItem (m, "Mixer Preset");
               };
               invoke (Cmd::recallMixerPreset);
               librarymenu::hook() = nullptr;
               juce::String why;
               if (std::abs (prA->getVolumePlugin()->getVolumeDb() + 5.0f) > 0.01f) why << "fader at " << juce::String (prA->getVolumePlugin()->getVolumeDb(), 2) << " dB after recall; ";
               while (tracks().size() > prTracksBefore) edit()->deleteTrack (tracks().getLast());
               for (auto v : tonkori::library::items (*edit())) tonkori::library::remove (*edit(), v, nullptr);
               return why;
           }, 1200);
        S ("RecordLock on: Record makes no take and the transport does not record; off again, the session is as it was", [this]
           {
               lockClips = 0;
               for (auto* t : tracks()) lockClips += t->getClips().size();
               lockRecorded = false;
               mc.selectionManager.selectOnly (tracks()[0]);
               invoke (Cmd::recordLock);
               invoke (Cmd::record);
               lockRecorded = edit()->getTransport().isRecording();
           },
           [this]
           {
               const bool locked = tonkori::safe::transportLocked (*edit());
               const bool recording = lockRecorded || edit()->getTransport().isRecording();
               if (edit()->getTransport().isPlaying()) edit()->getTransport().stop (false, false);
               int clips = 0;
               for (auto* t : tracks()) clips += t->getClips().size();
               invoke (Cmd::recordLock);
               const bool off = ! tonkori::safe::transportLocked (*edit());
               return locked && ! recording && clips == lockClips && off ? juce::String()
                    : juce::String ("locked ") + (locked ? "yes" : "no") + ", recording " + (recording ? "yes" : "no") + ", clips " + juce::String (clips) + " (before " + juce::String (lockClips) + "), off again " + (off ? "yes" : "no");
           }, 900);
        S ("Record safe: Arm Selected Tracks leaves the track unarmed; with its arm locked, an unarmed track stays unarmed too", [this]
           {
               auto* t = tracks()[0];
               mc.selectionManager.selectOnly (t);
               tonkori::safe::setRecordSafe (*t, true, nullptr);
               invoke (Cmd::armSelected);
               lockRecorded = tonkori::safe::isArmed (*t);
               tonkori::safe::setRecordSafe (*t, false, nullptr);
               tonkori::safe::setArmLocked (*t, true, nullptr);
               invoke (Cmd::armSelected);
               lockRecorded = lockRecorded || tonkori::safe::isArmed (*t);
               tonkori::safe::setArmLocked (*t, false, nullptr);
           },
           [this] { return lockRecorded ? juce::String ("the track was armed") : juce::String(); }, 600);
        S ("Separate Stems on a long clip with the disk nearly full: the dialog says what the job takes, offers sections, and with less room still can't be started", [this]
           {
               namespace st = tonkori::stems;
               stemPlanSaid = "no dialog";
               const auto wav = opt.dir.getChildFile ("long.wav");
               {
                   juce::WavAudioFormat f;
                   std::unique_ptr<juce::AudioFormatWriter> w (f.createWriterFor (wav.createOutputStream().release(), 48000.0, 2, 16, {}, 0));
                   juce::AudioBuffer<float> b (2, 48000);
                   for (int i = 0; i < 48000; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.2f * (float) std::sin (i * 0.03));
                   for (int k = 0; w != nullptr && k < 150; ++k) w->writeFromAudioSampleBuffer (b, 0, 48000);
               }
               auto* t = tracks().getLast();
               auto clip = t != nullptr ? t->insertWaveClip ("Long", wav, { { te::TimePosition::fromSeconds (600.0), te::TimePosition::fromSeconds (750.0) }, te::TimeDuration() }, false) : nullptr;
               if (clip == nullptr) return;
               mc.selectionManager.selectOnly (clip.get());
               const auto real = st::machine();
               juce::StringArray said;
               for (const int free : { 100000, 1700, 1100 })                       // megabytes
               {
                   st::machine() = [real, free] (const juce::File& f) { auto m = real (f); m.disk = (juce::int64) free * 1024 * 1024; m.memory = (juce::int64) 32 * 1024 * 1024 * 1024; m.available = 0; m.held = (juce::int64) 1024 * 1024 * 1024; return m; };
                   mc.separateStems();
                   auto* mcm = juce::ModalComponentManager::getInstance();
                   auto* aw = mcm->getNumModalComponents() > 0 ? dynamic_cast<juce::AlertWindow*> (mcm->getModalComponent (0)) : nullptr;
                   if (aw == nullptr) { said.add ("no dialog"); continue; }
                   aw->getComboBoxComponent ("quality")->setSelectedItemIndex (1, juce::sendNotificationSync);
                   auto* go = aw->getButton (0);
                   bool overlap = false;
                   for (auto* c : aw->getChildren()) if (auto* box = dynamic_cast<juce::ComboBox*> (c)) overlap = overlap || (go != nullptr && box->getBottom() > go->getY());
                   said.add (go != nullptr ? go->getButtonText() + (go->isEnabled() ? "" : ", grey") + (overlap ? ", over a field" : "") : juce::String ("no button"));
                   const auto tone = std::exchange (dialogTone, juce::String (free));       // a picture of each, when pictures are asked for
                   shootDialog (aw);
                   dialogTone = tone;
                   aw->exitModalState (0);
               }
               st::machine() = real;
               clip->removeFromParent();
               wav.deleteFile();
               stemPlanSaid = said.joinIntoString (" / ");
           },
           [this]
           {
               log ("  the dialog's button: " + stemPlanSaid);
               return stemPlanSaid == "Separate / Work in Sections / Separate, grey" ? juce::String() : "the button read: " + stemPlanSaid;
           }, 600);
        S ("Separate Stems, Cancel while it runs: it stops within 2 s (it used to wait for the model and end the app), and nothing changes", [this]
           {
               stemCancelSecs = -1.0;
               stemTracksMade = -1;
               if (tonkori::stems::missingFor (tonkori::stems::Quality::fast).size() > 0) return;
               te::WaveAudioClip* phrase = nullptr;
               for (auto* c : tracks()[0]->getClips()) if (auto* w = dynamic_cast<te::WaveAudioClip*> (c); w != nullptr && ! w->isMuted()) { phrase = w; break; }
               if (phrase == nullptr) return;
               mc.selectionManager.selectOnly (phrase);
               stemTracksBefore = tracks().size();
               progressCancels = 0;
               stemsMayRun = false;               // handleModal presses Cancel 1.5 s into the job
               lastCancelAt = 0.0;
               // the build Mac has 7 GB, less than any Mac sold, and after the exports before this step the app may hold 2.3 GB of
               // them: refused there, as it should be (group 241), and then no Cancel is tried. So it is asked as on an 8 GB Mac
               namespace st = tonkori::stems;
               const auto real = st::machine();
               const auto realTotal = tonkori::memory::total();
               const auto asSold = juce::jmax (realTotal(), (juce::int64) 8 * 1024 * 1024 * 1024);
               tonkori::memory::total() = [asSold] { return asSold; };      // the guard goes by the same
               st::machine() = [this, real, realTotal, asSold] (const juce::File& f)
               {
                   auto m = real (f);
                   log ("  the app holds " + tonkori::memory::amount (m.held) + " of this machine's " + tonkori::memory::amount (realTotal()));
                   m.memory = asSold;
                   return m;
               };
               stemTracksMade = mc.runSeparateStems (0, 0.6, true, true);
               st::machine() = real;
               tonkori::memory::total() = realTotal;
               stemCancelSecs = lastCancelAt > 0.0 ? (now() - lastCancelAt) / 1000.0 : -1.0;
           },
           [this]
           {
               if (tonkori::stems::missingFor (tonkori::stems::Quality::fast).size() > 0) return juce::String ("no stem models on this machine (set TONKORI_DEMUCS_MODELS)");
               if (progressCancels == 0) return "Cancel was not pressed (" + mc.statusBar.lastMessage() + ")";
               if (stemTracksMade != 0) return "stem tracks made after Cancel: " + juce::String (stemTracksMade);
               if (tracks().size() != stemTracksBefore) return "tracks: " + juce::String (tracks().size()) + ", before " + juce::String (stemTracksBefore);
               for (auto* c : tracks()[0]->getClips()) if (c->isMuted()) return juce::String ("the phrase was muted");
               if (! mc.statusBar.lastMessage().containsIgnoreCase ("cancelled")) return "status: " + mc.statusBar.lastMessage();
               report.add ("      Cancel closed the job " + juce::String (stemCancelSecs, 1) + " s after it was pressed");
               // within two seconds at any stage (self-test group 241 presses it in each of them)
               return stemCancelSecs >= 0.0 && stemCancelSecs < 2.0 ? juce::String() : "the job took " + juce::String (stemCancelSecs, 1) + " s to stop after Cancel";
           }, 600);
    }

    void buildRightClickSteps()
    {
        S ("Right-click an audio clip: Consolidate, Convert to MIDI, Remove Silence and the fades are on its menu", [this]
           {
               if (auto* c = firstClipWhere ([] (te::Clip& x) { return dynamic_cast<te::WaveAudioClip*> (&x) != nullptr; })) shown = rightClickClip (*c);
               else shown.reset();
           },
           [this] { return menuLacks (shown, "arrange", { "Consolidate", "Separate Stems", "Convert to MIDI > Convert Melody to MIDI", "Remove Silence", "Fade editor", "Delete" }); }, 400);
        S ("Right-click a MIDI clip: Quantise MIDI and Export MIDI File are on it; Open in Piano Roll opens the editor", [this]
           {
               if (auto* c = firstClipWhere ([] (te::Clip& x) { return dynamic_cast<te::MidiClip*> (&x) != nullptr; })) shown = rightClickClip (*c);
               else shown.reset();
               chooseIn (shown, "Open in Piano Roll");
           },
           [this]
           {
               const auto lacks = menuLacks (shown, "arrange", { "Quantise MIDI", "Export MIDI File", "Consolidate", "Open in Piano Roll" });
               return lacks.isNotEmpty() ? lacks : mc.midiEditorShowing() ? juce::String() : juce::String ("Open in Piano Roll did not open the editor");
           }, 900);
        S ("Right-click a note in the editor: the note is selected and the MIDI tools menu opens on it", [this]
           {
               shown.reset();
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               auto& st = e->getState();
               st.selected.clear();
               auto* n = st.seq().getNotes().getFirst();
               if (n == nullptr) return;
               shown = rightClick (e->getGrid(), e->getGrid().noteRect (n).getCentre());
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               const auto lacks = menuLacks (shown, "midi.notes", { "Quantise", "Note colours", "Chord names over the notes", "Delete" });
               return lacks.isNotEmpty() ? lacks : e->getState().selection().size() == 1 ? juce::String() : juce::String ("the note was not selected");
           }, 500);
        S ("Right-click a key: Select every (that note) selects them", [this]
           {
               shown.reset();
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               auto* n = e->getState().seq().getNotes().getFirst();
               if (n == nullptr) return;
               firstPitch = n->getNoteNumber();
               shown = rightClick (e->getKeys(), { 20.0f, e->getGrid().yOf (firstPitch) + e->getState().rowH * 0.5f });
               const auto path = "Select every " + tonkori::notes::noteName (firstPitch);
               chooseIn (shown, path.toRawUTF8());
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               const auto lacks = menuLacks (shown, "midi.keys", { "Select every", "Hear it", "Fit the rows" });
               if (lacks.isNotEmpty()) return lacks;
               int want = 0; for (auto* n : e->getState().seq().getNotes()) want += n->getNoteNumber() == firstPitch;
               bool all = true; for (auto* n : e->getState().selection()) all = all && n->getNoteNumber() == firstPitch;
               return all && (int) e->getState().selection().size() == want ? juce::String()
                    : juce::String ((int) e->getState().selection().size()) + " selected, " + juce::String (want) + " of that pitch";
           }, 500);
        S ("Right-click the editor's ruler: Loop the clip loops the clip", [this]
           {
               shown.reset();
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               shown = rightClick (e->getRuler(), { 40.0f, 8.0f });
               chooseIn (shown, "Loop the clip");
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               const auto lacks = menuLacks (shown, "midi.ruler", { "Move the playhead here", "Loop this bar", "Loop the clip", "Fit the clip" });
               if (lacks.isNotEmpty()) return lacks;
               auto& tc = edit()->getTransport();
               const auto want = e->getState().clip->getPosition().time;
               const auto got = tc.getLoopRange();
               const bool ok = tc.looping && std::abs (got.getStart().inSeconds() - want.getStart().inSeconds()) < 1e-6 && std::abs (got.getEnd().inSeconds() - want.getEnd().inSeconds()) < 1e-6;
               tc.looping = false;
               return ok ? juce::String() : "loop " + juce::String (got.getStart().inSeconds(), 3) + " to " + juce::String (got.getEnd().inSeconds(), 3) + " s";
           }, 500);
        S ("Right-click the lane under the notes: Show in the lane > Modulation (CC1) shows it", [this]
           {
               shown.reset();
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               shown = rightClick (e->getLane(), { 60.0f, 30.0f });
               chooseIn (shown, "Show in the lane > Modulation (CC1)");
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               const auto lacks = menuLacks (shown, "midi.lane", { "Show in the lane > Velocity", "Draw > Sine", "Compress the velocities", "Humanise the velocities" });
               const int lane = e->getState().lane;
               // back to velocity, through its own menu
               auto again = rightClick (e->getLane(), { 60.0f, 30.0f });
               chooseIn (again, "Show in the lane > Velocity");
               const bool back = e->getState().lane == tonkori::midiedit::EditorState::laneVelocity;
               return lacks.isNotEmpty() ? lacks : lane == 1 && back ? juce::String() : "lane " + juce::String (lane) + (back ? "" : ", not back to velocity");
           }, 500);
        S ("Right-click the chord names: Hide chord names hides the strip", [this]
           {
               shown.reset();
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return;
               e->showChordNames (true);
               shown = rightClick (e->getChordStrip(), { 30.0f, 8.0f });
               chooseIn (shown, "Hide chord names");
           },
           [this]
           {
               auto* e = mc.currentMidiEditor();
               if (e == nullptr) return juce::String ("no editor");
               const auto lacks = menuLacks (shown, "midi.chords", { "Copy the chords as text", "Hide chord names" });
               const bool hidden = ! e->getChordStrip().isVisible();
               e->showChordNames (true);
               return lacks.isNotEmpty() ? lacks : hidden ? juce::String() : juce::String ("the strip is still showing");
           }, 500);
        #include "RobotMidiGrid.inc"                    // Quantise to a value, the grid and Humanise, from the notes' right-click
        S ("Close the MIDI editor", [this] { mc.closeMidiEditor(); }, [] { return juce::String(); }, 400);
        S ("Right-click a MIDI track's header: Capture MIDI and Duplicate track; Duplicate puts a copy under it", [this]
           {
               shown.reset();
               te::AudioTrack* midiTrack = nullptr;
               for (auto* t : tracks()) if (tonkori::session::isMidiTrack (*t) && ! tonkori::groups::isGroup (*t)) { midiTrack = t; break; }
               auto* h = headerOf (midiTrack);
               if (h == nullptr) return;
               tracksAtMenu = tracks().size();
               firstPitch = tracks().indexOf (midiTrack);
               shown = rightClick (*h, { 30.0f, 10.0f });
               chooseIn (shown, "Duplicate track...");
           },
           [this]
           {
               const auto lacks = menuLacks (shown, "track.header", { "Capture MIDI", "Duplicate track...", "Comment...", "Group Tracks", "Rename", "Delete track" });
               if (lacks.isNotEmpty()) return lacks;
               const bool copied = tracks().size() == tracksAtMenu + 1 && firstPitch + 1 < tracks().size()
                                   && tracks()[firstPitch + 1]->getName() == tracks()[firstPitch]->getName() + " copy"
                                   && tracks()[firstPitch + 1]->getClips().size() == tracks()[firstPitch]->getClips().size();
               edit()->getUndoManager().undo();
               return copied && tracks().size() == tracksAtMenu ? juce::String() : juce::String ("no copy with its clips under it (or undo left it)");
           }, 1200);
        S ("Show the mixer", [this] { mixerAsItComes (true); }, [] { return juce::String(); }, 800);     // as it comes (Build 70)
        S ("Right-click a mixer fader: the channel's menu opens and the fader stays where it was", [this]
           {
               shown.reset();
               for (auto* strip : allById ("mixer.strip"))
                   for (auto* c : strip->getChildren())
                       if (auto* f = dynamic_cast<juce::Slider*> (c); f != nullptr && f->getProperties()["tkFader"].toString() == "channel")
                       {
                           faderAtMenu = f->getValue();
                           shown = rightClick (*f, { (float) f->getWidth() * 0.5f, 4.0f });       // near the top: a click there would jump it up
                           tracksAtMenu = juce::roundToInt (f->getValue() * 1000.0) - juce::roundToInt (faderAtMenu * 1000.0);
                           return;
                       }
           },
           [this]
           {
               const auto lacks = menuLacks (shown, "mixer.strip", { "Fader to 0 dB", "Pan to centre", "Insert plug-in", "Mute" });
               if (mc.view && mc.view->showMixer) invoke (Cmd::toggleMixer);
               return lacks.isNotEmpty() ? lacks : tracksAtMenu == 0 ? juce::String() : juce::String ("the fader moved");
           }, 600);
        buildScriptingSteps();                          // lane D: macros, scripts, keys, extensions (RobotScripting.inc)
    }

    #include "RobotScripting.inc"

    bool capturedDevice = false;
    int stepNotesBefore = 0, stepNotesMid = 0;
    bool stepRoutedBefore = false;
    double stepStart = 0.0;
    std::shared_ptr<te::MidiInputDevice> stepDevice;
    std::vector<te::MidiNote*> frameNotes;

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
            gaveUp.clear();
            s.act();
            quietSince = now();
            return;
        }
        if (now() - stepAt < s.waitMs || now() - quietSince < 300) return;
        const auto problem = s.check ? s.check() : juce::String();
        if (problem.isNotEmpty() && now() - stepAt < s.waitMs + s.patienceMs) return;      // not yet: try again
        const auto line = (problem.isEmpty() ? "PASS  " : "FAIL  ") + s.name + (problem.isEmpty() ? juce::String() : ": " + problem + (gaveUp.isEmpty() ? juce::String() : " (" + gaveUp + ")"));
        log (line);
        report.add (line);
        if (problem.isEmpty()) ++passes; else ++failures;
        ++stepIndex;
        stepStarted = false;
        shown.reset();          // a right-click menu lives for its step only: its actions hold the session's tracks
    }
};

namespace tonkori::testing
{
    std::unique_ptr<RobotBase> makeRobot (MainComponent& mc) { return std::make_unique<Robot> (mc); }
}

#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"

#if JUCE_MAC || JUCE_LINUX
 #include <fcntl.h>
 #include <poll.h>
 #include <signal.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
 #define TONKORI_SANDBOX 1
#else
 #define TONKORI_SANDBOX 0
#endif

/*  Plug-ins in a process of their own (as Bitwig and Reaper can run them).

    A plug-in that runs "in its own process" is hosted by a helper: a second copy of Tonkori started with
    "--tonkori-host:<pipe>", with no window of its own and no Dock icon. If the plug-in crashes or hangs, only
    the helper goes: the session plays on, the insert passes its sound through untouched, and the insert says
    what happened and offers Restart, which starts a new helper with the plug-in's last known settings.

    In the session such an insert is an ordinary hosted plug-in whose description wraps the real one
    ("separate:" and the real description, in base 64): it is saved, undone and rendered like any other, and
    "Run inside Tonkori" unwraps it again.

    The audio: each block goes through a file mapped into both processes (the samples, MIDI, parameter changes
    and the transport) and a pair of FIFOs that wake the other side, so a block costs two wake-ups (tens of
    microseconds). Everything else (loading, settings, the editor's window, parameter names and texts) goes
    through JUCE's child-process pipe. A block that does not come back in time (a quarter of a second) is
    passed through, and the helper counts as hung. */

namespace tonkori::sandbox
{
    inline const juce::String uid { "tonkori-host" };              // the helper's command line: "--tonkori-host:<pipe>"
    inline const juce::String formatName { "Separate process" };
    inline const juce::String idPrefix { "separate:" };

    //==============================================================================
    // descriptions
    inline juce::PluginDescription wrap (const juce::PluginDescription& real)
    {
        juce::PluginDescription w = real;
        w.pluginFormatName = formatName;
        const auto xml = real.createXml();
        w.fileOrIdentifier = idPrefix + juce::Base64::toBase64 (xml->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));
        w.uniqueId = w.fileOrIdentifier.hashCode() | 1;            // not the real one's: the engine must not take the real one for it
        w.deprecatedUid = 0;
        return w;
    }
    inline bool isWrapped (const juce::PluginDescription& d) { return d.fileOrIdentifier.startsWith (idPrefix); }
    inline std::optional<juce::PluginDescription> unwrap (const juce::String& fileOrId)
    {
        if (! fileOrId.startsWith (idPrefix)) return {};
        juce::MemoryOutputStream mo;
        if (! juce::Base64::convertFromBase64 (mo, fileOrId.substring (idPrefix.length()))) return {};
        auto xml = juce::parseXML (mo.toString());
        juce::PluginDescription d;
        if (xml == nullptr || ! d.loadFromXml (*xml)) return {};
        return d;
    }

    /** The executable that hosts plug-ins: this one (the app, or the self-test when it runs). */
    inline juce::File helperExecutable() { return juce::File::getSpecialLocation (juce::File::currentExecutableFile); }

    //==============================================================================
    // messages: a ValueTree, written to a MemoryBlock
    inline juce::MemoryBlock toBlock (const juce::ValueTree& v) { juce::MemoryOutputStream o; v.writeToStream (o); return o.getMemoryBlock(); }
    inline juce::ValueTree fromBlock (const juce::MemoryBlock& b) { return juce::ValueTree::readFromData (b.getData(), b.getSize()); }

    //==============================================================================
    // what both processes map
    namespace shm
    {
        constexpr int maxChannels = 32, maxBlock = 8192, maxMidi = 2048, maxChanges = 1024;
        struct Midi { int32_t sample, size; uint8_t data[16]; };
        struct Change { int32_t index; float value; };
        struct Layout
        {
            uint32_t magic;
            std::atomic<int32_t> request, done;
            int32_t samples, channels, midiIn, midiOut, changes;
            int32_t playing, recording, looping, sigNum, sigDen;
            int64_t timeSamples;
            double ppq, ppqBar, bpm, loopStartPpq, loopEndPpq;
            Change change[maxChanges];
            Midi midi[maxMidi], midiOutEvents[maxMidi];
            float audio[maxChannels * maxBlock];
        };
        constexpr uint32_t magicValue = 0x546b5362;               // "TkSb"

       #if TONKORI_SANDBOX
        /** A file of the layout's size, mapped; made by the host, opened by the helper. */
        struct Mapping
        {
            Layout* layout = nullptr;
            juce::File file;
            bool open (const juce::File& f, bool create)
            {
                file = f;
                const int fd = ::open (f.getFullPathName().toRawUTF8(), create ? (O_RDWR | O_CREAT | O_TRUNC) : O_RDWR, 0600);
                if (fd < 0) return false;
                if (create && ::ftruncate (fd, (off_t) sizeof (Layout)) != 0) { ::close (fd); return false; }
                void* p = ::mmap (nullptr, sizeof (Layout), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                ::close (fd);
                if (p == MAP_FAILED) return false;
                layout = static_cast<Layout*> (p);
                if (create)
                {
                    layout->magic = magicValue;
                    layout->request.store (0);
                    layout->done.store (0);
                }
                return layout->magic == magicValue;
            }
            ~Mapping() { if (layout != nullptr) ::munmap (layout, sizeof (Layout)); }
        };

        /** One FIFO: a byte written wakes the reader. */
        struct Wake
        {
            int fd = -1, keep = -1;
            ~Wake() { if (fd >= 0) ::close (fd); if (keep >= 0) ::close (keep); }
            static bool make (const juce::File& f) { f.deleteFile(); return ::mkfifo (f.getFullPathName().toRawUTF8(), 0600) == 0; }
            bool open (const juce::File& f, int flags) { fd = ::open (f.getFullPathName().toRawUTF8(), flags | O_NONBLOCK); return fd >= 0; }
            /** The writing end, opened before the other side has its reading end (POSIX leaves O_RDWR on a FIFO undefined):
                a reader of our own is held open, so the open succeeds and a write never fails for want of a reader. */
            bool openForWriting (const juce::File& f)
            {
                keep = ::open (f.getFullPathName().toRawUTF8(), O_RDONLY | O_NONBLOCK);
                return keep >= 0 && open (f, O_WRONLY);
            }
            void signal() { if (fd >= 0) { const char c = 1; [[maybe_unused]] auto n = ::write (fd, &c, 1); } }
            /** Waits up to ms for a byte; true if one came. Reads whatever has piled up. */
            bool wait (int ms)
            {
                if (fd < 0) return false;
                pollfd p { fd, POLLIN, 0 };
                if (::poll (&p, 1, ms) <= 0 || (p.revents & POLLIN) == 0) return false;
                char buf[64];
                while (::read (fd, buf, sizeof (buf)) > 0) {}
                return true;
            }
        };
       #endif
    }

    /** TONKORI_SANDBOX_LOG=<file>: what the helper does, line by line (for finding out why one does not answer). */
    inline void log (const juce::String& line)
    {
        static const auto path = juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_LOG", {});
        if (path.isNotEmpty()) juce::File (path).appendText (juce::Time::getCurrentTime().toString (false, true, true, true) + "  " + line + "\n");
    }

    //==============================================================================
    /** The helper's side: one plug-in, its window, its audio thread. Lives in the helper process. */
    class Worker : public juce::ChildProcessWorker, private juce::Timer, private juce::AudioProcessorParameter::Listener
    {
    public:
        Worker()
        {
            juce::addDefaultFormatsToManager (formats);
            formats.addFormat (std::make_unique<fx::Format>());
           #if TONKORI_SANDBOX
            ::signal (SIGPIPE, SIG_IGN);                              // the host gone: a write fails, it does not kill us
           #endif
        }

        ~Worker() override
        {
            stopTimer();
            stopAudio();
            window = nullptr;
            if (instance != nullptr) for (auto* p : instance->getParameters()) p->removeListener (this);
            instance = nullptr;
        }

        void handleConnectionLost() override
        {
            juce::MessageManager::callAsync ([]
            {
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->quit();
                else juce::MessageManager::getInstance()->stopDispatchLoop();
            });
        }

        void handleConnectionMade() override { log ("helper: connected"); }

        void handleMessageFromCoordinator (const juce::MemoryBlock& mb) override
        {
            auto msg = fromBlock (mb);
            log ("helper: message " + msg.getType().toString());
            if (msg.hasType ("crash") && juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_TEST", {}).isNotEmpty())
            {
                // tests: a plug-in that crashes, as one would (on the audio thread or not)
                volatile int* nowhere = nullptr;
                *nowhere = 1;
            }
            if (msg.hasType ("hang") && juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_TEST", {}).isNotEmpty())
            {
                hangAudio = true;                                        // tests: the next block never comes back
                return;
            }
            juce::MessageManager::callAsync ([this, msg] { handle (msg); });
        }

        /** Connects to the host that started this helper. The helper can be up before the host has opened its
            end of the pipe (JUCE starts the helper first), so it tries for a while. */
        bool connect (const juce::String& commandLine)
        {
            // JUCE wants the command line to start with the "--tonkori-host:" argument (an app's does; argv has the program first)
            const auto prefix = "--" + uid + ":";
            const auto arg = prefix + commandLine.fromFirstOccurrenceOf (prefix, false, false).upToFirstOccurrenceOf (" ", false, false);
            for (int i = 0; i < 500; ++i)                                    // up to 10 s
            {
                if (initialiseFromCommandLine (arg, uid)) return true;
                juce::Thread::sleep (20);
            }
            log ("helper: could not reach the host");
            return false;
        }

    private:
        juce::AudioPluginFormatManager formats;
        std::unique_ptr<juce::AudioPluginInstance> instance;
        std::unique_ptr<juce::DocumentWindow> window;
        double rate = 48000.0;
        int block = 512;
        std::atomic<bool> hangAudio { false };
        std::vector<std::atomic<float>> fromEditor;                      // values the plug-in's own window changed, to send
        std::vector<std::atomic<bool>> editorDirty;
        std::atomic<bool> applyingHost { false };

       #if TONKORI_SANDBOX
        shm::Mapping mapping;
        shm::Wake toChild, toHost;
       #endif

        struct AudioThread : juce::Thread
        {
            Worker& w;
            explicit AudioThread (Worker& o) : juce::Thread ("Tonkori plug-in host audio"), w (o) {}
            void run() override { w.audioLoop (*this); }
        };
        std::unique_ptr<AudioThread> audio;
        juce::CriticalSection processLock;                               // the audio thread against prepare and settings

        struct PlayHead : juce::AudioPlayHead
        {
            shm::Layout* l = nullptr;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p;
                if (l == nullptr) return p;
                p.setIsPlaying (l->playing != 0);
                p.setIsRecording (l->recording != 0);
                p.setIsLooping (l->looping != 0);
                p.setTimeInSamples (l->timeSamples);
                p.setPpqPosition (l->ppq);
                p.setPpqPositionOfLastBarStart (l->ppqBar);
                p.setBpm (l->bpm);
                p.setTimeSignature (juce::AudioPlayHead::TimeSignature { l->sigNum, l->sigDen });
                p.setLoopPoints (juce::AudioPlayHead::LoopPoints { l->loopStartPpq, l->loopEndPpq });
                return p;
            }
        } playHead;

        void reply (const juce::ValueTree& request, juce::ValueTree answer)
        {
            answer.setProperty ("rid", request["rid"], nullptr);
            sendMessageToCoordinator (toBlock (answer));
        }

        static juce::ValueTree describeParams (juce::AudioPluginInstance& p)
        {
            juce::ValueTree list ("params");
            int i = 0;
            for (auto* prm : p.getParameters())
            {
                juce::ValueTree v ("p");
                // the id the engine gives this parameter when the plug-in runs inside Tonkori (its own id if it has
                // one as a JUCE parameter, else its index), so automation and settings carry over both ways
                juce::String id = juce::String (i);
                if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm)) id = w->paramID;
                v.setProperty ("id", id, nullptr);
                v.setProperty ("name", prm->getName (128), nullptr);
                v.setProperty ("label", prm->getLabel(), nullptr);
                v.setProperty ("default", prm->getDefaultValue(), nullptr);
                v.setProperty ("steps", prm->getNumSteps(), nullptr);
                v.setProperty ("discrete", prm->isDiscrete(), nullptr);
                v.setProperty ("boolean", prm->isBoolean(), nullptr);
                v.setProperty ("automatable", prm->isAutomatable(), nullptr);
                v.setProperty ("value", prm->getValue(), nullptr);
                v.setProperty ("text", prm->getCurrentValueAsText(), nullptr);
                list.appendChild (v, nullptr);
                ++i;
            }
            return list;
        }

        juce::ValueTree values() const
        {
            juce::ValueTree v ("values");
            if (instance != nullptr)
                for (auto* prm : instance->getParameters())
                {
                    juce::ValueTree p ("p");
                    p.setProperty ("value", prm->getValue(), nullptr);
                    p.setProperty ("text", prm->getCurrentValueAsText(), nullptr);
                    v.appendChild (p, nullptr);
                }
            return v;
        }

        void handle (const juce::ValueTree& msg)
        {
            if (msg.hasType ("load")) { load (msg); return; }
            if (instance == nullptr) { reply (msg, juce::ValueTree ("error").setProperty ("text", "nothing loaded", nullptr)); return; }

            if (msg.hasType ("prepare"))
            {
                {
                    const juce::ScopedLock sl (processLock);
                    rate = (double) msg["rate"]; block = juce::jlimit (16, shm::maxBlock, (int) msg["block"]);
                    instance->releaseResources();
                    instance->setRateAndBufferSizeDetails (rate, block);
                    instance->prepareToPlay (rate, block);
                }
                reply (msg, juce::ValueTree ("prepared").setProperty ("latency", instance->getLatencySamples(), nullptr)
                                                       .setProperty ("tail", instance->getTailLengthSeconds(), nullptr));
            }
            else if (msg.hasType ("getState"))
            {
                juce::MemoryBlock state;
                {
                    const juce::ScopedLock sl (processLock);
                    instance->getStateInformation (state);
                }
                reply (msg, juce::ValueTree ("state").setProperty ("data", state.toBase64Encoding(), nullptr));
            }
            else if (msg.hasType ("setState"))
            {
                juce::MemoryBlock state;
                state.fromBase64Encoding (msg["data"].toString());
                {
                    const juce::ScopedLock sl (processLock);
                    instance->setStateInformation (state.getData(), (int) state.getSize());
                }
                auto answer = juce::ValueTree ("stateSet");
                answer.appendChild (values(), nullptr);
                reply (msg, answer);
            }
            else if (msg.hasType ("text"))
            {
                const int i = (int) msg["index"];
                juce::String text;
                if (auto* prm = instance->getParameters()[i]) text = prm->getText ((float) msg["value"], 128);
                reply (msg, juce::ValueTree ("text").setProperty ("text", text, nullptr));
            }
            else if (msg.hasType ("editor"))
            {
                showEditor ((bool) msg["show"]);
                reply (msg, juce::ValueTree ("editor").setProperty ("showing", window != nullptr && window->isVisible(), nullptr));
            }
            else if (msg.hasType ("release"))
            {
                const juce::ScopedLock sl (processLock);
                instance->releaseResources();
                reply (msg, juce::ValueTree ("released"));
            }
        }

        void load (const juce::ValueTree& msg)
        {
            log ("helper: loading");
            auto xml = juce::parseXML (msg["desc"].toString());
            juce::PluginDescription d;
            juce::String error = "the description could not be read";
            if (xml != nullptr && d.loadFromXml (*xml))
            {
                rate = (double) msg["rate"]; block = juce::jlimit (16, shm::maxBlock, (int) msg["block"]);
                instance = formats.createPluginInstance (d, rate, block, error);
            }
           #if TONKORI_SANDBOX
            const bool mapped = instance != nullptr && mapping.open (juce::File (msg["shm"].toString()), false)
                                && toChild.open (juce::File (msg["toChild"].toString()), O_RDONLY)
                                && toHost.open (juce::File (msg["toHost"].toString()), O_WRONLY);
           #else
            const bool mapped = false;
           #endif
            log ("helper: instance " + juce::String (instance != nullptr ? "made" : "not made: " + error) + ", audio " + juce::String (mapped ? "reached" : "not reached"));
            if (instance == nullptr || ! mapped)
            {
                reply (msg, juce::ValueTree ("loaded").setProperty ("ok", false, nullptr)
                                                      .setProperty ("error", instance == nullptr ? error : juce::String ("the helper could not reach the host's audio"), nullptr));
                instance = nullptr;
                return;
            }
            instance->enableAllBuses();
           #if TONKORI_SANDBOX
            playHead.l = mapping.layout;
           #endif
            instance->setPlayHead (&playHead);
            if (msg["state"].toString().isNotEmpty())
            {
                juce::MemoryBlock state;
                state.fromBase64Encoding (msg["state"].toString());
                instance->setStateInformation (state.getData(), (int) state.getSize());
            }
            instance->setRateAndBufferSizeDetails (rate, block);
            instance->prepareToPlay (rate, block);

            const int n = instance->getParameters().size();
            fromEditor = std::vector<std::atomic<float>> ((size_t) n);
            editorDirty = std::vector<std::atomic<bool>> ((size_t) n);
            for (auto* p : instance->getParameters()) p->addListener (this);

            auto answer = juce::ValueTree ("loaded");
            answer.setProperty ("ok", true, nullptr);
            answer.setProperty ("name", instance->getName(), nullptr);
            answer.setProperty ("ins", instance->getMainBusNumInputChannels(), nullptr);
            answer.setProperty ("outs", instance->getMainBusNumOutputChannels(), nullptr);
            answer.setProperty ("latency", instance->getLatencySamples(), nullptr);
            answer.setProperty ("tail", instance->getTailLengthSeconds(), nullptr);
            answer.setProperty ("midiIn", instance->acceptsMidi(), nullptr);
            answer.setProperty ("midiOut", instance->producesMidi(), nullptr);
            answer.setProperty ("editor", instance->hasEditor(), nullptr);
           #if TONKORI_SANDBOX
            answer.setProperty ("pid", (int) ::getpid(), nullptr);
           #endif
            answer.appendChild (describeParams (*instance), nullptr);
            reply (msg, answer);
            startAudio();
            startTimerHz (30);
        }

        void showEditor (bool show)
        {
            if (! show) { if (window != nullptr) window->setVisible (false); return; }
            if (window == nullptr)
            {
                auto* ed = instance->hasEditor() ? instance->createEditorIfNeeded() : nullptr;
                if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (*instance);
                struct Window : juce::DocumentWindow
                {
                    Window (const juce::String& n) : juce::DocumentWindow (n + "  (in its own process)", juce::Colours::black, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton) {}
                    void closeButtonPressed() override { setVisible (false); }
                };
                window = std::make_unique<Window> (instance->getName());
                window->setUsingNativeTitleBar (true);
                window->setContentOwned (ed, true);
                window->setResizable (ed->isResizable(), false);
                window->centreWithSize (window->getWidth(), window->getHeight());
            }
            window->setVisible (true);
            window->toFront (true);
        }

        // the plug-in's own window moved a parameter: tell the host (from the message thread, at 30 Hz)
        void parameterValueChanged (int index, float value) override
        {
            if (applyingHost.load() || ! juce::isPositiveAndBelow (index, (int) fromEditor.size())) return;
            fromEditor[(size_t) index].store (value);
            editorDirty[(size_t) index].store (true);
        }
        void parameterGestureChanged (int index, bool starting) override
        {
            juce::ValueTree g ("gesture");
            g.setProperty ("index", index, nullptr).setProperty ("begin", starting, nullptr);
            juce::MessageManager::callAsync ([this, g] { sendMessageToCoordinator (toBlock (g)); });
        }
        void timerCallback() override
        {
            juce::ValueTree changes ("params");
            for (size_t i = 0; i < editorDirty.size(); ++i)
                if (editorDirty[i].exchange (false))
                {
                    juce::ValueTree p ("p");
                    const float v = fromEditor[i].load();
                    p.setProperty ("index", (int) i, nullptr).setProperty ("value", v, nullptr);
                    if (auto* prm = instance->getParameters()[(int) i]) p.setProperty ("text", prm->getText (v, 128), nullptr);
                    changes.appendChild (p, nullptr);
                }
            if (changes.getNumChildren() > 0) sendMessageToCoordinator (toBlock (changes));
            if (instance != nullptr && instance->getLatencySamples() != lastLatency)
            {
                lastLatency = instance->getLatencySamples();
                sendMessageToCoordinator (toBlock (juce::ValueTree ("latency").setProperty ("samples", lastLatency, nullptr)));
            }
        }
        int lastLatency = -1;

        void startAudio()
        {
            audio = std::make_unique<AudioThread> (*this);
            audio->startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (9).withPeriodHz (rate / juce::jmax (16, block)));
        }
        void stopAudio()
        {
            if (audio != nullptr) { audio->signalThreadShouldExit(); audio->stopThread (2000); audio = nullptr; }
        }

        void audioLoop (juce::Thread& thread)
        {
           #if TONKORI_SANDBOX
            auto* l = mapping.layout;
            juce::AudioBuffer<float> io;
            juce::MidiBuffer midi;
            while (! thread.threadShouldExit())
            {
                toChild.wait (50);
                const int want = l->request.load (std::memory_order_acquire);
                if (want == l->done.load (std::memory_order_relaxed)) continue;
                if (hangAudio.load()) { while (! thread.threadShouldExit()) juce::Thread::sleep (10); return; }
                {
                    const juce::ScopedLock sl (processLock);
                    const int n = juce::jlimit (0, shm::maxBlock, l->samples);
                    const int total = juce::jmax (instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels());
                    const int ch = juce::jlimit (0, shm::maxChannels, total);
                    // the changes the host made (automation, its own controls), before the block
                    applyingHost.store (true);
                    for (int i = 0; i < juce::jlimit (0, shm::maxChanges, l->changes); ++i)
                        if (auto* prm = instance->getParameters()[l->change[i].index]) prm->setValue (l->change[i].value);
                    applyingHost.store (false);
                    float* chans[shm::maxChannels];
                    for (int c = 0; c < ch; ++c)
                    {
                        chans[c] = l->audio + (size_t) c * shm::maxBlock;
                        if (c >= l->channels) juce::FloatVectorOperations::clear (chans[c], n);        // a side-chain the host did not fill
                    }
                    io.setDataToReferTo (chans, ch, n);
                    midi.clear();
                    for (int i = 0; i < juce::jlimit (0, shm::maxMidi, l->midiIn); ++i)
                        midi.addEvent (l->midi[i].data, juce::jlimit (0, 16, (int) l->midi[i].size), l->midi[i].sample);
                    instance->processBlock (io, midi);
                    int out = 0;
                    for (const auto m : midi)
                    {
                        if (out >= shm::maxMidi || m.numBytes > 16) continue;
                        l->midiOutEvents[out].sample = m.samplePosition;
                        l->midiOutEvents[out].size = m.numBytes;
                        std::memcpy (l->midiOutEvents[out].data, m.data, (size_t) m.numBytes);
                        ++out;
                    }
                    l->midiOut = out;
                }
                l->done.store (want, std::memory_order_release);
                toHost.signal();
            }
           #else
            juce::ignoreUnused (thread);
           #endif
        }
    };

    //==============================================================================
    /** The host's side: a plug-in instance whose processing happens in the helper. */
    class RemoteInstance : public juce::AudioPluginInstance
    {
    public:
        /** Told when a helper goes (crashed, killed, hung): the plug-in's name. Set by the app. */
        static std::function<void (const juce::String&)>& onStopped() { static std::function<void (const juce::String&)> f; return f; }

        static std::unique_ptr<RemoteInstance> create (const juce::PluginDescription& real, double rate, int block, juce::String& error,
                                                       const juce::File& helper = helperExecutable())
        {
           #if TONKORI_SANDBOX
            auto link = std::make_unique<Link>();
            auto loaded = link->start (real, rate, block, {}, helper, error);
            if (! loaded.isValid()) return nullptr;
            return std::unique_ptr<RemoteInstance> (new RemoteInstance (real, std::move (link), loaded, rate, block, helper));
           #else
            juce::ignoreUnused (real, rate, block, helper);
            error = "Plug-ins in a process of their own need macOS.";
            return nullptr;
           #endif
        }

        ~RemoteInstance() override
        {
            if (link != nullptr) { link->owner = nullptr; link->stop(); }
        }

        //==============================================================================
        const juce::String getName() const override          { return real.name; }
        void fillInPluginDescription (juce::PluginDescription& d) const override { d = wrap (real); }
        const juce::PluginDescription& realDescription() const { return real; }
        double getTailLengthSeconds() const override          { return tail; }
        bool acceptsMidi() const override                     { return midiIn; }
        bool producesMidi() const override                    { return midiOut; }
        bool hasEditor() const override                       { return true; }
        juce::AudioProcessorEditor* createEditor() override;
        int getNumPrograms() override                         { return 1; }
        int getCurrentProgram() override                      { return 0; }
        void setCurrentProgram (int) override                 {}
        const juce::String getProgramName (int) override      { return {}; }
        void changeProgramName (int, const juce::String&) override {}

        bool isRunning() const    { return link != nullptr && link->alive.load(); }
        bool hasStopped() const   { return ! isRunning(); }
        juce::String howItStopped() const { return stoppedHow; }
        int helperPid() const     { return link != nullptr ? link->pid : -1; }

        void prepareToPlay (double r, int b) override
        {
            rate = r; block = juce::jlimit (16, shm::maxBlock, b);
            if (! isRunning()) return;
            auto answer = link->request (juce::ValueTree ("prepare").setProperty ("rate", rate, nullptr).setProperty ("block", block, nullptr), 10000);
            if (answer.isValid()) { setLatencySamples ((int) answer["latency"]); tail = (double) answer["tail"]; }
        }
        void releaseResources() override {}

        void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
        {
           #if TONKORI_SANDBOX
            const int n = buffer.getNumSamples();
            if (! isRunning() || n <= 0) return;                                       // stopped: the sound passes through untouched
            auto* l = link->mapping.layout;
            for (int start = 0; start < n; start += shm::maxBlock)
            {
                const int len = juce::jmin (shm::maxBlock, n - start);
                const int ch = juce::jmin (buffer.getNumChannels(), shm::maxChannels);
                l->samples = len;
                l->channels = ch;
                for (int c = 0; c < ch; ++c) std::memcpy (l->audio + (size_t) c * shm::maxBlock, buffer.getReadPointer (c, start), sizeof (float) * (size_t) len);
                int changes = 0;
                for (size_t i = 0; i < dirty.size() && changes < shm::maxChanges; ++i)
                    if (dirty[i].exchange (false)) l->change[changes++] = { (int32_t) i, params[(int) i]->getValue() };
                l->changes = changes;
                int events = 0;
                for (const auto m : midi)
                {
                    if (start > 0) break;                                   // MIDI goes with the first piece of a long block
                    if (events >= shm::maxMidi || m.numBytes > 16) continue;
                    l->midi[events].sample = m.samplePosition;
                    l->midi[events].size = m.numBytes;
                    std::memcpy (l->midi[events].data, m.data, (size_t) m.numBytes);
                    ++events;
                }
                l->midiIn = events;
                writeTransport (*l, start);
                const int seq = ++sequence;
                l->request.store (seq, std::memory_order_release);
                link->toChild.signal();
                if (! waitFor (*l, seq)) return;                            // gone or hung: what is left passes through
                for (int c = 0; c < ch; ++c) std::memcpy (buffer.getWritePointer (c, start), l->audio + (size_t) c * shm::maxBlock, sizeof (float) * (size_t) len);
                if (start == 0)
                {
                    midi.clear();
                    for (int i = 0; i < juce::jlimit (0, shm::maxMidi, l->midiOut); ++i)
                        midi.addEvent (l->midiOutEvents[i].data, juce::jlimit (0, 16, (int) l->midiOutEvents[i].size), l->midiOutEvents[i].sample);
                }
            }
           #else
            juce::ignoreUnused (buffer, midi);
           #endif
        }

        void getStateInformation (juce::MemoryBlock& dest) override
        {
            if (isRunning())
            {
                auto answer = link->request (juce::ValueTree ("getState"), 8000);
                if (answer.isValid()) { lastState.reset(); lastState.fromBase64Encoding (answer["data"].toString()); }
            }
            dest = lastState;                                               // stopped: the last settings it gave
        }

        void setStateInformation (const void* data, int size) override
        {
            lastState.replaceAll (data, (size_t) size);
            if (! isRunning()) return;
            auto answer = link->request (juce::ValueTree ("setState").setProperty ("data", lastState.toBase64Encoding(), nullptr), 8000);
            takeValues (answer.getChildWithName ("values"));
        }

        /** Starts a new helper with the plug-in's last known settings. */
        bool restart()
        {
           #if TONKORI_SANDBOX
            if (link != nullptr) { link->owner = nullptr; link->stop(); }
            auto fresh = std::make_unique<Link>();
            juce::String error;
            auto loaded = fresh->start (real, rate, block, lastState, helper, error);
            if (! loaded.isValid()) { stoppedHow = error; return false; }
            fresh->owner = this;
            link = std::move (fresh);
            takeValues (loaded.getChildWithName ("params"));
            setLatencySamples ((int) loaded["latency"]);
            stoppedHow.clear();
            return true;
           #else
            return false;
           #endif
        }

        void showWindow (bool show)
        {
            if (isRunning()) link->send (juce::ValueTree ("editor").setProperty ("show", show, nullptr));
        }

        /** Tests: make the helper crash, or stop answering. */
        void crashForTest() { if (isRunning()) link->send (juce::ValueTree ("crash")); }
        void hangForTest()  { if (isRunning()) link->send (juce::ValueTree ("hang")); }

        /** A parameter's text for a value: the helper's own words (asked on the message thread), else the figure. */
        juce::String textFor (int index, float value, int maxLength)
        {
            if (auto* p = params[index])
            {
                if (std::abs (value - p->getValue()) < 1.0e-6f && p->text.isNotEmpty()) return p->text.substring (0, maxLength);
                if (isRunning() && juce::MessageManager::existsAndIsCurrentThread())
                {
                    auto answer = link->request (juce::ValueTree ("text").setProperty ("index", index, nullptr).setProperty ("value", value, nullptr), 300);
                    if (answer.isValid()) return answer["text"].toString().substring (0, maxLength);
                }
            }
            return juce::String (value, 3);
        }

    private:
        //==============================================================================
        /** A JUCE parameter with the id the engine would give the plug-in's own parameter inside Tonkori. */
        struct Param : juce::AudioProcessorParameterWithID
        {
            Param (RemoteInstance& o, int i, const juce::ValueTree& v)
                : juce::AudioProcessorParameterWithID (juce::ParameterID (v["id"].toString()), v["name"].toString(),
                                                       juce::AudioProcessorParameterWithIDAttributes().withLabel (v["label"].toString())),
                  owner (o), index (i), defaultValue ((float) v["default"]), steps ((int) v["steps"]), discrete ((bool) v["discrete"]),
                  boolean ((bool) v["boolean"]), automatable ((bool) v.getProperty ("automatable", true)), text (v["text"].toString())
            { value.store ((float) v["value"]); }

            float getValue() const override                 { return value.load(); }
            void setValue (float v) override                { value.store (v); owner.changed (index); }
            float getDefaultValue() const override          { return defaultValue; }
            int getNumSteps() const override                { return steps; }
            bool isDiscrete() const override                { return discrete; }
            bool isBoolean() const override                 { return boolean; }
            bool isAutomatable() const override             { return automatable; }
            juce::String getText (float v, int max) const override { return owner.textFor (index, v, max); }
            float getValueForText (const juce::String& t) const override { return juce::jlimit (0.0f, 1.0f, t.getFloatValue()); }

            /** From the helper (its own window, or new settings): no change goes back to it. */
            void fromHelper (float v, const juce::String& t)
            {
                value.store (v);
                if (t.isNotEmpty()) text = t;
                sendValueChangedMessageToListeners (v);
            }

            RemoteInstance& owner;
            const int index;
            const float defaultValue;
            const int steps;
            const bool discrete, boolean, automatable;
            std::atomic<float> value { 0.0f };
            juce::String text;
        };

        //==============================================================================
       #if TONKORI_SANDBOX
        struct Link : juce::ChildProcessCoordinator
        {
            std::atomic<bool> alive { false };
            std::atomic<bool> stopping { false };
            RemoteInstance* owner = nullptr;
            int pid = -1;
            shm::Mapping mapping;
            shm::Wake toChild, toHost;
            juce::File folder;

            ~Link() override { stop(); folder.deleteRecursively(); }

            /** Launches a helper and loads the plug-in in it; the helper's answer, or invalid (and error) if it failed. */
            juce::ValueTree start (const juce::PluginDescription& real, double rate, int block, const juce::MemoryBlock& state,
                                   const juce::File& helper, juce::String& error)
            {
                folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("tonkori-host-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
                folder.createDirectory();
                const auto shmFile = folder.getChildFile ("audio"), down = folder.getChildFile ("to-helper"), up = folder.getChildFile ("to-host");
                if (! mapping.open (shmFile, true) || ! shm::Wake::make (down) || ! shm::Wake::make (up)
                    || ! toHost.open (up, O_RDONLY) || ! toChild.openForWriting (down))
                { error = "the files the helper shares could not be made"; return {}; }
                if (! launchWorkerProcess (helper, uid, 20000, 0)) { error = "the helper did not start"; return {}; }
                alive = true;
                const auto xml = real.createXml();
                juce::ValueTree load ("load");
                load.setProperty ("desc", xml->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()), nullptr);
                load.setProperty ("rate", rate, nullptr).setProperty ("block", block, nullptr);
                load.setProperty ("shm", shmFile.getFullPathName(), nullptr);
                load.setProperty ("toChild", down.getFullPathName(), nullptr).setProperty ("toHost", up.getFullPathName(), nullptr);
                if (state.getSize() > 0) load.setProperty ("state", state.toBase64Encoding(), nullptr);
                auto answer = request (load, 60000);                        // some plug-ins take their time the first time they open
                if (! answer.isValid() || ! (bool) answer["ok"])
                {
                    error = answer.isValid() ? answer["error"].toString() : juce::String ("the helper did not answer");
                    stop();
                    return {};
                }
                pid = (int) answer["pid"];
                return answer;
            }

            void stop()
            {
                stopping = true;
                if (alive.exchange (false)) killWorkerProcess();
                const juce::ScopedLock sl (pendingLock);
                for (auto& [rid, p] : pending) p->done.signal();
            }

            bool send (const juce::ValueTree& v) { return alive.load() && sendMessageToWorker (toBlock (v)); }

            /** Sends and waits for the answer (on the message thread, or anywhere but the connection's own thread). */
            juce::ValueTree request (juce::ValueTree v, int timeoutMs)
            {
                if (! alive.load()) return {};
                auto p = std::make_shared<Pending>();
                const int rid = ++nextRid;
                {
                    const juce::ScopedLock sl (pendingLock);
                    pending[rid] = p;
                }
                v.setProperty ("rid", rid, nullptr);
                const bool sent = sendMessageToWorker (toBlock (v));
                if (sent) p->done.wait (timeoutMs);
                const juce::ScopedLock sl (pendingLock);
                pending.erase (rid);
                return p->answer;
            }

            void handleMessageFromWorker (const juce::MemoryBlock& mb) override
            {
                auto v = fromBlock (mb);
                if (v.hasProperty ("rid"))
                {
                    const juce::ScopedLock sl (pendingLock);
                    if (auto it = pending.find ((int) v["rid"]); it != pending.end()) { it->second->answer = v; it->second->done.signal(); }
                    return;
                }
                if (owner != nullptr) owner->fromHelper (v);
            }

            void handleConnectionLost() override
            {
                const bool wasAlive = alive.exchange (false);
                {
                    const juce::ScopedLock sl (pendingLock);
                    for (auto& [rid, p] : pending) p->done.signal();
                }
                if (wasAlive && ! stopping.load() && owner != nullptr) owner->helperStopped ("it stopped (crashed, or was closed)");
            }

            struct Pending { juce::WaitableEvent done; juce::ValueTree answer; };
            juce::CriticalSection pendingLock;
            std::map<int, std::shared_ptr<Pending>> pending;
            std::atomic<int> nextRid { 0 };
        };
       #else
        struct Link { std::atomic<bool> alive { false }; RemoteInstance* owner = nullptr; int pid = -1; void stop() {} };
       #endif

        RemoteInstance (const juce::PluginDescription& r, std::unique_ptr<Link> l, const juce::ValueTree& loaded, double rt, int b, const juce::File& h)
            : juce::AudioPluginInstance (busesFor ((int) loaded["ins"], (int) loaded["outs"])),
              real (r), link (std::move (l)), helper (h), rate (rt), block (b)
        {
            link->owner = this;
            midiIn = (bool) loaded["midiIn"]; midiOut = (bool) loaded["midiOut"]; tail = (double) loaded["tail"];
            const auto list = loaded.getChildWithName ("params");
            dirty = std::vector<std::atomic<bool>> ((size_t) list.getNumChildren());
            for (int i = 0; i < list.getNumChildren(); ++i)
            {
                auto p = std::make_unique<Param> (*this, i, list.getChild (i));
                params.add (p.get());
                addHostedParameter (std::move (p));
            }
            setRateAndBufferSizeDetails (rate, block);
            setLatencySamples ((int) loaded["latency"]);
            // the settings it started with, in case it stops before it is ever asked
            auto answer = link->request (juce::ValueTree ("getState"), 8000);
            if (answer.isValid()) lastState.fromBase64Encoding (answer["data"].toString());
        }

        static BusesProperties busesFor (int ins, int outs)
        {
            auto set = [] (int n) { return n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n); };
            BusesProperties b;
            if (ins > 0) b = b.withInput ("Input", set (juce::jmin (ins, shm::maxChannels)), true);
            if (outs > 0) b = b.withOutput ("Output", set (juce::jmin (outs, shm::maxChannels)), true);
            return b;
        }

        void changed (int index) { if (juce::isPositiveAndBelow (index, (int) dirty.size())) dirty[(size_t) index].store (true); }

        void takeValues (const juce::ValueTree& list)
        {
            for (int i = 0; i < list.getNumChildren() && i < params.size(); ++i)
                params[i]->fromHelper ((float) list.getChild (i)["value"], list.getChild (i)["text"].toString());
        }

        /** What the helper says on its own: its window moved a parameter (or began or ended a gesture), its latency changed. */
        void fromHelper (const juce::ValueTree& v)
        {
            if (v.hasType ("params"))
                for (auto p : v)
                {
                    if (auto* prm = params[(int) p["index"]]) prm->fromHelper ((float) p["value"], p["text"].toString());
                }
            else if (v.hasType ("gesture"))
            {
                if (auto* prm = params[(int) v["index"]]) { if ((bool) v["begin"]) prm->beginChangeGesture(); else prm->endChangeGesture(); }
            }
            else if (v.hasType ("latency"))
                setLatencySamples ((int) v["samples"]);
        }

        void helperStopped (const juce::String& how)
        {
            stoppedHow = how;
            const auto n = real.name;
            juce::MessageManager::callAsync ([n] { if (onStopped()) onStopped() (n); });
        }

       #if TONKORI_SANDBOX
        bool waitFor (shm::Layout& l, int seq)
        {
            const auto deadline = juce::Time::getMillisecondCounterHiRes() + 250.0;
            while (l.done.load (std::memory_order_acquire) != seq)
            {
                if (! link->alive.load()) return false;
                if (juce::Time::getMillisecondCounterHiRes() > deadline)
                {
                    // hung: the helper is let go, so a crashed or frozen plug-in costs one late block and no more
                    if (link->alive.exchange (false))
                    {
                        stoppedHow = "it stopped answering (hung)";
                        auto* lk = link.get();
                        const auto n = real.name;
                        juce::MessageManager::callAsync ([lk, n, safe = juce::WeakReference<RemoteInstance> (this)]
                        {
                            if (safe != nullptr && safe->link.get() == lk) lk->killWorkerProcess();
                            if (onStopped()) onStopped() (n);
                        });
                    }
                    return false;
                }
                link->toHost.wait (2);
            }
            return true;
        }

        void writeTransport (shm::Layout& l, int offset)
        {
            l.playing = l.recording = l.looping = 0;
            l.timeSamples = offset; l.ppq = l.ppqBar = 0.0; l.bpm = 120.0; l.sigNum = 4; l.sigDen = 4; l.loopStartPpq = l.loopEndPpq = 0.0;
            if (auto* ph = getPlayHead())
                if (auto pos = ph->getPosition())
                {
                    l.playing = pos->getIsPlaying() ? 1 : 0;
                    l.recording = pos->getIsRecording() ? 1 : 0;
                    l.looping = pos->getIsLooping() ? 1 : 0;
                    l.timeSamples = pos->getTimeInSamples().orFallback (0) + offset;
                    l.bpm = pos->getBpm().orFallback (120.0);
                    l.ppq = pos->getPpqPosition().orFallback (0.0) + offset / juce::jmax (1.0, rate) * l.bpm / 60.0;
                    l.ppqBar = pos->getPpqPositionOfLastBarStart().orFallback (0.0);
                    if (auto sig = pos->getTimeSignature()) { l.sigNum = sig->numerator; l.sigDen = sig->denominator; }
                    if (auto loop = pos->getLoopPoints()) { l.loopStartPpq = loop->ppqStart; l.loopEndPpq = loop->ppqEnd; }
                }
        }
       #endif

        const juce::PluginDescription real;
        std::unique_ptr<Link> link;
        const juce::File helper;
        double rate = 48000.0, tail = 0.0;
        int block = 512;
        bool midiIn = false, midiOut = false;
        juce::Array<Param*> params;
        std::vector<std::atomic<bool>> dirty;
        juce::MemoryBlock lastState;
        juce::String stoppedHow;
        int sequence = 0;
        JUCE_DECLARE_WEAK_REFERENCEABLE (RemoteInstance)
    };

    //==============================================================================
    /** What the engine's plug-in window shows for an insert in its own process: what it is, and its window,
        which the helper draws (or, if the helper has stopped, why, and Restart). */
    class Placeholder : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit Placeholder (RemoteInstance& r) : juce::AudioProcessorEditor (r), remote (r)
        {
            show.setButtonText ("Show its window");
            show.onClick = [this] { remote.showWindow (true); };
            restart.setButtonText ("Restart it");
            restart.onClick = [this] { remote.restart(); remote.showWindow (true); update(); };
            addAndMakeVisible (show);
            addChildComponent (restart);
            setSize (380, 116);
            remote.showWindow (true);
            update();
            startTimerHz (4);
        }
        ~Placeholder() override { remote.showWindow (false); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (findColour (juce::ResizableWindow::backgroundColourId));
            g.setColour (findColour (juce::Label::textColourId));
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText (remote.getName(), 14, 10, getWidth() - 28, 18, juce::Justification::left);
            g.setFont (juce::FontOptions (12.5f));
            g.setColour (findColour (juce::Label::textColourId).withAlpha (0.75f));
            const auto said = remote.isRunning() ? juce::String ("Runs in a process of its own: if it crashes, Tonkori plays on. Its window is the helper's.")
                                                 : "It has stopped: " + remote.howItStopped() + ". The insert lets the sound through until it is restarted.";
            g.drawFittedText (said, 14, 32, getWidth() - 28, 40, juce::Justification::topLeft, 3);
        }

        void resized() override
        {
            show.setBounds (14, getHeight() - 36, 150, 24);
            restart.setBounds (14, getHeight() - 36, 150, 24);
        }

    private:
        RemoteInstance& remote;
        juce::TextButton show, restart;
        bool shownRunning = true;
        void update() { show.setVisible (remote.isRunning()); restart.setVisible (! remote.isRunning()); repaint(); }
        void timerCallback() override { if (remote.isRunning() != shownRunning) { shownRunning = remote.isRunning(); update(); } }
    };

    inline juce::AudioProcessorEditor* RemoteInstance::createEditor() { return new Placeholder (*this); }

    //==============================================================================
    /** The format the engine finds a wrapped description's instance through. */
    class Format : public juce::AudioPluginFormat
    {
    public:
        juce::String getName() const override { return formatName; }
        void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& out, const juce::String& id) override
        {
            if (auto d = unwrap (id)) out.add (new juce::PluginDescription (wrap (*d)));
        }
        bool fileMightContainThisPluginType (const juce::String& id) override   { return id.startsWith (idPrefix); }
        juce::String getNameOfPluginFromIdentifier (const juce::String& id) override { if (auto d = unwrap (id)) return d->name; return id; }
        bool pluginNeedsRescanning (const juce::PluginDescription&) override    { return false; }
        bool doesPluginStillExist (const juce::PluginDescription& d) override  { return unwrap (d.fileOrIdentifier).has_value(); }
        bool canScanForPlugins() const override                                 { return false; }
        bool isTrivialToScan() const override                                   { return true; }
        juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override { return {}; }
        juce::FileSearchPath getDefaultLocationsToSearch() override             { return {}; }
        bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

    protected:
        void createPluginInstance (const juce::PluginDescription& d, double rate, int block, PluginCreationCallback cb) override
        {
            auto real = unwrap (d.fileOrIdentifier);
            if (! real) { cb (nullptr, "Not a plug-in description: " + d.name); return; }
            juce::String error;
            if (auto r = RemoteInstance::create (*real, rate, block, error)) cb (std::move (r), {});
            else cb (nullptr, real->name + " could not start in its own process: " + error);
        }
    };

    //==============================================================================
    // inserts: in their own process, or back inside
    /** The real description behind a hosted plug-in (unwrapped if it runs in its own process). */
    inline std::optional<juce::PluginDescription> realDescriptionOf (te::ExternalPlugin& ext)
    {
        if (auto* r = dynamic_cast<RemoteInstance*> (ext.getAudioPluginInstance())) return r->realDescription();
        if (auto d = unwrap (ext.desc.fileOrIdentifier)) return d;
        if (auto* inst = ext.getAudioPluginInstance()) return inst->getPluginDescription();
        return {};                                       // not loaded: there is nothing to move
    }

    inline bool runsInOwnProcess (te::Plugin& p)
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);
        return ext != nullptr && isWrapped (ext->desc);
    }

    /** A third-party plug-in can be moved into a process of its own, or back (Tonkori's own processors cannot crash it). */
    inline bool canRunInOwnProcess (te::Plugin& p)
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);
        if (ext == nullptr || ! TONKORI_SANDBOX) return false;
        if (runsInOwnProcess (p)) return true;
        auto real = realDescriptionOf (*ext);
        return real && real->pluginFormatName != tonkori::fx::formatName;
    }

    /** Moves a plug-in into a process of its own, or back into Tonkori's: the same insert, with its settings,
        its switches and its automation, in the same place. One undo step is the caller's. */
    inline te::Plugin::Ptr setOwnProcess (te::Plugin& p, bool own)
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);
        auto* list = p.getOwnerList();
        if (ext == nullptr || list == nullptr || own == runsInOwnProcess (p)) return &p;
        auto real = realDescriptionOf (*ext);
        if (! real) return {};
        const int at = list->getPlugins().indexOf (&p);
        ext->flushPluginStateToValueTree();
        auto v = te::ExternalPlugin::create (p.engine, own ? wrap (*real) : *real);
        static const juce::Array<juce::Identifier> descIds { te::IDs::type, te::IDs::uniqueId, te::IDs::uid, te::IDs::filename, te::IDs::name, te::IDs::manufacturer, te::IDs::id };
        for (int i = 0; i < p.state.getNumProperties(); ++i)
            if (const auto name = p.state.getPropertyName (i); ! descIds.contains (name)) v.setProperty (name, p.state[name], nullptr);
        for (auto child : p.state) v.appendChild (child.createCopy(), nullptr);
        v.setProperty (te::IDs::id, p.edit.createNewItemID().toVar(), nullptr);
        te::Plugin::Ptr keep (&p);
        auto fresh = p.edit.getPluginCache().createNewPlugin (v);
        if (fresh == nullptr) return {};
                keep->deleteFromParent();
        list->insertPlugin (fresh, at, nullptr);
        return fresh;
    }


    /** A description the engine meets in a session (it is not in the scanned list): the wrapped one, rebuilt. */
    inline std::unique_ptr<juce::PluginDescription> findWrapped (const juce::String& fileOrId)
    {
        if (auto d = unwrap (fileOrId)) return std::make_unique<juce::PluginDescription> (wrap (*d));
        return {};
    }
}

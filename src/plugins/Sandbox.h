#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"

#if JUCE_MAC || JUCE_LINUX
 #include <fcntl.h>
 #include <poll.h>
 #include <signal.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <sys/wait.h>
 #include <unistd.h>
 #include <chrono>
 #include <condition_variable>
 #include <mutex>
 #include <thread>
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
    through JUCE's child-process pipe; a long message goes through a file beside the mapped one and only its
    name through the pipe (see pack). A block that does not come back in time (a quarter of a second) is
    passed through, and the helper counts as hung.

    A helper that is let go is asked to leave and given a few seconds; one that hung is not asked. Either way
    its process is ended if it is still there, and collected (Reaper). A helper whose host has gone leaves by
    itself, even with its message thread held by the plug-in.

    The plug-in's window is the helper's. It floats over Tonkori while Tonkori or the helper is in front, as
    the windows of plug-ins inside Tonkori do; the keys it does not use go to Tonkori (Space plays), and
    Command-Q with it in front is passed on to Tonkori. */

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

    /** The longest message that goes through the pipe itself. JUCE's pipe is written by its own ping thread as well
        as by ours, with no lock between them, and a write is only whole up to PIPE_BUF bytes (512 on macOS): a ping
        could land inside a longer message and break the stream for good. JUCE adds 8 bytes of its own. */
    constexpr size_t longestInPipe = 384;

    /** A message ready for the pipe: itself if it is short, else written to a file in the link's folder and
        replaced by that file's path. */
    inline juce::MemoryBlock pack (const juce::ValueTree& v, const juce::File& folder, const char* side, std::atomic<int>& counter)
    {
        auto block = toBlock (v);
        if (block.getSize() <= longestInPipe || folder == juce::File()) return block;
        const auto file = folder.getChildFile (juce::String (side) + juce::String (++counter));
        if (! file.replaceWithData (block.getData(), block.getSize())) return block;      // nowhere to put it: as it is
        return toBlock (juce::ValueTree ("file").setProperty ("path", file.getFullPathName(), nullptr));
    }

    /** What pack sent: the message itself, read from its file (which is then removed) if it went that way. */
    inline juce::ValueTree unpack (const juce::MemoryBlock& mb)
    {
        auto v = fromBlock (mb);
        if (! v.hasType ("file")) return v;
        const juce::File file (v["path"].toString());
        juce::MemoryBlock data;
        const bool read = file.loadFileAsData (data);
        file.deleteFile();
        return read ? fromBlock (data) : juce::ValueTree();
    }

    //==============================================================================
    // what both processes map
    namespace shm
    {
        constexpr int maxChannels = 64, maxBlock = 8192, maxMidi = 2048, maxChanges = 1024;
        struct Midi { int32_t sample, size; uint8_t data[16]; };
        struct Change { int32_t index; float value; };
        struct Layout
        {
            uint32_t magic;
            std::atomic<int32_t> request, done;
            int32_t samples, channels, midiIn, midiOut, changes;
            int32_t playing, recording, looping, sigNum, sigDen, nonRealtime;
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
                if (::poll (&p, 1, ms) <= 0) return false;                 // nothing came in time
                bool got = false;
                char buf[64];
                while (::read (fd, buf, sizeof (buf)) > 0) got = true;
                // Ready, and nothing to read: the other side has closed its end (it has gone, or is going), and poll
                // says so at once, every time (as an end of file on macOS, as a hang-up on Linux). Waiting here keeps
                // a thread that asks again and again (a realtime one, in the helper) from spinning on it.
                if (! got) ::usleep ((useconds_t) (1000 * juce::jlimit (1, 20, ms)));
                return got;
            }
        };
       #endif
    }

    //==============================================================================
    /** What the host and its helpers do, line by line, in one file (TONKORI_SANDBOX_LOG, which a helper gets from
        its host): starts, loads, stops and what went wrong. It is what there is to go on when a helper does not
        answer on a machine nobody can look into. */
    inline juce::String& logPath()
    {
        static juce::String path = juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_LOG", {});
        return path;
    }
    inline void log (const juce::String& line)
    {
        const auto& path = logPath();
        if (path.isEmpty()) return;
        static juce::CriticalSection lock;
        const juce::ScopedLock sl (lock);
        juce::String stamped;
        stamped << juce::Time::getCurrentTime().formatted ("%H:%M:%S.") << juce::String (juce::Time::getCurrentTime().getMilliseconds()).paddedLeft ('0', 3)
               #if TONKORI_SANDBOX
                << "  [" << (int) ::getpid() << "]  "
               #else
                << "  "
               #endif
                << line << "\n";
        juce::File (path).appendText (stamped, false, false, "\n");
    }
    /** The host's choice of file, for itself and for the helpers it starts from now on. A file that has grown
        long starts again. */
    inline void setLogFile (const juce::File& file)
    {
        if (file.getSize() > 256 * 1024) file.deleteFile();
        logPath() = file.getFullPathName();
       #if TONKORI_SANDBOX
        ::setenv ("TONKORI_SANDBOX_LOG", file.getFullPathName().toRawUTF8(), 1);
       #endif
    }

    /** What a Tonkori that crashed could not put away: the folders its helpers shared with it (each with the mapped
        audio block, about 2 MB). Those nobody has touched for a day are removed; a running Tonkori touches its own. */
    inline int clearLeftovers (const juce::File& in = juce::File::getSpecialLocation (juce::File::tempDirectory))
    {
        int removed = 0;
        const auto before = juce::Time::getCurrentTime() - juce::RelativeTime::days (1.0);
        for (auto& folder : in.findChildFiles (juce::File::findDirectories, false, "tonkori-host-*"))
            if (folder.getLastModificationTime() < before && folder.deleteRecursively()) ++removed;
        return removed;
    }

   #if TONKORI_SANDBOX
    //==============================================================================
    /** Helpers that were let go. Each has a while to leave by itself (a plug-in may have things to put away), then
        is made to: a plug-in that hangs never would leave. Their end is collected here, so none stays behind as a
        zombie. Plain C++ threads: this outlives JUCE at shutdown. */
    class Reaper
    {
    public:
        static Reaper& get() { static Reaper r; return r; }

        /** The process is ended if it is still there after graceMs (0: now), and collected. */
        void add (int pid, int graceMs)
        {
            if (pid <= 0) return;
            {
                const std::lock_guard<std::mutex> l (mutex);
                const auto deadline = Clock::now() + std::chrono::milliseconds (graceMs);
                bool known = false;
                for (auto& e : list)
                    if (e.pid == pid) { e.deadline = std::min (e.deadline, deadline); known = true; }
                if (! known) list.push_back ({ pid, deadline, false });
                if (! worker.joinable()) worker = std::thread ([this] { run(); });
            }
            wake.notify_all();
        }

        /** Whether a process is still there (a zombie counts: it has not been collected). */
        static bool exists (int pid) { return pid > 0 && (::kill (pid, 0) == 0 || errno == EPERM); }

        /** Whether a helper of this process still runs. One that has ended is collected by asking. */
        static bool running (int pid)
        {
            int status = 0;
            return pid > 0 && ::waitpid ((pid_t) pid, &status, WNOHANG) == 0;
        }

        ~Reaper()
        {
            {
                const std::lock_guard<std::mutex> l (mutex);
                quitting = true;
                // Tonkori is quitting: what is still leaving has a second and a half more, and Tonkori waits
                // three at the most for the last of them to be collected
                const auto now = Clock::now();
                for (auto& e : list) e.deadline = std::min (e.deadline, now + std::chrono::milliseconds (1500));
                quitBy = now + std::chrono::milliseconds (3000);
            }
            wake.notify_all();
            if (worker.joinable()) worker.join();
        }

    private:
        using Clock = std::chrono::steady_clock;
        struct Entry { int pid; Clock::time_point deadline; bool ended; };
        std::mutex mutex;
        std::condition_variable wake;
        std::vector<Entry> list;
        std::thread worker;
        bool quitting = false;
        Clock::time_point quitBy;

        void run()
        {
            std::unique_lock<std::mutex> l (mutex);
            for (;;)
            {
                for (size_t i = list.size(); i-- > 0;)
                {
                    int status = 0;
                    const auto r = ::waitpid ((pid_t) list[i].pid, &status, WNOHANG);
                    if (r != 0) { list.erase (list.begin() + (long) i); continue; }      // gone and collected, or not ours to wait for
                    if (! list[i].ended && Clock::now() >= list[i].deadline)
                    {
                        ::kill ((pid_t) list[i].pid, SIGKILL);                           // still ours and still running (waitpid just said so)
                        list[i].ended = true;
                    }
                }
                if (quitting && (list.empty() || Clock::now() >= quitBy)) return;
                if (list.empty()) wake.wait (l);
                else wake.wait_for (l, std::chrono::milliseconds (20));
            }
        }
    };
   #endif

   #if TONKORI_SANDBOX
    //==============================================================================
    /** A crash in a helper: the process ends at once, with a line in the log. Left to the system, macOS writes a
        crash report first (seconds during which the helper is neither running nor gone) and may show "Tonkori DAW
        quit unexpectedly" for a process the user never started. Tonkori says which plug-in stopped, and why. */
    namespace crash
    {
        inline char logFile[1024] = {}, noteFile[1024] = {};
        inline const char* const noteName = "crashed";

        inline void handler (int sig)
        {
            // only what may be called from a signal handler
            if (noteFile[0] != 0)
            {
                // for the host: that it was a crash, and which (the file's one byte is the signal's number)
                const int fd = ::open (noteFile, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (fd >= 0)
                {
                    const char c = (char) sig;
                    [[maybe_unused]] const auto written = ::write (fd, &c, 1);
                    ::close (fd);
                }
            }
            if (logFile[0] != 0)
            {
                const int fd = ::open (logFile, O_WRONLY | O_APPEND | O_CREAT, 0600);
                if (fd >= 0)
                {
                    const char* what = sig == SIGSEGV ? "              helper: its plug-in crashed it (bad memory access)\n"
                                     : sig == SIGBUS  ? "              helper: its plug-in crashed it (bus error)\n"
                                     : sig == SIGILL  ? "              helper: its plug-in crashed it (illegal instruction)\n"
                                     : sig == SIGFPE  ? "              helper: its plug-in crashed it (arithmetic error)\n"
                                     : sig == SIGTRAP ? "              helper: its plug-in crashed it (trap)\n"
                                     : sig == SIGABRT ? "              helper: its plug-in crashed it (abort)\n"
                                                      : "              helper: its plug-in crashed it (bad system call)\n";
                    size_t n = 0;
                    while (what[n] != 0) ++n;
                    [[maybe_unused]] const auto written = ::write (fd, what, n);
                    ::close (fd);
                }
            }
            ::_exit (128 + sig);
        }

        inline void install()
        {
            logPath().copyToUTF8 (logFile, sizeof (logFile) - 1);
            for (int sig : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT, SIGSYS }) ::signal (sig, handler);
        }

        /** The note a crashed helper left in its link's folder, in words; nothing if there is none. */
        inline juce::String noteIn (const juce::File& folder)
        {
            juce::MemoryBlock note;
            if (! folder.getChildFile (noteName).loadFileAsData (note) || note.getSize() < 1) return {};
            const int sig = (int) note[0];
            return sig == SIGSEGV ? "bad memory access" : sig == SIGBUS ? "bus error" : sig == SIGILL ? "illegal instruction"
                 : sig == SIGFPE ? "arithmetic error" : sig == SIGTRAP ? "trap" : sig == SIGABRT ? "abort"
                 : sig == SIGSYS ? "bad system call" : "signal " + juce::String (sig);
        }
    }
   #endif

    //==============================================================================
    /** The helper's side: one plug-in, its window, its audio thread. Lives in the helper process. */
    class Worker : public juce::ChildProcessWorker, private juce::Timer, private juce::AudioProcessorParameter::Listener,
                   private juce::AudioProcessorListener
    {
    public:
        Worker()
        {
            juce::addDefaultFormatsToManager (formats);
            formats.addFormat (std::make_unique<fx::Format>());
            if (moreFormats()) moreFormats() (formats);
           #if TONKORI_SANDBOX
            ::signal (SIGPIPE, SIG_IGN);                              // the host gone: a write fails, it does not kill us
            crash::install();
           #endif
        }

        /** Further plug-in formats for the helper to know (the self-test's own test plug-in). Set before a Worker is made. */
        static std::function<void (juce::AudioPluginFormatManager&)>& moreFormats() { static std::function<void (juce::AudioPluginFormatManager&)> f; return f; }

        /** Brings the host's windows back to the front when the plug-in's window closes (this helper is in front
            then, so macOS lets it hand the front over). Set by the app when it starts as a helper. */
        static std::function<void()>& hostToFront() { static std::function<void()> f; return f; }

        ~Worker() override
        {
            living->store (false);
            stopTimer();
            stopAudio();
            window = nullptr;
            if (instance != nullptr)
            {
                instance->removeListener (this);
                for (auto* p : instance->getParameters()) p->removeListener (this);
            }
            instance = nullptr;
        }

        /** True once the host has gone, or has let this helper go. A program that is not a JUCE application
            (the self-test, as its own helper) runs its message loop until then. */
        bool hostGone() const { return gone->load(); }

        /** The system asked this helper to quit (Command-Q with the plug-in's window in front): that was meant
            for Tonkori, so Tonkori is told, and the helper stays. */
        void askHostToQuit() { send (juce::ValueTree ("quit")); }

        void handleConnectionLost() override { leave (gone, quitBegun, "helper: the host has let this helper go, or has gone"); }

        /** The helper leaves: its message thread is asked to quit. As a last resort, since a plug-in that holds the
            message thread would keep this process for ever: if the message thread has not begun to quit in five
            seconds, or not finished in thirty, the process ends here. Touches nothing of the Worker (it may be on
            its way out), so it can be called from any thread. */
        static void leave (std::shared_ptr<std::atomic<bool>> gone, std::shared_ptr<std::atomic<bool>> begun, const char* why)
        {
            if (gone->exchange (true)) return;
            log (why);
           #if TONKORI_SANDBOX
            std::thread ([begun]
            {
                for (int i = 0; i < 50 && ! begun->load(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (100));
                if (begun->load()) std::this_thread::sleep_for (std::chrono::seconds (30));
                ::_exit (0);
            }).detach();
           #endif
            juce::MessageManager::callAsync ([begun]
            {
                begun->store (true);
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->quit();
            });
        }

        /** The host's process is looked for once a second. If it has gone without a word (it crashed, it was
            force-quit), this helper is nobody's: it leaves, whatever its plug-in is doing. (The pipe would tell too,
            but only through the message thread, or after its twenty seconds of silence.) */
        void watchHost()
        {
           #if TONKORI_SANDBOX
            const auto host = ::getppid();
            std::thread ([host, alive = living, gonePtr = gone, begun = quitBegun]
            {
                while (alive->load() && ! gonePtr->load())
                {
                    if (::getppid() != host) { leave (gonePtr, begun, "helper: the host's process is no longer there"); return; }
                    std::this_thread::sleep_for (std::chrono::milliseconds (500));
                }
            }).detach();
           #endif
        }

        void handleConnectionMade() override
        {
            log ("helper: connected");
           #if TONKORI_SANDBOX
            // tests: a helper that is gone the moment it has connected, before it says a word
            if (juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_TEST", {}) == "goneAtOnce") { log ("helper: (test) gone at once"); ::_exit (3); }
           #endif
            juce::ValueTree hello ("hello");
           #if TONKORI_SANDBOX
            hello.setProperty ("pid", (int) ::getpid(), nullptr);
           #endif
            send (hello);
        }

        void handleMessageFromCoordinator (const juce::MemoryBlock& mb) override
        {
            auto msg = unpack (mb);
            static const bool everything = juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_LOG_ALL", {}).isNotEmpty();
            const bool routine = msg.hasType ("text") || msg.hasType ("front") || msg.hasType ("getState") || msg.hasType ("setState")
                                  || msg.hasType ("prepare") || msg.hasType ("setParams");
            if (! msg.hasType ("front") && ! msg.hasType ("still") && (everything || ! routine)) log ("helper: asked to " + msg.getType().toString());
            if (msg.hasType ("front")) { hostInFront = (bool) msg["front"]; return; }
            if (msg.hasType ("still")) return;                                  // (the host making sure this helper is there)
            static const bool testing = juce::SystemStats::getEnvironmentVariable ("TONKORI_SANDBOX_TEST", {}).isNotEmpty();
            if (testing)
            {
                if (msg.hasType ("crash"))
                {
                    // tests: a plug-in that crashes, as one would (on the audio thread or not)
                    volatile int* nowhere = nullptr;
                    *nowhere = 1;
                }
                if (msg.hasType ("hang"))
                {
                    // tests: a plug-in that hangs for good: the next block never comes back, and the message
                    // thread is held, so nothing this process does by itself would ever end it
                    hangAudio = true;
                    juce::MessageManager::callAsync ([] { for (;;) juce::Thread::sleep (50); });
                    return;
                }
                if (msg.hasType ("moveParam"))
                {
                    // tests: the plug-in's own window moves a parameter
                    juce::MessageManager::callAsync ([this, msg, alive = living]
                    {
                        if (! alive->load() || instance == nullptr) return;
                        if (auto* prm = instance->getParameters()[(int) msg["index"]]) prm->setValueNotifyingHost ((float) msg["value"]);
                    });
                    return;
                }
                if (msg.hasType ("closeWindow"))
                {
                    // tests: the plug-in's window closed with its own close button
                    juce::MessageManager::callAsync ([this, alive = living] { if (alive->load() && window != nullptr) window->closeButtonPressed(); });
                    return;
                }
                if (msg.hasType ("pressKey"))
                {
                    // tests: a key in the plug-in's window that the plug-in does not use
                    juce::MessageManager::callAsync ([this, msg, alive = living]
                    {
                        if (alive->load() && window != nullptr) window->keyPressed (juce::KeyPress ((int) msg["code"], juce::ModifierKeys ((int) msg["mods"]), 0));
                    });
                    return;
                }
            }
            juce::MessageManager::callAsync ([this, msg, alive = living] { if (alive->load()) handle (msg); });
        }

        /** Connects to the host that started this helper. The helper can be up before the host has opened its
            end of the pipe (JUCE starts the helper first), so it tries for a while. */
        bool connect (const juce::String& commandLine)
        {
            // JUCE wants the command line to start with the "--tonkori-host:" argument (an app's does; argv has the program first)
            const auto prefix = "--" + uid + ":";
            const auto arg = prefix + commandLine.fromFirstOccurrenceOf (prefix, false, false).upToFirstOccurrenceOf (" ", false, false);
            log ("helper: started (" + juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFileName() + " " + arg + ")");
            for (int i = 0; i < 500; ++i)                                    // up to 10 s
            {
                if (initialiseFromCommandLine (arg, uid, 20000))
                {
                    log ("helper: reached the host's pipe at try " + juce::String (i + 1));
                    watchHost();
                    return true;
                }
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
        std::vector<std::atomic<float>> fromHost;                        // the value the host last set (-1: none since the plug-in moved it)
        std::atomic<bool> applyingHost { false };
        std::atomic<bool> hostInFront { true };
        std::shared_ptr<std::atomic<bool>> gone { std::make_shared<std::atomic<bool>> (false) };        // the host has gone, or let this helper go
        std::shared_ptr<std::atomic<bool>> living { std::make_shared<std::atomic<bool>> (true) };       // false once this is destroyed
        std::shared_ptr<std::atomic<bool>> quitBegun { std::make_shared<std::atomic<bool>> (false) };
        juce::File folder;                                               // the link's folder, for long messages
        std::atomic<int> sent { 0 };

        bool send (const juce::ValueTree& v) { return sendMessageToCoordinator (pack (v, folder, "helper-", sent)); }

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
        juce::CriticalSection processLock;                               // the audio thread against prepare
        static constexpr int maxTotalChannels = 256;
        juce::AudioBuffer<float> spare;                                  // the plug-in's channels beyond those the mapped file carries

        /** Called where the plug-in is prepared (never on the audio thread). */
        void sizeSpare()
        {
            const int total = juce::jlimit (0, maxTotalChannels, juce::jmax (instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()));
            spare.setSize (juce::jmax (0, total - shm::maxChannels), shm::maxBlock, false, true, true);
        }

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
            send (answer);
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
                    sizeSpare();
                }
                reply (msg, juce::ValueTree ("prepared").setProperty ("latency", instance->getLatencySamples(), nullptr)
                                                       .setProperty ("tail", instance->getTailLengthSeconds(), nullptr));
            }
            else if (msg.hasType ("getState"))
            {
                // (as a host does it with a plug-in inside its own process: the audio thread is not held meanwhile; a
                // plug-in whose settings take long to write would otherwise miss its block and be taken for hung)
                juce::MemoryBlock state;
                instance->getStateInformation (state);
                statePending.store (false);
                reply (msg, juce::ValueTree ("state").setProperty ("data", state.toBase64Encoding(), nullptr));
            }
            else if (msg.hasType ("setParams"))
            {
                // after a restart: the parameters as the host last knew them, on top of the settings it started with
                applyingHost.store (true);
                for (auto p : msg)
                {
                    const int i = (int) p["index"];
                    if (auto* prm = instance->getParameters()[i])
                    {
                        if (juce::isPositiveAndBelow (i, (int) fromHost.size())) fromHost[(size_t) i].store ((float) p["value"]);
                        prm->setValue ((float) p["value"]);
                    }
                }
                applyingHost.store (false);
                auto answer = juce::ValueTree ("paramsSet");
                answer.appendChild (values(), nullptr);
                reply (msg, answer);
            }
            else if (msg.hasType ("setState"))
            {
                juce::MemoryBlock state;
                state.fromBase64Encoding (msg["data"].toString());
                instance->setStateInformation (state.getData(), (int) state.getSize());
                statePending.store (false);
                // the answer carries every value as it now is: what the plug-in says about them afterwards (many say it
                // late) is not news, and what it said before is out of date
                for (size_t i = 0; i < fromHost.size(); ++i)
                {
                    editorDirty[i].store (false);
                    if (auto* prm = instance->getParameters()[(int) i]) fromHost[i].store (prm->getValue());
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
                if (msg.hasProperty ("show")) showEditor ((bool) msg["show"]);
                const bool showing = window != nullptr && window->isVisible();
                reply (msg, juce::ValueTree ("editor").setProperty ("showing", showing, nullptr)
                                                      .setProperty ("width", showing ? window->getWidth() : 0, nullptr)
                                                      .setProperty ("height", showing ? window->getHeight() : 0, nullptr)
                                                      .setProperty ("floating", showing && window->isAlwaysOnTop(), nullptr)
                                                      .setProperty ("inFront", juce::Process::isForegroundProcess(), nullptr));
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
            folder = juce::File (msg["shm"].toString()).getParentDirectory();
           #if TONKORI_SANDBOX
            folder.getChildFile (crash::noteName).getFullPathName().copyToUTF8 (crash::noteFile, sizeof (crash::noteFile) - 1);
           #endif
            auto xml = juce::parseXML (msg["desc"].toString());
            juce::PluginDescription d;
            if (xml == nullptr || ! d.loadFromXml (*xml)) { loaded (msg, {}, "the description could not be read"); return; }
            log ("helper: loading " + d.name + " (" + d.pluginFormatName + ")");
            rate = (double) msg["rate"]; block = juce::jlimit (16, shm::maxBlock, (int) msg["block"]);
            // asynchronously: an Audio Unit of the newer kind (AUv3) cannot be made while the message thread waits for it.
            // Its answer can come on another thread (the system's): what follows it (the window, the pipe, the audio
            // thread) is done on the message thread
            formats.createPluginInstanceAsync (d, rate, block, [this, msg, alive = living] (std::unique_ptr<juce::AudioPluginInstance> made, const juce::String& error)
            {
                if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                {
                    if (alive->load()) loaded (msg, std::move (made), error);
                    return;
                }
                auto held = std::make_shared<std::unique_ptr<juce::AudioPluginInstance>> (std::move (made));
                juce::MessageManager::callAsync ([this, msg, error, held, alive]
                {
                    if (alive->load()) loaded (msg, std::move (*held), error);
                });
            });
        }

        void loaded (const juce::ValueTree& msg, std::unique_ptr<juce::AudioPluginInstance> made, const juce::String& error)
        {
            log (juce::String ("helper: the plug-in's answer is taken on the ")
                 + (juce::MessageManager::getInstance()->isThisTheMessageThread() ? "message thread" : "wrong thread"));
            instance = std::move (made);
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
                                                      .setProperty ("error", instance == nullptr ? (error.isNotEmpty() ? error : juce::String ("the plug-in did not open"))
                                                                                                 : juce::String ("the helper could not reach the host's audio"), nullptr));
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
            sizeSpare();

            const int n = instance->getParameters().size();
            fromEditor = std::vector<std::atomic<float>> ((size_t) n);
            editorDirty = std::vector<std::atomic<bool>> ((size_t) n);
            fromHost = std::vector<std::atomic<float>> ((size_t) n);
            for (auto& v : fromHost) v.store (-1.0f);
            for (auto* p : instance->getParameters()) p->addListener (this);
            instance->addListener (this);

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
            answer.appendChild (describeParams (*instance), nullptr);
            startAudio();
            answer.setProperty ("realtime", audioIsRealtime, nullptr);
            reply (msg, answer);
            startTimerHz (30);
            log ("helper: " + instance->getName() + " is ready (" + juce::String (n) + " parameters, audio thread "
                     + juce::String (audioIsRealtime ? "realtime" : "at the highest ordinary priority") + ")");
        }

        /** The plug-in's window, in this process. It floats over Tonkori while Tonkori or this helper is in
            front (as the windows of plug-ins inside Tonkori do), and passes on the keys the plug-in does not use. */
        struct Window : juce::DocumentWindow
        {
            Window (Worker& w, const juce::String& n)
                : juce::DocumentWindow (n + "  (in its own process)", juce::Colours::black, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
                  owner (w) {}
            void closeButtonPressed() override
            {
                setVisible (false);
                owner.settingsTouched();
                owner.send (juce::ValueTree ("windowClosed"));
                if (hostToFront()) hostToFront()();
            }
            bool keyPressed (const juce::KeyPress& k) override
            {
                if (k == juce::KeyPress ('w', juce::ModifierKeys::commandModifier, 0)) { closeButtonPressed(); return true; }
                juce::ValueTree key ("key");
                key.setProperty ("code", k.getKeyCode(), nullptr).setProperty ("mods", k.getModifiers().getRawFlags(), nullptr)
                   .setProperty ("char", (int) k.getTextCharacter(), nullptr);
                owner.send (key);
                return true;
            }
            Worker& owner;
        };

        bool shouldFloat() const { return hostInFront.load() || juce::Process::isForegroundProcess(); }

        void showEditor (bool show)
        {
            if (! show) { if (window != nullptr && window->isVisible()) { window->setVisible (false); settingsTouched(); } return; }
            if (window == nullptr)
            {
                auto* ed = instance->hasEditor() ? instance->createEditorIfNeeded() : nullptr;
                if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (*instance);
                window = std::make_unique<Window> (*this, instance->getName());
                window->setUsingNativeTitleBar (true);
                window->setContentOwned (ed, true);
                window->setResizable (ed->isResizable(), false);
                window->centreWithSize (window->getWidth(), window->getHeight());
                log ("helper: window made for " + instance->getName() + " (" + juce::String (window->getWidth()) + " x " + juce::String (window->getHeight()) + ")");
            }
            window->setAlwaysOnTop (shouldFloat());
            window->setVisible (true);
            window->toFront (true);
        }

        // the plug-in's own window moved a parameter: tell the host (from the message thread, at 30 Hz)
        void parameterValueChanged (int index, float value) override
        {
            if (applyingHost.load() || ! juce::isPositiveAndBelow (index, (int) fromEditor.size())) return;
            // a plug-in that reports, late, the value the host has just set: that is the host's own change coming
            // back, and sent on it would fight the automation that set it
            if (std::abs (fromHost[(size_t) index].load() - value) < 1.0e-6f) return;
            fromHost[(size_t) index].store (-1.0f);
            fromEditor[(size_t) index].store (value);
            editorDirty[(size_t) index].store (true);
            settingsTouched();
        }
        /** The plug-in changed something by itself (its window, a preset it loaded): two seconds after the last such
            change its settings go to the host unasked, so that a crash later costs nothing that was set before it. */
        void settingsTouched()
        {
            stateTouchedAt.store (juce::Time::getMillisecondCounter());
            statePending.store (true);
        }
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override
        {
            if (details.programChanged || details.nonParameterStateChanged) settingsTouched();
        }

        void parameterGestureChanged (int index, bool starting) override
        {
            if (! starting) settingsTouched();
            juce::ValueTree g ("gesture");
            g.setProperty ("index", index, nullptr).setProperty ("begin", starting, nullptr);
            juce::MessageManager::callAsync ([this, g, alive = living] { if (alive->load()) send (g); });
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
            if (changes.getNumChildren() > 0) send (changes);
            if (instance != nullptr && instance->getLatencySamples() != lastLatency)
            {
                lastLatency = instance->getLatencySamples();
                send (juce::ValueTree ("latency").setProperty ("samples", lastLatency, nullptr));
            }
            if (window != nullptr && window->isVisible() && window->isAlwaysOnTop() != shouldFloat()) window->setAlwaysOnTop (shouldFloat());
            if (instance != nullptr && statePending.load() && juce::Time::getMillisecondCounter() - stateTouchedAt.load() > 2000)
            {
                statePending.store (false);
                juce::MemoryBlock state;
                instance->getStateInformation (state);
                send (juce::ValueTree ("state").setProperty ("data", state.toBase64Encoding(), nullptr));
            }
        }
        std::atomic<bool> statePending { false };
        std::atomic<juce::uint32> stateTouchedAt { 0 };
        int lastLatency = -1;
        bool audioIsRealtime = false;

        void startAudio()
        {
            audio = std::make_unique<AudioThread> (*this);
            audioIsRealtime = audio->startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (9).withPeriodHz (rate / juce::jmax (16, block)));
            if (! audioIsRealtime) audio->startThread (juce::Thread::Priority::highest);       // not granted: still a thread, or no block would ever come back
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
                // (if the plug-in is being prepared at this moment the block is not kept waiting for it: it goes back as
                // it came. The host does not send blocks while it prepares a plug-in; this is for the one that would.)
                if (const juce::ScopedTryLock sl (processLock); sl.isLocked())
                {
                    const juce::ScopedNoDenormals noDenormals;            // as on the engine's own audio thread
                    const int n = juce::jlimit (0, shm::maxBlock, l->samples);
                    if (instance->isNonRealtime() != (l->nonRealtime != 0)) instance->setNonRealtime (l->nonRealtime != 0);
                    // every channel the plug-in has, on all its buses: the first ones are the mapped file's (the main
                    // input and output, which is what the engine gives and takes); the rest (a side-chain nobody feeds,
                    // an instrument's further outputs) are this helper's own, silent in and unheard out
                    const int total = juce::jlimit (0, maxTotalChannels, juce::jmax (instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()));
                    const int ch = juce::jmin (total, shm::maxChannels);
                    // the changes the host made (automation, its own controls), before the block
                    applyingHost.store (true);
                    for (int i = 0; i < juce::jlimit (0, shm::maxChanges, l->changes); ++i)
                        if (auto* prm = instance->getParameters()[l->change[i].index])
                        {
                            fromHost[(size_t) l->change[i].index].store (l->change[i].value);
                            prm->setValue (l->change[i].value);
                        }
                    applyingHost.store (false);
                    float* chans[maxTotalChannels];
                    for (int c = 0; c < ch; ++c)
                    {
                        chans[c] = l->audio + (size_t) c * shm::maxBlock;
                        if (c >= l->channels) juce::FloatVectorOperations::clear (chans[c], n);        // a channel the host did not fill
                    }
                    const int more = juce::jmin (total - ch, spare.getNumChannels());
                    for (int c = 0; c < more; ++c)
                    {
                        chans[ch + c] = spare.getWritePointer (c);
                        juce::FloatVectorOperations::clear (chans[ch + c], juce::jmin (n, spare.getNumSamples()));
                    }
                    io.setDataToReferTo (chans, ch + more, n);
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
                else
                    l->midiOut = 0;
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
        /** A key pressed in a helper's window that the plug-in did not use: Tonkori's shortcuts take it. Set by the app. */
        static std::function<void (const juce::KeyPress&)>& onKey() { static std::function<void (const juce::KeyPress&)> f; return f; }
        /** Command-Q with a helper's window in front: Tonkori is asked to quit, as if it had been in front. Set by the app. */
        static std::function<void()>& onQuitAsked() { static std::function<void()> f; return f; }
        /** Brings another process's windows to the front (the helper's, when its window is asked for), and Tonkori's
            own back when that window closes. Set by the app (macOS). */
        static std::function<void (int pid)>& bringToFront() { static std::function<void (int)> f; return f; }
        /** The plug-in's window was closed in the helper (its close button, Command-W): Tonkori's side of it closes
            too, so the insert's slot says the same. Set by the app. */
        static std::function<void (RemoteInstance&)>& onWindowClosed() { static std::function<void (RemoteInstance&)> f; return f; }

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
            if (link != nullptr) { link->setOwner (nullptr); link->stop(); }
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
        /** Why it stopped. Once its process has been collected, a crash is called a crash, with what it was. */
        juce::String howItStopped() const
        {
           #if TONKORI_SANDBOX
            if (link != nullptr && ! link->alive.load())
                if (const auto crashed = link->crashedHow(); crashed.isNotEmpty())
                    return "it crashed (" + crashed + ")";
           #endif
            return stoppedHow;
        }
        int helperPid() const     { return link != nullptr ? link->pid.load() : -1; }
        /** Whether the helper's audio thread was granted realtime priority (else it runs at the highest ordinary one). */
        bool helperAudioIsRealtime() const { return realtime; }
        /** Blocks that went to the helper and came back. */
        juce::int64 blocksThrough() const { return blocks.load(); }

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
                l->nonRealtime = isNonRealtime() ? 1 : 0;
                writeTransport (*l, start);
                const int seq = ++sequence;
                l->request.store (seq, std::memory_order_release);
                link->toChild.signal();
                if (! waitFor (*l, seq)) return;                            // gone or hung: what is left passes through
                blocks.fetch_add (1, std::memory_order_relaxed);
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
                if (answer.isValid()) keepState (answer["data"].toString());
            }
            dest = lastKnownState();                                        // stopped: the last settings it gave
        }

        void setStateInformation (const void* data, int size) override
        {
            juce::String encoded;
            {
                const juce::ScopedLock sl (stateLock);
                lastState.replaceAll (data, (size_t) size);
                encoded = lastState.toBase64Encoding();
            }
            if (! isRunning()) return;
            auto answer = link->request (juce::ValueTree ("setState").setProperty ("data", encoded, nullptr), 8000);
            takeValues (answer.getChildWithName ("values"));
        }

        /** The settings the helper last gave: asked for (a save), or sent by it two seconds after its plug-in changed
            something by itself. What a restart starts from. */
        juce::MemoryBlock lastKnownState() const { const juce::ScopedLock sl (stateLock); return lastState; }

        /** Starts a new helper with the plug-in's last known settings. */
        bool restart()
        {
           #if TONKORI_SANDBOX
            if (link != nullptr) { link->setOwner (nullptr); link->stop(); }
            auto fresh = std::make_unique<Link>();
            juce::String error;
            auto loaded = fresh->start (real, rate, block, lastKnownState(), helper, error);
            if (! loaded.isValid()) { stoppedHow = error; return false; }
            fresh->setOwner (this);
            link = std::move (fresh);
            realtime = (bool) loaded["realtime"];
            // It starts from the last settings it gave. The parameters are as this process last knew them (what the
            // host set since, what its own window reported): where they differ they are put back on top, so what
            // was set after those settings were given is not lost with the crash.
            const auto started = loaded.getChildWithName ("params");
            juce::ValueTree back ("setParams");
            for (int i = 0; i < params.size() && i < started.getNumChildren(); ++i)
                if (std::abs ((float) started.getChild (i)["value"] - params[i]->getValue()) > 1.0e-6f)
                    back.appendChild (juce::ValueTree ("p").setProperty ("index", i, nullptr).setProperty ("value", params[i]->getValue(), nullptr), nullptr);
            if (back.getNumChildren() > 0)
            {
                const auto answer = link->request (back, 5000);
                takeValues (answer.getChildWithName ("values"));            // as the plug-in took them (a stepped one may round)
            }
            setLatencySamples ((int) loaded["latency"]);
            stoppedHow.clear();
            return true;
           #else
            return false;
           #endif
        }

        /** Shows the plug-in's window (the helper makes it, which is waited for as it is for a plug-in inside
            Tonkori, and the helper is then brought to the front), or hides it. */
        void showWindow (bool show)
        {
            if (! isRunning()) return;
            if (! show) { link->send (juce::ValueTree ("editor").setProperty ("show", false, nullptr)); return; }
            const auto answer = link->request (juce::ValueTree ("editor").setProperty ("show", true, nullptr), 8000);
            if (answer.isValid() && (bool) answer["showing"] && bringToFront() && helperPid() > 0) bringToFront() (helperPid());
        }

        /** What the helper's window is doing: showing, width, height, floating (over other windows), inFront (the
            helper is the application in front). Invalid if the helper does not answer. */
        juce::ValueTree windowState() { return isRunning() ? link->request (juce::ValueTree ("editor"), 3000) : juce::ValueTree(); }

        /** Tests: make the helper crash, or hang for good; press a key in its window that the plug-in does not use. */
        void moveParamForTest (int index, float value)
        {
            if (isRunning()) link->send (juce::ValueTree ("moveParam").setProperty ("index", index, nullptr).setProperty ("value", value, nullptr));
        }
        void crashForTest() { if (isRunning()) link->send (juce::ValueTree ("crash")); }
        void hangForTest()  { if (isRunning()) link->send (juce::ValueTree ("hang")); }
        void closeWindowForTest() { if (isRunning()) link->send (juce::ValueTree ("closeWindow")); }
        void pressKeyForTest (const juce::KeyPress& k)
        {
            if (isRunning()) link->send (juce::ValueTree ("pressKey").setProperty ("code", k.getKeyCode(), nullptr).setProperty ("mods", k.getModifiers().getRawFlags(), nullptr));
        }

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
        struct Link : juce::ChildProcessCoordinator, private juce::Timer
        {
            std::atomic<bool> alive { false };
            std::atomic<bool> stopping { false };
            std::atomic<int> pid { -1 };
            shm::Mapping mapping;
            shm::Wake toChild, toHost;
            juce::File folder;
            juce::String name;

            ~Link() override { stop(); folder.deleteRecursively(); }

            /** Whose helper this is: what the helper says on its own goes there. Cleared (under the lock, so
                nothing is still on its way in) before the instance goes. */
            void setOwner (RemoteInstance* o) { const juce::ScopedLock sl (ownerLock); owner = o; }

            /** Launches a helper and loads the plug-in in it; the helper's answer, or invalid (and error) if it failed. */
            juce::ValueTree start (const juce::PluginDescription& real, double rate, int block, const juce::MemoryBlock& state,
                                   const juce::File& helper, juce::String& error)
            {
                name = real.name;
                folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("tonkori-host-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
                folder.createDirectory();
                const auto shmFile = folder.getChildFile ("audio"), down = folder.getChildFile ("to-helper"), up = folder.getChildFile ("to-host");
                if (! mapping.open (shmFile, true) || ! shm::Wake::make (down) || ! shm::Wake::make (up)
                    || ! toHost.open (up, O_RDONLY) || ! toChild.openForWriting (down))
                {
                    error = "the files the helper shares could not be made in " + folder.getFullPathName();
                    log ("host: " + name + ": " + error);
                    return {};
                }
                log ("host: starting a helper for " + name + " (" + helper.getFullPathName() + ")");
                // alive before the launch: a helper that connects and is gone at once (the launch returns after it has
                // connected) is then seen to have gone, and not taken for one that is still to answer
                alive = true;
                if (! helper.existsAsFile() || ! launchWorkerProcess (helper, uid, 20000, 0))
                {
                    alive = false;
                    error = "the helper did not start (" + helper.getFullPathName() + ")";
                    log ("host: " + name + ": " + error);
                    return {};
                }
                // The helper says hello (with its process id) as soon as it has the pipe. One that is gone before it
                // says it is seen by a word sent to it, which no one is there to read: the pipe's own notice of a lost
                // helper comes through the message thread, and that is the thread waiting here.
                bool answered = false;
                for (int waited = 0; waited < 15000 && alive.load(); waited += 100)
                {
                    if (hello.wait (100)) { answered = true; break; }
                    if (! sendMessageToWorker (pack (juce::ValueTree ("still"), folder, "host-", sent))) alive = false;
                }
                if (! answered || ! alive.load())
                {
                    error = alive.load() ? "the helper started and did not answer" : "the helper stopped as soon as it started (it may have crashed)";
                    log ("host: " + name + ": " + error);
                    stop (! answered);                                     // one that does not answer is ended, not asked
                    return {};
                }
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
                    error = answer.isValid() ? answer["error"].toString()
                                             : juce::String (alive.load() ? "the plug-in did not open in a minute" : "the helper stopped while the plug-in opened (it may have crashed it)");
                    log ("host: " + name + " did not load: " + error);
                    if (answer.isValid()) stop(); else stop (true);         // no answer: it is not asked to leave, it is made to
                    return {};
                }
                log ("host: " + name + " runs in helper " + juce::String (pid.load())
                         + ((bool) answer["realtime"] ? "" : " (its audio thread was not granted realtime priority)"));
                startTimer (250);                                           // the helper takes Tonkori to be in front until told otherwise
                return answer;
            }

            /** Lets the helper go: asked to leave and given three seconds, or (hung) ended at once. */
            void stop (bool hung = false)
            {
                stopTimer();
                stopping = true;
                const bool was = alive.exchange (false);
                killWorkerProcess();                                        // asks it to leave, and ends the pipe's thread
                {
                    const juce::ScopedLock sl (pendingLock);
                    for (auto& [rid, p] : pending) p->done.signal();
                }
                if (const int id = pid.exchange (-1); id > 0)
                {
                    if (was || hung) log ("host: " + name + ": helper " + juce::String (id) + (hung ? " is ended" : " is let go"));
                    Reaper::get().add (id, hung ? 0 : 3000);
                }
            }

            bool send (const juce::ValueTree& v) { return alive.load() && sendMessageToWorker (pack (v, folder, "host-", sent)); }

            /** If the helper crashed: what its note says (read once it is there). */
            juce::String crashedHow()
            {
                const juce::ScopedLock sl (crashLock);
                if (crashNote.isEmpty()) crashNote = crash::noteIn (folder);
                return crashNote;
            }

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
                const bool wasSent = sendMessageToWorker (pack (v, folder, "host-", sent));
                if (wasSent) p->done.wait (timeoutMs);
                const juce::ScopedLock sl (pendingLock);
                pending.erase (rid);
                return p->answer;
            }

            void handleMessageFromWorker (const juce::MemoryBlock& mb) override
            {
                auto v = unpack (mb);
                if (v.hasType ("hello")) { pid = (int) v["pid"]; hello.signal(); return; }
                if (v.hasProperty ("rid"))
                {
                    const juce::ScopedLock sl (pendingLock);
                    if (auto it = pending.find ((int) v["rid"]); it != pending.end()) { it->second->answer = v; it->second->done.signal(); }
                    return;
                }
                const juce::ScopedLock sl (ownerLock);
                if (owner != nullptr) owner->fromHelper (v);
            }

            void handleConnectionLost() override
            {
                const bool wasAlive = alive.exchange (false);
                hello.signal();
                {
                    const juce::ScopedLock sl (pendingLock);
                    for (auto& [rid, p] : pending) p->done.signal();
                }
                if (! wasAlive || stopping.load()) return;
                log ("host: " + name + ": the helper has gone (it crashed, or was closed)");
                if (const int id = pid.load(); id > 0) Reaper::get().add (id, 2000);       // collected; ended if it is somehow still there
                const juce::ScopedLock sl (ownerLock);
                if (owner != nullptr) owner->helperStopped ("it stopped (crashed, or was closed)");
            }

            /** The helper's window floats over Tonkori while Tonkori is in front: it is told when that changes. */
            void timerCallback() override
            {
                const bool front = juce::Process::isForegroundProcess();
                if (front != toldFront && send (juce::ValueTree ("front").setProperty ("front", front, nullptr))) toldFront = front;
            }

            struct Pending { juce::WaitableEvent done; juce::ValueTree answer; };
            juce::CriticalSection pendingLock, ownerLock, crashLock;
            juce::String crashNote;
            std::map<int, std::shared_ptr<Pending>> pending;
            std::atomic<int> nextRid { 0 }, sent { 0 };
            juce::WaitableEvent hello { true };                             // stays signalled once the helper has said it
            RemoteInstance* owner = nullptr;
            bool toldFront = true;
        };
       #else
        struct Link
        {
            std::atomic<bool> alive { false };
            std::atomic<int> pid { -1 };
            void setOwner (RemoteInstance*) {}
            void stop (bool = false) {}
            bool send (const juce::ValueTree&) { return false; }
            juce::ValueTree request (juce::ValueTree, int) { return {}; }
        };
       #endif

        RemoteInstance (const juce::PluginDescription& r, std::unique_ptr<Link> l, const juce::ValueTree& loaded, double rt, int b, const juce::File& h)
            : juce::AudioPluginInstance (busesFor ((int) loaded["ins"], (int) loaded["outs"])),
              real (r), link (std::move (l)), helper (h), rate (rt), block (b)
        {
            link->setOwner (this);
            realtime = (bool) loaded["realtime"];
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
            if (answer.isValid()) keepState (answer["data"].toString());
        }

        void keepState (const juce::String& encoded)
        {
            juce::MemoryBlock state;
            state.fromBase64Encoding (encoded);
            const juce::ScopedLock sl (stateLock);
            lastState = state;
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
            else if (v.hasType ("state"))
                keepState (v["data"].toString());                           // sent unasked, after its plug-in changed something by itself
            else if (v.hasType ("key"))
            {
                const juce::KeyPress key ((int) v["code"], juce::ModifierKeys ((int) v["mods"]), (juce::juce_wchar) (int) v["char"]);
                juce::MessageManager::callAsync ([key] { if (onKey()) onKey() (key); });
            }
            else if (v.hasType ("quit"))
                juce::MessageManager::callAsync ([] { if (onQuitAsked()) onQuitAsked()(); });
            else if (v.hasType ("windowClosed"))
                juce::MessageManager::callAsync ([safe = juce::WeakReference<RemoteInstance> (this)]
                {
                    if (safe != nullptr && onWindowClosed()) onWindowClosed() (*safe);
                    if (bringToFront()) bringToFront() (0);                // 0: Tonkori itself
                });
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
            // Playing, a block has a quarter of a second. Rendering, there is no clock to keep and a plug-in may take
            // as long over a block as its best quality needs: it has a minute, and is only given up sooner if its
            // process has gone.
            const bool rendering = isNonRealtime();
            const auto began = juce::Time::getMillisecondCounterHiRes();
            const auto deadline = began + (rendering ? 60000.0 : 250.0);
            auto nextLook = began + 250.0;
            while (l.done.load (std::memory_order_acquire) != seq)
            {
                if (! link->alive.load()) return false;
                const auto now = juce::Time::getMillisecondCounterHiRes();
                bool gone = false;
                if (rendering && now > nextLook)
                {
                    nextLook = now + 250.0;
                    const int id = link->pid.load();
                    gone = id > 0 && ! Reaper::running (id);
                }
                if (now > deadline || gone)
                {
                    // hung: the helper is let go, so a crashed or frozen plug-in costs one late block and no more
                    if (link->alive.exchange (false))
                    {
                        stoppedHow = "it stopped answering (hung, or crashed)";
                        if (const int id = link->pid.load(); id > 0) Reaper::get().add (id, 0);        // ended now: it is not asked
                        auto* lk = link.get();
                        const auto n = real.name;
                        juce::MessageManager::callAsync ([lk, n, safe = juce::WeakReference<RemoteInstance> (this)]
                        {
                            log ("host: " + n + ": a block did not come back in a quarter of a second; its helper is ended");
                            if (safe != nullptr && safe->link.get() == lk) lk->stop (true);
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
        bool midiIn = false, midiOut = false, realtime = false;
        std::atomic<juce::int64> blocks { 0 };
        juce::Array<Param*> params;
        std::vector<std::atomic<bool>> dirty;
        juce::MemoryBlock lastState;
        juce::CriticalSection stateLock;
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
            update();
            startTimerHz (8);
        }
        ~Placeholder() override { if (wasShowing) remote.showWindow (false); }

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
        bool shownRunning = true, wasShowing = false;
        void update() { show.setVisible (remote.isRunning()); restart.setVisible (! remote.isRunning()); repaint(); }

        /** The helper's window goes with this one: shown when this is shown, hidden when this is hidden. Tonkori keeps a
            plug-in's editor when its window closes, so this is not made and unmade with each opening: it is asked
            whether it is showing. */
        void timerCallback() override
        {
            if (const bool showing = isShowing(); showing != wasShowing)
            {
                wasShowing = showing;
                remote.showWindow (showing);
            }
            if (remote.isRunning() != shownRunning)
            {
                shownRunning = remote.isRunning();
                if (shownRunning && wasShowing) remote.showWindow (true);      // restarted (from its menu) with this open: its own window comes back
                update();
            }
        }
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

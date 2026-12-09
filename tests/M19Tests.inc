// Included by EngineSelfTest.cpp. Build 36: readable crashes and freezes.
// Each crash is a child process (the self-test relaunched), so the real handler runs and the
// process really ends: the report must name the thread and carry the faulting stack, also on a
// signal stack (where the system's backtrace() comes back empty on the Mac).

namespace reporttest
{
    inline const char* const childFlag = "--tonkori-report-child";

    inline int* volatile nowhere = nullptr;              // volatile: the compiler can't see it is null (else it drops the call)
    [[gnu::noinline]] inline void faultHere()
    {
        *nowhere = 7;
    }
    [[gnu::noinline]] inline void level3() { faultHere(); asm volatile (""); }
    [[gnu::noinline]] inline void level2() { level3(); asm volatile (""); }
    [[gnu::noinline]] inline void level1() { level2(); asm volatile (""); }

    inline int (*volatile recurseFn) (int) = nullptr;
    [[gnu::noinline]] inline int recurse (int n) { volatile char pad[512]; pad[0] = (char) n; return recurseFn (n + 1) + pad[0]; }

    /** The relaunched self-test: install the app's handlers, then fail as asked. */
    inline int childMain (const juce::String& mode)
    {
        tonkori::safety::installCrashHandling ("test");
        tonkori::safety::setSessionForReports (juce::File ("/Sessions/Report Test.tki"));
        tonkori::safety::note ("about to fail: " + mode);

        if (mode == "freeze")
        {
            // the interface blocked for 3 s (the watchdog's limit is 1 s here), then free again
            auto dog = std::make_unique<tonkori::safety::Watchdog>();
            juce::MessageManager::callAsync ([] { tonkori::safety::note ("blocking"); juce::Thread::sleep (3000); });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (4500);
            dog.reset();
            return 0;
        }

        te::PluginCrashGuard::call ([] {});           // a plug-in call first: the handler now runs on a signal stack
        if (mode == "main") level1();
        if (mode == "abort") std::abort();
        if (mode == "overflow") { recurseFn = recurse; return recurseFn (0); }
        if (mode == "thread")
        {
            std::thread t ([]
            {
                juce::Thread::setCurrentThreadName ("Tonkori worker");      // Linux keeps 15 characters
                te::PluginCrashGuard::call ([] {});
                level1();
            });
            t.join();
        }
        return 3;                                      // still alive: the fault didn't happen
    }

    inline int frameLines (const juce::String& text)
    {
        int n = 0;
        for (auto& l : juce::StringArray::fromLines (text.fromFirstOccurrenceOf ("most recent call first):", false, false)))
            if (l.startsWith ("#")) ++n;
        return n;
    }

    inline juce::File newestIn (const juce::File& dir, const juce::String& pattern)
    {
        juce::File best;
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, pattern))
            if (best == juce::File() || f.getLastModificationTime() > best.getLastModificationTime()) best = f;
        return best;
    }

    inline juce::String runChild (const juce::File& logs, const juce::String& mode, const char* freezeSeconds = nullptr)
    {
        logs.deleteRecursively();
        logs.createDirectory();
        ::setenv ("TONKORI_LOGS_DIR", logs.getFullPathName().toRawUTF8(), 1);
        if (freezeSeconds != nullptr) ::setenv ("TONKORI_FREEZE_SECONDS", freezeSeconds, 1);
        juce::ChildProcess child;
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        juce::String out;
        if (child.start (juce::StringArray { exe, childFlag, mode }, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            out = child.readAllProcessOutput();
            child.waitForProcessToFinish (60000);
        }
        ::unsetenv ("TONKORI_LOGS_DIR");
        ::unsetenv ("TONKORI_FREEZE_SECONDS");
        return out;
    }

    inline void tests (const juce::File& dir)
    {
        const auto logs = dir.getChildFile ("report-logs");
        const auto exeName = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFileName();

        // on the interface thread, after a plug-in call (the case that used to give an empty stack)
        {
            runChild (logs, "main");
            const auto report = newestIn (logs, "crash *.txt");
            const auto text = report.loadFileAsString();
            int ours = 0;
            for (auto& l : juce::StringArray::fromLines (text.fromFirstOccurrenceOf ("most recent call first):", false, false)))
                if (l.startsWith ("#") && l.contains (exeName)) ++ours;
            check (report.existsAsFile() && text.contains ("bad memory access") && text.contains ("Thread: main (the interface)")
                   && text.contains ("about to fail: main") && text.contains ("Session: /Sessions/Report Test.tki")
                   && frameLines (text) >= 5 && ours >= 4,
                   "Crash on the interface thread after a plug-in call: report names the thread, the session, the last action, and a stack of "
                   + juce::String (frameLines (text)) + " frames (" + juce::String (ours) + " in the app)");
            check (text.contains (" build ") && text.contains ("Launched: ") && text.contains ("Return addresses:"),
                   "The report carries the build number, the launch time, and the raw addresses before anything that could block");
        }

        // on another thread, by name
        {
            runChild (logs, "thread");
            const auto text = newestIn (logs, "crash *.txt").loadFileAsString();
            check (text.contains ("Thread: Tonkori worker") && frameLines (text) >= 4,
                   "Crash on another thread: the report names it and carries its stack (" + juce::String (frameLines (text)) + " frames)");
        }

        // unbounded recursion on the interface thread (the + menu crash of 7 December)
        {
            runChild (logs, "overflow");
            const auto text = newestIn (logs, "crash *.txt").loadFileAsString();
            check (text.contains ("Signal: ") && text.contains ("Thread: main") && frameLines (text) >= 5,
                   "Stack overflow on the interface thread is reported, with its stack (" + juce::String (frameLines (text)) + " frames)");
        }

        // abort
        {
            runChild (logs, "abort");
            const auto text = newestIn (logs, "crash *.txt").loadFileAsString();
            check (text.contains ("Signal: " + juce::String (SIGABRT)) && text.contains ("an abort") && frameLines (text) >= 3,
                   "An abort is reported with its stack");
        }

        // a freeze that recovers: kept as a stall report, with what the interface thread was doing
        {
            runChild (logs, "freeze", "1");
            const auto stall = newestIn (logs, "stall *.txt");
            const auto text = stall.loadFileAsString();
            check (stall.existsAsFile() && text.contains ("had not responded") && text.contains ("Recovered after")
                   && text.contains ("blocking") && frameLines (text) >= 3,
                   "The interface blocked for 3 s: a stall report with the interface thread's stack (" + juce::String (frameLines (text)) + " frames), marked recovered");
        }

        // names readable at the next launch
        {
            const auto readable = tonkori::safety::demangled ("#2   0x0000000100001234  Tonkori DAW + 0x00001234  _ZN13MainComponent7performERKN4juce24ApplicationCommandTarget14InvocationInfoE + 120");
            check (readable.contains ("MainComponent::perform"), "Report names become readable C++ at the next launch");
        }

        // the stack walk itself, on a made-up stack: pc, link register, then the frame chain
        {
            uintptr_t mem[16] {};
            const uintptr_t base = 1000;
            auto at = [&] (uintptr_t a) -> uintptr_t& { return mem[(a - base) / sizeof (uintptr_t)]; };
            // frame A at base+0: [next = base+32, ret = 0xA1]; frame B at base+32: [next = base+64, ret = 0xB1]; frame C: [0, 0]
            at (base) = base + 4 * sizeof (uintptr_t);       at (base + sizeof (uintptr_t)) = 0xA1;
            at (base + 4 * sizeof (uintptr_t)) = base + 8 * sizeof (uintptr_t); at (base + 5 * sizeof (uintptr_t)) = 0xB1;
            auto read = [&] (uintptr_t a, uintptr_t* o, int n)
            {
                if (a < base || a + (uintptr_t) n * sizeof (uintptr_t) > base + sizeof (mem)) return false;
                for (int i = 0; i < n; ++i) o[i] = at (a + (uintptr_t) i * sizeof (uintptr_t));
                return true;
            };
            tonkori::safety::detail::Regs r;
            r.pc = 0x50; r.lr = 0x60; r.fp = base; r.valid = true;
            uintptr_t frames[16];
            bool usedLr = false;
            const int n = tonkori::safety::detail::walkFrames (r, frames, 16, read, &usedLr);
            check (n == 4 && frames[0] == 0x50 && frames[1] == 0x60 && frames[2] == 0xA1 && frames[3] == 0xB1 && usedLr,
                   "Stack walk: pc, the link register (a caller not yet in the chain), then each saved return address");
            r.lr = 0xA1;                                     // the link register already saved in the first frame: not repeated
            const int m = tonkori::safety::detail::walkFrames (r, frames, 16, read, &usedLr);
            check (m == 3 && frames[1] == 0xA1 && ! usedLr, "Stack walk: a link register already in the chain is not listed twice");
        }
    }
}

#pragma once

#include <JuceHeader.h>
#include <cxxabi.h>

#if JUCE_MAC || JUCE_LINUX
 #include <execinfo.h>
 #include <fcntl.h>
 #include <unistd.h>
 #include <ctime>
 #include <dlfcn.h>
 #include <signal.h>
 #include <pthread.h>
 #include <sys/types.h>
 #if JUCE_MAC
  #include <sys/ucontext.h>
  #include <mach/mach.h>
  #include <mach/mach_vm.h>
 #else
  #include <ucontext.h>
  #include <sys/uio.h>
  #include <sys/syscall.h>
 #endif
 #define TONKORI_SIGNAL_SAFE_REPORT 1
#else
 #define TONKORI_SIGNAL_SAFE_REPORT 0
#endif

namespace te = tracktion;

/*  Tonkori's safety net, for what testing can't rule out:

    - Breadcrumbs: the last actions (commands, clicks, plug-in windows, clip moves, sessions),
      kept in fixed memory so a crash report can say what was happening.
    - Crash reports: on a fatal signal the report (build, time, signal, thread, breadcrumbs, the
      faulting thread's stack) goes to ~/Library/Logs/Tonkori DAW (on the Mac). The stack is
      walked from the registers the signal saved, so it is complete even when the handler runs
      on a signal stack (where the system's backtrace() finds nothing). The process then ends
      by the signal's default action, so macOS writes its own crash report as well.
    - A freeze watchdog: if the interface stops responding for 10 s, it writes a freeze report
      with the interface thread's stack; if it recovers, the report is kept as a stall.
    - A running marker: present while the app runs, removed last on a clean quit. Found at
      launch, it means the last run ended abnormally: the app offers the session's autosave.
    - Autosave: the session is written every minute (when changed) to its Session File Backups
      folder, never over the session itself.
    - Plug-in quarantine: plug-ins that crashed are remembered; loading one again asks first. */

namespace tonkori::build
{
    const char* number();      // src/safety/BuildInfo.cpp (the CI run number, or "local")
    const char* commit();

    /** "0.5.0 build 36 (1a2b3c4)" */
    inline juce::String describe (const juce::String& version)
    {
        juce::String s = version + " build " + juce::String (number());
        const juce::String c (commit());
        if (c.isNotEmpty()) s << " (" << c.substring (0, 7) << ")";
        return s;
    }
}

namespace tonkori::safety
{
    //==============================================================================
    // Breadcrumbs (any thread writes; the crash handler reads)
    namespace detail
    {
        constexpr int numCrumbs = 64, crumbLength = 240;
        inline char crumbs[numCrumbs][crumbLength] {};
        inline std::atomic<int> nextCrumb { 0 };
        inline char reportPath[2048] {};
        inline char logsPath[2048] {};
        inline char versionText[192] {};
        inline char executablePath[2048] {};
        inline char executableName[256] {};
        inline char sessionPath[2048] {};
        inline char launchText[32] {};
        inline const void* executableBase = nullptr;
        inline long tzOffsetSeconds = 0;
        inline std::atomic<int> reporting { 0 };
    }

    inline void note (const juce::String& what)
    {
        const auto line = juce::Time::getCurrentTime().formatted ("%H:%M:%S  ") + what.replaceCharacters ("\r\n", "  ");
        const int i = detail::nextCrumb.fetch_add (1) % detail::numCrumbs;
        line.copyToUTF8 (detail::crumbs[i], (size_t) detail::crumbLength);
    }

    inline juce::StringArray recentActions()
    {
        juce::StringArray a;
        const int n = detail::nextCrumb.load();
        for (int k = juce::jmax (0, n - detail::numCrumbs); k < n; ++k)
            a.add (juce::String::fromUTF8 (detail::crumbs[k % detail::numCrumbs]));
        return a;
    }

    //==============================================================================
    inline juce::File logsFolder()
    {
        const auto custom = juce::SystemStats::getEnvironmentVariable ("TONKORI_LOGS_DIR", {});
       #if JUCE_MAC
        auto d = custom.isNotEmpty() ? juce::File (custom) : juce::File ("~/Library/Logs/Tonkori DAW");
       #else
        auto d = custom.isNotEmpty() ? juce::File (custom)
                                     : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Tonkori DAW").getChildFile ("Logs");
       #endif
        d.createDirectory();
        return d;
    }

    inline juce::File runningMarker() { return logsFolder().getChildFile ("running.txt"); }

   #if TONKORI_SIGNAL_SAFE_REPORT
    //==============================================================================
    // Writing inside a signal handler: system calls and fixed buffers only.
    namespace detail
    {
        inline size_t length (const char* s) { size_t n = 0; while (s != nullptr && s[n] != 0) ++n; return n; }
        inline void put (int fd, const char* s) { if (s != nullptr) (void) ::write (fd, s, length (s)); }

        inline void putInt (int fd, long long v)
        {
            char b[24]; int n = 0;
            const bool neg = v < 0;
            unsigned long long u = neg ? (unsigned long long) (-(v + 1)) + 1 : (unsigned long long) v;
            do { b[n++] = (char) ('0' + (int) (u % 10)); u /= 10; } while (u != 0 && n < 22);
            if (neg) b[n++] = '-';
            char out[24]; int k = 0;
            while (n > 0) out[k++] = b[--n];
            (void) ::write (fd, out, (size_t) k);
        }

        inline void putHex (int fd, uintptr_t v, int digits = 16)
        {
            char out[2 + 16];
            out[0] = '0'; out[1] = 'x';
            for (int i = 0; i < digits; ++i)
                out[2 + i] = "0123456789abcdef"[(v >> (4 * (digits - 1 - i))) & 0xf];
            (void) ::write (fd, out, (size_t) (2 + digits));
        }

        inline void putPadded (int fd, long long v, int width)
        {
            char b[24]; int n = 0;
            unsigned long long u = (unsigned long long) (v < 0 ? 0 : v);
            do { b[n++] = (char) ('0' + (int) (u % 10)); u /= 10; } while (u != 0 && n < 22);
            while (n < width) b[n++] = '0';
            char out[24]; int k = 0;
            while (n > 0) out[k++] = b[--n];
            (void) ::write (fd, out, (size_t) k);
        }

        /** "2026-12-08 20:45:53" in local time (the offset was taken at launch: gmtime_r takes no lock). */
        inline void putTime (int fd, time_t t, char dateSep = '-', char timeSep = ':')
        {
            t += (time_t) tzOffsetSeconds;
            struct tm v {};
            gmtime_r (&t, &v);
            const char ds[2] { dateSep, 0 }, ts[2] { timeSep, 0 };
            putPadded (fd, v.tm_year + 1900, 4); put (fd, ds); putPadded (fd, v.tm_mon + 1, 2); put (fd, ds); putPadded (fd, v.tm_mday, 2);
            put (fd, " ");
            putPadded (fd, v.tm_hour, 2); put (fd, ts); putPadded (fd, v.tm_min, 2); put (fd, ts); putPadded (fd, v.tm_sec, 2);
        }

        /** The same stamp into a buffer (file names): "2026-12-08 20-45-53". */
        inline void stampInto (char* out, time_t t)
        {
            t += (time_t) tzOffsetSeconds;
            struct tm v {};
            gmtime_r (&t, &v);
            auto two = [] (char* p, int x) { p[0] = (char) ('0' + (x / 10) % 10); p[1] = (char) ('0' + x % 10); };
            const int y = v.tm_year + 1900;
            out[0] = (char) ('0' + (y / 1000) % 10); out[1] = (char) ('0' + (y / 100) % 10); two (out + 2, y % 100);
            out[4] = '-'; two (out + 5, v.tm_mon + 1); out[7] = '-'; two (out + 8, v.tm_mday);
            out[10] = ' '; two (out + 11, v.tm_hour); out[13] = '-'; two (out + 14, v.tm_min); out[16] = '-'; two (out + 17, v.tm_sec);
            out[19] = 0;
        }

        inline const char* signalName (int sig)
        {
            switch (sig)
            {
                case SIGSEGV: return "SIGSEGV, a bad memory access";
                case SIGBUS:  return "SIGBUS, a bad memory access";
                case SIGILL:  return "SIGILL, an illegal instruction";
                case SIGFPE:  return "SIGFPE, an arithmetic fault";
                case SIGABRT: return "SIGABRT, an abort";
                case SIGTRAP: return "SIGTRAP, a trap (a failed check or breakpoint)";
                default:      return "a fatal signal";
            }
        }

        //==============================================================================
        // Registers and the frame-pointer chain. Both the Mac (arm64) and Linux on ARM keep a
        // frame record [previous frame pointer, return address] at every frame pointer, which
        // is enough to walk the stack without unwind tables or the system's unwinder.
        struct Regs { uintptr_t pc = 0, lr = 0, fp = 0, sp = 0; bool valid = false; };

        inline Regs regsFrom (void* context)
        {
            Regs r;
            if (context == nullptr) return r;
            auto* uc = (ucontext_t*) context;
           #if JUCE_MAC && (defined (__arm64__) || defined (__aarch64__))
            r.pc = (uintptr_t) __darwin_arm_thread_state64_get_pc (uc->uc_mcontext->__ss);
            r.lr = (uintptr_t) __darwin_arm_thread_state64_get_lr (uc->uc_mcontext->__ss);
            r.fp = (uintptr_t) __darwin_arm_thread_state64_get_fp (uc->uc_mcontext->__ss);
            r.sp = (uintptr_t) __darwin_arm_thread_state64_get_sp (uc->uc_mcontext->__ss);
            r.valid = true;
           #elif JUCE_MAC && defined (__x86_64__)
            r.pc = (uintptr_t) uc->uc_mcontext->__ss.__rip;
            r.fp = (uintptr_t) uc->uc_mcontext->__ss.__rbp;
            r.sp = (uintptr_t) uc->uc_mcontext->__ss.__rsp;
            r.valid = true;
           #elif JUCE_LINUX && defined (__x86_64__)
            r.pc = (uintptr_t) uc->uc_mcontext.gregs[REG_RIP];
            r.fp = (uintptr_t) uc->uc_mcontext.gregs[REG_RBP];
            r.sp = (uintptr_t) uc->uc_mcontext.gregs[REG_RSP];
            r.valid = true;
           #elif JUCE_LINUX && defined (__aarch64__)
            r.pc = (uintptr_t) uc->uc_mcontext.pc;
            r.fp = (uintptr_t) uc->uc_mcontext.regs[29];
            r.lr = (uintptr_t) uc->uc_mcontext.regs[30];
            r.sp = (uintptr_t) uc->uc_mcontext.sp;
            r.valid = true;
           #else
            juce::ignoreUnused (uc);
           #endif
            return r;
        }

        /** Reads n words at addr without faulting (false if the memory isn't readable). */
        inline bool readWords (uintptr_t addr, uintptr_t* out, int n)
        {
            if (addr == 0 || (addr & (sizeof (uintptr_t) - 1)) != 0) return false;
            const size_t bytes = (size_t) n * sizeof (uintptr_t);
           #if JUCE_MAC
            mach_vm_size_t got = 0;
            return mach_vm_read_overwrite (mach_task_self(), (mach_vm_address_t) addr, (mach_vm_size_t) bytes,
                                           (mach_vm_address_t) out, &got) == KERN_SUCCESS && got == bytes;
           #else
            struct iovec local { out, bytes }, remote { (void*) addr, bytes };
            return process_vm_readv (getpid(), &local, 1, &remote, 1, 0) == (ssize_t) bytes;
           #endif
        }

        /** Return addresses from the frame chain: pc first, then (on ARM) the link register (the
            caller of a function that hadn't saved it yet), then each saved return address.
            read is how memory is read: readWords in the app, a plain array in the self-test. */
        template <typename Read>
        inline int walkFrames (const Regs& r, uintptr_t* out, int max, Read&& read, bool* linkRegisterUsed = nullptr)
        {
            int n = 0;
            if (linkRegisterUsed != nullptr) *linkRegisterUsed = false;
            if (r.pc != 0 && n < max) out[n++] = r.pc;
            uintptr_t fp = r.fp;
            uintptr_t record[2] {};
            const bool haveFirst = read (fp, record, 2);
            if (r.lr != 0 && n < max && (! haveFirst || record[1] != r.lr))
            {
                out[n++] = r.lr;
                if (linkRegisterUsed != nullptr) *linkRegisterUsed = true;
            }
            for (int guard = 0; haveFirst && n < max && guard < 4096; ++guard)
            {
                if (guard > 0 && ! read (fp, record, 2)) break;
                const uintptr_t next = record[0], ret = record[1];
                if (ret == 0) break;
                out[n++] = ret;
                if (next <= fp || next - fp > 64 * 1024 * 1024) break;      // a caller's frame is higher, and not far
                fp = next;
            }
            return n;
        }

        inline bool isSystemImage (const char* f)
        {
            return f == nullptr || std::strncmp (f, "/usr/lib", 8) == 0 || std::strncmp (f, "/System/", 8) == 0
                || std::strncmp (f, "/lib", 4) == 0 || std::strstr (f, "libsystem") != nullptr || std::strstr (f, "libc.so") != nullptr
                || std::strstr (f, "linux-vdso") != nullptr || std::strstr (f, "libstdc++") != nullptr || std::strstr (f, "libc++") != nullptr;
        }

        inline const char* baseName (const char* f)
        {
            const char* b = f;
            for (const char* p = f; p != nullptr && *p != 0; ++p) if (*p == '/') b = p + 1;
            return b;
        }

        inline bool isThisApp (const char* f)
        {
            return f != nullptr && (std::strcmp (f, executablePath) == 0 || std::strcmp (baseName (f), executableName) == 0);
        }

        /** One line per frame: address, image + offset, symbol + offset when the image names it. */
        inline void putFrames (int fd, const uintptr_t* frames, int count, bool linkRegisterAt1)
        {
            for (int i = 0; i < count; ++i)
            {
                put (fd, "#"); putInt (fd, i); put (fd, i < 10 ? "   " : (i < 100 ? "  " : " "));
                putHex (fd, frames[i]);
                Dl_info info {};
                const uintptr_t lookup = (i > 0 && frames[i] > 0) ? frames[i] - 1 : frames[i];     // a return address points past its call
                if (::dladdr ((const void*) lookup, &info) != 0 && info.dli_fname != nullptr)
                {
                    put (fd, "  "); put (fd, baseName (info.dli_fname)); put (fd, " + ");
                    putHex (fd, frames[i] - (uintptr_t) info.dli_fbase, 8);
                    if (info.dli_sname != nullptr && info.dli_saddr != nullptr && lookup >= (uintptr_t) info.dli_saddr
                         && lookup - (uintptr_t) info.dli_saddr < 256 * 1024)
                    {
                        put (fd, "  "); put (fd, info.dli_sname); put (fd, " + "); putInt (fd, (long long) (frames[i] - (uintptr_t) info.dli_saddr));
                    }
                }
                if (i == 1 && linkRegisterAt1) put (fd, "  (link register)");
                put (fd, "\n");
            }
        }

        /** The first frame outside the system: if it isn't Tonkori's, that binary was running. */
        inline void putCulprit (int fd, const uintptr_t* frames, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                Dl_info info {};
                const uintptr_t lookup = (i > 0 && frames[i] > 0) ? frames[i] - 1 : frames[i];
                if (::dladdr ((const void*) lookup, &info) == 0 || info.dli_fname == nullptr) continue;
                if (isSystemImage (info.dli_fname)) continue;
                if (isThisApp (info.dli_fname)) return;
                put (fd, "Crashed in: "); put (fd, info.dli_fname); put (fd, "\n\n");
                return;
            }
        }

        inline void putThread (int fd)
        {
            char name[96] {};
            pthread_getname_np (pthread_self(), name, sizeof (name));
           #if JUCE_MAC
            const bool isMain = pthread_main_np() != 0;
           #else
            const bool isMain = (pid_t) ::syscall (SYS_gettid) == ::getpid();
           #endif
            put (fd, "Thread: ");
            if (isMain) put (fd, "main (the interface)");
            else if (std::strstr (name, "audio") != nullptr || std::strstr (name, "Audio") != nullptr) { put (fd, "audio ("); put (fd, name); put (fd, ")"); }
            else put (fd, name[0] != 0 ? name : "unnamed");
            put (fd, "\n");
        }

        inline void putCrumbs (int fd)
        {
            put (fd, "\nLast actions (oldest first):\n");
            const int n = nextCrumb.load();
            for (int k = std::max (0, n - numCrumbs); k < n; ++k)
            {
                auto* c = crumbs[k % numCrumbs];
                c[crumbLength - 1] = 0;
                put (fd, c);
                put (fd, "\n");
            }
            put (fd, "\n");
        }

        inline void putHeader (int fd, const char* title)
        {
            put (fd, title);
            put (fd, "\n");
            put (fd, versionText);
            put (fd, "\nLaunched: "); put (fd, launchText);
            put (fd, "\nTime: "); putInt (fd, (long long) std::time (nullptr));
            put (fd, " ("); putTime (fd, std::time (nullptr)); put (fd, ")\n");
            if (sessionPath[0] != 0) { put (fd, "Session: "); put (fd, sessionPath); put (fd, "\n"); }
        }

        inline void putLoadAddress (int fd)
        {
            put (fd, "\n");
            put (fd, executableName);
            put (fd, " loaded at ");
            putHex (fd, (uintptr_t) executableBase);
           #if JUCE_MAC
            put (fd, ". To name each address with this release's dSYM:\n  atos -o \"Tonkori DAW.app.dSYM/Contents/Resources/DWARF/Tonkori DAW\" -arch arm64 -l ");
            putHex (fd, (uintptr_t) executableBase);
            put (fd, " <address> ...\n");
           #else
            put (fd, "\n");
           #endif
        }
    }
   #endif

    //==============================================================================
    /** Writes the crash report. Runs inside the fatal signal handler: system calls and fixed
        buffers only (a crash inside the memory allocator would otherwise hang the app instead of
        reporting). context is the signal's saved registers; without it (a test), this thread's
        own stack is used. */
    inline void writeCrashReport (int sig, void* siginfo, void* context)
    {
       #if TONKORI_SIGNAL_SAFE_REPORT
        using namespace detail;
        const int fd = ::open (reportPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) return;
        putHeader (fd, "Tonkori DAW crash report");
        put (fd, "Signal: "); putInt (fd, sig); put (fd, " ("); put (fd, signalName (sig)); put (fd, ")");
        if (auto* info = (siginfo_t*) siginfo; info != nullptr && (sig == SIGSEGV || sig == SIGBUS))
        {
            put (fd, " at address "); putHex (fd, (uintptr_t) info->si_addr);
        }
        put (fd, "\n");
        putThread (fd);
        putCrumbs (fd);

        uintptr_t frames[256];
        int count = 0;
        bool linkRegister = false;
        const auto regs = regsFrom (context);
       #if JUCE_MAC
        if (regs.valid)
            count = walkFrames (regs, frames, 256, [] (uintptr_t a, uintptr_t* o, int n) { return readWords (a, o, n); }, &linkRegister);
       #endif
        if (count < 2)
        {
            // Linux (its backtrace() unwinds through the signal frame), or no saved registers
            void* raw[256];
            count = ::backtrace (raw, 256);
            int first = 0;                       // from the faulting instruction on: this handler's own frames are left out
            for (int i = 0; regs.valid && i < count; ++i)
                if ((uintptr_t) raw[i] == regs.pc) { first = i; break; }
            for (int i = first; i < count; ++i) frames[i - first] = (uintptr_t) raw[i];
            count -= first;
            linkRegister = false;
        }

        // the raw addresses first: if naming them below ever blocks, these are already on disk
        put (fd, "Return addresses:");
        for (int i = 0; i < count; ++i) { put (fd, i % 6 == 0 ? "\n  " : " "); putHex (fd, frames[i]); }
        put (fd, "\n\n");

        ::alarm (5);                       // dladdr takes the loader's lock: never let it hang the report
        putCulprit (fd, frames, count);
        put (fd, "Stack (most recent call first):\n");
        putFrames (fd, frames, count, linkRegister);
        if (regs.valid)
        {
            put (fd, "\nRegisters: pc "); putHex (fd, regs.pc); put (fd, "  lr "); putHex (fd, regs.lr);
            put (fd, "  fp "); putHex (fd, regs.fp); put (fd, "  sp "); putHex (fd, regs.sp); put (fd, "\n");
        }
        putLoadAddress (fd);
        ::alarm (0);
        ::close (fd);
       #else
        juce::ignoreUnused (siginfo, context);
        juce::String r;
        r << "Tonkori DAW crash report\n" << detail::versionText << "\n"
          << juce::Time::getCurrentTime().toString (true, true, true, true) << "\n"
          << "Signal: " << juce::String (sig) << "\n\n"
          << "Last actions (oldest first):\n" << recentActions().joinIntoString ("\n") << "\n\n"
          << "Stack (most recent call first):\n" << juce::SystemStats::getStackBacktrace() << "\n";
        juce::File (juce::String::fromUTF8 (detail::reportPath)).replaceWithText (r);
       #endif
    }

   #if TONKORI_SIGNAL_SAFE_REPORT
    namespace detail
    {
        inline std::array<int, 6> fatalSignals() { return { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP }; }

        inline void onFatalSignal (int sig, siginfo_t* info, void* context)
        {
            if (reporting.fetch_add (1) == 0)
                writeCrashReport (sig, info, context);
            else
                ::sleep (5);               // another thread is writing the report: let it finish

            // End by the signal's default action, so the system writes its own report too (with
            // every thread's stack). A fault re-executes and meets the default action; a signal
            // that was sent (kill, raise) is sent again.
            struct sigaction dfl {};
            dfl.sa_handler = SIG_DFL;
            sigemptyset (&dfl.sa_mask);
            ::sigaction (sig, &dfl, nullptr);
           #if JUCE_MAC
            const bool sent = info == nullptr || info->si_code == SI_USER || info->si_code == SI_QUEUE;
           #else
            const bool sent = info == nullptr || info->si_code <= 0;
           #endif
            if (sent || sig == SIGABRT) ::raise (sig);
        }

        /** The interface thread gets a signal stack too: a stack overflow there (unbounded
            recursion) can then still be reported. */
        inline void addSignalStackForThisThread()
        {
            stack_t existing {};
            if (::sigaltstack (nullptr, &existing) == 0 && (existing.ss_flags & SS_DISABLE) == 0) return;
            static char* memory = new char[256 * 1024];
            stack_t ss {};
            ss.ss_sp = memory;
            ss.ss_size = 256 * 1024;
            ss.ss_flags = 0;
            ::sigaltstack (&ss, nullptr);
        }
    }
   #endif

    inline void setSessionForReports (const juce::File& session)
    {
        session.getFullPathName().copyToUTF8 (detail::sessionPath, sizeof (detail::sessionPath));
    }

    /** At launch: crash reports go to the logs folder; plug-in faults are contained. */
    inline void installCrashHandling (const juce::String& version)
    {
        juce::String ("Tonkori DAW " + tonkori::build::describe (version) + ", " + juce::SystemStats::getOperatingSystemName())
            .copyToUTF8 (detail::versionText, sizeof (detail::versionText));
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        exe.getFullPathName().copyToUTF8 (detail::executablePath, sizeof (detail::executablePath));
        exe.getFileName().copyToUTF8 (detail::executableName, sizeof (detail::executableName));
        const auto now = juce::Time::getCurrentTime();
        detail::tzOffsetSeconds = (long) (now.getUTCOffsetSeconds());
        now.formatted ("%Y-%m-%d %H:%M:%S").copyToUTF8 (detail::launchText, sizeof (detail::launchText));
        detail::logsPath[0] = 0;
        logsFolder().getFullPathName().copyToUTF8 (detail::logsPath, sizeof (detail::logsPath));
        logsFolder().getChildFile ("crash " + now.formatted ("%Y-%m-%d %H-%M-%S") + ".txt")
            .getFullPathName().copyToUTF8 (detail::reportPath, sizeof (detail::reportPath));
       #if TONKORI_SIGNAL_SAFE_REPORT
        {
            Dl_info info {};
            if (::dladdr ((const void*) &installCrashHandling, &info) != 0) detail::executableBase = info.dli_fbase;
        }
       #endif

        // keep the last 30 reports of each kind
        for (auto* pattern : { "crash *.txt", "freeze *.txt", "stall *.txt" })
        {
            auto files = logsFolder().findChildFiles (juce::File::findFiles, false, pattern);
            std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
            for (int i = 30; i < files.size(); ++i) files[i].deleteFile();
        }

        if (juce::SystemStats::getEnvironmentVariable ("TONKORI_NO_CRASH_HANDLER", {}).isEmpty())
        {
           #if TONKORI_SIGNAL_SAFE_REPORT
            { void* warm[4]; (void) ::backtrace (warm, 4); }    // loads the unwinder now, not inside a crash
            { Dl_info warm {}; (void) ::dladdr ((const void*) &installCrashHandling, &warm); }
            detail::addSignalStackForThisThread();
            for (int sig : detail::fatalSignals())
            {
                struct sigaction sa {};
                sa.sa_sigaction = detail::onFatalSignal;
                sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
                sigemptyset (&sa.sa_mask);
                ::sigaction (sig, &sa, nullptr);
            }
           #else
            juce::SystemStats::setApplicationCrashHandler ([] (void* s) { writeCrashReport ((int) (juce::pointer_sized_int) s, nullptr, nullptr); });
           #endif
            te::PluginCrashGuard::installHandlers();          // after the reporter: faults outside plug-ins still reach it
        }
    }

    //==============================================================================
    /** Watches the interface thread. If it doesn't respond for a while (10 s, or
        TONKORI_FREEZE_SECONDS), writes a freeze report with that thread's stack, taken from
        outside it; if it responds again, the report is kept as a stall report. */
    class Watchdog : private juce::Thread, private juce::Timer
    {
    public:
        Watchdog() : juce::Thread ("Tonkori watchdog")
        {
            const auto custom = juce::SystemStats::getEnvironmentVariable ("TONKORI_FREEZE_SECONDS", {}).getDoubleValue();
            thresholdMs = custom > 0.0 ? custom * 1000.0 : 10000.0;
           #if JUCE_MAC
            mainThread = ::mach_thread_self();
           #elif JUCE_LINUX
            sampler().mainThread = ::pthread_self();
            struct sigaction sa {};
            sa.sa_handler = [] (int) { auto& s = sampler(); s.count.store (::backtrace (s.frames, 128)); };
            sa.sa_flags = SA_RESTART;
            sigemptyset (&sa.sa_mask);
            ::sigaction (SIGUSR2, &sa, nullptr);
           #endif
            startTimerHz (4);
            startThread (juce::Thread::Priority::low);
        }

        ~Watchdog() override
        {
            stopTimer();
            stopThread (2000);
        }

        /** Whether a freeze report has been written in this run (for the self-test). */
        juce::File lastReport() const { const juce::ScopedLock sl (lock); return report; }

    private:
        std::atomic<juce::uint32> beat { 0 };
        double thresholdMs = 10000.0;
        juce::CriticalSection lock;
        juce::File report;
       #if JUCE_MAC
        mach_port_t mainThread = MACH_PORT_NULL;
       #endif

       #if JUCE_LINUX
        struct Sampler { pthread_t mainThread {}; void* frames[128] {}; std::atomic<int> count { -1 }; };
        static Sampler& sampler() { static Sampler s; return s; }
       #endif

        void timerCallback() override { beat.fetch_add (1); }

        void run() override
        {
            auto last = beat.load();
            double lastChange = juce::Time::getMillisecondCounterHiRes();
            bool frozen = false;
            while (! threadShouldExit())
            {
                wait (250);
                const auto now = juce::Time::getMillisecondCounterHiRes();
                const auto b = beat.load();
                if (b != last)
                {
                    if (frozen) recovered ((now - lastChange) / 1000.0);
                    frozen = false;
                    last = b;
                    lastChange = now;
                    continue;
                }
                if (! frozen && now - lastChange > thresholdMs)
                {
                    frozen = true;
                    writeFreezeReport ((now - lastChange) / 1000.0);
                }
            }
        }

        void writeFreezeReport (double seconds)
        {
           #if TONKORI_SIGNAL_SAFE_REPORT
            using namespace detail;
            uintptr_t frames[256];
            int count = 0;
           #if JUCE_MAC
            if (mainThread != MACH_PORT_NULL && ::thread_suspend (mainThread) == KERN_SUCCESS)
            {
                Regs r;
               #if defined (__arm64__) || defined (__aarch64__)
                arm_thread_state64_t st {};
                mach_msg_type_number_t n = ARM_THREAD_STATE64_COUNT;
                if (::thread_get_state (mainThread, ARM_THREAD_STATE64, (thread_state_t) &st, &n) == KERN_SUCCESS)
                {
                    r.pc = (uintptr_t) __darwin_arm_thread_state64_get_pc (st);
                    r.lr = (uintptr_t) __darwin_arm_thread_state64_get_lr (st);
                    r.fp = (uintptr_t) __darwin_arm_thread_state64_get_fp (st);
                    r.sp = (uintptr_t) __darwin_arm_thread_state64_get_sp (st);
                    r.valid = true;
                }
               #elif defined (__x86_64__)
                x86_thread_state64_t st {};
                mach_msg_type_number_t n = x86_THREAD_STATE64_COUNT;
                if (::thread_get_state (mainThread, x86_THREAD_STATE64, (thread_state_t) &st, &n) == KERN_SUCCESS)
                {
                    r.pc = (uintptr_t) st.__rip; r.fp = (uintptr_t) st.__rbp; r.sp = (uintptr_t) st.__rsp; r.valid = true;
                }
               #endif
                if (r.valid) count = walkFrames (r, frames, 256, [] (uintptr_t a, uintptr_t* o, int k) { return readWords (a, o, k); });
                ::thread_resume (mainThread);
            }
           #else
            auto& s = sampler();
            s.count.store (-1);
            if (::pthread_kill (s.mainThread, SIGUSR2) == 0)
                for (int i = 0; i < 40 && s.count.load() < 0; ++i) ::usleep (25000);
            count = std::max (0, s.count.load());
            for (int i = 0; i < count; ++i) frames[i] = (uintptr_t) s.frames[i];
           #endif

            char stamp[24];
            stampInto (stamp, std::time (nullptr));
            char path[2300];
            size_t p = 0;
            auto add = [&path, &p] (const char* t) { while (t != nullptr && *t != 0 && p < sizeof (path) - 1) path[p++] = *t++; };
            add (logsPath); add ("/freeze "); add (stamp); add (".txt");
            path[p] = 0;

            const int fd = ::open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0) return;
            putHeader (fd, "Tonkori DAW freeze report");
            put (fd, "The interface had not responded for "); putInt (fd, (long long) seconds); put (fd, " s.\n");
            putCrumbs (fd);
            put (fd, "Return addresses:");
            for (int i = 0; i < count; ++i) { put (fd, i % 6 == 0 ? "\n  " : " "); putHex (fd, frames[i]); }
            put (fd, "\n\nInterface thread, what it was doing (most recent call first):\n");
            putFrames (fd, frames, count, false);
            putLoadAddress (fd);
            ::close (fd);

            const juce::ScopedLock sl (lock);
            report = juce::File (juce::String::fromUTF8 (path));
           #else
            juce::ignoreUnused (seconds);
           #endif
        }

        void recovered (double seconds)
        {
            juce::File f;
            { const juce::ScopedLock sl (lock); f = report; }
            note ("Interface blocked for " + juce::String (seconds, 1) + " s, then responded again");
            if (! f.existsAsFile()) return;
            f.appendText ("\nRecovered after " + juce::String (seconds, 1) + " s: the interface was blocked, then responded again.\n");
            const auto stall = f.getSiblingFile (f.getFileName().replace ("freeze ", "stall "));
            if (f.moveFileTo (stall)) { const juce::ScopedLock sl (lock); report = stall; }
        }
    };

    //==============================================================================
    /** Every click in every window of the app, as a breadcrumb: what was clicked and where. */
    class ClickRecorder : private juce::MouseListener
    {
    public:
        ClickRecorder()  { juce::Desktop::getInstance().addGlobalMouseListener (this); }
        ~ClickRecorder() override { juce::Desktop::getInstance().removeGlobalMouseListener (this); }

        static juce::String className (const juce::Component& c)
        {
            int status = 0;
            char* d = abi::__cxa_demangle (typeid (c).name(), nullptr, nullptr, &status);
            juce::String n = d != nullptr ? juce::String (d) : juce::String (typeid (c).name());
            std::free (d);
            n = n.upToFirstOccurrenceOf ("<", false, false);
            return n.fromLastOccurrenceOf ("::", false, false);
        }

        static juce::String labelOf (const juce::Component& c)
        {
            if (auto* b = dynamic_cast<const juce::Button*> (&c))
            {
                auto t = b->getButtonText();
                if (t.isEmpty()) t = b->getName();
                if (t.isEmpty()) t = b->getComponentID();
                if (t.isEmpty()) t = const_cast<juce::Button*> (b)->getTooltip().upToFirstOccurrenceOf (".", false, false);
                if (t.isNotEmpty()) return "button '" + t.substring (0, 40) + "'";
            }
            if (auto* l = dynamic_cast<const juce::Label*> (&c); l != nullptr && l->getText().isNotEmpty())
                return "'" + l->getText().substring (0, 40) + "'";
            if (auto* cb = dynamic_cast<const juce::ComboBox*> (&c)) return "menu '" + cb->getText().substring (0, 40) + "'";
            if (c.getComponentID().isNotEmpty()) return c.getComponentID();
            if (c.getName().isNotEmpty()) return "'" + c.getName().substring (0, 40) + "'";
            return className (c);
        }

        static juce::String describe (juce::Component* c)
        {
            if (c == nullptr) return "nothing";
            juce::String s = labelOf (*c);
            int levels = 0;
            for (auto* p = c->getParentComponent(); p != nullptr && levels < 2; p = p->getParentComponent())
            {
                const auto l = labelOf (*p);
                if (l == "Component" || l == "Viewport" || l.startsWith ("ResizableWindow") || l == "DocumentWindow") continue;
                s << " in " << l;
                ++levels;
            }
            if (auto* top = c->getTopLevelComponent(); top != nullptr && top != c && top->getName().isNotEmpty())
                s << " [" << top->getName().substring (0, 40) << "]";
            return s;
        }

    private:
        void mouseDown (const juce::MouseEvent& e) override
        {
            juce::String what = e.mods.isPopupMenu() ? "Right-click: " : (e.getNumberOfClicks() > 1 ? "Double-click: " : "Click: ");
            note (what + describe (e.eventComponent));
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown() && e.getDistanceFromDragStart() > 4)
                note ("Drag " + juce::String (e.getDistanceFromDragStartX()) + ", " + juce::String (e.getDistanceFromDragStartY())
                      + " px: " + describe (e.eventComponent));
        }
    };

    //==============================================================================
    // Last run
    struct LastRun
    {
        bool endedAbnormally = false, froze = false;
        juce::File session, report;
        juce::Time when;
        juce::String crashedIn;      // a binary outside the app and the system (a plug-in), if the report names one
    };

    /** C++ names in a report, readable (added at the next launch: the handler can't allocate). */
    inline juce::String demangled (const juce::String& text)
    {
        juce::String out;
        for (auto& line : juce::StringArray::fromLines (text))
        {
            juce::String l = line;
            for (auto& token : juce::StringArray::fromTokens (line, " ", {}))
            {
                const auto t = token.trimCharactersAtStart ("_").startsWith ("Z") ? token : juce::String();
                if (t.isEmpty()) continue;
                int status = 0;
                const auto raw = token.startsWith ("__Z") ? token.substring (1) : token;
                if (char* d = abi::__cxa_demangle (raw.toRawUTF8(), nullptr, nullptr, &status))
                {
                    l = l.replace (token, juce::String (d).substring (0, 160));
                    std::free (d);
                }
            }
            out << l << "\n";
        }
        return out;
    }

    /** Reads (and keeps) the marker a run that didn't quit cleanly left behind. */
    inline LastRun previousRun()
    {
        LastRun r;
        auto m = runningMarker();
        if (! m.existsAsFile()) return r;
        r.endedAbnormally = true;
        r.session = juce::File (m.loadFileAsString().trim());
        r.when = m.getLastModificationTime();
        for (auto* pattern : { "crash *.txt", "freeze *.txt" })
            for (auto& f : logsFolder().findChildFiles (juce::File::findFiles, false, pattern))
                if (f.getLastModificationTime() >= r.when - juce::RelativeTime::minutes (1)
                    && (r.report == juce::File() || f.getLastModificationTime() > r.report.getLastModificationTime()))
                    r.report = f;
        if (r.report.existsAsFile())
        {
            r.froze = r.report.getFileName().startsWith ("freeze ");
            auto text = r.report.loadFileAsString();
            for (auto& line : juce::StringArray::fromLines (text))
                if (line.startsWith ("Crashed in: ")) r.crashedIn = line.fromFirstOccurrenceOf ("Crashed in: ", false, false).trim();
            if (! text.contains ("Readable names"))
            {
                const auto stack = text.fromFirstOccurrenceOf ("most recent call first):", false, false).upToFirstOccurrenceOf ("\n\n", false, false);
                const auto names = demangled (stack);
                if (names.trim() != stack.trim())
                    r.report.appendText ("\nReadable names (added at the next launch):\n" + names);
            }
        }
        return r;
    }

    /** The bundle (.vst3, .component, .vst, .clap) a binary path belongs to, or the file itself. */
    inline juce::File bundleOf (const juce::String& binaryPath)
    {
        for (auto f = juce::File (binaryPath); f != juce::File() && f.getParentDirectory() != f; f = f.getParentDirectory())
            for (auto* ext : { ".vst3", ".component", ".vst", ".clap", ".bundle" })
                if (f.getFileName().endsWithIgnoreCase (ext)) return f;
        return juce::File (binaryPath);
    }

    /** The known plug-ins that live in this binary's bundle: by path (VST3, VST), else by the
        bundle's name (Audio Units are known by an identifier, not a path). */
    inline juce::Array<juce::PluginDescription> pluginsIn (const juce::KnownPluginList& known, const juce::String& binaryPath)
    {
        juce::Array<juce::PluginDescription> r;
        if (binaryPath.isEmpty()) return r;
        const auto bundle = bundleOf (binaryPath);
        const auto bundleName = bundle.getFileNameWithoutExtension();
        for (auto& d : known.getTypes())
        {
            const juce::File asFile (d.fileOrIdentifier);
            const bool byPath = juce::File::isAbsolutePath (d.fileOrIdentifier) && (asFile == bundle || juce::File (binaryPath).isAChildOf (asFile));
            const bool byName = ! juce::File::isAbsolutePath (d.fileOrIdentifier)
                                && (d.name.equalsIgnoreCase (bundleName) || (d.manufacturerName + " " + d.name).equalsIgnoreCase (bundleName)
                                    || bundleName.equalsIgnoreCase (d.name.removeCharacters (" ")));
            if (byPath || byName) r.add (d);
        }
        return r;
    }

    inline void markRunning (const juce::File& session)
    {
        setSessionForReports (session);
        runningMarker().replaceWithText (session.getFullPathName());
    }
    inline void markCleanExit() { runningMarker().deleteFile(); }

    //==============================================================================
    // Autosave
    inline juce::File autosaveFor (const juce::File& session)
    {
        return session.getParentDirectory().getChildFile ("Session File Backups")
                      .getChildFile (session.getFileNameWithoutExtension() + " (autosave).tki");
    }

    /** The rolling autosaves, one file per autosave: Session File Backups/Autosaves/<name> <time>.tki. */
    inline juce::File autosavesFolder (const juce::File& session)
    {
        return session.getParentDirectory().getChildFile ("Session File Backups").getChildFile ("Autosaves");
    }

    inline juce::Array<juce::File> rollingAutosaves (const juce::File& session)
    {
        auto list = autosavesFolder (session).findChildFiles (juce::File::findFiles, false, session.getFileNameWithoutExtension() + " *.tki");
        std::sort (list.begin(), list.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
        return list;
    }

    /** Writes text to a file safely: to a temporary file beside it, then renamed over it (a crash
        while writing never leaves a half-written autosave). */
    inline bool writeAtomically (const juce::File& f, const juce::String& text)
    {
        f.getParentDirectory().createDirectory();
        const auto tmp = f.getSiblingFile ("." + f.getFileName() + ".writing");
        if (! tmp.replaceWithText (text, false, false, "\n")) return false;
        return tmp.moveFileTo (f);
    }

    /** True when the autosave holds work newer than the saved session. */
    inline bool autosaveIsNewer (const juce::File& session)
    {
        auto a = autosaveFor (session);
        return a.existsAsFile() && (! session.existsAsFile() || a.getLastModificationTime() > session.getLastModificationTime());
    }

    //==============================================================================
    // Plug-ins that crashed
    struct Quarantine
    {
        explicit Quarantine (juce::PropertiesFile& p) : props (p) {}

        bool contains (const juce::String& id) const { return find (id).isNotEmpty(); }

        juce::String find (const juce::String& id) const
        {
            for (auto& e : entries()) if (e.upToFirstOccurrenceOf ("|", false, false) == id) return e.fromFirstOccurrenceOf ("|", false, false);
            return {};
        }

        void add (const juce::String& id, const juce::String& name, const juce::String& what)
        {
            auto list = entries();
            for (int i = list.size(); --i >= 0;) if (list[i].upToFirstOccurrenceOf ("|", false, false) == id) list.remove (i);
            list.add (id + "|" + name + " " + what + " on " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M"));
            props.setValue ("tkCrashedPlugins", list.joinIntoString ("\n"));
            props.saveIfNeeded();
        }

        void remove (const juce::String& id)
        {
            auto list = entries();
            for (int i = list.size(); --i >= 0;) if (list[i].upToFirstOccurrenceOf ("|", false, false) == id) list.remove (i);
            props.setValue ("tkCrashedPlugins", list.joinIntoString ("\n"));
            props.saveIfNeeded();
        }

        juce::StringArray entries() const
        {
            auto a = juce::StringArray::fromLines (props.getValue ("tkCrashedPlugins"));
            a.removeEmptyStrings();
            return a;
        }

        juce::PropertiesFile& props;
    };
}

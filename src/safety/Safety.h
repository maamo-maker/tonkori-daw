#pragma once

#include <JuceHeader.h>

#if JUCE_MAC || JUCE_LINUX
 #include <execinfo.h>
 #include <fcntl.h>
 #include <unistd.h>
 #include <ctime>
 #include <dlfcn.h>
 #define TONKORI_SIGNAL_SAFE_REPORT 1
#else
 #define TONKORI_SIGNAL_SAFE_REPORT 0
#endif

namespace te = tracktion;

/*  Tonkori's safety net, for what testing can't rule out:

    - Breadcrumbs: the last actions (commands, plug-ins loaded or opened, sessions), kept in fixed
      memory so a crash report can say what was happening.
    - Crash reports: on a fatal signal the report (time, version, signal, breadcrumbs, stack) is
      written to ~/Library/Logs/Tonkori DAW (on the Mac).
    - A running marker: present while the app runs, removed on a clean quit. Found at launch, it
      means the last run ended abnormally: the app offers the session's autosave.
    - Autosave: the session is written every minute (when changed) to its Session File Backups
      folder as "<name> (autosave).tki", never over the session itself.
    - Plug-in quarantine: plug-ins that crashed are remembered; loading one again asks first. */

namespace tonkori::safety
{
    //==============================================================================
    // Breadcrumbs (message thread writes; the crash handler reads)
    namespace detail
    {
        constexpr int numCrumbs = 40, crumbLength = 200;
        inline char crumbs[numCrumbs][crumbLength] {};
        inline std::atomic<int> nextCrumb { 0 };
        inline char reportPath[2048] {};
        inline char versionText[128] {};
        inline char executablePath[2048] {};
    }

    inline void note (const juce::String& what)
    {
        const auto line = juce::Time::getCurrentTime().formatted ("%H:%M:%S  ") + what;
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
       #if JUCE_MAC
        auto d = juce::File ("~/Library/Logs/Tonkori DAW");
       #else
        auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Tonkori DAW").getChildFile ("Logs");
       #endif
        d.createDirectory();
        return d;
    }

    inline juce::File runningMarker() { return logsFolder().getChildFile ("running.txt"); }

   #if TONKORI_SIGNAL_SAFE_REPORT
    namespace detail
    {
        inline void put (int fd, const char* s) { if (s != nullptr) (void) ::write (fd, s, std::strlen (s)); }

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
    }
   #endif

    /** Writes the crash report. Runs inside the fatal signal handler: on the Mac (and Linux) it
        uses only system calls that are safe there (a crash inside the memory allocator would
        otherwise hang the app instead of reporting). */
    inline void writeCrashReport (void* signal)
    {
       #if TONKORI_SIGNAL_SAFE_REPORT
        const int fd = ::open (detail::reportPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) return;
        detail::put (fd, "Tonkori DAW crash report\n");
        detail::put (fd, detail::versionText);
        detail::put (fd, "\nTime: ");
        detail::putInt (fd, (long long) std::time (nullptr));
        detail::put (fd, " (seconds since 1970; the file's date is the time of the crash)\nSignal: ");
        detail::putInt (fd, (long long) (juce::pointer_sized_int) signal);
        detail::put (fd, "\n\nLast actions (oldest first):\n");
        const int n = detail::nextCrumb.load();
        for (int k = juce::jmax (0, n - detail::numCrumbs); k < n; ++k)
        {
            auto* c = detail::crumbs[k % detail::numCrumbs];
            c[detail::crumbLength - 1] = 0;
            detail::put (fd, c);
            detail::put (fd, "\n");
        }
        void* frames[128];
        const int depth = ::backtrace (frames, 128);

        // The first frame in code that is neither the app nor the system: a plug-in that took the
        // app down from code the host couldn't wrap (e.g. its window drawing). Named so the next
        // launch can set it aside.
        for (int i = 0; i < depth; ++i)
        {
            Dl_info info {};
            if (::dladdr (frames[i], &info) == 0 || info.dli_fname == nullptr) continue;
            const char* f = info.dli_fname;
            if (std::strcmp (f, detail::executablePath) == 0) continue;
            if (std::strncmp (f, "/usr/lib", 8) == 0 || std::strncmp (f, "/System/", 8) == 0 || std::strncmp (f, "/lib", 4) == 0
                || std::strstr (f, "libsystem") != nullptr || std::strstr (f, "libc.so") != nullptr || std::strstr (f, "linux-vdso") != nullptr)
                continue;
            detail::put (fd, "\nCrashed in: ");
            detail::put (fd, f);
            detail::put (fd, "\n");
            break;
        }

        detail::put (fd, "\nStack:\n");
        ::backtrace_symbols_fd (frames, depth, fd);
        ::close (fd);
       #else
        juce::String r;
        r << "Tonkori DAW crash report\n" << detail::versionText << "\n"
          << juce::Time::getCurrentTime().toString (true, true, true, true) << "\n"
          << "Signal: " << juce::String ((int) (juce::pointer_sized_int) signal) << "\n\n"
          << "Last actions (oldest first):\n" << recentActions().joinIntoString ("\n") << "\n\n"
          << "Stack:\n" << juce::SystemStats::getStackBacktrace() << "\n";
        juce::File (juce::String::fromUTF8 (detail::reportPath)).replaceWithText (r);
       #endif
    }

    /** At launch: crash reports go to the logs folder; plug-in faults are contained. */
    inline void installCrashHandling (const juce::String& version)
    {
        juce::String ("Tonkori DAW " + version + ", " + juce::SystemStats::getOperatingSystemName()).copyToUTF8 (detail::versionText, sizeof (detail::versionText));
        juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName().copyToUTF8 (detail::executablePath, sizeof (detail::executablePath));
        logsFolder().getChildFile ("crash " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".txt")
            .getFullPathName().copyToUTF8 (detail::reportPath, sizeof (detail::reportPath));
        if (juce::SystemStats::getEnvironmentVariable ("TONKORI_NO_CRASH_HANDLER", {}).isEmpty())
        {
           #if TONKORI_SIGNAL_SAFE_REPORT
            { void* warm[4]; (void) ::backtrace (warm, 4); }   // loads the unwinder now, not inside a crash
           #endif
            juce::SystemStats::setApplicationCrashHandler (writeCrashReport);
            te::PluginCrashGuard::installHandlers();         // after the reporter: faults outside plug-ins still reach it
        }
    }

    //==============================================================================
    // Last run
    struct LastRun
    {
        bool endedAbnormally = false;
        juce::File session, report;
        juce::Time when;
        juce::String crashedIn;      // a binary outside the app and the system (a plug-in), if the report names one
    };

    /** Reads (and keeps) the marker a run that didn't quit cleanly left behind. */
    inline LastRun previousRun()
    {
        LastRun r;
        auto m = runningMarker();
        if (! m.existsAsFile()) return r;
        r.endedAbnormally = true;
        r.session = juce::File (m.loadFileAsString().trim());
        r.when = m.getLastModificationTime();
        for (auto& f : logsFolder().findChildFiles (juce::File::findFiles, false, "crash *.txt"))
            if (f.getLastModificationTime() >= r.when - juce::RelativeTime::minutes (1)
                && (r.report == juce::File() || f.getLastModificationTime() > r.report.getLastModificationTime()))
                r.report = f;
        if (r.report.existsAsFile())
            for (auto& line : juce::StringArray::fromLines (r.report.loadFileAsString()))
                if (line.startsWith ("Crashed in: ")) r.crashedIn = line.fromFirstOccurrenceOf ("Crashed in: ", false, false).trim();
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

    inline void markRunning (const juce::File& session) { runningMarker().replaceWithText (session.getFullPathName()); }
    inline void markCleanExit() { runningMarker().deleteFile(); }

    //==============================================================================
    // Autosave
    inline juce::File autosaveFor (const juce::File& session)
    {
        return session.getParentDirectory().getChildFile ("Session File Backups")
                      .getChildFile (session.getFileNameWithoutExtension() + " (autosave).tki");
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

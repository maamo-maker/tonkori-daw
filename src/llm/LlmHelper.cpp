#include "LlmHelper.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace tonkori::llm
{
    juce::String Helper::start (const juce::File& program, const juce::StringArray& arguments)
    {
        stop();
        const juce::ScopedLock sl (lock);
        ended = {}; keptLog = {};
        if (! program.existsAsFile()) return "its program is not in this copy of Tonkori (" + program.getFileName() + ").";

        // a folder of its own, for this user only; its name is short, because a socket file's whole path may hold 103 letters
        auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getFullPathName();
        if (const char* t = ::getenv ("TMPDIR"); t != nullptr && *t != 0) base = juce::String::fromUTF8 (t);
        if (base.getNumBytesAsUTF8() > 70) base = "/tmp";
        auto name = (base.trimCharactersAtEnd ("/") + "/tkllm-XXXXXX").toStdString();
        if (::mkdtemp (name.data()) == nullptr) return "a private folder for it could not be made in " + base + ".";
        folder = juce::File (juce::String::fromUTF8 (name.c_str()));

        juce::StringArray args { program.getFullPathName() };
        args.addArray (arguments);
        args.addArray ({ "--host", socketFile().getFullPathName(), "--parent-pid", juce::String ((int) getpid()) });
        std::vector<std::string> held;
        for (auto& a : args) held.push_back (a.toStdString());
        std::vector<char*> argv;
        for (auto& a : held) argv.push_back (a.data());
        argv.push_back (nullptr);

        // its surroundings: nothing of the user's own is handed on
        std::vector<std::string> env { "PATH=/usr/bin:/bin", "HOME=" + folder.getFullPathName().toStdString(), "TMPDIR=" + folder.getFullPathName().toStdString(), "LC_ALL=C" };
        std::vector<char*> envp;
        for (auto& e : env) envp.push_back (e.data());
        envp.push_back (nullptr);

        posix_spawn_file_actions_t files;
        posix_spawn_file_actions_init (&files);
        const auto out = logFile().getFullPathName().toStdString();
        posix_spawn_file_actions_addopen (&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen (&files, 1, out.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
        posix_spawn_file_actions_adddup2 (&files, 1, 2);
        posix_spawnattr_t attr;
        posix_spawnattr_init (&attr);
        short flags = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP;
       #if JUCE_MAC
        flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;                        // the app's open files (the session's audio, its devices) are not the helper's
       #else
        posix_spawn_file_actions_addclosefrom_np (&files, 3);
       #endif
        sigset_t none, all;
        sigemptyset (&none);
        sigemptyset (&all);
        for (int s : { SIGPIPE, SIGINT, SIGTERM, SIGHUP, SIGCHLD }) sigaddset (&all, s);
        posix_spawnattr_setsigmask (&attr, &none);
        posix_spawnattr_setsigdefault (&attr, &all);
        posix_spawnattr_setpgroup (&attr, 0);
        posix_spawnattr_setflags (&attr, flags);

        pid_t p = 0;
        const int err = ::posix_spawn (&p, held[0].c_str(), &files, &attr, argv.data(), envp.data());
        posix_spawn_file_actions_destroy (&files);
        posix_spawnattr_destroy (&attr);
        if (err != 0) { tidy(); return juce::String ("the system would not start it: ") + juce::String (std::strerror (err)) + "."; }
        ::setpriority (PRIO_PROCESS, (id_t) p, 10);                  // behind the session, whatever the engine asks for itself
        child = (int) p;
        return {};
    }

    bool Helper::isRunning()
    {
        const juce::ScopedLock sl (lock);
        const int p = child.load();
        if (p <= 0) return false;
        int status = 0;
        const auto r = ::waitpid (p, &status, WNOHANG);
        if (r == 0) return true;
        ended = r == p && WIFSIGNALED (status) ? "crashed (signal " + juce::String (WTERMSIG (status)) + ")"
              : r == p && WIFEXITED (status)   ? "ended (code " + juce::String (WEXITSTATUS (status)) + ")" : juce::String ("ended");
        child = 0;
        tidy();
        return false;
    }

    juce::String Helper::howItEnded() const { const juce::ScopedLock sl (lock); return ended; }

    juce::String Helper::log() const
    {
        const juce::ScopedLock sl (lock);
        return folder == juce::File() ? keptLog : logFile().loadFileAsString();
    }

    juce::String Helper::lastLine() const
    {
        auto lines = juce::StringArray::fromLines (log());
        lines.trim(); lines.removeEmptyStrings();
        for (int i = lines.size(); --i >= 0;) if (lines[i].containsIgnoreCase ("error") || lines[i].contains ("not started")) return lines[i];
        return lines[lines.size() - 1];
    }

    void Helper::stop()
    {
        const juce::ScopedLock sl (lock);
        if (const int p = child.exchange (0); p > 0)
        {
            int status = 0;
            ::kill (p, SIGCONT);
            ::kill (p, SIGTERM);
            for (int i = 0; i < 100; ++i)                            // a second to put itself away; then it is taken away
            {
                const auto r = ::waitpid (p, &status, WNOHANG);
                if (r == p || (r < 0 && errno != EINTR)) { tidy(); return; }
                juce::Thread::sleep (10);
            }
            ::kill (p, SIGKILL);
            while (::waitpid (p, &status, 0) < 0 && errno == EINTR) {}
        }
        tidy();
    }

    void Helper::tidy()
    {
        if (folder == juce::File()) return;
        keptLog = logFile().loadFileAsString();
        if (keptLog.length() > 200000) keptLog = keptLog.substring (keptLog.length() - 200000);
        ::unlink (folder.getChildFile ("llm.sock").getFullPathName().toRawUTF8());      // a socket is no file to JUCE, and would keep the folder
        folder.deleteRecursively();
        folder = juce::File();
    }
}

/*  Tonkori LLM: the helper program (Contents/Helpers/Tonkori LLM in the app).

    The engine is llama.cpp's server (MIT), linked whole and unchanged from the commit pinned in deps.lock; this file is
    its front door, and only narrows it. The helper:

      - listens on one UNIX socket file and nothing else: a network address, or no address at all, and it does not start
      - takes the switches below and no others: none that downloads a model, opens the engine's chat page, runs its
        tools, or proxies to outside tool servers. The environment cannot add one either (LLAMA_ARG_... is cleared)
      - has the engine's own offline switch on, always
      - answers questions; started with --purpose search it also turns text into numbers, for the library's search by meaning
      - enters the system's sandbox before it loads a model: from then on it cannot open a connection to anywhere, this Mac
        included, whatever the engine or a damaged model file would have it do (on a Mac; asked from inside with --try-network)
      - makes its files readable by their owner only
      - leaves when the program that started it is gone, however that ended

    It is a program of its own because it cannot be part of the app: the app's speech library and the engine each carry
    their own copy of the same tensor library. It is also what stability asks for: nothing here can take the session
    with it. */

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined (__APPLE__)
 #include <sandbox.h>
#endif

int llama_server (int argc, char** argv);        // the engine

extern char** environ;

namespace
{
    constexpr int refused = 64;                  // EX_USAGE

    int refuse (const std::string& why)
    {
        std::fprintf (stderr, "Tonkori LLM: not started: %s\n", why.c_str());
        return refused;
    }

    /** The switches Tonkori uses, each with one value. */
    bool isKnown (const std::string& s)
    {
        static const char* const known[] {
            "--model", "--alias", "--host", "--ctx-size", "--parallel", "--threads", "--threads-batch", "--threads-http", "--prio",
            "--n-gpu-layers", "--batch-size", "--ubatch-size", "--reasoning", "--reasoning-effort", "--reasoning-budget", "--cache-ram",
            "--load-mode", "--verbosity", "--seed", "--sse-ping-interval", "--slot-save-path" };
        for (auto* k : known) if (s == k) return true;
        return false;
    }

    /** One socket file, by its whole path. */
    bool isSocketFile (const std::string& host)
    {
        static const std::string ending { ".sock" };
        return host.size() > ending.size() + 1 && host.front() == '/' && host.find (',') == std::string::npos
            && host.compare (host.size() - ending.size(), ending.size(), ending) == 0;
    }

    /** Into the system's sandbox: no internet, no local network, no address at all. A socket file is not a network. True when
        it is in; false where there is none (not a Mac), or the system would not, which it says in its log. */
    bool enterSandbox()
    {
       #if defined (__APPLE__)
        #pragma clang diagnostic push
        #pragma clang diagnostic ignored "-Wdeprecated-declarations"     // deprecated for apps, and what the system's own tools still use
        char* why = nullptr;
        if (sandbox_init (kSBXProfileNoInternet, SANDBOX_NAMED, &why) == 0) { std::fprintf (stderr, "Tonkori LLM: sandbox: entered, no network\n"); return true; }
        std::fprintf (stderr, "Tonkori LLM: sandbox: not entered: %s\n", why != nullptr ? why : "no reason given");
        if (why != nullptr) sandbox_free_error (why);
        #pragma clang diagnostic pop
       #else
        std::fprintf (stderr, "Tonkori LLM: sandbox: none on this system\n");
       #endif
        return false;
    }

    /** Asked from inside: does a connection to this address go out? 0: it does not; 1: it does. */
    int tryNetwork (const std::string& address, int port)
    {
        const int s = ::socket (AF_INET, SOCK_STREAM, 0);
        int result = -1, reason = errno;
        if (s >= 0)
        {
            sockaddr_in a {};
            a.sin_family = AF_INET;
            a.sin_port = htons ((unsigned short) port);
            inet_pton (AF_INET, address.c_str(), &a.sin_addr);
            result = ::connect (s, reinterpret_cast<sockaddr*> (&a), sizeof (a));
            reason = errno;
            ::close (s);
        }
        std::printf ("%s\n", result == 0 ? "connected" : std::strerror (reason));
        return result == 0 ? 1 : 0;
    }

    void clearEngineEnvironment()
    {
        std::vector<std::string> names;
        for (char** e = environ; e != nullptr && *e != nullptr; ++e)
        {
            const char* eq = std::strchr (*e, '=');
            if (eq == nullptr) continue;
            const std::string name (*e, (size_t) (eq - *e));
            for (auto* start : { "LLAMA_", "HF_", "HUGGING_FACE_", "MODEL_ENDPOINT", "AIP_" })
                if (name.compare (0, std::strlen (start), start) == 0) { names.push_back (name); break; }
        }
        for (auto& n : names) unsetenv (n.c_str());
    }
}

int main (int argc, char** argv)
{
    std::vector<std::string> args { argc > 0 ? argv[0] : "Tonkori LLM" };
    std::string host, model;
    long parent = 0;
    bool search = false;

    // --try-network ADDRESS PORT [open]: goes in, and tries to get out (tests/llm/prove_engine.py); "open": without going in
    if (argc >= 4 && std::strcmp (argv[1], "--try-network") == 0)
    {
        const bool open = argc >= 5 && std::strcmp (argv[4], "open") == 0;
        if (open && std::strcmp (argv[2], "127.0.0.1") != 0) return refuse ("outside its sandbox it tries this machine only");
        if (! open) enterSandbox();
        return tryNetwork (argv[2], std::atoi (argv[3]));
    }

    for (int i = 1; i < argc; ++i)
    {
        const std::string name = argv[i];
        if (i + 1 >= argc) return refuse (name + " has no value");
        const std::string value = argv[++i];
        if (name == "--parent-pid") { parent = std::atol (value.c_str()); continue; }        // this file's own
        if (name == "--purpose")                                                             // and this: "search" gives a text's meaning as numbers
        {
            if (value != "search") return refuse ("it has no purpose called " + value);
            search = true;
            for (auto* a : { "--embeddings", "--pooling", "last" }) args.push_back (a);
            continue;
        }
        if (! isKnown (name)) return refuse ("it does not take " + name);
        if (name == "--host")  { if (! host.empty()) return refuse ("two addresses"); host = value; }
        if (name == "--model") model = value;
        args.push_back (name);
        args.push_back (value);
    }
    if (! isSocketFile (host)) return refuse ("it listens on a socket file (a whole path ending in .sock), never on a network address");
    if (model.empty()) return refuse ("no model file was named");

    clearEngineEnvironment();
    enterSandbox();
    umask (077);
    unlink (host.c_str());                                   // left by a helper that was killed; the folder is Tonkori's own

    for (auto* fixed : { "--offline", "--no-ui", "--jinja", "--no-warmup" }) args.push_back (fixed);
    // two places in one memory: the conversation's, and the one where the library's searches are written. Neither is cleared for
    // the other, so the beginning of a conversation (the instructions and the tools) is not read again after every search
    if (! search) for (auto* fixed : { "--kv-unified", "--no-cache-idle-slots" }) args.push_back (fixed);

    if (parent > 1)
        std::thread ([parent, host]
        {
            // adopted by the system: whoever started this is gone
            while ((long) getppid() == parent) std::this_thread::sleep_for (std::chrono::milliseconds (250));
            unlink (host.c_str());
            _exit (0);
        }).detach();

    std::vector<char*> out;
    for (auto& a : args) out.push_back (a.data());
    out.push_back (nullptr);
    return llama_server ((int) args.size(), out.data());
}

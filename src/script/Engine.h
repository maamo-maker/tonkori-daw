#pragma once

#include "Actions.h"
#include <deque>

/*  The script engine: JavaScript (ES2023) through the QuickJS engine JUCE ships (juce_javascript, MIT).

    One worker thread runs every script, macro and extension action, one job at a time; each JavaScript context is
    made, used and freed on that thread. A script never runs on the interface's thread, so the app stays live while
    it runs and Stop works. Whatever a script asks of Tonkori (an action, a tool, the selection) is carried to the
    interface's thread, done there as if by hand, and the script waits for it.

    Time limit: a job stops when its own code has run for its limit (30 s for a script or macro, 10 s for an
    extension's hook) without being in Tonkori's hands; Tonkori's own work in between (a bounce, a render, a dialog
    the user is filling in) does not count. An endless loop therefore stops by itself and cannot hang anything.

    Errors: a call into Tonkori that fails throws a JavaScript Error with the reason (try/catch can handle it); an
    error nobody catches stops the script and is reported. Nothing a script does leaves the Mac. */

namespace tonkori::script
{
    /** How many calls carried from scripts and macros are running on the interface's thread right now. Read there:
        a command run this way was not done by hand, so the macro recorder leaves it out. */
    inline std::atomic<int>& callsFromScripts() { static std::atomic<int> n { 0 }; return n; }

    //==============================================================================
    /** What one job is allowed: its time, and whether it was told to stop. Read by the watchdog. */
    struct Budget
    {
        double limitSeconds = 30.0;
        std::atomic<bool> stopAsked { false };
        std::atomic<bool> stoppedForTime { false };
        std::atomic<int> inTonkori { 0 };
        std::atomic<double> started { 0.0 }, enteredTonkori { 0.0 }, tonkoriTotal { 0.0 };    // ms

        static double now() { return juce::Time::getMillisecondCounterHiRes(); }
        /** The job's own time so far: everything but the time in Tonkori's hands. */
        double scriptSeconds() const
        {
            const double t = now();
            const double inside = inTonkori.load() > 0 ? t - enteredTonkori.load() : 0.0;
            return (t - started.load() - tonkoriTotal.load() - inside) / 1000.0;
        }
        bool shouldStop() const { return stopAsked.load() || stoppedForTime.load(); }

        /** While one lives, the time is Tonkori's, not the script's. Made and ended on the worker alone; the watchdog reads
            the time whenever it likes, so the order matters: the time spent is added before the count says it is over.
            (The other way round there was an instant in which all of it looked like the script's own, and a slow command
            could get its script stopped.) */
        struct InTonkori
        {
            explicit InTonkori (Budget* b) : budget (b)
            {
                if (budget == nullptr) return;
                if (budget->inTonkori.load() == 0) budget->enteredTonkori = now();
                budget->inTonkori.fetch_add (1);
            }
            ~InTonkori()
            {
                if (budget == nullptr) return;
                if (budget->inTonkori.load() == 1)
                {
                    const double t = now();
                    budget->tonkoriTotal = budget->tonkoriTotal.load() + (t - budget->enteredTonkori.load());
                    budget->enteredTonkori = t;
                }
                budget->inTonkori.fetch_sub (1);
            }
            Budget* budget;
        };
    };

    /** A native function. On the interface's thread unless onWorker (one that may itself run more script). */
    struct Native
    {
        std::function<juce::var (const juce::Array<juce::var>& args, juce::String& error)> fn;
        bool onWorker = false;
    };

    /** Runs fn on the interface's thread and waits; gives up when told to stop. Call it on the worker. */
    inline juce::var onMessageThread (std::function<juce::var (juce::String&)> fn, juce::String& error, Budget* budget,
                                      std::function<bool()> abandon)
    {
        Budget::InTonkori scope (budget);
        if (juce::MessageManager::existsAndIsCurrentThread())
        {
            ++callsFromScripts();
            const auto r = fn (error);
            --callsFromScripts();
            return r;
        }
        struct Call
        {
            std::function<juce::var (juce::String&)> fn;
            juce::var result;
            juce::String error;
            juce::WaitableEvent done;
            std::atomic<bool> abandoned { false };
        };
        auto call = std::make_shared<Call>();
        call->fn = std::move (fn);
        juce::MessageManager::callAsync ([call]
        {
            if (call->abandoned.load()) return;
            ++callsFromScripts();
            call->result = call->fn (call->error);
            --callsFromScripts();
            call->done.signal();
        });
        while (! call->done.wait (20))
            if ((budget != nullptr && budget->shouldStop()) || (abandon && abandon()))
            {
                call->abandoned = true;
                error = "Stopped.";
                return {};
            }
        error = call->error;
        return call->result;
    }

    //==============================================================================
    /** The JavaScript every context starts with: `tonkori` over the native `__tonkori`. */
    inline const char* prelude()
    {
        return R"JS(
(function (n) {
  "use strict";
  const check = (r) => {
    if (r !== null && typeof r === "object" && Object.prototype.hasOwnProperty.call (r, "__error")) throw new Error (r.__error);
    return r;
  };
  const call = (name, ...args) => check (n.call (name, args));
  const text = (p) => typeof p === "string" ? p : (p === undefined ? "undefined" : JSON.stringify (p));
  const api = {
    apiVersion: 1,
    run:       (action, values) => call ("run", String (action), values === undefined ? null : values),
    runMacro:  (name) => call ("runMacro", String (name)),
    tool:      (name, values) => call ("tool", String (name), values === undefined ? {} : values),
    tools:     () => call ("tools"),
    actions:   (filter) => call ("actions", filter === undefined ? "" : String (filter)),
    macros:    () => call ("macros"),
    session:   () => call ("tool", "session_overview", {}),
    selection: () => call ("selection"),
    select:    (what) => call ("select", what === undefined ? {} : what),
    message:   (t) => call ("message", text (t)),
    log:       (...parts) => call ("log", parts.map (text).join (" ")),
    ask:       (title, fields) => call ("ask", String (title), fields === undefined ? [] : fields)
  };
  Object.freeze (api);
  globalThis.tonkori = api;
  globalThis.console = Object.freeze ({ log: api.log, error: api.log, warn: api.log, info: api.log });
})(__tonkori);
)JS";
    }

    /** What an extension's context adds: `extension`, with its own settings. */
    inline juce::String extensionPrelude (const juce::String& id, const juce::String& name, const juce::String& version, const juce::String& folder)
    {
        return "(function (n) {\n"
               "  const check = (r) => { if (r !== null && typeof r === 'object' && Object.prototype.hasOwnProperty.call (r, '__error')) throw new Error (r.__error); return r; };\n"
               "  const call = (name, ...args) => check (n.call (name, args));\n"
               "  globalThis.extension = Object.freeze ({ id: " + juce::JSON::toString (id) + ", name: " + juce::JSON::toString (name)
               + ", version: " + juce::JSON::toString (version) + ", folder: " + juce::JSON::toString (folder) + ",\n"
               "    settings: Object.freeze ({ get: (key, fallback) => call ('settingsGet', String (key), fallback === undefined ? null : fallback),\n"
               "                               set: (key, value) => call ('settingsSet', String (key), value === undefined ? null : value) }) });\n"
               "})(__tonkori);\n";
    }

    //==============================================================================
    /** One JavaScript world: a script's, or an extension's (which keeps its functions between calls). Made, used
        and freed on the worker thread only. */
    class Context
    {
    public:
        Context (std::map<juce::String, Native> natives, std::function<bool()> shouldAbandon)
            : abandon (std::move (shouldAbandon))
        {
            js.maximumExecutionTime = juce::RelativeTime::hours (24.0);    // the watchdog keeps the real limit
            auto table = std::make_shared<std::map<juce::String, Native>> (std::move (natives));
            auto* obj = new juce::DynamicObject();
            obj->setMethod ("call", [this, table] (const juce::var::NativeFunctionArgs& a) -> juce::var
            {
                const auto name = a.numArguments > 0 ? a.arguments[0].toString() : juce::String();
                juce::Array<juce::var> args;
                if (a.numArguments > 1)
                    if (auto* arr = a.arguments[1].getArray()) args = *arr;
                auto it = table->find (name);
                if (it == table->end()) return errorVar ("tonkori." + name + " does not exist in this version (API 1)");
                if (budget != nullptr && budget->shouldStop()) return errorVar ("Stopped.");
                juce::String error;
                juce::var result;
                if (it->second.onWorker) result = it->second.fn (args, error);
                else
                {
                    auto fn = it->second.fn;
                    result = onMessageThread ([fn, args] (juce::String& e) { return fn (args, e); }, error, budget, abandon);
                }
                return error.isNotEmpty() ? errorVar (error) : result;
            });
            js.registerNativeObject ("__tonkori", obj);
            const auto r = js.execute (prelude());
            jassert (r.wasOk());
            juce::ignoreUnused (r);
        }

        /** The job whose time this context now spends (set before every use). */
        void use (Budget& b) noexcept { budget = &b; }

        /** Runs code at the top level. */
        juce::Result execute (const juce::String& code, const juce::String& where)
        {
            return describe (js.execute (code), where);
        }

        bool hasFunction (const juce::String& name)
        {
            juce::Result r = juce::Result::ok();
            const auto t = js.evaluate ("typeof globalThis[" + juce::JSON::toString (name) + "]", &r);
            return r.wasOk() && t.toString() == "function";
        }

        /** Calls a function of the top level with arguments. */
        juce::Result call (const juce::String& name, const juce::Array<juce::var>& args, juce::var* result = nullptr)
        {
            juce::Result r = juce::Result::ok();
            const auto v = js.callFunction (name, juce::var::NativeFunctionArgs ({}, args.begin(), args.size()), &r);
            if (result != nullptr) *result = v;
            return describe (r, name + "()");
        }

        void stop() noexcept { js.stop(); }

    private:
        juce::JavascriptEngine js;
        Budget* budget = nullptr;
        std::function<bool()> abandon;

        static juce::var errorVar (const juce::String& message)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("__error", message);
            return juce::var (o);
        }

        juce::Result describe (const juce::Result& r, const juce::String& where) const
        {
            if (r.wasOk()) return r;
            if (budget != nullptr && budget->stopAsked.load()) return juce::Result::fail ("Stopped.");
            if (budget != nullptr && budget->stoppedForTime.load())
                return juce::Result::fail (where + ": stopped after " + juce::String (budget->limitSeconds, 1)
                                           + " s of its own time (an endless loop?). Tonkori's own work in between does not count.");
            return juce::Result::fail (where + ": " + tidy (r.getErrorMessage()));
        }

    public:
        /** QuickJS's message and stack, as one line: "boom (line 3)", "syntax error on line 2: expecting ';'".
            The frames of the API's own JavaScript (the prelude) are skipped, so the line is the script's. */
        static juce::String tidy (const juce::String& raw)
        {
            const auto lines = juce::StringArray::fromLines (raw.trim());
            if (lines.isEmpty()) return "error";
            auto message = lines[0].trim();
            if (message.startsWith ("Error: ")) message = message.substring (7);
            static const juce::StringArray internal { "check", "call", "text", "run", "runMacro", "tool", "tools", "actions", "macros", "session",
                                                      "selection", "select", "message", "log", "ask", "get", "set", "<anonymous>", "Function" };
            for (int i = 1; i < lines.size(); ++i)
            {
                auto f = lines[i].trim();
                if (! f.startsWith ("at ")) continue;
                f = f.substring (3).trim();
                if (f.startsWith (":") && f.substring (1).containsOnly ("0123456789")) return "syntax error on line " + f.substring (1) + ": " + message;
                const auto name = f.upToFirstOccurrenceOf (" ", false, false);
                const auto line = f.fromLastOccurrenceOf ("(:", false, false).upToFirstOccurrenceOf (")", false, false);
                if (internal.contains (name) || line.isEmpty() || ! line.containsOnly ("0123456789") || ! f.contains ("(:")) continue;
                return message + " (line " + line + ")";
            }
            return message;
        }
    };

    //==============================================================================
    /** The one worker thread, its queue of jobs, and the watchdog that stops a job past its time. */
    class Worker : private juce::Thread
    {
    public:
        Worker() : juce::Thread ("Tonkori scripts", 16 * 1024 * 1024), watchdog (*this)
        {
            startThread (juce::Thread::Priority::normal);
            watchdog.startThread (juce::Thread::Priority::low);
        }

        ~Worker() override { shutdown(); }

        /** Stops for good: the queue is dropped, the job that runs is stopped, and atExit runs on the worker last. */
        void shutdown()
        {
            {
                const juce::ScopedLock sl (lock);
                jobs.clear();
            }
            stopCurrent();
            signalThreadShouldExit();
            notify();
            watchdog.stopThread (2000);
            stopThread (10000);
        }

        /** A job, run after those before it, with its own budget. */
        void add (std::function<void (Budget&)> job, double limitSeconds)
        {
            const juce::ScopedLock sl (lock);
            if (threadShouldExit()) return;
            jobs.push_back ({ std::move (job), limitSeconds });
            notify();
        }

        /** Stops the job that runs now (the queued ones still run). */
        void stopCurrent()
        {
            const juce::ScopedLock sl (lock);
            if (current != nullptr)
            {
                current->stopAsked = true;
                for (auto* c : contexts) c->stop();
            }
        }

        bool isBusy() const        { const juce::ScopedLock sl (lock); return current != nullptr || ! jobs.empty(); }
        bool shouldAbandon() const { return threadShouldExit(); }

        /** A context a job is running code in, so Stop and the watchdog reach it. */
        struct Attached
        {
            Attached (Worker& w, Context& c) : worker (w), context (c) { const juce::ScopedLock sl (worker.lock); worker.contexts.push_back (&context); }
            ~Attached() { const juce::ScopedLock sl (worker.lock); auto& v = worker.contexts; v.erase (std::remove (v.begin(), v.end(), &context), v.end()); }
            Worker& worker;
            Context& context;
        };

        /** Runs on the worker as it ends (frees what lives there). */
        std::function<void()> atExit;

    private:
        struct Job { std::function<void (Budget&)> fn; double limit = 30.0; };
        juce::CriticalSection lock;
        std::deque<Job> jobs;
        Budget* current = nullptr;
        std::vector<Context*> contexts;

        void run() override
        {
            while (! threadShouldExit())
            {
                Job job;
                {
                    const juce::ScopedLock sl (lock);
                    if (! jobs.empty()) { job = std::move (jobs.front()); jobs.pop_front(); }
                }
                if (! job.fn) { wait (200); continue; }
                Budget budget;
                budget.limitSeconds = job.limit;
                budget.started = Budget::now();
                {
                    const juce::ScopedLock sl (lock);
                    current = &budget;
                }
                job.fn (budget);
                {
                    const juce::ScopedLock sl (lock);
                    current = nullptr;
                }
            }
            if (atExit) atExit();
        }

        struct Watchdog : juce::Thread
        {
            explicit Watchdog (Worker& w) : juce::Thread ("Tonkori script watchdog"), worker (w) {}
            void run() override
            {
                while (! threadShouldExit())
                {
                    wait (25);
                    const juce::ScopedLock sl (worker.lock);
                    if (auto* b = worker.current; b != nullptr && ! b->stoppedForTime.load() && b->scriptSeconds() > b->limitSeconds)
                    {
                        b->stoppedForTime = true;
                        for (auto* c : worker.contexts) c->stop();
                    }
                }
            }
            Worker& worker;
        } watchdog;
    };
}

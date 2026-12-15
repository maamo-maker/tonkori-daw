#pragma once

#include "Macros.h"
#include "Extensions.h"
#include "../ai/AiCore.h"

/*  Scripting: the Actions list, macros, scripts and extensions, run on one worker (Engine.h).

    The app gives a Host: its menu commands with their IDs, a way to run one (with the values its dialog would ask
    for), the session tools, the selection, a status line, a dialog to ask for values, and whether a dialog a step
    opened is still up. Everything else lives here and has no dependency on the app, so the self-test drives it on
    an Edit of its own.

    Running: run() takes any action ID. Plain menu commands from the menus do not come through here; macros, scripts
    and extension actions do, and all of them run on the worker, one at a time, in the order asked. A macro's steps
    run in order: each command is carried to the interface's thread, and when it opens a dialog (a step without
    values), the macro waits for the dialog to close before the next step. A macro may run other macros, scripts and
    extension actions, 16 deep at most. */

namespace tonkori::script
{
    struct Host
    {
        std::function<std::vector<ActionInfo>()> commands;                                          // the menu commands, with their IDs and numbers
        std::function<bool (const ActionInfo&, const juce::var& values, juce::String& error)> runCommand;
        std::function<std::vector<tonkori::ai::Tool>()> tools;                                      // the session tools
        std::function<juce::var()> selection;                                                       // { tracks: [n...], clips: [{ track, clip }...] }
        std::function<bool (const juce::var& what, juce::String& error)> select;
        std::function<void (const juce::String&)> message;                                          // the status line
        std::function<juce::var (const juce::String& title, const juce::var& fields)> ask;          // a dialog; void when cancelled
        std::function<bool()> dialogOpen;                                                           // a dialog a step opened is still up
        std::function<juce::CommandID (const juce::String& actionId)> numberFor;                    // a macro's, script's or extension action's command number
        std::function<void()> actionsChanged;                                                       // macros, scripts or extensions came or went
    };

    /** How long a job's own code may run (Tonkori's work in between does not count). */
    struct Limits { double script = 30.0, hook = 10.0, load = 10.0; };

    class Scripting : public juce::ChangeBroadcaster
    {
    public:
        static constexpr int maxDepth = 16;

        /** folder: where Macros, Scripts, Extensions and Extension Data are kept. builtIns: the extensions inside the app. */
        Scripting (Host h, juce::File folder, std::vector<Bundle> builtIns = {}, Limits l = {})
            : macros (folder.getChildFile ("Macros")), scripts (folder.getChildFile ("Scripts")), limits (l),
              host (std::move (h)), root (std::move (folder)), insideApp (std::move (builtIns))
        {
            recorder.onChange = [this] { sendChangeMessage(); };
            worker = std::make_unique<Worker>();
            worker->atExit = [this] { loaded.clear(); };        // the extensions' contexts are freed where they live
            readExtensions();
            loadExtensions();
        }

        ~Scripting() override
        {
            *alive = false;                                   // what the worker posted to the interface's thread stays there
            worker->shutdown();
            worker.reset();
        }

        MacroStore macros;
        ScriptStore scripts;
        Recorder recorder;
        const Limits limits;

        //==============================================================================
        // the console: what scripts logged, and what was run and how it ended
        juce::StringArray logLines() const { const juce::ScopedLock sl (logLock); return lines; }
        void clearLog() { { const juce::ScopedLock sl (logLock); lines.clear(); } sendChangeMessage(); }
        void log (const juce::String& line)
        {
            {
                const juce::ScopedLock sl (logLock);
                for (auto& l : juce::StringArray::fromLines (line)) lines.add (l);
                if (lines.size() > 2000) lines.removeRange (0, lines.size() - 2000);
            }
            sendChangeMessage();
        }

        //==============================================================================
        // actions
        /** Every action: the menu commands, the session tools, the macros, the scripts and the extensions' actions. */
        std::vector<ActionInfo> actions()
        {
            auto all = host.commands ? host.commands() : std::vector<ActionInfo>();
            if (host.tools)
                for (auto& t : host.tools())
                {
                    ActionInfo a;
                    a.id = toolActionId (t.name);
                    a.name = toolTitle (t.name);
                    a.category = "Session tools";
                    a.kind = Kind::tool;
                    a.description = t.description;
                    if (auto* props = t.inputSchema["properties"].getDynamicObject())
                        for (auto& p : props->getProperties()) a.values.add (p.name.toString());
                    all.push_back (a);
                }
            for (auto& a : dynamicActions()) all.push_back (a);
            return all;
        }

        /** The actions that come and go (macros, scripts, extension actions), each with its command number. */
        std::vector<ActionInfo> dynamicActions()
        {
            std::vector<ActionInfo> out;
            for (auto& m : macros.all())
            {
                ActionInfo a { m.actionId(), m.name, "Macros", Kind::macro, number (m.actionId()), describeMacro (m), {} };
                out.push_back (a);
            }
            for (auto& n : scripts.names())
            {
                ActionInfo a { scriptActionId (n), n, "Scripts", Kind::script, number (scriptActionId (n)), "Script " + n + ".js", {} };
                out.push_back (a);
            }
            for (auto& e : extensionStates)
                for (auto& act : e.manifest.actions)
                {
                    const auto id = extensionActionId (e.manifest.id, act.id);
                    ActionInfo a { id, act.name + " (" + e.manifest.name + ")", "Extensions", Kind::extension, number (id), act.description, { "values" } };
                    a.available = e.ok;
                    out.push_back (a);
                }
            return out;
        }

        std::optional<ActionInfo> find (const juce::String& id)
        {
            for (auto& a : actions()) if (a.id == id) return a;
            return {};
        }

        /** The action a dynamic command number stands for ("" if none). */
        juce::String actionForNumber (juce::CommandID n)
        {
            for (auto& a : dynamicActions()) if (a.command == n) return a.id;
            return {};
        }

        //==============================================================================
        // running
        using Done = std::function<void (const juce::Result&)>;

        /** Runs any action (on the worker, after what is queued); done is called on the interface's thread. */
        void run (const juce::String& actionId, const juce::var& values = {}, Done done = {})
        {
            const auto label = labelFor (actionId);
            worker->add ([this, actionId, values, done, label] (Budget& b)
            {
                const auto t0 = Budget::now();
                const auto r = runAction (actionId, values, b);
                finish (label, r, t0, done);
            }, limits.script);
        }

        /** Runs a script's text (the console's Run). */
        void runCode (const juce::String& code, const juce::String& label, Done done = {})
        {
            worker->add ([this, code, label, done] (Budget& b)
            {
                const auto t0 = Budget::now();
                const auto r = runScriptText (code, label, b);
                finish (label, r, t0, done);
            }, limits.script);
        }

        /** Stops what runs now. */
        void stop()      { worker->stopCurrent(); }
        bool isBusy()    { return worker->isBusy(); }

        /** Waits for the worker to finish everything queued (keeps the interface's thread turning). For tests. */
        bool waitUntilIdle (double seconds)
        {
            const auto end = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
            while (worker->isBusy())
            {
                if (juce::Time::getMillisecondCounterHiRes() > end) return false;
                if (juce::MessageManager::existsAndIsCurrentThread()) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
                else juce::Thread::sleep (5);
            }
            if (juce::MessageManager::existsAndIsCurrentThread()) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            return true;
        }

        //==============================================================================
        // macros (interface's thread)
        bool saveMacro (const Macro& m, juce::String& error)
        {
            if (! macros.save (m, error)) return false;
            changed();
            return true;
        }
        bool removeMacro (const juce::String& uid)
        {
            if (! macros.remove (uid)) return false;
            changed();
            return true;
        }
        bool renameMacro (const juce::String& uid, const juce::String& name, juce::String& error)
        {
            if (! macros.rename (uid, name, error)) return false;
            changed();
            return true;
        }
        /** Stops the recorder and keeps what it recorded as a macro with this name (nothing when it recorded nothing). */
        std::optional<Macro> stopRecording (const juce::String& name, juce::String& error)
        {
            auto steps = recorder.stop();
            if (steps.empty()) { error = "Nothing was recorded."; return {}; }
            Macro m;
            m.name = macros.uniqueName (name);
            m.steps = std::move (steps);
            if (! saveMacro (m, error)) return {};
            return *macros.findByName (m.name);
        }

        // scripts (interface's thread)
        bool saveScript (const juce::String& name, const juce::String& code, juce::String& error)
        {
            const bool fresh = ! scripts.exists (name);
            if (! scripts.save (name, code, error)) return false;
            if (fresh) changed();
            return true;
        }
        bool removeScript (const juce::String& name)
        {
            if (! scripts.remove (name)) return false;
            changed();
            return true;
        }

        /** Macros and scripts read from their folders again, as at launch. */
        void reloadFromDisk()
        {
            macros.reload();
            changed();
        }

        /** An action run by hand (from the menus, a key, the toolbar): a step while the recorder is on. */
        void noteRunByHand (const juce::String& actionId)
        {
            if (callsFromScripts().load() == 0) recorder.note (actionId);
        }
        /** The values a dialog was given, for the step of the action that opened it. */
        void noteValues (const juce::String& actionId, const juce::var& values)
        {
            if (callsFromScripts().load() == 0) recorder.setValues (actionId, values);
        }
        void noteCancelled (const juce::String& actionId)
        {
            if (callsFromScripts().load() == 0) recorder.dropLast (actionId);
        }

        //==============================================================================
        // extensions (interface's thread)
        struct ExtensionState
        {
            Manifest manifest;
            juce::File folder;
            bool builtIn = false, ok = false;
            juce::String status;             // "loading...", "loaded", or why not
        };
        const std::vector<ExtensionState>& extensions() const noexcept { return extensionStates; }
        juce::File extensionsFolder() const { return root.getChildFile ("Extensions"); }
        juce::File dataFolderRoot() const   { return root; }

        /** Reads the extensions again and loads them (the old ones are let go first). */
        void reloadExtensions()
        {
            worker->add ([this] (Budget&) { loaded.clear(); }, limits.load);
            readExtensions();
            loadExtensions();
            changed();
        }

        /** Tells each extension that has onSessionOpened (with the session's name and file) or onSessionClosed. */
        void sessionOpened (const juce::var& info) { callHook ("onSessionOpened", { info }); }
        void sessionClosed()                       { callHook ("onSessionClosed", {}); }

    private:
        Host host;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // read and written on the interface's thread only
        juce::File root;
        std::vector<Bundle> insideApp;
        std::unique_ptr<Worker> worker;
        std::vector<ExtensionState> extensionStates;              // interface's thread
        std::vector<std::unique_ptr<Loaded>> loaded;              // the worker's
        juce::CriticalSection logLock;
        juce::StringArray lines;
        int depth = 0;                                            // the worker's: how deep macros run macros

        juce::CommandID number (const juce::String& id) { return host.numberFor ? host.numberFor (id) : 0; }
        void changed() { sendChangeMessage(); if (host.actionsChanged) host.actionsChanged(); }

        static juce::String toolTitle (const juce::String& name)
        {
            auto t = name.replaceCharacter ('_', ' ');
            return t.substring (0, 1).toUpperCase() + t.substring (1);
        }

        static juce::String describeMacro (const Macro& m)
        {
            return juce::String ((int) m.steps.size()) + (m.steps.size() == 1 ? " step" : " steps");
        }

        juce::String labelFor (const juce::String& id)
        {
            if (id.startsWith ("macro.")) if (auto* m = macros.findByUid (id.substring (6))) return "Macro " + m->name;
            if (id.startsWith ("script.")) return "Script " + id.substring (7);
            if (id.startsWith ("tool:")) return "Tool " + id.substring (5);
            return id;
        }

        void finish (const juce::String& label, const juce::Result& r, double t0, Done done)
        {
            const auto secs = (Budget::now() - t0) / 1000.0;
            log (r.wasOk() ? label + ": done (" + juce::String (secs, 2) + " s)" : label + ": " + r.getErrorMessage());
            juce::MessageManager::callAsync ([this, alive = alive, r, done, label, ok = r.wasOk()]
            {
                if (! *alive) return;
                if (! ok && host.message) host.message (label + " stopped: " + r.getErrorMessage());
                if (done) done (r);
            });
        }

        juce::var onMessage (std::function<juce::var (juce::String&)> fn, juce::String& error, Budget& b)
        {
            return onMessageThread (std::move (fn), error, &b, [this] { return worker->shouldAbandon(); });
        }

        //==============================================================================
        // on the worker
        juce::Result runAction (const juce::String& id, const juce::var& values, Budget& b)
        {
            if (b.shouldStop()) return juce::Result::fail ("Stopped.");
            if (depth >= maxDepth) return juce::Result::fail ("Macros, scripts and extension actions may run one another " + juce::String (maxDepth) + " deep at most (does a macro run itself?)");
            ++depth;
            const auto r = runActionAtDepth (id, values, b);
            --depth;
            return r;
        }

        juce::Result runActionAtDepth (const juce::String& id, const juce::var& values, Budget& b)
        {
            juce::String error;
            if (id.startsWith ("tool:"))
            {
                runTool (id.substring (5), values, error, b);
                return error.isEmpty() ? juce::Result::ok() : juce::Result::fail (error);
            }
            if (id.startsWith ("macro."))
            {
                std::optional<Macro> m;
                onMessage ([&] (juce::String&) -> juce::var { if (auto* x = macros.findByUid (id.substring (6))) m = *x; return {}; }, error, b);
                if (! m) return juce::Result::fail (error.isNotEmpty() ? error : "There is no macro " + id + " (it was deleted?)");
                return runMacro (*m, b);
            }
            if (id.startsWith ("script."))
            {
                const auto name = id.substring (7);
                if (! scripts.exists (name)) return juce::Result::fail ("There is no script " + name + " in " + scripts.getFolder().getFullPathName());
                return runScriptText (scripts.read (name), "Script " + name, b);
            }
            if (id.startsWith ("ext."))
                return runExtensionAction (id, values, b);

            // a menu command
            std::optional<ActionInfo> info;
            onMessage ([&] (juce::String&) -> juce::var
            {
                if (host.commands) for (auto& c : host.commands()) if (c.id == id) { info = c; break; }
                return {};
            }, error, b);
            if (! info) return juce::Result::fail (error.isNotEmpty() ? error : "There is no action " + id + " (Window > Actions List shows them all)");
            bool ran = false;
            onMessage ([&] (juce::String& e) -> juce::var { ran = host.runCommand && host.runCommand (*info, values, e); return {}; }, error, b);
            if (! ran) return juce::Result::fail (error.isNotEmpty() ? info->name + ": " + error : info->name + " could not run now");
            waitForDialog (b);
            return b.shouldStop() ? juce::Result::fail ("Stopped.") : juce::Result::ok();
        }

        /** A step that opened a dialog (no values given): the next waits until it closes. The time is the user's. */
        void waitForDialog (Budget& b)
        {
            if (! host.dialogOpen) return;
            Budget::InTonkori scope (&b);
            juce::String error;
            for (;;)
            {
                bool open = false;
                onMessage ([&] (juce::String&) -> juce::var { open = host.dialogOpen(); return {}; }, error, b);
                if (! open || b.shouldStop() || worker->shouldAbandon()) return;
                juce::Thread::sleep (40);
            }
        }

        juce::Result runMacro (const Macro& m, Budget& b)
        {
            int n = 0;
            for (auto& s : m.steps)
            {
                ++n;
                if (b.shouldStop()) return juce::Result::fail ("Stopped.");
                const auto r = runAction (s.action, s.values, b);
                if (r.failed()) return juce::Result::fail ("step " + juce::String (n) + " of " + juce::String ((int) m.steps.size()) + " (" + s.action + "): " + r.getErrorMessage());
            }
            return juce::Result::ok();
        }

        juce::var runTool (const juce::String& name, const juce::var& values, juce::String& error, Budget& b)
        {
            return onMessage ([this, name, values] (juce::String& e) -> juce::var
            {
                if (! host.tools) { e = "There are no session tools here."; return {}; }
                for (auto& t : host.tools())
                    if (t.name == name)
                    {
                        const auto r = t.run (values.isObject() ? values : juce::var (new juce::DynamicObject()), e);
                        return r;
                    }
                e = "There is no session tool " + name + " (tonkori.tools() lists them)";
                return {};
            }, error, b);
        }

        /** The functions every script and extension may call. */
        std::map<juce::String, Native> natives (Budget*& current)
        {
            std::map<juce::String, Native> n;
            auto onMsg = [] (std::function<juce::var (const juce::Array<juce::var>&, juce::String&)> f) { return Native { std::move (f), false }; };
            n["run"] = Native { [this, &current] (const juce::Array<juce::var>& a, juce::String& e) -> juce::var
            {
                const auto r = runAction (a[0].toString(), a[1], *current);
                if (r.failed()) e = r.getErrorMessage();
                return true;
            }, true };
            n["runMacro"] = Native { [this, &current] (const juce::Array<juce::var>& a, juce::String& e) -> juce::var
            {
                juce::String uid;
                onMessage ([&] (juce::String&) -> juce::var { if (auto* m = macros.findByName (a[0].toString())) uid = m->uid; return {}; }, e, *current);
                if (uid.isEmpty()) { if (e.isEmpty()) e = "There is no macro called " + a[0].toString(); return {}; }
                const auto r = runAction (macroActionId (uid), {}, *current);
                if (r.failed()) e = r.getErrorMessage();
                return true;
            }, true };
            n["tool"] = Native { [this, &current] (const juce::Array<juce::var>& a, juce::String& e) -> juce::var
            {
                return runTool (a[0].toString(), a[1], e, *current);
            }, true };
            n["tools"] = onMsg ([this] (const juce::Array<juce::var>&, juce::String&) -> juce::var
            {
                juce::Array<juce::var> out;
                if (host.tools)
                    for (auto& t : host.tools())
                        out.add (tonkori::ai::object ({ { "name", t.name }, { "description", t.description }, { "values", t.inputSchema["properties"] },
                                                        { "changes", t.kind != tonkori::ai::Tool::Kind::reads } }));
                return out;
            });
            n["actions"] = onMsg ([this] (const juce::Array<juce::var>& a, juce::String&) -> juce::var
            {
                const auto filter = a[0].toString().trim();
                juce::Array<juce::var> out;
                for (auto& x : actions())
                    if (filter.isEmpty() || x.id.containsIgnoreCase (filter) || x.name.containsIgnoreCase (filter) || x.category.containsIgnoreCase (filter))
                        out.add (tonkori::ai::object ({ { "id", x.id }, { "name", x.name }, { "category", x.category }, { "kind", kindName (x.kind) } }));
                return out;
            });
            n["macros"] = onMsg ([this] (const juce::Array<juce::var>&, juce::String&) -> juce::var
            {
                juce::Array<juce::var> out;
                for (auto& m : macros.all()) out.add (tonkori::ai::object ({ { "name", m.name }, { "id", m.actionId() }, { "steps", (int) m.steps.size() } }));
                return out;
            });
            n["selection"] = onMsg ([this] (const juce::Array<juce::var>&, juce::String& e) -> juce::var
            {
                if (! host.selection) { e = "There is no selection here."; return {}; }
                return host.selection();
            });
            n["select"] = onMsg ([this] (const juce::Array<juce::var>& a, juce::String& e) -> juce::var
            {
                if (! host.select) { e = "Nothing can be selected here."; return {}; }
                return host.select (a[0], e);
            });
            n["message"] = onMsg ([this] (const juce::Array<juce::var>& a, juce::String&) -> juce::var
            {
                if (host.message) host.message (a[0].toString());
                return {};
            });
            n["log"] = Native { [this] (const juce::Array<juce::var>& a, juce::String&) -> juce::var { log (a[0].toString()); return {}; }, true };
            n["ask"] = onMsg ([this] (const juce::Array<juce::var>& a, juce::String&) -> juce::var
            {
                if (! host.ask) return defaultsOf (a[1]);
                return host.ask (a[0].toString(), a[1]);
            });
            return n;
        }

        /** What ask() answers with no one to ask: each field's own value. */
        static juce::var defaultsOf (const juce::var& fields)
        {
            auto* o = new juce::DynamicObject();
            if (auto* a = fields.getArray())
                for (auto& f : *a) o->setProperty (f["name"].toString(), f.getProperty ("value", juce::String()));
            return juce::var (o);
        }

        juce::Result runScriptText (const juce::String& code, const juce::String& label, Budget& b)
        {
            Budget* current = &b;
            Context ctx (natives (current), [this] { return worker->shouldAbandon(); });
            ctx.use (b);
            Worker::Attached attached (*worker, ctx);
            return ctx.execute (code, label);
        }

        //==============================================================================
        // extensions: read on the interface's thread, loaded and run on the worker
        struct LoadedExtra { Budget* current = nullptr; };
        std::map<juce::String, std::unique_ptr<LoadedExtra>> extras;   // the worker's: each extension's current budget

        void readExtensions()
        {
            extensionStates.clear();
            std::vector<Bundle> bundles;
            for (auto& b : insideApp) bundles.push_back (b);
            for (auto& b : bundlesIn (extensionsFolder()))
            {
                // a copy in the Extensions folder replaces the one inside the app (so the example can be changed)
                bool replaced = false;
                for (auto& x : bundles)
                    if (x.builtIn && x.manifest.id == b.manifest.id && b.problem.isEmpty()) { x = b; replaced = true; break; }
                if (replaced) continue;
                for (auto& x : bundles)
                    if (b.problem.isEmpty() && x.problem.isEmpty() && x.manifest.id == b.manifest.id)
                        b.problem = "another extension (" + x.label() + ") has the id " + b.manifest.id;
                bundles.push_back (b);
            }
            pendingBundles = bundles;
            ++generation;
            for (auto& b : bundles)
            {
                ExtensionState s;
                s.manifest = b.manifest;
                if (s.manifest.name.isEmpty()) s.manifest.name = b.label();
                s.folder = b.folder;
                s.builtIn = b.builtIn;
                s.status = b.problem.isNotEmpty() ? "not loaded: " + b.problem : "loading...";
                extensionStates.push_back (s);
            }
        }
        std::vector<Bundle> pendingBundles;
        int generation = 0;                                       // which reading of the folders a load belongs to

        void loadExtensions()
        {
            for (size_t i = 0; i < pendingBundles.size(); ++i)
            {
                auto bundle = pendingBundles[i];
                if (bundle.problem.isNotEmpty()) { log ("Extension " + bundle.label() + " not loaded: " + bundle.problem); continue; }
                worker->add ([this, bundle, index = i, reading = generation] (Budget& b)
                {
                    auto l = std::make_unique<Loaded>();
                    l->bundle = bundle;
                    const auto& m = bundle.manifest;
                    auto extra = std::make_unique<LoadedExtra>();
                    extra->current = &b;
                    auto n = natives (extra->current);
                    const auto store = root.getChildFile ("Extension Data").getChildFile (juce::File::createLegalFileName (m.id) + ".json");
                    n["settingsGet"] = Native { [store] (const juce::Array<juce::var>& a, juce::String&) -> juce::var
                    {
                        const auto all = juce::JSON::parse (store.loadFileAsString());
                        return all.hasProperty (a[0].toString()) ? all[juce::Identifier (a[0].toString())] : a[1];
                    }, true };
                    n["settingsSet"] = Native { [store] (const juce::Array<juce::var>& a, juce::String& e) -> juce::var
                    {
                        auto all = juce::JSON::parse (store.loadFileAsString());
                        if (! all.isObject()) all = juce::var (new juce::DynamicObject());
                        all.getDynamicObject()->setProperty (a[0].toString(), a[1]);
                        store.getParentDirectory().createDirectory();
                        if (! store.replaceWithText (juce::JSON::toString (all))) e = "The setting could not be kept in " + store.getFullPathName();
                        return {};
                    }, true };
                    l->context = std::make_unique<Context> (std::move (n), [this] { return worker->shouldAbandon(); });
                    l->context->use (b);
                    juce::Result r = juce::Result::ok();
                    {
                        Worker::Attached attached (*worker, *l->context);
                        r = l->context->execute (extensionPrelude (m.id, m.name, m.version, bundle.folder.getFullPathName()), m.name);
                        if (r.wasOk()) r = l->context->execute (bundle.code, m.name + " (" + m.main + ")");
                    }
                    if (r.wasOk())
                        for (auto& act : m.actions)
                            if (! l->context->hasFunction (act.function))
                            { r = juce::Result::fail ("its action \"" + act.name + "\" names " + act.function + "(), which " + m.main + " does not define"); break; }
                    l->ok = r.wasOk();
                    l->status = r.wasOk() ? juce::String ("loaded") : "not loaded: " + r.getErrorMessage();
                    if (! l->ok) l->context.reset();
                    log ("Extension " + m.name + " " + m.version + (l->ok ? ": loaded, " + juce::String ((int) m.actions.size()) + " actions" : " " + l->status));
                    const auto id = m.id, status = l->status;
                    const bool ok = l->ok;
                    extras[id] = std::move (extra);
                    loaded.push_back (std::move (l));
                    juce::MessageManager::callAsync ([this, alive = alive, index, reading, status, ok]
                    {
                        if (! *alive || reading != generation || index >= extensionStates.size()) return;     // the folders were read again since
                        extensionStates[index].ok = ok;
                        extensionStates[index].status = status;
                        changed();
                    });
                }, limits.load);
            }
        }

        Loaded* loadedExtension (const juce::String& id)
        {
            for (auto& l : loaded) if (l->bundle.manifest.id == id && l->ok) return l.get();
            return nullptr;
        }

        juce::Result runExtensionAction (const juce::String& actionId, const juce::var& values, Budget& b)
        {
            // ext.<extension id>.<action id>: the extension id has dots, the action's has none
            const auto rest = actionId.substring (4);
            const auto extId = rest.upToLastOccurrenceOf (".", false, false), act = rest.fromLastOccurrenceOf (".", false, false);
            auto* l = loadedExtension (extId);
            if (l == nullptr) return juce::Result::fail ("The extension " + extId + " is not loaded (Extensions > Reload Extensions, and the console says why)");
            const Manifest::Action* a = nullptr;
            for (auto& x : l->bundle.manifest.actions) if (x.id == act) a = &x;
            if (a == nullptr) return juce::Result::fail (l->bundle.manifest.name + " has no action " + act);
            if (auto it = extras.find (extId); it != extras.end()) it->second->current = &b;
            l->context->use (b);
            Worker::Attached attached (*worker, *l->context);
            return l->context->call (a->function, { values.isVoid() ? juce::var (new juce::DynamicObject()) : values });
        }

        void callHook (const juce::String& hook, juce::Array<juce::var> args)
        {
            worker->add ([this, hook, args] (Budget& b)
            {
                for (auto& l : loaded)
                {
                    if (! l->ok || l->context == nullptr || b.shouldStop()) continue;
                    if (auto it = extras.find (l->bundle.manifest.id); it != extras.end()) it->second->current = &b;
                    l->context->use (b);
                    Worker::Attached attached (*worker, *l->context);
                    if (! l->context->hasFunction (hook)) continue;
                    const auto r = l->context->call (hook, args);
                    if (r.failed()) log ("Extension " + l->bundle.manifest.name + ", " + hook + ": " + r.getErrorMessage());
                }
            }, limits.hook);
        }
    };
}

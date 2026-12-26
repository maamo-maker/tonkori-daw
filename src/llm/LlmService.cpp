#include "LlmService.h"
#include "../net/Fetch.h"

namespace tonkori::llm
{
    static constexpr juce::int64 roomLeftAfterCopy = 20000000000;    // a copy never leaves this Mac's disk with less
    static constexpr juce::int64 memoryTheSessionNeeds = 1500000000; // less than this free: the model goes

    //==============================================================================
    Settings loadSettings (juce::PropertiesFile& p)
    {
        Settings s;
        if (const auto f = p.getValue ("tkLlmFolder"); juce::File::isAbsolutePath (f)) s.folder = juce::File (f);
        s.model = p.getValue ("tkLlmModel", s.model);
        for (auto& [id, on] : s.keepCopy) on = p.getBoolValue ("tkLlmCopy-" + id, on);
        s.idleMinutes = juce::jlimit (0, 240, p.getIntValue ("tkLlmIdleMinutes", s.idleMinutes));
        s.threads = juce::jlimit (0, 32, p.getIntValue ("tkLlmThreads", 0));
        s.waitForTake = p.getBoolValue ("tkLlmWaitForTake", true);
        s.mayChange = p.getBoolValue ("tkLlmMayChange", true);
        s.added = p.getValue ("tkLlmAdded");
        const auto placed = juce::JSON::parse (p.getValue ("tkLlmStanding"));
        if (auto* o = placed.getDynamicObject())
            for (auto& x : o->getProperties()) { auto& one = s.standing[x.name.toString()]; one.now = x.value["now"].toString(); if (auto* b = x.value["before"].getArray()) for (auto& i : *b) one.before.add (i.toString()); }
        const auto exam = juce::JSON::parse (p.getValue ("tkLlmExam"));
        if (auto* o = exam.getDynamicObject())
            for (auto& x : o->getProperties()) s.exam[x.name.toString()] = { x.value["sha256"].toString(), (bool) x.value["desk"], (bool) x.value["world"], (bool) x.value["anyway"] };
        return s;
    }
    void saveSettings (juce::PropertiesFile& p, const Settings& s)
    {
        p.setValue ("tkLlmFolder", s.folder == juce::File() ? juce::String() : s.folder.getFullPathName());
        p.setValue ("tkLlmModel", s.model);
        for (auto& [id, on] : s.keepCopy) p.setValue ("tkLlmCopy-" + id, on);
        p.setValue ("tkLlmIdleMinutes", s.idleMinutes);
        p.setValue ("tkLlmThreads", s.threads);
        p.setValue ("tkLlmWaitForTake", s.waitForTake);
        p.setValue ("tkLlmMayChange", s.mayChange);
        p.setValue ("tkLlmAdded", s.added);
        juce::DynamicObject::Ptr placed = new juce::DynamicObject();
        for (auto& [place, one] : s.standing) { juce::DynamicObject::Ptr x = new juce::DynamicObject(); x->setProperty ("now", one.now); x->setProperty ("before", juce::var (one.before)); placed->setProperty (place, juce::var (x.get())); }
        p.setValue ("tkLlmStanding", juce::JSON::toString (juce::var (placed.get()), true));
        juce::DynamicObject::Ptr exam = new juce::DynamicObject();
        for (auto& [id, e] : s.exam)
        {
            juce::DynamicObject::Ptr one = new juce::DynamicObject();
            one->setProperty ("sha256", e.sha256); one->setProperty ("desk", e.desk); one->setProperty ("world", e.world); one->setProperty ("anyway", e.anyway);
            exam->setProperty (id, juce::var (one.get()));
        }
        p.setValue ("tkLlmExam", juce::JSON::toString (juce::var (exam.get()), true));
    }
    int defaultThreads()
    {
        const int fast = performanceCores();
        return juce::jmax (1, (fast > 0 ? fast : juce::SystemStats::getNumPhysicalCpus()) / 2);
    }

    //==============================================================================
    juce::String EngineFacts::describe() const
    {
        juce::String s;
        s << (onGpu() ? "On the graphics processor" : layersOnGpu > 0 ? "Partly on the graphics processor" : "On the processor only")
          << (device.isNotEmpty() ? " (" + device + ")" : juce::String()) << ", " << layersOnGpu << " of " << layers << " layers; ready after " << juce::String (loadSeconds, 1) << " s";
        return s;
    }

    EngineFacts factsFromLog (const juce::String& log)
    {
        EngineFacts f;
        const auto off = log.fromFirstOccurrenceOf ("offloaded ", false, false).upToFirstOccurrenceOf (" layers to GPU", false, false);
        if (off.length() < 12 && off.containsChar ('/')) { f.layersOnGpu = off.upToFirstOccurrenceOf ("/", false, false).getIntValue(); f.layers = off.fromFirstOccurrenceOf ("/", false, false).getIntValue(); }
        f.sandboxed = log.contains ("sandbox: entered");
        // "using device MTL0 (Apple M1 Max) (unknown id) - 21845 MiB free"
        const auto gpu = log.fromFirstOccurrenceOf ("using device ", false, false).upToFirstOccurrenceOf ("\n", false, false).upToLastOccurrenceOf (" - ", false, false);
        f.device = gpu.fromFirstOccurrenceOf (" (", false, false).upToLastOccurrenceOf (") (", false, false).trim();
        return f;
    }

    //==============================================================================
    Service::Service (juce::PropertiesFile& p, Hooks h, std::vector<Model> l) : props (p), hooks (std::move (h)), current (loadSettings (p))
    {
        editions.push_back (std::move (l));
        known = &editions.back();
        juce::String wrong;
        if (current.added.isNotEmpty()) for (auto& m : parseModels (current.added, wrong)) add (m);
        if (! hooks.memory) hooks.memory = [] { return memoryNow(); };
        if (! hooks.drive) hooks.drive = [] (const juce::File& f) { return driveOf (f); };
        if (! hooks.open) hooks.open = [] (const juce::File& f) { auto in = std::make_unique<juce::FileInputStream> (f); return in->openedOk() ? std::unique_ptr<juce::InputStream> (std::move (in)) : nullptr; };
        if (! hooks.freeBytes) hooks.freeBytes = [] (const juce::File& f) { auto there = f; while (! there.exists() && there != there.getParentDirectory()) there = there.getParentDirectory(); return there.getBytesFreeOnVolume(); };
        touch();
        if (hooks.tickMs > 0) { keeper = std::make_unique<Keeper> (*this); keeper->startThread (juce::Thread::Priority::low); }
    }

    Service::~Service() { shutDown(); }

    void Service::shutDown()
    {
        closing = true;
        if (keeper != nullptr) { keeper->signalThreadShouldExit(); keeper->notify(); }
        process.stop();                                              // whoever is reading an answer sees the line close
        if (keeper != nullptr) { keeper->stopThread (10000); keeper = nullptr; }
        const juce::ScopedLock ll (loading);                         // a load in progress has seen `closing` and left
        process.stop();
    }

    void Service::change (const std::function<void (Settings&)>& edit)
    {
        const juce::ScopedLock sl (lock);
        edit (current);
        saveSettings (props, current);
    }

    void Service::add (const Model& m)
    {
        const juce::ScopedLock sl (lock);
        if (findModel (m.id, list()) != nullptr) return;
        auto more = list();
        more.push_back (m);
        editions.push_back (std::move (more));
        known = &editions.back();
    }

    const Model* Service::standing (Role role) const
    {
        const juce::String place = role == Role::deep ? "deep" : role == Role::search ? "search" : "quick";
        const auto s = settings();
        if (const auto i = s.standing.find (place); i != s.standing.end())
            if (const auto* m = findModel (i->second.now, list())) return m;
        return findModel (place, list());
    }

    bool Service::offered (const Model& m, For what) const
    {
        const auto s = settings();
        const auto e = s.exam.find (m.id);
        return e == s.exam.end() || e->second.sha256 != m.sha256 || e->second.anyway || (what == For::session ? e->second.desk : e->second.world);
    }

    const Model* Service::pick (bool longer, For what, const std::function<Place (const Model&)>& where) const
    {
        if (const auto only = examined(); only.isNotEmpty()) return findModel (only, list());
        auto id = settings().model;
        if (id == "auto" || longer)
        {
            if (id == "auto") id = "quick";
            if (const auto* deep = standing (Role::deep); deep != nullptr && offered (*deep, what))
                if (const auto place = where (*deep); place.usable())
                {
                    const auto loaded = loadedModel();
                    auto memory = hooks.memory ? hooks.memory() : MemoryNow();
                    if (const auto* l = findModel (loaded, list())) memory.available += l->bytes + l->workingBytes;      // it goes before the other comes
                    const bool fit = loaded == deep->id || fits (*deep, memory).ok;
                    const bool plays = hooks.rolling && hooks.rolling();
                    const bool slow = loaded != deep->id && hooks.drive && hooks.drive (place.file).kind == DriveKind::spinning;
                    if (fit && ! plays && (longer || ! slow)) return deep;
                }
        }
        const auto* m = id == "quick" ? standing (Role::quick) : id == "deep" ? standing (Role::deep) : findModel (id, list());
        if (m == nullptr) m = standing (Role::quick);
        if (m == nullptr) return list().empty() ? nullptr : &list().front();
        if (! where (*m).usable())
            for (auto& other : list())                                // the second candidate for the same place, when only that one is here
                if (other.role == m->role && other.id != m->id && where (other).usable()) return &other;
        if (! offered (*m, what))                                    // below the exam's marks: the other one, when that is here and passed
            for (auto& other : list())
                if (other.role != Role::search && other.id != m->id && offered (other, what) && where (other).usable()) return &other;
        return m;
    }

    //==============================================================================
    juce::File Service::folder() const
    {
        const auto s = settings();
        if (s.folder != juce::File()) return s.folder;
        // none chosen: a drive that holds the app and the models both needs no choosing
        if (hooks.app == juce::File()) return {};
        const auto drive = hooks.drive (hooks.app);
        juce::Array<juce::File> places { hooks.app.getParentDirectory(), hooks.app.getParentDirectory().getChildFile ("Tonkori LLM") };
        if (drive.external && drive.volume.isNotEmpty()) { places.add (juce::File (drive.volume)); places.add (juce::File (drive.volume).getChildFile ("Tonkori LLM")); }
        for (auto& p : places)
            for (auto& m : list())
                for (auto& f : { p.getChildFile (m.file), p.getChildFile ("models").getChildFile (m.file) })
                    if (f.getSize() == m.bytes) return p;
        return {};
    }
    bool Service::folderWasFound() const { return settings().folder == juce::File() && folder() != juce::File(); }

    Service::Mark Service::markOf (const juce::File& f, const Model& m) const
    {
        const juce::ScopedLock sl (lock);
        const auto all = juce::JSON::parse (props.getValue ("tkLlmChecked"));
        const auto r = all.getProperty (juce::Identifier (juce::String ("f") + juce::String::toHexString (f.getFullPathName().hashCode64())), {});
        // the same file, not touched since: its size, its time and the hash it was held to are all as they were
        if (! r.isObject() || (juce::int64) r["bytes"] != f.getSize() || (juce::int64) r["time"] != f.getLastModificationTime().toMilliseconds() || r["sha256"].toString() != m.sha256) return Mark::none;
        return (bool) r["good"] ? Mark::good : Mark::bad;
    }
    void Service::mark (const juce::File& f, const Model& m, bool good)
    {
        const juce::ScopedLock sl (lock);
        auto all = juce::JSON::parse (props.getValue ("tkLlmChecked"));
        if (! all.isObject()) all = juce::var (new juce::DynamicObject());
        auto* r = new juce::DynamicObject();
        r->setProperty ("bytes", f.getSize()); r->setProperty ("time", f.getLastModificationTime().toMilliseconds()); r->setProperty ("sha256", m.sha256); r->setProperty ("good", good);
        all.getDynamicObject()->setProperty (juce::Identifier (juce::String ("f") + juce::String::toHexString (f.getFullPathName().hashCode64())), juce::var (r));
        props.setValue ("tkLlmChecked", juce::JSON::toString (all, true));
    }

    Place Service::look (const Model& m) const
    {
        Place p;
        // the copy on this Mac first: it answers with the drive away too
        if (const auto copy = copyOf (m); hooks.localFolder != juce::File() && copy.getSize() == m.bytes)
            if (const auto k = markOf (copy, m); k != Mark::bad)
                return { k == Mark::good ? Place::Kind::ready : Place::Kind::unchecked, copy, true, "On this Mac" };

        const auto where = folder();
        if (where == juce::File())
        {
            p.words = "Tonkori LLM has no folder yet: Settings > AI > Folder" + juce::String::fromUTF8 ("\xe2\x80\xa6") + " (the drive with its model files).";
            return p;
        }
        if (! where.isDirectory())
        {
            p.kind = Place::Kind::away;
            p.words = "The drive with Tonkori LLM's folder is not connected (" + where.getFullPathName() + "). Connect it and ask again.";
            return p;
        }
        for (auto& f : { where.getChildFile ("models").getChildFile (m.file), where.getChildFile (m.file) })
        {
            if (! f.existsAsFile()) continue;
            p.file = f;
            const auto size = f.getSize();
            if (size != m.bytes)
            {
                p.kind = Place::Kind::unfinished;
                p.words = size < m.bytes ? m.name + "'s file is " + gigabytes (size) + " of " + gigabytes (m.bytes) + ": its download did not finish. Download it again (Settings > AI)."
                                         : m.name + "'s file is larger than it should be: it is not the file Tonkori knows. Download it again (Settings > AI).";
                continue;
            }
            const auto k = markOf (f, m);
            p.kind = k == Mark::good ? Place::Kind::ready : k == Mark::bad ? Place::Kind::damaged : Place::Kind::unchecked;
            p.words = k == Mark::bad ? m.name + "'s file is damaged: its SHA-256 is not the one it should have. Delete it and download it again (Settings > AI)."
                    : k == Mark::good ? juce::String ("On the drive, checked") : juce::String ("On the drive; checked the first time it is used");
            if (p.usable()) return p;
        }
        if (p.file == juce::File())
        {
            p.kind = Place::Kind::missing;
            p.words = m.name + "'s file is not in " + where.getFullPathName() + ". Download it, then Settings > AI > I have the file" + juce::String::fromUTF8 ("\xe2\x80\xa6");
        }
        return p;
    }

    Service::Seen Service::seen()
    {
        askedAt = juce::Time::getMillisecondCounter();
        if (keeper == nullptr) { lookedAt = 0; look(); }             // nobody looks for us (the tests)
        const juce::ScopedLock sl (lock);
        return lastSeen;
    }

    void Service::lookAgain()
    {
        askedAt = juce::Time::getMillisecondCounter();
        lookedAt = 0;
        if (keeper != nullptr) keeper->notify();
    }

    void Service::look()
    {
        const auto t = juce::Time::getMillisecondCounter();
        if (lookedAt != 0 && t - lookedAt < 500) return;
        lookedAt = t;
        Seen s;
        s.looked = true;
        s.folder = folder();
        s.found = settings().folder == juce::File() && s.folder != juce::File();
        s.connected = s.folder.isDirectory();
        for (auto& m : list())
        {
            s.places[m.id] = look (m);
            double fraction = -1.0;
            const auto words = copyWords (m, fraction);
            s.copies[m.id] = { words, fraction };
        }
        if (const auto* m = pick (false, For::session, [&s] (const Model& x) { return s.places[x.id]; })) { s.answers = m->name; s.setUp = s.places[m->id].usable(); }
        s.loaded = isLoaded() ? loadedModel() : juce::String();
        const juce::ScopedLock sl (lock);
        s.facts = facts;
        lastSeen = std::move (s);
    }

    bool Service::isSetUp() const { const auto* m = chosen(); return m != nullptr && look (*m).usable(); }

    //==============================================================================
    bool Service::mustWait (const DriveFacts& d) const
    {
        if (! hooks.rolling || ! hooks.rolling() || d.device.isEmpty()) return false;
        if (hooks.sessionAudio) if (const auto a = hooks.sessionAudio(); a != juce::File() && hooks.drive (a).device == d.device) return true;
        // the app's own drive, when that is not the Mac's: code it has yet to read comes from there too
        return hooks.app != juce::File() && d.external && hooks.drive (hooks.app).device == d.device;
    }

    Service::Pass Service::readThrough (const juce::File& f, bool hash, juce::OutputStream* copyTo, const Cancelled& cancelled, const std::function<void (juce::int64)>& progress, const Say& waiting) const
    {
        Pass p;
        const auto drive = hooks.drive (f);
        auto in = hooks.open (f);
        if (in == nullptr) { p.problem = f.getFileName() + " could not be opened."; return p; }
        constexpr int block = 4 << 20;
        juce::HeapBlock<char> data (block);
        Sha256 sum;
        auto stopped = [&] { return closing.load() || (cancelled && cancelled()); };
        juce::uint32 lookedAt = 0;
        for (;;)
        {
            if (stopped()) { p.problem = "Stopped."; return p; }
            // while the session plays from this drive, nothing is read from it (looked at four times a second: asking a drive about itself is not free)
            if (const auto t = juce::Time::getMillisecondCounter(); t - lookedAt > 250 || lookedAt == 0)
            {
                while (mustWait (drive))
                {
                    if (waiting) waiting ("Waiting: the session is playing from the drive Tonkori LLM is on. It loads when you stop.", -1.0);
                    if (stopped()) { p.problem = "Stopped."; return p; }
                    juce::Thread::sleep (50);
                }
                lookedAt = juce::Time::getMillisecondCounter();
            }
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const int n = in->read (data.getData(), block);
            p.seconds += (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            if (n <= 0) break;
            if (hash) sum.add (data.getData(), (size_t) n);
            if (copyTo != nullptr && ! copyTo->write (data.getData(), (size_t) n)) { p.problem = "The disk would not take it."; return p; }
            p.bytes += n;
            if (progress) progress (p.bytes);
        }
        if (hash) p.sha256 = sum.finish();
        return p;
    }

    //==============================================================================
    // the searches are written in a place of their own (Local::askInForm), with this much room beside the conversation's
    static constexpr int searchesRoom = 2048;

    juce::StringArray Service::engineArguments (const Model& m, const juce::File& f, bool readOnce) const
    {
        const auto s = settings();
        const auto threads = juce::String (s.threads > 0 ? s.threads : defaultThreads());
        juce::StringArray a = hooks.firstArguments;
        if (m.role == Role::search)                                  // short texts, several at once; no conversation to keep
        {
            a.addArray ({ "--purpose", "search", "--model", f.getFullPathName(), "--alias", "tonkori-search", "--ctx-size", juce::String (m.context), "--parallel", "4" });
            a.addArray ({ "--threads", threads, "--threads-batch", threads, "--threads-http", "2", "--prio", "-1", "--n-gpu-layers", "999" });
            a.addArray ({ "--batch-size", "4096", "--ubatch-size", "4096", "--cache-ram", "0", "--sse-ping-interval", "-1", "--verbosity", "4", "--load-mode", readOnce ? "mmap+mlock" : "mmap" });
            return a;
        }
        a.addArray ({ "--model", f.getFullPathName(), "--alias", "tonkori-llm", "--ctx-size", juce::String (m.context + searchesRoom), "--parallel", "2" });
        a.addArray ({ "--threads", threads, "--threads-batch", threads, "--threads-http", "4", "--prio", "-1" });
        a.addArray ({ "--n-gpu-layers", "999", "--batch-size", "1024", "--ubatch-size", "512", "--cache-ram", "512", "--sse-ping-interval", "-1", "--verbosity", "4" });      // no pings: silence must be silence
        if (beginnings().createDirectory()) a.addArray ({ "--slot-save-path", beginnings().getFullPathName() });
        // from a drive: held in memory once read, so that nothing goes back to that drive while the session plays from it
        a.addArray ({ "--load-mode", readOnce ? "mmap+mlock" : "mmap" });
        if (m.thinking == "low") a.addArray ({ "--reasoning", "on", "--reasoning-effort", "low", "--reasoning-budget", "2048" });
        else                     a.addArray ({ "--reasoning", "off" });
        return a;
    }

    juce::String Service::start (const Model& m, const juce::File& f, bool readOnce, const Cancelled& cancelled, const Say& say)
    {
        if (say) say ("Starting " + m.name, -1.0);
        if (const auto why = process.start (hooks.program, engineArguments (m, f, readOnce)); why.isNotEmpty()) return m.name + " could not start: " + why;
        const auto t0 = juce::Time::getMillisecondCounter();
        for (;;)
        {
            if (closing || (cancelled && cancelled())) { process.stop(); return "Stopped."; }
            if (! process.isRunning()) return m.name + " could not start: it " + process.howItEnded() + ". " + process.lastLine();
            ExchangeOptions o;
            o.silentMs = 5000;
            o.cancelled = [&] { return closing.load() || (cancelled && cancelled()); };
            if (exchange (process.socketFile(), "GET", "/health", {}, o).status == 200) return {};
            if (juce::Time::getMillisecondCounter() - t0 > (juce::uint32) hooks.readyMs) { process.stop(); return m.name + " could not start: it was still loading after " + juce::String (hooks.readyMs / 60000) + " minutes."; }
            juce::Thread::sleep (40);
        }
    }

    juce::String Service::load (const Model& m, const Cancelled& cancelled, const Say& say)
    {
        while (! loading.tryEnter())                                 // someone else's load or unload: waited for, listening for Stop
        {
            if (closing || (cancelled && cancelled())) return "Stopped.";
            juce::Thread::sleep (20);
        }
        const juce::ScopedLock ll (loading);
        loading.exit();                                              // held by the scoped lock now
        if (closing) return "Stopped.";
        touch();
        if (process.isRunning() && loadedModel() == m.id) return {};
        unload();                                                    // one model at a time

        juce::String thrownAway;
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            const auto place = look (m);
            if (! place.usable()) return thrownAway + place.words;
            if (const auto fit = fits (m, hooks.memory()); ! fit.ok) return fit.words;

            // read through once: the system then holds it, so the engine finds it in memory, and Tonkori knows how far it is,
            // can stop, can wait for the session, and (the first time) checks every byte
            const bool first = place.kind == Place::Kind::unchecked;
            const auto drive = hooks.drive (place.file);
            const auto began = juce::Time::getMillisecondCounterHiRes();
            const auto pass = readThrough (place.file, first, nullptr, cancelled, [&] (juce::int64 n)
            {
                if (say) say ((first ? "Checking and loading " : "Loading ") + m.name + ": " + gigabytes (n) + " of " + gigabytes (m.bytes), (double) n / (double) m.bytes);
            }, say);
            if (pass.problem == "Stopped.") return pass.problem;

            auto damaged = [&]
            {
                mark (place.file, m, false);
                if (place.onThisMac)
                {
                    place.file.deleteFile();
                    thrownAway = "The copy on this Mac was damaged and was thrown away. ";
                    if (say) say (thrownAway + "Using the drive's file.", -1.0);
                    return true;                                     // once more, from the drive
                }
                return false;
            };
            if (pass.problem.isNotEmpty() || pass.bytes != m.bytes || (first && pass.sha256 != m.sha256))
            {
                // a drive that could not be read to the end is not a damaged file
                if (! place.onThisMac && pass.problem.isNotEmpty()) return pass.problem;
                if (! place.onThisMac && pass.bytes != m.bytes) return m.name + "'s file could not be read to its end (" + gigabytes (pass.bytes) + " of " + gigabytes (m.bytes) + "): look at the drive.";
                if (damaged()) continue;
                return look (m).words;
            }
            if (first) { mark (place.file, m, true); writeLicence (m); }

            const bool slow = ! place.onThisMac && (drive.kind == DriveKind::spinning || (drive.external && drive.kind == DriveKind::unknown && pass.mbs() < slowDriveMBs));
            const auto why = start (m, place.file, drive.external && ! place.onThisMac, cancelled, say);
            if (why == "Stopped.") return why;
            if (why.isNotEmpty())
            {
                // a copy that was good once can go bad where it lies: every byte again, before the model itself is blamed
                if (place.onThisMac && ! first)
                {
                    const auto again = readThrough (place.file, true, nullptr, cancelled, {}, say);
                    if (again.problem == "Stopped.") return again.problem;
                    if (again.sha256 != m.sha256 && damaged()) continue;
                }
                return why;
            }
            {
                const juce::ScopedLock sl (lock);
                facts = factsFromLog (process.log());
                facts.model = m.id; facts.file = place.file; facts.drive = drive; facts.onThisMac = place.onThisMac;
                facts.readMBs = pass.mbs();
                facts.loadSeconds = (juce::Time::getMillisecondCounterHiRes() - began) / 1000.0;
                loadedId = m.id;
                loadedOnce = slow;
                ++loads;
                whyUnloaded = {};
            }
            touch();
            wantCopies();
            return {};
        }
        return thrownAway + look (m).words;
    }

    bool Service::isLoaded() { return process.isRunning() && loadedModel().isNotEmpty(); }

    void Service::unload()
    {
        const juce::ScopedLock ll (loading);
        process.stop();
        const juce::ScopedLock sl (lock);
        loadedId = {};
        loadedOnce = false;
    }

    void Service::tick()
    {
        if (closing || answering.load() > 0) return;
        const juce::ScopedTryLock ll (loading);
        if (! ll.isLocked()) return;                                 // loading: not idle
        const auto id = loadedModel();
        if (id.isEmpty()) return;
        if (! process.isRunning()) { unload(); const juce::ScopedLock sl (lock); whyUnloaded = "ended"; return; }
        const auto idle = now() - lastUsed.load();
        const auto minutes = settings().idleMinutes;
        bool once = false;
        { const juce::ScopedLock sl (lock); once = loadedOnce; }
        juce::String why;
        if (minutes > 0 && ! once && idle > (juce::uint32) minutes * 60000u) why = "idle";       // from a slow drive it stays: loading it again costs minutes
        else if (hooks.memory().available < memoryTheSessionNeeds) why = "memory";
        if (why.isEmpty()) return;
        unload();
        const juce::ScopedLock sl (lock);
        whyUnloaded = why;
    }

    bool Service::waitForTake (const Cancelled& cancelled, const Say& say) const
    {
        while (hooks.recording && hooks.recording() && settings().waitForTake)
        {
            if (say) say ("Waiting for the take to end", -1.0);
            if (closing || (cancelled && cancelled())) return false;
            juce::Thread::sleep (50);
        }
        return ! closing;
    }

    //==============================================================================
    void Service::writeLicence (const Model& m) const
    {
        const auto where = folder();
        if (! where.isDirectory()) return;
        const auto to = where.getChildFile ("licences").getChildFile (juce::File::createLegalFileName (m.weights + ".txt"));
        if (to.existsAsFile() || ! to.getParentDirectory().createDirectory()) return;
        to.replaceWithText (m.name + "\n\nThe weights are " + m.weights + ", by " + m.maker + " (" + m.page + "), under the licence below (" + m.licence + ").\n"
                              + "The file " + m.file + " is a conversion of them, from " + m.link + "\nSHA-256 " + m.sha256 + "\n\n"
                              + juce::String::fromUTF8 (TonkoriLlmData::Apache2_0_txt, TonkoriLlmData::Apache2_0_txtSize), false, false, "\n");
    }

    juce::String Service::accept (const juce::File& f, const Cancelled& cancelled, const Say& say, juce::String* accepted)
    {
        const Model* m = nullptr;
        const auto size = f.getSize();
        for (auto& k : list()) if (k.role != Role::ci && k.bytes == size) m = &k;
        if (m == nullptr)
        {
            for (auto& k : list()) if (k.file == f.getFileName() && size < k.bytes) return "That is " + k.name + "'s file, but only " + gigabytes (size) + " of " + gigabytes (k.bytes) + ": the download did not finish.";
            return "That is not a file Tonkori LLM knows (" + f.getFileName() + ", " + gigabytes (size) + ").";
        }
        const auto where = folder();
        if (where == juce::File()) return "Choose Tonkori LLM's folder first.";
        if (! where.isDirectory()) return "The drive with Tonkori LLM's folder is not connected (" + where.getFullPathName() + ").";
        const bool already = f.isAChildOf (where) && (f.getParentDirectory() == where || f.getParentDirectory() == where.getChildFile ("models"));
        const auto to = already ? f : where.getChildFile ("models").getChildFile (m->file);
        const bool sameDrive = hooks.drive (f).device == hooks.drive (where).device;
        if (! already && ! sameDrive && hooks.freeBytes (where) < m->bytes + 1000000000) return "There is not enough room for it on the drive: it needs " + gigabytes (m->bytes) + ".";

        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        std::unique_ptr<juce::FileOutputStream> out;
        if (! already && ! sameDrive)
        {
            to.getParentDirectory().createDirectory();
            part.deleteFile();
            out = std::make_unique<juce::FileOutputStream> (part);
            if (! out->openedOk()) return "The drive would not take the file (" + to.getParentDirectory().getFullPathName() + ").";
        }
        const auto pass = readThrough (f, true, out.get(), cancelled, [&] (juce::int64 n)
        {
            if (say) say ((out != nullptr ? "Copying and checking " : "Checking ") + m->name + ": " + gigabytes (n) + " of " + gigabytes (m->bytes), (double) n / (double) m->bytes);
        }, say);
        if (out != nullptr) { out->flush(); out = nullptr; }
        if (pass.problem.isNotEmpty()) { part.deleteFile(); return pass.problem; }
        if (pass.sha256 != m->sha256)
        {
            part.deleteFile();
            if (already) mark (f, *m, false);
            return "That file has " + m->name + "'s size but not its SHA-256: it is damaged, or another file. Nothing was kept.";
        }
        if (! already)
        {
            to.getParentDirectory().createDirectory();
            const bool moved = sameDrive ? f.moveFileTo (to) : (to.deleteFile() && part.moveFileTo (to));
            if (! moved) { part.deleteFile(); return "The file could not be put in " + to.getParentDirectory().getFullPathName() + "."; }
        }
        mark (to, *m, true);
        writeLicence (*m);
        wantCopies();
        if (accepted != nullptr) *accepted = m->id;
        return {};
    }

    juce::String Service::download (const Model& m, const Cancelled& cancelled, const Say& say)
    {
        const auto where = folder();
        if (where == juce::File()) return "Choose Tonkori LLM's folder first.";
        if (! where.isDirectory()) return "The drive with Tonkori LLM's folder is not connected (" + where.getFullPathName() + ").";
        net::Wanted w;
        w.what = net::What::llmModel;
        w.addresses = { m.link };
        w.to = where.getChildFile ("models").getChildFile (m.file);
        w.bytes = m.bytes;
        w.sha256 = m.sha256;
        const auto have = net::partOf (w.to).getSize();
        if (hooks.freeBytes (where) < m.bytes - have + 1000000000) return "There is not enough room for it on the drive: it needs " + gigabytes (m.bytes - have) + " more.";
        const auto why = net::fetch (w, [&] (const net::Progress& p)
        {
            if (say)
            {
                const auto left = net::timeWords (p.secondsLeft);
                say ((p.checking ? "Checking " : "Downloading ") + m.name + ": " + gigabytes (p.done) + " of " + gigabytes (m.bytes) + (left.isNotEmpty() ? ", " + left + " left" : juce::String()), (double) p.done / (double) m.bytes);
            }
            return ! closing.load() && ! (cancelled && cancelled());
        });
        if (why.isNotEmpty()) return why == "cancelled" ? why : m.name + " was not downloaded: " + why;
        mark (w.to, m, true);
        writeLicence (m);
        wantCopies();
        return {};
    }

    //==============================================================================
    void Service::setCopy (const Model& m, const juce::String& words, double fraction) { const juce::ScopedLock sl (lock); copies[m.id] = { words, fraction }; }

    juce::String Service::copyWords (const Model& m, double& fraction) const
    {
        fraction = -1.0;
        if (copyOf (m).getSize() == m.bytes && markOf (copyOf (m), m) == Mark::good) return "On this Mac (" + gigabytes (m.bytes) + ")";
        const juce::ScopedLock sl (lock);
        if (auto it = copies.find (m.id); it != copies.end()) { fraction = it->second.second; return it->second.first; }
        return {};
    }

    juce::String Service::copyNow (const Model& m, const Cancelled& cancelled)
    {
        auto s = settings();
        if (! s.keepCopy[m.id]) return "No copy is wanted.";
        const auto copy = copyOf (m);
        if (copy.getSize() == m.bytes && markOf (copy, m) == Mark::good) return {};
        const auto where = folder();
        juce::File from;
        for (auto& f : { where.getChildFile ("models").getChildFile (m.file), where.getChildFile (m.file) })
            if (where != juce::File() && f.getSize() == m.bytes && markOf (f, m) != Mark::bad) { from = f; break; }
        if (from == juce::File()) return "Its file is not on the drive.";
        if (hooks.drive (from).device == hooks.drive (hooks.localFolder).device) return "Its file is on this Mac's own disk already.";
        const auto left = hooks.freeBytes (hooks.localFolder) - m.bytes;
        if (left < roomLeftAfterCopy)
        {
            const auto why = "No copy: it would leave " + gigabytes (juce::jmax ((juce::int64) 0, left)) + " free on this Mac, and Tonkori leaves 20 GB at least.";
            setCopy (m, why, -1.0);
            return why;
        }
        hooks.localFolder.createDirectory();
        const auto part = copy.getSiblingFile (m.file + ".part");
        part.deleteFile();
        Pass pass;
        {
            juce::FileOutputStream out (part);
            if (! out.openedOk()) return "This Mac would not take the copy (" + hooks.localFolder.getFullPathName() + ").";
            pass = readThrough (from, true, &out, cancelled, [&] (juce::int64 n) { setCopy (m, "Copying: " + gigabytes (n) + " of " + gigabytes (m.bytes), (double) n / (double) m.bytes); },
                                [&] (const juce::String& line, double) { setCopy (m, line, -1.0); });
            out.flush();
            if (out.getStatus().failed()) pass.problem = "This Mac's disk would not take it.";
        }
        const bool good = pass.problem.isEmpty() && pass.sha256 == m.sha256 && part.getSize() == m.bytes;
        if (! good || ! copy.deleteFile() || ! part.moveFileTo (copy))
        {
            part.deleteFile();
            if (pass.problem.isEmpty() && pass.sha256 != m.sha256) { mark (from, m, false); pass.problem = "The drive's file is damaged: no copy was kept."; }
            const auto why = pass.problem.isEmpty() ? juce::String ("The copy could not be put in place.") : pass.problem;
            setCopy (m, why == "Stopped." ? juce::String() : why, -1.0);
            return why;
        }
        mark (copy, m, true);
        mark (from, m, true);
        setCopy (m, {}, -1.0);
        return {};
    }

    void Service::removeCopy (const Model& m)
    {
        bool using_ = false;
        { const juce::ScopedLock sl (lock); using_ = loadedId == m.id && facts.onThisMac; }
        if (using_) unload();
        copyOf (m).deleteFile();
        copyOf (m).getSiblingFile (m.file + ".part").deleteFile();
        setCopy (m, {}, -1.0);
    }

    void Service::Keeper::run()
    {
        while (! threadShouldExit())
        {
            wait (service.hooks.tickMs);
            if (threadShouldExit()) return;
            service.tick();
            auto look = [this] { if (juce::Time::getMillisecondCounter() - service.askedAt.load() < 5000) service.look(); };     // only while a window asks
            look();
            if (! service.copiesWanted.exchange (false) || ! service.hooks.makesCopies) continue;
            // never beside an answer, a load or a session that plays: a copy can always wait
            auto busy = [this] { return service.answering.load() > 0 || (service.hooks.rolling && service.hooks.rolling()); };
            for (auto& m : service.list())
            {
                if (m.role == Role::ci) continue;
                if (! service.settings().keepCopy[m.id]) continue;
                while (busy()) { if (wait (500) || threadShouldExit()) { if (threadShouldExit()) return; } service.tick(); look(); }
                service.copyNow (m, [this, &m, &look] { look(); return threadShouldExit() || ! service.settings().keepCopy[m.id]; });
                if (threadShouldExit()) return;
            }
        }
    }
}

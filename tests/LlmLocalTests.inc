// Included by EngineSelfTest.cpp after LlmHelperTests.inc: group 215 (Tonkori LLM, stage 1: answers in Local, the folder
// and the models, the session first, Check This Mac; docs/prompts/TONKORI-LLM.md, items 3 to 6). Written before the code:
//   - a general question sends no session data and calls no session tool, and its answer is marked; one about the session
//     reads it, and is not; with no session open it still answers. Nothing said in Local is ever in what Claude is sent
//   - the drive: a stand-in slow one (a throttled reader). The copy on this Mac is used when it is there; a damaged one is
//     thrown away and the drive's file used; a cancelled load leaves nothing loaded; the room check refuses at the limit
//   - memory: a model that does not fit is refused with the two numbers
//   - a question asked while recording waits for the take; nothing is read from the drive a session plays from

#include "llm/LlmCheck.h"

namespace llmtest
{
    /** A drive that gives so many megabytes a second (the G-DRIVE's own figure is 130; these are smaller files). */
    struct Throttled : juce::InputStream
    {
        Throttled (const juce::File& f, double mbs, std::atomic<juce::int64>* counted) : in (f), rate (mbs), total (counted) {}
        juce::int64 getTotalLength() override { return in.getTotalLength(); }
        bool isExhausted() override { return in.isExhausted(); }
        juce::int64 getPosition() override { return in.getPosition(); }
        bool setPosition (juce::int64 p) override { return in.setPosition (p); }
        int read (void* d, int n) override
        {
            const int got = in.read (d, juce::jmin (n, 32768));
            if (got > 0) { if (rate > 0) juce::Thread::sleep (juce::jmax (1, (int) (got / (rate * 1000.0)))); if (total != nullptr) *total += got; }
            return got;
        }
        juce::FileInputStream in;
        double rate;
        std::atomic<juce::int64>* total;
    };

    inline llm::DriveFacts drive (const char* device, const juce::File& volume, llm::DriveKind kind, bool external)
    {
        llm::DriveFacts d;
        d.device = device; d.volume = volume.getFullPathName(); d.kind = kind; d.external = external; d.format = kind == llm::DriveKind::spinning ? "Mac OS Extended" : "APFS";
        return d;
    }

    //==============================================================================
    inline void localTests (const juce::File& dir)
    {
        // ===== a general question; one about the session; none open
        {
            Rig r (dir, "local");
            r.put (r.list[0], r.folder);
            r.play ({ words ({ "Bolero, in 1928." }), toolCall ("track_detail", "{\"track\"", ":3}"), words ({ "It is at -3.5 dB." }), words ({ "Four horns." }) });
            r.make();
            juce::StringArray ran;
            auto t = r.talk ({ readTool ("track_detail", ran) });
            const auto general = t->ask ("Which piece is it, and when?");
            const auto first = juce::JSON::parse (r.requests()[0]);
            check (general.problem.isEmpty() && ran.isEmpty() && ! r.requests()[0].contains ("Lead Vocal") && ! r.requests()[0].contains ("-3.5"),
                   "Local: a general question sends nothing of the session and calls no session tool " + general.problem);
            check (general.notChecked() && juce::String (llm::notChecked) == "from memory, not checked", "Local: and its answer is marked \"" + juce::String (llm::notChecked) + "\"");
            const auto system = first["system"].toString();
            check (system.contains ("any subject") && system.contains ("Use a tool only when the question is about this session") && system.contains ("language the question is asked in")
                   && system.contains ("Never make up") && ! system.containsIgnoreCase ("claude") && system != juce::String (ai::systemPrompt()), "Local: its instructions are its own");
            check (first["tools"].size() == 1, "Local: with a session open, the tools that read go with the question");

            const auto session = t->ask ("How loud is track 3?");
            check (session.problem.isEmpty() && ran.size() == 1 && session.fromSession && ! session.notChecked(), "Local: one about the session reads it, and carries no mark (" + ran.joinIntoString (",") + ") " + session.problem);

            bool open = false;
            auto none = r.talk ({ readTool ("track_detail", ran) }, [&open] { return open; });
            const auto alone = none->ask ("How many horns?");
            const auto last = juce::JSON::parse (r.requests()[r.requests().size() - 1]);
            check (alone.problem.isEmpty() && alone.notChecked() && ran.size() == 1 && last["tools"].isVoid() && last["system"].toString().contains ("No session is open"),
                   "Local: with no session open it still answers, and is handed no tools " + alone.problem);
        }

        // ===== a model that thinks first has room for both: its thinking is held to half of what it may write
        {
            Rig r (dir, "thinks");
            r.list[0].thinking = "low";
            r.put (r.list[0], r.folder);
            r.play ({ words ({ "Yes." }), words ({ "No." }) });
            auto& s = r.make();
            const auto args = s.engineArguments (r.list[0], {}, false);
            auto t = r.talk();
            t->ask ("Is it?");
            const auto body = juce::JSON::parse (r.requests()[0]);
            check (args[args.indexOf ("--reasoning") + 1] == "on" && args[args.indexOf ("--reasoning-effort") + 1] == "low" && args[args.indexOf ("--reasoning-budget") + 1].getIntValue() * 2 <= (int) body["max_tokens"]
                   && (bool) body["chat_template_kwargs"]["enable_thinking"] && (int) body["max_tokens"] < r.list[0].context / 2, "Local: a model that thinks first thinks little, and has as much room again for its answer");
        }

        // ===== it changes nothing: a tool that changes or removes is not even known to it
        {
            Rig r (dir, "readonly");
            r.put (r.list[0], r.folder);
            r.play ({ toolCall ("set_fader", "{\"track\"", ":1}"), words ({ "I cannot." }) });
            r.make();
            juce::StringArray ran;
            auto change = readTool ("set_fader", ran); change.kind = ai::Tool::Kind::changes;
            auto remove = readTool ("delete_track", ran); remove.kind = ai::Tool::Kind::removes;
            auto t = r.talk ({ readTool ("track_detail", ran), change, remove });
            const auto o = t->ask ("Bring track 1 down");
            check (o.problem.isEmpty() && ran.isEmpty() && ! r.requests()[0].contains ("set_fader") && ! r.requests()[0].contains ("delete_track") && r.requests()[1].contains ("there is no tool called set_fader"),
                   "Local: it is handed no tool that changes or removes, and one it makes up does nothing " + o.problem);
            check (o.notChecked(), "Local: an answer whose only tool did not run is marked");
        }

        // ===== nothing said in Local goes to Claude, and it is kept in a file of its own
        {
            const auto song = dir.getChildFile ("Song.tki");
            check (llm::Local::conversationFileFor (song).getFileName() == "Song.assistant-local.json" && llm::Local::conversationFileFor (song) != ai::conversationFileFor (song)
                   && llm::Local::conversationFileFor ({}) == juce::File(), "Local: its conversation is kept beside the session in a file of its own (Song.assistant-local.json)");
        }

        // ===== the folder and its files, each state said with what to do
        {
            Rig r (dir, "folder");
            auto& s = r.make();
            const auto quick = r.list[0];
            check (s.look (quick).kind == llm::Place::Kind::missing && s.look (quick).words.contains ("I have the file") && ! s.isSetUp(), "Models: an empty folder says which file is missing and what to do (" + s.look (quick).words + ")");
            r.put (quick, r.folder);
            check (s.look (quick).usable() && s.isSetUp(), "Models: a file at the top of the drive is found");
            r.folder.getChildFile (quick.file).deleteFile();
            r.put (quick, r.folder.getChildFile ("models"));
            check (s.look (quick).usable() && s.look (quick).file.getParentDirectory().getFileName() == "models", "Models: and one in its models folder");
            r.folder.getChildFile ("models").getChildFile (quick.file).replaceWithData (Rig::contents (quick).getData(), 200000);
            const auto part = s.look (quick);
            check (part.kind == llm::Place::Kind::unfinished && part.words.contains ("did not finish"), "Models: half a file is said to be half a file (" + part.words + ")");
            r.folder.getChildFile ("models").deleteRecursively();
            s.change ([&] (llm::Settings& x) { x.folder = r.dir.getChildFile ("Not Connected"); });
            check (s.look (quick).kind == llm::Place::Kind::away && s.look (quick).words.contains ("not connected"), "Models: a drive that is away is said to be (" + s.look (quick).words + ")");
            s.change ([&] (llm::Settings& x) { x.folder = juce::File(); });
            check (s.look (quick).kind == llm::Place::Kind::noFolder && s.look (quick).words.contains ("Settings > AI"), "Models: no folder yet, and where to choose one (" + s.look (quick).words + ")");
            auto t = r.talk();
            const auto o = t->ask ("Hello?");
            check (o.problem == s.look (quick).words && r.startsMade() == 0 && ! o.answered, "Models: asked with no model, the Assistant says the same, and nothing is started");
        }

        // ===== the windows never ask the drive: they are shown what the service last saw from its own thread
        {
            Rig r (dir, "seen");
            r.put (r.list[0], r.folder);
            auto& made = r.make();
            const auto now = made.seen();
            check (now.looked && now.setUp && now.connected && now.answers == "Tonkori LLM, Quick" && now.places.at ("quick").usable() && ! now.places.at ("deep").usable() && now.loaded.isEmpty(),
                   "Models: what the windows show is what is there");
            // a drive that takes 600 ms to answer anything about itself, and the service's own thread looking
            llm::Hooks h = made.given();
            h.tickMs = 50;
            h.app = r.folder.getChildFile ("Tonkori DAW.app");
            r.service = nullptr;
            llm::saveSettings (*r.props, [] { llm::Settings s; s.keepCopy["quick"] = false; return s; }());
            h.drive = [&r] (const juce::File&) { juce::Thread::sleep (600); return drive ("disk9", r.folder, llm::DriveKind::spinning, true); };
            llm::Service slow (*r.props, h, r.list);
            double worst = 0; bool there = false;
            for (int i = 0; i < 60 && ! there; ++i)
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                there = slow.seen().setUp;
                worst = juce::jmax (worst, juce::Time::getMillisecondCounterHiRes() - t0);
                juce::Thread::sleep (50);
            }
            check (there && worst < 100.0, "Models: with a drive that takes 600 ms to answer, a window waits " + juce::String (worst, 1) + " ms at most, and is told when it is known");
        }

        // ===== the app on the same drive as its models: nothing to choose
        {
            Rig r (dir, "beside");
            r.put (r.list[0], r.folder);
            llm::saveSettings (*r.props, [] { llm::Settings s; s.keepCopy["quick"] = false; return s; }());
            llm::Hooks h;
            h.app = r.folder.getChildFile ("Tonkori DAW.app");
            h.app.createDirectory();
            h.localFolder = r.local; h.tickMs = 0;
            h.drive = [&r] (const juce::File&) { return drive ("disk9", r.folder, llm::DriveKind::spinning, true); };
            llm::Service s (*r.props, h, r.list);
            check (s.folder() == r.folder && s.folderWasFound() && s.isSetUp(), "Models: run from the drive that holds them, Tonkori finds them itself");
            s.change ([&] (llm::Settings& x) { x.folder = r.local; });
            check (s.folder() == r.local && ! s.folderWasFound(), "Models: a folder chosen comes before one found");
        }

        // ===== damaged: the right size, the wrong bytes
        {
            Rig r (dir, "damaged");
            const auto quick = r.list[0];
            auto bad = Rig::contents (quick);
            bad[1234] = (char) (bad[1234] ^ 1);                           // one bit
            r.folder.getChildFile (quick.file).replaceWithData (bad.getData(), bad.getSize());
            r.play ({ words ({ "Never." }) });
            auto& s = r.make();
            const auto why = s.load (quick, [] { return false; }, {});
            check (why.contains ("damaged") && why.contains ("SHA-256") && ! s.isLoaded() && r.startsMade() == 0, "Models: a file with one bit wrong is refused before it is used (" + why + ")");
            check (s.look (quick).kind == llm::Place::Kind::damaged && r.folder.getChildFile (quick.file).existsAsFile(), "Models: it is known as damaged from then on, and left for its owner to delete");
        }

        // ===== "I have the file…"
        {
            Rig r (dir, "accept");
            const auto quick = r.list[0];
            const auto downloads = r.dir.getChildFile ("Downloads");
            const auto got = r.put (quick, downloads);
            r.drives[downloads.getFullPathName()] = drive ("disk-mac", downloads, llm::DriveKind::solid, false);
            auto& s = r.make();
            juce::String which;
            const auto why = s.accept (got, [] { return false; }, {}, &which);
            const auto there = r.folder.getChildFile ("models").getChildFile (quick.file);
            check (why.isEmpty() && which == "quick" && there.getSize() == quick.bytes && got.existsAsFile() && s.look (quick).kind == llm::Place::Kind::ready, "Models: \"I have the file\" copies it onto the drive, checked " + why);
            const auto licence = r.folder.getChildFile ("licences").getChildFile (quick.weights + ".txt").loadFileAsString();
            check (licence.contains ("Apache License") && licence.contains (quick.sha256), "Models: its licence goes into the licences folder with it");
            const auto wrong = downloads.getChildFile ("holiday.mov");
            wrong.replaceWithText ("not a model");
            const auto no = s.accept (wrong, [] { return false; }, {});
            check (no.contains ("not a file Tonkori LLM knows"), "Models: another file is not taken (" + no + ")");
            auto bad = Rig::contents (quick); bad[7] = (char) ~bad[7];
            const auto same = downloads.getChildFile ("same size.gguf");
            same.replaceWithData (bad.getData(), bad.getSize());
            there.deleteFile();
            const auto damaged = s.accept (same, [] { return false; }, {});
            check (damaged.contains ("SHA-256") && ! there.existsAsFile() && ! there.getSiblingFile (there.getFileName() + ".part").existsAsFile(), "Models: one with the size and not the hash is not kept, nor any part of it (" + damaged + ")");
        }

        // ===== a slow drive: the copy, a damaged copy, a cancelled load, the room it needs
        {
            Rig r (dir, "slow");
            const auto quick = r.list[0];
            r.put (quick, r.folder);
            std::atomic<juce::int64> fromDrive { 0 };
            r.drives[r.folder.getFullPathName()] = drive ("disk4", r.folder, llm::DriveKind::spinning, true);
            r.drives[r.local.getFullPathName()] = drive ("disk0", r.local, llm::DriveKind::solid, false);
            r.open = [&] (const juce::File& f) -> std::unique_ptr<juce::InputStream> { const bool d = f.isAChildOf (r.folder); return std::make_unique<Throttled> (f, d ? 1.0 : 0.0, d ? &fromDrive : nullptr); };
            juce::int64 room = 500000000000;
            r.freeBytes = [&room] (const juce::File&) { return room; };
            r.play ({});
            auto& s = r.make();

            // cancelled half way
            std::atomic<bool> cancel { false };
            juce::StringArray lines; double most = 0;
            const auto stopped = s.load (quick, [&] { return cancel.load(); }, [&] (const juce::String& l, double f) { lines.addIfNotAlreadyThere (l); most = juce::jmax (most, f); if (f > 0.3) cancel = true; });
            check (stopped == "Stopped." && ! s.isLoaded() && r.startsMade() == 0 && most < 1.0, "Slow drive: a load stopped at " + juce::String (juce::roundToInt (most * 100)) + " % leaves nothing loaded and nothing started");
            check (lines[0].startsWith ("Checking and loading Tonkori LLM, Quick: ") && lines[0].contains (" of "), "Slow drive: loading shows how far it is (" + lines[0] + ")");

            // from the drive
            check (s.load (quick, [] { return false; }, {}).isEmpty() && fromDrive.load() >= quick.bytes && ! s.engineFacts().onThisMac, "Slow drive: with no copy, the drive's own file is used");
            check (r.lastStart().contains ("mmap+mlock"), "Slow drive: held in memory once read, so nothing goes back to the drive");
            s.unload();

            // the room it needs, at the limit
            s.change ([] (llm::Settings& x) { x.keepCopy["quick"] = true; });
            room = 20000000000 + quick.bytes - 1;
            const auto refused = s.copyNow (quick, [] { return false; });
            check (refused.contains ("20 GB") && ! s.copyOf (quick).exists(), "The copy: refused when it would leave one byte under 20 GB (" + refused + ")");
            room = 20000000000 + quick.bytes;
            check (s.copyNow (quick, [] { return false; }).isEmpty() && s.copyOf (quick).getSize() == quick.bytes, "The copy: made when it leaves 20 GB exactly, in the app's own folder");

            // the copy is used
            fromDrive = 0;
            check (s.load (quick, [] { return false; }, {}).isEmpty() && fromDrive.load() == 0 && s.engineFacts().onThisMac && r.lastStart().contains (r.local.getFullPathName()),
                   "The copy: used when it is there; the drive is not touched");
            s.unload();
            const auto away = r.folder.getSiblingFile ("Drive Away");
            r.folder.moveFileTo (away);
            check (s.look (quick).usable() && s.load (quick, [] { return false; }, {}).isEmpty(), "The copy: it answers with the drive away too");
            s.unload();
            away.moveFileTo (r.folder);

            // damaged where it lies
            auto bad = Rig::contents (quick); bad[99999] = (char) ~bad[99999];
            s.copyOf (quick).replaceWithData (bad.getData(), bad.getSize());
            s.copyOf (quick).setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::seconds (5));
            lines.clear();
            const auto after = s.load (quick, [] { return false; }, [&] (const juce::String& l, double) { lines.addIfNotAlreadyThere (l); });
            check (after.isEmpty() && ! s.engineFacts().onThisMac && ! s.copyOf (quick).exists() && lines.joinIntoString (" ").contains ("thrown away"),
                   "The copy: a damaged one is thrown away, and the drive's file is used " + after);

            // removed in one click, and with it what was loaded from it
            s.unload();
            s.copyNow (quick, [] { return false; });
            s.load (quick, [] { return false; }, {});
            const bool was = s.engineFacts().onThisMac && s.isLoaded();
            s.removeCopy (quick);
            check (was && ! s.copyOf (quick).exists() && ! s.isLoaded(), "The copy: removed in one click, unloading what was read from it");
        }

        // ===== memory: refused with the two numbers; one model at a time
        {
            Rig r (dir, "memory");
            r.put (r.list[0], r.folder); r.put (r.list[1], r.folder);
            llm::Model big = r.list[1];
            big.workingBytes = 21000000000;
            r.list[1] = big;
            r.memory.available = 14000000000;
            r.memory.session = 6200000000;
            auto& s = r.make();
            r.play ({});
            const auto why = s.load (big, [] { return false; }, {});
            check (why.contains ("Tonkori LLM, Deep needs 21 GB") && why.contains ("14 GB is free") && why.contains ("6.2 GB") && ! s.isLoaded() && r.startsMade() == 0, "Memory: a model that does not fit is refused with the two numbers (" + why + ")");
            { const juce::ScopedLock sl (r.lock); r.memory.available = 23100000000; }
            check (s.load (big, [] { return false; }, {}).isEmpty() && s.loadedModel() == "deep", "Memory: with 21 GB and 2 to spare, it loads");
            const auto first = s.helper().pid();
            check (s.load (r.list[0], [] { return false; }, {}).isEmpty() && s.loadedModel() == "quick" && gone (first), "Memory: one model at a time: the other goes first");
            const auto now = llm::memoryNow();
            check (now.total > 0 && now.available > 0 && now.available < now.total && now.session > 1000000 && llm::memoryOf (s.helper().pid()) > 0,
                   "Memory: this machine's own figures are there (" + llm::gigabytes (now.available) + " free of " + llm::gigabytes (now.total) + "; Tonkori holds " + llm::gigabytes (now.session, 2) + ")");
        }

        // ===== unloaded when idle; not when it came from a spinning drive; always when the session needs the memory
        {
            Rig r (dir, "idle");
            r.put (r.list[0], r.folder);
            r.play ({});
            auto& s = r.make();
            juce::uint32 clock = 1000;
            const_cast<llm::Hooks&> (s.given()).clock = [&clock] { return clock; };
            check (llm::Settings().idleMinutes == 10, "Idle: ten minutes unless the setting says otherwise");
            s.load (r.list[0], [] { return false; }, {});
            clock += 9 * 60000; s.tick();
            const bool still = s.isLoaded();
            clock += 2 * 60000; s.tick();
            check (still && ! s.isLoaded() && s.lastUnloaded() == "idle", "Idle: loaded after nine minutes unasked, unloaded after eleven");
            s.load (r.list[0], [] { return false; }, {});
            { llm::Service::Answering a (s); clock += 60 * 60000; s.tick(); check (s.isLoaded(), "Idle: never while it is answering, however long that takes"); }
            s.unload();
            r.drives[r.folder.getFullPathName()] = drive ("disk4", r.folder, llm::DriveKind::spinning, true);
            s.load (r.list[0], [] { return false; }, {});
            clock += 60 * 60000; s.tick();
            const bool kept = s.isLoaded();
            { const juce::ScopedLock sl (r.lock); r.memory.available = 1000000000; }
            s.tick();
            check (kept && ! s.isLoaded() && s.lastUnloaded() == "memory", "Idle: from a spinning drive it stays after an hour, and goes when the session needs the memory");
        }

        // ===== the session comes first
        {
            Rig r (dir, "session");
            r.put (r.list[0], r.folder);
            r.play ({ words ({ "After the take." }), words ({ "At once." }), words ({ "After you stopped." }) });
            auto& s = r.make();
            const auto args = s.engineArguments (r.list[0], r.folder.getChildFile (r.list[0].file), false);
            check (args[args.indexOf ("--prio") + 1] == "-1" && args[args.indexOf ("--threads") + 1].getIntValue() == llm::defaultThreads()
                   && llm::defaultThreads() == juce::jmax (1, (llm::performanceCores() > 0 ? llm::performanceCores() : juce::SystemStats::getNumPhysicalCpus()) / 2),
                   "The session first: low priority, and half the fast cores (" + juce::String (llm::defaultThreads()) + ") unless the setting says otherwise");
            s.change ([] (llm::Settings& x) { x.threads = 3; });
            check (s.engineArguments (r.list[0], {}, false)[s.engineArguments (r.list[0], {}, false).indexOf ("--threads") + 1] == "3", "The session first: the setting's number of threads is the one used");

            // asked while recording: after the take
            auto t = r.talk();
            r.recording = true;
            std::atomic<bool> done { false };
            llm::Local::Outcome o;
            std::thread ask ([&] { o = t->ask ("How is it?"); done = true; });
            juce::Thread::sleep (400);
            const bool waited = ! done && r.startsMade() == 0;
            juce::StringArray lines;
            { const juce::ScopedLock sl (r.lock); lines = r.statusLines; }
            r.recording = false;
            ask.join();
            check (waited && lines.contains ("Waiting for the take to end") && o.problem.isEmpty() && o.answered, "The session first: a question asked while recording waits for the take to end, and says so " + o.problem);
            s.change ([] (llm::Settings& x) { x.waitForTake = false; });
            r.recording = true;
            const auto at = t->ask ("And now?");
            r.recording = false;
            check (at.problem.isEmpty() && llm::Settings().waitForTake, "The session first: with the setting off it is answered at once; the setting is on unless changed");

            // the models' drive is the session's drive: nothing is read while it plays
            s.unload();
            std::atomic<juce::int64> readBytes { 0 };
            const_cast<llm::Hooks&> (s.given()).open = [&] (const juce::File& f) -> std::unique_ptr<juce::InputStream> { return std::make_unique<Throttled> (f, 5.0, &readBytes); };
            r.drives[r.folder.getFullPathName()] = drive ("disk4", r.folder, llm::DriveKind::spinning, true);
            r.sessionAudio = r.folder.getChildFile ("Session Audio");
            r.rolling = true;
            { const juce::ScopedLock sl (r.lock); r.statusLines.clear(); }
            done = false;
            std::thread again ([&] { o = t->ask ("Ready?"); done = true; });
            juce::Thread::sleep (400);
            const bool held = ! done && readBytes.load() == 0;
            { const juce::ScopedLock sl (r.lock); lines = r.statusLines; }
            r.rolling = false;
            again.join();
            check (held && lines.joinIntoString (" ").contains ("the session is playing from the drive") && o.problem.isEmpty() && readBytes.load() == r.list[0].bytes,
                   "The session first: nothing is read from the drive the session plays from; loading waits, and says so (" + lines.joinIntoString (" / ") + ") " + o.problem);

            // a session on another drive does not hold it up; the app's own drive does
            s.unload();
            r.sessionAudio = r.dir.getChildFile ("Elsewhere");
            r.rolling = true;
            check (s.load (r.list[0], [] { return false; }, {}).isEmpty(), "The session first: a session that plays from another drive holds nothing up");
            s.unload();
            const_cast<llm::Hooks&> (s.given()).app = r.folder.getChildFile ("Tonkori DAW.app");
            const auto t0 = juce::Time::getMillisecondCounter();
            const auto stopped = s.load (r.list[0], [&] { return juce::Time::getMillisecondCounter() - t0 > 400; }, {});
            r.rolling = false;
            check (stopped == "Stopped.", "The session first: the drive the app itself runs from is waited for the same way");
        }

        // ===== Check This Mac: every figure, in a report beside the models
        {
            Rig r (dir, "check");
            r.put (r.list[0], r.folder);
            r.drives[r.folder.getFullPathName()] = drive ("disk4", r.folder, llm::DriveKind::spinning, true);
            r.play ({ words ({ "An oboe ", "is a double-reed ", "woodwind instrument." }) });
            auto& s = r.make();
            const auto report = llm::checkThisMac (s, "Build 80 (test)", [] { return false; }, {});
            std::cout << "        " << report.text.replace ("\n", "\n        ") << std::endl;
            bool all = report.problem.isEmpty();
            for (auto* w : { "Build 80 (test)", "Tonkori LLM, Quick", "graphics processor", "2 of 2 layers (Apple Stand-in)", "words a second", "first word", "Memory held", "spinning", "Mac OS Extended", "MB/s", "Ready after", "sandbox: yes", "SHA-256" })
                if (! report.text.contains (w)) { all = false; std::cout << "        missing: " << w << std::endl; }
            check (all && report.text.contains (llm::systemName()), "Check This Mac: the report has the system, the graphics processor, the speed, the first word, the memory, the drive and the loading time " + report.problem);
            check (report.file.getParentDirectory() == r.folder.getChildFile ("exam") && report.file.loadFileAsString() == report.text, "Check This Mac: it is written into the drive's exam folder (" + report.file.getFileName() + ")");
            check (! report.text.contains (r.dir.getFullPathName()), "Check This Mac: it holds no path into the owner's own folders");
        }
    }
}

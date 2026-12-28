// Included by EngineSelfTest.cpp after LibraryAppTests.inc: group 218 in the app (the quick program has no sessions and no
// windows, and leaves this out):
//   - the desk: every session of the exam's opens in the real engine; a scripted model that does each task as it should, with
//     the Assistant's real tools, is marked right on every one; one that says "Done." and does nothing is not
//   - the exam's window: a try of ten, the report, two models side by side, by ear without their names
//   - Settings > AI > Upgrades: a newer model, what the exam said, Go Back; "Add to my exam" under a correction
//   - with a model (TONKORI_LLM_MODEL): five tasks of each half, reported and not gated
#include "llm/exam/ExamDesk.h"
#include "ui/LlmExamPanel.h"
#include "ui/LlmUpgradesPage.h"

namespace llmtest
{
    /** What a model that passes would do and say (tests/llm-exam/desk.json, "how" and "says"). */
    inline std::vector<juce::var> played (const juce::var& task)
    {
        std::vector<juce::var> out;
        if (auto* how = task["how"].getArray())
            for (auto& step : *how)
            {
                const auto in = juce::JSON::toString (step[1], true);
                out.push_back (toolCall (step[0].toString().toRawUTF8(), in.substring (0, in.length() / 2), in.substring (in.length() / 2)));
            }
        out.push_back (words ({ task["says"].toString() }));
        return out;
    }

    /** Five tasks and five questions of a real model's: what it did, in lines. The CI model is far too small to pass, and nothing here is gated.
        TONKORI_EXAM=desk: the whole desk, and its report (.github/workflows/llm-library-proof.yml, "exam", with the real Quick). */
    inline juce::String tryTheExam (const juce::File& dir, const juce::File& file, ex::ExamDesk& examDesk)
    {
        const auto named = juce::SystemStats::getEnvironmentVariable ("TONKORI_LLM_HELPER", {});
        const juce::File program (named.isNotEmpty() ? named : juce::String (TONKORI_SOURCE_DIR) + "/llm-helper/Tonkori LLM");
        if (! program.existsAsFile()) return "  (no helper here: the exam was not tried with a model)";
        const bool whole = juce::SystemStats::getEnvironmentVariable ("TONKORI_EXAM", {}) == "desk";
        Rig r (dir, "exam-engine");
        const llm::Model* known = nullptr;
        for (auto& x : llm::models()) if (x.file == file.getFileName()) known = &x;
        llm::Model m; if (known != nullptr) m = *known;
        else { m = r.model ("quick", llm::Role::quick, "Tonkori LLM, Quick", "x.gguf", 1000, 500000000); m.file = file.getFileName(); m.bytes = file.getSize(); juce::FileInputStream in (file); m.sha256 = juce::SHA256 (in).toHexString(); }
        llm::Settings set; set.folder = file.getParentDirectory(); set.model = m.id; for (auto& [id, on] : set.keepCopy) { juce::ignoreUnused (id); on = false; }
        llm::saveSettings (*r.props, set);
        llm::Hooks h; h.program = program; h.localFolder = r.local; h.tickMs = 0; h.memory = [] { return llm::MemoryNow { 64000000000, 32000000000, 0 }; };
        if (whole) h.silentMs = 900000;                              // a processor without a graphics part reads slowly
        auto service = std::make_shared<llm::Service> (*r.props, h, std::vector<llm::Model> { m });
        auto d = examDesk.desk();
        ex::Options o; o.atMost = whole ? 0 : 5; o.world = ! whole; o.withoutLibrary = false; o.ear = false;
        juce::String problem;
        const auto began = juce::Time::getMillisecondCounterHiRes();
        const auto result = ex::sit (service, {}, m, &d, o, {}, [&] { return juce::Time::getMillisecondCounterHiRes() - began > (whole ? 18000000.0 : 240000.0); },
                                     [whole] (const ex::Progress& p) { if (whole) std::cout << "  .. " << p.done + 1 << " of " << p.of << ", " << juce::roundToInt (p.secondsLeft / 60.0) << " min left: " << p.asking << std::endl; }, {}, {}, problem);
        if (whole) return ex::report (result) + (problem.isNotEmpty() ? "ended early: " + problem + "\n" : juce::String());
        juce::StringArray t { "  Tried with " + m.name + " (reported, not gated)" + (problem.isNotEmpty() ? "; ended early: " + problem : juce::String()) };
        for (auto& i : result.items) t.add ("    " + i.id + ": " + ex::nameOf (i.mark) + "  \"" + i.ask + "\"  ->  \"" + i.answer.replace ("\n", " ").substring (0, 140) + "\"" + (i.why.isNotEmpty() ? "  (" + i.why.substring (0, 160) + ")" : juce::String()));
        return t.joinIntoString ("\n");
    }

    inline void examAppTests (te::Engine& engine, const juce::File& base)
    {
        const auto dir = base.getChildFile ("exam-app");
        dir.deleteRecursively(); dir.createDirectory();
        const auto file = juce::JSON::parse (juce::String::fromUTF8 (TonkoriLlmData::desk_json, TonkoriLlmData::desk_jsonSize));
        const auto& tasks = *file["tasks"].getArray();

        // ===== the sessions
        ex::ExamDesk examDesk (engine);
        for (auto* name : { "song", "film", "podcast" })
        {
            const auto why = examDesk.open (name);
            const auto now = ex::paths (examDesk.snapshot());
            check (why.isEmpty() && now.size() > 60, juce::String ("The desk: the session \"") + name + "\" is made whole (" + juce::String ((int) now.size()) + " values) " + why);
        }
        check (examDesk.open ("song").isEmpty() && (double) examDesk.snapshot()["tracks"]["Lead Vocal"]["fader_db"] < -1.95 && examDesk.snapshot()["tracks"]["Lead Vocal"]["inserts"]["2"]["name"].toString() == "Compressor"
                   && (double) examDesk.snapshot()["tracks"]["Lead Vocal"]["sends"]["Reverb"]["level_db"] < -11.9 && examDesk.snapshot()["tracks"]["Keys"]["clips"]["2"]["notes"].toString() == "62 65 69", "The desk: and holds what it says it does");

        {
            // it is never heard
            auto d = examDesk.desk();
            for (auto& t : d.tools)
                if (t.name == "transport") { juce::String error; const auto v = d.run (t, ai::object ({ { "action", "play" }, { "time_seconds", 30 } }), error); check (error.isEmpty() && (bool) v["playing"] && ! examDesk.session()->getTransport().isPlaying(), "The desk: asked to play, it says so, and nothing sounds"); }
        }

        // ===== a scripted model that passes, one that fails
        for (const bool passes : { true, false })
        {
            Rig r (dir, passes ? "desk-right" : "desk-wrong");
            r.put (r.list[0], r.folder);
            std::vector<juce::var> answers;
            for (auto& t : tasks) if (passes) { for (auto& a : played (t)) answers.push_back (a); } else answers.push_back (words ({ "Done." }));
            r.play (answers, 10);
            r.make();
            r.service->change ([] (llm::Settings& s) { s.model = "quick"; });
            auto d = examDesk.desk();
            ex::Options o; o.world = false; o.ear = false;
            juce::String problem;
            const auto result = ex::sit (r.service, {}, r.list[0], &d, o, {}, {}, {}, {}, {}, problem);
            juce::StringArray off;
            for (auto& i : result.items) if ((i.mark == ex::Mark::right) != passes) off.add (i.id + " (" + ex::nameOf (i.mark) + (i.why.isNotEmpty() ? ": " + i.why : juce::String()) + ")");
            const auto v = ex::verdict (result);
            if (passes) check (problem.isEmpty() && result.items.size() == (size_t) tasks.size() && off.isEmpty() && v.desk, "The desk: a model that does each of the " + juce::String (tasks.size()) + " tasks as it should passes, with the real tools" + (off.isEmpty() ? juce::String() : " (not: " + off.joinIntoString ("; ").substring (0, 1500) + ")") + " " + problem);
            else check (problem.isEmpty() && off.isEmpty() && ! v.desk && v.below.size() == 5, "The desk: one that says \"Done.\" and does nothing gets none of them" + (off.isEmpty() ? juce::String() : " (but: " + off.joinIntoString ("; ").substring (0, 800) + ")"));
        }

        // ===== its window
        {
            Rig r (dir, "window");
            r.put (r.list[0], r.folder); r.put (r.list[1], r.folder);
            std::vector<juce::var> answers;
            // ten of it: one task of each kind, then one question of each of the first five kinds
            for (auto& k : ex::deskKinds()) for (auto& t : tasks) if (t["kind"].toString() == k) { for (auto& a : played (t)) answers.push_back (a); break; }
            juce::StringArray kinds; for (auto& q : ex::paper().world) if (! kinds.contains (q.kind) && kinds.size() < 5) { kinds.add (q.kind); answers.push_back (rightAnswer (q)); }
            for (size_t i = answers.size() - 5, k = 0; k < 5; ++k) answers.push_back (juce::var (answers[i + k]));     // and the five again, without the library
            r.play (answers, 10);
            r.make();
            r.service->change ([] (llm::Settings& s) { s.model = "quick"; });
            r.service->lookAgain();
            const ex::Shelf shelf (ex::folderOf (*r.service));
            auto old = sat ({}, "quick"), fresh = sat ({}, "deep");
            old.sha256 = r.list[0].sha256; old.name = r.list[0].name; old.when = "2026-12-24 01:10"; fresh.sha256 = r.list[1].sha256; fresh.name = r.list[1].name; fresh.when = "2026-12-24 05:40";
            int n = 0; for (auto& i : old.items) if (i.half == ex::Half::world && i.library && ++n <= 18) { i.mark = n % 4 == 0 ? ex::Mark::wrong : ex::Mark::marked; i.answer = "Something else."; }
            for (auto& [id, ask] : ex::paper().ear) for (auto* x : { &old, &fresh }) { ex::Item i; i.id = id; i.half = ex::Half::ear; i.kind = "ear"; i.ask = ask; i.answer = x == &old ? "One answer to it.\n\nGive the horn the inner line first, and let the violins keep the tune until bar five." : "Another answer to it.\n\nPut the horn an octave under the first violins, at the same dynamic but one mark lower on paper."; i.mark = ex::Mark::right; x->items.push_back (i); }
            shelf.keep (old); shelf.keep (fresh);
            auto up = std::make_shared<llm::Upgrades> (r.service, *r.props, r.local, 13642, 64000000000);

            tonkori::ui::LlmExamPanel::Host h;
            h.service = r.service; h.upgrades = up; h.build = "a test";
            h.desk = [&engine] { return std::make_shared<ex::ExamDesk> (engine); };
            auto w = std::make_unique<tonkori::ui::LlmExamPanel> (h);
            until ([&] { return w->reportText().isNotEmpty(); });
            check (w->reportText().contains ("The desk: passed") && w->said().contains ("2026-12-24 01:10"), "The exam's window: opened, it shows how the model did last (" + w->said() + ")");
            librarytest::shot (*w, "exam-report");
            w->start (5);
            int awake = 0;
            until ([&] { awake = juce::jmax (awake, llm::Awake::count()); return ! w->running(); }, 60000);
            check (awake > 0 && until ([] { return llm::Awake::count() == 0; }, 5000), "The exam's window: the Mac is kept awake while a model sits it, and not after");
            const auto report = w->reportText();
            check (! w->running() && report.contains ("A short plan") && report.contains ("1 of 1, 100 %") && report.contains ("without the library") && w->said() == "A try, and not kept as an exam." && shelf.all().size() == 2, "The exam's window: a try of five tasks and five questions, its figures shown, and not kept as an exam (" + w->said() + ")");
            w->show (tonkori::ui::LlmExamPanel::two);
            until ([&] { return w->reportText().contains ("beside"); });
            check (w->reportText().contains (r.list[1].name + ", beside " + r.list[0].name + ":  BETTER") && w->reportText().contains ("Only the new one got these right"), "The exam's window: two models side by side, and the questions between them");
            librarytest::shot (*w, "exam-two-models");
            w->show (tonkori::ui::LlmExamPanel::ear);
            auto count = [&]() -> juce::Label* { for (auto* c : w->getChildren()) if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText().contains ("1 of 12")) return l; return nullptr; };
            until ([&] { return count() != nullptr; });
            juce::String everything;
            for (auto* c : w->getChildren()) if (c->isVisible()) { if (auto* l = dynamic_cast<juce::Label*> (c)) everything << l->getText() << "\n"; if (auto* e = dynamic_cast<juce::TextEditor*> (c)) everything << e->getText() << "\n"; }
            check (count() != nullptr && everything.contains ("One answer to it.") && everything.contains ("Another answer to it.") && ! everything.contains ("Quick") && ! everything.contains ("Deep"), "By ear: the two answers side by side, and nothing says whose is whose");
            librarytest::shot (*w, "exam-by-ear");
        }

        // ===== Settings > AI > Upgrades
        {
            Rig r (dir, "page");
            auto newer = r.model ("quick-2027-02", llm::Role::quick, "Tonkori LLM, Quick (February 2027)", "newer-quick.gguf", 350000, 4000000000);
            newer.link = "https://example.org/newer-quick.gguf";
            r.put (r.list[0], r.folder); r.put (r.list[1], r.folder); r.put (newer, r.folder);
            r.play ({ words ({ "Yes." }) });
            r.make();
            auto up = std::make_shared<llm::Upgrades> (r.service, *r.props, r.local, 13642, 64000000000);
            const auto list = dir.getChildFile ("catalog.json");
            auto two = juce::JSON::parse (listWith (newer));
            auto big = llm::rowOf (r.model ("deep-2027-02", llm::Role::deep, "Tonkori LLM, Deep (February 2027)", "newer-deep.gguf", 990000, 4000000000)); big.getDynamicObject()->setProperty ("link", "https://example.org/d.gguf"); big.getDynamicObject()->setProperty ("engine", 15000); big.getDynamicObject()->setProperty ("about", "Answers from longer pages.");
            two["models"].getArray()->add (big);
            list.replaceWithText (juce::JSON::toString (two));
            check (up->take (list).isEmpty() && up->add ("quick-2027-02").isEmpty(), "Upgrades page: the list is read");
            const ex::Shelf shelf (ex::folderOf (*r.service));
            auto a = sat ("history"), b = sat ({}); a.sha256 = r.list[0].sha256; a.name = r.list[0].name; a.when = "2026-12-24 01:10"; b.model = newer.id; b.sha256 = newer.sha256; b.name = newer.name; b.when = "2027-02-03 02:00"; shelf.keep (a); shelf.keep (b);
            r.service->change ([&] (llm::Settings& s) { s.exam["quick"] = { r.list[0].sha256, true, false, false }; });
            up->putInPlace ("quick-2027-02", 71, 84); up->goBack (llm::Role::quick); up->putInPlace ("quick-2027-02", 71, 84);
            juce::String asked;
            tonkori::ui::LlmUpgradesPage::Host h;
            h.service = r.service; h.upgrades = up; h.exam = [&] (const juce::String& id) { asked = "exam " + id; }; h.compare = [&] (const juce::String& x, const juce::String& y) { asked = x + " and " + y; };
            tonkori::ui::LlmUpgradesPage page (h);
            page.setSize (820, 900);
            page.refresh();
            until ([&] { return page.allWords().contains ("took the place"); });
            const auto all = page.allWords();
            check (all.contains ("Tonkori LLM, Deep (February 2027)") && all.contains ("It needs a newer Tonkori than this one.") && all.contains ("It answers as Quick") && all.contains ("% right") && all.contains ("So it is not offered for general questions") && all.contains ("took the place of"), "Upgrades page: what is newer, what answers, what the exam said, and how it has grown");
            juce::StringArray named;
            for (auto& m : r.list) for (auto& x : { m.weights, m.file }) if (all.contains (x)) named.add (x);
            for (auto& m : llm::models()) for (auto& x : { m.weights, m.maker }) if (all.contains (x)) named.add (x);
            check (named.isEmpty(), "Upgrades page: no model's and no maker's name in it" + (named.isEmpty() ? juce::String() : " (" + named.joinIntoString (", ") + ")"));
            if (auto* b2 = librarytest::childOf<juce::TextButton> (page, "upgrades.compare")) b2->onClick();
            check (asked == "quick-2027-02 and quick", "Upgrades page: Compare opens the two side by side (" + asked + ")");
            check (librarytest::childOf<juce::TextButton> (page, "upgrades.back.quick") != nullptr && librarytest::childOf<juce::TextButton> (page, "upgrades.back.deep") == nullptr, "Upgrades page: Go Back stands beside the place that changed");
            librarytest::shot (page, "upgrades");
        }

        // ===== "Add to my exam"
        {
            juce::StringArray kept;
            tonkori::ui::AnswerFoot foot ({ {}, [&] (const juce::String& x, bool c) { kept.add ((c ? "wrong: " : "note: ") + x); }, {}, {}, [&] (const juce::String& q, const juce::String& right) { kept.add (q + " = " + right); } });
            llm::Exchanged e; e.question = "Who wrote Winter Tide?"; e.answer = "Somebody.";
            foot.show (e, false, false);
            foot.write ("Este wrote it, in 1911.", true, "Este, 1911");
            check (kept.joinIntoString ("|") == "wrong: Este wrote it, in 1911.|Who wrote Winter Tide? = Este, 1911", "\"Add to my exam\": a correction can become a question with its right answer (" + kept.joinIntoString ("|") + ")");
            kept.clear();
            foot.show (e, false, false); foot.write ("Este wrote it.", true);
            check (kept.size() == 1, "and does not when he leaves that empty");
        }

        // ===== five of each half, with a model, when there is one: reported, not gated
        if (const juce::File model (juce::SystemStats::getEnvironmentVariable ("TONKORI_LLM_MODEL", {})); model.existsAsFile())
            std::cout << tryTheExam (dir, model, examDesk) << std::endl;
        examDesk.close();
    }
}

namespace llmtest
{
    /** Group 217's second half: a plan of Tonkori LLM's in the Assistant's own window, on a real session. */
    inline void actAppTests (te::Engine& engine, const juce::File& base)
    {
        using Panel = tonkori::ui::AssistantPanel;
        const auto dir = base.getChildFile ("act-app");
        dir.deleteRecursively(); dir.createDirectory();
        ex::ExamDesk session (engine);                               // (a session of the exam's: it is there, and small)
        if (const auto why = session.open ("song"); why.isNotEmpty()) { check (false, "Acting in the window: " + why); return; }
        Rig r (dir, "panel");
        r.put (r.list[0], r.folder);
        r.play ({ twoCalls ({ { "set_track", "{\"track\":6,\"fader_db\":-5}" }, { "set_track", "{\"track\":1,\"mute\":true}" } }), words ({ "Both are done." }),
                  toolCall ("remove_insert", "{\"track\":6,", "\"slot\":2}"), words ({ "I left it in place." }),
                  words ({ "Pull the fader down by hand." }) });
        r.make();
        r.service->change ([] (llm::Settings& s) { s.model = "quick"; });
        r.props->setValue ("tkAiMode", 1);
        int claude = 0;
        Panel::Host h;
        h.tools = [&] { return ai::dawTools ([&] { return session.session(); }); };
        h.key = [] { return juce::String(); };
        h.transport = [&] (const ai::Request&, const std::function<bool()>&) -> ai::Response { ++claude; return {}; };
        h.beginPlan = [&] (const juce::StringArray& plan) { ai::daw::beginPlan (*session.session(), plan); };
        h.endPlan = [] { ai::daw::endPlan(); };
        h.llm = r.service;
        h.sessionOpen = [] { return true; };
        auto panel = std::make_unique<Panel> (*r.props, h);
        panel->setSize (520, 640);
        auto now = [&] { return ex::paths (session.snapshot()); };
        auto words = [&panel] { juce::StringArray all; wordsOf (*panel, all); return all.joinIntoString ("\n"); };
        const auto before = now();
        // what is not as it was, for the report
        auto changed = [&]
        {
            juce::StringArray s;
            for (auto& [path, value] : now())
                if (const auto was = before.find (path); was == before.end() || was->second != value) s.add (path + ": " + value.toString() + (was == before.end() ? juce::String (", new") : ", was " + was->second.toString()));
            return s.isEmpty() ? juce::String() : " (" + s.joinIntoString ("; ") + ")";
        };
        panel->sendText ("The vocal down 3, and mute the drums");
        until ([&] { return panel->planShowing(); });
        const auto shown = words();
        check (shown.contains ("Tonkori LLM wants to:") && shown.contains ("fader to -5.0 dB") && shown.contains ("mute") && ! shown.contains ("Claude wants to") && now() == before, "Acting in the window: the plan first, in its own name, and nothing is touched yet");
        librarytest::shot (*panel, "assistant-plan");
        panel->decide (true);
        until ([&] { return ! panel->isBusy(); });
        const auto after = now();
        check ((double) after.at ("tracks/Lead Vocal/fader_db") < -4.95 && (bool) after.at ("tracks/Drums/muted") && panel->transcriptText().contains ("Both are done."), "Acting in the window: Apply, and both are done");
        session.session()->getUndoManager().undo();
        check (now() == before, "Acting in the window: one Undo takes the whole plan back" + changed());
        panel->sendText ("Remove the compressor on the vocal");
        until ([&] { return panel->planShowing(); });
        check (words().contains ("Compressor"), "Acting in the window: the removal is shown as a plan");
        panel->decide (false);
        until ([&] { return ! panel->isBusy(); });
        check (now() == before && panel->transcriptText().contains ("I left it in place."), "Acting in the window: a removal asks, and No means no" + changed());
        r.service->change ([] (llm::Settings& s) { s.mayChange = false; });
        panel->sendText ("The vocal down 3");
        until ([&] { return ! panel->isBusy(); });
        const auto asked = r.requests();
        juce::StringArray handed;                                    // (what was said before is still in the conversation, and names them)
        const auto last = juce::JSON::parse (asked[asked.size() - 1]);
        if (auto* list = last["tools"].getArray()) for (auto& t : *list) handed.add (t["name"].toString());
        check (now() == before && handed.contains ("session_overview") && ! handed.contains ("set_track") && ! handed.contains ("remove_insert") && claude == 0, "Acting in the window: with the setting off it is not handed the tools that change, and nobody else is ever asked");
        panel = nullptr;
        // the window closed in the middle of a plan: its step ends with it (left open, no later change would have had one of its own)
        r.service->change ([] (llm::Settings& s) { s.mayChange = true; });
        r.play ({ twoCalls ({ { "set_track", "{\"track\":6,\"fader_db\":-5}" }, { "set_track", "{\"track\":1,\"mute\":true}" } }), llmtest::words ({ "Both are done." }) });
        bool began = false;
        h.beginPlan = [&] (const juce::StringArray& plan) { ai::daw::beginPlan (*session.session(), plan); began = ai::daw::planOpen(); juce::MessageManager::callAsync ([&] { panel = nullptr; }); };
        panel = std::make_unique<Panel> (*r.props, h);
        panel->setSize (520, 640);
        panel->sendText ("The vocal down 3, and mute the drums");
        until ([&] { return panel->planShowing(); });
        if (panel->planShowing()) panel->decide (true);
        until ([&] { return panel == nullptr; });
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        check (began && panel == nullptr && ! ai::daw::planOpen() && ai::daw::planStep() == nullptr, "Acting in the window: closed in the middle of a plan, the plan's Undo step ends with it");
        panel = nullptr;
        session.close();
    }
}

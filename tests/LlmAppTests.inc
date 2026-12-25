// Included by EngineSelfTest.cpp after LlmLocalTests.inc: group 215's second half, Tonkori LLM in the app's own windows
// (the quick program, tests/llm/quick, has no windows and leaves this out):
//   - the Assistant in Local: the answer under Tonkori LLM's name, the mark under it, the cost line, its own kept
//     conversation; Claude is never contacted, and is never sent what was said in Local
//   - Talk in Local goes to Tonkori LLM when it can answer; Off gives its memory back
//   - Settings > AI shows each file's state; no maker's or model's name is in the interface but under Help > Licences
//   - the benchmark's paragraph has the late blocks with it answering, beside those without

#include "ui/AssistantPanel.h"
#include "ui/LlmPage.h"
#include "ui/LlmCheckPanel.h"
#include "ui/LicencesPanel.h"
#include "engine/Benchmark.h"

namespace llmtest
{
    inline bool until (const std::function<bool()>& done, int ms = 8000)
    {
        for (int waited = 0; waited < ms; waited += 20) { if (done()) return true; juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }
        return done();
    }

    /** Every word a window shows: labels, buttons, choices, text and tooltips. */
    inline void wordsOf (juce::Component& c, juce::StringArray& out)
    {
        if (auto* l = dynamic_cast<juce::Label*> (&c)) out.add (l->getText());
        if (auto* b = dynamic_cast<juce::Button*> (&c)) out.add (b->getButtonText());
        if (auto* t = dynamic_cast<juce::TextEditor*> (&c)) out.add (t->getText());
        if (auto* b = dynamic_cast<juce::ComboBox*> (&c)) for (int i = 0; i < b->getNumItems(); ++i) out.add (b->getItemText (i));
        if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (&c)) out.add (t->getTooltip());
        for (auto* child : c.getChildren()) wordsOf (*child, out);
    }
    inline juce::String named (const juce::String& words)
    {
        juce::StringArray found;
        for (auto* w : { "Qwen", "Gemma", "Google", "Alibaba", "unsloth", "GGUF", "llama" }) if (words.containsIgnoreCase (w)) found.add (w);
        return found.joinIntoString (", ");
    }

    inline void appTests (const juce::File& dir)
    {
        using Panel = tonkori::ui::AssistantPanel;
        // ===== the Assistant in Local
        {
            Rig r (dir, "panel");
            r.put (r.list[0], r.folder);
            r.play ({ words ({ "It was written ", "in 1928." }), toolCall ("track_detail", "{\"track\"", ":3}"), words ({ "It is at -3.5 dB." }) });
            r.make();
            r.props->setValue ("tkAiMode", 1);
            const auto song = dir.getChildFile ("Panel Song.tki");
            juce::StringArray ran, toClaude;
            Panel::Host h;
            h.tools = [&] { return std::vector<ai::Tool> { readTool ("track_detail", ran) }; };
            h.key = [] { return juce::String ("test-key"); };
            h.transport = [&] (const ai::Request& rq, const std::function<bool()>&) -> ai::Response
            {
                toClaude.add (rq.body);
                return { 200, R"({"content":[{"type":"text","text":"Hello from the other one."}],"stop_reason":"end_turn","usage":{"input_tokens":1,"output_tokens":1}})", {}, {} };
            };
            h.llm = r.service;
            h.sessionOpen = [] { return true; };
            h.conversationFile = [&] { return ai::conversationFileFor (song); };
            h.localConversationFile = [&] { return llm::Local::conversationFileFor (song); };
            auto panel = std::make_unique<Panel> (*r.props, h);
            auto shown = [&panel] (const char* id) { auto* c = panel->findChildWithID (id); return c != nullptr && c->isVisible(); };
            check (panel->local() && shown ("assistant.local.state") && shown ("assistant.local.model") && shown ("assistant.cost") && ! shown ("assistant.local.setup"), "The Assistant, Local: the model that answers and how it stands are shown");

            panel->sendText ("When was it written?");
            until ([&] { return ! panel->isBusy(); });
            const auto one = panel->transcriptText();
            check (one.contains ("Tonkori LLM, Quick\nIt was written in 1928.\nfrom memory, not checked"), "The Assistant, Local: the answer, under its name, with the mark under it");
            const auto* cost = dynamic_cast<juce::Label*> (panel->findChildWithID ("assistant.cost"));
            check (cost != nullptr && cost->getText().startsWith ("On this Mac: nothing sent, nothing spent.") && ! cost->getText().contains ("US$"), "The Assistant, Local: the cost line says it is on this Mac (" + (cost != nullptr ? cost->getText() : juce::String()) + ")");

            panel->sendText ("How loud is track 3?");
            until ([&] { return ! panel->isBusy(); });
            const auto two = panel->transcriptText().fromFirstOccurrenceOf ("How loud is track 3?", false, false);
            check (ran.size() == 1 && two.contains ("It is at -3.5 dB.") && ! two.contains ("not checked"), "The Assistant, Local: an answer read from the session has no mark");
            check (toClaude.isEmpty() && juce::approximatelyEqual (ai::spend::today (*r.props), 0.0), "The Assistant, Local: Claude was not contacted, and nothing counts towards the day's cap");

            // turned up to Advise: nothing of it goes along
            panel->setMode (ai::Mode::advise);
            check (! shown ("assistant.local.state") && ! shown ("assistant.local.model"), "The Assistant: in Advise, Claude's row is back");
            panel->sendText ("Hello?");
            until ([&] { return ! panel->isBusy(); });
            check (toClaude.size() == 1 && ! toClaude[0].contains ("1928") && ! toClaude[0].contains ("How loud") && ! toClaude[0].contains ("Lead Vocal"), "The Assistant: what was said in Local is not in what Claude is sent");
            check (llm::Local::conversationFileFor (song).loadFileAsString().contains ("1928") && ! ai::conversationFileFor (song).loadFileAsString().contains ("1928"), "The Assistant: each conversation is kept in its own file");

            // opened again: both are there
            panel = std::make_unique<Panel> (*r.props, h);
            check (panel->transcriptText().contains ("1928") && panel->transcriptText().contains ("Hello from the other one."), "The Assistant: opened again, both conversations are shown");

            // no maker's or model's name in the window
            juce::StringArray all;
            panel->setMode (ai::Mode::local);
            wordsOf (*panel, all);
            check (named (all.joinIntoString (" ")).isEmpty(), "The Assistant, Local: no maker's or model's name is shown " + named (all.joinIntoString (" ")));

            // Off gives the memory back
            check (r.service->isLoaded(), "The Assistant: it stays loaded while it may be asked again");
            panel->setMode (ai::Mode::off);
            check (until ([&] { return ! r.service->isLoaded(); }), "The Assistant: turned Off, it is unloaded");
            panel->sendText ("Anyone?");
            check (! panel->isBusy() && toClaude.size() == 1, "The Assistant, Off: nothing is asked of anyone");

            // no model here: the way to set it up
            r.folder.getChildFile (r.list[0].file).deleteFile();
            panel->setMode (ai::Mode::local);
            check (shown ("assistant.local.setup"), "The Assistant, Local: with no model here, the way to set it up is offered");
            panel->sendText ("Hello?");
            until ([&] { return ! panel->isBusy(); });
            check (panel->transcriptText().contains ("I have the file"), "The Assistant, Local: and asked anyway, it says what is missing");
            panel = nullptr;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }

        // ===== Talk
        {
            namespace voice = ai::voice;
            check (voice::routeFor (ai::Mode::local, "hello", true) == voice::Route::send && voice::routeFor (ai::Mode::local, "hello", false) == voice::Route::box
                   && voice::routeFor (ai::Mode::off, "hello", true) == voice::Route::nothing && voice::routeFor (ai::Mode::local, " ", true) == voice::Route::nothing,
                   "Talk: in Local the words go to Tonkori LLM when it can answer, and wait in the box when it cannot; in Off nowhere");
        }

        // ===== Settings > AI
        {
            Rig r (dir, "page");
            r.put (r.list[0], r.folder);
            auto& s = r.make();
            bool checked = false;
            tonkori::ui::LlmPage page (r.service, [&checked] { checked = true; });
            page.setSize (940, 700);
            check (page.folderShown() == r.folder.getFullPathName() && page.stateOf ("quick").startsWith ("On the drive") && page.stateOf ("deep").contains ("is not in"), "Settings > AI: the folder, and each model's state (" + page.stateOf ("quick") + " / " + page.stateOf ("deep") + ")");
            if (auto* b = dynamic_cast<juce::Button*> (page.findChildWithID ("settings.ai.check"))) b->onClick();
            check (checked, "Settings > AI: Check This Mac is there");
            const auto downloads = r.dir.getChildFile ("Downloads");
            page.takeFile (r.put (r.list[1], downloads));
            until ([&] { return s.look (r.list[1]).kind == llm::Place::Kind::ready && page.noteShown().contains ("in place"); });
            check (page.noteShown().contains ("Tonkori LLM, Deep is in place"), "Settings > AI: \"I have the file\" says what it did (" + page.noteShown() + ")");
            page.takeFile (downloads.getSiblingFile ("script.json"));
            until ([&] { return page.noteShown().contains ("not a file"); });
            check (page.noteShown().contains ("not a file Tonkori LLM knows"), "Settings > AI: and says so of a file it does not know");
            juce::StringArray all;
            wordsOf (page, all);
            check (named (all.joinIntoString (" ")).isEmpty(), "Settings > AI: no maker's or model's name is shown " + named (all.joinIntoString (" ")));
            tonkori::ui::LlmCheckPanel cp (r.service, "Build (test)");
            all.clear(); wordsOf (cp, all);
            check (named (all.joinIntoString (" ")).isEmpty(), "Check This Mac: nor there");
        }

        // ===== Help > Licences: the one place that names them
        {
            const auto t = tonkori::ui::licencesText();
            bool every = t.contains ("llama.cpp, MIT");
            for (auto& m : llm::models()) if (m.role != llm::Role::ci) every = every && t.contains (m.weights) && t.contains (m.licence) && t.contains (m.name);
            check (every, "Licences: the engine, and the weights behind each model, with their maker and licence");
            juce::StringArray lacking;
            const auto lock = juce::File (TONKORI_SOURCE_DIR).getChildFile ("deps.lock").loadFileAsString();
            const std::map<juce::String, juce::String> shown { { "tracktion_engine", "Tracktion Engine" }, { "juce", "JUCE" }, { "ffmpeg", "FFmpeg" }, { "rubberband", "Rubber Band" }, { "ARA_API", "ARA SDK" }, { "ARA_Library", "ARA SDK" },
                                                               { "libaaf", "LibAAF" }, { "opus", "Opus" }, { "lame", "LAME" }, { "demucs_cpp", "demucs.cpp" }, { "whisper_cpp", "whisper.cpp" }, { "eigen", "Eigen" },
                                                               { "link", "Ableton Link" }, { "asio", "Asio" }, { "libmysofa", "libmysofa" }, { "llama_cpp", "llama.cpp" },
                                                               { "libzim", "libzim" }, { "xapian_core", "Xapian" }, { "icu", "ICU" }, { "icu_data", "ICU" }, { "zstd", "Zstandard" }, { "xz", "liblzma" } };
            for (auto& line : juce::StringArray::fromLines (lock))
                if (line.trim().isNotEmpty() && ! line.startsWith ("#"))
                {
                    const auto name = line.upToFirstOccurrenceOf (" ", false, false);
                    if (shown.count (name) == 0 || ! t.contains (shown.at (name))) lacking.add (name);
                }
            check (lacking.isEmpty(), "Licences: every pinned dependency is there " + lacking.joinIntoString (", "));
            juce::StringArray shelves;
            for (auto& r : llm::shelfRows()) if (r.read != llm::ShelfRow::Read::builtIn && ! t.contains (r.name + ": " + r.licence)) shelves.add (r.id);
            check (shelves.isEmpty(), "Licences: every shelf of the library, with its licence and where it is from " + shelves.joinIntoString (", "));
        }

        // ===== Tonkori LLM's own commands (0x6020 to 0x602F) are filed under the menu they are in (its window under Window, the rest under Help): the Keys window and the
        // Shortcut Booklet go by the filing (the Mac robot found three under "Tonkori")
        {
            const auto src = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src");
            juce::StringArray ids, misfiled;
            for (auto& line : juce::StringArray::fromLines (src.getChildFile ("MainComponent.h").loadFileAsString()))
                for (auto& part : juce::StringArray::fromTokens (line.upToFirstOccurrenceOf ("//", false, false), ",", ""))
                    if (part.containsIgnoreCase ("= 0x602"))
                        ids.add (part.fromLastOccurrenceOf ("{", false, false).upToFirstOccurrenceOf ("=", false, false).trim());
            const auto rows = juce::StringArray::fromLines (src.getChildFile ("MainComponent.cpp").loadFileAsString());
            for (auto& id : ids)
            {
                juce::String filed;
                for (auto& row : rows)
                    if (row.trimStart().startsWith ("{ Cmd::" + id + ","))
                        filed = row.fromFirstOccurrenceOf ("\",", false, false).fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
                if (filed != (id == "llmWindow" ? "Window" : "Help")) misfiled.add (id + " under \"" + filed + "\"");
            }
            check (ids.size() >= 6 && misfiled.isEmpty(), "Menus: its " + juce::String (ids.size()) + " commands are filed under the menu they are in " + misfiled.joinIntoString (", "));
        }

        // ===== the benchmark's figure
        {
            tonkori::bench::Result b;
            b.build = "Build 80"; b.channels = 128; b.renderSeconds = 1; b.renderedSeconds = 30; b.played = true; b.playedSeconds = 20; b.late = 1;
            check (! tonkori::bench::paragraph (b).contains ("Tonkori LLM"), "Benchmark: with no model here, nothing is said of it");
            b.llm = "Tonkori LLM, Quick"; b.llmLate = 2; b.llmMeanLoad = 0.31; b.llmWorstLoad = 0.92; b.llmWindows = 600; b.llmWindowsOver = 3;
            const auto p = tonkori::bench::paragraph (b);
            check (p.contains ("Again with Tonkori LLM, Quick answering beside it: late blocks 2 (1 without it)") && p.contains ("mean 31 %, worst 92 %") && p.contains ("3 of 600"), "Benchmark: late blocks with it answering, beside those without (" + p.fromLastOccurrenceOf ("\n", false, false) + ")");
            b.llm = {}; b.llmNote = "Tonkori LLM, Quick needs 11 GB of memory.";
            check (tonkori::bench::paragraph (b).contains ("Not measured with Tonkori LLM answering beside it: Tonkori LLM, Quick needs 11 GB"), "Benchmark: and why, when it could not be measured");
        }
    }
}

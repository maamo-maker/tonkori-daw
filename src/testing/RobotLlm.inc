// Tonkori LLM in the app: the steps of its own robot (--robot llm), included in buildLlmScript(). In Local the Assistant answers from the helper inside the app, with the smallest model there is
// (TONKORI_LLM_MODELS on the build Mac); without it, the way to set it up is offered. Then Settings > AI, Check This Mac
// and Licences open, and quitting nothing: the helper is stopped by turning the Assistant Off.
{
    namespace ai = tonkori::ai;
    S ("Tonkori LLM: the Assistant in Local, set up or offering to be", [this]
       {
           setUpTestLlm();
           mc.assistantWindow = nullptr;
           mc.props().setValue ("tkAiMode", 1);
           mc.assistantKey = [] { return juce::String ("robot-key"); };
           mc.assistantTransport = [this] (const ai::Request& rq, const std::function<bool()>&)
           {
               const juce::ScopedLock sl (aiLock);
               aiBodies.add (rq.body);                                 // Claude asked: it must not be
               return aiWords ("Done.");
           };
           aiPlay ({});
           invoke (Cmd::assistantWindow);
       },
       [this]
       {
           auto* a = assistant();
           if (a == nullptr || a->mode() != ai::Mode::local) return juce::String ("no Assistant in Local");
           const auto seen = mc.getLlm()->seen();
           if (! seen.looked) return juce::String ("its files were not looked at");
           auto* setUp = a->findChildWithID ("assistant.local.setup");
           return seen.setUp == testLlm().existsAsFile() && setUp != nullptr && setUp->isVisible() != seen.setUp ? juce::String() : juce::String ("set up: ") + (seen.setUp ? "yes" : "no");
       }, 4000);

    SP ("Tonkori LLM: a general question is answered on this Mac, marked, and nothing is sent anywhere", [this]
        {
            if (auto* a = assistant()) a->sendText ("Say hello in one short sentence.");
        },
        [this]
        {
            auto* a = assistant();
            if (a == nullptr) return juce::String ("no Assistant");
            if (a->isBusy()) return juce::String ("still answering");
            const auto said = a->transcriptText().fromLastOccurrenceOf ("Say hello in one short sentence.", false, false).trim();
            report.add ("        " + said.replace ("\n", " / ").substring (0, 300));
            if (aiSent() != 0) return juce::String ("Claude was asked");
            if (! testLlm().existsAsFile()) return said.contains ("Settings > AI") ? juce::String() : "it did not say how to set it up: " + said;
            if (said.contains ("of memory, and 2 GB left over"))          // a build Mac of 8 GB with the app open: the right answer, and nothing was loaded
            {
                report.add ("        (too little memory free here, and it said so: the engine itself is asked in the self-test)");
                return juce::String();
            }
            report.add ("        " + mc.getLlm()->engineFacts().describe());
            return said.startsWith ("Tonkori LLM") && said.contains (tonkori::llm::notChecked) ? juce::String() : "answered: " + said.substring (0, 200);
        }, 1500, 300000);                                            // the build Mac has no graphics part to read with: the tools, some 5,000 tokens, take it two minutes the first time

    S ("Tonkori LLM: Settings > AI, Check This Mac and Licences open", [this] { invoke (Cmd::llmSettings); invoke (Cmd::llmCheckThisMac); invoke (Cmd::licences); },
       [this]
       {
           if (mc.settingsWindow == nullptr || ! mc.settingsWindow->isVisible()) return juce::String ("no Settings");
           if (mc.llmCheckWindow == nullptr || ! mc.llmCheckWindow->isVisible()) return juce::String ("no Check This Mac");
           if (mc.licencesWindow == nullptr || ! mc.licencesWindow->isVisible()) return juce::String ("no Licences");
           for (auto& [name, w] : { std::pair<const char*, juce::Component*> { "settings-ai", mc.settingsWindow.get() }, { "check-this-mac", mc.llmCheckWindow.get() }, { "licences", mc.licencesWindow.get() }, { "assistant-local", mc.assistantWindow.get() } })
           {
               juce::FileOutputStream out (opt.dir.getChildFile (juce::String (name) + ".png"));
               if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), out); }
           }
           return juce::String();
       }, 1500);

    // the library (stage 3): a small encyclopedia written for the tests, under the name the real one's file has, as if it
    // had been put on the drive by hand
    S ("Tonkori LLM: a shelf and a book on the drive are found and read in", [this]
       {
           if (! testLlm().existsAsFile()) return;
           const juce::File from = juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/llm");
           const auto to = testLlm().getParentDirectory().getChildFile ("library");
           to.getChildFile ("yours").createDirectory();
           from.getChildFile ("shelves/test_en_all_2026-11.zim").copyFileTo (to.getChildFile ("wikipedia_en_all_nopic_2026-11.zim"));
           from.getChildFile ("books/a-book.pdf").copyFileTo (to.getChildFile ("yours/a-book.pdf"));
           mc.getLibrary()->wake();
       },
       [this]
       {
           if (! testLlm().existsAsFile()) return juce::String();
           const auto seen = mc.getLibrary()->seen();
           if (! seen.looked || ! seen.connected) return juce::String ("its drive was not looked at");
           const auto it = seen.shelves.find ("encyclopedia-en");
           const auto own = mc.getLibrary()->librarian->reader.indexes();
           report.add ("        on this Mac's disk: " + own.joinIntoString (", "));
           if (it == seen.shelves.end() || ! it->second.here) return juce::String ("the encyclopedia is not seen");
           if (! own.contains ("tonkori")) return juce::String ("Tonkori's own shelf is not in the app");
           return seen.yours.size() == 1 && seen.yours[0].pages == 3 ? juce::String() : juce::String ("the book was not read in");
       }, 12000);

    SP ("Window > Tonkori LLM: a question is looked up, and answered with its page", [this]
        {
            if (mc.llmMainWindow == nullptr || ! mc.llmMainWindow->isVisible()) invoke (Cmd::llmWindow);
            if (auto* w = mc.llmMainWindow != nullptr ? dynamic_cast<tonkori::ui::LlmWindow*> (mc.llmMainWindow->getContentComponent()) : nullptr) w->sendText ("How much does a harmon mute lower the level?");
        },
        [this]
        {
            auto* w = mc.llmMainWindow != nullptr ? dynamic_cast<tonkori::ui::LlmWindow*> (mc.llmMainWindow->getContentComponent()) : nullptr;
            if (w == nullptr) return juce::String ("no window");
            if (w->isBusy()) return juce::String ("still answering");
            auto* e = w->exchange (w->numExchanges() - 1);
            if (e == nullptr) return juce::String ("nothing was asked");
            report.add ("        " + e->answerText().replace ("\n", " / ").substring (0, 300));
            if (! testLlm().existsAsFile()) return e->answerText().contains ("Settings > AI") ? juce::String() : juce::String ("it did not say how to set it up");
            if (e->answerText().contains ("of memory, and 2 GB left over")) { report.add ("        (too little memory free here, and it said so)"); return juce::String(); }
            const auto& x = e->foot.exchange();
            for (auto& s : x.sources) report.add ("        [" + juce::String (s.number) + "] " + tonkori::llm::Librarian::whereWords (s));
            if (! x.marks.isEmpty()) report.add ("        from memory, not checked: " + x.marks.joinIntoString ("; "));
            // the smallest model there is writes the searches: what must hold is that the shelf was asked and its page came
            if (! x.searched) return juce::String ("the library was not looked in");
            // it may answer from the page and not name it; then it is marked, and no page is listed under it (run 51513455932)
            if (x.sources.empty() && ! x.nothingFound && ! x.notChecked) return juce::String ("it names no page and carries no mark");
            if (! x.sources.empty() && ! w->pageShows()) e->foot.openSource (0);
            if (! x.sources.empty() && ! w->pageText().contains ("The stem can be pulled out") && w->pageText().length() < 40) return juce::String ("the page is not there yet");
            juce::FileOutputStream out (opt.dir.getChildFile ("tonkori-llm-window.png"));
            if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (mc.llmMainWindow->createComponentSnapshot (mc.llmMainWindow->getLocalBounds()), out); }
            return juce::String();
        }, 2500, 240000);

    S ("Settings > AI: Library and Notebook open", [this] { invoke (Cmd::llmLibrary); },
       [this]
       {
           auto snap = [this] (const char* name)
           {
               juce::FileOutputStream out (opt.dir.getChildFile (juce::String (name) + ".png"));
               if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (mc.settingsWindow->createComponentSnapshot (mc.settingsWindow->getLocalBounds()), out); }
           };
           auto* tabs = mc.settingsWindow != nullptr ? dynamic_cast<tonkori::ui::SettingsComponent*> (mc.settingsWindow->getContentComponent()) : nullptr;
           auto* pages = tabs != nullptr ? dynamic_cast<tonkori::ui::LlmSettings*> (tabs->getTabContentComponent (tonkori::ui::SettingsComponent::aiTab)) : nullptr;
           if (pages == nullptr || pages->page() != tonkori::ui::LlmSettings::library) return juce::String ("the Library page is not open");
           if (! pages->libraryShown()->allWords().contains ("Encyclopedia, English")) return juce::String ("the shelves are not listed");
           snap ("settings-library");
           invoke (Cmd::llmNotebook);
           if (pages->page() != tonkori::ui::LlmSettings::notebook) return juce::String ("the Notebook page is not open");
           snap ("settings-notebook");
           return juce::String();
       }, 2500);

    SP ("Settings > AI: Upgrades opens; Help > Tonkori LLM > Run the Exam, a try of two tasks and two questions", [this]
       {
           invoke (Cmd::llmUpgrades);
           if (auto* w = mc.showExam()) w->start (2);
       },
       [this]
       {
           auto* w = mc.examWindow != nullptr ? dynamic_cast<tonkori::ui::LlmExamPanel*> (mc.examWindow->getContentComponent()) : nullptr;
           if (w == nullptr) return juce::String ("no window");
           if (w->running()) return juce::String ("still at it");
           auto* tabs = mc.settingsWindow != nullptr ? dynamic_cast<tonkori::ui::SettingsComponent*> (mc.settingsWindow->getContentComponent()) : nullptr;
           auto* pages = tabs != nullptr ? dynamic_cast<tonkori::ui::LlmSettings*> (tabs->getTabContentComponent (tonkori::ui::SettingsComponent::aiTab)) : nullptr;
           if (pages == nullptr || pages->page() != tonkori::ui::LlmSettings::upgrades || pages->upgradesShown() == nullptr) return juce::String ("the Upgrades page is not open");
           if (! pages->upgradesShown()->allWords().contains ("How it has grown")) return juce::String ("the Upgrades page is empty");
           for (auto& [name, c] : { std::pair<const char*, juce::Component*> { "settings-upgrades", mc.settingsWindow.get() }, { "exam", mc.examWindow.get() } })
           {
               juce::FileOutputStream out (opt.dir.getChildFile (juce::String (name) + ".png"));
               if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (c->createComponentSnapshot (c->getLocalBounds()), out); }
           }
           report.add ("        the exam: " + w->said());
           if (! testLlm().existsAsFile()) return w->said().contains ("Download a model first") ? juce::String() : "without a model it said: " + w->said();
           if (w->said().contains ("of memory, and 2 GB left over")) return juce::String();
           // the smallest model there is sits it: what must hold is that its answers were marked and the session on the desk is as it was
           if (! w->reportText().contains ("THE DESK") || ! w->reportText().contains ("THE WORLD, with the library")) return "no report: " + w->reportText().substring (0, 200);
           return mc.getLlm()->examined().isEmpty() ? juce::String() : juce::String ("the model was not given back");
       }, 3000, 420000);

    S ("Unplugged: on, the status bar says so, Claude cannot be chosen and is not asked", [this]
       {
           mc.setUnplugged (true);
           if (auto* a = assistant()) a->setMode (ai::Mode::act);
       },
       [this]
       {
           auto* a = assistant();
           auto* sign = mc.statusBar.findChildWithID ("status.unplugged");
           if (sign == nullptr || ! sign->isVisible()) return juce::String ("the status bar does not say so");
           if (a == nullptr || a->mode() != ai::Mode::local) return juce::String ("Act was chosen");
           for (auto& [name, w] : { std::pair<const char*, juce::Component*> { "assistant-unplugged", mc.assistantWindow.get() }, { "settings-unplugged", mc.settingsWindow.get() }, { "status-unplugged", &mc.statusBar } })
           {
               juce::FileOutputStream out (opt.dir.getChildFile (juce::String (name) + ".png"));
               if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), out); }
           }
           return aiSent() == 0 && mc.props().getBoolValue ("tkUnplugged", false) ? juce::String() : juce::String ("Claude was asked, or the switch was not kept");
       }, 1500);

    S ("Unplugged: Ableton Link and the web pages stay shut, and say why", [this]
       {
           invoke (Cmd::abletonLink);
       },
       [this]
       {
           const bool link = mc.abletonLinkSync != nullptr && mc.abletonLinkSync->isEnabled();
           const auto said = mc.statusBar.lastMessage();
           const auto before = tonkori::net::counts().letOut;
           mc.browse ("https://github.com/maamo-maker/tonkori-daw/releases");
           return ! link && said.contains ("Unplugged is on") && tonkori::net::counts().letOut == before && mc.statusBar.lastMessage().contains ("no web page") ? juce::String() : "Link " + juce::String (link ? "on" : "off") + "; said: " + said;
       }, 800);

    S ("Unplugged: off again", [this] { mc.setUnplugged (false); },
       [this] { auto* sign = mc.statusBar.findChildWithID ("status.unplugged"); return sign != nullptr && ! sign->isVisible() ? juce::String() : juce::String ("the status bar still says so"); }, 600);

    S ("Tonkori LLM: turned Off, its helper stops; the windows close", [this]
       {
           if (auto* a = assistant()) a->setMode (ai::Mode::off);
           mc.settingsWindow = nullptr;
           mc.llmMainWindow = nullptr;
           mc.llmCheckWindow = nullptr;
           mc.licencesWindow = nullptr;
           invoke (Cmd::assistantWindow);
       },
       [this] { return mc.getLlm()->helper().pid() == 0 && ! mc.assistantWindow->isVisible() ? juce::String() : juce::String ("the helper still runs, or the window is open"); }, 3000);
}

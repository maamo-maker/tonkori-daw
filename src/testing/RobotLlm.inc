// Tonkori LLM in the app (stage 1): the steps of its own robot (--robot llm), included in buildLlmScript(). In Local the Assistant answers from the helper inside the app, with the smallest model there is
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
        }, 1500, 120000);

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
           mc.llmCheckWindow = nullptr;
           mc.licencesWindow = nullptr;
           invoke (Cmd::assistantWindow);
       },
       [this] { return mc.getLlm()->helper().pid() == 0 && ! mc.assistantWindow->isVisible() ? juce::String() : juce::String ("the helper still runs, or the window is open"); }, 3000);
}

// Included by EngineSelfTest.cpp after GateTests.inc: group 216's second half, Unplugged where it is used (the quick
// program, tests/llm/quick, has no windows and leaves this out):
//   - each caller goes through the gate: Claude's own transport, the stem and speech models, Ableton Link, a mixer on another
//     machine; with Unplugged on, each says why it did not
//   - the Assistant: Advise and Act cannot be chosen, and say why; a mode that was one of them becomes Local
//   - Settings > AI has the switch, and Download

#include "stems/ModelDownload.h"
#include "engine/LinkSync.h"
#include "hw/TotalMix.h"

namespace gatetest
{
    inline void appTests (const juce::File& base)
    {
        namespace ai = tonkori::ai;
        const auto dir = base.getChildFile ("gate-app");
        dir.createDirectory();
        int opened = 0;
        juce::StringArray addresses;
        net::StandIns si;
        si.open = [&] (const juce::URL& u, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream> { ++opened; addresses.add (u.getDomain()); return nullptr; };
        net::setStandIns (si);

        auto callers = [&]
        {
            juce::StringArray said;
            ai::Request rq; rq.url = ai::endpoint; rq.body = "{}";
            said.add (ai::httpsTransport() (rq, [] { return false; }).networkError);
            said.add (tonkori::stems::fetchModels (tonkori::stems::Quality::fast, dir.getChildFile ("stems"), [] (double, const juce::String&) { return true; }));
            // (one address at a time comes back after five tries: the speech model's two are asked with a Stop after the first words)
            int steps = 0;
            said.add (tonkori::speech::fetchModel (*tonkori::speech::findModel ("tiny.en"), dir.getChildFile ("speech"), [&steps] (double, const juce::String&) { return ++steps < 3; }));
            return said;
        };
        net::setUnplugged (true);
        const auto off = callers();
        bool all = opened == 0;
        for (auto& s : off) all = all && s.contains ("Unplugged is on");
        check (all, "Unplugged: Claude's transport, the stem models and the speech model are refused, and each says why (" + off.joinIntoString (" / ").substring (0, 300) + ")");

        // the mixer: this Mac's own goes on; another machine's does not
        {
            namespace rme = tonkori::rme;
            rme::Client here, there;
            const bool local = here.start ({ "127.0.0.1", 47004, 49004 });
            const bool remote = there.start ({ "192.168.77.20", 47005, 49005 });
            check (local && ! remote && there.stateText().contains ("Unplugged is on"), "Unplugged: the mixer on this Mac goes on answering; one on another machine is not reached (" + there.stateText() + ")");
            here.stop();
        }
        net::setUnplugged (false);
        const auto on = callers();
        check (opened >= 3 && addresses.contains ("api.anthropic.com") && ! on.joinIntoString (" ").contains ("Unplugged"), "Plugged in: each goes out again, through the gate (" + addresses.joinIntoString (", ").substring (0, 160) + ")");
        net::setStandIns ({});

        // the Assistant
        {
            using Panel = tonkori::ui::AssistantPanel;
            llmtest::Rig r (dir, "unplugged");
            r.put (r.list[0], r.folder);
            r.play ({ llmtest::words ({ "Yes." }) });
            r.make();
            r.props->setValue ("tkAiMode", 2);
            int toClaude = 0;
            Panel::Host h;
            h.key = [] { return juce::String ("test-key"); };
            h.transport = [&toClaude] (const ai::Request&, const std::function<bool()>&) -> ai::Response { ++toClaude; return {}; };
            h.llm = r.service;
            h.sessionOpen = [] { return false; };
            Panel panel (*r.props, h);
            auto* advise = dynamic_cast<juce::TextButton*> (panel.findChildWithID ("assistant.mode.advise"));
            auto* act = dynamic_cast<juce::TextButton*> (panel.findChildWithID ("assistant.mode.act"));
            const bool was = panel.mode() == ai::Mode::advise && advise != nullptr && advise->isEnabled();
            net::setUnplugged (true);
            panel.unpluggedChanged();
            check (was && panel.mode() == ai::Mode::local && act != nullptr && ! advise->isEnabled() && ! act->isEnabled() && advise->getTooltip().contains ("Unplugged is on"),
                   "Unplugged, the Assistant: a mode that was Advise becomes Local; Advise and Act cannot be chosen, and say why");
            panel.setMode (ai::Mode::act);
            check (panel.mode() == ai::Mode::local, "Unplugged, the Assistant: not by any other way either");
            panel.sendText ("Are you there?");
            llmtest::until ([&] { return ! panel.isBusy(); });
            check (toClaude == 0 && panel.transcriptText().contains ("Yes."), "Unplugged, the Assistant: Tonkori LLM goes on answering");
            net::setUnplugged (false);
            panel.unpluggedChanged();
            check (advise->isEnabled() && panel.mode() == ai::Mode::local, "Plugged in again: Advise can be chosen, and is not chosen for you");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }

        // Settings > AI: the switch, and Download into the folder
        {
            TinyServer server;
            llmtest::Rig r (dir, "download");
            server.file = llmtest::Rig::contents (r.list[0]);
            r.list[0].link = server.address (r.list[0].file);
            auto& s = r.make();
            bool asked = false, to = false;
            tonkori::ui::LlmPage page (r.service, {}, [&] (bool on) { asked = true; to = on; net::setUnplugged (on); });
            page.setSize (940, 760);
            auto* sw = dynamic_cast<juce::Button*> (page.findChildWithID ("settings.ai.unplugged"));
            if (sw != nullptr) { sw->setToggleState (true, juce::dontSendNotification); sw->onClick(); }
            page.download (r.list[0]);
            check (asked && to && page.noteShown().contains ("Unplugged is on") && server.ranges().isEmpty(), "Settings > AI: the switch is there; with it on, Download says why it does nothing (" + page.noteShown() + ")");
            if (sw != nullptr) { sw->setToggleState (false, juce::dontSendNotification); sw->onClick(); }
            page.download (r.list[0]);
            llmtest::until ([&] { return page.noteShown().contains ("in place"); });
            check (s.look (r.list[0]).kind == tonkori::llm::Place::Kind::ready && r.folder.getChildFile ("licences").getNumberOfChildFiles (juce::File::findFiles) == 1,
                   "Settings > AI: Download puts the model in the folder, checked, with its licence (" + page.noteShown() + ")");
        }
        net::setUnplugged (false);
    }
}

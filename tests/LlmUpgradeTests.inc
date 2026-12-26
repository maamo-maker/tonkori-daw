// Included after LlmExamTests.inc: group 218's second half (Tonkori LLM, stage 4; docs/prompts/TONKORI-LLM.md, item 23):
//   - the list of models: one with a newer model, a damaged one, a model that needs a newer Tonkori or more memory
//   - looked for once a month when online; with Unplugged on, no request leaves until "Look now", and one after it
//   - a new model beside the old one; he switches; Go Back; a conversation goes on over a switch; nothing of his is touched
#pragma once

#include "llm/Upgrades.h"
#include "net/Gate.h"

namespace llmtest
{
    namespace net = tonkori::net;

    inline juce::String listWith (const llm::Model& m, int engine = 13000, const char* extra = "")
    {
        auto row = llm::rowOf (m);
        row.getDynamicObject()->setProperty ("engine", engine);
        row.getDynamicObject()->setProperty ("about", "A newer model of the same size.");
        return "{\"catalog\":1,\"published\":\"2027-02-01\",\"models\":[" + juce::JSON::toString (row, true) + "]" + extra + "}";
    }

    inline void upgradeTests (const juce::File& dir)
    {
        Rig r (dir, "upgrades");
        auto newer = r.model ("quick-2027-02", llm::Role::quick, "Tonkori LLM, Quick (February 2027)", "newer-quick.gguf", 350000, 4000000000);
        newer.link = "https://example.org/newer-quick.gguf";
        r.put (r.list[0], r.folder); r.put (r.list[1], r.folder);
        r.play ({ words ({ "One." }), words ({ "Two." }), words ({ "Three." }) });
        r.make();
        auto& s = *r.service;
        s.change ([] (llm::Settings& x) { x.model = "quick"; });        // Quick answers, whichever model is in that place

        // ===== the engine's tag is the one that is built
        const auto lock = juce::File (TONKORI_SOURCE_DIR).getChildFile ("deps.lock").loadFileAsString();
        check (llm::engineHere() > 13000 && lock.contains ("at its tag b" + juce::String (llm::engineHere())), "The engine's number in the app is the one that is pinned (" + juce::String (llm::engineHere()) + ")");

        // ===== the list
        juce::String why;
        const auto good = llm::readCatalog (listWith (newer), why);
        check (good && good->models.size() == 1 && good->models[0].model.sha256 == newer.sha256 && good->models[0].engine == 13000 && good->published == "2027-02-01", "The list of models: read, a row at a time " + why);
        check (! llm::readCatalog ("{\"catalog\":1,\"models\":[{\"id\":\"x\"}]}", why) && why.isNotEmpty() && ! llm::readCatalog ("<html>", why) && ! llm::readCatalog (listWith (newer).dropLastCharacters (30), why) && ! llm::readCatalog ("{\"catalog\":2,\"models\":[]}", why),
               "A damaged list, half of one, or another kind of file: refused in a sentence (" + why + ")");
        auto evil = newer; evil.link = "http://example.org/x.gguf";
        check (! llm::readCatalog (listWith (evil), why), "A link that is not https is refused");
        evil = newer; evil.file = "../../x.gguf";
        check (! llm::readCatalog (listWith (evil), why), "and a file name that is a path");
        using Is = llm::Offer::Is;
        auto is = [&] (const juce::String& json, int engine, juce::int64 memory) { const auto c = llm::readCatalog (json, why); if (! c) return Is::here; const auto o = llm::offersOf (*c, s.list(), engine, memory); return o.empty() ? Is::here : o[0].is; };
        check (is (listWith (newer), 13642, 64000000000) == Is::offered, "A newer model that this Mac can run is offered");
        check (is (listWith (newer, 14000), 13642, 64000000000) == Is::needsTonkori && is (listWith (newer), 13642, 4000000000) == Is::needsMemory, "One that needs a newer engine, or more memory than this Mac has, says that instead");
        auto had = r.list[0]; had.link = "https://example.org/quick.gguf";      // a row with no link is refused whole, and would show nothing here
        const auto same = llm::readCatalog (listWith (had), why);
        check (same && same->models.size() == 1 && llm::offersOf (*same, s.list(), 13642, 64000000000).empty(), "What is in the app already is not offered again " + why);

        // ===== the list that is published with the releases
        const auto published = llm::readCatalog (juce::File (TONKORI_SOURCE_DIR).getChildFile ("resources/llm/catalog.json").loadFileAsString(), why);
        check (published && published->models.size() >= 3 && llm::offersOf (*published, llm::models(), llm::engineHere(), 64000000000).empty(), "The list published with this release can be read, and offers nothing that this release does not have " + why);

        // ===== looking for it
        int asked = 0;
        juce::String page = listWith (newer);
        net::StandIns si;
        si.open = [&] (const juce::URL& u, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream>
        {
            ++asked;
            check (u.toString (true).startsWith ("https://github.com/maamo-maker/tonkori-daw/releases/latest/download/catalog.json") && ! u.toString (true).containsChar ('?'), "Looking: one file is asked for, and nothing about him is sent (" + u.toString (true) + ")");
            return page.isEmpty() ? nullptr : std::make_unique<juce::MemoryInputStream> (page.toRawUTF8(), page.getNumBytesAsUTF8(), true);
        };
        net::setStandIns (si);
        auto now = juce::Time (2027, 1, 10, 9, 0);
        llm::Upgrades up (r.service, *r.props, r.local, 13642, 64000000000, [&] { return now; });
        const bool wasUnplugged = net::unplugged();
        net::setUnplugged (true);
        up.lookIfDue ({});
        check (asked == 0 && up.offers().empty(), "Looking: with Unplugged on, never by itself");
        why = up.lookNow ({});
        check (asked == 1 && why.isEmpty() && up.offers().size() == 1 && net::unplugged(), "\"Look now\" opens the gate for that one request, and it is closed again " + why);
        juce::String refused;
        check (net::open (net::What::llmModel, juce::URL ("https://example.org"), juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress), refused) == nullptr && refused.isNotEmpty() && asked == 1, "and nothing else goes out behind it");
        net::setUnplugged (false);
        up.lookIfDue ({});
        check (asked == 1, "Looking: not again the same day");
        now += juce::RelativeTime::days (31);
        up.lookIfDue ({});
        check (asked == 2, "but a month later, by itself");
        now += juce::RelativeTime::days (31);
        page = {};
        up.lookIfDue ({});
        check (asked == 3 && up.offers().size() == 1, "Offline: nothing is said, and the list it had is kept");
        up.lookIfDue ({});
        check (asked == 3, "and it does not try again until the next day");
        now += juce::RelativeTime::days (1.1);
        page = "<html>Sign in to this network</html>";
        why = up.lookNow ({});
        check (why.isNotEmpty() && up.offers().size() == 1, "A page that is not the list is refused, and the one it had is kept (" + why + ")");
        const auto file = dir.getChildFile ("catalog.json");
        file.replaceWithText (listWith (newer, 14000));
        check (up.take (file).isEmpty() && up.offers()[0].is == Is::needsTonkori, "On a Mac that is never online: a list fetched on another one is taken from its file");
        file.replaceWithText (listWith (newer)); up.take (file);
        net::setStandIns ({});
        net::setUnplugged (wasUnplugged);

        // ===== beside the old one; he switches; Go Back
        const auto note = r.folder.getChildFile ("notebook/a note.txt"), book = r.folder.getChildFile ("library/yours/book.txt"), own = r.folder.getChildFile ("exam/My questions.json");
        for (auto& f : { note, book, own }) { f.create(); f.replaceWithText ("his"); }
        check (up.add ("quick-2027-02").isEmpty() && llm::findModel ("quick-2027-02", s.list()) != nullptr && s.chosen()->id == "quick", "Added, it is beside the old one, which goes on answering");
        r.put (newer, r.folder);
        check (s.look (*llm::findModel ("quick-2027-02", s.list())).usable() && s.look (r.list[0]).usable(), "Its file lies beside the old one's");
        SmallSession session;
        auto t = actor (r, session);
        auto o = t->ask ("First");
        check (o.problem.isEmpty() && o.who == "Tonkori LLM, Quick", "Before: " + o.who + " " + o.problem);
        s.unload();
        up.putInPlace ("quick-2027-02", 71.0, 84.0);
        o = t->ask ("Second");
        check (o.problem.isEmpty() && o.who == "Tonkori LLM, Quick (February 2027)" && t->numMessages() == 4 && r.requests()[1].contains ("First") && r.requests()[1].contains ("One."), "He switches in the middle of a conversation, and it goes on (" + o.who + ") " + o.problem);
        const auto grown = up.changes();
        check (grown.size() == 1 && grown[0].from == "quick" && grown[0].to == "quick-2027-02" && std::abs (grown[0].before - 71.0) < 0.1 && std::abs (grown[0].after - 84.0) < 0.1, "How it has grown: the change, its day and its two scores");
        check (s.loadedModel() == "quick-2027-02" && up.canGoBack (llm::Role::quick) && ! up.canGoBack (llm::Role::deep), "Go Back is there for the place that changed");
        {
            // Tonkori closed and opened
            llm::Service again (*r.props, r.service->given(), r.list);
            check (again.chosen()->id == "quick-2027-02" && llm::findModel ("quick-2027-02", again.list()) != nullptr, "The switch holds when Tonkori is opened again");
        }
        s.unload();
        up.goBack (llm::Role::quick);
        o = t->ask ("Third");
        check (o.problem.isEmpty() && o.who == "Tonkori LLM, Quick" && t->numMessages() == 6 && up.changes().size() == 2 && ! up.canGoBack (llm::Role::quick), "Go Back returns to the last one, and the conversation is still whole");
        for (auto& f : { note, book, own }) check (f.loadFileAsString() == "his", "Not touched by any of it: " + f.getFileName());
        check (r.folder.getChildFile (newer.file).existsAsFile(), "A model goes only when he removes it");
        check (up.remove ("quick").isNotEmpty() && r.folder.getChildFile (r.list[0].file).existsAsFile(), "and the one that answers cannot be removed");
        check (up.remove ("quick-2027-02").isEmpty() && ! r.folder.getChildFile (newer.file).existsAsFile() && r.folder.getChildFile (r.list[0].file).existsAsFile(), "He removes the other: its file alone is gone");
    }
}

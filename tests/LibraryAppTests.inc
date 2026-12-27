// Included by EngineSelfTest.cpp after LlmAppTests.inc: group 219's second half, Tonkori LLM's library in the app's own windows
// (the quick program, tests/llm/quick, has no windows and leaves this out):
//   - Window > Tonkori LLM: an answer with its sources, the page beside it, "That's wrong…", "Think longer", the conversations
//     kept, found, opened again and removed, "Use this in the session"
//   - the Assistant in Local: the same under its last answer, and what came from no page is marked
//   - Settings > AI > Library and Notebook; no model's or model maker's name in any of them; the largest text size
#include "ui/LlmWindow.h"
#include "ui/LlmSettings.h"

namespace librarytest
{
    template <typename T> T* childOf (juce::Component& c, const juce::String& id)
    {
        if (c.getComponentID() == id) return dynamic_cast<T*> (&c);
        for (auto* k : c.getChildren()) if (auto* f = childOf<T> (*k, id)) return f;
        return nullptr;
    }

    /** With TONKORI_SHOTS naming a folder, a picture of a window there, twice its size: to look at, not a check. */
    inline void shot (juce::Component& c, const juce::String& name)
    {
        const juce::File dir (juce::SystemStats::getEnvironmentVariable ("TONKORI_SHOTS", {}));
        if (! dir.isDirectory()) return;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        juce::FileOutputStream out (dir.getChildFile (name + ".png"));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), out); }
    }

    inline void appTests (const juce::File& base)
    {
        using llmtest::until;
        const auto dir = base.getChildFile ("library-windows");
        dir.deleteRecursively();
        dir.createDirectory();
        if (! program().existsAsFile()) return;                      // (said in the first half)

        // ===== Window > Tonkori LLM
        {
            Desk d (dir, "window", false);
            d.encyclopedias();
            d.play ({ plan ("music", "Ravel Bolero first performance", "Boléro Ravel création"), plan ("music", "Ravel Bolero first performance", ""), plan ("music", "harmon mute", ""), plan ("music", "Ravel Bolero first performance", "") },
                    { said8 ("**Maurice Ravel** wrote it; it was first performed on 22 November 1928 [1]. Arturo Toscanini played it later."), said8 ("On 22 November 1928 [1]."), said8 ("A hollow metal mute [1]."), said8 ("Your note [1].") });
            d.r.make();
            auto keeper = std::make_shared<llm::LibraryKeeper> (d.library, 200);
            juce::String handed; int messages = 0;
            tonkori::ui::LlmWindow::Host h;
            h.service = d.r.service; h.keeper = keeper; h.conversations = dir.getChildFile ("kept");
            h.useInSession = [&] (const juce::var& m, const juce::String& t) { handed = t; messages = m.size(); };
            auto w = std::make_unique<tonkori::ui::LlmWindow> (h);
            w->setSize (1100, 720);
            const auto q = juce::String::fromUTF8 ("Who wrote Boléro, and when was it first performed?");
            w->sendText (q);
            until ([&] { return ! w->isBusy(); }, 20000);
            auto* one = w->numExchanges() == 1 ? w->exchange (0) : nullptr;
            check (one != nullptr && one->answerText() == "Maurice Ravel wrote it; it was first performed on 22 November 1928 [1]. Arturo Toscanini played it later." && one->foot.isVisible() && one->foot.exchange().sources.size() >= 1 && one->foot.exchange().marks.joinIntoString (";") == "Arturo Toscanini",
                   "Tonkori LLM's window: the answer, its sources under it, and the name no page has marked (" + (one != nullptr ? one->foot.exchange().marks.joinIntoString (";") : juce::String()) + ")");
            check (one != nullptr && one->getHeight() >= one->heightFor (one->getWidth()) && one->foot.getBottom() <= one->getHeight(), "Tonkori LLM's window: nothing of it is cut off");
            if (one != nullptr) one->foot.openSource (0);
            until ([&] { return w->pageText().contains ("The composer, 1930"); });
            check (w->pageShows() && w->pageText().contains ("snare drum repeats one two-bar rhythm") && w->pageText().contains ("The composer, 1930"), "Tonkori LLM's window: a source opens its whole page beside the answer");

            shot (*w, "window");
            // more thought; then what is right, in his words
            if (one != nullptr) if (auto* b = childOf<juce::Button> (one->foot, "answer.longer")) b->onClick();
            until ([&] { return ! w->isBusy() && w->numExchanges() == 2; }, 20000);
            check (w->numExchanges() == 2 && (bool) d.body()["chat_template_kwargs"]["enable_thinking"] && ! childOf<juce::Component> (w->exchange (1)->foot, "answer.longer")->isVisible(), "Tonkori LLM's window: \"Think longer\" asks the same again, once");
            w->exchange (0)->foot.write ("In our own programme note it is 1929.", true);
            until ([&] { return d.library->notebook.all().size() == 1; });
            check (d.library->notebook.all().size() == 1 && d.library->notebook.all()[0].question == q && d.library->notebook.all()[0].correction, "Tonkori LLM's window: \"That's wrong\" keeps his words with the question they answer");

            // kept, found, opened again, handed on, removed
            const auto id = w->openId();
            if (auto* b = childOf<juce::Button> (*w, "llm.new")) b->onClick();
            check (w->numExchanges() == 0 && w->openId().isEmpty() && w->numKept() == 1, "Tonkori LLM's window: a new conversation; the one before it is kept");
            w->sendText ("What is a harmon mute?");
            until ([&] { return ! w->isBusy(); }, 20000);
            if (auto* s = childOf<juce::TextEditor> (*w, "llm.search")) { s->setText ("toscanini", false); s->onTextChange(); }
            check (w->numKept() == 1, "Tonkori LLM's window: the conversations are searched");
            w->openKept (id);
            check (w->numExchanges() == 2 && w->exchange (0)->foot.exchange().sources.size() >= 1, "Tonkori LLM's window: opened again, with its sources");
            if (auto* b = childOf<juce::Button> (*w, "llm.use")) b->onClick();
            check (handed == q && messages == 4, "Tonkori LLM's window: \"Use this in the session\" hands it to the Assistant (" + juce::String (messages) + ")");
            w->sendText ("When was it first performed?");
            until ([&] { return ! w->isBusy(); }, 20000);
            check (d.body()["messages"].size() == 5 && w->numExchanges() == 3 && w->exchange (2)->foot.exchange().sources.size() >= 1 && w->exchange (2)->foot.exchange().sources[0].isNote, "Tonkori LLM's window: it goes on from there, and the note comes first");
            w->removeKept (id);
            check (w->numExchanges() == 0 && ! dir.getChildFile ("kept").getChildFile (id + ".json").exists(), "Tonkori LLM's window: a conversation is removed");
            shot (*w, "window-empty");
            juce::StringArray all; llmtest::wordsOf (*w, all);
            check (llmtest::named (all.joinIntoString (" ")).isEmpty(), "Tonkori LLM's window: no maker's or model's name is shown " + llmtest::named (all.joinIntoString (" ")));
            w = nullptr;
            keeper->stop();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }

        // ===== the Assistant in Local, with the library
        {
            Desk d (dir, "assistant", false);
            d.encyclopedias();
            d.play ({ plan ("music", "Ravel Bolero first performance", ""), plan ("session"), plan ("none") }, { said8 ("On 22 November 1928 [1]; Toscanini followed in 1930."), llmtest::toolCall ("track_detail", "{\"track\"", ":3}"), said8 ("It is at -3.5 dB."), said8 ("Yes.") });
            d.r.make();
            d.r.props->setValue ("tkAiMode", 1);
            auto keeper = std::make_shared<llm::LibraryKeeper> (d.library, 200);
            juce::StringArray ran; juce::String opened;
            tonkori::ui::AssistantPanel::Host h;
            h.tools = [&] { return std::vector<ai::Tool> { llmtest::readTool ("track_detail", ran) }; };
            h.key = [] { return juce::String(); };
            h.llm = d.r.service; h.library = keeper;
            h.sessionOpen = [] { return true; };
            h.openSource = [&] (const llm::Source& s) { opened = s.title; };
            auto p = std::make_unique<tonkori::ui::AssistantPanel> (*d.r.props, h);
            p->sendText (juce::String::fromUTF8 ("When was Boléro first performed?"));
            until ([&] { return ! p->isBusy(); }, 20000);
            check (p->transcriptText().contains ("On 22 November 1928 [1]; Toscanini followed in 1930.\nfrom memory, not checked: Toscanini; 1930") && p->answerFoot().isVisible() && p->answerFoot().exchange().sources.size() >= 1, "The Assistant, Local: what is in no page is said under the answer (" + p->transcriptText().fromLastOccurrenceOf ("\n", false, false) + "), with its sources below");
            shot (*p, "assistant");
            p->answerFoot().openSource (0);
            check (opened == juce::String::fromUTF8 ("Boléro"), "The Assistant, Local: a source opens its page (" + opened + ")");
            p->sendText ("How loud is track 3?");
            until ([&] { return ! p->isBusy(); }, 20000);
            const auto after = p->transcriptText().fromFirstOccurrenceOf ("How loud is track 3?", false, false);
            check (ran.size() == 1 && ! after.contains ("not checked") && p->transcriptText().contains ("[1] " + juce::String::fromUTF8 ("Boléro")) && p->answerFoot().exchange().sources.empty(), "The Assistant, Local: the last answer's pages stay with it as words; one from the session has none");
            p->takeOver (ai::array ({ ai::object ({ { "role", "user" }, { "content", "And before?" } }), ai::object ({ { "role", "assistant" }, { "content", "Before, in another window." } }) }), "And before?");
            check (p->transcriptText().contains ("From the Tonkori LLM window: And before?") && p->transcriptText().contains ("Before, in another window."), "The Assistant, Local: a conversation handed over goes on here");
            p = nullptr;
            keeper->stop();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }

        // ===== Settings > AI > Library: a night's downloads, one after another, with the Mac kept awake
        {
            Desk d (dir, "queue", false);
            d.r.make();
            Publisher p;
            const auto bytes = [] (const juce::File& f) { juce::MemoryBlock b; f.loadFileAsData (b); return b; };
            p.edition ("https://p.test/", "test_en_all_2026-11.zim", bytes (smallShelf ("test_en_all_2026-11.zim")));
            p.edition ("https://p.test/", "test_fr_all_2026-10.zim", bytes (smallShelf ("test_fr_all_2026-10.zim")));
            p.hold = true;
            p.install();
            auto keeper = std::make_shared<llm::LibraryKeeper> (d.library, 100);
            tonkori::ui::LlmSettings s (d.r.service, keeper, [] {}, [] (bool) {}, {}, tonkori::ui::LlmSettings::library);
            s.setSize (960, 640);
            auto* page = s.libraryShown();
            // the page as it stands: the drive may connect after the page was made and before the keeper is asked, and then the buttons are still dim
            until ([&] { page->refreshNow(); auto* b = childOf<juce::Button> (*page, "library.get.encyclopedia-fr"); return b != nullptr && b->isEnabled(); });
            auto press = [&] (const char* id) { auto* b = childOf<juce::Button> (*page, id); if (b == nullptr || ! b->isEnabled()) return false; b->onClick(); return true; };
            check (llm::Awake::count() == 0, "Downloads: nothing keeps the Mac awake while nothing is done");
            const bool first = press ("library.get.encyclopedia-en"), second = press ("library.get.encyclopedia-fr");
            check (first && second && until ([&] { return llm::Awake::count() == 1; }) && page->allWords().contains ("Waits for Encyclopedia, English."), "Downloads: the second is asked for while the first comes, and says what it waits for");
            #if JUCE_MAC
            { juce::ChildProcess c; const bool ran = c.start ("/usr/bin/pmset -g assertions"); const auto said = ran ? c.readAllProcessOutput() : juce::String(); check (llm::Awake::isHeld() && said.contains ("Tonkori: the library"), "Downloads: the system knows that the Mac is kept awake, and for what"); }
            #endif
            shot (s, "library-queue");
            p.go.signal();
            check (until ([&] { page->refreshNow(); const auto w = page->allWords(); return w.contains ("November 2026") && w.contains ("October 2026") && ! w.contains ("Waits for"); }, 20000), "Downloads: one after another, both are there");
            // (the editions are on the drive a moment before the last sentence about them is written: run 458)
            check (until ([&] { page->refreshNow(); return page->allWords().contains ("Encyclopedia, English is on the drive, checked.") && page->allWords().contains ("Encyclopedia, French is on the drive, checked."); }, 20000), "Downloads: and in the morning it says what became of each");
            check (until ([&] { return llm::Awake::count() == 0; }), "Downloads: after the last one the Mac may sleep");
            // Stop is the end of all of it; and one that waits can be let go alone
            d.library->shelves.remove (*d.library->shelves.row ("encyclopedia-en")); d.library->shelves.remove (*d.library->shelves.row ("encyclopedia-fr"));
            keeper->look(); page->refreshNow();
            p.go.reset();
            press ("library.get.encyclopedia-en"); press ("library.get.encyclopedia-fr");
            check (press ("library.wait.encyclopedia-fr") && ! page->allWords().contains ("Waits for"), "Downloads: one that waits is let go");
            press ("library.get.encyclopedia-fr"); press ("library.stop");
            p.go.signal();
            check (until ([&] { page->refreshNow(); return page->allWords().contains ("Stopped."); }, 20000) && ! page->allWords().contains ("Waits for") && ! page->allWords().contains ("October 2026"), "Downloads: Stop stops the one that comes, and the ones that waited are not begun");
            keeper->stop();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }

        // ===== Settings > AI > Library, and Notebook
        {
            Desk d (dir, "pages", false);
            d.encyclopedias();
            d.r.make();
            auto keeper = std::make_shared<llm::LibraryKeeper> (d.library, 100);
            d.library->notebook.add ("How long is the plate?", "The short plate is 1.2 s.", false);
            tonkori::ui::LlmSettings s (d.r.service, keeper, [] {}, [] (bool) {}, {}, tonkori::ui::LlmSettings::library);
            s.setSize (960, 640);
            auto* page = s.libraryShown();
            check (until ([&] { page->refreshNow(); return page->allWords().contains ("November 2026"); }), "Settings > AI > Library: each shelf, and the edition that is here");
            const auto words = page->allWords();
            check (words.contains ("Encyclopedia, English") && words.contains ("CC0") && words.contains ("Found by words alone so far") && words.contains ("Ableton Live") && words.contains ("PDF"), "Settings > AI > Library: licences, what the search model would add, and the makers' manuals");
            page->filesDropped ({ book ("a-book.pdf").getFullPathName() }, 10, 10);
            check (until ([&] { page->refreshNow(); return page->allWords().contains ("3 pages"); }, 15000), "Settings > AI > Library: a book dropped on it is copied, read and listed");
            const float before = tonkori::ui::textScale;
            for (int step : { 0, 3 })
            {
                tonkori::ui::textScale = tonkori::ui::textScaleSteps()[(size_t) step];
                page->refreshNow();
                bool clear = true;
                juce::Array<juce::Rectangle<int>> boxes;
                for (auto* c : page->getChildren()) if (c->isVisible()) boxes.add (c->getBounds());
                for (int i = 0; i < boxes.size(); ++i) { clear = clear && boxes[i].getX() >= 0 && boxes[i].getRight() <= page->getWidth(); for (int k = 0; k < i; ++k) clear = clear && ! boxes[i].intersects (boxes[k]); }
                if (step == 0) { shot (s, "library"); shot (*page, "library-whole"); } else shot (s, "library-largest");
                check (clear && page->getHeight() > 640, "Settings > AI > Library: " + juce::String (boxes.size()) + " buttons, none over another, at " + juce::String (step == 0 ? "the standard" : "the largest") + " text size");
            }
            tonkori::ui::textScale = before;
            s.show (tonkori::ui::LlmSettings::notebook);
            auto* notes = childOf<tonkori::ui::LlmNotebookPage> (s, "settings.ai.notebook");
            check (notes != nullptr && notes->numNotes() == 1, "Settings > AI > Notebook: the notes");
            notes->choose (0);
            shot (s, "notebook");
            s.show (tonkori::ui::LlmSettings::models); shot (s, "models"); s.show (tonkori::ui::LlmSettings::notebook);
            if (auto* e = childOf<juce::TextEditor> (*notes, "notebook.words")) e->setText ("The short plate is 1.4 s.", false);
            if (auto* b = childOf<juce::Button> (*notes, "notebook.keep")) b->onClick();
            check (until ([&] { return d.library->notebook.all ("1.4").size() == 1; }), "Settings > AI > Notebook: a note is changed");
            notes->fill(); notes->choose (0);
            if (auto* b = childOf<juce::Button> (*notes, "notebook.remove")) b->onClick();
            check (until ([&] { return d.library->notebook.all().empty(); }), "Settings > AI > Notebook: and removed");
            juce::StringArray all; llmtest::wordsOf (s, all); all.add (page->allWords());
            check (llmtest::named (all.joinIntoString (" ")).isEmpty(), "Settings > AI: no model's or model maker's name on its pages " + llmtest::named (all.joinIntoString (" ")));
            keeper->stop();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }
    }
}

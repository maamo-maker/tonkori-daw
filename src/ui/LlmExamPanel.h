#pragma once

#include "RowsPage.h"
#include "../llm/Awake.h"
#include "../llm/exam/ExamDesk.h"
#include "../llm/Upgrades.h"

/*  Help > Tonkori LLM > Run the Exam (docs/EXAM.md): a model sits it on this Mac, and the report is written beside the
    models. Three pages: the exam; by ear, where two models' answers stand side by side without their names; and two models
    compared, question by question. */

namespace tonkori::ui
{
    class LlmExamPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host
        {
            std::shared_ptr<llm::Service> service;
            std::shared_ptr<llm::Librarian> library;
            std::shared_ptr<llm::Upgrades> upgrades;
            std::function<std::shared_ptr<llm::exam::ExamDesk>()> desk;          // the sessions its tasks are done in; made when it starts
            juce::String build;
        };
        enum Page { sit, ear, two };

        explicit LlmExamPanel (Host h) : host (std::move (h))
        {
            setComponentID ("llm.exam");
            static const char* const names[] { "The exam", "By ear", "Two models" };
            for (int i = 0; i < 3; ++i)
            {
                auto* b = tabs.add (new juce::TextButton (names[i]));
                b->setComponentID ("llm.exam.page." + juce::String (i));
                b->setClickingTogglesState (true); b->setRadioGroupId (4103);
                b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
                b->onClick = [this, i] { if (tabs[i]->getToggleState()) show ((Page) i); };
                addAndMakeVisible (b);
            }
            auto label = [this] (juce::Label& l, float size, juce::Colour c) { l.setFont (font (size)); l.setColour (juce::Label::textColourId, c); l.setJustificationType (juce::Justification::topLeft); l.setBorderSize ({}); l.setMinimumHorizontalScale (1.0f); addChildComponent (l); };
            label (line, 13.0f, colours::text); label (note, 12.0f, colours::textDim);
            label (question, 15.0f, colours::text); label (count, 12.0f, colours::textDim);
            for (auto* c : { &model, &older, &newer }) { c->setJustificationType (juce::Justification::centredLeft); addChildComponent (c); }
            model.setComponentID ("llm.exam.model");
            model.setTooltip ("The model that sits it. Those whose file is in the folder are listed");
            for (auto [b, text, on] : { std::tuple<juce::ToggleButton*, const char*, bool> { &desk, "The desk", true }, { &world, "The world", true }, { &without, "also without the library", true }, { &byEar, "For your ear", true } })
            { b->setButtonText (text); b->setToggleState (on, juce::dontSendNotification); addChildComponent (b); }
            desk.setTooltip (juce::String ((int) llm::exam::paper().desk.size()) + " tasks in sessions made for it, never yours: facts, changes, short plans, what it must ask first, and what is not there");
            world.setTooltip ("Theory, orchestration, jazz arranging, music history, modern styles, film, recording, and the software whose manual is on your shelf");
            without.setTooltip ("Each general question a second time without the library, which shows what the library is worth");
            byEar.setTooltip ("Twelve open questions. Their answers are kept for the page By ear, where you pick");
            go.setButtonText ("Start"); go.setComponentID ("llm.exam.go");
            go.onClick = [this] { if (running()) work->stop = true; else start(); };
            addChildComponent (go);
            for (auto* t : { &text, &left, &right }) { t->setMultiLine (true); t->setReadOnly (true); t->setScrollbarsShown (true); t->setCaretVisible (false); t->setFont (t == &text ? mono (12.0f) : font (13.5f)); addChildComponent (t); }
            text.setComponentID ("llm.exam.report");
            copy.setButtonText ("Copy"); copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (text.getText()); };
            reveal.setButtonText ("Show the file"); reveal.onClick = [this] { file.revealToUser(); };
            thisOne.setButtonText ("This one"); thisOne.onClick = [this] { picked (leftModel); };
            thatOne.setButtonText ("This one"); thatOne.onClick = [this] { picked (rightModel); };
            neither.setButtonText ("Neither"); neither.onClick = [this] { picked ({}); };
            use.setButtonText ("Put the new one in its place"); use.setComponentID ("llm.exam.use");
            use.onClick = [this] { putInPlace(); };
            for (auto* b : { &copy, &reveal, &thisOne, &thatOne, &neither, &use }) addChildComponent (b);
            for (auto* c : { &older, &newer }) c->onChange = [this] { compared(); };
            model.onChange = [this] { lastReport(); };
            listModels();
            setSize (820, 680);
            tabs[0]->setToggleState (true, juce::dontSendNotification);
            show (sit);
            startTimer (250);
        }
        ~LlmExamPanel() override { work->stop = true; if (work->desk != nullptr) work->desk->close(); }

        bool running() const { return work->running; }
        juce::String reportText() const { return text.getText(); }
        juce::String said() const { return line.getText(); }
        Page page() const noexcept { return shown; }

        void show (Page p)
        {
            shown = p;
            tabs[(int) p]->setToggleState (true, juce::dontSendNotification);
            for (auto* c : std::initializer_list<juce::Component*> { &line, &note, &model, &desk, &world, &without, &byEar, &go }) c->setVisible (p == sit);
            text.setVisible (p != ear);
            copy.setVisible (p != ear); reveal.setVisible (p == sit);
            for (auto* c : std::initializer_list<juce::Component*> { &question, &count, &left, &right, &thisOne, &thatOne, &neither }) c->setVisible (p == ear);
            for (auto* c : std::initializer_list<juce::Component*> { &older, &newer, &use }) c->setVisible (p == two);
            if (p == sit) lastReport(); else if (p == ear) nextByEar(); else compared();
            resized(); repaint();
        }

        /** One model against another: chosen from outside (Settings > AI > Upgrades, "Compare"). */
        void compareWith (const juce::String& oldId, const juce::String& newId)
        {
            listModels();
            older.setSelectedItemIndex (ids.indexOf (oldId), juce::dontSendNotification);
            newer.setSelectedItemIndex (ids.indexOf (newId), juce::dontSendNotification);
            show (two);
        }
        /** Which model is to sit it, chosen from outside. */
        void choose (const juce::String& id) { listModels(); if (ids.contains (id)) model.setSelectedItemIndex (ids.indexOf (id), juce::sendNotificationSync); show (sit); }

        /** Starts, or goes on from where it was stopped. `atMost`: so many of each half (a try, not an exam). */
        void start (int atMost = 0)
        {
            const auto* m = model.getSelectedItemIndex() >= 0 ? llm::findModel (ids[model.getSelectedItemIndex()], host.service->list()) : nullptr;
            if (m == nullptr || running()) return;
            work = std::make_shared<Work>();
            work->running = true;
            work->desk = desk.getToggleState() && host.desk ? host.desk() : nullptr;
            namespace ex = llm::exam;
            ex::Options o;
            o.desk = desk.getToggleState(); o.world = world.getToggleState(); o.withoutLibrary = without.getToggleState(); o.ear = byEar.getToggleState(); o.atMost = atMost; o.build = host.build;
            go.setButtonText ("Stop");
            for (auto* c : std::initializer_list<juce::Component*> { &model, &desk, &world, &without, &byEar }) c->setEnabled (false);
            std::thread ([h = host, w = work, m, o, safe = juce::Component::SafePointer<LlmExamPanel> (this)]() mutable
            {
                const llm::Awake awake ("Tonkori: the exam of Tonkori LLM");
                const ex::Shelf shelf (folderOf (*h.service));
                o.own = shelf.own();
                ex::Result from;
                if (o.atMost == 0) from = shelf.toGoOnFrom (m->sha256, o);
                ex::Desk d;
                if (w->desk != nullptr) d = w->desk->desk();
                juce::String problem;
                auto r = ex::sit (h.service, h.library, *m, w->desk != nullptr ? &d : nullptr, o, from, [w] { return w->stop.load(); },
                                  [w] (const ex::Progress& p) { const juce::ScopedLock sl (w->lock); w->progress = p; w->line = {}; },
                                  [w, &shelf, &o] (const ex::Result& x) { if (o.atMost == 0) shelf.keep (x); const juce::ScopedLock sl (w->lock); w->answered = (int) x.items.size(); },
                                  [w] (const juce::String& l, double f) { const juce::ScopedLock sl (w->lock); w->line = l; w->fraction = f; }, problem);
                // what it said is held to from now on (Service::offered); "Use it anyway" is asked for afresh
                if (r.finished)
                {
                    const auto v = ex::verdict (r);
                    h.service->change ([&] (llm::Settings& s) { auto& e = s.exam[m->id]; if (e.sha256 != m->sha256) e = {}; e.sha256 = m->sha256; if (v.deskAsked) e.desk = v.desk; if (v.worldAsked) e.world = v.world; e.anyway = false; });
                }
                const auto words = ex::report (r);
                const auto f = o.atMost == 0 ? shelf.report (r) : juce::File();
                juce::MessageManager::callAsync ([w, safe, problem, words, f, done = r.finished]
                {
                    w->running = false;
                    if (w->desk != nullptr) { w->desk->close(); w->desk = nullptr; }
                    if (safe != nullptr) safe->ended (problem, words, f, done);
                });
            }).detach();
        }

        static juce::File folderOf (const llm::Service& s) { return llm::exam::folderOf (s); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            if (shown != sit || ! running()) return;
            const juce::ScopedLock sl (work->lock);
            const auto f = work->line.isNotEmpty() ? work->fraction : work->progress.of > 0 ? (double) work->progress.done / work->progress.of : -1.0;
            g.setColour (colours::line); g.fillRect (bar);
            if (f >= 0.0) { g.setColour (colours::accent); g.fillRect (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, f))); }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 12);
            auto top = r.removeFromTop (26);
            for (auto* b : tabs) b->setBounds (top.removeFromLeft (110));
            r.removeFromTop (12);
            auto foot = r.removeFromBottom (28); r.removeFromBottom (10);
            if (shown == sit)
            {
                auto row = r.removeFromTop (28);
                go.setBounds (row.removeFromRight (90)); row.removeFromRight (10);
                model.setBounds (row.removeFromLeft (230)); row.removeFromLeft (12);
                desk.setBounds (row.removeFromLeft (86)); world.setBounds (row.removeFromLeft (92)); without.setBounds (row.removeFromLeft (166)); byEar.setBounds (row.removeFromLeft (110));
                r.removeFromTop (10);
                line.setBounds (r.removeFromTop (36));
                bar = r.removeFromTop (2).toFloat();
                r.removeFromTop (8);
                note.setBounds (r.removeFromTop (34));
                r.removeFromTop (6);
                copy.setBounds (foot.removeFromLeft (80)); foot.removeFromLeft (6);
                reveal.setBounds (foot.removeFromLeft (120));
                text.setBounds (r);
            }
            else if (shown == ear)
            {
                question.setBounds (r.removeFromTop (48));
                count.setBounds (r.removeFromTop (34));
                r.removeFromTop (6);
                auto half = r.removeFromLeft ((r.getWidth() - 12) / 2); r.removeFromLeft (12);
                left.setBounds (half); right.setBounds (r);
                auto a = foot.removeFromLeft (half.getWidth()); foot.removeFromLeft (12);
                thisOne.setBounds (a.removeFromLeft (100)); thatOne.setBounds (foot.removeFromLeft (100));
                neither.setBounds (foot.removeFromRight (100));
            }
            else
            {
                auto row = r.removeFromTop (28);
                older.setBounds (row.removeFromLeft (row.getWidth() / 2 - 6)); row.removeFromLeft (12); newer.setBounds (row);
                r.removeFromTop (10);
                copy.setBounds (foot.removeFromLeft (80)); use.setBounds (foot.removeFromRight (230));
                text.setBounds (r);
            }
        }

    private:
        struct Work
        {
            std::atomic<bool> stop { false }, running { false };
            juce::CriticalSection lock;
            llm::exam::Progress progress;
            juce::String line; double fraction = -1.0; int answered = 0;
            std::shared_ptr<llm::exam::ExamDesk> desk;
        };
        Host host;
        Page shown = sit;
        std::shared_ptr<Work> work = std::make_shared<Work>();
        juce::OwnedArray<juce::TextButton> tabs;
        juce::Label line, note, question, count;
        juce::ComboBox model, older, newer;
        juce::ToggleButton desk, world, without, byEar;
        juce::TextButton go, copy, reveal, thisOne, thatOne, neither, use;
        juce::TextEditor text, left, right;
        juce::StringArray ids;
        juce::File file;
        juce::Rectangle<float> bar;
        // by ear
        std::vector<std::pair<juce::String, juce::String>> waiting;              // the questions both have answered and he has not picked: id, question
        std::map<juce::String, juce::String> answers;                            // "model question": the answer
        juce::String leftModel, rightModel, first, second;

        static juce::String dots() { return juce::String::fromUTF8 ("\xe2\x80\xa6"); }

        void listModels()
        {
            const auto was = model.getSelectedItemIndex() >= 0 ? ids[model.getSelectedItemIndex()] : juce::String();
            const auto seen = host.service->seen();
            ids.clear();
            for (auto* c : { &model, &older, &newer }) c->clear (juce::dontSendNotification);
            auto put = [this] (const llm::Model& m) { ids.add (m.id); for (auto* c : { &model, &older, &newer }) c->addItem (m.name, ids.size()); };
            for (auto role : { llm::Role::quick, llm::Role::deep })
                if (const auto* now = host.service->standing (role)) if (const auto p = seen.places.find (now->id); p == seen.places.end() || p->second.usable() || ! seen.looked) put (*now);
            for (auto& m : host.service->list())
                if (m.role != llm::Role::search && ! ids.contains (m.id)) if (const auto p = seen.places.find (m.id); p != seen.places.end() && p->second.usable()) put (m);
            model.setTextWhenNothingSelected ("No model is here yet"); older.setTextWhenNothingSelected ("The one it is measured against"); newer.setTextWhenNothingSelected ("The other one");
            model.setSelectedItemIndex (juce::jmax (0, ids.indexOf (was)), juce::dontSendNotification);
            if (older.getSelectedItemIndex() < 0 && ids.size() > 0) older.setSelectedItemIndex (0, juce::dontSendNotification);
            if (newer.getSelectedItemIndex() < 0 && ids.size() > 1) newer.setSelectedItemIndex (1, juce::dontSendNotification);
        }

        const llm::Model* chosen (const juce::ComboBox& c) const { return juce::isPositiveAndBelow (c.getSelectedItemIndex(), ids.size()) ? llm::findModel (ids[c.getSelectedItemIndex()], host.service->list()) : nullptr; }

        /** Reads the drive's exam folder on a thread, then does the rest here. */
        template <typename Then> void read (Then then)
        {
            std::thread ([s = host.service, then, safe = juce::Component::SafePointer<LlmExamPanel> (this)]
            {
                const llm::exam::Shelf shelf (folderOf (*s));
                auto all = std::make_shared<std::vector<llm::exam::Result>> (shelf.all());
                auto picks = std::make_shared<std::vector<llm::exam::Shelf::Pick>> (shelf.picks());
                juce::MessageManager::callAsync ([then, safe, all, picks, folder = shelf.folder] { if (safe != nullptr) then (*safe, *all, *picks, folder); });
            }).detach();
        }
        static const llm::exam::Result* newestOf (const std::vector<llm::exam::Result>& all, const llm::Model* m, bool finishedOnly)
        {
            const llm::exam::Result* r = nullptr;
            if (m != nullptr) for (auto& x : all) if (x.sha256 == m->sha256 && (x.finished || ! finishedOnly)) r = &x;
            return r;
        }

        void lastReport()
        {
            if (running()) return;
            const auto* m = chosen (model);
            line.setText (m == nullptr ? juce::String ("Download a model first: Settings > AI > Models.") : juce::String ("Ready."), juce::dontSendNotification);
            note.setText ("Every answer is kept as it comes: stopped, it goes on from there the next time. While you record, it waits. The Assistant does not answer meanwhile, and your notebook is left out, so that your corrections do not answer for the model.", juce::dontSendNotification);
            text.clear(); copy.setEnabled (false); reveal.setEnabled (false); go.setEnabled (m != nullptr); go.setButtonText ("Start");
            read ([m] (LlmExamPanel& p, const std::vector<llm::exam::Result>& all, const std::vector<llm::exam::Shelf::Pick>&, const juce::File& folder)
            {
                if (p.shown != sit || p.running()) return;
                const auto* r = newestOf (all, m, false);
                if (r == nullptr) return;
                p.text.setText (llm::exam::report (*r), false);
                p.file = llm::exam::Shelf (folder).report (*r);
                p.copy.setEnabled (true); p.reveal.setEnabled (p.file.existsAsFile());
                if (! r->finished) p.go.setButtonText ("Go on");
                p.line.setText (r->finished ? "It sat the exam on " + r->when + "." : "Stopped after " + juce::String ((int) r->items.size()) + " answers, on " + r->when + ". It goes on from there.", juce::dontSendNotification);
            });
        }

        void timerCallback() override
        {
            if (! running()) { if (model.getNumItems() == 0 && shown == sit) { listModels(); if (model.getNumItems() > 0) lastReport(); } return; }
            if (shown != sit) return;
            const juce::ScopedLock sl (work->lock);
            const auto& p = work->progress;
            juce::String s;
            if (work->stop) s = "Stopping after this answer";
            else if (work->line.isNotEmpty()) s = work->line;
            else s = juce::String (p.done + 1) + " of " + juce::String (p.of) + (p.secondsLeft > 0 ? ", about " + net::timeWords (p.secondsLeft) + " to go" : juce::String()) + ":  " + p.asking;
            line.setText (s, juce::dontSendNotification);
            repaint (bar.getSmallestIntegerContainer().expanded (1));
        }

        void ended (const juce::String& problem, const juce::String& words, const juce::File& f, bool finished)
        {
            for (auto* c : std::initializer_list<juce::Component*> { &model, &desk, &world, &without, &byEar }) c->setEnabled (true);
            go.setButtonText (finished ? "Start" : "Go on");
            file = f;
            text.setText (words, false);
            line.setText (finished ? "Finished. The report is " + f.getFileName() + ", in the folder \"" + f.getParentDirectory().getFileName() + "\" of " + f.getParentDirectory().getParentDirectory().getFileName() + "."
                          : f == juce::File() && problem.isEmpty() ? juce::String ("A try, and not kept as an exam.")
                          : problem == "Stopped." || problem.isEmpty() ? juce::String ("Stopped. What was answered is kept, and it goes on from there.") : problem, juce::dontSendNotification);
            copy.setEnabled (words.isNotEmpty()); reveal.setEnabled (f.existsAsFile());
            repaint();
            if (onFinished) onFinished();
        }

        //==============================================================================
        void nextByEar()
        {
            question.setText ({}, juce::dontSendNotification); left.clear(); right.clear();
            for (auto* b : { &thisOne, &thatOne, &neither }) b->setEnabled (false);
            count.setText ("Looking", juce::dontSendNotification);
            const auto* a = host.service->standing (llm::Role::quick); const auto* b = host.service->standing (llm::Role::deep);
            if (const auto* o = chosen (older)) if (const auto* n = chosen (newer); n != nullptr && n->id != o->id) { a = o; b = n; }
            read ([a, b] (LlmExamPanel& p, const std::vector<llm::exam::Result>& all, const std::vector<llm::exam::Shelf::Pick>& picks, const juce::File&)
            {
                if (p.shown != ear || a == nullptr || b == nullptr) return;
                p.first = a->id; p.second = b->id;
                p.waiting.clear(); p.answers.clear();
                for (auto* m : { a, b }) if (const auto* r = newestOf (all, m, false)) for (auto& i : r->items) if (i.half == llm::exam::Half::ear && i.answer.isNotEmpty()) p.answers[m->id + " " + i.id] = i.answer;
                int done = 0, one = 0, other = 0;
                for (auto& [id, ask] : llm::exam::paper().ear)
                {
                    if (p.answers.count (a->id + " " + id) == 0 || p.answers.count (b->id + " " + id) == 0) continue;
                    bool has = false;
                    for (auto& x : picks) if (x.question == id && ((x.one == a->id && x.other == b->id) || (x.one == b->id && x.other == a->id))) { has = true; one += x.picked == a->id; other += x.picked == b->id; }
                    if (has) ++done; else p.waiting.emplace_back (id, ask);
                }
                if (p.waiting.empty())
                {
                    p.count.setText (done == 0 ? "Nothing to hear yet. Let both " + a->name + " and " + b->name + " sit the exam with \"For your ear\" ticked, and their answers stand here side by side, without their names."
                                               : "You picked " + a->name + " " + juce::String (one) + " times, " + b->name + " " + juce::String (other) + " times, and neither " + juce::String (done - one - other) + " times.", juce::dontSendNotification);
                    return;
                }
                const bool swap = juce::Random::getSystemRandom().nextBool();
                p.leftModel = swap ? b->id : a->id; p.rightModel = swap ? a->id : b->id;
                const auto& [id, ask] = p.waiting.front();
                p.question.setText (ask, juce::dontSendNotification);
                p.count.setText (juce::String (done + 1) + " of " + juce::String (done + (int) p.waiting.size()) + ".  Two models, in an order drawn by lot. Which answer would you rather have had?", juce::dontSendNotification);
                p.left.setText (p.answers[p.leftModel + " " + id], false); p.right.setText (p.answers[p.rightModel + " " + id], false);
                for (auto* x : { &p.thisOne, &p.thatOne, &p.neither }) x->setEnabled (true);
            });
        }
        void picked (const juce::String& id)
        {
            if (waiting.empty()) return;
            for (auto* b : { &thisOne, &thatOne, &neither }) b->setEnabled (false);
            std::thread ([s = host.service, pick = llm::exam::Shelf::Pick { waiting.front().first, first, second, id }, safe = juce::Component::SafePointer<LlmExamPanel> (this)]
            {
                llm::exam::Shelf (folderOf (*s)).pick (pick);
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->nextByEar(); });
            }).detach();
        }

        //==============================================================================
        void compared()
        {
            if (shown != two) return;
            const auto* o = chosen (older); const auto* n = chosen (newer);
            use.setEnabled (false); copy.setEnabled (false);
            if (o == nullptr || n == nullptr || o->id == n->id) { text.setText ("Choose two models. The one on the right is measured against the one on the left, question by question.", false); return; }
            read ([o, n] (LlmExamPanel& p, const std::vector<llm::exam::Result>& all, const std::vector<llm::exam::Shelf::Pick>&, const juce::File&)
            {
                if (p.shown != two) return;
                const auto* a = newestOf (all, o, true); const auto* b = newestOf (all, n, true);
                juce::StringArray t;
                if (a == nullptr || b == nullptr)
                {
                    t.add ((a == nullptr ? o->name : n->name) + " has not finished the exam yet. Let it sit it on the first page, and come back.");
                    if (a == nullptr && b == nullptr) t.set (0, "Neither has finished the exam yet. Let both sit it on the first page, and come back.");
                }
                else
                {
                    using Is = llm::exam::Comparison::Is;
                    const auto c = llm::exam::compare (*a, *b);
                    t.add (n->name + ", beside " + o->name + ":  " + (c.is == Is::better ? "BETTER" : c.is == Is::worse ? "WORSE" : c.is == Is::same ? "ABOUT THE SAME" : "NOT COMPARED"));
                    t.add ({});
                    t.addArray (c.why);
                    if (c.is != Is::cannotSay)
                    {
                        t.add ({}); t.add ("Both right: " + juce::String (c.both) + ".  Neither: " + juce::String (c.neither) + ".");
                        auto list = [&] (const char* head, const juce::StringArray& which) { t.add ({}); t.add (head); if (which.isEmpty()) t.add ("  none"); for (auto& id : which) for (auto& i : b->items) if (i.id == id && i.library) { t.add ("  " + i.ask); break; } };
                        list ("Only the new one got these right:", c.won);
                        list ("Only the old one got these right:", c.lost);
                    }
                    const bool sameRole = o->role == n->role;
                    p.use.setEnabled (sameRole && p.host.upgrades != nullptr);
                    p.use.setTooltip (sameRole ? juce::String ("From then on it answers. The old one stays where it is, and Go Back returns to it") : juce::String ("Quick and Deep each have their own place"));
                    p.before = llm::exam::share (*a, llm::exam::Half::world).percent (llm::exam::share (*a, llm::exam::Half::world).right);
                    p.after = llm::exam::share (*b, llm::exam::Half::world).percent (llm::exam::share (*b, llm::exam::Half::world).right);
                }
                p.text.setText (t.joinIntoString ("\n"), false);
                p.copy.setEnabled (true);
            });
        }
        double before = -1, after = -1;
        void putInPlace()
        {
            const auto* n = chosen (newer);
            if (n == nullptr || host.upgrades == nullptr) return;
            use.setEnabled (false);
            std::thread ([u = host.upgrades, id = n->id, b = before, a = after, name = n->name, safe = juce::Component::SafePointer<LlmExamPanel> (this)]
            {
                u->putInPlace (id, b, a);
                juce::MessageManager::callAsync ([safe, name] { if (safe != nullptr) { safe->text.moveCaretToEnd(); safe->text.setText (safe->text.getText() + "\n\n" + name + " answers from now on.", false); if (safe->onFinished) safe->onFinished(); } });
            }).detach();
        }
    public:
        std::function<void()> onFinished;                                        // something that others show has changed
    };
}

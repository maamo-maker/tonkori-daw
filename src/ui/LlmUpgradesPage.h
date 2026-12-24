#pragma once

#include "RowsPage.h"
#include "../llm/Awake.h"
#include "../llm/Upgrades.h"
#include "../llm/exam/Sitting.h"
#include "../llm/library/LibraryKeeper.h"
#include "../net/Gate.h"

/*  Settings > AI > Upgrades (docs/prompts/TONKORI-LLM.md, item 23): newer models, what the exam said of those that are here,
    how it has grown, and what of the library has fallen behind. What is shown was read on a thread of its own: a window
    never asks a drive. */

namespace tonkori::ui
{
    /** What the exam said of each model that had the place, one dot a sitting, over the years. */
    struct GrownChart : juce::Component
    {
        struct Dot { juce::String when, name; double right = 0, madeUp = 0; bool deep = false; };
        std::vector<Dot> dots;
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            r.removeFromTop (8.0f);                                  // room for a dot, and for its figure, at the very top
            auto foot = r.removeFromBottom (18.0f); r.removeFromLeft (36.0f); foot.removeFromLeft (36.0f);
            auto y = [&r] (double v) { return r.getBottom() - (float) (v / 100.0) * r.getHeight(); };
            g.setFont (font (11.0f));
            for (int v : { 0, 50, 80, 100 })
            {
                g.setColour (v == 80 ? colours::lineStrong : colours::line); g.drawHorizontalLine (juce::roundToInt (y (v)), r.getX(), r.getRight());
                g.setColour (colours::textFaint); g.drawText (juce::String (v) + " %", juce::Rectangle<float> (0.0f, y (v) - 7.0f, 32.0f, 14.0f), juce::Justification::centredRight);
            }
            const float step = r.getWidth() / (float) juce::jmax (1, (int) dots.size());
            for (const bool deep : { false, true })
            {
                juce::Path p; bool begun = false;
                for (size_t i = 0; i < dots.size(); ++i)
                {
                    if (dots[i].deep != deep) continue;
                    const juce::Point<float> at (r.getX() + step * ((float) i + 0.5f), y (dots[i].right));
                    if (begun) p.lineTo (at); else p.startNewSubPath (at);
                    begun = true;
                }
                g.setColour (deep ? colours::text : colours::warn);
                g.strokePath (p, juce::PathStrokeType (1.5f));
            }
            for (size_t i = 0; i < dots.size(); ++i)
            {
                const auto& d = dots[i];
                const float x = r.getX() + step * ((float) i + 0.5f);
                g.setColour (d.deep ? colours::text : colours::warn);
                g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, y (d.right) }));
                g.drawEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ x, y (d.madeUp) }), 1.2f);
                g.setColour (colours::textDim);
                if (step > 60.0f || i == 0 || i + 1 == dots.size()) g.drawText (d.when.substring (0, 10), juce::Rectangle<float> (juce::jmin (step, 90.0f), foot.getHeight()).withCentre ({ juce::jlimit (r.getX() + 40.0f, r.getRight() - 40.0f, x), foot.getCentreY() }), juce::Justification::centred);
            }
        }
    };

    class LlmUpgradesPage : public RowsPage, private juce::Timer
    {
    public:
        struct Host
        {
            std::shared_ptr<llm::Service> service;
            std::shared_ptr<llm::Upgrades> upgrades;
            std::shared_ptr<llm::LibraryKeeper> keeper;
            std::function<void (const juce::String& model)> exam;                                        // opens the exam for it
            std::function<void (const juce::String& older, const juce::String& newer)> compare;
            std::function<void()> library;                                                               // the Library page
        };
        explicit LlmUpgradesPage (Host h) : host (std::move (h))
        {
            setComponentID ("settings.ai.upgrades");
            build();
            startTimer (700);
        }
        ~LlmUpgradesPage() override { if (job != nullptr) job->stop = true; }

        juce::String note() const { return said; }
        /** Read again from the drive, on a thread. */
        void refresh()
        {
            if (reading.exchange (true)) return;
            std::thread ([h = host, flag = alive, safe = juce::Component::SafePointer<LlmUpgradesPage> (this)]
            {
                auto k = std::make_shared<Known>();
                k->offers = h.upgrades->offers();
                k->when = h.upgrades->whenWords();
                k->changes = h.upgrades->changes();
                k->results = llm::exam::Shelf (llm::exam::folderOf (*h.service)).all();
                for (auto& m : h.service->list()) if (m.role == llm::Role::quick || m.role == llm::Role::deep) k->places[m.id] = h.service->look (m);
                juce::MessageManager::callAsync ([k, flag, safe] { if (safe == nullptr) return; safe->known = *k; safe->reading = false; safe->build(); });
            }).detach();
        }
        void lookNow()
        {
            work ("Looking for newer models", [u = host.upgrades] (Job& j)
            {
                const auto why = u->lookNow ([&j] { return j.stop.load(); });
                if (why.isNotEmpty()) return why;
                int n = 0; for (auto& o : u->offers()) n += o.is == llm::Offer::Is::offered;
                return n == 0 ? juce::String ("Nothing newer.") : n == 1 ? juce::String ("There is a newer model.") : "There are " + juce::String (n) + " newer models.";
            });
        }

    private:
        struct Known
        {
            std::vector<llm::Offer> offers; juce::String when; std::vector<llm::Upgrades::Change> changes; std::vector<llm::exam::Result> results; std::map<juce::String, llm::Place> places;
        };
        Host host;
        Known known;
        std::atomic<bool> reading { false };
        std::shared_ptr<int> alive = std::make_shared<int> (0);
        std::shared_ptr<Job> job;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String said;
        bool wasMoving = false, wasShowing = false, wasUnplugged = false;

        void work (const juce::String& firstLine, std::function<juce::String (Job&)> what)
        {
            if (job != nullptr && ! job->done) return;
            job = std::make_shared<Job>();
            job->say (firstLine, -1.0);
            said = {};
            std::thread ([j = job, what, safe = juce::Component::SafePointer<LlmUpgradesPage> (this)]
            {
                const auto r = what (*j);
                juce::MessageManager::callAsync ([j, r, safe] { j->done = true; if (safe != nullptr) { safe->said = r; safe->refresh(); safe->build(); } });
            }).detach();
            build();
        }

        void download (const llm::Model& m, bool addFirst)
        {
            if (const auto no = net::whyNot (net::What::llmModel); no.isNotEmpty()) { said = no; build(); return; }
            work ({}, [s = host.service, u = host.upgrades, m, addFirst] (Job& j)
            {
                const llm::Awake awake ("Tonkori: a model of Tonkori LLM");
                if (addFirst) if (const auto why = u->add (m.id); why.isNotEmpty()) return why;
                const auto why = s->download (m, [&j] { return j.stop.load(); }, [&j] (const juce::String& line, double f) { j.say (line, f); });
                return why == "cancelled" ? juce::String ("Stopped. What came is kept: Download goes on from there.") : why.isNotEmpty() ? why : m.name + " is in the folder, checked, beside the one that answers now. Let it sit the exam, then compare the two.";
            });
        }

        const llm::exam::Result* newest (const llm::Model& m) const { const llm::exam::Result* r = nullptr; for (auto& x : known.results) if (x.sha256 == m.sha256 && x.finished) r = &x; return r; }

        juce::String examWords (const llm::Model& m) const
        {
            const auto* r = newest (m);
            if (r == nullptr) return "It has not sat the exam on this Mac.";
            const auto v = llm::exam::verdict (*r);
            const auto w = llm::exam::share (*r, llm::exam::Half::world);
            juce::String s = "The exam, " + r->when.substring (0, 10) + ": ";
            if (v.deskAsked) s << "the desk " << (v.desk ? "passed" : "below the marks");
            if (v.worldAsked) s << (v.deskAsked ? "; " : "") << "the world " << (v.world ? "passed" : "below the marks") << " (" << juce::roundToInt (w.percent (w.right)) << " % right, " << juce::roundToInt (w.percent (w.wrong)) << " % made up)";
            return s + ".";
        }

        void build()
        {
            rows.clear();
            const bool working = job != nullptr && ! job->done, offline = net::unplugged();
            auto heading = [&] (const juce::String& t, const juce::String& under) { Row r; r.above = 18; r.words.push_back (words (t, 15.0f, colours::text, true)); if (under.isNotEmpty()) r.words.push_back (words (under, 12.0f, colours::textDim)); return r; };
            {
                Row r; r.above = 0;
                r.words.push_back (words ("Upgrades", 17.0f, colours::text, true));
                r.words.push_back (words ("A newer model goes beside the old one, sits the same exam, and takes its place only when you say so. Your notebook, your library and your own exam questions stay as they are.", 12.5f, colours::textDim));
                rows.push_back (std::move (r));
            }
            if (working || said.isNotEmpty())
            {
                Row r;
                juce::String line = said; double f = -1.0;
                if (working) { const juce::ScopedLock sl (job->lock); line = job->line; f = job->fraction; }
                r.words.push_back (words (line + (f >= 0.0 ? "  (" + juce::String (juce::roundToInt (f * 100.0)) + " %)" : juce::String()), 12.5f, colours::text));
                if (working) r.buttons.push_back (button ("Stop", {}, "upgrades.stop", [this] { if (job != nullptr) job->stop = true; }));
                rows.push_back (std::move (r));
            }
            {
                auto r = heading ("Newer models", known.when + (known.when.isEmpty() ? "" : ". ") + (offline ? "With Unplugged on they are never looked for by itself. \"Look now\" lets this one request out, and nothing else."
                                                                                                              : "Looked for once a month. One small file is asked for, and nothing about you is sent."));
                r.buttons.push_back (button ("Look now", "Asks for the project's list of models that have been tried", "upgrades.look", [this] { lookNow(); }, 0, ! working));
                r.buttons.push_back (button ("I have the list" + juce::String::fromUTF8 ("\xe2\x80\xa6"), "catalog.json, fetched on another computer from the page of Tonkori's releases", "upgrades.file", [this] { chooseList(); }, 0, ! working));
                rows.push_back (std::move (r));
            }
            juce::StringArray listed;
            for (auto& o : known.offers)
            {
                if (o.is == llm::Offer::Is::here) continue;
                Row r; r.rule = true;
                r.words.push_back (words (o.listed.model.name, 13.0f, colours::text, true));
                r.words.push_back (words (o.listed.about, 12.0f, colours::textDim));
                r.words.push_back (words (o.words, 12.0f, o.is == llm::Offer::Is::offered ? colours::textDim : colours::warn));
                if (o.is == llm::Offer::Is::offered) r.buttons.push_back (button ("Download", "Into the folder, beside the others; kept only if it is exactly the file that was tried", "upgrades.get", [this, m = o.listed.model] { download (m, true); }, 0, ! working && ! offline));
                rows.push_back (std::move (r));
                listed.add (o.listed.model.id);
            }
            if (listed.isEmpty() && ! known.when.startsWith ("Not")) { Row r; r.words.push_back (words ("Nothing newer.", 12.5f, colours::textDim)); rows.push_back (std::move (r)); }

            rows.push_back (heading ("On this Mac", {}));
            for (auto& m : host.service->list())
            {
                if (m.role != llm::Role::quick && m.role != llm::Role::deep) continue;
                const auto place = known.places.find (m.id);
                const bool usable = place != known.places.end() && place->second.usable();
                const auto* now = host.service->standing (m.role);
                const bool answers = now != nullptr && now->id == m.id;
                const bool builtIn = llm::findModel (m.id) != nullptr;
                if (! answers && ! usable && builtIn) continue;
                Row r; r.rule = true;
                r.words.push_back (words (m.name, 13.0f, colours::text, true));
                r.words.push_back (words ((answers ? juce::String ("It answers as ") + (m.role == llm::Role::deep ? "Deep" : "Quick") + ". " : juce::String()) + (usable ? examWords (m) : place != known.places.end() ? place->second.words : juce::String()), 12.0f, colours::textDim));
                const auto s = host.service->settings();
                if (const auto e = s.exam.find (m.id); e != s.exam.end() && e->second.sha256 == m.sha256 && ! (e->second.desk && e->second.world))
                {
                    r.words.push_back (words (e->second.anyway ? juce::String ("You use it anyway.") : "So it is not offered for " + juce::String (e->second.desk ? "general questions" : e->second.world ? "work in the session" : "anything") + ".", 12.0f, colours::warn));
                    r.buttons.push_back (button (e->second.anyway ? "Hold to the marks" : "Use it anyway", "The marks are a proposal; the choice is yours", "upgrades.anyway", [this, id = m.id] { host.service->change ([&] (llm::Settings& x) { x.exam[id].anyway = ! x.exam[id].anyway; }); build(); }));
                }
                if (usable) r.buttons.push_back (button ("Exam" + juce::String::fromUTF8 ("\xe2\x80\xa6"), "Let it sit the exam, or see how it did", "upgrades.exam", [this, id = m.id] { if (host.exam) host.exam (id); }));
                if (usable && ! answers && now != nullptr) r.buttons.push_back (button ("Compare" + juce::String::fromUTF8 ("\xe2\x80\xa6"), "Question by question, with the one that answers now; and there it can be put in its place", "upgrades.compare", [this, a = now->id, b = m.id] { if (host.compare) host.compare (a, b); }));
                if (! usable && ! builtIn) r.buttons.push_back (button ("Download", {}, "upgrades.again", [this, m] { download (m, false); }, 0, ! working && ! offline));
                if (usable && ! answers) r.buttons.push_back (button ("Remove" + juce::String::fromUTF8 ("\xe2\x80\xa6"), "Its file, from the drive", "upgrades.remove", [this, m] { removeModel (m); }, 0, ! working));
                rows.push_back (std::move (r));
            }

            {
                auto r = heading ("How it has grown", {});
                for (auto role : { llm::Role::deep, llm::Role::quick })
                    if (host.upgrades->canGoBack (role))
                        r.buttons.push_back (button (role == llm::Role::deep ? "Go Back (Deep)" : "Go Back (Quick)", "The one before it answers again; nothing is removed", role == llm::Role::deep ? "upgrades.back.deep" : "upgrades.back.quick",
                                                     [this, role] { work ("Going back", [u = host.upgrades, role] (Job&) { u->goBack (role); return juce::String ("The one before it answers again."); }); }, 0, ! working));
                auto chart = std::make_unique<GrownChart>();
                for (auto& x : known.results)
                {
                    if (! x.finished) continue;
                    const auto* m = llm::findModel (x.model, host.service->list());
                    const auto w = llm::exam::share (x, llm::exam::Half::world);
                    if (w.asked > 0) chart->dots.push_back ({ x.when, x.name, w.percent (w.right), w.percent (w.wrong), m != nullptr && m->role == llm::Role::deep });
                }
                if (chart->dots.empty()) r.words.push_back (words ("Each finished exam is a dot here: what was right with the library, and under it, open, what was made up.", 12.0f, colours::textDim));
                else { r.words.push_back (words ("Each finished exam: right with the library (filled), made up (open). In ink: Deep. In ochre: Quick. The stronger line is the pass mark, 80 %.", 12.0f, colours::textDim)); r.under = std::move (chart); r.tall = 160; }
                rows.push_back (std::move (r));
                for (auto c = known.changes.rbegin(); c != known.changes.rend(); ++c)
                {
                    Row x;
                    x.words.push_back (words (c->when + ":  " + (c->back ? "back to " : "") + c->toName + (c->back ? ", from " : " took the place of ") + c->fromName
                                              + (c->before >= 0 && c->after >= 0 ? "  (" + juce::String (juce::roundToInt (c->before)) + " % right, then " + juce::String (juce::roundToInt (c->after)) + " %)" : juce::String()), 12.0f, colours::text));
                    rows.push_back (std::move (x));
                }
            }

            {
                juce::StringArray behind;
                const auto lib = host.keeper != nullptr ? host.keeper->seen() : llm::LibraryKeeper::Seen();
                juce::StringArray series;
                if (host.keeper != nullptr)
                {
                    for (auto& i : lib.manuals) if (const auto w = llm::olderManualWords (i.program, i.version, lib.programs); w.isNotEmpty()) behind.addIfNotAlreadyThere (w);
                    for (auto& row : host.keeper->librarian->shelves.list()) if (const auto st = lib.shelves.find (row.id); st != lib.shelves.end() && st->second.edition.isNotEmpty() && row.read != llm::ShelfRow::Read::builtIn) series.add (row.name + ", " + st->second.edition);
                }
                auto r = heading ("The library", behind.isEmpty() ? juce::String ("No manual here is older than its program, as far as the two say.") : behind.joinIntoString (" "));
                if (! series.isEmpty()) r.words.push_back (words ("Shelves on the drive: " + series.joinIntoString ("; ") + ". A newer edition is looked for with Download on the Library page.", 12.0f, colours::textDim));
                r.buttons.push_back (button ("Library" + juce::String::fromUTF8 ("\xe2\x80\xa6"), {}, "upgrades.library", [this] { if (host.library) host.library(); }));
                rows.push_back (std::move (r));
            }
            RowsPage::shown();
            if (auto* p = getParentComponent()) p->childBoundsChanged (this);
        }

        void timerCallback() override
        {
            const bool now = isShowing();
            if (now && ! wasShowing) refresh();
            wasShowing = now;
            if (! now) return;
            const bool moving = job != nullptr && ! job->done;
            if (moving || wasMoving || wasUnplugged != net::unplugged()) if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) build();
            wasMoving = moving; wasUnplugged = net::unplugged();
        }

        void chooseList()
        {
            chooser = std::make_unique<juce::FileChooser> ("The list of models (catalog.json)", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.json");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<LlmUpgradesPage> (this)] (const juce::FileChooser& c)
            {
                if (safe == nullptr || ! c.getResult().existsAsFile()) return;
                safe->said = safe->host.upgrades->take (c.getResult());
                if (safe->said.isEmpty()) safe->said = "The list is read.";
                safe->refresh();
            });
        }
        void removeModel (const llm::Model& m)
        {
            juce::PopupMenu menu;
            menu.addItem (1, "Remove " + m.name + " from the drive (" + llm::gigabytes (m.bytes) + ")");
            menu.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<LlmUpgradesPage> (this), m] (int c)
            {
                if (safe != nullptr && c == 1) safe->work ("Removing " + m.name, [u = safe->host.upgrades, m] (Job&) { const auto why = u->remove (m.id); return why.isEmpty() ? m.name + " is removed." : why; });
            });
        }
    };
}

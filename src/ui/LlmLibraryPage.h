#pragma once

#include "AnswerParts.h"
#include "../llm/Awake.h"
#include "../net/Fetch.h"
#include "../net/Gate.h"

/*  Settings > AI > Library, and Notebook (docs/prompts/TONKORI-LLM.md, items 12 to 15): the shelves that can be had, the
    owner's own books, the manuals of his programs, and the notes he wrote. What is shown is what the keeper last saw: a
    window never asks a drive, and every change is made on a thread of its own. */

namespace tonkori::ui
{
    class LlmLibraryPage : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        explicit LlmLibraryPage (std::shared_ptr<llm::LibraryKeeper> k) : keeper (std::move (k)), librarian (keeper->librarian)
        {
            setComponentID ("settings.ai.library");
            build();
            startTimer (700);
        }
        ~LlmLibraryPage() override { if (job != nullptr) job->stop = true; }

        /** How high it is at this width: the window scrolls it. */
        int heightFor (int width) { setSize (width, juce::jmax (100, getHeight())); layOut (width); return total; }
        void resized() override { layOut (getWidth()); }

        void paint (juce::Graphics& g) override
        {
            for (auto& t : lines)
            {
                g.setColour (t.colour); g.setFont (t.strong ? fontMedium (t.size) : font (t.size));
                g.drawFittedText (t.text, t.box, juce::Justification::topLeft, juce::jmax (1, t.rows), 1.0f);
            }
            g.setColour (colours::line);
            for (auto& r : rules) g.drawHorizontalLine (r.getY(), (float) r.getX(), (float) r.getRight());
            if (dropping) { g.setColour (colours::accent); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 2.0f); }
        }

        bool isInterestedInFileDrag (const juce::StringArray& f) override { for (auto& x : f) if (llm::canRead (juce::File (x))) return true; return false; }
        void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
        void filesDropped (const juce::StringArray& f, int, int) override { dropping = false; repaint(); juce::Array<juce::File> a; for (auto& x : f) a.add (juce::File (x)); addBooks (a); }

        /** The words on the page, for the robot and the tests. */
        juce::String allWords() const { juce::StringArray s; for (auto& t : lines) s.add (t.text); return s.joinIntoString ("\n"); }
        juce::String note() const { return said; }
        void refreshNow() { seen = keeper->seen(); build(); }

        void addBooks (const juce::Array<juce::File>& files)
        {
            work ("Adding", [files, l = librarian] (Job&) { juce::String why; for (auto& f : files) if (const auto w = l->yours.add (f); w.isNotEmpty()) why << w << " "; return why.trim(); });
        }
        void download (const juce::String& id)
        {
            const auto* r = librarian->shelves.row (id);
            if (r == nullptr) return;
            if (const auto no = net::whyNot (net::What::library); no.isNotEmpty()) { said = no; waiting.clear(); goesOn = false; build(); return; }
            // one at a time, in the order they were asked for: two at once from one line take as long, and a turning drive would jump between them
            if (job != nullptr && ! job->done) { if (id != coming) waiting.addIfNotAlreadyThere (id); build(); return; }
            coming = id;
            work ("Downloading " + r->name, [l = librarian, r, k = keeper] (Job& j)
            {
                bool already = false;
                const auto why = l->shelves.download (*r, [&j] { return j.stop.load(); }, [&j, k] (const juce::String& line, double f) { j.say (line, f); }, &already);
                return why == "cancelled" ? juce::String ("Stopped. What came is kept: Download goes on from there.") : why.isNotEmpty() ? why : already ? r->name + " is the newest there is." : r->name + " is on the drive, checked.";
            });
        }

    private:
        struct Job
        {
            std::atomic<bool> stop { false }, done { false };
            juce::CriticalSection lock;
            juce::String line; double fraction = -1.0;
            void say (const juce::String& l, double f) { const juce::ScopedLock sl (lock); line = l; fraction = f; }
        };
        struct Line { juce::String text; float size = 13.0f; juce::Colour colour; bool strong = false; juce::Rectangle<int> box; int rows = 1; };
        struct Button { std::unique_ptr<juce::Component> c; int width = 90; };
        /** A row: its words on the left, its buttons on the right. */
        struct Row { std::vector<Line> words; std::vector<Button> buttons; bool rule = false; int indent = 0, above = 4; };

        std::shared_ptr<llm::LibraryKeeper> keeper;
        std::shared_ptr<llm::Librarian> librarian;
        llm::LibraryKeeper::Seen seen;
        std::vector<Row> rows;
        std::vector<Line> lines;
        std::vector<juce::Rectangle<int>> rules;
        std::shared_ptr<Job> job;
        juce::String coming;                                         // the shelf that is being downloaded
        juce::StringArray waiting;                                   // and those after it
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String said, shownFor;
        int total = 100;
        bool dropping = false;

        void work (const juce::String& first, std::function<juce::String (Job&)> what)
        {
            if (job != nullptr && ! job->done) return;
            job = std::make_shared<Job>();
            job->say (first, -1.0);
            if (! goesOn) said = {};
            std::thread ([j = job, what, k = keeper, safe = juce::Component::SafePointer<LlmLibraryPage> (this)]
            {
                juce::String r;
                { const llm::Awake awake ("Tonkori: the library"); r = what (*j); }
                k->look();
                k->wake();
                juce::MessageManager::callAsync ([j, r, safe] { j->done = true; if (safe != nullptr) safe->finished (r, j->stop); });
            }).detach();
            build();
        }

        Button button (const juce::String& text, const juce::String& tip, const juce::String& id, std::function<void()> f, int width = 0, bool enabled = true)
        {
            auto b = std::make_unique<juce::TextButton> (text);
            b->setTooltip (tip); b->setComponentID (id); b->onClick = std::move (f); b->setEnabled (enabled);
            const int w = width > 0 ? width : juce::GlyphArrangement::getStringWidthInt (font (13.0f), text) + 26;
            return { std::move (b), w };
        }

        /** What became of it is said, and the next one begins; Stop was for all of them. */
        void finished (const juce::String& what, bool stopped)
        {
            said = (goesOn ? said + "\n" : juce::String()) + what;
            coming = {};
            if (stopped) waiting.clear();
            const auto next = waiting[0];
            waiting.remove (0);
            goesOn = next.isNotEmpty();
            refreshNow();
            if (goesOn) download (next);
        }
        bool goesOn = false;                                         // one of several: what was said of the ones before stays

        /** The whole page made again from what was seen: rows are few, and a second is long for a person. */
        void build()
        {
            rows.clear();
            const bool working = job != nullptr && ! job->done;
            const bool offline = net::unplugged();
            auto heading = [&] (const juce::String& t, const juce::String& under) { Row r; r.above = 18; r.words.push_back ({ t, 15.0f, colours::text, true, {}, 1 }); if (under.isNotEmpty()) r.words.push_back ({ under, 12.0f, colours::textDim, false, {}, 1 }); rows.push_back (std::move (r)); };

            {
                Row r; r.above = 0;
                r.words.push_back ({ "Library", 17.0f, colours::text, true, {}, 1 });
                r.words.push_back ({ "What Tonkori LLM looks in before it answers. Each shelf is yours to have or not; all of them stay on the drive, in the folder called library beside the models.", 12.5f, colours::textDim, false, {}, 1 });
                if (seen.looked && ! seen.connected) r.words.push_back ({ seen.library == juce::File() ? "Choose the folder first, under Models." : "Its drive is not connected.", 12.5f, colours::warn, false, {}, 1 });
                rows.push_back (std::move (r));
            }
            if (working || said.isNotEmpty())
            {
                Row r;
                juce::String line = said; double f = -1.0;
                if (working)
                {
                    const juce::ScopedLock sl (job->lock);
                    line = job->line; f = job->fraction;
                }
                if (! working || goesOn) for (auto& l : juce::StringArray::fromLines (said)) if (l.isNotEmpty() && (working || l != said)) r.words.push_back ({ l, 12.5f, working ? colours::textDim : colours::text, false, {}, 1 });
                if (! working && said.containsChar ('\n')) line = {};
                r.words.push_back ({ line + (f >= 0.0 ? "  (" + juce::String (juce::roundToInt (f * 100.0)) + " %)" : juce::String()), 12.5f, colours::text, false, {}, 1 });
                if (working) r.buttons.push_back (button ("Stop", {}, "library.stop", [this] { if (job != nullptr) job->stop = true; }));
                rows.push_back (std::move (r));
            }
            else
            {
                double f = -1.0;
                if (const auto d = keeper->doing (f); d.isNotEmpty()) { Row r; r.words.push_back ({ d + (f >= 0.0 ? "  (" + juce::String (juce::roundToInt (f * 100.0)) + " %)" : juce::String()), 12.5f, colours::textDim, false, {}, 1 }); rows.push_back (std::move (r)); }
            }
            if (seen.looked && ! seen.meaning) { Row r; r.words.push_back ({ "Found by words alone so far. With the small search model (Models, below Deep) passages are found by what they mean too.", 12.0f, colours::textDim, false, {}, 1 }); rows.push_back (std::move (r)); }

            // the shelves
            juce::String group;
            for (auto& s : librarian->shelves.list())
            {
                if (s.group != group) { group = s.group; heading (group, {}); }
                const auto st = seen.shelves[s.id];
                Row r; r.rule = true;
                r.words.push_back ({ s.name, 13.5f, colours::text, true, {}, 1 });
                r.words.push_back ({ s.what, 12.0f, colours::textDim, false, {}, 1 });
                const auto size = llm::sizeWords (st.here && st.bytes > 0 ? st.bytes : s.bytes);
                if (const int place = waiting.indexOf (s.id); place >= 0)
                {
                    const auto* before = librarian->shelves.row (place > 0 ? waiting[place - 1] : coming);
                    r.words.push_back ({ "Waits for " + (before != nullptr ? before->name : juce::String ("what is being done now")) + ".", 12.0f, colours::text, false, {}, 1 });
                }
                r.words.push_back ({ (s.read == llm::ShelfRow::Read::builtIn ? st.words : (st.here ? st.words + (st.edition.isNotEmpty() ? "  " + st.edition + "." : juce::String()) : st.partly ? st.words : juce::String()) + (st.here || st.partly ? "  " : "") + (s.isSeries() && ! st.here ? "About " : "") + size + ".  " + s.licence + ", from " + s.from + "."), 12.0f, st.here ? colours::text : colours::textFaint, false, {}, 1 });
                if (s.read != llm::ShelfRow::Read::builtIn)
                {
                    if (st.here) r.buttons.push_back (button ("Remove", "Takes it off the drive", "library.remove." + s.id, [this, id = s.id] { removeShelf (id); }, 0, ! working && seen.connected));
                    if (const int place = waiting.indexOf (s.id); place >= 0)
                        r.buttons.push_back (button ("Don't wait", "It is not downloaded after the one before it", "library.wait." + s.id, [this, id = s.id] { waiting.removeString (id); build(); }));
                    else if (s.id != coming && (! st.here || s.isSeries()))
                        r.buttons.push_back (button (st.here ? "Newer edition" : st.partly ? "Go on" : "Download", st.here ? "Looks for a newer edition; the one that is here answers until it is whole" : "Onto the drive, checked before it is used; stopped, it goes on from there the next time", "library.get." + s.id, [this, id = s.id] { download (id); }, 0, ! offline && seen.connected));
                }
                if (s.page.isNotEmpty()) r.buttons.push_back (button ("Its page", "Opens " + s.page + " in the browser", "library.page." + s.id, [a = s.page] { juce::String no; net::browse (a, no); }, 0, ! offline));
                rows.push_back (std::move (r));
            }

            // his own
            heading ("Yours", "Any book, score or notes: PDF, EPUB, text, a saved web page, MusicXML, MIDI. Drop them on this page. They are copied onto the drive and never leave it.");
            {
                Row r;
                r.buttons.push_back (button ("Add a book, manual or score" + answers::dots(), {}, "library.add", [this] { choose(); }, 0, ! working && seen.connected));
                r.words.push_back ({ seen.yours.empty() ? juce::String ("Nothing yet.") : juce::String ((int) seen.yours.size()) + (seen.yours.size() == 1 ? " book." : " books."), 12.0f, colours::textDim, false, {}, 1 });
                rows.push_back (std::move (r));
            }
            for (auto& i : seen.yours)
            {
                Row r; r.rule = true;
                r.words.push_back ({ i.title + (i.author.isNotEmpty() ? ", " + i.author : juce::String()), 13.0f, colours::text, false, {}, 1 });
                r.words.push_back ({ i.problem.isNotEmpty() ? i.problem : i.file + (i.pages > 0 ? ", " + juce::String (i.pages) + " pages" : juce::String()) + (i.pictures > 0 ? ", " + juce::String (i.pictures) + " of them pictures, read by the system" : juce::String()), 11.5f, i.problem.isNotEmpty() ? colours::warn : colours::textFaint, false, {}, 1 });
                r.buttons.push_back (button ("Remove", "Takes the copy off the drive", "library.yours.remove", [this, f = i.file] { work ("Removing", [l = librarian, f] (Job&) { return l->yours.remove (f); }); }, 0, ! working && seen.connected));
                rows.push_back (std::move (r));
            }

            // the manuals
            heading ("Manuals", "A question that names a program is looked up in its manual first. Save a maker's PDF, EPUB or web page into the drive's library/manuals folder and it is read in by itself.");
            for (auto& i : seen.manuals)
            {
                Row r; r.rule = true;
                r.words.push_back ({ i.program.isNotEmpty() ? i.label() : i.title, 13.0f, colours::text, true, {}, 1 });
                const auto older = llm::olderManualWords (i.program, i.version, seen.programs);
                r.words.push_back ({ i.problem.isNotEmpty() ? i.problem : i.file + (i.pages > 0 ? ", " + juce::String (i.pages) + " pages" : juce::String()) + (i.confirmed ? juce::String() : i.program.isEmpty() ? juce::String (".  Which program is it for?") : juce::String (".  Is that right?")), 11.5f, i.problem.isNotEmpty() || i.program.isEmpty() ? colours::warn : colours::textFaint, false, {}, 1 });
                if (older.isNotEmpty()) r.words.push_back ({ older, 12.0f, colours::warn, false, {}, 1 });
                r.buttons.push_back (button ("Remove", "Takes it off the drive", "library.manual.remove", [this, f = i.file] { work ("Removing", [l = librarian, f] (Job&) { return l->manuals.remove (f); }); }, 0, ! working && seen.connected));
                r.buttons.push_back (button (i.confirmed ? "Change" + answers::dots() : juce::String ("Yes, or change") + answers::dots(), "Its program and its version", "library.manual.confirm", [this, i] { confirm (i); }, 0, ! working && seen.connected && i.problem.isEmpty()));
                rows.push_back (std::move (r));
            }
            if (! seen.carried.empty())
            {
                heading ("Found on this Mac", "Manuals that your programs brought with them.");
                for (auto& c : seen.carried)
                {
                    Row r; r.rule = true;
                    r.words.push_back ({ c.program, 13.0f, colours::text, true, {}, 1 });
                    r.words.push_back ({ c.file.getFileName(), 11.5f, colours::textFaint, false, {}, 1 });
                    r.buttons.push_back (button ("Add", "Copies it to the drive and reads it in", "library.carried.add", [this, f = c.file] { work ("Adding " + f.getFileName(), [l = librarian, f] (Job&) { return l->manuals.add (f); }); }, 0, ! working && seen.connected));
                    rows.push_back (std::move (r));
                }
            }
            // the makers' pages: the programs on this Mac first
            {
                auto have = [&] (const juce::String& p) { for (auto& i : seen.manuals) if (i.program == p) return true; return false; };
                auto installed = [&] (const juce::String& p) { for (auto& i : seen.programs) if (i.program == p) return i.version; return juce::String(); };
                auto isHere = [&] (const juce::String& p) { for (auto& i : seen.programs) if (i.program == p) return true; return false; };
                for (int round = 0; round < 2; ++round)
                {
                    bool any = false;
                    for (auto& m : librarian->manuals.table())
                    {
                        if (isHere (m.program) != (round == 0) || have (m.program)) continue;
                        if (! any) heading (round == 0 ? "Programs on this Mac, without their manual" : "Other programs", round == 0 ? "Tonkori opens the maker's page; the manual is yours to save into the folder." : juce::String());
                        any = true;
                        Row r; r.rule = true;
                        r.words.push_back ({ m.program + (round == 0 && installed (m.program).isNotEmpty() ? " " + installed (m.program) : juce::String()), 13.0f, colours::text, round == 0, {}, 1 });
                        r.words.push_back ({ m.maker + ": " + m.how, 11.5f, colours::textFaint, false, {}, 1 });
                        if (m.page.isNotEmpty()) r.buttons.push_back (button ("Open the maker's page", m.page, "library.maker", [a = m.page] { juce::String no; net::browse (a, no); }, 0, ! offline));
                        if (m.release.isNotEmpty()) r.buttons.push_back (button ("Download", "An open manual: its newest edition, checked, onto the drive", "library.manual.get", [this, m] { getManual (m); }, 0, ! working && ! offline && seen.connected));
                        rows.push_back (std::move (r));
                    }
                }
            }
            for (auto& r : rows) for (auto& b : r.buttons) addAndMakeVisible (*b.c);
            shownFor = stamp();
            layOut (getWidth());
            if (auto* p = getParentComponent()) p->childBoundsChanged (this);
            repaint();
        }

        void layOut (int width)
        {
            lines.clear(); rules.clear();
            const int w = juce::jmax (200, width - 36);
            int y = 16;
            for (auto& r : rows)
            {
                y += r.above;
                int right = 18 + w;
                int buttonsBottom = y;
                for (auto& b : r.buttons) { right -= b.width; b.c->setBounds (right, y + 2, b.width, 24); right -= 6; buttonsBottom = y + 28; }
                const int room = juce::jmax (120, right - 18 - 8);
                for (auto t : r.words)
                {
                    if (t.text.isEmpty()) continue;
                    const auto f = t.strong ? fontMedium (t.size) : font (t.size);
                    t.rows = juce::jmax (1, (int) std::ceil ((float) juce::GlyphArrangement::getStringWidthInt (f, t.text) * 1.08f / (float) room));
                    const int h = t.rows * (int) std::ceil (f.getHeight() * 1.3f);
                    t.box = { 18, y, room, h };
                    lines.push_back (t);
                    y += h;
                }
                y = juce::jmax (y, buttonsBottom) + 6;
                if (r.rule) rules.push_back ({ 18, y, w, 1 });
            }
            total = y + 24;
            if (getHeight() != total && getWidth() > 0) setSize (getWidth(), total);
        }

        /** What the page depends on, so that it is only made again when something changed (a button being pressed stays). */
        juce::String stamp() const
        {
            juce::String s;
            s << (seen.looked ? 1 : 0) << (seen.connected ? 1 : 0) << (seen.meaning ? 1 : 0) << (net::unplugged() ? 1 : 0) << seen.library.getFullPathName();
            for (auto& [id, x] : seen.shelves) s << id << x.words << x.edition << x.bytes;
            for (auto* l : { &seen.yours, &seen.manuals }) for (auto& i : *l) s << i.file << i.label() << i.problem << (i.confirmed ? 1 : 0) << i.pages;
            for (auto& p : seen.programs) s << p.program << p.version;
            s << (int) seen.carried.size();
            return s;
        }
        void timerCallback() override
        {
            if (! isShowing()) return;
            keeper->watch (true);
            seen = keeper->seen();
            double f = -1.0;
            const bool moving = (job != nullptr && ! job->done) || keeper->doing (f).isNotEmpty();
            if (moving || stamp() != shownFor || wasMoving) { if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) build(); }
            wasMoving = moving;
        }
        bool wasMoving = false;

        void removeShelf (const juce::String& id)
        {
            const auto* r = librarian->shelves.row (id);
            if (r == nullptr) return;
            juce::PopupMenu m;
            m.addItem (1, "Remove " + r->name + " from the drive (" + llm::sizeWords (seen.shelves[id].bytes) + ")");
            m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<LlmLibraryPage> (this), r] (int c)
            {
                if (safe != nullptr && c == 1) safe->work ("Removing " + r->name, [l = safe->librarian, r] (Job&) { l->meaning.forget (r->id); return l->shelves.remove (*r); });
            });
        }
        void getManual (const llm::ManualRow& m)
        {
            work ({}, [l = librarian, m] (Job& j)
            {
                const auto why = l->manuals.download (m, [&j] { return j.stop.load(); }, [&j] (const juce::String& line, double f) { j.say (line, f); });
                return why == "cancelled" ? juce::String ("Stopped. What came is kept.") : why.isNotEmpty() ? why : "The manual of " + m.program + " is on the drive, checked.";
            });
        }
        void choose()
        {
            chooser = std::make_unique<juce::FileChooser> ("Books, manuals, scores or notes", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), llm::readableFiles);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [safe = juce::Component::SafePointer<LlmLibraryPage> (this)] (const juce::FileChooser& c) { if (safe != nullptr && ! c.getResults().isEmpty()) safe->addBooks (c.getResults()); });
        }
        void confirm (const llm::BookFolder::Item& i)
        {
            auto* w = new juce::AlertWindow ("Which program is it for?", i.file, juce::MessageBoxIconType::NoIcon, this);
            juce::StringArray names; for (auto& m : librarian->manuals.table()) names.add (m.program);
            names.sort (true);
            if (i.program.isNotEmpty() && ! names.contains (i.program)) names.insert (0, i.program);
            w->addComboBox ("program", names, "Program");
            if (auto* c = w->getComboBoxComponent ("program")) { c->setEditableText (true); c->setText (i.program, juce::dontSendNotification); }
            w->addTextEditor ("version", i.version, "Version");
            w->addButton ("Keep", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, safe = juce::Component::SafePointer<LlmLibraryPage> (this), file = i.file] (int r)
            {
                if (r != 1 || safe == nullptr) return;
                const auto program = w->getComboBoxComponent ("program")->getText().trim(), version = w->getTextEditorContents ("version").trim();
                safe->work ("Keeping it", [l = safe->librarian, file, program, version] (Job&) { return l->manuals.confirm (file, program, version); });
            }), true);
        }
    };

    //==============================================================================
    /** The notes: found, changed, removed. */
    class LlmNotebookPage : public juce::Component, private juce::ListBoxModel
    {
    public:
        explicit LlmNotebookPage (std::shared_ptr<llm::LibraryKeeper> k) : keeper (std::move (k))
        {
            setComponentID ("settings.ai.notebook");
            auto label = [this] (juce::Label& l, const juce::String& t, float s, juce::Colour c, bool strong = false) { l.setText (t, juce::dontSendNotification); l.setFont (strong ? fontMedium (s) : font (s)); l.setColour (juce::Label::textColourId, c); l.setBorderSize ({}); l.setJustificationType (juce::Justification::topLeft); l.setMinimumHorizontalScale (1.0f); addAndMakeVisible (l); };
            label (title, "Notebook", 17.0f, colours::text, true);
            label (about, "What you put right, and what you asked to have remembered. It is read before the library, and shown as yours. Each note is a plain text file in the drive's notebook folder, with a copy on this Mac.", 12.5f, colours::textDim);
            search.setTextToShowWhenEmpty ("Search", colours::textFaint); search.setFont (font (13.0f)); search.onTextChange = [this] { fill(); }; search.setComponentID ("notebook.search");
            list.setModel (this); list.setRowHeight ((int) std::ceil (font (13.0f).getHeight() * 1.35f + font (11.5f).getHeight() * 1.35f) + 8);
            list.setColour (juce::ListBox::backgroundColourId, colours::panelHi);
            label (question, {}, 13.0f, colours::textDim);
            words.setMultiLine (true); words.setReturnKeyStartsNewLine (true); words.setFont (font (13.5f)); words.setComponentID ("notebook.words");
            auto button = [this] (juce::TextButton& b, const juce::String& t, const char* id, std::function<void()> f) { b.setButtonText (t); b.setComponentID (id); b.onClick = std::move (f); addAndMakeVisible (b); };
            button (fresh, "New note", "notebook.new", [this] { chosen = {}; list.deselectAllRows(); question.setText ("A new note", juce::dontSendNotification); words.clear(); words.grabKeyboardFocus(); enable(); });
            button (save, "Keep", "notebook.keep", [this] { keepIt(); });
            button (remove, "Remove", "notebook.remove", [this] { if (chosen.isNotEmpty()) run ([id = chosen] (llm::Notebook& n) { return n.remove (id); }); });
            label (said, {}, 12.0f, colours::textDim);
            for (auto* c : std::initializer_list<juce::Component*> { &search, &list, &words }) addAndMakeVisible (c);
            fill();
            enable();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (18, 16);
            title.setBounds (r.removeFromTop (answers::lineOf (17.0f)));
            about.setBounds (r.removeFromTop (answers::lineOf (12.5f) * 2 + 6));
            r.removeFromTop (8);
            auto l = r.removeFromLeft (r.getWidth() * 2 / 5); r.removeFromLeft (14);
            search.setBounds (l.removeFromTop (juce::jmax (24, answers::lineOf (13.0f) + 4))); l.removeFromTop (6);
            list.setBounds (l);
            auto bottom = r.removeFromBottom (26);
            fresh.setBounds (bottom.removeFromLeft (92)); bottom.removeFromLeft (6);
            save.setBounds (bottom.removeFromRight (76)); bottom.removeFromRight (6);
            remove.setBounds (bottom.removeFromRight (84)); bottom.removeFromRight (6);
            said.setBounds (bottom.withTrimmedTop (5));
            r.removeFromBottom (6);
            question.setBounds (r.removeFromTop (answers::lineOf (13.0f) * 2)); r.removeFromTop (4);
            words.setBounds (r);
        }

        int numNotes() const { return (int) notes.size(); }
        void choose (int row) { list.selectRow (row); }
        void fill()
        {
            notes = keeper->librarian->notebook.all (search.getText().trim());       // the copies on this Mac's own disk: quick
            list.updateContent(); list.repaint();
        }

    private:
        std::shared_ptr<llm::LibraryKeeper> keeper;
        juce::Label title, about, question, said;
        juce::TextEditor search, words;
        juce::ListBox list;
        juce::TextButton fresh, save, remove;
        std::vector<llm::Note> notes;
        juce::String chosen;

        void enable() { remove.setEnabled (chosen.isNotEmpty()); }
        void keepIt()
        {
            const auto text = words.getText();
            if (text.trim().isEmpty()) return;
            run ([id = chosen, text] (llm::Notebook& n) { return id.isNotEmpty() ? n.change (id, text) : n.add ({}, text, false); });
        }
        void run (std::function<juce::String (llm::Notebook&)> f)
        {
            std::thread ([k = keeper, f, safe = juce::Component::SafePointer<LlmNotebookPage> (this)]
            {
                const auto why = f (k->librarian->notebook);
                k->wake();
                juce::MessageManager::callAsync ([safe, why] { if (safe != nullptr) { safe->said.setText (why.isEmpty() ? juce::String ("Done.") : why, juce::dontSendNotification); safe->chosen = {}; safe->words.clear(); safe->question.setText ({}, juce::dontSendNotification); safe->list.deselectAllRows(); safe->fill(); safe->enable(); } });
            }).detach();
        }
        int getNumRows() override { return (int) notes.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (! juce::isPositiveAndBelow (row, (int) notes.size())) return;
            const auto& n = notes[(size_t) row];
            if (selected) { g.setColour (colours::panel); g.fillRect (0, 0, w, h); }
            auto r = juce::Rectangle<int> (0, 0, w, h).reduced (10, 4);
            g.setColour (colours::text); g.setFont (font (13.0f)); g.drawText (n.words.replace ("\n", " "), r.removeFromTop (answers::lineOf (13.0f)), juce::Justification::centredLeft);
            g.setColour (colours::textFaint); g.setFont (font (11.5f)); g.drawText (n.date() + (n.question.isNotEmpty() ? ", on \"" + n.question + "\"" : juce::String()), r, juce::Justification::centredLeft);
        }
        void selectedRowsChanged (int row) override
        {
            if (! juce::isPositiveAndBelow (row, (int) notes.size())) return;
            const auto& n = notes[(size_t) row];
            chosen = n.id;
            question.setText (n.question.isNotEmpty() ? (n.correction ? "Put right, on: " : "On: ") + n.question : "A note of " + n.date(), juce::dontSendNotification);
            words.setText (n.words, false);
            said.setText ({}, juce::dontSendNotification);
            enable();
        }
    };
}

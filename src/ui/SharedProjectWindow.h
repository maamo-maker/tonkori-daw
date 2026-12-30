#pragma once
// Window > Shared Project: the stems of a song that several people make, each in its maker's name. A row is a part (Lead Vocal,
// Bass...) at the version in use; Every Version shows the rest under it. Listen, bring one into the session, deliver your own.
// Under the list is what was said about the chosen version: notes, requests that are open until somebody has done them, and who
// approves it.
// The work with the network is done on a thread of its own (shared/SharedProject.h); this window asks, and shows what came.

#include <JuceHeader.h>
#include "../shared/SharedProject.h"
#include "Theme.h"

namespace tonkori::ui
{
    class SharedProjectPanel : public juce::Component, private juce::ListBoxModel
    {
    public:
        struct Hooks
        {
            std::function<juce::String()> repository;                                    // the open session's, or empty
            std::function<void (const juce::String&)> setRepository;
            std::function<juce::String()> sessionName, tempoMark;
            std::function<void (std::function<void (std::vector<shared::Outgoing>, juce::String)>)> chooseStems;    // asks, renders, hands over
            std::function<bool (const juce::String& stemId)> inSession;
            std::function<void (const shared::Stem&, int version, const juce::File&)> bringIn;
            std::function<bool (const juce::File&)> listen;                              // false: could not be read
            std::function<void()> stopListening;
            std::function<juce::File()> audioFolder, cacheFolder;
            std::function<void (const juce::String& address)> openPage;
            std::function<double()> playhead;                                            // seconds
            std::function<void (double)> goTo;
        };

        explicit SharedProjectPanel (Hooks h) : hooks (std::move (h))
        {
            setComponentID ("shared.panel");
            for (auto* l : { &title, &where, &said, &detail }) addAndMakeVisible (l);
            title.setFont (font (17.0f, true));
            where.setFont (font (12.0f)); said.setFont (font (12.0f)); detail.setFont (font (12.0f));
            detail.setJustificationType (juce::Justification::topLeft);
            detail.setMinimumHorizontalScale (1.0f);
            for (auto* b : { &look, &deliver, &every, &listenTo, &bring, &use, &connect, &begin, &getToken, &leave, &note, &ask, &approve, &done }) addAndMakeVisible (b);
            every.setClickingTogglesState (true);
            every.onClick = [this] { fill(); };
            look.onClick = [this] { lookAgain(); };
            deliver.onClick = [this] { deliverStems(); };
            listenTo.onClick = [this] { listenOrStop(); };
            bring.onClick = [this] { withAudio ([this] (const shared::Stem& s, const juce::File& f) { if (hooks.bringIn) hooks.bringIn (s, project.versionOf (s), f); say ((s.byName.isNotEmpty() ? s.byName : s.by) + "'s " + s.part + " is in the session"); list.repaint(); }); };
            use.onClick = [this] { useThis(); };
            connect.onClick = [this] { connectNow(); };
            begin.onClick = [this] { beginHere(); };
            getToken.onClick = [this] { tokenMenu(); };
            leave.onClick = [this] { if (hooks.setRepository) hooks.setRepository ({}); store.reset(); project = {}; joined = false; say ({}); fill(); arrange(); };
            leave.setTooltip ("This session no longer belongs to the shared project. Nothing in the project changes");
            use.setTooltip ("Everyone in the project then gets this version. Its owner's to say");
            for (auto* f : { &repoBox, &tokenBox }) { addAndMakeVisible (f); f->setFont (font (13.0f)); f->setIndents (6, 5); f->onReturnKey = [this] { connectNow(); }; }
            tokenBox.setPasswordCharacter (juce::juce_wchar (0x2022));
            repoBox.setTextToShowWhenEmpty ("owner/name, or its address", colours::textFaint);
            tokenBox.setTextToShowWhenEmpty (shared::keptToken().isNotEmpty() ? "the one kept in the keychain" : "a GitHub token", colours::textFaint);
            addAndMakeVisible (words);
            words.setModel (&talk);
            words.setRowHeight (24);
            words.setColour (juce::ListBox::backgroundColourId, colours::lane);
            addAndMakeVisible (wordBox);
            wordBox.setFont (font (13.0f)); wordBox.setIndents (6, 5);
            wordBox.setTextToShowWhenEmpty ("Say something about this version", colours::textFaint);
            wordBox.onReturnKey = [this] { speak (shared::Word::Kind::note); };
            wordBox.onTextChange = [this] { enable(); };
            addAndMakeVisible (here);
            here.setTooltip ("The note keeps the place in the song where the cursor is. A double-click on it goes back there");
            note.onClick = [this] { speak (shared::Word::Kind::note); };
            ask.onClick = [this] { speak (shared::Word::Kind::request); };
            ask.setTooltip ("A request stays open, for everyone to see, until somebody has done it");
            approve.onClick = [this]
            {
                const auto* s = chosen();
                if (s != nullptr && store != nullptr) speak (project.approves (store->me().account, s->id) ? shared::Word::Kind::withdrawn : shared::Word::Kind::approval);
            };
            approve.setTooltip ("Everyone sees that you approve this version. You can take it back");
            done.onClick = [this] { speak (shared::Word::Kind::done); };
            done.setTooltip ("The chosen request has been done");
            addAndMakeVisible (list);
            list.setModel (this);
            list.setRowHeight (26);
            list.setColour (juce::ListBox::backgroundColourId, colours::lane);
            setSize (860, 620);
            sessionChanged();
        }

        ~SharedProjectPanel() override
        {
            if (hooks.stopListening) hooks.stopListening();
            list.setModel (nullptr);
            words.setModel (nullptr);
            stopWork = true;
            if (worker.joinable()) worker.join();
        }

        /** Another session, or this one for the first time. */
        void sessionChanged()
        {
            store.reset(); project = {}; joined = false;
            const auto r = hooks.repository ? hooks.repository() : juce::String();
            repoBox.setText (r, juce::dontSendNotification);
            fill(); arrange();
            if (r.isNotEmpty() && shared::keptToken().isNotEmpty()) connectNow();
        }

        void connectNow()
        {
            const auto repo = shared::Store::repositoryFrom (repoBox.getText());
            if (repo.isEmpty()) { say ("Type the repository as owner/name, or paste its address."); return; }
            const auto typed = tokenBox.getText().trim();
            const auto token = typed.isNotEmpty() ? typed : shared::keptToken();
            auto s = std::make_shared<shared::Store> (repo, token, hooks.cacheFolder ? hooks.cacheFolder().getChildFile (repo.replaceCharacter ('/', ' ')) : juce::File());
            work ("Connecting", [s] (const shared::Step&) { return s->connect(); }, [this, s, repo, typed] (const juce::String& wrong)
            {
                if (wrong.isNotEmpty()) { say (wrong); return; }
                if (typed.isNotEmpty()) { shared::keepToken (typed); tokenBox.clear(); tokenBox.setTextToShowWhenEmpty ("the one kept in the keychain", colours::textFaint); }
                store = s; joined = s->hasProject(); project = s->get();
                if (joined && hooks.setRepository) hooks.setRepository (repo);
                say (joined ? juce::String() : s->isOwner() ? juce::String ("There is no project in this repository yet.") : "There is no project here yet. " + s->get().owner + " has to begin it.");
                fill(); arrange();
            });
        }

        void lookAgain()
        {
            if (store == nullptr) { connectNow(); return; }
            auto s = store;
            work ("Looking", [s] (const shared::Step&) { return s->refresh(); }, [this] (const juce::String& wrong) { take (wrong, "Up to date"); });
        }

        void deliverStems()
        {
            if (store == nullptr || ! joined || busy || ! hooks.chooseStems) return;
            hooks.chooseStems ([safe = juce::Component::SafePointer<SharedProjectPanel> (this)] (std::vector<shared::Outgoing> stems, juce::String note)
            {
                if (safe == nullptr || stems.empty() || safe->store == nullptr) return;
                auto s = safe->store;
                auto out = std::make_shared<std::vector<shared::Outgoing>> (std::move (stems));
                safe->work ("Delivering", [s, out, note] (const shared::Step& step)
                {
                    const auto wrong = s->deliver (*out, note, step);
                    for (auto& o : *out) o.audio.deleteFile();                       // (rendered for the purpose)
                    return wrong;
                }, [safe, n = out->size()] (const juce::String& wrong) { if (safe) safe->take (wrong, juce::String ((int) n) + (n == 1 ? " stem delivered" : " stems delivered")); });
            });
        }

        /** Says what is typed (a note, a request), or approves, or that the chosen request is done. */
        void speak (shared::Word::Kind kind)
        {
            const auto* s = chosen();
            if (s == nullptr || store == nullptr || busy) return;
            shared::Word w;
            w.kind = kind;
            w.stem = s->id;
            if (kind == shared::Word::Kind::note || kind == shared::Word::Kind::request)
            {
                w.text = wordBox.getText().trim();
                if (w.text.isEmpty()) { say ("Type what you want to say first."); return; }
                if (here.getToggleState() && hooks.playhead) w.seconds = hooks.playhead();
            }
            if (kind == shared::Word::Kind::done)
            {
                const auto* asked = chosenWord();
                if (asked == nullptr) return;
                w.answers = asked->id;
            }
            auto st = store;
            static const char* const said[] = { "Everyone can read it", "Asked. It stays open until somebody has done it", "Done", "You approve this version", "You no longer approve this version" };
            work ("Sending", [st, w] (const shared::Step&) { return st->say (w); }, [this, kind] (const juce::String& wrong)
            {
                if (wrong.isEmpty() && (kind == shared::Word::Kind::note || kind == shared::Word::Kind::request)) wordBox.clear();
                take (wrong, said[(int) kind]);
            });
        }

        // (for the robot and the tests)
        void write (const juce::String& text, bool atPlayhead) { wordBox.setText (text, true); here.setToggleState (atPlayhead, juce::dontSendNotification); enable(); }
        int wordsShown() const { return (int) talk.rows.size(); }
        void selectWord (int i) { words.selectRow (i); }
        bool isBusy() const                     { return busy; }
        juce::String saidText() const           { return said.getText(); }
        bool isJoined() const                   { return joined; }
        const shared::Project& shown() const    { return project; }
        void type (const juce::String& repo, const juce::String& token) { repoBox.setText (repo); tokenBox.setText (token); }
        void select (const juce::String& part)  { for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].part == part) { list.selectRow (i); return; } }
        juce::Button& button (const juce::String& name) { for (auto* b : { &look, &deliver, &every, &listenTo, &bring, &use, &connect, &begin, &note, &ask, &approve, &done }) if (b->getButtonText() == name) return *b; return look; }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            if (busy && proportion >= 0.0)
            {
                auto r = progressLine().toFloat();
                g.setColour (colours::line); g.fillRect (r);
                g.setColour (colours::text); g.fillRect (r.withWidth (r.getWidth() * (float) juce::jlimit (0.0, 1.0, proportion)));
            }
        }

        void resized() override { arrange(); }

    private:
        struct Row { juce::String part, id; bool older = false; };

        Hooks hooks;
        std::shared_ptr<shared::Store> store;
        shared::Project project;
        bool joined = false, busy = false;
        double proportion = -1.0;
        std::vector<Row> rows;
        juce::File listening;
        std::thread worker;
        std::atomic<bool> stopWork { false };
        juce::Label title, where, said, detail;
        juce::TextButton look { "Look Again" }, deliver { "Deliver Stems..." }, every { "Every Version" }, listenTo { "Listen" }, bring { "Bring In" }, use { "Use This Version" },
                         connect { "Connect" }, begin { "Begin a Project Here" }, getToken { "Get a Token..." }, leave { "Leave" };
        juce::TextButton note { "Note" }, ask { "Ask for It" }, approve { "Approve" }, done { "Done" };
        juce::ToggleButton here { "At the cursor" };
        juce::TextEditor repoBox, tokenBox, wordBox;
        juce::ListBox list, words;

        /** What was said about the chosen version: its notes and requests, and the requests about older ones that are still open. */
        struct Talk : public juce::ListBoxModel
        {
            explicit Talk (SharedProjectPanel& p) : owner (p) {}
            SharedProjectPanel& owner;
            std::vector<juce::String> rows;

            int getNumRows() override { return (int) rows.size(); }
            void selectedRowsChanged (int) override { owner.enable(); }
            void listBoxItemDoubleClicked (int i, const juce::MouseEvent&) override
            {
                if (i >= 0 && i < (int) rows.size())
                    if (const auto* w = owner.project.findWord (rows[(size_t) i]); w != nullptr && w->seconds >= 0.0 && owner.hooks.goTo) owner.hooks.goTo (w->seconds);
            }
            juce::String getTooltipForRow (int i) override
            {
                const auto* w = i >= 0 && i < (int) rows.size() ? owner.project.findWord (rows[(size_t) i]) : nullptr;
                return w != nullptr ? w->text : juce::String();
            }
            void paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool selected) override { if (i >= 0 && i < (int) rows.size()) owner.paintWord (rows[(size_t) i], g, w, h, selected); }
        };
        Talk talk { *this };

        const shared::Word* chosenWord() const
        {
            const int i = words.getSelectedRow();
            return i >= 0 && i < (int) talk.rows.size() ? project.findWord (talk.rows[(size_t) i]) : nullptr;
        }

        void fillTalk()
        {
            const auto was = chosenWord() != nullptr ? chosenWord()->id : juce::String();
            talk.rows.clear();
            if (const auto* s = chosen())
            {
                std::vector<const shared::Word*> all = project.said (s->id);
                for (auto* r : project.openRequests (s->part)) if (r->stem != s->id) all.push_back (r);
                std::stable_sort (all.begin(), all.end(), [] (auto* a, auto* b) { return a->at < b->at; });
                for (auto* w : all) talk.rows.push_back (w->id);
            }
            words.updateContent();
            words.deselectAllRows();
            for (int i = 0; i < (int) talk.rows.size(); ++i) if (talk.rows[(size_t) i] == was) words.selectRow (i);
            if (was.isEmpty() && ! talk.rows.empty()) words.scrollToEnsureRowIsOnscreen ((int) talk.rows.size() - 1);
            words.repaint();
        }

        static juce::String clock (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2) + "." + juce::String ((int) (s * 10.0) % 10); }

        void paintWord (const juce::String& id, juce::Graphics& g, int w, int h, bool selected)
        {
            const auto* x = project.findWord (id);
            if (x == nullptr) return;
            if (selected) { g.setColour (colours::selection); g.fillRect (0, 0, w, h); }
            g.setColour (colours::line); g.fillRect (0, h - 1, w, 1);
            const bool request = x->kind == shared::Word::Kind::request;
            const auto* by = request ? project.doneBy (*x) : nullptr;
            auto r = juce::Rectangle<int> (w, h).reduced (8, 0);
            auto state = r.removeFromRight (150), at = r.removeFromLeft (52), who = r.removeFromLeft (120), place = r.removeFromLeft (62);
            g.setFont (mono (11.0f));
            g.setColour (colours::textDim);
            g.drawText (when (x->at), at, juce::Justification::centredLeft);
            if (x->seconds >= 0.0) g.drawText (clock (x->seconds), place, juce::Justification::centredLeft);
            g.setFont (font (12.5f));
            g.setColour (x->verified() ? colours::text : colours::warn);
            g.drawText ((x->byName.isNotEmpty() ? x->byName : x->by) + (x->verified() ? "" : " ?"), who, juce::Justification::centredLeft, true);
            g.setColour (by != nullptr ? colours::textFaint : colours::text);
            const auto* s = project.find (x->stem);
            const bool older = s != nullptr && chosen() != nullptr && s->id != chosen()->id;
            g.drawText ((older ? "(v" + juce::String (project.versionOf (*s)) + ") " : juce::String()) + x->text, r, juce::Justification::centredLeft, true);
            if (request)
            {
                g.setFont (font (12.0f));
                g.setColour (by != nullptr ? colours::textFaint : colours::warn);
                g.drawText (by != nullptr ? "done by " + (by->byName.isNotEmpty() ? by->byName : by->by) : juce::String ("asked for"), state.withTrimmedLeft (10), juce::Justification::centredLeft, true);
            }
        }

        juce::Rectangle<int> progressLine() const { return getLocalBounds().reduced (14).removeFromBottom (24).removeFromBottom (2); }

        void say (const juce::String& t) { said.setText (t, juce::dontSendNotification); said.setColour (juce::Label::textColourId, colours::textDim); }

        void take (const juce::String& wrong, const juce::String& well)
        {
            if (store != nullptr) { project = store->get(); joined = store->hasProject(); }
            say (wrong == "cancelled" ? juce::String ("Stopped. Nothing was delivered.") : wrong.isNotEmpty() ? wrong : well);
            fill(); arrange();
        }

        /** One thing at a time, off the message thread; what it gives comes back on it. */
        void work (const juce::String& name, std::function<juce::String (const shared::Step&)> job, std::function<void (const juce::String&)> then)
        {
            if (busy) return;
            if (worker.joinable()) worker.join();
            busy = true; proportion = -1.0; stopWork = false;
            say (name + "...");
            enable();
            juce::Component::SafePointer<SharedProjectPanel> safe (this);
            worker = std::thread ([this, safe, job = std::move (job), then = std::move (then)]
            {
                double last = 0;
                const auto wrong = job ([this, safe, &last] (const juce::String& doing, double p)
                {
                    const double now = juce::Time::getMillisecondCounterHiRes();
                    if (now - last > 80.0 || p >= 1.0)
                    {
                        last = now;
                        juce::MessageManager::callAsync ([safe, doing, p] { if (safe && safe->busy) { safe->say (doing + (p > 0 ? "  " + juce::String (juce::roundToInt (p * 100)) + " %" : juce::String())); safe->proportion = p; safe->repaint (safe->progressLine()); } });
                    }
                    return ! stopWork.load();
                });
                juce::MessageManager::callAsync ([safe, wrong, then] { if (safe) { safe->busy = false; safe->repaint(); then (wrong); safe->enable(); } });
            });
        }

        void withAudio (std::function<void (const shared::Stem&, const juce::File&)> then)
        {
            const auto* s = chosen();
            if (s == nullptr || store == nullptr || ! hooks.audioFolder) return;
            const auto stem = *s;
            // (named by us, never by what somebody else wrote: the part made safe, the version, and the start of its own mark)
            const auto to = hooks.audioFolder().getChildFile (juce::File::createLegalFileName (stem.part).substring (0, 60) + " v" + juce::String (project.versionOf (stem)) + " " + stem.id.substring (0, 6)
                                                              + (stem.file.endsWithIgnoreCase (".wav") ? ".wav" : ".flac"));
            auto st = store;
            work ("Fetching " + stem.part, [st, stem, to] (const shared::Step& step) { return st->fetch (stem, to, step); },
                  [this, stem, to, then] (const juce::String& wrong) { if (wrong.isNotEmpty()) say (wrong == "cancelled" ? juce::String ("Stopped") : wrong); else { say ({}); then (stem, to); } });
        }

        void listenOrStop()
        {
            if (listening != juce::File()) { if (hooks.stopListening) hooks.stopListening(); listening = juce::File(); enable(); return; }
            withAudio ([this] (const shared::Stem& s, const juce::File& f)
            {
                if (hooks.listen && hooks.listen (f)) { listening = f; say (s.part + ", " + (s.byName.isNotEmpty() ? s.byName : s.by)); }
                else say (s.part + " could not be played");
                enable();
            });
        }

        void useThis()
        {
            const auto* s = chosen();
            if (s == nullptr || store == nullptr) return;
            auto st = store;
            const auto part = s->part, id = s->id;
            work ("Choosing", [st, part, id] (const shared::Step&) { return st->choose (part, id); }, [this, part] (const juce::String& wrong) { take (wrong, "Everyone gets this version of " + part + " now"); });
        }

        void beginHere()
        {
            if (store == nullptr) return;
            auto s = store;
            const auto name = hooks.sessionName ? hooks.sessionName() : juce::String ("Song");
            work ("Beginning", [s, name] (const shared::Step&) { return s->start (name); }, [this, s] (const juce::String& wrong)
            {
                if (wrong.isEmpty() && hooks.setRepository) hooks.setRepository (s->repository());
                take (wrong, "The project is there. Deliver the first stems, or ask others to join");
            });
        }

        void tokenMenu()
        {
            juce::PopupMenu m;
            m.addSectionHeader ("On GitHub, in the browser");
            m.addItem ("For your own repository (contents: read and write)", [this] { if (hooks.openPage) hooks.openPage ("https://github.com/settings/personal-access-tokens/new"); });
            m.addItem ("For one that somebody else owns (scope: repo)", [this] { if (hooks.openPage) hooks.openPage ("https://github.com/settings/tokens/new?scopes=repo&description=Tonkori%20DAW"); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (getToken));
        }

        const shared::Stem* chosen() const
        {
            const int i = list.getSelectedRow();
            return i >= 0 && i < (int) rows.size() ? project.find (rows[(size_t) i].id) : nullptr;
        }

        void fill()
        {
            const auto was = chosen() != nullptr ? chosen()->id : juce::String();
            rows.clear();
            for (auto& part : project.parts())
            {
                const auto* now = project.current (part);
                if (now == nullptr) continue;
                rows.push_back ({ part, now->id, false });
                if (every.getToggleState())
                {
                    auto v = project.versions (part);
                    for (auto it = v.rbegin(); it != v.rend(); ++it) if (*it != now) rows.push_back ({ part, (*it)->id, true });
                }
            }
            list.updateContent();
            for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].id == was) list.selectRow (i);
            list.repaint();
            title.setText (joined ? project.name : juce::String ("Shared Project"), juce::dontSendNotification);
            where.setText (joined && store != nullptr ? store->repository() + "   you are " + store->me().name : juce::String ("Stems of one song, from several people, in a private GitHub repository"), juce::dontSendNotification);
            where.setColour (juce::Label::textColourId, colours::textDim);
            tell(); fillTalk(); enable();
        }

        void tell()
        {
            juce::StringArray t;
            if (const auto* s = chosen())
            {
                const auto who = s->byName.isNotEmpty() ? s->byName : s->by;
                t.add (who + (s->role.isNotEmpty() ? ": " + s->role : juce::String()) + (s->note.isNotEmpty() ? ". " + s->note : juce::String()));
                if (const auto* p = project.find (s->replaces)) t.add ("Follows version " + juce::String (project.versionOf (*p)) + " by " + (p->byName.isNotEmpty() ? p->byName : p->by));
                if (! s->verified()) t.add (s->committedBy.isNotEmpty() ? "GitHub says " + s->committedBy + " put this here, not " + s->by : juce::String ("Who put this here is not known yet"));
                if (const auto names = project.approvedBy (s->id); ! names.isEmpty()) t.add ("Approved by " + names.joinIntoString (", "));
                if (hooks.tempoMark && s->tempo.isNotEmpty() && s->tempo != hooks.tempoMark()) t.add ("Made to another tempo map than this session's");
            }
            detail.setText (t.joinIntoString ("\n"), juce::dontSendNotification);
            detail.setColour (juce::Label::textColourId, colours::text);
        }

        void enable()
        {
            const auto* s = chosen();
            const bool own = store != nullptr && store->isOwner();
            for (auto* b : { &look, &deliver, &connect, &leave }) b->setEnabled (! busy);
            begin.setEnabled (! busy && own);
            bring.setEnabled (! busy && s != nullptr);
            listenTo.setEnabled (listening != juce::File() || (! busy && s != nullptr));
            listenTo.setButtonText (listening != juce::File() ? "Stop" : "Listen");
            const auto* now = s != nullptr ? project.current (s->part) : nullptr;
            const bool typed = wordBox.getText().trim().isNotEmpty();
            note.setEnabled (! busy && s != nullptr && typed);
            ask.setEnabled (! busy && s != nullptr && typed);
            const auto me = store != nullptr ? store->me().account : juce::String();
            approve.setButtonText (s != nullptr && project.approves (me, s->id) ? "Take Back" : "Approve");
            approve.setEnabled (! busy && s != nullptr && ! s->by.equalsIgnoreCase (me));
            const auto* w = chosenWord();
            done.setEnabled (! busy && w != nullptr && w->kind == shared::Word::Kind::request && project.doneBy (*w) == nullptr);
            use.setVisible (joined && own);
            use.setEnabled (! busy && s != nullptr && (now != s || project.undecided (s->part)));
        }

        void arrange()
        {
            auto r = getLocalBounds().reduced (14);
            auto top = r.removeFromTop (26);
            if (joined)
            {
                deliver.setBounds (top.removeFromRight (124)); top.removeFromRight (6);
                look.setBounds (top.removeFromRight (90));
            }
            title.setBounds (top);
            where.setBounds (r.removeFromTop (20));
            r.removeFromTop (8);
            said.setBounds (r.removeFromBottom (24).withTrimmedBottom (4));
            for (auto* b : { &look, &deliver, &every, &listenTo, &bring, &leave, &note, &ask, &approve, &done }) b->setVisible (joined);
            words.setVisible (joined); wordBox.setVisible (joined); here.setVisible (joined);
            list.setVisible (joined); detail.setVisible (joined);
            for (auto* b : { &connect, &getToken }) b->setVisible (! joined);
            repoBox.setVisible (! joined); tokenBox.setVisible (! joined);
            begin.setVisible (! joined && store != nullptr && store->isOwner());
            if (joined)
            {
                auto bottom = r.removeFromBottom (28);
                listenTo.setBounds (bottom.removeFromLeft (70)); bottom.removeFromLeft (6);
                bring.setBounds (bottom.removeFromLeft (84)); bottom.removeFromLeft (6);
                use.setBounds (bottom.removeFromLeft (130));
                leave.setBounds (bottom.removeFromRight (64)); bottom.removeFromRight (6);
                every.setBounds (bottom.removeFromRight (110));
                r.removeFromBottom (10);
                auto speakRow = r.removeFromBottom (28);
                done.setBounds (speakRow.removeFromRight (64)); speakRow.removeFromRight (6);
                approve.setBounds (speakRow.removeFromRight (90)); speakRow.removeFromRight (14);
                ask.setBounds (speakRow.removeFromRight (90)); speakRow.removeFromRight (6);
                note.setBounds (speakRow.removeFromRight (60)); speakRow.removeFromRight (8);
                here.setBounds (speakRow.removeFromRight (112)); speakRow.removeFromRight (6);
                wordBox.setBounds (speakRow);
                r.removeFromBottom (6);
                words.setBounds (r.removeFromBottom (juce::jmax (72, r.getHeight() / 3)));
                r.removeFromBottom (6);
                detail.setBounds (r.removeFromBottom (68));
                r.removeFromBottom (6);
                list.setBounds (r);
            }
            else
            {
                auto field = [&] (juce::Component& c) { auto line = r.removeFromTop (28); line.removeFromLeft (labelWidth); c.setBounds (line.removeFromLeft (juce::jmin (380, line.getWidth()))); r.removeFromTop (8); };
                field (repoBox); field (tokenBox);
                auto line = r.removeFromTop (28);
                line.removeFromLeft (labelWidth);
                connect.setBounds (line.removeFromLeft (90)); line.removeFromLeft (6);
                getToken.setBounds (line.removeFromLeft (120)); line.removeFromLeft (6);
                begin.setBounds (line.removeFromLeft (170));
            }
            enable();
            repaint();
        }

        static constexpr int labelWidth = 84;
        void paintOverChildren (juce::Graphics& g) override
        {
            if (joined) return;
            g.setColour (colours::textDim); g.setFont (font (12.5f));
            g.drawText ("Repository", repoBox.getBounds().withX (18).withWidth (labelWidth - 10), juce::Justification::centredLeft);
            g.drawText ("Token", tokenBox.getBounds().withX (18).withWidth (labelWidth - 10), juce::Justification::centredLeft);
        }

        // the list
        int getNumRows() override { return (int) rows.size(); }
        void selectedRowsChanged (int) override { tell(); fillTalk(); enable(); }
        void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { if (bring.isEnabled()) bring.onClick(); }
        juce::String getTooltipForRow (int i) override
        {
            if (i < 0 || i >= (int) rows.size()) return {};
            const auto* s = project.find (rows[(size_t) i].id);
            return s != nullptr ? juce::String (s->rate / 1000.0, 1) + " kHz, " + juce::String (s->bits) + "-bit, " + juce::String (s->channels) + (s->channels == 1 ? " channel, " : " channels, ")
                                  + juce::File::descriptionOfSizeInBytes (s->bytes) : juce::String();
        }

        static juce::String when (juce::Time t)
        {
            const auto now = juce::Time::getCurrentTime();
            if (t.getDayOfYear() == now.getDayOfYear() && t.getYear() == now.getYear()) return t.formatted ("%H:%M");
            return t.formatted (t.getYear() == now.getYear() ? "%d %b" : "%d %b %Y").trimCharactersAtStart ("0");
        }

        void paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (i < 0 || i >= (int) rows.size()) return;
            const auto* s = project.find (rows[(size_t) i].id);
            if (s == nullptr) return;
            const bool older = rows[(size_t) i].older;
            if (selected)
            {
                g.setColour (colours::selection); g.fillRect (0, 0, w, h);
                g.setColour (colours::text); g.fillRect (0.0f, 4.0f, 2.0f, (float) h - 9.0f);
            }
            g.setColour (colours::line); g.fillRect (0, h - 1, w, 1);
            auto r = juce::Rectangle<int> (w, h).reduced (8, 0);
            auto state = r.removeFromRight (120), length = r.removeFromRight (56), loud = r.removeFromRight (84), at = r.removeFromRight (78), who = r.removeFromRight (170), version = r.removeFromRight (34);
            g.setFont (font (13.0f));
            g.setColour (older ? colours::textFaint : colours::text);
            if (! older) g.drawText (s->part, r, juce::Justification::centredLeft, true);
            g.setColour (older ? colours::textFaint : colours::textDim);
            g.setFont (mono (11.5f));
            g.drawText ("v" + juce::String (project.versionOf (*s)), version, juce::Justification::centredLeft);
            g.drawText (when (s->at), at, juce::Justification::centredLeft);
            g.drawText (s->lufs > -100 ? juce::String (s->lufs, 1) + " LUFS" : juce::String(), loud, juce::Justification::centredRight);
            const int secs = s->rate > 0 ? (int) std::lround ((double) s->length / s->rate) : 0;
            g.drawText (juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2), length, juce::Justification::centredRight);
            g.setFont (font (13.0f));
            g.setColour (! s->verified() ? colours::warn : older ? colours::textFaint : colours::text);
            g.drawText ((s->byName.isNotEmpty() ? s->byName : s->by) + (s->verified() ? "" : " ?"), who, juce::Justification::centredLeft, true);
            const bool choose = ! older && project.undecided (s->part), inIt = hooks.inSession && hooks.inSession (s->id);
            // what waits for somebody first, then that people approve it, then that it is here
            const int open = older ? 0 : (int) project.openRequests (s->part).size(), yes = project.approvedBy (s->id).size();
            g.setColour (choose || open > 0 ? colours::warn : yes > 0 || inIt ? colours::play : colours::textFaint);
            g.setFont (font (12.0f));
            g.drawText (choose ? juce::String ("two versions") : open > 0 ? juce::String (open) + " asked for" : yes > 0 ? (yes == 1 ? juce::String ("approved") : "approved by " + juce::String (yes)) + (inIt ? ", here" : "")
                               : inIt ? juce::String ("in the session") : juce::String(), state.withTrimmedLeft (14), juce::Justification::centredLeft, true);
        }
    };
}

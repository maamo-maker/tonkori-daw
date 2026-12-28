#pragma once
// Window > Shared Project: the stems of a song that several people make, each in its maker's name. A row is a part (Lead Vocal,
// Bass...) at the version in use; Every Version shows the rest under it. Listen, bring one into the session, deliver your own.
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
        };

        explicit SharedProjectPanel (Hooks h) : hooks (std::move (h))
        {
            setComponentID ("shared.panel");
            for (auto* l : { &title, &where, &said, &detail }) addAndMakeVisible (l);
            title.setFont (font (17.0f, true));
            where.setFont (font (12.0f)); said.setFont (font (12.0f)); detail.setFont (font (12.0f));
            detail.setJustificationType (juce::Justification::topLeft);
            detail.setMinimumHorizontalScale (1.0f);
            for (auto* b : { &look, &deliver, &every, &listenTo, &bring, &use, &connect, &begin, &getToken, &leave }) addAndMakeVisible (b);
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
            addAndMakeVisible (list);
            list.setModel (this);
            list.setRowHeight (26);
            list.setColour (juce::ListBox::backgroundColourId, colours::lane);
            setSize (820, 460);
            sessionChanged();
        }

        ~SharedProjectPanel() override
        {
            if (hooks.stopListening) hooks.stopListening();
            list.setModel (nullptr);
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

        // (for the robot and the tests)
        bool isBusy() const                     { return busy; }
        juce::String saidText() const           { return said.getText(); }
        bool isJoined() const                   { return joined; }
        const shared::Project& shown() const    { return project; }
        void type (const juce::String& repo, const juce::String& token) { repoBox.setText (repo); tokenBox.setText (token); }
        void select (const juce::String& part)  { for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].part == part) { list.selectRow (i); return; } }
        juce::Button& button (const juce::String& name) { for (auto* b : { &look, &deliver, &every, &listenTo, &bring, &use, &connect, &begin }) if (b->getButtonText() == name) return *b; return look; }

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
        juce::TextEditor repoBox, tokenBox;
        juce::ListBox list;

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
            tell(); enable();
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
            for (auto* b : { &look, &deliver, &every, &listenTo, &bring, &leave }) b->setVisible (joined);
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
        void selectedRowsChanged (int) override { tell(); enable(); }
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
            const bool choose = ! older && project.undecided (s->part), here = hooks.inSession && hooks.inSession (s->id);
            g.setColour (choose ? colours::warn : here ? colours::play : colours::textFaint);
            g.setFont (font (12.0f));
            g.drawText (choose ? "two versions" : here ? "in the session" : "", state.withTrimmedLeft (14), juce::Justification::centredLeft);
        }
    };
}

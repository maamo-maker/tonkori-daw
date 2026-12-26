#pragma once

#include "AnswerParts.h"
#include "../net/Gate.h"

/*  Window > Tonkori LLM (docs/prompts/TONKORI-LLM.md, item 17): a place for general questions, which needs no session. On the
    left the conversations kept on this Mac; in the middle the one that is open, each answer with its sources and what he can
    do with it; on the right, when a source is opened, its page. Nothing asked here leaves the Mac. */

namespace tonkori::ui
{
    /** One question and its answer. */
    class ExchangeView : public juce::Component
    {
    public:
        ExchangeView (const juce::String& asked, AnswerFoot::Host h) : foot (std::move (h))
        {
            question.setText (asked);
            for (auto* t : { &question, &answer })
            {
                t->setMultiLine (true); t->setReadOnly (true); t->setScrollbarsShown (false); t->setCaretVisible (false); t->setFont (font (size));
                t->setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
                t->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
                t->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
                t->setColour (juce::TextEditor::shadowColourId, juce::Colours::transparentBlack);
                t->setBorder ({}); t->setIndents (0, 0);
                addAndMakeVisible (t);
            }
            question.setFont (fontMedium (size));
            question.clear(); question.setColour (juce::TextEditor::textColourId, colours::accent); question.insertTextAtCaret (asked);
            answer.setComponentID ("exchange.answer");
            addChildComponent (foot);
        }
        void add (const juce::String& piece, bool starts) { if (starts && ! answer.isEmpty()) answer.insertTextAtCaret ("\n\n"); answer.moveCaretToEnd(); answer.insertTextAtCaret (piece); }
        void finish (const llm::Exchanged& e, bool offerLonger)
        {
            answer.clear();
            answers::insert (answer, e.answer + (e.problem.isNotEmpty() ? (e.answer.isNotEmpty() ? "\n\n" : "") + e.problem : juce::String()), e.marks, size);
            foot.setVisible (e.answer.isNotEmpty());
            foot.show (e, offerLonger, false);
        }
        int heightFor (int width)
        {
            question.setSize (width, 10); answer.setSize (width, 10);
            const int q = question.getTextHeight() + 2, a = answer.isEmpty() ? answers::lineOf (size) : answer.getTextHeight() + 2;
            return q + 6 + a + (foot.isVisible() ? 8 + foot.heightFor (width) : 0) + 22;
        }
        void resized() override
        {
            auto r = getLocalBounds();
            question.setBounds (r.removeFromTop (question.getTextHeight() + 2)); r.removeFromTop (6);
            answer.setBounds (r.removeFromTop (answer.isEmpty() ? answers::lineOf (size) : answer.getTextHeight() + 2)); r.removeFromTop (8);
            if (foot.isVisible()) foot.setBounds (r.removeFromTop (foot.heightFor (getWidth())));
        }
        void paint (juce::Graphics& g) override { g.setColour (colours::line); g.drawHorizontalLine (getHeight() - 10, 0.0f, (float) getWidth()); }
        juce::String answerText() const { return answer.getText(); }

        static constexpr float size = 14.0f;
        juce::TextEditor question, answer;
        AnswerFoot foot;
    };

    //==============================================================================
    class LlmWindow : public juce::Component, private juce::Timer, private juce::ListBoxModel
    {
    public:
        struct Host
        {
            std::shared_ptr<llm::Service> service;
            std::shared_ptr<llm::LibraryKeeper> keeper;
            juce::File conversations;
            std::function<void (const juce::var& messages, const juce::String& title)> useInSession;       // none: no Assistant to hand it to
            std::function<void()> setUp;                             // Settings > AI
        };

        explicit LlmWindow (Host h) : host (std::move (h)), kept (host.conversations), page (host.keeper->librarian, [this] { showPage (false); }), link (std::make_shared<Link>())
        {
            setComponentID ("llm.window");
            link->window = this;
            search.setTextToShowWhenEmpty ("Search", colours::textFaint); search.setComponentID ("llm.search"); search.setFont (font (13.0f));
            search.onTextChange = [this] { fillList(); };
            fresh.setButtonText ("New"); fresh.setComponentID ("llm.new"); fresh.onClick = [this] { if (! busy) open ({}); };
            list.setModel (this); list.setComponentID ("llm.list"); list.setRowHeight (answers::lineOf (13.0f) + answers::lineOf (11.5f) + 6);
            list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
            title.setFont (fontMedium (15.0f)); title.setColour (juce::Label::textColourId, colours::text); title.setMinimumHorizontalScale (1.0f); title.setBorderSize ({});
            use.setButtonText ("Use this in the session"); use.setComponentID ("llm.use"); use.setTooltip ("Goes on with this conversation in the Assistant, in Local, where the open session can be read");
            use.onClick = [this] { if (host.useInSession && now.messages.size() > 0) host.useInSession (now.messages, now.title); };
            column.setComponentID ("llm.column");
            view.setViewedComponent (&column, false); view.setScrollBarsShown (true, false);
            input.setMultiLine (true); input.setReturnKeyStartsNewLine (false); input.setFont (font (ExchangeView::size)); input.setComponentID ("llm.input");
            input.setTextToShowWhenEmpty ("Ask anything", colours::textFaint);
            input.onReturnKey = [this] { sendOrStop(); };
            send.setComponentID ("llm.send"); send.onClick = [this] { sendOrStop(); };
            model.setComponentID ("llm.model"); model.setTooltip ("Which model answers. Automatic: Deep when nothing is playing and it fits in memory, otherwise Quick.");
            model.addItem ("Automatic", 1); ids.add ("auto");
            for (auto& m : host.service->list()) if (m.id == "quick" || m.id == "deep") { ids.add (m.id); model.addItem (m.role == llm::Role::quick ? "Quick" : "Deep", ids.size()); }
            model.onChange = [this] { const int i = model.getSelectedItemIndex(); if (juce::isPositiveAndBelow (i, ids.size())) { host.service->change ([&] (llm::Settings& s) { s.model = ids[i]; }); host.service->lookAgain(); } };
            state.setFont (font (12.0f)); state.setColour (juce::Label::textColourId, colours::textDim); state.setMinimumHorizontalScale (1.0f); state.setBorderSize ({}); state.setComponentID ("llm.state");
            setUp.setButtonText ("Set up" + answers::dots()); setUp.onClick = [this] { if (host.setUp) host.setUp(); };
            for (auto* c : std::initializer_list<juce::Component*> { &search, &fresh, &list, &title, &use, &view, &input, &send, &model, &state }) addAndMakeVisible (c);
            addChildComponent (setUp); addChildComponent (page);
            makeLocal();
            fillList();
            open ({});
            setSize (1080, 720);
            startTimer (500);
        }
        ~LlmWindow() override { link->gone = true; }

        //==============================================================================
        void sendText (const juce::String& text) { input.setText (text, false); sendOrStop(); }
        bool isBusy() const noexcept { return busy; }
        int numExchanges() const { return views.size(); }
        ExchangeView* exchange (int i) const { return views[i]; }
        bool pageShows() const { return page.isVisible(); }
        juce::String pageText() const { return page.shownText(); }
        juce::String openId() const { return now.id; }
        int numKept() const { return (int) shown.size(); }
        void openKept (const juce::String& id) { if (! busy) open (kept.read (id)); }
        void removeKept (const juce::String& id)
        {
            kept.remove (id);
            if (now.id == id) open ({});
            fillList();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::panelHi); g.fillRect (left);
            g.setColour (colours::line); g.drawVerticalLine (left.getRight(), 0.0f, (float) getHeight());
            if (views.isEmpty())
            {
                auto r = view.getBounds().reduced (24, 40);
                g.setColour (colours::textDim); g.setFont (font (14.0f));
                g.drawFittedText ("Ask about anything: music, theory, orchestration, sound, film, a program, or any other subject. The library is looked in first, and every answer names its pages. Nothing asked here leaves this Mac.", r.removeFromTop (answers::lineOf (14.0f) * 4), juce::Justification::topLeft, 4, 1.0f);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();
            left = r.removeFromLeft (juce::jlimit (180, 280, getWidth() / 5));
            {
                auto l = left.reduced (10);
                auto top = l.removeFromTop (juce::jmax (24, answers::lineOf (13.0f) + 4));
                fresh.setBounds (top.removeFromRight (56)); top.removeFromRight (6);
                search.setBounds (top);
                l.removeFromTop (8);
                list.setBounds (l.expanded (6, 0));
            }
            if (page.isVisible()) page.setBounds (r.removeFromRight (juce::jmin (r.getWidth() / 2, juce::jmax (320, r.getWidth() * 2 / 5))));
            r = r.reduced (16, 12);
            auto top = r.removeFromTop (juce::jmax (26, answers::lineOf (15.0f)));
            use.setVisible (host.useInSession != nullptr && ! now.exchanges.empty());
            if (use.isVisible()) { use.setBounds (top.removeFromRight (juce::jmin (180, top.getWidth() / 2)).withHeight (24)); top.removeFromRight (8); }
            title.setBounds (top);
            r.removeFromTop (8);
            auto bottom = r.removeFromBottom (24);
            send.setBounds (bottom.removeFromRight (72)); bottom.removeFromRight (8);
            model.setBounds (bottom.removeFromRight (120)); bottom.removeFromRight (8);
            if (setUp.isVisible()) { setUp.setBounds (bottom.removeFromRight (84)); bottom.removeFromRight (8); }
            state.setBounds (bottom);
            r.removeFromBottom (6);
            input.setBounds (r.removeFromBottom (juce::jmax (56, answers::lineOf (ExchangeView::size) * 3)));
            r.removeFromBottom (8);
            view.setBounds (r);
            layColumn();
        }

    private:
        struct Link
        {
            std::atomic<bool> stop { false }, gone { false };
            std::unique_ptr<llm::Local> talk;
            juce::Component::SafePointer<LlmWindow> window;          // message thread only
            juce::CriticalSection lock;
            juce::String line; double fraction = -1.0;
        };

        Host host;
        llm::Conversations kept;
        LibraryPageView page;
        std::shared_ptr<Link> link;
        juce::TextEditor search, input;
        juce::TextButton fresh, use, send, setUp;
        juce::ListBox list;
        juce::ComboBox model;
        juce::StringArray ids;
        juce::Label title, state;
        juce::Viewport view;
        juce::Component column;
        juce::OwnedArray<ExchangeView> views;
        juce::Rectangle<int> left;
        llm::Kept now;
        std::vector<llm::Kept> shown;
        bool busy = false;

        void makeLocal()
        {
            std::weak_ptr<Link> w = link;
            llm::Local::Host h;
            h.sessionOpen = [] { return false; };
            h.cancelled = [w] { auto l = w.lock(); return l == nullptr || l->stop.load() || l->gone.load(); };
            h.sayPartial = [w] (const juce::String&, const juce::String& piece, bool starts)
            {
                juce::MessageManager::callAsync ([w, piece, starts]
                {
                    auto l = w.lock();
                    auto* p = l != nullptr ? l->window.getComponent() : nullptr;
                    if (p == nullptr || p->views.isEmpty()) return;
                    p->views.getLast()->add (piece, starts);
                    p->layColumn (true);
                });
            };
            h.status = [w] (const juce::String& line, double fraction) { if (auto l = w.lock()) { const juce::ScopedLock sl (l->lock); l->line = line; l->fraction = fraction; } };
            link->talk = std::make_unique<llm::Local> (host.service, std::vector<ai::Tool>(), h, host.keeper->librarian);
        }

        AnswerFoot::Host footHost (int index)
        {
            AnswerFoot::Host f;
            f.open = [this] (const llm::Source& s) { page.show (s); showPage (true); };
            f.keep = [this, index] (const juce::String& words, bool correction)
            {
                if (! juce::isPositiveAndBelow (index, (int) now.exchanges.size())) return;
                std::thread ([k = host.keeper, q = now.exchanges[(size_t) index].question, words, correction] { k->librarian->notebook.add (q, words, correction); k->wake(); }).detach();
            };
            f.longer = [this, index] { if (! busy && juce::isPositiveAndBelow (index, (int) now.exchanges.size())) ask (now.exchanges[(size_t) index].question, true); };
            f.exam = [s = host.service] (const juce::String& q, const juce::String& right) { std::thread ([s, q, right] { llm::exam::addOwn (*s, q, right); }).detach(); };
            f.resized = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<LlmWindow> (this)] { if (safe != nullptr) safe->layColumn(); }); };
            return f;
        }

        void open (llm::Kept k)
        {
            now = std::move (k);
            views.clear();
            for (size_t i = 0; i < now.exchanges.size(); ++i)
            {
                auto* v = views.add (new ExchangeView (now.exchanges[i].question, footHost ((int) i)));
                column.addAndMakeVisible (v);
                v->finish (now.exchanges[i], ! now.exchanges[i].longer);
            }
            link->talk->clear();
            if (now.messages.size() > 0) link->talk->setHistory (now.messages);
            title.setText (now.title.isEmpty() ? juce::String ("New conversation") : now.title, juce::dontSendNotification);
            showPage (false);
            resized();
            layColumn (true);
            list.repaint();
            repaint();
        }

        void showPage (bool on) { if (page.isVisible() == on) return; page.setVisible (on); resized(); }

        void layColumn (bool toEnd = false)
        {
            const int w = juce::jmax (120, view.getWidth() - view.getScrollBarThickness() - 8);
            int y = 0;
            for (auto* v : views) { const int h = v->heightFor (w); v->setBounds (0, y, w, h); v->resized(); y += h; }
            column.setSize (w, y);
            if (toEnd) view.setViewPosition (0, juce::jmax (0, y - view.getHeight()));
        }

        void sendOrStop()
        {
            if (busy) { link->stop = true; return; }
            const auto text = input.getText().trim();
            if (text.isEmpty()) return;
            input.clear();
            ask (text, false);
        }

        void ask (const juce::String& text, bool longer)
        {
            busy = true; link->stop = false;
            auto* v = views.add (new ExchangeView (text, footHost (views.size())));
            column.addAndMakeVisible (v);
            repaint();
            layColumn (true);
            show();
            std::thread ([l = link, text, longer]
            {
                const auto o = l->talk->ask (text, longer);
                const auto history = l->talk->history();
                juce::MessageManager::callAsync ([l, o, text, longer, history] { if (auto* p = l->window.getComponent()) p->finished (text, longer, o, history); });
            }).detach();
        }

        void finished (const juce::String& text, bool longer, const llm::Local::Outcome& o, const juce::var& history)
        {
            busy = false;
            auto e = llm::Exchanged::from (text, o.who, o.answer, o.looked, o.marks, o.notChecked(), o.problem);
            e.longer = longer;
            now.exchanges.push_back (e);
            now.messages = history;
            if (! views.isEmpty()) views.getLast()->finish (e, ! longer);
            if (o.answered) { kept.write (now); title.setText (now.title, juce::dontSendNotification); }       // a question that got no answer is not kept
            host.service->lookAgain();
            fillList();
            resized();
            layColumn (true);
            show();
        }

        /** The line at the foot: what it is doing, or how it stands. */
        void show()
        {
            juce::String line; double fraction = -1.0;
            { const juce::ScopedLock sl (link->lock); line = link->line; fraction = link->fraction; }
            const auto seen = host.service->seen();
            if (! busy) line = {};
            if (line.isNotEmpty() && fraction >= 0.0) line << "  (" << juce::roundToInt (fraction * 100.0) << " %)";
            const bool there = seen.setUp || ! seen.looked;
            if (line.isEmpty() && ! busy)
            {
                double f = -1.0;
                line = ! there ? "No model yet: Settings > AI" : seen.loaded.isNotEmpty() ? "Ready, on this Mac" : "On this Mac; loads when you ask";
                if (const auto doing = host.keeper->doing (f); doing.isNotEmpty() && there) line << ".  Library: " << doing << (f >= 0.0 ? "  (" + juce::String (juce::roundToInt (f * 100.0)) + " %)" : juce::String());
            }
            if (state.getText() != line) { state.setText (line, juce::dontSendNotification); state.setTooltip (line); }
            send.setButtonText (busy ? "Stop" : "Ask");
            const int i = ids.indexOf (host.service->settings().model);
            if (i >= 0 && model.getSelectedItemIndex() != i) model.setSelectedItemIndex (i, juce::dontSendNotification);
            model.setEnabled (! busy);
            if (setUp.isVisible() == there) { setUp.setVisible (! there && host.setUp != nullptr); resized(); }
        }
        void timerCallback() override { if (isShowing()) { host.keeper->watch (false); show(); } }

        //==============================================================================
        void fillList()
        {
            shown = kept.list (search.getText().trim());
            list.updateContent();
            list.repaint();
        }
        int getNumRows() override { return (int) shown.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
        {
            if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
            const auto& k = shown[(size_t) row];
            juce::Rectangle<int> r (0, 0, w, h);
            if (k.id == now.id) { g.setColour (colours::panel); g.fillRoundedRectangle (r.reduced (2, 1).toFloat(), 4.0f); }
            r = r.reduced (10, 3);
            auto cross = r.removeFromRight (18);
            g.setColour (colours::textFaint); g.setFont (font (13.0f)); g.drawText (juce::String::fromUTF8 ("\xc3\x97"), cross, juce::Justification::centred);
            g.setColour (colours::text); g.drawText (k.title, r.removeFromTop (answers::lineOf (13.0f)), juce::Justification::centredLeft);
            g.setColour (colours::textFaint); g.setFont (font (11.5f)); g.drawText (k.changed.formatted ("%d %B, %H:%M"), r, juce::Justification::centredLeft);
        }
        juce::String getTooltipForRow (int row) override { return juce::isPositiveAndBelow (row, (int) shown.size()) ? shown[(size_t) row].title : juce::String(); }
        void listBoxItemClicked (int row, const juce::MouseEvent& e) override
        {
            if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
            const auto id = shown[(size_t) row].id;
            if (e.x < list.getVisibleRowWidth() - 30) { openKept (id); return; }
            juce::PopupMenu m;
            m.addItem (1, "Remove this conversation");
            m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<LlmWindow> (this), id] (int r) { if (safe != nullptr && r == 1) safe->removeKept (id); });
        }
    };
}

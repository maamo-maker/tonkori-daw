#pragma once

#include "model/SessionNotes.h"
#include "ui/Theme.h"

/*  The pad the session's notes are written on: a page of text in the app's own type, with titles, headings and bold, its own
    Undo, and the size of its type to choose. */

namespace tonkori::ui
{
    class NotesPage : public juce::TextEditor
    {
    public:
        using Style = tonkori::sessionnotes::Style;
        using Text = tonkori::sessionnotes::Text;

        NotesPage()
        {
            setMultiLine (true, true);
            setReturnKeyStartsNewLine (true);
            setTabKeyUsedAsCharacter (true);
            setScrollbarsShown (true);
            setLineSpacing (1.25f);
            setIndents (18, 14);
            setBorder ({});
            applyColours();
        }
        std::function<void()> onEdit;                       // the words, or how they are set, changed

        const Text& get() const { return text; }
        void set (const Text& t) { before.clear(); after.clear(); show (t, 0); }
        int typeSize() const { return points; }
        void setTypeSize (int p) { p = juce::jlimit (11, 32, p); if (p == points) return; points = p; show (text, getCaretPosition()); }

        Style styleHere() const { return next.value_or (text.styleAt (getCaretPosition())); }
        void lines (Style s)
        {
            keep (false);
            const auto sel = getHighlightedRegion();
            const int at = getCaretPosition();
            const auto r = sel.isEmpty() ? juce::Range<int> (at, at) : sel;
            // (chosen again, a title or a heading is text again)
            const auto now = text.lineAt (r.getStart()).isEmpty() ? next.value_or (Style::body) : text.styleAt (r.getStart() + 1);
            const auto to = now == s ? Style::body : s;
            text.setLines (r, to);
            next = text.lineAt (at).isEmpty() ? std::optional<Style> (to) : std::nullopt;
            show (text, at, sel);
            if (onEdit) onEdit();
        }
        void bold()
        {
            const auto sel = getHighlightedRegion();
            if (sel.isEmpty()) { const auto s = styleHere(); if (! Text::ofLine (s)) next = s == Style::bold ? Style::body : Style::bold; return; }
            keep (false);
            text.toggleBold (sel);
            show (text, getCaretPosition(), sel);
            if (onEdit) onEdit();
        }
        bool undoOne()
        {
            if (before.empty()) return false;
            after.push_back ({ text, getCaretPosition() });
            const auto b = before.back(); before.pop_back();
            typingSince = 0.0;
            show (b.text, b.caret);
            if (onEdit) onEdit();
            return true;
        }
        bool redoOne()
        {
            if (after.empty()) return false;
            before.push_back ({ text, getCaretPosition() });
            const auto a = after.back(); after.pop_back();
            typingSince = 0.0;
            show (a.text, a.caret);
            if (onEdit) onEdit();
            return true;
        }

        /** Everything that changes the words comes through here: typing, pasting, deleting. */
        void insertTextAtCaret (const juce::String& given) override
        {
            if (showing) { juce::TextEditor::insertTextAtCaret (given); return; }
            const auto in = given.replace ("\r\n", "\n").replaceCharacter ('\r', '\n');
            const auto sel = getHighlightedRegion();
            const auto range = sel.isEmpty() ? juce::Range<int> (getCaretPosition(), getCaretPosition()) : sel;
            if (range.isEmpty() && in.isEmpty()) return;
            keep (in.length() == 1 && in != "\n" && range.isEmpty());
            auto style = next.value_or (text.styleAt (range.getStart()));
            next.reset();
            const bool sameLines = ! in.containsChar ('\n') && ! text.part (range.getStart(), range.getEnd()).containsChar ('\n');
            text.replace (range, in, style);
            if (sameLines)
            {
                if (in.isNotEmpty()) setFont (fontFor (text.styles[(size_t) range.getStart()]));
                juce::TextEditor::insertTextAtCaret (in);
            }
            else show (text, range.getStart() + in.length());                       // (lines joined or parted can change how they are set)
            if (onEdit) onEdit();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            const auto m = k.getModifiers();
            const int c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
            if (m.isCommandDown() && ! m.isAltDown())
            {
                if (c == 'z') { m.isShiftDown() ? redoOne() : undoOne(); return true; }
                if (c == 'b' && ! m.isShiftDown()) { bold(); return true; }
            }
            if (m.isCommandDown() && m.isAltDown())
            {
                if (c == '1') { lines (Style::title); return true; }
                if (c == '2') { lines (Style::heading); return true; }
                if (c == '0') { lines (Style::body); return true; }
            }
            return juce::TextEditor::keyPressed (k);
        }
        void addPopupMenuItems (juce::PopupMenu& m, const juce::MouseEvent* e) override
        {
            m.addItem (9001, "Title", true, styleHere() == Style::title);
            m.addItem (9002, "Heading", true, styleHere() == Style::heading);
            m.addItem (9003, "Bold", true, styleHere() == Style::bold);
            m.addSeparator();
            juce::TextEditor::addPopupMenuItems (m, e);
        }
        void performPopupMenuAction (int id) override
        {
            if (id == 9001) lines (Style::title);
            else if (id == 9002) lines (Style::heading);
            else if (id == 9003) bold();
            else if (id == juce::StandardApplicationCommandIDs::undo) undoOne();
            else if (id == juce::StandardApplicationCommandIDs::redo) redoOne();
            else juce::TextEditor::performPopupMenuAction (id);
        }
        void lookAndFeelChanged() override { juce::TextEditor::lookAndFeelChanged(); if (! showing) { applyColours(); show (text, getCaretPosition()); } }

        juce::Font fontFor (Style s) const
        {
            const auto p = (float) points;
            return s == Style::title ? font (p * 1.75f, true) : s == Style::heading ? font (p * 1.3f, true) : font (p, s == Style::bold);
        }

    private:
        struct Was { Text text; int caret; };
        void applyColours()
        {
            setColour (backgroundColourId, ui::colours::bg);
            setColour (textColourId, ui::colours::text);
            setColour (outlineColourId, juce::Colours::transparentBlack);
            setColour (focusedOutlineColourId, juce::Colours::transparentBlack);
            setColour (shadowColourId, juce::Colours::transparentBlack);
        }
        /** Before a change: what was there. Letters typed one after another are one step. */
        void keep (bool typing)
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            const bool on = typing && typingSince > 0.0 && now - typingSince < 1200.0;
            typingSince = typing ? now : 0.0;
            after.clear();
            if (on) return;
            before.push_back ({ text, getCaretPosition() });
            if (before.size() > 200) before.erase (before.begin());
        }
        /** The page written again from the text, each part in its type. */
        void show (Text t, int caret, juce::Range<int> sel = {})
        {
            const juce::ScopedValueSetter<bool> s (showing, true);
            text = std::move (t);
            juce::Viewport* view = nullptr;
            for (auto* c : getChildren()) if (auto* v = dynamic_cast<juce::Viewport*> (c)) view = v;
            const auto at = view != nullptr ? view->getViewPosition() : juce::Point<int>();
            juce::TextEditor::setText ({}, false);
            for (int a = 0; a < text.size();)
            {
                int b = a + 1;
                while (b < text.size() && text.styles[(size_t) b] == text.styles[(size_t) a]) ++b;
                setFont (fontFor (text.styles[(size_t) a]));
                juce::TextEditor::insertTextAtCaret (text.part (a, b));
                a = b;
            }
            if (text.size() == 0) setFont (fontFor (next.value_or (Style::body)));
            if (view != nullptr) view->setViewPosition (at);
            setCaretPosition (juce::jlimit (0, text.size(), caret));
            if (! sel.isEmpty()) setHighlightedRegion (sel);
        }

        Text text;
        std::vector<Was> before, after;
        std::optional<Style> next;                          // chosen for what is typed next, with nothing selected
        double typingSince = 0.0;
        int points = 16;
        bool showing = false;
    };

    //==============================================================================
    class SessionNotesPad : public juce::Component, private juce::Timer
    {
    public:
        explicit SessionNotesPad (juce::ValueTree sessionState) : session (std::move (sessionState))
        {
            using S = NotesPage::Style;
            const auto put = [this] (juce::TextButton& b, const char* id, const juce::String& tip, std::function<void()> f)
            {
                b.setComponentID (id);
                b.setTooltip (tip);
                b.setWantsKeyboardFocus (false);
                b.setMouseClickGrabsKeyboardFocus (false);
                b.onClick = [this, f] { f(); page.grabKeyboardFocus(); show(); };
                addAndMakeVisible (b);
            };
            put (title, "pad.title", "This line is a title (Opt+Cmd+1)", [this] { page.lines (S::title); });
            put (heading, "pad.heading", "This line is a heading (Opt+Cmd+2)", [this] { page.lines (S::heading); });
            put (bold, "pad.bold", "Bold: what is selected, or what you type next (Cmd+B)", [this] { page.bold(); });
            put (smaller, "pad.smaller", "Smaller type", [this] { page.setTypeSize (page.typeSize() - 1); });
            put (larger, "pad.larger", "Larger type", [this] { page.setTypeSize (page.typeSize() + 1); });
            page.setComponentID ("pad.page");
            page.setTextToShowWhenEmpty ("Lyrics, directions, what to do next. They are kept in the session.", colours::textFaint);
            page.onEdit = [this] { changed = true; startTimer (400); };
            addAndMakeVisible (page);
            const auto n = tonkori::sessionnotes::find (session);
            page.setTypeSize ((int) n.getProperty (tonkori::sessionnotes::sizeId, 16));
            page.set (tonkori::sessionnotes::read (session));
            setSize (420, 560);
            startTimer (150);
        }
        ~SessionNotesPad() override { flush(); }

        NotesPage& getPage() { return page; }
        /** Into the session at once (before a save, or when the window goes). */
        void flush() { if (std::exchange (changed, false)) tonkori::sessionnotes::write (session, page.get()); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::lineStrong);
            g.drawHorizontalLine (barH - 1, 0.0f, (float) getWidth());
        }
        void resized() override
        {
            auto r = getLocalBounds();
            auto bar = r.removeFromTop (barH).reduced (8, 6);
            for (auto [b, w] : std::initializer_list<std::pair<juce::TextButton*, int>> { { &title, 52 }, { &heading, 68 }, { &bold, 52 } }) { b->setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (4); }
            larger.setBounds (bar.removeFromRight (30)); bar.removeFromRight (4);
            smaller.setBounds (bar.removeFromRight (30));
            page.setBounds (r);
        }

    private:
        void timerCallback() override { flush(); show(); startTimer (150); }
        void show()
        {
            using S = NotesPage::Style;
            const auto s = page.styleHere();
            title.setToggleState (s == S::title, juce::dontSendNotification);
            heading.setToggleState (s == S::heading, juce::dontSendNotification);
            bold.setToggleState (s == S::bold, juce::dontSendNotification);
        }
        static constexpr int barH = 38;
        juce::ValueTree session;
        NotesPage page;
        juce::TextButton title { "Title" }, heading { "Heading" }, bold { "Bold" }, smaller { "A-" }, larger { "A+" };
        bool changed = false;
    };
}

#pragma once

#include <JuceHeader.h>
#include <thread>
#include "Theme.h"
#include "../llm/LlmLocal.h"
#include "../llm/library/Conversations.h"
#include "../llm/exam/Sitting.h"
#include "../llm/library/LibraryKeeper.h"

/*  The parts of an answer that looked first, used by the Assistant and by Window > Tonkori LLM: what is under an answer (its
    sources, each of which opens its page; what came from memory; "That's wrong…", "Remember this", "Think longer"), and the
    page itself. */

namespace tonkori::ui
{
    namespace answers
    {
        inline juce::String dots() { return juce::String::fromUTF8 ("\xe2\x80\xa6"); }
        inline int lineOf (float size) { return (int) std::ceil (font (size).getHeight() * 1.35f); }

        /** An answer's text as it is shown: a heading and what stood between double stars in the medium face, and what is in no
            source in the colour of a warning. The source's numbers stay as they are. */
        inline void insert (juce::TextEditor& e, const juce::String& answer, const juce::StringArray& marks, float size)
        {
            struct Run { juce::String text; bool strong = false; };
            std::vector<Run> runs;
            auto lines = juce::StringArray::fromLines (answer);
            for (int i = 0; i < lines.size(); ++i)
            {
                auto l = lines[i];
                const bool heading = l.startsWith ("#");
                if (heading) l = l.trimCharactersAtStart ("# ");
                if (l.trimStart().startsWith ("* ")) l = l.replaceFirstOccurrenceOf ("* ", juce::String::fromUTF8 ("\xe2\x80\xa2 "));
                bool strong = heading;
                for (;;)
                {
                    const int at = l.indexOf ("**");
                    runs.push_back ({ at < 0 ? l : l.substring (0, at), strong });
                    if (at < 0) break;
                    l = l.substring (at + 2);
                    strong = heading || ! strong;
                }
                if (i < lines.size() - 1) runs.push_back ({ "\n", false });
            }
            for (auto& r : runs)
            {
                e.setFont (r.strong ? fontMedium (size) : font (size));
                auto left = r.text;
                while (left.isNotEmpty())
                {
                    int at = -1, length = 0;
                    for (auto& m : marks) if (const int p = left.indexOf (m); p >= 0 && m.isNotEmpty() && (at < 0 || p < at || (p == at && m.length() > length))) { at = p; length = m.length(); }
                    e.setColour (juce::TextEditor::textColourId, colours::text);
                    e.insertTextAtCaret (at < 0 ? left : left.substring (0, at));
                    if (at < 0) break;
                    e.setColour (juce::TextEditor::textColourId, colours::warn);
                    e.insertTextAtCaret (left.substring (at, at + length));
                    left = left.substring (at + length);
                }
            }
            e.setColour (juce::TextEditor::textColourId, colours::text);
            e.setFont (font (size));
        }

        /** What an answer that looked first says of itself, in one line: what in it is from memory. */
        inline juce::String memoryWords (const llm::Exchanged& e)
        {
            if (e.notChecked) return llm::notChecked;
            return e.marks.isEmpty() ? juce::String() : juce::String (llm::notChecked) + ": " + e.marks.joinIntoString ("; ");
        }
    }

    //==============================================================================
    /** Under an answer. */
    class AnswerFoot : public juce::Component
    {
    public:
        struct Host
        {
            std::function<void (const llm::Source&)> open;           // the page beside the answer
            std::function<void (const juce::String& words, bool correction)> keep;       // his note
            std::function<void()> longer;                            // the same question, with more thought (none: not offered)
            std::function<void()> resized;                           // its height changed
            /** "Add to my exam": his question, and what a right answer has to hold (none: not offered). */
            std::function<void (const juce::String& question, const juce::String& right)> exam;
        };
        explicit AnswerFoot (Host h) : host (std::move (h))
        {
            setComponentID ("answer.foot");
            auto button = [this] (juce::TextButton& b, const juce::String& text, const char* id, const juce::String& tip, std::function<void()> f)
            {
                b.setButtonText (text); b.setComponentID (id); b.setTooltip (tip); b.onClick = std::move (f);
                addAndMakeVisible (b);
            };
            button (wrong, "That's wrong" + answers::dots(), "answer.wrong", "Write what is right, in your own words. It is kept in your notebook, and read before anything else the next time.", [this] { ask (true); });
            button (remember, "Remember this" + answers::dots(), "answer.remember", "Keep something of it in your notebook, in your own words", [this] { ask (false); });
            button (longer, "Think longer", "answer.longer", "Asks the same again, of the larger model when it can be had, and gives it time to think", [this] { if (host.longer) host.longer(); });
            button (keep, "Keep", "answer.keep", {}, [this] { keepIt(); });
            button (cancel, "Cancel", "answer.cancel", {}, [this] { writing = false; layOut(); });
            words.setMultiLine (true); words.setReturnKeyStartsNewLine (true);
            words.setFont (font (13.0f));
            words.setComponentID ("answer.words");
            addChildComponent (words);
            must.setFont (font (13.0f)); must.setComponentID ("answer.exam");
            must.setTooltip ("Every later model is asked this question. A name, a year, a number: all of what is between commas has to be in its answer; what comes after a stroke will do as well (8 / eight).");
            addChildComponent (must);
            keep.setVisible (false); cancel.setVisible (false); longer.setVisible (false);       // (nothing is told of a height here: whoever owns it is still being made)
        }

        void show (const llm::Exchanged& e, bool offerLonger, bool fromSession)
        {
            shown = e; canThinkLonger = offerLonger; session = fromSession; writing = false; kept = {};
            layOut();
        }
        const llm::Exchanged& exchange() const noexcept { return shown; }

        int heightFor (int width) const
        {
            int h = 0;
            for (auto& l : quiet()) h += juce::jmax (1, wrapped (l.first, width)) * answers::lineOf (12.0f);
            h += (int) shown.sources.size() * answers::lineOf (12.5f) + 4;
            return h + 28 + (writing ? 96 : 0) + (writing && offersExam() ? 30 : 0);
        }

        void paint (juce::Graphics& g) override
        {
            int y = 0;
            for (auto& [text, colour] : quiet())
            {
                const int h = juce::jmax (1, wrapped (text, getWidth())) * answers::lineOf (12.0f);
                g.setColour (colour);
                g.setFont (font (12.0f));
                g.drawFittedText (text, 0, y, getWidth(), h, juce::Justification::topLeft, 12, 1.0f);
                y += h;
            }
            const int line = answers::lineOf (12.5f);
            for (size_t i = 0; i < shown.sources.size(); ++i)
            {
                const auto& s = shown.sources[i];
                const juce::Rectangle<int> r (0, y, getWidth(), line);
                const bool over = (int) i == hovered;
                g.setFont (mono (12.0f));
                g.setColour (over ? colours::text : colours::textDim);
                g.drawText ("[" + juce::String (s.number) + "]", r.withWidth (30), juce::Justification::centredLeft);
                g.setFont (font (12.5f));
                g.setColour (s.isNote ? colours::accent : over ? colours::text : colours::textDim);
                const auto text = s.isNote ? s.where + (s.title.isNotEmpty() ? ", on \"" + s.title + "\"" : juce::String()) : llm::Librarian::whereWords (s);
                const auto box = r.withTrimmedLeft (32);
                g.drawText (text, box, juce::Justification::centredLeft);
                if (over) g.drawHorizontalLine (box.getBottom() - 3, (float) box.getX(), (float) juce::jmin (box.getRight(), box.getX() + juce::GlyphArrangement::getStringWidthInt (font (12.5f), text)));
                y += line;
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto buttons = r.removeFromBottom (24);
            if (writing)
            {
                cancel.setBounds (buttons.removeFromRight (72)); buttons.removeFromRight (6);
                keep.setBounds (buttons.removeFromRight (72));
                r.removeFromBottom (6);
                if (offersExam()) { must.setBounds (r.removeFromBottom (24)); r.removeFromBottom (6); }
                words.setBounds (r.removeFromBottom (84));
                return;
            }
            auto place = [&] (juce::TextButton& b, int w) { b.setBounds (buttons.removeFromLeft (w)); buttons.removeFromLeft (6); };
            place (wrong, 116); place (remember, 126);
            if (longer.isVisible()) place (longer, 104);
        }

        void mouseMove (const juce::MouseEvent& e) override { hover (sourceAt (e.y)); }
        void mouseExit (const juce::MouseEvent&) override { hover (-1); }
        void mouseUp (const juce::MouseEvent& e) override { if (const int i = sourceAt (e.y); i >= 0 && ! e.mouseWasDraggedSinceMouseDown()) openSource (i); }
        /** The robot's and the tests' way in. */
        void openSource (int i) { if (juce::isPositiveAndBelow (i, (int) shown.sources.size()) && host.open) host.open (shown.sources[(size_t) i]); }
        void write (const juce::String& text, bool correction, const juce::String& right = {}) { ask (correction); words.setText (text, false); must.setText (right, false); keepIt(); }

    private:
        Host host;
        llm::Exchanged shown;
        juce::TextButton wrong, remember, longer, keep, cancel;
        juce::TextEditor words, must;
        bool offersExam() const { return correcting && host.exam != nullptr && shown.question.isNotEmpty(); }
        bool writing = false, correcting = false, canThinkLonger = false, session = false;
        juce::String kept;
        int hovered = -1;

        std::vector<std::pair<juce::String, juce::Colour>> quiet() const
        {
            std::vector<std::pair<juce::String, juce::Colour>> l;
            if (const auto m = answers::memoryWords (shown); m.isNotEmpty()) l.push_back ({ m, shown.marks.isEmpty() ? colours::textDim : colours::warn });
            if (shown.notice.isNotEmpty()) l.push_back ({ shown.notice, colours::textDim });
            if (kept.isNotEmpty()) l.push_back ({ kept, colours::textDim });
            return l;
        }
        static int wrapped (const juce::String& text, int width) { return width <= 0 ? 1 : (int) std::ceil ((float) juce::GlyphArrangement::getStringWidthInt (font (12.0f), text) * 1.06f / (float) width); }
        int sourceAt (int y) const
        {
            int from = 0;
            for (auto& l : quiet()) from += juce::jmax (1, wrapped (l.first, getWidth())) * answers::lineOf (12.0f);
            const int i = y < from ? -1 : (y - from) / answers::lineOf (12.5f);
            return juce::isPositiveAndBelow (i, (int) shown.sources.size()) ? i : -1;
        }
        void hover (int i)
        {
            if (i == hovered) return;
            hovered = i;
            setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
        void ask (bool correction)
        {
            writing = true; correcting = correction;
            words.setTextToShowWhenEmpty (correction ? "What is right, in your own words" : "What to remember, in your own words", colours::textFaint);
            // what the answer said is offered to be kept or changed, never a session's: that he writes himself if he wants it
            words.setText (! correction && ! session ? shown.answer.replace ("**", "") : juce::String(), false);
            must.setText ({}, false);
            must.setTextToShowWhenEmpty ("Add to my exam: what a right answer has to hold (a name, a year). Empty: not added", colours::textFaint);
            layOut();
            if (words.isShowing()) words.grabKeyboardFocus();
        }
        void keepIt()
        {
            const auto text = words.getText().trim();
            if (text.isEmpty()) return;
            if (host.keep) host.keep (text, correcting);
            kept = "Kept in your notebook. It is read before anything else from now on.";
            if (const auto right = must.getText().trim(); offersExam() && right.isNotEmpty()) { host.exam (shown.question, right); kept << " And it is one of your exam questions: every later model is asked it."; }
            writing = false;
            layOut();
        }
        void layOut()
        {
            for (auto* c : std::initializer_list<juce::Component*> { &words, &keep, &cancel }) c->setVisible (writing);
            for (auto* c : std::initializer_list<juce::Component*> { &wrong, &remember }) c->setVisible (! writing);
            must.setVisible (writing && offersExam());
            longer.setVisible (! writing && canThinkLonger && host.longer != nullptr);
            if (host.resized) host.resized();
            resized();
            repaint();
        }
    };

    //==============================================================================
    /** A page of the library, whole, with the passage that was used in it. Read on a thread of its own. */
    class LibraryPageView : public juce::Component
    {
    public:
        LibraryPageView (std::shared_ptr<llm::Librarian> l, std::function<void()> onClose) : librarian (std::move (l)), closed (std::move (onClose))
        {
            setComponentID ("library.page");
            title.setFont (fontMedium (15.0f)); title.setColour (juce::Label::textColourId, colours::text); title.setMinimumHorizontalScale (1.0f);
            where.setFont (font (12.0f)); where.setColour (juce::Label::textColourId, colours::textDim); where.setMinimumHorizontalScale (1.0f);
            text.setMultiLine (true); text.setReadOnly (true); text.setScrollbarsShown (true); text.setCaretVisible (false); text.setFont (font (13.5f)); text.setComponentID ("library.page.text");
            close.setButtonText ("Close"); close.onClick = [this] { if (closed) closed(); };
            file.setButtonText ("Open the file"); file.setTooltip ("The whole book or manual, in the program that opens such files"); file.onClick = [this] { if (theFile.existsAsFile()) theFile.startAsProcess(); };
            for (auto* c : std::initializer_list<juce::Component*> { &title, &where, &text }) addAndMakeVisible (c);
            addChildComponent (file);
            if (closed) addAndMakeVisible (close);
        }

        void show (const llm::Source& s)
        {
            title.setText (s.isNote ? (s.title.isNotEmpty() ? s.title : juce::String ("A note")) : s.title, juce::dontSendNotification);
            where.setText (s.isNote ? s.where : s.where + (s.found.page > 0 ? ", page " + juce::String (s.found.page) : juce::String()), juce::dontSendNotification);
            text.clear();
            theFile = juce::File();
            if (s.found.index == "yours" || s.found.index == "manuals") theFile = (s.found.index == "yours" ? librarian->yours : librarian->manuals).folder().getChildFile (s.found.doc);
            file.setVisible (theFile != juce::File());
            resized();
            if (s.isNote) { put (s.text, {}); return; }
            put ("Opening the page" + answers::dots(), {});
            const int which = ++asked;
            std::thread ([l = librarian, s, which, safe = juce::Component::SafePointer<LibraryPageView> (this)]
            {
                juce::String t, why;
                const auto page = l->reader.wholePage (s.found, t, why);
                juce::MessageManager::callAsync ([safe, which, page, why, s]
                {
                    if (safe == nullptr || safe->asked != which) return;
                    // the drive away, or the shelf changed since: what was used is still here
                    if (page.isEmpty()) safe->put ("The page could not be opened: " + why + "\n\nThe passage that was used:\n\n" + s.text, {});
                    else safe->put (page.replace ("## ", ""), s.text.replace ("## ", ""));
                });
            }).detach();
        }
        juce::String shownText() const { return text.getText(); }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); g.setColour (colours::line); g.drawVerticalLine (0, 0.0f, (float) getHeight()); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (juce::jmax (26, answers::lineOf (15.0f)));
            if (closed) { close.setBounds (top.removeFromRight (64).withHeight (24)); top.removeFromRight (6); }
            if (file.isVisible()) { file.setBounds (top.removeFromRight (110).withHeight (24)); top.removeFromRight (6); }
            title.setBounds (top);
            where.setBounds (r.removeFromTop (answers::lineOf (12.0f) + 4));
            r.removeFromTop (6);
            text.setBounds (r);
        }

    private:
        std::shared_ptr<llm::Librarian> librarian;
        std::function<void()> closed;
        juce::Label title, where;
        juce::TextEditor text;
        juce::TextButton close, file;
        juce::File theFile;
        int asked = 0;

        void put (const juce::String& page, const juce::String& passage)
        {
            text.clear();
            text.setFont (font (13.5f));
            // the passage as it stands in the page: found by its beginning and its length
            int at = passage.isEmpty() ? -1 : page.indexOf (passage.substring (0, 80));
            int from = 0, to = page.length();
            constexpr int most = 60000;                              // a page as long as a book: what is around the passage
            if (to > most) { from = juce::jlimit (0, to - most, at - most / 2); to = from + most; }
            const int end = at < 0 ? -1 : juce::jmin (to, at + passage.length());
            text.setColour (juce::TextEditor::textColourId, at < 0 ? colours::text : colours::textDim);
            text.insertTextAtCaret (page.substring (from, at < 0 ? to : at));
            if (at < 0) { text.setCaretPosition (0); return; }
            const int caret = text.getCaretPosition();
            text.setColour (juce::TextEditor::textColourId, colours::text);
            text.insertTextAtCaret (page.substring (at, end));
            text.setColour (juce::TextEditor::textColourId, colours::textDim);
            text.insertTextAtCaret (page.substring (end, to));
            text.setCaretPosition (caret);
            text.scrollEditorToPositionCaret (0, juce::jmax (20, text.getHeight() / 5));
        }
    };
}

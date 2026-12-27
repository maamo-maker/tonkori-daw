// Included by EngineSelfTest.cpp. The session's own notes (group 231): the words and how they are set, typed on the pad as a
// person types, kept in the session's file and there again when it opens.

#include "ui/SessionNotesPad.h"

namespace sessionnotestest
{
    namespace sn = tonkori::sessionnotes;
    using KP = juce::KeyPress;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        constexpr int cmd = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier, opt = juce::ModifierKeys::altModifier;
        auto is = [] (const juce::String& what, const juce::String& got, const juce::String& want) { check (got == want, "Session notes: " + what + " (" + got.replace ("\n", " / ") + (got == want ? "" : ", not " + want.replace ("\n", " / ")) + ")"); };
        auto pump = [] (int ms = 1) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

        // ---- the text and its marks
        for (const juce::String marks : { "", "one line", "# A title\n## Verse\nwords **loud** and soft\n\n**all of it**", "a \\* star, a \\\\ stroke\n\\# not a title", "## Refrain\n", "\n\nafter two empty lines" })
            is ("written and read again", sn::Text::fromMarks (marks).toMarks(), marks);
        {
            const auto t = sn::Text::fromMarks (juce::String::fromUTF8 ("# \xc3\x89t\xc3\xa9\nna\xc3\xafve **c\xc5\x93ur** \xf0\x9f\x8e\xb9"));
            is ("letters of any language", t.plain(), juce::String::fromUTF8 ("\xc3\x89t\xc3\xa9\nna\xc3\xafve c\xc5\x93ur \xf0\x9f\x8e\xb9"));
        }

        // ---- typed on the pad
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("notes.tki"));
        {
            tonkori::ui::SessionNotesPad pad (edit->state);
            pad.setSize (420, 560);
            auto& page = pad.getPage();
            auto type = [&] (const juce::String& s) { for (auto p = s.getCharPointer(); ! p.isEmpty();) { const auto c = p.getAndAdvance(); page.keyPressed (c == '\n' ? KP (KP::returnKey, 0, '\r') : KP ((int) c, 0, c)); } };
            auto marks = [&] { return page.get().toMarks(); };
            auto button = [&] (const char* id) { for (auto* c : pad.getChildren()) if (c->getComponentID() == id) if (auto* b = dynamic_cast<juce::Button*> (c)) b->onClick(); };

            page.keyPressed (KP ('1', cmd | opt, 0));
            type ("The Hills\nwalk in ");
            is ("a title chosen, then words; the next line is text", marks(), "# The Hills\nwalk in ");
            page.keyPressed (KP ('b', cmd, 0)); type ("slowly"); page.keyPressed (KP ('b', cmd, 0)); type (", then");
            is ("Cmd B, words, Cmd B", marks(), "# The Hills\nwalk in **slowly**, then");
            is ("what is on the page is what is kept", page.getText(), page.get().plain());
            type ("\nVerse one\nla la");
            page.setCaretPosition (page.getText().indexOf ("Verse") + 2); button ("pad.heading");
            is ("Heading: the whole line", marks(), "# The Hills\nwalk in **slowly**, then\n## Verse one\nla la");
            page.setCaretPosition (page.getText().indexOf ("Verse") + 9); type ("!");
            is ("typed at its end, it is part of it", marks(), "# The Hills\nwalk in **slowly**, then\n## Verse one!\nla la");
            type ("\n"); type ("x");
            is ("Return after a heading: text", marks(), "# The Hills\nwalk in **slowly**, then\n## Verse one!\nx\nla la");
            page.keyPressed (KP ('z', cmd, 0)); page.keyPressed (KP ('z', cmd, 0));
            is ("Cmd Z takes them back", marks(), "# The Hills\nwalk in **slowly**, then\n## Verse one!\nla la");
            page.keyPressed (KP ('z', cmd | shift, 0)); page.keyPressed (KP ('z', cmd, 0));
            const int slowly = page.getText().indexOf ("slowly");
            page.setHighlightedRegion ({ slowly, slowly + 6 }); page.keyPressed (KP ('b', cmd, 0));
            is ("Cmd B on what is bold: not bold", marks(), "# The Hills\nwalk in slowly, then\n## Verse one!\nla la");
            check (page.getHighlightedRegion() == juce::Range<int> (slowly, slowly + 6), "Session notes: and it stays selected");
            page.keyPressed (KP ('z', cmd, 0));
            page.setHighlightedRegion ({ slowly, slowly + 6 }); page.keyPressed (KP (KP::backspaceKey)); type ("fast");
            is ("typed over", marks(), "# The Hills\nwalk in fast, then\n## Verse one!\nla la");
            page.setCaretPosition (page.getText().indexOf ("Verse")); page.keyPressed (KP (KP::backspaceKey));
            is ("a heading joined to the line before is text", marks(), "# The Hills\nwalk in fast, thenVerse one!\nla la");
            page.keyPressed (KP ('z', cmd, 0));
            juce::SystemClipboard::copyTextToClipboard ("two\r\nlines");
            page.moveCaretToEnd(); page.insertTextAtCaret ("two\r\nlines");
            is ("pasted lines", marks(), "# The Hills\nwalk in fast, then\n## Verse one!\nla latwo\nlines");
            const auto smallest = page.fontFor (sn::Style::body).getHeight();
            check (page.fontFor (sn::Style::title).getHeight() > page.fontFor (sn::Style::heading).getHeight() && page.fontFor (sn::Style::heading).getHeight() > smallest && page.fontFor (sn::Style::bold).isBold(), "Session notes: a title is larger than a heading, a heading larger than text, bold is bold");
            button ("pad.larger"); check (page.typeSize() == 17 && page.fontFor (sn::Style::body).getHeight() > smallest, "Session notes: larger type");
            is ("the words are the same after", page.getText(), page.get().plain());
            check (! edit->state.getChildWithName (sn::nodeId).isValid() || edit->state.getChildWithName (sn::nodeId)[sn::textId].toString() != marks(), "Session notes: written to the session a moment later, not at each key");
            pump (500);
            is ("in the session", sn::find (edit->state)[sn::textId].toString(), marks());
            check (! edit->getUndoManager().canUndo(), "Session notes: the session's own Undo has no part in it");
            sn::writeWindow (edit->state, "100 200 420 560", true, page.typeSize());

            const auto shots = juce::SystemStats::getEnvironmentVariable ("TONKORI_SHOTS", {});
            if (shots.isNotEmpty())
            {
                pad.setVisible (true);
                page.set (sn::Text::fromMarks ("# The Hills\nFor voice, piano and tape. **Do not rush.**\n\n## Verse one\nWe came up by the lake road,\nthe engine cold, the radio low.\n\n## Directions\nBars 9 to 16: **half the band.** Bring the room mics up.\nTake 3 has the better ending."));
                const auto f = juce::File (shots).getChildFile ("notes-pad.png");
                f.getParentDirectory().createDirectory(); f.deleteFile();
                if (auto o = f.createOutputStream()) juce::PNGImageFormat().writeImageToStream (pad.createComponentSnapshot (pad.getLocalBounds(), true, 2.0f), *o);
            }
        }

        // ---- through the file and back
        const auto file = dir.getChildFile ("notes.tki");
        edit->editFileRetriever = [file] { return file; };
        const auto was = sn::find (edit->state)[sn::textId].toString();
        te::EditFileOperations (*edit).save (true, true, false);
        auto again = te::loadEditFromFile (engine, file);
        check (again != nullptr, "Session notes: the session opens again");
        if (again != nullptr)
        {
            is ("there again when it opens", sn::read (again->state).toMarks(), was);
            is ("its window's place, open, and its type", sn::find (again->state)[sn::placeId].toString() + ", " + juce::String ((int) (bool) sn::find (again->state)[sn::openId]) + ", " + sn::find (again->state)[sn::sizeId].toString(), "100 200 420 560, 1, 17");
        }
        auto empty = te::createEmptyEdit (engine, dir.getChildFile ("no-notes.tki"));
        { tonkori::ui::SessionNotesPad pad (empty->state); pad.flush(); sn::writeWindow (empty->state, {}, false, 16); }
        check (! sn::find (empty->state).isValid(), "Session notes: a session without them is not written to");
    }
}

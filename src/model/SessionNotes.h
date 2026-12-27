#pragma once

#include <JuceHeader.h>
#include <vector>

/*  The session's own notes: lyrics, directions, what to do next (Window > Session Notes). The text and how its lines and words
    are set (title, heading, bold) are kept in the session's file, readable there: "# " before a title, "## " before a heading,
    ** round what is bold. */

namespace tonkori::sessionnotes
{
    enum class Style : juce::uint8 { body, bold, heading, title };

    /** Characters, each with its style. A line is a title, a heading, or text (of which any part can be bold). */
    struct Text
    {
        std::vector<juce::juce_wchar> chars;
        std::vector<Style> styles;

        int size() const { return (int) chars.size(); }
        bool operator== (const Text& o) const { return chars == o.chars && styles == o.styles; }

        juce::String plain() const { return part (0, size()); }
        juce::String part (int from, int to) const
        {
            from = juce::jlimit (0, size(), from); to = juce::jlimit (from, size(), to);
            if (from == to) return {};
            std::vector<juce::juce_wchar> c (chars.begin() + from, chars.begin() + to);
            c.push_back (0);
            return juce::String (juce::CharPointer_UTF32 (c.data()));
        }

        juce::Range<int> lineAt (int at) const
        {
            at = juce::jlimit (0, size(), at);
            int a = at, b = at;
            while (a > 0 && chars[(size_t) a - 1] != '\n') --a;
            while (b < size() && chars[(size_t) b] != '\n') ++b;
            return { a, b };
        }
        static bool ofLine (Style s) { return s == Style::heading || s == Style::title; }

        /** What is typed at a place takes: the line's style, or the style of what is before it. */
        Style styleAt (int at) const
        {
            const auto line = lineAt (at);
            if (line.isEmpty()) return Style::body;
            return styles[(size_t) juce::jlimit (line.getStart(), line.getEnd() - 1, at - 1)];
        }

        void replace (juce::Range<int> range, const juce::String& with, Style style)
        {
            range = range.getIntersectionWith ({ 0, size() });
            chars.erase (chars.begin() + range.getStart(), chars.begin() + range.getEnd());
            styles.erase (styles.begin() + range.getStart(), styles.begin() + range.getEnd());
            std::vector<juce::juce_wchar> c;
            std::vector<Style> s;
            for (auto p = with.getCharPointer(); ! p.isEmpty();)
            {
                c.push_back (p.getAndAdvance());
                s.push_back (style);
                if (c.back() == '\n' && ofLine (style)) style = Style::body;           // a title or a heading ends with its line
            }
            chars.insert (chars.begin() + range.getStart(), c.begin(), c.end());
            styles.insert (styles.begin() + range.getStart(), s.begin(), s.end());
            tidy();
        }

        /** Title, heading or text: for the whole of each line touched. */
        void setLines (juce::Range<int> range, Style style)
        {
            const auto a = lineAt (range.getStart()).getStart(), b = lineAt (range.getEnd()).getEnd();
            for (int i = a; i < juce::jmin (size(), b + 1); ++i) styles[(size_t) i] = style;
            tidy();
        }
        /** Bold, or not when all of it is bold. (Titles and headings are as they are.) */
        void toggleBold (juce::Range<int> range)
        {
            bool all = true;
            for (int i = range.getStart(); i < range.getEnd(); ++i) all = all && styles[(size_t) i] != Style::body;
            for (int i = range.getStart(); i < range.getEnd(); ++i) if (! ofLine (styles[(size_t) i])) styles[(size_t) i] = all ? Style::body : Style::bold;
        }

        juce::String toMarks() const
        {
            juce::String out;
            bool bold = false;
            for (int i = 0; i < size(); ++i)
            {
                const auto c = chars[(size_t) i];
                const auto s = styles[(size_t) i];
                const bool starts = i == 0 || chars[(size_t) i - 1] == '\n';
                if (bold && s != Style::bold) { out << "**"; bold = false; }
                if (starts && c != '\n') { if (s == Style::title) out << "# "; else if (s == Style::heading) out << "## "; }
                if (c == '\n') { if (bold) { out << "**"; bold = false; } out << "\n"; continue; }                // (bold is written line by line)
                if (! bold && s == Style::bold) { out << "**"; bold = true; }
                if (c == '*' || c == '\\' || (c == '#' && starts)) out << "\\";
                out << juce::String::charToString (c);
            }
            if (bold) out << "**";
            return out;
        }

        static Text fromMarks (const juce::String& marks)
        {
            Text t;
            for (auto line : juce::StringArray::fromLines (marks))
            {
                auto style = Style::body;
                if (line.startsWith ("## ")) { style = Style::heading; line = line.substring (3); }
                else if (line.startsWith ("# ")) { style = Style::title; line = line.substring (2); }
                for (auto p = line.getCharPointer(); ! p.isEmpty();)
                {
                    auto c = p.getAndAdvance();
                    if (c == '*' && *p == '*') { p.getAndAdvance(); if (! ofLine (style)) style = style == Style::bold ? Style::body : Style::bold; continue; }
                    if (c == '\\' && ! p.isEmpty()) c = p.getAndAdvance();
                    t.chars.push_back (c); t.styles.push_back (style);
                }
                t.chars.push_back ('\n'); t.styles.push_back (style);
            }
            if (! t.chars.empty()) { t.chars.pop_back(); t.styles.pop_back(); }                    // (the last line has no end)
            t.tidy();
            return t;
        }

    private:
        /** A line that is a title or a heading is one to its end. */
        void tidy()
        {
            for (int a = 0; a < size();)
            {
                const auto line = lineAt (a);
                if (! line.isEmpty() && ofLine (styles[(size_t) line.getStart()]))
                    for (int i = line.getStart(); i < line.getEnd(); ++i) styles[(size_t) i] = styles[(size_t) line.getStart()];
                else
                    for (int i = line.getStart(); i < line.getEnd(); ++i) if (ofLine (styles[(size_t) i])) styles[(size_t) i] = Style::body;
                if (line.getEnd() < size()) styles[(size_t) line.getEnd()] = line.isEmpty() ? Style::body : styles[(size_t) line.getEnd() - 1];
                a = line.getEnd() + 1;
            }
        }
    };

    //==============================================================================
    // In the session: one child of its state.
    inline const juce::Identifier nodeId { "TKNOTES" }, textId { "text" }, placeId { "place" }, openId { "open" }, sizeId { "type" };

    inline juce::ValueTree find (const juce::ValueTree& session) { return session.getChildWithName (nodeId); }
    inline Text read (const juce::ValueTree& session) { return Text::fromMarks (find (session)[textId].toString()); }
    /** Not a step of the session's Undo: the pad has its own. Nothing is written for a session that has no notes. */
    inline void write (juce::ValueTree session, const Text& t)
    {
        auto n = find (session);
        if (! n.isValid()) { if (t.size() == 0) return; n = juce::ValueTree (nodeId); session.appendChild (n, nullptr); }
        n.setProperty (textId, t.toMarks(), nullptr);
    }
    /** Where the window was, whether it was open, how large its type was. */
    inline void writeWindow (juce::ValueTree session, const juce::String& place, bool open, int typeSize)
    {
        auto n = find (session);
        if (! n.isValid()) { if (! open) return; n = juce::ValueTree (nodeId); session.appendChild (n, nullptr); }
        if (place.isNotEmpty()) n.setProperty (placeId, place, nullptr);
        n.setProperty (openId, open, nullptr);
        n.setProperty (sizeId, typeSize, nullptr);
    }
}

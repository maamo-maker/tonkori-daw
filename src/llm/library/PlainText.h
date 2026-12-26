#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

/*  Text, for Tonkori LLM's library: a web page as plain text, letters folded so that "Boléro" and "bolero", "œuvre" and
    "oeuvre" are one word, and a long page cut into passages. Standard C++ only, because two programs use it: the app, and
    the reader (helper/main.cpp), which has no JUCE in it. Everything is UTF-8. */

namespace tonkori::llm::text
{
    /** The next letter of a UTF-8 string, moving `i` past it. A broken one counts as itself, so nothing stops. */
    inline uint32_t nextLetter (const std::string& s, size_t& i)
    {
        const auto at = [&] (size_t n) { return n < s.size() ? (unsigned char) s[n] : (unsigned char) 0; };
        const unsigned char a = at (i);
        const auto more = [&] (size_t n) { return (at (n) & 0xc0) == 0x80; };
        if (a < 0x80) { ++i; return a; }
        if (a >= 0xc2 && a < 0xe0 && more (i + 1)) { const uint32_t c = ((a & 0x1fu) << 6) | (at (i + 1) & 0x3fu); i += 2; return c; }
        if (a >= 0xe0 && a < 0xf0 && more (i + 1) && more (i + 2)) { const uint32_t c = ((a & 0x0fu) << 12) | ((at (i + 1) & 0x3fu) << 6) | (at (i + 2) & 0x3fu); i += 3; return c; }
        if (a >= 0xf0 && a < 0xf5 && more (i + 1) && more (i + 2) && more (i + 3))
        { const uint32_t c = ((a & 0x07u) << 18) | ((at (i + 1) & 0x3fu) << 12) | ((at (i + 2) & 0x3fu) << 6) | (at (i + 3) & 0x3fu); i += 4; return c; }
        ++i;
        return 0xfffd;
    }

    inline void addLetter (std::string& s, uint32_t c)
    {
        if (c < 0x80) s += (char) c;
        else if (c < 0x800) { s += (char) (0xc0 | (c >> 6)); s += (char) (0x80 | (c & 0x3f)); }
        else if (c < 0x10000) { s += (char) (0xe0 | (c >> 12)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
        else if (c < 0x110000) { s += (char) (0xf0 | (c >> 18)); s += (char) (0x80 | ((c >> 12) & 0x3f)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
    }

    /** A letter without its case and accent, as plain letters ("É" is "e", "œ" is "oe"); empty for what is not a letter or digit. */
    inline std::string foldLetter (uint32_t c)
    {
        if (c < 0x80) return std::isalnum ((int) c) ? std::string (1, (char) std::tolower ((int) c)) : std::string();
        // Latin-1 and Latin Extended-A by the plain letter under each; the rest of the alphabets as they are
        static const char* const latin1 = "aaaaaa*ceeeeiiiidnooooo-ouuuuy**aaaaaa*ceeeeiiiidnooooo-ouuuuy*y";       // 0xc0 to 0xff
        static const char* const extended = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiii**jjkkklllllllllln"
                                            "nnnnn***oooooo**rrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";      // 0x100 to 0x17f
        if (c >= 0xc0 && c <= 0xff)
        {
            if (c == 0xc6 || c == 0xe6) return "ae";
            if (c == 0xdf) return "ss";
            if (c == 0xde || c == 0xfe) return "th";
            const char p = latin1[c - 0xc0];
            return p == '-' || p == '*' ? std::string() : std::string (1, p);
        }
        if (c == 0x152 || c == 0x153) return "oe";
        if (c == 0x132 || c == 0x133) return "ij";
        if (c == 0x14a || c == 0x14b) return "n";
        if (c >= 0x100 && c < 0x100 + std::strlen (extended)) { const char p = extended[c - 0x100]; return p == '*' ? std::string() : std::string (1, p); }
        if (c >= 0x218 && c <= 0x21b) return c < 0x21a ? "s" : "t";
        if (c >= 0x300 && c <= 0x36f) return {};                     // an accent written apart from its letter
        if (c >= 0x370 && c < 0x2000) { std::string s; addLetter (s, c >= 0x391 && c <= 0x3a9 ? c + 32 : c >= 0x410 && c <= 0x42f ? c + 32 : c); return s; }
        if (c >= 0x3040 && c < 0xfb00) { std::string s; addLetter (s, c); return s; }
        return {};
    }

    inline bool isAccentAlone (uint32_t c) { return c >= 0x300 && c <= 0x36f; }

    struct Word { std::string folded; size_t from = 0, to = 0; };   // where it stands in the text it was taken from

    /** The words of a text, folded. An apostrophe or a hyphen ends one ("l'orchestre" is two). */
    inline std::vector<Word> words (const std::string& s)
    {
        std::vector<Word> out;
        Word w;
        for (size_t i = 0; i < s.size();)
        {
            const size_t start = i;
            const auto c = nextLetter (s, i);
            const auto f = foldLetter (c);
            if (! f.empty()) { if (w.folded.empty()) w.from = start; w.folded += f; w.to = i; }
            else if (! w.folded.empty() && ! isAccentAlone (c)) { out.push_back (w); w = {}; }
            else if (! w.folded.empty()) w.to = i;
        }
        if (! w.folded.empty()) out.push_back (w);
        return out;
    }

    /** Folded, one space between words. */
    inline std::string fold (const std::string& s)
    {
        std::string out;
        for (auto& w : words (s)) { if (! out.empty()) out += ' '; out += w.folded; }
        return out;
    }

    //==============================================================================
    inline uint32_t entity (const std::string& name)
    {
        if (name.size() > 1 && name[0] == '#')
        {
            const bool hex = name.size() > 2 && (name[1] == 'x' || name[1] == 'X');
            const auto n = std::strtoul (name.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
            return n >= 0x20 && n < 0x110000 && ! (n >= 0xd800 && n < 0xe000) ? (uint32_t) n : n == 9 || n == 10 || n == 13 ? 0x20u : 0;
        }
        static const std::map<std::string, uint32_t> known {
            { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", ' ' }, { "ensp", ' ' }, { "emsp", ' ' }, { "thinsp", ' ' }, { "shy", 0xad },
            { "ndash", 0x2013 }, { "mdash", 0x2014 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201c }, { "rdquo", 0x201d }, { "laquo", 0xab }, { "raquo", 0xbb },
            { "hellip", 0x2026 }, { "bull", 0x2022 }, { "middot", 0xb7 }, { "deg", 0xb0 }, { "times", 0xd7 }, { "divide", 0xf7 }, { "plusmn", 0xb1 }, { "micro", 0xb5 }, { "frac12", 0xbd }, { "frac14", 0xbc },
            { "copy", 0xa9 }, { "reg", 0xae }, { "trade", 0x2122 }, { "euro", 0x20ac }, { "pound", 0xa3 }, { "cent", 0xa2 }, { "sect", 0xa7 }, { "para", 0xb6 }, { "sharp", 0x266f }, { "flat", 0x266d }, { "natural", 0x266e },
            { "agrave", 0xe0 }, { "aacute", 0xe1 }, { "acirc", 0xe2 }, { "atilde", 0xe3 }, { "auml", 0xe4 }, { "aring", 0xe5 }, { "aelig", 0xe6 }, { "ccedil", 0xe7 }, { "egrave", 0xe8 }, { "eacute", 0xe9 }, { "ecirc", 0xea }, { "euml", 0xeb },
            { "igrave", 0xec }, { "iacute", 0xed }, { "icirc", 0xee }, { "iuml", 0xef }, { "ntilde", 0xf1 }, { "ograve", 0xf2 }, { "oacute", 0xf3 }, { "ocirc", 0xf4 }, { "otilde", 0xf5 }, { "ouml", 0xf6 }, { "oslash", 0xf8 },
            { "ugrave", 0xf9 }, { "uacute", 0xfa }, { "ucirc", 0xfb }, { "uuml", 0xfc }, { "yuml", 0xff }, { "szlig", 0xdf }, { "oelig", 0x153 }, { "OElig", 0x152 },
            { "Agrave", 0xc0 }, { "Aacute", 0xc1 }, { "Acirc", 0xc2 }, { "Auml", 0xc4 }, { "Aring", 0xc5 }, { "AElig", 0xc6 }, { "Ccedil", 0xc7 }, { "Egrave", 0xc8 }, { "Eacute", 0xc9 }, { "Ecirc", 0xca }, { "Euml", 0xcb },
            { "Icirc", 0xce }, { "Iuml", 0xcf }, { "Ocirc", 0xd4 }, { "Ouml", 0xd6 }, { "Oslash", 0xd8 }, { "Ugrave", 0xd9 }, { "Ucirc", 0xdb }, { "Uuml", 0xdc } };
        const auto f = known.find (name);
        return f == known.end() ? 0 : f->second;
    }

    /** What starts a heading's line in the plain text: "## " and the heading. */
    inline constexpr const char* headingMark = "## ";

    /** A web page as plain text: a blank line between paragraphs, headings on lines of their own that begin with "## ", a
        table's row on one line. Scripts, styles, footnote numbers, navigation and anything meant for the eye only is left out. */
    inline std::string fromHtml (const std::string& h)
    {
        std::string out;
        out.reserve (h.size() / 3);
        int skipping = 0;                                            // inside something left out, this deep
        std::string skipTag;
        bool heading = false, pre = false;
        const auto endsWith = [&] (const char* e) { const size_t n = std::strlen (e); return out.size() >= n && out.compare (out.size() - n, n, e) == 0; };
        const auto line = [&] { while (! out.empty() && out.back() == ' ') out.pop_back(); if (! out.empty() && out.back() != '\n') out += '\n'; };
        const auto paragraph = [&] { line(); if (! out.empty() && ! endsWith ("\n\n")) out += '\n'; };
        const auto space = [&] { if (! out.empty() && out.back() != ' ' && out.back() != '\n') out += ' '; };
        const size_t n = h.size();
        for (size_t i = 0; i < n;)
        {
            const char c = h[i];
            if (c == '<')
            {
                if (h.compare (i, 4, "<!--") == 0) { const auto e = h.find ("-->", i + 4); i = e == std::string::npos ? n : e + 3; continue; }
                // the tag's own end, not a ">" inside a quoted value
                size_t e = i + 1;
                for (char q = 0; e < n && (q != 0 || h[e] != '>'); ++e) { if (q != 0) { if (h[e] == q) q = 0; } else if (h[e] == '"' || h[e] == '\'') q = h[e]; }
                if (e >= n) break;
                const std::string tag = h.substr (i + 1, e - i - 1);
                i = e + 1;
                const bool closing = ! tag.empty() && tag[0] == '/';
                const bool alone = ! tag.empty() && tag.back() == '/';
                std::string name;
                for (size_t k = closing ? 1 : 0; k < tag.size() && std::isalnum ((unsigned char) tag[k]); ++k) name += (char) std::tolower ((unsigned char) tag[k]);
                if (skipping > 0)
                {
                    if (name == skipTag) skipping += closing ? -1 : alone ? 0 : 1;
                    continue;
                }
                if (! closing && ! alone)
                {
                    const auto has = [&] (const char* what) { return tag.find (what) != std::string::npos; };
                    const bool leftOut = name == "script" || name == "style" || name == "head" || name == "nav" || name == "svg" || name == "math" || name == "noscript" || name == "template" || name == "button" || name == "form"
                        || (name == "sup" && (has ("reference") || has ("noprint")))
                        || ((name == "div" || name == "table" || name == "ul" || name == "ol" || name == "span" || name == "section")
                            && (has ("navbox") || has ("noprint") || has ("mw-editsection") || has ("reflist") || has ("references") || has ("metadata") || has ("display:none") || has ("display: none") || has ("vertical-navbox") || has ("catlinks")));
                    if (leftOut) { skipping = 1; skipTag = name; if (name != "sup") space(); continue; }
                }
                if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6')
                {
                    paragraph();
                    heading = ! closing;
                    if (heading) out += headingMark;
                }
                else if (name == "p" || name == "div" || name == "section" || name == "article" || name == "blockquote" || name == "table" || name == "ul" || name == "ol" || name == "dl" || name == "figure" || name == "body" || name == "hr") { if (! heading) paragraph(); }
                else if (name == "pre") { paragraph(); pre = ! closing; }
                else if (name == "tr" || name == "li" || name == "dt" || name == "dd" || name == "br" || name == "caption" || name == "figcaption") { if (! heading) line(); else space(); if (name == "li" && ! closing) out += "- "; }
                else if ((name == "td" || name == "th") && closing) { space(); if (! out.empty() && out.back() == ' ') out += "| "; }
                continue;
            }
            if (skipping > 0) { ++i; continue; }
            if (c == '&')
            {
                const auto e = h.find (';', i);
                if (e != std::string::npos && e - i <= 10)
                    if (const auto u = entity (h.substr (i + 1, e - i - 1)); u != 0)
                    {
                        if (u == ' ' || u == 0xa0) space(); else if (u != 0xad) addLetter (out, u);
                        i = e + 1;
                        continue;
                    }
                out += '&'; ++i;
                continue;
            }
            if (c == '\n' && pre) { line(); ++i; continue; }
            if (c == ' ' || c == '\n' || c == '\t' || c == '\r') { space(); ++i; continue; }
            if ((unsigned char) c == 0xc2 && i + 1 < n && (unsigned char) h[i + 1] == 0xa0) { space(); i += 2; continue; }     // a space that does not break
            if ((unsigned char) c >= 0x20 || c == 0) { if (c != 0) out += c; }
            ++i;
        }
        // a table's row that ends in a bar; three blank lines; an empty heading
        std::string tidy;
        size_t from = 0;
        bool blank = true;
        while (from < out.size())
        {
            auto to = out.find ('\n', from);
            if (to == std::string::npos) to = out.size();
            auto l = out.substr (from, to - from);
            while (! l.empty() && (l.back() == ' ' || l.back() == '|')) l.pop_back();
            if (l == "##" || l == "-") l.clear();
            if (! l.empty()) { tidy += l; tidy += '\n'; blank = false; }
            else if (! blank) { tidy += '\n'; blank = true; }
            from = to + 1;
        }
        while (! tidy.empty() && tidy.back() == '\n') tidy.pop_back();
        return tidy;
    }

    //==============================================================================
    /** A piece of a page, small enough that several fit in front of the model. */
    struct Passage
    {
        std::string heading, text;
        size_t from = 0;                                             // where it begins in the page's plain text
        int page = 0;                                                // a book's own page, from 1; 0: it has none
        double score = 0;
    };

    /** Cuts a plain text at its paragraphs into passages of about `size` letters (never over twice that). Each carries the
        heading it stands under. A paragraph longer than that is cut at the end of a sentence. */
    inline std::vector<Passage> passages (const std::string& t, size_t size = 1100)
    {
        std::vector<Passage> out;
        std::string heading;
        Passage now;
        const auto put = [&]
        {
            while (! now.text.empty() && (now.text.back() == '\n' || now.text.back() == ' ')) now.text.pop_back();
            if (! now.text.empty()) out.push_back (now);
            now = {};
        };
        const auto add = [&] (const std::string& piece, size_t at)
        {
            if (! now.text.empty() && now.text.size() + piece.size() > size) put();
            if (now.text.empty()) { now.from = at; now.heading = heading; }
            now.text += piece;
        };
        for (size_t from = 0; from < t.size();)
        {
            auto to = t.find ('\n', from);
            if (to == std::string::npos) to = t.size();
            const auto l = t.substr (from, to - from);
            if (l.compare (0, 3, headingMark) == 0) { put(); heading = l.substr (3); }
            else if (l.empty()) { if (now.text.size() > size * 2 / 3) put(); else if (! now.text.empty()) now.text += '\n'; }
            else if (l.size() <= size * 2) add (l + "\n", from);
            else
                for (size_t a = 0; a < l.size();)
                {
                    size_t b = std::min (l.size(), a + size);
                    if (b < l.size())
                    {
                        const auto stop = l.rfind (". ", b);
                        if (stop != std::string::npos && stop > a + size / 3) b = stop + 1;
                        else if (const auto sp = l.rfind (' ', b); sp != std::string::npos && sp > a + size / 3) b = sp;
                        else while (b < l.size() && ((unsigned char) l[b] & 0xc0) == 0x80) ++b;       // never inside a letter
                    }
                    add (l.substr (a, b - a) + "\n", from + a);
                    a = b;
                    while (a < l.size() && l[a] == ' ') ++a;
                }
            from = to + 1;
        }
        put();
        return out;
    }

    /** The words that carry nothing in a search, English and French, folded. */
    inline bool isSmallWord (const std::string& w)
    {
        static const char* const small = " a an and are as at be been but by can did do does for from had has have how i if in into is it its me more most my no not of on or our should so than that the their them then there these they this "
            "to too us was we were what when where which who why will with would you your about "
            "au aux avec c ce ces cet cette comment d dans de des du elle elles en est et etait etaient ete il ils j je l la le les leur leurs lui m ma mais mes mon n ne nos notre nous on ont ou par pas plus pour pourquoi qu quand que quel quelle quelles quels qui "
            "s sa sans se ses si son sont sur t ta te tes ton tu un une vos votre vous y ";
        return w.size() > 0 && std::strstr (small, (" " + w + " ").c_str()) != nullptr;
    }

    /** Close enough to be the same word in another form: "orchestration" and "orchestral" share their first letters. */
    inline bool sameRoot (const std::string& a, const std::string& b)
    {
        if (a == b) return true;
        const size_t n = std::min (a.size(), b.size());
        if (n < 4) return false;
        size_t k = 0;
        while (k < n && a[k] == b[k]) ++k;
        return k >= 4 && k + 3 >= n && k * 10 >= std::max (a.size(), b.size()) * 6;
    }

    /** Puts a page's passages in order for the words asked: rare words of the question count more, a heading that says them
        too, and words that stand together. Only passages with at least one are kept, best first. */
    inline std::vector<Passage> best (std::vector<Passage> all, const std::string& asked, size_t count)
    {
        std::vector<std::string> want;
        for (auto& w : words (asked)) if (! isSmallWord (w.folded) && std::find (want.begin(), want.end(), w.folded) == want.end()) want.push_back (w.folded);
        if (want.empty() || all.empty()) return {};
        std::vector<std::vector<int>> hits (all.size(), std::vector<int> (want.size(), 0));
        std::vector<int> inHow (want.size(), 0);
        for (size_t p = 0; p < all.size(); ++p)
        {
            for (auto& w : words (all[p].heading)) for (size_t k = 0; k < want.size(); ++k) if (sameRoot (w.folded, want[k])) hits[p][k] += 2;
            for (auto& w : words (all[p].text))    for (size_t k = 0; k < want.size(); ++k) if (sameRoot (w.folded, want[k])) ++hits[p][k];
            for (size_t k = 0; k < want.size(); ++k) if (hits[p][k] > 0) ++inHow[k];
        }
        for (size_t p = 0; p < all.size(); ++p)
        {
            double score = 0;
            int kinds = 0;
            for (size_t k = 0; k < want.size(); ++k)
                if (hits[p][k] > 0)
                {
                    const double rare = 1.0 + (double) all.size() / (1.0 + inHow[k]);
                    double weight = 0; for (double r = rare; r > 1.0; r /= 2.0) weight += 0.35;
                    score += (0.4 + weight) * (hits[p][k] / (hits[p][k] + 1.2)) * 2.2;
                    ++kinds;
                }
            all[p].score = score * (0.5 + 0.5 * kinds / (double) want.size()) + (p == 0 ? 0.05 : 0.0);      // the first one says what the page is about
        }
        all.erase (std::remove_if (all.begin(), all.end(), [] (const Passage& p) { return p.score <= 0.06; }), all.end());
        std::stable_sort (all.begin(), all.end(), [] (const Passage& a, const Passage& b) { return a.score > b.score; });
        if (all.size() > count) all.resize (count);
        return all;
    }
}

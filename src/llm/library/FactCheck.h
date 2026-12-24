#pragma once
#include "PlainText.h"
#include <cmath>
#include <set>

/*  The check on an answer (docs/PLAN-TONKORI-LLM.md, section 5, step 5), done in code and not by a model: every name, date
    and number in it is looked for in the pages it was given. What is not there came from the model's memory, and is shown so.

    What it does not see, so that nobody takes it for more than it is: a sentence that joins two true facts wrongly, a name
    that is one word and begins its sentence (it cannot be told from any other word there), and numbers up to twelve written
    as words. What the question itself says is not checked: repeating it is not a claim. */

namespace tonkori::llm::facts
{
    struct Mark { enum class Kind { name, date, number } kind = Kind::name; size_t from = 0, to = 0; std::string text; };
    struct Date { int year = 0, month = 0, day = 0; };

    namespace detail
    {
        struct Token
        {
            size_t from = 0, to = 0;
            std::string folded;                                      // a word's; a number's digits as written
            bool number = false, capital = false, allCapitals = false, startsSentence = false, glued = false;       // glued: a letter touches the number (V7, C4, 1920s)
            char after = 0;                                          // the letter that touches a number's end
        };

        inline bool isUpper (uint32_t c)
        {
            if (c >= 'A' && c <= 'Z') return true;
            if (c >= 0xc0 && c <= 0xde && c != 0xd7) return true;
            if (c >= 0x100 && c <= 0x17f) return c == 0x152 || (c != 0x153 && (c < 0x139 || c > 0x148 ? c % 2 == 0 : c % 2 == 1) && c != 0x138 && c != 0x149 && c != 0x17a && c != 0x17c && c != 0x17e);
            return c >= 0x410 && c <= 0x42f;
        }
        inline bool isDigit (char c) { return c >= '0' && c <= '9'; }

        inline std::vector<Token> tokens (const std::string& s)
        {
            std::vector<Token> out;
            bool fresh = true;                                       // the next word begins a sentence
            for (size_t i = 0; i < s.size();)
            {
                if (isDigit (s[i]))
                {
                    Token t; t.number = true; t.from = i; t.startsSentence = fresh; fresh = false;
                    t.glued = ! out.empty() && out.back().to == i && ! out.back().number;
                    // digits, and what may stand between them: , . : and the spaces that group thousands
                    size_t group = i;                                // where the last run of digits began
                    while (i < s.size())
                    {
                        if (isDigit (s[i])) { ++i; continue; }
                        const size_t k = i;
                        size_t next = i;
                        const auto c = text::nextLetter (s, next);
                        const bool space = c == 0xa0 || c == 0x202f || c == 0x2009 || (c == ' ' && next + 3 <= s.size() && isDigit (s[next]) && isDigit (s[next + 1]) && isDigit (s[next + 2]) && (next + 3 == s.size() || ! isDigit (s[next + 3])) && i - group <= 3);
                        const bool between = c == ',' || c == '.' || c == ':' || c == 0x2019 || c == '\'' || space;
                        if (between && next < s.size() && isDigit (s[next])) { i = group = next; continue; }
                        i = k;
                        break;
                    }
                    t.to = i; t.folded = s.substr (t.from, t.to - t.from);
                    if (i < s.size() && std::isalpha ((unsigned char) s[i])) t.after = s[i];
                    out.push_back (t);
                    continue;
                }
                size_t start = i;
                const auto c = text::nextLetter (s, i);
                const auto f = text::foldLetter (c);
                if (f.empty())
                {
                    if (c == '.' || c == '!' || c == '?' || c == '\n' || c == ':' || c == 0x2026 || c == 0x2022) { if (c != '.' || out.empty() || out.back().number || out.back().folded.size() > 2 || ! out.back().capital || out.back().to != start) fresh = true; }
                    continue;
                }
                Token t; t.from = start; t.startsSentence = fresh; fresh = false;
                t.capital = isUpper (c);
                int capitals = t.capital ? 1 : 0, letters = 1;
                t.folded = f; t.to = i;
                while (i < s.size() && ! isDigit (s[i]))
                {
                    size_t n = i;
                    const auto d = text::nextLetter (s, n);
                    const auto g = text::foldLetter (d);
                    if (g.empty() && ! text::isAccentAlone (d)) break;
                    if (! g.empty()) { ++letters; if (isUpper (d)) ++capitals; }
                    t.folded += g; i = n; t.to = i;
                }
                t.allCapitals = letters > 1 && capitals == letters;
                out.push_back (t);
            }
            return out;
        }

        inline int month (const std::string& w)
        {
            static const char* const names[12][4] = { { "january", "janvier", "jan", "janv" }, { "february", "fevrier", "feb", "fevr" }, { "march", "mars", "mar", "" }, { "april", "avril", "apr", "avr" }, { "may", "mai", "", "" }, { "june", "juin", "jun", "" },
                                                       { "july", "juillet", "jul", "juil" }, { "august", "aout", "aug", "" }, { "september", "septembre", "sep", "sept" }, { "october", "octobre", "oct", "" }, { "november", "novembre", "nov", "" }, { "december", "decembre", "dec", "" } };
            for (int m = 0; m < 12; ++m) for (auto* n : names[m]) if (*n != 0 && w == n) return m + 1;
            return 0;
        }

        inline int wordNumber (const std::string& w)
        {
            static const std::map<std::string, int> known {
                { "one", 1 }, { "two", 2 }, { "three", 3 }, { "four", 4 }, { "five", 5 }, { "six", 6 }, { "seven", 7 }, { "eight", 8 }, { "nine", 9 }, { "ten", 10 }, { "eleven", 11 }, { "twelve", 12 }, { "thirteen", 13 }, { "fourteen", 14 },
                { "fifteen", 15 }, { "sixteen", 16 }, { "seventeen", 17 }, { "eighteen", 18 }, { "nineteen", 19 }, { "twenty", 20 }, { "thirty", 30 }, { "forty", 40 }, { "fifty", 50 }, { "sixty", 60 }, { "seventy", 70 }, { "eighty", 80 }, { "ninety", 90 },
                { "hundred", 100 }, { "thousand", 1000 }, { "un", 1 }, { "une", 1 }, { "deux", 2 }, { "trois", 3 }, { "quatre", 4 }, { "cinq", 5 }, { "sept", 7 }, { "huit", 8 }, { "neuf", 9 }, { "dix", 10 }, { "onze", 11 }, { "douze", 12 },
                { "treize", 13 }, { "quatorze", 14 }, { "quinze", 15 }, { "seize", 16 }, { "vingt", 20 }, { "trente", 30 }, { "quarante", 40 }, { "cinquante", 50 }, { "soixante", 60 }, { "septante", 70 }, { "nonante", 90 }, { "cent", 100 }, { "mille", 1000 } };
            const auto f = known.find (w);
            return f == known.end() ? 0 : f->second;
        }

        /** The words from `i` on that make one number ("twenty-five", "dix-huit", "quatre-vingt-dix"), or 0; `count`: how many words. */
        inline int spelled (const std::vector<Token>& t, size_t i, size_t& count)
        {
            count = 0;
            int total = 0, last = 0;
            for (size_t k = i; k < t.size() && ! t[k].number; ++k)
            {
                if (count > 0 && t[k].from > t[k - 1].to + 1) break;
                if (count > 0 && (t[k].folded == "and" || t[k].folded == "et") && k + 1 < t.size() && last >= 20 && wordNumber (t[k + 1].folded) > 0 && wordNumber (t[k + 1].folded) < 20) { ++count; continue; }
                const int n = wordNumber (t[k].folded.size() > 4 && t[k].folded == "vingts" ? "vingt" : t[k].folded);
                if (n == 0) break;
                if (count == 0) { total = last = n; count = 1; continue; }
                if (n >= 100) { total = (total == 0 ? 1 : total) * n; last = n; ++count; }
                else if (total == 4 && n == 20) { total = 80; last = 20; ++count; }
                else if (last >= 20 && n < 20 && (n < 10 || last == 60 || last == 20 || last >= 100)) { total += n; last = n; ++count; }
                else if (last == 10 && n >= 7 && n <= 9) { total += n; last = n; ++count; }
                else if (last >= 100 && n < 100) { total += n; last = n; ++count; }
                else break;
            }
            return total;
        }

        inline std::string tidyNumber (std::string s)
        {
            const auto dot = s.find ('.');
            if (dot != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
            const auto first = s.find_first_not_of ('0');
            s = first == std::string::npos ? "0" : s[first] == '.' ? "0" + s.substr (first) : s.substr (first);
            return s;
        }

        /** What a written number can mean: "1,875" is 1875 and also 1.875, "12,5" only 12.5, "15:50" itself. */
        inline std::vector<std::string> readings (const std::string& written)
        {
            if (written.find (':') != std::string::npos) return { written };
            std::string plain;                                       // , and . kept, the rest of what groups thousands taken out
            std::vector<size_t> marks;
            for (size_t i = 0; i < written.size();)
            {
                size_t n = i;
                const auto c = text::nextLetter (written, n);
                if (c < 0x80 && isDigit ((char) c)) plain += (char) c;
                else if (c == ',' || c == '.') { marks.push_back (plain.size()); plain += (char) c; }
                i = n;
            }
            const auto without = [&] (bool keepLast) { std::string s; for (size_t i = 0; i < plain.size(); ++i) { if (isDigit (plain[i])) s += plain[i]; else if (keepLast && i == marks.back()) s += '.'; } return tidyNumber (s); };
            if (marks.empty()) return { tidyNumber (plain) };
            bool groups = marks[0] <= 3 && marks[0] > 0;             // every mark followed by exactly three digits
            for (size_t k = 0; k < marks.size(); ++k) if ((k + 1 < marks.size() ? marks[k + 1] : plain.size()) - marks[k] != 4) groups = false;
            std::vector<std::string> out;
            if (groups) out.push_back (without (false));
            bool same = true; for (auto m : marks) same = same && plain[m] == plain[marks[0]];
            if (marks.size() == 1 || ! same) out.push_back (without (true));
            if (out.empty()) out.push_back (without (false));
            return out;
        }

        inline int asInt (const Token& t) { for (char c : t.folded) if (! isDigit (c)) return -1; return t.folded.size() <= 4 ? std::atoi (t.folded.c_str()) : -1; }
        inline bool isYear (int n) { return n >= 1000 && n <= 2099; }

        struct Dated { Date date; size_t first = 0, last = 0; };     // the tokens it is made of
        inline std::vector<Dated> dates (const std::vector<Token>& t, const std::string& s)
        {
            std::vector<Dated> out;
            const auto close = [&] (size_t a, size_t b) { return b < t.size() && t[b].from - t[a].to <= 3 && s.substr (t[a].to, t[b].from - t[a].to).find ('\n') == std::string::npos; };
            for (size_t i = 0; i < t.size(); ++i)
            {
                if (t[i].number)
                {
                    // 1928-11-22, and 22.11.1928
                    if (i + 2 < t.size() && t[i + 1].number && t[i + 2].number && t[i + 1].from == t[i].to + 1 && t[i + 2].from == t[i + 1].to + 1 && s[t[i].to] == '-' && s[t[i + 1].to] == '-' && isYear (asInt (t[i])))
                    { out.push_back ({ { asInt (t[i]), asInt (t[i + 1]), asInt (t[i + 2]) }, i, i + 2 }); i += 2; continue; }
                    int d = 0, m = 0, y = 0;
                    if (std::sscanf (t[i].folded.c_str(), "%2d.%2d.%4d", &d, &m, &y) == 3 && isYear (y) && m >= 1 && m <= 12 && d >= 1 && d <= 31) out.push_back ({ { y, m, d }, i, i });
                    continue;
                }
                const int m = month (t[i].folded);
                if (m == 0) continue;
                Dated x { { 0, m, 0 }, i, i };
                size_t before = i;
                if (i > 0 && (t[i - 1].folded == "of" || t[i - 1].folded == "st" || t[i - 1].folded == "nd" || t[i - 1].folded == "rd" || t[i - 1].folded == "th" || t[i - 1].folded == "er")) before = i - 1;
                if (before > 0 && before != i && (t[before - 1].folded == "st" || t[before - 1].folded == "nd" || t[before - 1].folded == "rd" || t[before - 1].folded == "th")) --before;
                if (before > 0 && t[before - 1].number && close (before - 1, before) && asInt (t[before - 1]) >= 1 && asInt (t[before - 1]) <= 31) { x.date.day = asInt (t[before - 1]); x.first = before - 1; }
                size_t next = i + 1;
                if (x.date.day == 0 && close (i, next) && t[next].number && asInt (t[next]) >= 1 && asInt (t[next]) <= 31)
                {
                    x.date.day = asInt (t[next]); x.last = next; ++next;
                    if (next < t.size() && (t[next].folded == "st" || t[next].folded == "nd" || t[next].folded == "rd" || t[next].folded == "th")) { x.last = next; ++next; }
                }
                if (close (next - 1, next) && t[next].number && isYear (asInt (t[next]))) { x.date.year = asInt (t[next]); x.last = next; }
                if (x.date.day == 0 && x.date.year == 0) continue;   // "may", "mars": a word like any other
                out.push_back (x);
                i = x.last;
            }
            return out;
        }

        /** Capitals that are no claim: languages and peoples, days, what a program or a score calls everything. */
        inline bool isPlainCapital (const std::string& w)
        {
            static const char* const plain = " english french german italian spanish russian american british european canadian african asian latin greek jewish japanese chinese indian hungarian austrian polish czech dutch belgian swiss norwegian finnish danish swedish irish "
                "scottish welsh portuguese brazilian cuban mexican acadian western eastern northern southern christian catholic baroque classical romantic renaissance medieval modern "
                "monday tuesday wednesday thursday friday saturday sunday january february march april may june july august september october november december "
                "tonkori mr mrs ms dr st no op opus ok internet mac windows macos ios midi eq daw cd lp tv i you he she it we they the a an in on at for from if when while with as and or but so this that these those its his her their there here "
                "however therefore moreover furthermore although though also then thus hence because since after before some many most other others each both either neither note "
                "cependant toutefois ainsi alors comme quand lorsque bien tandis puisque parce apres avant plusieurs certains certaines chaque "
                "le la les un une il elle ils elles on ce cette ces et ou mais donc si dans sur pour avec par en au aux du des de ";
            return std::strstr (plain, (" " + w + " ").c_str()) != nullptr;
        }
        inline bool joins (const std::string& w)                     // between the parts of one name
        {
            static const char* const words = " de du des la le van von der den di da del della y e of the d l ibn bin al el ";
            return std::strstr (words, (" " + w + " ").c_str()) != nullptr;
        }
    }

    /** Everything that is known: the pages, and the question. */
    class Known
    {
    public:
        void add (const std::string& page)
        {
            const auto t = detail::tokens (page);
            std::set<std::string> words;
            for (size_t i = 0; i < t.size(); ++i)
            {
                if (t[i].number)
                {
                    for (auto& r : detail::readings (t[i].folded)) numbers.insert (r);
                    if (const auto colon = t[i].folded.find (':'); colon != std::string::npos) numbers.insert (t[i].folded.substr (0, colon));
                    words.insert (t[i].folded);
                }
                else
                {
                    words.insert (t[i].folded);
                    size_t n = 0;
                    if (const int v = detail::spelled (t, i, n); v > 0) numbers.insert (std::to_string (v));
                }
            }
            for (auto& d : detail::dates (t, page)) { dates.push_back (d.date); if (d.date.year > 0) numbers.insert (std::to_string (d.date.year)); if (d.date.day > 0) numbers.insert (std::to_string (d.date.day)); }
            pages.push_back (std::move (words));
        }
        bool number (const std::string& written, bool decade) const
        {
            for (auto& r : detail::readings (written))
            {
                if (numbers.count (r) > 0) return true;
                if (decade && r.size() == 4) for (char c = '0'; c <= '9'; ++c) if (numbers.count (r.substr (0, 3) + c) > 0) return true;
            }
            return false;
        }
        bool date (const Date& d) const
        {
            for (auto& k : dates)
                if ((d.month == 0 || d.month == k.month) && (d.day == 0 || d.day == k.day) && (d.year == 0 || d.year == k.year)) return true;
            return false;
        }
        /** One page has every word of it. */
        bool name (const std::vector<std::string>& words) const
        {
            for (auto& p : pages)
            {
                bool all = true;
                for (auto& w : words)
                    all = all && (p.count (w) > 0 || (w.size() > 3 && w.back() == 's' && p.count (w.substr (0, w.size() - 1)) > 0) || p.count (w + "s") > 0);
                if (all) return true;
            }
            return false;
        }
    private:
        std::set<std::string> numbers;
        std::vector<Date> dates;
        std::vector<std::set<std::string>> pages;
    };

    namespace detail
    {
        /** "**Microphone Setup:** use ...": at the beginning of a line, with a colon after it, a heading that the answer gives itself. */
        inline bool isHeading (const std::string& answer, size_t from, size_t to)
        {
            for (size_t k = from; k > 0 && answer[k - 1] != '\n'; --k) if (std::strchr (" \t*-#_0123456789.)", answer[k - 1]) == nullptr && (unsigned char) answer[k - 1] < 0x80) return false;
            while (to < answer.size() && (answer[to] == '*' || answer[to] == '_')) ++to;
            return to < answer.size() && answer[to] == ':';
        }
    }

    /** What the answer says that is not in what it was given, in the order it says it. */
    inline std::vector<Mark> notIn (const Known& known, const std::string& answer)
    {
        using namespace detail;
        std::vector<Mark> out;
        const auto t = tokens (answer);
        std::vector<bool> done (t.size(), false);
        const auto mark = [&] (Mark::Kind k, size_t first, size_t last) { out.push_back ({ k, t[first].from, t[last].to, answer.substr (t[first].from, t[last].to - t[first].from) }); };

        for (auto& d : dates (t, answer))
        {
            for (size_t i = d.first; i <= d.last; ++i) done[i] = true;
            if (! known.date (d.date)) mark (Mark::Kind::date, d.first, d.last);
        }
        for (size_t i = 0; i < t.size(); ++i)
        {
            if (done[i]) continue;
            if (t[i].number)
            {
                if (t[i].glued) continue;                            // V7, C4, E2: a chord, a note
                const char before = t[i].from > 0 ? answer[t[i].from - 1] : ' ', after = t[i].to < answer.size() ? answer[t[i].to] : ' ';
                if (before == '[') continue;                         // a source's number
                bool lineStart = true;
                for (size_t k = t[i].from; k > 0 && answer[k - 1] != '\n'; --k) if (answer[k - 1] != ' ' && answer[k - 1] != '*') lineStart = false;
                if (lineStart && (after == '.' || after == ')')) continue;                      // a list's
                const bool decade = t[i].after == 's' && t[i].folded.size() == 4;
                if (! decade && t[i].after != 0 && std::isupper ((unsigned char) t[i].after)) continue;       // 4K, 5A
                if (! known.number (t[i].folded, decade)) mark (Mark::Kind::number, i, i);
                continue;
            }
            size_t count = 0;
            if (const int v = spelled (t, i, count); count > 0)
            {
                if (v > 12 && v != 100 && v != 1000 && ! known.number (std::to_string (v), false)) mark (Mark::Kind::number, i, i + count - 1);
                i += count - 1;
                continue;
            }
            if (! t[i].capital || t[i].folded.size() < 2) continue;
            // a name: capitals one after another, the little words between them included
            size_t last = i;
            std::vector<std::string> words;
            bool aName = ! t[i].startsSentence;
            if (! isPlainCapital (t[i].folded)) words.push_back (t[i].folded); else if (t[i].startsSentence) aName = false;
            for (size_t k = i + 1; k < t.size() && ! t[k].number; ++k)
            {
                const auto gap = answer.substr (t[k - 1].to, t[k].from - t[k - 1].to);
                if (gap.size() > 3 || gap.find_first_of (",.;:()[]\n!?\"*") != std::string::npos) { if (! (gap == ". " && t[k - 1].folded.size() <= 2 && t[k - 1].capital)) break; }
                if (t[k].capital) { if (! isPlainCapital (t[k].folded) && t[k].folded.size() > 1) words.push_back (t[k].folded); last = k; continue; }
                if (joins (t[k].folded) && k + 1 < t.size() && (t[k + 1].capital || (joins (t[k + 1].folded) && k + 2 < t.size() && t[k + 2].capital))) continue;
                break;
            }
            if (words.size() >= 2) aName = true;
            if (aName && isHeading (answer, t[i].from, t[last].to)) aName = false;
            if (aName && ! words.empty() && ! known.name (words)) mark (Mark::Kind::name, i, last);
            i = last;
        }
        std::stable_sort (out.begin(), out.end(), [] (const Mark& a, const Mark& b) { return a.from < b.from; });
        return out;
    }
}

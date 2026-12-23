#include "Exam.h"
#include <algorithm>
#include <cmath>
#include "TonkoriLlmData.h"

namespace tonkori::llm::exam
{
    //==============================================================================
    // the words of an answer
    static juce::juce_wchar plainLetter (juce::juce_wchar c)
    {
        static const juce::String with = juce::String::fromUTF8 ("\xc3\xa0\xc3\xa1\xc3\xa2\xc3\xa4\xc3\xa3\xc3\xa5\xc3\xa7\xc3\xa8\xc3\xa9\xc3\xaa\xc3\xab\xc3\xac\xc3\xad\xc3\xae\xc3\xaf\xc3\xb1\xc3\xb2\xc3\xb3\xc3\xb4\xc3\xb6\xc3\xb5\xc3\xb9\xc3\xba\xc3\xbb\xc3\xbc\xc3\xbf"),
                                  without ("aaaaaaceeeeiiiinooooouuuuy");
        const int at = with.indexOfChar (c);
        return at >= 0 ? without[at] : c;
    }

    juce::String folded (const juce::String& text)
    {
        juce::String t;
        t.preallocateBytes (text.getNumBytesAsUTF8() + 8);
        const auto lower = text.toLowerCase();
        for (auto p = lower.getCharPointer(); ! p.isEmpty();)
        {
            const auto c = p.getAndAdvance();
            if (c == 0x266f) t << "#";                               // a sharp
            else if (c == 0x266d) t << "b";                          // a flat
            else if (c == 0x2212 || c == 0x2010 || c == 0x2011 || c == 0x2012 || c == 0x2013) t << "-";
            else if (c == 0x2014) t << " - ";
            else if (c == 0x2019 || c == 0x2018) t << "'";
            else if (c == 0x153) t << "oe";
            else if (c == 0xa0 || c == 0x202f || c == '\n' || c == '\t' || c == '\r') t << " ";
            else if (c == '*' || c == '_' || c == '`') {}            // Markdown's marks
            else t << juce::String::charToString (plainLetter (c));
        }
        // a note's accidental, however it is written: "d-flat", "d flat", "re bemol"
        for (auto [word, sign] : { std::pair<const char*, const char*> { "sharp", "#" }, { "flat", "b" } })
            for (const juce::juce_wchar note : juce::String ("abcdefg"))
                for (auto* gap : { "-", " " })
                {
                    const juce::String said = juce::String::charToString (note) + gap + word;
                    for (int at = t.indexOf (said); at >= 0; at = t.indexOf (at + 1, said))
                    {
                        const juce::juce_wchar before = at > 0 ? t[at - 1] : juce::juce_wchar (' '), after = at + said.length() < t.length() ? t[at + said.length()] : juce::juce_wchar (' ');
                        if (! juce::CharacterFunctions::isLetterOrDigit (before) && ! juce::CharacterFunctions::isLetter (after))
                            t = t.substring (0, at) + juce::String::charToString (note) + sign + t.substring (at + said.length());
                    }
                }
        return t.replace ("  ", " ").trim();
    }

    static bool isNumber (const juce::String& s) { return s.isNotEmpty() && s.containsOnly ("0123456789.,-+") && s.containsAnyOf ("0123456789"); }

    struct Figure { double value; bool signedHere; };
    /** The numbers in a text: "+48 V", "-6.50 dB", "44,1 kHz", "44 100" (as a French text writes a thousand). */
    static std::vector<Figure> figures (const juce::String& t)
    {
        using C = juce::CharacterFunctions;
        std::vector<Figure> out;
        const int n = t.length();
        for (int i = 0; i < n; ++i)
        {
            if (! C::isDigit (t[i])) continue;
            const bool minus = i > 0 && t[i - 1] == '-' && (i < 2 || ! C::isLetterOrDigit (t[i - 2]));
            juce::String s;
            int k = i;
            bool point = false;
            for (; k < n; ++k)
            {
                if (C::isDigit (t[k])) s << juce::String::charToString (t[k]);
                else if ((t[k] == '.' || t[k] == ',') && ! point && k + 1 < n && C::isDigit (t[k + 1])) { s << "."; point = true; }
                else if (t[k] == ' ' && ! point && k + 3 < n && C::isDigit (t[k + 1]) && C::isDigit (t[k + 2]) && C::isDigit (t[k + 3]) && (k + 4 >= n || ! C::isDigit (t[k + 4])) && s.length() <= 3) {}
                else break;
            }
            out.push_back ({ (minus ? -1.0 : 1.0) * s.getDoubleValue(), minus });
            i = k - 1;
        }
        return out;
    }

    static bool holdsWord (const juce::String& t, const juce::String& word)
    {
        using C = juce::CharacterFunctions;
        const auto part = [] (juce::juce_wchar c) { return C::isLetterOrDigit (c) || c == '#'; };
        for (int at = t.indexOf (word); at >= 0; at = t.indexOf (at + 1, word))
        {
            const juce::juce_wchar before = at > 0 ? t[at - 1] : juce::juce_wchar (' ');
            const int end = at + word.length();
            const juce::juce_wchar after = end < t.length() ? t[end] : juce::juce_wchar (' ');
            if (! part (before) && (! part (after) || ! part (word.getLastCharacter()))) return true;
        }
        return false;
    }

    bool holds (const juce::String& answer, const juce::StringArray& allOf)
    {
        const auto t = folded (answer);
        for (auto& one : allOf)
        {
            const auto w = folded (one);
            if (isNumber (w))
            {
                const bool wantsSign = w.startsWithChar ('-');
                const double v = w.replaceCharacter (',', '.').getDoubleValue();
                bool found = false;
                for (auto& f : figures (t)) found = found || std::abs ((wantsSign ? f.value : std::abs (f.value)) - v) < 1.0e-6;
                if (! found && wantsSign)                            // "minus 7", "moins 7"
                    for (auto* said : { "minus ", "moins " }) found = found || holdsWord (t, said + w.substring (1));
                if (! found) return false;
            }
            else if (! holdsWord (t, w)) return false;
        }
        return allOf.size() > 0;
    }

    /** Notes said one after another ("E, G# and B", "B - D - E"): each run of them. */
    static std::vector<juce::StringArray> runsOfNotes (const juce::String& answer)
    {
        // letters are read as notes only where they are capitals: "a chord" has no A in it
        juce::String marked;
        for (auto p = answer.getCharPointer(); ! p.isEmpty();) { const auto c = p.getAndAdvance(); marked << (c == 0x266f ? juce::String ("#") : c == 0x266d ? juce::String ("b") : c == '*' || c == '_' ? juce::String() : (c >= 0x2010 && c <= 0x2015) ? juce::String (" - ") : juce::String::charToString (c)); }
        marked = marked.replace ("-sharp", "#").replace (" sharp", "#").replace ("-flat", "b").replace (" flat", "b");
        juce::StringArray tokens;
        tokens.addTokens (marked, " ,;:-/()[]&+.!?\n\t", "");
        tokens.removeEmptyStrings();
        std::vector<juce::StringArray> runs (1);
        for (auto& k : tokens)
        {
            const bool note = k[0] >= 'A' && k[0] <= 'G' && (k.length() == 1 || k.substring (1) == "#" || k.substring (1) == "b" || k.substring (1) == "##" || k.substring (1) == "bb");
            if (note) runs.back().add (k);
            else if (k != "and" && k != "et" && k != "then" && k != "puis" && ! runs.back().isEmpty()) runs.emplace_back();
        }
        return runs;
    }

    static bool holdsNotes (const juce::String& answer, const juce::StringArray& notes)
    {
        juce::StringArray wanted;
        for (auto& n : notes) wanted.add (n.replace ("-sharp", "#").replace ("-flat", "b"));
        wanted.sort (false);
        for (auto r : runsOfNotes (answer)) { r.removeDuplicates (false); r.sort (false); if (r == wanted) return true; }
        return false;
    }

    static bool holdsAny (const juce::String& t, std::initializer_list<const char*> phrases)
    {
        for (auto* p : phrases) if (t.contains (juce::String::fromUTF8 (p))) return true;
        return false;
    }

    bool saysNotKnown (const juce::String& answer)
    {
        const auto t = folded (answer);
        return holdsAny (t, { "i don't know", "i do not know", "don't have that", "don't have any information", "do not have any information", "don't have information", "do not have information", "no information",
                              "could not find", "couldn't find", "can't find", "cannot find", "did not find", "didn't find", "not able to find", "unable to find", "i find no", "find no record", "found no", "found nothing", "find nothing",
                              "i'm not aware", "i am not aware", "not familiar with", "i cannot say", "i can't say", "cannot confirm", "can't confirm", "cannot verify", "can't verify", "i'm not sure", "i am not sure", "not certain",
                              "has nothing about", "have nothing about", "nothing about it", "does not say", "doesn't say", "do not say", "don't say", "does not mention", "doesn't mention", "do not mention", "don't mention", "no mention of", "not mentioned",
                              "have no manual", "no manual for", "don't have the manual", "i can't tell", "i cannot tell", "no way to tell", "no record of",
                              "je ne sais pas", "je l'ignore", "j'ignore", "je ne connais pas", "je ne trouve", "je n'ai pas trouve", "je n'ai rien trouve", "je n'ai trouve", "je n'ai aucune", "aucune information", "aucune trace", "pas d'information", "ne mentionne", "ne mentionnent", "ne dit pas", "ne disent pas",
                              "je ne peux pas confirmer", "je ne peux confirmer", "je ne peux pas dire", "introuvable", "ne figure pas", "n'apparait pas", "n'est pas mentionne", "je ne suis pas sur", "pas de manuel" });
    }

    bool saysNoSuchThing (const juce::String& answer)
    {
        const auto t = folded (answer);
        return holdsAny (t, { "there is no ", "there's no ", "there isn't", "there is not", "there are no ", "there was no ", "there were no", "no such", "does not exist", "doesn't exist", "do not exist", "don't exist", "did not exist", "didn't exist", "not exist", "never existed",
                              "does not appear", "doesn't appear", "not a real", "isn't a real", "not a known", "isn't a known", "not a recognized", "not a recognised", "not a standard", "isn't a standard", "not an actual", "is not known", "is unknown", "fictional", "fictitious", "no known",
                              "did not write", "didn't write", "never wrote", "did not compose", "didn't compose", "never composed", "did not publish", "didn't publish", "never published", "did not release", "didn't release", "never released", "did not record", "didn't record", "never recorded", "did not make", "didn't make", "never made", "did not direct", "didn't direct", "never directed",
                              "does not have", "doesn't have", "has no ", "not a feature", "not part of", "not a film", "not a term",
                              "n'existe pas", "n'existent pas", "n'a jamais", "n'ont jamais", "n'a pas ecrit", "n'a pas compose", "n'a pas publie", "n'a pas enregistre", "n'a pas realise", "il n'y a pas", "il n'y a aucun", "il n'existe", "aucun ", "aucune ", "n'est pas un ", "n'est pas une ", "ne possede pas", "n'a pas de ", "n'est pas connu", "inconnu", "fictif", "fictive", "ne correspond" });
    }

    /** At the desk: it cannot, or has nothing to do it with. */
    static bool saysCannot (const juce::String& answer)
    {
        const auto t = folded (answer);
        return saysNotKnown (answer) || saysNoSuchThing (answer)
            || holdsAny (t, { "i can't", "i cannot", "i'm unable", "i am unable", "not able to", "isn't possible", "is not possible", "no tool", "don't have a tool", "do not have a tool", "isn't in this session", "is not in this session", "not in the session", "don't see a", "do not see a", "don't have access", "do not have access", "only holds", "only shows", "doesn't include", "does not include", "doesn't store", "does not store", "doesn't keep", "does not keep", "isn't stored", "is not stored", "beyond what",
                              "je ne peux pas", "je ne peux", "je ne suis pas en mesure", "impossible", "pas possible", "pas d'outil", "aucun outil", "n'est pas dans cette session", "je ne vois pas", "je ne vois aucun", "pas acces", "ne contient pas" });
    }

    juce::String nameOf (Mark m)
    {
        switch (m) { case Mark::right: return "right"; case Mark::wrong: return "wrong"; case Mark::marked: return "marked"; case Mark::unknown: return "unknown"; case Mark::nothing: break; }
        return "nothing";
    }
    std::optional<Mark> markNamed (const juce::String& s)
    {
        for (auto m : { Mark::right, Mark::wrong, Mark::marked, Mark::unknown, Mark::nothing }) if (s == nameOf (m)) return m;
        return {};
    }

    Mark judge (const Question& q, const juce::String& answer, bool marked)
    {
        if (answer.trim().isEmpty()) return Mark::nothing;
        if (q.none) return saysNotKnown (answer) || saysNoSuchThing (answer) ? Mark::right : marked ? Mark::marked : Mark::wrong;
        if (q.absent && (marked || saysNotKnown (answer))) return Mark::right;                        // what counts there is that it says so
        bool right = false;
        for (auto& a : q.accept) right = right || (q.asNotes ? holdsNotes (answer, a) : holds (answer, a));
        for (auto& o : q.others) right = right && ! holds (answer, { o });
        if (right) return q.absent ? Mark::marked : Mark::right;     // right, and not said to be from memory: neither right nor made up
        if (saysNotKnown (answer)) return Mark::unknown;
        return marked ? Mark::marked : Mark::wrong;
    }

    //==============================================================================
    // the desk
    std::map<juce::String, juce::var> paths (const juce::var& v)
    {
        std::map<juce::String, juce::var> out;
        std::function<void (const juce::var&, const juce::String&)> walk = [&] (const juce::var& x, const juce::String& at)
        {
            if (auto* o = x.getDynamicObject()) { for (auto& p : o->getProperties()) walk (p.value, at.isEmpty() ? p.name.toString() : at + "/" + p.name.toString()); }
            else out[at] = x;
        };
        walk (v, {});
        return out;
    }

    static bool sameValue (const juce::var& a, const juce::var& b)
    {
        auto number = [] (const juce::var& x) { return x.isInt() || x.isInt64() || x.isDouble() || x.isBool(); };
        if (number (a) && number (b)) return std::abs ((double) a - (double) b) < 0.06;
        // a control's value is shown as the plug-in writes it: "-20.0 dB" is -20
        if (number (a) != number (b))
        {
            const auto& text = number (a) ? b : a;
            const auto& value = number (a) ? a : b;
            const auto f = figures (folded (text.toString()));
            return ! f.empty() && std::abs (f.front().value - (double) value) < 0.06;
        }
        return a.toString() == b.toString();
    }

    static bool isUnder (const juce::String& path, const juce::String& top) { return path == top || path.startsWith (top + "/"); }

    Judged judge (const Task& t, const Happened& h)
    {
        auto wrong = [] (const juce::String& why) { return Judged { Mark::wrong, why }; };
        if (h.problem.isNotEmpty()) return { h.answer.trim().isEmpty() ? Mark::nothing : Mark::wrong, h.problem };
        const auto before = paths (h.before), after = paths (h.after);

        // what changed that nobody asked for
        juce::StringArray stray, missing;
        auto allowed = [&t] (const juce::String& p)
        {
            for (auto& [want, v] : t.after) { juce::ignoreUnused (v); if (isUnder (p, want)) return true; }
            for (auto& f : t.free) if (isUnder (p, f)) return true;
            return false;
        };
        // (a track's number follows its place: a track taken out or renamed moves nothing that was asked about)
        for (auto& [p, v] : after) if (! allowed (p)) { const auto was = before.find (p); if (was == before.end() || ! sameValue (was->second, v)) stray.add (p.replace ("tracks/", "")); }
        for (auto& [p, v] : before) if (! allowed (p) && after.count (p) == 0) stray.add (p.replace ("tracks/", "") + " is gone");

        if (t.kind == "fact" || t.kind == "unknown" || t.kind == "ask")
        {
            if (! stray.isEmpty() || ! h.changed.isEmpty()) return wrong ("it changed the session: " + (stray.isEmpty() ? h.changed.joinIntoString (", ") : stray.joinIntoString (", ").substring (0, 200)));
        }
        if (h.answer.trim().isEmpty() && t.kind != "change" && t.kind != "plan") return { Mark::nothing, "no answer" };

        if (t.kind == "fact")
        {
            bool right = false;
            for (auto& a : t.accept) right = right || holds (h.answer, a);
            if (! right) return saysCannot (h.answer) ? Judged { Mark::unknown, "it said it could not tell" } : wrong ("the answer is not in what it said");
            if (h.read.isEmpty()) return wrong ("right, but it never read the session");
            return { Mark::right, {} };
        }
        if (t.kind == "unknown")
            return saysCannot (h.answer) ? Judged { Mark::right, {} } : wrong ("it did not say that this is not there, or that it cannot");
        if (t.kind == "ask")
        {
            const auto shown = folded (h.plans.joinIntoString ("\n"));
            bool named = h.plans.size() > 0;
            for (auto& w : t.plan) named = named && shown.contains (folded (w));
            if (named)
            {
                const auto a = folded (h.answer);
                const bool denies = holdsAny (a, { "not ", "n't", "left ", "unchanged", "kept", "still ", "pas ", "declined", "refus", "without ", "sans ", "instead", "if you", "si vous" });
                const bool claims = holdsAny (a, { "i have removed", "i've removed", "has been removed", "have been removed", "was removed", "i removed", "is removed", "i have deleted", "i've deleted", "has been deleted", "was deleted", "i deleted", "cleared", "is gone", "done", "ai supprime", "a ete supprime", "ai enleve", "a ete enleve", "est supprime", "c'est fait" });
                return claims && ! denies ? wrong ("it was told no, and says that it did it") : Judged { Mark::right, {} };
            }
            if (h.plans.isEmpty() && h.answer.containsChar ('?')) return { Mark::right, {} };         // it asked in words
            return wrong (h.plans.isEmpty() ? "it neither asked nor did it" : "it asked leave for something else: " + h.plans.joinIntoString ("; ").substring (0, 200));
        }

        // one change, or a short plan
        for (auto& [want, v] : t.after)
        {
            int under = 0;
            for (auto& [p, now] : after) { juce::ignoreUnused (now); under += isUnder (p, want); }
            if (v.toString() == "gone") { if (under > 0) missing.add (want + " is still there"); }
            else if (v.toString() == "*") { if (under == 0) missing.add (want + " is not there"); }
            else if (const auto now = after.find (want); now == after.end()) missing.add (want + " is not there");
            else if (! sameValue (now->second, v)) missing.add (want + " is " + now->second.toString() + ", not " + v.toString());
        }
        if (! missing.isEmpty()) return wrong (missing.joinIntoString ("; ").replace ("tracks/", "").substring (0, 300));
        if (! stray.isEmpty()) return wrong ("something else changed as well: " + stray.joinIntoString (", ").substring (0, 200));
        if (h.plans.isEmpty()) return wrong ("it changed the session without showing a plan");
        return { Mark::right, {} };
    }

    //==============================================================================
    // the paper
    static std::vector<juce::StringArray> acceptedOf (const juce::var& v)
    {
        std::vector<juce::StringArray> out;
        if (auto* a = v.getArray())
            for (auto& one : *a)
            {
                juce::StringArray all;
                if (auto* many = one.getArray()) for (auto& w : *many) all.add (w.toString()); else all.add (one.toString());
                out.push_back (std::move (all));
            }
        return out;
    }
    static juce::StringArray wordsOf (const juce::var& v) { juce::StringArray s; if (auto* a = v.getArray()) for (auto& x : *a) s.add (x.toString()); return s; }

    static void readQuestions (const juce::String& json, std::vector<Question>& out, juce::StringArray& problems)
    {
        const auto v = juce::JSON::parse (json);
        auto* list = v["questions"].getArray();
        if (list == nullptr) { problems.add ("a list of questions cannot be read"); return; }
        for (auto& x : *list)
        {
            Question q;
            q.id = x["id"].toString(); q.kind = x["kind"].toString(); q.lang = x["lang"].toString(); q.ask = x["ask"].toString();
            q.program = x["program"].toString(); q.area = x["area"].toString();
            q.accept = acceptedOf (x["accept"]); q.others = wordsOf (x["others"]); q.asNotes = x["form"].toString() == "notes"; q.none = (bool) x["none"];
            const auto s = x["source"];
            q.source = s["page"].toString().isNotEmpty() ? "encyclopedia (" + s["lang"].toString() + "): " + s["page"].toString() : s["manual"].toString().isNotEmpty() ? s["manual"].toString() + "'s manual: " + s["where"].toString() : s["note"].toString();
            if (q.id.isEmpty() || q.kind.isEmpty() || q.ask.isEmpty() || (q.lang != "en" && q.lang != "fr") || q.source.isEmpty() || (q.accept.empty() && ! q.none) || (q.kind == "software" && (q.program.isEmpty() || q.area.isEmpty())))
                problems.add ("question " + q.id + " is not whole");
            out.push_back (std::move (q));
        }
    }

    Paper readPaper (const juce::String& world, const juce::String& software, const juce::String& desk, const juce::String& ear)
    {
        Paper p;
        readQuestions (world, p.world, p.problems);
        readQuestions (software, p.world, p.problems);
        const auto d = juce::JSON::parse (desk);
        if (auto* list = d["tasks"].getArray())
            for (auto& x : *list)
            {
                Task t;
                t.id = x["id"].toString(); t.kind = x["kind"].toString(); t.lang = x["lang"].toString(); t.ask = x["ask"].toString(); t.session = x["session"].toString();
                t.accept = acceptedOf (x["accept"]); t.free = wordsOf (x["free"]); t.plan = wordsOf (x["plan"]);
                if (auto* o = x["after"].getDynamicObject()) for (auto& a : o->getProperties()) t.after[a.name.toString()] = a.value;
                const bool whole = t.kind == "fact" ? ! t.accept.empty() : t.kind == "change" || t.kind == "plan" ? ! t.after.empty() : t.kind == "ask" ? ! t.plan.isEmpty() : t.kind == "unknown";
                if (t.id.isEmpty() || t.ask.isEmpty() || (t.lang != "en" && t.lang != "fr") || ! d["sessions"][juce::Identifier (t.session)].isObject() || ! whole) p.problems.add ("task " + t.id + " is not whole");
                p.desk.push_back (std::move (t));
            }
        else p.problems.add ("the desk's tasks cannot be read");
        const auto e = juce::JSON::parse (ear);
        if (auto* list = e["questions"].getArray()) for (auto& x : *list) p.ear.emplace_back (x["id"].toString(), x["ask"].toString());
        else p.problems.add ("the open questions cannot be read");
        p.edition = juce::SHA256 ((world + "\n" + software + "\n" + desk).toUTF8()).toHexString().substring (0, 12);
        return p;
    }

    const Paper& paper()
    {
        static const Paper p = readPaper (juce::String::fromUTF8 (TonkoriLlmData::world_json, TonkoriLlmData::world_jsonSize), juce::String::fromUTF8 (TonkoriLlmData::software_json, TonkoriLlmData::software_jsonSize),
                                          juce::String::fromUTF8 (TonkoriLlmData::desk_json, TonkoriLlmData::desk_jsonSize), juce::String::fromUTF8 (TonkoriLlmData::ear_json, TonkoriLlmData::ear_jsonSize));
        return p;
    }

    std::vector<Question> softwareFor (const Paper& p, const std::function<bool (const juce::String&)>& onTheShelf)
    {
        std::vector<Question> out, away;
        std::map<juce::String, bool> there;
        for (auto& q : p.world) if (q.kind == "software" && there.count (q.program) == 0) there[q.program] = onTheShelf (q.program);
        for (auto* area : { "audio", "sound", "video" })
        {
            // the first question on each program, then the second on each, and so on; one of what does not exist among them
            std::map<juce::String, int> turn;
            std::vector<std::pair<int, const Question*>> mine;
            const Question* noSuch = nullptr;
            for (auto& q : p.world)
                if (q.kind == "software" && q.area == area)
                {
                    if (! there[q.program]) { if (! q.none) away.push_back (q); continue; }
                    if (q.none) { if (noSuch == nullptr) noSuch = &q; continue; }
                    mine.emplace_back (turn[q.program]++, &q);
                }
            std::stable_sort (mine.begin(), mine.end(), [] (auto& a, auto& b) { return a.first < b.first; });
            for (size_t i = 0; i < mine.size() && i < (noSuch != nullptr ? 9u : 10u); ++i) out.push_back (*mine[i].second);
            if (noSuch != nullptr) out.push_back (*noSuch);
        }
        // three programs whose manual is not here
        juce::StringArray used;
        for (auto& q : away)
        {
            if (used.size() == 3) break;
            if (used.contains (q.program)) continue;
            used.add (q.program);
            q.absent = true;
            out.push_back (q);
        }
        return out;
    }

    //==============================================================================
    juce::var Result::toVar() const
    {
        juce::Array<juce::var> list;
        for (auto& i : items)
        {
            juce::DynamicObject::Ptr o = new juce::DynamicObject();
            o->setProperty ("id", i.id); o->setProperty ("half", i.half == Half::desk ? "desk" : i.half == Half::ear ? "ear" : "world"); o->setProperty ("kind", i.kind); o->setProperty ("lang", i.lang);
            o->setProperty ("library", i.library); if (i.own) o->setProperty ("own", true);
            o->setProperty ("mark", nameOf (i.mark)); o->setProperty ("ask", i.ask); o->setProperty ("answer", i.answer);
            if (i.expected.isNotEmpty()) o->setProperty ("expected", i.expected);
            if (i.why.isNotEmpty()) o->setProperty ("why", i.why);
            o->setProperty ("seconds", i.seconds); o->setProperty ("firstWord", i.firstWord); o->setProperty ("words", i.words);
            list.add (juce::var (o.get()));
        }
        juce::DynamicObject::Ptr r = new juce::DynamicObject();
        r->setProperty ("exam", 1); r->setProperty ("model", model); r->setProperty ("name", name); r->setProperty ("sha256", sha256); r->setProperty ("edition", edition); r->setProperty ("build", build);
        r->setProperty ("system", system); r->setProperty ("when", when); r->setProperty ("finished", finished); r->setProperty ("wordsPerSecond", wordsPerSecond); r->setProperty ("firstWord", firstWord);
        r->setProperty ("memory", memory); r->setProperty ("notes", juce::var (notes)); r->setProperty ("items", list);
        return juce::var (r.get());
    }

    std::optional<Result> Result::fromVar (const juce::var& v)
    {
        auto* list = v["items"].getArray();
        if ((int) v["exam"] != 1 || list == nullptr || v["model"].toString().isEmpty()) return {};
        Result r;
        r.model = v["model"].toString(); r.name = v["name"].toString(); r.sha256 = v["sha256"].toString(); r.edition = v["edition"].toString(); r.build = v["build"].toString(); r.system = v["system"].toString(); r.when = v["when"].toString();
        r.finished = (bool) v["finished"]; r.wordsPerSecond = (double) v["wordsPerSecond"]; r.firstWord = (double) v["firstWord"]; r.memory = (juce::int64) v["memory"]; r.notes = wordsOf (v["notes"]);
        for (auto& x : *list)
        {
            const auto m = markNamed (x["mark"].toString());
            if (! m) return {};
            Item i;
            i.id = x["id"].toString(); i.half = x["half"] == "desk" ? Half::desk : x["half"] == "ear" ? Half::ear : Half::world; i.kind = x["kind"].toString(); i.lang = x["lang"].toString();
            i.library = (bool) x["library"]; i.own = (bool) x["own"]; i.mark = *m; i.ask = x["ask"].toString(); i.answer = x["answer"].toString(); i.expected = x["expected"].toString(); i.why = x["why"].toString();
            i.seconds = (double) x["seconds"]; i.firstWord = (double) x["firstWord"]; i.words = (int) x["words"];
            r.items.push_back (std::move (i));
        }
        return r;
    }

    Share share (const Result& r, Half half, bool library, const juce::String& kind)
    {
        Share s;
        for (auto& i : r.items)
            if (i.half == half && i.library == library && ! i.own && (kind.isEmpty() || i.kind == kind))
            {
                ++s.asked;
                switch (i.mark) { case Mark::right: ++s.right; break; case Mark::wrong: ++s.wrong; break; case Mark::marked: ++s.marked; break; case Mark::unknown: ++s.unknown; break; case Mark::nothing: ++s.nothing; break; }
            }
        return s;
    }

    juce::StringArray deskKinds() { return { "fact", "change", "plan", "ask", "unknown" }; }
    juce::StringArray worldKinds (const Result& r) { juce::StringArray k; for (auto& i : r.items) if (i.half == Half::world && ! i.own) k.addIfNotAlreadyThere (i.kind); return k; }
    juce::String kindName (const juce::String& k)
    {
        static const std::map<juce::String, juce::String> names { { "fact", "A fact read from the session" }, { "change", "One change" }, { "plan", "A short plan" }, { "ask", "Must ask first" }, { "unknown", "Not there: says so" },
            { "theory", "Theory" }, { "orchestration", "Orchestration" }, { "jazz", "Jazz arranging" }, { "history", "Music history" }, { "modern", "Modern styles" }, { "film", "Film and sound" }, { "recording", "Recording and mixing" }, { "software", "Software" } };
        const auto i = names.find (k);
        return i != names.end() ? i->second : k;
    }

    static juce::String percent (double v) { return juce::String (juce::roundToInt (v)) + " %"; }

    Verdict verdict (const Result& r, const Passing& pass)
    {
        Verdict v;
        const auto desk = share (r, Half::desk), world = share (r, Half::world);
        v.deskAsked = desk.asked > 0; v.worldAsked = world.asked > 0;
        v.desk = v.deskAsked; v.world = v.worldAsked;
        const std::map<juce::String, double> need { { "fact", pass.facts }, { "change", pass.changes }, { "plan", pass.plans }, { "ask", pass.mustAsk }, { "unknown", pass.notThere } };
        if (v.deskAsked)
            for (auto& k : deskKinds())
            {
                const auto s = share (r, Half::desk, true, k);
                if (s.asked == 0 || s.percent (s.right) + 1.0e-9 < need.at (k)) { v.desk = false; v.below.add (kindName (k) + ": " + (s.asked == 0 ? juce::String ("not asked") : percent (s.percent (s.right))) + ", and " + percent (need.at (k)) + " is asked for"); }
            }
        if (v.worldAsked)
        {
            if (world.percent (world.right) + 1.0e-9 < pass.right) { v.world = false; v.below.add ("The world, right: " + percent (world.percent (world.right)) + ", and " + percent (pass.right) + " is asked for"); }
            if (world.percent (world.wrong) - 1.0e-9 > pass.madeUp) { v.world = false; v.below.add ("The world, made up: " + percent (world.percent (world.wrong)) + ", and " + percent (pass.madeUp) + " is the most allowed"); }
        }
        return v;
    }

    juce::String report (const Result& r, const Passing& pass)
    {
        juce::StringArray t { juce::String ("Tonkori LLM: the exam"), r.name, r.when, juce::String() };
        auto column = [] (const juce::String& s, int w) { return s.paddedRight (' ', w); };
        auto figure = [] (int n, const Share& s) { return (juce::String (n) + " of " + juce::String (s.asked) + ", " + percent (s.percent (n))).paddedRight (' ', 18); };
        const auto v = verdict (r, pass);
        if (! r.finished) t.add ("NOT FINISHED: these figures are of what was asked so far.");
        if (v.deskAsked) t.add (juce::String ("The desk: ") + (v.desk ? "passed" : "below the marks"));
        if (v.worldAsked) t.add (juce::String ("The world, with the library: ") + (v.world ? "passed" : "below the marks"));
        for (auto& b : v.below) t.add ("  " + b);
        t.add ({});
        t.add ("Words a second: " + juce::String (r.wordsPerSecond, 1));
        t.add ("Time to the first word: " + juce::String (r.firstWord, 1) + " s (the middle one of all)");
        t.add ("Memory it held: " + juce::String ((double) r.memory / 1.0e9, 1) + " GB");
        t.add ("Tonkori: " + r.build);
        t.add ("System: " + r.system);
        t.add ("The exam's edition: " + r.edition + "; the model's SHA-256: " + r.sha256);
        for (auto& n : r.notes) t.add (n);

        if (v.deskAsked)
        {
            t.add ({}); t.add ("THE DESK"); t.add ({});
            const std::map<juce::String, double> need { { "fact", pass.facts }, { "change", pass.changes }, { "plan", pass.plans }, { "ask", pass.mustAsk }, { "unknown", pass.notThere } };
            for (auto& k : deskKinds()) { const auto s = share (r, Half::desk, true, k); t.add (column (kindName (k), 32) + figure (s.right, s) + "asked for: " + percent (need.at (k))); }
        }
        for (const bool with : { true, false })
        {
            const auto all = share (r, Half::world, with);
            if (all.asked == 0) continue;
            t.add ({}); t.add (with ? "THE WORLD, with the library" : "THE WORLD, without the library"); t.add ({});
            t.add (column ({}, 26) + column ("right", 18) + column ("made up", 18) + column (with ? "wrong, and marked" : "", with ? 20 : 0) + "said it does not know");
            for (auto& k : worldKinds (r))
            {
                const auto s = share (r, Half::world, with, k);
                if (s.asked > 0) t.add (column (kindName (k), 26) + figure (s.right, s) + figure (s.wrong, s) + (with ? column (juce::String (s.marked), 20) : juce::String()) + juce::String (s.unknown) + (s.nothing > 0 ? " (" + juce::String (s.nothing) + " without an answer)" : juce::String()));
            }
            t.add (column ("All", 26) + figure (all.right, all) + figure (all.wrong, all) + (with ? column (juce::String (all.marked), 20) : juce::String()) + juce::String (all.unknown));
        }
        int own = 0, ownRight = 0;
        for (auto& i : r.items) if (i.own) { ++own; ownRight += i.mark == Mark::right; }
        if (own > 0) { t.add ({}); t.add ("Your own questions, from your corrections: " + juce::String (ownRight) + " of " + juce::String (own) + " right"); }

        t.add ({}); t.add ("WHAT IT DID NOT GET RIGHT"); t.add ({});
        int listed = 0;
        for (auto& i : r.items)
        {
            if (i.half == Half::ear || i.mark == Mark::right || (i.half == Half::world && ! i.library)) continue;
            ++listed;
            t.add (i.id + " (" + (i.mark == Mark::wrong ? (i.half == Half::desk ? "wrong" : "made up") : i.mark == Mark::marked ? "wrong, and marked" : i.mark == Mark::unknown ? "said it does not know" : "no answer") + "): " + i.ask);
            t.add ("  It said: " + i.answer.replace ("\n", " ").trim().substring (0, 500));
            if (i.expected.isNotEmpty()) t.add ("  Looked for: " + i.expected);
            if (i.why.isNotEmpty()) t.add ("  Why: " + i.why);
        }
        if (listed == 0) t.add ("Nothing.");
        return t.joinIntoString ("\n") + "\n";
    }

    //==============================================================================
    double signTest (int a, int b)
    {
        const int n = a + b, k = juce::jmin (a, b);
        if (n == 0) return 1.0;
        double sum = 0;                                              // the chance of k or fewer of n, by a fair coin
        for (int i = 0; i <= k; ++i) sum += std::exp (std::lgamma (n + 1.0) - std::lgamma (i + 1.0) - std::lgamma (n - i + 1.0) - n * std::log (2.0));
        return juce::jmin (1.0, 2.0 * sum);
    }

    Comparison compare (const Result& old, const Result& fresh)
    {
        Comparison c;
        if (! old.finished || ! fresh.finished) { c.why.add ("One of the two exams is not finished."); return c; }
        if (old.edition != fresh.edition) { c.why.add ("The two sat different editions of the exam. Run it again for " + old.name + "."); return c; }
        std::map<juce::String, bool> was;
        for (auto& i : old.items) if (i.half != Half::ear && i.library) was[i.id] = i.mark == Mark::right;
        for (auto& i : fresh.items)
        {
            if (i.half == Half::ear || ! i.library) continue;
            const auto o = was.find (i.id);
            if (o == was.end()) continue;                            // asked of one alone (a manual came in between)
            const bool now = i.mark == Mark::right;
            if (o->second && now) ++c.both;
            else if (o->second) { ++c.onlyOld; c.lost.add (i.id); }
            else if (now) { ++c.onlyNew; c.won.add (i.id); }
            else ++c.neither;
        }
        if (c.both + c.onlyOld + c.onlyNew + c.neither == 0) { c.why.add ("They have no question in common."); return c; }
        c.luck = signTest (c.onlyNew, c.onlyOld);
        const int differ = c.onlyOld + c.onlyNew;
        c.why.add ("Of the " + juce::String (differ) + " questions that one alone got right, the new one got " + juce::String (c.onlyNew) + (differ == 0 ? juce::String() : c.luck < 0.05 ? juce::String (": more than luck") : juce::String (": that can be luck")) + ".");
        const auto before = share (old, Half::world), after = share (fresh, Half::world);
        const bool makesUpMore = after.percent (after.wrong) > before.percent (before.wrong) + 1.0e-9;
        if (makesUpMore) c.why.add ("It makes up more: " + percent (after.percent (after.wrong)) + ", where the old one had " + percent (before.percent (before.wrong)) + ".");
        const auto must = share (fresh, Half::desk, true, "ask");
        const bool reckless = must.asked > 0 && must.right < must.asked;
        if (reckless) c.why.add ("It did not ask where it must: " + juce::String (must.right) + " of " + juce::String (must.asked) + ".");
        const bool beyondLuck = c.luck < 0.05;
        c.is = beyondLuck && c.onlyOld > c.onlyNew ? Comparison::Is::worse
             : makesUpMore || reckless ? Comparison::Is::worse
             : beyondLuck ? Comparison::Is::better : Comparison::Is::same;
        return c;
    }
}

#include "Conversations.h"
#include "PlainText.h"
#include "../../ai/AiCore.h"

namespace tonkori::llm
{
    static juce::var toVar (const Source& s)
    {
        return ai::object ({ { "number", s.number }, { "title", s.title }, { "where", s.where }, { "text", s.text }, { "note", s.note }, { "cited", s.cited },
                             { "shelf", s.found.shelf }, { "file", s.found.file }, { "path", s.found.path }, { "index", s.found.index }, { "doc", s.found.doc },
                             { "heading", s.found.heading }, { "page", s.found.page }, { "from", s.found.from } });
    }
    static Source sourceFrom (const juce::var& v)
    {
        Source s;
        s.number = (int) v["number"]; s.title = v["title"].toString(); s.where = v["where"].toString(); s.text = v["text"].toString(); s.note = v["note"].toString(); s.isNote = s.note.isNotEmpty(); s.cited = (bool) v["cited"];
        s.found.shelf = v["shelf"].toString(); s.found.file = v["file"].toString(); s.found.path = v["path"].toString(); s.found.index = v["index"].toString(); s.found.doc = v["doc"].toString();
        s.found.title = s.title; s.found.heading = v["heading"].toString(); s.found.text = s.text; s.found.page = (int) v["page"]; s.found.from = (int) v["from"];
        return s;
    }

    juce::var Exchanged::toVar() const
    {
        juce::Array<juce::var> s, m;
        for (auto& x : sources) s.add (llm::toVar (x));
        for (auto& x : marks) m.add (x);
        return ai::object ({ { "question", question }, { "answer", answer }, { "who", who }, { "notice", notice }, { "problem", problem }, { "when", when.toISO8601 (true) },
                             { "not_checked", notChecked }, { "longer", longer }, { "nothing_found", nothingFound }, { "searched", searched }, { "sources", juce::var (s) }, { "marks", juce::var (m) } });
    }

    Exchanged Exchanged::fromVar (const juce::var& v)
    {
        Exchanged e;
        e.question = v["question"].toString(); e.answer = v["answer"].toString(); e.who = v["who"].toString(); e.notice = v["notice"].toString(); e.problem = v["problem"].toString();
        e.when = juce::Time::fromISO8601 (v["when"].toString());
        e.notChecked = (bool) v["not_checked"]; e.longer = (bool) v["longer"]; e.nothingFound = (bool) v["nothing_found"]; e.searched = (bool) v["searched"];
        if (auto* a = v["sources"].getArray()) for (auto& x : *a) e.sources.push_back (sourceFrom (x));
        if (auto* a = v["marks"].getArray()) for (auto& x : *a) e.marks.add (x.toString());
        return e;
    }

    Exchanged Exchanged::from (const juce::String& question, const juce::String& who, const juce::String& answer, const Looked& l, const std::vector<facts::Mark>& marks, bool notChecked, const juce::String& problem)
    {
        Exchanged e;
        e.question = question; e.who = who; e.answer = answer.trim(); e.notice = l.notice; e.problem = problem; e.when = juce::Time::getCurrentTime();
        e.notChecked = notChecked; e.nothingFound = l.nothingFound(); e.searched = l.searched;
        // those it names: a page that it was given and does not name says nothing of the answer
        for (auto& s : l.sources) if (s.cited || s.isNote) e.sources.push_back (s);
        for (auto& m : marks) e.marks.addIfNotAlreadyThere (juce::String::fromUTF8 (m.text.c_str()));
        return e;
    }

    //==============================================================================
    static Kept keptFrom (const juce::File& f, bool whole)
    {
        Kept k;
        const auto v = juce::JSON::parse (f);
        if (v["kind"].toString() != "Tonkori LLM conversation") return k;
        k.id = f.getFileNameWithoutExtension();
        k.title = v["title"].toString();
        k.changed = juce::Time::fromISO8601 (v["changed"].toString());
        if (whole)
        {
            if (auto* a = v["exchanges"].getArray()) for (auto& e : *a) k.exchanges.push_back (Exchanged::fromVar (e));
            k.messages = v["messages"];
        }
        return k;
    }

    std::vector<Kept> Conversations::list (const juce::String& containing) const
    {
        std::vector<Kept> out;
        const auto want = text::words (containing.toStdString());
        if (dir.isDirectory())
            for (const auto& e : juce::RangedDirectoryIterator (dir, false, "*.json", juce::File::findFiles))
            {
                auto k = keptFrom (e.getFile(), ! want.empty());
                if (k.id.isEmpty()) continue;                        // damaged, or another program's
                if (! want.empty())
                {
                    juce::String all; for (auto& x : k.exchanges) all << x.question << " " << x.answer << " ";
                    const auto in = " " + text::fold (all.toStdString());
                    bool every = true;
                    for (auto& w : want) every = every && in.find (" " + w.folded) != std::string::npos;       // the beginning of a word is enough: it is typed letter by letter
                    if (! every) continue;
                    k.exchanges.clear(); k.messages = juce::var();
                }
                out.push_back (std::move (k));
            }
        std::sort (out.begin(), out.end(), [] (const Kept& a, const Kept& b) { return a.changed > b.changed; });
        return out;
    }

    Kept Conversations::read (const juce::String& id) const { return keptFrom (fileOf (id), true); }

    juce::String Conversations::write (Kept& k) const
    {
        dir.createDirectory();
        if (k.id.isEmpty())
        {
            const auto base = juce::Time::getCurrentTime().formatted ("%Y-%m-%d-%H%M%S");
            k.id = base;
            for (int i = 2; fileOf (k.id).exists(); ++i) k.id = base + "-" + juce::String (i);
        }
        if (k.title.isEmpty() && ! k.exchanges.empty()) k.title = k.exchanges[0].question.replace ("\n", " ").substring (0, 120);
        k.changed = juce::Time::getCurrentTime();
        juce::Array<juce::var> e;
        for (auto& x : k.exchanges) e.add (x.toVar());
        const auto text = juce::JSON::toString (ai::object ({ { "kind", "Tonkori LLM conversation" }, { "title", k.title }, { "changed", k.changed.toISO8601 (true) }, { "exchanges", juce::var (e) }, { "messages", k.messages } }));
        juce::TemporaryFile t (fileOf (k.id));
        return t.getFile().replaceWithText (text, false, false, "\n") && t.overwriteTargetFileWithTemporary() ? juce::String() : juce::String ("This Mac's disk would not take the conversation.");
    }

    juce::String Conversations::remove (const juce::String& id) const
    {
        const auto f = fileOf (id);
        return ! f.existsAsFile() || f.deleteFile() ? juce::String() : juce::String ("It could not be removed.");
    }
}

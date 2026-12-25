#include "Notebook.h"
#include "PlainText.h"

namespace tonkori::llm
{
    static const juce::String heading { "Tonkori LLM, a note" };

    juce::String Note::asText() const
    {
        return heading + "\nMade: " + made.toISO8601 (true) + "\nChanged: " + changed.toISO8601 (true) + "\nKind: " + (correction ? "correction" : "remember")
             + "\nQuestion: " + question.replaceCharacters ("\r\n", "  ").trim() + "\n\n" + words.trim() + "\n";
    }

    bool Note::fromText (const juce::String& t, Note& n)
    {
        const auto text = t.replace ("\r\n", "\n");
        const auto head = text.upToFirstOccurrenceOf ("\n\n", false, false);
        if (! head.startsWith (heading)) return false;
        for (auto& l : juce::StringArray::fromLines (head))
        {
            const auto value = l.fromFirstOccurrenceOf (": ", false, false).trim();
            if (l.startsWith ("Made: ")) n.made = juce::Time::fromISO8601 (value);
            if (l.startsWith ("Changed: ")) n.changed = juce::Time::fromISO8601 (value);
            if (l.startsWith ("Kind: ")) n.correction = value == "correction";
            if (l.startsWith ("Question: ")) n.question = value;
        }
        n.words = text.fromFirstOccurrenceOf ("\n\n", false, false).trim();
        return n.words.isNotEmpty();
    }

    juce::Array<juce::File> Notebook::places() const
    {
        juce::Array<juce::File> p { here };
        if (driveIsThere()) p.add (driveFolder().getChildFile ("notebook"));
        return p;
    }

    std::map<juce::String, Note> Notebook::notesIn (const juce::File& dir)
    {
        std::map<juce::String, Note> out;
        if (dir.isDirectory())
            for (const auto& e : juce::RangedDirectoryIterator (dir, false, "*.txt", juce::File::findFiles))
            {
                Note n;
                if (e.getFile().getFileName() == "removed.txt" || e.getFile().getSize() > 1000000 || ! Note::fromText (e.getFile().loadFileAsString(), n)) continue;
                n.id = e.getFile().getFileNameWithoutExtension();
                // changed in another program: a file written here carries the note's own date (write), so a later one says so
                if (const auto touched = e.getFile().getLastModificationTime(); touched > n.changed + juce::RelativeTime::seconds (5)) n.changed = touched;
                out[n.id] = n;
            }
        return out;
    }

    std::map<juce::String, juce::Time> Notebook::removedIn (const juce::File& dir)
    {
        std::map<juce::String, juce::Time> out;
        for (auto& l : juce::StringArray::fromLines (dir.getChildFile ("removed.txt").loadFileAsString()))
            if (l.contains ("\t")) out[l.upToFirstOccurrenceOf ("\t", false, false)] = juce::Time::fromISO8601 (l.fromFirstOccurrenceOf ("\t", false, false).trim());
        return out;
    }

    void Notebook::noteRemoved (const juce::File& dir, const std::map<juce::String, juce::Time>& gone)
    {
        juce::String s;
        for (auto& [id, when] : gone) s << id << "\t" << when.toISO8601 (true) << "\n";
        dir.createDirectory();
        if (s.isEmpty()) dir.getChildFile ("removed.txt").deleteFile(); else dir.getChildFile ("removed.txt").replaceWithText (s, false, false, "\n");
    }

    juce::String Notebook::write (const Note& n)
    {
        bool once = false;
        for (auto& p : places())
        {
            p.createDirectory();
            const auto to = p.getChildFile (n.id + ".txt");
            juce::TemporaryFile t (to);
            if (! t.getFile().replaceWithText (n.asText(), false, false, "\n") || ! t.overwriteTargetFileWithTemporary()) continue;
            to.setLastModificationTime (n.changed);
            once = true;
        }
        return once ? juce::String() : juce::String ("The note could not be written down: neither the drive nor this Mac's disk would take it.");
    }

    juce::String Notebook::add (const juce::String& question, const juce::String& words, bool correction, Note* made)
    {
        if (words.trim().isEmpty()) return "There is nothing in it.";
        const juce::ScopedLock sl (lock);
        Note n;
        n.made = n.changed = now();
        n.correction = correction; n.question = question.trim(); n.words = words.trim();
        const auto about = juce::String (text::fold ((n.question.isNotEmpty() ? n.question : n.words).toStdString())).replaceCharacter (' ', '-').substring (0, 40).trimCharactersAtEnd ("-");
        const auto base = n.made.formatted ("%Y-%m-%d-%H%M%S") + (about.isNotEmpty() ? "-" + about.retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789-") : juce::String());
        n.id = base;
        for (int i = 2; here.getChildFile (n.id + ".txt").exists(); ++i) n.id = base + "-" + juce::String (i);
        const auto why = write (n);
        if (made != nullptr) *made = n;
        return why;
    }

    juce::String Notebook::change (const juce::String& id, const juce::String& words)
    {
        if (words.trim().isEmpty()) return "There is nothing in it. To take the note out, choose Remove.";
        const juce::ScopedLock sl (lock);
        for (auto& p : places())
            if (auto notes = notesIn (p); notes.count (id) > 0) { auto n = notes[id]; n.words = words.trim(); n.changed = now(); return write (n); }
        return "That note is not there any more.";
    }

    juce::String Notebook::remove (const juce::String& id)
    {
        const juce::ScopedLock sl (lock);
        for (auto& p : places())
        {
            const auto f = p.getChildFile (id + ".txt");
            if (f.existsAsFile() && ! f.deleteFile()) return "The note could not be removed: " + f.getFullPathName() + " cannot be written to.";
            auto gone = removedIn (p); gone[id] = now(); noteRemoved (p, gone);
        }
        return {};
    }

    bool Notebook::agree()
    {
        const juce::ScopedLock sl (lock);
        const auto two = places();
        if (two.size() < 2) return false;
        auto a = notesIn (two[0]), b = notesIn (two[1]);
        auto gone = removedIn (two[0]);
        for (auto& [id, when] : removedIn (two[1])) if (gone.count (id) == 0 || gone[id] < when) gone[id] = when;
        const auto goneBefore = std::make_pair (removedIn (two[0]).size(), removedIn (two[1]).size());
        bool changed = false;
        std::set<juce::String> ids;
        for (auto& [id, n] : a) ids.insert (id);
        for (auto& [id, n] : b) ids.insert (id);
        for (auto& id : ids)
        {
            const bool inA = a.count (id) > 0, inB = b.count (id) > 0;
            const auto& later = ! inB || (inA && a[id].changed >= b[id].changed) ? a[id] : b[id];
            if (gone.count (id) > 0 && gone[id] >= later.changed) { for (auto& p : two) p.getChildFile (id + ".txt").deleteFile(); changed = true; continue; }
            gone.erase (id);                                         // written again since
            if (inA && inB && a[id].asText() == b[id].asText()) continue;
            write (later);
            changed = true;
        }
        if (goneBefore.first != gone.size() || goneBefore.second != gone.size()) for (auto& p : two) noteRemoved (p, gone);
        return changed;
    }

    std::vector<Note> Notebook::all (const juce::String& containing) const
    {
        const juce::ScopedLock sl (lock);
        std::vector<Note> out;
        const auto want = text::words (containing.toStdString());
        for (auto& [id, n] : notesIn (here))
        {
            const auto in = " " + text::fold ((n.question + " " + n.words).toStdString()) + " ";
            bool every = true;
            for (auto& w : want) every = every && in.find (" " + w.folded) != std::string::npos;
            if (every) out.push_back (n);
        }
        std::sort (out.begin(), out.end(), [] (const Note& x, const Note& y) { return x.made > y.made; });
        return out;
    }

    std::vector<Note> Notebook::forQuestion (const juce::String& question, int most, const std::function<double (const juce::String&)>& alike) const
    {
        std::vector<std::string> asked;
        for (auto& w : text::words (question.toStdString())) if (! text::isSmallWord (w.folded) && std::find (asked.begin(), asked.end(), w.folded) == asked.end()) asked.push_back (w.folded);
        std::vector<std::pair<double, Note>> found;
        const auto notes = all();
        for (auto& n : notes)
        {
            // how much of the question the note speaks of, and how much of the note's own question this one is
            const auto of = [&] (const juce::String& t)
            {
                std::set<std::string> in;
                for (auto& w : text::words (t.toStdString())) if (! text::isSmallWord (w.folded)) in.insert (w.folded);
                int hits = 0;
                for (auto& w : asked) for (auto& x : in) if (text::sameRoot (w, x)) { ++hits; break; }
                return std::make_pair (hits, in.size());
            };
            const auto [hits, size] = of (n.question + " " + n.words);
            const auto [inQuestion, questionSize] = of (n.question);
            const double share = asked.empty() ? 0.0 : hits / (double) asked.size();
            const double same = questionSize == 0 ? 0.0 : inQuestion / (double) juce::jmax (questionSize, asked.size());
            double score = juce::jmax (share, same);
            // one word in common is a subject, not a question: "the range of the snare" does not bring the snare's chain
            bool good = hits >= 2 ? share >= 0.5 || same >= 0.5 : hits == 1 && asked.size() == 1 && (same >= 0.5 || (n.question.isEmpty() && n.words.length() < 60));
            if (alike) { const double a = alike (n.question + "\n" + n.words); if (a >= 0.62) { good = true; score = juce::jmax (score, a); } else if (a < 0.35) good = good && share > 0.8; }
            if (good) found.push_back ({ score, n });
        }
        std::stable_sort (found.begin(), found.end(), [] (auto& x, auto& y) { return x.first > y.first; });
        std::vector<Note> out;
        for (auto& [s, n] : found) if ((int) out.size() < most) out.push_back (n);
        return out;
    }
}

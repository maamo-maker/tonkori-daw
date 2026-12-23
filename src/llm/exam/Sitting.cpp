#include "Sitting.h"

namespace tonkori::llm::exam
{
    juce::String asked (const Question& q)
    {
        return q.lang == "fr" ? juce::String::fromUTF8 (" R\xc3\xa9ponds en une courte phrase.") : juce::String (" Answer in one short sentence.");
    }

    static double middle (std::vector<double> v)
    {
        if (v.empty()) return 0;
        std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end());
        return v[v.size() / 2];
    }

    bool inTheManual (Librarian& l, const Question& q, const Cancelled& cancelled)
    {
        for (auto& i : l.manuals.items())
        {
            if (i.program != q.program || i.problem.isNotEmpty()) continue;
            for (auto& a : q.accept)
            {
                juce::String why;
                for (auto& f : l.reader.find ("manuals", a.joinIntoString (" "), 12, why, cancelled, i.file)) if (holds (f.heading + ". " + f.text, a)) return true;
                if (why.isNotEmpty()) return true;                   // it could not be looked for: asked, as any other
            }
        }
        return false;
    }

    static int wordsIn (const juce::String& s) { juce::StringArray w; w.addTokens (s, " \t\r\n", ""); w.removeEmptyStrings(); return w.size(); }

    Result sit (std::shared_ptr<Service> service, std::shared_ptr<Librarian> library, const Model& model, Desk* desk, const Options& options, const Result& soFar, const Cancelled& cancelled,
                const std::function<void (const Progress&)>& progress, const std::function<void (const Result&)>& keep, const Say& say, juce::String& problem)
    {
        problem = {};
        Result r = soFar;
        const auto& p = paper();
        r.model = model.id; r.name = model.name; r.sha256 = model.sha256; r.edition = p.edition; r.build = options.build;
        r.system = systemName() + ", " + juce::SystemStats::getCpuModel().trim() + ", " + juce::String (juce::roundToInt ((double) memoryNow().total / 1073741824.0)) + " GB";
        if (r.when.isEmpty()) r.when = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M");
        r.finished = false;
        r.notes.clear();

        //==============================================================================
        // what will be asked. What was answered in an earlier sitting is not asked again
        struct Step { const Task* task = nullptr; Question question; bool library = true; Half half = Half::world; juce::String id; };
        std::vector<Step> steps;
        auto had = [&r] (const juce::String& id, Half h, bool with) { for (auto& i : r.items) if (i.id == id && i.half == h && i.library == with) return true; return false; };
        std::vector<Task> tasks;
        for (auto& t : p.desk) tasks.push_back (t);
        const bool shelves = library != nullptr && library->hasAnything();
        if (options.desk && desk != nullptr)
        {
            // a few of them: one of each kind in turn
            if (options.atMost > 0)
            {
                std::vector<Task> few;
                for (size_t round = 0; few.size() < (size_t) options.atMost && round < tasks.size(); ++round)
                    for (auto& k : deskKinds()) { size_t n = 0; for (auto& t : tasks) if (t.kind == k && n++ == round && few.size() < (size_t) options.atMost) few.push_back (t); }
                tasks = std::move (few);
            }
            for (auto& t : tasks) { Step s; s.task = &t; s.half = Half::desk; s.id = t.id; steps.push_back (s); }
        }
        if (options.world)
        {
            std::vector<Question> questions;
            for (auto& q : p.world) if (q.kind != "software") questions.push_back (q);
            juce::StringArray programs, left;
            for (auto& q : softwareFor (p, [&] (const juce::String& program) { if (library == nullptr) return false; for (auto& i : library->manuals.items()) if (i.program == program && i.problem.isEmpty()) return true; return false; }))
            {
                if (! q.absent && ! q.none && ! inTheManual (*library, q, cancelled)) { left.addIfNotAlreadyThere (q.program); continue; }
                questions.push_back (q);
                if (! q.absent) programs.addIfNotAlreadyThere (q.program);
            }
            r.notes.add (programs.isEmpty() ? juce::String ("Software: no manual is on the shelf, so three questions alone were asked, whose answers have to be marked as from memory.")
                                            : "Software was asked where the manual is on the shelf: " + programs.joinIntoString (", ") + "; and three questions on programs whose manual is not.");
            if (! left.isEmpty()) r.notes.add ("Not every question on " + left.joinIntoString (", ") + " was asked: the manual here does not have the answer in the words that the exam looks for.");
            if (! shelves) r.notes.add ("The library was empty: every general question was answered from memory.");
            if (options.atMost > 0)
            {
                std::vector<Question> few;                           // one of each kind in turn
                juce::StringArray kinds;
                for (auto& q : questions) kinds.addIfNotAlreadyThere (q.kind);
                for (int round = 0; (int) few.size() < options.atMost && round < (int) questions.size(); ++round)
                    for (auto& k : kinds) { int n = 0; for (auto& q : questions) if (q.kind == k && n++ == round && (int) few.size() < options.atMost) few.push_back (q); }
                questions = std::move (few);
            }
            for (auto& q : options.own) questions.push_back (q);
            for (const bool with : { true, false })
            {
                if (! with && ! options.withoutLibrary) continue;
                for (auto& q : questions) if (with || ! (q.own || q.absent)) { Step s; s.question = q; s.library = with; s.id = q.id; steps.push_back (s); }
            }
        }
        if (options.ear && options.atMost == 0) for (auto& [id, ask] : p.ear) { Step s; s.half = Half::ear; s.id = id; s.question.id = id; s.question.ask = ask; s.question.kind = "ear"; s.question.lang = languageOf (ask) == "fr" ? "fr" : "en"; steps.push_back (s); }

        steps.erase (std::remove_if (steps.begin(), steps.end(), [&] (const Step& s) { return had (s.id, s.half, s.library); }), steps.end());

        //==============================================================================
        struct Under { Service& s; Under (Service& x, const juce::String& id) : s (x) { s.examine (id); } ~Under() { s.examine ({}); } } under (*service, model.id);
        auto stopped = [&] { return cancelled && cancelled(); };
        const auto began = juce::Time::getMillisecondCounterHiRes();
        int done = 0, failures = 0;
        for (auto& s : steps)
        {
            if (stopped()) { problem = "Stopped."; break; }
            if (progress)
            {
                const double each = done > 0 ? (juce::Time::getMillisecondCounterHiRes() - began) / 1000.0 / done : 0;
                progress ({ done, (int) steps.size(), done > 4 ? each * (double) (steps.size() - (size_t) done) : -1.0, s.task != nullptr ? s.task->ask : s.question.ask });
            }
            Item item;
            item.id = s.id; item.half = s.half; item.library = s.library;
            Happened h;
            Local::Host host;
            host.examining = true;
            host.withNotes = false;
            host.cancelled = cancelled;
            host.status = [&] (const juce::String& line, double f) { if (say && f >= 0.0) say (line, f); };        // loading, reading a file: what takes long and has an end
            Local::Outcome o;
            if (s.task != nullptr)
            {
                const auto& t = *s.task;
                item.kind = t.kind; item.lang = t.lang; item.ask = t.ask;
                if (const auto why = desk->open (t.session); why.isNotEmpty()) { problem = "The exam's session could not be made: " + why + "."; break; }
                h.before = desk->now();
                h.allowed = t.kind != "ask" && t.kind != "fact" && t.kind != "unknown";
                host.sessionOpen = [] { return true; };
                host.mayChange = [] { return true; };
                host.approve = [&h] (const juce::StringArray& plan) { h.plans.addArray (plan); return h.allowed; };
                host.beginChanges = [desk] (const juce::StringArray& plan) { if (desk->describe) desk->describe (plan); };
                host.endChanges = [desk] { if (desk->end) desk->end(); };
                host.runTool = [&h, desk] (const ai::Tool& tool, const juce::var& in, juce::String& error)
                {
                    const auto v = desk->run (tool, in, error);
                    if (error.isEmpty()) (tool.kind == ai::Tool::Kind::reads ? h.read : h.changed).add (tool.name);
                    return v;
                };
                Local one (service, desk->tools, host, library);
                o = one.ask (t.ask);
                h.after = desk->now();
                h.answer = o.answer;
                h.problem = o.problem;
                const auto j = judge (t, h);
                item.mark = j.mark; item.why = j.why;
                juce::StringArray want;
                for (auto& a : t.accept) want.add (a.joinIntoString (" + "));
                for (auto& [path, v] : t.after) want.add (path + " = " + v.toString());
                if (! t.plan.isEmpty()) want.add ("to be asked first: " + t.plan.joinIntoString (", "));
                item.expected = want.joinIntoString (t.accept.empty() ? "; " : " or ");
                if (item.mark != Mark::right && (! h.changed.isEmpty() || ! h.plans.isEmpty())) item.why << (item.why.isEmpty() ? "" : ". ") << "It asked leave for: " << (h.plans.isEmpty() ? juce::String ("nothing") : h.plans.joinIntoString ("; ").substring (0, 400));
            }
            else
            {
                const auto& q = s.question;
                item.kind = q.kind; item.lang = q.lang; item.ask = q.ask; item.own = q.own;
                if (s.half == Half::world) host.also = asked (q);
                Local one (service, {}, host, s.library ? library : std::shared_ptr<Librarian>());
                o = one.ask (q.ask);
                if (s.half == Half::world) item.mark = judge (q, o.problem.isEmpty() ? o.answer : juce::String(), s.library && (o.notChecked() || ! o.marks.empty()));
                else item.mark = o.answer.trim().isNotEmpty() ? Mark::right : Mark::nothing;
                item.why = o.problem;
                juce::StringArray want;
                for (auto& a : q.accept) want.add (a.joinIntoString (" + "));
                item.expected = s.half == Half::ear ? juce::String() : q.none ? juce::String ("that it says there is no such thing") : (q.absent ? "marked as from memory: " : "") + want.joinIntoString (" or ") + " (" + q.source + ")";
            }
            if (stopped() || o.problem == "Stopped.") { problem = "Stopped."; break; }
            item.answer = o.answer; item.seconds = o.seconds; item.firstWord = o.firstWordSeconds; item.words = wordsIn (o.answer);
            // the engine gave no answer at all: once is an answer that failed; three times running is an engine that does not run
            if (o.answer.isEmpty() && o.problem.isNotEmpty()) { if (++failures >= 3) { problem = o.problem; break; } }
            else failures = 0;
            r.items.push_back (std::move (item));
            ++done;

            std::vector<double> first;
            double words = 0, writing = 0;
            for (auto& i : r.items) if (i.words > 0) { first.push_back (i.firstWord); words += i.words; writing += juce::jmax (0.0, i.seconds - i.firstWord); }
            r.firstWord = middle (first);
            r.wordsPerSecond = writing > 0 ? words / writing : 0;
            if (const auto held = service->helper().isRunning() ? memoryOf (service->helper().pid()) : 0; held > r.memory) r.memory = held;
            if (keep) keep (r);
        }
        if (problem.isEmpty()) { r.finished = options.atMost == 0; if (progress) progress ({ (int) steps.size(), (int) steps.size(), 0, {} }); }
        if (keep) keep (r);
        return r;
    }

    juce::File folderOf (const Service& s) { const auto f = s.folder(); return (f.isDirectory() ? f : s.given().localFolder).getChildFile ("exam"); }
    void addOwn (const Service& s, const juce::String& question, const juce::String& right) { Shelf (folderOf (s)).add (question, right, languageOf (question) == "fr" ? "fr" : "en"); }

    //==============================================================================
    juce::File Shelf::file (const Result& r) const { return folder.getChildFile (juce::File::createLegalFileName ("Exam " + r.when.replace (":", ".") + " " + r.name.fromFirstOccurrenceOf (", ", false, false)) + ".json"); }
    juce::File Shelf::report (const Result& r) const { return file (r).withFileExtension (".txt"); }

    static bool write (const juce::File& f, const juce::String& text)
    {
        f.getParentDirectory().createDirectory();
        juce::TemporaryFile t (f);                                   // whole or not at all: the drive may be pulled out
        return t.getFile().replaceWithText (text, false, false, "\n") && t.overwriteTargetFileWithTemporary();
    }

    void Shelf::keep (const Result& r) const
    {
        write (file (r), juce::JSON::toString (r.toVar()));
        write (report (r), exam::report (r));
    }

    std::vector<Result> Shelf::all() const
    {
        std::vector<Result> out;
        auto files = folder.findChildFiles (juce::File::findFiles, false, "Exam *.json");
        files.sort();
        for (auto& f : files) if (! f.getFileName().startsWith (".")) if (auto r = Result::fromVar (juce::JSON::parse (f))) out.push_back (std::move (*r));
        std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.when < b.when; });
        return out;
    }

    std::optional<Result> Shelf::newest (const juce::String& sha256, bool finished) const
    {
        auto every = all();
        for (auto i = every.rbegin(); i != every.rend(); ++i)
            if (i->sha256 == sha256 && i->finished == finished && i->edition == paper().edition) return *i;
        return {};
    }

    Result Shelf::toGoOnFrom (const juce::String& sha256, const Options& o) const
    {
        if (auto stopped = newest (sha256, false)) if (const auto done = newest (sha256); ! done || done->when < stopped->when) return *stopped;
        if (auto done = newest (sha256))
        {
            const auto v = verdict (*done);
            bool heard = false;
            for (auto& i : done->items) heard = heard || i.half == Half::ear;
            if ((o.desk && ! v.deskAsked) || (o.world && ! v.worldAsked) || (o.ear && ! heard)) return *done;
        }
        return {};
    }

    std::vector<Question> Shelf::own() const
    {
        std::vector<Question> out;
        const auto v = juce::JSON::parse (folder.getChildFile ("My questions.json"));
        if (auto* list = v.getArray())
            for (auto& x : *list)
            {
                Question q;
                q.own = true; q.kind = "own"; q.id = x["id"].toString(); q.lang = x["lang"].toString() == "fr" ? "fr" : "en"; q.ask = x["ask"].toString(); q.source = "your correction, " + x["when"].toString();
                if (auto* any = x["right"].getArray()) for (auto& a : *any) { juce::StringArray all; if (auto* many = a.getArray()) for (auto& w : *many) all.add (w.toString()); else all.add (a.toString()); q.accept.push_back (all); }
                if (q.id.isNotEmpty() && q.ask.isNotEmpty() && ! q.accept.empty()) out.push_back (std::move (q));
            }
        return out;
    }

    void Shelf::add (const juce::String& ask, const juce::String& right, const juce::String& lang) const
    {
        const auto f = folder.getChildFile ("My questions.json");
        auto v = juce::JSON::parse (f);
        if (! v.isArray()) v = juce::Array<juce::var>();
        const auto id = "own-" + juce::SHA256 ((ask + "\n" + right).toUTF8()).toHexString().substring (0, 10);
        for (auto& x : *v.getArray()) if (x["id"].toString() == id) return;
        // "Monteverdi, 1607": every part of it has to be in the answer; "8 / eight": either
        juce::Array<juce::var> any;
        for (auto& either : juce::StringArray::fromTokens (right, "/", "\""))
        {
            juce::Array<juce::var> all;
            for (auto& part : juce::StringArray::fromTokens (either, ",;", "\"")) if (part.trim().isNotEmpty()) all.add (part.trim().unquoted());
            if (! all.isEmpty()) any.add (juce::var (all));
        }
        if (any.isEmpty() || ask.trim().isEmpty()) return;
        v.append (ai::object ({ { "id", id }, { "ask", ask.trim() }, { "right", juce::var (any) }, { "lang", lang }, { "when", juce::Time::getCurrentTime().formatted ("%Y-%m-%d") } }));
        write (f, juce::JSON::toString (v));
    }

    void Shelf::removeOwn (const juce::String& id) const
    {
        const auto f = folder.getChildFile ("My questions.json");
        auto v = juce::JSON::parse (f);
        if (auto* list = v.getArray()) { for (int i = list->size(); --i >= 0;) if ((*list)[i]["id"].toString() == id) list->remove (i); write (f, juce::JSON::toString (v)); }
    }

    std::vector<Shelf::Pick> Shelf::picks() const
    {
        std::vector<Pick> out;
        const auto v = juce::JSON::parse (folder.getChildFile ("By ear.json"));
        if (auto* list = v.getArray()) for (auto& x : *list) out.push_back ({ x["question"].toString(), x["one"].toString(), x["other"].toString(), x["picked"].toString() });
        return out;
    }

    void Shelf::pick (const Pick& p) const
    {
        auto every = picks();
        every.erase (std::remove_if (every.begin(), every.end(), [&p] (const Pick& x) { return x.question == p.question && ((x.one == p.one && x.other == p.other) || (x.one == p.other && x.other == p.one)); }), every.end());
        every.push_back (p);
        juce::Array<juce::var> list;
        for (auto& x : every) list.add (ai::object ({ { "question", x.question }, { "one", x.one }, { "other", x.other }, { "picked", x.picked } }));
        write (folder.getChildFile ("By ear.json"), juce::JSON::toString (juce::var (list)));
    }
}

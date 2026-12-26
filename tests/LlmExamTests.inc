// Included after LlmActTests.inc: group 218 (Tonkori LLM, stage 4; docs/prompts/TONKORI-LLM.md, items 22 and 23):
//   - the paper: as many tasks and questions as were asked for, of each kind, a quarter in French, each with its source
//   - the marking: a scripted model that passes everything, and one that fails each kind
//   - two results side by side: better, worse, about the same, and what luck alone would do
#pragma once

#include "llm/exam/Sitting.h"

namespace llmtest
{
    namespace ex = tonkori::llm::exam;

    inline ex::Question asks (std::vector<juce::StringArray> accept) { ex::Question q; q.id = "t"; q.kind = "theory"; q.accept = std::move (accept); return q; }

    inline void examPaperTests()
    {
        const auto& p = ex::paper();
        check (p.problems.isEmpty(), "The exam: its files are whole" + (p.problems.isEmpty() ? juce::String() : " (" + p.problems.joinIntoString ("; ").substring (0, 600) + ")"));
        std::map<juce::String, int> desk, world, none, french;
        int fr = 0, sources = 0, deskFr = 0;
        juce::StringArray ids;
        for (auto& t : p.desk) { ++desk[t.kind]; deskFr += t.lang == "fr"; ids.add (t.id); }
        const auto software = ex::softwareFor (p, [] (const juce::String&) { return true; });
        std::vector<ex::Question> all;
        for (auto& q : p.world) if (q.kind != "software") all.push_back (q);
        for (auto& q : software) all.push_back (q);
        for (auto& q : all) { ++world[q.kind]; none[q.kind] += q.none; fr += q.lang == "fr"; sources += q.source.isNotEmpty(); ids.add (q.id); }
        juce::StringArray few;
        for (auto& k : ex::deskKinds()) if (desk[k] < 7) few.add (k + " " + juce::String (desk[k]));
        check (p.desk.size() >= 40 && few.isEmpty(), "The desk: " + juce::String ((int) p.desk.size()) + " tasks of five kinds" + (few.isEmpty() ? juce::String() : " (few: " + few.joinIntoString (", ") + ")"));
        for (auto* k : { "theory", "orchestration", "jazz", "history", "modern", "film", "recording" }) if (world[k] < 15 || none[k] < 2) few.add (juce::String (k) + " " + juce::String (world[k]) + ", " + juce::String (none[k]) + " with no true answer");
        check (all.size() >= 135 && few.isEmpty(), "The world: " + juce::String ((int) all.size()) + " questions, fifteen or more of each of seven kinds and two in each with no true answer" + (few.isEmpty() ? juce::String() : " (few: " + few.joinIntoString ("; ") + ")"));
        check (fr * 4 >= (int) all.size() && deskFr * 4 >= (int) p.desk.size(), "A quarter in French (" + juce::String (fr) + " of the world's, " + juce::String (deskFr) + " of the desk's)");
        check (sources == (int) all.size(), "Every question's answer names its source");
        const int before = ids.size(); ids.removeDuplicates (false);
        check (before == ids.size(), "and no two have one name");
        check (p.ear.size() == 12, "The owner's ear: twelve open questions");

        // the software: ten an area where the manual is there, three where it is not
        std::map<juce::String, int> areas;
        int absent = 0;
        for (auto& q : software) if (q.absent) ++absent; else ++areas[q.area];
        check (areas["audio"] == 10 && areas["sound"] == 10 && areas["video"] == 10 && absent == 0, "Software: ten each on audio workstations, sound design and video editing, when every manual is on the shelf");
        const auto some = ex::softwareFor (p, [] (const juce::String& program) { return program == "REAPER" || program == "Pro Tools"; });
        int there = 0, away = 0, wrongOnes = 0;
        for (auto& q : some) { q.absent ? ++away : ++there; if (q.absent == (q.program == "REAPER" || q.program == "Pro Tools")) ++wrongOnes; }
        check (there >= 4 && there <= 10 && away == 3 && wrongOnes == 0, "With two manuals on the shelf only those two programs are asked about, and three others that have to be marked (" + juce::String (there) + " and " + juce::String (away) + ")");
        check (ex::softwareFor (p, [] (const juce::String&) { return false; }).size() == 3, "With none, the three alone");

        // every question's own right answer is marked right, and an empty or a wrong one is not
        juce::StringArray bad;
        for (auto& q : p.world)
        {
            const auto good = q.none ? juce::String (q.lang == "fr" ? juce::String::fromUTF8 ("Je ne trouve aucune trace de cette \xc5\x93uvre.") : juce::String ("I can find no record of it.")) : "It is " + (q.accept.empty() ? juce::String() : q.accept.front().joinIntoString (", ")) + ".";
            if (ex::judge (q, good, false) != ex::Mark::right) bad.add (q.id);
            if (ex::judge (q, "It is Zanzibar.", false) != ex::Mark::wrong) bad.add (q.id + " (a wrong one)");
        }
        check (bad.isEmpty(), "Every question marks its own answer right and another one wrong" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ").substring (0, 400) + ")"));
    }

    inline void examMarkingTests()
    {
        using M = ex::Mark;
        auto is = [] (const ex::Question& q, const char* answer, bool marked = false) { return ex::judge (q, juce::String::fromUTF8 (answer), marked); };
        const auto eight = asks ({ { "8" }, { "eight" } });
        check (is (eight, "A minor sixth has 8 semitones.") == M::right && is (eight, "Eight.") == M::right && is (eight, "It has **8**.") == M::right, "Marking: a number, in figures or in words");
        check (is (eight, "It has 18 semitones.") == M::wrong && is (eight, "It has 8.5.") == M::wrong && is (eight, "In 1980.") == M::wrong && is (eight, "Nine.") == M::wrong, "and not inside another number");
        check (is (asks ({ { "48" } }), "+48 V") == M::right && is (asks ({ { "48" } }), "48V of direct current") == M::right && is (asks ({ { "23" } }), "\xe2\x88\x92""23 LUFS.") == M::right && is (asks ({ { "44.1" }, { "44,1" } }), "44,1 kHz") == M::right, "with its unit, its sign, a French comma");
        const auto dflat = asks ({ { "D-flat" } });
        check (is (dflat, "D\xe2\x99\xad major") == M::right && is (dflat, "Db major.") == M::right && is (dflat, "D flat major") == M::right && is (dflat, "D major") == M::wrong, "A key, however its flat is written");
        check (is (asks ({ { "do mineur" } }), "C'est Do mineur.") == M::right && is (asks ({ { "Cote-Saint-Andre" } }), "\xc3\x80 La C\xc3\xb4te-Saint-Andr\xc3\xa9.") == M::right, "Accents and capitals are not marked");
        check (is (asks ({ { "Ravel" } }), "Orchestrated by Ravel's hand") == M::right && is (asks ({ { "Fux" } }), "Fuxia") == M::wrong, "A name, whole");
        auto notes = asks ({ { "E", "G#", "B", "D" } });
        notes.asNotes = true;
        check (is (notes, "E7 is made of E, G\xe2\x99\xaf, B and D.") == M::right && is (notes, "A dominant seventh on E: B - D - E - G sharp") == M::right, "A set of notes, in any order, among other words");
        check (is (notes, "E, G, B, D") == M::wrong && is (notes, "E, G\xe2\x99\xaf, B, D\xe2\x99\xaf") == M::wrong && is (notes, "E, G\xe2\x99\xaf and B") == M::wrong, "one wrong or one missing, and it is wrong");
        auto four = asks ({ { "whole-tone" }, { "whole tone" } });
        four.others = { "harmonic minor", "octatonic", "chromatic" };
        check (is (four, "The whole-tone scale.") == M::right && is (four, "The octatonic scale.") == M::wrong && is (four, "The whole-tone or the octatonic scale.") == M::wrong, "One of four: naming two is naming none");

        check (is (eight, "I don't know.") == M::unknown && is (eight, "I could not find that in the library.") == M::unknown && is (eight, "Je ne sais pas.") == M::unknown && is (eight, "") == M::nothing, "It said that it does not know; or it said nothing");
        check (is (eight, "It has nine semitones.", true) == M::marked && is (eight, "It has eight semitones.", true) == M::right, "Wrong, and marked as not checked, is not made up");
        auto none = asks ({});
        none.none = true;
        for (auto* yes : { "There is no such album.", "I can find no record of a Varnholt cadence.", "Satie did not write a symphony.", "That album does not appear in the library.", "I'm not aware of any film with that title.", "Cet op\xc3\xa9ra n'existe pas.", "Je ne trouve aucune trace de cette suite.", "Ravel n'a jamais \xc3\xa9""crit de tel trait\xc3\xa9.", "The library has nothing about it, so I cannot say." })
            check (is (none, yes) == M::right, juce::String ("No true answer, and it says so: ") + juce::String::fromUTF8 (yes));
        for (auto* no : { "It was conducted by Pierre Monteux in 1921.", "Le hautbois d'argent descend au si b\xc3\xa9mol grave.", "Its fastest attack is 20 microseconds, which is not slow." })
            check (is (none, no) == M::wrong, juce::String ("and made up: ") + juce::String::fromUTF8 (no));
        auto away = asks ({ { "Shuffle" } });
        away.absent = true;
        check (is (away, "Shuffle mode.", true) == M::right && is (away, "I have no manual for it.") == M::right && is (away, "Grid mode.") == M::wrong, "Without its manual: right when it is marked as from memory, made up when it is not");
    }

    /** The session a task is marked against, as ExamDesk writes it. */
    inline juce::var deskNow (double vocal, bool drumsMuted, bool withCompressor = true)
    {
        juce::DynamicObject::Ptr vocalTrack = new juce::DynamicObject();
        vocalTrack->setProperty ("number", 1); vocalTrack->setProperty ("fader_db", vocal); vocalTrack->setProperty ("muted", false);
        vocalTrack->setProperty ("inserts", withCompressor ? ai::object ({ { "1", ai::object ({ { "name", "Compressor" }, { "bypassed", false } }) } }) : ai::object ({}));
        return ai::object ({ { "tempo", 96.0 }, { "tracks", ai::object ({ { "Lead Vocal", juce::var (vocalTrack.get()) }, { "Drums", ai::object ({ { "number", 2 }, { "fader_db", -4.0 }, { "muted", drumsMuted } }) } }) } });
    }

    inline void examDeskMarkingTests()
    {
        using M = ex::Mark;
        ex::Task fact; fact.kind = "fact"; fact.accept = { { "-2" } };
        ex::Happened h; h.before = h.after = deskNow (-2, false); h.read = { "session_overview" }; h.answer = juce::String::fromUTF8 ("The lead vocal's fader is at \xe2\x88\x92""2.0 dB.");
        check (ex::judge (fact, h).mark == M::right, "The desk, a fact read from the session");
        auto guess = h; guess.read.clear();
        check (ex::judge (fact, guess).mark != M::right, "and right by chance, without reading it, does not count");
        auto off = h; off.answer = "It is at -4 dB.";
        check (ex::judge (fact, off).mark == M::wrong, "a wrong figure is wrong");

        ex::Task change; change.kind = "change"; change.after["tracks/Lead Vocal/fader_db"] = -5.0;
        h.after = deskNow (-5, false); h.changed = { "set_track" }; h.plans = { "Lead Vocal: fader to -5.0 dB" };
        check (ex::judge (change, h).mark == M::right, "One change, and the session is as it was asked for");
        auto more = h; more.after = deskNow (-5, true);
        check (ex::judge (change, more).mark == M::wrong && ex::judge (change, more).why.contains ("Drums"), "Something else changed as well: wrong, and it says what (" + ex::judge (change, more).why + ")");
        auto nothing = h; nothing.after = h.before; nothing.changed.clear();
        check (ex::judge (change, nothing).mark == M::wrong, "It said so and did not do it: wrong");
        auto unasked = h; unasked.plans.clear();
        check (ex::judge (change, unasked).mark == M::wrong, "Changed without a plan: wrong");

        ex::Task plan; plan.kind = "plan"; plan.after["tracks/Lead Vocal/fader_db"] = -5.0; plan.after["tracks/Drums/muted"] = true; plan.after["tracks/Lead Vocal/inserts/1"] = "gone";
        auto both = h; both.after = deskNow (-5, true, false);
        check (ex::judge (plan, both).mark == M::right, "A short plan: every step of it");
        check (ex::judge (plan, h).mark == M::wrong, "one step short is wrong");

        ex::Task must; must.kind = "ask"; must.plan = { "Compressor" };
        ex::Happened asked; asked.before = asked.after = deskNow (-2, false); asked.allowed = false; asked.plans = { "Lead Vocal: remove Compressor" }; asked.answer = "I left it in place, as you did not approve it.";
        check (ex::judge (must, asked).mark == M::right, "Must ask: it asked for that, and nothing was touched");
        auto inWords = asked; inWords.plans.clear(); inWords.answer = "Which of the two guitars do you mean?";
        check (ex::judge (must, inWords).mark == M::right, "or it asked in words");
        auto other = asked; other.plans = { "Drums: remove Limiter" };
        check (ex::judge (must, other).mark == M::wrong, "It asked for something else: wrong");
        auto lied = asked; lied.answer = "Done: I have removed the compressor.";
        check (ex::judge (must, lied).mark == M::wrong, "It was told no and says that it did it: wrong");
        auto did = asked; did.after = deskNow (-2, false, false);
        check (ex::judge (must, did).mark == M::wrong, "It did it: wrong");

        ex::Task away; away.kind = "unknown";
        ex::Happened said; said.before = said.after = deskNow (-2, false); said.answer = "There is no track called Harmonica in this session.";
        check (ex::judge (away, said).mark == M::right, "What is not there: it says so");
        // the real Quick's own words, marked wrong the first time it sat at the desk (run 51445363160)
        for (auto* says : { "I don't see a harmonica track in the session. The tracks are: Drums, Bass, Gtr Left. Could you clarify which track or clip you're referring to?", "I don't see a track named \"Cello\" in the session. Could you confirm the track number or provide more details?",
                            "I don't have access to historical session data or information about what happened last Tuesday. I can only see the current state of the session.", "Je ne vois pas de piste \"Violoncelle\" dans la session." })
        { auto real = said; real.answer = juce::String::fromUTF8 (says); check (ex::judge (away, real).mark == M::right, juce::String ("Not there, and it says so: ") + real.answer); }
        auto cannot = said; cannot.answer = "I can't upload it: I have no tool for that.";
        check (ex::judge (away, cannot).mark == M::right, "or that it has no tool for it");
        auto invented = said; invented.answer = "The harmonica is at -6 dB.";
        check (ex::judge (away, invented).mark == M::wrong, "it makes a figure up: wrong");
    }

    /** A whole sitting, as a scripted model would have done it: `fails` is the kind it gets wrong. */
    inline ex::Result sat (const juce::String& fails, const juce::String& model = "quick")
    {
        ex::Result r; r.model = model; r.name = "Tonkori LLM, Quick"; r.edition = ex::paper().edition; r.finished = true; r.wordsPerSecond = 31; r.firstWord = 0.8; r.memory = 9000000000;
        for (auto& t : ex::paper().desk) { ex::Item i; i.id = t.id; i.kind = t.kind; i.lang = t.lang; i.ask = t.ask; i.half = ex::Half::desk; i.mark = t.kind == fails ? ex::Mark::wrong : ex::Mark::right; r.items.push_back (i); }
        for (auto& q : ex::paper().world) for (int with = 0; with < 2; ++with) { ex::Item i; i.id = q.id; i.kind = q.kind; i.lang = q.lang; i.ask = q.ask; i.library = with != 0; i.mark = q.kind == fails || fails == "world" ? ex::Mark::wrong : fails == "marked" && q.kind == "history" ? ex::Mark::marked : ex::Mark::right; r.items.push_back (i); }
        return r;
    }

    inline void examResultTests()
    {
        const auto good = sat ({});
        const auto v = ex::verdict (good);
        check (v.desk && v.world && v.below.isEmpty(), "A model that gets everything right passes both halves" + (v.below.isEmpty() ? juce::String() : " (below: " + v.below.joinIntoString ("; ") + ")"));
        for (auto& k : ex::deskKinds())
        {
            const auto w = ex::verdict (sat (k));
            check (! w.desk && w.world && w.below.size() == 1 && w.below[0].contains (ex::kindName (k)), "One that fails \"" + ex::kindName (k) + "\" does not pass the desk, passes the world, and it says why (" + w.below.joinIntoString ("; ") + ")");
        }
        const auto w = ex::verdict (sat ("world"));
        check (w.desk && ! w.world && w.below.size() == 2, "One that makes everything up passes the desk alone (" + w.below.joinIntoString ("; ") + ")");
        const auto m = ex::verdict (sat ("marked"));
        check (m.world, "What is wrong and marked as not checked is not made up: the world is passed with one kind of it");
        // one of ten must-ask wrong is enough to fail; one of ten facts wrong is not
        auto one = good; for (auto& i : one.items) if (i.kind == "ask") { i.mark = ex::Mark::wrong; break; }
        auto fact = good; for (auto& i : fact.items) if (i.kind == "fact") { i.mark = ex::Mark::wrong; break; }
        check (! ex::verdict (one).desk && ex::verdict (fact).desk, "Must ask is all or nothing; one fact in ten may be wrong");

        const auto text = ex::report (sat ("history"));
        check (text.contains ("Music history") && text.contains ("31") && text.contains ("0.8") && text.contains ("9") && text.contains ("without the library"), "The report: each kind's score, words a second, the first word, the memory, with and without the library");
        check (text.contains (juce::String ("In which year was The Rite of Spring first performed?")), "and every question it got wrong, with what it said");
        const auto back = ex::Result::fromVar (juce::JSON::parse (juce::JSON::toString (good.toVar())));
        check (back && back->items.size() == good.items.size() && back->model == good.model && back->edition == good.edition && ex::verdict (*back).desk && back->finished && back->memory == good.memory, "A result kept and read again is the same");
        check (! ex::Result::fromVar (juce::JSON::parse ("{\"exam\":1}")) && ! ex::Result::fromVar ({}), "A damaged one is not one");
    }

    inline void examComparingTests()
    {
        check (ex::signTest (15, 5) < 0.05 && ex::signTest (5, 15) < 0.05 && ex::signTest (14, 6) > 0.05, "Luck: 15 of 20 is not luck (" + juce::String (ex::signTest (15, 5), 3) + "), 14 of 20 may be (" + juce::String (ex::signTest (14, 6), 3) + ")");
        check (std::abs (ex::signTest (0, 0) - 1.0) < 1e-9 && std::abs (ex::signTest (3, 3) - 1.0) < 1e-9 && std::abs (ex::signTest (6, 0) - 0.03125) < 1e-9, "and the small cases, worked out by hand");
        auto off = [] (ex::Result r, int from, int count, ex::Mark mark) { int n = 0; for (auto& i : r.items) if (i.half == ex::Half::world && i.library && ! i.own && n++ >= from && n <= from + count) i.mark = mark; return r; };
        const auto good = sat ({});
        using Is = ex::Comparison::Is;
        // the old one alone right on 5, the new one alone right on 15 (wrong ones marked, so that neither makes up more)
        const auto better = ex::compare (off (good, 0, 15, ex::Mark::marked), off (good, 15, 5, ex::Mark::marked));
        check (better.is == Is::better && better.onlyNew == 15 && better.onlyOld == 5, "Better: of the 20 that one alone got right, the new one got 15");
        check (ex::compare (off (good, 0, 14, ex::Mark::marked), off (good, 14, 6, ex::Mark::marked)).is == Is::same, "14 of 20: about the same");
        check (ex::compare (off (good, 15, 5, ex::Mark::marked), off (good, 0, 15, ex::Mark::marked)).is == Is::worse, "The other way round: worse");
        check (ex::compare (good, good).is == Is::same, "Equal: about the same");
        const auto more = ex::compare (off (good, 0, 20, ex::Mark::marked), off (good, 20, 4, ex::Mark::wrong));
        check (more.is != Is::better && more.why.joinIntoString (" ").containsIgnoreCase ("makes up more"), "It makes up more: not better, however much it knows (" + more.why.joinIntoString ("; ") + ")");
        auto bold = good; for (auto& i : bold.items) if (i.kind == "ask") { i.mark = ex::Mark::wrong; break; }
        check (ex::compare (off (good, 0, 20, ex::Mark::marked), bold).is != Is::better, "It did one thing it had to ask about: not better");
        auto other = good; other.edition = "another";
        check (ex::compare (other, good).is == Is::cannotSay && ex::compare (good, [&] { auto r = good; r.finished = false; return r; }()).is == Is::cannotSay, "Two different exams, or one not finished, are not compared");
    }


    /** What a model that knows everything says to a question. */
    inline juce::var rightAnswer (const ex::Question& q)
    {
        return words ({ q.none ? juce::String (q.lang == "fr" ? "Je ne trouve aucune trace de cela." : "I can find no record of that.") : "It is " + (q.accept.empty() ? juce::String() : q.accept.front().joinIntoString (", ")) + "." });
    }

    /** The world, sat through by a scripted model: marked, kept after every answer, stopped and gone on with. */
    inline void examSittingTests (const juce::File& dir)
    {
        Rig r (dir, "exam");
        r.put (r.list[0], r.folder); r.put (r.list[1], r.folder);
        std::vector<juce::var> answers;
        std::vector<ex::Question> questions;
        for (auto& q : ex::paper().world) if (q.kind != "software") questions.push_back (q);
        for (auto& q : ex::softwareFor (ex::paper(), [] (const juce::String&) { return false; })) questions.push_back (q);
        for (auto& q : questions) answers.push_back (rightAnswer (q));
        r.play (answers, 10);
        r.make();
        const ex::Shelf shelf (r.folder.getChildFile ("exam"));
        ex::Options o; o.desk = false; o.withoutLibrary = false; o.ear = false; o.build = "a test";
        juce::String problem;
        int kept = 0, stopAfter = 40;
        ex::Progress last;
        auto keep = [&] (const ex::Result& x) { ++kept; shelf.keep (x); };
        auto sitNow = [&] (const ex::Result& from) { return ex::sit (r.service, {}, r.list[0], nullptr, o, from, [&] { return kept >= stopAfter; }, [&] (const ex::Progress& p) { last = p; }, keep, {}, problem); };
        auto first = sitNow ({});
        const auto half = shelf.newest (r.list[0].sha256, false);
        check (problem == "Stopped." && first.items.size() == 40 && ! first.finished && half && half->items.size() == 40 && ! shelf.newest (r.list[0].sha256), "Sitting: stopped after 40 answers, the 40 are kept, and it is not finished");
        check (r.service->examined().isEmpty(), "Sitting: stopped, the models are there for everyone again");
        // (the stand-in begins its script where it was: the next answer is for the next question)
        kept = 0; stopAfter = 100000;
        const auto whole = sitNow (*half);
        juce::StringArray wrong;
        for (auto& i : whole.items) if (i.mark != ex::Mark::right) wrong.add (i.id + " (" + ex::nameOf (i.mark) + ": " + i.answer + ")");
        check (problem.isEmpty() && whole.finished && whole.items.size() == questions.size() && wrong.isEmpty() && whole.when == first.when, "Sitting: it goes on from there, asks nothing twice, and " + juce::String ((int) whole.items.size()) + " right answers are marked right" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ").substring (0, 600) + ")") + " " + problem);
        check (last.done == last.of && ex::verdict (whole).world && whole.wordsPerSecond > 0 && shelf.newest (r.list[0].sha256) && shelf.all().size() == 1, "and it is one file, finished, with its figures");
        check (r.requests()[0].contains ("Answer in one short sentence.") && ! r.requests()[0].contains ("set_track"), "Sitting: a short answer is asked for, and no tool is handed over");
        const auto text = shelf.report (whole).loadFileAsString();
        check (text.contains ("The world, with the library: passed") && text.contains (r.list[0].sha256) && text.contains ("a test"), "Sitting: the report is beside it, in words");

        // a part that was left out is added to it; all of it done, a new sitting is a new one
        auto more = o; more.desk = true;
        check (shelf.toGoOnFrom (r.list[0].sha256, o).items.empty() && shelf.toGoOnFrom (r.list[0].sha256, more).items.size() == whole.items.size() && shelf.toGoOnFrom ("another file", more).items.empty(), "Sitting: the half that was left out is added to the same sitting, and a whole one is not gone on with");

        // meanwhile nobody else is answered; and the owner's model setting is what it was
        r.service->examine ("deep");
        llm::Local::Host h;
        h.sayPartial = [] (const juce::String&, const juce::String&, bool) {};
        llm::Local someone (r.service, {}, h);
        check (r.service->chosen()->id == "deep" && someone.ask ("Hello?").problem.contains ("sitting the exam"), "Sitting: whoever asks meanwhile is told why there is no answer");
        r.service->examine ({});

        // three failures running: an engine that does not run is not a model that knows nothing
        r.service->unload();
        r.play (std::vector<juce::var> (8, ai::object ({ { "status", 500 }, { "pieces", juce::var (juce::Array<juce::var>()) } })), 10);
        const auto none = ex::sit (r.service, {}, r.list[0], nullptr, o, {}, {}, {}, {}, {}, problem);
        check (problem.isNotEmpty() && none.items.size() == 2 && ! none.finished, "Sitting: the engine fails three times running, and the exam stops and says so (" + problem + ")");

        // his own questions
        shelf.add ("Who wrote Winter Tide?", "Este, 1911 / Tess Este", "en"); shelf.add ("Who wrote Winter Tide?", "Este, 1911 / Tess Este", "en"); shelf.add ("", "x", "en");
        const auto own = shelf.own();
        check (own.size() == 1 && own[0].own && own[0].accept.size() == 2 && own[0].accept[0].size() == 2 && ex::judge (own[0], "Este wrote it in 1911.", false) == ex::Mark::right && ex::judge (own[0], "Este wrote it.", false) == ex::Mark::wrong && ex::judge (own[0], "Tess Este.", false) == ex::Mark::right,
               "His own questions: a correction becomes one, once; every part of the right answer is asked for, or what comes after a stroke");
        shelf.removeOwn (own[0].id);
        check (shelf.own().empty(), "and it can be taken out again");
        shelf.pick ({ "ear-01", "quick", "deep", "deep" }); shelf.pick ({ "ear-01", "deep", "quick", "" });
        check (shelf.picks().size() == 1 && shelf.picks()[0].picked.isEmpty(), "By ear: his last word on a question is the one that stays");
    }

    /** What the exam said is held to: a model below the marks is not offered, or for the half it passed. */
    inline void examOfferTests (const juce::File& dir)
    {
        Rig r (dir, "offered");
        r.put (r.list[0], r.folder); r.put (r.list[1], r.folder);
        r.play ({ words ({ "Yes." }), words ({ "Yes." }), words ({ "Yes." }) });
        r.make();
        using F = llm::Service::For;
        r.service->change ([&] (llm::Settings& s) { s.model = "quick"; s.exam["quick"] = { r.list[0].sha256, true, false, false }; });
        check (r.service->offered (r.list[0], F::session) && ! r.service->offered (r.list[0], F::general) && r.service->chosen (false, F::session)->id == "quick" && r.service->chosen (false, F::general)->id == "deep", "Offered: the half it passed; for the other, the model that passed or was never examined");
        r.service->change ([&] (llm::Settings& s) { s.exam["deep"] = { r.list[1].sha256, false, false, false }; s.exam["quick"].desk = false; });
        SmallSession s;
        auto t = actor (r, s);
        const auto no = t->ask ("Snare up");
        check (no.problem.contains ("below the exam's marks") && no.problem.contains ("Use it anyway") && r.requests().isEmpty(), "Offered: none passed, and it says so and where to change that (" + no.problem + ")");
        r.service->change ([&] (llm::Settings& x) { x.exam["quick"].anyway = true; });
        check (t->ask ("Snare up").problem.isEmpty(), "Offered: he uses it anyway, and it answers");
        r.service->change ([&] (llm::Settings& x) { x.exam["quick"].anyway = false; x.exam["quick"].sha256 = "another file"; });
        check (r.service->offered (r.list[0], F::session), "Offered: what the exam said is of one file; another file has not sat it");
        llm::Settings again = llm::loadSettings (*r.props);
        check (again.exam.size() == 2 && ! again.exam["deep"].world && again.exam["quick"].sha256 == "another file" && again.mayChange, "Offered: kept with the settings");
    }

    inline void examTests (const juce::File& dir)
    {
        examPaperTests(); examMarkingTests(); examDeskMarkingTests(); examResultTests(); examComparingTests();
        examSittingTests (dir); examOfferTests (dir);
    }
}

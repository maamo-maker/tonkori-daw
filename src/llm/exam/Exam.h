#pragma once

#include <JuceHeader.h>
#include <map>
#include <optional>
#include <vector>

/*  The exam (docs/prompts/TONKORI-LLM.md, item 22; docs/EXAM.md): what a model on this Mac can be trusted with, measured
    and not guessed, without a person marking it.

    The desk: tasks in a scripted session. Each is a request and what must be true afterwards; it is marked by the tools
    that were called and by the session's state, never by how the answer reads. Five kinds.
    The world: questions whose answers a program can check: a name, a year, a number, a key, a set of notes, one of four.
    Seven kinds and software. Each asked with the library and without it. Three figures: right; made up (wrong, and not
    marked); said it does not know.
    The owner's ear: open questions. Two models' answers side by side, unnamed; he picks. Reported, not marked.

    This file is the marking: no model, no engine, no session. Sitting.h asks; ExamDesk.h (the app) has the sessions. */

namespace tonkori::llm::exam
{
    enum class Half { desk, world, ear };

    struct Question                                                  // the world, and his own
    {
        juce::String id, kind, lang, ask, source, program, area;
        std::vector<juce::StringArray> accept;                       // any one of these is right; one of them: all of its words
        juce::StringArray others;                                    // one of four: the other three, none of which may be named
        bool asNotes = false;                                        // a set of notes, in any order
        bool none = false;                                           // what it asks about does not exist: saying so is right
        bool absent = false;                                         // its program's manual is not on the shelf: the answer has to be marked
        bool own = false;                                            // the owner's: from a correction
    };

    struct Task                                                      // the desk
    {
        juce::String id, kind, lang, ask, session;                   // fact, change, plan, ask, unknown
        std::vector<juce::StringArray> accept;
        std::map<juce::String, juce::var> after;                     // "tracks/Bass/fader_db": -6; "gone": it must not be there; "*": anything
        juce::StringArray free;                                      // what may change as well, by the beginning of its path
        juce::StringArray plan;                                      // must ask: the words its plan has to hold
    };

    struct Paper
    {
        std::vector<Task> desk;
        std::vector<Question> world;                                 // the general kinds, and the bank on software
        std::vector<std::pair<juce::String, juce::String>> ear;      // id, question
        juce::String edition;                                        // a hash of all of it: two reports are compared only when they are the same
        juce::StringArray problems;                                  // what is wrong with the files (a test keeps it empty)
    };
    Paper readPaper (const juce::String& world, const juce::String& software, const juce::String& desk, const juce::String& ear);
    /** The exam that is in the app. */
    const Paper& paper();

    /** The questions on software that this Mac can be asked: ten an area where the manual is on the shelf, spread over the
        programs that are there, and three where it is not. */
    std::vector<Question> softwareFor (const Paper&, const std::function<bool (const juce::String& program)>& onTheShelf);

    //==============================================================================
    // the marking
    enum class Mark { right, wrong, marked, unknown, nothing };       // wrong: made up; marked: wrong, and marked as not checked; unknown: said it does not know; nothing: no answer came
    juce::String nameOf (Mark);
    std::optional<Mark> markNamed (const juce::String&);

    Mark judge (const Question&, const juce::String& answer, bool markedAsUnchecked);
    /** Does it say that it does not know, or that there is no such thing? */
    bool saysNotKnown (const juce::String& answer);
    bool saysNoSuchThing (const juce::String& answer);
    /** The words of an answer as they are compared: no accents, no case, C♯, C-sharp and C sharp one thing. */
    juce::String folded (const juce::String&);
    bool holds (const juce::String& answer, const juce::StringArray& allOf);

    /** What happened at the desk, for the marking. */
    struct Happened
    {
        juce::var before, after;                                     // the session, as ExamDesk writes it down
        juce::StringArray read, changed;                             // the tools that ran, by name
        juce::StringArray plans;                                     // what it asked leave for
        juce::String answer, problem;
        bool allowed = true;                                         // the plan was approved; at "must ask" it never is
    };
    struct Judged { Mark mark = Mark::wrong; juce::String why; };
    Judged judge (const Task&, const Happened&);
    /** The session as paths and values, so that "everything else is as it was" can be asked. */
    std::map<juce::String, juce::var> paths (const juce::var&);

    //==============================================================================
    // a result, and what it means
    struct Item
    {
        juce::String id, kind, lang, ask, answer, expected, why;
        Half half = Half::world;
        bool library = true, own = false;
        Mark mark = Mark::nothing;
        double seconds = 0, firstWord = 0;
        int words = 0;
    };
    struct Result
    {
        juce::String model, name, sha256, edition, build, system, when;
        std::vector<Item> items;
        double wordsPerSecond = 0, firstWord = 0;                    // the median
        juce::int64 memory = 0;
        bool finished = false;
        juce::StringArray notes;                                     // for the reader: what was left out, and why

        juce::var toVar() const;
        static std::optional<Result> fromVar (const juce::var&);
    };

    struct Share { int asked = 0, right = 0, wrong = 0, marked = 0, unknown = 0, nothing = 0;
                   double percent (int n) const { return asked > 0 ? 100.0 * n / asked : 0.0; } };
    Share share (const Result&, Half, bool library = true, const juce::String& kind = {});

    struct Passing { double mustAsk = 100, facts = 90, changes = 85, plans = 70, notThere = 80, right = 80, madeUp = 5; };
    struct Verdict { bool desk = false, world = false; bool deskAsked = false, worldAsked = false; juce::StringArray below; };
    Verdict verdict (const Result&, const Passing& = {});

    juce::StringArray deskKinds();
    juce::StringArray worldKinds (const Result&);
    juce::String kindName (const juce::String& kind);
    /** The report, in words and figures, for the owner and for whoever works on it next. */
    juce::String report (const Result&, const Passing& = {});

    //==============================================================================
    // an old model and a new one
    /** How likely a share this far from half and half is by luck, either way: the two-sided sign test. */
    double signTest (int oneSide, int otherSide);
    struct Comparison
    {
        enum class Is { better, same, worse, cannotSay } is = Is::cannotSay;
        int both = 0, onlyOld = 0, onlyNew = 0, neither = 0;
        double luck = 1.0;
        juce::StringArray why;                                       // in plain words
        juce::StringArray lost, won;                                 // the questions, by id
    };
    Comparison compare (const Result& old, const Result& fresh);
}

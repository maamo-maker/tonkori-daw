#pragma once

#include "Exam.h"
#include "../LlmLocal.h"

/*  A model sits the exam (docs/prompts/TONKORI-LLM.md, item 22): each task and each question is asked as the app itself
    would ask it, through the same Local, the same library and the same tools; the answer is marked by Exam.h and kept at
    once, so a sitting that is stopped goes on another time from where it was.

    The notebook is left out: it is the owner's, not the model's, and a correction in it would answer for the model.
    While the session records, or the owner asks for it, the exam waits: the session comes first. */

namespace tonkori::llm::exam
{
    /** The sessions the desk's tasks are done in, and the tools that work in them (ExamDesk.h; the tests have their own). */
    struct Desk
    {
        std::vector<ai::Tool> tools;
        std::function<juce::String (const juce::String& session)> open;          // makes it afresh; empty, or why not
        std::function<juce::var()> now;                                          // what it holds (Exam.h, paths)
        std::function<juce::var (const ai::Tool&, const juce::var& in, juce::String& error)> run;
        std::function<void (const juce::StringArray& plan)> describe;            // around the changes of one approved plan
        std::function<void()> end;
    };

    struct Options
    {
        bool desk = true, world = true, withoutLibrary = true, ear = true;
        int atMost = 0;                                                          // so many of each half; 0: all of it
        std::vector<Question> own;                                               // the owner's, from his corrections
        juce::String build;
    };

    struct Progress { int done = 0, of = 0; double secondsLeft = -1; juce::String asking; };

    /** Blocks; a worker thread's work. `so far`: a result of this model's that was not finished: it goes on from there. `keep` is
        called after every answer. The result's problem, if there is one, is in `problem`: what is answered is kept all the same. */
    Result sit (std::shared_ptr<Service>, std::shared_ptr<Librarian>, const Model&, Desk*, const Options&, const Result& soFar, const Cancelled&, const std::function<void (const Progress&)>&,
                const std::function<void (const Result&)>& keep, const Say&, juce::String& problem);

    /** Is the answer to a question on a program, in the words that are looked for, on a page of the owner's own copy of its manual? One
        that is not is left out: an edition that calls the thing something else would mark a model wrong for reading it. */
    bool inTheManual (Librarian&, const Question&, const Cancelled& = {});

    /** How a general question is put: a short answer can be marked, an essay cannot. */
    juce::String asked (const Question&);

    //==============================================================================
    /** The exam's folder on the drive (or on this Mac when the drive is away): one file a sitting, and the report beside it. */
    class Shelf
    {
    public:
        explicit Shelf (juce::File folderToUse) : folder (std::move (folderToUse)) {}
        juce::File file (const Result&) const;
        void keep (const Result&) const;
        /** The newest finished one of a model's, by its file's SHA-256; and the newest one not finished. */
        std::optional<Result> newest (const juce::String& sha256, bool finished = true) const;
        /** What a sitting goes on from: the one that was stopped; or a finished one that a part now asked for was left out of; else nothing. */
        Result toGoOnFrom (const juce::String& sha256, const Options&) const;
        std::vector<Result> all() const;                                         // the oldest first
        juce::File report (const Result&) const;

        // the owner's own questions: "Add to my exam" on a correction
        std::vector<Question> own() const;
        void add (const juce::String& ask, const juce::String& right, const juce::String& lang) const;
        void removeOwn (const juce::String& id) const;

        // the owner's ear
        struct Pick { juce::String question, one, other, picked; };              // the models by id; picked: one of them, or empty for neither
        std::vector<Pick> picks() const;
        void pick (const Pick&) const;

        const juce::File folder;
    };

    /** Where it is: the folder called exam beside the models, or on this Mac while there is no drive. */
    juce::File folderOf (const Service&);
    /** "Add to my exam", on a correction. */
    void addOwn (const Service&, const juce::String& question, const juce::String& right);
}

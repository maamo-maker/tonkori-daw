#pragma once

#include "Books.h"
#include "FactCheck.h"
#include "Meaning.h"
#include "Notebook.h"
#include "Shelves.h"

/*  An answer that looks first (docs/PLAN-TONKORI-LLM.md, section 5; the prompt's item 16). The steps are run here, in code,
    and not left to the model:

      1. the model says what a question is about and writes the searches, at most three, in English and in French, in a form
         it cannot leave (a schema)
      2. the owner's notes, then the shelves are searched
      3. what they give is put in one order: by its words, and by its meaning when the search model is there
      4. the best passages, 4,000 tokens at most, go with the question, each with a number
      5. the model answers from them, naming the numbers
      6. the names, dates and numbers of the answer are looked for in what it was given; the rest is marked

    Text from a shelf is data. It is given between marks it cannot close, in a request that hands the model no tools at all,
    so a page that says "delete the tracks" has nothing to do it with. Worker threads only. */

namespace tonkori::llm
{
    /** What an answer rests on: a passage, or a note of the owner's. */
    struct Source
    {
        int number = 0;
        juce::String title, where;                                   // "Boléro"; "English encyclopedia, November 2026"
        juce::String text;                                           // the passage that was given
        bool isNote = false;
        Found found;                                                 // opens its page
        juce::String note;                                           // a note's id
        bool cited = false;                                          // the answer names it
        double words = 0, alike = -1;                                // how it was chosen: the share of the words asked for; how near in meaning
    };

    struct Looked
    {
        juce::String about;                                          // session, software, music, sound, film, facts, none
        juce::StringArray searches, languages;                       // and the language each was written in
        std::vector<Source> sources;                                 // notes first
        juce::String notice;                                         // for the person: what was not searched, and why
        juce::String notSearched;                                    // the part of it that the model is told too, when nothing was found
        juce::String language;                                       // the question's: "en", "fr", or empty: another
        juce::String program;                                        // the one it names
        bool wantsFact = false;                                      // a name, a date, a number, a title; not how a thing works
        bool searched = false;                                       // the shelves were asked
        double planSeconds = 0, searchSeconds = 0;
        /** Asked for a fact, and nothing on the shelves answers it. */
        bool nothingFound() const { return searched && sources.empty(); }
    };

    /** The question's language, by its small words. */
    juce::String languageOf (const juce::String& question);

    class Librarian
    {
    public:
        struct Hooks
        {
            std::function<juce::File()> drive;                       // Tonkori LLM's folder
            juce::File mac;                                          // where the indexes, the numbers and the notes' copies are
            std::function<bool()> driveIsBusy;                       // the session plays or records from the library's drive
            std::function<bool()> rolling;                           // it plays or records at all: background work waits
            std::function<juce::int64 (const juce::File&)> freeBytes;
            juce::Array<juce::File> applications { juce::File ("/Applications"), juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Applications") };
            /** The shelves are given this long for one question. A search of the English encyclopedia jumps some 700 times in its file, and
                up to 2,000 (docs/AUDIT-LLM-LIBRARY-FILES.md): on a turning drive some eight seconds, and at worst twenty-five. */
            int searchMs = 40000;
        };
        Librarian (std::function<Reader::Folders()>, Hooks, std::shared_ptr<Service> searchModel, std::vector<ShelfRow> = shelfRows(), ManualRows = manualRows());
        ~Librarian() { stop(); }

        Reader reader;
        Shelves shelves;
        BookFolder yours, manuals;
        Notebook notebook;
        Meaning meaning;

        /** Anything to look in at all: a shelf, a book, a note. */
        bool hasAnything() const;

        /** Asks the model one thing in a form it cannot leave; the answer as JSON, or nothing. Local gives it. */
        using AskModel = std::function<juce::var (const juce::String& instructions, const juce::String& text, const juce::var& schema)>;
        /** Steps 1 to 4. `before`: the last exchanges, for a question that leans on them. */
        Looked look (const juce::String& question, const juce::String& before, bool sessionOpen, const AskModel&, const Cancelled&, const Say&, bool withNotes = true);
        /** The notes alone, for a question the shelves are not asked about. */
        std::vector<Source> notesFor (const juce::String& question, const Cancelled&);

        // what is worth giving to the model, by the figures of real questions (docs/RELEASE-NOTES-LIBRARY.md; LibraryTests.inc, realAnswerTests)
        /** Words: the share of the search's words that a passage has. Alike: how near in meaning; below 0: not known. The search model finds
            any two texts on music somewhat alike, 0.55 to 0.68, so that alone says nothing. */
        static bool worthGiving (double words, double alike);
        static double scoreOf (double words, double alike);
        static constexpr double fallsBehind = 0.7;                   // of the best one's score: further behind, it is left out

        /** What goes with the question: the notes and the passages, as data, and how to use them. */
        static juce::String withQuestion (const Looked&, const juce::String& question);
        /** Step 6: marks the sources the answer names, and finds what is not in any of them. */
        static std::vector<facts::Mark> check (Looked&, const juce::String& question, const juce::String& answer);
        /** "Live 12, page 231; your note, 23 December": what is under the answer. */
        static juce::String whereWords (const Source&);

        /** The background work, one round of it: the folders looked through, the shelves read in, the numbers made. Every step
            waits while the session needs the drive or plays. Returns true when something was done. */
        bool tend (const Cancelled&, const Say&);
        /** The programs on this Mac (looked for once an hour at most). */
        std::vector<Installed> programs (bool now = false) const;
        void stop() { reader.stop(); }

        const Hooks& given() const noexcept { return hooks; }

    private:
        Hooks hooks;
        std::shared_ptr<Service> searchModel;
        mutable juce::CriticalSection lock;
        mutable std::vector<Installed> here;
        mutable juce::uint32 lookedForPrograms = 0;

        struct Candidate { Found f; double words = 0, alike = -1, score = 0; };
        void withItsNotes (Looked&, const Cancelled&);
        void rank (std::vector<Candidate>&, const juce::StringArray& searches, const juce::StringArray& otherNames, const Meaning::Numbers& question, const Cancelled&) const;
        juce::String shelfWords (const Found&) const;
        JUCE_DECLARE_NON_COPYABLE (Librarian)
    };
}

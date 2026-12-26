#pragma once

#include <JuceHeader.h>
#include <set>

/*  The notebook (docs/prompts/TONKORI-LLM.md, item 15): what the owner put right, and what he asked to have remembered. One
    plain text file a note, that any program opens, in `notebook/` on the drive, with a copy on the Mac's own disk, so that it
    is there with the drive away. It is read before the shelves. Nothing gets in by itself: not the model's answers, and not
    anything from a session.

    The two places agree: a note made, changed or removed while the drive was away is so on the drive when it comes back; of
    two versions, the later one counts. A removed note leaves its name in `removed.txt`, so that the other place knows. */

namespace tonkori::llm
{
    struct Note
    {
        juce::String id;                                             // its file's name, without .txt
        juce::Time made, changed;
        bool correction = false;                                     // "That's wrong"; else "Remember this"
        juce::String question, words;
        juce::String date() const { return juce::String (made.getDayOfMonth()) + " " + made.getMonthName (false); }

        juce::String asText() const;
        static bool fromText (const juce::String&, Note&);
    };

    class Notebook
    {
    public:
        /** `drive`: Tonkori LLM's folder, or nothing; `mac`: where the copies are. */
        Notebook (std::function<juce::File()> drive, juce::File mac) : driveFolder (std::move (drive)), here (std::move (mac)) {}

        juce::String add (const juce::String& question, const juce::String& words, bool correction, Note* made = nullptr);
        juce::String change (const juce::String& id, const juce::String& words);
        juce::String remove (const juce::String& id);
        /** All of them, newest first; only those that say `containing`, when it is not empty. */
        std::vector<Note> all (const juce::String& containing = {}) const;
        /** The notes for a question, best first. `alike` (0 to 1): how near two texts are in meaning, when that is known. */
        std::vector<Note> forQuestion (const juce::String& question, int most = 3, const std::function<double (const juce::String& note)>& alike = {}) const;
        /** Makes the two places agree. True when something changed. */
        bool agree();
        bool driveIsThere() const { const auto d = driveFolder(); return d != juce::File() && d.isDirectory(); }

        std::function<juce::Time()> clock;                           // the tests'

    private:
        std::function<juce::File()> driveFolder;
        juce::File here;
        mutable juce::CriticalSection lock;
        juce::Time now() const { return clock ? clock() : juce::Time::getCurrentTime(); }
        juce::Array<juce::File> places() const;
        juce::String write (const Note&);
        static std::map<juce::String, juce::Time> removedIn (const juce::File&);
        static void noteRemoved (const juce::File&, const std::map<juce::String, juce::Time>&);
        static std::map<juce::String, Note> notesIn (const juce::File&);
    };
}

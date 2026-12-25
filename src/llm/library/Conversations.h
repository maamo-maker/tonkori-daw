#pragma once

#include <JuceHeader.h>
#include "Librarian.h"

/*  The conversations of the Tonkori LLM window (docs/prompts/TONKORI-LLM.md, item 17), one file each on the Mac's own disk,
    never anywhere else: searchable, and each one removable. A file holds what was asked and answered, and what each answer
    rested on, so that a source can be opened again months later. */

namespace tonkori::llm
{
    struct Exchanged
    {
        juce::String question, answer, who, notice, problem;
        juce::Time when;
        bool notChecked = false, longer = false, nothingFound = false;
        bool searched = false;                                       // the library was looked in, whether or not the answer names a page of it
        std::vector<Source> sources;
        juce::StringArray marks;                                     // what is in no source, as written in the answer

        juce::var toVar() const;
        static Exchanged fromVar (const juce::var&);
        static Exchanged from (const juce::String& question, const juce::String& who, const juce::String& answer, const Looked&, const std::vector<facts::Mark>&, bool notChecked, const juce::String& problem);
    };

    struct Kept
    {
        juce::String id, title;                                      // id: its file's name, without .json; title: its first question
        juce::Time changed;
        std::vector<Exchanged> exchanges;
        juce::var messages;                                          // as the model is told them again, to go on
    };

    class Conversations
    {
    public:
        explicit Conversations (juce::File where) : dir (std::move (where)) {}
        /** Newest first; only those that say `containing`, when it is not empty. Without their exchanges. */
        std::vector<Kept> list (const juce::String& containing = {}) const;
        Kept read (const juce::String& id) const;
        /** Writes it; a new one is given its name. Empty, or why not. */
        juce::String write (Kept&) const;
        juce::String remove (const juce::String& id) const;
    private:
        const juce::File dir;
        juce::File fileOf (const juce::String& id) const { return dir.getChildFile (juce::File::createLegalFileName (id) + ".json"); }
    };
}

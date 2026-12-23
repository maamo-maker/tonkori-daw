#pragma once

#include "LlmService.h"

/*  A fast first answer (docs/prompts/TONKORI-LLM.md, item 21). Every question about the session begins with the same words:
    the instructions and the tools, some thousands of tokens the model has to read before it can begin. What it has made of them
    is saved once, on the Mac's own disk, and given back when the model is next loaded: a second instead of the reading.

    One file for a model, an engine and a beginning: its name carries a hash of all three, so another prompt, another tool or
    another build of the engine finds nothing, reads the beginning again and saves that. Nothing of a session or of a
    conversation is in it. */

namespace tonkori::llm
{
    class Beginning
    {
    public:
        Beginning (Service& s, juce::File folder) : service (s), dir (std::move (folder)) {}

        struct Done { bool restored = false, read = false, saved = false; int tokens = 0; double seconds = 0; juce::String why; };
        /** `body`: a request as the engine takes it (LlmLocal's), whose system and tools are the beginning. Puts the engine's first
            place (id_slot 0) in the state of having read them, by the quickest way there is. A beginning too short to be worth a
            file is left to the engine. Never a reason not to answer: what went wrong is in `why`. */
        Done prepare (const Model&, const juce::var& body, const Cancelled&, const Say&);

        /** The file a beginning would have. */
        juce::File fileFor (const Model&, const juce::var& body) const;
        static constexpr int worthSaving = 800;                      // tokens

    private:
        Service& service;
        const juce::File dir;
    };
}

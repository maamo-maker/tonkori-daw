#pragma once

#include "LlmLocal.h"

/*  Help > Tonkori LLM > Check This Mac: loads Quick, asks one fixed question, and writes down what this Mac did: a short
    report in the drive's exam folder. It is the first proof on the owner's own Mac and macOS, which the build machine
    cannot give. The report holds figures, the fixed question and its answer; nothing of the session or of the owner. */

namespace tonkori::llm
{
    struct Report { juce::String problem, text; juce::File file; };

    inline const char* checkQuestion() { return "What is an oboe? Answer in three sentences."; }

    /** Blocks; a worker thread's work. */
    Report checkThisMac (Service&, const juce::String& build, const Cancelled&, const Say&, Librarian* = nullptr);

    /** How long a first search takes on each shelf (its file just opened), and a second: one line a shelf. */
    juce::StringArray timeTheShelves (Librarian&, const Cancelled&, const Say&);
}

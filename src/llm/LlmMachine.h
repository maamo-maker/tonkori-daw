#pragma once

#include <JuceHeader.h>
#include "LlmModels.h"

/*  What Tonkori LLM must know about the Mac before it takes 6 or 20 GB of it: the memory that is free, what the open
    session holds, and what kind of drive a file is on. The system's own figures (LlmMachine.cpp); the tests give theirs. */

namespace tonkori::llm
{
    struct MemoryNow
    {
        juce::int64 total = 0;
        juce::int64 available = 0;                           // not used by any program, or only holding copies of files
        juce::int64 session = 0;                             // what Tonkori itself holds, the open session with it
    };
    MemoryNow memoryNow();
    /** What another process holds (the helper). */
    juce::int64 memoryOf (int pid);

    enum class DriveKind { unknown, solid, spinning };
    struct DriveFacts
    {
        juce::String volume;                                 // where it is mounted ("/Volumes/…")
        juce::String device;                                 // the physical drive under it: two volumes of one drive share it
        juce::String format;                                 // "APFS", "Mac OS Extended", "exFAT"
        DriveKind kind = DriveKind::unknown;
        bool external = false;                               // not the disk the Mac starts from
        juce::String kindWords() const { return kind == DriveKind::solid ? "solid-state" : kind == DriveKind::spinning ? "spinning" : "of a kind it does not say"; }
    };
    DriveFacts driveOf (const juce::File&);
    /** The fast cores (0 when this Mac does not say). */
    int performanceCores();
    juce::String systemName();                               // "macOS 13.7.1"

    /** Under this, a drive counts as a slow one whatever it says it is (no USB case has to say its disk spins). */
    inline constexpr double slowDriveMBs = 300.0;

    //==============================================================================
    struct Fit { bool ok = true; juce::String words; juce::int64 needs = 0; };

    /** Whether a model fits beside the session, and if not, why, in the two numbers that decide it. Two gigabytes are
        left to the session and the system: filling the last of the memory is what makes audio stutter. */
    inline Fit fits (const Model& m, const MemoryNow& now)
    {
        constexpr juce::int64 room = 2000000000;
        Fit f;
        f.needs = m.bytes + m.workingBytes;
        f.ok = now.available >= f.needs + room;
        if (! f.ok)
            f.words = m.name + " needs " + gigabytes (f.needs, 0) + " of memory, and 2 GB left over; " + gigabytes (juce::jmax ((juce::int64) 0, now.available), 0) + " is free with this session open (it holds "
                    + gigabytes (now.session, 1) + "). " + (m.role == Role::deep ? "Choose Quick, or close other programs." : "Close other programs, or a large session, and ask again.");
        return f;
    }
}

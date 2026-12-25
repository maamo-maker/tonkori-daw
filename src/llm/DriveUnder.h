#pragma once
#include <string>

// The physical drive under a volume, as the Mac's own registry describes it. In a file of its own, with no other header
// of ours: Apple's headers and JUCE's each have a Point, and a file that sees both does not build.
namespace tonkori::llm
{
    struct DriveUnder { std::string device; bool solid = false, spinning = false; };

    /** @p bsdName as in "disk4s2". The device comes back as given when nothing is known about it. */
    DriveUnder driveUnder (const std::string& bsdName);
}

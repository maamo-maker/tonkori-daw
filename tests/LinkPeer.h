#pragma once

// A Link test peer for the self-test: Ableton's own Link (GPL-2.0-or-later), as another app on this machine would
// run it. The platform is named as the engine names it in its own Link file.
#if JUCE_MAC
 #define LINK_PLATFORM_MACOSX 1
#elif JUCE_LINUX
 #define LINK_PLATFORM_LINUX 1
#endif
#include <ableton/Link.hpp>

#pragma once

#include <atomic>

/*  One light tick of the trackpad, where it can give one (macOS; a mouse or another trackpad stays still, and the system's
    own switch turns it off). Counted, so a test can say how many were asked for. */

namespace tonkori::haptics
{
    inline std::atomic<int>& asked() { static std::atomic<int> n { 0 }; return n; }

   #if __APPLE__ && defined (TONKORI_APP)
    void alignmentTick();                        // MacFiles.mm
   #else
    inline void alignmentTick() {}
   #endif

    inline void tick() { ++asked(); alignmentTick(); }
}

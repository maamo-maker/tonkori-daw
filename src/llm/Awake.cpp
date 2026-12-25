#if defined (__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
 #include <IOKit/pwr_mgt/IOPMLib.h>
#endif
#include "Awake.h"

#include <mutex>

namespace tonkori::llm
{
    namespace
    {
        std::mutex lock;
        int living = 0;
        bool held = false;
#if defined (__APPLE__)
        IOPMAssertionID assertion = 0;
#endif
    }

    Awake::Awake (const char* why)
    {
        const std::lock_guard<std::mutex> sl (lock);
        if (++living > 1) return;
#if defined (__APPLE__)
        auto* name = CFStringCreateWithCString (nullptr, why, kCFStringEncodingUTF8);
        held = name != nullptr && IOPMAssertionCreateWithName (kIOPMAssertionTypePreventUserIdleSystemSleep, kIOPMAssertionLevelOn, name, &assertion) == kIOReturnSuccess;
        if (name != nullptr) CFRelease (name);
#else
        (void) why;
#endif
    }

    Awake::~Awake()
    {
        const std::lock_guard<std::mutex> sl (lock);
        if (--living > 0) return;
#if defined (__APPLE__)
        if (held) IOPMAssertionRelease (assertion);
#endif
        held = false;
    }

    int Awake::count() { const std::lock_guard<std::mutex> sl (lock); return living; }
    bool Awake::isHeld() { const std::lock_guard<std::mutex> sl (lock); return held; }
}

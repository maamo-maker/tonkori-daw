#if defined (__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
 #include <IOKit/IOKitLib.h>
 #include <IOKit/IOBSD.h>
 #include <IOKit/storage/IOMedia.h>
 #include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#endif
#include "DriveUnder.h"

namespace tonkori::llm
{
#if defined (__APPLE__)
    static std::string text (CFTypeRef s)
    {
        char room[256] = {};
        const bool ok = s != nullptr && CFGetTypeID (s) == CFStringGetTypeID()
                        && CFStringGetCString (static_cast<CFStringRef> (s), room, sizeof (room), kCFStringEncodingUTF8);
        return ok ? std::string (room) : std::string();
    }

    DriveUnder driveUnder (const std::string& bsdName)
    {
        DriveUnder d { bsdName };
        // from the volume up to the physical drive under it: the last whole medium on the way, and what that drive says it is
        io_registry_entry_t entry = IOServiceGetMatchingService (MACH_PORT_NULL, IOBSDNameMatching (MACH_PORT_NULL, 0, bsdName.c_str()));
        while (entry != IO_OBJECT_NULL)
        {
            if (IOObjectConformsTo (entry, kIOMediaClass))
            {
                const auto whole = IORegistryEntryCreateCFProperty (entry, CFSTR (kIOMediaWholeKey), kCFAllocatorDefault, 0);
                const auto name = IORegistryEntryCreateCFProperty (entry, CFSTR (kIOBSDNameKey), kCFAllocatorDefault, 0);
                if (whole != nullptr && CFGetTypeID (whole) == CFBooleanGetTypeID() && CFBooleanGetValue (static_cast<CFBooleanRef> (whole)))
                    if (const auto n = text (name); ! n.empty())
                        d.device = n;
                if (whole != nullptr) CFRelease (whole);
                if (name != nullptr) CFRelease (name);
            }
            if (const auto about = IORegistryEntryCreateCFProperty (entry, CFSTR (kIOPropertyDeviceCharacteristicsKey), kCFAllocatorDefault, 0))
            {
                if (CFGetTypeID (about) == CFDictionaryGetTypeID())
                {
                    const auto kind = text (CFDictionaryGetValue (static_cast<CFDictionaryRef> (about), CFSTR (kIOPropertyMediumTypeKey)));
                    if (kind == kIOPropertyMediumTypeSolidStateKey) { d.solid = true;  d.spinning = false; }
                    if (kind == kIOPropertyMediumTypeRotationalKey) { d.solid = false; d.spinning = true; }
                }
                CFRelease (about);
            }
            io_registry_entry_t parent = IO_OBJECT_NULL;
            const auto ok = IORegistryEntryGetParentEntry (entry, kIOServicePlane, &parent) == KERN_SUCCESS;
            IOObjectRelease (entry);
            entry = ok ? parent : IO_OBJECT_NULL;
        }
        return d;
    }
#else
    DriveUnder driveUnder (const std::string& bsdName) { return { bsdName }; }
#endif
}

#include "LlmMachine.h"

#include <sys/stat.h>
#include <sys/param.h>
#include <sys/mount.h>
#if JUCE_MAC
 #include <mach/mach.h>
 #include <mach/mach_host.h>
 #include <libproc.h>
 #include <sys/resource.h>
 #include <sys/sysctl.h>
 #include <CoreFoundation/CoreFoundation.h>
 #include <IOKit/IOKitLib.h>
 #include <IOKit/IOBSD.h>
 #include <IOKit/storage/IOMedia.h>
 #include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#elif JUCE_LINUX
 #include <sys/sysmacros.h>
 #include <sys/statfs.h>
#endif

namespace tonkori::llm
{
#if JUCE_MAC
    MemoryNow memoryNow()
    {
        MemoryNow m;
        juce::uint64 total = 0;
        size_t size = sizeof (total);
        if (sysctlbyname ("hw.memsize", &total, &size, nullptr, 0) == 0) m.total = (juce::int64) total;

        vm_size_t page = 0;
        const auto host = mach_host_self();
        host_page_size (host, &page);
        vm_statistics64_data_t vm {};
        mach_msg_type_number_t n = HOST_VM_INFO64_COUNT;
        if (host_statistics64 (host, HOST_VM_INFO64, reinterpret_cast<host_info64_t> (&vm), &n) == KERN_SUCCESS)
        {
            // Activity Monitor's "memory used": what programs hold (less what they would give up), what is wired, what is compressed
            const auto used = ((juce::int64) vm.internal_page_count - (juce::int64) vm.purgeable_count + (juce::int64) vm.wire_count + (juce::int64) vm.compressor_page_count) * (juce::int64) page;
            m.available = juce::jmax ((juce::int64) 0, m.total - used);
        }
        mach_port_deallocate (mach_task_self(), host);
        m.session = memoryOf ((int) getpid());
        return m;
    }

    juce::int64 memoryOf (int pid)
    {
        rusage_info_v2 r {};
        return proc_pid_rusage (pid, RUSAGE_INFO_V2, reinterpret_cast<rusage_info_t*> (&r)) == 0 ? (juce::int64) r.ri_phys_footprint : 0;
    }

    int performanceCores()
    {
        int n = 0;
        size_t size = sizeof (n);
        return sysctlbyname ("hw.perflevel0.physicalcpu", &n, &size, nullptr, 0) == 0 ? n : 0;
    }

    juce::String systemName()
    {
        char v[64] {};
        size_t size = sizeof (v) - 1;
        return sysctlbyname ("kern.osproductversion", v, &size, nullptr, 0) == 0 ? "macOS " + juce::String (v) : juce::SystemStats::getOperatingSystemName();
    }

    static juce::String text (CFTypeRef s)
    {
        return s != nullptr && CFGetTypeID (s) == CFStringGetTypeID() ? juce::String::fromCFString (static_cast<CFStringRef> (s)) : juce::String();
    }

    DriveFacts driveOf (const juce::File& f)
    {
        DriveFacts d;
        auto there = f;
        while (! there.exists() && there != there.getParentDirectory()) there = there.getParentDirectory();
        struct statfs s {};
        if (statfs (there.getFullPathName().toRawUTF8(), &s) != 0) return d;
        d.volume = juce::String::fromUTF8 (s.f_mntonname);
        const auto type = juce::String (s.f_fstypename);
        d.format = type == "apfs" ? "APFS" : type == "hfs" ? "Mac OS Extended" : type == "exfat" ? "exFAT" : type == "msdos" ? "FAT" : type;
        const auto bsd = juce::String::fromUTF8 (s.f_mntfromname).fromLastOccurrenceOf ("/", false, false);
        d.device = bsd;
        struct statfs root {};
        d.external = d.volume != "/" && ! d.volume.startsWith ("/System/Volumes/");

        // from the volume up to the physical drive under it: the last whole medium on the way, and what that drive says it is
        io_registry_entry_t entry = IOServiceGetMatchingService (MACH_PORT_NULL, IOBSDNameMatching (MACH_PORT_NULL, 0, bsd.toRawUTF8()));
        while (entry != IO_OBJECT_NULL)
        {
            if (IOObjectConformsTo (entry, kIOMediaClass))
            {
                const auto whole = static_cast<CFBooleanRef> (IORegistryEntryCreateCFProperty (entry, CFSTR (kIOMediaWholeKey), kCFAllocatorDefault, 0));
                const auto name = IORegistryEntryCreateCFProperty (entry, CFSTR (kIOBSDNameKey), kCFAllocatorDefault, 0);
                if (whole != nullptr && CFGetTypeID (whole) == CFBooleanGetTypeID() && CFBooleanGetValue (whole) && text (name).isNotEmpty()) d.device = text (name);
                if (whole != nullptr) CFRelease (whole);
                if (name != nullptr) CFRelease (name);
            }
            if (auto about = IORegistryEntryCreateCFProperty (entry, CFSTR (kIOPropertyDeviceCharacteristicsKey), kCFAllocatorDefault, 0))
            {
                if (CFGetTypeID (about) == CFDictionaryGetTypeID())
                {
                    const auto kind = text (CFDictionaryGetValue (static_cast<CFDictionaryRef> (about), CFSTR (kIOPropertyMediumTypeKey)));
                    if (kind == kIOPropertyMediumTypeSolidStateKey) d.kind = DriveKind::solid;
                    if (kind == kIOPropertyMediumTypeRotationalKey) d.kind = DriveKind::spinning;
                }
                CFRelease (about);
            }
            io_registry_entry_t parent = IO_OBJECT_NULL;
            const auto ok = IORegistryEntryGetParentEntry (entry, kIOServicePlane, &parent) == KERN_SUCCESS;
            IOObjectRelease (entry);
            entry = ok ? parent : IO_OBJECT_NULL;
        }
        juce::ignoreUnused (root);
        return d;
    }

#else
    static juce::int64 field (const juce::String& text, const char* name)
    {
        return text.fromFirstOccurrenceOf (name, false, false).upToFirstOccurrenceOf ("\n", false, false).trim().upToFirstOccurrenceOf (" ", false, false).getLargeIntValue() * 1024;
    }
    static juce::String readProc (const juce::String& path)
    {
        juce::FileInputStream in { juce::File (path) };              // its size says 0: read to the end
        return in.openedOk() ? in.readEntireStreamAsString() : juce::String();
    }
    MemoryNow memoryNow()
    {
        MemoryNow m;
        const auto t = readProc ("/proc/meminfo");
        m.total = field (t, "MemTotal:"); m.available = field (t, "MemAvailable:");
        m.session = memoryOf ((int) getpid());
        return m;
    }
    juce::int64 memoryOf (int pid) { return field (readProc ("/proc/" + juce::String (pid) + "/status"), "VmRSS:"); }
    int performanceCores() { return juce::SystemStats::getNumPhysicalCpus(); }
    juce::String systemName() { return juce::SystemStats::getOperatingSystemName(); }
    DriveFacts driveOf (const juce::File& f)
    {
        DriveFacts d;
        auto there = f;
        while (! there.exists() && there != there.getParentDirectory()) there = there.getParentDirectory();
        struct stat s {};
        if (::stat (there.getFullPathName().toRawUTF8(), &s) == 0) d.device = juce::String ((juce::int64) s.st_dev);
        d.volume = "/"; d.format = "ext4";
        return d;
    }
#endif
}

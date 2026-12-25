#pragma once

/*  While one of these lives, the Mac does not go to sleep by itself: a download of 50 GB and a night's exam are of no use to
    a Mac that slept through them. The screen may still go dark, and closing a laptop's lid or choosing Sleep still does what
    it says. Any thread; as many as there is work, one hold on the system. (platform::keepAwakeForAudio is another thing: it
    keeps the app's timers on time and lets the Mac sleep.) */

namespace tonkori::llm
{
    class Awake
    {
    public:
        explicit Awake (const char* why);                            // shown by Activity Monitor and pmset, in English
        ~Awake();
        Awake (const Awake&) = delete;
        Awake& operator= (const Awake&) = delete;
        /** How many there are now. */
        static int count();
        /** Whether the system took it (macOS; elsewhere always false). */
        static bool isHeld();
    };
}

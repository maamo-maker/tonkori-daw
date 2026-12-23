#pragma once

#include <string>

namespace tonkori::platform
{
   #if defined (__APPLE__)
    /** Makes the Finder show a file's extension (clears "Hide extension"). */
    void showFileExtension (const std::string& path);

    /** Tells macOS this app does time-critical audio work: no App Nap, so its timers (meters,
        transport, the freeze watchdog) keep time while another app is in front. */
    void keepAwakeForAudio();

    /** The window's document: the proxy icon in the title bar (Command-click it for the path,
        drag it like the file) and the unsaved-changes dot in the close button. nativeView is the
        window's NSView (ComponentPeer::getNativeHandle()). */
    void setWindowDocument (void* nativeView, const std::string& path, bool edited);

    /** Brings another application's windows to the front (a plug-in's helper process, when its window is asked
        for). Tonkori is in front when it asks, so macOS lets it hand the front over on every version. */
    void activateApp (int pid);

    /** A helper (the plug-in scan, a plug-in in a process of its own) never shows in the Dock or the menu bar: its
        activation policy is set before the app finishes launching (JUCE calls initialise() before the run loop
        starts), so macOS never registers it as an app of its own. Process::setDockIconVisible changed the process
        type after the fact, and the Dock kept one Tonkori icon per helper (the owner counted three; Build 71).
        canShowWindows: a plug-in's window must still come to the front (accessory); the scan never shows one
        (prohibited). */
    void runAsHelper (bool canShowWindows);

    /** How many running processes of this app show in the Dock (activation policy "regular"): one. */
    int dockVisibleInstances();

    /** This process's activation policy: 0 regular (in the Dock), 1 accessory, 2 prohibited. */
    int activationPolicy();
   #else
    inline void showFileExtension (const std::string&) {}
    inline void keepAwakeForAudio() {}
    inline void setWindowDocument (void*, const std::string&, bool) {}
    inline void activateApp (int) {}
    inline void runAsHelper (bool) {}
    inline int dockVisibleInstances() { return -1; }
    inline int activationPolicy() { return -1; }
   #endif
}

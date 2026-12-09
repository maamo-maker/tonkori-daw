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
   #else
    inline void showFileExtension (const std::string&) {}
    inline void keepAwakeForAudio() {}
    inline void setWindowDocument (void*, const std::string&, bool) {}
   #endif
}

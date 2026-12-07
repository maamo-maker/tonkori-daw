#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

/*  Audio CD-R burning through macOS DiscRecording: disc-at-once (session-at-once), with the
    disc's pregaps, index points, ISRC, flags, media catalogue number (UPC/EAN) and CD-Text.
    The system's own burn panels choose the drive and speed (and offer a test burn) and show
    progress. Plain C++ here; the Objective-C++ side is CdBurner.mm (Apple only). */

namespace tonkori::cdburn
{
    struct TrackSpec
    {
        int first = 0;                    // INDEX 00 (pregap start) or INDEX 01, frames from the image start
        int start = 0;                    // INDEX 01
        int end = 0;                      // where the next track's pregap begins (or the lead-out)
        std::vector<int> indexes;         // INDEX 02 ... (absolute frames)
        std::string isrc;                 // 12 characters or empty
        bool pre = false, dcp = false, scms = false, fourChannel = false;
        std::array<std::string, 6> text;  // UTF-8: title, performer, songwriter, composer, arranger, message
    };

    struct DiscSpec
    {
        std::string imagePath;            // 16-bit little-endian stereo PCM, frame 0 = disc time 00:00:00
        long long dataOffset = 0;         // bytes before frame 0 (44 for Tonkori's CD WAV, 0 for IMAGE.DAT)
        std::string upc;                  // 13 digits or empty
        std::array<std::string, 6> text;
        bool cdText = true;
        std::vector<TrackSpec> tracks;
        std::string description;          // shown in the progress panel
        bool interactive = true;          // false: never open the system's panels (the test robot)
    };

   #if defined (__APPLE__)
    bool isAvailable();
    /** Shows the burn setup panel; on OK burns with a progress panel. done (ok, message) runs on the
        main thread when it ends (also when cancelled: ok = false, empty message). */
    void burn (const DiscSpec&, std::function<void (bool ok, const std::string& message)> done);
   #else
    inline bool isAvailable() { return false; }
    inline void burn (const DiscSpec&, std::function<void (bool, const std::string&)> done) { done (false, "Burning CDs needs macOS."); }
   #endif
}

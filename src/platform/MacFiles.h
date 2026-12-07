#pragma once

#include <string>

namespace tonkori::platform
{
   #if defined (__APPLE__)
    /** Makes the Finder show a file's extension (clears "Hide extension"). */
    void showFileExtension (const std::string& path);
   #else
    inline void showFileExtension (const std::string&) {}
   #endif
}

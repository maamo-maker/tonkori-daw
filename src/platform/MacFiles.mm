// Finder details for session files (macOS). Compiled with ARC.

#import <Foundation/Foundation.h>
#include "MacFiles.h"

namespace tonkori::platform
{
    void showFileExtension (const std::string& path)
    {
        @autoreleasepool
        {
            NSString* p = [NSString stringWithUTF8String:path.c_str()];
            if (p != nil)
                [[NSFileManager defaultManager] setAttributes:@{ NSFileExtensionHidden: @NO } ofItemAtPath:p error:nil];
        }
    }
}

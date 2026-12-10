// Finder and window details for session files (macOS). Compiled with ARC.

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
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

    void keepAwakeForAudio()
    {
        static id<NSObject> activity = nil;
        if (activity != nil) return;
        activity = [[NSProcessInfo processInfo] beginActivityWithOptions:(NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical)
                                                                  reason:@"Recording, playback and metering"];
    }

    void activateApp (int pid)
    {
        @autoreleasepool
        {
            NSRunningApplication* app = [NSRunningApplication runningApplicationWithProcessIdentifier:(pid_t) pid];
            if (app != nil) [app activateWithOptions:NSApplicationActivateAllWindows];
        }
    }

    void setWindowDocument (void* nativeView, const std::string& path, bool edited)
    {
        @autoreleasepool
        {
            NSView* view = (__bridge NSView*) nativeView;
            NSWindow* window = view != nil ? [view window] : nil;
            if (window == nil) return;
            NSString* p = [NSString stringWithUTF8String:path.c_str()];
            NSURL* url = (p != nil && [p length] > 0 && [[NSFileManager defaultManager] fileExistsAtPath:p]) ? [NSURL fileURLWithPath:p] : nil;
            if (! [[window representedURL] isEqual:url]) [window setRepresentedURL:url];
            if ([window isDocumentEdited] != (BOOL) edited) [window setDocumentEdited:(BOOL) edited];
        }
    }
}

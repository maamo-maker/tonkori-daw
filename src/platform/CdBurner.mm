// Audio CD-R burning through DiscRecording (macOS). Compiled with ARC (see CMakeLists.txt).

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <DiscRecording/DiscRecording.h>
#import <DiscRecordingUI/DiscRecordingUI.h>
#include <cstdio>
#include "CdBurner.h"

static constexpr long long kSectorBytes = 2352;

/** Serves one track from the image: its pregap (INDEX 00 to 01), then its audio. CD-DA is
    16-bit little-endian stereo, as the image already is. */
@interface TKCDTrackProducer : NSObject
{
@public
    std::string path;
    long long offset;
    int first, start, end;
    FILE* file;
    unsigned long long pregapDone, dataDone;
}
@end

@implementation TKCDTrackProducer

- (instancetype) init
{
    if ((self = [super init])) { offset = 0; first = start = end = 0; file = nullptr; pregapDone = dataDone = 0; }
    return self;
}

- (void) dealloc
{
    if (file != nullptr) fclose (file);
}

- (BOOL) prepareTrack:(DRTrack*)track forBurn:(DRBurn*)burn toMedia:(NSDictionary*)mediaInfo
{
    (void) track; (void) burn; (void) mediaInfo;
    if (file != nullptr) fclose (file);
    file = fopen (path.c_str(), "rb");
    pregapDone = dataDone = 0;
    return file != nullptr;
}

- (void) cleanupTrackAfterBurn:(DRTrack*)track
{
    (void) track;
    if (file != nullptr) { fclose (file); file = nullptr; }
}

- (uint64_t) estimateLengthOfTrack:(DRTrack*)track
{
    (void) track;
    return (uint64_t) (end - start);
}

- (uint32_t) readFrame:(int)fromFrame done:(unsigned long long*)done total:(unsigned long long)total into:(char*)buffer length:(uint32_t)length
{
    if (file == nullptr) return 0;
    const unsigned long long left = total - *done;
    const uint32_t n = (uint32_t) (left < length ? left : length);
    if (n == 0) return 0;
    fseeko (file, (off_t) (offset + (long long) fromFrame * kSectorBytes + (long long) *done), SEEK_SET);
    const size_t got = fread (buffer, 1, n, file);
    if (got < n) memset (buffer + got, 0, n - got);        // past the end of the file: silence
    *done += n;
    return n;
}

- (uint32_t) producePreGapForTrack:(DRTrack*)track intoBuffer:(char*)buffer length:(uint32_t)bufferLength
                         atAddress:(uint64_t)address blockSize:(uint32_t)blockSize ioFlags:(uint32_t*)flags
{
    (void) track; (void) address; (void) blockSize; (void) flags;
    return [self readFrame:first done:&pregapDone total:(unsigned long long) (start - first) * kSectorBytes into:buffer length:bufferLength];
}

- (uint32_t) produceDataForTrack:(DRTrack*)track intoBuffer:(char*)buffer length:(uint32_t)bufferLength
                       atAddress:(uint64_t)address blockSize:(uint32_t)blockSize ioFlags:(uint32_t*)flags
{
    (void) track; (void) address; (void) blockSize; (void) flags;
    return [self readFrame:start done:&dataDone total:(unsigned long long) (end - start) * kSectorBytes into:buffer length:bufferLength];
}

@end

/** Keeps a burn's objects alive until its progress panel finishes. */
@interface TKCDBurnContext : NSObject
@property (strong) NSArray* tracks;
@property (strong) DRBurn* burn;
@property (strong) DRBurnProgressPanel* panel;
@property (strong) id observer;
@end

@implementation TKCDBurnContext
@end

static NSMutableSet* activeBurns()
{
    static NSMutableSet* set = [NSMutableSet set];
    return set;
}

static NSString* ns (const std::string& s)
{
    return [NSString stringWithUTF8String:s.c_str()] ?: @"";
}

static NSDictionary* textDictionary (const std::array<std::string, 6>& text)
{
    NSArray* keys = @[ DRCDTextTitleKey, DRCDTextPerformerKey, DRCDTextSongwriterKey,
                       DRCDTextComposerKey, DRCDTextArrangerKey, DRCDTextSpecialMessageKey ];
    NSMutableDictionary* d = [NSMutableDictionary dictionary];
    for (NSUInteger f = 0; f < 6; ++f)
        if (! text[f].empty()) d[keys[f]] = ns (text[f]);
    return d;
}

namespace tonkori::cdburn
{
    bool isAvailable() { return true; }

    void burn (const DiscSpec& spec, std::function<void (bool ok, const std::string& message)> done)
    {
        @autoreleasepool
        {
            if (spec.tracks.empty()) { done (false, "The disc has no tracks."); return; }

            // With no burner the system's setup panel can't do anything: say so instead.
            if ([[DRDevice devices] count] == 0)
            {
                done (false, "No CD burner is connected. Connect one (an Apple USB SuperDrive works), "
                             "or export a DDP image for the pressing plant.");
                return;
            }
            if (! spec.interactive) { done (false, "Burning needs the system's burn panel (not opened in test mode)."); return; }

            NSMutableArray* tracks = [NSMutableArray array];
            for (const auto& t : spec.tracks)
            {
                TKCDTrackProducer* p = [[TKCDTrackProducer alloc] init];
                p->path = spec.imagePath;
                p->offset = spec.dataOffset;
                p->first = t.first;
                p->start = t.start;
                p->end = t.end;
                DRTrack* track = [[DRTrack alloc] initWithProducer:p];

                NSMutableDictionary* props = [NSMutableDictionary dictionary];
                props[DRTrackLengthKey] = [DRMSF msfWithFrames:(UInt32) (t.end - t.start)];
                props[DRBlockSizeKey] = @(kSectorBytes);
                props[DRBlockTypeKey] = @0;
                props[DRDataFormKey] = @0;
                props[DRSessionFormatKey] = @0;
                props[DRTrackModeKey] = @0;
                props[DRVerificationTypeKey] = DRVerificationTypeNone;
                props[DRPreGapLengthKey] = [DRMSF msfWithFrames:(UInt32) (t.start - t.first)];
                props[DRPreGapIsRequiredKey] = @YES;
                if (! t.indexes.empty())
                {
                    NSMutableArray* points = [NSMutableArray array];
                    for (int f : t.indexes) [points addObject:@(f - t.start)];
                    props[DRIndexPointsKey] = points;
                }
                if (t.isrc.size() == 12) props[DRTrackISRCKey] = [NSData dataWithBytes:t.isrc.data() length:12];
                if (t.pre) props[DRAudioPreEmphasisKey] = @YES;
                if (t.fourChannel) props[DRAudioFourChannelKey] = @YES;
                if (t.scms) props[DRSerialCopyManagementStateKey] = DRSCMSCopyrightProtectedOriginal;
                else if (t.dcp) props[DRSerialCopyManagementStateKey] = DRSCMSCopyrightFree;
                [track setProperties:props];
                [tracks addObject:track];
            }

            DRBurnSetupPanel* setup = [DRBurnSetupPanel setupPanel];
            [setup setDefaultButtonTitle:@"Burn"];
            [setup setCanSelectTestBurn:YES];
            [setup setCanSelectAppendableMedia:NO];
            if ([setup runSetupPanel] != NSModalResponseOK) { done (false, {}); return; }

            DRBurn* burn = [setup burnObject];
            NSMutableDictionary* bp = [[burn properties] mutableCopy];
            if (bp == nil) bp = [NSMutableDictionary dictionary];
            bp[DRBurnStrategyKey] = @[ DRBurnStrategyCDSAO ];       // disc-at-once: exact pregaps, CD-Text
            bp[DRBurnStrategyIsRequiredKey] = @YES;
            bp[DRBurnAppendableKey] = @NO;
            bp[DRBurnVerifyDiscKey] = @NO;                           // DiscRecording can't read audio back to compare
            if (spec.upc.size() == 13) bp[DRMediaCatalogNumberKey] = [NSData dataWithBytes:spec.upc.data() length:13];

            bool anyText = false;
            for (auto& s : spec.text) anyText = anyText || ! s.empty();
            for (auto& t : spec.tracks) for (auto& s : t.text) anyText = anyText || ! s.empty();
            if (spec.cdText && anyText)
            {
                NSMutableArray* dicts = [NSMutableArray array];
                [dicts addObject:textDictionary (spec.text)];
                for (auto& t : spec.tracks) [dicts addObject:textDictionary (t.text)];
                DRCDTextBlock* block = [DRCDTextBlock cdTextBlockWithLanguage:@"en" encoding:NSISOLatin1StringEncoding];
                [block setTrackDictionaries:dicts];
                bp[DRCDTextKey] = block;
            }
            [burn setProperties:bp];

            DRBurnProgressPanel* panel = [DRBurnProgressPanel progressPanel];
            TKCDBurnContext* ctx = [[TKCDBurnContext alloc] init];
            ctx.tracks = tracks;
            ctx.burn = burn;
            ctx.panel = panel;
            [activeBurns() addObject:ctx];

            const auto callback = done;
            __weak TKCDBurnContext* weakCtx = ctx;
            ctx.observer = [[NSNotificationCenter defaultCenter] addObserverForName:DRBurnProgressPanelDidFinishNotification
                                                                             object:panel
                                                                              queue:[NSOperationQueue mainQueue]
                                                                         usingBlock:^(NSNotification* note)
            {
                (void) note;
                TKCDBurnContext* c = weakCtx;
                if (c == nil) return;
                NSDictionary* status = [c.burn status];
                NSString* state = status[DRStatusStateKey];
                const bool ok = [state isEqualToString:DRStatusStateDone];
                std::string message;
                if (! ok)
                {
                    NSDictionary* err = status[DRErrorStatusKey];
                    NSString* text = err[DRErrorStatusErrorStringKey];
                    if (text != nil) message = text.UTF8String;
                    else if ([state isEqualToString:DRStatusStateFailed]) message = "The burn failed.";
                }
                [[NSNotificationCenter defaultCenter] removeObserver:c.observer];
                c.observer = nil;
                [activeBurns() removeObject:c];
                callback (ok, message);
            }];

            if (! spec.description.empty()) [panel setDescription:ns (spec.description)];
            [panel setVerboseProgressStatus:YES];
            [panel beginProgressPanelForBurn:burn layout:tracks];
        }
    }
}

// A PDF's text, page by page, with the system's own reader; and a page that is only a picture (a scan) read with the system's
// own text recognition. Both work on this Mac and send nothing anywhere. Apple's headers first (scripts/check-mac-traps.sh).
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <PDFKit/PDFKit.h>
#import <Vision/Vision.h>
#include "ReadPdf.h"

namespace tonkori::llm
{
    static std::string letters (NSString* s) { const char* c = s != nil ? [s UTF8String] : nullptr; return c != nullptr ? std::string (c) : std::string(); }

    /** What is written in the picture of a page, line by line, from the top. */
    static std::string recognise (PDFPage* page)
    {
        const NSRect box = [page boundsForBox: kPDFDisplayBoxCropBox];
        if (box.size.width < 1 || box.size.height < 1) return {};
        const double scale = std::min (3.0, 3200.0 / std::max (box.size.width, box.size.height));      // some 200 dots to the inch
        const size_t w = (size_t) (box.size.width * scale), h = (size_t) (box.size.height * scale);
        CGColorSpaceRef grey = CGColorSpaceCreateDeviceGray();
        CGContextRef c = CGBitmapContextCreate (nullptr, w, h, 8, 0, grey, (uint32_t) kCGImageAlphaNone);
        CGColorSpaceRelease (grey);
        if (c == nullptr) return {};
        CGContextSetGrayFillColor (c, 1.0, 1.0);
        CGContextFillRect (c, CGRectMake (0, 0, (CGFloat) w, (CGFloat) h));
        CGContextScaleCTM (c, scale, scale);
        CGContextTranslateCTM (c, -box.origin.x, -box.origin.y);
        [page drawWithBox: kPDFDisplayBoxCropBox toContext: c];
        CGImageRef image = CGBitmapContextCreateImage (c);
        CGContextRelease (c);
        if (image == nullptr) return {};
        std::string out;
        VNRecognizeTextRequest* ask = [[VNRecognizeTextRequest alloc] init];
        ask.recognitionLevel = VNRequestTextRecognitionLevelAccurate;
        ask.usesLanguageCorrection = YES;
        ask.recognitionLanguages = @[ @"en-US", @"fr-FR" ];
        VNImageRequestHandler* handler = [[VNImageRequestHandler alloc] initWithCGImage: image options: @{}];
        NSError* error = nil;
        if ([handler performRequests: @[ ask ] error: &error])
            for (VNRecognizedTextObservation* o in ask.results)
                if (VNRecognizedText* t = [[o topCandidates: 1] firstObject]) out += letters (t.string) + "\n";
        CGImageRelease (image);
        return out;
    }

    PdfText pdfText (const std::string& path, const std::function<bool (int page, int of)>& step)
    {
        PdfText out;
        @autoreleasepool
        {
            PDFDocument* d = [[PDFDocument alloc] initWithURL: [NSURL fileURLWithFileSystemRepresentation: path.c_str() isDirectory: NO relativeToURL: nil]];
            if (d == nil) { out.problem = "It is damaged, or not a PDF."; return out; }
            if (d.isLocked) { out.problem = "It is locked with a password. Open it in Preview, export it without one, and add that file."; return out; }
            if (id t = d.documentAttributes[PDFDocumentTitleAttribute]; [t isKindOfClass: [NSString class]]) out.title = letters (t);
            if (id a = d.documentAttributes[PDFDocumentAuthorAttribute]; [a isKindOfClass: [NSString class]]) out.author = letters (a);
            const int n = (int) d.pageCount;
            for (int i = 0; i < n; ++i)
            {
                @autoreleasepool
                {
                    if (step && ! step (i + 1, n)) { out.problem = "cancelled"; return out; }
                    PDFPage* page = [d pageAtIndex: (NSUInteger) i];
                    std::string t = letters (page.string);
                    size_t seen = 0;
                    for (char ch : t) if ((unsigned char) ch > ' ') ++seen;
                    bool picture = false;
                    if (seen < 12)                                   // a page number at most: a picture, or an empty page
                    {
                        const auto read = recognise (page);
                        if (! read.empty()) { t = read; picture = true; }
                    }
                    out.pages.push_back ({ t, picture });
                }
            }
        }
        return out;
    }
}

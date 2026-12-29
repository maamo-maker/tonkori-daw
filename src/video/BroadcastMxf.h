#pragma once

#include "../util/AudioPull.h"
#include "Video.h"

/*  Build 57: broadcast MXF video, the three the plan names.

    - IMX (SMPTE D-10, ST 356 and ST 386): MPEG-2 4:2:2P@ML intra at 50, 40 or 30 Mb/s, 720 x 608 (625/50, the
      576 lines of picture under 32 of vertical blanking) or 720 x 512 (525/59.94), interlaced, top field first, in
      FFmpeg's MXF D-10 mapping, with four channels of 24-bit audio (the mix on 1 and 2) as D-10 asks.
    - DNxHD 440 (Avid's 1080p at 59.94: 440x, 10-bit, CID 1235; or 440, 8-bit, CID 1238) in MXF OP1a, the mix as
      24-bit PCM.
    - AVC-Intra (H.264 High 10 Intra and High 4:2:2 Intra): read, through FFmpeg's H.264 decoder and MXF reader.
      Writing it needs an AVC-Intra encoder: FFmpeg's is x264 (GPL, which Tonkori does not ship) and Apple's
      VideoToolbox makes no 10-bit 4:2:2 H.264, so isAvailable says why and the export declines.

    The picture comes from the session's video (any file Tonkori reads), each output frame the source frame at its
    time, scaled to the format's frame (anamorphic for SD). */

namespace tonkori::video::broadcast
{
    enum class Format { imx50, imx40, imx30, dnxhd440x, dnxhd440, avcIntra100 };

    juce::String nameOf (Format);
    juce::StringArray names();                    // UI order = enum order
    /** Whether this build can write the format; when not, `why` says why. */
    bool isAvailable (Format, juce::String& why);

    struct Params
    {
        juce::File source;                        // any video Tonkori reads
        double videoStart = 0;                    // timeline seconds of the source's first frame
        double rangeStart = 0, rangeEnd = 0;      // timeline seconds to export
        juce::File audioWav;                      // the mix for exactly [rangeStart, rangeEnd] (none: silence)
        Format format = Format::imx50;
        bool ntsc = false;                        // IMX: 525/59.94 instead of 625/50
        juce::File output;                        // .mxf
        juce::String timecode;                    // start timecode, e.g. "10:00:00:00"
    };

    /** The frame rate and frame size the format writes. */
    void frameFormat (const Params&, int& width, int& height, int& rateNum, int& rateDen);

    bool exportMxf (const Params&, std::function<bool (double)> progress, juce::String& error);

    /** The mix as an MXF carries it, at 48 kHz, read forwards along with the picture (no channels: it cannot be read). */
    AudioPull mixAt48k (const juce::File& wav);
}

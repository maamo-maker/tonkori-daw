#pragma once

#include <JuceHeader.h>
#include "DsdCore.h"
#include "DsdDecoder.h"
#include "DsdWriter.h"

/*  Export to DSD (DSF or DSDIFF, DSD64 / 128 / 256), the Pyramix way: the session is edited and
    mixed at DXD (352.8 kHz), and only what was changed is modulated again.

    The mix is rendered to DXD first. A DSD clip keeps the file it was imported from (the clip's
    "tkDsdSource"); wherever the rendered mix is bit-identical to that clip's own DXD (nothing on
    the way: no gain, no fade, no plug-in, the faders at unity), the original DSD bits are copied
    into the export untouched. Everything else (crossfades, edits, processing, PCM sources) goes
    through the 7th-order modulator (DsdCore.h), which runs over the whole programme so it is
    already settled where it takes over. The comparison is done block by block (2048 DXD samples,
    5.8 ms), so an edited DSD programme keeps its original bits between the edits.

    An untouched DSD clip exported alone therefore comes back bit for bit. */

namespace tonkori::dsd
{
    /** One clip whose own DSD can be copied where the mix equals it. Positions in DXD samples. */
    struct NativeSource
    {
        juce::File dsd;            // the original .dsf / .dff
        juce::File dxd;            // the clip's DXD (what the session plays)
        juce::int64 mixStart = 0;  // where the clip starts, counted from the start of the exported range
        juce::int64 dxdStart = 0;  // the sample of the clip's DXD file that plays at mixStart
        juce::int64 length = 0;    // how long it plays
    };

    struct ExportOptions
    {
        Writer::Container container = Writer::Container::dsf;
        int multiple = 1;          // 1 DSD64, 2 DSD128, 4 DSD256
    };

    struct ExportResult
    {
        bool ok = false;
        juce::String error;
        juce::int64 nativeSamples = 0, modulatedSamples = 0;   // DXD samples (per channel) copied / modulated
        juce::int64 limitedSamples = 0;                        // DSD samples held to the modulator's +-0.75
        uint64_t bitsPerChannel = 0;
        int channels = 0;
        juce::String describe() const;
    };

    /** dxdMix: the mix as a WAV at 352.8 kHz (any word length). */
    ExportResult exportFromDxd (const juce::File& dxdMix, const std::vector<NativeSource>& natives, const juce::File& dest,
                                const ExportOptions& options, std::function<bool (double)> progress = {});

    inline juce::String multipleName (int m)    { return "DSD" + juce::String (64 * m); }

    /** The clip property that names a DSD clip's original file. */
    inline const juce::Identifier& dsdSourceProperty()  { static const juce::Identifier id ("tkDsdSource"); return id; }
}

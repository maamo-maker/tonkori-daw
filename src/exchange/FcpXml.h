#pragma once

#include "Timeline.h"

/*  Final Cut XML (File > Import > Final Cut XML..., File > Export > Final Cut XML...), both kinds:

    FCP 7 XML ("xmeml", version 5): what Premiere Pro, DaVinci Resolve, Pyramix and Final Cut Pro 7
    exchange. One XML track per track (and per layer where clips overlap without a crossfade); clips
    with their source in and out and their file (path URL, rate, channels); fades and crossfades as
    audio transitions (Cross Fade 0 dB for linear, +3 dB for equal power), with the edit point at
    the start of a crossfade; clip gain as the Audio Levels filter; a muted clip as a disabled one;
    markers; the sequence timecode. It counts in frames, as an EDL does: a clip off a frame boundary
    moves to the nearest one, and the report says so.

    FCPXML (version 1.10): current Final Cut Pro (and Resolve). Times are rational, so clips keep
    their exact sample positions. The clips are connected below a gap that spans the sequence, one
    lane per track (-1, -2...), with the track's name in each clip's note; clip gain and fades as
    the clip's volume adjustment; a muted clip as a disabled one; markers on the gap.

    Read: both, from Final Cut, Premiere, Resolve and others: audio clips (on tracks in FCP 7 XML;
    connected or in the primary storyline in FCPXML, also inside a clip), their files, in and out,
    transitions as fades and crossfades (any alignment), levels, disabled clips, markers, the
    sequence's frame rate and start timecode. Video, titles, compound and multicam clips are left
    out and counted. */

namespace tonkori::exchange::fcpxml
{
    struct WriteOptions
    {
        juce::String title;
        /** Channels and length (samples at the timeline rate) of a source, for the file entries. */
        std::function<std::pair<int, juce::int64> (const juce::File&)> fileInfo;
    };

    /** FCP 7 XML (xmeml version 5). */
    juce::String writeXmeml (const tl::Timeline&, const WriteOptions&, tl::Report&);

    /** FCPXML 1.10. */
    juce::String writeFcpxml (const tl::Timeline&, const WriteOptions&, tl::Report&);

    /** Either kind (by its root element), into `out` at `sampleRate`. */
    bool read (const juce::String& xml, int sampleRate, tl::Timeline& out, tl::Report&);

    /** "xmeml", "fcpxml" or empty. */
    juce::String kindOf (const juce::String& xml);
}

#pragma once

#include "Timeline.h"

/*  CMX 3600 edit decision lists (File > Import > CMX EDL..., File > Export > CMX EDL...), the
    text list picture editors and conform tools exchange (Pyramix, Media Composer, Resolve,
    Premiere, Final Cut, EdiLoad, Conformalizer).

    Written: one EDL audio channel per track (A, A2, A3...; a track whose clips overlap without a
    crossfade takes a channel per layer), events in record order; fades as dissolves from and to
    black (BL), crossfades as dissolves between the two clips; clip gain as Avid's "AUDIO LEVEL"
    note; each event's clip name and source file in the notes Avid and Resolve write ("FROM CLIP
    NAME", "TO CLIP NAME", "SOURCE FILE"), and the track names as "TRACK" notes. Reels are "AX"
    (a file, not a tape). Source timecode is the file's own (its BWF timestamp) plus the offset.

    An EDL counts in frames: a clip, fade or offset that isn't on a frame boundary moves to the
    nearest one, and the report says how many did and by how much. An EDL names no frame rate (its
    FCM line says only drop or non-drop), so the reader is given one.

    Read: CMX 3600 and its dialects (Avid's, Resolve's, Premiere's): cuts and dissolves on audio
    channels (A, B, A2, AA, A3..., AA/V, NONE with AUD lines), fades from and to black, the notes
    above. Video-only events are skipped. */

namespace tonkori::exchange::edl
{
    struct WriteOptions
    {
        juce::String title;
        /** A source's own timecode (its BWF timestamp) in samples at the timeline rate; none: 0. */
        std::function<juce::int64 (const juce::File&)> fileTimecode;
    };

    juce::String write (const tl::Timeline&, const WriteOptions&, tl::Report&);

    /** Reads an EDL's audio events into `out` at `sampleRate`, counting frames at `rateIndex`
        (made drop or non-drop as the EDL's FCM line says). Clip offsets are source timecodes
        (Clip::offsetIsSourceTimecode) until the media is found. */
    bool read (const juce::String& text, int sampleRate, int rateIndex, tl::Timeline& out, tl::Report&);

    /** Whether a text looks like an EDL (a TITLE or FCM line, or an event line). */
    bool looksLikeEdl (const juce::String& text);
}

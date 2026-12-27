#pragma once

#include "Timeline.h"

/*  AES31-3 Audio Decision Lists (File > Import > AES31 ADL..., File > Export > AES31 ADL...): the
    AES's sample-accurate project interchange, read by Pyramix, SADiE, Nuendo, Fairlight, Resolve
    and broadcast systems, with Broadcast WAV media beside it.

    Written: the VERSION, PROJECT, SYSTEM and SEQUENCE sections; a TRACKLIST with a list track per
    track channel ("Name" for mono, "Name.L"/"Name.R" for stereo, "Name.1"... for more); a
    SOURCE_INDEX entry per file (its URL, timestamp and length); and an EVENT_LIST entry per clip,
    with its source and destination channels, source in, destination in and out, its name as a NAME
    remark, its fades (LIN for linear, CURVE for the rest) and its gain. Crossfades are overlapping
    entries with their fades. Muted clips are left out (noted).

    Times are written in the AES31 time code character form hh?mm?ss?ff/ssss: clock time, whole
    frames at the session's nominal frame count (24, 25 or 30) and the samples into the frame, so
    every position is exact to the sample. The separators follow the frame count ('.' at 25, ':' at
    30, '|' at 24); the reader takes the frame count from SEQ_FRAME_RATE and ignores the separators.

    Read: ADLs from those systems: tracks (grouped back into stereo and multichannel tracks by their
    names), sources (URL, or by name), cut entries with their channels, fades, gain and NAME remarks,
    the sequence's rate and destination start. */

namespace tonkori::exchange::adl
{
    struct WriteOptions
    {
        juce::String title, creatorVersion;
        std::function<std::pair<int, juce::int64> (const juce::File&)> fileInfo;   // channels, length (samples at the list rate)
        std::function<juce::int64 (const juce::File&)> fileTimecode;                 // BWF timestamp (samples at the list rate)
    };

    juce::String write (const tl::Timeline&, const WriteOptions&, tl::Report&);

    /** Reads an ADL into `out` (at the ADL's own sample rate). */
    bool read (const juce::String& text, tl::Timeline& out, tl::Report&);

    bool looksLikeAdl (const juce::String& text);

    /** The time code character form of a sample count at a sample rate and nominal frame count. */
    juce::String tcf (juce::int64 samples, int sampleRate, int framesPerSecond);
    /** Its inverse; any separators. False if it isn't one. */
    bool parseTcf (const juce::String&, int sampleRate, int framesPerSecond, juce::int64& samples);
}

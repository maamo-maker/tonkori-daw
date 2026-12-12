#pragma once

#include <JuceHeader.h>

/*  MXF audio (lane C), through the static FFmpeg build the app already carries.

    Read: an MXF with sound and no picture (Media Composer's OP-Atom media, one channel per file;
    OP1a files from broadcast servers and recorders, a track per channel or several channels per
    track) becomes one WAV: every audio track in order, a channel each, at the MXF's word length
    (16 or 24-bit, or 32-bit float), its start timecode kept as the BWF timestamp. File > Import
    takes such a file as audio (it used to be refused as a video without a picture), and AAF import
    decodes MXF media an AAF links to.

    Written: OP-Atom, as Media Composer keeps media in Avid MediaFiles: one mono PCM file per channel
    at 48 kHz, 16 or 24-bit, with the start timecode at the session's frame rate. Each file's
    material and file package UMIDs are read back, for an AAF that links to it. FFmpeg's MXF muxer
    writes audio-only MXF only as OP-Atom (its OP1a needs a picture track first). */

namespace tonkori::exchange::mxf
{
    /** By its first bytes (an MXF partition key), whatever its name. */
    bool isMxf (const juce::File&);

    struct Info
    {
        bool opened = false;
        int audioStreams = 0, videoStreams = 0, channels = 0, rate = 0, bits = 0;
        bool isFloat = false;
        juce::int64 length = 0;                          // samples
        juce::String timecode, materialUmid, fileUmid, name, error;
    };
    Info probe (const juce::File&);

    /** An MXF with sound and no picture. */
    bool isAudioOnly (const juce::File&);

    /** Every audio stream into one WAV; the start timecode becomes the BWF timestamp, counted at `fps`
        (the MXF's timecode names no rate FFmpeg reports; the session's is the right guess). */
    juce::Result decodeToWav (const juce::File& mxf, const juce::File& wav, double fps,
                              const std::function<bool (double)>& progress = {});

    struct Written
    {
        juce::File file;
        juce::String materialUmid, fileUmid;             // "0x" + 64 hex digits, as FFmpeg reports them
        juce::int64 length = 0;
    };

    /** One channel of a 48 kHz WAV as an OP-Atom MXF (mono PCM, 16 or 24-bit), its start timecode
        `timecode` ("01:00:00:00", ';' before the frames for drop-frame) at fpsNum/fpsDen. */
    juce::Result writeOpAtom (const juce::File& wav, int channel, const juce::File& out, const juce::String& name,
                              const juce::String& timecode, int fpsNum, int fpsDen, int bits, Written&,
                              const std::function<bool (double)>& progress = {});
}

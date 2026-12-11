#pragma once

#include <JuceHeader.h>

/*  Audio files in and out beyond what the engine writes itself (brief 3.1).

    Export: the mix is rendered to a WAV (dithered to the word length when that is 16 or
    24-bit), then written into the chosen format here. Lossless formats carry those samples
    exactly; float formats carry the float values exactly.

      WAV / BWF      16, 24, 32-bit integer; 32 and 64-bit float; BWF (bext) description,
                     originator, date, time reference; RF64 past 4 GB
      AIFF, CAF      16, 24, 32-bit integer; 32 and 64-bit float
      FLAC, ALAC     16 or 24-bit (ALAC in .m4a)
      AAC            .m4a (Apple's encoder on the Mac); MP3 (LAME); Ogg Vorbis; Opus

    Import: what the engine cannot open itself but FFmpeg can (Opus, BW64, 64-bit float WAV,
    CAF and ALAC off the Mac, and so on) is converted once to a 32-bit float WAV at its own
    rate, keeping the BWF description and time reference. */

namespace tonkori::codec
{
    enum class Kind { wav, aiff, caf, flac, alac, aac, mp3, vorbis, opus };

    struct Format
    {
        Kind kind;
        juce::String name, extension;
        bool lossy;
        std::vector<int> resolutions;         // lossless: bits (16, 24, 32 integer; -32, -64 float)
        std::vector<int> bitRates;            // lossy: kb/s, the first is the default
        std::vector<int> rates;               // lossy: the sample rates it takes (empty: any rate)
    };

    const std::vector<Format>& formats();
    const Format& formatFor (Kind);
    juce::String resolutionName (int bits);

    /** Whether this build has the encoder (AAC, MP3 and Opus depend on how FFmpeg was built). */
    bool available (Kind);

    /** The sample rate a format will be written at, for a mix at `rate`. */
    int rateFor (Kind, int rate);

    struct Options
    {
        int bits = 24;                         // lossless (see Format::resolutions)
        int kbps = 0;                          // lossy; 0: the format's default
        juce::String title, description, originator { "Tonkori DAW" };
        juce::int64 timeReference = -1;        // BWF: samples since midnight of the first sample; -1: none
    };

    /** Writes `wavIn` (any rate and word length, already at the format's rate) as `out`.
        progress (0..1) returns false to stop; a stopped or failed write leaves no file. */
    juce::Result encode (const juce::File& wavIn, const juce::File& out, Kind, const Options&, std::function<bool (double)> progress = {});

    /** Files read through FFmpeg even where the engine could open them: MP3 and MPEG-4 audio, because
        FFmpeg honors the encoder's delay and padding (gapless), so they line up to the sample. */
    bool preferDecoding (const juce::File&);

    /** Whether FFmpeg finds an audio stream it can decode. */
    bool canDecode (const juce::File&);

    /** What a file says about itself, as a player would read it: its rate, channels, word length (0 for lossy),
        codec, length, and its tags (title, description, time_reference, comment, encoder ...). */
    struct Probe { bool opened = false; int rate = 0, channels = 0, bits = 0; juce::String codec; double seconds = 0; juce::StringPairArray tags; };
    Probe probe (const juce::File&);

    /** Converts any audio FFmpeg decodes into a 32-bit float WAV at its own rate, keeping the
        BWF description and time reference. progress as above. */
    juce::Result decodeToWav (const juce::File& in, const juce::File& wavOut, std::function<bool (double)> progress = {});
}

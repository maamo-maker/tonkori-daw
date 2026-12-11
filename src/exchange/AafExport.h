#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  AAF export (File > Export > AAF...), for Pro Tools, Media Composer, Pyramix, Nuendo, Resolve.

    Written as those applications write it (Edit Protocol): one top-level composition with a
    timecode track at the session's rate and start, and per audio track:
      - clips with their source offsets, fades and crossfades (Transitions with the curve type),
        clip gain and the clip gain line, muted clips (Media Composer's disabled-clip form, which
        plays silence anywhere the flag isn't understood);
      - track volume, pan and mute.
    Markers (name, length, colour) go in a marker track.

    Tracks are split into mono AAF tracks (".L"/".R", or ".A1"... for more channels), as Pro Tools
    does for interchange; stereo pairs are panned hard left and right with the session's balance
    and pan law in their levels. Clips that overlap without a matching crossfade go on extra
    tracks ("Name (2)"), since an AAF track can't overlap and Tonkori sums overlapping clips.

    Media: every channel a clip plays is written as a mono WAV at the export rate (bit-exact when
    the source is already at that rate; otherwise through the session's polyphase resampler, as
    32-bit float), either in a folder beside the AAF (linked) or inside the AAF (embedded).

    Media Composer (File > Export > AAF for Media Composer...): the same AAF, with every media channel
    written as an OP-Atom MXF file (mono PCM, 48 kHz, 16 or 24-bit) in "Avid MediaFiles/MXF/<name>"
    beside the AAF, where Media Composer finds media; each master and source mob has the MXF file's own
    material and file package UMID, so Media Composer links the clips to the files it indexes.

    OMF export (File > Export > OMF...) shares all of that up to the file itself, and writes OMF
    Interchange 2.0 as the OMF Toolkit 2.1 writes it: a composition with a timecode track and one
    sequence per mono track, source clips with their fade-in and fade-out (OMF's own clip fades),
    crossfades as dissolve transitions, clip gain and gain lines as a gain effect in a nested scope
    (as Media Composer writes them), and media as 24-bit WAV (embedded, or linked by path and
    name). OMF has no track volume, pan or mute, no markers and no clip mute: tracks come in at
    unity, muted clips are left out, and the report says what was dropped. */

namespace tonkori::exchange
{
    struct AafExportOptions
    {
        enum class Format { aaf, omf };
        Format format = Format::aaf;
        juce::File destination;                 // the .aaf (or .omf) file
        bool embedMedia = false;                // media inside the AAF instead of a folder beside it
        bool mediaComposer = false;             // AAF only: the media as OP-Atom MXF (48 kHz) in an "Avid MediaFiles/MXF"
                                                // folder beside the AAF, the AAF's mobs taken from the MXF files' own UMIDs
        int sampleRate = 48000;                 // composition and media rate
        int rateIndex = 0;                      // tonkori::tc rate for the timecode track
        double timecodeStartSeconds = 0;        // the session's start timecode (seconds)
        juce::String productVersion;            // "0.5.0 (build 24)"
    };

    struct AafExportReport
    {
        bool ok = false;
        juce::String error;
        int tracks = 0, aafTracks = 0, clips = 0, fades = 0, crossfades = 0, clipGains = 0, gainLines = 0;
        int mutedClips = 0, markers = 0, mediaFiles = 0, offline = 0;
        juce::int64 mediaBytes = 0, clippedSamples = 0;
        juce::String format = "AAF";
        juce::File mediaFolder;
        juce::StringArray notes;

        juce::String summary() const;
    };

    /** An MXF package UMID as FFmpeg reports it ("0x" + 64 hex digits) as the 32 bytes of an AAF MobID,
        as stored in an AAF (and as LibAAF reads them). False if it isn't one. */
    bool aafMobIdFromUmid (const juce::String& umid, std::array<uint8_t, 32>& out);

    /** Construct on the message thread (it copies what it needs from the session), then run()
        on any thread: it writes the media and the AAF. */
    class AafExporter
    {
    public:
        AafExporter (te::Edit&, const AafExportOptions&);
        ~AafExporter();

        bool run (const std::function<bool (double)>& progress = {});
        const AafExportReport& getReport() const { return report; }

        struct Snapshot;

    private:
        std::unique_ptr<Snapshot> snap;
        AafExportOptions options;
        AafExportReport report;
        juce::AudioFormatManager* formats = nullptr;
    };
}

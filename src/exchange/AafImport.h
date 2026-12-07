#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  AAF import (File > Import > AAF, File > New Session from AAF), read with LibAAF.

    From Pro Tools, Media Composer, Premiere, Resolve, Nuendo and others: every audio track and
    clip (position, source offset, length), clip gain and gain automation (as the clip gain line),
    clip mute, fades and crossfades with their curve types, track volume, pan and mute, markers,
    the composition's frame rate and start timecode, and the picture file when it is linked.

    Media: linked files are used where they are (or found by name in the AAF's folder and the
    folder chosen); embedded media are extracted to WAV beside the session. Clips whose media
    isn't found are still placed, offline, pointing at where it should be. Sources that a clip
    reads as several mono files (one per channel), or as one channel of a multichannel file, are
    written once as one interleaved file the clip can play. */

namespace tonkori::exchange
{
    struct AafOptions
    {
        juce::File mediaFolder;             // extracted and combined media go here
        juce::File searchFolder;            // also searched for linked media (default: the AAF's folder)
        bool takeTimecode = true;           // set the session's frame rate and start from the AAF
        te::TimePosition at;                // where the composition start lands in the session
    };

    struct AafReport
    {
        juce::String format = "AAF";
        bool ok = false;
        juce::String error;
        juce::String composition, producer;
        int tracks = 0, clips = 0, fades = 0, crossfades = 0, gainLines = 0, markers = 0, extracted = 0, combined = 0;
        int offline = 0;                    // clips placed without their media (it wasn't found)
        int rateIndex = -1;                 // tonkori::tc rate taken from the AAF
        double startSeconds = 0;            // the composition's start timecode (seconds)
        double sampleRate = 0;
        juce::File video;
        juce::StringArray missing, notes;

        juce::String summary() const;
    };

    /** In two steps, so the slow part can run under a progress window: prepare() reads the AAF,
        extracts embedded media and writes combined files (any thread); apply() adds the tracks,
        clips, markers and timecode to the session (message thread). */
    class AafImporter
    {
    public:
        AafImporter (const juce::File& aafFile, const AafOptions&);
        ~AafImporter();
        bool prepare (std::function<bool (double)> progress = {});
        AafReport apply (te::Edit&);
        const AafReport& getReport() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    /** Both steps at once. Adds the AAF's tracks after the session's existing tracks. Message thread. */
    AafReport importAaf (te::Edit&, const juce::File& aafFile, const AafOptions&, std::function<bool (double)> progress = {});

    /** Quick look without importing: composition name, tracks, clips, producer. */
    AafReport inspectAaf (const juce::File& aafFile);
}

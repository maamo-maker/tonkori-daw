#pragma once

#include "AafImport.h"

/*  OMF import (File > Import > OMF, File > New Session from OMF): OMF Interchange 2.x, from
    Pro Tools, Media Composer, Logic, Nuendo, Final Cut and others.

    Read: every audio track of the composition and its clips (position, source offset, length),
    fades (OMF's clip fades and the composition's default fade), crossfades and fades written as
    dissolve transitions, clip gain and gain lines (gain effects, also inside nested scopes, as
    Media Composer writes them), muted clips (Media Composer's selector form), track-level gain
    and pan effects, the composition's timecode. Stereo tracks exchanged as ".L"/".R" mono pairs
    are panned left and right.

    Media: embedded WAVE and AIFC media is extracted beside the session; linked media is found by
    its locators (Unix, Mac, Windows, DOS, URL, text) and by name in the OMF's folder and the folder
    chosen. One channel of a multichannel file is written out as the mono file the clip plays.
    Clips whose media isn't found are placed offline, pointing at where it should be.

    OMF 1.0 files are recognised and refused with a message (export them again as OMF 2.0). */

namespace tonkori::exchange
{
    class OmfImporter
    {
    public:
        OmfImporter (const juce::File& omfFile, const AafOptions&);
        ~OmfImporter();
        /** Reads the OMF, extracts and finds the media (any thread). */
        bool prepare (std::function<bool (double)> progress = {});
        /** Adds the tracks, clips and timecode to the session (message thread). */
        AafReport apply (te::Edit&);
        const AafReport& getReport() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    /** Both steps at once. Adds the OMF's tracks after the session's existing tracks. Message thread. */
    AafReport importOmf (te::Edit&, const juce::File& omfFile, const AafOptions&, std::function<bool (double)> progress = {});

    /** Quick look without importing: composition name, tracks, clips, producer, timecode. */
    AafReport inspectOmf (const juce::File& omfFile);
}

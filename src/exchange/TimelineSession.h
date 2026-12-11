#pragma once

#include "Timeline.h"

namespace te = tracktion;

/*  A session to a timeline (for export) and a timeline into a session (for import), shared by the
    CMX EDL, Final Cut XML and AES31 ADL formats.

    Export: snapshot() copies what the lists can carry on the message thread (audio tracks, their
    clips in samples at the export rate, fades, clip gain and mute, track level, pan and mute,
    markers, the timecode). collectMedia() then copies the sources the clips play into a folder
    beside the list, as Broadcast WAV at the export rate: a WAV already at that rate is copied as
    it is, byte for byte (its BWF timestamp kept); anything else is converted once.

    Import: Importer::prepare() finds each clip's media (any thread): where the list says, else by
    name in the list's folder, its sub-folders and the folder chosen; MXF media is decoded to WAV;
    a clip that plays some channels of a file gets a file of those channels. apply() adds the
    tracks, clips, fades and markers to the session (message thread), after its existing tracks.
    Clips whose media isn't found are still placed, offline, and play once the file is there. */

namespace tonkori::exchange::tl
{
    /** The session as a timeline at `sampleRate` (message thread). What no list carries
        (MIDI clips, stretched clips, clip pan) is counted in the report's notes. */
    Timeline snapshot (te::Edit&, int sampleRate, juce::PropertiesFile* props, Report&);

    struct MediaOptions
    {
        enum class Mode { copy, refer };
        Mode mode = Mode::copy;              // copy: into `folder`; refer: the session's files where they are
        juce::File folder;                   // "<list name> Media", beside the list
        bool wavOnly = false;                // refer, but convert what isn't WAV (AES31 media is Broadcast WAV)
    };

    /** Writes or finds every clip's media for export and points the clips at it (any thread).
        progress (0..1) returns false to stop; a stopped copy leaves no partial files. */
    bool collectMedia (Timeline&, const MediaOptions&, Report&, const std::function<bool (double)>& progress = {});

    /** The BWF timestamp (samples since midnight) of a file at `rate`, or 0 when it has none. */
    juce::int64 fileTimecodeSamples (const juce::File&, int rate);

    struct ImportOptions
    {
        juce::File mediaFolder;              // derived media (channel subsets, decoded MXF) goes here
        juce::File listFile;                 // the list: its folder is searched for media
        juce::File searchFolder;             // also searched (the folder chosen)
        bool takeTimecode = true;            // the session takes the list's frame rate and start
        double sessionStartSeconds = 0;      // the session's own start, when it keeps it
    };

    class Importer
    {
    public:
        Importer (Timeline, const ImportOptions&);
        ~Importer();

        /** Finds and prepares the media (any thread). */
        bool prepare (const std::function<bool (double)>& progress = {});

        /** Adds tracks, clips, fades and markers after the session's tracks (message thread). */
        Report apply (te::Edit&);

        const Report& getReport() const { return report; }
        const Timeline& getTimeline() const { return timeline; }
        Report& getReportForWriting() { return report; }

    private:
        Timeline timeline;
        ImportOptions options;
        Report report;
        bool prepared = false;
    };
}

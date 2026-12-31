#pragma once

#include <JuceHeader.h>
#include "Motion.h"
#include "../model/Timecode.h"
#include "SpectralColour.h"
#include "../model/SourceDest.h"
#include "../model/TrackHeights.h"
#include "../model/Routing.h"
#include <optional>

namespace te = tracktion;

namespace tonkori::ui
{
    class LoudnessHub;
    class MeterHub;

    enum class TimeFormat { barsBeats, timecode, minSec, samples };
    enum class Tool       { smart, range, grab, trim, fade, split, scrub };      // keys 1–7 (Cubase-style; 7 Pro Tools' Scrubber)
    enum class EditMode   { slip, grid, shuffle, spot };                  // Pro Tools edit modes

    // Each tool on its first letter as well as 1-7 (the owner, 13 Dec): S R G T F C A. The split tool is Cut and the scrub
    // tool Audition, so no two share a letter; the enum keeps its old names so saved settings still load.
    inline juce::StringArray toolNames()     { return { "Smart", "Range", "Grab", "Trim", "Fade", "Cut", "Audition" }; }
    inline juce::String toolLetters()        { return "SRGTFCA"; }
    inline juce::StringArray editModeNames() { return { "Slip", "Grid", "Shuffle", "Spot" }; }

    struct GridDivision { const char* name; double beats; };
    inline const std::vector<GridDivision>& gridDivisions()
    {
        static const std::vector<GridDivision> g {
            { "1 bar", -1.0 }, { "1/2", 2.0 }, { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/16", 0.25 }, { "1/32", 0.125 }, { "1/64", 0.0625 } };
        return g;
    }

    inline juce::StringArray fpsNames() { return { "23.976", "24", "25", "29.97 DF", "30" }; }
    inline double fpsValue (int i)      { static const double v[] = { 24000.0 / 1001.0, 24.0, 25.0, 30000.0 / 1001.0, 30.0 }; return v[juce::jlimit (0, 4, i)]; }

    //==============================================================================
    /** Shared view model for the Edit window: zoom/scroll, tools, grid, time display,
        range selection and the insert marker. Components listen for changes. */
    class ViewState : public juce::ChangeBroadcaster
    {
    public:
        ViewState (te::Edit& e, te::SelectionManager& sm) : edit (e), selection (sm) {}

        std::shared_ptr<int> lifetime = std::make_shared<int> (0);
        te::Edit& edit;
        te::SelectionManager& selection;

        /** The note editor's figures, while it is open (NoteFigures.h); the Inspector shows them when notes are chosen there. */
        std::function<class NoteFigures*()> noteFigures;
        /** How far the search for a clip's layers is, 0 to 1; under 0 when there is none. */
        std::function<double (te::EditItemID)> layersLooking;

        /** For callbacks that run later (menus, background jobs): expired once this view, and
            the session it shows, are gone. */
        std::weak_ptr<int> alive() const { return lifetime; }

        // Build 63: the playhead as drawn this display frame (the glide of the transport's position, ui/Motion.h);
        // below 0 when the transport is stopped
        double drawnPlayhead = -1.0;
        te::TimePosition playheadForDrawing() const
        {
            auto& t = edit.getTransport();
            return (t.isPlaying() || t.isRecording()) && drawnPlayhead >= 0.0 ? te::TimePosition::fromSeconds (drawnPlayhead) : t.getPosition();
        }

        // Horizontal view
        double viewStart = 0.0;            // seconds at the left edge of the arrangement
        double pixelsPerSecond = 60.0;
        int scrollY = 0;

        // Tools and modes
        Tool tool = Tool::smart;
        EditMode mode = EditMode::slip;
        int gridIndex = 4;                 // 1/16
        bool triplet = false;
        bool whole = true;
        bool freeHeld = false;             // Cmd held while dragging: free of the grid until it is let go
        bool follow = true;
        bool followPaused = false;         // a manual zoom or scroll while playing: until Play or Follow again

        // Time display
        TimeFormat timeFormat = TimeFormat::barsBeats;
        TimeFormat secondaryFormat = TimeFormat::timecode;
        int fpsIndex = 4;                  // 30 fps

        // Selection
        std::optional<te::TimeRange> timeSelection;
        juce::Array<te::EditItemID> rangeTracks;
        te::TimePosition insertMarker;
        bool loopPicked = false;           // the loop was clicked (loopChosen: and is still what is selected)
        bool trackFocus = false;           // a track header or mixer strip was clicked last: Cmd-D duplicates tracks (as in Live)

        // Panels
        bool showInspector = true;
        bool showMixer = false;
        bool consoleView = false;   // Window > Classic Console: long strips with EQ and dynamics modules
        /** The tracks the session had when it was opened. The console gives its modules to a track the mixer shows for
            the first time only if it was added after that: opening a session never changes it (run 177: a session
            reopened with modules added at the head of tracks that had none when it was saved). Switching the console
            on still gives every track its modules. */
        juce::Array<te::EditItemID> tracksAsOpened;
        bool showTempo = true;      // tempo / metre strip under the ruler
        bool showCd = false;        // CD strip (PQ code) under it

        // Picture (one video per session, drawn as a track above the audio)
        struct VideoTrack
        {
            bool present = false;
            double start = 0, length = 0, fps = 25, aspect = 16.0 / 9.0;
            juce::String name;
            std::function<juce::Image (double sourceSeconds)> thumbAt;   // empty image while decoding
            std::function<void (double newStart)> setStart;
            std::function<void()> openWindow, remove, spot;
        } video;

        LoudnessHub* loudness = nullptr;
        MeterHub* meters = nullptr;
        spectral::Mode waveMode = spectral::Mode::trackColour;   // View > Waveform Colours
        spectral::Cache* spectralCache = nullptr;
        struct SimilarHit { te::EditItemID track; te::TimeRange range; double score = 0; };
        std::vector<SimilarHit> similarHits;                     // Clip > Find Similar Sound
        int currentSimilar = -1;
        tonkori::srcdest::Points srcDest;                        // Edit > Source-Destination    // pro meter ballistics (owned by the main window)     // master loudness measurement (owned by the main window)

        // Commands the canvas can trigger (wired by the main window)
        std::function<void (te::AudioClipBase&, te::AudioClipBase&)> onOpenCrossfade;
        /** Runs a menu command by its name (the names in the menu bar), e.g. "Crossfade Editor...". */
        std::function<void (const juce::String& commandName)> runCommand;
        /** Ask Claude about this: a track, a clip or a plug-in (whichever is given), from its right-click menu. */
        std::function<void (te::Track*, te::Clip*, te::Plugin*)> askClaude;
        std::function<void (const juce::String& message)> say;             // a line on the status bar

        /** Warp actions on an audio clip (the clip menu's): 61 follow session tempo, 62 markers at transients,
            63 quantize to grid, 65 clear, 66 quantize halfway. Set by the arrange view. */
        std::function<void (te::AudioClipBase&, int action)> warpAction;
        /** Double-click on an audio clip: its own gain and warp, in the Inspector (wired by the main window). */
        std::function<void (te::AudioClipBase&)> showClipInInspector;

        /** Opens the MIDI editor on a clip: 0 piano roll, 1 drums, 2 score. */
        std::function<void (te::MidiClip&, int view)> openMidiEditor;

        /** Adds an app command to a right-click menu, with its shortcut and on/off state. */
        std::function<void (juce::PopupMenu&, const juce::String& commandName)> addCommandItem;

        void addCommands (juce::PopupMenu& m, std::initializer_list<const char*> names) const
        {
            for (auto* n : names)
            {
                if (addCommandItem) addCommandItem (m, n);
                else m.addItem (n, [this, name = juce::String (n)] { if (runCommand) runCommand (name); });
            }
        }

        juce::PopupMenu commandMenu (std::initializer_list<const char*> names) const
        {
            juce::PopupMenu m;
            addCommands (m, names);
            return m;
        }
        /** ARA editors (Melodyne, VocAlign, SpectraLayers, RX) available for clips, and opening one. */
        std::function<juce::Array<juce::PluginDescription>()> araEditors;
        std::function<void (te::AudioClipBase&, const juce::PluginDescription&)> editWithARA;
        std::function<void (te::AudioClipBase&)> openSpectral;                      // the Spectral Editor on this clip
        std::function<void (te::AudioClipBase&)> stopARA;
        /** Opens the plug-in search and inserts the choice on this track. */
        std::function<void (te::Track&)> insertPluginOn;

        void changed() { whole = true; sendChangeMessage(); }
        /** Something about the clips being dragged changed, which the arrangement has redrawn itself: the rest (the Inspector's
            numbers, the menus) follows. */
        void clipsChanged() { sendChangeMessage(); }
        bool takeWhole() { return std::exchange (whole, false); }          // the arrangement's: is all of it to be drawn again?

        //==============================================================================
        float timeToX (te::TimePosition t) const        { return (float) ((t.inSeconds() - viewStart) * pixelsPerSecond); }
        float durationToWidth (te::TimeDuration d) const { return (float) (d.inSeconds() * pixelsPerSecond); }
        te::TimePosition xToTime (double x) const        { return te::TimePosition::fromSeconds (juce::jmax (0.0, viewStart + x / pixelsPerSecond)); }

        /** Build 63: a zoom from a command or a menu, eased (the moment under the anchor stays put); the arrangement
            steps it each display frame. Wheel and pinch zooms stay immediate, under your hand. */
        void easeZoom (double newPps, double anchorX)
        {
            newPps = juce::jlimit (0.5, 20000.0, newPps);
            userMovedView();
            ease.zoom (pixelsPerSecond, newPps, anchorX, viewStart);
            stepEase (0.0);
        }

        /** Build 63: Follow's page turn, eased. */
        void easeScrollTo (double start)
        {
            ease.scrollTo (viewStart, juce::jmax (0.0, start));
            stepEase (0.0);
        }

        /** One frame of an eased zoom or page turn; true while it moves. */
        bool stepEase (double dt)
        {
            if (! ease.active()) return false;
            ease.step (dt, pixelsPerSecond, viewStart);
            changed();
            return true;
        }

        motion::ViewEase ease;

        void setZoom (double newPps, double anchorX)
        {
            newPps = juce::jlimit (0.5, 20000.0, newPps);
            const double anchorTime = viewStart + anchorX / pixelsPerSecond;
            pixelsPerSecond = newPps;
            viewStart = juce::jmax (0.0, anchorTime - anchorX / pixelsPerSecond);
            userMovedView();
            changed();
        }

        /** A zoom or scroll by hand: while the session plays or records, the view stays where it
            was put (follow pauses) until Play is pressed again or Follow is clicked. */
        void userMovedView()
        {
            ease = motion::ViewEase();          // a hand on the view stops any easing
            auto& t = edit.getTransport();
            if (follow && (t.isPlaying() || t.isRecording())) followPaused = true;
        }

        bool isFollowing() const { return follow && ! followPaused; }

        //==============================================================================
        /** On the grid, or with Cmd held the other way round: free of it in Grid, on it in Slip. */
        bool isSnapping() const     { return mode == EditMode::grid ? ! freeHeld : mode == EditMode::slip && freeHeld; }

        te::BeatDuration gridBeats (te::TimePosition at) const
        {
            auto& d = gridDivisions()[(size_t) juce::jlimit (0, (int) gridDivisions().size() - 1, gridIndex)];
            double beats = d.beats;
            if (beats < 0) beats = (double) edit.tempoSequence.getTimeSigAt (at).numerator;
            if (triplet) beats *= 2.0 / 3.0;
            return te::BeatDuration::fromBeats (beats);
        }

        /** The playhead sent to a time by a click of the mouse. Not during a recording: the engine stops a recording whose
            playhead is moved, so a stray click on the ruler or on empty space ended the take. */
        void locate (te::TimePosition t)
        {
            auto& transport = edit.getTransport();
            if (! transport.isRecording()) transport.setPosition (t);
        }

        /** The loop was clicked, and what is in it is still what is selected: the arrow keys move it. */
        bool loopChosen() const
        {
            if (! loopPicked || ! timeSelection) return false;
            const auto l = edit.getTransport().getLoopRange();
            return std::abs ((l.getStart() - timeSelection->getStart()).inSeconds()) < 1.0e-6 && std::abs ((l.getEnd() - timeSelection->getEnd()).inSeconds()) < 1.0e-6;
        }

        /** The cursor put where something chosen begins (a clip clicked on its bar, a time selection), so Play, Record, Paste
            and Split start there. What is playing plays on. */
        void cursorTo (te::TimePosition t)
        {
            insertMarker = t;
            if (! edit.getTransport().isPlaying()) locate (t);
        }

        te::TimePosition snap (te::TimePosition t, bool force = false) const
        {
            if (! (force || isSnapping())) return t;
            auto& ts = edit.tempoSequence;
            const auto beat = ts.toBeats (t).inBeats();
            const auto g = gridBeats (t).inBeats();
            return ts.toTime (te::BeatPosition::fromBeats (std::round (beat / g) * g));
        }

        //==============================================================================
        double sampleRate() const
        {
            auto sr = edit.engine.getDeviceManager().getSampleRate();
            return sr > 0 ? sr : 48000.0;
        }

        juce::String format (te::TimePosition t, TimeFormat f) const
        {
            const double s = t.inSeconds();
            switch (f)
            {
                case TimeFormat::barsBeats:
                {
                    auto bb = edit.tempoSequence.toBarsAndBeats (t);
                    const int tick = juce::roundToInt (bb.getFractionalBeats().inBeats() * 960.0) % 960;
                    return juce::String (bb.bars + 1) + "." + juce::String (bb.getWholeBeats() + 1) + "." + juce::String (tick).paddedLeft ('0', 3);
                }
                case TimeFormat::timecode:
                    return tonkori::tc::format (edit, t);
                case TimeFormat::minSec:
                {
                    const auto ms = (juce::int64) std::llround (s * 1000.0);
                    return juce::String::formatted ("%d:%02d.%03d", (int) (ms / 60000), (int) ((ms / 1000) % 60), (int) (ms % 1000));
                }
                case TimeFormat::samples:
                    return juce::String ((juce::int64) std::llround (s * sampleRate()));
            }
            return {};
        }

        juce::String format (te::TimePosition t) const     { return format (t, timeFormat); }

        juce::String formatDuration (te::TimeDuration d) const
        {
            switch (timeFormat)
            {
                case TimeFormat::samples:   return juce::String ((juce::int64) std::llround (d.inSeconds() * sampleRate())) + " smp";
                case TimeFormat::barsBeats:
                {
                    auto& ts = edit.tempoSequence;
                    const auto beats = ts.toBeats (te::TimePosition() + d).inBeats();
                    const int num = edit.tempoSequence.getTimeSigAt (te::TimePosition()).numerator;
                    const int whole = (int) std::floor (beats + 1e-9);
                    const int tick = juce::roundToInt ((beats - whole) * 960.0) % 960;
                    return juce::String (whole / num) + "." + juce::String (whole % num) + "." + juce::String (tick).paddedLeft ('0', 3);
                }
                default:                    return juce::String (d.inSeconds() * 1000.0, 3) + " ms";
            }
        }

        /** Parses a position typed in any format: "5.2.480" (bars.beats.ticks), "00:01:02:12"
            (timecode), "1:02.345" (min:sec), "123456" or "123456 smp" (samples), "1.5 s", "250 ms". */
        std::optional<te::TimePosition> parse (juce::String text) const
        {
            text = text.trim().toLowerCase();
            if (text.isEmpty()) return {};

            if (text.endsWith ("ms"))   return te::TimePosition::fromSeconds (text.dropLastCharacters (2).getDoubleValue() / 1000.0);
            if (text.endsWith ("smp"))  return te::TimePosition::fromSeconds (text.dropLastCharacters (3).getDoubleValue() / sampleRate());
            if (text.endsWith ("s") && ! text.containsChar (':'))
                return te::TimePosition::fromSeconds (text.dropLastCharacters (1).getDoubleValue());

            auto colons = juce::StringArray::fromTokens (text, ":;", "");
            if (colons.size() == 4)
                if (auto t = tonkori::tc::parseToSession (edit, text)) return *t;
            if (colons.size() == 2)
                return te::TimePosition::fromSeconds (colons[0].getIntValue() * 60.0 + colons[1].getDoubleValue());

            auto dots = juce::StringArray::fromTokens (text, ".", "");
            if (dots.size() == 3 || (dots.size() == 2 && timeFormat == TimeFormat::barsBeats))
            {
                const int bar = juce::jmax (1, dots[0].getIntValue());
                const int beat = juce::jmax (1, dots[1].getIntValue());
                const int tick = dots.size() == 3 ? dots[2].getIntValue() : 0;
                const int num = edit.tempoSequence.getTimeSigAt (te::TimePosition()).numerator;
                const double beats = (bar - 1) * num + (beat - 1) + tick / 960.0;
                return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beats));
            }

            if (timeFormat == TimeFormat::samples)
                return te::TimePosition::fromSeconds (text.getDoubleValue() / sampleRate());

            return te::TimePosition::fromSeconds (text.getDoubleValue());
        }

        /** Durations: same syntax; a bare number means milliseconds unless in samples/bars mode. */
        std::optional<te::TimeDuration> parseDuration (juce::String text) const
        {
            text = text.trim().toLowerCase();
            if (text.isEmpty()) return {};

            if (timeFormat == TimeFormat::barsBeats && text.containsChar ('.') && ! text.endsWith ("s"))
            {
                auto dots = juce::StringArray::fromTokens (text, ".", "");
                const int num = edit.tempoSequence.getTimeSigAt (te::TimePosition()).numerator;
                const double beats = dots[0].getIntValue() * num + dots[1].getIntValue() + dots[2].getIntValue() / 960.0;
                return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beats)) - te::TimePosition();
            }

            const bool unitless = text.containsOnly ("0123456789.-");
            if (unitless)
            {
                if (timeFormat == TimeFormat::samples) return te::TimeDuration::fromSeconds (text.getDoubleValue() / sampleRate());
                return te::TimeDuration::fromSeconds (text.getDoubleValue() / 1000.0);
            }

            // a timecode typed as a length counts frames, without the session's start timecode
            if (juce::StringArray::fromTokens (text, ":;", "").size() == 4)
            {
                const auto& r = tonkori::tc::rateOf (edit);
                if (auto f = tonkori::tc::parse (text, r)) return te::TimeDuration::fromSeconds (tonkori::tc::secondsFromFrames (*f, r));
                return {};
            }
            if (auto p = parse (text))
                return *p - te::TimePosition();
            return {};
        }

        /** Fade lengths read best in ms (samples when the display is in samples). */
        juce::String formatFadeLength (te::TimeDuration d) const
        {
            if (timeFormat == TimeFormat::samples) return juce::String ((juce::int64) std::llround (d.inSeconds() * sampleRate())) + " smp";
            return juce::String (d.inSeconds() * 1000.0, 2) + " ms";
        }

        /** Bare numbers are milliseconds; also accepts "s", "ms", "smp", and bars.beats.ticks. */
        std::optional<te::TimeDuration> parseFadeLength (juce::String text) const
        {
            text = text.trim().toLowerCase();
            if (text.isEmpty()) return {};
            if (text.containsOnly ("0123456789.") && text.indexOfChar ('.') == text.lastIndexOfChar ('.'))
                return te::TimeDuration::fromSeconds (text.getDoubleValue() / 1000.0);
            return parseDuration (text);
        }

        //==============================================================================
        int getTrackHeight (const te::Track& t) const
        {
            return tonkori::heights::get (t);       // blue ladder: 22 collapsed, 33 compact, 86 default
        }

        void setTrackHeight (te::Track& t, int h)
        {
            tonkori::heights::set (t, h);
            changed();
        }
    };

    /** A track shown as a bus, or as the track it is (model/Routing.h), in one step of Undo. A bus has no record button, so
        it is disarmed as it becomes one. */
    inline void showAs (ViewState& vs, te::AudioTrack& t, bool asBus)
    {
        t.edit.getUndoManager().beginNewTransaction (asBus ? "Show as a Bus" : "Show as a Track");
        if (asBus)
            for (auto* in : t.edit.getEditInputDevices().getDevicesForTargetTrack (t)) in->setRecordingEnabled (t.itemID, false);
        routing::showAsBus (t, asBus);
        vs.changed();
    }
}

#pragma once

#include <JuceHeader.h>
#include "sync/SyncController.h"
#include "engine/Dither.h"

// Tracktion example helpers (GPL): plugin windows and device dialogs.
#include "Utilities.h"
#include "PluginWindow.h"

#include "EngineProfile.h"
#include "TaskRunner.h"
#include "StatusBar.h"
#include "dsd/DsdDecoder.h"
#include "model/ClipFades.h"
#include "ui/Theme.h"
#include "ui/Splash.h"
#include "ui/MenuKeys.h"
#include "ui/Themes.h"
#include "ui/ViewState.h"
#include "ui/FloatingWindow.h"
#include "ui/SessionNotesPad.h"
#include "ui/TransportPanel.h"
#include "ui/TotalMixPanel.h"
#include "ui/ListenMode.h"
#include "ui/SkinLight.h"
#include "ui/SpaceCapture.h"
#include "engine/ClockWatch.h"
#include "ui/Toolbar.h"
#include "ui/ArrangeView.h"
#include "ui/Inspector.h"
#include "ui/Mixer.h"
#include "ui/FadeEditor.h"
#include "ui/CrossfadeEditor.h"
#include "ui/KeyProfiles.h"
#include "ui/SettingsWindow.h"
#include "ui/PluginMenu.h"
#include "hw/KompleteKontrol.h"
#include "plugins/PluginUI.h"
#include "plugins/BundledPlugins.h"
#include "midi/ConvertToMidi.h"
#include "midi/MidiEditor.h"
#include "ui/ProMeters.h"
#include "engine/BackgroundRecorder.h"
#include "rec/Recorders.h"
#include "rec/FieldRecorderExpand.h"
#include "dsd/DsdExport.h"
#include "dsd/DsdSession.h"
#include "ui/RecordersWindow.h"
#include "ui/TranscriptPanel.h"
#include "ui/ImmersiveMonitorSection.h"
#include "ui/LoudnessMeter.h"
#include "ui/VideoView.h"
#include "ui/VideoTracksPanel.h"
#include "video/BroadcastMxf.h"
#include "ui/ImmersiveLoadTest.h"
#include "ui/PerformancePanel.h"
#include "ui/BenchmarkPanel.h"
#include "PluginScanner.h"
#include "exchange/Mxf.h"
#include "model/GainLine.h"
#include "music/SameClip.h"
#include "music/PadLauncher.h"
#include "shared/SharedProject.h"
#include "spectral/SpectralEdit.h"
#include "engine/Audition.h"
#include "model/Takes.h"
#include "model/TakeAbsorber.h"
#include "model/TrackOrder.h"
#include "model/TrackOps.h"
#include "model/Duplicate.h"
#include "model/SavePoint.h"
#include "model/TrackSafe.h"
#include "model/SoloModes.h"
#include "model/LinkGroups.h"
#include "model/Scrub.h"
#include "engine/LinkSync.h"
#include "model/ContentBrowser.h"
#include "model/WindowConfigs.h"
#include "model/AutoModes.h"
#include "model/BatchRename.h"
#include "model/StemPoly.h"
#include "engine/LiveMeasure.h"
#include "engine/Power.h"
#include "ui/PowerPanel.h"
#include "ui/AssistantPanel.h"
#include "ai/AiDawTools.h"
#include "engine/MixAnalysis.h"
#include "engine/MasterAssistant.h"
#include "ui/Console.h"
#include "model/ClipEnvelopes.h"
#include "model/Silence.h"
#include "engine/AudioCodec.h"
#include "model/Timecode.h"
#include "model/Templates.h"
#include "model/InstrumentNames.h"
#include "model/Overwrite.h"
#include "model/Crossfade.h"
#include "model/Stretch.h"
#include "model/Routing.h"
#include "model/Automation.h"
#include "model/SessionFiles.h"
#include "help/UserManual.h"
#include "video/Video.h"
#include "ui/CdWindow.h"
#include "engine/CdImage.h"
#include "platform/CdBurner.h"
#include "platform/MacFiles.h"
#include "ui/ProgressJob.h"
#include "testing/RobotOptions.h"
#include "engine/VirtualAudioDevice.h"
#include "model/SplitChannels.h"
#include "safety/Safety.h"

using namespace tracktion::literals;

class MainComponent;
class Robot;
namespace tonkori::testing { std::unique_ptr<RobotBase> makeRobot (MainComponent&); }
namespace tonkori::ui { class LlmExamPanel; class NotesDock; }
namespace tonkori::notes { class NotePreview; }
namespace tonkori::layers { class Finder; }
namespace tonkori::stems { enum class Quality; }

namespace tonkori
{
    /** Shows a file in the Finder (nothing while the robot tester runs). */
    inline void reveal (const juce::File& f) { if (! testing::robotActive()) f.revealToUser(); }
}

//==============================================================================
/** Commands, keyed to Ableton Live 12's default Mac shortcuts (Live manual ch. 42).
    Tools use Cubase's number keys, edit modes Opt+1–4; see docs/SHORTCUTS.md. */
namespace Cmd
{
    enum : juce::CommandID
    {
        // File
        newSet = 0x2000, openSet, save, saveAs, exportAudio, importAudio, settings, pluginList, fullScreen,
        importVideo, exportStems, exportVideo, removeVideo, videoWindow, shortcutSettings, latencySettings, loudnessWindow, liveLoudness, markerList,
        heal, trimStartToCursor, trimEndToCursor, trimToSelection, crossfadeEditor,
        clipGainUp, clipGainDown, toggleGainLines, clearGainLine, resetStretch,
        toggleLanes, promoteToMain, insertBus,
        addMarker, prevMarker, nextMarker, preRollToggle, postRollToggle, countInToggle, insertMarkerToEnd, stopOnly,
        // Edit
        undo, redo, cut, copy, paste, duplicate, deleteSel, selectAll, clearSelection, rename, batchRename, commitTrack,
        splitClip, insertSilence, deleteTime, createFades, deleteFades, reverseClip,
        nudgeLeft, nudgeRight, deactivate, fadeEditor, toggleClipFades, toggleAutoFade, spotClip,
        // Tools / modes / grid
        toolSmart, toolRange, toolGrab, toolTrim, toolFade, toolSplit, toolScrub,
        shuttleBack4, shuttleBack1, shuttleBackQuarter, shuttleStop, shuttleFwdQuarter, shuttleFwd1, shuttleFwd4, backAndPlay,
        modeSlip, modeGrid, modeShuffle, modeSpot,
        gridNarrow, gridWiden, gridTriplet, snapToggle,
        // Loop / view
        loopSelection, selectLoopContents, setLoopStart, setLoopEnd, punch,
        zoomIn, zoomOut, fitWidth, zoomToSelection, zoomBack, follow, toggleMixer, toggleInspector,
        // Tracks
        insertAudioTrack, insertMidiTrack, armSelected, soloSelected,
        toggleTrack1, toggleTrack2, toggleTrack3, toggleTrack4,
        toggleTrack5, toggleTrack6, toggleTrack7, toggleTrack8,
        // Transport
        playStop, continuePlay, record, insertMarkerToStart, insertMarkerToPlayhead,
        metronome, engineOnOff,
        // Plug-ins and tracks (build 5)
        pluginSearch, pluginScanNew, pluginRescanAll, pluginRetryFailed, insertInstrumentTrack, goToStart,
        meterBridge, findSimilar, nextSimilar, prevSimilar, clearSimilar,
        sdSrcIn, sdSrcOut, sdDstIn, sdDstOut, sdOverwrite, sdInsert, sdClear, sdTakeLayout,
        bgRecToggle, bgRecSettings, capture10, capture30, capture60, capture300, quickPunch, recLock, recordLock, soloLatching, soloExclusive, soloMomentary, soloAfl, soloPfl, soloListenOutput, takeNote, takeLog,
        // build 9
        melodyToMidi, harmonyToMidi, drumsToMidi, midiMuteSource, nextTransient, prevTransient, separateStems, openPianoRoll, openDrumEditor, openScore,
        folderTracks, newBasicFolder, newRoutingFolder, newLinkGroup, suspendGroups, groupsWindow, newVca, groupClips, ungroupClips, saveClipGroup, beatDetective, takeAutoSnapshot, recallAutoSnapshot, deleteAutoSnapshot, exportMulti, abletonLink, computeSpotPositions, processWithPlugin, revertUnprocessed, contentBrowser, playAsMpe, referenceStrip, referenceAB, insertLibraryItem, clipListWindow, replaceClip, saveTrackPreset, recallTrackPreset, saveMixerPreset, recallMixerPreset, pinTracks, pinAndReplace, unpinAll, hideTracks, showAllTracks, trackList, automationRead, automationWrite, autoModeRead, autoModeTouch, autoModeLatch, autoModeWrite, autoModeTrim, showVolumeAutomation,
        // File menu (pro DAW set)
        revertToSaved, closeSession, saveCopy, saveCopyWithMedia, saveTemplate, importMidi, importTracks,
        exportClips, exportMidi, exportMarkers, exportClipList, missingPlugins, sessionInfo, revealSession,
        showTempoTrack, gridDim, gridStandard, gridBright, gridOpacity25, gridOpacity50, gridOpacity75, gridOpacity100,
        // CD mastering and delivery
        showCdStrip, cdWindow, exportDdp, exportCdWav, importDdp, verifyDdp, burnCd,
        importAaf, newFromAaf, exportAaf,
        // Timecode sync
        syncSettings,
        // OMF exchange
        importOmf, newFromOmf, exportOmf,
        // floating windows
        transportWindow, dockMixer,
        // live locate and nudge
        playFromStart, nudgeByGrid, nudgeBySample, nudgeBy1ms, nudgeBy10ms, nudgeBy100ms, nudgeByFrame, nudgeByBar,
        // RME TotalMix FX
        totalMixWindow,
        // the Space reverb's room capture
        captureSpace,
        // the screen rests while you listen
        listenMode,
        // reading: text size
        textLarger, textSmaller,
        // a dropped clip replaces what it lands on
        overwriteOnDrop,
        // power: freeze, buffer modes, the Power window
        freezeTrack, bufferTracking, bufferMixing, powerWindow,
        // AI: the Assistant window (its mode is Off until chosen there)
        assistantWindow,
        // clips: cut at the silences
        removeSilence,
        // automation goes with its clip when the clip moves or is copied
        automationFollowsClips,
        // a track whose lanes are folded shows its first lane over its clips
        envelopesOnClips,
        // the mixer as long strips, each with EQ and dynamics modules
        classicConsole,
        // build 49: group tracks, consolidate, convert a whole track
        groupTracks, ungroupTracks, foldGroup, consolidate,
        // Live: Capture MIDI, Insert MIDI Clip
        captureMidi, insertMidiClip, quantiseMidi,
        // lane D: the Actions list, macros, scripts and extensions; and the edit functions that were only in right-click
        // menus. At the end, so no command's number moves (keys are saved by number)
        actionsList, recordMacro, scriptConsole, scriptsFolder, reloadExtensions, extensionsFolder, copyExampleExtension,
        clipMuteToggle, timePitchOffline, restoreOriginalAudio, followSessionTempo, warpOnAttacks, quantiseWarpGrid, quantiseWarpHalf, clearWarp,
        muteSelectedTracks, selectTrackClips, soloSafeToggle, muteSafeToggle, recordSafeToggle, trackComment, duplicateTracks
    };
}

namespace tonkori::script { class Scripting; class CommandNumbers; struct ActionInfo; }
namespace Cmd
{
    // The smoothness pass (Branch 1): numbered on their own, from 0x6000
    enum : juce::CommandID { performanceWindow = 0x6000, usersManual = 0x6001, plugInsBooklet = 0x6002 };
    // Recording and DSD (lane B): numbered on their own, so commands added to the list above never collide with them
    enum : juce::CommandID
    {
        showRecorders = 0x5800, runRecorders, exportDsd, fieldExpand, fieldExpandByNumber, fieldMatches, fieldFolder
    };

    // Interchange (lane C): numbered on their own, so commands added to the list above never collide with them
    enum : juce::CommandID
    {
        importEdl = 0x5900, importFcpXml, importAdl, exportEdl, exportXmeml, exportFcpxml, exportAdl, exportAafMediaComposer, exportMixMxf
    };
    // MIDI learn and MIDI clock out (lane D, Build 52): numbered on their own, as lane B's are
    enum : juce::CommandID
    {
        midiLearnWindow = 0x5a00, midiLearnOnOff, midiClockOut
    };
    // Speech-to-Text (Build 52, lane B)
    enum : juce::CommandID { transcribeClips = 0x5810, separateByWord, transcriptWindow, findInTranscripts, transcriptLane };
    // Window configurations (Build 52): Recall 1 to 10, Store 1 to 10
    enum : juce::CommandID { windowConfigRecall1 = 0x5b00, windowConfigStore1 = 0x5b10 };
    // Tonkori Immersive (Build 53; MainImmersive.inc): Make Bed in each of the eight presets from immMakeBed0
    enum : juce::CommandID { immMakeObject = 0x5c00, immRemove, immMonitor, immMakeBed0 = 0x5c10 };
    // Tonkori Immersive, phase 9 in the session (Build 55; MainImmersiveAmbi.inc)
    enum : juce::CommandID { immMakeAmbi = 0x5c20, importBFormat, exportBFormat };
    // Tonkori Immersive stems (lane D, Build 55; 0x5c00 is Build 53's, 0x5d00 Build 56's control surfaces)
    enum : juce::CommandID { exportImmersiveStems = 0x5e00 };
    // Tonkori Immersive, phase 4 (Build 54; MainImmersivePanner.inc): the panner
    enum : juce::CommandID { immPanner = 0x5c30 };
    enum : juce::CommandID { convertToAmbi = 0x5c40, factoryChain };              // Build 57, main line: Convert to Ambisonics; Add Factory Chain                              // Build 57, main line: File > Convert to Ambisonics

    // MusicXML (Build 52, lane C): numbered in lane C's block
    enum : juce::CommandID { importMusicXml = 0x5980, exportMusicXml };
    // Build 56: control surfaces (HUI, Mackie Control)
    enum : juce::CommandID
    {
        controlSurfaces = 0x5d00      // (0x5b00 is Build 52's window configurations)
    };
    // Video (Build 57)
    enum : juce::CommandID
    {
        videoTracksWindow = 0x5820, videoUniverse, videoMonitor, newVideoTrack, addVideoClip, splitVideoClip, exportBroadcastMxf
    };

    // Music tools (Build 61, lane C)
    enum : juce::CommandID { launcherWindow = 0x59A0, sketchPad, printScorePdf };
    // Shared projects, spectral editing, one kind of track: numbered from 0x6300
    enum : juce::CommandID { sharedProject = 0x6300, spectralEditor, clipNotes, routingSheet, splitChannelsPair, splitChannelsMono, clipLayers, layersToTracks, removeLayers };
    // Tonkori Immersive phase 6 (Build 54, lane B): the monitor section
    enum : juce::CommandID { immersiveMonitorSection = 0x5830 };

    // ADM BW64 (Tonkori Immersive phase 7, lane C): numbered in lane C's block
    enum : juce::CommandID { importAdm = 0x5990, exportAdm };
    // The owner's fixes of 13 Dec (main line): Collapse All Tracks; the automation items in the right-click menus
    enum : juce::CommandID { collapseAllTracks = 0x5f00, trackAutomationOnOff, clearTrackAutomation };

    // Trademarks (main line): Tonkori DAW > About Tonkori DAW (0x5f00 is the owner's fixes of 13 December)
    enum : juce::CommandID { aboutTonkori = 0x5f40 };

    // Claude where you work (branch 1, item 9, Phase 3): Window > Ask Claude..., about what is selected
    enum : juce::CommandID { askClaude = 0x6010, talkToClaude = 0x6011 };

    // Tonkori LLM (MainLlm.inc): numbered in 0x6020 to 0x602F
    enum : juce::CommandID { llmCheckThisMac = 0x6020, llmSettings = 0x6021, licences = 0x6022, llmWindow = 0x6023, llmLibrary = 0x6024, llmNotebook = 0x6025, llmExam = 0x6026, llmUpgrades = 0x6027 };

    // The mixer (Build 67, branch 2; MainDesk.inc): numbered in 0x6100 to 0x61FF
    enum : juce::CommandID
    {
        deskFoldTracks = 0x6100, deskFoldBuses, deskFoldOutputs, deskWideStrips, deskFoldInserts, deskFoldSends, deskRmsPlus3,
        deskPanLinear = 0x6110, deskPanMinus3, deskPanMinus4point5, deskPanMinus6,
        deskOvers1 = 0x6120                                   // to deskOvers1 + 9: an over from 1 to 10 samples
    };

    // The transport's one rule (editing feel): numbered in 0x6200 to 0x621F
    enum : juce::CommandID { loopOnOff = 0x6200, playSelection, trackAbove, trackBelow, extendLeft, extendRight, extendUp, extendDown,
                             loopLonger, loopShorter, loopDouble, loopHalve, sessionNotes };
}
namespace tonkori::midictl { class MidiLearn; }
namespace tonkori::surfaces { class Manager; struct Config; }

//==============================================================================
/** Example plugin-window behaviour plus the job runner Tracktion needs for renders. */
class TonkoriUIBehaviour : public ExtendedUIBehaviour
{
public:
    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
    {
        tonkori::runJobWithProgressWindow (job);
    }

    /** The session open in the window. The engine asks for it to know which tracks a MIDI keyboard plays (the notes
        it passes on to the editor's step input), and whose controller mappings an incoming control change moves. */
    std::function<te::Edit*()> focusedEdit;
    te::Edit* getCurrentlyFocusedEdit() override  { return focusedEdit ? focusedEdit() : nullptr; }
    te::Edit* getLastFocusedEdit() override       { return getCurrentlyFocusedEdit(); }

    std::unique_ptr<juce::Component> createPluginWindow (te::PluginWindowState& pws) override
    {
        if (auto* ws = dynamic_cast<te::Plugin::WindowState*> (&pws))
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&ws->plugin); ext != nullptr && ext->getAudioPluginInstance() == nullptr)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Plug-in not loaded",
                    ext->getName() + " could not be opened on this Mac.\n" + ext->getLoadError()
                    + "\nIts settings are kept in the session; it plays through bypassed.");
                return {};
            }
        auto window = ExtendedUIBehaviour::createPluginWindow (pws);
        // the arrows, Home, End, Return and Esc are no longer the menu bar's own keys (ui/MenuKeys.h): a plug-in's window
        // runs their commands itself while the keyboard is with Tonkori's part of it, and leaves them to the plug-in otherwise
        if (window != nullptr) window->addKeyListener (&tonkori::keys::PluginWindowKeys::instance());
        return window;
    }
};

//==============================================================================
class MainComponent : public juce::Component,
                      public juce::ApplicationCommandTarget,
                      public juce::MenuBarModel,
                      public tonkori::ui::SettingsHost,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

    void saveCurrentEdit();
    /** Imports files (Finder drop or launch arguments) at a time/track, one track per file when stacking. */
    void importFiles (const juce::StringArray&, std::optional<te::TimePosition> at = {}, te::AudioTrack* track = nullptr);
    juce::ApplicationCommandManager& getCommandManager() { return commandManager; }
    te::Edit* getEditForTesting() const { return edit.get(); }
    /** Opens a session (from the Finder or the command line). */
    void openSessionFile (const juce::File& f) { loadEdit (f); }
    void flashStatus (const juce::String& s) { statusBar.flashMessage (s); }

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    /** A command in the menu bar; its key becomes the menu bar's own only when held with Command (see the .cpp). */
    void addMenuCommand (juce::PopupMenu&, juce::CommandID);
    static bool shortcutIsMenuSafe (const juce::KeyPress&);
    void menuItemSelected (int, int) override {}

    // SettingsHost
    te::Engine& getEngine() override                      { return engine; }
    te::Edit* getEdit() override                          { return edit.get(); }
    juce::ApplicationCommandManager& getCommands() override { return commandManager; }
    tonkori::keys::Profile getKeyProfile() override       { return keyProfile; }
    void setKeyProfile (tonkori::keys::Profile p) override { applyKeyProfile (p, true); }
    void saveKeyMappings() override;
    void resetKeyMappings() override;
    double getPreRoll() override                          { return preRollSeconds; }
    void setPreRoll (double s) override                   { preRollSeconds = s; saveTransportPrefs(); }
    double getPostRoll() override                         { return postRollSeconds; }
    void setPostRoll (double s) override                  { postRollSeconds = s; saveTransportPrefs(); }
    double getVideoOffsetMs() override;
    void setVideoOffsetMs (double) override;

private:
    tonkori::ui::LookAndFeel lookAndFeel;
    std::unique_ptr<tonkori::ui::themes::Watcher> themeWatcher;
    void setTheme (const juce::String& choice) override;
    juce::String getTheme() override;
    void themeChanged();
    int getTextSizeStep() override;
    void setTextSizeStep (int) override;
    int getZoomStep() override;
    void setZoomStep (int) override;
    int getMaterialStep() override;
    void setMaterialStep (int) override;
    int getReliefStep() override;
    void setReliefStep (int) override;
    int getMotionStep() override;                                                   // Build 63: Smooth or Reduced motion
    void setMotionStep (int) override;
    juce::File getLibraryFolder() override;
    void chooseLibraryFolder (std::function<void()> then) override;
    std::shared_ptr<tonkori::llm::Service> getLlm() override;  // Tonkori LLM, one for the whole app (MainLlm.inc)
    std::shared_ptr<tonkori::llm::LibraryKeeper> getLibrary() override;     // its library (MainLlm.inc)
    void showLlmCheck() override;
    tonkori::ui::LlmUpgradesPage::Host getUpgradesHost() override;
    std::shared_ptr<tonkori::llm::Upgrades> getUpgrades();     // newer models (MainLlm.inc)
    tonkori::ui::LlmExamPanel* showExam();                     // Help > Tonkori LLM > Run the Exam
    void setUnplugged (bool) override;                         // the switch, everywhere at once (MainLlm.inc)
    /** Opens a web page in the browser, through the gate; Unplugged says why it does not. */
    void browse (const juce::String& address);
    int getMpeMode (const juce::String& input) override;
    void setMpeMode (const juce::String& input, int) override;
    void applyMpeInputs();                                     // Build 52: Settings > MIDI on every MIDI input
    bool transportWasPlaying = false;                          // to send MPE configuration when the transport starts
    void applyReadingPrefs();               // text size, zoom and material, from the preferences
    void rebuildInterface();                // after a text size change: every panel made again at the new size
    te::Engine engine { ProjectInfo::projectName, std::make_unique<TonkoriUIBehaviour>(),
                        std::make_unique<tonkori::EngineBehaviour>() };
    te::SelectionManager selectionManager { engine };
    std::unique_ptr<te::Edit> edit;
    std::unique_ptr<tonkori::BestResampling> bestResampling;      // every audio clip of the session on the best sinc
    std::unique_ptr<te::EditInsertPoint> insertPoint;
    juce::ApplicationCommandManager commandManager;
    tonkori::ui::Tooltips tooltips;

    // The Edit window (rebuilt per session)
    std::unique_ptr<tonkori::ui::ViewState> view;
    std::unique_ptr<tonkori::ui::Toolbar> toolbar;
    std::unique_ptr<tonkori::ui::ArrangeView> arrange;
    std::unique_ptr<tonkori::ui::Inspector> inspector;
    std::unique_ptr<tonkori::ui::Mixer> mixer;
    StatusBar statusBar { engine };

    // Live transport model: Space plays from the insert marker and returns to it on stop;
    // Shift+Space continues from where playback stopped.
    te::TimePosition stopPosition;
    te::TimePosition lastPlayed;                            // where the playhead was at the timer's last look
    bool wasPlayingAtLastTick = false, stoppedHere = false;
    std::optional<std::pair<double, double>> previousView;

    std::shared_ptr<juce::FileChooser> chooser;
    std::optional<juce::File> pendingOpen;                      // a session asked for while a job ran (loadEdit)

    // Shortcuts
    tonkori::keys::Profile keyProfile = tonkori::keys::Profile::ableton;
    void applyKeyProfile (tonkori::keys::Profile, bool loadUserChanges);
    juce::PropertiesFile& props() { return engine.getPropertyStorage().getPropertiesFile(); }

    // Transport extras
    double preRollSeconds = 2.0, postRollSeconds = 1.0;
    bool preRollOn = false, postRollOn = false;
    std::optional<te::TimePosition> stopAt;
    std::map<te::EditItemID, juce::Array<te::EditItemID>> clipsBeforeRecording;
    void saveTransportPrefs();
    void timerCallback() override;
    void beginRecordingSnapshot();
    void absorbNewRecordings();

    // Windows
    struct ToolWindow : public juce::DocumentWindow
    {
        ToolWindow (const juce::String& name, juce::Component* content, bool resizable, juce::KeyListener* shortcuts = nullptr)
            : juce::DocumentWindow (name, tonkori::ui::colours::panel, juce::DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content, true);
            setResizable (resizable, false);
            centreWithSize (getWidth(), getHeight());
            if (shortcuts != nullptr) addKeyListener (shortcuts);     // transport and edit keys work from every window
        }
        void closeButtonPressed() override { setVisible (false); }
    };
    std::unique_ptr<ToolWindow> settingsWindow, loudnessWindow, videoWindow, markerWindow, powerWindow;
    // Help > Tonkori Immersive Load Test (Build 53, lane B; MainSoak.inc)
    std::unique_ptr<ToolWindow> immersiveLoadTestWindow;
    tonkori::ui::ImmersiveLoadTest* immersiveLoadTest = nullptr;      // owned by immersiveLoadTestWindow
    void showImmersiveLoadTest();
    void newStressSession();                                          // Help > New Stress Session (MainStress.inc)
    std::unique_ptr<ToolWindow> performanceWindow;                    // Window > Performance (MainStress.inc)
    void showPerformanceWindow();
    std::unique_ptr<ToolWindow> benchmarkWindow;                      // Help > Benchmark (MainStress.inc)
    void showBenchmark();
    void closeImmersiveLoadTest();
    std::unique_ptr<tonkori::power::FreezeGuard> freezeGuard;
    void freezeSelectedTracks();
    void setFrozen (te::AudioTrack&, bool);
    void setBufferMode (bool mixing);
    void showPowerWindow();
    void showAssistantWindow();
    /** Opens the Assistant, ready for a question about `about` (named as the tools number it), the cursor in its box. */
    void talkToClaude (bool fromKey, bool keyDown);                 // Window > Talk to Claude (Option Space, held)
    void askClaudeAbout (const juce::String& about);
    /** What is selected, named for Claude: a clip, else the time selection, else a track; empty if nothing is. */
    juce::String aboutSelection();
    /** Clip > Remove Silence: asks for the settings, then cuts the selected audio clips at their silences. */
    void removeSilence();
    void runRemoveSilence (const tonkori::silence::Options&);
    /** Whether the engine opens this file itself (otherwise import converts it through FFmpeg). */
    bool readableHere (const juce::File&);
    /** Dropped files, each on a track of its own named for the instrument in its file name; the rest are asked for. */
    void dropAsTracks (const juce::StringArray& paths, te::TimePosition at);
    void askTrackNames (juce::Array<te::AudioTrack*>);
    /** A track nothing has happened to yet (no clips, no plug-ins, a default name). */
    bool isUntouched (te::AudioTrack&);
    bool importingAsOneStep = false;
    /** Renders the loop (if on) or the whole session through the master and measures it. False: error says why. */
    bool measureMix (tonkori::mix::Figures&, juce::String& what, juce::String& error);
    std::vector<tonkori::ai::Tool> assistantTools();
    /** The mix written into the Exports folder with no dialog (the Assistant's export_mix): never over a file that is there. */
    juce::File exportMixNow (te::TimeRange, juce::String name, tonkori::codec::Kind, int bits, juce::String& error, tonkori::loudness::Result* measured = nullptr);
    /** The mastering Assistant (Local): the chain last proposed for the master, and carrying it out (one undo step,
        then measured again and the limiter trimmed to the target). */
    tonkori::master::Proposal masterProposal;
    juce::String applyMasterProposal();
    bool setProcessorSettings (te::Plugin&, const tonkori::master::Step&);
    std::unique_ptr<ToolWindow> assistantWindow;
    struct LlmSession;
    struct LlmTalker;
    std::shared_ptr<tonkori::llm::Service> llmService;      // Tonkori LLM: made the first time it is asked for
    std::unique_ptr<LlmSession> llmSession;
    std::unique_ptr<LlmTalker> llmTalker;                   // answering beside the benchmark
    std::unique_ptr<ToolWindow> llmCheckWindow, licencesWindow, llmMainWindow, libraryPageWindow, examWindow;
    std::shared_ptr<tonkori::llm::Upgrades> upgrades;
    std::shared_ptr<tonkori::llm::Service> searchService;   // its small search model, beside the one that answers
    std::shared_ptr<tonkori::llm::LibraryKeeper> libraryKeeper;
    void showLlmWindow();
    void showLibraryPage (const tonkori::llm::Source&);     // a source of the Assistant's, beside it
    void showAiSettings (int page);                         // Settings > AI, on Models, Library, Notebook or Upgrades
    void showLicences();
    void lookForNewerModels();
    void showAiSettings();
    void closeLlm();
    void startLlmTalker();
    void stopLlmTalker();
    tonkori::ui::BenchmarkPanel::Host::Llm llmTalkerNow() const;
    tonkori::ai::Transport assistantTransport;             // a robot's scripted Claude; empty: HTTPS
    std::function<juce::String()> assistantKey;            // a robot's; empty: the keychain
    bool monitoringInInterface() const;

    // CD mastering: the CD / DDP window, DDP, WAV + cue, CD-R (MainCd.inc)
    std::unique_ptr<ToolWindow> cdWindow;
    tonkori::ui::CdWindowContent* cdContent = nullptr;
    void showCdWindow (int track = -1);
    void showCdStrip (bool show);
    bool checkCdLayout (const juce::String& action, tonkori::cdlayout::Mapped&);
    bool renderCdImage (const tonkori::cdlayout::Mapped&, const juce::File& wav, tonkori::dither::Shape, juce::String& error);
    tonkori::dither::Shape cdDitherShape();
    void exportDdp();
    void exportCdWav();
    void importDdp();
    void importAaf (bool asNewSession, bool omf = false); // MainExchange.inc (AAF and OMF)
    void importAafFile (const juce::File& file, bool asNewSession);
    void showSyncSettings();                              // MainSync.inc
    juce::String syncStatusText() const;
    void exportAaf (bool omf = false);                    // MainExchange.inc (AAF and OMF)
    void exportAafFile (const juce::File& file, bool embed, int sampleRate, bool omf = false, bool mediaComposer = false);
    // Interchange (lane C, MainInterchange.inc): CMX EDL, Final Cut XML, AES31 ADL, MXF and the AAF for Media Composer
    enum class ListFormat { edl, xmeml, fcpxml, adl };
    void importList (ListFormat);
    void importListFile (const juce::File&);
    void exportList (ListFormat);
    void exportListFile (const juce::File&, ListFormat, bool copyMedia);
    void exportAafForMediaComposer();
    void exportMixMxf();
    void exportMixMxfTo (const juce::File& folder, const juce::String& name);
    void verifyDdp();
    void burnCd();
    std::unique_ptr<tonkori::midiedit::MidiEditorWindow> midiEditorWindow;
    std::unique_ptr<tonkori::midiedit::ClipDock> clipDock;          // the editor docked under the arrangement (Live's clip view)
    int clipDockHeight = 340;
    bool clipDockLarge = false;
    bool midiEditorDocked();
    tonkori::midiedit::MidiEditor* currentMidiEditor();
    bool midiEditorShowing();
    void closeMidiEditor();
    void dockMidiEditor (bool docked);
    void openMidiEditor (te::MidiClip&, int view);
    void connectMidiEditor (tonkori::midiedit::EditorState&);
    std::unique_ptr<tonkori::plugins::Service> pluginService;
    std::unique_ptr<tonkori::sync::SyncController> sync;     // chase MTC/LTC, send MTC/MMC
    std::unique_ptr<tonkori::ui::MeterHub> meterHub;
    std::unique_ptr<ToolWindow> meterBridgeWindow;

    // The mixer floats in its own window unless docked (Window > Dock Mixer); the transport floats.
    std::unique_ptr<tonkori::ui::FloatingWindow> mixerWindow, transportWindow;
    // RME TotalMix FX over Global OSC: for the app's whole run (Window > RME TotalMix FX)
    std::unique_ptr<tonkori::hw::TotalMixBridge> totalMix;
    std::unique_ptr<tonkori::ui::FloatingWindow> totalMixWindow;
    void showTotalMixWindow (bool show);
    std::unique_ptr<tonkori::ui::FloatingWindow> captureWindow;
    std::unique_ptr<juce::DocumentWindow> aboutWindow;        // Tonkori DAW > About Tonkori DAW (ui/About.h)
    void showAbout();
    void openUsersManual();                                          // Help > User's Manual (MainStress.inc)
    void openPlugInsBooklet();                                       // Help > Plug-ins Booklet (MainStress.inc)
    void showCaptureWindow (bool show);
    void toggleListen();
    std::unique_ptr<tonkori::ui::ListenOverlay> listenOverlay;
    tonkori::ui::SkinLight skinLight;
    std::unique_ptr<tonkori::safety::Watchdog> watchdog;            // freeze reports
    std::unique_ptr<tonkori::safety::ClickRecorder> clickRecorder;  // every click, as a breadcrumb
    te::LevelMeasurer::Client listenClient;
    te::EditPlaybackContext* listenContext = nullptr;
    std::unique_ptr<tonkori::ui::FloatingLevels> floatingLevels;
    bool transportWanted = false;                         // open: reopened with the next session
    bool mixerDocked() { return props().getBoolValue ("tkMixerDocked", false); }
    void placeMixer();
    /** Window > Classic Console: long strips; turning it on puts EQ and dynamics modules (switched out) on every channel. */
    void setClassicConsole (bool on);
    void showTransportWindow (bool show);
    void showMeterBridge();
    std::unique_ptr<tonkori::ui::spectral::Cache> spectralCache;
    void findSimilarSound();
    void convertToMidi (int kind);   // tonkori::a2m::Kind
public:
    /** Separate Stems: the options dialog, then (models fetched first if need be) the work and the new tracks. */
    void separateStems();
    juce::Array<te::AudioClipBase*> clipsForStems();
    /** A new session file from Tonkori's template (or empty for -1), opened, built and saved. */
    void newSessionFromTemplateIndex (juce::File f, int builtIn);
    /** The work, without the dialog (the robot calls this). Returns the number of stem tracks made. */
    int runSeparateStems (int quality, double purity, bool residual, bool toMidi);
private:
    void addDefaultInstrument (te::AudioTrack&);       // Tonkori's synth, for MIDI with nothing to play it
    void groupSelectedTracks();
    void ungroupSelectedTracks();
    void consolidateSelection();
    void captureMidi();
    void quantiseMidi();
    void startKompleteKontrol();
    std::unique_ptr<tonkori::kk::Connection> kompleteKontrol;      // the S-series keyboard's DAW port
    void insertMidiClipAtCursor();
    void setMidiCaptureLength();
    juce::Array<te::AudioTrack*> selectedOrClipTracks();
    void setSourceDestPoint (int which);
    tonkori::bgrec::Recorder bgRecorder;
    // Recorders (Record > Recorders...): several multitrack recorders at once, each to a drive and format of its own
    tonkori::rec::Bank recorderBank;
    bool recordersFollowRecord = false;               // the pass running was started by Record, and stops with it
    juce::StringArray recorderProblemsTold;
    std::vector<tonkori::rec::Take> lastRecorderPass;
    double lastPassTimeline = 0.0;                    // where the last pass started on the timeline (seconds)
    std::unique_ptr<ToolWindow> recordersWindow;
    // MIDI learn and MIDI clock out (lane D, Build 52; MainMidiControl.inc)
    std::unique_ptr<tonkori::midictl::MidiLearn> midiLearn;
    std::unique_ptr<ToolWindow> midiLearnWindow, midiClockWindow;
    void setUpMidiControl();
    void midiControlSessionClosing();
    void midiControlSessionOpened();
    void showMidiLearn (bool startLearning);
    void showMidiClockOut();
    // Build 56: control surfaces (MainSurfaces.inc)
    std::unique_ptr<tonkori::surfaces::Manager> surfaceManager;
    std::unique_ptr<tonkori::routing::BusNames> busNames;    // a send goes by the name its bus has now (model/Routing.h)
    std::unique_ptr<tonkori::launcher::SlotRecorder> slotRecorder;     // recording into the launcher's slots (music/SlotRecorder.h)
    std::unique_ptr<tonkori::launcher::PadLauncher> padLauncher;       // and the pads that launch them (music/PadLauncher.h)
    std::unique_ptr<tonkori::same::Mirror> sameClips;        // clips in the launcher and the arrangement are one (music/SameClip.h)
    std::unique_ptr<ToolWindow> surfacesWindow;
    void setUpSurfaces();
    juce::StringArray applySurfaces (const std::vector<tonkori::surfaces::Config>&);
    void showSurfaces();
    void jog (int steps, bool scrub);
    void exportImmersiveStems();                      // MainImmersiveStems.inc
    std::vector<tonkori::rec::Spec> recorderSpecs();
    void saveRecorderSpecs (const std::vector<tonkori::rec::Spec>&);
    void startRecorders (bool withRecord);
    void stopRecorders();
    void pollRecorders();
    void showRecorders();
    juce::String recordersStatus();
    void importLastRecorderPass();
    // DSD (File > Export > Mix as DSD)
    void exportDsd();
    // Video tracks, the Video Universe, the video monitor, broadcast MXF (Build 57; MainVideo.inc)
    std::unique_ptr<ToolWindow> videoTracksWindow, videoUniverseWindow, videoMonitorWindow;
    tonkori::ui::VideoTracksPanel* videoTracksPanel = nullptr;     // owned by videoTracksWindow
    double sessionFps();
    void adoptVideoTracks();
    void closeVideoTrackWindows();
    void locateVideo (double seconds);
    void videoTracksChanged();
    void showVideoTracks();
    void showVideoUniverse();
    void showVideoMonitor();
    void newVideoTrack();
    void addVideoClip (const juce::String& trackId);
    juce::String addVideoClipFile (const juce::String& trackId, const juce::File&);
    void splitVideoAtPlayhead();
    void exportBroadcastMxf();
    juce::PopupMenu videoTracksMenu();
    // the field-recorder workflow (Clip > Field Recorder)
    tonkori::rec::field::Index fieldIndex;
    void fieldExpand (tonkori::rec::field::TrackBy);
    void fieldShowMatches();
    void chooseFieldFolder();
    juce::PopupMenu fieldRecorderMenu();
    juce::Array<te::WaveAudioClip*> fieldGuideClips();
    // Speech-to-Text (Clip > Speech-to-Text; MainSpeech.inc)
    std::unique_ptr<ToolWindow> transcriptWindow;
    // Tonkori Immersive's monitor section (phase 6; MainFoldown.inc)
    std::unique_ptr<ToolWindow> immersiveMonitorWindow;
    tonkori::ui::ImmersiveMonitorSection* immersiveMonitorSection = nullptr;     // owned by immersiveMonitorWindow
    tonkori::immersive::engine::MonitorPlugin* immersiveMonitor (bool make);
    void showImmersiveMonitorSection();
    void closeImmersiveMonitorSection();
    tonkori::ui::TranscriptPanel* transcriptPanel = nullptr;
    const tonkori::speech::Model& speechModelChosen();
    void fetchSpeechModel (const tonkori::speech::Model&, std::function<void()> then);
    void transcribeSelectedClips();
    void separateSelectedByWord();
    void showTranscript (bool focusSearch);
    juce::PopupMenu speechMenu();
    tonkori::audio::ClockWatch clockWatch;
    struct TransportSample { juce::int64 deviceSample; double seconds; bool playing; };
    std::deque<TransportSample> transportHistory;
    void setBackgroundRecording (bool on);
    void showBackgroundRecordingSettings();
    void captureLast (double seconds);
    void quickPunchToggle();
    void addTakeNote();
    void showTakeLog();
    void mirrorNewTakes (const juce::Array<juce::File>&);
    std::unique_ptr<ToolWindow> takeLogWindow;
    std::unique_ptr<tonkori::ui::FloatingWindow> notesWindow;         // Window > Session Notes (MainNotes.inc)
    tonkori::ui::SessionNotesPad* notesPad = nullptr;                 // owned by notesWindow
    void showSessionNotes (bool takeKeyboard = true);
    void keepSessionNotes();                                          // into the session: before a save, and when it closes
    void performSourceDest (bool insert);
    void jumpSimilar (int delta);
    void setWaveMode (tonkori::ui::spectral::Mode);
    void setSpectraColours (bool on);
    void insertPluginOnSelectedTrack();
    void insertInstrumentTrack();
    void checkForNewPlugins();
    juce::PopupMenu recentSessionsMenu();
    juce::PopupMenu templatesMenu();
    juce::PopupMenu backupsMenu();
    bool skipSaveOnLoad = false;
    void runFileCommand (int cmd);
    void saveWithBackup();
    void noteRecentSession (const juce::File&);
    void showSettings (int tab);
    void showLoudness();
    void showMarkerList();

    // Loudness
    tonkori::ui::LoudnessHub loudnessHub;
    tonkori::ui::OutputTap* outputTap = nullptr;
    void updateTapChannels();

    // Video
    std::unique_ptr<tonkori::ui::ThumbnailCache> videoThumbs;
    void importVideo();
    void importVideoFile (const juce::File&);
    void attachSessionVideo();
    void showVideoWindow();
    void spotVideo();
    void removeVideo();
    void exportVideo();

    // Export
    void exportStems();
    /** Renders through the session (float), converts the sample rate when targetRate is given and
        differs (140 dB SRC), then redithers to the word length. */
    /*  A stem holds what plays, sends or keys into its track too. byThemselves: for what is on the tracks (a commit, a
        measurement), muted or not; otherwise as the mix has them. */
    juce::File renderRange (te::TimeRange, const juce::File& dest, int bits, juce::Array<te::Track*> tracks, bool masterPlugins,
                            tonkori::dither::Shape shape = tonkori::dither::Shape::flat, int targetRate = 0, bool byThemselves = false);

    // Inputs (MADI): mono channels by default, every input enabled, 32-bit float takes
    void configureInputs (bool applyLayout);

    // Session
    static juce::File getSessionsFolder();
    juce::File getSessionAudioFolder() const;
    void loadEdit (const juce::File&);
    bool saveSessionAsFile (const juce::File&);
    bool hideIfShowing (juce::DocumentWindow*);
    void updateWindowTitle();
    /** After a job: if its progress window was cancelled, says so in the status bar and returns true. */
    bool cancelledSo (const juce::String& what);
    /** The name exports start from: the session's name, else its file's name. */
    juce::String exportName() const;
    int titleTicks = 0;
    tonkori::savepoint::Tracker savePoint;      // undoing back to the saved point makes the session clean again
    std::unique_ptr<tonkori::savepoint::Watch> saveWatch;   // changes outside the undo history mark the session edited
    std::unique_ptr<tonkori::takes::Absorber> takeAbsorber; // Build 71: new recordings filed on take lanes as the stop returns
    int lastMidiEditorView = 0;
    void buildEditWindow();
    void newSession();
    void openSession();
    void saveSessionAs();
    void exportAudio();
    void importAudio();
    void importMusicXml(); void importMusicXmlFile (const juce::File&); void exportMusicXml(); void exportMusicXmlTo (juce::File);   // MainMusicXml.inc
    void makePadLauncher(); void showClipLauncher(); void showSketch(); void printScore(); te::Clip* selectedClipForTools();   // MainMusicTools.inc
    void importAdm(); void importAdmFile (const juce::File&); void exportAdm(); void exportAdmTo (juce::File);   // MainAdm.inc
    /** False when the user cancelled its conversion: the file is not placed, and a batch stops. */
    bool importFile (const juce::File&, std::optional<te::TimePosition> at = {}, te::AudioTrack* track = nullptr);
    void showPluginList();

    // Transport (Live semantics)
    te::TimePosition insertMarker() const;
    void installMiniatureHooks();          // Tonkori Miniatures: Recast in Edit > Undo, Lift to Timeline (MainMiniatures.inc)
    void removeMiniatureHooks();
    void tabToTransient (bool forward);
    std::map<juce::String, std::vector<double>> attackCache;   // a clip's attacks on the timeline, by what places them
    void setInsertMarker (te::TimePosition);
    void playStop();
    void startPlaying (te::TimePosition from);              // everything that starts playing comes through here
    void stopTransport (bool backToCursor = true);          // and everything that stops it, a recording too
    te::TimePosition startPoint() const;                    // the time selection's start, else the cursor
    void playSelectionOnce();
    bool takeHoldsPlayhead();                               // recording: says so, and nothing may move the playhead
    void continuePlay();
    void toggleRecord();
    void toggleMetronome();
    void toggleEngine();

    // Editing
    juce::Array<te::Clip*> getSelectedClips() const;
    juce::Array<te::AudioClipBase*> getSelectedAudioClips() const;
    juce::Array<te::Track*> getSelectedTracks() const;
    juce::Array<te::Track*> getRangeTracks() const;
    te::AudioTrack* getTargetTrack() const;
    te::TimePosition cursor() const;
    std::optional<te::TimeRange> clipSelectionRange() const;
    te::TimeDuration sixteenthAt (te::TimePosition) const;

    void copySelection (bool alsoDelete);
    void pasteAtCursor();
    void duplicateSelection();
    void deleteSelection();
    void selectAllClips();
    void clearSelection();
    void renameSelection();
    void batchRename();
    void commitTracks();
    void measureLoudnessLive();
    void showTrackList();
    std::unique_ptr<ToolWindow> trackListWindow;
    std::unique_ptr<ToolWindow> groupsListWindow;
    std::unique_ptr<ToolWindow> clipListToolWindow;
    std::unique_ptr<ToolWindow> contentBrowserWindow;          // Window > Content Browser (Build 52)
    std::unique_ptr<ToolWindow> clipLauncherWindow, sketchWindow;   // Window > Clip Launcher, Window > Sketch (Build 61)
    // Clip > Spectral Editor... (MainSpectral.inc)
    std::unique_ptr<tonkori::layers::Finder> layerFinder;           // looks for the layers of clips, in the background (MainLayers.inc)
    void layersSessionOpened();
    te::AudioClipBase* clipForLayers() const;
    void showLayers();
    void askForLayers();
    bool findLayers (int quality, double purity);
    void layersToTracks();
    void removeLayers();
    bool fetchStemModels (tonkori::stems::Quality, const juce::String& forWhat);
    std::unique_ptr<tonkori::spectral::Keeper> spectralKeeper;     // every clip plays what its list of regions says
    std::unique_ptr<ToolWindow> spectralWindow;
    void spectralSessionOpened();
    std::unique_ptr<tonkori::notes::NotePreview> notePreview;       // a note that is held in it, heard (engine/NoteVoice.h)
    std::unique_ptr<tonkori::ui::NotesDock> notesDock;               // the notes of an audio clip, under the arrangement (MainNotesDock.inc)
    void showNotes();
    void closeNotes();
    bool notesShowing();
    void showSpectralEditor (te::AudioClipBase* clicked = nullptr);
    // Clip > Split Channels, and a movie's sound on tracks (MainSplitChannels.inc)
    void splitChannels (bool frontPairInStereo);
    juce::String placeMovieSound (const juce::File& file, const juce::String& name, te::TimePosition start, int how);
    // Window > Shared Project (MainShared.inc)
    std::unique_ptr<ToolWindow> sharedProjectWindow;
    std::unique_ptr<ToolWindow> routingWindow;                    // Window > Routing (MainRouting.inc)
    void showRouting();
    std::unique_ptr<tonkori::Audition> sharedAudition;
    void showSharedProject();
    void chooseSharedStems (std::function<void (std::vector<tonkori::shared::Outgoing>, juce::String)>);
    void bringInSharedStem (const tonkori::shared::Stem&, int version, const juce::File&);
    std::unique_ptr<ToolWindow> referenceWindow;               // Window > Reference Strip (Build 52)
    std::unique_ptr<ToolWindow> immersiveWindow;               // Track > Tonkori Immersive > Tonkori Immersive Monitor (Build 53)
    bool refWasPlaying = false; double refLastPos = 0, refLastTick = 0;
    // one reference is read at a time: a new one, another session or the app's end stops the one before
    struct ReferenceLoad { std::atomic<int> turn { 0 }; };
    struct ReferenceLoads { std::shared_ptr<ReferenceLoad> now = std::make_shared<ReferenceLoad>(); ~ReferenceLoads() { ++now->turn; } } referenceLoads;
    void showClipList();
    void replaceSelectedClips();
    std::unique_ptr<tonkori::links::Follower> linkFollower;     // mix and edit groups and VCAs, while a session is open
    void showGroupsWindow();
    bool renderSourcesReady (const juce::String& what);       // every clip's reversed or stretched copy made before a render
    void newLinkGroupFromSelection();
    void saveClipGroupToLibrary();
    void showBeatDetective();
    void takeAutomationSnapshot();
    void exportMixInSeveralFormats();
    void computeSpotMicPositions();
    void processWithPlugin();
    void runProcessWithPlugin (juce::Array<te::EditItemID> clips, bool ownProcess);
    void clearProcessChain();
    void showContentBrowser();
    void showReferenceStrip();
    void makeImmersiveObjects();                                                  // Build 53: MainImmersive.inc
    void makeImmersiveBed (int presetIndex);
    void removeFromImmersive();
    void makeImmersiveAmbisonicBed();                                             // Build 55: MainImmersiveAmbi.inc
    void importBFormat(); void importBFormatFile (const juce::File&);
    void exportBFormat(); void exportBFormatTo (juce::File, bool scene, int order, bool fuma);
    void convertToAmbisonics(); void convertToAmbisonicsFiles (juce::Array<juce::File>);  // Build 57: MainImmersiveAmbi.inc
    void showFactoryChains();                                                     // Build 57: Track > Presets > Add Factory Chain
    void installImmersivePanner();                                                // Build 54: MainImmersivePanner.inc
    void showImmersivePanner();
    void showImmersiveMonitor();
    juce::StringArray immersiveOutputs();
    void setImmersiveOutput (const juce::String& deviceName);
    tonkori::windowconfigs::List windowConfigs();                                  // Build 52: MainWindowConfigs.inc
    tonkori::windowconfigs::Config currentWindowConfig (int slot, const juce::String& name);
    void storeWindowConfig (int slot);
    void recallWindowConfig (int slot);
    void addWindowConfigMenu (juce::PopupMenu&);
    // The mixer (Build 67; MainDesk.inc): Window > Mixer Layout and Track > Pan Law
    bool performDeskCommand (juce::CommandID);
    // The arrow keys in the arrangement (MainArrows.inc)
    bool performArrowCommand (juce::CommandID);
    te::TimePosition nextGridLine (te::TimePosition, int direction) const;
    void stepTrack (int by, bool extend);
    void extendTime (int direction);
    void putLoop (te::TimeRange);
    void moveLoop (int steps, int lengths);
    void sizeLoop (int lines, double times);
    te::EditItemID stepFrom;                                // the track Shift with Up and Down began on
    te::TimePosition extendFrom;                            // where Shift with Left and Right began
    void deskCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&);
    void addDeskViewMenu (juce::PopupMenu&);
    void addPanLawMenu (juce::PopupMenu&);
    void loadReference (const juce::File&, double offsetSeconds, bool matching);   // the session's reference (TKREFERENCE)
    void followReference();                                                        // the main timer: sync and loudness match
    void insertFromLibrary (const tonkori::content::Entry&);
    void showAutomationVersions (bool toDelete);
    void showInsertFromLibrary();
    void showLibraryMenu (const juce::String& kind, const juce::String& header, std::function<void (juce::ValueTree)> apply);
    void saveToLibraryAsked (const juce::String& kind, const juce::String& title, const juce::String& what, bool askAutomation,
                             std::function<juce::ValueTree (bool withAutomation)> makePayload);
public:
    std::unique_ptr<tonkori::scrub::Shuttle> shuttle;   // the keypad's shuttle (Ctrl + keypad), made on first use
    std::unique_ptr<tonkori::scrub::Wheel> jogWheel;    // a control surface's wheel, scrubbing
    std::unique_ptr<tonkori::linksync::Sync> abletonLinkSync;   // Transport > Ableton Link (off by default)
    // Clip > Process with Plug-in: a chain of its own (no track plays it) holding the plug-in while it is set
    juce::ValueTree processChainState { "TKPROCESSCHAIN" };
    std::unique_ptr<te::PluginList> processChain;
    juce::Component::SafePointer<juce::DialogWindow> processPanel;
    std::unique_ptr<tonkori::automodes::Pass> autoPass;  // a Latch, Write or Trim pass while the transport plays
    bool passWasPlaying = false;
    double passLastPosition = 0.0;
private:
public:
    /** Commit (Pro Tools): each selected track rendered as it plays onto a new track under it. Returns tracks made. */
    int runCommit (bool muteSource);
private:
    void splitAtCursor();
    void insertSilence();
    void deleteTime();
    void createFades();
    void deleteFades();
    void reverseSelectedClips();
    void nudge (int direction);
    te::TimeDuration nudgeStep (te::TimePosition at) const;
    int nudgeSetting() { return props().getIntValue ("tkNudgeBy", 0); }    // order of nudgeByGrid... nudgeByBar
    void locateLive (te::TimePosition);                     // insert marker and playhead; playback goes on
    void deactivateSelection();
    void loopSelection();
    void switchLoop();
    void ensureLoopRange();
    void selectLoopContents();
    void insertTrack (bool midi);
    void armSelectedTracks();
    void soloSelectedTracks();
    void toggleTrackActive (int index);
    void openFadeEditor (te::AudioClipBase&, bool fadeIn, juce::Rectangle<int> screenArea);
    void openCrossfadeEditor (te::AudioClipBase& outgoing, te::AudioClipBase& incoming);
    void openCrossfadeForSelection();
    void spotClip (te::Clip&);
    void healSelection();
    void trimToCursor (bool start);
    void trimToSelection();
    void nudgeClipGain (double db);
    void toggleLanesForSelection();
    void promoteSelectionToMain();
    void addMarkerAtCursor();
    void jumpMarker (int direction);
    juce::Array<te::Clip*> clipsForCommand() const;

    // View
    void zoom (double factor);
    void fitWidth();
    void zoomToSelection();
    void zoomBack();

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void menusSoon();
    struct MenusWait : juce::Timer
    {
        explicit MenusWait (MainComponent& c) : owner (c) {}
        void timerCallback() override;
        MainComponent& owner;
    } menusWait { *this };
    int menusMade = 0;                                      // (for the robot)

    // File dialogs: native normally, JUCE's own while the robot tester drives them
    /** Where a save, open or export dialog starts: the open session's folder (Build 71, model/DialogFolders.h). */
    juce::File dialogFolder (bool forExport);
    std::shared_ptr<juce::FileChooser> makeChooser (const juce::String& title, const juce::File& start = {}, const juce::String& pattern = {})
    {
        return std::make_shared<juce::FileChooser> (title, start, pattern, ! tonkori::testing::robotActive());
    }
    /** Can this file be opened as a session? (an XML session with an EDIT root) */
    static bool isReadableSession (const juce::File&, juce::String& why);

    // Crash containment, autosave, recovery (MainSafety.inc)
    void onPluginCrashed (te::ExternalPlugin&);
    void autosaveNow (bool askPlugins = true);
    void autosaveIfDue();
    void checkDiskSpace();
    double lastDiskCheck = 0;
    bool diskWarned = false;
    void offerRecoveryIfNeeded (const tonkori::safety::LastRun&);
    double lastAutosave = 0;
    juce::ThreadPool autosaveWriter { juce::ThreadPoolOptions{}.withThreadName ("Tonkori autosave").withNumberOfThreads (1) };
    static constexpr double autosaveIntervalMs = 60000.0;

    // Scripting and Extensions (MainScripting.inc): the Actions list, macros, scripts and extensions, all run on one worker
    std::unique_ptr<tonkori::script::CommandNumbers> actionNumbers;  // macros', scripts' and extension actions' command numbers
    std::unique_ptr<tonkori::script::Scripting> scripting;
    std::unique_ptr<ToolWindow> actionsWindow, scriptConsoleWindow;
    void setUpScripting();
    void showActionsWindow();
    void showScriptConsole (const juce::String& scriptName = {});
    void toggleMacroRecording();
    juce::PopupMenu actionsMenu();
    juce::PopupMenu extensionsMenu();
    /** The menu commands as actions, with their IDs (script/CommandIds.inc) and the values a command can take. */
    std::vector<tonkori::script::ActionInfo> menuActions();
    juce::String actionIdFor (juce::CommandID);
    /** A menu command run for a macro or a script: with values, without its dialog (where it has one). */
    bool runCommandForScript (const tonkori::script::ActionInfo&, const juce::var& values, juce::String& error);
    bool fillDynamicCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&);
    bool performDynamic (juce::CommandID);
    void scriptingActionsChanged();
    juce::var scriptSelection();
    bool scriptSelect (const juce::var&, juce::String&);
    juce::var askForValues (const juce::String& title, const juce::var& fields);
    void copyExampleExtension();
    /** The edit functions that were only in right-click menus, as commands (keys, macros, scripts). */
    void runEditFunction (juce::CommandID);
    void renameSelectionTo (const juce::String& name);
    void exportMixForScript (const juce::var& values, juce::String& error);

    friend class Robot;
    std::unique_ptr<tonkori::testing::RobotBase> robot;      // last: goes first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

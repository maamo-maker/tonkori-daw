#include <map>
#include "MainComponent.h"
#include "ui/NotesDock.h"
#include "ui/LayerLanes.h"
#include "engine/NoteVoice.h"
#include "stems/LayerJob.h"
#include "MainLlmParts.h"
#include "stems/SeparateStems.h"
#include "ui/TemplateChooser.h"
#include "stems/ModelDownload.h"
#include "model/Bypass.h"
#include "model/DialogFolders.h"
#include "model/RecordStart.h"
#include "model/Groups.h"
#include "model/RecordFrom.h"
#include "model/Consolidate.h"
#include "engine/RenderReady.h"
#include "model/ClipList.h"
#include "model/Presets.h"
#include "model/BeatDetective.h"
#include "model/AutoSnapshots.h"
#include "ui/MultiExportDialog.h"
#include "model/SpotCompute.h"
#include "model/ClipProcess.h"
#include "ui/ProcessPanel.h"
#include "ui/About.h"
#include "ui/AutomationMenu.h"
#include "ui/ContentBrowserWindow.h"
#include "ui/ReferenceStrip.h"
#include "ui/ImmersiveMonitorWindow.h"
#include "immersive/Scene.h"
#include "immersive/AmbisonicBed.h"
#include "ui/Motion.h"
#include "immersive/AmbiConvert.h"
#include "fx/FxUI.h"                 // the plug-in window (Robot.inc drives its preset controls)
#include "ui/desk/DeskControls.h"     // the mixer's meters and displays (RobotDesk.inc reads them)
#include "ui/desk/AzureDisplay.h"
#include "model/Chains.h"
#include "midi/Capture.h"
#include "exchange/AafImport.h"
#include "exchange/AafExport.h"
#include "exchange/OmfImport.h"
#include "fx/FxCore.h"
#include "engine/Dither.h"
#include "model/TimePitch.h"
#include "ui/TimePitchDialog.h"
#include "script/Scripting.h"
#include "ui/ActionsWindow.h"
#include "ui/ScriptConsole.h"
#include "TonkoriExtensions.h"
#include "midi/MidiLearn.h"
#include "sync/MidiClock.h"
#include "ui/MidiControlWindows.h"
#include "surfaces/Surfaces.h"
#include "ui/SurfacesWindow.h"
#include "ui/ImmersiveStemsDialog.h"

using KP = juce::KeyPress;
using MK = juce::ModifierKeys;
namespace tui = tonkori::ui;
namespace fades = tonkori::fades;

namespace
{
    constexpr int cmdKey   = MK::commandModifier;   // ⌘ on Mac
    constexpr int shiftKey = MK::shiftModifier;
    constexpr int altKey   = MK::altModifier;       // ⌥ on Mac
    constexpr int ctrlKey  = MK::ctrlModifier;      // ⌃ on Mac

    struct CommandDef
    {
        juce::CommandID id;
        const char* name;
        const char* category;
        std::vector<KP> keys;
    };

    // Ableton Live 12 default Mac shortcuts where Live has the function; tools on 1–6
    // (Cubase); edit modes on Opt+1–4; Pro Tools' Cmd+F for the fade dialog.
    const std::vector<CommandDef>& commandTable()
    {
        static const std::vector<CommandDef> t =
        {
            // File
            { Cmd::newSet,       "New Session",              "File", { KP ('n', cmdKey, 0) } },
            { Cmd::openSet,      "Open Session...",          "File", { KP ('o', cmdKey, 0) } },
            { Cmd::save,         "Save",                     "File", { KP ('s', cmdKey, 0) } },
            { Cmd::saveAs,       "Save As...",               "File", { KP ('s', cmdKey | shiftKey, 0) } },
            { Cmd::saveCopy,          "Save a Copy...",                  "File", {} },
            { Cmd::saveCopyWithMedia, "Save a Copy with All Audio...",   "File", {} },
            { Cmd::saveTemplate,      "Save as Template...",             "File", {} },
            { Cmd::revertToSaved,     "Revert to Saved",                 "File", {} },
            { Cmd::closeSession,      "Close Session",                   "File", {} },
            { Cmd::importMidi,        "Import MIDI File...",             "File", {} },
            { Cmd::importTracks,      "Import Tracks from Session...",   "File", {} },
            { Cmd::exportClips,       "Export Selected Clips as Files...", "File", {} },
            { Cmd::exportMidi,        "Export MIDI File...",             "File", {} },
            { Cmd::importMusicXml,    "Import MusicXML...",              "File", {} },
            { Cmd::exportMusicXml,    "Export MusicXML...",              "File", {} },
            { Cmd::importAdm,         "Import ADM BW64...",              "File", {} },
            { Cmd::exportAdm,         "Export ADM BW64...",              "File", {} },
            { Cmd::exportMarkers,     "Export Markers (CSV)...",         "File", {} },
            { Cmd::exportClipList,    "Export Clip List (CSV)...",       "File", {} },
            { Cmd::missingPlugins,    "Missing Plug-ins Report...",      "File", {} },
            { Cmd::sessionInfo,       "Session Info...",                 "File", { KP ('i', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::revealSession,     "Reveal Session in Finder",        "File", {} },
            { Cmd::showTempoTrack,    "Show Tempo Track",                "View", {} },
            { Cmd::gridDim,           "Grid Lines Dim",                  "View", {} },
            { Cmd::gridStandard,      "Grid Lines Standard",             "View", {} },
            { Cmd::gridBright,        "Grid Lines Bright",               "View", {} },
            { Cmd::gridOpacity25,     "Grid Lines at 25 %",              "View", {} },
            { Cmd::gridOpacity50,     "Grid Lines at 50 %",              "View", {} },
            { Cmd::gridOpacity75,     "Grid Lines at 75 %",              "View", {} },
            { Cmd::gridOpacity100,    "Grid Lines at 100 %",             "View", {} },
            { Cmd::showCdStrip,       "Show CD Strip",                   "View", {} },
            { Cmd::cdWindow,          "CD / DDP",                        "Window", { KP ('d', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::exportDdp,         "Export DDP Image...",             "File", {} },
            { Cmd::exportCdWav,       "Export CD Image (WAV + Cue)...",  "File", {} },
            { Cmd::importDdp,         "Import DDP Image...",             "File", {} },
            { Cmd::importAaf,         "Import AAF...",                   "File", {} },
            { Cmd::newFromAaf,        "New Session from AAF...",         "File", {} },
            { Cmd::exportAaf,         "Export AAF...",                   "File", {} },
            { Cmd::importOmf,         "Import OMF...",                   "File", {} },
            { Cmd::newFromOmf,        "New Session from OMF...",         "File", {} },
            { Cmd::exportOmf,         "Export OMF...",                   "File", {} },
            // Interchange (lane C)
            { Cmd::importEdl,         "Import CMX EDL...",               "File", {} },
            { Cmd::importFcpXml,      "Import XML Timeline (FCPXML, XMEML)...", "File", {} },
            { Cmd::importAdl,         "Import AES31 ADL...",             "File", {} },
            { Cmd::exportEdl,         "Export CMX EDL...",               "File", {} },
            { Cmd::exportXmeml,       "Export XMEML...", "File", {} },
            { Cmd::exportFcpxml,      "Export FCPXML...", "File", {} },
            { Cmd::exportAdl,         "Export AES31 ADL...",             "File", {} },
            { Cmd::exportAafMediaComposer, "Export AAF with MXF Media (OP-Atom)...", "File", {} },
            { Cmd::exportMixMxf,      "Export Mix as MXF (OP-Atom)...",  "File", {} },
            { Cmd::syncSettings,      "Timecode Sync (MTC, LTC, MMC)...", "Transport", {} },
            { Cmd::verifyDdp,         "Verify DDP Image...",             "File", {} },
            { Cmd::burnCd,            "Burn Audio CD...",                "File", {} },
            { Cmd::importAudio,  "Import Audio / DSD...",    "File", { KP ('o', cmdKey | shiftKey, 0) } },
            { Cmd::importVideo,  "Import Video...",          "File", { KP ('o', cmdKey | altKey, 0) } },
            { Cmd::exportAudio,  "Export Mix...",            "File", { KP ('r', cmdKey | shiftKey, 0) } },
            { Cmd::exportMulti,  "Export Mix in Several Formats...", "File", {} },
            { Cmd::abletonLink,  "Ableton Link",             "Transport", {} },
            { Cmd::computeSpotPositions, "Compute Spot Mic Positions...", "Track", {} },
            { Cmd::processWithPlugin, "Process with Plug-in...", "Clip", {} },
            { Cmd::spectralEditor,    "Spectral Editor...",      "Clip", {} },
            { Cmd::clipNotes,         "Notes...",                "Clip", {} },
            { Cmd::clipLayers,        "Layers",                  "Clip", { KP ('y', cmdKey | altKey, 0) } },
            { Cmd::layersToTracks,    "Layers to Tracks",        "Clip", {} },
            { Cmd::removeLayers,      "Remove Layers",           "Clip", {} },
            { Cmd::splitChannelsPair, "Split Channels to Tracks, Front Pair in Stereo", "Clip", {} },
            { Cmd::splitChannelsMono, "Split Channels to Mono Tracks", "Clip", {} },
            { Cmd::contentBrowser, "Content Browser",            "Window", {} },
            { Cmd::launcherWindow, "Clip Launcher",              "Window", {} },
            { Cmd::sharedProject,  "Shared Project",             "Window", {} },
            { Cmd::routingSheet,   "Routing",                    "Window", {} },
            { Cmd::sketchPad,      "Sketch",                     "Window", {} },
            { Cmd::printScorePdf,  "Print Score to PDF...",      "File", {} },
            { Cmd::referenceStrip, "Reference Strip",            "Window", {} },
            { Cmd::referenceAB,    "Reference A/B",              "Window", {} },
            { Cmd::revertUnprocessed, "Revert to Unprocessed",   "Clip", {} },
            { Cmd::playAsMpe,         "Play as MPE",             "Clip", {} },
            { Cmd::exportStems,  "Export Stems...",          "File", { KP ('r', cmdKey | altKey, 0) } },
            { Cmd::exportVideo,  "Export Video...",          "File", { KP ('r', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::aboutTonkori, "About Tonkori DAW",        "Tonkori", {} },
            { Cmd::settings,     "Settings...",              "Tonkori", { KP (',', cmdKey, 0) } },
            { Cmd::shortcutSettings, "Keyboard Shortcuts...", "Tonkori", { KP ('k', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::latencySettings,  "Latency & Sync...",     "Tonkori", {} },
            { Cmd::pluginList,   "Plug-in Manager...",       "Plug-ins", {} },
            { Cmd::pluginSearch, "Insert Plug-in...",        "Plug-ins", { KP ('b', cmdKey | altKey, 0) } },
            { Cmd::pluginScanNew,     "Scan for New Plug-ins...",  "Plug-ins", {} },
            { Cmd::pluginRescanAll,   "Rescan All Plug-ins...",    "Plug-ins", {} },
            { Cmd::pluginRetryFailed, "Retry Failed Plug-ins...",  "Plug-ins", {} },
            { Cmd::insertInstrumentTrack, "New Instrument Track...", "Track", {} },
            { Cmd::goToStart,    "Go to Session Start",      "Transport", {} },
            { Cmd::meterBridge,  "Meter Bridge",             "Window", { KP ('j', cmdKey | altKey, 0) } },
            { Cmd::findSimilar,  "Find Similar Sound",       "Clip", { KP ('f', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::nextSimilar,  "Next Similar Sound",       "Clip", { KP ('.', cmdKey | altKey, 0) } },
            { Cmd::prevSimilar,  "Previous Similar Sound",   "Clip", { KP (',', cmdKey | altKey, 0) } },
            { Cmd::clearSimilar, "Clear Similar Sound Marks", "Clip", {} },
            { Cmd::melodyToMidi,  "Convert Melody to MIDI",  "Clip", {} },
            { Cmd::midiMuteSource, "Mute Source When Converting to MIDI", "Clip", {} },
            { Cmd::nextTransient, "Tab to Next Transient",   "Transport", { KP (KP::tabKey, ctrlKey, 0) } },
            { Cmd::prevTransient, "Tab to Previous Transient", "Transport", { KP (KP::tabKey, ctrlKey | altKey, 0) } },
            { Cmd::harmonyToMidi, "Convert Harmony to MIDI", "Clip", {} },
            { Cmd::drumsToMidi,   "Convert Drums to MIDI",   "Clip", {} },
            { Cmd::separateStems, "Separate Stems...",       "Clip", { KP ('u', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::openPianoRoll,  "Open Piano Roll",  "Clip", { KP ('e', cmdKey | altKey, 0), KP ('3', cmdKey | altKey, 0) } },
            { Cmd::openDrumEditor, "Open Drum Editor", "Clip", { KP ('d', cmdKey | altKey, 0) } },
            { Cmd::openScore,      "Open Score",       "Clip", { KP ('s', cmdKey | altKey, 0) } },
            { Cmd::automationRead,  "Automation Read",          "Transport", {} },
            { Cmd::automationWrite, "Automation Write (Touch)", "Transport", {} },
            { Cmd::pinTracks,     "Pin Selected Tracks",     "Track", {} },
            { Cmd::pinAndReplace, "Pin and Replace",         "Track", {} },
            { Cmd::unpinAll,      "Unpin All Tracks",        "Track", {} },
            { Cmd::hideTracks,    "Hide Selected Tracks",    "Track", {} },
            { Cmd::showAllTracks, "Show All Tracks",         "Track", {} },
            { Cmd::trackList,     "Track List...",           "Window", { KP ('t', cmdKey | altKey | ctrlKey, 0) } },
            { Cmd::groupsWindow,  "Groups...",               "Window", {} },
            { Cmd::newLinkGroup,  "New Mix/Edit Group from Selected Tracks...", "Track", { KP ('g', cmdKey | shiftKey | altKey, 0) } },
            { Cmd::suspendGroups, "Suspend All Groups",      "Track", {} },
            { Cmd::newVca,        "New VCA from Selected Tracks", "Track", {} },
            { Cmd::groupClips,    "Group Clips",             "Clip", { KP ('g', cmdKey | ctrlKey, 0) } },
            { Cmd::ungroupClips,  "Ungroup Clips",           "Clip", { KP ('g', cmdKey | ctrlKey | shiftKey, 0) } },
            { Cmd::saveClipGroup, "Save Clip Group to Library...", "Clip", {} },
            { Cmd::beatDetective, "Beat Detective...",       "Clip", {} },
            { Cmd::takeAutoSnapshot, "Take Automation Snapshot...", "Transport", {} },
            { Cmd::recallAutoSnapshot, "Automation Versions (Recall)...", "Transport", {} },
            { Cmd::deleteAutoSnapshot, "Delete Automation Snapshot...", "Transport", {} },
            { Cmd::insertLibraryItem, "Insert from Library...", "Clip", {} },
            { Cmd::clipListWindow, "Clip List...",           "Window", {} },
            { Cmd::replaceClip,   "Replace Clip with Clip List Selection", "Clip", {} },
            { Cmd::saveTrackPreset,   "Save Track Preset...",    "Track", {} },
            { Cmd::recallTrackPreset, "Recall Track Preset...",  "Track", {} },
            { Cmd::factoryChain,    "Add Factory Chain...",    "Track", {} },
            { Cmd::saveMixerPreset,   "Save Mixer Preset...",    "Track", {} },
            { Cmd::recallMixerPreset, "Recall Mixer Preset...",  "Track", {} },
            { Cmd::autoModeRead,  "Automation Mode: Read",  "Transport", {} },
            { Cmd::autoModeTouch, "Automation Mode: Touch", "Transport", {} },
            { Cmd::autoModeLatch, "Automation Mode: Latch", "Transport", {} },
            { Cmd::autoModeWrite, "Automation Mode: Write", "Transport", {} },
            { Cmd::autoModeTrim,  "Automation Mode: Trim",  "Transport", {} },
            { Cmd::showVolumeAutomation, "Show Volume Automation", "Track", { KP ('a', cmdKey | altKey, 0) } },
            { Cmd::sdSrcIn,      "Set Source In",            "Edit", { KP ('1', ctrlKey, 0) } },
            { Cmd::sdSrcOut,     "Set Source Out",           "Edit", { KP ('2', ctrlKey, 0) } },
            { Cmd::sdDstIn,      "Set Destination In",       "Edit", { KP ('3', ctrlKey, 0) } },
            { Cmd::sdDstOut,     "Set Destination Out",      "Edit", { KP ('4', ctrlKey, 0) } },
            { Cmd::sdOverwrite,  "Source-Destination Edit (Overwrite)", "Edit", { KP (KP::returnKey, ctrlKey, 0) } },
            { Cmd::sdInsert,     "Source-Destination Edit (Insert)",    "Edit", { KP (KP::returnKey, ctrlKey | shiftKey, 0) } },
            { Cmd::sdClear,      "Clear Source-Destination Points",     "Edit", { KP ('0', ctrlKey, 0) } },
            { Cmd::sdTakeLayout, "Take Layout",                          "Edit", {} },
            { Cmd::bgRecToggle,  "Background Recording",     "Record", {} },
            { Cmd::bgRecSettings,"Background Recording Settings...", "Record", {} },
            { Cmd::capture10,    "Capture Last 10 Seconds",  "Record", {} },
            { Cmd::capture30,    "Capture Last 30 Seconds",  "Record", { KP ('c', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::capture60,    "Capture Last Minute",      "Record", {} },
            { Cmd::capture300,   "Capture Last 5 Minutes",   "Record", {} },
            { Cmd::quickPunch,   "Punch In/Out on the Fly",  "Record", { KP (KP::F9Key, altKey, 0) } },
            { Cmd::recLock,      "Lock Keyboard While Recording", "Record", {} },
            { Cmd::recordLock,   "RecordLock (no recording until it is off)", "Record", {} },
            { Cmd::soloLatching,  "Solo Mode: Latching",      "Track", {} },
            { Cmd::soloExclusive, "Solo Mode: Exclusive",     "Track", {} },
            { Cmd::soloMomentary, "Solo Mode: Momentary",     "Track", {} },
            { Cmd::soloAfl,       "Solo Mode: AFL (Solo Listen bus)", "Track", {} },
            { Cmd::soloPfl,       "Solo Mode: PFL (Solo Listen bus)", "Track", {} },
            { Cmd::soloListenOutput, "Solo Listen Output...", "Track", {} },
            { Cmd::takeNote,     "Add Take Note...",         "Record", { KP ('n', cmdKey | altKey, 0) } },
            { Cmd::takeLog,      "Take Log",                 "Window", { KP ('l', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::sessionNotes, "Session Notes",            "Window", { KP ('n', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::removeVideo,  "Remove Video",             "Track", {} },
            { Cmd::fullScreen,   "Toggle Full Screen",       "View", { KP ('f', cmdKey | ctrlKey, 0) } },

            // Edit
            { Cmd::undo,         "Undo",                     "Edit", { KP ('z', cmdKey, 0) } },
            { Cmd::redo,         "Redo",                     "Edit", { KP ('z', cmdKey | shiftKey, 0) } },
            { Cmd::cut,          "Cut",                      "Edit", { KP ('x', cmdKey, 0) } },
            { Cmd::copy,         "Copy",                     "Edit", { KP ('c', cmdKey, 0) } },
            { Cmd::paste,        "Paste",                    "Edit", { KP ('v', cmdKey, 0) } },
            { Cmd::duplicate,    "Duplicate",                "Edit", { KP ('d', cmdKey, 0) } },
            { Cmd::deleteSel,    "Delete",                   "Edit", { KP (KP::backspaceKey, 0, 0), KP (KP::deleteKey, 0, 0) } },
            { Cmd::selectAll,    "Select All",               "Edit", { KP ('a', cmdKey, 0) } },
            { Cmd::clearSelection, "Clear Selection",        "Edit", { KP (KP::escapeKey, 0, 0) } },
            { Cmd::rename,       "Rename",                   "Clip", { KP ('r', altKey, 0), KP ('r', cmdKey, 0) } },
            { Cmd::batchRename,  "Batch Rename...",          "Clip", { KP ('r', ctrlKey | shiftKey, 0) } },
            { Cmd::splitClip,    "Split at Insert Marker / Selection", "Edit", { KP ('e', cmdKey, 0) } },
            { Cmd::insertSilence,"Insert Silence",           "Edit", { KP ('i', cmdKey, 0) } },
            { Cmd::deleteTime,   "Delete Time",              "Edit", { KP (KP::backspaceKey, cmdKey | shiftKey, 0), KP (KP::deleteKey, cmdKey | shiftKey, 0) } },
            { Cmd::createFades,  "Create Fades / Crossfade from Selection", "Clip", { KP ('f', cmdKey | altKey, 0) } },
            { Cmd::deleteFades,  "Delete Fades",             "Clip", { KP (KP::backspaceKey, cmdKey | altKey, 0), KP (KP::deleteKey, cmdKey | altKey, 0) } },
            { Cmd::fadeEditor,   "Fade Editor...",           "Clip", { KP ('f', cmdKey, 0) } },
            { Cmd::toggleClipFades, "Fades On/Off (selected clips)", "Clip", { KP ('f', altKey, 0) } },   // F is the Fade tool now
            { Cmd::toggleAutoFade,  "Session Auto-Fades On/Off",     "Clip", { KP ('f', shiftKey, 0) } },
            { Cmd::reverseClip,  "Reverse Audio Clip",       "Clip", { KP ('r', shiftKey, 0) } },   // R is the Range tool now
            { Cmd::nudgeLeft,    "Nudge Left",               "Edit", { KP (KP::leftKey, 0, 0) } },
            { Cmd::nudgeRight,   "Nudge Right",              "Edit", { KP (KP::rightKey, 0, 0) } },
            { Cmd::trackAbove,   "Track Above",              "Edit", { KP (KP::upKey, 0, 0) } },
            { Cmd::trackBelow,   "Track Below",              "Edit", { KP (KP::downKey, 0, 0) } },
            { Cmd::extendLeft,   "Extend Selection Left",    "Edit", { KP (KP::leftKey, shiftKey, 0) } },
            { Cmd::extendRight,  "Extend Selection Right",   "Edit", { KP (KP::rightKey, shiftKey, 0) } },
            { Cmd::extendUp,     "Extend Selection Up",      "Edit", { KP (KP::upKey, shiftKey, 0) } },
            { Cmd::extendDown,   "Extend Selection Down",    "Edit", { KP (KP::downKey, shiftKey, 0) } },
            { Cmd::nudgeByGrid,   "Nudge by the Grid",       "Edit", {} },
            { Cmd::nudgeBySample, "Nudge by 1 Sample",       "Edit", {} },
            { Cmd::nudgeBy1ms,    "Nudge by 1 ms",           "Edit", {} },
            { Cmd::nudgeBy10ms,   "Nudge by 10 ms",          "Edit", {} },
            { Cmd::nudgeBy100ms,  "Nudge by 100 ms",         "Edit", {} },
            { Cmd::nudgeByFrame,  "Nudge by 1 Frame",        "Edit", {} },
            { Cmd::nudgeByBar,    "Nudge by 1 Bar",          "Edit", {} },
            { Cmd::deactivate,   "Deactivate Selection",     "Clip", { KP ('0', 0, 0) } },
            { Cmd::spotClip,     "Spot Clip...",             "Edit", { KP ('p', cmdKey | altKey, 0) } },
            { Cmd::heal,         "Heal Separation",          "Edit", { KP ('j', cmdKey | shiftKey, 0) } },
            { Cmd::consolidate,  "Consolidate",              "Edit", { KP ('j', cmdKey, 0) } },
            { Cmd::groupTracks,  "Group Tracks",             "Track", { KP ('g', cmdKey, 0) } },
            { Cmd::folderTracks, "Folder Tracks (Basic)",    "Track", { KP ('g', cmdKey | altKey | ctrlKey, 0) } },
            { Cmd::newBasicFolder,   "New Basic Folder",     "Track", {} },
            { Cmd::newRoutingFolder, "New Routing Folder",   "Track", {} },
            { Cmd::ungroupTracks, "Ungroup Tracks",          "Track", { KP ('g', cmdKey | shiftKey, 0) } },
            { Cmd::foldGroup,    "Fold / Unfold Group",      "Track", {} },
            { Cmd::captureMidi,  "Capture MIDI",             "Clip", { KP ('c', cmdKey | shiftKey, 0) } },
            { Cmd::insertMidiClip, "Insert MIDI Clip",       "Clip", { KP ('m', cmdKey | shiftKey, 0) } },
            { Cmd::quantiseMidi, "Quantise MIDI",            "Clip", {} },
            { Cmd::trimStartToCursor, "Trim Clip Start to Cursor", "Edit", { KP ('[', altKey, 0) } },
            { Cmd::trimEndToCursor,   "Trim Clip End to Cursor",   "Edit", { KP (']', altKey, 0) } },
            { Cmd::trimToSelection,   "Trim Clip to Selection",    "Edit", { KP ('t', cmdKey | altKey | shiftKey, 0) } },
            { Cmd::crossfadeEditor,   "Crossfade Editor...",       "Clip", { KP ('x', cmdKey | altKey, 0) } },
            { Cmd::clipGainUp,        "Clip Gain +1 dB",           "Clip", { KP (KP::upKey, cmdKey | altKey, 0) } },
            { Cmd::clipGainDown,      "Clip Gain -1 dB",           "Clip", { KP (KP::downKey, cmdKey | altKey, 0) } },
            { Cmd::toggleGainLines,   "Show Clip Gain Lines",      "Clip", { KP ('g', cmdKey | altKey, 0) } },
            { Cmd::clearGainLine,     "Clear Clip Gain Line",      "Clip", {} },
            { Cmd::resetStretch,      "Reset Time & Pitch",        "Clip", {} },
            { Cmd::toggleLanes,       "Show/Hide Take Lanes",      "Track", { KP ('l', cmdKey | altKey, 0) } },
            { Cmd::promoteToMain,     "Promote Selection to Main Lane", "Clip", { KP ('v', cmdKey | altKey, 0) } },

            // Tools (Cubase number keys) and edit modes (Pro Tools)
            // each tool on its number and on the first letter of its name (the owner, 13 Dec)
            { Cmd::toolSmart,    "Smart Tool",               "Edit", { KP ('1', 0, 0), KP ('s', 0, 0) } },
            { Cmd::toolRange,    "Range Tool",               "Edit", { KP ('2', 0, 0), KP ('r', 0, 0) } },
            { Cmd::toolGrab,     "Grab Tool",                "Edit", { KP ('3', 0, 0), KP ('g', 0, 0) } },
            { Cmd::toolTrim,     "Trim Tool",                "Edit", { KP ('4', 0, 0), KP ('t', 0, 0) } },
            { Cmd::toolFade,     "Fade Tool",                "Edit", { KP ('5', 0, 0), KP ('f', 0, 0) } },
            { Cmd::toolSplit,    "Cut Tool",                 "Edit", { KP ('6', 0, 0), KP ('c', 0, 0) } },
            { Cmd::toolScrub,    "Audition Tool",            "Edit", { KP ('7', 0, 0), KP ('a', 0, 0) } },
            { Cmd::shuttleBack4,       "Shuttle Back 4x",        "Transport", { KP (KP::numberPad1, ctrlKey, 0) } },
            { Cmd::shuttleBack1,       "Shuttle Back 1x",        "Transport", { KP (KP::numberPad4, ctrlKey, 0) } },
            { Cmd::shuttleBackQuarter, "Shuttle Back 1/4x",      "Transport", { KP (KP::numberPad7, ctrlKey, 0) } },
            { Cmd::shuttleStop,        "Shuttle Stop",           "Transport", { KP (KP::numberPad5, ctrlKey, 0) } },
            { Cmd::shuttleFwdQuarter,  "Shuttle Forward 1/4x",   "Transport", { KP (KP::numberPad9, ctrlKey, 0) } },
            { Cmd::shuttleFwd1,        "Shuttle Forward 1x",     "Transport", { KP (KP::numberPad6, ctrlKey, 0) } },
            { Cmd::shuttleFwd4,        "Shuttle Forward 4x",     "Transport", { KP (KP::numberPad3, ctrlKey, 0) } },
            { Cmd::backAndPlay,        "Back and Play",          "Transport", { KP (KP::numberPad0, ctrlKey, 0) } },
            { Cmd::modeSlip,     "Slip Mode",                "Edit", { KP ('1', altKey, 0) } },
            { Cmd::modeGrid,     "Grid Mode",                "Edit", { KP ('2', altKey, 0) } },
            { Cmd::modeShuffle,  "Shuffle Mode",             "Edit", { KP ('3', altKey, 0) } },
            { Cmd::modeSpot,     "Spot Mode",                "Edit", { KP ('4', altKey, 0) } },
            { Cmd::gridNarrow,   "Narrow Grid",              "Edit", { KP ('1', cmdKey, 0) } },
            { Cmd::gridWiden,    "Widen Grid",               "Edit", { KP ('2', cmdKey, 0) } },
            { Cmd::gridTriplet,  "Triplet Grid",             "Edit", { KP ('3', cmdKey, 0) } },
            { Cmd::snapToggle,   "Snap to Grid",             "Edit", { KP ('4', cmdKey, 0) } },

            // Loop / View
            { Cmd::loopSelection,      "Loop Selection",          "Transport", { KP ('l', cmdKey, 0) } },
            { Cmd::loopOnOff,          "Loop On/Off",             "Transport", { KP ('l', shiftKey, 0) } },
            { Cmd::selectLoopContents, "Select Loop Range",       "Transport", { KP ('l', cmdKey | shiftKey, 0) } },
            { Cmd::setLoopStart,       "Set Loop Start",          "Transport", { KP (KP::F10Key, cmdKey, 0) } },
            { Cmd::setLoopEnd,         "Set Loop End",            "Transport", { KP (KP::F11Key, cmdKey, 0) } },
            { Cmd::loopLonger,         "Longer Loop",             "Transport", { KP (KP::rightKey, cmdKey, 0) } },
            { Cmd::loopShorter,        "Shorter Loop",            "Transport", { KP (KP::leftKey, cmdKey, 0) } },
            { Cmd::loopDouble,         "Double Loop",             "Transport", { KP (KP::upKey, cmdKey, 0) } },
            { Cmd::loopHalve,          "Halve Loop",              "Transport", { KP (KP::downKey, cmdKey, 0) } },
            { Cmd::punch,              "Punch In/Out",            "Record", { KP ('p', cmdKey | shiftKey, 0) } },
            { Cmd::zoomIn,             "Zoom In",                 "View", { KP ('+', 0, 0), KP ('=', 0, 0), KP ('+', shiftKey, 0), KP ('=', shiftKey, 0) } },
            { Cmd::zoomOut,            "Zoom Out",                "View", { KP ('-', 0, 0) } },
            { Cmd::fitWidth,           "Optimize Arrangement Width", "View", { KP ('w', 0, 0) } },
            { Cmd::collapseAllTracks,  "Collapse All Tracks",     "View", { KP ('u', altKey, 0) } },
            { Cmd::zoomToSelection,    "Zoom to Selection",       "View", { KP ('z', 0, 0) } },
            { Cmd::zoomBack,           "Zoom Back",               "View", { KP ('x', 0, 0) } },
            { Cmd::follow,             "Follow Playhead",         "View", { KP ('f', altKey | shiftKey, 0), KP ('f', cmdKey | shiftKey, 0) } },
            { Cmd::toggleMixer,        "Show/Hide Mixer",         "Window", { KP ('m', cmdKey | altKey, 0) } },
            { Cmd::dockMixer,          "Dock Mixer in the Main Window", "Window", {} },
            // The mixer (Build 67; MainDesk.inc)
            { Cmd::deskFoldTracks,      "Fold the Tracks Band",            "Window", {} },
            { Cmd::deskFoldBuses,       "Fold the Buses Band",             "Window", {} },
            { Cmd::deskFoldOutputs,     "Fold the Outputs Band",           "Window", {} },
            { Cmd::deskWideStrips,      "Wide Mixer Strips",               "Window", {} },
            { Cmd::deskFoldInserts,     "Fold Every Strip's Inserts",      "Window", {} },
            { Cmd::deskFoldSends,       "Fold Every Strip's Sends",        "Window", {} },
            { Cmd::deskRmsPlus3,        "Mixer RMS with +3 dB Alignment",  "Window", {} },
            { Cmd::deskPanLinear,       "Pan Law: Linear (0 dB Centre)",   "Track", {} },
            { Cmd::deskPanMinus3,       "Pan Law: -3 dB Centre",           "Track", {} },
            { Cmd::deskPanMinus4point5, "Pan Law: -4.5 dB Centre",         "Track", {} },
            { Cmd::deskPanMinus6,       "Pan Law: -6 dB Centre",           "Track", {} },
            { Cmd::deskOvers1 + 0, "Mixer Overs: 1 Sample", "Window", {} },   { Cmd::deskOvers1 + 1, "Mixer Overs: 2 Samples", "Window", {} },
            { Cmd::deskOvers1 + 2, "Mixer Overs: 3 Samples", "Window", {} },  { Cmd::deskOvers1 + 3, "Mixer Overs: 4 Samples", "Window", {} },
            { Cmd::deskOvers1 + 4, "Mixer Overs: 5 Samples", "Window", {} },  { Cmd::deskOvers1 + 5, "Mixer Overs: 6 Samples", "Window", {} },
            { Cmd::deskOvers1 + 6, "Mixer Overs: 7 Samples", "Window", {} },  { Cmd::deskOvers1 + 7, "Mixer Overs: 8 Samples", "Window", {} },
            { Cmd::deskOvers1 + 8, "Mixer Overs: 9 Samples", "Window", {} },  { Cmd::deskOvers1 + 9, "Mixer Overs: 10 Samples", "Window", {} },
            { Cmd::classicConsole,     "Classic Console",         "Window", {} },
            { Cmd::transportWindow,    "Floating Transport",      "Window", { KP (KP::numberPad1, cmdKey, 0), KP ('1', cmdKey | altKey, 0) } },
            { Cmd::totalMixWindow,     "RME TotalMix FX...",      "Window", {} },
            { Cmd::captureSpace,       "Capture a Space...",      "Window", {} },
            { Cmd::listenMode,         "Listen Mode",             "Window", { KP ('l', ctrlKey | altKey, 0) } },
            { Cmd::textLarger,         "Larger Text",             "Window", { KP ('=', ctrlKey | altKey, 0) } },
            { Cmd::overwriteOnDrop,    "Overwrite on Drop",       "Clip", {} },
            { Cmd::freezeTrack,        "Freeze Selected Tracks",  "Track", {} },
            { Cmd::commitTrack,        "Commit Selected Tracks...", "Track", {} },
            { Cmd::bufferTracking,     "Tracking Buffer (lowest latency)", "Transport", {} },
            { Cmd::bufferMixing,       "Mixing Buffer (most plug-ins)",    "Transport", {} },
            { Cmd::powerWindow,        "Power...",                "Window", {} },
            { Cmd::performanceWindow,  "Performance...",          "Window", {} },
            { Cmd::usersManual,        "User's Manual",           "Help", {} },
            { Cmd::assistantWindow,    "Assistant...",            "Window", {} },
            { Cmd::askClaude,          "Ask Claude...",           "Window", { KP ('a', cmdKey | shiftKey, 0) } },
            { Cmd::talkToClaude,       "Talk to Claude",          "Window", { KP (KP::spaceKey, altKey, 0) } },
            { Cmd::llmCheckThisMac,    "Check This Mac...",       "Help", {} },
            { Cmd::llmExam,            "Run the Exam...",         "Help", {} },
            { Cmd::llmUpgrades,        "Tonkori LLM Upgrades...", "Help", {} },
            { Cmd::llmSettings,        "Tonkori LLM Settings...", "Help", {} },
            { Cmd::licences,           "Licences...",             "Help", {} },
            { Cmd::llmWindow,          "Tonkori LLM...",          "Window", {} },
            { Cmd::llmLibrary,         "Tonkori LLM Library...",  "Help", {} },
            { Cmd::llmNotebook,        "Tonkori LLM Notebook...", "Help", {} },
            { Cmd::removeSilence,      "Remove Silence...",       "Clip", {} },
            { Cmd::automationFollowsClips, "Automation Moves with Clips", "Transport", {} },
            { Cmd::envelopesOnClips,   "Envelopes on Clips",      "Transport", {} },
            { Cmd::textSmaller,        "Smaller Text",            "Window", { KP ('-', ctrlKey | altKey, 0) } },
            { Cmd::toggleInspector,    "Show/Hide Inspector",     "Window", { KP ('i', cmdKey | altKey, 0) } },
            { Cmd::videoWindow,        "Show/Hide Video Window",  "Window", { KP ('9', cmdKey | altKey, 0) } },
            { Cmd::loudnessWindow,     "Loudness Meter",          "Window", { KP ('u', cmdKey | altKey, 0) } },
            { Cmd::liveLoudness,       "Measure Loudness (Live Re-render)...", "Window", { KP ('u', cmdKey | altKey | ctrlKey, 0) } },
            { Cmd::markerList,         "Marker List",             "Markers", { KP ('k', cmdKey | altKey, 0) } },

            // Tracks
            { Cmd::insertAudioTrack, "Insert Audio Track",      "Track", { KP ('t', cmdKey, 0) } },
            { Cmd::insertMidiTrack,  "Insert MIDI Track",       "Track", { KP ('t', cmdKey | shiftKey, 0) } },
            { Cmd::insertBus,        "Insert Bus",              "Track", { KP ('t', cmdKey | altKey, 0) } },
            { Cmd::armSelected,      "Arm Selected Tracks",     "Track", { KP ('c', shiftKey, 0) } },   // C is the Cut tool now
            { Cmd::soloSelected,     "Solo Selected Tracks",    "Track", { KP ('s', shiftKey, 0) } },   // S is the Smart tool now
            { Cmd::toggleTrack1,     "Activate/Deactivate Track 1", "Track", { KP (KP::F1Key, 0, 0) } },
            { Cmd::toggleTrack2,     "Activate/Deactivate Track 2", "Track", { KP (KP::F2Key, 0, 0) } },
            { Cmd::toggleTrack3,     "Activate/Deactivate Track 3", "Track", { KP (KP::F3Key, 0, 0) } },
            { Cmd::toggleTrack4,     "Activate/Deactivate Track 4", "Track", { KP (KP::F4Key, 0, 0) } },
            { Cmd::toggleTrack5,     "Activate/Deactivate Track 5", "Track", { KP (KP::F5Key, 0, 0) } },
            { Cmd::toggleTrack6,     "Activate/Deactivate Track 6", "Track", { KP (KP::F6Key, 0, 0) } },
            { Cmd::toggleTrack7,     "Activate/Deactivate Track 7", "Track", { KP (KP::F7Key, 0, 0) } },
            { Cmd::toggleTrack8,     "Activate/Deactivate Track 8", "Track", { KP (KP::F8Key, 0, 0) } },

            // Transport
            { Cmd::playStop,              "Play from Insert Marker / Stop", "Transport", { KP (KP::spaceKey, 0, 0) } },
            { Cmd::playFromStart,         "Play from Session Start",        "Transport", { KP (KP::returnKey, shiftKey, 0) } },
            { Cmd::continuePlay,          "Continue Play from Stop Point",  "Transport", { KP (KP::spaceKey, shiftKey, 0) } },
            { Cmd::record,                "Record",                         "Record", { KP (KP::F9Key, 0, 0) } },
            { Cmd::insertMarkerToStart,   "Move Insert Marker to Beginning","Transport", { KP (KP::homeKey, 0, 0) } },
            { Cmd::insertMarkerToPlayhead,"Move Insert Marker to Playhead", "Transport", { KP (KP::spaceKey, cmdKey | shiftKey, 0) } },
            { Cmd::metronome,             "Metronome",                      "Record", { KP ('o', 0, 0) } },
            { Cmd::playSelection,         "Play Selection",                 "Transport", { KP (KP::spaceKey, altKey | shiftKey, 0) } },
            { Cmd::stopOnly,              "Stop",                           "Transport", { KP (KP::numberPad0, 0, 0) } },
            { Cmd::insertMarkerToEnd,     "Move Insert Marker to End",      "Transport", { KP (KP::endKey, 0, 0) } },
            { Cmd::addMarker,             "Add Marker",                     "Markers", { KP ('m', 0, 0) } },
            { Cmd::prevMarker,            "Previous Marker",                "Transport", { KP (KP::leftKey, altKey, 0) } },
            { Cmd::nextMarker,            "Next Marker",                    "Transport", { KP (KP::rightKey, altKey, 0) } },
            { Cmd::preRollToggle,         "Pre-Roll On/Off",                "Record", {} },
            { Cmd::postRollToggle,        "Post-Roll On/Off",               "Record", {} },
            { Cmd::countInToggle,         "Count-In On/Off",                "Record", {} },
            { Cmd::engineOnOff,           "Audio Engine On/Off",            "Transport", { KP ('e', cmdKey | altKey | shiftKey, 0) } },

            // lane D: the Actions list, macros, scripts and extensions (MainScripting.inc)
            { Cmd::actionsList,          "Actions List...",                      "Actions", { KP ('a', cmdKey | altKey | ctrlKey, 0) } },
            { Cmd::recordMacro,          "Record Macro",                         "Actions", {} },
            { Cmd::scriptConsole,        "Script Console...",                    "Actions", {} },
            { Cmd::scriptsFolder,        "Show the Macros and Scripts Folder",   "Actions", {} },
            { Cmd::reloadExtensions,     "Reload Extensions",                    "Extensions", {} },
            { Cmd::extensionsFolder,     "Show the Extensions Folder",           "Extensions", {} },
            { Cmd::copyExampleExtension, "Copy the Example Extension to the Extensions Folder", "Extensions", {} },
            // the edit functions that were only in right-click menus: now with names, so with keys and a place in macros
            { Cmd::clipMuteToggle,       "Mute / Unmute Clips",                  "Clip", {} },
            { Cmd::timePitchOffline,     "Time and Pitch, Offline...",           "Clip", {} },
            { Cmd::restoreOriginalAudio, "Restore the Original Audio",           "Clip", {} },
            { Cmd::followSessionTempo,   "Follow the Session Tempo",             "Clip", {} },
            { Cmd::warpOnAttacks,        "Warp Markers on the Attacks",          "Clip", {} },
            { Cmd::quantiseWarpGrid,     "Quantise the Warp Markers to the Grid", "Clip", {} },
            { Cmd::quantiseWarpHalf,     "Quantise the Warp Markers Half Way",   "Clip", {} },
            { Cmd::clearWarp,            "Clear Warp",                           "Clip", {} },
            { Cmd::muteSelectedTracks,   "Mute Selected Tracks",                 "Track", {} },
            { Cmd::selectTrackClips,     "Select All Clips on Selected Tracks",  "Track", {} },
            { Cmd::soloSafeToggle,       "Solo Safe (Selected Tracks)",          "Track", {} },
            { Cmd::muteSafeToggle,       "Mute Safe (Selected Tracks)",          "Track", {} },
            { Cmd::recordSafeToggle,     "Record Safe (Selected Tracks)",        "Track", {} },
            { Cmd::trackComment,         "Track Comment...",                     "Track", {} },
            { Cmd::duplicateTracks,      "Duplicate Selected Tracks",            "Track", {} },
            // Recording and DSD (lane B)
            { Cmd::showRecorders,         "Recorders...",                   "Record", {} },
            { Cmd::runRecorders,          "Run Recorders Now",              "Record", {} },
            { Cmd::exportDsd,             "Export Mix as DSD...",           "File", {} },
            { Cmd::fieldExpand,           "Expand Channels to New Tracks",  "Clip", {} },
            { Cmd::fieldExpandByNumber,   "Expand Channels to New Tracks by Number", "Clip", {} },
            { Cmd::fieldMatches,          "Show Field Recorder Matches",    "Clip", {} },
            { Cmd::fieldFolder,           "Choose Field Recordings Folder...", "Clip", {} },
            // MIDI learn and MIDI clock out (lane D, Build 52; MainMidiControl.inc)
            { Cmd::midiLearnWindow,       "MIDI Learn...",                  "Transport", {} },
            { Cmd::midiLearnOnOff,        "MIDI Learn On / Off",            "Transport", { KP ('l', cmdKey | altKey | ctrlKey, 0) } },
            { Cmd::midiClockOut,          "MIDI Clock Out...",              "Transport", {} },
            { Cmd::controlSurfaces,       "Control Surfaces...",            "Transport", {} },
            { Cmd::exportImmersiveStems,  "Tonkori Immersive Stems...",     "File", {} },
            // Speech-to-Text (Build 52, lane B)
            { Cmd::transcribeClips,       "Transcribe Selected Clips",      "Clip", {} },
            { Cmd::separateByWord,        "Separate Clip by Word",          "Clip", {} },
            { Cmd::transcriptWindow,      "Transcript...",                  "Clip", {} },
            { Cmd::findInTranscripts,     "Find in Transcripts...",         "Clip", {} },
            { Cmd::transcriptLane,        "Transcription Lane",             "Clip", {} },
            // Tonkori Immersive (Build 53; MainImmersive.inc)
            { Cmd::immMakeObject,  "Make Object",                    "Track", {} },
            { Cmd::immMakeAmbi,    "Make Ambisonic Bed",             "Track", {} },
            { Cmd::importBFormat,  "Import B-format (ambiX or FuMa)...", "File", {} },
            { Cmd::exportBFormat,  "Export B-format...",             "File", {} },
            { Cmd::convertToAmbi,  "Convert to Ambisonics...",       "File", {} },
            { Cmd::immPanner,      "Tonkori Immersive Panner...",    "Track", {} },
            { Cmd::immRemove,      "Remove from Tonkori Immersive",  "Track", {} },
            { Cmd::immMonitor,     "Tonkori Immersive Monitor",      "Track", {} },
            { Cmd::immMakeBed0 + 0, "Make Bed: 2.0", "Track", {} },
            { Cmd::immMakeBed0 + 1, "Make Bed: 5.1", "Track", {} },
            { Cmd::immMakeBed0 + 2, "Make Bed: 7.1", "Track", {} },
            { Cmd::immMakeBed0 + 3, "Make Bed: 5.1.4", "Track", {} },
            { Cmd::immMakeBed0 + 4, "Make Bed: 7.1.4", "Track", {} },
            { Cmd::immMakeBed0 + 5, "Make Bed: 9.1.4", "Track", {} },
            { Cmd::immMakeBed0 + 6, "Make Bed: 9.1.6", "Track", {} },
            { Cmd::immMakeBed0 + 7, "Make Bed: 22.2", "Track", {} },
            // Window configurations (Build 52; MainWindowConfigs.inc)
            { Cmd::windowConfigRecall1 + 0, "Recall Window Configuration 1", "Window", {} },
            { Cmd::windowConfigStore1 + 0,  "Store Window Configuration 1",  "Window", {} },
            { Cmd::windowConfigRecall1 + 1, "Recall Window Configuration 2", "Window", {} },
            { Cmd::windowConfigStore1 + 1,  "Store Window Configuration 2",  "Window", {} },
            { Cmd::windowConfigRecall1 + 2, "Recall Window Configuration 3", "Window", {} },
            { Cmd::windowConfigStore1 + 2,  "Store Window Configuration 3",  "Window", {} },
            { Cmd::windowConfigRecall1 + 3, "Recall Window Configuration 4", "Window", {} },
            { Cmd::windowConfigStore1 + 3,  "Store Window Configuration 4",  "Window", {} },
            { Cmd::windowConfigRecall1 + 4, "Recall Window Configuration 5", "Window", {} },
            { Cmd::windowConfigStore1 + 4,  "Store Window Configuration 5",  "Window", {} },
            { Cmd::windowConfigRecall1 + 5, "Recall Window Configuration 6", "Window", {} },
            { Cmd::windowConfigStore1 + 5,  "Store Window Configuration 6",  "Window", {} },
            { Cmd::windowConfigRecall1 + 6, "Recall Window Configuration 7", "Window", {} },
            { Cmd::windowConfigStore1 + 6,  "Store Window Configuration 7",  "Window", {} },
            { Cmd::windowConfigRecall1 + 7, "Recall Window Configuration 8", "Window", {} },
            { Cmd::windowConfigStore1 + 7,  "Store Window Configuration 8",  "Window", {} },
            { Cmd::windowConfigRecall1 + 8, "Recall Window Configuration 9", "Window", {} },
            { Cmd::windowConfigStore1 + 8,  "Store Window Configuration 9",  "Window", {} },
            { Cmd::windowConfigRecall1 + 9, "Recall Window Configuration 10", "Window", {} },
            { Cmd::windowConfigStore1 + 9,  "Store Window Configuration 10",  "Window", {} },

            // Video (Build 57)
            { Cmd::videoTracksWindow,     "Video Tracks...",                "Window", {} },
            { Cmd::videoUniverse,         "Video Universe",                 "Window", {} },
            { Cmd::videoMonitor,          "Video Monitor",                  "Window", {} },
            { Cmd::newVideoTrack,         "New Video Track",                "Window", {} },
            { Cmd::addVideoClip,          "Add Video Clip at Playhead...",  "Window", {} },
            { Cmd::splitVideoClip,        "Split Video Clip at Playhead",   "Window", {} },
            { Cmd::exportBroadcastMxf,    "Export Broadcast MXF (IMX, DNxHD 440)...", "File", {} },
            // Tonkori Immersive phase 6 (Build 54, lane B)
            { Cmd::immersiveMonitorSection, "Tonkori Immersive Monitor Section", "Window", {} },
        };
        return t;
    }

    // Range edits act on what plays (the main lane); take lanes are edited by comping.
    juce::Array<te::Clip*> mainClips (te::ClipTrack& t) { return tonkori::takes::clipsOnLane (t, 0); }

    const CommandDef* findCommand (juce::CommandID id)
    {
        for (auto& c : commandTable())
            if (c.id == id) return &c;
        return nullptr;
    }
}

#include "script/CommandIds.inc"

namespace
{
    /** Export Mix's formats as macros and scripts name them: one word each (ALAC and AAC share the .m4a extension). */
    juce::String exportFormatKey (tonkori::codec::Kind k)
    {
        using K = tonkori::codec::Kind;
        switch (k)
        {
            case K::wav: return "wav";     case K::aiff: return "aiff";  case K::caf: return "caf";   case K::flac: return "flac";
            case K::alac: return "alac";   case K::aac: return "aac";    case K::mp3: return "mp3";   case K::vorbis: return "ogg";
            case K::opus: return "opus";
            default: break;
        }
        return tonkori::codec::formatFor (k).extension;
    }
}

//==============================================================================
MainComponent::MainComponent()
{
    // Crash reports, and faults inside plug-ins contained (see safety/Safety.h)
    tonkori::safety::installCrashHandling (ProjectInfo::versionString);
    if (auto* ui = dynamic_cast<TonkoriUIBehaviour*> (&engine.getUIBehaviour())) ui->focusedEdit = [this] { return edit.get(); };
    // a session asked for while a job ran opens once the last job has ended (loadEdit)
    tonkori::afterJobs() = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        juce::MessageManager::callAsync ([safe]
        {
            if (safe == nullptr || ! safe->pendingOpen.has_value() || tonkori::jobRunning()) return;
            const auto f = *std::exchange (safe->pendingOpen, std::nullopt);
            safe->loadEdit (f);
        });
    };
    const auto lastRun = tonkori::safety::previousRun();
    tonkori::safety::note ("Launched " + tonkori::build::describe (ProjectInfo::versionString));
    if (juce::SystemStats::getEnvironmentVariable ("TONKORI_NO_WATCHDOG", {}).isEmpty())
        watchdog = std::make_unique<tonkori::safety::Watchdog>();
    clickRecorder = std::make_unique<tonkori::safety::ClickRecorder>();
    tonkori::platform::keepAwakeForAudio();                        // no App Nap: timers, meters and the watchdog keep time
    te::ExternalPlugin::crashCallback() = [this] (te::ExternalPlugin& p) { onPluginCrashed (p); };

    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
    juce::Typeface::clearTypefaceCache();                          // the bundled faces from now on
    applyReadingPrefs();                                           // text size, interface zoom, material
    tonkori::net::loadSwitch (props());                            // Unplugged stays on across launches: known before anything could go out
    tonkori::ui::themes::apply (getTheme(), lookAndFeel);
    tonkori::automation::followsClips() = props().getBoolValue ("tkAutomationFollowsClips", true);
    tonkori::automation::onClips() = props().getBoolValue ("tkEnvelopesOnClips", true);
    themeWatcher = std::make_unique<tonkori::ui::themes::Watcher> (lookAndFeel, [this] { return getTheme(); },
                                                                   [this] { themeChanged(); });
    skinLight.context = [this] { return edit ? edit->getCurrentPlaybackContext() : nullptr; };
    skinLight.position = [this] { return edit ? edit->getTransport().getPosition().inSeconds() : 0.0; };
    skinLight.length = [this] { return edit ? edit->getLength().inSeconds() : 1.0; };
    addAndMakeVisible (skinLight);
    tonkori::ui::splash::step ("Audio engine", 0.25f);
    tonkori::EngineProfile::applyGlobal();
    tonkori::EngineProfile::applyToEngine (engine);                // 64-bit float summing
    tonkori::power::applyReadAhead (engine);                       // audio files read ahead from memory (more with more)
    engine.getPropertyStorage().setProperty (te::SettingID::freezePoint, (int) te::FreezePointPlugin::preFader);   // freeze up to the fader

    addAndMakeVisible (statusBar);
    engine.getDeviceManager().addChangeListener (this);

    // Inputs: mono channels (MADI-friendly) unless set otherwise, all enabled, 32-bit float takes.
    configureInputs (true);
    applyMpeInputs();

    // Master loudness / true-peak tap on the final output.
    {
        auto tap = std::make_unique<tonkori::ui::OutputTap>();
        outputTap = tap.get();
        engine.getDeviceManager().setGlobalOutputAudioProcessor (std::move (tap));
        loudnessHub.setTap (outputTap);
        updateTapChannels();
    }

    // The robot tester runs on a virtual audio device (no interface needed).
    if (tonkori::testing::robotActive())
    {
        auto& dm = engine.getDeviceManager().deviceManager;
        dm.addAudioDeviceType (std::make_unique<tonkori::audio::VirtualAudioDeviceType>());
        dm.setCurrentAudioDeviceType ("Virtual", true);
    }

    // Plug-ins are scanned in a separate process: a crashing plug-in can't take the session down.
    tonkori::ui::splash::step ("Plug-ins", 0.4f);
    engine.getPluginManager().knownPluginList.setCustomScanner (std::make_unique<tonkori::scan::OutOfProcessScanner>());
    // Tonkori's own processors: hosted through their own plug-in format, always in the list.
    engine.getPluginManager().pluginFormatManager.addFormat (std::make_unique<tonkori::fx::Format>());
    if (const auto lf = props().getValue ("tkLibraryFolder"); lf.isNotEmpty() && juce::File::isAbsolutePath (lf) && juce::File (lf).isDirectory())
        tonkori::library::configuredFolder() = juce::File (lf);    // Settings > Library (Build 52)
    engine.getPluginManager().pluginFormatManager.addFormat (std::make_unique<tonkori::sandbox::Format>());
    tonkori::sandbox::RemoteInstance::onStopped() = [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::String& name)
    {
        if (safe != nullptr)
            safe->statusBar.flashMessage (name + " stopped in its own process; Tonkori plays on and the insert lets the sound through. Restart it from its menu or its window.");
        tonkori::safety::note ("Plug-in in its own process stopped: " + name);
    };
    // a key the plug-in did not use, pressed in its helper's window, runs its command here (Space plays)
    tonkori::sandbox::RemoteInstance::onKey() = [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::KeyPress& k)
    {
        if (safe != nullptr)
            if (auto* keys = tonkori::keys::appShortcuts()) keys->keyPressed (k, safe.getComponent());
    };
    // Command-Q with a helper's window in front was meant for Tonkori
    tonkori::sandbox::RemoteInstance::onQuitAsked() = [] { if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit(); };
    // the helper's window is asked for: its process comes to the front; it closes: Tonkori does
    tonkori::sandbox::RemoteInstance::bringToFront() = [] (int pid)
    {
        if (pid > 0) tonkori::platform::activateApp (pid);
        else juce::Process::makeForegroundProcess();
    };
    // the plug-in's window closed in the helper: its editor here (a note that it runs in a helper) closes with it
    tonkori::sandbox::RemoteInstance::onWindowClosed() = [safe = juce::Component::SafePointer<MainComponent> (this)] (tonkori::sandbox::RemoteInstance& r)
    {
        if (safe == nullptr || safe->edit == nullptr) return;
        for (auto* p : te::getAllPlugins (*safe->edit, true))
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p); ext != nullptr && ext->getAudioPluginInstance() == &r)
                tonkori::ui::hidePluginWindow (*p);
    };
    // what the helpers do (starts, loads, stops, what went wrong), beside the crash reports
    tonkori::sandbox::setLogFile (tonkori::safety::logsFolder().getChildFile ("plug-in helpers.txt"));
    tonkori::sandbox::clearLeftovers();                              // what a Tonkori that crashed left of its helpers
    // the engine ships this one without registering it (Tonkori Built-in > Engine classics > Impulse response)
    engine.getPluginManager().createBuiltInType<te::ImpulseResponsePlugin>();
    tonkori::immersive::engine::registerTypes (engine);           // Tonkori Immersive's Object, Bed and Monitor (Build 53)
    tonkori::immersive::engine::registerAmbisonicType (engine);   // and the Ambisonic Bed (Build 55)
    tonkori::immersive::headphones::registerType (engine);         // and the headphones beside the speakers (lane D)
    installImmersivePanner();                                      // the Object plug-in's window (Build 54)
    tonkori::ui::splash::step ("Tonkori processors", 0.55f);
    tonkori::fx::registerAll (engine.getPluginManager().knownPluginList);
    pluginService = std::make_unique<tonkori::plugins::Service> (engine);
    meterHub = std::make_unique<tonkori::ui::MeterHub> (engine);
    spectralCache = std::make_unique<tonkori::ui::spectral::Cache> (engine);
    spectralCache->addChangeListener (this);
    engine.getDeviceManager().deviceManager.addAudioCallback (&bgRecorder);
    engine.getDeviceManager().deviceManager.addAudioCallback (&recorderBank);   // Record > Recorders
    engine.getDeviceManager().deviceManager.addAudioCallback (&clockWatch);   // the interface's clock, against the Mac's
    sync = std::make_unique<tonkori::sync::SyncController> (engine, props());
    setUpMidiControl();                                            // MIDI learn and MIDI clock out (lane D)
    setUpSurfaces();                                               // control surfaces (Build 56)
    statusBar.syncText = [this] { return syncStatusText(); };
    bgRecorder.onProblem = [this] (const juce::String& what)
    {
        statusBar.flashMessage (what);
        if (! tonkori::testing::robotActive())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Background recording", what);
        menuItemsChanged();
    };
    if (props().getBoolValue ("tkBgRecOn", false))
        juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe) safe->setBackgroundRecording (true); });
    if (! tonkori::testing::robotActive())                         // once a month, and only when Tonkori LLM is in use: is there a newer model? (never with Unplugged on)
        juce::Timer::callAfterDelay (90000, [safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe) safe->lookForNewerModels(); });
    if (! tonkori::testing::robotActive())
        juce::Timer::callAfterDelay (2500, [safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe) safe->checkForNewPlugins(); });
    else
        juce::Timer::callAfterDelay (2000, [safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe) safe->robot = tonkori::testing::makeRobot (*safe); });

    // The Actions list, macros, scripts and extensions: before the keys, so a key given to a macro, a script or an
    // extension's action is put back with the others (MainScripting.inc)
    setUpScripting();

    // Shortcut set (Ableton Live by default) and transport preferences.
    {
        const auto id = props().getValue ("tkKeyProfile", "ableton");
        for (int i = 0; i < tonkori::keys::profileNames().size(); ++i)
            if (tonkori::keys::profileId ((tonkori::keys::Profile) i) == id) keyProfile = (tonkori::keys::Profile) i;
        preRollSeconds = props().getDoubleValue ("tkPreRoll", 2.0);
        postRollSeconds = props().getDoubleValue ("tkPostRoll", 1.0);
        preRollOn = props().getBoolValue ("tkPreRollOn", false);
        postRollOn = props().getBoolValue ("tkPostRollOn", false);
    }
    commandManager.setFirstCommandTarget (this);
    applyKeyProfile (keyProfile, true);
    addKeyListener (commandManager.getKeyMappings());
    tonkori::keys::appShortcuts() = commandManager.getKeyMappings();     // plug-in windows run the keys the menu bar leaves alone
    startTimerHz (30);
    setWantsKeyboardFocus (true);

    // Reopen the last session: the recent list first, else the newest session in the folder.
    auto folder = getSessionsFolder();
    juce::File recent;
    for (auto& path : juce::StringArray::fromLines (props().getValue ("tkRecentSessions")))
        if (juce::File (path).existsAsFile() && tonkori::session::isSessionFile (juce::File (path))) { recent = juce::File (path); break; }
    if (recent == juce::File()) recent = tonkori::session::newestIn (folder);
    tonkori::ui::splash::step ("Session", 0.7f);
    loadEdit (recent.existsAsFile() ? recent
                                    : folder.getNonexistentChildFile ("Untitled", tonkori::session::extension, false));
    juce::Timer::callAfterDelay (900, [safe = juce::Component::SafePointer<MainComponent> (this), lastRun]
    {
        if (safe != nullptr) safe->offerRecoveryIfNeeded (lastRun);
    });

   #if JUCE_MAC
    {
        // The app menu (Tonkori DAW) holds the settings, as on every Mac app.
        juce::PopupMenu appMenu;
        appMenu.addCommandItem (&commandManager, Cmd::aboutTonkori);
        appMenu.addSeparator();
        appMenu.addCommandItem (&commandManager, Cmd::settings);
        appMenu.addCommandItem (&commandManager, Cmd::latencySettings);
        appMenu.addCommandItem (&commandManager, Cmd::shortcutSettings);
        juce::MenuBarModel::setMacMainMenu (this, &appMenu);
    }
   #endif
    setApplicationCommandManagerToWatch (&commandManager);

    tonkori::ui::splash::step ("Interface", 0.85f);
    setSize (1480, 900);
    floatingLevels = std::make_unique<tui::FloatingLevels> (*this);   // the other windows above this one while Tonkori is in front
    totalMix = std::make_unique<tonkori::hw::TotalMixBridge> (engine, props(), [this] { return edit.get(); });
    startKompleteKontrol();
    tonkori::fx::spaceCaptureHook() = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr) safe->showCaptureWindow (true);
    };
    installMiniatureHooks();
    totalMix->sessionOpened();
}

MainComponent::~MainComponent()
{
    // The menu bar model (a base class) outlives the command manager (a member) and would reach
    // for it from its destructor: let go now.
    setApplicationCommandManagerToWatch (nullptr);
    tonkori::keys::appShortcuts() = nullptr;                     // (plug-in windows still open must not reach for it)
    if (auto* ui = dynamic_cast<TonkoriUIBehaviour*> (&engine.getUIBehaviour())) ui->focusedEdit = nullptr;
    tonkori::afterJobs() = nullptr;
    robot = nullptr;
    actionsWindow = nullptr;
    scriptConsoleWindow = nullptr;
    scripting = nullptr;                 // the script worker stops first: what it would still ask of the session is dropped
    shuttle = nullptr;
    jogWheel = nullptr;
    trackListWindow = nullptr;
    groupsListWindow = nullptr;
    clipListToolWindow = nullptr;
    contentBrowserWindow = nullptr;
    clipLauncherWindow = nullptr; sketchWindow = nullptr;
    sharedProjectWindow = nullptr; sharedAudition = nullptr;
    routingWindow = nullptr;
    referenceWindow = nullptr;
    immersiveWindow = nullptr;
    linkFollower = nullptr;
    abletonLinkSync = nullptr;
    clearProcessChain();
    autoPass = nullptr;
    if (listenOverlay) toggleListen();
    skinLight.shutdown();
    tonkori::fx::spaceCaptureHook() = nullptr;
    removeMiniatureHooks();
    captureWindow = nullptr;
    totalMixWindow = nullptr;
    kompleteKontrol = nullptr;           // says goodbye to the keyboard while the session is still here
    totalMix = nullptr;                  // puts back every TotalMix send it raised, while the session is still here
    statusBar.syncText = nullptr;
    sync = nullptr;                      // before the session and the devices go
    surfacesWindow = nullptr;
    surfaceManager = nullptr;            // closes the surfaces' ports, before MIDI learn and the session go
    midiLearnWindow = nullptr;
    midiClockWindow = nullptr;
    midiLearn = nullptr;                 // takes MIDI learn's filter off the engine's inputs, before the session goes
    te::ExternalPlugin::crashCallback() = nullptr;
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    stopTimer();
    settingsWindow = nullptr;
    aboutWindow = nullptr;
    meterBridgeWindow = nullptr;
    floatingLevels = nullptr;
    transportWindow = nullptr;
    mixerWindow = nullptr;
    mixer = nullptr;
    meterHub = nullptr;
    takeLogWindow = nullptr;
    notesPad = nullptr; notesWindow = nullptr;
    midiEditorWindow = nullptr;
    clipDock = nullptr;
    engine.getDeviceManager().deviceManager.removeAudioCallback (&bgRecorder);
    engine.getDeviceManager().deviceManager.removeAudioCallback (&recorderBank);
    recorderBank.stop();
    tonkori::rec::Bank::waitForFinishing (30000);                  // a pass stopped just before quitting: its files get their headers
    recordersWindow = nullptr;
    engine.getDeviceManager().deviceManager.removeAudioCallback (&clockWatch);
    bgRecorder.stopRecording();
    if (spectralCache) spectralCache->removeChangeListener (this);
    tonkori::plugins::ui::scanWindow() = nullptr;
    tonkori::plugins::ui::managerWindow() = nullptr;
    tonkori::plugins::ui::searchWindow() = nullptr;
    pluginService = nullptr;
    loudnessWindow = nullptr;
    videoWindow = nullptr;
    closeVideoTrackWindows();
    closeImmersiveMonitorSection();
    markerWindow = nullptr;
    cdWindow = nullptr;
    cdContent = nullptr;
    closeImmersiveLoadTest();
    benchmarkWindow = nullptr;               // a run plays a session of its own: before the engine goes
    videoThumbs = nullptr;
    loudnessHub.setTap (nullptr);
    loudnessHub.setEdit (nullptr);
    engine.getDeviceManager().setGlobalOutputAudioProcessor (nullptr);
    saveCurrentEdit();
    engine.getDeviceManager().removeChangeListener (this);
    transportWindow = nullptr;
    mixerWindow = nullptr;
    mixer = nullptr;
    inspector = nullptr;
    arrange = nullptr;
    toolbar = nullptr;
    view = nullptr;
    spectralCache = nullptr;
    insertPoint = nullptr;
    freezeGuard = nullptr;                  // it listens to the session: before the session goes
    powerWindow = nullptr;
    performanceWindow = nullptr;            // it reads the session's tracks
    assistantWindow = nullptr;              // its tools reach into the session
    closeLlm();                             // and Tonkori LLM's helper with it
    saveWatch = nullptr;                    // it listens to the session too
    padLauncher = nullptr;                  // its lights go out; it plays the session's slots
    slotRecorder = nullptr;                 // it listens to the session's transport
    sameClips = nullptr;                    // and so do the clips in two places
    busNames = nullptr;
    notesDock = nullptr;                    // it draws from what the keeper found
    layerFinder = nullptr; spectralWindow = nullptr; spectralKeeper = nullptr;
    takeAbsorber = nullptr;                 // it listens to the session's transport
    edit = nullptr;
    {
        // temporary files go at quit, but a frozen track's audio stays (in its session's folder
        // under the temporary folder), so it is still frozen the next time; old ones go after 60 days
        const auto temp = engine.getTemporaryFileManager().getTempDirectory();
        const auto stale = juce::Time::getCurrentTime() - juce::RelativeTime::days (60);
        for (auto& f : temp.findChildFiles (juce::File::findFiles, true))
            if (! (f.getFileName().startsWith ("trackFreeze_") && f.getLastModificationTime() > stale))
                f.deleteFile();
        for (auto& d : temp.findChildFiles (juce::File::findDirectories, false))
            if (d.getNumberOfChildFiles (juce::File::findFilesAndDirectories, "*") == 0) d.deleteFile();
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    clickRecorder = nullptr;
    watchdog = nullptr;
    tonkori::safety::note ("Clean quit");
    tonkori::safety::markCleanExit();          // last: a crash while shutting down is still found at the next launch
}

void MainComponent::parentHierarchyChanged()
{
    if (auto* top = getTopLevelComponent(); top != nullptr && top != this)
    {
        top->removeKeyListener (commandManager.getKeyMappings());
        top->addKeyListener (commandManager.getKeyMappings());
    }
}

//==============================================================================
juce::File MainComponent::getSessionsFolder()
{
    auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                .getChildFile ("Tonkori DAW").getChildFile ("Sessions");
    d.createDirectory();
    return d;
}

juce::File MainComponent::getSessionAudioFolder() const
{
    if (edit == nullptr) return getSessionsFolder();
    auto f = edit->editFileRetriever();
    auto d = f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension() + " Audio");
    d.createDirectory();
    return d;
}

void MainComponent::saveCurrentEdit()
{
    if (edit == nullptr) return;
    keepSessionNotes();
    te::EditFileOperations ops (*edit);
    {
        tonkori::savepoint::Watch::Quiet quiet (saveWatch.get());  // what the save writes is not an edit
        ops.save (true, true, false);
    }
    savePoint.noteSaved (*edit);                                   // Save greys, "Edited" goes, until the next change
    updateWindowTitle();
    if (ops.getEditFile().existsAsFile())
        tonkori::platform::showFileExtension (ops.getEditFile().getFullPathName().toStdString());
}

bool MainComponent::isReadableSession (const juce::File& f, juce::String& why)
{
    if (! f.existsAsFile()) { why = "it doesn't exist"; return false; }
    if (f.getSize() == 0) { why = "the file is empty"; return false; }
    auto xml = juce::parseXML (f);
    if (xml == nullptr) { why = "it can't be read (damaged, or not a session)"; return false; }
    if (! xml->hasTagName ("EDIT")) { why = "it isn't a session file"; return false; }
    return true;
}

void MainComponent::loadEdit (const juce::File& requested)
{
    // A job running behind its progress window (a render, an export) still uses this session: opening another now
    // would free what it is using (chaos run 251: a session opened during Export Stems). The open waits for the job.
    if (tonkori::jobRunning())
    {
        pendingOpen = requested;
        statusBar.flashMessage ("Opens " + (requested == juce::File() ? juce::String ("the new session") : requested.getFileName()) + " when the job in progress ends");
        return;
    }
    auto file = requested;
    juce::String note;
    auto refuse = [this] (const juce::File& f, const juce::String& why)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open Session",
            "Can't open " + f.getFileName() + ": " + why + ".\n\nThe file is left untouched" + (edit != nullptr ? juce::String (", and the current session stays open.") : juce::String (".")));
    };

    // Sessions from before .tki (and files whose extension went missing): a .tki copy beside the original
    if (file.existsAsFile() && ! file.hasFileExtension ("tki"))
    {
        juce::String why;
        if (! isReadableSession (file, why)) { refuse (file, why); if (edit != nullptr) return; file = juce::File(); }
        else
        {
            const auto tki = file.withFileExtension (tonkori::session::extension);
            if (! tki.existsAsFile())
            {
                if (! file.copyFileTo (tki)) { refuse (file, "a .tki copy couldn't be written beside it"); if (edit != nullptr) return; file = juce::File(); }
                else note = "Converted " + file.getFileName() + " to " + tki.getFileName() + " (the original is kept)";
            }
            else note = "Opened " + tki.getFileName() + ", the .tki version of " + file.getFileName();
            if (file != juce::File()) file = tki;
        }
    }
    if (file != juce::File() && ! file.existsAsFile() && ! file.hasFileExtension ("tki")) file = file.withFileExtension (tonkori::session::extension);

    // A session that can't be read is never loaded (loading would turn it into an empty session and save over it).
    if (file.existsAsFile())
    {
        juce::String why;
        if (! isReadableSession (file, why))
        {
            refuse (file, why);
            if (edit != nullptr) return;
            file = juce::File();
        }
    }
    if (file == juce::File()) file = getSessionsFolder().getNonexistentChildFile ("Untitled", tonkori::session::extension, false);

    auto next = file.existsAsFile() ? te::loadEditFromFile (engine, file) : te::createEmptyEdit (engine, file);
    if (next == nullptr)
    {
        refuse (file, "the engine couldn't load it");
        if (edit != nullptr) return;
        next = te::createEmptyEdit (engine, getSessionsFolder().getNonexistentChildFile ("Untitled", tonkori::session::extension, false));
    }
    tonkori::session::keepUndoSteps (*next);        // 200 steps, not the engine's 30 (group 223)

    if (scripting != nullptr && edit != nullptr) scripting->sessionClosed();
    if (! skipSaveOnLoad) saveCurrentEdit();
    skipSaveOnLoad = false;
    noteRecentSession (file);
    tonkori::safety::note ("Open session " + file.getFullPathName());
    tonkori::safety::markRunning (file);
    selectionManager.deselectAll();
    if (sync) sync->setEdit (nullptr);
    midiControlSessionClosing();
    if (surfaceManager != nullptr) surfaceManager->setEdit (nullptr);
    slotRecorder = nullptr;
    sameClips = nullptr;
    busNames = nullptr;
    notesDock = nullptr;                    // it draws from what the keeper found
    layerFinder = nullptr; spectralWindow = nullptr; spectralKeeper = nullptr;
    statusBar.setEdit (nullptr);
    statusBar.setInsertMarkerSource (nullptr);

    // Keep display preferences across sessions.
    tui::TimeFormat fmt = tui::TimeFormat::barsBeats;
    int fps = 4;
    bool showInspector = true, showMixer = false;
    if (view) { fmt = view->timeFormat; fps = view->fpsIndex; showInspector = view->showInspector; showMixer = view->showMixer; }

    // the floating windows show this session: they go with it (and come back with the next)
    transportWindow = nullptr;
    mixerWindow = nullptr;
    mixer = nullptr;
    inspector = nullptr;
    arrange = nullptr;
    toolbar = nullptr;
    videoWindow = nullptr;
    closeVideoTrackWindows();
    closeImmersiveMonitorSection();
    markerWindow = nullptr;
    cdWindow = nullptr;
    cdContent = nullptr;
    midiEditorWindow = nullptr;
    if (clipDock != nullptr) { clipDock->setVisible (false); clipDock->setEditor (nullptr); }
    loudnessWindow = nullptr;
    keepSessionNotes();
    notesPad = nullptr; notesWindow = nullptr;                                     // the notes are the session's
    const bool takeLogWasOpen = takeLogWindow != nullptr && takeLogWindow->isVisible();
    takeLogWindow = nullptr;                    // it reads the session it was opened on: never outlive it
    tonkori::plugins::ui::searchWindow() = nullptr;   // the Insert Plug-in palette chose for this session's tracks
    videoThumbs = nullptr;
    loudnessHub.setEdit (nullptr);
    if (view) view->removeChangeListener (this);
    view = nullptr;
    insertPoint = nullptr;

    if (edit != nullptr)
    {
        edit->getTransport().removeChangeListener (this);
        edit->getTransport().stop (false, true);
        for (auto* p : te::getAllPlugins (*edit, true))
            if (p->windowState != nullptr) p->windowState->hideWindowForShutdown();      // hidden ones too (closing keeps editors)
    }

    shuttle = nullptr;                                             // they move the old session's transport
    jogWheel = nullptr;
    trackListWindow = nullptr;                                     // it lists the old session's tracks
    groupsListWindow = nullptr;                                    // it lists the old session's groups
    clipListToolWindow = nullptr;                                  // it lists the old session's clips
    contentBrowserWindow = nullptr;                                // it inserts into the old session
    clipLauncherWindow = nullptr; sketchWindow = nullptr;          // they play the old session's slots
    sharedProjectWindow = nullptr;                                 // and this one is about the project it belonged to
    routingWindow = nullptr;                                       // it shows the old session's tracks
    referenceWindow = nullptr;
    immersiveWindow = nullptr;                                     // it edits the old session's layout
    ++referenceLoads.now->turn;                                            // one still being read was for the session that goes
    if (outputTap != nullptr) { outputTap->reference.listenB = false; outputTap->reference.setTrack (nullptr); }
    linkFollower = nullptr;                                        // it listens to the old session
    abletonLinkSync = nullptr;                                     // it is the old session's Link connection
    clearProcessChain();                                           // it holds a plug-in of the old session
    autoPass = nullptr; passWasPlaying = false;                    // it listens to the old session's parameters
    freezeGuard = nullptr;                                         // it listens to the old session
    powerWindow = nullptr;                                         // it shows the old session's tracks
    skinLight.detach();                                            // let go of the old session's playback context first
    if (listenOverlay) toggleListen();
    skinLight.clearOvers();
    if (kompleteKontrol != nullptr) kompleteKontrol->getSurface().sessionClosing();   // its meters on the old session's tracks
    saveWatch.reset();                                             // it listens to the old session
    takeAbsorber.reset();                                          // it listens to the old session's transport
    edit = std::move (next);
    savePoint.forget();                                            // taken once the new session settles, clean
    saveWatch = std::make_unique<tonkori::savepoint::Watch> (*edit);
    takeAbsorber = std::make_unique<tonkori::takes::Absorber> (*edit);
    takeAbsorber->onNewClip = [this] (te::Clip& c)
    {
        c.state.setProperty ("tkRecordedAt", juce::Time::getCurrentTime().toISO8601 (true), nullptr);
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (&c)) mirrorNewTakes ({ ac->getOriginalFile() });
    };
    takeAbsorber->onFiled = [this] (int) { statusBar.flashMessage ("Take kept on a new lane (L on the track shows the takes)"); if (view) view->changed(); };
    savePoint.attach (*edit);                                      // a plug-in's report counts only if its settings changed

    edit->playInStopEnabled = true;
    edit->getTransport().addChangeListener (this);
    edit->getTransport().ensureContextAllocated();
    insertPoint = std::make_unique<te::EditInsertPoint> (*edit);
    freezeGuard = std::make_unique<tonkori::power::FreezeGuard> (*edit);
    freezeGuard->onUnfrozen = [this] (const juce::String& name) { statusBar.flashMessage (name + " unfrozen: it was edited, so its plug-ins are on again"); };
    freezeGuard->onBusUnfrozen = [this] (const juce::String& bus, const juce::String& feeder)
    {
        statusBar.flashMessage (bus + " unfrozen: " + (feeder.isNotEmpty() ? feeder + ", which plays into it," : juce::String ("what plays into it"))
                                + " changed, so it plays live again");
        if (view) view->changed();
    };
    freezeGuard->onRefrozen = [this] (const juce::String& line) { statusBar.flashMessage (line); if (view) view->changed(); };

    if (te::getAudioTracks (*edit).isEmpty())
        edit->ensureNumberOfAudioTracks (2);

    tonkori::EngineProfile::applyToEdit (*edit);
    tonkori::automodes::settleOnOpen (*edit);                     // Read unless the session chose a mode (faders keep what is set)
    // Build 71: a session opens exactly as saved; an effect resting off the graph shows Bypass in its window when the
    // window opens (tonkori::bypass::connect)
    {
        juce::StringArray names;
        for (auto* p : te::getAllPlugins (*edit, false))
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                names.add (ext->getName() + (ext->getAudioPluginInstance() == nullptr ? " (not loaded)" : ""));
        if (! names.isEmpty()) tonkori::safety::note ("Session plug-ins: " + names.joinIntoString (", "));
    }
    bestResampling = std::make_unique<tonkori::BestResampling> (*edit);
    linkFollower = std::make_unique<tonkori::links::Follower> (*edit, &selectionManager);
    abletonLinkSync = std::make_unique<tonkori::linksync::Sync> (*edit);
    abletonLinkSync->onPeersChanged = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr || safe->abletonLinkSync == nullptr || ! safe->abletonLinkSync->isEnabled()) return;
        const auto n = safe->abletonLinkSync->peers();
        safe->statusBar.flashMessage ("Ableton Link: " + (n == 0 ? juce::String ("no other Link apps on the network yet") : juce::String ((int) n) + (n == 1 ? " other app" : " other apps")
                                      + " sharing tempo, beat phase and start and stop"));
        safe->menuItemsChanged();
    };
    if (! edit->state.hasProperty (tonkori::tc::ids::rate))       // sessions from before per-session timecode
        tonkori::tc::setRate (*edit, tonkori::tc::defaultRate (&props()), nullptr);
    stopPosition = edit->getTransport().getPosition();
    saveCurrentEdit();

    view = std::make_unique<tui::ViewState> (*edit, selectionManager);
    view->timeFormat = fmt;
    view->fpsIndex = fps;
    view->showInspector = showInspector;
    view->showMixer = showMixer;
    view->consoleView = props().getBoolValue ("tkConsoleView", false);
    for (auto* t : te::getAllTracks (*edit)) view->tracksAsOpened.add (t->itemID);   // the console adds nothing to these on its own
    view->insertMarker = stopPosition;
    view->say = [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::String& m) { if (safe != nullptr) safe->statusBar.flashMessage (m); };
    view->showCd = tonkori::cdlayout::find (*edit).isValid();
    view->addChangeListener (this);

    view->loudness = &loudnessHub;
    view->meters = meterHub.get();
    if (meterHub != nullptr && edit->state.hasProperty (tonkori::templates::meterReferenceId))        // a session that keeps its own reference level
        meterHub->setReference ((float) (double) edit->state[tonkori::templates::meterReferenceId]);
    view->spectralCache = spectralCache.get();
    tonkori::ui::spectral::inSpectra() = props().getBoolValue ("tkSpectraColours", true);
    view->waveMode = (tonkori::ui::spectral::Mode) juce::jlimit (0, 2, props().getIntValue ("tkWaveColours", 1));
    loudnessHub.setEdit (edit.get());
    // the session's reference recording (Window > Reference Strip)
    if (const auto r = edit->state.getChildWithName ("TKREFERENCE"); r.isValid())
        loadReference (juce::File (r["file"].toString()), (double) r.getProperty ("offset", 0.0), (bool) r.getProperty ("match", true));
    // a session from a build with Tonkori Immersive: say what this build cannot play (Build 52 knows no scene schema)
    if (const auto said = tonkori::immersive::scene::unreadableMessage (*edit, 0); said.isNotEmpty())
        statusBar.flashMessage (said);
    videoWindow = nullptr;
    closeVideoTrackWindows();
    closeImmersiveMonitorSection();
    markerWindow = nullptr;
    cdWindow = nullptr;
    cdContent = nullptr;
    attachSessionVideo();
    // Capture MIDI keeps two minutes of every MIDI input (its buffers come with the session's inputs)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe) safe->setMidiCaptureLength(); });

    buildEditWindow();
    if (sync) sync->setEdit (edit.get());
    midiControlSessionOpened();
    if (surfaceManager != nullptr) surfaceManager->setEdit (edit.get());
    sameClips = std::make_unique<tonkori::same::Mirror> (*edit);
    slotRecorder = std::make_unique<tonkori::launcher::SlotRecorder> (*edit);
    slotRecorder->onProblem = [this] (const juce::String& s) { statusBar.flashMessage (s); };
    makePadLauncher();
    busNames = std::make_unique<tonkori::routing::BusNames> (*edit);
    spectralSessionOpened();
    statusBar.setEdit (edit.get());
    statusBar.setInsertMarkerSource (&view->insertMarker);
    resized();
    if (takeLogWasOpen) showTakeLog();
    if ((bool) tonkori::sessionnotes::find (edit->state).getProperty (tonkori::sessionnotes::openId, false)) showSessionNotes (false);
    if (note.isNotEmpty()) statusBar.flashMessage (note);
    if (scripting != nullptr)
        scripting->sessionOpened (tonkori::ai::object ({ { "name", exportName() }, { "file", tonkori::session::editFile (*edit).getFullPathName() } }));
}

void MainComponent::buildEditWindow()
{
    tui::ToolbarCommands ids { Cmd::insertMarkerToStart, Cmd::playStop, Cmd::record, Cmd::loopOnOff, Cmd::punch,
                               Cmd::metronome, Cmd::follow, Cmd::toggleInspector, Cmd::toggleMixer, Cmd::settings,
                               Cmd::pluginList, Cmd::importAudio, Cmd::exportAudio, Cmd::toggleAutoFade, Cmd::collapseAllTracks };
    toolbar = std::make_unique<tui::Toolbar> (*view, commandManager, ids);
    arrange = std::make_unique<tui::ArrangeView> (*view);
    layersSessionOpened();
    inspector = std::make_unique<tui::Inspector> (*view);
    mixer = std::make_unique<tui::Mixer> (*view);

    arrange->onOpenFadeEditor = [this] (te::AudioClipBase& c, bool in, juce::Rectangle<int> area) { openFadeEditor (c, in, area); };
    arrange->onOpenCdWindow = [this] (int track) { showCdWindow (track); };
    view->onOpenCrossfade = [this] (te::AudioClipBase& a, te::AudioClipBase& b) { openCrossfadeEditor (a, b); };
    view->askClaude = [this] (te::Track* t, te::Clip* c, te::Plugin* p)
    {
        if (edit == nullptr) return;
        askClaudeAbout (p != nullptr ? tonkori::ai::daw::aboutPlugin (*edit, *p) : c != nullptr ? tonkori::ai::daw::aboutClip (*edit, *c)
                        : t != nullptr ? tonkori::ai::daw::aboutTrack (*edit, *t) : juce::String());
    };
    view->runCommand = [this] (const juce::String& name)
    {
        for (auto& d : commandTable())
            if (juce::String (d.name) == name) { commandManager.invokeDirectly (d.id, false); return; }
        jassertfalse;
    };
    view->openMidiEditor = [this] (te::MidiClip& c, int v) { openMidiEditor (c, v); };
    view->showClipInInspector = [this] (te::AudioClipBase& c)
    {
        selectionManager.selectOnly (&c);
        if (! view->showInspector) { view->showInspector = true; resized(); }
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe != nullptr && safe->inspector) safe->inspector->focusGainAndWarp(); });
    };
    view->addCommandItem = [this] (juce::PopupMenu& m, const juce::String& name)
    {
        for (auto& d : commandTable())
            if (juce::String (d.name) == name)
            {
                juce::ApplicationCommandInfo info (d.id);
                getCommandInfo (d.id, info);
                juce::PopupMenu::Item it (name);
                it.isEnabled = (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
                it.isTicked = (info.flags & juce::ApplicationCommandInfo::isTicked) != 0;
                juce::StringArray keys;
                for (auto& k : commandManager.getKeyMappings()->getKeyPressesAssignedToCommand (d.id)) keys.add (k.getTextDescriptionWithIcons());
                it.shortcutKeyDescription = keys.joinIntoString (", ");
                const auto id = d.id;
                it.action = [this, id] { commandManager.invokeDirectly (id, false); };
                m.addItem (std::move (it));
                return;
            }
        jassertfalse;
    };
    view->araEditors = [this]
    {
        // one entry per ARA editor (VST3 preferred: that is the format Tracktion's ARA host loads)
        juce::Array<juce::PluginDescription> out;
        for (auto& d : engine.getPluginManager().getARACompatiblePlugDescriptions())
        {
            bool dup = false;
            for (auto& o : out) if (o.name == d.name) { dup = true; if (d.pluginFormatName == "VST3") o = d; }
            if (! dup) out.add (d);
        }
        return out;
    };
    view->openSpectral = [this] (te::AudioClipBase& c) { showSpectralEditor (&c); };
    view->editWithARA = [this] (te::AudioClipBase& c, const juce::PluginDescription& d)
    {
        edit->getUndoManager().beginNewTransaction ("Edit with " + d.name);
        c.araPluginDescription = d;
        c.setTimeStretchMode (te::TimeStretcher::ara);
        if (! c.setupARA (false))
        {
            statusBar.flashMessage (d.name + " could not open this clip (ARA)");
            return;
        }
        te::showARAWindow (c);
        statusBar.flashMessage (c.getName() + " is now edited in " + d.name + " (ARA). Close the window to keep working; edits are saved with the session.");
    };
    view->stopARA = [this] (te::AudioClipBase& c)
    {
        if (! juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Stop ARA editing?",
                "The clip plays its original audio again and the " + c.araPluginDescription.get().name
                + " edits are removed (Undo brings them back).", "Stop", "Cancel", this, nullptr))
            return;
        edit->getUndoManager().beginNewTransaction ("Stop ARA editing");
        c.setTimeStretchMode (tonkori::stretch::algorithms().front().mode);
    };
    view->insertPluginOn = [this] (te::Track& t)
    {
        selectionManager.selectOnly (&t);
        insertPluginOnSelectedTrack();
    };
    arrange->onSpotClip = [this] (te::Clip& c) { spotClip (c); };
    arrange->onFilesDropped = [this] (const juce::StringArray& files, te::TimePosition t, te::AudioTrack* track)
    {
        // onto a track that holds something: there, and the tracks after it. Below the tracks, or into a
        // session with nothing in it yet, or onto a new session's empty track: a track for each file, named for its instrument
        bool sessionEmpty = true;
        for (auto* tr : te::getAudioTracks (*edit)) sessionEmpty = sessionEmpty && tr->getClips().isEmpty();
        if (track != nullptr && tonkori::groups::isGroup (*track))
        {
            // onto a group track (it holds no clips): a new track for each file, inside the group (as Live does)
            juce::Array<te::AudioTrack*> before;
            for (auto* tr : te::getAudioTracks (*edit)) before.add (tr);
            te::AudioTrack::Ptr group (track);
            dropAsTracks (files, t);
            for (auto* tr : te::getAudioTracks (*edit))
                if (! before.contains (tr) && tr != group.get()) tonkori::groups::join (*tr, *group);
            tonkori::groups::tidy (*edit);
            return;
        }
        if (track == nullptr || sessionEmpty || isUntouched (*track)) dropAsTracks (files, t);
        else importFiles (files, t, track);
    };

    addAndMakeVisible (*toolbar);
    addAndMakeVisible (*arrange);
    addChildComponent (*inspector);
    addChildComponent (*mixer);
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr) return;
        safe->placeMixer();
        if (safe->transportWanted) safe->showTransportWindow (true);
    });
    if (totalMix) totalMix->sessionOpened();        // its TotalMix snapshot, if it names one
}

//==============================================================================
// Floating mixer and transport

void MainComponent::setClassicConsole (bool on)
{
    if (view == nullptr || edit == nullptr) return;
    view->consoleView = on;
    props().setValue ("tkConsoleView", on);
    if (on)
    {
        // every channel gets its EQ and dynamics modules, switched out (nothing sounds different): one undo step
        edit->getUndoManager().beginNewTransaction ("Classic Console: EQ and dynamics on every channel");
        int modules = 0;
        for (auto* t : te::getAudioTracks (*edit)) modules += tonkori::console::preload (*t);
        view->showMixer = true;
        placeMixer();
        mixer->rebuildNow();                                       // the long strips now, so their height is known
        // a floating mixer as tall as the long strips need with every knob shown, or as the screen allows (it scrolls)
        if (mixerWindow != nullptr)
            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                const auto* content = mixerWindow->getContentComponent();
                const int chrome = content != nullptr ? mixerWindow->getHeight() - content->getHeight() : 0;
                const int tall = juce::jmin (juce::roundToInt (d->userBounds.getHeight()) - 60, mixer->consoleHeightNeeded() + chrome);
                if (mixerWindow->getHeight() < tall)
                    mixerWindow->setSize (juce::jmax (mixerWindow->getWidth(), juce::jmin (juce::roundToInt (d->userBounds.getWidth()) - 40, 104 * (te::getAudioTracks (*edit).size() + 1) + 140)),
                                          tall);
            }
        statusBar.flashMessage ("Classic Console: long strips" + (modules > 0 ? ", each with an EQ and a dynamics module (press IN to hear them)" : juce::String()));
    }
    else statusBar.flashMessage ("Mixer: tracks, buses and outputs in rows");
    view->changed();
    menuItemsChanged();
}

void MainComponent::placeMixer()
{
    if (view == nullptr || mixer == nullptr) { mixerWindow = nullptr; return; }
    const bool floating = view->showMixer && ! mixerDocked();
    if (floating)
    {
        if (mixerWindow == nullptr)
        {
            // closing: after the window's own handler returns (closing deletes the window)
            // the desk (Build 67) keeps its own window size: it wants room for its three bands
            const bool deskOn = ! view->consoleView;
            mixerWindow = std::make_unique<tui::FloatingWindow> ("Mixer", deskOn ? "tkDeskWindow" : "tkMixerWindow", props(), commandManager.getKeyMappings(),
                [safe = juce::Component::SafePointer<MainComponent> (this)]
                {
                    juce::MessageManager::callAsync ([safe]
                    {
                        if (safe == nullptr || safe->view == nullptr) return;
                        safe->view->showMixer = false;
                        safe->placeMixer();
                        safe->view->changed();
                    });
                });
            mixerWindow->setResizeLimits (320, 260, 8000, 3000);
            mixerWindow->setContentNonOwned (mixer.get(), false);
            const int strips = edit != nullptr ? te::getAudioTracks (*edit).size() : 4;
            if (deskOn)
            {
                int screenH = 1080;
                if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) screenH = juce::roundToInt (d->userBounds.getHeight());
                int screenW = 1920;
                if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) screenW = juce::roundToInt (d->userBounds.getWidth());
                const float grow = tonkori::ui::desk::growth();          // Window > Text Size grows the desk: room for it
                mixerWindow->open (juce::jlimit (900, std::max (900, screenW - 40), juce::roundToInt ((float) juce::jmin (1800, 68 * strips + 460) * grow)),
                                   juce::jlimit (440, 1240, screenH - 80));
            }
            else mixerWindow->open (juce::jlimit (480, 1600, 92 * (strips + 1) + 80), 440);
        }
        mixer->setVisible (true);
    }
    else
    {
        if (mixerWindow != nullptr)
        {
            mixerWindow->saveState();
            mixerWindow->clearContentComponent();
            mixerWindow = nullptr;
        }
        if (mixer->getParentComponent() != this) addChildComponent (*mixer);
    }
    resized();
    commandManager.commandStatusChanged();
}

void MainComponent::showTransportWindow (bool show)
{
    transportWanted = show;
    if (! show || view == nullptr || edit == nullptr)
    {
        transportWindow = nullptr;
        commandManager.commandStatusChanged();
        return;
    }
    if (transportWindow == nullptr)
    {
        auto* panel = new tui::TransportPanel (*view, props(),
            { Cmd::goToStart, Cmd::playStop, Cmd::record, Cmd::loopOnOff, Cmd::metronome, Cmd::stopOnly },
            [this] (int id) { commandManager.invokeDirectly (id, false); },
            [this] (te::TimePosition t)
            {
                locateLive (t);
            },
            [this] { return syncStatusText(); });
        transportWindow = std::make_unique<tui::FloatingWindow> ("Transport", "tkTransportWindow", props(), commandManager.getKeyMappings(),
            [safe = juce::Component::SafePointer<MainComponent> (this)]
            {
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showTransportWindow (false); });
            });
        transportWindow->setContentOwned (panel, false);
        transportWindow->setResizeLimits (300, 150, 3000, 1400);
        transportWindow->open (520, 230);
    }
    transportWindow->toFront (false);
    commandManager.commandStatusChanged();
}

void MainComponent::showTotalMixWindow (bool show)
{
    if (! show || totalMix == nullptr)
    {
        totalMixWindow = nullptr;
        commandManager.commandStatusChanged();
        return;
    }
    if (totalMixWindow == nullptr)
    {
        auto* panel = new tui::TotalMixPanel (*totalMix, engine, clockWatch, [this] { return edit.get(); });
        totalMixWindow = std::make_unique<tui::FloatingWindow> ("RME TotalMix FX", "tkTotalMixWindow", props(), commandManager.getKeyMappings(),
            [safe = juce::Component::SafePointer<MainComponent> (this)]
            {
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showTotalMixWindow (false); });
            });
        totalMixWindow->setContentOwned (panel, false);
        totalMixWindow->setResizeLimits (760, 680, 2400, 1600);
        totalMixWindow->open (800, 780);
    }
    totalMixWindow->toFront (false);
    commandManager.commandStatusChanged();
}

void MainComponent::showCaptureWindow (bool show)
{
    if (! show) { captureWindow = nullptr; commandManager.commandStatusChanged(); return; }
    if (captureWindow == nullptr)
    {
        captureWindow = std::make_unique<tui::FloatingWindow> ("Capture a Space", "tkCaptureWindow", props(), commandManager.getKeyMappings(),
            [safe = juce::Component::SafePointer<MainComponent> (this)]
            {
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showCaptureWindow (false); });
            });
        captureWindow->setContentOwned (new tui::SpaceCapturePanel (engine), false);
        captureWindow->setResizeLimits (560, 380, 1600, 1200);
        captureWindow->open (620, 420);
    }
    captureWindow->toFront (false);
    commandManager.commandStatusChanged();
}

void MainComponent::newSession()
{
    // what to start from: an empty session, one of Tonkori's templates, or one of yours (cards: Logic's chooser)
    namespace tp = tonkori::templates;
    const auto own = tonkori::session::templates();
    std::vector<tonkori::ui::TemplateCard> cards;
    juce::StringArray names { "Empty session" };
    cards.push_back ({ "Empty session", "Nothing set up: tracks as you add them.", "120 bpm\n4/4", "Start" });
    for (auto& t : tp::all())
    {
        names.add (t.name);
        const auto rate = tonkori::tc::rateNames()[t.tcRate];
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        cards.push_back ({ t.name, t.blurb,
                           juce::String ((int) t.tracks.size()) + " tracks" + dot + juce::String ((int) t.buses.size()) + " buses" + dot + tonkori::numbers::upTo (t.bpm, 2) + " bpm\n"
                               + rate + dot + "meters at " + tonkori::numbers::upTo (t.meterReference, 1) + " dBFS",
                           "Tonkori's templates" });
    }
    for (auto& f : own)
    {
        names.add (f.getFileNameWithoutExtension() + " (yours)");
        cards.push_back ({ f.getFileNameWithoutExtension(), "Your template, saved with File > Save as Template.",
                           f.getLastModificationTime().toString (true, false), "Your templates" });
    }
    const int initial = juce::jlimit (0, names.size() - 1, names.indexOf (props().getValue ("tkNewSessionFrom", "Empty session")));
    tonkori::ui::showTemplateChooser (cards, juce::jmax (0, initial), [safe = juce::Component::SafePointer<MainComponent> (this), names, own] (int choice)
    {
        if (safe == nullptr) return;
        auto& self = *safe;
        self.props().setValue ("tkNewSessionFrom", names[choice]);
        const int builtIn = choice - 1, yours = choice - 1 - (int) tp::all().size();
        const auto suggested = choice == 0 ? juce::String ("Untitled") : names[choice].upToFirstOccurrenceOf (" (yours)", false, false).replace ("/", "-");
        self.chooser = self.makeChooser ("New session", self.dialogFolder (false).getChildFile (suggested + tonkori::session::extension), "*" + tonkori::session::extension);
        self.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                   [safe, builtIn, yours, own] (const juce::FileChooser& fc)
                                   {
                                       if (safe == nullptr) return;
                                       auto& me = *safe;
                                       auto f = fc.getResult();
                                       if (f == juce::File()) return;
                                       f = f.withFileExtension (tonkori::session::extension);
                                       if (yours >= 0 && yours < own.size())
                                       {
                                           if (tonkori::session::newFromTemplate (own[yours], f)) me.loadEdit (f);
                                           return;
                                       }
                                       me.newSessionFromTemplateIndex (f, builtIn);
                                   });
    });
}

/** A new session file from Tonkori's template (or empty for -1), opened, built and saved. */
void MainComponent::newSessionFromTemplateIndex (juce::File f, int builtIn)
{
    namespace tp = tonkori::templates;
    f.deleteFile();
    loadEdit (f);
    if (builtIn >= 0 && builtIn < (int) tp::all().size() && edit != nullptr)
    {
        tp::build (*edit, tp::all()[(size_t) builtIn], [] (int slot) { return tonkori::ui::colours::trackColour (slot); });
        if (meterHub != nullptr) meterHub->setReference (tp::all()[(size_t) builtIn].meterReference);
        edit->getUndoManager().clearUndoHistory();
        saveWithBackup();
        statusBar.flashMessage ("New session from the " + juce::String (tp::all()[(size_t) builtIn].name) + " template");
    }
}

void MainComponent::openSession()
{
    chooser = makeChooser ("Open session", dialogFolder (false), tonkori::session::openPattern());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult().existsAsFile())
                                  loadEdit (fc.getResult());
                          });
}

void MainComponent::saveSessionAs()
{
    if (edit == nullptr) return;

    chooser = makeChooser ("Save session as", dialogFolder (false).getChildFile (exportName() + tonkori::session::extension), "*" + tonkori::session::extension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (safe == nullptr || f == juce::File() || safe->edit == nullptr) return;
                              safe->saveSessionAsFile (f.withFileExtension (tonkori::session::extension));
                          });
}

/** Save As without reopening: the open session is written to the new file and from then on
    is that file. Nothing is torn down (it used to be reloaded, which destroyed and recreated
    every plug-in and window). Audio referenced relative to the old folder is pointed at with
    full paths first, so a session saved into another folder still finds its media. */
bool MainComponent::saveSessionAsFile (const juce::File& f)
{
    if (edit == nullptr || f == juce::File()) return false;
    const auto current = tonkori::session::editFile (*edit);
    if (f == current) { saveWithBackup(); return true; }

    tonkori::safety::note ("Save As " + f.getFullPathName());
    if (f.getParentDirectory() != current.getParentDirectory())
        tonkori::session::makeSourcesAbsolute (*edit);

    keepSessionNotes();
    const auto previousRetriever = edit->editFileRetriever;
    edit->editFileRetriever = [f] { return f; };
    bool ok = false;
    {
        tonkori::savepoint::Watch::Quiet quiet (saveWatch.get());  // what the save writes is not an edit
        te::EditFileOperations (*edit).save (true, true, false, [&ok] (bool r) { ok = r; });   // synchronous without a project
    }
    if (! ok || ! f.existsAsFile())
    {
        edit->editFileRetriever = previousRetriever;
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save As",
            "Couldn't write " + f.getFullPathName() + ". You are still working on " + current.getFileName() + ".");
        return false;
    }
    savePoint.noteSaved (*edit);                                   // the copy is the session now, saved: Save greys
    tonkori::ai::carryConversation (current, f);                   // and its conversation with Claude goes with it
    if (const auto was = tonkori::llm::Local::conversationFileFor (current); was.existsAsFile()) was.copyFileTo (tonkori::llm::Local::conversationFileFor (f));     // and Tonkori LLM's
    updateWindowTitle();
    tonkori::platform::showFileExtension (f.getFullPathName().toStdString());
    noteRecentSession (f);
    tonkori::safety::markRunning (f);
    commandManager.commandStatusChanged();
    statusBar.flashMessage ("Saved as " + f.getFileNameWithoutExtension() + ": you are now working on it (" + current.getFileName() + " is unchanged)");
    return true;
}

//==============================================================================
// File menu: save with backup, copies, templates, revert, import / export, session info
void MainComponent::saveWithBackup()
{
    if (edit == nullptr) return;
    tonkori::session::backupBeforeSave (tonkori::session::editFile (*edit));
    saveCurrentEdit();
    statusBar.flashMessage ("Saved " + tonkori::session::editFile (*edit).getFileNameWithoutExtension() + " (the previous version is kept in Session File Backups)");
}

juce::PopupMenu MainComponent::templatesMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Tonkori's");
    for (int i = 0; i < (int) tonkori::templates::all().size(); ++i)
        m.addItem (tonkori::templates::all()[(size_t) i].name, [this, i]
        {
            const juce::String name (tonkori::templates::all()[(size_t) i].name);
            chooser = makeChooser ("New session from " + name, getSessionsFolder().getChildFile (name.replace ("/", "-") + tonkori::session::extension),
                                   "*" + tonkori::session::extension);
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [safe = juce::Component::SafePointer<MainComponent> (this), i] (const juce::FileChooser& fc)
                                  {
                                      if (safe == nullptr || fc.getResult() == juce::File()) return;
                                      safe->newSessionFromTemplateIndex (fc.getResult().withFileExtension (tonkori::session::extension), i);
                                  });
        });
    m.addSectionHeader ("Yours");
    for (auto& t : tonkori::session::templates())
        m.addItem (t.getFileNameWithoutExtension(), [this, t]
        {
            chooser = makeChooser ("New session from " + t.getFileNameWithoutExtension(), getSessionsFolder(), "*" + tonkori::session::extension);
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, t] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult();
                                      if (f == juce::File()) return;
                                      f = f.withFileExtension (tonkori::session::extension);
                                      if (tonkori::session::newFromTemplate (t, f)) loadEdit (f);
                                  });
        });
    if (tonkori::session::templates().isEmpty()) m.addItem ("None yet (File > Save as Template...)", false, false, nullptr);
    m.addSeparator();
    m.addItem ("Show Templates Folder", [] { tonkori::reveal (tonkori::session::templatesFolder()); });
    return m;
}

juce::PopupMenu MainComponent::backupsMenu()
{
    juce::PopupMenu m;
    if (edit == nullptr) return m;
    const auto current = tonkori::session::editFile (*edit);
    auto list = tonkori::session::backups (current);
    for (int i = 0; i < juce::jmin (20, list.size()); ++i)
    {
        const auto b = list[i];
        m.addItem (b.getLastModificationTime().toString (true, true, false), [this, b, current]
        {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Revert to backup",
                "Go back to the version saved " + b.getLastModificationTime().toString (true, true, false)
                    + "?\n\nThe session as it is now is kept as a backup first.", "Revert", "Cancel", nullptr,
                juce::ModalCallbackFunction::create ([this, b, current] (int r)
                {
                    if (r == 0 || edit == nullptr) return;
                    saveCurrentEdit();
                    tonkori::session::backupBeforeSave (current);
                    b.copyFileTo (current);
                    skipSaveOnLoad = true;
                    loadEdit (current);
                }));
        });
    }
    if (m.getNumItems() == 0) m.addItem ("No backups yet (each Save keeps one)", false, false, nullptr);

    // the rolling autosaves (one a minute while you work, the last 20)
    const auto autos = tonkori::safety::rollingAutosaves (current);
    if (! autos.isEmpty())
    {
        m.addSectionHeader ("Autosaves");
        for (int i = 0; i < juce::jmin (12, autos.size()); ++i)
        {
            const auto a = autos[i];
            m.addItem ("Autosave " + a.getLastModificationTime().toString (true, true, false), [this, a, current]
            {
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Revert to autosave",
                    "Go back to the autosave from " + a.getLastModificationTime().toString (true, true, false)
                        + "?\n\nThe session as it is now is kept as a backup first.", "Revert", "Cancel", nullptr,
                    juce::ModalCallbackFunction::create ([this, a, current] (int r)
                    {
                        if (r == 0 || edit == nullptr) return;
                        saveCurrentEdit();
                        tonkori::session::backupBeforeSave (current);
                        a.copyFileTo (current);
                        skipSaveOnLoad = true;
                        loadEdit (current);
                    }));
            });
        }
    }
    m.addSeparator();
    m.addItem ("Show Backups Folder", [current] { auto d = tonkori::session::backupFolder (current); d.createDirectory(); tonkori::reveal (d); });
    return m;
}

void MainComponent::runFileCommand (int cmd)
{
    if (edit == nullptr) return;
    namespace ss = tonkori::session;
    const auto current = ss::editFile (*edit);
    auto saveDialog = [this] (const juce::String& title, const juce::File& start, const juce::String& pattern, std::function<void (juce::File)> then)
    {
        chooser = makeChooser (title, start, pattern);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [then] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) then (fc.getResult()); });
    };
    auto openDialog = [this] (const juce::String& title, const juce::File& start, const juce::String& pattern, std::function<void (juce::File)> then)
    {
        chooser = makeChooser (title, start, pattern);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [then] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) then (fc.getResult()); });
    };
    const auto suffix = tonkori::session::extension;

    switch (cmd)
    {
        case Cmd::revertToSaved:
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Revert to Saved",
                "Go back to the last saved version of " + current.getFileNameWithoutExtension() + "? Changes since then are lost (undo cannot bring them back).",
                "Revert", "Cancel", nullptr,
                juce::ModalCallbackFunction::create ([this, current] (int r) { if (r != 0) { skipSaveOnLoad = true; loadEdit (current); } }));
            break;

        case Cmd::closeSession:
        {
            // After the command has returned: replacing the session destroys the view the command
            // dispatcher is still holding (it used to be touched after it was freed).
            saveCurrentEdit();
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), current, suffix]
            {
                if (safe == nullptr) return;
                safe->loadEdit (getSessionsFolder().getNonexistentChildFile ("Untitled", suffix, false));
                safe->statusBar.flashMessage ("Closed " + current.getFileNameWithoutExtension() + " (saved). This is a new, empty session.");
            });
            break;
        }

        case Cmd::saveCopy:
            saveDialog ("Save a copy of the session", current.getSiblingFile (current.getFileNameWithoutExtension() + " copy" + suffix), "*" + suffix,
                        [this, suffix] (juce::File f)
                        {
                            f = f.withFileExtension (suffix);
                            const bool ok = tonkori::session::saveCopy (*edit, f, false);
                            statusBar.flashMessage (ok ? "Copy saved as " + f.getFileName() + " (you are still working on the original)" : "Could not save the copy");
                        });
            break;

        case Cmd::saveCopyWithMedia:
            saveDialog ("Save a copy with all audio (choose the new session's name)", current.getParentDirectory().getSiblingFile (current.getFileNameWithoutExtension() + " (collected)"),
                        "*" + suffix,
                        [this, suffix] (juce::File f)
                        {
                            const auto name = f.getFileNameWithoutExtension();
                            auto folder = f.getParentDirectory().getChildFile (name);
                            folder.createDirectory();
                            const auto dest = folder.getChildFile (name + suffix);
                            int copied = 0;
                            const bool ok = tonkori::session::saveCopy (*edit, dest, true, &copied);
                            statusBar.flashMessage (ok ? "Collected into " + folder.getFullPathName() + ": session + " + juce::String (copied) + " audio files"
                                                       : "Could not save the copy");
                            if (ok) tonkori::reveal (folder);
                        });
            break;

        case Cmd::saveTemplate:
        {
            auto* w = new juce::AlertWindow ("Save as Template", "Tracks, routing, plug-ins, sends, tempo and metre are kept; clips are not.", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", current.getFileNameWithoutExtension() + " template", "Name:");
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            tonkori::ui::focusField (*w, "name");
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, suffix] (int r)
            {
                const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
                if (r == 1 && name.isNotEmpty() && edit != nullptr)
                {
                    const auto f = tonkori::session::templatesFolder().getChildFile (name + suffix);
                    statusBar.flashMessage (tonkori::session::saveTemplate (*edit, f) ? "Template saved: File > New from Template > " + name : "Could not save the template");
                }
            }), true);
            break;
        }

        case Cmd::importMidi:
            openDialog ("Import a MIDI file", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.mid;*.midi;*.smf", [this] (juce::File f)
            {
                bool empty = true;
                for (auto* t : te::getAudioTracks (*edit)) empty = empty && t->getClips().isEmpty();
                edit->getUndoManager().beginNewTransaction ("Import MIDI file");
                const auto at = insertMarker();
                const int n = tonkori::session::importMidiFile (*edit, f, at, empty, [this] (te::AudioTrack& t)
                {
                    if (auto p = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) t.pluginList.insertPlugin (p, 0, nullptr);
                });
                statusBar.flashMessage (n > 0 ? "Imported " + juce::String (n) + " MIDI track(s) from " + f.getFileName() + (empty ? ", with its tempo" : "")
                                              : "No notes found in " + f.getFileName());
            });
            break;

        case Cmd::importTracks:
            openDialog ("Import tracks from another session", getSessionsFolder(), tonkori::session::openPattern(), [this] (juce::File f)
            {
                edit->getUndoManager().beginNewTransaction ("Import tracks");
                const int n = tonkori::session::importTracks (*edit, f);
                statusBar.flashMessage (n > 0 ? "Imported " + juce::String (n) + " track(s) from " + f.getFileNameWithoutExtension() : "No tracks imported");
            });
            break;

        case Cmd::exportClips:
        {
            // Weak references: the clips may be deleted (or the session closed) while the dialog is open.
            juce::Array<te::Selectable::WeakRef> clips;
            for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>()) clips.add (c);
            if (clips.isEmpty()) { statusBar.flashMessage ("Select one or more audio clips to export"); break; }
            chooser = makeChooser ("Choose a folder for the clips", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, clips] (const juce::FileChooser& fc)
            {
                const auto dir = fc.getResult();
                if (! dir.isDirectory() || edit == nullptr) return;
                if (! renderSourcesReady ("Export Selected Clips")) return;
                int done = 0;
                for (auto& ref : clips)
                {
                    auto* c = dynamic_cast<te::AudioClipBase*> (ref.get());
                    if (c == nullptr || &c->edit != edit.get() || c->getTrack() == nullptr) continue;
                    te::Renderer::Parameters p (*edit);
                    p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { c->getTrack() });
                    p.allowedClips.add (c);
                    p.tracksByThemselves.add (c->getTrack()->itemID);         // the clip, though its track is muted
                    p.destFile = dir.getNonexistentChildFile (juce::File::createLegalFileName (c->getName()), ".wav", false);
                    p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                    p.bitDepth = 24;
                    p.sampleRateForAudio = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
                    p.blockSizeForAudio = 512;
                    p.time = c->getEditTimeRange();
                    p.usePlugins = false;          // the clip as it is (gain, fades), without track processing
                    p.useMasterPlugins = false;
                    p.canRenderInMono = false;
                    if (te::Renderer::renderToFile ("Exporting " + c->getName(), p).existsAsFile()) ++done;
                    if (tonkori::progressWasCancelled())
                    {
                        statusBar.flashMessage ("Clip export cancelled after " + juce::String (done) + " clip(s)");
                        if (done > 0) tonkori::reveal (dir);
                        return;
                    }
                }
                statusBar.flashMessage ("Exported " + juce::String (done) + " clip(s) to " + dir.getFullPathName());
                tonkori::reveal (dir);
            });
            break;
        }

        case Cmd::exportMidi:
            saveDialog ("Export MIDI file", current.getSiblingFile (current.getFileNameWithoutExtension() + ".mid"), "*.mid", [this] (juce::File f)
            {
                f = f.withFileExtension ("mid");
                juce::Array<te::Track*> tracks;
                auto sel = selectionManager.getSelectedObjects().getItemsOfType<te::MidiClip>();
                for (auto* c : sel) tracks.addIfNotAlreadyThere (c->getTrack());
                if (tracks.isEmpty())
                    for (auto* t : te::getAudioTracks (*edit))
                        for (auto* c : t->getClips()) if (dynamic_cast<te::MidiClip*> (c)) { tracks.addIfNotAlreadyThere (t); break; }
                if (tracks.isEmpty()) { statusBar.flashMessage ("There is no MIDI to export"); return; }
                te::Renderer::Parameters p (*edit);
                p.tracksToDo = te::toBitSet (tonkori::solo::withoutListenBus (tracks));
                p.destFile = f;
                p.createMidiFile = true;
                p.time = { te::TimePosition(), edit->getLength() };
                f.deleteFile();
                const auto out = te::Renderer::renderToFile ("Exporting MIDI", p);
                if (tonkori::progressWasCancelled()) { f.deleteFile(); statusBar.flashMessage ("MIDI export cancelled"); return; }
                // MPE clips: the configuration message first, so another program reads the notes' channels as MPE
                bool mpeClips = false;
                for (auto* t : tracks) if (auto* at = dynamic_cast<te::AudioTrack*> (t))
                    for (auto* c : at->getClips()) if (auto* mc = dynamic_cast<te::MidiClip*> (c)) mpeClips = mpeClips || mc->getMPEMode();
                if (mpeClips && out.existsAsFile()) tonkori::mpe::addConfigurationToFile (out);
                statusBar.flashMessage (out.existsAsFile() ? "MIDI file written: " + f.getFileName() + " (" + juce::String (tracks.size()) + " track(s), with the tempo map)"
                                                           : "Could not write the MIDI file");
            });
            break;

        case Cmd::exportMarkers:
            saveDialog ("Export markers", current.getSiblingFile (current.getFileNameWithoutExtension() + " markers.csv"), "*.csv", [this] (juce::File f)
            {
                f = f.withFileExtension ("csv");
                statusBar.flashMessage (tonkori::session::exportMarkersCsv (*edit, f, &props()) ? "Markers written to " + f.getFileName() : "Could not write the markers");
            });
            break;

        case Cmd::missingPlugins:
        {
            // plain text in a window, with Copy: the plug-ins this Mac could not find, by track and insert
            const auto text = tonkori::trackops::missingReport (tonkori::trackops::missingPlugins (*edit), current.getFileNameWithoutExtension());
            auto* aw = new juce::AlertWindow ("Missing Plug-ins", text, juce::MessageBoxIconType::NoIcon, this);
            aw->addButton ("OK", 0, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Copy the report", 1);
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([text] (int r) { if (r == 1) juce::SystemClipboard::copyTextToClipboard (text); }), true);
            break;
        }

        case Cmd::exportClipList:
            saveDialog ("Export clip list", current.getSiblingFile (current.getFileNameWithoutExtension() + " clips.csv"), "*.csv", [this] (juce::File f)
            {
                f = f.withFileExtension ("csv");
                statusBar.flashMessage (tonkori::session::exportClipList (*edit, f) ? "Clip list written to " + f.getFileName() : "Could not write the clip list");
            });
            break;

        case Cmd::sessionInfo:
        {
            const auto text = tonkori::session::info (*edit, engine.getDeviceManager().getSampleRate(), &props());
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::InfoIcon, "Session Info", text, "OK", "Reveal in Finder"),
                                          [current] (int r) { if (r == 0) tonkori::reveal (current); });
            break;
        }

        case Cmd::revealSession:
            tonkori::reveal (current);
            break;

        default: break;
    }
}

//==============================================================================
void MainComponent::importAudio()
{
    if (edit == nullptr) return;

    auto wildcard = engine.getAudioFileFormatManager().readFormatManager.getWildcardForAllFormats() + ";*.dsf;*.dff;*.opus;*.oga;*.w64;*.caf;*.m4a;*.mp3;*.aac;*.flac;*.aif;*.aiff;*.aifc;*.ogg;*.rf64;*.bw64;*.mxf";
    chooser = makeChooser ("Import audio or DSD", juce::File::getSpecialLocation (juce::File::userMusicDirectory), wildcard);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult().existsAsFile())
                                  importFile (fc.getResult());
                          });
}

void MainComponent::importFiles (const juce::StringArray& paths, std::optional<te::TimePosition> at, te::AudioTrack* track)
{
    if (edit == nullptr) return;
    auto tracks = te::getAudioTracks (*edit);
    int trackIndex = track ? tracks.indexOf (track) : -1;

    for (auto& p : paths)
    {
        juce::File f (p);
        if (! f.existsAsFile()) continue;
        if (tonkori::video::isVideoFile (f) && ! tonkori::exchange::mxf::isAudioOnly (f)) { importVideoFile (f); continue; }   // an MXF with no picture is audio

        // A MIDI file onto a track: onto that track if it plays MIDI, else onto a new MIDI track right under it
        // (it used to be read as audio, and failed as an unreadable audio file)
        if (f.hasFileExtension ("mid;midi;smf"))
        {
            auto all = te::getAudioTracks (*edit);
            auto* onto = trackIndex >= 0 && trackIndex < all.size() ? all[trackIndex] : nullptr;
            const auto when = at ? *at : insertMarker();
            if (! importingAsOneStep) edit->getUndoManager().beginNewTransaction ("Import MIDI file");
            te::AudioTrack* last = nullptr;
            const int n = onto != nullptr
                ? tonkori::session::importMidiFileOnto (*edit, f, when, *onto, isUntouched (*onto), [this] (te::AudioTrack& t) { addDefaultInstrument (t); }, &last)
                : tonkori::session::importMidiFile (*edit, f, when, false, [this] (te::AudioTrack& t) { addDefaultInstrument (t); });
            if (n == 0) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", "No notes in this MIDI file:\n" + f.getFullPathName());
            else statusBar.flashMessage (f.getFileName() + ": " + juce::String (n) + (n == 1 ? " MIDI clip" : " MIDI clips") + " placed");
            // the next file goes on the track after the last one this file filled
            if (last != nullptr) trackIndex = te::getAudioTracks (*edit).indexOf (last) + 1;
            else if (trackIndex >= 0) ++trackIndex;
            continue;
        }

        // Several files stack onto consecutive tracks (Pro Tools "one track per file").
        te::AudioTrack* target = nullptr;
        if (trackIndex >= 0)
        {
            edit->ensureNumberOfAudioTracks (trackIndex + 1);
            target = te::getAudioTracks (*edit)[trackIndex++];
        }
        if (! importFile (f, at, target))
        {
            if (paths.size() > 1) statusBar.flashMessage ("Import cancelled: " + f.getFileName() + " and the files after it were not placed");
            return;
        }
    }
}

juce::Array<te::AudioTrack*> MainComponent::selectedOrClipTracks()
{
    juce::Array<te::AudioTrack*> r;
    if (edit == nullptr) return r;
    for (auto* t : selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>()) r.addIfNotAlreadyThere (t);
    if (r.isEmpty())
        for (auto* c : getSelectedClips())
            if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack())) r.addIfNotAlreadyThere (t);
    auto all = te::getAudioTracks (*edit);
    std::sort (r.begin(), r.end(), [&] (te::AudioTrack* a, te::AudioTrack* b) { return all.indexOf (a) < all.indexOf (b); });
    return r;
}

void MainComponent::groupSelectedTracks()
{
    if (edit == nullptr) return;
    auto tracks = selectedOrClipTracks();
    if (tracks.isEmpty()) { statusBar.flashMessage ("Select the tracks to group (click a header, Shift-click for more), then Cmd-G"); return; }
    edit->getUndoManager().beginNewTransaction ("Group tracks");
    if (auto* g = tonkori::groups::group (*edit, tracks))
    {
        selectionManager.selectOnly (g);
        statusBar.flashMessage (juce::String (tonkori::groups::membersOf (*g, false).size()) + " tracks in " + g->getName()
                                + ": they play into it, so its fader, plug-ins and sends are theirs together. Cmd-Shift-G ungroups.");
        if (view) view->changed();
    }
}

void MainComponent::ungroupSelectedTracks()
{
    if (edit == nullptr) return;
    juce::Array<te::AudioTrack*> groups;
    for (auto* t : selectedOrClipTracks())
    {
        auto* g = tonkori::groups::isGroup (*t) ? t : tonkori::groups::groupOf (*t);
        if (g != nullptr) groups.addIfNotAlreadyThere (g);
    }
    if (groups.isEmpty()) { statusBar.flashMessage ("Select a group track (or a track in a group) to ungroup"); return; }
    edit->getUndoManager().beginNewTransaction ("Ungroup tracks");
    juce::StringArray names;
    bool allBasic = true;
    for (auto* g : groups) { names.add (g->getName()); allBasic = allBasic && tonkori::groups::isBasic (*g); }
    for (auto* g : groups)
        if (te::findTrackForID (*edit, g->itemID) != nullptr) tonkori::groups::ungroup (*g);
    selectionManager.deselectAll();
    statusBar.flashMessage (allBasic ? "Took the tracks out of " + names.joinIntoString (", ") + ": each still plays where it did"
                                     : "Ungrouped " + names.joinIntoString (", ") + ": its tracks play where it played");
    if (view) view->changed();
}

void MainComponent::consolidateSelection()
{
    namespace co = tonkori::consolidate;
    if (edit == nullptr) return;
    if (! renderSourcesReady ("Consolidate")) return;     // first, while nothing is held: the clips are read after it
    // with a time selection: every clip under it on the tracks it covers, clicked or not (Build 71: it took the clips
    // under the cursor alone and deleted them whole); without one, the selected clips (or the clips at the cursor)
    std::optional<te::TimeRange> range;
    if (view && view->timeSelection && view->timeSelection->getLength() > te::TimeDuration()) range = *view->timeSelection;
    auto clips = co::gather (range ? getSelectedClips() : clipsForCommand(), range, getRangeTracks());
    if (clips.isEmpty())
    {
        statusBar.flashMessage (range ? "No clips under the time selection on its tracks" : "Select the clips to consolidate (or a time range over them)");
        return;
    }
    auto plans = co::plan (clips, range);
    if (plans.empty()) { statusBar.flashMessage ("Nothing to consolidate on the main lane"); return; }

    // pieces of one take, end to end: heal them, nothing rendered
    bool allJoin = ! range.has_value();
    for (auto& p : plans) allJoin = allJoin && p.midi.isEmpty() && co::joinsWithoutRender (p.audio);
    if (allJoin) { healSelection(); return; }

    edit->getUndoManager().beginNewTransaction ("Consolidate");
    const double rate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    const auto result = co::run (clips, range, rate, co::audioFolder (*edit), [] { return tonkori::progressWasCancelled(); });
    te::SelectableList made;
    for (auto* c : result.made) made.add (c);
    selectionManager.select (made);
    if (result.cancelled) { statusBar.flashMessage ("Consolidate cancelled"); return; }
    if (result.tracks > 0)
        statusBar.flashMessage ("Consolidated into " + juce::String (made.size()) + (made.size() == 1 ? " clip" : " clips") + " on " + juce::String (result.tracks)
                                + (result.tracks == 1 ? " track" : " tracks") + " (audio rendered before the track's plug-ins and fader, into Audio Files)");
}

/** Every MIDI input keeps the last two minutes for Capture MIDI (the engine's default is 30 s, shared with audio). */
void MainComponent::setMidiCaptureLength()
{
    auto& dm = engine.getDeviceManager();
    for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
        if (auto d = dm.getMidiInDevice (i)) d->updateRetrospectiveBufferLength (tonkori::capture::bufferSeconds);
}

void MainComponent::captureMidi()
{
    if (edit == nullptr) return;
    setMidiCaptureLength();
    // the track: the selected one, else the first armed MIDI track, else a new MIDI track with Tonkori's synth
    te::AudioTrack* track = nullptr;
    for (auto* t : selectedOrClipTracks())
        if (! tonkori::groups::isGroup (*t)) { track = t; break; }
    if (track == nullptr)
        for (auto* t : te::getAudioTracks (*edit))
            if (EngineHelpers::isTrackArmed (*t) && tonkori::session::isMidiTrack (*t)) { track = t; break; }
    bool sessionEmpty = true;
    for (auto* t : te::getAudioTracks (*edit)) sessionEmpty = sessionEmpty && t->getClips().isEmpty();
    edit->getUndoManager().beginNewTransaction ("Capture MIDI");
    if (track == nullptr)
    {
        auto made = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr);
        if (made == nullptr) return;
        made->setName ("Captured MIDI");
        addDefaultInstrument (*made);
        track = made.get();
    }
    else if (! tonkori::session::isMidiTrack (*track) && track->getClips().isEmpty()) addDefaultInstrument (*track);

    // point MIDI inputs with nowhere to go at the track for the moment (one input: the virtual one that hears them all)
    juce::Array<te::InputDeviceInstance*> pointed;
    te::InputDeviceInstance* chosen = nullptr;
    for (auto* in : edit->getAllInputDevices())
        if (in->getInputDevice().getDeviceType() == te::InputDevice::virtualMidiDevice) { chosen = in; break; }
    if (chosen == nullptr)
        for (auto* in : edit->getAllInputDevices())
            if (in->getInputDevice().getDeviceType() == te::InputDevice::physicalMidiDevice) { chosen = in; break; }
    if (chosen == nullptr) { statusBar.flashMessage ("No MIDI input to capture from"); return; }
    const auto previousTargets = chosen->getTargets();
    for (auto id : previousTargets) [[maybe_unused]] auto r = chosen->removeTarget (id, nullptr);
    [[maybe_unused]] auto set = chosen->setTarget (track->itemID, false, nullptr, 0);

    juce::Array<te::Clip*> before;
    for (auto* c : track->getClips()) before.add (c);
    const bool stopped = ! edit->getTransport().isPlaying();
    edit->getTransport().applyRetrospectiveRecord (false);

    [[maybe_unused]] auto rm = chosen->removeTarget (track->itemID, nullptr);
    for (auto id : previousTargets) [[maybe_unused]] auto r = chosen->setTarget (id, false, nullptr, 0);

    te::MidiClip* captured = nullptr;
    for (auto* c : track->getClips())
        if (! before.contains (c)) if (auto* mc = dynamic_cast<te::MidiClip*> (c)) captured = mc;
    if (captured == nullptr || captured->getSequence().getNumNotes() == 0)
    {
        if (captured != nullptr) captured->removeFromParent();
        statusBar.flashMessage ("Nothing to capture: play something on a MIDI keyboard first (the last two minutes are kept)");
        return;
    }

    double bpmSet = 0;
    if (sessionEmpty && stopped)
    {
        // Live: into an empty session, the tempo comes from the playing, and the phrase starts at bar 1
        std::vector<std::pair<double, int>> onsets;
        struct N { int p, v; double s, l; };
        std::vector<N> ns;
        for (auto* n : captured->getSequence().getNotes())
        {
            const double s = n->getEditStartTime (*captured).inSeconds();
            onsets.push_back ({ s, n->getVelocity() });
            ns.push_back ({ n->getNoteNumber(), n->getVelocity(), s, n->getLengthSeconds (*captured).inSeconds() });
        }
        // the phrase just played (Live): the tempo comes from it alone, and it starts at bar 1; anything played
        // before its pause stays in the clip, before the start
        std::sort (ns.begin(), ns.end(), [] (const N& a, const N& b) { return a.s < b.s; });
        std::vector<std::pair<double, double>> spans;
        for (auto& n : ns) spans.push_back ({ n.s, n.s + n.l });
        const size_t from = tonkori::capture::phraseStart (spans);
        onsets.clear();
        for (size_t i = from; i < ns.size(); ++i) onsets.push_back ({ ns[i].s, ns[i].v });
        bpmSet = tonkori::capture::detectTempo (onsets);
        if (bpmSet > 0)
        {
            if (auto* t0 = edit->tempoSequence.getTempo (0)) t0->setBpm (bpmSet);
            const double first = ns[from].s;
            const double beat = 60.0 / bpmSet;
            const double bar = edit->tempoSequence.getTimeSig (0) != nullptr ? (double) edit->tempoSequence.getTimeSig (0)->numerator : 4.0;
            const double before = from > 0 ? std::ceil ((first - ns.front().s) / beat / bar - 1.0e-9) * bar : 0.0;    // whole bars of earlier playing
            auto& seq = captured->getSequence();
            for (auto* n : juce::Array<te::MidiNote*> (seq.getNotes())) seq.removeNote (*n, &edit->getUndoManager());
            double lastBeat = 0;
            for (size_t i = 0; i < ns.size(); ++i)
            {
                const double b = (ns[i].s - first) / beat;
                seq.addNote (ns[i].p, te::BeatPosition::fromBeats (b + before), te::BeatDuration::fromBeats (juce::jmax (0.01, ns[i].l / beat)), ns[i].v, 0, &edit->getUndoManager());
                if (i >= from) lastBeat = juce::jmax (lastBeat, b + ns[i].l / beat);
            }
            const double bars = juce::jmax (1.0, std::ceil (lastBeat / bar - 1.0e-6));
            captured->setPosition ({ { te::TimePosition(), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (bars * bar)) },
                                     te::TimeDuration::fromSeconds (before * beat) });
        }
        else tonkori::capture::tidyClip (*captured, true);
    }
    else tonkori::capture::tidyClip (*captured, stopped);
    captured->setName ("Captured");
    selectionManager.selectOnly (captured);
    const int playing = tonkori::capture::notesInWindow (*captured), earlier = captured->getSequence().getNumNotes() - playing;
    statusBar.flashMessage (juce::String (playing) + " notes captured on " + track->getName()
                            + (bpmSet > 0 ? " at " + juce::String (bpmSet, 1) + " bpm (the tempo found in your playing)" : juce::String())
                            + (earlier > 0 ? "; " + juce::String (earlier) + " played before the pause are kept before the clip's start (drag its start back for them)" : juce::String()));
}

/** Native Instruments' S-series keyboards: their DAW port drives the transport, tracks and mixer, and shows them on
    the keyboard's screen. The port is taken out of the session's MIDI inputs (its messages are not music). */
void MainComponent::startKompleteKontrol()
{
    tonkori::kk::Host h;
    h.edit = [this] { return edit.get(); };
    h.tracks = [this] { return edit != nullptr ? tonkori::groups::visibleTracks (*edit) : juce::Array<te::AudioTrack*>(); };
    h.selectedTrack = [this] () -> te::AudioTrack*
    {
        auto t = selectedOrClipTracks();
        return t.isEmpty() ? nullptr : t.getFirst();
    };
    h.selectTrack = [this] (te::AudioTrack* t) { if (t != nullptr) { selectionManager.selectOnly (t); if (view) view->changed(); } };
    h.run = [this] (const juce::String& name) { if (view && view->runCommand) view->runCommand (name); };
    h.selectClip = [this] (int dir)
    {
        auto tracks = selectedOrClipTracks();
        if (tracks.isEmpty()) return;
        auto clips = tracks.getFirst()->getClips();
        if (clips.isEmpty()) return;
        auto sel = getSelectedClips();
        int i = sel.isEmpty() ? (dir > 0 ? -1 : clips.size()) : clips.indexOf (sel.getFirst());
        i = juce::jlimit (0, clips.size() - 1, i + dir);
        selectionManager.selectOnly (clips[i]);
        edit->getTransport().setPosition (clips[i]->getPosition().getStart());
    };
    kompleteKontrol = std::make_unique<tonkori::kk::Connection> (std::move (h));
    // its DAW port is not a music input
    auto& dm = engine.getDeviceManager();
    for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
        if (auto d = dm.getMidiInDevice (i); d != nullptr && tonkori::kk::isDawPort (d->getName()) && d->isEnabled()) d->setEnabled (false);
}

/** Quantises MIDI: the notes selected in the editor (with its settings), else every note of the selected MIDI clips to
    the editor's grid (1/16 if it is closed). The keyboard's Quantize button. */
void MainComponent::quantiseMidi()
{
    if (edit == nullptr) return;
    if (auto* me = currentMidiEditor(); me != nullptr && ! me->getState().selection().empty())
    {
        me->keyPressed (juce::KeyPress ('u', juce::ModifierKeys::commandModifier, 'u'));
        return;
    }
    auto clips = selectionManager.getSelectedObjects().getItemsOfType<te::MidiClip>();
    if (clips.isEmpty()) { statusBar.flashMessage ("Select MIDI clips (or notes in the editor) to quantise"); return; }
    edit->getUndoManager().beginNewTransaction ("Quantise MIDI");
    tonkori::midi::QuantiseOptions o;
    if (auto* me = currentMidiEditor()) o.grid = me->getState().grid();
    for (auto* c : clips) tonkori::midi::quantise (*c, {}, o);
    statusBar.flashMessage ("Quantised " + juce::String (clips.size()) + (clips.size() == 1 ? " MIDI clip" : " MIDI clips"));
}

void MainComponent::insertMidiClipAtCursor()
{
    if (edit == nullptr) return;
    te::AudioTrack* track = nullptr;
    for (auto* t : selectedOrClipTracks())
        if (! tonkori::groups::isGroup (*t)) { track = t; break; }
    if (track == nullptr) { statusBar.flashMessage ("Select a track for the MIDI clip"); return; }
    edit->getUndoManager().beginNewTransaction ("Insert MIDI clip");
    // over the time selection, else one bar from the insert marker's bar
    te::TimeRange range;
    if (view && view->timeSelection && view->timeSelection->getLength() > te::TimeDuration()) range = *view->timeSelection;
    else
    {
        auto& ts = edit->tempoSequence;
        const auto bb = ts.toBarsAndBeats (insertMarker());
        const auto s = ts.toTime (te::tempo::BarsAndBeats { bb.bars, te::BeatDuration() });
        range = { s, ts.toTime (te::tempo::BarsAndBeats { bb.bars + 1, te::BeatDuration() }) };
    }
    if (track->getClips().isEmpty() && ! tonkori::session::isMidiTrack (*track)) addDefaultInstrument (*track);
    if (auto mc = track->insertMIDIClip ("MIDI", range, nullptr))
    {
        selectionManager.selectOnly (mc.get());
        openMidiEditor (*mc, 0);
    }
}

void MainComponent::addDefaultInstrument (te::AudioTrack& t)
{
    if (edit == nullptr) return;
    if (auto pl = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) t.pluginList.insertPlugin (pl, 0, nullptr);
}

bool MainComponent::readableHere (const juce::File& f)
{
    if (tonkori::codec::preferDecoding (f) && tonkori::codec::canDecode (f)) return false;      // gapless through FFmpeg
    std::unique_ptr<juce::AudioFormatReader> r (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
    return r != nullptr && r->lengthInSamples > 0 && r->sampleRate > 0;
}

bool MainComponent::importFile (const juce::File& source, std::optional<te::TimePosition> at, te::AudioTrack* explicitTrack)
{
    auto f = source;
    juce::File dsdDxd;                       // a DSD file's DXD: the clip remembers the DSD, for a bit-exact DSD export

    if (tonkori::dsd::isDsdFile (source))
    {
        auto dest = getSessionAudioFolder().getNonexistentChildFile (source.getFileNameWithoutExtension() + " (DXD)", ".wav", false);

        struct Job : public tonkori::ProgressWindow
        {
            Job (juce::File s, juce::File d)
                : ProgressWindow ("Converting DSD to DXD (352.8 kHz, 32-bit float)...", true, true),
                  src (std::move (s)), dst (std::move (d)) {}

            void run() override
            {
                result = tonkori::dsd::convertToDxd (src, dst, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                });
            }

            juce::File src, dst;
            tonkori::dsd::ConversionResult result;
        };

        Job job (source, dest);
        const bool finished = tonkori::runCancellable (job);

        if (! finished || ! job.result.ok)
        {
            dest.deleteFile();
            if (! finished) { cancelledSo ("Import of " + source.getFileName()); return false; }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "DSD import failed", job.result.error);
            return true;
        }

        f = dest;
        dsdDxd = dest;
        statusBar.flashMessage ("Imported " + job.result.source.describe() + " as DXD");
    }
    else if (tonkori::exchange::mxf::isAudioOnly (source))
    {
        // MXF audio (Media Composer's OP-Atom media, OP1a from servers and recorders): every track, one WAV, the timecode kept
        auto dest = getSessionAudioFolder().getNonexistentChildFile (source.getFileNameWithoutExtension(), ".wav", false);
        juce::Result result = juce::Result::ok();
        const double fps = tonkori::tc::rateOf (*edit, &props()).fps();
        const bool finished = tonkori::runWithProgress ("Reading " + source.getFileName() + "...", [&] (std::function<bool (double)> progress)
        {
            result = tonkori::exchange::mxf::decodeToWav (source, dest, fps, progress);
            return result.wasOk();
        });
        if (! finished)
        {
            dest.deleteFile();
            if (tonkori::progressWasCancelled()) { cancelledSo ("Import of " + source.getFileName()); return false; }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", result.getErrorMessage());
            return true;
        }
        f = dest;
    }
    else if (! readableHere (source) && tonkori::codec::canDecode (source))
    {
        // a file the engine can't open itself (Opus, BW64, 64-bit float WAV, ...): converted once to a 32-bit float WAV at its own rate
        auto dest = getSessionAudioFolder().getNonexistentChildFile (source.getFileNameWithoutExtension(), ".wav", false);
        juce::Result result = juce::Result::ok();
        const bool finished = tonkori::runWithProgress ("Converting " + source.getFileName() + "...", [&] (std::function<bool (double)> progress)
        {
            result = tonkori::codec::decodeToWav (source, dest, progress);
            return result.wasOk();
        });
        if (! finished)
        {
            dest.deleteFile();
            if (tonkori::progressWasCancelled()) { cancelledSo ("Import of " + source.getFileName()); return false; }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", result.getErrorMessage());
            return true;
        }
        f = dest;
    }

    // At another rate than the session's: converted once, here, with the 140 dB SRC (as Pyramix
    // conforms on import). Played as it was, Tracktion would resample it live with 4-point
    // Lagrange interpolation, whose images reach -21 dB at 15 kHz from 44.1 to 96 kHz.
    if (props().getBoolValue ("tkConvertOnImport", true))
    {
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;
        const double sessionRate = engine.getDeviceManager().getSampleRate();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r != nullptr && sessionRate > 0 && std::abs (r->sampleRate - sessionRate) > 0.5)
        {
            const auto fileRate = r->sampleRate;
            r.reset();
            const auto kHz = [] (double hz) { return juce::String (hz / 1000.0, 1) + " kHz"; };
            const auto dest = getSessionAudioFolder().getNonexistentChildFile (f.getFileNameWithoutExtension() + " (" + kHz (sessionRate) + ")", ".wav", false);
            const int to = juce::roundToInt (sessionRate);
            const bool ok = tonkori::runWithProgress ("Converting " + f.getFileName() + " to " + kHz (sessionRate) + "...",
                                                      [&] (std::function<bool (double)> progress) { return tonkori::src::resampleFile (f, dest, to, fm, progress); });
            if (ok)
            {
                statusBar.flashMessage ("Converted " + kHz (fileRate) + " to " + kHz (sessionRate) + " on import (140 dB SRC, 32-bit float)");
                f = dest;
            }
            else
            {
                // Cancel cancels the import (a wrong file, say): nothing is placed. To place files at
                // their own rate without converting, turn off "Convert files at another sample rate" in Settings.
                dest.deleteFile();
                if (cancelledSo ("Import of " + f.getFileName())) return false;
                statusBar.flashMessage ("Rate conversion failed: placed at " + kHz (fileRate) + ", resampled live");
            }
        }
    }

    const auto audioFile = tonkori::session::freshAudioFile (engine, f);
    if (! audioFile.isValid())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", "Unreadable audio file:\n" + f.getFullPathName());
        return true;
    }

    auto* target = explicitTrack != nullptr ? explicitTrack : getTargetTrack();
    if (target == nullptr)
    {
        edit->ensureNumberOfAudioTracks (te::getAudioTracks (*edit).size() + 1);
        target = te::getAudioTracks (*edit).getLast();
    }

    if (! importingAsOneStep) edit->getUndoManager().beginNewTransaction ("Import");
    const auto start = at ? *at : insertMarker();
    const auto length = te::TimeDuration::fromSeconds (audioFile.getLength());

    if (auto clip = target->insertWaveClip (f.getFileNameWithoutExtension(), f, { { start, start + length }, {} }, false))
    {
        // still the DXD itself (not converted to another session rate): File > Export > Mix as DSD can copy its DSD
        if (dsdDxd != juce::File() && f == dsdDxd) clip->state.setProperty (tonkori::dsd::dsdSourceProperty(), source.getFullPathName(), nullptr);
        selectionManager.selectOnly (clip.get());
    }
    return true;
}

bool MainComponent::isUntouched (te::AudioTrack& t)
{
    if (! t.getClips().isEmpty() || tonkori::routing::receives (t) || tonkori::groups::isGroup (t)) return false;
    // the Classic Console's modules, as preloaded (switched out), are the strip's furniture, not something put on the track
    for (auto* p : t.pluginList.getPlugins())
        if (tonkori::power::isUserPlugin (p) && ! (p->state.hasProperty (tonkori::console::slotProp) && ! p->isEnabled())) return false;
    const auto n = t.getName().trim();
    return n.isEmpty() || ((n.startsWith ("Track ") || n.startsWith ("Audio ") || n.startsWith ("Audio Track ")) && n.getTrailingIntValue() > 0);
}

void MainComponent::dropAsTracks (const juce::StringArray& paths, te::TimePosition at)
{
    namespace nm = tonkori::names;
    if (edit == nullptr) return;
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Add tracks from files");
    const juce::ScopedValueSetter<bool> oneStep (importingAsOneStep, true);

    // the session's own empty tracks are used first ("Track 1" in a new session), then new ones at the end
    juce::Array<te::AudioTrack*> spare;
    for (auto* t : te::getAudioTracks (*edit)) if (isUntouched (*t)) spare.add (t);
    juce::Array<te::AudioTrack*> unnamed;
    int placed = 0;
    auto style = [] (te::AudioTrack& t, const juce::String& name, int slot)
    {
        t.setName (name);
        t.setColour (tonkori::ui::colours::trackColour (slot));
        t.state.setProperty ("tkColourSlot", slot, nullptr);
    };

    for (auto& p : paths)
    {
        juce::File f (p);
        if (! f.existsAsFile()) continue;
        if (tonkori::video::isVideoFile (f) && ! tonkori::exchange::mxf::isAudioOnly (f)) { importVideoFile (f); continue; }   // an MXF with no picture is audio
        if (f.hasFileExtension ("mid;midi;smf"))
        {
            bool empty = true;
            for (auto* t : te::getAudioTracks (*edit)) empty = empty && t->getClips().isEmpty();
            const int before = te::getAudioTracks (*edit).size();
            juce::Array<te::AudioTrack*> filled;
            int n = 0;
            if (! spare.isEmpty())
            {
                // a new session's empty track takes the file's first track; the file's tempo comes too while nothing is placed
                auto* t = spare.removeAndReturn (0);
                if (empty) { tonkori::session::MidiFileContent c; if (c.read (f)) c.adoptTempo (*edit); }
                n = tonkori::session::importMidiFileOnto (*edit, f, at, *t, true, [this] (te::AudioTrack& tr) { addDefaultInstrument (tr); });
                if (n > 0) { t->setName (f.getFileNameWithoutExtension()); filled.add (t); }
            }
            else
                n = tonkori::session::importMidiFile (*edit, f, at, empty, [this] (te::AudioTrack& t) { addDefaultInstrument (t); });
            auto all = te::getAudioTracks (*edit);
            for (int i = before; i < all.size(); ++i) filled.addIfNotAlreadyThere (all[i]);
            for (auto* tr : filled)
            {
                const int i = all.indexOf (tr);
                if (i < 0) continue;
                // the name the MIDI file gives its track, else the file's own name
                auto found = nm::fromFileName (all[i]->getName());
                if (! found) found = nm::fromFileName (f.getFileNameWithoutExtension());
                if (found) style (*all[i], found->name, found->colour);
                else { style (*all[i], all[i]->getName() == f.getFileNameWithoutExtension() ? nm::plainName (all[i]->getName()) : all[i]->getName(), 5); unnamed.add (all[i]); }
            }
            placed += n;
            continue;
        }

        const auto found = nm::fromFileName (f.getFileNameWithoutExtension());
        te::AudioTrack* t = ! spare.isEmpty() ? spare.removeAndReturn (0) : nullptr;
        if (t == nullptr)
        {
            auto made = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr);
            t = made.get();
        }
        if (t == nullptr) continue;
        if (found) style (*t, found->name, found->colour);
        else { style (*t, nm::plainName (f.getFileNameWithoutExtension()), 8); unnamed.add (t); }
        if (! importFile (f, at, t))
        {
            if (paths.size() > 1) statusBar.flashMessage ("Import cancelled: " + f.getFileName() + " and the files after it were not placed");
            break;
        }
        ++placed;
    }
    if (placed > 0) statusBar.flashMessage (juce::String (placed) + (placed == 1 ? " track" : " tracks") + " from the dropped files" + (unnamed.isEmpty() ? juce::String() : "; name the rest"));
    if (! unnamed.isEmpty()) askTrackNames (unnamed);
}

void MainComponent::askTrackNames (juce::Array<te::AudioTrack*> tracks)
{
    // no instrument in their files' names: ask, with a plain name ready in each field
    juce::Array<te::EditItemID> ids;
    auto* aw = new juce::AlertWindow (tracks.size() == 1 ? "Name the new track" : "Name the new tracks",
                                      "No instrument was found in " + juce::String (tracks.size() == 1 ? "this file's name" : "these files' names") + ".",
                                      juce::MessageBoxIconType::NoIcon, this);
    const int shown = juce::jmin (12, tracks.size());
    for (int i = 0; i < shown; ++i)
    {
        aw->addTextEditor ("n" + juce::String (i), tracks[i]->getName(), {});
        ids.add (tracks[i]->itemID);
    }
    aw->addButton ("Name Tracks", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Keep These", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    tonkori::ui::focusField (*aw, "n0");
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, ids] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        edit->getUndoManager().beginNewTransaction ("Name tracks");
        for (int i = 0; i < ids.size(); ++i)
            if (auto* t = te::findTrackForID (*edit, ids[i]))
                if (const auto name = aw->getTextEditorContents ("n" + juce::String (i)).trim(); name.isNotEmpty() && name != t->getName()) t->setName (name);
    }), true);
}

void MainComponent::exportAudio()
{
    namespace cd = tonkori::codec;
    if (edit == nullptr) return;

    const auto length = edit->getLength();
    if (length <= te::TimeDuration())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export", "The session is empty.");
        return;
    }

    const bool hasRange = view && view->timeSelection.has_value();
    const double sessionRate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    auto* aw = new juce::AlertWindow ("Export Mix", "Renders through the master bus at " + juce::String (sessionRate / 1000.0, 1)
                                        + " kHz, converts the rate if you choose another, then writes the format.", juce::MessageBoxIconType::NoIcon);

    // only the formats this build can write
    std::vector<cd::Kind> kinds;
    juce::StringArray names;
    for (auto& f : cd::formats()) if (cd::available (f.kind)) { kinds.push_back (f.kind); names.add (f.name); }
    aw->addComboBox ("format", names, "Format");
    aw->addComboBox ("quality", {}, "Resolution");
    aw->addComboBox ("dither", tonkori::dither::shapeNames(), "Dither (16 and 24-bit)");
    aw->getComboBoxComponent ("dither")->setSelectedItemIndex (props().getIntValue ("tkExportDither", 1), juce::dontSendNotification);
    aw->addComboBox ("range", hasRange ? juce::StringArray { "Time selection", "Whole session" } : juce::StringArray { "Whole session" }, "Range");
    static const int exportRates[] { 0, 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000 };
    aw->addComboBox ("rate", { "Session rate (" + juce::String (sessionRate / 1000.0, 1) + " kHz)", "44.1 kHz", "48 kHz", "88.2 kHz", "96 kHz",
                               "176.4 kHz", "192 kHz", "352.8 kHz (DXD)", "384 kHz" }, "Sample rate (converted after the mix, 140 dB SRC)");
    aw->getComboBoxComponent ("rate")->setSelectedItemIndex (juce::jlimit (0, 8, props().getIntValue ("tkExportRate", 0)), juce::dontSendNotification);

    // the second list follows the format: word lengths for lossless, bit rates for lossy
    auto fillQuality = [aw, kinds]
    {
        const int fi = juce::jlimit (0, (int) kinds.size() - 1, aw->getComboBoxComponent ("format")->getSelectedItemIndex());
        const auto& f = cd::formatFor (kinds[(size_t) fi]);
        auto* q = aw->getComboBoxComponent ("quality");
        q->clear (juce::dontSendNotification);
        if (f.lossy) for (int k : f.bitRates) q->addItem (juce::String (k) + " kb/s", q->getNumItems() + 1);
        else for (int b : f.resolutions) q->addItem (cd::resolutionName (b), q->getNumItems() + 1);
        q->setSelectedItemIndex (0, juce::dontSendNotification);
        aw->getComboBoxComponent ("rate")->setEnabled (! f.lossy || f.rates.size() > 1);
    };
    const auto lastName = props().getValue ("tkExportFormat", "WAV (BWF)");
    aw->getComboBoxComponent ("format")->setSelectedItemIndex (juce::jmax (0, names.indexOf (lastName)), juce::dontSendNotification);
    fillQuality();
    {
        auto* q = aw->getComboBoxComponent ("quality");
        const auto lastQuality = props().getValue ("tkExportQuality");
        for (int i = 0; i < q->getNumItems(); ++i) if (q->getItemText (i) == lastQuality) q->setSelectedItemIndex (i, juce::dontSendNotification);
    }
    aw->getComboBoxComponent ("format")->onChange = fillQuality;
    aw->addButton ("Choose File...", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));

    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, hasRange, kinds, sessionRate] (int r)
    {
        if (r == 0 || edit == nullptr || kinds.empty()) { if (scripting != nullptr) scripting->noteCancelled ("file.exportMix"); return; }
        const int fi = juce::jlimit (0, (int) kinds.size() - 1, aw->getComboBoxComponent ("format")->getSelectedItemIndex());
        const auto kind = kinds[(size_t) fi];
        const auto& fmt = cd::formatFor (kind);
        const int qi = juce::jmax (0, aw->getComboBoxComponent ("quality")->getSelectedItemIndex());
        const int ditherIdx = aw->getComboBoxComponent ("dither")->getSelectedItemIndex();
        const int rateIdx = juce::jlimit (0, 8, aw->getComboBoxComponent ("rate")->getSelectedItemIndex());
        const bool useRange = hasRange && aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 0;
        props().setValue ("tkExportDither", ditherIdx);
        props().setValue ("tkExportRate", rateIdx);
        props().setValue ("tkExportFormat", fmt.name);
        props().setValue ("tkExportQuality", aw->getComboBoxComponent ("quality")->getText());

        cd::Options o;
        if (fmt.lossy) o.kbps = fmt.bitRates[(size_t) juce::jlimit (0, (int) fmt.bitRates.size() - 1, qi)];
        else o.bits = fmt.resolutions[(size_t) juce::jlimit (0, (int) fmt.resolutions.size() - 1, qi)];
        const int chosenRate = exportRates[rateIdx] > 0 ? exportRates[rateIdx] : juce::roundToInt (sessionRate);
        const int outRate = fmt.lossy ? cd::rateFor (kind, chosenRate) : chosenRate;
        const int targetRate = outRate != juce::roundToInt (sessionRate) ? outRate : 0;
        // the render's word length: 16 and 24-bit are dithered there; everything else is rendered in float
        const int renderBits = ! fmt.lossy && (o.bits == 16 || o.bits == 24) ? o.bits : 32;
        const auto shape = (tonkori::dither::Shape) juce::jlimit (0, 5, ditherIdx);
        const te::TimeRange range = useRange ? *view->timeSelection : te::TimeRange (0_tp, te::TimePosition::fromSeconds (edit->getLength().inSeconds()));
        o.title = exportName();
        o.description = edit->getName();
        o.timeReference = (juce::int64) std::llround ((tonkori::tc::startSeconds (*edit) + range.getStart().inSeconds()) * outRate);

        auto start = dialogFolder (true);
        start.createDirectory();
        chooser = makeChooser ("Export mix", start.getChildFile (exportName() + "." + fmt.extension), "*." + fmt.extension);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, kind, fmt, o, renderBits, range, shape, targetRate, useRange] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult().withFileExtension (fmt.extension);
                                  if (f == juce::File() || edit == nullptr) { if (scripting != nullptr) scripting->noteCancelled ("file.exportMix"); return; }
                                  // the macro recorder: the step plays back without the dialogs (into the Exports folder, at the session's rate)
                                  if (scripting != nullptr)
                                      scripting->noteValues ("file.exportMix", tonkori::ai::object ({ { "name", f.getFileNameWithoutExtension() }, { "format", exportFormatKey (kind) },
                                                                                                         { "bits", fmt.lossy ? 0 : o.bits }, { "range", useRange ? "selection" : "session" } }));
                                  const auto temp = f.getSiblingFile (f.getFileNameWithoutExtension() + ".mix-render.wav");
                                  auto rendered = renderRange (range, temp, renderBits, te::getAllTracks (*edit), true, shape, targetRate);
                                  if (! rendered.existsAsFile())
                                  {
                                      statusBar.flashMessage (tonkori::progressWasCancelled() ? "Export cancelled: no file written" : "Export failed");
                                      return;
                                  }
                                  juce::Result written = juce::Result::ok();
                                  // Build 71: the title written into the file is the name given in the dialog (it was the
                                  // session's name, so a mix renamed there still showed the old name in players)
                                  auto named = o;
                                  named.title = tonkori::dialogs::titleFor (f);
                                  const bool finished = tonkori::runWithProgress ("Writing " + f.getFileName() + "...", [&] (std::function<bool (double)> progress)
                                  {
                                      written = tonkori::codec::encode (rendered, f, kind, named, progress);
                                      return written.wasOk();
                                  });
                                  rendered.deleteFile();
                                  if (! finished)
                                  {
                                      f.deleteFile();
                                      if (tonkori::progressWasCancelled()) statusBar.flashMessage ("Export cancelled: no file written");
                                      else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", written.getErrorMessage());
                                      return;
                                  }
                                  tonkori::loudness::Result lr {};
                                  const auto measurable = readableHere (f) ? f : juce::File();
                                  if (measurable.existsAsFile())
                                      tonkori::runWithProgress ("Measuring the loudness of " + f.getFileName() + "...", [&] (std::function<bool (double)> progress)
                                      {
                                          lr = tonkori::loudness::analyse (measurable, engine.getAudioFileFormatManager().readFormatManager, progress);
                                          return lr.complete;
                                      });
                                  // a cancelled measurement keeps the file: the export itself finished
                                  statusBar.flashMessage ("Exported " + f.getFileName() + (lr.complete && measurable.existsAsFile() ? ":  " + tonkori::loudness::describe (lr) : juce::String()));
                              });
    }), true);
}

//==============================================================================
// Background recording, capture, punch on the fly, take notes and log

void MainComponent::setBackgroundRecording (bool on)
{
    props().setValue ("tkBgRecOn", on);
    if (! on)
    {
        bgRecorder.stopRecording();
        statusBar.flashMessage ("Background recording off");
        return;
    }
    if (auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
        bgRecorder.prepare (dev->getCurrentSampleRate(), dev->getActiveInputChannels().countNumberOfSetBits());
    if (bgRecorder.numChannels() == 0) { statusBar.flashMessage ("Background recording needs an audio device with inputs (Settings > Audio)"); return; }

    tonkori::bgrec::Recorder::Settings st;
    st.folder = juce::File (props().getValue ("tkBgRecFolder", getSessionsFolder().getParentDirectory().getChildFile ("Background Recording").getFullPathName()));
    st.mirrorFolder = props().getValue ("tkBgRecMirror").isNotEmpty() ? juce::File (props().getValue ("tkBgRecMirror")) : juce::File();
    st.minutesToKeep = props().getDoubleValue ("tkBgRecMinutes", 30.0);
    st.bitDepth = props().getIntValue ("tkBgRecBits", 32);
    bgRecorder.startRecording (st);
    transportHistory.clear();
    statusBar.flashMessage ("Background recording: " + juce::String (bgRecorder.numChannels()) + " inputs, last "
                            + tonkori::numbers::whole (st.minutesToKeep) + " min kept in " + st.folder.getFullPathName()
                            + (st.mirrorFolder != juce::File() ? ", mirrored to " + st.mirrorFolder.getFullPathName() : juce::String()));
}

void MainComponent::showBackgroundRecordingSettings()
{
    auto* w = new juce::AlertWindow ("Background recording",
        "Every input is recorded all the time, transport running or not, so a take you didn't arm is never lost. "
        "Capture (Record menu) turns the last seconds or minutes into clips. Mirror writes a second copy to another drive.",
        juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("folder", props().getValue ("tkBgRecFolder", getSessionsFolder().getParentDirectory().getChildFile ("Background Recording").getFullPathName()), "Folder");
    w->addTextEditor ("mirror", props().getValue ("tkBgRecMirror"), "Mirror folder (optional, another drive)");
    w->addTextEditor ("minutes", tonkori::numbers::upTo (props().getDoubleValue ("tkBgRecMinutes", 30.0), 1), "Minutes to keep");
    w->addComboBox ("bits", { "32-bit float", "24-bit" }, "Format");
    w->getComboBoxComponent ("bits")->setSelectedItemIndex (props().getIntValue ("tkBgRecBits", 32) == 24 ? 1 : 0);
    w->addTextEditor ("takeMirror", props().getValue ("tkTakeMirror"), "Also copy every new take to (optional)");
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    tonkori::ui::roomForButtons (*w);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
    {
        if (r == 1)
        {
            props().setValue ("tkBgRecFolder", w->getTextEditorContents ("folder").trim());
            props().setValue ("tkBgRecMirror", w->getTextEditorContents ("mirror").trim());
            props().setValue ("tkBgRecMinutes", juce::jlimit (1.0, 600.0, w->getTextEditorContents ("minutes").getDoubleValue()));
            props().setValue ("tkBgRecBits", w->getComboBoxComponent ("bits")->getSelectedItemIndex() == 1 ? 24 : 32);
            props().setValue ("tkTakeMirror", w->getTextEditorContents ("takeMirror").trim());
            if (bgRecorder.isRecording()) setBackgroundRecording (true);   // restart with the new settings
        }
    }), true);
}

void MainComponent::captureLast (double seconds)
{
    if (edit == nullptr || ! bgRecorder.isRecording()) { statusBar.flashMessage ("Turn on Record > Background Recording first"); return; }
    bgRecorder.flushNow();
    const double rate = bgRecorder.sampleRate();
    const auto end = bgRecorder.deviceSample();
    const auto start = juce::jmax ((juce::int64) 0, end - (juce::int64) (seconds * rate));
    const int n = (int) (end - start);

    // Where it goes: if the transport ran through the whole span, where it was played
    // (minus the round-trip latency, as for normal takes); otherwise at the insert marker.
    double placeAt = insertMarker().inSeconds();
    bool playedAlong = ! transportHistory.empty();
    std::optional<TransportSample> first;
    for (auto& h : transportHistory)
    {
        if (h.deviceSample < start) continue;
        if (! first) first = h;
        playedAlong = playedAlong && h.playing;
    }
    if (playedAlong && first)
    {
        double lat = 0;
        if (auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
            lat = (dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples()) / rate;
        placeAt = juce::jmax (0.0, first->seconds - (first->deviceSample - start) / rate - lat);
    }

    // Which tracks: armed ones, else the selected ones that have an input.
    juce::Array<te::AudioTrack*> tracks;
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*t))
            if (in->isRecordingEnabled (t->itemID)) tracks.addIfNotAlreadyThere (t);
    if (tracks.isEmpty())
        for (auto* t : getSelectedTracks()) if (auto* at = dynamic_cast<te::AudioTrack*> (t)) tracks.add (at);
    if (tracks.isEmpty()) { statusBar.flashMessage ("Arm (or select) the tracks whose inputs you want to capture"); return; }

    auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice();
    const auto active = dev ? dev->getActiveInputChannels() : juce::BigInteger();
    auto compact = [&] (int deviceIndex)
    {
        int r = 0;
        for (int i = 0; i < deviceIndex; ++i) if (active[i]) ++r;
        return active[deviceIndex] ? r : -1;
    };

    edit->getUndoManager().beginNewTransaction ("Capture last " + tonkori::numbers::whole (seconds) + " s");
    int made = 0;
    for (auto* t : tracks)
    {
        juce::Array<int> chans;
        for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*t))
            if (auto* wave = dynamic_cast<te::WaveInputDevice*> (&in->getInputDevice()); wave != nullptr && ! wave->isTrackDevice())   // another track: no interface channels
            {
                const auto& cfg = wave->getChannels();
                for (int c = 0; c < cfg.getNumChannels(); ++c) chans.add (compact (cfg[c].indexInDevice));
            }
        if (chans.isEmpty()) continue;

        auto audio = bgRecorder.read (start, n, chans);
        const auto file = getSessionAudioFolder().getNonexistentChildFile ("Capture " + t->getName() + " "
                              + juce::Time::getCurrentTime().formatted ("%H.%M.%S"), ".wav", false);
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (audio.getNumChannels()).withBitsPerSample (32)
                            .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            if (auto w = wav.createWriterFor (os, opts)) w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }
        const auto pos = te::TimePosition::fromSeconds (placeAt);
        if (auto clip = t->insertWaveClip ("Capture", file, { { pos, pos + te::TimeDuration::fromSeconds (n / rate) }, {} }, false))
        {
            clip->state.setProperty ("tkRecordedAt", juce::Time::getCurrentTime().toISO8601 (true), nullptr);
            bool overlaps = false;
            for (auto* o : t->getClips())
                if (o != clip.get() && tonkori::takes::laneOf (*o) == 0 && o->getPosition().time.overlaps (clip->getPosition().time)) overlaps = true;
            if (overlaps) tonkori::takes::absorbRecording (*clip);
            ++made;
        }
    }
    statusBar.flashMessage (made == 0 ? juce::String ("Nothing captured: the tracks have no audio inputs")
                                      : "Captured the last " + tonkori::numbers::whole (seconds) + " s on " + juce::String (made) + " track(s) at "
                                        + view->format (te::TimePosition::fromSeconds (placeAt)) + (playedAlong ? " (where it was played)" : " (insert marker)"));
}

void MainComponent::quickPunchToggle()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    if (! t.isPlaying()) { statusBar.flashMessage ("Punch on the fly works while playing"); return; }
    if (t.isRecording())
    {
        t.stopRecording (false);        // playback continues
        absorbNewRecordings();
        statusBar.flashMessage ("Punched out at " + view->format (t.getPosition()));
    }
    else
    {
        if (tonkori::safe::transportLocked (*edit)) { statusBar.flashMessage ("RecordLock is on: nothing is recorded (Record > RecordLock turns it off)"); return; }
        beginRecordingSnapshot();
        t.record (false);
        startRecorders (true);
        statusBar.flashMessage ("Punched in at " + view->format (t.getPosition()));
    }
}

void MainComponent::addTakeNote()
{
    if (edit == nullptr) return;
    const auto at = edit->getTransport().isPlaying() ? edit->getTransport().getPosition() : insertMarker();
    auto* w = new juce::AlertWindow ("Take note at " + view->format (at), "Type a note; Return saves it as a marker (also listed in the Take Log).",
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("note", {}, {});
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, at] (int r)
    {
        const auto text = w->getTextEditorContents ("note").trim();
        if (r != 1 || text.isEmpty() || edit == nullptr) return;
        auto& mm = edit->getMarkerManager();
        if (auto m = dynamic_cast<te::MarkerClip*> (mm.createMarker (-1, at, te::TimeDuration::fromSeconds (0.5), nullptr).get()))
            m->setName ("Note: " + text);
        statusBar.flashMessage ("Note saved at " + view->format (at));
        view->changed();
    }), true);
}

/** Take Log: every recorded or captured take with rating and comment, and the notes. */
struct TakeLogComponent : public juce::Component, private juce::TableListBoxModel, private juce::Timer
{
    TakeLogComponent (te::Edit& e, std::function<void (te::TimePosition)> j) : edit (e), jump (std::move (j))
    {
        auto& h = table.getHeader();
        h.addColumn ("Take", 1, 60); h.addColumn ("Track", 2, 140); h.addColumn ("Start", 3, 110); h.addColumn ("Length", 4, 80);
        h.addColumn ("Rating", 5, 90); h.addColumn ("Comment / note", 6, 330);
        table.setModel (this);
        table.setRowHeight (24);
        table.setColour (juce::ListBox::backgroundColourId, tui::colours::bg);
        addAndMakeVisible (table);
        hint.setText ("Click Rating to set 1-5 stars, double-click Comment to type, click a row to go there. Notes come from Record > Add Take Note.",
                      juce::dontSendNotification);
        hint.setFont (tui::font (11.5f));
        hint.setColour (juce::Label::textColourId, tui::colours::textDim);
        addAndMakeVisible (hint);
        exportCsv.onClick = [this] { exportToCsv(); };
        addAndMakeVisible (exportCsv);
        setSize (840, 460);
        refresh();
        startTimer (1000);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto bottom = r.removeFromBottom (26);
        exportCsv.setBounds (bottom.removeFromRight (140));
        hint.setBounds (bottom);
        r.removeFromBottom (6);
        table.setBounds (r);
    }

private:
    struct Row { te::Clip::Ptr clip; te::TimePosition time; juce::String note; };
    te::Edit& edit;
    std::function<void (te::TimePosition)> jump;
    juce::TableListBox table;
    juce::Label hint;
    juce::TextButton exportCsv { "Export CSV..." };
    std::vector<Row> rows;
    std::shared_ptr<juce::FileChooser> chooser;

    void timerCallback() override { refresh(); }

    void refresh()
    {
        std::vector<Row> r;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (c->state.hasProperty ("tkRecordedAt") || c->getName().startsWith ("Capture")) r.push_back (Row { c, c->getPosition().getStart(), {} });
        for (auto* m : edit.getMarkerManager().getMarkers())
            if (m->getName().startsWith ("Note: ")) r.push_back (Row { te::Clip::Ptr(), m->getPosition().getStart(), m->getName().fromFirstOccurrenceOf ("Note: ", false, false) });
        std::sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.time < b.time; });
        if (r.size() != rows.size()) { rows = std::move (r); table.updateContent(); }
        else rows = std::move (r);
        table.repaint();
    }

    int getNumRows() override { return (int) rows.size(); }

    void paintRowBackground (juce::Graphics& g, int row, int, int, bool sel) override
    {
        g.fillAll (sel ? tui::colours::selection : (row % 2 ? tui::colours::laneAlt : tui::colours::lane));
    }

    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
    {
        if (row >= (int) rows.size()) return;
        auto& r = rows[(size_t) row];
        g.setFont (tui::font (13.0f));
        g.setColour (r.clip ? tui::colours::text : tui::colours::warn);
        juce::String t;
        int take = 0;
        for (int i = 0; i <= row; ++i) if (rows[(size_t) i].clip) ++take;
        switch (col)
        {
            case 1: t = r.clip ? juce::String (take) : juce::String ("note"); break;
            case 2: t = r.clip && r.clip->getTrack() ? r.clip->getTrack()->getName() : juce::String(); break;
            case 3: t = juce::String (r.time.inSeconds(), 3) + " s"; break;
            case 4: t = r.clip ? juce::String (r.clip->getPosition().getLength().inSeconds(), 2) + " s" : juce::String(); break;
            case 5:
                if (r.clip)
                {
                    const int stars = r.clip->state.getProperty ("tkRating", 0);
                    for (int i = 0; i < 5; ++i) t << juce::String::charToString (i < stars ? 0x2605 : 0x2606);
                }
                break;
            case 6: t = r.clip ? r.clip->state.getProperty ("tkComment").toString() : r.note; break;
            default: break;
        }
        g.drawText (t, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
    }

    void cellClicked (int row, int col, const juce::MouseEvent& e) override
    {
        if (row >= (int) rows.size()) return;
        auto& r = rows[(size_t) row];
        if (col == 5 && r.clip)
        {
            const int stars = juce::jlimit (0, 5, (int) (e.x / 16.0f) + 1);
            r.clip->state.setProperty ("tkRating", stars == (int) r.clip->state.getProperty ("tkRating", 0) ? 0 : stars, &edit.getUndoManager());
            table.repaint();
            return;
        }
        if (jump) jump (r.time);
    }

    void cellDoubleClicked (int row, int col, const juce::MouseEvent&) override
    {
        if (row >= (int) rows.size() || col != 6 || rows[(size_t) row].clip == nullptr) return;
        auto clip = rows[(size_t) row].clip;
        auto* w = new juce::AlertWindow ("Comment for take " + clip->getName(), {}, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("c", clip->state.getProperty ("tkComment").toString(), {});
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<TakeLogComponent> (this), w, clip] (int r)
        {
            if (safe == nullptr) return;               // the take log was closed meanwhile
            if (r == 1 && clip != nullptr) clip->state.setProperty ("tkComment", w->getTextEditorContents ("c"), &safe->edit.getUndoManager());
            safe->table.repaint();
        }), true);
    }

    void exportToCsv()
    {
        chooser = std::make_shared<juce::FileChooser> ("Export take log", edit.editFileRetriever().withFileExtension ("csv"), "*.csv", ! tonkori::testing::robotActive());
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            // (the chooser belongs to this component: it can't call back after the component is gone)
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            juce::String csv = "take,track,start_s,length_s,rating,comment\n";
            int take = 0;
            for (auto& r : rows)
                csv << (r.clip ? juce::String (++take) : juce::String ("note")) << ","
                    << (r.clip && r.clip->getTrack() ? r.clip->getTrack()->getName().quoted() : juce::String()) << ","
                    << juce::String (r.time.inSeconds(), 3) << ","
                    << (r.clip ? juce::String (r.clip->getPosition().getLength().inSeconds(), 3) : juce::String()) << ","
                    << (r.clip ? r.clip->state.getProperty ("tkRating", 0).toString() : juce::String()) << ","
                    << (r.clip ? r.clip->state.getProperty ("tkComment").toString() : r.note).quoted() << "\n";
            f.replaceWithText (csv);
        });
    }
};

void MainComponent::showTakeLog()
{
    if (edit == nullptr) return;
    if (takeLogWindow != nullptr && takeLogWindow->isVisible() && ! takeLogWindow->isMinimised()) { takeLogWindow = nullptr; return; }
    takeLogWindow = std::make_unique<ToolWindow> ("Take Log", new TakeLogComponent (*edit, [this] (te::TimePosition t)
    {
        setInsertMarker (t);
        if (edit && ! edit->getTransport().isPlaying()) edit->getTransport().setPosition (t);
    }), true, commandManager.getKeyMappings());
    takeLogWindow->setVisible (true);
    takeLogWindow->toFront (true);
}

void MainComponent::mirrorNewTakes (const juce::Array<juce::File>& files)
{
    const juce::File dest (props().getValue ("tkTakeMirror"));
    if (props().getValue ("tkTakeMirror").isEmpty() || files.isEmpty()) return;
    dest.createDirectory();
    juce::Component::SafePointer<MainComponent> safe (this);
    juce::Thread::launch ([files, dest, safe]
    {
        int ok = 0;
        for (auto& f : files)
        {
            const auto target = dest.getChildFile (f.getFileName());
            if (f.copyFileTo (target) && target.getSize() == f.getSize()) ++ok;
        }
        juce::MessageManager::callAsync ([safe, ok, n = files.size(), dest]
        {
            if (safe) safe->statusBar.flashMessage ("Mirrored " + juce::String (ok) + " of " + juce::String (n) + " new takes to " + dest.getFullPathName());
        });
    });
}

void MainComponent::setSourceDestPoint (int which)
{
    if (edit == nullptr || view == nullptr) return;
    auto& t = edit->getTransport();
    // while listening the point is where you are; stopped, it is the insert marker
    const double at = (t.isPlaying() ? t.getPosition() : insertMarker()).inSeconds();
    juce::Array<te::EditItemID> ids;
    for (auto* tr : getSelectedTracks()) if (dynamic_cast<te::AudioTrack*> (tr)) ids.add (tr->itemID);
    if (ids.isEmpty() && ! view->rangeTracks.isEmpty()) ids = view->rangeTracks;

    auto& p = view->srcDest;
    const bool source = which < 2;
    auto& tracks = source ? p.srcTracks : p.dstTracks;
    // the take layout: a source point with takes selected takes its source from their lanes (a grouped take from every
    // track of its group), and the destination defaults to the same tracks' main lanes
    const auto takeSrc = source ? tonkori::srcdest::takeSource (*edit, selectionManager.getSelectedObjects().getItemsOfType<te::Clip>())
                                : tonkori::srcdest::TakeSource();
    if (! takeSrc.tracks.isEmpty())
    {
        ids = takeSrc.tracks;
        p.srcLanes = takeSrc.lanes;
        if (p.dstTracks.isEmpty()) p.dstTracks = takeSrc.tracks;
    }
    else if (source && ! ids.isEmpty()) p.srcLanes.clear();
    if (! ids.isEmpty()) tracks = ids;
    if (tracks.isEmpty()) { statusBar.flashMessage ("Select the " + juce::String (source ? "source" : "destination") + " track(s) first"); return; }

    switch (which)
    {
        case 0: p.srcIn = at; break;
        case 1: p.srcOut = at; break;
        case 2: p.dstIn = at; break;
        default: p.dstOut = at; break;
    }
    const char* names[] = { "Source In", "Source Out", "Destination In", "Destination Out" };
    auto plan = tonkori::srcdest::resolve (*edit, p);
    statusBar.flashMessage (juce::String (names[which]) + " " + view->format (te::TimePosition::fromSeconds (at)) + " on "
                            + juce::String (tracks.size()) + " track(s)" + (plan.ok ? "    ready: " + plan.kind + " (Ctrl Return)" : juce::String()));
    view->changed();
}

void MainComponent::performSourceDest (bool insert)
{
    if (edit == nullptr || view == nullptr) return;
    const double xf = props().getDoubleValue ("tkSdXfadeMs", 10.0) / 1000.0;
    auto plan = tonkori::srcdest::perform (*edit, view->srcDest, insert ? tonkori::srcdest::Mode::insert : tonkori::srcdest::Mode::overwrite, xf);
    if (! plan.ok) { statusBar.flashMessage (plan.error); return; }
    setInsertMarker (te::TimePosition::fromSeconds (plan.dstOut));
    statusBar.flashMessage (plan.kind + (insert ? " insert" : " overwrite") + " done: " + view->format (te::TimePosition::fromSeconds (plan.dstIn))
                            + " - " + view->format (te::TimePosition::fromSeconds (plan.dstOut)) + ". Destination In is now at its end.");
    view->changed();
}

void MainComponent::setWaveMode (tonkori::ui::spectral::Mode mode)
{
    props().setValue ("tkWaveColours", (int) mode);
    if (view) { view->waveMode = mode; view->changed(); }
}

/** The spectra, bands and histories of the plug-ins, the goniometers and the meter bridge (ui/FrequencyColour.h). */
void MainComponent::setSpectraColours (bool on)
{
    props().setValue ("tkSpectraColours", on);
    tonkori::ui::spectral::inSpectra() = on;
    auto& desktop = juce::Desktop::getInstance();
    for (int i = desktop.getNumComponents(); --i >= 0;) if (auto* c = desktop.getComponent (i)) c->repaint();
}

bool MainComponent::midiEditorDocked() { return props().getBoolValue ("tkMidiEditorDocked", true); }

tonkori::midiedit::MidiEditor* MainComponent::currentMidiEditor()
{
    if (clipDock != nullptr && clipDock->isVisible()) return clipDock->getEditor();
    if (midiEditorWindow != nullptr && midiEditorWindow->isVisible()) return midiEditorWindow->getEditor();
    return nullptr;
}

bool MainComponent::midiEditorShowing()
{
    auto* e = currentMidiEditor();
    return e != nullptr && e->isShowing();
}

void MainComponent::closeMidiEditor()
{
    if (clipDock != nullptr) { clipDock->setVisible (false); clipDock->setEditor (nullptr); }
    if (midiEditorWindow != nullptr) midiEditorWindow->setVisible (false);
    resized();
}

/** Moves the editor between the dock (under the arrangement) and a window of its own, keeping its clip. */
void MainComponent::dockMidiEditor (bool docked)
{
    te::MidiClip::Ptr clip;
    if (auto* e = currentMidiEditor()) clip = e->getClip();
    props().setValue ("tkMidiEditorDocked", docked);
    if (clipDock != nullptr) { clipDock->setVisible (false); clipDock->setEditor (nullptr); }
    midiEditorWindow = nullptr;
    resized();
    if (clip != nullptr && edit != nullptr && te::findClipForID (*edit, clip->itemID) != nullptr) openMidiEditor (*clip, lastMidiEditorView);
}

void MainComponent::openMidiEditor (te::MidiClip& clip, int v)
{
    namespace me = tonkori::midiedit;
    const auto view = (me::View) juce::jlimit (0, 2, v);
    if (notesShowing()) closeNotes();                                                                // they lie in the same place
    if (midiEditorDocked())
    {
        if (clipDock == nullptr)
        {
            clipDock = std::make_unique<me::ClipDock>();
            clipDock->onHeightChange = [this] (int h) { clipDockHeight = juce::jlimit (160, juce::jmax (200, getHeight() - 200), h); clipDockLarge = false; resized(); };
            addChildComponent (*clipDock);
        }
        auto* current = clipDock->getEditor();
        if (clipDock->isVisible() && current != nullptr && current->getClip() == &clip && v == lastMidiEditorView)
        {
            closeMidiEditor();                                       // the same clip again: closes it, as it opened it
            return;
        }
        lastMidiEditorView = v;
        if (current == nullptr || current->getClip() != &clip)
        {
            auto e = std::make_unique<me::MidiEditor> (clip, view);
            connectMidiEditor (e->getState());
            e->onPopOut = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe) safe->dockMidiEditor (false); }); };
            e->onMaximise = [this] { clipDockLarge = ! clipDockLarge; resized(); };
            clipDock->setEditor (std::move (e));
            clipDock->getEditor()->fitOnOpen();
        }
        else current->showView (view);
        if (midiEditorWindow != nullptr) midiEditorWindow->setVisible (false);
        clipDock->setVisible (true);
        resized();
        clipDock->getEditor()->grab();
        return;
    }
    if (midiEditorWindow != nullptr && midiEditorWindow->isVisible() && ! midiEditorWindow->isMinimised()
         && midiEditorWindow->getClip() == &clip && v == lastMidiEditorView)
    {
        midiEditorWindow->setVisible (false);                     // the same clip again: closes it, as it opened it
        return;
    }
    lastMidiEditorView = v;
    auto dockIt = [this] { dockMidiEditor (true); };
    if (midiEditorWindow == nullptr) midiEditorWindow = std::make_unique<me::MidiEditorWindow> (clip, view, nullptr, dockIt);
    else midiEditorWindow->open (clip, view);
    if (auto* e = currentMidiEditor()) connectMidiEditor (e->getState());
}

/** The MIDI editor's part in the session: its cursor is the session's, its view follows what plays when the arrangement's does. */
void MainComponent::connectMidiEditor (tonkori::midiedit::EditorState& s)
{
    using Safe = juce::Component::SafePointer<MainComponent>;
    s.locate = [safe = Safe (this)] (te::TimePosition t) { if (safe != nullptr) safe->locateLive (t); };
    s.placeCursor = [safe = Safe (this)] (te::TimePosition t) { if (safe != nullptr && safe->view) { safe->view->cursorTo (t); safe->view->changed(); } };
    s.cursorTime = [safe = Safe (this)] { return safe != nullptr ? safe->insertMarker() : te::TimePosition(); };
    s.following = [safe = Safe (this)] { return safe == nullptr || ! safe->view || safe->view->isFollowing(); };
    s.handMoved = [safe = Safe (this)] { if (safe != nullptr && safe->view) safe->view->userMovedView(); };
}

juce::String MainComponent::getTheme()
{
    return tonkori::ui::migrateSchemeName (props().getValue ("tkTheme", tonkori::ui::themes::defaultChoice()));
}

void MainComponent::themeChanged()
{
    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->setBackgroundColour (tonkori::ui::colours::bg);
    if (view) view->changed();
    menuItemsChanged();
}

juce::String MainComponent::exportName() const
{
    if (edit == nullptr) return "Untitled";
    // Build 71: the session as it is called now (its file), not the name it was first given
    return tonkori::dialogs::exportName (tonkori::session::editFile (*edit), edit->getName());
}

juce::File MainComponent::dialogFolder (bool forExport)
{
    const auto session = edit != nullptr ? tonkori::session::editFile (*edit) : juce::File();
    const juce::File last (props().getValue (forExport ? "tkLastExportFolder" : "tkLastSessionFolder"));
    auto fallback = forExport ? getSessionsFolder().getParentDirectory().getChildFile ("Exports") : getSessionsFolder();
    if (forExport) fallback.createDirectory();
    return tonkori::dialogs::startFolder (session, last, fallback);
}

bool MainComponent::cancelledSo (const juce::String& what)
{
    if (! tonkori::progressWasCancelled()) return false;
    tonkori::safety::note (what + " cancelled");
    statusBar.flashMessage (what + " cancelled");
    return true;
}

/** The window's title is the session's name, with "Edited" while it has unsaved changes; on
    the Mac the title bar also carries the session file (its icon: Command-click for the path)
    and the unsaved dot in the close button. */
void MainComponent::updateWindowTitle()
{
    auto* window = findParentComponentOfClass<juce::DocumentWindow>();
    if (window == nullptr || edit == nullptr) return;
    const auto file = tonkori::session::editFile (*edit);
    const bool edited = edit->hasChangedSinceSaved();
    const auto title = file.getFileNameWithoutExtension() + (edited ? juce::String (" ") + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")) + " Edited" : juce::String());
    if (window->getName() != title) window->setName (title);
    if (auto* peer = window->getPeer())
        tonkori::platform::setWindowDocument (peer->getNativeHandle(), file.getFullPathName().toStdString(), edited);
}

//==============================================================================
// Reading: text size, interface zoom, material

void MainComponent::applyReadingPrefs()
{
    namespace tu = tonkori::ui;
    tu::textScale = tu::textScaleSteps()[(size_t) juce::jlimit (0, 3, props().getIntValue ("tkTextSize", 1))];
    static const float zooms[] { 1.0f, 1.1f, 1.25f, 1.5f };
    juce::Desktop::getInstance().setGlobalScaleFactor (zooms[juce::jlimit (0, 3, props().getIntValue ("tkUiZoom", 0))]);
    tu::material::strength() = (tu::material::Strength) juce::jlimit (0, 2, props().getIntValue ("tkMaterial", 1));
    tu::relief::amount() = tu::relief::steps()[(size_t) juce::jlimit (0, 2, props().getIntValue ("tkRelief", 2))];
    tu::motion::mode() = getMotionStep() == 1 ? tu::motion::Mode::reduced : tu::motion::Mode::smooth;
    tu::colours::gridLook().brightness = juce::jlimit (0, 2, props().getIntValue ("tkGridBrightness", 1));
    tu::colours::gridLook().opacity = juce::jlimit (0, 3, props().getIntValue ("tkGridOpacity", 3));
}

int MainComponent::getReliefStep() { return juce::jlimit (0, 2, props().getIntValue ("tkRelief", 2)); }

/** Motion: Smooth (the default: eased views, keys that spring, glows that fade), or Reduced, where everything goes
    straight to where it is going. */
int MainComponent::getMotionStep() { return juce::jlimit (0, 1, props().getIntValue ("tkMotion", 0)); }

void MainComponent::setMotionStep (int step)
{
    step = juce::jlimit (0, 1, step);
    props().setValue ("tkMotion", step);
    applyReadingPrefs();
    statusBar.flashMessage ("Motion: " + juce::String (step == 0 ? "Smooth" : "Reduced"));
}

juce::File MainComponent::getLibraryFolder() { return tonkori::library::sharedFolder(); }

int MainComponent::getMpeMode (const juce::String& input) { return juce::jlimit (0, 2, props().getIntValue ("tkMpe " + input, 0)); }

void MainComponent::setMpeMode (const juce::String& input, int mode)
{
    props().setValue ("tkMpe " + input, juce::jlimit (0, 2, mode));
    applyMpeInputs();
}

void MainComponent::applyMpeInputs()
{
    juce::StringArray nowMpe;
    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr || d->getDeviceType() != te::InputDevice::physicalMidiDevice) continue;
        const bool on = tonkori::mpe::resolves ((tonkori::mpe::InputMode) getMpeMode (d->getName()), d->getName());
        if (tonkori::mpe::applyToInput (*d, on) && on) nowMpe.add (d->getName());
    }
    if (! nowMpe.isEmpty()) statusBar.flashMessage ("MPE input: " + nowMpe.joinIntoString (", ") + " (each note's bend, pressure and slide recorded into the note)");
}

void MainComponent::chooseLibraryFolder (std::function<void()> then)
{
    chooser = makeChooser ("The library folder", tonkori::library::sharedFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<MainComponent> (this), then] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (f == juce::File() || ! f.isDirectory()) return;
        safe->props().setValue ("tkLibraryFolder", f.getFullPathName());
        tonkori::library::configuredFolder() = f;
        safe->statusBar.flashMessage ("Library: " + f.getFullPathName());
        if (then) then();
    });
}

/** Depth: Flat (as before build 40), Soft, Full. Layouts keep room for shadows, so every panel is made again. */
void MainComponent::setReliefStep (int step)
{
    step = juce::jlimit (0, 2, step);
    if (step == getReliefStep()) return;
    props().setValue ("tkRelief", step);
    applyReadingPrefs();
    rebuildInterface();
    statusBar.flashMessage ("Relief: " + juce::String (tonkori::ui::relief::stepName (step)));
}

int MainComponent::getTextSizeStep()  { return juce::jlimit (0, 3, props().getIntValue ("tkTextSize", 1)); }
int MainComponent::getZoomStep()      { return juce::jlimit (0, 3, props().getIntValue ("tkUiZoom", 0)); }
int MainComponent::getMaterialStep()  { return juce::jlimit (0, 2, props().getIntValue ("tkMaterial", 1)); }

void MainComponent::setTextSizeStep (int step)
{
    step = juce::jlimit (0, 3, step);
    if (step == getTextSizeStep()) return;
    props().setValue ("tkTextSize", step);
    applyReadingPrefs();
    rebuildInterface();
    statusBar.flashMessage ("Text size: " + juce::String (tonkori::ui::textScaleName (step)) + "  (Ctrl Option = and Ctrl Option -)");
}

void MainComponent::setZoomStep (int step)
{
    step = juce::jlimit (0, 3, step);
    props().setValue ("tkUiZoom", step);
    applyReadingPrefs();
    resized();
    repaint();
}

void MainComponent::setMaterialStep (int step)
{
    props().setValue ("tkMaterial", juce::jlimit (0, 2, step));
    applyReadingPrefs();
    for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
        if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i)) w->repaint();
}

void MainComponent::rebuildInterface()
{
    if (edit == nullptr || view == nullptr) return;
    transportWindow = nullptr;
    mixerWindow = nullptr;
    mixer = nullptr;
    inspector = nullptr;
    arrange = nullptr;
    toolbar = nullptr;
    statusBar.refreshFonts();
    buildEditWindow();
    resized();
    for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
        if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i)) w->repaint();
    commandManager.commandStatusChanged();
}

void MainComponent::toggleListen()
{
    if (listenOverlay != nullptr)
    {
        if (listenContext != nullptr && edit != nullptr && edit->getCurrentPlaybackContext() == listenContext)
            listenContext->masterLevels.removeClient (listenClient);     // only while that context still exists
        listenContext = nullptr;
        listenOverlay = nullptr;
        commandManager.commandStatusChanged();
        grabKeyboardFocus();
        return;
    }
    if (edit == nullptr) return;
    listenContext = edit->getCurrentPlaybackContext();
    if (listenContext != nullptr) listenContext->masterLevels.addClient (listenClient);
    tonkori::ui::ListenOverlay::Source src;
    src.position = [this] { return edit ? edit->getTransport().getPosition().inSeconds() : 0.0; };
    src.length = [this] { return edit ? juce::jmax (1.0, edit->getLength().inSeconds()) : 1.0; };
    src.playing = [this] { return edit != nullptr && edit->getTransport().isPlaying(); };
    src.timecode = [this]
    {
        const int s = (int) (edit ? edit->getTransport().getPosition().inSeconds() : 0.0);
        return juce::String::formatted ("%02d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
    };
    src.level = [this]
    {
        if (listenContext == nullptr || edit == nullptr || edit->getCurrentPlaybackContext() != listenContext) return 0.0f;
        const float db = juce::jmax (listenClient.getAndClearAudioLevel (0).dB, listenClient.getAndClearAudioLevel (1).dB);
        return juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    };
    listenOverlay = std::make_unique<tonkori::ui::ListenOverlay> (std::move (src), [this] { if (listenOverlay) toggleListen(); });
    addAndMakeVisible (*listenOverlay);
    listenOverlay->setBounds (getLocalBounds());
    listenOverlay->toFront (true);
    listenOverlay->grabKeyboardFocus();
    commandManager.commandStatusChanged();
}

void MainComponent::setTheme (const juce::String& choice)
{
    props().setValue ("tkTheme", choice);
    tonkori::ui::themes::apply (choice, lookAndFeel);
    themeChanged();
    statusBar.flashMessage ("Interface colors: " + choice + (tonkori::ui::themes::isAuto (choice) ? " (now " + tonkori::ui::colours::schemeName + ")" : juce::String()));
}

void MainComponent::tabToTransient (bool forward)
{
    // Pro Tools' Tab to Transient: the edit cursor goes to the next (or previous) attack of the selected audio clip,
    // or of the clip under the cursor on the selected track. The attacks are those the warp markers are placed on.
    if (edit == nullptr) return;
    const auto at = insertMarker();
    te::AudioClipBase* clip = nullptr;
    for (auto* c : getSelectedClips()) if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) { clip = ac; break; }
    if (clip == nullptr)
        for (auto* t : selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>())
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c); ac != nullptr && clip == nullptr && c->getPosition().time.containsInclusive (at)) clip = ac;
    if (clip == nullptr) { statusBar.flashMessage ("Tab to Transient: select an audio clip first"); return; }
    const auto pos = clip->getPosition();
    const auto key = clip->itemID.toString() + "|" + tonkori::tempo::originalOf (*clip).getFullPathName() + "|" + tonkori::tempo::textOf (tonkori::tempo::markers (*clip)) + (clip->getIsReversed() ? "|r|" : "|") + juce::String (pos.getStart().inSeconds(), 6)
                   + "|" + juce::String (pos.getOffset().inSeconds(), 6) + "|" + juce::String (pos.getLength().inSeconds(), 6) + "|" + juce::String (clip->getSpeedRatio(), 6);
    auto it = attackCache.find (key);
    if (it == attackCache.end())
    {
        namespace tp = tonkori::tempo;
        tp::AttackSearch search;
        std::vector<tp::Attack> found;
        const te::Clip::Ptr keep (clip);
        if (! tp::attackSearch (*clip, search)) { statusBar.flashMessage ("Tab to Transient: the clip's audio could not be read"); return; }
        if (! tonkori::runListening ("Finding the attacks...", search.source.seconds(), [&] (std::function<bool (double)> progress) { return tp::attacks (search, 0.08, found, progress); })
            || edit == nullptr) return;
        std::vector<double> times;
        for (auto& a : found) times.push_back (a.edit);
        if (attackCache.size() > 64) attackCache.clear();
        it = attackCache.emplace (key, std::move (times)).first;
    }
    if (auto t = tonkori::tempo::attackFrom (it->second, at.inSeconds(), forward)) setInsertMarker (te::TimePosition::fromSeconds (*t));
    else setInsertMarker (forward ? pos.getEnd() : pos.getStart());      // past the last attack: the clip's edge, as Pro Tools does
}

void MainComponent::convertToMidi (int kindIndex)
{
    namespace a2m = tonkori::a2m;
    if (edit == nullptr) return;
    const auto kind = (a2m::Kind) kindIndex;
    auto clips = selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>();
    bool wholeTracks = false;
    if (clips.isEmpty())
    {
        // selected tracks: every audio clip on them, each track to one MIDI track under it
        for (auto* t : selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>())
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) clips.add (ac);
        wholeTracks = ! clips.isEmpty();
    }
    if (clips.isEmpty())
    {
        statusBar.flashMessage ("Select an audio clip or a track first (or right-click it > Convert to MIDI)");
        return;
    }

    struct Job : public tonkori::ProgressWindow
    {
        Job (a2m::Kind k, std::vector<a2m::ClipStream>& a, std::vector<std::vector<a2m::Event>>& r)
            : ProgressWindow ("Converting " + a2m::kindName (k).toLowerCase() + " to MIDI...", true, true), kind (k), audio (a), results (r) {}
        void run() override
        {
            // each clip is read from its file as it is needed: a long one takes no more memory than a short one
            for (size_t i = 0; i < audio.size() && ! threadShouldExit(); ++i)
            {
                const auto source = audio[i].mono (unread);
                juce::int64 reached = 0;
                const tonkori::notes::MonoSource watched { source.length, [&] (juce::int64 at, int n, float* to) { source.read (at, n, to); reached = juce::jmax (reached, at + n); } };
                if (! a2m::convert (kind, watched, audio[i].sampleRate, results[i], [&]
                    {
                        setProgress (((double) i + juce::jlimit (0.0, 1.0, (double) reached / (double) juce::jmax ((juce::int64) 1, source.length))) / (double) audio.size());
                        return ! threadShouldExit();
                    })) return;
            }
        }
        a2m::Kind kind;
        std::shared_ptr<std::atomic<bool>> unread = std::make_shared<std::atomic<bool>> (false);       // a file stopped answering
        std::vector<a2m::ClipStream>& audio;
        std::vector<std::vector<a2m::Event>>& results;
    };

    std::vector<a2m::ClipStream> audio (clips.size());
    std::vector<te::AudioClipBase*> ok;
    for (int i = 0; i < clips.size(); ++i)
        if (a2m::ClipStream::of (*clips[i], audio[(size_t) ok.size()])) ok.push_back (clips[i]);
    audio.resize (ok.size());
    if (ok.empty()) { statusBar.flashMessage ("Could not read the selected clip's audio"); return; }

    std::vector<std::vector<a2m::Event>> results (ok.size());
    Job job (kind, audio, results);
    if (! tonkori::runCancellable (job)) return;   // cancelled (or the app is quitting, or the memory ran short)
    if (*job.unread) { statusBar.flashMessage ("Convert to MIDI: a clip's audio could not be read to its end; nothing changed"); return; }

    edit->getUndoManager().beginNewTransaction ("Convert " + a2m::kindName (kind) + " to MIDI");
    int notes = 0;
    te::SelectableList made;
    // the clips of one track go to one new MIDI track right under it
    std::map<te::AudioTrack*, te::AudioTrack*> madeFor;
    std::map<te::AudioTrack*, int> clipsOn;
    for (auto* c : ok) if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack())) ++clipsOn[t];
    for (size_t i = 0; i < ok.size(); ++i)
    {
        auto* src = dynamic_cast<te::AudioTrack*> (ok[i]->getTrack());
        auto* into = src != nullptr && madeFor.count (src) ? madeFor[src] : nullptr;
        const auto name = src != nullptr && (wholeTracks || clipsOn[src] > 1) ? src->getName() + " - " + a2m::kindName (kind) + " MIDI" : juce::String();
        if (auto* mc = a2m::apply (*ok[i], kind, results[i], audio[i].timing(), into, name))
        {
            made.add (mc);
            if (src != nullptr) madeFor[src] = dynamic_cast<te::AudioTrack*> (mc->getTrack());
        }
        notes += (int) results[i].size();
    }
    // Mute Source (Clip > Convert to MIDI): whole tracks are muted as tracks, single clips as clips; in the same undo step
    const bool muteSource = props().getBoolValue ("tkMidiMuteSource", false);
    if (muteSource)
    {
        if (wholeTracks) { for (auto& [src, midi] : madeFor) tonkori::trackops::muteUndoably (*src, true); }
        else for (auto* c : ok) c->setMuted (true);
    }
    selectionManager.select (made);
    const int tracksMade = (int) madeFor.size();
    statusBar.flashMessage (a2m::kindName (kind) + " to MIDI: " + juce::String (notes) + (notes == 1 ? " note" : " notes") + " on "
                            + (tracksMade == 1 ? juce::String ("a new track under the original") : juce::String (tracksMade) + " new tracks, each under its original")
                            + ", with an instrument. "
                            + (kind == a2m::Kind::drums ? "Kick C1, snare D1, hi-hat F#1." : "Swap the synth from the track's plug-ins if you like."));
    if (notes == 0)
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Convert to MIDI",
            "No " + a2m::kindName (kind).toLowerCase() + " notes were found in this audio. A mix of several instruments converts best after "
            "Separate Stems; for chords, use Convert Harmony; for beats, Convert Drums.");
}

juce::Array<te::AudioClipBase*> MainComponent::clipsForStems()
{
    juce::Array<te::AudioClipBase*> clips;
    for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>()) clips.add (c);
    if (clips.isEmpty())
        for (auto* t : selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>())
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c); ac != nullptr && ! ac->isMuted()) clips.add (ac);
    return clips;
}

// How fast this Mac separates, as its own runs have shown (stems/StemPlan.h). (What it showed before the network was one graph is forgotten.)
static tonkori::stems::Pace stemPace (juce::PropertiesFile& p, tonkori::stems::Quality q)
{
    tonkori::stems::Pace pace;
    const auto known = p.getDoubleValue (q == tonkori::stems::Quality::best ? "tkStemsPaceBest2" : "tkStemsPaceFast2", 0.0);
    if (known <= 0.0) return pace;
    (q == tonkori::stems::Quality::best ? pace.best : pace.fast) = known;
    pace.measured = true;
    return pace;
}

void MainComponent::separateStems()
{
    namespace st = tonkori::stems;
    if (edit == nullptr) return;
    const auto clips = clipsForStems();
    if (clips.isEmpty()) { statusBar.flashMessage ("Separate Stems: select an audio clip (or a track) first"); return; }

    auto& p = props();
    const int q = p.getIntValue ("tkStemsQuality", 0);
    auto status = [] (st::Quality k)
    {
        const auto n = st::bytesToFetch (k);
        return n == 0 ? juce::String ("ready") : "needs " + tonkori::numbers::whole ((double) n / 1.0e6) + " MB, fetched once and checked";
    };
    const auto intro = juce::String (clips.size()) + (clips.size() == 1 ? " clip" : " clips") + " into instruments, each on a new track under its own, in a group; "
        "the clip is muted. One Undo brings it all back.\n\nFast: drums, bass, vocals, other (" + status (st::Quality::fast) + ").\n"
        "Best: drums, bass, vocals, guitar, piano, other, about five times as long (" + status (st::Quality::best) + ").\n\n";
    std::vector<st::ClipLength> lengths;
    for (auto* c : clips) if (tonkori::a2m::ClipStream s; tonkori::a2m::ClipStream::of (*c, s)) lengths.push_back ({ s.length, s.sampleRate });
    if (lengths.empty()) { statusBar.flashMessage ("Separate Stems: could not read the clip's audio"); return; }
    const auto on = st::machine() (tonkori::consolidate::audioFolder (*edit));
    auto* aw = new juce::AlertWindow ("Separate Stems", intro, juce::MessageBoxIconType::NoIcon, this);
    aw->addComboBox ("quality", { "Fast", "Best" }, "Quality");
    aw->getComboBoxComponent ("quality")->setSelectedItemIndex (q, juce::dontSendNotification);
    aw->addComboBox ("purity", { "Off (the separator's stems)", "Light (30 %)", "Standard (60 %)", "Strong (90 %)" }, "Purity: bleed and noise cleaned out");
    const double pur = p.getDoubleValue ("tkStemsPurity", 0.6);
    aw->getComboBoxComponent ("purity")->setSelectedItemIndex (pur <= 0.0 ? 0 : pur < 0.45 ? 1 : pur < 0.75 ? 2 : 3, juce::dontSendNotification);
    aw->addComboBox ("residual", { "Keep a Residual track (stems + Residual = the clip)", "No Residual track" }, "What is left over");
    aw->getComboBoxComponent ("residual")->setSelectedItemIndex (p.getBoolValue ("tkStemsResidual", true) ? 0 : 1, juce::dontSendNotification);
    aw->addComboBox ("midi", { "Audio stems only", "Also convert each stem to MIDI (drums, melody, harmony)" }, "MIDI");
    aw->getComboBoxComponent ("midi")->setSelectedItemIndex (p.getBoolValue ("tkStemsMidi", false) ? 1 : 0, juce::dontSendNotification);
    aw->addButton ("Separate", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    const auto chosen = [aw]
    {
        st::SeparateOptions o;
        o.quality = aw->getComboBoxComponent ("quality")->getSelectedItemIndex() == 1 ? st::Quality::best : st::Quality::fast;
        o.purity = std::array<double, 4> { 0.0, 0.3, 0.6, 0.9 }[(size_t) juce::jlimit (0, 3, aw->getComboBoxComponent ("purity")->getSelectedItemIndex())];
        o.residual = aw->getComboBoxComponent ("residual")->getSelectedItemIndex() == 0;
        o.toMidi = aw->getComboBoxComponent ("midi")->getSelectedItemIndex() == 1;
        return o;
    };
    // what the choices take on this Mac, worked out again with every change of them; a job that does not fit is offered in
    // sections, and one that does not fit in sections either cannot be begun
    auto* go = dynamic_cast<juce::TextButton*> (aw->getButton (0));
    const auto look = [aw, go, intro, lengths, on, chosen, &p]
    {
        const auto o = chosen();
        const auto pace = stemPace (p, o.quality);
        const auto plan = st::planFor (lengths, o, on, pace);
        if (go != nullptr)
        {
            go->setButtonText (plan.canRun() && ! plan.fits() ? "Work in Sections" : "Separate");
            go->changeWidthToFitText (go->getHeight());
            go->setEnabled (plan.canRun());
        }
        aw->setMessage (intro + st::wordsFor (plan, pace));
        tonkori::ui::roomForButtons (*aw);
    };
    for (auto* name : { "quality", "purity", "residual", "midi" }) aw->getComboBoxComponent (name)->onChange = look;
    look();
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, chosen] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const auto o = chosen();
        const int quality = o.quality == st::Quality::best ? 1 : 0;
        const double purity = o.purity;
        const bool residual = o.residual, midi = o.toMidi;
        auto& pp = props();
        pp.setValue ("tkStemsQuality", quality); pp.setValue ("tkStemsPurity", purity);
        pp.setValue ("tkStemsResidual", residual); pp.setValue ("tkStemsMidi", midi);
        // after the dialog has gone: the work shows its own progress window
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), quality, purity, residual, midi]
        {
            if (safe != nullptr) safe->runSeparateStems (quality, purity, residual, midi);
        });
    }), true);
}

/** The stem models, on this Mac: fetched when they are not. False, and why on the status bar, when they cannot be. */
bool MainComponent::fetchStemModels (tonkori::stems::Quality quality, const juce::String& forWhat)
{
    namespace st = tonkori::stems;
    // the models, once: fetched (and checked) with a progress window
    const auto folder = st::modelFolder();
    if (! st::missingFor (quality, folder).empty())
    {
        struct Fetch : public tonkori::ProgressWindow
        {
            // a Cancel waits up to 30 s for the thread (a connection can take 20 s to time out): JUCE ends a
            // thread that outlasts that wait by force, and that ends the app
            Fetch (st::Quality qq, juce::File f) : ProgressWindow ("Fetching the stem models (once)...", true, true, 30000), q (qq), folder (f) {}
            void run() override
            {
                problem = st::fetchModels (q, folder, [this] (double p, const juce::String& what)
                {
                    setProgress (p);
                    setStatusMessage (what);
                    return ! threadShouldExit();
                });
            }
            st::Quality q;
            juce::File folder;
            juce::String problem;
        } fetch (quality, folder);
        if (! tonkori::runCancellable (fetch) || fetch.problem == "cancelled") { statusBar.flashMessage (forWhat + ": the models were not fetched (cancelled)"); return false; }
        if (fetch.problem.isNotEmpty() || ! st::missingFor (quality, folder).empty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, forWhat,
                "The stem models could not be fetched. Check the internet connection and try again.\n\n" + fetch.problem);
            return false;
        }
    }
    return true;
}

int MainComponent::runSeparateStems (int qualityIndex, double purity, bool residual, bool toMidi)
{
    namespace st = tonkori::stems;
    if (edit == nullptr) return 0;
    const auto quality = qualityIndex == 1 ? st::Quality::best : st::Quality::fast;
    const auto clips = clipsForStems();
    if (clips.isEmpty()) return 0;

    if (! fetchStemModels (quality, "Separate Stems")) return 0;

    st::SeparateOptions o;
    o.quality = quality; o.purity = purity; o.residual = residual; o.toMidi = toMidi;
    std::vector<tonkori::a2m::ClipStream> audio;
    std::vector<te::Clip::Ptr> ok;                  // held: the job can take hours
    std::vector<st::ClipLength> lengths;
    for (auto* c : clips)
        if (tonkori::a2m::ClipStream s; tonkori::a2m::ClipStream::of (*c, s))
        {
            lengths.push_back ({ s.length, s.sampleRate });
            audio.push_back (std::move (s));
            ok.push_back (c);
        }
    if (ok.empty()) { statusBar.flashMessage ("Separate Stems: could not read the clip's audio"); return 0; }

    // a last look, now that the models are here: nothing is begun that this Mac has no room for
    const auto beside = tonkori::consolidate::audioFolder (*edit);
    const auto pace = stemPace (props(), quality);
    const auto plan = st::planFor (lengths, o, st::machine() (beside), pace);
    if (! plan.canRun())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Separate Stems", st::wordsFor (plan, pace));
        statusBar.flashMessage (plan.memoryFits ? "Separate Stems: the disk has no room for it" : "Separate Stems: this Mac's memory has no room for it, with " + tonkori::memory::amount (plan.on.held) + " held by the session");
        return 0;
    }
    o.threads = plan.threads;
    o.section = plan.way().section;

    struct Work : public tonkori::ProgressWindow
    {
        // the window waits for the work however long that takes, and never ends its thread by force (that ends the app); the
        // work hears a Cancel within a second or two (self-test group 241)
        Work (const std::vector<tonkori::a2m::ClipStream>& a, const st::SeparateOptions& oo, juce::File models, juce::File to)
            : ProgressWindow ("Separating stems...", true, true, -1), audio (a), o (oo), folder (models), beside (to), results (a.size()) {}
        void run() override
        {
            const auto began = juce::Time::getMillisecondCounterHiRes();
            for (size_t i = 0; i < audio.size() && ! threadShouldExit(); ++i)
            {
                results[i] = st::separateClip (audio[i], o, folder, beside, [this, i, began] (double p, const juce::String& what)
                {
                    const double all = ((double) i + p) / (double) audio.size(), taken = (juce::Time::getMillisecondCounterHiRes() - began) / 1000.0;
                    setProgress (all);
                    setStatusMessage (what + (audio.size() > 1 ? "  (clip " + juce::String ((int) i + 1) + " of " + juce::String ((int) audio.size()) + ")" : juce::String())
                                      + (taken > 20.0 && all > 0.04 ? "\nAbout " + st::plan::time (taken * (1.0 - all) / all) + " left" : juce::String()));
                    return ! threadShouldExit();
                });
                if (results[i].cancelled || results[i].error.isNotEmpty()) return;
            }
        }
        const std::vector<tonkori::a2m::ClipStream>& audio;
        st::SeparateOptions o;
        juce::File folder, beside;
        std::vector<st::Separated> results;
    } work (audio, o, st::modelFolder(), beside);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    if (! tonkori::runCancellable (work)) { statusBar.flashMessage ("Separate Stems cancelled: nothing changed"); return 0; }
    for (auto& r : work.results)
        if (r.cancelled) { statusBar.flashMessage ("Separate Stems cancelled: nothing changed"); return 0; }
        else if (r.error.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Separate Stems", r.error);
            return 0;
        }
    // how fast this Mac was, for the next estimate (a short clip says little: the models work in pieces of eight seconds)
    if (double seconds = 0, heard = 0; ! work.results.empty())
    {
        for (auto& r : work.results) { seconds += r.modelSeconds; heard += r.modelAudio; }
        if (heard >= 30.0) props().setValue (quality == st::Quality::best ? "tkStemsPaceBest2" : "tkStemsPaceFast2", st::Pace::measuredPace (seconds, heard, work.results.front().workers));
    }

    edit->getUndoManager().beginNewTransaction ("Separate Stems");
    int made = 0, notes = 0;
    te::SelectableList groupsMade;
    for (size_t i = 0; i < ok.size(); ++i)
    {
        auto* clip = dynamic_cast<te::AudioClipBase*> (ok[i].get());
        if (clip == nullptr) continue;
        auto placed = st::place (*clip, audio[i], work.results[i]);
        if (placed.error.isNotEmpty()) { statusBar.flashMessage ("Separate Stems: " + placed.error); continue; }
        made += placed.stemTracks.size();
        notes += placed.notes;
        if (placed.group != nullptr) groupsMade.add (placed.group);
    }
    selectionManager.select (groupsMade);
    if (view) view->changed();
    const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
    statusBar.flashMessage ("Separate Stems: " + juce::String (made) + " stem tracks in " + juce::String ((int) std::lround (secs)) + " s"
                            + (toMidi ? ", " + juce::String (notes) + " MIDI notes under them" : juce::String())
                            + ". The clip is muted; Undo brings it all back.");
    return made;
}

void MainComponent::findSimilarSound()
{
    namespace sp = tonkori::ui::spectral;
    if (edit == nullptr || view == nullptr || spectralCache == nullptr) return;
    auto* clip = dynamic_cast<te::AudioClipBase*> (getSelectedClips().getFirst());
    if (clip == nullptr) { statusBar.flashMessage ("Select an audio clip, then a time range in it (or put the insert marker on it)"); return; }

    // pattern: the time selection inside the clip, else 300 ms from the insert marker
    const auto pos = clip->getPosition();
    te::TimeRange pattern { insertMarker(), insertMarker() + te::TimeDuration::fromSeconds (0.3) };
    if (view->timeSelection) pattern = *view->timeSelection;
    pattern = pattern.getIntersectionWith (pos.time);
    if (pattern.getLength().inSeconds() < 0.08) { statusBar.flashMessage ("The pattern must lie inside the selected clip"); return; }
    const double speed = clip->getSpeedRatio();
    auto toSource = [&] (te::TimePosition t) { return (t - pos.getStart() + pos.getOffset()).inSeconds() * speed; };

    const auto file = clip->getOriginalFile();
    if (spectralCache->find (file) == nullptr) { spectralCache->get (file); statusBar.flashMessage ("Analysing the audio; try again in a moment"); return; }

    juce::Array<juce::File> files;
    juce::Array<te::AudioClipBase*> clips;
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips())
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (c); ac != nullptr && ! tonkori::takes::isTake (*ac) && ! ac->getIsReversed())
            {
                clips.add (ac);
                files.addIfNotAlreadyThere (ac->getOriginalFile());
                spectralCache->get (ac->getOriginalFile());
            }

    auto matches = sp::findSimilar (*spectralCache, file, toSource (pattern.getStart()), toSource (pattern.getEnd()), files);

    // source positions back onto the timeline, wherever a clip plays that part of that file
    view->similarHits.clear();
    for (auto& m : matches)
        for (auto* ac : clips)
        {
            if (ac->getOriginalFile() != m.file) continue;
            const auto p = ac->getPosition();
            const double sp0 = p.getOffset().inSeconds() * ac->getSpeedRatio();
            const double sp1 = sp0 + p.getLength().inSeconds() * ac->getSpeedRatio();
            if (m.sourceStart < sp0 || m.sourceEnd > sp1) continue;
            auto toTime = [&] (double s) { return p.getStart() + te::TimeDuration::fromSeconds (s / ac->getSpeedRatio() - p.getOffset().inSeconds()); };
            view->similarHits.push_back ({ ac->getTrack()->itemID, { toTime (m.sourceStart), toTime (m.sourceEnd) }, m.score });
        }
    std::sort (view->similarHits.begin(), view->similarHits.end(), [] (auto& a, auto& b) { return a.range.getStart() < b.range.getStart(); });
    view->currentSimilar = -1;
    view->changed();
    statusBar.flashMessage (view->similarHits.empty() ? juce::String ("No similar sound found")
                                                       : juce::String ((int) view->similarHits.size()) + " similar places marked: Cmd Opt . / , to step through");
}

void MainComponent::jumpSimilar (int delta)
{
    if (view == nullptr || view->similarHits.empty() || edit == nullptr) return;
    const int n = (int) view->similarHits.size();
    view->currentSimilar = view->currentSimilar < 0 ? (delta > 0 ? 0 : n - 1) : (view->currentSimilar + delta + n) % n;
    const auto& h = view->similarHits[(size_t) view->currentSimilar];
    setInsertMarker (h.range.getStart());
    if (! edit->getTransport().isPlaying()) edit->getTransport().setPosition (h.range.getStart());
    statusBar.flashMessage ("Similar " + juce::String (view->currentSimilar + 1) + " of " + juce::String (n) + ": "
                            + juce::String ((int) h.score) + " % at " + view->format (h.range.getStart()));
    view->changed();
}

//==============================================================================
// Power: freeze, buffer modes, the Power window
bool MainComponent::monitoringInInterface() const
{
    return totalMix != nullptr && totalMix->isOn() && totalMix->client.isAnswering() && totalMix->monitorOn();
}

void MainComponent::setFrozen (te::AudioTrack& track, bool frozen)
{
    if (edit == nullptr) return;
    te::AudioTrack::Ptr keep (&track);
    if (frozen && track.edit.getTransport().isRecording()) { statusBar.flashMessage ("Stop recording before freezing"); return; }
    tonkori::safety::note (juce::String (frozen ? "Freeze " : "Unfreeze ") + track.getName());
    const auto outcome = tonkori::power::freezeAsStep (track, frozen);       // one undo step; Tonkori places the Freeze Point
    if (frozen && tonkori::progressWasCancelled())
    {
        tonkori::power::applyFreeze (*keep, false);
        statusBar.flashMessage ("Freeze of " + keep->getName() + " cancelled: its plug-ins stay on");
    }
    else
        statusBar.flashMessage (tonkori::power::describeFreeze (*keep, outcome, frozen));   // Tonkori's words, never the engine's
    if (view) view->changed();
}

/** Freezes the selected tracks, or unfreezes them if the first one is frozen. Routing never refuses (64.1), and a bus
    freezes with what feeds it (64.3): a track that can't be frozen (nothing on it, or nothing playing into it) is said
    so in the status line and the others go ahead. */
void MainComponent::freezeSelectedTracks()
{
    if (edit == nullptr) return;
    juce::Array<te::AudioTrack::Ptr> tracks;
    for (auto* t : getSelectedTracks()) if (auto* at = dynamic_cast<te::AudioTrack*> (t)) tracks.add (at);
    if (tracks.isEmpty()) { statusBar.flashMessage ("Select a track to freeze"); return; }
    if (edit->getTransport().isRecording()) { statusBar.flashMessage ("Stop recording before freezing"); return; }
    const bool freeze = ! tonkori::power::isFrozen (*tracks.getFirst());
    if (tracks.size() == 1) { setFrozen (*tracks.getFirst(), freeze); return; }

    int done = 0;
    juce::StringArray skipped;
    for (auto& t : tracks)
    {
        if (tonkori::power::isFrozen (*t) == freeze) continue;
        tonkori::safety::note (juce::String (freeze ? "Freeze " : "Unfreeze ") + t->getName());
        const auto outcome = tonkori::power::freezeAsStep (*t, freeze);
        if (freeze && tonkori::progressWasCancelled())
        {
            tonkori::power::applyFreeze (*t, false);
            statusBar.flashMessage ("Freeze cancelled at " + t->getName() + ": " + juce::String (done) + " frozen before it");
            if (view) view->changed();
            return;
        }
        if (outcome.error.isEmpty()) ++done;
        else skipped.add (outcome.error);
    }
    juce::String line = juce::String (done) + (done == 1 ? " track " : " tracks ") + (freeze ? "frozen" : "unfrozen");
    if (freeze && done > 0) line << ": their sends, faders and pans stay live";
    if (! skipped.isEmpty()) line << ". " << skipped.joinIntoString (". ");
    statusBar.flashMessage (line);
    if (view) view->changed();
}

/** Tracking (lowest latency) or Mixing (the most time per block for plug-ins). */
void MainComponent::setBufferMode (bool mixing)
{
    const auto b = tonkori::power::buffersFor (engine, props());
    const int size = mixing ? b.mixing : b.tracking;
    if (mixing && edit != nullptr && edit->getTransport().isRecording() && ! monitoringInInterface())
        statusBar.flashMessage ("Recording with monitoring through Tonkori: the Mixing buffer adds latency to what you hear");
    const auto error = tonkori::power::setBuffer (engine, size);
    tonkori::safety::note ("Buffer " + juce::String (size) + (mixing ? " (mixing)" : " (tracking)"));
    if (error.isNotEmpty()) { statusBar.flashMessage ("The device refused " + juce::String (size) + " samples: " + error); return; }
    auto* d = tonkori::power::device (engine);
    const double rate = d != nullptr ? d->getCurrentSampleRate() : 48000.0;
    statusBar.flashMessage (juce::String (mixing ? "Mixing" : "Tracking") + " buffer: " + juce::String (tonkori::power::currentBuffer (engine))
                            + " samples (" + juce::String (tonkori::power::latencyMs (tonkori::power::currentBuffer (engine), rate), 1) + " ms)");
    menuItemsChanged();
}

void MainComponent::showPowerWindow()
{
    if (hideIfShowing (powerWindow.get())) return;
    if (powerWindow == nullptr)
    {
        tonkori::ui::PowerPanel::Host host;
        host.edit = [this] { return edit.get(); };
        host.monitoringInInterface = [this] { return monitoringInInterface(); };
        host.setBufferMode = [this] (bool mixing) { setBufferMode (mixing); };
        host.setFrozen = [this] (te::AudioTrack& t, bool f) { setFrozen (t, f); };
        powerWindow = std::make_unique<ToolWindow> ("Power", new tonkori::ui::PowerPanel (engine, props(), host), true, commandManager.getKeyMappings());
    }
    powerWindow->setVisible (true);
    powerWindow->toFront (true);
}

void MainComponent::removeSilence()
{
    namespace sl = tonkori::silence;
    if (edit == nullptr) return;
    if (getSelectedAudioClips().isEmpty()) { statusBar.flashMessage ("Remove Silence: select an audio clip first"); return; }

    auto& p = props();
    sl::Options last;
    last.thresholdDb = p.getDoubleValue ("tkSilenceThr", last.thresholdDb); last.minSilenceMs = p.getDoubleValue ("tkSilenceMin", last.minSilenceMs);
    last.prePadMs = p.getDoubleValue ("tkSilencePre", last.prePadMs); last.postPadMs = p.getDoubleValue ("tkSilencePost", last.postPadMs);
    last.fadeMs = p.getDoubleValue ("tkSilenceFade", last.fadeMs); last.closeGaps = p.getBoolValue ("tkSilenceClose", false);

    auto* aw = new juce::AlertWindow ("Remove Silence",
                                      "Cuts the selected clips at their silences. The audio files are not changed, and one Undo brings the clips back.",
                                      juce::MessageBoxIconType::NoIcon, this);
    juce::StringArray names { "As last time" };
    for (auto& pr : sl::presets()) names.add (pr.name);
    aw->addComboBox ("preset", names, "Preset");
    aw->addTextEditor ("thr", juce::String (last.thresholdDb, 1), "Silence is below (dB)");
    aw->addTextEditor ("min", tonkori::numbers::upTo (last.minSilenceMs, 1), "And lasts at least (ms)");
    aw->addTextEditor ("pre", tonkori::numbers::upTo (last.prePadMs, 1), "Keep before each sound (ms)");
    aw->addTextEditor ("post", tonkori::numbers::upTo (last.postPadMs, 1), "Keep after each sound (ms)");
    aw->addTextEditor ("fade", tonkori::numbers::upTo (last.fadeMs, 1), "Fade at each cut (ms)");
    aw->addComboBox ("gaps", { "Leave the gaps", "Close the gaps" }, "Afterwards");
    aw->getComboBoxComponent ("gaps")->setSelectedItemIndex (last.closeGaps ? 1 : 0, juce::dontSendNotification);
    auto fill = [aw] (const sl::Options& o)
    {
        aw->getTextEditor ("thr")->setText (juce::String (o.thresholdDb, 1)); aw->getTextEditor ("min")->setText (tonkori::numbers::upTo (o.minSilenceMs, 1));
        aw->getTextEditor ("pre")->setText (tonkori::numbers::upTo (o.prePadMs, 1)); aw->getTextEditor ("post")->setText (tonkori::numbers::upTo (o.postPadMs, 1));
        aw->getTextEditor ("fade")->setText (tonkori::numbers::upTo (o.fadeMs, 1));
        aw->getComboBoxComponent ("gaps")->setSelectedItemIndex (o.closeGaps ? 1 : 0, juce::dontSendNotification);
    };
    aw->getComboBoxComponent ("preset")->onChange = [aw, fill, last]
    {
        const int i = aw->getComboBoxComponent ("preset")->getSelectedItemIndex();
        fill (i <= 0 ? last : sl::presets()[(size_t) juce::jmin (i - 1, (int) sl::presets().size() - 1)].o);
    };
    aw->addButton ("Remove Silence", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        sl::Options o;
        o.thresholdDb = juce::jlimit (-90.0, 0.0, aw->getTextEditorContents ("thr").getDoubleValue());
        o.minSilenceMs = juce::jlimit (10.0, 60000.0, aw->getTextEditorContents ("min").getDoubleValue());
        o.prePadMs = juce::jlimit (0.0, 5000.0, aw->getTextEditorContents ("pre").getDoubleValue());
        o.postPadMs = juce::jlimit (0.0, 5000.0, aw->getTextEditorContents ("post").getDoubleValue());
        o.fadeMs = juce::jlimit (0.0, 500.0, aw->getTextEditorContents ("fade").getDoubleValue());
        o.closeGaps = aw->getComboBoxComponent ("gaps")->getSelectedItemIndex() == 1;
        auto& pp = props();
        pp.setValue ("tkSilenceThr", o.thresholdDb); pp.setValue ("tkSilenceMin", o.minSilenceMs); pp.setValue ("tkSilencePre", o.prePadMs);
        pp.setValue ("tkSilencePost", o.postPadMs); pp.setValue ("tkSilenceFade", o.fadeMs); pp.setValue ("tkSilenceClose", o.closeGaps);
        runRemoveSilence (o);
    }), true);
}

void MainComponent::runRemoveSilence (const tonkori::silence::Options& o)
{
    namespace sl = tonkori::silence;
    if (edit == nullptr) return;

    // what to read, gathered here; the reading happens behind a progress window (Cancel, Esc); the cutting back here
    struct Job { te::EditItemID clip; sl::Span span; std::vector<juce::Range<double>> sounds; };
    std::vector<Job> jobs;
    sl::Outcome out;
    for (auto* c : getSelectedAudioClips())
    {
        auto* w = dynamic_cast<te::WaveAudioClip*> (c);
        if (w == nullptr || ! sl::canCut (*w)) { ++out.skipped; continue; }
        jobs.push_back ({ w->itemID, sl::spanOf (*w), {} });
    }
    if (jobs.empty()) { statusBar.flashMessage ("Remove Silence: stretched, looped and reversed clips are left alone"); return; }

    auto& fm = engine.getAudioFileFormatManager().readFormatManager;
    const bool found = tonkori::runWithProgress ("Finding the silences...", [&] (std::function<bool (double)> progress)
    {
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            bool stopped = false, unreadable = false;
            jobs[i].sounds = sl::soundIn (jobs[i].span, fm, o, [&] (double p) { return progress (((double) i + p) / (double) jobs.size()); }, stopped, unreadable);
            if (stopped) return false;
            if (unreadable) jobs[i].clip = {};
        }
        return true;
    });
    if (! found) { cancelledSo ("Remove Silence"); return; }

    edit->getUndoManager().beginNewTransaction ("Remove Silence");
    for (auto& j : jobs)
    {
        auto* w = j.clip.isValid() ? dynamic_cast<te::WaveAudioClip*> (te::findClipForID (*edit, j.clip)) : nullptr;
        if (w == nullptr) { ++out.skipped; continue; }
        sl::apply (*w, j.span, j.sounds, o, out);
    }
    te::SelectableList kept;
    for (auto* c : out.kept) kept.add (c);
    selectionManager.select (kept);
    statusBar.flashMessage ("Remove Silence: " + juce::String (out.removedSeconds, 1) + " s removed, " + juce::String (out.pieces) + (out.pieces == 1 ? " piece" : " pieces") + " kept"
                                + (out.skipped > 0 ? "; " + juce::String (out.skipped) + " left alone (stretched, looped, reversed or unreadable)" : juce::String())
                                + ". One Undo brings it back");
}

void MainComponent::showAssistantWindow()
{
    if (hideIfShowing (assistantWindow.get())) return;
    if (assistantWindow == nullptr)
    {
        tonkori::ui::AssistantPanel::Host host;
        host.transport = assistantTransport;
        host.key = assistantKey;
        host.tools = [this] { return assistantTools(); };
        host.measure = [this] (std::function<void (const juce::String&)> done)
        {
            tonkori::mix::Figures f; juce::String what, error;
            done (measureMix (f, what, error) ? tonkori::mix::describe (f, what) : error);
        };
        host.masterTargets = []
        {
            juce::StringArray names;
            for (auto& t : tonkori::master::targets()) names.add (t.name);
            return names;
        };
        host.proposeMaster = [this] (int target, std::function<void (const juce::String&, const juce::StringArray&)> done)
        {
            tonkori::mix::Figures f; juce::String what, error;
            masterProposal = {};
            if (! measureMix (f, what, error)) { done (error, {}); return; }
            const auto& all = tonkori::master::targets();
            masterProposal = tonkori::master::propose (f, all[(size_t) juce::jlimit (0, (int) all.size() - 1, target)]);
            done ("Looked at " + what + ". " + masterProposal.text(), masterProposal.planLines());
        };
        host.applyMaster = [this] (std::function<void (const juce::String&)> done) { done (applyMasterProposal()); };
        // the changes of one approved plan: one Undo step for all of them
        host.beginPlan = [this] (const juce::StringArray& plan) { if (edit != nullptr) tonkori::ai::daw::beginPlan (*edit, plan); };
        host.endPlan = [] { tonkori::ai::daw::endPlan(); };
        // the conversation is kept beside the session (Song.assistant.json), unless that is turned off in the Assistant
        host.conversationFile = [this] { return edit != nullptr ? tonkori::ai::conversationFileFor (tonkori::session::editFile (*edit)) : juce::File(); };
        // voice (Talk): the open audio device's inputs; heard with the model and language chosen in Clip > Speech-to-Text
        host.devices = [this] { return &engine.getDeviceManager().deviceManager; };
        host.speechModel = [this] { return &speechModelChosen(); };
        host.speechLanguage = [this] { return props().getValue ("tkWhisperLanguage", "auto"); };
        // Local: Tonkori LLM answers, on this Mac; its conversation is kept beside the session in a file of its own
        host.llm = getLlm();
        host.sessionOpen = [this] { return edit != nullptr; };
        host.localConversationFile = [this] { return edit != nullptr ? tonkori::llm::Local::conversationFileFor (tonkori::session::editFile (*edit)) : juce::File(); };
        host.setUpLocal = [this] { showAiSettings(); };
        host.library = getLibrary();
        host.openSource = [this] (const tonkori::llm::Source& s) { showLibraryPage (s); };
        assistantWindow = std::make_unique<ToolWindow> ("Assistant", new tonkori::ui::AssistantPanel (props(), host), true, commandManager.getKeyMappings());
    }
    assistantWindow->setVisible (true);
    assistantWindow->toFront (true);
}

void MainComponent::askClaudeAbout (const juce::String& about)
{
    if (assistantWindow == nullptr || ! assistantWindow->isVisible()) showAssistantWindow();
    if (assistantWindow == nullptr) return;
    if (auto* p = dynamic_cast<tonkori::ui::AssistantPanel*> (assistantWindow->getContentComponent())) p->askAbout (about);
}

void MainComponent::talkToClaude (bool fromKey, bool keyDown)
{
    if ((! fromKey || keyDown) && (assistantWindow == nullptr || ! assistantWindow->isVisible())) showAssistantWindow();
    if (assistantWindow == nullptr) return;
    if (auto* p = dynamic_cast<tonkori::ui::AssistantPanel*> (assistantWindow->getContentComponent())) p->talkCommand (fromKey, keyDown);
}

juce::String MainComponent::aboutSelection()
{
    if (edit == nullptr) return {};
    if (auto* c = getSelectedClips().getFirst()) return tonkori::ai::daw::aboutClip (*edit, *c);
    if (view != nullptr && view->timeSelection && view->timeSelection->getLength().inSeconds() > 0.0) return tonkori::ai::daw::aboutRange (*view->timeSelection);
    if (auto* t = getSelectedTracks().getFirst()) return tonkori::ai::daw::aboutTrack (*edit, *t);
    return {};
}

bool MainComponent::setProcessorSettings (te::Plugin& plugin, const tonkori::master::Step& step)
{
    auto* ext = dynamic_cast<te::ExternalPlugin*> (&plugin);
    auto* proc = ext != nullptr ? dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
    if (proc == nullptr) return false;
    bool all = true;
    for (auto& [id, value] : step.set)
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (proc->apvts.getParameter (id));
        if (ranged == nullptr) { all = false; continue; }
        ranged->setValueNotifyingHost (ranged->convertTo0to1 (value));
    }
    // into the session's copy of the plug-in at once. The chain is one undo step, its insertion; these settings are part
    // of what was inserted (and of what a Redo brings back), not steps of their own
    ext->flushPluginStateToValueTree();
    return all;
}

juce::String MainComponent::applyMasterProposal()
{
    namespace ms = tonkori::master;
    if (edit == nullptr) return "No session is open.";
    if (masterProposal.steps.empty()) return "There is nothing to apply.";
    auto& list = edit->getMasterPluginList();
    if (list.size() + (int) masterProposal.steps.size() > engine.getEngineBehaviour().getEditLimits().maxNumMasterPlugins)
        return "The master's chain has no room for " + juce::String ((int) masterProposal.steps.size()) + " more processors.";

    edit->getUndoManager().beginNewTransaction ("Assistant: master chain");
    std::vector<te::Plugin::Ptr> made;
    juce::StringArray names;
    for (auto& step : masterProposal.steps)
    {
        auto proc = tonkori::fx::create (step.processor);
        if (proc == nullptr) return "There is no processor " + step.processor + ".";
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto p = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        if (p == nullptr) return proc->info.name + " could not be made.";
        setProcessorSettings (*p, step);                              // set before it goes in: what is inserted is the processor as proposed
        int at = -1;                                                  // after the inserts already there, before the master's fader
        const auto all = list.getPlugins();
        for (int i = 0; i < all.size(); ++i) if (dynamic_cast<te::VolumeAndPanPlugin*> (all[i].get()) != nullptr) { at = i; break; }
        list.insertPlugin (p, at, nullptr);
        if (! list.getPlugins().contains (p)) return "The master's chain did not take " + proc->info.name + ".";
        made.push_back (p);
        names.add (proc->info.name);
    }

    // measured again with the chain in place; the limiter's gain trimmed until the loudness is where it was asked to be
    juce::String report = "On the master now: " + names.joinIntoString (", ") + ". One Undo takes " + (names.size() == 1 ? "it" : "them") + " away.";
    tonkori::mix::Figures f; juce::String what, error;
    int trims = 0;
    for (;;)
    {
        if (! measureMix (f, what, error)) return report + " It could not be measured again (" + error + ")";
        if (trims >= 3 || ! ms::trim (masterProposal, f.loud.integrated)) break;
        ++trims;
        for (size_t i = 0; i < masterProposal.steps.size() && i < made.size(); ++i)
            if (masterProposal.steps[i].processor == "dyn.limiter") setProcessorSettings (*made[i], masterProposal.steps[i]);
    }
    auto d1 = [] (double v) { return juce::String (v, 1); };
    report << "\nMeasured again (" << what << "): " << d1 (f.loud.integrated) << " LUFS integrated, true peak " << d1 (f.loud.truePeakDb) << " dBTP, crest "
           << d1 (f.crestDb) << " dB, loudness range " << d1 (f.loud.lra) << " LU.";
    if (masterProposal.target.setsLevel)
    {
        if (auto* l = masterProposal.find ("dyn.limiter"))
        {
            const double g = (double) l->value ("gain") + (double) l->value ("in");
            report << (trims > 0 ? "\nThe limiter's gain was trimmed " + juce::String (trims) + (trims == 1 ? " time" : " times") + ", to " + ms::signedDb (g) + "."
                                 : "\nThe limiter's gain needed no trim (" + ms::signedDb (g) + ").");
        }
        const double off = f.loud.integrated - masterProposal.target.lufs;
        if (std::abs (off) > 0.5) report << "\nThat is " << d1 (std::abs (off)) << " LU " << (off < 0.0 ? "under" : "over") << " the target: the limiter cannot give more without doing harm.";
    }
    masterProposal = {};
    if (view) view->changed();
    return report;
}

bool MainComponent::measureMix (tonkori::mix::Figures& f, juce::String& what, juce::String& error)
{
    if (edit == nullptr) { error = "No session is open."; return false; }
    auto& tr = edit->getTransport();
    te::TimeRange range (te::TimePosition(), te::TimePosition() + edit->getLength());
    what = "the whole session";
    if (tr.looping.get() && tr.getLoopRange().getLength().inSeconds() > 0.5) { range = tr.getLoopRange(); what = "the loop"; }
    if (range.getLength().inSeconds() < 0.2) { error = "There is nothing to measure yet."; return false; }
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-measure-" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)) + ".wav");
    const auto out = renderRange (range, temp, 32, te::getAllTracks (*edit), true);
    if (! out.existsAsFile()) { error = tonkori::progressWasCancelled() ? "Stopped." : "The mix could not be rendered."; return false; }
    auto& fm = engine.getAudioFileFormatManager().readFormatManager;
    const bool ok = tonkori::runWithProgress ("Measuring the mix...", [&] (std::function<bool (double)> progress) { f = tonkori::mix::analyse (out, fm, progress); return f.complete; });
    out.deleteFile();
    if (! ok) { error = "Stopped."; return false; }
    return true;
}

/** Everything the Assistant can be handed: the session's own tools, and those that need the whole app (measuring, proposing a master, exporting). */
std::vector<tonkori::ai::Tool> MainComponent::assistantTools()
{
    // measure_track renders and measures as measure_mix does: through the app's render (sources ready, progress, Cancel)
    auto tools = tonkori::ai::dawTools ([this] { return edit.get(); },
        [this] (te::Edit&, te::TimeRange range, juce::Array<te::Track*> tracks, const juce::File& dest) { return renderRange (range, dest, 32, tracks, false, tonkori::dither::Shape::none, 0, true); },
        [this] (te::Edit&, const juce::File& f, tonkori::mix::Figures& out)
        {
            auto& fm = engine.getAudioFileFormatManager().readFormatManager;
            return tonkori::runWithProgress ("Measuring the track...", [&] (std::function<bool (double)> progress) { out = tonkori::mix::analyse (f, fm, progress); return out.complete; });
        });
    tonkori::ai::Tool m;
    m.name = "measure_mix";
    m.description = "Renders the loop (if the loop is on) or the whole session through the master and measures it on this Mac: integrated and short-term loudness (LUFS), loudness range, "
                    "true peak, sample peak, crest factor, left-right correlation, and the RMS level of ten octaves from 31.5 Hz to 16 kHz. Takes a few seconds. No audio is sent anywhere, only these numbers.";
    m.kind = tonkori::ai::Tool::Kind::reads;
    m.inputSchema = tonkori::ai::schema ({});
    m.run = [this] (const juce::var&, juce::String& error) -> juce::var
    {
        tonkori::mix::Figures f; juce::String what;
        if (! measureMix (f, what, error)) return {};
        auto v = tonkori::mix::toVar (f);
        v.getDynamicObject()->setProperty ("measured", what);
        return v;
    };
    tools.push_back (m);

    tonkori::ai::Tool pm;
    pm.name = "propose_master";
    pm.description = "Measures the mix on this Mac (as measure_mix does) and returns the chain Tonkori's own mastering Assistant would put on the master for a target: "
                     "each processor, why, and its settings by parameter name. Nothing is changed. To carry it out, use add_insert on track 0 and set_plugin_parameter, "
                     "then measure_mix again and trim the Limiter's gain. Targets: streaming (-14 LUFS), loud (-9 LUFS), broadcast (-23 LUFS, EBU R 128), tone (tone and peaks only, the level stays).";
    pm.kind = tonkori::ai::Tool::Kind::reads;
    pm.inputSchema = tonkori::ai::schema ({ { "target", "string", "streaming, loud, broadcast or tone", true } });
    pm.run = [this] (const juce::var& in, juce::String& error) -> juce::var
    {
        namespace ms = tonkori::master;
        const auto wanted = in["target"].toString().trim().toLowerCase();
        int which = -1;
        const char* keys[] { "streaming", "loud", "broadcast", "tone" };
        for (int i = 0; i < 4; ++i) if (wanted.startsWith (keys[i])) which = i;
        if (which < 0) { error = "The target is one of: streaming, loud, broadcast, tone."; return {}; }
        tonkori::mix::Figures f; juce::String what;
        if (! measureMix (f, what, error)) return {};
        const auto p = ms::propose (f, ms::targets()[(size_t) which]);
        juce::Array<juce::var> steps, notes;
        for (auto& step : p.steps)
        {
            auto proc = tonkori::fx::create (step.processor);
            juce::Array<juce::var> settings;
            if (proc != nullptr)
                for (auto& [id, value] : step.set)
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (proc->apvts.getParameter (id)))
                        settings.add (tonkori::ai::object ({ { "parameter", rp->getName (64) }, { "value", rp->getText (rp->convertTo0to1 (value), 32) } }));
            steps.add (tonkori::ai::object ({ { "processor", proc != nullptr ? proc->info.name : step.processor }, { "what_and_why", step.line }, { "settings", juce::var (settings) } }));
        }
        for (auto& n : p.notes) notes.add (n);
        return tonkori::ai::object ({ { "measured", what }, { "figures", tonkori::mix::toVar (f) }, { "target", juce::String (p.target.name) },
                                      { "steps", juce::var (steps) }, { "notes", juce::var (notes) } });
    };
    tools.push_back (pm);

    tonkori::ai::Tool ex;
    ex.name = "export_mix";
    ex.description = "Write the mix through the master to an audio file in the Exports folder on this Mac, at the session's sample rate: the whole session, or the loop when range is loop. "
                     "It never writes over a file that is there (a number is added to the name). Returns the file's name and folder, its length and its loudness.";
    ex.kind = tonkori::ai::Tool::Kind::changes;
    ex.inputSchema = tonkori::ai::schema ({ { "format", "string", "wav (the default), flac or aiff" }, { "bits", "integer", "16, 24 (the default) or 32" },
                                            { "range", "string", "session (the default) or loop" }, { "name", "string", "The file's name without extension (the session's name if left out)" } });
    auto exportFormat = [] (const juce::var& in, tonkori::codec::Kind& kind) -> bool
    {
        const auto f = in.getProperty ("format", "wav").toString().trim().toLowerCase();
        if (f == "wav" || f.isEmpty()) { kind = tonkori::codec::Kind::wav; return true; }
        if (f == "flac") { kind = tonkori::codec::Kind::flac; return true; }
        if (f == "aiff" || f == "aif") { kind = tonkori::codec::Kind::aiff; return true; }
        return false;
    };
    ex.run = [this, exportFormat] (const juce::var& in, juce::String& error) -> juce::var
    {
        if (edit == nullptr) { error = "No session is open."; return {}; }
        tonkori::codec::Kind kind {};
        if (! exportFormat (in, kind)) { error = "The format is one of: wav, flac, aiff."; return {}; }
        const int bits = (int) in.getProperty ("bits", 24);
        if (bits != 16 && bits != 24 && bits != 32) { error = "The word length is 16, 24 or 32 bits."; return {}; }
        auto& tr = edit->getTransport();
        const bool loop = in.getProperty ("range", "session").toString().trim().equalsIgnoreCase ("loop");
        if (loop && tr.getLoopRange().getLength().inSeconds() < 0.2) { error = "There is no loop set. Use set_loop first, or export the session."; return {}; }
        const te::TimeRange range = loop ? tr.getLoopRange() : te::TimeRange (te::TimePosition(), te::TimePosition() + edit->getLength());
        tonkori::loudness::Result lr {};
        lr.complete = false;                                           // until it has been measured
        const auto f = exportMixNow (range, in["name"].toString(), kind, bits, error, &lr);
        if (! f.existsAsFile()) return {};
        auto out = tonkori::ai::object ({ { "file", f.getFileName() }, { "folder", f.getParentDirectory().getFullPathName() }, { "seconds", std::round (range.getLength().inSeconds() * 100.0) / 100.0 } });
        if (lr.complete)
        {
            out.getDynamicObject()->setProperty ("integrated_lufs", std::round (lr.integrated * 10.0) / 10.0);
            out.getDynamicObject()->setProperty ("true_peak_dbtp", std::round (lr.truePeakDb * 10.0) / 10.0);
        }
        return out;
    };
    ex.describe = [this, exportFormat] (const juce::var& in)
    {
        tonkori::codec::Kind kind {};
        const bool known = exportFormat (in, kind);
        const bool loop = in.getProperty ("range", "session").toString().trim().equalsIgnoreCase ("loop");
        const auto name = in["name"].toString().trim();
        return "Export the mix (" + juce::String (loop ? "the loop" : "the whole session") + ") as " + juce::String ((int) in.getProperty ("bits", 24)) + "-bit "
               + (known ? tonkori::codec::formatFor (kind).extension.toUpperCase() : in["format"].toString()) + " to the Exports folder"
               + (name.isNotEmpty() ? ", named \"" + name + "\"" : juce::String());
    };
    tools.push_back (ex);
    return tools;
}

juce::File MainComponent::exportMixNow (te::TimeRange range, juce::String name, tonkori::codec::Kind kind, int bits, juce::String& error, tonkori::loudness::Result* measured)
{
    namespace cd = tonkori::codec;
    if (edit == nullptr) { error = "No session is open."; return {}; }
    if (range.getLength().inSeconds() < 0.2) { error = "There is nothing to export yet."; return {}; }
    if (! cd::available (kind)) { error = "This build cannot write that format."; return {}; }
    const auto& fmt = cd::formatFor (kind);
    cd::Options o;
    if (fmt.lossy) o.kbps = fmt.bitRates.empty() ? 0 : fmt.bitRates.front();
    else o.bits = std::find (fmt.resolutions.begin(), fmt.resolutions.end(), bits) != fmt.resolutions.end() ? bits : fmt.resolutions.front();
    const double sessionRate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    const int outRate = fmt.lossy ? cd::rateFor (kind, juce::roundToInt (sessionRate)) : juce::roundToInt (sessionRate);
    const int targetRate = outRate != juce::roundToInt (sessionRate) ? outRate : 0;
    const int renderBits = ! fmt.lossy && (o.bits == 16 || o.bits == 24) ? o.bits : 32;        // dithered at the render, as Export Mix does
    const auto shape = (tonkori::dither::Shape) juce::jlimit (0, 5, props().getIntValue ("tkExportDither", 1));
    o.title = exportName();
    o.description = edit->getName();
    o.timeReference = (juce::int64) std::llround ((tonkori::tc::startSeconds (*edit) + range.getStart().inSeconds()) * outRate);

    // a name is a name: nothing in it can leave the Exports folder
    name = juce::File::createLegalFileName (name.trim()).trim().substring (0, 120);
    while (name.startsWithChar ('.')) name = name.substring (1);
    if (name.endsWithIgnoreCase ("." + fmt.extension)) name = name.dropLastCharacters (fmt.extension.length() + 1);
    if (name.isEmpty()) name = juce::File::createLegalFileName (exportName());
    // the Exports folder, always: the Assistant writes nowhere else (Build 71 moved the export dialogs to the session's
    // folder, and this, with no dialog, went with them; the menus robot caught it)
    auto folder = getSessionsFolder().getParentDirectory().getChildFile ("Exports");
    if (! folder.createDirectory()) { error = "The Exports folder could not be made."; return {}; }
    auto f = folder.getChildFile (name + "." + fmt.extension);
    for (int n = 2; f.exists(); ++n) f = folder.getChildFile (name + " " + juce::String (n) + "." + fmt.extension);      // "Mix 2", as the Finder names a second copy
    o.title = tonkori::dialogs::titleFor (f);                          // Build 71: the name it was given

    const auto temp = f.getSiblingFile (f.getFileNameWithoutExtension() + ".mix-render.wav");
    auto rendered = renderRange (range, temp, renderBits, te::getAllTracks (*edit), true, shape, targetRate);
    if (! rendered.existsAsFile()) { error = tonkori::progressWasCancelled() ? "Stopped: no file was written." : "The mix could not be rendered."; return {}; }
    juce::Result written = juce::Result::ok();
    const bool finished = tonkori::runWithProgress ("Writing " + f.getFileName() + "...", [&] (std::function<bool (double)> progress)
    {
        written = cd::encode (rendered, f, kind, o, progress);
        return written.wasOk();
    });
    rendered.deleteFile();
    if (! finished)
    {
        f.deleteFile();
        error = tonkori::progressWasCancelled() ? juce::String ("Stopped: no file was written.") : "The file could not be written: " + written.getErrorMessage();
        return {};
    }
    if (measured != nullptr) measured->complete = false;
    if (measured != nullptr && readableHere (f))
        tonkori::runWithProgress ("Measuring the loudness of " + f.getFileName() + "...", [&] (std::function<bool (double)> progress)
        {
            *measured = tonkori::loudness::analyse (f, engine.getAudioFileFormatManager().readFormatManager, progress);
            return measured->complete;
        });
    statusBar.flashMessage ("Exported " + f.getFileName());
    return f;
}

void MainComponent::showMeterBridge()
{
    if (hideIfShowing (meterBridgeWindow.get())) return;
    if (meterBridgeWindow == nullptr && meterHub != nullptr)
        meterBridgeWindow = std::make_unique<ToolWindow> ("Meter Bridge",
            new tonkori::ui::MeterBridge (*meterHub, [this]() -> te::LevelMeasurer*
            {
                if (edit != nullptr) if (auto* ctx = edit->getCurrentPlaybackContext()) return &ctx->masterLevels;
                return nullptr;
            },
            [this]
            {
                // every audio track and bus, in session order, with its colour
                std::vector<tonkori::ui::TrackMeters::Source> v;
                if (edit == nullptr) return v;
                int i = 0;
                for (auto* t : te::getAudioTracks (*edit))
                {
                    if (auto* lm = t->getLevelMeterPlugin())
                        v.push_back ({ t->getName(), &lm->measurer, t->getColour().isTransparent() ? tonkori::ui::colours::trackColour (i) : t->getColour() });
                    ++i;
                }
                return v;
            }), true, commandManager.getKeyMappings());
    if (meterBridgeWindow != nullptr) { meterBridgeWindow->setVisible (true); meterBridgeWindow->toFront (true); }
}

void MainComponent::showPluginList()
{
    auto& w = tonkori::plugins::ui::managerWindow();
    if (hideIfShowing (w.get())) return;
    tonkori::plugins::ui::showManager();
}

/** The control that opened a window closes it again: a showing window is hidden (a minimised
    one comes back instead). True if it was showing. */
bool MainComponent::hideIfShowing (juce::DocumentWindow* w)
{
    if (w == nullptr || ! w->isVisible()) return false;
    if (w->isMinimised()) { w->setMinimised (false); w->toFront (true); return true; }
    w->setVisible (false);
    return true;
}

void MainComponent::insertPluginOnSelectedTrack()
{
    if (edit == nullptr) return;
    auto* t = dynamic_cast<te::AudioTrack*> (getSelectedTracks().getFirst());
    if (t == nullptr)
        if (auto tracks = te::getAudioTracks (*edit); ! tracks.isEmpty()) t = tracks.getFirst();
    if (t == nullptr) { statusBar.flashMessage ("Select a track first"); return; }
    // held weakly, and checked against the open session: the palette can outlive both
    const te::Selectable::WeakRef weakTrack (t);
    auto insertOn = std::make_shared<std::function<void (const tonkori::plugins::Entry&)>>();
    *insertOn = [safe = juce::Component::SafePointer<MainComponent> (this), weakTrack, weakSelf = std::weak_ptr<std::function<void (const tonkori::plugins::Entry&)>> (insertOn)] (const tonkori::plugins::Entry& e)
    {
        auto* track = dynamic_cast<te::Track*> (weakTrack.get());
        if (safe == nullptr || track == nullptr || safe->edit == nullptr || &track->edit != safe->edit.get() || safe->pluginService == nullptr) return;
        auto retry = [self = weakSelf.lock(), key = e.key]       // after "load it anyway?" for a plug-in that crashed before
        {
            if (self != nullptr) if (auto* s = tonkori::plugins::Service::get()) if (auto* x = s->find (key)) (*self) (*x);
        };
        if (safe->pluginService->insert (*safe->edit, track->pluginList, tonkori::ui::insertIndexFor (*track), e, retry) != nullptr)
            safe->statusBar.flashMessage (e.name + " inserted on " + track->getName());
    };
    tonkori::plugins::ui::showSearch (false, [insertOn] (const tonkori::plugins::Entry& e) { (*insertOn) (e); });
}

void MainComponent::insertInstrumentTrack()
{
    if (edit == nullptr) return;
    tonkori::plugins::ui::showSearch (true, [this, forEdit = edit.get()] (const tonkori::plugins::Entry& e)
    {
        if (edit == nullptr || edit.get() != forEdit || pluginService == nullptr) return;
        edit->getUndoManager().beginNewTransaction ("New instrument track");
        const int n = te::getAudioTracks (*edit).size();
        edit->ensureNumberOfAudioTracks (n + 1);
        auto* t = te::getAudioTracks (*edit).getLast();
        if (t == nullptr) return;
        t->setName (e.name);
        if (auto p = pluginService->create (*edit, e))
        {
            t->pluginList.insertPlugin (p, 0, nullptr);
            p->showWindowExplicitly();
        }
        // every MIDI input plays this track when it is armed
        for (auto* in : edit->getAllInputDevices())
            if (in->getInputDevice().getDeviceType() == te::InputDevice::physicalMidiDevice && in->getTargets().isEmpty())
                (void) in->setTarget (t->itemID, true, nullptr, 0);
        selectionManager.selectOnly (t);
        statusBar.flashMessage ("Instrument track: " + e.name + ". Arm it (C) and play your MIDI keyboard.");
    });
}

void MainComponent::checkForNewPlugins()
{
    if (pluginService == nullptr) return;

    // Tonkori Notes ships inside the app: install / update it for every DAW on this Mac, then scan it.
    const auto changed = tonkori::plugins::bundled::installOrUpdate();
    if (! changed.isEmpty())
    {
        juce::StringArray paths;
        bool removedOnly = true;
        for (auto c : changed)
        {
            removedOnly = removedOnly && c.startsWith ("removed ");
            paths.add (c.fromFirstOccurrenceOf ("removed ", false, false).isNotEmpty() ? c.fromFirstOccurrenceOf ("removed ", false, false) : c);
        }
        for (auto& d : pluginService->list().getTypes())
            if (paths.contains (d.fileOrIdentifier)) pluginService->list().removeType (d);
        statusBar.flashMessage (removedOnly ? juce::String ("Tonkori Notes: the installer's copy is used; your own earlier copy was taken away")
                                            : juce::String ("Tonkori Notes (AU + VST3, ARA) installed in your plug-in folders: adding it to the plug-in list"));
        tonkori::plugins::ui::showScanWindow (tonkori::plugins::Service::ScanMode::newOnly);
        return;
    }

    // Lists scanned before ARA hosting existed don't know which plug-ins are ARA editors:
    // rescan the VST3s of the vendors that make them, once.
    if (! props().getBoolValue ("tkAraRescanDone", false) && pluginService->list().getNumTypes() > 0)
    {
        props().setValue ("tkAraRescanDone", true);
        int removed = 0;
        for (auto& d : pluginService->list().getTypes())
            if (d.pluginFormatName == "VST3" && ! d.hasARAExtension)
                for (auto v : { "Celemony", "Synchro", "iZotope", "Steinberg", "Antares", "Sound Radix", "Dreamtonics", "Hit'n'Mix", "Yamaha", "Acon" })
                    if (d.manufacturerName.containsIgnoreCase (v)) { pluginService->list().removeType (d); ++removed; break; }
        if (removed > 0)
        {
            statusBar.flashMessage ("Checking " + juce::String (removed) + " plug-ins for ARA (Melodyne and similar editors)");
            tonkori::plugins::ui::showScanWindow (tonkori::plugins::Service::ScanMode::newOnly);
            return;
        }
    }

    int thirdParty = 0;
    for (auto& d : pluginService->list().getTypes()) if (d.pluginFormatName != tonkori::fx::formatName) ++thirdParty;
    if (thirdParty == 0)
    {
        tonkori::plugins::ui::showScanWindow (tonkori::plugins::Service::ScanMode::newOnly);   // first launch
        return;
    }
    const int n = pluginService->countNewCandidates();
    if (n > 0)
        statusBar.flashMessage (juce::String (n) + " new plug-in" + (n == 1 ? "" : "s") + " installed: Plug-ins > Scan for New Plug-ins");
}

//==============================================================================
// Transport: Live semantics
te::TimePosition MainComponent::insertMarker() const        { return view ? view->insertMarker : te::TimePosition(); }
void MainComponent::setInsertMarker (te::TimePosition t)     { if (view) { view->insertMarker = t; view->changed(); } }

/*  One rule (model/RecordStart.h says it whole): Play and Record start at the time selection's start, else at the insert
    marker, less the pre-roll. The loop shapes the pass and never moves the start. */
te::TimePosition MainComponent::startPoint() const
{
    return view != nullptr && view->timeSelection ? view->timeSelection->getStart() : insertMarker();
}

void MainComponent::stopTransport (bool backToCursor)
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    const bool wasRecording = t.isRecording();
    stopPosition = t.getPosition();
    stoppedHere = true;
    t.stop (false, false);                                      // (a take is kept)
    stopAt.reset();
    if (backToCursor) t.setPosition (insertMarker());
    if (view) view->followPaused = false;                       // stopping or starting again follows the playhead again
    if (wasRecording) { absorbNewRecordings(); saveCurrentEdit(); }
}

void MainComponent::startPlaying (te::TimePosition from)
{
    stoppedHere = false;
    auto& t = edit->getTransport();
    if (view) view->followPaused = false;
    t.setPosition (from);
    t.play (false);
}

void MainComponent::playStop()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    if (shuttle != nullptr && shuttle->isRunning()) { shuttle->stop(); statusBar.flashMessage ("Shuttle stopped"); return; }   // Space ends a shuttle
    if (t.isPlaying()) { stopTransport(); return; }

    // a time selection plays on past its end, as in Ableton; with pre-roll or post-roll on it stops after it, as in Pro
    // Tools (Play Selection always does). Not with Loop on: then the loop goes round
    stopAt.reset();
    if (view && view->timeSelection && (postRollOn || preRollOn) && ! t.looping.get())
        stopAt = view->timeSelection->getEnd() + te::TimeDuration::fromSeconds (postRollOn ? postRollSeconds : 0.0);
    tonkori::recordstart::Options o;
    o.preRollOn = preRollOn; o.preRollSeconds = preRollSeconds;
    startPlaying (tonkori::recordstart::lessPreRoll (startPoint(), o));
}

/** The time selection (else the selected clips) from its start to its end, once, with Loop on or off. */
void MainComponent::playSelectionOnce()
{
    if (edit == nullptr) return;
    auto range = view != nullptr && view->timeSelection ? view->timeSelection : clipSelectionRange();
    if (! range) { statusBar.flashMessage ("Play Selection: select a time range or a clip first"); return; }
    if (takeHoldsPlayhead()) return;
    if (edit->getTransport().isPlaying()) stopTransport();
    stopAt = range->getEnd();
    startPlaying (range->getStart());
}

/** Moving the playhead ends a recording in the engine, so while one runs nothing on screen may move it: it says so. */
bool MainComponent::takeHoldsPlayhead()
{
    if (edit == nullptr || ! edit->getTransport().isRecording()) return false;
    statusBar.flashMessage ("Recording: the playhead stays with the take until Stop");
    return true;
}

void MainComponent::continuePlay()
{
    if (edit == nullptr) return;
    if (edit->getTransport().isPlaying()) stopTransport (false);
    else startPlaying (stopPosition);
}

void MainComponent::toggleRecord()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();

    if (t.isRecording())
    {
        stopTransport();
    }
    else
    {
        if (tonkori::safe::transportLocked (*edit))
        {
            statusBar.flashMessage ("RecordLock is on: nothing is recorded (Record > RecordLock turns it off)");
            return;
        }
        // Build 71: the rule is model/RecordStart.h's, held by groups 195 and 228
        if (edit->recordingPunchInOut.get()) ensureLoopRange();
        tonkori::recordstart::Options o;
        o.punch = edit->recordingPunchInOut.get();
        o.loop = t.looping.get() && t.getLoopRange().getLength() > te::TimeDuration();
        o.preRollOn = preRollOn;   o.preRollSeconds = preRollSeconds;
        o.postRollOn = postRollOn; o.postRollSeconds = postRollSeconds;
        const auto plan = tonkori::recordstart::plan (t.getLoopRange(), startPoint(), o);
        if (! t.isPlaying() && plan.loopTooShort)
        {
            statusBar.flashMessage ("The loop is under two seconds: a take cannot go round it. Make it longer, or turn Loop off");
            return;
        }
        if (const auto clock = clockWatch.analyse(); clock.isProblem())
            statusBar.flashMessage ("Clock warning: " + clock.text());      // recording anyway: the user decides
        beginRecordingSnapshot();
        if (! t.isPlaying())
        {
            stopAt = plan.stopAt;
            t.setPosition (plan.from);
        }
        if (view) view->followPaused = false;
        t.record (false);
        startRecorders (true);                                      // the recorders set to go with Record
    }
}

void MainComponent::beginRecordingSnapshot()
{
    clipsBeforeRecording.clear();
    for (auto* track : te::getAudioTracks (*edit))
    {
        juce::Array<te::EditItemID> ids;
        for (auto* c : track->getClips()) ids.add (c->itemID);
        clipsBeforeRecording[track->itemID] = ids;
    }
}

void MainComponent::absorbNewRecordings()
{
    // Record has stopped: so do the recorders that went with it (on the same sample for all of them)
    if (recordersFollowRecord) stopRecorders();
    clipsBeforeRecording.clear();
    // Build 71: every pass the engine has just finished goes on a take lane now, before the session is saved (a clip it
    // lands on leaves the main lane under it and is kept on a lane of its own). It was a timer, 250 ms later.
    if (takeAbsorber != nullptr) takeAbsorber->flush();
}

void MainComponent::timerCallback()
{
    if (edit == nullptr) return;
    autosaveIfDue();
    checkDiskSpace();
    followReference();
    if (layerFinder != nullptr && layerFinder->isWorking() && titleTicks % 6 == 0 && arrange != nullptr) arrange->repaint();       // how far it is, on the clip
    if (++titleTicks % 15 == 0)
    {
        // the saved point of a session just opened (Tracktion marks it clean a moment after loading)
        if (! savePoint.saved && ! edit->hasChangedSinceSaved()) savePoint.noteClean (*edit);
        savePoint.poll (*edit);                                    // a plug-in's knob turned in its own window
        updateWindowTitle();
    }
    auto& t = edit->getTransport();
    {
        // automation passes: Latch, Write and Trim finish what Touch recorded when the transport stops
        namespace am = tonkori::automodes;
        const bool playing = t.isPlaying() && ! t.isUserDragging();
        if (playing && ! passWasPlaying)
        {
            const auto m = am::mode (*edit);
            if ((m == am::Mode::latch || m == am::Mode::write || m == am::Mode::trim) && edit->getAutomationRecordManager().isWritingAutomation())
                autoPass = std::make_unique<am::Pass> (*edit, m);
        }
        if (playing) passLastPosition = t.getPosition().inSeconds();
        if (! playing && passWasPlaying && autoPass != nullptr)
        {
            autoPass->finish (passLastPosition);
            autoPass = nullptr;
        }
        passWasPlaying = playing;
    }
    if (recordersFollowRecord && ! t.isRecording()) stopRecorders();     // Record stopped some other way (MMC, a lock)
    pollRecorders();
    if (bgRecorder.isRecording())
    {
        transportHistory.push_back ({ bgRecorder.deviceSample(), t.getPosition().inSeconds(), t.isPlaying() });
        while (transportHistory.size() > 30 * 60 * 120) transportHistory.pop_front();   // two hours at 30 Hz
    }
    if (stopAt && t.isPlaying() && t.getPosition() >= *stopAt) stopTransport();
    if (t.isPlaying()) lastPlayed = t.getPosition();
    else if (wasPlayingAtLastTick) { if (! stoppedHere) stopPosition = lastPlayed; stoppedHere = false; }       // the engine stopped it (a loop switched by MMC, the timeline's end)
    wasPlayingAtLastTick = t.isPlaying();
    if (! t.isPlaying()) stopAt.reset();
}

void MainComponent::saveTransportPrefs()
{
    props().setValue ("tkPreRoll", preRollSeconds);
    props().setValue ("tkPostRoll", postRollSeconds);
    props().setValue ("tkPreRollOn", preRollOn);
    props().setValue ("tkPostRollOn", postRollOn);
    props().saveIfNeeded();
}

void MainComponent::toggleMetronome()
{
    if (edit == nullptr) return;
    edit->clickTrackEnabled = ! edit->clickTrackEnabled.get();
}

void MainComponent::toggleEngine()
{
    auto& adm = engine.getDeviceManager().deviceManager;

    if (adm.getCurrentAudioDevice() != nullptr)
    {
        if (edit) edit->getTransport().stop (false, false);
        adm.closeAudioDevice();
        statusBar.flashMessage ("Audio engine OFF  (Cmd+Opt+Shift+E to restart)");
    }
    else
    {
        adm.restartLastAudioDevice();
        statusBar.flashMessage ("Audio engine ON");
    }
}

//==============================================================================
// Editing helpers
juce::Array<te::Clip*> MainComponent::getSelectedClips() const
{
    return selectionManager.getItemsOfType<te::Clip>();
}

juce::Array<te::AudioClipBase*> MainComponent::getSelectedAudioClips() const
{
    juce::Array<te::AudioClipBase*> r;
    for (auto* c : getSelectedClips())
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) r.add (ac);
    return r;
}

juce::Array<te::Track*> MainComponent::getSelectedTracks() const
{
    auto tracks = selectionManager.getItemsOfType<te::Track>();

    if (tracks.isEmpty())
        for (auto* c : getSelectedClips())
            if (auto* t = c->getTrack())
                tracks.addIfNotAlreadyThere (t);

    return tracks;
}

juce::Array<te::Track*> MainComponent::getRangeTracks() const
{
    juce::Array<te::Track*> r;
    if (view == nullptr) return r;
    for (auto& id : view->rangeTracks)
        if (auto* t = te::findTrackForID (*edit, id)) r.add (t);
    return r;
}

te::AudioTrack* MainComponent::getTargetTrack() const
{
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t))
            return at;

    return edit != nullptr ? te::getAudioTracks (*edit).getFirst() : nullptr;
}

te::TimePosition MainComponent::cursor() const
{
    if (edit == nullptr) return {};
    return edit->getTransport().isPlaying() ? edit->getTransport().getPosition() : insertMarker();
}

std::optional<te::TimeRange> MainComponent::clipSelectionRange() const
{
    std::optional<te::TimeRange> r;
    for (auto* c : getSelectedClips())
    {
        auto cr = c->getPosition().time;
        r = r ? r->getUnionWith (cr) : cr;
    }
    return r;
}

te::TimeDuration MainComponent::sixteenthAt (te::TimePosition t) const
{
    auto& ts = edit->tempoSequence;
    auto b = ts.toBeats (t);
    return ts.toTime (b + te::BeatDuration::fromBeats (0.25)) - t;
}

void MainComponent::copySelection (bool alsoDelete)
{
    // Range selection (Pro Tools): copy what lies inside the range on the selected tracks.
    if (view && view->timeSelection)
    {
        const auto range = *view->timeSelection;
        te::SelectableList inRange;
        for (auto* t : getRangeTracks())
            if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
                for (auto* c : mainClips (*ct))
                    if (c->getPosition().time.overlaps (range)) inRange.add (c);

        if (! inRange.isEmpty())
        {
            auto content = std::make_unique<te::Clipboard::Clips>();
            content->addSelectedClips (inRange, range, te::Clipboard::Clips::AutomationLocked::no);
            te::Clipboard::getInstance()->setContent (std::move (content));
        }

        // Cut removes the range from the selected tracks only (it used to clear every track).
        if (alsoDelete)
            deleteSelection();
        return;
    }

    auto clips = getSelectedClips();
    auto range = clipSelectionRange();
    if (clips.isEmpty() || ! range) return;

    auto content = std::make_unique<te::Clipboard::Clips>();
    content->addSelectedClips (selectionManager.getSelectedObjects(), *range, te::Clipboard::Clips::AutomationLocked::no);
    te::Clipboard::getInstance()->setContent (std::move (content));

    if (alsoDelete)
        for (auto* c : clips)
            c->removeFromParent();
}

void MainComponent::pasteAtCursor()
{
    auto* content = te::Clipboard::getInstance()->getContentWithType<te::Clipboard::Clips>();
    if (content == nullptr || edit == nullptr) return;

    te::Clipboard::ContentType::EditPastingOptions opts (*edit, *insertPoint, &selectionManager);
    opts.startTime = (view && view->timeSelection) ? view->timeSelection->getStart() : cursor();
    auto rangeTracks = getRangeTracks();
    opts.startTrack = (view && view->timeSelection && ! rangeTracks.isEmpty()) ? rangeTracks.getFirst() : getTargetTrack();
    content->pasteIntoEdit (opts);
    // pasted clips of a clip group form a group of their own (the paste selects what it made)
    juce::Array<te::Clip*> pasted;
    for (auto* c : selectionManager.getItemsOfType<te::Clip>()) pasted.add (c);
    tonkori::clipgroups::regroup (pasted, &edit->getUndoManager());
}

void MainComponent::duplicateSelection()
{
    // Cmd-D as Ableton Live does it (the owner, 13 Dec): the tracks after a click on a track header or mixer strip;
    // else the time selection; else the clips; else a track selected on its own. The clipboard is left alone.
    namespace dup = tonkori::duplicate;
    juce::Array<te::AudioTrack*> tracks;
    for (auto* t : selectionManager.getItemsOfType<te::Track>())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t)) tracks.add (at);
    auto clips = getSelectedClips();
    const bool hasTime = view && view->timeSelection && view->timeSelection->getLength() > te::TimeDuration();
    const auto what = dup::choose (view && view->trackFocus, ! tracks.isEmpty(), hasTime, ! clips.isEmpty());
    auto& um = edit->getUndoManager();

    if (what == dup::What::tracks)
    {
        um.beginNewTransaction (dup::describe (what, dup::block (*edit, tracks).size()));
        auto made = dup::tracks (*edit, tracks);
        if (made.isEmpty()) return;
        te::SelectableList sel;
        for (auto* t : made) sel.add (t);
        selectionManager.select (sel);
        view->trackFocus = true;                             // Cmd-D again copies the copies
        statusBar.flashMessage (made.size() == 1 ? "Duplicated " + made.getFirst()->getName() : "Duplicated " + juce::String (made.size()) + " tracks");
        view->changed();
        return;
    }

    if (what == dup::What::time)
    {
        const auto range = *view->timeSelection;
        auto rt = getRangeTracks();
        if (rt.isEmpty()) for (auto* t : tracks) rt.add (t);
        if (rt.isEmpty()) if (auto* t = getTargetTrack()) rt.add (t);
        um.beginNewTransaction (dup::describe (what, 0));
        auto made = dup::time (rt, range);
        te::SelectableList sel;
        for (auto* c : made) sel.add (c);
        if (! sel.isEmpty()) selectionManager.select (sel);
        view->timeSelection = te::TimeRange (range.getEnd(), range.getEnd() + range.getLength());   // on to the copy, as in Live
        statusBar.flashMessage ("Duplicated the time selection on " + juce::String (rt.size()) + (rt.size() == 1 ? " track" : " tracks"));
        view->changed();
        return;
    }

    if (what == dup::What::clips)
    {
        um.beginNewTransaction (dup::describe (what, clips.size()));
        auto made = dup::clips (clips);
        te::SelectableList sel;
        for (auto* c : made) sel.add (c);
        if (! sel.isEmpty()) selectionManager.select (sel);
        statusBar.flashMessage (made.size() == 1 ? juce::String ("Duplicated the clip") : "Duplicated " + juce::String (made.size()) + " clips");
        view->changed();
    }
}

void MainComponent::deleteSelection()
{
    if (edit == nullptr) return;
    if (arrange != nullptr && arrange->layerLanes().silence()) return;                    // a stretch of one of the clip's layers is chosen

    if (view && view->timeSelection && ! view->rangeTracks.isEmpty())
    {
        const auto range = *view->timeSelection;
        auto tracks = getRangeTracks();

        // Clear only the selected tracks: split at the range edges, then remove what's inside.
        for (auto* t : tracks)
            if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
            {
                tonkori::takes::clearMainLane (*ct, range);

                // Shuffle closes the gap on every lane, so takes stay aligned with the comp.
                if (view->mode == tui::EditMode::shuffle)
                    for (auto* c : ct->getClips())
                        if (c->getPosition().getStart() >= range.getEnd())
                            c->setStart (c->getPosition().getStart() - range.getLength(), false, true);
            }

        view->timeSelection.reset();
        view->changed();
        return;
    }

    auto clips = getSelectedClips();
    if (! clips.isEmpty())
    {
        juce::Array<te::ClipTrack*> touched;
        selectionManager.deselectAll();           // nothing selected points at a clip that is gone
        for (auto* c : clips)
        {
            const auto pos = c->getPosition();
            auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack());
            if (ct != nullptr) touched.addIfNotAlreadyThere (ct);
            c->removeFromParent();

            if (view && view->mode == tui::EditMode::shuffle && ct != nullptr)
                for (auto* o : ct->getClips())
                    if (o->getPosition().getStart() >= pos.getEnd())
                        o->setStart (o->getPosition().getStart() - pos.getLength(), false, true);
        }
        // a take emptied by the delete leaves no empty lane behind (Build 71, item 5)
        for (auto* ct : touched) tonkori::takes::compact (*ct);
        return;
    }

    for (auto* track : selectionManager.getItemsOfType<te::Track>())
        if (! (track->isMasterTrack() || track->isMarkerTrack() || track->isTempoTrack() || track->isChordTrack()))
            edit->deleteTrack (track);
}

void MainComponent::selectAllClips()
{
    if (edit == nullptr) return;
    te::SelectableList all;
    for (auto* t : te::getClipTracks (*edit))
        for (auto* c : mainClips (*t))
            all.add (c);
    selectionManager.select (all);
}

void MainComponent::clearSelection()
{
    selectionManager.deselectAll();
    if (view) { view->timeSelection.reset(); view->rangeTracks.clear(); view->changed(); }
}

void MainComponent::measureLoudnessLive()
{
    // Pyramix's Final Check re-render: the mix rendered through the master as an export would be, measured as it
    // comes out (BS.1770: integrated, range, true peak), with no file written. The loop if it is on, else the session.
    if (edit == nullptr) return;
    auto& tr = edit->getTransport();
    te::TimeRange range (0_tp, te::TimePosition::fromSeconds (edit->getLength().inSeconds()));
    juce::String what = "the whole session";
    if (tr.looping.get() && tr.getLoopRange().getLength().inSeconds() > 0.5) { range = tr.getLoopRange(); what = "the loop"; }
    if (range.getLength().inSeconds() < 0.5) { statusBar.flashMessage ("Measure Loudness: there is nothing to measure yet"); return; }
    if (tr.isPlaying()) tr.stop (false, false);
    if (! renderSourcesReady ("Measure Loudness")) return;

    auto cancelled = std::make_shared<bool> (false);
    auto progress = std::make_shared<double> (0.0);
    auto* aw = new juce::AlertWindow ("Measuring loudness", "Rendering " + what + " through the master and measuring it. No file is written.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addProgressBarComponent (*progress);
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    juce::Component::SafePointer<juce::AlertWindow> window (aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([cancelled] (int) { *cancelled = true; }), true);
    const double rate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    const auto out = tonkori::livemeasure::measure (*edit, range, rate, [cancelled, progress] (double p) { *progress = p; return ! *cancelled; });
    if (window != nullptr && ! *cancelled) window->exitModalState (1);
    if (out.cancelled) { statusBar.flashMessage ("Measure Loudness: stopped"); return; }
    if (! out.ok) { statusBar.flashMessage ("Measure Loudness: " + (out.error.isNotEmpty() ? out.error : juce::String ("the mix could not be rendered"))); return; }
    auto fmt = [] (double v, const char* unit) { return std::isfinite (v) ? juce::String (v, 1) + " " + unit : juce::String ("silent"); };
    const auto& l = out.loudness;
    const auto text = "Integrated: " + fmt (l.integrated, "LUFS") + "\nLoudness range: " + juce::String (l.lra, 1) + " LU\nTrue peak: " + fmt (l.truePeakDb, "dBTP")
                    + "\nShort-term max: " + fmt (l.shortTermMax, "LUFS") + "\nMomentary max: " + fmt (l.momentaryMax, "LUFS")
                    + "\n\nMeasured on " + what + " (" + juce::String (range.getLength().inSeconds(), 1) + " s) in " + juce::String (out.seconds, 1) + " s, through the master's processors, with no file written.";
    statusBar.flashMessage ("Loudness of " + what + ": " + fmt (l.integrated, "LUFS") + ", true peak " + fmt (l.truePeakDb, "dBTP"));
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Loudness (live re-render)", text);
}

void MainComponent::commitTracks()
{
    if (edit == nullptr) return;
    if (getSelectedTracks().isEmpty()) { statusBar.flashMessage ("Commit: select the tracks to commit first"); return; }
    auto* aw = new juce::AlertWindow ("Commit", "Each selected track is rendered as it plays (its clips, plug-ins, automation, fader and pan) "
                                      "onto a new track right under it, playing to the same place. Its sends are not copied.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addComboBox ("source", { "Mute the source track", "Leave the source track playing" }, "Source");
    aw->getComboBoxComponent ("source")->setSelectedItemIndex (props().getBoolValue ("tkCommitMute", true) ? 0 : 1, juce::dontSendNotification);
    aw->addButton ("Commit", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const bool mute = aw->getComboBoxComponent ("source")->getSelectedItemIndex() == 0;
        props().setValue ("tkCommitMute", mute);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), mute] { if (safe != nullptr) safe->runCommit (mute); });
    }), true);
}

int MainComponent::runCommit (bool muteSource)
{
    if (edit == nullptr) return 0;
    juce::Array<te::AudioTrack*> sources;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ! tonkori::groups::isGroup (*at) && ! at->getClips().isEmpty()) sources.add (at);
    if (sources.isEmpty()) { statusBar.flashMessage ("Commit: the selected tracks have no clips"); return 0; }

    // render first, change the session after: a Cancel leaves it as it was
    struct Rendered { te::AudioTrack* source; juce::File file; te::TimeRange range; };
    std::vector<Rendered> done;
    const auto folder = tonkori::consolidate::audioFolder (*edit);
    for (auto* t : sources)
    {
        te::TimePosition s0 = te::TimePosition::fromSeconds (1.0e9), s1;
        for (auto* c : t->getClips()) { s0 = std::min (s0, c->getPosition().getStart()); s1 = std::max (s1, c->getPosition().getEnd()); }
        // the tails of reverbs and delays: two seconds past the last clip
        const te::TimeRange range (s0, s1 + te::TimeDuration::fromSeconds (2.0));
        const auto dest = folder.getNonexistentChildFile (juce::File::createLegalFileName (t->getName()) + " commit", ".wav", false);
        auto f = renderRange (range, dest, 32, { t }, false, tonkori::dither::Shape::none, 0, true);
        if (tonkori::progressWasCancelled()) { for (auto& d : done) d.file.deleteFile(); statusBar.flashMessage ("Commit cancelled: nothing changed"); return 0; }
        if (f.existsAsFile()) done.push_back ({ t, f, range });
    }
    if (done.empty()) { statusBar.flashMessage ("Commit: nothing could be rendered"); return 0; }

    edit->getUndoManager().beginNewTransaction ("Commit");
    te::SelectableList made;
    for (auto& d : done)
        if (auto* copy = tonkori::trackops::placeCommit (*d.source, d.file, d.range, muteSource)) made.add (copy);
    selectionManager.select (made);
    if (view) view->changed();
    statusBar.flashMessage ("Committed " + juce::String (made.size()) + (made.size() == 1 ? " track" : " tracks") + " under the original"
                            + (muteSource ? "; the source is muted" : "") + ". One Undo takes it back.");
    return made.size();
}

void MainComponent::batchRename()
{
    // Pro Tools' Batch Clip Rename: the selected clips (in timeline order), and their files if asked
    if (edit == nullptr) return;
    auto clips = getSelectedClips();
    if (clips.isEmpty()) { statusBar.flashMessage ("Batch Rename: select the clips to rename first"); return; }
    auto& p = props();
    auto* aw = new juce::AlertWindow ("Batch Rename", juce::String (clips.size()) + (clips.size() == 1 ? " clip" : " clips")
                                      + ", in timeline order. Leave a field empty to skip it. One Undo puts back every name (and file).",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("find", p.getValue ("tkRenFind"), "Find");
    aw->addTextEditor ("replace", p.getValue ("tkRenReplace"), "Replace with");
    aw->addTextEditor ("prefix", p.getValue ("tkRenPrefix"), "Add before");
    aw->addTextEditor ("suffix", p.getValue ("tkRenSuffix"), "Add after");
    aw->addComboBox ("number", { "No numbers", "Number them, from 1 (01, 02, ...)", "Number them, from 1 (001, 002, ...)" }, "Numbering");
    aw->getComboBoxComponent ("number")->setSelectedItemIndex (juce::jlimit (0, 2, p.getIntValue ("tkRenNumber", 0)), juce::dontSendNotification);
    aw->addComboBox ("files", { "Rename the clips only", "Rename their audio files too (inside this session's folder)" }, "Files");
    aw->getComboBoxComponent ("files")->setSelectedItemIndex (p.getBoolValue ("tkRenFiles", false) ? 1 : 0, juce::dontSendNotification);
    aw->addButton ("Rename", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    juce::Array<te::EditItemID> ids;
    for (auto* c : clips) ids.add (c->itemID);
    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, ids] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        tonkori::rename::Rule rule;
        rule.find = aw->getTextEditorContents ("find");
        rule.replace = aw->getTextEditorContents ("replace");
        rule.prefix = aw->getTextEditorContents ("prefix");
        rule.suffix = aw->getTextEditorContents ("suffix");
        const int num = aw->getComboBoxComponent ("number")->getSelectedItemIndex();
        rule.number = num > 0; rule.digits = num == 2 ? 3 : 2;
        rule.files = aw->getComboBoxComponent ("files")->getSelectedItemIndex() == 1;
        auto& pp = props();
        pp.setValue ("tkRenFind", rule.find); pp.setValue ("tkRenReplace", rule.replace); pp.setValue ("tkRenPrefix", rule.prefix);
        pp.setValue ("tkRenSuffix", rule.suffix); pp.setValue ("tkRenNumber", num); pp.setValue ("tkRenFiles", rule.files);
        juce::Array<te::Clip*> list;
        for (auto& id : ids) if (auto* c = te::findClipForID (*edit, id)) list.add (c);
        edit->getUndoManager().beginNewTransaction ("Batch Rename");
        const auto res = tonkori::rename::run (*edit, list, rule, tonkori::session::editFile (*edit).getParentDirectory());
        if (res.files > 0) saveCurrentEdit();       // the session on disk must point at the renamed files at once
        statusBar.flashMessage ("Batch Rename: " + juce::String (res.clips) + " clips" + (rule.files ? ", " + juce::String (res.files) + " files" : juce::String())
                                + (res.skipped.isEmpty() ? juce::String() : ". Skipped: " + res.skipped.joinIntoString ("; ")));
        if (view) view->changed();
    }), true);
}

void MainComponent::renameSelection()
{
    te::EditItemID targetID;
    bool isClip = false;
    juce::String current;

    if (auto clips = getSelectedClips(); ! clips.isEmpty())        { targetID = clips.getFirst()->itemID;  isClip = true; current = clips.getFirst()->getName(); }
    else if (auto tracks = getSelectedTracks(); ! tracks.isEmpty()) { targetID = tracks.getFirst()->itemID; current = tracks.getFirst()->getName(); }
    if (! targetID.isValid()) return;

    auto* aw = new juce::AlertWindow ("Rename", {}, juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", current);
    aw->addButton ("Rename", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));

    tonkori::ui::focusField (*aw, "name");
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, targetID, isClip] (int r)
    {
        if (r == 0 || edit == nullptr) { if (scripting != nullptr) scripting->noteCancelled ("edit.rename"); return; }
        const auto name = aw->getTextEditorContents ("name").trim();
        if (name.isEmpty()) return;
        if (scripting != nullptr) scripting->noteValues ("edit.rename", tonkori::ai::object ({ { "name", name } }));     // the macro recorder

        edit->getUndoManager().beginNewTransaction ("Rename");
        if (isClip)
        {
            if (auto* c = te::findClipForID (*edit, targetID)) c->setName (name);
        }
        else if (auto* t = te::findTrackForID (*edit, targetID))
        {
            t->setName (name);
        }
    }), true);
}

void MainComponent::splitAtCursor()
{
    if (edit == nullptr) return;

    // With a time selection: split at both edges on the selected tracks.
    if (view && view->timeSelection)
    {
        for (auto t : { view->timeSelection->getStart(), view->timeSelection->getEnd() })
        {
            te::SelectableList targets;
            for (auto* tr : getRangeTracks())
                if (auto* ct = dynamic_cast<te::ClipTrack*> (tr))
                    for (auto* c : mainClips (*ct))
                        if (c->getPosition().time.contains (t) && c->getPosition().getStart() != t) targets.add (c);
            if (! targets.isEmpty()) tonkori::clipgroups::split (*edit, targets, t, &edit->getUndoManager());
        }
        return;
    }

    const auto pos = cursor();
    te::SelectableList targets;
    for (auto* c : getSelectedClips())
        targets.add (c);

    if (targets.isEmpty())
    {
        auto tracks = getSelectedTracks();
        for (auto* t : te::getClipTracks (*edit))
            if (tracks.isEmpty() || tracks.contains (t))
                for (auto* c : mainClips (*t))
                    if (c->getPosition().time.contains (pos))
                        targets.add (c);
    }

    if (! targets.isEmpty())
        selectionManager.select (tonkori::clipgroups::split (*edit, targets, pos, &edit->getUndoManager()));
}

void MainComponent::insertSilence()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    const auto pos = view && view->timeSelection ? view->timeSelection->getStart() : cursor();

    te::TimeDuration len;
    if (view && view->timeSelection) len = view->timeSelection->getLength();
    else if (t.looping.get() && t.getLoopRange().getLength() > te::TimeDuration()) len = t.getLoopRange().getLength();
    else len = edit->tempoSequence.toTime (edit->tempoSequence.toBeats (pos) + te::BeatDuration::fromBeats (4)) - pos;

    juce::Array<te::Track*> only;
    if (view && view->timeSelection) only = getRangeTracks();
    te::insertSpaceIntoEdit (*edit, { pos, pos + len }, only);
}

void MainComponent::deleteTime()
{
    if (edit == nullptr) return;
    auto range = view && view->timeSelection ? *view->timeSelection : edit->getTransport().getLoopRange();
    if (range.getLength() <= te::TimeDuration()) return;

    te::deleteRegionOfTracks (*edit, range, false, te::CloseGap::yes, &selectionManager);
    if (view) { view->timeSelection.reset(); view->changed(); }
}

void MainComponent::createFades()
{
    if (edit == nullptr) return;

    // Pro Tools-style: a time selection defines the fades. Across a boundary between two
    // clips it builds an equal-power crossfade, extending both clips into the overlap.
    if (view && view->timeSelection)
    {
        const auto r = *view->timeSelection;
        const auto xfade = tonkori::FadeSpec::fromString ("equalPower");
        int made = 0;

        for (auto* t : getRangeTracks())
            if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
            {
                te::AudioClipBase *outgoing = nullptr, *incoming = nullptr;
                for (auto* c : mainClips (*ct))
                    if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    {
                        const auto p = ac->getPosition();
                        if (p.getEnd() > r.getStart() && p.getEnd() <= r.getEnd() && p.getStart() < r.getStart()) outgoing = ac;
                        if (p.getStart() >= r.getStart() && p.getStart() < r.getEnd() && p.getEnd() > r.getEnd()) incoming = ac;
                    }

                if (outgoing && incoming)
                {
                    // extend both clips across the selection where the source allows
                    const auto outMax = outgoing->getPosition().getStart() + (outgoing->getSourceLength() - outgoing->getPosition().getOffset());
                    outgoing->setEnd (juce::jmin (r.getEnd(), outMax), true);
                    const auto inMin = incoming->getPosition().getStart() - incoming->getPosition().getOffset();
                    incoming->setStart (juce::jmax (r.getStart(), inMin), true, false);

                    fades::setSpec (*outgoing, false, xfade);
                    fades::setSpec (*incoming, true, xfade);
                    fades::setLength (*outgoing, false, outgoing->getPosition().getEnd() - r.getStart());
                    fades::setLength (*incoming, true, r.getEnd() - incoming->getPosition().getStart());
                    ++made;
                    continue;
                }

                for (auto* c : mainClips (*ct))
                    if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    {
                        const auto p = ac->getPosition();
                        if (! p.time.overlaps (r)) continue;
                        if (r.contains (p.getStart()) || (r.getStart() <= p.getStart() && r.getEnd() > p.getStart()))
                        { fades::setLength (*ac, true, r.getEnd() - p.getStart()); ++made; }
                        else if (r.getEnd() >= p.getEnd() && r.getStart() < p.getEnd())
                        { fades::setLength (*ac, false, p.getEnd() - r.getStart()); ++made; }
                        else if (p.time.contains (r))
                        {
                            const bool firstHalf = r.getEnd() < p.getStart() + p.getLength() * 0.5;
                            if (firstHalf) fades::setLength (*ac, true, r.getEnd() - p.getStart());
                            else           fades::setLength (*ac, false, p.getEnd() - r.getStart());
                            ++made;
                        }
                    }
            }

        statusBar.flashMessage (made > 0 ? "Fades created from selection" : "No clip edges inside the selection");
        return;
    }

    for (auto* ac : getSelectedAudioClips())
    {
        if (ac->getFadeIn() <= te::TimeDuration())  fades::setLength (*ac, true, te::TimeDuration::fromSeconds (0.010));
        if (ac->getFadeOut() <= te::TimeDuration()) fades::setLength (*ac, false, te::TimeDuration::fromSeconds (0.010));
    }
}

void MainComponent::deleteFades()
{
    for (auto* ac : getSelectedAudioClips())
    {
        fades::setLength (*ac, true, {});
        fades::setLength (*ac, false, {});
    }
}

void MainComponent::reverseSelectedClips()
{
    for (auto* ac : getSelectedAudioClips())
        ac->setIsReversed (! ac->getIsReversed());
}

te::TimeDuration MainComponent::nudgeStep (te::TimePosition at) const
{
    auto& ts = edit->tempoSequence;
    const int by = const_cast<MainComponent*> (this)->nudgeSetting();
    switch (by)
    {
        case 1: return te::TimeDuration::fromSeconds (1.0 / juce::jmax (1.0, view ? view->sampleRate() : 48000.0));
        case 2: return te::TimeDuration::fromSeconds (0.001);
        case 3: return te::TimeDuration::fromSeconds (0.010);
        case 4: return te::TimeDuration::fromSeconds (0.100);
        case 5: return te::TimeDuration::fromSeconds (1.0 / tonkori::tc::rateOf (*edit).fps());
        case 6:
        {
            auto bb = ts.toBarsAndBeats (at);
            te::tempo::BarsAndBeats a, b;
            a.bars = bb.bars; b.bars = bb.bars + 1;
            return ts.toTime (b) - ts.toTime (a);
        }
        default:
            return view ? (ts.toTime (ts.toBeats (at) + view->gridBeats (at)) - at) : sixteenthAt (at);
    }
}

/** Nudge (the arrow keys in the Ableton set): selected clips, else the time selection, else the
    insert marker (and the playhead, live, while playing), by the amount chosen in Edit > Nudge.
    Each press is one undo step. */
void MainComponent::nudge (int direction)
{
    if (edit == nullptr) return;
    if (view && view->loopChosen()) { moveLoop (direction, 0); return; }           // the loop was clicked: it is what moves
    auto clips = getSelectedClips();
    if (! clips.isEmpty())
    {
        edit->getUndoManager().beginNewTransaction ("Nudge");
        for (auto* c : clips)
        {
            const auto start = c->getPosition().getStart();
            const auto step = nudgeStep (start);
            auto newStart = direction > 0 ? start + step : start - step;
            if (newStart < 0_tp) newStart = 0_tp;
            c->setStart (newStart, false, true);
        }
        return;
    }
    if (view && view->timeSelection)
    {
        const auto r = *view->timeSelection;
        const auto step = nudgeStep (r.getStart());
        auto start = direction > 0 ? r.getStart() + step : r.getStart() - step;
        if (start < 0_tp) start = 0_tp;
        view->timeSelection = te::TimeRange (start, start + r.getLength());
        view->changed();
        return;
    }
    auto& t = edit->getTransport();
    const auto at = t.isPlaying() ? t.getPosition() : insertMarker();
    const auto step = nudgeStep (at);
    locateLive (direction > 0 ? at + step : (at - step < 0_tp ? 0_tp : at - step));
    if (arrange) arrange->showTime (insertMarker());
}

void MainComponent::locateLive (te::TimePosition t)
{
    if (edit == nullptr || takeHoldsPlayhead()) return;
    setInsertMarker (t);
    edit->getTransport().setPosition (t);      // playing: the playhead jumps and playback goes on
}

void MainComponent::deactivateSelection()
{
    auto clips = getSelectedClips();
    if (! clips.isEmpty())
    {
        for (auto* c : clips) c->setMuted (! c->isMuted());
        return;
    }

    // the selected tracks (and the tracks their mix groups link) go to the opposite of the first one's state
    auto chosen = selectionManager.getItemsOfType<te::Track>();
    if (chosen.isEmpty()) return;
    const bool on = ! chosen.getFirst()->isMuted (false);
    juce::Array<te::Track*> all;
    for (auto* t : chosen)
    {
        if (auto* at = dynamic_cast<te::AudioTrack*> (t)) for (auto* m : tonkori::links::linked (*at, tonkori::links::Attr::mute)) all.addIfNotAlreadyThere (m);
        else all.addIfNotAlreadyThere (t);
    }
    for (auto* t : all)
        if (t->isMuted (false) != on && ! (on && tonkori::safe::muteSafe (*t))) t->setMute (on);
}

void MainComponent::ensureLoopRange()
{
    auto& t = edit->getTransport();
    if (t.getLoopRange().getLength() > te::TimeDuration::fromSeconds (0.01))
        return;

    auto& ts = edit->tempoSequence;
    const auto start = insertMarker();
    t.setLoopRange ({ start, ts.toTime (ts.toBeats (start) + te::BeatDuration::fromBeats (16)) });
}

/** Loop, the switch: whether the loop is obeyed. It never moves the loop, the cursor or a selection. */
void MainComponent::switchLoop()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    if (t.isRecording()) { statusBar.flashMessage ("Recording: the loop stays as it is until Stop"); return; }     // (switching it ends the take)
    if (! t.looping.get()) ensureLoopRange();
    t.looping = ! t.looping.get();
    if (view) view->changed();
}

/** Loop Selection: the loop goes to the time selection, else to the selected clips, and is turned on; there already, it
    is the switch. */
void MainComponent::loopSelection()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    if (t.isRecording()) { switchLoop(); return; }
    const auto range = view != nullptr && view->timeSelection ? view->timeSelection : clipSelectionRange();
    const auto now = t.getLoopRange();
    auto near = [] (te::TimePosition a, te::TimePosition b) { return std::abs ((a - b).inSeconds()) < 1.0e-4; };
    if (! range || (near (range->getStart(), now.getStart()) && near (range->getEnd(), now.getEnd()))) { switchLoop(); return; }
    t.setLoopRange (*range);
    t.looping = true;
    if (view) view->changed();
}

void MainComponent::selectLoopContents()
{
    if (edit == nullptr || view == nullptr) return;
    view->timeSelection = edit->getTransport().getLoopRange();
    view->rangeTracks.clear();
    for (auto* t : te::getAudioTracks (*edit)) view->rangeTracks.add (t->itemID);
    view->changed();
}

void MainComponent::insertTrack (bool midi)
{
    if (edit == nullptr) return;
    const int n = te::getAudioTracks (*edit).size();
    edit->ensureNumberOfAudioTracks (n + 1);

    if (auto* t = te::getAudioTracks (*edit).getLast())
    {
        t->setName ((midi ? "MIDI " : "Audio ") + juce::String (n + 1));
        selectionManager.selectOnly (t);
    }
}

void MainComponent::armSelectedTracks()
{
    if (edit == nullptr) return;
    // the selected tracks and the tracks their mix groups link go to the opposite of the first one's state
    juce::Array<te::AudioTrack*> all;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t))
            for (auto* m : tonkori::links::linked (*at, tonkori::links::Attr::arm)) all.addIfNotAlreadyThere (m);
    if (all.isEmpty()) return;
    const bool arm = ! EngineHelpers::isTrackArmed (*all.getFirst());
    edit->getUndoManager().beginNewTransaction ("Record arm");
    for (auto* at : all)
        if (const auto why = tonkori::links::setArm (*at, arm); why.isNotEmpty()) statusBar.flashMessage (why);
}

void MainComponent::soloSelectedTracks()
{
    // a command toggles in every mode but momentary (a key has no "held" here): there it latches
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t))
        {
            if (tonkori::solo::mode (*edit) == tonkori::solo::Mode::momentary)
            {
                const bool on = ! at->isSolo (false);
                for (auto* m : tonkori::links::linked (*at, tonkori::links::Attr::solo)) m->setSolo (on);
            }
            else tonkori::links::soloPress (*at);
        }
}

void MainComponent::toggleTrackActive (int index)
{
    if (edit == nullptr) return;
    auto tracks = te::getAudioTracks (*edit);
    if (auto* t = tracks[index])
        tonkori::links::toggleMute (*t);
}

void MainComponent::openFadeEditor (te::AudioClipBase& clip, bool fadeIn, juce::Rectangle<int> screenArea)
{
    if (! selectionManager.isSelected (&clip))
        selectionManager.selectOnly (&clip);

    auto panel = std::make_unique<tui::FadeEditorPanel> (*view, fadeIn, [this]
    {
        return getSelectedAudioClips();
    });
    panel->setSize (330, panel->getIdealHeight());
    auto* p = panel.get();
    panel->onLayoutChange = [p] { p->setSize (330, p->getIdealHeight()); };
    juce::CallOutBox::launchAsynchronously (std::move (panel), screenArea, nullptr);
}

void MainComponent::spotClip (te::Clip& clip)
{
    const auto id = clip.itemID;
    auto* aw = new juce::AlertWindow ("Spot clip", "\"" + clip.getName() + "\" start  (bars.beats.ticks, hh:mm:ss:ff, m:ss.mmm, samples, or 1.5 s)",
                                      juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("start", view->format (clip.getPosition().getStart()));
    aw->addButton ("Spot", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, id] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        if (auto* c = te::findClipForID (*edit, id))
            if (auto t = view->parse (aw->getTextEditorContents ("start")))
            {
                edit->getUndoManager().beginNewTransaction ("Spot");
                c->setStart (*t, false, true);
            }
    }), true);
}

//==============================================================================
// Shortcut sets
void MainComponent::applyKeyProfile (tonkori::keys::Profile p, bool loadUserChanges)
{
    keyProfile = p;
    commandManager.clearCommands();
    commandManager.registerAllCommandsForTarget (this);
    auto* km = commandManager.getKeyMappings();
    km->resetToDefaultMappings();
    if (loadUserChanges)
        if (auto xml = juce::parseXML (props().getValue ("tkKeys_" + tonkori::keys::profileId (p))))
            km->restoreFromXml (*xml);
    props().setValue ("tkKeyProfile", tonkori::keys::profileId (p));
    props().saveIfNeeded();
    commandManager.commandStatusChanged();
    menuItemsChanged();
}

void MainComponent::saveKeyMappings()
{
    if (auto xml = commandManager.getKeyMappings()->createXml (true))
        props().setValue ("tkKeys_" + tonkori::keys::profileId (keyProfile), xml->toString());
    props().saveIfNeeded();
    menuItemsChanged();
}

void MainComponent::resetKeyMappings()
{
    props().removeValue ("tkKeys_" + tonkori::keys::profileId (keyProfile));
    applyKeyProfile (keyProfile, false);
}

//==============================================================================
// Inputs and metering
void MainComponent::configureInputs (bool applyLayout)
{
    auto& dm = engine.getDeviceManager();
    if (applyLayout)
        dm.setAllWaveInputsToNumChannels (props().getIntValue ("tkInputsMono", 1) ? 1u : 2u);

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto* wip = dm.getWaveInDevice (i))
        {
            if (! wip->isEnabled()) wip->setEnabled (true);
            static std::set<juce::String> configured;              // auto monitoring once per device, then the user's choice stands
            if (configured.insert (wip->getDeviceID()).second)
                wip->setMonitorMode (te::InputDevice::MonitorMode::automatic);
        }
    tonkori::EngineProfile::applyToInputs (engine);
}

void MainComponent::updateTapChannels()
{
    if (outputTap == nullptr) return;
    if (auto* out = engine.getDeviceManager().getDefaultWaveOutDevice())
    {
        const auto& ch = out->getChannels();
        if (ch.getNumChannels() > 0)
        {
            outputTap->firstChannel = juce::jmax (0, ch[0].indexInDevice);
            outputTap->numChannels = juce::jmin (2, ch.getNumChannels());
        }
    }
}

//==============================================================================
// Tool windows
/** Tonkori DAW > About Tonkori DAW: the tree, the name, the version, the credit and the trademark notice. One window,
    brought to the front if it is already open; its close button hides it. */
void MainComponent::showAbout()
{
    if (aboutWindow == nullptr)
        aboutWindow = std::make_unique<tonkori::ui::about::Window> (tonkori::build::describe (ProjectInfo::versionString));
    aboutWindow->setVisible (true);
    aboutWindow->toFront (true);
}

void MainComponent::showSettings (int tab)
{
    settingsWindow = std::make_unique<ToolWindow> ("Tonkori Settings", new tui::SettingsComponent (*this, tab), true);
    settingsWindow->setResizeLimits (780, 520, 4000, 3000);          // every tab fits across the top
    settingsWindow->setVisible (true);
    settingsWindow->toFront (true);
}

void MainComponent::showLoudness()
{
    if (loudnessWindow == nullptr)
    {
        auto* m = new tui::LoudnessMeter (loudnessHub, false);
        m->setSize (620, 230);
        loudnessWindow = std::make_unique<ToolWindow> ("Loudness", m, true, commandManager.getKeyMappings());
        loudnessWindow->setAlwaysOnTop (true);
    }
    loudnessWindow->setVisible (! loudnessWindow->isVisible());
}

namespace tracklistwindow
{
    /** Window > Track List (Pro Tools' Tracks list): every track, with Show and Pin; hidden tracks still play and record. */
    class TrackList : public juce::Component, private juce::TableListBoxModel, private juce::Timer
    {
    public:
        explicit TrackList (te::Edit& e, std::function<void()> changed) : edit (e), onChange (std::move (changed))
        {
            table.setModel (this);
            table.getHeader().addColumn ("Show", 1, 50);
            table.getHeader().addColumn ("Pin", 2, 40);
            table.getHeader().addColumn ("Track", 3, 260);
            table.setColour (juce::ListBox::backgroundColourId, tui::colours::bg);
            table.setRowHeight (24);
            addAndMakeVisible (table);
            refresh();
            startTimerHz (4);
            setSize (370, 420);
        }
        void resized() override { table.setBounds (getLocalBounds()); }

        /** For tests: the track at a row, and a click in its Show (1) or Pin (2) column. */
        void clickCell (int row, int column) { if (row >= 0 && row < ids.size()) toggle (row, column); }
        int rowOf (te::Track& t) const { return ids.indexOf (t.itemID); }
        int rowsShown() const { return ids.size(); }

    private:
        te::Edit& edit;
        std::function<void()> onChange;
        juce::TableListBox table;
        // the tracks by id, looked up each time a row is drawn or clicked: a track deleted between two refreshes
        // is then a row with nothing in it, never a track that is gone (build 50: the soak test found that crash)
        juce::Array<te::EditItemID> ids;
        juce::String signature;

        te::AudioTrack* trackAt (int row) const
        {
            if (row < 0 || row >= ids.size()) return nullptr;
            return dynamic_cast<te::AudioTrack*> (edit.trackCache.findItem (ids.getReference (row)));
        }
        void refresh()
        {
            namespace gr = tonkori::groups;
            juce::String sig;
            auto now = te::getAudioTracks (edit);
            for (auto* t : now) sig << t->itemID.toString() << t->getName() << (gr::isHidden (*t) ? "h" : "") << (gr::isPinned (*t) ? "p" : "") << ";";
            if (sig == signature) return;
            signature = sig;
            ids.clearQuick();
            for (auto* t : now) ids.add (t->itemID);
            table.updateContent();
            table.repaint();
        }
        void timerCallback() override { refresh(); }
        void toggle (int row, int column)
        {
            namespace gr = tonkori::groups;
            auto* t = trackAt (row);
            if (t == nullptr) return;
            auto* um = &edit.getUndoManager();
            um->beginNewTransaction (column == 1 ? "Show or hide track" : "Pin track");
            if (column == 1) gr::setHidden (*t, ! gr::isHidden (*t), um);
            if (column == 2) gr::setPinned (*t, ! gr::isPinned (*t), um);
            signature.clear();
            refresh();
            if (onChange) onChange();
        }
        int getNumRows() override { return ids.size(); }
        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            g.fillAll (selected ? tui::colours::panelHi : (row % 2 ? tui::colours::lane : tui::colours::laneAlt));
        }
        void paintCell (juce::Graphics& g, int row, int column, int w, int h, bool) override
        {
            namespace gr = tonkori::groups;
            auto* t = trackAt (row);
            if (t == nullptr) return;
            g.setColour (tui::colours::text);
            g.setFont (tui::font (12.0f));
            if (column == 3) { g.setColour (gr::isHidden (*t) ? tui::colours::textFaint : tui::colours::text); g.drawText (t->getName(), 6, 0, w - 8, h, juce::Justification::centredLeft); return; }
            const bool on = column == 1 ? ! gr::isHidden (*t) : gr::isPinned (*t);
            auto box = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ w * 0.5f, h * 0.5f });
            g.setColour (tui::colours::line);
            g.drawRoundedRectangle (box, 3.0f, 1.0f);
            if (on) { g.setColour (tui::colours::accent); g.fillRoundedRectangle (box.reduced (3.0f), 2.0f); }
        }
        void cellClicked (int row, int column, const juce::MouseEvent&) override { if (column == 1 || column == 2) toggle (row, column); }
    };
}

namespace groupswindow
{
    /** Window > Groups (Pro Tools' Groups list): each mix/edit group with what it links, on or off per group. */
    class GroupsList : public juce::Component, private juce::TableListBoxModel, private juce::Timer
    {
    public:
        GroupsList (te::Edit& e, te::SelectionManager& sm, std::function<void()> changed) : edit (e), selection (sm), onChange (std::move (changed))
        {
            table.setModel (this);
            int id = 1;
            for (auto* n : { "On", "Vol", "Mute", "Solo", "Arm", "Edit" }) table.getHeader().addColumn (n, id++, 44);
            table.getHeader().addColumn ("Group", 7, 150);
            table.getHeader().addColumn ("Tracks", 8, 260);
            table.setColour (juce::ListBox::backgroundColourId, tui::colours::bg);
            table.setRowHeight (24);
            addAndMakeVisible (table);
            refresh();
            startTimerHz (4);
            setSize (690, 300);
        }
        void resized() override { table.setBounds (getLocalBounds()); }
        void clickCell (int row, int column) { toggle (row, column); }      // for tests

    private:
        te::Edit& edit;
        te::SelectionManager& selection;
        std::function<void()> onChange;
        juce::TableListBox table;
        juce::Array<juce::ValueTree> groups;
        juce::String signature;

        static const juce::Identifier& propFor (int column)
        {
            namespace lk = tonkori::links;
            static const juce::Identifier* ids[] = { &lk::activeProp, &lk::gainProp, &lk::muteProp, &lk::soloProp, &lk::armProp, &lk::editProp };
            return *ids[juce::jlimit (0, 5, column - 1)];
        }
        void refresh()
        {
            juce::String sig;
            auto now = tonkori::links::groups (edit);
            for (auto g : now) sig << g.toXmlString().hashCode64() << ";";
            for (auto* t : te::getAudioTracks (edit)) sig << t->getName().hashCode() << ",";
            if (sig == signature) return;
            signature = sig;
            groups = now;
            table.updateContent();
            table.repaint();
        }
        void timerCallback() override { refresh(); }
        void toggle (int row, int column)
        {
            if (row < 0 || row >= groups.size() || column < 1 || column > 6) return;
            auto g = groups[row];
            auto* um = &edit.getUndoManager();
            um->beginNewTransaction ("Group settings");
            g.setProperty (propFor (column), ! (bool) g.getProperty (propFor (column), column == 1), um);
            signature.clear();
            refresh();
            if (onChange) onChange();
        }
        int getNumRows() override { return groups.size(); }
        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            g.fillAll (selected ? tui::colours::panelHi : (row % 2 ? tui::colours::lane : tui::colours::laneAlt));
        }
        void paintCell (juce::Graphics& g, int row, int column, int w, int h, bool) override
        {
            if (row >= groups.size()) return;
            auto gr = groups[row];
            g.setFont (tui::font (12.0f));
            const bool active = (bool) gr.getProperty (tonkori::links::activeProp, true);
            if (column >= 7)
            {
                juce::String text = gr[tonkori::links::nameProp].toString();
                if (column == 8)
                {
                    juce::StringArray names;
                    for (auto* t : tonkori::links::members (edit, gr)) names.add (t->getName());
                    text = names.joinIntoString (", ");
                }
                g.setColour (active ? tui::colours::text : tui::colours::textFaint);
                g.drawText (text, 6, 0, w - 8, h, juce::Justification::centredLeft);
                return;
            }
            const bool on = (bool) gr.getProperty (propFor (column), column == 1);
            auto box = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ w * 0.5f, h * 0.5f });
            g.setColour (tui::colours::line);
            g.drawRoundedRectangle (box, 3.0f, 1.0f);
            if (on) { g.setColour ((active || column == 1) ? tui::colours::accent : tui::colours::textFaint); g.fillRoundedRectangle (box.reduced (3.0f), 2.0f); }
        }
        void cellClicked (int row, int column, const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { rowMenu (row); return; }
            toggle (row, column);
        }
        void rowMenu (int row)
        {
            if (row < 0 || row >= groups.size()) return;
            juce::PopupMenu m;
            m.addItem (1, "Select its tracks");
            m.addItem (2, "Add the selected tracks to it");
            m.addItem (3, "Delete group (its tracks stay as they are)");
            m.showMenuAsync ({}, [safe = juce::Component::SafePointer<GroupsList> (this), g = groups[row]] (int r)
            {
                if (safe == nullptr || r == 0) return;
                auto& e = safe->edit;
                auto* um = &e.getUndoManager();
                if (r == 1)
                {
                    safe->selection.deselectAll();
                    for (auto* t : tonkori::links::members (e, g)) safe->selection.addToSelection (t);
                }
                if (r == 2)
                {
                    auto ms = tonkori::links::members (e, g);
                    for (auto* t : safe->selection.getItemsOfType<te::AudioTrack>()) ms.addIfNotAlreadyThere (t);
                    um->beginNewTransaction ("Add tracks to group");
                    tonkori::links::setMembers (g, ms, um);
                }
                if (r == 3) { um->beginNewTransaction ("Delete group"); tonkori::links::remove (e, g, um); }
                safe->signature.clear();
                safe->refresh();
                if (safe->onChange) safe->onChange();
            });
        }
    };
}

namespace librarymenu { inline std::function<void (const juce::PopupMenu&)>& hook() { static std::function<void (const juce::PopupMenu&)> h; return h; } }

void MainComponent::showBeatDetective()
{
    if (edit == nullptr) return;
    juce::Array<te::AudioTrack*> tracks;
    for (auto* t : getSelectedTracks()) if (auto* at = dynamic_cast<te::AudioTrack*> (t)) tracks.add (at);
    if (tracks.isEmpty())
        for (auto* c : getSelectedClips()) if (auto* at = dynamic_cast<te::AudioTrack*> (c->getTrack())) tracks.addIfNotAlreadyThere (at);
    if (tracks.isEmpty()) { statusBar.flashMessage ("Beat Detective: select the tracks to conform together (a drum kit's mics, say)"); return; }

    const bool hasRange = view && view->timeSelection.has_value();
    auto* aw = new juce::AlertWindow ("Beat Detective",
                                      juce::String (tracks.size()) + (tracks.size() == 1 ? " track" : " tracks") + ", analysed as one group: an attack on any of them "
                                      "is a beat for all. Each beat is separated just before its attack and moved onto the grid by the same amount on "
                                      "every track, so the lag between mics is kept. Nothing is stretched.", juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("grid", tonkori::beatdetective::gridNames, "Conform to");
    aw->addComboBox ("strength", { "100%", "75%", "50%", "25%" }, "Strength");
    aw->addComboBox ("swing", { "None", "25%", "50%", "66% (triplet feel)" }, "Swing");
    aw->addComboBox ("range", hasRange ? juce::StringArray { "Time selection", "Whole session" } : juce::StringArray { "Whole session" }, "Range");
    aw->getComboBoxComponent ("grid")->setSelectedItemIndex (juce::jlimit (0, 4, props().getIntValue ("tkBeatDetectiveGrid", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("strength")->setSelectedItemIndex (juce::jlimit (0, 3, props().getIntValue ("tkBeatDetectiveStrength", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("swing")->setSelectedItemIndex (juce::jlimit (0, 3, props().getIntValue ("tkBeatDetectiveSwing", 0)), juce::dontSendNotification);
    aw->addButton ("Conform", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    juce::Array<te::EditItemID> ids;
    for (auto* t : tracks) ids.add (t->itemID);
    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, ids, hasRange] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        namespace bd = tonkori::beatdetective;
        juce::Array<te::AudioTrack*> group;
        for (auto id : ids) if (auto* t = dynamic_cast<te::AudioTrack*> (edit->trackCache.findItem (id))) group.add (t);
        if (group.isEmpty()) return;
        const int gi = aw->getComboBoxComponent ("grid")->getSelectedItemIndex(), si = aw->getComboBoxComponent ("strength")->getSelectedItemIndex(),
                  wi = aw->getComboBoxComponent ("swing")->getSelectedItemIndex();
        props().setValue ("tkBeatDetectiveGrid", gi);
        props().setValue ("tkBeatDetectiveStrength", si);
        props().setValue ("tkBeatDetectiveSwing", wi);
        bd::Settings s;
        s.gridBeats = bd::gridChoices[juce::jlimit (0, 4, gi)];
        static const double strengths[] { 1.0, 0.75, 0.5, 0.25 }, swings[] { 0.0, 0.25, 0.5, 0.66 };
        s.strength = strengths[juce::jlimit (0, 3, si)];
        s.swing = swings[juce::jlimit (0, 3, wi)];
        te::TimeRange range { te::TimePosition(), edit->getLength() + te::TimeDuration::fromSeconds (1.0) };
        if (hasRange && aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 0 && view && view->timeSelection)
            range = *view->timeSelection;
        const auto plan = bd::plan (group, range);
        std::vector<double> beats;
        if (! tonkori::runListening ("Finding the beats...", plan.seconds(), [&] (std::function<bool (double)> progress) { return bd::listen (plan, beats, progress); }))
            { statusBar.flashMessage ("Beat Detective cancelled: nothing changed"); return; }
        if (edit == nullptr) return;
        if (beats.empty()) { statusBar.flashMessage ("Beat Detective found no attacks on these tracks in that range"); return; }
        edit->getUndoManager().beginNewTransaction ("Beat Detective");
        const int moved = bd::conform (*edit, group, beats, s);
        statusBar.flashMessage ("Beat Detective: " + juce::String ((int) beats.size()) + " beats, " + juce::String (moved) + " pieces moved on "
                                + juce::String (group.size()) + (group.size() == 1 ? " track" : " tracks") + ". Undo restores the take.");
        if (view) view->changed();
    }), true);
}

void MainComponent::showReferenceStrip()
{
    if (edit == nullptr || outputTap == nullptr) return;
    if (referenceWindow == nullptr)
    {
        tonkori::ui::ReferencePanel::Host h;
        h.player = [this]() -> tonkori::reference::Player* { return outputTap != nullptr ? &outputTap->reference : nullptr; };
        h.mixLufs = [this] { return tonkori::reference::mixLoudness (loudnessHub.stats); };
        h.getOffset = [this] { return edit != nullptr ? (double) edit->state.getChildWithName ("TKREFERENCE").getProperty ("offset", 0.0) : 0.0; };
        h.setOffset = [this] (double s)
        {
            if (edit == nullptr) return;
            auto r = edit->state.getOrCreateChildWithName ("TKREFERENCE", nullptr);
            r.setProperty ("offset", juce::jmax (0.0, s), nullptr);
            refWasPlaying = false;                                     // re-line it up at the next tick
        };
        h.setMatching = [this] (bool on)
        {
            if (outputTap == nullptr || edit == nullptr) return;
            outputTap->reference.matching = on;
            if (! on) outputTap->reference.gainDb = 0.0f;
            edit->state.getOrCreateChildWithName ("TKREFERENCE", nullptr).setProperty ("match", on, nullptr);
        };
        h.load = [this]
        {
            chooser = makeChooser ("A reference recording", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || ! fc.getResult().existsAsFile()) return;
                const auto r = safe->edit->state.getChildWithName ("TKREFERENCE");
                safe->loadReference (fc.getResult(), (double) r.getProperty ("offset", 0.0), (bool) r.getProperty ("match", true));
            });
        };
        referenceWindow = std::make_unique<ToolWindow> ("Reference Strip", new tonkori::ui::ReferencePanel (h), true, commandManager.getKeyMappings());
    }
    referenceWindow->setVisible (! referenceWindow->isVisible());
}

void MainComponent::loadReference (const juce::File& f, double offsetSeconds, bool matching)
{
    if (edit == nullptr || outputTap == nullptr || ! f.existsAsFile()) return;
    auto r = edit->state.getOrCreateChildWithName ("TKREFERENCE", nullptr);
    r.setProperty ("file", f.getFullPathName(), nullptr);
    r.setProperty ("offset", offsetSeconds, nullptr);
    r.setProperty ("match", matching, nullptr);
    outputTap->reference.matching = matching;
    const double rate = engine.getDeviceManager().getSampleRate();
    statusBar.flashMessage ("Reading the reference " + f.getFileName() + "...");
    // read and measured off the message thread; handed to the output when ready
    juce::Thread::launch ([safe = juce::Component::SafePointer<MainComponent> (this), f, rate, loads = referenceLoads.now, turn = ++referenceLoads.now->turn]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        juce::String error;
        auto track = tonkori::reference::load (f, formats, rate, &error, [&] (double) { return loads->turn == turn; });
        if (loads->turn != turn) return;
        juce::MessageManager::callAsync ([safe, track, error, f, loads, turn]
        {
            if (loads->turn != turn || safe == nullptr || safe->outputTap == nullptr) return;
            if (track == nullptr) { safe->statusBar.flashMessage ("Reference: " + error); return; }
            safe->outputTap->reference.setTrack (track);
            safe->refWasPlaying = false;
            safe->statusBar.flashMessage ("Reference: " + track->name + ", " + juce::String (track->lufs, 1) + " LUFS. Window > Reference A/B switches.");
        });
    });
}

void MainComponent::followReference()
{
    if (edit == nullptr || outputTap == nullptr) return;
    auto& ref = outputTap->reference;
    const auto track = ref.getTrack();
    if (track == nullptr) return;
    auto& t = edit->getTransport();
    const bool playing = t.isPlaying();
    const double pos = t.getPosition().inSeconds(), now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double offset = (double) edit->state.getChildWithName ("TKREFERENCE").getProperty ("offset", 0.0);
    // line it up when the transport starts, or when the session moved further than it played (a locate)
    const bool jumped = playing && refWasPlaying && std::abs ((pos - refLastPos) - (now - refLastTick)) > 0.25;
    if (playing && (! refWasPlaying || jumped))
        ref.syncTo (std::fmod (juce::jmax (0.0, pos - offset), juce::jmax (0.001, track->seconds())));
    ref.playing = playing && pos >= offset;
    refWasPlaying = playing; refLastPos = pos; refLastTick = now;
    if (ref.matching.load())
        ref.gainDb = tonkori::reference::matchDb (tonkori::reference::mixLoudness (loudnessHub.stats), track->lufs);
}

void MainComponent::showContentBrowser()
{
    if (edit == nullptr) return;
    if (contentBrowserWindow == nullptr)
    {
        tonkori::ui::ContentBrowserPanel::Host h;
        h.libraryFolder = [] { return tonkori::library::sharedFolder(); };
        h.chooseLibraryFolder = [this] { chooseLibraryFolder ([this] { if (contentBrowserWindow != nullptr)
                                             if (auto* p = dynamic_cast<tonkori::ui::ContentBrowserPanel*> (contentBrowserWindow->getContentComponent())) p->open (tonkori::library::sharedFolder()); }); };
        h.insert = [this] (const tonkori::content::Entry& e) { insertFromLibrary (e); };
        h.formats = [this]() -> juce::AudioFormatManager& { return engine.getAudioFileFormatManager().readFormatManager; };
        h.devices = [this]() -> juce::AudioDeviceManager& { return engine.getDeviceManager().deviceManager; };
        contentBrowserWindow = std::make_unique<ToolWindow> ("Content Browser", new tonkori::ui::ContentBrowserPanel (h), true, commandManager.getKeyMappings());
    }
    contentBrowserWindow->setVisible (! contentBrowserWindow->isVisible());
}

void MainComponent::insertFromLibrary (const tonkori::content::Entry& e)
{
    if (edit == nullptr) return;
    namespace lib = tonkori::library;
    auto* target = dynamic_cast<te::AudioTrack*> (getTargetTrack());
    const auto at = cursor();
    if (e.kind == tonkori::content::Kind::audio || e.kind == tonkori::content::Kind::midi)
    {
        importFiles ({ e.file.getFullPathName() }, at, target);         // where it lies: the session refers to it
        return;
    }
    if (e.kind != tonkori::content::Kind::item) return;
    juce::String error;
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Insert from Library");
    auto item = lib::importItem (*edit, e.file, &um, &error);
    if (! item.isValid()) { statusBar.flashMessage ("Library: " + error); return; }
    const auto kind = item[lib::kindProp].toString(), name = item[lib::nameProp].toString();
    if (kind == tonkori::clipgroups::libraryKind)
    {
        if (target == nullptr) { statusBar.flashMessage ("Select the track the clips should start on"); return; }
        auto made = tonkori::clipgroups::insertPayload (*edit, lib::payloadOf (item), at, *target, &um);
        te::SelectableList sel;
        for (auto* c : made) sel.add (c);
        selectionManager.select (sel);
        statusBar.flashMessage (name + ": " + juce::String (made.size()) + " clips inserted, grouped, playing the library's audio where it lies");
    }
    else if (kind == tonkori::presets::trackKind)
    {
        if (target == nullptr) { statusBar.flashMessage ("Select the track for " + name); return; }
        tonkori::presets::recallTrack (*target, lib::payloadOf (item), &um);
        statusBar.flashMessage (target->getName() + " now has " + name + "'s chain");
    }
    else if (kind == tonkori::presets::mixerKind)
    {
        const int n = tonkori::presets::recallMixer (*edit, lib::payloadOf (item), &um);
        statusBar.flashMessage (name + ": " + juce::String (n) + " strips set");
    }
    if (view) view->changed();
}

void MainComponent::clearProcessChain()
{
    if (processPanel != nullptr) { auto* w = processPanel.getComponent(); processPanel = nullptr; w->setVisible (false); delete w; }
    if (processChain != nullptr)
        for (auto* p : processChain->getPlugins()) { tonkori::ui::hidePluginWindow (*p); p->deleteFromParent(); }
    processChain = nullptr;
    processChainState.removeAllChildren (nullptr);
}

void MainComponent::processWithPlugin()
{
    if (edit == nullptr) return;
    juce::Array<te::EditItemID> ids;
    for (auto* c : getSelectedClips()) if (dynamic_cast<te::AudioClipBase*> (c) != nullptr) ids.add (c->itemID);
    if (ids.isEmpty()) { statusBar.flashMessage ("Process with Plug-in: select the audio clips to process"); return; }
    clearProcessChain();
    processChain = std::make_unique<te::PluginList> (*edit);
    processChain->initialise (processChainState);
    tonkori::ui::showAddPluginMenu (*edit, [this] { return processChain.get(); }, [] { return 0; }, this,
                                    [safe = juce::Component::SafePointer<MainComponent> (this), ids]
    {
        if (safe == nullptr || safe->processChain == nullptr || safe->processChain->getPlugins().isEmpty()) return;
        auto plugin = safe->processChain->getPlugins().getFirst();
        const auto what = "Process " + juce::String (ids.size()) + (ids.size() == 1 ? " clip" : " clips") + " with " + plugin->getName();
        safe->processPanel = tonkori::ui::showProcessPanel (std::make_unique<tonkori::ui::ProcessPanel> (what, tonkori::sandbox::canRunInOwnProcess (*plugin),
            [safe, ids] (bool own) { if (safe != nullptr) safe->runProcessWithPlugin (ids, own); },
            [safe] { if (safe != nullptr) juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->clearProcessChain(); }); }));
    });
}

void MainComponent::runProcessWithPlugin (juce::Array<te::EditItemID> ids, bool ownProcess)
{
    namespace cp = tonkori::clipprocess;
    if (edit == nullptr || processChain == nullptr || processChain->getPlugins().isEmpty()) return;
    te::Plugin::Ptr plugin (processChain->getPlugins().getFirst());
    tonkori::ui::hidePluginWindow (*plugin);
    const auto state = cp::stateOf (*plugin);
    const auto name = cp::nameOf (state);
    plugin = nullptr;
    processPanel = nullptr;
    clearProcessChain();
    if (! renderSourcesReady ("Process with Plug-in")) return;
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Process with " + name);
    int done = 0;
    juce::String error;
    for (auto id : ids)
    {
        auto* clip = dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit, id));
        if (clip == nullptr) continue;
        auto r = cp::render (*clip, state, ownProcess, cp::newFileFor (*clip, name, tonkori::consolidate::audioFolder (*edit)));
        if (! r.ok()) { error = tonkori::progressWasCancelled() ? juce::String ("cancelled") : r.error; break; }
        cp::apply (*clip, r, state, ownProcess && r.ranInOwnProcess, &um);
        ++done;
    }
    if (view) view->changed();
    if (error == "cancelled") statusBar.flashMessage ("Process with Plug-in cancelled: " + juce::String (done) + " processed before it (Undo puts them back)");
    else if (error.isNotEmpty()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Process with Plug-in", error);
    else statusBar.flashMessage (juce::String (done) + (done == 1 ? " clip" : " clips") + " processed with " + name
                                 + ": each plays its new file; the originals stay in the Clip List (Undo, or Clip > Revert to Unprocessed, puts them back)");
}

void MainComponent::computeSpotMicPositions()
{
    if (edit == nullptr) return;
    namespace sc = tonkori::spotcompute;
    if (sc::spots (*edit).empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Compute Spot Mic Positions",
            "There is no Spot Aligner in this session. Put one on each spot mic's track (Plug-ins > Tonkori Built-in > Stereo & Space), "
            "with the main pair's track on its key input.");
        return;
    }
    if (view == nullptr || ! view->timeSelection || view->timeSelection->getLength() < te::TimeDuration::fromSeconds (0.1))
    {
        statusBar.flashMessage ("Compute Spot Mic Positions: select the time range of the test signal first (a clap or click made at each spot mic)");
        return;
    }
    const double rate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    if (! renderSourcesReady ("Compute Spot Mic Positions")) return;
    auto results = std::make_shared<std::vector<sc::Spot>> (sc::compute (*edit, *view->timeSelection, juce::File::getSpecialLocation (juce::File::tempDirectory)
                                                                                                             .getChildFile ("Tonkori spot compute"), rate));
    auto* aw = new juce::AlertWindow ("Compute Spot Mic Positions",
                                      "From the test signal in the time selection: each spot mic's distance to the main pair's two capsules, and where that puts it. "
                                      "Tick the ones to apply.", juce::MessageBoxIconType::NoIcon, this);
    auto toggles = std::make_shared<juce::OwnedArray<juce::ToggleButton>>();
    for (auto& s : *results)
    {
        auto* t = toggles->add (new juce::ToggleButton (sc::describe (s)));
        t->setToggleState (s.placement.ok, juce::dontSendNotification);
        t->setEnabled (s.placement.ok);
        t->setSize (620, 26);
        aw->addCustomComponent (t);
    }
    aw->addButton ("Apply", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), results, toggles] (int r)
    {
        if (r == 0 || safe == nullptr || safe->edit == nullptr) return;
        int applied = 0;
        for (size_t i = 0; i < results->size(); ++i)
            if ((*toggles)[(int) i]->getToggleState() && (*results)[i].placement.ok) { sc::apply ((*results)[i]); ++applied; }
        safe->statusBar.flashMessage ("Compute Spot Mic Positions: " + juce::String (applied) + (applied == 1 ? " spot placed" : " spots placed")
                                      + " where the test signal puts them");
    }), true);
}

void MainComponent::exportMixInSeveralFormats()
{
    if (edit == nullptr) return;
    if (edit->getLength() <= te::TimeDuration()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export", "The session is empty."); return; }
    namespace mx = tonkori::multiexport;
    const bool hasRange = view && view->timeSelection.has_value();
    const double sessionRate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    tonkori::ui::showMultiExportDialog (mx::fromString (props().getValue ("tkMultiExport")), juce::roundToInt (sessionRate), props().getIntValue ("tkExportDither", 1), hasRange,
                                        [safe = juce::Component::SafePointer<MainComponent> (this)] (tonkori::ui::MultiExportDialog::Choice c)
    {
        if (safe == nullptr || safe->edit == nullptr) return;
        auto& self = *safe;
        self.props().setValue ("tkMultiExport", mx::toString (c.targets));
        self.props().setValue ("tkExportDither", c.ditherIndex);
        const te::TimeRange range = c.timeSelection && self.view && self.view->timeSelection ? *self.view->timeSelection
                                                                                              : te::TimeRange (0_tp, te::TimePosition::fromSeconds (self.edit->getLength().inSeconds()));
        auto start = self.dialogFolder (true);
        start.createDirectory();
        self.chooser = self.makeChooser ("Export mix in several formats: the name and folder (each file adds what it is)", start.getChildFile (self.exportName()), "*");
        self.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [safe, c, range] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || safe->edit == nullptr) return;
            auto& me = *safe;
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            tonkori::codec::Options o;
            o.title = tonkori::dialogs::titleFor (f);                  // Build 71: the name given in the dialog
            o.description = me.edit->getName();
            const double startSeconds = tonkori::tc::startSeconds (*me.edit) + range.getStart().inSeconds();
            const auto rep = mx::run ([&me, range] (const juce::File& dest)
                                      { return me.renderRange (range, dest, 32, te::getAllTracks (*me.edit), true, tonkori::dither::Shape::none, 0); },
                                      c.targets, f.getParentDirectory(), f.getFileNameWithoutExtension(), o, startSeconds,
                                      (tonkori::dither::Shape) juce::jlimit (0, 5, c.ditherIndex), me.engine.getAudioFileFormatManager().readFormatManager,
                                      [] (const juce::String& title, std::function<bool (std::function<bool (double)>)> work) { return tonkori::runWithProgress (title, work); });
            if (rep.error.isNotEmpty())
            {
                if (tonkori::progressWasCancelled()) me.statusBar.flashMessage ("Export cancelled: no files written");
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", rep.error + "\n\nThe log: " + rep.logFile.getFullPathName());
                return;
            }
            juce::StringArray names;
            for (auto& file : rep.files) names.add (file.getFileName());
            me.statusBar.flashMessage (juce::String (rep.files.size()) + " files from one render: " + names.joinIntoString (", ") + " (the log is beside them)");
        });
    });
}

void MainComponent::takeAutomationSnapshot()
{
    if (edit == nullptr) return;
    namespace as = tonkori::autosnap;
    const int lanes = as::lanesIn (as::payload (*edit));
    auto* aw = new juce::AlertWindow ("Take Automation Snapshot", "Keeps every automation lane as it is now (" + juce::String (lanes) + (lanes == 1 ? " lane" : " lanes")
                                      + " with points). Transport > Automation Snapshots > Automation Versions brings any snapshot back.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", "Snapshot " + juce::String (as::versions (*edit).size() + 1), "Name");
    aw->addButton ("Take", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), aw] (int ok)
    {
        if (ok == 0 || safe == nullptr || safe->edit == nullptr) return;
        auto& e = *safe->edit;
        e.getUndoManager().beginNewTransaction ("Automation snapshot");
        auto item = tonkori::autosnap::take (e, aw->getTextEditorContents ("name").trim(), &e.getUndoManager());
        safe->statusBar.flashMessage ("Automation snapshot " + item[tonkori::library::nameProp].toString() + ": "
                                      + juce::String (tonkori::autosnap::lanesIn (tonkori::library::payloadOf (item))) + " lanes kept");
    }), true);
}

void MainComponent::showAutomationVersions (bool toDelete)
{
    if (edit == nullptr) return;
    namespace as = tonkori::autosnap;
    juce::PopupMenu m;
    m.addSectionHeader (toDelete ? "Delete a snapshot" : "Recall: the automation becomes the snapshot's (isolated lanes are kept)");
    for (auto& v : as::versions (*edit))
    {
        const auto id = v[tonkori::library::idProp].toString();
        m.addItem (as::label (v), [safe = juce::Component::SafePointer<MainComponent> (this), id, toDelete]
        {
            if (safe == nullptr || safe->edit == nullptr) return;
            auto& e = *safe->edit;
            auto item = tonkori::library::find (e, id);
            if (! item.isValid()) return;
            const auto name = item[tonkori::library::nameProp].toString();
            if (toDelete)
            {
                e.getUndoManager().beginNewTransaction ("Delete automation snapshot");
                tonkori::library::remove (e, item, &e.getUndoManager());
                safe->statusBar.flashMessage ("Automation snapshot " + name + " deleted (Undo brings it back)");
                return;
            }
            e.getUndoManager().beginNewTransaction ("Recall automation snapshot");
            const auto r = as::recall (e, tonkori::library::payloadOf (item), &e.getUndoManager());
            juce::String msg = name + ": " + juce::String (r.changed) + (r.changed == 1 ? " lane" : " lanes") + " set";
            if (r.isolatedKept > 0) msg << ", " << r.isolatedKept << " isolated kept as they are";
            if (r.missing > 0)      msg << ", " << r.missing << " for plug-ins no longer here";
            safe->statusBar.flashMessage (msg);
            if (safe->view) safe->view->changed();
        });
    }
    if (as::versions (*edit).isEmpty()) m.addItem ("No snapshots yet: Transport > Automation Snapshots > Take Automation Snapshot", false, false, [] {});
    if (auto& h = librarymenu::hook()) { h (m); return; }
    m.showMenuAsync ({});
}

void MainComponent::saveClipGroupToLibrary()
{
    if (edit == nullptr) return;
    juce::String id;
    for (auto* c : getSelectedClips()) if ((id = tonkori::clipgroups::idOf (*c)).isNotEmpty()) break;
    if (id.isEmpty()) { statusBar.flashMessage ("Select a grouped clip (Clip > Group Clips first)"); return; }
    auto* aw = new juce::AlertWindow ("Save Clip Group to Library", "The group's clips, with their places, go into this session's library and into "
                                      + tonkori::library::sharedFolder().getFullPathName() + ", so other sessions can insert it.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", "Clip group " + juce::String (tonkori::library::items (*edit, tonkori::clipgroups::libraryKind).size() + 1), "Name");
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), aw, id] (int ok)
    {
        if (ok == 0 || safe == nullptr || safe->edit == nullptr) return;
        auto& e = *safe->edit;
        e.getUndoManager().beginNewTransaction ("Save clip group to library");
        auto item = tonkori::clipgroups::saveToLibrary (e, id, aw->getTextEditorContents ("name").trim(), &e.getUndoManager());
        if (! item.isValid()) return;
        const auto shared = tonkori::library::exportItem (e, item, tonkori::library::sharedFolder());
        safe->statusBar.flashMessage ("Saved " + item[tonkori::library::nameProp].toString()
                                      + (shared.existsAsFile() ? " to the library (this session and " + shared.getParentDirectory().getFileName() + ")" : " to this session's library"));
    }), true);
}

namespace cliplistwindow
{
    /** Window > Clip List (Pro Tools' Clip List): every clip and every file the session plays, with a filter.
        Double-click a clip to select it on the timeline; Replace puts the chosen entry's audio into the selected clips. */
    class ClipList : public juce::Component, private juce::TableListBoxModel, private juce::Timer
    {
    public:
        ClipList (te::Edit& e, std::function<void (te::EditItemID)> show, std::function<void()> replace)
            : edit (e), onShow (std::move (show)), onReplace (std::move (replace))
        {
            filterBox.setTextToShowWhenEmpty ("Filter: name, track or file", tui::colours::textFaint);
            filterBox.onTextChange = [this] { refilter(); };
            addAndMakeVisible (filterBox);
            replaceButton.setButtonText ("Replace selected clips with this");
            replaceButton.onClick = [this] { if (onReplace) onReplace(); };
            addAndMakeVisible (replaceButton);
            table.setModel (this);
            table.getHeader().addColumn ("Name", 1, 200);
            table.getHeader().addColumn ("Track", 2, 120);
            table.getHeader().addColumn ("Start", 3, 80);
            table.getHeader().addColumn ("Length", 4, 70);
            table.getHeader().addColumn ("File", 5, 180);
            table.setColour (juce::ListBox::backgroundColourId, tui::colours::bg);
            table.setRowHeight (22);
            addAndMakeVisible (table);
            refresh();
            startTimerHz (3);
            setSize (680, 420);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6);
            auto top = r.removeFromTop (26);
            replaceButton.setBounds (top.removeFromRight (230));
            top.removeFromRight (6);
            filterBox.setBounds (top);
            r.removeFromTop (6);
            table.setBounds (r);
        }

        /** The entry chosen in the list (Replace Clip uses it). */
        std::optional<tonkori::cliplist::Entry> chosen() const
        {
            const int row = table.getSelectedRow();
            if (row < 0 || row >= (int) shown.size()) return {};
            return shown[(size_t) row];
        }
        // for tests
        void setFilter (const juce::String& t) { filterBox.setText (t, juce::dontSendNotification); refilter(); }
        int rowsShown() const { return (int) shown.size(); }
        juce::String rowNames() const { juce::StringArray n; for (auto& x : shown) n.add (x.name + "/" + x.track + "/" + x.file); return n.joinIntoString ("; "); }
        void choose (int row) { table.selectRow (row); }

    private:
        te::Edit& edit;
        std::function<void (te::EditItemID)> onShow;
        std::function<void()> onReplace;
        juce::TextEditor filterBox;
        juce::TextButton replaceButton;
        juce::TableListBox table;
        std::vector<tonkori::cliplist::Entry> all, shown;
        juce::int64 signature = 0;

        void refresh()
        {
            juce::int64 sig = 0;
            for (auto* t : te::getClipTracks (edit))
                for (auto* c : t->getClips())
                    sig = sig * 31 + (juce::int64) c->itemID.getRawID() + c->getName().hashCode64() + (juce::int64) (c->getPosition().getStart().inSeconds() * 1000.0);
            if (sig == signature && ! all.empty()) return;
            signature = sig;
            all = tonkori::cliplist::entries (edit);
            refilter();
        }
        void refilter()
        {
            shown = tonkori::cliplist::filter (all, filterBox.getText());
            table.updateContent();
            table.repaint();
        }
        void timerCallback() override { refresh(); }
        int getNumRows() override { return (int) shown.size(); }
        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            g.fillAll (selected ? tui::colours::panelHi : (row % 2 ? tui::colours::lane : tui::colours::laneAlt));
        }
        void paintCell (juce::Graphics& g, int row, int column, int w, int h, bool) override
        {
            if (row >= (int) shown.size()) return;
            const auto& x = shown[(size_t) row];
            juce::String text;
            switch (column)
            {
                case 1: text = x.wholeFile() ? x.name + "  (whole file)" : x.name; break;
                case 2: text = x.track; break;
                case 3: text = x.wholeFile() ? juce::String() : juce::String (x.start, 3) + " s"; break;
                case 4: text = x.wholeFile() ? juce::String() : juce::String (x.length, 3) + " s"; break;
                case 5: text = x.file; break;
                default: break;
            }
            g.setColour (x.wholeFile() ? tui::colours::textDim : tui::colours::text);
            g.setFont (tui::font (12.0f));
            g.drawText (text, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
        }
        void cellDoubleClicked (int row, int, const juce::MouseEvent&) override
        {
            if (row >= 0 && row < (int) shown.size() && ! shown[(size_t) row].wholeFile() && onShow) onShow (shown[(size_t) row].clip);
        }
    };
}

void MainComponent::showClipList()
{
    if (edit == nullptr) return;
    if (clipListToolWindow == nullptr)
    {
        auto* list = new cliplistwindow::ClipList (*edit,
            [this] (te::EditItemID id)
            {
                if (edit == nullptr) return;
                if (auto* c = te::findClipForID (*edit, id)) { selectionManager.selectOnly (c); setInsertMarker (c->getPosition().getStart()); }
            },
            [this] { replaceSelectedClips(); });
        clipListToolWindow = std::make_unique<ToolWindow> ("Clip List", list, true, commandManager.getKeyMappings());
    }
    clipListToolWindow->setVisible (! clipListToolWindow->isVisible());
    if (clipListToolWindow->isVisible()) clipListToolWindow->toFront (true);
}

void MainComponent::replaceSelectedClips()
{
    if (edit == nullptr) return;
    auto* list = clipListToolWindow != nullptr ? dynamic_cast<cliplistwindow::ClipList*> (clipListToolWindow->getContentComponent()) : nullptr;
    const auto with = list != nullptr ? list->chosen() : std::optional<tonkori::cliplist::Entry>();
    if (! with) { statusBar.flashMessage ("Choose the clip or file to put in, in Window > Clip List, then Replace"); if (list == nullptr) showClipList(); return; }
    int done = 0;
    edit->getUndoManager().beginNewTransaction ("Replace clip");
    for (auto* c : getSelectedClips())
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (c); ac != nullptr && ac->itemID != with->clip)
            if (tonkori::cliplist::replace (*ac, *with, &edit->getUndoManager())) ++done;
    statusBar.flashMessage (done == 0 ? juce::String ("Select the clips to replace on the timeline first")
                                      : juce::String (done) + (done == 1 ? " clip now plays " : " clips now play ") + with->name + ", in place, with its fades and gain");
}


void MainComponent::showLibraryMenu (const juce::String& kind, const juce::String& header, std::function<void (juce::ValueTree)> apply)
{
    if (edit == nullptr) return;
    namespace lib = tonkori::library;
    // each item: from this session's library, or from the shared folder (copied into the session first)
    auto run = [safe = juce::Component::SafePointer<MainComponent> (this), apply] (std::function<juce::ValueTree (te::Edit&, juce::String&)> getItem)
    {
        if (safe == nullptr || safe->edit == nullptr) return;
        juce::String error;
        auto item = getItem (*safe->edit, error);
        if (! item.isValid()) { safe->statusBar.flashMessage ("Library: " + error); return; }
        apply (item);
    };
    juce::PopupMenu m;
    m.addSectionHeader (header);
    juce::StringArray names;
    for (auto& v : lib::items (*edit, kind))
    {
        names.add (v[lib::nameProp].toString());
        const auto id = v[lib::idProp].toString();
        m.addItem (v[lib::nameProp].toString(), [run, id] { run ([id] (te::Edit& e, juce::String& err) { auto it = lib::find (e, id); if (! it.isValid()) err = "that item is gone"; return it; }); });
    }
    bool sharedAny = false;
    for (auto& f : lib::sharedFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + lib::fileExtension))
    {
        if (names.contains (f.getFileNameWithoutExtension())) continue;
        auto xml = juce::parseXMLIfTagMatches (f, lib::itemType.toString());
        if (xml == nullptr || xml->getStringAttribute (lib::kindProp.toString()) != kind) continue;
        if (! sharedAny) { m.addSeparator(); sharedAny = true; }
        m.addItem (f.getFileNameWithoutExtension() + "  (shared library)", [run, f] { run ([f] (te::Edit& e, juce::String& err)
        {
            e.getUndoManager().beginNewTransaction ("Library item");
            return lib::importItem (e, f, &e.getUndoManager(), &err);
        }); });
    }
    if (names.isEmpty() && ! sharedAny) m.addItem ("Nothing of this kind in the library yet", false, false, [] {});
    if (auto& h = librarymenu::hook()) { h (m); return; }
    m.showMenuAsync ({});
}

void MainComponent::saveToLibraryAsked (const juce::String& kind, const juce::String& title, const juce::String& what, bool askAutomation,
                                        std::function<juce::ValueTree (bool)> makePayload)
{
    if (edit == nullptr) return;
    auto* aw = new juce::AlertWindow (title, "Saves " + what + " to this session's library and to " + tonkori::library::sharedFolder().getFullPathName()
                                      + ", so other sessions can recall it.", juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", title.fromFirstOccurrenceOf ("Save ", false, false) + " " + juce::String (tonkori::library::items (*edit, kind).size() + 1), "Name");
    if (askAutomation) aw->addComboBox ("auto", { "Without automation", "With its automation" }, "Automation");
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), aw, kind, askAutomation, makePayload] (int ok)
    {
        if (ok == 0 || safe == nullptr || safe->edit == nullptr) return;
        auto& e = *safe->edit;
        const bool withAuto = askAutomation && aw->getComboBoxComponent ("auto")->getSelectedItemIndex() == 1;
        auto payload = makePayload (withAuto);
        if (! payload.isValid()) return;
        e.getUndoManager().beginNewTransaction ("Save to library");
        auto item = tonkori::library::add (e, kind, aw->getTextEditorContents ("name").trim(), payload, &e.getUndoManager());
        const auto shared = tonkori::library::exportItem (e, item, tonkori::library::sharedFolder());
        safe->statusBar.flashMessage ("Saved " + item[tonkori::library::nameProp].toString() + (shared.existsAsFile() ? " to the library (this session and the shared folder)" : " to this session's library"));
    }), true);
}

void MainComponent::showInsertFromLibrary()
{
    if (edit == nullptr) return;
    auto* target = dynamic_cast<te::AudioTrack*> (getTargetTrack());
    if (target == nullptr) { statusBar.flashMessage ("Select the track the clips should start on"); return; }
    const auto at = cursor();
    showLibraryMenu (tonkori::clipgroups::libraryKind, "Insert at the insert marker, from " + target->getName() + " down",
                     [this, at, trackId = target->itemID] (juce::ValueTree item)
    {
        if (edit == nullptr) return;
        auto* track = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit, trackId));
        if (track == nullptr) return;
        edit->getUndoManager().beginNewTransaction ("Insert from library");
        auto made = tonkori::clipgroups::insertPayload (*edit, tonkori::library::payloadOf (item), at, *track, &edit->getUndoManager());
        te::SelectableList sel;
        for (auto* c : made) sel.add (c);
        selectionManager.select (sel);
        statusBar.flashMessage (item[tonkori::library::nameProp].toString() + ": " + juce::String (made.size()) + " clips inserted, grouped");
        if (view) view->changed();
    });
}

void MainComponent::showGroupsWindow()
{
    if (edit == nullptr) return;
    if (groupsListWindow == nullptr)
    {
        auto* list = new groupswindow::GroupsList (*edit, selectionManager, [this] { if (view) view->changed(); });
        groupsListWindow = std::make_unique<ToolWindow> ("Groups", list, true, commandManager.getKeyMappings());
    }
    groupsListWindow->setVisible (! groupsListWindow->isVisible());
    if (groupsListWindow->isVisible()) groupsListWindow->toFront (true);
}

void MainComponent::newLinkGroupFromSelection()
{
    if (edit == nullptr) return;
    juce::Array<te::AudioTrack*> tracks;
    for (auto* t : selectedOrClipTracks()) if (! tonkori::groups::isBasic (*t)) tracks.add (t);
    if (tracks.size() < 2) { statusBar.flashMessage ("Select two or more tracks to group (click a header, Shift-click for more)"); return; }
    auto* aw = new juce::AlertWindow ("New group", juce::String (tracks.size()) + " tracks. A mix group moves their faders, mute, solo and record arm together; "
                                      "an edit group selects and edits them together. Window > Groups turns each link on or off.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", "Group " + juce::String (tonkori::links::groups (*edit).size() + 1), "Name");
    aw->addComboBox ("kind", { "Mix and edit", "Mix (volume, mute, solo, record arm)", "Edit (selection and edits)" }, "Links");
    aw->addButton ("Group", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::StringArray ids;
    for (auto* t : tracks) ids.add (t->itemID.toString());
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), aw, ids] (int ok)
    {
        if (ok == 0 || safe == nullptr || safe->edit == nullptr) return;
        auto& e = *safe->edit;
        juce::Array<te::AudioTrack*> chosen;
        for (auto& id : ids) if (auto* t = dynamic_cast<te::AudioTrack*> (e.trackCache.findItem (te::EditItemID::fromVar (id)))) chosen.add (t);
        tonkori::links::NewGroup spec;
        spec.name = aw->getTextEditorContents ("name").trim();
        const int kind = aw->getComboBoxComponent ("kind")->getSelectedItemIndex();
        spec.gain = spec.mute = spec.solo = spec.arm = kind != 2;
        spec.edit = kind != 1;
        e.getUndoManager().beginNewTransaction ("New group");
        auto g = tonkori::links::create (e, chosen, spec, &e.getUndoManager());
        safe->statusBar.flashMessage (g[tonkori::links::nameProp].toString() + ": " + juce::String (chosen.size()) + " tracks linked ("
                                      + (kind == 0 ? "mix and edit" : kind == 1 ? "mix" : "edit") + "). Track > Suspend All Groups to move one on its own.");
        if (safe->view) safe->view->changed();
    }), true);
}

void MainComponent::showTrackList()
{
    if (edit == nullptr) return;
    if (trackListWindow == nullptr)
    {
        auto* list = new tracklistwindow::TrackList (*edit, [this] { if (view) view->changed(); });
        trackListWindow = std::make_unique<ToolWindow> ("Track List", list, true, commandManager.getKeyMappings());
    }
    trackListWindow->setVisible (! trackListWindow->isVisible());
    if (trackListWindow->isVisible()) trackListWindow->toFront (true);
}

namespace markerlist
{
    /** Marker list (Pro Tools memory locations / Pyramix markers tab). */
    class MarkerList : public juce::Component, private juce::TableListBoxModel, private juce::Timer
    {
    public:
        MarkerList (te::Edit& e, tui::ViewState& v) : edit (e), vs (v)
        {
            table.setModel (this);
            table.getHeader().addColumn ("#", 1, 40);
            table.getHeader().addColumn ("Name", 2, 220);
            table.getHeader().addColumn ("Position", 3, 140);
            table.setColour (juce::ListBox::backgroundColourId, tui::colours::bg);
            table.setMultipleSelectionEnabled (false);
            addAndMakeVisible (table);
            add.setButtonText ("+ Add at insert marker");
            add.onClick = [this]
            {
                edit.getUndoManager().beginNewTransaction ("Add marker");
                edit.ensureMarkerTrack();
                auto& mm = edit.getMarkerManager();
                const int n = mm.getNextUniqueID();
                if (auto m = mm.createMarker (n, vs.insertMarker, te::TimeDuration(), nullptr)) m->setName ("Marker " + juce::String (n));
                vs.changed();
            };
            addAndMakeVisible (add);
            del.setButtonText ("Delete");
            del.onClick = [this]
            {
                if (auto m = markers()[table.getSelectedRow()]) { edit.getUndoManager().beginNewTransaction ("Delete marker"); m->removeFromParent(); vs.changed(); }
            };
            addAndMakeVisible (del);
            setSize (420, 360);
            startTimerHz (4);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            auto b = r.removeFromBottom (28);
            add.setBounds (b.removeFromLeft (190));
            b.removeFromLeft (6);
            del.setBounds (b.removeFromLeft (90));
            r.removeFromBottom (6);
            table.setBounds (r);
        }

    private:
        te::Edit& edit;
        tui::ViewState& vs;
        juce::TableListBox table;
        juce::TextButton add, del;
        int lastCount = -1;

        juce::ReferenceCountedArray<te::MarkerClip> markers() const
        {
            auto m = edit.getMarkerManager().getMarkers();
            std::sort (m.begin(), m.end(), [] (auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
            return m;
        }

        int getNumRows() override { return markers().size(); }

        void paintRowBackground (juce::Graphics& g, int, int, int, bool selected) override
        {
            g.fillAll (selected ? tui::colours::accent.withAlpha (0.35f) : tui::colours::bg);
        }

        void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
        {
            auto m = markers()[row];
            if (m == nullptr) return;
            g.setColour (tui::colours::text);
            g.setFont (col == 3 ? tui::mono (12.0f) : tui::font (12.5f));
            const auto text = col == 1 ? juce::String (m->getMarkerID()) : (col == 2 ? m->getName() : vs.format (m->getPosition().getStart()));
            g.drawText (text, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
        }

        void cellDoubleClicked (int row, int col, const juce::MouseEvent&) override
        {
            auto m = markers()[row];
            if (m == nullptr) return;
            if (col == 2)
            {
                auto* aw = new juce::AlertWindow ("Rename marker", {}, juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor ("name", m->getName());
                aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                te::Clip::Ptr keep (m.get());
                tonkori::ui::focusField (*aw, "name");
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, keep] (int r)
                {
                    if (r == 1 && keep) { edit.getUndoManager().beginNewTransaction ("Rename marker"); keep->setName (aw->getTextEditorContents ("name")); }
                }), true);
                return;
            }
            vs.insertMarker = m->getPosition().getStart();
            edit.getTransport().setPosition (vs.insertMarker);
            vs.changed();
        }

        void deleteKeyPressed (int row) override
        {
            if (auto m = markers()[row]) { edit.getUndoManager().beginNewTransaction ("Delete marker"); m->removeFromParent(); vs.changed(); }
        }

        void timerCallback() override { table.updateContent(); table.repaint(); }
    };
}

void MainComponent::showMarkerList()
{
    if (edit == nullptr || view == nullptr) return;
    if (markerWindow == nullptr)
        markerWindow = std::make_unique<ToolWindow> ("Markers", new markerlist::MarkerList (*edit, *view), true, commandManager.getKeyMappings());
    markerWindow->setVisible (! markerWindow->isVisible());
    if (markerWindow->isVisible()) markerWindow->toFront (true);
}

//==============================================================================
// Video
double MainComponent::getVideoOffsetMs()
{
    return edit ? tonkori::video::SessionVideo::get (*edit).syncOffsetMs : 0.0;
}

void MainComponent::setVideoOffsetMs (double ms)
{
    if (edit == nullptr) return;
    auto v = tonkori::video::SessionVideo::get (*edit);
    if (! v.isValid()) return;
    v.syncOffsetMs = juce::jlimit (-2000.0, 2000.0, ms);
    tonkori::video::SessionVideo::set (*edit, v);
}

void MainComponent::importVideo()
{
    if (edit == nullptr) return;
    chooser = makeChooser ("Import video", juce::File::getSpecialLocation (juce::File::userMoviesDirectory),
                                                   tonkori::video::fileExtensions().joinIntoString (";"));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) importVideoFile (fc.getResult()); });
}

void MainComponent::importVideoFile (const juce::File& f)
{
    if (edit == nullptr) return;
    juce::String err;
    auto vf = tonkori::video::VideoFile::open (f, err);
    if (vf == nullptr || ! vf->getInfo().hasVideo)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Video import", err.isNotEmpty() ? err : "No picture stream in " + f.getFileName());
        return;
    }
    const auto info = vf->getInfo();

    juce::StringArray sounds;                            // "6 channels (L R C LFE Ls Rs)", a stream each
    for (auto& a : info.audio)
        sounds.add (a.channels == 1 ? juce::String ("mono") : a.channels == 2 ? juce::String ("stereo") : juce::String (a.channels) + " channels"
                    + (a.names.isEmpty() || a.names[0] == "1" ? juce::String() : " (" + a.names.joinIntoString (" ") + ")"));
    auto* aw = new juce::AlertWindow ("Import Video", f.getFileName() + "\n" + info.describe() + (sounds.isEmpty() ? juce::String() : "\nSound: " + sounds.joinIntoString (", ")),
                                      juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("at", { "At session start (0)", "At the insert marker" });
    // its sound: a track for each stream, or its channels on tracks of their own (the choice only where there is one)
    std::vector<int> soundWays;                          // each choice after "Picture only": 0 a track a stream, 1 front pair in stereo, 2 all in mono
    juce::StringArray audioChoices { "Picture only" };
    if (! info.audio.empty())
    {
        int channels = 0, most = 0, pairTracks = 0;
        for (auto& a : info.audio)
        {
            channels += a.channels;
            most = juce::jmax (most, a.channels);
            pairTracks += juce::jmax (1, (int) tonkori::channelnames::parts (a.names, tonkori::channelnames::Split::frontPair).size());
        }
        const int streams = (int) info.audio.size();
        audioChoices.add (streams == 1 ? juce::String ("Its sound on one track") : "Its sound on " + juce::String (streams) + " tracks, one a stream");
        soundWays.push_back (0);
        if (most > 2 && pairTracks < channels)
        {
            audioChoices.add ("L and R in stereo, the rest in mono: " + juce::String (pairTracks) + " tracks");
            soundWays.push_back (1);
        }
        if (most > 1)
        {
            audioChoices.add ("Every channel in mono: " + juce::String (channels) + " tracks");
            soundWays.push_back (2);
        }
    }
    aw->addComboBox ("audio", audioChoices);
    // a sound of more than two channels goes onto tracks of its own unless asked otherwise: on one track, a stereo output plays its first two and no more
    const bool surround = std::any_of (info.audio.begin(), info.audio.end(), [] (const auto& a) { return a.channels > 2; });
    if (! info.audio.empty()) aw->getComboBoxComponent ("audio")->setSelectedItemIndex (surround ? 2 : 1);
    aw->addButton ("Import", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, f, info, soundWays] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const double start = aw->getComboBoxComponent ("at")->getSelectedItemIndex() == 1 ? insertMarker().inSeconds() : 0.0;
        const int sound = aw->getComboBoxComponent ("audio")->getSelectedItemIndex() - 1;
        const bool withAudio = sound >= 0 && sound < (int) soundWays.size();

        edit->getUndoManager().beginNewTransaction ("Import video");
        // the picture and all its tracks are one step, however long its sound takes to write
        te::Edit::UndoTransactionInhibitor oneStep (*edit);
        juce::StringArray placed, failed;
        tonkori::video::SessionVideo sv;
        sv.file = f;
        sv.start = start;
        tonkori::video::SessionVideo::set (*edit, sv);
        attachSessionVideo();

        if (withAudio)
        {
            const double rate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
            for (size_t i = 0; i < info.audio.size(); ++i)
            {
                auto dest = getSessionAudioFolder().getNonexistentChildFile (f.getFileNameWithoutExtension() + " audio " + juce::String ((int) i + 1), ".wav", false);
                struct Job : public tonkori::ProgressWindow
                {
                    Job (juce::File s, juce::File d, int idx, double rt) : ProgressWindow ("Extracting audio from video...", true, true), src (s), dst (d), index (idx), rate (rt) {}
                    void run() override
                    {
                        juce::String e;
                        auto v = tonkori::video::VideoFile::open (src, e);
                        ok = v != nullptr && v->extractAudio (index, dst, rate, [this] (double p) { setProgress (p); return ! threadShouldExit(); }, error);
                        if (v == nullptr) error = e;
                    }
                    juce::File src, dst; int index; double rate; bool ok = false; juce::String error;
                };
                Job job (f, dest, info.audio[i].index, rate);
                if (! tonkori::runCancellable (job))
                {
                    dest.deleteFile();                       // the unfinished extraction; the picture stays (Undo removes it)
                    cancelledSo ("Audio extraction");
                    break;
                }
                if (! job.ok) { dest.deleteFile(); failed.add (info.audio.size() > 1 ? "stream " + juce::String ((int) i + 1) + " (" + job.error + ")" : job.error); continue; }

                const int how = soundWays[(size_t) sound];
                const auto movie = f.getFileNameWithoutExtension();
                const auto name = movie + (info.audio.size() > 1 ? " A" + juce::String ((int) i + 1) : how == 0 || info.audio[i].channels < 2 ? juce::String (" audio") : juce::String());
                const auto what = placeMovieSound (dest, name, te::TimePosition::fromSeconds (start), how);
                if (what.isNotEmpty()) placed.addIfNotAlreadyThere (what);
            }
        }
        saveCurrentEdit();
        showVideoWindow();
        statusBar.flashMessage ("Video: " + info.describe() + (placed.isEmpty() ? juce::String() : ". Its sound: " + placed.joinIntoString ("; ")));
        // (it was said in the status bar, and written over at once by the line above)
        if (! failed.isEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Some of the movie's sound did not come in",
                                                    f.getFileName() + ": " + failed.joinIntoString ("; ") + ".\n\nThe picture" + (failed.size() < (int) info.audio.size() ? " and the rest of its sound are" : " is") + " in the session.");
    }), true);
}

void MainComponent::attachSessionVideo()
{
    videoThumbs = nullptr;
    if (edit == nullptr || view == nullptr) return;
    auto sv = tonkori::video::SessionVideo::get (*edit);
    auto& v = view->video;
    v = {};
    if (! sv.isValid()) { if (arrange) arrange->repaint(); return; }

    juce::String err;
    auto vf = tonkori::video::VideoFile::open (sv.file, err);
    if (vf == nullptr) { statusBar.flashMessage ("Video missing or unreadable: " + sv.file.getFileName()); return; }
    const auto info = vf->getInfo();

    videoThumbs = std::make_unique<tui::ThumbnailCache> (sv.file);
    juce::Component::SafePointer<MainComponent> safe (this);
    videoThumbs->onReady = [safe] { if (safe && safe->arrange) safe->arrange->repaint(); };

    v.present = true;
    v.start = sv.start;
    v.length = info.durationSec;
    v.fps = info.fps;
    v.aspect = info.height > 0 ? (double) info.width / info.height : 16.0 / 9.0;
    v.name = sv.file.getFileName() + "  " + juce::String (info.width) + "x" + juce::String (info.height) + " " + juce::String (info.fps, 2) + " fps";
    v.thumbAt = [safe] (double s) { return safe && safe->videoThumbs ? safe->videoThumbs->get (s) : juce::Image(); };
    v.setStart = [safe] (double ns)
    {
        if (safe == nullptr || safe->edit == nullptr) return;
        auto cur = tonkori::video::SessionVideo::get (*safe->edit);
        cur.start = ns;
        tonkori::video::SessionVideo::set (*safe->edit, cur);
        safe->view->video.start = ns;
    };
    v.openWindow = [safe] { if (safe) safe->showVideoWindow(); };
    v.remove = [safe] { if (safe) safe->removeVideo(); };
    v.spot = [safe] { if (safe) safe->spotVideo(); };
    if (arrange) { arrange->resized(); arrange->repaint(); }
    view->changed();
}

void MainComponent::showVideoWindow()
{
    if (edit == nullptr || ! view || ! view->video.present) { statusBar.flashMessage ("No video in this session: File > Import Video"); return; }
    if (videoWindow == nullptr)
    {
        auto sv = tonkori::video::SessionVideo::get (*edit);
        juce::Component::SafePointer<MainComponent> safe (this);
        auto* panel = new tui::VideoPanel (*edit, sv.file,
                                           [safe] { return safe && safe->view ? safe->view->video.start : 0.0; },
                                           [safe] { return safe ? safe->getVideoOffsetMs() : 0.0; },
                                           [safe] { return safe ? safe->insertMarker() : te::TimePosition(); });
        videoWindow = std::make_unique<ToolWindow> ("Video - " + sv.file.getFileName(), panel, true, commandManager.getKeyMappings());
        videoWindow->setResizeLimits (320, 200, 7680, 4400);
        videoWindow->setAlwaysOnTop (true);
    }
    videoWindow->setVisible (! videoWindow->isVisible());
}

void MainComponent::spotVideo()
{
    if (edit == nullptr || ! view->video.present) return;
    auto* aw = new juce::AlertWindow ("Spot video", "Timeline position of the first frame", juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("start", view->format (te::TimePosition::fromSeconds (view->video.start)));
    aw->addButton ("Spot", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        if (auto t = view->parse (aw->getTextEditorContents ("start")))
        {
            edit->getUndoManager().beginNewTransaction ("Spot video");
            if (view->video.setStart) view->video.setStart (t->inSeconds());
            view->changed();
        }
    }), true);
}

void MainComponent::removeVideo()
{
    if (edit == nullptr) return;
    edit->getUndoManager().beginNewTransaction ("Remove video");
    videoWindow = nullptr;
    tonkori::video::SessionVideo::clear (*edit);
    attachSessionVideo();
    if (arrange) arrange->resized();
}

bool MainComponent::renderSourcesReady (const juce::String& what)
{
    if (edit == nullptr) return false;
    if (spectralKeeper != nullptr && ! spectralKeeper->finish (60000))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, what, "A spectral edit is still being made. Nothing was rendered. Try again in a moment.");
        return false;
    }
    const auto missing = tonkori::renderready::waitFor (*edit, true);
    if (missing.isEmpty()) return true;
    if (! tonkori::progressWasCancelled())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, what,
            "These clips' reversed or stretched audio is still being made: " + missing.joinIntoString (", ")
            + ". Nothing was rendered. Try again in a moment.");
    return false;
}

juce::File MainComponent::renderRange (te::TimeRange range, const juce::File& dest, int bits, juce::Array<te::Track*> tracks, bool masterPlugins,
                                      tonkori::dither::Shape shape, int targetRate, bool byThemselves)
{
    if (! renderSourcesReady ("Render")) return {};
    // Rendered in 32-bit float; a shorter word length is made by Tonkori's redither (TPDF, with
    // optional noise shaping), so the export matches the Redither processor exactly.
    const auto floatFile = bits < 32 ? dest.getSiblingFile (dest.getFileNameWithoutExtension() + ".float-render.wav") : dest;
    tracks = tonkori::solo::withoutListenBus (tracks);
    te::Renderer::Parameters p (*edit);
    if (byThemselves) for (auto* t : tracks) p.tracksByThemselves.add (t->itemID);
    const tonkori::power::WithFeeders through (tracks);              // what goes into them is heard through them
    p.tracksToDo = te::toBitSet (tracks);
    p.destFile = floatFile;
    p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.ditheringEnabled = false;
    p.sampleRateForAudio = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    p.blockSizeForAudio = 512;
    p.time = range;
    p.usePlugins = true;
    p.useMasterPlugins = masterPlugins;
    p.canRenderInMono = false;
    dest.deleteFile();
    floatFile.deleteFile();
    // Each step has Cancel (and Esc). A cancel at any step leaves no file behind, and
    // tonkori::progressWasCancelled() tells the caller it was the user, not a failure.
    auto out = te::Renderer::renderToFile ("Rendering " + dest.getFileName(), p);
    if (tonkori::progressWasCancelled()) { floatFile.deleteFile(); dest.deleteFile(); return {}; }
    if (out.existsAsFile() && targetRate > 0 && std::abs (p.sampleRateForAudio - targetRate) > 0.5)
    {
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;
        const auto converted = dest.getSiblingFile (dest.getFileNameWithoutExtension() + ".src-render.wav");
        const bool ok = tonkori::runWithProgress ("Converting to " + juce::String (targetRate / 1000.0, 1) + " kHz...",
                                                  [&] (std::function<bool (double)> progress) { return tonkori::src::resampleFile (out, converted, targetRate, fm, progress); });
        out.deleteFile();
        if (! ok) { converted.deleteFile(); dest.deleteFile(); return {}; }
        if (bits >= 32)
        {
            dest.deleteFile();
            converted.moveFileTo (dest);
            return dest;
        }
        out = converted;
    }
    if (bits >= 32 || ! out.existsAsFile()) return out;
    auto& readers = engine.getAudioFileFormatManager().readFormatManager;
    const bool ok = tonkori::runWithProgress ("Writing " + juce::String (bits) + "-bit " + dest.getFileName() + "...",
                                              [&] (std::function<bool (double)> progress) { return tonkori::dither::requantiseFile (out, dest, bits, shape, readers, progress); });
    out.deleteFile();
    if (! ok) dest.deleteFile();
    return ok ? dest : juce::File();
}

void MainComponent::exportVideo()
{
    if (edit == nullptr || view == nullptr) return;
    auto sv = tonkori::video::SessionVideo::get (*edit);
    if (! sv.isValid()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export Video", "Import a video first (File > Import Video)."); return; }

    namespace V = tonkori::video;
    juce::String err;
    auto vf = V::VideoFile::open (sv.file, err);
    if (vf == nullptr) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export Video", err); return; }
    const auto info = vf->getInfo();

    std::vector<V::Codec> codecs;
    juce::StringArray codecLabels;
    for (int i = 0; i < V::codecNames().size(); ++i)
        if (V::isEncoderAvailable ((V::Codec) i)) { codecs.push_back ((V::Codec) i); codecLabels.add (V::codecNames()[i]); }

    auto* aw = new juce::AlertWindow ("Export Video", "Picture: " + info.describe() + "\nAudio: the mix through the master bus.", juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("codec", codecLabels, "Codec");
    for (int i = 0; i < (int) codecs.size(); ++i) if (codecs[(size_t) i] == V::Codec::proresHQ) aw->getComboBoxComponent ("codec")->setSelectedItemIndex (i);
    aw->addComboBox ("size", { "Source (" + juce::String (info.width) + "x" + juce::String (info.height) + ")", "8K 7680 wide", "UHD 3840 wide", "HD 1920 wide", "1280 wide", "Half size" }, "Resolution");
    aw->addComboBox ("audio", { "PCM 24-bit", "PCM 32-bit float", "AAC 320 kb/s (MP4)" }, "Audio");
    aw->addComboBox ("container", { "QuickTime .mov", "MXF (DNxHR, OP1a)" }, "DNxHR container");
    const bool hasSel = view->timeSelection.has_value();
    juce::StringArray ranges { "Length of the video" };
    if (hasSel) ranges.add ("Time selection");
    aw->addComboBox ("range", ranges, "Range");
    aw->addTextEditor ("tc", info.timecode.isNotEmpty() ? info.timecode : juce::String ("00:00:00:00"), "Start timecode");
    aw->addButton ("Choose File...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, codecs, info, sv, hasSel] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        V::ExportParams p;
        p.source = sv.file;
        p.videoStart = sv.start;
        p.codec = codecs[(size_t) juce::jmax (0, aw->getComboBoxComponent ("codec")->getSelectedItemIndex())];
        const int size = aw->getComboBoxComponent ("size")->getSelectedItemIndex();
        const double aspect = info.height > 0 ? (double) info.width / info.height : 16.0 / 9.0;
        auto widthFor = [&] (int w) { p.width = w; p.height = ((int) std::lround (w / aspect)) & ~1; };
        if (size == 1) widthFor (7680); else if (size == 2) widthFor (3840); else if (size == 3) widthFor (1920); else if (size == 4) widthFor (1280);
        else if (size == 5) widthFor ((info.width / 2) & ~1);
        const int audio = aw->getComboBoxComponent ("audio")->getSelectedItemIndex();
        p.audio = audio == 1 ? V::AudioFormat::pcm32f : (audio == 2 ? V::AudioFormat::aac320 : V::AudioFormat::pcm24);
        const bool useSel = hasSel && aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 1;
        p.rangeStart = useSel ? view->timeSelection->getStart().inSeconds() : sv.start;
        p.rangeEnd = useSel ? view->timeSelection->getEnd().inSeconds() : sv.start + info.durationSec;
        if (p.codec == V::Codec::sameAsSource) { p.rangeStart = sv.start; p.rangeEnd = sv.start + info.durationSec; }
        p.timecode = aw->getTextEditorContents ("tc").trim();
        const bool mxf = aw->getComboBoxComponent ("container")->getSelectedItemIndex() == 1;
        if (p.audio == V::AudioFormat::aac320 && V::containerFor (p.codec, false) != ".mp4") p.audio = V::AudioFormat::pcm24;

        auto ext = V::containerFor (p.codec, mxf);
        if (p.codec == V::Codec::sameAsSource) ext = sv.file.getFileExtension().isNotEmpty() ? sv.file.getFileExtension() : juce::String (".mov");
        auto start = dialogFolder (true);
        start.createDirectory();
        chooser = makeChooser ("Export video", start.getChildFile (exportName() + ext), "*" + ext);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, p, ext] (const juce::FileChooser& fc) mutable
        {
            auto out = fc.getResult();
            if (out == juce::File() || edit == nullptr) return;
            p.output = out.withFileExtension (ext);

            // 1. the mix for exactly the picture range
            auto wav = engine.getTemporaryFileManager().getTempFile ("video-mix.wav");
            p.audioWav = renderRange ({ te::TimePosition::fromSeconds (p.rangeStart), te::TimePosition::fromSeconds (p.rangeEnd) }, wav, 32, te::getAllTracks (*edit), true);
            if (! p.audioWav.existsAsFile()) { statusBar.flashMessage (tonkori::progressWasCancelled() ? "Video export cancelled" : "Mix render failed"); return; }

            // 2. picture + mix
            struct Job : public tonkori::ProgressWindow
            {
                Job (V::ExportParams pp) : ProgressWindow ("Exporting video...", true, true), params (pp) {}
                void run() override { ok = V::exportVideo (params, [this] (double x) { setProgress (x); return ! threadShouldExit(); }, error, &encoder); fallback = V::lastEncoderFallback(); }
                V::ExportParams params; bool ok = false; juce::String error, encoder, fallback;
            };
            Job job (p);
            const bool finished = tonkori::runCancellable (job);
            wav.deleteFile();
            if (! finished) { p.output.deleteFile(); statusBar.flashMessage ("Video export cancelled: the unfinished file was removed"); return; }
            if (! job.ok) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Video export failed", job.error); return; }
            const bool deep = job.encoder == "prores_videotoolbox";
            statusBar.flashMessage ("Exported " + p.output.getFileName() + "  (" + V::codecNames()[(int) p.codec]
                                    + (p.codec == V::Codec::prores4444 || p.codec == V::Codec::prores4444XQ
                                         ? (deep ? ", 12-bit, Apple's encoder" : ", 10-bit" + (job.fallback.isNotEmpty() ? " (Apple's encoder: " + job.fallback.fromFirstOccurrenceOf ("declined: ", false, false) + ")" : juce::String()))
                                         : juce::String()) + ")");
        });
    }), true);
}

void MainComponent::exportStems()
{
    if (edit == nullptr || view == nullptr) return;
    const auto length = edit->getLength();
    if (length <= te::TimeDuration()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export Stems", "The session is empty."); return; }

    const bool hasRange = view->timeSelection.has_value();
    auto* aw = new juce::AlertWindow ("Export Stems", "One file per track, post-fader and post-insert, time-aligned from the same start.\n"
                                      "A stem is what comes out of its track, with whatever plays or sends into it.\n"
                                      "Without master processing, the stems of what plays to the master sum exactly to the mix (null-tested).", juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("which", { "All audio tracks", "All tracks and buses", "Selected tracks", "What plays to the master" }, "Tracks");
    aw->addComboBox ("format", { "WAV 32-bit float", "WAV 24-bit", "WAV 16-bit" }, "Format");
    aw->addComboBox ("dither", tonkori::dither::shapeNames(), "Dither (24 / 16-bit)");
    aw->getComboBoxComponent ("dither")->setSelectedItemIndex (props().getIntValue ("tkExportDither", 1), juce::dontSendNotification);
    aw->addComboBox ("master", { "Without master bus processing", "Through master bus processing" }, "Master");
    aw->addComboBox ("files", { "One file per track", "One multichannel file: the stems in track order, each its own channels" }, "Files");
    aw->getComboBoxComponent ("files")->setSelectedItemIndex (props().getBoolValue ("tkStemsOneFile", false) ? 1 : 0, juce::dontSendNotification);
    aw->addComboBox ("range", hasRange ? juce::StringArray { "Time selection", "Whole session" } : juce::StringArray { "Whole session" }, "Range");
    aw->addButton ("Choose Folder...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, hasRange] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const int which = aw->getComboBoxComponent ("which")->getSelectedItemIndex();
        const int fmt = aw->getComboBoxComponent ("format")->getSelectedItemIndex();
        const bool master = aw->getComboBoxComponent ("master")->getSelectedItemIndex() == 1;
        const bool useRange = hasRange && aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 0;
        const bool oneFile = aw->getComboBoxComponent ("files")->getSelectedItemIndex() == 1;
        props().setValue ("tkStemsOneFile", oneFile);
        const int bits = fmt == 0 ? 32 : (fmt == 1 ? 24 : 16);
        const int ditherIdx = aw->getComboBoxComponent ("dither")->getSelectedItemIndex();
        props().setValue ("tkExportDither", ditherIdx);
        const auto shape = (tonkori::dither::Shape) juce::jlimit (0, 5, ditherIdx);
        const te::TimeRange range = useRange ? *view->timeSelection : te::TimeRange (0_tp, te::TimePosition::fromSeconds (edit->getLength().inSeconds()));

        juce::Array<te::Selectable::WeakRef> tracks;    // may be deleted while the dialog is open
        for (auto* t : te::getAudioTracks (*edit))
        {
            if (t == tonkori::solo::listenBus (*edit)) continue;          // the Solo Listen bus is never a stem
            if (tonkori::links::isVca (*t) || tonkori::groups::isBasic (*t)) continue;     // nothing plays through these
            const bool bus = tonkori::routing::isBus (*t) || tonkori::groups::isGroup (*t);
            if (which == 0 && ! bus) tracks.add (t);
            if (which == 1) tracks.add (t);
            if (which == 3 && tonkori::routing::playingToTheMaster (*edit).contains (t)) tracks.add (t);
            if (which == 2 && getSelectedTracks().contains (t)) tracks.add (t);
        }
        if (tracks.isEmpty()) { statusBar.flashMessage ("No tracks to export"); return; }

        auto start = dialogFolder (true);
        start.createDirectory();
        chooser = makeChooser ("Folder for stems", start, "*");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this, tracks, bits, master, range, shape, oneFile] (const juce::FileChooser& fc)
        {
            auto dir = fc.getResult();
            if (! dir.isDirectory() || edit == nullptr) return;
            auto folder = dir.getNonexistentChildFile (exportName() + " stems", {}, false);
            folder.createDirectory();
            int done = 0, idx = 1;
            bool cancelled = false;
            std::vector<tonkori::stempoly::Stem> parts;
            const auto partsDir = folder.getChildFile (".stems in progress");
            if (oneFile) partsDir.createDirectory();
            for (auto& ref : tracks)
            {
                auto* t = dynamic_cast<te::AudioTrack*> (ref.get());
                if (t == nullptr || &t->edit != edit.get()) continue;
                const auto trackName = t->getName();        // read before the render: the track itself isn't touched after it
                auto name = juce::String (idx++).paddedLeft ('0', 2) + " " + juce::File::createLegalFileName (trackName);
                auto f = renderRange (range, (oneFile ? partsDir : folder).getChildFile (exportName() + " - " + name + ".wav"), bits, { t }, master, shape);
                if (f.existsAsFile()) { ++done; parts.push_back ({ trackName, f }); }
                if (tonkori::progressWasCancelled()) { cancelled = true; break; }       // Cancel stops the whole export
            }
            if (oneFile)
            {
                // the stems, already at their word length and dither, side by side in one file; the order goes in its metadata
                juce::StringArray order;
                if (! cancelled && ! parts.empty())
                {
                    juce::String desc = "Stems in channel order: ";
                    for (size_t i = 0; i < parts.size(); ++i) desc << (i > 0 ? ", " : "") << parts[i].name;
                    const auto out = folder.getChildFile (exportName() + " stems.wav");
                    order = tonkori::stempoly::combine (parts, out, bits, engine.getAudioFileFormatManager().readFormatManager, desc);
                }
                partsDir.deleteRecursively();
                if (cancelled || order.isEmpty())
                {
                    folder.deleteRecursively();
                    statusBar.flashMessage (cancelled ? "Stem export cancelled: nothing written" : "The multichannel stem file could not be written");
                    return;
                }
                statusBar.flashMessage ("Exported " + juce::String ((int) parts.size()) + " stems in one " + juce::String (order.size()) + "-channel file: " + order.joinIntoString (", "));
                tonkori::reveal (folder);
                return;
            }
            if (cancelled && done == 0)
            {
                folder.deleteRecursively();          // the empty folder this export made
                statusBar.flashMessage ("Stem export cancelled: nothing written");
                return;
            }
            statusBar.flashMessage ((cancelled ? "Stem export cancelled after " : "Exported ") + juce::String (done) + " stem" + (done == 1 ? "" : "s")
                                    + (cancelled ? " (kept in " : " to ") + folder.getFileName() + (cancelled ? ")" : ""));
            tonkori::reveal (folder);
        });
    }), true);
}

//==============================================================================
// Editing commands
juce::Array<te::Clip*> MainComponent::clipsForCommand() const
{
    auto clips = getSelectedClips();
    if (! clips.isEmpty() || edit == nullptr) return clips;
    const auto pos = cursor();
    auto tracks = getSelectedTracks();
    for (auto* t : te::getClipTracks (*edit))
        if (tracks.isEmpty() || tracks.contains (t))
            for (auto* c : mainClips (*t))
                if (c->getPosition().time.contains (pos)) clips.add (c);
    return clips;
}

void MainComponent::healSelection()
{
    if (edit == nullptr) return;
    int healed = 0;
    juce::Array<te::ClipTrack*> tracks;
    for (auto* c : clipsForCommand()) if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack())) tracks.addIfNotAlreadyThere (ct);

    for (auto* ct : tracks)
    {
        bool again = true;
        while (again)
        {
            again = false;
            auto clips = mainClips (*ct);
            for (auto* a : clips)
            {
                auto* wa = dynamic_cast<te::WaveAudioClip*> (a);
                if (wa == nullptr || ! (getSelectedClips().isEmpty() || getSelectedClips().contains (a))) continue;
                for (auto* b : clips)
                {
                    auto* wb = dynamic_cast<te::WaveAudioClip*> (b);
                    if (wb == nullptr || wb == wa) continue;
                    const auto pa = wa->getPosition(), pb = wb->getPosition();
                    const bool touching = std::abs ((pb.getStart() - pa.getEnd()).inSeconds()) < 1.0e-6;
                    const bool sameSource = wa->getOriginalFile() == wb->getOriginalFile() && wa->getSpeedRatio() == wb->getSpeedRatio()
                                            && wa->getGainDB() == wb->getGainDB() && wa->getIsReversed() == wb->getIsReversed();
                    const bool contiguous = std::abs ((pb.getOffset() - (pa.getOffset() + pa.getLength())).inSeconds()) < 1.0e-6;
                    if (touching && sameSource && contiguous)
                    {
                        const auto fadeOut = wb->getFadeOut();
                        const auto spec = tonkori::fades::getSpec (*wb, false);
                        wb->removeFromParent();
                        wa->setEnd (pb.getEnd(), true);
                        tonkori::fades::setLength (*wa, false, fadeOut);
                        if (fadeOut > te::TimeDuration()) tonkori::fades::setSpec (*wa, false, spec);
                        ++healed;
                        again = true;
                        break;
                    }
                }
                if (again) break;
            }
        }
    }
    statusBar.flashMessage (healed > 0 ? "Healed " + juce::String (healed) + " separation" + (healed > 1 ? "s" : "") : "Nothing to heal (clips must be adjacent pieces of the same audio)");
}

void MainComponent::trimToCursor (bool start)
{
    const auto pos = cursor();
    for (auto* c : clipsForCommand())
    {
        const auto p = c->getPosition();
        if (! p.time.contains (pos) || pos == p.getStart()) continue;
        if (start) c->setStart (pos, true, false);
        else c->setEnd (pos, true);
    }
}

void MainComponent::trimToSelection()
{
    if (view == nullptr || ! view->timeSelection) { statusBar.flashMessage ("Trim to selection needs a time selection"); return; }
    const auto r = *view->timeSelection;
    for (auto* t : getRangeTracks())
        if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
            for (auto* c : mainClips (*ct))
            {
                const auto p = c->getPosition();
                if (! p.time.overlaps (r)) continue;
                if (p.getStart() < r.getStart()) c->setStart (r.getStart(), true, false);
                if (c->getPosition().getEnd() > r.getEnd()) c->setEnd (r.getEnd(), true);
            }
}

void MainComponent::nudgeClipGain (double db)
{
    if (arrange != nullptr && arrange->layerLanes().louder (db)) return;                 // a stretch of one of the clip's layers is chosen
    for (auto* c : getSelectedAudioClips())
    {
        auto pts = tonkori::gainline::getPoints (*c);
        if (! pts.empty())
        {
            for (auto& pt : pts) pt.db += db;
            tonkori::gainline::setPoints (*c, pts);
        }
        else c->setGainDB (juce::jlimit (-100.0f, 24.0f, c->getGainDB() + (float) db));
    }
}

void MainComponent::openCrossfadeEditor (te::AudioClipBase& a, te::AudioClipBase& b)
{
    tonkori::xfade::Pair pr { &a, &b };
    if (! a.getPosition().time.overlaps (b.getPosition().time) && std::abs ((b.getPosition().getStart() - a.getPosition().getEnd()).inSeconds()) > 1e-6)
    {
        statusBar.flashMessage ("Those clips don't meet: the crossfade editor works on a cut or an overlap");
        return;
    }
    // A butt edit gets a short centred crossfade to start from.
    if (! a.getPosition().time.overlaps (b.getPosition().time))
    {
        edit->getUndoManager().beginNewTransaction ("Crossfade");
        tonkori::xfade::Params prm;
        prm.splice = b.getPosition().getStart().inSeconds();
        prm.length = 0.010;
        tonkori::xfade::apply (pr, prm);
    }
    auto ed = std::make_unique<tui::CrossfadeEditor> (*view, pr);
    auto area = arrange->getScreenBoundsOfClip (b).withWidth (40).translated (-20, 0);
    juce::CallOutBox::launchAsynchronously (std::move (ed), area, nullptr);
}

void MainComponent::openCrossfadeForSelection()
{
    auto clips = getSelectedAudioClips();
    if (clips.size() >= 2)
    {
        std::sort (clips.begin(), clips.end(), [] (auto* x, auto* y) { return x->getPosition().getStart() < y->getPosition().getStart(); });
        openCrossfadeEditor (*clips[0], *clips[1]);
        return;
    }
    if (clips.size() == 1)
    {
        auto* c = clips.getFirst();
        const bool nearStart = cursor() < c->getPosition().getStart() + c->getPosition().getLength() * 0.5;
        const int lane = tonkori::takes::laneOf (*c);
        if (nearStart) { if (auto* o = tonkori::xfade::findOutgoing (*c, lane)) { openCrossfadeEditor (*o, *c); return; } }
        else if (auto* i = tonkori::xfade::findIncoming (*c, lane)) { openCrossfadeEditor (*c, *i); return; }
        if (auto* o = tonkori::xfade::findOutgoing (*c, lane)) { openCrossfadeEditor (*o, *c); return; }
        if (auto* i = tonkori::xfade::findIncoming (*c, lane)) { openCrossfadeEditor (*c, *i); return; }
    }
    statusBar.flashMessage ("Select a clip next to a cut, or double-click an overlap");
}

void MainComponent::toggleLanesForSelection()
{
    auto tracks = getSelectedTracks();
    if (tracks.isEmpty() && edit) for (auto* t : te::getAudioTracks (*edit)) if (tonkori::takes::numLanes (*t) > 0) tracks.add (t);
    bool anyShown = false;
    for (auto* t : tracks) anyShown = anyShown || tonkori::takes::lanesShown (*t);
    for (auto* t : tracks) tonkori::takes::showLanes (*t, ! anyShown);
    if (view) view->changed();
}

void MainComponent::promoteSelectionToMain()
{
    int n = 0;
    for (auto* c : getSelectedClips())
        if (tonkori::takes::isTake (*c))
        {
            auto range = view && view->timeSelection ? *view->timeSelection : c->getPosition().time;
            if (tonkori::takes::promote (*c, range)) ++n;
        }
    statusBar.flashMessage (n > 0 ? "Comped from " + juce::String (n) + " take" + (n > 1 ? "s" : "") : "Select a clip on a take lane (show lanes with L)");
}

void MainComponent::addMarkerAtCursor()
{
    if (edit == nullptr) return;
    edit->ensureMarkerTrack();
    auto& mm = edit->getMarkerManager();
    const int n = mm.getNextUniqueID();
    if (auto m = mm.createMarker (n, cursor(), te::TimeDuration(), nullptr))
    {
        m->setName ("Marker " + juce::String (n));
        statusBar.flashMessage ("Marker " + juce::String (n) + " at " + view->format (cursor()));
    }
}

void MainComponent::jumpMarker (int direction)
{
    if (edit == nullptr) return;
    auto& mm = edit->getMarkerManager();
    const auto now = cursor();
    auto* m = direction > 0 ? mm.getNextMarker (now + te::TimeDuration::fromSeconds (1e-4))
                            : mm.getPrevMarker (now - te::TimeDuration::fromSeconds (1e-4));
    if (m != nullptr) locateLive (m->getPosition().getStart());
}

//==============================================================================
// View
void MainComponent::zoom (double factor)
{
    if (view == nullptr || arrange == nullptr) return;
    const float x = view->timeToX (cursor());
    const float w = (float) (arrange->getWidth() - tui::ArrangeView::headerWidth);
    view->easeZoom (view->pixelsPerSecond / factor, juce::jlimit (0.0f, w, x));   // Build 63: eased
}

void MainComponent::fitWidth()
{
    if (arrange) arrange->fitToSession();
}

void MainComponent::zoomToSelection()
{
    if (view == nullptr || arrange == nullptr) return;
    auto r = view->timeSelection ? view->timeSelection : clipSelectionRange();
    if (! r) return;

    previousView = std::make_pair (view->viewStart, view->pixelsPerSecond);
    const double w = arrange->getWidth() - tui::ArrangeView::headerWidth - 10;
    const double len = juce::jmax (0.01, r->getLength().inSeconds() * 1.1);
    view->pixelsPerSecond = w / len;
    view->viewStart = juce::jmax (0.0, r->getStart().inSeconds() - r->getLength().inSeconds() * 0.05);
    view->userMovedView();
    view->changed();
}

void MainComponent::zoomBack()
{
    if (view == nullptr || ! previousView) return;
    view->viewStart = previousView->first;
    view->pixelsPerSecond = previousView->second;
    view->userMovedView();
    previousView.reset();
    view->changed();
}

//==============================================================================
/** What the menus show may have changed: they are made again once things are quiet and no button of the mouse is down. It was
    done at once, for every step of a drag, a scroll or a zoom and every click: all twelve menus, five hundred commands, each
    time (a menu that is opened is made afresh as it opens, whatever has been done here). */
void MainComponent::menusSoon()
{
    menusWait.startTimer (150);
}
void MainComponent::MenusWait::timerCallback()
{
    if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return;          // (again in a moment)
    stopTimer();
    owner.commandManager.commandStatusChanged();
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (spectralCache != nullptr && source == spectralCache.get())
    {
        if (view) view->changed();
        return;
    }
    if (source == &engine.getDeviceManager())
    {
        configureInputs (false);                          // new device: enable its inputs, 32f takes
        updateTapChannels();
        applyMpeInputs();                                 // an MPE controller plugged in
    }

    if (edit != nullptr && source == &edit->getTransport())
    {
        // MPE: the transport started, perhaps inside a clip, after its configuration message: send it to the instruments
        // of the tracks with MPE clips again, so a synth reads the notes' channels and their bend range
        const bool playing = edit->getTransport().isPlaying();
        if (playing && ! transportWasPlaying)
            for (auto* t : tonkori::mpe::tracksPlayingMpe (*edit))
                for (auto& m : tonkori::mpe::configuration()) t->injectLiveMidiMessage (m, {});
        transportWasPlaying = playing;
    }

    if (view && source == view.get())
    {
        if (inspector && inspector->isVisible() != view->showInspector) resized();
        if (mixer && (mixer->isShowing() || mixerWindow != nullptr) != view->showMixer) placeMixer();
    }
    menusSoon();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    tui::material::fill (g, *this, getLocalBounds(), tui::colours::bg, tui::colours::schemeName);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    statusBar.setBounds (r.removeFromBottom (tui::textRoom (tui::measure::status)));
    if (toolbar) toolbar->setBounds (r.removeFromTop (tui::Toolbar::totalHeight));

    if (clipDock != nullptr && clipDock->isVisible())
    {
        // Live's clip view: the editor under the arrangement; Cmd-Opt-E makes it fill most of the window
        const int h = clipDockLarge ? juce::jmax (200, r.getHeight() - 120) : juce::jlimit (160, juce::jmax (200, r.getHeight() - 160), clipDockHeight);
        clipDock->setBounds (r.removeFromBottom (h));
    }
    else if (notesDock != nullptr && notesDock->isVisible())
        notesDock->setBounds (r.removeFromBottom (clipDockLarge ? juce::jmax (200, r.getHeight() - 120) : juce::jlimit (160, juce::jmax (200, r.getHeight() - 160), clipDockHeight)));
    if (view && mixer && mixer->getParentComponent() == this)
    {
        const bool docked = view->showMixer && mixerWindow == nullptr;
        mixer->setVisible (docked);
        if (docked) mixer->setBounds (r.removeFromBottom (juce::jmin (tui::measure::mixerDock, r.getHeight() / 2)));
    }
    if (view && inspector)
    {
        inspector->setVisible (view->showInspector);
        if (view->showInspector) inspector->setBounds (r.removeFromRight (tui::measure::inspector));
    }
    if (arrange) arrange->setBounds (r);
    skinLight.setBounds (0, 0, getWidth(), 3);
    skinLight.toFront (false);
    if (listenOverlay) listenOverlay->setBounds (getLocalBounds());
}

//==============================================================================
void MainComponent::getAllCommands (juce::Array<juce::CommandID>& c)
{
    for (auto& d : commandTable())
        c.add (d.id);
    // the macros, scripts and extension actions, each with a number of its own (so a key)
    if (scripting != nullptr)
        for (auto& a : scripting->dynamicActions())
            if (a.command != 0) c.addIfNotAlreadyThere (a.command);
}

void MainComponent::getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    if (tonkori::script::CommandNumbers::isDynamic (id)) { fillDynamicCommandInfo (id, info); return; }
    if (auto* d = findCommand (id))
    {
        info.setInfo (d->name, d->name, d->category, 0);
        for (auto& k : tonkori::keys::keysFor (keyProfile, d->name, d->keys))
            info.addDefaultKeypress (k.getKeyCode(), k.getModifiers());
    }
    if (id == Cmd::talkToClaude) info.flags |= juce::ApplicationCommandInfo::wantsKeyUpDownCallbacks;     // held: down listens, up sends

    if (edit == nullptr || view == nullptr) return;
    auto& t = edit->getTransport();

    switch (id)
    {
        // Every Mac app's status quo (the owner, 13 Dec): nothing enabled that would do nothing; Undo named for the action
        case Cmd::undo:
            info.setActive (edit->getUndoManager().canUndo());
            info.shortName = tonkori::savepoint::undoName (edit->getUndoManager(), false);
            break;
        case Cmd::redo:
            info.setActive (edit->getUndoManager().canRedo());
            info.shortName = tonkori::savepoint::undoName (edit->getUndoManager(), true);
            break;
        case Cmd::save:
            info.setActive (tonkori::savepoint::fileMenu (edit->hasChangedSinceSaved(), tonkori::session::editFile (*edit).existsAsFile()).save
                            || ! tonkori::session::editFile (*edit).existsAsFile());
            break;
        case Cmd::revertToSaved:
            info.setActive (tonkori::savepoint::fileMenu (edit->hasChangedSinceSaved(), tonkori::session::editFile (*edit).existsAsFile()).revert);
            break;
        case Cmd::cut: case Cmd::copy:
            info.setActive (! getSelectedClips().isEmpty() || (view->timeSelection && ! view->rangeTracks.isEmpty()));
            break;
        case Cmd::deleteSel:
            info.setActive (! getSelectedClips().isEmpty() || (view->timeSelection && ! view->rangeTracks.isEmpty())
                            || ! selectionManager.getItemsOfType<te::Track>().isEmpty());
            break;
        case Cmd::duplicate:
        {
            const bool tracks = ! selectionManager.getItemsOfType<te::Track>().isEmpty();
            const bool time = view->timeSelection && view->timeSelection->getLength() > te::TimeDuration();
            info.setActive (tonkori::duplicate::choose (view->trackFocus, tracks, time, ! getSelectedClips().isEmpty()) != tonkori::duplicate::What::none);
            break;
        }
        case Cmd::paste:         info.setActive (te::Clipboard::getInstance()->hasContentWithType<te::Clipboard::Clips>()); break;
        case Cmd::metronome:     info.setTicked (edit->clickTrackEnabled.get()); break;
        case Cmd::referenceAB:
            info.setActive (outputTap != nullptr && outputTap->reference.getTrack() != nullptr);
            info.setTicked (outputTap != nullptr && outputTap->reference.listenB.load());
            break;
        case Cmd::playAsMpe:
        {
            auto sel = selectionManager.getSelectedObjects().getItemsOfType<te::MidiClip>();
            bool all = ! sel.isEmpty();
            for (auto* c : sel) all = all && c->getMPEMode();
            info.setActive (! sel.isEmpty());
            info.setTicked (all);
            break;
        }
        case Cmd::automationRead:  info.setTicked (edit->getAutomationRecordManager().isReadingAutomation()); break;
        case Cmd::showTempoTrack:  info.setTicked (view != nullptr && view->showTempo); break;
        case Cmd::gridDim: case Cmd::gridStandard: case Cmd::gridBright:
            info.setTicked (tonkori::ui::colours::gridLook().brightness == (int) (info.commandID - Cmd::gridDim)); break;
        case Cmd::gridOpacity25: case Cmd::gridOpacity50: case Cmd::gridOpacity75: case Cmd::gridOpacity100:
            info.setTicked (tonkori::ui::colours::gridLook().opacity == (int) (info.commandID - Cmd::gridOpacity25)); break;
        case Cmd::showCdStrip:     info.setTicked (view != nullptr && view->showCd); break;
        case Cmd::collapseAllTracks: info.setTicked (tonkori::heights::allCollapsed (*edit)); break;
        case Cmd::cdWindow:        info.setTicked (cdWindow && cdWindow->isVisible()); break;
        case Cmd::burnCd:          info.setActive (tonkori::cdburn::isAvailable()); break;
        case Cmd::automationWrite: info.setTicked (edit->getAutomationRecordManager().isWritingAutomation()); break;
        case Cmd::abletonLink:
            info.setTicked (abletonLinkSync != nullptr && abletonLinkSync->isEnabled());
            if (abletonLinkSync != nullptr && abletonLinkSync->isEnabled())
                info.shortName = "Ableton Link (" + juce::String ((int) abletonLinkSync->peers()) + (abletonLinkSync->peers() == 1 ? " peer)" : " peers)");
            break;
        case Cmd::autoModeRead: case Cmd::autoModeTouch: case Cmd::autoModeLatch: case Cmd::autoModeWrite: case Cmd::autoModeTrim:
            info.setTicked ((int) tonkori::automodes::mode (*edit) == (int) (info.commandID - Cmd::autoModeRead)
                            && (edit->getAutomationRecordManager().isWritingAutomation() == (info.commandID != Cmd::autoModeRead)));
            break;
        case Cmd::midiMuteSource:  info.setTicked (props().getBoolValue ("tkMidiMuteSource", false)); break;
        case Cmd::automationFollowsClips: info.setTicked (tonkori::automation::followsClips()); break;
        case Cmd::envelopesOnClips: info.setTicked (tonkori::automation::onClips()); break;
        case Cmd::loopSelection:
        case Cmd::loopOnOff:     info.setTicked (t.looping.get()); break;
        case Cmd::punch:         info.setTicked (edit->recordingPunchInOut.get()); break;
        case Cmd::zoomBack:      info.setActive (previousView.has_value()); break;
        case Cmd::follow:        info.setTicked (view->isFollowing()); break;
        case Cmd::toggleMixer:   info.setTicked (view->showMixer); break;
        case Cmd::dockMixer:     info.setTicked (mixerDocked()); break;
        case Cmd::classicConsole: info.setTicked (view->consoleView); break;
        case Cmd::deskFoldTracks: case Cmd::deskFoldBuses: case Cmd::deskFoldOutputs: case Cmd::deskWideStrips: case Cmd::deskFoldInserts:
        case Cmd::deskFoldSends: case Cmd::deskRmsPlus3: case Cmd::deskPanLinear: case Cmd::deskPanMinus3: case Cmd::deskPanMinus4point5: case Cmd::deskPanMinus6:
        case Cmd::deskOvers1 + 0: case Cmd::deskOvers1 + 1: case Cmd::deskOvers1 + 2: case Cmd::deskOvers1 + 3: case Cmd::deskOvers1 + 4:
        case Cmd::deskOvers1 + 5: case Cmd::deskOvers1 + 6: case Cmd::deskOvers1 + 7: case Cmd::deskOvers1 + 8: case Cmd::deskOvers1 + 9:
            deskCommandInfo (id, info); break;
        case Cmd::nudgeByGrid: case Cmd::nudgeBySample: case Cmd::nudgeBy1ms: case Cmd::nudgeBy10ms:
        case Cmd::nudgeBy100ms: case Cmd::nudgeByFrame: case Cmd::nudgeByBar:
            info.setTicked (nudgeSetting() == (int) (id - Cmd::nudgeByGrid)); break;
        case Cmd::transportWindow: info.setTicked (transportWindow != nullptr); break;
        case Cmd::totalMixWindow:  info.setTicked (totalMixWindow != nullptr); break;
        case Cmd::captureSpace:    info.setTicked (captureWindow != nullptr); break;
        case Cmd::listenMode:      info.setTicked (listenOverlay != nullptr); break;
        case Cmd::textLarger:      info.setActive (getTextSizeStep() < 3); break;
        case Cmd::overwriteOnDrop: info.setTicked (tonkori::overwrite::sessionDropMode (*edit) == tonkori::overwrite::Drop::overwrite); break;
        case Cmd::freezeTrack:
        {
            auto* t = dynamic_cast<te::AudioTrack*> (getSelectedTracks().getFirst());
            info.setActive (t != nullptr);
            info.setTicked (t != nullptr && tonkori::power::isFrozen (*t));
            break;
        }
        case Cmd::bufferTracking:  info.setTicked (tonkori::power::currentBuffer (engine) == tonkori::power::buffersFor (engine, props()).tracking); break;
        case Cmd::bufferMixing:
        {
            const auto b = tonkori::power::buffersFor (engine, props());
            info.setTicked (b.mixing != b.tracking && tonkori::power::currentBuffer (engine) == b.mixing);
            break;
        }
        case Cmd::powerWindow:     info.setTicked (powerWindow != nullptr && powerWindow->isVisible()); break;
        case Cmd::performanceWindow: info.setTicked (performanceWindow != nullptr && performanceWindow->isVisible()); break;
        case Cmd::assistantWindow: info.setTicked (assistantWindow != nullptr && assistantWindow->isVisible()); break;
        case Cmd::llmWindow:       info.setTicked (llmMainWindow != nullptr && llmMainWindow->isVisible()); break;
        case Cmd::textSmaller:     info.setActive (getTextSizeStep() > 0); break;
        case Cmd::toggleInspector: info.setTicked (view->showInspector); break;
        case Cmd::toggleAutoFade:  info.setTicked (fades::isAutoFadeOn (*edit)); break;
        case Cmd::snapToggle:    info.setTicked (view->mode == tui::EditMode::grid); break;
        case Cmd::gridTriplet:   info.setTicked (view->triplet); break;
        case Cmd::toolSmart: case Cmd::toolRange: case Cmd::toolGrab: case Cmd::toolTrim: case Cmd::toolFade: case Cmd::toolSplit: case Cmd::toolScrub:
            info.setTicked ((int) view->tool == (int) (id - Cmd::toolSmart)); break;
        case Cmd::modeSlip: case Cmd::modeGrid: case Cmd::modeShuffle: case Cmd::modeSpot:
            info.setTicked ((int) view->mode == (int) (id - Cmd::modeSlip)); break;
        case Cmd::toggleGainLines: info.setTicked (tonkori::gainline::isShown (*edit)); break;
        case Cmd::preRollToggle:   info.setTicked (preRollOn); break;
        case Cmd::bgRecToggle:     info.setTicked (bgRecorder.isRecording()); break;
        case Cmd::showRecorders:   info.setTicked (recordersWindow != nullptr && recordersWindow->isVisible()); break;
        case Cmd::midiLearnWindow: info.setTicked (midiLearnWindow != nullptr && midiLearnWindow->isVisible()); break;
        case Cmd::midiLearnOnOff:  info.setTicked (midiLearn != nullptr && midiLearn->isLearning()); break;
        case Cmd::midiClockOut:    info.setTicked (midiClockWindow != nullptr && midiClockWindow->isVisible()); break;
        case Cmd::controlSurfaces: info.setTicked (surfacesWindow != nullptr && surfacesWindow->isVisible()); break;
        case Cmd::transcriptWindow: info.setTicked (transcriptWindow != nullptr && transcriptWindow->isVisible()); break;
        case Cmd::transcriptLane:  info.setTicked (tonkori::speech::laneShown (*edit)); break;
        case Cmd::videoTracksWindow: info.setTicked (videoTracksWindow != nullptr && videoTracksWindow->isVisible()); break;
        case Cmd::videoUniverse:   info.setTicked (videoUniverseWindow != nullptr && videoUniverseWindow->isVisible()); break;
        case Cmd::videoMonitor:    info.setTicked (videoMonitorWindow != nullptr && videoMonitorWindow->isVisible()); break;
        case Cmd::immersiveMonitorSection: info.setTicked (immersiveMonitorWindow != nullptr && immersiveMonitorWindow->isVisible()); break;
        case Cmd::runRecorders:    info.setTicked (recorderBank.isRunning()); break;
        case Cmd::recLock:         info.setTicked (props().getBoolValue ("tkRecLock", false)); break;
        case Cmd::recordLock:      info.setTicked (tonkori::safe::transportLocked (*edit)); break;
        case Cmd::suspendGroups:   info.setTicked (tonkori::links::suspended (*edit)); break;
        case Cmd::soloLatching: case Cmd::soloExclusive: case Cmd::soloMomentary: case Cmd::soloAfl: case Cmd::soloPfl:
            info.setTicked ((int) tonkori::solo::mode (*edit) == (int) (info.commandID - Cmd::soloLatching)); break;
        case Cmd::capture10: case Cmd::capture30: case Cmd::capture60: case Cmd::capture300:
            info.setActive (bgRecorder.isRecording()); break;
        case Cmd::postRollToggle:  info.setTicked (postRollOn); break;
        case Cmd::countInToggle:   info.setTicked (edit->getCountInMode() != te::Edit::CountIn::none); break;
        case Cmd::videoWindow:     info.setActive (view->video.present); info.setTicked (videoWindow && videoWindow->isVisible()); break;
        case Cmd::removeVideo:     info.setActive (view->video.present); break;
        case Cmd::exportVideo:     info.setActive (view->video.present); break;
        case Cmd::loudnessWindow:  info.setTicked (loudnessWindow && loudnessWindow->isVisible()); break;
        case Cmd::meterBridge:     info.setTicked (meterBridgeWindow && meterBridgeWindow->isVisible()); break;
        case Cmd::sessionNotes:    info.setTicked (notesWindow && notesWindow->isVisible()); break;
        case Cmd::takeLog:         info.setTicked (takeLogWindow && takeLogWindow->isVisible()); break;
        case Cmd::pluginList:      info.setTicked (tonkori::plugins::ui::managerWindow() && tonkori::plugins::ui::managerWindow()->isVisible()); break;
        case Cmd::settings:        info.setTicked (settingsWindow && settingsWindow->isVisible()); break;
        case Cmd::markerList:      info.setTicked (markerWindow && markerWindow->isVisible()); break;
        case Cmd::actionsList:     info.setTicked (actionsWindow && actionsWindow->isVisible()); break;
        case Cmd::scriptConsole:   info.setTicked (scriptConsoleWindow && scriptConsoleWindow->isVisible()); break;
        case Cmd::recordMacro:
            if (scripting != nullptr && scripting->recorder.isRecording())
            {
                info.setTicked (true);
                info.shortName = "Stop Recording Macro (" + juce::String (scripting->recorder.size()) + (scripting->recorder.size() == 1 ? " step)" : " steps)");
            }
            break;
        case Cmd::soloSafeToggle: case Cmd::muteSafeToggle: case Cmd::recordSafeToggle:
            if (auto* t = getSelectedTracks().getFirst())
            {
                if (id == Cmd::soloSafeToggle) info.setTicked (tonkori::safe::soloSafe (*t));
                if (id == Cmd::muteSafeToggle) info.setTicked (tonkori::safe::muteSafe (*t));
                if (id == Cmd::recordSafeToggle) if (auto* at = dynamic_cast<te::AudioTrack*> (t)) info.setTicked (tonkori::safe::recordSafe (*at));
            }
            break;
        default: break;
    }
}

bool MainComponent::perform (const InvocationInfo& info)
{
    if (tonkori::script::CommandNumbers::isDynamic (info.commandID)) return performDynamic (info.commandID);     // a macro, script or extension action
    if (edit == nullptr || view == nullptr) return false;
    if (auto* def = findCommand (info.commandID)) tonkori::safety::note (def->name);
    if (info.commandID >= Cmd::immMakeBed0 && info.commandID < Cmd::immMakeBed0 + (int) tonkori::immersive::presets().size())
    { makeImmersiveBed ((int) (info.commandID - Cmd::immMakeBed0)); return true; }
    if (info.commandID == Cmd::immMakeObject) { makeImmersiveObjects(); return true; }
    if (info.commandID == Cmd::immMakeAmbi)   { makeImmersiveAmbisonicBed(); return true; }
    if (info.commandID == Cmd::importBFormat) { importBFormat(); return true; }
    if (info.commandID == Cmd::exportBFormat) { exportBFormat(); return true; }
    if (info.commandID == Cmd::convertToAmbi) { convertToAmbisonics(); return true; }
    if (info.commandID == Cmd::factoryChain)  { showFactoryChains(); return true; }
    if (info.commandID == Cmd::immPanner)     { showImmersivePanner(); return true; }
    if (info.commandID == Cmd::immRemove)     { removeFromImmersive(); return true; }
    if (info.commandID == Cmd::immMonitor)    { showImmersiveMonitor(); return true; }
    if (info.commandID >= Cmd::windowConfigRecall1 && info.commandID < Cmd::windowConfigRecall1 + tonkori::windowconfigs::slots)
    { recallWindowConfig ((int) (info.commandID - Cmd::windowConfigRecall1) + 1); return true; }
    if (info.commandID >= Cmd::windowConfigStore1 && info.commandID < Cmd::windowConfigStore1 + tonkori::windowconfigs::slots)
    { storeWindowConfig ((int) (info.commandID - Cmd::windowConfigStore1) + 1); return true; }

    // Pyramix-style keyboard lock: during a take, keys do nothing (the mouse still works).
    if (info.invocationMethod == InvocationInfo::fromKeyPress && edit->getTransport().isRecording()
         && props().getBoolValue ("tkRecLock", false))
    {
        statusBar.flashMessage ("Keyboard locked while recording: click Stop (or turn the lock off in the Record menu)");
        return true;
    }

    // the macro recorder: what is run by hand is a step (what a macro or a script runs is not)
    if (scripting != nullptr) scripting->noteRunByHand (actionIdFor (info.commandID));

    // One undo step per command.
    if (auto* d = findCommand (info.commandID); d != nullptr && info.commandID != Cmd::undo && info.commandID != Cmd::redo)
        edit->getUndoManager().beginNewTransaction (d->name);

    auto& vs = *view;
    if (performDeskCommand (info.commandID)) return true;          // the mixer (Build 67)
    if (performArrowCommand (info.commandID)) return true;         // the arrow keys in the arrangement

    switch (info.commandID)
    {
        case Cmd::newSet:        newSession(); break;
        case Cmd::openSet:       openSession(); break;
        case Cmd::save:          saveWithBackup(); break;
        case Cmd::gridDim: case Cmd::gridStandard: case Cmd::gridBright:
            props().setValue ("tkGridBrightness", (int) (info.commandID - Cmd::gridDim));
            applyReadingPrefs();
            if (arrange) arrange->repaint();
            menuItemsChanged();
            break;
        case Cmd::gridOpacity25: case Cmd::gridOpacity50: case Cmd::gridOpacity75: case Cmd::gridOpacity100:
            props().setValue ("tkGridOpacity", (int) (info.commandID - Cmd::gridOpacity25));
            applyReadingPrefs();
            if (arrange) arrange->repaint();
            menuItemsChanged();
            break;
        case Cmd::showTempoTrack:
            if (view) { view->showTempo = ! view->showTempo; view->changed(); }
            if (arrange) arrange->resized();
            menuItemsChanged();
            break;
        case Cmd::showCdStrip:   showCdStrip (! view->showCd); break;
        case Cmd::cdWindow:
            if (cdWindow != nullptr && cdWindow->isVisible()) cdWindow->setVisible (false);
            else showCdWindow();
            break;
        case Cmd::exportDdp:     exportDdp(); break;
        case Cmd::exportCdWav:   exportCdWav(); break;
        case Cmd::importDdp:     importDdp(); break;
        case Cmd::importAaf:     importAaf (false); break;
        case Cmd::newFromAaf:    importAaf (true); break;
        case Cmd::exportAaf:     exportAaf(); break;
        case Cmd::importOmf:     importAaf (false, true); break;
        case Cmd::newFromOmf:    importAaf (true, true); break;
        case Cmd::exportOmf:     exportAaf (true); break;
        case Cmd::importEdl:     importList (ListFormat::edl); break;
        case Cmd::importFcpXml:  importList (ListFormat::xmeml); break;
        case Cmd::importAdl:     importList (ListFormat::adl); break;
        case Cmd::exportEdl:     exportList (ListFormat::edl); break;
        case Cmd::exportXmeml:   exportList (ListFormat::xmeml); break;
        case Cmd::exportFcpxml:  exportList (ListFormat::fcpxml); break;
        case Cmd::exportAdl:     exportList (ListFormat::adl); break;
        case Cmd::exportAafMediaComposer: exportAafForMediaComposer(); break;
        case Cmd::exportMixMxf:  exportMixMxf(); break;
        case Cmd::syncSettings:  showSyncSettings(); break;
        case Cmd::verifyDdp:     verifyDdp(); break;
        case Cmd::burnCd:        burnCd(); break;
        case Cmd::revertToSaved: case Cmd::closeSession: case Cmd::saveCopy: case Cmd::saveCopyWithMedia: case Cmd::saveTemplate:
        case Cmd::importMidi: case Cmd::importTracks: case Cmd::exportClips: case Cmd::exportMidi: case Cmd::exportMarkers:
        case Cmd::exportClipList: case Cmd::missingPlugins: case Cmd::sessionInfo: case Cmd::revealSession:
            runFileCommand (info.commandID); break;
        case Cmd::saveAs:        saveSessionAs(); break;
        case Cmd::importAudio:   importAudio(); break;
        case Cmd::importMusicXml: importMusicXml(); break;
        case Cmd::exportMusicXml: exportMusicXml(); break;
        case Cmd::importAdm:     importAdm(); break;
        case Cmd::exportAdm:     exportAdm(); break;
        case Cmd::exportAudio:   exportAudio(); break;
        case Cmd::aboutTonkori:  showAbout(); break;
        case Cmd::settings:      if (! hideIfShowing (settingsWindow.get())) showSettings (0); break;
        case Cmd::latencySettings: showSettings (1); break;
        case Cmd::shortcutSettings: showSettings (2); break;
        case Cmd::pluginList:    showPluginList(); break;
        case Cmd::pluginSearch:  insertPluginOnSelectedTrack(); break;
        case Cmd::pluginScanNew: tonkori::plugins::ui::showScanWindow (tonkori::plugins::Service::ScanMode::newOnly); break;
        case Cmd::pluginRescanAll:
            if (juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Rescan all plug-ins?",
                    "Every AU and VST3 is checked again, including ones that failed before. With a large collection this takes several minutes; you can keep working meanwhile.",
                    "Rescan", "Cancel", this, nullptr))
                tonkori::plugins::ui::showScanWindow (tonkori::plugins::Service::ScanMode::everything);
            break;
        case Cmd::pluginRetryFailed: tonkori::plugins::ui::showScanWindow (tonkori::plugins::Service::ScanMode::retryFailed); break;
        case Cmd::insertInstrumentTrack: insertInstrumentTrack(); break;
        case Cmd::meterBridge: showMeterBridge(); break;
        case Cmd::bgRecToggle:   setBackgroundRecording (! bgRecorder.isRecording()); break;
        case Cmd::showRecorders: showRecorders(); break;
        case Cmd::midiLearnWindow: showMidiLearn (false); break;
        case Cmd::midiLearnOnOff:  if (midiLearn != nullptr && midiLearn->isLearning()) midiLearn->setLearning (false); else showMidiLearn (true); break;
        case Cmd::midiClockOut:    showMidiClockOut(); break;
        case Cmd::controlSurfaces: showSurfaces(); break;
        case Cmd::exportImmersiveStems: exportImmersiveStems(); break;
        case Cmd::transcribeClips:   transcribeSelectedClips(); break;
        case Cmd::separateByWord:    separateSelectedByWord(); break;
        case Cmd::transcriptWindow:  showTranscript (false); break;
        case Cmd::immersiveMonitorSection: showImmersiveMonitorSection(); break;
        case Cmd::findInTranscripts: showTranscript (true); break;
        case Cmd::transcriptLane:    tonkori::speech::setLaneShown (*edit, ! tonkori::speech::laneShown (*edit)); if (view) view->changed(); break;
        case Cmd::runRecorders:  if (recorderBank.isRunning()) stopRecorders(); else startRecorders (false); break;
        case Cmd::exportDsd:     exportDsd(); break;
        case Cmd::fieldExpand:   fieldExpand (tonkori::rec::field::TrackBy::channelName); break;
        case Cmd::fieldExpandByNumber: fieldExpand (tonkori::rec::field::TrackBy::channelNumber); break;
        case Cmd::fieldMatches:  fieldShowMatches(); break;
        case Cmd::fieldFolder:   chooseFieldFolder(); break;
        case Cmd::videoTracksWindow: showVideoTracks(); break;
        case Cmd::videoUniverse: showVideoUniverse(); break;
        case Cmd::videoMonitor:  showVideoMonitor(); break;
        case Cmd::newVideoTrack: newVideoTrack(); break;
        case Cmd::addVideoClip:  addVideoClip ({}); break;
        case Cmd::splitVideoClip: splitVideoAtPlayhead(); break;
        case Cmd::exportBroadcastMxf: exportBroadcastMxf(); break;
        case Cmd::bgRecSettings: showBackgroundRecordingSettings(); break;
        case Cmd::capture10:     captureLast (10.0); break;
        case Cmd::capture30:     captureLast (30.0); break;
        case Cmd::capture60:     captureLast (60.0); break;
        case Cmd::capture300:    captureLast (300.0); break;
        case Cmd::quickPunch:    quickPunchToggle(); break;
        case Cmd::recLock:       props().setValue ("tkRecLock", ! props().getBoolValue ("tkRecLock", false)); break;
        case Cmd::soloLatching: case Cmd::soloExclusive: case Cmd::soloMomentary: case Cmd::soloAfl: case Cmd::soloPfl:
        {
            const auto m = (tonkori::solo::Mode) (int) (info.commandID - Cmd::soloLatching);
            tonkori::solo::setMode (*edit, m);
            statusBar.flashMessage (juce::String ("Solo mode: ") + tonkori::solo::modeName (m) + ". Every solo was taken off.");
            if (view) view->changed();
            menuItemsChanged();
            break;
        }
        case Cmd::soloListenOutput:
        {
            // where the Solo Listen bus plays: Master, or a hardware output (headphones, a cue mix)
            auto* bus = tonkori::solo::ensureListenBus (*edit);
            if (bus == nullptr) { statusBar.flashMessage ("No room for the Solo Listen bus"); break; }
            auto dests = tonkori::routing::destinationsFor (*bus);
            juce::StringArray labels;
            for (auto& d : dests) if (d.track == nullptr) labels.add (d.label);
            auto* aw = new juce::AlertWindow ("Solo Listen Output", "Where AFL and PFL solos are heard.", juce::MessageBoxIconType::NoIcon, this);
            aw->addComboBox ("out", labels, "Output");
            aw->getComboBoxComponent ("out")->setText (tonkori::routing::currentDestination (*bus), juce::dontSendNotification);
            aw->addButton ("OK", 1, KP (KP::returnKey));
            aw->addButton ("Cancel", 0, KP (KP::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
            {
                if (r == 0 || edit == nullptr) return;
                auto* b = tonkori::solo::listenBus (*edit);
                if (b == nullptr) return;
                const auto chosen = aw->getComboBoxComponent ("out")->getText();
                for (auto& d : tonkori::routing::destinationsFor (*b))
                    if (d.track == nullptr && d.label == chosen) { tonkori::routing::setDestination (*b, d); break; }
                statusBar.flashMessage ("Solo Listen plays to " + tonkori::routing::currentDestination (*b));
            }), true);
            break;
        }
        case Cmd::recordLock:
            tonkori::safe::setTransportLocked (*edit, ! tonkori::safe::transportLocked (*edit), &edit->getUndoManager());
            statusBar.flashMessage (tonkori::safe::transportLocked (*edit) ? "RecordLock on: Record does nothing until it is turned off" : "RecordLock off");
            break;
        case Cmd::takeNote:      addTakeNote(); break;
        case Cmd::takeLog:       showTakeLog(); break;
        case Cmd::sessionNotes:
            if (notesWindow != nullptr && notesWindow->isVisible() && ! notesWindow->isMinimised()) notesWindow->closeButtonPressed();
            else showSessionNotes();
            break;
        case Cmd::freezeTrack:     freezeSelectedTracks(); break;
        case Cmd::commitTrack:     commitTracks(); break;
        case Cmd::bufferTracking:  setBufferMode (false); break;
        case Cmd::bufferMixing:    setBufferMode (true); break;
        case Cmd::powerWindow:     showPowerWindow(); break;
        case Cmd::performanceWindow: showPerformanceWindow(); break;
        case Cmd::usersManual:     openUsersManual(); break;
        case Cmd::assistantWindow: showAssistantWindow(); break;
        case Cmd::askClaude: askClaudeAbout (aboutSelection()); break;
        case Cmd::llmCheckThisMac: showLlmCheck(); break;
        case Cmd::llmExam:         showExam(); break;
        case Cmd::llmUpgrades:     showAiSettings (tonkori::ui::LlmSettings::upgrades); break;
        case Cmd::llmSettings:     showAiSettings(); break;
        case Cmd::llmWindow:       showLlmWindow(); break;
        case Cmd::llmLibrary:      showAiSettings (tonkori::ui::LlmSettings::library); break;
        case Cmd::llmNotebook:     showAiSettings (tonkori::ui::LlmSettings::notebook); break;
        case Cmd::licences:        showLicences(); break;
        case Cmd::talkToClaude: talkToClaude (info.invocationMethod == juce::ApplicationCommandTarget::InvocationInfo::fromKeyPress, info.isKeyDown); break;
        case Cmd::removeSilence:   removeSilence(); break;
        case Cmd::automationFollowsClips:
            tonkori::automation::followsClips() = ! tonkori::automation::followsClips();
            props().setValue ("tkAutomationFollowsClips", tonkori::automation::followsClips());
            statusBar.flashMessage (tonkori::automation::followsClips() ? "Automation moves with clips: moving or copying a clip takes its automation along"
                                                                        : "Automation stays put when clips move");
            menuItemsChanged();
            break;
        case Cmd::envelopesOnClips:
            tonkori::automation::onClips() = ! tonkori::automation::onClips();
            props().setValue ("tkEnvelopesOnClips", tonkori::automation::onClips());
            statusBar.flashMessage (tonkori::automation::onClips() ? "Envelopes on clips: a track with its lanes folded (A) shows its first lane over its clips"
                                                                   : "Envelopes on clips off: folded lanes are out of sight");
            menuItemsChanged();
            if (view != nullptr) view->changed();
            break;
        case Cmd::sdSrcIn:  setSourceDestPoint (0); break;
        case Cmd::sdSrcOut: setSourceDestPoint (1); break;
        case Cmd::sdDstIn:  setSourceDestPoint (2); break;
        case Cmd::sdDstOut: setSourceDestPoint (3); break;
        case Cmd::sdTakeLayout:
        {
            // the takes of the selected tracks (or of the selected take's group) shown as lanes: takes are the source,
            // the main lanes the destination
            if (view == nullptr) break;
            auto clips = selectionManager.getSelectedObjects().getItemsOfType<te::Clip>();
            const auto src = tonkori::srcdest::takeSource (*edit, clips);
            juce::Array<te::EditItemID> ids = src.tracks;
            if (ids.isEmpty()) for (auto* tr : getSelectedTracks()) if (dynamic_cast<te::AudioTrack*> (tr)) ids.add (tr->itemID);
            if (ids.isEmpty()) { statusBar.flashMessage ("Select the tracks, or a take, to lay out"); break; }
            for (auto id : ids) if (auto* t = te::findTrackForID (*edit, id)) tonkori::takes::showLanes (*t, true);
            view->srcDest.dstTracks = ids;
            if (! src.tracks.isEmpty()) { view->srcDest.srcTracks = src.tracks; view->srcDest.srcLanes = src.lanes; }
            statusBar.flashMessage ("Take layout on " + juce::String (ids.size()) + " track(s): mark Source In and Out on a take, Destination In on the main lane, then Ctrl Return");
            view->changed();
            break;
        }
        case Cmd::sdOverwrite: performSourceDest (false); break;
        case Cmd::sdInsert:    performSourceDest (true); break;
        case Cmd::sdClear: if (view) { view->srcDest.clear(); view->changed(); statusBar.flashMessage ("Source-destination points cleared"); } break;
        case Cmd::findSimilar: findSimilarSound(); break;
        case Cmd::melodyToMidi:  convertToMidi ((int) tonkori::a2m::Kind::melody); break;
        case Cmd::harmonyToMidi: convertToMidi ((int) tonkori::a2m::Kind::harmony); break;
        case Cmd::drumsToMidi:   convertToMidi ((int) tonkori::a2m::Kind::drums); break;
        case Cmd::midiMuteSource: props().setValue ("tkMidiMuteSource", ! props().getBoolValue ("tkMidiMuteSource", false)); break;
        case Cmd::nextTransient: tabToTransient (true); break;
        case Cmd::prevTransient: tabToTransient (false); break;
        case Cmd::separateStems: separateStems(); break;
        case Cmd::openPianoRoll: case Cmd::openDrumEditor: case Cmd::openScore:
        {
            auto clips = selectionManager.getSelectedObjects().getItemsOfType<te::MidiClip>();
            const int v = info.commandID == Cmd::openPianoRoll ? 0 : info.commandID == Cmd::openDrumEditor ? 1 : 2;
            if (! clips.isEmpty())
            {
                auto* showing = currentMidiEditor();
                if (clips.size() == 1 || showing == nullptr || showing->getClip() != clips.getFirst()) openMidiEditor (*clips.getFirst(), v);
                // Live's multi-clip editing: the other selected MIDI clips open with it (up to eight in all)
                if (auto* me = currentMidiEditor(); me != nullptr && clips.size() > 1)
                {
                    std::vector<te::MidiClip*> more;
                    for (int i = 1; i < clips.size(); ++i) more.push_back (clips[i]);
                    me->addClips (more);
                    statusBar.flashMessage (juce::String (juce::jmin (8, clips.size())) + " clips in the editor: click a note of one to bring it to the front; N: only the front one (Focus)");
                }
            }
            else if (v == 0 && (notesShowing() || ! selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>().isEmpty())) showNotes();      // an audio clip: its notes
            else if (auto* me = currentMidiEditor(); me != nullptr && me->getClip() != nullptr) openMidiEditor (*me->getClip(), v);
            else statusBar.flashMessage ("Select a MIDI clip first (double-click a MIDI clip opens the editor)");
            break;
        }
        case Cmd::nextSimilar: jumpSimilar (1); break;
        case Cmd::prevSimilar: jumpSimilar (-1); break;
        case Cmd::clearSimilar: if (view) { view->similarHits.clear(); view->currentSimilar = -1; view->changed(); } break;
        case Cmd::goToStart: locateLive (te::TimePosition()); break;
        case Cmd::importVideo:   importVideo(); break;
        case Cmd::exportStems:   exportStems(); break;
        case Cmd::exportVideo:   exportVideo(); break;
        case Cmd::removeVideo:   removeVideo(); break;
        case Cmd::videoWindow:   showVideoWindow(); break;
        case Cmd::loudnessWindow: showLoudness(); break;
        case Cmd::liveLoudness:   measureLoudnessLive(); break;
        case Cmd::markerList:    showMarkerList(); break;
        case Cmd::heal:          healSelection(); break;
        case Cmd::consolidate:   consolidateSelection(); break;
        case Cmd::captureMidi:   captureMidi(); break;
        case Cmd::insertMidiClip: insertMidiClipAtCursor(); break;
        case Cmd::quantiseMidi:  quantiseMidi(); break;
        case Cmd::groupTracks:   groupSelectedTracks(); break;
        case Cmd::folderTracks:
        {
            auto tracks = selectedOrClipTracks();
            if (tracks.isEmpty()) { statusBar.flashMessage ("Select the tracks to put in a folder, then Ctrl-Opt-Cmd-G"); break; }
            edit->getUndoManager().beginNewTransaction ("Folder tracks");
            if (auto* g = tonkori::groups::group (*edit, tracks, false))
            {
                selectionManager.selectOnly (g);
                statusBar.flashMessage (juce::String (tonkori::groups::membersOf (*g, false).size()) + " tracks in " + g->getName()
                                        + ": a basic folder groups and folds them; each keeps its own output. Cmd-Shift-G takes them out.");
                if (view) view->changed();
            }
            break;
        }
        case Cmd::newBasicFolder: case Cmd::newRoutingFolder:
        {
            edit->getUndoManager().beginNewTransaction ("New folder");
            if (auto* g = tonkori::groups::emptyFolder (*edit, info.commandID == Cmd::newRoutingFolder))
            {
                selectionManager.selectOnly (g);
                statusBar.flashMessage (g->getName() + ": drag tracks under it to put them in");
                if (view) view->changed();
            }
            break;
        }
        case Cmd::ungroupTracks: ungroupSelectedTracks(); break;
        case Cmd::foldGroup:
            for (auto* t : selectedOrClipTracks())
            {
                auto* g = tonkori::groups::isGroup (*t) ? t : tonkori::groups::groupOf (*t);
                if (g != nullptr) { tonkori::groups::setFolded (*g, ! tonkori::groups::isFolded (*g)); view->changed(); break; }
            }
            break;
        case Cmd::trimStartToCursor: trimToCursor (true); break;
        case Cmd::trimEndToCursor:   trimToCursor (false); break;
        case Cmd::trimToSelection:   trimToSelection(); break;
        case Cmd::crossfadeEditor:   openCrossfadeForSelection(); break;
        case Cmd::clipGainUp:        nudgeClipGain (1.0); break;
        case Cmd::clipGainDown:      nudgeClipGain (-1.0); break;
        case Cmd::toggleGainLines:   tonkori::gainline::setShown (*edit, ! tonkori::gainline::isShown (*edit)); break;
        case Cmd::clearGainLine:     for (auto* c : getSelectedAudioClips()) tonkori::gainline::clear (*c); break;
        case Cmd::resetStretch:      for (auto* c : getSelectedAudioClips()) tonkori::stretch::reset (*c); break;
        case Cmd::toggleLanes:       toggleLanesForSelection(); break;
        case Cmd::promoteToMain:     promoteSelectionToMain(); break;
        case Cmd::insertBus:         if (auto* b = tonkori::routing::createBus (*edit)) selectionManager.selectOnly (b); break;
        case Cmd::addMarker:         addMarkerAtCursor(); break;
        case Cmd::prevMarker:        jumpMarker (-1); break;
        case Cmd::nextMarker:        jumpMarker (1); break;
        case Cmd::preRollToggle:     preRollOn = ! preRollOn; saveTransportPrefs(); statusBar.flashMessage (preRollOn ? "Pre-roll ON (" + juce::String (preRollSeconds, 1) + " s)" : "Pre-roll OFF"); break;
        case Cmd::postRollToggle:    postRollOn = ! postRollOn; saveTransportPrefs(); statusBar.flashMessage (postRollOn ? "Post-roll ON (" + juce::String (postRollSeconds, 1) + " s)" : "Post-roll OFF"); break;
        case Cmd::countInToggle:
            edit->setCountInMode (edit->getCountInMode() == te::Edit::CountIn::none ? te::Edit::CountIn::oneBar : te::Edit::CountIn::none);
            statusBar.flashMessage (edit->getCountInMode() == te::Edit::CountIn::none ? "Count-in OFF" : "Count-in: 1 bar before recording");
            break;
        case Cmd::insertMarkerToEnd:
            locateLive (te::TimePosition::fromSeconds (edit->getLength().inSeconds()));
            break;
        case Cmd::stopOnly:
            // pressed when stopped already, it goes back to the start, as in Ableton
            if (edit->getTransport().isPlaying()) stopTransport(); else locateLive (0_tp);
            break;
        case Cmd::fullScreen:
            if (auto* peer = getPeer()) peer->setFullScreen (! peer->isFullScreen());
            break;

        case Cmd::undo:          edit->getUndoManager().undo(); savePoint.afterUndoRedo (*edit); updateWindowTitle(); break;
        case Cmd::redo:          edit->getUndoManager().redo(); savePoint.afterUndoRedo (*edit); updateWindowTitle(); break;
        case Cmd::cut:           copySelection (true); break;
        case Cmd::copy:          copySelection (false); break;
        case Cmd::paste:         pasteAtCursor(); break;
        case Cmd::duplicate:     duplicateSelection(); break;
        case Cmd::deleteSel:     deleteSelection(); break;
        case Cmd::selectAll:     selectAllClips(); break;
        case Cmd::clearSelection: clearSelection(); break;
        case Cmd::rename:        renameSelection(); break;
        case Cmd::batchRename:   batchRename(); break;
        case Cmd::splitClip:     splitAtCursor(); break;
        case Cmd::insertSilence: insertSilence(); break;
        case Cmd::deleteTime:    deleteTime(); break;
        case Cmd::createFades:   createFades(); break;
        case Cmd::deleteFades:   deleteFades(); break;
        case Cmd::reverseClip:   reverseSelectedClips(); break;
        case Cmd::nudgeLeft:     nudge (-1); break;
        case Cmd::nudgeRight:    nudge (1); break;
        case Cmd::nudgeByGrid: case Cmd::nudgeBySample: case Cmd::nudgeBy1ms: case Cmd::nudgeBy10ms:
        case Cmd::nudgeBy100ms: case Cmd::nudgeByFrame: case Cmd::nudgeByBar:
            props().setValue ("tkNudgeBy", (int) (info.commandID - Cmd::nudgeByGrid));
            statusBar.flashMessage ("Nudge: " + juce::String (findCommand (info.commandID)->name).fromFirstOccurrenceOf ("Nudge ", false, false));
            break;
        case Cmd::deactivate:    deactivateSelection(); break;
        case Cmd::fadeEditor:
            if (auto clips = getSelectedAudioClips(); ! clips.isEmpty())
            {
                const bool in = cursor() < clips.getFirst()->getPosition().getStart() + clips.getFirst()->getPosition().getLength() * 0.5;
                if (vs.showInspector && inspector) inspector->focusFades (in);
                else openFadeEditor (*clips.getFirst(), in, arrange->getScreenBoundsOfClip (*clips.getFirst()));
            }
            break;
        case Cmd::toggleClipFades:
        {
            auto clips = getSelectedAudioClips();
            const bool on = clips.isEmpty() ? true : ! fades::areFadesOn (*clips.getFirst());
            for (auto* c : clips) fades::setFadesOn (*c, on);
            if (! clips.isEmpty()) statusBar.flashMessage (on ? "Fades ON" : "Fades OFF (kept, bypassed)");
            break;
        }
        case Cmd::toggleAutoFade:
            fades::setAutoFade (*edit, ! fades::isAutoFadeOn (*edit), fades::getAutoFadeMs (*edit));
            statusBar.flashMessage (fades::isAutoFadeOn (*edit) ? "Session auto-fades ON (" + juce::String (fades::getAutoFadeMs (*edit), 1) + " ms)" : "Session auto-fades OFF");
            break;
        case Cmd::spotClip:
            if (auto clips = getSelectedClips(); ! clips.isEmpty()) spotClip (*clips.getFirst());
            break;

        case Cmd::toolSmart: case Cmd::toolRange: case Cmd::toolGrab: case Cmd::toolTrim: case Cmd::toolFade: case Cmd::toolSplit: case Cmd::toolScrub:
            vs.tool = (tui::Tool) (info.commandID - Cmd::toolSmart);
            break;
        case Cmd::modeSlip: case Cmd::modeGrid: case Cmd::modeShuffle: case Cmd::modeSpot:
            vs.mode = (tui::EditMode) (info.commandID - Cmd::modeSlip);
            break;
        case Cmd::gridNarrow:   vs.gridIndex = juce::jmin ((int) tui::gridDivisions().size() - 1, vs.gridIndex + 1); break;
        case Cmd::gridWiden:    vs.gridIndex = juce::jmax (0, vs.gridIndex - 1); break;
        case Cmd::gridTriplet:  vs.triplet = ! vs.triplet; break;
        case Cmd::snapToggle:   vs.mode = vs.mode == tui::EditMode::grid ? tui::EditMode::slip : tui::EditMode::grid; break;

        case Cmd::loopSelection:      loopSelection(); break;
        case Cmd::loopOnOff:          switchLoop(); break;
        case Cmd::playSelection:      playSelectionOnce(); break;
        case Cmd::selectLoopContents: selectLoopContents(); break;
        case Cmd::setLoopStart:
        {
            auto& t = edit->getTransport();
            auto r = t.getLoopRange();
            t.setLoopRange ({ cursor(), r.getEnd() > cursor() ? r.getEnd() : cursor() + sixteenthAt (cursor()) * 16 });
            break;
        }
        case Cmd::setLoopEnd:
        {
            auto& t = edit->getTransport();
            auto r = t.getLoopRange();
            if (cursor() > r.getStart()) t.setLoopRange ({ r.getStart(), cursor() });
            break;
        }
        case Cmd::punch:
            edit->recordingPunchInOut = ! edit->recordingPunchInOut.get();
            if (edit->recordingPunchInOut.get()) ensureLoopRange();
            statusBar.flashMessage (edit->recordingPunchInOut.get() ? "Punch ON: records only inside the loop range" : "Punch OFF");
            break;
        case Cmd::zoomIn:          zoom (0.5); break;
        case Cmd::zoomOut:         zoom (2.0); break;
        case Cmd::fitWidth:        fitWidth(); break;
        case Cmd::collapseAllTracks:
            statusBar.flashMessage (tonkori::heights::toggleAll (*edit) ? "Every track collapsed (Opt-U or the button again brings each back)" : "Every track back to its own height");
            vs.changed();
            break;
        case Cmd::zoomToSelection: zoomToSelection(); break;
        case Cmd::zoomBack:        zoomBack(); break;
        case Cmd::follow:
            if (vs.followPaused) { vs.followPaused = false; vs.follow = true; statusBar.flashMessage ("Following the playhead again"); }
            else vs.follow = ! vs.follow;
            break;
        case Cmd::toggleMixer:     vs.showMixer = ! vs.showMixer; placeMixer(); break;
        case Cmd::dockMixer:       props().setValue ("tkMixerDocked", ! mixerDocked()); vs.showMixer = true; placeMixer(); break;
        case Cmd::classicConsole:  setClassicConsole (! vs.consoleView); break;
        case Cmd::transportWindow: showTransportWindow (transportWindow == nullptr); break;
        case Cmd::totalMixWindow:  showTotalMixWindow (totalMixWindow == nullptr); break;
        case Cmd::captureSpace:    showCaptureWindow (captureWindow == nullptr); break;
        case Cmd::listenMode:      toggleListen(); break;
        case Cmd::textLarger:      setTextSizeStep (getTextSizeStep() + 1); break;
        case Cmd::overwriteOnDrop:
        {
            namespace ow = tonkori::overwrite;
            const bool on = ow::sessionDropMode (*edit) != ow::Drop::overwrite;
            edit->state.setProperty (ow::dropModeProp, (int) (on ? ow::Drop::overwrite : ow::Drop::overlap), nullptr);
            statusBar.flashMessage (on ? "Dropped clips replace what they land on (hold Command at the drop to layer onto a take lane)"
                                       : "Dropped clips overlap what they land on (both play)");
            break;
        }
        case Cmd::textSmaller:     setTextSizeStep (getTextSizeStep() - 1); break;
        case Cmd::toggleInspector: vs.showInspector = ! vs.showInspector; resized(); break;

        case Cmd::insertAudioTrack: insertTrack (false); break;
        case Cmd::insertMidiTrack:  insertTrack (true); break;
        case Cmd::armSelected:      armSelectedTracks(); break;
        case Cmd::soloSelected:     soloSelectedTracks(); break;
        case Cmd::toggleTrack1: case Cmd::toggleTrack2: case Cmd::toggleTrack3: case Cmd::toggleTrack4:
        case Cmd::toggleTrack5: case Cmd::toggleTrack6: case Cmd::toggleTrack7: case Cmd::toggleTrack8:
            toggleTrackActive ((int) (info.commandID - Cmd::toggleTrack1));
            break;

        case Cmd::playStop:               playStop(); break;
        case Cmd::continuePlay:           continuePlay(); break;
        case Cmd::record:                 toggleRecord(); break;
        case Cmd::insertMarkerToStart:    locateLive (0_tp); break;      // live: playing goes on from the top
        case Cmd::playFromStart:          locateLive (0_tp); if (! edit->getTransport().isPlaying()) { stopAt.reset(); startPlaying (0_tp); } break;
        case Cmd::insertMarkerToPlayhead: setInsertMarker (edit->getTransport().getPosition()); break;
        case Cmd::shuttleBack4: case Cmd::shuttleBack1: case Cmd::shuttleBackQuarter: case Cmd::shuttleStop:
        case Cmd::shuttleFwdQuarter: case Cmd::shuttleFwd1: case Cmd::shuttleFwd4:
        {
            static const double speeds[] { -4.0, -1.0, -0.25, 0.0, 0.25, 1.0, 4.0 };
            if (shuttle == nullptr) shuttle = std::make_unique<tonkori::scrub::Shuttle> (edit->getTransport());
            const double s = speeds[(int) (info.commandID - Cmd::shuttleBack4)];
            shuttle->start (s);
            statusBar.flashMessage (s == 0.0 ? juce::String ("Shuttle stopped") : "Shuttle " + juce::String (s > 0 ? "forward " : "back ") + (std::abs (s) == 0.25 ? juce::String ("1/4") : juce::String ((int) std::abs (s))) + "x (Ctrl 5 or Space stops)");
            break;
        }
        case Cmd::backAndPlay:
            if (shuttle) shuttle->stop();
            tonkori::scrub::backAndPlay (edit->getTransport(), insertMarker(), props().getDoubleValue ("tkBackAndPlay", 2.0));
            break;
        case Cmd::metronome:              toggleMetronome(); break;
        case Cmd::automationRead:
        {
            auto& arm = edit->getAutomationRecordManager();
            arm.setReadingAutomation (! arm.isReadingAutomation());
            statusBar.flashMessage (arm.isReadingAutomation() ? "Automation plays back" : "Automation off: parameters stay where you set them");
            menuItemsChanged();
            break;
        }
        case Cmd::pinTracks: case Cmd::pinAndReplace: case Cmd::unpinAll: case Cmd::hideTracks: case Cmd::showAllTracks:
        {
            namespace gr = tonkori::groups;
            auto* um = &edit->getUndoManager();
            const auto selected = getSelectedTracks();
            um->beginNewTransaction ("Track list");
            if (info.commandID == Cmd::pinAndReplace || info.commandID == Cmd::unpinAll)
                for (auto* t : te::getAudioTracks (*edit)) gr::setPinned (*t, false, um);
            if (info.commandID == Cmd::pinTracks || info.commandID == Cmd::pinAndReplace)
                for (auto* t : selected) gr::setPinned (*t, true, um);
            if (info.commandID == Cmd::hideTracks)
                for (auto* t : selected) gr::setHidden (*t, true, um);
            if (info.commandID == Cmd::showAllTracks)
                for (auto* t : te::getAudioTracks (*edit)) gr::setHidden (*t, false, um);
            int hidden = 0, pinned = 0;
            for (auto* t : te::getAudioTracks (*edit)) { hidden += gr::isHidden (*t) ? 1 : 0; pinned += gr::isPinned (*t) ? 1 : 0; }
            statusBar.flashMessage (juce::String (pinned) + " pinned, " + juce::String (hidden) + " hidden (hidden tracks still play and record; Window > Track List shows them all)");
            if (view) view->changed();
            break;
        }
        case Cmd::trackList: showTrackList(); break;
        case Cmd::groupsWindow: showGroupsWindow(); break;
        case Cmd::groupClips:
        {
            auto clips = getSelectedClips();
            if (clips.size() < 2) { statusBar.flashMessage ("Select two or more clips to group (they can be on different tracks)"); break; }
            edit->getUndoManager().beginNewTransaction ("Group clips");
            tonkori::clipgroups::ungroup (*edit, clips, &edit->getUndoManager());
            tonkori::clipgroups::group (clips, &edit->getUndoManager());
            statusBar.flashMessage (juce::String (clips.size()) + " clips grouped: they move, split, copy and delete as one. Ctrl Shift Cmd G ungroups.");
            if (view) view->changed();
            break;
        }
        case Cmd::ungroupClips:
        {
            auto clips = getSelectedClips();
            if (clips.isEmpty()) break;
            edit->getUndoManager().beginNewTransaction ("Ungroup clips");
            tonkori::clipgroups::ungroup (*edit, clips, &edit->getUndoManager());
            statusBar.flashMessage ("Ungrouped: each clip moves on its own again");
            if (view) view->changed();
            break;
        }
        case Cmd::saveClipGroup:     saveClipGroupToLibrary(); break;
        case Cmd::beatDetective:     showBeatDetective(); break;
        case Cmd::takeAutoSnapshot:  takeAutomationSnapshot(); break;
        case Cmd::exportMulti:       exportMixInSeveralFormats(); break;
        case Cmd::computeSpotPositions: computeSpotMicPositions(); break;
        case Cmd::processWithPlugin: processWithPlugin(); break;
        case Cmd::spectralEditor:    showSpectralEditor(); break;
        case Cmd::clipNotes:         showNotes(); break;
        case Cmd::clipLayers:        showLayers(); break;
        case Cmd::layersToTracks:    layersToTracks(); break;
        case Cmd::removeLayers:      removeLayers(); break;
        case Cmd::splitChannelsPair: splitChannels (true); break;
        case Cmd::splitChannelsMono: splitChannels (false); break;
        case Cmd::contentBrowser:    showContentBrowser(); break;
        case Cmd::launcherWindow:    showClipLauncher(); break;
        case Cmd::sharedProject:     showSharedProject(); break;
        case Cmd::routingSheet:      showRouting(); break;
        case Cmd::sketchPad:         showSketch(); break;
        case Cmd::printScorePdf:     printScore(); break;
        case Cmd::referenceStrip:    showReferenceStrip(); break;
        case Cmd::referenceAB:
            if (outputTap != nullptr && outputTap->reference.getTrack() != nullptr)
            {
                const bool b = ! outputTap->reference.listenB.load();
                outputTap->reference.listenB = b;
                statusBar.flashMessage (b ? "B: the reference " + outputTap->reference.getTrack()->name : juce::String ("A: the mix"));
            }
            else statusBar.flashMessage ("Load a reference in Window > Reference Strip first");
            break;
        case Cmd::playAsMpe:
        {
            // a MIDI clip's notes spread over channels 2 to 16 with their own expression, or all on the clip's channel
            auto sel = selectionManager.getSelectedObjects().getItemsOfType<te::MidiClip>();
            if (sel.isEmpty()) { statusBar.flashMessage ("Select a MIDI clip"); break; }
            bool all = true;
            for (auto* c : sel) all = all && c->getMPEMode();
            edit->getUndoManager().beginNewTransaction (all ? "Play as plain MIDI" : "Play as MPE");
            for (auto* c : sel) c->setMPEMode (! all);
            statusBar.flashMessage (all ? "Plays on the clip's channel; per-note expression kept but not sent"
                                        : "Plays as MPE: each note on its own channel (2 to 16), with its bend, pressure and slide");
            break;
        }
        case Cmd::revertUnprocessed:
        {
            namespace cp = tonkori::clipprocess;
            int n = 0;
            edit->getUndoManager().beginNewTransaction ("Revert to Unprocessed");
            for (auto* c : getSelectedClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) n += cp::revertLast (*ac, &edit->getUndoManager()) ? 1 : 0;
            statusBar.flashMessage (n == 0 ? juce::String ("Revert to Unprocessed: none of the selected clips has been processed")
                                           : juce::String (n) + (n == 1 ? " clip plays" : " clips play") + " what it played before its last process");
            if (view) view->changed();
            break;
        }
        case Cmd::abletonLink:
            if (abletonLinkSync != nullptr)
            {
                const bool on = ! abletonLinkSync->isEnabled();
                const auto refused = abletonLinkSync->setEnabled (on);
                statusBar.flashMessage (refused.isNotEmpty() ? refused : on ? "Ableton Link on: this session joins any Link app on the network for tempo, beat phase and start and stop"
                                           : "Ableton Link off: the network no longer changes this session");
                menuItemsChanged();
            }
            break;
        case Cmd::recallAutoSnapshot: showAutomationVersions (false); break;
        case Cmd::deleteAutoSnapshot: showAutomationVersions (true); break;
        case Cmd::clipListWindow:    showClipList(); break;
        case Cmd::replaceClip:       replaceSelectedClips(); break;
        case Cmd::saveTrackPreset:
        {
            auto* t = getTargetTrack();
            if (t == nullptr) break;
            const auto id = t->itemID;
            saveToLibraryAsked (tonkori::presets::trackKind, "Save Track Preset", t->getName() + "'s plug-ins, sends, fader, pan and output", true,
                                [this, id] (bool withAuto)
                                {
                                    auto* tr = edit != nullptr ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit, id)) : nullptr;
                                    return tr != nullptr ? tonkori::presets::trackPayload (*tr, withAuto) : juce::ValueTree();
                                });
            break;
        }
        case Cmd::saveMixerPreset:
            saveToLibraryAsked (tonkori::presets::mixerKind, "Save Mixer Preset", "every strip's fader, pan, mute, solo and sends, and the master", false,
                                [this] (bool) { return edit != nullptr ? tonkori::presets::mixerPayload (*edit) : juce::ValueTree(); });
            break;
        case Cmd::recallTrackPreset:
        {
            auto* t = getTargetTrack();
            if (t == nullptr) break;
            const auto id = t->itemID;
            showLibraryMenu (tonkori::presets::trackKind, "Recall on " + t->getName() + " (its own chain is replaced)", [this, id] (juce::ValueTree item)
            {
                auto* tr = edit != nullptr ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit, id)) : nullptr;
                if (tr == nullptr) return;
                edit->getUndoManager().beginNewTransaction ("Recall track preset");
                tonkori::presets::recallTrack (*tr, tonkori::library::payloadOf (item), &edit->getUndoManager());
                statusBar.flashMessage (tr->getName() + " now has " + item[tonkori::library::nameProp].toString() + "'s chain");
                if (view) view->changed();
            });
            break;
        }
        case Cmd::recallMixerPreset:
            showLibraryMenu (tonkori::presets::mixerKind, "Recall on every strip", [this] (juce::ValueTree item)
            {
                if (edit == nullptr) return;
                edit->getUndoManager().beginNewTransaction ("Recall mixer preset");
                const int n = tonkori::presets::recallMixer (*edit, tonkori::library::payloadOf (item), &edit->getUndoManager());
                statusBar.flashMessage (item[tonkori::library::nameProp].toString() + ": " + juce::String (n) + " strips set");
                if (view) view->changed();
            });
            break;
        case Cmd::insertLibraryItem: showInsertFromLibrary(); break;
        case Cmd::newLinkGroup: newLinkGroupFromSelection(); break;
        case Cmd::suspendGroups:
            tonkori::links::setSuspended (*edit, ! tonkori::links::suspended (*edit));
            statusBar.flashMessage (tonkori::links::suspended (*edit) ? "All groups suspended: each track moves on its own until you turn this off"
                                                                     : "Groups are on again");
            commandManager.commandStatusChanged();
            break;
        case Cmd::newVca:
        {
            juce::Array<te::AudioTrack*> tracks;
            for (auto* t : selectedOrClipTracks()) if (! tonkori::links::isVca (*t) && ! tonkori::groups::isBasic (*t)) tracks.add (t);
            if (tracks.isEmpty()) { statusBar.flashMessage ("Select the tracks the VCA should control, then Track > New VCA from Selected Tracks"); break; }
            edit->getUndoManager().beginNewTransaction ("New VCA");
            if (auto* v = tonkori::links::newVca (*edit, tracks))
            {
                selectionManager.selectOnly (v);
                statusBar.flashMessage (v->getName() + " controls " + juce::String (tracks.size()) + (tracks.size() == 1 ? " track" : " tracks")
                                        + ": its fader lowers or raises them without moving their faders");
                if (view) view->changed();
            }
            break;
        }
        case Cmd::autoModeRead: case Cmd::autoModeTouch: case Cmd::autoModeLatch: case Cmd::autoModeWrite: case Cmd::autoModeTrim:
        {
            namespace am = tonkori::automodes;
            const auto m = (am::Mode) (int) (info.commandID - Cmd::autoModeRead);
            am::setMode (*edit, m);
            static const char* what[] { "automation plays back; nothing is written",
                                        "a control writes while it is held, and goes back to the lane when let go",
                                        "a control writes from its first touch and holds its last value to the end of the pass",
                                        "the whole pass is written: shown lanes hold their starting value, touched controls write their moves",
                                        "a move is an offset: the lane keeps its shape and goes up or down by how far the control moves" };
            statusBar.flashMessage (juce::String ("Automation ") + am::modeName (m) + ": " + what[(int) m]);
            menuItemsChanged();
            break;
        }
        case Cmd::automationWrite:
        {
            auto& arm = edit->getAutomationRecordManager();
            arm.setWritingAutomation (! arm.isWritingAutomation());
            tonkori::automodes::setMode (*edit, arm.isWritingAutomation() ? tonkori::automodes::Mode::touch : tonkori::automodes::Mode::read);
            statusBar.flashMessage (arm.isWritingAutomation() ? "Automation write: move a fader, knob or plug-in control while playing to record it"
                                                              : "Automation write off");
            menuItemsChanged();
            break;
        }
        case Cmd::showVolumeAutomation:
        {
            auto tracks = selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>();
            if (tracks.isEmpty())
                for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::Clip>())
                    if (auto* at = dynamic_cast<te::AudioTrack*> (c->getTrack())) tracks.addIfNotAlreadyThere (at);
            for (auto* t : tracks)
                if (auto* p = tonkori::automation::volumeOf (*t)) tonkori::automation::show (*t, *p, ! tonkori::automation::isShown (*t, *p));
            if (tracks.isEmpty()) statusBar.flashMessage ("Select a track first (or right-click a track > Automation)");
            if (view) view->changed();
            break;
        }
        case Cmd::engineOnOff:            toggleEngine(); break;

        // lane D (MainScripting.inc)
        case Cmd::actionsList:          showActionsWindow(); break;
        case Cmd::recordMacro:          toggleMacroRecording(); break;
        case Cmd::scriptConsole:        showScriptConsole(); break;
        case Cmd::scriptsFolder:
        {
            const auto f = tonkori::script::dataFolder();
            f.getChildFile ("Macros").createDirectory();
            f.getChildFile ("Scripts").createDirectory();
            tonkori::reveal (f.getChildFile ("Scripts"));
            statusBar.flashMessage ("Macros and Scripts are kept in " + f.getFullPathName());
            break;
        }
        case Cmd::reloadExtensions:
            if (scripting != nullptr) { scripting->reloadFromDisk(); scripting->reloadExtensions(); }
            statusBar.flashMessage ("Extensions, macros and scripts read again (Actions > Script Console says how each extension loaded)");
            break;
        case Cmd::extensionsFolder:
            if (scripting != nullptr) { scripting->extensionsFolder().createDirectory(); tonkori::reveal (scripting->extensionsFolder()); }
            statusBar.flashMessage ("Put a .tkext folder here, then Extensions > Reload Extensions");
            break;
        case Cmd::copyExampleExtension: copyExampleExtension(); break;
        case Cmd::clipMuteToggle: case Cmd::timePitchOffline: case Cmd::restoreOriginalAudio: case Cmd::followSessionTempo: case Cmd::warpOnAttacks:
        case Cmd::quantiseWarpGrid: case Cmd::quantiseWarpHalf: case Cmd::clearWarp: case Cmd::muteSelectedTracks: case Cmd::selectTrackClips:
        case Cmd::soloSafeToggle: case Cmd::muteSafeToggle: case Cmd::recordSafeToggle: case Cmd::trackComment: case Cmd::duplicateTracks:
            runEditFunction (info.commandID);
            break;

        default: return false;
    }

    // the view as it is now: a command may have replaced the session (and with it the view)
    if (view != nullptr) view->changed();
    return true;
}

//==============================================================================
// (Actions and Extensions stand before Window; the other menus keep their numbers, by name)
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Clip", "Track", "Plug-ins", "Record", "Transport", "Markers", "View", "Actions", "Extensions", "Window", "Help" };
}

juce::PopupMenu MainComponent::recentSessionsMenu()
{
    juce::PopupMenu m;
    auto files = juce::StringArray::fromLines (props().getValue ("tkRecentSessions"));
    files.removeEmptyStrings();
    for (auto& f : files)
    {
        const juce::File file (f);
        if (file.existsAsFile())
            m.addItem (file.getFileNameWithoutExtension() + "    " + file.getParentDirectory().getFileName(),
                       [this, file] { saveCurrentEdit(); loadEdit (file); });
    }
    if (m.getNumItems() == 0) m.addItem ("No recent sessions", false, false, nullptr);
    else
    {
        m.addSeparator();
        m.addItem ("Clear List", [this] { props().setValue ("tkRecentSessions", juce::String()); });
    }
    return m;
}

void MainComponent::noteRecentSession (const juce::File& f)
{
    auto files = juce::StringArray::fromLines (props().getValue ("tkRecentSessions"));
    files.removeEmptyStrings();
    files.removeString (f.getFullPathName());
    files.insert (0, f.getFullPathName());
    while (files.size() > 12) files.remove (files.size() - 1);
    props().setValue ("tkRecentSessions", files.joinIntoString ("\n"));
}

bool MainComponent::shortcutIsMenuSafe (const juce::KeyPress& k)
{
    // the keys a text box needs (arrows, Home, End, Return, Esc), without Command or Ctrl, are not handed to the
    // menu bar: macOS would give them to it before the name box of a Save dialog saw them (ui/MenuKeys.h)
    return tonkori::keys::menuBarMayTake (k);
}

void MainComponent::addMenuCommand (juce::PopupMenu& menu, juce::CommandID id)
{
    const auto keys = commandManager.getKeyMappings()->getKeyPressesAssignedToCommand (id);
    if (keys.isEmpty() || shortcutIsMenuSafe (keys[0]))
    {
        menu.addCommandItem (&commandManager, id);
        return;
    }
    // the same item, run the same way, but its key is not handed to macOS as the menu bar's own: it is one a text
    // box needs (the key still works in all of Tonkori's own windows, which take it before the menu bar would)
    juce::ApplicationCommandInfo info (id);
    auto* target = commandManager.getTargetForCommand (id, info);
    juce::PopupMenu::Item item (info.shortName.isNotEmpty() ? info.shortName : commandManager.getNameOfCommand (id));
    item.itemID = (int) id;
    item.isEnabled = target != nullptr && (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
    item.isTicked = (info.flags & juce::ApplicationCommandInfo::isTicked) != 0;
    item.shortcutKeyDescription = keys[0].getTextDescriptionWithIcons();
    item.action = [this, id]
    {
        juce::ApplicationCommandTarget::InvocationInfo inv (id);
        inv.invocationMethod = juce::ApplicationCommandTarget::InvocationInfo::fromMenu;
        commandManager.invoke (inv, true);
    };
    menu.addItem (std::move (item));
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String& menuName)
{
    ++menusMade;
    if (menuName == "Actions") return actionsMenu();
    if (menuName == "Extensions") return extensionsMenu();
    {
        static const juce::StringArray numbered { "File", "Edit", "Clip", "Track", "Plug-ins", "Record", "Transport", "Markers", "View", "Window", "Help" };
        if (const int n = numbered.indexOf (menuName); n >= 0) index = n;
    }
    juce::PopupMenu m;
    auto add = [&] (juce::PopupMenu& menu, std::initializer_list<juce::CommandID> ids)
    {
        for (auto id : ids) addMenuCommand (menu, id);
    };
    auto sub = [&] (juce::PopupMenu& menu, const juce::String& name, std::initializer_list<juce::CommandID> ids)
    {
        juce::PopupMenu s;
        add (s, ids);
        menu.addSubMenu (name, s);
    };

    switch (index)
    {
        case 0:   // File
        {
            add (m, { Cmd::newSet });
            m.addSubMenu ("New from Template", templatesMenu());
            add (m, { Cmd::openSet, Cmd::newFromAaf, Cmd::newFromOmf });
            m.addSubMenu ("Open Recent", recentSessionsMenu());
            add (m, { Cmd::closeSession });
            m.addSeparator();
            add (m, { Cmd::save, Cmd::saveAs, Cmd::saveCopy, Cmd::saveCopyWithMedia, Cmd::saveTemplate });
            m.addSeparator();
            add (m, { Cmd::revertToSaved });
            m.addSubMenu ("Revert to Backup", backupsMenu());
            m.addSeparator();
            sub (m, "Import", { Cmd::importAudio, Cmd::importMidi, Cmd::importMusicXml, Cmd::importVideo, Cmd::importTracks, Cmd::importAaf, Cmd::importOmf, Cmd::importEdl, Cmd::importFcpXml, Cmd::importAdl, Cmd::importAdm, Cmd::importBFormat, Cmd::importDdp });
            sub (m, "Export", { Cmd::exportAudio, Cmd::exportMulti, Cmd::exportDsd, Cmd::exportStems, Cmd::exportImmersiveStems, Cmd::exportClips, Cmd::exportMidi, Cmd::exportMusicXml, Cmd::printScorePdf, Cmd::exportVideo, Cmd::exportBroadcastMxf,
                                Cmd::exportAaf, Cmd::exportAafMediaComposer, Cmd::exportOmf, Cmd::exportEdl, Cmd::exportXmeml, Cmd::exportFcpxml, Cmd::exportAdl, Cmd::exportMixMxf, Cmd::exportAdm, Cmd::exportBFormat, Cmd::exportMarkers, Cmd::exportClipList, Cmd::missingPlugins, Cmd::exportDdp, Cmd::exportCdWav });
            add (m, { Cmd::convertToAmbi });
            sub (m, "CD Mastering", { Cmd::cdWindow, Cmd::showCdStrip, Cmd::exportDdp, Cmd::exportCdWav, Cmd::burnCd, Cmd::importDdp, Cmd::verifyDdp });
            m.addSeparator();
            add (m, { Cmd::sessionInfo, Cmd::revealSession });
           #if ! JUCE_MAC
            m.addSeparator();
            add (m, { Cmd::settings, Cmd::shortcutSettings, Cmd::latencySettings });
           #endif
            break;
        }
        case 1:   // Edit
            add (m, { Cmd::undo, Cmd::redo }); m.addSeparator();
            add (m, { Cmd::cut, Cmd::copy, Cmd::paste, Cmd::duplicate, Cmd::deleteSel }); m.addSeparator();
            add (m, { Cmd::selectAll, Cmd::clearSelection }); m.addSeparator();
            add (m, { Cmd::splitClip, Cmd::heal, Cmd::consolidate });
            sub (m, "Trim", { Cmd::trimStartToCursor, Cmd::trimEndToCursor, Cmd::trimToSelection });
            sub (m, "Cursor and Selection", { Cmd::trackAbove, Cmd::trackBelow, Cmd::extendLeft, Cmd::extendRight, Cmd::extendUp, Cmd::extendDown });
            sub (m, "Nudge", { Cmd::nudgeLeft, Cmd::nudgeRight, Cmd::nudgeByGrid, Cmd::nudgeBySample, Cmd::nudgeBy1ms,
                               Cmd::nudgeBy10ms, Cmd::nudgeBy100ms, Cmd::nudgeByFrame, Cmd::nudgeByBar });
            add (m, { Cmd::insertSilence, Cmd::deleteTime, Cmd::spotClip }); m.addSeparator();
            sub (m, "Source-Destination (Pyramix)", { Cmd::sdSrcIn, Cmd::sdSrcOut, Cmd::sdDstIn, Cmd::sdDstOut, Cmd::sdOverwrite, Cmd::sdInsert, Cmd::sdClear, Cmd::sdTakeLayout });
            m.addSeparator();
            sub (m, "Tool", { Cmd::toolSmart, Cmd::toolRange, Cmd::toolGrab, Cmd::toolTrim, Cmd::toolFade, Cmd::toolSplit, Cmd::toolScrub });
            sub (m, "Edit Mode", { Cmd::modeSlip, Cmd::modeGrid, Cmd::modeShuffle, Cmd::modeSpot });
            sub (m, "Grid", { Cmd::gridNarrow, Cmd::gridWiden, Cmd::gridTriplet, Cmd::snapToggle });
            break;
        case 2:   // Clip
        {
            add (m, { Cmd::rename, Cmd::batchRename, Cmd::deactivate, Cmd::clipMuteToggle, Cmd::reverseClip, Cmd::removeSilence }); m.addSeparator();
            add (m, { Cmd::groupClips, Cmd::ungroupClips, Cmd::saveClipGroup, Cmd::insertLibraryItem }); m.addSeparator();
            add (m, { Cmd::replaceClip, Cmd::beatDetective }); m.addSeparator();
            add (m, { Cmd::clipNotes, Cmd::clipLayers, Cmd::layersToTracks, Cmd::removeLayers }); m.addSeparator();
            add (m, { Cmd::spectralEditor, Cmd::processWithPlugin, Cmd::revertUnprocessed, Cmd::playAsMpe }); m.addSeparator();
            add (m, { Cmd::overwriteOnDrop }); m.addSeparator();
            juce::PopupMenu fadesMenu;
            add (fadesMenu, { Cmd::fadeEditor, Cmd::createFades, Cmd::deleteFades }); fadesMenu.addSeparator();
            add (fadesMenu, { Cmd::toggleClipFades, Cmd::toggleAutoFade });
            m.addSubMenu ("Fades", fadesMenu);
            add (m, { Cmd::crossfadeEditor });
            sub (m, "Clip Gain", { Cmd::clipGainUp, Cmd::clipGainDown, Cmd::toggleGainLines, Cmd::clearGainLine });
            juce::PopupMenu stretchMenu;
            add (stretchMenu, { Cmd::timePitchOffline, Cmd::restoreOriginalAudio, Cmd::resetStretch });
            stretchMenu.addItem ("Tip: Opt-drag a clip edge to stretch; set % and pitch in the Inspector", false, false, nullptr);
            m.addSubMenu ("Time & Pitch", stretchMenu);
            sub (m, "Tempo and Warp", { Cmd::followSessionTempo, Cmd::warpOnAttacks, Cmd::quantiseWarpGrid, Cmd::quantiseWarpHalf, Cmd::clearWarp });
            sub (m, "Takes", { Cmd::toggleLanes, Cmd::promoteToMain });
            sub (m, "Split Channels", { Cmd::splitChannelsPair, Cmd::splitChannelsMono });
            m.addSubMenu ("Field Recorder", fieldRecorderMenu());
            m.addSubMenu ("Speech-to-Text", speechMenu());
            m.addSeparator();
            add (m, { Cmd::findSimilar, Cmd::nextSimilar, Cmd::prevSimilar, Cmd::clearSimilar });
            m.addSeparator();
            add (m, { Cmd::separateStems });
            sub (m, "Convert to MIDI", { Cmd::melodyToMidi, Cmd::harmonyToMidi, Cmd::drumsToMidi, Cmd::midiMuteSource });
            sub (m, "MIDI Editor", { Cmd::openPianoRoll, Cmd::openDrumEditor, Cmd::openScore });
            add (m, { Cmd::insertMidiClip, Cmd::captureMidi, Cmd::quantiseMidi });
            break;
        }
        case 3:   // Track
        {
            add (m, { Cmd::insertAudioTrack, Cmd::insertInstrumentTrack, Cmd::insertMidiTrack, Cmd::insertBus }); m.addSeparator();
            add (m, { Cmd::armSelected, Cmd::soloSelected, Cmd::muteSelectedTracks, Cmd::selectTrackClips, Cmd::showVolumeAutomation });
            sub (m, "Safe", { Cmd::soloSafeToggle, Cmd::muteSafeToggle, Cmd::recordSafeToggle });
            add (m, { Cmd::duplicateTracks, Cmd::trackComment });
            sub (m, "Solo Mode", { Cmd::soloLatching, Cmd::soloExclusive, Cmd::soloMomentary, Cmd::soloAfl, Cmd::soloPfl, Cmd::soloListenOutput });
            sub (m, "Pin and Hide", { Cmd::pinTracks, Cmd::pinAndReplace, Cmd::unpinAll, Cmd::hideTracks, Cmd::showAllTracks, Cmd::trackList });
            sub (m, "Presets", { Cmd::saveTrackPreset, Cmd::recallTrackPreset, Cmd::factoryChain, Cmd::saveMixerPreset, Cmd::recallMixerPreset });
            m.addSeparator();
            add (m, { Cmd::groupTracks, Cmd::folderTracks, Cmd::ungroupTracks, Cmd::foldGroup, Cmd::newBasicFolder, Cmd::newRoutingFolder });
            add (m, { Cmd::newLinkGroup, Cmd::suspendGroups, Cmd::newVca, Cmd::groupsWindow });
            add (m, { Cmd::separateStems, Cmd::computeSpotPositions });
            sub (m, "Convert to MIDI", { Cmd::melodyToMidi, Cmd::harmonyToMidi, Cmd::drumsToMidi, Cmd::midiMuteSource });
            sub (m, "Activate / Deactivate", { Cmd::toggleTrack1, Cmd::toggleTrack2, Cmd::toggleTrack3, Cmd::toggleTrack4,
                                               Cmd::toggleTrack5, Cmd::toggleTrack6, Cmd::toggleTrack7, Cmd::toggleTrack8 });
            addPanLawMenu (m);
            m.addSeparator();
            add (m, { Cmd::freezeTrack, Cmd::commitTrack });
            m.addSeparator();
            {
                juce::PopupMenu imm, beds;
                for (int i = 0; i < (int) tonkori::immersive::presets().size(); ++i)
                    beds.addCommandItem (&commandManager, Cmd::immMakeBed0 + i, tonkori::immersive::presets()[(size_t) i].name);
                imm.addCommandItem (&commandManager, Cmd::immMakeObject);
                imm.addCommandItem (&commandManager, Cmd::immPanner, "Panner...");
                imm.addSubMenu ("Make Bed", beds);
                imm.addCommandItem (&commandManager, Cmd::immMakeAmbi);
                imm.addCommandItem (&commandManager, Cmd::immRemove);
                imm.addSeparator();
                imm.addCommandItem (&commandManager, Cmd::immMonitor, "Tonkori Immersive Monitor...");
                m.addSubMenu ("Tonkori Immersive", imm);
            }
            m.addSeparator();
            add (m, { Cmd::toggleLanes, Cmd::removeVideo });
            break;
        }
        case 4:   // Plug-ins
        {
            namespace tp = tonkori::plugins;
            add (m, { Cmd::pluginSearch });
            if (pluginService != nullptr)
            {
                // favourites and recent, straight onto the selected track
                juce::PopupMenu favs, recent;
                for (auto& e : pluginService->entries())
                    if (e.favourite && ! e.hidden && e.kind != tp::Kind::instrument)
                    {
                        const auto key = e.key;
                        favs.addItem (e.name + "  (" + e.vendor + ")", [this, key] {
                            if (auto* x = pluginService->find (key)) if (auto* t = dynamic_cast<te::AudioTrack*> (getSelectedTracks().getFirst()))
                                pluginService->insert (*edit, t->pluginList, tonkori::ui::insertIndexFor (*t), *x); });
                    }
                for (auto& k : pluginService->prefs.recent)
                    if (auto* e = pluginService->find (k); e != nullptr && e->kind != tp::Kind::instrument)
                        recent.addItem (e->name + "  (" + e->vendor + ")", [this, k] {
                            if (auto* x = pluginService->find (k)) if (auto* t = dynamic_cast<te::AudioTrack*> (getSelectedTracks().getFirst()))
                                pluginService->insert (*edit, t->pluginList, tonkori::ui::insertIndexFor (*t), *x); });
                if (favs.getNumItems() == 0) favs.addItem ("None yet: right-click a plug-in in the Manager or Search", false, false, nullptr);
                if (recent.getNumItems() == 0) recent.addItem ("None yet", false, false, nullptr);
                m.addSubMenu ("Insert Favourite on Selected Track", favs);
                m.addSubMenu ("Insert Recent on Selected Track", recent);
                m.addSeparator();
                add (m, { Cmd::pluginList });
                m.addSeparator();
                add (m, { Cmd::pluginScanNew, Cmd::pluginRescanAll, Cmd::pluginRetryFailed });
                juce::PopupMenu fmt;
                const auto pref = pluginService->prefs.preferredFormat;
                fmt.addItem ("VST3 (needed for Melodyne / ARA)", true, pref == "VST3", [this] { pluginService->setPreferredFormat ("VST3"); });
                fmt.addItem ("Audio Unit", true, pref == "AudioUnit", [this] { pluginService->setPreferredFormat ("AudioUnit"); });
                m.addSubMenu ("When a Plug-in Is Both AU and VST3, Use", fmt);
                m.addSeparator();
                const int n = (int) pluginService->entries().size(), failed = pluginService->list().getBlacklistedFiles().size();
                m.addItem (juce::String (n) + " plug-ins in the library" + (failed > 0 ? ", " + juce::String (failed) + " failed to scan" : juce::String()),
                           false, false, nullptr);
            }
            break;
        }
        case 5:   // Record
            add (m, { Cmd::record, Cmd::quickPunch, Cmd::punch }); m.addSeparator();
            add (m, { Cmd::preRollToggle, Cmd::postRollToggle, Cmd::countInToggle, Cmd::metronome }); m.addSeparator();
            add (m, { Cmd::bgRecToggle });
            sub (m, "Capture from Background Recording", { Cmd::capture10, Cmd::capture30, Cmd::capture60, Cmd::capture300 });
            add (m, { Cmd::bgRecSettings }); m.addSeparator();
            add (m, { Cmd::showRecorders, Cmd::runRecorders }); m.addSeparator();
            add (m, { Cmd::takeNote, Cmd::takeLog, Cmd::recLock, Cmd::recordLock }); m.addSeparator();
            add (m, { Cmd::armSelected });
            break;
        case 6:   // Transport
            add (m, { Cmd::playStop, Cmd::continuePlay, Cmd::playSelection, Cmd::stopOnly }); m.addSeparator();
            add (m, { Cmd::loopOnOff, Cmd::loopSelection, Cmd::selectLoopContents, Cmd::setLoopStart, Cmd::setLoopEnd });
            sub (m, "Loop Length", { Cmd::loopLonger, Cmd::loopShorter, Cmd::loopDouble, Cmd::loopHalve }); m.addSeparator();
            sub (m, "Go To", { Cmd::insertMarkerToStart, Cmd::insertMarkerToEnd, Cmd::insertMarkerToPlayhead, Cmd::prevMarker, Cmd::nextMarker, Cmd::prevTransient, Cmd::nextTransient });
            sub (m, "Shuttle", { Cmd::shuttleBack4, Cmd::shuttleBack1, Cmd::shuttleBackQuarter, Cmd::shuttleStop, Cmd::shuttleFwdQuarter, Cmd::shuttleFwd1, Cmd::shuttleFwd4, Cmd::backAndPlay });
            add (m, { Cmd::playFromStart });
            m.addSeparator();
            add (m, { Cmd::automationRead, Cmd::automationWrite, Cmd::automationFollowsClips, Cmd::envelopesOnClips });
            sub (m, "Automation Mode", { Cmd::autoModeRead, Cmd::autoModeTouch, Cmd::autoModeLatch, Cmd::autoModeWrite, Cmd::autoModeTrim });
            sub (m, "Automation Snapshots", { Cmd::takeAutoSnapshot, Cmd::recallAutoSnapshot, Cmd::deleteAutoSnapshot }); m.addSeparator();
            add (m, { Cmd::syncSettings, Cmd::abletonLink, Cmd::midiClockOut }); m.addSeparator();
            add (m, { Cmd::midiLearnWindow, Cmd::midiLearnOnOff, Cmd::controlSurfaces }); m.addSeparator();
            add (m, { Cmd::bufferTracking, Cmd::bufferMixing }); m.addSeparator();
            add (m, { Cmd::engineOnOff });
            break;
        case 7:   // Markers
            add (m, { Cmd::addMarker, Cmd::prevMarker, Cmd::nextMarker, Cmd::markerList });
            if (edit)
            {
                auto markers = edit->getMarkerManager().getMarkers();
                if (! markers.isEmpty()) { m.addSeparator(); m.addSectionHeader ("Go to marker"); }
                for (auto* mk : markers)
                {
                    const auto t = mk->getPosition().getStart();
                    m.addItem (mk->getName() + "    " + (view ? view->format (t) : juce::String()), [this, t] { locateLive (t); });
                }
            }
            break;
        case 8:   // View
        {
            add (m, { Cmd::zoomIn, Cmd::zoomOut, Cmd::fitWidth, Cmd::zoomToSelection, Cmd::zoomBack }); m.addSeparator();
            add (m, { Cmd::collapseAllTracks }); m.addSeparator();
            add (m, { Cmd::showTempoTrack, Cmd::showCdStrip });
            sub (m, "Grid Lines", { Cmd::gridDim, Cmd::gridStandard, Cmd::gridBright, Cmd::gridOpacity25, Cmd::gridOpacity50, Cmd::gridOpacity75, Cmd::gridOpacity100 });
            {
                namespace th = tonkori::ui;
                const auto current = getTheme();
                juce::PopupMenu themesMenu;
                themesMenu.addSectionHeader ("Auto");
                for (auto& a : th::autoPairs()) themesMenu.addItem (a.name, true, current == a.name, [this, n = juce::String (a.name)] { setTheme (n); });
                themesMenu.addSectionHeader ("Light");
                for (auto& p : th::palettes()) if (p.light) themesMenu.addItem (juce::String (p.name) + th::sep() + p.role, true, current == p.name, [this, n = juce::String (p.name)] { setTheme (n); });
                themesMenu.addSectionHeader ("Dark");
                for (auto& p : th::palettes()) if (! p.light) themesMenu.addItem (juce::String (p.name) + th::sep() + p.role, true, current == p.name, [this, n = juce::String (p.name)] { setTheme (n); });
                themesMenu.addSeparator();
                themesMenu.addItem ("Appearance Settings...", [this] { showSettings (4); });
                m.addSubMenu ("Interface Colors", themesMenu);
                m.addSeparator();
            }
            add (m, { Cmd::follow, Cmd::toggleGainLines }); m.addSeparator();
            if (view != nullptr)
            {
                namespace sp = tonkori::ui::spectral;
                juce::PopupMenu wc;
                wc.addItem ("Track colour", true, view->waveMode == sp::Mode::trackColour, [this] { setWaveMode (sp::Mode::trackColour); });
                wc.addItem ("Frequency colours (Comparisonics, as Samplitude)", true, view->waveMode == sp::Mode::comparisonics, [this] { setWaveMode (sp::Mode::comparisonics); });
                wc.addItem ("Pitch colours (WaveColor, as Sequoia)", true, view->waveMode == sp::Mode::waveColor, [this] { setWaveMode (sp::Mode::waveColor); });
                wc.addSeparator();
                wc.addItem ("Frequency colours in spectra, meters and plug-ins", true, sp::inSpectra(), [this] { setSpectraColours (! tonkori::ui::spectral::inSpectra()); });
                m.addSubMenu ("Waveform Colours", wc);
            }
            if (meterHub != nullptr)
            {
                juce::PopupMenu scales, refs;
                const auto names = tonkori::meters::scaleNames();
                for (int i = 0; i < names.size(); ++i)
                    scales.addItem (names[i], true, (int) meterHub->scale == i, [this, i] { meterHub->setScale ((tonkori::meters::Scale) i); });
                scales.addSeparator();
                for (float r : { -18.0f, -20.0f, -14.0f, -12.0f, -9.0f })
                    refs.addItem ("0 VU / alignment = " + juce::String ((int) r) + " dBFS" + (r == -18.0f ? "  (EBU R68)" : r == -20.0f ? "  (SMPTE RP155)" : ""),
                                  true, std::abs (meterHub->referenceDbfs - r) < 0.1f, [this, r]
                                  {
                                      meterHub->setReference (r);
                                      if (edit != nullptr && edit->state.hasProperty (tonkori::templates::meterReferenceId)) edit->state.setProperty (tonkori::templates::meterReferenceId, r, nullptr);
                                  });
                scales.addSubMenu ("Reference Level", refs);
                m.addSubMenu ("Meter Scale", scales);
                m.addSeparator();
            }
            add (m, { Cmd::fullScreen });
            break;
        }
        case 9:   // Window
            add (m, { Cmd::toggleInspector, Cmd::toggleMixer, Cmd::dockMixer, Cmd::classicConsole });
            addDeskViewMenu (m);
            add (m, { Cmd::transportWindow, Cmd::totalMixWindow, Cmd::captureSpace, Cmd::powerWindow, Cmd::performanceWindow, Cmd::assistantWindow, Cmd::askClaude, Cmd::talkToClaude, Cmd::llmWindow }); m.addSeparator();
            add (m, { Cmd::listenMode }); m.addSeparator();
            addWindowConfigMenu (m); m.addSeparator();
            {
                juce::PopupMenu sizes;
                for (int i = 0; i < 4; ++i)
                    sizes.addItem (tonkori::ui::textScaleName (i), true, getTextSizeStep() == i, [this, i] { setTextSizeStep (i); });
                sizes.addSeparator();
                add (sizes, { Cmd::textLarger, Cmd::textSmaller });
                m.addSubMenu ("Text Size", sizes);
                m.addSeparator();
            }
            add (m, { Cmd::contentBrowser, Cmd::routingSheet, Cmd::sharedProject, Cmd::launcherWindow, Cmd::sketchPad, Cmd::referenceStrip, Cmd::referenceAB, Cmd::trackList, Cmd::groupsWindow, Cmd::clipListWindow, Cmd::meterBridge, Cmd::loudnessWindow, Cmd::liveLoudness, Cmd::videoWindow, Cmd::markerList, Cmd::cdWindow, Cmd::takeLog, Cmd::sessionNotes, Cmd::pluginList });
            m.addSubMenu ("Video Tracks", videoTracksMenu());
            add (m, { Cmd::immersiveMonitorSection });
            m.addSeparator();
            add (m, { Cmd::actionsList, Cmd::scriptConsole });
            break;
        case 10:  // Help
        {
            add (m, { Cmd::usersManual });
            m.addItem ("Shortcut Booklet (PDF, printable)", [this]
            {
                const auto pdf = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                                     .getChildFile ("Contents/Resources/Tonkori Shortcut Booklet.pdf");
                if (pdf.existsAsFile()) pdf.startAsProcess();
                else browse ("https://github.com/maamo-maker/tonkori-daw/releases/latest");
            });
            add (m, { Cmd::shortcutSettings });
            juce::PopupMenu sets;
            for (int i = 0; i < tonkori::keys::profileNames().size(); ++i)
                sets.addItem (tonkori::keys::profileNames()[i], true, (int) keyProfile == i,
                              [this, i] { applyKeyProfile ((tonkori::keys::Profile) i, true); statusBar.flashMessage ("Shortcuts: " + tonkori::keys::profileNames()[i]); });
            m.addSubMenu ("Shortcut Set", sets);
            m.addSeparator();
            const bool online = ! tonkori::net::unplugged();                 // Unplugged: the web pages are there, greyed, and say why
            const juce::String off = online ? "" : "  (Unplugged is on)";
            m.addItem ("Tonkori DAW on GitHub (releases, notes)" + off, online, false, [this] { browse ("https://github.com/maamo-maker/tonkori-daw/releases"); });
            m.addItem ("Feature Map" + off, online, false, [this] { browse ("https://github.com/maamo-maker/tonkori-daw/blob/main/docs/FEATURE-MAP.md"); });
            m.addItem ("Tonkori Immersive Load Test...", [this] { showImmersiveLoadTest(); });
            m.addItem ("Benchmark...", [this] { showBenchmark(); });
            m.addItem ("New Stress Session (128 Tracks)", [this] { newStressSession(); });
            m.addSeparator();
            {
                juce::PopupMenu own;
                add (own, { Cmd::llmLibrary, Cmd::llmNotebook, Cmd::llmExam, Cmd::llmUpgrades, Cmd::llmCheckThisMac, Cmd::llmSettings });
                m.addSubMenu ("Tonkori LLM", own);
            }
            add (m, { Cmd::licences });
            m.addSeparator();
           #if ! JUCE_MAC
            add (m, { Cmd::aboutTonkori });          // on a Mac it is the first item of the Tonkori DAW menu
           #endif
            m.addItem ("Version " + tonkori::build::describe (ProjectInfo::versionString), false, false, nullptr);
            m.addItem ("Engine: " + tonkori::EngineProfile::describe (engine), false, false, nullptr);
            break;
        }
        default: break;
    }

    return m;
}

#include "MainCd.inc"
#include "MainSafety.inc"
#include "MainExchange.inc"
#include "MainInterchange.inc"
#include "MainSync.inc"
#include "MainScripting.inc"
#include "MainRecording.inc"
#include "MainMidiControl.inc"
#include "MainSurfaces.inc"
#include "MainImmersiveStems.inc"
#include "MainSpeech.inc"
#include "MainLlm.inc"
#include "MainWindowConfigs.inc"
#include "MainDesk.inc"
#include "MainNotes.inc"
#include "MainArrows.inc"
#include "MainImmersive.inc"
#include "MainImmersiveAmbi.inc"
#include "MainChains.inc"
#include "MainImmersivePanner.inc"
#include "MainSoak.inc"
#include "MainStress.inc"
#include "MainMusicXml.inc"
#include "MainVideo.inc"
#include "MainMusicTools.inc"
#include "MainShared.inc"
#include "MainRouting.inc"
#include "MainSpectral.inc"
#include "MainNotesDock.inc"
#include "MainLayers.inc"
#include "MainSplitChannels.inc"
#include "MainFoldown.inc"
#include "MainAdm.inc"
#include "MainMiniatures.inc"
#include "testing/Robot.inc"

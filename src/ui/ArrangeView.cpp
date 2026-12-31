#include "../model/TrackOps.h"
#include "../model/MultiEdit.h"
#include "AutomationMenu.h"
#include "../model/TrackSafe.h"
#include "../model/SoloModes.h"
#include "../model/LinkGroups.h"
#include "../model/Scrub.h"
#include "ArrangeView.h"
#include "Magnet.h"
#include "GridCue.h"
#include "Wheel.h"
#include "model/SessionFiles.h"
#include "ui/ContextMenu.h"
#include "../model/Automation.h"
#include "../model/TempoWarp.h"
#include "TimePitchDialog.h"
#include "CdStrip.h"
#include "LayerLanes.h"
#include "Theme.h"
#include "Material.h"
#include "DropLine.h"
#include "../engine/Power.h"
#include "PluginMenu.h"
#include "../model/ClipFades.h"
#include "../model/GainLine.h"
#include "../model/ClipEnvelopes.h"
#include "../model/Takes.h"
#include "../speech/SpeechEdit.h"
#include "../model/Overwrite.h"
#include "../model/Stretch.h"
#include "../model/Crossfade.h"
#include "../model/Routing.h"
#include "../model/Groups.h"
#include "../model/RecordFrom.h"
#include "ThumbHold.h"
#include "../model/ParamUndo.h"
#include "../model/AutoModes.h"

namespace tonkori::ui
{
using namespace tracktion::literals;

//==============================================================================
namespace
{
    juce::Array<te::AudioTrack*> visibleTracks (te::Edit& e)  { return tonkori::groups::visibleTracks (e); }   // a folded group hides its members

    /** The fold arrow on a group track's header: pointing right when folded, down when open. */
    struct FoldArrow : public juce::Button
    {
        FoldArrow() : juce::Button ("fold") { setWantsKeyboardFocus (false); }
        bool folded = false;
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            juce::Path p;
            if (folded) p.addTriangle (c.x - 3.0f, c.y - 5.0f, c.x - 3.0f, c.y + 5.0f, c.x + 4.5f, c.y);
            else        p.addTriangle (c.x - 5.0f, c.y - 3.0f, c.x + 5.0f, c.y - 3.0f, c.x, c.y + 4.5f);
            g.setColour (over ? colours::text : colours::textDim);
            g.fillPath (p);
        }
    };

    juce::Colour colourFor (te::Track& t, int index)
    {
        return colours::trackColourFor (t.getColour(), (int) t.state.getProperty ("tkColourSlot", -1), index);
    }

    /** A track's own colour, the same wherever it is drawn: by its place among all the tracks (folding a group
        hides tracks but changes no one's colour). */
    juce::Colour colourOf (te::AudioTrack& t)
    {
        return colourFor (t, juce::jmax (0, te::getAudioTracks (t.edit).indexOf (&t)));
    }

    /** The colour an automation lane draws in: its track's, a little brighter so a line reads on the dark floor. */
    juce::Colour laneColourFor (te::AudioTrack& t, te::Edit& e)
    {
        juce::ignoreUnused (e);
        auto c = colourOf (t);
        return c.withSaturation (juce::jmin (0.75f, c.getSaturation() + 0.1f)).withBrightness (juce::jmax (0.74f, c.getBrightness()));
    }

    juce::Array<te::InputDeviceInstance*> inputsFor (te::AudioTrack& t)
    {
        return t.edit.getEditInputDevices().getDevicesForTargetTrack (t);
    }

    bool isArmed (te::AudioTrack& t)
    {
        for (auto* in : inputsFor (t))
            if (in->isRecordingEnabled (t.itemID)) return true;
        return false;
    }

    void toggleArm (te::AudioTrack& t)
    {
        t.edit.getUndoManager().beginNewTransaction ("Record arm");
        tonkori::links::toggleArm (t);       // with its mix groups; record safe and locked arms stay as they are
    }

    juce::String dbText (float db)  { return db <= -95.0f ? juce::String ("-inf") : juce::String (db, 1); }

    //==============================================================================
    // Row layout shared by the headers and the canvas: each track's main row, then its
    // take lanes when shown. The picture track sits above, fixed (not scrolled).
    constexpr int videoRowHeight = 56;
    int videoHeight (const ViewState& vs)  { return vs.video.present ? videoRowHeight : 0; }

    struct Row { te::AudioTrack* track = nullptr; int lane = 0; int y = 0, h = 0; };   // lane > 0 take lane, < 0 automation lane; from LayerLanes::first on a layer's
    constexpr int automationRowHeight = 84;

    int laneRowHeight (const ViewState& vs, te::AudioTrack& t) { return juce::jmax (34, (int) (vs.getTrackHeight (t) * 0.62)); }

    /** The pinned tracks' rows end here (they sit under the video row and do not scroll); 0 when none is pinned. */
    int pinnedBottom (const ViewState& vs);

    std::vector<Row> layoutRows (const ViewState& vs)
    {
        std::vector<Row> r;
        // pinned tracks first, from the top, not scrolled (Pro Tools' Track Pin); then the rest, scrolled below them
        auto all = visibleTracks (vs.edit);
        juce::Array<te::AudioTrack*> pinned, rest;
        for (auto* t : all) (tonkori::groups::isPinned (*t) ? pinned : rest).add (t);
        int y = videoHeight (vs);
        bool inPinned = true;
        auto order = pinned;
        order.addArray (rest);
        for (auto* t : order)
        {
            if (inPinned && ! tonkori::groups::isPinned (*t)) { inPinned = false; y -= vs.scrollY; }
            const int h = vs.getTrackHeight (*t);
            r.push_back ({ t, 0, y, h });
            y += h;
            if (tonkori::takes::lanesShown (*t))
                for (int lane = 1, n = tonkori::takes::numLanes (*t); lane <= n; ++lane)
                {
                    const int lh = laneRowHeight (vs, *t);
                    r.push_back ({ t, lane, y, lh });
                    y += lh;
                }
            for (int k = 0, n = LayerLanes::rowsOf (*t); k < n; ++k)
            {
                const int lh = LayerLanes::heightFor (h);
                r.push_back ({ t, LayerLanes::first + k, y, lh });
                y += lh;
            }
            // automation lanes: lane = -1, -2, ...
            const auto autos = tonkori::automation::lanes (*t);
            for (int k = 0; k < autos.size() && ! tonkori::automation::folded (*t); ++k)
            {
                r.push_back ({ t, -1 - k, y, automationRowHeight });
                y += automationRowHeight;
            }
        }
        // rows scrolled wholly under the pinned ones are not there (nothing to draw, nothing to hit)
        const int pb = pinnedBottom (vs);
        if (pb > 0)
            r.erase (std::remove_if (r.begin(), r.end(), [pb] (const Row& row) { return ! tonkori::groups::isPinned (*row.track) && row.y + row.h <= pb; }), r.end());
        return r;
    }

    int pinnedBottom (const ViewState& vs)
    {
        int y = 0;
        bool any = false;
        for (auto* t : visibleTracks (vs.edit))
            if (tonkori::groups::isPinned (*t))
            {
                any = true;
                y += vs.getTrackHeight (*t);
                if (tonkori::takes::lanesShown (*t)) for (int lane = 1, n = tonkori::takes::numLanes (*t); lane <= n; ++lane) y += laneRowHeight (vs, *t);
                y += LayerLanes::rowsOf (*t) * LayerLanes::heightFor (vs.getTrackHeight (*t));
                if (! tonkori::automation::folded (*t)) y += automationRowHeight * tonkori::automation::lanes (*t).size();
            }
        return any ? videoHeight (vs) + y : 0;
    }

    // Gain line display range: +12 dB at the top of the waveform, -36 dB at the bottom.
    constexpr double gainTop = 12.0, gainBottom = -36.0;
    float gainToY (double db, juce::Rectangle<float> wave)  { return wave.getY() + (float) ((gainTop - juce::jlimit (gainBottom, gainTop, db)) / (gainTop - gainBottom)) * wave.getHeight(); }
    double yToGain (float y, juce::Rectangle<float> wave)   { return gainTop - (double) ((y - wave.getY()) / juce::jmax (1.0f, wave.getHeight())) * (gainTop - gainBottom); }
}

//==============================================================================
/** Renders a clip's warp in the background (progress window), then points the clip at it. Cancelled or failed, the clip plays
    the audio it had, and its markers go back to where that audio has them. */
inline void runWarp (te::AudioClipBase& clip, std::function<void()> done = {})
{
    struct Job : public tonkori::ProgressWindow
    {
        Job (tonkori::tempo::WarpPlan pl, juce::AudioFormatManager& f, te::Clip* c, std::function<void()> d)
            : ProgressWindow ("Warping...", true, true, -1), plan (std::move (pl)), fm (f), clip (c), done (std::move (d)) {}
        void run() override { result = tonkori::tempo::renderWarpFile (plan, fm, [this] (double v) { setProgress (v); return ! threadShouldExit(); }); }
        void threadComplete (bool) override
        {
            const bool said = stoppedForMemory();
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (clip.get()))
            {
                if (result) tonkori::tempo::finishWarp (*ac, plan);
                else tonkori::tempo::keepWarp (*ac);
            }
            if (! said && result.why.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Warp", result.why + " The clip plays as it did.");
            if (done) done();
            delete this;
        }
        tonkori::tempo::WarpPlan plan;
        juce::AudioFormatManager& fm;
        te::Selectable::WeakRef clip;                  // (not held: a session closed while this renders takes its clips with it)
        std::function<void()> done;
        tonkori::stretch::Result result;
    };
    auto plan = tonkori::tempo::planWarp (clip);
    if (plan.identity || plan.dest.existsAsFile()) { tonkori::tempo::finishWarp (clip, plan); if (done) done(); return; }
    (new Job (plan, clip.edit.engine.getAudioFileFormatManager().readFormatManager, &clip, done))->launch();
}

/** The clip menu's warp actions, also reached from the Inspector: 61 follow session tempo, 62 markers at
    transients, 63 quantize to the grid, 65 clear, 66 quantize halfway. One undo step each. */
inline void warpAction (tonkori::ui::ViewState& vs, te::AudioClipBase& a, int r)
{
    if (r == 61)
    {
        vs.edit.getUndoManager().beginNewTransaction ("Follow session tempo");
        if (a.getAutoTempo()) a.setAutoTempo (false);
        else tonkori::tempo::followSessionTempo (a, vs.edit.tempoSequence.getBpmAt (a.getPosition().getStart()));
        vs.changed();
        return;
    }
    std::vector<tonkori::tempo::Attack> attacks;
    if (r == 62)
    {
        tonkori::tempo::AttackSearch search;
        const te::Clip::Ptr keep (&a);
        const auto alive = vs.alive();
        if (! tonkori::tempo::attackSearch (a, search, true)
            || ! tonkori::runListening ("Finding the attacks...", search.source.seconds(), [&] (std::function<bool (double)> progress) { return tonkori::tempo::attacks (search, 0.08, attacks, progress); })
            || alive.expired()) return;
    }
    vs.edit.getUndoManager().beginNewTransaction ("Warp");
    if (r == 62) tonkori::tempo::addMarkersAt (a, attacks);
    if (r == 63 || r == 66)
    {
        const double gridBeats = juce::jmax (1.0 / 16.0, vs.gridBeats (a.getPosition().getStart()).inBeats());
        tonkori::tempo::quantiseMarkers (a, gridBeats, r == 66 ? 0.5 : 1.0);
    }
    if (r == 65) { tonkori::tempo::clearWarp (a); vs.changed(); return; }
    runWarp (a, [&vs, alive = vs.alive()] { if (! alive.expired()) vs.changed(); });
}

/** Detects a clip's tempo and offers what to do with it. */
inline void detectTempoFor (te::AudioClipBase& clip, ViewState& vs)
{
    te::Clip::Ptr keep (&clip);
    const auto here = vs.alive();
    tonkori::a2m::ClipStream source;
    tonkori::tempo::Estimate est;
    auto unread = std::make_shared<std::atomic<bool>> (! tonkori::a2m::ClipStream::of (clip, source));
    if (! *unread && ! tonkori::runListening ("Detecting the tempo...", source.seconds(), [&] (std::function<bool (double)> progress) { return tonkori::tempo::detect (source, est, progress, unread); }))
        return;                                        // cancelled, or stopped for the memory it took (said there)
    if (here.expired()) return;
    if (*unread) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Detect tempo", "This clip's audio could not be read."); return; }
    if (est.bpm <= 0) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Detect tempo", "No steady beat found in this clip."); return; }
    const auto bpm = std::round (est.bpm * 100.0) / 100.0;
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (bpm, 2) + " BPM, first beat at " + juce::String (est.firstBeat, 3) + " s into the clip"
                        + (est.confidence < 0.25 ? "  (not sure)" : ""));
    m.addItem ("Set the session tempo to " + juce::String (bpm, 2) + " BPM", [&vs, bpm, alive = vs.alive()]
    {
        if (alive.expired()) return;
        vs.edit.getUndoManager().beginNewTransaction ("Session tempo");
        tonkori::tempo::setSessionTempo (vs.edit, bpm);
        vs.changed();
    });
    m.addItem ("...and line the clip's first beat up with the nearest bar", [&vs, bpm, keep, est, alive = vs.alive()]
    {
        auto* ac = dynamic_cast<te::AudioClipBase*> (keep.get());
        if (ac == nullptr || alive.expired()) return;
        vs.edit.getUndoManager().beginNewTransaction ("Session tempo from clip");
        tonkori::tempo::setSessionTempo (vs.edit, bpm);
        auto& ts = vs.edit.tempoSequence;
        const double beatTime = ac->getPosition().getStart().inSeconds() + est.firstBeat;
        const double bar = ts.getTimeSigAt (te::TimePosition::fromSeconds (beatTime)).numerator;
        const double b = std::round (ts.toBeats (te::TimePosition::fromSeconds (beatTime)).inBeats() / bar) * bar;
        const double shift = ts.toTime (te::BeatPosition::fromBeats (b)).inSeconds() - beatTime;
        ac->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, ac->getPosition().getStart().inSeconds() + shift)), false, true);
        vs.changed();
    });
    m.addItem ("Make the clip follow the session tempo (its tempo is " + juce::String (bpm, 2) + ")", [&vs, bpm, keep, alive = vs.alive()]
    {
        auto* ac = dynamic_cast<te::AudioClipBase*> (keep.get());
        if (ac == nullptr || alive.expired()) return;
        vs.edit.getUndoManager().beginNewTransaction ("Follow session tempo");
        tonkori::tempo::followSessionTempo (*ac, bpm);
        vs.changed();
    });
    tonkori::ui::showMenu ("clip.tempo", m, juce::PopupMenu::Options().withMousePosition());
}

//==============================================================================
/** Menu of a track's automatable parameters (volume, pan, plug-in parameters). */
inline void addParameterItems (juce::PopupMenu& m, te::Track& t, std::function<void (te::AutomatableParameter&)> choose,
                               std::function<bool (te::AutomatableParameter&)> ticked)
{
    std::map<juce::String, juce::PopupMenu> byPlugin;
    std::vector<juce::String> order;
    for (auto* p : tonkori::automation::ownParams (t))
    {
        const auto group = (p->getPlugin() != nullptr && dynamic_cast<te::VolumeAndPanPlugin*> (p->getPlugin()) == nullptr) ? p->getPlugin()->getName() : juce::String();
        if (group.isEmpty()) { m.addItem (p->getParameterName(), true, ticked (*p), [choose, p] { choose (*p); }); continue; }
        if (! byPlugin.count (group)) order.push_back (group);
        byPlugin[group].addItem (p->getParameterName(), true, ticked (*p), [choose, p] { choose (*p); });
    }
    if (! order.empty()) m.addSeparator();
    for (auto& g : order) m.addSubMenu (g, byPlugin[g]);
}

class TrackHeader : public juce::Component, private juce::Timer
{
public:
    TrackHeader (ViewState& v, te::AudioTrack& t, int idx) : vs (v), track (&t), index (idx)
    {
        setComponentID ("arrange.header");
        getProperties().set ("track", t.itemID.toString());
        fx.setComponentID ("header.fx");
        name.setFont (font (13.0f, true));
        name.setColour (juce::Label::textColourId, colours::text);
        name.setEditable (false, true, false);
        name.onTextChange = [this] { if (track) { vs.edit.getUndoManager().beginNewTransaction ("Rename track"); track->setName (name.getText()); } };
        name.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (name);

        auto setupToggle = [this] (juce::TextButton& b, const juce::String& tip, juce::Colour on)
        {
            b.setClickingTogglesState (false);
            b.setWantsKeyboardFocus (false);
            b.setTooltip (tip);
            b.setColour (juce::TextButton::buttonOnColourId, on);
            addAndMakeVisible (b);
        };
        setupToggle (arm, "Record arm (C)", colours::record);
        setupToggle (mon, "Input monitoring: auto / on / off", colours::play.darker (0.3f));
        setupToggle (mute, "Mute (0 / F1-F8)", colours::warn.darker (0.2f));
        setupToggle (solo, "Solo (S)", colours::accent);
        mute.setComponentID ("header.mute"); solo.setComponentID ("header.solo");

        arm.onClick  = [this] { if (track) toggleArm (*track); refresh(); };
        mute.onClick = [this]
        {
            if (! track) return;
            vs.edit.getUndoManager().beginNewTransaction ("Mute");
            if (isBasic)
            {
                // a basic folder carries no audio: its mute is the tracks inside it (mute-safe tracks stay as they are)
                auto inside = tonkori::groups::folderAudio (*track);
                bool all = ! inside.isEmpty();
                for (auto* t : inside) all = all && t->isMuted (false);
                for (auto* t : inside) if (t->isMuted (false) == all) tonkori::safe::toggleMute (*t);
            }
            else tonkori::links::toggleMute (*track);
            vs.changed();
            refresh();
        };
        // solo acts on the press, so a momentary solo lasts while the button is held (Track > Solo Mode)
        solo.setTriggeredOnMouseDown (true);
        solo.onClick = [this]
        {
            if (! track) return;
            if (isBasic)
            {
                // the tracks inside solo together, in the session's solo mode
                auto inside = tonkori::groups::folderAudio (*track);
                bool all = ! inside.isEmpty();
                for (auto* t : inside) all = all && tonkori::solo::isLit (*t);
                const auto m = tonkori::solo::mode (vs.edit);
                if (m == tonkori::solo::Mode::exclusive && ! all)
                    for (auto* o : te::getAudioTracks (vs.edit)) if (! inside.contains (o) && o->isSolo (false)) o->setSolo (false);
                for (auto* t : inside)
                    if (tonkori::solo::isLit (*t) == all)
                    {
                        if (m == tonkori::solo::Mode::exclusive) t->setSolo (! all);
                        else tonkori::solo::press (*t);
                    }
            }
            else tonkori::links::soloPress (*track);
            vs.changed();
            refresh();
        };
        solo.onStateChange = [this]
        {
            if (track && tonkori::solo::mode (vs.edit) == tonkori::solo::Mode::momentary && ! solo.isDown())
            {
                if (isBasic) { for (auto* t : tonkori::groups::folderAudio (*track)) if (t->isSolo (false)) tonkori::solo::release (*t); vs.changed(); refresh(); }
                else if (track->isSolo (false)) { tonkori::links::soloRelease (*track); vs.changed(); refresh(); }
            }
        };
        mon.onClick  = [this] { cycleMonitor(); };

        input.setWantsKeyboardFocus (false);
        input.setComponentID ("header.input");
        input.setTooltip ("Input: an interface input, a MIDI device, or another track of the session (Pre FX, Post FX or Post Mixer)");
        input.onClick = [this] { showInputMenu(); };
        addAndMakeVisible (input);

        setupToggle (autoLanes, "Automation lanes: show / hide (they keep playing either way)", colours::warn.withAlpha (0.75f));
        autoLanes.setComponentID ("header.automation");
        autoLanes.onClick = [this] { if (track) { tonkori::automation::toggleLanes (*track); vs.changed(); refresh(); } };
        setupToggle (lanes, "Show / hide take lanes", colours::accent.withAlpha (0.6f));
        lanes.onClick = [this]
        {
            if (! track) return;
            tonkori::takes::showLanes (*track, ! tonkori::takes::lanesShown (*track));
            vs.changed();
        };

        isBus = tonkori::routing::isBus (t);
        isGroup = tonkori::groups::isGroup (t);
        isBasic = tonkori::groups::isBasic (t);
        isVca = tonkori::links::isVca (t);
        depth = tonkori::groups::depthOf (t);
        if (isBus || isGroup || isVca) { arm.setVisible (false); mon.setVisible (false); input.setVisible (false); }
        if (isGroup)
        {
            fold.folded = tonkori::groups::isFolded (t);
            fold.setTooltip (isBasic ? "Fold / unfold the folder (its tracks keep playing)" : "Fold / unfold the group (its tracks keep playing)");
            fold.onClick = [this]
            {
                if (! track) return;
                tonkori::groups::setFolded (*track, ! tonkori::groups::isFolded (*track));
                vs.changed();
            };
            addAndMakeVisible (fold);
        }

        // every track folds down to one thin row and back, as in Live; Option-click does it to every track
        collapseArrow.folded = tonkori::heights::isCollapsed (t);
        collapseArrow.setTooltip ("Collapse / expand this track (Option-click: every track; View > Collapse All Tracks, Opt-U)");
        collapseArrow.onClick = [this]
        {
            if (! track) return;
            tonkori::heights::toggleOne (*track, juce::ModifierKeys::currentModifiers.isAltDown());
            vs.changed();
        };
        addAndMakeVisible (collapseArrow);

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setNormalisableRange (faderlaw::range());             // the same law as the mixer's faders
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip ("Volume (double-click: 0 dB)");
        // the wheel over a header scrolls the tracks, as over the timeline; it never moves the volume or the pan
        // (fix list, 12 December 2026: scrolling over the headers turned faders down instead of scrolling)
        volume.setScrollWheelEnabled (false);
        pan.setScrollWheelEnabled (false);
        // a drag is one undo step (the engine keeps the level outside the undo history: model/ParamUndo.h)
        volume.onDragStart = [this]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Volume");
            if (auto* vp = track ? track->getVolumePlugin() : nullptr) volumeGesture.begin (*vp->volParam);
        };
        volume.onDragEnd = [this]
        {
            volumeGesture.end (vs.edit.getUndoManager());
            // with the session stopped, a level its lane will take back on playback: say so (model/AutoModes.h)
            if (auto* vp = track ? track->getVolumePlugin() : nullptr; vp != nullptr && vs.say && ! vs.edit.getTransport().isPlaying())
                if (const auto m = tonkori::automodes::followsLane (*track, *vp->volParam); m.isNotEmpty()) vs.say (m);
        };
        volume.onValueChange = [this]
        {
            if (auto* vp = track ? track->getVolumePlugin() : nullptr)
            {
                if (volumeGesture.isActive()) vp->setVolumeDb ((float) volume.getValue());
                else tonkori::paramundo::set (*vp->volParam, juce::jlimit (0.0f, 1.0f, te::decibelsToVolumeFaderPosition ((float) volume.getValue())), vs.edit.getUndoManager());
            }
            refresh();
        };
        addAndMakeVisible (volume);

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip ("Pan (double-click: centre)");
        pan.onDragStart = [this]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Pan");
            if (auto* vp = track ? track->getVolumePlugin() : nullptr) panGesture.begin (*vp->panParam);
        };
        pan.onDragEnd = [this] { panGesture.end (vs.edit.getUndoManager()); };
        pan.onValueChange = [this]
        {
            if (auto* vp = track ? track->getVolumePlugin() : nullptr)
            {
                const float p = (float) pan.getValue();
                if (panGesture.isActive()) vp->setPan (p);
                else tonkori::paramundo::set (*vp->panParam, (p >= -0.005f && p <= 0.005f) ? 0.0f : juce::jlimit (-1.0f, 1.0f, p), vs.edit.getUndoManager());
            }
        };
        addAndMakeVisible (pan);

        dbLabel.setFont (mono (10.0f));
        dbLabel.setColour (juce::Label::textColourId, colours::textDim);
        dbLabel.setJustificationType (juce::Justification::centredRight);
        dbLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (dbLabel);

        // the track's inserts: chips when the track is tall enough, else one FX button with a menu
        setupToggle (fx, "Inserts: open or close a plug-in's window, bypass one, add one", colours::lightEdge.withAlpha (0.55f));
        fx.onClick = [this]
        {
            if (chipsShown && track) showAddPluginMenu (*track, &fx, [safe = juce::Component::SafePointer<TrackHeader> (this)] { if (safe != nullptr) safe->refresh(); });
            else showFxMenu();
        };

        refresh();
        startTimerHz (8);
    }

    te::AudioTrack* getTrack() const { return track.get(); }
    bool isShownAsBus() const        { return isBus; }

    void paint (juce::Graphics& g) override
    {
        const bool selected = track && vs.selection.isSelected (track.get());
        if (relief::on())
        {
            // a plate per track: lit along its top, a shadow joint to the next; its colour is a
            // band let into the left edge; the selected one stands in the light
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            washInColour (g);
            if (selected) { g.setColour (colours::selection.withMultipliedAlpha (1.6f)); g.fillRect (getLocalBounds()); }
            g.setColour (relief::lit (selected ? 1.6f : 0.9f));
            g.fillRect (bandWidth, 0.0f, (float) getWidth() - bandWidth, 1.0f);
            relief::jointH (g, bandWidth, (float) getHeight() - 1.0f, (float) getWidth() - bandWidth);
            const auto band = juce::Rectangle<float> (0.0f, 0.0f, bandWidth, (float) getHeight());
            g.setColour (track ? colourOf (*track) : colours::accent);
            g.fillRect (band);
            g.setGradientFill (juce::ColourGradient (relief::shade (0.55f), 0.0f, 0.0f, relief::shade (0.0f), 0.0f, 5.0f, false));
            g.fillRect (band.withHeight (5.0f));
            g.setColour (relief::shade (0.8f));
            g.fillRect (bandWidth, 0.0f, 1.0f, (float) getHeight());
        }
        else
        {
            material::fill (g, *this, getLocalBounds(), selected ? colours::panelHi : colours::panel, colours::schemeName);
            washInColour (g);
            g.setColour (track ? colourOf (*track) : colours::accent);
            g.fillRect (0.0f, 0.0f, bandWidth, (float) getHeight());
            g.setColour (colours::line);
            g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        }
        // inside groups: a thin band in each enclosing group's colour, outermost first, so the nesting reads at a glance
        if (track && depth > 0)
        {
            juce::Array<te::AudioTrack*> chain;
            for (auto* gr = tonkori::groups::groupOf (*track); gr != nullptr && chain.size() < 32; gr = tonkori::groups::groupOf (*gr)) chain.insert (0, gr);
            for (int k = 0; k < chain.size(); ++k)
            {
                g.setColour (colourOf (*chain[k]));
                g.fillRect (bandWidth + 3.0f + (float) k * groupIndent, 0.0f, 4.0f, (float) getHeight());
            }
        }
        g.setColour (colours::textFaint);
        g.setFont (mono (10.0f));
        g.drawText (isBus ? juce::String ("BUS") : isVca ? juce::String ("VCA") : isBasic ? juce::String ("FOLDER") : isGroup ? juce::String ("GROUP") : juce::String (index + 1), getWidth() - 48, 4, 42, 14, juce::Justification::centredRight);
        if (isGroup && track)
        {
            const int n = tonkori::groups::membersOf (*track, false).size();
            g.setColour (colours::textDim);
            g.setFont (font (10.5f));
            g.drawText (juce::String (n) + (n == 1 ? " track" : " tracks") + (tonkori::groups::isFolded (*track) ? ", folded" : ""),
                        18 + depth * groupIndent + 18, 27, getWidth() - 140, 16, juce::Justification::left);
        }
        if (track && tonkori::power::isFrozen (*track))
        {
            // frozen: a six-armed mark beside the number, and the header a shade cooler
            g.setColour (colours::lightEdge.withAlpha (0.08f));
            g.fillRect (getLocalBounds().withTrimmedLeft (4));
            const juce::Point<float> c ((float) getWidth() - 40.0f, 11.0f);
            g.setColour (colours::lightEdge);
            for (int i = 0; i < 3; ++i)
            {
                const float a = juce::MathConstants<float>::pi * (float) i / 3.0f;
                const juce::Point<float> d (std::cos (a) * 5.0f, std::sin (a) * 5.0f);
                g.drawLine ({ c - d, c + d }, 1.2f);
            }
        }
        if (isBus)
        {
            g.setColour (colours::textDim);
            g.setFont (font (10.5f));
            g.drawText ("Bus " + juce::String (tonkori::routing::busNumberOf (*track) + 1), 12, 27, getWidth() - 60, 16, juce::Justification::left);
        }
        if (isVca && track)
        {
            const int n = tonkori::links::vcaMembers (*track).size();
            g.setColour (colours::textDim);
            g.setFont (font (10.5f));
            g.drawText ("Controls " + juce::String (n) + (n == 1 ? " track" : " tracks"), 12, 27, getWidth() - 74, 16, juce::Justification::left);
        }
        // the groups and VCAs it is in, small, along the foot of a track tall enough to have room
        if (track && getHeight() >= 64 && ! chipsShown)
        {
            juce::StringArray tags;
            for (auto gr : tonkori::links::groupsOf (*track)) tags.add (gr[tonkori::links::nameProp].toString());
            for (auto* v : tonkori::links::vcasOf (*track)) tags.add (v->getName());
            if (! tags.isEmpty())
            {
                g.setColour (tonkori::links::suspended (track->edit) ? colours::textFaint : colours::accent.withAlpha (0.8f));
                g.setFont (font (9.5f));
                g.drawText (tags.joinIntoString (" \u00b7 "), 18 + depth * groupIndent, getHeight() - 14, getWidth() - 26 - depth * groupIndent, 12, juce::Justification::left, true);
            }
        }
    }

    void resized() override
    {
        if (getHeight() < tonkori::heights::compact)
        {
            // collapsed: one thin row, the colour band, the arrows and the name; everything else waits for more room
            auto r = getLocalBounds().reduced (8, 1).withTrimmedLeft (6 + depth * groupIndent);
            if (isGroup) { fold.setBounds (r.removeFromLeft (16)); r.removeFromLeft (2); }
            collapseArrow.setBounds (r.removeFromLeft (14)); r.removeFromLeft (2);
            name.setBounds (r);
            for (juce::Component* c : std::initializer_list<juce::Component*> { &arm, &mon, &mute, &solo, &input, &lanes, &autoLanes, &fx, &volume, &pan, &dbLabel })
                c->setBounds ({});
            for (auto* c : chips) c->setVisible (false);
            chipsShown = false;
            return;
        }
        auto r = getLocalBounds().reduced (8, 4).withTrimmedLeft (6 + depth * groupIndent);
        auto top = r.removeFromTop (20);
        if (isGroup) { fold.setBounds (top.removeFromLeft (16)); top.removeFromLeft (2); }
        collapseArrow.setBounds (top.removeFromLeft (14)); top.removeFromLeft (2);
        top.removeFromRight (isGroup ? 40 : 26);
        autoLanes.setBounds (top.removeFromRight (22).withSizeKeepingCentre (22, 18));
        top.removeFromRight (4);
        fxInNameRow = top;                                   // where the FX button goes on a short track
        name.setBounds (top);

        r.removeFromTop (3);
        auto row = r.removeFromTop (20);
        lanes.setBounds (row.removeFromRight (24));
        row.removeFromRight (3);
        if (isBus || isGroup || isVca)
        {
            row.removeFromLeft (row.getWidth() - 55);
            for (auto* b : { &mute, &solo }) { b->setBounds (row.removeFromLeft (26)); row.removeFromLeft (3); }
        }
        else
        {
            for (auto* b : { &arm, &mon, &mute, &solo })
            {
                b->setBounds (row.removeFromLeft (26));
                row.removeFromLeft (3);
            }
            row.removeFromLeft (4);
            input.setBounds (row);
        }

        const bool roomy = getHeight() >= 76 && ! isBasic;      // a basic folder has no fader: it carries no audio
        volume.setVisible (roomy); pan.setVisible (roomy); dbLabel.setVisible (roomy);

        if (roomy)
        {
            r.removeFromTop (5);
            auto vrow = r.removeFromTop (20);
            pan.setBounds (vrow.removeFromRight (22));
            vrow.removeFromRight (4);
            dbLabel.setBounds (vrow.removeFromRight (38));
            volume.setBounds (vrow);
        }

        // inserts: a row of chips under the fader (tall tracks), or the FX button beside the lanes button
        chipsShown = getHeight() >= 98 && ! chips.isEmpty();
        for (auto* c : chips) c->setVisible (chipsShown);
        if (chipsShown)
        {
            r.removeFromTop (5);
            auto crow = r.removeFromTop (18);
            fx.setBounds (crow.removeFromRight (24));
            crow.removeFromRight (3);
            const int n = chips.size();
            const int w = std::min (96, (crow.getWidth() - 3 * (n - 1)) / std::max (1, n));
            for (auto* c : chips)
            {
                if (w < 22) { c->setVisible (false); continue; }          // too narrow: the FX menu has them all
                c->setBounds (crow.removeFromLeft (w));
                crow.removeFromLeft (3);
            }
        }
        else
        {
            // on the name's row, at its right: the R I M S row and the input keep their room
            const int w = std::min (40, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (12.0f), fx.getButtonText())) + 14);
            fx.setBounds (fxInNameRow.removeFromRight (w).reduced (0, 1));
            fxInNameRow.removeFromRight (4);
            name.setBounds (fxInNameRow);
        }
    }

    /** All the track's inserts in one menu: each item opens or closes that plug-in's window
        (ticked while it is open); the submenu bypasses; then add one. */
    void showFxMenu()
    {
        if (! track) return;
        juce::PopupMenu m, bypass;
        const auto plugins = userPlugins (*track);
        for (int i = 0; i < plugins.size(); ++i)
        {
            m.addItem (100 + i, slotName (*plugins[i]), true, pluginWindowShowing (*plugins[i]));
            bypass.addItem (200 + i, plugins[i]->getName(), true, tonkori::bypass::isBypassed (*plugins[i]));
        }
        if (! plugins.isEmpty()) { m.addSubMenu ("Bypass", bypass); m.addSeparator(); }
        m.addItem (1, "Add plug-in" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
        juce::Array<te::Plugin::Ptr> keep;
        for (auto* p : plugins) keep.add (p);
        tonkori::ui::showMenu ("track.fx", m, juce::PopupMenu::Options().withTargetComponent (&fx),
                         [safe = juce::Component::SafePointer<TrackHeader> (this), keep] (int r)
        {
            if (r == 0 || safe == nullptr || ! safe->track) return;
            if (r == 1) { showAddPluginMenu (*safe->track, &safe->fx, [safe] { if (safe != nullptr) safe->refresh(); }); return; }
            const int i = r >= 200 ? r - 200 : r - 100;
            if (! juce::isPositiveAndBelow (i, keep.size()) || keep[i]->getOwnerList() == nullptr) return;
            if (r >= 200) toggleBypass (*keep[i]); else togglePluginWindow (*keep[i]);
            safe->refresh();
        });
    }

    void rebuildChips()
    {
        chips.clear();
        if (! track) return;
        for (auto* p : userPlugins (*track))
        {
            auto* c = chips.add (new InsertSlot (*p, true));
            c->onRightClick = [safe = juce::Component::SafePointer<TrackHeader> (this)] (InsertSlot& slot)
            {
                if (safe == nullptr) return;
                if (auto* pl = slot.getPlugin()) showPluginSlotMenu (*pl, &slot, [safe] { if (safe != nullptr) safe->refresh(); });
            };
            c->onChanged = [safe = juce::Component::SafePointer<TrackHeader> (this)] { if (safe != nullptr) safe->refresh(); };
            addChildComponent (c);
        }
        resized();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        resizing = e.y > getHeight() - 6;
        startHeight = getHeight();
        resizeTargets.clear();
        if (resizing && track)
        {
            // as in Live: the selected tracks size together if this is one of them; with Option, every track
            juce::Array<te::Track*> sel;
            for (auto* t : vs.selection.getItemsOfType<te::Track>()) sel.add (t);
            for (auto* t : tonkori::heights::resizeTargets (*track, sel, e.mods.isAltDown())) resizeTargets.add (t);
        }
        if (! resizing && track)
        {
            vs.trackFocus = true;                               // Cmd-D now duplicates the track, as in Live
            // a right-click on one of several selected tracks keeps them all selected (Group Tracks acts on them)
            if (e.mods.isPopupMenu() && vs.selection.isSelected (track.get())) { showMenu(); return; }
            if (e.mods.isShiftDown() || e.mods.isCommandDown()) vs.selection.addToSelection (track.get());
            else vs.selection.selectOnly (track.get());
            if (e.mods.isPopupMenu()) showMenu();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (resizing && track)
        {
            juce::Array<te::Track*> ts;
            for (auto& w : resizeTargets) if (auto* t = dynamic_cast<te::Track*> (w.get())) ts.add (t);
            if (ts.isEmpty()) ts.add (track.get());
            tonkori::heights::setAll (ts, startHeight + e.getDistanceFromDragStartY());
            vs.changed();
        }
        else if (track && ! e.mods.isPopupMenu() && (reorder.active || std::abs (e.getDistanceFromDragStartY()) > 6))
        {
            reorder.update (*this, e, true);                    // drag the track up or down: it moves there on release
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        const int to = reorder.finish (*this);
        setMouseCursor (juce::MouseCursor::NormalCursor);
        if (to < 0 || ! track) return;
        te::AudioTrack::Ptr keep (track);
        vs.edit.getUndoManager().beginNewTransaction ("Move track");
        // the order shown here leaves out a folded group's members: the drop slot is among the shown tracks
        const int dest = tonkori::groups::indexForDrop (vs.edit, *keep, to);
        if (tonkori::trackorder::moveToIndex (vs.edit, *keep, dest) || tonkori::groups::groupOf (*keep) != nullptr)
        {
            tonkori::groups::afterMove (vs.edit, *keep);          // a group brings its tracks; a track dropped among a group's joins it
            tonkori::safety::note ("Move track " + keep->getName() + " to position " + juce::String (to + 1));
            vs.changed();
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (e.y > getHeight() - 6 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override { name.showEditor(); }

private:
    ViewState& vs;
    te::AudioTrack::Ptr track;
    int index;
    juce::Label name, dbLabel;
    juce::TextButton arm { "R" }, mon { "I" }, mute { "M" }, solo { "S" }, input { "No input" }, lanes { "L" }, fx { "FX" }, autoLanes { "A" };
    juce::OwnedArray<InsertSlot> chips;
    juce::String chipSignature;
    bool chipsShown = false;
    juce::Rectangle<int> fxInNameRow;
    tonkori::ui::FineSlider volume, pan;
    tonkori::paramundo::Gesture volumeGesture, panGesture;       // a drag in progress, one undo step when it ends
    bool resizing = false, isBus = false, isGroup = false, isBasic = false, isVca = false;
    int depth = 0;
    static constexpr int groupIndent = 10;
    static constexpr float bandWidth = 10.0f;        // the track's colour along its left edge (was 4 to 5 px: too faint)

    /** The whole header lightly in the track's colour, more so for a group, so the colours read at a glance. */
    void washInColour (juce::Graphics& g)
    {
        if (track == nullptr) return;
        const bool group = tonkori::groups::isGroup (*track);
        g.setColour (colourOf (*track).withAlpha (group ? 0.32f : 0.14f));
        g.fillRect (getLocalBounds().toFloat().withTrimmedLeft (bandWidth));
    }
    FoldArrow fold, collapseArrow;
    int startHeight = 0;
    juce::Array<te::Selectable::WeakRef> resizeTargets;   // the tracks this edge drag sizes
    ReorderDrag<TrackHeader> reorder;

    void timerCallback() override { refresh(); }

    void refresh()
    {
        if (! track) return;
        if (! name.isBeingEdited()) name.setText (track->getName(), juce::dontSendNotification);
        if (isGroup && fold.folded != tonkori::groups::isFolded (*track)) { fold.folded = ! fold.folded; fold.repaint(); }
        if (collapseArrow.folded != tonkori::heights::isCollapsed (*track)) { collapseArrow.folded = ! collapseArrow.folded; collapseArrow.repaint(); }
        {
            // a track whose automation is off shows it without hovering: its A dims and strikes through
            const bool autoOn = tonkori::trackauto::isOn (*track);
            const auto text = autoOn ? juce::String ("A") : juce::String (juce::CharPointer_UTF8 ("A\xcc\xb6"));
            if (autoLanes.getButtonText() != text)
            {
                autoLanes.setButtonText (text);
                autoLanes.setAlpha (autoOn ? 1.0f : 0.5f);
                autoLanes.setTooltip (autoOn ? "Automation lanes: show / hide (they keep playing either way)"
                                             : "This track's automation is off: its curves are kept but not played (right-click > Automation > Automation On)");
            }
        }
        arm.setToggleState (isArmed (*track), juce::dontSendNotification);
        if (isBasic)
        {
            auto inside = tonkori::groups::folderAudio (*track);
            bool muted = ! inside.isEmpty(), lit = ! inside.isEmpty();
            for (auto* t : inside) { muted = muted && t->isMuted (false); lit = lit && tonkori::solo::isLit (*t); }
            mute.setToggleState (muted, juce::dontSendNotification);
            solo.setToggleState (lit, juce::dontSendNotification);
        }
        else
        {
            mute.setToggleState (track->isMuted (false), juce::dontSendNotification);
            solo.setToggleState (tonkori::solo::isLit (*track), juce::dontSendNotification);
        }

        auto ins = inputsFor (*track);
        juce::String inName = "No input";
        juce::String monText = "I";
        bool monOn = false;
        if (! ins.isEmpty())
        {
            auto& dev = ins.getFirst()->getInputDevice();
            inName = dev.getAliasOrName();
            if (const auto fromTrack = tonkori::recordfrom::inputLabel (*track); fromTrack.isNotEmpty()) inName = fromTrack;   // "Bass · Post FX"
            const auto mode = dev.getMonitorMode();
            monOn = mode != te::InputDevice::MonitorMode::off;
            monText = mode == te::InputDevice::MonitorMode::automatic ? "A" : (mode == te::InputDevice::MonitorMode::on ? "I" : "-");
        }
        input.setButtonText (inName);
        mon.setButtonText (monText);
        mon.setToggleState (monOn, juce::dontSendNotification);

        {
            const bool any = ! tonkori::automation::lanes (*track).isEmpty();
            bool automated = false;
            for (auto* p : tonkori::automation::ownParams (*track)) automated |= p->hasAutomationPoints();
            autoLanes.setToggleState (any && ! tonkori::automation::folded (*track), juce::dontSendNotification);
            autoLanes.setColour (juce::TextButton::textColourOffId, automated ? colours::warn : colours::textDim);
        }
        const int nl = tonkori::takes::numLanes (*track);
        lanes.setEnabled (nl > 0);
        lanes.setButtonText (nl > 0 ? juce::String (nl) : "L");
        lanes.setToggleState (tonkori::takes::lanesShown (*track) && nl > 0, juce::dontSendNotification);
        lanes.setTooltip (nl > 0 ? "Show / hide " + juce::String (nl) + " take lane" + (nl > 1 ? "s" : "") : "No takes yet: record over this track to create take lanes");

        {
            juce::String sig;
            bool anyOpen = false, anyBypassed = false;
            const auto plugins = userPlugins (*track);
            for (auto* p : plugins) { sig << p->itemID.toString() << ";"; anyOpen |= pluginWindowShowing (*p); anyBypassed |= tonkori::bypass::isBypassed (*p); }
            if (sig != chipSignature) { chipSignature = sig; rebuildChips(); }
            for (auto* c : chips) c->update();
            const auto fxText = chipsShown ? juce::String ("+") : (plugins.isEmpty() ? juce::String ("FX") : "FX " + juce::String (plugins.size()));
            if (fx.getButtonText() != fxText) { fx.setButtonText (fxText); resized(); }
            fx.setToggleState (anyOpen, juce::dontSendNotification);      // lit while one of its windows is open
            fx.setTooltip (plugins.isEmpty() ? juce::String ("No inserts: click to add a plug-in")
                                             : juce::String (plugins.size()) + " insert" + (plugins.size() > 1 ? "s" : "") + (anyBypassed ? " (some bypassed)" : "")
                                               + ": click for each one's window, bypass, or add another");
        }

        if (auto* vp = track->getVolumePlugin())
        {
            if (! volume.isMouseButtonDown()) volume.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            if (! pan.isMouseButtonDown()) pan.setValue (vp->getPan(), juce::dontSendNotification);
            dbLabel.setText (dbText (vp->getVolumeDb()), juce::dontSendNotification);
        }
        repaint();
    }

    void cycleMonitor()
    {
        auto ins = inputsFor (*track);
        if (ins.isEmpty()) return;
        auto& dev = ins.getFirst()->getInputDevice();
        using MM = te::InputDevice::MonitorMode;
        const auto m = dev.getMonitorMode();
        dev.setMonitorMode (m == MM::automatic ? MM::on : (m == MM::on ? MM::off : MM::automatic));
        refresh();
    }

    void showInputMenu()
    {
        if (! track) return;
        namespace rf = tonkori::recordfrom;
        juce::PopupMenu m;
        m.addSectionHeader ("Input for " + track->getName());
        m.addItem (1, "No input", true, inputsFor (*track).isEmpty());
        juce::Array<te::InputDeviceInstance*> all;
        for (auto* in : vs.edit.getAllInputDevices())
            if (! in->getInputDevice().isTrackDevice()) all.add (in);     // tracks are listed below, by name
        int id = 100;
        for (auto* in : all)
        {
            auto& d = in->getInputDevice();
            const auto label = (d.getDeviceType() == te::InputDevice::waveDevice ? "Audio: " : "MIDI: ")
                             + d.getAliasOrName();
            m.addItem (id++, label, true, in->getTargets().contains (track->itemID));
        }

        // The session's tracks (the owner, 15 Dec: record one track into another, as Ableton's "Audio From"): each
        // from Pre FX, Post FX or Post Mixer; a MIDI track's input, the other MIDI tracks' MIDI. A track whose sound
        // this one already reaches is greyed, with the reason (it would be a loop).
        const auto candidates = rf::candidatesFor (*track);
        const auto current = rf::currentFor (*track);
        juce::StringArray sourceIds;
        if (! candidates.empty())
        {
            m.addSectionHeader (rf::isMidiDestination (*track) ? "MIDI from a track" : "Session tracks");
            for (auto& c : candidates)
            {
                const int base = 1000 + sourceIds.size() * 4;
                sourceIds.add (c.track->itemID.toString());
                const bool isCurrent = current.source == c.track;
                if (! c.allowed)
                {
                    m.addItem (base, c.track->getName() + " (" + c.why + ")", false, false);
                    continue;
                }
                if (c.midi)
                {
                    m.addItem (base, c.track->getName(), true, isCurrent);
                    continue;
                }
                juce::PopupMenu places;
                for (auto tap : c.taps)
                    places.addItem (base + 1 + (int) tap, rf::tapName (tap) + "  (" + rf::tapHint (tap) + ")", true,
                                    isCurrent && ! current.midi && current.tap == tap);
                m.addSubMenu (c.track->getName(), places, true, std::unique_ptr<juce::Drawable>(), isCurrent);
            }
        }

        // The devices are found again by name when an item is chosen: the device list can be
        // rebuilt while the menu is open (a sample-rate or clock change on the interface). Tracks by their ID.
        juce::StringArray names;
        for (auto* in : all) names.add (in->getInputDevice().getName());
        tonkori::ui::showMenu ("track.input", m, juce::PopupMenu::Options().withTargetComponent (&input),
                         [safe = juce::Component::SafePointer<TrackHeader> (this), names, sourceIds] (int r)
        {
            if (r == 0 || safe == nullptr || ! safe->track) return;
            auto& vs = safe->vs;
            auto* t = safe->track.get();
            auto* um = &vs.edit.getUndoManager();
            if (r >= 1000)
            {
                const int index = (r - 1000) / 4, place = (r - 1000) % 4;
                te::AudioTrack* source = nullptr;
                for (auto* at : te::getAudioTracks (vs.edit))
                    if (at->itemID.toString() == sourceIds[index]) source = at;
                if (source == nullptr) return;                   // gone since the menu opened
                const bool midi = place == 0;
                const auto tap = place == 2 ? rf::Tap::preFx : (place == 3 ? rf::Tap::postFx : rf::Tap::postMixer);
                um->beginNewTransaction ("Track input");
                if (! rf::setSource (*t, *source, tap, midi, um))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Input",
                        t->getName() + " can't record " + source->getName() + ": " + source->getName() + " already hears " + t->getName()
                        + ", so " + t->getName() + " would hear itself.");
                safe->refresh();
                return;
            }
            te::InputDeviceInstance* chosen = nullptr;
            if (r >= 100 && r - 100 < names.size())
            {
                for (auto* in : vs.edit.getAllInputDevices())
                    if (in->getInputDevice().getName() == names[r - 100]) chosen = in;
                if (chosen == nullptr) return;            // gone since the menu opened
            }
            um->beginNewTransaction ("Track input");
            for (auto* in : inputsFor (*t))
                [[maybe_unused]] auto res = in->removeTarget (t->itemID, um);
            if (chosen != nullptr)
                [[maybe_unused]] auto res = chosen->setTarget (t->itemID, false, um, 0);
            safe->refresh();
        });
    }

    void showMenu()
    {
        juce::PopupMenu m;
        if (track) m.addSectionHeader (track->getName());
        m.addItem (3, "Insert plug-in...");
        m.addItem (4, "Show / hide take lanes");
        m.addItem (5, "Select all clips on this track");
        m.addItem (6, "Import audio onto this track...");
        m.addSeparator();
        m.addItem (7, "Mute", true, track && track->isMuted (false));
        m.addItem (8, "Solo", true, track && track->isSolo (false));
        m.addItem (9, "Record arm (selected tracks)");
        m.addSeparator();
        m.addItem (10, "Freeze (render its plug-ins once, switch them off)", true, track && tonkori::power::isFrozen (*track));
        m.addSeparator();
        if (track) addAutomationMenu (m, vs, *track);
        if (track) m.addItem (tonkori::heights::isCollapsed (*track) ? "Expand Track" : "Collapse Track",
                              [this] { if (track) { tonkori::heights::toggleOne (*track, false); vs.changed(); } });
        vs.addCommands (m, { "Collapse All Tracks" });
        m.addSeparator();
        vs.addCommands (m, { "Group Tracks" });
        if (track && (isGroup || tonkori::groups::groupOf (*track) != nullptr))
        {
            vs.addCommands (m, { "Ungroup Tracks" });
            const juce::String kind = isBasic ? "folder" : "group";
            m.addItem (11, isGroup ? (tonkori::groups::isFolded (*track) ? "Unfold " + kind : "Fold " + kind)
                                   : juce::String ("Fold the folder or group it is in"));
        }
        if (track && ! isGroup && ! isVca)
        {
            if (tonkori::session::isMidiTrack (*track)) vs.addCommands (m, { "Capture MIDI", "Insert MIDI Clip" });
            else
            {
                vs.addCommands (m, { "Separate Stems..." });
                m.addSubMenu ("Convert to MIDI", vs.commandMenu ({ "Convert Melody to MIDI", "Convert Harmony to MIDI", "Convert Drums to MIDI" }));
            }
        }
        m.addSeparator();
        if (track)
        {
            juce::PopupMenu safeMenu;
            safeMenu.addItem (20, "Solo safe (stays audible under another solo)", true, tonkori::safe::soloSafe (*track));
            safeMenu.addItem (21, "Mute safe (cannot be muted)", true, tonkori::safe::muteSafe (*track));
            safeMenu.addItem (22, "Record safe (cannot be armed)", ! isGroup && ! isBus, tonkori::safe::recordSafe (*track));
            safeMenu.addItem (23, "Lock its record arm as it is (RecordLock)", ! isGroup && ! isBus, tonkori::safe::armLocked (*track));
            m.addSubMenu ("Safe and lock", safeMenu);
            m.addItem (24, "Pin to the top", true, tonkori::groups::isPinned (*track));
            m.addItem (25, "Hide (it still plays; Window > Track List shows it)");
        }
        m.addItem (12, "Duplicate track...", track != nullptr && ! isGroup);
        if (track && tonkori::routing::canTakeOutputs (*track)) m.addItem (26, isBus ? "Show as a Track" : "Show as a Bus");
        if (track)
        {
            const auto gs = tonkori::links::groupsOf (*track);
            const auto vcas = tonkori::links::vcasOf (*track);
            for (int i = 0; i < gs.size() && i < 9; ++i) m.addItem (40 + i, "Leave group " + gs[i][tonkori::links::nameProp].toString());
            for (int i = 0; i < vcas.size() && i < 9; ++i) m.addItem (30 + i, "Leave " + vcas[i]->getName());
            if (isVca) m.addItem (50, "Add the selected tracks to this VCA");
        }
        if (track)
        {
            const auto c = tonkori::trackops::comment (*track);
            m.addItem (13, c.isEmpty() ? juce::String ("Comment...") : "Comment: " + (c.length() > 40 ? c.substring (0, 40) + "..." : c));
        }
        m.addSubMenu ("New track", vs.commandMenu ({ "Insert Audio Track", "New Instrument Track...", "Insert MIDI Track", "Insert Bus" }));
        if (track)
        {
            juce::PopupMenu autoMenu;
            te::AudioTrack::Ptr t (track.get());
            auto* vsp = &vs;
            autoMenu.addItem ("Show volume automation", [t, vsp] { if (auto* p = tonkori::automation::volumeOf (*t)) tonkori::automation::show (*t, *p, true); vsp->changed(); });
            autoMenu.addItem ("Hide all lanes", ! tonkori::automation::lanes (*t).isEmpty(), false, [t, vsp] { tonkori::automation::setLaneKeys (*t, {}); vsp->changed(); });
            autoMenu.addSeparator();
            addParameterItems (autoMenu, *t,
                               [t, vsp] (te::AutomatableParameter& p) { tonkori::automation::show (*t, p, ! tonkori::automation::isShown (*t, p)); vsp->changed(); },
                               [t] (te::AutomatableParameter& p) { return tonkori::automation::isShown (*t, p); });
            m.addSubMenu ("Automation", autoMenu);
        }
        if (track && vs.askClaude)
        {
            // Ask Claude about this track, or one of its plug-ins (Window > Ask Claude... asks about what is selected)
            te::AudioTrack::Ptr t (track.get());
            auto* vsp = &vs;
            juce::PopupMenu ask;
            ask.addItem ("This track", [t, vsp] { if (vsp->askClaude) vsp->askClaude (t.get(), nullptr, nullptr); });
            int slot = 0;
            for (auto* p : t->pluginList)
                if (p != t->getVolumePlugin() && p != t->getLevelMeterPlugin() && dynamic_cast<te::AuxSendPlugin*> (p) == nullptr && dynamic_cast<te::AuxReturnPlugin*> (p) == nullptr)
                {
                    te::Plugin::Ptr plug (p);
                    ask.addItem (p->getName() + " (insert " + juce::String (++slot) + ")", [t, plug, vsp] { if (vsp->askClaude) vsp->askClaude (t.get(), nullptr, plug.get()); });
                }
            m.addSubMenu ("Ask Claude about", ask);
        }
        m.addSeparator();
        m.addItem (1, "Rename");
        juce::PopupMenu colourMenu;
        for (int i = 0; i < 10; ++i)
            colourMenu.addColouredItem (100 + i, "Colour " + juce::String (i + 1), colours::trackColour (i));
        m.addSubMenu ("Colour", colourMenu);
        m.addSeparator();
        m.addItem (2, "Delete track");
        tonkori::ui::showMenu ("track.header", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this] (int r)
        {
            if (r == 0 || ! track) return;        // dismissed (also when this header was deleted): touch nothing
            if (r == 1) name.showEditor();
            if (r == 2) { vs.edit.getUndoManager().beginNewTransaction ("Delete track"); vs.edit.deleteTrack (track.get()); }
            if (r == 3 && vs.insertPluginOn) vs.insertPluginOn (*track);
            if (r == 4 && vs.runCommand) { vs.selection.selectOnly (track.get()); vs.runCommand ("Show/Hide Take Lanes"); }
            if (r == 5)
            {
                te::SelectableList l;
                for (auto* c : track->getClips()) l.add (c);
                vs.selection.select (l);
            }
            if (r == 6 && vs.runCommand) { vs.selection.selectOnly (track.get()); vs.runCommand ("Import Audio / DSD..."); }
            if (r == 7) { vs.edit.getUndoManager().beginNewTransaction ("Mute"); tonkori::links::toggleMute (*track); }
            if (r == 8) { vs.edit.getUndoManager().beginNewTransaction ("Solo"); track->setSolo (! track->isSolo (false)); }
            if (r == 9 && vs.runCommand) { if (! vs.selection.isSelected (track.get())) vs.selection.selectOnly (track.get()); vs.runCommand ("Arm Selected Tracks"); }
            if (r == 10 && vs.runCommand) { if (! vs.selection.isSelected (track.get())) vs.selection.selectOnly (track.get()); vs.runCommand ("Freeze Selected Tracks"); }
            if (r == 11)
                if (auto* g = isGroup ? track.get() : tonkori::groups::groupOf (*track)) { tonkori::groups::setFolded (*g, ! tonkori::groups::isFolded (*g)); vs.changed(); }
            if (r == 12)
            {
                // a copy under it: its clips, plug-ins, sends and output, in its group if it has one; what else comes
                // along is asked (Pro Tools' Duplicate Tracks), everything by default, as before build 50
                auto* aw = new juce::AlertWindow ("Duplicate track", "A copy of " + track->getName() + " right under it, with its clips, plug-ins, sends and output.",
                                                  juce::MessageBoxIconType::NoIcon, this);
                aw->addComboBox ("comments", { "Copy its comment", "Leave its comment out" }, "Comment");
                aw->addComboBox ("warp", { "Copy the clips' warp settings", "Clips play their original audio (no warp)" }, "Warp");
                aw->addComboBox ("ara", { "Copy the clips' ARA editors", "Leave the ARA editors out" }, "ARA");
                aw->addButton ("Duplicate", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<TrackHeader> (this), aw] (int ok)
                {
                    if (ok == 0 || safe == nullptr || ! safe->track) return;
                    tonkori::trackops::DuplicateOptions o;
                    o.comments = aw->getComboBoxComponent ("comments")->getSelectedItemIndex() == 0;
                    o.warp = aw->getComboBoxComponent ("warp")->getSelectedItemIndex() == 0;
                    o.ara = aw->getComboBoxComponent ("ara")->getSelectedItemIndex() == 0;
                    auto& vs = safe->vs;
                    vs.edit.getUndoManager().beginNewTransaction ("Duplicate track");
                    if (auto copy = tonkori::trackops::duplicate (*safe->track, o)) vs.selection.selectOnly (copy.get());
                    vs.changed();
                }), true);
            }
            if (r >= 30 && r < 60)
            {
                auto* um = &vs.edit.getUndoManager();
                if (r < 40)
                {
                    if (auto* v = tonkori::links::vcasOf (*track)[r - 30]) { um->beginNewTransaction ("Leave VCA"); tonkori::links::unassign (*track, *v, um); }
                }
                else if (r < 50)
                {
                    auto gs = tonkori::links::groupsOf (*track);
                    if (r - 40 < gs.size())
                    {
                        auto gr = gs[r - 40];
                        auto ms = tonkori::links::members (vs.edit, gr);
                        ms.removeFirstMatchingValue (track.get());
                        um->beginNewTransaction ("Leave group");
                        tonkori::links::setMembers (gr, ms, um);
                    }
                }
                else
                {
                    um->beginNewTransaction ("Add to VCA");
                    for (auto* t : vs.selection.getItemsOfType<te::AudioTrack>())
                        if (t != track.get() && ! tonkori::groups::isBasic (*t)) tonkori::links::assign (*t, *track, um);
                }
                vs.changed();
                repaint();
                return;
            }
            if (r == 26) { showAs (vs, *track, ! isBus); return; }          // (this header is made anew after it)
            if (r == 24 || r == 25)
            {
                vs.edit.getUndoManager().beginNewTransaction (r == 24 ? "Pin track" : "Hide track");
                if (r == 24) tonkori::groups::setPinned (*track, ! tonkori::groups::isPinned (*track), &vs.edit.getUndoManager());
                else tonkori::groups::setHidden (*track, true, &vs.edit.getUndoManager());
                vs.changed();
                return;
            }
            if (r >= 20 && r <= 23)
            {
                auto* um = &vs.edit.getUndoManager();
                um->beginNewTransaction ("Safe and lock");
                if (r == 20) tonkori::safe::setSoloSafe (*track, ! tonkori::safe::soloSafe (*track));
                if (r == 21) tonkori::safe::setMuteSafe (*track, ! tonkori::safe::muteSafe (*track), um);
                if (r == 22) tonkori::safe::setRecordSafe (*track, ! tonkori::safe::recordSafe (*track), um);
                if (r == 23) tonkori::safe::setArmLocked (*track, ! tonkori::safe::armLocked (*track), um);
                refresh();
                vs.changed();
            }
            if (r == 13)
            {
                auto* aw = new juce::AlertWindow ("Comment for " + track->getName(), "Saved with the session; shown in this menu.", juce::MessageBoxIconType::NoIcon, this);
                aw->addTextEditor ("comment", tonkori::trackops::comment (*track));
                aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<TrackHeader> (this), aw] (int ok)
                {
                    if (ok == 0 || safe == nullptr || ! safe->track) return;
                    safe->vs.edit.getUndoManager().beginNewTransaction ("Track comment");
                    tonkori::trackops::setComment (*safe->track, aw->getTextEditorContents ("comment"), &safe->vs.edit.getUndoManager());
                    safe->vs.changed();
                }), true);
            }
            if (r >= 100) { track->setColour (colours::trackColour (r - 100)); track->state.setProperty ("tkColourSlot", r - 100, nullptr); vs.changed(); }
        });
    }
};

//==============================================================================
/** Header of one take lane: name, take count, promote-whole-take button. */
class LaneHeader : public juce::Component
{
public:
    LaneHeader (ViewState& v, te::AudioTrack& t, int laneIndex) : vs (v), track (&t), lane (laneIndex)
    {
        promote.setButtonText ("Use take");
        promote.setTooltip ("Comp the whole take onto the main lane (or drag across part of a take)");
        promote.setWantsKeyboardFocus (false);
        promote.onClick = [this]
        {
            if (! track) return;
            vs.edit.getUndoManager().beginNewTransaction ("Comp take");
            for (auto* c : tonkori::takes::clipsOnLane (*track, lane))
                tonkori::takes::promote (*c, c->getPosition().time);
            vs.changed();
        };
        addAndMakeVisible (promote);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::bg.brighter (0.03f));
        g.setColour (colours::accent.withAlpha (0.4f));
        g.fillRect (0, 0, 4, getHeight());
        g.setColour (colours::line);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.setColour (colours::textDim);
        g.setFont (font (11.5f, true));
        juce::String name = "Take " + juce::String (lane);
        if (track)
            for (auto* c : tonkori::takes::clipsOnLane (*track, lane)) { name << "  " << c->getName(); break; }
        g.drawText (name, 16, 4, getWidth() - 100, 16, juce::Justification::left, true);
    }

    void resized() override { promote.setBounds (getWidth() - 78, 4, 70, 18); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! track) return;
        if (! e.mods.isPopupMenu())
        {
            // a click on the take's name selects its clips: Delete (or Cut) then removes the take, and the lanes close up
            te::SelectableList l;
            for (auto* c : tonkori::takes::clipsOnLane (*track, lane)) l.add (c);
            if (e.mods.isShiftDown() || e.mods.isCommandDown()) for (auto* c : l) vs.selection.addToSelection (c);
            else vs.selection.select (l);
            vs.changed();
            return;
        }
        juce::PopupMenu m;
        m.addSectionHeader ("Take " + juce::String (lane));
        m.addItem ("Use this whole take", [this] { promote.triggerClick(); });
        m.addItem ("Select this take's clips", [this]
        {
            te::SelectableList l;
            for (auto* c : tonkori::takes::clipsOnLane (*track, lane)) l.add (c);
            vs.selection.select (l);
        });
        m.addItem ("Delete this take", [this]
        {
            // the lanes above move down one: a take deleted from the middle left an empty lane standing (Build 71)
            vs.edit.getUndoManager().beginNewTransaction ("Delete take");
            vs.selection.deselectAll();
            tonkori::takes::deleteLane (*track, lane);
            vs.changed();
        });
        m.addSeparator();
        m.addItem ("Hide take lanes", [this] { if (vs.runCommand) { vs.selection.selectOnly (track.get()); vs.runCommand ("Show/Hide Take Lanes"); } });
        tonkori::ui::showMenu ("take.header", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    te::AudioTrack* getTrack() const { return track.get(); }
    int getLane() const { return lane; }

private:
    ViewState& vs;
    te::AudioTrack::Ptr track;
    int lane;
    juce::TextButton promote;
};

/** Header of one lane of layers: the layer's name, when the clips that show theirs agree on it. */
class LayerHeader : public juce::Component
{
public:
    LayerHeader (te::AudioTrack& t, int i) : track (&t), index (i) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::bg.brighter (0.02f));
        g.setColour (colourOf (*track).withAlpha (0.35f));
        g.fillRect (0, 0, 4, getHeight());
        g.setColour (colours::line);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        juce::StringArray names;
        for (auto* c : track->getClips())
            if (LayerLanes::shows (*c))
                if (const auto l = tonkori::layers::listOf (*c); index < l.getNumChildren()) names.addIfNotAlreadyThere (l.getChild (index)[tonkori::layers::nameProp].toString());
        g.setColour (colours::textFaint);
        g.setFont (font (11.5f));
        g.drawText (names.size() == 1 ? names[0] : names.isEmpty() ? juce::String() : "Layer " + juce::String (index + 1), 30, 0, getWidth() - 40, getHeight(), juce::Justification::centredLeft, true);
    }

private:
    te::AudioTrack::Ptr track;
    int index;
};

/** Header of the picture track. */
class VideoHeader : public juce::Component
{
public:
    explicit VideoHeader (ViewState& v) : vs (v)
    {
        window.setButtonText ("Window");
        window.setWantsKeyboardFocus (false);
        window.onClick = [this] { if (vs.video.openWindow) vs.video.openWindow(); };
        addAndMakeVisible (window);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        g.setColour (colours::playhead.withAlpha (0.8f));
        g.fillRect (0, 0, 4, getHeight());
        g.setColour (colours::lineStrong);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.setColour (colours::text);
        g.setFont (font (13.0f, true));
        g.drawText ("Video", 12, 6, 80, 18, juce::Justification::left);
        g.setColour (colours::textDim);
        g.setFont (font (11.0f));
        g.drawText (vs.video.name, 12, 26, getWidth() - 20, 16, juce::Justification::left, true);
    }

    void resized() override { window.setBounds (getWidth() - 74, 6, 66, 18); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        juce::PopupMenu m;
        m.addItem ("Open video window", [this] { if (vs.video.openWindow) vs.video.openWindow(); });
        vs.addCommands (m, { "Import Video...", "Export Video...", "Remove Video" });
        tonkori::ui::showMenu ("video.header", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

private:
    ViewState& vs;
    juce::TextButton window;
};

//==============================================================================
/** Header of one automation lane: the device above, the parameter below it (both one click to change),
    the value now in figures, and a lamp when the lane holds automation. */
class AutomationHeader : public juce::Component, private juce::Timer
{
public:
    AutomationHeader (ViewState& v, te::AudioTrack& t, int laneIndex) : vs (v), track (&t), index (laneIndex)
    {
        for (auto* b : { (juce::Button*) &param, (juce::Button*) &add, (juce::Button*) &hide })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        param.onClick = [this] { chooseMenu (false); };
        param.setTooltip ("Which parameter this lane shows (click to choose another)");
        add.setTooltip ("Add another automation lane");
        add.onClick = [this] { chooseMenu (true); };
        hide.setTooltip ("Hide this lane (the automation stays and keeps playing)");
        hide.onClick = [this] { if (auto* p = getParam()) tonkori::automation::show (*track, *p, false); vs.changed(); };
        param.setComponentID ("automation.lane.param");
        startTimerHz (10);
        refresh();
    }

    te::AutomatableParameter* getParam() const
    {
        auto l = tonkori::automation::lanes (*track);
        return index < l.size() ? l[index] : nullptr;
    }

    void paint (juce::Graphics& g) override
    {
        // the same recessed floor as the lane it heads
        g.fillAll (colours::bg.brighter (0.012f));
        g.setColour (juce::Colours::black.withAlpha (colours::lightTheme ? 0.035f : 0.16f));
        g.fillRect (getLocalBounds().reduced (0, 1));
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.20f * juce::jmax (0.4f, relief::amount())), 0.0f, 1.0f,
                                                  juce::Colours::black.withAlpha (0.0f), 0.0f, 7.0f, false));
        g.fillRect (0, 1, getWidth(), 6);
        g.setColour (relief::lit (0.6f));
        g.fillRect (0, getHeight() - 2, getWidth(), 1);
        g.setColour (laneColourFor (*track, vs.edit).withAlpha (0.85f));
        g.fillRect (0, 1, 3, getHeight() - 2);

        auto* p = getParam();
        if (p == nullptr) return;
        const float v = tonkori::automation::valueAt (*p, vs.edit.getTransport().getPosition());
        auto box = juce::Rectangle<float> (12.0f, (float) getHeight() - 28.0f, 96.0f, 20.0f);
        // the value sits in a small dark window, like a figure on a desk
        g.setColour (juce::Colours::black.withAlpha (colours::lightTheme ? 0.06f : 0.30f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (relief::lit (0.5f));
        g.fillRect (box.getX() + 2.0f, box.getBottom() - 1.0f, box.getWidth() - 4.0f, 1.0f);
        g.setColour (colours::text.withAlpha (0.92f));
        g.setFont (mono (11.5f));
        g.drawText (p->valueToString (v), box.reduced (7.0f, 0.0f), juce::Justification::centredLeft, false);

        // the lamp: lit while the lane holds automation (it plays it)
        const bool on = p->hasAutomationPoints();
        const auto lamp = juce::Rectangle<float> (box.getRight() + 10.0f, box.getCentreY() - 3.5f, 7.0f, 7.0f);
        if (on)
        {
            g.setColour (colours::warn.withAlpha (0.25f));
            g.fillEllipse (lamp.expanded (3.0f));
        }
        g.setColour (on ? colours::warn : colours::dotOff);
        g.fillEllipse (lamp);
        g.setColour (colours::textFaint);
        g.setFont (font (10.0f));
        g.drawText (on ? "automated" : "not automated", juce::Rectangle<float> (lamp.getRight() + 6.0f, box.getY(), 90.0f, box.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        param.setBounds (8, 6, getWidth() - 66, 34);
        add.setBounds (getWidth() - 54, 8, 22, 22);
        hide.setBounds (getWidth() - 28, 8, 22, 22);
    }

    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) chooseMenu (false); }

private:
    /** Device above (small, dim), parameter below (larger), a small chevron: one click opens the chooser. */
    struct Chooser : public juce::Button
    {
        Chooser() : juce::Button ("parameter") {}
        juce::String device, name;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat();
            if (over || down)
            {
                g.setColour (colours::text.withAlpha (down ? 0.10f : 0.05f));
                g.fillRoundedRectangle (r, 4.0f);
            }
            float y = r.getY() + 2.0f;
            if (device.isNotEmpty())
            {
                g.setColour (colours::textFaint);
                g.setFont (font (9.5f));
                g.drawText (device.toUpperCase(), juce::Rectangle<float> (6.0f, y, r.getWidth() - 20.0f, 12.0f), juce::Justification::centredLeft, true);
                y += 12.0f;
            }
            else y += 6.0f;
            g.setColour (colours::text.withAlpha (over ? 1.0f : 0.9f));
            g.setFont (font (13.0f));
            g.drawText (name, juce::Rectangle<float> (6.0f, y, r.getWidth() - 22.0f, 17.0f), juce::Justification::centredLeft, true);
            juce::Path chev;
            const float cx = r.getRight() - 10.0f, cy = y + 9.0f;
            chev.startNewSubPath (cx - 3.5f, cy - 2.0f); chev.lineTo (cx, cy + 1.8f); chev.lineTo (cx + 3.5f, cy - 2.0f);
            g.setColour (colours::textDim);
            g.strokePath (chev, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };

    /** A plus or a cross, drawn as a mark rather than a letter. */
    struct Mark : public juce::Button
    {
        explicit Mark (bool isPlus) : juce::Button (isPlus ? "add" : "hide"), plus (isPlus) {}
        bool plus;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (colours::text.withAlpha (down ? 0.14f : over ? 0.08f : 0.0f));
            g.fillRoundedRectangle (r, 4.0f);
            const auto c = r.getCentre();
            const float k = 4.0f;
            juce::Path m;
            if (plus) { m.startNewSubPath (c.x - k, c.y); m.lineTo (c.x + k, c.y); m.startNewSubPath (c.x, c.y - k); m.lineTo (c.x, c.y + k); }
            else { m.startNewSubPath (c.x - k * 0.8f, c.y - k * 0.8f); m.lineTo (c.x + k * 0.8f, c.y + k * 0.8f); m.startNewSubPath (c.x + k * 0.8f, c.y - k * 0.8f); m.lineTo (c.x - k * 0.8f, c.y + k * 0.8f); }
            g.setColour (over ? colours::text : colours::textDim);
            g.strokePath (m, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };

    ViewState& vs;
    te::AudioTrack::Ptr track;
    int index;
    Chooser param;
    Mark add { true }, hide { false };

    void refresh()
    {
        if (auto* p = getParam())
        {
            const auto full = tonkori::automation::displayName (*p);
            const auto dev = full.containsChar (':') ? full.upToFirstOccurrenceOf (":", false, false).trim() : juce::String ("Mixer");
            const auto nm = (full.containsChar (':') ? full.fromFirstOccurrenceOf (":", false, false).trim() : full)
                          + (tonkori::automation::isolated (*p) ? " (isolated)" : "");
            if (dev != param.device || nm != param.name) { param.device = dev; param.name = nm; param.repaint(); }
        }
    }

    void timerCallback() override { refresh(); repaint(); }

    void chooseMenu (bool addLane)
    {
        juce::PopupMenu m;
        m.addSectionHeader (addLane ? "Add a lane for" : "This lane shows");
        addParameterItems (m, *track,
            [this, addLane] (te::AutomatableParameter& p)
            {
                if (addLane) tonkori::automation::show (*track, p, true);
                else tonkori::automation::replace (*track, index, p);
                vs.changed();
            },
            [this] (te::AutomatableParameter& p) { return tonkori::automation::isShown (*track, p); });
        tonkori::ui::showMenu ("automation.header", m, juce::PopupMenu::Options().withTargetComponent (addLane ? (juce::Component*) &add : (juce::Component*) &param));
    }
};

//==============================================================================
class TrackHeaderList : public juce::Component
{
public:
    explicit TrackHeaderList (ViewState& v) : vs (v)
    {
        addTrack.setButtonText ("+  Audio track");
        addTrack.setWantsKeyboardFocus (false);
        addTrack.onClick = [this]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Add track");
            const int n = te::getAudioTracks (vs.edit).size();
            vs.edit.ensureNumberOfAudioTracks (n + 1);
            if (auto* t = te::getAudioTracks (vs.edit).getLast()) { t->setName ("Audio " + juce::String (n + 1)); vs.selection.selectOnly (t); }
        };
        addAndMakeVisible (addTrack);
        addChildComponent (videoHeader);
        rebuild();
    }

    void rebuild()
    {
        auto tracks = visibleTracks (vs.edit);
        bool same = tracks.size() == headers.size();
        for (int i = 0; same && i < tracks.size(); ++i) same = headers[i]->getTrack() == tracks[i] && headers[i]->isShownAsBus() == tonkori::routing::isBus (*tracks[i]);

        if (! same)
        {
            headers.clear();
            for (int i = 0; i < tracks.size(); ++i)
                addAndMakeVisible (headers.add (new TrackHeader (vs, *tracks[i], i)));
        }
        layout();
    }

    void layout()
    {
        // lane headers follow the rows
        auto rows = layoutRows (vs);
        juce::String key;
        for (auto& r : rows) if (r.lane != 0) key << r.track->itemID.toString() << ":" << r.lane << ";";
        for (auto& r : rows) if (r.lane < 0) key << tonkori::automation::laneKeys (*r.track).joinIntoString (",") << "|";
        if (key != laneKey)
        {
            laneKey = key;
            laneHeaders.clear();
            layerHeaders.clear();
            autoHeaders.clear();
            for (auto& r : rows)
            {
                if (LayerLanes::isRow (r.lane)) addAndMakeVisible (layerHeaders.add (new LayerHeader (*r.track, r.lane - LayerLanes::first)));
                else if (r.lane > 0) addAndMakeVisible (laneHeaders.add (new LaneHeader (vs, *r.track, r.lane)));
                if (r.lane < 0) addAndMakeVisible (autoHeaders.add (new AutomationHeader (vs, *r.track, -1 - r.lane)));
            }
        }

        int li = 0, ai = 0, yi = 0, y = videoHeight (vs) - vs.scrollY;
        for (auto& r : rows)
        {
            if (r.lane == 0)
            {
                for (auto* h : headers) if (h->getTrack() == r.track) h->setBounds (0, r.y, getWidth(), r.h);
            }
            else if (LayerLanes::isRow (r.lane)) { if (auto* yh = layerHeaders[yi++]) yh->setBounds (0, r.y, getWidth(), r.h); }
            else if (r.lane > 0) { if (auto* lh = laneHeaders[li++]) lh->setBounds (0, r.y, getWidth(), r.h); }
            else if (auto* ah = autoHeaders[ai++]) ah->setBounds (0, r.y, getWidth(), r.h);
            y = r.y + r.h;
        }
        // pinned tracks' headers over the ones scrolled under them; headers whose rows are not laid out are hidden
        std::set<te::AudioTrack*> laidOut;
        for (auto& r : rows) if (r.lane == 0) laidOut.insert (r.track);
        for (auto* h : headers)
        {
            h->setVisible (laidOut.count (h->getTrack()) > 0);
            if (h->getTrack() != nullptr && tonkori::groups::isPinned (*h->getTrack())) h->toFront (false);
        }
        addTrack.setBounds (10, y + 8, getWidth() - 20, 26);

        videoHeader.setVisible (vs.video.present);
        videoHeader.setBounds (0, 0, getWidth(), videoHeight (vs));
        videoHeader.toFront (false);
        videoHeader.repaint();
    }

    void resized() override { layout(); }
    void paint (juce::Graphics& g) override { material::fill (g, *this, getLocalBounds(), colours::bg, colours::schemeName); }

    /** The wheel over the headers scrolls as it does over the timeline (the canvas handles it). */
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override;
    void mouseMagnify (const juce::MouseEvent& e, float scale) override;

private:
    ViewState& vs;
    juce::OwnedArray<TrackHeader> headers;
    juce::OwnedArray<LaneHeader> laneHeaders;
    juce::OwnedArray<LayerHeader> layerHeaders;
    juce::OwnedArray<AutomationHeader> autoHeaders;
    juce::String laneKey;
    VideoHeader videoHeader { vs };
    juce::TextButton addTrack;
};

//==============================================================================
class Ruler : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Ruler (ViewState& v) : vs (v), cdStrip (v)
    {
        cdStrip.openWindow = [this] (int track)
        {
            if (auto* a = findParentComponentOfClass<ArrangeView>()) if (a->onOpenCdWindow) a->onOpenCdWindow (track);
        };
        cdStrip.hide = [this]
        {
            vs.showCd = false;
            vs.changed();
            if (auto* a = findParentComponentOfClass<ArrangeView>()) a->resized();
        };
    }

    juce::Rectangle<float> cdArea() const
    {
        return { 0.0f, (float) (ArrangeView::rulerBaseHeight + (vs.showTempo ? ArrangeView::tempoStripHeight : 0)),
                 (float) getWidth(), (float) ArrangeView::cdStripHeight };
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        auto loopStrip = getLocalBounds().removeFromTop (12);
        g.setColour (colours::bg);
        g.fillRect (loopStrip);
        relief::cast (g, loopStrip.toFloat(), relief::From::above, 5.0f, 0.9f);          // the loop strip is a slot under the toolbar's edge
        if (relief::on()) { g.setColour (relief::lit (0.9f)); g.fillRect (0.0f, 12.0f, (float) getWidth(), 1.0f); }

        auto& t = vs.edit.getTransport();
        const auto loop = t.getLoopRange();
        if (loop.getLength() > 0_td)
        {
            const float x1 = vs.timeToX (loop.getStart()), x2 = vs.timeToX (loop.getEnd());
            const bool punch = vs.edit.recordingPunchInOut.get();
            const auto c = punch ? colours::record : colours::accent;
            g.setColour (c.withAlpha (t.looping.get() || punch ? 0.85f : 0.3f));
            g.fillRoundedRectangle (x1, 2.0f, x2 - x1, 8.0f, 2.0f);
            if (vs.loopChosen()) { g.setColour (colours::text); g.drawRoundedRectangle (x1, 2.0f, x2 - x1, 8.0f, 2.0f, 1.3f); }       // the arrow keys are its
        }

        // source-destination points: green S (source), red D (destination)
        {
            auto flag = [&] (std::optional<double> t, bool in, juce::Colour c, const juce::String& label)
            {
                if (! t) return;
                const float x = vs.timeToX (te::TimePosition::fromSeconds (*t));
                juce::Path p;
                if (in) p.addTriangle (x, 0.0f, x, 12.0f, x + 8.0f, 6.0f);
                else    p.addTriangle (x, 0.0f, x, 12.0f, x - 8.0f, 6.0f);
                g.setColour (c);
                g.fillPath (p);
                g.fillRect (x - 0.5f, 0.0f, 1.5f, 12.0f);
                g.setFont (font (9.5f, true));
                g.drawText (label, juce::Rectangle<float> (in ? x + 9.0f : x - 40.0f, 0.0f, 31.0f, 12.0f), in ? juce::Justification::centredLeft : juce::Justification::centredRight);
            };
            const auto green = juce::Colour (0xff3dd68c), red = juce::Colour (0xffe5484d);
            flag (vs.srcDest.srcIn, true, green, "S in");
            flag (vs.srcDest.srcOut, false, green, "S out");
            flag (vs.srcDest.dstIn, true, red, "D in");
            flag (vs.srcDest.dstOut, false, red, "D out");
        }

        drawMarkers (g, getLocalBounds().withTrimmedTop (12).removeFromTop (markerStrip));
        drawTicks (g, getLocalBounds().withTrimmedTop (12 + markerStrip).withHeight (ArrangeView::rulerBaseHeight - 12 - markerStrip));
        if (vs.showTempo) drawTempo (g, tempoArea());
        if (vs.showCd) cdStrip.paint (g, cdArea());

        // insert marker + playhead
        const float im = vs.timeToX (vs.insertMarker);
        g.setColour (colours::textDim);
        juce::Path tri;
        const float tickBottom = (float) ArrangeView::rulerBaseHeight;
        tri.addTriangle (im - 5, tickBottom - 7, im + 5, tickBottom - 7, im, tickBottom);
        g.fillPath (tri);

        const float ph = vs.timeToX (t.isPlaying() ? vs.playheadForDrawing() : vs.insertMarker);
        g.setColour (colours::playhead);
        g.fillRect (ph - 0.5f, 12.0f + markerStrip, 1.5f, (float) getHeight() - 12 - markerStrip);

        g.setColour (colours::lineStrong);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        cdActive = false;
        if (vs.showCd && cdArea().contains (e.position)) { cdActive = true; cdStrip.mouseDown (e, cdArea()); repaint(); return; }
        if (vs.showTempo && e.y >= ArrangeView::rulerBaseHeight) { tempoDown (e); return; }
        auto& t = vs.edit.getTransport();
        const auto time = vs.snap (vs.xToTime (e.x));
        downTime = time;
        inLoopStrip = e.y < 12;
        loopDrag = LoopDrag::none;

        if (e.y >= 12 && e.y < 12 + markerStrip)
        {
            markerDrag = {};
            if (auto* m = markerAt (e.x))
            {
                if (e.mods.isAltDown())
                {
                    vs.edit.getUndoManager().beginNewTransaction ("Delete marker");
                    m->removeFromParent();
                    vs.changed();
                    return;
                }
                if (e.mods.isPopupMenu()) { markerMenu (*m); return; }
                vs.edit.getUndoManager().beginNewTransaction ("Move marker");
                markerDrag = m->itemID;
                markerStart = m->getPosition().getStart();
                vs.insertMarker = markerStart;
                vs.locate (markerStart);
                vs.changed();
            }
            inMarkerStrip = true;
            return;
        }
        inMarkerStrip = false;

        if (inLoopStrip)
        {
            const auto loop = t.getLoopRange();
            if (t.isRecording()) { if (vs.say) vs.say ("Recording: the loop stays as it is until Stop"); return; }        // (its passes are being counted)
            const float x1 = vs.timeToX (loop.getStart()), x2 = vs.timeToX (loop.getEnd());
            vs.edit.getUndoManager().beginNewTransaction ("Loop range");
            originalLoop = loop;
            if (loop.getLength() > 0_td && std::abs (e.x - x1) < 6) loopDrag = LoopDrag::start;
            else if (loop.getLength() > 0_td && std::abs (e.x - x2) < 6) loopDrag = LoopDrag::end;
            else if (loop.getLength() > 0_td && e.x > x1 && e.x < x2) loopDrag = LoopDrag::move;
            else loopDrag = LoopDrag::create;
            return;
        }

        if (e.mods.isPopupMenu()) { rulerMenu (e); return; }

        // One ruler (the owner, 26 Dec): a click puts the cursor there, and what plays plays on from there; a drag across moves
        // the timeline, up and down zooms around this point, with Shift it selects time on every track.
        dragMode = DragMode::undecided;
        zoomAnchorTime = vs.xToTime (e.x).inSeconds();
        zoomStartPps = vs.pixelsPerSecond;
        if (e.mods.isShiftDown())
        {
            // from the far end of the selection there is, else from the cursor
            dragMode = DragMode::select;
            const auto was = vs.timeSelection.value_or (te::TimeRange (vs.insertMarker, vs.insertMarker));
            downTime = time < was.getStart() ? was.getEnd() : was.getStart();
            selectTo (time);
            return;
        }
        if (e.mods.isAltDown()) { vs.insertMarker = time; vs.locate (time); vs.changed(); }          // Option: at once, playing too
    }

    void selectTo (te::TimePosition time)
    {
        if (time == downTime) return;
        vs.timeSelection = te::TimeRange (juce::jmin (time, downTime), juce::jmax (time, downTime));
        vs.rangeTracks.clear();
        for (auto* tr : visibleTracks (vs.edit)) vs.rangeTracks.add (tr->itemID);
        vs.changed();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (cdActive) { cdStrip.mouseDrag (e); repaint(); return; }
        if (tempoDrag.active) { tempoDragTo (e); return; }
        auto& t = vs.edit.getTransport();
        const juce::ScopedValueSetter<bool> freely (vs.freeHeld, e.mods.isCommandDown());       // Cmd held: free of the grid
        const auto time = vs.snap (vs.xToTime (e.x));

        if (inMarkerStrip)
        {
            if (markerDrag.isValid() && std::abs (e.getDistanceFromDragStartX()) > 2)
                if (auto* m = te::findClipForID (vs.edit, markerDrag))
                {
                    auto nt = vs.snap (markerStart + (vs.xToTime (e.x) - vs.xToTime (e.getMouseDownX())));
                    m->setStart (nt < 0_tp ? 0_tp : nt, false, true);
                    repaint();
                }
            return;
        }

        if (inLoopStrip)
        {
            switch (loopDrag)
            {
                case LoopDrag::create: if (time != downTime) t.setLoopRange ({ juce::jmin (time, downTime), juce::jmax (time, downTime) }); break;
                case LoopDrag::start:  if (time < originalLoop.getEnd()) t.setLoopRange ({ time, originalLoop.getEnd() }); break;
                case LoopDrag::end:    if (time > originalLoop.getStart()) t.setLoopRange ({ originalLoop.getStart(), time }); break;
                case LoopDrag::move:
                {
                    auto delta = time - downTime;
                    auto start = originalLoop.getStart() + delta;
                    if (start < 0_tp) start = 0_tp;
                    t.setLoopRange ({ start, start + originalLoop.getLength() });
                    break;
                }
                default: break;
            }
            repaint();
            return;
        }

        if (dragMode == DragMode::undecided)
        {
            const int dx = std::abs (e.getDistanceFromDragStartX()), dy = std::abs (e.getDistanceFromDragStartY());
            if (dy > 3 && dy >= dx)      dragMode = DragMode::zoom;
            else if (dx > 3)             dragMode = DragMode::scroll;
            else return;
            setMouseCursor (dragMode == DragMode::zoom ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor);
        }

        if (dragMode == DragMode::scroll)
        {
            // the moment under the mouse stays under it, at any zoom; the timeline has no end to stop at
            vs.viewStart = juce::jmax (0.0, zoomAnchorTime - e.position.x / vs.pixelsPerSecond);
            if (vs.viewStart == 0.0) zoomAnchorTime = e.position.x / vs.pixelsPerSecond;       // (against the start: turning back moves at once)
            vs.userMovedView();
            vs.changed();
            return;
        }

        if (dragMode == DragMode::zoom)
        {
            // down = closer (zoom in), up = wider (zoom out); the clicked moment stays under the mouse
            const double pps = juce::jlimit (0.5, 20000.0, zoomStartPps * std::exp (e.getDistanceFromDragStartY() * 0.012));
            vs.pixelsPerSecond = pps;
            vs.viewStart = juce::jmax (0.0, zoomAnchorTime - e.x / pps);
            vs.userMovedView();
            vs.changed();
            return;
        }

        if (dragMode == DragMode::select) selectTo (time);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (cdActive) { cdStrip.mouseUp(); cdActive = false; return; }
        const bool tempo = tempoDrag.active;
        tempoDrag = {};
        setMouseCursor (juce::MouseCursor::NormalCursor);
        const auto mode = std::exchange (dragMode, DragMode::undecided);
        if (tempo || inMarkerStrip || e.mods.isPopupMenu() || (vs.showTempo && e.getMouseDownY() >= ArrangeView::rulerBaseHeight)) return;

        if (inLoopStrip)
        {
            // a click on the loop, not a drag: what is in it is selected
            const auto loop = vs.edit.getTransport().getLoopRange();
            if (loopDrag == LoopDrag::move && ! e.mouseWasDraggedSinceMouseDown() && loop.getLength() > 0_td)
            {
                downTime = loop.getStart();
                vs.selection.deselectAll();
                vs.loopPicked = true;
                selectTo (loop.getEnd());
                vs.cursorTo (loop.getStart());
                vs.changed();
            }
            loopDrag = LoopDrag::none;
            return;
        }
        if (mode == DragMode::select)
        {
            if (vs.timeSelection) vs.cursorTo (vs.timeSelection->getStart());
            vs.changed();
        }
        else if (mode == DragMode::undecided && ! e.mods.isAltDown())
        {
            // a click: the cursor goes there, and what is playing plays on from there
            vs.insertMarker = downTime;
            vs.locate (downTime);
            vs.changed();
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        // wheel over the ruler zooms around the mouse (trackpad pinch also works)
        vs.setZoom (vs.pixelsPerSecond * std::exp (w.deltaY * 1.2), e.x);
    }

    void mouseMagnify (const juce::MouseEvent& e, float scale) override
    {
        vs.setZoom (vs.pixelsPerSecond * scale, e.x);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (vs.showCd && cdArea().contains (e.position)) { cdStrip.mouseDoubleClick (e, cdArea()); repaint(); return; }
        if (vs.showTempo && e.y >= ArrangeView::rulerBaseHeight)
        {
            tempoDrag = {};
            auto& ts = vs.edit.tempoSequence;
            const int i = tempoNear (e.position);
            if (i > 0) { vs.edit.getUndoManager().beginNewTransaction ("Delete tempo change"); ts.removeTempo (i, false); vs.changed(); }
            else askTempo (ts.toBeats (vs.xToTime (e.x)).inBeats());
            return;
        }
        if (e.y < 12) switchLoop();
        else if (e.y < 12 + markerStrip)
        {
            if (auto* m = markerAt (e.x)) renameMarker (*m);
            else
            {
                vs.edit.getUndoManager().beginNewTransaction ("Add marker");
                addMarkerAt (vs.edit, vs.snap (vs.xToTime (e.x)));
                vs.changed();
            }
        }
        else if (vs.runCommand)
        {
            // the bars: what is selected fills the view; with nothing selected, the whole session
            vs.runCommand (vs.timeSelection || vs.selection.getNumObjectsSelected() > 0 && vs.selection.containsType<te::Clip>() ? "Zoom to Selection" : "Optimize Arrangement Width");
        }
    }

    /** Loop on or off, as the button does it: through the app, which refuses while recording. */
    void switchLoop()
    {
        if (vs.runCommand) vs.runCommand ("Loop On/Off");
        else if (! vs.edit.getTransport().isRecording()) vs.edit.getTransport().looping = ! vs.edit.getTransport().looping.get();
        vs.changed();
    }

    static te::MarkerClip* addMarkerAt (te::Edit& edit, te::TimePosition t)
    {
        edit.ensureMarkerTrack();
        auto& mm = edit.getMarkerManager();
        const int n = mm.getNextUniqueID();
        auto m = mm.createMarker (n, t, te::TimeDuration(), nullptr);
        if (m != nullptr) m->setName ("Marker " + juce::String (n));
        return dynamic_cast<te::MarkerClip*> (m.get());
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (vs.showCd && cdArea().contains (e.position))
        {
            juce::MouseCursor cursor;
            setTooltip (cdStrip.tooltip (e, cdArea(), cursor));
            setMouseCursor (cursor);
            return;
        }
        if (e.y >= 12 && e.y < 12 + markerStrip)
        {
            setMouseCursor (markerAt (e.x) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
            setTooltip (markerAt (e.x) ? "Click: locate - drag: move - double-click: rename - Opt-click: delete"
                                       : "Double-click to add a marker");
            return;
        }
        setTooltip ({});
        if (e.y < 12)
        {
            const auto loop = vs.edit.getTransport().getLoopRange();
            const bool edge = loop.getLength() > 0_td && (std::abs (e.x - vs.timeToX (loop.getStart())) < 6 || std::abs (e.x - vs.timeToX (loop.getEnd())) < 6);
            setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }
        else setMouseCursor (juce::MouseCursor::NormalCursor);
    }

private:
    ViewState& vs;
    CdStrip cdStrip;
    bool cdActive = false;
    enum class DragMode { undecided, zoom, scroll, select } dragMode = DragMode::undecided;
    double zoomAnchorTime = 0, zoomStartPps = 60;
    enum class LoopDrag { none, create, start, end, move } loopDrag = LoopDrag::none;

    //==============================================================================
    // Tempo / metre strip
    struct TempoDrag { bool active = false; int index = -1; double startBpm = 120, startBeat = 0; } tempoDrag;
    std::vector<double> taps;

    juce::Rectangle<float> tempoArea() const
    {
        return { 0.0f, (float) ArrangeView::rulerBaseHeight, (float) getWidth(), (float) ArrangeView::tempoStripHeight };
    }

    std::pair<double, double> tempoRange() const
    {
        double lo = 1e9, hi = 0;
        for (auto* t : vs.edit.tempoSequence.getTempos()) { lo = juce::jmin (lo, t->getBpm()); hi = juce::jmax (hi, t->getBpm()); }
        return { juce::jmax (20.0, lo - 12.0), hi + 12.0 };
    }

    float bpmToY (double bpm) const
    {
        auto a = tempoArea().reduced (0, 6);
        const auto [lo, hi] = tempoRange();
        return a.getBottom() - (float) ((bpm - lo) / (hi - lo)) * a.getHeight();
    }

    double yToBpm (float y) const
    {
        auto a = tempoArea().reduced (0, 6);
        const auto [lo, hi] = tempoRange();
        return lo + (double) ((a.getBottom() - y) / a.getHeight()) * (hi - lo);
    }

    int tempoNear (juce::Point<float> p) const
    {
        auto& ts = vs.edit.tempoSequence;
        for (int i = 0; i < ts.getNumTempos(); ++i)
        {
            auto* t = ts.getTempo (i);
            if (p.getDistanceFrom ({ vs.timeToX (t->getStartTime()), bpmToY (t->getBpm()) }) < 7.0f) return i;
        }
        return -1;
    }

    void drawTempo (juce::Graphics& g, juce::Rectangle<float> a)
    {
        auto& ts = vs.edit.tempoSequence;
        g.setColour (colours::bg.brighter (0.02f));
        g.fillRect (a);
        g.setColour (colours::line);
        g.drawHorizontalLine ((int) a.getY(), 0.0f, (float) getWidth());
        // the tempo, as it plays (steps and ramps)
        juce::Path p;
        const float w = (float) getWidth();
        for (float x = 0; x <= w; x += 2.0f)
        {
            const float y = bpmToY (ts.getBpmAt (vs.xToTime (x)));
            if (x == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (colours::warn.withAlpha (0.9f));
        g.strokePath (p, juce::PathStrokeType (1.5f));
        g.setFont (mono (10.0f));
        for (int i = 0; i < ts.getNumTempos(); ++i)
        {
            auto* t = ts.getTempo (i);
            const float x = vs.timeToX (t->getStartTime()), y = bpmToY (t->getBpm());
            if (x < -40 || x > w + 4) continue;
            g.setColour (tempoDrag.index == i ? colours::text : colours::warn);
            g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
            g.setColour (colours::text);
            g.drawText (tonkori::numbers::fixed (t->getBpm(), std::abs (t->getBpm() - std::round (t->getBpm())) < 0.005 ? 0 : 2) + (tonkori::tempo::isRamp (*t) && i + 1 < ts.getNumTempos() ? " ramp" : ""),
                        juce::Rectangle<float> (x + 6, y - 13, 80, 12), juce::Justification::centredLeft, false);
        }
        // metre changes
        for (auto* sig : ts.getTimeSigs())
        {
            const float x = vs.timeToX (sig->startTime);
            if (x < -40 || x > w) continue;
            g.setColour (colours::accent);
            g.fillRect (x, a.getBottom() - 12.0f, 1.5f, 12.0f);
            g.setFont (font (10.5f, true));
            g.drawText (sig->getStringTimeSig(), juce::Rectangle<float> (x + 4, a.getBottom() - 13.0f, 40, 12), juce::Justification::centredLeft, false);
        }
    }

    void tempoDown (const juce::MouseEvent& e)
    {
        auto& ts = vs.edit.tempoSequence;
        const double beat = ts.toBeats (vs.xToTime (e.x)).inBeats();
        if (e.mods.isPopupMenu()) { tempoMenu (beat); return; }
        vs.edit.getUndoManager().beginNewTransaction ("Tempo");
        tempoDrag = {};
        int i = tempoNear (e.position);
        if (i < 0 && ! e.mods.isAnyModifierKeyDown())
        {
            // a new tempo change on the nearest beat, at the tempo under the mouse
            const double b = std::round (beat);
            if (auto* t = tonkori::tempo::setTempoAt (vs.edit, b, juce::jlimit (20.0, 400.0, std::round (yToBpm (e.position.y)))))
                for (int k = 0; k < ts.getNumTempos(); ++k) if (ts.getTempo (k) == t) i = k;
        }
        if (i >= 0)
        {
            tempoDrag.active = true;
            tempoDrag.index = i;
            tempoDrag.startBpm = ts.getTempo (i)->getBpm();
            tempoDrag.startBeat = ts.getTempo (i)->getStartBeat().inBeats();
        }
        vs.changed();
    }

    void tempoDragTo (const juce::MouseEvent& e)
    {
        auto& ts = vs.edit.tempoSequence;
        auto* t = ts.getTempo (tempoDrag.index);
        if (t == nullptr) return;
        // up / down: tempo (Shift: fine, 0.01); sideways: move the change (beats; not the first)
        const double step = e.mods.isShiftDown() ? 0.01 : 1.0;
        const double bpm = juce::jlimit (20.0, 400.0, std::round ((tempoDrag.startBpm - e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.05 : 0.5)) / step) * step);
        if (tempoDrag.index > 0 && std::abs (e.getDistanceFromDragStartX()) > 4)
        {
            const double b = juce::jmax (1.0, std::round (ts.toBeats (vs.xToTime (e.x)).inBeats()));
            t->set (te::BeatPosition::fromBeats (b), bpm, t->getCurve(), false);
        }
        else t->setBpm (bpm);
        vs.changed();
    }

    void askTempo (double beat)
    {
        auto& ts = vs.edit.tempoSequence;
        auto* w = new juce::AlertWindow ("Tempo", "Tempo change at bar " + juce::String (ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (std::round (beat)))).bars + 1)
                                                     + " (the first one sets the session's tempo)", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("bpm", juce::String (ts.getBpmAt (ts.toTime (te::BeatPosition::fromBeats (beat))), 2), "BPM:");
        w->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Ruler> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, beat] (int r)
        {
            if (safe == nullptr || r != 1) return;
            const double bpm = w->getTextEditorContents ("bpm").getDoubleValue();
            if (bpm < 20 || bpm > 400) return;
            safe->vs.edit.getUndoManager().beginNewTransaction ("Tempo");
            const double b = std::round (beat);
            if (b < 1.0) tonkori::tempo::setSessionTempo (safe->vs.edit, bpm);
            else tonkori::tempo::setTempoAt (safe->vs.edit, b, bpm);
            safe->vs.changed();
        }), true);
    }

    void askMetre (double beat)
    {
        auto& ts = vs.edit.tempoSequence;
        const auto bb = ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (beat)));
        auto* w = new juce::AlertWindow ("Time signature", "From bar " + juce::String (bb.bars + 1 + (bb.getWholeBeats() > 0 ? 1 : 0)), juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("sig", ts.getTimeSigAt (ts.toTime (te::BeatPosition::fromBeats (beat))).getStringTimeSig(), "Metre (e.g. 3/4, 6/8, 7/8):");
        w->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Ruler> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, beat] (int r)
        {
            if (safe == nullptr || r != 1) return;
            auto parts = juce::StringArray::fromTokens (w->getTextEditorContents ("sig"), "/", {});
            if (parts.size() != 2) return;
            const int num = parts[0].trim().getIntValue(), den = parts[1].trim().getIntValue();
            if (num < 1 || num > 32 || (den != 2 && den != 4 && den != 8 && den != 16)) return;
            auto& seq = safe->vs.edit.tempoSequence;
            // start of the bar at or after the click
            const auto t = seq.toTime (te::BeatPosition::fromBeats (beat));
            const auto b = seq.toBarsAndBeats (t);
            const int bar = b.bars + (b.getWholeBeats() > 0 || b.getFractionalBeats() > 0_bd ? 1 : 0);
            const double startBeat = seq.toBeats (tracktion::tempo::BarsAndBeats { bar, {} }).inBeats();
            safe->vs.edit.getUndoManager().beginNewTransaction ("Time signature");
            if (startBeat < 0.5) { if (auto* s0 = seq.getTimeSig (0)) { s0->numerator = num; s0->denominator = den; seq.updateTempoData(); } }
            else tonkori::tempo::setTimeSigAt (safe->vs.edit, startBeat, num, den);
            safe->vs.changed();
        }), true);
    }

    void tempoMenu (double beat)
    {
        auto& ts = vs.edit.tempoSequence;
        const int at = [&] { int k = 0; for (int i = 0; i < ts.getNumTempos(); ++i) if (ts.getTempo (i)->getStartBeat().inBeats() <= beat) k = i; return k; }();
        auto* t = ts.getTempo (at);
        juce::PopupMenu m;
        m.addSectionHeader ("Tempo and metre");
        m.addItem ("Tempo change here...", [this, beat] { askTempo (beat); });
        m.addItem ("Time signature change here...", [this, beat] { askMetre (beat); });
        m.addItem ("Ramp from this change to the next", at + 1 < ts.getNumTempos(), t != nullptr && tonkori::tempo::isRamp (*t), [this, t]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Tempo ramp");
            t->setCurve (tonkori::tempo::isRamp (*t) ? 1.0f : 0.0f);
            vs.changed();
        });
        m.addItem ("Delete this tempo change", at > 0, false, [this, at]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Delete tempo change");
            vs.edit.tempoSequence.removeTempo (at, false);
            vs.changed();
        });
        const bool sel = vs.timeSelection.has_value() && vs.timeSelection->getLength() > 0_td;
        m.addItem ("Tempo from the time selection (it is a whole number of bars)...", sel, false, [this]
        {
            auto* w = new juce::AlertWindow ("Tempo from selection", "How many bars long is the selection?", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("bars", "4", "Bars:");
            w->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<Ruler> safe (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
            {
                if (safe == nullptr || r != 1 || ! safe->vs.timeSelection) return;
                const double bars = w->getTextEditorContents ("bars").getDoubleValue();
                const double secs = safe->vs.timeSelection->getLength().inSeconds();
                const int num = safe->vs.edit.tempoSequence.getTimeSig (0)->numerator;
                if (bars <= 0 || secs <= 0) return;
                safe->vs.edit.getUndoManager().beginNewTransaction ("Tempo from selection");
                tonkori::tempo::setSessionTempo (safe->vs.edit, bars * num * 60.0 / secs);
                safe->vs.changed();
            }), true);
        });
        m.addItem ("Tap tempo (click this repeatedly in time)", [this]
        {
            const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            if (! taps.empty() && now - taps.back() > 2.0) taps.clear();
            taps.push_back (now);
            if (taps.size() >= 3)
            {
                const double bpm = 60.0 * (double) (taps.size() - 1) / (taps.back() - taps.front());
                vs.edit.getUndoManager().beginNewTransaction ("Tap tempo");
                tonkori::tempo::setSessionTempo (vs.edit, std::round (bpm * 10.0) / 10.0);
                vs.changed();
            }
        });
        m.addSeparator();
        m.addItem ("Hide the tempo strip", [this] { vs.showTempo = false; vs.changed(); if (auto* a = findParentComponentOfClass<ArrangeView>()) a->resized(); });
        tonkori::ui::showMenu ("ruler.tempo", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    /** Right-click on the ruler: everything about time, loop, markers, view. */
    void rulerMenu (const juce::MouseEvent& e)
    {
        const auto at = vs.snap (vs.xToTime (e.x));
        auto& t = vs.edit.getTransport();
        juce::PopupMenu m, fmt, grid;
        m.addSectionHeader ("At " + vs.format (at));
        m.addItem ("Play from here", [this, at] { auto& tr = vs.edit.getTransport(); if (tr.isRecording()) return; tr.setPosition (at); vs.insertMarker = at; tr.play (false); vs.changed(); });
        m.addItem ("Place insert marker here", [this, at] { vs.insertMarker = at; if (! vs.edit.getTransport().isPlaying()) vs.edit.getTransport().setPosition (at); vs.changed(); });
        m.addItem ("Add marker here", [this, at] { vs.edit.getUndoManager().beginNewTransaction ("Add marker"); addMarkerAt (vs.edit, at); vs.changed(); });
        m.addSeparator();
        m.addItem ("Loop on", true, t.looping.get(), [this] { switchLoop(); });
        const bool hasSel = vs.timeSelection.has_value() && vs.timeSelection->getLength() > 0_td;
        m.addItem ("Set loop to the time selection", hasSel, false, [this]
        {
            if (! vs.timeSelection || vs.edit.getTransport().isRecording()) return;
            vs.edit.getTransport().setLoopRange (*vs.timeSelection); vs.edit.getTransport().looping = true; vs.changed();
        });
        m.addItem ("Clear loop", t.getLoopRange().getLength() > 0_td, false, [this]
        {
            if (vs.edit.getTransport().isRecording()) return;
            vs.edit.getTransport().setLoopRange ({}); vs.edit.getTransport().looping = false; vs.changed();
        });
        m.addItem ("Punch in/out on the loop range", true, vs.edit.recordingPunchInOut.get(), [this]
        {
            vs.edit.recordingPunchInOut = ! vs.edit.recordingPunchInOut.get(); vs.changed();
        });
        m.addSeparator();
        if (vs.runCommand)
        {
            m.addItem ("Fit the session to the window", [this] { vs.runCommand ("Optimize Arrangement Width"); });
            m.addItem ("Zoom to the time selection", hasSel, false, [this] { vs.runCommand ("Zoom to Selection"); });
        }
        m.addItem ("Zoom in here", [this, x = e.x] { vs.easeZoom (vs.pixelsPerSecond * 2.0, x); });
        m.addItem ("Zoom out here", [this, x = e.x] { vs.easeZoom (vs.pixelsPerSecond * 0.5, x); });
        m.addItem (-1, "Tip: drag down in the ruler to zoom in, up to zoom out", false, false);
        m.addSeparator();
        const std::pair<TimeFormat, const char*> formats[] = { { TimeFormat::barsBeats, "Bars and beats" }, { TimeFormat::timecode, "Timecode" },
                                                                { TimeFormat::minSec, "Minutes and seconds" }, { TimeFormat::samples, "Samples" } };
        for (auto& [f, name] : formats)
            fmt.addItem (name, true, vs.timeFormat == f, [this, f = f] { vs.timeFormat = f; vs.changed(); });
        m.addSubMenu ("Ruler shows", fmt);
        tonkori::ui::showMenu ("ruler", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    te::TimeRange originalLoop;
    te::TimePosition downTime, markerStart;
    bool inLoopStrip = false, inMarkerStrip = false;
    te::EditItemID markerDrag;
    static constexpr int markerStrip = 15;

    te::MarkerClip* markerAt (int x) const
    {
        for (auto* m : vs.edit.getMarkerManager().getMarkers())
        {
            const float mx = vs.timeToX (m->getPosition().getStart());
            const float w = juce::jmax (14.0f, juce::GlyphArrangement::getStringWidth (font (10.5f, true), m->getName()) + 12.0f);
            if (x >= mx - 3 && x <= mx + w) return m;
        }
        return nullptr;
    }

    void drawMarkers (juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour (colours::bg.brighter (0.02f));
        g.fillRect (area);
        g.setFont (font (10.5f, true));
        for (auto* m : vs.edit.getMarkerManager().getMarkers())
        {
            const float x = vs.timeToX (m->getPosition().getStart());
            if (x < -200 || x > getWidth()) continue;
            const auto col = m->getColour().isTransparent() ? colours::warn : m->getColour();
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), m->getName()) + 10.0f;
            g.setColour (col.withAlpha (0.85f));
            g.fillRoundedRectangle (x, (float) area.getY() + 1, w, (float) area.getHeight() - 2, 2.0f);
            g.fillRect (x, (float) area.getY(), 1.5f, (float) getHeight() - area.getY());
            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.drawText (m->getName(), juce::Rectangle<float> (x + 5, (float) area.getY(), w, (float) area.getHeight()).toNearestInt(), juce::Justification::centredLeft, false);
        }
    }

    void renameMarker (te::MarkerClip& m)
    {
        auto* aw = new juce::AlertWindow ("Marker", "Name and position", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", m.getName());
        aw->addTextEditor ("time", vs.format (m.getPosition().getStart()));
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        const auto id = m.itemID;
        tonkori::ui::focusField (*aw, "name");
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, id] (int r)
        {
            if (r == 0) return;
            if (auto* mk = te::findClipForID (vs.edit, id))
            {
                vs.edit.getUndoManager().beginNewTransaction ("Edit marker");
                mk->setName (aw->getTextEditorContents ("name"));
                if (auto t = vs.parse (aw->getTextEditorContents ("time"))) mk->setStart (*t, false, true);
                vs.changed();
            }
        }), true);
    }

    void markerMenu (te::MarkerClip& m)
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Rename / move...");
        menu.addItem (2, "Select to next marker");
        menu.addItem (3, "Delete");
        const auto id = m.itemID;
        tonkori::ui::showMenu ("ruler.marker", menu, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, id] (int r)
        {
            if (r == 0) return;                   // dismissed (also when this ruler was deleted): touch nothing
            auto* mk = dynamic_cast<te::MarkerClip*> (te::findClipForID (vs.edit, id));
            if (mk == nullptr) return;
            if (r == 1) renameMarker (*mk);
            if (r == 2)
            {
                const auto s = mk->getPosition().getStart();
                auto* next = vs.edit.getMarkerManager().getNextMarker (s + te::TimeDuration::fromSeconds (1e-6));
                const auto e = next ? next->getPosition().getStart() : te::TimePosition::fromSeconds (vs.edit.getLength().inSeconds());
                if (e > s)
                {
                    vs.timeSelection = te::TimeRange (s, e);
                    vs.rangeTracks.clear();
                    for (auto* t : visibleTracks (vs.edit)) vs.rangeTracks.add (t->itemID);
                }
            }
            if (r == 3) { vs.edit.getUndoManager().beginNewTransaction ("Delete marker"); mk->removeFromParent(); }
            vs.changed();
        });
    }

    void drawTicks (juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setFont (mono (10.5f));
        const float w = (float) getWidth();
        const auto t0 = vs.xToTime (0), t1 = vs.xToTime (w);

        if (vs.timeFormat == TimeFormat::barsBeats)
        {
            auto& ts = vs.edit.tempoSequence;
            const int num = ts.getTimeSigAt (t0).numerator;
            const float barWidth = vs.durationToWidth (ts.toTime (te::BeatPosition::fromBeats (num)) - te::TimePosition());
            const float beatWidth = barWidth / (float) num;
            int barStep = 1;
            while (barWidth * barStep < 56.0f) barStep *= 2;

            const auto startBar = juce::jmax (0, ts.toBarsAndBeats (t0).bars - 1);
            for (int bar = startBar; ; ++bar)
            {
                const auto bt = ts.toTime (te::BeatPosition::fromBeats ((double) bar * num));
                const float x = vs.timeToX (bt);
                if (bt > t1) break;

                if (bar % barStep == 0)
                {
                    g.setColour (colours::textDim);
                    g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());
                    g.setColour (colours::text);
                    g.drawText (juce::String (bar + 1), (int) x + 3, area.getY() + 2, 60, 14, juce::Justification::left);
                }
                if (beatWidth > 9.0f && barStep == 1)
                    for (int b = 1; b < num; ++b)
                    {
                        g.setColour (colours::lineStrong);
                        const float bx = x + beatWidth * b;
                        g.drawVerticalLine ((int) bx, (float) area.getBottom() - 7, (float) area.getBottom());
                    }
            }
            return;
        }

        // Seconds-based ruler labelled in the current format
        const double visible = (t1 - t0).inSeconds();
        const double target = visible / juce::jmax (1.0, w / 110.0);
        static const double steps[] = { 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
        double step = 600;
        for (double s : steps) if (s >= target) { step = s; break; }

        for (double s = std::floor (t0.inSeconds() / step) * step; s <= t1.inSeconds(); s += step)
        {
            const float x = vs.timeToX (te::TimePosition::fromSeconds (s));
            g.setColour (colours::textDim);
            g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());
            g.setColour (colours::text);
            g.drawText (vs.format (te::TimePosition::fromSeconds (s)), (int) x + 3, area.getY() + 2, 110, 14, juce::Justification::left);
        }
    }
};

//==============================================================================
class ArrangeCanvas : public juce::Component
{
public:
    ArrangeCanvas (ViewState& v, ArrangeView& o) : vs (v), owner (o)
    {
        setWantsKeyboardFocus (false);
        setOpaque (true);
    }

    //==============================================================================
    using Lane = Row;

    std::vector<Row> lanes() const     { return layoutRows (vs); }

    /** The row of a layer under a place, if there is one. */
    std::optional<Row> layerRowAt (int y) const { for (auto& r : lanes()) if (LayerLanes::isRow (r.lane) && y >= r.y && y < r.y + r.h) return r; return {}; }
    static juce::Rectangle<int> spaceOf (const Row& r) { return { 0, r.y, 0, r.h }; }
    std::optional<Row> layerDrag;                                    // the mouse was pressed in this one

    /** The small figure at the right of a clip's name: how many layers it has. */
    juce::Rectangle<float> layerCountArea (te::Clip& c, juce::Rectangle<float> r) const
    {
        if (! tonkori::layers::listOf (c).isValid() || r.getWidth() < 60.0f || r.getHeight() <= 34.0f) return {};
        const float right = juce::jmin (r.getRight(), (float) getWidth());
        return { right - 24.0f, r.getY() + 1.0f, 20.0f, 13.0f };
    }

    juce::Array<te::Clip*> clipsIn (const Row& r) const
    {
        juce::Array<te::Clip*> out;
        for (auto* c : r.track->getClips())
            if (tonkori::takes::laneOf (*c) == r.lane) out.add (c);
        return out;
    }

    int laneIndexAt (int y) const
    {
        auto ls = lanes();
        for (int i = 0; i < (int) ls.size(); ++i)
            if (y >= ls[(size_t) i].y && y < ls[(size_t) i].y + ls[(size_t) i].h) return i;
        if (! ls.empty() && y >= ls.back().y + ls.back().h) return (int) ls.size() - 1;
        return ls.empty() ? -1 : 0;
    }

    juce::Rectangle<float> clipRect (te::Clip& c, const Lane& l) const
    {
        const auto pos = c.getPosition();
        const float x1 = vs.timeToX (pos.getStart()), x2 = vs.timeToX (pos.getEnd());
        return { x1, (float) l.y + 2.0f, juce::jmax (1.0f, x2 - x1), (float) l.h - 4.0f };
    }

    static juce::Rectangle<float> waveArea (juce::Rectangle<float> r) { return r.getHeight() > 34 ? r.withTrimmedTop (15.0f) : r; }

    //==============================================================================
    void paint (juce::Graphics& g) override
    {
        // (a frame may be several areas painted one after the other)
        if (const double now = juce::Time::getMillisecondCounterHiRes(); now - lastDrawn > 3.0) { ++timesDrawn; lastDrawn = now; }
        // pinned tracks (Track Pin) stay at the top: the rows scrolled under them are drawn clipped below them,
        // then the pinned rows on top
        const int pb = pinnedBottom (vs);
        if (pb <= 0) { paintRows (g, lanes(), true); cue.draw (g); return; }
        auto all = lanes();
        std::vector<Row> pinnedRows, rest;
        for (auto& r : all) (tonkori::groups::isPinned (*r.track) ? pinnedRows : rest).push_back (r);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.excludeClipRegion ({ 0, videoHeight (vs), getWidth(), pb - videoHeight (vs) });
            paintRows (g, all, true);
        }
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion ({ 0, videoHeight (vs), getWidth(), pb - videoHeight (vs) });
            paintRows (g, pinnedRows, false);
        }
        g.setColour (colours::lineStrong);
        g.drawHorizontalLine (pb - 1, 0.0f, (float) getWidth());          // where the pinned tracks end
        cue.draw (g);
    }

    //==============================================================================
    double lastDrawn = 0.0;
    int timesDrawn = 0;                          // (for the robot: frames that reached the screen)
    GridCue cue { *this };                       // the line of the grid that what is dragged is on, and where it lands (GridCue.h)

    void showCue (const Magnet& m, const juce::String& where, juce::Point<float> at, juce::Rectangle<float> clip = {})
    {
        cue.show (m.line ? vs.timeToX (*m.line) : -1.0f, where + "   " + Magnet::name (vs), at, clip);
    }

    void paintRows (juce::Graphics& g, const std::vector<Row>& ls, bool fullFloor)
    {
        juce::ignoreUnused (fullFloor);
        {
            // the floor below the last track is structure: the material shows there
            const int floorY = ls.empty() ? 0 : ls.back().y + ls.back().h;
            g.setColour (colours::bg);
            g.fillRect (0, 0, getWidth(), floorY);
            if (floorY < getHeight()) material::fill (g, *this, { 0, floorY, getWidth(), getHeight() - floorY }, colours::bg, colours::schemeName);
        }

        int trackIdx = 0;
        for (size_t i = 0; i < ls.size(); ++i)
        {
            auto& l = ls[i];
            if (l.lane == 0) ++trackIdx;
            const bool sel = vs.selection.isSelected (l.track);
            auto c = l.lane > 0 ? colours::bg.brighter (0.025f) : l.lane < 0 ? colours::bg.brighter (0.01f) : (trackIdx % 2 ? colours::lane : colours::laneAlt);
            g.setColour (sel && l.lane == 0 ? c.brighter (0.04f) : c);
            g.fillRect (0, l.y, getWidth(), l.h);
        }

        drawGrid (g);
        // the floor lies below the plates around it: the ruler and the track headers shade its edges
        relief::cast (g, getLocalBounds().toFloat(), relief::From::above, 9.0f, 0.9f);
        relief::cast (g, getLocalBounds().toFloat(), relief::From::left, 7.0f, 0.7f);

        for (auto& l : ls)
        {
            g.setColour (colours::line);
            g.drawHorizontalLine (l.y + l.h - 1, 0.0f, (float) getWidth());

            if (LayerLanes::isRow (l.lane)) { layers.paint (g, *l.track, l.lane, spaceOf (l), colourOf (*l.track)); continue; }

            for (auto* c : clipsIn (l))
            {
                auto r = clipRect (*c, l);
                if (r.getRight() < 0 || r.getX() > getWidth()) continue;
                const bool dragged = drag.type == DragType::move && drag.hasMoved && isDragged (c);
                drawClip (g, *c, r, l, dragged && ! drag.copy ? 0.35f : 1.0f);
            }

            if (l.lane == 0 && tonkori::groups::isGroup (*l.track)) drawGroupSummary (g, l);
            if (l.lane == 0) drawRecording (g, l);
            if (l.lane == 0) drawEnvelopeOverClips (g, l);
            if (l.lane < 0) drawAutomation (g, l);
        }

        // range selection: light falling on the plates (drawn over the clips), with lit edges
        if (vs.timeSelection)
        {
            const float x1 = vs.timeToX (vs.timeSelection->getStart()), x2 = vs.timeToX (vs.timeSelection->getEnd());
            const auto light = colours::selection.withMultipliedAlpha (colours::lightTheme ? 0.7f : 1.0f);
            for (auto& l : ls)
                if (l.lane == 0 && vs.rangeTracks.contains (l.track->itemID))
                {
                    g.setColour (light);
                    g.fillRect (x1, (float) l.y, x2 - x1, (float) l.h);
                    g.setColour (colours::lightEdge.withMultipliedAlpha (0.6f));
                    g.fillRect (x1, (float) l.y, x2 - x1, 1.5f);
                }
            g.setColour (colours::lightEdge);
            g.drawVerticalLine ((int) x1, 0.0f, (float) getHeight());
            g.drawVerticalLine ((int) x2, 0.0f, (float) getHeight());
        }

        // swipe comp in progress
        if (drag.type == DragType::swipe && drag.hasMoved && drag.swipeRow >= 0 && drag.swipeRow < (int) ls.size())
        {
            auto& l = ls[(size_t) drag.swipeRow];
            const float x1 = vs.timeToX (drag.swipeRange.getStart()), x2 = vs.timeToX (drag.swipeRange.getEnd());
            g.setColour (colours::accent.withAlpha (0.35f));
            g.fillRect (x1, (float) l.y, x2 - x1, (float) l.h);
            g.setColour (colours::accent);
            g.drawRect (x1, (float) l.y, x2 - x1, (float) l.h, 1.5f);
        }

        if (drag.type == DragType::move && drag.hasMoved)
            drawMoveGhosts (g, ls);

        // source-destination zones
        {
            auto zone = [&] (std::optional<double> a, std::optional<double> b, const juce::Array<te::EditItemID>& ids, juce::Colour c)
            {
                if (! a && ! b) return;
                for (auto& l : ls)
                    if (l.lane == 0 && ids.contains (l.track->itemID))
                    {
                        const float x1 = a ? vs.timeToX (te::TimePosition::fromSeconds (*a)) : -1.0f;
                        const float x2 = b ? vs.timeToX (te::TimePosition::fromSeconds (*b)) : -1.0f;
                        g.setColour (c);
                        if (a) g.fillRect (x1 - 0.5f, (float) l.y, 2.0f, (float) l.h);
                        if (b) g.fillRect (x2 - 1.5f, (float) l.y, 2.0f, (float) l.h);
                        if (a && b) { g.setColour (c.withAlpha (0.14f)); g.fillRect (x1, (float) l.y, x2 - x1, (float) l.h); }
                    }
            };
            zone (vs.srcDest.srcIn, vs.srcDest.srcOut, vs.srcDest.srcTracks, juce::Colour (0xff3dd68c));
            zone (vs.srcDest.dstIn, vs.srcDest.dstOut, vs.srcDest.dstTracks, juce::Colour (0xffe5484d));
        }

        // Find Similar Sound results
        for (size_t i = 0; i < vs.similarHits.size(); ++i)
        {
            auto& h = vs.similarHits[i];
            for (auto& l : ls)
                if (l.lane == 0 && l.track->itemID == h.track)
                {
                    const float x1 = vs.timeToX (h.range.getStart()), x2 = vs.timeToX (h.range.getEnd());
                    const bool current = (int) i == vs.currentSimilar;
                    g.setColour (juce::Colour (0xff42d4e6).withAlpha (current ? 0.35f : 0.18f));
                    g.fillRect (x1, (float) l.y + 2, x2 - x1, (float) l.h - 4);
                    g.setColour (juce::Colour (0xff42d4e6));
                    g.drawRect (x1, (float) l.y + 2, x2 - x1, (float) l.h - 4, current ? 2.0f : 1.0f);
                    g.setFont (font (10.0f, true));
                    g.drawText (juce::String ((int) h.score) + "%", juce::Rectangle<float> (x1 + 2, (float) l.y + 4, 40, 12), juce::Justification::centredLeft);
                }
        }

        drawVideoRow (g);

        // insert marker + playhead
        auto& t = vs.edit.getTransport();
        g.setColour (colours::textDim.withAlpha (0.7f));
        const float im = vs.timeToX (vs.insertMarker);
        const float dashes[] = { 3.0f, 3.0f };
        g.drawDashedLine ({ im, 0.0f, im, (float) getHeight() }, dashes, 2, 1.0f);

        if (t.isPlaying())
        {
            const float ph = vs.timeToX (vs.playheadForDrawing());
            g.setColour (t.isRecording() ? colours::record : colours::playhead);
            g.fillRect (ph - 0.5f, 0.0f, 1.5f, (float) getHeight());
        }
        else
        {
            g.setColour (colours::playhead.withAlpha (0.85f));
            g.fillRect (im - 0.5f, 0.0f, 1.5f, (float) getHeight());
        }
    }

    //==============================================================================
    // Mouse: Smart Tool (Pro Tools) — top corners fade, edges trim, upper half selects time,
    // lower half moves. Other tools force one behaviour. Everything works while playing/recording.
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (auto row = layerRowAt (e.y)) { setMouseCursor (layers.cursorAt (*row->track, row->lane, spaceOf (*row), e.position)); return; }
        if (auto row = autoRowAt (e.y))
        {
            auto* p = autoParamOf (*row);
            const int near = p ? pointNear (*p, *row, e.position) : -1;
            const int seg = p != nullptr && near < 0 ? segmentNear (*p, *row, e.position) : -1;
            setMouseCursor (near >= 0 ? juce::MouseCursor::DraggingHandCursor
                            : seg >= 0 ? (e.mods.isAltDown() ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::UpDownResizeCursor)
                            : e.mods.isAltDown() ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::CrosshairCursor);
            if (autoHoverParam != p || autoHoverSegment != seg) { autoHoverParam = p; autoHoverSegment = seg; repaint(); }
            if (autoHover != near) { autoHover = near; autoHoverParam = p; repaint(); }
            autoHoverOnClips = false;
            return;
        }
        if (auto row = overlayRowAt (e.position))
        {
            // on an envelope drawn over the clips: its points and its line take the pointer
            auto* p = autoParamOf (*row);
            const int near = pointNear (*p, *row, e.position);
            const int seg = near < 0 ? segmentNear (*p, *row, e.position) : -1;
            setMouseCursor (near >= 0 ? juce::MouseCursor::DraggingHandCursor
                            : seg >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::CrosshairCursor);
            if (autoHoverParam != p || autoHoverSegment != seg || autoHover != near || ! autoHoverOnClips)
            {
                autoHoverParam = p; autoHoverSegment = seg; autoHover = near; autoHoverOnClips = true;
                repaint();
            }
            return;
        }
        if (autoHoverOnClips) { autoHoverOnClips = false; autoHover = -1; autoHoverSegment = -1; autoHoverParam = nullptr; repaint(); }
        if (warpMarkerAt (e.position).first != nullptr) { setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); return; }
        auto hit = hitTest (e.position);
        using C = juce::MouseCursor;
        switch (hit.zone)
        {
            case Zone::trimStart: case Zone::trimEnd: setMouseCursor (C::LeftRightResizeCursor); break;
            case Zone::fadeIn: case Zone::fadeOut:    setMouseCursor (C::CrosshairCursor); break;
            case Zone::body:                          setMouseCursor (C::DraggingHandCursor); break;
            case Zone::split:                         setMouseCursor (C::CopyingCursor); break;
            case Zone::gainLine:                      setMouseCursor (C::UpDownResizeCursor); break;
            case Zone::gainPoint:                     setMouseCursor (C::PointingHandCursor); break;
            case Zone::envPoint:                      setMouseCursor (C::PointingHandCursor); break;
            case Zone::xfade:                         setMouseCursor (C::PointingHandCursor); break;
            case Zone::video:                         setMouseCursor (C::DraggingHandCursor); break;
            default:                                  setMouseCursor (C::IBeamCursor); break;
        }
        if (hover.clip != hit.clip || hover.zone != hit.zone) { hover = hit; repaint(); }
    }

    void mouseExit (const juce::MouseEvent&) override { hover = {}; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = {};
        autoDrag = {};
        warpDrag = {};
        vs.trackFocus = false;                                  // Cmd-D acts on clips or the time selection again
        layerDrag.reset();
        if (auto row = layerRowAt (e.y))
        {
            if (vs.timeSelection) { vs.timeSelection.reset(); vs.changed(); }                  // (one thing is chosen at a time)
            layers.mouseDown (e, *row->track, row->lane, spaceOf (*row)); layerDrag = row; return;
        }
        if (layers.chosen) { layers.chosen.reset(); repaint(); }
        if (! e.mods.isPopupMenu())
            for (auto& l : lanes())
                if (l.lane == 0 && e.y >= l.y && e.y < l.y + 18)
                    for (auto* c : clipsIn (l)) if (layerCountArea (*c, clipRect (*c, l)).contains (e.position)) { vs.selection.selectOnly (c); if (vs.runCommand) vs.runCommand ("Layers"); return; }
        if (auto row = autoRowAt (e.y)) { automationDown (e, *row); return; }
        if (auto row = overlayRowAt (e.position)) { automationDown (e, *row); return; }      // the envelope over the clips
        if (auto [wc, wi] = warpMarkerAt (e.position); wc != nullptr && ! e.mods.isPopupMenu())
        {
            vs.edit.getUndoManager().beginNewTransaction ("Warp");
            if (e.mods.isAltDown()) { tonkori::tempo::removeMarker (*wc, wi, &vs.edit.getUndoManager()); runWarp (*wc, [safe = juce::Component::SafePointer<juce::Component> (this)] { if (safe != nullptr) safe->repaint(); }); return; }
            warpDrag.clip = wc; warpDrag.index = wi;
            return;
        }
        if (vs.tool == Tool::scrub && ! e.mods.isPopupMenu() && e.y >= videoHeight (vs))
        {
            if (vs.edit.getTransport().isRecording()) return;         // an audition stops the transport: it would end the take
            drag.type = DragType::scrub;
            scrubAt (vs.xToTime (e.x));
            return;
        }
        auto hit = hitTest (e.position);
        if (e.y < videoHeight (vs) && hit.zone != Zone::video)
        {
            if (e.mods.isPopupMenu()) return;
            vs.insertMarker = vs.snap (vs.xToTime (e.x));
            vs.locate (vs.insertMarker);                               // also while playing: it carries on from here
            vs.changed();
            return;
        }
        if (hit.zone == Zone::video && e.mods.isPopupMenu()) { showVideoMenu(); return; }
        const juce::ScopedValueSetter<bool> freely (vs.freeHeld, freeOf (e));
        drag.downPos = e.position;
        drag.downTime = vs.xToTime (e.x);
        drag.downLane = laneIndexAt (e.y);

        if (e.mods.isPopupMenu())
        {
            if (hit.clip && ! vs.selection.isSelected (hit.clip)) vs.selection.selectOnly (hit.clip);
            showContextMenu (hit, e);
            return;
        }

        auto& um = vs.edit.getUndoManager();

        if (hit.zone == Zone::split && hit.clip)
        {
            // the Cut tool: with several clips selected and this one among them, every one of them is cut there (Live)
            um.beginNewTransaction ("Split");
            auto made = tonkori::multiedit::cut (vs.edit, tonkori::multiedit::targets (*hit.clip, selectedClips()), vs.snap (vs.xToTime (e.x)), &um);
            if (! made.isEmpty()) vs.selection.select (made);
            return;
        }

        drag.clip = hit.clip;
        drag.clipRef = hit.clip;
        drag.audioClip = dynamic_cast<te::AudioClipBase*> (hit.clip);

        if (hit.zone == Zone::video)
        {
            um.beginNewTransaction ("Move video");
            drag.type = DragType::video;
            drag.videoStart = vs.video.start;
            return;
        }

        if ((hit.zone == Zone::envPoint || hit.zone == Zone::envLine) && hit.clip != nullptr)
        {
            auto prm = tonkori::clipenv::shownParam (*hit.clip);
            um.beginNewTransaction ("Clip envelope");
            auto env = prm != nullptr ? tonkori::clipenv::envelopeFor (*hit.clip, *prm, hit.zone == Zone::envLine) : nullptr;     // the first point makes it
            if (env != nullptr && prm != nullptr)
            {
                vs.selection.selectOnly (hit.clip);
                if (hit.zone == Zone::envPoint && (e.mods.isAltDown() || e.getNumberOfClicks() >= 2))
                {
                    // Option-click, or a double-click (the owner, 13 Dec), takes a point away
                    um.beginNewTransaction ("Delete automation point");
                    tonkori::clipenv::removePoint (*hit.clip, *env, hit.point);
                    swallowDoubleClick = e.getNumberOfClicks() >= 2;
                    vs.changed();
                    return;
                }
                if (hit.zone == Zone::envLine)
                {
                    const auto r = clipRect (*hit.clip, lanes()[(size_t) hit.row]);
                    hit.point = tonkori::clipenv::addPoint (*hit.clip, *env, *prm, vs.xToTime (e.x), envValue (*prm, e.position.y, waveArea (r)));
                }
                drag.type = DragType::envPoint;
                drag.envIndex = hit.point;
                vs.changed();
                return;
            }
        }

        if (hit.zone == Zone::gainPoint && drag.audioClip)
        {
            um.beginNewTransaction ("Clip gain");
            auto pts = tonkori::gainline::getPoints (*hit.clip);
            if (e.mods.isAltDown())
            {
                pts.erase (pts.begin() + hit.point);
                tonkori::gainline::setPoints (*hit.clip, pts);
                vs.changed();
                return;
            }
            drag.type = DragType::gainPoint;
            drag.gainIndex = hit.point;
            drag.gainStart = pts;
            vs.selection.selectOnly (hit.clip);
            return;
        }

        if (hit.zone == Zone::gainLine && drag.audioClip)
        {
            um.beginNewTransaction ("Clip gain");
            auto pts = tonkori::gainline::getPoints (*hit.clip);
            vs.selection.selectOnly (hit.clip);
            if (e.mods.isCommandDown())
            {
                drag.type = DragType::gainAll;                      // drag the whole line
                if (pts.empty()) pts = { { tonkori::gainline::contentTime (*hit.clip, hit.clip->getPosition().getStart()), 0.0 } };
                drag.gainStart = pts;
                return;
            }
            const auto r = clipRect (*hit.clip, lanes()[(size_t) hit.row]);
            const double t = tonkori::gainline::contentTime (*hit.clip, vs.xToTime (e.x));
            pts.push_back ({ t, juce::jlimit (gainBottom, gainTop, yToGain (e.position.y, waveArea (r))) });
            tonkori::gainline::setPoints (*hit.clip, pts);
            auto sorted = tonkori::gainline::getPoints (*hit.clip);
            drag.type = DragType::gainPoint;
            for (int i = 0; i < (int) sorted.size(); ++i) if (sorted[(size_t) i].t == t) drag.gainIndex = i;
            drag.gainStart = sorted;
            vs.changed();
            return;
        }

        if ((hit.zone == Zone::trimStart || hit.zone == Zone::trimEnd) && e.mods.isAltDown() && drag.audioClip)
        {
            um.beginNewTransaction ("Time-stretch (TCE)");
            drag.type = hit.zone == Zone::trimStart ? DragType::tceStart : DragType::tceEnd;
            drag.original = hit.clip->getPosition();
            takeEdge (hit.zone == Zone::trimStart ? drag.original.getStart() : drag.original.getEnd());
            drag.originalRatio = drag.audioClip->getSpeedRatio();
            vs.selection.selectOnly (hit.clip);
            return;
        }

        if (hit.row >= 0 && lanes()[(size_t) hit.row].lane > 0 && hit.zone != Zone::body)
        {
            drag.type = DragType::swipe;                            // comp by dragging across a take
            drag.swipeRow = hit.row;
            drag.rangeAnchor = vs.snap (vs.xToTime (e.x));
            drag.swipeRange = { drag.rangeAnchor, drag.rangeAnchor };
            return;
        }

        switch (hit.zone)
        {
            case Zone::fadeIn:
            case Zone::fadeOut:
            {
                if (! drag.audioClip) break;
                um.beginNewTransaction ("Fade");
                drag.type = e.mods.isAltDown() ? DragType::fadeShape : DragType::fade;
                drag.fadeIn = hit.zone == Zone::fadeIn;
                drag.startSpec = fades::getSpec (*drag.audioClip, drag.fadeIn);
                takeEdge (drag.fadeIn ? hit.clip->getPosition().getStart() + drag.audioClip->getFadeIn() : hit.clip->getPosition().getEnd() - drag.audioClip->getFadeOut());
                if (drag.type == DragType::fadeShape && FadeSpec::getParamName (drag.startSpec.shape).isEmpty())
                {
                    drag.startSpec.shape = FadeSpec::Shape::exponential;
                    drag.startSpec.param = 0.0;
                }
                {
                    // several clips selected and this one among them: the same fade on all of them (Live)
                    auto all = tonkori::multiedit::targets (*hit.clip, selectedClips());
                    drag.multi = all.size() > 1 ? tonkori::multiedit::capture (all) : std::vector<tonkori::multiedit::Original>();
                    if (all.size() < 2) vs.selection.selectOnly (hit.clip);
                }
                break;
            }
            case Zone::trimStart:
            case Zone::trimEnd:
                um.beginNewTransaction ("Trim");
                drag.type = hit.zone == Zone::trimStart ? DragType::trimStart : DragType::trimEnd;
                drag.original = hit.clip->getPosition();
                takeEdge (hit.zone == Zone::trimStart ? drag.original.getStart() : drag.original.getEnd());
                scrubTrim = e.mods.isCtrlDown();          // Scrub Trim: hear the edge as it moves
                captureTrackClips (hit.clip);
                {
                    // several clips selected and this one among them: every one trimmed by the same amount (Live)
                    auto all = tonkori::multiedit::targets (*hit.clip, selectedClips());
                    drag.multi = all.size() > 1 ? tonkori::multiedit::capture (all) : std::vector<tonkori::multiedit::Original>();
                    if (all.size() < 2) vs.selection.selectOnly (hit.clip);
                }
                break;

            case Zone::body:
            case Zone::xfade:
                drag.type = DragType::move;
                if (e.mods.isCommandDown() || e.mods.isShiftDown())
                {
                    if (vs.selection.isSelected (hit.clip)) { vs.selection.deselect (hit.clip); drag.type = DragType::none; }
                    else vs.selection.addToSelection (hit.clip);
                }
                else if (! vs.selection.isSelected (hit.clip))
                {
                    vs.selection.selectOnly (hit.clip);
                }
                else drag.clickedSelected = true;

                // edit groups: the lined-up clips on the other members join now, so this drag moves them too
                for (auto* a : tonkori::links::expandSelection (vs.edit, vs.selection.getSelectedObjects())) vs.selection.addToSelection (a);
                for (auto* c : vs.selection.getItemsOfType<te::Clip>())
                    drag.moving.push_back ({ c->itemID, c->getPosition(), laneIndexOfClip (c) });
                drag.copy = e.mods.isAltDown();
                drag.magnet.begin (vs, hit.clip->getPosition().getStart());
                break;

            case Zone::range:
            case Zone::none:
            default:
                drag.type = DragType::range;
                drag.rangeAnchor = vs.snap (vs.xToTime (e.x));
                drag.magnet.begin (vs, drag.rangeAnchor);
                if (e.mods.isShiftDown())
                {
                    // Shift: the selection reaches to here, from its far end, or from the cursor when there is none
                    const auto was = vs.timeSelection.value_or (te::TimeRange (vs.insertMarker, vs.insertMarker));
                    const auto here = drag.rangeAnchor;
                    drag.rangeAnchor = here < was.getStart() ? was.getEnd() : was.getStart();
                    if (here != drag.rangeAnchor) { drag.hasMoved = true; selectRangeTo (here, drag.downLane, vs.timeSelection.has_value()); }
                }
                break;
        }
        repaint();
    }

    void takeEdge (te::TimePosition at) { drag.edgeFrom = at; drag.magnet.begin (vs, at); }

    /** Time selected from the drag's anchor to t, on the lanes from where it began to `lane` (and, added to, on those there were). */
    void selectRangeTo (te::TimePosition t, int lane, bool keepTracks = false)
    {
        vs.timeSelection = te::TimeRange (juce::jmin (t, drag.rangeAnchor), juce::jmax (t, drag.rangeAnchor));
        if (! keepTracks) vs.rangeTracks.clear();
        auto ls = lanes();
        if (ls.empty()) return;
        const int a = juce::jlimit (0, (int) ls.size() - 1, drag.downLane), b = juce::jlimit (0, (int) ls.size() - 1, lane);
        for (int i = juce::jmin (a, b); i <= juce::jmax (a, b); ++i)
            vs.rangeTracks.addIfNotAlreadyThere (ls[(size_t) i].track->itemID);
        vs.selection.deselectAll();
        vs.changed();
    }

    bool dragClipGone() const { return drag.clip != nullptr && drag.clipRef.get() == nullptr; }

    // Scrub tool (7) and Scrub Trim (Ctrl held while trimming): the audio under the mouse, or at the moving edge
    std::unique_ptr<tonkori::scrub::Scrubber> scrubber;
    bool scrubTrim = false;
    void scrubAt (te::TimePosition t)
    {
        if (scrubber == nullptr) scrubber = std::make_unique<tonkori::scrub::Scrubber> (vs.edit.getTransport());
        scrubber->at (t);
    }
    void endScrub()
    {
        if (scrubber != nullptr) scrubber->end();
        scrubber = nullptr;
        scrubTrim = false;
    }

public:
    /** For tests: a scrub drag as the Scrub tool makes it, through the given x positions. */
    void scrubThrough (const juce::Array<float>& xs, std::function<void (int)> afterEach)
    {
        for (int i = 0; i < xs.size(); ++i) { scrubAt (vs.xToTime (xs[i])); if (afterEach) afterEach (i); }
        endScrub();
    }
    bool isScrubbing() const { return scrubber != nullptr && scrubber->isActive(); }

    /** Cmd held while dragging: free of the grid. (Shift and Cmd at the end of a move put the clip on a take lane.) */
    static bool freeOf (const juce::MouseEvent& e) { return e.mods.isCommandDown() && ! e.mods.isShiftDown(); }

    /** What is dragged by its edge (a trim, a stretch, a fade), brought to where the pointer is; once let go, onto the line. */
    void dragEdge (const juce::MouseEvent& e, bool landing)
    {
        if (drag.type != DragType::tceStart && drag.type != DragType::tceEnd && drag.type != DragType::trimStart
             && drag.type != DragType::trimEnd && drag.type != DragType::fade) return;
        const auto by = vs.xToTime (e.x) - drag.downTime;
        const auto p = drag.magnet.to (vs, drag.edgeFrom + by);
        const auto at = landing ? p.lands : p.shown;
        switch (drag.type)
        {
            case DragType::tceStart:
            case DragType::tceEnd:    tonkori::stretch::tceTrim (*drag.audioClip, drag.original, drag.originalRatio, p.lands, drag.type == DragType::tceEnd); break;
            case DragType::trimStart: trimStartTo (at); break;
            case DragType::trimEnd:   trimEndTo (at); break;
            case DragType::fade:      fadeTo (at); break;
            default: return;
        }
        const int row = laneIndexOfClip (drag.clip);
        const auto ls = lanes();
        showCue (drag.magnet, vs.format (p.lands), e.position, row >= 0 ? clipRect (*drag.clip, ls[(size_t) row]) : juce::Rectangle<float>());
        repaintEdgeRows();
        vs.clipsChanged();
    }

    bool isDraggingAnEdge() const
    {
        return drag.hasMoved && (drag.type == DragType::tceStart || drag.type == DragType::tceEnd || drag.type == DragType::trimStart
                                  || drag.type == DragType::trimEnd || drag.type == DragType::fade);
    }
    /** The rows of the clips whose edge is dragged. */
    void repaintEdgeRows()
    {
        const auto ls = lanes();
        auto row = [&] (te::Clip* c) { if (const int i = c != nullptr ? laneIndexOfClip (c) : -1; i >= 0) repaint (0, ls[(size_t) i].y, getWidth(), ls[(size_t) i].h); };
        row (drag.clip);
        for (auto& m : drag.multi) row (m.clip.get());
    }
    /** The rows being recorded, from the punch in to now. */
    void repaintRecording()
    {
        for (auto& l : lanes())
            if (l.lane == 0)
                for (auto* in : inputsFor (*l.track))
                    if (in->isRecording (l.track->itemID))
                    {
                        const int x = (int) vs.timeToX (in->getPunchInTime (l.track->itemID)) - 3;
                        repaint (juce::jmax (0, x), l.y, getWidth(), l.h);
                        break;
                    }
    }

    void trimStartTo (te::TimePosition newStart)
    {
        const auto minStart = drag.original.getStart() - drag.original.getOffset();
        const auto maxStart = drag.original.getEnd() - te::TimeDuration::fromSeconds (0.002);
        newStart = juce::jlimit (juce::jmax (0_tp, minStart), maxStart, newStart);
        if (drag.multi.size() > 1) tonkori::multiedit::trimStart (drag.multi, newStart - drag.original.getStart());
        else drag.clip->setStart (newStart, true, false);
        if (scrubTrim) scrubAt (newStart);
    }

    void trimEndTo (te::TimePosition newEnd)
    {
        auto* c = drag.clip;
        newEnd = juce::jmax (drag.original.getStart() + te::TimeDuration::fromSeconds (0.002), newEnd);
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
        {
            const auto maxEnd = drag.original.getStart() + (ac->getSourceLength() - drag.original.getOffset());
            if (ac->getSourceLength() > 0_td && ! ac->isLooping()) newEnd = juce::jmin (newEnd, maxEnd);
        }
        if (drag.multi.size() > 1) tonkori::multiedit::trimEnd (drag.multi, newEnd - drag.original.getEnd());
        else c->setEnd (newEnd, true);
        if (scrubTrim) scrubAt (newEnd - te::TimeDuration::fromSeconds (0.08));   // the audio just before the end
        if (vs.mode == EditMode::shuffle && drag.multi.size() < 2) rippleFollowing (c->getPosition().getEnd() - drag.original.getEnd());
    }

    void fadeTo (te::TimePosition edge)
    {
        auto* c = drag.audioClip;
        const auto pos = c->getPosition();
        const auto l = te::TimeDuration::fromSeconds (juce::jmax (0.0, (drag.fadeIn ? edge - pos.getStart() : pos.getEnd() - edge).inSeconds()));
        if (drag.multi.size() > 1) { tonkori::multiedit::fadeLength (drag.multi, drag.fadeIn, l, drag.startSpec); return; }
        fades::setLength (*c, drag.fadeIn, l);
        if (! c->state.hasProperty (drag.fadeIn ? ids::fadeInSpec : ids::fadeOutSpec))
            fades::setSpec (*c, drag.fadeIn, drag.startSpec);
    }

    /** The clips on the move, brought to where the pointer is. */
    void dragMove (const juce::MouseEvent& e)
    {
        if (drag.moving.empty()) return;
        const auto held = std::find_if (drag.moving.begin(), drag.moving.end(), [this] (auto& m) { return drag.clip != nullptr && m.id == drag.clip->itemID; });
        const auto from = (held != drag.moving.end() ? *held : drag.moving.front()).pos.getStart();
        const bool first = ! drag.shown;
        if (! first) repaintGhosts();
        const auto p = drag.magnet.to (vs, from + (vs.xToTime (e.x) - drag.downTime));
        drag.moveDelta = p.lands - from;
        drag.shownDelta = p.shown - from;
        drag.laneDelta = laneIndexAt (e.y) - drag.downLane;
        drag.shown = true;
        const auto ls = lanes();
        showCue (drag.magnet, vs.format (p.lands) + (drag.copy ? "  copy" : ""), e.position,
                 ls.empty() ? juce::Rectangle<float>() : ghostRect (held != drag.moving.end() ? *held : drag.moving.front(), ls));
        if (first) repaint(); else repaintGhosts();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (layerDrag) { layers.mouseDrag (e); return; }
        if (dragClipGone()) { drag = {}; cue.end(); repaint(); return; }
        if (drag.type == DragType::scrub) { scrubAt (vs.xToTime (e.x)); return; }
        if (autoDrag.param != nullptr) { automationDrag (e); return; }
        if (warpDrag.clip != nullptr)
        {
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (warpDrag.clip.get()))
            {
                const auto t = e.mods.isCommandDown() ? vs.xToTime (e.x) : vs.snap (vs.xToTime (e.x));
                tonkori::tempo::moveMarkerToEditTime (*ac, warpDrag.index, t.inSeconds(), &vs.edit.getUndoManager());
                repaint();
            }
            return;
        }
        if (e.mods.isPopupMenu()) return;
        const juce::ScopedValueSetter<bool> freely (vs.freeHeld, freeOf (e));
        if (e.getDistanceFromDragStart() > 3) drag.hasMoved = true;
        if (! drag.hasMoved) return;

        const auto time = vs.xToTime (e.x);

        switch (drag.type)
        {
            case DragType::video:
            {
                const double ns = juce::jmax (0.0, vs.snap (te::TimePosition::fromSeconds (drag.videoStart) + (time - drag.downTime)).inSeconds());
                if (vs.video.setStart) vs.video.setStart (ns);
                vs.changed();
                break;
            }
            case DragType::tceStart: case DragType::tceEnd: case DragType::trimStart: case DragType::trimEnd: case DragType::fade:
                dragEdge (e, false);
                break;
            case DragType::envPoint:
            {
                if (e.getDistanceFromDragStart() < 3) break;         // a click (the first of a double-click) moves nothing: 3 px before a node follows
                auto env = tonkori::clipenv::shown (*drag.clip);
                auto prm = tonkori::clipenv::shownParam (*drag.clip);
                const int li = laneIndexOfClip (drag.clip);
                if (env == nullptr || prm == nullptr || li < 0 || drag.envIndex < 0) break;
                auto& curve = tonkori::clipenv::curveOf (*env);
                if (drag.envIndex >= curve.getNumPoints()) break;
                const auto area = waveArea (clipRect (*drag.clip, lanes()[(size_t) li]));
                // Shift: up and down only; the point stays between its neighbours and inside the clip
                auto t = e.mods.isShiftDown() ? tonkori::clipenv::timelineTime (*drag.clip, curve.getPointPosition (drag.envIndex)) : vs.snap (time);
                const auto cr = drag.clip->getPosition().time;
                t = juce::jlimit (cr.getStart(), cr.getEnd(), t);
                if (drag.envIndex > 0)
                    t = juce::jmax (t, tonkori::clipenv::timelineTime (*drag.clip, curve.getPointPosition (drag.envIndex - 1)) + te::TimeDuration::fromSeconds (1.0e-4));
                if (drag.envIndex + 1 < curve.getNumPoints())
                    t = juce::jmin (t, tonkori::clipenv::timelineTime (*drag.clip, curve.getPointPosition (drag.envIndex + 1)) - te::TimeDuration::fromSeconds (1.0e-4));
                drag.envIndex = tonkori::clipenv::movePoint (*drag.clip, *env, *prm, drag.envIndex, t, envValue (*prm, e.position.y, area));
                vs.changed();
                break;
            }
            case DragType::gainPoint:
            case DragType::gainAll:
            {
                auto pts = drag.gainStart;
                auto ls = lanes();
                const int li = laneIndexOfClip (drag.clip);
                if (li < 0) break;
                const auto wave = waveArea (clipRect (*drag.clip, ls[(size_t) li]));
                const double dDb = -(double) e.getDistanceFromDragStartY() / juce::jmax (1.0f, wave.getHeight()) * (gainTop - gainBottom);
                if (drag.type == DragType::gainAll)
                    for (auto& pt : pts) pt.db = juce::jlimit (-144.0, gainTop, pt.db + dDb);
                else if (drag.gainIndex >= 0 && drag.gainIndex < (int) pts.size())
                {
                    auto& pt = pts[(size_t) drag.gainIndex];
                    pt.db = juce::jlimit (gainBottom, gainTop, pt.db + dDb);
                    if (! e.mods.isShiftDown())       // Shift: vertical only
                    {
                        double nt = pt.t + (time - drag.downTime).inSeconds();
                        const double lo = drag.gainIndex > 0 ? pts[(size_t) drag.gainIndex - 1].t + 1e-4 : -1e9;
                        const double hi = drag.gainIndex + 1 < (int) pts.size() ? pts[(size_t) drag.gainIndex + 1].t - 1e-4 : 1e9;
                        pt.t = juce::jlimit (lo, hi, nt);
                    }
                }
                tonkori::gainline::setPoints (*drag.clip, pts);
                vs.changed();
                break;
            }
            case DragType::swipe:
            {
                const auto t2 = vs.snap (time);
                drag.swipeRange = { juce::jmin (t2, drag.rangeAnchor), juce::jmax (t2, drag.rangeAnchor) };
                repaint();
                break;
            }
            case DragType::fadeShape:
            {
                auto s = drag.startSpec;
                const auto range = FadeSpec::getParamRange (s.shape);
                const double dy = -(double) e.getDistanceFromDragStartY() / 120.0;
                const double sign = s.shape == FadeSpec::Shape::exponential ? -1.0 : 1.0;
                s.param = range.clipValue (drag.startSpec.param + sign * dy * range.getLength());
                if (drag.multi.size() > 1) tonkori::multiedit::fadeShape (drag.multi, drag.fadeIn, s);
                else fades::setSpec (*drag.audioClip, drag.fadeIn, s);
                vs.changed();
                break;
            }
            case DragType::move: dragMove (e); break;
            case DragType::range:
            {
                const auto to = drag.magnet.to (vs, time).lands;
                selectRangeTo (to, laneIndexAt (e.y), e.mods.isShiftDown());
                showCue (drag.magnet, vs.format (to), e.position);
                break;
            }
            default: break;
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (layerDrag) { layerDrag.reset(); layers.mouseUp (e); return; }
        if (scrubber != nullptr) endScrub();
        if (drag.type == DragType::scrub) { drag = {}; return; }
        if (dragClipGone()) { drag = {}; cue.end(); repaint(); return; }
        if (autoDrag.param != nullptr)
        {
            // a click on a line without moving it places a point there, on the line (as Live does)
            if (autoDrag.mode == AutoDrag::Mode::segment && e.getDistanceFromDragStart() < 2)
            {
                auto* p = autoDrag.param.get();
                const auto t = vs.snap (vs.xToTime (e.x));
                tonkori::automation::addPoint (*p, t, tonkori::automation::valueAt (*p, t), &vs.edit.getUndoManager());
            }
            autoDrag = {}; repaint(); return;
        }
        if (warpDrag.clip != nullptr)
        {
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (warpDrag.clip.get()); ac != nullptr && e.getDistanceFromDragStart() > 1)
                runWarp (*ac, [safe = juce::Component::SafePointer<juce::Component> (this)] { if (safe != nullptr) safe->repaint(); });
            warpDrag = {};
            return;
        }
        if (e.mods.isPopupMenu()) { drag = {}; cue.end(); return; }
        const juce::ScopedValueSetter<bool> freely (vs.freeHeld, freeOf (e));
        if (drag.hasMoved && drag.type == DragType::move) dragMove (e);              // (Cmd may have been let go since the last step)
        else if (drag.hasMoved) dragEdge (e, true);                                  // onto the line, whatever was shown on the way
        cue.end();

        if (drag.type == DragType::swipe)
        {
            auto ls = lanes();
            if (drag.hasMoved && drag.swipeRow >= 0 && drag.swipeRow < (int) ls.size() && drag.swipeRange.getLength() > te::TimeDuration())
            {
                vs.edit.getUndoManager().beginNewTransaction ("Comp");
                for (auto* c : clipsIn (ls[(size_t) drag.swipeRow]))
                    if (c->getPosition().time.overlaps (drag.swipeRange))
                        tonkori::takes::promote (*c, drag.swipeRange.getIntersectionWith (c->getPosition().time));
            }
            else
            {
                vs.cursorTo (vs.snap (vs.xToTime (e.x)));
            }
            drag = {};
            vs.changed();
            return;
        }

        // an edit made by hand while it plays: the view stays with it (Follow waits until Play or Stop)
        if (drag.hasMoved && (drag.type == DragType::move || drag.type == DragType::trimStart || drag.type == DragType::trimEnd
                               || drag.type == DragType::fade || drag.type == DragType::fadeShape)) vs.userMovedView();

        if (drag.type == DragType::range && drag.hasMoved && vs.timeSelection)
            vs.cursorTo (vs.timeSelection->getStart());                    // Play, Record, Paste and Split agree on where a selection starts
        else if (drag.type == DragType::move && drag.hasMoved)
        {
            const auto grabbed = std::find_if (drag.moving.begin(), drag.moving.end(), [this] (auto& m) { return drag.clip != nullptr && m.id == drag.clip->itemID; });
            const auto to = grabbed != drag.moving.end() ? std::optional<te::TimePosition> (grabbed->pos.getStart() + drag.moveDelta) : std::nullopt;
            commitMove (e.mods.isCommandDown() && e.mods.isShiftDown());
            if (to) vs.cursorTo (juce::jmax (0_tp, *to));                  // the clip is still the one selected: Play starts at it
        }
        else if (! drag.hasMoved)
        {
            if (drag.type == DragType::range)
            {
                // Plain click on empty space: place the insert marker, select the track.
                vs.timeSelection.reset();
                vs.rangeTracks.clear();
                const auto t = vs.snap (vs.xToTime (e.x));
                vs.insertMarker = t;
                // Also while playing, on empty timeline: it carries on from here (Build 36, 2.3). A click on a clip, with the
                // Range tool or the Smart tool on its upper half, places the marker and leaves what is playing alone, as a
                // click on its lower half does: choosing a tool and clicking a clip to work on it threw the playhead there.
                if (! vs.edit.getTransport().isPlaying() || hitTest (e.position).clip == nullptr) vs.locate (t);
                auto ls = lanes();
                const int li = laneIndexAt (e.y);
                if (li >= 0 && li < (int) ls.size() && e.y < ls.back().y + ls.back().h) vs.selection.selectOnly (ls[(size_t) li].track);
                else vs.selection.deselectAll();
            }
            else if (drag.type == DragType::move && drag.clip)
            {
                if (drag.clickedSelected && ! e.mods.isAnyModifierKeyDown()) vs.selection.selectOnly (drag.clip);
                vs.timeSelection.reset();
                vs.rangeTracks.clear();
                // a clip chosen by its bar: Play starts at the clip's own start, with Loop on or off (the owner, 23 Dec). A click in
                // its upper half puts the cursor at the place clicked
                auto start = drag.clip->getPosition().getStart();
                if (e.mods.isShiftDown() || e.mods.isCommandDown())
                    for (auto* c : vs.selection.getItemsOfType<te::Clip>()) start = juce::jmin (start, c->getPosition().getStart());
                vs.cursorTo (start);
            }
        }

        drag = {};
        vs.changed();
    }

    WheelSteps wheelRows;
    bool swallowDoubleClick = false;      // the second click of a double-click already deleted a node

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (std::exchange (swallowDoubleClick, false)) return;
        if (auto row = layerRowAt (e.y)) { layers.mouseDoubleClick (e, *row->track, row->lane, spaceOf (*row)); return; }
        if (auto row = autoRowAt (e.y))
        {
            if (auto* p = autoParamOf (*row))
            {
                autoDrag = {};
                const int i = pointNear (*p, *row, e.position);
                if (i >= 0) { vs.edit.getUndoManager().beginNewTransaction ("Delete automation point"); p->getCurve().removePoint (i, &vs.edit.getUndoManager()); repaint(); }
            }
            return;
        }
        if (auto row = overlayRowAt (e.position))
            if (auto* p = autoParamOf (*row))
                if (const int i = pointNear (*p, *row, e.position); i >= 0)
                {
                    autoDrag = {};
                    vs.edit.getUndoManager().beginNewTransaction ("Delete automation point");
                    p->getCurve().removePoint (i, &vs.edit.getUndoManager());
                    repaint();
                    return;
                }
        if (auto* ac = audioClipBandAt (e.position))
        {
            // double-click at the bottom of an audio clip: a warp marker here
            vs.edit.getUndoManager().beginNewTransaction ("Warp marker");
            const auto pos = ac->getPosition();
            const double w = vs.xToTime (e.x).inSeconds() - pos.getStart().inSeconds() + pos.getOffset().inSeconds();
            tonkori::tempo::addMarker (*ac, tonkori::tempo::sourceOfWarped (tonkori::tempo::markers (*ac), w), &vs.edit.getUndoManager());
            repaint();
            return;
        }
        auto hit = hitTest (e.position);
        if (hit.zone == Zone::video) { if (vs.video.spot) vs.video.spot(); return; }
        if (! hit.clip) return;

        if (hit.zone == Zone::xfade && vs.onOpenCrossfade)
        {
            auto* a = dynamic_cast<te::AudioClipBase*> (hit.clip);
            auto* b = dynamic_cast<te::AudioClipBase*> (hit.other);
            if (a && b)
            {
                if (a->getPosition().getStart() > b->getPosition().getStart()) std::swap (a, b);
                vs.onOpenCrossfade (*a, *b);
            }
            return;
        }

        if (auto* mc = dynamic_cast<te::MidiClip*> (hit.clip); mc != nullptr && vs.openMidiEditor)
        {
            // several MIDI clips selected, this one among them: they open together (Live's multi-clip editing)
            if (vs.selection.isSelected (mc) && vs.selection.getSelectedObjects().getItemsOfType<te::MidiClip>().size() > 1 && vs.runCommand)
                vs.runCommand ("Open Piano Roll");
            else vs.openMidiEditor (*mc, 0);
            return;
        }

        if (tonkori::takes::isTake (*hit.clip))
        {
            vs.edit.getUndoManager().beginNewTransaction ("Comp take");
            tonkori::takes::promote (*hit.clip, hit.clip->getPosition().time);
            vs.changed();
            return;
        }

        if ((hit.zone == Zone::fadeIn || hit.zone == Zone::fadeOut) && owner.onOpenFadeEditor)
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (hit.clip))
            {
                owner.onOpenFadeEditor (*ac, hit.zone == Zone::fadeIn, localAreaToGlobal (clipRect (*hit.clip, lanes()[(size_t) laneIndexOfClip (hit.clip)]).toNearestInt()));
                return;
            }

        if (vs.mode == EditMode::spot && owner.onSpotClip) { owner.onSpotClip (*hit.clip); return; }

        // Pro Tools selector double-click: select the clip's time range; and an audio clip (a piece of a split
        // one too) opens its own gain and warp in the Inspector
        vs.timeSelection = hit.clip->getPosition().time;
        vs.rangeTracks = { hit.clip->getTrack()->itemID };
        vs.changed();
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (hit.clip); ac != nullptr && vs.showClipInInspector) vs.showClipInInspector (*ac);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown() || e.mods.isAltDown() || e.mods.isCtrlDown())
        {
            vs.setZoom (vs.pixelsPerSecond * std::pow (1.0025, (w.deltaY != 0 ? w.deltaY : w.deltaX) * 600.0), e.x);
            return;
        }

        const float dx = e.mods.isShiftDown() ? w.deltaY : w.deltaX;
        const float dy = e.mods.isShiftDown() ? 0.0f : w.deltaY;

        if (dx != 0.0f)
        {
            vs.viewStart = juce::jmax (0.0, vs.viewStart - wheelPixels (dx, w, 400.0) / vs.pixelsPerSecond);
            vs.userMovedView();
            vs.changed();
        }
        if (dy != 0.0f)
            if (const int by = wheelRows.take (wheelPixels (dy, w, 300.0)); by != 0)
            {
                vs.scrollY = juce::jlimit (0, juce::jmax (0, totalHeight() - getHeight() + 60), vs.scrollY - by);
                vs.changed();
            }
    }

    void mouseMagnify (const juce::MouseEvent& e, float scale) override { vs.setZoom (vs.pixelsPerSecond * scale, e.x); }

    int totalHeight() const
    {
        int h = videoHeight (vs);
        for (auto& r : layoutRows (vs)) h += r.h;
        return h;
    }

    /** Where a value at a time sits on a parameter's automation lane, on screen (nothing when the lane is not shown). */
    std::optional<juce::Point<int>> screenPointOf (te::AutomatableParameter& p, te::TimePosition t, float value) const
    {
        for (auto& r : lanes())
            if (r.lane <= 0 && autoParamOf (r) == &p)             // its own lane, or (folded) over the track's clips
                return localPointToGlobal (juce::Point<float> (vs.timeToX (t), autoY (p, r, value)).roundToInt());
        return {};
    }

    /** Where a value at a time sits on a clip's envelope, on screen (for the robot). */
    std::optional<juce::Point<int>> screenPointOfClipEnvelope (te::Clip& c, te::TimePosition t, float value) const
    {
        auto prm = tonkori::clipenv::shownParam (c);
        auto ls = lanes();
        const int li = laneIndexOfClip (&c);
        if (prm == nullptr || li < 0) return {};
        const auto area = waveArea (clipRect (c, ls[(size_t) li]));
        return localPointToGlobal (juce::Point<float> (vs.timeToX (t), envY (*prm, value, area)).roundToInt());
    }

    juce::Rectangle<int> screenBoundsOf (te::Clip& c) const
    {
        auto ls = lanes();
        const int li = laneIndexOfClip (&c);
        if (li < 0) return {};
        return localAreaToGlobal (clipRect (c, ls[(size_t) li]).toNearestInt());
    }

private:
    ViewState& vs;
public:
    LayerLanes layers { vs, *this };                                 // (after the view it looks at: members are made in this order)

private:
    ArrangeView& owner;
    tonkori::ui::spectral::Inks regionInks;
    std::map<te::EditItemID, std::pair<std::shared_ptr<tonkori::ui::spectral::Analysis>, double>> lastColours;                // a stretched clip's, and how long the file they are of is
    std::map<te::EditItemID, tonkori::ui::thumbhold::Holder<te::SmartThumbnail>> thumbs;      // the last ready waveform held through a trim (ThumbHold.h)

    enum class Zone { none, body, range, trimStart, trimEnd, fadeIn, fadeOut, split, gainLine, gainPoint, xfade, video, envLine, envPoint };
    struct Hit { te::Clip* clip = nullptr; Zone zone = Zone::none; int point = -1; int row = -1; te::Clip* other = nullptr; };
    Hit hover;

    enum class DragType { none, move, trimStart, trimEnd, tceStart, tceEnd, fade, fadeShape, range, swipe, gainPoint, gainAll, video, envPoint, scrub };
    struct Moving { te::EditItemID id; te::ClipPosition pos; int lane; };
    struct DragState
    {
        DragType type = DragType::none;
        te::Clip* clip = nullptr;
        te::AudioClipBase* audioClip = nullptr;
        te::Selectable::WeakRef clipRef;        // turns null if the clip is deleted mid-drag (Delete, Undo)
        juce::Point<float> downPos;
        te::TimePosition downTime, rangeAnchor;
        te::TimePosition edgeFrom;              // where the edge being dragged was
        int downLane = 0, laneDelta = 0;
        bool shown = false;                     // the clips on the move have been drawn where they go
        bool hasMoved = false, copy = false, fadeIn = true, clickedSelected = false;
        te::ClipPosition original;
        FadeSpec startSpec;
        te::TimeDuration moveDelta, shownDelta;    // where the clips land, and where they are shown on the way there
        Magnet magnet;
        std::vector<Moving> moving;
        std::vector<std::pair<te::EditItemID, te::TimePosition>> following;
        double originalRatio = 1.0;
        int swipeRow = -1, gainIndex = -1;
        te::TimeRange swipeRange;
        std::vector<tonkori::gainline::Point> gainStart;
        double videoStart = 0;
        int envIndex = -1;                         // the clip envelope's point being dragged
        std::vector<tonkori::multiedit::Original> multi;   // a trim or fade on several selected clips at once (as in Live)
    } drag;

    juce::Array<te::Clip*> selectedClips() const
    {
        juce::Array<te::Clip*> r;
        for (auto* c : vs.selection.getItemsOfType<te::Clip>()) r.add (c);
        return r;
    }

    bool isDragged (te::Clip* c) const
    {
        for (auto& m : drag.moving) if (m.id == c->itemID) return true;
        return false;
    }

    int laneIndexOfClip (te::Clip* c) const
    {
        auto ls = lanes();
        const int lane = tonkori::takes::laneOf (*c);
        for (int i = 0; i < (int) ls.size(); ++i)
            if (c->getTrack() == ls[(size_t) i].track && ls[(size_t) i].lane == lane) return i;
        return -1;
    }

    //==============================================================================
    Hit hitTest (juce::Point<float> p) const
    {
        Hit h;
        if (vs.video.present && p.y < videoHeight (vs))
        {
            const float x1 = vs.timeToX (te::TimePosition::fromSeconds (vs.video.start));
            const float x2 = vs.timeToX (te::TimePosition::fromSeconds (vs.video.start + vs.video.length));
            if (p.x >= x1 && p.x <= x2) h.zone = Zone::video;
            return h;
        }

        auto ls = lanes();
        for (int ri = 0; ri < (int) ls.size(); ++ri)
        {
            auto& l = ls[(size_t) ri];
            if (p.y < l.y || p.y >= l.y + l.h) continue;
            h.row = ri;

            auto inRow = clipsIn (l);
            // later clips draw on top: test from the top down
            for (int ci = inRow.size(); --ci >= 0;)
            {
                auto* c = inRow[ci];
                auto r = clipRect (*c, l);
                if (! r.contains (p)) continue;
                h.clip = c;

                if (l.lane > 0) { h.zone = vs.tool == Tool::grab ? Zone::body : Zone::range; return h; }   // take lanes: swipe to comp

                switch (vs.tool)
                {
                    case Tool::range: h.zone = Zone::range; return h;
                    case Tool::grab:  h.zone = Zone::body; return h;
                    case Tool::split: h.zone = Zone::split; return h;
                    case Tool::trim:  h.zone = p.x < r.getCentreX() ? Zone::trimStart : Zone::trimEnd; return h;
                    case Tool::fade:  h.zone = p.x < r.getCentreX() ? Zone::fadeIn : Zone::fadeOut; return h;
                    case Tool::smart: case Tool::scrub: break;
                }

                // Overlap with a neighbour: crossfade zone (double-click opens the crossfade editor).
                for (auto* o : inRow)
                    if (o != c && clipRect (*o, l).contains (p) && dynamic_cast<te::AudioClipBase*> (o) && dynamic_cast<te::AudioClipBase*> (c)
                        && p.y > r.getY() + r.getHeight() * 0.55f)
                    { h.zone = Zone::xfade; h.other = o; return h; }

                // Fade corners: header strip plus the top third of the waveform, near either edge.
                const float header = r.getHeight() > 34 ? 15.0f : 0.0f;
                const float topZone = header + juce::jmax (8.0f, (r.getHeight() - header) * 0.35f);
                auto* ac = dynamic_cast<te::AudioClipBase*> (c);
                if (ac != nullptr && p.y < r.getY() + topZone)
                {
                    const float fi = r.getX() + vs.durationToWidth (ac->getFadeIn());
                    const float fo = r.getRight() - vs.durationToWidth (ac->getFadeOut());
                    if (p.x < juce::jmax (r.getX() + 18.0f, fi + 6.0f) && p.x < r.getCentreX()) { h.zone = Zone::fadeIn; return h; }
                    if (p.x > juce::jmin (r.getRight() - 18.0f, fo - 6.0f) && p.x >= r.getCentreX()) { h.zone = Zone::fadeOut; return h; }
                }

                const float edge = juce::jmin (7.0f, r.getWidth() * 0.2f);
                if (p.x < r.getX() + edge)     { h.zone = Zone::trimStart; return h; }
                if (p.x > r.getRight() - edge) { h.zone = Zone::trimEnd; return h; }

                // The clip envelope drawn on the clip (Clip > Clip envelope): its points first, then its line.
                if (auto prm = tonkori::clipenv::shownParam (*c))
                {
                    const auto area = waveArea (r);
                    auto env = tonkori::clipenv::shown (*c);                  // none yet: the line is the parameter's own value
                    if (env != nullptr)
                    {
                        auto& curve = tonkori::clipenv::curveOf (*env);
                        for (int i = 0; i < curve.getNumPoints(); ++i)
                        {
                            const float px = vs.timeToX (tonkori::clipenv::timelineTime (*c, curve.getPointPosition (i)));
                            const float py = envY (*prm, curve.getPointValue (i), area);
                            if (std::abs (p.x - px) <= 5.0f && std::abs (p.y - py) <= 5.0f) { h.zone = Zone::envPoint; h.point = i; return h; }
                        }
                    }
                    const float v = env != nullptr ? tonkori::clipenv::valueAt (*c, *env, *prm, vs.xToTime (p.x)) : prm->getCurrentBaseValue();
                    if (std::abs (p.y - envY (*prm, v, area)) <= 4.0f) { h.zone = Zone::envLine; return h; }
                }

                // Gain line (when shown): points first, then the line itself.
                if (ac != nullptr && tonkori::gainline::isShown (vs.edit))
                {
                    const auto wave = waveArea (r);
                    const auto pts = tonkori::gainline::getPoints (*c);
                    for (int i = 0; i < (int) pts.size(); ++i)
                    {
                        const float px = vs.timeToX (tonkori::gainline::timelineTime (*c, pts[(size_t) i].t));
                        const float py = gainToY (pts[(size_t) i].db, wave);
                        if (std::abs (p.x - px) <= 5.0f && std::abs (p.y - py) <= 5.0f) { h.zone = Zone::gainPoint; h.point = i; return h; }
                    }
                    const double db = tonkori::gainline::dbAt (pts, tonkori::gainline::contentTime (*c, vs.xToTime (p.x)));
                    if (std::abs (p.y - gainToY (db, wave)) <= 4.0f) { h.zone = Zone::gainLine; return h; }
                }

                h.zone = p.y < r.getCentreY() ? Zone::range : Zone::body;
                return h;
            }
        }
        return h;
    }

    //==============================================================================
    void captureTrackClips (te::Clip* c)
    {
        drag.following.clear();
        if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack()))
            for (auto* o : ct->getClips())
                if (o != c && o->getPosition().getStart() >= c->getPosition().getEnd() - te::TimeDuration::fromSeconds (1e-6))
                    drag.following.push_back ({ o->itemID, o->getPosition().getStart() });
    }

    void rippleFollowing (te::TimeDuration delta)
    {
        for (auto& [id, start] : drag.following)
            if (auto* o = te::findClipForID (vs.edit, id))
                o->setStart (start + delta, false, true);
    }

    /** layer: Command held at the drop (the dropped clips go onto a new take lane where they overlap). */
    void commitMove (bool layer = false)
    {
        auto ls = lanes();
        if (ls.empty() || drag.moving.empty()) return;

        auto& um = vs.edit.getUndoManager();
        um.beginNewTransaction (drag.copy ? "Copy clips" : "Move clips");

        // Shuffle: single clip within its track reorders, closing and opening gaps (Pro Tools).
        if (vs.mode == EditMode::shuffle && drag.moving.size() == 1 && drag.laneDelta == 0 && ! drag.copy)
        {
            auto* c = te::findClipForID (vs.edit, drag.moving[0].id);
            auto* ct = c ? dynamic_cast<te::ClipTrack*> (c->getTrack()) : nullptr;
            if (c && ct)
            {
                const auto len = c->getPosition().getLength();
                const auto oldStart = c->getPosition().getStart();
                auto target = oldStart + drag.moveDelta;

                for (auto* o : ct->getClips())                                  // close the gap
                    if (o != c && o->getPosition().getStart() >= oldStart)
                        o->setStart (o->getPosition().getStart() - len, false, true);
                if (target > oldStart) target = target - len;
                if (target < 0_tp) target = 0_tp;
                for (auto* o : ct->getClips())                                  // open a gap at the target
                    if (o != c && o->getPosition().getStart() >= target)
                        o->setStart (o->getPosition().getStart() + len, false, true);
                c->setStart (target, false, true);
                if (vs.mode == EditMode::spot && owner.onSpotClip) owner.onSpotClip (*c);
                return;
            }
        }

        te::SelectableList moved;
        juce::Array<te::Clip*> dropped;
        struct Carry { te::AudioTrack* from; te::Clip::Ptr clip; te::TimeRange range; te::TimeDuration by; };
        std::vector<Carry> carries;
        for (auto& m : drag.moving)
        {
            auto* c = te::findClipForID (vs.edit, m.id);
            if (! c) continue;

            te::Clip* target = c;
            if (drag.copy)
                if (auto n = te::duplicateClip (*c)) target = n.get();

            auto newStart = m.pos.getStart() + drag.moveDelta;
            if (newStart < 0_tp) newStart = 0_tp;
            if (auto* fromTrack = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                carries.push_back ({ fromTrack, target, m.pos.time, newStart - m.pos.getStart() });
            target->setStart (newStart, false, true);

            const int newLane = juce::jlimit (0, (int) ls.size() - 1, m.lane + drag.laneDelta);
            if (newLane != m.lane && m.lane >= 0)
            {
                auto& row = ls[(size_t) newLane];
                if (tonkori::groups::isGroup (*row.track)) continue;        // a group holds no clips: it stays where it was
                if (row.track != target->getTrack()) target->moveTo (*row.track);
                const int toLane = LayerLanes::isRow (row.lane) ? 0 : juce::jmax (0, row.lane);   // automation rows and layers: onto the main lane
                if (toLane != tonkori::takes::laneOf (*target)) tonkori::takes::setLane (*target, toLane);
            }
            moved.add (target);
            dropped.add (target);
        }
        if (drag.copy)      // copies of a clip group form a group of their own
        {
            juce::Array<te::Clip*> made;
            for (auto* c : moved.getItemsOfType<te::Clip>()) made.add (c);
            tonkori::clipgroups::regroup (made, &um);
        }

        // the automation under each clip goes with it (Edit > Automation Moves with Clips): every automated
        // parameter of the track it came from; to another track, its fader and pan
        if (tonkori::automation::followsClips())
            for (auto& cr : carries)
            {
                auto* toTrack = dynamic_cast<te::AudioTrack*> (cr.clip->getTrack());
                if (toTrack == nullptr) continue;
                if (toTrack == cr.from)
                {
                    for (auto* p : tonkori::automation::ownParams (*cr.from))
                        if (p->hasAutomationPoints()) tonkori::automation::carry (*p, *p, cr.range, cr.by, drag.copy, &um);
                }
                else
                {
                    using namespace tonkori::automation;
                    for (auto pair : { std::pair { volumeOf (*cr.from), volumeOf (*toTrack) }, std::pair { panOf (*cr.from), panOf (*toTrack) } })
                        if (pair.first != nullptr && pair.second != nullptr && pair.first->hasAutomationPoints())
                            carry (*pair.first, *pair.second, cr.range, cr.by, drag.copy, &um);
                }
            }

        // the dropped clips win over what they land on (or, with Shift and Cmd, go onto a take lane)
        namespace ow = tonkori::overwrite;
        const auto mode = layer ? ow::Drop::layer : ow::sessionDropMode (vs.edit);
        const int cut = ow::applyDrop (dropped, mode);
        tonkori::safety::note ((drag.copy ? "Copied " : "Moved ") + juce::String (dropped.size()) + " clip(s) by "
                               + juce::String (drag.moveDelta.inSeconds(), 3) + " s, " + juce::String (drag.laneDelta) + " lane(s)"
                               + (cut > 0 ? (mode == ow::Drop::layer ? ", layered on a take lane" : ", overwrote " + juce::String (cut) + " underneath") : juce::String()));
        vs.selection.select (moved);

        if (vs.mode == EditMode::spot && owner.onSpotClip && moved.size() == 1)
            if (auto* c = dynamic_cast<te::Clip*> (moved[0])) owner.onSpotClip (*c);
    }

    //==============================================================================
    /** A grid line's colour as View > Grid Lines sets it: brighter toward the text colour, dimmer toward the floor,
        then at the chosen opacity. Standard brightness at 100 % is the scheme's own line. */
    static juce::Colour gridColour (juce::Colour base)
    {
        const auto& look = colours::gridLook();
        auto c = look.brightness == 0 ? base.interpolatedWith (colours::lane, 0.5f)
               : look.brightness == 2 ? base.interpolatedWith (colours::text, 0.35f) : base;
        return c.withMultipliedAlpha (colours::gridOpacity (look.opacity));
    }

    void drawGrid (juce::Graphics& g)
    {
        auto& ts = vs.edit.tempoSequence;
        const auto t0 = vs.xToTime (0), t1 = vs.xToTime (getWidth());
        const int num = ts.getTimeSigAt (t0).numerator;
        const double gridBeats = vs.gridBeats (t0).inBeats();
        const float gridPx = vs.durationToWidth (ts.toTime (te::BeatPosition::fromBeats (gridBeats)) - te::TimePosition());
        const double step = gridPx >= 6.0f ? gridBeats : (vs.durationToWidth (ts.toTime (te::BeatPosition::fromBeats (1.0)) - te::TimePosition()) >= 6.0f ? 1.0 : (double) num);

        double b = std::floor (ts.toBeats (t0).inBeats() / step) * step;
        const double endBeat = ts.toBeats (t1).inBeats();
        int guard = 0;
        for (; b <= endBeat && guard < 4000; b += step, ++guard)
        {
            const float x = vs.timeToX (ts.toTime (te::BeatPosition::fromBeats (b)));
            const bool isBar = std::fmod (b + 1e-6, (double) num) < 1e-3;
            const bool isBeat = std::fmod (b + 1e-6, 1.0) < 1e-3;
            g.setColour (gridColour (isBar ? colours::lineStrong : (isBeat ? colours::line : colours::line.withAlpha (0.45f))));
            g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
        }
    }

    /** The waveform to draw and the clip position to map it with: while a stretched clip's proxy is remade (every
        step of a trim names a new one), the last ready waveform, drawn where it was (Build 71, item 6). */
    tonkori::ui::thumbhold::Pick<te::SmartThumbnail> thumbFor (te::AudioClipBase& c)
    {
        te::AudioFile af = c.getPlaybackFile();
        if (af.getFile() == juce::File()) af = te::AudioFile (vs.edit.engine, c.getOriginalFile());
        auto& holder = thumbs[c.itemID];
        holder.update (af.getFile(), c.getPosition(),
                       [this, &af] (const juce::File&) { return std::make_unique<te::SmartThumbnail> (vs.edit.engine, af, *this, &vs.edit); });
        return holder.pick();
    }

    void drawClip (juce::Graphics& g, te::Clip& c, juce::Rectangle<float> r, const Lane& lane, float alpha)
    {
        const bool selected = vs.selection.isSelected (&c);
        auto base = colourOf (*lane.track);
        auto* ac = dynamic_cast<te::AudioClipBase*> (&c);
        const bool isTake = lane.lane > 0;
        const bool muted = c.isMuted() && ! isTake;
        if (muted) base = base.withSaturation (0.0f).darker (0.3f);
        if (isTake) base = base.withMultipliedSaturation (0.55f);

        auto clipArea = r.withRight (juce::jmin (r.getRight(), (float) getWidth() - drawnAway + 4.0f)).withLeft (juce::jmax (r.getX(), -drawnAway - 4.0f));

        if (relief::on() && alpha > 0.9f)
        {
            // a clip lies on its lane: it leaves a short shadow under itself (a selected one is lifted)
            juce::Graphics::ScopedSaveState ss (g);
            g.excludeClipRegion (clipArea.toNearestInt());
            relief::contactShadow (g, clipArea, 3.0f, selected ? 4.0f : 2.0f);
        }
        g.setColour (base.withAlpha (0.28f * alpha));          // = colours::clipBody (base, lane) where the clip is opaque
        g.fillRoundedRectangle (clipArea, 3.0f);
        const auto whole = clipArea;

        const bool showHeader = r.getHeight() > 34;
        auto wave = r;
        if (showHeader)
        {
            auto header = clipArea.removeFromTop (15.0f);
            g.setColour (base.withAlpha ((selected ? 0.95f : 0.7f) * alpha));
            g.fillRoundedRectangle (header.withHeight (15.0f), 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.85f * alpha));
            g.setFont (font (11.0f, true));
            juce::String title = c.getName();
            if (muted) title = "(muted) " + title;
            if (ac && ac->getIsReversed()) title = juce::String::fromUTF8 ("\xe2\x97\x80 ") + title;       // ◀
            if (ac && ! fades::areFadesOn (*ac)) title += "   fades off";
            if (ac && tonkori::stretch::isStretched (*ac))
            {
                title += juce::String::fromUTF8 ("   \xe2\x86\x94 ") + juce::String (tonkori::stretch::getPercent (*ac), 1) + " %";      // ↔
                if (std::abs (ac->getPitchChange()) > 1e-4f)
                    title += "  " + juce::String (ac->getPitchChange() > 0 ? "+" : "") + juce::String (ac->getPitchChange(), 2) + " st";
            }
            if (c.state.hasProperty (tonkori::takes::fromLaneProp) && ! isTake)
                title += "   take " + c.state.getProperty (tonkori::takes::fromLaneProp).toString();
            if (tonkori::clipgroups::idOf (c).isNotEmpty()) title = juce::String::fromUTF8 ("\xe2\x96\xa3 ") + title;      // ▣ in a clip group
            const auto count = layerCountArea (c, r);
            g.drawText (title, header.reduced (5, 0).withTrimmedRight (count.isEmpty() ? 0.0f : 26.0f).toNearestInt(), juce::Justification::centredLeft, true);
            if (! count.isEmpty())
            {
                // how many layers it has: lit when any of them is not as it was
                const bool lit = tonkori::layers::layersIn (vs.edit, tonkori::layers::listOf (c)).changed();
                g.setColour (juce::Colours::black.withAlpha ((lit ? 0.8f : 0.22f) * alpha));
                g.fillRoundedRectangle (count, 3.0f);
                g.setColour ((lit ? base.brighter (0.9f) : juce::Colours::black.withAlpha (0.8f)).withMultipliedAlpha (alpha));
                g.drawText (juce::String (tonkori::layers::listOf (c).getNumChildren()), count, juce::Justification::centred, false);
            }
            wave = r.withTrimmedTop (15.0f);
        }

        if (ac != nullptr && wave.getWidth() > 1 && wave.getHeight() > 4)
            drawWaveform (g, *ac, wave, base, alpha);

        // its layers are looked for: how far that is, along its lower edge
        if (const double p = vs.layersLooking ? vs.layersLooking (c.itemID) : -1.0; p >= 0.0 && ! isTake)
        {
            const auto line = whole.withTop (whole.getBottom() - 3.0f);
            g.setColour (colours::bg.withAlpha (0.6f)); g.fillRect (line);
            g.setColour (colours::accent); g.fillRect (line.withWidth (juce::jmax (2.0f, (float) p * line.getWidth())));
            if (wave.getHeight() > 30.0f && whole.getWidth() > 130.0f)
            {
                g.setFont (font (10.5f));
                g.drawText ("Finding layers " + juce::String (juce::roundToInt (100.0 * p)) + " %", whole.reduced (6.0f, 4.0f), juce::Justification::bottomLeft, false);
            }
        }

        if (ac != nullptr)
        {
            const auto wm = tonkori::tempo::markers (*ac);
            const auto pos = ac->getPosition();
            for (int i = 0; i < (int) wm.size(); ++i)
            {
                const float x = vs.timeToX (te::TimePosition::fromSeconds (pos.getStart().inSeconds() + wm[(size_t) i].target - pos.getOffset().inSeconds()));
                if (x < r.getX() - 1 || x > r.getRight() + 1) continue;
                const bool moved = std::abs (wm[(size_t) i].target - wm[(size_t) i].source) > 1e-6;
                g.setColour (colours::warn.withAlpha (moved ? 0.95f : 0.55f));
                g.fillRect (x - 0.5f, r.getY() + 14.0f, 1.2f, r.getHeight() - 14.0f);
                juce::Path tri;
                tri.addTriangle (x - 5.0f, r.getBottom(), x + 5.0f, r.getBottom(), x, r.getBottom() - 8.0f);
                g.fillPath (tri);
            }
        }

        if (auto* mc = dynamic_cast<te::MidiClip*> (&c); mc != nullptr && wave.getHeight() > 4)
            drawMidiNotes (g, *mc, wave, base, alpha);

        if (ac != nullptr)
            drawFades (g, *ac, wave, alpha);

        if (ac != nullptr && ! isTake && tonkori::gainline::isShown (vs.edit))
            drawGainLine (g, c, wave, alpha);

        if (! isTake) drawClipEnvelope (g, c, wave, alpha);
        if (ac != nullptr && ! isTake) tonkori::speech::drawWords (g, vs.edit, *ac, wave, [this] (double s) { return vs.timeToX (te::TimePosition::fromSeconds (s)); }, alpha);

        g.setColour (selected ? colours::text : base.withAlpha (0.8f * alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, selected ? 1.6f : 1.0f);
        if (relief::on() && alpha > 0.9f && whole.getWidth() > 8.0f)
        {
            g.setColour (relief::lit (colours::lightTheme ? 0.7f : 2.2f));          // its upper edge catches the light
            g.fillRect (whole.getX() + 2.5f, whole.getY() + 1.0f, whole.getWidth() - 5.0f, 1.0f);
            g.setColour (relief::shade (0.5f));
            g.fillRect (whole.getX() + 2.5f, whole.getBottom() - 2.0f, whole.getWidth() - 5.0f, 1.0f);
        }

        // Hover affordances (Smart Tool)
        if (hover.clip == &c && ac != nullptr)
        {
            g.setColour (colours::text.withAlpha (0.9f));
            if (hover.zone == Zone::fadeIn)  g.fillRect (r.getX() + vs.durationToWidth (ac->getFadeIn()) - 3.0f, wave.getY(), 6.0f, 6.0f);
            if (hover.zone == Zone::fadeOut) g.fillRect (r.getRight() - vs.durationToWidth (ac->getFadeOut()) - 3.0f, wave.getY(), 6.0f, 6.0f);
            if (hover.zone == Zone::trimStart) g.fillRect (r.getX(), r.getY(), 3.0f, r.getHeight());
            if (hover.zone == Zone::trimEnd)   g.fillRect (r.getRight() - 3.0f, r.getY(), 3.0f, r.getHeight());
        }
    }

    /** A group track's row: its tracks' clips in outline, one thin strip per track (Live's group summary),
        so a folded group still shows where things play. */
    void drawGroupSummary (juce::Graphics& g, const Row& l)
    {
        auto members = tonkori::groups::membersOf (*l.track);
        juce::Array<te::AudioTrack*> withClips;
        for (auto* m : members) if (! tonkori::groups::isGroup (*m) && ! m->getClips().isEmpty()) withClips.add (m);
        auto area = juce::Rectangle<float> (0.0f, (float) l.y + 4.0f, (float) getWidth(), (float) l.h - 8.0f);
        if (withClips.isEmpty())
        {
            g.setColour (colours::textFaint);
            g.setFont (font (11.0f));
            g.drawText (members.isEmpty() ? "An empty group: drag tracks in under it" : "No clips in this group yet", area.reduced (12.0f, 0.0f), juce::Justification::centredLeft);
            return;
        }
        const float strip = juce::jlimit (2.0f, 10.0f, area.getHeight() / (float) withClips.size());
        const float top = area.getCentreY() - strip * (float) withClips.size() * 0.5f;
        for (int i = 0; i < withClips.size(); ++i)
        {
            auto* m = withClips[i];
            const auto col = colourOf (*m);
            for (auto* c : m->getClips())
            {
                if (tonkori::takes::laneOf (*c) != 0) continue;
                const auto pos = c->getPosition();
                const float x1 = vs.timeToX (pos.getStart()), x2 = vs.timeToX (pos.getEnd());
                if (x2 < 0 || x1 > getWidth()) continue;
                const juce::Rectangle<float> r (x1, top + (float) i * strip, juce::jmax (1.0f, x2 - x1), juce::jmax (1.5f, strip - 1.0f));
                g.setColour (col.withAlpha (c->isMuted() ? 0.25f : 0.8f));
                g.fillRoundedRectangle (r, juce::jmin (2.0f, r.getHeight() * 0.5f));
            }
        }
    }

    /** A MIDI clip's notes, as a small piano roll fitted to the clip's pitch range. */
    void drawMidiNotes (juce::Graphics& g, te::MidiClip& mc, juce::Rectangle<float> area, juce::Colour base, float alpha)
    {
        auto& seq = mc.isLooping() ? mc.getSequenceLooped() : mc.getSequence();          // a clip that repeats: every time round
        const auto& notes = seq.getNotes();
        if (notes.isEmpty()) return;
        int lo = 127, hi = 0;
        for (auto* n : notes) { lo = juce::jmin (lo, n->getNoteNumber()); hi = juce::jmax (hi, n->getNoteNumber()); }
        lo -= 1; hi += 1;
        // a short phrase gets rows tall enough to read; a wide range packs down, never below 2 px
        const float rowH = juce::jlimit (2.0f, 9.0f, (area.getHeight() - 4.0f) / (float) (hi - lo + 1));
        const float top = area.getCentreY() - rowH * (float) (hi - lo + 1) * 0.5f;
        const auto& tempo = mc.edit.tempoSequence;
        const auto startBeat = tempo.toBeats (mc.getPosition().getStartOfSource());
        // the notes are ink on the clip's tint: dark on a light floor, light on a dark one (6:1; the softest note 3:1 or more)
        const auto edge = colours::midiNoteColour (base, colours::lane, 1.0f).darker (colours::lightTheme ? 0.6f : 0.9f);
        g.saveState();
        g.reduceClipRegion (area.toNearestInt());
        for (auto* n : notes)
        {
            const auto t0 = tempo.toTime (startBeat + te::toDuration (n->getStartBeat()));
            const auto t1 = tempo.toTime (startBeat + te::toDuration (n->getEndBeat()));
            const float x0 = vs.timeToX (t0), x1 = juce::jmax (x0 + 2.0f, vs.timeToX (t1));
            if (x1 < area.getX() || x0 > area.getRight()) continue;
            const float y = top + (float) (hi - n->getNoteNumber()) * rowH;
            const juce::Rectangle<float> box (x0, y, x1 - x0, juce::jmax (2.0f, rowH - (rowH > 4.0f ? 1.0f : 0.0f)));
            // velocity shows as weight (soft notes lighter), never so light that the note fades into the clip
            g.setColour (colours::midiNoteColour (base, colours::lane, (float) n->getVelocity() / 127.0f).withMultipliedAlpha (alpha));
            g.fillRect (box);
            if (box.getHeight() >= 4.0f && box.getWidth() >= 4.0f)
            {
                g.setColour (edge.withMultipliedAlpha (alpha));
                g.drawRect (box, 1.0f);
            }
        }
        if (mc.isLooping())
        {
            // a notch at the top and the foot wherever it begins again
            const double each = mc.getLoopLengthBeats().inBeats(), from = startBeat.inBeats();
            g.setColour (colours::text.withAlpha (0.55f * alpha));
            for (double b = from + each; b < tempo.toBeats (mc.getPosition().getEnd()).inBeats() - 1.0e-6 && each * 4.0 > 0.0; b += each)
            {
                const float x = vs.timeToX (tempo.toTime (te::BeatPosition::fromBeats (b)));
                if (x < area.getX() || x > area.getRight()) continue;
                g.fillRect (x - 0.5f, area.getY(), 1.0f, 5.0f);
                g.fillRect (x - 0.5f, area.getBottom() - 5.0f, 1.0f, 5.0f);
            }
        }
        g.restoreState();
    }

    void drawWaveform (juce::Graphics& g, te::AudioClipBase& c, juce::Rectangle<float> area, juce::Colour base, float alpha)
    {
        const auto picked = thumbFor (c);
        auto* thumb = picked.thumb;
        if (thumb == nullptr) return;

        const int left = (int) std::floor (juce::jmax (-drawnAway, area.getX())), right = (int) std::ceil (juce::jmin ((float) getWidth() - drawnAway, area.getRight()));
        if (right <= left) return;

        const auto pos = picked.position;          // the clip's position, or, for a held waveform, the one it was made for
        const auto t1 = vs.xToTime (left), t2 = vs.xToTime (right);
        te::TimeRange sourceRange;

        if (c.usesTimeStretchedProxy() || c.getIsReversed())
            sourceRange = { te::TimePosition() + (t1 - pos.getStart()), te::TimePosition() + (t2 - pos.getStart()) };
        else
        {
            const double speed = c.getSpeedRatio();
            sourceRange = { te::TimePosition::fromSeconds ((t1 - pos.getStart() + pos.getOffset()).inSeconds() * speed),
                            te::TimePosition::fromSeconds ((t2 - pos.getStart() + pos.getOffset()).inSeconds() * speed) };
        }

        const float gain = c.getGain();
        const auto shown = channelsShown (c, thumb->getNumChannels());
        auto rect = juce::Rectangle<int> (left, (int) area.getY() + 1, right - left, (int) area.getHeight() - 2);
        g.setColour (base.brighter (0.35f).withAlpha (0.92f * alpha));

        // Frequency colours: narrow strips, each in the colour of the audio under it. A stretched or a reversed clip is drawn from the
        // file made for it, and coloured from that one too (until 30 Dec such clips stayed in the track's colour); while a new one is
        // looked at, the colours of the last are drawn at their places in it.
        if (vs.waveMode != spectral::Mode::trackColour && vs.spectralCache != nullptr)
        {
            const bool made = c.usesTimeStretchedProxy() || c.getIsReversed();
            // (the made file is asked for once it is whole. Asked for while it was being written there was nothing yet, and with no reason
            // to draw the clip again its colours never came)
            auto an = ! made || thumb->isFullyLoaded() ? vs.spectralCache->get (made ? picked.file : c.getOriginalFile(), made) : nullptr;
            double asLast = 1.0;
            if (made)
            {
                auto& last = lastColours[c.itemID];
                const double length = thumb->getTotalLength();
                if (an != nullptr && an->complete) last = { an, length };
                else if (last.first != nullptr && length > 0.0) { an = last.first; asLast = last.second / length; }
            }
            else lastColours.erase (c.itemID);

            if (an != nullptr && an->complete)
            {
                // (each region's colour as it reads on this clip's own ground: on a pale one, darker)
                const auto& inks = regionInks.on (colours::lane.overlaidWith (base.withAlpha (0.28f)), 2.2f);
                auto inkOf = [&] (const spectral::Segment& s)
                {
                    return vs.waveMode == spectral::Mode::comparisonics && s.level >= 30 ? spectral::Inks::at (inks, spectral::spectralPosition (s)) : spectral::colourFor (s, vs.waveMode);
                };
                const int strip = 3;
                const auto srcLen = sourceRange.getLength().inSeconds();
                for (int x = rect.getX(); x < rect.getRight(); x += strip)
                {
                    const int w = juce::jmin (strip, rect.getRight() - x);
                    const double u0 = (double) (x - rect.getX()) / rect.getWidth(), u1 = (double) (x + w - rect.getX()) / rect.getWidth();
                    const auto s0 = sourceRange.getStart().inSeconds() + u0 * srcLen, s1 = sourceRange.getStart().inSeconds() + u1 * srcLen;
                    const auto* seg = an->at (0.5 * (s0 + s1) * asLast);
                    g.setColour ((seg ? inkOf (*seg) : base.brighter (0.35f)).withAlpha (0.95f * alpha));
                    const te::TimeRange sub { te::TimePosition::fromSeconds (s0), te::TimePosition::fromSeconds (s1) };
                    auto col = juce::Rectangle<int> (x, rect.getY(), w, rect.getHeight());
                    drawChannels (g, *thumb, shown, col, sub, gain);
                }
                return;
            }
        }

        drawChannels (g, *thumb, shown, rect, sourceRange, gain);
    }

    /** The file's channels a clip plays: all of them, or those chosen for it. */
    static std::vector<int> channelsShown (te::AudioClipBase& c, int inPicture)
    {
        std::vector<int> r;
        for (auto& ch : c.getActiveChannelConfiguration())
            if (ch.indexInDevice >= 0 && ch.indexInDevice < inPicture) r.push_back (ch.indexInDevice);
        if (r.empty()) r.push_back (0);
        return r;
    }

    /** Each channel on a row of its own, first at the top (a six-channel clip looked like a stereo one: its first two
        were drawn and the rest nowhere). Too low for that, a stereo clip shows its left and any more lie over each other. */
    template<typename Thumb> static void drawChannels (juce::Graphics& g, Thumb& thumb, const std::vector<int>& shown, juce::Rectangle<int> area, te::TimeRange range, float gain)
    {
        const int n = (int) shown.size();
        if (n == 1 || (n == 2 && area.getHeight() <= 30)) { thumb.drawChannel (g, area, range, shown.front(), gain); return; }
        if (n > 2 && area.getHeight() < 8 * n) { for (int ch : shown) thumb.drawChannel (g, area, range, ch, gain); return; }
        const int top = area.getY(), h = area.getHeight();
        for (int i = 0; i < n; ++i)
            thumb.drawChannel (g, area.withTop (top + h * i / n).withBottom (top + h * (i + 1) / n), range, shown[(size_t) i], gain);
    }

    void drawFades (juce::Graphics& g, te::AudioClipBase& c, juce::Rectangle<float> area, float alpha)
    {
        const bool on = fades::areFadesOn (c);
        const auto ovIn = fades::resolve (c, true), ovOut = fades::resolve (c, false);

        auto drawSide = [&] (bool isIn, te::TimeDuration len, const FadeSpec& spec, bool audible, bool isAuto)
        {
            const float w = vs.durationToWidth (len);
            if (w < 1.0f) return;

            juce::Path curve, shade;
            const float x0 = isIn ? area.getX() : area.getRight() - w;
            const int n = juce::jlimit (4, 400, (int) w);

            shade.startNewSubPath (x0, area.getY());
            for (int i = 0; i <= n; ++i)
            {
                const double u = (double) i / n;
                const double gain = spec.gainAt (isIn ? u : 1.0 - u);
                const float x = x0 + (float) u * w;
                const float y = area.getBottom() - (float) gain * area.getHeight();
                if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
                shade.lineTo (x, y);
            }
            shade.lineTo (x0 + w, area.getY());
            shade.closeSubPath();

            if (audible)
            {
                g.setColour (juce::Colours::black.withAlpha (0.38f * alpha));
                g.fillPath (shade);
                g.setColour ((isAuto ? colours::textDim : colours::text).withAlpha (0.9f * alpha));
                g.strokePath (curve, juce::PathStrokeType (1.4f));
            }
            else
            {
                const float dashes[] = { 3.0f, 3.0f };
                juce::Path d;
                juce::PathStrokeType (1.0f).createDashedStroke (d, curve, dashes, 2);
                g.setColour (colours::textDim.withAlpha (0.7f * alpha));
                g.fillPath (d);
            }
        };

        const bool hasIn = c.getFadeIn() > 0_td, hasOut = c.getFadeOut() > 0_td;
        const auto specIn = fades::getSpec (c, true), specOut = fades::getSpec (c, false);

        if (ovIn.valid && ovIn.length > 0_td)
        {
            const bool isAuto = ! on || ovIn.length > c.getFadeIn();
            drawSide (true, ovIn.length, isAuto ? fades::getAutoFadeSpec (vs.edit) : specIn, true, isAuto);
        }
        else if (! ovIn.valid && hasIn) drawSide (true, c.getFadeIn(), specIn, true, false);
        if (! on && hasIn) drawSide (true, c.getFadeIn(), specIn, false, false);

        if (ovOut.valid && ovOut.length > 0_td)
        {
            const bool isAuto = ! on || ovOut.length > c.getFadeOut();
            drawSide (false, ovOut.length, isAuto ? fades::getAutoFadeSpec (vs.edit) : specOut, true, isAuto);
        }
        else if (! ovOut.valid && hasOut) drawSide (false, c.getFadeOut(), specOut, true, false);
        if (! on && hasOut) drawSide (false, c.getFadeOut(), specOut, false, false);
    }

    // A clip envelope's value on the clip: the parameter's range from the clip's foot to its top.
    static float envY (te::AutomatableParameter& p, float value, juce::Rectangle<float> area)
    {
        const auto range = p.getValueRange();
        const float n = range.getLength() > 0.0f ? (value - range.getStart()) / range.getLength() : 0.0f;
        return area.getBottom() - 3.0f - juce::jlimit (0.0f, 1.0f, n) * (area.getHeight() - 6.0f);
    }
    static float envValue (te::AutomatableParameter& p, float y, juce::Rectangle<float> area)
    {
        const auto range = p.getValueRange();
        const float n = juce::jlimit (0.0f, 1.0f, (area.getBottom() - 3.0f - y) / juce::jmax (1.0f, area.getHeight() - 6.0f));
        return range.getStart() + n * range.getLength();
    }

    /** The clip's own envelope (when one is shown on it): a line in the light of what is on, its points as small caps,
        the parameter's name at its start, and the value beside a point under the pointer. */
    void drawClipEnvelope (juce::Graphics& g, te::Clip& c, juce::Rectangle<float> wave, float alpha)
    {
        auto env = tonkori::clipenv::shown (c);
        auto prm = tonkori::clipenv::shownParam (c);
        if (prm == nullptr || wave.getHeight() < 12.0f) return;
        const auto colour = colours::accent.interpolatedWith (colours::warn, 0.35f);
        const float x0 = juce::jmax (0.0f, wave.getX()), x1 = juce::jmin ((float) getWidth(), wave.getRight());
        juce::Path p;
        for (float x = x0; x <= x1; x += 2.0f)
        {
            const float v = env != nullptr ? tonkori::clipenv::valueAt (c, *env, *prm, vs.xToTime (x)) : prm->getCurrentBaseValue();
            const float y = envY (*prm, v, wave);
            if (x == x0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        const bool hovered = hover.clip == &c && (hover.zone == Zone::envLine || hover.zone == Zone::envPoint);
        const int points = env != nullptr ? tonkori::clipenv::curveOf (*env).getNumPoints() : 0;
        g.setColour (colour.withAlpha ((points == 0 ? 0.5f : 0.95f) * alpha));
        g.strokePath (p, juce::PathStrokeType (hovered ? 2.0f : 1.5f));
        g.setFont (font (9.5f));
        g.setColour (colour.withAlpha (0.9f * alpha));
        const auto label = (prm->getPlugin() != nullptr && dynamic_cast<te::VolumeAndPanPlugin*> (prm->getPlugin()) == nullptr ? prm->getPlugin()->getName() + ": " : juce::String())
                           + prm->getParameterName();
        g.drawText (label, juce::Rectangle<float> (x0 + 4.0f, wave.getY() + 1.0f, juce::jmax (0.0f, x1 - x0 - 8.0f), 12.0f), juce::Justification::centredRight, true);
        if (env == nullptr) return;
        auto& curve = tonkori::clipenv::curveOf (*env);
        for (int i = 0; i < curve.getNumPoints(); ++i)
        {
            const float px = vs.timeToX (tonkori::clipenv::timelineTime (c, curve.getPointPosition (i)));
            if (px < wave.getX() - 4 || px > wave.getRight() + 4) continue;
            const float py = envY (*prm, curve.getPointValue (i), wave);
            const bool hot = (hover.clip == &c && hover.zone == Zone::envPoint && hover.point == i) || (drag.type == DragType::envPoint && drag.clip == &c && drag.envIndex == i);
            if (relief::on()) relief::knob (g, { px, py }, hot ? 4.5f : 3.6f, 0.0f);
            else { g.setColour (colour); g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f); }
            if (hot)
            {
                g.setColour (colours::text);
                g.drawText (prm->valueToString (curve.getPointValue (i)), (int) px + 7, (int) py - 15, 90, 12, juce::Justification::left);
            }
        }
    }

    void drawGainLine (juce::Graphics& g, te::Clip& c, juce::Rectangle<float> wave, float alpha)
    {
        const auto pts = tonkori::gainline::getPoints (c);
        const bool hovered = hover.clip == &c && (hover.zone == Zone::gainLine || hover.zone == Zone::gainPoint);
        if (pts.empty() && ! hovered && ! vs.selection.isSelected (&c)) return;

        juce::Path p;
        const float x0 = juce::jmax (0.0f, wave.getX()), x1 = juce::jmin ((float) getWidth(), wave.getRight());
        for (float x = x0; x <= x1; x += 2.0f)
        {
            const double db = tonkori::gainline::dbAt (pts, tonkori::gainline::contentTime (c, vs.xToTime (x)));
            const float y = gainToY (db, wave);
            if (x == x0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (colours::gain.withAlpha ((pts.empty() ? 0.45f : 0.95f) * alpha));
        g.strokePath (p, juce::PathStrokeType (hovered ? 2.0f : 1.4f));

        g.setFont (mono (9.5f));
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            const float px = vs.timeToX (tonkori::gainline::timelineTime (c, pts[(size_t) i].t));
            if (px < wave.getX() - 4 || px > wave.getRight() + 4) continue;
            const float py = gainToY (pts[(size_t) i].db, wave);
            const bool hot = hover.clip == &c && hover.zone == Zone::gainPoint && hover.point == i;
            g.setColour (colours::gain);
            g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
            if (hot || (drag.type == DragType::gainPoint && drag.clip == &c && drag.gainIndex == i))
            {
                g.setColour (colours::text);
                g.drawText (juce::String (pts[(size_t) i].db, 1) + " dB", (int) px + 6, (int) py - 14, 60, 12, juce::Justification::left);
            }
        }
    }

    void drawVideoRow (juce::Graphics& g)
    {
        if (! vs.video.present) return;
        const int h = videoHeight (vs);
        g.setColour (colours::panel.darker (0.15f));
        g.fillRect (0, 0, getWidth(), h);

        const float x1 = vs.timeToX (te::TimePosition::fromSeconds (vs.video.start));
        const float x2 = vs.timeToX (te::TimePosition::fromSeconds (vs.video.start + vs.video.length));
        juce::Rectangle<float> r (x1, 3.0f, juce::jmax (2.0f, x2 - x1), (float) h - 7.0f);
        g.setColour (juce::Colours::black);
        g.fillRect (r);

        // thumbnails at frame-aligned slots
        const float thumbH = r.getHeight() - 2.0f, thumbW = juce::jmax (24.0f, thumbH * (float) vs.video.aspect);
        const double secsPerThumb = thumbW / vs.pixelsPerSecond;
        if (vs.video.thumbAt && vs.video.fps > 0)
        {
            const double frameDur = 1.0 / vs.video.fps;
            const double step = juce::jmax (frameDur, std::ceil (secsPerThumb / frameDur) * frameDur);
            const double visStart = juce::jmax (0.0, vs.xToTime (0).inSeconds() - vs.video.start);
            for (double s0 = std::floor (visStart / step) * step; s0 < vs.video.length; s0 += step)
            {
                const float tx = vs.timeToX (te::TimePosition::fromSeconds (vs.video.start + s0));
                if (tx > getWidth()) break;
                auto img = vs.video.thumbAt (s0);
                juce::Rectangle<float> cell (tx, r.getY() + 1, thumbW, thumbH);
                if (img.isValid()) g.drawImage (img, cell.getIntersection (r), juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
                else { g.setColour (colours::bg); g.fillRect (cell.reduced (1).getIntersection (r)); }
            }
        }
        g.setColour (colours::playhead.withAlpha (0.8f));
        g.drawRect (r, 1.2f);
        g.setColour (colours::lineStrong);
        g.drawHorizontalLine (h - 1, 0.0f, (float) getWidth());
    }

    float drawnAway = 0.0f;                 // how far to the right of its own place a clip is being drawn (one on the move)

    /** Where a clip on the move is shown now. */
    juce::Rectangle<float> ghostRect (const Moving& m, const std::vector<Lane>& ls) const
    {
        const auto& l = ls[(size_t) juce::jlimit (0, (int) ls.size() - 1, m.lane + drag.laneDelta)];
        return { vs.timeToX (m.pos.getStart() + drag.shownDelta), (float) l.y + 2.0f, juce::jmax (1.0f, vs.durationToWidth (m.pos.getLength())), (float) l.h - 4.0f };
    }
    void repaintGhosts()
    {
        const auto ls = lanes();
        if (ls.empty()) return;
        if (drag.moving.size() > 60) { repaint(); return; }
        for (auto& m : drag.moving) repaint (ghostRect (m, ls).expanded (5.0f, 6.0f).getSmallestIntegerContainer().getIntersection (getLocalBounds()));
    }

    /** The clips on the move, whole: each with its waveform (or notes), fades and name, on the lane it would land on, with that
        lane's grid under it, so an attack can be set on a line by eye. */
    void drawMoveGhosts (juce::Graphics& g, const std::vector<Lane>& ls)
    {
        const float pixel = 1.0f / juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        for (auto& m : drag.moving)
        {
            auto* c = te::findClipForID (vs.edit, m.id);
            if (! c || ls.empty()) continue;
            const auto& l = ls[(size_t) juce::jlimit (0, (int) ls.size() - 1, m.lane + drag.laneDelta)];
            const auto to = ghostRect (m, ls);
            if (to.getRight() < 0.0f || to.getX() > (float) getWidth() || ! g.clipRegionIntersects (to.expanded (4.0f).getSmallestIntegerContainer())) continue;
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path shape;
                shape.addRoundedRectangle (to.withLeft (juce::jmax (-6.0f, to.getX())).withRight (juce::jmin ((float) getWidth() + 6.0f, to.getRight())), 3.0f);
                g.reduceClipRegion (shape);
                g.setColour (colours::lane.withAlpha (0.88f));             // what it passes over does not show through it
                g.fillAll();
                if (drag.moving.size() <= 24) drawGrid (g);
            }
            juce::Graphics::ScopedSaveState ss (g);
            const juce::ScopedValueSetter<float> away (drawnAway, std::round (vs.durationToWidth (drag.shownDelta) / pixel) * pixel);
            g.addTransform (juce::AffineTransform::translation (drawnAway, 0.0f));
            drawClip (g, *c, clipRect (*c, l), l, 0.98f);
            if (drag.copy)
            {
                g.setFont (font (10.0f, true));
                g.setColour (colours::text);
                g.drawText ("+", clipRect (*c, l).reduced (5.0f, 2.0f).toNearestInt(), juce::Justification::bottomLeft, false);
            }
        }
    }

    //==============================================================================
    // Automation lanes
    struct AutoDrag
    {
        te::AutomatableParameter::Ptr param;
        enum class Mode { point, curve, draw, segment } mode = Mode::point;
        int index = -1;
        float startCurve = 0;
        std::pair<float, float> startNorms;
        juce::Point<float> last;
        Row row;
        std::map<juce::int64, float> steps;          // the pencil on the grid: each cell's value (0..1)
    } autoDrag;
    int autoHover = -1, autoHoverSegment = -1;
    te::AutomatableParameter* autoHoverParam = nullptr;
    bool autoHoverOnClips = false;                 // the hover is on an envelope drawn over the clips

    /** The segment (from point index to the next) under a position, if the line is within a few pixels. */
    int segmentNear (te::AutomatableParameter& p, const Row& r, juce::Point<float> pos) const
    {
        auto& c = p.getCurve();
        const auto t = vs.xToTime (pos.x);
        const int i = c.indexBefore (t);
        if (i < 0 || i + 1 >= c.getNumPoints()) return -1;
        const float y = autoY (p, r, tonkori::automation::valueAt (p, t));
        return std::abs (y - pos.y) <= 5.0f ? i : -1;
    }

    struct WarpDrag { te::Clip::Ptr clip; int index = -1; } warpDrag;

    /** A warp marker's handle (bottom of an audio clip) under the mouse. */
    std::pair<te::AudioClipBase*, int> warpMarkerAt (juce::Point<float> p) const
    {
        for (auto& l : lanes())
        {
            if (l.lane < 0 || p.y < l.y || p.y >= l.y + l.h) continue;
            for (auto* c : clipsIn (l))
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    const auto r = clipRect (*c, l);
                    if (! r.contains (p) || p.y < r.getBottom() - 16.0f) continue;
                    const auto wm = tonkori::tempo::markers (*ac);
                    const auto pos = ac->getPosition();
                    for (int i = 0; i < (int) wm.size(); ++i)
                    {
                        const float x = vs.timeToX (te::TimePosition::fromSeconds (pos.getStart().inSeconds() + wm[(size_t) i].target - pos.getOffset().inSeconds()));
                        if (std::abs (p.x - x) <= 6.0f) return { ac, i };
                    }
                }
        }
        return { nullptr, -1 };
    }

    te::AudioClipBase* audioClipBandAt (juce::Point<float> p) const
    {
        for (auto& l : lanes())
        {
            if (l.lane < 0 || p.y < l.y || p.y >= l.y + l.h) continue;
            for (auto* c : clipsIn (l))
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    const auto r = clipRect (*c, l);
                    if (r.contains (p) && p.y >= r.getBottom() - 16.0f) return ac;
                }
        }
        return nullptr;
    }

    std::optional<Row> autoRowAt (int y) const
    {
        for (auto& r : lanes()) if (r.lane < 0 && y >= r.y && y < r.y + r.h) return r;
        return {};
    }

    static te::AutomatableParameter* autoParamOf (const Row& r)
    {
        auto l = tonkori::automation::lanes (*r.track);
        // the track's own row: with its lanes folded away, the first of them is drawn over the clips (Live's other view)
        if (r.lane == 0) return tonkori::automation::onClips() && tonkori::automation::folded (*r.track) && ! l.isEmpty() ? l[0] : nullptr;
        const int k = -1 - r.lane;
        return k >= 0 && k < l.size() ? l[k] : nullptr;
    }

    /** The track row under a position whose envelope (drawn over its clips) has a point or its line there:
        only then does the envelope take the mouse; everywhere else the clips keep it. */
    std::optional<Row> overlayRowAt (juce::Point<float> pos) const
    {
        for (auto& r : lanes())
            if (r.lane == 0 && pos.y >= (float) r.y && pos.y < (float) (r.y + r.h))
            {
                auto* p = autoParamOf (r);
                if (p == nullptr || p->getCurve().getNumPoints() == 0) return {};
                if (pointNear (*p, r, pos) >= 0) return r;
                // its line, the level stretches before the first point and after the last included (a press there adds a point)
                const float y = autoY (*p, r, tonkori::automation::valueAt (*p, vs.xToTime (pos.x)));
                if (std::abs (y - pos.y) <= 5.0f) return r;
                return {};
            }
        return {};
    }

    static juce::Rectangle<float> autoArea (const Row& r)
    {
        // over the clips (the track's own row) the envelope lives where the waveform is, below the clips' name band
        if (r.lane == 0 && r.h > 44) return { 0.0f, (float) r.y + 21.0f, 1e6f, (float) r.h - 27.0f };
        return { 0.0f, (float) r.y + 6.0f, 1e6f, (float) r.h - 12.0f };
    }
    static float autoY (te::AutomatableParameter& p, const Row& r, float value)
    {
        auto a = autoArea (r);
        return a.getBottom() - tonkori::automation::toNorm (p, value) * a.getHeight();
    }
    static float autoValueAt (te::AutomatableParameter& p, const Row& r, float y)
    {
        auto a = autoArea (r);
        return tonkori::automation::fromNorm (p, (a.getBottom() - y) / juce::jmax (1.0f, a.getHeight()));
    }

    int pointNear (te::AutomatableParameter& p, const Row& r, juce::Point<float> pos) const
    {
        auto& c = p.getCurve();
        int best = -1; float bd = 7.0f;
        for (int i = 0; i < c.getNumPoints(); ++i)
        {
            const float d = pos.getDistanceFrom ({ vs.timeToX (c.getPointTime (i)), autoY (p, r, c.getPointValue (i)) });
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }

    /** Where a parameter's reference levels sit on its lane (0 dB, -6, -12, -24 for a fader; quarters otherwise). */
    static std::vector<std::pair<float, juce::String>> laneScale (te::AutomatableParameter& p)
    {
        std::vector<std::pair<float, juce::String>> out;
        if (dynamic_cast<te::VolumeAndPanPlugin*> (p.getPlugin()) != nullptr && p.paramID == "volume")
        {
            for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f, 6.0f })
                out.push_back ({ tonkori::automation::toNorm (p, te::decibelsToVolumeFaderPosition (db)), db == 0.0f ? juce::String ("0") : (db > 0 ? "+" : "") + juce::String ((int) db) });
            return out;
        }
        for (float n : { 0.5f, 0.25f, 0.75f }) out.push_back ({ n, p.valueToString (tonkori::automation::fromNorm (p, n)).upToFirstOccurrenceOf (" ", false, false) });
        return out;
    }

    /** A folded track's first lane, drawn over its clips: the line with a dark edge so it reads on any waveform,
        its points as lamps, its name at the left. Nothing when the parameter holds no automation. */
    void drawEnvelopeOverClips (juce::Graphics& g, const Lane& l)
    {
        auto* p = autoParamOf (l);
        if (p == nullptr) return;
        auto& c = p->getCurve();
        if (c.getNumPoints() == 0) return;
        const auto col = laneColourFor (*l.track, vs.edit).brighter (0.55f);
        const float w = (float) getWidth();
        juce::Path path;
        for (float x = 0; x <= w; x += 2.0f)
        {
            const float y = autoY (*p, l, tonkori::automation::valueAt (*p, vs.xToTime (x)));
            if (x == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.strokePath (path, juce::PathStrokeType (3.4f, juce::PathStrokeType::curved));
        g.setColour (col);
        g.strokePath (path, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));

        const int seg = (autoDrag.param == p && autoDrag.mode == AutoDrag::Mode::segment && autoDrag.row.lane == 0) ? autoDrag.index
                         : (autoHoverParam == p && autoHoverOnClips ? autoHoverSegment : -1);
        if (seg >= 0 && seg + 1 < c.getNumPoints())
        {
            const float x0 = juce::jmax (0.0f, vs.timeToX (c.getPointTime (seg))), x1 = juce::jmin (w, vs.timeToX (c.getPointTime (seg + 1)));
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (x0, (float) l.y, juce::jmax (1.0f, x1 - x0), (float) l.h).toNearestInt());
            g.setColour (juce::Colours::white);
            g.strokePath (path, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved));
            g.restoreState();
        }
        for (int i = 0; i < c.getNumPoints(); ++i)
        {
            const float x = vs.timeToX (c.getPointTime (i));
            if (x < -6 || x > w + 6) continue;
            const float y = autoY (*p, l, c.getPointValue (i));
            const bool held = autoDrag.param == p && autoDrag.index == i && autoDrag.mode == AutoDrag::Mode::point && autoDrag.row.lane == 0;
            const bool hot = held || (autoHoverParam == p && autoHoverOnClips && autoHover == i);
            const float gapL = i > 0 ? x - vs.timeToX (c.getPointTime (i - 1)) : 1e6f, gapR = i + 1 < c.getNumPoints() ? vs.timeToX (c.getPointTime (i + 1)) - x : 1e6f;
            if (! hot && juce::jmin (gapL, gapR) < 14.0f && juce::jmax (gapL, gapR) < 40.0f) continue;
            const float r = hot ? 4.5f : 3.3f;
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.fillEllipse (x - r - 1.2f, y - r - 1.2f, 2 * r + 2.4f, 2 * r + 2.4f);
            g.setColour (hot ? juce::Colours::white : col);
            g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
            if (held)
            {
                const auto text = p->valueToString (c.getPointValue (i)) + "   " + vs.format (c.getPointTime (i));
                auto box = juce::Rectangle<float> (x + 10, y - 22, (float) text.length() * 6.6f + 14.0f, 17.0f);
                if (box.getY() < (float) l.y) box.setY (y + 8);
                g.setColour (juce::Colour (0xee17171a));
                g.fillRoundedRectangle (box, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.92f));
                g.setFont (mono (10.5f));
                g.drawText (text, box, juce::Justification::centred, false);
            }
        }
        // which parameter this is, small, at the left edge of what is seen (and whether it is isolated)
        const auto name = tonkori::automation::displayName (*p) + (tonkori::automation::isolated (*p) ? "  (isolated)" : "");
        g.setFont (font (10.0f));
        const float tw = (float) name.length() * 5.6f + 12.0f;
        const auto tag = juce::Rectangle<float> (4.0f, (float) l.y + (float) l.h - 17.0f, tw, 13.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (tag, 3.0f);
        g.setColour (col);
        g.drawText (name, tag, juce::Justification::centred, false);
    }

    void drawAutomation (juce::Graphics& g, const Lane& l)
    {
        auto* p = autoParamOf (l);
        if (p == nullptr) return;
        const auto col = laneColourFor (*l.track, vs.edit);
        auto a = autoArea (l);
        const float w = (float) getWidth();
        const juce::Rectangle<float> floor (0.0f, (float) l.y + 1.0f, w, (float) l.h - 2.0f);

        // the lane is a floor below the clips: recessed, its upper edge in shadow, its lower edge lit
        g.setColour (juce::Colours::black.withAlpha (colours::lightTheme ? 0.035f : 0.16f));
        g.fillRect (floor);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.20f * juce::jmax (0.4f, relief::amount())), 0.0f, floor.getY(),
                                                  juce::Colours::black.withAlpha (0.0f), 0.0f, floor.getY() + 6.0f, false));
        g.fillRect (floor.withHeight (6.0f));
        g.setColour (relief::lit (0.6f));
        g.fillRect (floor.getX(), floor.getBottom() - 1.0f, w, 1.0f);

        // the reference levels, faint, with their figures at the left
        g.setFont (mono (9.0f));
        std::vector<float> drawn;                                  // figures in order of importance: 0 dB first
        for (auto& [n, label] : laneScale (*p))
        {
            const float y = a.getBottom() - n * a.getHeight();
            g.setColour (colours::line.withAlpha (n == 0.5f || label == "0" ? 0.55f : 0.28f));
            g.fillRect (0.0f, std::round (y), w, 1.0f);
            const float ty = y - 11.0f < floor.getY() + 1.0f ? y + 2.0f : y - 11.0f;      // the top figure sits under its line
            if (std::any_of (drawn.begin(), drawn.end(), [ty] (float d) { return std::abs (d - ty) < 12.0f; })) continue;   // never two figures on top of each other
            drawn.push_back (ty);
            g.setColour (colours::textFaint.withAlpha (0.8f));
            g.drawText (label, juce::Rectangle<float> (4.0f, ty, 40.0f, 10.0f), juce::Justification::centredLeft, false);
        }

        auto& c = p->getCurve();
        const bool automated = c.getNumPoints() > 0;
        juce::Path path;
        for (float x = 0; x <= w; x += 2.0f)
        {
            const float y = autoY (*p, l, tonkori::automation::valueAt (*p, vs.xToTime (x)));
            if (x == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        if (! automated)
        {
            // one value all along: a quiet dashed line, and how to begin
            juce::Path dashed;
            const float dashes[] { 4.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, path, dashes, 2);
            g.setColour (col.withAlpha (0.55f));
            g.fillPath (dashed);
            g.setColour (colours::textFaint);
            g.setFont (font (10.5f));
            g.drawText ("Click to place a point.  Drag a line to move it.  Cmd-drag to draw (in steps on the grid).  Opt-drag a line to bend it.  Right-click a selection for shapes.",
                        juce::Rectangle<float> (vs.timeToX (vs.insertMarker) + 10, a.getY(), 760, 14), juce::Justification::centredLeft, false);
            return;
        }

        // the light falls from above: under the line a glow that fades toward the floor
        auto fill = path;
        fill.lineTo (w, a.getBottom() + 6.0f); fill.lineTo (0.0f, a.getBottom() + 6.0f); fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.24f), 0.0f, a.getY(), col.withAlpha (0.02f), 0.0f, a.getBottom() + 6.0f, false));
        g.fillPath (fill);
        // the line stands a little above the floor: its shadow, then the line
        g.setColour (juce::Colours::black.withAlpha ((colours::lightTheme ? 0.10f : 0.35f) * relief::amount()));
        g.strokePath (path, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved), juce::AffineTransform::translation (0.0f, 1.5f));
        g.setColour (col);
        g.strokePath (path, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved));

        // the segment under the pointer (or being moved) is drawn brighter: it can be taken
        const int seg = (autoDrag.param == p && autoDrag.mode == AutoDrag::Mode::segment) ? autoDrag.index : (autoHoverParam == p ? autoHoverSegment : -1);
        if (seg >= 0 && seg + 1 < c.getNumPoints())
        {
            const float x0 = juce::jmax (0.0f, vs.timeToX (c.getPointTime (seg))), x1 = juce::jmin (w, vs.timeToX (c.getPointTime (seg + 1)));
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (x0, floor.getY(), juce::jmax (1.0f, x1 - x0), floor.getHeight()).toNearestInt());
            g.setColour (col.brighter (0.5f));
            g.strokePath (path, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved));
            g.restoreState();
        }

        // the points: small lamps; the one under the pointer or in the hand is lit
        for (int i = 0; i < c.getNumPoints(); ++i)
        {
            const float x = vs.timeToX (c.getPointTime (i));
            if (x < -6 || x > w + 6) continue;
            const float y = autoY (*p, l, c.getPointValue (i));
            const bool held = autoDrag.param == p && autoDrag.index == i && autoDrag.mode == AutoDrag::Mode::point;
            const bool hot = held || (autoHoverParam == p && autoHover == i);
            // a drawn shape has many points: the line tells it; lamps only where they have room
            const float gapL = i > 0 ? x - vs.timeToX (c.getPointTime (i - 1)) : 1e6f, gapR = i + 1 < c.getNumPoints() ? vs.timeToX (c.getPointTime (i + 1)) - x : 1e6f;
            if (! hot && juce::jmin (gapL, gapR) < 14.0f && juce::jmax (gapL, gapR) < 40.0f) continue;
            if (hot)
            {
                g.setColour (col.withAlpha (0.25f));
                g.fillEllipse (x - 8.0f, y - 8.0f, 16.0f, 16.0f);
            }
            const float r = hot ? 4.5f : 3.5f;
            g.setColour (colours::bg);
            g.fillEllipse (x - r - 1.0f, y - r - 1.0f, 2 * r + 2.0f, 2 * r + 2.0f);
            g.setColour (hot ? col.brighter (0.6f) : col);
            g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
            g.setColour (juce::Colours::white.withAlpha (hot ? 0.9f : 0.45f));
            g.fillEllipse (x - r * 0.4f, y - r * 0.55f, r * 0.7f, r * 0.6f);           // the light catches its top
            if (held)
            {
                const auto text = p->valueToString (c.getPointValue (i)) + "   " + vs.format (c.getPointTime (i));
                auto box = juce::Rectangle<float> (x + 10, y - 22, (float) text.length() * 6.6f + 14.0f, 17.0f);
                if (box.getBottom() > floor.getBottom()) box.setY (y + 8);
                g.setColour (juce::Colour (0xee17171a));
                g.fillRoundedRectangle (box, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.92f));
                g.setFont (mono (10.5f));
                g.drawText (text, box, juce::Justification::centred, false);
            }
        }
    }

    void automationDown (const juce::MouseEvent& e, const Row& row)
    {
        auto* p = autoParamOf (row);
        if (p == nullptr) return;
        auto* um = &vs.edit.getUndoManager();
        const auto time = vs.xToTime (e.x);
        if (e.mods.isPopupMenu()) { lastAutoMenuY = e.position.y; automationMenu (row, *p, time); return; }
        if (e.getNumberOfClicks() >= 2)
        {
            // a double-click on a node deletes it (the owner, 13 Dec); the first click left it where it was
            const int at = pointNear (*p, row, e.position);
            if (at >= 0)
            {
                um->beginNewTransaction ("Delete automation point");
                p->getCurve().removePoint (at, um);
                autoDrag = {};
                swallowDoubleClick = true;
                repaint();
                return;
            }
        }
        um->beginNewTransaction ("Automation");
        autoDrag = {};
        autoDrag.row = row;
        autoDrag.last = e.position;
        const int near = pointNear (*p, row, e.position);
        if (near >= 0)
        {
            autoDrag.param = p; autoDrag.index = near; autoDrag.mode = AutoDrag::Mode::point;
            autoDrag.startNorms = { tonkori::automation::toNorm (*p, p->getCurve().getPointValue (near)), 0.0f };
        }
        else if (e.mods.isAltDown())
        {
            const int i = p->getCurve().indexBefore (time);
            if (i >= 0 && i + 1 < p->getCurve().getNumPoints())
            {
                autoDrag.param = p; autoDrag.index = i; autoDrag.mode = AutoDrag::Mode::curve; autoDrag.startCurve = p->getCurve().getPointCurve (i);
            }
        }
        else if (e.mods.isCommandDown() && row.lane < 0)
        {
            autoDrag.param = p; autoDrag.mode = AutoDrag::Mode::draw;
            if (vs.isSnapping()) automationDrawStep (e);
            else tonkori::automation::addPoint (*p, time, autoValueAt (*p, row, e.position.y), um);
        }
        else if (const int seg = segmentNear (*p, row, e.position); seg >= 0)
        {
            // a line between two points: taken as it is, and moved up or down whole
            autoDrag.param = p; autoDrag.index = seg; autoDrag.mode = AutoDrag::Mode::segment;
            auto& c = p->getCurve();
            autoDrag.startNorms = { tonkori::automation::toNorm (*p, c.getPointValue (seg)), tonkori::automation::toNorm (*p, c.getPointValue (seg + 1)) };
        }
        else
        {
            autoDrag.param = p; autoDrag.mode = AutoDrag::Mode::point;
            autoDrag.index = tonkori::automation::addPoint (*p, vs.snap (time), autoValueAt (*p, row, e.position.y), um);
        }
        repaint();
    }

    void automationDrag (const juce::MouseEvent& e)
    {
        auto* p = autoDrag.param.get();
        auto* um = &vs.edit.getUndoManager();
        auto& row = autoDrag.row;
        switch (autoDrag.mode)
        {
            case AutoDrag::Mode::point:
            {
                if (autoDrag.index < 0) break;
                if (e.getDistanceFromDragStart() < 3) break;         // a click (the first of a double-click) moves nothing: 3 px before a node follows
                if (e.mods.isAltDown())
                {
                    // fine, as on every knob: Option a tenth of the speed (0.1 dB on a fader), Option-Command a hundredth (0.01 dB)
                    const bool finer = e.mods.isCommandDown();
                    const float rate = finer ? 0.01f : 0.1f;
                    float v = tonkori::automation::fromNorm (*p, autoDrag.startNorms.first - rate * (float) e.getDistanceFromDragStartY() / juce::jmax (1.0f, autoArea (row).getHeight()));
                    if (dynamic_cast<te::VolumeAndPanPlugin*> (p->getPlugin()) != nullptr && p->paramID == "volume")
                    {
                        const float step = finer ? 0.01f : 0.1f;
                        v = te::decibelsToVolumeFaderPosition (std::round (te::volumeFaderPositionToDB (v) / step) * step);
                    }
                    autoDrag.index = p->getCurve().movePoint (*p, autoDrag.index, p->getCurve().getPointTime (autoDrag.index), v, false, um);
                    break;
                }
                auto t = e.mods.isCommandDown() ? vs.xToTime (e.x) : vs.snap (vs.xToTime (e.x));
                const float v = e.mods.isShiftDown() ? p->getCurve().getPointValue (autoDrag.index) : autoValueAt (*p, row, e.position.y);
                if (e.mods.isShiftDown() && std::abs (e.getDistanceFromDragStartY()) > std::abs (e.getDistanceFromDragStartX()))
                    t = p->getCurve().getPointTime (autoDrag.index);
                autoDrag.index = p->getCurve().movePoint (*p, autoDrag.index, t, v, false, um);
                break;
            }
            case AutoDrag::Mode::curve:
                p->getCurve().setCurveValue (autoDrag.index, juce::jlimit (-1.0f, 1.0f, autoDrag.startCurve + (float) e.getDistanceFromDragStartY() / 60.0f), um);
                break;
            case AutoDrag::Mode::segment:
            {
                const float dn = (float) -e.getDistanceFromDragStartY() / juce::jmax (1.0f, autoArea (row).getHeight());
                tonkori::automation::moveSegment (*p, autoDrag.index, dn, autoDrag.startNorms, um);
                break;
            }
            case AutoDrag::Mode::draw:
            {
                if (vs.isSnapping()) { automationDrawStep (e); break; }
                auto a = autoDrag.last, b = e.position;
                if (std::abs (b.x - a.x) < 3.0f) break;
                if (a.x > b.x) std::swap (a, b);
                const auto t0 = vs.xToTime (a.x), t1 = vs.xToTime (b.x);
                const float v0 = autoValueAt (*p, row, a.y), v1 = autoValueAt (*p, row, b.y);
                const double span = juce::jmax (1e-6, (t1 - t0).inSeconds());
                tonkori::automation::drawRange (*p, { t0, t1 }, [=] (te::TimePosition t) { return v0 + (v1 - v0) * (float) ((t - t0).inSeconds() / span); },
                                                te::TimeDuration::fromSeconds (juce::jmax (0.01, 4.0 / vs.pixelsPerSecond)), um);
                autoDrag.last = e.position;
                break;
            }
        }
        repaint();
    }

    /** The pencil on the grid: the cell under the pointer takes the pointer's height; the cells drawn so far are written as steps. */
    void automationDrawStep (const juce::MouseEvent& e)
    {
        auto* p = autoDrag.param.get();
        if (p == nullptr) return;
        const auto& ts = vs.edit.tempoSequence;
        const auto t = vs.xToTime (juce::jmax (0.0f, e.position.x));
        const double grid = juce::jmax (1.0 / 64.0, vs.gridBeats (t).inBeats());
        const auto cell = (juce::int64) std::floor (ts.toBeats (t).inBeats() / grid);
        const float n = juce::jlimit (0.0f, 1.0f, tonkori::automation::toNorm (*p, autoValueAt (*p, autoDrag.row, e.position.y)));
        autoDrag.steps[cell] = n;
        // a quick stroke can skip cells: they take the value of the last one before them
        const auto first = autoDrag.steps.begin()->first, last = autoDrag.steps.rbegin()->first;
        std::vector<te::TimeRange> cells;
        std::vector<float> norms;
        float carry = autoDrag.steps.begin()->second;
        for (auto k = first; k <= last; ++k)
        {
            if (auto it = autoDrag.steps.find (k); it != autoDrag.steps.end()) carry = it->second;
            const auto t0 = ts.toTime (te::BeatPosition::fromBeats ((double) k * grid)), t1 = ts.toTime (te::BeatPosition::fromBeats ((double) (k + 1) * grid));
            cells.push_back ({ t0, t1 });
            norms.push_back (carry);
        }
        tonkori::automation::drawSteps (*p, cells, norms, &vs.edit.getUndoManager());
    }

    float lastAutoMenuY = 0.0f;

    /** A point's value typed as the lane shows it: "-6.5" on a fader, "40" for a mix, "2.5k" for a frequency. */
    void askPointValue (te::AutomatableParameter& p, int index)
    {
        te::AutomatableParameter::Ptr pp (&p);
        auto* w = new juce::AlertWindow (tonkori::automation::displayName (p), "The value at " + vs.format (p.getCurve().getPointTime (index)), juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("value", p.valueToString (p.getCurve().getPointValue (index)), "Value:");
        w->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<juce::Component> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, safe, w, pp, index] (int r)
        {
            if (safe == nullptr || r != 1 || index >= pp->getCurve().getNumPoints()) return;
            if (auto v = tonkori::automation::valueFromText (*pp, w->getTextEditorContents ("value")))
            {
                auto* um = &vs.edit.getUndoManager();
                um->beginNewTransaction ("Automation value");
                pp->getCurve().movePoint (*pp, index, pp->getCurve().getPointTime (index), *v, false, um);
                repaint();
            }
        }), true);
    }

    void automationMenu (const Row& row, te::AutomatableParameter& p, te::TimePosition time)
    {
        te::AutomatableParameter::Ptr pp (&p);
        te::AudioTrack::Ptr track (row.track);
        auto* um = &vs.edit.getUndoManager();
        juce::PopupMenu m;
        m.addSectionHeader (tonkori::automation::displayName (p));
        if (const int near = pointNear (p, row, { vs.timeToX (time), lastAutoMenuY }); near >= 0)
        {
            m.addItem ("Type a value for this point...", [this, pp, near] { askPointValue (*pp, near); });
            m.addItem ("Delete this point", [this, pp, near, um] { um->beginNewTransaction ("Delete automation point"); pp->getCurve().removePoint (near, um); repaint(); });
            m.addSeparator();
        }
        m.addItem ("Add a point here", [this, pp, time, um, row]
        {
            um->beginNewTransaction ("Automation point");
            tonkori::automation::addPoint (*pp, vs.snap (time), tonkori::automation::valueAt (*pp, vs.snap (time)), um);
            repaint();
        });
        const bool sel = vs.timeSelection.has_value() && vs.timeSelection->getLength() > 0_td;
        if (sel)
        {
            const auto r = *vs.timeSelection;
            m.addItem ("Fade in across the selection", [this, pp, r, um] { um->beginNewTransaction ("Automation ramp"); tonkori::automation::ramp (*pp, r, pp->valueRange.start, tonkori::automation::valueAt (*pp, r.getEnd()), um); repaint(); });
            m.addItem ("Fade out across the selection", [this, pp, r, um] { um->beginNewTransaction ("Automation ramp"); tonkori::automation::ramp (*pp, r, tonkori::automation::valueAt (*pp, r.getStart()), pp->valueRange.start, um); repaint(); });
            m.addItem ("Hold the value at the selection's start", [this, pp, r, um]
            {
                um->beginNewTransaction ("Automation hold");
                const float v = tonkori::automation::valueAt (*pp, r.getStart());
                tonkori::automation::ramp (*pp, r, v, v, um);
                repaint();
            });
            m.addItem ("Delete points in the selection", [this, pp, r, um] { um->beginNewTransaction ("Delete automation"); pp->getCurve().removePointsInRegion (r, um); repaint(); });
            // shapes, across the whole height of the lane; the cycles follow the grid where it makes sense
            juce::PopupMenu shapes;
            const double beats = vs.edit.tempoSequence.toBeats (r.getEnd()).inBeats() - vs.edit.tempoSequence.toBeats (r.getStart()).inBeats();
            const int perBeat = juce::jlimit (1, 64, (int) std::round (beats));
            for (int k = 0; k < tonkori::automation::shapeNames().size(); ++k)
            {
                const auto shape = (tonkori::automation::Shape) k;
                const bool cyclic = shape == tonkori::automation::Shape::sine || shape == tonkori::automation::Shape::triangle
                                    || shape == tonkori::automation::Shape::square || shape == tonkori::automation::Shape::saw;
                if (! cyclic)
                    shapes.addItem (tonkori::automation::shapeNames()[k], [this, pp, r, um, shape]
                    {
                        um->beginNewTransaction ("Automation shape");
                        tonkori::automation::drawShape (*pp, r, shape, 0.0f, 1.0f, 1, um);
                        repaint();
                    });
                else
                {
                    juce::PopupMenu counts;
                    for (int n : { 1, 2, 4, 8, perBeat })
                    {
                        if (n == perBeat && (n == 1 || n == 2 || n == 4 || n == 8)) continue;
                        counts.addItem (n == perBeat ? juce::String (n) + " (one a beat)" : juce::String (n) + (n == 1 ? " cycle" : " cycles"), [this, pp, r, um, shape, n]
                        {
                            um->beginNewTransaction ("Automation shape");
                            tonkori::automation::drawShape (*pp, r, shape, 0.0f, 1.0f, n, um);
                            repaint();
                        });
                    }
                    shapes.addSubMenu (tonkori::automation::shapeNames()[k], counts);
                }
            }
            m.addSubMenu ("Shape across the selection", shapes);
        }
        m.addItem ("Thin out points", pp->getCurve().getNumPoints() > 2, false, [this, pp, um]
        {
            um->beginNewTransaction ("Thin automation");
            tonkori::automation::simplify (*pp, { te::TimePosition(), te::TimePosition::fromSeconds (vs.edit.getLength().inSeconds() + 3600.0) }, 0.01f, um);
            repaint();
        });
        m.addItem ("Clear this lane", pp->hasAutomationPoints(), false, [this, pp, um] { um->beginNewTransaction ("Clear automation"); pp->getCurve().clear (um); repaint(); });
        m.addItem ("Isolate this lane (no pass writes it)", tonkori::automation::canIsolate (*pp), tonkori::automation::isolated (*pp), [this, pp, um]
        {
            const bool on = ! tonkori::automation::isolated (*pp);
            um->beginNewTransaction (on ? "Isolate automation lane" : "Release isolated lane");
            tonkori::automation::setIsolated (*pp, on, um);
            vs.changed();
        });
        m.addSeparator();
        vs.addCommands (m, { "Automation Read", "Automation Write (Touch)" });
        m.addSeparator();
        if (row.lane == 0)
        {
            // over the clips: which of the track's lanes is drawn there, and the way back to the lanes
            juce::PopupMenu which;
            for (auto* other : tonkori::automation::lanes (*track))
            {
                te::AutomatableParameter::Ptr op (other);
                which.addItem (tonkori::automation::displayName (*other), true, other == pp.get(), [this, op, track]
                {
                    tonkori::automation::show (*track, *op, false);          // to the front: it is the first lane that shows on the clips
                    auto keys = tonkori::automation::laneKeys (*track);
                    keys.insert (0, tonkori::automation::keyOf (*op));
                    tonkori::automation::setLaneKeys (*track, keys);
                    vs.changed();
                });
            }
            m.addSubMenu ("Show on the clips", which);
            m.addItem ("Unfold the lanes", [this, track] { tonkori::automation::setFolded (*track, false); vs.changed(); });
        }
        m.addItem ("Hide this lane", [this, pp, track] { tonkori::automation::show (*track, *pp, false); vs.changed(); });
        tonkori::ui::showMenu ("automation.lane", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    void drawRecording (juce::Graphics& g, const Lane& l)
    {
        auto& t = vs.edit.getTransport();
        if (! t.isRecording()) return;

        for (auto* in : inputsFor (*l.track))
        {
            if (! in->isRecording (l.track->itemID)) continue;

            const auto punchIn = in->getPunchInTime (l.track->itemID);
            const auto now = t.getPosition();
            if (now <= punchIn) continue;

            juce::Rectangle<float> r (vs.timeToX (punchIn), (float) l.y + 2.0f, vs.durationToWidth (now - punchIn), (float) l.h - 4.0f);
            g.setColour (colours::record.withAlpha (0.28f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (colours::record);
            g.drawRoundedRectangle (r, 3.0f, 1.2f);

            const auto file = in->getRecordingFile (l.track->itemID);
            if (file.exists())
            {
                auto thumb = vs.edit.engine.getRecordingThumbnailManager().getThumbnailFor (file);
                if (thumb != nullptr && thumb->thumb != nullptr)
                {
                    g.setColour (colours::record.brighter (0.6f));
                    thumb->thumb->drawChannels (g, r.reduced (0, 3).toNearestInt(), 0.0, (now - punchIn).inSeconds(), 1.0f);
                }
            }
        }
    }

    void showVideoMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Video window");
        m.addItem (2, "Spot video...");
        m.addSeparator();
        m.addItem (3, "Remove video from session");
        juce::Component::SafePointer<ArrangeCanvas> safe (this);
        tonkori::ui::showMenu ("video.lane", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
        {
            if (safe == nullptr) return;
            auto& v = safe->vs.video;
            if (r == 1 && v.openWindow) v.openWindow();
            if (r == 2 && v.spot) v.spot();
            if (r == 3 && v.remove) v.remove();
        });
    }

    //==============================================================================
    void showContextMenu (Hit hit, const juce::MouseEvent& e)
    {
        juce::PopupMenu m;
        auto* ac = dynamic_cast<te::AudioClipBase*> (hit.clip);
        const auto clickTime = vs.snap (vs.xToTime (e.x));

        if (hit.clip)
        {
            if (! vs.selection.isSelected (hit.clip)) vs.selection.selectOnly (hit.clip);
            m.addSectionHeader (hit.clip->getName());
            vs.addCommands (m, { "Cut", "Copy", "Paste", "Duplicate" });
            juce::PopupMenu trimMenu = vs.commandMenu ({ "Trim Clip Start to Cursor", "Trim Clip End to Cursor", "Trim Clip to Selection",
                                                         "Split at Insert Marker / Selection", "Heal Separation" });
            m.addSubMenu ("Trim and split", trimMenu);
            m.addSubMenu ("Nudge", vs.commandMenu ({ "Nudge Left", "Nudge Right" }));
            m.addSeparator();
            if (dynamic_cast<te::MidiClip*> (hit.clip) != nullptr)
            {
                m.addItem (50, "Open in Piano Roll");
                m.addItem (51, "Open in Drum Editor");
                m.addItem (52, "Open as Score");
                vs.addCommands (m, { "Quantise MIDI", "Export MIDI File..." });
                m.addSeparator();
            }
            if (ac)
            {
                m.addItem (1, "Fade editor...");
                m.addItem (2, "Fades on", true, fades::areFadesOn (*ac));
                m.addItem (3, "Create 10 ms fades");
                m.addItem (4, "Remove fades");
                m.addSeparator();
                m.addItem (5, "Reverse", true, ac->getIsReversed());
            }
            m.addItem (6, "Mute", true, hit.clip->isMuted());
            m.addItem (10, "Rename...");
            if (vs.askClaude)
            {
                te::Clip::Ptr asked (hit.clip);
                auto* vsp = &vs;
                m.addItem ("Ask Claude about this clip...", [asked, vsp] { if (vsp->askClaude) vsp->askClaude (nullptr, asked.get(), nullptr); });
            }
            m.addItem (7, "Split here");
            m.addItem (8, "Spot...");
            {
                // Live's clip envelopes: a curve of the clip's own on any parameter of its track (items 1000 and up)
                juce::PopupMenu envMenu;
                const auto targets = tonkori::clipenv::targetsFor (*hit.clip);
                const auto shownKey = hit.clip->state[tonkori::clipenv::shownProp].toString();
                juce::String group;
                juce::PopupMenu sub;
                auto flush = [&]
                {
                    if (group.isEmpty()) return;
                    if (group == "Mixer") { for (auto it = juce::PopupMenu::MenuItemIterator (sub); it.next();) envMenu.addItem (it.getItem()); }
                    else envMenu.addSubMenu (group, sub);
                    sub = {};
                };
                for (int i = 0; i < (int) targets.size() && i < 900; ++i)
                {
                    if (targets[(size_t) i].group != group) { flush(); group = targets[(size_t) i].group; }
                    const bool has = tonkori::clipenv::envelopeFor (*hit.clip, *targets[(size_t) i].param, false) != nullptr;
                    sub.addItem (1000 + i, targets[(size_t) i].name + (has ? "  (has one)" : ""), true, tonkori::clipenv::keyOf (*targets[(size_t) i].param) == shownKey);
                }
                flush();
                envMenu.addSeparator();
                envMenu.addItem (998, "Hide the envelope", shownKey.isNotEmpty());
                envMenu.addItem (999, "Remove this envelope", tonkori::clipenv::shown (*hit.clip) != nullptr);
                m.addSubMenu ("Clip envelope", envMenu);
            }
            if (ac)
            {
                m.addSeparator();
                m.addItem (11, "Crossfade editor...");
                juce::PopupMenu gainMenu, stretchMenu, takeMenu;
                gainMenu.addItem (12, "Clip gain +1 dB");
                gainMenu.addItem (13, "Clip gain -1 dB");
                gainMenu.addItem (14, "Clear gain line");
                m.addSubMenu ("Clip gain", gainMenu);
                stretchMenu.addItem (70, "Time and pitch, offline (best quality)...");
                stretchMenu.addItem (71, "Restore the original audio", ac->state.hasProperty (tonkori::timepitch::sourceProp));
                stretchMenu.addSeparator();
                stretchMenu.addItem (15, "Reset time & pitch");
                stretchMenu.addItem (-1, "Opt-drag an edge to stretch; % and pitch are in the Inspector", false, false);
                m.addSubMenu ("Time & pitch", stretchMenu);
                takeMenu.addItem (16, "Show / hide take lanes");
                takeMenu.addItem (17, "Promote to main lane");
                m.addSubMenu ("Takes", takeMenu);
                m.addSeparator();
                juce::PopupMenu araMenu;
                const auto editors = vs.araEditors ? vs.araEditors() : juce::Array<juce::PluginDescription>();
                for (int i = 0; i < editors.size(); ++i)
                    araMenu.addItem (300 + i, editors[i].name + "  (" + editors[i].manufacturerName + ")", true,
                                     ac->isUsingARA() && ac->araPluginDescription.get().name == editors[i].name);
                if (editors.isEmpty())
                    araMenu.addItem (-1, "No ARA editor found: install Melodyne, VocAlign, SpectraLayers or RX, then scan", false, false);
                if (ac->isUsingARA())
                {
                    araMenu.addSeparator();
                    araMenu.addItem (18, "Open editor");
                    araMenu.addItem (19, "Stop ARA editing (edits are discarded)");
                }
                m.addSubMenu (ac->isUsingARA() ? "Edit with ARA  (on)" : "Edit with ARA (Melodyne ...)", araMenu);
                juce::PopupMenu midiMenu;
                midiMenu.addItem (40, "Convert Melody to MIDI");
                midiMenu.addItem (41, "Convert Harmony to MIDI");
                midiMenu.addItem (42, "Convert Drums to MIDI");
                m.addSubMenu ("Convert to MIDI", midiMenu);
                m.addSubMenu ("Find similar sound", vs.commandMenu ({ "Find Similar Sound", "Next Similar Sound", "Previous Similar Sound", "Clear Similar Sound Marks" }));
                {
                    juce::PopupMenu warpMenu;
                    const bool hasWarp = ! tonkori::tempo::markers (*ac).empty();
                    warpMenu.addItem (60, "Detect tempo...");
                    warpMenu.addItem (61, "Follow the session tempo", true, ac->getAutoTempo());
                    warpMenu.addSeparator();
                    warpMenu.addItem (64, "Add a warp marker here");
                    warpMenu.addItem (62, "Warp markers on the attacks");
                    warpMenu.addItem (63, "Quantise the warp markers to the grid", hasWarp);
                    warpMenu.addItem (66, "Quantise the warp markers half way", hasWarp);
                    warpMenu.addItem (65, "Clear warp (back to the original audio)", hasWarp || ac->state.hasProperty (tonkori::tempo::warpSourceProp));
                    m.addSubMenu ("Tempo and warp", warpMenu);
                }
                m.addSubMenu ("Source-destination", vs.commandMenu ({ "Set Source In", "Set Source Out", "Set Destination In", "Set Destination Out",
                                                                      "Source-Destination Edit (Overwrite)", "Source-Destination Edit (Insert)", "Clear Source-Destination Points" }));
                m.addSubMenu ("Speech-to-Text", vs.commandMenu ({ "Transcribe Selected Clips", "Separate Clip by Word", "Transcript...", "Transcription Lane" }));
                m.addSubMenu ("Field recorder", vs.commandMenu ({ "Expand Channels to New Tracks", "Expand Channels to New Tracks by Number",
                                                                  "Show Field Recorder Matches", "Choose Field Recordings Folder..." }));
            }
            m.addSeparator();
            if (ac && vs.openSpectral)
            {
                // on the clip that was clicked, whichever others are selected with it
                te::Clip::Ptr clicked (hit.clip);
                m.addItem ("Spectral Editor...", [clicked, vsp = &vs] { if (auto* a = dynamic_cast<te::AudioClipBase*> (clicked.get()); a != nullptr && vsp->openSpectral) vsp->openSpectral (*a); });
            }
            if (ac != nullptr && ac->getActiveChannelConfiguration().getNumChannels() > 1)
                m.addSubMenu ("Split channels", vs.commandMenu ({ "Split Channels to Tracks, Front Pair in Stereo", "Split Channels to Mono Tracks" }));
            vs.addCommands (m, { "Consolidate", "Export Selected Clips as Files..." });
            if (ac) vs.addCommands (m, { "Separate Stems...", "Remove Silence..." });
            m.addSeparator();
            m.addItem (9, "Delete");
        }
        else
        {
            const bool hasSel = vs.timeSelection.has_value() && vs.timeSelection->getLength() > 0_td;
            m.addSectionHeader ("At " + vs.format (clickTime));
            m.addItem (53, "New MIDI clip here (4 bars)", hit.row >= 0 && ! (hit.row < (int) lanes().size() && tonkori::groups::isGroup (*lanes()[(size_t) hit.row].track)));
            m.addItem (21, "Place insert marker here");
            m.addItem (22, "Play from here");
            m.addItem (23, "Add marker here");
            vs.addCommands (m, { "Paste" });
            m.addSeparator();
            if (hasSel)
            {
                m.addSectionHeader ("Time selection");
                vs.addCommands (m, { "Cut", "Copy", "Delete Time", "Insert Silence", "Split at Insert Marker / Selection",
                                     "Create Fades / Crossfade from Selection", "Loop Selection", "Zoom to Selection" });
                m.addSeparator();
            }
            m.addItem (20, "Select whole track");
            vs.addCommands (m, { "Select All", "Clear Selection" });
            m.addSeparator();
            // the track's automation, on or off, from its lane (the owner, 13 Dec)
            if (hit.row >= 0 && hit.row < (int) lanes().size())
                if (auto* lt = lanes()[(size_t) hit.row].track) { addAutomationMenu (m, vs, *lt); m.addSeparator(); }
            m.addSubMenu ("New track", vs.commandMenu ({ "Insert Audio Track", "New Instrument Track...", "Insert MIDI Track", "Insert Bus" }));
            m.addSubMenu ("Import", vs.commandMenu ({ "Import Audio / DSD...", "Import Video..." }));
            m.addSeparator();
            m.addSubMenu ("Tool", vs.commandMenu ({ "Smart Tool", "Range Tool", "Grab Tool", "Trim Tool", "Fade Tool", "Cut Tool", "Audition Tool" }));
            m.addSubMenu ("Edit mode", vs.commandMenu ({ "Slip Mode", "Grid Mode", "Shuffle Mode", "Spot Mode" }));
            m.addSubMenu ("Grid", vs.commandMenu ({ "Snap to Grid", "Narrow Grid", "Widen Grid", "Triplet Grid" }));
            m.addSubMenu ("Zoom", vs.commandMenu ({ "Zoom In", "Zoom Out", "Optimize Arrangement Width", "Zoom to Selection", "Zoom Back" }));
            m.addSubMenu ("Show", vs.commandMenu ({ "Show/Hide Inspector", "Show/Hide Mixer", "Show Clip Gain Lines", "Follow Playhead", "Marker List" }));
        }

        juce::Component::SafePointer<ArrangeCanvas> safe (this);
        const auto clipID = hit.clip ? hit.clip->itemID : te::EditItemID();
        const auto screen = localAreaToGlobal (juce::Rectangle<int> ((int) e.x, (int) e.y, 1, 1));

        const int hitRow = hit.row;
        tonkori::ui::showMenu ("arrange", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, clipID, clickTime, screen, hitRow] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& vs = safe->vs;
            auto* clip = te::findClipForID (vs.edit, clipID);
            auto* ac = dynamic_cast<te::AudioClipBase*> (clip);
            auto& um = vs.edit.getUndoManager();
            um.beginNewTransaction ("Clip menu");

            if (r >= 1000 && clip != nullptr)
            {
                const auto targets = tonkori::clipenv::targetsFor (*clip);
                if (r - 1000 < (int) targets.size())
                {
                    tonkori::clipenv::show (*clip, targets[(size_t) (r - 1000)].param.get());
                    vs.selection.selectOnly (clip);
                    vs.changed();
                }
                return;
            }
            // with several clips selected and this one among them, the menu acts on all of them, as in Live
            juce::Array<te::Clip*> all;
            if (clip != nullptr) all = tonkori::multiedit::targets (*clip, safe->selectedClips());
            juce::Array<te::AudioClipBase*> audio;
            for (auto* c : all) if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) audio.add (a);
            switch (r)
            {
                case 1: if (ac && safe->owner.onOpenFadeEditor) safe->owner.onOpenFadeEditor (*ac, true, screen); break;
                case 2: if (ac) { const bool on = ! fades::areFadesOn (*ac); for (auto* a : audio) fades::setFadesOn (*a, on); } break;
                case 3: for (auto* a : audio) { fades::setLength (*a, true, te::TimeDuration::fromSeconds (0.01)); fades::setLength (*a, false, te::TimeDuration::fromSeconds (0.01)); } break;
                case 4: for (auto* a : audio) { fades::setLength (*a, true, {}); fades::setLength (*a, false, {}); } break;
                case 5: if (ac) { const bool rev = ! ac->getIsReversed(); for (auto* a : audio) if (a->getIsReversed() != rev) a->setIsReversed (rev); } break;
                case 6: if (clip) { const bool mute = ! clip->isMuted(); for (auto* c : all) c->setMuted (mute); } break;
                case 7: if (clip) { auto made = tonkori::multiedit::cut (vs.edit, all, clickTime, &um); if (! made.isEmpty()) vs.selection.select (made); } break;
                case 8: if (clip && safe->owner.onSpotClip) safe->owner.onSpotClip (*clip); break;
                case 9: for (auto* c : all) c->removeFromParent(); break;
                case 998: if (clip) { tonkori::clipenv::show (*clip, nullptr); vs.changed(); } break;
                case 999:
                    if (clip)
                        if (auto env = tonkori::clipenv::shown (*clip))
                        {
                            vs.edit.getUndoManager().beginNewTransaction ("Remove clip envelope");
                            tonkori::clipenv::remove (*clip, *env);
                            tonkori::clipenv::show (*clip, nullptr);
                            vs.changed();
                        }
                    break;
                case 10: if (vs.runCommand) vs.runCommand ("Rename"); break;
                case 11: if (vs.runCommand) vs.runCommand ("Crossfade Editor..."); break;
                case 12: if (vs.runCommand) vs.runCommand ("Clip Gain +1 dB"); break;
                case 13: if (vs.runCommand) vs.runCommand ("Clip Gain -1 dB"); break;
                case 14: if (vs.runCommand) vs.runCommand ("Clear Clip Gain Line"); break;
                case 15: if (vs.runCommand) vs.runCommand ("Reset Time & Pitch"); break;
                case 16: if (vs.runCommand) vs.runCommand ("Show/Hide Take Lanes"); break;
                case 17: if (vs.runCommand) vs.runCommand ("Promote Selection to Main Lane"); break;
                case 18: if (ac) te::showARAWindow (*ac); break;
                case 19: if (ac && vs.stopARA) vs.stopARA (*ac); break;
                case 70: if (ac) tonkori::ui::showTimePitchDialog (*ac, [&vs = vs, alive = vs.alive()] { if (! alive.expired()) vs.changed(); }); break;
                case 71: if (ac) { tonkori::timepitch::restore (*ac); vs.changed(); } break;
                case 60: if (auto* a = dynamic_cast<te::AudioClipBase*> (clip)) detectTempoFor (*a, vs); break;
                case 61: case 62: case 63: case 65: case 66:
                    if (auto* a = dynamic_cast<te::AudioClipBase*> (clip)) warpAction (vs, *a, r);
                    break;
                case 64:
                    if (auto* a = dynamic_cast<te::AudioClipBase*> (clip))
                    {
                        vs.edit.getUndoManager().beginNewTransaction ("Warp");
                        const auto pos = a->getPosition();
                        const double w = clickTime.inSeconds() - pos.getStart().inSeconds() + pos.getOffset().inSeconds();
                        tonkori::tempo::addMarker (*a, tonkori::tempo::sourceOfWarped (tonkori::tempo::markers (*a), w), &vs.edit.getUndoManager());
                        runWarp (*a, [&vs = vs, alive = vs.alive()] { if (! alive.expired()) vs.changed(); });
                    }
                    break;
                case 50: case 51: case 52:
                    if (auto* mc = dynamic_cast<te::MidiClip*> (clip); mc != nullptr && vs.openMidiEditor) vs.openMidiEditor (*mc, r - 50);
                    break;
                case 53:
                    if (auto* t = (hitRow >= 0 && hitRow < (int) safe->lanes().size()) ? safe->lanes()[(size_t) hitRow].track : nullptr)
                    {
                        const auto& ts = vs.edit.tempoSequence;
                        const double bar = ts.getTimeSigAt (clickTime).numerator;
                        const double b0 = std::floor (ts.toBeats (clickTime).inBeats() / bar) * bar;
                        const auto t0 = ts.toTime (te::BeatPosition::fromBeats (b0)), t1 = ts.toTime (te::BeatPosition::fromBeats (b0 + 4 * bar));
                        if (auto mc = t->insertMIDIClip ("MIDI", { t0, t1 }, nullptr))
                        {
                            vs.selection.selectOnly (mc.get());
                            if (vs.openMidiEditor) vs.openMidiEditor (*mc, 0);
                        }
                    }
                    break;
                case 40: case 41: case 42:
                    if (clip && vs.runCommand)
                    {
                        if (! vs.selection.isSelected (clip)) vs.selection.selectOnly (clip);
                        vs.runCommand (r == 40 ? "Convert Melody to MIDI" : r == 41 ? "Convert Harmony to MIDI" : "Convert Drums to MIDI");
                    }
                    break;
                case 20:
                {
                    te::SelectableList l;
                    for (auto* t : te::getAudioTracks (vs.edit)) for (auto* c : t->getClips()) l.add (c);
                    vs.selection.select (l);
                    break;
                }
                case 21: vs.insertMarker = clickTime; if (! vs.edit.getTransport().isPlaying()) vs.edit.getTransport().setPosition (clickTime); break;
                case 22: if (vs.edit.getTransport().isRecording()) break; vs.insertMarker = clickTime; vs.edit.getTransport().setPosition (clickTime); vs.edit.getTransport().play (false); break;
                case 23: vs.edit.ensureMarkerTrack(); if (auto mk = vs.edit.getMarkerManager().createMarker (vs.edit.getMarkerManager().getNextUniqueID(), clickTime, {}, nullptr)) mk->setName ("Marker"); break;
                default:
                    if (r >= 300 && ac != nullptr && vs.araEditors && vs.editWithARA)
                    {
                        const auto editors = vs.araEditors();
                        if (r - 300 < editors.size()) vs.editWithARA (*ac, editors[r - 300]);
                    }
                    break;
            }
            vs.changed();
        });
    }
};

//==============================================================================

void TrackHeaderList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (auto* av = findParentComponentOfClass<ArrangeView>(); av != nullptr && av->canvas != nullptr)
    {
        // as if over the timeline's left edge: vertical scrolls the tracks, horizontal (or Shift) moves in time,
        // Cmd zooms around the start of the view
        auto& c = *av->canvas;
        c.mouseWheelMove (e.getEventRelativeTo (&c).withNewPosition (juce::Point<float> (0.0f, (float) e.getEventRelativeTo (&c).y)), w);
    }
}

void TrackHeaderList::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    if (auto* av = findParentComponentOfClass<ArrangeView>(); av != nullptr && av->canvas != nullptr)
        av->canvas->mouseMagnify (e.getEventRelativeTo (av->canvas.get()).withNewPosition (juce::Point<float> (0.0f, 0.0f)), scale);
}

ArrangeView::ArrangeView (ViewState& v) : vs (v)
{
    vs.warpAction = [&vs = vs] (te::AudioClipBase& a, int action) { warpAction (vs, a, action); };
    ruler = std::make_unique<Ruler> (vs);
    ruler->setComponentID ("arrange.ruler");
    headers = std::make_unique<TrackHeaderList> (vs);
    canvas = std::make_unique<ArrangeCanvas> (vs, *this);
    canvas->setComponentID ("arrange.canvas");

    addAndMakeVisible (*ruler);
    addAndMakeVisible (*headers);
    addAndMakeVisible (*canvas);
    addAndMakeVisible (hScroll);
    addAndMakeVisible (vScroll);
    hScroll.addListener (this);
    vScroll.addListener (this);
    hScroll.setAutoHide (false);
    vScroll.setAutoHide (true);

    cornerLabel.setFont (font (11.0f, true));
    cornerLabel.setColour (juce::Label::textColourId, colours::textDim);
    cornerLabel.setText ("TRACKS", juce::dontSendNotification);
    addAndMakeVisible (cornerLabel);

    vs.addChangeListener (this);
    vs.selection.addChangeListener (this);
    vs.edit.state.addListener (this);
    startTimerHz (30);
    vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double now) { playheadFrame (now); });
}

void ArrangeView::playheadFrame (double now)
{
    const double dt = lastFrame > 0.0 ? juce::jlimit (0.0, 0.1, now - lastFrame) : 1.0 / 60.0;
    lastFrame = now;
    if (canvas != nullptr) canvas->cue.frame (dt);
    if (vs.stepEase (dt)) lastPlayX = -1.0f;      // an eased zoom or page turn redraws everything this frame
    auto& t = vs.edit.getTransport();
    const bool playing = t.isPlaying() || t.isRecording();
    playGlide.update (t.getPosition().inSeconds(), now, playing, 1.0);
    if (playing != wasPlaying && canvas != nullptr && ruler != nullptr)
    {
        wasPlaying = playing;                      // the playhead goes from the cursor to where it plays, or back
        canvas->repaint();
        ruler->repaint();
    }
    if (! playing || canvas == nullptr || ruler == nullptr)
    {
        vs.drawnPlayhead = -1.0;
        lastPlayX = -1.0f;
        return;
    }
    vs.drawnPlayhead = playGlide.at (now);
    const float x = vs.timeToX (te::TimePosition::fromSeconds (vs.drawnPlayhead));
    if (std::abs (x - lastPlayX) < 0.25f) return;
    auto strip = [] (juce::Component& c, float a, float b)
    {
        const int l = (int) std::floor (juce::jmin (a, b)) - 2, r = (int) std::ceil (juce::jmax (a, b)) + 3;
        c.repaint (l, 0, r - l, c.getHeight());
    };
    if (lastPlayX >= 0.0f) { strip (*canvas, lastPlayX, x); strip (*ruler, lastPlayX, x); }
    lastPlayX = x;
}

ArrangeView::~ArrangeView()
{
    vs.edit.state.removeListener (this);
    vs.selection.removeChangeListener (this);
    vs.removeChangeListener (this);
}

void ArrangeView::paint (juce::Graphics& g)
{
    g.fillAll (colours::bg);
    g.setColour (colours::panel);
    g.fillRect (0, 0, headerWidth, rulerHeight());
    if (vs.showTempo)
    {
        g.setColour (colours::textDim);
        g.setFont (font (11.0f));
        g.drawText ("Tempo / metre", 14, rulerBaseHeight, headerWidth - 20, tempoStripHeight, juce::Justification::centredLeft);
    }
    if (vs.showCd)
    {
        g.setColour (colours::textDim);
        g.setFont (font (11.0f));
        const int y = rulerBaseHeight + (vs.showTempo ? tempoStripHeight : 0);
        const auto m = tonkori::cdlayout::map (vs.edit);
        g.drawText (m.disc.tracks.empty() ? juce::String ("CD") : "CD  " + juce::String ((int) m.disc.tracks.size()) + (m.disc.tracks.size() == 1 ? " track  " : " tracks  ") + tonkori::cd::msf (m.disc.leadOut),
                    14, y, headerWidth - 20, cdStripHeight, juce::Justification::centredLeft);
    }
    g.setColour (colours::lineStrong);
    g.drawVerticalLine (headerWidth - 1, 0.0f, (float) getHeight());
}

int ArrangeView::rulerHeight() const { return rulerBaseHeight + (vs.showTempo ? tempoStripHeight : 0) + (vs.showCd ? cdStripHeight : 0); }

void ArrangeView::resized()
{
    auto r = getLocalBounds();
    auto bottom = r.removeFromBottom (12);
    auto left = r.removeFromLeft (headerWidth);
    cornerLabel.setBounds (left.removeFromTop (rulerBaseHeight).reduced (12, 0));
    if (vs.showTempo) left.removeFromTop (tempoStripHeight);
    if (vs.showCd) left.removeFromTop (cdStripHeight);
    headers->setBounds (left.withTrimmedRight (1));
    vScroll.setBounds (r.removeFromRight (10).withTrimmedTop (rulerHeight()));
    ruler->setBounds (r.removeFromTop (rulerHeight()));
    canvas->setBounds (r);
    hScroll.setBounds (bottom.withTrimmedLeft (headerWidth).withTrimmedRight (10));
    updateScrollBars();
}

int ArrangeView::timesDrawn() const { return canvas->timesDrawn; }
LayerLanes& ArrangeView::layerLanes() { return canvas->layers; }
juce::Rectangle<int> ArrangeView::boundsOfLayer (te::AudioClipBase& c, int layer) const
{
    for (auto& r : layoutRows (vs)) if (r.track == c.getTrack() && r.lane == LayerLanes::first + layer && LayerLanes::shows (c)) return canvas->layers.areaOf (c, ArrangeCanvas::spaceOf (r)).toNearestInt();
    return {};
}
juce::String ArrangeView::dragLabel() const                  { return canvas->cue.isOn() ? canvas->cue.says() : juce::String(); }
std::optional<te::TimePosition> ArrangeView::dragLine() const { return canvas->cue.isOn() && canvas->cue.lineAt() >= 0.0f ? std::optional (vs.xToTime (canvas->cue.lineAt())) : std::nullopt; }

void ArrangeView::showTrack (te::Track& t)
{
    for (auto& row : layoutRows (vs))
        if (row.track == &t && row.lane == 0 && ! tonkori::groups::isPinned (*row.track))
        {
            const int top = juce::jmax (videoHeight (vs), pinnedBottom (vs)), bottom = canvas->getHeight();
            if (row.y + row.h > bottom) vs.scrollY += juce::jmin (row.y + row.h - bottom, row.y - top);
            else if (row.y < top) vs.scrollY = juce::jmax (0, vs.scrollY - (top - row.y));
            break;
        }
}

void ArrangeView::showTime (te::TimePosition t)
{
    if (vs.isFollowing() && vs.edit.getTransport().isPlaying()) return;          // the view is the playhead's
    const double shown = canvas->getWidth() / vs.pixelsPerSecond, at = t.inSeconds();
    if (at < vs.viewStart) vs.viewStart = juce::jmax (0.0, at - shown * 0.25);
    else if (at > vs.viewStart + shown) vs.viewStart = at - shown * 0.75;
}

void ArrangeView::fitToSession()
{
    const double len = juce::jmax (8.0, vs.edit.getLength().inSeconds() * 1.05);
    vs.viewStart = 0.0;
    vs.pixelsPerSecond = juce::jmax (0.5, canvas->getWidth() / len);
    vs.userMovedView();
    vs.changed();
}

void ArrangeView::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (! onFilesDropped) return;
    const auto p = canvas->getLocalPoint (this, juce::Point<int> (x, y));
    const auto t = vs.snap (vs.xToTime (juce::jmax (0, p.x)));
    auto lanes = canvas->lanes();
    te::AudioTrack* track = nullptr;
    for (auto& l : lanes) if (p.y >= l.y && p.y < l.y + l.h) track = l.track;
    onFilesDropped (files, t, track);
}

juce::Rectangle<int> ArrangeView::getScreenBoundsOfClip (te::Clip& c) const
{
    return canvas->screenBoundsOf (c);
}

std::optional<juce::Point<int>> ArrangeView::getScreenPointOfAutomation (te::AutomatableParameter& p, te::TimePosition t, float value) const
{
    return canvas->screenPointOf (p, t, value);
}

std::optional<juce::Point<int>> ArrangeView::getScreenPointOfClipEnvelope (te::Clip& c, te::TimePosition t, float value) const
{
    return canvas->screenPointOfClipEnvelope (c, t, value);
}

/** While an edge is dragged, what changes is that clip, and its row is drawn at once (ArrangeCanvas::dragEdge): the whole
    arrangement and every header drawn again for it, at each step of the hand, is what made a trim lag. */
void ArrangeView::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier&)
{
    if (canvas != nullptr && canvas->isDraggingAnEdge())
        for (auto t = v; t.isValid(); t = t.getParent())
            if (te::Clip::isClipState (t)) return;
    triggerAsyncUpdate();
}

void ArrangeView::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &vs && ! vs.takeWhole()) return;             // (the clips being dragged, drawn already)
    headers->layout();
    headers->repaint();
    updateScrollBars();
    ruler->repaint();
    canvas->repaint();
}

void ArrangeView::handleAsyncUpdate()
{
    headers->rebuild();
    updateScrollBars();
    canvas->repaint();
    ruler->repaint();
}

void ArrangeView::timerCallback()
{
    auto& t = vs.edit.getTransport();
    if (t.isPlaying() || t.isRecording())
    {
        // (the playhead is drawn by the display's frames; what else moves with time is what is being recorded)
        if (vs.isFollowing() && canvas->getWidth() > 0)
        {
            const float x = vs.timeToX (t.getPosition());
            if ((x > canvas->getWidth() * 0.92f || x < 0) && ! vs.ease.active())
                vs.easeScrollTo (t.getPosition().inSeconds() - (canvas->getWidth() * 0.08) / vs.pixelsPerSecond);   // Build 63: eased
        }
        if (t.isRecording()) canvas->repaintRecording();
    }
    if (++idleTicks % 15 == 0)
    {
        ruler->repaint();
    }
}

void ArrangeView::updateScrollBars()
{
    const double len = juce::jmax (vs.edit.getLength().inSeconds() + 30.0, vs.viewStart + canvas->getWidth() / vs.pixelsPerSecond);
    hScroll.setRangeLimits (0.0, len, juce::dontSendNotification);
    hScroll.setCurrentRange (vs.viewStart, canvas->getWidth() / vs.pixelsPerSecond, juce::dontSendNotification);

    const int total = canvas->totalHeight() + 60;
    vScroll.setRangeLimits (0.0, (double) juce::jmax (total, canvas->getHeight()), juce::dontSendNotification);
    vScroll.setCurrentRange ((double) vs.scrollY, (double) canvas->getHeight(), juce::dontSendNotification);
}

void ArrangeView::scrollBarMoved (juce::ScrollBar* sb, double newStart)
{
    if (sb == &hScroll) { vs.viewStart = newStart; vs.userMovedView(); }
    else vs.scrollY = (int) newStart;
    vs.changed();
}
}

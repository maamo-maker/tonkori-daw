#include "Mixer.h"
#include "Theme.h"
#include "PluginMenu.h"
#include "Material.h"
#include "DropLine.h"
#include "../engine/Power.h"
#include "LoudnessMeter.h"
#include "ProMeters.h"
#include "../model/Routing.h"

namespace tonkori::ui
{
//==============================================================================
/** Peak meter with hold and overload, fed by a Tracktion LevelMeasurer. */
class Meter : public juce::Component
{
public:
    ~Meter() override { detach(); }

    void attach (te::LevelMeasurer* m)
    {
        if (m == measurer) return;
        detach();
        measurer = m;
        if (measurer) measurer->addClient (client);
    }

    void detach()
    {
        if (measurer) measurer->removeClient (client);
        measurer = nullptr;
    }

    void update()
    {
        const auto now = juce::Time::getMillisecondCounter();
        for (int c = 0; c < 2; ++c)
        {
            const float db = measurer ? client.getAndClearAudioLevel (c).dB : -100.0f;
            level[c] = juce::jmax (db, level[c] - 1.2f);                 // ~36 dB/s fall at 30 Hz
            if (db >= hold[c] || now > holdUntil[c]) { hold[c] = db; holdUntil[c] = now + 1500; }
            if (db > -0.1f) clipped = true;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::bg);
        g.fillRoundedRectangle (r, 2.0f);

        auto clipLed = r.removeFromTop (5.0f);
        g.setColour (clipped ? colours::record : colours::line);
        g.fillRect (clipLed.reduced (1.0f, 0.0f));
        r.removeFromTop (2.0f);

        // Perforated, after the Tower of Winds' aluminum skin: each dot lit in its zone's colour
        // (warm ink up to the -18 dBFS reference, ochre to -3, vermilion above). The hold line is exact.
        const float w = (r.getWidth() - 1.0f) / 2.0f;
        const float pitch = 3.6f, rad = juce::jlimit (0.8f, 1.4f, w * 0.34f);
        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<float> (r.getX() + c * (w + 1.0f), r.getY(), w, r.getHeight());
            const float yLevel = dbToY (level[c], bar), cx = bar.getCentreX();
            for (float y = bar.getBottom() - rad - 0.5f; y > bar.getY() + rad; y -= pitch)
            {
                g.setColour (y >= yLevel ? colours::forLevel (yToDb (y, bar)) : colours::dotOff);
                g.fillEllipse (cx - rad, y - rad, rad * 2.0f, rad * 2.0f);
            }
            g.setColour (colours::text);
            g.fillRect (bar.getX(), dbToY (hold[c], bar), w, 1.5f);
        }
    }

    void mouseDown (const juce::MouseEvent&) override { clipped = false; }

private:
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    float level[2] = { -100.0f, -100.0f }, hold[2] = { -100.0f, -100.0f };
    juce::uint32 holdUntil[2] = { 0, 0 };
    bool clipped = false;

    static float dbToY (float db, juce::Rectangle<float> r)
    {
        // 0 dB at 6 % from the top, -60 dB at the bottom, gentle curve for resolution near 0.
        const float norm = juce::jlimit (0.0f, 1.0f, std::pow ((db + 60.0f) / 66.0f, 1.6f));
        return r.getBottom() - norm * r.getHeight();
    }

    static float yToDb (float y, juce::Rectangle<float> r)
    {
        const float norm = juce::jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight());
        return std::pow (norm, 1.0f / 1.6f) * 66.0f - 60.0f;
    }
};

//==============================================================================
/** One send: bus name and level in a bar; drag sideways for level, double-click for 0 dB. */
class SendRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    SendRow (te::AuxSendPlugin& s, bool pre, juce::UndoManager& u) : send (&s), preFader (pre), um (u)
    {
        setTooltip ("Send to " + s.getBusName() + (pre ? " (pre-fader)" : " (post-fader)") + ". Drag: level, double-click: 0 dB, right-click: options");
    }

    std::function<void (const juce::MouseEvent&)> onRightClick;
    bool isDragging() const { return dragging; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::bg);
        g.fillRoundedRectangle (r, 2.0f);
        if (send == nullptr) return;
        const float db = send->getGainDb();
        const float frac = juce::jlimit (0.0f, 1.0f, (float) (std::pow (juce::Decibels::decibelsToGain ((double) db), 0.25) / std::pow (2.0, 0.25)));
        g.setColour ((send->isMute() ? colours::textFaint : colours::warn).withAlpha (0.45f));
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * frac), 2.0f);
        // the level keeps its room on the right; the bus name fits in what is left (never under it)
        const auto level = send->isMute() ? juce::String ("mute") : (db <= -95.0f ? juce::String ("-inf") : juce::String (db, 1));
        auto area = getLocalBounds().reduced (4, 0);
        const auto valueFont = mono (9.5f);
        const int valueWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (valueFont, level)) + 2;
        g.setFont (valueFont);
        g.setColour (colours::text);
        g.drawText (level, area.removeFromRight (valueWidth), juce::Justification::centredRight, false);
        area.removeFromRight (3);
        g.setFont (font (10.0f));
        g.drawFittedText (send->getBusName() + (preFader ? " pre" : ""), area, juce::Justification::centredLeft, 1, 0.75f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick (e); return; }
        um.beginNewTransaction ("Send level");
        startDb = send ? send->getGainDb() : 0.0f;
        dragging = true;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging || send == nullptr) return;
        const float scale = e.mods.isShiftDown() ? 0.05f : 0.25f;   // Shift: fine
        send->setGainDb (juce::jlimit (-96.0f, 6.0f, startDb + (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * scale));
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override       { dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (send) { um.beginNewTransaction ("Send level"); send->setGainDb (0.0f); repaint(); } }

private:
    te::AuxSendPlugin* send;
    te::Plugin::Ptr keepAlive { send };      // declared after 'send' so it is initialised from it
    bool preFader, dragging = false;
    juce::UndoManager& um;
    float startDb = 0;
};

//==============================================================================
class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (ViewState& v, te::AudioTrack* t, int idx) : vs (v), track (t), index (idx)
    {
        name.setFont (font (11.5f, true));
        name.setJustificationType (juce::Justification::centred);
        name.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (name);
        name.addMouseListener (this, false);
        name.setEditable (false, true, false);
        name.setTooltip ("Double-click to rename; right-click for the channel menu");
        name.onTextChange = [this] { if (track) { vs.edit.getUndoManager().beginNewTransaction ("Rename track"); track->setName (name.getText()); } };

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setRange (-96.0, 6.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.onDragStart = [this] { vs.edit.getUndoManager().beginNewTransaction ("Fader"); };
        fader.onValueChange = [this] { if (auto* vp = volumePlugin()) vp->setVolumeDb ((float) fader.getValue()); };
        addAndMakeVisible (fader);

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.onDragStart = [this] { vs.edit.getUndoManager().beginNewTransaction ("Pan"); };
        pan.onValueChange = [this] { if (auto* vp = volumePlugin()) vp->setPan ((float) pan.getValue()); };
        addAndMakeVisible (pan);

        db.setFont (mono (10.5f));
        db.setJustificationType (juce::Justification::centred);
        db.setEditable (false, true, false);
        db.onTextChange = [this]
        {
            if (auto* vp = volumePlugin())
            {
                vs.edit.getUndoManager().beginNewTransaction ("Fader");
                vp->setVolumeDb (db.getText().startsWithIgnoreCase ("-inf") ? -100.0f : juce::jlimit (-100.0f, 6.0f, db.getText().getFloatValue()));
            }
        };
        db.setTooltip ("Double-click to type a level");
        addAndMakeVisible (db);
        addAndMakeVisible (meter);
        db.addMouseListener (this, false);
        meter.addMouseListener (this, false);

        if (track)
        {
            for (auto* b : { &mute, &solo, &arm })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            mute.setColour (juce::TextButton::buttonOnColourId, colours::warn.darker (0.2f));
            solo.setColour (juce::TextButton::buttonOnColourId, colours::accent);
            arm.setColour (juce::TextButton::buttonOnColourId, colours::record);
            mute.onClick = [this] { if (gone()) return; vs.edit.getUndoManager().beginNewTransaction ("Mute"); track->setMute (! track->isMuted (false)); };
            solo.onClick = [this] { if (gone()) return; vs.edit.getUndoManager().beginNewTransaction ("Solo"); track->setSolo (! track->isSolo (false)); };
            arm.onClick = [this]
            {
                if (gone()) return;
                auto ins = vs.edit.getEditInputDevices().getDevicesForTargetTrack (*track);
                bool armed = false;
                for (auto* in : ins) armed = armed || in->isRecordingEnabled (track->itemID);
                if (! armed && ins.isEmpty())
                    for (auto* in : vs.edit.getAllInputDevices())
                        if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice && in->getTargets().isEmpty())
                        {
                            [[maybe_unused]] auto r = in->setTarget (track->itemID, true, &vs.edit.getUndoManager(), 0);
                            ins = vs.edit.getEditInputDevices().getDevicesForTargetTrack (*track);
                            break;
                        }
                for (auto* in : ins) in->setRecordingEnabled (track->itemID, ! armed);
            };
            if (tonkori::routing::isBus (*track)) arm.setVisible (false);

            addSend.setButtonText ("+ send");
            addSend.setTooltip ("Send to a bus (pre- or post-fader)");
            addSend.setWantsKeyboardFocus (false);
            addSend.onClick = [this] { showAddSendMenu(); };
            addAndMakeVisible (addSend);

            output.setWantsKeyboardFocus (false);
            output.setTooltip ("Output: master, a bus (subgroup) or hardware outputs");
            output.onClick = [this] { showOutputMenu(); };
            addAndMakeVisible (output);
        }

        addInsert.setButtonText ("+");
        addInsert.setTooltip ("Add insert");
        addInsert.setComponentID (track ? "mixer.addInsert" : "mixer.addInsert.master");
        addInsert.setWantsKeyboardFocus (false);
        addInsert.onClick = [this]
        {
            if (gone()) return;
            if (track) showAddPluginMenu (*track, &addInsert, rebuildLater());
            else showAddMasterPluginMenu (vs.edit, &addInsert, rebuildLater());
        };
        addAndMakeVisible (addInsert);

        if (track == nullptr && vs.loudness != nullptr)
        {
            loudness = std::make_unique<LoudnessMeter> (*vs.loudness, true);
            addAndMakeVisible (*loudness);
        }

        rebuildInserts();
        update();
    }

    te::AudioTrack* getTrack() const { return track; }

    void update()
    {
        if (gone()) return;                       // deleted: the mixer replaces this strip on its next tick
        if (track) name.setText (track->getName(), juce::dontSendNotification);
        else name.setText ("MASTER", juce::dontSendNotification);

        if (auto* vp = volumePlugin())
        {
            if (! fader.isMouseButtonDown()) fader.setValue (vp->getVolumeDb(), juce::dontSendNotification);
            if (! pan.isMouseButtonDown()) pan.setValue (vp->getPan(), juce::dontSendNotification);
            if (! db.isBeingEdited()) db.setText (vp->getVolumeDb() <= -95.0f ? juce::String ("-inf") : juce::String (vp->getVolumeDb(), 1), juce::dontSendNotification);
        }

        if (track)
        {
            mute.setToggleState (track->isMuted (false), juce::dontSendNotification);
            solo.setToggleState (track->isSolo (false), juce::dontSendNotification);
            bool armed = false;
            for (auto* in : vs.edit.getEditInputDevices().getDevicesForTargetTrack (*track)) armed = armed || in->isRecordingEnabled (track->itemID);
            arm.setToggleState (armed, juce::dontSendNotification);
            if (auto* lm = track->getLevelMeterPlugin())
                meter.setSource (vs.meters ? vs.meters->coreFor (&lm->measurer, false) : nullptr, vs.meters);
            else
                meter.setSource (nullptr, vs.meters);
        }
        else if (auto* ctx = vs.edit.getCurrentPlaybackContext())
            meter.setSource (vs.meters ? vs.meters->coreFor (&ctx->masterLevels, true) : nullptr, vs.meters);

        if (pluginSignature() != shownSignature) rebuildInserts();
        else for (auto* sl : inserts) sl->update();          // bypass and open window, as they change
        if (const bool f = track && tonkori::power::isFrozen (*track); f != shownFrozen) { shownFrozen = f; repaint(); }
        if (track)
        {
            if (sendSignature() != shownSends) rebuildSends();
            for (auto* sr : sendSliders) if (! sr->isDragging()) sr->repaint();
            output.setButtonText ("> " + tonkori::routing::currentDestination (*track));
        }
        meter.update();
    }

    void paint (juce::Graphics& g) override
    {
        if (gone()) { g.fillAll (colours::panel); return; }
        const bool sel = track && vs.selection.isSelected (track);
        const bool bus = track && tonkori::routing::isBus (*track);
        material::fill (g, *this, getLocalBounds().reduced (1, 0), sel ? colours::panelHi : (bus ? colours::panel.brighter (0.04f) : colours::panel),
                        colours::schemeName);
        g.setColour (track ? (bus ? colours::warn : colours::trackColourFor (track->getColour(), (int) track->state.getProperty ("tkColourSlot", -1), index)) : colours::accent);
        g.fillRect (1, 0, getWidth() - 2, 3);
        if (track && tonkori::power::isFrozen (*track))
        {
            g.setColour (colours::lightEdge.withAlpha (0.9f));          // frozen: a cold line under the colour band
            g.fillRect (1, 3, getWidth() - 2, 2);
        }
        // the dividers keep an ondulatoire rhythm (La Tourette's glazing), not an even beat
        const float w = track ? material::mullionWeight (index) : 1.0f;
        g.setColour (colours::lineStrong.withMultipliedAlpha (0.45f + 0.55f * w));
        g.fillRect ((float) getWidth() - (w >= 1.0f ? 2.0f : 1.0f), 0.0f, w >= 1.0f ? 2.0f : 1.0f, (float) getHeight());
    }

    void mouseDown (const juce::MouseEvent&) override { if (track) vs.selection.selectOnly (track); }

    /** For the robot: which track a strip shows, by its ID. */
    void tagForRobot() { if (track) { setComponentID ("mixer.strip"); getProperties().set ("track", track->itemID.toString()); } }

    // drag a strip (by its name or its background) sideways: the track moves there on release,
    // in the Arrangement too
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! track || gone() || e.mods.isPopupMenu()) return;
        if (e.eventComponent != this && e.eventComponent != &name) return;
        if (reorder.active || std::abs (e.getDistanceFromDragStartX()) > 8)
        {
            reorder.update (*this, e.getEventRelativeTo (this), false);
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }
    }

    void finishReorder()
    {
        const int to = reorder.finish (*this);
        setMouseCursor (juce::MouseCursor::NormalCursor);
        if (to < 0 || ! track || gone()) return;
        te::AudioTrack::Ptr keep (track.get());
        auto& edit = vs.edit;
        edit.getUndoManager().beginNewTransaction ("Move track");
        if (tonkori::trackorder::moveToIndex (edit, *keep, to))
            tonkori::safety::note ("Move track " + keep->getName() + " to position " + juce::String (to + 1) + " (mixer)");
        // this strip is replaced on the mixer's next tick: nothing after this touches it
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (5, 4);
        r.removeFromTop (2);
        name.setBounds (r.removeFromTop (18));
        r.removeFromTop (3);

        for (auto* b : inserts) { b->setBounds (r.removeFromTop (18)); r.removeFromTop (2); }
        addInsert.setBounds (r.removeFromTop (18));
        r.removeFromTop (4);

        if (track)
        {
            for (auto* sl : sendSliders) { sl->setBounds (r.removeFromTop (16)); r.removeFromTop (2); }
            addSend.setBounds (r.removeFromTop (16));
            r.removeFromTop (3);
            output.setBounds (r.removeFromTop (16));
            r.removeFromTop (3);
        }
        else if (loudness)
        {
            loudness->setBounds (r.removeFromTop (56));
            r.removeFromTop (4);
        }

        auto panRow = r.removeFromTop (30);
        pan.setBounds (panRow.withSizeKeepingCentre (30, 30));
        r.removeFromTop (2);

        if (track)
        {
            auto buttons = r.removeFromBottom (20);
            const int bw = (buttons.getWidth() - 4) / 3;
            mute.setBounds (buttons.removeFromLeft (bw)); buttons.removeFromLeft (2);
            solo.setBounds (buttons.removeFromLeft (bw)); buttons.removeFromLeft (2);
            arm.setBounds (buttons);
            r.removeFromBottom (3);
        }
        db.setBounds (r.removeFromBottom (16));
        meter.setBounds (r.removeFromRight (14).reduced (0, 4));
        r.removeFromRight (2);
        fader.setBounds (r);
    }

private:
    ViewState& vs;
    using Safe = juce::Component::SafePointer<ChannelStrip>;

    /** Rebuilds the insert slots later, if this strip is still there (menus call it after closing). */
    std::function<void()> rebuildLater()
    {
        return [safe = Safe (this)] { if (safe != nullptr && ! safe->gone()) safe->rebuildInserts(); };
    }

    /** The strip's track, held weakly: a track deleted (by an edit, undo, or a new session) reads as
        null at once, while the mixer only rebuilds on its next tick. Null also means the master
        strip, so every path that would fall through to the master checks gone() first. */
    struct TrackHandle
    {
        explicit TrackHandle (te::AudioTrack* t) : ref (t), master (t == nullptr) {}
        te::AudioTrack* get() const { return master ? nullptr : dynamic_cast<te::AudioTrack*> (ref.get()); }
        operator te::AudioTrack*() const { return get(); }
        te::AudioTrack* operator->() const { return get(); }
        te::AudioTrack& operator*() const { return *get(); }
        te::Selectable::WeakRef ref;
        const bool master;
    };
    TrackHandle track;
    int index;
    tonkori::ui::ReorderDrag<ChannelStrip> reorder;
    bool shownFrozen = false;

    bool gone() const { return ! track.master && track.get() == nullptr; }
    juce::Label name, db;
    juce::Slider fader, pan;
    juce::TextButton mute { "M" }, solo { "S" }, arm { "R" }, addInsert, addSend, output;
    juce::OwnedArray<InsertSlot> inserts;
    juce::OwnedArray<SendRow> sendSliders;
    juce::String shownSignature, shownSends;
    std::unique_ptr<LoudnessMeter> loudness;
    BarMeter meter;

    juce::String pluginSignature() const
    {
        juce::String sig;
        for (auto* p : currentPlugins()) sig << p->itemID.toString() << ";";
        return sig;
    }

    juce::String sendSignature() const
    {
        juce::String sig;
        if (track) for (auto& sd : tonkori::routing::sendsOf (*track)) sig << sd.plugin->itemID.toString() << sd.plugin->busNumber.get() << (sd.preFader ? "p" : "") << ";";
        return sig;
    }

    te::AuxSendPlugin* sendPlugin (int i) const
    {
        if (! track) return nullptr;
        auto all = tonkori::routing::sendsOf (*track);
        return i >= 0 && i < (int) all.size() ? all[(size_t) i].plugin : nullptr;
    }

    void rebuildSends()
    {
        sendSliders.clear();
        shownSends = sendSignature();
        if (! track) return;
        auto all = tonkori::routing::sendsOf (*track);
        for (int i = 0; i < (int) all.size() && i < 4; ++i)
        {
            auto* sp = all[(size_t) i].plugin;
            auto* sl = sendSliders.add (new SendRow (*sp, all[(size_t) i].preFader, vs.edit.getUndoManager()));
            sl->onRightClick = [this, i] (const juce::MouseEvent&) { showSendMenu (i); };
            addAndMakeVisible (sl);
        }
        resized();
    }

void showSendMenu (int i)
    {
        auto* sp = sendPlugin (i);
        if (sp == nullptr || ! track || ! juce::isPositiveAndBelow (i, sendSliders.size())) return;
        const bool pre = tonkori::routing::sendsOf (*track)[(size_t) i].preFader;
        juce::PopupMenu m;
        m.addItem (1, "Pre-fader", true, pre);
        m.addItem (2, "Mute send", true, sp->isMute());
        m.addSeparator();
        m.addItem (3, "Remove send");
        te::Plugin::Ptr keep (sp);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (sendSliders[i]), [safe = Safe (this), keep, pre] (int r)
        {
            auto* s2 = dynamic_cast<te::AuxSendPlugin*> (keep.get());
            if (r == 0 || s2 == nullptr || safe == nullptr || safe->track == nullptr) return;
            safe->vs.edit.getUndoManager().beginNewTransaction ("Send");
            if (r == 1) tonkori::routing::setPreFader (*safe->track, *s2, ! pre);
            if (r == 2) s2->setMute (! s2->isMute());
            if (r == 3) s2->deleteFromParent();
            if (safe != nullptr) safe->rebuildSends();
        });
    }

    void showAddSendMenu()
    {
        if (! track) return;
        juce::PopupMenu m;
        auto buses = tonkori::routing::buses (vs.edit);
        int id = 1;
        for (auto* b : buses)
            if (b != track) m.addItem (id + tonkori::routing::busNumberOf (*b), b->getName(), tonkori::routing::findSend (*track, tonkori::routing::busNumberOf (*b)) == nullptr);
        if (! buses.isEmpty()) m.addSeparator();
        m.addItem (1000, "New bus + post-fader send");
        m.addItem (1001, "New bus + pre-fader send");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addSend), [safe = Safe (this)] (int r)
        {
            if (r == 0 || safe == nullptr || safe->track == nullptr) return;
            const te::Selectable::WeakRef weakTrack (safe->track.get());
            auto& edit = safe->vs.edit;
            edit.getUndoManager().beginNewTransaction ("Add send");
            if (r >= 1000)
            {
                // creating the bus adds a track: the mixer may replace this strip
                if (auto* b = tonkori::routing::createBus (edit))
                    if (auto* t = dynamic_cast<te::AudioTrack*> (weakTrack.get()))
                        tonkori::routing::addSend (*t, tonkori::routing::busNumberOf (*b), r == 1001);
            }
            else if (auto* t = dynamic_cast<te::AudioTrack*> (weakTrack.get())) tonkori::routing::addSend (*t, r - 1, false);
            if (safe != nullptr) safe->rebuildSends();
        });
    }

    void showOutputMenu()
    {
        if (! track) return;
        auto dests = tonkori::routing::destinationsFor (*track);
        const auto current = tonkori::routing::currentDestination (*track);
        juce::PopupMenu m, hw;
        for (int i = 0; i < (int) dests.size(); ++i)
        {
            auto& d = dests[(size_t) i];
            if (d.device.isNotEmpty()) hw.addItem (i + 1, d.label.fromFirstOccurrenceOf ("Out: ", false, false), true, current == d.label);
            else m.addItem (i + 1, d.label, true, current == d.label);
        }
        if (hw.getNumItems() > 0) m.addSubMenu ("Hardware outputs", hw);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&output), [safe = Safe (this), dests] (int r)
        {
            if (r <= 0 || r > (int) dests.size() || safe == nullptr || safe->track == nullptr) return;
            safe->vs.edit.getUndoManager().beginNewTransaction ("Track output");
            tonkori::routing::setDestination (*safe->track, dests[(size_t) (r - 1)]);
        });
    }

    te::VolumeAndPanPlugin* volumePlugin() const
    {
        if (gone()) return nullptr;
        return track ? track->getVolumePlugin() : vs.edit.getMasterVolumePlugin().get();
    }

    juce::Array<te::Plugin*> currentPlugins() const
    {
        if (gone()) return {};
        if (track) return userPlugins (*track);
        juce::Array<te::Plugin*> r;
        for (auto* p : vs.edit.getMasterPluginList()) r.add (p);
        return r;
    }

    void rebuildInserts()
    {
        inserts.clear();
        shownSignature = pluginSignature();
        for (auto* p : currentPlugins())
        {
            auto* b = inserts.add (new InsertSlot (*p));
            b->onRightClick = [safe = Safe (this)] (InsertSlot& slot)
            {
                if (safe == nullptr || safe->gone()) return;
                if (auto* pl = slot.getPlugin()) showPluginSlotMenu (*pl, &slot, safe->rebuildLater());
            };
            addAndMakeVisible (b);
            if (inserts.size() >= 6) break;
        }
        resized();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (reorder.active) { finishReorder(); return; }
        if (! e.mods.isPopupMenu()) return;
        if (e.eventComponent == this || e.eventComponent == &name || e.eventComponent == &meter || e.eventComponent == &db)
            showStripMenu();
    }

    /** Right-click on a strip: everything about this channel. Items run after the menu closes,
        when the mixer may have replaced this strip: each goes through a safe pointer. */
    void showStripMenu()
    {
        if (gone()) return;
        const Safe safe (this);
        auto with = [safe] (std::function<void (ChannelStrip&)> f) { return [safe, f] { if (safe != nullptr && ! safe->gone()) f (*safe); }; };
        juce::PopupMenu m;
        m.addSectionHeader (track ? track->getName() : juce::String ("Master"));
        if (track)
        {
            m.addItem ("Rename...", with ([] (ChannelStrip& s) { s.name.showEditor(); }));
            juce::PopupMenu colourMenu;
            for (int i = 0; i < 10; ++i)
                colourMenu.addColouredItem (100 + i, "Colour " + juce::String (i + 1), colours::trackColour (i), true, false, nullptr);
            m.addSubMenu ("Colour", colourMenu);
            m.addSeparator();
            m.addItem ("Mute", true, track->isMuted (false), with ([] (ChannelStrip& s) { s.mute.triggerClick(); }));
            m.addItem ("Solo", true, track->isSolo (false), with ([] (ChannelStrip& s) { s.solo.triggerClick(); }));
            if (arm.isVisible()) m.addItem ("Record arm", with ([] (ChannelStrip& s) { s.arm.triggerClick(); }));
            m.addSeparator();
            m.addItem ("Insert plug-in...", with ([] (ChannelStrip& s) { if (s.vs.insertPluginOn && s.track) s.vs.insertPluginOn (*s.track); }));
            m.addItem ("Add send...", with ([] (ChannelStrip& s) { s.showAddSendMenu(); }));
            m.addItem ("Output...", with ([] (ChannelStrip& s) { s.showOutputMenu(); }));
            m.addSeparator();
            m.addItem ("Freeze (render its plug-ins once, switch them off)", true, tonkori::power::isFrozen (*track), with ([] (ChannelStrip& s)
            {
                if (! s.track || ! s.vs.runCommand) return;
                s.vs.selection.selectOnly (s.track.get());
                s.vs.runCommand ("Freeze Selected Tracks");
            }));
        }
        else
        {
            m.addItem ("Insert plug-in on the master...", with ([] (ChannelStrip& s) { s.addInsert.triggerClick(); }));
            vs.addCommands (m, { "Loudness Meter", "Meter Bridge" });
        }
        m.addSeparator();
        m.addItem ("Fader to 0 dB", with ([] (ChannelStrip& s) { s.vs.edit.getUndoManager().beginNewTransaction ("Fader"); s.fader.setValue (0.0); }));
        m.addItem ("Pan to centre", with ([] (ChannelStrip& s) { s.vs.edit.getUndoManager().beginNewTransaction ("Pan"); s.pan.setValue (0.0); }));
        if (track)
        {
            m.addSeparator();
            m.addItem ("Delete track", with ([] (ChannelStrip& s)
            {
                if (! s.track) return;
                s.vs.edit.getUndoManager().beginNewTransaction ("Delete track");
                te::Selectable::WeakRef ref (s.track.get());
                juce::MessageManager::callAsync ([ref]
                {
                    if (auto* t = dynamic_cast<te::Track*> (ref.get()))     // gone if the session closed meanwhile
                        t->edit.deleteTrack (t);
                });
            }));
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
        {
            if (safe != nullptr && ! safe->gone() && safe->track != nullptr && r >= 100 && r < 110)
            {
                safe->track->setColour (colours::trackColour (r - 100));
                safe->track->state.setProperty ("tkColourSlot", r - 100, nullptr);
                safe->vs.changed();
            }
        });
    }
};

//==============================================================================
Mixer::Mixer (ViewState& v) : vs (v)
{
    addBus.setButtonText ("+ Bus");
    addBus.setTooltip ("New bus (aux) track: an Aux Return you can send to or route tracks into");
    addBus.setWantsKeyboardFocus (false);
    addBus.onClick = [this] { vs.edit.getUndoManager().beginNewTransaction ("New bus"); tonkori::routing::createBus (vs.edit); };
    addAndMakeVisible (addBus);
    viewport.setViewedComponent (&strips, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);
    rebuild();
    startTimerHz (30);
}

Mixer::~Mixer() = default;

void Mixer::paint (juce::Graphics& g)
{
    material::fill (g, *this, getLocalBounds(), colours::bg, colours::schemeName);
    g.setColour (colours::lineStrong);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());
}

void Mixer::rebuild()
{
    channelStrips.clear();
    shown = te::getAudioTracks (vs.edit);
    for (int i = 0; i < shown.size(); ++i)
    {
        strips.addAndMakeVisible (channelStrips.add (new ChannelStrip (vs, shown[i], i)));
        channelStrips.getLast()->tagForRobot();
    }

    if (master == nullptr)
    {
        master = std::make_unique<ChannelStrip> (vs, nullptr, 0);
        addAndMakeVisible (*master);
    }
    resized();
}

void Mixer::resized()
{
    auto r = getLocalBounds().withTrimmedTop (1);
    const int stripW = measure::strip;                                  // 86, blue ladder
    if (master) master->setBounds (r.removeFromRight (stripW + 8).withTrimmedLeft (8));
    addBus.setBounds (r.removeFromRight (54).withSizeKeepingCentre (48, 22).withY (6));
    viewport.setBounds (r);
    strips.setSize (juce::jmax (r.getWidth(), channelStrips.size() * stripW), r.getHeight() - (channelStrips.size() * stripW > r.getWidth() ? 8 : 0));
    for (int i = 0; i < channelStrips.size(); ++i)
        channelStrips[i]->setBounds (i * stripW, 0, stripW, strips.getHeight());
}

void Mixer::timerCallback()
{
    if (! isShowing()) return;
    if (te::getAudioTracks (vs.edit) != shown) rebuild();
    for (auto* s : channelStrips) s->update();
    if (master) master->update();
}
}

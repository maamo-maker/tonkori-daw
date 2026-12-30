#pragma once
// Build 61, music tools (lane C): Window > Clip Launcher. Scenes are rows, tracks are columns. Click a scene's button to
// launch the scene, a filled slot to launch its clip, an empty slot to choose it; right-click a slot for its menu (put
// the selected arrangement clip there, launch, clear). Launches land at the quantisation chosen at the top (a bar by
// default). A slot: an outline when it is empty, the plate when it is stopped, ochre on and off while it waits, lit while it plays.
// An empty slot of an armed track has a ring in it: a click records there, and a second click ends it, both at a launch position.
// An arrow at a slot's end: its clip has a follow action. The wheel moves the grid when it is larger than the window; the pads show
// the part of it that is in view.

#include <JuceHeader.h>
#include "../music/Launcher.h"
#include "LauncherPanels.h"
#include "Theme.h"

namespace tonkori::ui
{
    class ClipLauncherPanel : public juce::Component, public juce::TooltipClient, private juce::Timer
    {
    public:
        struct Hooks
        {
            std::function<te::Edit*()> edit;                  // the session now open
            std::function<te::Clip*()> selectedClip;           // the arrangement clip selected, if any
            std::function<void (te::Clip&)> openClip;          // its editor
            std::function<void (te::Clip&)> showClip;          // selected in the arrangement, and in view
            std::function<launcher::SlotRecorder*()> recorder; // the session's
            launcher::PadLauncher* pads = nullptr;             // what a press does, and the part of the grid in view
        };

        explicit ClipLauncherPanel (Hooks h) : hooks (std::move (h))
        {
            addAndMakeVisible (quantise);
            const auto choices = te::getLaunchQTypeChoices();
            for (int i = 0; i < choices.size(); ++i) quantise.addItem (choices[i], i + 1);
            quantise.onChange = [this] { if (auto* e = hooks.edit()) launcher::setQuantisation (*e, (te::LaunchQType) (quantise.getSelectedId() - 1)); };
            quantise.setTooltip ("Where a launch lands: the next bar, beat, or at once");
            for (auto* b : { &addScene, &stopAll, &backToArrangement, &putSelected, &padsButton }) addAndMakeVisible (b);
            addAndMakeVisible (recordFor);
            for (int i = 0; i < 5; ++i) recordFor.addItem (i == 0 ? juce::String ("Record until stopped") : "Record " + juce::String (1 << (i - 1)) + (i == 1 ? " bar" : " bars"), i + 1);
            recordFor.setSelectedId (hooks.pads != nullptr ? idForBars (hooks.pads->recordBars) : 1, juce::dontSendNotification);
            recordFor.onChange = [this] { if (hooks.pads != nullptr) { hooks.pads->recordBars = recordFor.getSelectedId() <= 1 ? 0.0 : (double) (1 << (recordFor.getSelectedId() - 2)); if (hooks.pads->onChange) hooks.pads->onChange(); } };
            recordFor.setTooltip ("How long an empty slot of an armed track records. A click on the slot begins it and ends it, at the launch position chosen on the left");
            padsButton.setEnabled (hooks.pads != nullptr);
            padsButton.setTooltip ("Launch clips from the pads of a MIDI device");
            padsButton.onClick = [this] { if (hooks.pads != nullptr) juce::CallOutBox::launchAsynchronously (std::make_unique<PadsPanel> (*hooks.pads), padsButton.getScreenBounds(), nullptr); };
            addScene.onClick = [this] { if (auto* e = hooks.edit()) { e->getUndoManager().beginNewTransaction ("Add Scene"); launcher::ensureGrid (*e, launcher::numScenes (*e) + 1); repaint(); } };
            stopAll.onClick = [this] { if (auto* e = hooks.edit()) launcher::stopAll (*e); };
            backToArrangement.onClick = [this] { if (auto* e = hooks.edit()) { launcher::backToArrangement (*e); repaint(); } };
            backToArrangement.setTooltip ("The launcher's clips stop now and every track plays its arrangement again");
            putSelected.onClick = [this] { putSelectedClipInChosenSlot(); };
            putSelected.setTooltip ("The clip selected in the arrangement is in the chosen slot too (click an empty slot to choose it). It is one clip in two places: edit it in either");
            setSize (980, 360);
            startTimerHz (15);
        }

        /** The arrangement's selected clip into the chosen slot (or the first free slot of its track). */
        bool putSelectedClipInChosenSlot (bool asCopy = false)
        {
            auto* e = hooks.edit();
            auto* clip = hooks.selectedClip ? hooks.selectedClip() : nullptr;
            if (e == nullptr || clip == nullptr) return false;
            auto* chosen = chosenTrack.isValid() ? te::findAudioTrackForID (*e, chosenTrack) : nullptr;
            auto* track = chosen != nullptr ? chosen : dynamic_cast<te::AudioTrack*> (clip->getTrack());
            if (track == nullptr || launcher::isSketchTrack (*track)) return false;
            int scene = chosenScene;
            if (chosen == nullptr)
            {
                launcher::ensureGrid (*e, 1);
                scene = 0;
                while (launcher::slot (*track, scene) != nullptr && launcher::slot (*track, scene)->getClip() != nullptr) ++scene;
            }
            e->getUndoManager().beginNewTransaction ("Put Clip in Slot");
            const bool ok = launcher::putInSlot (*clip, *track, std::max (0, scene), asCopy) != nullptr;
            repaint();
            return ok;
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8).removeFromTop (26);
            quantise.setBounds (r.removeFromLeft (130));
            r.removeFromLeft (8);
            addScene.setBounds (r.removeFromLeft (100));
            r.removeFromLeft (6);
            stopAll.setBounds (r.removeFromLeft (80));
            r.removeFromLeft (6);
            backToArrangement.setBounds (r.removeFromLeft (150));
            r.removeFromLeft (6);
            putSelected.setBounds (r.removeFromLeft (180));
            r.removeFromLeft (6);
            recordFor.setBounds (r.removeFromLeft (170));
            r.removeFromLeft (6);
            padsButton.setBounds (r.removeFromLeft (70));
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            auto* e = hooks.edit();
            if (e == nullptr) return;
            if (quantise.getSelectedId() != (int) launcher::quantisation (*e) + 1) quantise.setSelectedId ((int) launcher::quantisation (*e) + 1, juce::dontSendNotification);
            const auto tracks = launcher::gridTracks (*e);
            const int scenes = launcher::numScenes (*e);
            const auto area = gridArea();
            std::set<juce::String> arranged;                 // the clips of the arrangement that are in the launcher too
            for (auto* t : tracks) for (auto* cl : t->getClips()) if (same::isShared (*cl)) arranged.insert (cl->state[same::prop].toString());
            g.setFont (font (12.0f));
            keepInView (tracks.size(), scenes);
            auto* recorder = hooks.recorder ? hooks.recorder() : nullptr;
            std::vector<bool> armed;
            for (auto* t : tracks) armed.push_back (! launcher::armedInputs (*t).empty());
            // the part of the grid outside the window: the names stay, what is under them moves
            const juce::Graphics::ScopedSaveState whole (g);
            g.reduceClipRegion (area);
            for (int c = firstTrack(); c < tracks.size(); ++c)
            {
                // the track's name over its colour, as in the arrangement
                const auto head = cell (c, -1);
                g.setColour (tracks[c]->getColour().withAlpha (0.9f));
                g.fillRect (head.toFloat().removeFromBottom (1.5f).reduced (2.0f, 0.0f));
                g.setColour (colours::text);
                g.drawText (tracks[c]->getName(), head.reduced (4, 2), juce::Justification::centredLeft);
            }
            for (int s = firstScene(); s < scenes; ++s)
            {
                const auto b = sceneButton (s);
                g.setColour (over == std::make_pair (-1, s) ? colours::panelHi.interpolatedWith (colours::text, 0.08f) : colours::panelHi);
                g.fillRoundedRectangle (b.toFloat(), 3.0f);
                g.setColour (colours::textDim);
                triangle (g, b.toFloat().removeFromLeft (20.0f).withSizeKeepingCentre (7.0f, 8.0f));
                g.setColour (colours::text);
                g.drawText (launcher::sceneName (*e, s), b.withTrimmedLeft (20).reduced (2), juce::Justification::centredLeft);
                for (int c = firstTrack(); c < tracks.size(); ++c)
                {
                    const auto r = cell (c, s).reduced (2).toFloat();
                    const int state = launcher::slotState (*tracks[c], s);
                    const bool waiting = state == 2 || state == 4, lit = waiting && (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
                    const bool pointed = over == std::make_pair (c, s);
                    auto* sl = launcher::slot (*tracks[c], s);
                    auto* cl = sl != nullptr ? sl->getClip() : nullptr;
                    const auto rec = recorder != nullptr && sl != nullptr ? recorder->stateOf (sl->itemID) : launcher::SlotRecorder::State::none;
                    if (rec != launcher::SlotRecorder::State::none)
                    {
                        // recording: the record colour, on and off until it begins and once it has been asked to end
                        const bool full = rec == launcher::SlotRecorder::State::recording || (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
                        g.setColour (full ? colours::record : colours::record.withMultipliedAlpha (0.35f));
                        g.fillRoundedRectangle (r, 3.0f);
                        g.setColour (full ? colours::bg : colours::text);
                        g.drawText (rec == launcher::SlotRecorder::State::waiting ? juce::String ("Waiting") : barsAndBeats (*e, recorder->beatsOf (sl->itemID)), r.reduced (7.0f, 2.0f), juce::Justification::centredLeft);
                        continue;
                    }
                    // empty: an outline; stopped: the plate; waiting: ochre, on and off; playing: the light of something that runs
                    if (cl == nullptr)
                    {
                        g.setColour (pointed ? colours::lineStrong : colours::line);
                        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
                        if (armed[(size_t) c])          // a click records here
                        {
                            const auto ring = r.withSizeKeepingCentre (9.0f, 9.0f);
                            g.setColour (colours::record.withMultipliedAlpha (pointed ? 1.0f : 0.7f));
                            if (pointed) g.fillEllipse (ring); else g.drawEllipse (ring.reduced (0.5f), 1.2f);
                        }
                    }
                    else
                    {
                        g.setColour (state == 3 ? colours::play : lit ? colours::warn : pointed ? colours::panelHi.interpolatedWith (colours::text, 0.08f) : colours::panelHi);
                        g.fillRoundedRectangle (r, 3.0f);
                        g.setColour (cl->getColour());
                        g.fillRect (r.withWidth (2.5f).reduced (0.0f, 3.0f));
                        const auto ink = state == 3 || lit ? colours::bg : colours::text;
                        auto text = r.reduced (7.0f, 2.0f);
                        // one clip in two places: two linked dots at its right end
                        if (const auto id = cl->state[same::prop].toString(); id.isNotEmpty() && arranged.count (id) > 0)
                        {
                            const auto m2 = text.removeFromRight (12.0f).withSizeKeepingCentre (10.0f, 4.0f);
                            g.setColour (ink.withMultipliedAlpha (0.75f));
                            g.fillEllipse (m2.withWidth (4.0f)); g.fillEllipse (m2.withLeft (m2.getRight() - 4.0f));
                            g.fillRect (m2.withSizeKeepingCentre (4.0f, 1.0f));
                        }
                        // it goes on to something by itself: an arrow
                        if (launcher::follow::get (*cl).isOn())
                        {
                            const auto a = text.removeFromRight (11.0f).withSizeKeepingCentre (8.0f, 7.0f);
                            juce::Path p;
                            p.startNewSubPath (a.getX(), a.getCentreY()); p.lineTo (a.getRight(), a.getCentreY());
                            p.startNewSubPath (a.getRight() - 3.0f, a.getY()); p.lineTo (a.getRight(), a.getCentreY()); p.lineTo (a.getRight() - 3.0f, a.getBottom());
                            g.setColour (ink.withMultipliedAlpha (0.75f));
                            g.strokePath (p, juce::PathStrokeType (1.2f));
                        }
                        g.setColour (ink);
                        g.drawText (cl->getName(), text, juce::Justification::centredLeft);
                    }
                    if (chosenTrack == tracks[c]->itemID && chosenScene == s) { g.setColour (colours::text); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.5f); }
                }
            }
            if (scenes == 0 || tracks.isEmpty())
            {
                g.setColour (colours::textFaint);
                g.drawText (tracks.isEmpty() ? "The session has no tracks yet" : "Add Scene makes the first row", area, juce::Justification::centred);
            }
        }

        void mouseMove (const juce::MouseEvent& m) override
        {
            auto now = std::make_pair (-2, -2);
            if (auto* e = hooks.edit())
            {
                const int tracks = launcher::gridTracks (*e).size();
                for (int s = firstScene(); s < launcher::numScenes (*e); ++s)
                {
                    if (sceneButton (s).contains (m.getPosition())) now = { -1, s };
                    for (int c = firstTrack(); c < tracks; ++c) if (cell (c, s).contains (m.getPosition())) now = { c, s };
                }
            }
            if (now != over) { over = now; repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override { over = { -2, -2 }; repaint(); }

        void mouseWheelMove (const juce::MouseEvent& m, const juce::MouseWheelDetails& w) override
        {
            auto* e = hooks.edit();
            if (e == nullptr || hooks.pads == nullptr) return;
            const bool sideways = std::abs (w.deltaX) > std::abs (w.deltaY) || m.mods.isShiftDown();
            wheel += (sideways ? (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) : w.deltaY) * 8.0f;
            const int step = (int) wheel;
            if (step == 0) return;
            wheel -= (float) step;
            (sideways ? hooks.pads->firstTrack : hooks.pads->firstScene) -= step;
            keepInView (launcher::gridTracks (*e).size(), launcher::numScenes (*e));
            repaint();
        }

        juce::String getTooltip() override
        {
            const auto p = getMouseXYRelative();
            auto* e = hooks.edit();
            if (e == nullptr) return {};
            const auto tracks = launcher::gridTracks (*e);
            for (int s = firstScene(); s < launcher::numScenes (*e); ++s)
                for (int c = firstTrack(); c < tracks.size(); ++c)
                    if (cell (c, s).contains (p))
                        if (auto* sl = launcher::slot (*tracks[c], s); sl != nullptr && sl->getClip() != nullptr)
                            if (const auto f = launcher::follow::get (*sl->getClip()); f.isOn()) return launcher::follow::describe (f);
            return {};
        }

        void mouseDown (const juce::MouseEvent& m) override
        {
            auto* e = hooks.edit();
            if (e == nullptr) return;
            const auto tracks = launcher::gridTracks (*e);
            for (int s = firstScene(); s < launcher::numScenes (*e); ++s)
            {
                if (sceneButton (s).contains (m.getPosition())) { launcher::launchScene (*e, s); return; }
                for (int c = firstTrack(); c < tracks.size(); ++c)
                    if (cell (c, s).contains (m.getPosition()))
                    {
                        auto* sl = launcher::slot (*tracks[c], s);
                        const bool filled = sl != nullptr && sl->getClip() != nullptr;
                        if (m.mods.isPopupMenu())
                        {
                            // (the menu stays open while anything may happen to the session: it keeps numbers, not pointers)
                            juce::PopupMenu menu;
                            const auto id = tracks[c]->itemID;
                            const bool chosen = hooks.selectedClip && hooks.selectedClip() != nullptr;
                            auto* there = filled ? sl->getClip() : nullptr;
                            auto at = [this, id, s]() -> te::ClipSlot*
                            {
                                auto* ed = hooks.edit();
                                auto* t = ed != nullptr ? te::findAudioTrackForID (*ed, id) : nullptr;
                                return t != nullptr ? launcher::slot (*t, s) : nullptr;
                            };
                            menu.addItem ("Put Selected Clip Here", chosen, false, [this, id, s] { chosenTrack = id; chosenScene = s; putSelectedClipInChosenSlot(); });
                            menu.addItem ("Put a Copy Here", chosen, false, [this, id, s] { chosenTrack = id; chosenScene = s; putSelectedClipInChosenSlot (true); });
                            menu.addSeparator();
                            menu.addItem ("Launch", filled, false, [this, id, s] { if (auto* ed = hooks.edit()) if (auto* t = te::findAudioTrackForID (*ed, id)) launcher::launchSlot (*t, s); });
                            menu.addItem ("Record Here", ! filled && recorderNow() != nullptr && ! launcher::armedInputs (*tracks[c]).empty(), false, [this, id, s] { recordInto (id, s); });
                            menu.addItem ("Follow Action...", filled, there != nullptr && launcher::follow::get (*there).isOn(), [this, at, box = localAreaToGlobal (cell (c, s))]
                                          { if (auto* sl2 = at()) if (auto* cl = sl2->getClip()) juce::CallOutBox::launchAsynchronously (std::make_unique<FollowActionPanel> (*cl), box, nullptr); });
                            menu.addItem ("Edit...", filled && hooks.openClip != nullptr, false, [this, at] { if (auto* sl2 = at()) if (auto* cl = sl2->getClip()) hooks.openClip (*cl); });
                            menu.addItem ("Show in the Arrangement", there != nullptr && inArrangement (*there) != nullptr && hooks.showClip != nullptr, false,
                                          [this, at] { if (auto* sl2 = at()) if (auto* cl = sl2->getClip()) if (auto* a2 = inArrangement (*cl)) hooks.showClip (*a2); });
                            menu.addItem ("Make It a Clip of Its Own", there != nullptr && ! same::others (*there).empty(), false, [this, at]
                                          { if (auto* sl2 = at()) if (auto* cl = sl2->getClip()) { auto& um = cl->edit.getUndoManager(); um.beginNewTransaction ("Make Clip Its Own"); same::separate (*cl, &um); repaint(); } });
                            menu.addSeparator();
                            menu.addItem ("Clear Slot", filled, false, [this, at]
                                          { if (auto* sl2 = at()) if (auto* cl = sl2->getClip()) { cl->edit.getUndoManager().beginNewTransaction ("Clear Slot"); cl->removeFromParent(); repaint(); } });
                            menu.showMenuAsync (juce::PopupMenu::Options());
                            return;
                        }
                        auto* rec = recorderNow();
                        if (rec != nullptr && sl != nullptr && rec->stateOf (sl->itemID) != launcher::SlotRecorder::State::none) rec->stop (sl->itemID);
                        else if (filled) launcher::launchSlot (*tracks[c], s);
                        else if (rec != nullptr && ! launcher::armedInputs (*tracks[c]).empty()) recordInto (tracks[c]->itemID, s);
                        else { chosenTrack = tracks[c]->itemID; chosenScene = s; }
                        repaint();
                        return;
                    }
            }
        }

        te::EditItemID chosenTrack;
        int chosenScene = 0;

        /** Presses Back to Arrangement (as the robot does), at once. */
        void pressBackToArrangement() { if (backToArrangement.onClick) backToArrangement.onClick(); }

        /** Where a slot is drawn, for the robot. */
        juce::Rectangle<int> slotBounds (int track, int scene) const { return cell (track, scene); }

        /** Records into an empty slot, as a click on it does. */
        bool recordInto (te::EditItemID trackID, int scene)
        {
            auto* e = hooks.edit();
            auto* t = e != nullptr ? te::findAudioTrackForID (*e, trackID) : nullptr;
            auto* rec = recorderNow();
            if (t == nullptr || rec == nullptr) return false;
            const auto r = rec->record (*t, scene, hooks.pads != nullptr ? hooks.pads->recordBars : 0.0);
            if (hooks.pads != nullptr) hooks.pads->report (r);
            repaint();
            return r.wasOk();
        }

    private:
        Hooks hooks;
        juce::ComboBox quantise, recordFor;
        juce::TextButton addScene { "Add Scene" }, stopAll { "Stop All" }, backToArrangement { "Back to Arrangement" },
                         putSelected { "Put Selected Clip in Slot" }, padsButton { "Pads..." };
        float wheel = 0.0f;

        launcher::SlotRecorder* recorderNow() const { return hooks.recorder ? hooks.recorder() : nullptr; }
        static int idForBars (double bars) { for (int i = 1; i < 5; ++i) if (std::abs (bars - (1 << (i - 1))) < 1.0e-6) return i + 1; return 1; }
        int firstTrack() const { return hooks.pads != nullptr ? hooks.pads->firstTrack : 0; }
        int firstScene() const { return hooks.pads != nullptr ? hooks.pads->firstScene : 0; }

        /** The grid moves no further than its last track and scene. */
        void keepInView (int tracks, int scenes)
        {
            if (hooks.pads == nullptr) return;
            const auto a = gridArea();
            const int across = std::max (1, (a.getWidth() - 116) / 118), down = std::max (1, (a.getHeight() - 22) / 30);
            hooks.pads->firstTrack = juce::jlimit (0, std::max (0, tracks - across), hooks.pads->firstTrack);
            hooks.pads->firstScene = juce::jlimit (0, std::max (0, scenes - down), hooks.pads->firstScene);
        }

        /** "2.3": in the third beat of the second bar. */
        static juce::String barsAndBeats (te::Edit& e, double beats)
        {
            const int n = std::max (1, e.tempoSequence.getTimeSigAt (e.getTransport().getPosition()).numerator.get()), b = (int) std::floor (beats + 1.0e-6);
            return juce::String (b / n + 1) + "." + juce::String (b % n + 1);
        }

        juce::Rectangle<int> gridArea() const { return getLocalBounds().reduced (8).withTrimmedTop (34); }
        juce::Rectangle<int> sceneButton (int s) const { auto a = gridArea(); return { a.getX(), a.getY() + 22 + (s - firstScene()) * 30, 110, 28 }; }
        juce::Rectangle<int> cell (int c, int s) const
        {
            auto a = gridArea();
            const int x = a.getX() + 116 + (c - firstTrack()) * 118;
            return s < 0 ? juce::Rectangle<int> (x, a.getY(), 116, 20) : juce::Rectangle<int> (x, a.getY() + 22 + (s - firstScene()) * 30, 116, 28);
        }

        te::Edit* lastEdit = nullptr;
        std::pair<int, int> over { -2, -2 };                   // the column and scene under the mouse (-1: the scene's name)

        static void triangle (juce::Graphics& g, juce::Rectangle<float> r)
        {
            juce::Path p;
            p.addTriangle (r.getX(), r.getY(), r.getRight(), r.getCentreY(), r.getX(), r.getBottom());
            g.fillPath (p);
        }

        /** The place in the arrangement of a slot's clip, when it has one. */
        static te::Clip* inArrangement (te::Clip& c)
        {
            for (auto* o : same::others (c)) if (o->getClipSlot() == nullptr) return o;
            return nullptr;
        }

        void timerCallback() override
        {
            if (auto* e = hooks.edit(); e != lastEdit) { lastEdit = e; chosenTrack = {}; chosenScene = 0; }     // another session: its tracks
            repaint();
        }
    };
}

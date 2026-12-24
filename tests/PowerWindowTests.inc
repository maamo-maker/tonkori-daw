// Included by EngineSelfTest.cpp. Group 209: Window > Power keeps a click. Written before the change.
// Found on 23 Dec 2026 by the menus robot on the build Mac: "Unfreeze from the Power window's button: still frozen". The window
// sorts its tracks by processor load four times a second, and made every Freeze button again when the order changed: a button
// pressed at that moment was deleted with its click, and the row under the pointer could become another track's.

#include "../src/ui/PowerPanel.h"

namespace powerwindowtest
{
    inline juce::Button* buttonFor (juce::Component& panel, te::EditItemID id)
    {
        for (auto* c : panel.getChildren())
            if (c->getComponentID() == "power.freeze" && c->getProperties()["track"].toString() == id.toString())
                return dynamic_cast<juce::Button*> (c);
        return nullptr;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("power-window.tki"));
        edit->ensureNumberOfAudioTracks (3);
        auto tracks = te::getAudioTracks (*edit);
        for (int i = 0; i < 3; ++i) tracks[i]->setName ("Track " + juce::String (i + 1));
        const auto first = tracks[0]->itemID, second = tracks[1]->itemID, third = tracks[2]->itemID;

        juce::PropertiesFile::Options o; o.applicationName = "power-window-test";
        juce::PropertiesFile props (dir.getChildFile ("power-window.settings"), o);
        juce::Array<te::EditItemID> asked;
        tonkori::ui::PowerPanel::Host host;
        host.edit = [&] { return edit.get(); };
        host.setFrozen = [&] (te::AudioTrack& t, bool) { asked.add (t.itemID); };
        tonkori::ui::PowerPanel panel (engine, props, host);

        // the order changes while a click is on its way (the load changes it in the app; here the tracks are moved)
        const auto toTop = [&] (te::EditItemID id) { if (auto* t = te::findTrackForID (*edit, id)) edit->moveTrack (t, te::TrackInsertPoint (nullptr, nullptr)); panel.refresh(); };
        auto* b = buttonFor (panel, second);
        if (b != nullptr) b->triggerClick();
        toTop (third);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        check (asked.size() == 1 && asked[0] == second, "Window > Power: a click on Freeze is kept when the tracks change places at that moment, and is for the track it was made on"
                                                            + juce::String (asked.isEmpty() ? " (it was lost)" : ""));

        // under the pointer, the rows stay where they are
        b = buttonFor (panel, first);
        const auto before = b != nullptr ? b->getBounds() : juce::Rectangle<int>();
        const auto pointer = panel.pointerOnButton;
        panel.pointerOnButton = [] { return true; };
        toTop (second);
        const bool stayed = b != nullptr && buttonFor (panel, first) == b && b->getBounds() == before;
        panel.pointerOnButton = pointer;                         // it leaves; the button clicked above must not hold them either
        toTop (first);
        const bool sorted = buttonFor (panel, first) != nullptr && buttonFor (panel, first)->getY() < buttonFor (panel, second)->getY() && buttonFor (panel, second)->getY() < buttonFor (panel, third)->getY();
        check (stayed && sorted, juce::String ("While the pointer is on a Freeze button the rows keep their places, and are sorted again when it leaves") + (stayed ? "" : " (they moved)") + (sorted ? "" : " (not sorted after)"));

        // a track that goes takes its row, held or not
        b = buttonFor (panel, first);
        panel.pointerOnButton = [] { return true; };
        if (auto* t = te::findTrackForID (*edit, third)) edit->deleteTrack (t);
        panel.refresh();
        check (buttonFor (panel, third) == nullptr && buttonFor (panel, first) == b && buttonFor (panel, second) != nullptr, "and a deleted track's row goes, even then");
    }
}

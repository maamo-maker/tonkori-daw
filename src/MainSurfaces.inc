//==============================================================================
// Build 56: control surfaces (HUI, Mackie Control and its Extender) over MIDI. Transport > Control Surfaces...
// sets them up (kept in the app's settings, "tkSurfaces"); they follow the session that is open. Included by
// MainComponent.cpp.

#include "../tests/SurfaceEmulators.h"       // the robot's Mackie Control (src/testing/RobotSurfaces.inc)

void MainComponent::setUpSurfaces()
{
    surfaceManager = std::make_unique<tonkori::surfaces::Manager>();
    surfaceManager->makeHost = [this]
    {
        namespace sf = tonkori::surfaces;
        sf::Surface::Host h;
        h.transport = [this] (sf::Button b)
        {
            switch (b)
            {
                case sf::Button::play:         commandManager.invokeDirectly (Cmd::playStop, true); break;
                case sf::Button::stop:         commandManager.invokeDirectly (Cmd::stopOnly, true); break;
                case sf::Button::record:       commandManager.invokeDirectly (Cmd::record, true); break;
                case sf::Button::rewind:       commandManager.invokeDirectly (Cmd::shuttleBack4, true); break;
                case sf::Button::fastForward:  commandManager.invokeDirectly (Cmd::shuttleFwd4, true); break;
                case sf::Button::returnToZero: commandManager.invokeDirectly (Cmd::insertMarkerToStart, true); break;
                case sf::Button::loop:         if (edit != nullptr) edit->getTransport().looping = ! edit->getTransport().looping.get(); break;
                default: break;
            }
        };
        h.transportLit = [this] (sf::Button b)
        {
            if (edit == nullptr) return false;
            auto& t = edit->getTransport();
            switch (b)
            {
                case sf::Button::play:   return t.isPlaying();
                case sf::Button::stop:   return ! t.isPlaying();
                case sf::Button::record: return t.isRecording();
                case sf::Button::loop:   return t.looping.get();
                default: return false;
            }
        };
        h.select = [this] (te::AudioTrack& t) { selectionManager.selectOnly (&t); };
        return h;
    };
    applySurfaces (tonkori::surfaces::Config::listFromText (props().getValue ("tkSurfaces")));
}

juce::StringArray MainComponent::applySurfaces (const std::vector<tonkori::surfaces::Config>& list)
{
    if (surfaceManager == nullptr) return {};
    return surfaceManager->apply (list, edit.get());
}

void MainComponent::showSurfaces()
{
    if (hideIfShowing (surfacesWindow.get())) return;
    if (surfacesWindow == nullptr)
    {
        tonkori::ui::SurfacesPanel::Host h;
        h.load = [this] { return tonkori::surfaces::Config::listFromText (props().getValue ("tkSurfaces")); };
        h.apply = [this] (const std::vector<tonkori::surfaces::Config>& list)
        {
            props().setValue ("tkSurfaces", tonkori::surfaces::Config::listToText (list));
            props().saveIfNeeded();
            auto report = applySurfaces (list);
            if (report.isEmpty()) report.add ("No surfaces set up: Add Surface, choose its protocol and MIDI ports, then Apply.");
            return report;
        };
        surfacesWindow = std::make_unique<ToolWindow> ("Control Surfaces", new tonkori::ui::SurfacesPanel (std::move (h)), true, commandManager.getKeyMappings());
    }
    surfacesWindow->setVisible (true);
    surfacesWindow->toFront (true);
}

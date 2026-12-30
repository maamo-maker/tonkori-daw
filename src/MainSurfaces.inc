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
        h.selectedTrack = [this]() -> te::Track* { return edit != nullptr ? getSelectedTracks().getFirst() : nullptr; };
        h.time = [this]
        {
            // the app's own counter: timecode, or bars and beats (minutes and samples are shown as timecode)
            sf::Time t;
            if (edit == nullptr || view == nullptr) return t;
            const auto at = edit->getTransport().isPlaying() || edit->getTransport().isUserDragging() ? edit->getTransport().getPosition() : insertMarker();
            if (view->timeFormat == tonkori::ui::TimeFormat::barsBeats)
            {
                const auto bb = edit->tempoSequence.toBarsAndBeats (at);
                t.kind = sf::Time::Kind::beats;
                t.parts = { bb.bars + 1, bb.getWholeBeats() + 1, juce::roundToInt (bb.getFractionalBeats().inBeats() * 960.0) % 960, 0 };
            }
            else
            {
                const auto f = tonkori::tc::fieldsAt (*edit, at);
                t.kind = sf::Time::Kind::timecode;
                t.parts = { f.h, f.m, f.s, f.f };
                t.negative = f.negative;
            }
            return t;
        };
        h.switchTime = [this]
        {
            if (view == nullptr) return;
            using F = tonkori::ui::TimeFormat;
            view->timeFormat = view->timeFormat == F::barsBeats ? F::timecode : F::barsBeats;
            view->changed();
        };
        h.jog = [this] (int steps, bool scrub) { jog (steps, scrub); };
        h.shuttle = [this] (double speed)
        {
            if (edit == nullptr) return;
            if (shuttle == nullptr) shuttle = std::make_unique<tonkori::scrub::Shuttle> (edit->getTransport());
            const bool ran = shuttle->isRunning();
            shuttle->start (speed);
            if (ran && speed == 0.0) setInsertMarker (edit->getTransport().getPosition());
        };
        return h;
    };
    applySurfaces (tonkori::surfaces::Config::listFromText (props().getValue ("tkSurfaces")));
}

/** The wheel: the cursor goes by the Nudge step, and the playhead with it while playing; scrubbing, by 1/25 s, and is heard. */
void MainComponent::jog (int steps, bool scrub)
{
    if (edit == nullptr || steps == 0 || takeHoldsPlayhead()) return;
    if (shuttle != nullptr) shuttle->stop();
    if (scrub)
    {
        if (jogWheel == nullptr) jogWheel = std::make_unique<tonkori::scrub::Wheel> (edit->getTransport());
        if (! jogWheel->isActive() && ! edit->getTransport().isPlaying()) edit->getTransport().setPosition (insertMarker());
        setInsertMarker (jogWheel->by (steps));
        return;
    }
    auto& t = edit->getTransport();
    auto at = t.isPlaying() ? t.getPosition() : insertMarker();
    for (int i = 0; i < juce::jmin (64, std::abs (steps)); ++i)
    {
        const auto step = nudgeStep (at);
        at = steps > 0 ? at + step : std::max (te::TimePosition(), at - step);
    }
    locateLive (at);
    if (arrange) arrange->showTime (insertMarker());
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

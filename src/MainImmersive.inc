// Included by MainComponent.cpp. Tonkori Immersive's commands (Build 53): Track > Tonkori Immersive and
// Track > Tonkori Immersive > Tonkori Immersive Monitor. The engine side is src/immersive/ImmersivePlugins.h.

#include "immersive/AmbisonicBed.h"

namespace ie = tonkori::immersive::engine;

void MainComponent::makeImmersiveObjects()
{
    if (edit == nullptr) return;
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Make Object");
    int n = 0;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ! (bool) at->state.getProperty (ie::busProp, false))
        {
            if (tonkori::immersive::scene::objects (*edit).size() >= tonkori::immersive::defaultObjectLimit)
            { statusBar.flashMessage ("Tonkori Immersive: " + juce::String (tonkori::immersive::defaultObjectLimit) + " objects is the limit"); break; }
            tonkori::immersive::ObjectMeta m;
            m.position.cartesian = true;
            if (auto* old = ie::rendererOn<ie::BedPlugin> (*at)) old->deleteFromParent();
            if (auto* old = ie::rendererOn<ie::AmbisonicBedPlugin> (*at)) old->deleteFromParent();
            ie::makeObject (*edit, *at, m, &um);
            ++n;
        }
    if (n == 0) { statusBar.flashMessage ("Select the tracks to make objects"); return; }
    edit->restartPlayback();
    statusBar.flashMessage (juce::String (n) + (n == 1 ? " object" : " objects") + ", playing to the speaker bus (Tonkori Immersive). Its X, Y, Z and Size are automation lanes");
    if (view) view->changed();
}

void MainComponent::makeImmersiveBed (int presetIndex)
{
    if (edit == nullptr || presetIndex < 0 || presetIndex >= (int) tonkori::immersive::presets().size()) return;
    const auto& layout = tonkori::immersive::presets()[(size_t) presetIndex];
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Make Bed");
    int n = 0;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ! (bool) at->state.getProperty (ie::busProp, false))
        {
            if (auto* old = ie::rendererOn<ie::ObjectPlugin> (*at)) old->deleteFromParent();
            if (auto* old = ie::rendererOn<ie::AmbisonicBedPlugin> (*at)) old->deleteFromParent();
            ie::makeBed (*edit, *at, layout.id, &um);
            ++n;
        }
    if (n == 0) { statusBar.flashMessage ("Select the tracks to make beds"); return; }
    edit->restartPlayback();
    statusBar.flashMessage (juce::String (n) + (n == 1 ? " bed" : " beds") + " in " + layout.name + " (" + juce::String (layout.channels()) + " channels), playing to the speaker bus");
    if (view) view->changed();
}

void MainComponent::removeFromImmersive()
{
    if (edit == nullptr) return;
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Remove from Tonkori Immersive");
    int n = 0;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t))
        {
            bool was = false;
            if (auto* o = ie::rendererOn<ie::ObjectPlugin> (*at)) { o->deleteFromParent(); was = true; }
            if (auto* b = ie::rendererOn<ie::BedPlugin> (*at)) { b->deleteFromParent(); was = true; }
            if (auto* a = ie::rendererOn<ie::AmbisonicBedPlugin> (*at)) { a->deleteFromParent(); was = true; }
            if (! was) continue;
            tonkori::immersive::scene::remove (*edit, at->itemID, &um);
            at->getOutput().setOutputToDefaultDevice (false);
            ++n;
        }
    edit->restartPlayback();
    statusBar.flashMessage (n == 0 ? juce::String ("No selected track is an object, a bed or an ambisonic bed") : juce::String (n) + " track(s) play to the master again");
    if (view) view->changed();
}

juce::StringArray MainComponent::immersiveOutputs()
{
    juce::StringArray names;
    for (auto* d : engine.getDeviceManager().getWaveOutputDevices())
        if (d != nullptr && d->isEnabled()) names.add (d->getName());
    return names;
}

void MainComponent::setImmersiveOutput (const juce::String& deviceName)
{
    if (edit == nullptr) return;
    auto* bus = ie::ensureSpeakerBus (*edit, &edit->getUndoManager());
    if (bus == nullptr) return;
    const int channels = tonkori::immersive::scene::outputLayout (*edit).channels();
    auto& dm = engine.getDeviceManager();
    for (auto* d : dm.getWaveOutputDevices())
        if (d != nullptr && d->getName() == deviceName)
        {
            dm.setDeviceNumChannels (*d, (uint32_t) channels);              // that output and the channels after it
            break;
        }
    // the device's name may have changed with its width: find it again by its first channel
    juce::String chosen = deviceName, id;
    for (auto* d : dm.getWaveOutputDevices())
        if (d != nullptr && (d->getName() == deviceName || d->getName().startsWith (deviceName.upToFirstOccurrenceOf (" ", false, false))))
        { chosen = d->getName(); id = d->getDeviceID(); break; }
    if (id.isEmpty()) { statusBar.flashMessage ("Tonkori Immersive: no output named " + deviceName); return; }
    bus->getOutput().setOutputToDeviceID (id);
    edit->restartPlayback();
    statusBar.flashMessage ("Tonkori Immersive: the speaker bus plays to " + chosen + " (" + juce::String (channels) + " channels)");
}

void MainComponent::showImmersiveMonitor()
{
    if (edit == nullptr) return;
    if (immersiveWindow == nullptr)
    {
        tonkori::ui::ImmersiveMonitorPanel::Host h;
        h.edit = [this] { return edit.get(); };
        h.outputs = [this] { return immersiveOutputs(); };
        h.currentOutput = [this]
        {
            auto* bus = edit != nullptr ? ie::speakerBus (*edit) : nullptr;
            return bus != nullptr ? bus->getOutput().getOutputName() : juce::String();
        };
        h.setOutput = [this] (const juce::String& n) { setImmersiveOutput (n); };
        h.changed = [this] { if (edit) edit->restartPlayback(); };
        ie::ensureSpeakerBus (*edit, nullptr);
        immersiveWindow = std::make_unique<ToolWindow> ("Tonkori Immersive", new tonkori::ui::ImmersiveMonitorPanel (h), true, commandManager.getKeyMappings());
    }
    immersiveWindow->setVisible (! immersiveWindow->isVisible());
}

// Included by MainComponent.cpp. Tonkori Immersive, phase 4 (Build 54, main line): the panner. Track > Tonkori
// Immersive > Panner... opens the selected object's panner (the Object plug-in's own window, so double-clicking the
// plug-in opens it too). The window is src/ui/ImmersivePanner.h; the model, src/immersive/Panner.h.

#include "ui/ImmersivePanner.h"

void MainComponent::installImmersivePanner()
{
    ie::ObjectPlugin::editorFactory = [] (ie::ObjectPlugin& o) -> std::unique_ptr<te::Plugin::EditorComponent>
    {
        return std::make_unique<tonkori::ui::ImmersivePanner> (o);
    };
    tonkori::ui::ImmersivePanner::helperRange = [this] (te::Edit& e)
    {
        if (edit.get() == &e && view && view->timeSelection && view->timeSelection->getLength() > te::TimeDuration()) return *view->timeSelection;
        const auto from = e.getTransport().getPosition();
        return te::TimeRange (from, from + te::TimeDuration::fromSeconds (8.0));
    };
}

void MainComponent::showImmersivePanner()
{
    if (edit == nullptr) return;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t))
            if (auto* o = ie::rendererOn<ie::ObjectPlugin> (*at))
            {
                o->showWindowExplicitly();
                return;
            }
    statusBar.flashMessage ("Select an object track (Track > Tonkori Immersive > Make Object) to open its panner");
}

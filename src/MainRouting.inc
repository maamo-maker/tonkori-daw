// Included by MainComponent.cpp. Window > Routing (ui/RoutingWindow.h): which track goes where, on one sheet.

#include "ui/RoutingWindow.h"

void MainComponent::showRouting()
{
    if (hideIfShowing (routingWindow.get())) return;
    if (routingWindow == nullptr)
    {
        tonkori::ui::RoutingPanel::Hooks h;
        h.edit = [this] { return edit.get(); };
        h.show = [this] (te::AudioTrack& t) { selectionManager.selectOnly (&t); };
        h.changed = [this] { if (view != nullptr) view->changed(); };
        routingWindow = std::make_unique<ToolWindow> ("Routing", new tonkori::ui::RoutingPanel (h), true, commandManager.getKeyMappings());
    }
    routingWindow->setVisible (true);
    routingWindow->toFront (true);
}

// Included by MainComponent.cpp. Build 67, branch 2: the mixer's commands. Window > Mixer Layout folds the bands,
// widens the strips and folds their inserts and sends, reads RMS with the +3 dB alignment and sets the overs; Track >
// Pan Law sets the session's law (one undo step).

#include "model/PanLaw.h"

namespace
{
    constexpr int deskOption (juce::CommandID id) { return (int) (id - Cmd::deskFoldTracks); }       // DeskLayout::Option, in order

    tonkori::panlaw::Law deskLawFor (juce::CommandID id)
    {
        return id == Cmd::deskPanMinus3 ? tonkori::panlaw::Law::minus3 : id == Cmd::deskPanMinus4point5 ? tonkori::panlaw::Law::minus4point5
             : id == Cmd::deskPanMinus6 ? tonkori::panlaw::Law::minus6 : tonkori::panlaw::Law::linear;
    }
}

bool MainComponent::performDeskCommand (juce::CommandID id)
{
    if (edit == nullptr) return false;
    if (id >= Cmd::deskFoldTracks && id <= Cmd::deskRmsPlus3)
    {
        if (mixer != nullptr) mixer->setDeskOption (deskOption (id), ! mixer->deskOption (deskOption (id)));
        menuItemsChanged();
        return true;
    }
    if (id >= Cmd::deskPanLinear && id <= Cmd::deskPanMinus6)
    {
        tonkori::panlaw::set (*edit, deskLawFor (id));          // the command's own undo step (perform began it)
        statusBar.flashMessage ("Pan law: " + tonkori::panlaw::name (deskLawFor (id)));
        menuItemsChanged();
        return true;
    }
    if (id >= Cmd::deskOvers1 && id < Cmd::deskOvers1 + 10)
    {
        if (mixer != nullptr) mixer->setDeskOverSamples ((int) (id - Cmd::deskOvers1) + 1);
        menuItemsChanged();
        return true;
    }
    return false;
}

void MainComponent::deskCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    const bool deskOn = view != nullptr && ! view->consoleView;
    if (id >= Cmd::deskFoldTracks && id <= Cmd::deskRmsPlus3)
    {
        info.setActive (deskOn);
        info.setTicked (mixer != nullptr && mixer->deskOption (deskOption (id)));
    }
    else if (id >= Cmd::deskPanLinear && id <= Cmd::deskPanMinus6)
        info.setTicked (edit != nullptr && tonkori::panlaw::get (*edit) == deskLawFor (id));
    else if (id >= Cmd::deskOvers1 && id < Cmd::deskOvers1 + 10)
    {
        info.setActive (deskOn);
        info.setTicked (mixer != nullptr && mixer->deskOverSamples() == (int) (id - Cmd::deskOvers1) + 1);
    }
}

void MainComponent::addDeskViewMenu (juce::PopupMenu& m)
{
    juce::PopupMenu layout, overs;
    for (auto id : { Cmd::deskFoldTracks, Cmd::deskFoldBuses, Cmd::deskFoldOutputs })
        layout.addCommandItem (&commandManager, id);
    layout.addSeparator();
    for (auto id : { Cmd::deskWideStrips, Cmd::deskFoldInserts, Cmd::deskFoldSends })
        layout.addCommandItem (&commandManager, id);
    layout.addSeparator();
    layout.addCommandItem (&commandManager, Cmd::deskRmsPlus3, "RMS with +3 dB Alignment");
    for (int n = 1; n <= 10; ++n)
        overs.addCommandItem (&commandManager, Cmd::deskOvers1 + n - 1, juce::String (n) + (n == 1 ? " sample" : " samples") + " in a row");
    layout.addSubMenu ("Overs", overs);
    m.addSubMenu ("Mixer Layout", layout);
}

void MainComponent::addPanLawMenu (juce::PopupMenu& m)
{
    juce::PopupMenu laws;
    laws.addCommandItem (&commandManager, Cmd::deskPanLinear, "Linear (0 dB centre)");
    laws.addCommandItem (&commandManager, Cmd::deskPanMinus3, tonkori::panlaw::name (tonkori::panlaw::Law::minus3));
    laws.addCommandItem (&commandManager, Cmd::deskPanMinus4point5, tonkori::panlaw::name (tonkori::panlaw::Law::minus4point5));
    laws.addCommandItem (&commandManager, Cmd::deskPanMinus6, tonkori::panlaw::name (tonkori::panlaw::Law::minus6));
    m.addSubMenu ("Pan Law", laws);
}

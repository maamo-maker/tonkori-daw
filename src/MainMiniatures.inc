// Tonkori Miniatures (Build 64, item 64.2, lane D): the main window's part. Included by MainComponent.cpp.
// Recast and Match Serial... become steps of Edit > Undo (model/BuiltInUndo.h); Palimpsest's Lift to Timeline puts
// its stretch on the processor's track (model/LiftToTimeline.h), where it played or at the insert marker.

#include "model/BuiltInUndo.h"
#include "model/LiftToTimeline.h"

void MainComponent::installMiniatureHooks()
{
    tonkori::fx::undoStepHook() = [safe = juce::Component::SafePointer<MainComponent> (this)] (tonkori::fx::Processor& p, const juce::String& name, tonkori::fx::UndoStep step)
    {
        if (safe == nullptr || safe->edit == nullptr) return false;
        return tonkori::builtinundo::record (*safe->edit, p, name, std::move (step));
    };
    tonkori::fx::liftToTimelineHook() = [safe = juce::Component::SafePointer<MainComponent> (this)]
        (tonkori::fx::Processor& p, const juce::AudioBuffer<float>& audio, double rate, double timeline, const juce::String& name) -> juce::String
    {
        if (safe == nullptr || safe->edit == nullptr) return {};
        juce::String said;
        tonkori::lift::place (*safe->edit, p, audio, rate, timeline, name, tonkori::consolidate::audioFolder (*safe->edit), safe->insertMarker(), said);
        safe->statusBar.flashMessage (said);
        return said;
    };
    tonkori::fx::writeNotesHook() = [safe = juce::Component::SafePointer<MainComponent> (this)]
        (tonkori::fx::Processor& p, const std::vector<tonkori::fx::WrittenNote>& notes, double start, double length, const juce::String& name) -> juce::String
    {
        if (safe == nullptr || safe->edit == nullptr) return {};
        juce::String said;
        tonkori::lift::write (*safe->edit, p, notes, start, length, name, said);
        safe->statusBar.flashMessage (said);
        return said;
    };
}

void MainComponent::removeMiniatureHooks()
{
    tonkori::fx::undoStepHook() = nullptr;
    tonkori::fx::liftToTimelineHook() = nullptr;
    tonkori::fx::writeNotesHook() = nullptr;
}

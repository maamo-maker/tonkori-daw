#pragma once

#include <JuceHeader.h>
#include "../fx/Miniature.h"

namespace te = tracktion;

/*  Edit > Undo for a change to one of Tonkori's own processors that no parameter carries: a Miniature's serial
    (Recast, Match Serial...). Build 64, lane D.

    The step finds its processor again by the plug-in's ID each time it is undone or redone (as ParamUndo.h does for
    a parameter), so it still reaches a plug-in that was deleted and brought back by Undo (a new object). The main
    window installs record() as fx::undoStepHook() (MainMiniatures.inc); the self-test calls it directly. */

namespace tonkori::builtinundo
{
    inline te::Plugin* holderOf (te::Edit& edit, const fx::Processor& p)
    {
        for (auto* plugin : te::getAllPlugins (edit, false))
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin))
                if (ext->getAudioPluginInstance() == &p) return plugin;
        return nullptr;
    }

    inline fx::Processor* processorOf (te::Edit& edit, te::EditItemID id)
    {
        if (auto plugin = te::findPluginForID (edit, id))
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get()))
                return dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance());
        return nullptr;
    }

    struct Step : public juce::UndoableAction
    {
        Step (te::Edit& e, te::EditItemID i, fx::UndoStep s) : edit (e), id (i), step (std::move (s)) {}
        bool perform() override { if (auto* p = processorOf (edit, id)) step (*p, true); return true; }
        bool undo() override    { if (auto* p = processorOf (edit, id)) step (*p, false); return true; }
        int getSizeInUnits() override { return 16; }
        te::Edit& edit;
        const te::EditItemID id;
        const fx::UndoStep step;
    };

    /** Makes the change as one step of the session's undo history. False if the processor is not in this session. */
    inline bool record (te::Edit& edit, fx::Processor& p, const juce::String& name, fx::UndoStep step)
    {
        auto* holder = holderOf (edit, p);
        if (holder == nullptr) return false;
        auto& um = edit.getUndoManager();
        um.beginNewTransaction (name);
        um.perform (new Step (edit, holder->itemID, std::move (step)), name);
        um.beginNewTransaction();
        return true;
    }
}

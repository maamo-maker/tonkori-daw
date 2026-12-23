// Included by EngineSelfTest.cpp. Group 223: a session keeps 200 undo steps.

#include "../src/model/SessionFiles.h"

namespace undodepthtest
{
    // The engine keeps 30 steps by default: past a budget of 1,000 units a step it drops the oldest, down to 30. The
    // owner chose 200 (22 Dec 2026). Steps large enough to pass the budget (300 changes each, like an Orbit's 1,086)
    // show the depth: of 250 made, 200 can be undone, and the oldest kept is the 51st.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto e = te::createEmptyEdit (engine, dir.getChildFile ("undo-depth.tracktionedit"));
        auto& um = e->getUndoManager();
        tonkori::session::keepUndoSteps (*e);
        um.clearUndoHistory();

        juce::ValueTree v ("UNDODEPTH");
        constexpr int made = 250, changesPerStep = 300;
        for (int step = 0; step < made; ++step)
        {
            um.beginNewTransaction ("step " + juce::String (step + 1));
            for (int c = 0; c < changesPerStep; ++c)
                v.setProperty ("p" + juce::String (c), step, &um);
        }
        int undone = 0;
        while (um.canUndo() && undone < made + 10) { um.undo(); ++undone; }
        check (undone == tonkori::session::undoSteps && tonkori::session::undoSteps == 200,
               "Undo: a session keeps 200 steps (" + juce::String (undone) + " of " + juce::String (made) + " large steps could be undone; the engine's default keeps 30)");
        check ((int) v["p0"] == made - tonkori::session::undoSteps - 1 && (int) v["p" + juce::String (changesPerStep - 1)] == made - tonkori::session::undoSteps - 1,
               "Undo: the oldest step kept is the 51st, whole (every change of the 50th is still in place: " + v["p0"].toString() + ")");
        um.clearUndoHistory();
    }
}

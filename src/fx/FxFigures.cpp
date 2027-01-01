#include "figure/FigureStage.h"

/*  The figure of each plug-in's window. The machines are in figure/Figures*.h, by family; figure/FigureTable.h says which is whose. */

namespace tonkori::fx::ui
{
    std::unique_ptr<juce::Component> figureFor (Processor& p)
    {
        auto f = figure::figureFor (p.info.id.toStdString());
        return f != nullptr ? std::make_unique<figure::FigureStage> (p, std::move (f)) : nullptr;
    }
}

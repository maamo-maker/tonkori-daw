#pragma once

#include "FiguresDynamics.h"

namespace tonkori::fx::figure
{
    /** The figure of a plug-in, by the plug-in's id; none for one that is a picture already. */
    inline std::unique_ptr<Figure> figureFor (const std::string& id)
    {
        if (id == "dyn.compressor") return std::make_unique<Governor>();
        return {};
    }
}

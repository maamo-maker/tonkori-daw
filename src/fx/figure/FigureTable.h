#pragma once

#include "FiguresDynamics.h"
#include "FiguresEq.h"
#include "FiguresStrips.h"

namespace tonkori::fx::figure
{
    /** The figure of a plug-in, by the plug-in's id; none for one that is a picture already. */
    inline std::unique_ptr<Figure> figureFor (const std::string& id)
    {
        if (id == "dyn.compressor") return std::make_unique<Governor>();
        if (id == "dyn.dynamics") return std::make_unique<Wicket>();
        if (id == "dyn.limiter") return std::make_unique<Dam>();
        if (id == "dyn.bridge") return std::make_unique<DiodeBridge>();
        if (id == "dyn.valve") return std::make_unique<Valves>();
        if (id == "dyn.opto") return std::make_unique<LightCell>();
        if (id == "dyn.transient") return std::make_unique<Coronet>();
        if (id == "dyn.deesser") return std::make_unique<Louvre>();
        if (id == "eq.parametric") return std::make_unique<Spline> (4);
        if (id == "eq.graphic") return std::make_unique<Reeds>();
        if (id == "eq.precision") return std::make_unique<Micrometers>();
        if (id == "eq.passive") return std::make_unique<CoilsAndPlates>();
        if (id == "eq.dynamic") return std::make_unique<Flames>();
        if (id == "eq.match") return std::make_unique<Copier>();
        if (id == "strip.channel") return std::make_unique<LightBench>();
        if (id == "strip.desk") return std::make_unique<Module>();
        if (id == "strip.deskEq") return std::make_unique<Rheostats>();
        if (id == "strip.deskDyn") return std::make_unique<GoldCans>();
        if (id == "strip.bus") return std::make_unique<Manifold>();
        return {};
    }
}

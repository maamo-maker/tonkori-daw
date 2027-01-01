#pragma once

#include "FiguresDynamics.h"
#include "FiguresEq.h"
#include "FiguresStrips.h"
#include "FiguresMaster.h"
#include "FiguresSpatial.h"
#include "FiguresTime.h"
#include "FiguresMeters.h"
#include "FiguresVoices.h"
#include "FiguresSmall.h"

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
        if (id == "master.shaper") return std::make_unique<Lathe>();
        if (id == "master.multiband") return std::make_unique<Pistons>();
        if (id == "master.imager") return std::make_unique<Lighthouse>();
        if (id == "master.exciter") return std::make_unique<Crystal>();
        if (id == "spatial.ms") return std::make_unique<Differential>();
        if (id == "spatial.spot") return std::make_unique<Wavefronts>();
        if (id == "immersive.binaural") return std::make_unique<Listener>();
        if (id == "fx.delay") return std::make_unique<WireDelay>();
        if (id == "fx.echo") return std::make_unique<TapeLoop>();
        if (id == "fx.flanger") return std::make_unique<Interferometer>();
        if (id == "fx.reverb") return std::make_unique<Plate>();
        if (id == "fx.space") return std::make_unique<Hall>();
        if (id == "meter.loudness") return std::make_unique<Balance>();
        if (id == "meter.level") return std::make_unique<Mercury>();
        if (id == "meter.phase") return std::make_unique<LightFigures>();
        if (id == "meter.surround") return std::make_unique<Dome>();
        if (id == "meter.modulometer") return std::make_unique<Movement>();
        if (id == "meter.dc") return std::make_unique<Compass>();
        if (id == "meter.wordlength") return std::make_unique<Weights>();
        if (id == "gen.tone") return std::make_unique<TuningFork>();
        if (id == "gen.function") return std::make_unique<Yoke>();
        if (id == "util.redither") return std::make_unique<Sieve>();
        if (id == "fx.preamps") return std::make_unique<Transformer>();
        if (id == "fx.kelvin") return std::make_unique<HeatTube>();
        if (id == "fx.halo") return std::make_unique<Sympathy>();
        if (id == "note.nomos") return std::make_unique<PinBarrel>();
        if (id == "fx.yenisei" || id == "inst.yenisei") return std::make_unique<Throat>();
        if (id == "fx.earthshine") return std::make_unique<EarthMoon>();
        if (id == "fx.permeance") return std::make_unique<Reels>();
        if (id == "fx.springtide") return std::make_unique<SpringTank>();
        if (id == "fx.escapement") return std::make_unique<DoublePendulum>();
        if (id == "fx.noctiluca") return std::make_unique<Phials>();
        if (id == "fx.palimpsest") return std::make_unique<Scroll>();
        if (id == "inst.quintile") return std::make_unique<Lute>();
        if (id == "inst.nodaline") return std::make_unique<BarsAndBells>();
        if (id == "inst.drumlin") return std::make_unique<Drums>();
        if (id == "inst.levanter") return std::make_unique<ReedPipe>();
        if (id == "inst.cantoria") return std::make_unique<Choir>();
        if (id == "inst.volery") return std::make_unique<Flock>();
        if (id == "note.ephemeris") return std::make_unique<Orrery>();
        return {};
    }
}

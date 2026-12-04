#pragma once

#include "FxCore.h"

/*  Factories of the Tonkori processors (one .cpp per family). */

namespace tonkori::fx
{
    std::unique_ptr<Processor> makeParametricEq();   Info parametricEqInfo();
    std::unique_ptr<Processor> makeGraphicEq();      Info graphicEqInfo();
    std::unique_ptr<Processor> makePrecisionEq();    Info precisionEqInfo();
    std::unique_ptr<Processor> makeDynamics();       Info dynamicsInfo();
    std::unique_ptr<Processor> makeChannelStrip();   Info channelStripInfo();
    std::unique_ptr<Processor> makeBusStrip();       Info busStripInfo();
}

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
    std::unique_ptr<Processor> makeMsEncoder();      Info msEncoderInfo();
    std::unique_ptr<Processor> makeSpotAligner();    Info spotAlignerInfo();
    std::unique_ptr<Processor> makeDelay();          Info delayInfo();
    std::unique_ptr<Processor> makeFlanger();        Info flangerInfo();
    std::unique_ptr<Processor> makeMasterShaper();   Info masterShaperInfo();

    /** GCC-PHAT lag used by the Spot Aligner's Learn (exposed for the self-test). */
    double spotLagForTest (const float* spot, const float* main, int n, double rate, double& confidence);
}

#include "FxProcessors.h"
#include "FxUI.h"
#include "../immersive/BinauralProcessor.h"     // Tonkori Immersive, phase 5 (lane D)

namespace tonkori::fx
{
    const std::vector<Entry>& catalogue()
    {
        static const std::vector<Entry> list {
            { parametricEqInfo(),  makeParametricEq },
            { graphicEqInfo(),     makeGraphicEq },
            { precisionEqInfo(),   makePrecisionEq },
            { passiveEqInfo(),     makePassiveEq },
            { dynamicEqInfo(),     makeDynamicEq },
            { matchEqInfo(),       makeMatchEq },
            { dynamicsInfo(),      makeDynamics },
            { compressorInfo(),    makeCompressor },
            { limiterInfo(),       makeLimiter },
            { bridgeInfo(),        makeBridge },
            { valveInfo(),         makeValve },
            { optoInfo(),          makeOpto },
            { transientShaperInfo(), makeTransientShaper },
            { squillaInfo(),        makeSquilla },
            { deEsserInfo(),       makeDeEsser },
            { channelStripInfo(),  makeChannelStrip },
            { deskInfo(),          makeDesk },
            { deskEqInfo(),        makeDeskEq },
            { deskDynInfo(),       makeDeskDyn },
            { busStripInfo(),      makeBusStrip },
            { masterShaperInfo(),  makeMasterShaper },
            { multibandInfo(),     makeMultiband },
            { imagerInfo(),        makeImager },
            { exciterInfo(),       makeExciter },
            { msEncoderInfo(),     makeMsEncoder },
            { spotAlignerInfo(),   makeSpotAligner },
            { delayInfo(),         makeDelay },
            { echoInfo(),          makeEcho },
            { flangerInfo(),       makeFlanger },
            { loudnessCheckInfo(),  makeLoudnessCheck },
            { levelMeterInfoX(),    makeLevelMeter },
            { phaseScopeInfoX(),    makePhaseScope },
            { surroundMeterInfoX(), makeSurroundMeter },
            { modulometerInfoX(),   makeModulometer },
            { dcMeterInfoX(),       makeDcMeter },
            { wordlengthMeterInfoX(), makeWordlengthMeter },
            { toneInfoX(),          makeTone },
            { generatorInfoX(),     makeGenerator },
            { reditherInfo(),       makeRedither },
            { reverbInfo(),         makeReverb },
            { spaceInfo(),          makeSpace },
            { haloInfo(),           makeHalo },
            { kelvinInfo(),         makeKelvin },
            { earthshineInfo(),     makeEarthshine },
            { permeanceInfo(),      makePermeance },
            { springtideInfo(),     makeSpringtide },
            { escapementInfo(),     makeEscapement },
            { noctilucaInfo(),      makeNoctiluca },
            { palimpsestInfo(),     makePalimpsest },
            { milnesiumInfo(),      makeMilnesium },
            { palliumInfo(),        makePallium },
            { sepiaInfo(),          makeSepia },
            { pompiliusInfo(),      makePompilius },
            { eledoneInfo(),        makeEledone },
            { benthosInfo(),        makeBenthos },
            { quintileInfo(),       makeQuintile },           // Miniatures stage 2: the instruments
            { nodalineInfo(),       makeNodaline },
            { drumlinInfo(),        makeDrumlin },
            { levanterInfo(),       makeLevanter },
            { cantoriaInfo(),       makeCantoria },
            { voleryInfo(),         makeVolery },
            { mesonychInfo(),       makeMesonych },
            { ephemerisInfo(),      makeEphemeris },
            { nomosInfo(),          makeNomos },
            { yeniseiInfo(),        makeYenisei },
            { yeniseiMouthInfo(),   makeYeniseiMouth },
            { chelysInfo(),         makeChelys },
            { donaxInfo(),          makeDonax },
            { charoniaInfo(),       makeCharonia },
            { prayaInfo(),          makePraya },
            { lapidaryInfo(),       makeLapidary },
            { preampsInfo(),        makePreamps },
            { immersive::binauralInfo(), immersive::makeBinaural },
        };
        return list;
    }

    std::unique_ptr<Processor> create (const juce::String& idOrIdentifier)
    {
        const auto id = idOrIdentifier.startsWith (idPrefix) ? idOrIdentifier.substring (idPrefix.length()) : idOrIdentifier;
        for (auto& e : catalogue())
            if (e.info.id == id) return e.create();
        return {};
    }

    juce::AudioProcessorEditor* Processor::createEditor() { return new ui::Editor (*this); }
}

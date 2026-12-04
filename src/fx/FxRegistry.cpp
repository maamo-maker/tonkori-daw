#include "FxProcessors.h"
#include "FxUI.h"

namespace tonkori::fx
{
    const std::vector<Entry>& catalogue()
    {
        static const std::vector<Entry> list {
            { parametricEqInfo(),  makeParametricEq },
            { graphicEqInfo(),     makeGraphicEq },
            { precisionEqInfo(),   makePrecisionEq },
            { dynamicsInfo(),      makeDynamics },
            { channelStripInfo(),  makeChannelStrip },
            { busStripInfo(),      makeBusStrip },
            { masterShaperInfo(),  makeMasterShaper },
            { msEncoderInfo(),     makeMsEncoder },
            { spotAlignerInfo(),   makeSpotAligner },
            { delayInfo(),         makeDelay },
            { flangerInfo(),       makeFlanger },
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

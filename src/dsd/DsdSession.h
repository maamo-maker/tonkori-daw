#pragma once

#include <JuceHeader.h>
#include "DsdExport.h"

/*  The session side of a DSD export: which clips came from DSD files (the import marks them with
    the original file), and where each plays inside the range being exported. The export then
    checks, block by block, whether the mix really is that clip untouched. */

namespace tonkori::dsd
{
    /** Every audio clip that remembers its DSD original, mapped into 'range' (DXD samples from its start). */
    inline std::vector<NativeSource> nativeSourcesIn (tracktion::Edit& edit, tracktion::TimeRange range)
    {
        std::vector<NativeSource> found;
        for (auto* t : tracktion::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* wc = dynamic_cast<tracktion::WaveAudioClip*> (c))
                {
                    const auto path = wc->state.getProperty (dsdSourceProperty()).toString();
                    if (path.isEmpty()) continue;
                    const juce::File src (path);
                    if (! src.existsAsFile()) continue;
                    const auto pos = wc->getPosition();
                    NativeSource n;
                    n.dsd = src;
                    n.dxd = wc->getOriginalFile();
                    n.mixStart = (juce::int64) std::llround ((pos.getStart() - range.getStart()).inSeconds() * 352800.0);
                    n.dxdStart = (juce::int64) std::llround (pos.getOffset().inSeconds() * 352800.0);
                    n.length = (juce::int64) std::llround (pos.getLength().inSeconds() * 352800.0);
                    if (n.length > 0) found.push_back (n);
                }
        return found;
    }
}

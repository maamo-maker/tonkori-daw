#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Track order, as the Arrangement and the Mixer show it (top to bottom, left to right): the
    session's audio tracks and buses. Moving one is one undo step; both views follow at once. */

namespace tonkori::trackorder
{
    inline int indexOf (te::Edit& edit, const te::Track& t)
    {
        return te::getAudioTracks (edit).indexOf (dynamic_cast<te::AudioTrack*> (const_cast<te::Track*> (&t)));
    }

    /** Moves track to position newIndex among the audio tracks (0 = first). False if nothing moved. */
    inline bool moveToIndex (te::Edit& edit, te::AudioTrack& track, int newIndex)
    {
        auto tracks = te::getAudioTracks (edit);
        const int current = tracks.indexOf (&track);
        if (current < 0) return false;
        newIndex = juce::jlimit (0, tracks.size() - 1, newIndex);
        if (newIndex == current) return false;

        tracks.removeFirstMatchingValue (&track);
        te::Track* preceding = nullptr;
        if (newIndex > 0)
            preceding = tracks[newIndex - 1];
        else if (! tracks.isEmpty())
        {
            // first among the audio tracks: after whatever track comes just before the current first
            auto all = te::getAllTracks (edit);
            const int firstAt = all.indexOf (tracks.getFirst());
            preceding = firstAt > 0 ? all[firstAt - 1] : nullptr;
        }
        edit.moveTrack (&track, te::TrackInsertPoint (preceding != nullptr ? preceding->getParentTrack() : track.getParentTrack(), preceding));
        return te::getAudioTracks (edit).indexOf (&track) == newIndex;
    }

    /** Where a dragged item lands: index among items whose middles are at mids, for a position p. */
    inline int dropIndex (const juce::Array<int>& mids, int p)
    {
        int i = 0;
        while (i < mids.size() && p > mids[i]) ++i;
        return i;
    }
}

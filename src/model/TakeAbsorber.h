#pragma once

#include <JuceHeader.h>
#include "Takes.h"

namespace te = tracktion;

/*  A recording that lands on a clip replaces it on the main lane, and every pass is kept on a take lane (Build 71). The
    owner, 20 Dec: "Recording over a clip doesn't erase the clip. It's still there. Fix this!"

    The engine finishes a recording when the transport stops and hands each input's new clips to its listeners. This
    listener keeps them and files them (takes::absorbRecording) as soon as the stop has returned: flush() is called by
    whoever stopped the transport, before the session is saved, and otherwise straight after on the message thread.
    Before, a timer did it 250 ms later from a comparison of the track's clips before and after, and the session was
    saved before it ran. Tested in group 206. */

namespace tonkori::takes
{
    class Absorber : private te::TransportControl::Listener, private juce::AsyncUpdater
    {
    public:
        explicit Absorber (te::Edit& e) : edit (e) { edit.getTransport().addListener (this); }
        ~Absorber() override { edit.getTransport().removeListener (this); cancelPendingUpdate(); }

        /** Each new clip, before it is filed: its file (for a mirror copy) and when it was made. */
        std::function<void (te::Clip&)> onNewClip;
        /** After a flush that moved anything onto take lanes. */
        std::function<void (int)> onFiled;

        /** Files every clip the engine has handed over since the last flush. Returns how many went onto lanes. */
        int flush()
        {
            cancelPendingUpdate();
            auto fresh = std::move (pending);
            pending.clear();
            auto isFresh = [&fresh] (te::Clip* o) { for (auto& r : fresh) if (r.get() == o) return true; return false; };
            int filed = 0;
            for (auto& ref : fresh)
                if (auto* c = dynamic_cast<te::Clip*> (ref.get()))
                    if (onNewClip) onNewClip (*c);
            for (auto& ref : fresh)
            {
                // filing one take can remove another new clip it overlaps (it clears the main lane under it)
                auto* c = dynamic_cast<te::Clip*> (ref.get());
                if (c == nullptr) continue;
                auto* track = dynamic_cast<te::ClipTrack*> (c->getTrack());
                if (track == nullptr) continue;
                bool overlaps = numLanes (*track) > 0;
                // (the passes of one loop recording overlap each other: the first, from the cursor, and those that are the loop)
                for (auto* o : track->getClips())
                    if (o != c && laneOf (*o) == 0 && o->getPosition().time.overlaps (c->getPosition().time)
                         && (! isFresh (o) || dynamic_cast<te::WaveAudioClip*> (c) != nullptr)) overlaps = true;
                auto* wc = dynamic_cast<te::WaveAudioClip*> (c);
                const bool loopTakes = wc != nullptr && wc->getNumTakes (false) > 1;
                if (overlaps || loopTakes)
                {
                    // (those after it only: the last pass has the main lane, and those before it give way)
                    juce::Array<te::Clip*> after;
                    bool past = false;
                    for (auto& r : fresh) { if (past) if (auto* o = dynamic_cast<te::Clip*> (r.get())) after.add (o); past = past || r.get() == c; }
                    absorbRecording (*c, after);
                    ++filed;
                }
            }
            if (filed > 0 && onFiled) onFiled (filed);
            return filed;
        }

        bool hasPending() const { return ! pending.isEmpty(); }

    private:
        void recordingFinished (te::InputDeviceInstance&, te::EditItemID, const juce::ReferenceCountedArray<te::Clip>& clips) override
        {
            for (auto* c : clips) if (c != nullptr && c->getClipSlot() == nullptr) pending.add (c);      // (one in the clip launcher lies over nothing)
            triggerAsyncUpdate();                                   // a stop nobody flushes (MMC, a lock) is filed straight after
        }
        void handleAsyncUpdate() override { flush(); }

        te::Edit& edit;
        juce::Array<te::Selectable::WeakRef> pending;
    };
}

#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  A clip's waveform held steady while its playback file is remade (Build 71, item 6).

    A stretched clip (warped, following the tempo, pitched) plays a proxy file the engine renders, and the proxy's
    name carries the clip's length and offset (AudioClipBase::getProxyHash). Every step of a trim names a new proxy
    that does not exist yet; the arrangement made a new thumbnail for it at once and drew it empty, so the clip
    flashed and disappeared while it was trimmed. Now the last waveform that was ready stays on screen, drawn with
    the clip position it was made for, until the new one is loaded. The audio does not move on the timeline while
    a clip is trimmed (its offset follows its start), so the held waveform lines up; past the old edges there is
    nothing yet, and the new waveform fills it in as soon as it is ready.

    Thumb: anything with isFullyLoaded() and getNumChannels() (te::SmartThumbnail). */

namespace tonkori::ui::thumbhold
{
    template <typename Thumb>
    struct Entry
    {
        juce::File file;
        std::unique_ptr<Thumb> thumb;
        te::ClipPosition madeFor;              // the clip's position when this file was its playback file

        bool ready() const { return thumb != nullptr && thumb->isFullyLoaded() && thumb->getNumChannels() > 0; }
    };

    /** What to draw: the thumbnail, and the clip position to map it with. */
    template <typename Thumb>
    struct Pick
    {
        Thumb* thumb = nullptr;
        te::ClipPosition position;
        bool held = false;                     // the previous waveform, while the new one is made
        juce::File file;                       // the one it is a picture of
    };

    template <typename Thumb>
    struct Holder
    {
        Entry<Thumb> current, previous;

        /** The clip's playback file now (and its position): a new file keeps the last ready waveform to fall back on.
            make() builds the thumbnail for a file. */
        template <typename Make>
        void update (const juce::File& file, const te::ClipPosition& pos, Make&& make)
        {
            if (current.thumb != nullptr && current.file == file)
            {
                current.madeFor = pos;                                              // the clip's own file: its mapping follows the clip
                if (current.ready()) previous = {};
                return;
            }
            if (current.ready()) previous = std::move (current);                    // else the older ready one stays
            current.file = file;
            current.thumb = make (file);
            current.madeFor = pos;
        }

        Pick<Thumb> pick()
        {
            if (current.ready() || previous.thumb == nullptr) return { current.thumb.get(), current.madeFor, false, current.file };
            return { previous.thumb.get(), previous.madeFor, true, previous.file };
        }
    };
}

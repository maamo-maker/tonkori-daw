#pragma once
// For the files that decode sound with FFmpeg (Video.cpp, AudioCodec.cpp): every channel comes out as it went in, and
// says which speaker it is. Given a layout to convert to, the converter "helped": it folded a quad's rears into one,
// lost a centre, and refused a 7.1 whose channels stood in an order it did not know.

#include <JuceHeader.h>
#include <algorithm>
#include <vector>

extern "C"
{
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace tonkori::speakers
{
    /** The channels of a stream, in the order Tonkori keeps them (L R C LFE, sides, rears, heights: the order of
        ITU-R BS.2051, a bed's): from[k] is the stream's own channel, names[k] its speaker's short name ("Ls"). */
    struct Order
    {
        std::vector<int> from;
        juce::StringArray names;
        bool known = false;             // the stream names its speakers

        /** Where the converter writes each of the stream's channels, so that they stand in this order. */
        template<typename Pointers> void place (Pointers& to, juce::AudioBuffer<float>& buffer) const
        {
            for (int ch = 0; ch < buffer.getNumChannels() && ch < (int) std::size (to); ++ch)
                to[(size_t) (ch < (int) from.size() ? from[(size_t) ch] : ch)] = reinterpret_cast<uint8_t*> (buffer.getWritePointer (ch));
        }
    };

    namespace detail
    {
        inline int placeOf (AVChannel c)
        {
            static const AVChannel order[] { AV_CHAN_FRONT_LEFT, AV_CHAN_FRONT_RIGHT, AV_CHAN_STEREO_LEFT, AV_CHAN_STEREO_RIGHT, AV_CHAN_FRONT_CENTER, AV_CHAN_LOW_FREQUENCY,
                                             AV_CHAN_SIDE_LEFT, AV_CHAN_SIDE_RIGHT, AV_CHAN_SURROUND_DIRECT_LEFT, AV_CHAN_SURROUND_DIRECT_RIGHT, AV_CHAN_BACK_LEFT, AV_CHAN_BACK_RIGHT, AV_CHAN_BACK_CENTER,
                                             AV_CHAN_TOP_FRONT_LEFT, AV_CHAN_TOP_FRONT_RIGHT, AV_CHAN_TOP_BACK_LEFT, AV_CHAN_TOP_BACK_RIGHT,
                                             AV_CHAN_FRONT_LEFT_OF_CENTER, AV_CHAN_FRONT_RIGHT_OF_CENTER, AV_CHAN_WIDE_LEFT, AV_CHAN_WIDE_RIGHT, AV_CHAN_TOP_SIDE_LEFT, AV_CHAN_TOP_SIDE_RIGHT,
                                             AV_CHAN_TOP_FRONT_CENTER, AV_CHAN_TOP_CENTER, AV_CHAN_TOP_BACK_CENTER, AV_CHAN_LOW_FREQUENCY_2,
                                             AV_CHAN_BOTTOM_FRONT_CENTER, AV_CHAN_BOTTOM_FRONT_LEFT, AV_CHAN_BOTTOM_FRONT_RIGHT };
            const auto* end = order + std::size (order);
            const auto* at = std::find (order, end, c);
            return at == end ? -1 : (int) (at - order);
        }

        inline juce::String nameOf (AVChannel c, bool sidesAndRears)
        {
            switch (c)
            {
                case AV_CHAN_FRONT_LEFT: case AV_CHAN_STEREO_LEFT:            return "L";
                case AV_CHAN_FRONT_RIGHT: case AV_CHAN_STEREO_RIGHT:          return "R";
                case AV_CHAN_FRONT_CENTER:                                    return "C";
                case AV_CHAN_LOW_FREQUENCY:                                   return "LFE";
                case AV_CHAN_LOW_FREQUENCY_2:                                 return "LFE2";
                case AV_CHAN_SIDE_LEFT: case AV_CHAN_SURROUND_DIRECT_LEFT:    return sidesAndRears ? "Lss" : "Ls";
                case AV_CHAN_SIDE_RIGHT: case AV_CHAN_SURROUND_DIRECT_RIGHT:  return sidesAndRears ? "Rss" : "Rs";
                case AV_CHAN_BACK_LEFT:                                       return sidesAndRears ? "Lrs" : "Ls";
                case AV_CHAN_BACK_RIGHT:                                      return sidesAndRears ? "Rrs" : "Rs";
                case AV_CHAN_BACK_CENTER:                                     return "Cs";
                case AV_CHAN_FRONT_LEFT_OF_CENTER:                            return "Lc";
                case AV_CHAN_FRONT_RIGHT_OF_CENTER:                           return "Rc";
                case AV_CHAN_WIDE_LEFT:                                       return "Lw";
                case AV_CHAN_WIDE_RIGHT:                                      return "Rw";
                case AV_CHAN_TOP_FRONT_LEFT:                                  return "Ltf";
                case AV_CHAN_TOP_FRONT_RIGHT:                                 return "Rtf";
                case AV_CHAN_TOP_FRONT_CENTER:                                return "Tfc";
                case AV_CHAN_TOP_CENTER:                                      return "Tc";
                case AV_CHAN_TOP_SIDE_LEFT:                                   return "Ltm";
                case AV_CHAN_TOP_SIDE_RIGHT:                                  return "Rtm";
                case AV_CHAN_TOP_BACK_LEFT:                                   return "Ltr";
                case AV_CHAN_TOP_BACK_RIGHT:                                  return "Rtr";
                case AV_CHAN_TOP_BACK_CENTER:                                 return "Tbc";
                case AV_CHAN_BOTTOM_FRONT_CENTER:                             return "Bfc";
                case AV_CHAN_BOTTOM_FRONT_LEFT:                               return "Bfl";
                case AV_CHAN_BOTTOM_FRONT_RIGHT:                              return "Bfr";
                default:                                                      return {};
            }
        }
    }

    /** A stream that names each of its channels, each once, is put in the order above. Any other keeps its own order,
        and its channels go by number (two that nothing names are left and right). */
    inline Order orderOf (const AVChannelLayout& layout)
    {
        Order o;
        const int n = juce::jmax (0, layout.nb_channels);
        std::vector<AVChannel> channels;
        std::vector<int> places;
        bool side = false, rear = false, known = layout.order != AV_CHANNEL_ORDER_UNSPEC && layout.order != AV_CHANNEL_ORDER_AMBISONIC;
        for (int i = 0; i < n; ++i)
        {
            o.from.push_back (i);
            const auto c = known ? av_channel_layout_channel_from_index (&layout, (unsigned) i) : AV_CHAN_NONE;
            const int place = known ? detail::placeOf (c) : -1;
            known = known && place >= 0 && std::find (places.begin(), places.end(), place) == places.end();
            channels.push_back (c);
            places.push_back (place);
            side = side || c == AV_CHAN_SIDE_LEFT || c == AV_CHAN_SIDE_RIGHT;
            rear = rear || c == AV_CHAN_BACK_LEFT || c == AV_CHAN_BACK_RIGHT;
        }
        if (! known)
        {
            for (int i = 0; i < n; ++i) o.names.add (n == 1 ? juce::String() : n == 2 ? juce::String (i == 0 ? "L" : "R") : juce::String (i + 1));
            return o;
        }
        o.known = true;
        std::sort (o.from.begin(), o.from.end(), [&] (int a, int b) { return places[(size_t) a] < places[(size_t) b]; });
        for (int i : o.from) o.names.add (n == 1 ? juce::String() : detail::nameOf (channels[(size_t) i], side && rear));
        return o;
    }

    /** A converter of sample format and rate that leaves the channels alone: as many out as in, none mixed. Null when
        it cannot be made (the caller frees it). */
    inline SwrContext* channelsUntouched (int channels, AVSampleFormat in, int inRate, AVSampleFormat out, int outRate)
    {
        AVChannelLayout plain {};
        plain.order = AV_CHANNEL_ORDER_UNSPEC;          // no speakers named: nothing for it to rearrange
        plain.nb_channels = channels;
        SwrContext* swr = nullptr;
        if (swr_alloc_set_opts2 (&swr, &plain, out, outRate, &plain, in, inRate, 0, nullptr) < 0) swr_free (&swr);
        return swr;
    }
}

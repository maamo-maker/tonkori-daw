#pragma once
// A small movie with the sound a test asks for: each stream's speakers by name, a steady tone of its own on every channel.
// Used by the self-tests (group 240) and by the robot. Not part of what the app does.

#include <JuceHeader.h>
#include <map>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
}

namespace moviemaker
{
    struct Stream { juce::String layout; juce::String codec = "pcm_f32le"; };      // a layout as FFmpeg names it: "5.1(side)", "quad", "6 channels" (none named)

    /** The tone of a speaker (or, where none is named, of the channel with this number): never the same for two. */
    inline double hertzOf (AVChannel c, int index)  { return 200.0 + 100.0 * (c == AV_CHAN_NONE || c == AV_CHAN_UNKNOWN ? 40 + index : (int) c); }
    inline float sampleOf (double hertz, juce::int64 i, double rate)
    {
        return (float) (0.1 * std::sin (2.0 * juce::MathConstants<double>::pi * hertz * (double) i / rate));
    }

    /** The speakers of a layout, in its own order. */
    inline std::vector<AVChannel> speakersOf (const juce::String& layout)
    {
        std::vector<AVChannel> r;
        AVChannelLayout l {};
        if (av_channel_layout_from_string (&l, layout.toRawUTF8()) < 0) return r;
        for (int i = 0; i < l.nb_channels; ++i) r.push_back (l.order == AV_CHANNEL_ORDER_UNSPEC ? AV_CHAN_NONE : av_channel_layout_channel_from_index (&l, (unsigned) i));
        av_channel_layout_uninit (&l);
        return r;
    }

    inline juce::String write (const juce::File& file, double seconds, const std::vector<Stream>& streams, int rate = 48000)
    {
        file.deleteFile();
        AVFormatContext* fmt = nullptr;
        if (avformat_alloc_output_context2 (&fmt, nullptr, nullptr, file.getFullPathName().toRawUTF8()) < 0) return "no muxer";
        struct Closer { AVFormatContext* f; ~Closer() { if (f->pb != nullptr) avio_closep (&f->pb); avformat_free_context (f); } } closer { fmt };

        struct Track { AVCodecContext* c = nullptr; AVStream* s = nullptr; std::vector<AVChannel> speakers; juce::int64 done = 0; };
        std::vector<Track> tracks;
        struct Freer { std::vector<Track>& t; ~Freer() { for (auto& x : t) avcodec_free_context (&x.c); } } freer { tracks };
        auto add = [&] (const char* name, std::function<void (AVCodecContext&, const AVCodec&)> set) -> bool
        {
            const auto* codec = avcodec_find_encoder_by_name (name);
            if (codec == nullptr) return false;
            Track t;
            t.c = avcodec_alloc_context3 (codec);
            set (*t.c, *codec);
            if ((fmt->oformat->flags & AVFMT_GLOBALHEADER) != 0) t.c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            t.c->strict_std_compliance = FF_COMPLIANCE_EXPERIMENTAL;
            if (avcodec_open2 (t.c, codec, nullptr) < 0) { avcodec_free_context (&t.c); return false; }
            t.s = avformat_new_stream (fmt, nullptr);
            avcodec_parameters_from_context (t.s->codecpar, t.c);
            t.s->time_base = t.c->time_base;
            tracks.push_back (t);
            return true;
        };
        if (! add ("mpeg2video", [] (AVCodecContext& c, const AVCodec&)
            { c.width = 64; c.height = 64; c.pix_fmt = AV_PIX_FMT_YUV420P; c.time_base = { 1, 25 }; c.framerate = { 25, 1 }; c.bit_rate = 400000; c.gop_size = 1; })) return "no picture encoder";
        tracks.back().s->avg_frame_rate = { 25, 1 };
        for (auto& s : streams)
        {
            if (! add (s.codec.toRawUTF8(), [&] (AVCodecContext& c, const AVCodec& codec)
                {
                    av_channel_layout_from_string (&c.ch_layout, s.layout.toRawUTF8());
                    c.sample_rate = rate;
                    c.sample_fmt = codec.sample_fmts != nullptr ? codec.sample_fmts[0] : AV_SAMPLE_FMT_FLT;
                    c.time_base = { 1, rate };
                    c.bit_rate = 96000 * c.ch_layout.nb_channels;
                })) return "no " + s.codec + " encoder for " + s.layout;
            tracks.back().speakers = speakersOf (s.layout);
        }
        if (avio_open (&fmt->pb, file.getFullPathName().toRawUTF8(), AVIO_FLAG_WRITE) < 0) return "cannot write " + file.getFileName();
        if (avformat_write_header (fmt, nullptr) < 0) return "the container refuses these streams";

        auto* packet = av_packet_alloc();
        auto drain = [&] (Track& t)
        {
            while (avcodec_receive_packet (t.c, packet) == 0)
            {
                av_packet_rescale_ts (packet, t.c->time_base, t.s->time_base);
                packet->stream_index = t.s->index;
                av_interleaved_write_frame (fmt, packet);
            }
        };
        for (int f = 0; f < (int) std::llround (seconds * 25.0); ++f)
        {
            auto* p = av_frame_alloc();
            p->width = 64; p->height = 64; p->format = AV_PIX_FMT_YUV420P; p->pts = f;
            av_frame_get_buffer (p, 0);
            for (int plane = 0; plane < 3; ++plane) std::memset (p->data[plane], plane == 0 ? 60 + f % 100 : 128, (size_t) p->linesize[plane] * (size_t) (plane == 0 ? 64 : 32));
            avcodec_send_frame (tracks[0].c, p);
            av_frame_free (&p);
            drain (tracks[0]);
        }
        const auto total = (juce::int64) std::llround (seconds * rate);
        for (size_t k = 1; k < tracks.size(); ++k)
        {
            auto& t = tracks[k];
            const int n = t.c->ch_layout.nb_channels, block = t.c->frame_size > 0 ? t.c->frame_size : 1024;
            while (t.done < total)
            {
                auto* a = av_frame_alloc();
                a->nb_samples = (int) juce::jmin ((juce::int64) block, total - t.done);
                a->format = t.c->sample_fmt; a->sample_rate = rate; a->pts = t.done;
                av_channel_layout_copy (&a->ch_layout, &t.c->ch_layout);
                av_frame_get_buffer (a, 0);
                for (int ch = 0; ch < n; ++ch)
                    for (int i = 0; i < a->nb_samples; ++i)
                    {
                        const float v = sampleOf (hertzOf (t.speakers[(size_t) ch], ch), t.done + i, rate);
                        if (av_sample_fmt_is_planar (t.c->sample_fmt)) reinterpret_cast<float*> (a->extended_data[ch])[i] = v;
                        else reinterpret_cast<float*> (a->data[0])[i * n + ch] = v;
                    }
                avcodec_send_frame (t.c, a);
                t.done += a->nb_samples;
                av_frame_free (&a);
                drain (t);
            }
        }
        for (auto& t : tracks) { avcodec_send_frame (t.c, nullptr); drain (t); }
        av_packet_free (&packet);
        av_write_trailer (fmt);
        return {};
    }
}

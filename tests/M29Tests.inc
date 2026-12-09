// Included by EngineSelfTest.cpp. Build 42: video formats (brief 3.2): ProRes 4444 XQ, DNxHR 444, HEVC 10-bit,
// the bits ProRes 4444 keeps from a 16-bit source, and 8K.

#include "video/Video.h"

extern "C"
{
   #include <libavformat/avformat.h>
   #include <libavcodec/avcodec.h>
   #include <libswscale/swscale.h>
   #include <libavutil/pixdesc.h>
}

namespace videoformattest
{
    /** A 16-bit PNG: a horizontal ramp over the whole 16-bit range, the same in red, green and blue. */
    inline bool writeRamp16 (const juce::File& f, int w, int h)
    {
        const AVCodec* enc = avcodec_find_encoder_by_name ("png");
        if (enc == nullptr) return false;
        AVCodecContext* c = avcodec_alloc_context3 (enc);
        c->width = w; c->height = h; c->pix_fmt = AV_PIX_FMT_RGB48BE; c->time_base = { 1, 25 };
        bool ok = avcodec_open2 (c, enc, nullptr) >= 0;
        AVFrame* fr = av_frame_alloc();
        AVPacket* pk = av_packet_alloc();
        if (ok)
        {
            fr->format = c->pix_fmt; fr->width = w; fr->height = h;
            av_frame_get_buffer (fr, 0);
            for (int y = 0; y < h; ++y)
            {
                auto* row = fr->data[0] + y * fr->linesize[0];
                for (int x = 0; x < w; ++x)
                {
                    const auto v = (uint16_t) std::lround (65535.0 * x / (w - 1));
                    for (int k = 0; k < 3; ++k) { row[6 * x + 2 * k] = (uint8_t) (v >> 8); row[6 * x + 2 * k + 1] = (uint8_t) (v & 0xff); }
                }
            }
            ok = avcodec_send_frame (c, fr) >= 0 && avcodec_send_frame (c, nullptr) >= 0 && avcodec_receive_packet (c, pk) >= 0;
            if (ok) ok = f.replaceWithData (pk->data, (size_t) pk->size);
        }
        av_packet_free (&pk); av_frame_free (&fr); avcodec_free_context (&c);
        return ok;
    }

    /** The luma along the middle row of a file's first picture, at 16 bits. */
    inline std::vector<uint16_t> lumaRow (const juce::File& f, juce::String& pixFmt)
    {
        std::vector<uint16_t> out;
        AVFormatContext* fmt = nullptr;
        if (avformat_open_input (&fmt, f.getFullPathName().toRawUTF8(), nullptr, nullptr) < 0) return out;
        avformat_find_stream_info (fmt, nullptr);
        const int vi = av_find_best_stream (fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (vi >= 0)
        {
            const AVCodec* dc = avcodec_find_decoder (fmt->streams[vi]->codecpar->codec_id);
            AVCodecContext* d = avcodec_alloc_context3 (dc);
            avcodec_parameters_to_context (d, fmt->streams[vi]->codecpar);
            AVPacket* pk = av_packet_alloc();
            AVFrame* fr = av_frame_alloc();
            bool got = false;
            if (avcodec_open2 (d, dc, nullptr) >= 0)
                while (! got && av_read_frame (fmt, pk) >= 0)
                {
                    if (pk->stream_index == vi && avcodec_send_packet (d, pk) >= 0 && avcodec_receive_frame (d, fr) == 0) got = true;
                    av_packet_unref (pk);
                }
            if (got)
            {
                if (auto* n = av_get_pix_fmt_name ((AVPixelFormat) fr->format)) pixFmt = n;
                SwsContext* s = sws_getContext (fr->width, fr->height, (AVPixelFormat) fr->format, fr->width, fr->height, AV_PIX_FMT_YUV444P16LE,
                                                SWS_POINT | SWS_ACCURATE_RND, nullptr, nullptr, nullptr);
                AVFrame* o = av_frame_alloc();
                o->format = AV_PIX_FMT_YUV444P16LE; o->width = fr->width; o->height = fr->height;
                av_frame_get_buffer (o, 0);
                sws_scale (s, fr->data, fr->linesize, 0, fr->height, o->data, o->linesize);
                auto* row = (const uint16_t*) (o->data[0] + (fr->height / 2) * o->linesize[0]);
                out.assign (row, row + fr->width);
                av_frame_free (&o);
                sws_freeContext (s);
            }
            av_frame_free (&fr); av_packet_free (&pk); avcodec_free_context (&d);
        }
        avformat_close_input (&fmt);
        return out;
    }

    /** How far a picture's luma is from the source's, in steps of a 12-bit picture (RMS). 10 bits alone cost 1.15 of them. */
    inline double errorIn12BitSteps (const std::vector<uint16_t>& a, const std::vector<uint16_t>& b)
    {
        if (a.empty() || a.size() != b.size()) return 1e9;
        double sum = 0;
        for (size_t i = 0; i < a.size(); ++i) { const double d = ((double) a[i] - b[i]) / 16.0; sum += d * d; }
        return std::sqrt (sum / (double) a.size());
    }

    inline void tests (te::Engine&, const juce::File& dir)
    {
        namespace V = tonkori::video;
        juce::String err;
        const double rate = 48000.0;
        auto mix = dir.getChildFile ("vf_mix.wav");
        writeWav (mix, sine (rate, 4.0, 440.0, -10.0), rate, 32);

        // a numbered picture source (as in group 2): 50 frames, each showing its number in 8 blocks
        auto frames = dir.getChildFile ("vf_frames");
        frames.deleteRecursively(); frames.createDirectory();
        const int w = 640, h = 360;
        juce::PNGImageFormat png;
        for (int i = 0; i < 50; ++i)
        {
            juce::Image img (juce::Image::RGB, w, h, true);
            juce::Graphics g (img);
            g.fillAll (juce::Colour (40, 40, 40));
            for (int bit = 0; bit < 8; ++bit)
            {
                g.setColour ((i >> bit) & 1 ? juce::Colours::white : juce::Colours::black);
                g.fillRect (bit * w / 8, 0, w / 8, h / 4);
            }
            juce::FileOutputStream os (frames.getChildFile ("f" + juce::String (i).paddedLeft ('0', 4) + ".png"));
            png.writeImageToStream (img, os);
        }
        V::ExportParams base;
        base.source = juce::File (frames.getFullPathName() + "/f%04d.png");
        base.rangeStart = 0.0; base.rangeEnd = 2.0; base.audioWav = mix; base.timecode = "10:00:00:00";

        // the new and newly tested codecs: profile in the file, every frame in its place, the mix at its level
        struct Case { V::Codec codec; const char* ext; const char* name; const char* profile; bool hardware; };
        const Case cases[] = { { V::Codec::prores4444XQ, ".mov", "ProRes 4444 XQ", "XQ", false },
                               { V::Codec::dnxhr444, ".mov", "DNxHR 444", "444", false },
                               { V::Codec::dnxhr444, ".mxf", "DNxHR 444 in MXF", "444", false },
                               { V::Codec::hevc10, ".mp4", "HEVC 10-bit", "10", true } };
        for (auto& c : cases)
        {
            if (! V::isEncoderAvailable (c.codec)) { std::cout << "        (" << c.name << ": encoder not available on this machine, skipped)" << std::endl; continue; }
            auto p = base;
            p.codec = c.codec; p.width = 320; p.height = 180;
            p.output = dir.getChildFile (juce::String ("vf_") + juce::String (c.name).retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") + c.ext);
            p.output.deleteFile();
            juce::String used;
            const bool ok = V::exportVideo (p, {}, err, &used);
            if (! ok && c.hardware && err.startsWith ("Encoder setup failed"))
            {
                std::cout << "        (" << c.name << ": hardware encoder not available on this machine: " << err << ", skipped)" << std::endl;
                continue;
            }
            auto o = ok ? V::VideoFile::open (p.output, err) : nullptr;
            int bad = 0;
            if (o != nullptr) for (int i = 0; i < 50; i += 3) if (readCode (o->frameAt ((i + 0.5) / 25.0, 320, 180)) != i) ++bad;
            double peak = -100;
            if (o != nullptr && ! o->getInfo().audio.empty())
            {
                auto ax = dir.getChildFile ("vf_ax.wav");
                o->extractAudio (o->getInfo().audio[0].index, ax, 48000.0, {}, err);
                double r2 = 0; auto ab = readAll (ax, r2);
                if (ab.getNumSamples() > 0) peak = juce::Decibels::gainToDecibels ((double) ab.getMagnitude (0, 0, ab.getNumSamples()));
            }
            const auto describe = o != nullptr ? o->getInfo().describe() : err;
            std::cout << "        " << c.name << " (" << used << "): " << describe << ", frames off: " << bad << std::endl;
            check (ok && o != nullptr && o->getInfo().profile.containsIgnoreCase (c.profile) && bad == 0 && std::abs (peak + 10.0) < (c.hardware ? 0.6 : 0.01)
                       && o->getInfo().timecode == "10:00:00:00",
                   juce::String ("Video formats: ") + c.name + " carries its profile (" + (o != nullptr ? o->getInfo().profile : juce::String ("-")) + "), every frame in place, "
                       + "the mix at " + juce::String (peak, 2) + " dBFS, timecode 10:00:00:00" + (ok ? juce::String() : " (" + err + ")"));
        }

        // the bits a ProRes 4444 file keeps from a 16-bit source: 12 with Apple's encoder, 10 with FFmpeg's
        {
            auto rampDir = dir.getChildFile ("vf_ramp");
            rampDir.deleteRecursively(); rampDir.createDirectory();
            bool made = true;
            for (int i = 0; i < 4; ++i) made &= writeRamp16 (rampDir.getChildFile ("r" + juce::String (i).paddedLeft ('0', 4) + ".png"), 4096, 16);
            auto src = V::VideoFile::open (juce::File (rampDir.getFullPathName() + "/r%04d.png"), err);
            juce::String srcFmt;
            const auto srcRow = made ? lumaRow (rampDir.getChildFile ("r0000.png"), srcFmt) : std::vector<uint16_t>();
            const int srcLevels = (int) std::set<uint16_t> (srcRow.begin(), srcRow.end()).size();
            check (made && src != nullptr && srcLevels > 3500,
                   "Video formats: a 16-bit test ramp, 4096 wide (" + juce::String (srcLevels) + " luma levels in it, " + srcFmt + ")");
            if (made && src != nullptr)
                for (auto codec : { V::Codec::prores4444, V::Codec::prores4444XQ })
                {
                    auto p = base;
                    p.source = juce::File (rampDir.getFullPathName() + "/r%04d.png");
                    p.rangeEnd = 0.12; p.codec = codec;
                    p.output = dir.getChildFile (codec == V::Codec::prores4444 ? "vf_ramp_4444.mov" : "vf_ramp_xq.mov");
                    p.output.deleteFile();
                    juce::String used, fmt;
                    const bool ok = V::exportVideo (p, {}, err, &used);
                    const auto row = ok ? lumaRow (p.output, fmt) : std::vector<uint16_t>();
                    const double e = errorIn12BitSteps (row, srcRow);
                    const bool apple = used == "prores_videotoolbox";
                    // 10 bits alone are 1.15 steps of 12 bits away from the source (a quarter of a 10-bit step over the root of 12);
                    // (measured: 1.04 here, the codec smoothing a little of it back); a file that keeps 12 bits comes well under that
                    const bool okDepth = apple ? e < 0.8 : (e > 0.9 && e < 2.0);
                    const juce::String name = codec == V::Codec::prores4444 ? "ProRes 4444" : "ProRes 4444 XQ";
                    std::cout << "        " << name << " from 16 bits (" << used << "): " << juce::String (e, 3) << " steps of 12 bits from the source, decoded as " << fmt << std::endl;
                    if (V::lastEncoderFallback().isNotEmpty()) std::cout << "          passed over: " << V::lastEncoderFallback() << std::endl;
                    check (ok && okDepth,
                           "Video formats: " + name + " from a 16-bit source keeps " + juce::String (apple ? "12 bits (Apple's encoder" : "10 bits (FFmpeg's encoder; Apple's is used where the Mac offers it")
                               + "): " + juce::String (e, 2) + " steps of 12 bits from the source" + (ok ? juce::String() : " (" + err + ")"));
                }
        }

        // 8K: 7680 x 4320 in ProRes 422 HQ and DNxHR HQ, every frame still the right one
        for (auto codec : { V::Codec::proresHQ, V::Codec::dnxhrHQ })
        {
            auto p = base;
            p.codec = codec; p.width = 7680; p.height = 4320; p.rangeStart = 0.4; p.rangeEnd = 0.56;     // frames 10 to 13
            p.output = dir.getChildFile (codec == V::Codec::proresHQ ? "vf_8k_prores.mov" : "vf_8k_dnxhr.mov");
            p.output.deleteFile();
            const bool ok = V::exportVideo (p, {}, err);
            auto o = ok ? V::VideoFile::open (p.output, err) : nullptr;
            int bad = 0;
            if (o != nullptr) for (int i = 0; i < 4; ++i) if (readCode (o->frameAt ((i + 0.5) / 25.0, 320, 180)) != 10 + i) ++bad;
            const juce::String name = codec == V::Codec::proresHQ ? "ProRes 422 HQ" : "DNxHR HQ";
            std::cout << "        8K " << name << ": " << (o != nullptr ? o->getInfo().describe() : err) << ", frames off: " << bad << std::endl;
            check (ok && o != nullptr && o->getInfo().width == 7680 && o->getInfo().height == 4320 && bad == 0,
                   "Video formats: 8K (7680 x 4320) in " + name + ", every frame in place" + (ok ? juce::String() : " (" + err + ")"));
        }
    }
}

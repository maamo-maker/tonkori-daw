#include "BroadcastMxf.h"

extern "C"
{
   #include <libavformat/avformat.h>
   #include <libavcodec/avcodec.h>
   #include <libavutil/imgutils.h>
   #include <libavutil/opt.h>
   #include <libavutil/channel_layout.h>
   #include <libswscale/swscale.h>
}

namespace tonkori::video::broadcast
{
    namespace
    {
        juce::String err (int e)
        {
            char buf[AV_ERROR_MAX_STRING_SIZE] {};
            av_strerror (e, buf, sizeof (buf));
            return buf;
        }

        bool isImx (Format f) { return f == Format::imx50 || f == Format::imx40 || f == Format::imx30; }
        int imxRate (Format f) { return f == Format::imx50 ? 50000000 : (f == Format::imx40 ? 40000000 : 30000000); }

        struct CodecCtx { AVCodecContext* c = nullptr; ~CodecCtx() { avcodec_free_context (&c); } };
        struct Frame    { AVFrame* f = av_frame_alloc(); ~Frame() { av_frame_free (&f); } };
        struct Packet   { AVPacket* p = av_packet_alloc(); ~Packet() { av_packet_free (&p); } };
    }

    juce::String nameOf (Format f)
    {
        switch (f)
        {
            case Format::imx50:       return "IMX 50 (D-10, MPEG-2 4:2:2 intra, MXF)";
            case Format::imx40:       return "IMX 40 (D-10, MXF)";
            case Format::imx30:       return "IMX 30 (D-10, MXF)";
            case Format::dnxhd440x:   return "DNxHD 440x (1080p59.94, 10-bit, MXF)";
            case Format::dnxhd440:    return "DNxHD 440 (1080p59.94, 8-bit, MXF)";
            case Format::avcIntra100: return "AVC-Intra 100 (MXF)";
        }
        return {};
    }

    juce::StringArray names()
    {
        juce::StringArray a;
        for (auto f : { Format::imx50, Format::imx40, Format::imx30, Format::dnxhd440x, Format::dnxhd440, Format::avcIntra100 }) a.add (nameOf (f));
        return a;
    }

    bool isAvailable (Format f, juce::String& why)
    {
        why.clear();
        if (f == Format::avcIntra100)
        {
            why = "Writing AVC-Intra needs an H.264 High 4:2:2 Intra encoder: FFmpeg's is x264, under the GPL, which Tonkori does not ship, "
                  "and Apple's VideoToolbox makes no 10-bit 4:2:2 H.264. Tonkori reads AVC-Intra MXF files.";
            return false;
        }
        const char* enc = isImx (f) ? "mpeg2video" : "dnxhd";
        const char* mux = isImx (f) ? "mxf_d10" : "mxf";
        if (avcodec_find_encoder_by_name (enc) == nullptr) { why = juce::String ("this build's FFmpeg has no ") + enc + " encoder"; return false; }
        if (av_guess_format (mux, nullptr, nullptr) == nullptr) { why = juce::String ("this build's FFmpeg has no ") + mux + " muxer"; return false; }
        return true;
    }

    void frameFormat (const Params& p, int& w, int& h, int& num, int& den)
    {
        if (isImx (p.format))
        {
            w = 720;
            if (p.ntsc) { h = 512; num = 30000; den = 1001; }
            else        { h = 608; num = 25; den = 1; }
        }
        else { w = 1920; h = 1080; num = 60000; den = 1001; }
    }

    bool exportMxf (const Params& p, std::function<bool (double)> progress, juce::String& error)
    {
        juce::String why;
        if (! isAvailable (p.format, why)) { error = why; return false; }
        if (p.rangeEnd <= p.rangeStart) { error = "Nothing to export: the range is empty"; return false; }

        auto src = VideoFile::open (p.source, error);
        if (src == nullptr) return false;

        int w, h, num, den;
        frameFormat (p, w, h, num, den);
        const bool imx = isImx (p.format);
        const bool tenBit = p.format == Format::dnxhd440x;
        const int vbi = imx ? (p.ntsc ? 26 : 32) : 0;                  // lines of blanking above the picture
        const AVRational rate { num, den }, tb { den, num };

        // audio: the mix, 24-bit at 48 kHz; D-10 carries four channels
        juce::AudioBuffer<float> mix;
        if (p.audioWav.existsAsFile())
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (p.audioWav.createInputStream().release(), true));
            if (r == nullptr) { error = "Cannot read the mix " + p.audioWav.getFileName(); return false; }
            juce::AudioBuffer<float> in ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&in, 0, (int) r->lengthInSamples, 0, true, true);
            if (std::abs (r->sampleRate - 48000.0) < 0.5) mix = std::move (in);
            else
            {
                // MXF carries 48 kHz: the mix resampled (windowed sinc)
                const double ratio = r->sampleRate / 48000.0;
                const int outLen = (int) std::ceil (in.getNumSamples() / ratio);
                mix.setSize (in.getNumChannels(), outLen);
                for (int c = 0; c < in.getNumChannels(); ++c)
                {
                    juce::WindowedSincInterpolator interp;
                    std::vector<float> padded ((size_t) in.getNumSamples() + 256, 0.0f);
                    std::copy (in.getReadPointer (c), in.getReadPointer (c) + in.getNumSamples(), padded.begin());
                    interp.process (ratio, padded.data(), mix.getWritePointer (c), outLen);
                }
            }
        }
        const int outChannels = imx ? 4 : 2;

        AVFormatContext* oc = nullptr;
        int r = avformat_alloc_output_context2 (&oc, nullptr, imx ? "mxf_d10" : "mxf", p.output.getFullPathName().toRawUTF8());
        if (r < 0 || oc == nullptr) { error = "MXF muxer: " + err (r); return false; }
        std::unique_ptr<AVFormatContext, void (*) (AVFormatContext*)> ocGuard (oc, [] (AVFormatContext* c) { if (c->pb != nullptr) avio_closep (&c->pb); avformat_free_context (c); });
        if (p.timecode.isNotEmpty()) av_dict_set (&oc->metadata, "timecode", p.timecode.toRawUTF8(), 0);

        // picture encoder
        const AVCodec* vcodec = avcodec_find_encoder_by_name (imx ? "mpeg2video" : "dnxhd");
        CodecCtx vc;
        vc.c = avcodec_alloc_context3 (vcodec);
        auto* v = vc.c;
        v->width = w; v->height = h;
        v->time_base = tb; v->framerate = rate;
        v->sample_aspect_ratio = imx ? AVRational { p.ntsc ? 40 : 64, p.ntsc ? 33 : 45 } : AVRational { 1, 1 };    // 16:9 anamorphic
        if (imx)
        {
            v->pix_fmt = AV_PIX_FMT_YUV422P;
            v->bit_rate = v->rc_min_rate = v->rc_max_rate = imxRate (p.format);
            v->rc_buffer_size = (int) (imxRate (p.format) / (p.ntsc ? 29.97 : 25.0));
            v->rc_initial_buffer_occupancy = v->rc_buffer_size;
            v->gop_size = 0;
            // D-10 frames are constant size: stuffing fills each to it. FFmpeg's MPEG-2 encoder sizes its packet for the
            // stuffing only when it encodes slices on more than one thread, so it does
            v->thread_count = 4;
            v->thread_type = FF_THREAD_SLICE;
            v->max_b_frames = 0;
            v->flags |= AV_CODEC_FLAG_INTERLACED_DCT | AV_CODEC_FLAG_LOW_DELAY;
            v->intra_dc_precision = 2;                                   // 10-bit DC
            v->qmin = 1; v->qmax = 3;
            v->field_order = AV_FIELD_TT;
            v->color_primaries = p.ntsc ? AVCOL_PRI_SMPTE170M : AVCOL_PRI_BT470BG;
            v->colorspace = p.ntsc ? AVCOL_SPC_SMPTE170M : AVCOL_SPC_BT470BG;
            v->color_trc = AVCOL_TRC_BT709;
            av_opt_set_int (v->priv_data, "intra_vlc", 1, 0);
            av_opt_set_int (v->priv_data, "non_linear_quant", 1, 0);
            av_opt_set_int (v->priv_data, "seq_disp_ext", 1, 0);
        }
        else
        {
            v->pix_fmt = tenBit ? AV_PIX_FMT_YUV422P10LE : AV_PIX_FMT_YUV422P;
            v->bit_rate = 440000000;
            v->profile = AV_PROFILE_DNXHD;
            v->color_primaries = AVCOL_PRI_BT709; v->colorspace = AVCOL_SPC_BT709; v->color_trc = AVCOL_TRC_BT709;
        }
        if (oc->oformat->flags & AVFMT_GLOBALHEADER) v->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if ((r = avcodec_open2 (v, vcodec, nullptr)) < 0) { error = "Encoder setup failed: " + err (r); return false; }
        AVStream* vs = avformat_new_stream (oc, nullptr);
        avcodec_parameters_from_context (vs->codecpar, v);
        vs->time_base = tb;
        vs->avg_frame_rate = rate;
        if (p.timecode.isNotEmpty()) av_dict_set (&vs->metadata, "timecode", p.timecode.toRawUTF8(), 0);

        // sound: PCM, written straight into packets (one per frame)
        const AVCodec* acodec = avcodec_find_encoder (AV_CODEC_ID_PCM_S24LE);
        CodecCtx ac;
        ac.c = avcodec_alloc_context3 (acodec);
        ac.c->sample_rate = 48000;
        ac.c->sample_fmt = AV_SAMPLE_FMT_S32;
        av_channel_layout_default (&ac.c->ch_layout, outChannels);
        ac.c->time_base = { 1, 48000 };
        if ((r = avcodec_open2 (ac.c, acodec, nullptr)) < 0) { error = "Audio encoder: " + err (r); return false; }
        AVStream* as = avformat_new_stream (oc, nullptr);
        avcodec_parameters_from_context (as->codecpar, ac.c);
        as->time_base = { 1, 48000 };

        if ((r = avio_open (&oc->pb, p.output.getFullPathName().toRawUTF8(), AVIO_FLAG_WRITE)) < 0) { error = "Cannot write " + p.output.getFullPathName() + ": " + err (r); return false; }
        AVDictionary* opts = nullptr;
        if (imx) av_dict_set (&opts, "d10_channelcount", "4", 0);
        r = avformat_write_header (oc, &opts);
        av_dict_free (&opts);
        if (r < 0) { error = "MXF header: " + err (r); return false; }

        const AVPixelFormat srcFmt = AV_PIX_FMT_BGRA;
        SwsContext* sws = sws_getContext (w, h, srcFmt, w, h, v->pix_fmt, SWS_BICUBIC, nullptr, nullptr, nullptr);
        std::unique_ptr<SwsContext, void (*) (SwsContext*)> swsGuard (sws, [] (SwsContext* s) { sws_freeContext (s); });
        if (sws == nullptr) { error = "Pixel conversion setup failed"; return false; }
        if (imx)
        {
            // studio range, BT.601 for SD
            const int* coeffs = sws_getCoefficients (SWS_CS_ITU601);
            sws_setColorspaceDetails (sws, coeffs, 1, coeffs, 0, 0, 1 << 16, 1 << 16);
        }
        else
        {
            const int* coeffs = sws_getCoefficients (SWS_CS_ITU709);
            sws_setColorspaceDetails (sws, coeffs, 1, coeffs, 0, 0, 1 << 16, 1 << 16);
        }

        Frame vf, af;
        vf.f->format = v->pix_fmt; vf.f->width = w; vf.f->height = h;
        if ((r = av_frame_get_buffer (vf.f, 0)) < 0) { error = "Frame: " + err (r); return false; }
        Packet pkt;

        auto drain = [&] (AVCodecContext* c, AVStream* st, bool flush) -> bool
        {
            if (flush) avcodec_send_frame (c, nullptr);
            for (;;)
            {
                const int rr = avcodec_receive_packet (c, pkt.p);
                if (rr == AVERROR (EAGAIN) || rr == AVERROR_EOF) return true;
                if (rr < 0) { error = "Encoding: " + err (rr); return false; }
                av_packet_rescale_ts (pkt.p, c->time_base, st->time_base);
                pkt.p->stream_index = st->index;
                const int wr = av_interleaved_write_frame (oc, pkt.p);
                if (wr < 0) { error = "Writing: " + err (wr); return false; }
            }
        };

        const double fps = (double) num / den;
        const juce::int64 frames = (juce::int64) std::llround ((p.rangeEnd - p.rangeStart) * fps);
        const int mixStart = 0;
        juce::int64 audioWritten = 0;
        juce::Image canvas (juce::Image::ARGB, w, h, true);
        bool ok = true;
        for (juce::int64 k = 0; k < frames && ok; ++k)
        {
            const double t = p.rangeStart + (double) k / fps + 1.0e-6;
            const double srcT = t - p.videoStart;
            {
                juce::Graphics g (canvas);
                g.fillAll (juce::Colours::black);
                if (srcT >= 0 && srcT < src->getInfo().durationSec)
                {
                    auto img = src->frameAt (srcT, w, h - vbi);
                    if (img.isValid()) g.drawImage (img, 0, vbi, w, h - vbi, 0, 0, img.getWidth(), img.getHeight());
                }
            }
            if ((r = av_frame_make_writable (vf.f)) < 0) { error = "Frame: " + err (r); ok = false; break; }
            {
                juce::Image::BitmapData bd (canvas, juce::Image::BitmapData::readOnly);
                const uint8_t* in[4] = { bd.data, nullptr, nullptr, nullptr };
                const int inStride[4] = { bd.lineStride, 0, 0, 0 };
                sws_scale (sws, in, inStride, 0, h, vf.f->data, vf.f->linesize);
            }
            vf.f->pts = k;
            if (imx) vf.f->flags |= AV_FRAME_FLAG_INTERLACED | AV_FRAME_FLAG_TOP_FIELD_FIRST;
            if ((r = avcodec_send_frame (v, vf.f)) < 0) { error = "Encoding: " + err (r); ok = false; break; }
            ok = drain (v, vs, false);

            // the audio of this frame (48000 / fps samples, the remainder carried to keep it exact)
            const juce::int64 targetEnd = (juce::int64) std::llround ((double) (k + 1) * 48000.0 / fps);
            const int n = (int) (targetEnd - audioWritten);
            if (n > 0 && ok)
            {
                af.f->format = AV_SAMPLE_FMT_S32; af.f->sample_rate = 48000; af.f->nb_samples = n;
                av_channel_layout_default (&af.f->ch_layout, outChannels);
                av_frame_get_buffer (af.f, 0);
                auto* d = reinterpret_cast<int32_t*> (af.f->data[0]);
                for (int i = 0; i < n; ++i)
                    for (int c = 0; c < outChannels; ++c)
                    {
                        const juce::int64 s = mixStart + audioWritten + i;
                        float x = 0;
                        if (c < 2 && mix.getNumChannels() > 0 && s < mix.getNumSamples()) x = mix.getSample (juce::jmin (c, mix.getNumChannels() - 1), (int) s);
                        d[i * outChannels + c] = (int32_t) std::lrint (juce::jlimit (-1.0, 1.0 - 1.0 / 8388608.0, (double) x) * 8388608.0) * 256;
                    }
                af.f->pts = audioWritten;
                if ((r = avcodec_send_frame (ac.c, af.f)) < 0) { error = "Audio: " + err (r); ok = false; }
                else ok = drain (ac.c, as, false);
                av_frame_unref (af.f);
                audioWritten = targetEnd;
            }
            if (ok && progress && ! progress ((double) (k + 1) / (double) frames)) { error = "Cancelled"; ok = false; }
        }
        if (ok) ok = drain (v, vs, true) && drain (ac.c, as, true);
        if (ok && (r = av_write_trailer (oc)) < 0) { error = "Finalising: " + err (r); ok = false; }
        if (! ok) { ocGuard.reset(); p.output.deleteFile(); }
        return ok;
    }
}

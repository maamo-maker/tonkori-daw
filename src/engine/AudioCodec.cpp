#include "AudioCodec.h"
#include "SpeakerOrder.h"
#include "../model/ChannelNames.h"

extern "C"
{
   #include <libavformat/avformat.h>
   #include <libavcodec/avcodec.h>
   #include <libavutil/opt.h>
   #include <libavutil/audio_fifo.h>
   #include <libavutil/channel_layout.h>
   #include <libswresample/swresample.h>
}

namespace tonkori::codec
{
    namespace
    {
        juce::String avErr (int e)
        {
            char b[256] = {};
            av_strerror (e, b, sizeof (b));
            return juce::String (b);
        }

        struct Out { const char* muxer; const char* encoder; AVSampleFormat fmt; int rawBits; };

        /** The muxer and encoder for a format at a resolution. */
        Out outFor (Kind k, int bits)
        {
            const bool f64 = bits == -64, f32 = bits == -32;
            switch (k)
            {
                case Kind::wav:  return { "wav",  f64 ? "pcm_f64le" : f32 ? "pcm_f32le" : bits == 16 ? "pcm_s16le" : bits == 24 ? "pcm_s24le" : "pcm_s32le",
                                          f64 ? AV_SAMPLE_FMT_DBL : f32 ? AV_SAMPLE_FMT_FLT : bits == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32, bits > 0 ? bits : 0 };
                case Kind::aiff: return { "aiff", f64 ? "pcm_f64be" : f32 ? "pcm_f32be" : bits == 16 ? "pcm_s16be" : bits == 24 ? "pcm_s24be" : "pcm_s32be",
                                          f64 ? AV_SAMPLE_FMT_DBL : f32 ? AV_SAMPLE_FMT_FLT : bits == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32, bits > 0 ? bits : 0 };
                case Kind::caf:  return { "caf",  f64 ? "pcm_f64le" : f32 ? "pcm_f32le" : bits == 16 ? "pcm_s16le" : bits == 24 ? "pcm_s24le" : "pcm_s32le",
                                          f64 ? AV_SAMPLE_FMT_DBL : f32 ? AV_SAMPLE_FMT_FLT : bits == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32, bits > 0 ? bits : 0 };
                case Kind::flac: return { "flac", "flac", bits == 16 ? AV_SAMPLE_FMT_S16 : AV_SAMPLE_FMT_S32, bits == 16 ? 16 : 24 };
                case Kind::alac: return { "ipod", "alac", bits == 16 ? AV_SAMPLE_FMT_S16P : AV_SAMPLE_FMT_S32P, bits == 16 ? 16 : 24 };
               #if JUCE_MAC
                case Kind::aac:  return { "ipod", "aac_at", AV_SAMPLE_FMT_S16, 0 };
               #else
                case Kind::aac:  return { "ipod", "aac", AV_SAMPLE_FMT_FLTP, 0 };
               #endif
                case Kind::mp3:  return { "mp3", "libmp3lame", AV_SAMPLE_FMT_FLTP, 0 };
                case Kind::opus: return { "opus", "libopus", AV_SAMPLE_FMT_FLT, 0 };
                case Kind::vorbis: break;
            }
            return { nullptr, nullptr, AV_SAMPLE_FMT_NONE, 0 };
        }

        /** The sample format to give the encoder: the wanted one if it takes it, otherwise its first. */
        AVSampleFormat pickFormat (AVCodecContext* c, AVSampleFormat want)
        {
            const void* list = nullptr; int n = 0;
            if (avcodec_get_supported_config (c, nullptr, AV_CODEC_CONFIG_SAMPLE_FORMAT, 0, &list, &n) < 0 || list == nullptr || n <= 0) return want;
            auto* fmts = static_cast<const AVSampleFormat*> (list);
            for (int i = 0; i < n; ++i) if (fmts[i] == want) return want;
            return fmts[0];
        }

        template <typename T, void (*Free) (T**)>
        struct Ptr { T* p = nullptr; ~Ptr() { if (p != nullptr) Free (&p); } T* operator->() const { return p; } };

        void freeFrame (AVFrame** f) { av_frame_free (f); }
        void freePacket (AVPacket** p) { av_packet_free (p); }
        void freeCodec (AVCodecContext** c) { avcodec_free_context (c); }
        void freeSwr (SwrContext** s) { swr_free (s); }
        void freeFifo (AVAudioFifo** f) { if (*f != nullptr) av_audio_fifo_free (*f); *f = nullptr; }
        void closeInput (AVFormatContext** f) { avformat_close_input (f); }

        juce::Result encodeVorbis (juce::AudioFormatReader& reader, const juce::File& out, const Options& o, const std::function<bool (double)>& progress)
        {
            juce::OggVorbisAudioFormat ogg;
            const auto choices = ogg.getQualityOptions();
            int quality = 0;
            const int want = o.kbps > 0 ? o.kbps : 256;
            for (int i = 0; i < choices.size(); ++i) if (choices[i].getIntValue() <= want) quality = i;
            juce::StringPairArray meta;
            if (o.title.isNotEmpty()) meta.set (juce::OggVorbisAudioFormat::id3title, o.title);
            meta.set (juce::OggVorbisAudioFormat::encoderName, o.originator);
            std::unique_ptr<juce::OutputStream> os (out.createOutputStream().release());
            if (os == nullptr) return juce::Result::fail ("Can't write " + out.getFullPathName());
            std::unique_ptr<juce::AudioFormatWriter> w (ogg.createWriterFor (os.get(), reader.sampleRate, reader.numChannels, 16, meta, quality));
            if (w == nullptr) return juce::Result::fail ("Ogg Vorbis takes up to 192 kHz and 8 channels");
            os.release();
            const juce::int64 block = 8192;
            for (juce::int64 at = 0; at < reader.lengthInSamples; at += block)
            {
                if (progress && ! progress ((double) at / (double) reader.lengthInSamples)) { w.reset(); out.deleteFile(); return juce::Result::fail ("stopped"); }
                if (! w->writeFromAudioReader (reader, at, (int) juce::jmin (block, reader.lengthInSamples - at))) { w.reset(); out.deleteFile(); return juce::Result::fail ("Writing failed"); }
            }
            return juce::Result::ok();
        }
    }

    const std::vector<Format>& formats()
    {
        static const std::vector<Format> f {
            { Kind::wav,    "WAV (BWF)",   "wav",  false, { 24, 16, 32, -32, -64 }, {}, {} },
            { Kind::aiff,   "AIFF",        "aif",  false, { 24, 16, 32, -32, -64 }, {}, {} },
            { Kind::caf,    "CAF",         "caf",  false, { 24, 16, 32, -32, -64 }, {}, {} },
            { Kind::flac,   "FLAC",        "flac", false, { 24, 16 }, {}, {} },
            { Kind::alac,   "Apple Lossless (ALAC)", "m4a", false, { 24, 16 }, {}, {} },
            { Kind::aac,    "AAC",         "m4a",  true,  {}, { 256, 320, 192, 128 }, { 44100, 48000 } },
            { Kind::mp3,    "MP3",         "mp3",  true,  {}, { 320, 256, 192, 128 }, { 44100, 48000 } },
            { Kind::vorbis, "Ogg Vorbis",  "ogg",  true,  {}, { 256, 320, 192, 128 }, { 44100, 48000 } },
            { Kind::opus,   "Opus",        "opus", true,  {}, { 256, 192, 128, 96 }, { 48000 } },
        };
        return f;
    }

    const Format& formatFor (Kind k)
    {
        for (auto& f : formats()) if (f.kind == k) return f;
        return formats().front();
    }

    juce::String resolutionName (int bits)
    {
        return bits < 0 ? juce::String (-bits) + "-bit float" : juce::String (bits) + "-bit";
    }

    bool available (Kind k)
    {
        if (k == Kind::vorbis) return true;
        const auto o = outFor (k, 24);
        return o.encoder != nullptr && avcodec_find_encoder_by_name (o.encoder) != nullptr && av_guess_format (o.muxer, nullptr, nullptr) != nullptr;
    }

    int rateFor (Kind k, int rate)
    {
        const auto& f = formatFor (k);
        if (f.rates.empty()) return rate;
        for (int r : f.rates) if (r == rate) return rate;
        return f.rates.back();
    }

    //==============================================================================
    juce::Result encode (const juce::File& wavIn, const juce::File& out, Kind kind, const Options& o, std::function<bool (double)> progress)
    {
        juce::AudioFormatManager fm;
        fm.registerFormat (new juce::WavAudioFormat(), true);
        if (out == wavIn) return juce::Result::fail ("The file can't be written over its own source");
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wavIn));
        if (reader == nullptr) return juce::Result::fail ("Can't read " + wavIn.getFileName());
        out.deleteFile();
        if (kind == Kind::vorbis) return encodeVorbis (*reader, out, o, progress);

        const int nch = (int) reader->numChannels, rate = (int) reader->sampleRate;
        const auto& fmtInfo = formatFor (kind);
        if (! fmtInfo.rates.empty() && std::find (fmtInfo.rates.begin(), fmtInfo.rates.end(), rate) == fmtInfo.rates.end())
            return juce::Result::fail (fmtInfo.name + " is written at " + juce::String (rateFor (kind, rate) / 1000.0, 1) + " kHz; the mix is at " + juce::String (rate / 1000.0, 1));
        const auto spec = outFor (kind, o.bits);
        const AVCodec* codec = spec.encoder != nullptr ? avcodec_find_encoder_by_name (spec.encoder) : nullptr;
        if (codec == nullptr) return juce::Result::fail ("This build has no " + fmtInfo.name + " encoder");

        AVFormatContext* oc = nullptr;
        int r = avformat_alloc_output_context2 (&oc, nullptr, spec.muxer, out.getFullPathName().toRawUTF8());
        if (r < 0 || oc == nullptr) return juce::Result::fail ("Container: " + avErr (r));
        struct OcGuard { AVFormatContext* oc; ~OcGuard() { if (oc->pb != nullptr && ! (oc->oformat->flags & AVFMT_NOFILE)) avio_closep (&oc->pb); avformat_free_context (oc); } } ocGuard { oc };
        bool done = false;
        struct Cleanup { const juce::File& f; bool& ok; ~Cleanup() { if (! ok) f.deleteFile(); } } cleanup { out, done };

        Ptr<AVCodecContext, freeCodec> enc; enc.p = avcodec_alloc_context3 (codec);
        av_channel_layout_default (&enc->ch_layout, nch);
        enc->sample_rate = rate;
        enc->time_base = { 1, rate };
        enc->sample_fmt = pickFormat (enc.p, spec.fmt);
        if (spec.rawBits > 0) enc->bits_per_raw_sample = spec.rawBits;
        if (fmtInfo.lossy) enc->bit_rate = (juce::int64) (o.kbps > 0 ? o.kbps : fmtInfo.bitRates.front()) * 1000;
        if (kind == Kind::flac) enc->compression_level = 8;
        if (oc->oformat->flags & AVFMT_GLOBALHEADER) enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if ((r = avcodec_open2 (enc.p, codec, nullptr)) < 0) return juce::Result::fail (fmtInfo.name + " encoder: " + avErr (r));

        AVStream* st = avformat_new_stream (oc, nullptr);
        avcodec_parameters_from_context (st->codecpar, enc.p);
        st->time_base = enc->time_base;

        // metadata: the title, and for WAV the BWF chunk
        if (o.title.isNotEmpty()) av_dict_set (&oc->metadata, "title", o.title.toRawUTF8(), 0);
        av_dict_set (&oc->metadata, "encoder", o.originator.toRawUTF8(), 0);
        AVDictionary* muxOpts = nullptr;
        if (kind == Kind::wav)
        {
            const auto now = juce::Time::getCurrentTime();
            av_dict_set (&oc->metadata, "description", o.description.substring (0, 255).toRawUTF8(), 0);
            av_dict_set (&oc->metadata, "originator", o.originator.substring (0, 31).toRawUTF8(), 0);
            av_dict_set (&oc->metadata, "origination_date", now.formatted ("%Y-%m-%d").toRawUTF8(), 0);
            av_dict_set (&oc->metadata, "origination_time", now.formatted ("%H:%M:%S").toRawUTF8(), 0);
            if (o.timeReference >= 0) av_dict_set (&oc->metadata, "time_reference", juce::String (o.timeReference).toRawUTF8(), 0);
            av_dict_set (&oc->metadata, "coding_history", ("A=PCM,F=" + juce::String (rate) + ",W=" + juce::String (std::abs (o.bits)) + ",T=" + o.originator).toRawUTF8(), 0);
            av_dict_set (&muxOpts, "write_bext", "1", 0);
            av_dict_set (&muxOpts, "rf64", "auto", 0);                  // RF64 past 4 GB
        }
        else if (o.description.isNotEmpty())
            av_dict_set (&oc->metadata, "comment", o.description.toRawUTF8(), 0);   // the session, where the format has no BWF chunk

        if (! (oc->oformat->flags & AVFMT_NOFILE))
            if ((r = avio_open (&oc->pb, out.getFullPathName().toRawUTF8(), AVIO_FLAG_WRITE)) < 0) { av_dict_free (&muxOpts); return juce::Result::fail ("Can't write " + out.getFullPathName() + ": " + avErr (r)); }
        r = avformat_write_header (oc, &muxOpts);
        av_dict_free (&muxOpts);
        if (r < 0) return juce::Result::fail ("Header: " + avErr (r));

        Ptr<SwrContext, freeSwr> swr;
        AVChannelLayout inLayout;
        av_channel_layout_default (&inLayout, nch);
        swr_alloc_set_opts2 (&swr.p, &enc->ch_layout, enc->sample_fmt, rate, &inLayout, AV_SAMPLE_FMT_FLTP, rate, 0, nullptr);
        if (swr.p == nullptr || swr_init (swr.p) < 0) return juce::Result::fail ("Sample format conversion could not start");
        Ptr<AVAudioFifo, freeFifo> fifo; fifo.p = av_audio_fifo_alloc (enc->sample_fmt, nch, 8192);
        Ptr<AVPacket, freePacket> pkt; pkt.p = av_packet_alloc();
        Ptr<AVFrame, freeFrame> frame; frame.p = av_frame_alloc();

        const int frameSize = enc->frame_size > 0 && ! (codec->capabilities & AV_CODEC_CAP_VARIABLE_FRAME_SIZE) ? enc->frame_size : 4096;
        juce::int64 pts = 0;
        auto drain = [&] () -> bool
        {
            for (;;)
            {
                const int rr = avcodec_receive_packet (enc.p, pkt.p);
                if (rr == AVERROR (EAGAIN) || rr == AVERROR_EOF) return true;
                if (rr < 0) return false;
                av_packet_rescale_ts (pkt.p, enc->time_base, st->time_base);
                pkt->stream_index = st->index;
                if (av_interleaved_write_frame (oc, pkt.p) < 0) return false;
            }
        };
        auto sendFrames = [&] (bool flush) -> bool
        {
            while (av_audio_fifo_size (fifo.p) >= frameSize || (flush && av_audio_fifo_size (fifo.p) > 0))
            {
                const int n = juce::jmin (frameSize, av_audio_fifo_size (fifo.p));
                av_frame_unref (frame.p);
                frame->nb_samples = (codec->capabilities & AV_CODEC_CAP_SMALL_LAST_FRAME) || (codec->capabilities & AV_CODEC_CAP_VARIABLE_FRAME_SIZE) ? n : frameSize;
                frame->format = enc->sample_fmt;
                av_channel_layout_copy (&frame->ch_layout, &enc->ch_layout);
                frame->sample_rate = rate;
                if (av_frame_get_buffer (frame.p, 0) < 0) return false;
                if (frame->nb_samples > n) av_samples_set_silence (frame->extended_data, 0, frame->nb_samples, nch, enc->sample_fmt);   // a whole last frame, padded
                av_audio_fifo_read (fifo.p, (void**) frame->extended_data, n);
                frame->pts = pts;
                pts += n;
                if (avcodec_send_frame (enc.p, frame.p) < 0 || ! drain()) return false;
            }
            return true;
        };

        juce::AudioBuffer<float> in (nch, 8192);
        std::vector<uint8_t*> converted (8, nullptr);
        int convertedSize = 0;
        for (juce::int64 at = 0; at < reader->lengthInSamples; at += in.getNumSamples())
        {
            if (progress && ! progress ((double) at / (double) reader->lengthInSamples)) return juce::Result::fail ("stopped");
            const int n = (int) juce::jmin ((juce::int64) in.getNumSamples(), reader->lengthInSamples - at);
            reader->read (&in, 0, n, at, true, true);
            uint8_t** outData = nullptr;
            if (av_samples_alloc_array_and_samples (&outData, &convertedSize, nch, n, enc->sample_fmt, 0) < 0) return juce::Result::fail ("Out of memory");
            const uint8_t* inData[64] = {};
            for (int c = 0; c < nch && c < 64; ++c) inData[c] = reinterpret_cast<const uint8_t*> (in.getReadPointer (c));
            const int got = swr_convert (swr.p, outData, n, inData, n);
            const bool ok = got >= 0 && av_audio_fifo_write (fifo.p, (void**) outData, got) == got;
            av_freep (&outData[0]); av_freep (&outData);
            if (! ok || ! sendFrames (false)) return juce::Result::fail ("Encoding failed");
        }
        if (! sendFrames (true) || avcodec_send_frame (enc.p, nullptr) < 0 || ! drain()) return juce::Result::fail ("Encoding failed at the end");
        if ((r = av_write_trailer (oc)) < 0) return juce::Result::fail ("Trailer: " + avErr (r));
        juce::ignoreUnused (converted);
        done = true;
        return juce::Result::ok();
    }

    //==============================================================================
    bool preferDecoding (const juce::File& f)
    {
        return f.hasFileExtension ("mp3;m4a;mp4;aac;m4b");
    }

    bool canDecode (const juce::File& f)
    {
        Ptr<AVFormatContext, closeInput> ic;
        if (avformat_open_input (&ic.p, f.getFullPathName().toRawUTF8(), nullptr, nullptr) < 0) return false;
        if (avformat_find_stream_info (ic.p, nullptr) < 0) return false;
        const AVCodec* dec = nullptr;
        return av_find_best_stream (ic.p, AVMEDIA_TYPE_AUDIO, -1, -1, &dec, 0) >= 0 && dec != nullptr;
    }

    Probe probe (const juce::File& f)
    {
        Probe p;
        Ptr<AVFormatContext, closeInput> ic;
        if (avformat_open_input (&ic.p, f.getFullPathName().toRawUTF8(), nullptr, nullptr) < 0) return p;
        if (avformat_find_stream_info (ic.p, nullptr) < 0) return p;
        const AVCodec* dec = nullptr;
        const int si = av_find_best_stream (ic.p, AVMEDIA_TYPE_AUDIO, -1, -1, &dec, 0);
        if (si < 0) return p;
        auto* par = ic->streams[si]->codecpar;
        p.opened = true;
        p.rate = par->sample_rate;
        p.channels = par->ch_layout.nb_channels;
        p.bits = par->bits_per_raw_sample > 0 ? par->bits_per_raw_sample : 0;
        if (p.bits == 0 && par->codec_id != AV_CODEC_ID_MP3 && par->codec_id != AV_CODEC_ID_AAC) p.bits = par->bits_per_coded_sample;
        p.codec = avcodec_get_name (par->codec_id);
        p.seconds = ic->duration > 0 ? (double) ic->duration / AV_TIME_BASE : 0.0;
        for (AVDictionary* d : { ic->metadata, ic->streams[si]->metadata })
        {
            const AVDictionaryEntry* e = nullptr;
            while ((e = av_dict_get (d, "", e, AV_DICT_IGNORE_SUFFIX)) != nullptr)
                p.tags.set (juce::String::fromUTF8 (e->key).toLowerCase(), juce::String::fromUTF8 (e->value));
        }
        return p;
    }

    juce::Result decodeToWav (const juce::File& in, const juce::File& wavOut, std::function<bool (double)> progress)
    {
        Ptr<AVFormatContext, closeInput> ic;
        int r = avformat_open_input (&ic.p, in.getFullPathName().toRawUTF8(), nullptr, nullptr);
        if (r < 0) return juce::Result::fail ("Can't open " + in.getFileName() + ": " + avErr (r));
        if ((r = avformat_find_stream_info (ic.p, nullptr)) < 0) return juce::Result::fail ("Can't read " + in.getFileName() + ": " + avErr (r));
        const AVCodec* dec = nullptr;
        const int si = av_find_best_stream (ic.p, AVMEDIA_TYPE_AUDIO, -1, -1, &dec, 0);
        if (si < 0 || dec == nullptr) return juce::Result::fail (in.getFileName() + " has no audio this build can decode");
        AVStream* st = ic->streams[si];
        Ptr<AVCodecContext, freeCodec> c; c.p = avcodec_alloc_context3 (dec);
        avcodec_parameters_to_context (c.p, st->codecpar);
        c->pkt_timebase = st->time_base;
        if ((r = avcodec_open2 (c.p, dec, nullptr)) < 0) return juce::Result::fail ("Decoder: " + avErr (r));
        const int nch = juce::jlimit (1, 64, c->ch_layout.nb_channels), rate = c->sample_rate;
        if (rate <= 0) return juce::Result::fail ("No sample rate in " + in.getFileName());

        // the BWF description and time reference come across
        juce::StringPairArray meta;
        auto tag = [&] (const char* key) { auto* e = av_dict_get (ic->metadata, key, nullptr, 0); return e != nullptr ? juce::String::fromUTF8 (e->value) : juce::String(); };
        if (tag ("time_reference").isNotEmpty())
            meta = juce::WavAudioFormat::createBWAVMetadata (tag ("description"), tag ("originator"), tag ("originator_reference"), juce::Time::getCurrentTime(),
                                                             tag ("time_reference").getLargeIntValue(), tag ("coding_history"));

        wavOut.deleteFile();
        std::unique_ptr<juce::OutputStream> os (wavOut.createOutputStream().release());
        if (os == nullptr) return juce::Result::fail ("Can't write " + wavOut.getFullPathName());
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned) nch, 32, meta, 0));
        if (w == nullptr) return juce::Result::fail ("Can't write a WAV at " + juce::String (rate) + " Hz");
        os.release();
        bool ok = false;
        struct Cleanup { std::unique_ptr<juce::AudioFormatWriter>& w; const juce::File& f; bool& ok; ~Cleanup() { if (! ok) { w.reset(); f.deleteFile(); } } } cleanup { w, wavOut, ok };

        // every channel as it is in the file, put in the order of a bed and named
        const auto order = speakers::orderOf (c->ch_layout);
        Ptr<SwrContext, freeSwr> swr;
        swr.p = speakers::channelsUntouched (nch, c->sample_fmt, rate, AV_SAMPLE_FMT_FLTP, rate);
        if (swr.p == nullptr || swr_init (swr.p) < 0) return juce::Result::fail ("Sample format conversion could not start");

        Ptr<AVPacket, freePacket> pkt; pkt.p = av_packet_alloc();
        Ptr<AVFrame, freeFrame> frame; frame.p = av_frame_alloc();
        const double duration = ic->duration > 0 ? (double) ic->duration / AV_TIME_BASE : 0.0;
        juce::AudioBuffer<float> buf (nch, 4096);
        juce::int64 written = 0;
        auto take = [&] () -> bool
        {
            for (;;)
            {
                const int rr = avcodec_receive_frame (c.p, frame.p);
                if (rr == AVERROR (EAGAIN) || rr == AVERROR_EOF) return true;
                if (rr < 0) return false;
                const int n = frame->nb_samples;
                if (buf.getNumSamples() < n + 64) buf.setSize (nch, n + 64, false, false, true);
                uint8_t* outPtr[64] = {};
                order.place (outPtr, buf);
                const int got = swr_convert (swr.p, outPtr, buf.getNumSamples(), (const uint8_t**) frame->extended_data, n);
                if (got < 0 || ! w->writeFromAudioSampleBuffer (buf, 0, got)) return false;
                written += got;
                av_frame_unref (frame.p);
            }
        };
        while ((r = av_read_frame (ic.p, pkt.p)) >= 0)
        {
            if (pkt->stream_index == si)
            {
                if (progress && duration > 0 && ! progress (juce::jlimit (0.0, 1.0, (double) written / (duration * rate)))) { av_packet_unref (pkt.p); return juce::Result::fail ("stopped"); }
                if (avcodec_send_packet (c.p, pkt.p) < 0) { av_packet_unref (pkt.p); continue; }      // a damaged packet: skip it
                if (! take()) { av_packet_unref (pkt.p); return juce::Result::fail ("Decoding " + in.getFileName() + " failed"); }
            }
            av_packet_unref (pkt.p);
        }
        avcodec_send_packet (c.p, nullptr);
        if (! take()) return juce::Result::fail ("Decoding " + in.getFileName() + " failed at the end");
        if (written == 0) return juce::Result::fail (in.getFileName() + " holds no audio");
        ok = true;
        w.reset();
        if (nch > 1)
        {
            auto names = order.names;
            bool known = order.known;
            // a recorder's own names (Boom, Lav 1) say more than the speakers do
            if (rec::field::Recording rec; rec::field::read (in, rec) && rec.channels == nch && ! rec.channelNames.contains (juce::String()))
            {
                names.clear();
                for (int ch : order.from) names.add (rec.channelNames[ch]);
                known = true;
            }
            channelnames::write (wavOut, names, known);
        }
        return juce::Result::ok();
    }
}

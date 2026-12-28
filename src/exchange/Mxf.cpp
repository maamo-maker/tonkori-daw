#include "Mxf.h"
#include "../model/Timecode.h"

extern "C"
{
   #include <libavformat/avformat.h>
   #include <libavcodec/avcodec.h>
   #include <libavutil/opt.h>
   #include <libavutil/channel_layout.h>
}

namespace tonkori::exchange::mxf
{
namespace
{
    juce::String avErr (int e)
    {
        char b[256] = {};
        av_strerror (e, b, sizeof (b));
        return juce::String (b);
    }

    struct Input
    {
        AVFormatContext* p = nullptr;
        ~Input() { if (p != nullptr) avformat_close_input (&p); }
    };

    struct Decoder
    {
        AVCodecContext* p = nullptr;
        ~Decoder() { if (p != nullptr) avcodec_free_context (&p); }
    };

    juce::String meta (AVDictionary* d, const char* key)
    {
        if (auto* e = av_dict_get (d, key, nullptr, 0)) return juce::String::fromUTF8 (e->value);
        return {};
    }

    bool isFloatFormat (int f)
    {
        return f == AV_SAMPLE_FMT_FLT || f == AV_SAMPLE_FMT_FLTP || f == AV_SAMPLE_FMT_DBL || f == AV_SAMPLE_FMT_DBLP;
    }

    int bitsOf (const AVCodecParameters* p)
    {
        if (p->bits_per_raw_sample > 0) return p->bits_per_raw_sample;
        if (p->bits_per_coded_sample > 0) return p->bits_per_coded_sample;
        return av_get_bits_per_sample (p->codec_id);
    }

    /** "01:00:00:00" (or with ';') -> samples since midnight at sr, counted at fps. */
    juce::int64 timecodeSamples (const juce::String& text, int sr, double fps)
    {
        if (text.isEmpty() || fps <= 0) return 0;
        const bool drop = text.containsChar (';');
        const auto& rate = tc::rate (tc::closestRate (fps, drop));
        if (auto frames = tc::parse (text, rate))
            return (juce::int64) std::llround (tc::secondsFromFrames (*frames, rate) * sr);
        return 0;
    }
}

//==============================================================================
bool isMxf (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return false;
    uint8_t k[14] {};
    if (in.read (k, 14) != 14) return false;
    // partition pack key: 06 0E 2B 34 02 05 01 01 0D 01 02 01 01 xx (a run-in, if any, is rare)
    return k[0] == 0x06 && k[1] == 0x0E && k[2] == 0x2B && k[3] == 0x34 && k[4] == 0x02 && k[5] == 0x05
           && k[8] == 0x0D && k[9] == 0x01 && k[10] == 0x02 && k[11] == 0x01 && k[12] == 0x01;
}

Info probe (const juce::File& f)
{
    Info i;
    Input ic;
    int r = avformat_open_input (&ic.p, f.getFullPathName().toRawUTF8(), nullptr, nullptr);
    if (r < 0) { i.error = avErr (r); return i; }
    if ((r = avformat_find_stream_info (ic.p, nullptr)) < 0) { i.error = avErr (r); return i; }
    i.opened = true;
    i.materialUmid = meta (ic.p->metadata, "material_package_umid");
    i.timecode = meta (ic.p->metadata, "timecode");
    i.name = meta (ic.p->metadata, "material_package_name");
    for (unsigned s = 0; s < ic.p->nb_streams; ++s)
    {
        auto* st = ic.p->streams[s];
        if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && (st->disposition & AV_DISPOSITION_ATTACHED_PIC) == 0) ++i.videoStreams;
        if (st->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) continue;
        ++i.audioStreams;
        i.channels += juce::jmax (1, st->codecpar->ch_layout.nb_channels);
        i.rate = juce::jmax (i.rate, st->codecpar->sample_rate);
        i.bits = juce::jmax (i.bits, bitsOf (st->codecpar));
        i.isFloat = i.isFloat || st->codecpar->codec_id == AV_CODEC_ID_PCM_F32LE || st->codecpar->codec_id == AV_CODEC_ID_PCM_F64LE;
        if (st->duration > 0) i.length = juce::jmax (i.length, (juce::int64) av_rescale_q (st->duration, st->time_base, AVRational { 1, juce::jmax (1, st->codecpar->sample_rate) }));
        if (i.fileUmid.isEmpty()) i.fileUmid = meta (st->metadata, "file_package_umid");
        if (i.timecode.isEmpty()) i.timecode = meta (st->metadata, "timecode");
    }
    return i;
}

bool isAudioOnly (const juce::File& f)
{
    if (! isMxf (f)) return false;
    const auto i = probe (f);
    return i.opened && i.audioStreams > 0 && i.videoStreams == 0;
}

//==============================================================================
juce::Result decodeToWav (const juce::File& file, const juce::File& wav, double fps, const std::function<bool (double)>& progress)
{
    Input ic;
    int r = avformat_open_input (&ic.p, file.getFullPathName().toRawUTF8(), nullptr, nullptr);
    if (r < 0) return juce::Result::fail ("Can't open " + file.getFileName() + ": " + avErr (r));
    if ((r = avformat_find_stream_info (ic.p, nullptr)) < 0) return juce::Result::fail ("Can't read " + file.getFileName() + ": " + avErr (r));

    struct Stream { int index; int firstChannel; int channels; std::unique_ptr<Decoder> dec; };
    std::vector<Stream> streams;
    int totalChannels = 0, rate = 0, bits = 16;
    bool anyFloat = false;
    juce::String tcText = meta (ic.p->metadata, "timecode");
    for (unsigned s = 0; s < ic.p->nb_streams; ++s)
    {
        auto* st = ic.p->streams[s];
        if (st->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) { st->discard = AVDISCARD_ALL; continue; }
        const auto* codec = avcodec_find_decoder (st->codecpar->codec_id);
        if (codec == nullptr) return juce::Result::fail ("No decoder for " + juce::String (avcodec_get_name (st->codecpar->codec_id)) + " in " + file.getFileName());
        auto d = std::make_unique<Decoder>();
        d->p = avcodec_alloc_context3 (codec);
        avcodec_parameters_to_context (d->p, st->codecpar);
        if ((r = avcodec_open2 (d->p, codec, nullptr)) < 0) return juce::Result::fail ("Decoder: " + avErr (r));
        const int ch = juce::jmax (1, st->codecpar->ch_layout.nb_channels);
        if (rate == 0) rate = st->codecpar->sample_rate;
        else if (rate != st->codecpar->sample_rate) return juce::Result::fail (file.getFileName() + " has audio tracks at different rates");
        bits = juce::jmax (bits, juce::jmin (32, bitsOf (st->codecpar)));
        anyFloat = anyFloat || isFloatFormat (d->p->sample_fmt);
        if (tcText.isEmpty()) tcText = meta (st->metadata, "timecode");
        streams.push_back ({ (int) s, totalChannels, ch, std::move (d) });
        totalChannels += ch;
    }
    if (streams.empty() || rate <= 0) return juce::Result::fail (file.getFileName() + " has no audio");

    // the WAV: integers stay integers (bit for bit), float stays float
    const int outBits = anyFloat ? 32 : (bits <= 16 ? 16 : bits <= 24 ? 24 : 32);
    std::unordered_map<juce::String, juce::String> metadata;
    if (const auto ref = timecodeSamples (tcText, rate, fps); ref > 0) metadata[juce::WavAudioFormat::bwavTimeReference] = juce::String (ref);
    metadata[juce::WavAudioFormat::bwavDescription] = file.getFileName();
    wav.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (wav);
    if (! static_cast<juce::FileOutputStream*> (os.get())->openedOk()) return juce::Result::fail ("Can't write " + wav.getFullPathName());
    juce::WavAudioFormat wavFormat;
    auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (totalChannels).withBitsPerSample (outBits)
                    .withMetadataValues (metadata);
    if (anyFloat) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = wavFormat.createWriterFor (os, opts);
    if (writer == nullptr) return juce::Result::fail ("Can't write " + wav.getFullPathName());

    // per output channel: samples decoded and not yet written (left-justified int32, or float)
    std::vector<std::vector<int>> qi ((size_t) totalChannels);
    std::vector<std::vector<float>> qf ((size_t) totalChannels);
    size_t done = 0;                                       // samples already written from the front of every queue
    auto available = [&]
    {
        size_t n = std::numeric_limits<size_t>::max();
        for (int c = 0; c < totalChannels; ++c) n = std::min (n, (anyFloat ? qf[(size_t) c].size() : qi[(size_t) c].size()) - done);
        return n;
    };
    auto flush = [&] (bool all) -> bool
    {
        const auto n = available();
        if (n == 0 || (! all && n < 32768)) return true;
        bool ok;
        if (anyFloat)
        {
            std::vector<const float*> p;
            for (auto& q : qf) p.push_back (q.data() + done);
            ok = writer->writeFromFloatArrays (p.data(), totalChannels, (int) n);
        }
        else
        {
            std::vector<const int*> p;
            for (auto& q : qi) p.push_back (q.data() + done);
            p.push_back (nullptr);
            ok = writer->write (p.data(), (int) n);
        }
        done += n;
        if (done > (1u << 20))                             // drop what's written now and then
        {
            for (auto& q : qi) q.erase (q.begin(), q.begin() + (std::ptrdiff_t) std::min (done, q.size()));
            for (auto& q : qf) q.erase (q.begin(), q.begin() + (std::ptrdiff_t) std::min (done, q.size()));
            done = 0;
        }
        return ok;
    };

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    const auto size = juce::jmax ((juce::int64) 1, file.getSize());
    juce::Result result = juce::Result::ok();

    auto takeFrame = [&] (const Stream& s)
    {
        const int n = frame->nb_samples, ch = juce::jmin (s.channels, frame->ch_layout.nb_channels);
        const auto fmt = (AVSampleFormat) frame->format;
        const bool planar = av_sample_fmt_is_planar (fmt) != 0;
        for (int c = 0; c < ch; ++c)
        {
            const auto out = (size_t) (s.firstChannel + c);
            for (int i = 0; i < n; ++i)
            {
                const uint8_t* base = planar ? frame->extended_data[c] : frame->extended_data[0];
                const int idx = planar ? i : i * frame->ch_layout.nb_channels + c;
                switch (fmt)
                {
                    case AV_SAMPLE_FMT_S16: case AV_SAMPLE_FMT_S16P:
                    {
                        const int v = ((const int16_t*) base)[idx];
                        if (anyFloat) qf[out].push_back ((float) v / 32768.0f); else qi[out].push_back (v * 65536);
                        break;
                    }
                    case AV_SAMPLE_FMT_S32: case AV_SAMPLE_FMT_S32P:
                    {
                        const int v = ((const int32_t*) base)[idx];
                        if (anyFloat) qf[out].push_back ((float) ((double) v / 2147483648.0)); else qi[out].push_back (v);
                        break;
                    }
                    case AV_SAMPLE_FMT_FLT: case AV_SAMPLE_FMT_FLTP: qf[out].push_back (((const float*) base)[idx]); break;
                    case AV_SAMPLE_FMT_DBL: case AV_SAMPLE_FMT_DBLP: qf[out].push_back ((float) ((const double*) base)[idx]); break;
                    default: break;
                }
            }
        }
    };

    while (result.wasOk() && av_read_frame (ic.p, pkt) >= 0)
    {
        for (auto& s : streams)
        {
            if (s.index != pkt->stream_index) continue;
            if (avcodec_send_packet (s.dec->p, pkt) >= 0)
                while (avcodec_receive_frame (s.dec->p, frame) >= 0)
                    takeFrame (s);
        }
        av_packet_unref (pkt);
        if (! flush (false)) result = juce::Result::fail ("Couldn't write " + wav.getFileName() + " (disk full?)");
        if (progress && ic.p->pb != nullptr && ! progress ((double) avio_tell (ic.p->pb) / (double) size)) result = juce::Result::fail ("cancelled");
    }
    for (auto& s : streams)
    {
        avcodec_send_packet (s.dec->p, nullptr);
        while (avcodec_receive_frame (s.dec->p, frame) >= 0) takeFrame (s);
    }
    if (result.wasOk() && ! flush (true)) result = juce::Result::fail ("Couldn't write " + wav.getFileName() + " (disk full?)");
    av_frame_free (&frame);
    av_packet_free (&pkt);
    writer.reset();
    if (result.failed()) wav.deleteFile();
    return result;
}

//==============================================================================
juce::Result writeOpAtom (const juce::File& wav, int channel, const juce::File& out, const juce::String& name,
                          const juce::String& timecode, int fpsNum, int fpsDen, int bits, Written& written,
                          const std::function<bool (double)>& progress)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (wav));
    if (reader == nullptr) return juce::Result::fail ("Can't read " + wav.getFileName());
    if (std::abs (reader->sampleRate - 48000.0) > 0.5) return juce::Result::fail ("OP-Atom MXF audio is 48 kHz; " + wav.getFileName() + " isn't");
    channel = juce::jlimit (0, (int) reader->numChannels - 1, channel);
    bits = bits <= 16 ? 16 : 24;

    AVFormatContext* oc = nullptr;
    int r = avformat_alloc_output_context2 (&oc, nullptr, "mxf_opatom", out.getFullPathName().toRawUTF8());
    if (r < 0 || oc == nullptr) return juce::Result::fail ("MXF: " + avErr (r));
    struct Closer { AVFormatContext* oc; ~Closer() { if (oc != nullptr) { if (oc->pb != nullptr) avio_closep (&oc->pb); avformat_free_context (oc); } } } closer { oc };

    auto* st = avformat_new_stream (oc, nullptr);
    st->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
    st->codecpar->codec_id = bits == 16 ? AV_CODEC_ID_PCM_S16LE : AV_CODEC_ID_PCM_S24LE;
    st->codecpar->sample_rate = 48000;
    av_channel_layout_default (&st->codecpar->ch_layout, 1);
    st->codecpar->bits_per_coded_sample = bits;
    st->codecpar->bits_per_raw_sample = bits;
    st->codecpar->block_align = bits / 8;
    st->codecpar->bit_rate = (int64_t) 48000 * bits;
    st->time_base = AVRational { 1, 48000 };

    // Media Composer's edit rates are all "content package" rates; others are written anyway
    oc->strict_std_compliance = FF_COMPLIANCE_UNOFFICIAL;
    const auto editRate = juce::String (juce::jmax (1, fpsNum)) + "/" + juce::String (juce::jmax (1, fpsDen));
    av_opt_set (oc->priv_data, "mxf_audio_edit_rate", editRate.toRawUTF8(), 0);
    if (timecode.isNotEmpty()) av_dict_set (&oc->metadata, "timecode", timecode.toRawUTF8(), 0);
    av_dict_set (&oc->metadata, "material_package_name", name.toRawUTF8(), 0);
    av_dict_set (&oc->metadata, "company_name", "Tonkori", 0);
    av_dict_set (&oc->metadata, "product_name", "Tonkori DAW", 0);

    out.deleteFile();
    if ((r = avio_open (&oc->pb, out.getFullPathName().toRawUTF8(), AVIO_FLAG_WRITE)) < 0)
        return juce::Result::fail ("Can't write " + out.getFullPathName() + ": " + avErr (r));
    if ((r = avformat_write_header (oc, nullptr)) < 0) { out.deleteFile(); return juce::Result::fail ("MXF header: " + avErr (r)); }

    const int block = 48000 / 5;
    const int bytes = bits / 8;
    std::vector<int> buf ((size_t) block);
    std::vector<int*> chans ((size_t) reader->numChannels, nullptr);
    std::vector<std::vector<int>> spare ((size_t) reader->numChannels);
    for (int c = 0; c < (int) reader->numChannels; ++c)
    {
        if (c == channel) chans[(size_t) c] = buf.data();
        else { spare[(size_t) c].resize ((size_t) block); chans[(size_t) c] = spare[(size_t) c].data(); }
    }
    const bool floatSource = reader->usesFloatingPointData;
    AVPacket* pkt = av_packet_alloc();
    juce::Result result = juce::Result::ok();
    juce::int64 pos = 0;
    while (pos < reader->lengthInSamples)
    {
        const int n = (int) juce::jmin ((juce::int64) block, reader->lengthInSamples - pos);
        if (! reader->read (chans.data(), (int) reader->numChannels, pos, n, false)) { result = juce::Result::fail ("Can't read " + wav.getFileName()); break; }
        if ((r = av_new_packet (pkt, n * bytes)) < 0) { result = juce::Result::fail (avErr (r)); break; }
        auto* d = pkt->data;
        for (int i = 0; i < n; ++i)
        {
            juce::int64 v;
            if (floatSource)
            {
                float f = 0;
                std::memcpy (&f, &buf[(size_t) i], sizeof (float));       // a float reader fills the int buffers with float bits
                f = juce::jlimit (-1.0f, 1.0f, f);
                v = (juce::int64) std::llround ((double) f * (bits == 16 ? 32768.0 : 8388608.0));
                v = juce::jlimit ((juce::int64) (bits == 16 ? -32768 : -8388608), (juce::int64) (bits == 16 ? 32767 : 8388607), v);
            }
            else v = buf[(size_t) i] >> (32 - bits);             // left-justified ints: the top bits are the sample
            for (int b = 0; b < bytes; ++b) *d++ = (uint8_t) ((v >> (8 * b)) & 0xFF);
        }
        pkt->stream_index = st->index;
        pkt->pts = pkt->dts = av_rescale_q (pos, AVRational { 1, 48000 }, st->time_base);
        pkt->duration = av_rescale_q (n, AVRational { 1, 48000 }, st->time_base);
        if ((r = av_interleaved_write_frame (oc, pkt)) < 0) { result = juce::Result::fail ("MXF: " + avErr (r)); break; }
        pos += n;
        if (progress && ! progress ((double) pos / (double) juce::jmax ((juce::int64) 1, reader->lengthInSamples))) { result = juce::Result::fail ("cancelled"); break; }
    }
    av_packet_free (&pkt);
    if (result.wasOk() && (r = av_write_trailer (oc)) < 0) result = juce::Result::fail ("MXF trailer: " + avErr (r));
    avio_closep (&oc->pb);
    if (result.failed()) { out.deleteFile(); return result; }

    const auto info = probe (out);
    if (! info.opened || info.materialUmid.isEmpty() || info.fileUmid.isEmpty())
        return juce::Result::fail ("The MXF written can't be read back" + (info.error.isNotEmpty() ? ": " + info.error : juce::String()));
    written.file = out;
    written.materialUmid = info.materialUmid;
    written.fileUmid = info.fileUmid;
    written.length = reader->lengthInSamples;
    return juce::Result::ok();
}
}

#pragma once

#include "Ambisonics.h"
#include "util/AudioPull.h"

/*  Tonkori Immersive, phase 9 (Build 55): B-format files in and out.

    - ambiX (the default): a WAV of (N + 1)^2 channels in ACN order with SN3D, tagged in iXML with ASWG's
      ambisonicFormat "ambiX", ambisonicChnOrder "ACN" and ambisonicNorm "SN3D". Written with JUCE's WAV writer.
    - FuMa: the classic .amb, WAVE_FORMAT_EXTENSIBLE with the B-format sub-format GUID
      (00000001- or 00000003-0721-11D3-8644-C8C1CA000000 for integer or float samples), channels W X Y Z R S T U V
      K L M N O P Q with FuMa's weights (W at -3 dB). Full-sphere orders 1 to 3, and (after Build 55) the mixed orders
      the .amb convention names by their channel count: 3 (W X Y), 5 (W X Y U V), 6 (W X Y Z U V), 7 (W X Y U V P Q),
      8 (W X Y Z U V P Q) and 11 (W X Y Z R S T U V P Q). Tonkori reads and writes these itself, since JUCE's reader
      declines float B-format. Past the RIFF limit (4 GB) the file is RF64 (EBU Tech 3306: the ds64 chunk first,
      the 32-bit sizes at 0xFFFFFFFF), which Tonkori reads too.

    Reading: an .amb (B-format GUID) is FuMa; a file whose ASWG tags name FuMa or N3D is converted from them; any
    other file of 4, 9 or 16 channels is ambiX, as the ambiX convention has it. Everything read comes back as ambiX,
    a mixed-order file's missing components silent, and `components` says which are there.

    Files of any length: Reader and Writer go through them a stretch at a time (two hours of third order at 48 kHz are
    22 GB). read(), writeAmbiX() and writeFuMa() are the same for audio that is in memory anyway. */

namespace tonkori::immersive::bformat
{
    struct File
    {
        juce::AudioBuffer<float> audio;     // ACN order, SN3D
        double sampleRate = 0;
        int order = 0;
        juce::String source;                // "ambiX", "FuMa" or "N3D"
        std::vector<int> components;        // the ACN channels the file holds (a full order: all of them), in the file's order
    };

    namespace detail
    {
        inline const juce::uint8* bformatGuidTail()
        {
            static const juce::uint8 tail[8] { 0x86, 0x44, 0xC8, 0xC1, 0xCA, 0x00, 0x00, 0x00 };
            return tail;
        }
        inline const juce::uint8* waveGuidTail()     // KSDATAFORMAT_SUBTYPE_PCM / IEEE_FLOAT
        {
            static const juce::uint8 tail[8] { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };
            return tail;
        }

        /** The most audio a RIFF file holds before Tonkori writes RF64 instead (a test lowers it). */
        inline juce::uint64& riffLimit()
        {
            static juce::uint64 limit = 0xFFFFFF00ull - 80;
            return limit;
        }
    }

    /** Writes a WAV (`bformat`: the .amb B-format GUID; else the ordinary PCM or float GUID), 16, 24 or 32-bit
        (32 is float), a stretch at a time. Tonkori's own small writer: RIFF, or RF64 past the RIFF limit. */
    class RawWriter
    {
    public:
        static std::unique_ptr<RawWriter> create (const juce::File& f, int ch, juce::int64 n, double sampleRate, int bits, bool bformat, juce::String& error)
        {
            if (bits != 16 && bits != 24 && bits != 32) { error = "unsupported bit depth"; return {}; }
            const juce::uint64 dataBytes = (juce::uint64) ch * (juce::uint64) n * (juce::uint64) (bits / 8);
            const bool rf64 = dataBytes > detail::riffLimit();
            f.deleteFile();
            auto out = f.createOutputStream (1 << 18);
            if (out == nullptr) { error = "cannot write " + f.getFullPathName(); return {}; }
            const bool isFloat = bits == 32;
            const juce::uint64 riffSize = 4 + (rf64 ? 8 + 28 : 0) + 8 + 40 + 8 + dataBytes + (dataBytes & 1);
            out->write (rf64 ? "RF64" : "RIFF", 4);
            out->writeInt (rf64 ? -1 : (int) riffSize);
            out->write ("WAVE", 4);
            if (rf64)
            {
                // EBU Tech 3306: the 64-bit sizes, first after WAVE; the RIFF and data sizes above and below read 0xFFFFFFFF
                out->write ("ds64", 4);
                out->writeInt (28);
                out->writeInt64 ((juce::int64) riffSize);
                out->writeInt64 ((juce::int64) dataBytes);
                out->writeInt64 (n);
                out->writeInt (0);                                       // no table
            }
            out->write ("fmt ", 4);
            out->writeInt (40);
            out->writeShort ((short) (juce::uint16) 0xFFFE);
            out->writeShort ((short) ch);
            out->writeInt ((int) sampleRate);
            out->writeInt ((int) (sampleRate * ch * (bits / 8)));
            out->writeShort ((short) (ch * (bits / 8)));
            out->writeShort ((short) bits);
            out->writeShort (22);
            out->writeShort ((short) bits);
            out->writeInt (0);                                           // channel mask: none
            out->writeInt (isFloat ? 3 : 1);                             // the GUID's first field
            if (bformat) { out->writeShort (0x0721); out->writeShort (0x11D3); out->write (detail::bformatGuidTail(), 8); }
            else         { out->writeShort (0x0000); out->writeShort (0x0010); out->write (detail::waveGuidTail(), 8); }
            out->write ("data", 4);
            out->writeInt (rf64 ? -1 : (int) dataBytes);
            auto w = std::unique_ptr<RawWriter> (new RawWriter);
            w->out = std::move (out); w->channels = ch; w->bits = bits; w->odd = (dataBytes & 1) != 0; w->left = n;
            return w;
        }

        bool write (const juce::AudioBuffer<float>& b, int n)
        {
            jassert (n <= left && b.getNumChannels() >= channels);
            const bool isFloat = bits == 32;
            const double full = bits == 16 ? 32767.0 : 8388607.0;
            row.resize ((size_t) n * (size_t) (channels * bits / 8));
            auto* p = row.data();
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < channels; ++c)
                {
                    const float v = b.getSample (c, i);
                    if (isFloat) { juce::uint32 u; std::memcpy (&u, &v, 4); u = juce::ByteOrder::swapIfBigEndian (u); std::memcpy (p, &u, 4); p += 4; continue; }
                    const int s = (int) std::lrint (std::clamp ((double) v, -1.0, 1.0) * full);
                    *p++ = (char) (s & 0xff);
                    *p++ = (char) ((s >> 8) & 0xff);
                    if (bits == 24) *p++ = (char) ((s >> 16) & 0xff);
                }
            left -= n;
            return out->write (row.data(), row.size()) && ! out->getStatus().failed();
        }

        /** False, and why, when the end of it could not be written (or less than was announced). */
        bool close (juce::String& error)
        {
            if (odd) out->writeByte (0);
            out->flush();
            const auto status = out->getStatus();
            out = nullptr;
            if (status.failed()) { error = status.getErrorMessage(); return false; }
            if (left != 0) { error = "the audio ended early"; return false; }
            return true;
        }

        juce::String problem() const { return out != nullptr && out->getStatus().failed() ? out->getStatus().getErrorMessage() : juce::String ("the disk may be full"); }

    private:
        RawWriter() = default;
        std::unique_ptr<juce::FileOutputStream> out;
        int channels = 0, bits = 32;
        bool odd = false;
        juce::int64 left = 0;
        std::vector<char> row;
    };

    /** The same for audio that is in memory. */
    inline bool writeWavRaw (const juce::File& f, const juce::AudioBuffer<float>& b, double sampleRate, int bits, bool bformat, juce::String& error)
    {
        auto w = RawWriter::create (f, b.getNumChannels(), b.getNumSamples(), sampleRate, bits, bformat, error);
        if (w == nullptr) return false;
        if (! w->write (b, b.getNumSamples())) { error = w->problem(); return false; }
        return w->close (error);
    }

    /** Reads a WAV (RIFF, or RF64 / BW64 past 4 GB) of 16, 24 or 32-bit integer or 32 or 64-bit float samples, any GUID, a
        stretch at a time; says whether it is B-format. */
    class RawReader
    {
    public:
        int channels = 0, bits = 0;
        double sampleRate = 0;
        bool bformat = false;
        juce::int64 length = 0;

        /** Null, and why, when the file has no audio this can read. `anySamples`: its format is looked at, and not whether its
            samples can be read. */
        static std::unique_ptr<RawReader> open (const juce::File& f, juce::String& error, bool anySamples = false)
        {
            auto me = std::unique_ptr<RawReader> (new RawReader (f));
            auto& in = me->in;
            if (! in.openedOk()) { error = "cannot open " + f.getFileName(); return {}; }
            char id[4];
            if (in.read (id, 4) != 4 || (std::memcmp (id, "RIFF", 4) != 0 && std::memcmp (id, "RF64", 4) != 0 && std::memcmp (id, "BW64", 4) != 0))
            { error = f.getFileName() + " is not a RIFF WAV file"; return {}; }
            in.readInt();
            if (in.read (id, 4) != 4 || std::memcmp (id, "WAVE", 4) != 0) { error = f.getFileName() + " is not a WAV file"; return {}; }
            juce::int64 dataSize64 = -1;                                  // from ds64, for a data chunk whose 32-bit size is 0xFFFFFFFF
            while (! in.isExhausted())
            {
                if (in.read (id, 4) != 4) break;
                juce::int64 size = (juce::uint32) in.readInt();
                if (std::memcmp (id, "data", 4) == 0 && size == 0xFFFFFFFFll && dataSize64 >= 0) size = dataSize64;
                const juce::int64 next = in.getPosition() + size + (size & 1);
                if (std::memcmp (id, "ds64", 4) == 0 && size >= 24)
                {
                    in.readInt64();                                       // the RIFF size
                    dataSize64 = in.readInt64();
                }
                else if (std::memcmp (id, "fmt ", 4) == 0)
                {
                    me->format = (juce::uint16) in.readShort();
                    me->channels = (juce::uint16) in.readShort();
                    me->sampleRate = (double) (juce::uint32) in.readInt();
                    in.readInt(); in.readShort();
                    me->bits = (juce::uint16) in.readShort();
                    if (me->format == 0xFFFE && size >= 40)
                    {
                        in.readShort(); in.readShort(); in.readInt();
                        const juce::uint32 d1 = (juce::uint32) in.readInt();
                        const juce::uint16 d2 = (juce::uint16) in.readShort(), d3 = (juce::uint16) in.readShort();
                        juce::uint8 d4[8];
                        in.read (d4, 8);
                        me->bformat = d2 == 0x0721 && d3 == 0x11D3 && std::memcmp (d4, detail::bformatGuidTail(), 8) == 0;
                        me->format = (int) d1;
                    }
                }
                else if (std::memcmp (id, "data", 4) == 0)
                {
                    if (me->channels <= 0 || me->bits <= 0) { error = f.getFileName() + ": no format before the audio"; return {}; }
                    me->audioAt = in.getPosition();
                    if (anySamples) return me;
                    const bool isFloat = me->format == 3;
                    const int bits = me->bits;
                    if (! ((isFloat && (bits == 32 || bits == 64)) || (me->format == 1 && (bits == 16 || bits == 24 || bits == 32))))
                    { error = f.getFileName() + ": unsupported sample format"; return {}; }
                    me->length = size / (bits / 8 * me->channels);
                    return me;
                }
                in.setPosition (next);
            }
            error = f.getFileName() + " has no audio";
            return {};
        }

        /** False when the file ends before its audio should. Past the end is silence. */
        bool read (juce::int64 start, int n, juce::AudioBuffer<float>& b, int into = 0)
        {
            const int bytes = bits / 8;
            const bool isFloat = format == 3;
            const auto a = juce::jlimit ((juce::int64) 0, length, start), z = juce::jlimit (a, length, start + n);
            b.clear (into, n);
            if (a == z) return true;
            if (const auto at = audioAt + a * bytes * channels; in.getPosition() != at && ! in.setPosition (at)) return false;
            constexpr int piece = 4096;
            row.resize ((size_t) (piece * bytes * channels));
            for (auto k = a; k < z;)
            {
                const int now = (int) juce::jmin ((juce::int64) piece, z - k), want = now * bytes * channels;
                if (in.read (row.data(), want) != want) return false;
                const juce::uint8* p = row.data();
                for (int i = 0; i < now; ++i)
                    for (int c = 0; c < channels; ++c, p += bytes)
                    {
                        float v = 0;
                        if (isFloat && bits == 32) { const juce::uint32 u = juce::ByteOrder::littleEndianInt (p); std::memcpy (&v, &u, 4); }
                        else if (isFloat) { const juce::uint64 u = juce::ByteOrder::littleEndianInt64 (p); double d; std::memcpy (&d, &u, 8); v = (float) d; }
                        else if (bits == 16) v = (float) (juce::int16) juce::ByteOrder::littleEndianShort (p) / 32768.0f;
                        else if (bits == 24) v = (float) juce::ByteOrder::littleEndian24Bit (p) / 8388608.0f;
                        else v = (float) ((double) (juce::int32) juce::ByteOrder::littleEndianInt (p) / 2147483648.0);
                        b.setSample (c, into + (int) (k - start) + i, v);
                    }
                k += now;
            }
            return true;
        }

    private:
        explicit RawReader (const juce::File& f) : in (f) {}
        juce::FileInputStream in;
        int format = 0;
        juce::int64 audioAt = 0;
        std::vector<juce::uint8> row;
    };

    /** The same for audio that is to be in memory. */
    inline bool readWavRaw (const juce::File& f, juce::AudioBuffer<float>& b, double& sampleRate, bool& bformat, juce::String& error, bool headerOnly = false)
    {
        auto r = RawReader::open (f, error, headerOnly);
        if (r == nullptr) return false;
        sampleRate = r->sampleRate; bformat = r->bformat;
        if (headerOnly) { b.setSize (r->channels, 0); return true; }
        const int frames = (int) std::min<juce::int64> (r->length, std::numeric_limits<int>::max());
        b.setSize (r->channels, frames);
        if (! r->read (0, frames, b)) { error = f.getFileName() + " ends early"; return false; }
        return true;
    }

    enum class Format { ambiX, fuma };

    /** Writes ambiX of order 1 to 3 (ACN, SN3D) a stretch at a time: as ambiX (tagged), `bits` 16, 24 or 32 (float), or as FuMa
        .amb (float samples, B-format GUID): every component, or only those in `components` when it is one of the .amb
        mixed-order sets (ambi::fumaMixedSet). */
    class Writer
    {
    public:
        static std::unique_ptr<Writer> create (const juce::File& f, int acnChannels, juce::int64 length, double sampleRate, Format format, juce::String& error,
                                               int bits = 32, const std::vector<int>& components = {})
        {
            const int order = ambi::orderForChannels (acnChannels);
            auto w = std::unique_ptr<Writer> (new Writer);
            w->file = f;
            w->channels = acnChannels;
            w->components = components;
            if (format == Format::ambiX)
            {
                if (order < 1) { error = juce::String (acnChannels) + " channels are no full ambisonic order"; return {}; }
                juce::WavAudioFormat wav;
                f.deleteFile();
                std::unique_ptr<juce::OutputStream> stream (f.createOutputStream (1 << 18));
                if (stream == nullptr) { error = "cannot write " + f.getFullPathName(); return {}; }
                auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (acnChannels).withBitsPerSample (bits)
                                .withMetadataValues ({ { juce::WavAudioFormat::aswgAmbisonicFormat, "ambiX" }, { juce::WavAudioFormat::aswgAmbisonicChnOrder, "ACN" },
                                                       { juce::WavAudioFormat::aswgAmbisonicNorm, "SN3D" } });
                if (bits == 32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
                w->ambiX = wav.createWriterFor (stream, opts);
                if (w->ambiX == nullptr) { error = "cannot write " + f.getFullPathName(); return {}; }
                return w;
            }
            if (order < 1 || order > 3) { error = "FuMa holds orders 1 to 3 only"; return {}; }
            int outs = acnChannels;
            if (! components.empty())
            {
                outs = (int) components.size();
                if (ambi::fumaMixedSet (outs) != components) { error = "these components are not one of the .amb sets (3, 4, 5, 6, 7, 8, 9, 11 or 16 channels)"; return {}; }
                for (int a : components) if (a >= acnChannels) { error = "component " + juce::String (a) + " is beyond the audio's order"; return {}; }
            }
            w->fuma = RawWriter::create (f, outs, length, sampleRate, 32, true, error);
            w->outs = outs;
            return w->fuma != nullptr ? std::move (w) : nullptr;
        }

        bool write (const juce::AudioBuffer<float>& acn, int n, juce::String& error)
        {
            if (ambiX != nullptr)
            {
                if (! ambiX->writeFromAudioSampleBuffer (acn, 0, n)) { error = "writing " + file.getFileName() + " failed"; return false; }
                return true;
            }
            own.setSize (outs, n, false, false, true);
            if (components.empty())
            {
                for (int c = 0; c < outs; ++c) own.copyFrom (c, 0, acn, c, 0, n);
                ambi::ambixToFuma (own);
            }
            else
                for (int i = 0; i < outs; ++i)
                {
                    const int a = components[(size_t) i];
                    int deg, m;
                    ambi::acnToDegree (a, deg, m);
                    own.copyFrom (i, 0, acn, a, 0, n);
                    own.applyGain (i, 0, n, (float) ambi::fumaWeight (deg, std::abs (m)));
                }
            if (! fuma->write (own, n)) { error = "writing " + file.getFileName() + " failed: " + fuma->problem(); return false; }
            return true;
        }

        bool close (juce::String& error)
        {
            if (fuma != nullptr) return fuma->close (error);
            const bool good = ambiX != nullptr && ambiX->flush();
            ambiX = nullptr;
            if (! good) error = "writing " + file.getFileName() + " failed";
            return good;
        }

    private:
        Writer() = default;
        juce::File file;
        int channels = 0, outs = 0;
        std::vector<int> components;
        std::unique_ptr<juce::AudioFormatWriter> ambiX;
        std::unique_ptr<RawWriter> fuma;
        juce::AudioBuffer<float> own;
    };

    /** Writes all of an ambiX source; the error ("cancelled" when `progress` said so), or empty. What was begun of the file is
        removed when it fails. */
    inline juce::String writeAll (const juce::File& f, const AudioPull& acn, Format format, const std::function<bool (double)>& progress = {},
                                  int bits = 32, const std::vector<int>& components = {})
    {
        juce::String error;
        auto w = Writer::create (f, acn.channels, acn.length, acn.rate, format, error, bits, components);
        if (w == nullptr) return error;
        bool failed = false;
        if (! acn.each ([&] (const juce::AudioBuffer<float>& b, juce::int64, int n) { return w->write (b, n, error); }, progress, &failed))
        {
            w = nullptr;
            f.deleteFile();
            return failed ? (error.isNotEmpty() ? error : juce::String ("its audio could not be read to the end")) : juce::String ("cancelled");
        }
        if (! w->close (error)) { w = nullptr; f.deleteFile(); return error.isNotEmpty() ? error : "writing " + f.getFileName() + " failed"; }
        return {};
    }

    /** Writes ambiX (ACN, SN3D, tagged), `bits` 16, 24 or 32 (float). */
    inline bool writeAmbiX (const juce::File& f, const juce::AudioBuffer<float>& acn, double sampleRate, int bits, juce::String& error)
    {
        error = writeAll (f, AudioPull::of (acn, sampleRate), Format::ambiX, {}, bits);
        return error.isEmpty();
    }

    /** Writes FuMa .amb from ambiX of order 1 to 3 (see Writer). */
    inline bool writeFuMa (const juce::File& f, const juce::AudioBuffer<float>& acn, double sampleRate, juce::String& error, const std::vector<int>& components = {})
    {
        error = writeAll (f, AudioPull::of (acn, sampleRate), Format::fuma, {}, 32, components);
        return error.isEmpty();
    }

    /** What a B-format file is, and its audio as ambiX (`audio.channels`: every component of its order). */
    struct Reader
    {
        AudioPull audio;                    // ACN order, SN3D
        int order = 0;
        juce::String source;                // "ambiX", "FuMa" or "N3D"
        std::vector<int> components;        // the ACN channels the file holds (a full order: all of them), in the file's order
    };

    /** Opens any B-format file; false with a reason when it is not one Tonkori can read. */
    inline bool open (const juce::File& f, Reader& out, juce::String& error)
    {
        error.clear();
        juce::String source = "ambiX", rawError;
        AudioPull raw;
        if (auto amb = f.hasFileExtension ("wav;amb") ? RawReader::open (f, rawError, true) : nullptr; amb != nullptr && amb->bformat)
        {
            std::shared_ptr<RawReader> r (RawReader::open (f, error));
            if (r == nullptr) return false;
            raw = { r->channels, r->length, r->sampleRate, [r] (juce::int64 start, int n, juce::AudioBuffer<float>& to) { return r->read (start, n, to); } };
            source = "FuMa";
        }
        else
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::shared_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
            if (r == nullptr) { error = rawError.isNotEmpty() ? rawError : f.getFileName() + " is not an audio file Tonkori reads"; return false; }
            raw = AudioPull::of (r);
            const auto fmt = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicFormat].toLowerCase();
            const auto order = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicChnOrder].toLowerCase();
            const auto norm = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicNorm].toLowerCase();
            if (fmt.contains ("fuma") || order.contains ("fuma") || norm.contains ("fuma") || norm.contains ("maxn")) source = "FuMa";
            else if (norm.contains ("n3d") && ! norm.contains ("sn3d")) source = "N3D";
        }
        const int fileChannels = raw.channels;
        out.source = source;
        out.audio = raw;
        if (source == "FuMa" && ambi::orderForChannels (fileChannels) < 1 && ! ambi::fumaMixedSet (fileChannels).empty())
        {
            // a mixed-order .amb: each of its channels to its ACN place, FuMa's weight undone; the rest silent
            const auto set = ambi::fumaMixedSet (fileChannels);
            int top = 0;
            for (int a : set) { int n, m; ambi::acnToDegree (a, n, m); top = std::max (top, n); }
            out.audio.channels = ambi::channelsForOrder (top);
            out.audio.read = [raw, set, own = juce::AudioBuffer<float>()] (juce::int64 start, int n, juce::AudioBuffer<float>& to) mutable
            {
                own.setSize (raw.channels, n, false, false, true);
                if (! raw.read (start, n, own)) return false;
                to.clear (0, n);
                for (int i = 0; i < raw.channels; ++i)
                {
                    const int a = set[(size_t) i];
                    int deg, m;
                    ambi::acnToDegree (a, deg, m);
                    to.copyFrom (a, 0, own, i, 0, n);
                    to.applyGain (a, 0, n, (float) (1.0 / ambi::fumaWeight (deg, std::abs (m))));
                }
                return true;
            };
            out.order = top;
            out.components = set;
            return true;
        }
        const int order = ambi::orderForChannels (fileChannels);
        if (order < 1 || order > ambi::maxOrder)
        {
            error = f.getFileName() + " has " + juce::String (fileChannels) + " channels: B-format needs 4, 9 or 16 (first to third order, full sphere), "
                    "or one of FuMa's mixed-order sets in an .amb (3, 5, 6, 7, 8 or 11)";
            return false;
        }
        out.order = order;
        out.components = source == "FuMa" ? ambi::fumaMixedSet (fileChannels) : ambi::fullSet (order);
        if (source == "FuMa")
            out.audio.read = [raw] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
            {
                if (! raw.read (start, n, to)) return false;
                juce::AudioBuffer<float> these (to.getArrayOfWritePointers(), raw.channels, n);
                ambi::fumaToAmbix (these);
                return true;
            };
        else if (source == "N3D")
            out.audio.read = [raw] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
            {
                if (! raw.read (start, n, to)) return false;
                for (int c = 0; c < raw.channels; ++c)
                {
                    int deg, m;
                    ambi::acnToDegree (c, deg, m);
                    to.applyGain (c, 0, n, (float) (1.0 / std::sqrt (2.0 * deg + 1.0)));
                }
                return true;
            };
        return true;
    }

    /** Reads all of a B-format file into memory; false with a reason when it is not one Tonkori can read. */
    inline bool read (const juce::File& f, File& out, juce::String& error)
    {
        Reader r;
        if (! open (f, r, error)) return false;
        if (r.audio.length > std::numeric_limits<int>::max()) { error = f.getFileName() + " is too long"; return false; }
        out.audio.setSize (r.audio.channels, (int) r.audio.length);
        if (! r.audio.read (0, (int) r.audio.length, out.audio)) { error = f.getFileName() + " ends early"; return false; }
        out.sampleRate = r.audio.rate;
        out.order = r.order;
        out.source = r.source;
        out.components = r.components;
        return true;
    }
}

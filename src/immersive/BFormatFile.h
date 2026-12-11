#pragma once

#include "Ambisonics.h"

/*  Tonkori Immersive, phase 9 (Build 55): B-format files in and out.

    - ambiX (the default): a WAV of (N + 1)^2 channels in ACN order with SN3D, tagged in iXML with ASWG's
      ambisonicFormat "ambiX", ambisonicChnOrder "ACN" and ambisonicNorm "SN3D". Written with JUCE's WAV writer.
    - FuMa: the classic .amb, WAVE_FORMAT_EXTENSIBLE with the B-format sub-format GUID
      (00000001- or 00000003-0721-11D3-8644-C8C1CA000000 for integer or float samples), channels W X Y Z R S T U V
      K L M N O P Q with FuMa's weights (W at -3 dB). Full-sphere orders 1 to 3. Tonkori reads and writes these
      itself, since JUCE's reader declines float B-format.

    Reading: an .amb (B-format GUID) is FuMa; a file whose ASWG tags name FuMa or N3D is converted from them; any
    other file of 4, 9 or 16 channels is ambiX, as the ambiX convention has it. Everything read comes back as ambiX. */

namespace tonkori::immersive::bformat
{
    struct File
    {
        juce::AudioBuffer<float> audio;     // ACN order, SN3D
        double sampleRate = 0;
        int order = 0;
        juce::String source;                // "ambiX", "FuMa" or "N3D"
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
    }

    /** Writes a WAV (`bformat`: the .amb B-format GUID; else the ordinary PCM or float GUID), 16, 24 or 32-bit
        (32 is float). Tonkori's own small writer; RIFF only, so under 4 GB. */
    inline bool writeWavRaw (const juce::File& f, const juce::AudioBuffer<float>& b, double sampleRate, int bits, bool bformat, juce::String& error)
    {
        const int ch = b.getNumChannels(), n = b.getNumSamples();
        if (bits != 16 && bits != 24 && bits != 32) { error = "unsupported bit depth"; return false; }
        const juce::uint64 dataBytes = (juce::uint64) ch * (juce::uint64) n * (juce::uint64) (bits / 8);
        if (dataBytes > 0xFFFFFF00ull - 80) { error = "too long for a RIFF file (4 GB)"; return false; }
        f.deleteFile();
        auto out = f.createOutputStream();
        if (out == nullptr) { error = "cannot write " + f.getFullPathName(); return false; }
        const bool isFloat = bits == 32;
        out->write ("RIFF", 4);
        out->writeInt ((int) (4 + 8 + 40 + 8 + dataBytes + (dataBytes & 1)));
        out->write ("WAVE", 4);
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
        out->writeInt ((int) dataBytes);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < ch; ++c)
            {
                const float v = b.getSample (c, i);
                if (isFloat) { out->writeFloat (v); continue; }
                const double full = bits == 16 ? 32767.0 : 8388607.0;
                const int s = (int) std::lrint (std::clamp ((double) v, -1.0, 1.0) * full);
                out->writeByte ((char) (s & 0xff));
                out->writeByte ((char) ((s >> 8) & 0xff));
                if (bits == 24) out->writeByte ((char) ((s >> 16) & 0xff));
            }
        if ((dataBytes & 1) != 0) out->writeByte (0);
        out->flush();
        if (out->getStatus().failed()) { error = out->getStatus().getErrorMessage(); return false; }
        return true;
    }

    /** Reads a WAV of 16, 24 or 32-bit integer or 32 or 64-bit float samples, any GUID; says whether it is B-format. */
    inline bool readWavRaw (const juce::File& f, juce::AudioBuffer<float>& b, double& sampleRate, bool& bformat, juce::String& error, bool headerOnly = false)
    {
        juce::FileInputStream in (f);
        if (! in.openedOk()) { error = "cannot open " + f.getFileName(); return false; }
        char id[4];
        if (in.read (id, 4) != 4 || std::memcmp (id, "RIFF", 4) != 0) { error = f.getFileName() + " is not a RIFF WAV file"; return false; }
        in.readInt();
        if (in.read (id, 4) != 4 || std::memcmp (id, "WAVE", 4) != 0) { error = f.getFileName() + " is not a WAV file"; return false; }
        int channels = 0, bits = 0, format = 0;
        bformat = false;
        while (! in.isExhausted())
        {
            if (in.read (id, 4) != 4) break;
            const juce::int64 size = (juce::uint32) in.readInt();
            const juce::int64 next = in.getPosition() + size + (size & 1);
            if (std::memcmp (id, "fmt ", 4) == 0)
            {
                format = (juce::uint16) in.readShort();
                channels = (juce::uint16) in.readShort();
                sampleRate = (double) (juce::uint32) in.readInt();
                in.readInt(); in.readShort();
                bits = (juce::uint16) in.readShort();
                if (format == 0xFFFE && size >= 40)
                {
                    in.readShort(); in.readShort(); in.readInt();
                    const juce::uint32 d1 = (juce::uint32) in.readInt();
                    const juce::uint16 d2 = (juce::uint16) in.readShort(), d3 = (juce::uint16) in.readShort();
                    juce::uint8 d4[8];
                    in.read (d4, 8);
                    bformat = d2 == 0x0721 && d3 == 0x11D3 && std::memcmp (d4, detail::bformatGuidTail(), 8) == 0;
                    format = (int) d1;
                }
            }
            else if (std::memcmp (id, "data", 4) == 0)
            {
                if (channels <= 0 || bits <= 0) { error = f.getFileName() + ": no format before the audio"; return false; }
                if (headerOnly) { b.setSize (channels, 0); return true; }
                const int bytes = bits / 8;
                const bool isFloat = format == 3;
                if (! ((isFloat && (bits == 32 || bits == 64)) || (format == 1 && (bits == 16 || bits == 24 || bits == 32))))
                { error = f.getFileName() + ": unsupported sample format"; return false; }
                const int frames = (int) std::min<juce::int64> (size / (bytes * channels), std::numeric_limits<int>::max());
                b.setSize (channels, frames);
                juce::HeapBlock<juce::uint8> frame ((size_t) (bytes * channels));
                for (int i = 0; i < frames; ++i)
                {
                    if (in.read (frame.get(), bytes * channels) != bytes * channels) { error = f.getFileName() + " ends early"; return false; }
                    const juce::uint8* p = frame.get();
                    for (int c = 0; c < channels; ++c, p += bytes)
                    {
                        float v = 0;
                        if (isFloat && bits == 32) { const juce::uint32 u = juce::ByteOrder::littleEndianInt (p); std::memcpy (&v, &u, 4); }
                        else if (isFloat) { const juce::uint64 u = juce::ByteOrder::littleEndianInt64 (p); double d; std::memcpy (&d, &u, 8); v = (float) d; }
                        else if (bits == 16) v = (float) (juce::int16) juce::ByteOrder::littleEndianShort (p) / 32768.0f;
                        else if (bits == 24) v = (float) juce::ByteOrder::littleEndian24Bit (p) / 8388608.0f;
                        else v = (float) ((double) (juce::int32) juce::ByteOrder::littleEndianInt (p) / 2147483648.0);
                        b.setSample (c, i, v);
                    }
                }
                return true;
            }
            in.setPosition (next);
        }
        error = f.getFileName() + " has no audio";
        return false;
    }

    /** Writes ambiX (ACN, SN3D, tagged), `bits` 16, 24 or 32 (float). */
    inline bool writeAmbiX (const juce::File& f, const juce::AudioBuffer<float>& acn, double sampleRate, int bits, juce::String& error)
    {
        if (ambi::orderForChannels (acn.getNumChannels()) < 1) { error = juce::String (acn.getNumChannels()) + " channels are no full ambisonic order"; return false; }
        juce::WavAudioFormat wav;
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (f.createOutputStream());
        if (stream == nullptr) { error = "cannot write " + f.getFullPathName(); return false; }
        auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (acn.getNumChannels()).withBitsPerSample (bits)
                        .withMetadataValues ({ { juce::WavAudioFormat::aswgAmbisonicFormat, "ambiX" }, { juce::WavAudioFormat::aswgAmbisonicChnOrder, "ACN" },
                                               { juce::WavAudioFormat::aswgAmbisonicNorm, "SN3D" } });
        if (bits == 32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto w = wav.createWriterFor (stream, opts);
        if (w == nullptr) { error = "cannot write " + f.getFullPathName(); return false; }
        if (! w->writeFromAudioSampleBuffer (acn, 0, acn.getNumSamples())) { error = "writing " + f.getFileName() + " failed"; return false; }
        return true;
    }

    /** Writes FuMa .amb (float samples, B-format GUID) from ambiX of order 1 to 3. */
    inline bool writeFuMa (const juce::File& f, const juce::AudioBuffer<float>& acn, double sampleRate, juce::String& error)
    {
        const int order = ambi::orderForChannels (acn.getNumChannels());
        if (order < 1 || order > 3) { error = "FuMa holds orders 1 to 3 only"; return false; }
        juce::AudioBuffer<float> fuma (acn);
        ambi::ambixToFuma (fuma);
        return writeWavRaw (f, fuma, sampleRate, 32, true, error);
    }

    /** Reads any B-format file into ambiX; false with a reason when it is not one Tonkori can read. */
    inline bool read (const juce::File& f, File& out, juce::String& error)
    {
        error.clear();
        juce::AudioBuffer<float> raw;
        double rate = 0;
        bool bformat = false;
        juce::String source = "ambiX";
        juce::String rawError;
        juce::AudioBuffer<float> header;
        if (f.hasFileExtension ("wav;amb") && readWavRaw (f, header, rate, bformat, rawError, true) && bformat)
        {
            if (! readWavRaw (f, raw, rate, bformat, error)) return false;
            source = "FuMa";
        }
        else
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
            if (r == nullptr) { error = rawError.isNotEmpty() ? rawError : f.getFileName() + " is not an audio file Tonkori reads"; return false; }
            if (r->lengthInSamples > std::numeric_limits<int>::max()) { error = f.getFileName() + " is too long"; return false; }
            raw.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&raw, 0, (int) r->lengthInSamples, 0, true, true);
            rate = r->sampleRate;
            const auto fmt = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicFormat].toLowerCase();
            const auto order = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicChnOrder].toLowerCase();
            const auto norm = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicNorm].toLowerCase();
            if (fmt.contains ("fuma") || order.contains ("fuma") || norm.contains ("fuma") || norm.contains ("maxn")) source = "FuMa";
            else if (norm.contains ("n3d") && ! norm.contains ("sn3d")) source = "N3D";
        }
        const int order = ambi::orderForChannels (raw.getNumChannels());
        if (order < 1 || order > ambi::maxOrder)
        {
            error = f.getFileName() + " has " + juce::String (raw.getNumChannels()) + " channels: B-format needs 4, 9 or 16 (first to third order, full sphere)";
            return false;
        }
        if (source == "FuMa") ambi::fumaToAmbix (raw);
        else if (source == "N3D")
            for (int c = 0; c < raw.getNumChannels(); ++c)
            {
                int n, m;
                ambi::acnToDegree (c, n, m);
                raw.applyGain (c, 0, raw.getNumSamples(), (float) (1.0 / std::sqrt (2.0 * n + 1.0)));
            }
        out.audio = std::move (raw);
        out.sampleRate = rate;
        out.order = order;
        out.source = source;
        return true;
    }
}

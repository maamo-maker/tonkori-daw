#pragma once

#include "Ddp.h"
#include "Dither.h"
#include "Resample.h"

/*  The audio of a CD master: the session's float render, converted to 44.1 kHz when the session
    runs at another rate, redithered to 16 bits and laid out to the disc's exact length (silence
    before the first track's pregap when the CD starts before the session does, and up to the
    lead-out). The result is a 16-bit stereo WAV whose data is the DDP image, sample for sample. */

namespace tonkori::cdimage
{
    struct Spec
    {
        juce::File floatRender;            // the render (any rate, 1 or more channels)
        juce::int64 leadSilence = 0;       // 44.1 kHz frames of digital silence before the render
        juce::int64 totalFrames = 0;       // the disc length: lead-out x 588
        dither::Shape shape = dither::Shape::flat;
    };

    inline void writeWavHeader (juce::OutputStream& out, juce::int64 frames)
    {
        const auto dataBytes = (juce::uint32) (frames * 4);
        out.write ("RIFF", 4); out.writeInt ((int) (36 + dataBytes)); out.write ("WAVE", 4);
        out.write ("fmt ", 4); out.writeInt (16); out.writeShort (1); out.writeShort (2);
        out.writeInt (cd::sampleRate); out.writeInt (cd::sampleRate * 4); out.writeShort (4); out.writeShort (16);
        out.write ("data", 4); out.writeInt ((int) dataBytes);
    }

    /** Writes the 16-bit 44.1 kHz stereo WAV of exactly spec.totalFrames frames. */
    inline bool build (const Spec& spec, const juce::File& wavOut, juce::AudioFormatManager& fm,
                       std::function<bool (double)> progress, juce::String& error)
    {
        if (spec.totalFrames <= 0 || spec.totalFrames * 4 > 0xfffff000LL) { error = "The disc length is out of range."; return false; }
        std::unique_ptr<juce::AudioFormatReader> r (spec.floatRender.existsAsFile() ? fm.createReaderFor (spec.floatRender) : nullptr);
        if (r == nullptr) { error = "The render could not be read."; return false; }

        wavOut.deleteFile();
        juce::FileOutputStream out (wavOut);
        if (! out.openedOk()) { error = "Can't write " + wavOut.getFullPathName(); return false; }
        writeWavHeader (out, spec.totalFrames);

        const int srcCh = (int) r->numChannels;
        src::Resampler rs;
        const int inRate = (int) std::lround (r->sampleRate);
        if (! rs.prepare (inRate, cd::sampleRate, 2)) { error = "Can't convert " + juce::String (inRate) + " Hz to 44.1 kHz."; return false; }
        dither::Quantiser qz;
        qz.prepare (2, 16, spec.shape);

        juce::int64 written = 0;
        std::vector<juce::int16> pcm;
        auto emit = [&] (const float* l, const float* rr, juce::int64 n) -> bool
        {
            n = juce::jmin (n, spec.totalFrames - written);
            if (n <= 0) return true;
            pcm.resize ((size_t) n * 2);
            for (juce::int64 i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c)
                {
                    const double y = qz.quantise (c, c == 0 ? l[i] : rr[i]);
                    const int v = juce::jlimit (-32768, 32767, (int) std::lround (y * 32768.0));
                    pcm[(size_t) (i * 2 + c)] = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) (juce::int16) v);
                }
            }
            written += n;
            return out.write (pcm.data(), (size_t) n * 4);
        };
        auto silence = [&] (juce::int64 n) -> bool
        {
            n = juce::jlimit ((juce::int64) 0, spec.totalFrames - written, n);
            if (n == 0) return true;
            std::vector<juce::int16> zeros ((size_t) juce::jmin (n, (juce::int64) 65536) * 2, 0);
            while (n > 0)
            {
                const auto k = juce::jmin (n, (juce::int64) 65536);
                if (! out.write (zeros.data(), (size_t) k * 4)) return false;
                n -= k; written += k;
            }
            return true;
        };

        if (! silence (spec.leadSilence)) { error = "Writing failed (is the disk full?)"; return false; }

        const int block = 32768;
        juce::AudioBuffer<float> buf (juce::jmax (2, srcCh), block);
        std::vector<std::vector<float>> o (2);
        auto drain = [&]
        {
            const bool ok = emit (o[0].data(), o[1].data(), (juce::int64) o[0].size());
            o[0].clear(); o[1].clear();
            return ok;
        };
        for (juce::int64 pos = 0; pos < r->lengthInSamples && written < spec.totalFrames; pos += block)
        {
            const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
            buf.clear();
            r->read (&buf, 0, n, pos, true, true);
            if (srcCh == 1) buf.copyFrom (1, 0, buf, 0, 0, n);          // mono master: both sides
            const float* chans[2] { buf.getReadPointer (0), buf.getReadPointer (1) };
            rs.process (chans, n, o);
            if (! drain()) { error = "Writing failed (is the disk full?)"; return false; }
            if (progress && ! progress (0.95 * (double) written / (double) spec.totalFrames)) { error = "Cancelled"; return false; }
        }
        rs.finish (o);
        if (! drain()) { error = "Writing failed (is the disk full?)"; return false; }
        if (! silence (spec.totalFrames - written)) { error = "Writing failed (is the disk full?)"; return false; }
        out.flush();
        if (! out.getStatus().wasOk()) { error = out.getStatus().getErrorMessage(); return false; }
        if (progress) progress (1.0);
        return true;
    }

    /** Reads a 16-bit stereo PCM WAV in order, as the DDP writer and the burner pull it. */
    class WavPull
    {
    public:
        explicit WavPull (const juce::File& f) : in (std::make_unique<juce::FileInputStream> (f))
        {
            if (! in->openedOk()) { in.reset(); return; }
            char id[4];
            if (in->read (id, 4) != 4 || std::memcmp (id, "RIFF", 4) != 0) { in.reset(); return; }
            in->readInt();
            if (in->read (id, 4) != 4 || std::memcmp (id, "WAVE", 4) != 0) { in.reset(); return; }
            bool fmtOk = false;
            while (! in->isExhausted())
            {
                if (in->read (id, 4) != 4) break;
                const auto size = (juce::int64) (juce::uint32) in->readInt();
                const auto next = in->getPosition() + size + (size & 1);
                if (std::memcmp (id, "fmt ", 4) == 0)
                {
                    const int format = in->readShort(), ch = in->readShort(), rate = in->readInt();
                    in->readInt(); in->readShort();
                    const int bits = in->readShort();
                    fmtOk = format == 1 && ch == 2 && rate == cd::sampleRate && bits == 16;
                }
                else if (std::memcmp (id, "data", 4) == 0 && fmtOk)
                {
                    dataStart = in->getPosition();
                    frames = size / 4;
                    return;
                }
                in->setPosition (next);
            }
            in.reset();
        }

        bool isOpen() const { return in != nullptr; }
        juce::int64 numFrames() const { return frames; }

        bool operator() (juce::int16* dest, int n)
        {
            if (in == nullptr) return false;
            const int avail = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, frames - pos);
            if (avail > 0)
            {
                in->setPosition (dataStart + pos * 4);
                if (in->read (dest, avail * 4) != avail * 4) return false;
                for (int i = 0; i < avail * 2; ++i) dest[i] = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) dest[i]);
            }
            std::fill (dest + avail * 2, dest + n * 2, (juce::int16) 0);
            pos += n;
            return true;
        }

    private:
        std::unique_ptr<juce::FileInputStream> in;
        juce::int64 dataStart = 0, frames = 0, pos = 0;
    };
}

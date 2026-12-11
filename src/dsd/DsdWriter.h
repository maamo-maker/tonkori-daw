#pragma once

#include <JuceHeader.h>
#include "DsdCore.h"
#include "DsdDecoder.h"

/*  Writing DSD files, streaming: Sony's DSF (DSD Stream File) and Philips' DSDIFF (.dff,
    uncompressed), at DSD64, DSD128 and DSD256.

    The bytes handed in are channel-planar, MSB = earliest sample (DsdCore.h). The writer lays them
    out as each format wants them: DSF in 4096-byte blocks per channel, LSB first, the last block
    padded with zeros; DSDIFF byte-interleaved. The headers' sizes are written when the file is
    closed. A file written here and read back gives the same bits; and the layout is the plain one
    (no ID3 tag in a DSF, no comments in a DSDIFF), so an unedited DSD clip exported again comes out
    byte for byte as a plainly written source file was. */

namespace tonkori::dsd
{
    class Writer
    {
    public:
        enum class Container { dsf, dff };

        ~Writer()                                   { close(); }

        static juce::String extensionFor (Container c) { return c == Container::dsf ? ".dsf" : ".dff"; }

        /** DSF carries at most 6 channels (its channel types stop at 5.1); DSDIFF carries any number. */
        static bool canCarry (Container c, int numChannels) noexcept
        {
            return numChannels >= 1 && (c == Container::dff || numChannels <= 6);
        }

        bool open (const juce::File& f, Container c, int numChannels, double dsdRate, juce::String& error)
        {
            close();
            if (! canCarry (c, numChannels))
            {
                error = c == Container::dsf ? "A DSF file holds at most 6 channels: choose DSDIFF for " + juce::String (numChannels) + "."
                                            : "No channels to write.";
                return false;
            }
            f.deleteFile();
            out = std::make_unique<juce::FileOutputStream> (f);
            if (out->failedToOpen()) { error = "Cannot write " + f.getFullPathName(); out.reset(); return false; }
            container = c;
            channels = numChannels;
            rate = dsdRate;
            bytesPerChannel = 0;
            file = f;
            if (container == Container::dsf)
            {
                staging.assign ((size_t) channels, {});
                for (auto& s : staging) s.reserve (blockSize);
                writeDsfHeader (0);
            }
            else
                writeDffHeader (0);
            return ! out->getStatus().failed();
        }

        bool isOpen() const noexcept                { return out != nullptr; }
        uint64_t bytesWrittenPerChannel() const noexcept { return bytesPerChannel; }

        /** numBytes bytes for each channel (MSB = earliest). */
        bool write (const uint8_t* const* perChannel, int numBytes)
        {
            if (out == nullptr || numBytes <= 0) return out != nullptr;
            if (container == Container::dsf)
            {
                int done = 0;
                while (done < numBytes)
                {
                    const int room = (int) blockSize - (int) staging[0].size();
                    const int take = std::min (room, numBytes - done);
                    for (int c = 0; c < channels; ++c)
                        for (int i = 0; i < take; ++i)
                            staging[(size_t) c].push_back (reverseBitsInByte (perChannel[c][done + i]));
                    done += take;
                    if (staging[0].size() == blockSize) flushDsfBlock();
                }
            }
            else
            {
                interleaved.resize ((size_t) numBytes * (size_t) channels);
                for (int i = 0; i < numBytes; ++i)
                    for (int c = 0; c < channels; ++c)
                        interleaved[(size_t) (i * channels + c)] = perChannel[c][i];
                out->write (interleaved.data(), interleaved.size());
            }
            bytesPerChannel += (uint64_t) numBytes;
            return ! out->getStatus().failed();
        }

        /** Finishes the file. exactBits, when not 0, is the number of 1-bit samples per channel the
            header gives (a stream that does not end on a byte); otherwise every byte counts. */
        bool close (uint64_t exactBits = 0)
        {
            if (out == nullptr) return false;
            const uint64_t bits = exactBits > 0 && exactBits <= bytesPerChannel * 8 ? exactBits : bytesPerChannel * 8;
            if (container == Container::dsf)
            {
                if (! staging[0].empty())
                {
                    for (auto& s : staging) s.resize (blockSize, 0);
                    flushDsfBlock();
                }
                writeDsfHeader (bits);
            }
            else
            {
                if (((bytesPerChannel * (uint64_t) channels) & 1) != 0) out->writeByte (0);     // chunks are padded to even
                writeDffHeader (bytesPerChannel);
            }
            out->flush();
            const bool ok = ! out->getStatus().failed();
            out.reset();
            return ok;
        }

        /** DSF channel types: 1 mono, 2 stereo, 3 three channels, 4 quad, 6 five channels, 7 5.1. */
        static int dsfChannelType (int n) noexcept
        {
            switch (n) { case 1: return 1; case 2: return 2; case 3: return 3; case 4: return 4; case 5: return 6; default: return 7; }
        }

        /** DSDIFF channel IDs. */
        static juce::StringArray dffChannelIds (int n)
        {
            if (n == 1) return { "C   " };
            if (n == 2) return { "SLFT", "SRGT" };
            if (n == 6) return { "MLFT", "MRGT", "C   ", "LFE ", "LS  ", "RS  " };
            juce::StringArray ids;
            for (int i = 1; i <= n; ++i) ids.add ("C" + juce::String (i).paddedLeft ('0', 3));
            return ids;
        }

    private:
        static constexpr size_t blockSize = 4096;
        std::unique_ptr<juce::FileOutputStream> out;
        juce::File file;
        Container container = Container::dsf;
        int channels = 0;
        double rate = 0;
        uint64_t bytesPerChannel = 0, dsfBlocks = 0;
        std::vector<std::vector<uint8_t>> staging;
        std::vector<uint8_t> interleaved;

        void le (uint64_t v, int n)     { for (int i = 0; i < n; ++i) out->writeByte ((char) ((v >> (8 * i)) & 0xff)); }
        void be (uint64_t v, int n)     { for (int i = n - 1; i >= 0; --i) out->writeByte ((char) ((v >> (8 * i)) & 0xff)); }
        void id (const char* s)         { out->write (s, 4); }

        void flushDsfBlock()
        {
            for (auto& s : staging) { out->write (s.data(), s.size()); s.clear(); }
            ++dsfBlocks;
        }

        // DSD chunk (28) + fmt chunk (52) + data chunk header (12), then the data
        void writeDsfHeader (uint64_t bits)
        {
            const uint64_t dataLen = dsfBlocks * blockSize * (uint64_t) channels;
            const auto here = out->getPosition();
            out->setPosition (0);
            id ("DSD "); le (28, 8); le (28 + 52 + 12 + dataLen, 8); le (0, 8);
            id ("fmt "); le (52, 8); le (1, 4); le (0, 4); le ((uint64_t) dsfChannelType (channels), 4); le ((uint64_t) channels, 4);
            le ((uint64_t) std::llround (rate), 4); le (1, 4); le (bits, 8); le (blockSize, 4); le (0, 4);
            id ("data"); le (12 + dataLen, 8);
            if (here > out->getPosition()) out->setPosition (here);
        }

        // FRM8 / DSD : FVER, PROP (SND : FS, CHNL, CMPR "not compressed"), DSD sound data
        void writeDffHeader (uint64_t bytesPerCh)
        {
            const uint64_t dsdLen = bytesPerCh * (uint64_t) channels;
            const uint64_t fver = 12 + 4, fs = 12 + 4, chnl = 12 + 2 + 4 * (uint64_t) channels, cmpr = 12 + 4 + 1 + 14 + 1;
            const uint64_t prop = 12 + 4 + fs + chnl + cmpr;
            const uint64_t form = 4 + fver + prop + 12 + dsdLen + (dsdLen & 1);
            const auto here = out->getPosition();
            out->setPosition (0);
            id ("FRM8"); be (form, 8); id ("DSD ");
            id ("FVER"); be (4, 8); be (0x01050000, 4);
            id ("PROP"); be (prop - 12, 8); id ("SND ");
            id ("FS  "); be (4, 8); be ((uint64_t) std::llround (rate), 4);
            id ("CHNL"); be (2 + 4 * (uint64_t) channels, 8); be ((uint64_t) channels, 2);
            for (auto& s : dffChannelIds (channels)) out->write (s.toRawUTF8(), 4);
            id ("CMPR"); be (4 + 1 + 14 + 1, 8); id ("DSD "); out->writeByte (14); out->write ("not compressed", 14); out->writeByte (0);
            id ("DSD "); be (dsdLen, 8);
            if (here > out->getPosition()) out->setPosition (here);
        }
    };
}

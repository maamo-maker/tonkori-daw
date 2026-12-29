#pragma once
// BW64 (ITU-R BS.2088), the container ADM travels in: a WAVE file whose sizes are 64-bit (the ds64 chunk), with the
// ADM's XML in axml and its track map in chna. Tonkori's own code. It writes BW64 with ds64 (any length) and reads
// BW64, RF64 and RIFF/WAVE, with or without ds64; PCM at 16, 24 and 32 bits, 32-bit float, and WAVE_FORMAT_EXTENSIBLE.

#include <JuceHeader.h>
#include "util/AudioPull.h"
#include <cstring>
#include <limits>
#include <map>
#include <vector>

namespace tonkori::immersive::bw64
{
    /** One chna entry: a track (1-based) and the ADM IDs its audio carries. */
    struct ChnaEntry
    {
        int track = 1;
        juce::String uid, trackRef, packRef;
    };

    struct Info
    {
        juce::String form;              // "BW64", "RF64" or "RIFF"
        bool ds64 = false;
        int channels = 0, bits = 0;
        bool isFloat = false;
        double rate = 0;
        juce::int64 frames = 0;
        bool hasAxml = false, hasChna = false;
        juce::String axml;
        std::vector<ChnaEntry> chna;
    };

    namespace detail
    {
        inline void id (juce::OutputStream& o, const char* four) { o.write (four, 4); }
        inline void u16 (juce::OutputStream& o, int v) { o.writeShort ((short) (v & 0xffff)); }
        inline void u32 (juce::OutputStream& o, juce::uint32 v) { o.writeInt ((int) v); }
        inline void u64 (juce::OutputStream& o, juce::uint64 v) { o.writeInt64 ((juce::int64) v); }
        inline void fixed (juce::OutputStream& o, const juce::String& s, int len)
        {
            juce::MemoryBlock b ((size_t) len, true);
            const auto* p = s.toRawUTF8();
            b.copyFrom (p, 0, std::min ((size_t) len, std::strlen (p)));
            o.write (b.getData(), (size_t) len);
        }
        inline juce::String fixedString (const char* p, int len)
        {
            int n = 0;
            while (n < len && p[n] != 0) ++n;
            return juce::String::fromUTF8 (p, n).trim();
        }
    }

    /** Writes the channels of `audio` as BW64 with ds64, a stretch at a time; chna and axml when given. 16, 24 or 32-bit PCM, or
        32-bit float. A file that was not written to its end is removed ("cancelled" when `progress` said so). */
    inline bool write (const juce::File& f, const AudioPull& audio, double rate, int bits, bool asFloat,
                       const juce::String& axml, const std::vector<ChnaEntry>& chna, juce::String& error, const std::function<bool (double)>& progress = {})
    {
        using namespace detail;
        if (bits != 16 && bits != 24 && bits != 32) { error = "BW64 is written at 16, 24 or 32 bits"; return false; }
        asFloat = asFloat && bits == 32;
        const int channels = std::max (1, audio.channels);
        const juce::int64 frames = audio.length;
        const int bytes = bits / 8;
        const juce::uint64 dataSize = (juce::uint64) frames * (juce::uint64) (channels * bytes);
        const juce::uint32 chnaSize = chna.empty() ? 0u : (juce::uint32) (4 + 40 * chna.size());
        const auto axmlSize = (juce::uint32) axml.getNumBytesAsUTF8();
        auto padded = [] (juce::uint64 n) { return n + (n & 1); };
        const juce::uint64 riffSize = 4 + (8 + 28) + (8 + 16) + (chnaSize > 0 ? 8 + padded (chnaSize) : 0) + (axmlSize > 0 ? 8 + padded (axmlSize) : 0)
                                      + 8 + padded (dataSize);

        f.deleteFile();
        auto file = std::make_unique<juce::FileOutputStream> (f, 1 << 18);
        auto& o = *file;
        if (! o.openedOk()) { error = "the file cannot be written"; return false; }
        id (o, "BW64"); u32 (o, 0xffffffffu); id (o, "WAVE");
        id (o, "ds64"); u32 (o, 28); u64 (o, riffSize); u64 (o, dataSize); u64 (o, (juce::uint64) frames); u32 (o, 0);
        id (o, "fmt "); u32 (o, 16);
        u16 (o, asFloat ? 3 : 1); u16 (o, channels); u32 (o, (juce::uint32) std::llround (rate));
        u32 (o, (juce::uint32) std::llround (rate) * (juce::uint32) (channels * bytes)); u16 (o, channels * bytes); u16 (o, bits);
        if (chnaSize > 0)
        {
            id (o, "chna"); u32 (o, chnaSize);
            std::vector<int> tracks;
            for (auto& e : chna) if (std::find (tracks.begin(), tracks.end(), e.track) == tracks.end()) tracks.push_back (e.track);
            u16 (o, (int) tracks.size()); u16 (o, (int) chna.size());
            for (auto& e : chna)
            {
                u16 (o, e.track);
                fixed (o, e.uid, 12); fixed (o, e.trackRef, 14); fixed (o, e.packRef, 11);
                o.writeByte (0);
            }
        }
        if (axmlSize > 0)
        {
            id (o, "axml"); u32 (o, axmlSize);
            o.write (axml.toRawUTF8(), axmlSize);
            if (axmlSize & 1) o.writeByte (0);
        }
        id (o, "data"); u32 (o, 0xffffffffu);
        std::vector<char> row;
        bool failed = false;
        const bool whole = audio.each ([&] (const juce::AudioBuffer<float>& b, juce::int64, int n)
        {
          row.resize ((size_t) n * (size_t) (channels * bytes));
          char* p = row.data();
          for (int i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c)
            {
                const float x = c < audio.channels ? b.getSample (c, i) : 0.0f;
                if (asFloat) { float v = x; std::memcpy (p, &v, 4); p += 4; continue; }          // little-endian hosts (Apple silicon, x86)
                const double scale = bits == 16 ? 32768.0 : bits == 24 ? 8388608.0 : 2147483648.0;
                const auto v = (juce::int64) juce::jlimit (-scale, scale - 1.0, std::round ((double) x * scale));
                for (int k = 0; k < bytes; ++k) *p++ = (char) ((v >> (8 * k)) & 0xff);
            }
          return o.write (row.data(), row.size());
        }, progress, &failed);
        if (whole && (dataSize & 1)) o.writeByte (0);
        o.flush();
        if (o.getStatus().failed()) error = "the file cannot be written: " + o.getStatus().getErrorMessage();
        else if (! whole) error = failed ? "a track's audio cannot be read to its end" : "cancelled";
        else return true;
        file = nullptr;
        f.deleteFile();
        return false;
    }

    inline bool write (const juce::File& f, const juce::AudioBuffer<float>& audio, double rate, int bits, bool asFloat,
                       const juce::String& axml, const std::vector<ChnaEntry>& chna, juce::String& error)
    {
        return write (f, AudioPull::of (audio, rate), rate, bits, asFloat, axml, chna, error);
    }

    /** Reads a BW64, RF64 or RIFF/WAVE file's format, chna and axml, and (when `pull` is given) opens its samples, to be read a
        stretch at a time. */
    inline bool open (const juce::File& f, Info& info, AudioPull* pull, juce::String& error)
    {
        info = {};
        const auto file = std::make_shared<juce::FileInputStream> (f);
        auto& in = *file;
        if (! in.openedOk()) { error = "the file cannot be opened"; return false; }
        const auto total = in.getTotalLength();
        char hdr[12] = {};
        if (in.read (hdr, 12) != 12) { error = "the file is too short to be a WAVE or BW64 file"; return false; }
        const auto form = juce::String::fromUTF8 (hdr, 4);
        if ((form != "RIFF" && form != "RF64" && form != "BW64") || juce::String::fromUTF8 (hdr + 8, 4) != "WAVE")
        { error = "this is not a WAVE or BW64 file"; return false; }
        info.form = form;

        juce::uint64 ds64Data = 0;
        std::map<juce::String, juce::uint64> ds64Table;
        juce::int64 dataStart = -1;
        juce::uint64 dataSize = 0;
        int formatTag = 0, blockAlign = 0;
        bool haveFmt = false;
        while (in.getPosition() + 8 <= total)
        {
            char ch[8];
            if (in.read (ch, 8) != 8) break;
            const auto cid = juce::String::fromUTF8 (ch, 4);
            juce::uint64 size = juce::ByteOrder::littleEndianInt (ch + 4);
            if (size == 0xffffffffu)
            {
                if (cid == "data") size = ds64Data;
                else if (ds64Table.count (cid) > 0) size = ds64Table[cid];
            }
            const auto start = in.getPosition();
            if (cid == "ds64")
            {
                info.ds64 = true;
                in.readInt64();                                   // riff size
                ds64Data = (juce::uint64) in.readInt64();
                in.readInt64();                                   // sample count
                const int table = in.readInt();
                for (int i = 0; i < table && i < 64; ++i)
                {
                    char tid[4]; in.read (tid, 4);
                    ds64Table[juce::String::fromUTF8 (tid, 4)] = (juce::uint64) in.readInt64();
                }
            }
            else if (cid == "fmt ")
            {
                formatTag = (juce::uint16) in.readShort();
                info.channels = (juce::uint16) in.readShort();
                info.rate = (double) (juce::uint32) in.readInt();
                in.readInt();
                blockAlign = (juce::uint16) in.readShort();
                info.bits = (juce::uint16) in.readShort();
                if (formatTag == 0xfffe && size >= 40)
                {
                    in.readShort(); in.readShort(); in.readInt();    // cbSize, valid bits, channel mask
                    formatTag = (juce::uint16) in.readShort();       // the sub-format GUID starts with the format tag
                }
                haveFmt = true;
            }
            else if (cid == "chna")
            {
                info.hasChna = true;
                in.readShort();
                const int uids = (juce::uint16) in.readShort();
                for (int i = 0; i < uids && in.getPosition() + 40 <= (juce::int64) (start + size); ++i)
                {
                    char e[40];
                    in.read (e, 40);
                    ChnaEntry entry;
                    entry.track = (juce::uint16) juce::ByteOrder::littleEndianShort (e);
                    entry.uid = detail::fixedString (e + 2, 12);
                    entry.trackRef = detail::fixedString (e + 14, 14);
                    entry.packRef = detail::fixedString (e + 28, 11);
                    if (entry.track > 0) info.chna.push_back (entry);     // track 0: an unused entry
                }
            }
            else if (cid == "axml")
            {
                info.hasAxml = true;
                juce::MemoryBlock b;
                in.readIntoMemoryBlock (b, (ssize_t) std::min<juce::uint64> (size, (juce::uint64) (total - start)));
                info.axml = juce::String::fromUTF8 ((const char*) b.getData(), (int) b.getSize());
            }
            else if (cid == "data")
            {
                dataStart = start;
                dataSize = std::min<juce::uint64> (size, (juce::uint64) (total - start));
            }
            const auto next = (juce::int64) (start + size + (size & 1));
            if (next <= start || ! in.setPosition (next)) break;
        }
        if (form != "RIFF" && ! info.ds64) { error = "a " + form + " file must have a ds64 chunk (BS.2088), and this one has none"; return false; }
        if (! haveFmt || info.channels <= 0 || blockAlign <= 0) { error = "the file has no usable fmt chunk"; return false; }
        if (dataStart < 0) { error = "the file has no data chunk"; return false; }
        info.isFloat = formatTag == 3;
        if (formatTag != 1 && formatTag != 3) { error = "the audio is not PCM or float (format " + juce::String (formatTag) + ")"; return false; }
        if (info.bits != 16 && info.bits != 24 && info.bits != 32 && ! (info.isFloat && info.bits == 64)) { error = juce::String (info.bits) + "-bit audio is not read"; return false; }
        info.frames = (juce::int64) (dataSize / (juce::uint64) blockAlign);

        if (pull != nullptr)
        {
            const int channels = info.channels, bytes = info.bits / 8;
            const bool isFloat = info.isFloat;
            const auto frames = info.frames;
            *pull = { channels, frames, info.rate, [file, dataStart, blockAlign, channels, bytes, isFloat, frames, row = std::vector<char>()] (juce::int64 start, int n, juce::AudioBuffer<float>& to) mutable
            {
                to.clear (0, n);
                const auto a = juce::jlimit ((juce::int64) 0, frames, start), z = juce::jlimit (a, frames, start + n);
                if (a == z) return true;
                if (const auto at = dataStart + a * blockAlign; file->getPosition() != at && ! file->setPosition (at)) return false;
                constexpr int piece = 4096;
                row.resize ((size_t) piece * (size_t) blockAlign);
                for (auto k = a; k < z;)
                {
                    const int now = (int) juce::jmin ((juce::int64) piece, z - k);
                    if (file->read (row.data(), now * blockAlign) != now * blockAlign) return false;
                    for (int i = 0; i < now; ++i)
                    {
                        const char* p = row.data() + (size_t) i * (size_t) blockAlign;
                        for (int c = 0; c < channels; ++c, p += bytes)
                        {
                            float v = 0;
                            if (isFloat && bytes == 4) { std::memcpy (&v, p, 4); v = juce::ByteOrder::swapIfBigEndian (v); }
                            else if (isFloat && bytes == 8) { double d; std::memcpy (&d, p, 8); v = (float) d; }
                            else
                            {
                                juce::int64 s = 0;
                                for (int b = 0; b < bytes; ++b) s |= (juce::int64) (juce::uint8) p[b] << (8 * b);
                                const int shift = 64 - 8 * bytes;
                                s = (juce::int64) ((juce::uint64) s << shift) >> shift;          // sign-extend
                                v = (float) ((double) s / (bytes == 2 ? 32768.0 : bytes == 3 ? 8388608.0 : 2147483648.0));
                            }
                            to.setSample (c, (int) (k - start) + i, v);
                        }
                    }
                    k += now;
                }
                return true;
            } };
        }
        return true;
    }

    /** The same with its samples in memory (when `audio` is given). */
    inline bool read (const juce::File& f, Info& info, juce::AudioBuffer<float>* audio, juce::String& error)
    {
        AudioPull pull;
        if (! open (f, info, audio != nullptr ? &pull : nullptr, error)) return false;
        if (audio == nullptr) return true;
        if (info.frames > std::numeric_limits<int>::max()) { error = "the file is too long to read at once"; return false; }
        audio->setSize (info.channels, (int) info.frames);
        if (! pull.read (0, (int) info.frames, *audio)) { error = "the audio is cut short"; return false; }
        return true;
    }
}

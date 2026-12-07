#pragma once

#include <JuceHeader.h>
#include <array>

/*  Compound File Binary writer ([MS-CFB] version 4: 4096-byte sectors, 64-byte mini sectors),
    the container AAF files are stored in.

    Build the tree of storages and streams, then write() lays it out in one pass:
    header | FAT | DIFAT | directory | mini FAT | mini stream | large streams.
    Streams under 4096 bytes live in the mini stream, as the format requires. A storage's
    children form a red-black tree ordered by the format's name order (shorter first, then
    case-insensitive); it is built balanced, with the deepest row red when it isn't full. */

namespace tonkori::cfb
{
    using Clsid = std::array<uint8_t, 16>;

    class Writer
    {
    public:
        Writer()
        {
            Entry root;
            root.name = "Root Entry";
            root.type = rootStorage;
            entries.push_back (std::move (root));
        }

        static constexpr int rootIndex = 0;

        void setClsid (int entry, const Clsid& c) { entries[(size_t) entry].clsid = c; }

        int addStorage (int parent, const juce::String& name, const Clsid& clsid = {})
        {
            Entry e;
            e.name = name.substring (0, 31);
            e.type = storage;
            e.clsid = clsid;
            return add (parent, std::move (e));
        }

        int addStream (int parent, const juce::String& name, juce::MemoryBlock data)
        {
            Entry e;
            e.name = name.substring (0, 31);
            e.type = stream;
            e.size = (juce::uint64) data.getSize();
            e.data = std::move (data);
            return add (parent, std::move (e));
        }

        /** A large stream copied from part of a file while writing (embedded media). */
        int addStreamFromFile (int parent, const juce::String& name, const juce::File& f, juce::int64 offset, juce::int64 size)
        {
            Entry e;
            e.name = name.substring (0, 31);
            e.type = stream;
            e.size = (juce::uint64) juce::jmax ((juce::int64) 0, size);
            e.source = f;
            e.sourceOffset = offset;
            return add (parent, std::move (e));
        }

        /** Writes the whole file. headerClsid goes in the header (AAF puts its file kind there). */
        bool write (juce::OutputStream& out, const Clsid& headerClsid)
        {
            constexpr juce::uint64 sector = 4096, mini = 64, cutoff = 4096;
            constexpr uint32_t freeSect = 0xFFFFFFFF, endOfChain = 0xFFFFFFFE, fatSect = 0xFFFFFFFD, difSect = 0xFFFFFFFC;
            constexpr uint32_t noStream = 0xFFFFFFFF;

            buildTrees();

            // mini stream: small streams, each padded to 64 bytes
            juce::uint64 miniSectors = 0;
            for (auto& e : entries)
                if (e.type == stream && e.size < cutoff && e.size > 0)
                {
                    e.start = (uint32_t) miniSectors;
                    miniSectors += (e.size + mini - 1) / mini;
                }
            const juce::uint64 miniStreamBytes = miniSectors * mini;
            const juce::uint64 miniStreamSectors = (miniStreamBytes + sector - 1) / sector;
            const juce::uint64 miniFatSectors = (miniSectors * 4 + sector - 1) / sector;
            const juce::uint64 dirSectors = (entries.size() * 128 + sector - 1) / sector;
            juce::uint64 bigSectors = 0;
            for (auto& e : entries)
                if (e.type == stream && e.size >= cutoff) bigSectors += (e.size + sector - 1) / sector;

            // FAT and DIFAT sizes depend on each other: iterate to a fixed point
            juce::uint64 fatSectors = 1, difatSectors = 0;
            for (;;)
            {
                const juce::uint64 total = fatSectors + difatSectors + dirSectors + miniFatSectors + miniStreamSectors + bigSectors;
                const juce::uint64 needFat = (total + 1023) / 1024;
                const juce::uint64 needDifat = needFat > 109 ? (needFat - 109 + 1022) / 1023 : 0;
                if (needFat == fatSectors && needDifat == difatSectors) break;
                fatSectors = needFat;
                difatSectors = needDifat;
            }

            // sector numbers
            juce::uint64 next = 0;
            const juce::uint64 fatStart = next;      next += fatSectors;
            const juce::uint64 difatStart = next;    next += difatSectors;
            const juce::uint64 dirStart = next;      next += dirSectors;
            const juce::uint64 miniFatStart = next;  next += miniFatSectors;
            const juce::uint64 miniStart = next;     next += miniStreamSectors;
            for (auto& e : entries)
                if (e.type == stream && e.size >= cutoff)
                {
                    e.start = (uint32_t) next;
                    next += (e.size + sector - 1) / sector;
                }
            const juce::uint64 totalSectors = next;
            if (totalSectors >= 0xFFFFFFF0ull) return false;

            std::vector<uint32_t> fat ((size_t) (fatSectors * 1024), freeSect);
            auto chain = [&fat] (juce::uint64 first, juce::uint64 count)
            {
                for (juce::uint64 i = 0; i < count; ++i)
                    fat[(size_t) (first + i)] = i + 1 < count ? (uint32_t) (first + i + 1) : 0xFFFFFFFE;
            };
            for (juce::uint64 i = 0; i < fatSectors; ++i) fat[(size_t) (fatStart + i)] = fatSect;
            for (juce::uint64 i = 0; i < difatSectors; ++i) fat[(size_t) (difatStart + i)] = difSect;
            chain (dirStart, dirSectors);
            chain (miniFatStart, miniFatSectors);
            chain (miniStart, miniStreamSectors);
            for (auto& e : entries)
                if (e.type == stream && e.size >= cutoff) chain (e.start, (e.size + sector - 1) / sector);

            std::vector<uint32_t> miniFat ((size_t) (miniFatSectors * 1024), freeSect);
            for (auto& e : entries)
                if (e.type == stream && e.size < cutoff && e.size > 0)
                {
                    const auto n = (e.size + mini - 1) / mini;
                    for (juce::uint64 i = 0; i < n; ++i)
                        miniFat[(size_t) (e.start + i)] = i + 1 < n ? (uint32_t) (e.start + i + 1) : endOfChain;
                }

            // header
            juce::MemoryOutputStream h;
            const uint8_t magic[] { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
            h.write (magic, 8);
            h.write (headerClsid.data(), 16);
            h.writeShort (0x003E);                     // minor version
            h.writeShort (0x0004);                     // major version: 4096-byte sectors
            h.writeShort ((short) 0xFFFE);             // little-endian
            h.writeShort (12);                         // sector shift
            h.writeShort (6);                          // mini sector shift
            for (int i = 0; i < 6; ++i) h.writeByte (0);
            h.writeInt ((int) dirSectors);
            h.writeInt ((int) fatSectors);
            h.writeInt ((int) dirStart);
            h.writeInt (0);                            // transaction signature
            h.writeInt ((int) cutoff);
            h.writeInt (miniFatSectors > 0 ? (int) miniFatStart : (int) endOfChain);
            h.writeInt ((int) miniFatSectors);
            h.writeInt (difatSectors > 0 ? (int) difatStart : (int) endOfChain);
            h.writeInt ((int) difatSectors);
            for (juce::uint64 i = 0; i < 109; ++i)
                h.writeInt (i < fatSectors ? (int) (fatStart + i) : (int) freeSect);
            padTo (h, sector);
            if (! out.write (h.getData(), h.getDataSize())) return false;

            // FAT
            {
                juce::MemoryOutputStream m;
                for (auto v : fat) m.writeInt ((int) v);
                if (! out.write (m.getData(), m.getDataSize())) return false;
            }
            // DIFAT: FAT sector locations past the first 109, 1023 per sector + the next DIFAT sector
            for (juce::uint64 d = 0; d < difatSectors; ++d)
            {
                juce::MemoryOutputStream m;
                for (juce::uint64 i = 0; i < 1023; ++i)
                {
                    const juce::uint64 k = 109 + d * 1023 + i;
                    m.writeInt (k < fatSectors ? (int) (fatStart + k) : (int) freeSect);
                }
                m.writeInt (d + 1 < difatSectors ? (int) (difatStart + d + 1) : (int) endOfChain);
                if (! out.write (m.getData(), m.getDataSize())) return false;
            }
            // directory
            {
                juce::MemoryOutputStream m;
                for (size_t i = 0; i < entries.size(); ++i)
                {
                    auto& e = entries[i];
                    const auto utf16 = e.name.toUTF16();
                    int units = 0;
                    for (auto p = utf16; ! p.isEmpty() && units < 31; ++p, ++units) m.writeShort ((short) (uint16_t) *p);
                    for (int k = units; k < 32; ++k) m.writeShort (0);
                    m.writeShort ((short) ((units + 1) * 2));
                    m.writeByte ((char) e.type);
                    m.writeByte ((char) (e.red ? 0 : 1));
                    m.writeInt ((int) e.left);
                    m.writeInt ((int) e.right);
                    m.writeInt ((int) e.child);
                    m.write (e.clsid.data(), 16);
                    m.writeInt (0);                    // state bits
                    m.writeInt64 (0);                  // creation time
                    m.writeInt64 (0);                  // modified time
                    if (e.type == rootStorage)
                    {
                        m.writeInt (miniStreamSectors > 0 ? (int) miniStart : (int) endOfChain);
                        m.writeInt64 ((juce::int64) miniStreamBytes);
                    }
                    else if (e.type == stream)
                    {
                        m.writeInt (e.size > 0 ? (int) e.start : (int) endOfChain);
                        m.writeInt64 ((juce::int64) e.size);
                    }
                    else
                    {
                        m.writeInt (0);
                        m.writeInt64 (0);
                    }
                }
                for (juce::uint64 i = entries.size(); i < dirSectors * 32; ++i)    // unused entries
                {
                    for (int k = 0; k < 64; ++k) m.writeByte (0);
                    m.writeShort (0); m.writeByte (0); m.writeByte (0);
                    m.writeInt ((int) noStream); m.writeInt ((int) noStream); m.writeInt ((int) noStream);
                    for (int k = 0; k < 16 + 4 + 8 + 8 + 4 + 8; ++k) m.writeByte (0);
                }
                if (! out.write (m.getData(), m.getDataSize())) return false;
            }
            // mini FAT
            if (miniFatSectors > 0)
            {
                juce::MemoryOutputStream m;
                for (auto v : miniFat) m.writeInt ((int) v);
                if (! out.write (m.getData(), m.getDataSize())) return false;
            }
            // mini stream
            if (miniStreamSectors > 0)
            {
                juce::MemoryOutputStream m;
                for (auto& e : entries)
                    if (e.type == stream && e.size < cutoff && e.size > 0)
                    {
                        m.write (e.data.getData(), e.data.getSize());
                        padTo (m, mini);
                    }
                padTo (m, sector);
                if (! out.write (m.getData(), m.getDataSize())) return false;
            }
            // large streams
            for (auto& e : entries)
                if (e.type == stream && e.size >= cutoff)
                {
                    if (e.source != juce::File())
                    {
                        juce::FileInputStream in (e.source);
                        if (! in.openedOk() || ! in.setPosition (e.sourceOffset)) return false;
                        juce::HeapBlock<char> buf (1 << 20);
                        juce::uint64 left = e.size;
                        while (left > 0)
                        {
                            const int n = (int) std::min<juce::uint64> (left, (juce::uint64) (1 << 20));
                            const int got = in.read (buf, n);
                            if (got <= 0) return false;
                            if (! out.write (buf, (size_t) got)) return false;
                            left -= (juce::uint64) got;
                        }
                    }
                    else if (! out.write (e.data.getData(), e.data.getSize())) return false;
                    const auto rem = e.size % sector;
                    if (rem != 0)
                    {
                        juce::HeapBlock<char> zeros ((size_t) (sector - rem), true);
                        if (! out.write (zeros, (size_t) (sector - rem))) return false;
                    }
                }
            out.flush();
            return true;
        }

    private:
        enum Type : uint8_t { unknown = 0, storage = 1, stream = 2, rootStorage = 5 };

        struct Entry
        {
            juce::String name;
            Type type = unknown;
            Clsid clsid {};
            std::vector<int> children;
            juce::MemoryBlock data;
            juce::File source;
            juce::int64 sourceOffset = 0;
            juce::uint64 size = 0;
            uint32_t start = 0;
            uint32_t left = 0xFFFFFFFF, right = 0xFFFFFFFF, child = 0xFFFFFFFF;
            bool red = false;
        };
        std::vector<Entry> entries;

        int add (int parent, Entry e)
        {
            const int index = (int) entries.size();
            entries.push_back (std::move (e));
            entries[(size_t) parent].children.push_back (index);
            return index;
        }

        static void padTo (juce::MemoryOutputStream& m, juce::uint64 multiple)
        {
            while (m.getDataSize() % multiple != 0) m.writeByte (0);
        }

        /** [MS-CFB] order: shorter names first, then by upper-cased UTF-16 code units. */
        static bool lessThan (const juce::String& a, const juce::String& b)
        {
            const auto ua = a.toUpperCase(), ub = b.toUpperCase();
            const int la = (int) ua.toUTF16().length(), lb = (int) ub.toUTF16().length();
            if (la != lb) return la < lb;
            auto pa = ua.toUTF16(), pb = ub.toUTF16();
            for (int i = 0; i < la; ++i, ++pa, ++pb)
                if (*pa != *pb) return (uint16_t) *pa < (uint16_t) *pb;
            return false;
        }

        void buildTrees()
        {
            for (auto& e : entries)
            {
                if (e.children.empty()) continue;
                auto kids = e.children;
                std::sort (kids.begin(), kids.end(), [this] (int a, int b) { return lessThan (entries[(size_t) a].name, entries[(size_t) b].name); });
                int maxDepth = 0;
                std::vector<int> depth (kids.size(), 0);
                std::function<int (int, int, int)> build = [&] (int lo, int hi, int d) -> int
                {
                    if (lo > hi) return -1;
                    const int mid = (lo + hi) / 2;
                    depth[(size_t) mid] = d;
                    maxDepth = juce::jmax (maxDepth, d);
                    const int l = build (lo, mid - 1, d + 1), r = build (mid + 1, hi, d + 1);
                    auto& node = entries[(size_t) kids[(size_t) mid]];
                    node.left = l >= 0 ? (uint32_t) kids[(size_t) l] : 0xFFFFFFFF;
                    node.right = r >= 0 ? (uint32_t) kids[(size_t) r] : 0xFFFFFFFF;
                    return mid;
                };
                const int top = build (0, (int) kids.size() - 1, 0);
                const bool full = kids.size() == (size_t) ((1 << (maxDepth + 1)) - 1);
                for (size_t i = 0; i < kids.size(); ++i)
                    entries[(size_t) kids[i]].red = ! full && depth[i] == maxDepth;
                e.child = (uint32_t) kids[(size_t) top];
            }
        }
    };
}

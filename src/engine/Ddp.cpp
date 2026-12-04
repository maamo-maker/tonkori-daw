#include "Ddp.h"

namespace tonkori::cd
{
    //==============================================================================
    juce::String msf (int frames, const juce::String& sep)
    {
        frames = juce::jmax (0, frames);
        return juce::String (frames / (60 * framesPerSecond)).paddedLeft ('0', 2) + sep
             + juce::String ((frames / framesPerSecond) % 60).paddedLeft ('0', 2) + sep
             + juce::String (frames % framesPerSecond).paddedLeft ('0', 2);
    }

    int parseMsf (const juce::String& textIn)
    {
        const auto text = textIn.trim();
        int m = 0, s = 0, f = 0;
        if (text.containsOnly ("0123456789") && text.length() == 6)
        {
            m = text.substring (0, 2).getIntValue(); s = text.substring (2, 4).getIntValue(); f = text.substring (4).getIntValue();
        }
        else
        {
            auto parts = juce::StringArray::fromTokens (text, ":.", {});
            if (parts.size() != 3) return -1;
            for (auto& p : parts) if (p.isEmpty() || ! p.containsOnly ("0123456789")) return -1;
            m = parts[0].getIntValue(); s = parts[1].getIntValue(); f = parts[2].getIntValue();
        }
        if (s > 59 || f > 74) return -1;
        return (m * 60 + s) * framesPerSecond + f;
    }

    juce::String control (const Flags& fl)
    {
        const int nibble = (fl.pre ? 1 : 0) | (fl.dcp ? 2 : 0) | (fl.fourChannel ? 8 : 0);
        return juce::String::toHexString (nibble).toUpperCase() + (fl.scms ? "S" : "1");
    }

    std::optional<Flags> flagsFromControl (const juce::String& c)
    {
        if (c.length() != 2 || (c[1] != '1' && c[1] != 'S')) return {};
        const auto digit = juce::String::charToString (c[0]).toUpperCase();
        if (! digit.containsOnly ("0123456789ABCDEF")) return {};
        const int nibble = digit.getHexValue32();
        Flags f;
        f.pre = (nibble & 1) != 0;
        f.dcp = (nibble & 2) != 0;
        f.fourChannel = (nibble & 8) != 0;
        f.scms = c[1] == 'S';
        return f;
    }

    const juce::StringArray& fieldNames()
    {
        static const juce::StringArray n { "Title", "Performer", "Songwriter", "Composer", "Arranger", "Message" };
        return n;
    }

    const juce::StringArray& cueKeywords()
    {
        static const juce::StringArray n { "TITLE", "PERFORMER", "SONGWRITER", "COMPOSER", "ARRANGER", "MESSAGE" };
        return n;
    }

    bool isEmpty (const Text& t)
    {
        for (auto& s : t) if (s.isNotEmpty()) return false;
        return true;
    }

    bool Disc::hasText() const
    {
        if (! isEmpty (text)) return true;
        for (auto& t : tracks) if (! isEmpty (t.text)) return true;
        return false;
    }

    int Disc::trackEnd (size_t i) const
    {
        return i + 1 < tracks.size() ? tracks[i + 1].first() : leadOut;
    }

    int Disc::trackLength (size_t i) const
    {
        const int next = i + 1 < tracks.size() ? tracks[i + 1].start() : leadOut;
        return next - tracks[i].start();
    }

    //==============================================================================
    juce::String normaliseUpc (const juce::String& s)
    {
        auto d = s.retainCharacters ("0123456789");
        if (d.length() == 12) d = "0" + d;
        return d;
    }

    bool upcCheckDigitOk (const juce::String& e)
    {
        if (e.length() != 13 || ! e.containsOnly ("0123456789")) return false;
        int sum = 0;
        for (int i = 0; i < 12; ++i) sum += (e[i] - '0') * (i % 2 == 0 ? 1 : 3);
        return (10 - sum % 10) % 10 == e[12] - '0';
    }

    juce::String normaliseIsrc (const juce::String& s)
    {
        return s.removeCharacters ("- \t").toUpperCase();
    }

    bool isValidIsrc (const juce::String& s)
    {
        return s.length() == 12 && s.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    }

    bool isLatin1 (const juce::String& s)
    {
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p) if (*p > 0xff) return false;
        return true;
    }

    juce::MemoryBlock toLatin1 (const juce::String& s)
    {
        juce::MemoryBlock b;
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            const juce::uint8 byte = (juce::uint8) (c <= 0xff ? c : '?');
            b.append (&byte, 1);
        }
        return b;
    }

    juce::String fromLatin1 (const void* data, size_t size)
    {
        juce::String s;
        s.preallocateBytes (size * 2 + 1);
        auto* p = static_cast<const juce::uint8*> (data);
        for (size_t i = 0; i < size; ++i) s += juce::String::charToString ((juce::juce_wchar) p[i]);
        return s;
    }

    //==============================================================================
    std::vector<Issue> validate (const Disc& d, bool withCdText)
    {
        std::vector<Issue> v;
        auto err  = [&] (int t, const juce::String& m) { v.push_back ({ Issue::error, t, m }); };
        auto warn = [&] (int t, const juce::String& m) { v.push_back ({ Issue::warning, t, m }); };

        const int n = (int) d.tracks.size();
        if (n == 0) { err (0, "The disc has no tracks."); return v; }
        if (n > 99) err (0, "A CD holds at most 99 tracks; this one has " + juce::String (n) + ".");
        if (d.leadOut > maxFrames) err (0, "The program ends at " + msf (d.leadOut) + "; CD addresses stop at 99:59:74.");
        else if (d.leadOut > 80 * 60 * framesPerSecond)
            warn (0, "Longer than 80 minutes (" + msf (d.leadOut) + "): it won't fit an 80-minute CD-R, and few plants press it.");

        int previous = -1;
        std::map<juce::String, int> isrcs;
        for (int i = 0; i < n; ++i)
        {
            const auto& t = d.tracks[(size_t) i];
            const int num = i + 1;
            if (t.indexes.empty()) { err (num, "No INDEX 01."); continue; }
            if (t.indexes.size() > 99) err (num, "More than 99 index points.");
            if (i == 0)
            {
                if (! t.pregap || *t.pregap != 0)
                    err (1, "Track 1 must begin at 00:00:00 with its pregap (index 00).");
                if (t.start() < minFirstPregap)
                    err (1, "Track 1's pregap is " + msf (t.start()) + "; the Red Book asks for at least 2 seconds (00:02:00).");
            }

            std::vector<int> all;
            if (t.pregap) all.push_back (*t.pregap);
            all.insert (all.end(), t.indexes.begin(), t.indexes.end());
            bool ordered = all.front() > previous || (i == 0 && all.front() >= 0);
            for (size_t k = 1; k < all.size(); ++k) ordered = ordered && all[k] > all[k - 1];
            if (! ordered) err (num, "Index points must come in order, each after the one before.");
            for (int f : all)
                if (f >= d.leadOut) { err (num, "An index point (" + msf (f) + ") is at or past the end of the disc (" + msf (d.leadOut) + ")."); break; }

            if (ordered && d.trackLength ((size_t) i) < minTrackLength)
                err (num, "The track is " + msf (juce::jmax (0, d.trackLength ((size_t) i))) + " long; the Red Book minimum is 4 seconds.");
            if (t.flags.dcp && t.flags.scms) err (num, "Copy permitted (DCP) and SCMS exclude each other.");
            if (t.flags.fourChannel) warn (num, "Flagged four-channel: almost no player supports it.");
            if (t.isrc.isNotEmpty())
            {
                if (! isValidIsrc (t.isrc)) err (num, "ISRC '" + t.isrc + "' is not 12 letters and digits (CC-XXX-YY-NNNNN).");
                else if (auto it = isrcs.find (t.isrc); it != isrcs.end())
                    warn (num, "Same ISRC as track " + juce::String (it->second) + ".");
                else isrcs[t.isrc] = num;
            }
            previous = all.back();
        }

        if (d.upc.isNotEmpty())
        {
            if (! d.upc.containsOnly ("0123456789") || d.upc.length() != 13)
                err (0, "The UPC/EAN must be 12 (UPC-A) or 13 (EAN-13) digits.");
            else if (! upcCheckDigitOk (d.upc))
                warn (0, "The UPC/EAN check digit doesn't match: check the number.");
        }
        if (d.masterId.length() > 48) err (0, "The master ID is " + juce::String (d.masterId.length()) + " characters; DDP allows 48.");
        for (auto p = d.masterId.getCharPointer(); ! p.isEmpty(); ++p)
            if (*p < 32 || *p > 126) { err (0, "The master ID can only use plain ASCII characters."); break; }

        if (withCdText && d.hasText())
        {
            auto checkText = [&] (int track, const Text& text)
            {
                for (int f = 0; f < numFields; ++f)
                {
                    const auto& s = text[(size_t) f];
                    if (! isLatin1 (s)) err (track, "CD-Text " + fieldNames()[f].toLowerCase() + " uses characters CD-Text can't hold (it is ISO 8859-1, Western European).");
                    else if (s.length() > 160) warn (track, "CD-Text " + fieldNames()[f].toLowerCase() + " is over 160 characters; players may cut it.");
                }
            };
            checkText (0, d.text);
            for (int i = 0; i < n; ++i) checkText (i + 1, d.tracks[(size_t) i].text);
            const int packs = cdtext::packCount (d);
            if (packs > cdtext::maxPacks)
                err (0, "CD-Text needs " + juce::String (packs) + " packs; a block holds 256. Shorten the text.");
        }
        return v;
    }

    bool hasErrors (const std::vector<Issue>& v)
    {
        for (auto& i : v) if (i.level == Issue::error) return true;
        return false;
    }

    //==============================================================================
    namespace cdtext
    {
        juce::uint16 crc (const juce::uint8* p)
        {
            unsigned c = 0;
            for (int i = 0; i < 16; ++i)
            {
                c ^= (unsigned) p[i] << 8;
                for (int b = 0; b < 8; ++b) c = ((c & 0x8000) ? ((c << 1) ^ 0x1021) : (c << 1)) & 0xffff;
            }
            return (juce::uint16) (c ^ 0xffff);
        }

        namespace
        {
            struct Pack { int kind = 0, track = 0, position = 0; juce::uint8 data[payloadSize] {}; };

            std::vector<Pack> buildPacks (const Disc& d)
            {
                std::vector<Pack> packs;
                std::vector<std::pair<int, int>> counts;
                for (int f = 0; f < numFields; ++f)
                {
                    bool any = d.text[(size_t) f].isNotEmpty();
                    for (auto& t : d.tracks) any = any || t.text[(size_t) f].isNotEmpty();
                    if (! any) continue;

                    std::vector<juce::uint8> bytes;
                    std::vector<std::pair<int, int>> owners;     // track, position in its string
                    auto add = [&] (int track, const juce::String& s)
                    {
                        auto b = toLatin1 (s);
                        for (size_t i = 0; i <= b.getSize(); ++i)
                        {
                            owners.push_back ({ track, (int) i });
                            bytes.push_back (i < b.getSize() ? static_cast<const juce::uint8*> (b.getData())[i] : 0);
                        }
                    };
                    add (0, d.text[(size_t) f]);
                    for (size_t i = 0; i < d.tracks.size(); ++i) add ((int) i + 1, d.tracks[i].text[(size_t) f]);

                    int count = 0;
                    for (size_t start = 0; start < bytes.size(); start += payloadSize)
                    {
                        Pack p;
                        p.kind = 0x80 + f;
                        p.track = owners[start].first;
                        p.position = juce::jmin (15, owners[start].second);
                        std::memcpy (p.data, bytes.data() + start, juce::jmin ((size_t) payloadSize, bytes.size() - start));
                        packs.push_back (p);
                        ++count;
                    }
                    counts.push_back ({ 0x80 + f, count });
                }
                if (packs.empty()) return packs;

                const int textPacks = (int) packs.size();
                juce::uint8 info[3 * payloadSize] {};
                info[1] = 1;
                info[2] = (juce::uint8) juce::jmin (99, (int) d.tracks.size());
                for (auto [kind, c] : counts) info[4 + kind - 0x80] = (juce::uint8) juce::jmin (255, c);
                info[4 + 0x0f] = 3;
                info[20] = (juce::uint8) ((textPacks + 2) & 0xff);
                info[28] = 0x09;                                  // English
                for (int i = 0; i < 3; ++i)
                {
                    Pack p;
                    p.kind = 0x8f;
                    p.track = i;
                    std::memcpy (p.data, info + i * payloadSize, payloadSize);
                    packs.push_back (p);
                }
                return packs;
            }
        }

        int packCount (const Disc& d) { return (int) buildPacks (d).size(); }

        juce::MemoryBlock encode (const Disc& d)
        {
            auto packs = buildPacks (d);
            juce::MemoryBlock out (packs.size() * (size_t) packSize, true);
            auto* b = static_cast<juce::uint8*> (out.getData());
            for (size_t i = 0; i < packs.size(); ++i, b += packSize)
            {
                b[0] = (juce::uint8) packs[i].kind;
                b[1] = (juce::uint8) packs[i].track;
                b[2] = (juce::uint8) (i & 0xff);
                b[3] = (juce::uint8) packs[i].position;
                std::memcpy (b + 4, packs[i].data, payloadSize);
                const auto c = crc (b);
                b[16] = (juce::uint8) (c >> 8);
                b[17] = (juce::uint8) (c & 0xff);
            }
            return out;
        }

        bool decode (const juce::MemoryBlock& data, Disc& d, int* badCrcs)
        {
            const size_t n = data.getSize() / packSize;
            auto* all = static_cast<const juce::uint8*> (data.getData());
            std::vector<const juce::uint8*> block0;
            int bad = 0;
            for (size_t i = 0; i < n; ++i)
            {
                auto* p = all + i * packSize;
                if (crc (p) != (juce::uint16) ((p[16] << 8) | p[17])) ++bad;
                if (((p[3] >> 4) & 7) == 0) block0.push_back (p);
            }
            if (badCrcs != nullptr) *badCrcs = bad;

            int lastTrack = (int) d.tracks.size();
            for (auto* p : block0) if (p[0] == 0x8f && p[1] == 0) { lastTrack = p[6]; break; }

            bool found = false;
            for (int f = 0; f < numFields; ++f)
            {
                std::vector<const juce::uint8*> kind;
                for (auto* p : block0) if (p[0] == 0x80 + f) kind.push_back (p);
                if (kind.empty()) continue;
                std::vector<juce::uint8> bytes;
                for (auto* p : kind) bytes.insert (bytes.end(), p + 4, p + 4 + payloadSize);

                int track = kind.front()[1];
                juce::String previous;
                size_t start = 0;
                for (size_t i = 0; i <= bytes.size() && track <= lastTrack; ++i)
                {
                    if (i < bytes.size() && bytes[i] != 0) continue;
                    if (i == bytes.size() && start == i) break;
                    auto s = fromLatin1 (bytes.data() + start, i - start);
                    if (s == "\t") s = previous;
                    previous = s;
                    if (track == 0) d.text[(size_t) f] = s;
                    else if (track <= (int) d.tracks.size()) d.tracks[(size_t) track - 1].text[(size_t) f] = s;
                    found = found || s.isNotEmpty();
                    ++track;
                    start = i + 1;
                }
            }
            return found;
        }
    }

    //==============================================================================
    namespace
    {
        constexpr juce::uint32 md5K[64] =
        {
            0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
            0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
            0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
            0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
            0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
            0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
            0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
            0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
        };
        constexpr int md5S[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 };

        inline juce::uint32 rotl (juce::uint32 x, int c) { return (x << c) | (x >> (32 - c)); }
    }

    void Md5::reset()
    {
        s[0] = 0x67452301; s[1] = 0xefcdab89; s[2] = 0x98badcfe; s[3] = 0x10325476;
        length = 0;
        used = 0;
    }

    void Md5::block (const juce::uint8* p)
    {
        juce::uint32 m[16];
        for (int i = 0; i < 16; ++i)
            m[i] = (juce::uint32) p[i * 4] | ((juce::uint32) p[i * 4 + 1] << 8) | ((juce::uint32) p[i * 4 + 2] << 16) | ((juce::uint32) p[i * 4 + 3] << 24);
        juce::uint32 a = s[0], b = s[1], c = s[2], d = s[3];
        for (int i = 0; i < 64; ++i)
        {
            juce::uint32 f; int g;
            if (i < 16)      { f = (b & c) | (~b & d);  g = i; }
            else if (i < 32) { f = (d & b) | (~d & c);  g = (5 * i + 1) & 15; }
            else if (i < 48) { f = b ^ c ^ d;           g = (3 * i + 5) & 15; }
            else             { f = c ^ (b | ~d);        g = (7 * i) & 15; }
            const juce::uint32 tmp = d;
            d = c;
            c = b;
            b = b + rotl (a + f + md5K[i] + m[g], md5S[(i / 16) * 4 + (i & 3)]);
            a = tmp;
        }
        s[0] += a; s[1] += b; s[2] += c; s[3] += d;
    }

    void Md5::update (const void* data, size_t size)
    {
        auto* p = static_cast<const juce::uint8*> (data);
        length += size;
        if (used > 0)
        {
            const size_t take = juce::jmin ((size_t) 64 - used, size);
            std::memcpy (buffer + used, p, take);
            used += take; p += take; size -= take;
            if (used == 64) { block (buffer); used = 0; }
        }
        while (size >= 64) { block (p); p += 64; size -= 64; }
        if (size > 0) { std::memcpy (buffer, p, size); used = size; }
    }

    juce::String Md5::hex()
    {
        const juce::uint64 bits = length * 8;
        const juce::uint8 one = 0x80, zero = 0;
        update (&one, 1);
        while (used != 56) update (&zero, 1);
        juce::uint8 len[8];
        for (int i = 0; i < 8; ++i) len[i] = (juce::uint8) (bits >> (8 * i));
        update (len, 8);
        juce::String out;
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 4; ++k)
                out << juce::String::toHexString ((int) ((s[i] >> (8 * k)) & 0xff)).paddedLeft ('0', 2);
        return out;
    }

    juce::uint32 crc32 (const void* data, size_t size, juce::uint32 previous)
    {
        static const auto table = []
        {
            std::array<juce::uint32, 256> t {};
            for (juce::uint32 n = 0; n < 256; ++n)
            {
                juce::uint32 c = n;
                for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
                t[n] = c;
            }
            return t;
        }();
        juce::uint32 c = previous ^ 0xffffffffu;
        auto* p = static_cast<const juce::uint8*> (data);
        for (size_t i = 0; i < size; ++i) c = table[(c ^ p[i]) & 0xff] ^ (c >> 8);
        return c ^ 0xffffffffu;
    }

    namespace
    {
        template <typename Fn>
        bool forEachChunk (const juce::File& f, Fn&& fn, std::function<bool (double)> progress = {}, double from = 0, double span = 1)
        {
            juce::FileInputStream in (f);
            if (! in.openedOk()) return false;
            const auto total = juce::jmax ((juce::int64) 1, in.getTotalLength());
            juce::HeapBlock<char> buf (1 << 20);
            juce::int64 done = 0;
            for (;;)
            {
                const int n = in.read (buf.get(), 1 << 20);
                if (n <= 0) break;
                fn (buf.get(), (size_t) n);
                done += n;
                if (progress && ! progress (from + span * (double) done / (double) total)) return false;
            }
            return true;
        }

        juce::String crcHex (juce::uint32 c) { return juce::String::toHexString ((juce::int64) c).paddedLeft ('0', 8).toUpperCase(); }
    }

    juce::String md5OfFile (const juce::File& f)
    {
        Md5 m;
        if (! forEachChunk (f, [&] (const char* p, size_t n) { m.update (p, n); })) return {};
        return m.hex();
    }

    juce::uint32 crc32OfFile (const juce::File& f)
    {
        juce::uint32 c = 0;
        forEachChunk (f, [&] (const char* p, size_t n) { c = crc32 (p, n, c); });
        return c;
    }

    //==============================================================================
    namespace
    {
        /** A fixed-width ASCII record, all spaces until set. */
        struct Record
        {
            explicit Record (int size) : data ((size_t) size, ' ') {}
            std::string data;

            void text (int offset, int width, const juce::String& v)
            {
                auto s = v.toStdString();
                if ((int) s.size() > width) s.resize ((size_t) width);
                std::copy (s.begin(), s.end(), data.begin() + offset);
            }
            void number (int offset, int width, juce::int64 v)
            {
                auto s = std::to_string (v);
                if ((int) s.size() > width) s = s.substr (s.size() - (size_t) width);
                std::copy (s.begin(), s.end(), data.begin() + offset + (width - (int) s.size()));
            }
        };

        std::string pqPacket (const juce::String& track, int index, int time, const juce::String& ctl, const juce::String& isrc, const juce::String& upc)
        {
            Record r (64);
            r.text (0, 4, "VVVS");
            r.text (4, 2, track);
            r.text (6, 2, juce::String (index).paddedLeft ('0', 2));
            const auto t = msf (time, {});
            r.text (8 + 8 - t.length(), t.length(), t);
            r.text (16, 2, ctl);
            r.text (20, 12, isrc);
            r.text (32, 13, upc);
            return r.data;
        }

        std::string mapPacket (const juce::String& type, juce::int64 length, const juce::String& sub, const juce::String& cdm,
                               const juce::String& ssm, const juce::String& scr, int pre2, const juce::String& trk, const juce::String& name)
        {
            Record r (128);
            r.text (0, 4, "VVVM");
            r.text (4, 2, type);
            r.number (14, 8, length);
            r.text (30, 8, sub);
            r.text (38, 2, cdm);
            r.text (40, 1, ssm);
            r.text (41, 1, scr);
            if (pre2 >= 0) r.number (46, 4, pre2);
            r.text (55, 2, trk);
            r.number (71, 3, 17);
            r.text (74, 17, name);
            return r.data;
        }

        bool writeBytes (const juce::File& f, const void* data, size_t size)
        {
            f.deleteFile();
            juce::FileOutputStream out (f);
            if (! out.openedOk()) return false;
            if (size > 0 && ! out.write (data, size)) return false;
            out.flush();
            return out.getStatus().wasOk();
        }

        juce::String esc (const juce::String& s)
        {
            return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;");
        }
    }

    WriteResult writeFileset (const Disc& d, const juce::File& folder, const AudioPull& pull, const WriteOptions& o,
                              std::function<bool (double)> progress)
    {
        WriteResult r;
        const auto issues = validate (d, o.cdText);
        for (auto& i : issues)
            if (i.level == Issue::error)
            {
                r.error = (i.track > 0 ? "Track " + juce::String (i.track) + ": " : juce::String()) + i.message;
                return r;
            }
        for (auto* n : { &o.pqName, &o.imageName, &o.cdTextName })
            if (n->isEmpty() || n->length() > 17) { r.error = "DDP file names are 1 to 17 characters: " + *n; return r; }
        if (! folder.createDirectory()) { r.error = "Can't create the folder " + folder.getFullPathName(); return r; }

        // CD-Text
        const auto text = (o.cdText && d.hasText()) ? cdtext::encode (d) : juce::MemoryBlock();

        // PQ descriptor: lead-in with the UPC, every index of every track, lead-out twice
        std::string pq = pqPacket ("00", 0, 0, "01", {}, d.upc);
        for (size_t i = 0; i < d.tracks.size(); ++i)
        {
            const auto& t = d.tracks[i];
            const auto num = juce::String ((int) i + 1).paddedLeft ('0', 2);
            const auto ctl = control (t.flags);
            bool first = true;
            if (t.pregap) { pq += pqPacket (num, 0, *t.pregap, ctl, t.isrc, {}); first = false; }
            for (size_t k = 0; k < t.indexes.size(); ++k)
            {
                pq += pqPacket (num, (int) k + 1, t.indexes[k], ctl, first ? t.isrc : juce::String(), {});
                first = false;
            }
        }
        pq += pqPacket ("AA", 1, d.leadOut, "01", {}, {});
        pq += pqPacket ("AA", 1, d.leadOut, "01", {}, {});

        // Map stream: CD-Text, PQ, audio (cue2ddp's and HOFA's order)
        std::string ms;
        if (text.getSize() > 0) ms += mapPacket ("S0", (juce::int64) text.getSize(), "CDTEXT", {}, {}, {}, -1, "00", o.cdTextName);
        ms += mapPacket ("S0", (juce::int64) pq.size(), "PQ DESCR", {}, {}, {}, -1, {}, o.pqName);
        ms += mapPacket ("D0", d.leadOut, {}, "DA", "7", "1", d.tracks.front().start(), {}, o.imageName);

        Record id (128);
        id.text (0, 8, "DDP 2.00");
        id.text (8, 13, d.upc);
        id.text (38, 48, d.masterId);
        id.text (87, 2, "CD");

        // The audio image, hashed as it is written
        FileSum image { o.imageName };
        {
            const auto f = folder.getChildFile (o.imageName);
            f.deleteFile();
            juce::FileOutputStream out (f);
            if (! out.openedOk()) { r.error = "Can't write " + f.getFullPathName(); return r; }
            Md5 md5;
            juce::uint32 crc = 0;
            const int chunk = samplesPerFrame * framesPerSecond;          // one second
            std::vector<juce::int16> buf ((size_t) chunk * 2);
            const juce::int64 total = (juce::int64) d.leadOut * samplesPerFrame;
            for (juce::int64 done = 0; done < total;)
            {
                const int n = (int) juce::jmin ((juce::int64) chunk, total - done);
                if (! pull (buf.data(), n)) { r.error = "The audio for the image could not be produced."; return r; }
                for (int i = 0; i < n * 2; ++i) buf[(size_t) i] = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) buf[(size_t) i]);
                const size_t bytes = (size_t) n * 4;
                if (! out.write (buf.data(), bytes)) { r.error = "Writing " + o.imageName + " failed (is the disk full?)"; return r; }
                md5.update (buf.data(), bytes);
                crc = crc32 (buf.data(), bytes, crc);
                done += n;
                if (progress && ! progress (0.97 * (double) done / (double) total)) { r.error = "Cancelled"; return r; }
            }
            out.flush();
            if (! out.getStatus().wasOk()) { r.error = "Writing " + o.imageName + " failed: " + out.getStatus().getErrorMessage(); return r; }
            image.size = total * 4;
            image.md5 = md5.hex();
            image.crc = crcHex (crc);
        }

        auto small = [&] (const juce::String& name, const void* data, size_t size) -> bool
        {
            if (! writeBytes (folder.getChildFile (name), data, size)) { r.error = "Can't write " + name; return false; }
            Md5 m; m.update (data, size);
            r.sums.push_back ({ name, (juce::int64) size, m.hex(), crcHex (crc32 (data, size)) });
            return true;
        };
        if (! small ("DDPID", id.data.data(), id.data.size())) return r;
        if (! small ("DDPMS", ms.data(), ms.size())) return r;
        if (text.getSize() > 0 && ! small (o.cdTextName, text.getData(), text.getSize())) return r;
        if (! small (o.pqName, pq.data(), pq.size())) return r;
        r.sums.push_back (image);

        juce::String md5s, crcs = "[CRC32 Checksum]\n";
        for (auto& s : r.sums) { md5s << s.md5 << " *" << s.name << "\n"; crcs << s.name << "=" << s.crc << "\n"; }
        if (! writeBytes (folder.getChildFile ("CHECKSUM.MD5"), md5s.toRawUTF8(), md5s.getNumBytesAsUTF8())
             || ! writeBytes (folder.getChildFile ("CHECKSUM.TXT"), crcs.toRawUTF8(), crcs.getNumBytesAsUTF8()))
        { r.error = "Can't write the checksum files"; return r; }

        if (o.imageCue)
        {
            const auto cue = cueSheet (d, o.imageName, "BINARY");
            if (! writeBytes (folder.getChildFile ("IMAGE.cue"), cue.getData(), cue.getSize())) { r.error = "Can't write IMAGE.cue"; return r; }
        }
        if (o.pqSheetTitle.isNotEmpty())
            if (! folder.getChildFile ("PQ Sheet.html").replaceWithText (pqSheetHtml (d, o.pqSheetTitle, r.sums), false, false, "\n"))
            { r.error = "Can't write the PQ sheet"; return r; }
        if (progress) progress (1.0);
        return r;
    }

    //==============================================================================
    bool ReadResult::checksumsOk() const
    {
        if (checks.empty()) return false;
        for (auto& c : checks) if (! c.ok) return false;
        return true;
    }

    namespace
    {
        juce::File childIgnoringCase (const juce::File& folder, const juce::String& name)
        {
            auto exact = folder.getChildFile (name);
            if (exact.existsAsFile()) return exact;
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false))
                if (f.getFileName().equalsIgnoreCase (name)) return f;
            return exact;
        }

        juce::String field (const juce::MemoryBlock& b, size_t offset, size_t width)
        {
            if (offset + width > b.getSize()) return {};
            return juce::String (static_cast<const char*> (b.getData()) + offset, width).trim();
        }

        juce::int64 numberField (const juce::MemoryBlock& b, size_t offset, size_t width, bool& ok)
        {
            const auto s = field (b, offset, width);
            if (s.isEmpty() || ! s.containsOnly ("0123456789")) { ok = false; return 0; }
            return s.getLargeIntValue();
        }
    }

    ReadResult readFileset (const juce::File& folderOrFile, bool verify, std::function<bool (double)> progress)
    {
        ReadResult r;
        r.folder = folderOrFile.isDirectory() ? folderOrFile : folderOrFile.getParentDirectory();
        auto warn = [&] (const juce::String& m) { r.warnings.push_back ({ Issue::warning, 0, m }); };

        const auto msFile = childIgnoringCase (r.folder, "DDPMS");
        if (! msFile.existsAsFile()) { r.error = "There is no DDPMS file here, so this isn't a DDP fileset."; return r; }

        juce::MemoryBlock ms;
        msFile.loadFileAsData (ms);
        if (ms.getSize() == 0 || ms.getSize() % 128 != 0) { r.error = "DDPMS is " + juce::String ((juce::int64) ms.getSize()) + " bytes, not whole 128-byte packets."; return r; }

        struct Stream { juce::String name; juce::int64 length = 0; int pre2 = -1; };
        std::vector<Stream> audio;
        Stream pq, text;
        for (size_t off = 0; off < ms.getSize(); off += 128)
        {
            juce::MemoryBlock p (static_cast<const char*> (ms.getData()) + off, 128);
            if (field (p, 0, 4) != "VVVM") warn ("A DDPMS packet doesn't start with VVVM.");
            const auto type = field (p, 4, 2), sub = field (p, 30, 8), cdm = field (p, 38, 2);
            bool ok = true;
            Stream s;
            s.length = numberField (p, 14, 8, ok);
            bool preOk = true;
            s.pre2 = (int) numberField (p, 46, 4, preOk);
            if (! preOk) s.pre2 = -1;
            bool sizOk = true;
            const auto siz = (int) numberField (p, 71, 3, sizOk);
            s.name = field (p, 74, sizOk && siz > 0 && siz <= 54 ? (size_t) siz : 17);
            if (type == "D0" && cdm == "DA") { if (! ok) { r.error = "The audio stream's length (DSL) isn't a number."; return r; } audio.push_back (s); }
            else if (type == "S0" && sub == "PQ DESCR") pq = s;
            else if (type == "S0" && sub == "CDTEXT") text = s;
            else if (type.startsWith ("D")) warn ("Stream " + type + " " + cdm + " (" + s.name + ") is not CD audio and is ignored.");
        }
        if (audio.empty()) { r.error = "The fileset has no CD audio stream (D0, DA)."; return r; }
        if (audio.size() > 1) { r.error = "The fileset splits its audio over " + juce::String ((int) audio.size()) + " streams (a CD-Extra or split image); only single-image masters are supported."; return r; }
        if (pq.name.isEmpty()) { r.error = "The fileset has no PQ descriptor stream."; return r; }

        auto& d = r.disc;
        if (auto idFile = childIgnoringCase (r.folder, "DDPID"); idFile.existsAsFile())
        {
            juce::MemoryBlock id;
            idFile.loadFileAsData (id);
            if (id.getSize() != 128) warn ("DDPID is " + juce::String ((juce::int64) id.getSize()) + " bytes, not 128.");
            if (! field (id, 0, 8).startsWith ("DDP 2.0")) warn ("DDPID gives level '" + field (id, 0, 8) + "', not DDP 2.00.");
            d.upc = field (id, 8, 13);
            d.masterId = field (id, 38, 48);
        }
        else warn ("DDPID is missing.");

        // PQ descriptor
        r.pqName = pq.name;
        const auto pqFile = childIgnoringCase (r.folder, pq.name);
        juce::MemoryBlock pqData;
        if (! pqFile.loadFileAsData (pqData) || pqData.getSize() == 0) { r.error = "The PQ descriptor " + pq.name + " is missing."; return r; }
        if (pqData.getSize() % 64 != 0) { r.error = pq.name + " is not whole 64-byte packets."; return r; }
        bool leadOutSeen = false;
        for (size_t off = 0; off < pqData.getSize(); off += 64)
        {
            juce::MemoryBlock p (static_cast<const char*> (pqData.getData()) + off, 64);
            const auto tk = field (p, 4, 2), upc = field (p, 32, 13), isrc = field (p, 20, 12);
            const int index = field (p, 6, 2).getIntValue();
            const int time = parseMsf (field (p, 8, 8));
            if (time < 0) { r.error = "Packet " + juce::String ((int) off / 64) + " of " + pq.name + " has no valid time."; return r; }
            if (upc.isNotEmpty() && d.upc.isEmpty()) d.upc = upc;
            if (tk == "00") continue;
            if (tk == "AA") { d.leadOut = time; leadOutSeen = true; continue; }
            const int num = tk.getIntValue();
            if (num == (int) d.tracks.size() + 1) d.tracks.emplace_back();
            else if (num != (int) d.tracks.size() || num == 0) { r.error = pq.name + " lists track " + tk + " out of order."; return r; }
            auto& t = d.tracks.back();
            if (auto fl = flagsFromControl (field (p, 16, 2))) t.flags = *fl;
            else warn ("Track " + tk + " has an unknown control value '" + field (p, 16, 2) + "'.");
            if (isrc.isNotEmpty()) t.isrc = isrc;
            if (index == 0) t.pregap = time;
            else
            {
                if (index != (int) t.indexes.size() + 1) warn ("Track " + tk + ": index " + juce::String (index) + " is out of sequence.");
                t.indexes.push_back (time);
            }
        }
        if (d.tracks.empty()) { r.error = "The PQ descriptor lists no tracks."; return r; }
        if (! leadOutSeen) { warn ("The PQ descriptor has no lead-out; the image length is used."); d.leadOut = (int) audio[0].length; }
        else if (d.leadOut != audio[0].length)
            warn ("The lead-out (" + msf (d.leadOut) + ") and the image length (" + msf ((int) audio[0].length) + ") differ.");
        if (audio[0].pre2 >= 0 && audio[0].pre2 != d.tracks.front().start())
            warn ("PRE2 (" + juce::String (audio[0].pre2) + ") differs from track 1's start (" + juce::String (d.tracks.front().start()) + ").");

        // Image
        r.image = childIgnoringCase (r.folder, audio[0].name);
        if (! r.image.existsAsFile()) { r.error = "The audio image " + audio[0].name + " is missing."; return r; }
        const auto expected = audio[0].length * sectorBytes;
        if (r.image.getSize() < expected) { r.error = audio[0].name + " is shorter than the fileset says (" + juce::String (r.image.getSize()) + " of " + juce::String (expected) + " bytes)."; return r; }
        if (r.image.getSize() > expected) warn (audio[0].name + " is longer than the fileset says; the extra is ignored.");

        // CD-Text
        if (text.name.isNotEmpty())
        {
            r.cdTextName = text.name;
            juce::MemoryBlock packs;
            if (childIgnoringCase (r.folder, text.name).loadFileAsData (packs) && packs.getSize() >= (size_t) cdtext::packSize)
            {
                int bad = 0;
                cdtext::decode (packs, d, &bad);
                if (packs.getSize() % cdtext::packSize != 0) warn ("CD-Text is not whole 18-byte packs.");
                if (bad > 0) warn (juce::String (bad) + " CD-Text pack(s) have a wrong CRC.");
            }
            else warn ("The CD-Text file " + text.name + " is missing or empty.");
        }

        for (auto& i : validate (d))
            r.warnings.push_back ({ Issue::warning, i.track, i.message });

        if (verify)
        {
            std::map<juce::String, juce::String> md5s, crcs;
            for (auto& f : r.folder.findChildFiles (juce::File::findFiles, false))
            {
                const auto name = f.getFileName();
                if (name.endsWithIgnoreCase (".md5"))
                {
                    juce::StringArray lines;
                    lines.addLines (f.loadFileAsString());
                    for (auto& l : lines)
                    {
                        auto line = l.trim();
                        if (line.length() < 34) continue;
                        const auto hash = line.substring (0, 32);
                        if (! hash.containsOnly ("0123456789abcdefABCDEF")) continue;
                        auto file = line.substring (32).trimStart();
                        if (file.startsWithChar ('*')) file = file.substring (1);
                        if (file.isNotEmpty()) md5s[file.toUpperCase()] = hash.toLowerCase();
                    }
                }
                else if (name.equalsIgnoreCase ("CHECKSUM.TXT"))
                {
                    juce::StringArray lines;
                    lines.addLines (f.loadFileAsString());
                    for (auto& l : lines)
                        if (l.contains ("=") && ! l.trim().startsWithChar ('['))
                            crcs[l.upToFirstOccurrenceOf ("=", false, false).trim().toUpperCase()] = l.fromFirstOccurrenceOf ("=", false, false).trim().toUpperCase();
                }
            }
            if (md5s.empty() && crcs.empty()) warn ("There are no checksum files to verify against.");

            // every listed file, the image last (it's the long one)
            std::vector<juce::String> names;
            for (auto& [n, h] : md5s) names.push_back (n);
            for (auto& [n, h] : crcs) if (! md5s.count (n)) names.push_back (n);
            std::stable_partition (names.begin(), names.end(), [&] (const juce::String& n) { return ! n.equalsIgnoreCase (r.image.getFileName()); });
            for (size_t i = 0; i < names.size(); ++i)
            {
                const auto f = childIgnoringCase (r.folder, names[i]);
                ReadResult::Check c { f.getFileName().isNotEmpty() ? f.getFileName() : names[i] };
                if (! f.existsAsFile()) { c.detail = "missing"; r.checks.push_back (c); continue; }
                Md5 m;
                juce::uint32 crc = 0;
                const double from = (double) i / (double) names.size(), span = 1.0 / (double) names.size();
                if (! forEachChunk (f, [&] (const char* p, size_t n) { m.update (p, n); crc = crc32 (p, n, crc); }, progress, from, span))
                { r.error = "Cancelled"; return r; }
                const auto md5 = m.hex(), crcText = crcHex (crc);
                c.ok = true;
                if (auto it = md5s.find (names[i]); it != md5s.end())
                {
                    c.ok = c.ok && it->second == md5;
                    c.detail << "MD5 " << (it->second == md5 ? "matches" : "differs");
                }
                if (auto it = crcs.find (names[i]); it != crcs.end())
                {
                    c.ok = c.ok && it->second == crcText;
                    c.detail << (c.detail.isEmpty() ? "" : ", ") << "CRC-32 " << (it->second == crcText ? "matches" : "differs");
                }
                r.checks.push_back (c);
            }
        }
        if (progress) progress (1.0);
        return r;
    }

    //==============================================================================
    juce::MemoryBlock cueSheet (const Disc& d, const juce::String& fileName, const juce::String& fileType)
    {
        juce::String s;
        auto textLines = [&] (const Text& t, const juce::String& indent)
        {
            for (int f = 0; f < numFields; ++f)
                if (t[(size_t) f].isNotEmpty()) s << indent << cueKeywords()[f] << " \"" << t[(size_t) f] << "\"\n";
        };
        if (d.upc.isNotEmpty()) s << "CATALOG " << d.upc << "\n";
        textLines (d.text, {});
        s << "FILE \"" << fileName << "\" " << fileType << "\n";
        for (size_t i = 0; i < d.tracks.size(); ++i)
        {
            const auto& t = d.tracks[i];
            s << "  TRACK " << juce::String ((int) i + 1).paddedLeft ('0', 2) << " AUDIO\n";
            textLines (t.text, "    ");
            if (t.isrc.isNotEmpty()) s << "    ISRC " << t.isrc << "\n";
            juce::String flags;
            if (t.flags.pre) flags << " PRE";
            if (t.flags.dcp) flags << " DCP";
            if (t.flags.fourChannel) flags << " 4CH";
            if (t.flags.scms) flags << " SCMS";
            if (flags.isNotEmpty()) s << "    FLAGS" << flags << "\n";
            if (t.pregap) s << "    INDEX 00 " << msf (*t.pregap) << "\n";
            for (size_t k = 0; k < t.indexes.size(); ++k)
                s << "    INDEX " << juce::String ((int) k + 1).paddedLeft ('0', 2) << " " << msf (t.indexes[k]) << "\n";
        }
        return toLatin1 (s);
    }

    juce::String describe (const Disc& d)
    {
        juce::String s;
        s << (int) d.tracks.size() << (d.tracks.size() == 1 ? " track, " : " tracks, ") << msf (d.leadOut);
        if (d.upc.isNotEmpty()) s << ", UPC/EAN " << d.upc;
        if (d.hasText()) s << ", CD-Text";
        return s;
    }

    juce::String pqSheetHtml (const Disc& d, const juce::String& title, const std::vector<FileSum>& sums)
    {
        juce::String h;
        h << "<!doctype html>\n<html><head><meta charset=\"utf-8\"><title>PQ Sheet: " << esc (title) << "</title>\n<style>\n"
             "body{font:12px -apple-system,Helvetica,Arial,sans-serif;margin:28px;color:#111}\n"
             "h1{font-size:20px;margin:0 0 2px}h2{font-size:14px;margin:22px 0 6px}.sub{color:#555}\n"
             "table{border-collapse:collapse;width:100%}th,td{border-bottom:1px solid #ddd;padding:3px 7px;text-align:left;vertical-align:top}\n"
             "th{background:#f0f0f0;font-weight:600}td.t,td.n{font-variant-numeric:tabular-nums;white-space:nowrap}td.n{text-align:right}\n"
             ".mono{font-family:Menlo,Consolas,monospace;font-size:11px}tr.track td{border-top:1px solid #999}.dim{color:#888}\n"
             "@media print{body{margin:10mm}}\n</style></head><body>\n";
        h << "<h1>PQ Sheet</h1>\n<div class=\"sub\">" << esc (title) << " &middot; "
          << juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M") << " &middot; Tonkori DAW</div>\n";

        const int playStart = d.tracks.empty() ? 0 : d.tracks.front().start();
        h << "<h2>Disc</h2><table>\n";
        auto row = [&] (const juce::String& k, const juce::String& v) { h << "<tr><th style=\"width:180px\">" << k << "</th><td>" << v << "</td></tr>\n"; };
        row ("UPC / EAN", d.upc.isNotEmpty() ? esc (d.upc) : "<span class=dim>none</span>");
        if (d.masterId.isNotEmpty()) row ("Master ID", esc (d.masterId));
        row ("Tracks", juce::String ((int) d.tracks.size()));
        row ("Lead-out (program end)", msf (d.leadOut));
        row ("Playing time", msf (d.leadOut - playStart) + " <span class=dim>(track 1 index 01 to lead-out)</span>");
        for (int f = 0; f < numFields; ++f)
            if (d.text[(size_t) f].isNotEmpty()) row ("CD-Text " + fieldNames()[f].toLowerCase(), esc (d.text[(size_t) f]));
        h << "</table>\n";

        h << "<h2>Tracks and index points</h2><table>\n<tr><th>Track</th><th>Index</th><th>Start</th><th>Length</th><th>Pause</th>"
             "<th>ISRC</th><th>PRE</th><th>DCP</th><th>SCMS</th><th>Title</th><th>Performer</th></tr>\n";
        for (size_t i = 0; i < d.tracks.size(); ++i)
        {
            const auto& t = d.tracks[i];
            const auto num = juce::String ((int) i + 1).paddedLeft ('0', 2);
            const auto yes = [] (bool b) { return b ? juce::String ("Yes") : juce::String ("<span class=dim>-</span>"); };
            bool first = true;
            auto line = [&] (int index, int frame)
            {
                const bool main = index == 1;
                h << "<tr" << (first ? " class=\"track\"" : "") << "><td>" << (first ? num : juce::String()) << "</td><td>"
                  << juce::String (index).paddedLeft ('0', 2) << "</td><td class=t>" << msf (frame) << "</td>";
                if (main)
                {
                    const int pause = t.pregap ? t.start() - *t.pregap : 0;
                    h << "<td class=t>" << msf (d.trackLength (i)) << "</td><td class=t>" << (pause > 0 ? msf (pause) : juce::String ("<span class=dim>-</span>"))
                      << "</td><td class=mono>" << esc (t.isrc) << "</td><td>" << yes (t.flags.pre) << "</td><td>" << yes (t.flags.dcp)
                      << "</td><td>" << yes (t.flags.scms) << "</td><td>" << esc (t.text[Field::title]) << "</td><td>" << esc (t.text[Field::performer]) << "</td>";
                }
                else h << "<td colspan=8></td>";
                h << "</tr>\n";
                first = false;
            };
            if (t.pregap) line (0, *t.pregap);
            for (size_t k = 0; k < t.indexes.size(); ++k) line ((int) k + 1, t.indexes[k]);
        }
        h << "<tr class=\"track\"><td>AA</td><td>01</td><td class=t>" << msf (d.leadOut) << "</td><td colspan=8 class=dim>lead-out</td></tr>\n</table>\n";

        if (d.hasText())
        {
            h << "<h2>CD-Text</h2><table>\n<tr><th>Track</th>";
            for (auto& n : fieldNames()) h << "<th>" << n << "</th>";
            h << "</tr>\n<tr><td>Disc</td>";
            for (auto& s : d.text) h << "<td>" << esc (s) << "</td>";
            h << "</tr>\n";
            for (size_t i = 0; i < d.tracks.size(); ++i)
            {
                h << "<tr><td>" << juce::String ((int) i + 1).paddedLeft ('0', 2) << "</td>";
                for (auto& s : d.tracks[i].text) h << "<td>" << esc (s) << "</td>";
                h << "</tr>\n";
            }
            h << "</table>\n";
        }

        if (! sums.empty())
        {
            h << "<h2>Files</h2><table>\n<tr><th>File</th><th>Bytes</th><th>MD5</th><th>CRC-32</th></tr>\n";
            for (auto& s : sums)
                h << "<tr><td>" << esc (s.name) << "</td><td class=n>" << juce::String (s.size) << "</td><td class=mono>" << s.md5
                  << "</td><td class=mono>" << s.crc << "</td></tr>\n";
            h << "</table>\n";
        }
        h << "</body></html>\n";
        return h;
    }

    //==============================================================================
    ImageReader::ImageReader (const juce::File& image)
    {
        auto s = std::make_unique<juce::FileInputStream> (image);
        if (s->openedOk()) { frames = s->getTotalLength() / 4; stream = std::move (s); }
    }

    bool ImageReader::read (juce::int64 firstFrame, juce::int16* out, int n)
    {
        if (stream == nullptr || n <= 0) return false;
        const int avail = (int) juce::jlimit ((juce::int64) 0, (juce::int64) n, frames - firstFrame);
        if (avail > 0)
        {
            if (! stream->setPosition (firstFrame * 4)) return false;
            if (stream->read (out, avail * 4) != avail * 4) return false;
            for (int i = 0; i < avail * 2; ++i) out[i] = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) out[i]);
        }
        std::fill (out + juce::jmax (0, avail) * 2, out + n * 2, (juce::int16) 0);
        return true;
    }
}

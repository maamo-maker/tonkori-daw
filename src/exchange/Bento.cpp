#include "Bento.h"
#include <set>

namespace tonkori::bento
{
namespace
{
    constexpr uint8_t magic[8] { 0xA4, 'C', 'M', 0xA5, 'H', 'd', 'r', 0xD7 };

    namespace op
    {
        constexpr int newObject = 1, newProperty = 2, newType = 3, explicitGen = 4;
        constexpr int offset4 = 5, contOffset4 = 6, offset8 = 7, contOffset8 = 8;
        constexpr int immediate0 = 9, immediate4 = 13, contImmediate4 = 14;
        constexpr int referenceList = 15, endOfBuffer = 24, noop = 0xFF;
    }

    constexpr u32 blockBytes = 1024;
    constexpr u64 maxToc = 512u << 20;

    void putU32 (std::vector<uint8_t>& v, u32 x)
    {
        for (int i = 0; i < 4; ++i) v.push_back ((uint8_t) ((x >> (8 * i)) & 0xFF));
    }

    void setU32 (std::vector<uint8_t>& v, size_t at, u32 x)
    {
        for (int i = 0; i < 4; ++i) v[at + (size_t) i] = (uint8_t) ((x >> (8 * i)) & 0xFF);
    }
}

u64 Value::size() const
{
    u64 n = 0;
    for (auto& s : segments) n += s.length;
    return n;
}

const Value* Object::find (u32 property) const
{
    for (auto& v : values) if (v.property == property) return &v;
    return nullptr;
}

//==============================================================================
u32 Reader::u32At (const uint8_t* p) const
{
    return bigEndian ? ((u32) p[0] << 24) | ((u32) p[1] << 16) | ((u32) p[2] << 8) | p[3]
                     : ((u32) p[3] << 24) | ((u32) p[2] << 16) | ((u32) p[1] << 8) | p[0];
}

juce::uint16 Reader::u16At (const uint8_t* p) const
{
    return bigEndian ? (juce::uint16) ((p[0] << 8) | p[1]) : (juce::uint16) ((p[1] << 8) | p[0]);
}

u64 Reader::u64At (const uint8_t* p) const
{
    const u64 a = u32At (p), b = u32At (p + 4);
    return bigEndian ? (a << 32) | b : (b << 32) | a;
}

bool Reader::readAt (u64 offset, void* dest, size_t n) const
{
    if (offset + n > (u64) fileSize) return false;
    const juce::ScopedLock sl (readLock);
    return in != nullptr && in->setPosition ((juce::int64) offset) && in->read (dest, (int) n) == (int) n;
}

bool Reader::open (const juce::File& f)
{
    file = f;
    objects.clear(); names.clear(); properties.clear(); types.clear(); referenceCache.clear();
    in = std::make_unique<juce::FileInputStream> (f);
    if (! in->openedOk()) return fail ("can't open the file");
    fileSize = in->getTotalLength();
    if (fileSize < 24) return fail ("it's too short to be an OMF file");

    uint8_t label[24];
    if (! readAt ((u64) fileSize - 24, label, 24)) return fail ("can't read the file");
    if (std::memcmp (label, magic, 8) != 0) return fail ("it isn't an OMF file (no Bento container label)");

    // the version field tells the byte order: 1 or 2 read as little-endian, else big-endian
    bigEndian = false;
    const auto versionLE = u16At (label + 12);
    if (versionLE != 1 && versionLE != 2) bigEndian = true;
    major = u16At (label + 12);
    if (major != 1 && major != 2) return fail ("unknown container version " + juce::String (major));

    auto blockSize = (u32) u16At (label + 10) * 1024u;
    if (blockSize == 0) blockSize = blockBytes;
    const u64 tocOffset = u32At (label + 16), tocSize = u32At (label + 20);
    if (tocSize == 0 || tocSize > maxToc || tocOffset + tocSize > (u64) fileSize)
        return fail ("its table of contents is damaged");

    juce::MemoryBlock toc ((size_t) tocSize);
    if (! readAt (tocOffset, toc.getData(), (size_t) tocSize)) return fail ("can't read its table of contents");
    if (! parseToc (toc, blockSize)) return false;

    // global names: objects whose one value is a property or type name
    for (auto& [id, obj] : objects)
        for (auto& v : obj.values)
            if ((v.property == std_id::propertyName || v.property == std_id::typeName) && v.size() < 1024)
            {
                const auto b = read (v);
                if (b.getSize() == 0) continue;
                const auto* c = static_cast<const char*> (b.getData());
                size_t len = 0;
                while (len < b.getSize() && c[len] != 0) ++len;
                const auto s = juce::String::fromUTF8 (c, (int) len);
                if (s.isEmpty()) continue;
                names[id] = s;
                auto& table = v.property == std_id::propertyName ? properties : types;
                table.emplace (s.toStdString(), id);
            }
    if (objects.count (std_id::toc) == 0) return fail ("its table of contents is incomplete");
    return true;
}

bool Reader::parseToc (const juce::MemoryBlock& block, u32 blockSize)
{
    const auto* t = static_cast<const uint8_t*> (block.getData());
    const size_t n = block.getSize();
    size_t pos = 0;

    auto code = [&]() -> int
    {
        while (pos < n)
        {
            const int b = t[pos++];
            if (b == op::endOfBuffer) { pos = (pos + blockSize - 1) / blockSize * blockSize; continue; }
            if (b == op::noop) continue;
            return b;
        }
        return -1;
    };
    auto word = [&] (u32& w) -> bool
    {
        if (pos + 4 > n) return false;
        w = u32At (t + pos);
        pos += 4;
        return true;
    };

    u32 obj = 0, prop = 0, type = 0;
    Value* current = nullptr;
    auto start = [&]
    {
        auto& values = objects[obj].values;
        values.push_back ({});
        values.back().property = prop;
        values.back().type = type;
        current = &values.back();
    };
    auto bad = [&] { return fail ("its table of contents is damaged (at byte " + juce::String ((juce::int64) pos) + ")"); };

    for (int c = code(); c >= 0; c = code())
    {
        switch (c)
        {
            case op::newObject:
                if (! word (obj) || ! word (prop) || ! word (type)) return bad();
                start();
                break;
            case op::newProperty:
                if (obj == 0 || ! word (prop) || ! word (type)) return bad();
                start();
                break;
            case op::newType:
                if (obj == 0 || ! word (type)) return bad();
                start();
                break;
            case op::explicitGen:
            {
                u32 g;
                if (! word (g)) return bad();
                break;
            }
            case op::referenceList:
            {
                u32 r;
                if (current == nullptr || ! word (r)) return bad();
                current->referenceList = r;
                break;
            }
            case op::offset4: case op::contOffset4:
            {
                Segment s;
                u32 o, l;
                if (current == nullptr || ! word (o) || ! word (l)) return bad();
                s.offset = o; s.length = l;
                current->segments.push_back (s);
                break;
            }
            case op::offset8: case op::contOffset8:
            {
                Segment s;
                if (current == nullptr || pos + 12 > n) return bad();
                s.offset = u64At (t + pos);
                pos += 8;
                u32 l;
                word (l);
                s.length = l;
                current->segments.push_back (s);
                break;
            }
            case op::immediate0:
                if (current == nullptr) return bad();
                current->segments.push_back ({ 0, 0, true, {} });
                break;
            case 10: case 11: case 12: case op::immediate4: case op::contImmediate4:
            {
                if (current == nullptr || pos + 4 > n) return bad();
                Segment s;
                s.immediate = true;
                s.length = (u32) (c == op::contImmediate4 ? 4 : c - op::immediate0);
                std::memcpy (s.bytes.data(), t + pos, 4);
                pos += 4;
                current->segments.push_back (s);
                break;
            }
            default:
                return bad();
        }
    }
    return true;
}

const Object* Reader::object (u32 id) const
{
    const auto it = objects.find (id);
    return it != objects.end() ? &it->second : nullptr;
}

u32 Reader::propertyId (const juce::String& name) const
{
    const auto it = properties.find (name.toStdString());
    return it != properties.end() ? it->second : 0;
}

u32 Reader::typeId (const juce::String& name) const
{
    const auto it = types.find (name.toStdString());
    return it != types.end() ? it->second : 0;
}

juce::String Reader::nameOf (u32 id) const
{
    const auto it = names.find (id);
    return it != names.end() ? it->second : juce::String();
}

juce::MemoryBlock Reader::read (const Value& v, u64 limit) const
{
    const auto total = v.size();
    if (total > limit) return {};
    juce::MemoryBlock b ((size_t) total);
    auto* d = static_cast<uint8_t*> (b.getData());
    size_t at = 0;
    for (auto& s : v.segments)
    {
        if (s.length == 0) continue;
        if (s.immediate) std::memcpy (d + at, s.bytes.data(), juce::jmin ((size_t) 4, (size_t) s.length));
        else if (s.length > 0 && ! readAt (s.offset, d + at, s.length)) return {};
        at += s.length;
    }
    return b;
}

bool Reader::copy (const Value& v, juce::OutputStream& out, const std::function<bool (double)>& progress) const
{
    const auto total = (double) juce::jmax ((u64) 1, v.size());
    u64 done = 0;
    juce::HeapBlock<char> buf (1 << 20);
    for (auto& s : v.segments)
    {
        if (s.immediate)
        {
            if (! out.write (s.bytes.data(), s.length)) return false;
            done += s.length;
            continue;
        }
        for (u64 at = 0; at < s.length; )
        {
            const auto chunk = (size_t) std::min<u64> (s.length - at, 1 << 20);
            if (! readAt (s.offset + at, buf, chunk) || ! out.write (buf, chunk)) return false;
            at += chunk;
            done += chunk;
            if (progress && ! progress ((double) done / total)) return false;
        }
    }
    return true;
}

u32 Reader::resolve (const Value& v, u32 key) const
{
    if (v.referenceList == 0) return key;
    auto it = referenceCache.find (v.referenceList);
    if (it == referenceCache.end())
    {
        std::map<u32, u32> pairs;
        if (auto* list = object (v.referenceList))
            if (auto* refs = list->find (std_id::references))
            {
                const auto b = read (*refs, 16u << 20);
                const auto* p = static_cast<const uint8_t*> (b.getData());
                for (size_t i = 0; i + 8 <= b.getSize(); i += 8)
                    pairs.emplace (u32At (p + i), u32At (p + i + 4));
            }
        it = referenceCache.emplace (v.referenceList, std::move (pairs)).first;
    }
    const auto f = it->second.find (key);
    return f != it->second.end() ? f->second : key;
}

//==============================================================================
Writer::Writer (const juce::File& dest)
    : destination (dest), temp (dest.getSiblingFile ("." + dest.getFileName() + ".part"))
{
    temp.deleteFile();
    out = std::make_unique<juce::FileOutputStream> (temp);
    if (! out->openedOk()) { failWith ("can't write " + temp.getFullPathName()); return; }
    // no value at offset 0: REAPER's and Ardour's loader take a value there as missing
    const char pad[4] {};
    append (pad, sizeof (pad));
}

Writer::~Writer()
{
    out.reset();
    if (! finished) temp.deleteFile();
}

u32 Writer::newObject()
{
    return nextId++;
}

u32 Writer::name (const juce::String& s, bool isType, std::map<juce::String, u32>& table)
{
    if (auto it = table.find (s); it != table.end()) return it->second;
    const auto id = newObject();
    const auto utf = s.toStdString();
    const auto seg = append (utf.c_str(), utf.size() + 1);       // with its terminating zero
    entries[id].push_back ({ isType ? std_id::typeName : std_id::propertyName, std_id::ascii7, 0, seg });
    table[s] = id;
    return id;
}

u32 Writer::propertyName (const juce::String& s) { return name (s, false, propertyNames); }
u32 Writer::typeName (const juce::String& s)     { return name (s, true, typeNames); }

Segment Writer::append (const void* data, size_t size)
{
    Segment s;
    s.offset = position;
    s.length = (u32) size;
    if (ok && size > 0 && ! out->write (data, size)) failWith ("couldn't write (disk full?)");
    position += size;
    if (position > 0xFFFFFFF0ull) failWith ("the file would be over 4 GB");
    return s;
}

void Writer::add (u32 object, u32 property, u32 type, const void* data, size_t size, u32 refList)
{
    Entry e { property, type, refList, {} };
    if (size > 0 && size <= 4)
    {
        e.segment.immediate = true;
        e.segment.length = (u32) size;
        std::memcpy (e.segment.bytes.data(), data, size);
    }
    else e.segment = append (data, size);
    entries[object].push_back (e);
}

bool Writer::addStream (u32 object, u32 property, u32 type, juce::InputStream& src, juce::int64 size,
                        const std::function<bool (double)>& progress)
{
    if (! ok) return false;
    if (size < 0 || (u64) size + position > 0xFFFFFFF0ull) return failWith ("the file would be over 4 GB");
    Entry e { property, type, 0, {} };
    e.segment.offset = position;
    e.segment.length = (u32) size;
    juce::HeapBlock<char> buf (1 << 20);
    for (juce::int64 done = 0; done < size; )
    {
        const int chunk = (int) juce::jmin ((juce::int64) (1 << 20), size - done);
        if (src.read (buf, chunk) != chunk) return failWith ("couldn't read the media");
        if (! out->write (buf, (size_t) chunk)) return failWith ("couldn't write (disk full?)");
        done += chunk;
        position += (u64) chunk;
        if (progress && ! progress ((double) done / (double) size)) return failWith ("cancelled");
    }
    entries[object].push_back (e);
    return true;
}

u32 Writer::referenceList (const std::vector<u32>& ids)
{
    std::vector<uint8_t> pairs;
    std::set<u32> seen;
    for (auto id : ids)
        if (seen.insert (id).second) { putU32 (pairs, id); putU32 (pairs, id); }
    const auto list = newObject();
    add (list, std_id::references, std_id::referenceType, pairs.data(), pairs.size());
    return list;
}

bool Writer::finish()
{
    if (! ok) return false;

    // the data area ends on a 4-byte boundary, as the Toolkit leaves it
    while ((position & 3) != 0) { const char z = 0; append (&z, 1); }
    const u64 tocOffset = position;

    std::vector<uint8_t> toc;
    auto entry = [&toc] (std::initializer_list<u32> words, int opcode)
    {
        const size_t len = 1 + 4 * words.size();
        if (toc.size() % blockBytes + len > blockBytes)
        {
            toc.push_back (op::endOfBuffer);
            while (toc.size() % blockBytes != 0) toc.push_back (op::noop);
        }
        const auto at = toc.size();
        toc.push_back ((uint8_t) opcode);
        for (auto w : words) putU32 (toc, w);
        return at + 1;
    };
    auto immediate = [&toc, &entry] (const Segment& s)
    {
        const auto at = entry ({ 0 }, op::immediate0 + (int) s.length);
        std::memcpy (toc.data() + at, s.bytes.data(), 4);
    };
    auto value = [&] (const Entry& e)
    {
        if (e.referenceList != 0) entry ({ e.referenceList }, op::referenceList);
        if (e.segment.immediate) immediate (e.segment);
        else entry ({ (u32) e.segment.offset, e.segment.length }, op::offset4);
    };

    // object 1: the TOC's own properties, then whatever else is set on it (an OMF file's header)
    entry ({ std_id::toc, std_id::seed, std_id::tocType }, op::newObject);
    entry ({ 1 }, op::explicitGen);
    entry ({ nextId }, op::immediate4);
    entry ({ std_id::minSeed, std_id::tocType }, op::newProperty);
    entry ({ std_id::firstUserId }, op::immediate4);
    entry ({ std_id::tocObject, std_id::tocType }, op::newProperty);
    const auto tocField = entry ({ 0, 0 }, op::offset4);
    entry ({ std_id::container, std_id::tocType }, op::newProperty);
    const auto containerField = entry ({ 0, 0 }, op::offset4);
    entry ({ std_id::deleted, std_id::tocType }, op::newProperty);
    entry ({ 0 }, op::immediate4);

    for (auto& [id, list] : entries)
    {
        bool first = id != std_id::toc;
        for (auto& e : list)
        {
            if (first) entry ({ id, e.property, e.type }, op::newObject);
            else entry ({ e.property, e.type }, op::newProperty);
            first = false;
            value (e);
        }
    }
    toc.push_back (op::endOfBuffer);
    while ((toc.size() & 3) != 0) toc.push_back (op::noop);

    const auto tocSize = (u32) toc.size();
    const u64 total = tocOffset + tocSize + 24;
    if (total > 0xFFFFFFF0ull) return failWith ("the file would be over 4 GB");
    setU32 (toc, tocField, (u32) tocOffset);
    setU32 (toc, tocField + 4, tocSize);
    setU32 (toc, containerField, 0);
    setU32 (toc, containerField + 4, (u32) total);

    std::vector<uint8_t> label (magic, magic + 8);
    for (juce::uint16 w : { (juce::uint16) 0x0101, (juce::uint16) 1, (juce::uint16) 2, (juce::uint16) 0 })
    {
        label.push_back ((uint8_t) (w & 0xFF));
        label.push_back ((uint8_t) (w >> 8));
    }
    putU32 (label, (u32) tocOffset);
    putU32 (label, tocSize);

    if (! out->write (toc.data(), toc.size()) || ! out->write (label.data(), label.size()))
        return failWith ("couldn't write (disk full?)");
    out->flush();
    const bool good = ! out->getStatus().failed();
    out.reset();
    if (! good) return failWith ("couldn't write (disk full?)");
    destination.deleteFile();
    if (! temp.moveFileTo (destination)) return failWith ("couldn't create " + destination.getFullPathName());
    finished = true;
    return true;
}
}

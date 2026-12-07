#include "Omf.h"
#include <atomic>
#include <climits>
#include <ctime>

namespace tonkori::omf
{
namespace
{
    void put (std::vector<uint8_t>& v, juce::uint64 x, int bytes)
    {
        for (int i = 0; i < bytes; ++i) v.push_back ((uint8_t) ((x >> (8 * i)) & 0xFF));
    }

    juce::String decodeText (const char* c, size_t n)
    {
        if (c == nullptr || n == 0) return {};
        size_t len = 0;
        while (len < n && c[len] != 0) ++len;
        if (juce::CharPointer_UTF8::isValidString (c, (int) len)) return juce::String::fromUTF8 (c, (int) len);
        juce::String s;                                    // not UTF-8: Latin-1
        for (size_t i = 0; i < len; ++i) s += (juce::juce_wchar) (uint8_t) c[i];
        return s;
    }
}

juce::String Uid::toString() const
{
    return juce::String::toHexString ((int) prefix) + "-" + juce::String::toHexString ((int) major) + "-" + juce::String::toHexString ((int) minor);
}

Uid Uid::make()
{
    static const u32 base = (u32) juce::Random::getSystemRandom().nextInt();
    static std::atomic<u32> counter { 0 };
    Uid u;
    u.prefix = -1;                                        // no registered application code, as the Toolkit's samples
    u.major = (u32) std::time (nullptr);
    u.minor = base + counter++;
    return u;
}

//==============================================================================
bool File::open (const juce::File& f)
{
    if (! bento.open (f)) return fail (bento.getError());
    classProperty = bento.propertyId ("OMFI:OOBJ:ObjClass");
    if (classProperty == 0)
    {
        if (bento.propertyId ("OMFI:ObjID") != 0)
        {
            major = 1;
            return fail ("it's an OMF 1.0 file; Tonkori DAW reads OMF 2.0, so export it again as OMF 2.0 (or as AAF)");
        }
        return fail ("it isn't an OMF Interchange file");
    }

    if (classOf (head) != "HEAD")
    {
        head = 0;
        for (auto& [id, obj] : bento.getObjects())
            if (classOf (id) == "HEAD") { head = id; break; }
        if (head == 0) return fail ("it has no OMF header");
    }

    const auto order = data (head, "OMFI:HEAD:ByteOrder", 4);
    if (order.getSize() >= 2)
        bigEndian = static_cast<const uint8_t*> (order.getData())[0] == 'M';
    else bigEndian = bento.isBigEndian();

    const auto ver = data (head, "OMFI:HEAD:Version", 4);
    major = ver.getSize() >= 1 ? static_cast<const uint8_t*> (ver.getData())[0] : 2;
    if (major == 1) return fail ("it's an OMF 1.0 file; Tonkori DAW reads OMF 2.0, so export it again as OMF 2.0 (or as AAF)");
    if (major < 1 || major > 3) major = 2;
    return true;
}

u32 File::propertyId (const char* name) const
{
    auto it = propertyIds.find (name);
    if (it == propertyIds.end()) it = propertyIds.emplace (name, bento.propertyId (name)).first;
    return it->second;
}

const bento::Value* File::value (u32 object, const char* property) const
{
    const auto pid = propertyId (property);
    if (pid == 0) return nullptr;
    auto* o = bento.object (object);
    return o != nullptr ? o->find (pid) : nullptr;
}

juce::String File::classOf (u32 object) const
{
    auto* o = bento.object (object);
    auto* v = o != nullptr && classProperty != 0 ? o->find (classProperty) : nullptr;
    if (v == nullptr || v->size() != 4) return {};
    const auto b = bento.read (*v, 4);
    if (b.getSize() != 4) return {};
    return juce::String (static_cast<const char*> (b.getData()), 4);
}

juce::MemoryBlock File::data (u32 object, const char* property, bento::u64 limit) const
{
    auto* v = value (object, property);
    return v != nullptr ? bento.read (*v, limit) : juce::MemoryBlock();
}

juce::int64 File::integerFrom (const juce::MemoryBlock& b, bool isUnsigned) const
{
    const auto* p = static_cast<const uint8_t*> (b.getData());
    juce::uint64 x = 0;
    const auto n = b.getSize();
    if (n != 1 && n != 2 && n != 4 && n != 8) return 0;
    for (size_t i = 0; i < n; ++i)
        x |= (juce::uint64) p[bigEndian ? n - 1 - i : i] << (8 * i);
    if (isUnsigned || n == 8) return (juce::int64) x;
    const auto sign = (juce::uint64) 1 << (8 * n - 1);
    return (juce::int64) ((x ^ sign) - sign);
}

juce::int64 File::integer (u32 object, const char* property, juce::int64 fallback) const
{
    auto* v = value (object, property);
    if (v == nullptr || v->size() > 8) return fallback;
    const auto type = bento.nameOf (v->type);
    const bool isUnsigned = type.startsWith ("omfi:UInt") || type == "omfi:Boolean";
    const auto b = bento.read (*v, 8);
    if (b.getSize() == 0) return fallback;
    return integerFrom (b, isUnsigned);
}

Rational File::rational (u32 object, const char* property) const
{
    const auto b = data (object, property, 8);
    if (b.getSize() != 8) return { 0, 0 };
    juce::MemoryBlock a (b.getData(), 4), c (static_cast<const char*> (b.getData()) + 4, 4);
    return { integerFrom (a, false), integerFrom (c, false) };
}

juce::String File::string (u32 object, const char* property) const
{
    const auto b = data (object, property, 1 << 16);
    return decodeText (static_cast<const char*> (b.getData()), b.getSize());
}

Uid File::uid (u32 object, const char* property) const
{
    const auto b = data (object, property, 12);
    if (b.getSize() != 12) return {};
    const auto* p = static_cast<const char*> (b.getData());
    Uid u;
    u.prefix = (juce::int32) integerFrom (juce::MemoryBlock (p, 4), false);
    u.major = (u32) integerFrom (juce::MemoryBlock (p + 4, 4), true);
    u.minor = (u32) integerFrom (juce::MemoryBlock (p + 8, 4), true);
    return u;
}

u32 File::ref (u32 object, const char* property) const
{
    auto* v = value (object, property);
    if (v == nullptr || v->size() != 4) return 0;
    const auto b = bento.read (*v, 4);
    return bento.resolve (*v, (u32) integerFrom (b, true));
}

std::vector<u32> File::refs (u32 object, const char* property) const
{
    std::vector<u32> out;
    auto* v = value (object, property);
    if (v == nullptr || v->size() < 2) return out;
    const auto b = bento.read (*v, 4u << 20);
    if (b.getSize() < 2) return out;                       // unreadable (a damaged offset) or too large
    const auto* p = static_cast<const char*> (b.getData());
    const auto count = (size_t) integerFrom (juce::MemoryBlock (p, 2), true);
    const auto n = juce::jmin (count, (b.getSize() - 2) / 4);
    out.reserve (n);
    for (size_t i = 0; i < n; ++i)
        out.push_back (bento.resolve (*v, (u32) integerFrom (juce::MemoryBlock (p + 2 + 4 * i, 4), true)));
    return out;
}

juce::String File::dataKind (u32 component) const
{
    const auto d = ref (component, "OMFI:CPNT:DataKind");
    return d != 0 ? string (d, "OMFI:DDEF:DataKindID") : juce::String();
}

juce::String File::effectId (u32 effect) const
{
    const auto d = ref (effect, "OMFI:EFFE:EffectKind");
    return d != 0 ? string (d, "OMFI:EDEF:EffectID") : juce::String();
}

//==============================================================================
u32 Builder::create (const char* cls)
{
    const auto id = out.newObject();
    setClass (id, cls);
    return id;
}

void Builder::setClass (u32 object, const char* cls)
{
    jassert (strlen (cls) == 4);
    set (object, "OMFI:OOBJ:ObjClass", "omfi:ClassID", cls, 4);
}

void Builder::set (u32 object, const char* property, const char* type, const void* data, size_t size, u32 referenceList)
{
    out.add (object, out.propertyName (property), out.typeName (type), data, size, referenceList);
}

void Builder::setInt32 (u32 o, const char* p, juce::int32 v, const char* type)
{
    std::vector<uint8_t> b;
    put (b, (juce::uint32) v, 4);
    set (o, p, type, b.data(), b.size());
}

void Builder::setInt16 (u32 o, const char* p, juce::int16 v, const char* type)
{
    std::vector<uint8_t> b;
    put (b, (juce::uint16) v, 2);
    set (o, p, type, b.data(), b.size());
}

void Builder::setBoolean (u32 o, const char* p, bool v)
{
    const uint8_t b = v ? 1 : 0;
    set (o, p, "omfi:Boolean", &b, 1);
}

void Builder::setString (u32 o, const char* p, const juce::String& s, const char* type)
{
    const auto utf = s.toStdString();
    set (o, p, type, utf.c_str(), utf.size() + 1);
}

juce::MemoryBlock Builder::rational (juce::int32 num, juce::int32 den)
{
    std::vector<uint8_t> b;
    put (b, (juce::uint32) num, 4);
    put (b, (juce::uint32) den, 4);
    return { b.data(), b.size() };
}

juce::MemoryBlock Builder::amplitude (double gain)
{
    const auto n = (juce::int64) std::llround (juce::jmax (0.0, gain) * 1000000.0);
    return rational ((juce::int32) juce::jmin ((juce::int64) INT_MAX, n), 1000000);
}

void Builder::setRational (u32 o, const char* p, juce::int32 num, juce::int32 den)
{
    const auto b = rational (num, den);
    set (o, p, "omfi:Rational", b.getData(), b.getSize());
}

void Builder::setUid (u32 o, const char* p, const Uid& u)
{
    std::vector<uint8_t> b;
    put (b, (juce::uint32) u.prefix, 4);
    put (b, u.major, 4);
    put (b, u.minor, 4);
    set (o, p, "omfi:UID", b.data(), b.size());
}

void Builder::setTimeStamp (u32 o, const char* p, juce::uint32 seconds)
{
    std::vector<uint8_t> b;
    put (b, seconds, 4);
    b.push_back (0);                                      // IsGMT: false, as the Toolkit writes it
    set (o, p, "omfi:TimeStamp", b.data(), b.size());
}

void Builder::setRef (u32 o, const char* p, u32 target)
{
    std::vector<uint8_t> b;
    put (b, target, 4);
    set (o, p, "omfi:ObjRef", b.data(), b.size(), out.referenceList ({ target }));
}

void Builder::setRefs (u32 o, const char* p, const std::vector<u32>& targets)
{
    std::vector<uint8_t> b;
    put (b, (juce::uint16) targets.size(), 2);
    for (auto t : targets) put (b, t, 4);
    set (o, p, "omfi:ObjRefArray", b.data(), b.size(), targets.empty() ? 0 : out.referenceList (targets));
}

u32 Builder::dataDef (const juce::String& kind)
{
    if (auto it = dataDefs.find (kind); it != dataDefs.end()) return it->second;
    const auto d = create ("DDEF");
    setString (d, "OMFI:DDEF:DataKindID", kind, "omfi:UniqueName");
    dataDefs[kind] = d;
    defs.push_back (d);
    return d;
}

u32 Builder::effectDef (const juce::String& effectId, const juce::String& name, const juce::String& description, int bypass)
{
    if (auto it = effectDefs.find (effectId); it != effectDefs.end()) return it->second;
    const auto d = create ("EDEF");
    setString (d, "OMFI:EDEF:EffectID", effectId, "omfi:UniqueName");
    setString (d, "OMFI:EDEF:EffectName", name);
    setString (d, "OMFI:EDEF:EffectDescription", description);
    setInt32 (d, "OMFI:EDEF:Bypass", bypass, "omfi:ArgIDType");
    setBoolean (d, "OMFI:EDEF:isTimeWarp", false);
    effectDefs[effectId] = d;
    defs.push_back (d);
    return d;
}
}

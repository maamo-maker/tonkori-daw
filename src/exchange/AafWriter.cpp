#include "AafWriter.h"

namespace tonkori::aafw
{
namespace
{
    // The root object (not part of the class model) and its two references
    const char* rootClassAuid = "b3b398a5-1c90-11d4-8053-080036210804";
    const aafmodel::ClassDef& rootClass()
    {
        static const aafmodel::ClassDef c { "Root", rootClassAuid, nullptr, true, {
            { "MetaDictionary", "0d010301-0101-0100-060e-2b3401010102", 0x0001, "05022700-0000-0000-060e-2b3401040101", false, false },
            { "Header",         "0d010301-0102-0100-060e-2b3401010102", 0x0002, "05022800-0000-0000-060e-2b3401040101", false, false } } };
        return c;
    }

    const std::vector<aafmodel::TypeDef>& rootTypes()
    {
        static const std::vector<aafmodel::TypeDef> v {
            { aafmodel::Kind::strongRef, "HeaderStrongRefence",           "05022800-0000-0000-060e-2b3401040101", 0, false, "0d010101-0101-2f00-060e-2b3402060101" },
            { aafmodel::Kind::strongRef, "MetaDictionaryStrongReference", "05022700-0000-0000-060e-2b3401040101", 0, false, "0d010101-0225-0000-060e-2b3402060101" } };
        return v;
    }

    juce::String key (const char* auid) { return juce::String (auid).toLowerCase(); }

    juce::String squeeze (const juce::String& name, int size)
    {
        if (name.length() <= size) return name;
        const int half = size / 2;
        juce::String out;
        for (int i = 0; i < size; ++i)
        {
            if (i < half) out << name[i];
            else if (i == half) out << '-';
            else out << name[name.length() - (size - i)];
        }
        return out;
    }

    /** Storage and stream names: "<name>-<pid hex>", squeezed to fit. */
    juce::String mangle (const juce::String& name, uint16_t pid, int size)
    {
        const auto p = juce::String::toHexString ((int) pid);
        return squeeze (name, size - p.length() - 2) + "-" + p;
    }

    // MetaDictionary pids
    constexpr uint16_t pidName = 0x0006, pidAuid = 0x0005, pidType = 0x000B, pidOptional = 0x000C, pidLocal = 0x000D,
                       pidUnique = 0x000E, pidParent = 0x0008, pidProperties = 0x0009, pidConcrete = 0x000A,
                       pidClassDefs = 0x0003, pidTypeDefs = 0x0004;

    // Each pid the model leaves free gets a local one, from 0xFFFF down (as pyaaf2 does).
    std::map<const aafmodel::PropDef*, uint16_t>& dynamicPids()
    {
        static std::map<const aafmodel::PropDef*, uint16_t> m;
        if (m.empty())
        {
            uint16_t next = 0xFFFF;
            for (auto& c : aafmodel::classes())
                for (auto& p : c.props)
                    if (p.pid == 0) m[&p] = next--;
        }
        return m;
    }

    uint16_t standardPidOf (const aafmodel::PropDef& p)
    {
        if (p.pid != 0) return p.pid;
        auto& m = dynamicPids();
        auto it = m.find (&p);
        return it != m.end() ? it->second : 0;
    }
}

uint16_t File::pidOf (const aafmodel::PropDef& p) const
{
    auto it = extPid.find (&p);
    return it != extPid.end() ? it->second : standardPidOf (p);
}

const char* File::keep (const juce::String& s)
{
    extText.push_back (s.toStdString());
    return extText.back().c_str();
}

void File::addExtensionProperty (const juce::String& className, const juce::String& name, const juce::String& auid, const juce::String& type)
{
    auto* c = findClass (className);
    if (c == nullptr) throw std::runtime_error (("AAF: no class " + className).toStdString());
    if (pidOfPropertyAuid (auid) != 0) return;                    // already there
    extProps.push_back ({ keep (name), keep (auid.toLowerCase()), 0, keep (type.toLowerCase()), true, false });
    const auto* p = &extProps.back();
    extPid[p] = nextExtPid--;
    extByClass[key (c->auid)].push_back (p);
    pidByPropAuid[key (p->auid)] = extPid[p];
}

void File::addExtensionType (aafmodel::TypeDef t)
{
    if (findType (t.auid) != nullptr) return;
    t.name = keep (t.name);
    t.auid = keep (juce::String (t.auid).toLowerCase());
    for (auto& m : t.members) { m.first = keep (m.first); m.second = keep (juce::String (m.second).toLowerCase()); }
    extTypes.push_back (std::move (t));
    typesByAuid[key (extTypes.back().auid)] = &extTypes.back();
}

//==============================================================================
File::File()
{
    for (auto& c : aafmodel::classes())
    {
        classesByName[c.name] = &c;
        classesByAuid[key (c.auid)] = &c;
        for (auto& p : c.props) pidByPropAuid[key (p.auid)] = pidOf (p);
    }
    classesByName["Root"] = &rootClass();
    classesByAuid[key (rootClassAuid)] = &rootClass();
    for (auto& p : rootClass().props) pidByPropAuid[key (p.auid)] = p.pid;
    for (auto& t : aafmodel::types()) typesByAuid[key (t.auid)] = &t;
    for (auto& t : rootTypes()) typesByAuid[key (t.auid)] = &t;

    // extensions take local pids below the standard model's
    nextExtPid = 0xFFFF;
    for (auto& [p, pid] : dynamicPids()) nextExtPid = juce::jmin (nextExtPid, (uint16_t) (pid - 1));
}

const aafmodel::ClassDef* File::findClass (const juce::String& name) const
{
    auto it = classesByName.find (name);
    return it != classesByName.end() ? it->second : nullptr;
}

const aafmodel::TypeDef* File::findType (const juce::String& auid) const
{
    auto it = typesByAuid.find (auid.toLowerCase());
    return it != typesByAuid.end() ? it->second : nullptr;
}

const aafmodel::PropDef* File::findProp (const aafmodel::ClassDef& cls, const juce::String& name) const
{
    for (auto* c = &cls; c != nullptr; )
    {
        for (auto& p : c->props) if (name == p.name) return &p;
        if (auto it = extByClass.find (key (c->auid)); it != extByClass.end())
            for (auto* p : it->second) if (name == p->name) return p;
        if (c->parent == nullptr) break;
        auto it = classesByAuid.find (key (c->parent));
        c = it != classesByAuid.end() ? it->second : nullptr;
    }
    return nullptr;
}

uint16_t File::pidOfPropertyAuid (const juce::String& auid) const
{
    auto it = pidByPropAuid.find (auid.toLowerCase());
    return it != pidByPropAuid.end() ? it->second : 0;
}

Ptr File::create (const juce::String& className)
{
    auto* c = findClass (className);
    if (c == nullptr) throw std::runtime_error (("AAF: no class " + className).toStdString());
    auto o = std::make_shared<Object>();
    o->classId = Auid::parse (c->auid);
    classOf[o.get()] = c;
    return o;
}

const aafmodel::PropDef& File::need (Object& o, const juce::String& propName) const
{
    auto it = classOf.find (&o);
    const aafmodel::PropDef* p = it != classOf.end() ? findProp (*it->second, propName) : nullptr;
    if (p == nullptr)
        throw std::runtime_error (("AAF: " + juce::String (it != classOf.end() ? it->second->name : "?") + " has no property " + propName).toStdString());
    return *p;
}

void File::set (Object& o, const juce::String& propName, juce::MemoryBlock data)
{
    const auto& d = need (o, propName);
    auto& p = o.prop (pidOf (d));
    p.form = sfData;
    p.name = propName;
    p.data = std::move (data);
}

void File::setStrong (Object& o, const juce::String& propName, Ptr child)
{
    const auto& d = need (o, propName);
    auto& p = o.prop (pidOf (d));
    p.form = sfStrong;
    p.name = propName;
    p.objects = { std::move (child) };
}

void File::append (Object& o, const juce::String& propName, Ptr child)
{
    const auto& d = need (o, propName);
    auto& p = o.prop (pidOf (d));
    p.form = sfStrongVector;
    p.name = propName;
    p.objects.push_back (std::move (child));
}

std::pair<uint16_t, uint8_t> File::uniqueKeyOf (const juce::String& classAuid) const
{
    auto it = classesByAuid.find (classAuid.toLowerCase());
    for (auto* c = it != classesByAuid.end() ? it->second : nullptr; c != nullptr; )
    {
        for (auto& p : c->props)
            if (p.unique)
                return { pidOf (p), (uint8_t) (juce::String (p.type).startsWithIgnoreCase ("01030200") ? 32 : 16) };   // MobIDType is 32 bytes
        if (c->parent == nullptr) break;
        auto pit = classesByAuid.find (key (c->parent));
        c = pit != classesByAuid.end() ? pit->second : nullptr;
    }
    return { 0, 0 };
}

void File::declareSet (Object& o, const juce::String& propName)
{
    const auto& d = need (o, propName);
    auto& p = o.prop (pidOf (d));
    if (p.form == sfStrongSet) return;
    p.form = sfStrongSet;
    p.name = propName;
    const auto* setType = findType (d.type);
    const auto* refType = setType != nullptr && setType->element != nullptr ? findType (setType->element) : nullptr;
    if (refType == nullptr || refType->element == nullptr) throw std::runtime_error (("AAF: " + propName + " is not a set of objects").toStdString());
    const auto [kp, ks] = uniqueKeyOf (refType->element);
    p.keyPid = kp;
    p.keySize = ks;
}

void File::addToSet (Object& o, const juce::String& propName, Ptr child, juce::MemoryBlock keyBytes)
{
    declareSet (o, propName);
    auto& p = o.prop (pidOf (need (o, propName)));
    p.objects.push_back (std::move (child));
    p.keys.push_back (std::move (keyBytes));
}

std::vector<uint16_t> File::pathOf (const aafmodel::TypeDef& weakRefType) const
{
    std::vector<uint16_t> path;
    for (auto* a : weakRefType.targetPath) path.push_back (pidOfPropertyAuid (a));
    return path;
}

uint16_t File::weakPathIndex (const std::vector<uint16_t>& path)
{
    for (size_t i = 0; i < weakPaths.size(); ++i) if (weakPaths[i] == path) return (uint16_t) i;
    weakPaths.push_back (path);
    return (uint16_t) (weakPaths.size() - 1);
}

void File::setWeak (Object& o, const juce::String& propName, juce::MemoryBlock keyBytes)
{
    const auto& d = need (o, propName);
    const auto* t = findType (d.type);
    if (t == nullptr || t->kind != aafmodel::Kind::weakRef) throw std::runtime_error (("AAF: " + propName + " is not a weak reference").toStdString());
    const auto [kp, ks] = uniqueKeyOf (t->element);
    juce::MemoryOutputStream m;
    m.writeShort ((short) weakPathIndex (pathOf (*t)));
    m.writeShort ((short) kp);
    m.writeByte ((char) ks);
    m.write (keyBytes.getData(), keyBytes.getSize());
    auto& p = o.prop (pidOf (d));
    p.form = sfWeak;
    p.name = propName;
    p.data = m.getMemoryBlock();
}

void File::setStream (Object& o, const juce::String& propName, const juce::File& f, juce::int64 offset, juce::int64 size)
{
    const auto& d = need (o, propName);
    auto& p = o.prop (pidOf (d));
    p.form = sfDataStream;
    p.name = propName;
    p.streamFile = f;
    p.streamOffset = offset;
    p.streamSize = size;
}

//==============================================================================
Ptr File::buildMetaDictionary()
{
    auto md = std::make_shared<Object>();
    md->classId = Auid::parse ("0d010101-0225-0000-060e-2b3402060101");

    auto raw = [] (Object& o, uint16_t pid, const juce::String& name, juce::MemoryBlock data)
    {
        auto& p = o.prop (pid);
        p.form = sfData;
        p.name = name;
        p.data = std::move (data);
    };
    auto weak = [this] (Object& o, uint16_t pid, const juce::String& name, std::vector<uint16_t> path, const char* target)
    {
        juce::MemoryOutputStream m;
        m.writeShort ((short) weakPathIndex (path));
        m.writeShort ((short) pidAuid);
        m.writeByte (16);
        const auto a = Auid::parse (target);
        m.write (a.b.data(), 16);
        auto& p = o.prop (pid);
        p.form = sfWeak;
        p.name = name;
        p.data = m.getMemoryBlock();
    };
    const std::vector<uint16_t> classPath { 0x0001, pidClassDefs }, typePath { 0x0001, pidTypeDefs };

    auto& classSet = md->prop (pidClassDefs);
    classSet.form = sfStrongSet;
    classSet.name = "ClassDefinitions";
    classSet.keyPid = pidAuid;
    classSet.keySize = 16;

    for (auto& c : aafmodel::classes())
    {
        auto cd = std::make_shared<Object>();
        cd->classId = Auid::parse ("0d010101-0201-0000-060e-2b3402060101");
        raw (*cd, pidName, "Name", enc::utf16 (c.name));
        raw (*cd, pidAuid, "Identification", enc::auid (Auid::parse (c.auid)));
        raw (*cd, pidConcrete, "IsConcrete", enc::boolean (c.concrete));
        weak (*cd, pidParent, "ParentClass", classPath, c.parent != nullptr ? c.parent : c.auid);

        auto& props = cd->prop (pidProperties);
        props.form = sfStrongSet;
        props.name = "Properties";
        props.keyPid = pidAuid;
        props.keySize = 16;
        std::vector<const aafmodel::PropDef*> classProps;
        for (auto& p : c.props) classProps.push_back (&p);
        if (auto it = extByClass.find (key (c.auid)); it != extByClass.end())
            for (auto* p : it->second) classProps.push_back (p);
        for (auto* pp : classProps)
        {
            const auto& p = *pp;
            auto pd = std::make_shared<Object>();
            pd->classId = Auid::parse ("0d010101-0202-0000-060e-2b3402060101");
            raw (*pd, pidName, "Name", enc::utf16 (p.name));
            raw (*pd, pidOptional, "IsOptional", enc::boolean (p.optional));
            raw (*pd, pidUnique, "IsUniqueIdentifier", enc::boolean (p.unique));
            raw (*pd, pidLocal, "LocalIdentification", enc::u16 (pidOf (p)));
            raw (*pd, pidAuid, "Identification", enc::auid (Auid::parse (p.auid)));
            raw (*pd, pidType, "Type", enc::auid (Auid::parse (p.type)));
            props.objects.push_back (pd);
            props.keys.push_back (enc::auid (Auid::parse (p.auid)));
        }
        classSet.objects.push_back (cd);
        classSet.keys.push_back (enc::auid (Auid::parse (c.auid)));
    }

    auto& typeSet = md->prop (pidTypeDefs);
    typeSet.form = sfStrongSet;
    typeSet.name = "TypeDefinitions";
    typeSet.keyPid = pidAuid;
    typeSet.keySize = 16;

    std::vector<const aafmodel::TypeDef*> all;
    for (auto& t : aafmodel::types()) all.push_back (&t);
    for (auto& t : rootTypes()) all.push_back (&t);
    for (auto& t : extTypes) all.push_back (&t);

    for (auto* t : all)
    {
        using K = aafmodel::Kind;
        const char* cls = nullptr;
        switch (t->kind)
        {
            case K::integer:     cls = "0d010101-0204-0000-060e-2b3402060101"; break;
            case K::strongRef:   cls = "0d010101-0205-0000-060e-2b3402060101"; break;
            case K::weakRef:     cls = "0d010101-0206-0000-060e-2b3402060101"; break;
            case K::enumeration: cls = "0d010101-0207-0000-060e-2b3402060101"; break;
            case K::fixedArray:  cls = "0d010101-0208-0000-060e-2b3402060101"; break;
            case K::varArray:    cls = "0d010101-0209-0000-060e-2b3402060101"; break;
            case K::set:         cls = "0d010101-020a-0000-060e-2b3402060101"; break;
            case K::string:      cls = "0d010101-020b-0000-060e-2b3402060101"; break;
            case K::stream:      cls = "0d010101-020c-0000-060e-2b3402060101"; break;
            case K::record:      cls = "0d010101-020d-0000-060e-2b3402060101"; break;
            case K::rename:      cls = "0d010101-020e-0000-060e-2b3402060101"; break;
            case K::extEnum:     cls = "0d010101-0220-0000-060e-2b3402060101"; break;
            case K::indirect:    cls = "0d010101-0221-0000-060e-2b3402060101"; break;
            case K::opaque:      cls = "0d010101-0222-0000-060e-2b3402060101"; break;
            case K::character:   cls = "0d010101-0223-0000-060e-2b3402060101"; break;
            // an 8-bit character: written as the standard unsigned 8-bit integer definition, since
            // readers (LibAAF, the Avid SDK) don't know pyaaf2's TypeDefinitionGenericCharacter class
            case K::genericCharacter: cls = "0d010101-0204-0000-060e-2b3402060101"; break;
        }

        auto td = std::make_shared<Object>();
        td->classId = Auid::parse (cls);
        raw (*td, pidName, "Name", enc::utf16 (t->name));
        raw (*td, pidAuid, "Identification", enc::auid (Auid::parse (t->auid)));

        switch (t->kind)
        {
            case K::integer:
                raw (*td, 0x000F, "Size", enc::u8 (t->size));
                raw (*td, 0x0010, "IsSigned", enc::boolean (t->isSigned));
                break;
            case K::genericCharacter:
                raw (*td, 0x000F, "Size", enc::u8 (t->size));
                raw (*td, 0x0010, "IsSigned", enc::boolean (false));
                break;
            case K::strongRef:
                weak (*td, 0x0011, "ReferencedType", classPath, t->element);
                break;
            case K::weakRef:
            {
                weak (*td, 0x0012, "ReferencedType", classPath, t->element);
                std::vector<Auid> path;
                for (auto* a : t->targetPath) path.push_back (Auid::parse (a));
                raw (*td, 0x0013, "TargetSet", enc::auidArray (path));
                break;
            }
            case K::enumeration:
            {
                weak (*td, 0x0014, "ElementType", typePath, t->element);
                juce::StringArray names;
                std::vector<juce::int64> values;
                for (auto& [v, n] : t->enumValues) { names.add (n); values.push_back (v); }
                raw (*td, 0x0015, "ElementNames", enc::utf16Array (names));
                raw (*td, 0x0016, "ElementValues", enc::i64Array (values));
                break;
            }
            case K::fixedArray:
                weak (*td, 0x0017, "ElementType", typePath, t->element);
                raw (*td, 0x0018, "ElementCount", enc::u32 ((juce::uint32) t->count));
                break;
            case K::varArray:  weak (*td, 0x0019, "ElementType", typePath, t->element); break;
            case K::set:       weak (*td, 0x001A, "ElementType", typePath, t->element); break;
            case K::string:    weak (*td, 0x001B, "ElementType", typePath, t->element); break;
            case K::rename:    weak (*td, 0x001E, "RenamedType", typePath, t->element); break;
            case K::record:
            {
                juce::StringArray names;
                auto& mt = td->prop (0x001C);
                mt.form = sfWeakVector;
                mt.name = "MemberTypes";
                mt.weakIndex = weakPathIndex (typePath);
                mt.keyPid = pidAuid;
                mt.keySize = 16;
                for (auto& [n, ty] : t->members) { names.add (n); mt.keys.push_back (enc::auid (Auid::parse (ty))); }
                raw (*td, 0x001D, "MemberNames", enc::utf16Array (names));
                break;
            }
            case K::extEnum:
            {
                juce::StringArray names;
                std::vector<Auid> values;
                for (auto& [a, n] : t->extValues) { names.add (n); values.push_back (Auid::parse (a)); }
                raw (*td, 0x001F, "ElementNames", enc::utf16Array (names));
                raw (*td, 0x0020, "ElementValues", enc::auidArray (values));
                break;
            }
            case K::stream: case K::indirect: case K::opaque: case K::character:
                break;
        }
        typeSet.objects.push_back (td);
        typeSet.keys.push_back (enc::auid (Auid::parse (t->auid)));
    }
    return md;
}

//==============================================================================
void File::writeObject (cfb::Writer& w, int dir, const Object& o)
{
    w.setClsid (dir, o.classId.clsid());

    juce::MemoryOutputStream entries, values;
    for (auto& p : o.props)
    {
        juce::MemoryBlock data;
        switch (p.form)
        {
            case sfData: case sfWeak:
                data = p.data;
                break;

            case sfStrong:
            {
                const auto name = mangle (p.name, p.pid, 32);
                data = enc::utf16 (name);
                if (! p.objects.empty() && p.objects[0] != nullptr)
                    writeObject (w, w.addStorage (dir, name), *p.objects[0]);
                break;
            }

            case sfStrongVector: case sfStrongSet:
            {
                const auto name = mangle (p.name, p.pid, 32 - 10);
                data = enc::utf16 (name);
                juce::MemoryOutputStream index;
                const auto n = (juce::uint32) p.objects.size();
                index.writeInt ((int) n);
                index.writeInt ((int) n);                    // next free key
                index.writeInt ((int) 0xFFFFFFFF);           // last free key
                if (p.form == sfStrongSet)
                {
                    index.writeShort ((short) p.keyPid);
                    index.writeByte ((char) p.keySize);
                }
                for (juce::uint32 i = 0; i < n; ++i)
                {
                    index.writeInt ((int) i);
                    if (p.form == sfStrongSet)
                    {
                        index.writeInt (1);                   // reference count
                        index.write (p.keys[i].getData(), p.keys[i].getSize());
                    }
                    writeObject (w, w.addStorage (dir, name + "{" + juce::String::toHexString ((int) i) + "}"), *p.objects[i]);
                }
                w.addStream (dir, name + " index", index.getMemoryBlock());
                break;
            }

            case sfWeakVector:
            {
                const auto name = mangle (p.name, p.pid, 32);
                data = enc::utf16 (name);
                juce::MemoryOutputStream index;
                index.writeInt ((int) p.keys.size());
                index.writeShort ((short) p.weakIndex);
                index.writeShort ((short) p.keyPid);
                index.writeByte ((char) p.keySize);
                for (auto& k : p.keys) index.write (k.getData(), k.getSize());
                w.addStream (dir, name + " index", index.getMemoryBlock());
                break;
            }

            case sfDataStream:
            {
                const auto name = mangle (p.name, p.pid, 32);
                juce::MemoryOutputStream m;
                m.writeByte (0x55);
                const auto u = enc::utf16 (name);
                m.write (u.getData(), u.getSize());
                data = m.getMemoryBlock();
                if (p.streamFile != juce::File()) w.addStreamFromFile (dir, name, p.streamFile, p.streamOffset, p.streamSize);
                else w.addStream (dir, name, p.streamData);
                break;
            }

            default: break;
        }
        entries.writeShort ((short) p.pid);
        entries.writeShort ((short) p.form);
        entries.writeShort ((short) data.getSize());
        values.write (data.getData(), data.getSize());
    }

    juce::MemoryOutputStream s;
    s.writeByte (0x4c);                      // little-endian
    s.writeByte (32);                        // property format version
    s.writeShort ((short) o.props.size());
    s.write (entries.getData(), entries.getDataSize());
    s.write (values.getData(), values.getDataSize());
    w.addStream (dir, "properties", s.getMemoryBlock());
}

bool File::write (const juce::File& dest, juce::String& error)
{
    if (header == nullptr) { error = "no header"; return false; }
    try
    {
        auto metadict = buildMetaDictionary();

        Object root;
        root.classId = Auid::parse (rootClassAuid);
        auto& m = root.prop (0x0001);
        m.form = sfStrong; m.name = "MetaDictionary"; m.objects = { metadict };
        auto& h = root.prop (0x0002);
        h.form = sfStrong; h.name = "Header"; h.objects = { header };

        cfb::Writer w;
        writeObject (w, cfb::Writer::rootIndex, root);

        // the weak reference paths (collected while building, all before this point)
        juce::MemoryOutputStream refs;
        juce::uint32 pidCount = 0;
        for (auto& p : weakPaths) pidCount += (juce::uint32) p.size() + 1;
        refs.writeByte (0x4c);
        refs.writeShort ((short) weakPaths.size());
        refs.writeInt ((int) pidCount);
        for (auto& p : weakPaths)
        {
            for (auto pid : p) refs.writeShort ((short) pid);
            refs.writeShort (0);
        }
        w.addStream (cfb::Writer::rootIndex, "referenced properties", refs.getMemoryBlock());

        const auto tmp = dest.getSiblingFile (dest.getFileName() + ".part");
        tmp.deleteFile();
        {
            juce::FileOutputStream out (tmp);
            if (! out.openedOk()) { error = "can't write " + tmp.getFullPathName(); return false; }
            if (! w.write (out, Auid::parse ("0d010201-0200-0000-060e-2b3403020101").clsid()))
            {
                error = "writing failed (disk full?)";
                return false;
            }
            out.flush();
            if (out.getStatus().failed()) { error = out.getStatus().getErrorMessage(); return false; }
        }
        dest.deleteFile();
        if (! tmp.moveFileTo (dest)) { error = "couldn't move the file into place"; return false; }
        return true;
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return false;
    }
}
}

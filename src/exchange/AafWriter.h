#pragma once

#include <JuceHeader.h>
#include <array>
#include <deque>
#include <map>
#include "Cfb.h"

/*  AAF writer: objects and properties stored the way AAF files store them (one storage per object,
    a "properties" stream, index streams for vectors and sets, a table of weak-reference paths),
    in a Compound File Binary container with 4096-byte sectors. The class model written into the
    file's MetaDictionary is the standard AAF model, from AafModel.inc.

    The layout follows pyaaf2 (MIT), whose files Media Composer, Pro Tools and Resolve import. */

namespace tonkori::aafmodel
{
    enum class Kind { integer, enumeration, record, fixedArray, varArray, rename, string, stream, opaque, extEnum,
                      character, genericCharacter, indirect, set, strongRef, weakRef };

    struct PropDef { const char* name; const char* auid; uint16_t pid; const char* type; bool optional; bool unique; };

    struct ClassDef
    {
        const char* name;
        const char* auid;
        const char* parent;
        bool concrete;
        std::vector<PropDef> props;
    };

    struct TypeDef
    {
        Kind kind;
        const char* name;
        const char* auid;
        int size = 0;
        bool isSigned = false;
        const char* element = nullptr;
        int count = 0;
        std::vector<std::pair<juce::int64, const char*>> enumValues;
        std::vector<std::pair<const char*, const char*>> members;
        std::vector<std::pair<const char*, const char*>> extValues;
        std::vector<const char*> targetPath;
    };
}

#include "AafModel.inc"

namespace tonkori::aafw
{
    //==============================================================================
    struct Auid
    {
        std::array<uint8_t, 16> b {};

        /** "0d010101-0101-0100-060e-2b3402060101" -> bytes as stored (GUID little-endian layout). */
        static Auid parse (juce::StringRef text)
        {
            Auid a;
            auto hex = juce::String (text).removeCharacters ("-{}").toLowerCase();
            if (hex.length() != 32) return a;
            auto byteAt = [&hex] (int i) { return (uint8_t) hex.substring (i * 2, i * 2 + 2).getHexValue32(); };
            uint8_t raw[16];
            for (int i = 0; i < 16; ++i) raw[i] = byteAt (i);
            const int order[16] { 3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15 };
            for (int i = 0; i < 16; ++i) a.b[(size_t) i] = raw[order[i]];
            return a;
        }

        static Auid random()
        {
            Auid a;
            juce::Random r;
            r.setSeedRandomly();
            for (auto& x : a.b) x = (uint8_t) r.nextInt (256);
            a.b[7] = (uint8_t) ((a.b[7] & 0x0F) | 0x40);           // version 4 (Data3 high nibble, stored little-endian)
            a.b[8] = (uint8_t) ((a.b[8] & 0x3F) | 0x80);           // RFC 4122 variant
            return a;
        }

        bool operator== (const Auid& o) const { return b == o.b; }
        bool operator< (const Auid& o) const { return b < o.b; }
        cfb::Clsid clsid() const { return b; }
    };

    struct MobId
    {
        std::array<uint8_t, 32> b {};

        static MobId make()
        {
            MobId m;
            const uint8_t label[12] { 0x06, 0x0a, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x05, 0x01, 0x01, 0x0f, 0x20 };
            std::copy (label, label + 12, m.b.begin());
            m.b[12] = 0x13;                                           // basic UMID
            const auto material = Auid::random();
            std::copy (material.b.begin(), material.b.end(), m.b.begin() + 16);
            return m;
        }

        bool operator== (const MobId& o) const { return b == o.b; }
    };

    //==============================================================================
    // Stored forms
    enum : uint16_t
    {
        sfData = 0x82, sfDataStream = 0x42, sfStrong = 0x22, sfStrongVector = 0x32, sfStrongSet = 0x3A,
        sfWeak = 0x02, sfWeakVector = 0x12, sfWeakSet = 0x1A
    };

    /** Value encoders (little-endian, as stored). */
    namespace enc
    {
        inline juce::MemoryBlock bytes (const void* d, size_t n) { return juce::MemoryBlock (d, n); }
        inline juce::MemoryBlock u8 (int v)       { uint8_t x = (uint8_t) v; return bytes (&x, 1); }
        inline juce::MemoryBlock boolean (bool v) { return u8 (v ? 1 : 0); }
        inline juce::MemoryBlock u16 (int v)      { juce::MemoryOutputStream m; m.writeShort ((short) v); return m.getMemoryBlock(); }
        inline juce::MemoryBlock i16 (int v)      { return u16 (v); }
        inline juce::MemoryBlock u32 (juce::uint32 v) { juce::MemoryOutputStream m; m.writeInt ((int) v); return m.getMemoryBlock(); }
        inline juce::MemoryBlock i32 (int v)      { return u32 ((juce::uint32) v); }
        inline juce::MemoryBlock i64 (juce::int64 v) { juce::MemoryOutputStream m; m.writeInt64 (v); return m.getMemoryBlock(); }
        inline juce::MemoryBlock rational (int num, int den) { juce::MemoryOutputStream m; m.writeInt (num); m.writeInt (den); return m.getMemoryBlock(); }
        inline juce::MemoryBlock auid (const Auid& a) { return bytes (a.b.data(), 16); }
        inline juce::MemoryBlock mobId (const MobId& m) { return bytes (m.b.data(), 32); }

        inline juce::MemoryBlock utf16 (const juce::String& s)
        {
            juce::MemoryOutputStream m;
            for (auto p = s.toUTF16(); ! p.isEmpty(); ++p)
            {
                const auto c = (juce::uint32) *p;
                if (c < 0x10000) m.writeShort ((short) c);
                else { const auto v = c - 0x10000; m.writeShort ((short) (0xD800 + (v >> 10))); m.writeShort ((short) (0xDC00 + (v & 0x3FF))); }
            }
            m.writeShort (0);
            return m.getMemoryBlock();
        }

        inline juce::MemoryBlock utf16Array (const juce::StringArray& a)
        {
            juce::MemoryBlock out;
            for (auto& s : a) out.append (utf16 (s).getData(), utf16 (s).getSize());
            return out;
        }

        inline juce::MemoryBlock i64Array (const std::vector<juce::int64>& v)
        {
            juce::MemoryOutputStream m;
            for (auto x : v) m.writeInt64 (x);
            return m.getMemoryBlock();
        }

        inline juce::MemoryBlock auidArray (const std::vector<Auid>& v)
        {
            juce::MemoryBlock out;
            for (auto& a : v) out.append (a.b.data(), 16);
            return out;
        }

        /** Timestamp record: date (Int16 year, UInt8 month, UInt8 day), time (hour, minute, second, fraction). */
        inline juce::MemoryBlock timestamp (juce::Time t)
        {
            juce::MemoryOutputStream m;
            m.writeShort ((short) t.getYear());
            m.writeByte ((char) (t.getMonth() + 1));
            m.writeByte ((char) t.getDayOfMonth());
            m.writeByte ((char) t.getHours());
            m.writeByte ((char) t.getMinutes());
            m.writeByte ((char) t.getSeconds());
            m.writeByte ((char) (t.getMilliseconds() / 10));
            return m.getMemoryBlock();
        }

        /** Indirect value: byte order, the value's type, the value. */
        inline juce::MemoryBlock indirect (const Auid& type, const juce::MemoryBlock& value)
        {
            juce::MemoryOutputStream m;
            m.writeByte (0x4c);
            m.write (type.b.data(), 16);
            m.write (value.getData(), value.getSize());
            return m.getMemoryBlock();
        }
    }

    //==============================================================================
    struct Object;
    using Ptr = std::shared_ptr<Object>;

    struct Property
    {
        uint16_t pid = 0;
        uint16_t form = sfData;
        juce::String name;                    // for storage names
        juce::MemoryBlock data;               // sfData; weak reference value
        std::vector<Ptr> objects;             // strong reference(s)
        std::vector<juce::MemoryBlock> keys;  // strong set: each object's unique key; weak vector: keys
        uint16_t keyPid = 0;
        uint8_t keySize = 0;
        uint16_t weakIndex = 0;               // weak vector: path index
        juce::File streamFile;                // data stream from a file
        juce::int64 streamOffset = 0, streamSize = 0;
        juce::MemoryBlock streamData;
    };

    struct Object
    {
        Auid classId;
        std::vector<Property> props;

        Property& prop (uint16_t pid)
        {
            for (auto& p : props) if (p.pid == pid) return p;
            props.emplace_back();
            props.back().pid = pid;
            return props.back();
        }
    };

    //==============================================================================
    /** The model, the weak-reference path table, and writing. */
    class File
    {
    public:
        File();

        //------------------------------------------------------------------------------
        // Objects by class name and properties by name, checked against the model.
        Ptr create (const juce::String& className);

        void set (Object&, const juce::String& propName, juce::MemoryBlock data);
        void setStrong (Object&, const juce::String& propName, Ptr child);
        void append (Object&, const juce::String& propName, Ptr child);
        /** An empty strong reference set (written even with no objects, as some readers expect). */
        void declareSet (Object&, const juce::String& propName);
        /** Strong reference set: key is the child's unique property value (a MobID, an AUID). */
        void addToSet (Object&, const juce::String& propName, Ptr child, juce::MemoryBlock key);
        /** Weak reference to the object whose unique key is 'key' (a definition's AUID, a mob's ID). */
        void setWeak (Object&, const juce::String& propName, juce::MemoryBlock key);
        void setStream (Object&, const juce::String& propName, const juce::File& f, juce::int64 offset, juce::int64 size);

        /** A property the standard model doesn't have (an application's extension, e.g. Avid's
            ComponentAttributeList), added to a class and written into the file's MetaDictionary. */
        void addExtensionProperty (const juce::String& className, const juce::String& name, const juce::String& auid, const juce::String& type);
        /** A type the standard model doesn't have (e.g. Avid's RGBColor record). */
        void addExtensionType (aafmodel::TypeDef);

        /** The root of the object tree (Header and MetaDictionary are attached on write). */
        Ptr header;

        /** Writes everything: the root, the MetaDictionary, the header tree, the weak-reference table. */
        bool write (const juce::File& dest, juce::String& error);

        //------------------------------------------------------------------------------
        const aafmodel::ClassDef* findClass (const juce::String& name) const;
        const aafmodel::TypeDef* findType (const juce::String& auid) const;
        const aafmodel::PropDef* findProp (const aafmodel::ClassDef&, const juce::String& name) const;
        uint16_t pidOfPropertyAuid (const juce::String& auid) const;

    private:
        std::map<juce::String, const aafmodel::ClassDef*> classesByName, classesByAuid;
        std::deque<std::string> extText;
        std::deque<aafmodel::PropDef> extProps;
        std::deque<aafmodel::TypeDef> extTypes;
        std::map<juce::String, std::vector<const aafmodel::PropDef*>> extByClass;   // class AUID -> its extensions
        std::map<const aafmodel::PropDef*, uint16_t> extPid;
        uint16_t nextExtPid = 0;
        const char* keep (const juce::String&);
        uint16_t pidOf (const aafmodel::PropDef&) const;
        std::map<juce::String, const aafmodel::TypeDef*> typesByAuid;
        std::map<juce::String, uint16_t> pidByPropAuid;
        std::vector<std::vector<uint16_t>> weakPaths;
        std::map<Object*, const aafmodel::ClassDef*> classOf;

        const aafmodel::PropDef& need (Object&, const juce::String& propName) const;
        uint16_t weakPathIndex (const std::vector<uint16_t>& path);
        std::vector<uint16_t> pathOf (const aafmodel::TypeDef& weakRefType) const;
        std::pair<uint16_t, uint8_t> uniqueKeyOf (const juce::String& classAuid) const;

        Ptr buildMetaDictionary();
        void writeObject (cfb::Writer&, int dir, const Object&);
    };
}

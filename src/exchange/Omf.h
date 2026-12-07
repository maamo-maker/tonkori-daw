#pragma once

#include "Bento.h"

/*  OMF Interchange 2.x objects on top of Bento: properties are found by their names
    ("OMFI:MOBJ:Slots") and read with the header's byte order ('II' or 'MM'); object references
    go through their reference lists. The builder writes the types the OMF Toolkit 2.1 writes. */

namespace tonkori::omf
{
    using u32 = bento::u32;

    struct Uid
    {
        juce::int32 prefix = 0;
        u32 major = 0, minor = 0;
        bool isNull() const { return prefix == 0 && major == 0 && minor == 0; }
        bool operator< (const Uid& o) const { return std::tie (prefix, major, minor) < std::tie (o.prefix, o.major, o.minor); }
        bool operator== (const Uid& o) const { return prefix == o.prefix && major == o.major && minor == o.minor; }
        juce::String toString() const;
        static Uid make();            // unique: this export's time, then a counter from a random start
    };

    struct Rational
    {
        juce::int64 num = 0, den = 1;
        double value (double fallback = 0) const { return den != 0 ? (double) num / (double) den : fallback; }
    };

    //==============================================================================
    class File
    {
    public:
        bool open (const juce::File&);
        const juce::String& getError() const   { return error; }

        int version() const                    { return major; }      // 2 (1: OMF 1.0, not read)
        const bento::Reader& container() const { return bento; }
        u32 header() const                     { return head; }

        /** "CMOB", "SCLP"... (OMFI:OOBJ:ObjClass) */
        juce::String classOf (u32 object) const;
        const bento::Value* value (u32 object, const char* property) const;
        bool has (u32 object, const char* property) const { return value (object, property) != nullptr; }

        juce::int64 integer (u32 object, const char* property, juce::int64 fallback = 0) const;
        Rational rational (u32 object, const char* property) const;
        juce::String string (u32 object, const char* property) const;
        Uid uid (u32 object, const char* property) const;
        u32 ref (u32 object, const char* property) const;
        std::vector<u32> refs (u32 object, const char* property) const;
        juce::MemoryBlock data (u32 object, const char* property, bento::u64 limit = 16u << 20) const;

        /** A component's data kind ("omfi:data:Sound"), an effect's ID ("omfi:effect:MonoAudioGain"). */
        juce::String dataKind (u32 component) const;
        juce::String effectId (u32 effect) const;

        bool bigEndianData() const             { return bigEndian; }
        juce::int64 integerFrom (const juce::MemoryBlock&, bool isUnsigned) const;

    private:
        bento::Reader bento;
        juce::String error;
        int major = 0;
        u32 head = bento::std_id::toc;
        bool bigEndian = false;
        mutable std::map<std::string, u32> propertyIds;
        u32 classProperty = 0;

        u32 propertyId (const char*) const;
        bool fail (const juce::String& why) { error = why; return false; }
    };

    //==============================================================================
    class Builder
    {
    public:
        explicit Builder (bento::Writer& w) : out (w) {}

        bento::Writer& out;
        static constexpr u32 head = bento::std_id::toc;

        /** A new object of a class ("CMOB"); the header (object 1) is set with setClass. */
        u32 create (const char* cls);
        void setClass (u32 object, const char* cls);

        void set (u32 object, const char* property, const char* type, const void* data, size_t size, u32 referenceList = 0);
        void setInt32 (u32 o, const char* p, juce::int32 v, const char* type = "omfi:Int32");
        void setUInt32 (u32 o, const char* p, u32 v)              { setInt32 (o, p, (juce::int32) v, "omfi:UInt32"); }
        void setInt16 (u32 o, const char* p, juce::int16 v, const char* type = "omfi:Int16");
        void setUInt16 (u32 o, const char* p, juce::uint16 v)     { setInt16 (o, p, (juce::int16) v, "omfi:UInt16"); }
        void setBoolean (u32 o, const char* p, bool v);
        void setString (u32 o, const char* p, const juce::String& s, const char* type = "omfi:String");
        void setRational (u32 o, const char* p, juce::int32 num, juce::int32 den);
        void setUid (u32 o, const char* p, const Uid&);
        void setTimeStamp (u32 o, const char* p, juce::uint32 secondsSince1970);
        void setLength (u32 o, const char* p, juce::int64 v)      { setInt32 (o, p, (juce::int32) v, "omfi:Length32"); }
        void setPosition (u32 o, const char* p, juce::int64 v)    { setInt32 (o, p, (juce::int32) v, "omfi:Position32"); }
        void setData (u32 o, const char* p, const juce::MemoryBlock& b) { set (o, p, "omfi:DataValue", b.getData(), b.getSize()); }
        void setRef (u32 o, const char* p, u32 target);
        void setRefs (u32 o, const char* p, const std::vector<u32>& targets);

        u32 dataDef (const juce::String& kind);                   // "omfi:data:Sound"
        u32 effectDef (const juce::String& effectId, const juce::String& name, const juce::String& description, int bypass);
        const std::vector<u32>& definitions() const { return defs; }

        static juce::MemoryBlock rational (juce::int32 num, juce::int32 den);
        static juce::MemoryBlock amplitude (double gain);          // a Rational DataValue, gain x 1,000,000 / 1,000,000

    private:
        std::map<juce::String, u32> dataDefs, effectDefs;
        std::vector<u32> defs;
    };
}

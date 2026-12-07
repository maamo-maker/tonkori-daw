#pragma once

#include <JuceHeader.h>
#include <array>

/*  Bento, the container format OMF Interchange files are stored in (Apple's Bento 1.0: objects
    with typed property values, a table of contents at the end of the file, and a 24-byte label
    after it).

    The reader takes both byte orders, 4- and 8-byte offsets, immediate and continued segments,
    reference lists and end-of-buffer padding. The writer writes what the OMF Toolkit 2.1 writes
    (little-endian, 1 KB TOC blocks padded with end-of-buffer markers, a reference list with every
    object reference whose keys are the objects' IDs), so readers built on the Toolkit's Bento, on
    the TOC parser in REAPER and Ardour, and on LibreOffice's reader all read it. */

namespace tonkori::bento
{
    using u32 = juce::uint32;
    using u64 = juce::uint64;

    namespace std_id
    {
        constexpr u32 toc = 1, seed = 2, minSeed = 3, tocObject = 4, container = 5, deleted = 6;
        constexpr u32 tocType = 19, ascii7 = 21, typeName = 23, propertyName = 24;
        constexpr u32 references = 31, referenceType = 32;
        constexpr u32 firstUserId = 0x10000;
    }

    struct Segment
    {
        u64 offset = 0;
        u32 length = 0;
        bool immediate = false;
        std::array<uint8_t, 4> bytes {};
    };

    struct Value
    {
        u32 property = 0, type = 0, referenceList = 0;
        std::vector<Segment> segments;
        u64 size() const;
    };

    struct Object
    {
        std::vector<Value> values;
        const Value* find (u32 property) const;
    };

    //==============================================================================
    class Reader
    {
    public:
        bool open (const juce::File&);
        const juce::String& getError() const      { return error; }

        bool isBigEndian() const                  { return bigEndian; }
        int getMajorVersion() const               { return major; }
        const std::map<u32, Object>& getObjects() const { return objects; }
        const Object* object (u32 id) const;

        /** The IDs of named properties and types ("OMFI:HEAD:Mobs", "omfi:ObjRef"); 0 when absent. */
        u32 propertyId (const juce::String& name) const;
        u32 typeId (const juce::String& name) const;
        juce::String nameOf (u32 id) const;

        /** A value's bytes, every segment in order; empty past the limit (or when unreadable). */
        juce::MemoryBlock read (const Value&, u64 limit = 64u << 20) const;
        /** A value's bytes into a stream (for media); false when they can't be read. */
        bool copy (const Value&, juce::OutputStream&, const std::function<bool (double)>& progress = {}) const;
        /** The object an object reference in a value points at: through the value's reference list
            when it has one, else the key is the object's ID. */
        u32 resolve (const Value&, u32 key) const;

        u32 u32At (const uint8_t*) const;
        juce::uint16 u16At (const uint8_t*) const;
        u64 u64At (const uint8_t*) const;

        juce::int64 getFileSize() const           { return fileSize; }

    private:
        juce::File file;
        std::unique_ptr<juce::FileInputStream> in;
        mutable juce::CriticalSection readLock;
        juce::String error;
        bool bigEndian = false;
        int major = 0;
        juce::int64 fileSize = 0;
        std::map<u32, Object> objects;
        std::map<u32, juce::String> names;
        std::unordered_map<std::string, u32> properties, types;
        mutable std::map<u32, std::map<u32, u32>> referenceCache;

        bool fail (const juce::String& why) { error = why; return false; }
        bool parseToc (const juce::MemoryBlock& toc, u32 blockSize);
        bool readAt (u64 offset, void* dest, size_t n) const;
    };

    //==============================================================================
    /** Writes values to the file as they are added (media can be large); the TOC and label at the end. */
    class Writer
    {
    public:
        explicit Writer (const juce::File& destination);
        ~Writer();

        bool isOk() const                         { return ok; }
        const juce::String& getError() const      { return error; }

        u32 newObject();
        u32 propertyName (const juce::String&);
        u32 typeName (const juce::String&);

        /** A value: up to 4 bytes go in the TOC, longer ones in the file. */
        void add (u32 object, u32 property, u32 type, const void* data, size_t size, u32 referenceList = 0);
        /** A long value copied from a stream as one segment. */
        bool addStream (u32 object, u32 property, u32 type, juce::InputStream&, juce::int64 size,
                        const std::function<bool (double)>& progress = {});
        /** A reference list for a value that holds object references: (key, object) pairs, the key
            being the object's ID. */
        u32 referenceList (const std::vector<u32>& objectIds);

        /** The TOC and label; the file is then complete. */
        bool finish();

        u64 bytesWritten() const                  { return position; }

    private:
        struct Entry { u32 property, type, referenceList; Segment segment; };
        juce::File destination, temp;
        std::unique_ptr<juce::FileOutputStream> out;
        bool ok = true, finished = false;
        juce::String error;
        u64 position = 0;
        u32 nextId = std_id::firstUserId;
        std::map<u32, std::vector<Entry>> entries;
        std::map<juce::String, u32> propertyNames, typeNames;

        u32 name (const juce::String&, bool isType, std::map<juce::String, u32>&);
        Segment append (const void* data, size_t size);
        bool failWith (const juce::String& why) { if (ok) error = why; ok = false; return false; }
    };
}

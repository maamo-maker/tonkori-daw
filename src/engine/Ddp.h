#pragma once

#include <JuceHeader.h>
#include <array>
#include <optional>

/*  Red Book audio CD layout, CD-Text and DDP 2.00 filesets.

    A Disc is the PQ code of a CD: tracks with their index points (frames of 1/75 s counted from the
    first sector of the audio image), ISRC and flags, plus the disc's UPC/EAN, master ID and CD-Text.
    The DDP writer produces the fileset replication plants take (DDPID, DDPMS, the PQ descriptor,
    CDTEXT.BIN, IMAGE.DAT, checksums); the reader opens one back for checking, import or burning.

    The format follows a clean-room description written from black-box experiments with ddptools
    (spec: ddp-reverse-eng, MIT). Self-test [31] rebuilds its reference filesets byte for byte. */

namespace tonkori::cd
{
    constexpr int framesPerSecond = 75;
    constexpr int samplesPerFrame = 588;                         // stereo samples per sector
    constexpr int sectorBytes = 2352;
    constexpr int sampleRate = 44100;
    constexpr int maxFrames = (99 * 60 + 59) * framesPerSecond + 74;    // 99:59:74
    constexpr int minFirstPregap = 2 * framesPerSecond;           // track 1 starts 2 s in, at least
    constexpr int minTrackLength = 4 * framesPerSecond;

    /** "MM:SS:FF"; minutes go past 59. */
    juce::String msf (int frames, const juce::String& separator = ":");
    /** Parses "MM:SS:FF" (or "MM:SS.FF" / "MMSSFF"); -1 when it isn't one. */
    int parseMsf (const juce::String&);

    struct Flags
    {
        bool pre = false, dcp = false, fourChannel = false, scms = false;
        bool operator== (const Flags&) const = default;
    };
    /** The PQ descriptor's C1 field: control nibble in hex, then '1' (or 'S' for SCMS). */
    juce::String control (const Flags&);
    std::optional<Flags> flagsFromControl (const juce::String&);

    enum Field { title, performer, songwriter, composer, arranger, message, numFields };
    const juce::StringArray& fieldNames();        // "Title", "Performer", ...
    const juce::StringArray& cueKeywords();       // "TITLE", "PERFORMER", ...
    using Text = std::array<juce::String, numFields>;
    bool isEmpty (const Text&);

    struct Track
    {
        std::optional<int> pregap;                // INDEX 00, frames from the start of the image
        std::vector<int> indexes;                 // INDEX 01, 02, ...
        juce::String isrc;
        Flags flags;
        Text text;

        int start() const { return indexes.empty() ? 0 : indexes.front(); }
        int first() const { return pregap ? *pregap : start(); }
        bool operator== (const Track&) const = default;
    };

    struct Disc
    {
        juce::String upc;                         // EAN-13 (a 12-digit UPC-A gets its leading 0), or empty
        juce::String masterId;                    // DDPID master identifier; never reaches the disc
        Text text;
        std::vector<Track> tracks;
        int leadOut = 0;                          // image length in frames (sectors)

        bool hasText() const;
        /** Where track i's audio ends: the next track's first frame (its pregap) or the lead-out. */
        int trackEnd (size_t i) const;
        /** Track i's playing length, from INDEX 01 to the next INDEX 01 (or the lead-out). */
        int trackLength (size_t i) const;
        bool operator== (const Disc&) const = default;
    };

    struct Issue
    {
        enum Level { error, warning } level = error;
        int track = 0;                            // 1-based; 0 for the disc
        juce::String message;
    };
    std::vector<Issue> validate (const Disc&, bool withCdText = true);
    bool hasErrors (const std::vector<Issue>&);

    /** Digits only; a 12-digit UPC-A becomes the EAN-13 with a leading 0. */
    juce::String normaliseUpc (const juce::String&);
    bool upcCheckDigitOk (const juce::String& ean13);
    /** Upper case, dashes and spaces removed: "US-ABC-12-34567" -> "USABC1234567". */
    juce::String normaliseIsrc (const juce::String&);
    bool isValidIsrc (const juce::String&);

    bool isLatin1 (const juce::String&);
    juce::MemoryBlock toLatin1 (const juce::String&);
    juce::String fromLatin1 (const void* data, size_t size);

    //==============================================================================
    namespace cdtext
    {
        constexpr int packSize = 18, payloadSize = 12, maxPacks = 256;
        /** CRC-16/CCITT (poly 0x1021, initial 0) of the first 16 bytes, inverted. */
        juce::uint16 crc (const juce::uint8* pack);
        /** The lead-in packs (block 0, ISO 8859-1, English); empty when the disc has no text. */
        juce::MemoryBlock encode (const Disc&);
        int packCount (const Disc&);
        /** Fills the disc's and tracks' text from packs. Returns false when nothing usable was found. */
        bool decode (const juce::MemoryBlock&, Disc&, int* badCrcs = nullptr);
    }

    //==============================================================================
    class Md5
    {
    public:
        Md5() { reset(); }
        void reset();
        void update (const void* data, size_t size);
        /** Lower-case hex; finishes the hash (call reset() to start another). */
        juce::String hex();

    private:
        juce::uint32 s[4];
        juce::uint64 length = 0;
        juce::uint8 buffer[64];
        size_t used = 0;
        void block (const juce::uint8*);
    };

    /** CRC-32 as zlib computes it; pass the previous value to continue. */
    juce::uint32 crc32 (const void* data, size_t size, juce::uint32 previous = 0);
    juce::String md5OfFile (const juce::File&);
    juce::uint32 crc32OfFile (const juce::File&);

    //==============================================================================
    // DDP fileset

    struct WriteOptions
    {
        juce::String pqName = "PQDESCR";          // cue2ddp names it SD; Sonoris and HOFA PQDESCR
        juce::String imageName = "IMAGE.DAT", cdTextName = "CDTEXT.BIN";
        bool cdText = true;                       // written when the disc has text
        bool imageCue = false;                    // IMAGE.cue beside the fileset (not in DDPMS)
        juce::String pqSheetTitle;                // non-empty: also writes "PQ Sheet.html"
    };

    /** Supplies the image's audio in order: numFrames stereo frames of 16-bit samples, interleaved. */
    using AudioPull = std::function<bool (juce::int16* interleaved, int numFrames)>;

    struct FileSum { juce::String name; juce::int64 size = 0; juce::String md5, crc; };

    struct WriteResult
    {
        juce::String error;
        std::vector<FileSum> sums;                // DDPID, DDPMS, CDTEXT.BIN, PQ, IMAGE.DAT
        bool ok() const { return error.isEmpty(); }
    };

    WriteResult writeFileset (const Disc&, const juce::File& folder, const AudioPull&,
                              const WriteOptions& = {}, std::function<bool (double)> progress = {});

    struct ReadResult
    {
        juce::String error;                       // the fileset can't be used
        Disc disc;
        juce::File folder, image;
        juce::String pqName, cdTextName;
        std::vector<Issue> warnings;
        struct Check { juce::String name; bool ok = false; juce::String detail; };
        std::vector<Check> checks;                // checksum verification, when asked
        bool ok() const { return error.isEmpty(); }
        bool checksumsOk() const;
    };

    /** Opens a fileset (its folder, or any file in it). verify: recompute every MD5 / CRC-32 listed. */
    ReadResult readFileset (const juce::File& folderOrFile, bool verify, std::function<bool (double)> progress = {});

    /** A CDRWin cue sheet for the image (ISO 8859-1, LF line ends), as cue2ddp's IMAGE.cue. */
    juce::MemoryBlock cueSheet (const Disc&, const juce::String& fileName = "IMAGE.DAT", const juce::String& fileType = "BINARY");
    /** A printable PQ sheet: disc data, every index, flags, ISRC, CD-Text and the checksums. */
    juce::String pqSheetHtml (const Disc&, const juce::String& title, const std::vector<FileSum>& sums);
    /** "12 tracks, 47:13:22, UPC ..." */
    juce::String describe (const Disc&);

    /** Reads the image back as 16-bit stereo frames, from any frame. */
    class ImageReader
    {
    public:
        explicit ImageReader (const juce::File& image);
        bool isOpen() const { return stream != nullptr; }
        juce::int64 numFrames() const { return frames; }
        bool read (juce::int64 firstFrame, juce::int16* interleaved, int numFrames);

    private:
        std::unique_ptr<juce::FileInputStream> stream;
        juce::int64 frames = 0;
    };
}

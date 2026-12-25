#pragma once

#include "Reader.h"
#include "Reading.h"
#include "../LlmService.h"

/*  The library's shelves (docs/PLAN-TONKORI-LLM.md, section 5): what is on the list (resources/llm/shelves.json), what is on
    the drive, and how one gets there.

    Two kinds of row. A **series**: the publisher brings out a new edition every few months and puts its SHA-256 beside it;
    the newest is found in the publisher's own listing. And **one exact edition**, with a SHA-256 this project measured,
    where the publisher gives none (the owner's decision, 23 December 2026): if the file there is another one by now, the
    shelf says so and keeps nothing.

    A newer edition is downloaded beside the old one, which goes on answering, and takes its place only when it is whole and
    checked. Every download goes through the gate (src/net). Everything here blocks: worker threads only. */

namespace tonkori::llm
{
    struct ShelfRow
    {
        enum class Read { file, book, scores, analyses, solos, builtIn } read = Read::file;
        juce::String id, group, name, what, licence, from, page, language;
        juce::String folder, series;                                 // a series
        juce::String link, file, sha256, edition;                    // one exact edition
        juce::int64 bytes = 0;                                       // a series: about
        bool isSeries() const { return series.isNotEmpty(); }
        /** Read into an index of its own on the Mac's disk (the others carry theirs). */
        bool hasIndex() const { return read != Read::file; }
    };
    std::vector<ShelfRow> parseShelves (const juce::String& json);
    const std::vector<ShelfRow>& shelfRows();

    /** "52.7 GB", "76 MB". */
    inline juce::String sizeWords (juce::int64 bytes) { return bytes >= 1000000000 ? gigabytes (bytes) : juce::String (juce::jmax ((juce::int64) 1, (bytes + 500000) / 1000000)) + " MB"; }

    /** How a shelf is read into its index. Raised when that changes: an index made before is made again from its file.
        2, the scores: the keys of an analysis in words, and a signature that says neither major nor minor. */
    inline int readingNow (const juce::String& shelf) { return shelf == "songs" || shelf == "quartets" || shelf == "analyses" ? 2 : 1; }

    class Shelves
    {
    public:
        struct Hooks
        {
            std::function<juce::File()> folder;                      // Tonkori LLM's folder on the drive
            std::function<juce::int64 (const juce::File&)> freeBytes;
            std::function<bool()> wait;                              // true while the session needs the drive: indexing waits
        };
        Shelves (Reader& r, Hooks h, std::vector<ShelfRow> list = shelfRows()) : reader (r), hooks (std::move (h)), rows (std::move (list)) {}

        const std::vector<ShelfRow>& list() const noexcept { return rows; }
        const ShelfRow* row (const juce::String& id) const { for (auto& r : rows) if (r.id == id) return &r; return nullptr; }
        juce::File library() const { const auto f = hooks.folder(); return f == juce::File() ? f : f.getChildFile ("library"); }

        struct State
        {
            bool here = false, byHand = false, partly = false;       // partly: a download that was interrupted
            bool needsIndex = false;                                 // on the drive, and not read in yet
            juce::File file;
            juce::String edition, words;                             // words: for Settings
            juce::int64 bytes = 0;
        };
        State state (const ShelfRow&) const;

        struct Edition { juce::String name, address, sha256, date; juce::int64 bytes = 0; };
        /** The newest edition its publisher has. Empty, or why it is not known. */
        juce::String newest (const ShelfRow&, Edition&, const Cancelled& = {}) const;
        /** Downloads the newest (or the exact) edition, checks it, reads it in when it needs an index, and then lets the old
            one go. Empty, "cancelled", or what was wrong; "" with `already` when there is nothing newer. */
        juce::String download (const ShelfRow&, const Cancelled&, const Say&, bool* already = nullptr);
        /** Reads a shelf in again (its index is damaged, or was made on another Mac). */
        juce::String makeIndex (const ShelfRow&, const Cancelled&, const Say&);
        juce::String remove (const ShelfRow&);

        /** What can be asked now: the file or the index of every shelf that is there. */
        struct Open { const ShelfRow* row = nullptr; juce::File file; juce::String edition; };
        std::vector<Open> open() const;

        /** The small things a publisher says, through the gate: a listing, a sum. Nothing and why, when it could not be had. */
        static juce::String fetchText (const juce::String& address, juce::String& problem, const Cancelled& = {});
        static juce::int64 sizeAt (const juce::String& address);
        /** Of a listing's file names, the newest of a series; "2026-11" as its date. */
        static juce::String newestIn (const juce::String& listing, const juce::String& series, juce::String& date);
        static juce::String editionWords (const juce::String& date);   // "2026-11": "November 2026"

    private:
        Reader& reader;
        Hooks hooks;
        std::vector<ShelfRow> rows;
        mutable juce::CriticalSection lock;                          // library.json
        juce::CriticalSection changing;                              // one download at a time

        juce::File record() const { return library().getChildFile ("library.json"); }
        juce::var readRecord() const;
        void note (const juce::String& id, const juce::var& what);   // void: taken out
        juce::StringArray filesOf (const ShelfRow&) const;           // of a series, newest first
        juce::String tooBig (juce::int64 more) const;
        JUCE_DECLARE_NON_COPYABLE (Shelves)
    };
}

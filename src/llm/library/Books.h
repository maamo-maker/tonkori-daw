#pragma once

#include "Reading.h"
#include "../LlmService.h"
#include <set>

/*  The two shelves that are the owner's own (docs/prompts/TONKORI-LLM.md, items 13 and 14).

    **Yours**: any book, score or notes he adds. **The manuals**: whatever PDF, EPUB or web page is saved into the drive's
    library/manuals folder. Both are plain folders on the drive: a file put there is read and indexed, a file taken away is
    found no more. Nothing in them leaves the drive, and Tonkori never fetches a maker's manual: it opens the maker's page.

    A manual's program and version are read from its first pages, and he can put them right. The table of makers' pages is
    resources/llm/manuals.json; what the programs call the same thing, resources/llm/names.json. */

namespace tonkori::llm
{
    struct ManualRow
    {
        juce::String program, kind, maker, page, how, licence;
        juce::String release, asset;                                 // an open manual whose publisher gives a SHA-256: its releases, and its file's name there
        juce::StringArray names, apps, installed;                    // apps: its names in /Applications; installed: manuals it puts elsewhere
    };
    using ManualRows = std::vector<ManualRow>;
    ManualRows parseManuals (const juce::String& json);
    const ManualRows& manualRows();

    /** The program a question names, or nothing. An ordinary word that is also a program ("live", "reason") counts only when it
        is written as a name. */
    juce::String programIn (const juce::String& question, const ManualRows& = manualRows());
    /** Other names for what a search is about, from Tonkori's own table; at most `most`. */
    juce::StringArray otherNames (const juce::String& words, int most = 6);

    struct ManualIs { juce::String program, version; };
    /** Which program's manual this is, and of which version, from its title, its file's name and its first pages. */
    ManualIs recogniseManual (const juce::String& title, const juce::String& fileName, const juce::String& firstPages, const ManualRows& = manualRows());
    /** True when the program on the Mac is newer than its manual, as far as the manual says: 12.3 is newer than 12.2, and not than 12. */
    bool isNewer (const juce::String& program, const juce::String& manual);

    struct Installed { juce::String program, version; juce::File app; };
    /** The programs of the table that are on this Mac. */
    std::vector<Installed> installedPrograms (const juce::Array<juce::File>& folders, const ManualRows& = manualRows());
    /** "This is the manual of Live 11; this Mac has 12.2.", or nothing. */
    juce::String olderManualWords (const juce::String& program, const juce::String& manual, const std::vector<Installed>&);
    struct Carried { juce::String program; juce::File file; };
    /** The manuals they brought with them. */
    std::vector<Carried> carriedManuals (const std::vector<Installed>&, const ManualRows& = manualRows());

    /** One of the two folders, and its index. */
    class BookFolder
    {
    public:
        enum class Kind { yours, manuals };
        struct Hooks
        {
            std::function<juce::File()> library;                     // the drive's library folder
            std::function<bool()> wait;                              // true while the session needs the drive
        };
        BookFolder (Kind k, Reader& r, Hooks h, ManualRows table = manualRows()) : kind (k), reader (r), hooks (std::move (h)), rows (std::move (table)) {}

        const ManualRows& table() const noexcept { return rows; }
        juce::String index() const { return kind == Kind::yours ? "yours" : "manuals"; }
        juce::File folder() const { const auto l = hooks.library(); return l == juce::File() ? l : l.getChildFile (index()); }

        struct Item
        {
            juce::String file, title, author, problem;               // file: its name in the folder
            juce::String program, version;                           // a manual's
            bool confirmed = false;                                  // he has looked at the two
            int pages = 0, pictures = 0;
            juce::String label() const { return program.isNotEmpty() ? program + (version.isNotEmpty() ? " " + version : juce::String()) : title; }
        };
        /** Reads what is new or changed, and forgets what is gone. A file still being saved is left for the next time.
            Returns how many files it dealt with. */
        int scan (const Cancelled&, const Say&, juce::String* problem = nullptr);
        std::vector<Item> items() const { const juce::ScopedLock sl (lock); return known; }
        Item item (const juce::String& file) const { for (auto& i : items()) if (i.file == file) return i; return {}; }

        /** Copies a file into the folder (it is read at the next scan). Empty, or why not. */
        juce::String add (const juce::File&);
        juce::String remove (const juce::String& file);
        /** The newest edition of an open manual, checked against its publisher's SHA-256; the one before it goes when it is whole. */
        juce::String download (const ManualRow&, const Cancelled&, const Say&, bool* already = nullptr);
        /** He puts a manual's program and version right. */
        juce::String confirm (const juce::String& file, const juce::String& program, const juce::String& version);

    private:
        const Kind kind;
        Reader& reader;
        Hooks hooks;
        const ManualRows rows;
        mutable juce::CriticalSection lock;
        std::vector<Item> known;
        std::map<juce::String, juce::String> inIndex;                // what is in the index, by file, with what was written down of it; asked for once
        bool askedIndex = false;
        std::set<juce::String> copied;                               // put there by add(): whole, however new
        std::map<juce::String, juce::int64> unread;                  // files that could not be read, by when they were changed

        static Item itemFrom (const Reader::Listed&);
        juce::File confirmedFile() const { return folder().getChildFile (".tonkori-manuals.json"); }
        JUCE_DECLARE_NON_COPYABLE (BookFolder)
    };
}

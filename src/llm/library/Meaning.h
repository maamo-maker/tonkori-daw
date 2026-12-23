#pragma once

#include "Reader.h"
#include "../LlmService.h"

/*  Finding a passage by what it means, and not only by its words: "how do I make the tempo follow the drummer" finds the page
    that says "mapping tempo to a performance". The small search model (resources/llm/models.json, "search") turns a text into
    256 numbers, on this Mac; two texts that mean the same have numbers that point the same way.

    The small shelves' passages are turned into numbers once, in the background, never while the session plays or records, and
    kept on the Mac's own disk, one file a shelf. An encyclopedia is not: its words are searched, and the few passages that
    come back are put in order by meaning then.

    Without the model everything still works, by words alone. Worker threads only. */

namespace tonkori::llm
{
    class Meaning
    {
    public:
        static constexpr int size = 256;
        using Numbers = std::vector<float>;                          // of length one; empty: not known

        /** `search`: a service of its own, whose list is the search model (null: there is none). `folder`: on the Mac's disk. */
        Meaning (std::shared_ptr<Service> search, Reader& r, juce::File folder) : service (std::move (search)), reader (r), dir (std::move (folder)) {}

        /** True when the model is there to be used. */
        bool isThere() const;
        /** Texts as numbers. Empty when it could not be done (the model is not there, there is no memory for it). */
        std::vector<Numbers> of (const juce::StringArray& texts, const Cancelled&, juce::String* problem = nullptr);
        /** A question as numbers: the model is told that it is one. */
        Numbers ofQuestion (const juce::String&, const Cancelled&);
        static double alike (const Numbers& a, const Numbers& b) { double s = 0; if (a.size() == b.size()) for (size_t i = 0; i < a.size(); ++i) s += a[i] * b[i]; return s; }
        /** What a passage is to the model: what it belongs to, and its text. */
        static juce::String textOf (const Found& f) { return (f.title + (f.heading.isNotEmpty() && f.heading != f.title ? ". " + f.heading : juce::String()) + "\n" + f.text).substring (0, 1800); }

        /** Brings a shelf's file of numbers up to date. Goes on from where it was stopped. Empty, "cancelled", or what was wrong.
            `mayWork`: false while the session plays or records; it waits. */
        juce::String learn (const juce::String& index, const Cancelled&, const std::function<bool()>& mayWork, const Say&);
        /** The passages nearest to a question; only of these documents, when some are named. */
        struct Near { juce::uint32 id = 0; double alike = 0; };
        std::vector<Near> nearest (const juce::String& index, const Numbers& question, int count, const juce::StringArray& onlyDocs = {}) const;
        /** How many passages of a shelf it knows. */
        int known (const juce::String& index) const;
        void forget (const juce::String& index) { dir.getChildFile (index + ".numbers").deleteFile(); }

    private:
        std::shared_ptr<Service> service;
        Reader& reader;
        const juce::File dir;
        mutable juce::CriticalSection lock;
        struct Shelf { juce::Time read; juce::int64 bytes = 0; juce::String uuid; juce::uint32 last = 0; std::vector<juce::uint32> ids, docs; std::vector<juce::int8> numbers; std::vector<float> lengths; };
        mutable std::map<juce::String, std::shared_ptr<const Shelf>> held;

        std::shared_ptr<const Shelf> shelf (const juce::String& index) const;
        juce::String stamp() const;                                  // the model's own SHA-256: another model's numbers are of no use
        static juce::uint32 nameOf (const juce::String& doc) { return (juce::uint32) doc.hashCode(); }
        JUCE_DECLARE_NON_COPYABLE (Meaning)
    };
}

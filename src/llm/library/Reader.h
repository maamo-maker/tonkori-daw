#pragma once

#include "../LlmHelper.h"
#include "../LlmSocket.h"

/*  Tonkori Library, the program that reads the shelves (helper/main.cpp), as the app uses it: started when something is
    asked, asked over its socket file, started again if it stopped, and let go when nobody has asked for a while. A damaged
    file or a crash is a sentence here, and never more than that. Worker threads only: a question reads the drive. */

namespace tonkori::llm
{
    /** A piece of a page, from any shelf. */
    struct Found
    {
        juce::String shelf;                                          // the shelf's id
        juce::String file, path;                                     // a shelf's file and its page; or
        juce::String index, doc;                                     // a small shelf's index and its document
        juce::uint32 id = 0;                                         // its number in that index
        juce::String title, heading, text, edition;
        int page = 0;                                                // a book's own page; 0: it has none
        int from = 0;
        double score = 0;
        juce::String key() const { return file + index + "|" + path + doc + "|" + juce::String (page) + "|" + juce::String (from); }
    };

    class Reader
    {
    public:
        struct Folders
        {
            juce::File program;                                      // the helper
            juce::StringArray firstArguments;                        // the tests' stand-in
            juce::Array<juce::File> shelves;                         // where the shelves' files are (the drive)
            juce::File index;                                        // the small shelves' indexes (this Mac's own disk)
            juce::Array<juce::File> ready;                           // indexes that came with the app
        };
        explicit Reader (std::function<Folders()> where) : folders (std::move (where)) {}
        ~Reader() { stop(); }

        struct Answer { juce::var json; juce::String problem; bool damagedIndex = false; bool ok() const { return problem.isEmpty(); } };
        /** Asks it one thing. `path` with its question ("/find?index=..."); a body makes it a POST. */
        Answer ask (const juce::String& path, const std::function<bool()>& cancelled = {}, const juce::String& body = {}, bool post = false);

        std::vector<Found> look (const juce::String& shelf, const juce::File&, const juce::String& words, int pages, int each, juce::String& problem, const std::function<bool()>& cancelled = {});
        std::vector<Found> find (const juce::String& index, const juce::String& words, int count, juce::String& problem, const std::function<bool()>& cancelled = {}, const juce::String& onlyDoc = {});
        /** A small shelf's passages after a number, in order; `uuid` changes when the index was made again from nothing. */
        struct Run { juce::String uuid; juce::uint32 last = 0; int passages = 0; std::vector<Found> found; };
        Run every (const juce::String& index, juce::uint32 after, int count, juce::String& problem);
        Run these (const juce::String& index, const std::vector<juce::uint32>& ids, juce::String& problem);
        /** The small shelves there are: the Mac's own, and those that came with the app. */
        juce::StringArray indexes() const;
        /** One whole page of a shelf's file, or of a small shelf's document, as plain text. */
        juce::String wholePage (const Found&, juce::String& title, juce::String& problem);

        /** What a document is made of, for a small shelf's index. */
        struct Piece { int page = 0; juce::String heading, text; };
        juce::String add (const juce::String& index, const juce::String& doc, const juce::String& title, const juce::String& extra, const std::vector<Piece>&);
        juce::String remove (const juce::String& index, const juce::String& doc);
        struct Listed { juce::String doc, title, extra; int passages = 0; };
        std::vector<Listed> contents (const juce::String& index, juce::String& problem);
        /** Throws a small shelf's index away: it is made again from its files. */
        void forget (const juce::String& index);
        /** Lets go of a file (all of them: an empty name), before it is replaced or its drive is taken away. */
        void letGo (const juce::String& fileName);

        void stop();
        /** Stops it when nothing was asked for `idleMs`. */
        void tidy (juce::uint32 idleMs = 600000);
        bool isRunning() { return process.isRunning(); }
        int pid() const { return process.pid(); }
        juce::String log() const { return process.log(); }
        juce::File socketFile() const { return process.socketFile(); }
        int timesStarted() const noexcept { return starts.load(); }

        static juce::String escaped (const juce::String& s) { return juce::URL::addEscapeChars (s, true); }

    private:
        std::function<Folders()> folders;
        Helper process;
        juce::CriticalSection starting;
        std::atomic<int> starts { 0 }, asking { 0 };
        std::atomic<juce::uint32> lastAsked { 0 };
        juce::String startedWith;

        Answer askIndex (const juce::String& index, const juce::String& path, const std::function<bool()>& cancelled = {}, const juce::String& body = {}, bool post = false);
        juce::String makeReady (const std::function<bool()>& cancelled);
        JUCE_DECLARE_NON_COPYABLE (Reader)
    };
}

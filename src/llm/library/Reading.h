#pragma once

#include "Reader.h"

/*  Turning a file into something the library can find: a book, a manual, a page saved from the web, a score, a MIDI file, and
    the four kinds of download that are not encyclopedia files. Each becomes pieces of plain text with the page they are on.
    Everything happens on this Mac; nothing here opens a connection. Worker threads only. */

namespace tonkori::llm
{
    struct Book
    {
        juce::String title, author, problem;                         // problem: why it could not be read, for a person
        juce::String licence;                                        // what the file says of itself, when it does
        int pages = 0, pictures = 0;                                 // pictures: pages that are only a picture
        int pictureWords = 0;                                        // read from them
        std::vector<Reader::Piece> pieces;
        bool ok() const { return problem.isEmpty(); }
    };

    struct ReadingOptions
    {
        std::function<bool()> cancelled;
        std::function<void (int page, int of)> step;
    };

    /** The files it can read, as a file chooser's pattern. */
    inline constexpr const char* readableFiles = "*.pdf;*.epub;*.txt;*.md;*.html;*.htm;*.xhtml;*.musicxml;*.xml;*.mxl;*.mid;*.midi;*.zip";
    bool canRead (const juce::File&);
    /** True once a file is whole: a browser writes one for a while, and a half PDF has no end. */
    bool isWhole (const juce::File&);

    Book readBook (const juce::File&, const ReadingOptions& = {});

    // one kind each (readBook chooses)
    Book readPlain (const juce::String& text, const juce::String& title);
    Book readWebPage (const juce::String& html, const juce::String& title);
    Book readEpub (const juce::File&, const ReadingOptions&);
    Book readZip (const juce::File&, const ReadingOptions&);         // an EPUB in it, or web pages: how some open manuals come
    /** The keys of an analysis in words: "d:" is "D minor:", "b-:" is "B flat minor:". */
    juce::String keysInWords (const juce::String& romanText);
    Book readScore (const juce::String& musicXml, const juce::String& title);
    Book readMidi (const juce::File&);
    Book readPdf (const juce::File&, const ReadingOptions&);         // the system's PDF reader and, for pictures, its text recognition (ReadPdf.mm)

    /** An author as a file gives it, or nothing when a page-making program put a word there because nobody wrote a name. */
    juce::String realAuthor (const juce::String&);
    /** Text cut into pieces, all on one page. */
    void addPieces (Book&, const juce::String& text, int page, const juce::String& heading = {});
    /** "Bb3": a note's name, spelled with flats when `flats`. */
    juce::String noteName (int midi, bool flats);

    //==============================================================================
    // the downloads that are not encyclopedia files: each calls `put` once for every document in it
    struct Document { juce::String id, title, extra; std::vector<Reader::Piece> pieces; };
    using Put = std::function<bool (const Document&)>;               // false: stop
    /** Empty, "cancelled", or what was wrong. */
    juce::String readBookExport (const juce::File& xml, const Put&, const ReadingOptions&);               // Open Music Theory's own export
    juce::String readScoreSet (const juce::File& zip, const Put&, const ReadingOptions&);                 // songs, quartets
    juce::String readAnalyses (const juce::File& zip, const Put&, const ReadingOptions&, int* leftOut = nullptr);
    juce::String readSolos (const juce::File& database, const Put&, const ReadingOptions&);
}

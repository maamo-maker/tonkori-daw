#pragma once
#include <functional>
#include <string>
#include <vector>

// The system's PDF reader, without a JUCE type in sight (ReadPdf.mm includes Apple's headers).
namespace tonkori::llm
{
    struct PdfText
    {
        struct Page { std::string text; bool picture = false; };
        std::string title, author, problem;
        std::vector<Page> pages;
    };
    /** `step` before every page; false stops it. */
    PdfText pdfText (const std::string& path, const std::function<bool (int page, int of)>& step);
}

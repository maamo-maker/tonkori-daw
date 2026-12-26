#pragma once

#include <JuceHeader.h>

/*  Talking to Tonkori LLM's helper: one HTTP/1.1 exchange over a UNIX socket file. This opens no network connection
    and cannot: the only address it takes is a file's (LlmSocket.cpp). */

namespace tonkori::llm
{
    struct ExchangeOptions
    {
        std::function<bool()> cancelled;                             // asked ten times a second
        std::function<void (const char*, int)> onData;               // the answer's body as it comes, its chunks undone (status 200 only)
        /** Nothing has come for this long: asked whether to go on waiting. Without it, the exchange ends as silent. */
        int silentMs = 30000;
        std::function<bool (bool anythingYet)> onSilence;
    };

    struct Exchange
    {
        int status = 0;
        juce::StringPairArray headers;
        juce::MemoryBlock body;
        bool connected = false, cancelled = false, silent = false;
        bool whole = false;                                          // the answer came to its own end
        juce::String text() const { return juce::String::fromUTF8 (static_cast<const char*> (body.getData()), (int) body.getSize()); }
    };

    Exchange exchange (const juce::File& socketFile, const juce::String& method, const juce::String& path, const juce::String& jsonBody, const ExchangeOptions&);
}

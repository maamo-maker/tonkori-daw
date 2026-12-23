#pragma once

#include "LlmService.h"
#include "../ai/AiCore.h"

/*  Tonkori LLM answers in Local (docs/prompts/TONKORI-LLM.md, items 2 and 3).

    The conversation is the Assistant's own (AiCore.h, Conversation), unchanged: what differs between the engine on this
    Mac and Claude is put right in the transport here. That is: the cache marks are taken out, the instructions are
    Tonkori LLM's own, the tools go only when a session is open, a conversation too long for the model loses its oldest
    exchanges, and what the model thinks to itself is taken out of the stream before the reader sees it.

    It is a conversation of its own, with its own history: nothing said in Local is in what Claude is sent when the mode
    is turned up. */

namespace tonkori::llm
{
    /** Its instructions: not the ones written for Claude. The second part goes with the tools, when a session is open. */
    juce::String instructions (bool sessionOpen);

    /** Under every answer that did not come from the session. Until the library is in, that is every general one. */
    inline constexpr const char* notChecked = "from memory, not checked";

    /** The messages, cut to fit `limit` tokens as `count` counts them: the oldest exchanges go first, whole (a tool's
        result never without its call); then, if one exchange alone is too long, its longest tool results are shortened. */
    juce::var fitConversation (const juce::var& messages, int limit, const std::function<int (const juce::var&)>& count);

    /** The Assistant's request as the engine takes it. */
    juce::var requestForEngine (const juce::String& assistantBody, const Model&, bool sessionOpen);

    /** The engine's stream as the Assistant's reader takes it: whole events only, without the thinking. It notices what
        the conversation would say in Claude's name, so that it can be said in plain words. */
    class StreamForReader
    {
    public:
        std::function<void (const juce::String& events)> pass;       // whole events, ready for the reader
        std::function<void()> thinking;                              // it has begun to think
        juce::String stop, error;                                    // the stop reason; an error inside the stream
        bool finished = false, words = false;
        double tokensPerSecond = 0;
        int tokens = 0;

        void take (const char*, int);
    private:
        std::string held;
        std::set<int> hidden;                                        // the blocks that are thinking
        void event (const juce::String&);
    };

    class Local
    {
    public:
        struct Host
        {
            std::function<bool()> sessionOpen;
            std::function<juce::var (const ai::Tool&, const juce::var& input, juce::String& error)> runTool;
            std::function<void (const juce::String& who, const juce::String& text)> say;
            std::function<void (const juce::String& who, const juce::String& piece, bool starts)> sayPartial;
            Say status;                                              // what it is doing while nothing is said yet; empty: nothing
            std::function<void (const juce::String&)> log;
            Cancelled cancelled;
        };
        struct Outcome
        {
            juce::String problem;                                    // empty, or what stopped it, in plain words
            juce::String who;                                        // the model that answered, as shown
            bool answered = false;                                   // words were said
            bool fromSession = false;                                // the session's tools were read for it
            /** The mark goes under it: something was said, and not from the session. */
            bool notChecked() const { return answered && ! fromSession; }
            double tokensPerSecond = 0, firstWordSeconds = 0, seconds = 0;
            int tokens = 0;
        };

        /** Only the tools that read are kept: Local changes nothing. */
        Local (std::shared_ptr<Service>, std::vector<ai::Tool>, Host);

        /** Asks, and blocks until it is answered (a worker thread's work). */
        Outcome ask (const juce::String& text);

        juce::var history() const { return talk->history(); }
        void setHistory (const juce::var& kept) { talk->setHistory (kept); }
        void clear() { talk->clear(); }
        int numMessages() const { return talk->numMessages(); }

        /** Kept beside the session like Claude's, in a file of its own: Song.tki has Song.assistant-local.json. */
        static juce::File conversationFileFor (const juce::File& session);

    private:
        std::shared_ptr<Service> service;
        Host host;
        std::unique_ptr<ai::Conversation> talk;
        const Model* model = nullptr;                                // the one answering, during ask()
        Outcome now;
        double askedAt = 0;
        bool leftOut = false;

        ai::Response send (const ai::Request&, const Cancelled&);
        bool stopped() const { return service->isClosing() || (host.cancelled && host.cancelled()); }
        JUCE_DECLARE_NON_COPYABLE (Local)
    };
}

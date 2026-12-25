#pragma once

#include "LlmService.h"
#include "../ai/AiCore.h"
#include "library/Librarian.h"
#include "LlmBeginning.h"
#include "ToolCheck.h"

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
    juce::String instructions (bool sessionOpen, bool acting = false);

    /** The session as it goes with a question: its tracks by number and name, with their faders while there are not too many, and its
        markers, from what the tool session_overview reads. A small model asked for "the lead vocal" guesses a number otherwise. */
    juce::String sessionInShort (const juce::var& overview);
    /** Whether an answer that used no tool rests on that list: it, or the question, names something of it, or it gives a figure. */
    bool restsOnTheList (const juce::var& overview, const juce::String& question, const juce::String& answer);

    /** Under every answer that came neither from the session nor from the library; and beside what the library does not have. */
    inline constexpr const char* notChecked = "from memory, not checked";

    /** The messages, cut to fit `limit` tokens as `count` counts them: the oldest exchanges go first, whole (a tool's
        result never without its call); then, if one exchange alone is too long, its longest tool results are shortened. */
    juce::var fitConversation (const juce::var& messages, int limit, const std::function<int (const juce::var&)>& count);

    /** The Assistant's request as the engine takes it. `acting`: the tools that change go with it. */
    juce::var requestForEngine (const juce::String& assistantBody, const Model&, bool sessionOpen, bool acting = false);

    /** The engine's stream as the Assistant's reader takes it: whole events only, without the thinking. It notices what
        the conversation would say in Claude's name, so that it can be said in plain words. */
    class StreamForReader
    {
    public:
        std::function<void (const juce::String& events)> pass;       // whole events, ready for the reader
        std::function<void()> thinking;                              // it has begun to think
        juce::String stop, error;                                    // the stop reason; an error inside the stream
        bool finished = false, words = false;

        /** What is wrong with a call, by its tool's schema; empty: nothing. With it, calls are held back until the message is whole:
            all of them go on together, or none does. */
        std::function<juce::String (const juce::String& tool, const juce::var& input)> wrongWith;
        struct Call { juce::String id, name, wrong; juce::var input; };
        std::vector<Call> calls;                                     // this message's
        juce::String said;                                           // and its words
        bool anyWrong() const { for (auto& c : calls) if (c.wrong.isNotEmpty()) return true; return false; }
        /** The same message goes on in a second answer of the engine's: its blocks are numbered after those already passed. */
        void goOn();
        double tokensPerSecond = 0;
        int tokens = 0;

        void take (const char*, int);
    private:
        std::string held;
        std::set<int> hidden;                                        // the blocks that are thinking
        std::map<int, juce::String> written;                         // a call's input, as it comes
        std::map<int, size_t> callAt;
        juce::String kept;                                           // the events of the calls, held back
        int shift = 0, highest = -1;
        bool again = false;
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
            // with these, and the setting, it may change the session: always a plan first, whatever the Assistant's own setting says
            std::function<bool()> mayChange;
            std::function<bool (const juce::StringArray& plan)> approve;
            std::function<void (const juce::StringArray& plan)> beginChanges;
            std::function<void()> endChanges;
            // the exam's own (src/llm/exam/Sitting.h)
            bool examining = false;                                  // this is the one that may ask while a model sits it
            bool withNotes = true;                                   // the owner's notebook goes with the question
            juce::String also;                                       // said to the model after the question, and not to the library
        };
        struct Outcome
        {
            juce::String problem;                                    // empty, or what stopped it, in plain words
            juce::String who;                                        // the model that answered, as shown
            bool answered = false;                                   // words were said
            bool fromSession = false;                                // the session's tools were read for it
            int changed = 0;                                         // changes carried out
            int handedBack = 0;                                      // calls that did not fit their tool, or named what is not there
            Beginning::Done beginning;                               // what was done for a fast first word
            juce::String answer;                                     // its words
            Looked looked;                                           // what was looked for, and what it was given
            std::vector<facts::Mark> marks;                          // the names, dates and numbers in it that no source has
            /** The mark goes under it: something was said, and neither the session nor the library was read for it. */
            bool notChecked() const { return answered && ! fromSession && ! rests(); }
            /** It names a page, or he wrote a note on it. */
            bool rests() const { for (auto& s : looked.sources) if (s.cited || s.isNote) return true; return false; }
            double tokensPerSecond = 0, firstWordSeconds = 0, seconds = 0;
            int tokens = 0;
        };

        /** The tools that change are handed to the model only while Host::mayChange says so. With a library, an answer looks first. */
        Local (std::shared_ptr<Service>, std::vector<ai::Tool>, Host, std::shared_ptr<Librarian> = {});

        /** Asks, and blocks until it is answered (a worker thread's work). `longer`: by Deep if it can be had, and thought about. */
        Outcome ask (const juce::String& text, bool longer = false);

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
        std::vector<ai::Tool> tools;
        bool acting = false;                                         // the conversation has the tools that change
        bool giveUp = false;                                         // a second miss: the exchange ends
        juce::String inPlace;                                        // what the engine's first place holds: the beginning's file, by name
        int loadSeen = -1;
        void makeTalk (bool withChanges);
        juce::String missed (const juce::String& why);
        const Model* model = nullptr;                                // the one answering, during ask()
        Outcome now;
        std::shared_ptr<Librarian> library;
        juce::String question, given;                                // during ask(): the question, and the same with what was found
        bool looksOnly = false;                                      // the library answers this one: the model is handed no tools
        bool thinkLonger = false;
        double askedAt = 0;
        bool leftOut = false;

        juce::var askInForm (const juce::String& instructions, const juce::String& text, const juce::var& schema);
        juce::String saidBefore() const;

        ai::Response send (const ai::Request&, const Cancelled&);
        bool stopped() const { return giveUp || service->isClosing() || (host.cancelled && host.cancelled()); }
        JUCE_DECLARE_NON_COPYABLE (Local)
    };
}

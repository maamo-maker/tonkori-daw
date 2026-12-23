#pragma once

#include "LlmService.h"

/*  Newer models (docs/PLAN-TONKORI-LLM.md, section 5, "How it grows"; docs/prompts/TONKORI-LLM.md, item 23).

    One file, catalog.json, is published with the project's releases: the models that were tried, each with its size, its
    licence, its SHA-256, the memory it needs and the oldest engine that runs it. It is looked for once a month when this
    Mac is online, or when the owner asks. With Unplugged on it is never looked for by itself; "Look now" opens the gate
    for that one request. Nothing about him or his Mac is sent: it is a plain request for a file.

    A new model is downloaded beside the old one. It takes the old one's place only when he says so; Go Back returns to the
    one before it; a file is removed only by him. His conversations, his notebook, his library and his own exam questions are
    not this code's to touch, and it does not. */

namespace tonkori::llm
{
    struct Listed
    {
        Model model;
        int engine = 0;                                          // the oldest build of the engine that runs it
        juce::String about;                                      // a line for the owner
    };
    struct Catalog { juce::String published; std::vector<Listed> models; };

    /** The list, or nothing with `why` in plain words. One bad row refuses it: half a list is not one. */
    std::optional<Catalog> readCatalog (const juce::String& json, juce::String& why);
    /** A model as a row of a list. */
    juce::var rowOf (const Model&);
    /** The engine in this app, as a number ("b13642" is 13642). */
    int engineHere();

    struct Offer
    {
        enum class Is { offered, needsTonkori, needsMemory, here } is = Is::offered;      // here: added, and not (yet) in anyone's place
        Listed listed;
        juce::String words;                                      // why not, or what it would do
    };
    /** What of the list is new to this Mac. `memory`: all there is in it. */
    std::vector<Offer> offersOf (const Catalog&, const std::vector<Model>& known, int engine, juce::int64 memory);

    class Upgrades
    {
    public:
        Upgrades (std::shared_ptr<Service>, juce::PropertiesFile&, juce::File folderOnThisMac, int engine, juce::int64 memory, std::function<juce::Time()> clock = {});

        static constexpr const char* address = "https://github.com/maamo-maker/tonkori-daw/releases/latest/download/catalog.json";

        /** Once a month, by itself, when online and not unplugged; once a day at most when nothing answers. Quiet. */
        void lookIfDue (const Cancelled&);
        /** He asked: with Unplugged on, the gate is opened for this one request. Empty, or what was wrong. */
        juce::String lookNow (const Cancelled&);
        /** The list, from a file he fetched on another computer. */
        juce::String take (const juce::File&);
        /** "Looked for on 3 December 2026", or that nobody has looked yet. */
        juce::String whenWords() const;

        std::vector<Offer> offers() const;
        /** Adds a model of the list to this Mac's, so that it can be downloaded and sit the exam. The old one goes on answering. */
        juce::String add (const juce::String& id);

        //==============================================================================
        /** He switches. The scores are the exam's, in per cent: what was right with the library, the old one's and the new one's. */
        void putInPlace (const juce::String& id, double before = -1, double after = -1);
        bool canGoBack (Role) const;
        void goBack (Role);
        /** Its file and its copy. Not the one that answers. Empty, or why not. */
        juce::String remove (const juce::String& id);

        struct Change { juce::String when, place, from, to, fromName, toName; double before = -1, after = -1; bool back = false; };
        std::vector<Change> changes() const;                     // the oldest first

    private:
        std::shared_ptr<Service> service;
        juce::PropertiesFile& props;
        juce::File folder;                                       // on this Mac: the last list
        int engine;
        juce::int64 memory;
        std::function<juce::Time()> clock;

        juce::String look (const Cancelled&);
        juce::String keep (const juce::String& json);
        std::optional<Catalog> kept() const;
        void note (const Change&);
        JUCE_DECLARE_NON_COPYABLE (Upgrades)
    };
}

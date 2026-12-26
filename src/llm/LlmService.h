#pragma once

#include <JuceHeader.h>
#include <deque>
#include "LlmModels.h"
#include "LlmMachine.h"
#include "LlmHelper.h"
#include "LlmSocket.h"

/*  Tonkori LLM on this Mac (docs/PLAN-TONKORI-LLM.md, sections 3 and 5): the folder with the models, the copy of a model
    kept on the Mac's own disk, and the helper that answers: loaded on demand, one model at a time, unloaded when it is
    not needed. One of these for the whole app.

    What it holds to:
      - a model file is used only when its SHA-256 is the one in the app's list. It is worked out the first time the
        file is read, and again when the file has changed since
      - before loading, the memory that is free is read: a model that does not fit is refused, with the two numbers
      - a model is never read from a drive the session's audio plays from (or the app itself runs from) while the session
        plays or records: loading waits, and says so
      - a crash or a hang of the helper is a sentence in the Assistant, never a stop in the session */

namespace tonkori::llm
{
    struct Settings
    {
        juce::File folder;                                       // the owner's drive; none: looked for beside the app
        juce::String model { "auto" };                           // the one that answers; "auto": see chosen()
        std::map<juce::String, bool> keepCopy { { "quick", true }, { "quick-2", true }, { "deep", false }, { "search", true } };
        int idleMinutes = 10;                                    // unloaded after this long unasked; 0: not for being idle
        int threads = 0;                                         // 0: half the fast cores
        /** What the exam said of a model on this Mac, and whether the owner uses it all the same (docs/EXAM.md). */
        struct Exam { juce::String sha256; bool desk = true, world = true, anyway = false; };
        std::map<juce::String, Exam> exam;                       // by model; none: it has not sat it, and is offered
        struct Placed { juce::String now; juce::StringArray before; };
        std::map<juce::String, Placed> standing;                 // "quick", "deep": the model in that place, when it is not the app's own; and those before it
        juce::String added;                                      // the models added to the app's list, as its rows are written
        bool mayChange = true;                                   // it may change the session: always a plan first, whatever else is set
        bool waitForTake = true;                                 // a question asked while recording waits for the take to end
    };
    Settings loadSettings (juce::PropertiesFile&);
    void saveSettings (juce::PropertiesFile&, const Settings&);
    /** Half the fast cores, one at least. */
    int defaultThreads();

    /** What the service asks of the app (from any thread), and what the tests put in its place. */
    struct Hooks
    {
        juce::File program;                                      // the helper
        juce::StringArray firstArguments;                        // before the engine's own (the tests' stand-in)
        juce::File localFolder;                                  // where copies are kept on this Mac
        juce::File app;                                          // the app itself: which drive it runs from
        std::function<bool()> recording, rolling;                // rolling: playing or recording
        std::function<juce::File()> sessionAudio;                // the folder the open session's audio is in
        std::function<MemoryNow()> memory;
        std::function<DriveFacts (const juce::File&)> drive;
        std::function<juce::int64 (const juce::File&)> freeBytes;
        std::function<std::unique_ptr<juce::InputStream> (const juce::File&)> open;
        std::function<juce::uint32()> clock;
        int silentMs = 30000;                                    // silent this long in the middle of an answer: stopped
        int readyMs = 600000;                                    // not ready this long after its file was read: given up
        std::function<Settings()> follow;                        // a second service has the first one's settings, as they are now
        bool makesCopies = true;                                 // false: a second service beside the first leaves the copies to it
        int tickMs = 2000;                                       // 0: nobody looks after it but the caller
    };

    /** A line for the person, and how far along it is (0 to 1; below 0: not known). */
    using Say = std::function<void (const juce::String& line, double fraction)>;
    using Cancelled = std::function<bool()>;

    /** One model's file, wherever it is. */
    struct Place
    {
        enum class Kind { noFolder, away, missing, unfinished, damaged, unchecked, ready };
        Kind kind = Kind::noFolder;
        juce::File file;
        bool onThisMac = false;                                  // the copy
        juce::String words;                                      // what it is, and what to do when it is not usable
        bool usable() const { return kind == Kind::unchecked || kind == Kind::ready; }
    };

    /** What the engine said about itself while it loaded. */
    struct EngineFacts
    {
        juce::String model, device;                              // the graphics processor's name, as the engine gives it
        int layersOnGpu = 0, layers = 0;
        double loadSeconds = 0, readMBs = 0;                     // from asking to ready; how fast its file was read
        juce::File file;
        DriveFacts drive;
        bool onThisMac = false;
        bool sandboxed = false;                                  // the system keeps it from the network
        bool onGpu() const { return layers > 0 && layersOnGpu == layers; }
        juce::String describe() const;
    };
    EngineFacts factsFromLog (const juce::String& log);

    class Service
    {
    public:
        Service (juce::PropertiesFile&, Hooks, std::vector<Model> list = models());
        ~Service();

        /** The models there are: the app's own, and those that were added since (Upgrades.h). A list once given stays as it is. */
        const std::vector<Model>& list() const noexcept { return *known.load(); }
        void add (const Model&);
        /** The one that answers as Quick, or as Deep: the app's own until the owner puts another in its place. */
        const Model* standing (Role) const;
        Settings settings() const { if (hooks.follow) return hooks.follow(); const juce::ScopedLock sl (lock); return current; }
        void change (const std::function<void (Settings&)>&);
        /** The model that answers: the one chosen in Settings, or the second candidate when only that one is there. Automatic:
            Deep when nothing plays and it fits in memory, otherwise Quick; and Quick too while Deep would first have to be read
            from a turning disk, which takes minutes (a copy on this Mac settles that). `longer`: Deep if it can be had at all. */
        enum class For { session, general };                     // the exam's two halves: a model may pass one and not the other
        const Model* chosen (bool longer = false, For what = For::session) const { return pick (longer, what, [this] (const Model& m) { return look (m); }); }
        /** False when it sat the exam and is below that half's marks, and the owner has not said to use it anyway. */
        bool offered (const Model&, For) const;
        /** While a model sits the exam it is the only one there is, and nobody else is answered. Empty: over. */
        void examine (const juce::String& id) { const juce::ScopedLock sl (lock); underExam = id; }
        juce::String examined() const { const juce::ScopedLock sl (lock); return underExam; }

        //==============================================================================
        // the folder and its files
        // (these ask the drive: worker threads only; the windows use seen())
        juce::File folder() const;                               // chosen, or found beside the app; none: File()
        bool folderWasFound() const;                             // found, not chosen
        Place look (const Model&) const;
        /** True when a question could be answered now (a model is there). */
        bool isSetUp() const;

        /** What the windows show, as last seen from the service's own thread: asking a drive that sleeps about a file can
            take seconds, and the interface never waits for that. */
        struct Seen
        {
            bool looked = false;                                 // false: nobody has looked yet
            juce::File folder;
            bool found = false, connected = false, setUp = false;
            juce::String answers;                                // the name of the model that would answer
            std::map<juce::String, Place> places;                // by model
            std::map<juce::String, std::pair<juce::String, double>> copies;
            juce::String loaded;                                 // the model in memory, by id
            EngineFacts facts;
        };
        Seen seen();
        /** Something changed: look again now, not at the next tick. */
        void lookAgain();
        /** A file the person has: kept only when its SHA-256 is one in the list. Empty, or what was wrong. */
        juce::String accept (const juce::File&, const Cancelled&, const Say&, juce::String* accepted = nullptr);

        /** Downloads a model into the folder, through the gate, going on from where an earlier try stopped; checked before it
            takes its name. Empty, "cancelled", or what was wrong. */
        juce::String download (const Model&, const Cancelled&, const Say&);

        // the copy on this Mac
        /** Makes the copy of a model now, if it is wanted and there is room. Empty, or why there is none. */
        juce::String copyNow (const Model&, const Cancelled&);
        void removeCopy (const Model&);
        juce::File copyOf (const Model& m) const { return hooks.localFolder.getChildFile (m.file); }
        /** The copy, in words for Settings, and how far along it is. */
        juce::String copyWords (const Model&, double& fraction) const;
        /** The copies wanted are made in the background from now on (a folder chosen, a model loaded). */
        void wantCopies() { copiesWanted = true; }

        //==============================================================================
        // the helper
        /** Loads a model (nothing to do when it is). Blocks; call it on a worker thread. Empty, or why not. */
        juce::String load (const Model&, const Cancelled&, const Say&);
        bool isLoaded();
        juce::String loadedModel() const { const juce::ScopedLock sl (lock); return loadedId; }
        void unload();
        /** Looks after it: unloads it when idle or when the session needs the memory, notices when it is gone. */
        void tick();
        Helper& helper() noexcept { return process; }
        EngineFacts engineFacts() const { const juce::ScopedLock sl (lock); return facts; }
        juce::String lastUnloaded() const { const juce::ScopedLock sl (lock); return whyUnloaded; }
        /** Where the state of having read the instructions is kept (LlmBeginning.h); on this Mac's own disk. */
        juce::File beginnings() const { return hooks.localFolder.getChildFile ("beginnings"); }
        /** Counts the times the engine was started: what it held before is gone. */
        int timesLoaded() const noexcept { return loads.load(); }
        juce::StringArray engineArguments (const Model&, const juce::File&, bool readOnce) const;

        /** While one of these lives, the helper is answering: it is not unloaded under it. */
        struct Answering
        {
            explicit Answering (Service& s) : service (s) { ++service.answering; }
            ~Answering() { service.touch(); --service.answering; }
            Service& service;
        };
        void touch() { lastUsed = now(); }
        /** Waits for the take to end, if that is what the setting says. False: stopped while waiting. */
        bool waitForTake (const Cancelled&, const Say&) const;
        /** Tonkori is closing: whatever is waiting stops, and the helper with it. */
        void shutDown();
        bool isClosing() const noexcept { return closing.load(); }

        const Hooks& given() const noexcept { return hooks; }

    private:
        juce::PropertiesFile& props;
        Hooks hooks;
        std::deque<std::vector<Model>> editions;                 // every list ever given out
        std::atomic<const std::vector<Model>*> known { nullptr };
        mutable juce::CriticalSection lock;                      // settings, facts, the copy's progress
        juce::CriticalSection loading;                           // one load or unload at a time
        Settings current;
        Helper process;
        juce::String loadedId, whyUnloaded;
        EngineFacts facts;
        bool loadedOnce = false;                                 // from a slow drive: not unloaded for being idle
        std::atomic<int> answering { 0 }, loads { 0 };
        std::atomic<juce::uint32> lastUsed { 0 };
        std::atomic<bool> closing { false }, copiesWanted { false };
        std::map<juce::String, std::pair<juce::String, double>> copies;   // by model: words, and how far

        const Model* pick (bool longer, For, const std::function<Place (const Model&)>& where) const;
        juce::String underExam;
        void look();                                             // the files, for seen(); twice a second at most
        Seen lastSeen;
        std::atomic<juce::uint32> askedAt { 0 };
        std::atomic<juce::uint32> lookedAt { 0 };

        struct Pass { juce::String problem, sha256; double seconds = 0; juce::int64 bytes = 0; double mbs() const { return seconds > 0 ? (double) bytes / 1.0e6 / seconds : 0; } };
        Pass readThrough (const juce::File&, bool hash, juce::OutputStream* copyTo, const Cancelled&, const std::function<void (juce::int64)>& progress, const Say& waiting) const;
        bool mustWait (const DriveFacts& modelDrive) const;
        juce::uint32 now() const { return hooks.clock ? hooks.clock() : juce::Time::getMillisecondCounter(); }
        juce::String start (const Model&, const juce::File&, bool readOnce, const Cancelled&, const Say&);
        void setCopy (const Model&, const juce::String& words, double fraction);
        void writeLicence (const Model&) const;

        enum class Mark { none, good, bad };
        Mark markOf (const juce::File&, const Model&) const;
        void mark (const juce::File&, const Model&, bool good);

        struct Keeper : juce::Thread
        {
            explicit Keeper (Service& s) : juce::Thread ("Tonkori LLM"), service (s) {}
            void run() override;
            Service& service;
        };
        std::unique_ptr<Keeper> keeper;

        JUCE_DECLARE_NON_COPYABLE (Service)
    };
}

#pragma once

#include <JuceHeader.h>
#include "ChelysPlayers.h"
#include "ChelysRoom.h"
#include <array>
#include <mutex>

/*  What Chelys plays from, kept once for all of its instances.

    A small set of each instrument's recordings is in the app, so it plays at once, on any Mac, in any session. The full ones
    (nine to thirty takes for each string instead of four, every short note several times over) are fetched once, when asked for,
    into ~/Library/Application Support/Tonkori DAW/Instruments/Chelys, each checked against its SHA-256 (docs/CHELYS.md). An
    instance that is open takes up the full set as soon as it is there.

    Recordings, bodies and rooms are made on the Workshop's thread, or where they are needed at once (a session being prepared,
    an export) there and then; the audio thread is only ever handed what is ready. */

namespace tonkori::chelys
{
    inline constexpr const char* kindNames[kinds] { "Violin", "Viola", "Cello", "Contrabass" };

    /** The full recordings of an instrument, as they are fetched. */
    struct Recordings { const char* file; juce::int64 bytes, unpacked; const char* sha256; };
    const Recordings& recordingsOf (Kind);
    /** The self-test fetches a small pack of its own in an instrument's place. */
    void setRecordingsForTest (Kind, const Recordings&);

    juce::File libraryFolder();
    void setLibraryFolderForTest (const juce::File&);          // none: back to the usual one
    /** Where an instrument's full recordings are once they are here. */
    juce::File fullBank (Kind);
    bool hasFull (Kind);

    /** Puts a pack back together: the bank, byte for byte, or nothing and why. */
    std::vector<std::uint8_t> unpack (juce::InputStream&, juce::String& why);
    std::shared_ptr<const Bank> smallBank (Kind);

    //==============================================================================
    /** Everything an instance plays with at one setting of it. Made off the audio thread, and never changed. */
    struct Sounds
    {
        std::shared_ptr<const Bank> bank;
        std::shared_ptr<const Bodies> bodies;
        std::shared_ptr<const HallTaps> room;          // none while the reverb is off
    };
    struct Wanted
    {
        Kind kind = cello; double rate = 48000.0, size = 0.0, width = 0.5; int room = -1;
        bool operator== (const Wanted&) const = default;
    };

    /** Who is served by the Workshop: an instance of the instrument. */
    struct Client { virtual ~Client() = default; /** Sees to what has changed. Any thread but the audio thread. */ virtual void serve() = 0; };

    class Workshop : private juce::Thread, private juce::DeletedAtShutdown
    {
    public:
        static Workshop& get();
        ~Workshop() override;

        void join (Client*);
        void leave (Client*);
        /** Makes it, or finds it made. */
        std::shared_ptr<const Sounds> make (const Wanted&);
        /** One of the rooms, made or found made: every instrument that plays in it plays in the same one. */
        std::shared_ptr<const HallTaps> room (int which, double rate);
        /** Lets go of what nobody plays with any more. (While a string instrument is open this is seen to.) */
        void tidyUp() { tidy (false); }
        /** Goes up each time an instrument's full recordings have come or gone. */
        int generation() const noexcept { return changes.load(); }

        //==========================================================================
        // Fetching (the window asks; one at a time, in the order asked for)
        enum class State { none, waiting, fetching, checking, here, failed };
        struct Seen { State state = State::none; double part = 0.0, secondsLeft = -1.0; juce::String why; };
        Seen seen (Kind) const;
        void fetch (Kind);
        void cancel (Kind);
        /** Deletes the full recordings; the small set plays on. */
        bool remove (Kind);

    private:
        Workshop();
        void run() override;
        void tidy (bool all);
        std::shared_ptr<const HallTaps> roomHere (int which, double rate);         // (with `making` held)
        void fetchOne (Kind);

        template <typename T> struct Kept { juce::String key; std::shared_ptr<const T> what; juce::uint32 used = 0; };
        template <typename T, typename Make> std::shared_ptr<const T> find (std::vector<Kept<T>>&, const juce::String& key, Make&&);

        std::mutex making, joining; std::vector<Client*> clients; juce::uint32 lastClient = 0;
        std::vector<Kept<Bank>> banks; std::vector<Kept<Bodies>> bodies; std::vector<Kept<HallTaps>> rooms;
        std::atomic<int> changes { 0 };

        struct Fetcher : juce::Thread { explicit Fetcher (Workshop& w) : juce::Thread ("Chelys recordings"), shop (w) {} void run() override; Workshop& shop; } fetcher { *this };
        mutable std::mutex asking; std::array<Seen, kinds> states; std::vector<Kind> queue; std::array<std::atomic<bool>, kinds> stop {};
    };
}

#pragma once

#include "WindPlayers.h"
#include "../chelys/ChelysLibrary.h"

/*  What the wind instruments play from, kept once for all of their instances, as the strings' is (chelys/ChelysLibrary.h): a small
    set of each recorded instrument in the app, the full ones fetched once when asked for, into ~/Library/Application Support/
    Tonkori DAW/Instruments/Donax, or Charonia for the brass, each checked against its SHA-256. The rooms are the strings' own. */

namespace tonkori::winds
{
    inline constexpr const char* boreNames[bores] { "Flute", "Oboe", "Clarinet", "Bassoon", "Horn", "Trumpet", "Trombone", "Tuba" };
    inline bool isBrass (Bore k) noexcept { return k >= horn; }

    using chelys::Recordings; using chelys::Client; using chelys::Hall; using chelys::HallTaps; using chelys::rooms; using chelys::numRooms;
    const Recordings& recordingsOf (Bore);
    void setRecordingsForTest (Bore, const Recordings&);

    juce::File libraryFolder (bool brass);
    void setLibraryFolderForTest (const juce::File&);
    juce::File fullBank (Bore);
    bool hasFull (Bore);
    std::shared_ptr<const Bank> smallBank (Bore);

    /** Everything an instance plays with at one setting of it. Made off the audio thread, and never changed. */
    struct Sounds
    {
        std::shared_ptr<const Bank> bank;
        std::shared_ptr<const Voices> voices;
        std::shared_ptr<const HallTaps> room;          // none while the reverb is off
        int instrument = 1;
    };
    struct Wanted
    {
        int instrument = 1; double rate = 48000.0, width = 0.5; int room = -1;
        bool operator== (const Wanted&) const = default;
    };

    class Workshop : private juce::Thread, private juce::DeletedAtShutdown
    {
    public:
        static Workshop& get();
        ~Workshop() override;

        void join (Client*);
        void leave (Client*);
        std::shared_ptr<const Sounds> make (const Wanted&);
        int generation() const noexcept { return changes.load(); }

        enum class State { none, waiting, fetching, checking, here, failed };
        struct Seen { State state = State::none; double part = 0.0, secondsLeft = -1.0; juce::String why; };
        Seen seen (Bore) const;
        void fetch (Bore);
        void cancel (Bore);
        bool remove (Bore);

    private:
        Workshop();
        void run() override;
        void tidy (bool all);
        void fetchOne (Bore);

        template <typename T> struct Kept { juce::String key; std::shared_ptr<const T> what; juce::uint32 used = 0; };
        template <typename T, typename Make> std::shared_ptr<const T> find (std::vector<Kept<T>>&, const juce::String& key, Make&&);

        std::mutex making, joining; std::vector<Client*> clients;
        std::vector<Kept<Bank>> banks; std::vector<Kept<Voices>> voices;
        std::atomic<int> changes { 0 };

        struct Fetcher : juce::Thread { explicit Fetcher (Workshop& w) : juce::Thread ("Wind recordings"), shop (w) {} void run() override; Workshop& shop; } fetcher { *this };
        mutable std::mutex asking; std::array<Seen, bores> states; std::vector<Bore> queue; std::array<std::atomic<bool>, bores> stop {};
    };
}

#pragma once

#include "../Awake.h"
#include "Librarian.h"

/*  Looks after the library in the background: it reads in what is new and learns its meaning (Librarian::tend), always behind
    the session. Once at the start, and whenever something was added; every ten seconds while the Library page is open, where
    a manual just saved is waited for; every five minutes while a window that uses the library is; and otherwise not at all,
    so that the drive can sleep. And it tells the windows how things stand without their ever asking that drive. */

namespace tonkori::llm
{
    class LibraryKeeper : private juce::Thread
    {
    public:
        explicit LibraryKeeper (std::shared_ptr<Librarian> l, int everyMs = 10000) : juce::Thread ("Tonkori library"), librarian (std::move (l)), every (everyMs) { startThread (juce::Thread::Priority::background); }
        ~LibraryKeeper() override { stop(); }
        void stop() { signalThreadShouldExit(); notify(); stopThread (20000); }

        const std::shared_ptr<Librarian> librarian;

        /** Something was added, or a drive came: now, and not at the next round. */
        void wake() { woken = true; notify(); }
        /** Called by a window while it shows. `closely`: the Library page. */
        void watch (bool closely) { (closely ? closeAt : watchedAt) = juce::jmax (1u, juce::Time::getMillisecondCounter()); }

        struct Seen
        {
            bool looked = false, connected = false;                  // connected: the library's drive
            juce::File library;
            std::map<juce::String, Shelves::State> shelves;
            std::vector<BookFolder::Item> yours, manuals;
            std::vector<Installed> programs;
            std::vector<Carried> carried;                            // manuals that programs brought, not in the library yet
            int notes = 0, passages = 0;                             // passages: whose meaning is known
            bool meaning = false;                                    // the search model is there
        };
        Seen seen() const { const juce::ScopedLock sl (lock); return last; }
        /** What it is doing; empty: nothing. */
        juce::String doing (double& fraction) const { const juce::ScopedLock sl (lock); fraction = how; return line; }
        /** A download, or anything else that takes the reader for a while, shows its line here too. */
        void say (const juce::String& l, double f) { const juce::ScopedLock sl (lock); line = l; how = f; }

        /** Looks at how things stand, now, on the caller's thread (never the interface's). */
        void look()
        {
            Seen s;
            auto& l = *librarian;
            s.library = l.shelves.library();
            s.connected = s.library != juce::File() && s.library.getParentDirectory().isDirectory();
            for (auto& r : l.shelves.list()) s.shelves[r.id] = l.shelves.state (r);
            s.yours = l.yours.items(); s.manuals = l.manuals.items();
            s.programs = l.programs();
            for (auto& c : carriedManuals (s.programs, l.manuals.table()))
            {
                bool have = false;
                for (auto& m : s.manuals) have = have || m.file == c.file.getFileName();
                if (! have) s.carried.push_back (c);
            }
            s.notes = (int) l.notebook.all().size();
            s.meaning = l.meaning.isThere();
            for (auto& i : l.reader.indexes()) s.passages += l.meaning.known (i);
            s.looked = true;
            const juce::ScopedLock sl (lock);
            last = std::move (s);
        }

    private:
        const int every;
        mutable juce::CriticalSection lock;
        Seen last;
        juce::String line;
        double how = -1.0;
        std::atomic<bool> woken { false };
        std::atomic<juce::uint32> watchedAt { 0 }, closeAt { 0 };
        bool isWatched (const std::atomic<juce::uint32>& at) const { const auto t = at.load(); return t != 0 && juce::Time::getMillisecondCounter() - t < 3000; }

        void run() override
        {
            wait (juce::jmin (1500, every * 10));                     // the app comes first
            auto sessionFirst = [this] { const auto& h = librarian->given(); return (h.driveIsBusy && h.driveIsBusy()) || (h.rolling && h.rolling()); };
            while (! threadShouldExit())
            {
                woken = false;
                bool waited = sessionFirst();
                look();
                {
                    std::unique_ptr<Awake> awake;                    // from the first thing there is to do until the last: hours, for a big shelf's meaning
                    librarian->tend ([this] { return threadShouldExit(); }, [&] (const juce::String& l, double f) { if (awake == nullptr) awake = std::make_unique<Awake> ("Tonkori: the library"); say (l, f); });
                }
                if (threadShouldExit()) return;
                waited = waited || sessionFirst();                   // cut short for the session: gone on with when it stops
                say ({}, -1.0);
                look();
                bool saving = false;                                 // a file still being saved into its folder is waited for
                for (auto& i : librarian->manuals.items()) saving = saving || i.problem == "Still being saved.";
                for (auto& i : librarian->yours.items()) saving = saving || i.problem == "Still being saved.";
                for (int passed = 0; ! threadShouldExit() && ! woken;)
                {
                    const int step = juce::jmin (every, 1000);
                    wait (step);
                    passed += step;
                    librarian->reader.tidy();
                    if (passed < every) continue;
                    if (((waited || saving) && ! sessionFirst()) || isWatched (closeAt) || (isWatched (watchedAt) && passed >= every * 30)) break;
                }
            }
        }
    };
}

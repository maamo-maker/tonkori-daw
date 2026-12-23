#pragma once

#include "Librarian.h"

/*  Looks after the library in the background: once at the start, whenever something was added, and every half minute after
    that, it reads in what is new and learns its meaning (Librarian::tend), always behind the session. And it tells the
    windows how things stand without their ever asking a drive, which may be asleep. */

namespace tonkori::llm
{
    class LibraryKeeper : private juce::Thread
    {
    public:
        explicit LibraryKeeper (std::shared_ptr<Librarian> l, int everyMs = 30000) : juce::Thread ("Tonkori library"), librarian (std::move (l)), every (everyMs) { startThread (juce::Thread::Priority::background); }
        ~LibraryKeeper() override { stop(); }
        void stop() { signalThreadShouldExit(); notify(); stopThread (20000); }

        const std::shared_ptr<Librarian> librarian;

        /** Something was added, or a drive came: now, and not at the next round. */
        void wake() { woken = true; notify(); }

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

        void run() override
        {
            wait (1500);                                             // the app comes first
            while (! threadShouldExit())
            {
                woken = false;
                look();
                librarian->tend ([this] { return threadShouldExit(); }, [this] (const juce::String& l, double f) { say (l, f); });
                if (threadShouldExit()) return;
                say ({}, -1.0);
                look();
                librarian->reader.tidy();
                if (! woken) wait (every);
            }
        }
    };
}

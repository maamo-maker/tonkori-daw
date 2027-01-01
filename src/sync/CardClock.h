#pragma once

#include <atomic>

/*  Time as the sound card counts it, for comparing what comes in on it with what goes out.

    A card's blocks follow each other without a gap, but the audio thread is not always there when one is ready: on a busy
    machine it wakes late, and then runs what is overdue back to back. By the wall clock those blocks came late, or all at
    once; by the card, each is one block after the one before. LTC read from the input and the transport's audible position
    both step with the blocks, so by the card's time they compare exactly, however late the thread was. By the wall clock
    the timecode (an average over half a second of readings, each as late as its block) lagged the position (as of the
    newest block, the least late), and the chase moved a transport that was right: up to 43 ms off, and still moving. A move
    is aimed by it too: it takes effect with the next block, which begins at end(), whenever the thread comes to run it.

    block() on the audio thread, end() and at() on any other. All in seconds. */
namespace tonkori::sync
{
    class CardClock
    {
    public:
        /** A block of this length has come, at this time by the wall clock. Returns the card's time at its end. */
        double block (double wall, double length)
        {
            // after a stop the count goes on from where the wall clock has taken it (at() has said so meanwhile)
            if (restart.exchange (false, std::memory_order_relaxed) || wall - lastWall > longestGap) card = started ? at (wall) : wall;
            else card += length;
            started = true;
            lastWall = wall;
            offset.store (card - wall, std::memory_order_relaxed);
            ended.store (card, std::memory_order_relaxed);
            return card;
        }

        /** The card's time now: as of its last block, and the time since. */
        double at (double wall) const { return wall + offset.load (std::memory_order_relaxed); }

        /** The card's time at the end of its last block, which is where its next one begins. */
        double end() const { return ended.load (std::memory_order_relaxed); }

        /** The card is about to start, perhaps at another rate or as another card. */
        void aboutToStart() { restart.store (true, std::memory_order_relaxed); }

    private:
        static constexpr double longestGap = 0.5;       // (as long as the chase plays on without timecode)
        double card = 0, lastWall = 0;
        bool started = false;
        std::atomic<bool> restart { true };
        std::atomic<double> offset { 0.0 }, ended { 0.0 };
    };
}

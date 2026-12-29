#pragma once

#include <atomic>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

/*  A few threads that share one piece of work at a time and wait between pieces: long offline passes (cleaning stems,
    tracking pitch) cut each stretch of audio into parts, run them, and join before the next stretch. Never used on the
    audio thread. */
namespace tonkori
{
    class Crew
    {
    public:
        /** `threads` in all, the caller's own included (0: one for each core, at most eight). */
        explicit Crew (int threads = 0)
        {
            if (threads <= 0) threads = (int) std::min (8u, std::max (1u, std::thread::hardware_concurrency()));
            for (int t = 1; t < threads; ++t) helpers.emplace_back ([this] { serve(); });
        }

        ~Crew()
        {
            { const std::lock_guard<std::mutex> l (lock); leaving = true; }
            wake.notify_all();
            for (auto& h : helpers) h.join();
        }

        Crew (const Crew&) = delete;
        Crew& operator= (const Crew&) = delete;

        int size() const { return (int) helpers.size() + 1; }

        /** Runs part (0) ... part (count - 1), several at a time, and returns when all are done. What a part throws (no
            memory left, say) is thrown again here, on the caller's thread, once the others have stopped. */
        void run (int count, const std::function<void (int)>& part)
        {
            if (count <= 0) return;
            {
                const std::lock_guard<std::mutex> l (lock);
                work = &part; total = count; next = 0; busy = (int) helpers.size(); trouble = nullptr;
                ++round;
            }
            wake.notify_all();
            take();
            std::unique_lock<std::mutex> l (lock);
            done.wait (l, [this] { return busy == 0; });
            work = nullptr;
            if (trouble != nullptr) std::rethrow_exception (trouble);
        }

    private:
        void take()
        {
            for (int i; (i = next.fetch_add (1)) < total;)
            {
                try { (*work) (i); }
                catch (...)
                {
                    const std::lock_guard<std::mutex> l (lock);
                    if (trouble == nullptr) trouble = std::current_exception();
                    next = total;
                }
            }
        }

        void serve()
        {
            for (unsigned long seen = 0;;)
            {
                {
                    std::unique_lock<std::mutex> l (lock);
                    wake.wait (l, [&] { return leaving || round != seen; });
                    if (leaving) return;
                    seen = round;
                }
                take();
                const std::lock_guard<std::mutex> l (lock);
                if (--busy == 0) done.notify_one();
            }
        }

        std::vector<std::thread> helpers;
        std::mutex lock;
        std::condition_variable wake, done;
        const std::function<void (int)>* work = nullptr;
        std::atomic<int> next { 0 };
        int total = 0, busy = 0;
        unsigned long round = 0;
        bool leaving = false;
        std::exception_ptr trouble;
    };
}

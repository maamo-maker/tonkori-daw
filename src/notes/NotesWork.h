#pragma once

#include "notes/EditedAudio.h"
#include "engine/Resample.h"

/*  The note editor's work in the background: who asked for what, and the sound the edits make, ready to be played (no UI and no
    plug-in code: tested headless). */
namespace tonkori::notes
{
    /** The threads that find the notes and make the edits' sound, shared by every clip. A job belongs to somebody, who can stop his
        own and nobody else's. (Each clip that went emptied the whole queue: another clip's analysis was dropped with it, for good.) */
    class Worker : public juce::ThreadPool
    {
    public:
        explicit Worker (int threads = 2) : ThreadPool (juce::ThreadPoolOptions{}.withNumberOfThreads (threads).withThreadName ("Tonkori Notes")) {}

        void add (const void* owner, std::function<void()> work) { addJob (new Job (owner, std::move (work)), true); }

        /** Stops what is this owner's, and waits for it. */
        bool stop (const void* owner)
        {
            struct Mine : JobSelector
            {
                const void* who;
                bool isJobSuitable (juce::ThreadPoolJob* j) override { auto* job = dynamic_cast<Job*> (j); return job != nullptr && job->owner == who; }
            } mine;
            mine.who = owner;
            return removeAllJobs (true, 10000, &mine);
        }

        /** For the job that asks: false once it is to stop (its clip closed, the plug-in going). */
        static bool goingOn()
        {
            auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob();
            return job == nullptr || ! job->shouldExit();
        }

    private:
        struct Job final : juce::ThreadPoolJob
        {
            Job (const void* o, std::function<void()> w) : ThreadPoolJob ("Tonkori Notes"), owner (o), work (std::move (w)) {}
            JobStatus runJob() override { work(); return jobHasFinished; }
            const void* owner;
            std::function<void()> work;
        };
    };

    //==============================================================================
    /** A recording at another rate than its own. The parts are worked out where they lie in the whole, so a stretch of it done by
        itself is the same, sample for sample, as when all of it is done. */
    class AtRate
    {
    public:
        AtRate (double from, double to) : ok (r.prepare ((int) std::lround (from), (int) std::lround (to), 1)), wide (r.reach())
        {
            const auto a = (juce::int64) std::lround (from), b = (juce::int64) std::lround (to), g = std::gcd (a, b);
            M = a / g; L = b / g;
        }
        bool can() const { return ok; }
        juce::int64 length (juce::int64 n) const { return r.outputLength (n); }

        /** The samples there that the samples [a, z) here have a say in. */
        juce::Range<juce::int64> touched (juce::Range<juce::int64> here, juce::int64 all) const
        {
            const auto a = juce::jmax ((juce::int64) 0, ((here.getStart() - wide) * L) / M - 1), z = juce::jmin (length (all), ((here.getEnd() + wide) * L) / M + 2);
            return { a, juce::jmax (a, z) };
        }

        /** Hands on samples `where` (at the new rate) of the audio `get` reads (at its own), a few thousand at a time. */
        bool run (juce::Range<juce::int64> where, int channels, juce::int64 all, const std::function<bool (juce::int64, int, juce::AudioBuffer<float>&)>& get,
                  const std::function<bool (juce::int64, const juce::AudioBuffer<float>&, int)>& put, const KeepGoing& keepGoing) const
        {
            if (! ok) return false;
            // from a sample of the source that a sample of the result lies on, far enough before the first one wanted
            const auto first = juce::jmax ((juce::int64) 0, (where.getStart() * M) / L - wide) / M;
            src::Resampler s;
            if (! s.prepare ((int) M, (int) L, channels)) return false;
            constexpr int piece = 16384;
            juce::AudioBuffer<float> b (channels, piece);
            std::vector<std::vector<float>> out ((size_t) channels);
            auto at = first * L;                                // the result's sample that comes out next
            const auto hand = [&]
            {
                const auto n = (juce::int64) out[0].size();
                const auto a = juce::jmax (at, where.getStart()), z = juce::jmin (at + n, where.getEnd());
                bool went = true;
                if (z > a)
                {
                    std::vector<float*> p;
                    for (auto& v : out) p.push_back (v.data() + (a - at));
                    went = put (a, juce::AudioBuffer<float> (p.data(), channels, (int) (z - a)), (int) (z - a));
                }
                at += n;
                for (auto& v : out) v.clear();
                return went;
            };
            for (auto pos = first * M; pos < all && at < where.getEnd(); pos += piece)
            {
                if (keepGoing && ! keepGoing()) return false;
                const int n = (int) juce::jmin ((juce::int64) piece, all - pos);
                if (! get (pos, n, b)) return false;
                s.process (b.getArrayOfReadPointers(), n, out);
                if (! hand()) return false;
            }
            if (at < where.getEnd()) { s.finish (out); if (! hand()) return false; }
            return true;
        }

        /** All of it, into a working file of its own. */
        static std::shared_ptr<DiskAudio> whole (const DiskAudio& a, double rate, const KeepGoing& keepGoing = {}, juce::String* why = nullptr)
        {
            const AtRate c (a.getRate(), rate);
            if (! c.can()) { if (why != nullptr) *why = "It cannot be played at this session's sample rate"; return {}; }
            auto to = DiskAudio::create (a.getNumChannels(), c.length (a.getNumSamples()), rate, why);
            if (to == nullptr) return {};
            bool full = false;
            const bool went = c.run ({ 0, to->getNumSamples() }, a.getNumChannels(), a.getNumSamples(), [&a] (juce::int64 at, int n, juce::AudioBuffer<float>& b) { return a.read (at, n, b); },
                                     [&] (juce::int64 at, const juce::AudioBuffer<float>& b, int n) { full = ! to->write (at, b, 0, n); return ! full; }, keepGoing);
            if (full && why != nullptr) *why = "The Mac's own disk is full";
            return went ? to : nullptr;
        }

        /** An edited recording: `source` is all of it unedited at the new rate, and only what the edits change is worked out. */
        static std::shared_ptr<const EditedAudio> edited (const EditedAudio* e, std::shared_ptr<const DiskAudio> source, const KeepGoing& keepGoing = {}, juce::String* why = nullptr)
        {
            Editing out (source, why);
            if (! out.ok()) return {};
            if (e != nullptr)
            {
                const AtRate c (e->getRate(), source->getRate());
                std::vector<juce::Range<juce::int64>> there;
                for (auto& r : e->where())
                {
                    const auto t = c.touched (r, e->getNumSamples());
                    if (! there.empty() && t.getStart() <= there.back().getEnd()) there.back().setEnd (juce::jmax (there.back().getEnd(), t.getEnd()));
                    else there.push_back (t);
                }
                for (auto& t : there)
                    if (! c.run (t, e->getNumChannels(), e->getNumSamples(), [e] (juce::int64 at, int n, juce::AudioBuffer<float>& b) { return e->read (at, n, b); },
                                 [&out] (juce::int64 at, const juce::AudioBuffer<float>& b, int n) { return out.write (at, b, 0, n); }, keepGoing))
                    {
                        if (! out.ok() && why != nullptr) *why = "The Mac's own disk is full";
                        return {};
                    }
            }
            return out.finish();
        }

    private:
        src::Resampler r;
        bool ok;
        juce::int64 wide, M = 1, L = 1;
    };

    //==============================================================================
    /** The sound of a clip's edits: asked for anew at each edit, made in the background, and played from once it is there. What
        plays in time takes what there is; an export waits for the last edit's (it took what there was too: the sound without the
        edits, when it was begun straight after one, or straight after a session was opened). */
    class SoundOfEdits
    {
    public:
        /** Makes it. Null: nothing is edited, or it was stopped, or, with a reason, it cannot be. */
        using Make = std::function<std::shared_ptr<const EditedAudio> (const KeepGoing&, juce::String& why)>;

        /** Any thread. What was being made for an earlier edit stops. */
        void ask (Make m)
        {
            const juce::ScopedLock sl (lock);
            making = std::move (m);
            ++asked;
        }

        /** Makes what was asked for last, unless it is there or somebody is at it. True when something new is there to be heard.
            Any thread but the audio thread. */
        bool make (const KeepGoing& outer = {})
        {
            bool news = false;
            for (;;)
            {
                Make m;
                int n;
                {
                    const juce::ScopedLock sl (lock);
                    if (busy || done == asked) return news;
                    m = making; n = asked; busy = true;
                }
                juce::String why;
                const auto goingOn = [&] { ++beats; return asked == n && (! outer || outer()); };
                auto s = m != nullptr && goingOn() ? m (goingOn, why) : nullptr;
                if (s != nullptr && asked == n) s->ready ((juce::int64) (lastPlayed * s->getRate()));
                const juce::ScopedLock sl (lock);
                busy = false;
                if (outer && ! outer()) return news;            // stopped before its end: it is still to be made
                if (asked != n) continue;                       // a later edit: its sound instead
                auto old = std::move (s);
                {
                    const juce::SpinLock::ScopedLockType spin (playing);
                    std::swap (old, now);
                }
                if (old != nullptr) replaced.push_back (std::move (old));
                letGo();
                reason = why;
                done = n;
                news = true;
            }
        }

        /** True while the last edit is not to be heard yet. */
        bool behind() const { return done != asked; }

        bool wasAsked() const { return asked != 0; }

        /** Goes on counting while something is being made. */
        int getBeats() const { return beats; }

        /** Audio thread: what there is to be played, or null for the source as it is. */
        std::shared_ptr<const EditedAudio> get() const
        {
            const juce::SpinLock::ScopedLockType spin (playing);
            return now;
        }

        /** Why the edits are not heard, or empty. */
        juce::String problem() const { const juce::ScopedLock sl (lock); return reason; }

        /** Not on the audio thread: lets go of sounds that were replaced once it is done with them. */
        void tidy() { const juce::ScopedLock sl (lock); letGo(); }

        /** Where the audio thread last played this (seconds of the source): a new version of it is read in there first. */
        std::atomic<double> lastPlayed { 0.0 };

    private:
        void letGo() { replaced.erase (std::remove_if (replaced.begin(), replaced.end(), [] (auto& r) { return r.use_count() == 1; }), replaced.end()); }

        juce::CriticalSection lock;
        mutable juce::SpinLock playing;
        Make making;
        std::shared_ptr<const EditedAudio> now;
        std::vector<std::shared_ptr<const EditedAudio>> replaced;
        juce::String reason;
        std::atomic<int> asked { 0 }, done { 0 }, beats { 0 };
        bool busy = false;
    };
}

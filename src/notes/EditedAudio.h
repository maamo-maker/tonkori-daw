#pragma once

#include "util/DiskAudio.h"
#include <map>

namespace tonkori::notes
{
    /** Asked many times during long work: false stops it. */
    using KeepGoing = std::function<bool()>;

    /** What the edits of a clip change of its audio, and nothing else: the changed stretches lie in a working file as long as the
        source, everything between them is the source itself, bit for bit. (Before, each edit made a copy of the whole recording
        in memory.) Once made it does not change: the audio thread plays from it. */
    class EditedAudio
    {
    public:
        using Range = juce::Range<juce::int64>;

        EditedAudio (std::shared_ptr<const DiskAudio> original, std::shared_ptr<DiskAudio> changed) : source (std::move (original)), edited (std::move (changed)) {}

        int getNumChannels() const        { return source->getNumChannels(); }
        juce::int64 getNumSamples() const { return source->getNumSamples(); }
        double getRate() const            { return source->getRate(); }
        const std::vector<Range>& where() const { return ranges; }

        /** Not for the audio thread: it may wait for the disk. Outside is silence. */
        bool read (juce::int64 start, int n, juce::AudioBuffer<float>& to, int into = 0) const
        {
            return each (start, n, [&] (const DiskAudio& a, juce::int64 at, int count)
            {
                juce::AudioBuffer<float> part (to.getArrayOfWritePointers(), to.getNumChannels(), into + (int) (at - start), count);
                return a.read (at, count, part);
            }, [&] (juce::int64 at, int count) { to.clear (into + (int) (at - start), count); });
        }

        /** Audio thread: adds channel `sc` to `to`. */
        void add (float* to, int sc, juce::int64 start, int n) const noexcept
        {
            each (start, n, [&] (const DiskAudio& a, juce::int64 at, int count)
            {
                for (int i = 0; i < count; ++i) to[at - start + i] += a.sample (sc, at + i);
                return true;
            }, [] (juce::int64, int) {});
        }

        /** Audio thread: this is being played from here on. */
        void playing (juce::int64 from) const noexcept { source->playing (from); edited->playing (from); }
        void ready (juce::int64 from) const { source->ready (from); edited->ready (from); }

    private:
        friend class Editing;

        /** The stretches of [start, start + n) in order, each from where it is to be read. */
        template <typename Use, typename Outside>
        bool each (juce::int64 start, int n, Use&& use, Outside&& outside) const
        {
            const auto end = start + n, last = getNumSamples();
            auto at = start;
            if (at < 0) { const auto z = juce::jmin (end, (juce::int64) 0); outside (at, (int) (z - at)); at = z; }
            // the first changed stretch that ends after `at`
            auto r = std::upper_bound (ranges.begin(), ranges.end(), at, [] (juce::int64 x, const Range& q) { return x < q.getEnd(); });
            while (at < juce::jmin (end, last))
            {
                const bool inside = r != ranges.end() && at >= r->getStart();
                const auto z = juce::jmin (end, last, inside ? r->getEnd() : r != ranges.end() ? r->getStart() : last);
                if (! use (inside ? *edited : *source, at, (int) (z - at))) return false;
                at = z;
                if (inside && at >= r->getEnd()) ++r;
            }
            if (at < end) outside (at, (int) (end - at));
            return true;
        }

        std::shared_ptr<const DiskAudio> source;
        std::shared_ptr<DiskAudio> edited;
        std::vector<Range> ranges;
    };

    /** Makes one. */
    class Editing
    {
    public:
        /** `ok()` is false, and `why` says it, when the disk has no room. */
        explicit Editing (std::shared_ptr<const DiskAudio> source, juce::String* why = nullptr)
            : from (std::move (source)), to (DiskAudio::create (from->getNumChannels(), from->getNumSamples(), from->getRate(), why)) {}

        bool ok() const { return to != nullptr && ! failed; }
        const DiskAudio& source() const { return *from; }

        /** The audio with the changes made so far. */
        bool read (juce::int64 start, int n, juce::AudioBuffer<float>& b)
        {
            if (! from->read (start, n, b)) return bad();
            for (auto it = after (start); it != done.end() && it->first < start + n; ++it)
            {
                const auto a = juce::jmax (start, it->first), z = juce::jmin (start + n, it->second);
                juce::AudioBuffer<float> part (b.getArrayOfWritePointers(), b.getNumChannels(), (int) (a - start), (int) (z - a));
                if (z > a && ! to->read (a, (int) (z - a), part)) return bad();
            }
            return true;
        }

        /** A changed stretch. */
        bool write (juce::int64 start, const juce::AudioBuffer<float>& b, int first, int n)
        {
            if (n <= 0) return true;
            if (! to->write (start, b, first, n)) return bad();
            auto a = start, z = start + n;
            auto it = after (start - 1);
            while (it != done.end() && it->first <= z) { a = juce::jmin (a, it->first); z = juce::jmax (z, it->second); it = done.erase (it); }
            done[a] = z;
            return true;
        }

        bool changed() const { return ! done.empty(); }

        std::shared_ptr<const EditedAudio> finish()
        {
            if (! ok()) return {};
            auto e = std::make_shared<EditedAudio> (from, to);
            for (auto& [a, z] : done) e->ranges.push_back ({ a, z });
            return e;
        }

    private:
        bool bad() { failed = true; return false; }
        /** The first changed stretch that ends after x. */
        std::map<juce::int64, juce::int64>::iterator after (juce::int64 x)
        {
            auto it = done.upper_bound (x);
            if (it != done.begin()) if (auto p = std::prev (it); p->second > x) return p;
            return it;
        }

        std::shared_ptr<const DiskAudio> from;
        std::shared_ptr<DiskAudio> to;
        std::map<juce::int64, juce::int64> done;          // start, end: apart from each other
        bool failed = false;
    };

    /** Small reads forwards out of a file, a few thousand samples at a time underneath. */
    class Glide
    {
    public:
        explicit Glide (const DiskAudio& a) : audio (a), held (a.getNumChannels(), 32768) {}
        /** Pointers to n samples from `start` on, or null when they cannot be read. */
        const float* const* at (juce::int64 start, int n)
        {
            if (start < from || start + n > from + count)
            {
                if (held.getNumSamples() < n) held.setSize (held.getNumChannels(), n);
                from = start; count = held.getNumSamples();
                if (! audio.read (from, count, held)) { count = 0; return nullptr; }
            }
            p.resize ((size_t) held.getNumChannels());
            for (int c = 0; c < held.getNumChannels(); ++c) p[(size_t) c] = held.getReadPointer (c, (int) (start - from));
            return p.data();
        }

    private:
        const DiskAudio& audio;
        juce::AudioBuffer<float> held;
        juce::int64 from = 0;
        int count = 0;
        std::vector<const float*> p;
    };

    /** Audio that is in memory, in a working file (for the self-tests, and short sounds). */
    inline std::shared_ptr<DiskAudio> onDisk (const juce::AudioBuffer<float>& b, double rate, juce::String* why = nullptr)
    {
        auto a = DiskAudio::create (b.getNumChannels(), b.getNumSamples(), rate, why);
        return a != nullptr && (b.getNumSamples() == 0 || a->write (0, b, 0, b.getNumSamples())) ? a : nullptr;
    }
}

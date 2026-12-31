#pragma once

#include "util/AudioPull.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

/*  Audio that has to be there from end to end (a reference recording, what Tonkori Notes plays) without being held in memory:
    it lies in a working file on the Mac's own disk and is played from there as the engine plays every clip, mapped, with the
    next seconds of it read ahead by a thread of its own. The file has no name: nothing of it is left behind, whatever happens to
    the app. (Before: a two-hour recording took 2.6 GB of memory, twice while it was loaded.) */
namespace tonkori
{
    class DiskAudio
    {
    public:
        /** Room for `length` samples of `channels` channels, all silence. Null, and why, when the disk has no room. */
        static std::shared_ptr<DiskAudio> create (int channels, juce::int64 length, double rate, juce::String* why = nullptr)
        {
            const auto fail = [why] (const juce::String& s) { if (why != nullptr) *why = s; return std::shared_ptr<DiskAudio>(); };
            if (channels < 1 || length < 0) return fail ("There is no audio in it");
            const auto bytes = juce::jmax ((juce::int64) 1, length) * channels * (juce::int64) sizeof (float);
            const auto folder = folderFor();
            const auto free = freeSpace() ? freeSpace() (folder) : folder.getBytesFreeOnVolume();
            if (free < bytes + spare)
                return fail ("It needs " + juce::File::descriptionOfSizeInBytes (bytes + spare) + " free on the Mac's own disk, which has " + juce::File::descriptionOfSizeInBytes (juce::jmax ((juce::int64) 0, free)));
            static std::atomic<int> made { 0 };
            const auto file = folder.getChildFile (".tonkori-audio-" + juce::String ((int) ::getpid()) + "-" + juce::String (++made));
            const auto path = file.getFullPathName();
            const int fd = ::open (path.toRawUTF8(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
            if (fd < 0) return fail ("A working file could not be made in " + folder.getFullPathName());
            ::unlink (path.toRawUTF8());
            void* at = ::ftruncate (fd, (off_t) bytes) == 0 ? ::mmap (nullptr, (size_t) bytes, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
            if (at == MAP_FAILED) { ::close (fd); return fail ("A working file could not be made in " + folder.getFullPathName()); }
            return std::shared_ptr<DiskAudio> (new DiskAudio (fd, (const float*) at, (size_t) bytes, channels, length, rate));
        }

        /** Audio that lies in a WAV file of 32-bit floats, as it is there: to be read, or `toWrite` to be changed in place. Null when it
            is not such a file. (Not to be played from: sample() is not for it.) */
        static std::shared_ptr<DiskAudio> onFile (const juce::File& file, bool toWrite)
        {
            const int fd = ::open (file.getFullPathName().toRawUTF8(), (toWrite ? O_RDWR : O_RDONLY) | O_CLOEXEC);
            if (fd < 0) return {};
            const auto wav = layoutOf (fd);
            if (wav.channels < 1) { ::close (fd); return {}; }
            return std::shared_ptr<DiskAudio> (new DiskAudio (fd, nullptr, 0, wav.channels, wav.samples, wav.rate, wav.at));
        }

        /** Audio read by somebody else: `get` is asked for samples that are inside, from one thread at a time. (Not to be played from.) */
        static std::shared_ptr<DiskAudio> from (int channels, juce::int64 length, double rate, std::function<bool (juce::int64, int, juce::AudioBuffer<float>&, int)> get)
        {
            auto a = std::shared_ptr<DiskAudio> (new DiskAudio (-1, nullptr, 0, channels, length, rate));
            a->reader = std::move (get);
            return a;
        }

        /** Not on the audio thread: it may wait a moment for the reading ahead. */
        ~DiskAudio() { ahead->remove (*this); if (data != nullptr) ::munmap ((void*) data, mapped); if (handle >= 0) ::close (handle); }
        DiskAudio (const DiskAudio&) = delete;
        DiskAudio& operator= (const DiskAudio&) = delete;

        int getNumChannels() const        { return channels; }
        juce::int64 getNumSamples() const { return samples; }
        double getRate() const            { return rate; }
        double seconds() const            { return rate > 0 ? (double) samples / rate : 0.0; }

        /** False when the disk will not take it. Any thread; what is written can be read at once. */
        bool write (juce::int64 start, const juce::AudioBuffer<float>& b, int from, int n)
        {
            jassert (start >= 0 && start + n <= samples && b.getNumChannels() >= channels);
            std::vector<float> row ((size_t) juce::jmin (n, piece) * (size_t) channels);
            for (int done = 0; done < n;)
            {
                const int now = juce::jmin (piece, n - done);
                for (int c = 0; c < channels; ++c)
                {
                    const auto* x = b.getReadPointer (c, from + done);
                    for (int i = 0; i < now; ++i) row[(size_t) (i * channels + c)] = x[i];
                }
                const auto* p = reinterpret_cast<const char*> (row.data());
                auto at = (off_t) (base + (start + done) * frame());
                for (auto left = (size_t) now * (size_t) frame(); left > 0;)
                {
                    const auto r = ::pwrite (handle, p, left, at);
                    if (r < 0 && errno == EINTR) continue;
                    if (r <= 0) return false;
                    p += r; at += r; left -= (size_t) r;
                }
                done += now;
            }
            return true;
        }

        /** What lies outside is silence. Not for the audio thread: it may wait for the disk. */
        bool read (juce::int64 start, int n, juce::AudioBuffer<float>& to, int into = 0) const
        {
            const int chans = juce::jmin (channels, to.getNumChannels());
            to.clear (into, n);
            const auto a = juce::jlimit ((juce::int64) 0, samples, start), z = juce::jlimit (a, samples, start + n);
            if (reader) return z <= a || reader (a, (int) (z - a), to, into + (int) (a - start));
            std::vector<float> row ((size_t) juce::jmin ((juce::int64) piece, z - a) * (size_t) channels);
            for (auto k = a; k < z;)
            {
                const int now = (int) juce::jmin ((juce::int64) piece, z - k);
                auto* p = reinterpret_cast<char*> (row.data());
                auto at = (off_t) (base + k * frame());
                for (auto left = (size_t) now * (size_t) frame(); left > 0;)
                {
                    const auto r = ::pread (handle, p, left, at);
                    if (r < 0 && errno == EINTR) continue;
                    if (r <= 0) return false;
                    p += r; at += r; left -= (size_t) r;
                }
                for (int c = 0; c < chans; ++c)
                {
                    auto* d = to.getWritePointer (c, into + (int) (k - start));
                    for (int i = 0; i < now; ++i) d[i] = row[(size_t) (i * channels + c)];
                }
                k += now;
            }
            return true;
        }

        /** Channel c at sample i, which must be inside: for the audio thread, where playing() has said it is going to be there. */
        float sample (int c, juce::int64 i) const noexcept { return data[i * channels + c]; }

        /** Audio thread: this is being played from here (looped: its start is kept ready too). Several players may play it. */
        void playing (juce::int64 from) const noexcept { heads[(size_t) (turn.fetch_add (1, std::memory_order_relaxed) & (numHeads - 1))].store (from, std::memory_order_relaxed); }

        /** Reads the next `forSeconds` from a place in, so that playing can start there. Not for the audio thread. */
        void ready (juce::int64 from, double forSeconds = 0.5) const
        {
            const auto page = (juce::int64) juce::jmax (4096L, ::sysconf (_SC_PAGESIZE));
            const auto a = juce::jlimit ((juce::int64) 0, samples, from), z = juce::jlimit (a, samples, a + (juce::int64) (forSeconds * rate));
            const auto* bytes = reinterpret_cast<const volatile char*> (data);
            int sum = 0;
            for (auto b = a * frame(); b < z * frame(); b += page) sum += bytes[b];
            if (z > a) sum += bytes[z * frame() - 1];
            touched.store (sum, std::memory_order_relaxed);
        }

        AudioPull pull (std::shared_ptr<const DiskAudio> keep) const
        {
            return { channels, samples, rate, [keep] (juce::int64 start, int n, juce::AudioBuffer<float>& to) { return keep->read (start, n, to); } };
        }

        /** Left free on the disk, whatever it is asked for. The self-tests put their own disk here. */
        static constexpr juce::int64 spare = 1024LL * 1024 * 1024;
        static std::function<juce::int64 (const juce::File&)>& freeSpace() { static std::function<juce::int64 (const juce::File&)> f; return f; }

    private:
        DiskAudio (int fd, const float* at, size_t bytes, int c, juce::int64 n, double r, juce::int64 first = 0) : handle (fd), data (at), mapped (bytes), channels (c), samples (n), rate (r), base (first)
        {
            for (auto& h : heads) h.store (-1);
            ahead->add (*this);
        }

        struct Layout { int channels = 0; juce::int64 samples = 0, at = 0; double rate = 0; };

        /** Where the samples of a WAV file of 32-bit floats begin, and how many there are; no channels when it is something else. */
        static Layout layoutOf (int fd)
        {
            Layout l;
            auto get = [fd] (juce::int64 at, void* to, size_t n) { return ::pread (fd, to, n, (off_t) at) == (ssize_t) n; };
            char id[12];
            if (! get (0, id, 12) || (std::memcmp (id, "RIFF", 4) != 0 && std::memcmp (id, "RF64", 4) != 0) || std::memcmp (id + 8, "WAVE", 4) != 0) return {};
            juce::int64 at = 12, large = -1;
            bool floats = false;
            for (int guard = 0; guard < 1000; ++guard)
            {
                unsigned char h[8];
                if (! get (at, h, 8)) return {};
                juce::int64 size = juce::ByteOrder::littleEndianInt (h + 4);
                if (std::memcmp (h, "ds64", 4) == 0) { unsigned char d[16]; if (! get (at + 8, d, 16)) return {}; large = (juce::int64) juce::ByteOrder::littleEndianInt64 (d + 8); }
                if (std::memcmp (h, "fmt ", 4) == 0)
                {
                    unsigned char f[40] {};
                    if (! get (at + 8, f, (size_t) juce::jlimit ((juce::int64) 16, (juce::int64) 40, size))) return {};
                    int kind = juce::ByteOrder::littleEndianShort (f);
                    if (kind == 0xfffe) kind = juce::ByteOrder::littleEndianShort (f + 24);
                    floats = kind == 3 && juce::ByteOrder::littleEndianShort (f + 14) == 32;
                    l.channels = juce::ByteOrder::littleEndianShort (f + 2);
                    l.rate = (double) juce::ByteOrder::littleEndianInt (f + 4);
                }
                if (std::memcmp (h, "data", 4) == 0)
                {
                    if (size == 0xffffffffLL && large >= 0) size = large;
                    if (! floats || l.channels < 1) return {};
                    l.at = at + 8;
                    l.samples = size / (l.channels * 4);
                    return l;
                }
                at += 8 + size + (size & 1);
            }
            return {};
        }

        /** The Mac's temporary folder (a host may keep its plug-ins out of the one JUCE names). */
        static juce::File folderFor()
        {
            const auto usual = juce::File::getSpecialLocation (juce::File::tempDirectory);
            if (usual.isDirectory() && usual.hasWriteAccess()) return usual;
            const juce::File other (juce::SystemStats::getEnvironmentVariable ("TMPDIR", "/tmp"));
            return other.isDirectory() ? other : usual;
        }

        /** Reads what is about to be played, for all that is playing. One thread for all of them, there while any is. */
        class Ahead
        {
        public:
            Ahead() : reader ([this] { run(); }) {}
            ~Ahead() { { const std::lock_guard<std::mutex> l (lock); leaving = true; } wake.notify_all(); reader.join(); }
            void add (const DiskAudio& a) { const std::lock_guard<std::mutex> l (lock); all.push_back (&a); }
            void remove (const DiskAudio& a) { const std::lock_guard<std::mutex> l (lock); all.erase (std::remove (all.begin(), all.end(), &a), all.end()); }

        private:
            void run()
            {
                std::unique_lock<std::mutex> l (lock);
                while (! leaving)
                {
                    for (auto* a : all) a->readAhead();
                    wake.wait_for (l, std::chrono::milliseconds (100), [this] { return leaving; });
                }
            }

            std::vector<const DiskAudio*> all;
            bool leaving = false;
            std::mutex lock;
            std::condition_variable wake;
            std::thread reader;
        };

        void readAhead() const
        {
            for (auto& h : heads)
                if (const auto from = h.exchange (-1, std::memory_order_relaxed); from >= 0)
                {
                    ready (from, 2.0);
                    if (from + (juce::int64) (2.0 * rate) > samples) ready (0, 1.0);
                }
        }

        juce::int64 frame() const { return (juce::int64) channels * (juce::int64) sizeof (float); }
        static constexpr int piece = 8192, numHeads = 16;

        const int handle;
        const float* const data;
        const size_t mapped;
        const int channels;
        const juce::int64 samples;
        const double rate;
        const juce::int64 base;                           // where the first sample is in the file
        std::function<bool (juce::int64, int, juce::AudioBuffer<float>&, int)> reader;
        mutable std::array<std::atomic<juce::int64>, numHeads> heads;
        mutable std::atomic<unsigned> turn { 0 };
        mutable std::atomic<int> touched { 0 };
        juce::SharedResourcePointer<Ahead> ahead;
    };
}

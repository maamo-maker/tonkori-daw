#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
#endif
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

/*  Where a long job keeps its audio while it works: on disk, not in memory (a film's six stems are 17 GB). */
namespace tonkori::stems
{
    /** A folder for one job's working files. It goes, with everything in it, when the last thing that uses it lets go:
        when the job is done, is cancelled, fails or throws. It sits beside the session's audio, on the same disk, so that a
        finished stem is moved into place and not copied. A folder left by an app that ended in the middle of a job is
        removed the next time one is made there. */
    class WorkFolder
    {
    public:
        static constexpr const char* prefix = ".tonkori-stems-";

        static std::shared_ptr<WorkFolder> make (const juce::File& beside)
        {
            sweep (beside);
            static std::atomic<int> made { 0 };
            const auto dir = beside.getChildFile (prefix + juce::String ((int) ::getpid()) + "-" + juce::String (++made));
            if (! dir.createDirectory()) return {};
            return std::shared_ptr<WorkFolder> (new WorkFolder (dir));
        }

        ~WorkFolder() { folder.deleteRecursively(); }
        WorkFolder (const WorkFolder&) = delete;
        WorkFolder& operator= (const WorkFolder&) = delete;

        const juce::File& get() const { return folder; }
        juce::File file (const juce::String& name) const { return folder.getChildFile (name); }

        /** Removes working folders whose app is no longer running. */
        static void sweep (const juce::File& beside)
        {
            for (const auto& d : beside.findChildFiles (juce::File::findDirectories, false, juce::String (prefix) + "*"))
            {
                const int pid = d.getFileName().fromFirstOccurrenceOf (prefix, false, false).upToFirstOccurrenceOf ("-", false, false).getIntValue();
                if (pid > 0 && ::kill ((pid_t) pid, 0) != 0 && errno == ESRCH) d.deleteRecursively();
            }
        }

    private:
        explicit WorkFolder (const juce::File& f) : folder (f) {}
        juce::File folder;
    };

    /** Stereo float audio in a working file: any stretch read or written, from any thread, as each call says where. */
    class FloatFile
    {
    public:
        static std::shared_ptr<FloatFile> create (const juce::File& f)
        {
            const int fd = ::open (f.getFullPathName().toRawUTF8(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
            return fd >= 0 ? std::shared_ptr<FloatFile> (new FloatFile (f, fd)) : nullptr;
        }

        /** The file goes with it. (A worker still reading keeps its own hold, so nothing is read after it has gone.) */
        ~FloatFile() { ::close (handle); file.deleteFile(); }
        FloatFile (const FloatFile&) = delete;
        FloatFile& operator= (const FloatFile&) = delete;

        juce::int64 length() const { return samples.load(); }

        /** False when the disk will not take it. */
        bool append (const float* left, const float* right, int n)
        {
            float both[2 * piece];
            for (int done = 0; done < n;)
            {
                const int now = juce::jmin ((int) piece, n - done);
                for (int i = 0; i < now; ++i) { both[2 * i] = left[done + i]; both[2 * i + 1] = right[done + i]; }
                const auto* from = reinterpret_cast<const char*> (both);
                auto at = (off_t) (samples.load() * frame);
                for (auto bytes = (size_t) now * frame; bytes > 0;)
                {
                    const auto r = ::pwrite (handle, from, bytes, at);
                    if (r < 0 && errno == EINTR) continue;
                    if (r <= 0) return false;
                    from += r; at += r; bytes -= (size_t) r;
                }
                samples += now;
                done += now;
            }
            return true;
        }

        /** Outside what has been written is silence. */
        bool read (juce::int64 start, int n, float* left, float* right) const
        {
            const auto end = samples.load();
            float both[2 * piece];
            for (int done = 0; done < n;)
            {
                const auto at = start + done;
                int now = juce::jmin ((int) piece, n - done);
                if (at < 0 || at >= end)
                {
                    if (at < 0) now = (int) juce::jmin ((juce::int64) now, -at);
                    std::fill (left + done, left + done + now, 0.0f);
                    std::fill (right + done, right + done + now, 0.0f);
                    done += now;
                    continue;
                }
                now = (int) juce::jmin ((juce::int64) now, end - at);
                auto* to = reinterpret_cast<char*> (both);
                auto from = (off_t) (at * frame);
                for (auto bytes = (size_t) now * frame; bytes > 0;)
                {
                    const auto r = ::pread (handle, to, bytes, from);
                    if (r < 0 && errno == EINTR) continue;
                    if (r <= 0) return false;
                    to += r; from += r; bytes -= (size_t) r;
                }
                for (int i = 0; i < now; ++i) { left[done + i] = both[2 * i]; right[done + i] = both[2 * i + 1]; }
                done += now;
            }
            return true;
        }

    private:
        FloatFile (const juce::File& f, int fd) : file (f), handle (fd) {}
        static constexpr int piece = 4096;
        static constexpr juce::int64 frame = 2 * (juce::int64) sizeof (float);
        juce::File file;
        int handle;
        std::atomic<juce::int64> samples { 0 };
    };
}

#pragma once

#include <JuceHeader.h>

/*  Background (safety) recording, as in Pyramix: every input is written to disk all the time,
    whether the transport runs or not, in one-minute segments; segments older than the chosen
    window are deleted. Nothing played is ever lost:

      - Capture: the last N seconds of any inputs become clips, placed where they were played
        when the transport was running (or at the insert marker): a retrospective record;
      - Mirror: the same audio is written to a second folder (another drive) at the same time,
        as Pyramix's dual media paths.

    The audio thread only copies samples into a lock-free ring; a writer thread drains it,
    writes WAV segments (headers flushed every second so the newest audio can be read back
    at once) and rotates and prunes them. */

namespace tonkori::bgrec
{
    struct Segment
    {
        juce::File file, mirror;
        juce::int64 startSample = 0;     // device sample index of the first frame
        juce::int64 numSamples = 0;      // frames on disk (header flushed)
    };

    class Recorder : public juce::AudioIODeviceCallback, private juce::Thread
    {
    public:
        Recorder() : juce::Thread ("Tonkori background recorder") {}
        ~Recorder() override { stopRecording(); }

        struct Settings
        {
            juce::File folder, mirrorFolder;
            double minutesToKeep = 30.0;
            double segmentSeconds = 60.0;
            int bitDepth = 32;           // 32 = float, 24 = PCM
        };

        //==============================================================================
        /** Message thread. Writing starts with the next audio block. */
        void startRecording (const Settings& s)
        {
            stopRecording();
            settings = s;
            settings.folder.createDirectory();
            if (settings.mirrorFolder != juce::File()) settings.mirrorFolder.createDirectory();
            if (rate > 0 && channels > 0) begin();
        }

        void stopRecording()
        {
            enabled = false;
            waitForAudioThread();
            stopThread (10000);
        }

        /** Called on the message thread when recording had to give up history or stop (the disk filling). */
        std::function<void (const juce::String&)> onProblem;

        /** Free space kept on the recording drive: at least 2 GB, or three segments' worth. */
        juce::int64 testReserve = 0;     // self-test: pretend this much must stay free

        juce::int64 reserveBytes() const
        {
            if (testReserve > 0) return testReserve;
            const double segBytes = settings.segmentSeconds * rate * juce::jmax (1, channels) * (settings.bitDepth == 24 ? 3.0 : 4.0);
            return juce::jmax ((juce::int64) 2'000'000'000, (juce::int64) (3.0 * segBytes));
        }

        bool isRecording() const noexcept            { return enabled.load(); }
        double sampleRate() const noexcept           { return rate; }
        int numChannels() const noexcept             { return channels; }
        juce::int64 deviceSample() const noexcept    { return deviceCounter.load(); }
        int overruns() const noexcept                { return dropped.load(); }
        const Settings& getSettings() const          { return settings; }

        std::vector<Segment> getSegments() const
        {
            const juce::ScopedLock sl (segLock);
            return segments;
        }

        /** Reads [start, start + n) device samples of the given channels back from the segments.
            Material outside the recorded window is silence. */
        juce::AudioBuffer<float> read (juce::int64 start, int n, const juce::Array<int>& chans) const
        {
            juce::AudioBuffer<float> out (juce::jmax (1, chans.size()), juce::jmax (0, n));
            out.clear();
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (auto& seg : getSegments())
            {
                const auto s0 = juce::jmax (start, seg.startSample), s1 = juce::jmin (start + n, seg.startSample + seg.numSamples);
                if (s1 <= s0) continue;
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (seg.file));
                if (r == nullptr) continue;
                const int len = (int) juce::jmin (s1 - s0, r->lengthInSamples - (s0 - seg.startSample));
                if (len <= 0) continue;
                juce::AudioBuffer<float> tmp ((int) r->numChannels, len);
                r->read (&tmp, 0, len, s0 - seg.startSample, true, true);
                for (int c = 0; c < chans.size(); ++c)
                    if (chans[c] >= 0 && chans[c] < (int) r->numChannels)
                        out.copyFrom (c, (int) (s0 - start), tmp, chans[c], 0, len);
            }
            return out;
        }

        /** Blocks until everything handed over so far is on disk (for tests and Capture). */
        void flushNow (int timeoutMs = 3000)
        {
            const auto target = deviceCounter.load();
            for (int t = 0; t < timeoutMs && enabled && onDisk.load() < target; t += 10) juce::Thread::sleep (10);
        }

        //==============================================================================
        // Device side (also driven directly by the self-test)

        void prepare (double sampleRate, int numInputChannels)
        {
            const bool wasOn = enabled.load();
            const auto s = settings;
            stopRecording();
            rate = sampleRate;
            channels = numInputChannels;
            if (wasOn) startRecording (s);
        }

        /** Audio thread: one block of input. */
        void process (const float* const* in, int numIn, int n) noexcept
        {
            const auto base = deviceCounter.fetch_add (n);

            // Handshake with the message thread: while a block is inside, the ring is never
            // reallocated (stopRecording waits for 'inside' to drop to zero after clearing 'enabled').
            const InsideScope scope (inside);
            if (! enabled.load() || n <= 0) return;
            if (! started.exchange (true)) firstSample.store (base);
            int s1, n1, s2, n2;
            fifo.prepareToWrite (n, s1, n1, s2, n2);
            if (n1 + n2 < n) { dropped.fetch_add (1); }
            const int numChannels = juce::jmin (channels, ring.getNumChannels());
            for (int c = 0; c < numChannels; ++c)
            {
                const float* src = c < numIn ? in[c] : nullptr;
                if (src == nullptr) { if (n1 > 0) ring.clear (c, s1, n1); if (n2 > 0) ring.clear (c, s2, n2); continue; }
                if (n1 > 0) ring.copyFrom (c, s1, src, n1);
                if (n2 > 0) ring.copyFrom (c, s2, src + n1, n2);
            }
            fifo.finishedWrite (n1 + n2);
        }

        void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
            process (in, numIn, n);
        }

        void audioDeviceAboutToStart (juce::AudioIODevice* d) override
        {
            const double r = d->getCurrentSampleRate();
            const int ch = d->getActiveInputChannels().countNumberOfSetBits();
            if (r != rate || ch != channels)
                juce::MessageManager::callAsync ([this, r, ch] { prepare (r, ch); });
        }

        void audioDeviceStopped() override {}

    private:
        Settings settings;
        double rate = 0;
        int channels = 0;
        std::atomic<bool> enabled { false }, started { false };
        std::atomic<int> inside { 0 };

        struct InsideScope
        {
            explicit InsideScope (std::atomic<int>& c) noexcept : count (c) { count.fetch_add (1); }
            ~InsideScope() { count.fetch_sub (1); }
            std::atomic<int>& count;
        };

        /** After 'enabled' is cleared: waits until no audio block is still writing into the ring. */
        void waitForAudioThread()
        {
            for (int i = 0; i < 2000 && inside.load() != 0; ++i)
                juce::Thread::sleep (1);
        }
        std::atomic<juce::int64> deviceCounter { 0 }, firstSample { 0 }, onDisk { 0 };
        std::atomic<int> dropped { 0 };
        juce::AbstractFifo fifo { 1 };
        juce::AudioBuffer<float> ring;
        juce::CriticalSection segLock;
        std::vector<Segment> segments;

        void begin()
        {
            // ring: 4 s, at most ~128 MB
            const int secondsWorth = (int) juce::jlimit (rate * 0.5, rate * 4.0, 128.0 * 1024 * 1024 / (4.0 * juce::jmax (1, channels)));
            ring.setSize (channels, secondsWorth);
            fifo.setTotalSize (secondsWorth);
            fifo.reset();
            started = false;
            dropped = 0;
            enabled = true;
            startThread (juce::Thread::Priority::high);
        }

        std::unique_ptr<juce::AudioFormatWriter> openWriter (const juce::File& f)
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            if (os == nullptr) return {};
            auto options = juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                               .withChannelLayout (juce::AudioChannelSet::discreteChannels (channels))
                               .withBitsPerSample (settings.bitDepth == 24 ? 24 : 32)
                               .withSampleFormat (settings.bitDepth == 24 ? juce::AudioFormatWriterOptions::SampleFormat::integral
                                                                           : juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            return wav.createWriterFor (os, options);
        }

        juce::File nameFor (const juce::File& folder) const
        {
            return folder.getNonexistentChildFile ("Background " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"), ".wav", false);
        }

        void run() override
        {
            std::unique_ptr<juce::AudioFormatWriter> writer, mirror;
            juce::int64 segFrames = 0;
            const auto segLength = (juce::int64) (settings.segmentSeconds * rate);
            auto lastFlush = juce::Time::getMillisecondCounter();
            juce::AudioBuffer<float> chunk (channels, 8192);

            auto openSegment = [&] (juce::int64 start)
            {
                Segment s;
                s.file = nameFor (settings.folder);
                writer = openWriter (s.file);
                if (settings.mirrorFolder != juce::File()) { s.mirror = nameFor (settings.mirrorFolder); mirror = openWriter (s.mirror); }
                s.startSample = start;
                const juce::ScopedLock sl (segLock);
                segments.push_back (s);
                segFrames = 0;
            };

            auto closeSegment = [&]
            {
                writer.reset();      // writes the final header
                mirror.reset();
            };

            auto tell = [this] (const juce::String& what)
            {
                juce::MessageManager::callAsync ([this, what] { if (onProblem) onProblem (what); });
            };

            auto lowOnSpace = [this]
            {
                const auto reserve = reserveBytes();
                if (settings.folder.getBytesFreeOnVolume() < reserve) return true;
                return settings.mirrorFolder != juce::File() && settings.mirrorFolder.getBytesFreeOnVolume() < reserve;
            };

            // Disk filling: give up the oldest history (keeping the last two segments), then stop.
            // Returns false when recording has to stop.
            auto makeRoom = [&]
            {
                if (! lowOnSpace()) return true;
                int dropped = 0;
                {
                    const juce::ScopedLock sl (segLock);
                    while (segments.size() > 2 && lowOnSpace())
                    {
                        segments.front().file.deleteFile();
                        if (segments.front().mirror != juce::File()) segments.front().mirror.deleteFile();
                        segments.erase (segments.begin());
                        ++dropped;
                    }
                }
                if (! lowOnSpace())
                {
                    tell ("Background recording: the disk is nearly full, so the oldest " + juce::String (dropped)
                          + " minute" + (dropped == 1 ? "" : "s") + " of history " + (dropped == 1 ? "was" : "were") + " deleted to keep recording.");
                    return true;
                }
                tell ("Background recording stopped: the disk is nearly full (" + juce::String (reserveBytes() / 1'000'000'000.0, 1)
                      + " GB must stay free). Free some space, or record fewer inputs, then turn it back on.");
                return false;
            };

            auto prune = [&]
            {
                const auto keep = (juce::int64) (settings.minutesToKeep * 60.0 * rate);
                const auto now = deviceCounter.load();
                const juce::ScopedLock sl (segLock);
                while (segments.size() > 1 && segments.front().startSample + segments.front().numSamples < now - keep)
                {
                    segments.front().file.deleteFile();
                    if (segments.front().mirror != juce::File()) segments.front().mirror.deleteFile();
                    segments.erase (segments.begin());
                }
            };

            while (! threadShouldExit() && ! started.load()) wait (5);
            juce::int64 position = firstSample.load();
            if (! makeRoom()) { enabled = false; return; }
            openSegment (position);

            // Channel pointers for the writer (JUCE's buffer helper takes at most 256 channels).
            std::vector<const float*> ptrs ((size_t) channels + 1, nullptr);
            auto write = [&] (juce::AudioFormatWriter* w, int start, int count)
            {
                if (w == nullptr || count <= 0) return;
                for (int c = 0; c < channels; ++c) ptrs[(size_t) c] = chunk.getReadPointer (c, start);
                ptrs[(size_t) channels] = nullptr;
                w->writeFromFloatArrays (ptrs.data(), channels, count);
            };

            for (;;)
            {
                const bool exiting = threadShouldExit() || ! enabled.load();
                int s1, n1, s2, n2;
                fifo.prepareToRead (juce::jmin (fifo.getNumReady(), chunk.getNumSamples()), s1, n1, s2, n2);
                const int n = n1 + n2;
                if (n > 0)
                {
                    for (int c = 0; c < channels; ++c)
                    {
                        if (n1 > 0) chunk.copyFrom (c, 0, ring, c, s1, n1);
                        if (n2 > 0) chunk.copyFrom (c, n1, ring, c, s2, n2);
                    }
                    fifo.finishedRead (n);

                    int done = 0;
                    while (done < n)
                    {
                        const int take = (int) juce::jmin ((juce::int64) (n - done), segLength - segFrames);
                        write (writer.get(), done, take);
                        write (mirror.get(), done, take);
                        done += take;
                        segFrames += take;
                        position += take;
                        if (segFrames >= segLength)
                        {
                            closeSegment();
                            { const juce::ScopedLock sl (segLock); segments.back().numSamples = segFrames; }
                            prune();
                            if (! makeRoom()) { enabled = false; break; }
                            openSegment (position);
                        }
                    }
                }

                const auto now = juce::Time::getMillisecondCounter();
                if (n == 0 || now - lastFlush > 1000)
                {
                    if (enabled.load() && lowOnSpace() && ! makeRoom())
                    {
                        enabled = false;            // the audio thread stops handing over blocks
                        break;
                    }
                    if (writer) writer->flush();
                    if (mirror) mirror->flush();
                    { const juce::ScopedLock sl (segLock); if (! segments.empty()) segments.back().numSamples = segFrames; }
                    onDisk.store (position);
                    lastFlush = now;
                }

                if (exiting && fifo.getNumReady() == 0) break;
                if (n == 0) wait (20);
            }
            closeSegment();
            { const juce::ScopedLock sl (segLock); if (! segments.empty()) segments.back().numSamples = segFrames; }
            onDisk.store (position);
        }
    };
}

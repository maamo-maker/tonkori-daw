#pragma once

#include <JuceHeader.h>
#include "dsd/DsdCore.h"
#include "dsd/DsdWriter.h"
#include "rec/FieldRecorder.h"

/*  Multiple simultaneous multitrack recorders (Pyramix PRO and PREMIUM: "running multiple multitrack
    recorders simultaneously", with recording to two locations at once).

    A recorder takes a set of the interface's inputs to a folder (a drive) in a format of its own:
    WAV 32-bit float or 24-bit (Broadcast WAV, with the session's timecode and iXML track names), or
    DSD (DSF or DSDIFF, DSD64 / 128 / 256). DSD comes either straight from a DSD converter as DoP
    (the converter's own bits, untouched) or from PCM inputs, modulated as it records. Each records
    one file per input or one multichannel file.

    Recorders set to follow Record start and stop with the transport's Record, all on the same
    audio sample; any recorder can also be run on its own from the Recorders window. They record
    the inputs, not the session's tracks, beside whatever the session itself records.

    Each recorder has its own buffer (8 seconds) and its own writing thread, so a slow or full drive
    stops only the recorder writing to it: the others carry on, and the problem is reported. */

namespace tonkori::rec
{
    enum class Format { wav32, wav24, dsf, dff };
    enum class DsdFrom { dop, pcm };

    inline juce::StringArray formatNames()      { return { "WAV 32-bit float", "WAV 24-bit", "DSD (DSF)", "DSD (DSDIFF)" }; }

    struct Spec
    {
        juce::String id = juce::Uuid().toString(), name = "Recorder";
        juce::File folder;
        juce::Array<int> inputs;            // the interface's inputs, 0 = input 1
        Format format = Format::wav32;
        int dsdMultiple = 1;                // 1, 2, 4: DSD64, 128, 256
        DsdFrom dsdFrom = DsdFrom::pcm;
        bool filePerInput = true;           // false: one multichannel file
        bool followsRecord = true;
        bool on = true;

        bool isDsd() const noexcept         { return format == Format::dsf || format == Format::dff; }
        double dsdRate() const noexcept     { return dsd::rateForMultiple (dsdMultiple); }

        juce::String describe() const
        {
            juce::String s = formatNames()[(int) format];
            if (isDsd()) s << " " << (64 * dsdMultiple) << (dsdFrom == DsdFrom::dop ? " from DoP" : " from PCM");
            s << ", " << inputsText() << (filePerInput ? ", a file per input" : ", one multichannel file");
            return s;
        }

        juce::String inputsText() const
        {
            if (inputs.isEmpty()) return "no inputs";
            juce::StringArray parts;
            for (int i = 0; i < inputs.size();)
            {
                int j = i;
                while (j + 1 < inputs.size() && inputs[j + 1] == inputs[j] + 1) ++j;
                parts.add (i == j ? juce::String (inputs[i] + 1) : juce::String (inputs[i] + 1) + "-" + juce::String (inputs[j] + 1));
                i = j + 1;
            }
            return (inputs.size() == 1 ? "input " : "inputs ") + parts.joinIntoString (", ");
        }

        /** "1-8, 11, 13-14" to input numbers (0-based, sorted, no repeats). */
        static juce::Array<int> parseInputs (const juce::String& text)
        {
            juce::Array<int> v;
            for (auto part : juce::StringArray::fromTokens (text, ",; ", {}))
            {
                part = part.trim();
                if (part.isEmpty()) continue;
                const int a = part.upToFirstOccurrenceOf ("-", false, false).getIntValue();
                const int b = part.contains ("-") ? part.fromFirstOccurrenceOf ("-", false, false).getIntValue() : a;
                for (int i = juce::jmin (a, b); i <= juce::jmax (a, b) && i <= 1024; ++i)
                    if (i >= 1) v.addIfNotAlreadyThere (i - 1);
            }
            v.sort();
            return v;
        }

        /** Empty when this recorder can record with the interface as it is; otherwise why not, in plain words. */
        juce::String check (double deviceRate, int deviceInputs) const
        {
            const auto kHz = [] (double r) { return juce::String (r / 1000.0, 1) + " kHz"; };
            if (inputs.isEmpty()) return name + ": choose its inputs.";
            if (inputs.getLast() >= deviceInputs)
                return name + ": input " + juce::String (inputs.getLast() + 1) + " is not open on the interface (" + juce::String (deviceInputs)
                       + " are; Settings > Audio picks them).";
            if (folder == juce::File()) return name + ": choose the folder it records to.";
            if (isDsd() && dsdFrom == DsdFrom::dop && std::abs (deviceRate - dsd::dop::carrierRate (dsdMultiple)) > 0.5)
                return name + ": DSD" + juce::String (64 * dsdMultiple) + " over DoP needs the interface at " + kHz (dsd::dop::carrierRate (dsdMultiple))
                       + " (it is at " + kHz (deviceRate) + ").";
            if (isDsd() && dsdFrom == DsdFrom::pcm && ! dsd::PcmToDsd::canConvert (deviceRate, dsdRate()))
                return name + ": DSD from PCM needs the interface at 44.1, 88.2, 176.4 or 352.8 kHz (it is at " + kHz (deviceRate) + ").";
            if (format == Format::dsf && ! filePerInput && inputs.size() > 6)
                return name + ": a DSF file holds at most 6 channels; choose a file per input, or DSDIFF.";
            return {};
        }

        juce::ValueTree toTree() const
        {
            juce::ValueTree v ("RECORDER");
            v.setProperty ("id", id, nullptr);
            v.setProperty ("name", name, nullptr);
            v.setProperty ("folder", folder.getFullPathName(), nullptr);
            juce::StringArray in;
            for (auto i : inputs) in.add (juce::String (i + 1));
            v.setProperty ("inputs", in.joinIntoString (","), nullptr);
            v.setProperty ("format", (int) format, nullptr);
            v.setProperty ("dsdMultiple", dsdMultiple, nullptr);
            v.setProperty ("dsdFrom", (int) dsdFrom, nullptr);
            v.setProperty ("filePerInput", filePerInput, nullptr);
            v.setProperty ("followsRecord", followsRecord, nullptr);
            v.setProperty ("on", on, nullptr);
            return v;
        }

        static Spec fromTree (const juce::ValueTree& v)
        {
            Spec s;
            s.id = v.getProperty ("id", s.id).toString();
            s.name = v.getProperty ("name", "Recorder").toString();
            const auto path = v.getProperty ("folder").toString();
            s.folder = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
            s.inputs = parseInputs (v.getProperty ("inputs").toString());
            s.format = (Format) juce::jlimit (0, 3, (int) v.getProperty ("format", 0));
            const int m = (int) v.getProperty ("dsdMultiple", 1);
            s.dsdMultiple = m == 2 || m == 4 ? m : 1;
            s.dsdFrom = (DsdFrom) juce::jlimit (0, 1, (int) v.getProperty ("dsdFrom", 1));
            s.filePerInput = (bool) v.getProperty ("filePerInput", true);
            s.followsRecord = (bool) v.getProperty ("followsRecord", true);
            s.on = (bool) v.getProperty ("on", true);
            return s;
        }

        static juce::String listToXml (const std::vector<Spec>& specs)
        {
            juce::ValueTree all ("RECORDERS");
            for (auto& s : specs) all.appendChild (s.toTree(), nullptr);
            return all.toXmlString();
        }

        static std::vector<Spec> listFromXml (const juce::String& xml)
        {
            std::vector<Spec> v;
            const auto all = juce::ValueTree::fromXml (xml);
            for (auto child : all) if (child.hasType ("RECORDER")) v.push_back (fromTree (child));
            return v;
        }
    };

    /** What one recorder made in one pass. */
    struct Take
    {
        juce::String recorder;
        juce::Array<juce::File> files;
        juce::int64 startSample = 0, numSamples = 0;   // device samples (every recorder of a pass has the same)
        int overruns = 0;
        juce::int64 dopBadFrames = 0;
        juce::String problem;                          // why it stopped early, if it did
    };

    //==============================================================================
    class Recorder : private juce::Thread
    {
    public:
        Recorder (Spec s, double sampleRate, juce::String takeName, juce::String sessionName, juce::int64 timeReferenceSamples)
            : juce::Thread ("Tonkori recorder " + s.name), spec (std::move (s)), rate (sampleRate), take (std::move (takeName)),
              session (std::move (sessionName)), timeReference (timeReferenceSamples)
        {
            result.recorder = spec.name;
        }

        ~Recorder() override { finish(); }

        /** Self-test: pretend the drive takes this long for each write (a slow or failing disk). */
        int testWriteDelayMs = 0;
        /** Self-test: pretend this much must stay free on the drive. */
        juce::int64 testReserve = 0;

        /** Message thread: opens the files and starts the writing thread. */
        bool begin (juce::String& error)
        {
            channels = spec.inputs.size();
            if (! spec.folder.createDirectory()) { error = spec.name + ": the folder " + spec.folder.getFullPathName() + " could not be made."; return false; }
            if (! openFiles (error)) { closeFiles(); for (auto& f : result.files) f.deleteFile(); result.files.clear(); return false; }
            const int ringLength = (int) juce::jlimit (rate * 1.0, rate * 8.0, 256.0 * 1024 * 1024 / (4.0 * juce::jmax (1, channels)));
            ring.setSize (channels, ringLength);
            ring.clear();
            ringData = ring.getArrayOfWritePointers();       // both threads use these, never the buffer's own copy functions (its "clear" flag is not for two threads)
            fifo.setTotalSize (ringLength);
            fifo.reset();
            accepting = true;
            startThread (juce::Thread::Priority::high);
            return true;
        }

        /** Audio thread: one block of the interface's inputs. */
        void push (const float* const* in, int numIn, int n) noexcept
        {
            if (! accepting.load() || n <= 0) return;
            int s1, n1, s2, n2;
            fifo.prepareToWrite (n, s1, n1, s2, n2);
            if (n1 + n2 < n) overrunCount.fetch_add (1);
            for (int c = 0; c < channels; ++c)
            {
                const int idx = spec.inputs.getUnchecked (c);
                const float* src = idx < numIn ? in[idx] : nullptr;
                float* dst = ringData[c];
                if (src == nullptr)
                {
                    if (n1 > 0) juce::FloatVectorOperations::clear (dst + s1, n1);
                    if (n2 > 0) juce::FloatVectorOperations::clear (dst + s2, n2);
                    continue;
                }
                if (n1 > 0) juce::FloatVectorOperations::copy (dst + s1, src, n1);
                if (n2 > 0) juce::FloatVectorOperations::copy (dst + s2, src + n1, n2);
            }
            fifo.finishedWrite (n1 + n2);
            pushed.fetch_add (n1 + n2);
        }

        /** Message thread, after the audio thread has stopped pushing: writes what is left and closes the files. */
        void finish()
        {
            accepting = false;
            if (isThreadRunning())
            {
                signalThreadShouldExit();
                notify();
                stopThread (60000);
            }
            closeFiles();
        }

        Take getTake() const
        {
            auto t = result;
            t.overruns = overrunCount.load();
            t.numSamples = written.load();
            for (auto& d : dop) t.dopBadFrames += d.badFrames;
            return t;
        }

        const Spec& getSpec() const noexcept         { return spec; }
        bool hasStopped() const noexcept             { return stoppedEarly.load(); }
        juce::String problem() const                 { const juce::ScopedLock sl (problemLock); return result.problem; }
        void setStartSample (juce::int64 s) noexcept { result.startSample = s; }

        /** The file name an input's recording gets. */
        static juce::String inputLabel (int input)   { return "In " + juce::String (input + 1); }

    private:
        Spec spec;
        double rate;
        juce::String take, session;
        juce::int64 timeReference;
        int channels = 0;
        Take result;
        juce::CriticalSection problemLock;

        juce::AudioBuffer<float> ring;
        float* const* ringData = nullptr;
        juce::AbstractFifo fifo { 1 };
        std::atomic<bool> accepting { false }, stoppedEarly { false };
        std::atomic<int> overrunCount { 0 };
        std::atomic<juce::int64> pushed { 0 }, written { 0 };

        std::vector<std::unique_ptr<juce::AudioFormatWriter>> wavWriters;
        std::vector<std::unique_ptr<dsd::Writer>> dsdWriters;
        std::vector<dsd::dop::Decoder> dop;
        std::vector<std::unique_ptr<dsd::PcmToDsd>> encoders;
        std::unique_ptr<juce::ThreadPool> pool;

        juce::File fileFor (int channelIndex, const juce::String& ext) const
        {
            const auto base = juce::File::createLegalFileName (take + (channelIndex >= 0 ? " " + inputLabel (spec.inputs[channelIndex]) : juce::String()));
            return spec.folder.getNonexistentChildFile (base, ext, false);
        }

        bool openFiles (juce::String& error)
        {
            const int numFiles = spec.filePerInput ? channels : 1;
            const int chPerFile = spec.filePerInput ? 1 : channels;
            if (spec.isDsd())
            {
                const auto container = spec.format == Format::dsf ? dsd::Writer::Container::dsf : dsd::Writer::Container::dff;
                for (int i = 0; i < numFiles; ++i)
                {
                    const auto f = fileFor (spec.filePerInput ? i : -1, dsd::Writer::extensionFor (container));
                    auto w = std::make_unique<dsd::Writer>();
                    if (! w->open (f, container, chPerFile, spec.dsdRate(), error)) { error = spec.name + ": " + error; return false; }
                    result.files.add (f);
                    dsdWriters.push_back (std::move (w));
                }
                if (spec.dsdFrom == DsdFrom::dop) dop.assign ((size_t) channels, {});
                else
                {
                    for (int c = 0; c < channels; ++c) encoders.push_back (std::make_unique<dsd::PcmToDsd> (rate, spec.dsdRate()));
                    if (! encoders[0]->isValid()) { error = spec.check (rate, 1 << 20); return false; }
                    if (channels > 2) pool = std::make_unique<juce::ThreadPool> (juce::jlimit (1, 8, juce::jmin (channels, juce::SystemStats::getNumCpus() - 2)));
                }
                return true;
            }
            juce::WavAudioFormat wav;
            const auto now = juce::Time::getCurrentTime();
            for (int i = 0; i < numFiles; ++i)
            {
                const auto f = fileFor (spec.filePerInput ? i : -1, ".wav");
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
                if (os == nullptr) { error = spec.name + ": cannot write to " + spec.folder.getFullPathName(); return false; }
                std::unordered_map<juce::String, juce::String> meta;
                meta.emplace (juce::WavAudioFormat::bwavDescription, "Tonkori recorder " + spec.name + (session.isNotEmpty() ? ", " + session : juce::String()));
                meta.emplace (juce::WavAudioFormat::bwavOriginator, "Tonkori DAW");
                meta.emplace (juce::WavAudioFormat::bwavOriginatorRef, spec.name.substring (0, 32));
                meta.emplace (juce::WavAudioFormat::bwavOriginationDate, now.formatted ("%Y-%m-%d"));
                meta.emplace (juce::WavAudioFormat::bwavOriginationTime, now.formatted ("%H:%M:%S"));
                meta.emplace (juce::WavAudioFormat::bwavTimeReference, juce::String (timeReference));
                auto options = juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                   .withChannelLayout (juce::AudioChannelSet::discreteChannels (chPerFile))
                                   .withBitsPerSample (spec.format == Format::wav24 ? 24 : 32)
                                   .withSampleFormat (spec.format == Format::wav24 ? juce::AudioFormatWriterOptions::SampleFormat::integral
                                                                                     : juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)
                                   .withMetadataValues (meta);
                auto w = wav.createWriterFor (os, options);
                if (w == nullptr) { error = spec.name + ": cannot create " + f.getFileName(); return false; }
                result.files.add (f);
                wavWriters.push_back (std::move (w));
            }
            return true;
        }

        void closeFiles()
        {
            const bool hadWav = ! wavWriters.empty();
            wavWriters.clear();                                  // writes each WAV's final header
            if (! dsdWriters.empty())
            {
                // the modulator's tail: what is still inside its filters comes out now
                if (! encoders.empty())
                {
                    std::vector<std::vector<uint8_t>> tail ((size_t) channels);
                    for (int c = 0; c < channels; ++c) encoders[(size_t) c]->finish (tail[(size_t) c]);
                    writeDsd (tail);
                }
                for (auto& w : dsdWriters) w->close();
                dsdWriters.clear();
            }
            encoders.clear();
            pool.reset();
            if (hadWav)
            {
                // the session, the recorder, the pass and each channel's name, for the field-recorder workflow and other DAWs
                juce::StringArray names;
                for (auto i : spec.inputs) names.add (inputLabel (i));
                for (int f = 0; f < result.files.size(); ++f)
                {
                    field::Ixml x;
                    x.project = session;
                    x.tape = spec.name;
                    x.take = take;
                    x.samplesSinceMidnight = timeReference;
                    x.rate = rate;
                    if (spec.filePerInput) x.trackNames = { names[f] };
                    else x.trackNames = names;
                    field::appendIxml (result.files[f], x.toXml());
                }
            }
        }

        void setProblem (const juce::String& what)
        {
            { const juce::ScopedLock sl (problemLock); if (result.problem.isEmpty()) result.problem = what; }
            stoppedEarly = true;
            accepting = false;
        }

        bool writeDsd (const std::vector<std::vector<uint8_t>>& perChannel)
        {
            const int n = (int) perChannel[0].size();
            if (n <= 0) return true;
            std::vector<const uint8_t*> ptrs;
            if (spec.filePerInput)
            {
                for (int c = 0; c < channels; ++c)
                {
                    const uint8_t* p = perChannel[(size_t) c].data();
                    if (! dsdWriters[(size_t) c]->write (&p, n)) return false;
                }
                return true;
            }
            for (auto& v : perChannel) ptrs.push_back (v.data());
            return dsdWriters[0]->write (ptrs.data(), n);
        }

        bool writeBlock (const juce::AudioBuffer<float>& chunk, int n)
        {
            if (testWriteDelayMs > 0) juce::Thread::sleep (testWriteDelayMs);
            if (! wavWriters.empty())
            {
                std::vector<const float*> ptrs ((size_t) channels + 1, nullptr);
                if (spec.filePerInput)
                {
                    for (int c = 0; c < channels; ++c)
                    {
                        const float* p[2] = { chunk.getReadPointer (c), nullptr };
                        if (! wavWriters[(size_t) c]->writeFromFloatArrays (p, 1, n)) return false;
                    }
                    return true;
                }
                for (int c = 0; c < channels; ++c) ptrs[(size_t) c] = chunk.getReadPointer (c);
                return wavWriters[0]->writeFromFloatArrays (ptrs.data(), channels, n);
            }

            std::vector<std::vector<uint8_t>> bytes ((size_t) channels);
            if (spec.dsdFrom == DsdFrom::dop)
            {
                for (int c = 0; c < channels; ++c)
                {
                    bytes[(size_t) c].resize ((size_t) n * 2);
                    dop[(size_t) c].process (chunk.getReadPointer (c), n, bytes[(size_t) c].data());
                }
            }
            else if (pool != nullptr)
            {
                // a channel per job: modulating to DSD is the heavy part
                std::atomic<int> left { channels };
                juce::WaitableEvent done;
                for (int c = 0; c < channels; ++c)
                    pool->addJob ([this, c, n, &chunk, &bytes, &left, &done]
                    {
                        encoders[(size_t) c]->push (chunk.getReadPointer (c), n, bytes[(size_t) c]);
                        if (left.fetch_sub (1) == 1) done.signal();
                    });
                done.wait (-1);
            }
            else
                for (int c = 0; c < channels; ++c) encoders[(size_t) c]->push (chunk.getReadPointer (c), n, bytes[(size_t) c]);
            return writeDsd (bytes);
        }

        juce::int64 reserve() const
        {
            return testReserve > 0 ? testReserve : (juce::int64) 1'000'000'000;   // 1 GB stays free
        }

        void run() override
        {
            juce::AudioBuffer<float> chunk (juce::jmax (1, channels), 8192);
            auto lastCheck = juce::Time::getMillisecondCounter();
            for (;;)
            {
                const bool exiting = threadShouldExit() || ! accepting.load();
                int s1, n1, s2, n2;
                fifo.prepareToRead (juce::jmin (fifo.getNumReady(), chunk.getNumSamples()), s1, n1, s2, n2);
                const int n = n1 + n2;
                if (n > 0)
                {
                    for (int c = 0; c < channels; ++c)
                    {
                        float* dst = chunk.getWritePointer (c);
                        if (n1 > 0) juce::FloatVectorOperations::copy (dst, ringData[c] + s1, n1);
                        if (n2 > 0) juce::FloatVectorOperations::copy (dst + n1, ringData[c] + s2, n2);
                    }
                    fifo.finishedRead (n);
                    if (! stoppedEarly.load())
                    {
                        if (writeBlock (chunk, n)) written.fetch_add (n);
                        else setProblem (spec.name + " stopped: writing to " + spec.folder.getFullPathName() + " failed (is the drive full or gone?). The other recorders carried on.");
                    }
                }
                const auto now = juce::Time::getMillisecondCounter();
                if (! stoppedEarly.load() && now - lastCheck > 1000)
                {
                    lastCheck = now;
                    if (spec.folder.getBytesFreeOnVolume() < reserve())
                        setProblem (spec.name + " stopped: the drive holding " + spec.folder.getFullPathName() + " is nearly full ("
                                    + juce::String ((double) reserve() / 1.0e9, 1) + " GB must stay free). The other recorders carried on.");
                }
                if (exiting && fifo.getNumReady() == 0) break;
                if (n == 0) wait (10);
            }
        }
    };

    /** Passes whose files are still being finished (after Stop, on a thread of their own). */
    inline std::atomic<int>& passesFinishing()      { static std::atomic<int> n { 0 }; return n; }

    //==============================================================================
    /** All the recorders of a pass, fed from the interface in one place so they start and stop on the same sample. */
    class Bank : public juce::AudioIODeviceCallback
    {
    public:
        ~Bank() override    { stop(); }

        struct Started
        {
            int recorders = 0;
            juce::StringArray problems;
        };

        /** Message thread. Starts every spec given (those that cannot record are listed in problems). */
        Started start (const std::vector<Spec>& specs, double sampleRate, int deviceInputs, const juce::String& sessionName,
                       juce::int64 timeReferenceSamples, const juce::String& passName = {})
        {
            Started s;
            stop();
            auto next = std::make_unique<Running>();
            const auto stamp = passName.isNotEmpty() ? passName : juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S");
            for (auto& spec : specs)
            {
                if (const auto why = spec.check (sampleRate, deviceInputs); why.isNotEmpty()) { s.problems.add (why); continue; }
                const auto takeName = (sessionName.isNotEmpty() ? sessionName + " " : juce::String()) + spec.name + " " + stamp;
                auto r = std::make_unique<Recorder> (spec, sampleRate, takeName, sessionName, timeReferenceSamples);
                if (auto* t = testHooks.count (spec.name) ? &testHooks[spec.name] : nullptr) { r->testWriteDelayMs = t->first; r->testReserve = t->second; }
                juce::String error;
                if (! r->begin (error)) { s.problems.add (error); continue; }
                next->recorders.push_back (std::move (r));
            }
            s.recorders = (int) next->recorders.size();
            if (s.recorders > 0)
            {
                owned = std::move (next);
                live.store (owned.get());
            }
            return s;
        }

        /** The recorders of one pass, once stopped: their files are finished by finish(). */
        struct Pass
        {
            std::vector<std::unique_ptr<Recorder>> recorders;
            std::atomic<juce::int64> startSample { -1 };
        };

        /** Message thread: stops feeding every recorder of the pass, on the same sample. Quick: what is
            still in their buffers is written by finish(), which can run on another thread. */
        std::shared_ptr<Pass> detach()
        {
            if (owned == nullptr) return {};
            live.store (nullptr);
            for (int i = 0; i < 2000 && inside.load() != 0; ++i) juce::Thread::sleep (1);
            return std::shared_ptr<Pass> (owned.release());
        }

        /** Any thread: writes what is left, closes the files, and says what each recorder made. */
        static std::vector<Take> finish (Pass& pass)
        {
            ++passesFinishing();
            struct Done { ~Done() { --passesFinishing(); } } done;
            std::vector<Take> takes;
            const auto start = pass.startSample.load();
            for (auto& r : pass.recorders) { r->setStartSample (juce::jmax ((juce::int64) 0, start)); r->finish(); takes.push_back (r->getTake()); }
            pass.recorders.clear();
            return takes;
        }

        /** Message thread. Stops every recorder of the pass on the same sample and returns what each made. */
        std::vector<Take> stop()
        {
            auto p = detach();
            return p != nullptr ? finish (*p) : std::vector<Take> {};
        }

        bool isRunning() const noexcept                 { return live.load() != nullptr; }

        /** Message thread: how long the running pass has been recording, in samples. */
        juce::int64 passSamples() const noexcept
        {
            if (owned == nullptr || live.load() == nullptr) return 0;
            const auto s = owned->startSample.load();
            return s < 0 ? 0 : counter.load() - s;
        }

        /** Message thread, at quit: lets files still being finished get their headers. */
        static void waitForFinishing (int timeoutMs)
        {
            for (int t = 0; t < timeoutMs && passesFinishing().load() > 0; t += 10) juce::Thread::sleep (10);
        }
        juce::int64 deviceSample() const noexcept       { return counter.load(); }

        /** Names of the running recorders that stopped early, with why (message thread, polled). */
        juce::StringArray problems() const
        {
            juce::StringArray p;
            if (owned != nullptr) for (auto& r : owned->recorders) if (r->hasStopped()) p.add (r->problem());
            return p;
        }

        juce::StringArray runningNames() const
        {
            juce::StringArray p;
            if (owned != nullptr) for (auto& r : owned->recorders) p.add (r->getSpec().name);
            return p;
        }

        /** Self-test: a recorder of this name writes slowly (ms a write) or must keep this much free (bytes). */
        std::map<juce::String, std::pair<int, juce::int64>> testHooks;

        //==============================================================================
        /** Audio thread (the self-test drives it directly): one block of the interface's inputs. */
        void process (const float* const* in, int numIn, int n) noexcept
        {
            const auto base = counter.fetch_add (n);
            const Inside scope (inside);
            auto* r = live.load();
            if (r == nullptr) return;
            juce::int64 none = -1;
            r->startSample.compare_exchange_strong (none, base);
            for (auto& rec : r->recorders) rec->push (in, numIn, n);
        }

        void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
            process (in, numIn, n);
        }
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
        void audioDeviceStopped() override {}

    private:
        using Running = Pass;
        struct Inside
        {
            explicit Inside (std::atomic<int>& c) noexcept : count (c) { count.fetch_add (1); }
            ~Inside() { count.fetch_sub (1); }
            std::atomic<int>& count;
        };
        std::unique_ptr<Running> owned;
        std::atomic<Running*> live { nullptr };
        std::atomic<juce::int64> counter { 0 };
        std::atomic<int> inside { 0 };
    };
}

// Self-test group 241: Separate Stems on clips of any length. 28 Dec 2026: on a long clip the app reached 129 GB on a 32 GB
// Mac, and the system restarted. The cleaning held every stem's spectra for the whole clip (1 GB a minute with six stems), the
// separator held every stem at full length twice, nothing was worked out before it began, Cancel was heard too rarely while the
// stems were cleaned, and nothing stopped a job that took too much. Stand-in models are used (they need no weights): the real
// ones are in the robot's Separate Stems step and group 38's.
#include "../src/stems/SeparateStems.h"
#include "../src/ui/ProgressJob.h"
#include "PurifyBuild81.h"
#include <csignal>
#include <sys/resource.h>

namespace stemslongtest
{
    namespace st = tonkori::stems;
    namespace pu = tonkori::stems::purify;
    namespace a2m = tonkori::a2m;
    using tonkori::numbers::fixed;

    inline double gigabytes (double bytes) { return bytes / (1024.0 * 1024.0 * 1024.0); }

    /** The most the app holds while it lives, read every few milliseconds. */
    struct Peak
    {
        /** The least the app has held at the start of any of them. A Mac's allocator does not hand everything back at once, and
            what the test before took must not hide what this one takes. */
        static juce::int64 leastHeld()
        {
            static juce::int64 least = std::numeric_limits<juce::int64>::max();
            return least = juce::jmin (least, (juce::int64) tonkori::perf::memoryBytes());
        }
        Peak() : least (leastHeld()), start ((juce::int64) tonkori::perf::memoryBytes()),
                 reader ([this] { while (! done) { most = juce::jmax (most.load(), (juce::int64) tonkori::perf::memoryBytes()); std::this_thread::sleep_for (std::chrono::milliseconds (5)); } }) {}
        ~Peak() { stop(); }
        /** Over the least ever held, in GB: all that this one and those before it took and has not gone back. */
        double stop() { done = true; if (reader.joinable()) reader.join(); return over (least); }
        /** Over what was held when it began. */
        double overStart() { stop(); return over (start); }
        const juce::int64 least, start;
    private:
        double over (juce::int64 from) const { return gigabytes ((double) juce::jmax ((juce::int64) 0, most.load() - from)); }
        std::atomic<juce::int64> most { 0 };
        std::atomic<bool> done { false };
        std::thread reader;
    };

    /** Hands back what the allocator keeps after the last test, so that a peak is what this one takes. */
    inline void settle() { tonkori::memory::handBack(); }

    //==============================================================================
    // Six instruments as functions of time, and what a separator would hand over for each: its own part, 6 % of the others and
    // a floor at about -70 dB.
    inline float noiseAt (juce::int64 i, juce::uint32 seed)
    {
        auto x = (juce::uint64) i * 0x9E3779B97F4A7C15ull + seed * 0xD1B54A32D192ED03ull;
        x ^= x >> 31; x *= 0x94D049BB133111EBull; x ^= x >> 29;
        return (float) ((double) (x >> 11) / 4503599627370496.0 - 1.0);
    }

    inline float voice (int j, juce::int64 i, double fs)
    {
        const double t = (double) i / fs, tp = juce::MathConstants<double>::twoPi;
        const auto beat = (juce::int64) (t / 0.5);
        const double u = t - (double) beat * 0.5;
        const auto saw = [&] (double f, int h) { double s = 0; for (int k = 1; k <= h; ++k) s += std::sin (tp * f * k * t) / k; return s; };
        static const double root[] = { 55.0, 65.41, 73.42, 49.0 };
        const double r = root[(beat / 4) % 4];
        switch (j)
        {
            case 0: return (float) (0.5 * std::sin (tp * 60.0 * u + 6.0 * std::exp (-u * 40.0)) * std::exp (-u * 12.0) + 0.25 * noiseAt (i, 1) * std::exp (-std::fmod (t, 0.25) * 45.0));
            case 1: return (float) (0.22 * saw (r, 5) * std::exp (-u * 1.5));
            case 2:
            {
                if (std::fmod (t, 4.0) >= 2.8) return 0.0f;
                const double ph = r * 4.0 * t + 0.35 * std::sin (tp * 5.5 * t);
                double s = 0;
                for (int k = 1; k <= 8; ++k) s += std::sin (tp * ph * k) / k;
                return (float) (0.15 * s);
            }
            case 3: return (float) (0.07 * (saw (r * 2, 6) + saw (r * 3, 5)) * std::exp (-u * 4.0));
            case 4: return (float) (0.07 * (saw (r * 5, 4) + saw (r * 6, 4)) * std::exp (-std::fmod (t, 1.0) * 2.0));
            default: return (float) (0.04 * (saw (r * 4, 3) + saw (r * 7.5, 3)) + 0.01 * noiseAt (i, 9));
        }
    }

    /** A clip of any length, from `seconds` of music that go round: the mix, and what a separator would give for each part. */
    struct Material
    {
        double fs = 48000.0;
        juce::AudioBuffer<float> mix;
        std::vector<juce::AudioBuffer<float>> stems;
        juce::StringArray names;

        Material (double seconds, st::Quality q, double rate = 48000.0) : fs (rate), names (st::stemNames (q))
        {
            const int n = (int) (seconds * fs), S = names.size();
            mix.setSize (2, n);
            for (int j = 0; j < S; ++j) stems.emplace_back (2, n);
            std::vector<float> v ((size_t) S);
            for (int i = 0; i < n; ++i)
            {
                float all = 0;
                for (int j = 0; j < S; ++j) all += v[(size_t) j] = voice (S == 4 && j == 3 ? 5 : j, i, fs);
                mix.setSample (0, i, all);
                mix.setSample (1, i, 0.8f * all + 1.0e-3f * noiseAt (i, 77));
                for (int j = 0; j < S; ++j)
                {
                    const float x = v[(size_t) j] + 0.06f * (all - v[(size_t) j]);
                    stems[(size_t) j].setSample (0, i, x + 3.0e-4f * noiseAt (i, (juce::uint32) (20 + j)));
                    stems[(size_t) j].setSample (1, i, 0.8f * x + 3.0e-4f * noiseAt (i, (juce::uint32) (40 + j)));
                }
            }
        }

        static pu::Source round (const juce::AudioBuffer<float>& b, juce::int64 length)
        {
            return { length, [&b, length] (juce::int64 start, int n, float* l, float* r)
            {
                const int loop = b.getNumSamples();
                const auto *x = b.getReadPointer (0), *y = b.getReadPointer (1);
                for (int i = 0; i < n; ++i)
                {
                    const auto p = start + i;
                    const bool in = p >= 0 && p < length;
                    l[i] = in ? x[p % loop] : 0.0f;
                    r[i] = in ? y[p % loop] : 0.0f;
                }
                return true;
            } };
        }

        /** The mix as a clip so many seconds long: nothing of it is held but the music that goes round. */
        a2m::ClipStream clip (double seconds) const
        {
            a2m::ClipStream c;
            c.length = (juce::int64) (seconds * fs);
            c.channels = 2;
            c.sampleRate = fs;
            c.open = [this, length = c.length]() -> a2m::ClipStream::Read
            {
                return [source = round (mix, length)] (juce::int64 at, int n, float* const* to) { return source.read (at, n, to[0], to[1]); };
            };
            return c;
        }
    };

    //==============================================================================
    /** A stand-in for a network: each of its sources is a band of the input, and all of them add up to it. `layers` times it asks
        whether to stop, `pause` ms apart, as the real one does between its layers. */
    struct StandIn : public st::Model
    {
        StandIn (int n, int l, int ms) : count (n), layers (l), pause (ms) {}
        bool run (const juce::AudioBuffer<float>& in, std::vector<juce::AudioBuffer<float>>& sources, const std::atomic<bool>& stop) const override
        {
            for (int k = 0; k < layers; ++k)
            {
                if (stop) return false;
                if (pause > 0) std::this_thread::sleep_for (std::chrono::milliseconds (pause));
            }
            const int n = in.getNumSamples();
            sources.clear();
            for (int s = 0; s < count; ++s) sources.emplace_back (2, n);
            for (int ch = 0; ch < 2; ++ch)
            {
                std::vector<double> low ((size_t) count, 0.0);
                const auto* x = in.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                {
                    float rest = x[i];
                    for (int s = 0; s < count - 1; ++s)
                    {
                        low[(size_t) s] += (0.01 * (1 << (s < 5 ? s : 5))) * (rest - low[(size_t) s]);
                        const auto y = (float) low[(size_t) s];
                        sources[(size_t) s].setSample (ch, i, y);
                        rest -= y;
                    }
                    sources.back().setSample (ch, i, rest);
                }
            }
            return ! stop;
        }
        int count, layers, pause;
    };

    /** A stand-in that notes how many of it run at once. */
    struct Counting : public StandIn
    {
        struct Seen { std::atomic<int> now { 0 }, most { 0 }; };
        Counting (int n, std::shared_ptr<Seen> s) : StandIn (n, 10, 20), seen (std::move (s)) {}
        bool run (const juce::AudioBuffer<float>& in, std::vector<juce::AudioBuffer<float>>& sources, const std::atomic<bool>& stop) const override
        {
            const int n = ++seen->now;
            for (int was = seen->most; n > was && ! seen->most.compare_exchange_weak (was, n);) {}
            const bool ran = StandIn::run (in, sources, stop);
            --seen->now;
            return ran;
        }
        std::shared_ptr<Seen> seen;
    };

    inline st::ModelMaker standIns (int layers = 1, int pause = 0)
    {
        return [layers, pause] (const st::ModelFile& f, juce::String&) -> std::shared_ptr<st::Model>
        {
            return std::make_shared<StandIn> (juce::String (f.file).contains ("6s") ? 6 : 4, layers, pause);
        };
    }

    inline juce::AudioBuffer<float> readWav (const juce::File& f)
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        return b;
    }

    /** How far the finished stems with their Residual are from the clip, in dBFS (the worst sample). */
    inline double sumError (const st::Separated& s, const juce::AudioBuffer<float>& clip)
    {
        std::vector<juce::AudioBuffer<float>> parts;
        for (auto& f : s.files) parts.push_back (readWav (f));
        double worst = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < clip.getNumSamples(); ++i)
            {
                double all = 0;
                for (auto& p : parts) all += i < p.getNumSamples() ? (double) p.getSample (ch, i) : 1.0;
                worst = juce::jmax (worst, std::abs (all - (double) clip.getSample (ch, i)));
            }
        return juce::Decibels::gainToDecibels (worst, -300.0);
    }

    inline int workFoldersIn (const juce::File& f) { return f.getNumberOfChildFiles (juce::File::findDirectories, juce::String (st::WorkFolder::prefix) + "*"); }

    /** The long runs that take minutes: on the build Mac always, elsewhere when asked. */
    inline bool longRuns()
    {
       #if JUCE_MAC
        return true;
       #else
        return juce::SystemStats::getEnvironmentVariable ("TONKORI_LONG_STEMS", {}) == "1";
       #endif
    }

    //==============================================================================
    // 1. Cleaning in blocks
    inline void cleaning()
    {
        const Material m (20.0, st::Quality::best);
        const auto clean = [&] (double seconds, double& took, double& longestGap, juce::int64& came)
        {
            const auto n = (juce::int64) (seconds * m.fs);
            std::vector<pu::Source> sources;
            for (auto& s : m.stems) sources.push_back (Material::round (s, n));
            pu::Options o;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            double last = t0;
            longestGap = 0;
            came = 0;
            const auto end = pu::Cleaner (Material::round (m.mix, n), sources, m.names, m.fs, o, [&] (double)
                                          {
                                              const auto now = juce::Time::getMillisecondCounterHiRes();
                                              longestGap = juce::jmax (longestGap, now - last);
                                              last = now;
                                              return true;
                                          }).run ([&] (const float* const*, int k) { came += k; return true; });
            took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            return end == pu::End::done && came == n;
        };
        double one = 0;
        std::vector<double> lengths { 1.0, 10.0 };
        if (longRuns()) lengths.push_back (120.0);
        for (const double minutes : lengths)
        {
            double took = 0, gap = 0;
            juce::int64 came = 0;
            settle();
            Peak peak;
            const bool ran = clean (minutes * 60.0, took, gap, came);
            const double most = peak.stop();
            if (minutes == 1.0) one = most;
            check (ran && most < 2.0 && most < one + 0.15,
                   "Cleaning " + fixed (minutes, 0) + " min of six stems at 48 kHz takes " + fixed (most, 2) + " GB (under 2 GB, and the same for any length; Build 81 took "
                       + fixed (minutes * 1.03, 1) + " GB), " + fixed (took, 1) + " s");
            check (gap < 1000.0, "and asks whether to go on every " + fixed (gap / 1000.0, 2) + " s at the longest");
        }

    }

    // A short clip, against Build 81's cleaning of the same stems. (Last of all: it holds the whole clip in memory as Build 81 did.)
    inline void asBefore()
    {
        const Material m (20.0, st::Quality::best);
        for (const double seconds : { 20.0, 60.0 })
        {
            const auto n = (juce::int64) (seconds * m.fs);
            const auto whole = [&] (const juce::AudioBuffer<float>& b)
            {
                juce::AudioBuffer<float> all (2, (int) n);
                Material::round (b, n).read (0, (int) n, all.getWritePointer (0), all.getWritePointer (1));
                return all;
            };
            const auto mix = whole (m.mix);
            std::vector<juce::AudioBuffer<float>> now, before;
            for (auto& s : m.stems) now.push_back (whole (s));
            before = now;
            juce::AudioBuffer<float> residual, residualBefore;
            pu::Options o;
            purify81::Options o81;
            o81.purity = o.purity;
            const bool ran = pu::process (mix, now, m.names, m.fs, o, residual) && purify81::process (mix, before, m.names, m.fs, o81, residualBefore);
            double worst = -300.0, sum = 0;
            juce::String each;
            for (int j = 0; j < m.names.size(); ++j)
            {
                double e = 0, p = 0;
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < (int) n; ++i)
                    {
                        const double a = now[(size_t) j].getSample (ch, i), b = before[(size_t) j].getSample (ch, i);
                        e += (a - b) * (a - b);
                        p += b * b;
                    }
                const double db = juce::Decibels::gainToDecibels (std::sqrt (e / juce::jmax (1.0e-30, p)), -300.0);
                worst = juce::jmax (worst, db);
                each << (each.isEmpty() ? "" : ", ") << m.names[j] << " " << fixed (db, 0);
            }
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < (int) n; ++i)
                {
                    double all = residual.getSample (ch, i);
                    for (auto& s : now) all += s.getSample (ch, i);
                    sum = juce::jmax (sum, std::abs (all - (double) mix.getSample (ch, i)));
                }
            const double sumDb = juce::Decibels::gainToDecibels (sum, -300.0);
            check (ran && worst < (seconds < 30.0 ? -120.0 : -55.0),
                   fixed (seconds, 0) + " s cleaned in blocks differs from Build 81's result by " + fixed (worst, 0) + " dB at the most (" + each + " dB)");
            check (sumDb < -120.0, "and its stems and Residual add up to the clip (off by " + fixed (sumDb, 0) + " dBFS at the most)");
        }
    }

    //==============================================================================
    // 2. Stems on disk
    inline void onDisk (const juce::File& dir)
    {
        const Material m (20.0, st::Quality::best);
        const auto folder = dir.getChildFile ("Stems long");
        folder.deleteRecursively();
        folder.createDirectory();
        st::SeparateOptions o;
        o.quality = st::Quality::best;
        o.threads = 3;
        double one = 0;
        for (const double minutes : { 3.0, longRuns() ? 12.0 : 6.0 })          // from three minutes on every chunk is as long as it gets
        {
            settle();
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            Peak peak;
            auto s = st::separateClip (m.clip (minutes * 60.0), o, {}, folder, {}, standIns());
            const double most = peak.stop();
            if (minutes == 3.0) one = most;
            juce::int64 bytes = 0;
            for (auto& f : s.files) bytes += f.getSize();
            check (s.error.isEmpty() && ! s.cancelled && s.files.size() == 7 && s.length == (juce::int64) (minutes * 60 * m.fs) && most < 1.5 && most < one + 0.5,
                   "The whole job on " + fixed (minutes, 0) + " min (Best, a Residual, stand-in models) takes " + fixed (most, 2) + " GB (under 1.5 GB for any length: eight chunks at the most are under way or wait for the join, 0.06 GB each); its stems are "
                       + fixed (gigabytes ((double) bytes), 2) + " GB, on disk (" + fixed ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s"
                       + (s.error.isNotEmpty() ? "; " + s.error : juce::String()) + ")");
            check (workFoldersIn (folder) == 1, "and its working folder is there while its stems are");
            s = {};
            check (folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0, "and gone with everything in it once they are done with");
        }

        // the stems and the Residual are the clip, whole and in sections, with a clip of each kind of end
        for (const double section : { 0.0, 7.0 })
            for (const bool pure : { true, false })
            {
                o.section = section;
                o.purity = pure ? 0.6 : 0.0;
                const auto s = st::separateClip (a2m::ClipStream::of (m.mix, m.fs), o, {}, folder, {}, standIns());
                const double off = s.files.size() == 7 ? sumError (s, m.mix) : 0.0;
                check (s.error.isEmpty() && off < -120.0, juce::String (section > 0 ? "In sections" : "Whole") + (pure ? ", cleaned" : ", as separated") + ": the stems and the Residual add up to the clip (off by "
                       + fixed (off, 0) + " dBFS at the most" + (s.error.isNotEmpty() ? "; " + s.error : juce::String()) + ")");
                if (pure || section <= 0) continue;
                // the join is not heard: with nothing cleaned, the sections give what the whole gives
                o.section = 0;
                const auto w = st::separateClip (a2m::ClipStream::of (m.mix, m.fs), o, {}, folder, {}, standIns());
                double worst = 0;
                for (size_t j = 0; j < w.files.size() && j < s.files.size(); ++j)
                {
                    const auto a = readWav (w.files[j]), b = readWav (s.files[j]);
                    for (int i = 0; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i) worst = juce::jmax (worst, (double) std::abs (a.getSample (0, i) - b.getSample (0, i)));
                }
                check (w.files.size() == 7 && worst < 1.0e-3, "and three sections joined are the whole within " + fixed (juce::Decibels::gainToDecibels (worst, -300.0), 0) + " dBFS: no join is heard");
            }
        o.section = 0;
        o.purity = 0.6;

        // the plan's number of chunks is a promise the memory may not keep: when there is no room for another, one runs at a time.
        // (How much is held is said, as how much the Mac has is. It was measured once, and by then the self-test itself could hold
        // more than 1.8 GB. That is a large session to the guard, which lets one take a quarter of the Mac's memory more: room for
        // four, and rightly. So on a build Mac it failed now and then, last on 1 Jan 2027. That case is asked for by itself now)
        {
            const auto wasTotal = tonkori::memory::total();
            const auto wasHeld = tonkori::memory::held();
            constexpr juce::int64 mb = 1024 * 1024;
            st::SeparateOptions four;
            four.threads = 4;
            bool ran = true;
            const auto atOnce = [&] (juce::int64 held, juce::int64 all)
            {
                tonkori::memory::held() = [held] { return held; };
                tonkori::memory::total() = [all] { return all; };
                auto seen = std::make_shared<Counting::Seen>();
                const auto s = st::separateClip (m.clip (100.0), four, {}, folder, {}, [seen] (const st::ModelFile&, juce::String&) { return std::make_shared<Counting> (4, seen); });
                ran = ran && s.error.isEmpty() && s.files.size() == 5;
                return (int) seen->most;
            };
            const int roomy = atOnce (600 * mb, 64 * 1024 * mb), tight = atOnce (600 * mb, (600 + 512) * mb * 100 / 75), large = atOnce (10240 * mb, 16384 * mb);
            // room for the model and three chunks, and nothing more held yet by those that have only just begun: not four, all begun in the same moment
            const int three = atOnce (600 * mb, (600 + 340 + 3 * 640 + 160) * mb * 100 / 75 * 100 / 95);
            tonkori::memory::total() = wasTotal;
            tonkori::memory::held() = wasHeld;
            check (ran && roomy == 4 && tight == 1, "Four chunks at a time with room for them (" + juce::String (roomy) + "), and one at a time without (" + juce::String (tight) + "): the job slows down, it is not stopped");
            // (10 GB held on a 16 GB Mac: the usual three quarters leave room for one beside it, the quarter more for four)
            check (ran && large == 4, "and a large session may take a quarter of the Mac's memory more than it holds, so there four go on at once (" + juce::String (large) + ")");
            check (ran && three == 3, "A chunk that has only just begun is reckoned at what it will take: where three have room, three go on at once (" + juce::String (three) + ")");
        }

        // a disk with no room: files here may grow to 8 MB (the kernel's limit), as if the disk were full
        {
            struct rlimit was {};
            ::getrlimit (RLIMIT_FSIZE, &was);
            auto* old = std::signal (SIGXFSZ, SIG_IGN);
            auto now = was;
            now.rlim_cur = 8 * 1024 * 1024;
            ::setrlimit (RLIMIT_FSIZE, &now);
            const auto s = st::separateClip (m.clip (60.0), o, {}, folder, {}, standIns());
            ::setrlimit (RLIMIT_FSIZE, &was);
            std::signal (SIGXFSZ, old);
            check (s.error.contains ("could not be written") && s.files.empty() && ! s.cancelled, "A disk that fills up in the middle stops the job, and says so (" + s.error + ")");
            std::this_thread::sleep_for (std::chrono::milliseconds (100));
            check (folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0, "and leaves no file behind");
        }
        // a model that cannot be made, one that fails, and one that gives samples that are not numbers
        {
            struct Broken : public st::Model
            {
                explicit Broken (bool n) : nan (n) {}
                bool run (const juce::AudioBuffer<float>& in, std::vector<juce::AudioBuffer<float>>& sources, const std::atomic<bool>&) const override
                {
                    if (! nan) return false;
                    for (int s = 0; s < 6; ++s) { sources.emplace_back (2, in.getNumSamples()); sources.back().clear(); }
                    sources[0].setSample (0, 1000, std::numeric_limits<float>::quiet_NaN());
                    return true;
                }
                bool nan;
            };
            const auto none = st::separateClip (m.clip (20.0), o, {}, folder, {}, [] (const st::ModelFile& f, juce::String& e) -> std::shared_ptr<st::Model> { e = juce::String ("Could not load ") + f.file; return {}; });
            const auto fails = st::separateClip (m.clip (20.0), o, {}, folder, {}, [] (const st::ModelFile&, juce::String&) { return std::make_shared<Broken> (false); });
            const auto nan = st::separateClip (m.clip (20.0), o, {}, folder, {}, [] (const st::ModelFile&, juce::String&) { return std::make_shared<Broken> (true); });
            check (none.error.startsWith ("Could not load") && fails.error == "The model could not run" && nan.error.contains ("Drums stem came out with samples that are not numbers")
                       && folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0,
                   "A model that cannot be loaded, one that fails and one whose stems are not numbers each stop the job with the reason, and no file stays (" + nan.error + ")");
        }
        // the finished stems gone before their MIDI (the disk was taken out): said, where it ended the app
        {
            auto midi = o;
            midi.toMidi = true;
            const auto s = st::separateClip (m.clip (20.0), midi, {}, folder, [&] (double, const juce::String& what)
            {
                if (what.startsWith ("Converting"))
                    for (auto& f : folder.findChildFiles (juce::File::findFiles, true, "*.wav")) f.deleteFile();
                return true;
            }, standIns());
            check (s.error.contains ("could not be read back") && s.files.empty(), "Finished stems that vanish before their MIDI stop the job, and it says so (" + s.error + ")");
        }
        // a folder left by an app that ended in the middle of a job goes when the next is made; one in use stays
        {
            const auto dead = folder.getChildFile (juce::String (st::WorkFolder::prefix) + "999999999-1"), alive = folder.getChildFile (juce::String (st::WorkFolder::prefix) + juce::String ((int) ::getpid()) + "-77");
            dead.createDirectory(); alive.createDirectory();
            dead.getChildFile ("stem 1.raw").replaceWithText ("left");
            const auto w = st::WorkFolder::make (folder);
            check (w != nullptr && ! dead.exists() && alive.isDirectory(), "Working files left by a crash are removed by the next job; another job's stay");
            alive.deleteRecursively();
        }
        folder.deleteRecursively();
    }

    //==============================================================================
    // 3. Checked before starting
    inline void planned()
    {
        using tonkori::memory::amount;
        const auto gb = [] (double g) { return (juce::int64) (g * 1024.0 * 1024.0 * 1024.0); };
        st::Machine mac;
        mac.memory = gb (32); mac.available = gb (24); mac.held = gb (1.5); mac.disk = gb (400); mac.diskName = "Macintosh HD"; mac.cores = 10;
        const std::vector<st::ClipLength> film { { (juce::int64) 120 * 60 * 48000, 48000.0 } };
        st::SeparateOptions best;
        best.quality = st::Quality::best;

        const auto p = st::planFor (film, best, mac);
        const auto limit = tonkori::memory::limitFor (mac.memory, mac.held);
        check (p.fits() && p.threads >= 6 && p.threads <= 8 && mac.held + p.memory <= limit && limit < gb (28) && mac.held + p.memory < gb (21),
               "120 minutes in Best on a 32 GB Mac fits: " + juce::String (p.threads) + " chunks at a time, " + amount (mac.held + p.memory) + " of memory at the most (Build 81: over 140 GB)");
        check (std::abs (amount ((juce::int64) p.diskAfter).getDoubleValue() - 18.0) <= 1.0 && p.whole.diskWorking > p.diskAfter && p.whole.diskWorking < gb (40),
               "and says what the disk needs: " + amount (p.whole.diskWorking) + " while it works, " + amount (p.diskAfter) + " after");
        const auto words = st::wordsFor (p, {});
        check (words.contains ("Length: 2 h") && words.contains ("of this Mac's 32 GB") && words.contains ("400 GB free") && words.contains ("Time: about ") && ! words.contains ("won't"),
               "The dialog shows all of it: " + words.replace ("\n", " / "));

        // the same memory for ten minutes as for two hours; a shorter time and less disk
        const auto ten = st::planFor ({ { (juce::int64) 10 * 60 * 48000, 48000.0 } }, best, mac);
        check (ten.memory == p.memory && ten.whole.seconds < p.whole.seconds / 10 && ten.whole.diskWorking < p.whole.diskWorking / 10, "Ten minutes take the memory two hours take, and a twelfth of the time and the disk");
        st::SeparateOptions fast;
        const auto f = st::planFor (film, fast, mac);
        check (f.whole.seconds < p.whole.seconds / 3 && f.whole.diskWorking < p.whole.diskWorking, "Fast is shorter than Best (" + st::plan::time (f.whole.seconds) + " and " + st::plan::time (p.whole.seconds) + ", at the build Mac's pace)");

        // a disk with room for the stems but not for the working files too: in sections
        mac.disk = p.diskAfter + gb (6);
        const auto tight = st::planFor (film, best, mac);
        const auto said = st::wordsFor (tight, {});
        check (! tight.fits() && tight.canRun() && tight.sections.section >= 60.0 && tight.sections.diskWorking + st::plan::diskSpare <= mac.disk && said.contains ("won't fit") && said.contains ("In sections of"),
               "With " + amount (mac.disk) + " free the whole won't fit, and sections do: " + said.fromFirstOccurrenceOf ("\n\n", false, false));
        // and one without room for the stems themselves
        mac.disk = gb (5);
        const auto none = st::planFor (film, best, mac);
        check (! none.canRun() && st::wordsFor (none, {}).contains ("not even in sections"), "With 5 GB free it can't be begun, and says so: " + st::wordsFor (none, {}).fromFirstOccurrenceOf ("\n\n", false, false));

        // smaller Macs get fewer chunks at a time, and none is ever asked for more than the guard allows
        bool safe = true;
        juce::String sizes;
        for (const double size : { 8.0, 16.0, 24.0, 32.0, 64.0, 128.0 })
        {
            st::Machine other = mac;
            other.memory = gb (size); other.available = gb (size * 0.7); other.disk = gb (400);
            const auto q = st::planFor (film, best, other);
            safe = safe && q.memoryFits && other.held + q.memory <= tonkori::memory::limitFor (other.memory, other.held);
            sizes << (sizes.isEmpty() ? "" : ", ") << fixed (size, 0) << " GB: " << q.threads;
        }
        check (safe, "Chunks at a time by the Mac's memory: " + sizes);
        // a busy Mac: less is free, so fewer at a time; a session that fills the memory: refused
        mac.disk = gb (400);
        mac.available = gb (7);
        check (st::planFor (film, best, mac).threads < p.threads, "With other programs holding most of the memory, fewer chunks at a time (" + juce::String (st::planFor (film, best, mac).threads) + ")");
        mac.memory = gb (8); mac.held = gb (6); mac.available = gb (1);
        const auto full = st::planFor (film, best, mac);
        check (! full.canRun() && st::wordsFor (full, {}).contains ("won't fit in memory"), "A session that already fills an 8 GB Mac: not begun, and the reason said");
        // the build Mac: 7 GB, and the app holding 1.4 of them by the end of the robot's session. One chunk at a time ran there
        // (3 GB, before the network was one graph): it was refused, for the margin in the figure that is shown (29 Dec 2026)
        mac.memory = gb (7); mac.held = gb (1.45); mac.available = 0; mac.cores = 3;
        const auto small = st::planFor ({ { (juce::int64) 5 * 48000, 48000.0 } }, fast, mac);
        check (small.canRun() && small.threads >= 1, "A 7 GB Mac with a session of 1.45 GB still separates, " + juce::String (small.threads) + " at a time");
        check (st::plan::time (7200) == "2 h" && st::plan::time (12000) == "3 h 20 min" && st::plan::time (45) == "45 s" && st::plan::time (600) == "10 min", "Times are said as people say them");

        // the pace this Mac shows is the pace of the next estimate
        const double pace = st::Pace::measuredPace (600.0, 1200.0, 6);
        st::Pace known; known.best = pace; known.measured = true;
        mac.memory = gb (32); mac.held = gb (1.5); mac.available = gb (24); mac.cores = 6;
        const auto again = st::planFor ({ { (juce::int64) 1200 * 48000, 48000.0 } }, best, mac, known);
        check (std::abs (again.whole.seconds - 600.0) < 300.0 && ! st::wordsFor (again, known).contains ("first guess"), "After a run of 10 min the next estimate for the same clip is " + st::plan::time (again.whole.seconds));
    }

    //==============================================================================
    // 4. Cancel
    inline void cancelled (te::Engine& engine, const juce::File& dir)
    {
        // a session with the clip in it: whatever stage Cancel comes at, not a thing in it changes, on disk either
        const Material m (10.0, st::Quality::best);
        const auto folder = dir.getChildFile ("Stems cancel");
        folder.deleteRecursively();
        const auto audio = folder.getChildFile ("Audio Files");
        audio.createDirectory();
        const auto wav = audio.getChildFile ("Song.wav");
        {
            juce::WavAudioFormat w;
            std::unique_ptr<juce::AudioFormatWriter> writer (w.createWriterFor (wav.createOutputStream().release(), m.fs, 2, 32, {}, 0));
            for (int k = 0; k < 4; ++k) writer->writeFromAudioSampleBuffer (m.mix, 0, m.mix.getNumSamples());      // forty seconds
        }
        folder.getChildFile ("Cancel.tki").create();                            // a session that is there: its clips' paths are worked out from it
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Cancel.tki"));
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit)[0];
        auto clip = track->insertWaveClip ("Song", wav, { { te::TimePosition(), te::TimePosition::fromSeconds (40.0) }, te::TimeDuration() }, false);
        a2m::ClipStream source;
        const bool open = clip != nullptr && a2m::ClipStream::of (*clip, source);
        check (open && source.length == 40 * 48000, "The session's clip is opened without its audio being read (" + juce::String (source.length) + " samples" + (clip == nullptr ? ", no clip" : "") + ")");
        if (! open) return;
        edit->getUndoManager().clearUndoHistory();
        const auto before = edit->state.toXmlString();
        const auto filesBefore = audio.findChildFiles (juce::File::findFilesAndDirectories, true).size();

        st::SeparateOptions o;
        o.quality = st::Quality::best;
        o.toMidi = true;
        o.threads = 2;
        // where each stage begins, from a run to the end; the longest it went without asking
        std::map<juce::String, std::pair<double, double>> span;
        double last = juce::Time::getMillisecondCounterHiRes(), gap = 0;
        juce::String gapIn, stage;
        auto full = st::separateClip (source, o, {}, audio, [&] (double p, const juce::String& what)
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (now - last > gap) { gap = now - last; gapIn = stage + " to " + what; }
            last = now;
            stage = what;
            auto& s = span.try_emplace (what, p, p).first->second;
            s.second = p;
            return true;
        }, standIns (20, 10));
        check (full.error.isEmpty() && full.midi.size() == 7 && gap < 1000.0, "A whole job asks whether to go on at least every " + fixed (gap / 1000.0, 2) + " s (" + gapIn + ")" + full.error);
        full = {};
        double slowest = 0;
        int stages = 0;
        juce::String each;
        bool clean = true;
        for (auto& [what, s] : span)
            for (const double part : { 0.0, 0.5 })
            {
                if (what == "Done" || (part > 0 && s.second <= s.first)) continue;
                const double at = s.first + part * (s.second - s.first);
                double pressed = 0;
                std::atomic<bool> stop { false };
                // pressed by another thread's clock, a moment after the stage is reached: as a person does, not when it suits the work
                std::thread presser;
                auto r = st::separateClip (source, o, {}, audio, [&, name = what] (double p, const juce::String& now)
                {
                    if (! presser.joinable() && now == name && p >= at)
                        presser = std::thread ([&] { std::this_thread::sleep_for (std::chrono::milliseconds (30)); pressed = juce::Time::getMillisecondCounterHiRes(); stop = true; });
                    return ! stop;
                }, standIns (20, 10));
                const auto ended = juce::Time::getMillisecondCounterHiRes();
                if (presser.joinable()) presser.join();
                if (! r.cancelled) continue;                            // the stage was over sooner than a person can press
                ++stages;
                const double took = (ended - pressed) / 1000.0;
                if (took > slowest) { slowest = took; each = what; }
                clean = clean && r.files.empty() && r.error.isEmpty() && workFoldersIn (audio) == 0
                              && audio.findChildFiles (juce::File::findFilesAndDirectories, true).size() == filesBefore;
            }
        check (stages >= 10 && slowest < 2.0, "Cancel at " + juce::String (stages) + " points of the job, in each of its stages: stopped within " + fixed (slowest, 2) + " s (the slowest: " + each + ")");
        const bool same = edit->state.toXmlString() == before, untouched = ! edit->getUndoManager().canUndo();
        check (clean && same && untouched, juce::String (clean ? "" : "[files] ") + (same ? "" : "[state] ") + (untouched ? "" : "[undo] ") + "and each time the session and its Audio Files are as they were, with no working file left");

        // a real network's layer can take seconds: the job does not wait for it
        {
            std::atomic<bool> stop { false };
            double pressed = 0;
            std::thread presser ([&] { std::this_thread::sleep_for (std::chrono::milliseconds (900)); pressed = juce::Time::getMillisecondCounterHiRes(); stop = true; });
            const auto r = st::separateClip (source, o, {}, audio, [&] (double, const juce::String&) { return ! stop; }, standIns (4, 3000));
            const auto took = (juce::Time::getMillisecondCounterHiRes() - pressed) / 1000.0;
            presser.join();
            check (r.cancelled && took < 2.0 && workFoldersIn (audio) == 0, "Cancel in the middle of a model's layer of 3 s: stopped in " + fixed (took, 2) + " s, and its files are gone");
            std::this_thread::sleep_for (std::chrono::milliseconds (3200));      // the workers' own end, before the test's
        }
        // nor for a model that is slow to load
        {
            std::atomic<bool> stop { false };
            double pressed = 0;
            std::thread presser ([&] { std::this_thread::sleep_for (std::chrono::milliseconds (900)); pressed = juce::Time::getMillisecondCounterHiRes(); stop = true; });
            const auto r = st::separateClip (source, o, {}, audio, [&] (double, const juce::String&) { return ! stop; }, [] (const st::ModelFile&, juce::String&) -> std::shared_ptr<st::Model>
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (4000));
                return std::make_shared<StandIn> (6, 1, 0);
            });
            const auto took = (juce::Time::getMillisecondCounterHiRes() - pressed) / 1000.0;
            presser.join();
            check (r.cancelled && r.error.isEmpty() && took < 2.0 && workFoldersIn (audio) == 0, "Cancel while a model takes 4 s to load: stopped in " + fixed (took, 2) + " s");
            std::this_thread::sleep_for (std::chrono::milliseconds (4200));
        }

        // placed: the finished files move into Audio Files, and one Undo takes the tracks away
        {
            const auto done = st::separateClip (source, o, {}, audio, {}, standIns());
            edit->getUndoManager().beginNewTransaction ("Separate Stems");
            const auto placed = st::place (*clip, source, done);
            int there = 0;
            for (auto* t : placed.stemTracks)
                if (auto* c = dynamic_cast<te::WaveAudioClip*> (t->getClips().getFirst()); c != nullptr && c->getOriginalFile().existsAsFile() && c->getOriginalFile().getParentDirectory() == audio
                                                                                            && std::abs (c->getPosition().getLength().inSeconds() - 40.0) < 1.0e-6) ++there;
            check (placed.error.isEmpty() && placed.stemTracks.size() == 7 && there == 7 && placed.group != nullptr && clip->isMuted(),
                   "The seven stems are placed from their finished files, moved into Audio Files (" + placed.error + ")");
            edit->getUndoManager().undo();
            check (te::getAudioTracks (*edit).size() == 1 && ! clip->isMuted(), "and one Undo brings the session back");

            // a finished file that has gone (the disk was taken out): no track is made and none of the others stays
            auto broken = st::separateClip (source, o, {}, audio, {}, standIns());
            const int files = audio.getNumberOfChildFiles (juce::File::findFiles);
            broken.files[3].deleteFile();
            const auto refused = st::place (*clip, source, broken);
            check (refused.error.isNotEmpty() && te::getAudioTracks (*edit).size() == 1 && ! clip->isMuted() && audio.getNumberOfChildFiles (juce::File::findFiles) == files,
                   "Stems that cannot all be placed are not placed at all (" + refused.error.upToFirstOccurrenceOf ("/", false, false) + "...)");
        }

        // a reversed clip gives the audio that is heard: its file, turned round
        {
            const auto ramp = audio.getChildFile ("Ramp.wav");
            juce::AudioBuffer<float> b (1, 48000);
            for (int i = 0; i < 48000; ++i) b.setSample (0, i, (float) i / 48000.0f);
            {
                juce::WavAudioFormat w;
                std::unique_ptr<juce::AudioFormatWriter> writer (w.createWriterFor (ramp.createOutputStream().release(), 48000.0, 1, 32, {}, 0));
                writer->writeFromAudioSampleBuffer (b, 0, 48000);
            }
            auto rc = track->insertWaveClip ("Ramp", ramp, { { te::TimePosition::fromSeconds (200.0), te::TimePosition::fromSeconds (200.5) }, te::TimeDuration::fromSeconds (0.25) }, false);
            rc->setIsReversed (true);
            const float expected = 1.0f - (float) rc->getPosition().getOffset().inSeconds() - 1.0f / 48000.0f;
            const auto heard = [&] (const char* when)
            {
                st::ClipStereo c;
                const bool read = st::readClipStereo (*rc, c);
                check (read && std::abs (c.audio.getSample (0, 0) - expected) < 1.0e-4f && c.audio.getSample (1, 0) > c.audio.getSample (1, 1000),
                       juce::String ("A reversed clip is separated as it is heard, ") + when + ": from " + fixed (read ? c.audio.getSample (0, 0) : 0.0f, 3) + " down (" + fixed (expected, 3) + " expected)");
            };
            heard ("before the engine has turned its file round");
            for (int k = 0; k < 100 && ! (rc->getAudioFile().getFile() != ramp && rc->getAudioFile().getFile().existsAsFile()); ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            if (rc->getAudioFile().getFile() != ramp && rc->getAudioFile().getFile().existsAsFile()) heard ("and after");
        }
        clip = nullptr;
        edit = nullptr;
        folder.deleteRecursively();
    }

    //==============================================================================
    // 5. The memory guard
    inline void guarded()
    {
        namespace mem = tonkori::memory;
        const auto gb = [] (double g) { return (juce::int64) (g * 1024.0 * 1024.0 * 1024.0); };
        check (mem::limitFor (gb (32), gb (2)) < gb (21) && mem::limitFor (gb (32), gb (2)) > gb (20) && mem::limitFor (gb (32), gb (16)) == juce::jmin (gb (32) / 100 * 85, gb (24)) && mem::limitFor (gb (32), gb (26)) <= gb (28)
                   && mem::limitFor (gb (8), gb (7.5)) > gb (7.5),
               "The guard's limit on a 32 GB Mac: " + mem::amount (mem::limitFor (gb (32), gb (2))) + " with a small session, " + mem::amount (mem::limitFor (gb (32), gb (16))) + " with one that holds 16 GB; small jobs always run");

        /** Takes memory without end, as a fault would (this one gives up at 3 GB, so that a broken guard fails a check and not the machine). */
        struct Runaway : public tonkori::ProgressWindow
        {
            Runaway() : ProgressWindow ("Running away...", true, true, 10000) {}
            void run() override
            {
                for (int k = 0; k < 192 && ! threadShouldExit(); ++k)
                {
                    taken.emplace_back ((size_t) 16 * 1024 * 1024);
                    for (size_t i = 0; i < taken.back().size(); i += 512) taken.back()[i] = (char) (i * 31 + (size_t) k);
                    juce::Thread::sleep (8);
                }
                most = (double) taken.size() * 16.0 / 1024.0;
                taken.clear();
                taken.shrink_to_fit();
            }
            std::vector<std::vector<char>> taken;
            double most = 0;
        };
        const auto wasTotal = mem::total();
        const auto wasSay = mem::say();
        juce::String said;
        mem::say() = [&] (const juce::String& why) { said = why; };
        // a Mac on which half a gigabyte more is too much
        const auto held = (juce::int64) tonkori::perf::memoryBytes();
        const auto all = (held + gb (0.5)) * 100 / 75;
        mem::total() = [all] { return all; };
        const auto limit = mem::limitFor (all, held);
        {
            Runaway job;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const bool finished = tonkori::runCancellable (job);
            const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            check (! finished && tonkori::progressWasCancelled() && job.most > 0.2 && job.most < gigabytes ((double) (limit - held)) + 0.4,
                   "A job that takes memory without end is stopped at " + fixed (job.most, 2) + " GB (" + fixed (gigabytes ((double) (limit - held)), 2) + " GB were left to it), after " + fixed (took, 1) + " s");
            check (said.contains ("Running away") && said.contains ("was stopped") && said.contains ("The session is as it was"), "and the reason is said: " + said.replace ("\n", " "));
        }
        said = {};
        struct Small : public tonkori::ProgressWindow
        {
            Small() : ProgressWindow ("Small...", true, true, 10000) {}
            void run() override { for (int k = 0; k < 30 && ! threadShouldExit(); ++k) juce::Thread::sleep (10); }
        } small;
        check (tonkori::runCancellable (small) && said.isEmpty() && ! tonkori::progressWasCancelled(), "The app runs on: the next job runs to its end, with nothing said");
        mem::total() = wasTotal;
        mem::say() = wasSay;

        // every job behind a progress window goes through the guard, and asks whether to stop
        const juce::File src = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src");
        juce::StringArray past, deaf;
        int jobs = 0;
        for (auto& f : src.findChildFiles (juce::File::findFiles, true, "*.h;*.cpp;*.inc"))
        {
            if (f.getFullPathName().contains ("/vendor/") || f.getFileName() == "ProgressJob.h") continue;
            const auto text = f.loadFileAsString();
            if (! text.contains ("ProgressWindow")) continue;
            const auto lines = juce::StringArray::fromLines (text);
            for (int i = 0; i < lines.size(); ++i)
            {
                if (lines[i].contains (".runThread") || lines[i].contains ("->runThread") || lines[i].contains ("->launchThread") || lines[i].contains (".launchThread")) past.add (f.getFileName() + ":" + juce::String (i + 1));
                if (! lines[i].contains (": public tonkori::ProgressWindow") && ! lines[i].contains (": public ProgressWindow")) continue;
                ++jobs;
                bool asks = false;
                const auto indent = lines[i].initialSectionContainingOnly (" ");
                for (int k = i + 1; k < juce::jmin (lines.size(), i + 120); ++k)
                {
                    asks = asks || lines[k].contains ("threadShouldExit") || lines[k].contains ("currentThreadShouldExit");
                    if (lines[k].startsWith (indent + "}")) break;
                }
                if (! asks) deaf.add (f.getFileName() + ":" + juce::String (i + 1));
            }
        }
        check (jobs > 5 && past.isEmpty() && deaf.isEmpty(), "Every one of the app's " + juce::String (jobs) + " kinds of progress-window job runs under the guard and asks whether to stop"
               + (past.isEmpty() ? juce::String() : "; past the guard: " + past.joinIntoString (", ")) + (deaf.isEmpty() ? juce::String() : "; never asks: " + deaf.joinIntoString (", ")));
    }

    //==============================================================================
    // The estimate against the real networks, where they are: what they take must be under what was said they would.
    inline void measured (const juce::File& dir)
    {
        if (! st::modelsPresent (st::Quality::fast) || ! longRuns())
        {
            std::cout << "  (no stem models here, or a slow machine: the estimate is not measured against the real ones)" << std::endl;
            return;
        }
        const Material m (13.0, st::Quality::fast);
        const auto clip = m.clip (juce::jmax (26.0, juce::SystemStats::getEnvironmentVariable ("TONKORI_STEMS_SECONDS", {}).getDoubleValue()));
        const auto folder = dir.getChildFile ("Stems real");
        folder.createDirectory();
        // one chunk at a time, then two: what each takes decides how many a Mac is given
        std::vector<int> each { 1, 2 };
        if (const auto asked = juce::SystemStats::getEnvironmentVariable ("TONKORI_STEMS_WORKERS", {}); asked.isNotEmpty())       // "1,2,3": to measure a Mac
        {
            each.clear();
            for (auto& t : juce::StringArray::fromTokens (asked, ",", {})) each.push_back (t.getIntValue());
        }
        for (const int workers : each)
        {
            auto on = st::machine() (folder);
            on.cores = workers;
            on.memory = (juce::int64) 64 * 1024 * 1024 * 1024;                  // (as many as asked for, whatever this machine is)
            on.available = 0;
            st::SeparateOptions o;
            const auto p = st::planFor ({ { clip.length, clip.sampleRate } }, o, on);
            o.threads = workers;
            const auto wasTotal = tonkori::memory::total();
            tonkori::memory::total() = [&on] { return on.memory; };
            settle();
            Peak peak;
            double last = juce::Time::getMillisecondCounterHiRes(), gap = 0;
            const auto s = st::separateClip (clip, o, st::modelFolder(), folder, [&] (double, const juce::String&)
            {
                const auto now = juce::Time::getMillisecondCounterHiRes();
                gap = juce::jmax (gap, now - last);
                last = now;
                return true;
            });
            tonkori::memory::total() = wasTotal;
            const double most = peak.overStart(), overLeast = peak.stop(), said = gigabytes ((double) p.memory);
            check (s.error.isEmpty() && s.files.size() == 5 && p.threads == workers && s.workers == workers && most < said && most > said * 0.35,
                   "Fast on " + fixed (clip.seconds(), 0) + " s with the real models, " + juce::String (workers) + (workers == 1 ? " chunk" : " chunks") + " at a time: " + fixed (most, 2) + " GB (" + fixed (overLeast, 2) + " with what runs before it left), under the " + fixed (said, 2) + " GB the dialog says; "
                       + fixed (s.modelSeconds, 0) + " s in the models (a pace of " + fixed (st::Pace::measuredPace (s.modelSeconds, s.modelAudio, s.workers), 1) + ", first guess " + fixed (st::Pace().fast, 1) + ")" + (s.error.isNotEmpty() ? "; " + s.error : juce::String()));
            check (gap < 1500.0, "and asked whether to go on at least every " + fixed (gap / 1000.0, 2) + " s");
        }

        // one job after another: what the app holds does not grow with each
        {
            std::vector<double> kept;
            juce::String each_;
            const auto before = (double) tonkori::perf::memoryBytes();
            for (int k = 0; k < 4; ++k)
            {
                st::SeparateOptions o;
                o.threads = 1;
                { const auto s = st::separateClip (m.clip (6.0), o, st::modelFolder(), folder, {}); }
                const double raw = gigabytes ((double) tonkori::perf::memoryBytes() - before);
                settle();
                kept.push_back (gigabytes ((double) tonkori::perf::memoryBytes() - before));
                each_ << (k > 0 ? ", " : "") << fixed (kept.back(), 2) << " (" << fixed (raw, 2) << " before it is asked to give back)";
            }
            check (kept[3] < kept[1] + 0.15, "Four jobs one after another: the app holds " + each_ + " GB more after each: it does not grow");
        }
        folder.deleteRecursively();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto part = juce::SystemStats::getEnvironmentVariable ("TONKORI_STEMS_PART", {});       // one part alone, while working on it
        // what measures memory first, the least of it before the most, while the process is as it started
        if (part.isEmpty() || part == "clean")  cleaning();
        if (part.isEmpty() || part == "disk")   onDisk (dir);
        if (part.isEmpty() || part == "real")   measured (dir);
        if (part.isEmpty() || part == "plan")   planned();
        if (part.isEmpty() || part == "cancel") cancelled (engine, dir);
        if (part.isEmpty() || part == "guard")  guarded();
        if (part.isEmpty() || part == "before") asBefore();
    }
}

#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include "ImmersivePlugins.h"

#if JUCE_MAC
 #include <mach/mach.h>
#endif
#include <sys/resource.h>

#if __has_include ("BinauralProcessor.h")
 #include "BinauralProcessor.h"
 #define TONKORI_LOADTEST_BINAURAL 1
#else
 #define TONKORI_LOADTEST_BINAURAL 0
#endif

/*  Tonkori Immersive: the load test (Build 53). docs/DESIGN-IMMERSIVE.md, section 4 ("128 objects per session ... the
    soak test sets whether 128 stands").

    A scene of moving objects made in an empty session, played by the engine as a session is played: the self-test's
    soak (group 79, tests/ImmersiveSoakTests.inc) plays it through the engine's hosted device in real time, and
    Help > Tonkori Immersive Load Test plays it through the Mac's own sound card, silently, beside the open session.

    - The scene: n objects, each on its own track with the same tones (a 1 kHz sine and two partials), each orbiting
      a whole number of times in the loop (its X, Y and Z lanes), so the loop is seamless. Odd objects are Cartesian,
      even ones polar. Every `sizedEvery`-th object also has a size lane that moves. The output layout is 7.1.4 unless
      the scene says otherwise; with `binaural`, the binaural monitor (phase 5) is on the speaker bus too, when this
      build has it.
    - The probe: last on the speaker bus. It counts the samples that reach the bus, the blocks that arrive silent while
      the transport plays, and samples that are not finite; then it silences the bus (the test is never heard). */

namespace tonkori::immersive::loadtest
{
    namespace ie = tonkori::immersive::engine;

    constexpr bool haveBinaural = TONKORI_LOADTEST_BINAURAL != 0;

    struct Scene
    {
        int objects = 64;
        int sizedEvery = 4;               // 0: no object has a size
        juce::String output = "7.1.4";
        double seconds = 16.0;            // the loop's length
        bool binaural = false;
    };

    /** Whether object k has a size: one in every `sizedEvery`, alternately a polar and a Cartesian one. */
    inline bool isSized (const Scene& s, int k) { return s.sizedEvery > 0 && k % s.sizedEvery == (k / s.sizedEvery) % 2; }

    inline int sizedCount (const Scene& s)
    {
        int n = 0;
        for (int k = 0; k < s.objects; ++k) n += isSized (s, k) ? 1 : 0;
        return n;
    }

    inline juce::String describe (const Scene& s)
    {
        const int sized = sizedCount (s);
        return juce::String (s.objects) + " moving objects (" + (sized > 0 ? juce::String (sized) + " with a size" : juce::String ("points"))
               + ") to " + (s.binaural ? "binaural, through " + s.output : s.output);
    }

    /** The objects' signal: a 1 kHz sine with partials at 1.5 and 2.25 kHz, mono, 32-bit float. */
    inline bool writeTones (const juce::File& f, double seconds, double rate)
    {
        juce::AudioBuffer<float> b (1, (int) std::ceil (seconds * rate));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / rate, w = 2.0 * juce::MathConstants<double>::pi * t;
            b.setSample (0, i, (float) (0.05 * std::sin (w * 1000.0) + 0.03 * std::sin (w * 1500.0 + 0.3) + 0.02 * std::sin (w * 2250.0 + 1.1)));
        }
        f.deleteFile();
        juce::WavAudioFormat w;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, 1, 32, {}, 0)); wr != nullptr)
            {
                os.release();
                return wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
        return false;
    }

    //==============================================================================
    /** Each device callback's processing time, in microseconds: a histogram made before the audio thread starts. */
    struct BlockTimes
    {
        static constexpr int maxMicroseconds = 20000;
        std::vector<int> bins = std::vector<int> ((size_t) maxMicroseconds + 1, 0);
        juce::int64 count = 0;
        double sum = 0, max = 0;

        void add (double us)
        {
            ++bins[(size_t) std::clamp ((int) us, 0, maxMicroseconds)];
            ++count;
            sum += us;
            max = std::max (max, us);
        }
        double mean() const { return count > 0 ? sum / (double) count : 0.0; }
        double percentile (double p) const
        {
            const auto want = (juce::int64) std::ceil (p * (double) count);
            juce::int64 seen = 0;
            for (size_t i = 0; i < bins.size(); ++i)
                if ((seen += bins[i]) >= want && want > 0) return (double) i + 1.0;
            return max;
        }
    };

    /** The process's memory: its physical footprint on the Mac (what Activity Monitor shows), resident elsewhere. */
    inline size_t memoryFootprint()
    {
       #if JUCE_MAC
        task_vm_info_data_t info {};
        mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
        if (task_info (mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &count) == KERN_SUCCESS) return (size_t) info.phys_footprint;
        return 0;
       #else
        long pages = 0, resident = 0;
        if (auto* f = std::fopen ("/proc/self/statm", "r")) { if (std::fscanf (f, "%ld %ld", &pages, &resident) != 2) resident = 0; std::fclose (f); }
        return (size_t) resident * (size_t) sysconf (_SC_PAGESIZE);
       #endif
    }

    /** CPU time used by the whole process (every thread), in seconds. */
    inline double processCpuSeconds()
    {
        rusage u {};
        getrusage (RUSAGE_SELF, &u);
        return (double) u.ru_utime.tv_sec + u.ru_utime.tv_usec / 1.0e6 + (double) u.ru_stime.tv_sec + u.ru_stime.tv_usec / 1.0e6;
    }

    //==============================================================================
    /** Last on the speaker bus: counts what arrives, then silences it. */
    class ProbePlugin : public te::Plugin
    {
    public:
        ProbePlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
        ~ProbePlugin() override { notifyListenersOfDeletion(); }

        static const char* getPluginName()               { return "Tonkori Immersive Load Probe"; }
        static inline const char* xmlTypeName = "tkImmersiveLoadProbe";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Probe"; }
        juce::String getSelectableDescription() override  { return getName(); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override              { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override { return n; }
        void initialise (const te::PluginInitialisationInfo&) override {}
        void deinitialise() override {}

        struct Counters { juce::int64 samples = 0, loudBlocks = 0, silentBlocks = 0, nonFinite = 0; int channels = 0; };
        Counters counters() const
        {
            return { samples.load(), loud.load(), silent.load(), nonFinite.load(), channels.load() };
        }

        /** Main line, 16 Dec: reads the graph's 64-bit block as it is (no 32-bit copy made for it). */
        bool takesDoubleBuffers() const override { return true; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.bufferNumSamples <= 0) return;
            if (rc.destBufferDouble != nullptr) measure (rc, *rc.destBufferDouble);
            else if (rc.destBuffer != nullptr)  measure (rc, *rc.destBuffer);
        }

        template <typename T>
        void measure (const te::PluginRenderContext& rc, juce::AudioBuffer<T>& b)     // measured, then silenced
        {
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            double energy = 0;
            juce::int64 bad = 0;
            for (int c = 0; c < b.getNumChannels(); ++c)
            {
                const T* x = b.getReadPointer (c, start);
                for (int i = 0; i < num; ++i)
                {
                    if (! std::isfinite (x[i])) { ++bad; continue; }
                    energy += (double) x[i] * (double) x[i];
                }
            }
            samples.fetch_add (num, std::memory_order_relaxed);
            channels.store (b.getNumChannels(), std::memory_order_relaxed);
            if (bad > 0) nonFinite.fetch_add (bad, std::memory_order_relaxed);
            if (energy > 0) loud.fetch_add (1, std::memory_order_relaxed);
            else if (rc.isPlaying && num >= 16) silent.fetch_add (1, std::memory_order_relaxed);   // (a loop's seam can leave a few samples)
            for (int c = 0; c < b.getNumChannels(); ++c) b.clear (c, start, num);
        }

    private:
        std::atomic<juce::int64> samples { 0 }, loud { 0 }, silent { 0 }, nonFinite { 0 };
        std::atomic<int> channels { 0 };
    };

    inline void registerTypes (te::Engine& engine)
    {
        static std::set<te::Engine*> done;
        if (! done.insert (&engine).second) return;
        engine.getPluginManager().createBuiltInType<ProbePlugin>();
    }

    //==============================================================================
    /** Fills an empty session with the scene. Returns the probe (null if the speaker bus could not be made). */
    inline ProbePlugin* build (te::Edit& edit, const Scene& sc, const juce::File& tones)
    {
        ie::registerTypes (edit.engine);
        registerTypes (edit.engine);
        scene::setOutputLayout (edit, preset (sc.output), nullptr);
        edit.ensureNumberOfAudioTracks (sc.objects);
        auto tracks = te::getAudioTracks (edit);
        const double pi2 = 2.0 * juce::MathConstants<double>::pi, golden = 2.399963229728653;
        for (int k = 0; k < sc.objects && k < tracks.size(); ++k)
        {
            auto& t = *tracks[k];
            t.setName ("Object " + juce::String (k + 1));
            t.insertWaveClip ("tones", tones, { { {}, te::TimePosition::fromSeconds (sc.seconds + 1.0) }, {} }, false);
            ObjectMeta m;
            m.position.cartesian = k % 2 == 1;
            auto* obj = ie::makeObject (edit, t, m, nullptr);
            if (obj == nullptr) continue;
            const int turns = 1 + k % 3, bobs = 1 + k % 2;
            const double phase = golden * k, radius = m.position.cartesian ? 0.85 : 1.0;
            const bool sized = isSized (sc, k);
            for (double s = 0; s <= sc.seconds + 1.0 + 1.0e-9; s += 0.25)
            {
                const double a = phase + pi2 * turns * s / sc.seconds, b = phase + pi2 * bobs * s / sc.seconds;
                const auto at = te::TimePosition::fromSeconds (s);
                obj->xParam->getCurve().addPoint (at, (float) (radius * std::sin (a)), 0.0f, nullptr);
                obj->yParam->getCurve().addPoint (at, (float) (radius * std::cos (a)), 0.0f, nullptr);
                obj->zParam->getCurve().addPoint (at, (float) (0.6 * std::sin (b)), 0.0f, nullptr);
                if (sized) obj->sizeParam->getCurve().addPoint (at, (float) (0.05 + 0.25 * (0.5 + 0.5 * std::sin (b + 0.5))), 0.0f, nullptr);
            }
        }
        auto* bus = ie::ensureSpeakerBus (edit, nullptr);
        if (bus == nullptr) return nullptr;
       #if TONKORI_LOADTEST_BINAURAL
        if (sc.binaural)
            if (auto proc = tonkori::fx::create ("immersive.binaural"))
            {
                juce::PluginDescription d;
                proc->fillInPluginDescription (d);
                if (auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
                    bus->pluginList.insertPlugin (p, -1, nullptr);
            }
       #endif
        ProbePlugin* probe = nullptr;
        if (auto p = edit.getPluginCache().createNewPlugin (ProbePlugin::xmlTypeName, {}))
        {
            bus->pluginList.insertPlugin (p, -1, nullptr);
            probe = dynamic_cast<ProbePlugin*> (p.get());
        }
        // the loop starts half a second in: the tones' first sample is a zero, and the loop is whole turns long
        auto& transport = edit.getTransport();
        transport.setLoopRange ({ te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (0.5 + sc.seconds) });
        transport.looping = true;
        return probe;
    }
}

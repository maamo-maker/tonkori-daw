#include "Separator.h"
#include "engine/Resample.h"
#include <model.hpp>
#include <atomic>
#include <thread>

namespace tonkori::stems
{
    const std::vector<ModelFile>& modelFiles()
    {
        // Converted from Meta's checkpoints (dl.fbaipublicfiles.com/demucs/hybrid_transformer/<checkpoint>.th) with
        // demucs.cpp's layout; each is byte-identical to the copies demucs.cpp publishes.
        static const std::vector<ModelFile> f {
            { "ggml-model-htdemucs-4s-f16.bin",          "72b17c42d308982ddb5069bc3bf48b81a5aac4cb6516e4366c0fa7cef6df0064", 83994361, "955717e8-8726e21a" },
            { "ggml-model-htdemucs-6s-f16.bin",          "09704f4ceae204e56e77d5eefd6ac71d7275be81fd507e6913371d59abcee856", 54855129, "5c90dfd2-34c22ccb" },
            { "ggml-model-htdemucs_ft_drums-4s-f16.bin",  "cda268755cc80deb5f4616a99f9d09f26bc5ce3882aa35e0bc504708a12604bb", 83994361, "f7e0c4bc-ba3fe64a" },
            { "ggml-model-htdemucs_ft_bass-4s-f16.bin",   "e6ded215aa15fb4eff7a37f3a51fd596ee17c94ae0ddb7ef3f2f6ecf8b86cdb5", 83994361, "d12395a8-e57c48e6" },
            { "ggml-model-htdemucs_ft_other-4s-f16.bin",  "cbc315571584d512e7853c9d40a499182393a7f4155cb8723a9040a685c2435b", 83994361, "92cfc3b6-ef3bcb9c" },
            { "ggml-model-htdemucs_ft_vocals-4s-f16.bin", "19186500a45a551a034d96e9500415ebe73c8bd570bf55337ddc8cc8f53a9120", 83994361, "04573f0d-f3cf25b2" },
        };
        return f;
    }

    std::vector<ModelFile> filesFor (Quality q)
    {
        const auto& f = modelFiles();
        if (q == Quality::fast) return { f[0] };
        return { f[2], f[3], f[5], f[1] };     // drums, bass, vocals (fine-tuned), and the 6-stem for guitar, piano, other
    }

    juce::File modelFolder()
    {
        // tests and CI can point at a folder of their own (the robot, with the weights already on the machine)
        if (const auto env = juce::SystemStats::getEnvironmentVariable ("TONKORI_DEMUCS_MODELS", {}); env.isNotEmpty() && juce::File (env).isDirectory())
            return juce::File (env);
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               #if JUCE_MAC
                .getChildFile ("Application Support")
               #endif
                .getChildFile ("Tonkori DAW").getChildFile ("Models").getChildFile ("Demucs");
    }

    bool modelsPresent (Quality q, const juce::File& folder)
    {
        for (auto& m : filesFor (q))
            if (folder.getChildFile (m.file).getSize() != m.bytes) return false;
        return true;
    }

    juce::StringArray stemNames (Quality q)
    {
        if (q == Quality::fast) return { "Drums", "Bass", "Vocals", "Other" };
        return { "Drums", "Bass", "Vocals", "Guitar", "Piano", "Other" };
    }

    namespace
    {
        constexpr double modelRate = 44100.0;

        struct Chunk { juce::int64 start, length, coreStart, coreEnd; };

        /** Chunks with 2 s of overlap each side; the overlaps crossfade. */
        std::vector<Chunk> chunksFor (juce::int64 n, int threads)
        {
            const juce::int64 rate = (juce::int64) modelRate;
            const juce::int64 pad = 2 * rate;
            juce::int64 core = (n + threads * 2 - 1) / (threads * 2);           // about two chunks a thread
            core = juce::jlimit<juce::int64> (12 * rate, 60 * rate, core);
            std::vector<Chunk> c;
            for (juce::int64 s = 0; s < n; s += core)
            {
                const juce::int64 cs = s, ce = std::min (n, s + core);
                const juce::int64 a = std::max<juce::int64> (0, cs - pad), b = std::min (n, ce + pad);
                c.push_back ({ a, b - a, cs, ce });
            }
            return c;
        }

        /** The chunk's weight at a sample: 1 inside its core, ramping across the overlaps so neighbours sum to 1. */
        float weightAt (const Chunk& c, juce::int64 i, juce::int64 total)
        {
            const juce::int64 rate = (juce::int64) modelRate, half = rate;      // 2 s overlap: a 2 s crossfade centred on the core's edge
            if (c.coreStart > 0 && i < c.coreStart + half)
            {
                const double t = (double) (i - (c.coreStart - half)) / (double) (2 * half);
                if (t <= 0) return 0.0f;
                if (t < 1) return (float) t;
            }
            if (c.coreEnd < total && i >= c.coreEnd - half)
            {
                const double t = (double) ((c.coreEnd + half) - i) / (double) (2 * half);
                if (t <= 0) return 0.0f;
                if (t < 1) return (float) t;
            }
            return 1.0f;
        }

        juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& in, double from, double to)
        {
            if (std::abs (from - to) < 0.5) return in;
            src::Resampler r;
            if (! r.prepare ((int) std::lround (from), (int) std::lround (to), in.getNumChannels())) return {};
            std::vector<std::vector<float>> out;
            std::vector<const float*> ptrs;
            for (int c = 0; c < in.getNumChannels(); ++c) ptrs.push_back (in.getReadPointer (c));
            r.process (ptrs.data(), in.getNumSamples(), out);
            r.finish (out);
            const int n = (int) r.outputLength (in.getNumSamples());
            juce::AudioBuffer<float> b (in.getNumChannels(), n);
            for (int c = 0; c < in.getNumChannels(); ++c)
                for (int i = 0; i < n; ++i) b.setSample (c, i, i < (int) out[(size_t) c].size() ? out[(size_t) c][(size_t) i] : 0.0f);
            return b;
        }
    }

    Result separate (const juce::AudioBuffer<float>& audio, double sampleRate, Quality quality, const juce::File& folder,
                     std::function<bool (double)> progress, int threads)
    {
        Result res;
        res.names = stemNames (quality);
        res.sampleRate = sampleRate;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (audio.getNumSamples() == 0 || audio.getNumChannels() == 0) { res.error = "No audio"; return res; }
        if (! modelsPresent (quality, folder)) { res.error = "The separation models are not installed"; return res; }

        // stereo at 44.1 kHz
        juce::AudioBuffer<float> stereo (2, audio.getNumSamples());
        stereo.copyFrom (0, 0, audio, 0, 0, audio.getNumSamples());
        stereo.copyFrom (1, 0, audio, juce::jmin (1, audio.getNumChannels() - 1), 0, audio.getNumSamples());
        auto in = resample (stereo, sampleRate, modelRate);
        if (in.getNumSamples() == 0) { res.error = "The audio's sample rate could not be converted"; return res; }
        const juce::int64 n = in.getNumSamples();

        if (threads <= 0) threads = juce::jlimit (1, 8, juce::SystemStats::getNumPhysicalCpus());
        const auto chunks = chunksFor (n, threads);

        // the models, and which of their outputs go to which stem
        struct Use { ModelFile file; std::vector<std::pair<int, int>> map; };   // (model source index, stem index)
        std::vector<Use> uses;
        const auto files = filesFor (quality);
        if (quality == Quality::fast)
            uses.push_back ({ files[0], { { 0, 0 }, { 1, 1 }, { 3, 2 }, { 2, 3 } } });      // htdemucs: drums, bass, other, vocals
        else
        {
            uses.push_back ({ files[0], { { 0, 0 } } });                                    // fine-tuned drums
            uses.push_back ({ files[1], { { 1, 1 } } });                                    // fine-tuned bass
            uses.push_back ({ files[2], { { 3, 2 } } });                                    // fine-tuned vocals
            uses.push_back ({ files[3], { { 4, 3 }, { 5, 4 }, { 2, 5 } } });                // 6-stem: guitar, piano, other
        }

        // What the workers use is theirs (shared, not borrowed): a cancelled separation returns at once, and a worker
        // still inside a model layer finishes that layer on its own and stops at the next one, with nothing waiting
        // for it. (A layer can take several seconds on a busy machine; Cancel used to wait for every worker's.)
        struct Job
        {
            juce::AudioBuffer<float> in;
            std::vector<Chunk> chunks;
            juce::int64 n = 0;
            std::vector<juce::AudioBuffer<float>> acc;
            juce::CriticalSection accLock;
            std::atomic<size_t> done { 0 };
            std::atomic<bool> stop { false };
        };
        auto job = std::make_shared<Job>();
        job->in = std::move (in);
        job->chunks = chunks;
        job->n = n;
        const int numStems = res.names.size();
        job->acc.resize ((size_t) numStems);
        for (auto& a : job->acc) { a.setSize (2, (int) n); a.clear(); }
        std::vector<float> weightSum ((size_t) n, 0.0f);
        for (auto& c : chunks)
            for (juce::int64 i = 0; i < c.length; ++i) weightSum[(size_t) (c.start + i)] += weightAt (c, c.start + i, n);

        const size_t totalTasks = uses.size() * chunks.size();
        auto& done = job->done;
        auto& stop = job->stop;

        for (auto& use : uses)
        {
            if (stop) break;
            auto model = std::make_shared<demucscpp::demucs_model>();
            if (! demucscpp::load_demucs_model (folder.getChildFile (use.file.file).getFullPathName().toStdString(), model.get()))
            {
                res.error = juce::String ("Could not load ") + use.file.file;
                return res;
            }
            auto next = std::make_shared<std::atomic<size_t>> (0);
            auto worker = [job, model, next, map = use.map]
            {
                for (;;)
                {
                    const size_t k = (*next)++;
                    if (k >= job->chunks.size() || job->stop) return;
                    const auto& c = job->chunks[k];
                    Eigen::MatrixXf seg (2, (Eigen::Index) c.length);
                    for (int ch = 0; ch < 2; ++ch)
                        for (juce::int64 i = 0; i < c.length; ++i) seg ((Eigen::Index) ch, (Eigen::Index) i) = job->in.getSample (ch, (int) (c.start + i));
                    // a stretch with no spread at all (digital silence, or a held value) is silence in every stem: the
                    // model divides the audio by its spread, which here is nothing, and every stem came out as samples
                    // that are not numbers (Build 70: a silent clip on the build Mac made a Drums stem of NaN, which its
                    // drum detector read as 315 hits). What the stems leave out, the Residual keeps
                    {
                        const Eigen::RowVectorXf mono = seg.colwise().mean();
                        if ((mono.array() - mono.mean()).square().sum() <= 1.0e-24f) { ++job->done; continue; }
                    }
                    // a cancel is heard inside the model too, at each of its layers (the model reports after every one)
                    struct Stopped {};
                    Eigen::Tensor3dXf out;
                    try
                    {
                        out = demucscpp::demucs_inference (*model, seg, [&job] (float, const std::string&) { if (job->stop) throw Stopped {}; });
                    }
                    catch (const Stopped&) { return; }
                    if (job->stop) return;
                    {
                        const juce::ScopedLock sl (job->accLock);
                        for (auto [src, stem] : map)
                            for (int ch = 0; ch < 2; ++ch)
                            {
                                auto* d = job->acc[(size_t) stem].getWritePointer (ch);
                                for (juce::int64 i = 0; i < c.length; ++i)
                                    d[c.start + i] += out ((Eigen::Index) src, (Eigen::Index) ch, (Eigen::Index) i) * weightAt (c, c.start + i, job->n);
                            }
                    }
                    ++job->done;
                }
            };
            std::vector<std::thread> pool;
            const size_t target = done + chunks.size();
            for (int t = 0; t < juce::jmin (threads, (int) chunks.size()); ++t) pool.emplace_back (worker);
            // the workers run; this thread reports progress and hears a cancel
            while (done < target && ! stop)
            {
                if (progress && ! progress ((double) done / (double) totalTasks)) { stop = true; break; }
                juce::Thread::sleep (40);
            }
            for (auto& th : pool)
            {
                if (! th.joinable()) continue;
                if (stop) th.detach();       // it ends at its model's next layer, holding what it uses
                else th.join();
            }
        }
        if (stop) { res.cancelled = true; return res; }
        if (progress) progress (1.0);

        // divide out the crossfade weights, back to the input's rate
        auto& acc = job->acc;
        for (auto& a : acc)
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = a.getWritePointer (ch);
                for (juce::int64 i = 0; i < n; ++i) d[i] = weightSum[(size_t) i] > 1.0e-6f ? d[i] / weightSum[(size_t) i] : 0.0f;
            }
        for (auto& a : acc)
        {
            auto back = resample (a, modelRate, sampleRate);
            back.setSize (2, audio.getNumSamples(), true, true);
            res.audio.push_back (std::move (back));
        }
        res.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        return res;
    }
}

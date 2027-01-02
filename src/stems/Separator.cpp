#include "Separator.h"
#include "engine/Resample.h"
#include "stems/StemFiles.h"
#include "stems/StemNet.h"
#include <model.hpp>
#include <condition_variable>
#include <mutex>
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

        /** Chunks with 2 s of overlap each side; the overlaps crossfade. At most half a minute long: the model works through
            a chunk in eight-second pieces, so a longer one is no faster and only holds more. */
        std::vector<Chunk> chunksFor (juce::int64 n, int threads)
        {
            const juce::int64 rate = (juce::int64) modelRate;
            const juce::int64 pad = 2 * rate;
            juce::int64 core = (n + threads * 2 - 1) / (threads * 2);           // about two chunks a thread
            core = juce::jlimit<juce::int64> (12 * rate, 30 * rate, core);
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

        /** Converts a stereo stream from one rate to another and hands it on, exactly `length` samples of it. */
        class RateStream
        {
        public:
            RateStream (double from, double to, juce::int64 length, std::function<bool (const float*, const float*, int)> w)
                : same (std::abs (from - to) < 0.5), left (length), write (std::move (w))
            {
                ok = same || r.prepare ((int) std::lround (from), (int) std::lround (to), 2);
            }

            bool possible() const { return ok; }

            bool put (const float* l, const float* ri, int n)
            {
                if (same) return give (l, ri, n);
                const float* in[] = { l, ri };
                for (auto& o : out) o.clear();
                r.process (in, n, out);
                return out.size() < 2 || give (out[0].data(), out[1].data(), (int) out[0].size());
            }

            /** What the filter still holds. */
            bool flush()
            {
                if (! same)
                {
                    for (auto& o : out) o.clear();
                    r.finish (out);
                    if (out.size() >= 2) return give (out[0].data(), out[1].data(), (int) out[0].size());
                }
                return true;
            }

            /** The end: what is left, and silence if that falls short of the length. */
            bool finish()
            {
                if (! flush()) return false;
                const std::vector<float> none (4096, 0.0f);
                while (left > 0) if (! give (none.data(), none.data(), (int) juce::jmin ((juce::int64) none.size(), left))) return false;
                return true;
            }

        private:
            bool give (const float* l, const float* ri, int n)
            {
                const int now = (int) juce::jmin ((juce::int64) n, left);
                left -= now;
                return now <= 0 || write (l, ri, now);
            }

            src::Resampler r;
            bool same, ok = false;
            juce::int64 left;
            std::vector<std::vector<float>> out;
            std::function<bool (const float*, const float*, int)> write;
        };

        /** Demucs: demucs.cpp loads it, cuts the audio, takes the spectrum and puts the stems together; the network between them is one graph
            (StemNet.h), on the graphics processor where that gives what the processors give, and sooner. */
        struct Demucs : public Model
        {
            demucscpp::demucs_model net;
            struct Stopped {};

            /** Where the network runs. Whether this Mac's graphics processor gives the same, and sooner, is tried once for each model and
                system, by a process of its own: what a driver could end is that and not the session. */
            void place (const juce::File& folder, const juce::String& file)
            {
                net.heart = [this] (demucscpp::demucs_segment_buffers& b) { return compute (b); };
                const auto forced = juce::SystemStats::getEnvironmentVariable ("TONKORI_STEMS_ON", {});       // (the tests' own: graphics, processors, layers)
                if (forced == "layers") { net.heart = nullptr; return; }
                const auto device = juce::String (StemNet::graphicsHere());
                if (device.isEmpty() || forced == "processors") return;
                if (forced != "graphics")
                {
                    static std::mutex one;                                                 // (two jobs at once: one of them tries it)
                    const std::lock_guard<std::mutex> l (one);
                    const auto notes = folder.getChildFile ("Graphics.txt");
                    const auto mark = file + ", " + device + ", " + juce::SystemStats::getOperatingSystemName() + ", 1: ";
                    auto lines = juce::StringArray::fromLines (notes.loadFileAsString());
                    juce::String known;
                    for (auto& s : lines) if (s.startsWith (mark)) known = s.fromFirstOccurrenceOf (mark, false, false);
                    if (known.isEmpty())
                    {
                        const auto helper = trialHelper();
                        if (helper == juce::File()) return;                                // (in another host: only what the app has tried)
                        const juce::TemporaryFile said (".txt");
                        juce::ChildProcess p;
                        known = "no (it could not be tried)";
                        if (p.start (juce::StringArray { helper.getFullPathName(), trialFlag, folder.getChildFile (file).getFullPathName(), said.getFile().getFullPathName() }, 0))
                        {
                            const bool ended = p.waitForProcessToFinish (240000);
                            if (! ended) p.kill();
                            const auto s = said.getFile().loadFileAsString().trim();
                            known = ended && s.isNotEmpty() ? s : juce::String (ended ? "no (the trial ended early)" : "no (the trial did not end)");
                        }
                        lines.removeEmptyStrings();
                        lines.add (mark + known);
                        notes.replaceWithText (lines.joinIntoString ("\n") + "\n");
                    }
                    if (! known.startsWith ("yes")) return;
                }
                std::string why;
                graphics = StemNet::make (net, StemNet::On::graphics, why);
            }

            /** The same stretch of made-up sound on both, in the helper: "yes" or "no", and the figures. */
            juce::String trial()
            {
                std::string why;
                graphics = StemNet::make (net, StemNet::On::graphics, why);
                if (graphics == nullptr) return "no (" + juce::String (why) + ")";
                const int sources = net.is_4sources ? 4 : 6;
                demucscpp::demucs_segment_buffers a (2, demucscpp::TIME_BRANCH_LEN_IN, sources), b (2, demucscpp::TIME_BRANCH_LEN_IN, sources);
                juce::Random r (3);
                for (Eigen::Index i = 0; i < a.x.size(); ++i) a.x.data()[i] = (r.nextFloat() - 0.5f) * (i % 97 == 0 ? 12.0f : 1.0f);
                for (Eigen::Index i = 0; i < a.xt.size(); ++i) a.xt.data()[i] = std::sin (0.013f * (float) i) + 2.0f * (r.nextFloat() - 0.5f);
                b.x = a.x; b.xt = a.xt;
                if (! graphics->run (a)) return "no (it did not run)";                     // (its programs are made at the first)
                auto at = juce::Time::getMillisecondCounterHiRes();
                if (! graphics->run (a)) return "no (it did not run)";
                const double there = juce::Time::getMillisecondCounterHiRes() - at;
                auto own = onProcessors();
                if (own == nullptr) return "no (nothing to compare it with)";
                at = juce::Time::getMillisecondCounterHiRes();
                if (! own->run (b)) return "no (nothing to compare it with)";
                const double here = juce::Time::getMillisecondCounterHiRes() - at, under = juce::jmax (apart (b.x_out, a.x_out), apart (b.xt_out, a.xt_out));
                // one graphics processor against as many workers as there are cores (which are not that many times as fast as one)
                const bool sooner = there * juce::jlimit (1, 8, juce::SystemStats::getNumPhysicalCpus()) < 1.5 * here;
                return juce::String (under < -60.0 && sooner ? "yes" : "no") + " (" + juce::String (under, 1) + " dB apart, " + juce::String (juce::roundToInt (there)) + " ms where one processor takes " + juce::String (juce::roundToInt (here)) + ")";
            }
            static double apart (const Eigen::Tensor3dXf& is, const Eigen::Tensor3dXf& other)
            {
                double d = 0, e = 0;
                for (Eigen::Index i = 0; i < is.size(); ++i) { const double q = is.data()[i] - other.data()[i]; d += q * q; e += (double) is.data()[i] * is.data()[i]; }
                return 10.0 * std::log10 ((d + 1.0e-30) / (e + 1.0e-30));
            }

            bool compute (demucscpp::demucs_segment_buffers& b) const
            {
                const auto* stop = asked;
                if (graphics != nullptr && ! failed)
                {
                    if (graphics->run (b, stop)) return true;
                    if (stop != nullptr && *stop) throw Stopped {};
                    failed = true;                                                         // (the processors go on with it)
                }
                bool ran = false;
                if (auto own = onProcessors()) { ran = own->run (b, stop); giveBack (own); }
                if (stop != nullptr && *stop) throw Stopped {};
                return ran;                                                                // (if not, demucs.cpp's own layers do it)
            }

            /** A graph for this worker: they share the weights, each has room of its own. */
            std::shared_ptr<StemNet> onProcessors() const
            {
                const std::lock_guard<std::mutex> l (lock);
                if (! idle.empty()) { auto n = idle.back(); idle.pop_back(); return n; }
                std::string why;
                auto n = StemNet::make (net, StemNet::On::processors, why, 1, first.get());
                if (first == nullptr) first = n;
                return n;
            }
            void giveBack (const std::shared_ptr<StemNet>& n) const { const std::lock_guard<std::mutex> l (lock); idle.push_back (n); }

            std::shared_ptr<StemNet> graphics;
            mutable std::shared_ptr<StemNet> first;                                        // (for its weights)
            mutable std::vector<std::shared_ptr<StemNet>> idle;
            mutable std::mutex lock;
            mutable std::atomic<bool> failed { false };
            static inline thread_local const std::atomic<bool>* asked = nullptr;           // this worker's Cancel

            bool run (const juce::AudioBuffer<float>& in, std::vector<juce::AudioBuffer<float>>& sources, const std::atomic<bool>& stop) const override
            {
                const int n = in.getNumSamples();
                Eigen::MatrixXf seg (2, (Eigen::Index) n);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i) seg ((Eigen::Index) ch, (Eigen::Index) i) = in.getSample (ch, i);
                sources.clear();
                // a stretch with no spread at all (digital silence, or a held value) is silence in every stem: the
                // model divides the audio by its spread, which here is nothing, and every stem came out as samples
                // that are not numbers (Build 70: a silent clip on the build Mac made a Drums stem of NaN, which its
                // drum detector read as 315 hits). What the stems leave out, the Residual keeps
                {
                    const Eigen::RowVectorXf mono = seg.colwise().mean();
                    if ((mono.array() - mono.mean()).square().sum() <= 1.0e-24f) return true;
                }
                // a cancel is heard inside the model too, at each of its layers (the model reports after every one)
                asked = &stop;
                const juce::ScopeGuard done { [] { asked = nullptr; } };
                try
                {
                    const Eigen::Tensor3dXf out = demucscpp::demucs_inference (net, seg, [&stop] (float, const std::string&) { if (stop) throw Stopped {}; });
                    for (Eigen::Index s = 0; s < out.dimension (0); ++s)
                    {
                        sources.emplace_back (2, n);
                        for (int ch = 0; ch < 2; ++ch)
                        {
                            auto* d = sources.back().getWritePointer (ch);
                            for (int i = 0; i < n; ++i) d[i] = out (s, (Eigen::Index) ch, (Eigen::Index) i);
                        }
                    }
                }
                catch (const Stopped&) { return false; }
                return ! stop;
            }
        };

        /** What one model's workers share. It is theirs, not borrowed: a cancelled separation returns at once, and a worker
            still inside a model layer finishes that layer on its own and stops at the next one, with nothing waiting for
            it. (A layer can take several seconds on a busy machine; Cancel used to wait for every worker's.) */
        struct Round
        {
            std::shared_ptr<FloatFile> in;
            std::vector<Chunk> chunks;
            std::shared_ptr<const Model> model;
            std::vector<std::pair<int, int>> map;           // (model source, stem)
            int ahead = 1;                                  // chunks that may be under way before the one the join waits for
            std::function<bool (int)> room;                 // whether there is memory for one more beside so many that run

            std::mutex lock;
            std::condition_variable moved;
            size_t next = 0, joined = 0;
            int running = 0;                                // chunks in the model now
            std::map<size_t, std::vector<juce::AudioBuffer<float>>> ready;      // finished, waiting for the ones before them
            juce::String error;
            std::atomic<size_t> done { 0 };
            std::atomic<bool> stop { false };
        };

        void work (const std::shared_ptr<Round>& r)
        {
            for (;;)
            {
                size_t k;
                {
                    std::unique_lock<std::mutex> l (r->lock);
                    for (;;)
                    {
                        if (r->stop || r->next >= r->chunks.size()) return;
                        // one always runs; another beside it only when the memory it takes is there
                        if (r->next < r->joined + (size_t) r->ahead && (r->running == 0 || ! r->room || r->room (r->running))) break;
                        r->moved.wait_for (l, std::chrono::milliseconds (200));
                    }
                    k = r->next++;
                    ++r->running;
                }
                juce::String trouble;
                std::vector<juce::AudioBuffer<float>> stems;
                try
                {
                    const auto& c = r->chunks[k];
                    juce::AudioBuffer<float> seg (2, (int) c.length);
                    if (! r->in->read (c.start, (int) c.length, seg.getWritePointer (0), seg.getWritePointer (1))) trouble = "The working file could not be read";
                    else
                    {
                        std::vector<juce::AudioBuffer<float>> sources;
                        const bool ran = r->model->run (seg, sources, r->stop);
                        if (r->stop) return;
                        if (! ran) trouble = "The model could not run";
                        // only what goes to a stem is kept while it waits (nothing at all: the chunk was silent)
                        if (! sources.empty()) for (auto& m : r->map) stems.push_back (std::move (sources[(size_t) m.first]));
                    }
                }
                catch (const std::bad_alloc&) { trouble = "The Mac ran out of memory"; }
                {
                    const std::lock_guard<std::mutex> l (r->lock);
                    --r->running;
                    if (trouble.isNotEmpty()) { r->error = trouble; r->stop = true; }
                    r->ready[k] = std::move (stems);
                    ++r->done;
                }
                r->moved.notify_all();
            }
        }
    }

    juce::File& trialHelper() { static juce::File f; return f; }

    int runTrial (const juce::StringArray& args)
    {
        const int i = args.indexOf (trialFlag);
        if (i < 0 || i + 2 >= args.size()) return 1;
        Demucs d;
        if (! demucscpp::load_demucs_model (args[i + 1].toStdString(), &d.net)) return 1;
        return juce::File (args[i + 2]).replaceWithText (d.trial()) ? 0 : 1;
    }

    int chunksIn (double seconds, int threads) { return (int) chunksFor ((juce::int64) std::ceil (seconds * modelRate), juce::jmax (1, threads)).size(); }

    StreamResult separate (const StreamJob& job, Quality quality, const juce::File& folder)
    {
        StreamResult res;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (job.length <= 0) { res.error = "No audio"; return res; }
        if (! job.model && ! modelsPresent (quality, folder)) { res.error = "The separation models are not installed"; return res; }
        const auto step = [&] (double p) { return ! job.progress || job.progress (p); };
        const int threads = job.threads > 0 ? job.threads : juce::jlimit (1, 8, juce::SystemStats::getNumPhysicalCpus());

        // stereo at 44.1 kHz, in a working file: every model reads it, a chunk at a time
        const double readShare = 0.01;
        auto in = FloatFile::create (job.work.getChildFile ("in 44k.raw"));
        if (in == nullptr) { res.error = "The working file could not be made in " + job.work.getFullPathName(); return res; }
        {
            RateStream to (job.sampleRate, modelRate, std::numeric_limits<juce::int64>::max(), [&] (const float* l, const float* r, int n) { return in->append (l, r, n); });
            if (! to.possible()) { res.error = "The audio's sample rate could not be converted"; return res; }
            constexpr int count = 65536;
            std::vector<float> l ((size_t) count), r ((size_t) count);
            for (juce::int64 at = 0; at < job.length; at += count)
            {
                if (! step (readShare * (double) at / (double) job.length)) { res.cancelled = true; return res; }
                const int now = (int) juce::jmin ((juce::int64) count, job.length - at);
                if (! job.read (at, now, l.data(), r.data())) { res.error = "The clip's audio could not be read"; return res; }
                if (! to.put (l.data(), r.data(), now)) { res.error = "The disk is full"; return res; }
            }
            if (! to.flush()) { res.error = "The disk is full"; return res; }
        }
        const auto n = in->length();
        const auto chunks = chunksFor (n, job.cutFor > 0 ? job.cutFor : threads);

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
        const auto make = job.model ? job.model : ModelMaker ([folder] (const ModelFile& f, juce::String& error) -> std::shared_ptr<Model>
        {
            auto m = std::make_shared<Demucs>();
            if (demucscpp::load_demucs_model (folder.getChildFile (f.file).getFullPathName().toStdString(), &m->net)) { m->place (folder, f.file); return m; }
            error = juce::String ("Could not load ") + f.file;
            return {};
        });

        for (size_t u = 0; u < uses.size(); ++u)
        {
            const auto shown = [&] (double done) { return readShare + (1.0 - readShare) * ((double) u + done / (double) chunks.size()) / (double) uses.size(); };
            if (! step (shown (0.0))) { res.cancelled = true; return res; }
            auto round = std::make_shared<Round>();
            round->in = in;
            round->chunks = chunks;
            round->map = uses[u].map;
            // loaded on a thread of its own: from a slow disk that takes seconds, and a Cancel does not wait for it
            struct Loading { std::mutex lock; std::condition_variable there; bool done = false; std::shared_ptr<Model> model; juce::String error; };
            auto loading = std::make_shared<Loading>();
            std::thread ([loading, make, file = uses[u].file]
            {
                std::shared_ptr<Model> m;
                juce::String error;
                try { m = make (file, error); }
                catch (const std::exception& e) { error = juce::String ("The model could not be loaded: ") + e.what(); }
                const std::lock_guard<std::mutex> l (loading->lock);
                loading->model = std::move (m);
                loading->error = error;
                loading->done = true;
                loading->there.notify_all();
            }).detach();
            for (bool there = false; ! there;)
            {
                {
                    std::unique_lock<std::mutex> l (loading->lock);
                    there = loading->there.wait_for (l, std::chrono::milliseconds (40), [&] { return loading->done; });
                    if (there) { round->model = std::move (loading->model); res.error = loading->error; }
                }
                if (! step (shown (0.0))) { res.cancelled = true; res.error = {}; return res; }
            }
            if (round->model == nullptr) { if (res.error.isEmpty()) res.error = "The model could not be loaded"; return res; }
            const int workers = juce::jmin (threads, (int) chunks.size());
            round->ahead = workers + 2;
            round->room = job.room;
            std::vector<std::thread> pool;
            // whatever happens below, the workers are told and never waited for longer than they need
            struct Crew
            {
                std::vector<std::thread>& pool; Round& round; bool finished = false;
                ~Crew()
                {
                    { const std::lock_guard<std::mutex> l (round.lock); if (! finished) round.stop = true; }
                    round.moved.notify_all();
                    for (auto& t : pool) if (finished) t.join(); else t.detach();       // it ends at its model's next layer, holding what it uses
                }
            } crew { pool, *round };
            for (int t = 0; t < workers; ++t) pool.emplace_back ([round] { work (round); });

            // this thread joins the chunks in order, turns them back to the input's rate, hands them on, reports and hears a cancel
            const size_t stems = uses[u].map.size();
            std::vector<std::unique_ptr<RateStream>> back;
            for (auto& m : uses[u].map)
                back.push_back (std::make_unique<RateStream> (modelRate, job.sampleRate, job.length, [&job, stem = m.second] (const float* l, const float* r, int k) { return job.write (stem, l, r, k); }));
            const auto longest = [&] { juce::int64 m = 0; for (auto& c : chunks) m = juce::jmax (m, c.length); return m; }();
            std::vector<juce::AudioBuffer<float>> sum;                      // the audio from `from` on, chunks so far added with their weights
            for (size_t s = 0; s < stems; ++s) { sum.emplace_back (2, (int) longest); sum.back().clear(); }
            std::vector<float> weights ((size_t) longest, 0.0f);
            juce::int64 from = 0;
            for (size_t k = 0; k < chunks.size(); ++k)
            {
                std::vector<juce::AudioBuffer<float>> got;
                for (;;)
                {
                    {
                        std::unique_lock<std::mutex> l (round->lock);
                        round->moved.wait_for (l, std::chrono::milliseconds (40), [&] { return round->stop || round->ready.count (k) > 0; });
                        if (round->stop) { res.error = round->error; return res; }
                        if (auto it = round->ready.find (k); it != round->ready.end())
                        {
                            got = std::move (it->second);
                            round->ready.erase (it);
                            round->joined = k + 1;
                            break;
                        }
                    }
                    if (! step (shown ((double) round->done))) { res.cancelled = true; return res; }
                }
                round->moved.notify_all();
                const auto& c = chunks[k];
                const int at = (int) (c.start - from);
                for (juce::int64 i = 0; i < c.length; ++i) weights[(size_t) (at + i)] += weightAt (c, c.start + i, n);
                for (size_t s = 0; s < got.size(); ++s)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        auto* d = sum[s].getWritePointer (ch) + at;
                        const auto* x = got[s].getReadPointer (ch);
                        for (juce::int64 i = 0; i < c.length; ++i) d[i] += x[i] * weightAt (c, c.start + i, n);
                    }
                // no later chunk reaches back past the next one's start
                const int ready = (int) ((k + 1 < chunks.size() ? chunks[k + 1].start : n) - from), all = (int) (c.start + c.length - from);
                for (size_t s = 0; s < stems; ++s)
                {
                    float* d[2] = { sum[s].getWritePointer (0), sum[s].getWritePointer (1) };
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        for (int i = 0; i < ready; ++i) d[ch][i] = weights[(size_t) i] > 1.0e-6f ? d[ch][i] / weights[(size_t) i] : 0.0f;
                    }
                    for (int i = 0; i < ready; i += 65536)
                    {
                        if (! step (shown ((double) round->done))) { res.cancelled = true; return res; }
                        if (! back[s]->put (d[0] + i, d[1] + i, juce::jmin (65536, ready - i))) { res.error = "The disk is full"; return res; }
                    }
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        std::copy (d[ch] + ready, d[ch] + all, d[ch]);
                        std::fill (d[ch] + (all - ready), d[ch] + sum[s].getNumSamples(), 0.0f);
                    }
                }
                std::copy (weights.begin() + ready, weights.begin() + all, weights.begin());
                std::fill (weights.begin() + (all - ready), weights.end(), 0.0f);
                from += ready;
            }
            for (auto& b : back) if (! b->finish()) { res.error = "The disk is full"; return res; }
            crew.finished = true;
        }
        if (! step (1.0)) { res.cancelled = true; return res; }
        res.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        return res;
    }

    Result separate (const juce::AudioBuffer<float>& audio, double sampleRate, Quality quality, const juce::File& folder,
                     std::function<bool (double)> progress, int threads)
    {
        Result res;
        res.names = stemNames (quality);
        res.sampleRate = sampleRate;
        if (audio.getNumSamples() == 0 || audio.getNumChannels() == 0) { res.error = "No audio"; return res; }
        const auto work = WorkFolder::make (juce::File::getSpecialLocation (juce::File::tempDirectory));
        if (work == nullptr) { res.error = "The working folder could not be made"; return res; }
        const int n = audio.getNumSamples();
        std::vector<juce::AudioBuffer<float>> stems;
        std::vector<int> at ((size_t) res.names.size(), 0);
        for (int s = 0; s < res.names.size(); ++s) stems.emplace_back (2, n);
        StreamJob job;
        job.length = n;
        job.sampleRate = sampleRate;
        job.work = work->get();
        job.threads = threads;
        job.progress = std::move (progress);
        job.read = [&] (juce::int64 start, int count, float* l, float* r)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* x = audio.getReadPointer (juce::jmin (ch, audio.getNumChannels() - 1)) + start;
                std::copy (x, x + count, ch == 0 ? l : r);
            }
            return true;
        };
        job.write = [&] (int stem, const float* l, const float* r, int count)
        {
            stems[(size_t) stem].copyFrom (0, at[(size_t) stem], l, count);
            stems[(size_t) stem].copyFrom (1, at[(size_t) stem], r, count);
            at[(size_t) stem] += count;
            return true;
        };
        const auto r = separate (job, quality, folder);
        res.error = r.error;
        res.cancelled = r.cancelled;
        res.seconds = r.seconds;
        if (res.error.isEmpty() && ! res.cancelled) res.audio = std::move (stems);
        return res;
    }
}

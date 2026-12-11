#include "speech/Recognizer.h"
#include "engine/Resample.h"
#include "whisper.h"
#include <mutex>

namespace tonkori::speech
{
//==============================================================================
const std::vector<Model>& models()
{
    // SHA-1s from whisper.cpp's models/README.md (v1.9.6). The Core ML encoders' SHA-256s were measured when
    // fetched from the whisper.cpp project on the build Mac (run 73, 11 December 2026); an encoder whose hash is not
    // known (tiny.en's, the self-test's) is not fetched by the app, and that model runs on the CPU.
    static const std::vector<Model> m
    {
        { "tiny.en",             "Tiny, English only (75 MB): the fastest",            "c78c86eb1a8faa21b369bcd33207cc90d64ae9df", "tiny.en",        "", 75,  true,  0 },
        { "base",                "Base, 99 languages (142 MB)",                        "465707469ff3a37a2b9b8d8f89f2f99de7299dac", "base",           "7e6ab77041942572f239b5b602f8aaa1c3ed29d73e3d8f20abea03a773541089", 142, false, 0 },
        { "small",               "Small, 99 languages (466 MB)",                       "55356645c2b361a969dfd0ef2c5a50d530afd8d5", "small",          "de43fb9fed471e95c19e60ae67575c2bf09e8fb607016da171b06ddad313988b", 466, false, 0 },
        { "large-v3-turbo-q5_0", "Large v3 Turbo, 99 languages (547 MB): the best",    "e050f7970618a659205450ad97eb95a18d69c9ee", "large-v3-turbo", "84bedfe895bd7b5de6e8e89a0803dfc5addf8c0c5bc4c937451716bf7cf7988a", 547, false, 0 },
    };
    return m;
}

const Model* findModel (const juce::String& id)
{
    for (auto& m : models()) if (id == m.id) return &m;
    return nullptr;
}

const Model& defaultModel()     { return models().back(); }

juce::File modelFolder()
{
    if (const auto env = juce::SystemStats::getEnvironmentVariable ("TONKORI_WHISPER_MODELS", {}); env.isNotEmpty())
        return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support").getChildFile ("Tonkori DAW").getChildFile ("Models").getChildFile ("Whisper");
}

juce::File weightsFile (const Model& m, const juce::File& folder)      { return folder.getChildFile ("ggml-" + juce::String (m.id) + ".bin"); }
juce::File coreMlFolder (const Model& m, const juce::File& folder)
{
    // whisper.cpp looks for it beside the weights: "ggml-large-v3-turbo-q5_0.bin" -> "ggml-large-v3-turbo-encoder.mlmodelc"
    return folder.getChildFile ("ggml-" + juce::String (m.coreMl != nullptr ? m.coreMl : m.id) + "-encoder.mlmodelc");
}
bool weightsPresent (const Model& m, const juce::File& folder)       { return weightsFile (m, folder).getSize() > (juce::int64) m.megabytes * 1000 * 900; }
bool coreMlPresent (const Model& m, const juce::File& folder)        { return coreMlFolder (m, folder).isDirectory(); }

bool builtWithCoreMl()
{
   #if TONKORI_WHISPER_COREML
    return true;
   #else
    return false;
   #endif
}

//==============================================================================
namespace
{
    /** SHA-1 (FIPS 180-4), streaming. */
    struct Sha1
    {
        uint32_t h[5] { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
        uint8_t block[64] {};
        size_t used = 0;
        uint64_t total = 0;

        static uint32_t rol (uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

        void compress (const uint8_t* p)
        {
            uint32_t w[80];
            for (int i = 0; i < 16; ++i) w[i] = (uint32_t) p[4 * i] << 24 | (uint32_t) p[4 * i + 1] << 16 | (uint32_t) p[4 * i + 2] << 8 | p[4 * i + 3];
            for (int i = 16; i < 80; ++i) w[i] = rol (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
            for (int i = 0; i < 80; ++i)
            {
                uint32_t f, k;
                if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999u; }
                else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1u; }
                else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
                else             { f = b ^ c ^ d;                   k = 0xCA62C1D6u; }
                const uint32_t t = rol (a, 5) + f + e + k + w[i];
                e = d; d = c; c = rol (b, 30); b = a; a = t;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
        }

        void add (const void* data, size_t n)
        {
            auto* p = static_cast<const uint8_t*> (data);
            total += n;
            while (n > 0)
            {
                const size_t take = std::min (n, (size_t) 64 - used);
                std::memcpy (block + used, p, take);
                used += take; p += take; n -= take;
                if (used == 64) { compress (block); used = 0; }
            }
        }

        juce::String finish()
        {
            const uint64_t bits = total * 8;
            const uint8_t one = 0x80, zero = 0;
            add (&one, 1);
            while (used != 56) add (&zero, 1);
            uint8_t len[8];
            for (int i = 0; i < 8; ++i) len[i] = (uint8_t) (bits >> (56 - 8 * i));
            add (len, 8);
            juce::String s;
            for (auto v : h) s << juce::String::toHexString ((juce::int64) v).paddedLeft ('0', 8);
            return s;
        }
    };
}

juce::String sha1Of (const void* data, size_t size)
{
    Sha1 s;
    s.add (data, size);
    return s.finish();
}

juce::String sha1Of (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (in.failedToOpen()) return {};
    Sha1 s;
    juce::HeapBlock<char> buf (1 << 20);
    for (;;)
    {
        const int n = in.read (buf.getData(), 1 << 20);
        if (n <= 0) break;
        s.add (buf.getData(), (size_t) n);
    }
    return s.finish();
}

//==============================================================================
namespace
{
    /** Streams a URL into `to` (via a ".part" file). Empty if it came whole, else what was wrong. */
    juce::String fetchUrl (const juce::String& url, const juce::File& to, const std::function<bool (juce::int64, juce::int64)>& onBytes)
    {
        int status = 0;
        auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                        .withConnectionTimeoutMs (20000)
                                                        .withNumRedirectsToFollow (8)
                                                        .withStatusCode (&status));
        if (in == nullptr || status >= 400) return "could not reach " + juce::URL (url).getDomain() + (status >= 400 ? " (" + juce::String (status) + ")" : juce::String());
        const auto expected = in->getTotalLength();
        auto part = to.getSiblingFile (to.getFileName() + ".part");
        part.deleteFile();
        {
            juce::FileOutputStream out (part);
            if (! out.openedOk()) return "could not write " + part.getFullPathName();
            constexpr int chunk = 1 << 16;
            juce::HeapBlock<char> buf (chunk);
            juce::int64 got = 0;
            for (;;)
            {
                const int n = in->read (buf.getData(), chunk);
                if (n <= 0) break;
                if (! out.write (buf.getData(), (size_t) n)) { out.flush(); part.deleteFile(); return "the disk is full"; }
                got += n;
                if (! onBytes (got, expected)) { out.flush(); part.deleteFile(); return "cancelled"; }
            }
            out.flush();
        }
        if (expected > 0 && part.getSize() != expected) { const auto sz = part.getSize(); part.deleteFile(); return "incomplete (" + juce::String (sz) + " of " + juce::String (expected) + " bytes)"; }
        to.deleteFile();
        return part.moveFileTo (to) ? juce::String() : "could not move it into place";
    }
}

juce::String fetchModel (const Model& m, const juce::File& folder, std::function<bool (double, const juce::String&)> progress)
{
    folder.createDirectory();
    juce::StringArray problems;
    const bool wantCoreMl = builtWithCoreMl() && m.coreMl != nullptr && juce::String (m.coreMlSha256).isNotEmpty() && ! coreMlPresent (m, folder);
    const double share = wantCoreMl ? 0.7 : 1.0;          // of the progress bar the weights take

    if (! weightsPresent (m, folder))
    {
        const auto file = "ggml-" + juce::String (m.id) + ".bin";
        const auto to = weightsFile (m, folder);
        juce::StringArray tried;
        bool ok = false;
        for (auto& url : { "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/" + file,
                           "https://github.com/maamo-maker/tonkori-daw/releases/download/models-whisper-v1/" + file })
        {
            auto r = fetchUrl (url, to, [&] (juce::int64 got, juce::int64 total)
            {
                const double t = total > 0 ? (double) total : (double) m.megabytes * 1.048576e6;
                return ! progress || progress (share * juce::jmin (1.0, (double) got / t), file + "  from " + juce::URL (url).getDomain());
            });
            if (r == "cancelled") return r;
            if (r.isEmpty())
            {
                if (sha1Of (to) == m.sha1) { ok = true; break; }
                to.deleteFile();
                r = "its SHA-1 is not the published one (thrown away)";
            }
            tried.add (juce::URL (url).getDomain() + ": " + r);
        }
        if (! ok) { problems.add (file + " - " + tried.joinIntoString ("; ")); return problems.joinIntoString ("\n"); }
    }

    if (wantCoreMl)
    {
        const auto file = "ggml-" + juce::String (m.coreMl) + "-encoder.mlmodelc.zip";
        const auto zip = folder.getChildFile (file);
        juce::StringArray tried;
        bool ok = false;
        for (auto& url : { "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/" + file,
                           "https://huggingface.co/datasets/ggerganov/whisper.cpp-coreml/resolve/main/" + file })
        {
            auto r = fetchUrl (url, zip, [&] (juce::int64 got, juce::int64 total)
            {
                return ! progress || progress (share + (1.0 - share) * (total > 0 ? juce::jmin (1.0, (double) got / (double) total) : 0.5),
                                               file + "  from " + juce::URL (url).getDomain());
            });
            if (r == "cancelled") return r;
            if (r.isEmpty())
            {
                if (juce::SHA256 (zip).toHexString() == m.coreMlSha256)
                {
                    juce::ZipFile z (zip);
                    const auto unzipped = z.uncompressTo (folder, true);
                    zip.deleteFile();
                    if (unzipped.wasOk() && coreMlPresent (m, folder)) { ok = true; break; }
                    r = "it could not be unpacked: " + unzipped.getErrorMessage();
                }
                else { zip.deleteFile(); r = "its SHA-256 is not the expected one (thrown away)"; }
            }
            tried.add (juce::URL (url).getDomain() + ": " + r);
        }
        // the CPU still works without it: say so, but the weights are there
        if (! ok) problems.add (file + " (Core ML; the CPU will be used) - " + tried.joinIntoString ("; "));
    }
    return problems.joinIntoString ("\n");
}

//==============================================================================
namespace
{
    // whisper.cpp logs through one global callback: what it said while loading tells whether Core ML is in use
    std::mutex logLock;
    juce::String* logSink = nullptr;

    void onLog (ggml_log_level level, const char* text, void*)
    {
        std::lock_guard<std::mutex> l (logLock);
        if (logSink != nullptr && text != nullptr) *logSink << text;
        if (level == GGML_LOG_LEVEL_ERROR && text != nullptr) DBG ("whisper: " << text);
    }

    struct Loaded
    {
        whisper_context* ctx = nullptr;
        juce::String path;
        bool coreMl = false, coreMlAsked = false;
        ~Loaded() { if (ctx != nullptr) whisper_free (ctx); }
    };

    std::mutex runLock;                 // one transcription at a time (and the loaded model with it)
    std::unique_ptr<Loaded> loaded;

    Loaded* load (const juce::File& weights, bool coreMl, juce::String& error)
    {
        if (loaded != nullptr && loaded->path == weights.getFullPathName() && loaded->coreMlAsked == coreMl) return loaded.get();
        loaded.reset();
        juce::String said;
        {
            std::lock_guard<std::mutex> l (logLock);
            logSink = &said;
        }
        whisper_log_set (onLog, nullptr);
        auto cp = whisper_context_default_params();
        cp.use_gpu = false;                               // Core ML or the CPU; no Metal
        auto weightsPath = weights.getFullPathName();
        juce::File hidden;
        if (! coreMl)
        {
            // the Core ML encoder is found beside the weights: to run on the CPU, load them from a name it does not match
            hidden = weights.getSiblingFile (weights.getFileNameWithoutExtension() + ".cpu-only.bin");
            if (! hidden.exists() && ! weights.createSymbolicLink (hidden, true)) hidden = juce::File();
            if (hidden.exists()) weightsPath = hidden.getFullPathName();
        }
        auto* ctx = whisper_init_from_file_with_params (weightsPath.toRawUTF8(), cp);
        {
            std::lock_guard<std::mutex> l (logLock);
            logSink = nullptr;
        }
        if (ctx == nullptr) { error = "The model could not be loaded (" + weights.getFileName() + ")" + (said.isNotEmpty() ? ": " + said.trim().fromLastOccurrenceOf ("\n", false, false) : juce::String()); return nullptr; }
        loaded = std::make_unique<Loaded>();
        loaded->ctx = ctx;
        loaded->path = weights.getFullPathName();
        loaded->coreMlAsked = coreMl;
        loaded->coreMl = said.contains ("Core ML model loaded");
        return loaded.get();
    }

    struct Callbacks
    {
        std::function<bool (double)> progress;
        std::atomic<bool> cancel { false };
        std::atomic<double> fraction { 0.02 }, lastPoll { 0.0 };
        std::mutex pollLock;
    };
}

void unloadModel()
{
    std::lock_guard<std::mutex> l (runLock);
    loaded.reset();
}

Result transcribe (const float* mono, juce::int64 numSamples, double sampleRate, const Model& model, const juce::File& folder,
                   const Options& options, std::function<bool (double)> progress)
{
    Result res;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    res.transcript.model = model.id;
    if (! weightsPresent (model, folder)) { res.error = "The " + juce::String (model.label) + " model is not on this Mac yet (Clip > Speech-to-Text > Model)."; return res; }

    // 16 kHz mono, as Whisper hears
    std::vector<float> pcm;
    if (std::abs (sampleRate - 16000.0) < 0.5) pcm.assign (mono, mono + numSamples);
    else
    {
        tonkori::src::Resampler r;
        if (! r.prepare ((int) std::lround (sampleRate), 16000, 1, 100.0)) { res.error = "Cannot convert " + juce::String (sampleRate) + " Hz to 16 kHz."; return res; }
        std::vector<std::vector<float>> out (1);
        out[0].reserve ((size_t) r.outputLength (numSamples) + 16);
        for (juce::int64 pos = 0; pos < numSamples; pos += 65536)
        {
            const float* p[1] = { mono + pos };
            r.process (p, (int) std::min<juce::int64> (65536, numSamples - pos), out);
            if (progress && ! progress (0.02 * (double) pos / (double) juce::jmax ((juce::int64) 1, numSamples))) { res.cancelled = true; return res; }
        }
        r.finish (out);
        pcm = std::move (out[0]);
    }
    if (pcm.size() < 1600) { res.error = "Too short to transcribe (under 0.1 s)."; return res; }

    std::lock_guard<std::mutex> lock (runLock);
    juce::String error;
    auto* l = load (weightsFile (model, folder), options.useCoreMl && builtWithCoreMl(), error);
    if (l == nullptr) { res.error = error; return res; }
    res.usedCoreMl = l->coreMl;

    Callbacks cb;
    cb.progress = progress;
    if (progress && ! progress (0.02)) { res.cancelled = true; return res; }
    auto p = whisper_full_default_params (WHISPER_SAMPLING_BEAM_SEARCH);
    p.beam_search.beam_size = 5;
    const int cores = juce::SystemStats::getNumCpus();
    p.n_threads = options.threads > 0 ? options.threads : juce::jlimit (1, 8, cores - 2);
    const auto lang = options.language.isEmpty() || options.language == "auto" ? juce::String ("auto") : options.language;
    p.language = model.englishOnly ? "en" : lang.toRawUTF8();
    p.detect_language = false;
    p.translate = false;
    p.token_timestamps = true;              // a time for every token: the words' edges
    p.suppress_nst = true;                  // no [MUSIC] or (laughs)
    p.print_progress = p.print_realtime = p.print_special = p.print_timestamps = false;
    p.progress_callback = [] (whisper_context*, whisper_state*, int pct, void* user)
    {
        auto* c = static_cast<Callbacks*> (user);
        c->fraction = 0.02 + 0.98 * pct / 100.0;
        if (c->progress && ! c->progress (c->fraction.load())) c->cancel = true;
    };
    p.progress_callback_user_data = &cb;
    // Whisper reports progress only between its 30-second windows, so a short recording would hear no Cancel until
    // it is done: the abort check, which Whisper polls all through its computation, asks too (every 50 ms at most)
    p.abort_callback = [] (void* user)
    {
        auto* c = static_cast<Callbacks*> (user);
        if (c->cancel.load()) return true;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (c->progress && now - c->lastPoll.load() > 50.0 && c->pollLock.try_lock())
        {
            c->lastPoll = now;
            if (! c->progress (c->fraction.load())) c->cancel = true;
            c->pollLock.unlock();
        }
        return c->cancel.load();
    };
    p.abort_callback_user_data = &cb;

    const int rc = whisper_full (l->ctx, p, pcm.data(), (int) pcm.size());
    if (cb.cancel.load()) { res.cancelled = true; return res; }
    if (rc != 0) { res.error = "Whisper stopped (" + juce::String (rc) + ")."; return res; }

    // tokens into words: a token that starts with a space starts a word; others (pieces, punctuation) join it.
    // A word's bytes are joined before they are read as UTF-8, since one character can span two tokens.
    const auto eot = whisper_token_eot (l->ctx);
    const int segments = whisper_full_n_segments (l->ctx);
    std::string bytes;
    Word cur;
    double pSum = 0;
    int pN = 0;
    auto flush = [&]
    {
        if (! bytes.empty())
        {
            cur.text = juce::String::fromUTF8 (bytes.data(), (int) bytes.size()).trim();
            cur.p = pN > 0 ? (float) (pSum / pN) : 0.0f;
            if (cur.text.isNotEmpty() && cur.end >= cur.start) res.transcript.words.push_back (cur);
        }
        bytes.clear();
        pSum = 0;
        pN = 0;
    };
    for (int s = 0; s < segments; ++s)
    {
        const int tokens = whisper_full_n_tokens (l->ctx, s);
        for (int k = 0; k < tokens; ++k)
        {
            const auto data = whisper_full_get_token_data (l->ctx, s, k);
            if (data.id >= eot) continue;                            // timestamps and other special tokens
            const char* txt = whisper_full_get_token_text (l->ctx, s, k);
            if (txt == nullptr || *txt == 0) continue;
            const bool startsWord = txt[0] == ' ' || bytes.empty();
            const bool isPunctuation = std::string (txt).find_first_not_of (" .,!?;:\"'-\xe2\x80\x94") == std::string::npos;
            if (startsWord && ! bytes.empty() && ! isPunctuation) flush();
            if (bytes.empty())
            {
                cur = {};
                cur.start = (double) data.t0 / 100.0;
            }
            bytes += txt;
            cur.end = juce::jmax (cur.end, (double) data.t1 / 100.0);
            pSum += data.p;
            ++pN;
        }
        flush();                                                     // a segment ends a word
    }
    res.transcript.language = juce::String (whisper_lang_str (whisper_full_lang_id (l->ctx)));
    // whisper's times run on the 16 kHz signal from its start: the same seconds as the source
    for (auto& w : res.transcript.words)
    {
        w.start = juce::jlimit (0.0, (double) numSamples / sampleRate, w.start);
        w.end = juce::jlimit (w.start, (double) numSamples / sampleRate, w.end);
    }
    res.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
    return res;
}

Result transcribeFile (const juce::File& audio, juce::AudioFormatManager& fm, const Model& model, const juce::File& folder,
                       const Options& options, std::function<bool (double)> progress)
{
    Result res;
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (audio));
    if (r == nullptr) { res.error = "Cannot read " + audio.getFileName(); return res; }
    if (r->lengthInSamples > (juce::int64) (r->sampleRate * 3600.0 * 4)) { res.error = audio.getFileName() + " is over four hours long: transcribe it in parts."; return res; }
    std::vector<float> mono ((size_t) r->lengthInSamples, 0.0f);
    juce::AudioBuffer<float> buf ((int) r->numChannels, 65536);
    for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += 65536)
    {
        const int n = (int) std::min<juce::int64> (65536, r->lengthInSamples - pos);
        r->read (&buf, 0, n, pos, true, true);
        const float g = 1.0f / (float) juce::jmax (1, (int) r->numChannels);
        for (int c = 0; c < (int) r->numChannels; ++c)
            juce::FloatVectorOperations::addWithMultiply (mono.data() + pos, buf.getReadPointer (c), g, n);
    }
    res = transcribe (mono.data(), (juce::int64) mono.size(), r->sampleRate, model, folder, options, std::move (progress));
    res.transcript.file = audio.getFullPathName();
    res.transcript.size = audio.getSize();
    res.transcript.modified = audio.getLastModificationTime().toMilliseconds();
    return res;
}
}

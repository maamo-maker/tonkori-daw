#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
#endif
#include <atomic>
#include <functional>
#include <map>
#include <memory>

/*  Stem separation with Demucs v4 (Meta AI, MIT), run by demucs.cpp (MIT) on Eigen (MPL-2.0).

    Two qualities:
      - Fast: the 4-stem Hybrid Transformer Demucs (htdemucs): drums, bass, vocals, other. One model.
      - Best: the four fine-tuned models (htdemucs_ft), each the best of the four at its own stem, and the
        6-stem model for guitar and piano: drums, bass, vocals, guitar, piano, other. Five models, about
        five times as long.
    The network between the spectrum and the stems is one graph (StemNet.h), on the graphics processor of a Mac where that has been tried and
    is right and sooner, else on the processors.
    The models run at 44.1 kHz stereo (Demucs's own rate); other rates are converted there and back with the
    140 dB resampler. The audio is cut into chunks that run on all cores, joined with crossfades; a cancel
    is heard at each of the model's layers, so it stops within a moment.

    A clip of any length takes the same memory: its audio is read from its source into a working file, each chunk's
    stems are joined and handed on in order, and no chunk is begun that the join is not near. What memory there is, is the
    models' own: a chunk takes about 2.3 GB inside a model, so the number of workers decides it (StemPlan.h fits that to
    the Mac).

    The weights are not in the app: Settings fetches them once (about 390 MB for Best) into
    ~/Library/Application Support/Tonkori DAW/Models/Demucs, each checked against its SHA-256. */

namespace tonkori::stems
{
    enum class Quality { fast, best };

    struct ModelFile
    {
        const char* file;          // ggml weights, as demucs.cpp reads them
        const char* sha256;
        juce::int64 bytes;
        const char* checkpoint;    // the original Demucs checkpoint they convert from, byte for byte
    };

    /** The six weight files (4-stem, 6-stem, and the four fine-tuned). */
    const std::vector<ModelFile>& modelFiles();
    /** The files a quality needs. */
    std::vector<ModelFile> filesFor (Quality);

    juce::File modelFolder();
    /** True when every file the quality needs is there, the right size. (The hash is checked when fetched.) */
    bool modelsPresent (Quality, const juce::File& folder = modelFolder());

    /** The stems, in order, and their audio at the input's rate. */
    struct Result
    {
        juce::StringArray names;
        std::vector<juce::AudioBuffer<float>> audio;
        double sampleRate = 44100.0;
        juce::String error;
        bool cancelled = false;
        double seconds = 0;          // how long it took
    };

    juce::StringArray stemNames (Quality);

    /** One of the networks: stereo at 44.1 kHz in, its sources out (2 channels each, as long as the input). */
    struct Model
    {
        virtual ~Model() = default;
        /** Called from several threads at once. False if `stop` was heard; it asks for that often. */
        virtual bool run (const juce::AudioBuffer<float>& in, std::vector<juce::AudioBuffer<float>>& sources, const std::atomic<bool>& stop) const = 0;
    };

    /** Makes the network of a weight file (none, and why, if it cannot). The self-tests give their own, which need no
        weights: an empty one means Demucs. */
    using ModelMaker = std::function<std::shared_ptr<Model> (const ModelFile&, juce::String& error)>;

    /** A separation of any length. The audio is read forwards from `read`; each stem is handed to `write` in order, at the
        input's rate and exactly as long as it (stems of one model together, then the next model's). */
    struct StreamJob
    {
        juce::int64 length = 0;
        double sampleRate = 44100.0;
        std::function<bool (juce::int64 start, int n, float* left, float* right)> read;
        std::function<bool (int stem, const float* left, const float* right, int n)> write;
        juce::File work;                                // a folder for the working file (44.1 kHz stereo)
        int threads = 0;                                // 0 = all cores, at most 8
        int cutFor = 0;                                 // the chunks as so many threads would have them, however many run (0: as `threads` has them)
        std::function<bool (double)> progress;          // 0...1; false cancels
        ModelMaker model;
        std::function<bool()> room;                     // asked before a chunk is begun beside others: false holds it back. Any thread; may outlive the job
    };

    struct StreamResult
    {
        juce::String error;
        bool cancelled = false;
        double seconds = 0;
    };

    StreamResult separate (const StreamJob&, Quality, const juce::File& folder);

    /** Into how many chunks so much audio is cut: no more workers than that run. */
    int chunksIn (double seconds, int threads);

    /** The network is tried on the graphics processor by a second process: the program itself, started with this flag, the weights and the file
        to answer in. A program that can be that helper names itself here when it starts (the note editor in another host cannot). */
    inline constexpr const char* trialFlag = "--stems-trial";
    juce::File& trialHelper();
    int runTrial (const juce::StringArray& args);

    /** The same for audio in memory: short clips (a plug-in's own, a test's). `progress` gets 0..1 and returns false to
        cancel. Safe to call from a background thread; uses up to `threads` worker threads (0 = all cores, at most 8). */
    Result separate (const juce::AudioBuffer<float>& audio, double sampleRate, Quality, const juce::File& folder,
                     std::function<bool (double)> progress = {}, int threads = 0);

    /** What a chunk takes inside a model with its audio waiting to be joined, and a model's weights, in bytes. Measured with
        the real models on the build Mac (28 Dec 2026), over what the app held before: 3.0 to 3.3 GB with one chunk at a time,
        4.9 to 5.1 with two and 6.9 with three, of 17 s each; 5.8 with two of 34 s, as long as they get. So about 1.2 GB whatever
        the number (StemPlan.h), and up to 2.3 GB a chunk. Linux: 1.8 GB a chunk and nearly nothing besides. Self-test group 241
        holds these to it on every build. */
    constexpr juce::int64 bytesPerWorker = 2400LL * 1024 * 1024, bytesPerModel = 170LL * 1024 * 1024;
}

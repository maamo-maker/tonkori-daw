#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
#endif

/*  Stem separation with Demucs v4 (Meta AI, MIT), run by demucs.cpp (MIT) on Eigen (MPL-2.0).

    Two qualities:
      - Fast: the 4-stem Hybrid Transformer Demucs (htdemucs): drums, bass, vocals, other. One model.
      - Best: the four fine-tuned models (htdemucs_ft), each the best of the four at its own stem, and the
        6-stem model for guitar and piano: drums, bass, vocals, guitar, piano, other. Five models, about
        five times as long.
    The models run at 44.1 kHz stereo (Demucs's own rate); other rates are converted there and back with the
    140 dB resampler. The audio is cut into chunks that run on all cores, joined with crossfades; a cancel
    is heard at each of the model's layers, so it stops within a moment.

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

    /** Separates stereo (or mono, used as both sides) audio. `progress` gets 0..1 and returns false to cancel.
        Safe to call from a background thread; uses up to `threads` worker threads (0 = all cores, at most 8). */
    Result separate (const juce::AudioBuffer<float>& audio, double sampleRate, Quality, const juce::File& folder,
                     std::function<bool (double)> progress = {}, int threads = 0);
}

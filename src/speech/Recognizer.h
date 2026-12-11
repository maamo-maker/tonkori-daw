#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_formats/juce_audio_formats.h>
#endif
#include "speech/Transcript.h"

/*  Speech-to-Text with OpenAI's Whisper (MIT), run on the Mac by whisper.cpp (MIT).

    Nothing leaves the Mac: the audio is read, brought to 16 kHz mono and recognised here. Whisper's
    encoder runs on Core ML (the Neural Engine and GPU) when its Core ML model is beside the weights, and on
    the CPU otherwise (and on every other system); the decoder runs on the CPU.

    The weights are not in the app. Clip > Speech-to-Text > Model fetches the chosen one once, from the
    whisper.cpp project's own copies on Hugging Face, into ~/Library/Application Support/Tonkori DAW/Models/
    Whisper, checked against the SHA-1 the whisper.cpp project publishes for it; and its Core ML encoder,
    checked against its SHA-256. A wrong, partial or tampered file is thrown away. */

namespace tonkori::speech
{
    struct Model
    {
        const char* id;            // whisper.cpp's name ("large-v3-turbo-q5_0")
        const char* label;         // what the menu says
        const char* sha1;          // of ggml-<id>.bin, as whisper.cpp's models/README.md gives it
        const char* coreMl;        // the Core ML encoder's name ("large-v3-turbo"), or nullptr
        const char* coreMlSha256;  // of its .mlmodelc.zip, or "" while not known
        int megabytes;
        bool englishOnly;
        int ahPreset;              // unused (kept for DTW timing later)
    };

    /** The models offered, smallest first. */
    const std::vector<Model>& models();
    const Model* findModel (const juce::String& id);
    const Model& defaultModel();

    juce::File modelFolder();
    juce::File weightsFile (const Model&, const juce::File& folder = modelFolder());
    juce::File coreMlFolder (const Model&, const juce::File& folder = modelFolder());
    bool weightsPresent (const Model&, const juce::File& folder = modelFolder());
    bool coreMlPresent (const Model&, const juce::File& folder = modelFolder());

    /** SHA-1 of a file, lower-case hex (whisper.cpp publishes its models' SHA-1). */
    juce::String sha1Of (const juce::File&);
    juce::String sha1Of (const void* data, size_t size);

    /** Fetches a model's weights, and its Core ML encoder on the Mac, if missing. `progress` gets 0..1 and a line,
        and returns false to cancel. Returns "", "cancelled", or what went wrong. */
    juce::String fetchModel (const Model&, const juce::File& folder, std::function<bool (double, const juce::String&)> progress);

    /** True when this build was made with Core ML (the Mac app). */
    bool builtWithCoreMl();

    struct Options
    {
        juce::String language = "auto";   // "auto", or a code: "en", "fr", ...
        int threads = 0;                    // 0: the performance cores, at most 8
        bool useCoreMl = true;              // false: the CPU even where the Core ML encoder is present
    };

    struct Result
    {
        Transcript transcript;
        juce::String error;
        bool cancelled = false;
        bool usedCoreMl = false;
        double seconds = 0;                 // how long it took
    };

    /** Transcribes a mono signal (any rate: it is brought to 16 kHz here). Safe on a background thread;
        one at a time (a second waits). `progress` gets 0..1 and returns false to cancel. */
    Result transcribe (const float* mono, juce::int64 numSamples, double sampleRate, const Model&, const juce::File& folder,
                       const Options&, std::function<bool (double)> progress = {});

    /** Reads a file (mixing its channels to mono) and transcribes it all. The transcript names the file. */
    Result transcribeFile (const juce::File& audio, juce::AudioFormatManager&, const Model&, const juce::File& folder,
                           const Options&, std::function<bool (double)> progress = {});

    /** Lets go of the loaded model (it stays loaded between transcriptions otherwise). */
    void unloadModel();
}

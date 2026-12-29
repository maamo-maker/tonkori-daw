#pragma once

#include <JuceHeader.h>

namespace tonkori
{
    /** A reader of a WAV file; null when the file is not there (a WAV format given no stream ends the app) or is no WAV. */
    inline std::unique_ptr<juce::AudioFormatReader> wavReader (const juce::File& f)
    {
        auto stream = f.createInputStream();
        if (stream == nullptr) return nullptr;
        juce::WavAudioFormat wav;
        return std::unique_ptr<juce::AudioFormatReader> (wav.createReaderFor (stream.release(), true));
    }

    /** A 32-bit float WAV written a stretch at a time. (Past 4 GB it is an RF64 WAV, which every reader here knows.) */
    class FloatWav
    {
    public:
        FloatWav (const juce::File& f, double rate, int channels) : count (channels)
        {
            f.deleteFile();                                             // (an output stream goes on at a file's end)
            juce::WavAudioFormat wav;
            auto os = f.createOutputStream (1 << 18);
            if (os == nullptr || ! os->openedOk()) return;
            writer.reset (wav.createWriterFor (os.get(), rate, (unsigned int) channels, 32, {}, 0));
            if (writer != nullptr) os.release();
        }
        bool ok() const { return writer != nullptr; }
        bool write (const float* const* x, int n) { return writer != nullptr && writer->writeFromFloatArrays (x, count, n); }
        /** False when the end of it could not be written. */
        bool close() { const bool good = writer != nullptr && writer->flush(); writer = nullptr; return good; }

    private:
        int count;
        std::unique_ptr<juce::AudioFormatWriter> writer;
    };
}

#include "stems/LayerModel.h"

namespace tonkori::layers
{
    juce::String render (const juce::File& original, const Layers& layers, const juce::File& to, juce::AudioFormatManager& fm, const std::function<bool (double)>& go)
    {
        std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (original));
        if (in == nullptr || in->lengthInSamples <= 0) return original.getFileName() + " could not be read.";
        const int channels = (int) in->numChannels;
        const auto length = in->lengthInSamples;
        const double rate = in->sampleRate;
        const auto start = (juce::int64) std::llround (layers.start * rate);

        // each layer that is to be other than it is, and by how much it changes on each side
        struct Part { std::unique_ptr<juce::AudioFormatReader> file, sung; double left, right; std::vector<Cut> cuts; };
        std::vector<Part> parts;
        for (auto& l : layers.all)
        {
            const bool heard = layers.heard (l);
            const double g = ! heard || l.gainDb <= -120.0 ? 0.0 : std::pow (10.0, l.gainDb / 20.0);
            Part p { nullptr, nullptr, g * juce::jmin (1.0, 1.0 - l.pan), g * juce::jmin (1.0, 1.0 + l.pan), heard ? l.cuts : std::vector<Cut>() };
            if (channels == 1) p.left = p.right = g;                                    // (a mono recording has no sides)
            const bool sung = heard && l.sung != juce::File();
            if (p.left == 1.0 && p.right == 1.0 && p.cuts.empty() && ! sung) continue;
            p.file.reset (fm.createReaderFor (l.file));
            if (p.file == nullptr) return "The layer " + l.name + " is not there: find the layers again.";
            if (std::abs (p.file->sampleRate - rate) > 0.01) return "The layer " + l.name + " is not of this recording: find the layers again.";
            if (sung)
            {
                p.sung.reset (fm.createReaderFor (l.sung));
                if (p.sung == nullptr || p.sung->lengthInSamples != p.file->lengthInSamples) return "The notes of the layer " + l.name + " could not be read.";
            }
            parts.push_back (std::move (p));
        }

        to.getParentDirectory().createDirectory();
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        part.deleteFile();
        const auto full = [&] { part.deleteFile(); return to.getFileName() + " could not be written: is the disk full?"; };
        {
            std::unique_ptr<juce::OutputStream> os = part.createOutputStream (1 << 18);
            if (os == nullptr) return to.getParentDirectory().getFullPathName() + " could not be written to.";
            juce::WavAudioFormat wav;
            std::unordered_map<juce::String, juce::String> about;                        // (its time of day goes with it)
            for (auto& k : in->metadataValues.getAllKeys()) if (k.startsWith ("bwav")) about[k] = in->metadataValues[k];
            auto out = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (32)
                                                     .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint).withMetadataValues (about));
            if (out == nullptr) return to.getFileName() + " could not be written.";
            constexpr int block = 1 << 16;
            const double fade = juce::jmax (1.0, 0.005 * rate);                          // the ends of a cut
            juce::AudioBuffer<float> b (channels, block), x (2, block), y (2, block);
            std::vector<double> sum[2] { std::vector<double> ((size_t) block), std::vector<double> ((size_t) block) };
            for (juce::int64 at = 0; at < length; at += block)
            {
                const int n = (int) juce::jmin ((juce::int64) block, length - at);
                b.setSize (channels, n, false, false, true);
                b.clear();
                if (! in->read (&b, 0, n, at, true, true)) { out = nullptr; part.deleteFile(); return original.getFileName() + " could not be read."; }
                bool any = false;
                for (auto& s : sum) std::fill (s.begin(), s.end(), 0.0);
                for (auto& p : parts)
                {
                    const auto from = juce::jmax (at, start), end = juce::jmin (at + n, start + p.file->lengthInSamples);
                    if (end <= from) continue;
                    const int k = (int) (end - from), into = (int) (from - at);
                    x.clear();
                    if (! p.file->read (&x, 0, k, from - start, true, true)) { out = nullptr; part.deleteFile(); return "A layer could not be read: find the layers again."; }
                    if (p.sung != nullptr) { y.clear(); if (! p.sung->read (&y, 0, k, from - start, true, true)) { out = nullptr; part.deleteFile(); return "The notes of a layer could not be read."; } }
                    const auto& now = p.sung != nullptr ? y : x;                          // (its sound with its notes as they are asked for)
                    any = true;
                    size_t c = 0;
                    for (int i = 0; i < k; ++i)
                    {
                        // what the layer is to be here, less what it is
                        double l = p.left, r = p.right;
                        if (! p.cuts.empty())
                        {
                            const double t = (double) (from + i);
                            while (c < p.cuts.size() && p.cuts[c].to * rate + fade < t) ++c;
                            double g = 1.0;
                            for (size_t q = c; q < p.cuts.size() && p.cuts[q].from * rate - fade < t; ++q)
                            {
                                const double in_ = juce::jlimit (0.0, 1.0, juce::jmin (t - p.cuts[q].from * rate, p.cuts[q].to * rate - t) / fade * 0.5 + 0.5);       // (half inside the cut, half outside)
                                g += (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * in_)) * ((p.cuts[q].gainDb <= -120.0 ? 0.0 : std::pow (10.0, p.cuts[q].gainDb / 20.0)) - 1.0);
                            }
                            l *= g; r *= g;
                        }
                        const int other = p.file->numChannels > 1 ? 1 : 0;
                        if (p.sung == nullptr) { sum[0][(size_t) (into + i)] += (l - 1.0) * x.getSample (0, i); sum[1][(size_t) (into + i)] += (r - 1.0) * x.getSample (other, i); continue; }
                        sum[0][(size_t) (into + i)] += l * now.getSample (0, i) - (double) x.getSample (0, i);
                        sum[1][(size_t) (into + i)] += r * now.getSample (other, i) - (double) x.getSample (other, i);
                    }
                }
                if (any)
                    for (int i = 0; i < n; ++i)
                    {
                        if (channels == 1) { b.setSample (0, i, (float) (b.getSample (0, i) + 0.5 * (sum[0][(size_t) i] + sum[1][(size_t) i]))); continue; }
                        for (int ch = 0; ch < 2; ++ch) if (sum[ch][(size_t) i] != 0.0) b.setSample (ch, i, (float) (b.getSample (ch, i) + sum[ch][(size_t) i]));
                    }
                if (! out->writeFromAudioSampleBuffer (b, 0, n)) { out = nullptr; return full(); }
                if (go && ! go ((double) (at + n) / (double) length)) { out = nullptr; part.deleteFile(); return "cancelled"; }
            }
            if (! out->flush()) { out = nullptr; return full(); }
        }
        to.deleteFile();
        return part.moveFileTo (to) ? juce::String() : to.getFileName() + " could not be written.";
    }
}

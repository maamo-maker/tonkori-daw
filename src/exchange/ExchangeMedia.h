#pragma once

#include <JuceHeader.h>

/*  Media helpers shared by AAF and OMF import: finding linked media by name, and writing the
    file a clip can play from several mono files (one per channel) or from some channels of a
    multichannel file. */

namespace tonkori::exchange::media
{
    /** A file by name in a folder or its sub-folders, a few levels down (a file on the Desktop
        mustn't trigger a search of everything below it). */
    inline juce::File findByName (const juce::File& dir, const juce::String& name, int depth, int& budget)
    {
        if (name.isEmpty()) return {};
        if (auto f = dir.getChildFile (name); f.existsAsFile()) return f;
        if (depth <= 0) return {};
        for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findDirectories))
        {
            if (--budget <= 0) return {};
            if (auto f = findByName (entry.getFile(), name, depth - 1, budget); f != juce::File()) return f;
        }
        return {};
    }

    /** The first of these names found in these folders (each searched a few levels down). */
    inline juce::File findAny (const juce::StringArray& names, std::initializer_list<juce::File> folders)
    {
        for (auto& folder : folders)
        {
            if (! folder.isDirectory()) continue;
            for (auto& n : names)
            {
                int budget = 5000;                          // folders looked into, at most
                if (auto f = findByName (folder, n, 3, budget); f != juce::File()) return f;
            }
        }
        return {};
    }

    /** One interleaved WAV from (file, channel) parts, channel 0 meaning all of a file's channels,
        written once per distinct set (cache) into the folder. Empty if a part can't be read. */
    inline juce::File combine (const std::vector<std::pair<juce::File, int>>& parts, juce::AudioFormatManager& formats,
                               const juce::File& folder, std::map<juce::String, juce::File>& cache, int& written)
    {
        juce::String key, name;
        for (auto& [f, ch] : parts)
        {
            key << f.getFullPathName() << "|" << ch << ";";
            if (name.isEmpty()) name = f.getFileNameWithoutExtension();
        }
        if (auto it = cache.find (key); it != cache.end()) return it->second;

        std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
        std::vector<std::pair<int, int>> map;
        double rate = 0;
        juce::int64 length = 0;
        int bits = 24;
        for (auto& [f, ch] : parts)
        {
            std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
            if (r == nullptr) return {};
            rate = rate > 0 ? rate : r->sampleRate;
            length = juce::jmax (length, r->lengthInSamples);
            bits = juce::jmax (bits, (int) r->bitsPerSample);
            const int idx = (int) readers.size();
            if (ch == 0) for (int c = 0; c < (int) r->numChannels; ++c) map.push_back ({ idx, c });
            else map.push_back ({ idx, juce::jlimit (0, (int) r->numChannels - 1, ch - 1) });
            readers.push_back (std::move (r));
        }

        folder.createDirectory();
        const auto out = folder.getNonexistentChildFile (name + " (" + juce::String ((int) map.size()) + " ch)", ".wav", false);
        {
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (out);
            juce::WavAudioFormat wav;
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels ((int) map.size())
                            .withBitsPerSample (bits >= 32 ? 32 : 24);
            if (bits >= 32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            auto w = wav.createWriterFor (os, opts);
            if (w == nullptr) return {};
            const int block = 65536;
            juce::AudioBuffer<float> buf ((int) map.size(), block);
            std::vector<juce::AudioBuffer<float>> src;
            for (auto& r : readers) src.emplace_back ((int) r->numChannels, block);
            for (juce::int64 pos = 0; pos < length; pos += block)
            {
                const int n = (int) juce::jmin ((juce::int64) block, length - pos);
                for (size_t i = 0; i < readers.size(); ++i)
                {
                    src[i].clear();
                    readers[i]->read (&src[i], 0, n, pos, true, true);
                }
                for (size_t c = 0; c < map.size(); ++c)
                    buf.copyFrom ((int) c, 0, src[(size_t) map[c].first], map[c].second, 0, n);
                w->writeFromAudioSampleBuffer (buf, 0, n);
            }
        }
        ++written;
        cache[key] = out;
        return out;
    }

    /** Where a clip's missing media should be, so it plays once the file is put there: the given
        absolute path when it is one on this computer, else the folder, by name. */
    inline juce::File offlineFile (juce::String path, const juce::String& name, const juce::File& folder)
    {
        path = juce::URL::removeEscapeChars (path).replaceCharacter ('\\', '/');
        if (path.startsWithIgnoreCase ("file://")) path = path.substring (7);
        if (path.startsWithIgnoreCase ("localhost/")) path = path.substring (9);
        if (path.startsWithChar ('/') && ! path.substring (0, 4).containsChar (':'))       // not "/c:/..." (Windows)
            return juce::File (path);
        auto base = name.isNotEmpty() ? name : juce::String ("offline");
        for (auto* ext : { ".wav", ".wave", ".aif", ".aiff", ".aifc", ".mxf", ".mp3", ".bwf" })
            if (base.endsWithIgnoreCase (ext)) base = base.dropLastCharacters ((int) strlen (ext));
        return folder.getChildFile (juce::File::createLegalFileName (base) + ".wav");
    }
}

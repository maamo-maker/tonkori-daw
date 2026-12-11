#pragma once

#include <JuceHeader.h>

/*  Build 50, row 3: several stems in one multichannel file (Pro Tools' multi-stem bounce to one file).

    The stems are rendered one by one as usual (each already at the export's word length and dither), then
    interleaved in a fixed order: the stems in track order, each as its left then right channel. The order is
    written into the file twice: the BWF description (bext) lists it in words, and an iXML chunk lists each
    channel's name in its TRACK_LIST, the way field recorders and post tools read a polyphonic file. */

namespace tonkori::stempoly
{
    struct Stem { juce::String name; juce::File file; };

    inline juce::String xmlEscape (const juce::String& s)
    {
        return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;");
    }

    /** The iXML document naming every channel, in order. */
    inline juce::String ixml (const juce::StringArray& channelNames)
    {
        juce::String x;
        x << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<BWFXML><IXML_VERSION>2.10</IXML_VERSION><TRACK_LIST><TRACK_COUNT>"
          << channelNames.size() << "</TRACK_COUNT>";
        for (int i = 0; i < channelNames.size(); ++i)
            x << "<TRACK><CHANNEL_INDEX>" << (i + 1) << "</CHANNEL_INDEX><INTERLEAVE_INDEX>" << (i + 1) << "</INTERLEAVE_INDEX><NAME>"
              << xmlEscape (channelNames[i]) << "</NAME></TRACK>";
        x << "</TRACK_LIST></BWFXML>";
        return x;
    }

    /** Appends a RIFF chunk to a finished WAV file and corrects the RIFF size (files under 4 GB). */
    inline bool appendChunk (const juce::File& wav, const char* id, const juce::MemoryBlock& data)
    {
        if (wav.getSize() + (juce::int64) data.getSize() + 16 >= 0xffffffffLL) return false;
        {
            juce::FileInputStream in (wav);
            char riff[4] {};
            if (! in.openedOk() || in.read (riff, 4) != 4 || juce::String (riff, 4) != "RIFF") return false;
        }
        juce::FileOutputStream out (wav);
        if (! out.openedOk()) return false;
        out.setPosition (wav.getSize());
        out.write (id, 4);
        out.writeInt ((int) data.getSize());
        out.write (data.getData(), data.getSize());
        if (data.getSize() % 2 != 0) out.writeByte (0);
        out.flush();
        const auto total = out.getPosition();
        out.setPosition (4);
        out.writeInt ((int) (total - 8));
        out.flush();
        return true;
    }

    /** Interleaves the stems into one file at `bits` (16, 24 or 32 float). The stems' channels are taken as
        they are (a mono stem gives one channel). Returns the channel names in their order, empty on failure. */
    inline juce::StringArray combine (const std::vector<Stem>& stems, const juce::File& dest, int bits, juce::AudioFormatManager& fm,
                                      const juce::String& description)
    {
        std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
        juce::StringArray names;
        double rate = 0;
        juce::int64 length = 0;
        int channels = 0;
        for (auto& s : stems)
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (s.file));
            if (r == nullptr) return {};
            rate = r->sampleRate;
            length = std::max (length, r->lengthInSamples);
            const int n = (int) r->numChannels;
            for (int c = 0; c < n; ++c) names.add (s.name + (n == 2 ? (c == 0 ? " L" : " R") : n == 1 ? "" : " " + juce::String (c + 1)));
            channels += n;
            readers.push_back (std::move (r));
        }
        if (channels == 0) return {};
        dest.deleteFile();
        juce::StringPairArray meta;
        meta.set (juce::WavAudioFormat::bwavDescription, description.substring (0, 256));
        meta.set (juce::WavAudioFormat::bwavOriginator, "Tonkori DAW");
        {
            juce::WavAudioFormat wav;
            auto os = dest.createOutputStream();
            if (os == nullptr) return {};
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned int) channels, bits, meta, 0));
            if (w == nullptr) return {};
            os.release();
            const int block = 65536;
            juce::AudioBuffer<float> all (channels, block), one;
            for (juce::int64 pos = 0; pos < length; pos += block)
            {
                const int n = (int) std::min<juce::int64> (block, length - pos);
                all.clear();
                int at = 0;
                for (auto& r : readers)
                {
                    one.setSize ((int) r->numChannels, n, false, false, true);
                    one.clear();
                    r->read (&one, 0, n, pos, true, true);
                    for (int c = 0; c < one.getNumChannels(); ++c) all.copyFrom (at + c, 0, one, c, 0, n);
                    at += one.getNumChannels();
                }
                if (! w->writeFromAudioSampleBuffer (all, 0, n)) return {};
            }
        }
        const auto x = ixml (names);
        juce::MemoryBlock mb (x.toRawUTF8(), x.getNumBytesAsUTF8());
        appendChunk (dest, "iXML", mb);
        return names;
    }
}

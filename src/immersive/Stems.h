#pragma once

#include <JuceHeader.h>
#include "ImmersivePlugins.h"
#include "../model/Timecode.h"

namespace te = tracktion;

/*  Tonkori Immersive stems (Build 55, lane D): File > Export > Tonkori Immersive Stems.

    The speaker bus, rendered to each chosen layout from 5.0.2 to 9.1.6, written as one discrete multichannel Broadcast
    Wave file per layout ("<name> 7.1.4.wav"): the scene's objects and beds rendered to that layout as the session
    would play them on it, through the speaker bus's own fader and plug-ins, but not its monitor (the room's trims,
    delays, mutes and solos are for listening, not for delivery).

    Each file names its speakers in channel order, in two places:
    - the iXML chunk's TRACK_LIST: per channel its CHANNEL_INDEX, INTERLEAVE_INDEX, NAME (the short name a mixer knows,
      "Ltf") and FUNCTION (iXML's generic surround function, "Tl-GENERIC", where it has one); NOTE gives the BS.2051
      labels; SPEED the rate, the word length and the time since midnight;
    - the BWF bext chunk: its description lists the layout and the BS.2051 labels, with the originator ("Tonkori DAW")
      and the time reference (samples since midnight, from the session's timecode start).
    The format chunk is WAVE_FORMAT_EXTENSIBLE; its speaker mask is set where each speaker has a WAVE position and the
    channels stand in the mask's order (the 5.x.y layouts), and left at 0 (no positions given) otherwise, so a reader
    never puts a channel on the wrong speaker. Files past 4 GB are RF64, the iXML chunk added with their 64-bit size
    corrected.

    The layouts (channel orders are ITU-R BS.2051's, as the presets list them):
      5.0.2  5.1.2   M+030 M-030 M+000 (LFE1) M+110 M-110 U+030 U-030          BS.2051 system C (2+5+0)
      5.0.4  5.1.4   the 5.1.4 preset (4+5+0)
      7.0.2  7.1.2   M+030 M-030 M+000 (LFE1) M+090 M-090 M+135 M-135 U+045 U-045   7.1.4's front heights
      7.0.4  7.1.4   the 7.1.4 preset (4+7+0)
      9.0.4  9.1.4   the 9.1.4 preset (4+9+0, with its screen pair)
      9.0.6  9.1.6   the 9.1.6 preset (Tonkori's: 7.1.4, the wides M+-060, the side heights U+-090)
    An x.0.y layout is its x.1.y without LFE1. */

namespace tonkori::immersive::stems
{
    //==============================================================================
    inline const std::vector<Layout>& layouts()
    {
        static const std::vector<Layout> all = []
        {
            using tonkori::immersive::detail::make;
            auto without = [] (Layout l, const char* id)
            {
                l.id = id;
                l.name = id;
                l.bs2051 = {};
                l.speakers.erase (std::remove_if (l.speakers.begin(), l.speakers.end(), [] (const Speaker& s) { return s.label == "LFE1"; }), l.speakers.end());
                return l;
            };
            const auto l512 = make ("5.1.2", "2+5+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                                        { "M+110", 110, 0, false }, { "M-110", -110, 0, false }, { "U+030", 30, 30, false }, { "U-030", -30, 30, false } });
            const auto l712 = make ("7.1.2", "",      { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                                        { "M+090", 90, 0, false }, { "M-090", -90, 0, false }, { "M+135", 135, 0, false }, { "M-135", -135, 0, false },
                                                        { "U+045", 45, 30, false }, { "U-045", -45, 30, false } });
            const auto& l514 = preset ("5.1.4");
            const auto& l714 = preset ("7.1.4");
            const auto& l914 = preset ("9.1.4");
            const auto& l916 = preset ("9.1.6");
            return std::vector<Layout> { without (l512, "5.0.2"), l512, without (l514, "5.0.4"), l514, without (l712, "7.0.2"), l712,
                                         without (l714, "7.0.4"), l714, without (l914, "9.0.4"), l914, without (l916, "9.0.6"), l916 };
        }();
        return all;
    }

    /** A stem layout by its id ("7.1.4"), or none. */
    inline const Layout* layout (const juce::String& id)
    {
        for (auto& l : layouts()) if (l.id == id) return &l;
        return nullptr;
    }

    //==============================================================================
    namespace detail
    {
        struct Name { const char* label; const char* name; const char* function; juce::uint32 wave; };

        // the BS.2051 label, the short name, iXML's generic function, the WAVE_FORMAT_EXTENSIBLE speaker bit
        inline const Name* find (const juce::String& label)
        {
            static const Name table[] {
                { "M+030", "L",    "L-GENERIC",    0x1 },     { "M-030", "R",    "R-GENERIC",    0x2 },     { "M+000", "C",   "C-GENERIC",   0x4 },
                { "LFE1",  "LFE",  "LFE-GENERIC",  0x8 },     { "LFE2",  "LFE2", "LFE2-GENERIC", 0 },
                { "M+110", "Ls",   "Ls-GENERIC",   0x10 },    { "M-110", "Rs",   "Rs-GENERIC",   0x20 },
                { "M+090", "Lss",  "Sl-GENERIC",   0x200 },   { "M-090", "Rss",  "Sr-GENERIC",   0x400 },
                { "M+135", "Lrs",  "Ls-GENERIC",   0x10 },    { "M-135", "Rrs",  "Rs-GENERIC",   0x20 },
                { "M+060", "Lw",   "",             0 },       { "M-060", "Rw",   "",             0 },
                { "M+SC",  "Lsc",  "Lc-GENERIC",   0x40 },    { "M-SC",  "Rsc",  "Rc-GENERIC",   0x80 },     { "M+180", "Cs",  "Cs-GENERIC",  0x100 },
                { "U+030", "Ltf",  "Tl-GENERIC",   0x1000 },  { "U-030", "Rtf",  "Tr-GENERIC",   0x4000 },
                { "U+045", "Ltf",  "Tl-GENERIC",   0x1000 },  { "U-045", "Rtf",  "Tr-GENERIC",   0x4000 },   { "U+000", "Tfc", "Tc-GENERIC",  0x2000 },
                { "U+090", "Ltm",  "Tsl-GENERIC",  0 },       { "U-090", "Rtm",  "Tsr-GENERIC",  0 },        { "T+000", "Tc",  "VoG-GENERIC", 0x800 },
                { "U+110", "Ltr",  "Trl-GENERIC",  0x8000 },  { "U-110", "Rtr",  "Trr-GENERIC",  0x20000 },
                { "U+135", "Ltr",  "Trl-GENERIC",  0x8000 },  { "U-135", "Rtr",  "Trr-GENERIC",  0x20000 },  { "U+180", "Tbc", "Trc-GENERIC", 0x10000 },
                { "B+000", "Bfc",  "Bc-GENERIC",   0 },       { "B+045", "Bfl",  "Bl-GENERIC",   0 },        { "B-045", "Bfr", "Br-GENERIC",  0 },
            };
            for (auto& n : table) if (label == n.label) return &n;
            return nullptr;
        }

        inline juce::String xmlEscape (const juce::String& s)
        {
            return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;");
        }
    }

    /** The speaker's short name ("Ltf"); a speaker of a custom layout keeps its own label. */
    inline juce::String speakerName (const Speaker& s)     { auto* n = detail::find (s.label); return n != nullptr ? juce::String (n->name) : s.label; }

    /** iXML's function for the speaker ("Tl-GENERIC"), empty where iXML has none (the wides). */
    inline juce::String speakerFunction (const Speaker& s) { auto* n = detail::find (s.label); return n != nullptr ? juce::String (n->function) : juce::String(); }

    /** The WAVE_FORMAT_EXTENSIBLE speaker mask: every speaker's bit when each has one and they stand in the mask's
        order (a reader puts channel k on the k-th bit set); 0 (no positions) otherwise. */
    inline juce::uint32 channelMask (const Layout& l)
    {
        juce::uint32 mask = 0, last = 0;
        for (auto& s : l.speakers)
        {
            auto* n = detail::find (s.label);
            if (n == nullptr || n->wave == 0 || n->wave <= last) return 0;
            mask |= n->wave;
            last = n->wave;
        }
        return mask;
    }

    //==============================================================================
    struct FileInfo
    {
        juce::String project, layoutId;
        double sampleRate = 48000.0;
        int bits = 24;                          // 24 (PCM) or 32 (float)
        juce::int64 timeReference = 0;          // samples since midnight at the file's first sample
        juce::String timecodeRate = "25/1";     // as iXML writes it
        bool dropFrame = false;
    };

    /** The bext description: the layout and its BS.2051 labels, in channel order. */
    inline juce::String describe (const Layout& l)
    {
        juce::StringArray labels;
        for (auto& s : l.speakers) labels.add (s.label);
        return "Tonkori Immersive stems, " + l.id + (l.bs2051.isNotEmpty() ? " (BS.2051 " + l.bs2051 + ")" : juce::String()) + ": " + labels.joinIntoString (" ");
    }

    /** The iXML document: the speakers in channel order (TRACK_LIST), the labels (NOTE), the rate and time (SPEED). */
    inline juce::String ixml (const Layout& l, const FileInfo& info)
    {
        using detail::xmlEscape;
        const auto rate = (juce::int64) std::llround (info.sampleRate);
        juce::String x;
        x << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<BWFXML>\n<IXML_VERSION>2.10</IXML_VERSION>\n";
        if (info.project.isNotEmpty()) x << "<PROJECT>" << xmlEscape (info.project) << "</PROJECT>\n";
        x << "<NOTE>" << xmlEscape (describe (l)) << "</NOTE>\n";
        x << "<SPEED>\n<NOTE>Tonkori DAW</NOTE>\n<FILE_SAMPLE_RATE>" << rate << "</FILE_SAMPLE_RATE>\n<AUDIO_BIT_DEPTH>" << info.bits << "</AUDIO_BIT_DEPTH>\n"
          << "<DIGITIZER_SAMPLE_RATE>" << rate << "</DIGITIZER_SAMPLE_RATE>\n<TIMECODE_RATE>" << info.timecodeRate << "</TIMECODE_RATE>\n"
          << "<TIMECODE_FLAG>" << (info.dropFrame ? "DF" : "NDF") << "</TIMECODE_FLAG>\n"
          << "<TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_HI>" << (juce::int64) ((juce::uint64) info.timeReference >> 32) << "</TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_HI>\n"
          << "<TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_LO>" << (juce::int64) ((juce::uint64) info.timeReference & 0xffffffffu) << "</TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_LO>\n"
          << "<TIMESTAMP_SAMPLE_RATE>" << rate << "</TIMESTAMP_SAMPLE_RATE>\n</SPEED>\n";
        x << "<TRACK_LIST>\n<TRACK_COUNT>" << l.channels() << "</TRACK_COUNT>\n";
        for (int k = 0; k < l.channels(); ++k)
        {
            const auto& s = l.speakers[(size_t) k];
            x << "<TRACK><CHANNEL_INDEX>" << (k + 1) << "</CHANNEL_INDEX><INTERLEAVE_INDEX>" << (k + 1) << "</INTERLEAVE_INDEX><NAME>"
              << xmlEscape (speakerName (s)) << "</NAME><FUNCTION>" << xmlEscape (speakerFunction (s)) << "</FUNCTION></TRACK>\n";
        }
        x << "</TRACK_LIST>\n</BWFXML>\n";
        return x;
    }

    struct Track
    {
        int channelIndex = 0, interleaveIndex = 0;
        juce::String name, function;
    };

    /** The TRACK_LIST of an iXML document, in its order. */
    inline std::vector<Track> tracksIn (const juce::String& doc)
    {
        std::vector<Track> out;
        if (auto xml = juce::parseXML (doc))
            if (auto* list = xml->getChildByName ("TRACK_LIST"))
                for (auto* t : list->getChildWithTagNameIterator ("TRACK"))
                {
                    Track tr;
                    if (auto* e = t->getChildByName ("CHANNEL_INDEX")) tr.channelIndex = e->getAllSubText().trim().getIntValue();
                    if (auto* e = t->getChildByName ("INTERLEAVE_INDEX")) tr.interleaveIndex = e->getAllSubText().trim().getIntValue();
                    if (auto* e = t->getChildByName ("NAME")) tr.name = e->getAllSubText().trim();
                    if (auto* e = t->getChildByName ("FUNCTION")) tr.function = e->getAllSubText().trim();
                    out.push_back (tr);
                }
        return out;
    }

    //==============================================================================
    namespace detail
    {
        /** Each chunk's id, where its data starts and its size (the 64-bit sizes of an RF64 file from its ds64). */
        struct Chunk { juce::String id; juce::int64 dataAt = 0, size = 0; };

        inline std::vector<Chunk> chunksOf (juce::InputStream& in, bool& rf64)
        {
            std::vector<Chunk> out;
            char head[4] {};
            in.setPosition (0);
            if (in.read (head, 4) != 4) return out;
            const juce::String riff (head, 4);
            rf64 = riff == "RF64" || riff == "BW64";
            if (riff != "RIFF" && ! rf64) return out;
            in.readInt();
            char wave[4] {};
            if (in.read (wave, 4) != 4 || juce::String (wave, 4) != "WAVE") return out;
            juce::int64 dataSize64 = -1;
            while (! in.isExhausted() && in.getPosition() + 8 <= in.getTotalLength())
            {
                char id[4] {};
                if (in.read (id, 4) != 4) break;
                const auto size32 = (juce::uint32) in.readInt();
                Chunk c { juce::String (id, 4), in.getPosition(), (juce::int64) size32 };
                if (c.id == "ds64" && size32 >= 16)
                {
                    in.readInt64();                    // the RIFF size
                    dataSize64 = in.readInt64();
                }
                if (c.id == "data" && size32 == 0xffffffffu && dataSize64 >= 0) c.size = dataSize64;
                out.push_back (c);
                in.setPosition (c.dataAt + c.size + (c.size & 1));
            }
            return out;
        }
    }

    /** Adds a chunk at the end of a WAV file and corrects its size: the RIFF header's, or an RF64 file's 64-bit size in
        its ds64 chunk. */
    inline bool appendChunk (const juce::File& wav, const char* id, const juce::MemoryBlock& data)
    {
        bool rf64 = false;
        juce::int64 ds64At = -1;
        {
            juce::FileInputStream in (wav);
            if (! in.openedOk()) return false;
            const auto chunks = detail::chunksOf (in, rf64);
            if (chunks.empty()) return false;
            for (auto& c : chunks) if (c.id == "ds64") ds64At = c.dataAt;
            if (rf64 && ds64At < 0) return false;
        }
        const auto total = wav.getSize() + 8 + (juce::int64) data.getSize() + (juce::int64) (data.getSize() & 1);
        if (! rf64 && total - 8 >= 0xffffffffLL) return false;
        juce::FileOutputStream out (wav);
        if (! out.openedOk()) return false;
        out.setPosition (wav.getSize());
        out.write (id, 4);
        out.writeInt ((int) data.getSize());
        out.write (data.getData(), data.getSize());
        if (data.getSize() % 2 != 0) out.writeByte (0);
        if (rf64) { out.setPosition (ds64At); out.writeInt64 (total - 8); }
        else      { out.setPosition (4);      out.writeInt ((int) (juce::uint32) (total - 8)); }
        out.flush();
        return ! out.getStatus().failed();
    }

    /** Sets the speaker mask of a WAVE_FORMAT_EXTENSIBLE format chunk. */
    inline bool setChannelMask (const juce::File& wav, juce::uint32 mask)
    {
        juce::int64 fmtAt = -1;
        {
            juce::FileInputStream in (wav);
            bool rf64 = false;
            for (auto& c : detail::chunksOf (in, rf64))
                if (c.id == "fmt " && c.size >= 40)
                {
                    in.setPosition (c.dataAt);
                    if ((juce::uint16) in.readShort() == 0xfffe) fmtAt = c.dataAt;
                }
        }
        if (fmtAt < 0) return false;
        juce::FileOutputStream out (wav);
        if (! out.openedOk()) return false;
        out.setPosition (fmtAt + 20);
        out.writeInt ((int) mask);
        out.flush();
        return ! out.getStatus().failed();
    }

    //==============================================================================
    /** What a stem file says about itself, read chunk by chunk. */
    struct ReadBack
    {
        bool ok = false, rf64 = false, isFloat = false;
        juce::String error;
        int channels = 0, bits = 0;
        double sampleRate = 0;
        juce::uint32 mask = 0;
        juce::int64 frames = 0, timeReference = 0;
        juce::String description, originator, originatorRef, ixml;
        std::vector<Track> tracks;
    };

    inline ReadBack read (const juce::File& f)
    {
        ReadBack r;
        juce::FileInputStream in (f);
        if (! in.openedOk()) { r.error = "cannot open " + f.getFileName(); return r; }
        const auto chunks = detail::chunksOf (in, r.rf64);
        if (chunks.empty()) { r.error = f.getFileName() + " is not a WAV file"; return r; }
        int blockAlign = 0;
        bool haveFmt = false, haveData = false;
        for (auto& c : chunks)
        {
            in.setPosition (c.dataAt);
            if (c.id == "fmt " && c.size >= 16)
            {
                const auto tag = (juce::uint16) in.readShort();
                r.channels = in.readShort();
                r.sampleRate = (double) (juce::uint32) in.readInt();
                in.readInt();
                blockAlign = in.readShort();
                r.bits = in.readShort();
                r.isFloat = tag == 3;
                if (tag == 0xfffe && c.size >= 40)
                {
                    in.readShort();                    // cbSize
                    in.readShort();                    // valid bits
                    r.mask = (juce::uint32) in.readInt();
                    const auto sub = (juce::uint32) in.readInt();
                    r.isFloat = sub == 3;
                }
                haveFmt = true;
            }
            else if (c.id == "bext" && c.size >= 346)
            {
                juce::MemoryBlock b;
                in.readIntoMemoryBlock (b, 346);
                auto text = [&b] (int at, int len)
                {
                    const auto* p = static_cast<const char*> (b.getData()) + at;
                    int n = 0;
                    while (n < len && p[n] != 0) ++n;               // the field ends at its first zero, or fills its width
                    return juce::String::fromUTF8 (p, n);
                };
                r.description = text (0, 256);
                r.originator = text (256, 32);
                r.originatorRef = text (288, 32);
                auto* p = static_cast<const juce::uint8*> (b.getData()) + 338;
                juce::uint64 tr = 0;
                for (int i = 7; i >= 0; --i) tr = (tr << 8) | p[i];
                r.timeReference = (juce::int64) tr;
            }
            else if (c.id == "iXML")
            {
                juce::MemoryBlock b;
                in.readIntoMemoryBlock (b, (ssize_t) c.size);
                r.ixml = b.toString();
            }
            else if (c.id == "data")
            {
                haveData = true;
                if (blockAlign > 0) r.frames = c.size / blockAlign;
            }
        }
        r.tracks = tracksIn (r.ixml);
        r.ok = haveFmt && haveData;
        if (! r.ok) r.error = f.getFileName() + " has no " + (haveFmt ? "audio" : "format");
        return r;
    }

    //==============================================================================
    /** Writes one stem file: `frames` frames pulled a block at a time (pull fills the buffer from a position and says
        whether it could). Returns the error in words, empty when written. */
    inline juce::String write (const juce::File& dest, const Layout& l, const FileInfo& info, juce::int64 frames,
                               std::function<bool (juce::AudioBuffer<float>&, juce::int64, int)> pull,
                               std::function<bool (double)> progress = {})
    {
        const int n = l.channels();
        if (n <= 0) return "the layout has no speakers";
        dest.deleteFile();
        {
            // named channels, so the format chunk is WAVE_FORMAT_EXTENSIBLE; its mask is set afterwards (the writer keeps
            // the channels in the order given). WAV names 18 channel types: a layout beyond that has none.
            juce::AudioChannelSet set;
            if (n <= 18)
                for (int k = 0; k < n; ++k) set.addChannel ((juce::AudioChannelSet::ChannelType) (juce::AudioChannelSet::left + k));
            else
                set = juce::AudioChannelSet::discreteChannels (n);
            const auto now = juce::Time::getCurrentTime();
            std::unordered_map<juce::String, juce::String> meta {
                { juce::WavAudioFormat::bwavDescription, describe (l).substring (0, 256) },
                { juce::WavAudioFormat::bwavOriginator, "Tonkori DAW" },
                { juce::WavAudioFormat::bwavOriginatorRef, ("Tonkori Immersive " + l.id).substring (0, 32) },
                { juce::WavAudioFormat::bwavOriginationDate, now.formatted ("%Y-%m-%d") },
                { juce::WavAudioFormat::bwavOriginationTime, now.formatted ("%H-%M-%S") },
                { juce::WavAudioFormat::bwavTimeReference, juce::String (info.timeReference) },
                { juce::WavAudioFormat::bwavCodingHistory, "A=PCM,F=" + juce::String (juce::roundToInt (info.sampleRate)) + ",W=" + juce::String (info.bits)
                                                           + ",M=" + juce::String (n) + "ch " + l.id + ",T=Tonkori DAW\r\n" } };
            auto options = juce::AudioFormatWriterOptions{}.withSampleRate (info.sampleRate).withChannelLayout (set).withBitsPerSample (info.bits)
                                                           .withMetadataValues (meta);
            if (info.bits == 32) options = options.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            std::unique_ptr<juce::OutputStream> os = dest.createOutputStream();
            if (os == nullptr) return "cannot write " + dest.getFullPathName();
            juce::WavAudioFormat wav;
            auto writer = wav.createWriterFor (os, options);
            if (writer == nullptr) return "cannot write a " + juce::String (n) + "-channel WAV file";
            const int block = 16384;
            juce::AudioBuffer<float> buf (n, block);
            for (juce::int64 pos = 0; pos < frames; pos += block)
            {
                const int num = (int) std::min<juce::int64> (block, frames - pos);
                buf.clear();
                if (! pull (buf, pos, num)) return "the audio could not be read at sample " + juce::String (pos);
                if (! writer->writeFromAudioSampleBuffer (buf, 0, num)) return "the disk refused the audio (is it full?)";
                if (progress && ! progress ((double) (pos + num) / (double) std::max<juce::int64> (1, frames))) return "cancelled";
            }
        }
        if (! setChannelMask (dest, channelMask (l))) return "the format chunk could not be completed";
        const auto doc = ixml (l, info);
        if (! appendChunk (dest, "iXML", juce::MemoryBlock (doc.toRawUTF8(), doc.getNumBytesAsUTF8()))) return "the iXML chunk could not be added";
        return {};
    }

    /** One stem file from a buffer (its channels in the layout's order). */
    inline juce::String writeBuffer (const juce::File& dest, const Layout& l, const FileInfo& info, const juce::AudioBuffer<float>& audio)
    {
        if (audio.getNumChannels() != l.channels()) return juce::String (audio.getNumChannels()) + " channels for a " + juce::String (l.channels()) + "-channel layout";
        return write (dest, l, info, audio.getNumSamples(), [&audio] (juce::AudioBuffer<float>& b, juce::int64 pos, int num)
        {
            for (int c = 0; c < b.getNumChannels(); ++c) b.copyFrom (c, 0, audio, c, (int) pos, num);
            return true;
        });
    }

    //==============================================================================
    struct Options
    {
        juce::StringArray layouts;              // ids, from layouts()
        int bits = 24;                          // 24 or 32 (float)
        double sampleRate = 48000.0;
        te::TimeRange range;
        juce::File folder;
        juce::String baseName;                  // each file: "<baseName> <layout>.wav"

        /** Runs a long step (writing one stem from its render) with a progress window, the work on a thread of its own;
            the work's callback takes 0..1 and returns false to cancel. Empty: the step runs here. */
        std::function<bool (const juce::String&, std::function<bool (std::function<bool (double)>)>)> runJob;

        /** Asked after each render (the engine's own progress window has a Cancel): true stops the export. */
        std::function<bool()> cancelled;
    };

    struct Result
    {
        juce::Array<juce::File> files;
        juce::String error;
    };

    /** The file a layout's stem goes to. */
    inline juce::File fileFor (const Options& o, const juce::String& layoutId)
    {
        return o.folder.getChildFile (juce::File::createLegalFileName (o.baseName + " " + layoutId) + ".wav");
    }

    /** Renders the speaker bus to each chosen layout and writes its stem. Message thread (the renders change the
        session's output layout for their time); the session's output layout and its monitor are put back afterwards,
        and nothing goes into the undo history. */
    inline Result exportStems (te::Edit& edit, const Options& o)
    {
        Result r;
        auto* bus = engine::speakerBus (edit);
        if (bus == nullptr) { r.error = "This session has no Tonkori Immersive speaker bus yet: select a track and choose Track > Tonkori Immersive > Make Object (or a Make Bed item) first."; return r; }
        std::vector<const Layout*> chosen;
        for (auto& id : o.layouts)
        {
            auto* l = layout (id);
            if (l == nullptr) { r.error = id + " is not one of the stem layouts (5.0.2 to 9.1.6)."; return r; }
            chosen.push_back (l);
        }
        if (chosen.empty()) { r.error = "Choose at least one layout."; return r; }
        if (o.range.getLength() <= te::TimeDuration()) { r.error = "The range to export is empty."; return r; }
        if (! o.folder.createDirectory()) { r.error = "Cannot make the folder " + o.folder.getFullPathName(); return r; }

        // what the export changes for its renders, put back afterwards (none of it through the undo history)
        auto sceneTree = scene::get (edit, true, nullptr);
        const auto savedOutput = sceneTree.getChildWithName (outputType).createCopy();
        std::vector<std::pair<te::Plugin::Ptr, bool>> monitors;
        for (auto* p : bus->pluginList)
            if (dynamic_cast<engine::MonitorPlugin*> (p) != nullptr)
            {
                monitors.push_back ({ p, p->isEnabled() });
                p->state.setProperty (te::IDs::enabled, false, nullptr);
            }
        auto restore = [&]
        {
            if (auto now = sceneTree.getChildWithName (outputType); now.isValid()) sceneTree.removeChild (now, nullptr);
            if (savedOutput.isValid()) sceneTree.appendChild (savedOutput.createCopy(), nullptr);
            for (auto& [p, on] : monitors) p->state.setProperty (te::IDs::enabled, on, nullptr);
            edit.restartPlayback();
        };

        FileInfo info;
        info.project = edit.getName();
        info.sampleRate = o.sampleRate;
        info.bits = o.bits == 32 ? 32 : 24;
        const auto& tcRate = tc::rateOf (edit);
        info.timecodeRate = juce::String (tcRate.num) + "/" + juce::String (tcRate.den);
        info.dropFrame = tcRate.drop;
        info.timeReference = std::max<juce::int64> (0, (juce::int64) std::llround ((tc::startSeconds (edit) + o.range.getStart().inSeconds()) * o.sampleRate));

        const auto temp = o.folder.getChildFile (".tonkori-immersive-stem.wav");
        for (size_t i = 0; i < chosen.size(); ++i)
        {
            const auto& l = *chosen[i];
            scene::setOutputLayout (edit, l, nullptr);            // the stem layouts carry no calibration
            te::Renderer::Parameters p (edit);
            p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { bus });
            p.destFile = temp;
            p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
            p.bitDepth = 32;
            p.sampleRateForAudio = o.sampleRate;
            p.blockSizeForAudio = 512;
            p.time = o.range;
            p.usePlugins = true;
            p.useMasterPlugins = false;
            p.canRenderInMono = false;
            p.channelConfig = te::ChannelConfiguration::discreteChannels (l.channels());
            p.ditheringEnabled = false;
            temp.deleteFile();
            const auto rendered = te::Renderer::renderToFile ("Tonkori Immersive stems: rendering " + l.id, p);
            if (o.cancelled && o.cancelled()) { temp.deleteFile(); r.error = "Cancelled."; break; }
            std::unique_ptr<juce::AudioFormatReader> reader (rendered.existsAsFile() ? edit.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (rendered) : nullptr);
            if (reader == nullptr || (int) reader->numChannels != l.channels())
            {
                r.error = "The speaker bus did not render to " + l.id + (reader != nullptr ? " (" + juce::String ((int) reader->numChannels) + " channels came back)" : juce::String()) + ".";
                break;
            }
            info.layoutId = l.id;
            const auto dest = fileFor (o, l.id);
            const auto frames = std::min<juce::int64> (reader->lengthInSamples, (juce::int64) std::llround (o.range.getLength().inSeconds() * o.sampleRate));
            juce::String error;
            auto job = [&] (std::function<bool (double)> progress)
            {
                error = write (dest, l, info, frames, [&reader] (juce::AudioBuffer<float>& b, juce::int64 pos, int num)
                               { return reader->read (&b, 0, num, pos, true, true); }, progress);
                return error.isEmpty();
            };
            if (o.runJob) { if (! o.runJob ("Tonkori Immersive stems: writing " + dest.getFileName(), job) && error.isEmpty()) error = "cancelled"; }
            else job ([] (double) { return true; });
            reader.reset();
            temp.deleteFile();
            if (error.isNotEmpty())
            {
                dest.deleteFile();
                r.error = error == "cancelled" ? juce::String ("Cancelled.") : l.id + ": " + error;
                break;
            }
            r.files.add (dest);
        }
        temp.deleteFile();
        restore();
        return r;
    }
}

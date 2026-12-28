#pragma once

#include <JuceHeader.h>

/*  The field-recorder workflow (Pro Tools Ultimate's, as Avid documents it): picture is cut with a
    mono or stereo guide mix of the location sound; the cut comes back as an AAF or OMF whose clips
    point at that guide. The original recordings (one multichannel Broadcast WAV per take, or one
    file per channel, from a Sound Devices, Zaxcom, Zoom or similar recorder) carry their start
    timecode and their names: scene, take, tape (sound roll), shoot date and each channel's name.

    For each clip of a guide track, Tonkori finds the original recordings that cover the clip's
    source timecode and agree on the chosen metadata (the match criteria), and expands their
    channels onto new tracks, one per channel name (or number), with the clip's position, length,
    fades and gain: the editor's cut rebuilt from every microphone.

    This file reads and writes the metadata (bext and iXML, in RIFF, RF64 and BW64 files), indexes
    a folder of recordings and matches. FieldRecorderExpand.h does the expanding in a session. */

namespace tonkori::rec::field
{
    //==============================================================================
    /** iXML (the field recorders' metadata chunk): the parts the workflow uses. */
    struct Ixml
    {
        juce::String project, scene, take, tape, note;
        bool circled = false;
        juce::int64 samplesSinceMidnight = -1;     // TIMESTAMP_SAMPLES_SINCE_MIDNIGHT
        double rate = 0;                           // TIMESTAMP_SAMPLE_RATE (or FILE_SAMPLE_RATE)
        juce::StringArray trackNames;              // by interleave index (channel 1 first)

        juce::String toXml() const
        {
            juce::XmlElement x ("BWFXML");
            auto add = [&x] (const char* tag, const juce::String& v) { if (v.isNotEmpty()) x.createNewChildElement (tag)->addTextElement (v); };
            add ("IXML_VERSION", "2.10");
            add ("PROJECT", project);
            add ("SCENE", scene);
            add ("TAKE", take);
            add ("TAPE", tape);
            add ("NOTE", note);
            if (circled) add ("CIRCLED", "TRUE");
            if (samplesSinceMidnight >= 0 && rate > 0)
            {
                auto* sp = x.createNewChildElement ("SPEED");
                sp->createNewChildElement ("FILE_SAMPLE_RATE")->addTextElement (juce::String ((juce::int64) std::llround (rate)));
                sp->createNewChildElement ("TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_HI")->addTextElement (juce::String ((juce::int64) ((juce::uint64) samplesSinceMidnight >> 32)));
                sp->createNewChildElement ("TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_LO")->addTextElement (juce::String ((juce::int64) ((juce::uint64) samplesSinceMidnight & 0xffffffffu)));
                sp->createNewChildElement ("TIMESTAMP_SAMPLE_RATE")->addTextElement (juce::String ((juce::int64) std::llround (rate)));
            }
            if (! trackNames.isEmpty())
            {
                auto* tl = x.createNewChildElement ("TRACK_LIST");
                tl->createNewChildElement ("TRACK_COUNT")->addTextElement (juce::String (trackNames.size()));
                for (int i = 0; i < trackNames.size(); ++i)
                {
                    auto* t = tl->createNewChildElement ("TRACK");
                    t->createNewChildElement ("CHANNEL_INDEX")->addTextElement (juce::String (i + 1));
                    t->createNewChildElement ("INTERLEAVE_INDEX")->addTextElement (juce::String (i + 1));
                    t->createNewChildElement ("NAME")->addTextElement (trackNames[i]);
                }
            }
            return x.toString (juce::XmlElement::TextFormat().singleLine());
        }

        static Ixml fromXml (const juce::String& text)
        {
            Ixml m;
            const auto x = juce::XmlDocument::parse (text);
            if (x == nullptr) return m;
            auto get = [] (const juce::XmlElement* e, const char* tag) { auto* c = e != nullptr ? e->getChildByName (tag) : nullptr; return c != nullptr ? c->getAllSubText().trim() : juce::String(); };
            m.project = get (x.get(), "PROJECT");
            m.scene = get (x.get(), "SCENE");
            m.take = get (x.get(), "TAKE");
            m.tape = get (x.get(), "TAPE");
            m.note = get (x.get(), "NOTE");
            m.circled = get (x.get(), "CIRCLED").equalsIgnoreCase ("TRUE");
            if (auto* sp = x->getChildByName ("SPEED"))
            {
                const auto hi = get (sp, "TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_HI"), lo = get (sp, "TIMESTAMP_SAMPLES_SINCE_MIDNIGHT_LO");
                if (lo.isNotEmpty()) m.samplesSinceMidnight = (juce::int64) (((juce::uint64) hi.getLargeIntValue() << 32) | (juce::uint64) lo.getLargeIntValue());
                m.rate = get (sp, "TIMESTAMP_SAMPLE_RATE").getDoubleValue();
                if (m.rate <= 0) m.rate = get (sp, "FILE_SAMPLE_RATE").getDoubleValue();
            }
            if (auto* tl = x->getChildByName ("TRACK_LIST"))
            {
                std::map<int, juce::String> byIndex;
                for (auto* t : tl->getChildWithTagNameIterator ("TRACK"))
                {
                    int idx = get (t, "INTERLEAVE_INDEX").getIntValue();
                    if (idx <= 0) idx = get (t, "CHANNEL_INDEX").getIntValue();
                    if (idx > 0) byIndex[idx] = get (t, "NAME");
                }
                for (auto& [i, n] : byIndex)
                {
                    while (m.trackNames.size() < i - 1) m.trackNames.add ({});
                    m.trackNames.set (i - 1, n);
                }
            }
            return m;
        }
    };

    //==============================================================================
    /** What a recording says about itself. */
    struct Recording
    {
        juce::File file;
        double rate = 0;
        int channels = 0;
        juce::int64 length = 0;                  // samples
        juce::int64 timeReference = -1;          // samples since midnight (bext, else iXML); -1 when it has none
        juce::String scene, take, tape, shootDate, project, description;
        juce::StringArray channelNames;          // one per channel: the recorder's name, else "Channel n"
        juce::uint32 speakerMask = 0;            // the format chunk's speaker positions (WAVE_FORMAT_EXTENSIBLE), 0 when it gives none

        bool hasTimecode() const noexcept        { return timeReference >= 0 && rate > 0; }
        double startSeconds() const noexcept     { return (double) timeReference / rate; }
        double endSeconds() const noexcept       { return (double) (timeReference + length) / rate; }
        juce::String channelName (int c) const   { return c < channelNames.size() && channelNames[c].isNotEmpty() ? channelNames[c] : "Channel " + juce::String (c + 1); }
    };

    namespace detail
    {
        inline juce::uint32 le32 (const uint8_t* p) { return (juce::uint32) p[0] | ((juce::uint32) p[1] << 8) | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[3] << 24); }
        inline juce::uint64 le64 (const uint8_t* p) { return (juce::uint64) le32 (p) | ((juce::uint64) le32 (p + 4) << 32); }

        /** "sSCENE=12A\r\nsTAKE=3\r\nsTAPE=R04\r\nsTRK1=Boom" (the bext description many recorders write). */
        inline juce::String fromDescription (const juce::String& desc, const juce::String& key)
        {
            for (auto line : juce::StringArray::fromLines (desc.replace ("\r", "\n")))
            {
                line = line.trim();
                if (line.startsWithIgnoreCase ("s" + key + "=")) return line.fromFirstOccurrenceOf ("=", false, false).trim();
                if (line.startsWithIgnoreCase (key + "=")) return line.fromFirstOccurrenceOf ("=", false, false).trim();
            }
            return {};
        }

        inline juce::String fixed (const uint8_t* p, int n)
        {
            int len = 0;
            while (len < n && p[len] != 0) ++len;
            return juce::String::fromUTF8 ((const char*) p, len).trim();
        }
    }

    /** Reads a WAV / BWF / RF64 / BW64 file's header, bext and iXML. False if it is not such a file. */
    inline bool read (const juce::File& f, Recording& r)
    {
        juce::FileInputStream in (f);
        if (in.failedToOpen()) return false;
        uint8_t h[12];
        if (in.read (h, 12) != 12) return false;
        const juce::String riff ((const char*) h, 4), wave ((const char*) h + 8, 4);
        const bool rf64 = riff == "RF64" || riff == "BW64";
        if ((riff != "RIFF" && ! rf64) || wave != "WAVE") return false;
        r = {};
        r.file = f;
        juce::uint64 dataSize64 = 0;
        juce::String ixml;
        int bitsPerSample = 0, blockAlign = 0;
        juce::uint64 dataBytes = 0;
        while (! in.isExhausted())
        {
            uint8_t c[8];
            if (in.read (c, 8) != 8) break;
            const juce::String id ((const char*) c, 4);
            juce::uint64 size = detail::le32 (c + 4);
            const auto start = in.getPosition();
            if (id == "ds64")
            {
                uint8_t d[28];
                if (in.read (d, 28) == 28) dataSize64 = detail::le64 (d + 8);
            }
            else if (id == "fmt ")
            {
                uint8_t d[16];
                if (in.read (d, 16) == 16)
                {
                    r.channels = d[2] | (d[3] << 8);
                    r.rate = (double) detail::le32 (d + 4);
                    blockAlign = d[12] | (d[13] << 8);
                    bitsPerSample = d[14] | (d[15] << 8);
                    uint8_t e[24];
                    if ((d[0] | (d[1] << 8)) == 0xfffe && size >= 40 && in.read (e, 24) == 24) r.speakerMask = detail::le32 (e + 4);
                }
            }
            else if (id == "data")
            {
                dataBytes = (size == 0xffffffffu && dataSize64 > 0) ? dataSize64 : size;
                size = dataBytes;
            }
            else if (id == "bext" && size >= 346)
            {
                juce::HeapBlock<uint8_t> d ((size_t) 346);
                if (in.read (d.get(), 346) == 346)
                {
                    r.description = detail::fixed (d.get(), 256);
                    r.shootDate = detail::fixed (d.get() + 320, 10);
                    r.timeReference = (juce::int64) detail::le64 (d.get() + 338);
                }
            }
            else if (id == "iXML" && size < 4'000'000)
            {
                juce::MemoryBlock mb;
                in.readIntoMemoryBlock (mb, (ssize_t) size);
                ixml = mb.toString();
            }
            if (! in.setPosition (start + (juce::int64) size + (juce::int64) (size & 1))) break;
        }
        if (r.channels <= 0 || r.rate <= 0) return false;
        if (blockAlign <= 0) blockAlign = r.channels * juce::jmax (1, bitsPerSample / 8);
        r.length = (juce::int64) (dataBytes / (juce::uint64) blockAlign);

        // iXML first (it is the richer), then what the bext description says
        const auto x = Ixml::fromXml (ixml);
        r.project = x.project;
        r.scene = x.scene.isNotEmpty() ? x.scene : detail::fromDescription (r.description, "SCENE");
        r.take = x.take.isNotEmpty() ? x.take : detail::fromDescription (r.description, "TAKE");
        r.tape = x.tape.isNotEmpty() ? x.tape : detail::fromDescription (r.description, "TAPE");
        if (r.timeReference < 0 && x.samplesSinceMidnight >= 0)
            r.timeReference = x.rate > 0 && std::abs (x.rate - r.rate) > 0.5 ? (juce::int64) std::llround ((double) x.samplesSinceMidnight * r.rate / x.rate)
                                                                         : x.samplesSinceMidnight;
        for (int ch = 0; ch < r.channels; ++ch)
        {
            auto name = ch < x.trackNames.size() ? x.trackNames[ch] : juce::String();
            if (name.isEmpty()) name = detail::fromDescription (r.description, "TRK" + juce::String (ch + 1));
            r.channelNames.add (name);
        }
        return true;
    }

    /** Adds (or replaces) the iXML chunk of a WAV written elsewhere; fixes the RIFF (or RF64) size. */
    inline bool appendIxml (const juce::File& f, const juce::String& xml)
    {
        juce::MemoryBlock body;
        {
            juce::FileInputStream in (f);
            if (in.failedToOpen()) return false;
            in.readIntoMemoryBlock (body);
        }
        if (body.getSize() < 12) return false;
        auto* b = static_cast<uint8_t*> (body.getData());
        const juce::String riff ((const char*) b, 4);
        const bool rf64 = riff == "RF64" || riff == "BW64";
        if (riff != "RIFF" && ! rf64) return false;

        // drop an existing iXML chunk (the last chunk in files Tonkori writes)
        size_t pos = 12, ds64At = 0;
        juce::MemoryBlock out;
        out.append (b, 12);
        juce::uint64 dataSize64 = 0;
        while (pos + 8 <= body.getSize())
        {
            const juce::String id ((const char*) b + pos, 4);
            juce::uint64 size = detail::le32 (b + pos + 4);
            if (id == "ds64") { ds64At = out.getSize(); if (pos + 8 + 16 <= body.getSize()) dataSize64 = detail::le64 (b + pos + 8 + 8); }
            if (id == "data" && size == 0xffffffffu && dataSize64 > 0) size = dataSize64;
            const size_t whole = (size_t) std::min<juce::uint64> (8 + size + (size & 1), (juce::uint64) (body.getSize() - pos));
            if (id != "iXML") out.append (b + pos, whole);
            pos += whole;
        }
        juce::MemoryBlock text (xml.toRawUTF8(), xml.getNumBytesAsUTF8());
        const auto n = (juce::uint32) text.getSize();
        uint8_t hdr[8] = { 'i', 'X', 'M', 'L', (uint8_t) n, (uint8_t) (n >> 8), (uint8_t) (n >> 16), (uint8_t) (n >> 24) };
        out.append (hdr, 8);
        out.append (text.getData(), text.getSize());
        if (n & 1) { const uint8_t zero = 0; out.append (&zero, 1); }

        auto* o = static_cast<uint8_t*> (out.getData());
        const juce::uint64 riffSize = out.getSize() - 8;
        if (rf64 && ds64At > 0)
        {
            for (int i = 0; i < 8; ++i) o[ds64At + 8 + i] = (uint8_t) (riffSize >> (8 * i));
        }
        else
        {
            if (riffSize > 0xffffffffu) return false;
            for (int i = 0; i < 4; ++i) o[4 + i] = (uint8_t) (riffSize >> (8 * i));
        }
        const auto temp = f.getSiblingFile (f.getFileName() + ".ixml-tmp");
        if (! temp.replaceWithData (out.getData(), out.getSize())) { temp.deleteFile(); return false; }
        return temp.moveFileTo (f);
    }

    //==============================================================================
    /** What decides that a recording is a clip's original. Timecode is always checked: the
        recording must cover the clip's source span. */
    struct Criteria
    {
        bool shootDate = false, tape = true, scene = false, take = false, fileName = false;

        juce::String describe() const
        {
            juce::StringArray s { "timecode" };
            if (shootDate) s.add ("shoot date");
            if (tape) s.add ("tape (sound roll)");
            if (scene) s.add ("scene");
            if (take) s.add ("take");
            if (fileName) s.add ("file name");
            return s.joinIntoString (", ");
        }

        int toBits() const      { return (shootDate ? 1 : 0) | (tape ? 2 : 0) | (scene ? 4 : 0) | (take ? 8 : 0) | (fileName ? 16 : 0); }
        static Criteria fromBits (int b) { Criteria c; c.shootDate = b & 1; c.tape = b & 2; c.scene = b & 4; c.take = b & 8; c.fileName = b & 16; return c; }
    };

    /** A clip of the guide track, in its source's timecode. */
    struct GuideSpan
    {
        Recording guide;                 // the guide clip's own file (its timecode and names)
        double sourceStart = 0;          // seconds since midnight where the clip starts in its source
        double length = 0;               // seconds
    };

    /** Does this recording hold the guide span, and agree on the chosen criteria? Fields the guide
        does not carry are not held against a recording. */
    inline bool matches (const Recording& r, const GuideSpan& g, const Criteria& c, juce::String* why = nullptr)
    {
        auto no = [why] (const juce::String& w) { if (why != nullptr) *why = w; return false; };
        if (r.file == g.guide.file) return no ("the guide itself");
        if (! r.hasTimecode()) return no ("no timecode");
        const double tol = 1.0 / juce::jmax (1.0, r.rate);
        if (r.startSeconds() > g.sourceStart + tol || r.endSeconds() < g.sourceStart + g.length - tol) return no ("timecode does not cover the clip");
        auto same = [] (const juce::String& a, const juce::String& b) { return a.isEmpty() || a.trim().equalsIgnoreCase (b.trim()); };
        if (c.shootDate && ! same (g.guide.shootDate, r.shootDate)) return no ("another shoot date");
        if (c.tape && ! same (g.guide.tape, r.tape)) return no ("another tape");
        if (c.scene && ! same (g.guide.scene, r.scene)) return no ("another scene");
        if (c.take && ! same (g.guide.take, r.take)) return no ("another take");
        if (c.fileName)
        {
            // recorders name a take's files after it ("T012.WAV", "T012_Mix.WAV", "T012_1.WAV")
            const auto a = r.file.getFileNameWithoutExtension(), b = g.guide.file.getFileNameWithoutExtension();
            if (! a.startsWithIgnoreCase (b) && ! b.startsWithIgnoreCase (a)) return no ("another file name");
        }
        return true;
    }

    //==============================================================================
    /** The recordings in a folder (and its subfolders), read once and kept until the folder changes. */
    class Index
    {
    public:
        const std::vector<Recording>& scan (const juce::File& folder)
        {
            if (folder != scanned || ! upToDate())
            {
                items.clear();
                scanned = folder;
                stamps.clear();
                for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*.wav;*.WAV;*.bwf;*.BWF", juce::File::findFiles))
                {
                    Recording r;
                    if (read (e.getFile(), r)) items.push_back (r);
                    stamps[e.getFile().getFullPathName()] = e.getModificationTime().toMilliseconds();
                }
            }
            return items;
        }

        std::vector<Recording> find (const GuideSpan& g, const Criteria& c) const
        {
            std::vector<Recording> v;
            for (auto& r : items) if (matches (r, g, c)) v.push_back (r);
            // the longest first (a poly file before a split part of it), then by name
            std::sort (v.begin(), v.end(), [] (const Recording& a, const Recording& b)
                       { return a.channels != b.channels ? a.channels > b.channels : a.file.getFileName() < b.file.getFileName(); });
            return v;
        }

    private:
        juce::File scanned;
        std::vector<Recording> items;
        std::map<juce::String, juce::int64> stamps;

        bool upToDate() const
        {
            int n = 0;
            for (const auto& e : juce::RangedDirectoryIterator (scanned, true, "*.wav;*.WAV;*.bwf;*.BWF", juce::File::findFiles))
            {
                auto it = stamps.find (e.getFile().getFullPathName());
                if (it == stamps.end() || it->second != e.getModificationTime().toMilliseconds()) return false;
                ++n;
            }
            return n == (int) stamps.size();
        }
    };
}

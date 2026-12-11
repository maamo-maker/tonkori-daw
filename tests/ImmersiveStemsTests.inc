// Lane D, Build 55's last row: Tonkori Immersive stems (group 80). Included by EngineSelfTest.cpp. Written before the code.
//
// File > Export > Tonkori Immersive Stems writes the speaker bus, rendered to each chosen layout from 5.0.2 to 9.1.6, as
// one discrete multichannel Broadcast Wave file per layout. The file names each channel's speaker twice: in its iXML
// TRACK_LIST (CHANNEL_INDEX, INTERLEAVE_INDEX, NAME, FUNCTION, in channel order) and in its bext description.
//
//   1. The twelve layouts: 5.0.2, 5.1.2, 5.0.4, 5.1.4, 7.0.2, 7.1.2, 7.0.4, 7.1.4, 9.0.4, 9.1.4, 9.0.6, 9.1.6. Where a preset
//      exists it is that preset; an x.0.y layout is its x.1.y without LFE1.
//   2. Every layout's order reads back as written: a file whose channel k carries a signal of its own is read back with
//      the speakers named in the same order, at the same indices, each channel's audio where it was put; the BWF
//      description, originator and time reference too; a WAVE_FORMAT_EXTENSIBLE speaker mask where the speakers have
//      one in the file's order (5.x.y), none otherwise.
//   3. In 32-bit float the samples are the samples, bit for bit.
//   4. The iXML chunk is added to an RF64 file too (files past 4 GB): its 64-bit size is corrected and the audio still reads.
//   5. Through the session: a 7.1.4 bed and an object on the speaker bus, exported to 7.1.4 and 5.1.4: the 7.1.4 stem is
//      the bus bit for bit; the 5.1.4 stem is the scene rendered to 5.1.4 (the bed by EAR's direct-speakers matrix); the
//      monitor's calibration (a speaker's trim, a solo) is not in the stems; afterwards the session's layout, its monitor
//      and its undo history are as they were.

#include "../src/immersive/Stems.h"

namespace immersivestemstest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace st = tonkori::immersive::stems;

    /** Channel k's own signal: a level and a tone no other channel has. */
    inline float signalOf (int channel, int i, double rate)
    {
        return 0.02f * (float) (channel + 1) + 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (110.0 + 37.0 * channel) * i / rate);
    }

    inline juce::AudioBuffer<float> numbered (int channels, int samples, double rate)
    {
        juce::AudioBuffer<float> b (channels, samples);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i) b.setSample (c, i, signalOf (c, i, rate));
        return b;
    }

    inline juce::AudioBuffer<float> readAudio (const juce::File& f)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        return b;
    }

    /** What reading the file back says that differs from what was written (empty: nothing). */
    inline juce::String compare (const st::ReadBack& rb, const im::Layout& l, const st::FileInfo& info, const juce::AudioBuffer<float>& audio,
                                 const juce::AudioBuffer<float>& written, float tolerance)
    {
        if (! rb.ok) return "not read: " + rb.error;
        const int n = l.channels();
        if (rb.channels != n || audio.getNumChannels() != n) return juce::String (rb.channels) + " channels in the format, " + juce::String (audio.getNumChannels()) + " read";
        if ((int) rb.tracks.size() != n) return juce::String ((int) rb.tracks.size()) + " tracks in the iXML";
        for (int k = 0; k < n; ++k)
        {
            const auto& t = rb.tracks[(size_t) k];
            const auto& sp = l.speakers[(size_t) k];
            if (t.channelIndex != k + 1 || t.interleaveIndex != k + 1) return "track " + juce::String (k + 1) + " at index " + juce::String (t.channelIndex);
            if (t.name != st::speakerName (sp)) return "channel " + juce::String (k + 1) + " named " + t.name + ", not " + st::speakerName (sp);
            if (t.function != st::speakerFunction (sp)) return "channel " + juce::String (k + 1) + " function " + t.function + ", not " + st::speakerFunction (sp);
            if (! rb.description.contains (sp.label)) return "the description lacks " + sp.label;
        }
        if (! rb.description.contains (l.id)) return "the description lacks the layout";
        if (rb.originator != "Tonkori DAW") return "originator " + rb.originator;
        if (rb.timeReference != info.timeReference) return "time reference " + juce::String (rb.timeReference);
        if (rb.mask != st::channelMask (l)) return "speaker mask " + juce::String::toHexString ((int) rb.mask);
        if (audio.getNumSamples() != written.getNumSamples()) return juce::String (audio.getNumSamples()) + " samples read of " + juce::String (written.getNumSamples());
        for (int k = 0; k < n; ++k)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                if (std::abs (audio.getSample (k, i) - written.getSample (k, i)) > tolerance)
                    return "channel " + juce::String (k + 1) + " does not hold its own signal (sample " + juce::String (i) + ")";
        return {};
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        const double rate = 48000.0;
        const auto folder = dir.getChildFile ("immersive-stems");
        folder.deleteRecursively();
        folder.createDirectory();

        // 1. the layouts
        {
            const juce::StringArray want { "5.0.2", "5.1.2", "5.0.4", "5.1.4", "7.0.2", "7.1.2", "7.0.4", "7.1.4", "9.0.4", "9.1.4", "9.0.6", "9.1.6" };
            juce::StringArray got;
            juce::String problem;
            for (auto& l : st::layouts())
            {
                got.add (l.id);
                const auto withLfe = l.id.replace (".0.", ".1.");
                const bool hasLfe = l.indexOf ("LFE1") >= 0;
                if (l.id.contains (".0.") && hasLfe) problem << l.id << " has an LFE; ";
                if (l.id.contains (".1.") && ! hasLfe) problem << l.id << " has no LFE; ";
                if (im::isPreset (l.id) && l != im::preset (l.id)) problem << l.id << " differs from the preset; ";
                if (l.id.contains (".0."))
                    if (auto* full = st::layout (withLfe))
                    {
                        auto expected = *full;
                        expected.speakers.erase (expected.speakers.begin() + full->indexOf ("LFE1"));
                        if (expected.speakers != l.speakers) problem << l.id << " is not " << withLfe << " without LFE1; ";
                    }
                const auto parts = juce::StringArray::fromTokens (l.id, ".", {});
                if (l.channels() != parts[0].getIntValue() + parts[1].getIntValue() + parts[2].getIntValue()) problem << l.id << " has " << l.channels() << " channels; ";
                juce::StringArray names;
                for (auto& sp : l.speakers) names.add (st::speakerName (sp));
                auto unique = names;
                unique.removeDuplicates (false);
                if (unique.size() != names.size() || names.contains ({})) problem << l.id << " names a speaker twice or not at all; ";
            }
            check (got == want && problem.isEmpty(), "Immersive stems: twelve layouts from 5.0.2 to 9.1.6 (" + got.joinIntoString (", ")
                                                     + "), the presets' own where they exist, x.0.y as x.1.y without LFE1, every speaker named once"
                                                     + (problem.isEmpty() ? juce::String() : " (" + problem + ")"));
        }

        // 2. every layout's order reads back as written (24-bit)
        {
            juce::StringArray bad;
            int masked = 0;
            for (auto& l : st::layouts())
            {
                st::FileInfo info;
                info.project = "Stems test";
                info.layoutId = l.id;
                info.sampleRate = rate;
                info.bits = 24;
                info.timeReference = (juce::int64) (3600.0 * rate) + 4800;           // 01:00:00:00 and 0.1 s
                const auto written = numbered (l.channels(), 4800, rate);
                const auto f = folder.getChildFile ("order " + l.id + ".wav");
                const auto error = st::writeBuffer (f, l, info, written);
                const auto rb = st::read (f);
                if (rb.mask != 0) ++masked;
                const auto why = error.isNotEmpty() ? "not written: " + error : compare (rb, l, info, readAudio (f), written, 2.0f / 8388608.0f);
                if (why.isNotEmpty()) bad.add (l.id + ": " + why);
            }
            check (bad.isEmpty() && masked == 4,
                   "Immersive stems: every layout's file reads back as written: each channel's speaker named in the iXML TRACK_LIST at its index, in the "
                   "BWF description, its audio in its own channel, the time reference kept; a speaker mask on the four 5.x.y layouts ("
                   + juce::String (masked) + ")" + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString ("; ") + ")"));
        }

        // 3. 32-bit float: bit for bit
        {
            const auto& l = *st::layout ("9.1.6");
            st::FileInfo info;
            info.layoutId = l.id;
            info.sampleRate = rate;
            info.bits = 32;
            const auto written = numbered (l.channels(), 4800, rate);
            const auto f = folder.getChildFile ("float 9.1.6.wav");
            const auto error = st::writeBuffer (f, l, info, written);
            const auto rb = st::read (f);
            const auto why = error.isNotEmpty() ? error : compare (rb, l, info, readAudio (f), written, 0.0f);
            check (why.isEmpty() && rb.isFloat && rb.bits == 32, "Immersive stems: in 32-bit float, 16 channels read back bit for bit" + (why.isEmpty() ? juce::String() : " (" + why + ")"));
        }

        // 4. an RF64 file (as files past 4 GB are written): the iXML chunk is added and the 64-bit RIFF size corrected
        {
            const auto f = folder.getChildFile ("rf64.wav");
            const auto written = numbered (2, 480, rate);
            bool made = false;
            {
                // a small RF64 file, written by hand: RF64, ds64, fmt (16-bit PCM), data
                f.deleteFile();
                juce::FileOutputStream o (f);
                if (o.openedOk())
                {
                    const juce::int64 dataBytes = 480 * 2 * 2;
                    const juce::int64 riffSize = 4 + (8 + 28) + (8 + 16) + (8 + dataBytes);
                    o.write ("RF64", 4); o.writeInt (-1); o.write ("WAVE", 4);
                    o.write ("ds64", 4); o.writeInt (28); o.writeInt64 (riffSize); o.writeInt64 (dataBytes); o.writeInt64 (480); o.writeInt (0);
                    o.write ("fmt ", 4); o.writeInt (16); o.writeShort (1); o.writeShort (2); o.writeInt (48000); o.writeInt (48000 * 4); o.writeShort (4); o.writeShort (16);
                    o.write ("data", 4); o.writeInt (-1);
                    for (int i = 0; i < 480; ++i)
                        for (int c = 0; c < 2; ++c) o.writeShort ((short) juce::roundToInt (written.getSample (c, i) * 32767.0f));
                    made = true;
                }
            }
            const juce::String doc = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<BWFXML><IXML_VERSION>2.10</IXML_VERSION></BWFXML>";
            const bool added = made && st::appendChunk (f, "iXML", juce::MemoryBlock (doc.toRawUTF8(), doc.getNumBytesAsUTF8()));
            const auto rb = st::read (f);
            juce::int64 ds64Riff = 0;
            {
                juce::FileInputStream in (f);
                in.setPosition (20);
                ds64Riff = in.readInt64();
            }
            // (the audio is counted from the ds64 sizes, as an RF64 reader does: JUCE's own reader only meets RF64 files
            // past 4 GB, and turns away a data chunk marked -1 with less than 4 GB after it)
            struct { int getNumChannels() const { return ch; } int getNumSamples() const { return n; } int ch, n; } audio { rb.channels, (int) rb.frames };
            check (added && rb.ok && rb.rf64 && rb.ixml.contains ("IXML_VERSION") && ds64Riff == f.getSize() - 8 && audio.getNumChannels() == 2 && audio.getNumSamples() == 480,
                   "Immersive stems: on an RF64 file (past 4 GB) the iXML chunk is added, the 64-bit size corrected ("
                   + juce::String (ds64Riff) + " of " + juce::String (f.getSize() - 8) + "), and its audio is still found ("
                   + juce::String (audio.getNumChannels()) + " channels, " + juce::String (audio.getNumSamples()) + " samples"
                   + (added ? juce::String() : ", not added") + (rb.ok ? juce::String() : ", not read: " + rb.error) + (rb.rf64 ? juce::String() : ", not RF64")
                   + (rb.ixml.contains ("IXML_VERSION") ? juce::String() : ", no iXML") + ")");
        }

        // 5. through the session
        {
            const auto bedAudio = numbered (12, (int) rate * 2, rate);
            const auto bedFile = folder.getChildFile ("bed 7.1.4.wav");
            {
                bedFile.deleteFile();
                juce::WavAudioFormat w;
                if (auto os = bedFile.createOutputStream())
                    if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, 12, 32, {}, 0)); wr != nullptr)
                    { os.release(); wr->writeFromAudioSampleBuffer (bedAudio, 0, bedAudio.getNumSamples()); }
            }
            auto e = te::createEmptyEdit (engine, folder.getChildFile ("Stems.tracktionedit"));
            tonkori::EngineProfile::applyToEdit (*e);
            auto layout = im::preset ("7.1.4");
            layout.speakers[1].trimDb = -6.0f;                         // the room's calibration: not for the stems
            im::scene::setOutputLayout (*e, layout, nullptr);
            e->ensureNumberOfAudioTracks (1);
            te::EditFileOperations (*e).save (true, true, false);
            auto* t = te::getAudioTracks (*e)[0];
            t->insertWaveClip ("bed", bedFile, { { {}, te::TimePosition::fromSeconds (2.0) }, {} }, false);
            ie::makeBed (*e, *t, "7.1.4", nullptr);
            auto* bus = ie::speakerBus (*e);
            auto* monitor = bus != nullptr ? ie::rendererOn<ie::MonitorPlugin> (*bus) : nullptr;
            if (monitor != nullptr) monitor->setSolo ({ 2 });           // the centre soloed while listening: not for the stems either
            auto& um = e->getUndoManager();
            um.clearUndoHistory();
            const auto layoutBefore = im::scene::outputLayout (*e);
            const auto soloBefore = monitor != nullptr ? monitor->soloMask.get() : juce::String();

            st::Options o;
            o.layouts = { "7.1.4", "5.1.4" };
            o.bits = 32;
            o.sampleRate = rate;
            o.range = { te::TimePosition(), te::TimePosition::fromSeconds (2.0) };
            o.folder = folder.getChildFile ("export");
            o.baseName = "Stems";
            const auto result = st::exportStems (*e, o);
            const auto f714 = o.folder.getChildFile ("Stems 7.1.4.wav"), f514 = o.folder.getChildFile ("Stems 5.1.4.wav");
            const auto a714 = readAudio (f714), a514 = readAudio (f514);
            const auto r714 = st::read (f714), r514 = st::read (f514);

            bool same = a714.getNumChannels() == 12 && a714.getNumSamples() >= bedAudio.getNumSamples();
            for (int c = 0; same && c < 12; ++c)
                for (int i = 0; i < bedAudio.getNumSamples(); ++i)
                    if (a714.getSample (c, i) != bedAudio.getSample (c, i)) { same = false; break; }
            check (result.error.isEmpty() && result.files.size() == 2 && same && (int) r714.tracks.size() == 12 && r714.tracks[1].name == "R",
                   "Immersive stems: exported through the session, the 7.1.4 stem is the speaker bus bit for bit, 12 channels named, without the monitor's trim and solo"
                   + (result.error.isEmpty() ? juce::String() : " (" + result.error + ")"));

            const im::render::DirectSpeakersMatrix m (im::preset ("7.1.4"), im::preset ("5.1.4"));
            double worst = a514.getNumChannels() == 10 ? 0.0 : 1.0;
            for (int c = 0; c < std::min (10, a514.getNumChannels()); ++c)
                for (int i = 0; i < std::min (a514.getNumSamples(), bedAudio.getNumSamples()); ++i)
                {
                    double want = 0;
                    for (int r = 0; r < 12; ++r) want += m.gain (r, c) * bedAudio.getSample (r, i);
                    worst = std::max (worst, std::abs (want - a514.getSample (c, i)));
                }
            check (worst < 1e-6 && (int) r514.tracks.size() == 10 && r514.tracks[9].name == "Rtr",
                   "Immersive stems: the 5.1.4 stem is the scene rendered to 5.1.4 (the 7.1.4 bed by EAR's direct-speakers matrix, worst " + juce::String (worst, 9)
                   + "), its 10 channels named");

            const auto soloAfter = monitor != nullptr ? monitor->soloMask.get() : juce::String();
            check (im::scene::outputLayout (*e) == layoutBefore && soloAfter == soloBefore && ! um.canUndo(),
                   "Immersive stems: afterwards the session's output layout (with its calibration), the monitor's solo and the undo history are as they were");

            st::Options none = o;
            none.layouts = { "6.6.6" };
            const auto refused = st::exportStems (*e, none);
            check (refused.error.isNotEmpty() && refused.files.isEmpty(), "Immersive stems: a layout outside 5.0.2 to 9.1.6 is refused in words (" + refused.error + ")");
        }
    }
}

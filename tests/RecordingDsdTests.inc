/*  Recording and DSD (lane B): groups
      [90] multiple simultaneous recorders: two recorders in one pass to two drives, the same start and length,
           Broadcast WAV and iXML; a slow drive and a full drive stop only their own recorder; DSD from DoP and from PCM
      [91] DSD record and export: the writers, the modulator at DSD64 / 128 / 256, an untouched DSD file exported again
           bit for bit (DSF and DSDIFF), an edited one keeping its own bits between the edits, 48 kHz-family DSD
      [92] the field-recorder workflow: bext and iXML read and written, matching by timecode and metadata, a guide
           track's clips expanded to a track per channel, sample-exact, one undo step

    Most of it needs only JUCE (it also runs outside the app); the parts marked TONKORI_RECDSD_ENGINE need the engine. */

#include "dsd/DsdCore.h"
#include "dsd/DsdWriter.h"
#include "dsd/DsdExport.h"
#include "rec/Recorders.h"
#include "rec/FieldRecorder.h"
#if TONKORI_RECDSD_ENGINE
 #include "dsd/DsdSession.h"
 #include "rec/FieldRecorderExpand.h"
#endif
#include <sys/stat.h>

namespace recdsdtest
{
    namespace dsd = tonkori::dsd;
    namespace rc = tonkori::rec;
    namespace fr = tonkori::rec::field;
    using Bytes = std::vector<std::vector<uint8_t>>;

    //==============================================================================
    // helpers

    /** A sine per channel (frequency and level given), modulated from 352.8 kHz PCM. */
    inline Bytes sineDsd (int multiple, double seconds, const std::vector<std::pair<double, double>>& tones)
    {
        Bytes out;
        const int n = (int) std::lround (352800.0 * seconds);
        std::vector<float> x ((size_t) n);
        for (auto [f, a] : tones)
        {
            for (int i = 0; i < n; ++i) x[(size_t) i] = (float) (a * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / 352800.0));
            dsd::PcmToDsd enc (352800.0, dsd::rateForMultiple (multiple));
            std::vector<uint8_t> b;
            enc.push (x.data(), n, b);
            enc.finish (b);
            out.push_back (std::move (b));
        }
        return out;
    }

    inline bool writeDsdFile (const juce::File& f, dsd::Writer::Container c, const Bytes& ch, double rate, uint64_t exactBits = 0)
    {
        dsd::Writer w;
        juce::String err;
        if (! w.open (f, c, (int) ch.size(), rate, err)) return false;
        std::vector<const uint8_t*> p;
        for (auto& v : ch) p.push_back (v.data());
        // in uneven pieces, as a recorder hands them over
        int done = 0, piece = 1000;
        const int total = (int) ch[0].size();
        while (done < total)
        {
            const int n = juce::jmin (piece, total - done);
            std::vector<const uint8_t*> q;
            for (auto* x : p) q.push_back (x + done);
            if (! w.write (q.data(), n)) return false;
            done += n;
            piece = piece == 1000 ? 4999 : 1000;
        }
        return w.close (exactBits);
    }

    inline Bytes readDsdFile (const juce::File& f, dsd::StreamInfo* info = nullptr)
    {
        dsd::Reader r;
        juce::String err;
        Bytes all;
        if (! r.open (f, err)) return all;
        if (info != nullptr) *info = r.getInfo();
        all.assign ((size_t) r.getInfo().numChannels, {});
        Bytes part;
        while (r.read (part, 65536) > 0)
            for (size_t c = 0; c < all.size(); ++c) all[c].insert (all[c].end(), part[c].begin(), part[c].end());
        return all;
    }

    inline juce::String sha (const juce::File& f)       { return juce::SHA256 (f).toHexString(); }

    inline juce::AudioBuffer<float> readWav (const juce::File& f, double& rate)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        rate = r->sampleRate;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        return b;
    }

    inline bool writeWav32 (const juce::File& f, const juce::AudioBuffer<float>& b, double rate, std::unordered_map<juce::String, juce::String> meta = {})
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        juce::WavAudioFormat wav;
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (32)
                                              .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint).withMetadataValues (meta));
        return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    struct Fit { double levelDb = 0, timeUs = 0, snrDb = 0; };

    /** Least-squares sine fit at a known frequency over the middle of x, with the residual's RMS below 20 kHz. */
    inline Fit fitTone (const float* x, int n, double rate, double freq, double amp)
    {
        const int skip = (int) (rate * 0.02);
        double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0;
        for (int i = skip; i < n - skip; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * freq * i / rate, s = std::sin (w), c = std::cos (w);
            ss += s * s; sc += s * c; cc += c * c; xs += x[i] * s; xc += x[i] * c;
        }
        const double det = ss * cc - sc * sc, a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
        Fit f;
        const double got = std::sqrt (a * a + b * b);
        f.levelDb = juce::Decibels::gainToDecibels (got / amp);
        f.timeUs = std::atan2 (b, a) / (2.0 * juce::MathConstants<double>::pi * freq) * 1.0e6;
        // residual through a 20 kHz windowed-sinc low-pass (Blackman, 1023 taps), every 4th sample
        const int taps = 1023, half = taps / 2;
        const double fc = 20000.0 / rate;
        std::vector<double> h ((size_t) taps);
        double sum = 0;
        for (int k = 0; k < taps; ++k)
        {
            const double t = k - half;
            const double s = t == 0 ? 2 * fc : std::sin (2 * juce::MathConstants<double>::pi * fc * t) / (juce::MathConstants<double>::pi * t);
            h[(size_t) k] = s * (0.42 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * k / (taps - 1)) + 0.08 * std::cos (4 * juce::MathConstants<double>::pi * k / (taps - 1)));
            sum += h[(size_t) k];
        }
        double acc = 0;
        int count = 0;
        for (int i = skip + half; i < n - skip - half && count < 20000; i += 4, ++count)
        {
            double y = 0;
            for (int k = 0; k < taps; ++k)
            {
                const int j = i - half + k;
                const double w = 2.0 * juce::MathConstants<double>::pi * freq * j / rate;
                y += h[(size_t) k] / sum * (x[j] - (a * std::sin (w) + b * std::cos (w)));
            }
            acc += y * y;
        }
        f.snrDb = juce::Decibels::gainToDecibels ((got / std::sqrt (2.0)) / std::sqrt (acc / juce::jmax (1, count)));
        return f;
    }

    /** Decodes a DSD file and fits a tone on one channel. */
    inline Fit decodeAndFit (const juce::File& dsdFile, const juce::File& scratch, int channel, double freq, double amp)
    {
        auto r = dsd::convertToDxd (dsdFile, scratch);
        if (! r.ok) return { 999, 999, -999 };
        double rate = 0;
        auto b = readWav (scratch, rate);
        if (channel >= b.getNumChannels()) return { 999, 999, -999 };
        return fitTone (b.getReadPointer (channel), b.getNumSamples(), rate, freq, amp);
    }

    /** A folder on a second volume (a 64 MB disk image the test attaches), so "separate drives" is meant literally.
        Falls back to a folder beside the others where disk images cannot be made (outside macOS). */
    struct SecondVolume
    {
        juce::File folder, mount, image;
        bool separate = false;

        explicit SecondVolume (const juce::File& dir)
        {
           #if JUCE_MAC
            image = dir.getChildFile ("second-drive.dmg");
            mount = dir.getChildFile ("second-drive");
            juce::ChildProcess make, attach;
            if (make.start (juce::StringArray { "hdiutil", "create", "-size", "64m", "-fs", "HFS+", "-volname", "TonkoriRec2", "-ov", image.getFullPathName() })
                && make.waitForProcessToFinish (60000) && make.getExitCode() == 0
                && mount.createDirectory()
                && attach.start (juce::StringArray { "hdiutil", "attach", "-nobrowse", "-mountpoint", mount.getFullPathName(), image.getFullPathName() })
                && attach.waitForProcessToFinish (60000) && attach.getExitCode() == 0)
            {
                folder = mount.getChildFile ("Recorder B");
                separate = true;
                return;
            }
           #endif
            folder = dir.getChildFile ("second-drive-folder");
        }

        ~SecondVolume()
        {
           #if JUCE_MAC
            if (separate)
            {
                juce::ChildProcess detach;
                if (detach.start (juce::StringArray { "hdiutil", "detach", "-force", mount.getFullPathName() })) detach.waitForProcessToFinish (60000);
            }
           #endif
        }
    };

    inline bool onDifferentVolumes (const juce::File& a, const juce::File& b)
    {
        struct stat sa {}, sb {};
        return stat (a.getFullPathName().toRawUTF8(), &sa) == 0 && stat (b.getFullPathName().toRawUTF8(), &sb) == 0 && sa.st_dev != sb.st_dev;
    }

    /** A deterministic test input: channel c, device sample k, exact in 24 bits. */
    inline float inputSample (int c, juce::int64 k)
    {
        const auto h = (juce::uint32) ((k * 2654435761u) ^ (juce::uint32) (c * 40503u + 17u));
        const int v = (int) (h % 14000000u) - 7000000;          // within +-0.84 of full scale, a whole 24-bit step
        return (float) v / 8388608.0f;
    }

    //==============================================================================
    inline void recorderTests (const juce::File& dir)
    {
        // what a recorder is, and how it is stored
        {
            const auto in = rc::Spec::parseInputs ("1-4, 7;9 ,9");
            check (in == juce::Array<int> { 0, 1, 2, 3, 6, 8 }, "Recorders: inputs typed as \"1-4, 7;9 ,9\" are 1, 2, 3, 4, 7 and 9");
            rc::Spec a;
            a.name = "Main"; a.folder = dir.getChildFile ("A"); a.inputs = rc::Spec::parseInputs ("1-4"); a.format = rc::Format::wav32; a.filePerInput = false;
            rc::Spec b;
            b.name = "DSD"; b.folder = dir.getChildFile ("B"); b.inputs = rc::Spec::parseInputs ("3-8"); b.format = rc::Format::dff; b.dsdMultiple = 4; b.dsdFrom = rc::DsdFrom::dop; b.followsRecord = false;
            const auto back = rc::Spec::listFromXml (rc::Spec::listToXml ({ a, b }));
            check (back.size() == 2 && back[0].name == "Main" && back[0].inputs == a.inputs && ! back[0].filePerInput && back[0].folder == a.folder
                   && back[1].format == rc::Format::dff && back[1].dsdMultiple == 4 && back[1].dsdFrom == rc::DsdFrom::dop && ! back[1].followsRecord && back[1].id == b.id,
                   "Recorders: the list is saved and read back as it was (name, inputs, folder, format, DSD rate and source, follows Record)");
            check (a.check (48000.0, 8).isEmpty(), "Recorders: a WAV recorder on inputs 1-4 can record with 8 inputs open");
            check (a.check (48000.0, 2).contains ("input 4 is not open"), "Recorders: a recorder on an input that is not open says which: " + a.check (48000.0, 2));
            check (b.check (48000.0, 8).contains ("705.6 kHz"), "Recorders: DSD256 over DoP asks for the interface at 705.6 kHz: " + b.check (48000.0, 8));
            rc::Spec c = b; c.format = rc::Format::dsf; c.dsdFrom = rc::DsdFrom::pcm; c.filePerInput = false; c.inputs = rc::Spec::parseInputs ("1-8");
            check (c.check (176400.0, 8).contains ("at most 6"), "Recorders: an 8-channel DSF is refused (DSF holds 6): " + c.check (176400.0, 8));
            c.inputs = rc::Spec::parseInputs ("1-2");
            check (c.check (48000.0, 8).contains ("44.1"), "Recorders: DSD from PCM at 48 kHz asks for the 44.1 kHz family: " + c.check (48000.0, 8));
            check (c.check (176400.0, 8).isEmpty(), "Recorders: DSD256 from PCM at 176.4 kHz can record");
        }

        // two recorders, one pass, two drives
        {
            SecondVolume second (dir);
            const double rate = 48000.0;
            const int numIn = 8, block = 512;
            rc::Spec a;
            a.name = "Main"; a.folder = dir.getChildFile ("Recorder A"); a.inputs = rc::Spec::parseInputs ("1-4"); a.format = rc::Format::wav32; a.filePerInput = false;
            rc::Spec b;
            b.name = "Backup"; b.folder = second.folder; b.inputs = rc::Spec::parseInputs ("3-6"); b.format = rc::Format::wav24; b.filePerInput = true;

            rc::Bank bank;
            juce::AudioBuffer<float> in (numIn, block);
            juce::int64 k = 0;
            auto pushBlocks = [&] (int blocks)
            {
                for (int i = 0; i < blocks; ++i)
                {
                    for (int c = 0; c < numIn; ++c)
                        for (int s = 0; s < block; ++s) in.setSample (c, s, inputSample (c, k + s));
                    bank.process (in.getArrayOfReadPointers(), numIn, block);
                    k += block;
                }
            };
            pushBlocks (10);                                       // the interface runs before Record
            const juce::int64 timeRef = (juce::int64) (10 * 3600) * 48000;   // 10:00:00:00
            const auto started = bank.start ({ a, b }, rate, numIn, "Lane B", timeRef, "Pass 1");
            check (started.recorders == 2 && started.problems.isEmpty(), "Recorders: two recorders start together" + (started.problems.isEmpty() ? juce::String() : ": " + started.problems.joinIntoString ("; ")));
            pushBlocks (200);
            const auto takes = bank.stop();
            pushBlocks (5);                                        // after Stop nothing more is written
            check (takes.size() == 2, "Recorders: the pass gives a take for each recorder");
            if (takes.size() == 2)
            {
                const auto& ta = takes[0];
                const auto& tb = takes[1];
                check (ta.startSample == 10 * block && tb.startSample == ta.startSample && ta.numSamples == 200 * block && tb.numSamples == ta.numSamples,
                       "Recorders: both start on the same sample (" + juce::String (ta.startSample) + ", " + juce::String (tb.startSample) + ") and have the same length ("
                       + juce::String (ta.numSamples) + ", " + juce::String (tb.numSamples) + ")");
                check (ta.overruns == 0 && tb.overruns == 0, "Recorders: nothing dropped");
                check (ta.files.size() == 1 && tb.files.size() == 4, "Recorders: one 4-channel file for Main, a file per input for Backup ("
                       + juce::String (ta.files.size()) + ", " + juce::String (tb.files.size()) + ")");
                if (second.separate)
                    check (onDifferentVolumes (ta.files[0], tb.files[0]), "Recorders: Main and Backup wrote to two different drives (a disk image attached for Backup)");
                else
                    std::cout << "        (no second drive could be attached here: Backup recorded to a second folder)" << std::endl;

                double r = 0;
                bool exactA = false, closeB = true;
                if (ta.files.size() == 1)
                {
                    auto wa = readWav (ta.files[0], r);
                    exactA = wa.getNumChannels() == 4 && wa.getNumSamples() == 200 * block && r == rate;
                    for (int c = 0; exactA && c < 4; ++c)
                        for (int s = 0; exactA && s < wa.getNumSamples(); ++s)
                            exactA = wa.getSample (c, s) == inputSample (c, 10 * block + s);
                }
                for (int f = 0; f < tb.files.size(); ++f)
                {
                    auto wb = readWav (tb.files[f], r);
                    closeB = closeB && wb.getNumChannels() == 1 && wb.getNumSamples() == 200 * block;
                    for (int s = 0; closeB && s < wb.getNumSamples(); ++s)
                        closeB = std::abs (wb.getSample (0, s) - inputSample (2 + f, 10 * block + s)) <= 1.0f / 8388607.0f;
                }
                check (exactA, "Recorders: Main's 32-bit float file holds inputs 1-4 exactly, sample for sample");
                check (closeB && tb.files.size() == 4, "Recorders: Backup's 24-bit files hold inputs 3-6 to the last bit");

                fr::Recording ra, rb;
                check (ta.files.size() == 1 && fr::read (ta.files[0], ra) && ra.timeReference == timeRef && ra.channelNames.joinIntoString (",") == "In 1,In 2,In 3,In 4"
                       && ra.tape == "Main" && ra.project == "Lane B",
                       "Recorders: Main's file carries the session timecode (bext), the session, the recorder and each input's name (iXML)");
                check (tb.files.size() == 4 && fr::read (tb.files[3], rb) && rb.timeReference == timeRef && rb.channelNames.joinIntoString (",") == "In 6",
                       "Recorders: each of Backup's files carries the timecode and its own input's name");
            }
        }

        // a slow drive holds back no other recorder; a full drive stops only its own
        {
            const double rate = 48000.0;
            const int numIn = 2, block = 512;
            rc::Spec fast, slow, full;
            fast.name = "Fast"; slow.name = "Slow"; full.name = "Full";
            for (auto* s : { &fast, &slow, &full }) { s->inputs = rc::Spec::parseInputs ("1-2"); s->format = rc::Format::wav32; s->filePerInput = false; s->folder = dir.getChildFile ("Recorder " + s->name); }
            rc::Bank bank;
            bank.testHooks["Slow"] = { 40, 0 };                                  // 40 ms a write: it falls behind and drops
            bank.testHooks["Full"] = { 0, (juce::int64) 4'000'000'000'000'000 };  // its drive is "full" at the first check
            const auto st = bank.start ({ fast, slow, full }, rate, numIn, {}, 0, "Pass 2");
            check (st.recorders == 3, "Recorders: three recorders start");
            juce::AudioBuffer<float> in (numIn, block);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            juce::int64 k = 0;
            for (int i = 0; i < 2600; ++i)        // about ten times real time, for a little over 2.5 seconds
            {
                for (int c = 0; c < numIn; ++c) for (int s = 0; s < block; ++s) in.setSample (c, s, inputSample (c, k + s));
                bank.process (in.getArrayOfReadPointers(), numIn, block);
                k += block;
                const double due = (i + 1) * 1.0;
                while (juce::Time::getMillisecondCounterHiRes() - t0 < due) juce::Thread::sleep (0);
            }
            const auto problems = bank.problems();
            const auto takes = bank.stop();
            if (takes.size() == 3)
            {
                check (takes[0].overruns == 0 && takes[0].numSamples == 2600 * block && takes[0].problem.isEmpty(),
                       "Recorders: the fast drive's recorder lost nothing while another drive was slow and another full ("
                       + juce::String (takes[0].numSamples) + " of " + juce::String (2600 * block) + " samples)");
                check (takes[1].overruns > 0, "Recorders: the slow drive's recorder reports the blocks it could not keep (" + juce::String (takes[1].overruns) + ")");
                check (takes[2].problem.contains ("nearly full") && takes[2].numSamples < takes[0].numSamples,
                       "Recorders: the full drive's recorder stopped and says why: " + takes[2].problem);
                check (problems.size() == 1 && problems[0].startsWith ("Full"), "Recorders: while recording, only the full drive's recorder is listed as stopped");
            }
            else
                check (false, "Recorders: three takes from three recorders");
        }

        // DSD from a DSD converter (DoP): the converter's own bits on disk
        {
            const double rate = dsd::dop::carrierRate (1);         // 176.4 kHz carries DSD64
            const int numIn = 2, block = 441;
            const auto bits = sineDsd (1, 0.5, { { 1000.0, 0.5 }, { 3000.0, 0.25 } });
            const int frames = (int) bits[0].size() / 2;
            rc::Spec s;
            s.name = "DoP"; s.folder = dir.getChildFile ("Recorder DoP"); s.inputs = rc::Spec::parseInputs ("1-2"); s.format = rc::Format::dsf; s.dsdFrom = rc::DsdFrom::dop; s.filePerInput = false;
            rc::Bank bank;
            const auto st = bank.start ({ s }, rate, numIn, {}, 0, "Pass 3");
            check (st.recorders == 1, "DoP: a DSF recorder starts at 176.4 kHz" + (st.problems.isEmpty() ? juce::String() : ": " + st.problems.joinIntoString ("; ")));
            juce::AudioBuffer<float> in (numIn, block);
            for (int f0 = 0; f0 < frames; f0 += block)
            {
                const int n = juce::jmin (block, frames - f0);
                for (int c = 0; c < numIn; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const int fr = f0 + i;
                        in.setSample (c, i, dsd::dop::encode ((fr & 1) ? dsd::dop::markerB : dsd::dop::markerA, bits[(size_t) c][(size_t) (2 * fr)], bits[(size_t) c][(size_t) (2 * fr + 1)]));
                    }
                bank.process (in.getArrayOfReadPointers(), numIn, n);
            }
            const auto takes = bank.stop();
            if (takes.size() == 1 && takes[0].files.size() == 1)
            {
                dsd::StreamInfo info;
                const auto got = readDsdFile (takes[0].files[0], &info);
                check (got == bits && info.sampleRate == 2822400.0 && takes[0].dopBadFrames == 0,
                       "DoP: the DSF holds the converter's DSD64 bits exactly (" + juce::String ((int) got.size()) + " channels, " + juce::String (got.empty() ? 0 : (int) got[0].size()) + " bytes each)");
            }
            else
                check (false, "DoP: one take, one file");

            // PCM where DoP was expected: counted, and DSD silence written in its place
            dsd::dop::Decoder d;
            std::vector<float> pcm (1000, 0.25f);
            std::vector<uint8_t> out (2000);
            d.process (pcm.data(), (int) pcm.size(), out.data());
            check (d.badFrames == 1000 && ! d.looksLikeDop() && std::all_of (out.begin(), out.end(), [] (uint8_t b) { return b == dsd::silenceByte; }),
                   "DoP: PCM on a DoP input is noticed (every frame counted) and recorded as DSD silence");
        }

        // DSD from PCM inputs, modulated as it records
        {
            const double rate = 176400.0;
            const int numIn = 3, block = 512, total = (int) (rate * 1.0);
            rc::Spec s;
            s.name = "PCM to DSD"; s.folder = dir.getChildFile ("Recorder PCM DSD"); s.inputs = rc::Spec::parseInputs ("1-3"); s.format = rc::Format::dff;
            s.dsdMultiple = 2; s.dsdFrom = rc::DsdFrom::pcm; s.filePerInput = false;     // three channels: modulated on several threads
            rc::Bank bank;
            const auto st = bank.start ({ s }, rate, numIn, {}, 0, "Pass 4");
            check (st.recorders == 1, "PCM to DSD: a DSDIFF DSD128 recorder starts at 176.4 kHz");
            juce::AudioBuffer<float> in (numIn, block);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < total; k += block)
            {
                const int n = juce::jmin (block, total - k);
                for (int c = 0; c < numIn; ++c)
                    for (int i = 0; i < n; ++i) in.setSample (c, i, (float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 997.0 * (k + i) / rate)));
                bank.process (in.getArrayOfReadPointers(), numIn, n);
                juce::Thread::sleep (0);
            }
            const auto takes = bank.stop();
            const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            if (takes.size() == 1 && takes[0].files.size() == 1)
            {
                dsd::StreamInfo info;
                const auto got = readDsdFile (takes[0].files[0], &info);
                check (info.sampleRate == 5644800.0 && got.size() == 3 && got[0].size() == (size_t) total * 4 && got[1] == got[0] && got[2] == got[0],
                       "PCM to DSD: DSD128 at 5.6448 MHz, 32 DSD samples for every PCM sample, the same input giving the same bits on each of 3 channels ("
                       + juce::String (got.empty() ? 0 : (int) got[0].size()) + " bytes)");
                const auto f = decodeAndFit (takes[0].files[0], dir.getChildFile ("pcm-dsd-check.wav"), 0, 997.0, 0.5);
                std::cout << "        PCM to DSD128 recorded: level " << juce::String (f.levelDb, 3) << " dB, timing " << juce::String (f.timeUs, 3)
                          << " us, in-band SNR " << juce::String (f.snrDb, 1) << " dB (1 s of audio taken in " << juce::String (secs, 2) << " s)" << std::endl;
                check (std::abs (f.levelDb) < 0.05 && std::abs (f.timeUs) < 1.0 && f.snrDb > 90.0, "PCM to DSD: the recording decodes to the input (level within 0.05 dB, time within 1 us, SNR above 90 dB)");
            }
            else
                check (false, "PCM to DSD: one take, one file");

            // how fast one channel modulates, at each rate (the Recorders window's capacity)
            for (int m : { 1, 2, 4 })
            {
                dsd::PcmToDsd enc (rate, dsd::rateForMultiple (m));
                std::vector<float> x (17640);
                for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.3 * std::sin (0.03 * (double) i));
                std::vector<uint8_t> o;
                const auto a = juce::Time::getMillisecondCounterHiRes();
                for (int r = 0; r < 10; ++r) enc.push (x.data(), (int) x.size(), o);
                const double ms = juce::Time::getMillisecondCounterHiRes() - a;
                std::cout << "        one channel of 176.4 kHz PCM to DSD" << (64 * m) << ": " << juce::String (1000.0 / juce::jmax (0.001, ms), 1) << "x real time" << std::endl;
            }
        }
    }

    //==============================================================================
    inline void dsdWriterTests (const juce::File& dir)
    {
        // the writers: bits written are the bits read back, any channel count, any length, uneven pieces
        for (auto container : { dsd::Writer::Container::dsf, dsd::Writer::Container::dff })
            for (int channels : { 1, 2, 6 })
                for (int multiple : { 1, 2, 4 })
                {
                    Bytes b ((size_t) channels);
                    juce::Random rng (channels * 100 + multiple);
                    for (auto& v : b) { v.resize (12345); for (auto& x : v) x = (uint8_t) rng.nextInt (256); }
                    const auto f = dir.getChildFile ("writer" + dsd::Writer::extensionFor (container));
                    dsd::StreamInfo info;
                    const bool ok = writeDsdFile (f, container, b, dsd::rateForMultiple (multiple)) && readDsdFile (f, &info) == b
                                    && info.numChannels == channels && info.sampleRate == dsd::rateForMultiple (multiple) && info.samplesPerChannel == 12345u * 8;
                    if (! ok || (channels == 2 && multiple == 1))
                        check (ok, juce::String ("DSD writer: ") + (container == dsd::Writer::Container::dsf ? "DSF" : "DSDIFF") + ", " + juce::String (channels)
                                   + " ch, DSD" + juce::String (64 * multiple) + ": the bits read back are the bits written (and the header says so)");
                }
        check (! dsd::Writer::canCarry (dsd::Writer::Container::dsf, 8) && dsd::Writer::canCarry (dsd::Writer::Container::dff, 32), "DSD writer: DSF up to 6 channels, DSDIFF any number");
        {
            // a stream that does not end on a byte keeps its exact length in the header
            Bytes b (1, std::vector<uint8_t> (100, 0x69));
            const auto f = dir.getChildFile ("exact.dsf");
            dsd::StreamInfo info;
            check (writeDsdFile (f, dsd::Writer::Container::dsf, b, 2822400.0, 795) && (readDsdFile (f, &info), info.samplesPerChannel == 795),
                   "DSD writer: a DSF of 795 one-bit samples says 795");
        }
    }

    inline void dsdModulatorTests (const juce::File& dir)
    {
        // the modulator, through the decoder that imports DSD: level, time and noise at each rate
        for (int m : { 1, 2, 4 })
        {
            const auto bits = sineDsd (m, 0.6, { { 997.0, 0.5 } });
            const auto f = dir.getChildFile ("mod" + juce::String (64 * m) + ".dsf");
            writeDsdFile (f, dsd::Writer::Container::dsf, bits, dsd::rateForMultiple (m));
            const auto fit = decodeAndFit (f, dir.getChildFile ("mod-check.wav"), 0, 997.0, 0.5);
            std::cout << "        DSD" << (64 * m) << " from 352.8 kHz: level " << juce::String (fit.levelDb, 4) << " dB, timing " << juce::String (fit.timeUs, 3)
                      << " us, SNR (0-20 kHz) " << juce::String (fit.snrDb, 1) << " dB" << std::endl;
            check (std::abs (fit.levelDb) < 0.02 && std::abs (fit.timeUs) < 0.5 && fit.snrDb > 95.0,
                   "DSD modulator, DSD" + juce::String (64 * m) + ": a -6 dBFS tone comes back at its level (0.02 dB), on time (0.5 us), SNR above 95 dB");
        }
        for (double amp : { 0.8, 0.95 })
        {
            dsd::PcmToDsd enc (352800.0, 2822400.0);
            std::vector<float> x (352800);
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 997.0 * (double) i / 352800.0));
            std::vector<uint8_t> o;
            enc.push (x.data(), (int) x.size(), o);
            enc.finish (o);
            if (amp < 0.9)
                check (enc.modulator().runawayCount() == 0 && enc.modulator().limitedSamples() > 0,
                       "DSD modulator: a sine peaking at 0.8 is held at 0.75 and stays stable (" + juce::String (enc.modulator().limitedSamples()) + " samples held)");
            else
                check (enc.modulator().runawayCount() == 0, "DSD modulator: a sine peaking at 0.95 (held at 0.75) never makes the loop run away");
        }
        {
            // 48 kHz-family DSD (3.072 MHz) decodes at 384 kHz (it used to be divided by a non-integer)
            const int n = 3072000 / 2;
            std::vector<uint8_t> bytes ((size_t) n / 8);
            double i1 = 0, i2 = 0, y = 0;
            for (int k = 0; k < n; ++k)
            {
                const double x = 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * k / 3072000.0);
                i1 += x - y; i2 += i1 - 2.0 * y; y = i2 >= 0 ? 1.0 : -1.0;
                if (y > 0) bytes[(size_t) (k / 8)] |= (uint8_t) (0x80 >> (k % 8));
            }
            const auto f = dir.getChildFile ("dsd48k.dff");
            writeDsdFile (f, dsd::Writer::Container::dff, { bytes }, 3072000.0);
            const auto out = dir.getChildFile ("dsd48k.wav");
            const auto r = dsd::convertToDxd (f, out);
            double rate = 0;
            auto b = readWav (out, rate);
            const auto fit = r.ok && b.getNumSamples() > 0 ? fitTone (b.getReadPointer (0), b.getNumSamples(), rate, 1000.0, 0.5) : Fit { 999, 999, 0 };
            check (r.ok && rate == 384000.0 && b.getNumSamples() == n / 8 && std::abs (fit.levelDb) < 0.05 && std::abs (fit.timeUs) < 1.0,
                   "DSD import: 48 kHz-family DSD64 (3.072 MHz) decodes to 384 kHz, at its level and on time (" + juce::String (rate) + " Hz, "
                   + juce::String (fit.levelDb, 3) + " dB, " + juce::String (fit.timeUs, 3) + " us)");
        }
    }

    inline void dsdExportTests (const juce::File& dir)
    {
        // an untouched DSD file exported again: the same file, byte for byte
        for (auto container : { dsd::Writer::Container::dsf, dsd::Writer::Container::dff })
            for (int m : { 1, 2, 4 })
            {
                const auto ext = dsd::Writer::extensionFor (container);
                const auto name = juce::String ("DSD") + juce::String (64 * m) + " " + (container == dsd::Writer::Container::dsf ? "DSF" : "DSDIFF");
                const auto src = dir.getChildFile ("source" + juce::String (m) + ext);
                writeDsdFile (src, container, sineDsd (m, m == 4 ? 0.25 : 0.5, { { 1000.0, 0.4 }, { 2000.0, 0.3 } }), dsd::rateForMultiple (m));
                const auto dxd = dir.getChildFile ("source" + juce::String (m) + ".wav");
                const auto conv = dsd::convertToDxd (src, dxd);
                const auto out = dir.getChildFile ("export" + juce::String (m) + ext);
                dsd::NativeSource n { src, dxd, 0, 0, conv.outputSamples };
                dsd::ExportOptions o;
                o.container = container;
                o.multiple = m;
                const auto r = dsd::exportFromDxd (dxd, { n }, out, o);
                check (r.ok && r.modulatedSamples == 0 && sha (out) == sha (src),
                       "DSD export, " + name + ": an untouched file comes back with the same SHA-256 (" + sha (out).substring (0, 12) + "...)" + (r.ok ? juce::String() : ": " + r.error));
            }

        // an edited DSD programme: its own bits between the edits, the edit modulated
        {
            const auto src = dir.getChildFile ("edited-source.dsf");
            writeDsdFile (src, dsd::Writer::Container::dsf, sineDsd (1, 1.0, { { 1000.0, 0.4 }, { 1000.0, 0.4 } }), 2822400.0);
            const auto dxd = dir.getChildFile ("edited-source.wav");
            dsd::convertToDxd (src, dxd);
            double rate = 0;
            auto mix = readWav (dxd, rate);
            const int a = 141120, b = 211680;                      // 0.4 s to 0.6 s turned down 6.02 dB (a fade's worth of change)
            for (int c = 0; c < mix.getNumChannels(); ++c) mix.applyGain (c, a, b - a, 0.5f);
            const auto mixFile = dir.getChildFile ("edited-mix.wav");
            writeWav32 (mixFile, mix, 352800.0);
            const auto out = dir.getChildFile ("edited-export.dsf");
            dsd::ExportOptions o;
            const auto r = dsd::exportFromDxd (mixFile, { { src, dxd, 0, 0, mix.getNumSamples() } }, out, o);
            const auto expectModulated = (juce::int64) ((b / 2048 + 1) * 2048 - (a / 2048) * 2048);
            check (r.ok && r.modulatedSamples == expectModulated && r.nativeSamples == mix.getNumSamples() - expectModulated,
                   "DSD export, edited: only the blocks around the change are modulated (" + juce::String (r.modulatedSamples) + " of " + juce::String (mix.getNumSamples())
                   + " DXD samples), the rest are the original bits: " + r.describe());
            const auto srcBits = readDsdFile (src), outBits = readDsdFile (out);
            const size_t na = (size_t) (a / 2048) * 2048, nb = (size_t) (b / 2048 + 1) * 2048;
            bool sameOutside = outBits.size() == 2 && outBits[0].size() == srcBits[0].size();
            for (size_t c = 0; sameOutside && c < 2; ++c)
                sameOutside = std::equal (outBits[c].begin(), outBits[c].begin() + (std::ptrdiff_t) na, srcBits[c].begin())
                              && std::equal (outBits[c].begin() + (std::ptrdiff_t) nb, outBits[c].end(), srcBits[c].begin() + (std::ptrdiff_t) nb);
            check (sameOutside, "DSD export, edited: before and after the edit the DSD bits are the source's own");
            auto decoded = dir.getChildFile ("edited-decoded.wav");
            dsd::convertToDxd (out, decoded);
            auto d = readWav (decoded, rate);
            const auto fit = fitTone (d.getReadPointer (0) + 150000, 50000, 352800.0, 1000.0, 0.2);
            check (std::abs (fit.levelDb) < 0.05 && fit.snrDb > 90.0, "DSD export, edited: the changed part decodes at its new level (" + juce::String (fit.levelDb, 3)
                   + " dB from -6.02 dB) with SNR " + juce::String (fit.snrDb, 1) + " dB");
        }

        // what cannot be copied is modulated: another rate, a mix not at DXD
        {
            const auto src = dir.getChildFile ("source1.dsf"), dxd = dir.getChildFile ("source1.wav");
            dsd::ExportOptions o;
            o.multiple = 2;
            const auto r = dsd::exportFromDxd (dxd, { { src, dxd, 0, 0, 176400 } }, dir.getChildFile ("to128.dsf"), o);
            check (r.ok && r.nativeSamples == 0 && r.modulatedSamples > 0, "DSD export: a DSD64 source exported as DSD128 is modulated, not copied");
            juce::AudioBuffer<float> b (2, 48000);
            b.clear();
            const auto wrongRate = dir.getChildFile ("48k.wav");
            writeWav32 (wrongRate, b, 48000.0);
            const auto bad = dsd::exportFromDxd (wrongRate, {}, dir.getChildFile ("bad.dsf"), dsd::ExportOptions {});
            check (! bad.ok && bad.error.contains ("352.8") && ! dir.getChildFile ("bad.dsf").exists(), "DSD export: a mix not at 352.8 kHz is refused, and no file is left");
        }
    }

    //==============================================================================
    /** A field recording: 4 channels at 48 kHz from 10:00:00:00, one minute; channel c is a tone of its own. */
    inline juce::File makeFieldRecording (const juce::File& f, const juce::String& tape, const juce::String& scene, const juce::String& take, juce::int64 timeRef, double seconds)
    {
        const int n = (int) (48000 * seconds);
        juce::AudioBuffer<float> b (4, n);
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < n; ++i) b.setSample (c, i, (float) (0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * (300.0 + 200.0 * c) * (double) (timeRef + i) / 48000.0)) + inputSample (c, i) * 0.01f);
        writeWav32 (f, b, 48000.0, { { juce::WavAudioFormat::bwavTimeReference, juce::String (timeRef) }, { juce::WavAudioFormat::bwavOriginationDate, "2026-12-01" },
                                     { juce::WavAudioFormat::bwavDescription, "sTAPE=" + tape } });
        fr::Ixml x;
        x.project = "Lane B"; x.scene = scene; x.take = take; x.tape = tape; x.samplesSinceMidnight = timeRef; x.rate = 48000;
        x.trackNames = { "Boom", "Lav 1", "Lav 2", "Mix" };
        fr::appendIxml (f, x.toXml());
        return f;
    }

    inline void fieldTests (const juce::File& dir)
    {
        const juce::int64 ten = (juce::int64) 36000 * 48000;      // 10:00:00:00 at 48 kHz
        auto folder = dir.getChildFile ("Field Recordings");
        folder.createDirectory();
        const auto p = makeFieldRecording (folder.getChildFile ("T012.WAV"), "R04", "12A", "3", ten, 60.0);
        makeFieldRecording (folder.getChildFile ("T012_otherroll.WAV"), "R05", "12A", "3", ten, 60.0);
        makeFieldRecording (folder.getChildFile ("T020.WAV"), "R04", "14", "1", ten + 48000 * 120, 30.0);

        fr::Recording r;
        check (fr::read (p, r) && r.channels == 4 && r.rate == 48000 && r.length == 48000 * 60 && r.timeReference == ten && r.scene == "12A" && r.take == "3"
               && r.tape == "R04" && r.shootDate == "2026-12-01" && r.channelNames.joinIntoString (",") == "Boom,Lav 1,Lav 2,Mix",
               "Field recorder: a poly WAV's timecode (bext), shoot date, scene, take, tape and channel names (iXML) are read");
        {
            // a recorder that writes only the bext description
            juce::AudioBuffer<float> b (2, 4800);
            b.clear();
            const auto f = dir.getChildFile ("desc-only.wav");
            writeWav32 (f, b, 48000.0, { { juce::WavAudioFormat::bwavDescription, "sSCENE=7\r\nsTAKE=2\r\nsTAPE=R9\r\nsTRK1=Boom\r\nsTRK2=Lav" },
                                         { juce::WavAudioFormat::bwavTimeReference, "12345" } });
            fr::Recording d;
            check (fr::read (f, d) && d.scene == "7" && d.take == "2" && d.tape == "R9" && d.timeReference == 12345 && d.channelName (0) == "Boom" && d.channelName (1) == "Lav",
                   "Field recorder: a recorder's bext description (sSCENE=, sTAKE=, sTAPE=, sTRKn=) is read as well");
            fr::Ixml x;
            x.scene = "8";
            fr::appendIxml (f, x.toXml());
            x.scene = "9";
            fr::appendIxml (f, x.toXml());
            juce::MemoryBlock mb;
            f.loadFileAsData (mb);
            const auto* bytes = static_cast<const uint8_t*> (mb.getData());
            auto le32 = [bytes] (size_t at) { return (juce::uint32) bytes[at] | ((juce::uint32) bytes[at + 1] << 8) | ((juce::uint32) bytes[at + 2] << 16) | ((juce::uint32) bytes[at + 3] << 24); };
            int chunks = 0;
            for (size_t at = 12; at + 8 <= mb.getSize();)
            {
                const auto size = le32 (at + 4);
                if (std::memcmp (bytes + at, "iXML", 4) == 0) ++chunks;
                at += 8 + size + (size & 1);
            }
            const auto riffSize = (juce::int64) le32 (4);
            fr::Recording d2;
            check (chunks == 1 && riffSize == (juce::int64) mb.getSize() - 8 && fr::read (f, d2) && d2.scene == "9" && d2.length == 4800,
                   "Field recorder: writing iXML again replaces it (one chunk), the RIFF size stays right and the audio is untouched");
        }

        // matching: timecode, then the criteria
        fr::Index index;
        fr::GuideSpan g;
        fr::read (p, g.guide);
        g.guide.file = dir.getChildFile ("guide.wav");      // the guide is another file
        g.sourceStart = (double) ten / 48000.0 + 5.0;       // 10:00:05:00 for 40 s
        g.length = 40.0;
        index.scan (folder);
        fr::Criteria c;
        c.tape = true;
        auto found = index.find (g, c);
        check (found.size() == 1 && found[0].file.getFileName() == "T012.WAV", "Field recorder: by timecode and tape, the guide's 40 s match one recording (T012, roll R04)");
        c.tape = false;
        found = index.find (g, c);
        check (found.size() == 2, "Field recorder: by timecode only, the other roll at the same timecode matches too (" + juce::String ((int) found.size()) + ")");
        c.scene = true;
        g.guide.scene = "14";
        check (index.find (g, c).empty(), "Field recorder: with scene as a criterion, a recording of another scene does not match");
        g.guide.scene = "12A";
        g.sourceStart = (double) ten / 48000.0 + 50.0;      // runs past T012's end
        check (index.find (g, fr::Criteria {}).empty(), "Field recorder: a recording that does not cover the whole clip does not match");
        juce::String why;
        fr::Recording self = g.guide;
        check (! fr::matches (self, g, fr::Criteria {}, &why) && why.isNotEmpty(), "Field recorder: the guide never matches itself");
    }

   #if TONKORI_RECDSD_ENGINE
    //==============================================================================
    inline juce::AudioBuffer<float> render (te::Engine& engine, te::Edit& edit, const juce::File& out, double rate, te::TimeRange range, juce::Array<te::Track*> tracks = {})
    {
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (tracks.isEmpty() ? te::getAllTracks (edit) : tracks);
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = range;
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        p.ditheringEnabled = false;
        auto f = te::Renderer::renderToFile ("lane B", p);
        double r = 0;
        return readWav (f, r);
    }

    inline void dsdEngineTests (te::Engine& engine, const juce::File& dir)
    {
        // a DSD64 file imported (as DXD, the clip remembering its DSD), rendered through the engine and exported again.
        // The file is written by the self-test's own DSF writer (group 6), not Tonkori's, as a file from elsewhere would be.
        const auto src = dir.getChildFile ("Session DSD64.dsf");
        const auto srcBits = sineDsd (1, 1.0, { { 1000.0, 0.4 }, { 2500.0, 0.3 } });
        writeDsf (src, srcBits, 2822400.0, (uint64_t) srcBits[0].size() * 8);
        const auto dxd = dir.getChildFile ("Session DSD64 (DXD).wav");
        const auto conv = dsd::convertToDxd (src, dxd);
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("dsd-session.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* track = te::getAudioTracks (*edit).getFirst();
        const auto len = te::TimeDuration::fromSeconds ((double) conv.outputSamples / 352800.0);
        auto clip = track->insertWaveClip ("dsd", dxd, { { 0_tp, te::TimePosition() + len }, {} }, false);
        clip->state.setProperty (dsd::dsdSourceProperty(), src.getFullPathName(), nullptr);

        auto exportRange = [&] (te::TimeRange range, const juce::String& name, int multiple = 1)
        {
            const auto mixFile = dir.getChildFile (name + ".mix.wav");
            render (engine, *edit, mixFile, 352800.0, range);
            dsd::ExportOptions o;
            o.multiple = multiple;
            const auto out = dir.getChildFile (name + ".dsf");
            return std::make_pair (dsd::exportFromDxd (mixFile, dsd::nativeSourcesIn (*edit, range), out, o), out);
        };

        auto [r1, f1] = exportRange ({ 0_tp, te::TimePosition() + len }, "dsd-roundtrip");
        check (r1.ok && r1.modulatedSamples == 0 && sha (f1) == sha (src),
               "DSD round trip through the engine: a DSD64 file imported, played at DXD and exported comes back with the same SHA-256 (" + r1.describe() + ")");

        clip->setStart (te::TimePosition::fromSeconds (0.25), false, true);
        auto [r2, f2] = exportRange ({ te::TimePosition::fromSeconds (0.25), te::TimePosition::fromSeconds (0.25) + len }, "dsd-moved");
        check (r2.ok && sha (f2) == sha (src), "DSD round trip: the clip moved to 0.25 s and the range with it: the same SHA-256");

        clip->setGainDB (-1.0f);
        auto [r3, f3] = exportRange ({ te::TimePosition::fromSeconds (0.25), te::TimePosition::fromSeconds (0.25) + len }, "dsd-gain");
        const auto fit = decodeAndFit (f3, dir.getChildFile ("dsd-gain-check.wav"), 0, 1000.0, 0.4);
        check (r3.ok && r3.nativeSamples == 0 && std::abs (fit.levelDb + 1.0) < 0.05,
               "DSD export: with the clip turned down 1 dB nothing is copied, and it decodes 1 dB down (" + juce::String (fit.levelDb, 3) + " dB)");
    }

    inline void fieldEngineTests (te::Engine& engine, const juce::File& dir)
    {
        const juce::int64 ten = (juce::int64) 36000 * 48000;
        const auto folder = dir.getChildFile ("Field Recordings");            // made by fieldTests
        const auto poly = folder.getChildFile ("T012.WAV");
        double rate = 0;
        const auto all = readWav (poly, rate);

        // the editor's guide: the Mix channel of T012 from 10:00:05:00, as a mono BWF of its own
        const int guideStart = 5 * 48000, guideLen = 45 * 48000;
        juce::AudioBuffer<float> gb (1, guideLen);
        gb.copyFrom (0, 0, all, 3, guideStart, guideLen);
        const auto guide = dir.getChildFile ("T012_guide.wav");
        writeWav32 (guide, gb, 48000.0, { { juce::WavAudioFormat::bwavTimeReference, juce::String (ten + guideStart) }, { juce::WavAudioFormat::bwavOriginationDate, "2026-12-01" } });
        fr::Ixml gx;
        gx.tape = "R04"; gx.scene = "12A"; gx.take = "3"; gx.trackNames = { "Mix" };
        fr::appendIxml (guide, gx.toXml());

        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("field.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* gt = te::getAudioTracks (*edit).getFirst();
        gt->setName ("Guide");
        auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        auto dur = [] (double s) { return te::TimeDuration::fromSeconds (s); };
        // three cuts of the scene: 0-4 s (from 1 s into the guide), 4-9 s (from 20 s, a fade-in), 9-12 s (from 30 s, 3 dB down)
        auto c1 = gt->insertWaveClip ("cut 1", guide, { { sec (0), sec (4) }, dur (1) }, false);
        auto c2 = gt->insertWaveClip ("cut 2", guide, { { sec (4), sec (9) }, dur (20) }, false);
        auto c3 = gt->insertWaveClip ("cut 3", guide, { { sec (9), sec (12) }, dur (30) }, false);
        dynamic_cast<te::WaveAudioClip*> (c2.get())->setFadeIn (dur (0.5));
        dynamic_cast<te::WaveAudioClip*> (c3.get())->setGainDB (-3.0f);
        juce::Array<te::WaveAudioClip*> guides;
        for (auto& c : { c1, c2, c3 }) guides.add (dynamic_cast<te::WaveAudioClip*> (c.get()));

        const int tracksBefore = te::getAudioTracks (*edit).size();
        edit->getUndoManager().beginNewTransaction ("Expand");
        fr::Index index;
        fr::Criteria crit;
        crit.tape = true;
        const auto res = fr::expand (*edit, guides, index, folder, crit, fr::TrackBy::channelName);
        auto tracks = te::getAudioTracks (*edit);
        check (res.clipsExpanded == 3 && res.newTracks == 4 && res.newClips == 12 && tracks.size() == tracksBefore + 4
               && tracks[1]->getName() == "Boom" && tracks[2]->getName() == "Lav 1" && tracks[3]->getName() == "Lav 2" && tracks[4]->getName() == "Mix",
               "Field recorder: 3 guide clips expand to 4 tracks below the guide, named by channel (Boom, Lav 1, Lav 2, Mix), 12 clips: " + res.describe());

        bool placed = tracks.size() == tracksBefore + 4;
        for (int t = 1; placed && t <= 4; ++t)
        {
            auto clips = tracks[t]->getClips();
            placed = clips.size() == 3;
            for (int i = 0; placed && i < 3; ++i)
            {
                auto* nc = dynamic_cast<te::WaveAudioClip*> (clips[i]);
                placed = nc != nullptr && nc->getPosition().time == guides[i]->getPosition().time && nc->getFadeIn() == guides[i]->getFadeIn()
                         && std::abs (nc->getGainDB() - guides[i]->getGainDB()) < 1.0e-6 && nc->getOriginalFile() == poly;
            }
        }
        check (placed, "Field recorder: every new clip has its guide clip's place, length, fade and gain, and plays T012");

        // what the Boom track plays in the first cut is T012's channel 1 from 10:00:06:00, sample for sample
        if (tracks.size() >= 2)
        {
            const auto boom = render (engine, *edit, dir.getChildFile ("boom.wav"), 48000.0, { sec (0), sec (4) }, { tracks[1] });
            bool exact = boom.getNumSamples() == 4 * 48000;
            const int from = guideStart + 48000;
            for (int i = 0; exact && i < boom.getNumSamples(); ++i) exact = boom.getSample (0, i) == all.getSample (0, from + i);
            check (exact, "Field recorder: the Boom track's first clip renders as T012's Boom channel from 10:00:06:00, bit for bit");
            const auto lav2 = render (engine, *edit, dir.getChildFile ("lav2.wav"), 48000.0, { sec (9), sec (12) }, { tracks[3] });
            const float g = juce::Decibels::decibelsToGain (-3.0f);
            bool close = lav2.getNumSamples() == 3 * 48000;
            for (int i = 0; close && i < lav2.getNumSamples(); ++i) close = std::abs (lav2.getSample (0, i) - g * all.getSample (2, guideStart + 30 * 48000 + i)) < 1.0e-6f;
            check (close, "Field recorder: the Lav 2 track's third clip is T012's Lav 2 from 10:00:35:00, 3 dB down as the guide clip was");
        }
        edit->getUndoManager().undo();
        check (te::getAudioTracks (*edit).size() == tracksBefore, "Field recorder: one Undo takes the expansion away (tracks and clips)");
    }
   #endif
}

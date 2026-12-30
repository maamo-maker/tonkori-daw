// Self-test group 243: what still held a whole file in memory until 29 Dec 2026, on files of any length: the reference strip,
// Tonkori Notes (the source, the stems and the edited copy), the mix of an MXF export, Compute Spot Mic Positions, B-format in
// and out, Convert to Ambisonics, ADM in and out. What each gives is held to Build 81's own code (WholeFilesBuild81.h), to the
// last bit.
#include "../src/engine/ReferenceAB.h"
#include "../src/immersive/AdmSession.h"
#include "../src/immersive/BFormatSession.h"
#include "../src/immersive/AmbiConvert.h"
#include "../src/model/SpotCompute.h"
#include "../src/notes/Poly.h"
#include "../src/video/BroadcastMxf.h"
#include "WholeFilesBuild81.h"

namespace wholefilestest
{
    namespace tn = tonkori::notes;
    namespace pl = tonkori::notes::poly;
    namespace bf = tonkori::immersive::bformat;
    namespace ambi = tonkori::immersive::ambi;
    namespace adm = tonkori::immersive::adm;
    using tonkori::AudioPull;
    using tonkori::DiskAudio;
    using stemslongtest::Peak;
    using stemslongtest::settle;
    using stemslongtest::gigabytes;
    using stemslongtest::longRuns;
    using stemslongtest::noiseAt;
    using tonkori::numbers::fixed;

    inline juce::String megabytes (double gb) { return fixed (gb * 1024.0, 0) + " MB"; }

    inline juce::AudioBuffer<float> sound (int channels, int n, double fs, juce::uint32 seed = 1)
    {
        juce::AudioBuffer<float> b (channels, n);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
                b.setSample (c, i, (float) (0.3 * std::sin (juce::MathConstants<double>::twoPi * (110.0 + 37.0 * c) * i / fs) * (0.6 + 0.4 * std::sin (i * 0.0003))
                                            + 0.05 * noiseAt (i, seed + (juce::uint32) c)));
        return b;
    }

    /** A WAV of any length: `b` over and over. */
    inline juce::File file (const juce::File& f, const juce::AudioBuffer<float>& b, double rate, int bits, juce::int64 length = -1)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        auto os = f.createOutputStream (1 << 18);
        std::unique_ptr<juce::AudioFormatWriter> w (os != nullptr ? wav.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), bits, {}, 0) : nullptr);
        if (w == nullptr) return {};
        os.release();
        const auto total = length < 0 ? (juce::int64) b.getNumSamples() : length;
        for (juce::int64 at = 0; at < total; at += b.getNumSamples()) w->writeFromAudioSampleBuffer (b, 0, (int) juce::jmin ((juce::int64) b.getNumSamples(), total - at));
        return f;
    }

    /** All of it, read `step` samples at a time. */
    inline juce::AudioBuffer<float> whole (const AudioPull& p, int step = 10007)
    {
        juce::AudioBuffer<float> out (p.channels, (int) p.length), b (p.channels, step);
        for (int at = 0; at < out.getNumSamples(); at += step)
        {
            const int n = juce::jmin (step, out.getNumSamples() - at);
            if (! p.read (at, n, b)) { out.clear(); break; }
            for (int c = 0; c < p.channels; ++c) out.copyFrom (c, at, b, c, 0, n);
        }
        return out;
    }

    inline juce::AudioBuffer<float> whole (const DiskAudio& a)
    {
        juce::AudioBuffer<float> b (a.getNumChannels(), (int) a.getNumSamples());
        a.read (0, b.getNumSamples(), b);
        return b;
    }

    /** Samples that differ, in any bit; -1 when the sizes do. */
    inline int off (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return -1;
        int n = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i) { const float x = a.getSample (c, i), y = b.getSample (c, i); if (std::memcmp (&x, &y, sizeof x) != 0) ++n; }
        return n;
    }

    inline bool sameBytes (const juce::File& a, const juce::File& b) { return a.existsAsFile() && b.existsAsFile() && a.getSize() > 0 && a.hasIdenticalContentTo (b); }

    //==============================================================================
    inline void diskTests()
    {
        const auto b = sound (3, 100000, 48000.0);
        const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory);
        juce::String why;
        auto a = DiskAudio::create (3, 100000, 48000.0, &why);
        const int left = temp.findChildFiles (juce::File::findFiles, false, ".tonkori-audio-*").size();
        bool wrote = a != nullptr;
        for (int at = 0; at < 100000; at += 7001) wrote = wrote && a->write (at, b, at, juce::jmin (7001, 100000 - at));
        int bad = 0;
        if (a != nullptr) for (int i = 0; i < 100000; i += 13) for (int c = 0; c < 3; ++c) if (a->sample (c, i) != b.getSample (c, i)) ++bad;
        juce::AudioBuffer<float> around (3, 400);
        const bool edges = a != nullptr && a->read (-100, 400, around) && around.getSample (0, 99) == 0.0f && around.getSample (1, 100) == b.getSample (1, 0)
                           && a->read (99900, 400, around) && around.getSample (2, 99) == b.getSample (2, 99999) && around.getMagnitude (100, 300) == 0.0f;
        check (wrote && off (whole (*a), b) == 0 && bad == 0 && edges, "Audio in a working file: read back as it was written, by the player too; silence before and after it");
        check (left == 0, "The working file has no name: nothing can be left on the disk, whatever happens to the app");

        DiskAudio::freeSpace() = [] (const juce::File&) { return (juce::int64) 1024 * 1024 * 1024; };
        const auto none = DiskAudio::create (2, 48000 * 60, 48000.0, &why);
        DiskAudio::freeSpace() = nullptr;
        check (none == nullptr && why.contains ("free"), "A disk without room for it: refused before anything is written, and a gigabyte is always left (" + why + ")");

        // the thread that reads ahead ends with the last of them, while others play
        std::vector<std::thread> t;
        std::atomic<int> wrong { 0 };
        for (int k = 0; k < 4; ++k)
            t.emplace_back ([&, k]
            {
                for (int r = 0; r < 25; ++r)
                {
                    auto d = DiskAudio::create (2, 48000, 48000.0);
                    if (d == nullptr || ! d->write (0, b, 0, 48000)) { ++wrong; continue; }
                    for (int i = 0; i < 48000; i += 512) { d->playing (i); if (d->sample (1, i) != b.getSample (1, i)) ++wrong; }
                    d->ready (k * 1000);
                }
            });
        for (auto& x : t) x.join();
        check (wrong == 0, "Four players at once, each making and letting go of its audio 25 times: all of it right");
    }

    //==============================================================================
    inline void referenceTests (const juce::File& dir)
    {
        namespace ref = tonkori::reference;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        struct Case { const char* what; int channels; double fileRate, rate; int bits; };
        juce::String said;
        bool same = true;
        for (const Case& c : { Case { "stereo, 24 bits, the device's rate", 2, 48000, 48000, 24 }, { "44.1 to 48 kHz, 16 bits", 2, 44100, 48000, 16 }, { "mono, float, 96 to 44.1 kHz", 1, 96000, 44100, 32 },
                               { "48 to 192 kHz", 2, 48000, 192000, 24 } })
        {
            const auto f = file (dir.getChildFile ("reference.wav"), sound (c.channels, (int) (c.fileRate * 7.3), c.fileRate), c.fileRate, c.bits);
            const auto now = ref::load (f, fm, c.rate);
            const auto then = build81::loadReference (f, fm, c.rate);
            const int n = now != nullptr && then != nullptr ? off (whole (*now->audio), then->audio) : -1;
            const bool ok = n == 0 && now->lufs == then->lufs && now->name == "reference";
            if (! ok) said << " (" << c.what << ": " << n << " samples differ" << (now != nullptr ? ", " + fixed (now->lufs, 4) + " and " + fixed (then->lufs, 4) + " LUFS)" : ")");
            same = same && ok;
        }
        check (same, "The reference strip reads a file as Build 81 did, to the last bit, and measures the same loudness: four formats and rates" + said);

        // the player: what it plays is the file, across the loop's end and after a jump
        {
            const auto f = file (dir.getChildFile ("reference.wav"), sound (2, 30000, 48000.0), 48000.0, 32);
            auto t = ref::load (f, fm, 48000.0);
            ref::Player p;
            p.prepare (48000.0);
            p.setTrack (t);
            p.listenB = true; p.playing = true;
            const auto src = sound (2, 30000, 48000.0);
            juce::AudioBuffer<float> io (2, 512);
            int bad = 0;
            juce::int64 at = 0;
            for (int k = 0; k < 200; ++k)
            {
                if (k == 90) { p.syncTo (0.5); at = 24000; }
                io.clear();
                p.process (io, 0, 2);
                for (int i = 0; i < 512; ++i, ++at) if (k > 2 && std::abs (io.getSample (1, i) - src.getSample (1, (int) (at % 30000))) > 1.0e-7f) ++bad;
            }
            check (t != nullptr && bad == 0, "It plays in step: through the end and round again, and at once from a new place (" + juce::String (bad) + " samples off)");
        }

        // any length
        std::vector<std::pair<double, double>> lengths { { 4.0, 44100.0 } };
        lengths.push_back ({ longRuns() ? 120.0 : 40.0, 48000.0 });
        for (auto [minutes, fileRate] : lengths)
        {
            const auto f = file (dir.getChildFile ("reference long.wav"), sound (2, (int) fileRate * 20, fileRate), fileRate, 16, (juce::int64) (minutes * 60 * fileRate));
            settle();
            Peak peak;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            juce::String error;
            const auto t = ref::load (f, fm, 48000.0, &error);
            const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, gb = peak.overStart();
            const double before = gigabytes (minutes * 60 * 48000.0 * 8) + (fileRate != 48000.0 ? gigabytes (minutes * 60 * fileRate * 8) : 0.0);
            check (t != nullptr && std::abs (t->seconds() - minutes * 60) < 0.01 && gb < 0.06,
                   "A reference of " + fixed (minutes, 0) + " minutes takes " + megabytes (gb) + " (Build 81: " + (minutes > 30 ? "refused, over 30 minutes" : fixed (before, 1) + " GB") + "), read in "
                       + fixed (took, 1) + " s" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
            if (minutes < 30) { f.deleteFile(); continue; }
            // another file chosen meanwhile, or the session closed: it stops
            int asked = 0;
            error = "none";
            const auto s0 = juce::Time::getMillisecondCounterHiRes();
            const auto stopped = ref::load (f, fm, 48000.0, &error, [&] (double) { return ++asked < 40; });
            check (stopped == nullptr && error.isEmpty() && juce::Time::getMillisecondCounterHiRes() - s0 < 5000.0, "One that is no longer wanted stops being read, and nothing is said");
            f.deleteFile();
        }
        DiskAudio::freeSpace() = [] (const juce::File&) { return (juce::int64) 1025 * 1024 * 1024; };
        juce::String error;
        const auto f = file (dir.getChildFile ("reference.wav"), sound (2, 480000, 48000.0), 48000.0, 16);
        const auto none = ref::load (f, fm, 48000.0, &error);
        DiskAudio::freeSpace() = nullptr;
        check (none == nullptr && error.contains ("free"), "Without room on the disk the strip says so (" + error + ")");
        f.deleteFile();
    }

    //==============================================================================
    inline void bformatTests (te::Engine& engine, const juce::File& dir)
    {
        // written: the same files, byte for byte
        juce::StringArray bad;
        const auto now = dir.getChildFile ("now.wav"), then = dir.getChildFile ("then.wav");
        juce::String e1, e2;
        for (const int order : { 1, 2, 3 })
        {
            const auto b = sound (ambi::channelsForOrder (order), 150001, 48000.0);
            for (const int bits : { 16, 24, 32 })
                if (! bf::writeAmbiX (now, b, 48000.0, bits, e1) || ! build81::bformat::writeAmbiX (then, b, 48000.0, bits, e2) || ! sameBytes (now, then)) bad.add ("ambiX " + juce::String (order) + ", " + juce::String (bits) + " bits");
            if (! bf::writeFuMa (now, b, 44100.0, e1) || ! build81::bformat::writeFuMa (then, b, 44100.0, e2) || ! sameBytes (now, then)) bad.add ("FuMa " + juce::String (order));
        }
        const auto third = sound (16, 70000, 48000.0);
        for (const int count : { 3, 5, 6, 7, 8, 11 })
        {
            const auto set = ambi::fumaMixedSet (count);
            if (! bf::writeFuMa (now, third, 48000.0, e1, set) || ! build81::bformat::writeFuMa (then, third, 48000.0, e2, set) || ! sameBytes (now, then)) bad.add ("FuMa of " + juce::String (count));
        }
        for (const int bits : { 16, 24, 32 })
        {
            const auto odd = sound (3, 66667, 48000.0);
            if (! bf::writeWavRaw (now, odd, 48000.0, bits, true, e1) || ! build81::bformat::writeWavRaw (then, odd, 48000.0, bits, true, e2) || ! sameBytes (now, then)) bad.add ("its own WAV, " + juce::String (bits) + " bits");
        }
        check (bad.isEmpty(), "B-format written a stretch at a time: the same files as Build 81's, byte for byte, in 21 formats" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString (", ") + "; " + e1 + ")"));

        // read: the same samples, from every kind of file
        bad.clear();
        const auto compare = [&] (const juce::String& what, const juce::File& f)
        {
            bf::Reader r;
            build81::bformat::File old;
            juce::String a, b;
            const bool x = bf::open (f, r, a), y = build81::bformat::read (f, old, b);
            if (x != y || a != b) { bad.add (what + ": " + a + " / " + b); return; }
            if (! x) return;
            if (off (whole (r.audio), old.audio) != 0 || r.order != old.order || r.source != old.source || r.components != old.components || r.audio.rate != old.sampleRate) bad.add (what);
        };
        for (const int bits : { 16, 24, 32 }) { build81::bformat::writeAmbiX (then, third, 48000.0, bits, e2); compare ("ambiX, " + juce::String (bits) + " bits", then); }
        for (const int bits : { 16, 24, 32 }) { build81::bformat::writeWavRaw (then, sound (9, 50000, 48000.0), 48000.0, bits, true, e2); compare ("FuMa, " + juce::String (bits) + " bits", then); }
        for (const int count : { 3, 4, 5, 8, 11, 16 }) { build81::bformat::writeFuMa (then, third, 48000.0, e2, ambi::fumaMixedSet (count)); compare ("FuMa of " + juce::String (count), then); }
        {
            // tagged N3D
            juce::WavAudioFormat wav;
            then.deleteFile();
            std::unique_ptr<juce::OutputStream> os (then.createOutputStream());
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (16).withBitsPerSample (24).withMetadataValues ({ { juce::WavAudioFormat::aswgAmbisonicNorm, "N3D" } })))
                w->writeFromAudioSampleBuffer (third, 0, third.getNumSamples());
            compare ("N3D", then);
        }
        compare ("six channels", file (then, sound (6, 1000, 48000.0), 48000.0, 24));
        then.replaceWithText ("not audio");
        compare ("no audio file", then);
        check (bad.isEmpty(), "B-format read a stretch at a time: the same samples, order and channels from 13 kinds of file, and the same refusals" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString (", ") + ")"));

        // File > Convert to Ambisonics
        bad.clear();
        namespace ic = tonkori::immersive::convert;
        const auto out = dir.getChildFile ("converted");
        for (const int channels : { 1, 2 })
            for (const auto format : { bf::Format::ambiX, bf::Format::fuma })
            {
                ic::Options o;
                o.order = channels == 1 ? 3 : 2; o.format = format; o.azimuth = 33.0; o.elevation = -12.0; o.spread = 47.0; o.height = 5.0;
                const auto src = file (dir.getChildFile ("source.wav"), sound (channels, 140001, 44100.0), 44100.0, 24);
                const auto r = ic::convertFile (src, out, o);
                juce::AudioBuffer<float> in (channels, 140001);
                std::unique_ptr<juce::AudioFormatReader> rd (tonkori::wavReader (src));
                if (rd != nullptr) rd->read (&in, 0, 140001, 0, true, true);
                const auto acn = ic::encode (in, o, e2);
                if (format == bf::Format::fuma) build81::bformat::writeFuMa (then, acn, 44100.0, e2); else build81::bformat::writeAmbiX (then, acn, 44100.0, 32, e2);
                if (r.error.isNotEmpty() || ! sameBytes (r.file, then)) bad.add (juce::String (channels) + " to " + (format == bf::Format::fuma ? "FuMa " : "ambiX ") + r.error);
            }
        out.deleteRecursively();
        check (bad.isEmpty(), "Convert to Ambisonics: mono and stereo to ambiX and FuMa, the same files byte for byte" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString (", ") + ")"));

        // the scene's speakers encoded
        {
            const auto& dense = tonkori::immersive::preset ("22.2");
            const auto feeds = sound (dense.channels(), 90001, 48000.0);
            const auto all = bf::encodeSpeakers (dense, feeds, 3);
            const auto pieces = whole (bf::encoded (dense, AudioPull::of (feeds, 48000.0), 3, 90001, 48000.0));
            check (off (all, pieces) == 0, "Export B-format, the scene: 24 speakers encoded a stretch at a time give the same third order, to the last bit");
        }

        // any length: 120 minutes of first order (at 8 kHz, so that the test's disk holds it: the length is what counts)
        {
            const double minutes = 120.0, fs = 8000.0;
            const auto length = (juce::int64) (minutes * 60 * fs);
            const auto src = file (dir.getChildFile ("long.wav"), sound (4, 160000, fs), fs, 16, length);
            const auto folder = dir.getChildFile ("Audio Files");
            settle();
            Peak peak;
            const auto c = bf::copyIn (src, folder);
            const double gb = peak.overStart();
            check (c.error.isEmpty() && std::abs (c.seconds - minutes * 60) < 0.01 && gb < 0.06,
                   "Import B-format, 120 minutes: " + megabytes (gb) + " (Build 81: " + fixed (gigabytes ((double) length * 4 * 4), 1) + " GB at this test's 8 kHz, 6 times as much at 48)" + c.error);
            const auto fuma = dir.getChildFile ("long.amb");
            Peak again;
            bf::Reader r;
            const bool opened = bf::open (c.file, r, e1);
            const auto error = opened ? bf::writeAll (fuma, r.audio, bf::Format::fuma) : e1;
            const double gb2 = again.overStart();
            check (error.isEmpty() && fuma.getSize() > length * 16 && gb2 < 0.06, "And written as FuMa: " + megabytes (gb2) + error);
            int asked = 0;
            const auto stopped = bf::copyIn (src, folder, [&] (double) { return ++asked < 5; });
            check (stopped.error == "cancelled" && folder.findChildFiles (juce::File::findFiles, false).size() == 1, "Cancel: it stops, and nothing of the unfinished file stays");

            // the session: the import on its track, the track written out again
            tonkori::immersive::engine::registerTypes (engine);
            tonkori::immersive::engine::registerAmbisonicType (engine);
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("bformat.tracktionedit"));
            const auto placed = bf::place (*edit, c, "long", te::TimePosition(), nullptr);
            const auto back = dir.getChildFile ("back.wav");
            Peak third_;
            const auto error3 = placed.track != nullptr ? bf::exportTrack (*edit, *placed.track, back, bf::Format::ambiX) : placed.error;
            const double gb3 = third_.overStart();
            check (error3.isEmpty() && sameBytes (back, c.file) && gb3 < 0.06, "Export B-format, a track of 120 minutes: " + megabytes (gb3) + ", and the file is the one that came in" + error3);
            edit = nullptr;
            folder.deleteRecursively();
            for (auto& f : { src, fuma, back }) f.deleteFile();
        }
        for (auto& f : { now, then, dir.getChildFile ("source.wav") }) f.deleteFile();
    }

    //==============================================================================
    inline void admTests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("whole-adm.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];
        const auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        const auto put = [&] (const char* name, int channels, double fileRate, double from, double to, double offset)
        {
            const auto f = file (dir.getChildFile (juce::String (name) + ".wav"), sound (channels, (int) (fileRate * 6), fileRate, (juce::uint32) name[0]), fileRate, 24);
            return t->insertWaveClip (name, f, { { sec (from), sec (to) }, te::TimeDuration::fromSeconds (offset) }, false);
        };
        auto a = put ("a", 2, 48000.0, 0.013, 3.0, 0.5);
        auto b = put ("b", 2, 44100.0, 2.4, 6.1, 1.25);          // another rate, over the end of the first
        auto c = put ("c", 1, 48000.0, 6.0, 9.7, 3.9);           // mono, longer than its file
        a->setGainDB (-3.5f);
        tonkori::fades::setLength (*a, false, te::TimeDuration::fromSeconds (0.7));
        tonkori::fades::setLength (*b, true, te::TimeDuration::fromSeconds (0.6));
        juce::StringArray r1, r2;
        const auto frames = (juce::int64) (9.7 * rate);
        int differ = 0;
        for (const int channels : { 1, 2, 4 })
            for (const int step : { 10007, 65536 })
            {
                const int n = off (whole (adm::trackPull (*t, channels, rate, frames, r1), step), build81::trackAudio (*t, channels, rate, frames, r2));
                if (n != 0) ++differ;
            }
        check (a != nullptr && b != nullptr && c != nullptr && differ == 0,
               "A track's audio read a stretch at a time (three clips: offsets, a gain, fades, another rate, an overlap) is Build 81's, to the last bit, as 1, 2 and 4 channels");

        // BW64, byte for byte
        namespace bw = tonkori::immersive::bw64;
        const auto now = dir.getChildFile ("now.wav"), then = dir.getChildFile ("then.wav");
        juce::StringArray bad;
        juce::String e1, e2;
        const std::vector<bw::ChnaEntry> chna { { 1, "ATU_00000001", "AT_00031001_01", "AP_00031001" } };
        for (const int bits : { 16, 24, 32 })
            for (const bool asFloat : { false, true })
            {
                const auto x = sound (5, 131073, rate);
                if (! bw::write (now, x, rate, bits, asFloat, "<a/>", chna, e1) || ! build81::bw64::write (then, x, rate, bits, asFloat, "<a/>", chna, e2) || ! sameBytes (now, then)) bad.add (juce::String (bits) + (asFloat ? " float" : ""));
                bw::Info i;
                AudioPull p;
                juce::AudioBuffer<float> all;
                if (! bw::open (now, i, &p, e1) || ! bw::read (now, i, &all, e1) || off (whole (p), all) != 0) bad.add ("read at " + juce::String (bits));
            }
        check (bad.isEmpty(), "ADM's BW64 files, written and read a stretch at a time: the same, byte for byte" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString (", ") + ")"));

        // any length: 12 objects of 60 minutes (at 8 kHz: the length is what counts), out to a file and in again as tracks
        const int objects = 12;
        const double minutes = 60.0, fs = 8000.0;
        const auto length = (juce::int64) (minutes * 60 * fs);
        adm::Document d;
        d.sampleRate = fs;
        d.programme = "Long";
        for (int i = 0; i < objects; ++i)
        {
            adm::Object o;
            o.name = "Object " + juce::String (i + 1);
            o.track = i;
            adm::Block bl;
            bl.duration = minutes * 60;
            o.blocks.push_back (bl);
            d.objects.push_back (o);
        }
        const auto loop = sound (objects, 160000, fs);
        const AudioPull endless { objects, length, fs, [&loop] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
        {
            for (int ch = 0; ch < loop.getNumChannels(); ++ch) for (int i = 0; i < n; ++i) to.setSample (ch, i, loop.getSample (ch, (int) ((start + i) % loop.getNumSamples())));
            return true;
        } };
        const auto f = dir.getChildFile ("long adm.wav"), folder = dir.getChildFile ("Adm Files");
        adm::Report w, r;
        adm::Document back;
        AudioPull audio;
        settle();
        Peak peak;
        const bool wrote = adm::writeFile (d, endless, 24, f, w);
        const bool read = wrote && adm::openFile (f, back, &audio, r);
        const auto files = read ? adm::writeSceneFiles (back, audio, folder, "long") : adm::SceneFiles();
        const double gb = peak.overStart();
        int good = 0;
        for (auto& x : files.objects) if (stretchlongtest::samplesIn (x) == length) ++good;
        check (good == objects && gb < 0.08, "ADM, 12 objects of 60 minutes, out to a file and in again as 12: " + megabytes (gb) + " (Build 81: " + fixed (gigabytes ((double) length * objects * 4), 1)
                                                 + " GB at this test's 8 kHz, 6 times as much at 48)" + w.error + r.error);
        int asked = 0;
        const auto stopped = read ? adm::writeSceneFiles (back, audio, folder.getChildFile ("stopped"), "long", [&] (double) { return ++asked < 5; }) : adm::SceneFiles();
        check (stopped.cancelled && folder.getChildFile ("stopped").findChildFiles (juce::File::findFiles, false).isEmpty(), "Cancel while the objects are written: it stops, and none of the files stays");
        asked = 0;
        const bool half = adm::writeFile (d, endless, 24, f, w, [&] (double) { return ++asked < 5; });
        check (! half && w.error == "cancelled" && ! f.existsAsFile(), "And while the ADM file is written");
        folder.deleteRecursively();
        for (auto& x : { f, now, then }) x.deleteFile();
    }

    //==============================================================================
    inline void mxfTests (const juce::File& dir)
    {
        namespace B = tonkori::video::broadcast;
        juce::StringArray bad;
        for (const double rate : { 48000.0, 44100.0, 96000.0 })
            for (const int channels : { 1, 2 })
            {
                const auto f = file (dir.getChildFile ("mix.wav"), sound (channels, (int) (rate * 3.21), rate), rate, 24);
                std::unique_ptr<juce::AudioFormatReader> r (tonkori::wavReader (f));
                const auto then = build81::mxfMix (r.get());
                const auto now = whole (B::mixAt48k (f), 1920);
                if (off (now, then) != 0) bad.add (fixed (rate / 1000.0, 1) + " kHz, " + juce::String (channels) + ": " + juce::String (off (now, then)));
            }
        check (bad.isEmpty(), "The mix of an MXF export, read frame by frame along with the picture: Build 81's, to the last bit, at 44.1, 48 and 96 kHz" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString (", ") + ")"));

        // (the windowed sinc takes its time: at another rate, five minutes show that it holds nothing either)
        for (auto [minutes, rate] : { std::pair<double, double> { longRuns() ? 120.0 : 30.0, 48000.0 }, { 5.0, 44100.0 } })
        {
            const auto f = file (dir.getChildFile ("mix.wav"), sound (2, (int) rate * 10, rate), rate, 16, (juce::int64) (minutes * 60 * rate));
            settle();
            Peak peak;
            const auto mix = B::mixAt48k (f);
            juce::AudioBuffer<float> b (2, 1920);
            bool ok = mix.length == (juce::int64) (minutes * 60 * 48000);
            for (juce::int64 at = 0; ok && at + 1920 <= mix.length; at += 1920) ok = mix.read (at, 1920, b);
            const double gb = peak.overStart();
            check (ok && gb < 0.03, "The mix of an MXF of " + fixed (minutes, 0) + " minutes at " + fixed (rate / 1000.0, 1) + " kHz: " + megabytes (gb) + " (Build 81: "
                                        + fixed (gigabytes (minutes * 60 * (rate + (rate != 48000.0 ? 48000.0 : 0.0)) * 8), 1) + " GB)");
            f.deleteFile();
        }
    }

    //==============================================================================
    inline void spotTests()
    {
        namespace sc = tonkori::spotcompute;
        namespace fx = tonkori::fx;
        const double rate = 48000.0, c = 331.3 + 0.606 * 20.0, dL = 5.6, dR = 5.8;
        // music on both all the way, quieter than the clap; the clap late in it
        const auto scene = [&] (juce::int64 length, double at, bool toMain)
        {
            const auto clap = [rate] (double t) { return t < 0 || t > 0.03 ? 0.0f : 0.9f * noiseAt ((juce::int64) (t * rate), 77) * (float) std::exp (-t / 0.004); };
            return AudioPull { toMain ? 2 : 1, length, rate, [=] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
            {
                to.clear (0, n);
                for (int ch = 0; ch < (toMain ? 2 : 1); ++ch)
                {
                    const auto late = (juce::int64) std::llround ((toMain ? (ch == 0 ? dL : dR) / c : 0.0) * rate);
                    for (int i = 0; i < n; ++i)
                    {
                        const auto k = start + i;
                        if (k < 0 || k >= length) continue;
                        to.setSample (ch, i, (toMain ? 0.3f : 1.0f) * clap ((double) (k - late) / rate - at) + 0.1f * (float) std::sin (k * 0.031) * (0.5f + 0.5f * (float) std::sin (k * 0.00001)) + 0.004f * noiseAt (k, 3 + (juce::uint32) ch + (toMain ? 9 : 0)));
                    }
                }
                return true;
            } };
        };
        // short: what Build 81 did, on the whole selection
        {
            const juce::int64 n = 48000 * 2;
            const auto s = scene (n, 0.7, false), m = scene (n, 0.7, true);
            const auto now = sc::measure (s, m, 0.6, 0.0, 20.0);
            const auto sb = whole (s), mb = whole (m);
            const auto then = fx::computeSpotPosition (sb.getReadPointer (0), mb.getReadPointer (0), mb.getReadPointer (1), (int) n, rate, 0.6, 0.0, 20.0);
            check (now.ok && now.dL == then.dL && now.dR == then.dR && now.x == then.x && now.y == then.y && now.confidence == then.confidence,
                   "Compute Spot Mic Positions, a selection of 2 s: Build 81's answer, to the last bit (" + fixed (now.dL, 3) + " and " + fixed (now.dR, 3) + " m)");
        }
        // over 5 s the clap is looked for first: the same place as from the whole selection, wherever in it the clap is
        {
            double worst = 0;
            int found = 0;
            juce::String said;
            // (few and short: Build 81's way takes much memory, and what runs after this measures it)
            for (auto [seconds, at] : { std::pair<double, double> { 5.5, 0.05 }, { 5.5, 0.93 }, { 10.0, 0.05 }, { 10.0, 0.5 }, { 10.0, 0.93 } })
                {
                    const auto n = (juce::int64) (seconds * rate);
                    const auto s = scene (n, seconds * at, false), m = scene (n, seconds * at, true);
                    const auto now = sc::measure (s, m, 0.6, 0.0, 20.0);
                    const auto sb = whole (s), mb = whole (m);
                    const auto then = fx::computeSpotPosition (sb.getReadPointer (0), mb.getReadPointer (0), mb.getReadPointer (1), (int) n, rate, 0.6, 0.0, 20.0);
                    if (now.ok && then.ok) ++found; else said << " " << fixed (seconds, 1) << " s at " << fixed (at, 2) << (now.ok ? "" : ": not found") << (then.ok ? "" : ": Build 81 did not find it");
                    worst = juce::jmax (worst, std::abs (now.dL - then.dL), std::abs (now.dR - then.dR));
                }
            check (found == 5 && worst < 0.005, "A selection of 5 to 10 s, the clap near its beginning, its middle or its end: Build 81's distances, within " + fixed (worst * 1000.0, 2) + " mm" + said);
        }
        const double minutes = longRuns() ? 120.0 : 20.0;
        const auto n = (juce::int64) (minutes * 60 * rate);
        const auto s = scene (n, minutes * 60 * 0.8 + 0.37, false), m = scene (n, minutes * 60 * 0.8 + 0.37, true);
        settle();
        Peak peak;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto p = sc::measure (s, m, 0.6, 0.0, 20.0);
        const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, gb = peak.overStart();
        check (p.ok && std::abs (p.dL - dL) < 0.02 && std::abs (p.dR - dR) < 0.02 && gb < 0.25,
               "A clap somewhere in " + fixed (minutes, 0) + " minutes of music is found: " + fixed (p.dL, 3) + " and " + fixed (p.dR, 3) + " m (true: 5.6 and 5.8), " + megabytes (gb) + ", "
                   + fixed (took, 1) + " s (Build 81: about " + fixed (gigabytes ((double) n * 100.0), 0) + " GB, or a crash)" + (p.ok ? "" : " " + p.why));
    }

    //==============================================================================
    inline void notesTests()
    {
        const double fs = 48000.0;
        using Synth = notetest::SynthNote;
        const auto sung = notetest::voice (fs, { Synth { 0.3, 1.1, 57, 30, 5.5, 20 }, { 1.15, 1.9, 60, 0, 5, 0 }, { 2.3, 3.4, 62, 40, 6, -30 }, { 3.45, 4.1, 64, 0, 5, 10 }, { 4.6, 5.7, 59, 25, 5, 0 } }, 6.2);
        juce::AudioBuffer<float> stereo (2, sung.getNumSamples());
        for (int i = 0; i < stereo.getNumSamples(); ++i) { stereo.setSample (0, i, sung.getSample (0, i)); stereo.setSample (1, i, 0.6f * sung.getSample (0, i) + 0.01f * noiseAt (i, 4)); }
        const auto a = tn::trackPitch (sung.getReadPointer (0), sung.getNumSamples(), fs);
        const auto found = tn::segment (a);

        struct Case { const char* what; std::function<void (std::vector<tn::Note>&)> edit; };
        const std::vector<Case> cases
        {
            { "one note up a tone", [] (auto& n) { n[2].pitchOffset = 2.0; } },
            { "drift and vibrato out of two neighbours", [] (auto& n) { n[0].driftAmount = 0; n[0].modulationAmount = 0; n[1].driftAmount = 0; } },
            { "a note later and longer", [] (auto& n) { n[2].newStart = n[2].start + 0.09; n[2].newEnd = n[2].end + 0.05; } },
            { "timing and pitch, and formants", [] (auto& n) { n[1].newStart = n[1].start + 0.04; n[1].pitchOffset = -1.5; n[3].formantShift = 3; } },
            { "levels", [] (auto& n) { n[0].gainDb = -7; n[3].gainDb = 4; n[4].gainDb = -60; } },
            { "all of it", [] (auto& n) { for (size_t i = 0; i < n.size(); ++i) { n[i].pitchOffset = i % 2 ? 1 : -1; n[i].gainDb = -1.0 * (double) i; n[i].newStart = n[i].start + 0.02; } } }
        };
        juce::StringArray bad;
        int untouched = 0;
        for (auto& c : cases)
            for (const bool two : { false, true })
            {
                auto n = found;
                if (n.size() < 5) { bad.add ("only " + juce::String ((int) n.size()) + " notes found"); break; }
                c.edit (n);
                const auto& src = two ? stereo : sung;
                const auto e = tn::render (tn::onDisk (src, fs), a, n);
                if (e == nullptr) { bad.add (juce::String (c.what) + ": nothing"); continue; }
                juce::AudioBuffer<float> out (src.getNumChannels(), src.getNumSamples()), played (src.getNumChannels(), src.getNumSamples());
                e->read (0, out.getNumSamples(), out);
                played.clear();
                for (int at = 0; at < played.getNumSamples(); at += 512)                    // as the audio thread adds it up
                    for (int ch = 0; ch < played.getNumChannels(); ++ch) e->add (played.getWritePointer (ch, at), ch, at, juce::jmin (512, played.getNumSamples() - at));
                const auto then = build81::render (src, fs, a, n);
                int unlike = 0;                                                              // (numbers under 1e-30 are nothing on the audio thread, and may be 1e-39 in the file)
                for (int ch = 0; ch < out.getNumChannels(); ++ch) for (int i = 0; i < out.getNumSamples(); ++i) unlike += std::abs (played.getSample (ch, i) - out.getSample (ch, i)) > 1.0e-30f;
                if (unlike != 0) bad.add (juce::String (c.what) + (two ? ", stereo: " : ": ") + juce::String (unlike) + " samples played are not the ones read");
                const bool levelsOnly = std::none_of (n.begin(), n.end(), [] (const tn::Note& x) { return x.pitchEdited() || x.timeEdited(); });
                if (levelsOnly && off (out, then) != 0) bad.add (juce::String (c.what) + (two ? ", stereo: " : ": ") + juce::String (off (out, then)) + " samples");
                // what is moved is made another way since then (group 261): the middle of every note is as high and as loud as it was
                const auto now81 = tn::trackPitch (then.getReadPointer (0), then.getNumSamples(), fs), nowIs = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
                const auto places = tn::placed (n, src.getNumSamples() / fs);
                for (size_t i = 0; i < n.size(); ++i)
                {
                    const double mid = 0.5 * (places[i].first + places[i].second);
                    const auto middle = [mid] (const tn::Analysis& x)
                    {
                        std::vector<float> v;
                        double level = 0; int many = 0;
                        for (int f = x.frameAt (mid - 0.12); f <= x.frameAt (mid + 0.12); ++f) { if (x.frames[(size_t) f].midi > 0) v.push_back (x.frames[(size_t) f].midi); level += x.frames[(size_t) f].levelDb; ++many; }
                        std::sort (v.begin(), v.end());
                        return std::pair<double, double> { v.empty() ? 0.0 : (double) v[v.size() / 2], level / juce::jmax (1, many) };
                    };
                    const auto [p0, l0] = middle (now81); const auto [p1, l1] = middle (nowIs);
                    if (std::abs (p1 - p0) > 0.08 || std::abs (l1 - l0) > 1.0) bad.add (juce::String (c.what) + (two ? ", stereo" : "") + ": note " + juce::String ((int) i + 1) + " at " + juce::String (p1, 2) + ", " + juce::String (l1, 1) + " dB; it was at " + juce::String (p0, 2) + ", " + juce::String (l0, 1) + " dB");
                }
                juce::int64 changed = 0;
                for (auto& r : e->where()) changed += r.getLength();
                if (changed < src.getNumSamples()) ++untouched;
            }
        check (bad.isEmpty(), "Tonkori Notes, one voice: six kinds of edit, mono and stereo: what is played is what is read, to the last bit; levels are Build 81's to the last bit, and every note is as high and as loud as it was there" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString ("; ") + ")"));
        check (untouched >= 10, "And only the stretches an edit changes are kept: the rest is played from the source");

        // every voice
        juce::AudioBuffer<float> chords (2, (int) (6 * fs));
        chords.clear();
        for (auto& [start, end, midi] : std::vector<std::tuple<double, double, double>> { { 0.2, 1.6, 60 }, { 0.2, 1.6, 64 }, { 0.25, 1.6, 67 }, { 2.4, 3.6, 57 }, { 2.4, 3.9, 60 }, { 3.0, 3.9, 65 }, { 5.0, 5.7, 62 } })
        {
            const auto one = notetest::voice (fs, { Synth { start, end, midi, 0, 5, 0 } }, 6.0);
            // as loud on both sides: what was the same then is the same now (a note louder on one side is changed there by what it is there, group 261)
            chords.addFrom (0, 0, one, 0, 0, chords.getNumSamples(), 0.5f);
            chords.addFrom (1, 0, one, 0, 0, chords.getNumSamples(), 0.5f);
        }
        const auto disk = tn::onDisk (chords, fs);
        pl::Analysis now;
        const bool went = pl::analyse (pl::monoOf (disk), fs, now);
        const auto mono = build81::poly::monoOf (chords);
        const auto then = build81::poly::analyse (mono.data(), (juce::int64) mono.size(), fs);
        int differ = now.notes.size() == then.notes.size() ? 0 : 1000;
        for (size_t i = 0; i < now.notes.size() && i < then.notes.size(); ++i)
        {
            auto& p = now.notes[i]; auto& q = then.notes[i];
            if (p.pitch != q.pitch || p.start != q.start || p.end != q.end || p.firstFrame != q.firstFrame || p.f0.size() != q.f0.size()) { ++differ; continue; }
            for (size_t k = 0; k < q.f0.size(); ++k) if (p.f0[k] != q.f0[k] || p.amp[k] != q.amp[k]) { ++differ; break; }
        }
        check (went && now.notes.size() >= 6 && differ == 0 && now.frames == then.frames, "Every voice: the same " + juce::String ((int) now.notes.size()) + " notes, each with the same pitch and harmonics in every frame (" + juce::String (differ) + " differ)");

        bad.clear();
        struct Poly { const char* what; std::function<void (std::vector<pl::PolyNote>&)> a; std::function<void (std::vector<build81::poly::PolyNote>&)> b; };
        const auto both = [] (const char* what, auto f) { return Poly { what, [f] (std::vector<pl::PolyNote>& n) { f (n); }, [f] (std::vector<build81::poly::PolyNote>& n) { f (n); } }; };
        for (auto& c : { both ("a note muted", [] (auto& n) { n[1].muted = true; }), both ("a note moved", [] (auto& n) { n[2].shift = 3.0; n[2].gainDb = -2.0f; }),
                         both ("levels and harmonics", [] (auto& n) { n[0].gainDb = 6.0f; n[3].harmDb[2] = -18.0f; n[3].harmDb[0] = 3.0f; }),
                         both ("everything at once", [] (auto& n) { for (size_t i = 0; i < n.size(); ++i) { if (i % 3 == 0) n[i].muted = true; else if (i % 3 == 1) n[i].shift = -5.0; else n[i].gainDb = -9.0f; } }),
                         both ("the last note", [] (auto& n) { n.back().shift = 1.0; }) })
        {
            if (differ != 0 || now.notes.size() < 5) break;
            auto x = now; auto y = then;
            c.a (x.notes); c.b (y.notes);
            auto o1 = chords, o2 = chords;
            pl::render (o1, x);
            build81::poly::render (o2, y);
            if (off (o1, o2) != 0) bad.add (juce::String (c.what) + ": " + juce::String (off (o1, o2)));
        }
        check (differ == 0 && bad.isEmpty(), "Five kinds of edit to them sound as in Build 81, to the last bit" + (bad.isEmpty() ? juce::String() : " (not " + bad.joinIntoString ("; ") + ")"));

        // any length
        const double minutes = longRuns() ? 60.0 : 15.0;
        const auto phrase = notetest::voice (fs, { Synth { 0.3, 1.1, 57, 30, 5.5, 20 }, { 1.4, 1.9, 60, 0, 5, 0 }, { 2.3, 3.4, 62, 40, 6, -30 } }, 4.0);
        const auto length = (juce::int64) (minutes * 60 * fs);
        auto source = DiskAudio::create (2, length, fs);
        juce::AudioBuffer<float> pair (2, phrase.getNumSamples());
        for (int ch = 0; ch < 2; ++ch) pair.copyFrom (ch, 0, phrase, 0, 0, phrase.getNumSamples());
        bool filled = source != nullptr;
        for (juce::int64 at = 0; filled && at < length; at += pair.getNumSamples()) filled = source->write (at, pair, 0, (int) juce::jmin ((juce::int64) pair.getNumSamples(), length - at));
        if (! filled) { check (false, "A long clip for Tonkori Notes could not be made: the disk is full"); return; }
        settle();
        Peak peak;
        tn::Analysis la;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        tn::trackPitch (pl::monoOf (source), fs, la);
        auto ln = tn::segment (la);
        const double t1 = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        const auto many = ln.size();
        const auto middle = many / 2;
        double one = 0, all = 0, wait = 0;
        bool changed = false, most = false, stopped = false;
        if (many > 100)
        {
            ln[middle].pitchOffset = 1.0;
            const auto s = juce::Time::getMillisecondCounterHiRes();
            const auto e = tn::render (source, la, ln);
            one = (juce::Time::getMillisecondCounterHiRes() - s) / 1000.0;
            changed = e != nullptr && e->where().size() == 1 && (double) e->where()[0].getStart() / fs < ln[middle].start && (double) e->where()[0].getEnd() / fs > ln[middle].end;
            for (size_t i = many - juce::jmin (many, (size_t) 200); i < many; ++i) { ln[i].driftAmount = 0.0; ln[i].gainDb = -1.0; }      // Correct Pitch on a good part of it
            const auto s2 = juce::Time::getMillisecondCounterHiRes();
            const auto e2 = tn::render (source, la, ln);
            all = (juce::Time::getMillisecondCounterHiRes() - s2) / 1000.0;
            most = e2 != nullptr && e2->where().size() > 66;
            int asked = 0;
            double cancelled = 0;
            const auto e3 = tn::render (source, la, ln, [&] { if (++asked == 50) cancelled = juce::Time::getMillisecondCounterHiRes(); return asked < 50; });
            wait = (juce::Time::getMillisecondCounterHiRes() - cancelled) / 1000.0;
            stopped = e3 == nullptr && wait < 0.5;
        }
        const double gb = peak.overStart();
        check (many > 100 && changed && most && gb < 0.12,
               "A clip of " + fixed (minutes, 0) + " minutes in Tonkori Notes, analysed, one of its " + juce::String ((juce::int64) many) + " notes changed, then 200: " + megabytes (gb) + " (Build 81: "
                   + fixed (gigabytes ((double) length * 2 * 4 * 2), 1) + " GB and more); found in " + fixed (t1, 1) + " s, one note heard after " + fixed (one, 2) + " s, 200 after " + fixed (all, 1) + " s");
        check (stopped, "An edit that a later one overtakes stops at once (" + fixed (wait, 3) + " s), and its work is not waited for");

        // every voice, on a long clip: the spectra were 64 bytes for every sample
        {
            const double m = longRuns() ? 12.0 : 4.0;
            const auto n = (juce::int64) (m * 60 * fs);
            auto src = DiskAudio::create (2, n, fs);
            for (juce::int64 at = 0; at < n; at += chords.getNumSamples()) src->write (at, chords, 0, (int) juce::jmin ((juce::int64) chords.getNumSamples(), n - at));
            settle();
            Peak p;
            pl::Analysis an;
            const auto s = juce::Time::getMillisecondCounterHiRes();
            const bool ok = pl::analyse (pl::monoOf (src), fs, an);
            const double found_ = (juce::Time::getMillisecondCounterHiRes() - s) / 1000.0;
            for (size_t i = 0; i < an.notes.size(); i += 2) an.notes[i].gainDb = -6.0f;
            tn::Editing out (src);
            const auto s2 = juce::Time::getMillisecondCounterHiRes();
            const bool ok2 = pl::render (an, 2, n, [&] (juce::int64 at, int k, juce::AudioBuffer<float>& to) { return src->read (at, k, to); },
                                         [&] (juce::int64 at, juce::AudioBuffer<float>& b, int k) { return out.write (at, b, 0, k); });
            const double rendered = (juce::Time::getMillisecondCounterHiRes() - s2) / 1000.0, g = p.overStart();
            check (ok && ok2 && out.changed() && an.notes.size() > 100 && g < 0.4,
                   "Every voice in " + fixed (m, 0) + " minutes: " + juce::String ((int) an.notes.size()) + " notes found in " + fixed (found_, 1) + " s, half of them changed in " + fixed (rendered, 1) + " s, " + megabytes (g)
                       + " (Build 81: " + fixed (gigabytes ((double) n * 128.0), 0) + " GB)");
        }
    }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const auto part = juce::SystemStats::getEnvironmentVariable ("TONKORI_FILES_PART", {});       // one part alone, while working on it
        const auto run = [&] (const char* name) { return part.isEmpty() || part == name; };
        const auto dir = root.getChildFile ("whole files");
        dir.createDirectory();
        if (run ("disk")) diskTests();
        if (run ("reference")) referenceTests (dir);
        if (run ("bformat")) bformatTests (engine, dir);
        if (run ("adm")) admTests (engine, dir);
        if (run ("mxf")) mxfTests (dir);
        if (run ("spot")) spotTests();
        if (run ("notes")) notesTests();
        dir.deleteRecursively();
    }
}

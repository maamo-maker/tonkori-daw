// Included by EngineSelfTest.cpp. CD mastering: DDP filesets rebuilt byte for byte against
// cue2ddp's output, CD-Text, checksums, Red Book validation, the reader, sample-rate conversion
// and the 16-bit CD image.

#include "engine/Ddp.h"
#include "engine/CdImage.h"

namespace cdt
{
    namespace cd = tonkori::cd;

    /** The fixtures' cue sheets: one FILE, CATALOG, text, TRACK, ISRC, FLAGS, INDEX. */
    inline cd::Disc parseCue (const juce::File& f)
    {
        juce::MemoryBlock raw;
        f.loadFileAsData (raw);
        juce::StringArray lines;
        lines.addLines (cd::fromLatin1 (raw.getData(), raw.getSize()));
        cd::Disc d;
        int t = -1;
        for (auto line : lines)
        {
            line = line.trim();
            if (line.isEmpty()) continue;
            const auto cmd = line.upToFirstOccurrenceOf (" ", false, false);
            const auto rest = line.fromFirstOccurrenceOf (" ", false, false).trim();
            const auto quoted = rest.startsWithChar ('"') ? rest.substring (1, rest.lastIndexOfChar ('"')) : rest.upToFirstOccurrenceOf (" ", false, false);
            auto tokens = juce::StringArray::fromTokens (rest, " ", "\"");
            if (cmd == "CATALOG") d.upc = cd::normaliseUpc (rest);
            else if (cmd == "TRACK") { d.tracks.emplace_back(); t = (int) d.tracks.size() - 1; }
            else if (cmd == "ISRC" && t >= 0) d.tracks[(size_t) t].isrc = rest;
            else if (cmd == "FLAGS" && t >= 0)
            {
                auto& fl = d.tracks[(size_t) t].flags;
                fl.pre = tokens.contains ("PRE"); fl.dcp = tokens.contains ("DCP");
                fl.fourChannel = tokens.contains ("4CH"); fl.scms = tokens.contains ("SCMS");
            }
            else if (cmd == "INDEX" && t >= 0)
            {
                const int index = tokens[0].getIntValue(), time = cd::parseMsf (tokens[1]);
                if (index == 0) d.tracks[(size_t) t].pregap = time;
                else d.tracks[(size_t) t].indexes.push_back (time);
            }
            else if (const int k = cd::cueKeywords().indexOf (cmd); k >= 0)
                (t >= 0 ? d.tracks[(size_t) t].text : d.text)[(size_t) k] = quoted;
        }
        return d;
    }

    /** bin/mkwav's position pattern: stereo sample i holds L = i & 0xffff, R = i >> 16. */
    struct PatternPull
    {
        juce::int64 silence = 0, pos = 0;
        bool operator() (juce::int16* d, int n)
        {
            for (int i = 0; i < n; ++i, ++pos)
            {
                const juce::int64 j = pos - silence;
                const auto v = j < 0 ? 0u : (juce::uint32) j;
                d[i * 2] = (juce::int16) (juce::uint16) (v & 0xffff);
                d[i * 2 + 1] = (juce::int16) (juce::uint16) (v >> 16);
            }
            return true;
        }
    };

    inline bool sameBytes (const juce::File& a, const juce::File& b, juce::String& why)
    {
        juce::MemoryBlock x, y;
        if (! a.loadFileAsData (x)) { why = a.getFileName() + " not written"; return false; }
        b.loadFileAsData (y);
        if (x == y) return true;
        why = a.getFileName() + " differs (" + juce::String ((int) x.getSize()) + " vs " + juce::String ((int) y.getSize()) + " bytes)";
        for (size_t i = 0; i < juce::jmin (x.getSize(), y.getSize()); ++i)
            if (x[i] != y[i]) { why << ", first at byte " << (int) i; break; }
        return false;
    }

    inline double sineErrorDb (const std::vector<float>& y, double hz, double rate, double amp, size_t from, size_t to)
    {
        double e = 0, s = 0;
        for (size_t i = from; i < to; ++i)
        {
            const double ideal = amp * std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) i / rate);
            e += (y[i] - ideal) * (y[i] - ideal);
            s += ideal * ideal;
        }
        return 10.0 * std::log10 (juce::jmax (1e-30, e) / juce::jmax (1e-30, s));
    }

    inline std::vector<float> resampleTone (int inRate, int outRate, double hz, double seconds, double amp = 0.5)
    {
        tonkori::src::Resampler rs;
        rs.prepare (inRate, outRate, 1);
        const int n = (int) (inRate * seconds);
        std::vector<float> in ((size_t) n);
        for (int i = 0; i < n; ++i) in[(size_t) i] = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / inRate));
        std::vector<std::vector<float>> out (1);
        for (int i = 0; i < n; i += 4096)
        {
            const float* p[] { in.data() + i };
            rs.process (p, juce::jmin (4096, n - i), out);
        }
        rs.finish (out);
        return out[0];
    }

    inline double rmsDb (const std::vector<float>& y, size_t from, size_t to)
    {
        double s = 0;
        for (size_t i = from; i < to; ++i) s += (double) y[i] * y[i];
        return 10.0 * std::log10 (juce::jmax (1e-30, s / (double) juce::jmax ((size_t) 1, to - from)));
    }
}

static void cdDdpTests (const juce::File& dir)
{
    namespace cd = tonkori::cd;
    using namespace cdt;

    // checksums against published vectors
    {
        auto md5 = [] (const juce::String& s) { cd::Md5 m; m.update (s.toRawUTF8(), s.getNumBytesAsUTF8()); return m.hex(); };
        check (md5 ("") == "d41d8cd98f00b204e9800998ecf8427e" && md5 ("abc") == "900150983cd24fb0d6963f7d28e17f72"
               && md5 ("The quick brown fox jumps over the lazy dog") == "9e107d9d372bb6826bd81d3542a419d6", "MD5 matches RFC 1321 test vectors");
        cd::Md5 m;
        std::string a (1000, 'a');
        for (size_t left = 1000000, k = 1; left > 0; ++k)
        {
            const size_t n = juce::jmin (left, (k * 37) % 999 + 1);
            m.update (a.data(), n);
            left -= n;
        }
        check (m.hex() == "7707d6ae4e027c70eea2a935c2296f21", "MD5 of a million 'a's, fed in pieces");
        check (cd::crc32 ("123456789", 9) == 0xcbf43926u && cd::crc32 ("6789", 4, cd::crc32 ("12345", 5)) == 0xcbf43926u, "CRC-32 check value, also when continued");
    }

    // times and flags
    {
        check (cd::msf (0) == "00:00:00" && cd::msf (150) == "00:02:00" && cd::msf (cd::maxFrames) == "99:59:74", "MM:SS:FF formatting");
        check (cd::parseMsf ("01:02:03") == (62 * 75 + 3) && cd::parseMsf ("010203") == (62 * 75 + 3) && cd::parseMsf ("00:60:00") < 0 && cd::parseMsf ("x") < 0,
               "MM:SS:FF parsing rejects seconds over 59");
        cd::Flags f; f.pre = true; f.dcp = true;
        cd::Flags s; s.scms = true;
        check (cd::control (f) == "31" && cd::control (s) == "0S" && cd::flagsFromControl ("31") == f && cd::flagsFromControl ("0S") == s
               && ! cd::flagsFromControl ("Z1").has_value(), "Q control nibble and SCMS in the PQ C1 field");
        check (cd::normaliseUpc ("0 12345 67890 5") == "0012345678905" && cd::upcCheckDigitOk ("0012345678905") && ! cd::upcCheckDigitOk ("0012345678904"),
               "UPC-A becomes EAN-13; check digit verified");
        check (cd::normaliseIsrc ("us-abc-12-34567") == "USABC1234567" && cd::isValidIsrc ("USABC1234567") && ! cd::isValidIsrc ("USABC123456"),
               "ISRC normalised and checked");
    }

    // golden filesets
    const auto fixtures = juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/fixtures/ddp");
    int done = 0, passed = 0;
    for (auto& caseDir : fixtures.findChildFiles (juce::File::findDirectories, false))
    {
        const auto args = juce::StringArray::fromTokens (caseDir.getChildFile ("run.args").loadFileAsString().trim(), " ", "\"");
        if (args.isEmpty()) continue;
        const int frames = args[0].getIntValue();
        cd::Disc disc = parseCue (caseDir.getChildFile ("input.cue"));
        // cue2ddp prepends a 2 s pregap when track 1 has no INDEX 00
        int prepend = 0;
        if (! disc.tracks.empty() && ! disc.tracks.front().pregap)
        {
            prepend = cd::minFirstPregap;
            for (auto& t : disc.tracks)
            {
                if (t.pregap) *t.pregap += prepend;
                for (auto& i : t.indexes) i += prepend;
            }
            disc.tracks.front().pregap = 0;
        }
        disc.leadOut = frames + prepend;
        cd::WriteOptions o;
        o.pqName = "SD";
        o.cdText = args.contains ("-t");
        o.imageCue = args.contains ("-c");
        if (const int m = args.indexOf ("-m"); m >= 0) disc.masterId = args[m + 1];
        if (! o.cdText) for (auto& t : disc.tracks) t.text = {};
        if (! o.cdText) disc.text = {};

        const auto out = dir.getChildFile ("ddp-" + caseDir.getFileName());
        out.deleteRecursively();
        PatternPull pull { (juce::int64) prepend * cd::samplesPerFrame };
        const auto res = cd::writeFileset (disc, out, std::ref (pull), o);
        ++done;
        juce::String why;
        bool ok = res.ok();
        if (! ok) why = res.error;
        for (auto& expected : caseDir.getChildFile ("out").findChildFiles (juce::File::findFiles, false))
            if (ok && ! sameBytes (out.getChildFile (expected.getFileName()), expected, why)) ok = false;

        // read it back: the same disc, and every checksum verifies
        if (ok)
        {
            auto back = cd::readFileset (out, true);
            if (! back.ok()) { ok = false; why = "reader: " + back.error; }
            else if (! (back.disc == disc)) { ok = false; why = "reader: the disc read back differs"; }
            else if (! back.checksumsOk()) { ok = false; why = "reader: checksums don't verify"; }
        }
        if (ok) ++passed;
        else check (false, "DDP " + caseDir.getFileName() + ": " + why);
        out.deleteRecursively();
    }
    check (done >= 19 && passed == done, "DDP filesets byte-identical to the reference for " + juce::String (passed) + " of " + juce::String (done)
                                         + " cases (DDPID, DDPMS, PQ, CD-Text, IMAGE.cue, MD5 and CRC-32 of the image)");

    // CD-Text decodes back from the reference packs
    {
        juce::MemoryBlock packs;
        fixtures.getChildFile ("091-cdtext-extended/out/CDTEXT.BIN").loadFileAsData (packs);
        cd::Disc d;
        d.tracks.resize (2);
        int bad = -1;
        const bool found = cd::cdtext::decode (packs, d, &bad);
        check (found && bad == 0 && d.text[cd::title] == "Disc Title" && d.text[cd::message] == "Disc Message"
               && d.tracks[0].text[cd::arranger] == "Arranger One" && d.tracks[1].text[cd::performer] == "Performer Two"
               && d.tracks[0].text[cd::performer].isEmpty(), "CD-Text packs decode (CRCs, all six text types, empty strings)");
        packs.reset();
        fixtures.getChildFile ("031-latin1-cdtext/out/CDTEXT.BIN").loadFileAsData (packs);
        cd::Disc l;
        l.tracks.resize (1);
        cd::cdtext::decode (packs, l);
        check (l.text[cd::title] == juce::String (juce::CharPointer_UTF8 ("Caf\xc3\xa9 D\xc3\xa9j\xc3\xa0 Vu")) && l.tracks[0].text[cd::title] == juce::String (juce::CharPointer_UTF8 ("\xc3\x9c" "ber")),
               "CD-Text carries ISO 8859-1 accents");
    }

    // validation
    {
        auto good = [] {
            cd::Disc d;
            cd::Track a; a.pregap = 0; a.indexes = { 150 };
            cd::Track b; b.indexes = { 150 + 75 * 30 };
            d.tracks = { a, b };
            d.leadOut = 150 + 75 * 60;
            return d;
        };
        check (! cd::hasErrors (cd::validate (good())), "A plain two-track disc passes the Red Book checks");
        auto errorsFor = [&] (std::function<void (cd::Disc&)> change, const juce::String& needle)
        {
            auto d = good();
            change (d);
            for (auto& i : cd::validate (d)) if (i.level == cd::Issue::error && i.message.containsIgnoreCase (needle)) return true;
            return false;
        };
        check (errorsFor ([] (cd::Disc& d) { d.tracks[0].indexes = { 100 }; }, "2 seconds"), "Track 1 pregap under 2 s is refused");
        check (errorsFor ([] (cd::Disc& d) { d.tracks[1].indexes = { d.leadOut - 200 }; }, "4 seconds"), "A track under 4 s is refused");
        check (errorsFor ([] (cd::Disc& d) { d.tracks[1].flags.dcp = d.tracks[1].flags.scms = true; }, "exclude"), "DCP with SCMS is refused");
        check (errorsFor ([] (cd::Disc& d) { d.tracks[1].isrc = "US123"; }, "ISRC"), "A malformed ISRC is refused");
        check (errorsFor ([] (cd::Disc& d) { d.upc = "12345"; }, "UPC"), "A short UPC is refused");
        check (errorsFor ([] (cd::Disc& d) { d.masterId = juce::String::repeatedString ("x", 49); }, "48"), "A master ID over 48 characters is refused");
        check (errorsFor ([] (cd::Disc& d) { d.tracks[1].indexes.push_back (d.leadOut); }, "past the end"), "An index at the lead-out is refused");
        check (errorsFor ([] (cd::Disc& d) { d.tracks[1].pregap = 100; }, "order"), "A pregap reaching into the previous track is refused");
        check (errorsFor ([] (cd::Disc& d) { d.leadOut = cd::maxFrames + 10; }, "99:59:74"), "A program past 99:59:74 is refused");
        check (errorsFor ([] (cd::Disc& d) { d.tracks[0].text[cd::title] = juce::String (juce::CharPointer_UTF8 ("\xe6\x97\xa5\xe6\x9c\xac")); }, "8859"),
               "CD-Text outside ISO 8859-1 is refused");
        check (errorsFor ([] (cd::Disc& d) { for (auto& t : d.tracks) t.text[cd::title] = juce::String::repeatedString ("long title ", 200); }, "256"),
               "CD-Text over 256 packs is refused");
        auto d = good();
        d.upc = "0012345678904";
        bool warned = false;
        for (auto& i : cd::validate (d)) warned = warned || (i.level == cd::Issue::warning && i.message.contains ("check digit"));
        check (warned && ! cd::hasErrors (cd::validate (d)), "A wrong EAN check digit only warns");
    }

    // writer extras: PQ sheet, PQDESCR name, refusing an invalid disc
    {
        cd::Disc d;
        cd::Track a; a.pregap = 0; a.indexes = { 150, 600 }; a.isrc = "USABC2600001"; a.text[cd::title] = "First";
        cd::Track b; b.pregap = 150 + 75 * 20; b.indexes = { 150 + 75 * 22 }; b.flags.pre = true; b.text[cd::title] = "Second & last";
        d.tracks = { a, b };
        d.leadOut = 150 + 75 * 40;
        d.upc = "0012345678905";
        d.masterId = "TONKORI TEST";
        d.text[cd::title] = "Album";
        cd::WriteOptions o;
        o.pqSheetTitle = "Album";
        o.imageCue = true;
        const auto out = dir.getChildFile ("ddp-extras");
        out.deleteRecursively();
        PatternPull pull;
        auto res = cd::writeFileset (d, out, std::ref (pull), o);
        const auto sheet = out.getChildFile ("PQ Sheet.html").loadFileAsString();
        if (const auto shots = juce::SystemStats::getEnvironmentVariable ("TONKORI_FX_SHOTS", {}); shots.isNotEmpty())
            out.getChildFile ("PQ Sheet.html").copyFileTo (juce::File (shots).getChildFile ("pq-sheet.html"));
        check (res.ok() && out.getChildFile ("PQDESCR").existsAsFile() && res.sums.size() == 5 && sheet.contains ("USABC2600001")
               && sheet.contains ("Second &amp; last") && sheet.contains (res.sums.back().md5) && sheet.contains ("00:22:00"),
               "PQ sheet lists indexes, ISRC, text and the image checksum");
        auto back = cd::readFileset (out.getChildFile ("DDPMS"), true);
        check (back.ok() && back.disc == d && back.checksumsOk() && back.pqName == "PQDESCR", "A PQDESCR fileset reads back from any file in its folder");

        // a corrupted image is caught by the checksums
        {
            juce::FileOutputStream s (out.getChildFile ("IMAGE.DAT"));
            s.setPosition (100000);
            s.writeByte (0x55);
        }
        auto bad = cd::readFileset (out, true);
        bool imageFlagged = false;
        for (auto& c : bad.checks) if (c.name == "IMAGE.DAT") imageFlagged = ! c.ok;
        check (bad.ok() && ! bad.checksumsOk() && imageFlagged, "A changed byte in IMAGE.DAT fails verification");

        // image reader
        cd::ImageReader ir (out.getChildFile ("IMAGE.DAT"));
        std::vector<juce::int16> buf (8);
        ir.read ((juce::int64) d.leadOut * cd::samplesPerFrame - 2, buf.data(), 4);
        check (ir.numFrames() == (juce::int64) d.leadOut * cd::samplesPerFrame && buf[4] == 0 && buf[7] == 0, "Image reader pads past the end");

        auto broken = d;
        broken.tracks[1].indexes = { d.leadOut - 10 };
        PatternPull pull2;
        check (! cd::writeFileset (broken, dir.getChildFile ("ddp-broken"), std::ref (pull2), o).ok(), "The writer refuses a disc that breaks the Red Book");
        out.deleteRecursively();
        dir.getChildFile ("ddp-broken").deleteRecursively();

        // cue sheet for a WAV
        const auto cue = cd::cueSheet (d, "Album.wav", "WAVE");
        const auto cueText = cd::fromLatin1 (cue.getData(), cue.getSize());
        check (cueText.startsWith ("CATALOG 0012345678905\nTITLE \"Album\"\nFILE \"Album.wav\" WAVE\n") && cueText.contains ("    FLAGS PRE\n")
               && cueText.contains ("    INDEX 00 00:22:00\n    INDEX 01 00:24:00\n"), "Cue sheet for cue + WAV export");
    }
}

static void cdSrcImageTests (te::Engine& engine, const juce::File& dir)
{
    namespace cd = tonkori::cd;
    using namespace cdt;

    // sample-rate conversion
    {
        auto y = resampleTone (48000, 44100, 997.0, 1.0);
        check (y.size() == 44100, "48 -> 44.1 kHz gives the exact output length (" + juce::String ((int) y.size()) + ")");
        const double err = sineErrorDb (y, 997.0, 44100.0, 0.5, 2000, 42000);
        check (err < -120.0, "48 -> 44.1 kHz: 997 Hz tone error " + juce::String (err, 1) + " dB (< -120, no delay, no drift)");
        auto up = resampleTone (44100, 48000, 997.0, 1.0);
        const double errUp = sineErrorDb (up, 997.0, 48000.0, 0.5, 2000, 46000);
        check (errUp < -120.0, "44.1 -> 48 kHz: 997 Hz tone error " + juce::String (errUp, 1) + " dB");
        auto hi = resampleTone (96000, 44100, 1000.0, 1.0);
        check (sineErrorDb (hi, 1000.0, 44100.0, 0.5, 2000, 42000) < -120.0, "96 -> 44.1 kHz: 1 kHz tone exact to -120 dB");
        auto top = resampleTone (48000, 44100, 19500.0, 1.0);
        const double topDb = rmsDb (top, 4000, 40000) - 20.0 * std::log10 (0.5 / std::sqrt (2.0));
        check (std::abs (topDb) < 0.01, "19.5 kHz passes at " + juce::String (topDb, 4) + " dB (flat to 20 kHz)");
        auto alias = resampleTone (48000, 44100, 23000.0, 1.0);
        const double aliasDb = rmsDb (alias, 4000, 40000) - 20.0 * std::log10 (0.5 / std::sqrt (2.0));
        check (aliasDb < -120.0, "23 kHz (above 22.05 kHz) is removed: " + juce::String (aliasDb, 1) + " dB");
        auto same = resampleTone (44100, 44100, 1000.0, 0.2);
        check (same.size() == 8820 && sineErrorDb (same, 1000.0, 44100.0, 0.5, 0, same.size()) < -130.0, "Same rate passes through exactly");
    }

    // the 16-bit CD image from a 48 kHz render
    {
        const auto render = dir.getChildFile ("cd-render-48k.wav");
        {
            render.deleteFile();
            juce::WavAudioFormat wav;
            auto os = render.createOutputStream();
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000.0, 2, 32, {}, 0));
            os.release();
            juce::AudioBuffer<float> b (2, 48000 * 3);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float v = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / 48000.0);
                b.setSample (0, i, v);
                b.setSample (1, i, -v);
            }
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        tonkori::cdimage::Spec spec;
        spec.floatRender = render;
        spec.leadSilence = 2 * 44100;
        spec.totalFrames = (juce::int64) (2 + 3 + 1) * 75 * cd::samplesPerFrame;     // 2 s pregap, 3 s audio, 1 s pad
        spec.shape = tonkori::dither::Shape::flat;
        const auto wav = dir.getChildFile ("cd-image.wav");
        juce::String error;
        const bool built = tonkori::cdimage::build (spec, wav, engine.getAudioFileFormatManager().readFormatManager, {}, error);
        tonkori::cdimage::WavPull pull (wav);
        check (built && pull.isOpen() && pull.numFrames() == spec.totalFrames, "CD image WAV is exactly the disc length (" + error + ")");
        std::vector<juce::int16> pcm ((size_t) spec.totalFrames * 2);
        pull (pcm.data(), (int) spec.totalFrames);
        bool leadZero = true;
        for (int i = 0; i < 2 * 44100 * 2; ++i) leadZero = leadZero && pcm[(size_t) i] == 0;
        bool tailZero = true;
        for (juce::int64 i = (juce::int64) (5.2 * 44100) * 2; i < spec.totalFrames * 2; ++i) tailZero = tailZero && pcm[(size_t) i] == 0;
        std::vector<float> l;
        for (int i = 2 * 44100; i < 5 * 44100; ++i) l.push_back (pcm[(size_t) i * 2] / 32768.0f);
        const double err = sineErrorDb (l, 1000.0, 44100.0, 0.25, 2000, 120000);
        bool antiphase = true;
        for (int i = 3 * 44100; i < 3 * 44100 + 1000; ++i) antiphase = antiphase && std::abs (pcm[(size_t) i * 2] + pcm[(size_t) i * 2 + 1]) <= 3;
        check (leadZero && tailZero, "Pregap and padding are digital silence");
        check (err < -80.0 && err > -100.0 && antiphase, "48 kHz render converted and dithered to 16 bits: error " + juce::String (err, 1)
                                                        + " dB (TPDF level), channels kept apart");

        // the DDP of that image matches its WAV byte for byte
        cd::Disc d;
        cd::Track t; t.pregap = 0; t.indexes = { 150 };
        d.tracks = { t };
        d.leadOut = 6 * 75;
        tonkori::cdimage::WavPull again (wav);
        const auto out = dir.getChildFile ("ddp-from-wav");
        auto res = cd::writeFileset (d, out, std::ref (again), {});
        juce::MemoryBlock img, src;
        out.getChildFile ("IMAGE.DAT").loadFileAsData (img);
        wav.loadFileAsData (src);
        check (res.ok() && img.getSize() == src.getSize() - 44 && std::memcmp (img.getData(), static_cast<const char*> (src.getData()) + 44, img.getSize()) == 0,
               "IMAGE.DAT is the WAV's data chunk");
        out.deleteRecursively();
        render.deleteFile();
        wav.deleteFile();
    }
}

#include "model/CdLayout.h"
#include "ui/CdWindow.h"
#include "ui/CdStrip.h"

static void cdLayoutTests (te::Engine& engine, const juce::File& dir)
{
    namespace cd = tonkori::cd;
    namespace cl = tonkori::cdlayout;
    const double rate = 48000.0;

    // four clips: A, B (a click on its first sample), C just after B (the same song), D
    auto tone = [&] (const juce::String& name, double seconds, double hz, bool click)
    {
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float v = (float) (0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / rate));
            if (click) v = i == 0 ? 0.9f : (i < (int) (0.5 * rate) ? 0.0f : v);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        auto f = dir.getChildFile ("cd-" + name + ".wav");
        writeWav (f, b, rate, 32);
        return f;
    };
    auto edit = te::createEmptyEdit (engine, dir.getChildFile ("cd-layout.tracktionedit"));
    edit->ensureNumberOfAudioTracks (1);
    tonkori::EngineProfile::applyToEdit (*edit);
    te::EditFileOperations (*edit).save (true, true, false);
    auto* track = te::getAudioTracks (*edit).getFirst();
    auto place = [&] (const juce::File& f, double at, double len)
    {
        track->insertWaveClip (f.getFileNameWithoutExtension(), f, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at + len) }, {} }, false);
    };
    place (tone ("a", 10.0, 500, false), 1.0, 10.0);
    place (tone ("b", 10.0, 700, true), 13.0, 10.0);
    place (tone ("c", 4.8, 300, false), 23.2, 4.8);
    place (tone ("d", 10.0, 900, false), 30.0, 10.0);

    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("CD tracks from clips");
    const int n = cl::tracksFromClips (*edit, te::getAllTracks (*edit));
    auto m = cl::map (*edit);
    const auto& d = m.disc;
    check (n == 3 && d.tracks.size() == 3, "Tracks from clips: clips 0.2 s apart are one song (" + juce::String (n) + " tracks)");
    if (d.tracks.size() == 3)
        check (d.tracks[0].start() == 150 && d.tracks[0].first() == 0 && d.tracks[1].start() == 1050 && d.tracks[1].first() == 915
               && d.tracks[2].start() == 2325 && d.tracks[2].first() == 2190 && d.leadOut == 3090,
               "Each track starts 0.2 s before its audio; the silence before is its pause; frames counted from track 1's 2 s pregap");
    check (std::abs (m.origin + 1.2) < 1e-9 && m.renderStart == 0.0 && m.leadSilence == 52920 && ! cd::hasErrors (cd::validate (d)),
           "The disc starts 1.2 s before the session: rendered from 0 with 1.2 s of silence first");

    um.undo();
    check (cl::read (*edit).tracks.empty(), "Undo removes the CD tracks");
    um.redo();
    check (cl::read (*edit).tracks.size() == 3, "Redo brings them back");

    // text, ISRC and indexes map through
    {
        auto data = cl::read (*edit);
        um.beginNewTransaction ("text");
        cl::setText (*edit, data.tracks[1].state, cd::title, "Second");
        data.tracks[1].state.setProperty (cl::ids::isrc, "us-abc-26-00002", &um);
        cl::addIndex (*edit, data.tracks[2].state, 35.0);
        auto mm = cl::map (*edit);
        check (mm.disc.tracks[1].text[cd::title] == "Second" && mm.disc.tracks[1].isrc == "USABC2600002"
               && mm.disc.tracks[2].indexes.size() == 2 && mm.disc.tracks[2].indexes[1] == cd::framesPerSecond * 36 + 15,
               "CD-Text, ISRC (normalised) and index 02 map to the disc");
        um.undo();
    }

    // end to end: render at 48 kHz, CD image at 44.1 kHz, DDP; the click lands on its frame-exact sample
    {
        m = cl::map (*edit);
        auto render = renderEdit (engine, *edit, dir.getChildFile ("cd-layout-render.wav"), rate, m.end);
        juce::ignoreUnused (render);
        tonkori::cdimage::Spec spec;
        spec.floatRender = dir.getChildFile ("cd-layout-render.wav");
        spec.leadSilence = m.leadSilence;
        spec.totalFrames = m.totalFrames();
        spec.shape = tonkori::dither::Shape::none;
        const auto wav = dir.getChildFile ("cd-layout-image.wav");
        juce::String err;
        const bool built = tonkori::cdimage::build (spec, wav, engine.getAudioFileFormatManager().readFormatManager, {}, err);
        tonkori::cdimage::WavPull pull (wav);
        std::vector<juce::int16> pcm ((size_t) spec.totalFrames * 2);
        pull (pcm.data(), (int) spec.totalFrames);
        const juce::int64 expected = (juce::int64) std::llround ((13.0 - m.origin) * 44100.0);     // 626220
        juce::int64 peakAt = -1;
        int peak = 0;
        for (juce::int64 i = expected - 400; i < expected + 400; ++i)
            if (std::abs ((int) pcm[(size_t) i * 2]) > peak) { peak = std::abs ((int) pcm[(size_t) i * 2]); peakAt = i; }
        check (built && peakAt == expected && peak > 20000, "A click at 13.000 s lands on image sample " + juce::String (peakAt) + " (expected "
                                                            + juce::String (expected) + "): render, 48 to 44.1 kHz and layout are sample-aligned");
        bool silentLead = true;
        for (juce::int64 i = 0; i < m.leadSilence * 2; ++i) silentLead = silentLead && pcm[(size_t) i] == 0;
        check (silentLead, "The 1.2 s before the session is digital silence");

        tonkori::cdimage::WavPull again (wav);
        const auto out = dir.getChildFile ("cd-layout-ddp");
        out.deleteRecursively();
        auto res = cd::writeFileset (m.disc, out, std::ref (again), {});
        auto back = cd::readFileset (out, true);
        check (res.ok() && back.ok() && back.disc == m.disc && back.checksumsOk(), "The session's CD layout exports as a DDP that reads back identical");
        out.deleteRecursively();
        wav.deleteFile();
        dir.getChildFile ("cd-layout-render.wav").deleteFile();
    }

    // a disc that starts later in the session: no lead silence
    {
        um.beginNewTransaction ("later");
        cl::clear (*edit);
        cl::addTrack (*edit, 10.0, cl::firstPregap);
        cl::addTrack (*edit, 20.0, 0.0);
        auto later = cl::map (*edit);
        check (std::abs (later.origin - 8.0) < 1e-9 && later.renderStart == 8.0 && later.leadSilence == 0 && later.disc.tracks[1].start() == 900
               && ! later.disc.tracks[1].pregap.has_value(), "A disc starting at 8 s renders from there; a track without a pause has no index 00");
    }

    // markers
    {
        um.beginNewTransaction ("markers");
        edit->ensureMarkerTrack();
        auto& mm = edit->getMarkerManager();
        if (auto a = mm.createMarker (mm.getNextUniqueID(), te::TimePosition::fromSeconds (5.0), {}, nullptr)) a->setName ("Intro");
        if (auto b = mm.createMarker (mm.getNextUniqueID(), te::TimePosition::fromSeconds (20.0), {}, nullptr)) b->setName ("Marker 2");
        const int k = cl::tracksFromMarkers (*edit);
        auto data = cl::read (*edit);
        check (k == 2 && data.tracks.size() == 2 && std::abs (data.tracks[0].start - 5.0) < 1e-9 && data.tracks[0].text[cd::title] == "Intro"
               && data.tracks[1].text[cd::title].isEmpty() && data.tracks[0].pregap == cl::firstPregap,
               "Tracks from markers: one per marker, names become titles (default names don't)");
    }

    // the CD strip and the CD / DDP window (screenshots with TONKORI_FX_SHOTS=folder)
    {
        um.beginNewTransaction ("shots");
        cl::tracksFromClips (*edit, te::getAllTracks (*edit));
        auto data = cl::read (*edit);
        const char* titles[] = { "Morning Tide", "Baie Sainte-Marie", "Low Water" };
        for (size_t i = 0; i < data.tracks.size(); ++i)
        {
            cl::setText (*edit, data.tracks[i].state, cd::title, titles[i % 3]);
            cl::setText (*edit, data.tracks[i].state, cd::performer, "Tonkori Ensemble");
            data.tracks[i].state.setProperty (cl::ids::isrc, "CAT0K26000" + juce::String ((int) i + 1).paddedLeft ('0', 2), &um);
        }
        cl::addIndex (*edit, data.tracks[2].state, 35.0);
        auto root = cl::getOrCreate (*edit);
        root.setProperty (cl::ids::upc, "0012345678905", &um);
        root.setProperty (cl::ids::text (cd::title), "Tides", &um);
        root.setProperty (cl::ids::text (cd::performer), "Tonkori Ensemble", &um);

        te::SelectionManager sm (engine);
        tonkori::ui::ViewState vs (*edit, sm);
        vs.viewStart = 0.0;
        vs.pixelsPerSecond = 1400.0 / 44.0;
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        juce::Image strip (juce::Image::ARGB, 1400, tonkori::ui::CdStrip::height, true);
        {
            juce::Graphics g (strip);
            tonkori::ui::CdStrip cs (vs);
            cs.paint (g, strip.getBounds().toFloat());
        }
        auto window = std::make_unique<tonkori::ui::CdWindowContent> (*edit, vs);
        window->showTrack (1);
        const auto shotsDir = juce::SystemStats::getEnvironmentVariable ("TONKORI_FX_SHOTS", {});
        if (shotsDir.isNotEmpty())
        {
            juce::File shots (shotsDir);
            shots.createDirectory();
            auto save = [&] (const juce::Image& img, const juce::String& name)
            {
                juce::FileOutputStream os (shots.getChildFile (name));
                os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
            };
            save (strip, "cd-strip.png");
            save (window->createComponentSnapshot (window->getLocalBounds()), "cd-window.png");
        }
        check (strip.isValid() && window->getWidth() > 900, "CD strip paints and the CD / DDP window opens on a layout");
        window = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        um.undo();
    }

    // saved with the session
    {
        te::EditFileOperations (*edit).save (true, true, false);
        auto file = edit->editFileRetriever();
        auto reloaded = te::loadEditFromFile (engine, file);
        check (reloaded != nullptr && cl::read (*reloaded).tracks.size() == 2, "The CD layout is saved with the session");
    }
}

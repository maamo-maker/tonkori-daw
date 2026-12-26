// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 9 (Build 55): ambisonics, ambiX to third order and B-format files.
// Written before the code, as docs/DESIGN-IMMERSIVE.md section 4 lists phase 9's tests; EAR's spherical harmonics and HOA
// decoders (tools/ear-oracle/gen_hoa_vectors.py, in tests/immersive/) are the oracle.

#include "../src/immersive/Ambisonics.h"
#include "../src/immersive/BFormatFile.h"
#include "AllocationCounter.h"
#include <thread>

namespace ambisonicstest
{
    namespace im = tonkori::immersive;
    namespace am = tonkori::immersive::ambi;
    namespace bf = tonkori::immersive::bformat;

    inline juce::File vectors (const juce::String& name) { return juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/immersive/" + name); }

    inline void harmonicTests()
    {
        juce::StringArray lines;
        vectors ("hoa-sh.txt").readLines (lines);
        int count = 0;
        double worst = 0;
        juce::String where;
        for (auto& line : lines)
        {
            if (line.startsWith ("#") || line.trim().isEmpty()) continue;
            const auto in = juce::StringArray::fromTokens (line.upToFirstOccurrenceOf (":", false, false).trim(), " ", "");
            const auto ear = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", "");
            const int n = in[0].getIntValue(), m = in[1].getIntValue();
            const double az = juce::degreesToRadians (in[2].getDoubleValue()), el = juce::degreesToRadians (in[3].getDoubleValue());
            const am::Norm norms[] { am::Norm::sn3d, am::Norm::n3d, am::Norm::fuma };
            for (int k = 0; k < 3; ++k)
            {
                const double d = std::abs (am::sphericalHarmonic (n, m, az, el, norms[k]) - ear[k].getDoubleValue());
                if (! (d <= worst)) { worst = std::isfinite (d) ? d : 1.0; where = line; }
            }
            ++count;
        }
        check (count == 400 && worst <= 1e-12, "Ambisonics: spherical harmonics to third order in SN3D, N3D and FuMa equal EAR's at " + juce::String (count)
                                                  + " directions within 1e-12 (worst " + juce::String (worst, 15) + (where.isEmpty() ? juce::String() : " at " + where.substring (0, 40)) + ")");

        // encoding is ambiX: ACN order, SN3D, W at 1
        double g[16];
        am::encode (30.0, 10.0, 3, g);
        bool acn = std::abs (g[0] - 1.0) < 1e-15;
        for (int c = 1; c < 16; ++c)
        {
            int n, m;
            am::acnToDegree (c, n, m);
            acn = acn && std::abs (g[c] - am::sphericalHarmonic (n, m, juce::degreesToRadians (30.0), juce::degreesToRadians (10.0), am::Norm::sn3d)) < 1e-15;
        }
        check (acn && am::channelsForOrder (3) == 16 && am::orderForChannels (9) == 2 && am::orderForChannels (6) == -1,
               "Ambisonics: a source encodes to ambiX (ACN order, SN3D, W = 1); 16 channels are third order, 9 second, 6 no full order");
    }

    inline void decoderTests()
    {
        const char* layouts[] { "2.0", "5.1", "5.1.4", "7.1.4", "9.1.4", "22.2" };
        int matrices = 0;
        double worst = 0;
        juce::String where;
        for (auto* id : layouts)
        {
            juce::StringArray lines;
            vectors ("hoa-" + juce::String (id) + ".txt").readLines (lines);
            const auto& layout = im::preset (id);
            for (auto& line : lines)
            {
                if (line.startsWith ("#") || line.trim().isEmpty()) continue;
                const auto head = juce::StringArray::fromTokens (line.upToFirstOccurrenceOf (":", false, false).trim(), " ", "");
                const auto ear = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", "");
                const int order = head[0].getIntValue();
                const auto norm = head[1] == "N3D" ? am::Norm::n3d : (head[1] == "FuMa" ? am::Norm::fuma : am::Norm::sn3d);
                const am::Decoder d (layout, order, norm);
                const int ins = am::channelsForOrder (order);
                double diff = (ear.size() == d.outputs() * ins && d.inputs() == ins) ? 0.0 : 1.0;
                for (int o = 0; o < d.outputs() && diff < 1.0; ++o)
                    for (int i = 0; i < ins; ++i)
                        diff = std::max (diff, std::abs (d.gain (o, i) - ear[o * ins + i].getDoubleValue()));
                if (! (diff <= worst)) { worst = std::isfinite (diff) ? diff : 1.0; where = juce::String (id) + " order " + head[0] + " " + head[1]; }
                ++matrices;
            }
        }
        check (matrices == 54 && worst <= 1e-4, "Ambisonics: AllRAD decoders to 2.0, 5.1, 5.1.4, 7.1.4, 9.1.4 and 22.2, orders 1 to 3, SN3D, N3D and FuMa, equal EAR's within 1e-4 ("
                                                    + juce::String (matrices) + " matrices, worst " + juce::String (worst, 8) + (where.isEmpty() ? juce::String() : " at " + where) + ")");

        // a plane wave from 12 directions, third order, decoded to 7.1.4: loudest at the speaker nearest each, within 20 degrees
        const auto& layout = im::preset ("7.1.4");
        const am::Decoder d (layout, 3);
        const double dirs[12][2] { { 25, 5 }, { -35, -5 }, { 8, 3 }, { 100, 8 }, { -80, -6 }, { 140, 4 }, { -128, 6 },
                                   { 50, 35 }, { -40, 28 }, { 125, 33 }, { -140, 38 }, { -95, 2 } };
        int right = 0;
        juce::String wrong;
        for (auto& dir : dirs)
        {
            double enc[16];
            am::encode (dir[0], dir[1], 3, enc);
            int loudest = -1, nearest = -1;
            double best = -1, nearestAngle = 1e9;
            for (int o = 0; o < d.outputs(); ++o)
            {
                const auto& s = layout.speakers[(size_t) o];
                if (s.lfe) continue;
                double v = 0;
                for (int i = 0; i < 16; ++i) v += d.gain (o, i) * enc[i];
                if (std::abs (v) > best) { best = std::abs (v); loudest = o; }
                const auto a = tonkori::immersive::render::cart (dir[0], dir[1], 1), b = tonkori::immersive::render::cart (s.azimuth, s.elevation, 1);
                const double angle = juce::radiansToDegrees (std::acos (std::clamp (tonkori::immersive::render::dot (a, b), -1.0, 1.0)));
                if (angle < nearestAngle) { nearestAngle = angle; nearest = o; }
            }
            if (loudest == nearest && nearestAngle <= 20.0) ++right;
            else if (wrong.isEmpty()) wrong = "(" + juce::String (dir[0]) + ", " + juce::String (dir[1]) + ") loudest " + layout.speakers[(size_t) juce::jmax (0, loudest)].label
                                              + ", nearest " + layout.speakers[(size_t) juce::jmax (0, nearest)].label;
        }
        check (right == 12, "Ambisonics: plane waves from 12 directions, third order, decoded to 7.1.4 peak at the speaker nearest each, within 20 degrees ("
                                + juce::String (right) + " of 12" + (wrong.isEmpty() ? juce::String() : "; " + wrong) + ")");

        // the decoder on the audio thread: a minute of third order to 22.2 at 64 samples, no allocation
        const am::Decoder big (im::preset ("22.2"), 3);
        std::vector<std::vector<float>> in (16, std::vector<float> (64));
        std::vector<std::vector<double>> bus ((size_t) big.outputs(), std::vector<double> (64));
        std::vector<const float*> ip; std::vector<double*> bp;
        for (auto& c : in) ip.push_back (c.data());
        for (auto& b : bus) bp.push_back (b.data());
        long allocations = -1;
        double peak = 0;
        std::thread audio ([&]
        {
            const long before = tonkori::testalloc::count.load();
            {
                tonkori::testalloc::Scope counting;
                double ph = 0, enc[16];
                for (int b = 0; b < 45000; ++b)
                {
                    am::encode (std::fmod (b * 0.01, 360.0) - 180.0, 20.0 * std::sin (b * 0.001), 3, enc);
                    for (int i = 0; i < 64; ++i) { const float s = (float) (0.25 * std::sin (ph)); ph += 0.13; for (int c = 0; c < 16; ++c) in[(size_t) c][(size_t) i] = (float) (s * enc[c]); }
                    for (auto* p : bp) std::fill (p, p + 64, 0.0);
                    big.process (ip.data(), 64, bp.data());
                    for (auto* p : bp) for (int i = 0; i < 64; ++i) peak = std::max (peak, std::abs (p[i]));
                }
            }
            allocations = tonkori::testalloc::count.load() - before;
        });
        audio.join();
        check (allocations == 0 && peak > 0.01 && std::isfinite (peak), "Ambisonics: a minute of third-order decoding to 22.2 at 64 samples, zero allocations on the audio thread ("
                                                                            + juce::String (allocations) + " allocations)");
    }

    //==============================================================================
    /** order-N ambiX test signal: every channel different. */
    inline juce::AudioBuffer<float> signal (int order, int samples)
    {
        const int ch = am::channelsForOrder (order);
        juce::AudioBuffer<float> b (ch, samples);
        juce::Random r (1234 + order);
        double enc[16];
        for (int i = 0; i < samples; ++i)
        {
            am::encode (-180.0 + 360.0 * i / samples, 60.0 * std::sin (i * 0.002), order, enc);
            const float s = r.nextFloat() * 1.2f - 0.6f;
            for (int c = 0; c < ch; ++c) b.setSample (c, i, (float) (s * enc[c]) + 0.001f * (float) c);
        }
        return b;
    }

    inline double maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1e9;
        double d = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i) d = std::max (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return d;
    }

    inline void fileTests (const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("ambisonics");
        folder.deleteRecursively();
        folder.createDirectory();

        // ambiX out and in, orders 1 to 3: the same samples, in ACN order, SN3D, and the file says so
        bool same = true, tagged = true;
        juce::String why;
        for (int order = 1; order <= 3; ++order)
        {
            const auto src = signal (order, 4800);
            const auto f = folder.getChildFile ("ambix-" + juce::String (order) + ".wav");
            juce::String error;
            if (! bf::writeAmbiX (f, src, 48000.0, 32, error)) { same = false; why = error; continue; }
            bf::File back;
            if (! bf::read (f, back, error)) { same = false; why = error; continue; }
            same = same && back.order == order && back.sampleRate == 48000.0 && back.source == "ambiX" && maxDiff (src, back.audio) == 0.0;
            // the tags as any reader sees them: ASWG's ambisonic format, channel order and normalisation in iXML
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
            tagged = tagged && r != nullptr && r->metadataValues[juce::WavAudioFormat::aswgAmbisonicFormat] == "ambiX"
                     && r->metadataValues[juce::WavAudioFormat::aswgAmbisonicChnOrder] == "ACN" && r->metadataValues[juce::WavAudioFormat::aswgAmbisonicNorm] == "SN3D";
        }
        check (same && tagged, "Ambisonics: ambiX files of orders 1 to 3 round-trip sample for sample, in ACN order with SN3D, tagged so in iXML" + (why.isEmpty() ? juce::String() : " (" + why + ")"));

        // FuMa (.amb, B-format GUID): written in FuMa's order and weights, read back to ambiX
        const auto src = signal (3, 2400);
        const auto amb = folder.getChildFile ("fuma.amb");
        juce::String error;
        const bool wrote = bf::writeFuMa (amb, src, 48000.0, error);
        juce::AudioBuffer<float> raw;
        double rate = 0;
        bool bformatGuid = false;
        const bool rawRead = wrote && bf::readWavRaw (amb, raw, rate, bformatGuid, error);
        // FuMa channel k holds ACN channel acn[k] times FuMa's weight
        const int acnOf[16] { 0, 3, 1, 2, 6, 7, 5, 8, 4, 12, 13, 11, 14, 10, 15, 9 };
        const double weight[16] { std::sqrt (0.5), 1, 1, 1, 1, 2 / std::sqrt (3.0), 2 / std::sqrt (3.0), 2 / std::sqrt (3.0), 2 / std::sqrt (3.0),
                                  1, std::sqrt (45.0 / 32.0), std::sqrt (45.0 / 32.0), 3 / std::sqrt (5.0), 3 / std::sqrt (5.0), std::sqrt (8.0 / 5.0), std::sqrt (8.0 / 5.0) };
        double fumaDiff = rawRead && raw.getNumChannels() == 16 ? 0.0 : 1.0;
        for (int k = 0; k < 16 && fumaDiff < 1.0; ++k)
            for (int i = 0; i < src.getNumSamples(); ++i)
                fumaDiff = std::max (fumaDiff, std::abs ((double) raw.getSample (k, i) - src.getSample (acnOf[k], i) * weight[k]));
        bf::File back;
        const bool readBack = rawRead && bf::read (amb, back, error);
        const double roundTrip = readBack ? maxDiff (src, back.audio) : 1.0;
        check (wrote && bformatGuid && fumaDiff < 1e-6 && readBack && back.source == "FuMa" && back.order == 3 && roundTrip < 1e-6,
               "Ambisonics: a FuMa .amb file is written with the B-format GUID in FuMa's channel order and weights (W -3 dB) and reads back to ambiX within 1e-6 (FuMa "
                   + juce::String (fumaDiff, 9) + ", round trip " + juce::String (roundTrip, 9) + (error.isEmpty() ? juce::String() : "; " + error) + ")");

        // 24-bit PCM .amb, first order; a plain 9-channel WAV taken as ambiX second order; N3D tags converted; 6 channels refused
        bool others = true;
        juce::String otherWhy;
        {
            const auto first = signal (1, 1000);
            juce::AudioBuffer<float> fuma (4, 1000);
            for (int k = 0; k < 4; ++k) for (int i = 0; i < 1000; ++i) fuma.setSample (k, i, (float) (first.getSample (acnOf[k], i) * weight[k]));
            const auto f24 = folder.getChildFile ("first.amb");
            others = others && bf::writeWavRaw (f24, fuma, 44100.0, 24, true, error);
            bf::File b;
            others = others && bf::read (f24, b, error) && b.order == 1 && b.source == "FuMa" && maxDiff (first, b.audio) < 1e-5;
            if (! others && otherWhy.isEmpty()) otherWhy = "24-bit .amb: " + error;

            const auto second = signal (2, 1000);
            const auto plain = folder.getChildFile ("plain.wav");
            others = others && bf::writeWavRaw (plain, second, 48000.0, 32, false, error) && bf::read (plain, b, error) && b.order == 2 && b.source == "ambiX"
                     && maxDiff (second, b.audio) == 0.0;
            if (! others && otherWhy.isEmpty()) otherWhy = "plain 9-channel WAV: " + error;

            // N3D, tagged as such: the reader scales each order to SN3D
            juce::AudioBuffer<float> n3d (second);
            for (int c = 0; c < 9; ++c) { int n, m; am::acnToDegree (c, n, m); n3d.applyGain (c, 0, 1000, (float) std::sqrt (2.0 * n + 1.0)); }
            const auto nf = folder.getChildFile ("n3d.wav");
            {
                juce::WavAudioFormat wav;
                nf.deleteFile();
                std::unique_ptr<juce::OutputStream> stream (nf.createOutputStream());
                auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (9).withBitsPerSample (32)
                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)
                                .withMetadataValues ({ { juce::WavAudioFormat::aswgAmbisonicFormat, "ambiX" }, { juce::WavAudioFormat::aswgAmbisonicChnOrder, "ACN" },
                                                       { juce::WavAudioFormat::aswgAmbisonicNorm, "N3D" } });
                auto w = stream != nullptr ? wav.createWriterFor (stream, opts) : nullptr;
                others = others && w != nullptr && w->writeFromAudioSampleBuffer (n3d, 0, 1000);
            }
            others = others && bf::read (nf, b, error) && b.order == 2 && maxDiff (second, b.audio) < 1e-5;
            if (! others && otherWhy.isEmpty()) otherWhy = "N3D: " + error;

            juce::AudioBuffer<float> six (6, 100);
            six.clear();
            const auto sf = folder.getChildFile ("six.wav");
            others = others && bf::writeWavRaw (sf, six, 48000.0, 16, false, error) && ! bf::read (sf, b, error) && error.isNotEmpty();
            if (! others && otherWhy.isEmpty()) otherWhy = "6 channels were taken";
        }
        check (others, "Ambisonics: a 24-bit first-order .amb reads as FuMa; a plain 9-channel WAV reads as ambiX second order; an N3D-tagged file reads as SN3D; a 6-channel file is refused with a reason"
                           + (otherWhy.isEmpty() ? juce::String() : " (" + otherWhy + ")"));
        folder.deleteRecursively();
    }

    inline void tests (const juce::File& dir)
    {
        harmonicTests();
        decoderTests();
        fileTests (dir);
    }
}

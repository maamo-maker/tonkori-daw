// Included by EngineSelfTest.cpp after AmbisonicsTests.inc. Tonkori Immersive, group 78 extended (after Build 55): the
// phase 9 extras Build 55 deferred. Written before the code. EAR is the oracle where it has the feature
// (tools/ear-oracle/gen_hoa_extras.py writes tests/immersive/hoa-maxre.txt, hoa-mixed.txt and hoa-nfc.txt):
//
//   1. maxRE weighting on the decoder (off by default, as EAR), within 1e-4: EAR's own at first order; at second and
//      third, EAR's design weighted order by order with EAR's own maxRE coefficients (EAR at 5bb17b4 applies its
//      first-order weight to every order: scenebased/design.py indexes the coefficients by order twice).
//   2. Decoders for FuMa's mixed-order sets (3, 5, 6, 7, 8 and 11 channels): EAR's, designed for the components present.
//   3. Near-field compensation (off by default; EAR has the filters, phase only, 1024 taps): the filters equal EAR's
//      within 1e-6, and the real-time filter gives them back from an impulse, its latency (512) reported, no allocation.
//   4. Mixed-order FuMa .amb files written and read back: the components, their channel order and weights.
//   5. RF64: an .amb past the RIFF limit (4 GB) is written as RF64 with its ds64 chunk and read back; tested with the
//      limit lowered, so the test writes megabytes, not gigabytes.
//   6. In the session: a mixed-order .amb imported is a bed decoded for its components; a bed's maxRE and near-field
//      settings (off by default) are heard, and the near-field filter's latency goes to the engine.

#include "../src/immersive/NearField.h"
#include "../src/immersive/BFormatSession.h"

namespace ambisonicsextrastest
{
    namespace im = tonkori::immersive;
    namespace am = tonkori::immersive::ambi;
    namespace bf = tonkori::immersive::bformat;
    using ambisonicstest::vectors;

    inline am::Norm normOf (const juce::String& s) { return s == "N3D" ? am::Norm::n3d : (s == "FuMa" ? am::Norm::fuma : am::Norm::sn3d); }

    /** The largest difference between a decoder and EAR's row-major matrix (1 when the shapes differ). */
    inline double differs (const am::Decoder& d, const juce::StringArray& ear)
    {
        const int ins = d.inputs();
        if (ear.size() != d.outputs() * ins) return 1.0;
        double diff = 0;
        for (int o = 0; o < d.outputs(); ++o)
            for (int i = 0; i < ins; ++i) diff = std::max (diff, std::abs (d.gain (o, i) - ear[o * ins + i].getDoubleValue()));
        return std::isfinite (diff) ? diff : 1.0;
    }

    inline void decoderTests()
    {
        // 1. maxRE
        {
            juce::StringArray lines;
            vectors ("hoa-maxre.txt").readLines (lines);
            int matrices = 0;
            double worst = 0;
            juce::String where;
            for (auto& line : lines)
            {
                if (line.startsWith ("#") || line.trim().isEmpty()) continue;
                const auto head = juce::StringArray::fromTokens (line.upToFirstOccurrenceOf (":", false, false).trim(), " ", "");
                const auto ear = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", "");
                am::DecoderOptions opts;
                opts.maxRE = true;
                const am::Decoder d (im::preset (head[0]), head[1].getIntValue(), normOf (head[2]), opts);
                const double diff = differs (d, ear);
                if (diff > worst) { worst = diff; where = head.joinIntoString (" "); }
                ++matrices;
            }
            // off by default: the plain decoder is not the maxRE one
            am::DecoderOptions on;
            on.maxRE = true;
            const am::Decoder plain (im::preset ("7.1.4"), 3), weighted (im::preset ("7.1.4"), 3, am::Norm::sn3d, on);
            double apart = 0;
            for (int o = 0; o < plain.outputs(); ++o) for (int i = 0; i < plain.inputs(); ++i) apart = std::max (apart, std::abs (plain.gain (o, i) - weighted.gain (o, i)));
            const auto w = am::maxReWeights (3);
            check (matrices == 27 && worst <= 1e-4 && apart > 1e-3 && w.size() == 4 && std::abs (w[0] - 1.0) < 1e-12 && std::abs (w[1] - 0.86095077) < 1e-7,
                   "Ambisonics: maxRE weighting (off by default) on 5.1, 7.1.4 and 22.2, orders 1 to 3, SN3D, N3D and FuMa, within 1e-4 of EAR's (first order EAR's own; "
                   "second and third its design with its own coefficients order by order, where EAR itself weights every order as the first) ("
                   + juce::String (matrices) + " matrices, worst " + juce::String (worst, 8) + (where.isEmpty() ? juce::String() : " at " + where)
                   + "); third order's weights 1, " + juce::String (w.size() > 1 ? w[1] : 0.0, 6) + ", " + juce::String (w.size() > 2 ? w[2] : 0.0, 6) + ", " + juce::String (w.size() > 3 ? w[3] : 0.0, 6) + ")");
        }

        // 2. the mixed-order sets
        {
            juce::StringArray lines;
            vectors ("hoa-mixed.txt").readLines (lines);
            int matrices = 0, setsRight = 0;
            double worst = 0;
            juce::String where;
            for (auto& line : lines)
            {
                if (line.startsWith ("#") || line.trim().isEmpty()) continue;
                const auto parts = juce::StringArray::fromTokens (line, ":", "");
                const auto head = juce::StringArray::fromTokens (parts[0].trim(), " ", "");
                const auto acnText = juce::StringArray::fromTokens (parts[1].trim(), " ", "");
                const auto ear = juce::StringArray::fromTokens (parts[2].trim(), " ", "");
                std::vector<int> acn;
                for (auto& a : acnText) acn.push_back (a.getIntValue());
                if (am::fumaMixedSet (head[1].getIntValue()) == acn) ++setsRight;
                const am::Decoder d (im::preset (head[0]), acn, am::Norm::sn3d);
                const double diff = differs (d, ear);
                if (diff > worst) { worst = diff; where = head.joinIntoString (" "); }
                ++matrices;
            }
            check (matrices == 18 && setsRight == 18 && worst <= 1e-4,
                   "Ambisonics: decoders for FuMa's mixed-order sets (3, 5, 6, 7, 8 and 11 channels) on 5.1, 7.1.4 and 22.2 equal EAR's, designed for the components present, within 1e-4 ("
                   + juce::String (matrices) + " matrices, " + juce::String (setsRight) + " sets as .amb names them, worst " + juce::String (worst, 8)
                   + (where.isEmpty() ? juce::String() : " at " + where) + ")");
        }
    }

    inline void nearFieldTests()
    {
        // 3. the filters against EAR's
        juce::StringArray lines;
        vectors ("hoa-nfc.txt").readLines (lines);
        int filters = 0;
        double worst = 0;
        juce::String where;
        for (auto& line : lines)
        {
            if (line.startsWith ("#") || line.trim().isEmpty()) continue;
            const auto head = juce::StringArray::fromTokens (line.upToFirstOccurrenceOf (":", false, false).trim(), " ", "");
            const auto ear = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", "");
            const auto f = am::nfc::filters (3, head[0].getDoubleValue(), head[1].getDoubleValue(), head[2].getDoubleValue());
            const int order = head[3].getIntValue();
            double diff = (int) f.size() == 4 && (int) f[(size_t) order].size() == ear.size() && ear.size() == am::nfc::taps ? 0.0 : 1.0;
            for (int i = 0; i < ear.size() && diff < 1.0; ++i) diff = std::max (diff, std::abs (f[(size_t) order][(size_t) i] - ear[i].getDoubleValue()));
            if (diff > worst) { worst = diff; where = head.joinIntoString (" "); }
            ++filters;
        }
        check (filters == 12 && worst <= 1e-6,
               "Ambisonics: near-field compensation filters (phase only, 1024 taps) equal EAR's for orders 0 to 3 at three reference and speaker distances (1 m to 2 m, 2 m to 1 m, 1.5 m to 3 m), within 1e-6 ("
               + juce::String (filters) + " filters, worst " + juce::String (worst, 9) + (where.isEmpty() ? juce::String() : " at " + where) + ")");

        // the real-time filter: an impulse on one channel of each order comes out as that order's filter, 512 samples late
        const double rate = 48000.0;
        const auto f = am::nfc::filters (3, 1.0, 2.0, rate);
        am::nfc::NearField nf;
        std::vector<int> acn;
        for (int c = 0; c < 16; ++c) acn.push_back (c);
        nf.prepare (acn, 1.0, 2.0, rate, 512);
        const int total = 8192;
        juce::AudioBuffer<float> buf (16, total);
        buf.clear();
        for (int c : { 0, 1, 4, 9 }) buf.setSample (c, 100, 1.0f);       // orders 0, 1, 2, 3
        for (int s = 0; s < total; s += 64)
        {
            float* ch[16];
            for (int c = 0; c < 16; ++c) ch[c] = buf.getWritePointer (c, s);
            nf.process (ch, 16, 64);
        }
        double rtWorst = 0;
        for (int c : { 0, 1, 4, 9 })
        {
            int n, m;
            am::acnToDegree (c, n, m);
            // the filter's taps are centred: tap 512 is the impulse's own time, so the output at 100 + latency - 512 + t is tap t
            const int first = 100 + nf.latency() - am::nfc::taps / 2;
            for (int t = 0; t < am::nfc::taps; ++t) rtWorst = std::max (rtWorst, std::abs ((double) buf.getSample (c, first + t) - f[(size_t) n][(size_t) t]));
        }
        bool quietElsewhere = true;
        for (int c = 0; c < 16; ++c) if (c != 0 && c != 1 && c != 4 && c != 9) quietElsewhere = quietElsewhere && buf.getMagnitude (c, 0, total) == 0.0f;

        // a minute at 64 samples: no allocation
        long allocations = 0;
        {
            juce::AudioBuffer<float> b (16, 64);
            tonkori::testalloc::Scope counting;
            const long before = tonkori::testalloc::count.load();
            for (int s = 0; s < (int) rate * 60; s += 64)
            {
                for (int c = 0; c < 16; ++c) b.setSample (c, 0, 0.1f);
                float* ch[16];
                for (int c = 0; c < 16; ++c) ch[c] = b.getWritePointer (c);
                nf.process (ch, 16, 64);
            }
            allocations = tonkori::testalloc::count.load() - before;
        }
        check (rtWorst <= 1e-5 && quietElsewhere && nf.latency() == 512 && allocations == 0,
               "Ambisonics: the near-field filter in real time gives each order's filter back from an impulse within 1e-5 (" + juce::String (rtWorst, 8)
               + "), reports its latency (" + juce::String (nf.latency()) + " samples) and allocates nothing in a minute at 64 samples (" + juce::String (allocations) + ")");
    }

    inline void fileTests (const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("ambisonics-extras");
        folder.deleteRecursively(); folder.createDirectory();
        const double rate = 48000.0;

        // 4. mixed-order FuMa: written and read back
        int right = 0;
        juce::String first;
        for (int count : { 3, 5, 6, 7, 8, 11 })
        {
            const auto set = am::fumaMixedSet (count);
            juce::AudioBuffer<float> acn (16, 4800);
            acn.clear();
            juce::Random r (count);
            for (int a : set) for (int i = 0; i < acn.getNumSamples(); ++i) acn.setSample (a, i, (r.nextFloat() - 0.5f) * 0.5f);
            const auto file = folder.getChildFile ("mixed-" + juce::String (count) + ".amb");
            juce::String error;
            const bool wrote = bf::writeFuMa (file, acn, rate, error, set);
            juce::AudioBuffer<float> raw;
            double rr = 0;
            bool guid = false;
            juce::String rawError;
            const bool rawOk = bf::readWavRaw (file, raw, rr, guid, rawError);
            bf::File back;
            const bool read = bf::read (file, back, error);
            double diff = 0;
            bool zeros = true;
            if (read)
                for (int a = 0; a < 16; ++a)
                {
                    const bool present = std::find (set.begin(), set.end(), a) != set.end();
                    for (int i = 0; i < acn.getNumSamples(); ++i)
                    {
                        const float got = a < back.audio.getNumChannels() ? back.audio.getSample (a, i) : 0.0f;
                        if (present) diff = std::max (diff, (double) std::abs (got - acn.getSample (a, i)));
                        else zeros = zeros && got == 0.0f;
                    }
                }
            // in the file, FuMa's letter order and weights: the second channel is X (ACN 3), the first W at -3 dB
            const bool fumaInFile = rawOk && raw.getNumChannels() == count && guid
                                    && std::abs (raw.getSample (0, 10) - acn.getSample (0, 10) * (float) std::sqrt (0.5)) < 1e-6f
                                    && std::abs (raw.getSample (1, 10) - acn.getSample (3, 10)) < 1e-6f;
            const bool ok = wrote && read && fumaInFile && back.source == "FuMa" && back.components == set && diff < 1e-6 && zeros
                            && back.order == (count <= 3 ? 1 : (count <= 6 ? 2 : 3));
            if (ok) ++right;
            else if (first.isEmpty()) first = juce::String (count) + " channels: " + (wrote ? (read ? "components or samples differ" : error) : error);
        }
        check (right == 6, "Ambisonics: mixed-order FuMa .amb files of 3, 5, 6, 7, 8 and 11 channels are written in FuMa's order and weights and read back as ambiX, "
                           "the missing components silent, within 1e-6 (" + juce::String (right) + " of 6" + (first.isEmpty() ? juce::String() : "; first off: " + first) + ")");

        // 5. RF64 past the RIFF limit (lowered here to 1 MB; 4 GB as shipped)
        {
            const auto shipped = bf::detail::riffLimit();
            bf::detail::riffLimit() = 1 << 20;
            juce::AudioBuffer<float> acn (16, 20000);          // 16 x 20000 x 4 bytes: 1.28 MB of float samples
            juce::Random r (64);
            for (int c = 0; c < 16; ++c) for (int i = 0; i < acn.getNumSamples(); ++i) acn.setSample (c, i, (r.nextFloat() - 0.5f) * 0.5f);
            const auto big = folder.getChildFile ("rf64.amb"), small = folder.getChildFile ("riff.amb");
            juce::String error, error2;
            const bool wroteBig = bf::writeFuMa (big, acn, rate, error);
            juce::AudioBuffer<float> part (16, 1000);
            for (int c = 0; c < 16; ++c) part.copyFrom (c, 0, acn, c, 0, 1000);
            const bool wroteSmall = bf::writeFuMa (small, part, rate, error2);
            bf::detail::riffLimit() = shipped;
            auto headOf = [] (const juce::File& f) { juce::MemoryBlock m; f.loadFileAsData (m); return m.getSize() >= 48 ? juce::String ((const char*) m.getData(), 4) + "/" + juce::String ((const char*) m.getData() + 12, 4) : juce::String(); };
            bf::File back;
            juce::String readError;
            const bool read = bf::read (big, back, readError);
            double diff = read ? 0.0 : 1.0;
            for (int c = 0; c < 16 && read; ++c)
                for (int i = 0; i < acn.getNumSamples(); ++i) diff = std::max (diff, (double) std::abs (back.audio.getSample (c, i) - acn.getSample (c, i)));
            check (wroteBig && wroteSmall && headOf (big) == "RF64/ds64" && headOf (small).startsWith ("RIFF/") && read && back.audio.getNumSamples() == 20000 && diff < 1e-6
                       && shipped >= 0xFFFFFF00ull - 80,
                   "Ambisonics: an .amb past the RIFF limit is written as RF64 with its ds64 chunk and read back sample for sample (the limit lowered to 1 MB for the test; "
                   + headOf (big) + ", under it " + headOf (small) + (readError.isEmpty() ? juce::String() : "; " + readError) + ")");
        }
    }

    /** The bed's output for an impulse on input channel `channel` at sample 100 (`samples` long, 7.1.4's 12 speakers). */
    inline juce::AudioBuffer<float> impulseThrough (tonkori::immersive::engine::AmbisonicBedPlugin& bed, int channel, int samples)
    {
        juce::AudioBuffer<float> buf (16, samples);
        buf.clear();
        buf.setSample (channel, 100, 1.0f);
        for (int s = 0; s < samples; s += 64)
        {
            te::PluginRenderContext rc (&buf, s, 64, nullptr, 0.0, { te::TimePosition::fromSamples (s, 48000.0), te::TimePosition::fromSamples (s + 64, 48000.0) }, true, false, false, false);
            bed.applyToBuffer (rc);
        }
        return buf;
    }

    inline void bedTests (te::Engine& engine, const juce::File& dir)
    {
        namespace ie = tonkori::immersive::engine;
        ie::registerTypes (engine);
        ie::registerAmbisonicType (engine);
        const auto folder = dir.getChildFile ("ambisonics-bed");
        folder.deleteRecursively(); folder.createDirectory();
        auto e = te::createEmptyEdit (engine, folder.getChildFile ("bed.tracktionedit"));
        im::scene::setOutputLayout (*e, im::preset ("7.1.4"), nullptr);
        te::EditFileOperations (*e).save (true, true, false);
        const auto& layout = im::preset ("7.1.4");
        const te::PluginInitialisationInfo info { te::TimePosition(), 48000.0, 64 };

        // a mixed-order (11-channel, ffh) .amb imported: a third-order bed decoded for the 11 components it holds
        const auto set = am::fumaMixedSet (11);
        juce::AudioBuffer<float> acn (16, 4800);
        acn.clear();
        for (int a : set) for (int i = 0; i < 4800; ++i) acn.setSample (a, i, 0.1f * (float) std::sin (0.01 * i * (a + 1)));
        const auto amb = folder.getChildFile ("ffh.amb");
        juce::String err;
        bf::writeFuMa (amb, acn, 48000.0, err, set);
        const auto imported = bf::importFile (*e, amb, te::TimePosition(), folder.getChildFile ("audio"), nullptr);
        auto* bed = imported.track != nullptr ? ie::rendererOn<ie::AmbisonicBedPlugin> (*imported.track) : nullptr;
        if (bed == nullptr) { check (false, "Ambisonics: the mixed-order .amb did not import as a bed (" + imported.error + ")"); return; }
        bed->baseClassInitialise (info);
        const am::Decoder mixed (layout, set);
        double worst = 0;
        for (int i = 0; i < (int) set.size(); ++i)
        {
            const auto out = impulseThrough (*bed, set[(size_t) i], 256);
            for (int o = 0; o < 12; ++o) worst = std::max (worst, std::abs ((double) out.getSample (o, 100) - mixed.gain (o, i)));
        }
        check (bed->components.get() == "0,3,1,2,6,7,5,8,4,15,9" && bed->order.get() == 3 && worst < 1e-6,
               "Ambisonics: a mixed-order .amb (11 channels) imports as a third-order bed decoded for the components it holds ("
               + bed->components.get() + "; within " + juce::String (worst, 9) + " of the mixed-order decoder)");

        // maxRE on the bed: heard
        bed->baseClassDeinitialise();
        bed->maxRE.setValue (true, nullptr);
        bed->baseClassInitialise (info);
        am::DecoderOptions on;
        on.maxRE = true;
        const am::Decoder weighted (layout, set, am::Norm::sn3d, on);
        double worstRE = 0;
        for (int i : { 0, 4, 9 })
        {
            const auto out = impulseThrough (*bed, set[(size_t) i], 256);
            for (int o = 0; o < 12; ++o) worstRE = std::max (worstRE, std::abs ((double) out.getSample (o, 100) - weighted.gain (o, i)));
        }
        check (worstRE < 1e-6, "Ambisonics: a bed's maxRE setting decodes with the maxRE decoder (within " + juce::String (worstRE, 9) + ")");

        // near-field compensation on the bed: each speaker gets the decoder's gain times the order's filter, 512 late
        bed->baseClassDeinitialise();
        bed->maxRE.setValue (false, nullptr);
        bed->nfcRefDist.setValue (1.0, nullptr);
        bed->speakerDistance.setValue (2.0, nullptr);
        bed->baseClassInitialise (info);
        const auto f = am::nfc::filters (3, 1.0, 2.0, 48000.0);
        const auto out = impulseThrough (*bed, 1, 2048);                       // ACN 1 (Y), order 1: input 2 of the set
        double worstNfc = 0;
        for (int o = 0; o < 12; ++o)
            for (int t = 0; t < am::nfc::taps; ++t)
                worstNfc = std::max (worstNfc, std::abs ((double) out.getSample (o, 100 + t) - mixed.gain (o, 2) * f[1][(size_t) t]));
        const double latency = bed->getLatencySeconds();
        bed->baseClassDeinitialise();
        bed->nfcRefDist.setValue (0.0, nullptr);
        bed->baseClassInitialise (info);
        const double latencyOff = bed->getLatencySeconds();
        bed->baseClassDeinitialise();
        check (worstNfc < 1e-5 && std::abs (latency - 512.0 / 48000.0) < 1e-12 && latencyOff == 0.0,
               "Ambisonics: a bed's near-field compensation (1 m reference, speakers at 2 m) filters each order before decoding (within " + juce::String (worstNfc, 8)
               + ") and reports its 512 samples of latency to the engine (" + juce::String (latency * 48000.0, 1) + "; off: " + juce::String (latencyOff * 48000.0, 1) + ")");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        decoderTests();
        nearFieldTests();
        fileTests (dir);
        bedTests (engine, dir);
    }
}

// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 2 (Build 53): the renderer core, BS.2127's object path.
// Written before the renderer, as docs/DESIGN-IMMERSIVE.md section 4 lists phase 2's tests. The reference gains are EAR's
// (tools/ear-oracle/gen_object_vectors.py), stored in tests/immersive/; the self-test never runs Python.

#include "AllocationCounter.h"
#include "../src/immersive/ObjectRenderer.h"
#include <thread>

namespace immersiverenderertest
{
    namespace im = tonkori::immersive;
    namespace ir = tonkori::immersive::render;

    struct Case
    {
        im::ObjectMeta meta;
        std::vector<double> ear;
        juce::String kind;          // what the case exercises, for the report
    };

    inline juce::String kindOf (const im::ObjectMeta& m)
    {
        juce::StringArray k;
        k.add (m.position.cartesian ? "Cartesian" : "polar");
        if (m.width > 0 || m.height > 0 || m.depth > 0) k.add ("extent");
        if (m.divergence > 0) k.add ("divergence");
        if (! m.zones.empty()) k.add ("zone exclusion");
        if (m.channelLock) k.add ("channel lock");
        if (m.screenRef) k.add ("screen reference");
        if (m.gain != 1.0) k.add ("gain");
        if (! m.position.cartesian && m.position.distance < 1.0) k.add ("distance");
        return k.joinIntoString (", ");
    }

    /** One file of EAR's gains: the channel labels and the cases (see gen_object_vectors.py for the format). */
    inline bool readVectors (const juce::String& layoutId, juce::StringArray& labels, std::vector<Case>& cases, juce::String& why)
    {
        const auto f = juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/immersive/objects-" + layoutId + ".txt");
        if (! f.existsAsFile()) { why = f.getFullPathName() + " is missing"; return false; }
        juce::StringArray lines;
        f.readLines (lines);
        for (const auto& line : lines)
        {
            if (line.startsWith ("# channels:")) { labels = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", ""); continue; }
            if (line.startsWith ("#") || line.trim().isEmpty()) continue;
            const auto head = juce::StringArray::fromTokens (line.upToFirstOccurrenceOf (":", false, false).trim(), " ", "");
            const auto tail = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", "");
            if (head.size() < 17) { why = "a short line in " + f.getFileName(); return false; }
            Case c;
            auto d = [&] (int i) { return head[i].getDoubleValue(); };
            auto& m = c.meta;
            m.position.cartesian = head[0].getIntValue() != 0;
            m.position.azimuth = d (1); m.position.elevation = d (2); m.position.distance = d (3);
            m.position.x = d (4); m.position.y = d (5); m.position.z = d (6);
            m.gain = d (7); m.width = d (8); m.height = d (9); m.depth = d (10);
            m.divergence = d (11); m.divergenceRange = d (12);
            m.channelLock = head[13].getIntValue() != 0; m.channelLockMaxDistance = d (14);
            m.screenRef = head[15].getIntValue() != 0;
            const int zones = head[16].getIntValue();
            if (head.size() != 17 + zones * 7) { why = "a zone count that does not match in " + f.getFileName(); return false; }
            for (int z = 0; z < zones; ++z)
            {
                const int b = 17 + z * 7;
                im::Zone zone;
                zone.cartesian = head[b].getIntValue() != 0;
                zone.minX = d (b + 1); zone.maxX = d (b + 2); zone.minY = d (b + 3); zone.maxY = d (b + 4); zone.minZ = d (b + 5); zone.maxZ = d (b + 6);
                m.zones.push_back (zone);
            }
            for (auto& t : tail) c.ear.push_back (t.getDoubleValue());
            c.kind = kindOf (m);
            cases.push_back (std::move (c));
        }
        return true;
    }

    inline bool finite (const double* g, int n) { for (int i = 0; i < n; ++i) if (! std::isfinite (g[i])) return false; return true; }
    inline double power (const double* g, int n) { double s = 0; for (int i = 0; i < n; ++i) s += g[i] * g[i]; return s; }

    //==============================================================================
    inline void earTests()
    {
        struct L { const char* id; size_t count; };
        const L layouts[] { { "5.1", 500 }, { "5.1.4", 500 }, { "7.1.4", 500 }, { "22.2", 500 }, { "2.0", 120 }, { "7.1", 120 }, { "9.1.4", 120 } };
        int onSpeakerChecked = 0, onSpeakerWrong = 0;
        juce::String onSpeakerWhy;
        double worstPower = 0;
        juce::String worstPowerWhere;
        size_t powerChecked = 0;

        for (const auto& l : layouts)
        {
            const auto& layout = im::preset (l.id);
            juce::StringArray labels;
            std::vector<Case> cases;
            juce::String why;
            const bool read = readVectors (l.id, labels, cases, why);
            juce::StringArray presetLabels;
            for (auto& s : layout.speakers) presetLabels.add (s.label);
            check (read && labels == presetLabels && cases.size() == l.count,
                   "Immersive renderer: EAR's vectors for " + juce::String (l.id) + " read, " + juce::String ((int) cases.size()) + " cases, channels in BS.2051's order"
                       + (read ? (labels == presetLabels ? juce::String() : ": EAR has " + labels.joinIntoString (" ")) : ": " + why));
            if (! read) continue;

            const ir::ObjectRenderer renderer (layout);
            auto state = renderer.makeState();
            const int n = renderer.channels();
            std::vector<double> g ((size_t) n);

            // the worst difference, overall and for each kind of case
            double worst = 0;
            juce::String worstKind;
            int wrong = 0;
            std::map<juce::String, double> byKind;
            for (size_t ci = 0; ci < cases.size(); ++ci)
            {
                const auto& c = cases[ci];
                renderer.gains (c.meta, *state, g.data());
                double diff = (int) c.ear.size() == n ? 0.0 : 1.0;
                for (int i = 0; i < n && i < (int) c.ear.size(); ++i) diff = std::max (diff, std::abs (g[(size_t) i] - c.ear[(size_t) i]));
                if (! std::isfinite (diff)) diff = 1.0;
                for (auto& k : juce::StringArray::fromTokens (c.kind, ",", "")) byKind[k.trim()] = std::max (byKind[k.trim()], diff);
                if (diff > 1e-4) ++wrong;
                if (diff > worst) { worst = diff; worstKind = "case " + juce::String ((int) ci + 1) + " (" + c.kind + ")"; }

                // power: squared gains sum to 1 where BS.2127 normalises (every layout but stereo, at unity gain)
                if (layout.bs2051 != "0+2+0" && c.meta.gain == 1.0)
                {
                    ++powerChecked;
                    const double p = std::abs (power (g.data(), n) - 1.0);
                    if (p > worstPower || ! std::isfinite (p)) { worstPower = std::isfinite (p) ? p : 1.0; worstPowerWhere = juce::String (l.id) + " case " + juce::String ((int) ci + 1) + " (" + c.kind + ")"; }
                }
            }
            juce::StringArray kinds;
            for (auto& [k, v] : byKind) kinds.add (k + " " + juce::String (v, 6));
            check (wrong == 0, "Immersive renderer: " + juce::String (l.id) + ", " + juce::String ((int) cases.size()) + " objects equal EAR's gains within 1e-4 ("
                                   + juce::String (wrong) + " outside; worst " + juce::String (worst, 7) + " at " + worstKind + "; by kind: " + kinds.joinIntoString ("; ") + ")");

            // the cases that open each file put the object on each speaker in turn
            int speaker = 0;
            for (int i = 0; i < n; ++i)
            {
                if (layout.speakers[(size_t) i].lfe) continue;
                if ((size_t) speaker >= cases.size()) break;
                const auto& c = cases[(size_t) speaker++];
                renderer.gains (c.meta, *state, g.data());
                ++onSpeakerChecked;
                bool ok = std::abs (g[(size_t) i] - 1.0) < 1e-6;
                for (int j = 0; j < n; ++j) if (j != i && std::abs (g[(size_t) j]) > 1e-6) ok = false;
                if (! ok && onSpeakerWhy.isEmpty()) onSpeakerWhy = juce::String (l.id) + " " + layout.speakers[(size_t) i].label + ": " + juce::String (g[(size_t) i], 6);
                onSpeakerWrong += ok ? 0 : 1;
            }
        }
        check (onSpeakerChecked > 60 && onSpeakerWrong == 0, "Immersive renderer: an object on a speaker's position drives that speaker alone, at 1, as EAR does ("
                                                             + juce::String (onSpeakerChecked) + " speakers on 7 layouts" + (onSpeakerWhy.isEmpty() ? juce::String() : "; " + onSpeakerWhy) + ")");
        check (powerChecked > 2000 && worstPower <= 1e-6, "Immersive renderer: where power is normalised the squared gains sum to 1 within 1e-6 (" + juce::String ((int) powerChecked)
                                                          + " cases, worst " + juce::String (worstPower, 9) + (worstPowerWhere.isEmpty() ? juce::String() : " at " + worstPowerWhere) + ")");
    }

    //==============================================================================
    /** Metadata that moves through every path of the renderer over `t` (0..1). */
    inline im::ObjectMeta moving (double t, int block)
    {
        im::ObjectMeta m;
        const double phase = t * 2.0 * juce::MathConstants<double>::pi;
        const int segment = (int) (t * 8.0) % 8;
        m.position.cartesian = segment >= 4;
        m.position.azimuth = 180.0 * std::sin (phase * 3.0);
        m.position.elevation = 45.0 * std::sin (phase * 5.0);
        m.position.distance = 0.6 + 0.4 * std::abs (std::cos (phase * 2.0));
        m.position.x = std::sin (phase * 3.0); m.position.y = std::cos (phase * 2.0); m.position.z = 0.8 * std::sin (phase * 7.0);
        switch (segment % 4)
        {
            case 1: m.width = m.position.cartesian ? 0.4 : 60.0 + 50.0 * std::sin (phase); m.height = m.position.cartesian ? 0.2 : 20.0; m.depth = 0.3; break;
            case 2: m.divergence = 0.5 + 0.5 * std::sin (phase * 4.0); m.divergenceRange = m.position.cartesian ? 0.3 : 60.0; break;
            case 3:
            {
                im::Zone z;
                z.cartesian = m.position.cartesian;
                if (z.cartesian) { z.minX = -1.1; z.maxX = -0.5; z.minY = -1.1; z.maxY = 1.1; z.minZ = -1.1; z.maxZ = 1.1; }
                else             { z.minX = 20; z.maxX = 160; z.minY = -10; z.maxY = 60; }
                m.zones.push_back (z);
                m.channelLock = (block % 3) == 0;
                m.screenRef = (block % 5) == 0;
                break;
            }
            default: break;
        }
        return m;
    }

    inline void allocationTests()
    {
        // configure off the audio thread (it may allocate), then one minute of 48 kHz in 64-sample blocks on a thread
        // that counts every allocation: gains for each block, the object rendered into the 64-bit bus, the bus to float
        const auto& layout = im::preset ("7.1.4");
        const ir::ObjectRenderer renderer (layout);
        auto state = renderer.makeState();
        const int n = renderer.channels();
        constexpr int blockSize = 64, sampleRate = 48000;
        const int blocks = 60 * sampleRate / blockSize;
        std::vector<float> in (blockSize);
        std::vector<std::vector<double>> bus ((size_t) n, std::vector<double> (blockSize));
        std::vector<std::vector<float>> out ((size_t) n, std::vector<float> (blockSize));
        std::vector<double*> busPtr; std::vector<float*> outPtr;
        for (auto& b : bus) busPtr.push_back (b.data());
        for (auto& o : out) outPtr.push_back (o.data());
        std::vector<double> from ((size_t) n), to ((size_t) n);
        // the metadata for every block, made before the clock starts (making it allocates: zones are a vector)
        std::vector<im::ObjectMeta> metas;
        metas.reserve ((size_t) blocks);
        for (int b = 0; b < blocks; ++b) metas.push_back (moving ((double) b / blocks, b));

        long allocations = -1;
        bool allFinite = true;
        double peak = 0;
        std::thread audio ([&]
        {
            const long before = tonkori::testalloc::count.load();
            {
                tonkori::testalloc::Scope counting;
                double ph = 0;
                for (int b = 0; b < blocks; ++b)
                {
                    for (int i = 0; i < blockSize; ++i) { in[(size_t) i] = (float) (0.5 * std::sin (ph)); ph += 2.0 * juce::MathConstants<double>::pi * 1000.0 / sampleRate; }
                    renderer.gains (metas[(size_t) b], *state, to.data());
                    for (auto* p : busPtr) std::fill (p, p + blockSize, 0.0);
                    ir::addObject (in.data(), blockSize, from.data(), to.data(), busPtr.data(), n);
                    ir::busToFloat (busPtr.data(), outPtr.data(), n, blockSize);
                    std::copy (to.begin(), to.end(), from.begin());
                    for (auto* p : outPtr) for (int i = 0; i < blockSize; ++i) { allFinite = allFinite && std::isfinite (p[i]); peak = std::max (peak, (double) std::abs (p[i])); }
                }
            }
            allocations = tonkori::testalloc::count.load() - before;
        });
        audio.join();
        check (allocations == 0 && allFinite && peak > 0.1 && peak < 1.0,
               "Immersive renderer: one minute of a moving object (polar and Cartesian, extent, divergence, zones, channel lock, screen) at 64 samples on 7.1.4, zero allocations on the audio thread ("
                   + juce::String (allocations) + " allocations, peak " + juce::String (peak, 3) + ")");

        // the counter counts: one allocation on a counting thread is seen
        long seen = -1;
        static int* volatile sink = nullptr;
        const int size = (int) blocks % 7 + 3;
        std::thread probe ([&] { const long b = tonkori::testalloc::count.load(); { tonkori::testalloc::Scope counting; sink = new int[(size_t) size]; } delete[] sink; seen = tonkori::testalloc::count.load() - b; });
        probe.join();
        check (seen == 1, "Immersive renderer: the allocation counter sees an allocation (" + juce::String (seen) + ")");
    }

    //==============================================================================
    inline void edgeTests()
    {
        const auto nan = std::numeric_limits<double>::quiet_NaN(), inf = std::numeric_limits<double>::infinity();

        // NaN and infinite metadata on every layout, polar and Cartesian: never NaN or inf, and the last valid position kept
        bool finiteAll = true;
        juce::String where;
        for (const auto& layout : im::presets())
        {
            const ir::ObjectRenderer renderer (layout);
            auto state = renderer.makeState();
            const int n = renderer.channels();
            std::vector<double> g ((size_t) n), good ((size_t) n);
            for (int cart = 0; cart < 2; ++cart)
            {
                im::ObjectMeta m;
                m.position.cartesian = cart == 1;
                m.position.azimuth = 40; m.position.elevation = 20; m.position.x = -0.5; m.position.y = 0.5; m.position.z = 0.2;
                renderer.gains (m, *state, good.data());
                const double bad[] { nan, inf, -inf };
                for (double b : bad)
                {
                    for (int field = 0; field < 12; ++field)
                    {
                        auto x = m;
                        switch (field)
                        {
                            case 0: x.position.azimuth = b; break;
                            case 1: x.position.elevation = b; break;
                            case 2: x.position.distance = b; break;
                            case 3: x.position.x = b; break;
                            case 4: x.position.y = b; break;
                            case 5: x.position.z = b; break;
                            case 6: x.width = b; x.height = b; break;
                            case 7: x.depth = b; break;
                            case 8: x.divergence = b; x.divergenceRange = b; break;
                            case 9: x.channelLock = true; x.channelLockMaxDistance = b; break;
                            case 10: { im::Zone z; z.cartesian = cart == 1; z.minX = b; z.maxX = b; z.minY = -b; z.maxY = b; x.zones.push_back (z); break; }
                            default: x.gain = b; break;
                        }
                        renderer.gains (x, *state, g.data());
                        if (! finite (g.data(), n) && where.isEmpty()) where = layout.name + (cart ? " Cartesian" : " polar") + " field " + juce::String (field) + " = " + juce::String (b);
                        finiteAll = finiteAll && finite (g.data(), n);
                    }
                }
                // a NaN position keeps the last valid one
                auto x = m; x.position.azimuth = nan; x.position.x = nan;
                renderer.gains (m, *state, good.data());
                renderer.gains (x, *state, g.data());
                double diff = 0; for (int i = 0; i < n; ++i) diff = std::max (diff, std::abs (g[(size_t) i] - good[(size_t) i]));
                if (diff > 1e-12 && where.isEmpty()) where = layout.name + ": a NaN position did not keep the last valid one";
                finiteAll = finiteAll && diff <= 1e-12;
            }
        }
        check (finiteAll, "Immersive renderer: NaN and infinite positions, extents, divergence, zones, lock distances and gains give finite gains on all 8 presets, a NaN position keeping the last valid one"
                              + (where.isEmpty() ? juce::String() : " (" + where + ")"));

        // one speaker, and a layout of an LFE alone: finite, the one speaker at 1 wherever the object is
        im::Layout one; one.id = "one"; one.name = "One";
        im::Speaker s; s.label = "M+000"; one.speakers.push_back (s);
        im::Layout lfeOnly; lfeOnly.id = "lfe"; lfeOnly.name = "LFE";
        im::Speaker l; l.label = "LFE1"; l.lfe = true; l.azimuth = 45; l.elevation = -30; lfeOnly.speakers.push_back (l);
        bool oneOk = true, lfeOk = true;
        {
            const ir::ObjectRenderer r1 (one), rl (lfeOnly);
            auto st1 = r1.makeState(); auto stl = rl.makeState();
            double g1 = 0, gl = 0;
            for (int i = 0; i < 64; ++i)
            {
                im::ObjectMeta m;
                m.position.cartesian = (i % 2) == 1;
                m.position.azimuth = -180 + i * 5.6; m.position.elevation = -90 + i * 2.8; m.position.distance = (i % 5) * 0.25;
                m.position.x = std::sin (i); m.position.y = std::cos (i * 0.7); m.position.z = std::sin (i * 1.3);
                m.width = (i % 3) * 40.0; m.divergence = (i % 4) * 0.25;
                r1.gains (m, *st1, &g1);
                rl.gains (m, *stl, &gl);
                oneOk = oneOk && std::abs (g1 - 1.0) < 1e-9;
                lfeOk = lfeOk && gl == 0.0;
            }
        }
        check (oneOk && lfeOk, "Immersive renderer: a one-speaker layout plays every object at 1 on that speaker; a layout of an LFE alone plays objects nowhere, without NaN");

        // a custom five-speaker layout and 9.1.6 (no BS.2051 name): finite, power normalised
        im::Layout five; five.id = "five"; five.name = "Five";
        const double az[] { 20, -25, 100, -120, 180 }, el[] { 0, 5, 15, 0, 40 };
        for (int i = 0; i < 5; ++i) { im::Speaker sp; sp.label = "S" + juce::String (i + 1); sp.azimuth = az[i]; sp.elevation = el[i]; five.speakers.push_back (sp); }
        double worst = 0;
        const im::Layout* checked[] { &five, &im::preset ("9.1.6") };
        for (const auto* layout : checked)
        {
            const ir::ObjectRenderer r (*layout);
            auto st = r.makeState();
            std::vector<double> g ((size_t) r.channels());
            for (int i = 0; i < 200; ++i)
            {
                im::ObjectMeta m;
                m.position.cartesian = (i % 2) == 1;
                m.position.azimuth = -180 + i * 1.8; m.position.elevation = -90 + std::fmod (i * 7.3, 180.0);
                m.position.x = std::sin (i * 0.3); m.position.y = std::cos (i * 0.7); m.position.z = std::sin (i * 1.3);
                m.width = (i % 3) * 25.0; m.divergence = (i % 4) * 0.2;
                r.gains (m, *st, g.data());
                const double p = finite (g.data(), r.channels()) ? std::abs (power (g.data(), r.channels()) - 1.0) : 1.0;
                worst = std::max (worst, p);
            }
        }
        check (worst <= 1e-6, "Immersive renderer: a custom five-speaker layout and 9.1.6 render finite, power-normalised gains (worst " + juce::String (worst, 9) + ")");

        // silent and denormal input through the gains and the 64-bit bus: silence stays exact zero, denormals never reach the output
        const ir::ObjectRenderer r (im::preset ("7.1.4"));
        auto st = r.makeState();
        const int n = r.channels();
        std::vector<double> g0 ((size_t) n), g1 ((size_t) n);
        im::ObjectMeta m; m.position.azimuth = 70; m.position.elevation = 15; m.width = 40;
        r.gains (m, *st, g1.data());
        std::vector<float> silent (256, 0.0f), denormal (256);
        for (size_t i = 0; i < denormal.size(); ++i) denormal[i] = std::numeric_limits<float>::denorm_min() * (float) (1 + i % 7) * ((i % 2) ? 1.0f : -1.0f);
        std::vector<std::vector<double>> bus ((size_t) n, std::vector<double> (256, 0.0));
        std::vector<std::vector<float>> out ((size_t) n, std::vector<float> (256, 1.0f));
        std::vector<double*> bp; std::vector<float*> op;
        for (auto& b : bus) bp.push_back (b.data());
        for (auto& o : out) op.push_back (o.data());
        ir::addObject (silent.data(), 256, g0.data(), g1.data(), bp.data(), n);
        ir::busToFloat (bp.data(), op.data(), n, 256);
        bool zero = true;
        for (auto& o : out) for (float v : o) zero = zero && v == 0.0f && ! std::signbit (v);
        for (auto& b : bus) std::fill (b.begin(), b.end(), 0.0);
        ir::addObject (denormal.data(), 256, g1.data(), g1.data(), bp.data(), n);
        ir::busToFloat (bp.data(), op.data(), n, 256);
        bool clean = true;
        for (auto& o : out) for (float v : o) clean = clean && std::isfinite (v) && (v == 0.0f || std::abs (v) >= std::numeric_limits<float>::min());
        check (zero && clean, "Immersive renderer: silent input renders exact zeros; denormal input renders finite output with no denormals");

        // a gain ramp: block-end gains reached exactly at the block's last sample, linear across it
        std::vector<float> ones (64, 1.0f);
        std::vector<double> a ((size_t) n, 0.0), b ((size_t) n, 0.0);
        a[0] = 0.0; b[0] = 1.0;
        for (auto& bb : bus) std::fill (bb.begin(), bb.end(), 0.0);
        ir::addObject (ones.data(), 64, a.data(), b.data(), bp.data(), n);
        bool ramp = std::abs (bus[0][63] - 1.0) < 1e-15 && std::abs (bus[0][31] - 0.5) < 1e-15 && std::abs (bus[0][0] - 1.0 / 64.0) < 1e-15;
        check (ramp, "Immersive renderer: gains move linearly across a block from the last block's to this block's, this block's reached on its last sample");
    }

    //==============================================================================
    /** BS.2127 section 10 against EAR, and Cartesian objects on layouts outside BS.2051 rendered by the polar path. */
    inline void conversionTests()
    {
        const auto f = juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/immersive/conversion.txt");
        juce::StringArray lines;
        f.readLines (lines);
        int count = 0;
        double worst = 0;
        juce::String worstLine;
        for (const auto& line : lines)
        {
            if (line.startsWith ("#") || line.trim().isEmpty()) continue;
            const auto in = juce::StringArray::fromTokens (line.upToFirstOccurrenceOf (":", false, false).trim(), " ", "");
            const auto ear = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false).trim(), " ", "");
            if (in.size() != 7 || ear.size() != 6) { worst = 1; worstLine = line; break; }
            double v[6], out[6];
            for (int i = 0; i < 6; ++i) v[i] = in[i + 1].getDoubleValue();
            const bool toPolar = in[0] == "c";
            if (toPolar) ir::conversion::extentCartToPolar ({ v[0], v[1], v[2] }, v[3], v[4], v[5], out[0], out[1], out[2], out[3], out[4], out[5]);
            else
            {
                ir::V3 p; double xs, ys, zs;
                ir::conversion::extentPolarToCart (v[0], v[1], v[2], v[3], v[4], v[5], p, xs, ys, zs);
                out[0] = p.x; out[1] = p.y; out[2] = p.z; out[3] = xs; out[4] = ys; out[5] = zs;
            }
            for (int i = 0; i < 6; ++i)
            {
                double d = std::abs (out[i] - ear[i].getDoubleValue());
                if (toPolar && i == 0) d = std::min (d, std::abs (360.0 - d));          // azimuth: -180 and 180 are one
                if (! std::isfinite (d)) d = 1;
                if (d > worst) { worst = d; worstLine = line; }
            }
            ++count;
        }
        check (count == 600 && worst <= 1e-6, "Immersive renderer: BS.2127's conversions between polar and Cartesian (position and extent, both ways) equal EAR's for "
                                                  + juce::String (count) + " cases within 1e-6 (worst " + juce::String (worst, 9) + (worstLine.isEmpty() ? juce::String() : " at " + worstLine.substring (0, 60)) + ")");

        // a Cartesian object on 9.1.6 or a custom layout: converted to polar and rendered by the polar path, and the renderer says so
        bool says = ir::ObjectRenderer (im::preset ("9.1.6")).cartesianAsPolar();
        for (auto& p : im::presets()) if (p.id != "9.1.6") says = says && ! ir::ObjectRenderer (p).cartesianAsPolar();
        const ir::ObjectRenderer r (im::preset ("9.1.6"));
        auto st = r.makeState();
        std::vector<double> a ((size_t) r.channels()), b ((size_t) r.channels());
        double diff = 0;
        for (int i = 0; i < 100; ++i)
        {
            im::ObjectMeta m;
            m.position.cartesian = true;
            m.position.x = std::sin (i * 0.37); m.position.y = std::cos (i * 0.53); m.position.z = std::sin (i * 0.71) * 0.9;
            m.width = (i % 3) * 0.2; m.height = (i % 4) * 0.1; m.depth = (i % 5) * 0.1;
            r.gains (m, *st, a.data());
            im::ObjectMeta q = m;
            q.position.cartesian = false;
            ir::conversion::extentCartToPolar ({ m.position.x, m.position.y, m.position.z }, m.width, m.depth, m.height,
                                               q.position.azimuth, q.position.elevation, q.position.distance, q.width, q.height, q.depth);
            r.gains (q, *st, b.data());
            for (size_t k = 0; k < a.size(); ++k) diff = std::max (diff, std::abs (a[k] - b[k]));
        }
        check (says && diff < 1e-12, "Immersive renderer: on 9.1.6 (outside BS.2051) a Cartesian object renders as BS.2127's conversion to polar, and the renderer says so; every BS.2051 preset keeps the allocentric path (difference "
                                         + juce::String (diff, 15) + ")");
    }

    inline void tests()
    {
        earTests();
        conversionTests();
        allocationTests();
        edgeTests();
    }
}

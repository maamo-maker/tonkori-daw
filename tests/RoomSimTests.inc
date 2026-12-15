// Included by EngineSelfTest.cpp after PresetsSpaceTests.inc. Group 120, lane D (Build 57): Space's room simulator
// (src/fx/RoomSim.h, Space > Room Simulator) and the Tonkori room library. The simulator is checked against the
// physics it rests on, each part by something it does not itself compute:
//   - the air's absorption against the ISO 9613-2 table (Table 2, five climates);
//   - Eyring's and Sabine's formulas against the same sums done by hand;
//   - the late part's statistical level (4 pi c / V per second) against the image sources' own energy;
//   - the direct sound and the floor and ceiling reflections at their path lengths, sample for sample, at 1/r;
//   - each microphone pattern's gain toward the source;
// and the library: every room's decay inside what is published for its kind, every room's measured decay (T30,
// ISO 3382) within 10 % of its Eyring time, band by band; each room a Space preset of the same name and settings,
// played through Space within 10 %; written as IR files that read back the same.

#include "fx/RoomSim.h"

namespace tonkori::fx
{
    int spaceRoomSimulatorIndex();
    int spaceWriteRoomLibraryForTest (const juce::File& folder, double rate, juce::String& error);
}

namespace roomsimtest
{
    namespace fx = tonkori::fx;
    namespace rs = tonkori::fx::room;
    namespace rf = tonkori::fx::room;
    using presetspacetest::rate;

    inline const rs::LibraryRoom& byName (const char* name)
    {
        for (auto& lr : rs::library()) if (juce::String (lr.name) == name) return lr;
        return rs::library().front();
    }

    inline double db (double x) { return 20.0 * std::log10 (juce::jmax (1.0e-300, x)); }
    inline double dist (const rs::Vec& a, const rs::Vec& b) { return std::sqrt (std::pow (a[0] - b[0], 2.0) + std::pow (a[1] - b[1], 2.0) + std::pow (a[2] - b[2], 2.0)); }
    inline juce::String fmt (double v, int d = 3) { return juce::String (v, d); }

    /** Energy of samples [from, to) seconds, all paths. */
    inline double energy (const rs::Ir& ir, double from, double to)
    {
        double e = 0;
        for (auto& c : ir)
            for (size_t i = (size_t) (from * rate); i < (size_t) (to * rate) && i < c.size(); ++i) e += c[i] * c[i];
        return e;
    }

    inline void air()
    {
        // ISO 9613-2:1996, Table 2: attenuation in dB/km at 63 Hz to 8 kHz for five climates (computed there from ISO 9613-1)
        struct Row { double temp, rh; double v[8]; };
        const Row rows[] { { 10, 70, { 0.1, 0.4, 1.0, 1.9, 3.7, 9.7, 32.8, 117 } }, { 20, 70, { 0.1, 0.3, 1.1, 2.8, 5.0, 9.0, 22.9, 76.6 } },
                           { 30, 70, { 0.1, 0.3, 1.0, 3.1, 7.4, 12.7, 23.1, 59.3 } }, { 15, 20, { 0.3, 0.6, 1.2, 2.7, 8.2, 28.2, 88.8, 202 } },
                           { 15, 50, { 0.1, 0.5, 1.2, 2.2, 4.2, 10.8, 36.2, 129 } }, { 15, 80, { 0.1, 0.3, 1.1, 2.4, 4.1, 8.3, 23.7, 82.8 } } };
        const double f[8] { 63, 125, 250, 500, 1000, 2000, 4000, 8000 };
        int bad = 0;
        double worst = 0;
        juce::String where;
        for (auto& r : rows)
            for (int i = 0; i < 8; ++i)
            {
                const double got = rs::airDbPerMetre (f[i], r.temp, r.rh) * 1000.0;
                const double err = std::abs (got - r.v[i]);
                const double allowed = juce::jmax (0.06, 0.03 * r.v[i]);      // the table rounds to 0.1 dB/km below 10, 3 figures above
                if (err > allowed) { ++bad; where << " " << (int) f[i] << " Hz at " << (int) r.temp << " C " << (int) r.rh << " %: " << fmt (got, 2) << " for " << fmt (r.v[i], 1) << ";"; }
                if (r.v[i] >= 1.0) worst = juce::jmax (worst, err / r.v[i]);
            }
        check (bad == 0, "Room simulator: the air's absorption (ISO 9613-1) matches the ISO 9613-2 table, 48 values, 63 Hz to 8 kHz in six climates "
                         "(within the table's rounding; from 1 dB/km up, at most " + fmt (100.0 * worst, 1) + " % apart)" + where);
    }

    inline void formulas()
    {
        rs::Room r;
        r.length = 10; r.width = 8; r.height = 4;
        const double c = rs::soundSpeed (20.0), V = 320.0, S = 2.0 * (80.0 + 40.0 + 32.0);
        const double eyring = 24.0 * std::log (10.0) * V / (c * (-S * std::log (1.0 - 0.2)));
        const double sabine = 24.0 * std::log (10.0) * V / (c * S * 0.2);
        const double e = rs::decayTimes (r, true, false, 0.2)[3], s = rs::decayTimes (r, false, false, 0.2)[3];
        const double e1 = rs::decayTimes (r, true, false, 0.01)[3], s1 = rs::decayTimes (r, false, false, 0.01)[3];
        check (std::abs (e / eyring - 1.0) < 1e-9 && std::abs (s / sabine - 1.0) < 1e-9 && e < s && std::abs (e1 / s1 - 1.0) < 0.01
                 && std::abs (c - 343.2) < 0.1,
               "Room simulator: Eyring " + fmt (e) + " s and Sabine " + fmt (s) + " s for a 10 x 8 x 4 m room at 20 % absorption, as worked by hand; "
               "Eyring shorter, the two within 1 % at 1 % absorption; sound at " + fmt (c, 1) + " m/s at 20 C");

        // the air's share: 4mV
        rs::Room big;
        big.length = 60; big.width = 40; big.height = 20;
        const double m = rs::airM (4000.0, 20.0, 50.0), Vb = 48000.0, Sb = 2.0 * (2400.0 + 1200.0 + 800.0);
        const double withAir = 24.0 * std::log (10.0) * Vb / (c * (-Sb * std::log (0.9) + 4.0 * m * Vb));
        check (std::abs (rs::decayTimes (big, true, true, 0.1)[5] / withAir - 1.0) < 1e-9 && withAir < rs::decayTimes (big, true, false, 0.1)[5],
               "Room simulator: the air's absorption (4mV) shortens a 48,000 m3 room's 4 kHz decay to " + fmt (withAir, 2) + " s, as worked by hand");
    }

    /** The late part's level (the diffuse field's statistics) against the image sources' energy, 20 to 80 ms. */
    inline void lateLevel()
    {
        juce::String all;
        double worst = 0;
        for (double alpha : { 0.05, 0.1, 0.2 })
            for (int mics = 0; mics < 3; ++mics)
            {
                rs::Room r;
                r.length = 9; r.width = 7; r.height = 3.5; r.distance = 3; r.sourceWidth = 1.5; r.mics = mics;
                rs::Options o;
                o.air = false; o.split = false; o.crossfade = false; o.match = false; o.uniformAlpha = alpha; o.earlyEndSeconds = 0.4; o.maxSeconds = 0.5;
                auto early = o; early.late = false;
                auto late = o;  late.early = false;
                const double d = 10.0 * std::log10 (energy (rs::render (r, rate, early), 0.02, 0.08) / energy (rs::render (r, rate, late), 0.02, 0.08));
                worst = juce::jmax (worst, std::abs (d));
                all << " " << (int) std::lround (alpha * 100) << "%/" << mics << ": " << (d >= 0 ? "+" : "") << fmt (d, 2);
            }
        check (worst <= 1.5, "Room simulator: the late part's statistical level (4 pi c / V a second) agrees with the image sources' own energy "
                             "from 20 to 80 ms within 1.5 dB, at 5, 10 and 20 % absorption, for all three microphone pairs (dB:" + all + ")");
    }

    inline void arrivals()
    {
        // an empty, flat-walled hall: the direct sound, then the floor's and the ceiling's reflections
        rs::Room r;
        r.length = 30; r.width = 30; r.height = 4; r.distance = 5; r.sourceWidth = 0.5; r.mics = 0;
        rs::Options o;
        o.air = false; o.split = false; o.late = false; o.crossfade = false; o.uniformAlpha = 0.36; o.earlyEndSeconds = 0.03; o.maxSeconds = 0.05;
        const auto g = rs::geometry (r);
        const auto ir = rs::render (r, rate, o);
        const double c = rs::soundSpeed (20.0), beta = std::sqrt (1.0 - 0.36);
        // the direct sound; the floor's and the ceiling's reflections; then floor-and-ceiling and ceiling-and-floor
        auto image = [&] (double z) { auto v = g.source[0]; v[2] = z; return v; };
        const double zs = g.source[0][2], H = r.height;
        const double dd = dist (g.source[0], g.mic[0]), df = dist (image (-zs), g.mic[0]), dc = dist (image (2.0 * H - zs), g.mic[0]);
        const double dfc = dist (image (zs - 2.0 * H), g.mic[0]), dcf = dist (image (zs + 2.0 * H), g.mic[0]);
        auto at = [&] (double d) { return (size_t) std::llround (d / c * rate); };
        const auto& h = ir[0];
        const std::pair<double, double> expected[] { { dd, 1.0 }, { df, beta }, { dc, beta }, { dfc, beta * beta }, { dcf, beta * beta } };
        bool ok = true;
        for (auto& [d, gain] : expected) ok = ok && at (d) < h.size() && std::abs (h[at (d)] * d / gain - 1.0) < 1e-9;
        int others = 0;
        for (size_t i = 0; i < h.size(); ++i)
        {
            bool known = false;
            for (auto& e : expected) known = known || i == at (e.first);
            if (h[i] != 0.0 && ! known) ++others;
        }
        check (ok && others == 0,
               "Room simulator: in a 30 x 30 x 4 m room (walls 10 m and more away) the direct sound arrives at " + fmt (dd / c * 1000.0, 2) + " ms at 1/r, the floor's "
               "reflection at " + fmt (df / c * 1000.0, 2) + " ms and the ceiling's at " + fmt (dc / c * 1000.0, 2) + " ms at 0.8/r (64 % of the energy kept), floor-and-ceiling at "
               + fmt (dfc / c * 1000.0, 2) + " and " + fmt (dcf / c * 1000.0, 2) + " ms at 0.64/r, each on its path length's sample, nothing else within 30 ms");

        // with real surfaces, the air and the band filters (zero phase, adding back to 1): the direct sound keeps its sample and its level
        rs::Room near;
        near.distance = 2.0; near.sourceWidth = 0.5; near.mics = 0;
        const auto gn = rs::geometry (near);
        const auto hn = rs::render (near, rate)[0];
        const double dn = dist (gn.source[0], gn.mic[0]);
        size_t peak = 0;
        for (size_t i = 0; i < hn.size(); ++i) if (std::abs (hn[i]) > std::abs (hn[peak])) peak = i;
        const double level = db (hn[peak] * dn);
        check (peak == at (dn) && std::abs (level) < 0.5,
               "Room simulator: through the band filters and the air, the default room's direct sound at 2 m lands on its sample (" + juce::String ((int) peak)
               + ", expected " + juce::String ((int) at (dn)) + ") at 1/r (" + fmt (level, 2) + " dB; the air takes a little of the top octave)");
    }

    inline void patterns()
    {
        juce::String all;
        bool ok = true;
        for (int mics = 0; mics < 3; ++mics)
        {
            rs::Room r;
            r.length = 20; r.width = 12; r.height = 6; r.distance = 4; r.sourceWidth = 0; r.mics = mics;
            rs::Options o;
            o.air = false; o.split = false; o.late = false; o.crossfade = false; o.uniformAlpha = 1.0; o.earlyEndSeconds = 0.05; o.maxSeconds = 0.06;
            const auto g = rs::geometry (r);
            const auto ir = rs::render (r, rate, o);
            for (int m = 0; m < 2; ++m)
            {
                const double d = dist (g.source[0], g.mic[m]);
                const rs::Vec u { (g.source[0][0] - g.mic[m][0]) / d, (g.source[0][1] - g.mic[m][1]) / d, (g.source[0][2] - g.mic[m][2]) / d };
                const double gain = (1.0 - g.order) + g.order * (g.axis[m][0] * u[0] + g.axis[m][1] * u[1] + g.axis[m][2] * u[2]);
                double peak = 0;
                for (auto v : ir[(size_t) m]) peak = juce::jmax (peak, std::abs (v));
                ok = ok && std::abs (peak * d / gain - 1.0) < 1e-6;
                if (m == 0) all << " " << rs::micNames()[(size_t) mics] << " " << fmt (db (gain), 2) << " dB;";
            }
        }
        // crossed figure-eights at 90 degrees: each 45 degrees off its axis, about -3 dB; the cardioids 55 degrees off, about -1 dB
        check (ok, "Room simulator: each microphone pair hears a source straight ahead at its pattern's gain, at 1/r, in an anechoic room (" + all + ")");
    }

    struct Measured { double mid = 0; std::array<double, 5> bands {}; };
    inline Measured measureIr (const rs::Ir& ir)
    {
        Measured m;
        const double f[5] { 250, 500, 1000, 2000, 4000 };
        for (int k : { 0, 3 })
        {
            m.mid += 0.5 * presetspacetest::rtMid (ir[(size_t) k]);
            for (int b = 0; b < 5; ++b) m.bands[(size_t) b] += 0.5 * presetspacetest::t30 (presetspacetest::octave (ir[(size_t) k], f[b]));
        }
        return m;
    }

    inline void library()
    {
        const double f[5] { 250, 500, 1000, 2000, 4000 };
        for (auto& lr : rs::library())
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            rs::RenderInfo info;
            const auto ir = rs::render (lr.room, rate, {}, &info);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            const auto m = measureIr (ir);
            const double eyring = rs::midOf (info.decay);
            juce::String bandsText, off;
            for (int b = 0; b < 5; ++b)
            {
                const double want = info.decay[(size_t) b + 1];
                bandsText << " " << (int) f[b] << " " << fmt (m.bands[(size_t) b], 2) << "/" << fmt (want, 2);
                if (std::abs (m.bands[(size_t) b] / want - 1.0) > 0.10) off << " " << (int) f[b] << " Hz";
            }
            bool clamped = false;                     // the late level held at its 6 dB limit, 250 Hz to 4 kHz
            for (int k = 1; k <= 5; ++k) clamped = clamped || info.lateMatch[(size_t) k] <= 0.5001 || info.lateMatch[(size_t) k] >= 1.9999;
            check (eyring >= lr.publishedLow && eyring <= lr.publishedHigh && std::abs (m.mid / eyring - 1.0) <= 0.10 && off.isEmpty() && ! clamped,
                   juce::String ("Room library: ") + lr.name + " (" + fmt (rs::volume (lr.room), 0) + " m3): decay " + fmt (m.mid, 2) + " s measured, "
                   + fmt (eyring, 2) + " s Eyring, published " + fmt (lr.publishedLow, 2) + " to " + fmt (lr.publishedHigh, 2) + " s; octaves measured/Eyring"
                   + bandsText + (off.isEmpty() ? juce::String() : ", off by more than 10 % at" + off)
                   + "; late level " + fmt (db (info.lateMatch[2]), 1) + " dB from the diffuse field's; rendered in " + fmt (ms, 0) + " ms");
        }

        // the same room, the same response; mirrored sides alike
        const auto& hall = byName ("Full Concert Hall").room;
        const auto a = rs::render (hall, rate), b = rs::render (hall, rate);
        auto e = [] (const std::vector<double>& v) { double s = 0; for (auto x : v) s += x * x; return s; };
        const double ll = 10 * std::log10 (e (a[0]) / e (a[3])), lr = 10 * std::log10 (e (a[1]) / e (a[2]));
        check (a == b && std::abs (ll) < 0.5 && std::abs (lr) < 0.5,
               "Room simulator: the same room renders the same response, sample for sample; left and right sides alike (LL/RR " + fmt (ll, 2) + " dB, LR/RL " + fmt (lr, 2) + " dB)");

        // the largest room, in time for a knob turn
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto big = rs::render (rs::library().back().room, rate);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        check (ms < 3000.0 && big[0].size() > (size_t) (rate * 5), "Room simulator: the largest library room (" + juce::String (rs::library().back().name) + ", "
                                                                   + fmt (big[0].size() / rate, 1) + " s of response) renders in " + fmt (ms, 0) + " ms (under 3 s)");
    }

    /** Every library room is a Space preset of the same name, category and settings, and plays through Space as measured. */
    inline void presets()
    {
        const auto all = fx::create ("fx.space")->factoryPresets();
        const int roomIndex = fx::spaceRoomSimulatorIndex();
        juce::StringArray missing, differing, extra;
        auto near = [] (float a, double b) { return std::abs ((double) a - b) <= 1e-3 * juce::jmax (1.0, std::abs (b)); };
        for (auto& lr : rs::library())
        {
            const fx::Preset* found = nullptr;
            for (auto& pr : all) if (pr.name == lr.name) found = &pr;
            if (found == nullptr) { missing.add (lr.name); continue; }
            auto v = [&] (const char* id) { auto it = found->values.find (id); return it != found->values.end() ? it->second : -1.0f; };
            const auto& r = lr.room;
            const bool same = (int) v ("ir") == roomIndex && near (v ("roomLength"), r.length) && near (v ("roomWidth"), r.width) && near (v ("roomHeight"), r.height)
                              && (int) v ("floor") == r.floor && (int) v ("floorCover") == r.floorCover && near (v ("floorCoverage"), r.floorCoverage)
                              && (int) v ("walls") == r.walls && (int) v ("wallCover") == r.wallCover && near (v ("wallCoverage"), r.wallCoverage)
                              && (int) v ("ceiling") == r.ceiling && near (v ("distance"), r.distance) && near (v ("sources"), r.sourceWidth)
                              && (int) v ("mics") == r.mics && found->category == lr.category;
            if (! same) differing.add (lr.name);
        }
        for (auto& pr : all)
        {
            auto it = pr.values.find ("ir");
            if (it == pr.values.end() || (int) it->second != roomIndex) continue;
            bool known = false;
            for (auto& lr : rs::library()) known = known || pr.name == lr.name;
            if (! known) extra.add (pr.name);
        }
        check (missing.isEmpty() && differing.isEmpty() && extra.isEmpty(),
               "Room library: each of the " + juce::String ((int) rs::library().size()) + " rooms is a Space preset with its settings and category"
               + (missing.isEmpty() ? juce::String() : "; missing: " + missing.joinIntoString (", "))
               + (differing.isEmpty() ? juce::String() : "; differing: " + differing.joinIntoString (", "))
               + (extra.isEmpty() ? juce::String() : "; Room Simulator presets not in the library: " + extra.joinIntoString (", ")));

        // played through Space: the chamber music hall preset (also the room simulator's defaults)
        presetspacetest::Entry entry;
        entry.processor = "fx.space";
        for (auto& pr : all) if (pr.name == juce::String ("Chamber Music Hall")) entry.preset = pr;
        auto sp = presetspacetest::make (entry, nullptr);
        presetspacetest::setParam (*sp, "mix", 100.0f);
        const bool ready = presetspacetest::settleSpace (*sp);
        const auto out = presetspacetest::run (*sp, presetspacetest::impulse (4.0), nullptr);
        const double mid = 0.5 * (presetspacetest::rtMid (out[0]) + presetspacetest::rtMid (out[1]));
        const auto r = byName ("Chamber Music Hall").room;
        const double eyring = rs::midOf (rs::decayTimes (r));
        auto fresh = fx::create ("fx.space");
        bool defaultsAreTheHall = true;
        for (auto& [id, value] : entry.preset.values)
            if (id != "ir")
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fresh->apvts.getParameter (id)))
                    defaultsAreTheHall = defaultsAreTheHall && std::abs (rp->convertFrom0to1 (rp->getDefaultValue()) - value) < 1e-3f;
        check (ready && std::abs (mid / eyring - 1.0) <= 0.10 && defaultsAreTheHall,
               "Space > Room Simulator: the Chamber Music Hall preset plays with a decay of " + fmt (mid, 2) + " s (Eyring " + fmt (eyring, 2)
               + " s); its settings are the room simulator's defaults");
    }

    inline void files (const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("Tonkori Rooms");
        folder.deleteRecursively();
        juce::String error;
        const int n = fx::spaceWriteRoomLibraryForTest (folder, rate, error);
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        int good = 0;
        double hallMid = 0;
        for (auto& lr : rs::library())
        {
            const auto f = folder.getChildFile (juce::String (lr.name) + ".wav");
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr || r->numChannels != 4 || std::abs (r->sampleRate - rate) > 0.5 || r->bitsPerSample != 32) continue;
            juce::AudioBuffer<float> b (4, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            float peak = 0;
            for (int c = 0; c < 4; ++c) peak = juce::jmax (peak, b.getMagnitude (c, 0, b.getNumSamples()));
            if (std::abs (db (peak) + 6.02) > 0.1) continue;
            ++good;
            if (juce::String (lr.name) == "Full Concert Hall")
            {
                std::vector<double> ll (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
                hallMid = presetspacetest::rtMid (ll);
            }
        }
        const double eyring = rs::midOf (rs::decayTimes (byName ("Full Concert Hall").room));
        check (error.isEmpty() && n == (int) rs::library().size() && good == n && std::abs (hallMid / eyring - 1.0) <= 0.10,
               "Room library files: " + juce::String (good) + " of " + juce::String ((int) rs::library().size()) + " rooms written as 4-channel, 48 kHz, 32-bit float WAVs "
               "(LL, LR, RL, RR) peaking at -6 dBFS; the concert hall's file reads back with a decay of " + fmt (hallMid, 2) + " s (Eyring " + fmt (eyring, 2) + " s)"
               + (error.isEmpty() ? juce::String() : "; " + error));
        folder.deleteRecursively();
    }

    /** Space swaps in a new response on the audio thread. Found on the Mac (run 49194668535): the M18 check of an IR file
        failed once in 25 runs, its left peak at sample 1024 instead of 48, because the new response faded in over 20 ms
        even though nothing was sounding, so its first 2 ms played at a twentieth of their level. */
    inline void spaceSwap (const juce::File& dir)
    {
        // two IR files, each an impulse at 100 samples in both channels (Space trims to 1 ms before it: 48)
        auto irFile = [&] (const char* name, float gain)
        {
            juce::AudioBuffer<float> b (2, 4800);
            b.clear();
            b.setSample (0, 100, gain); b.setSample (1, 100, gain);
            const auto f = dir.getChildFile (name);
            writeWav (f, b, rate, 32);
            return f;
        };
        const auto a = irFile ("swap_a.wav", 1.0f), b = irFile ("swap_b.wav", 0.5f);
        auto sp = fx::create ("fx.space");
        sp->setPlayConfigDetails (2, 2, rate, 512);
        sp->prepareToPlay (rate, 512);
        presetspacetest::setParam (*sp, "mix", 100.0f);
        presetspacetest::setParam (*sp, "lowCut", 10.0f);
        presetspacetest::setParam (*sp, "highCut", 22000.0f);
        const bool settled = presetspacetest::settleSpace (*sp);               // the built-in response, taken
        // A, built while nothing plays: wait for it without running a block, so it is taken in the first block below
        fx::spaceLoadForTest (*sp, a);
        const bool builtA = fx::spaceWaitForTest (*sp, 5000);
        const auto out = presetspacetest::run (*sp, presetspacetest::impulse (0.5), nullptr);
        const auto later = presetspacetest::run (*sp, presetspacetest::impulse (0.5), nullptr);   // the same impulse once any fade is over
        auto peakAt = [] (const std::vector<double>& v) { size_t k = 0; for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i]) > std::abs (v[k])) k = i; return k; };
        const double full = later[0][48], ratio = std::abs (full) > 1e-12 ? out[0][48] / full : 0.0, ratioR = std::abs (later[1][48]) > 1e-12 ? out[1][48] / later[1][48] : 0.0;
        check (settled && builtA && peakAt (out[0]) == 48 && peakAt (out[1]) == 48 && std::abs (full) > 1e-3 && std::abs (ratio - 1.0) < 1e-9 && std::abs (ratioR - 1.0) < 1e-9,
               "Space: a response that arrives while nothing is sounding plays at full level from its first sample (peaks at " + juce::String ((int) peakAt (out[0]))
               + " and " + juce::String ((int) peakAt (out[1])) + "; at sample 48, " + fmt (ratio, 3) + " and " + fmt (ratioR, 3) + " of the same impulse 0.5 s later; expected 1.000)");

        // B, built while A sounds a 1 kHz tone: it still fades in over 20 ms (no click)
        const double f = 1000.0;
        auto tone = [&] (size_t from, size_t n) { presetspacetest::Stereo s (2, std::vector<double> (n)); for (size_t i = 0; i < n; ++i) s[0][i] = s[1][i] = 0.5 * std::sin (2.0 * rf::piR * f * (double) (from + i) / rate); return s; };
        const size_t first = (size_t) rate;
        presetspacetest::run (*sp, tone (0, first), nullptr);
        fx::spaceLoadForTest (*sp, b);
        const bool builtB = fx::spaceWaitForTest (*sp, 5000);
        const auto after = presetspacetest::run (*sp, tone (first, (size_t) (0.2 * rate)), nullptr);
        auto rms = [&] (size_t from, size_t to) { double e = 0; for (size_t i = from; i < to; ++i) e += after[0][i] * after[0][i]; return std::sqrt (e / (double) (to - from)); };
        const double start = rms (48, 144), steady = rms (2400, 4800);          // B's first 2 ms, and after its 20 ms fade
        check (builtB && steady > 1e-3 && start < 0.2 * steady,
               "Space: a response that arrives while the reverb is sounding still fades in over 20 ms: its first 2 ms at " + fmt (start / std::max (1e-12, steady), 2)
               + " of the level it settles at (under 0.2)");
    }

    inline void tests (const juce::File& dir)
    {
        air();
        formulas();
        lateLevel();
        arrivals();
        patterns();
        library();
        presets();
        files (dir);
        spaceSwap (dir);
    }
}

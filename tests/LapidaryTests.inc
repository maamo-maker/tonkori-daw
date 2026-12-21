// Included by EngineSelfTest.cpp. Group 191 (main line, Build 65): Lapidary, the microphone simulator. Written
// before the code. Held to its data and to the brief of 13 Dec: each model's response within a stated tolerance of
// the published curve; proximity against distance and the angle as a first-order capsule's physics says; the
// electronics' THD set by the published maximum SPL; the aliasing floor; the latency reported; 64-bit end to end; the
// null at neutral; the audio thread's rules; and nothing of a maker's name in what the plug-in shows.

#include "AllocationCounter.h"
#include "fx/mics/MicDsp.h"
#if __has_include (<TonkoriMics.h>)
 #include <TonkoriMics.h>
#endif

namespace lapidarytest
{
    namespace fx = tonkori::fx;
    namespace mc = tonkori::fx::mics;
    constexpr int block = 512;

    inline std::unique_ptr<fx::Processor> make (double rate = 48000.0)
    {
        auto p = fx::create ("fx.lapidary");
        if (p == nullptr) return {};
        p->setNonRealtime (true);                     // filters designed in line, so every render is deterministic
        p->setPlayConfigDetails (2, 2, rate, block);
        p->prepareToPlay (rate, block);
        return p;
    }

    inline void set (fx::Processor& p, const char* id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }
    inline void setModel (fx::Processor& p, const juce::String& id) { set (p, "mic", (float) mc::indexOf (id)); }
    inline void setWith (fx::Processor& p, const juce::String& id) { set (p, "with", (float) mc::indexOf (id)); }
    inline void setPattern (fx::Processor& p, mc::Pattern pt) { set (p, "pattern", (float) (int) pt); }

    /** Runs l and r through in double, block by block, in place. */
    inline void run (fx::Processor& p, std::vector<double>& l, std::vector<double>& r)
    {
        juce::MidiBuffer midi;
        for (size_t i = 0; i < l.size(); i += block)
        {
            const int n = (int) std::min<size_t> (block, l.size() - i);
            double* ch[2] { l.data() + i, r.data() + i };
            juce::AudioBuffer<double> b (ch, 2, n);
            p.processBlock (b, midi);
        }
    }

    /** The magnitude response (dB) of the processor as set, from an impulse: n-point FFT, bins as returned. */
    inline std::vector<double> response (fx::Processor& p, int n)
    {
        std::vector<double> l ((size_t) n, 0.0), r ((size_t) n, 0.0);
        l[0] = r[0] = 1.0;
        run (p, l, r);
        std::vector<std::complex<double>> c ((size_t) n);
        for (int i = 0; i < n; ++i) c[(size_t) i] = l[(size_t) i];
        mc::fft (c, false);
        std::vector<double> db ((size_t) n / 2 + 1);
        for (int k = 0; k <= n / 2; ++k) db[(size_t) k] = 20.0 * std::log10 (std::abs (c[(size_t) k]) + 1.0e-30);
        return db;
    }
    inline double at (const std::vector<double>& db, double f, double rate)
    {
        const int n = (int) (db.size() - 1) * 2;
        const double pos = f * n / rate;
        const int k = (int) pos;
        const double t = pos - k;
        return db[(size_t) k] + t * (db[(size_t) k + 1] - db[(size_t) k]);
    }

    /** A sine's THD+N-free THD: harmonics 2 to 9 against the fundamental, from a Blackman-Harris FFT of the
        settled second half. Also the largest non-harmonic bin below 20 kHz (aliasing), relative to the fundamental. */
    struct Distortion { double thd = 0.0, alias = -400.0; };
    inline Distortion distortion (fx::Processor& p, double f, double amp, double rate)
    {
        const int n = 65536;
        std::vector<double> l ((size_t) n * 2), r;
        // a whole number of cycles in the analysis window
        const double fr = std::round (f * n / rate) * rate / n;
        for (int i = 0; i < n * 2; ++i) l[(size_t) i] = amp * std::sin (2.0 * mc::pi * fr * i / rate);
        r = l;
        run (p, l, r);
        std::vector<std::complex<double>> c ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.35875 - 0.48829 * std::cos (2 * mc::pi * i / n) + 0.14128 * std::cos (4 * mc::pi * i / n) - 0.01168 * std::cos (6 * mc::pi * i / n);
            c[(size_t) i] = l[(size_t) (n + i)] * w;
        }
        mc::fft (c, false);
        auto power = [&] (double hz)
        {
            const int k = (int) std::round (hz * n / rate);
            double s = 0;
            for (int j = std::max (1, k - 6); j <= std::min (n / 2 - 1, k + 6); ++j) s += std::norm (c[(size_t) j]);
            return s;
        };
        const double fund = power (fr);
        double h = 0;
        for (int m = 2; m <= 9; ++m) if (fr * m < rate * 0.5) h += power (fr * m);
        Distortion d;
        d.thd = std::sqrt (h / fund) * 100.0;
        // aliasing: any bin below 20 kHz that is not near a harmonic
        double worst = 0;
        for (int k = (int) (100.0 * n / rate); k < (int) (20000.0 * n / rate); ++k)
        {
            const double hz = k * rate / n;
            const double ratio = hz / fr;
            if (std::abs (ratio - std::round (ratio)) * fr < 30.0) continue;
            worst = std::max (worst, std::norm (c[(size_t) k]));
        }
        const int kf = (int) std::round (fr * n / rate);
        d.alias = 10.0 * std::log10 (worst / std::norm (c[(size_t) kf]) + 1.0e-40);
        return d;
    }

    inline std::vector<std::pair<double, double>> readCsv (const juce::String& rel)
    {
        std::vector<std::pair<double, double>> pts;
        for (auto& line : juce::StringArray::fromLines (juce::File (TONKORI_SOURCE_DIR).getChildFile (rel).loadFileAsString()))
        {
            if (line.isEmpty() || ! juce::CharacterFunctions::isDigit (line[0])) continue;
            const auto parts = juce::StringArray::fromTokens (line.replaceCharacter (',', '.'), ";", "");
            if (parts.size() >= 2) pts.push_back ({ parts[0].getDoubleValue(), parts[1].getDoubleValue() });
        }
        return pts;
    }

    inline void tests()
    {
        const double rate = 48000.0;

        // ===== built in: double precision, category, latency, the roster
        {
            auto p = make();
            check (p != nullptr && p->supportsDoublePrecisionProcessing() && p->getLatencySamples() == mc::latency
                       && p->info.category == "Saturation & Colour" && p->info.name == "Lapidary",
                   "Lapidary: built in, processes in double precision, reports its " + juce::String (mc::latency) + " samples of latency");
            juce::StringArray names;
            bool ok = mc::models().front().isReference();
            for (auto& m : mc::models()) { ok = ok && ! names.contains (m.name) && ! m.patterns.empty() && m.groups.size() > 0; names.add (m.name); }
            check (ok && mc::models().size() >= 11, "Lapidary: the Reference first, then " + juce::String ((int) mc::models().size() - 1) + " models, names unique, each with a pattern and a group");
        }

        // ===== nothing of a maker's name in what the plug-in shows
        {
            const juce::StringArray makers { "soyuz", "neumann", "telefunken", "sony", "schoeps", "shure", "akg", "royer", "rca", "aea",
                                             "sennheiser", "dpa", "coles", "beyer", "electro-voice", "audio-technica", "rode", "lauten", "peluso", "mojave" };
            juce::StringArray found;
            auto look = [&] (const juce::String& what, const juce::String& s)
            {
                const auto t = s.toLowerCase();
                for (auto& mk : makers)
                    for (int at = t.indexOf (mk); at >= 0; at = t.indexOf (at + 1, mk))
                    {
                        const bool startsWord = at == 0 || ! juce::CharacterFunctions::isLetter (t[at - 1]);
                        const bool endsWord = at + mk.length() >= t.length() || ! juce::CharacterFunctions::isLetter (t[at + mk.length()]);
                        if (startsWord && endsWord) { found.add (what + ": \"" + s + "\""); break; }
                    }
            };
            for (auto& m : mc::models()) { look ("name", m.name); look ("character", m.character); look ("body", m.body); for (auto& g : m.groups) look ("group", g); }
            auto p = make();
            look ("plug-in", p->info.name + " " + p->info.blurb);
            for (auto* prm : p->getParameters()) for (auto& v : dynamic_cast<juce::AudioProcessorParameterWithID*> (prm) != nullptr ? prm->getAllValueStrings() : juce::StringArray()) look ("choice", v);
            check (found.isEmpty(), "Lapidary: no maker's name in a model's name, character, body, group or any choice" + (found.isEmpty() ? juce::String() : ": " + found.joinIntoString ("; ")));
        }

        // ===== the null at neutral: the input, bit for bit, the latency later (double and float paths)
        {
            const int n = 48000;
            juce::Random rnd (191);
            std::vector<double> x ((size_t) n);
            for (auto& v : x) v = (rnd.nextDouble() * 2 - 1) * 0.5 + 1.0e-13 * (rnd.nextDouble() * 2 - 1);
            auto p = make();
            setModel (*p, "reference"); setWith (*p, "reference"); set (*p, "angle", 0.0f); set (*p, "dist", 100.0f); set (*p, "elec", 1.0f);
            auto l = x, r = x;
            run (*p, l, r);
            bool exact = true;
            for (int i = 0; i < n; ++i) exact = exact && l[(size_t) i] == (i < mc::latency ? 0.0 : x[(size_t) (i - mc::latency)]);
            // the float path
            auto q = make();
            setModel (*q, "reference"); setWith (*q, "reference");
            juce::AudioBuffer<float> fb (2, n);
            for (int i = 0; i < n; ++i) fb.setSample (0, i, (float) x[(size_t) i]), fb.setSample (1, i, (float) x[(size_t) i]);
            juce::MidiBuffer midi;
            for (int i = 0; i < n; i += block)
            {
                juce::AudioBuffer<float> part (fb.getArrayOfWritePointers(), 2, i, std::min (block, n - i));
                q->processBlock (part, midi);
            }
            bool exactF = true;
            for (int i = mc::latency; i < n; ++i) exactF = exactF && fb.getSample (0, i) == (float) x[(size_t) (i - mc::latency)];
            check (exact && exactF, "Lapidary: Reference through Reference, on axis at 1 m, gives the input bit for bit, " + juce::String (mc::latency) + " samples later (double and float)");
        }

        // ===== each model's response within tolerance of its published curve (on axis, 1 m, electronics off)
        {
            juce::StringArray bad;
            int checked = 0;
            for (double fs : { 44100.0, 48000.0, 96000.0 })
                for (int mi = 1; mi < (int) mc::models().size(); ++mi)
                {
                    const auto& m = mc::models()[(size_t) mi];
                    for (auto& pc : m.patterns)
                    {
                        auto p = make (fs);
                        set (*p, "mic", (float) mi); setPattern (*p, pc.pattern); setWith (*p, "reference");
                        set (*p, "angle", 0.0f); set (*p, "dist", 100.0f); set (*p, "elec", 0.0f);
                        const int n = mc::designSize (fs) * 2;
                        const auto db = response (*p, n);
                        const double ref = at (db, 1000.0, fs);
                        double worstSmooth = 0, worstRaw = 0, fWorst = 0;
                        for (int k = pc.curve->firstPublished; k <= pc.curve->lastPublished; ++k)
                        {
                            const double f = mc::gridFrequency (k);
                            if (f < 30.0 || f > 16000.0) continue;
                            const double e = std::abs ((at (db, f, fs) - ref) - pc.curve->db[(size_t) k]);
                            if (e > worstSmooth) { worstSmooth = e; fWorst = f; }
                        }
                        // and against the published points themselves (their 1 kHz value as 0 dB)
                        const auto pts = readCsv (pc.curve->file);
                        double ref1k = 0; double best = 1.0e9;
                        for (auto& [f, v] : pts) if (std::abs (f - 1000.0) < best) { best = std::abs (f - 1000.0); ref1k = v; }
                        for (auto& [f, v] : pts)
                            if (f >= 30.0 && f <= 16000.0) worstRaw = std::max (worstRaw, std::abs ((at (db, f, fs) - ref) - (v - ref1k)));
                        ++checked;
                        if (worstSmooth > 0.5 || worstRaw > 1.5 || pts.empty())
                            bad.add (m.name + " " + mc::patternNames()[(int) pc.pattern] + " at " + juce::String (fs / 1000.0, 1) + " kHz: "
                                     + juce::String (worstSmooth, 2) + " dB from the smoothed curve (at " + juce::String (juce::roundToInt (fWorst)) + " Hz), "
                                     + juce::String (worstRaw, 2) + " dB from the published points");
                    }
                }
            check (bad.isEmpty() && checked >= 39, "Lapidary: every model and pattern within 0.5 dB of its published curve (1/24-octave smoothed) and 1.5 dB of the published points, 30 Hz to 16 kHz, at 44.1, 48 and 96 kHz ("
                                                     + juce::String (checked) + " responses)" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== proximity against distance: a first-order capsule's physics, and none for an omni
        {
            juce::StringArray bad;
            const int n = 65536;
            auto measured = [&] (const juce::String& id, mc::Pattern pt, float cm)
            {
                auto p = make();
                setModel (*p, id); setPattern (*p, pt); set (*p, "dist", cm); set (*p, "elec", 0.0f);
                return response (*p, n);
            };
            for (auto [id, pt] : { std::pair<juce::String, mc::Pattern> { "moonstone", mc::Pattern::cardioid }, { "beryl", mc::Pattern::hypercardioid }, { "beryl", mc::Pattern::omni } })
            {
                const auto far = measured (id, pt, 100.0f);
                for (float cm : { 5.0f, 15.0f, 30.0f })
                {
                    const auto near = measured (id, pt, cm);
                    const double a = mc::firstOrderA (pt), g = (1.0 - a) * mc::speedOfSound, d = cm / 100.0;
                    for (double f : { 50.0, 100.0, 200.0, 1000.0 })
                    {
                        const std::complex<double> s (0.0, 2.0 * mc::pi * f);
                        const double theory = a >= 1.0 ? 0.0 : 20.0 * std::log10 (std::abs ((s + g / d) / (s + g / mc::measuredAt)));
                        const double got = at (near, f, rate) - at (far, f, rate);
                        if (std::abs (got - theory) > 0.3)
                            bad.add (id + " " + mc::patternNames()[(int) pt] + " at " + juce::String (cm, 0) + " cm, " + juce::String (f, 0) + " Hz: " + juce::String (got, 2) + " dB, theory " + juce::String (theory, 2));
                    }
                }
            }
            check (bad.isEmpty(), "Lapidary: proximity effect as a first-order capsule's physics (within 0.3 dB at 50, 100, 200 Hz and 1 kHz; 5, 15 and 30 cm against 1 m); an omni has none"
                                      + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the angle: the first-order pattern, and the calculated narrowing above it
        {
            juce::StringArray bad;
            const int n = 65536;
            auto measured = [&] (const juce::String& id, mc::Pattern pt, float deg)
            {
                auto p = make();
                setModel (*p, id); setPattern (*p, pt); set (*p, "angle", deg); set (*p, "elec", 0.0f);
                return response (*p, n);
            };
            const auto& beryl = mc::models()[(size_t) mc::indexOf ("beryl")];
            for (auto pt : { mc::Pattern::cardioid, mc::Pattern::hypercardioid })
            {
                const auto on = measured ("beryl", pt, 0.0f);
                for (float deg : { 45.0f, 90.0f, 135.0f })
                {
                    const auto off = measured ("beryl", pt, deg);
                    const double th = deg * mc::pi / 180.0, a = mc::firstOrderA (pt);
                    const double first = 20.0 * std::log10 (std::abs (a + (1.0 - a) * std::cos (th)));
                    for (double f : { 1000.0, 4000.0, 8000.0 })
                    {
                        const double theory = first + 20.0 * std::log10 (mc::offAxisColour (beryl, f, th));
                        const double got = at (off, f, rate) - at (on, f, rate);
                        if (std::abs (got - theory) > 0.3)
                            bad.add (mc::patternNames()[(int) pt] + " at " + juce::String (deg, 0) + " degrees, " + juce::String (f / 1000.0, 0) + " kHz: " + juce::String (got, 2) + " dB, expected " + juce::String (theory, 2));
                    }
                }
            }
            // the rear of a cardioid: only the gradient's spherical-wave term is left, (c / 2d) / |j w + c / 2d0|: 31.3 dB down
            // at 1 kHz from a source 1 m away, and more as the frequency rises
            const auto rear = measured ("beryl", mc::Pattern::cardioid, 180.0f), front = measured ("beryl", mc::Pattern::cardioid, 0.0f);
            const double rejection = at (front, 1000.0, rate) - at (rear, 1000.0, rate), rejection4k = at (front, 4000.0, rate) - at (rear, 4000.0, rate);
            const double g = 0.5 * mc::speedOfSound, w = 2.0 * mc::pi * 1000.0;
            const double theoryRear = -20.0 * std::log10 (g / std::sqrt (w * w + g * g));
            check (bad.isEmpty() && std::abs (rejection - theoryRear) < 0.5 && rejection4k > 40.0,
                   "Lapidary: off axis as the pattern says (within 0.3 dB at 45, 90, 135 degrees, 1, 4 and 8 kHz), the capsule narrowing above; a cardioid's rear "
                       + juce::String (rejection, 1) + " dB down at 1 kHz from 1 m (theory " + juce::String (theoryRear, 1) + "), " + juce::String (rejection4k, 0) + " dB at 4 kHz"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== "Recorded with": recorded with one, played as another, as if recorded with the other
        {
            juce::StringArray bad;
            const int n = 65536;
            auto chain = [&] (std::initializer_list<std::pair<juce::String, juce::String>> stages)
            {
                std::vector<double> l ((size_t) n, 0.0), r ((size_t) n, 0.0);
                l[0] = r[0] = 1.0;
                for (auto& [mic, with] : stages)
                {
                    auto p = make();
                    setModel (*p, mic); setWith (*p, with); set (*p, "elec", 0.0f);
                    run (*p, l, r);
                }
                std::vector<std::complex<double>> c ((size_t) n);
                for (int i = 0; i < n; ++i) c[(size_t) i] = l[(size_t) i];
                mc::fft (c, false);
                std::vector<double> db ((size_t) n / 2 + 1);
                for (int k = 0; k <= n / 2; ++k) db[(size_t) k] = 20.0 * std::log10 (std::abs (c[(size_t) k]) + 1.0e-30);
                return db;
            };
            for (auto [a, b] : { std::pair<juce::String, juce::String> { "jade", "moonstone" }, { "hematite", "zircon" }, { "citrine", "carnelian" } })
            {
                const auto direct = chain ({ { b, "reference" } });
                const auto through = chain ({ { a, "reference" }, { b, a } });
                const auto& ma = mc::models()[(size_t) mc::indexOf (a)];
                for (double f = 50.0; f <= 15000.0; f *= std::pow (2.0, 1.0 / 6.0))
                {
                    if (mc::curveDb (*ma.patterns.front().curve, f) < -mc::maxInverseBoostDb + 1.0) continue;      // beyond the inverse's limit
                    const double e = (at (through, f, rate) - at (through, 1000.0, rate)) - (at (direct, f, rate) - at (direct, 1000.0, rate));
                    if (std::abs (e) > 0.5) { bad.add (a + " as " + b + " at " + juce::String (juce::roundToInt (f)) + " Hz: " + juce::String (e, 2) + " dB"); break; }
                }
            }
            check (bad.isEmpty(), "Lapidary: recorded with one model and played as another matches the other recorded straight (within 0.5 dB, 50 Hz to 15 kHz)"
                                      + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the electronics: THD set by the published maximum SPL, rising with level; transformers at the low end
        {
            juce::StringArray bad;
            // 150 dB SPL at full scale: each model's maximum SPL sits below 0 dBFS
            auto thdAt = [&] (const juce::String& id, double splDb, double f)
            {
                auto p = make();
                setModel (*p, id); set (*p, "spl", 150.0f); set (*p, "elec", 1.0f);
                return distortion (*p, f, std::pow (10.0, (splDb - 150.0) / 20.0), rate).thd;
            };
            for (auto id : { "carnelian", "jade", "topaz" })
            {
                const auto& m = mc::models()[(size_t) mc::indexOf (id)];
                const double atMax = thdAt (id, m.maxSplDb, 1000.0), at114 = thdAt (id, 114.0, 1000.0), at94 = thdAt (id, 94.0, 1000.0);
                if (atMax < 0.35 || atMax > 0.65 || ! (at94 < at114 && at114 < atMax) || at94 > 0.01)
                    bad.add (juce::String (id) + ": " + juce::String (at94, 4) + " % at 94 dB SPL, " + juce::String (at114, 4) + " % at 114, " + juce::String (atMax, 3) + " % at its maximum " + juce::String (m.maxSplDb, 0));
            }
            const auto& moon = mc::models()[(size_t) mc::indexOf ("moonstone")];
            const double lo = thdAt ("moonstone", moon.maxSplDb, 50.0), hi = thdAt ("moonstone", moon.maxSplDb, 1000.0);
            if (! (lo > hi * 1.5)) bad.add ("Moonstone's transformer: " + juce::String (lo, 3) + " % at 50 Hz, " + juce::String (hi, 3) + " % at 1 kHz");
            const double dyn = thdAt ("slate", 140.0, 1000.0);
            if (dyn > 0.001) bad.add ("Slate, a moving coil with no electronics: " + juce::String (dyn, 4) + " %");
            auto off = make(); setModel (*off, "carnelian"); set (*off, "spl", 150.0f); set (*off, "elec", 0.0f);
            const double offThd = distortion (*off, 1000.0, std::pow (10.0, -10.0 / 20.0), rate).thd;
            if (offThd > 0.0001) bad.add ("electronics off: " + juce::String (offThd, 5) + " %");
            check (bad.isEmpty(), "Lapidary: 0.5 % THD at each model's published maximum SPL, less at 114 and far less at 94 dB SPL; a transformer adds more at 50 Hz; none for a moving coil or with the electronics off"
                                      + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the aliasing floor, at the maximum SPL with a 15 kHz tone (44.1 and 48 kHz)
        {
            juce::StringArray bad;
            for (double fs : { 44100.0, 48000.0 })
            {
                auto p = make (fs);
                setModel (*p, "carnelian"); set (*p, "spl", 150.0f); set (*p, "elec", 1.0f);
                const auto d = distortion (*p, 15000.0, std::pow (10.0, -10.0 / 20.0), fs);
                if (d.alias > -100.0) bad.add (juce::String (fs / 1000.0, 1) + " kHz: " + juce::String (d.alias, 1) + " dB");
            }
            check (bad.isEmpty(), "Lapidary: aliasing below -100 dB of a 15 kHz tone driven to the maximum SPL (4x oversampled)" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== 64-bit end to end: a detail far below float resolution comes through in proportion
        {
            const int n = 24000;
            juce::Random rnd (1912);
            std::vector<double> x ((size_t) n), dx ((size_t) n);
            for (int i = 0; i < n; ++i) { x[(size_t) i] = (rnd.nextDouble() * 2 - 1) * 0.3; dx[(size_t) i] = 1.0e-12 * std::sin (0.01 * i); }
            auto render = [&] (bool withDetail)
            {
                auto p = make();
                setModel (*p, "jade"); set (*p, "angle", 30.0f); set (*p, "dist", 20.0f); set (*p, "elec", 0.0f);
                auto l = x, r = x;
                if (withDetail) for (int i = 0; i < n; ++i) { l[(size_t) i] += dx[(size_t) i]; r[(size_t) i] += dx[(size_t) i]; }
                run (*p, l, r);
                return l;
            };
            const auto a = render (false), b = render (true);
            // the detail alone, through the same (linear) path
            auto p = make(); setModel (*p, "jade"); set (*p, "angle", 30.0f); set (*p, "dist", 20.0f); set (*p, "elec", 0.0f);
            auto dl = dx, dr = dx; run (*p, dl, dr);
            double err = 0, mag = 0;
            for (int i = 4000; i < n; ++i) { err = std::max (err, std::abs ((b[(size_t) i] - a[(size_t) i]) - dl[(size_t) i])); mag = std::max (mag, std::abs (dl[(size_t) i])); }
            check (mag > 1.0e-13 && err < mag * 1.0e-3, "Lapidary: 64-bit end to end, a change of 1e-12 (220 dB down) reaches the output in proportion (error " + juce::String (err / mag, 6) + " of it)");
        }

        // ===== the audio thread: no allocation, a smooth glide under automation, filters swapped off the thread
        {
            auto p = fx::create ("fx.lapidary");
            p->setPlayConfigDetails (2, 2, rate, block);
            p->prepareToPlay (rate, block);
            setModel (*p, "moonstone");
            const int n = (int) rate * 2;
            std::vector<double> l ((size_t) n), r;
            for (int i = 0; i < n; ++i) l[(size_t) i] = 0.3 * std::sin (2 * mc::pi * 220.0 * i / rate);
            r = l;
            long allocated = 0;
            double worstStep = 0, prev = 0;
            bool finite = true;
            juce::MidiBuffer midi;
            for (int i = 0; i < n; i += block)
            {
                const float t = (float) i / (float) n;
                set (*p, "angle", 180.0f * t);
                set (*p, "dist", 100.0f - 95.0f * t);
                if (i == n / 2) setModel (*p, "zircon");
                double* ch[2] { l.data() + i, r.data() + i };
                juce::AudioBuffer<double> b (ch, 2, std::min (block, n - i));
                {
                    tonkori::testalloc::Scope counting;
                    const long before = tonkori::testalloc::count.load();
                    p->processBlock (b, midi);
                    allocated += tonkori::testalloc::count.load() - before;
                }
                for (int k = 0; k < b.getNumSamples(); ++k)
                {
                    const double y = b.getSample (0, k);
                    finite = finite && std::isfinite (y) && std::abs (y) < 4.0;
                    worstStep = std::max (worstStep, std::abs (y - prev));
                    prev = y;
                }
                juce::Thread::sleep (2);            // the design thread runs between blocks, as it would in real time
            }
            const double sineStep = 0.3 * 2 * mc::pi * 220.0 / rate;
            check (allocated == 0 && finite && worstStep < sineStep * 8.0,
                   "Lapidary: under automation of angle, distance and model, nothing allocated on the audio thread (" + juce::String (allocated) + "), the output finite and without clicks (largest step "
                       + juce::String (worstStep / sineStep, 2) + "x the sine's own)");
        }

        // ===== saved and reopened
        {
            auto p = make();
            setModel (*p, "topaz"); setPattern (*p, mc::Pattern::omni); set (*p, "angle", 37.5f); set (*p, "dist", 12.0f);
            setWith (*p, "slate"); set (*p, "spl", 132.0f); set (*p, "elec", 0.0f); set (*p, "noise", 1.0f);
            juce::MemoryBlock state;
            p->getStateInformation (state);
            auto q = make();
            q->setStateInformation (state.getData(), (int) state.getSize());
            bool same = true;
            for (auto id : { "mic", "pattern", "angle", "dist", "with", "spl", "elec", "noise" })
                same = same && std::abs (p->raw (id) - q->raw (id)) < 1.0e-4f;
            check (same && (int) q->raw ("mic") == mc::indexOf ("topaz"), "Lapidary: microphone, pattern, angle, distance, recorded-with, level, electronics and self-noise saved and reopened");
        }

        // ===== self-noise at the published level
        {
            auto p = make();
            setModel (*p, "jade"); set (*p, "spl", 120.0f); set (*p, "noise", 1.0f); set (*p, "elec", 0.0f);
            const int n = 96000;
            std::vector<double> l ((size_t) n, 0.0), r ((size_t) n, 0.0);
            run (*p, l, r);
            // A-weighted level of the noise: weight its spectrum
            const int fn = 65536;
            std::vector<std::complex<double>> c ((size_t) fn);
            for (int i = 0; i < fn; ++i) c[(size_t) i] = l[(size_t) (n - fn + i)] * (0.5 - 0.5 * std::cos (2 * mc::pi * i / fn));
            mc::fft (c, false);
            double pw = 0;
            for (int k = 1; k < fn / 2; ++k)
            {
                const double f = k * rate / fn, f2 = f * f;
                const double ra = (12194.0 * 12194.0 * f2 * f2) / ((f2 + 20.6 * 20.6) * std::sqrt ((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
                pw += std::norm (c[(size_t) k]) * ra * ra * 1.2589;                 // +2.0 dB: A at 1 kHz is 0 dB
            }
            const double rms = std::sqrt (2.0 * pw / (fn * 0.375 * fn));
            const double dbA = 20.0 * std::log10 (rms * std::sqrt (2.0));       // dBFS: full scale is a sine's peak
            const double expected = 18.0 - 120.0;
            check (std::abs (dbA - expected) < 1.5, "Lapidary: self-noise at the published 18 dB(A), heard at 120 dB SPL full scale: " + juce::String (dbA, 1) + " dBFS(A), expected " + juce::String (expected, 0));
        }

        // ===== every model has its portrait in the app (an original body, rendered), at least 520 x 720
        {
            juce::StringArray missing;
           #if __has_include (<TonkoriMics.h>)
            for (auto& m : mc::models())
            {
                int size = 0;
                const auto res = (m.id + "_jpg").toStdString();
                auto* data = TonkoriMics::getNamedResource (res.c_str(), size);
                const auto img = data != nullptr ? juce::ImageFileFormat::loadFrom (data, (size_t) size) : juce::Image();
                if (! img.isValid() || img.getWidth() < 520 || img.getHeight() < 720) missing.add (m.name);
            }
           #else
            missing.add ("the portraits are not linked in");
           #endif
            check (missing.isEmpty(), "Lapidary: every microphone has its rendered portrait (520 x 720 or larger)" + (missing.isEmpty() ? juce::String() : ": none for " + missing.joinIntoString (", ")));
        }

        // ===== a model without the pattern asked for uses its own first; factory presets name real models
        {
            auto p = make();
            setModel (*p, "jade"); setPattern (*p, mc::Pattern::omni);
            const auto on = response (*p, 65536);
            auto q = make(); setModel (*q, "jade"); setPattern (*q, mc::Pattern::cardioid);
            const auto card = response (*q, 65536);
            double diff = 0;
            for (double f : { 100.0, 1000.0, 8000.0 }) diff = std::max (diff, std::abs (at (on, f, rate) - at (card, f, rate)));
            const auto presets = p->factoryPresets();
            juce::StringArray bad;
            for (auto& pr : presets)
            {
                auto it = pr.values.find ("mic");
                if (it == pr.values.end() || (int) it->second < 0 || (int) it->second >= (int) mc::models().size()) bad.add (pr.name);
                else if (! fx::presetCategories().contains (pr.category)) bad.add (pr.name + " (" + pr.category + ")");
            }
            check (diff < 0.01 && presets.size() >= 12 && bad.isEmpty(),
                   "Lapidary: a pattern the model lacks falls back to its own; " + juce::String ((int) presets.size()) + " factory presets, each naming a model and a known category"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
        }

        //==============================================================================
        // Build 68: six classics, read from their makers' own sheets (resources/mics/<maker>/, tools/mics/digitize/)

        // ===== the six, appended after the first ten in order, each naming its source
        {
            const juce::StringArray ids { "amber", "obsidian", "basalt", "granite", "galena", "graphite" };
            const int first = mc::indexOf ("slate") + 1;
            juce::StringArray bad;
            for (int i = 0; i < ids.size(); ++i)
            {
                const int at = mc::indexOf (ids[i]);
                if (at != first + i) bad.add (ids[i] + (at < 0 ? " missing" : " at " + juce::String (at)));
                else if (! mc::models()[(size_t) at].source.containsIgnoreCase ("sheet")) bad.add (ids[i] + ": no data sheet named as its source");
            }
            check (bad.isEmpty() && mc::models().size() >= 17,
                   "Lapidary: six classics from their makers' sheets, appended in order after the first ten (Amber, Obsidian, Basalt, Granite, Galena, Graphite), each naming its sheet"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the angle from published 0, 90 and 180 degree lines: a quadratic in cos theta, exact for every first-order pattern
        {
            double worst = 0;
            for (auto pt : { mc::Pattern::omni, mc::Pattern::wideCardioid, mc::Pattern::cardioid, mc::Pattern::supercardioid, mc::Pattern::hypercardioid, mc::Pattern::figure8 })
            {
                const double a = mc::firstOrderA (pt), r90 = a, r180 = std::abs (2.0 * a - 1.0);
                for (double deg = 0.0; deg <= 180.0; deg += 2.5)
                {
                    const double th = deg * mc::pi / 180.0;
                    worst = std::max (worst, std::abs (mc::directivity (r90, r180, mc::rearSign (pt), th) - std::abs (a + (1.0 - a) * std::cos (th))));
                }
            }
            check (worst < 1.0e-12, "Lapidary: the angle drawn through published 0, 90 and 180 degree levels gives every first-order pattern exactly (error " + juce::String (worst, 15) + ")");
        }

        // ===== ... and the maker's own polar plot: drawn from its 0, 90 and 180 degree levels, the angles between land
        // where the plot puts them (the C-800G's, 100 Hz, 1, 3 and 10 kHz, at 30 to 150 degrees)
        {
            std::map<int, std::map<double, double>> polar;          // Hz -> angle -> dB
            for (auto& line : juce::StringArray::fromLines (juce::File (TONKORI_SOURCE_DIR).getChildFile ("resources/mics/sony/sony_c800g_polar_cardioid.csv").loadFileAsString()))
            {
                const auto t = juce::StringArray::fromTokens (line, ";", "");
                if (t.size() == 3 && juce::CharacterFunctions::isDigit (line[0])) polar[t[0].getIntValue()][t[1].getDoubleValue()] = t[2].getDoubleValue();
            }
            juce::StringArray bad;
            int points = 0;
            for (auto& [hz, byAngle] : polar)
            {
                if (byAngle.count (90.0) == 0 || byAngle.count (180.0) == 0) { bad.add (juce::String (hz) + " Hz: no 90 or 180 degree level"); continue; }
                const double r90 = std::pow (10.0, byAngle[90.0] / 20.0), r180 = std::pow (10.0, byAngle[180.0] / 20.0);
                for (auto& [deg, db] : byAngle)
                {
                    if (deg < 30.0 || deg > 150.0 || deg == 90.0) continue;
                    const double got = 20.0 * std::log10 (mc::directivity (r90, r180, mc::rearSign (mc::Pattern::cardioid), deg * mc::pi / 180.0) + 1.0e-12);
                    ++points;
                    if (std::abs (got - db) > 2.5) bad.add (juce::String (hz) + " Hz at " + juce::String (deg, 1) + " degrees: " + juce::String (got, 1) + " dB, the plot " + juce::String (db, 1));
                }
            }
            check (bad.isEmpty() && polar.size() == 4 && points >= 50,
                   "Lapidary: a cardioid's angle drawn from its 0, 90 and 180 degree levels meets the maker's polar plot between them (within 2.5 dB at "
                       + juce::String (points) + " points, 30 to 150 degrees, 100 Hz to 10 kHz)" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== where a sheet prints the 90 and 180 degree lines, those are what the angle gives (1 m, 100 Hz to 12 kHz)
        {
            juce::StringArray bad;
            int checked = 0;
            const int n = 65536;
            for (auto id : { "amber", "graphite" })
            {
                const int mi = mc::indexOf (id);
                if (mi < 0) { bad.add (juce::String (id) + " missing"); continue; }
                const auto& m = mc::models()[(size_t) mi];
                for (auto& pc : m.patterns)
                {
                    const auto pname = m.name + " " + mc::patternNames()[(int) pc.pattern];
                    if (pc.at90 == nullptr || pc.at180 == nullptr) { bad.add (pname + ": no published angles"); continue; }
                    auto resp = [&] (float deg)
                    {
                        auto p = make();
                        set (*p, "mic", (float) mi); setPattern (*p, pc.pattern); setWith (*p, "reference");
                        set (*p, "angle", deg); set (*p, "dist", 100.0f); set (*p, "elec", 0.0f);
                        return response (*p, n);
                    };
                    const auto on = resp (0.0f);
                    for (auto [deg, c] : { std::pair<float, const mc::Curve*> { 90.0f, pc.at90 }, { 180.0f, pc.at180 } })
                    {
                        const auto off = resp (deg);
                        double worst = 0, fWorst = 0, wantWorst = 0;
                        for (int k = 0; k < mc::gridPoints; ++k)
                        {
                            const double f = mc::gridFrequency (k);
                            if (f < 100.0 || f > 12000.0) continue;
                            const double want = mc::curveDb (*c, f) - mc::curveDb (*pc.curve, f);
                            const double e = std::abs ((at (off, f, rate) - at (on, f, rate)) - want) / (want < -18.0 ? 2.0 : 1.0);
                            if (e > worst) { worst = e; fWorst = f; wantWorst = want; }
                        }
                        ++checked;
                        if (worst > 1.0)
                            bad.add (pname + " at " + juce::String (deg, 0) + " degrees: " + juce::String (worst, 2) + " of the tolerance at " + juce::String (juce::roundToInt (fWorst))
                                     + " Hz (published " + juce::String (wantWorst, 1) + " dB)");
                    }
                }
            }
            check (bad.isEmpty() && checked == 8, "Lapidary: the published 90 and 180 degree lines, as the sheets print them (within 1 dB, 2 dB below -18 dB; "
                                                      + juce::String (checked) + " lines)" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== with published angles, proximity stays physical: on axis as a first-order capsule, none at a cardioid's side
        {
            juce::StringArray bad;
            const int n = 65536;
            const int mi = mc::indexOf ("amber");
            if (mi < 0) bad.add ("Amber missing");
            else
            {
                auto resp = [&] (float deg, float cm)
                {
                    auto p = make();
                    set (*p, "mic", (float) mi); setPattern (*p, mc::Pattern::cardioid); set (*p, "angle", deg); set (*p, "dist", cm); set (*p, "elec", 0.0f);
                    return response (*p, n);
                };
                const auto near0 = resp (0.0f, 5.0f), far0 = resp (0.0f, 100.0f), near90 = resp (90.0f, 5.0f), far90 = resp (90.0f, 100.0f);
                const double g = 0.5 * mc::speedOfSound;
                for (double f : { 50.0, 100.0, 200.0, 1000.0 })
                {
                    const double w = 2.0 * mc::pi * f;
                    const double theory = 10.0 * std::log10 ((w * w + std::pow (g / 0.05, 2.0)) / (w * w + g * g));
                    const double got0 = at (near0, f, rate) - at (far0, f, rate), got90 = at (near90, f, rate) - at (far90, f, rate);
                    if (std::abs (got0 - theory) > 0.3) bad.add ("on axis at " + juce::String (f, 0) + " Hz: " + juce::String (got0, 2) + " dB, expected " + juce::String (theory, 2));
                    if (std::abs (got90) > 0.3) bad.add ("at 90 degrees, " + juce::String (f, 0) + " Hz: " + juce::String (got90, 2) + " dB, expected none");
                }
            }
            check (bad.isEmpty(), "Lapidary: with published angles, 5 cm against 1 m gives a first-order capsule's proximity on axis (within 0.3 dB) and none at a cardioid's side"
                                      + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the switches a sheet prints: each setting as its printed line, on every pattern; none on a model without them
        {
            juce::StringArray bad;
            const int n = 65536;
            auto vresp = [&] (int mi, mc::Pattern pt, int v)
            {
                auto p = make();
                set (*p, "mic", (float) mi); setPattern (*p, pt); set (*p, "voicing", (float) v); setWith (*p, "reference"); set (*p, "elec", 0.0f);
                return response (*p, n);
            };
            const std::vector<std::pair<juce::String, juce::StringArray>> expected {
                { "basalt",   { "Flat", "Bass roll-off", "Presence boost", "Bass roll-off and presence boost" } },
                { "graphite", { "Full range", "Slight low cut", "Low cut", "Strong low cut" } } };
            for (auto& [id, names] : expected)
            {
                const int mi = mc::indexOf (id);
                if (mi < 0) { bad.add (id + " missing"); continue; }
                const auto& m = mc::models()[(size_t) mi];
                juce::StringArray got;
                for (auto& v : m.voicings) got.add (v.name);
                if (got != names) { bad.add (m.name + "'s settings: " + got.joinIntoString (", ")); continue; }
                for (auto& pc : m.patterns)
                {
                    const auto base = vresp (mi, pc.pattern, 0);
                    for (int v = 1; v < (int) m.voicings.size(); ++v)
                    {
                        const auto r = vresp (mi, pc.pattern, v);
                        for (double f = 40.0; f <= 15000.0; f *= std::pow (2.0, 1.0 / 12.0))
                        {
                            double want = 0;
                            for (auto* c : m.voicings[(size_t) v].adds) want += mc::curveDb (*c, f) - mc::curveDb (*m.voicings[(size_t) v].base, f);
                            const double gotDb = at (r, f, rate) - at (base, f, rate);
                            if (std::abs (gotDb - want) > 0.5)
                            {
                                bad.add (m.name + " " + mc::patternNames()[(int) pc.pattern] + ", " + names[v] + " at " + juce::String (juce::roundToInt (f)) + " Hz: "
                                         + juce::String (gotDb, 2) + " dB, printed " + juce::String (want, 2));
                                break;
                            }
                        }
                    }
                }
            }
            // the printed lines themselves: the SM7B-like body's two switches and their sum, the low cuts' depth at 50 Hz
            const int bi = mc::indexOf ("basalt"), gi = mc::indexOf ("graphite");
            if (bi >= 0 && mc::models()[(size_t) bi].voicings.size() == 4)
            {
                const auto& v = mc::models()[(size_t) bi].voicings;
                if (! (v[1].adds.size() == 1 && v[1].adds[0] == &mc::data::shure_sm7b_bass_c && v[2].adds.size() == 1 && v[2].adds[0] == &mc::data::shure_sm7b_presence_c
                       && v[3].adds.size() == 2 && v[0].adds.empty()))
                    bad.add ("Basalt's settings are not its sheet's printed lines");
            }
            if (gi >= 0 && mc::models()[(size_t) gi].voicings.size() == 4)
            {
                const auto& v = mc::models()[(size_t) gi].voicings;
                double prev = 0;
                for (int i = 1; i < 4; ++i)
                {
                    const double d50 = mc::curveDb (*v[(size_t) i].adds[0], 50.0) - mc::curveDb (*v[(size_t) i].base, 50.0);
                    if (! (d50 < prev - 3.0)) bad.add ("Graphite's low cuts do not deepen in order at 50 Hz");
                    prev = d50;
                }
            }
            const auto plain0 = vresp (mc::indexOf ("jade"), mc::Pattern::cardioid, 0), plain2 = vresp (mc::indexOf ("jade"), mc::Pattern::cardioid, 2);
            for (double f : { 50.0, 1000.0, 8000.0 })
                if (std::abs (at (plain0, f, rate) - at (plain2, f, rate)) > 0.01) { bad.add ("Jade, which has no switch, changed with it"); break; }
            check (bad.isEmpty(), "Lapidary: each printed switch setting as printed (within 0.5 dB, 40 Hz to 15 kHz, every pattern), and no change on a model without switches"
                                      + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the switch setting is saved and reopened
        {
            auto p = make();
            setModel (*p, "basalt"); set (*p, "voicing", 2.0f);
            juce::MemoryBlock state;
            p->getStateInformation (state);
            auto q = make();
            q->setStateInformation (state.getData(), (int) state.getSize());
            check (mc::indexOf ("basalt") >= 0 && (int) q->raw ("voicing") == 2 && (int) q->raw ("mic") == mc::indexOf ("basalt"),
                   "Lapidary: the microphone's switch setting saved and reopened");
        }
    }
}

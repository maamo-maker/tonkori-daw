// Included by EngineSelfTest.cpp. Group 194 (Build 70): Propylaea, the microphone preamps. Held to what each maker
// published (docs/PREAMPS.md lists every figure and its source) and Front Range to its design targets: the gain law,
// the response at its published points, distortion at its published operating points, the clip point, the input noise,
// the aliasing floor, the latency (the same live and rendering), the null of the Reference model, 64-bit precision, the
// audio thread's rule under model and mode changes, saving, and nothing of a maker's name in what the plug-in shows.

#include "fx/preamps/PreampChecks.h"

namespace preampstest
{
    namespace fx = tonkori::fx;
    namespace pa = tonkori::fx::preamps;
    namespace pc = tonkori::fx::preamps::checks;
    constexpr int block = 512;

    inline std::unique_ptr<fx::Processor> make (double rate = 48000.0)
    {
        auto p = fx::create ("fx.preamps");
        if (p == nullptr) return {};
        p->setPlayConfigDetails (2, 2, rate, block);
        p->prepareToPlay (rate, block);
        return p;
    }

    inline void set (fx::Processor& p, const char* id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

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

    inline pc::Rig rig (int model, double gain, double rate = 48000.0)
    {
        pc::Rig r; r.model = model; r.rate = rate; r.c.gainDb = gain; r.c.source = (int) pa::Source::none;
        return r;
    }

    inline juce::String fmt (double v, int places = 2) { return juce::String (v, places); }

    inline void tests()
    {
        const int boulder = pa::indexOf ("boulder"), saul = pa::indexOf ("saul"), rupert = pa::indexOf ("rupert"), frontRange = pa::indexOf ("front-range");

        // ===== built in, 64-bit, the roster in its saved order, the latency reported
        {
            auto p = make();
            check (p != nullptr && p->supportsDoublePrecisionProcessing() && p->info.name == "Propylaea" && p->info.formerly.contains ("Preamps") && p->info.category == "Channel Strip & Console"
                       && p->getLatencySamples() == pa::Channel::latencyFor (48000.0, pa::Phase::linear),
                   "Propylaea (formerly Preamps): built in, processes in double precision, reports " + juce::String (pa::Channel::latencyFor (48000.0, pa::Phase::linear)) + " samples of latency in linear phase");
            check (boulder == 0 && saul == 1 && rupert == 2 && frontRange == 3 && pa::models().size() == 4,
                   "Propylaea: Boulder, Saul, Rupert and Front Range, in their saved order");
        }

        // ===== no maker's name in what the plug-in shows
        {
            const juce::StringArray makers { "Grace", "API", "Neve", "AMS", "Marinair", "Carnhill", "Jensen", "Telefunken", "Universal Audio",
                                             "Millennia", "Avalon", "Manley", "Focusrite", "Helios", "Trident", "Chandler", "Burl", "m801", "1073", "312", "2520" };
            juce::StringArray shown;
            for (auto& m : pa::models()) { shown.add (m.name); shown.add (m.family); shown.add (m.character); }
            auto p = make();
            for (auto* prm : p->getParameters())
            {
                shown.add (prm->getName (100));
                if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (prm)) shown.addArray (c->choices);
            }
            shown.add (p->info.name); shown.add (p->info.blurb);
            juce::StringArray found;
            for (auto& s : shown)
                for (auto& m : makers)
                    for (auto& word : juce::StringArray::fromTokens (s, " ,.:;()/-", ""))
                        if (word.equalsIgnoreCase (m)) found.addIfNotAlreadyThere (m + " in \"" + s + "\"");
            check (found.isEmpty(), "Propylaea: no maker's name or model number in a name, family, character, parameter or choice" + (found.isEmpty() ? juce::String() : ": " + found.joinIntoString ("; ")));
        }

        // ===== latency: the impulse arrives where reported, live and rendering, in every mode, at 44.1, 48 and 96 kHz
        {
            juce::StringArray bad;
            for (double rate : { 44100.0, 48000.0, 96000.0 })
                for (int ph = 0; ph < 3; ++ph)
                    for (bool offline : { false, true })
                    {
                        auto r = rig (boulder, 40, rate);
                        r.phase = (pa::Phase) ph; r.offline = offline;
                        auto h = pc::impulse (r, 2048);
                        int pk = 0;
                        for (int i = 0; i < 2048; ++i) if (std::abs (h[(size_t) i]) > std::abs (h[(size_t) pk])) pk = i;
                        const int reported = pa::Channel::latencyFor (rate, (pa::Phase) ph);
                        const bool ok = ph == 1 ? std::abs (pk - reported) <= 1 : pk == reported;
                        if (! ok) bad.add (fmt (rate / 1000.0, 1) + " kHz mode " + juce::String (ph) + (offline ? " rendering" : " live") + ": peak " + juce::String (pk) + ", reported " + juce::String (reported));
                    }
            check (bad.isEmpty(), "Propylaea: latency as reported in linear phase (exactly, live and rendering), minimum phase (within a sample) and zero latency (none)"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the gain law: each model's steps (or its continuous range), within 0.1 dB at 1 kHz
        {
            juce::StringArray bad;
            int checked = 0;
            for (int m = 0; m < (int) pa::models().size(); ++m)
            {
                const auto& p = pa::models()[(size_t) m].pub;
                const double step = p.gainStep > 0 ? p.gainStep : (p.gainMax - p.gainMin) / 7.0;
                for (double g = p.gainMin; g <= p.gainMax + 1e-9; g += step)
                {
                    auto r = rig (m, g + 0.4 * (p.gainStep > 0 ? p.gainStep : 0.0) * 0.5);     // a little off the step: it snaps
                    auto ch = r.make();
                    const double set = ch->model().gainNow();
                    const double err = pc::gainAt (r, 1000.0, 0.1);
                    ++checked;
                    if (std::abs (set - g) > 1e-9 || std::abs (err) > 0.1)
                        bad.add (juce::String (pa::models()[(size_t) m].name) + " " + fmt (g, 0) + " dB: set " + fmt (set, 1) + ", off by " + fmt (err, 3) + " dB");
                }
            }
            check (bad.isEmpty() && checked >= 40, "Propylaea: every gain step as published, within 0.1 dB at 1 kHz (" + juce::String (checked) + " settings)"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the response at the published points
        {
            juce::StringArray bad;
            auto near = [&] (const juce::String& what, double got, double want, double tol)
            { if (std::abs (got - want) > tol) bad.add (what + " " + fmt (got) + " dB (published " + fmt (want) + ")"); };
            {
                const auto db = pc::responseDb (rig (boulder, 40), { 1000.0, 3.2, 15.4 }, 1 << 18);
                near ("Boulder at 3.2 Hz", db[1] - db[0], -3.0, 0.1);
                near ("Boulder at 15.4 Hz", db[2] - db[0], -0.2, 0.05);
                auto r2 = rig (boulder, 40, 192000.0);
                near ("Boulder at 40 kHz", pc::gainAt (r2, 40000.0) - pc::gainAt (r2, 1000.0), -0.03, 0.05);
            }
            {
                auto r = rig (saul, 50, 96000.0);
                r.c.source = (int) pa::Source::flat150;
                const double ref = pc::gainAt (r, 1000.0);
                for (double f : { 20.0, 40000.0 }) near ("Saul at " + fmt (f, 0) + " Hz", pc::gainAt (r, f) - ref, 0.0, 0.5);
            }
            {
                auto r = rig (rupert, 60, 96000.0);
                r.c.source = (int) pa::Source::flat150;
                const double ref = pc::gainAt (r, 1000.0);
                for (double f : { 20.0, 20000.0 }) near ("Rupert at " + fmt (f, 0) + " Hz", pc::gainAt (r, f) - ref, 0.0, 0.5);
                near ("Rupert at 40 kHz", pc::gainAt (r, 40000.0) - ref, -3.0, 1.0);
                const double at10 = pc::gainAt (r, 10.0) - ref;
                if (at10 < -3.0) bad.add ("Rupert at 10 Hz " + fmt (at10) + " dB (published within -3 dB)");
            }
            {
                const auto db = pc::responseDb (rig (frontRange, 40), { 1000.0, 0.15 }, 1 << 21);
                near ("Front Range at 0.15 Hz, phantom off", db[1] - db[0], -3.0, 0.1);
            }
            check (bad.isEmpty(), "Propylaea: the response at the published points (Boulder 3.2 Hz and 15.4 Hz; Saul and Rupert 20 Hz to their published top; Rupert -3 dB at 40 kHz; Front Range 0.15 Hz)"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== Front Range's phase: within 1 degree of linear from 20 Hz to 20 kHz (phantom off)
        {
            auto r = rig (frontRange, 40);
            const int n = 1 << 18;
            auto h = pc::impulse (r, n);
            const int lat = pa::Channel::latencyFor (r.rate, r.phase);
            std::vector<std::complex<double>> c ((size_t) n);
            for (int i = 0; i < n; ++i) c[(size_t) i] = h[(size_t) i];
            pa::fft (c, false);
            double worst = 0;
            for (double f = 20.0; f <= 20000.0; f *= 1.06)
            {
                const int k = (int) std::lround (f * n / r.rate);
                const double fk = k * r.rate / n;
                const double phase = std::arg (c[(size_t) k] * std::polar (1.0, 2.0 * pa::pi * fk * lat / r.rate));
                worst = std::max (worst, std::abs (phase) * 180.0 / pa::pi);
            }
            check (worst < 1.0, "Propylaea: Front Range within 1 degree of linear phase, 20 Hz to 20 kHz, phantom off (" + fmt (worst, 3) + " degrees)");
        }

        // ===== distortion at the published operating points
        {
            juce::StringArray bad;
            auto under = [&] (const juce::String& what, double got, double limit)
            { if (! (got < limit)) bad.add (what + " " + fmt (got, 5) + " % (limit " + fmt (limit, 4) + ")"); };
            // Boulder: THD+N, 22 Hz to 22 kHz, +20 dBu out, 1 kHz: under 0.0004, 0.0008 and 0.0070 % at 20, 40 and 60 dB
            for (auto [g, lim] : { std::pair { 20.0, 0.0004 }, std::pair { 40.0, 0.0008 }, std::pair { 60.0, 0.0070 } })
            {
                auto r = rig (boulder, g); r.c.noise = true;
                under ("Boulder THD+N at " + fmt (g, 0) + " dB", pc::distortion (r, 1000.0, 20.0).thdN, lim);
            }
            // Saul: THD under 0.05 % at +4 dBu and under 0.1 % at +28 dBu; THD+N 0.03 % (measured) at 60 dB, +4 dBu
            {
                auto r = rig (saul, 60);
                under ("Saul THD at +4 dBu", pc::distortion (r, 1000.0, 4.0).thd, 0.05);
                under ("Saul THD at +28 dBu", pc::distortion (r, 1000.0, 28.0).thd, 0.1);
                r.c.noise = true;
                const double tn = pc::distortion (r, 1000.0, 4.0).thdN;
                if (std::abs (tn - 0.03) > 0.01) bad.add ("Saul THD+N at 60 dB, +4 dBu " + fmt (tn, 4) + " % (measured 0.03)");
            }
            // Rupert: under 0.07 % from 50 Hz to 10 kHz at +20 dBu, at 40 and 60 dB; second harmonic leading at 1 kHz
            for (double g : { 40.0, 60.0 })
                for (double f : { 50.0, 1000.0, 10000.0 })
                {
                    auto r = rig (rupert, g);
                    const auto t = pc::distortion (r, f, 20.0);
                    under ("Rupert at " + fmt (g, 0) + " dB, " + fmt (f, 0) + " Hz", t.thd, 0.07);
                    if (f == 1000.0 && ! (t.h2 > t.h3)) bad.add ("Rupert at " + fmt (g, 0) + " dB: H2 " + fmt (t.h2, 5) + " not above H3 " + fmt (t.h3, 5));
                }
            // Front Range: harmonic distortion alone 0.0002 % or less at every gain; THD+N about 0.003 % at 60 dB (noise)
            for (double g : { 14.0, 40.0, 70.0 })
                under ("Front Range THD at " + fmt (g, 0) + " dB", pc::distortion (rig (frontRange, g), 1000.0, 20.0).thd, 0.0002);
            {
                auto r = rig (frontRange, 60); r.c.noise = true;
                const double tn = pc::distortion (r, 1000.0, 20.0).thdN;
                if (tn < 0.001 || tn > 0.004) bad.add ("Front Range THD+N at 60 dB " + fmt (tn, 5) + " % (target about 0.003)");
            }
            check (bad.isEmpty(), "Propylaea: distortion at the published operating points (Boulder's THD+N at three gains, Saul's at +4 and +28 dBu and its measured THD+N, Rupert's from 50 Hz to 10 kHz with the second harmonic leading, Front Range's targets)"
                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // ===== the clip point: 1 % THD at 1 kHz at the published maximum output (within 0.5 dB; Rupert's is "more than +26")
        {
            juce::StringArray got, bad;
            for (int m = 0; m < 4; ++m)
            {
                const double clip = pc::clipPoint (rig (m, 40));
                const double want = pa::models()[(size_t) m].pub.maxOutDbu;
                got.add (juce::String (pa::models()[(size_t) m].name) + " " + fmt (clip, 2));
                const bool ok = m == rupert ? (clip >= want && clip <= want + 1.5) : std::abs (clip - want) <= 0.5;
                if (! ok) bad.add (pa::models()[(size_t) m].name);
            }
            check (bad.isEmpty(), "Propylaea: 1 % THD at the published maximum output (" + got.joinIntoString (", ") + " dBu)" + (bad.isEmpty() ? juce::String() : "; off: " + bad.joinIntoString (", ")));
        }

        // ===== input noise at the published figure (within 0.5 dB), with the source's own noise added as measured
        {
            juce::StringArray got, bad;
            for (int m = 0; m < 4; ++m)
            {
                const auto& p = pa::models()[(size_t) m].pub;
                const double e = pc::ein (rig (m, 60), p.einSourceOhms);
                got.add (juce::String (pa::models()[(size_t) m].name) + " " + fmt (e, 1));
                if (std::abs (e - p.einDbu) > 0.5) bad.add (pa::models()[(size_t) m].name);
            }
            const double fr150 = pc::ein (rig (frontRange, 60), 150.0);
            got.add ("Front Range at 150 ohm " + fmt (fr150, 1));
            if (std::abs (fr150 - -130.0) > 0.5) bad.add ("Front Range at 150 ohm");
            check (bad.isEmpty(), "Propylaea: input noise at 60 dB as published (" + got.joinIntoString (", ") + " dBu)" + (bad.isEmpty() ? juce::String() : "; off: " + bad.joinIntoString (", ")));
        }

        // ===== aliasing: a 15 kHz tone 3 dB under the maximum output
        {
            juce::StringArray got, bad;
            for (int m = 0; m < 4; ++m)
                for (int ph = 0; ph < 3; ++ph)
                {
                    auto r = rig (m, 40); r.phase = (pa::Phase) ph;
                    const double a = pc::distortion (r, 15000.0, pa::models()[(size_t) m].pub.maxOutDbu - 3.0).alias;
                    if (ph == 2) got.add (juce::String (pa::models()[(size_t) m].name) + " " + fmt (a, 0));
                    if (a > (ph < 2 ? -120.0 : -60.0)) bad.add (juce::String (pa::models()[(size_t) m].name) + " mode " + juce::String (ph) + " " + fmt (a, 1));
                }
            check (bad.isEmpty(), "Propylaea: aliasing below -120 dB of a 15 kHz tone 3 dB under the maximum output, oversampled (linear and minimum phase); without oversampling " + got.joinIntoString (", ") + " dB"
                       + (bad.isEmpty() ? juce::String() : "; over: " + bad.joinIntoString (", ")));
        }

        // ===== the Reference model's null: Boulder is linear to within its published distortion. A -20 dBFS signal
        // through it, against the same signal 60 dB down brought back up by 60 dB (both its own linear response: gain
        // law and corners), differs by less than -100 dB
        {
            const double rate = 48000.0;
            auto through = [&] (double scale)
            {
                auto p = make (rate);
                set (*p, "model", (float) boulder); set (*p, "gain", 40.0f); set (*p, "recAt", 40.0f); set (*p, "source", 0.0f);
                const int n = (int) rate;
                std::vector<double> l ((size_t) n), r;
                for (int i = 0; i < n; ++i)
                    l[(size_t) i] = scale * (0.05 * std::sin (2 * pa::pi * 997.0 * i / rate) + 0.03 * std::sin (2 * pa::pi * 7013.0 * i / rate)
                                             + 0.02 * std::sin (2 * pa::pi * 211.0 * i / rate));
                r = l;
                run (*p, l, r);
                for (auto& v : l) v /= scale;
                return l;
            };
            const auto a = through (1.0), b = through (0.001);
            double err = 0, sig = 0;
            for (size_t i = a.size() / 2; i < a.size(); ++i) { err += (a[i] - b[i]) * (a[i] - b[i]); sig += b[i] * b[i]; }
            const double db = 10.0 * std::log10 (err / sig + 1e-300);
            check (db < -100.0, "Propylaea: Boulder nulls against its own linear response at -20 dBFS (+4 dBu out), " + fmt (db, 1) + " dB (under -100)");
        }

        // ===== 64-bit: a change of 1e-12 comes through in proportion
        {
            auto run1 = [&] (double eps)
            {
                auto p = make();
                set (*p, "model", (float) frontRange); set (*p, "gain", 40.0f); set (*p, "recAt", 40.0f); set (*p, "source", 0.0f);
                std::vector<double> l (8192), r;
                for (int i = 0; i < 8192; ++i) l[(size_t) i] = 0.1 * std::sin (2 * pa::pi * 440.0 * i / 48000.0) + (i == 1000 ? eps : 0.0);
                r = l;
                run (*p, l, r);
                return l;
            };
            const auto a = run1 (0.0), b = run1 (1.0e-12);
            double mag = 0, err = 0;
            for (size_t i = 0; i < a.size(); ++i) mag = std::max (mag, std::abs (b[i] - a[i]));
            err = std::abs (mag - 1.0e-12 * 0.89);                     // the impulse's peak through the linear-phase filters
            check (mag > 3.0e-13 && mag < 3.0e-12, "Propylaea: 64-bit end to end, a change of 1e-12 reaches the output in proportion (" + juce::String (mag, 15) + ")");
            juce::ignoreUnused (err);
        }

        // ===== the audio thread: nothing allocated while the gain sweeps and the model and mode change; output finite
        {
            auto p = make();
            const double rate = 48000.0;
            const int n = (int) rate * 2;
            std::vector<double> l ((size_t) n), r;
            for (int i = 0; i < n; ++i) l[(size_t) i] = 0.2 * std::sin (2 * pa::pi * 220.0 * i / rate);
            r = l;
            long allocated = 0;
            bool finite = true;
            juce::MidiBuffer midi;
            int step = 0;
            for (int i = 0; i < n; i += block, ++step)
            {
                set (*p, "gain", 20.0f + 50.0f * (float) i / (float) n);
                if (step % 20 == 5) set (*p, "model", (float) ((step / 20) % 4));
                if (step % 37 == 11) set (*p, "eqIn", (float) ((step / 37) % 2));
                set (*p, "mid", -12.0f + 24.0f * (float) i / (float) n);
                double* ch[2] { l.data() + i, r.data() + i };
                juce::AudioBuffer<double> b (ch, 2, std::min (block, n - i));
                {
                    tonkori::testalloc::Scope counting;
                    const long before = tonkori::testalloc::count.load();
                    p->processBlock (b, midi);
                    allocated += tonkori::testalloc::count.load() - before;
                }
                for (int k = 0; k < b.getNumSamples(); ++k) finite = finite && std::isfinite (b.getSample (0, k)) && std::abs (b.getSample (0, k)) < 100.0;
            }
            check (allocated == 0 && finite, "Propylaea: under a gain sweep, equalizer changes and a change of model every 20 blocks, nothing allocated on the audio thread ("
                       + juce::String (allocated) + ") and the output finite");
            // the oversampling mode changes the latency the host is told (on the message thread)
            set (*p, "os", 2.0f);
            std::vector<double> l2 (block, 0.0), r2 (block, 0.0);
            run (*p, l2, r2);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            check (p->getLatencySamples() == 0, "Propylaea: zero latency reports no latency once chosen (" + juce::String (p->getLatencySamples()) + ")");
        }

        // ===== saved and reopened
        {
            auto p = make();
            set (*p, "model", (float) saul); set (*p, "gain", 57.0f); set (*p, "tap", 1.0f); set (*p, "pad", 1.0f); set (*p, "source", 3.0f);
            set (*p, "cal", 18.0f); set (*p, "recAt", 51.5f); set (*p, "os", 1.0f); set (*p, "noise", 1.0f); set (*p, "load", 20000.0f); set (*p, "mid", 6.0f);
            juce::MemoryBlock state;
            p->getStateInformation (state);
            auto q = make();
            q->setStateInformation (state.getData(), (int) state.getSize());
            bool same = true;
            for (auto id : { "model", "gain", "tap", "pad", "source", "cal", "recAt", "os", "noise", "load", "mid" })
                same = same && std::abs (p->raw (id) - q->raw (id)) < 1.0e-3f * std::max (1.0f, std::abs (p->raw (id)));
            check (same && (int) q->raw ("model") == saul, "Propylaea: model, gain, switches, source, calibration, recorded-at, oversampling, noise, load and equalizer saved and reopened");
        }

        // ===== cost: each model, per channel at 48 kHz, live (printed; the gate is measured on the M1 Max)
        {
            juce::StringArray got;
            double worst = 0;
            for (int m = 0; m < 4; ++m)
            {
                auto r = rig (m, 50);
                auto ch = r.make (block);
                std::vector<double> x (48000 * 2);
                for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3 * std::sin (2 * pa::pi * 440.0 * (double) i / 48000.0);
                // the quickest of five turns: whatever else the machine does only ever adds time (run 473: one pass each, the
                // build Mac stood still in two of them, and they read five times their usual cost)
                double quickest = 1.0e9;
                for (int turn = 0; turn < 5; ++turn)
                {
                    auto audio = x;
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    pc::run (*ch, audio, block);
                    quickest = std::min (quickest, juce::Time::getMillisecondCounterHiRes() - t0);
                }
                const double pct = quickest / 2000.0 * 100.0;
                worst = std::max (worst, pct);
                got.add (juce::String (pa::models()[(size_t) m].name) + " " + fmt (pct, 1) + " %");
            }
            check (worst < 30.0, "Propylaea: cost per channel at 48 kHz, 8x oversampled, as one core's share on this machine: " + got.joinIntoString (", "));
        }
    }
}

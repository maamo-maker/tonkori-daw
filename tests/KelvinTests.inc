// Included by EngineSelfTest.cpp. Group 140: Kelvin (src/fx/KelvinDsp.h, src/fx/FxKelvin.cpp), the temperature effect.
// Held to its two promises: 64-bit throughout (a change far below float resolution reaches the output, in proportion,
// at every temperature where nothing quantizes on purpose; the temperature kept exactly as a double in the session),
// and transparent from 273.15 K to 293.15 K (the input bit for bit, 32 samples later). Then what the temperatures do:
// 0 K holds its loop, the echo keeps the speed of sound, thermal noise power follows T, the phases switch where they
// say; and the audio thread's rules: no allocation, finite and bounded under automation, latency reported.

#include "AllocationCounter.h"
#include "fx/KelvinDsp.h"

namespace kelvintest
{
    namespace fx = tonkori::fx;
    namespace kv = tonkori::fx::kelvin;
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    inline std::vector<double> source (int n, unsigned seed, double level = 0.3)
    {
        juce::Random rnd ((juce::int64) seed);
        std::vector<double> x ((size_t) n);
        double lp = 0;
        for (auto& v : x)
        {
            lp = 0.9 * lp + 0.1 * (rnd.nextDouble() * 2.0 - 1.0);
            v = level * ((rnd.nextDouble() * 2.0 - 1.0) * 0.5 + lp * 3.0) + 1.0e-13 * (rnd.nextDouble() * 2.0 - 1.0);   // detail below float resolution
        }
        return x;
    }

    inline std::unique_ptr<fx::Processor> make()
    {
        auto p = fx::create ("fx.kelvin");
        if (p == nullptr) return {};
        p->setPlayConfigDetails (2, 2, rate, block);
        p->prepareToPlay (rate, block);
        return p;
    }

    inline void set (fx::Processor& p, const char* id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    /** Runs l and r through the processor in double precision, block by block, in place. */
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

    inline void tests()
    {
        const int n = (int) rate * 4;
        const auto xl = source (n, 11), xr = source (n, 12);

        // ===== found, 64-bit, latency reported
        {
            auto p = make();
            check (p != nullptr && p->supportsDoublePrecisionProcessing() && p->getLatencySamples() == kv::latency && p->info.category == "Creative & Multi-FX",
                   "Kelvin: built in, processes in double precision, reports its 32 samples of latency");
        }

        // ===== transparent from 273.15 K to 293.15 K: bit for bit, 32 samples later (double and float paths, any mix)
        {
            juce::StringArray bad;
            for (double T : { kv::room, kv::melt, 285.0 })
                for (float mix : { 100.0f, 50.0f, 0.0f })
                {
                    auto p = make();
                    fx::kelvinSetForTest (*p, T);
                    set (*p, "mix", mix);
                    auto l = xl, r = xr;
                    run (*p, l, r);
                    bool same = true;
                    for (int i = 0; i < n && same; ++i)
                    {
                        const double wl = i < kv::latency ? 0.0 : xl[(size_t) (i - kv::latency)], wr = i < kv::latency ? 0.0 : xr[(size_t) (i - kv::latency)];
                        same = std::memcmp (&l[(size_t) i], &wl, sizeof (double)) == 0 && std::memcmp (&r[(size_t) i], &wr, sizeof (double)) == 0;
                    }
                    if (! same) bad.add (juce::String (T, 2) + " K mix " + juce::String (mix, 0));
                }
            {
                auto p = make();                                                       // the default: 293.15 K
                juce::AudioBuffer<float> f (2, n);
                for (int i = 0; i < n; ++i) { f.setSample (0, i, (float) xl[(size_t) i]); f.setSample (1, i, (float) xr[(size_t) i]); }
                auto in = f;
                juce::MidiBuffer midi;
                for (int i = 0; i < n; i += block) { juce::AudioBuffer<float> b (f.getArrayOfWritePointers(), 2, i, juce::jmin (block, n - i)); p->processBlock (b, midi); }
                for (int i = kv::latency; i < n; ++i)
                    if (f.getSample (0, i) != in.getSample (0, i - kv::latency) || f.getSample (1, i) != in.getSample (1, i - kv::latency)) { bad.add ("float path"); break; }
            }
            check (bad.isEmpty(), "Kelvin: transparent from 273.15 to 293.15 K, the input bit for bit 32 samples later, at any mix, in double and in float"
                                      + (bad.isEmpty() ? juce::String() : " (not at " + bad.joinIntoString (", ") + ")"));
        }

        // ===== bypass at 5,772 K: the input, 32 samples later
        {
            auto p = make();
            fx::kelvinSetForTest (*p, 5772.0);
            set (*p, "bypass", 1.0f);
            auto l = xl, r = xr;
            run (*p, l, r);
            bool same = true;
            for (int i = 4800; i < n && same; ++i) same = l[(size_t) i] == xl[(size_t) (i - kv::latency)] && r[(size_t) i] == xr[(size_t) (i - kv::latency)];
            check (same, "Kelvin: bypassed at 5,772 K the output is the input, 32 samples later, exactly");
        }

        // ===== no 32-bit stage: a change of 1e-12 reaches the output, at its own scale (bit collapse, above 100,000 K, quantizes on purpose)
        {
            juce::StringArray bad;
            for (double T : { 2.725, 77.0, 200.0, 330.0, 450.0, 1900.0, 5772.0, 2.0e4, 9.0e4 })
            {
                auto a = make(), b = make();
                for (auto* q : { a.get(), b.get() }) { fx::kelvinSetForTest (*q, T); set (*q, "noise", 30.0f); }
                auto al = xl, ar = xr, bl = xl, br = xr;
                for (int i = 1000; i < n; i += 997) { bl[(size_t) i] += 1.0e-12; br[(size_t) i] -= 1.0e-12; }
                run (*a, al, ar);
                run (*b, bl, br);
                double total = 0, worst = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double d = std::abs (al[(size_t) i] - bl[(size_t) i]) + std::abs (ar[(size_t) i] - br[(size_t) i]);
                    total += d;
                    worst = std::max (worst, d);
                }
                if (! (total > 0.0 && worst < 1.0e-9)) bad.add (juce::String (T) + " K (" + juce::String (worst) + ")");
            }
            check (bad.isEmpty(), "Kelvin: 64-bit throughout: a change of 1e-12, far below a float's resolution, reaches the output in proportion at 9 temperatures"
                                      + (bad.isEmpty() ? juce::String() : " (lost at " + bad.joinIntoString (", ") + ")"));
        }

        // ===== the temperature is kept exactly, as a double, in the saved state (the session)
        {
            auto p = make();
            const double T = 5772.123456789012;
            fx::kelvinSetForTest (*p, T);
            juce::MemoryBlock state;
            p->getStateInformation (state);
            auto q = make();
            q->setStateInformation (state.getData(), (int) state.getSize());
            const double back = fx::kelvinExactForTest (*q);
            const bool exact = std::memcmp (&back, &T, sizeof (double)) == 0;
            // a temperature moved by automation (no longer the exact one) is the parameter's
            set (*q, "temp", 1000.0f);
            const bool follows = std::abs (fx::kelvinExactForTest (*q) - 1000.0) < 0.01;
            check (exact && follows, "Kelvin: the temperature is saved and restored as a 64-bit double, exactly (" + juce::String (back, 12) + " K); automation takes over from it");
        }

        // ===== 0 K: the loop holds
        {
            auto p = make();
            set (*p, "auto", 0.0f);
            fx::kelvinSetForTest (*p, 5.0);
            auto l = xl, r = xr;
            run (*p, l, r);
            fx::kelvinSetForTest (*p, 0.0);
            auto ol = source ((int) rate * 6, 77), orr = ol;
            run (*p, ol, orr);                                                      // new material does not enter
            std::vector<double> zl ((size_t) rate * 40, 0.0), zr = zl;
            run (*p, zl, zr);
            const int P = (int) std::round (2.5 * rate);
            auto rms = [&] (int from) { double s = 0; for (int i = from; i < from + P; ++i) s += zl[(size_t) i] * zl[(size_t) i]; return std::sqrt (s / P); };
            const double first = rms (0), last = rms ((int) zl.size() - P);
            double diff = 0;
            for (int i = (int) zl.size() - 2 * P; i < (int) zl.size() - P; ++i) diff = std::max (diff, std::abs (zl[(size_t) i] - zl[(size_t) (i + P)]));
            check (first > 0.01 && std::abs (20.0 * std::log10 (last / first)) < 0.5 && diff < 1.0e-6 * first,
                   "Kelvin: at 0 K the last 2.5 s loop forever (40 s on: " + juce::String (20.0 * std::log10 (last / first), 3) + " dB, repeats within " + juce::String (diff / first, 9) + ")");
        }

        // ===== the speed of sound sets the echo: at 100 K the first repeat lands at 0.09 * sqrt(293.15 / 100) s
        {
            auto p = make();
            set (*p, "auto", 0.0f);
            fx::kelvinSetForTest (*p, 100.0);
            std::vector<double> l ((size_t) rate, 0.0), r = l;
            l[0] = r[0] = 1.0;
            run (*p, l, r);
            const double want = kv::latency + 0.09 * std::sqrt (kv::room / 100.0) * rate;
            int at = 0; double best = 0;
            for (int i = (int) (want * 0.8); i < (int) (want * 1.2); ++i) if (std::abs (l[(size_t) i]) > best) { best = std::abs (l[(size_t) i]); at = i; }
            check (std::abs (at - want) < 3.0, "Kelvin: the echo keeps the speed of sound (at 100 K, sample " + juce::String (at) + ", wanted " + juce::String (want, 1) + ")");
        }

        // ===== thermal noise: power in proportion to T
        {
            auto power = [&] (double T)
            {
                auto p = make();
                set (*p, "auto", 0.0f);
                set (*p, "noise", 100.0f);
                fx::kelvinSetForTest (*p, T);
                std::vector<double> l ((size_t) rate * 20, 0.0), r = l;
                run (*p, l, r);
                double s = 0;
                for (size_t i = 4800; i < l.size(); ++i) s += l[i] * l[i];
                return s / (double) (l.size() - 4800);
            };
            const double got = power (kv::room) / power (kv::melt);
            const auto a = kv::amountsAt (kv::room, 1.0), b = kv::amountsAt (kv::melt, 1.0);
            const double want = (a.noise * a.noise) / (b.noise * b.noise);
            check (std::abs (got / want - 1.0) < 0.01, "Kelvin: thermal noise power rises with T (293.15 K over 273.15 K: " + juce::String (got, 4) + ", wanted " + juce::String (want, 4) + ")");
        }

        // ===== the phases switch their stages where they say
        {
            const bool ok = kv::amountsAt (372.0, 0).sat == 0.0 && kv::amountsAt (400.0, 0).sat > 0.0
                         && kv::amountsAt (274.0, 0).crystal == 0.0 && kv::amountsAt (270.0, 0).crystal > 0.0
                         && kv::amountsAt (9999.0, 0).fold == 0.0 && kv::amountsAt (2.0e4, 0).fold > 0.0
                         && ! kv::amountsAt (9.9e4, 0).crush && kv::amountsAt (1.1e5, 0).crush && kv::amountsAt (1.0e6, 0).bits == 4.0
                         && kv::amountsAt (kv::room, 0).neutral() && kv::amountsAt (kv::melt, 0).neutral() && ! kv::amountsAt (294.0, 0).neutral()
                         && kv::kelvinAt (1.0) == 1.0e6 && kv::kelvinAt (0.0) == 0.0;
            check (ok, "Kelvin: saturation from 373.15 K, ice below 273.15 K, folding from 10,000 K, bits to 4 at 1,000,000 K, transparent between 273.15 and 293.15 K");
        }

        // ===== two minutes of random temperatures, mix, noise and auto-gain, moved every block: finite, bounded, no allocation
        {
            auto p = make();
            juce::Random rnd (5);
            const auto src = source ((int) rate * 2, 21, 0.7);
            std::vector<double> l ((size_t) block), r ((size_t) block);
            juce::MidiBuffer midi;
            double peak = 0;
            bool finite = true;
            {
                // one block first, and the message loop once: the host learns the latency on the message thread
                std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0);
                double* ch[2] { l.data(), r.data() };
                juce::AudioBuffer<double> buf (ch, 2, block);
                p->processBlock (buf, midi);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            }
            const long before = tonkori::testalloc::count.load();
            for (int b = 0; b < (int) (rate * 120 / block); ++b)
            {
                if (b % 97 == 0) fx::kelvinSetForTest (*p, 0.0);
                else set (*p, "temp", (float) kv::kelvinAt (rnd.nextDouble()));
                set (*p, "mix", rnd.nextFloat() * 100.0f);
                set (*p, "noise", rnd.nextFloat() * 100.0f);
                set (*p, "auto", (b & 1) != 0 ? 1.0f : 0.0f);
                for (int i = 0; i < block; ++i) { l[(size_t) i] = src[(size_t) ((b * block + i) % (int) src.size())]; r[(size_t) i] = -0.7 * l[(size_t) i]; }
                double* ch[2] { l.data(), r.data() };
                juce::AudioBuffer<double> buf (ch, 2, block);
                {
                    tonkori::testalloc::Scope counting;
                    p->processBlock (buf, midi);
                }
                for (int i = 0; i < block; ++i)
                {
                    finite = finite && std::isfinite (l[(size_t) i]) && std::isfinite (r[(size_t) i]);
                    peak = std::max ({ peak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
                }
            }
            const long allocated = tonkori::testalloc::count.load() - before;
            check (finite && peak < 16.0 && allocated == 0, "Kelvin: two minutes of random settings every block: finite, bounded (peak " + juce::String (peak, 2)
                                                                 + "), " + juce::String (allocated) + " allocations on the audio thread");
        }

        // ===== more than two channels: the rest pass through, 32 samples late like the pair
        {
            auto p = fx::create ("fx.kelvin");
            p->setPlayConfigDetails (6, 6, rate, block);
            p->prepareToPlay (rate, block);
            fx::kelvinSetForTest (*p, 5772.0);
            std::vector<std::vector<double>> c (6, source (4096, 31));
            std::vector<double*> ptr;
            for (auto& v : c) ptr.push_back (v.data());
            juce::MidiBuffer midi;
            for (int i = 0; i < 4096; i += block)
            {
                std::vector<double*> at;
                for (auto* q : ptr) at.push_back (q + i);
                juce::AudioBuffer<double> b (at.data(), 6, block);
                p->processBlock (b, midi);
            }
            const auto in = source (4096, 31);
            bool aligned = true;
            for (int k = 2; k < 6; ++k)
                for (int i = kv::latency; i < 4096; ++i) aligned = aligned && c[(size_t) k][(size_t) i] == in[(size_t) (i - kv::latency)];
            check (aligned, "Kelvin: channels past the stereo pair pass through, 32 samples late, exactly");
        }
    }
}

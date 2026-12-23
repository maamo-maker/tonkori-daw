// The preamps' bench: every figure the self-test holds the models to, printed, plus the cost per channel.
// Build: g++ -std=c++20 -O2 -I src tools/preamps/bench.cpp -o /tmp/preamp-bench && /tmp/preamp-bench [model]

#include "fx/preamps/PreampChecks.h"
#include <chrono>
#include <cstdio>
#include <cstring>

using namespace tonkori::fx::preamps;
using namespace tonkori::fx::preamps::checks;

static Rig rigFor (int model, double gain)
{
    Rig r; r.model = model; r.c.gainDb = gain; r.c.source = (int) Source::none;
    return r;
}

static void report (int m)
{
    const auto& info = models()[(size_t) m];
    std::printf ("\n== %s (%s)\n", info.name, info.builtFrom);
    const auto& p = info.pub;
    // gain law
    std::printf ("gain law (asked -> set, error at 1 kHz):");
    for (double g = p.gainMin; g <= p.gainMax + 1e-9; g += (p.gainMax - p.gainMin) / 5.0)
    {
        auto r = rigFor (m, g);
        auto ch = r.make();
        std::printf (" %.0f->%.1f (%+.3f)", g, ch->model().gainNow(), gainAt (r, 1000.0, 0.1));
    }
    std::printf ("\n");
    // response
    for (double g : { p.gainMin, 40.0, 60.0 })
    {
        auto r = rigFor (m, g);
        r.c.source = (int) Source::flat150;
        const double ref = gainAt (r, 1000.0);
        std::printf ("response at %.0f dB, 150 ohm (re 1 kHz):", g);
        for (double f : { 10.0, 15.0, 20.0, 40.0, 10000.0, 20000.0 }) std::printf (" %g Hz %+.2f", f, gainAt (r, f) - ref);
        Rig r96 = r; r96.rate = 96000;
        const double ref96 = gainAt (r96, 1000.0);
        std::printf (" | 96k: 40k %+.2f\n", gainAt (r96, 40000.0) - ref96);
    }
    // distortion
    for (double g : { p.gainMin, 40.0, 60.0 })
    {
        auto r = rigFor (m, std::max (g, p.gainMin));
        for (double out : { 4.0, 20.0 })
        {
            auto t = distortion (r, 1000.0, out);
            auto t50 = distortion (r, 50.0, out);
            r.c.noise = true;
            auto tn = distortion (r, 1000.0, out);
            r.c.noise = false;
            std::printf ("gain %2.0f, %+3.0f dBu: THD 1k %.5f%% (H2 %.5f H3 %.5f) 50 Hz %.5f%%  THD+N %.5f%%  alias %.0f dB\n",
                         g, out, t.thd, t.h2, t.h3, t50.thd, tn.thdN, t.alias);
        }
    }
    {
        auto r = rigFor (m, 40.0);
        std::printf ("clip (1%% THD, 1 kHz): %.2f dBu  (published max out %+.0f dBu)\n", clipPoint (r), p.maxOutDbu);
        auto t15 = distortion (r, 15000.0, p.maxOutDbu - 3.0);
        std::printf ("15 kHz at %.0f dBu: THD %.4f%%, aliasing %.1f dB re the tone\n", p.maxOutDbu - 3.0, t15.thd, t15.alias);
        Rig rz = r; rz.phase = Phase::zeroLatency;
        auto tz = distortion (rz, 15000.0, p.maxOutDbu - 3.0);
        std::printf ("  zero latency: aliasing %.1f dB\n", tz.alias);
    }
    {
        auto r = rigFor (m, 60.0);
        std::printf ("EIN at 60 dB: %.2f dBu with %g ohm (published %.1f)", ein (r, p.einSourceOhms), p.einSourceOhms, p.einDbu);
        if (m == 3) std::printf (", %.2f dBu with 150 ohm (target -130)", ein (r, 150.0));
        std::printf ("\n");
    }
    // cost
    {
        Rig r = rigFor (m, 50.0);
        auto ch = r.make (512);
        std::vector<double> x (48000 * 4);
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3 * std::sin (2 * pi * 440 * i / 48000.0);
        const auto t0 = std::chrono::steady_clock::now();
        run (*ch, x);
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("cost: %.2f %% of one core per channel at 48 kHz, %dx (this machine)\n", 100.0 * s / 4.0, ch->factor());
    }
}

int main (int argc, char** argv)
{
    FlushDenormals ftz;
    for (int ph = 0; ph < 3; ++ph)
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            Rig r = rigFor (0, 40);
            r.rate = rate; r.phase = (Phase) ph;
            auto h = impulse (r, 4096);
            int pk = 0; for (int i = 0; i < 4096; ++i) if (std::abs (h[(size_t) i]) > std::abs (h[(size_t) pk])) pk = i;
            Rig ro = r; ro.offline = true;
            auto ho = impulse (ro, 4096);
            int po = 0; for (int i = 0; i < 4096; ++i) if (std::abs (ho[(size_t) i]) > std::abs (ho[(size_t) po])) po = i;
            std::printf ("phase %d at %.0f: latency %d, impulse peak live %d, rendering %d\n", ph, rate, Channel::latencyFor (rate, (Phase) ph), pk, po);
        }
    for (int m = 0; m < (int) models().size(); ++m)
        if (argc < 2 || std::strcmp (argv[1], models()[(size_t) m].id) == 0) report (m);
}

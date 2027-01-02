// Included by EngineSelfTest.cpp: group 202 (Branch 1, the smoothness pass), the check that fails a slower release
// (src/engine/SpeedCheck.h; docs/AUDIT-SPEED.md, section 4.4). Written before the check: the comparison with a kept
// baseline, then the measurement itself on the stress session (group 201's), each piece of work the quickest of seven
// rounds as a ratio to a fixed reference worked out in the same rounds.

#include "../src/engine/SpeedCheck.h"

// the engine's own, in no header of it: the processors of closed sessions still waiting to be deleted are deleted now
namespace tracktion { inline namespace engine { void deleteQueuedPlugins(); } }

namespace speedtest
{
    namespace sp = tonkori::speed;
    namespace ss = tonkori::stress;

    inline void comparisonTests (const juce::File& dir)
    {
        sp::Baseline then;
        then.platform = "test";
        then.figures = { { "render", 1.00 }, { "open", 0.95 }, { "draw", 1.00 }, { "old", 2.0 } };
        const std::map<juce::String, double> now { { "render", 1.20 }, { "open", 1.00 }, { "draw", 0.80 }, { "new", 3.0 } };
        const auto v = sp::compare (now, then, 0.15);
        auto kindOf = [&v] (const juce::String& n) { for (auto& x : v) if (x.name == n) return (int) x.kind; return -1; };
        check (kindOf ("render") == (int) sp::Verdict::Kind::slower && kindOf ("open") == (int) sp::Verdict::Kind::same
                   && kindOf ("draw") == (int) sp::Verdict::Kind::faster && kindOf ("new") == (int) sp::Verdict::Kind::added
                   && kindOf ("old") == (int) sp::Verdict::Kind::gone,
               "Speed: 20 % slower fails, 5 % is the same, 20 % quicker is reported, a new piece of work and a missing one are named");
        check (sp::anySlower (v) && ! sp::anySlower (sp::compare ({ { "render", 1.10 } }, then, 0.15)),
               "Speed: a release is failed only for work more than 15 % slower than the baseline");
        std::cout << "        " << sp::describe (v).replace ("\n", "\n        ") << std::endl;
        check (sp::describe (v).contains ("render") && sp::describe (v).contains ("20 %"), "Speed: the report names the slower work and by how much");

        // a pause in one round does not decide: the quickest of five
        auto paused = [] (int way, int round) { const double cost[] { 4.0, 2.0 }; return cost[way] + (round == 0 ? 3.0 : 0.0) + (way == 1 && round == 2 ? 5.0 : 0.0); };
        const auto t = sp::quickest (5, 2, paused);
        check (t.size() == 2 && t[0] == 4.0 && t[1] == 2.0, "Speed: each piece of work is judged by its quickest of five rounds (a pause in a round does not decide)");

        // the baseline is kept as a file and read back the same
        const auto f = dir.getChildFile ("speed-baseline-test.json");
        check (sp::writeBaseline (f, then) && sp::readBaseline (f).figures == then.figures && sp::readBaseline (f).platform == "test",
               "Speed: a baseline is written and read back the same");
        check (sp::platform().isNotEmpty(), "Speed: the platform is named (" + sp::platform() + ")");
       #if JUCE_MAC
        // one macOS's figures are not another's: the same code opened the stress session 24 % slower on macOS 26's
        // build Macs than macOS 15's baseline (PR #81's run 342: 16.481 against 13.258; run 340 on macOS 15: 12.852)
        const auto major = sp::platform().fromFirstOccurrenceOf ("macos", false, false).upToFirstOccurrenceOf ("-", false, false);
        check (major.isNotEmpty() && major.containsOnly ("0123456789"),
               "Speed: on macOS the platform names the system's major version, so each keeps its own baseline (" + sp::platform() + ")");
       #endif
    }

    inline void measureTests (te::Engine& engine, const juce::File& dir)
    {
        // the stress session, one minute of it
        ss::Spec spec;
        spec.minutes = 1.0;
        spec.clipSeconds = 10.0;
        const auto folder = dir.getChildFile ("Speed Material");
        folder.deleteRecursively();
        const auto file = dir.getChildFile ("Speed 128.tracktionedit");
        file.deleteFile();
        {
            auto edit = te::createEmptyEdit (engine, file);
            tonkori::EngineProfile::applyToEdit (*edit);
            ss::build (*edit, folder, spec);
            te::EditFileOperations (*edit).writeToFile (file, false);
        }
        auto edit = te::loadEditFromFile (engine, file);
        check (edit != nullptr, "Speed: the stress session opens");
        if (edit == nullptr) return;

        namespace lt = tonkori::immersive::loadtest;
        // seven rounds; opening is short, so each round opens it three times
        // each piece of work is timed until the message thread is free again: what it posted is part of it, and left
        // queued it would run in the next round and in the groups after this one (it held group 141's click once)
        sp::untilIdle();
        auto work = [&] (int way, int round) -> double
        {
            // what the rounds before closed is gone first, and not timed. The engine deletes the processors of a closed session
            // one every 100 ms, 344 of them here: opened three times a round, they piled up to 9,632, each with a timer of its
            // own, and what was timed was them (and the process held 5.8 GB on the build Mac)
            te::deleteQueuedPlugins();
            sp::untilIdle();
            const double c0 = lt::processCpuSeconds();
            if (way == 0) sp::reference();
            else if (way == 1) renderEdit (engine, *edit, dir.getChildFile ("speed-render-" + juce::String (round) + ".wav"), spec.rate, 3.0);
            else for (int k = 0; k < 3; ++k) { { auto again = te::loadEditFromFile (engine, file); juce::ignoreUnused (again); sp::untilIdle(); } sp::untilIdle(); }
            sp::untilIdle();
            return lt::processCpuSeconds() - c0;
        };
        auto t = sp::quickest (7, 3, work);
        const auto baselineFile = juce::File (TONKORI_SOURCE_DIR).getChildFile ("perf/baseline-" + sp::platform() + ".json");
        auto figures = [&t] { return std::map<juce::String, double> { { "render 3 s of 128 tracks", t[1] / t[0] }, { "open the 128-track session 3 times", t[2] / t[0] } }; };
        // slower than the baseline allows: measured again, up to twice at once and then four times more with a minute between, and
        // still the quickest of all. The limit stays; work that has grown slower is slower every time, a build Mac that was busy is
        // not (runs 473 and 474: the same app, opening at 14.1 and at 21.9; the same commit on 2 January, with five of these Macs at
        // work at once: at 15.5 and at 21.6, and busy for longer than two more turns take)
        for (int again = 0; again < 6 && t[0] > 0.0 && baselineFile.existsAsFile() && sp::anySlower (sp::compare (figures(), sp::readBaseline (baselineFile), 0.15)); ++again)
        {
            std::cout << "        slower than the baseline allows (open " << juce::String (t[2] / t[0], 3) << ", render " << juce::String (t[1] / t[0], 3) << "): measured again" << (again < 2 ? "" : ", a minute later") << std::endl;
            if (again >= 2) juce::Thread::sleep (60000);
            const auto more = sp::quickest (4, 3, [&] (int way, int round) { return work (way, 7 + 4 * again + round); });          // (each round its own file, never one written over)
            for (size_t i = 0; i < t.size(); ++i) t[i] = std::min (t[i], more[i]);
        }
        const double ref = t[0];
        check (ref > 0.02, "Speed: the reference work takes a measurable time (" + juce::String (ref * 1000.0, 1) + " ms of CPU, 20 at least)");
        if (ref <= 0.0) return;
        const auto now = figures();
        juce::String line;
        for (auto& kv : now) line << (line.isEmpty() ? "" : ", ") << "\"" << kv.first << "\": " << juce::String (kv.second, 3);
        std::cout << "        SPEED " << sp::platform() << " {" << line << "} (reference " << juce::String (ref * 1000.0, 1) << " ms of CPU; render "
                  << juce::String (t[1], 2) << " s, open " << juce::String (t[2], 3) << " s of CPU)" << std::endl;

        if (! baselineFile.existsAsFile())
        {
            std::cout << "        no baseline for " << sp::platform() << " yet: this run's figures can become it (scripts/speed-baseline.py)" << std::endl;
            return;
        }
        const auto v = sp::compare (now, sp::readBaseline (baselineFile), 0.15);
        std::cout << "        " << sp::describe (v).replace ("\n", "\n        ") << std::endl;
        check (! sp::anySlower (v), "Speed: no work more than 15 % slower than " + baselineFile.getFileName());
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        comparisonTests (dir);
        measureTests (engine, dir);
        te::deleteQueuedPlugins();                              // what it closed is gone,
        sp::untilIdle();                                        // and what the session measured posted as it closed
    }
}

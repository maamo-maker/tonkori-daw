#pragma once

#include <JuceHeader.h>
#include <functional>
#include <limits>
#include <map>

/*  The slower-release check (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.4).

    Timing on a shared or virtual machine is noisy, and a pause only ever adds time. So each piece of work is timed in
    CPU seconds, several rounds interleaved with a fixed reference (the same arithmetic in every build), and judged by
    its quickest round as a ratio to the reference's quickest: the machine's own speed divides out. The ratios are
    compared with a baseline kept in the repository (perf/baseline-<platform>.json); work more than 15 % slower fails
    the release, and quicker work is reported so a new baseline can be written on purpose (scripts/speed-baseline.py). */

namespace tonkori::speed
{
    struct Baseline
    {
        juce::String platform, build;
        std::map<juce::String, double> figures;          // each piece of work as a ratio to the reference work
    };

    struct Verdict
    {
        enum class Kind { same, slower, faster, added, gone };
        juce::String name;
        double now = 0, then = 0, change = 0;            // change: now / then - 1
        Kind kind = Kind::same;
    };

    /** Times each of several ways of doing work, `rounds` times, interleaved, and keeps each way's quickest. */
    inline std::vector<double> quickest (int rounds, int ways, const std::function<double (int way, int round)>& timeOnce)
    {
        std::vector<double> best ((size_t) ways, std::numeric_limits<double>::max());
        for (int r = 0; r < rounds; ++r)
            for (int w = 0; w < ways; ++w)
                best[(size_t) w] = std::min (best[(size_t) w], timeOnce (w, r));
        return best;
    }

   #if JUCE_MODAL_LOOPS_PERMITTED
    /** Lets the message thread run until everything already posted to it has run (at most `maxMs`), and says how long
        that took. A session opened and closed leaves thousands of messages behind it (each part's pending updates, still
        queued after it is gone); left there, they run in whatever comes next, and the queue grows with each session. */
    inline double untilIdle (double maxMs = 20000.0)
    {
        auto ran = std::make_shared<std::atomic<bool>> (false);
        juce::MessageManager::callAsync ([ran] { ran->store (true); });
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (! ran->load() && juce::Time::getMillisecondCounterHiRes() - t0 < maxMs) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        return juce::Time::getMillisecondCounterHiRes() - t0;
    }
   #endif

    inline std::vector<Verdict> compare (const std::map<juce::String, double>& now, const Baseline& then, double tolerance = 0.15)
    {
        std::vector<Verdict> out;
        for (auto& [name, value] : now)
        {
            Verdict v;
            v.name = name;
            v.now = value;
            const auto it = then.figures.find (name);
            if (it == then.figures.end() || it->second <= 0.0) { v.kind = Verdict::Kind::added; out.push_back (v); continue; }
            v.then = it->second;
            v.change = value / it->second - 1.0;
            v.kind = v.change > tolerance ? Verdict::Kind::slower : (v.change < -tolerance ? Verdict::Kind::faster : Verdict::Kind::same);
            out.push_back (v);
        }
        for (auto& [name, value] : then.figures)
            if (now.find (name) == now.end())
            {
                Verdict v;
                v.name = name;
                v.then = value;
                v.kind = Verdict::Kind::gone;
                out.push_back (v);
            }
        return out;
    }

    inline bool anySlower (const std::vector<Verdict>& v)
    {
        for (auto& x : v) if (x.kind == Verdict::Kind::slower) return true;
        return false;
    }

    /** One line a verdict. */
    inline juce::String describe (const std::vector<Verdict>& v)
    {
        juce::StringArray lines;
        for (auto& x : v)
        {
            const auto pct = juce::String (juce::roundToInt (std::abs (x.change) * 100.0)) + " %";
            switch (x.kind)
            {
                case Verdict::Kind::slower: lines.add (x.name + ": " + pct + " slower (" + juce::String (x.now, 3) + ", was " + juce::String (x.then, 3) + ")"); break;
                case Verdict::Kind::faster: lines.add (x.name + ": " + pct + " quicker (" + juce::String (x.now, 3) + ", was " + juce::String (x.then, 3) + ")"); break;
                case Verdict::Kind::same:   lines.add (x.name + ": as before, within " + pct + " (" + juce::String (x.now, 3) + ")"); break;
                case Verdict::Kind::added:  lines.add (x.name + ": new, no baseline (" + juce::String (x.now, 3) + ")"); break;
                case Verdict::Kind::gone:   lines.add (x.name + ": in the baseline, not measured now"); break;
            }
        }
        return lines.joinIntoString ("\n");
    }

    /** Where the figures are kept for: macos15-arm64, macos26-arm64, linux-x86_64 and so on. On macOS the system's
        major version is in the name, so each keeps its own baseline: the same code opened the stress session 24 %
        slower on macOS 26's build Macs than on macOS 15's (PR #81's run 342). */
    inline juce::String platform()
    {
       #if JUCE_MAC
        // "Mac OSX 26.1" -> "macos26"
        const auto version = juce::SystemStats::getOperatingSystemName().fromLastOccurrenceOf (" ", false, false);
        const juce::String os = "macos" + version.upToFirstOccurrenceOf (".", false, false);
       #elif JUCE_LINUX
        const juce::String os = "linux";
       #elif JUCE_WINDOWS
        const juce::String os = "windows";
       #else
        const juce::String os = "other";
       #endif
       #if JUCE_ARM
        return os + "-arm64";
       #else
        return os + "-x86_64";
       #endif
    }

    inline Baseline readBaseline (const juce::File& f)
    {
        Baseline b;
        const auto json = juce::JSON::parse (f.loadFileAsString());
        b.platform = json["platform"].toString();
        b.build = json["build"].toString();
        if (auto* o = json["figures"].getDynamicObject())
            for (auto& kv : o->getProperties()) b.figures[kv.name.toString()] = (double) kv.value;
        return b;
    }

    inline bool writeBaseline (const juce::File& f, const Baseline& b)
    {
        auto* figures = new juce::DynamicObject();
        for (auto& [name, value] : b.figures) figures->setProperty (name, value);
        auto* root = new juce::DynamicObject();
        root->setProperty ("platform", b.platform);
        root->setProperty ("build", b.build);
        root->setProperty ("figures", juce::var (figures));
        return f.replaceWithText (juce::JSON::toString (juce::var (root)) + "\n");
    }

    /** The reference work: the same fixed arithmetic in every build (a resonant filter over 32 million samples, in
        double), a few tenths of a second of one core. Returns nothing; time it. */
    inline void reference()
    {
        double x = 0.0, y1 = 0.0, y2 = 0.0;
        const double a1 = 1.9, a2 = -0.95;
        juce::uint32 seed = 12345;
        for (int i = 0; i < 32 * 1024 * 1024; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            x = (double) (seed >> 8) * (1.0 / 16777216.0) - 0.5;
            const double y = x + a1 * y1 + a2 * y2;
            y2 = y1; y1 = y;
        }
        static volatile double sink;
        sink = y1;
    }
}

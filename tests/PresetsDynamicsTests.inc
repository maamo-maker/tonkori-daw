// Included by EngineSelfTest.cpp: group 116 (lane B, Build 57 presets), the dynamics presets do what they say. Written
// before the presets. Each factory preset of the eight dynamics plug-ins (resources/presets/<id>.json, as the app loads
// it) has an intent in tests/presets/dynamics-intents.json, measured on group 116's reference loops
// (PresetsDynamicsLoops.inc); scripts/presets/dynamics.py writes both files from one table:
//
//   gr      [loop, lo, hi]           mean gain reduction on the loop's loud part, in dB, from lo to hi
//   front   [lo, hi]                 single hits: the front (first 3 ms) against the body, output less input, in dB
//   tail    [lo, hi]                 single hits: the tail (120-300 ms) against the front, output less input, in dB
//           (front and tail take "spill" first to measure on the drum mic with spill instead: gates)
//   ess     [loop, hz, lo, hi]       the sibilant band at hz cut by lo to hi dB on the esses; the vowels within 1 dB
//                                    (voice: esses at 6.5 kHz; voiceHigh at 8 kHz; voiceLow at 4.5 kHz; dialogue at 5.2 kHz)
//   band    [loop, hz, lo, hi]       a band at hz cut by lo to hi dB over the whole loop; under 500 Hz within 0.5 dB
//   ceiling [loop, dBTP, truePeak]   the loop 6 dB too loud: the output's true peak (or its sample peak) at the ceiling
//                                    or under it, within 0.2 dB
//   gate    [loop, lo]               dialogue or spill: the gap between the speech (or the hits) and the room tone (or
//                                    the spill between hits) grows by lo dB or more
//   duck    [lo, hi]                 the mix, keyed by dialogue: lower by lo to hi dB while the voice speaks
//   flat    [hi]                     no gain change over hi dB (tone or colour only)
//
// Every preset has an intent, every intent a preset, each plug-in has its minimum count, and no two of a plug-in's
// presets are near-duplicates (their knobs, each as a fraction of its travel, differ by 0.05 or more in all). Group 115
// (main line) checks the files' format and names. The Dynamics fixes' tests (DynamicsGateTests.inc) run here too.

#include "PresetsDynamicsLoops.inc"
#include "DynamicsGateTests.inc"

namespace presetsdynamicstest
{
    namespace pd = presetdyn;

    struct Loops
    {
        pd::Buffer drums = pd::drums(), voice = pd::voice(), bass = pd::bass(), mix = pd::mix(), dialogue = pd::dialogue(), hits = pd::hits(), spill = pd::spill(),
                   voiceHigh = pd::voice (8.0, 8000.0), voiceLow = pd::voice (8.0, 4500.0);
        const pd::Buffer* named (const juce::String& n) const
        {
            if (n == "drums") return &drums;
            if (n == "voice") return &voice;
            if (n == "bass") return &bass;
            if (n == "mix") return &mix;
            if (n == "dialogue") return &dialogue;
            if (n == "hits") return &hits;
            if (n == "spill") return &spill;
            if (n == "voiceHigh") return &voiceHigh;
            if (n == "voiceLow") return &voiceLow;
            return nullptr;
        }
    };

    inline juce::var readJson (const juce::File& f)
    {
        return f.existsAsFile() ? juce::JSON::parse (f.loadFileAsString()) : juce::var();
    }

    using Values = std::map<juce::String, float>;

    inline std::unique_ptr<tonkori::fx::Processor> withPreset (const juce::String& id, const Values& values, juce::String& problem)
    {
        auto p = tonkori::fx::create (id);
        if (p == nullptr) { problem = "no processor " + id; return {}; }
        tonkori::fx::Preset pr;
        pr.values = values;
        for (auto& kv : values)
            if (p->apvts.getParameter (kv.first) == nullptr) { problem = "unknown parameter " + kv.first; return {}; }
        p->resetToDefaults();
        p->applyPreset (pr);
        return p;
    }

    /** How far apart two presets' settings are: each parameter's distance as a fraction of its travel, summed. */
    inline double distance (tonkori::fx::Processor& p, const Values& a, const Values& b)
    {
        double d = 0;
        for (auto* param : p.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            {
                const auto id = rp->getParameterID();
                const float def = rp->convertFrom0to1 (rp->getDefaultValue());
                const float va = a.count (id) ? a.at (id) : def, vb = b.count (id) ? b.at (id) : def;
                d += std::abs (rp->convertTo0to1 (va) - rp->convertTo0to1 (vb));
            }
        return d;
    }

    /** Measures one intent key; returns the measured value(s) as text and whether it holds. */
    inline bool measure (const juce::String& id, const Values& values, const juce::String& key, const juce::var& a, const Loops& loops, juce::String& said)
    {
        juce::String problem;
        auto make = [&] { return withPreset (id, values, problem); };
        auto inRange = [] (double v, const juce::var& lo, const juce::var& hi) { return v >= (double) lo && v <= (double) hi; };

        if (key == "gr")
        {
            const auto* in = loops.named (a[0].toString());
            auto p = make();
            if (p == nullptr || in == nullptr) { said = problem.isEmpty() ? "no loop" : problem; return false; }
            const auto r = pd::reduction (*in, pd::run (*p, *in));
            said = "gr " + juce::String (r.mean, 1) + " dB on " + a[0].toString() + " [" + a[1].toString() + ", " + a[2].toString() + "]";
            return inRange (r.mean, a[1], a[2]);
        }
        if (key == "front" || key == "tail")
        {
            const bool onSpill = a[0].isString();
            const auto& in = onSpill ? loops.spill : loops.hits;
            const juce::var lo = a[onSpill ? 1 : 0], hi = a[onSpill ? 2 : 1];
            auto p = make();
            if (p == nullptr) { said = problem; return false; }
            const auto out = pd::run (*p, in);
            const double period = onSpill ? pd::spillPeriod : 0.5;
            const double v = key == "front" ? pd::frontAgainstBody (in, out, period) : pd::tailAgainstFront (in, out, period);
            said = key + (onSpill ? " (spill) " : " ") + juce::String (v, 1) + " dB [" + lo.toString() + ", " + hi.toString() + "]";
            return inRange (v, lo, hi);
        }
        if (key == "ess")
        {
            const auto* in = loops.named (a[0].toString());
            auto p = make();
            if (p == nullptr || in == nullptr) { said = problem.isEmpty() ? "no loop" : problem; return false; }
            const auto out = pd::run (*p, *in);
            const double hz = (double) a[1];
            std::vector<std::pair<size_t, size_t>> esses, vowels;
            pd::voiceSpans (*in, hz, esses, vowels);
            const double cut = pd::bandDb (*in, hz, esses) - pd::bandDb (out, hz, esses);
            double vIn = 0, vOut = 0; size_t n = 0;
            for (auto [s, e] : vowels) { vIn += std::pow (10.0, pd::rmsDb (*in, s, e) / 10.0); vOut += std::pow (10.0, pd::rmsDb (out, s, e) / 10.0); ++n; }
            const double vowel = n > 0 ? 10.0 * std::log10 (vOut / vIn) : 99.0;
            said = "ess cut " + juce::String (cut, 1) + " dB [" + a[2].toString() + ", " + a[3].toString() + "], vowels " + juce::String (vowel, 2) + " dB";
            return inRange (cut, a[2], a[3]) && std::abs (vowel) < 1.0 && ! esses.empty();
        }
        if (key == "band")
        {
            const auto* in = loops.named (a[0].toString());
            auto p = make();
            if (p == nullptr || in == nullptr) { said = problem.isEmpty() ? "no loop" : problem; return false; }
            const auto out = pd::run (*p, *in);
            const std::vector<std::pair<size_t, size_t>> all { { 0, (*in)[0].size() } };
            const double cut = pd::bandDb (*in, (double) a[1], all) - pd::bandDb (out, (double) a[1], all);
            pd::Buffer li = *in, lo = out;
            for (auto& c : li) pd::onePole (c, 500.0, false);
            for (auto& c : lo) pd::onePole (c, 500.0, false);
            const double low = pd::rmsDb (lo, 0, lo[0].size()) - pd::rmsDb (li, 0, li[0].size());
            said = "band " + a[1].toString() + " Hz cut " + juce::String (cut, 1) + " dB [" + a[2].toString() + ", " + a[3].toString() + "], under 500 Hz " + juce::String (low, 2) + " dB";
            return inRange (cut, a[2], a[3]) && std::abs (low) < 0.5;
        }
        if (key == "ceiling")
        {
            const auto* loop = loops.named (a[0].toString());
            auto p = make();
            if (p == nullptr || loop == nullptr) { said = problem.isEmpty() ? "no loop" : problem; return false; }
            const auto in = pd::scaled (*loop, 6.0);
            const auto out = pd::run (*p, in);
            const bool tp = (bool) a[2];
            const double peak = tp ? pd::truePeakDb (out) : pd::peakDb (out);
            said = juce::String (tp ? "true peak " : "sample peak ") + juce::String (peak, 2) + " dB, ceiling " + a[1].toString();
            return peak <= (double) a[1] + 0.2;
        }
        if (key == "gate")
        {
            const bool onSpill = a[0].toString() == "spill";
            const auto& in = onSpill ? loops.spill : loops.dialogue;
            const double loud = onSpill ? -30.0 : -35.0, quiet = onSpill ? -40.0 : -55.0;
            auto p = make();
            if (p == nullptr) { said = problem; return false; }
            const auto out = pd::run (*p, in);
            const auto wi = pd::windows (in), wo = pd::windows (out);
            double speech = 0, room = 0; int ns = 0, nr = 0;
            for (size_t i = 0; i < wi.size() && i < wo.size(); ++i)
            {
                if (wi[i] > loud) { speech += wo[i] - wi[i]; ++ns; }
                else if (wi[i] < quiet && wi[i] > -75.0) { room += wo[i] - wi[i]; ++nr; }
            }
            if (ns == 0 || nr == 0) { said = "no loud or quiet windows on " + a[0].toString(); return false; }
            const double gap = speech / ns - room / nr;
            said = "gap on " + a[0].toString() + " grows " + juce::String (gap, 1) + " dB (at least " + a[1].toString() + ")";
            return gap >= (double) a[1];
        }
        if (key == "duck")
        {
            auto p = make();
            if (p == nullptr) { said = problem; return false; }
            const auto& in = loops.mix;
            const auto& voiceKey = loops.dialogue;
            const auto out = pd::run (*p, in, &voiceKey);
            const auto wk = pd::windows (voiceKey), wi = pd::windows (in), wo = pd::windows (out);
            std::vector<double> speaking, quiet;
            for (size_t i = 0; i < wk.size() && i < wi.size() && i < wo.size(); ++i)
            {
                if (wk[i] > -35.0) speaking.push_back (wo[i] - wi[i]);
                else if (wk[i] < -55.0) quiet.push_back (wo[i] - wi[i]);
            }
            if (speaking.empty() || quiet.empty()) { said = "no speech or pause in the key"; return false; }
            auto median = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; };
            const double duck = median (quiet) - median (speaking);
            said = "ducks " + juce::String (duck, 1) + " dB under the voice [" + a[0].toString() + ", " + a[1].toString() + "]";
            return inRange (duck, a[0], a[1]);
        }
        if (key == "flat")
        {
            auto p = make();
            if (p == nullptr) { said = problem; return false; }
            const auto r = pd::reduction (loops.mix, pd::run (*p, loops.mix));
            said = "gain change " + juce::String (r.peak, 2) + " dB (at most " + a[0].toString() + ")";
            return r.peak <= (double) a[0];
        }
        said = "unknown intent " + key;
        return false;
    }

    inline void tests()
    {
        const juce::File root (TONKORI_SOURCE_DIR);
        const auto intents = readJson (root.getChildFile ("tests/presets/dynamics-intents.json"));
        check (intents.isObject(), "116: tests/presets/dynamics-intents.json reads");
        const Loops loops;

        const std::pair<const char*, int> plugins[] { { "dyn.dynamics", 30 }, { "dyn.compressor", 30 }, { "dyn.bridge", 30 }, { "dyn.valve", 30 },
                                                      { "dyn.opto", 30 }, { "dyn.transient", 30 }, { "dyn.deesser", 24 }, { "dyn.limiter", 24 } };
        for (auto [id, least] : plugins)
        {
            auto proto = tonkori::fx::create (id);
            if (proto == nullptr) { check (false, juce::String ("116: no plug-in ") + id); continue; }
            const auto presets = proto->factoryPresets();
            const int count = (int) presets.size();
            check (count >= least, juce::String ("116: ") + id + " has " + juce::String (count) + " factory presets (at least " + juce::String (least) + ")");

            // no near-duplicates
            juce::StringArray close;
            for (size_t a = 0; a < presets.size(); ++a)
                for (size_t b = a + 1; b < presets.size(); ++b)
                    if (const double d = distance (*proto, presets[a].values, presets[b].values); d < 0.05)
                        close.add ("\"" + presets[a].name + "\" and \"" + presets[b].name + "\" (" + juce::String (d, 3) + ")");
            check (close.isEmpty(), juce::String ("116: ") + id + ": no two presets within 0.05 of a knob's travel of each other"
                                        + (close.isEmpty() ? juce::String() : ": " + close.joinIntoString ("; ")));

            const auto mine = intents[juce::Identifier (id)];
            int held = 0, measured = 0;
            juce::StringArray failed, names;
            for (auto& pr : presets)
            {
                names.add (pr.name);
                const auto intent = mine[juce::Identifier (pr.name)];
                auto* keys = intent.getDynamicObject();
                if (keys == nullptr || keys->getProperties().isEmpty()) { failed.add (pr.name + ": no intent"); continue; }
                bool all = true;
                juce::String line;
                for (auto& kv : keys->getProperties())
                {
                    juce::String said;
                    const bool ok = measure (id, pr.values, kv.name.toString(), kv.value, loops, said);
                    ++measured;
                    all = all && ok;
                    line << (line.isEmpty() ? "" : "; ") << said << (ok ? "" : " FAILS");
                }
                std::cout << "        " << id << " | " << pr.name << " | " << line << std::endl;
                if (all) ++held; else failed.add (pr.name + ": " + line);
            }
            if (auto* o = mine.getDynamicObject())
                for (auto& kv : o->getProperties())
                    if (! names.contains (kv.name.toString())) failed.add (kv.name.toString() + ": an intent with no preset");
            check (failed.isEmpty(), juce::String ("116: ") + id + ": " + juce::String (held) + " of " + juce::String (count) + " presets do what they say ("
                                       + juce::String (measured) + " measurements)" + (failed.isEmpty() ? juce::String() : "; " + failed.joinIntoString (" | ")));
        }

        dynamicsgatetest::tests();
    }
}

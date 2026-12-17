// Included by EngineSelfTest.cpp. Group 150: the Tonkori Miniatures' family rules (Build 64, item 64.2;
// docs/prompts/BUILD64-MINIATURES.md), held on every Miniature: 64-bit throughout (a change of 1e-12 reaches the
// output, in proportion); the serial (the same serial, the same output, sample for sample; another serial, another
// output, every tolerance inside its band; Exact makes any two alike); the serial kept through the session saved and
// reopened, a duplicated track and a preset, changed by Recast and brought back by Undo; the hands (acting within one
// block, at rest when they say, written by automation and played back); safe under two minutes of random settings
// with nothing allocated on the audio thread; Mix at zero the input exactly, at the latency reported; the face (four
// controls, at most six under the lid, a picture whose numbers move with the sound). Each Miniature's own figures are
// measured in groups 151 to 156 (MiniaturesEffectsTests.inc).

// <termios.h> before the Miniatures' headers, on purpose: it defines B0, B50 ... as macros on the Mac and on Linux, and
// the self-test on the Mac pulls it in before them. A Miniature header that names something B0 then fails here too, on
// any machine. (Fx64.h's filters come first, as they do in the self-test.)
#include "fx/Fx64.h"
#include <termios.h>
#include "AllocationCounter.h"
#include "fx/Miniature.h"
#include "fx/Instrument.h"
#include "model/BuiltInUndo.h"
#include "model/TrackOps.h"

namespace minitest
{
    namespace fx = tonkori::fx;
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    inline const juce::StringArray& ids()
    {
        static const juce::StringArray all { "fx.earthshine", "fx.permeance", "fx.springtide", "fx.escapement", "fx.noctiluca", "fx.palimpsest" };
        return all;
    }

    /** The instruments of the family (stage 2): the same rules, played with notes in place of an input. */
    inline const juce::StringArray& instruments()
    {
        static const juce::StringArray all { "inst.quintile", "inst.nodaline", "inst.drumlin", "inst.levanter", "inst.cantoria", "inst.volery" };
        return all;
    }
    inline juce::StringArray family()
    {
        auto f = ids();
        f.addArray (instruments());
        return f;
    }

    inline std::unique_ptr<fx::Processor> make (const juce::String& id, double sr = rate)
    {
        auto p = fx::create (id);
        if (p == nullptr) return {};
        p->setPlayConfigDetails (2, 2, sr, block);
        p->prepareToPlay (sr, block);
        return p;
    }
    inline fx::Miniature* asMini (fx::Processor* p) { return dynamic_cast<fx::Miniature*> (p); }

    inline void set (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    /** Music-like noise with detail below float resolution (as Kelvin's test). */
    inline std::vector<double> source (int n, unsigned seed, double level = 0.3)
    {
        juce::Random rnd ((juce::int64) seed);
        std::vector<double> x ((size_t) n);
        double lp = 0;
        for (auto& v : x)
        {
            lp = 0.9 * lp + 0.1 * (rnd.nextDouble() * 2.0 - 1.0);
            v = level * ((rnd.nextDouble() * 2.0 - 1.0) * 0.5 + lp * 3.0) + 1.0e-13 * (rnd.nextDouble() * 2.0 - 1.0);
        }
        return x;
    }
    inline std::vector<double> tone (int n, double f, double amp, double sr = rate)
    {
        std::vector<double> x ((size_t) n);
        for (int i = 0; i < n; ++i) x[(size_t) i] = amp * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / sr);
        return x;
    }

    /** An instrument's phrase: a note every quarter second, each held 0.6 s (up to three at once), over two octaves,
        its velocity moving; the same every time. */
    inline void phrase (juce::MidiBuffer& midi, juce::int64 from, int n)
    {
        static constexpr int notes[] { 48, 55, 60, 64, 67, 72, 62, 57, 53, 65 };
        const juce::int64 step = (juce::int64) (0.25 * rate), hold = (juce::int64) (0.6 * rate);
        for (juce::int64 k = std::max<juce::int64> (0, (from - hold) / step); k * step < from + n; ++k)
        {
            const int note = notes[(size_t) (k % 10)];
            const auto on = k * step, off = on + hold;
            if (on >= from && on < from + n) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) (70 + (k * 13) % 50)), (int) (on - from));
            if (off >= from && off < from + n) midi.addEvent (juce::MidiMessage::noteOff (1, note), (int) (off - from));
        }
    }
    inline bool isInstrument (const fx::Processor& p) { return p.info.kind == fx::Info::Kind::instrument; }

    /** Runs l and r through in double precision, block by block; before each block, `each (blockIndex)` may move
        settings or hands. An instrument plays the phrase as well, unless `notes` is false. */
    inline void run (fx::Processor& p, std::vector<double>& l, std::vector<double>& r, std::function<void (int)> each = {}, bool notes = true)
    {
        juce::MidiBuffer midi;
        int b = 0;
        for (size_t i = 0; i < l.size(); i += block, ++b)
        {
            if (each) each (b);
            const int n = (int) std::min<size_t> (block, l.size() - i);
            midi.clear();
            if (notes && isInstrument (p)) phrase (midi, (juce::int64) i, n);
            double* ch[2] { l.data() + i, r.data() + i };
            juce::AudioBuffer<double> buf (ch, 2, n);
            p.processBlock (buf, midi);
        }
    }

    /** Settings where each Miniature is doing something (and something its serial changes). */
    inline void busy (fx::Processor& p)
    {
        const auto id = p.info.id;
        if (id == "fx.earthshine") { set (p, "dist", 2.0e6f); set (p, "return", 40.0f); }
        else if (id == "fx.permeance") { set (p, "speed", 19.05f); set (p, "wear", 40.0f); }
        else if (id == "fx.springtide") { set (p, "springs", 3.0f); set (p, "mix", 60.0f); }
        else if (id == "fx.escapement") { set (p, "push", 40.0f); set (p, "depth", 100.0f); }
        else if (id == "fx.noctiluca") { set (p, "mix", 100.0f); }
        else if (id == "fx.palimpsest") { set (p, "back", 0.75f); set (p, "mix", 100.0f); }
        else if (id == "inst.quintile") { set (p, "sympathy", 60.0f); set (p, "body", 50.0f); }
        else if (id == "inst.nodaline") { set (p, "strike", 40.0f); set (p, "mallet", 80.0f); set (p, "ring", 4.0f); }
        else if (id == "inst.levanter") { set (p, "bite", 60.0f); set (p, "bore", 30.0f); }
    }
    /** A hand that brings the serial's pattern into play, held throughout (empty where the settings do). */
    inline juce::String patternHand (const juce::String& id)
    {
        if (id == "fx.noctiluca") return "shuffle";
        if (id == "fx.palimpsest") return "drift";
        return {};
    }
    /** Settings that stay linear (for the 64-bit test): no deliberate quantizing, no noise. */
    inline void linear (fx::Processor& p)
    {
        const auto id = p.info.id;
        if (id == "fx.earthshine") set (p, "dist", 343.2f);
        else if (id == "fx.noctiluca") { set (p, "mix", 100.0f); set (p, "octdown", 1.0f); }
        else busy (p);
        if (id == "fx.permeance") set (p, "wear", 0.0f);
    }

    inline double maxDiff (const std::vector<double>& a, const std::vector<double>& b, size_t from = 0, size_t to = SIZE_MAX)
    {
        double m = 0;
        for (size_t i = from; i < std::min ({ a.size(), b.size(), to }); ++i) m = std::max (m, std::abs (a[i] - b[i]));
        return m;
    }

    //==============================================================================
    /** A hand under automation: held while the transport plays and writes, the engine records it; written as a
        curve, it plays back in a render where the curve says and nowhere else (Permeance's Half on a tone). */
    inline void automationTests (te::Engine& engine, const juce::File& dir)
    {
        auto wav = dir.getChildFile ("miniature tone.wav");
        wav.deleteFile();
        {
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::OutputStream> os (wav.createOutputStream().release());
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (2).withBitsPerSample (32)
                            .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            if (auto w = fmt.createWriterFor (os, opts))
            {
                juce::AudioBuffer<float> b (2, (int) rate * 4);
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) (0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate))), b.setSample (1, i, b.getSample (0, i));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
        }
        auto file = dir.getChildFile ("miniature automation.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);   // source paths resolve relative to the saved session
        auto* track = te::getAudioTracks (*edit)[0];
        track->insertWaveClip ("tone", wav, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
        auto proc = fx::create ("fx.permeance");
        if (proc == nullptr) { check (false, "Miniatures: automation of a hand (Permeance is not built)"); return; }
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        track->pluginList.insertPlugin (plug, 0, nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        te::AutomatableParameter* half = nullptr;
        for (auto* ap : plug->getAutomatableParameters()) if (ap->paramID == "half") half = ap;
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
        auto* pm = ext != nullptr ? asMini (dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance())) : nullptr;
        if (half == nullptr || pm == nullptr) { check (false, "Miniatures: a hand is a parameter the engine can automate (Permeance's Half not found)"); return; }

        // recorded: held (as the window holds it) while the transport plays and writes
        auto& arm = edit->getAutomationRecordManager();
        auto& tcp = edit->getTransport();
        tcp.ensureContextAllocated();
        tcp.setPosition (te::TimePosition());
        arm.setWritingAutomation (true);
        tcp.play (false);
        const auto started = juce::Time::getMillisecondCounter();
        while (! tcp.isPlaying() && juce::Time::getMillisecondCounter() - started < 2000) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        pm->hold ("half", true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        const bool recording = arm.isParameterRecording (half);
        pm->hold ("half", false);
        tcp.stop (false, true);
        arm.punchOut (false);
        arm.setWritingAutomation (false);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (recording, "Miniatures: a hand held while the transport plays and writes automation is recorded by the engine (Permeance's Half)");

        // played back: a curve that holds Half from 1.5 s to 2.5 s
        auto render = [&] (const juce::String& nm)
        {
            auto out = dir.getChildFile (nm);
            out.deleteFile();
            te::Renderer::Parameters rp (*edit);
            rp.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
            rp.destFile = out;
            rp.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            rp.bitDepth = 32;
            rp.sampleRateForAudio = rate;
            rp.blockSizeForAudio = block;
            rp.time = { te::TimePosition(), te::TimePosition::fromSeconds (4.0) };
            rp.canRenderInMono = false;
            const auto f = te::Renderer::renderToFile ("miniature", rp);
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
            juce::AudioBuffer<float> b;
            if (rd != nullptr) { b.setSize ((int) rd->numChannels, (int) rd->lengthInSamples); rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true); }
            return b;
        };
        half->getCurve().clear (nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);      // the engine takes up a curve's change on the message thread
        const auto plain = render ("miniature plain.wav");
        auto at = [] (double s) { return te::TimePosition::fromSeconds (s); };
        half->getCurve().addPoint (at (0.0), 0.0f, 0.0f, nullptr);
        half->getCurve().addPoint (at (1.4999), 0.0f, 0.0f, nullptr);
        half->getCurve().addPoint (at (1.5), 1.0f, 0.0f, nullptr);
        half->getCurve().addPoint (at (2.4999), 1.0f, 0.0f, nullptr);
        half->getCurve().addPoint (at (2.5), 0.0f, 0.0f, nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        const auto automated = render ("miniature automated.wav");
        auto diff = [&] (double from, double to)
        {
            double m = 0;
            const int a = (int) (from * rate), b = std::min ({ (int) (to * rate), plain.getNumSamples(), automated.getNumSamples() });
            for (int i = a; i < b; ++i) m = std::max (m, (double) std::abs (plain.getSample (0, i) - automated.getSample (0, i)));
            return m;
        };
        const double before = diff (0.1, 1.45), during = diff (1.6, 2.45), afterwards = diff (2.7, 3.9);
        check (plain.getNumSamples() > 0 && before == 0.0 && during > 0.05 && afterwards == 0.0,
               "Miniatures: a hand written as automation plays back where the curve holds it and nowhere else (before "
                   + juce::String (before, 6) + ", during " + juce::String (during, 3) + ", after " + juce::String (afterwards, 6) + ")");
    }

    //==============================================================================
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const int n = (int) rate * 6;
        const auto xl = source (n, 31), xr = source (n, 32);

        for (auto& id : family())
        {
            auto p = make (id);
            auto* m = asMini (p.get());
            const bool inst = p != nullptr && isInstrument (*p);
            const auto listed = inst ? fx::Instrument::category : fx::Miniature::category;
            check (m != nullptr && m->info.category == listed && p->supportsDoublePrecisionProcessing(),
                   id + ": built in, of the Miniatures' family, listed under " + listed + ", processes in double precision");
            if (m == nullptr) continue;
            const auto name = m->info.name;

            // ===== as it opens: silence in, silence out (as every non-generator, group 11)
            {
                auto q = make (id);
                std::vector<double> l ((size_t) rate, 0.0), r = l;
                run (*q, l, r, {}, false);
                double peak = 0;
                for (size_t i = 0; i < l.size(); ++i) peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
                check (peak == 0.0, name + (inst ? ": as it opens, with no notes, silence" : ": as it opens, silence in gives silence out")
                                        + " (peak " + juce::String (peak, 9) + ")");
            }

            // ===== 64-bit: a change of 1e-12 in the input reaches the output, in proportion (an instrument: a change
            // of 1e-9 cent in every note it plays)
            {
                auto runWith = [&] (double delta)
                {
                    auto q = make (id);
                    asMini (q.get())->setSerial (0x1234567890ABCDEFull);
                    linear (*q);
                    if (auto* qi = dynamic_cast<fx::Instrument*> (q.get())) qi->nudgePitch (delta * 1.0e3);
                    auto l = xl, r = xr;
                    juce::Random rnd (77);
                    for (size_t i = 0; i < l.size(); ++i) { const double e = rnd.nextDouble() * 2.0 - 1.0; l[i] += delta * e; r[i] += delta * e; }
                    run (*q, l, r);
                    return l;
                };
                const auto y0 = runWith (0.0), y1 = runWith (1.0e-12), y2 = runWith (2.0e-12);
                double d1 = 0, d2 = 0;
                for (size_t i = 0; i < y0.size(); ++i) { d1 += std::abs (y1[i] - y0[i]); d2 += std::abs (y2[i] - y0[i]); }
                const double ratio = d1 > 0 ? d2 / d1 : 0.0;
                check (d1 > 0.0 && std::abs (ratio - 2.0) < 0.02,
                       name + ": 64-bit throughout (a change of " + (inst ? "1e-9 cent" : "1e-12") + " reaches the output, and twice it twice as much: ratio "
                           + juce::String (ratio, 4) + ")");
            }

            // ===== the serial: the same serial, the same output; another, another; tolerances in their bands; Exact
            {
                auto play = [&] (std::uint64_t serial, bool exact)
                {
                    auto q = make (id);
                    asMini (q.get())->setSerial (serial);
                    busy (*q);
                    if (exact) set (*q, "exact", 1.0f);
                    const auto h = patternHand (id);
                    auto l = xl, r = xr;
                    run (*q, l, r, [&] (int b) { if (b == 300 && h.isNotEmpty()) asMini (q.get())->hold (h, true); });
                    return l;
                };
                const auto a = play (0xA11CE5EEDull, false), a2 = play (0xA11CE5EEDull, false), b = play (0xB0B5EEDull, false);
                const auto ea = play (0xA11CE5EEDull, true), eb = play (0xB0B5EEDull, true);
                check (maxDiff (a, a2) == 0.0, name + ": two instances with the same serial give the same output, sample for sample");
                check (maxDiff (a, b) > 1.0e-6, name + ": two different serials give different outputs (by " + juce::String (maxDiff (a, b), 6) + ")");
                check (maxDiff (ea, eb) == 0.0, name + ": with Exact on, two instances with different serials are identical");

                juce::StringArray outside;
                const auto& tol = m->tolerances();
                juce::Random rnd (9);
                for (int k = 0; k < 500; ++k)
                {
                    m->setSerial ((std::uint64_t) rnd.nextInt64());
                    for (size_t t = 0; t < tol.size(); ++t)
                        if (! fx::mini::insideBand (tol[t], m->tolerance ((int) t))) outside.addIfNotAlreadyThere (tol[t].name);
                }
                check (outside.isEmpty() && (! tol.empty() || m->serialSetsAlso().isNotEmpty()),
                       name + ": 500 serials, every tolerance inside its stated band (" + juce::String ((int) tol.size()) + " listed"
                           + (outside.isEmpty() ? juce::String() : "; outside: " + outside.joinIntoString (", ")) + ")");
            }

            // ===== the serial kept: in its state, by a preset; Recast changes it and Undo brings it back
            {
                auto q = make (id);
                auto* qm = asMini (q.get());
                const std::uint64_t s0 = 0x5E21A1000000001ull;
                qm->setSerial (s0);
                juce::MemoryBlock mb;
                q->getStateInformation (mb);
                auto r2 = make (id);
                r2->setStateInformation (mb.getData(), (int) mb.getSize());
                const auto presets = q->factoryPresets();
                if (! presets.empty()) q->applyFactoryPreset (presets.back());
                check (asMini (r2.get())->serial() == s0 && qm->serial() == s0 && presets.size() >= 12,
                       name + ": the serial is kept in its saved state and by a preset (" + juce::String ((int) presets.size()) + " factory presets, at least 12)");
            }
            {
                auto file = dir.getChildFile ("miniature " + id + ".tracktionedit");
                file.deleteFile();
                std::uint64_t saved = 0, recast = 0, undone = 0, redone = 0, copied = 0, reopened = 0;
                {
                    auto edit = te::createEmptyEdit (engine, file);
                    edit->ensureNumberOfAudioTracks (1);
                    tonkori::EngineProfile::applyToEdit (*edit);
                    juce::PluginDescription d;
                    p->fillInPluginDescription (d);
                    auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                    te::getAudioTracks (*edit)[0]->pluginList.insertPlugin (plug, 0, nullptr);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                    auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
                    auto* em = ext != nullptr ? asMini (dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance())) : nullptr;
                    if (em != nullptr)
                    {
                        saved = em->serial();
                        auto& hook = fx::undoStepHook();
                        auto keep = hook;
                        hook = [&] (fx::Processor& pr, const juce::String& nm, fx::UndoStep st) { return tonkori::builtinundo::record (*edit, pr, nm, std::move (st)); };
                        em->recast();
                        recast = em->serial();
                        edit->getUndoManager().undo();
                        undone = em->serial();
                        edit->getUndoManager().redo();
                        redone = em->serial();
                        edit->getUndoManager().undo();
                        hook = keep;
                        // a duplicated track carries the same serial (a copy of the session's state)
                        edit->getUndoManager().beginNewTransaction ("duplicate");
                        auto copy = tonkori::trackops::duplicate (*te::getAudioTracks (*edit)[0], {});
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                        if (auto* at = dynamic_cast<te::AudioTrack*> (copy.get()))
                            for (auto* pl : at->pluginList)
                                if (auto* e2 = dynamic_cast<te::ExternalPlugin*> (pl))
                                    if (auto* m2 = asMini (dynamic_cast<fx::Processor*> (e2->getAudioPluginInstance()))) copied = m2->serial();
                    }
                    te::EditFileOperations (*edit).save (true, true, false);
                }
                auto again = te::loadEditFromFile (engine, file);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                if (again != nullptr)
                    if (auto* t0 = te::getAudioTracks (*again)[0])
                        for (auto* pl : t0->pluginList)
                            if (auto* e2 = dynamic_cast<te::ExternalPlugin*> (pl))
                                if (auto* m2 = asMini (dynamic_cast<fx::Processor*> (e2->getAudioPluginInstance()))) reopened = m2->serial();
                check (saved != 0 && recast != saved && undone == saved && redone == recast,
                       name + ": Recast gives a new serial as one step of Edit > Undo; Undo brings the old one back, Redo the new");
                check (copied == saved && reopened == saved,
                       name + ": the serial survives a duplicated track and the session saved and reopened ("
                           + juce::String (fx::mini::serialText (reopened)) + ")");
            }

            // ===== the hands: act within one block; at rest when stated; the same as never held, where they say so
            {
                const auto hs = m->hands();
                juce::StringArray slow, notSame, stuck;
                for (int hi = 0; hi < (int) hs.size(); ++hi)
                {
                    const auto& h = hs[(size_t) hi];
                    auto ref = make (id), with = make (id);
                    for (auto* q : { ref.get(), with.get() }) { asMini (q)->setSerial (77); busy (*q); }
                    auto la = xl, ra = xr, lb = xl, rb = xr;
                    const int pressB = 200, releaseB = 260;          // 2.1 s in, held 0.64 s
                    run (*ref, la, ra);
                    double activityAfter = 1.0;
                    run (*with, lb, rb, [&] (int b)
                    {
                        if (b == pressB) asMini (with.get())->hold (h.id, true);
                        if (b == releaseB) asMini (with.get())->hold (h.id, false);
                        if (b == releaseB + 1 + (int) std::ceil (h.rest * rate / block)) activityAfter = asMini (with.get())->handActivity (hi);
                    });
                    const size_t s0 = (size_t) pressB * block + (size_t) std::llround (asMini (with.get())->handHeardAfter (hi) * rate), s1 = s0 + block;
                    if (maxDiff (la, lb, s0, s1) == 0.0 && maxDiff (ra, rb, s0, s1) == 0.0) slow.add (h.name);
                    const size_t after = (size_t) (releaseB + 1) * block + (size_t) std::ceil (h.rest * rate) + block;
                    if (h.sameAfter && (maxDiff (la, lb, after) > 1.0e-12 || maxDiff (ra, rb, after) > 1.0e-12))
                        notSame.add (h.name + " (" + juce::String (std::max (maxDiff (la, lb, after), maxDiff (ra, rb, after)), 9) + ")");
                    if (activityAfter > 1.0e-6) stuck.add (h.name);
                }
                check (! hs.empty() && slow.isEmpty(), name + ": every hand acts within one block of being held, or of when it says it is heard (" + juce::String ((int) hs.size()) + " hands"
                                                           + (slow.isEmpty() ? juce::String() : "; late: " + slow.joinIntoString (", ")) + ")");
                check (notSame.isEmpty() && stuck.isEmpty(), name + ": every hand is at rest within its stated time after release, and those that say so leave the sound as if never held"
                                                              + (notSame.isEmpty() && stuck.isEmpty() ? juce::String() : " (not: " + (notSame.joinIntoString (", ") + " " + stuck.joinIntoString (", ")).trim() + ")"));
            }

            // ===== Mix at zero: the input, exactly, at the latency reported (busy, hands held); an effect's rule
            if (! inst)
            {
                auto q = make (id);
                busy (*q);
                set (*q, m->faceIds()[3], 0.0f);
                const int lat = q->getLatencySamples();
                auto l = xl, r = xr;
                const auto hs = asMini (q.get())->hands();
                run (*q, l, r, [&] (int b) { if (b == 100) for (auto& h : hs) asMini (q.get())->hold (h.id, true); });
                double worst = 0;
                for (int i = lat; i < n; ++i) worst = std::max ({ worst, std::abs (l[(size_t) i] - xl[(size_t) (i - lat)]), std::abs (r[(size_t) i] - xr[(size_t) (i - lat)]) });
                check (worst == 0.0, name + ": " + m->faceIds()[3] + " at zero gives the input exactly, " + juce::String (lat) + " samples later, with every hand held (worst " + juce::String (worst, 12) + ")");
            }

            // ===== safe: two minutes of random settings and hands every block: finite, bounded, nothing allocated
            {
                auto q = make (id);
                auto* qm = asMini (q.get());
                juce::Random rnd (5);
                const auto src = source ((int) rate * 2, 21, 0.7);
                std::vector<double> l ((size_t) block), r ((size_t) block);
                juce::MidiBuffer midi;
                double peak = 0;
                bool finite = true;
                {
                    double* ch[2] { l.data(), r.data() };
                    juce::AudioBuffer<double> buf (ch, 2, block);
                    q->processBlock (buf, midi);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                }
                std::vector<juce::RangedAudioParameter*> params;
                for (auto* pr : q->getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (pr))
                        if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn", "memory" }.contains (rp->getParameterID())) params.push_back (rp);   // its own settings (the input and output gains are the strip's)
                const auto hs = qm->hands();
                midi.ensureSize (4096);       // the test's own buffer (an instrument's notes), grown before counting
                const long before = tonkori::testalloc::count.load();
                for (int b = 0; b < (int) (rate * 120 / block); ++b)
                {
                    for (auto* rp : params)
                    {
                        bool isHand = false;
                        for (auto& h : hs) if (h.id == rp->getParameterID()) isHand = true;
                        if (isHand) { if (rnd.nextInt (20) == 0) rp->setValueNotifyingHost (rp->getValue() > 0.5f ? 0.0f : 1.0f); }
                        else if (rnd.nextInt (3) == 0) rp->setValueNotifyingHost (rnd.nextFloat());
                    }
                    for (int i = 0; i < block; ++i) { l[(size_t) i] = src[(size_t) ((b * block + i) % (int) src.size())]; r[(size_t) i] = -0.7 * l[(size_t) i]; }
                    midi.clear();
                    if (inst)
                        for (int e = 0; e < 3; ++e)
                        {
                            const int at = rnd.nextInt (block), note = 24 + rnd.nextInt (84);
                            switch (rnd.nextInt (6))
                            {
                                case 0: case 1: midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) (1 + rnd.nextInt (127))), at); break;
                                case 2: case 3: midi.addEvent (juce::MidiMessage::noteOff (1, note), at); break;
                                case 4: midi.addEvent (juce::MidiMessage::pitchWheel (1, rnd.nextInt (16384)), at); break;
                                default: midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, rnd.nextBool() ? 127 : 0), at); break;
                            }
                        }
                    double* ch[2] { l.data(), r.data() };
                    juce::AudioBuffer<double> buf (ch, 2, block);
                    {
                        tonkori::testalloc::Scope counting;
                        q->processBlock (buf, midi);
                    }
                    for (int i = 0; i < block; ++i)
                    {
                        finite = finite && std::isfinite (l[(size_t) i]) && std::isfinite (r[(size_t) i]);
                        peak = std::max ({ peak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
                    }
                }
                const long allocated = tonkori::testalloc::count.load() - before;
                check (finite && peak < 16.0 && allocated == 0, name + ": two minutes of random settings and hands every block" + (inst ? ", notes, bends and the pedal among them" : juce::String())
                                                                    + ": finite, bounded (peak "
                                                                    + juce::String (peak, 2) + "), " + juce::String (allocated) + " allocations on the audio thread");
            }

            // ===== the face: four controls, at most six under the lid, a picture whose numbers move with the sound
            {
                auto q = make (id);
                auto* qm = asMini (q.get());
                auto panel = q->createPanel();
                panel->setSize (fx::Miniature::faceWidth, fx::Miniature::faceHeight);
                int knobs = 0;
                for (auto& fid : qm->faceIds())
                    for (auto* c : panel->getChildren())
                        if (c->getComponentID() == "mini.face." + fid && q->apvts.getParameter (fid) != nullptr) ++knobs;
                int lid = 0;
                for (auto* c : panel->getChildren()) if (c->getComponentID().startsWith ("mini.lid.")) ++lid;
                const bool hasExact = qm->lidIds().contains ("exact");
                busy (*q);
                const auto quiet = qm->stageNumbers();
                auto l = xl, r = xr;
                std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0);
                run (*q, l, r, {}, false);
                const auto silent = qm->stageNumbers();
                l = xl; r = xr;
                const auto h = patternHand (id).isNotEmpty() ? patternHand (id) : juce::String();
                run (*q, l, r, [&] (int b) { if (b == 300 && h.isNotEmpty()) qm->hold (h, true); });
                const auto loud = qm->stageNumbers();
                check (knobs == 4 && lid == qm->lidIds().size() && lid <= 6 && hasExact && silent != loud && ! quiet.empty(),
                       name + ": four controls on the face (" + juce::String (knobs) + "), " + juce::String (lid) + " under the lid (Exact among them), the picture's numbers move with the sound");
            }
        }

        // ===== a hand written by automation plays back: Permeance's Half on a tone, recorded and rendered
        automationTests (engine, dir);
    }
}

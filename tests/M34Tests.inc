// Included by EngineSelfTest.cpp. Build 46: the Classic Console (brief 5.1 to 5.3).
//   The Tonkori fader's law; the Desk's EQ and dynamics as modules of their own, sounding as the Desk does;
//   the modules preloaded on every channel, switched out (bit for bit nothing changes), swapped, undone;
//   a module switched in and turned is heard.

#include "ui/Console.h"

namespace consoletest
{
    using namespace fxt;
    using newfx::f1; using newfx::f2;
    namespace cs = tonkori::console;
    namespace fl = tonkori::ui::faderlaw;

    inline juce::AudioBuffer<float> noiseOf (int channels, int samples, int seed, float level)
    {
        juce::Random r (seed);
        juce::AudioBuffer<float> b (channels, samples);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * level);
        return b;
    }

    inline float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float m = 0.0f;
        for (int c = 0; c < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++c)
            for (int i = 0; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i) m = juce::jmax (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return m;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;

        // ===== the fader's law
        {
            bool knotsHold = true;
            for (auto& k : fl::knots()) knotsHold = knotsHold && std::abs (fl::toDb (k.position) - k.db) < 1.0e-9 && std::abs (fl::toPosition (k.db) - k.position) < 1.0e-9;
            double worst = 0.0;
            bool rising = true;
            double last = -1.0e9;
            for (int i = 0; i <= 1000; ++i)
            {
                const double p = i / 1000.0, db = fl::toDb (p);
                worst = juce::jmax (worst, std::abs (fl::toPosition (db) - p));
                rising = rising && db > last - 1.0e-12;
                last = db;
            }
            const double nearUnity = (fl::toDb (0.76) - fl::toDb (0.74)) / 2.0, low = (fl::toDb (0.16) - fl::toDb (0.14)) / 2.0;
            check (knotsHold && worst < 1.0e-9 && rising && std::abs (fl::toPosition (0.0) - 0.75) < 1.0e-12 && fl::toDb (1.0) == 6.0 && fl::toDb (0.0) == fl::minusInf,
                   "Fader law: 0 dB at 75 % of the travel, +6 at the top, -inf at the bottom; position and level convert both ways exactly and only rise");
            check (nearUnity < 0.55 && low > 1.5,
                   "Fader law: finest around unity (" + f2 (nearUnity) + " dB per 1 % of travel), coarse down low (" + f2 (low) + " dB per 1 % at -50 dB)");
            const auto range = fl::range();
            check (range.snapToLegalValue (-3.04) == -3.0 && range.snapToLegalValue (-71.6) == -72.0 && range.snapToLegalValue (-95.7) == fl::minusInf
                       && std::abs (range.convertTo0to1 (0.0) - 0.75) < 1.0e-12,
                   "Fader law: a fader steps by a tenth of a dB, by a whole dB below -60, and snaps to -inf at the bottom");
        }

        // ===== the Desk's two halves sound as the Desk does
        {
            const auto in = noiseOf (2, (int) rate, 7, 0.3f);
            auto whole = fx::create ("strip.desk"), eq = fx::create ("strip.deskEq"), dyn = fx::create ("strip.deskDyn");
            check (whole != nullptr && eq != nullptr && dyn != nullptr && eq->info.category == "EQ" && dyn->info.category == "Dynamics",
                   "Desk EQ and Desk Dynamics are processors of their own, in the EQ and the Dynamics lists");
            if (whole != nullptr && eq != nullptr && dyn != nullptr)
            {
                for (auto* p : { whole.get(), eq.get() })
                {
                    setP (*p, "hp", 80.0f); setP (*p, "lfGain", 4.0f); setP (*p, "lmGain", -3.0f); setP (*p, "lmFreq", 400.0f);
                    setP (*p, "hmGain", 2.5f); setP (*p, "hmFreq", 3000.0f); setP (*p, "hfGain", 3.0f); setP (*p, "hfBell", 1.0f);
                }
                const auto a = run (*whole, in, rate), b = run (*eq, in, rate);
                const float eqDiff = maxDiff (a, b);
                check (eqDiff == 0.0f && eq->getParameters().size() < whole->getParameters().size(),
                       "Desk EQ: the Desk with its dynamics at rest and the EQ module with the same settings give the same samples (largest difference "
                           + juce::String (eqDiff, 9) + ")");

                auto whole2 = fx::create ("strip.desk");
                for (auto* p : { whole2.get(), dyn.get() })
                {
                    setP (*p, "cRatio", 4.0f); setP (*p, "cThr", -24.0f); setP (*p, "cRel", 300.0f);
                    setP (*p, "gThr", -50.0f); setP (*p, "gRange", 20.0f);
                }
                const auto c = run (*whole2, in, rate), d = run (*dyn, in, rate);
                const float dynDiff = maxDiff (c, d), acted = maxDiff (d, in);
                check (dynDiff < 1.0e-5f && acted > 0.02f,
                       "Desk Dynamics: compresses as the Desk with a flat equalizer does (largest difference " + juce::String (dynDiff, 7) + "; it changed the noise by up to "
                           + juce::String (acted, 3) + ")");
                check (! eq->factoryPresets().empty() && ! dyn->factoryPresets().empty(),
                       "Desk EQ and Desk Dynamics each keep the Desk's presets that are theirs (" + juce::String ((int) eq->factoryPresets().size()) + " and "
                           + juce::String ((int) dyn->factoryPresets().size()) + ")");
            }
        }

        // ===== the slots' menus and the strip's knobs
        {
            const auto eqChoices = cs::choicesFor (cs::Slot::eq), dynChoices = cs::choicesFor (cs::Slot::dyn);
            size_t effects = 0;
            for (auto& e : fx::catalogue()) effects += e.info.kind == fx::Info::Kind::effect ? 1u : 0u;
            bool eqFirst = true, seenOther = false;
            for (auto& c : eqChoices) { if (c.category != "EQ") seenOther = true; else if (seenOther) eqFirst = false; }
            check (eqChoices.size() == effects && dynChoices.size() == effects && eqFirst && dynChoices.front().category == "Dynamics",
                   "Classic Console: each slot offers every effect of the roster (" + juce::String ((int) eqChoices.size()) + "), its own kind first");
            juce::StringArray missing;
            for (auto* id : { "strip.deskEq", "strip.deskDyn", "eq.parametric", "dyn.compressor", "dyn.opto" })
            {
                auto p = fx::create (id);
                const auto knobs = cs::knobsFor (id, p.get());
                if (knobs.empty() || knobs.size() > 10) missing.add (juce::String (id) + " has " + juce::String ((int) knobs.size()) + " knobs");
                for (auto& k : knobs) if (p->apvts.getParameter (k.id) == nullptr) missing.add (juce::String (id) + "/" + k.id);
            }
            check (missing.isEmpty(), "Classic Console: every knob a module shows is one of its processor's parameters" + (missing.isEmpty() ? juce::String() : ": " + missing.joinIntoString (", ")));
        }

        // ===== the modules in a session
        {
            auto src = dir.getChildFile ("console_noise.wav");
            writeWav (src, noiseOf (2, (int) (rate * 2.0), 3, 0.25f), rate, 32);
            auto edit = newEdit (engine, dir, "console", 2);
            auto tracks = te::getAudioTracks (*edit);
            for (auto* t : tracks) t->insertWaveClip ("n", src, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
            const auto before = renderTracks (engine, *edit, { tracks[0] }, dir.getChildFile ("console_0.wav"), rate, 2.0);

            edit->getUndoManager().beginNewTransaction ("Classic Console: EQ and dynamics on every channel");
            int added = 0;
            for (auto* t : tracks) added += cs::preload (*t);
            auto* eq = cs::moduleOf (*tracks[0], cs::Slot::eq);
            auto* dyn = cs::moduleOf (*tracks[0], cs::Slot::dyn);
            const bool placed = added == 4 && eq != nullptr && dyn != nullptr && ! eq->isEnabled() && ! dyn->isEnabled()
                                && tracks[0]->pluginList.indexOf (eq) == 0 && tracks[0]->pluginList.indexOf (dyn) == 1
                                && cs::processorIdOf (*eq) == "strip.deskEq" && cs::processorIdOf (*dyn) == "strip.deskDyn";
            int again = 0;
            for (auto* t : tracks) again += cs::preload (*t);
            const auto preloaded = renderTracks (engine, *edit, { tracks[0] }, dir.getChildFile ("console_1.wav"), rate, 2.0);
            const float diff = maxDiff (before, preloaded);
            check (placed && again == 0 && diff == 0.0f,
                   "Classic Console: every channel gets a Desk EQ and a Desk Dynamics at the head of its chain, switched out, once; the channel sounds bit for bit as before");

            // switched in and turned: heard
            if (eq != nullptr)
            {
                // switched in as the console's In switch does it (Build 71: a resting module is off the graph with its
                // own Bypass on, so the engine's flag alone would leave it bypassed)
                tonkori::bypass::set (*eq, false);
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (eq))
                    if (auto* inst = fx::asTonkori (ext->getAudioPluginInstance())) { setP (*inst, "hfGain", 6.0f); setP (*inst, "hfFreq", 2000.0f); }
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            }
            const auto lifted = renderTracks (engine, *edit, { tracks[0] }, dir.getChildFile ("console_2.wav"), rate, 2.0);
            const double by = rmsDb (lifted, 0, 4800, 91200) - rmsDb (before, 0, 4800, 91200);
            check (by > 2.0 && by < 6.0, "Classic Console: the EQ module switched in with its HF shelf at +6 dB from 2 kHz is heard (" + f2 (by) + " dB on the noise)");

            // swapped for another processor of the roster: same slot, same place, same switch; one undo step puts it back
            edit->getUndoManager().beginNewTransaction ("Classic Console: Dynamics is now Opto Leveler");
            auto* swapped = cs::swap (*tracks[0], cs::Slot::dyn, "dyn.opto");
            const bool swapOk = swapped != nullptr && cs::processorIdOf (*swapped) == "dyn.opto" && tracks[0]->pluginList.indexOf (swapped) == 1
                                && ! swapped->isEnabled() && swapped->state[cs::slotProp].toString() == "dyn" && cs::moduleOf (*tracks[0], cs::Slot::dyn) == swapped;
            edit->getUndoManager().beginNewTransaction();
            edit->getUndoManager().undo();
            auto* back = cs::moduleOf (*tracks[0], cs::Slot::dyn);
            check (swapOk && back != nullptr && cs::processorIdOf (*back) == "strip.deskDyn" && tracks[0]->pluginList.indexOf (back) == 1,
                   "Classic Console: a slot takes another processor (Opto Leveler) in the same place, switched as before; one Undo puts the Desk Dynamics back");

            // Undo of the preload takes the modules away for good: the channel is not given them again
            edit->ensureNumberOfAudioTracks (3);
            auto* third = te::getAudioTracks (*edit)[2];
            edit->getUndoManager().beginNewTransaction ("Classic Console: modules on the new channel");
            const int onThird = cs::preload (*third);
            edit->getUndoManager().beginNewTransaction();
            edit->getUndoManager().undo();
            const int offeredAgain = cs::preload (*third);
            check (onThird == 2 && cs::moduleOf (*third, cs::Slot::eq) == nullptr && offeredAgain == 0 && cs::moduleOf (*tracks[0], cs::Slot::eq) != nullptr,
                   "Classic Console: modules taken away by Undo stay away (a channel is offered them once)");

            // saved and opened again: the slots are known by their tag
            edit->getUndoManager().clearUndoHistory();
            te::EditFileOperations (*edit).save (true, true, false);
            const auto file = edit->editFileRetriever();
            eq = dyn = nullptr; swapped = back = nullptr;
            tracks.clear();
            edit = nullptr;
            auto reopened = te::loadEditFromFile (engine, file);
            auto copied = reopened != nullptr ? te::getAudioTracks (*reopened) : juce::Array<te::AudioTrack*>();
            auto* eqAgain = ! copied.isEmpty() ? cs::moduleOf (*copied[0], cs::Slot::eq) : nullptr;
            check (eqAgain != nullptr && eqAgain->isEnabled() && cs::moduleOf (*copied[0], cs::Slot::dyn) != nullptr,
                   "Classic Console: the modules and their switches come back with the session");
        }
    }
}

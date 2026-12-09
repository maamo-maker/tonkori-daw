// Included by EngineSelfTest.cpp. Build 46: a Tonkori processor's parameter set from the engine's side.
//   The engine sets a hosted parameter with setValue() and announces nothing. The processors read their values from
//   a copy that only followed announced changes, so an automation lane on a Tonkori processor, and the Assistant's
//   "set a parameter", moved the figures and not the sound, the knob or the saved state. These tests set parameters
//   the way the engine does and listen to the result.

#include "fx/FxUI.h"

namespace hostparams
{
    using namespace fxt;
    using newfx::make; using newfx::f1; using newfx::f2;

    /** As the engine's automation and the Assistant's tool do it: the value, and no word to anyone. */
    inline void hostSets (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValue (rp->convertTo0to1 (plain));
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        const double rate = 48000.0;

        // ===== every parameter of every processor: what the host sets is what the processor reads
        {
            int processors = 0, params = 0;
            juce::StringArray behind, twice;
            for (auto& e : fx::catalogue())
            {
                auto p = e.create();
                ++processors;
                juce::StringArray ids;
                for (auto* prm : p->getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    {
                        if (ids.contains (rp->getParameterID())) twice.add (e.info.name + " / " + rp->getParameterID());
                        ids.add (rp->getParameterID());
                    }
                for (auto* prm : p->getParameters())
                {
                    auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm);
                    if (rp == nullptr) continue;
                    ++params;
                    const float now = rp->getValue();
                    const float to = dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr ? (now >= 0.5f ? 0.0f : 1.0f) : (now > 0.6f ? 0.23f : 0.81f);
                    rp->setValue (to);
                    const float plain = rp->convertFrom0to1 (rp->getValue());
                    const float read = p->raw (rp->getParameterID().toRawUTF8());
                    if (std::abs (read - plain) > 1.0e-4f * juce::jmax (1.0f, std::abs (plain))) behind.add (e.info.name + " / " + rp->getParameterID());
                }
            }
            check (twice.isEmpty(), "Parameters: no processor has two parameters with one id" + (twice.isEmpty() ? juce::String() : " (twice: " + twice.joinIntoString (", ") + ")"));
            check (behind.isEmpty() && processors == (int) fx::catalogue().size() && params > 400,
                   "Host-set parameters: all " + juce::String (params) + " parameters of the " + juce::String (processors) + " processors read what the host set"
                       + (behind.isEmpty() ? juce::String() : " (behind: " + behind.joinIntoString (", ").substring (0, 300) + ")"));
        }

        // ===== heard
        {
            auto p = make ("dyn.limiter");
            const auto in = sine (1000.0, 0.25f, rate, 0.6);
            const auto before = run (*p, in, rate);
            hostSets (*p, "in", -12.0f);
            const auto after = run (*p, in, rate);
            const int a = (int) (0.35 * rate), b = (int) (0.6 * rate) - 1;
            const double change = rmsDb (after, 0, a, b) - rmsDb (before, 0, a, b);
            hostSets (*p, "inOn", 0.0f);                               // a switch, set the same way
            const auto off = run (*p, in, rate);
            const double back = rmsDb (off, 0, a, b) - rmsDb (before, 0, a, b);
            check (std::abs (change + 12.0) < 0.05 && std::abs (back) < 0.05,
                   "Host-set parameters: the Limiter's input set to -12 dB by the host is heard (" + f2 (change) + " dB), and its switch set off by the host is too (" + f2 (back) + " dB)");

            // ===== saved, and loaded over it
            juce::MemoryBlock withMinus12;
            hostSets (*p, "inOn", 1.0f);
            p->getStateInformation (withMinus12);
            auto q = make ("dyn.limiter");
            juce::MemoryBlock fresh;
            q->getStateInformation (fresh);                            // a state with the input at 0 dB
            q->setStateInformation (withMinus12.getData(), (int) withMinus12.getSize());
            const float loaded = q->raw ("in");
            // the processor the host moved to -12 now loads the state that says 0: it must go to 0, though its state's own copy never left 0
            p->setStateInformation (fresh.getData(), (int) fresh.getSize());
            const float over = p->raw ("in");
            check (std::abs (loaded + 12.0f) < 1.0e-3f && std::abs (over) < 1.0e-3f,
                   "Host-set parameters: the value the host set is in the saved state (" + f1 (loaded) + " dB loaded elsewhere), and a state loaded over it wins (" + f1 (over) + " dB)");
        }

        // ===== the Transient Shaper's output gain acts once (builds 43 to 45: a second parameter with the id "out" made it act twice)
        {
            auto p = make ("dyn.transient");
            const auto in = sine (1000.0, 0.1f, rate, 0.6);
            const auto flat = run (*p, in, rate);
            setP (*p, "out", 6.0f);
            const auto up = run (*p, in, rate);
            const int a = (int) (0.35 * rate), b = (int) (0.6 * rate) - 1;
            const double g = rmsDb (up, 0, a, b) - rmsDb (flat, 0, a, b);
            check (std::abs (g - 6.0) < 0.05, "Transient Shaper: its output gain at +6 dB gives +6 dB (" + f2 (g) + " dB)");
        }

        // ===== shown: the knob, the switch and the menu follow
        {
            auto p = make ("dyn.compressor");
            fx::Knob knob (*p, "thr", "Threshold");
            fx::Toggle toggle (*p, "autoRel", "Auto");
            fx::Choice choice (*p, "det");
            const double knobBefore = knob.slider.getValue();
            const bool toggleBefore = toggle.getToggleState();
            hostSets (*p, "thr", -33.0f);
            hostSets (*p, "autoRel", toggleBefore ? 0.0f : 1.0f);
            hostSets (*p, "det", 1.0f);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            check (std::abs (knob.slider.getValue() + 33.0) < 0.06 && std::abs (knobBefore + 18.0) < 0.06 && toggle.getToggleState() != toggleBefore && choice.getSelectedItemIndex() == 1,
                   "Host-set parameters: a knob, a switch and a menu show what the host set within a third of a second (threshold " + f1 (knob.slider.getValue()) + " dB)");
        }

        // ===== in a session: the Assistant's way of setting a parameter, and an automation lane on an effect's parameter
        {
            auto src = dir.getChildFile ("hostparams_sine.wav");
            writeWav (src, sine (1000.0, 0.25f, rate, 3.0), rate, 32);
            auto edit = newEdit (engine, dir, "host-params", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            t->insertWaveClip ("sine", src, { { 0_tp, te::TimePosition::fromSeconds (3.0) }, {} }, false);
            auto proc = fx::create ("dyn.limiter");
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            t->pluginList.insertPlugin (plug, 0, nullptr);
            te::AutomatableParameter::Ptr input;
            for (auto* a : plug->getAutomatableParameters()) if (a->paramID == "in") input = a;
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
            auto* inst = ext != nullptr ? fx::asTonkori (ext->getAudioPluginInstance()) : nullptr;
            auto* ranged = inst != nullptr ? dynamic_cast<juce::RangedAudioParameter*> (inst->apvts.getParameter ("in")) : nullptr;
            check (input != nullptr && ranged != nullptr, "Host-set parameters: in a session the Limiter's input gain is one of the engine's parameters");
            if (input != nullptr && ranged != nullptr)
            {
                auto level = [&] (const juce::AudioBuffer<float>& b, double at) { const int a = (int) (at * rate); return rmsDb (b, 0, a, a + 9600); };
                const auto plain = renderTracks (engine, *edit, { t }, dir.getChildFile ("hostparams_0.wav"), rate, 3.0);

                // as the Assistant's tool does it: the engine's parameter, through the undo history
                edit->getUndoManager().beginNewTransaction ("Assistant: set");
                const int heldBefore = input->getReferenceCount();
                tonkori::ai::daw::setParam (*edit, input, ranged->convertTo0to1 (-12.0f));
                const int heldAfter = input->getReferenceCount();
                const auto set = renderTracks (engine, *edit, { t }, dir.getChildFile ("hostparams_1.wav"), rate, 3.0);
                const double bySet = level (set, 1.0) - level (plain, 1.0);
                edit->getUndoManager().undo();
                const auto undone = renderTracks (engine, *edit, { t }, dir.getChildFile ("hostparams_2.wav"), rate, 3.0);
                const double byUndo = level (undone, 1.0) - level (plain, 1.0);
                check (std::abs (bySet + 12.0) < 0.1 && std::abs (byUndo) < 0.1,
                       "Host-set parameters: the Assistant's tool sets the Limiter's input to -12 dB and it is heard (" + f2 (bySet) + " dB); Undo is heard too (" + f2 (byUndo) + " dB)");

                // an automation lane on the effect: 0 dB for the first second, then -12 dB
                auto* um = &edit->getUndoManager();
                const float n0 = ranged->convertTo0to1 (0.0f), n12 = ranged->convertTo0to1 (-12.0f);
                tonkori::automation::addPoint (*input, te::TimePosition::fromSeconds (0.0), n0, um);
                tonkori::automation::addPoint (*input, te::TimePosition::fromSeconds (1.0), n0, um);
                tonkori::automation::addPoint (*input, te::TimePosition::fromSeconds (1.05), n12, um);
                tonkori::automation::addPoint (*input, te::TimePosition::fromSeconds (3.0), n12, um);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                const auto drawn = renderTracks (engine, *edit, { t }, dir.getChildFile ("hostparams_3.wav"), rate, 3.0);
                const double early = level (drawn, 0.5) - level (plain, 0.5), late = level (drawn, 2.0) - level (plain, 2.0);
                check (std::abs (early) < 0.2 && std::abs (late + 12.0) < 0.2,
                       "Host-set parameters: an automation lane on the Limiter's input plays as drawn (" + f2 (early) + " dB before the step, " + f2 (late) + " dB after it)");

                // the undo history must not keep a parameter alive: a session destroys its history after its plug-ins, and a
                // parameter with an automation curve (as this one now has) then reached for the plug-in it had outlived
                edit->getUndoManager().beginNewTransaction ("Assistant: set again");
                tonkori::ai::daw::setParam (*edit, input, ranged->convertTo0to1 (-3.0f));
                check (heldAfter == heldBefore, "Assistant: a parameter it changed is not held by the undo history (held " + juce::String (heldBefore) + " times before, "
                                                    + juce::String (heldAfter) + " after), so closing the session afterwards is clean");
            }
            input = nullptr; plug = nullptr; proc = nullptr;
            edit = nullptr;                                            // (with the old way this crashed here once freed memory is scribbled on)
        }
    }
}

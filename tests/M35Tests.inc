// Included by EngineSelfTest.cpp. Build 46: clip envelopes (Live's): a curve of the clip's own that moves any
//   parameter of its track while the clip plays, and goes where the clip goes.

#include "model/ClipEnvelopes.h"

namespace clipenvtest
{
    using namespace fxt;
    using newfx::f2;
    namespace ce = tonkori::clipenv;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto src = dir.getChildFile ("clipenv_sine.wav");
        writeWav (src, sine (1000.0, 0.25f, rate, 6.0), rate, 32);
        auto edit = newEdit (engine, dir, "clip-envelopes", 1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto clip = t->insertWaveClip ("sine", src, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, {} }, false);
        auto level = [&] (const juce::AudioBuffer<float>& b, double at) { const int a = (int) (at * rate); return rmsDb (b, 0, a, a + 9600); };
        const auto plain = renderTracks (engine, *edit, { t }, dir.getChildFile ("clipenv_0.wav"), rate, 8.0);

        // a step on the volume: 0 dB, then -12 dB from 2 s into the clip
        auto* vp = t->getVolumePlugin();
        const float unity = te::decibelsToVolumeFaderPosition (0.0f), down = te::decibelsToVolumeFaderPosition (-12.0f);
        edit->getUndoManager().beginNewTransaction ("Clip envelope");
        auto env = ce::envelopeFor (*clip, *vp->volParam, true);
        check (env != nullptr && ce::targetsFor (*clip).size() >= 2 && ce::targetsFor (*clip)[0].name == "Volume",
               "Clip envelopes: a clip offers its track's volume, pan and every insert's parameters, and makes an envelope for one");
        if (env == nullptr) return;
        ce::addPoint (*clip, *env, *vp->volParam, te::TimePosition::fromSeconds (0.0), unity);
        ce::addPoint (*clip, *env, *vp->volParam, te::TimePosition::fromSeconds (2.0), unity);
        ce::addPoint (*clip, *env, *vp->volParam, te::TimePosition::fromSeconds (2.02), down);
        ce::addPoint (*clip, *env, *vp->volParam, te::TimePosition::fromSeconds (4.0), down);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        const auto stepped = renderTracks (engine, *edit, { t }, dir.getChildFile ("clipenv_1.wav"), rate, 8.0);
        const double early = level (stepped, 1.0) - level (plain, 1.0), late = level (stepped, 3.0) - level (plain, 3.0);
        check (std::abs (early) < 0.1 && std::abs (late + 12.0) < 0.2 && ce::curveOf (*env).getNumPoints() == 4,
               "Clip envelopes: a step on the clip's volume plays as drawn (" + f2 (early) + " dB before it, " + f2 (late) + " dB after it)");

        // the clip moves to 2 s: the step goes with it (now at 4 s)
        clip->setStart (te::TimePosition::fromSeconds (2.0), false, true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        const auto moved = renderTracks (engine, *edit, { t }, dir.getChildFile ("clipenv_2.wav"), rate, 8.0);
        const auto plainMoved = [&] { auto c2 = plain; return c2; }();
        const double before = level (moved, 3.0), after = level (moved, 5.0);
        check (std::abs (after - before + 12.0) < 0.3,
               "Clip envelopes: moved with its clip, the step comes 2 s later as the clip does (" + f2 (before) + " dB at 3 s, " + f2 (after) + " dB at 5 s)");
        juce::ignoreUnused (plainMoved);
        clip->setStart (te::TimePosition::fromSeconds (0.0), false, true);

        // a point dragged and removed, through the undo history
        edit->getUndoManager().beginNewTransaction ("Clip envelope: move a point");
        const int idx = ce::movePoint (*clip, *env, *vp->volParam, 3, te::TimePosition::fromSeconds (4.0), te::decibelsToVolumeFaderPosition (-6.0f));
        const float moved3 = ce::curveOf (*env).getPointValue (idx);
        edit->getUndoManager().beginNewTransaction();
        edit->getUndoManager().undo();
        const float back3 = ce::curveOf (*env).getPointValue (3);
        check (std::abs (moved3 - te::decibelsToVolumeFaderPosition (-6.0f)) < 1.0e-6f && std::abs (back3 - down) < 1.0e-6f,
               "Clip envelopes: a point is moved, and one Undo puts it back");

        // on an insert's parameter: a Limiter's input, -12 dB in the second half
        {
            auto proc = fx::create ("dyn.limiter");
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            t->pluginList.insertPlugin (plug, 0, nullptr);
            ce::remove (*clip, *env);
            env = nullptr;
            te::AutomatableParameter::Ptr input;
            for (auto& target : ce::targetsFor (*clip)) if (target.param->paramID == "in" && target.group == plug->getName()) input = target.param;
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
            auto* inst = ext != nullptr ? fx::asTonkori (ext->getAudioPluginInstance()) : nullptr;
            auto* ranged = inst != nullptr ? dynamic_cast<juce::RangedAudioParameter*> (inst->apvts.getParameter ("in")) : nullptr;
            if (input != nullptr && ranged != nullptr)
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                const auto flat = renderTracks (engine, *edit, { t }, dir.getChildFile ("clipenv_3.wav"), rate, 8.0);
                edit->getUndoManager().beginNewTransaction ("Clip envelope on the Limiter");
                auto lim = ce::envelopeFor (*clip, *input, true);
                const float n0 = ranged->convertTo0to1 (0.0f), n12 = ranged->convertTo0to1 (-12.0f);
                ce::addPoint (*clip, *lim, *input, te::TimePosition::fromSeconds (0.0), n0);
                ce::addPoint (*clip, *lim, *input, te::TimePosition::fromSeconds (2.0), n0);
                ce::addPoint (*clip, *lim, *input, te::TimePosition::fromSeconds (2.02), n12);
                ce::addPoint (*clip, *lim, *input, te::TimePosition::fromSeconds (4.0), n12);
                ce::show (*clip, input.get());
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                const auto limited = renderTracks (engine, *edit, { t }, dir.getChildFile ("clipenv_4.wav"), rate, 8.0);
                const double e1 = level (limited, 1.0) - level (flat, 1.0), e2 = level (limited, 3.0) - level (flat, 3.0);
                check (std::abs (e1) < 0.1 && std::abs (e2 + 12.0) < 0.2 && ce::shown (*clip) == lim,
                       "Clip envelopes: on an insert's parameter (the Limiter's input) it is heard too (" + f2 (e1) + " dB, then " + f2 (e2) + " dB); the clip shows it");

                // split at 3 s: the second half keeps its part of the curve
                te::SelectableList l;
                l.add (clip.get());
                te::splitClips (l, te::TimePosition::fromSeconds (3.0));
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                const auto split = renderTracks (engine, *edit, { t }, dir.getChildFile ("clipenv_5.wav"), rate, 8.0);
                const double s1 = level (split, 1.0) - level (flat, 1.0), s2 = level (split, 2.5) - level (flat, 2.5), s3 = level (split, 3.5) - level (flat, 3.5);
                check (t->getClips().size() == 2 && std::abs (s1) < 0.1 && std::abs (s2 + 12.0) < 0.2 && std::abs (s3 + 12.0) < 0.2,
                       "Clip envelopes: split in two, each half keeps its part (" + f2 (s1) + ", " + f2 (s2) + ", " + f2 (s3) + " dB)");

                // saved and opened again
                edit->getUndoManager().clearUndoHistory();
                te::EditFileOperations (*edit).save (true, true, false);
                const auto file = edit->editFileRetriever();
                clip = nullptr; lim = nullptr; input = nullptr; plug = nullptr;
                edit = nullptr;
                auto reopened = te::loadEditFromFile (engine, file);
                int withCurves = 0;
                if (reopened != nullptr)
                    for (auto* c : te::getAudioTracks (*reopened)[0]->getClips())
                        if (auto* list = c->getAutomationCurveList (false)) for (auto& m : list->getItems()) withCurves += te::hasAnyPoints (*m) ? 1 : 0;
                check (withCurves == 2, "Clip envelopes: saved with the session and back when it opens (" + juce::String (withCurves) + " clips with their curves)");
            }
            else check (false, "Clip envelopes: the Limiter's input is one of the clip's targets");
        }
    }
}

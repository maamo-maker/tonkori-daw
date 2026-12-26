#pragma once

#include <JuceHeader.h>
#include "../../engine/DeskMeter.h"
#include "../../model/Routing.h"

namespace te = tracktion;

/*  Where the mixer's meters listen (Build 67), and the hub that keeps their cores.

    A track (and an input, which plays through its track) is metered before its fader: at the input of its first
    volume stage, after its inserts. A bus and the master are metered after their faders: at the output of their
    main volume stage. Both are the volume plug-in's taps (engine patch 0030). Every output meter measures true
    peak.

    The hub creates a core the first time a strip asks for one and never frees it while the audio thread might be
    inside it: a core whose track went away, or that was replaced when the rate changed, waits two seconds. */

namespace tonkori::ui::desk
{
    namespace dm = tonkori::deskmeter;

    enum class Placement { preFader, postFader };

    /** The first volume stage (a VCA's gain stage when there is one, else the fader): what goes in is "before the fader". */
    inline te::VolumeAndPanPlugin* preFaderPlugin (te::Track& t)
    {
        for (auto* p : t.getAllPlugins())
            if (auto* v = dynamic_cast<te::VolumeAndPanPlugin*> (p)) return v;
        return nullptr;
    }

    /** The main fader (the last volume stage): what comes out is "after the fader". */
    inline te::VolumeAndPanPlugin* postFaderPlugin (te::Track& t)
    {
        te::VolumeAndPanPlugin* last = nullptr;
        for (auto* p : t.getAllPlugins())
            if (auto* v = dynamic_cast<te::VolumeAndPanPlugin*> (p)) last = v;
        return last;
    }

    inline Placement placementFor (te::Track& t) { return tonkori::routing::isBus (t) ? Placement::postFader : Placement::preFader; }

    //==============================================================================
    class MeterHub : private juce::Timer
    {
    public:
        explicit MeterHub (te::Engine& e) : engine (e)
        {
            auto& props = e.getPropertyStorage().getPropertiesFile();
            overSamples = juce::jlimit (1, 10, props.getIntValue ("tkDeskOverSamples", 3));
            rmsPlus3 = props.getBoolValue ("tkDeskRmsPlus3", false);
            startTimerHz (2);
        }

        ~MeterHub() override
        {
            stopTimer();
            for (auto& a : attached) detach (a);   // each waits until no audio thread is inside its tap (patch 0034): then
                                                    // the taps and cores can go (a 30 ms sleep used to stand in for that)
        }

        int overSamples = 3;                  // an over: this many full-scale samples in a row
        bool rmsPlus3 = false;                // RMS read with the +3 dB alignment (a sine reads its peak)

        void setOverSamples (int n)
        {
            overSamples = juce::jlimit (1, 10, n);
            engine.getPropertyStorage().getPropertiesFile().setValue ("tkDeskOverSamples", overSamples);
            for (auto& a : attached) a.core->setOverSamples (overSamples);
        }

        void setRmsPlus3 (bool on)
        {
            rmsPlus3 = on;
            engine.getPropertyStorage().getPropertiesFile().setValue ("tkDeskRmsPlus3", on);
        }

        /** A track's or a bus's core, at its place; null when it has no fader to listen at. */
        std::shared_ptr<dm::Core> coreFor (te::Track& t)
        {
            const auto where = placementFor (t);
            auto* vp = where == Placement::preFader ? preFaderPlugin (t) : postFaderPlugin (t);
            return vp != nullptr ? coreAt (*vp, where, false) : nullptr;
        }

        /** The master's core, after its fader, with true peak. */
        std::shared_ptr<dm::Core> masterCore (te::Edit& e)
        {
            auto vp = e.getMasterVolumePlugin();
            return vp != nullptr ? coreAt (*vp, Placement::postFader, true) : nullptr;
        }

        int numAttached() const { return (int) attached.size(); }

    private:
        struct Attached
        {
            te::Selectable::WeakRef plugin;
            Placement where;
            bool truePeak = false;
            std::shared_ptr<dm::Core> core;            // outlives its tap (declared first)
            std::unique_ptr<dm::Tap> tap;
        };
        struct Retired { std::shared_ptr<dm::Core> core; std::unique_ptr<dm::Tap> tap; double at; };

        te::Engine& engine;
        std::vector<Attached> attached;
        std::vector<Retired> retired;
        double preparedRate = 0.0;

        double rate() const
        {
            const auto r = engine.getDeviceManager().getSampleRate();
            return r > 0 ? r : 48000.0;
        }

        static te::VolumeAndPanPlugin* pluginOf (const Attached& a) { return dynamic_cast<te::VolumeAndPanPlugin*> (a.plugin.get()); }

        void setTap (te::VolumeAndPanPlugin& vp, Placement where, dm::Tap* tap)
        {
            if (where == Placement::preFader) vp.setPreFaderTap (tap);
            else vp.setPostFaderTap (tap);
        }

        void detach (Attached& a)
        {
            if (auto* vp = pluginOf (a))
            {
                auto* current = a.where == Placement::preFader ? vp->getPreFaderTap() : vp->getPostFaderTap();
                if (current == a.tap.get()) setTap (*vp, a.where, nullptr);
            }
        }

        std::shared_ptr<dm::Core> coreAt (te::VolumeAndPanPlugin& vp, Placement where, bool truePeak)
        {
            for (auto& a : attached)
                if (pluginOf (a) == &vp && a.where == where)
                {
                    auto* current = where == Placement::preFader ? vp.getPreFaderTap() : vp.getPostFaderTap();
                    if (current != a.tap.get()) setTap (vp, where, a.tap.get());
                    return a.core;
                }
            if (preparedRate <= 0.0) preparedRate = rate();
            Attached a;
            a.plugin = &vp;
            a.where = where;
            a.truePeak = truePeak;
            a.core = makeCore (truePeak);
            a.tap = std::make_unique<dm::Tap> (*a.core);
            setTap (vp, where, a.tap.get());
            attached.push_back (std::move (a));
            return attached.back().core;
        }

        std::shared_ptr<dm::Core> makeCore (bool truePeak) const
        {
            auto c = std::make_shared<dm::Core>();
            c->prepare (preparedRate > 0.0 ? preparedRate : 48000.0);
            c->setTruePeak (truePeak);
            c->setOverSamples (overSamples);
            return c;
        }

        void timerCallback() override
        {
            const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            // a fader that went away (its track deleted): its core waits, then goes
            for (auto it = attached.begin(); it != attached.end();)
                if (pluginOf (*it) == nullptr) { retired.push_back ({ std::move (it->core), std::move (it->tap), now }); it = attached.erase (it); }
                else ++it;
            // the device's rate changed: every core made anew at the new rate
            if (std::abs (rate() - preparedRate) > 0.5)
            {
                preparedRate = rate();
                for (auto& a : attached)
                {
                    auto fresh = makeCore (a.truePeak);
                    auto tap = std::make_unique<dm::Tap> (*fresh);
                    if (auto* vp = pluginOf (a)) setTap (*vp, a.where, tap.get());
                    retired.push_back ({ std::move (a.core), std::move (a.tap), now });
                    a.core = std::move (fresh);
                    a.tap = std::move (tap);
                }
            }
            retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.at > 2.0; }), retired.end());
        }
    };
}

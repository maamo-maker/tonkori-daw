#pragma once

#include <JuceHeader.h>
#include "Scene.h"

namespace te = tracktion;

/*  Tonkori Immersive: the monitor section on the speaker bus (phase 3 basic, Build 53; phase 6 extends it with
    fold-down and bass management, Build 54). docs/DESIGN-IMMERSIVE.md. */

namespace tonkori::immersive::engine
{
    //==============================================================================
    /** The speaker set's calibration on the speaker bus: each speaker's trim, delay (to the sample) and mute from the
        output layout, and a solo. Phase 6 adds bass management and fold-down. */
    class MonitorPlugin : public te::Plugin
    {
    public:
        static constexpr int maxDelaySamples = 192000 / 10;   // 100 ms at 192 kHz

        MonitorPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            soloMask.referTo (state, "solo", nullptr, juce::String());
        }
        ~MonitorPlugin() override { notifyListenersOfDeletion(); }

        static const char* getPluginName()               { return "Tonkori Immersive Monitor"; }
        static inline const char* xmlTypeName = "tkImmersiveMonitor";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Monitor"; }
        juce::String getSelectableDescription() override  { return getName(); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override              { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override { return n; }

        /** Speakers soloed (indices); empty: none, all play. Not saved with the session's undo history. */
        juce::CachedValue<juce::String> soloMask;

        void setSolo (const juce::Array<int>& speakers)
        {
            juce::StringArray s;
            for (auto i : speakers) s.add (juce::String (i));
            soloMask = s.joinIntoString (",");
            refresh();
        }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            rate = info.sampleRate;
            refresh();
        }
        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override { initialise (info); }
        void deinitialise() override {}

        /** Message thread: the output layout's calibration (and the solo) to the audio thread. */
        void refresh()
        {
            const auto layout = scene::outputLayout (edit);
            Settings s;
            juce::StringArray solo;
            solo.addTokens (soloMask.get(), ",", {});
            for (size_t i = 0; i < layout.speakers.size(); ++i)
            {
                const auto& sp = layout.speakers[i];
                const bool soloed = solo.isEmpty() || solo.contains (juce::String ((int) i));
                s.gain.push_back (sp.muted || ! soloed ? 0.0f : juce::Decibels::decibelsToGain (sp.trimDb));
                s.delay.push_back (juce::jlimit (0, maxDelaySamples - 1, (int) std::llround (sp.delayMs * 0.001 * rate)));
            }
            std::vector<std::vector<float>> lines (layout.speakers.size(), std::vector<float> ((size_t) maxDelaySamples, 0.0f));
            const juce::SpinLock::ScopedLockType sl (lock);
            settings = std::move (s);
            if (delayLines.size() != lines.size()) { delayLines = std::move (lines); writePos.assign (delayLines.size(), 0); }
        }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0) return;
            const juce::SpinLock::ScopedTryLockType sl (lock);
            if (! sl.isLocked()) return;
            auto& buf = *rc.destBuffer;
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            const int chans = std::min (buf.getNumChannels(), (int) settings.gain.size());
            for (int c = 0; c < chans; ++c)
            {
                float* d = buf.getWritePointer (c, start);
                const int delay = settings.delay[(size_t) c];
                if (delay > 0 && (size_t) c < delayLines.size())
                {
                    auto& line = delayLines[(size_t) c];
                    int w = writePos[(size_t) c];
                    for (int i = 0; i < num; ++i)
                    {
                        line[(size_t) w] = d[i];
                        int r = w - delay; if (r < 0) r += maxDelaySamples;
                        d[i] = line[(size_t) r];
                        if (++w >= maxDelaySamples) w = 0;
                    }
                    writePos[(size_t) c] = w;
                }
                const float g = settings.gain[(size_t) c];
                if (g != 1.0f) juce::FloatVectorOperations::multiply (d, g, num);
            }
        }

    private:
        struct Settings { std::vector<float> gain; std::vector<int> delay; };
        juce::SpinLock lock;
        Settings settings;
        std::vector<std::vector<float>> delayLines;
        std::vector<int> writePos;
        double rate = 48000.0;
    };

}

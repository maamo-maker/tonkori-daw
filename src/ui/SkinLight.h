#pragma once
// The skin reports the sound (after Toyo Ito's Tower of Winds, 1986): a 3 px light along the top
// edge of the window that follows the master level slowly (about a 3-second time constant), warm
// ink below the -18 dBFS reference and ochre above it, and keeps a vermilion mark at the place in
// the song where the master went over. Weather, not animation: it never pulses with the beat.

#include "Theme.h"

namespace tonkori::ui
{
    class SkinLight : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        std::function<tracktion::EditPlaybackContext*()> context;
        std::function<double()> position, length;

        SkinLight()
        {
            setTooltip ("The master level, as light. Vermilion marks: where the master went over. Click to clear them.");
            startTimerHz (15);
        }

        ~SkinLight() override { detach(); }

        /** Lets go of the playback context (call before the session goes). */
        void detach()
        {
            if (attached != nullptr && context && context() == attached) attached->masterLevels.removeClient (client);
            attached = nullptr;
        }

        /** Stops listening for good (the window is closing). */
        void shutdown() { stopTimer(); detach(); }

        float smoothedDb() const { return smoothed; }
        int numOvers() const { return (int) overs.size(); }
        void clearOvers() { overs.clear(); repaint(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            const bool above = smoothed > -18.0f;
            const float a = above ? juce::jmap (juce::jlimit (-18.0f, 0.0f, smoothed), -18.0f, 0.0f, 0.55f, 0.9f)
                                  : juce::jmap (juce::jlimit (-60.0f, -18.0f, smoothed), -60.0f, -18.0f, 0.0f, 0.55f);
            g.setColour ((above ? colours::meterRef : colours::text).withAlpha (a));
            g.fillRect (r.reduced (r.getWidth() * 0.025f, 0.0f));
            g.setColour (colours::meterHot);
            for (auto f : overs) g.fillRect ((float) (f * r.getWidth()) - 9.0f, 0.0f, 18.0f, r.getHeight());
        }

        void mouseUp (const juce::MouseEvent&) override { clearOvers(); }

    private:
        tracktion::LevelMeasurer::Client client;
        tracktion::EditPlaybackContext* attached = nullptr;
        float smoothed = -100.0f, lastPainted = -100.0f;
        int ticks = 0;
        std::vector<double> overs;

        void timerCallback() override
        {
            auto* ctx = context ? context() : nullptr;
            // A playback context can be rebuilt at the same address (device or rate changes), so the
            // registration is renewed once a second on whatever context is current.
            if (ctx != attached || (ctx != nullptr && ++ticks % 15 == 0))
            {
                if (ctx != nullptr) { ctx->masterLevels.removeClient (client); ctx->masterLevels.addClient (client); }
                attached = ctx;                                         // a previous, different context is gone
            }
            if (attached == nullptr) return;
            const float db = juce::jmax (client.getAndClearAudioLevel (0).dB, client.getAndClearAudioLevel (1).dB);
            const float k = 1.0f - std::exp (-1.0f / (15.0f * 3.0f));    // 3 s at 15 Hz
            smoothed = smoothed < -99.0f ? juce::jmax (-100.0f, db) : smoothed + (juce::jmax (-100.0f, db) - smoothed) * k;
            if (db > -0.3f && position && length)
            {
                const double f = juce::jlimit (0.0, 1.0, position() / juce::jmax (1.0, length()));
                bool near = false;
                for (auto o : overs) near = near || std::abs (o - f) < 0.006;
                if (! near) { overs.push_back (f); repaint(); }
            }
            if (std::abs (smoothed - lastPainted) > 0.25f) { lastPainted = smoothed; repaint(); }
        }
    };
}

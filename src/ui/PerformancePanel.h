#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Material.h"
#include "../engine/PerfWatch.h"
#include "../engine/Power.h"

/*  Window > Performance (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.1): where the time goes, live.

    - Audio: the last 10 s of blocks against their deadline, a column a poll (30 a second): the worst block of the
      column (faint), its mean (ink), and the deadline drawn across. Late blocks are counted from when play started.
    - Drawing: the last 600 refreshes of the display as the message thread delivered them; one more than half a frame
      late is a stall.
    - The tracks that take most of the deadline, and the app's memory since play started.

    It measures only while it is open. Its own drawing is kept to 30 frames a second. */

namespace tonkori::ui
{
    class PerformancePanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host { std::function<te::Edit*()> edit; };

        PerformancePanel (te::Engine& e, Host h) : engine (e), host (std::move (h))
        {
            setComponentID ("performance.panel");
            reset.setComponentID ("performance.reset");
            reset.setButtonText ("Reset");
            reset.setTooltip ("Clears the charts and the counts and starts measuring again");
            reset.onClick = [this] { clear(); };
            addAndMakeVisible (reset);
            setSize (640, 560);
            clear();
            startTimerHz (30);
        }

        // what the robots and the self-test read
        const perf::AudioHistory& audio() const { return history; }
        const perf::FrameWatch& frames() const { return watch; }
        int lateSincePlay() const { return late; }

        void clear()
        {
            history.reset();
            watch.reset();
            engine.getDeviceManager().restCPUStatistics();
            xrunBase = xruns();
            late = 0;
            memoryBase = perf::memoryBytes();
            repaint();
        }

        void resized() override
        {
            reset.setBounds (getWidth() - 16 - 72, 10, 72, 24);
        }

        void paint (juce::Graphics& g) override
        {
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            const float px = 1.0f / juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());     // one pixel of the display
            auto r = getLocalBounds().reduced (16, 12);

            g.setColour (colours::text);
            g.setFont (fontMedium (15.0f));
            g.drawText ("Performance", r.removeFromTop (24), juce::Justification::centredLeft);
            g.setFont (font (12.5f));
            g.setColour (colours::textDim);
            g.drawText (deviceLine(), r.removeFromTop (18), juce::Justification::centredLeft);
            r.removeFromTop (10);

            // audio
            heading (g, r.removeFromTop (20), "Audio", "the last 10 s, each block against its deadline");
            auto chart = r.removeFromTop (120).toFloat();
            drawAudio (g, chart, px);
            r.removeFromTop (4);
            figures (g, r.removeFromTop (18), "mean " + pct (history.meanLoad()) + "     worst " + pct (history.worstLoad())
                                                  + "     late since play " + juce::String (late), history.worstLoad() > 1.0 || late > 0);
            r.removeFromTop (12);

            // drawing
            heading (g, r.removeFromTop (20), "Drawing", "the last 600 refreshes of the display, as they arrived");
            chart = r.removeFromTop (80).toFloat();
            drawFrames (g, chart, px);
            r.removeFromTop (4);
            figures (g, r.removeFromTop (18), juce::String (juce::roundToInt (watch.nominalHz())) + " a second     "
                                                  + juce::String (watch.onTimeShare() * 100.0, 1) + " % on time     worst stall "
                                                  + juce::String (juce::roundToInt (watch.worstStallMs())) + " ms", watch.worstStallMs() > 100.0);
            r.removeFromTop (12);

            // the heaviest tracks
            heading (g, r.removeFromTop (20), "Heaviest tracks", "their plug-ins' share of the deadline");
            const auto heavy = heaviest (5);
            for (auto& [name, share] : heavy)
            {
                auto row = r.removeFromTop (17);
                g.setFont (font (12.0f));
                g.setColour (colours::text);
                g.drawText (name, row.removeFromLeft (200), juce::Justification::centredLeft, true);
                g.setFont (mono (11.5f));
                g.drawText (pct (share), row.removeFromRight (64), juce::Justification::centredRight);
                auto bar = row.reduced (8, 6).toFloat();
                g.setColour (colours::line);
                g.fillRect (bar);
                g.setColour (share > 0.5 ? colours::warn : colours::text);
                g.fillRect (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, share)));
            }
            if (heavy.empty())
            {
                g.setFont (font (12.0f));
                g.setColour (colours::textFaint);
                g.drawText ("No plug-ins on the tracks.", r.removeFromTop (17), juce::Justification::centredLeft);
            }
            r.removeFromTop (12);

            // memory
            const double mb = (double) perf::memoryBytes() / 1048576.0, grew = ((double) perf::memoryBytes() - (double) memoryBase) / 1048576.0;
            figures (g, r.removeFromTop (18), "memory " + juce::String (juce::roundToInt (mb)) + " MB     "
                                                  + (grew >= 0 ? "+" : "") + juce::String (grew, 1) + " MB since measuring started", false);
        }

    private:
        te::Engine& engine;
        Host host;
        juce::TextButton reset;
        perf::AudioHistory history { 300 };
        perf::FrameWatch watch { 60.0, 600 };
        juce::VBlankAttachment vblank { this, [this] { onRefresh(); } };
        int xrunBase = 0, late = 0, frameTick = 0;
        bool wasPlaying = false;
        size_t memoryBase = 0;

        juce::AudioIODevice* device() const { return engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }
        int xruns() const { auto* d = device(); return d != nullptr ? juce::jmax (0, d->getXRunCount()) : 0; }

        double deadlineSeconds() const
        {
            auto* d = device();
            if (d == nullptr || d->getCurrentSampleRate() <= 0.0) return 0.0;
            return d->getCurrentBufferSizeSamples() / d->getCurrentSampleRate();
        }

        juce::String deviceLine() const
        {
            auto* d = device();
            if (d == nullptr) return "No audio device is running.";
            return d->getName() + ": " + juce::String (d->getCurrentBufferSizeSamples()) + " samples at " + juce::String (d->getCurrentSampleRate() / 1000.0, 1)
                   + " kHz, a block every " + juce::String (deadlineSeconds() * 1000.0, 2) + " ms";
        }

        void onRefresh()
        {
            watch.frame (juce::Time::getMillisecondCounterHiRes());
            if (++frameTick % 120 == 0)
                if (const double m = watch.medianIntervalMs(); m > 0.0) watch.setNominalHz (1000.0 / m);
        }

        void timerCallback() override
        {
            // the audio blocks since the last poll, as the engine timed them
            auto& dm = engine.getDeviceManager();
            const auto s = dm.getCPUStatistics();
            dm.restCPUStatistics();
            history.add ((juce::int64) s.numRuns, s.meanSeconds, s.maximumSeconds, deadlineSeconds());

            // late blocks: counted from when play starts
            const auto* e = host.edit ? host.edit() : nullptr;
            const bool playing = e != nullptr && e->getTransport().isPlaying();
            if (playing && ! wasPlaying) xrunBase = xruns();
            if (playing) late = juce::jmax (0, xruns() - xrunBase);
            wasPlaying = playing;
            repaint();
        }

        std::vector<std::pair<juce::String, double>> heaviest (int n) const
        {
            std::vector<std::pair<juce::String, double>> out;
            if (auto* e = host.edit ? host.edit() : nullptr)
                for (auto* t : te::getAudioTracks (*e))
                    if (const double c = tonkori::power::cpuOf (*t); c > 0.0) out.push_back ({ t->getName(), c });
            std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.second > b.second; });
            if ((int) out.size() > n) out.resize ((size_t) n);
            return out;
        }

        static juce::String pct (double share) { return juce::String (juce::roundToInt (share * 100.0)) + " %"; }

        void heading (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& name, const juce::String& what) const
        {
            g.setColour (colours::text);
            g.setFont (fontMedium (13.0f));
            const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 10;
            g.drawText (name, r.removeFromLeft (w), juce::Justification::centredLeft);
            g.setColour (colours::textFaint);
            g.setFont (font (11.5f));
            g.drawText (what, r, juce::Justification::centredLeft, true);
        }

        void figures (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool warn) const
        {
            g.setColour (warn ? colours::warn : colours::textDim);
            g.setFont (mono (12.0f));
            g.drawText (text, r, juce::Justification::centredLeft, true);
        }

        /** Hairlines across a chart at the given loads, labelled at the right. */
        void guide (juce::Graphics& g, juce::Rectangle<float> c, float y, float px, juce::Colour colour, const juce::String& label) const
        {
            g.setColour (colour);
            g.fillRect (c.getX(), y - px * 0.5f, c.getWidth(), px);
            g.setFont (mono (10.5f));
            g.drawText (label, juce::Rectangle<float> (c.getRight() - 90.0f, y - 13.0f, 86.0f, 12.0f), juce::Justification::centredRight);
        }

        void drawAudio (juce::Graphics& g, juce::Rectangle<float> c, float px) const
        {
            g.setColour (colours::lane);
            g.fillRect (c);
            const float top = 1.5f;                                                      // the chart shows up to 150 % of the deadline
            auto yOf = [&c, top] (double load) { return c.getBottom() - c.getHeight() * (float) juce::jlimit (0.0, 1.0, load / top); };
            const auto& cols = history.columns();
            const float w = c.getWidth() / 300.0f;
            float x = c.getRight() - w * (float) cols.size();
            for (auto& col : cols)
            {
                const float yw = yOf (col.worstLoad), ym = yOf (col.meanLoad);
                g.setColour ((col.worstLoad > 1.0 ? colours::record : colours::textFaint).withAlpha (0.55f));
                g.fillRect (x, yw, juce::jmax (px, w), c.getBottom() - yw);
                g.setColour (colours::text);
                g.fillRect (x, ym, juce::jmax (px, w), c.getBottom() - ym);
                x += w;
            }
            guide (g, c, yOf (0.5), px, colours::line, "50 %");
            guide (g, c, yOf (1.0), px, colours::warn, "deadline");
        }

        void drawFrames (juce::Graphics& g, juce::Rectangle<float> c, float px) const
        {
            g.setColour (colours::lane);
            g.fillRect (c);
            const double frameMs = 1000.0 / watch.nominalHz(), topMs = frameMs * 4.0;  // up to four frames
            auto yOf = [&c, topMs] (double ms) { return c.getBottom() - c.getHeight() * (float) juce::jlimit (0.0, 1.0, ms / topMs); };
            const auto& gaps = watch.intervals();
            const float w = c.getWidth() / 600.0f;
            float x = c.getRight() - w * (float) gaps.size();
            for (auto ms : gaps)
            {
                const float y = yOf (ms);
                g.setColour (ms > frameMs * 1.5 ? colours::warn : colours::textDim);
                g.fillRect (x, y, juce::jmax (px, w), juce::jmax (px, c.getBottom() - y));
                x += w;
            }
            guide (g, c, yOf (frameMs), px, colours::line, "1 frame");
            guide (g, c, yOf (frameMs * 1.5), px, colours::warn, "late");
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PerformancePanel)
    };
}

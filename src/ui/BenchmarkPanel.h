#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Material.h"
#include "../engine/Benchmark.h"
#include "../engine/PerfWatch.h"

/*  Help > Benchmark (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.2). One click: the 128-track stress
    session is made in a folder of its own, opened again, 30 s of it rendered, then played for 20 s through the sound
    card with its master at -100 dB (silent), the audio blocks and the display's refreshes measured as Window >
    Performance does. The open session is stopped first and is never touched. The result is a paragraph to paste;
    this Mac's earlier runs are listed under it. */

namespace tonkori::ui
{
    class BenchmarkPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<void()> stopOpenSession;
            // Tonkori LLM answering beside the session, for the second time through: whether it can, start, how it goes, stop
            std::function<bool()> llmThere;
            std::function<void()> llmStart, llmStop;
            struct Llm { int pieces = 0; juce::String who, problem; };
            std::function<Llm()> llmNow;
        };

        BenchmarkPanel (te::Engine& e, Host h) : engine (e), host (std::move (h))
        {
            setComponentID ("benchmark.panel");
            run.setComponentID ("benchmark.run");
            run.setButtonText ("Run");
            run.setTooltip ("Makes the 128-track stress session, renders 30 s of it, then plays it silently for 20 s. About a minute.");
            run.onClick = [this] { if (running()) finish (false); else start(); };
            addAndMakeVisible (run);
            text.setMultiLine (true);
            text.setReadOnly (true);
            text.setScrollbarsShown (true);
            text.setFont (mono (12.0f));
            text.setColour (juce::TextEditor::backgroundColourId, colours::lane);
            text.setColour (juce::TextEditor::textColourId, colours::text);
            text.setColour (juce::TextEditor::outlineColourId, colours::line);
            addAndMakeVisible (text);
            showHistory();
            setSize (680, 420);
            startTimerHz (30);
        }

        ~BenchmarkPanel() override { finish (false); }

        /** The offline part: bench::runOffline, unless a test puts its own here. */
        std::function<bench::Result (std::unique_ptr<te::Edit>*)> offline;

        bool running() const { return stage != Stage::idle; }
        const juce::String& lastParagraph() const { return last; }

        /** Shorter runs (the robot): this many minutes of session, seconds rendered and seconds played. */
        void startWith (double minutes, double renderSeconds, double playSeconds)
        {
            spec.minutes = minutes;
            spec.clipSeconds = juce::jmin (spec.clipSeconds, minutes * 60.0);
            renderLength = renderSeconds;
            playLength = playSeconds;
            start();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 12);
            auto top = r.removeFromTop (30);
            run.setBounds (top.removeFromRight (90).reduced (0, 2));
            r.removeFromTop (34);
            text.setBounds (r);
        }

        void paint (juce::Graphics& g) override
        {
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            auto r = getLocalBounds().reduced (16, 12);
            auto top = r.removeFromTop (30);
            g.setColour (colours::text);
            g.setFont (fontMedium (15.0f));
            g.drawText ("Benchmark", top, juce::Justification::centredLeft);
            r.removeFromTop (4);
            g.setFont (font (12.5f));
            g.setColour (running() ? colours::warn : colours::textDim);
            g.drawText (status, r.removeFromTop (22), juce::Justification::centredLeft, true);
        }

    private:
        enum class Stage { idle, make, offline, play, loadLlm, playLlm };

        te::Engine& engine;
        Host host;
        juce::TextButton run;
        juce::TextEditor text;
        tonkori::stress::Spec spec;
        double renderLength = 30.0, playLength = 20.0;
        Stage stage = Stage::idle;
        juce::String status { "Makes the 128-track stress session, renders 30 s of it, then plays it silently for 20 s." }, last;
        juce::File folder;
        std::unique_ptr<te::Edit> playing;
        bench::Result result;
        perf::AudioHistory audio { 100000 };
        perf::FrameWatch frames { 60.0, 100000 };
        juce::VBlankAttachment vblank { this, [this] { if (stage == Stage::play && measuring) frames.frame (juce::Time::getMillisecondCounterHiRes()); } };
        double startedAt = 0, measuringFrom = 0;
        bool measuring = false;
        int xrunsAtStart = 0, ticks = 0;

        juce::AudioIODevice* device() const { return engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }

        void say (const juce::String& s) { status = s; repaint(); }

        void showHistory()
        {
            const auto runs = bench::history (bench::historyFile());
            if (runs.isEmpty()) { text.setText ("No runs yet on this Mac.", false); return; }
            juce::String t = "Latest run:\n\n" + runs[0];
            if (runs.size() > 1)
            {
                t << "\n\nEarlier runs on this Mac:";
                for (int i = 1; i < runs.size(); ++i) t << "\n\n" << runs[i];
            }
            text.setText (t, false);
        }

        void start()
        {
            if (running()) return;
            if (host.stopOpenSession) host.stopOpenSession();
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tonkori Benchmark");
            stage = Stage::make;
            ticks = 0;
            run.setButtonText ("Stop");
            say ("Making the 128-track stress session and rendering " + juce::String (juce::roundToInt (renderLength)) + " s of it...");
        }

        void timerCallback() override
        {
            if (stage == Stage::make)
            {
                if (++ticks < 3) return;                                  // let the window say what it is doing first
                // the offline part runs here, on the message thread, and the renderer lets the message loop run while it
                // works: this timer must not start it again inside itself (it did, and each run made another session)
                stage = Stage::offline;
                run.setEnabled (false);
                result = offline ? offline (&playing)
                                 : bench::runOffline (engine, folder, spec, renderLength, &playing);        // the session it opened is the one played
                run.setEnabled (true);
                if (stage != Stage::offline) return;                      // stopped meanwhile (the window closed)
                auto* d = device();
                result.device = d != nullptr ? d->getName() + ": " + juce::String (d->getCurrentBufferSizeSamples()) + " samples at "
                                                   + juce::String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz" : juce::String();
                if (d == nullptr || result.channels == 0 || playing == nullptr) { finish (true); return; }
                if (auto mv = playing->getMasterVolumePlugin()) mv->setVolumeDb (-100.0f);            // silent: the work is the same
                auto& t = playing->getTransport();
                t.ensureContextAllocated();
                t.setPosition (te::TimePosition());
                t.play (false);
                stage = Stage::play;
                startedAt = juce::Time::getMillisecondCounterHiRes();
                measuring = false;
                say ("Playing it silently for " + juce::String (juce::roundToInt (playLength)) + " s...");
                return;
            }
            if (stage == Stage::loadLlm)
            {
                // loaded with the session stopped, as the session comes first; it plays again once words are coming
                const auto l = host.llmNow();
                const bool given = juce::Time::getMillisecondCounterHiRes() - startedAt > 300000.0;
                if (l.problem.isNotEmpty() || given) { result.llmNote = given ? juce::String ("it was not ready in five minutes.") : l.problem; finish (true); return; }
                if (l.pieces < 3) return;
                result.llm = l.who;
                auto& t = playing->getTransport();
                t.setPosition (te::TimePosition());
                t.play (false);
                stage = Stage::playLlm;
                startedAt = juce::Time::getMillisecondCounterHiRes();
                measuring = false;
                say ("Playing it again with " + l.who + " answering beside it, " + juce::String (juce::roundToInt (playLength)) + " s...");
                return;
            }
            if (stage != Stage::play && stage != Stage::playLlm) return;
            const double now = juce::Time::getMillisecondCounterHiRes();
            auto& dm = engine.getDeviceManager();
            if (! measuring)
            {
                if (now - startedAt < 2000.0) return;                     // two seconds to settle (the graph built), then the counts start
                measuring = true;
                measuringFrom = now;
                dm.restCPUStatistics();
                audio.reset();
                frames.reset();
                xrunsAtStart = device() != nullptr ? device()->getXRunCount() : 0;
                return;
            }
            auto* d = device();
            const double deadline = d != nullptr && d->getCurrentSampleRate() > 0.0 ? d->getCurrentBufferSizeSamples() / d->getCurrentSampleRate() : 0.0;
            const auto s = dm.getCPUStatistics();
            dm.restCPUStatistics();
            audio.add ((juce::int64) s.numRuns, s.meanSeconds, s.maximumSeconds, deadline);
            if (frames.frames() == 120)
                if (const double m = frames.medianIntervalMs(); m > 0.0) frames.setNominalHz (1000.0 / m);
            if (now - measuringFrom >= playLength * 1000.0 && stage == Stage::playLlm)
            {
                result.llmMeanLoad = audio.meanLoad();
                result.llmWorstLoad = audio.worstLoad();
                result.llmWindows = (int) audio.columns().size();
                for (auto& c : audio.columns()) if (c.worstLoad > 1.0) ++result.llmWindowsOver;
                result.llmLate = juce::jmax (0, (d != nullptr ? d->getXRunCount() : 0) - xrunsAtStart);
                finish (true);
            }
            else if (now - measuringFrom >= playLength * 1000.0)
            {
                result.played = true;
                result.playedSeconds = (now - measuringFrom) / 1000.0;
                result.meanLoad = audio.meanLoad();
                result.worstLoad = audio.worstLoad();
                result.deadlineMs = deadline * 1000.0;
                result.windows = (int) audio.columns().size();
                for (auto& c : audio.columns()) if (c.worstLoad > 1.0) ++result.windowsOver;
                result.late = juce::jmax (0, (d != nullptr ? d->getXRunCount() : 0) - xrunsAtStart);
                result.refreshesHz = frames.nominalHz();
                result.onTime = frames.onTimeShare();
                result.worstStallMs = frames.worstStallMs();
                if (host.llmThere && host.llmThere())
                {
                    playing->getTransport().stop (false, false);
                    stage = Stage::loadLlm;
                    startedAt = juce::Time::getMillisecondCounterHiRes();
                    say ("Loading Tonkori LLM, to play it once more with it answering...");
                    host.llmStart();
                    return;
                }
                finish (true);
            }
        }

        /** Stops the run; with `report`, writes its paragraph and keeps it. */
        void finish (bool report)
        {
            if ((stage == Stage::loadLlm || stage == Stage::playLlm) && host.llmStop) host.llmStop();
            if (playing != nullptr)
            {
                playing->getTransport().stop (false, false);
                playing->getTransport().freePlaybackContext();
                playing = nullptr;
            }
            const bool wasRunning = running();
            stage = Stage::idle;
            measuring = false;
            if (folder != juce::File()) folder.deleteRecursively();
            run.setButtonText ("Run");
            if (report && wasRunning)
            {
                if (result.channels == 0) { say ("Not run: the stress session couldn't be made in " + folder.getFullPathName() + "."); return; }
                last = bench::paragraph (result);
                bench::remember (bench::historyFile(), last);
                say ("Done. Select the text to copy it.");
                showHistory();
                return;
            }
            if (wasRunning) say ("Stopped.");
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BenchmarkPanel)
    };
}

#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../EngineProfile.h"
#include "../immersive/LoadTest.h"

/*  Help > Tonkori Immersive Load Test (Build 53, lane B). docs/DESIGN-IMMERSIVE.md: "The CPU use of 128 objects to
    7.1.4 and to binaural, measured on the Mac Studio at 64 samples, goes in Build 53's and 54's release notes", and the
    soak, 30 minutes on demand.

    The window builds a scene of moving objects (src/immersive/LoadTest.h) in a session of its own, in a temporary
    folder, and plays it through this Mac's sound card beside the open session, silently. It reads the engine's own
    timing of every sound-card block (as the status bar's CPU does), the sound card's count of overloads (dropouts),
    the blocks that reached the speaker bus silent, and the app's memory every 10 seconds. The results stay in the
    window, one paragraph a run, to copy into the release notes. Nothing leaves the Mac. */

namespace tonkori::ui
{
    class ImmersiveLoadTest : public juce::Component, private juce::Timer
    {
    public:
        /** `stopSession` stops the open session's transport before a run; `version` heads each result. */
        ImmersiveLoadTest (te::Engine& e, std::function<void()> stopSession, juce::String version)
            : engine (e), stopOpenSession (std::move (stopSession)), buildVersion (std::move (version))
        {
            for (auto* l : { &title, &deviceLine, &note })
            {
                addAndMakeVisible (*l);
                l->setColour (juce::Label::textColourId, colours::text);
            }
            title.setText ("Plays a scene of moving objects through this Mac's sound card, silently, and measures it.", juce::dontSendNotification);
            note.setColour (juce::Label::textColourId, colours::textDim);
            note.setText ("For the cleanest figures, open a new, empty session first (File > New Session). Set the buffer in Tonkori > Settings.",
                          juce::dontSendNotification);

            int id = 1;
            for (int n : { 16, 32, 64, 96, 128, 192, 256 }) objects.addItem (juce::String (n) + " objects", id++);
            objects.setSelectedId (5, juce::dontSendNotification);                     // 128
            sizes.addItem ("Points only", 1);
            sizes.addItem ("Every fourth with a size", 2);
            sizes.addItem ("Every object with a size", 3);
            sizes.setSelectedId (2, juce::dontSendNotification);
            id = 1;
            for (auto o : { "5.1", "7.1.4", "9.1.6", "22.2" }) output.addItem (juce::String (o), id++);
            if (immersive::loadtest::haveBinaural) output.addItem ("Binaural (7.1.4 through the HRTFs)", 99);
            output.setSelectedId (2, juce::dontSendNotification);                      // 7.1.4
            length.addItem ("1 minute", 1);
            length.addItem ("5 minutes", 5);
            length.addItem ("30 minutes (the soak)", 30);
            length.setSelectedId (1, juce::dontSendNotification);
            for (auto* c : { &objects, &sizes, &output, &length })
            {
                addAndMakeVisible (*c);
                c->onChange = [this] { refreshText(); };
            }

            addAndMakeVisible (run);
            addAndMakeVisible (copy);
            run.onClick = [this] { if (running()) finish (true); else start(); };
            copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (results.getText()); };

            addAndMakeVisible (results);
            results.setMultiLine (true);
            results.setReadOnly (true);
            results.setScrollbarsShown (true);
            results.setColour (juce::TextEditor::backgroundColourId, colours::lane);
            results.setColour (juce::TextEditor::textColourId, colours::text);
            results.setText ("Results appear here, one paragraph a run.", false);
            fresh = true;

            refreshText();
            setSize (640, 420);
            startTimerHz (4);
        }

        ~ImmersiveLoadTest() override { finish (false); }

        /** The scene the controls describe. */
        immersive::loadtest::Scene scene() const
        {
            immersive::loadtest::Scene s;
            s.objects = objects.getText().getIntValue();
            s.sizedEvery = sizes.getSelectedId() == 1 ? 0 : (sizes.getSelectedId() == 3 ? 1 : 4);
            s.binaural = output.getSelectedId() == 99;
            s.output = s.binaural ? juce::String ("7.1.4") : output.getText();
            return s;
        }
        double seconds() const { return length.getSelectedId() * 60.0; }
        juce::String describeChoice() const { return immersive::loadtest::describe (scene()); }
        juce::String resultsText() const { return results.getText(); }
        juce::String deviceText() const { return deviceLine.getText(); }
        bool running() const { return testEdit != nullptr; }

        /** The robot's way in: a run of the given scene and length. */
        void startWith (int numObjects, int sizesId, double runSeconds)
        {
            objects.setText (juce::String (numObjects) + " objects", juce::dontSendNotification);
            sizes.setSelectedId (sizesId, juce::dontSendNotification);
            overrideSeconds = runSeconds;
            start();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            title.setBounds (r.removeFromTop (22));
            deviceLine.setBounds (r.removeFromTop (22));
            r.removeFromTop (6);
            auto row = r.removeFromTop (26);
            objects.setBounds (row.removeFromLeft (120)); row.removeFromLeft (6);
            sizes.setBounds (row.removeFromLeft (200)); row.removeFromLeft (6);
            output.setBounds (row.removeFromLeft (150)); row.removeFromLeft (6);
            length.setBounds (row);
            r.removeFromTop (6);
            row = r.removeFromTop (26);
            run.setBounds (row.removeFromLeft (110)); row.removeFromLeft (6);
            copy.setBounds (row.removeFromLeft (120));
            note.setBounds (r.removeFromBottom (36));
            r.removeFromTop (6);
            results.setBounds (r);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

    private:
        te::Engine& engine;
        std::function<void()> stopOpenSession;
        juce::String buildVersion;
        juce::Label title, deviceLine, note;
        juce::ComboBox objects, sizes, output, length;
        juce::TextButton run { "Run" }, copy { "Copy Results" };
        juce::TextEditor results;
        bool fresh = false;
        double overrideSeconds = 0;

        // a run
        std::unique_ptr<te::Edit> testEdit;
        juce::File folder;
        immersive::loadtest::ProbePlugin* probe = nullptr;
        immersive::loadtest::Scene playing;
        double runSeconds = 0, startedAt = 0, measuringFrom = 0, nextMemory = 0;
        bool measuring = false;
        int xrunsAtStart = 0;
        immersive::loadtest::ProbePlugin::Counters atStart;
        std::vector<double> memory;
        juce::String deviceAtStart;

        juce::AudioIODevice* device() const { return engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }

        static juce::String describeDevice (juce::AudioIODevice* d)
        {
            if (d == nullptr) return "No sound card is open: choose one in Tonkori > Settings.";
            return d->getName() + ", " + juce::String (d->getCurrentBufferSizeSamples()) + " samples at " + juce::String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz";
        }

        void refreshText()
        {
            auto* d = device();
            juce::String line = "Sound card: " + describeDevice (d);
            if (d != nullptr && d->getCurrentBufferSizeSamples() != 64) line << "  (the design's figure is at 64 samples)";
            deviceLine.setText (line, juce::dontSendNotification);
            deviceLine.setColour (juce::Label::textColourId, d == nullptr || d->getCurrentBufferSizeSamples() != 64 ? colours::warn : colours::text);
            run.setButtonText (running() ? "Stop" : "Run");
            for (auto* c : { &objects, &sizes, &output, &length }) c->setEnabled (! running());
        }

        void say (const juce::String& paragraph)
        {
            if (fresh) { results.clear(); fresh = false; }
            results.moveCaretToEnd();
            results.insertTextAtCaret ((results.isEmpty() ? juce::String() : juce::String ("\n\n")) + paragraph);
        }

        void start()
        {
            if (running()) return;
            auto* d = device();
            if (d == nullptr) { say ("Not run: no sound card is open. Choose one in Tonkori > Settings, then Run again."); return; }
            if (stopOpenSession) stopOpenSession();

            playing = scene();
            runSeconds = overrideSeconds > 0 ? overrideSeconds : seconds();
            overrideSeconds = 0;
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tonkori Immersive Load Test");
            folder.deleteRecursively();
            folder.createDirectory();
            const auto tones = folder.getChildFile ("tones.wav");
            if (! immersive::loadtest::writeTones (tones, playing.seconds + 1.0, d->getCurrentSampleRate()))
            {
                say ("Not run: the objects' tones could not be written to " + folder.getFullPathName() + ".");
                return;
            }
            testEdit = te::createEmptyEdit (engine, folder.getChildFile ("Load Test.tracktionedit"));
            tonkori::EngineProfile::applyToEdit (*testEdit);
            testEdit->clickTrackEnabled = false;
            te::EditFileOperations (*testEdit).save (true, true, false);
            probe = immersive::loadtest::build (*testEdit, playing, tones);
            if (probe == nullptr) { say ("Not run: the speaker bus could not be made."); finish (false); return; }
            auto& transport = testEdit->getTransport();
            transport.ensureContextAllocated();
            transport.setPosition (te::TimePosition());
            transport.play (false);
            startedAt = juce::Time::getMillisecondCounterHiRes();
            measuring = false;
            deviceAtStart = describeDevice (d);
            say ("Running: " + describeChoice (playing) + ", " + juce::String (runSeconds / 60.0, 1) + " minutes on " + deviceAtStart + "...");
            refreshText();
        }

        juce::String describeChoice (const immersive::loadtest::Scene& s) const { return immersive::loadtest::describe (s); }

        void timerCallback() override
        {
            if (! running()) { refreshText(); return; }
            const double now = juce::Time::getMillisecondCounterHiRes();
            auto& dm = engine.getDeviceManager();
            if (! measuring)
            {
                // two seconds to settle (the graph built, the objects' lanes copied), then the counters start
                if (now - startedAt < 2000.0) return;
                if (probe->counters().loudBlocks == 0 && now - startedAt < 15000.0) return;
                measuring = true;
                measuringFrom = now;
                nextMemory = now + 10000.0;
                dm.restCPUStatistics();
                xrunsAtStart = device() != nullptr ? device()->getXRunCount() : 0;
                atStart = probe->counters();
                memory = { (double) immersive::loadtest::memoryFootprint() };
                return;
            }
            if (now >= nextMemory) { memory.push_back ((double) immersive::loadtest::memoryFootprint()); nextMemory += 10000.0; }
            if (now - measuringFrom >= runSeconds * 1000.0) finish (true);
        }

        /** Stops the run; with `report`, writes its paragraph. */
        void finish (bool report)
        {
            if (testEdit == nullptr) return;
            auto& dm = engine.getDeviceManager();
            if (report && measuring && probe != nullptr)
            {
                const auto stats = dm.getCPUStatistics();
                const int xruns = (device() != nullptr ? device()->getXRunCount() : 0) - xrunsAtStart;
                const auto c = probe->counters();
                memory.push_back ((double) immersive::loadtest::memoryFootprint());
                const double minutes = (juce::Time::getMillisecondCounterHiRes() - measuringFrom) / 60000.0;
                auto* d = device();
                const double blockMs = d != nullptr ? 1000.0 * d->getCurrentBufferSizeSamples() / d->getCurrentSampleRate() : 0.0;
                const auto silent = c.silentBlocks - atStart.silentBlocks, bad = c.nonFinite - atStart.nonFinite;
                const double grew = memory.back() - memory.front();
                juce::String p;
                p << "Tonkori Immersive load test, " << buildVersion << ": " << describeChoice (playing) << ", " << juce::String (minutes, 1)
                  << " minutes on " << deviceAtStart << ".\n";
                if (blockMs > 0 && stats.numRuns > 0)
                    p << "CPU per block: mean " << juce::String (100.0 * stats.meanSeconds * 1000.0 / blockMs, 1) << "%, peak "
                      << juce::String (100.0 * stats.maximumSeconds * 1000.0 / blockMs, 1) << "% of the block's " << juce::String (blockMs, 3)
                      << " ms (the engine's own timing of " << juce::String ((juce::int64) stats.numRuns) << " blocks).\n";
                p << "Dropouts: " << (xruns == 0 && silent == 0 && bad == 0 ? juce::String ("none")
                                      : juce::String (xruns) + " overloads reported by the sound card, " + juce::String (silent) + " blocks silent at the speaker bus, "
                                        + juce::String (bad) + " samples not finite")
                  << ".\nMemory: " << juce::String (memory.front() / 1048576.0, 1) << " MB at the start, " << juce::String (memory.back() / 1048576.0, 1)
                  << " MB at the end (" << (grew >= 0 ? "+" : "") << juce::String (grew / 1048576.0, 2) << " MB).\n"
                  << (xruns == 0 && silent == 0 && bad == 0
                        ? "In real time: yes. The scene played without a dropout on this Mac at this buffer."
                        : "In real time: no. The scene did not play without dropouts on this Mac at this buffer (fewer objects, or a larger buffer).");
                say (p);
            }
            else if (report) say ("Stopped before the measurement began.");
            testEdit->getTransport().stop (false, false);
            testEdit->getTransport().freePlaybackContext();
            probe = nullptr;
            testEdit = nullptr;
            measuring = false;
            folder.deleteRecursively();
            refreshText();
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImmersiveLoadTest)
    };
}

#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../hw/TotalMixBridge.h"
#include "TotalMixPages.h"

/*  Window > RME TotalMix FX: the interface's mixer from inside the DAW.
      Connection     ports, and who answers (the interface and its serial number)
      Record path    what TotalMix does to the channels being recorded (Loopback, input EQ+D)
      Monitoring     armed tracks heard through TotalMix's hardware mixer, without latency
      Control room   Dim, Mono, Speaker B, Talkback, Main Out level
      This session   the TotalMix snapshot loaded with it
      Bit-exact      the loopback test through TotalMix and the driver, and the true round trip */

namespace tonkori::ui
{
    class InterfacePage : public juce::Component, private juce::Timer
    {
    public:
        InterfacePage (hw::TotalMixBridge& b, te::Engine& e, std::function<te::Edit*()> currentEdit)
            : bridge (b), engine (e), edit (std::move (currentEdit))
        {
            auto label = [this] (juce::Label& l, const juce::String& t, bool heading = false)
            {
                l.setText (t, juce::dontSendNotification);
                l.setFont (font (heading ? 13.0f : 12.5f, heading));
                l.setColour (juce::Label::textColourId, heading ? colours::text : colours::textDim);
                addAndMakeVisible (l);
            };
            label (hConnection, "TotalMix FX", true);
            label (hPath, "Record path", true);
            label (hMonitor, "Zero-latency monitoring", true);
            label (hRoom, "Control room", true);
            label (hSession, "This session", true);
            label (hBits, "Bit-exact check", true);
            label (hostL, "Host"); label (inL, "TotalMix in"); label (outL, "out");
            label (levelL, "Level"); label (mainL, "Main Out");
            label (snapL, "Load TotalMix snapshot when it opens");
            label (outputL, "Output");
            for (auto* l : { &status, &device, &routes, &bitsResult })
            {
                l->setFont (font (12.5f));
                l->setColour (juce::Label::textColourId, colours::text);
                l->setJustificationType (juce::Justification::topLeft);
                l->setMinimumHorizontalScale (1.0f);
                addAndMakeVisible (*l);
            }

            addAndMakeVisible (connect);
            connect.setButtonText ("Connect to TotalMix FX");
            connect.setComponentID ("totalmix.connect");
            connect.setToggleState (bridge.isOn(), juce::dontSendNotification);
            connect.onClick = [this] { bridge.setOn (connect.getToggleState()); refresh(); };

            const auto s = bridge.settings();
            for (auto* t : { &host, &inPort, &outPort })
            {
                t->setFont (mono (12.5f));
                t->setJustification (juce::Justification::centredLeft);
                addAndMakeVisible (*t);
                t->onReturnKey = [this] { applyPorts(); };
                t->onFocusLost = [this] { applyPorts(); };
            }
            host.setText (s.host, false);
            inPort.setText (juce::String (s.totalMixIn), false);
            outPort.setText (juce::String (s.totalMixOut), false);
            inPort.setInputRestrictions (5, "0123456789");
            outPort.setInputRestrictions (5, "0123456789");

            path.setMultiLine (true);
            path.setReadOnly (true);
            path.setFont (font (12.5f));
            path.setColour (juce::TextEditor::backgroundColourId, colours::bg);
            path.setColour (juce::TextEditor::outlineColourId, colours::line);
            addAndMakeVisible (path);

            addAndMakeVisible (monitor);
            monitor.setButtonText ("Hear armed tracks through TotalMix (no latency)");
            monitor.setComponentID ("totalmix.monitor");
            monitor.onClick = [this] { bridge.setMonitor (monitor.getToggleState()); };
            addAndMakeVisible (when);
            when.addItem ("Auto Input: when stopped or recording", 1);
            when.addItem ("Whenever armed", 2);
            when.onChange = [this] { bridge.setMonitorWhen (when.getSelectedId() == 2 ? 1 : 0); };
            addAndMakeVisible (mainOut);
            mainOut.setButtonText ("Main Out");
            mainOut.onClick = [this] { bridge.setMonitorMain (mainOut.getToggleState()); };
            for (int i = 0; i < 4; ++i)
            {
                auto& p = phones[(size_t) i];
                p.setButtonText ("Phones " + juce::String (i + 1));
                p.onClick = [this, i] { bridge.setMonitorPhones (i, phones[(size_t) i].getToggleState()); };
                addAndMakeVisible (p);
            }
            addAndMakeVisible (silence);
            silence.setButtonText ("Silence the DAW's own monitoring of those inputs meanwhile");
            silence.onClick = [this] { bridge.setSilenceDaw (silence.getToggleState()); };
            addAndMakeVisible (level);
            level.setSliderStyle (juce::Slider::LinearHorizontal);
            level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
            level.setRange (-30.0, 6.0, 0.5);
            level.setTextValueSuffix (" dB");
            level.onValueChange = [this] { bridge.setMonitorLevel (level.getValue()); };

            auto roomButton = [this] (juce::TextButton& b, const juce::String& text, const juce::String& key)
            {
                b.setButtonText (text);
                b.setClickingTogglesState (true);
                b.setColour (juce::TextButton::buttonOnColourId, colours::accent.withAlpha (0.6f));
                b.onClick = [this, &b, key] { bridge.client.send ("/controlroom/" + key, b.getToggleState() ? 1.0 : 0.0); };
                addAndMakeVisible (b);
            };
            roomButton (dim, "Dim", "dim");
            dim.setComponentID ("totalmix.dim");
            roomButton (monoButton, "Mono", "mainmono");
            roomButton (speakerB, "Speaker B", "speakerb");
            roomButton (talkback, "Talkback", "talkback");
            addAndMakeVisible (mainLevel);
            mainLevel.setSliderStyle (juce::Slider::LinearHorizontal);
            mainLevel.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
            mainLevel.setRange (-65.0, 6.0, 0.1);
            mainLevel.setTextValueSuffix (" dB");
            mainLevel.onValueChange = [this]
            {
                const int mo = bridge.client.model().controlRoom ("mainout");
                if (mo >= 0 && ! settingFromModel)
                    bridge.client.send (rme::Model::channel ("output", mo) + "volume", mainLevel.getValue() <= -64.95 ? rme::FaderLaw::offDb : mainLevel.getValue());
            };

            addAndMakeVisible (snapshot);
            snapshot.addItem ("None", 1);
            for (int i = 1; i <= 8; ++i) snapshot.addItem ("Snapshot " + juce::String (i), i + 1);
            snapshot.onChange = [this] { bridge.setSessionSnapshot (snapshot.getSelectedId() - 1); };
            addAndMakeVisible (loadNow);
            loadNow.setButtonText ("Load now");
            loadNow.onClick = [this] { bridge.loadSnapshot (snapshot.getSelectedId() - 1); };

            addAndMakeVisible (output);
            addAndMakeVisible (verify);
            verify.setButtonText ("Verify Bit-Exact Path");
            verify.setComponentID ("totalmix.verify");
            verify.onClick = [this] { askToVerify(); };
            bitsResult.setText ("Sends a 24-bit test signal out of the DAW on the chosen output, through TotalMix (Loopback) and back in, "
                                "and compares every sample. Every TotalMix setting it touches is put back afterwards.", juce::dontSendNotification);
            bitsResult.setColour (juce::Label::textColourId, colours::textDim);

            refresh();
            startTimer (200);
        }

        ~InterfacePage() override { finishVerify (false); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::line);
            for (auto* h : { &hPath, &hMonitor, &hRoom, &hSession, &hBits })
                g.fillRect (12, h->getY() - 5, getWidth() - 24, 1);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 10);
            auto line = [&r] (int h) { auto x = r.removeFromTop (h); r.removeFromTop (4); return x; };
            auto heading = [&] (juce::Label& l) { r.removeFromTop (8); l.setBounds (line (20)); };

            hConnection.setBounds (line (20));
            auto row = line (24);
            connect.setBounds (row.removeFromLeft (190));
            hostL.setBounds (row.removeFromLeft (36)); host.setBounds (row.removeFromLeft (110)); row.removeFromLeft (8);
            inL.setBounds (row.removeFromLeft (76)); inPort.setBounds (row.removeFromLeft (56)); row.removeFromLeft (6);
            outL.setBounds (row.removeFromLeft (30)); outPort.setBounds (row.removeFromLeft (56));
            status.setBounds (line (34));
            device.setBounds (line (18));

            heading (hPath);
            path.setBounds (line (78));

            heading (hMonitor);
            row = line (24);
            monitor.setBounds (row.removeFromLeft (330)); when.setBounds (row.removeFromLeft (260));
            row = line (24);
            mainOut.setBounds (row.removeFromLeft (92));
            for (auto& p : phones) p.setBounds (row.removeFromLeft (92));
            row = line (24);
            levelL.setBounds (row.removeFromLeft (44)); level.setBounds (row.removeFromLeft (260));
            silence.setBounds (line (24));
            routes.setBounds (line (34));

            heading (hRoom);
            row = line (26);
            for (auto* b : { &dim, &monoButton, &speakerB, &talkback }) { b->setBounds (row.removeFromLeft (86)); row.removeFromLeft (6); }
            row.removeFromLeft (8);
            mainL.setBounds (row.removeFromLeft (64)); mainLevel.setBounds (row);

            heading (hSession);
            row = line (24);
            snapL.setBounds (row.removeFromLeft (250)); snapshot.setBounds (row.removeFromLeft (150)); row.removeFromLeft (8);
            loadNow.setBounds (row.removeFromLeft (90));

            heading (hBits);
            row = line (24);
            outputL.setBounds (row.removeFromLeft (50)); output.setBounds (row.removeFromLeft (230)); row.removeFromLeft (8);
            verify.setBounds (row.removeFromLeft (180));
            bitsResult.setBounds (r);
        }

    private:
        hw::TotalMixBridge& bridge;
        te::Engine& engine;
        std::function<te::Edit*()> edit;

        juce::Label hConnection, hPath, hMonitor, hRoom, hSession, hBits;
        juce::Label hostL, inL, outL, levelL, mainL, snapL, outputL;
        juce::Label status, device, routes, bitsResult;
        juce::ToggleButton connect, monitor, mainOut, silence;
        std::array<juce::ToggleButton, 4> phones;
        juce::TextEditor host, inPort, outPort, path;
        juce::ComboBox when, snapshot, output;
        tonkori::ui::FineSlider level, mainLevel;
        juce::TextButton dim, monoButton, speakerB, talkback, loadNow, verify;
        bool settingFromModel = false;
        juce::String outputsShown;

        // the bit-exact test in progress
        enum class Stage { idle, settling, running };
        Stage stage = Stage::idle;
        std::vector<rme::bitexact::Change> changes;
        std::unique_ptr<rme::bitexact::Run> run;
        juce::uint32 stageStart = 0;
        juce::String testedOutput;

        juce::AudioIODevice* audioDevice() { return engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }

        void applyPorts()
        {
            const auto s = bridge.settings();
            const auto h = host.getText().trim();
            const int in = inPort.getText().getIntValue(), out = outPort.getText().getIntValue();
            if (h != s.host || in != s.totalMixIn || out != s.totalMixOut)
                bridge.setSettings (h, in, out);
        }

        void timerCallback() override
        {
            stepVerify();
            refresh();
        }

        void refresh()
        {
            const auto& m = bridge.client.model();
            const bool on = bridge.isOn();
            connect.setToggleState (on, juce::dontSendNotification);
            auto st = on ? bridge.client.stateText() : juce::String ("Off. In TotalMix FX: Options > Settings > OSC, a Remote Controller: In Use, "
                                                                     "Port incoming 7004, outgoing 9004, address 127.0.0.1, Compatibility: Global OSC "
                                                                     "(Details: Send changes, Send status); and Options > Enable OSC Control. TotalMix FX 2.1 or later.");
            status.setText (st, juce::dontSendNotification);
            status.setColour (juce::Label::textColourId, bridge.client.isAnswering() ? colours::text : colours::textDim);

            if (auto* d = audioDevice())
                device.setText ("Audio device: " + d->getName() + ", " + juce::String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz, "
                                + juce::String (d->getCurrentBufferSizeSamples()) + " samples", juce::dontSendNotification);
            else
                device.setText ("No audio device open.", juce::dontSendNotification);

            // record path
            bool armed = false;
            const auto inputs = bridge.recordInputs (armed);
            juce::String p;
            if (! bridge.client.hasFullState())
                p = "Connect to see what TotalMix does to the channels you record.";
            else if (inputs.empty())
                p = "No track has an input assigned.";
            else
            {
                const auto found = rme::checkRecordPath (m, inputs);
                juce::StringArray names;
                for (int ch : inputs) names.addIfNotAlreadyThere (m.channelName ("input", m.pairLeft ("input", ch)));
                p << (armed ? "Armed inputs: " : "Inputs in use: ") << names.joinIntoString (", ") << "\n";
                if (found.empty())
                    p << "Clean: TotalMix passes them to the DAW untouched (no Loopback, no input EQ, Dynamics or Low Cut).";
                for (auto& f : found) p << (f.altersRecording ? "!  " : "?  ") << f.text << "\n";
            }
            if (path.getText() != p) path.setText (p, false);

            // monitoring
            monitor.setToggleState (bridge.monitorOn(), juce::dontSendNotification);
            when.setSelectedId (bridge.monitorWhen() == 1 ? 2 : 1, juce::dontSendNotification);
            const auto o = bridge.monitorOptions();
            mainOut.setToggleState (o.mainOut, juce::dontSendNotification);
            for (int i = 0; i < 4; ++i)
            {
                phones[(size_t) i].setToggleState (o.phones[(size_t) i], juce::dontSendNotification);
                const int x = m.controlRoom ("phones" + juce::String (i + 1));
                phones[(size_t) i].setEnabled (! bridge.client.hasFullState() || x >= 0);
                phones[(size_t) i].setTooltip (x >= 0 ? m.channelName ("output", x) : juce::String ("Not assigned in TotalMix"));
            }
            silence.setToggleState (bridge.silenceDaw(), juce::dontSendNotification);
            if (! level.isMouseButtonDown()) level.setValue (o.levelDb, juce::dontSendNotification);
            juce::StringArray rs;
            for (auto& r : bridge.monitorRoutes())
                rs.add (m.channelName ("input", r.input) + " > " + m.channelName ("output", r.output));
            routes.setText (rs.isEmpty() ? (bridge.monitorOn() ? juce::String ("Nothing armed to hear right now.") : juce::String())
                                         : "Hearing through TotalMix: " + rs.joinIntoString (", ") + " at " + juce::String (o.levelDb, 1) + " dB",
                            juce::dontSendNotification);

            // control room
            const bool live = bridge.client.isAnswering();
            dim.setToggleState (m.number ("/controlroom/dim", 0) > 0.5, juce::dontSendNotification);
            monoButton.setToggleState (m.number ("/controlroom/mainmono", 0) > 0.5, juce::dontSendNotification);
            speakerB.setToggleState (m.number ("/controlroom/speakerb", 0) > 0.5, juce::dontSendNotification);
            talkback.setToggleState (m.number ("/controlroom/talkback", 0) > 0.5, juce::dontSendNotification);
            const int mo = m.controlRoom ("mainout");
            for (auto* c : std::initializer_list<juce::Component*> { &dim, &monoButton, &speakerB, &talkback, &mainLevel, &loadNow })
                c->setEnabled (live);
            mainLevel.setEnabled (live && mo >= 0);
            if (mo >= 0 && ! mainLevel.isMouseButtonDown())
            {
                const auto base = rme::Model::channel ("output", mo);
                double db = m.has (base + "volume") ? m.number (base + "volume", 0)
                                                     : rme::FaderLaw::dbFromPosition (m.number (base + "faderlin", 0));
                const juce::ScopedValueSetter<bool> svs (settingFromModel, true);
                mainLevel.setValue (juce::jmax (-65.0, db), juce::dontSendNotification);
            }

            // session
            snapshot.setEnabled (edit && edit() != nullptr);
            snapshot.setSelectedId (bridge.sessionSnapshot() + 1, juce::dontSendNotification);

            refreshOutputs();
            verify.setEnabled (stage == Stage::idle);
        }

        /** The outputs, by TotalMix's names (pairs once); first time, an unused one is chosen. */
        void refreshOutputs()
        {
            const auto& m = bridge.client.model();
            auto* d = audioDevice();
            const int n = juce::jmax (m.numChannels ("output"), d != nullptr ? d->getOutputChannelNames().size() : 0);
            juce::String sig;
            for (int ch = 0; ch < n; ++ch) sig << m.channelName ("output", ch) << ";";
            if (sig == outputsShown) return;
            outputsShown = sig;
            const int was = output.getSelectedId();
            output.clear (juce::dontSendNotification);
            int unused = 0;
            for (int ch = 0; ch < n; ++ch)
            {
                if (m.pairLeft ("output", ch) != ch) continue;
                output.addItem (m.channelName ("output", ch), ch + 1);
                bool empty = m.has (rme::Model::channel ("output", ch) + "loopback");
                for (int s = 0; s < juce::jmax (m.numChannels ("input"), m.numChannels ("playback")) && empty; ++s)
                    empty = m.nodeDb ("in", s, ch) <= -64.9 && (s == ch || m.nodeDb ("pb", s, ch) <= -64.9);
                bool assigned = false;
                for (auto* k : { "mainout", "mainoutb", "phones1", "phones2", "phones3", "phones4" })
                    assigned = assigned || m.controlRoom (k) == ch;
                if (empty && ! assigned) unused = ch + 1;
            }
            if (was > 0 && output.indexOfItemId (was) >= 0) output.setSelectedId (was, juce::dontSendNotification);
            else if (unused > 0)                           output.setSelectedId (unused, juce::dontSendNotification);
            else if (output.getNumItems() > 0)             output.setSelectedItemIndex (output.getNumItems() - 1, juce::dontSendNotification);
        }

        //==============================================================================
        void say (const juce::String& t, juce::Colour c)
        {
            bitsResult.setText (t, juce::dontSendNotification);
            bitsResult.setColour (juce::Label::textColourId, c);
        }

        void askToVerify()
        {
            if (stage != Stage::idle) return;
            if (! bridge.client.isAnswering() || ! bridge.client.hasFullState())
                return say ("Connect to TotalMix FX first: the test sets Loopback and the output's levels over OSC, and puts them back.", colours::warn);
            const int ch = output.getSelectedId() - 1;
            if (ch < 0) return say ("Choose an output.", colours::warn);
            const auto name = bridge.client.model().channelName ("output", ch);
            juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Verify Bit-Exact Path",
                "For about two seconds, " + name + " plays a test signal, and its record channel carries the loopback instead of the input. "
                "Everything TotalMix changes for this is put back afterwards.\n\nRun the test on " + name + "?", "Run", "Cancel", this),
                [safe = juce::Component::SafePointer<InterfacePage> (this), ch] (int r)
                {
                    if (safe != nullptr && r == 1) safe->startVerify (ch);
                });
        }

        void startVerify (int ch)
        {
            auto* d = audioDevice();
            if (d == nullptr || ! d->isOpen()) return say ("No audio device is open.", colours::warn);
            const auto& m = bridge.client.model();
            const int L = m.pairLeft ("output", ch);
            const int outIdx = rme::bitexact::activeIndex (d->getActiveOutputChannels(), L);
            const int inIdx = rme::bitexact::activeIndex (d->getActiveInputChannels(), L);
            if (outIdx < 0 || inIdx < 0)
                return say ("Channel " + juce::String (L + 1) + " isn't on in the audio settings (" + juce::String (outIdx < 0 ? "output" : "input")
                            + "): turn it on under Settings > Audio, or choose another output.", colours::warn);

            juce::String why;
            changes = rme::bitexact::plan (m, L, why);
            if (why.isNotEmpty()) return say (why, colours::warn);

            if (auto* e = edit ? edit() : nullptr) e->getTransport().stop (false, false);
            for (auto& c : changes) bridge.client.send (c.address, c.value);
            testedOutput = m.channelName ("output", L);
            const int sr = juce::roundToInt (d->getCurrentSampleRate());
            run = std::make_unique<rme::bitexact::Run> (outIdx, inIdx, rme::bitexact::makeSequence (sr / 2), sr / 2);
            stage = Stage::settling;
            stageStart = juce::Time::getMillisecondCounter();
            say ("Testing " + testedOutput + "...", colours::text);
            startTimer (40);
        }

        void stepVerify()
        {
            const auto now = juce::Time::getMillisecondCounter();
            if (stage == Stage::settling && now - stageStart > 400)          // TotalMix applies changes within a few 20 ms cycles
            {
                engine.getDeviceManager().deviceManager.addAudioCallback (run.get());
                stage = Stage::running;
                stageStart = now;
            }
            else if (stage == Stage::running && (run->isDone() || now - stageStart > 6000))
                finishVerify (true);
        }

        void finishVerify (bool report)
        {
            if (stage == Stage::idle) return;
            if (stage == Stage::running) engine.getDeviceManager().deviceManager.removeAudioCallback (run.get());
            for (auto it = changes.rbegin(); it != changes.rend(); ++it)
                bridge.client.send (it->address, it->previous);
            changes.clear();
            stage = Stage::idle;
            if (report && run != nullptr)
            {
                if (! run->isDone())
                    say ("The audio device stopped delivering audio; test cancelled. TotalMix is back as it was.", colours::warn);
                else
                {
                    const auto r = run->result();
                    say (testedOutput + ": " + rme::bitexact::describe (r, run->sampleRate, run->reportedRoundTrip),
                         r.kind == rme::bitexact::Result::Kind::exact ? colours::play : colours::warn);
                }
            }
            run.reset();
            if (report) startTimer (200);
        }
    };

    //==============================================================================
    /** Window > RME TotalMix FX: Interface, Room, Headphone Mixes and Clock. */
    class TotalMixPanel : public juce::Component
    {
    public:
        TotalMixPanel (hw::TotalMixBridge& b, te::Engine& e, audio::ClockWatch& w, std::function<te::Edit*()> currentEdit)
            : tabs (juce::TabbedButtonBar::TabsAtTop)
        {
            interfacePage = new InterfacePage (b, e, currentEdit);
            roomPage = new RoomPage (b, e, currentEdit);
            cuePage = new CuePage (b, currentEdit);
            clockPage = new ClockPage (w);
            tabs.addTab ("Interface", colours::panel, interfacePage, true);
            tabs.addTab ("Room", colours::panel, roomPage, true);
            tabs.addTab ("Headphone Mixes", colours::panel, cuePage, true);
            tabs.addTab ("Clock", colours::panel, clockPage, true);
            tabs.setTabBarDepth (28);
            tabs.setOutline (0);
            addAndMakeVisible (tabs);
        }

        void resized() override { tabs.setBounds (getLocalBounds()); }
        void showTab (int i)    { tabs.setCurrentTabIndex (i); }

        juce::TabbedComponent tabs;
        InterfacePage* interfacePage = nullptr;
        RoomPage* roomPage = nullptr;
        CuePage* cuePage = nullptr;
        ClockPage* clockPage = nullptr;
    };
}

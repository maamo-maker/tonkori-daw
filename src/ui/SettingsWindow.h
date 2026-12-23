#pragma once

#include "../midi/Mpe.h"
#include <JuceHeader.h>
#include "Theme.h"
#include "SettingsFit.h"
#include "Material.h"
#include "KeyProfiles.h"
#include "../engine/LatencyProbe.h"
#include "LlmSettings.h"

namespace te = tracktion;

namespace tonkori::ui
{
    /** What the settings window needs from the main window. */
    struct SettingsHost
    {
        virtual ~SettingsHost() = default;
        virtual te::Engine& getEngine() = 0;
        virtual te::Edit* getEdit() = 0;
        virtual juce::ApplicationCommandManager& getCommands() = 0;
        virtual keys::Profile getKeyProfile() = 0;
        virtual void setKeyProfile (keys::Profile) = 0;
        virtual void saveKeyMappings() = 0;
        virtual void resetKeyMappings() = 0;
        virtual double getPreRoll() = 0;   virtual void setPreRoll (double) = 0;
        virtual double getPostRoll() = 0;  virtual void setPostRoll (double) = 0;
        virtual double getVideoOffsetMs() = 0; virtual void setVideoOffsetMs (double) = 0;
        virtual juce::String getTheme() = 0;   virtual void setTheme (const juce::String&) = 0;
        virtual int getTextSizeStep() = 0;     virtual void setTextSizeStep (int) = 0;        // 0..3: Standard, Large, Larger, Largest
        virtual int getZoomStep() = 0;         virtual void setZoomStep (int) = 0;            // 0..3: 100, 110, 125, 150 %
        virtual int getMaterialStep() = 0;     virtual void setMaterialStep (int) = 0;        // 0..2: Off, Subtle, Present
        virtual int getReliefStep() = 0;       virtual void setReliefStep (int) = 0;          // 0..2: Flat, Soft, Full
        virtual int getMotionStep() = 0;       virtual void setMotionStep (int) = 0;          // 0..1: Smooth, Reduced (Build 63)
        virtual juce::File getLibraryFolder() = 0; virtual void chooseLibraryFolder (std::function<void()> then) = 0;   // Build 52: the global library
        virtual std::shared_ptr<tonkori::llm::Service> getLlm() { return {}; }                                                   // Tonkori LLM (Settings > AI)
        virtual std::shared_ptr<tonkori::llm::LibraryKeeper> getLibrary() { return {}; }                                          // its library
        virtual void showLlmCheck() {}
        virtual LlmUpgradesPage::Host getUpgradesHost() { return {}; }                                                                // newer models, and the exam (MainLlm.inc)
        virtual void setUnplugged (bool on) { tonkori::net::setUnplugged (on); }
        virtual int getMpeMode (const juce::String& input) = 0; virtual void setMpeMode (const juce::String& input, int) = 0;   // 0..2: Auto, On, Off
    };

    //==============================================================================
    class AudioPage : public juce::Component
    {
    public:
        explicit AudioPage (SettingsHost& h) : host (h),
            selector (h.getEngine().getDeviceManager().deviceManager, 0, 512, 0, 512, false, false, false, false)
        {
            addAndMakeVisible (selector);
            layoutL.setText ("Channels as", juce::dontSendNotification);
            layoutL.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (layoutL);
            inLayout.addItemList ({ "Inputs: mono (MADI / multitrack)", "Inputs: stereo pairs" }, 1);
            auto& dm = h.getEngine().getDeviceManager();
            const auto props = &h.getEngine().getPropertyStorage().getPropertiesFile();
            inLayout.setSelectedItemIndex (props->getIntValue ("tkInputsMono", 1) ? 0 : 1, juce::dontSendNotification);
            inLayout.onChange = [this, &dm, props]
            {
                const bool mono = inLayout.getSelectedItemIndex() == 0;
                props->setValue ("tkInputsMono", mono ? 1 : 0);
                props->saveIfNeeded();
                dm.setAllWaveInputsToNumChannels (mono ? 1u : 2u);
            };
            addAndMakeVisible (inLayout);
            outNote.setText ("Outputs are stereo pairs; any track or bus can go straight to any pair.", juce::dontSendNotification);
            outNote.setColour (juce::Label::textColourId, colours::textDim);
            outNote.setFont (font (11.5f));
            addAndMakeVisible (outNote);

            convert.setButtonText ("Convert files at another sample rate on import (140 dB SRC, 32-bit float)");
            convert.setToggleState (props->getBoolValue ("tkConvertOnImport", true), juce::dontSendNotification);
            convert.setTooltip ("Off: they play at their own rate, resampled live (lower quality on plain clips)");
            convert.onClick = [this, props] { props->setValue ("tkConvertOnImport", convert.getToggleState()); props->saveIfNeeded(); };
            addAndMakeVisible (convert);

            ownProcess.setButtonText ("Start new third-party plug-ins in a process of their own (a crash leaves Tonkori playing)");
            ownProcess.setToggleState (props->getBoolValue ("tkPluginsOwnProcess", false), juce::dontSendNotification);
            ownProcess.setTooltip ("Each AU or VST3 then runs in a helper: if it crashes or hangs, the session plays on. "
                                   "Any insert can be moved in or out from its menu (Run in its own process).");
            ownProcess.onClick = [this, props] { props->setValue ("tkPluginsOwnProcess", ownProcess.getToggleState()); props->saveIfNeeded(); };
            addAndMakeVisible (ownProcess);

            note.setText ("RME MADIface / Pyramix-style rigs: choose mono inputs so every MADI channel is its own track input. "
                          "Set the sample rate here or in TotalMix; Tonkori follows the device.", juce::dontSendNotification);
            note.setColour (juce::Label::textColourId, colours::textFaint);
            note.setFont (font (11.5f));
            note.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (note);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto bottom = r.removeFromBottom (132);
            selector.setBounds (r);
            auto row = bottom.removeFromTop (26);
            layoutL.setBounds (row.removeFromLeft (90));
            inLayout.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4)); row.removeFromLeft (8);
            outNote.setBounds (row);
            bottom.removeFromTop (6);
            convert.setBounds (bottom.removeFromTop (24));
            ownProcess.setBounds (bottom.removeFromTop (24));
            bottom.removeFromTop (2);
            note.setBounds (bottom);
        }

    private:
        SettingsHost& host;
        juce::AudioDeviceSelectorComponent selector;
        juce::Label layoutL, note, outNote;
        juce::ComboBox inLayout;
        juce::ToggleButton convert, ownProcess;
    };

    //==============================================================================
    class LatencyPage : public juce::Component, private juce::Timer
    {
    public:
        explicit LatencyPage (SettingsHost& h) : host (h)
        {
            for (auto* l : { &info, &result })
            {
                l->setFont (mono (12.0f));
                l->setColour (juce::Label::textColourId, colours::text);
                l->setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (*l);
            }
            auto label = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); l.setColour (juce::Label::textColourId, colours::textDim); addAndMakeVisible (l); };
            label (outL, "Loop out");
            label (inL, "Loop in");
            label (offsetL, "Extra record offset (samples)");
            label (videoL, "Video sync offset (ms)");
            addAndMakeVisible (outCh);
            addAndMakeVisible (inCh);

            measure.setButtonText ("Measure round trip");
            measure.onClick = [this]
            {
                if (running) { stopMeasurement(); result.setText ("Measurement stopped.", juce::dontSendNotification); }   // the same button stops it
                else startMeasurement();
            };
            addAndMakeVisible (measure);
            apply.setButtonText ("Use measured offset");
            apply.setEnabled (false);
            apply.onClick = [this] { offset.setText (juce::String (measuredExtra), juce::sendNotification); applyOffset(); };
            addAndMakeVisible (apply);

            offset.setFont (mono (12.0f));
            offset.onReturnKey = offset.onFocusLost = [this] { applyOffset(); };
            addAndMakeVisible (offset);
            video.setFont (mono (12.0f));
            video.setText (juce::String (host.getVideoOffsetMs(), 1));
            video.onReturnKey = video.onFocusLost = [this] { host.setVideoOffsetMs (video.getText().getDoubleValue()); };
            addAndMakeVisible (video);

            help.setText ("Patch an output to an input (a cable, or a TotalMix loopback), pick both channels and press Measure. "
                          "The engine already shifts recordings by the latency the driver reports; the measurement finds what the "
                          "driver can't know (external AD/DA on the MADI chain, outboard). Turn speakers down: the test sweep is -12 dBFS.",
                          juce::dontSendNotification);
            help.setFont (font (11.5f));
            help.setColour (juce::Label::textColourId, colours::textFaint);
            help.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (help);

            refreshDevice();
            startTimerHz (4);
        }

        ~LatencyPage() override { stopMeasurement(); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            info.setBounds (r.removeFromTop (130));
            r.removeFromTop (6);
            auto row = r.removeFromTop (26);
            outL.setBounds (row.removeFromLeft (70)); outCh.setBounds (row.removeFromLeft (180)); row.removeFromLeft (12);
            inL.setBounds (row.removeFromLeft (60)); inCh.setBounds (row.removeFromLeft (180));
            r.removeFromTop (8);
            row = r.removeFromTop (28);
            measure.setBounds (row.removeFromLeft (170)); row.removeFromLeft (8);
            apply.setBounds (row.removeFromLeft (170));
            r.removeFromTop (6);
            result.setBounds (r.removeFromTop (54));
            row = r.removeFromTop (26);
            offsetL.setBounds (row.removeFromLeft (220)); offset.setBounds (row.removeFromLeft (100));
            r.removeFromTop (6);
            row = r.removeFromTop (26);
            videoL.setBounds (row.removeFromLeft (220)); video.setBounds (row.removeFromLeft (100));
            r.removeFromTop (10);
            help.setBounds (r);
        }

    private:
        SettingsHost& host;
        juce::Label info, result, outL, inL, offsetL, videoL, help;
        juce::ComboBox outCh, inCh;
        juce::TextButton measure, apply;
        juce::TextEditor offset, video;
        std::unique_ptr<tonkori::latency::Measurement> running;
        int measuredExtra = 0;
        juce::uint32 startedAt = 0;
        juce::String lastDevice;

        juce::AudioIODevice* device() { return host.getEngine().getDeviceManager().deviceManager.getCurrentAudioDevice(); }

        void refreshDevice()
        {
            auto* d = device();
            const juce::String name = d ? d->getName() + juce::String (d->getCurrentSampleRate()) + juce::String (d->getCurrentBufferSizeSamples()) : juce::String();
            if (name != lastDevice)
            {
                lastDevice = name;
                outCh.clear (juce::dontSendNotification);
                inCh.clear (juce::dontSendNotification);
                if (d)
                {
                    outCh.addItemList (d->getOutputChannelNames(), 1);
                    inCh.addItemList (d->getInputChannelNames(), 1);
                    outCh.setSelectedItemIndex (0, juce::dontSendNotification);
                    inCh.setSelectedItemIndex (0, juce::dontSendNotification);
                }
                auto& dm = host.getEngine().getDeviceManager();
                double adj = 0;
                if (dm.getNumWaveInDevices() > 0) if (auto* w = dm.getWaveInDevice (0)) adj = w->getRecordAdjustmentMs();
                offset.setText (juce::String (juce::roundToInt (adj / 1000.0 * (d ? d->getCurrentSampleRate() : 48000.0))), false);
            }

            juce::String s;
            if (d == nullptr) s = "No audio device open.";
            else
            {
                const double sr = d->getCurrentSampleRate();
                auto ms = [sr] (int n) { return juce::String (n * 1000.0 / sr, 2) + " ms"; };
                const int in = d->getInputLatencyInSamples(), out = d->getOutputLatencyInSamples(), buf = d->getCurrentBufferSizeSamples();
                s << "Device       " << d->getName() << "  (" << d->getTypeName() << ")\n"
                  << "Rate/buffer  " << juce::String (sr / 1000.0, 1) << " kHz, " << buf << " smp (" << ms (buf) << ")\n"
                  << "Input        " << in << " smp  " << ms (in) << "   (driver report: device + safety + buffer)\n"
                  << "Output       " << out << " smp  " << ms (out) << "\n"
                  << "Round trip   " << (in + out) << " smp  " << ms (in + out) << "   recordings are shifted by this automatically\n"
                  << "Plug-in delay " << sessionPluginLatency (sr) << " smp worst path   compensated on every track, send and bus";
            }
            info.setText (s, juce::dontSendNotification);
        }

        int sessionPluginLatency (double sr)
        {
            auto* e = host.getEdit();
            if (e == nullptr) return 0;
            double worst = 0;
            for (auto* t : te::getAudioTracks (*e))
            {
                double sum = 0;
                for (auto* p : t->pluginList) sum += p->getLatencySeconds();
                worst = juce::jmax (worst, sum);
            }
            double master = 0;
            for (auto* p : e->getMasterPluginList()) master += p->getLatencySeconds();
            return juce::roundToInt ((worst + master) * sr);
        }

        void applyOffset()
        {
            auto* d = device();
            const double sr = d ? d->getCurrentSampleRate() : 48000.0;
            const double ms = offset.getText().getIntValue() * 1000.0 / sr;
            auto& dm = host.getEngine().getDeviceManager();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* w = dm.getWaveInDevice (i)) w->setRecordAdjustmentMs (ms);
        }

        void startMeasurement()
        {
            if (running) return;
            if (device() == nullptr || outCh.getNumItems() == 0 || inCh.getNumItems() == 0)
            {
                result.setText ("Open an audio device first (Audio tab).", juce::dontSendNotification);
                return;
            }
            // the callback numbers only the channels that are on: hardware channel -> that index
            auto active = [] (const juce::BigInteger& on, int hw)
            {
                if (hw < 0 || ! on[hw]) return -1;
                int n = 0;
                for (int i = 0; i < hw; ++i) if (on[i]) ++n;
                return n;
            };
            const int o = active (device()->getActiveOutputChannels(), outCh.getSelectedItemIndex());
            const int i = active (device()->getActiveInputChannels(), inCh.getSelectedItemIndex());
            if (o < 0 || i < 0)
            {
                result.setText ("That " + juce::String (o < 0 ? "output" : "input") + " channel is off: turn it on in the Audio tab first.", juce::dontSendNotification);
                return;
            }
            startedAt = juce::Time::getMillisecondCounter();
            if (auto* e = host.getEdit()) e->getTransport().stop (false, false);
            running = std::make_unique<tonkori::latency::Measurement> (o, i);
            host.getEngine().getDeviceManager().deviceManager.addAudioCallback (running.get());
            result.setText ("Measuring...  (Stop or Esc to stop)", juce::dontSendNotification);
            measure.setButtonText ("Stop");
            grabKeyboardFocus();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::escapeKey && running) { stopMeasurement(); result.setText ("Measurement stopped.", juce::dontSendNotification); return true; }
            return false;
        }

        void stopMeasurement()
        {
            if (! running) return;
            host.getEngine().getDeviceManager().deviceManager.removeAudioCallback (running.get());
            running.reset();
            measure.setButtonText ("Measure round trip");
        }

        void timerCallback() override
        {
            refreshDevice();
            if (running && ! running->isDone() && juce::Time::getMillisecondCounter() - startedAt > 6000)
            {
                stopMeasurement();
                result.setText ("The device stopped delivering audio; measurement cancelled.", juce::dontSendNotification);
                return;
            }
            if (running && running->isDone())
            {
                const auto est = running->result();
                const int reported = running->reportedIn + running->reportedOut;
                const double sr = running->sampleRate;
                stopMeasurement();
                if (est.confidence < 8.0)
                {
                    result.setText ("No clear signal came back (check the loop patch and levels).", juce::dontSendNotification);
                    return;
                }
                const int measured = juce::roundToInt (est.samples);
                measuredExtra = measured - reported;
                result.setText ("Measured round trip " + juce::String (est.samples, 1) + " smp (" + juce::String (est.samples * 1000.0 / sr, 3) + " ms)\n"
                                + "Driver reports " + juce::String (reported) + " smp: difference " + juce::String (measuredExtra) + " smp",
                                juce::dontSendNotification);
                apply.setEnabled (true);
            }
        }
    };

    //==============================================================================
    class ShortcutsPage : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit ShortcutsPage (SettingsHost& h) : host (h), editor (*h.getCommands().getKeyMappings(), true)
        {
            label.setText ("Shortcut set", juce::dontSendNotification);
            label.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (label);
            profile.addItemList (keys::profileNames(), 1);
            profile.setSelectedItemIndex ((int) host.getKeyProfile(), juce::dontSendNotification);
            profile.onChange = [this] { host.setKeyProfile ((keys::Profile) profile.getSelectedItemIndex()); };
            addAndMakeVisible (profile);
            reset.setButtonText ("Reset this set");
            reset.onClick = [this] { host.resetKeyMappings(); };
            addAndMakeVisible (reset);
            note.setText ("Click a command's key to change it; + adds another key. Changes are saved per set and shown in the menus.",
                          juce::dontSendNotification);
            note.setColour (juce::Label::textColourId, colours::textFaint);
            note.setFont (font (11.5f));
            addAndMakeVisible (note);
            addAndMakeVisible (editor);
            h.getCommands().getKeyMappings()->addChangeListener (this);
        }

        ~ShortcutsPage() override { host.getCommands().getKeyMappings()->removeChangeListener (this); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (26);
            label.setBounds (top.removeFromLeft (90));
            profile.setBounds (top.removeFromLeft (240));
            top.removeFromLeft (10);
            reset.setBounds (top.removeFromLeft (120));
            r.removeFromTop (6);
            note.setBounds (r.removeFromTop (18));
            r.removeFromTop (4);
            editor.setBounds (r);
        }

    private:
        SettingsHost& host;
        juce::Label label, note;
        juce::ComboBox profile;
        juce::TextButton reset;
        juce::KeyMappingEditorComponent editor;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { host.saveKeyMappings(); }
    };

    //==============================================================================
    class EditingPage : public juce::Component
    {
    public:
        explicit EditingPage (SettingsHost& h) : host (h)
        {
            auto field = [this] (juce::Label& l, juce::TextEditor& t, const juce::String& name, double value, std::function<void (double)> set)
            {
                l.setText (name, juce::dontSendNotification);
                l.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (l);
                t.setFont (mono (12.0f));
                t.setText (juce::String (value, 3));
                t.onReturnKey = t.onFocusLost = [&t, set] { set (t.getText().getDoubleValue()); };
                addAndMakeVisible (t);
            };
            field (preL, pre, "Pre-roll (s)", host.getPreRoll(), [this] (double v) { host.setPreRoll (juce::jlimit (0.0, 30.0, v)); });
            field (postL, post, "Post-roll (s)", host.getPostRoll(), [this] (double v) { host.setPostRoll (juce::jlimit (0.0, 30.0, v)); });

            countL.setText ("Count-in", juce::dontSendNotification);
            countL.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (countL);
            countIn.addItemList ({ "Off", "1 bar", "2 bars", "2 beats", "1 beat" }, 1);
            if (auto* e = host.getEdit()) countIn.setSelectedItemIndex ((int) e->getCountInMode(), juce::dontSendNotification);
            countIn.onChange = [this] { if (auto* e = host.getEdit()) e->setCountInMode ((te::Edit::CountIn) countIn.getSelectedItemIndex()); };
            addAndMakeVisible (countIn);

            field (compL, comp, "Comp crossfade (ms)", host.getEdit() ? (double) host.getEdit()->state.getProperty ("tkCompXfadeMs", 4.0) : 4.0,
                   [this] (double v) { if (auto* e = host.getEdit()) e->state.setProperty ("tkCompXfadeMs", juce::jlimit (0.0, 200.0, v), nullptr); });

            note.setText ("Pre/post-roll apply when playing a time selection and when recording with punch. "
                          "Count-in clicks before recording starts.", juce::dontSendNotification);
            note.setFont (font (11.5f));
            note.setColour (juce::Label::textColourId, colours::textFaint);
            note.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (note);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto row = [&r] (juce::Component& a, juce::Component& b) { auto rr = r.removeFromTop (26); a.setBounds (rr.removeFromLeft (170)); b.setBounds (rr.removeFromLeft (140)); r.removeFromTop (6); };
            row (preL, pre);
            row (postL, post);
            row (countL, countIn);
            row (compL, comp);
            r.removeFromTop (8);
            note.setBounds (r.removeFromTop (60));
        }

    private:
        SettingsHost& host;
        juce::Label preL, postL, countL, compL, note;
        juce::TextEditor pre, post, comp;
        juce::ComboBox countIn;
    };

    //==============================================================================
    /** MIDI (Build 52): which inputs are MPE controllers. An MPE input keeps each note's channel, and records each note's
        pitch bend, pressure and slide into the note; Auto knows the common MPE controllers by name. */
    class MidiPage : public juce::Component, private juce::Timer
    {
    public:
        explicit MidiPage (SettingsHost& h) : host (h)
        {
            title.setText ("MPE (per-note pitch bend, pressure and slide)", juce::dontSendNotification);
            title.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (title);
            note.setText ("An MPE input passes each note's channel to the track's plug-ins as it is, and records each note's bend, "
                          "pressure and slide into the note; its clips play back as MPE, starting with the MPE Configuration "
                          "Message (15 note channels, 48 semitones of bend), so set the synth to MPE. Auto treats Seaboard, LUMI, "
                          "LinnStrument, Osmose, Continuum and similar controllers as MPE.", juce::dontSendNotification);
            note.setFont (font (11.5f));
            note.setColour (juce::Label::textColourId, colours::textFaint);
            note.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (note);
            rebuild();
            startTimer (1500);                 // inputs plugged in or out while the window is open
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            title.setBounds (r.removeFromTop (22));
            r.removeFromTop (6);
            for (auto& row : rows)
            {
                auto line = r.removeFromTop (26);
                row->mode.setBounds (line.removeFromRight (160));
                line.removeFromRight (8);
                row->name.setBounds (line);
                r.removeFromTop (4);
            }
            if (rows.empty()) none.setBounds (r.removeFromTop (24));
            r.removeFromTop (10);
            note.setBounds (r.removeFromTop (80));
        }

    private:
        struct Row { juce::Label name; juce::ComboBox mode; };
        SettingsHost& host;
        juce::Label title, note, none;
        std::vector<std::unique_ptr<Row>> rows;
        juce::StringArray shown;

        static juce::StringArray inputs (te::Engine& e)
        {
            juce::StringArray names;
            for (auto& d : e.getDeviceManager().getMidiInDevices())
                if (d != nullptr && d->getDeviceType() == te::InputDevice::physicalMidiDevice) names.add (d->getName());
            return names;
        }

        void rebuild()
        {
            rows.clear();
            shown = inputs (host.getEngine());
            for (auto& n : shown)
            {
                auto row = std::make_unique<Row>();
                row->name.setText (n, juce::dontSendNotification);
                row->name.setColour (juce::Label::textColourId, colours::text);
                const bool known = tonkori::mpe::isKnownController (n);
                row->mode.addItem (known ? "Auto (MPE)" : "Auto (not MPE)", 1);
                row->mode.addItem ("MPE", 2);
                row->mode.addItem ("Not MPE", 3);
                row->mode.setSelectedId (host.getMpeMode (n) + 1, juce::dontSendNotification);
                row->mode.onChange = [this, n, box = &row->mode] { host.setMpeMode (n, box->getSelectedId() - 1); };
                addAndMakeVisible (row->name);
                addAndMakeVisible (row->mode);
                rows.push_back (std::move (row));
            }
            none.setText ("No MIDI inputs connected.", juce::dontSendNotification);
            none.setColour (juce::Label::textColourId, colours::textFaint);
            addAndMakeVisible (none);
            none.setVisible (rows.empty());
            resized();
        }

        void timerCallback() override { if (inputs (host.getEngine()) != shown) rebuild(); }
    };

    //==============================================================================
    /** Library (Build 52): the global library's folder. Sessions refer to what is in it where it lies; File > Save a
        Copy with All Audio collects it. Window > Content Browser shows it. */
    class LibraryPage : public juce::Component
    {
    public:
        explicit LibraryPage (SettingsHost& h) : host (h)
        {
            label.setText ("Library folder", juce::dontSendNotification);
            label.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (label);
            where.setFont (mono (12.0f));
            where.setColour (juce::Label::textColourId, colours::text);
            addAndMakeVisible (where);
            choose.setButtonText ("Choose...");
            choose.onClick = [this] { host.chooseLibraryFolder ([safe = juce::Component::SafePointer<LibraryPage> (this)] { if (safe != nullptr) safe->update(); }); };
            reveal.setButtonText ("Reveal");
            reveal.onClick = [this] { host.getLibraryFolder().revealToUser(); };
            addAndMakeVisible (choose);
            addAndMakeVisible (reveal);
            note.setText ("Audio, MIDI and library items (clip groups, track and mixer presets) live here, in folders of your own. "
                          "Window > Content Browser shows them. A session refers to what it uses from here and does not copy it; "
                          "File > Save a Copy with All Audio collects everything a session uses beside the copy.", juce::dontSendNotification);
            note.setFont (font (11.5f));
            note.setColour (juce::Label::textColourId, colours::textFaint);
            note.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (note);
            update();
        }

        void update() { where.setText (host.getLibraryFolder().getFullPathName(), juce::dontSendNotification); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto row = r.removeFromTop (26);
            label.setBounds (row.removeFromLeft (120));
            reveal.setBounds (row.removeFromRight (80));
            row.removeFromRight (6);
            choose.setBounds (row.removeFromRight (90));
            row.removeFromRight (8);
            where.setBounds (row);
            r.removeFromTop (12);
            note.setBounds (r.removeFromTop (70));
        }

    private:
        SettingsHost& host;
        juce::Label label, where, note;
        juce::TextButton choose, reveal;
    };

    //==============================================================================
    /** Appearance: the three Auto choices and the eight schemes, each drawn in its own colours with
        its track clavier and its measured text contrast. Click a row to use it. */
    class AppearancePage : public juce::Component
    {
    public:
        explicit AppearancePage (SettingsHost& h) : host (h)
        {
            for (auto& a : autoPairs()) rows.push_back ({ a.name, nullptr, a.byHour });
            for (auto& p : palettes()) rows.push_back ({ p.name, &p, false });
        }

        /** Chooses a row by name (the same as clicking it). */
        void select (const juce::String& name) { host.setTheme (name); repaint(); }
        juce::StringArray rowNames() const { juce::StringArray n; for (auto& r : rows) n.add (r.name); return n; }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            const auto current = host.getTheme();
            auto r = getLocalBounds().reduced (measure::red[4] - 11, 14);
            paintOptions (g, r.removeFromRight (measure::red[8] - 26));
            r.removeFromRight (measure::red[3]);
            auto head = r.removeFromTop (22);
            g.setFont (font (10.5f, true));
            g.setColour (colours::textDim);
            g.drawText ("INTERFACE COLORS", head, juce::Justification::centredLeft);
            g.setFont (font (11.5f));
            g.drawText ("Now: " + colours::schemeName, head, juce::Justification::centredRight);
            r.removeFromTop (6);
            for (size_t i = 0; i < rows.size(); ++i)
            {
                auto& row = rows[i];
                const bool chosen = current == row.name;
                auto b = r.removeFromTop (row.pal != nullptr ? 44 : 31).toFloat();
                r.removeFromTop (row.pal == nullptr && i + 1 < rows.size() && rows[i + 1].pal != nullptr ? 12 : 5);
                row.bounds = b.toNearestInt();
                if (row.pal == nullptr) paintAuto (g, row, b, chosen);
                else paintScheme (g, *row.pal, b, chosen);
            }
            r.removeFromTop (6);
            g.setFont (font (11.0f));
            g.setColour (colours::textFaint);
            g.drawFittedText ("Type: Instrument Sans and Geist Mono (SIL Open Font License). Every size comes from the Modulor ladders, "
                              "red 4 6 10 16 27 43 70 113 183 296 and blue 8 13 20 33 53 86 140 226 366. Record and overs stay vermilion "
                              "and the meter reference zone stays ochre in every scheme.", r.removeFromTop (44), juce::Justification::topLeft, 3);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            for (auto& row : rows)
                if (row.bounds.contains (e.getPosition())) { select (row.name); return; }
            for (auto& o : options)
                if (o.bounds.contains (e.getPosition()))
                {
                    if (o.group == 0) host.setTextSizeStep (o.step);
                    if (o.group == 1) host.setZoomStep (o.step);
                    if (o.group == 2) host.setMaterialStep (o.step);
                    if (o.group == 3) host.setReliefStep (o.step);
                    if (o.group == 4) host.setMotionStep (o.step);
                    repaint();
                    return;
                }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            bool over = false;
            for (auto& row : rows) over = over || row.bounds.contains (e.getPosition());
            for (auto& o : options) over = over || o.bounds.contains (e.getPosition());
            setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        }

        /** For the robot: chooses an option (group 0 text size, 1 zoom, 2 material). */
        void chooseOption (int group, int step)
        {
            if (group == 0) host.setTextSizeStep (step);
            if (group == 1) host.setZoomStep (step);
            if (group == 2) host.setMaterialStep (step);
            if (group == 3) host.setReliefStep (step);
            if (group == 4) host.setMotionStep (step);
            repaint();
        }

    private:
        struct Row { juce::String name; const Palette* pal; bool byHour; juce::Rectangle<int> bounds; };
        struct Option { int group, step; juce::Rectangle<int> bounds; };
        SettingsHost& host;
        std::vector<Row> rows;
        std::vector<Option> options;

        /** Text size (each choice drawn at its own size), interface zoom, material (each with a
            swatch of the current scheme's surface at that strength). */
        void paintOptions (juce::Graphics& g, juce::Rectangle<int> r)
        {
            options.clear();
            // every group keeps rows that can be read and clicked, however low the window (three lines are kept for the note)
            const auto sizes = fit::rows ({ { 4, textRoom (31) }, { 4, textRoom (27) }, { 3, textRoom (33) }, { 3, textRoom (31) }, { 2, textRoom (27) } }, r.getHeight() - 46);
            auto group = [&] (const juce::String& title, int index, int count, int chosen, std::function<juce::String (int)> label,
                              std::function<void (juce::Graphics&, juce::Rectangle<int>, int)> extra)
            {
                const int rowH = sizes.rowHeight[(size_t) index];
                g.setFont (font (10.5f, true));
                g.setColour (colours::textDim);
                g.drawText (title, r.removeFromTop (sizes.title), juce::Justification::centredLeft);
                r.removeFromTop (sizes.under);
                for (int i = 0; i < count; ++i)
                {
                    auto b = r.removeFromTop (rowH);
                    r.removeFromTop (sizes.between);
                    const bool on = i == chosen;
                    g.setColour (colours::panelHi);
                    g.fillRoundedRectangle (b.toFloat(), (float) measure::gutter);
                    g.setColour (on ? colours::text : colours::line);
                    g.drawRoundedRectangle (b.toFloat().reduced (0.5f), (float) measure::gutter, on ? 1.5f : 1.0f);
                    mark (g, b.toFloat(), on, colours::text);
                    auto text = b.withTrimmedLeft (32);
                    if (extra) extra (g, text, i);
                    g.setColour (colours::text);
                    g.drawText (label (i), text, juce::Justification::centredLeft, true);
                    options.push_back ({ index, i, b });
                }
                r.removeFromTop (sizes.after);
            };

            group ("TEXT SIZE", 0, 4, host.getTextSizeStep(),
                   [] (int i) { return juce::String (textScaleName (i)); },
                   [] (juce::Graphics& gg, juce::Rectangle<int>, int i)
                   {
                       // each choice at its own size: the size is the label
                       gg.setFont (juce::Font (juce::FontOptions (13.0f * textScaleSteps()[(size_t) i])));
                   });

            group ("INTERFACE ZOOM", 1, 4, host.getZoomStep(),
                   [] (int i) { static const char* z[] { "100 %", "110 %", "125 %", "150 %" }; return juce::String (z[i]) + (i == 0 ? "  (actual size)" : ""); },
                   [] (juce::Graphics& gg, juce::Rectangle<int>, int) { gg.setFont (font (12.5f)); });

            group ("MATERIAL", 2, 3, host.getMaterialStep(),
                   [] (int i) { static const char* m[] { "Off", "Subtle", "Present" }; return juce::String (m[i]); },
                   [this] (juce::Graphics& gg, juce::Rectangle<int> b, int i)
                   {
                       // the current scheme's surface at this strength
                       const auto keep = material::strength();
                       material::strength() = (material::Strength) i;
                       auto sw = b.removeFromRight (86).reduced (4, 5);
                       juce::Graphics::ScopedSaveState ss (gg);
                       gg.reduceClipRegion (sw);
                       material::fill (gg, *this, sw, colours::panel, colours::schemeName);
                       material::strength() = keep;
                       gg.setFont (font (12.5f));
                   });

            group ("RELIEF", 3, 3, host.getReliefStep(),
                   [] (int i) { return juce::String (relief::stepName (i)); },
                   [] (juce::Graphics& gg, juce::Rectangle<int> b, int i)
                   {
                       // a key and a knob at this depth
                       const float keep = relief::amount();
                       relief::amount() = relief::steps()[(size_t) i];
                       auto sw = b.removeFromRight (86).reduced (6, 6).toFloat();
                       auto key = sw.removeFromLeft (40.0f).reduced (0.0f, 1.0f);
                       if (relief::on()) relief::raised (gg, key.withTrimmedBottom (2.0f), 4.0f, relief::controlFill (colours::panelHi));
                       else { gg.setColour (colours::panelHi); gg.fillRoundedRectangle (key, 4.0f); gg.setColour (colours::line); gg.drawRoundedRectangle (key.reduced (0.5f), 4.0f, 1.0f); }
                       relief::knob (gg, sw.getCentre().translated (4.0f, -1.0f), juce::jmin (9.0f, sw.getHeight() * 0.5f - 1.0f), 0.6f);
                       relief::amount() = keep;
                       gg.setFont (font (12.5f));
                   });

            group ("MOTION", 4, 2, host.getMotionStep(),
                   [] (int i) { return juce::String (i == 0 ? "Smooth" : "Reduced"); },
                   [] (juce::Graphics& gg, juce::Rectangle<int>, int) { gg.setFont (font (12.5f)); });

            g.setFont (font (11.0f));
            g.setColour (colours::textFaint);
            g.drawFittedText ("Material: " + material::describe (material::kindForScheme (colours::schemeName))
                              + " in " + colours::schemeName + ". On the frame only (toolbar, headers, Inspector, mixer, status bar), "
                              "never on waveforms, meters or numbers.", r.removeFromTop (70), juce::Justification::topLeft, 5);
        }

        static void mark (juce::Graphics& g, juce::Rectangle<float> b, bool chosen, juce::Colour ink)
        {
            const auto dot = juce::Rectangle<float> (b.getX() + 12, b.getCentreY() - 5, 10, 10);
            g.setColour (ink);
            if (chosen) g.fillEllipse (dot); else g.drawEllipse (dot.reduced (0.5f), 1.0f);
        }

        void paintAuto (juce::Graphics& g, const Row& row, juce::Rectangle<float> b, bool chosen)
        {
            g.setColour (colours::panelHi);
            g.fillRoundedRectangle (b, (float) measure::gutter);
            g.setColour (chosen ? colours::text : colours::line);
            g.drawRoundedRectangle (b.reduced (0.5f), (float) measure::gutter, chosen ? 1.5f : 1.0f);
            mark (g, b, chosen, colours::text);
            g.setColour (colours::text);
            g.setFont (fontMedium (13.0f));
            g.drawText (row.name, b.withTrimmedLeft (32).withWidth (250), juce::Justification::centredLeft);
            juce::String sub;
            if (row.byHour)
            {
                const auto now = juce::Time::getCurrentTime();
                sub = "Paper 07:00" + sep() + "Dusk 17:00" + sep() + "Ink 21:30" + sep() + "now " + juce::String (schemeForTime (now.getHours(), now.getMinutes()));
            }
            else
                for (auto& a : autoPairs()) if (row.name == a.name) sub = "Light mode: " + juce::String (a.light) + sep() + "dark mode: " + a.dark;
            g.setColour (colours::textDim);
            g.setFont (font (11.5f));
            g.drawText (sub, b.withTrimmedLeft (290).withTrimmedRight (12), juce::Justification::centredLeft);
        }

        static void paintScheme (juce::Graphics& g, const Palette& p, juce::Rectangle<float> b, bool chosen)
        {
            const juce::Colour bg (p.bg), plate (p.panel), ink (p.text), ink2 (p.textDim), ink3 (p.textFaint), rec (p.record), line (p.line);
            g.setColour (bg);
            g.fillRoundedRectangle (b, (float) measure::gutter);
            g.setColour (chosen ? ink : line);
            g.drawRoundedRectangle (b.reduced (0.5f), (float) measure::gutter, chosen ? 1.5f : 1.0f);
            mark (g, b, chosen, ink);
            auto t = b.withTrimmedLeft (32);
            g.setColour (ink);
            g.setFont (fontMedium (14.0f));
            g.drawText (p.name, t.withWidth (96).withTrimmedBottom (b.getHeight() * 0.42f), juce::Justification::bottomLeft);
            g.setColour (ink2);
            g.setFont (font (11.0f));
            g.drawText (juce::String (p.role) + sep() + p.clavier, t.withWidth (150).withTrimmedTop (b.getHeight() * 0.56f), juce::Justification::topLeft);
            // the scheme's surfaces and inks
            float x = b.getX() + 196;
            for (auto c : { plate, ink, ink2, ink3, rec })
            {
                g.setColour (c);
                g.fillRoundedRectangle (x, b.getCentreY() - 9, 22, 18, 3.0f);
                g.setColour (line);
                g.drawRoundedRectangle (x + 0.5f, b.getCentreY() - 8.5f, 21, 17, 3.0f, 1.0f);
                x += 27;
            }
            // its clavier
            x += 10;
            for (auto c : p.tracks)
            {
                g.setColour (juce::Colour (c));
                g.fillEllipse (x, b.getCentreY() - 6, 12, 12);
                x += 16;
            }
            // measured contrast (worst case over ground, plate and floor)
            auto worst = [&] (juce::Colour c) { return juce::jmin (contrastRatio (c, bg), contrastRatio (c, plate), contrastRatio (c, juce::Colour (p.lane))); };
            g.setColour (ink3);
            g.setFont (mono (10.5f));
            g.drawText ("ink " + juce::String (worst (ink), 1) + "  " + juce::String (worst (ink2), 1) + "  " + juce::String (worst (ink3), 1),
                        b.withTrimmedRight (12), juce::Justification::centredRight);
        }
    };

    //==============================================================================
    class SettingsComponent : public juce::TabbedComponent
    {
    public:
        static constexpr int aiTab = 7;
        SettingsComponent (SettingsHost& h, int initialTab) : juce::TabbedComponent (juce::TabbedButtonBar::TabsAtTop)
        {
            const auto bg = colours::panel;
            addTab ("Audio", bg, new AudioPage (h), true);
            addTab ("Latency & sync", bg, new LatencyPage (h), true);
            addTab ("Shortcuts", bg, new ShortcutsPage (h), true);
            addTab ("Editing & transport", bg, new EditingPage (h), true);
            addTab ("Appearance", bg, new AppearancePage (h), true);
            addTab ("MIDI", bg, new MidiPage (h), true);
            addTab ("Library", bg, new LibraryPage (h), true);
            addTab ("AI", bg, new LlmSettings (h.getLlm(), h.getLibrary(), [&h] { h.showLlmCheck(); }, [&h] (bool on) { h.setUnplugged (on); }, h.getUpgradesHost()), true);
            setTabBarDepth (34);
            // tabs keep their width: a window too narrow for all of them lists the rest under the bar's » button
            getTabbedButtonBar().setMinimumTabScaleFactor (1.0);
            setCurrentTabIndex (initialTab);
            setSize (980, 760);
        }
    };
}

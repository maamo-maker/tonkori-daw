#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../engine/Acoustics.h"
#include "../fx/FxProcessors.h"

/*  Window > Capture a Space: a real room's impulse response, for the Space convolution reverb.

    A loudspeaker in the room plays a sweep; one or two microphones record it; the sweep is
    divided out (acoustics::deconvolve), leaving the room's response, saved as a 32-bit WAV in
    the impulse-response library (Space > Load IR > Library). With two speakers it captures true
    stereo: the left speaker's sweep, then the right's, into both microphones (LL, LR, RL, RR). */

namespace tonkori::ui
{
    class SpaceCapturePanel : public juce::Component, private juce::Timer
    {
    public:
        explicit SpaceCapturePanel (te::Engine& e) : engine (e)
        {
            auto label = [this] (juce::Label& l, const juce::String& t, bool heading = false)
            {
                l.setText (t, juce::dontSendNotification);
                l.setFont (font (heading ? 13.0f : 12.5f, heading));
                l.setColour (juce::Label::textColourId, heading ? colours::text : colours::textDim);
                addAndMakeVisible (l);
            };
            label (heading, "Capture a space", true);
            label (srcL, "Loudspeakers");
            label (micLL, "Left microphone");
            label (micRL, "Right microphone");
            label (sweepL, "Sweep");
            label (tailL, "Reverb tail");
            label (nameL, "Name");
            for (auto* c : { &source, &micL, &micR, &sweepLen, &tailLen }) addAndMakeVisible (*c);
            sweepLen.addItemList ({ "5 s", "10 s", "20 s" }, 1);
            sweepLen.setSelectedId (2, juce::dontSendNotification);
            tailLen.addItemList ({ "2 s", "4 s", "8 s", "12 s" }, 1);
            tailLen.setSelectedId (2, juce::dontSendNotification);
            addAndMakeVisible (level);
            level.setSliderStyle (juce::Slider::LinearHorizontal);
            level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
            level.setRange (-30.0, -3.0, 1.0);
            level.setValue (-12.0, juce::dontSendNotification);
            level.setTextValueSuffix (" dBFS");
            addAndMakeVisible (name);
            name.setText ("My Room", false);
            addAndMakeVisible (capture);
            capture.setButtonText ("Capture");
            capture.setComponentID ("capture.start");
            capture.onClick = [this] { if (run != nullptr) stopByUser(); else start(); };      // Capture becomes Stop while sweeping
            status.setJustificationType (juce::Justification::topLeft);
            status.setFont (font (12.5f));
            status.setColour (juce::Label::textColourId, colours::text);
            status.setText ("Place the loudspeaker(s) where the sound source would be and the microphones where the listener would be. "
                            "Quiet room, sweep loud enough to stand well above the noise without distortion. The longer the sweep, "
                            "the lower the noise in the response.", juce::dontSendNotification);
            addAndMakeVisible (status);
            startTimer (100);
        }

        ~SpaceCapturePanel() override { stop(); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 10);
            auto line = [&r] (int h) { auto x = r.removeFromTop (h); r.removeFromTop (6); return x; };
            heading.setBounds (line (20));
            auto row = line (24); srcL.setBounds (row.removeFromLeft (130)); source.setBounds (row);
            row = line (24); micLL.setBounds (row.removeFromLeft (130)); micL.setBounds (row);
            row = line (24); micRL.setBounds (row.removeFromLeft (130)); micR.setBounds (row);
            row = line (24); sweepL.setBounds (row.removeFromLeft (130)); sweepLen.setBounds (row.removeFromLeft (100)); row.removeFromLeft (10); level.setBounds (row);
            row = line (24); tailL.setBounds (row.removeFromLeft (130)); tailLen.setBounds (row.removeFromLeft (100));
            row = line (24); nameL.setBounds (row.removeFromLeft (130)); name.setBounds (row.removeFromLeft (220)); row.removeFromLeft (10); capture.setBounds (row.removeFromLeft (120));
            status.setBounds (r);
        }

    private:
        te::Engine& engine;
        juce::Label heading, srcL, micLL, micRL, sweepL, tailL, nameL, status;
        juce::ComboBox source, micL, micR, sweepLen, tailLen;
        tonkori::ui::FineSlider level;
        juce::TextEditor name;
        juce::TextButton capture;
        juce::String shown;

        std::unique_ptr<acoustics::PlayRecord> run;
        acoustics::Sweep sweep;
        std::vector<int> pass;                 // the speakers, one sweep each (active output indexes)
        size_t passIndex = 0;
        std::vector<std::vector<double>> irs; // in order: speaker 1 to mics, speaker 2 to mics
        int tailSamples = 0, micCount = 0;

        juce::AudioIODevice* device() { return engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }

        void timerCallback() override
        {
            auto* d = device();
            const juce::String sig = d != nullptr ? d->getName() + d->getInputChannelNames().joinIntoString (",") + d->getOutputChannelNames().joinIntoString (",") : juce::String();
            if (sig != shown)
            {
                shown = sig;
                source.clear (juce::dontSendNotification); micL.clear (juce::dontSendNotification); micR.clear (juce::dontSendNotification);
                if (d != nullptr)
                {
                    const auto outs = d->getOutputChannelNames(), ins = d->getInputChannelNames();
                    for (int i = 0; i < outs.size(); ++i) source.addItem ("One speaker: " + outs[i], i + 1);
                    for (int i = 0; i + 1 < outs.size(); i += 2) source.addItem ("True stereo: " + outs[i] + " then " + outs[i + 1], 1000 + i + 1);
                    micL.addItemList (ins, 1);
                    micR.addItem ("None (mono)", 9999);
                    micR.addItemList (ins, 1);
                    source.setSelectedId (1, juce::dontSendNotification);
                    micL.setSelectedId (1, juce::dontSendNotification);
                    micR.setSelectedId (ins.size() > 1 ? 2 : 9999, juce::dontSendNotification);
                }
            }
            step();
        }

        void start()
        {
            auto* d = device();
            if (run != nullptr) return;
            if (d == nullptr || ! d->isOpen()) return say ("No audio device is open.");
            const int srcId = source.getSelectedId();
            std::vector<int> speakers;
            if (srcId >= 1000) { speakers = { srcId - 1001, srcId - 1000 }; } else if (srcId > 0) speakers = { srcId - 1 };
            pass.clear();
            for (int hw : speakers)
            {
                const int o = acoustics::activeIndex (d->getActiveOutputChannels(), hw);
                if (o < 0) return say ("A loudspeaker output is off: turn it on under Settings > Audio.");
                pass.push_back (o);
            }
            std::vector<int> mics;
            for (auto* c : { &micL, &micR })
                if (c->getSelectedId() > 0 && c->getSelectedId() != 9999)
                {
                    const int i = acoustics::activeIndex (d->getActiveInputChannels(), c->getSelectedId() - 1);
                    if (i < 0) return say ("A microphone input is off: turn it on under Settings > Audio.");
                    mics.push_back (i);
                }
            if (pass.empty() || mics.empty()) return say ("Choose the loudspeaker(s) and at least one microphone.");
            micCount = (int) mics.size();
            const double secs[] { 5, 10, 20 }, tails[] { 2, 4, 8, 12 };
            sweep = acoustics::makeSweep (d->getCurrentSampleRate(), secs[juce::jlimit (0, 2, sweepLen.getSelectedId() - 1)],
                                          std::pow (10.0, level.getValue() / 20.0), 15.0);
            tailSamples = (int) (d->getCurrentSampleRate() * tails[juce::jlimit (0, 3, tailLen.getSelectedId() - 1)]);
            irs.clear();
            passIndex = 0;
            micsUsed = mics;
            beginPass();
        }

        std::vector<int> micsUsed;

        void beginPass()
        {
            std::vector<float> sig (sweep.signal.begin(), sweep.signal.end());
            run = std::make_unique<acoustics::PlayRecord> (std::vector<int> { pass[passIndex] }, micsUsed, std::move (sig),
                                                            (int) sweep.signal.size() + tailSamples + (int) (sweep.rate * 0.5), false);
            engine.getDeviceManager().deviceManager.addAudioCallback (run.get());
            capture.setButtonText ("Stop");
            grabKeyboardFocus();
        }

        void stopByUser()
        {
            stop();
            say ("Capture stopped. Nothing was saved.");
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::escapeKey && run != nullptr) { stopByUser(); return true; }
            return false;
        }

        void step()
        {
            if (run == nullptr) return;
            say ("Sweep " + juce::String ((int) passIndex + 1) + " of " + juce::String ((int) pass.size()) + ": "
                 + juce::String (juce::roundToInt (run->progress() * 100)) + " %");
            if (! run->isDone()) return;
            engine.getDeviceManager().deviceManager.removeAudioCallback (run.get());
            for (int m = 0; m < micCount; ++m)
            {
                float top = 0;
                for (auto x : run->recording ((size_t) m)) top = juce::jmax (top, std::abs (x));
                if (top < 1.0e-4f) { run.reset(); capture.setButtonText ("Capture"); return say ("A microphone heard nothing: check its input, phantom power and gain."); }
                irs.push_back (acoustics::deconvolve (sweep, run->recording ((size_t) m), tailSamples + (int) (sweep.rate * 0.5)));
            }
            run.reset();
            if (++passIndex < pass.size()) { beginPass(); return; }
            capture.setButtonText ("Capture");
            save();
        }

        void stop()
        {
            if (run != nullptr) engine.getDeviceManager().deviceManager.removeAudioCallback (run.get());
            run.reset();
            capture.setButtonText ("Capture");
        }

        void save()
        {
            // channels: one speaker -> 1 or 2 (the microphones); true stereo -> LL, LR, RL, RR
            std::vector<std::vector<double>> ch = irs;
            if (pass.size() == 2 && micCount == 1) ch = { irs[0], irs[0], irs[1], irs[1] };       // one mic: each side heard the same
            const int n = ch.empty() ? 0 : (int) ch[0].size();
            double peak = 0;
            for (auto& c : ch) for (auto v : c) peak = juce::jmax (peak, std::abs (v));
            juce::AudioBuffer<float> b ((int) ch.size(), n);
            for (size_t c = 0; c < ch.size(); ++c)
                for (int i = 0; i < n; ++i) b.setSample ((int) c, i, (float) (ch[c][(size_t) i] * 0.5 / juce::jmax (1e-12, peak)));
            auto folder = fx::spaceLibraryFolder();
            folder.createDirectory();
            auto f = folder.getNonexistentChildFile (juce::File::createLegalFileName (name.getText().trim().isEmpty() ? juce::String ("Space") : name.getText().trim()), ".wav", false);
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
            juce::WavAudioFormat wav;
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (sweep.rate).withNumChannels ((int) ch.size()).withBitsPerSample (32)
                            .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            auto w = wav.createWriterFor (os, opts);
            const bool ok = w != nullptr && w->writeFromAudioSampleBuffer (b, 0, n);
            w.reset();
            say (ok ? "Saved " + f.getFileName() + " (" + juce::String ((int) ch.size()) + " channels, " + juce::String (n / sweep.rate, 1)
                        + " s) in " + folder.getFullPathName() + ". In the Space processor: Load IR > Library."
                    : "Couldn't write " + f.getFullPathName());
        }

        void say (const juce::String& t) { status.setText (t, juce::dontSendNotification); }
    };
}

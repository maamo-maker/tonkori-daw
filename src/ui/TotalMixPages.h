#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "FrequencyColour.h"
#include "../hw/TotalMixBridge.h"
#include "../hw/RoomCorrection.h"
#include "../engine/ClockWatch.h"
#include "../util/NumberText.h"

/*  The TotalMix FX window's other pages:
      Room             measure the speakers, write the correction into TotalMix's Room EQ, verify;
                       calibrate the listening level and set it per session
      Headphone Mixes  musicians' mixes: DAW sends for playback, TotalMix for their live input
      Clock            the interface's clock against the Mac's */

namespace tonkori::ui
{
    inline void styleLabel (juce::Label& l, bool heading = false, bool dim = false)
    {
        l.setFont (font (heading ? 13.0f : 12.5f, heading));
        l.setColour (juce::Label::textColourId, heading ? colours::text : (dim ? colours::textDim : colours::text));
        l.setJustificationType (juce::Justification::centredLeft);
        l.setMinimumHorizontalScale (1.0f);
    }

    //==============================================================================
    /** Frequency response curves on a log axis. */
    class ResponseGraph : public juce::Component
    {
    public:
        struct Curve { std::vector<double> f, db; juce::Colour colour; bool dashed = false; float width = 1.5f; juce::String name; };
        std::vector<Curve> curves;
        double lo = 20, hi = 20000, dbMin = -24, dbMax = 18, bandLo = 0, bandHi = 0;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (colours::bg);
            g.fillRoundedRectangle (r, 4.0f);
            auto x = [&] (double f) { return r.getX() + (float) (std::log (f / lo) / std::log (hi / lo)) * r.getWidth(); };
            auto y = [&] (double db) { return r.getBottom() - (float) ((juce::jlimit (dbMin, dbMax, db) - dbMin) / (dbMax - dbMin)) * r.getHeight(); };
            if (bandHi > bandLo)
            {
                g.setColour (colours::accent.withAlpha (0.07f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (bandLo), r.getY(), x (bandHi), r.getBottom()));
            }
            g.setFont (font (10.5f));
            for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
            {
                g.setColour (colours::line);
                g.drawVerticalLine ((int) x (f), r.getY(), r.getBottom());
                g.setColour (colours::textFaint);
                g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x (f) + 2, (int) r.getBottom() - 14, 30, 12, juce::Justification::left);
            }
            for (double d = std::ceil (dbMin / 6) * 6; d <= dbMax; d += 6)
            {
                g.setColour (d == 0 ? colours::lineStrong : colours::line);
                g.drawHorizontalLine ((int) y (d), r.getX(), r.getRight());
                g.setColour (colours::textFaint);
                g.drawText (juce::String ((int) d), (int) r.getX() + 2, (int) y (d) - 12, 30, 12, juce::Justification::left);
            }
            spectral::key (g, r.withTop (r.getBottom() - 2.5f).reduced (4.0f, 0.0f), spectral::octaves (r.getX(), r.getRight(), lo, hi, colours::bg, 1.0f));
            float legendY = r.getY() + 4;
            for (auto& c : curves)
            {
                if (c.f.size() < 2) continue;
                juce::Path p;
                bool started = false;
                for (size_t i = 0; i < c.f.size() && i < c.db.size(); ++i)
                {
                    if (c.f[i] < lo || c.f[i] > hi || ! std::isfinite (c.db[i])) continue;     // a NaN would make the rasteriser run away
                    const auto pt = juce::Point<float> (x (c.f[i]), y (c.db[i]));
                    if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt);
                }
                g.setColour (c.colour);
                if (c.dashed)
                {
                    juce::Path d;
                    const float dash[] { 5.0f, 4.0f };
                    juce::PathStrokeType (c.width).createDashedStroke (d, p, dash, 2);
                    g.fillPath (d);
                }
                else g.strokePath (p, juce::PathStrokeType (c.width));
                if (c.name.isNotEmpty())
                {
                    g.fillRect (r.getRight() - 150.0f, legendY + 5, 14.0f, 2.0f);
                    g.setColour (colours::textDim);
                    g.drawText (c.name, (int) r.getRight() - 132, (int) legendY, 128, 12, juce::Justification::left);
                    legendY += 13;
                }
            }
        }
    };

    //==============================================================================
    class RoomPage : public juce::Component, private juce::Timer
    {
    public:
        RoomPage (hw::TotalMixBridge& b, te::Engine& e, std::function<te::Edit*()> currentEdit)
            : bridge (b), engine (e), edit (std::move (currentEdit))
        {
            for (auto* l : { &hMeasure, &hLevel }) { styleLabel (*l, true); addAndMakeVisible (*l); }
            hMeasure.setText ("Room correction (TotalMix FX Room EQ)", juce::dontSendNotification);
            hLevel.setText ("Listening level", juce::dontSendNotification);
            for (auto* l : { &micL, &spkL, &levelL, &upToL, &boostL, &refL, &readsL, &sessionL })
            { styleLabel (*l, false, true); addAndMakeVisible (*l); }
            micL.setText ("Microphone", juce::dontSendNotification);
            spkL.setText ("Speakers (DAW out)", juce::dontSendNotification);
            levelL.setText ("Sweep", juce::dontSendNotification);
            upToL.setText ("Correct up to", juce::dontSendNotification);
            boostL.setText ("Max boost", juce::dontSendNotification);
            refL.setText ("Reference (dB SPL, C, slow)", juce::dontSendNotification);
            readsL.setText ("Meter reads", juce::dontSendNotification);
            sessionL.setText ("This session listens at", juce::dontSendNotification);
            for (auto* l : { &result, &levelStatus })
            {
                styleLabel (*l);
                l->setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (*l);
            }
            addAndMakeVisible (graph);

            for (auto* c : { &mic, &speakers, &upTo, &boost, &reference, &listen }) addAndMakeVisible (*c);
            upTo.addItemList ({ "200 Hz", "300 Hz", "500 Hz", "1 kHz", "20 kHz (full range)" }, 1);
            upTo.setSelectedId (3, juce::dontSendNotification);
            boost.addItemList ({ "0 dB", "+3 dB", "+6 dB" }, 1);
            boost.setSelectedId (2, juce::dontSendNotification);
            upTo.onChange = boost.onChange = [this] { refit(); };
            addAndMakeVisible (house);
            house.setButtonText ("House curve (+2 dB at 20 Hz)");
            house.setToggleState (true, juce::dontSendNotification);
            house.onClick = [this] { refit(); };
            addAndMakeVisible (sweepLevel);
            sweepLevel.setSliderStyle (juce::Slider::LinearHorizontal);
            sweepLevel.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
            sweepLevel.setRange (-36.0, -6.0, 1.0);
            sweepLevel.setValue (-18.0, juce::dontSendNotification);
            sweepLevel.setTextValueSuffix (" dBFS");

            auto button = [this] (juce::TextButton& bt, const juce::String& text, const juce::String& id, std::function<void()> f)
            {
                bt.setButtonText (text);
                bt.setComponentID (id);
                bt.onClick = std::move (f);
                addAndMakeVisible (bt);
            };
            // the button that starts a measurement stops it (Esc too): its sweeps are loud
            button (measure, "Measure Speakers", "room.measure", [this] { if (stage != Stage::idle) stopByUser(); else startMeasure (false); });
            button (write, "Write to Room EQ", "room.write", [this] { writeCorrection(); });
            button (verify, "Measure Again", "room.verify", [this] { if (stage != Stage::idle) stopByUser(); else startMeasure (true); });
            button (onOff, "Room EQ On", "room.onoff", [this] { toggleRoomEq(); });
            button (putBack, "Put Back Previous", "room.putback", [this] { putBackPrevious(); });
            onOff.setClickingTogglesState (false);

            reference.addItemList ({ "79", "82", "83", "85" }, 1);
            reference.setSelectedId (3, juce::dontSendNotification);
            button (noiseL, "Pink Noise Left", "level.noiseL", [this] { toggleNoise (0); });
            button (noiseR, "Pink Noise Right", "level.noiseR", [this] { toggleNoise (1); });
            addAndMakeVisible (reads);
            reads.setInputRestrictions (6, "0123456789.");
            reads.setFont (mono (12.5f));
            button (calibrate, "Calibrate", "level.calibrate", [this] { doCalibrate(); });
            listen.addItem ("Leave Main Out as it is", 1);
            const double offs[] { 0, -3, -6, -10, -14, -20 };
            for (int i = 0; i < 6; ++i)
                listen.addItem (i == 0 ? juce::String ("The reference") : tonkori::numbers::upTo (offs[i], 1) + " dB from the reference", i + 2);
            listen.onChange = [this, offs]
            {
                const int id = listen.getSelectedId();
                if (id <= 1) bridge.setSessionListenLevel (std::nullopt);
                else
                {
                    bridge.setSessionListenLevel (offs[id - 2]);
                    bridge.applyListenLevel (offs[id - 2]);
                }
            };

            result.setText ("Place the measurement microphone at the listening position, pointing up, and raise its preamp until a "
                            "sweep peaks around -12 dBFS. Each speaker is measured on its own. TotalMix FX's own Room EQ is switched "
                            "off while the bare room is measured, and back on after.", juce::dontSendNotification);
            result.setColour (juce::Label::textColourId, colours::textDim);
            startTimer (100);
        }

        ~RoomPage() override { stopNoise(); cancelMeasure(); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 8);
            auto line = [&r] (int h) { auto x = r.removeFromTop (h); r.removeFromTop (4); return x; };
            hMeasure.setBounds (line (20));
            auto row = line (24);
            micL.setBounds (row.removeFromLeft (76)); mic.setBounds (row.removeFromLeft (170)); row.removeFromLeft (10);
            spkL.setBounds (row.removeFromLeft (118)); speakers.setBounds (row.removeFromLeft (150)); row.removeFromLeft (10);
            levelL.setBounds (row.removeFromLeft (44)); sweepLevel.setBounds (row);
            row = line (24);
            upToL.setBounds (row.removeFromLeft (86)); upTo.setBounds (row.removeFromLeft (150)); row.removeFromLeft (10);
            boostL.setBounds (row.removeFromLeft (70)); boost.setBounds (row.removeFromLeft (80)); row.removeFromLeft (10);
            house.setBounds (row);
            row = line (26);
            for (auto* b : { &measure, &write, &verify, &onOff, &putBack }) { b->setBounds (row.removeFromLeft (124)); row.removeFromLeft (6); }
            graph.setBounds (line (juce::jmax (150, r.getHeight() - 210)));
            result.setBounds (line (66));
            r.removeFromTop (4);
            hLevel.setBounds (line (20));
            row = line (24);
            refL.setBounds (row.removeFromLeft (170)); reference.setBounds (row.removeFromLeft (64)); row.removeFromLeft (10);
            noiseL.setBounds (row.removeFromLeft (120)); row.removeFromLeft (6); noiseR.setBounds (row.removeFromLeft (124));
            row = line (24);
            readsL.setBounds (row.removeFromLeft (80)); reads.setBounds (row.removeFromLeft (64)); row.removeFromLeft (8);
            calibrate.setBounds (row.removeFromLeft (90)); row.removeFromLeft (14);
            sessionL.setBounds (row.removeFromLeft (150)); listen.setBounds (row);
            levelStatus.setBounds (r);
        }

        /** Tests and the robot: a finished measurement's speakers. */
        const room::Speaker* measured (int side) const { return has[side] ? &raw[(size_t) side] : nullptr; }

    private:
        hw::TotalMixBridge& bridge;
        te::Engine& engine;
        std::function<te::Edit*()> edit;

        juce::Label hMeasure, hLevel, micL, spkL, levelL, upToL, boostL, refL, readsL, sessionL, result, levelStatus;
        juce::ComboBox mic, speakers, upTo, boost, reference, listen;
        juce::ToggleButton house;
        tonkori::ui::FineSlider sweepLevel;
        juce::TextButton measure, write, verify, onOff, putBack, noiseL, noiseR, calibrate;
        juce::TextEditor reads;
        ResponseGraph graph;
        juce::String devicesShown;

        std::array<room::Speaker, 2> raw, after;
        std::array<bool, 2> has { false, false }, hasAfter { false, false };
        room::Alignment alignment;

        // a measurement in progress
        enum class Stage { idle, settle, sweep };
        Stage stage = Stage::idle;
        int side = 0;
        bool verifying = false;
        juce::uint32 stageStart = 0;
        std::unique_ptr<acoustics::PlayRecord> run;
        acoustics::Sweep sweep;
        std::vector<rme::bitexact::Change> roomOff;      // Room EQ switched off for the bare room; put back after
        std::unique_ptr<acoustics::PlayRecord> noise;
        int noiseSide = -1;

        juce::AudioIODevice* device() { return engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }
        int mainOut() const { return bridge.client.model().controlRoom ("mainout"); }

        room::Target target() const
        {
            room::Target t;
            const double ups[] { 200, 300, 500, 1000, 20000 };
            t.highFreq = ups[juce::jlimit (0, 4, upTo.getSelectedId() - 1)];
            const double boosts[] { 0, 3, 6 };
            t.maxBoostDb = boosts[juce::jlimit (0, 2, boost.getSelectedId() - 1)];
            t.houseCurve = house.getToggleState();
            return t;
        }

        void say (const juce::String& t, juce::Colour c = colours::text)
        {
            result.setText (t, juce::dontSendNotification);
            result.setColour (juce::Label::textColourId, c);
        }

        void refreshDevices()
        {
            auto* d = device();
            const juce::String sig = d != nullptr ? d->getName() + d->getInputChannelNames().joinIntoString (",") + d->getOutputChannelNames().joinIntoString (",") : juce::String();
            if (sig == devicesShown) return;
            devicesShown = sig;
            const int m = mic.getSelectedId(), s = speakers.getSelectedId();
            mic.clear (juce::dontSendNotification);
            speakers.clear (juce::dontSendNotification);
            if (d == nullptr) return;
            mic.addItemList (d->getInputChannelNames(), 1);
            auto outs = d->getOutputChannelNames();
            for (int i = 0; i + 1 < outs.size(); i += 2) speakers.addItem (outs[i] + " / " + outs[i + 1], i + 1);
            mic.setSelectedId (m > 0 && m <= mic.getNumItems() ? m : 1, juce::dontSendNotification);
            speakers.setSelectedId (s > 0 ? s : 1, juce::dontSendNotification);
        }

        void timerCallback() override
        {
            refreshDevices();
            step();
            const bool live = bridge.client.isAnswering() && bridge.client.hasFullState();
            const int mo = mainOut();
            const bool roomEq = live && mo >= 0 && room::hasRoomEq (bridge.client.model(), mo);
            measure.setEnabled (stage == Stage::idle);
            verify.setEnabled (stage == Stage::idle && roomEq);
            write.setEnabled (stage == Stage::idle && roomEq && (has[0] || has[1]));
            onOff.setEnabled (stage == Stage::idle && roomEq);
            putBack.setEnabled (stage == Stage::idle && live && ! bridge.roomEqBackup().isVoid());
            if (roomEq) onOff.setButtonText (bridge.client.model().number (room::roomEq (mo, "enable"), 0) > 0.5 ? "Room EQ: On" : "Room EQ: Off");
            refreshLevel();
        }

        //==============================================================================
        void startMeasure (bool afterCorrection)
        {
            auto* d = device();
            if (d == nullptr || ! d->isOpen()) return say ("No audio device is open.", colours::warn);
            if (mic.getSelectedId() <= 0 || speakers.getSelectedId() <= 0) return say ("Choose the microphone input and the speakers' output.", colours::warn);
            stopNoise();
            if (auto* e = edit ? edit() : nullptr) e->getTransport().stop (false, false);
            verifying = afterCorrection;
            side = 0;
            const auto& m = bridge.client.model();
            const int mo = mainOut();
            roomOff.clear();
            if (! verifying && mo >= 0 && bridge.client.isAnswering())
                for (int ch : { mo, mo + 1 })
                    for (auto& c : room::enable (m, ch, false)) { roomOff.push_back (c); bridge.client.send (c.address, c.value); }
            // from 10 Hz: the band edge's effects stay below the 20 Hz the correction starts at
            sweep = acoustics::makeSweep (d->getCurrentSampleRate(), 3.0, std::pow (10.0, sweepLevel.getValue() / 20.0), 10.0);
            if (afterCorrection) hasAfter = { false, false }; else has = { false, false };
            stage = Stage::settle;
            stageStart = juce::Time::getMillisecondCounter();
            say (juce::String (verifying ? "Measuring with the correction" : "Measuring the bare room") + ": left speaker...  (Stop or Esc to stop)");
            showRunning (true);
            startTimer (30);
        }

        /** While measuring, the button that started it reads Stop and the other waits. */
        void showRunning (bool running)
        {
            auto& started = verifying ? verify : measure;
            auto& other = verifying ? measure : verify;
            started.setButtonText (running ? "Stop" : (verifying ? "Measure Again" : "Measure Speakers"));
            other.setEnabled (! running);
            if (running) grabKeyboardFocus();
        }

        void stopByUser()
        {
            cancelMeasure();
            say ("Measurement stopped. Nothing was changed in TotalMix.", colours::textDim);
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::escapeKey && stage != Stage::idle) { stopByUser(); return true; }
            return false;
        }

        void step()
        {
            const auto now = juce::Time::getMillisecondCounter();
            if (stage == Stage::settle && now - stageStart > 400)
            {
                auto* d = device();
                if (d == nullptr) return cancelMeasure();
                const int outHw = speakers.getSelectedId() - 1 + side, inHw = mic.getSelectedId() - 1;
                const int o = acoustics::activeIndex (d->getActiveOutputChannels(), outHw);
                const int i = acoustics::activeIndex (d->getActiveInputChannels(), inHw);
                if (o < 0 || i < 0)
                {
                    cancelMeasure();
                    return say ("That " + juce::String (o < 0 ? "output" : "microphone input") + " channel is off: turn it on under Settings > Audio.", colours::warn);
                }
                std::vector<float> sig (sweep.signal.begin(), sweep.signal.end());
                run = std::make_unique<acoustics::PlayRecord> (std::vector<int> { o }, i, std::move (sig),
                                                                (int) (sweep.signal.size() + d->getCurrentSampleRate() * 1.5), false);
                engine.getDeviceManager().deviceManager.addAudioCallback (run.get());
                stage = Stage::sweep;
                stageStart = now;
            }
            else if (stage == Stage::sweep && run != nullptr)
            {
                const float peak = run->takeInputPeak();
                juce::ignoreUnused (peak);
                if (run->isDone() || now - stageStart > 12000)
                {
                    engine.getDeviceManager().deviceManager.removeAudioCallback (run.get());
                    if (! run->isDone()) { cancelMeasure(); return say ("The audio device stopped; measurement cancelled.", colours::warn); }
                    float top = 0;
                    for (auto x : run->recording()) top = juce::jmax (top, std::abs (x));
                    if (top < 1.0e-4f)
                    {
                        cancelMeasure();
                        return say ("The microphone heard nothing: check its input channel, phantom power and preamp gain.", colours::warn);
                    }
                    auto sp = room::analyse (sweep, run->recording());
                    if (verifying) { after[(size_t) side] = sp; hasAfter[(size_t) side] = true; }
                    else           { raw[(size_t) side] = sp; has[(size_t) side] = true; }
                    run.reset();
                    if (side == 0)
                    {
                        side = 1;
                        stage = Stage::settle;
                        stageStart = now;
                        say (juce::String (verifying ? "Measuring with the correction" : "Measuring the bare room") + ": right speaker...");
                        return;
                    }
                    juce::String clipNote = top > 0.99f ? " The microphone clipped: lower its gain or the sweep level and measure again." : juce::String();
                    finishMeasure (clipNote);
                }
            }
        }

        void cancelMeasure()
        {
            if (run != nullptr) engine.getDeviceManager().deviceManager.removeAudioCallback (run.get());
            run.reset();
            for (auto it = roomOff.rbegin(); it != roomOff.rend(); ++it) bridge.client.send (it->address, it->previous);
            roomOff.clear();
            stage = Stage::idle;
            showRunning (false);
            startTimer (100);
        }

        void finishMeasure (const juce::String& note)
        {
            for (auto it = roomOff.rbegin(); it != roomOff.rend(); ++it) bridge.client.send (it->address, it->previous);
            roomOff.clear();
            stage = Stage::idle;
            showRunning (false);
            startTimer (100);
            if (verifying) showVerified (note); else refit (note);
        }

        void refit (const juce::String& note = {})
        {
            if (! has[0] && ! has[1]) return;
            const auto t = target();
            const double rate = sweep.rate;
            for (int s = 0; s < 2; ++s) if (has[(size_t) s]) raw[(size_t) s].fitted = room::fit (raw[(size_t) s].response, t, rate);
            if (has[0] && has[1]) alignment = room::align (raw[0], raw[1]);
            juce::String text;
            const char* names[] { "Left", "Right" };
            for (int s = 0; s < 2; ++s)
            {
                if (! has[(size_t) s]) continue;
                auto& f = raw[(size_t) s].fitted;
                text << names[s] << ": " << (int) f.peaks.size() << " band" << (f.peaks.size() == 1 ? "" : "s") << ", largest deviation "
                     << juce::String (f.maxBefore, 1) << " dB to " << juce::String (f.maxAfter, 1) << " dB (RMS "
                     << juce::String (f.rmsBefore, 1) << " to " << juce::String (f.rmsAfter, 1) << " dB) up to "
                     << juce::String (t.highFreq >= 1000 ? tonkori::numbers::upTo (t.highFreq / 1000.0, 1) + " kHz" : tonkori::numbers::upTo (t.highFreq, 1) + " Hz") << ".\n";
            }
            if (has[0] && has[1])
            {
                text << "Arrival: left " << juce::String (raw[0].arrivalMs, 2) << " ms, right " << juce::String (raw[1].arrivalMs, 2) << " ms";
                if (alignment.delayMs[0] > 0) text << ": left delayed " << juce::String (alignment.delayMs[0], 2) << " ms";
                if (alignment.delayMs[1] > 0) text << ": right delayed " << juce::String (alignment.delayMs[1], 2) << " ms";
                text << ". Level: ";
                if (alignment.trimDb[0] < 0) text << "left " << juce::String (alignment.trimDb[0], 1) << " dB.";
                else if (alignment.trimDb[1] < 0) text << "right " << juce::String (alignment.trimDb[1], 1) << " dB.";
                else text << "matched.";
            }
            if (! room::hasRoomEq (bridge.client.model(), juce::jmax (0, mainOut())))
                text << "\nTotalMix FX reports no Room EQ for Main Out (connect, or this interface doesn't have it): the correction is shown, not written.";
            say (text + note, note.isEmpty() ? colours::text : colours::warn);
            updateGraph();
        }

        void showVerified (const juce::String& note)
        {
            juce::String text;
            const char* names[] { "Left", "Right" };
            const auto t = target();
            for (int s = 0; s < 2; ++s)
            {
                if (! hasAfter[(size_t) s]) continue;
                // the measured result against the target, over the corrected range, on the level the fit used
                const double off = has[(size_t) s] ? raw[(size_t) s].fitted.offsetDb : after[(size_t) s].response.average (t.lowFreq, t.highFreq);
                double mx = 0, ss = 0; int n = 0;
                for (size_t i = 0; i < after[(size_t) s].response.freq.size(); ++i)
                {
                    const double f = after[(size_t) s].response.freq[i];
                    if (f < t.lowFreq || f > t.highFreq) continue;
                    const double dv = after[(size_t) s].response.db[i] - off - room::targetDb (t, f);
                    mx = juce::jmax (mx, std::abs (dv)); ss += dv * dv; ++n;
                }
                text << names[s] << " measured with the correction: largest deviation " << juce::String (mx, 1) << " dB (RMS "
                     << juce::String (std::sqrt (ss / juce::jmax (1, n)), 1) << " dB).";
                if (has[(size_t) s]) text << " Before: " << juce::String (raw[(size_t) s].fitted.maxBefore, 1) << " dB.";
                text << "\n";
            }
            if (hasAfter[0] && hasAfter[1])
                text << "Arrival now: left " << juce::String (after[0].arrivalMs, 2) << " ms, right " << juce::String (after[1].arrivalMs, 2) << " ms (difference "
                     << juce::String (std::abs (after[0].arrivalMs - after[1].arrivalMs), 2) << " ms).";
            say (text + note, colours::play);
            updateGraph();
        }

        void updateGraph()
        {
            const auto t = target();
            graph.curves.clear();
            graph.bandLo = t.lowFreq;
            graph.bandHi = t.highFreq;
            const juce::Colour cols[] { juce::Colour (0xff5b8def), juce::Colour (0xff4fb6a5) };
            const char* names[] { "Left", "Right" };
            double ref = 0;
            if (has[0]) ref = raw[0].fitted.offsetDb; else if (has[1]) ref = raw[1].fitted.offsetDb;
            for (int s = 0; s < 2; ++s)
            {
                if (has[(size_t) s])
                {
                    auto& sp = raw[(size_t) s];
                    ResponseGraph::Curve c { sp.response.freq, {}, cols[s].withAlpha (0.55f), false, 1.2f, juce::String (names[s]) + " measured" };
                    for (auto v : sp.response.db) c.db.push_back (v - ref);
                    graph.curves.push_back (c);
                    ResponseGraph::Curve p { sp.response.freq, {}, cols[s], true, 1.6f, juce::String (names[s]) + " corrected (predicted)" };
                    for (auto f : sp.response.freq) p.db.push_back (room::predictedDb (sp.response, sp.fitted, f, sweep.rate) - ref);
                    graph.curves.push_back (p);
                }
                if (hasAfter[(size_t) s])
                {
                    auto& sp = after[(size_t) s];
                    ResponseGraph::Curve c { sp.response.freq, {}, cols[s].brighter (0.5f), false, 2.0f, juce::String (names[s]) + " measured after" };
                    for (auto v : sp.response.db) c.db.push_back (v - ref);
                    graph.curves.push_back (c);
                }
            }
            ResponseGraph::Curve tg { acoustics::Spectrum::grid(), {}, colours::textFaint, true, 1.0f, "Target" };
            for (auto f : tg.f) tg.db.push_back (room::targetDb (t, f));
            graph.curves.push_back (tg);
            graph.repaint();
        }

        //==============================================================================
        void writeCorrection()
        {
            const auto& m = bridge.client.model();
            const int mo = mainOut();
            if (mo < 0) return say ("TotalMix FX has no Main Out assigned.", colours::warn);
            std::vector<room::Change> all;
            juce::String why;
            for (int s = 0; s < 2; ++s)
            {
                if (! has[(size_t) s]) continue;
                const bool both = has[0] && has[1];
                auto c = room::plan (m, mo + s, raw[(size_t) s].fitted, both ? alignment.delayMs[s] : 0.0, both ? alignment.trimDb[s] : 0.0, why);
                if (why.isNotEmpty()) return say (why, colours::warn);
                all.insert (all.end(), c.begin(), c.end());
            }
            auto* o = new juce::DynamicObject();
            for (int ch : { mo, mo + 1 })
            {
                const auto snapshot = room::snapshot (m, ch);           // held: the object lives as long as this var
                if (auto* snap = snapshot.getDynamicObject())
                    for (auto& p : snap->getProperties()) o->setProperty (p.name, p.value);
            }
            bridge.keepRoomEqBackup (juce::var (o));
            for (auto& c : all) bridge.client.send (c.address, c.value);
            say ("Written to TotalMix FX's Room EQ on " + m.channelName ("output", mo) + " (" + juce::String ((int) all.size())
                 + " settings). Measure Again to see the result at the microphone.", colours::play);
        }

        void toggleRoomEq()
        {
            const auto& m = bridge.client.model();
            const int mo = mainOut();
            const bool on = m.number (room::roomEq (mo, "enable"), 0) > 0.5;
            for (int ch : { mo, mo + 1 })
                for (auto& c : room::enable (m, ch, ! on)) bridge.client.send (c.address, c.value);
        }

        void putBackPrevious()
        {
            auto backup = bridge.roomEqBackup();
            if (auto* o = backup.getDynamicObject())
            {
                for (auto& p : o->getProperties()) bridge.client.send (p.name.toString(), p.value);
                bridge.clearRoomEqBackup();
                say ("TotalMix FX's Room EQ is back to what it was before the first correction written from here.");
            }
        }

        //==============================================================================
        void toggleNoise (int s)
        {
            const bool same = noise != nullptr && noiseSide == s;
            stopNoise();
            if (same) return;
            auto* d = device();
            if (d == nullptr || speakers.getSelectedId() <= 0) return;
            const int o = acoustics::activeIndex (d->getActiveOutputChannels(), speakers.getSelectedId() - 1 + s);
            if (o < 0) return;
            // band-limited pink noise (500 Hz - 2 kHz, as SMPTE RP 200 uses), -20 dBFS RMS: a seamless loop
            auto sig = acoustics::pinkNoise (1 << 17, d->getCurrentSampleRate(), 500.0, 2000.0, -20.0);
            noise = std::make_unique<acoustics::PlayRecord> (std::vector<int> { o }, -1, std::move (sig), 0, true);
            engine.getDeviceManager().deviceManager.addAudioCallback (noise.get());
            noiseSide = s;
            (s == 0 ? noiseL : noiseR).setButtonText (s == 0 ? "Stop (Left)" : "Stop (Right)");
        }

        void stopNoise()
        {
            if (noise != nullptr) engine.getDeviceManager().deviceManager.removeAudioCallback (noise.get());
            noise.reset();
            noiseSide = -1;
            noiseL.setButtonText ("Pink Noise Left");
            noiseR.setButtonText ("Pink Noise Right");
        }

        void doCalibrate()
        {
            const double reading = reads.getText().getDoubleValue();
            const double ref = reference.getText().getDoubleValue();
            if (reading < 40.0 || reading > 130.0) return;
            if (! bridge.calibrate (reading, ref))
            {
                levelStatus.setText ("Connect to TotalMix FX first: calibration sets its Main Out level.", juce::dontSendNotification);
                return;
            }
            reads.clear();
        }

        void refreshLevel()
        {
            juce::String t;
            if (! bridge.isCalibrated())
                t = "Not calibrated. Play the noise on one speaker, hold an SPL meter (C weighting, slow) at the listening position, "
                    "type what it reads and click Calibrate: Main Out is set so that this noise reads the reference.";
            else
            {
                t << "Calibrated: Main Out at " << juce::String (bridge.calibratedMainDb(), 1) << " dB plays -20 dBFS RMS pink noise at "
                  << tonkori::numbers::whole (bridge.calibratedSpl()) << " dB SPL per speaker.";
                if (bridge.client.isAnswering() && bridge.mainOut() >= 0)
                {
                    const double off = bridge.listeningOffsetNow();
                    t << " Now: " << (std::abs (off) < 0.05 ? juce::String ("the reference") : juce::String (off, 1) + " dB from it")
                      << " (" << juce::String (bridge.calibratedSpl() + off, 1) << " dB SPL for that noise).";
                }
            }
            if (levelStatus.getText() != t) levelStatus.setText (t, juce::dontSendNotification);
            const double offs[] { 0, -3, -6, -10, -14, -20 };
            int id = 1;
            if (bridge.sessionHasListenLevel())
                for (int i = 0; i < 6; ++i) if (std::abs (bridge.sessionListenLevel() - offs[i]) < 0.01) id = i + 2;
            listen.setSelectedId (id, juce::dontSendNotification);
            listen.setEnabled (bridge.isCalibrated() && edit && edit() != nullptr);
            calibrate.setEnabled (bridge.client.isAnswering());
        }
    };

    //==============================================================================
    class CuePage : public juce::Component, private juce::Timer
    {
    public:
        CuePage (hw::TotalMixBridge& b, std::function<te::Edit*()> currentEdit) : bridge (b), edit (std::move (currentEdit))
        {
            styleLabel (heading, true);
            heading.setText ("Headphone mixes", juce::dontSendNotification);
            addAndMakeVisible (heading);
            styleLabel (help, false, true);
            help.setJustificationType (juce::Justification::topLeft);
            help.setText ("Each mix is a bus (Cue: name) with a pre-fader send from every track, set in the mixer like any send. "
                          "The bus plays on the DAW output of the same number as the musician's TotalMix output, so the playback "
                          "reaches their headphones through TotalMix. A musician's armed input is mixed into the same TotalMix "
                          "submix at that track's send level (plus the bus fader): heard live, without the DAW's latency. "
                          "Everything is part of the session and comes back with it.", juce::dontSendNotification);
            addAndMakeVisible (help);
            addAndMakeVisible (add);
            add.setButtonText ("New Headphone Mix...");
            add.setComponentID ("cue.new");
            add.onClick = [this] { askNew(); };
            startTimer (250);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 8);
            heading.setBounds (r.removeFromTop (20));
            r.removeFromTop (4);
            help.setBounds (r.removeFromTop (80));
            r.removeFromTop (6);
            add.setBounds (r.removeFromTop (26).removeFromLeft (200));
            r.removeFromTop (8);
            for (auto& row : rows)
            {
                auto x = r.removeFromTop (24);
                r.removeFromTop (4);
                row->name.setBounds (x.removeFromLeft (170));
                row->out.setBounds (x.removeFromLeft (200)); x.removeFromLeft (10);
                row->feed.setBounds (x);
                auto y = r.removeFromTop (20);
                r.removeFromTop (8);
                y.removeFromLeft (170);
                row->live.setBounds (y);
            }
        }

        /** Robot: a new mix without the dialog. */
        void createForTest (const juce::String& name, int out) { bridge.createCue (name, out); refreshRows(); }

    private:
        hw::TotalMixBridge& bridge;
        std::function<te::Edit*()> edit;
        juce::Label heading, help;
        juce::TextButton add;
        struct Row
        {
            juce::Label name, feed, live;
            juce::ComboBox out;
            te::Selectable::WeakRef bus;           // (not held: this window outlives sessions, a bus must not outlive its own)
        };
        std::vector<std::unique_ptr<Row>> rows;
        juce::String shown;

        void timerCallback() override { refreshRows(); }

        void refreshRows()
        {
            const auto& m = bridge.client.model();
            const auto cues = bridge.cues();
            juce::String sig;
            for (auto& c : cues) sig << c.bus->getName() << c.totalMixOut << ":" << c.dawPair << ";";
            sig << m.numChannels ("output");
            if (sig != shown)
            {
                shown = sig;
                rows.clear();
                for (auto& c : cues)
                {
                    auto r = std::make_unique<Row>();
                    r->bus = c.bus;
                    styleLabel (r->name, true);
                    r->name.setText (c.bus->getName(), juce::dontSendNotification);
                    styleLabel (r->feed, false, true);
                    styleLabel (r->live);
                    const int n = juce::jmax (m.numChannels ("output"), c.totalMixOut + 2);
                    for (int ch = 0; ch < n; ++ch)
                        if (m.pairLeft ("output", ch) == ch) r->out.addItem ("TotalMix: " + m.channelName ("output", ch), ch + 1);
                    r->out.setSelectedId (c.totalMixOut + 1, juce::dontSendNotification);
                    auto* raw = r.get();
                    r->out.onChange = [this, raw]
                    {
                        if (auto* t = dynamic_cast<te::AudioTrack*> (raw->bus.get())) bridge.setCueOutput (*t, raw->out.getSelectedId() - 1);
                    };
                    for (auto* comp : std::initializer_list<juce::Component*> { &r->name, &r->out, &r->feed, &r->live }) addAndMakeVisible (*comp);
                    rows.push_back (std::move (r));
                }
                resized();
            }
            const auto nodes = bridge.cueNodes();
            for (size_t i = 0; i < rows.size() && i < cues.size(); ++i)
            {
                auto& c = cues[i];
                rows[i]->feed.setText (c.dawPair >= 0 ? "DAW playback on output " + juce::String (c.dawPair + 1) + "/" + juce::String (c.dawPair + 2)
                                                      : juce::String ("The bus isn't on a hardware output: set its output to the musician's pair."),
                                       juce::dontSendNotification);
                juce::StringArray lv;
                for (auto& nd : nodes)
                    if (nd.output == c.totalMixOut && nd.bus == "in")
                        lv.add (m.channelName ("input", nd.source) + (nd.db <= -64.9 ? juce::String (" off") : " at " + juce::String (nd.db, 1) + " dB"));
                rows[i]->live.setText (! bridge.client.isAnswering() ? juce::String ("TotalMix FX not connected: playback only.")
                                       : lv.isEmpty() ? juce::String ("No armed input in this mix right now.")
                                                      : "Live through TotalMix: " + lv.joinIntoString (", "), juce::dontSendNotification);
            }
        }

        void askNew()
        {
            const auto& m = bridge.client.model();
            auto* aw = new juce::AlertWindow ("New Headphone Mix", "A mix for one musician (or a group sharing headphones).", juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", "Singer", "Name");
            juce::StringArray outs;
            std::vector<int> chans;
            for (int ch = 0; ch < juce::jmax (m.numChannels ("output"), 8); ++ch)
                if (m.pairLeft ("output", ch) == ch)
                {
                    outs.add (m.channelName ("output", ch));
                    chans.push_back (ch);
                }
            aw->addComboBox ("out", outs, "Their headphones (TotalMix output)");
            if (auto* cb = aw->getComboBoxComponent ("out"))
            {
                const int ph = m.controlRoom ("phones1");
                for (size_t i = 0; i < chans.size(); ++i) if (chans[i] == ph) cb->setSelectedItemIndex ((int) i, juce::dontSendNotification);
            }
            aw->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            tonkori::ui::focusField (*aw, "name");
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, chans, safe = juce::Component::SafePointer<CuePage> (this)] (int r)
            {
                if (safe == nullptr || r != 1) return;
                const int idx = aw->getComboBoxComponent ("out")->getSelectedItemIndex();
                if (idx >= 0 && idx < (int) chans.size())
                {
                    bridge.createCue (aw->getTextEditorContents ("name").trim().isEmpty() ? juce::String ("Mix") : aw->getTextEditorContents ("name").trim(),
                                      chans[(size_t) idx]);
                    if (! bridge.lastCueWithoutSend.isEmpty())
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Headphone mix",
                            "No send could go on " + bridge.lastCueWithoutSend.joinIntoString (", ")
                            + ": each of those tracks already holds as many plug-ins as a track can. Take one off and add the send from its mixer strip.");
                }
                refreshRows();
            }), true);
        }
    };

    //==============================================================================
    class ClockPage : public juce::Component, private juce::Timer
    {
    public:
        explicit ClockPage (audio::ClockWatch& w) : watch (w)
        {
            styleLabel (heading, true);
            heading.setText ("Clock watch", juce::dontSendNotification);
            addAndMakeVisible (heading);
            styleLabel (status);
            status.setFont (font (14.0f));
            status.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (status);
            styleLabel (help, false, true);
            help.setJustificationType (juce::Justification::topLeft);
            help.setText ("The interface's sample clock is timed against this Mac's clock, continuously, from the time stamps Core Audio puts on every "
                          "buffer. Two free-running crystals differ by tens of ppm, so up to 200 ppm is normal. More means the interface follows an "
                          "external clock running at the wrong speed; percent means its master is at another rate; interruptions mean it lost "
                          "lock (or the computer couldn't keep up). TotalMix FX doesn't report the clock source over OSC: check it in its "
                          "Settings if this page warns. Recording while the clock is not steady shows a warning.", juce::dontSendNotification);
            addAndMakeVisible (help);
            startTimer (1000);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 8);
            heading.setBounds (r.removeFromTop (20));
            r.removeFromTop (6);
            status.setBounds (r.removeFromTop (64));
            r.removeFromTop (6);
            history = r.removeFromTop (160);
            r.removeFromTop (8);
            help.setBounds (r.removeFromTop (110));
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (colours::bg);
            g.fillRoundedRectangle (history.toFloat(), 4.0f);
            if (ppm.size() < 2) return;
            // ppm over the last minutes, +-250 ppm full scale, the 200 ppm band marked
            auto r = history.toFloat().reduced (4);
            auto y = [&r] (double p) { return r.getCentreY() - (float) (juce::jlimit (-250.0, 250.0, p) / 250.0) * r.getHeight() * 0.5f; };
            g.setColour (colours::line);
            g.drawHorizontalLine ((int) y (0), r.getX(), r.getRight());
            g.setColour (colours::warn.withAlpha (0.3f));
            g.drawHorizontalLine ((int) y (200), r.getX(), r.getRight());
            g.drawHorizontalLine ((int) y (-200), r.getX(), r.getRight());
            juce::Path p;
            for (size_t i = 0; i < ppm.size(); ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / (float) (maxPoints - 1);
                if (i == 0) p.startNewSubPath (x, y (ppm[i])); else p.lineTo (x, y (ppm[i]));
            }
            g.setColour (colours::accent);
            g.strokePath (p, juce::PathStrokeType (1.5f));
            g.setColour (colours::textFaint);
            g.setFont (font (10.5f));
            g.drawText ("ppm against this Mac, last " + juce::String (maxPoints / 60) + " minutes (+-250 full scale)", history.reduced (6, 4), juce::Justification::topLeft);
        }

    private:
        audio::ClockWatch& watch;
        juce::Label heading, status, help;
        juce::Rectangle<int> history;
        std::vector<double> ppm;
        static constexpr size_t maxPoints = 600;

        void timerCallback() override
        {
            const auto s = watch.analyse();
            status.setText (s.text(), juce::dontSendNotification);
            status.setColour (juce::Label::textColourId, s.isProblem() ? colours::warn : (s.kind == audio::ClockWatch::Status::Kind::ok ? colours::play : colours::text));
            if (s.kind == audio::ClockWatch::Status::Kind::ok || s.isProblem())
            {
                ppm.push_back (s.ppm);
                if (ppm.size() > maxPoints) ppm.erase (ppm.begin());
            }
            repaint (history);
        }
    };
}

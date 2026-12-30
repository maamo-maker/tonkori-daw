#pragma once
// The clip launcher and its pads, at work whether or not the window is open: what a press does, and the lights.
// The pads show the part of the grid the window shows: its first track and first scene are theirs too.

#include "../midi/LaunchPads.h"
#include "SlotRecorder.h"

namespace tonkori::launcher
{
    /** Presses a slot, as a click does: launches its clip; an empty slot of an armed track records; one that records stops. */
    inline juce::Result pressSlot (te::AudioTrack& t, int scene, SlotRecorder* recorder, double bars)
    {
        auto* s = slot (t, scene);
        if (s == nullptr) return juce::Result::ok();
        if (recorder != nullptr && recorder->stateOf (s->itemID) != SlotRecorder::State::none) { recorder->stop (s->itemID); return juce::Result::ok(); }
        if (s->getClip() != nullptr) { launchSlot (t, scene); return juce::Result::ok(); }
        if (recorder != nullptr && ! armedInputs (t).empty()) return recorder->record (t, scene, bars);
        // an empty slot of a track that isn't armed: the track stops there, as an empty slot in a scene stops it
        const auto at = nextLaunch (t.edit);
        stopTrack (t, at ? std::optional<te::MonotonicBeat> (at->monotonic) : std::nullopt);
        return juce::Result::ok();
    }

    inline pads::Shown shownIn (te::AudioTrack& t, int scene, const SlotRecorder* recorder)
    {
        auto* s = slot (t, scene);
        if (s == nullptr) return pads::Shown::empty;
        if (recorder != nullptr)
            switch (recorder->stateOf (s->itemID))
            {
                case SlotRecorder::State::waiting: case SlotRecorder::State::ending: return pads::Shown::waiting;
                case SlotRecorder::State::recording: return pads::Shown::recording;
                case SlotRecorder::State::none: break;
            }
        switch (slotState (t, scene))
        {
            case 1: return pads::Shown::stopped;
            case 2: case 4: return pads::Shown::waiting;
            case 3: return pads::Shown::playing;
            default: break;
        }
        return armedInputs (t).empty() ? pads::Shown::empty : pads::Shown::readyToRecord;
    }

    class PadLauncher : private juce::Timer
    {
    public:
        PadLauncher (std::function<te::Edit*()> e, std::function<SlotRecorder*()> r) : getEdit (std::move (e)), getRecorder (std::move (r))
        {
            pads.onPad = [this] (int c, int row)
            {
                if (auto* t = trackAt (c)) report (pressSlot (*t, firstScene + row, getRecorder(), recordBars));
            };
            pads.onScene = [this] (int s) { if (auto* ed = getEdit()) launchScene (*ed, firstScene + s); };
            pads.onStopAll = [this] { if (auto* ed = getEdit()) stopAll (*ed); };
            pads.onChange = [this] { settingsChanged(); };
        }
        ~PadLauncher() override { stopTimer(); dark(); }

        pads::LaunchPads pads;
        int firstTrack = 0, firstScene = 0;
        double recordBars = 0.0;                             // how long a slot records: 0 until it is stopped
        std::function<void (const juce::String&)> tell;      // why something could not be done
        std::function<void()> onChange;                      // the pads or their settings changed: kept, and shown
        std::function<void (const juce::MidiMessage&)> send; // the lights go here (the self-test); otherwise to the output of the pads' name

        void report (const juce::Result& r) { if (r.failed() && tell) tell (r.getErrorMessage()); }

        te::AudioTrack* trackAt (int column) const
        {
            auto* ed = getEdit();
            if (ed == nullptr) return nullptr;
            const auto tracks = gridTracks (*ed);
            return juce::isPositiveAndBelow (firstTrack + column, tracks.size()) ? tracks[firstTrack + column] : nullptr;
        }

        /** The lights are brought up to date (15 times a second while the pads are on). */
        void light()
        {
            const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
            for (auto& m : pads.lightsFor ([this] (int c, int r) { auto* t = trackAt (c); return t != nullptr ? shownIn (*t, firstScene + r, getRecorder()) : tonkori::pads::Shown::empty; }, blink))
                if (send) send (m); else if (output != nullptr) output->sendMessageNow (m);
        }

    private:
        std::function<te::Edit*()> getEdit;
        std::function<SlotRecorder*()> getRecorder;
        std::unique_ptr<juce::MidiOutput> output;
        juce::String outputFor;

        void settingsChanged()
        {
            const auto& l = pads.getLayout();
            const bool wanted = pads.isOn() && l.isSet() && l.lights != tonkori::pads::Lights::off;
            if (! wanted) dark();
            if (wanted && (output == nullptr || outputFor != l.input))
            {
                output = nullptr;
                outputFor = l.input;
                for (auto& d : juce::MidiOutput::getAvailableDevices()) if (d.name == l.input) { output = juce::MidiOutput::openDevice (d.identifier); break; }
            }
            pads.lightsUnknown();
            if (wanted) startTimerHz (15); else stopTimer();
            if (onChange) onChange();
        }

        void dark()
        {
            const auto& l = pads.getLayout();
            if (output != nullptr && l.isSet() && ! l.first.controller)
                for (int r = 0; r < l.rows; ++r) for (int c = 0; c < l.columns; ++c) output->sendMessageNow (juce::MidiMessage::noteOn (l.first.channel, l.keyOf (c, r).number, (juce::uint8) 0));
            output = nullptr;
            outputFor.clear();
        }

        void timerCallback() override { light(); }
    };
}

#pragma once

#include <JuceHeader.h>
#include <atomic>

namespace te = tracktion;

/*  MIDI beat clock out (MIDI 1.0: Timing Clock, Start, Continue, Stop and Song Position Pointer).

    - 24 clocks per quarter note, each placed at its own time on the session's tempo map (tempo changes, ramps and
      any meter: a quarter note is a quarter note, so a 6/8 bar carries 72 clocks).
    - On play: Song Position (in sixteenths, the next sixteenth at or after the play position), then Start when that
      is the top of the session or Continue otherwise; the first clock falls on that sixteenth. On stop: Stop. A jump
      while playing (a loop going round, a locate) is Stop, Song Position, Continue, as the spec asks: Song
      Position is only sent while stopped.
    - Scrubbing counts as stopped. Positions past Song Position's end (16383 sixteenths, 1024 bars of 4/4) are sent
      as 16383.
    - The offset sends everything early by that much, for gear that answers late (Settings > MIDI Clock Out).
    - Engine patch 0018 calls clockSource for each block of each output sending clock. Its messages carry the edit
      time they are due at, so the engine's MIDI dispatcher (a 1 ms timer) sends each at its own time; the engine's
      own generator gave a block's clocks one time, the block's start. */

namespace tonkori::sync::clock
{
    /** The offset, in seconds, every output sends its clock early by. */
    inline std::atomic<double>& offsetSeconds() { static std::atomic<double> o { 0.0 }; return o; }

    /** One block of clock for one output. Times are edit times in seconds; emit (message, time it is due). */
    template <typename Emit>
    void block (te::MidiOutputDevice::ClockState& st, bool isPlaying, double start, double end, double offset,
                const te::TempoSequence& tempo, Emit&& emit)
    {
        if (! isPlaying)
        {
            if (st.playing) emit (juce::MidiMessage::midiStop(), start);
            st.playing = false;
            return;
        }

        const double t0 = start + offset, t1 = end + offset;
        auto pos = te::createPosition (tempo);

        if (st.playing && std::abs (t0 - st.lastEnd) > 1.0e-6)
        {
            emit (juce::MidiMessage::midiStop(), start);         // a jump: Song Position is only sent while stopped
            st.playing = false;
        }

        if (! st.playing)
        {
            pos.set (te::TimePosition::fromSeconds (std::max (0.0, t0)));
            const double q0 = pos.getPPQTime();
            const double sixteenth = std::max (0.0, std::ceil (q0 * 4.0 - 1.0e-9));
            const int spp = (int) std::min (16383.0, sixteenth);
            emit (juce::MidiMessage::songPositionPointer (spp), start);
            emit (spp == 0 ? juce::MidiMessage::midiStart() : juce::MidiMessage::midiContinue(), start);
            st.nextTick = sixteenth * 6.0;
            st.playing = true;
        }

        for (;;)
        {
            pos.setPPQTime (st.nextTick / 24.0);
            const double at = pos.getTime().inSeconds();
            if (at >= t1) break;
            emit (juce::MidiMessage::midiClock(), std::max (start, at - offset));
            st.nextTick += 1.0;
        }
        st.lastEnd = t1;
    }

    /** The engine's hook (patch 0018), on the audio thread. */
    inline void clockSource (te::MidiOutputDevice& device, te::Edit& edit, bool isPlaying, bool isScrubbing, te::TimeRange editTime,
                             te::MidiMessageArray& out, te::MidiOutputDevice::ClockState& st)
    {
        const double delay = device.getDeviceDelay().inSeconds();
        block (st, isPlaying && ! isScrubbing, editTime.getStart().inSeconds(), editTime.getEnd().inSeconds(),
               offsetSeconds().load (std::memory_order_relaxed), edit.tempoSequence,
               [&out, delay] (const juce::MidiMessage& m, double at) { out.addMidiMessage (m, at + delay, {}); });
    }

    //==============================================================================
    /** The outputs sending clock and the offset, kept in the app's settings and applied to the engine's devices. */
    struct Settings
    {
        juce::StringArray outputs;    // MIDI output names
        double offsetMs = 0.0;

        static Settings load (juce::PropertiesFile& props)
        {
            Settings s;
            s.outputs = juce::StringArray::fromLines (props.getValue ("tkMidiClockOutputs"));
            s.outputs.removeEmptyStrings();
            s.offsetMs = juce::jlimit (-50.0, 200.0, props.getDoubleValue ("tkMidiClockOffsetMs", 0.0));
            return s;
        }

        void save (juce::PropertiesFile& props) const
        {
            props.setValue ("tkMidiClockOutputs", outputs.joinIntoString ("\n"));
            props.setValue ("tkMidiClockOffsetMs", offsetMs);
            props.saveIfNeeded();
        }

        /** Installs the clock source and turns clock on for the chosen outputs (enabling them) and off for the rest. */
        void apply (te::Engine& engine) const
        {
            te::MidiOutputDevice::clockSource().store (&clockSource, std::memory_order_release);
            offsetSeconds().store (offsetMs / 1000.0);
            auto& dm = engine.getDeviceManager();
            for (int i = dm.getNumMidiOutDevices(); --i >= 0;)
                if (auto* mo = dm.getMidiOutDevice (i))
                {
                    const bool on = outputs.contains (mo->getName());
                    if (on && ! mo->isEnabled()) mo->setEnabled (true);
                    if (mo->isSendingClock() != on) mo->setSendingClock (on);
                }
        }
    };
}

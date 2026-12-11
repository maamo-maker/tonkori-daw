#pragma once

#include <JuceHeader.h>
#include <atomic>
#include "Mtc.h"
#include "../engine/Ltc.h"

namespace te = tracktion;

/*  The current session's timecode (rate and start), readable on the audio thread, and the MIDI
    timecode the engine sends from it (engine patch 0007 calls mtcSource for each block of each
    MIDI output sending timecode). */

namespace tonkori::sync
{
    struct SessionClock
    {
        std::atomic<int> rateIndex { tc::r25 };
        std::atomic<double> startSeconds { 0.0 };

        static SessionClock& get() { static SessionClock c; return c; }
    };

    /** LTC can carry 24, 25, 30 (drop or not) and their 1000/1001 rates; higher rates go as their
        half or quarter, as with MTC. */
    inline ltc::Rate ltcRateFor (int sessionRateIndex)
    {
        switch (mtcFormatFor (sessionRateIndex).rateIndex)
        {
            case tc::r23976:   return ltc::Rate::fps23976;
            case tc::r24:      return ltc::Rate::fps24;
            case tc::r25:      return ltc::Rate::fps25;
            case tc::r2997ndf: return ltc::Rate::fps2997ndf;
            case tc::r2997df:  return ltc::Rate::fps2997df;
            case tc::r30df:    return ltc::Rate::fps30df;
            default:           return ltc::Rate::fps30;
        }
    }

    /** MIDI timecode for one block (audio thread): quarter frames while playing; a full frame when
        it stops and whenever the stopped position moves. Times in 'out' are seconds from the block's start. */
    /** One block of MTC for one output. The output's own state says whether it was playing and where it parked: a full
        frame goes out once when it stops and once at each place it is moved to. (The state used to be found in a table
        by the address of the output's message list. A list made afresh for each block, as the self-test's are, could
        land at a new address each time, and the table's eight places were never given back: outputs rebuilt often
        enough came to share one, and repeated or missed their full frames.) */
    /** 'stampOrigin' is the time a message at the block's start carries: 0 by default (seconds from the block's start),
        the block's own start in the session for the engine (see mtcSource). */
    inline void mtcForBlock (bool isPlaying, bool isScrubbing, double editStart, double editEnd, te::MidiMessageArray& out,
                             te::MidiOutputDevice::TimecodeState& state, double stampOrigin = 0.0)
    {
        auto& clock = SessionClock::get();
        const auto f = mtcFormatFor (clock.rateIndex.load (std::memory_order_relaxed));
        const double start = clock.startSeconds.load (std::memory_order_relaxed);
        const double t0 = editStart + start, t1 = editEnd + start;

        auto* s = &state;

        if (isPlaying && ! isScrubbing)
        {
            s->playing = true;
            s->parked = -1.0;
            quarterFrames (f, t0, t1, [&] (const juce::MidiMessage& m, double t) { out.addMidiMessage (m, stampOrigin + std::max (0.0, t - t0), {}); });
            return;
        }
        const double frame = 1.0 / f.rate().fps();
        if (s->playing || std::abs (t0 - s->parked) > frame * 0.5)
        {
            out.addMidiMessage (fullFrame (f, t0), stampOrigin, {});
            s->playing = false;
            s->parked = t0;
        }
    }

    /** The engine's hook (patch 0007). Each message carries its own time in the session: the engine's MIDI dispatcher
        holds a message until the session reaches its time, so stamped from the block's start (a time long past) a
        block's quarter frames all went out at once, at the block's start. */
    inline void mtcSource (te::Edit&, bool isPlaying, bool isScrubbing, te::TimeRange editTime, te::MidiMessageArray& out,
                           te::MidiOutputDevice::TimecodeState& state)
    {
        mtcForBlock (isPlaying, isScrubbing, editTime.getStart().inSeconds(), editTime.getEnd().inSeconds(), out, state,
                     editTime.getStart().inSeconds());
    }
}

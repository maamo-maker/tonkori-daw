#pragma once

#include <JuceHeader.h>
#include "../model/Timecode.h"

/*  MIDI timecode (MTC) and MIDI Machine Control (MMC).

    MTC has four frame types: 24, 25, 30 drop and 30. 23.976 and 29.97 travel as 24 and 30 frame
    numbers at their own speed (the type can't tell them apart, so the receiver takes the session's
    rate when it matches), and rates above 30 travel as their half or quarter (50 as 25, 59.94 as
    29.97, 120 as 30), as editing systems and synchronisers do.

    Quarter-frame messages: eight per two frames, piece n sent n quarter frames after the start of
    the frame they describe (pieces 0-1 frames, 2-3 seconds, 4-5 minutes, 6-7 hours and the type).
    All eight carry the same frame, so the time a receiver assembles is right across minute and
    hour boundaries. Times here are seconds on the timecode clock: 0 is 00:00:00:00, and a
    session's position is that minus its start timecode. */

namespace tonkori::sync
{
    struct MtcFormat
    {
        int rateIndex = tc::r25;            // the rate MTC frames are counted in (30 fps or less)
        int type = 1;                       // 0: 24, 1: 25, 2: 30 drop, 3: 30
        const tc::Rate& rate() const { return tc::rate (rateIndex); }
    };

    inline int typeOf (const tc::Rate& r)
    {
        if (r.nominal == 24) return 0;
        if (r.nominal == 25) return 1;
        return r.drop ? 2 : 3;
    }

    /** The MTC form of a session rate. */
    inline MtcFormat mtcFormatFor (int sessionRateIndex)
    {
        static const int base[tc::numRates] {
            tc::r23976, tc::r24, tc::r25, tc::r2997ndf, tc::r2997df, tc::r30, tc::r30df,   // as they are
            tc::r23976, tc::r24, tc::r25,                                                     // 47.952, 48, 50
            tc::r2997ndf, tc::r2997df, tc::r30, tc::r30df,                                    // 59.94, 59.94 drop, 60, 60 drop
            tc::r25,                                                                          // 100
            tc::r2997ndf, tc::r2997df, tc::r30, tc::r30df };                                  // 119.88, 119.88 drop, 120, 120 drop
        MtcFormat f;
        f.rateIndex = base[juce::jlimit (0, (int) tc::numRates - 1, sessionRateIndex)];
        f.type = typeOf (f.rate());
        return f;
    }

    /** The rate an incoming MTC type is read in: the session's MTC rate when the type matches (so
        23.976 and 29.97 sessions read at their speed), else the type's own. */
    inline int rateForType (int type, int sessionRateIndex)
    {
        const auto f = mtcFormatFor (sessionRateIndex);
        if (f.type == type) return f.rateIndex;
        switch (type)
        {
            case 0:  return tc::r24;
            case 1:  return tc::r25;
            case 2:  return tc::r2997df;      // "30 drop" is 29.97 drop-frame in practice
            default: return tc::r30;
        }
    }

    //==============================================================================
    /** Quarter-frame messages due in [t0, t1) on the timecode clock: calls out (message, time). */
    template <typename Fn>
    void quarterFrames (const MtcFormat& f, double t0, double t1, Fn&& out)
    {
        const auto& r = f.rate();
        const double qps = r.fps() * 4.0;
        for (auto q = juce::jmax ((juce::int64) 0, (juce::int64) std::ceil (t0 * qps - 1.0e-7)); (double) q / qps < t1; ++q)
        {
            const int piece = (int) (q & 7);
            const auto x = tc::fieldsFromFrames ((q >> 3) * 2, r);     // the frame the cycle describes
            const int h = x.h % 24;
            int v = 0;
            switch (piece)
            {
                case 0: v = x.f & 15; break;
                case 1: v = x.f >> 4; break;
                case 2: v = x.s & 15; break;
                case 3: v = x.s >> 4; break;
                case 4: v = x.m & 15; break;
                case 5: v = x.m >> 4; break;
                case 6: v = h & 15; break;
                default: v = ((h >> 4) & 1) | (f.type << 1); break;
            }
            out (juce::MidiMessage::quarterFrame (piece, v), (double) q / qps);
        }
    }

    /** A full-frame message (sent on locate and stop): the frame at tcSeconds. */
    inline juce::MidiMessage fullFrame (const MtcFormat& f, double tcSeconds)
    {
        const auto x = tc::fieldsFromFrames (juce::jmax ((juce::int64) 0, tc::framesFromSeconds (tcSeconds, f.rate())), f.rate());
        const juce::uint8 d[] { 0xF0, 0x7F, 0x7F, 0x01, 0x01, (juce::uint8) ((f.type << 5) | (x.h % 24)), (juce::uint8) x.m,
                                (juce::uint8) x.s, (juce::uint8) x.f, 0xF7 };
        return juce::MidiMessage (d, (int) sizeof (d));
    }

    //==============================================================================
    /** Reads MTC. Feed every message with its arrival time; onReading reports where the timecode is:
        on every quarter frame once a full set has been read (running), and on full-frame messages
        (parked). A gap or a jump in the pieces starts over. */
    class MtcReader
    {
    public:
        struct Reading
        {
            double tcSeconds = 0;       // where the timecode was at 'at'
            double at = 0;
            bool running = false;       // quarter frames moving forward
            int type = -1;
            int rateIndex = tc::r25;    // what it was read in
        };

        std::function<void (const Reading&)> onReading;
        int sessionRateIndex = tc::r25;

        void reset() { have = 0; last = -1; synced = false; }

        void handle (const juce::MidiMessage& m, double at)
        {
            if (m.isQuarterFrame()) quarter (m.getQuarterFrameSequenceNumber(), m.getQuarterFrameValue(), at);
            else if (isFullFrame (m)) full (m.getRawData(), at);
        }

        static bool isFullFrame (const juce::MidiMessage& m)
        {
            const auto* d = m.getRawData();
            return m.getRawDataSize() == 10 && d[0] == 0xF0 && d[1] == 0x7F && d[3] == 0x01 && d[4] == 0x01 && d[9] == 0xF7;
        }

    private:
        int nib[8] {};
        int have = 0, last = -1;
        bool synced = false;
        juce::int64 cycle = 0;          // the frame the current cycle describes
        int type = -1;

        void quarter (int piece, int value, double at)
        {
            const bool next = last >= 0 && piece == (last + 1) % 8;
            if (! next)
            {
                // a lost message, reverse motion or a fresh start: collect a full set from piece 0
                have = 0;
                synced = false;
                if (piece != 0) { last = -1; return; }
            }
            last = piece;
            nib[piece] = value & 15;
            have |= 1 << piece;

            if (synced && piece == 0) cycle += 2;
            if (piece == 7 && have == 0xFF)
            {
                type = (nib[7] >> 1) & 3;
                tc::Fields x;
                x.f = nib[0] | ((nib[1] & 1) << 4);
                x.s = nib[2] | ((nib[3] & 3) << 4);
                x.m = nib[4] | ((nib[5] & 3) << 4);
                x.h = nib[6] | ((nib[7] & 1) << 4);
                rateIndex = rateForType (type, sessionRateIndex);
                cycle = tc::framesFromFields (x, tc::rate (rateIndex));
                synced = true;
                have = 0;
            }
            if (synced && onReading != nullptr)
            {
                const auto& r = tc::rate (rateIndex);
                onReading ({ tc::secondsFromFrames (cycle, r) + piece / (4.0 * r.fps()), at, true, type, rateIndex });
            }
        }

        void full (const juce::uint8* d, double at)
        {
            reset();
            type = (d[5] >> 5) & 3;
            rateIndex = rateForType (type, sessionRateIndex);
            const tc::Fields x { d[5] & 31, d[6] & 63, d[7] & 63, d[8] & 31, false };
            if (onReading != nullptr)
                onReading ({ tc::secondsFromFrames (tc::framesFromFields (x, tc::rate (rateIndex)), tc::rate (rateIndex)), at, false, type, rateIndex });
        }

        int rateIndex = tc::r25;
    };

    //==============================================================================
    namespace mmc
    {
        enum Command { stop = 0x01, play = 0x02, deferredPlay = 0x03, fastForward = 0x04, rewind = 0x05, recordStrobe = 0x06,
                       recordExit = 0x07, recordPause = 0x08, pause = 0x09, locate = 0x44 };

        constexpr int allCall = 0x7F;

        inline juce::MidiMessage command (int deviceId, Command c)
        {
            const juce::uint8 d[] { 0xF0, 0x7F, (juce::uint8) (deviceId & 0x7F), 0x06, (juce::uint8) c, 0xF7 };
            return juce::MidiMessage (d, (int) sizeof (d));
        }

        /** Locate to tcSeconds (timecode clock), with the frame's hundredths. */
        inline juce::MidiMessage locateTo (int deviceId, const MtcFormat& f, double tcSeconds)
        {
            const auto& r = f.rate();
            const double frames = juce::jmax (0.0, tcSeconds * r.fps());
            const auto whole = (juce::int64) std::floor (frames + 1.0e-7);
            const auto x = tc::fieldsFromFrames (whole, r);
            const int sub = juce::jlimit (0, 99, (int) std::floor ((frames - (double) whole) * 100.0));
            const juce::uint8 d[] { 0xF0, 0x7F, (juce::uint8) (deviceId & 0x7F), 0x06, 0x44, 0x06, 0x01,
                                    (juce::uint8) ((f.type << 5) | (x.h % 24)), (juce::uint8) x.m, (juce::uint8) x.s, (juce::uint8) x.f,
                                    (juce::uint8) sub, 0xF7 };
            return juce::MidiMessage (d, (int) sizeof (d));
        }

        struct Message
        {
            bool ok = false;
            int deviceId = 0;
            int command = 0;
            double tcSeconds = 0;       // for locate
        };

        /** An MMC command or locate, if m is one. */
        inline Message parse (const juce::MidiMessage& m, int sessionRateIndex)
        {
            Message r;
            const auto* d = m.getRawData();
            const int n = m.getRawDataSize();
            if (n < 6 || d[0] != 0xF0 || d[1] != 0x7F || d[3] != 0x06 || d[n - 1] != 0xF7) return r;
            r.deviceId = d[2];
            r.command = d[4];
            if (r.command == locate)
            {
                if (n < 13 || d[5] != 0x06 || d[6] != 0x01) return r;
                const int type = (d[7] >> 5) & 3;
                const auto& rate = tc::rate (rateForType (type, sessionRateIndex));
                const tc::Fields x { d[7] & 31, d[8] & 63, d[9] & 63, d[10] & 31, false };
                r.tcSeconds = tc::secondsFromFrames (tc::framesFromFields (x, rate), rate) + (d[11] & 127) / 100.0 / rate.fps();
            }
            r.ok = true;
            return r;
        }
    }
}

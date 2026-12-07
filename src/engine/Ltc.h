#pragma once

#include <JuceHeader.h>
#include <cmath>

/*  SMPTE / EBU linear timecode (SMPTE ST 12-1): frame words, biphase-mark encoding locked to a
    time position (stateless, so it follows locates and loops exactly), drop-frame counting for
    29.97, and a decoder that reads LTC from audio (any speed from about a quarter to four times
    normal, either polarity) for chasing and for checking.

    Frame word bits: 0-3 frame units, 8-9 frame tens, 10 drop frame, 11 colour frame, 16-19 seconds
    units, 24-26 seconds tens, 32-35 minutes units, 40-42 minutes tens, 48-51 hours units, 56-57
    hours tens, the user bits in the groups between, 27/43/58/59 the flags (polarity correction
    is bit 27 at 24/30 fps and bit 59 at 25 fps), 64-79 the sync word 0011 1111 1111 1101. */

namespace tonkori::ltc
{
    // (new rates go at the end: saved generator settings store the index)
    enum class Rate { fps24, fps25, fps2997df, fps2997ndf, fps30, fps23976, fps30df };

    inline double framesPerSecond (Rate r)
    {
        switch (r)
        {
            case Rate::fps24: return 24.0;
            case Rate::fps23976: return 24000.0 / 1001.0;
            case Rate::fps25: return 25.0;
            case Rate::fps2997df: case Rate::fps2997ndf: return 30000.0 / 1001.0;
            case Rate::fps30: case Rate::fps30df: return 30.0;
        }
        return 25.0;
    }

    inline int nominalFps (Rate r) { return (r == Rate::fps24 || r == Rate::fps23976) ? 24 : (r == Rate::fps25 ? 25 : 30); }
    inline bool isDrop (Rate r) { return r == Rate::fps2997df || r == Rate::fps30df; }

    struct Timecode
    {
        int hours = 0, minutes = 0, seconds = 0, frames = 0;
        bool drop = false;
        juce::uint32 userBits = 0;

        juce::String toString() const
        {
            return juce::String::formatted ("%02d:%02d:%02d%c%02d", hours, minutes, seconds, drop ? ';' : ':', frames);
        }

        bool operator== (const Timecode& o) const { return hours == o.hours && minutes == o.minutes && seconds == o.seconds && frames == o.frames; }
    };

    /** Frame count (from 00:00:00:00) to a timecode label (drop-frame aware). */
    inline Timecode fromFrameCount (juce::int64 n, Rate r)
    {
        Timecode t;
        const int fps = nominalFps (r);
        t.drop = isDrop (r);
        if (t.drop)
        {
            // 29.97 DF: frames 0 and 1 are skipped at every minute except each tenth
            const juce::int64 per10 = 17982, perMin = 1798;
            const juce::int64 d = n / per10, m = n % per10;
            n += 18 * d + (m > 1 ? 2 * ((m - 2) / perMin) : 0);
        }
        const juce::int64 perDay = (juce::int64) fps * 86400;
        n = ((n % perDay) + perDay) % perDay;
        t.frames = (int) (n % fps);
        t.seconds = (int) ((n / fps) % 60);
        t.minutes = (int) ((n / (fps * 60)) % 60);
        t.hours = (int) ((n / (fps * 3600)) % 24);
        return t;
    }

    /** Timecode label to a frame count (inverse of fromFrameCount). */
    inline juce::int64 toFrameCount (const Timecode& t, Rate r)
    {
        const int fps = nominalFps (r);
        juce::int64 n = (((juce::int64) t.hours * 60 + t.minutes) * 60 + t.seconds) * fps + t.frames;
        if (isDrop (r))
        {
            const juce::int64 totalMinutes = (juce::int64) t.hours * 60 + t.minutes;
            n -= 2 * (totalMinutes - totalMinutes / 10);
        }
        return n;
    }

    /** The 80-bit frame word for a timecode. */
    inline std::array<bool, 80> encodeFrame (const Timecode& t, Rate r)
    {
        std::array<bool, 80> b {};
        auto put = [&b] (int first, int count, int v) { for (int i = 0; i < count; ++i) b[(size_t) (first + i)] = ((v >> i) & 1) != 0; };
        put (0, 4, t.frames % 10);   put (8, 2, t.frames / 10);
        put (16, 4, t.seconds % 10); put (24, 3, t.seconds / 10);
        put (32, 4, t.minutes % 10); put (40, 3, t.minutes / 10);
        put (48, 4, t.hours % 10);   put (56, 2, t.hours / 10);
        b[10] = isDrop (r);
        const int ubPos[8] { 4, 12, 20, 28, 36, 44, 52, 60 };
        for (int g = 0; g < 8; ++g) put (ubPos[g], 4, (int) ((t.userBits >> (4 * g)) & 15u));
        const int sync[16] { 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1 };
        for (int i = 0; i < 16; ++i) b[(size_t) (64 + i)] = sync[i] != 0;
        // polarity correction: an even number of ones, so every frame starts on the same level
        const int pc = r == Rate::fps25 ? 59 : 27;
        int ones = 0;
        for (int i = 0; i < 80; ++i) if (i != pc && b[(size_t) i]) ++ones;
        b[(size_t) pc] = (ones % 2) != 0;
        return b;
    }

    inline bool decodeFrame (const std::array<bool, 80>& b, Timecode& t)
    {
        auto get = [&b] (int first, int count) { int v = 0; for (int i = 0; i < count; ++i) if (b[(size_t) (first + i)]) v |= 1 << i; return v; };
        t.frames = get (0, 4) + 10 * get (8, 2);
        t.seconds = get (16, 4) + 10 * get (24, 3);
        t.minutes = get (32, 4) + 10 * get (40, 3);
        t.hours = get (48, 4) + 10 * get (56, 2);
        t.drop = b[10];
        t.userBits = 0;
        const int ubPos[8] { 4, 12, 20, 28, 36, 44, 52, 60 };
        for (int g = 0; g < 8; ++g) t.userBits |= (juce::uint32) get (ubPos[g], 4) << (4 * g);
        return t.frames < 30 && t.seconds < 60 && t.minutes < 60 && t.hours < 24;
    }

    //==============================================================================
    /** Generates LTC for a time position. The waveform depends only on the time (seconds since
        timecode 00:00:00:00), so locating, looping and rendering give the same signal. */
    class Encoder
    {
    public:
        void prepare (double sampleRate)
        {
            rate = sampleRate;
            // SMPTE rise time 25-65 us: a one-pole smoothing of about 20 us
            smooth = std::exp (-1.0 / (20e-6 * sampleRate));
            y = 0;
        }

        Rate fpsRate = Rate::fps25;
        juce::uint32 userBits = 0;
        float level = 0.5f;

        /** Fills out with LTC for times start, start + 1/rate, ... */
        void render (float* out, int n, double startSeconds)
        {
            const double fps = framesPerSecond (fpsRate);
            for (int i = 0; i < n; ++i)
            {
                const double t = startSeconds + i / rate;
                const double f = t * fps;
                const auto frame = (juce::int64) std::floor (f);
                if (frame != cachedFrame)
                {
                    auto tc = fromFrameCount (frame, fpsRate);
                    tc.userBits = userBits;
                    bits = encodeFrame (tc, fpsRate);
                    onesBefore[0] = 0;
                    for (int k = 0; k < 80; ++k) onesBefore[(size_t) k + 1] = onesBefore[(size_t) k] + (bits[(size_t) k] ? 1 : 0);
                    cachedFrame = frame;
                }
                const double pos = (f - (double) frame) * 80.0;
                const int k = juce::jlimit (0, 79, (int) pos);
                const bool half = pos - k >= 0.5;
                const int transitions = (k + 1) + onesBefore[(size_t) k] + ((bits[(size_t) k] && half) ? 1 : 0);
                const double target = (transitions % 2 == 0) ? level : -level;
                y = target + (y - target) * smooth;
                out[i] = (float) y;
            }
        }

    private:
        double rate = 48000, smooth = 0, y = 0;
        juce::int64 cachedFrame = std::numeric_limits<juce::int64>::min();
        std::array<bool, 80> bits {};
        std::array<int, 81> onesBefore {};
    };

    //==============================================================================
    /** Reads LTC from audio. Feed samples; when a complete frame has been read, onFrame is called
        with the timecode and the sample index (within the current call) where that frame ended. */
    class Decoder
    {
    public:
        void prepare (double sampleRate)
        {
            rate = sampleRate;
            reset();
        }

        void reset()
        {
            lastSign = 0; sinceEdge = 0; bitLen = rate / (25.0 * 80.0);
            halfPending = false;
            shift.fill (false);
            count = 0;
            hysteresis = 0.02f;
        }

        std::function<void (const Timecode&, int sampleIndex, bool reverse)> onFrame;

        void process (const float* in, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const float x = in[i];
                ++sinceEdge;
                int sign = lastSign;
                if (x > hysteresis) sign = 1;
                else if (x < -hysteresis) sign = -1;
                if (sign == lastSign || lastSign == 0) { lastSign = sign; continue; }
                lastSign = sign;
                const double d = sinceEdge;
                sinceEdge = 0;

                // a half-bit interval is about half the current bit length
                if (d < bitLen * 0.75)
                {
                    if (halfPending) { pushBit (true, i); halfPending = false; }
                    else halfPending = true;
                    bitLen += (2.0 * d - bitLen) * 0.1;
                }
                else
                {
                    if (halfPending) halfPending = false;   // resync: a lone half
                    pushBit (false, i);
                    bitLen += (d - bitLen) * 0.1;
                }
            }
        }

        double bitLengthSamples() const { return bitLen; }

    private:
        double rate = 48000, bitLen = 24;
        int lastSign = 0;
        double sinceEdge = 0;
        bool halfPending = false;
        std::array<bool, 80> shift {};
        int count = 0;
        float hysteresis = 0.02f;

        void pushBit (bool b, int sampleIndex)
        {
            for (int k = 0; k < 79; ++k) shift[(size_t) k] = shift[(size_t) k + 1];
            shift[79] = b;
            ++count;
            static const int sync[16] { 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1 };
            bool fwd = true, rev = true;
            for (int k = 0; k < 16; ++k)
            {
                if ((int) shift[(size_t) (64 + k)] != sync[k]) fwd = false;
                if ((int) shift[(size_t) (15 - k)] != sync[k]) rev = false;
            }
            if (count >= 80 && (fwd || rev))
            {
                std::array<bool, 80> word {};
                for (int k = 0; k < 80; ++k) word[(size_t) k] = fwd ? shift[(size_t) k] : shift[(size_t) (79 - k)];
                Timecode t;
                if (decodeFrame (word, t) && onFrame) onFrame (t, sampleIndex, ! fwd);
                count = 0;
            }
        }
    };
}

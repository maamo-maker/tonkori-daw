#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <chrono>
#include <thread>

/*  A virtual audio interface: runs the engine in real time without hardware (2 in, 2 out).
    Used by the robot test (Tonkori DAW --robot) on machines without a sound card; its inputs
    carry a quiet test tone so meters, recording and input monitoring have something to show. */

namespace tonkori::audio
{
    class VirtualAudioDevice : public juce::AudioIODevice, private juce::Thread
    {
    public:
        /** Replaces the inputs' 440 Hz sine (tests): called on the device thread for each block. */
        static std::function<void (float* const* ins, int numIns, int n, double rate)>& inputSource()
        {
            static std::function<void (float* const*, int, int, double)> f;
            return f;
        }
        static juce::CriticalSection& inputLock() { static juce::CriticalSection c; return c; }
        /** Sees what the device plays (tests: a loopback through a simulated room into the inputs). */
        static std::function<void (const float* const* outs, int numOuts, int n, double rate)>& outputTap()
        {
            static std::function<void (const float* const*, int, int, double)> f;
            return f;
        }

        /** How evenly the blocks came (tests): the latest a block started after its time, in ms, and how many blocks
            started a whole block late or more, since the robot last cleared them. A sound card's blocks come evenly; a
            busy virtual machine's thread can wake late and then run blocks back to back. */
        static std::atomic<double>& worstLateMs() { static std::atomic<double> v { 0.0 }; return v; }
        static std::atomic<int>& lateBlocks() { static std::atomic<int> v { 0 }; return v; }

        /** Tests: the thread wakes up to this many ms late, one time in six, as on a busy machine. */
        static std::atomic<double>& wakesLateMs() { static std::atomic<double> v { 0.0 }; return v; }

    public:
        VirtualAudioDevice() : AudioIODevice ("Virtual Device", "Virtual"), Thread ("Virtual audio device") {}
        ~VirtualAudioDevice() override { close(); }

        juce::StringArray getOutputChannelNames() override { return { "Out 1", "Out 2" }; }
        juce::StringArray getInputChannelNames() override  { return { "In 1", "In 2" }; }
        juce::Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0, 88200.0, 96000.0 }; }
        juce::Array<int> getAvailableBufferSizes() override { return { 64, 128, 256, 512, 1024 }; }
        int getDefaultBufferSize() override { return 256; }

        juce::String open (const juce::BigInteger& ins, const juce::BigInteger& outs, double sr, int bs) override
        {
            close();
            // Only the channels this device has (a real device does the same): the manager may ask for "all".
            inputs = ins;   inputs.setRange (2, juce::jmax (0, inputs.getHighestBit() + 1 - 2), false);
            outputs = outs; outputs.setRange (2, juce::jmax (0, outputs.getHighestBit() + 1 - 2), false);
            rate = sr > 0 ? sr : 48000.0;
            block = bs > 0 ? bs : 256;
            opened = true;
            return {};
        }

        void close() override { stop(); opened = false; }
        bool isOpen() override { return opened; }

        void start (juce::AudioIODeviceCallback* cb) override
        {
            if (! opened || cb == nullptr) return;
            stop();
            {
                const juce::ScopedLock sl (lock);
                callback = cb;
            }
            cb->audioDeviceAboutToStart (this);
            startThread (juce::Thread::Priority::highest);
        }

        void stop() override
        {
            stopThread (2000);
            juce::AudioIODeviceCallback* old = nullptr;
            {
                const juce::ScopedLock sl (lock);
                old = callback;
                callback = nullptr;
            }
            if (old != nullptr) old->audioDeviceStopped();
        }

        bool isPlaying() override { return isThreadRunning(); }
        juce::String getLastError() override { return {}; }
        int getCurrentBufferSizeSamples() override { return block; }
        double getCurrentSampleRate() override { return rate; }
        int getCurrentBitDepth() override { return 32; }
        juce::BigInteger getActiveOutputChannels() const override { return outputs; }
        juce::BigInteger getActiveInputChannels() const override { return inputs; }
        int getOutputLatencyInSamples() override { return 0; }
        int getInputLatencyInSamples() override { return 0; }

    private:
        juce::CriticalSection lock;
        juce::AudioIODeviceCallback* callback = nullptr;
        juce::BigInteger inputs, outputs;
        double rate = 48000.0;
        int block = 256;
        bool opened = false;

        void run() override
        {
            juce::AudioBuffer<float> in (2, block), out (2, block);
            double phase = 0;
            const double period = block / rate;
            auto next = juce::Time::getMillisecondCounterHiRes();
            juce::Random wakes (1);
            while (! threadShouldExit())
            {
                for (int i = 0; i < block; ++i)
                {
                    const float v = 0.05f * (float) std::sin (phase);
                    phase += 2.0 * juce::MathConstants<double>::pi * 440.0 / rate;
                    in.setSample (0, i, v);
                    in.setSample (1, i, v);
                }
                phase = std::fmod (phase, 2.0 * juce::MathConstants<double>::pi);
                {
                    // a test signal in place of the sine (the robot feeds LTC this way)
                    const juce::ScopedLock sl (inputLock());
                    if (auto& source = inputSource()) source (in.getArrayOfWritePointers(), 2, block, rate);
                }
                out.clear();
                {
                    const juce::ScopedLock sl (lock);
                    if (callback != nullptr)
                    {
                        const juce::AudioIODeviceCallbackContext context;
                        callback->audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, block, context);
                    }
                }
                {
                    const juce::ScopedLock sl (inputLock());
                    if (auto& tap = outputTap()) tap (out.getArrayOfReadPointers(), 2, block, rate);
                }
                next += period * 1000.0;
                const auto now = juce::Time::getMillisecondCounterHiRes();
                // to the microsecond, as a sound card's clock: a sleep in whole milliseconds (it was) woke up to a
                // millisecond early each block, then ran late ones back to back (Build 70: the LTC chase, which compares
                // the input's timecode with the transport by the time each block comes, read 20 ms of that)
                if (next > now)
                {
                    const double late = wakesLateMs().load (std::memory_order_relaxed);
                    const double wait = next - now + (late > 0.0 && wakes.nextInt (6) == 0 ? wakes.nextDouble() * late : 0.0);
                    std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) (wait * 1000.0)));
                }
                else
                {
                    if (now - next > 200.0) next = now;     // fell far behind (debugger, sanitizer): don't burst
                    const double late = now - next;
                    if (late > worstLateMs().load (std::memory_order_relaxed)) worstLateMs().store (late, std::memory_order_relaxed);
                    if (late >= period * 1000.0) lateBlocks().fetch_add (1, std::memory_order_relaxed);
                }
            }
        }
    };

    class VirtualAudioDeviceType : public juce::AudioIODeviceType
    {
    public:
        VirtualAudioDeviceType() : AudioIODeviceType ("Virtual") {}
        void scanForDevices() override {}
        juce::StringArray getDeviceNames (bool) const override { return { "Virtual Device" }; }
        int getDefaultDeviceIndex (bool) const override { return 0; }
        int getIndexOfDevice (juce::AudioIODevice* d, bool) const override { return d != nullptr ? 0 : -1; }
        bool hasSeparateInputsAndOutputs() const override { return false; }
        juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override { return new VirtualAudioDevice(); }
    };
}

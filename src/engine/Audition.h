#pragma once

#include <JuceHeader.h>

/*  Auditioning a file from the content browser: it plays on the audio device beside the session (the device mixes
    both), read ahead on a thread of its own and converted to the device's rate, whatever the session is doing. */

namespace tonkori
{
    class Audition
    {
    public:
        Audition (juce::AudioDeviceManager& dm, juce::AudioFormatManager& fm) : devices (dm), formats (fm)
        {
            player.setSource (&transport);
            devices.addAudioCallback (&player);
            reading.startThread (juce::Thread::Priority::normal);
        }

        ~Audition()
        {
            stop();
            devices.removeAudioCallback (&player);
            player.setSource (nullptr);
            reading.stopThread (2000);
        }

        /** Plays the file from its start (anything playing stops). False if it cannot be read. */
        bool play (const juce::File& f)
        {
            stop();
            auto* r = formats.createReaderFor (f);
            if (r == nullptr) return false;
            const double rate = r->sampleRate;
            const int ch = (int) r->numChannels;
            source = std::make_unique<juce::AudioFormatReaderSource> (r, true);
            transport.setSource (source.get(), 65536, &reading, rate, std::min (2, ch));
            transport.setPosition (0.0);
            transport.start();
            current = f;
            return true;
        }

        void stop()
        {
            transport.stop();
            transport.setSource (nullptr);
            source.reset();
            current = juce::File();
        }

        bool isPlaying() const     { return transport.isPlaying(); }
        double position() const    { return transport.getCurrentPosition(); }
        juce::File playing() const { return isPlaying() ? current : juce::File(); }

    private:
        juce::AudioDeviceManager& devices;
        juce::AudioFormatManager& formats;
        juce::AudioSourcePlayer player;
        juce::AudioTransportSource transport;
        juce::TimeSliceThread reading { "Tonkori audition" };
        std::unique_ptr<juce::AudioFormatReaderSource> source;
        juce::File current;
    };
}

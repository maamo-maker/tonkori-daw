// Throwaway VST3s for testing Tonkori's scanner: a working EQ-named plug-in, one that crashes when
// it is created (as a broken install does), and one that hangs. Built only for the self-test.
#include <juce_audio_processors/juce_audio_processors.h>

class TestProcessor : public juce::AudioProcessor
{
public:
    TestProcessor() : juce::AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                             .withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
       #if TONKORI_TEST_CRASH
        volatile int* p = nullptr; *p = 1;
       #endif
       #if TONKORI_TEST_HANG
        for (;;) juce::Thread::sleep (1000);
       #endif
    }
    const juce::String getName() const override { return JucePlugin_Name; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.applyGain (0.5f); }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestProcessor(); }

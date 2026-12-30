#pragma once
/*  Nomos, the plug-in: a note tool. A wave's shape becomes a melody; a tongue, the language of a musician, may speak it.
    What it plays is NomosDsp.h's (Score, a function of the bar alone). Here: the transport, the notes at their exact
    samples, the five things MIDI in may do, sixteen memory keys, a padlock for each section, waves of your own.

    A Greek nomos was both a law and a melody. */

#include "FxCore.h"
#include "NomosDsp.h"

namespace tonkori::fx
{
    /** Set by the main window (MainMiniatures.inc): puts notes on the timeline as a MIDI clip, on a track of their own
        under the processor's. start: where it begins, in quarters from the session's start; each note's times are in
        quarters from there. Returns a line for the status bar, empty when it could not. */
    struct WrittenNote { double at = 0.0, length = 0.0; int pitch = 60, velocity = 100; };
    inline std::function<juce::String (Processor&, const std::vector<WrittenNote>&, double start, double length, const juce::String& name)>& writeNotesHook()
    {
        static std::function<juce::String (Processor&, const std::vector<WrittenNote>&, double, double, const juce::String&)> hook;
        return hook;
    }

    class Nomos : public Processor
    {
    public:
        static constexpr int memories = 16, imports = 8, firstMemoryNote = 60;
        using Values = std::array<float, nomos::numSettings>;

        Nomos();
        ~Nomos() override;
        static Info info();
        static Layout layout();
        static int tongueNamed (const char* key) noexcept;
        /** Each setting's parameter, in the order of nomos::Setting. */
        static const std::array<const char*, nomos::numSettings>& ids();

        bool processesInDouble() const override { return true; }
        void prepare (double rate, int maxBlock, int channels) override;
        void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { juce::ignoreUnused (io); play (io.getNumSamples()); }
        void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { play (io.getNumSamples()); }
        void resetState() override;
        std::unique_ptr<juce::Component> createPanel() override;
        void writeExtraState (juce::ValueTree&) const override;
        void readExtraState (const juce::ValueTree&) override;
        void writePresetState (juce::ValueTree& t) const override { writeMemories (t); writeImports (t); }
        void readPresetState (const juce::ValueTree& t) override { readImports (t); readMemories (t); }
        bool keptOnLoad (const juce::String& id) const override;

        //==============================================================================
        // Memory keys (message thread; a MIDI note recalls one on the audio thread)
        bool memoryUsed (int slot) const noexcept { return used[(size_t) slot].load(); }
        void storeMemory (int slot);
        void clearMemory (int slot);
        void copyMemory (int from, int to);
        void recallMemory (int slot);
        /** The key last recalled (or stored), -1 when none. */
        int currentMemory() const noexcept { return shownMemory.load(); }

        // Padlocks: a locked section keeps its settings through presets, memory keys, Dice and Mutate. Kept with the session, not in presets
        bool locked (nomos::Section s) const noexcept { return ((locks.load() >> (int) s) & 1u) != 0; }
        void setLocked (nomos::Section s, bool on) noexcept { if (on) locks.fetch_or (1u << (int) s); else locks.fetch_and (~(1u << (int) s)); }

        // Your own waves
        /** Reads a wavetable (WAV: cycles of 2,048 samples, or one cycle of any length) into the first free place, and
            chooses it. Says what was wrong, or nothing. */
        juce::String importWave (const juce::File&);
        juce::String importedName (int place) const;
        int importedCount() const;

        /** New settings for every section not locked. small: a few of them, a little. */
        void dice (bool small);
        /** Empties a sequencer (Gate, Tie, Frame, Mod); again, brings back what it held. */
        void clearLane (nomos::Section);
        bool laneCleared (nomos::Section) const;

        /** The chapter now playing (or the next one, at rest) as notes on a track of its own. */
        juce::String writeLine();

        //==============================================================================
        // For the window and the tests: what the engine is using now
        nomos::Settings settingsNow() const;
        struct Shown { double ppq = 0.0; bool running = false; std::int64_t chapter = 0; };
        Shown shown() const noexcept { return { shownPpq.load(), shownRunning.load(), shownChapter.load() }; }
        Values valuesNow() const noexcept;

    private:
        std::array<std::atomic<float>*, nomos::numSettings> live {};
        std::atomic<float>* bypassNow = nullptr;

        // the line
        nomos::Settings settings;
        std::unique_ptr<nomos::Score> score;
        std::int64_t made = std::numeric_limits<std::int64_t>::min();
        bool dirty = true;
        int next = 0;
        double fs = 48000.0, expected = 0.0, free = 0.0, tempo = 120.0;
        bool running = false;

        // notes sounding: when each is let go
        struct Sounding { int pitch = 0, voice = 0; double off = 0.0; bool legato = false; };
        std::array<Sounding, 96> sounding {};
        int soundingCount = 0;
        std::array<std::uint8_t, 128> depth {};
        juce::MidiBuffer out;

        // the keys held
        std::array<bool, 128> down {}, passed {};
        std::array<std::uint8_t, 32> order {}; int orderCount = 0;
        int inputWas = -1;

        // bends
        double bendNow = 0.0, bendTo = 0.0, bendStep = 0.0; int bendSent = 8192, bendWait = 0, bendAt = 0;

        // memory
        juce::SpinLock memoryLock;
        std::array<Values, memories> memory {};
        std::array<std::atomic<bool>, memories> used {};
        std::atomic<int> shownMemory { -1 };
        Values recalled {};
        std::atomic<bool> overriding { false };
        std::atomic<std::uint32_t> locks { 0 };
        struct Settle : public juce::AsyncUpdater { explicit Settle (Nomos& n) : nomos (n) {} void handleAsyncUpdate() override { nomos.settle(); } Nomos& nomos; } settler { *this };

        // imported waves: one that has been in use is kept until the plug-in goes, so the audio thread never waits
        std::array<std::atomic<const nomos::UserWave*>, imports> imported {};
        std::vector<std::unique_ptr<nomos::UserWave>> waves;
        std::array<std::unique_ptr<Values>, nomos::numSections> beforeClear;

        std::atomic<double> shownPpq { 0.0 }, shownBar { 4.0 }, shownTempo { 120.0 };
        std::atomic<bool> shownRunning { false };
        std::atomic<std::int64_t> shownChapter { 0 };
        std::atomic<unsigned> shownKeys { 0 };
        std::atomic<int> shownLowest { 60 }, shownTranspose { 0 };

        void play (int numSamples);
        void advance (int from, int to, double ppqAt0, double perSample);
        void handle (const juce::MidiMessage&, int at);
        void keysMoved();
        void sound (const nomos::Event&, int at, double perSample);
        void letGo (int index, int at);
        void allOff (int at);
        void bend (int from, int to);
        void sendBend (int at);
        void readValues() noexcept;
        void settle();
        void apply (const Values&, bool all);
        void writeMemories (juce::ValueTree&) const;
        void readMemories (const juce::ValueTree&);
        void writeImports (juce::ValueTree&) const;
        void readImports (const juce::ValueTree&);
        int keep (std::unique_ptr<nomos::UserWave>);
    };
    /** The tongues a search in the window's list finds (the self-test and the robot). */
    std::vector<int> nomosSearchForTest (Nomos&, const juce::String& words);
}

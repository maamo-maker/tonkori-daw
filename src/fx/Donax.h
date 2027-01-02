#pragma once

#include "FxCore.h"
#include "winds/WindLibrary.h"

/*  Donax, the plug-in: the woodwinds, one instrument at a time, one player or several, in one line or a note each, in a room or
    alone. What it plays is winds/WindPlayers.h's; here are its controls, the notes at their exact samples, what the wheel, the
    breath, the pedals and the key switches do, and the handing over of recordings and rooms from the thread that makes them.

    donax: the cane that reeds are cut from, and that the first pipes were. */

namespace tonkori::fx
{
    /** Which of the wind instruments a plug-in plays, and which of the ways to play them: the woodwinds here, the brass in Charonia.h. */
    struct WindFamily
    {
        static constexpr int ways = 14;
        int first, count, usual;                                                 // of winds::instruments; the one it opens with, from the first
        std::array<winds::Articulation, ways> play; std::array<const char*, ways> names;
        bool mutes;                                                              // whether it has a mute, and a swell of a length of its own
    };

    class Donax : public Processor, public winds::Client
    {
    public:
        Donax();
        ~Donax() override;
        static Info info();
        static Layout layout();
        static const WindFamily& woodwinds();
        const WindFamily& family;

        /** Each articulation's name. */
        static const std::array<const char*, WindFamily::ways>& articulationNames() { return woodwinds().names; }
        /** The lowest of the fourteen keys that choose an articulation: under the instrument, or over a low one. */
        static int firstSwitch (int instrument) noexcept { return winds::instrumentAt (instrument).lowest < 48 ? 94 : 21; }

        bool processesInDouble() const override { return true; }
        double getTailLengthSeconds() const override;
        void prepare (double rate, int maxBlock, int channels) override;
        void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override;
        void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { play (io); }
        void resetState() override;
        std::unique_ptr<juce::Component> createPanel() override;

        /** Sees to recordings, bodies and rooms that are wanted and not there yet (the Workshop's thread; an export's own). */
        void serve() override;

        // ---- for the window
        int instrumentNow() const noexcept { return family.first + juce::jlimit (0, family.count - 1, juce::roundToInt (live[pInstrument]->load())); }
        /** An articulation chosen in the window: the keys' choice before it is forgotten. */
        void choose (int articulation);
        int articulationNow() const noexcept { return shownArt.load (std::memory_order_relaxed); }
        /** Whether the sound is the full recordings', or the small set's that comes with the app. */
        bool playsFull() const noexcept { return shownFull.load(); }
        /** The instrument that is heard now (the one chosen a moment ago may still be on its way). */
        int soundsAs() const noexcept { return shownKind.load(); }
        bool followsTouch() const noexcept { return shownTouch.load(); }
        /** A note from the window: it sounds at the next block. */
        void touchNote (int note, double velocity, bool on);
        void slideTouched (int note, double semitones);

        struct Shown
        {
            std::atomic<int> state { 0 }, recorded { 0 }, recordedNote { -1 }; std::atomic<float> note { 69.0f }, loud { 0.0f }, sway { 0.0f }, dynamics { 1.0f }, level { 0.0f };       // 0 still, 1 dying away, 2 blown
            std::array<std::atomic<int>, winds::mostPlayers> each {};        // every player's note, or -1
        } shown;

        /** The self-test's proof of 64 bits: every note moved by this many cents, which only 64 bits can tell from none. */
        void nudgePitch (double cents) noexcept { nudge = cents; }

        enum Which
        {
            pInstrument, pArt, pDyn, pExpr, pVib, pEdge, pVibRate, pVibDelay, pVibAuto, pSlides, pSlur, pInton, pChords, pTrillInt, pTrillRate, pFlutter, pTongueRate,
            pPhrase, pTongue, pAttack, pBreath, pRelease, pTight, pDynFrom,
            pTone, pSize, pHuman, pTune, pTransp, pPlayers, pLoose, pWidth,
            pReverb, pRoom, pClose, pTree, pWide, pFar, pBendRange, pVelCurve, pKeys, pMpe, pMute, pSwell, numParams            // (the last two are the brass')
        };
        static const std::array<const char*, numParams>& ids();

    protected:
        Donax (const Info&, Layout&&, const WindFamily&);
        static Layout layoutOf (const WindFamily&);

    private:
        struct Box { std::shared_ptr<const winds::Sounds> sounds; };

        std::array<std::atomic<float>*, numParams> live {};
        double rateNow = 48000.0; int longest = 512, hop = 128; bool prepared = false;
        winds::Ensemble ensemble; winds::Hall hall;
        std::vector<double> l, r, roomL, roomR, wideL, wideR;

        // what is played with, and what is on its way: made by serve(), taken by the audio thread, let go of by serve() again
        Box* now = nullptr, * next = nullptr, * leaving = nullptr; std::atomic<Box*> incoming { nullptr }, outgoing { nullptr };
        std::mutex serving; winds::Wanted made; int madeGeneration = -1;
        double all = 1.0, wet = 0.0, dry = 1.0;

        // what has come by MIDI since the start, each until its control is moved again
        struct Hand { double value = 0.0; float seen = 0.0f; bool has = false; };
        enum HandKind { handDyn, handExpr, handVib, handEdge, handSlides, hands }; std::array<Hand, hands> hand;
        double wheel = 0.0, pressed = 0.0, nudge = 0.0; bool pedal = false, driven = false; int keyArt = -1; float artSeen = 0.0f; std::atomic<bool> forgetKey { false };
        std::array<int, 17> channelNote {};

        std::atomic<int> shownArt { 0 }, shownKind { -1 }; std::atomic<bool> shownFull { false }, shownTouch { true };
        struct Touch { int note = 0; float value = 0.0f; enum What { off, on, slide } what = off; }; juce::AbstractFifo touchQueue { 64 }; std::array<Touch, 64> touches {};

        winds::Wanted wantedNow() const noexcept;
        void play (juce::AudioBuffer<double>& io);
        void settle() noexcept;
        void swapIn() noexcept;
        void controls() noexcept;
        void handle (const juce::MidiMessage&) noexcept;
        void note (int key, double velocity, bool on) noexcept;
        int way() const noexcept;                            // which of the fourteen
        int articulation() const noexcept { return family.play[(size_t) way()]; }
        double handed (HandKind, Which, double scale) noexcept;
        void show() noexcept;
        void played (const Touch&) noexcept;
    };
}

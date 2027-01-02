#pragma once

#include "FxCore.h"
#include "chelys/ChelysLibrary.h"

/*  Chelys, the plug-in: the string family, one instrument at a time or a section of it, in a room or alone. What it plays is
    chelys/ChelysPlayers.h's; here are its controls, the notes at their exact samples, what the wheel, the pedals and the key
    switches do, and the handing over of recordings, bodies and rooms from the thread that makes them.

    chelys: the tortoise, and the lyre made from its shell. */

namespace tonkori::fx
{
    class Chelys : public Processor, public chelys::Client
    {
    public:
        Chelys();
        ~Chelys() override;
        static Info info();
        static Layout layout();

        /** Each articulation's name, and its name on a small button. */
        static const std::array<const char*, chelys::articulations>& articulationNames();
        /** The lowest of the fifteen keys that choose an articulation: under the instrument, or over it. */
        static int firstSwitch (chelys::Kind k) noexcept { return k == chelys::contrabass ? 94 : 21; }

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
        chelys::Kind kindNow() const noexcept { return (chelys::Kind) juce::jlimit (0, (int) chelys::kinds - 1, juce::roundToInt (live[pInstrument]->load())); }
        /** An articulation chosen in the window: the keys' choice before it is forgotten. */
        void choose (int articulation);
        int articulationNow() const noexcept { return shownArt.load (std::memory_order_relaxed); }
        /** Whether the sound is the full recordings', or the small set's that comes with the app. */
        bool playsFull() const noexcept { return shownFull.load(); }
        /** The instrument that is heard now (the one chosen a moment ago may still be on its way). */
        int soundsAs() const noexcept { return shownKind.load(); }
        bool followsTouch() const noexcept { return shownTouch.load(); }
        /** A note from the window: it sounds at the next block. */
        /** (onString: 1 the highest to 4 the lowest, as the String control has them; 0 any) */
        void touchString (int note, double velocity, bool on, int onString = 0);
        void slideTouched (int note, double semitones);

        struct Shown { std::array<std::atomic<float>, 4> state {}, note {}, loud {}, sway {}, answer {}; std::atomic<float> bow { 0.02f }, direction { 1.0f }, dynamics { 1.0f }, level { 0.0f }; std::atomic<int> recorded { 0 }, recordedNote { -1 }, last { 1 }; } shown;

        /** The self-test's proof of 64 bits: every note moved by this many cents, which only 64 bits can tell from none. */
        void nudgePitch (double cents) noexcept { nudge = cents; }

        enum Which
        {
            pInstrument, pArt, pDyn, pExpr, pVib, pPos, pVibRate, pVibDelay, pVibAuto, pSlides, pSlur, pInton, pString, pOpen, pTrillInt, pTrillRate,
            pPhrase, pBite, pAttack, pPress, pNoise, pBowLen, pRing, pChord, pTrem, pTight, pBowing, pDynFrom,
            pTone, pSize, pSymp, pHuman, pTune, pTransp, pWolf, pMute, pPlayers, pLoose, pWidth,
            pReverb, pRoom, pClose, pTree, pWide, pFar, pBendRange, pVelCurve, pKeys, pMpe, numParams
        };
        static const std::array<const char*, numParams>& ids();

    private:
        struct Box { std::shared_ptr<const chelys::Sounds> sounds; };

        std::array<std::atomic<float>*, numParams> live {};
        double rateNow = 48000.0; int longest = 512, hop = 128; bool prepared = false;
        chelys::Ensemble ensemble; chelys::Hall hall;
        std::vector<double> l, r, roomL, roomR, wideL, wideR;

        // what is played with, and what is on its way: made by serve(), taken by the audio thread, let go of by serve() again
        Box* now = nullptr, * next = nullptr, * leaving = nullptr; std::atomic<Box*> incoming { nullptr }, outgoing { nullptr };
        std::mutex serving; chelys::Wanted made; int madeGeneration = -1;
        double all = 1.0, wet = 0.0, dry = 1.0;

        // what has come by MIDI since the start, each until its control is moved again
        struct Hand { double value = 0.0; float seen = 0.0f; bool has = false; };
        enum HandKind { handDyn, handExpr, handVib, handPos, handSlides, hands }; std::array<Hand, hands> hand;
        double wheel = 0.0, pressed = 0.0, nudge = 0.0; bool pedal = false, driven = false; int keyArt = -1; float artSeen = 0.0f; std::atomic<bool> forgetKey { false };
        std::array<int, 17> channelNote {};

        std::atomic<int> shownArt { 0 }, shownKind { -1 }; std::atomic<bool> shownFull { false }, shownTouch { true };
        struct Touch { int note = 0, onString = 0; float value = 0.0f; enum What { off, on, slide } what = off; }; juce::AbstractFifo touchQueue { 64 }; std::array<Touch, 64> touches {};

        chelys::Wanted wantedNow() const noexcept;
        void play (juce::AudioBuffer<double>& io);
        void settle() noexcept;
        void swapIn() noexcept;
        void controls() noexcept;
        void handle (const juce::MidiMessage&) noexcept;
        void note (int key, double velocity, bool on) noexcept;
        int articulation() const noexcept;
        double handed (HandKind, Which, double scale) noexcept;
        void show() noexcept;
        void played (const Touch&) noexcept;
    };
}

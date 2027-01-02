#pragma once

#include "FxCore.h"
#include "orchestra/Orchestra.h"
#include "chelys/ChelysLibrary.h"
#include "winds/WindLibrary.h"

/*  Praya, the plug-in: an orchestra on one keyboard. Who plays what is orchestra/Orchestra.h's; here are its controls, the notes, and
    the handing over of recordings and rooms from the threads that make them: Chelys' for the strings, Donax' for the winds.

    praya: a siphonophore of the deep sea, longer than a whale, which is not one animal but a colony: each of its thousands of
    bodies does one thing, and together they swim as one. */

namespace tonkori::fx
{
    class Praya : public Processor, public chelys::Client
    {
    public:
        Praya();
        ~Praya() override;
        static Info info();
        static Layout layout();

        bool processesInDouble() const override { return true; }
        double getTailLengthSeconds() const override;
        void prepare (double rate, int maxBlock, int channels) override;
        void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override;
        void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { play (io); }
        void resetState() override;
        std::unique_ptr<juce::Component> createPanel() override;
        void serve() override;

        // ---- for the window
        void choose (int way);
        int wayNow() const noexcept { return shownWay.load (std::memory_order_relaxed); }
        bool followsTouch() const noexcept { return shownTouch.load(); }
        /** How many of the eight recorded instruments that are on play their full recordings, and how many there are. */
        std::pair<int, int> full() const noexcept { return { shownFull.load(), shownAll.load() }; }
        /** A note from the window: it sounds at the next block. */
        void touchNote (int note, double velocity, bool on);
        bool isOn (int section) const noexcept { return live[(size_t) (pSection + section * 3)]->load() > 0.5f; }

        struct Shown { std::array<std::atomic<float>, orchestra::numSections> level {}; std::array<std::atomic<int>, orchestra::numSections> people {}; std::array<std::array<std::atomic<int>, orchestra::mostParts>, orchestra::numSections> note {}; } shown;

        /** The self-test's proof of 64 bits: every note moved by this many cents, which only 64 bits can tell from none. */
        void nudgePitch (double cents) noexcept { nudge = cents; }
        static constexpr int firstSwitch = 12;          // ten keys from C0 up choose the way of playing

        enum Which
        {
            pWay, pDyn, pExpr, pVib, pDynFrom, pDeal, pSize, pLoose, pWidth, pDepth, pPhrase, pAttack, pTight, pSwell, pTone, pHuman, pTune, pTransp,
            pReverb, pRoom, pClose, pTree, pWide, pFar, pBendRange, pVelCurve, pKeys, pSection, numParams = pSection + orchestra::numSections * 3
        };
        static const std::vector<juce::String>& ids();

    private:
        struct Box { std::array<std::shared_ptr<const chelys::Sounds>, orchestra::numStrings> bowed; std::array<std::shared_ptr<const winds::Sounds>, orchestra::numWinds> blown; std::shared_ptr<const chelys::HallTaps> room; };

        std::array<std::atomic<float>*, (size_t) numParams> live {};
        double rateNow = 48000.0; int longest = 512, hop = 128; bool prepared = false;       // (the rate the players work at: never over 50 kHz)
        int times = 1, between = 0; orchestra::Raise raise; std::vector<double> mixL, mixR;      // how much faster the host goes, and which of the samples between two of theirs is next
        orchestra::Orchestra players; chelys::Hall hall; std::vector<double> l, r, roomL, roomR, wideL, wideR;

        Box* now = nullptr, * next = nullptr, * leaving = nullptr; std::atomic<Box*> incoming { nullptr }, outgoing { nullptr };
        std::mutex serving; juce::String made; int madeStrings = -1, madeWinds = -1; double wet = 0.0, dry = 1.0; std::int64_t played = 0; double shapeNow = 1.0;

        struct Hand { double value = 0.0; float seen = 0.0f; bool has = false; };
        enum HandKind { handDyn, handExpr, handVib, hands }; std::array<Hand, hands> hand;
        double wheel = 0.0, pressed = 0.0, nudge = 0.0; bool driven = false; int keyWay = -1; float waySeen = 0.0f; std::atomic<bool> forgetKey { false };
        std::atomic<int> shownWay { 0 }, shownFull { 0 }, shownAll { 8 }; std::atomic<bool> shownTouch { true };
        struct Touch { int note = 0; float value = 0.0f; bool on = false; }; juce::AbstractFifo touchQueue { 64 }; std::array<Touch, 64> touches {};

        juce::String wantedNow() const;
        std::unique_ptr<Box> makeBox() const;
        void play (juce::AudioBuffer<double>& io);
        bool settle() noexcept;
        void controls() noexcept;
        void handle (const juce::MidiMessage&) noexcept;
        void note (int key, double velocity, bool on) noexcept;
        int way() const noexcept;
        double handed (HandKind, Which, double scale) noexcept;
        void show() noexcept;
    };
}

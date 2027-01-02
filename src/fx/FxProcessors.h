#pragma once

#include "FxCore.h"

/*  Factories of the Tonkori processors (one .cpp per family). */

namespace tonkori::fx::milnesium { struct State; }
namespace tonkori::fx::pallium { struct State; }
namespace tonkori::fx::sepia { struct State; }
namespace tonkori::fx::pompilius { struct State; }
namespace tonkori::fx::eledone { struct State; }
namespace tonkori::fx::benthos { struct State; }
namespace tonkori::fx::mesonych { struct State; }

namespace tonkori::fx
{
    std::unique_ptr<Processor> makeParametricEq();   Info parametricEqInfo();
    std::unique_ptr<Processor> makeGraphicEq();      Info graphicEqInfo();
    std::unique_ptr<Processor> makePrecisionEq();    Info precisionEqInfo();
    std::unique_ptr<Processor> makeDynamics();       Info dynamicsInfo();
    std::unique_ptr<Processor> makeChannelStrip();   Info channelStripInfo();
    std::unique_ptr<Processor> makeBusStrip();       Info busStripInfo();
    std::unique_ptr<Processor> makeMsEncoder();      Info msEncoderInfo();
    std::unique_ptr<Processor> makeSpotAligner();    Info spotAlignerInfo();
    std::unique_ptr<Processor> makeDelay();          Info delayInfo();
    std::unique_ptr<Processor> makeFlanger();        Info flangerInfo();
    std::unique_ptr<Processor> makeMasterShaper();   Info masterShaperInfo();

    std::unique_ptr<Processor> makeLoudnessCheck();  Info loudnessCheckInfo();
    std::unique_ptr<Processor> makeLevelMeter();     Info levelMeterInfoX();
    std::unique_ptr<Processor> makePhaseScope();     Info phaseScopeInfoX();
    std::unique_ptr<Processor> makeSurroundMeter();  Info surroundMeterInfoX();
    std::unique_ptr<Processor> makeModulometer();    Info modulometerInfoX();
    std::unique_ptr<Processor> makeDcMeter();        Info dcMeterInfoX();
    std::unique_ptr<Processor> makeWordlengthMeter(); Info wordlengthMeterInfoX();
    std::unique_ptr<Processor> makeTone();           Info toneInfoX();
    std::unique_ptr<Processor> makeGenerator();      Info generatorInfoX();
    std::unique_ptr<Processor> makeRedither();       Info reditherInfo();
    std::unique_ptr<Processor> makeReverb();         Info reverbInfo();
    std::unique_ptr<Processor> makeSpace();          Info spaceInfo();
    std::unique_ptr<Processor> makeHalo();           Info haloInfo();

    // build 40 (64-bit throughout)
    std::unique_ptr<Processor> makeCompressor();     Info compressorInfo();
    std::unique_ptr<Processor> makeLimiter();        Info limiterInfo();
    std::unique_ptr<Processor> makeEcho();           Info echoInfo();
    std::unique_ptr<Processor> makeBridge();         Info bridgeInfo();
    std::unique_ptr<Processor> makeValve();          Info valveInfo();
    std::unique_ptr<Processor> makeOpto();           Info optoInfo();
    std::unique_ptr<Processor> makePassiveEq();      Info passiveEqInfo();
    std::unique_ptr<Processor> makeDesk();           Info deskInfo();
    std::unique_ptr<Processor> makeDeskEq();         Info deskEqInfo();          // the Desk's two modules on their own (Classic Console)
    std::unique_ptr<Processor> makeDeskDyn();        Info deskDynInfo();

    // build 41: the suite (64-bit throughout)
    std::unique_ptr<Processor> makeMultiband();      Info multibandInfo();
    std::unique_ptr<Processor> makeImager();         Info imagerInfo();
    std::unique_ptr<Processor> makeExciter();        Info exciterInfo();

    // build 43: the suite, second part (64-bit throughout)
    std::unique_ptr<Processor> makeTransientShaper(); Info transientShaperInfo();
    std::unique_ptr<Processor> makeSquilla();        Info squillaInfo();     // a mantis shrimp's strike (stage 1: the sound)
    /** The hits Squilla has found since it was last reset (-1: not a Squilla). For the self-test. */
    int squillaHitsForTest (Processor&);
    std::unique_ptr<Processor> makeMilnesium();      Info milnesiumInfo();   // a tardigrade: the sound that stops, is held, and comes back
    /** What Milnesium is doing now (false: not a Milnesium). For the self-test. */
    bool milnesiumStateForTest (Processor&, milnesium::State&);
    std::unique_ptr<Processor> makePallium();        Info palliumInfo();     // a vampire squid: the sound turned inside out, and the lights it leaves
    /** What Pallium is doing now (false: not a Pallium). For the self-test. */
    bool palliumStateForTest (Processor&, pallium::State&);
    std::unique_ptr<Processor> makeSepia();          Info sepiaInfo();       // a cuttlefish: the sound hides behind the other tracks, or shows where they leave room
    /** What Sepia is doing now (false: not a Sepia). For the self-test. */
    bool sepiaStateForTest (Processor&, sepia::State&);
    std::unique_ptr<Processor> makePompilius();      Info pompiliusInfo();   // a nautilus: a room of chambers that grow by one ratio
    /** What Pompilius is doing now (false: not a Pompilius). For the self-test. */
    bool pompiliusStateForTest (Processor&, pompilius::State&);
    std::unique_ptr<Processor> makeEledone();        Info eledoneInfo();     // an octopus: a sound shared out among eight arms, each with a will of its own
    /** What Eledone is doing now, and a touch on one of its arms (false: not an Eledone). For the self-test. */
    bool eledoneStateForTest (Processor&, eledone::State&);
    bool eledonePokeForTest (Processor&, int arm);
    std::unique_ptr<Processor> makeBenthos();        Info benthosInfo();     // Rumbling in the Benthos: a piece of sea bed that answers, each of its burrows when the wave gets there
    /** What the colony has done so far (false: not that plug-in). For the self-test. */
    bool benthosStateForTest (Processor&, benthos::State&);
    std::unique_ptr<Processor> makeDeEsser();        Info deEsserInfo();
    std::unique_ptr<Processor> makeDynamicEq();      Info dynamicEqInfo();

    // build 46: the suite's last (64-bit throughout)
    std::unique_ptr<Processor> makeMatchEq();        Info matchEqInfo();
    /** Match EQ, as its panel's buttons do it (for the Assistant and the self-test). Slot 0 is the source (what passes
        through), 1 the reference (what arrives at the key input); -1 stops hearing. */
    void matchEqCapture (Processor&, int slot);
    void matchEqReferenceFile (Processor&, const juce::File&);
    bool matchEqWait (Processor&, int ms);
    double matchEqCorrectionDb (Processor&, double hz);
    double matchEqSeconds (Processor&, int slot);
    juce::String matchEqStatus (Processor&);
    int matchEqFiltersTaken (Processor&);

    // Kelvin (Tonkori original): one temperature from 0 K to 1,000,000 K (64-bit throughout; src/fx/KelvinDsp.h)
    std::unique_ptr<Processor> makeKelvin();         Info kelvinInfo();
    std::unique_ptr<Processor> makeLapidary();       Info lapidaryInfo();      // Build 65: the microphone simulator
    std::unique_ptr<Processor> makePreamps();        Info preampsInfo();       // Build 70: the microphone preamps (src/fx/preamps)
    /** Sets Kelvin's temperature exactly, as its window does; and reads it back (the double the DSP uses). */
    void kelvinSetForTest (Processor&, double kelvin);
    double kelvinExactForTest (Processor&);
    /** The colour its temperature is written in, for the current scheme. */
    juce::Colour kelvinWordColour (double kelvin);

    // Tonkori Miniatures (Build 64, item 64.2; src/fx/Miniature.h): six effects, each one piece of the physical world to play
    std::unique_ptr<Processor> makeEarthshine();     Info earthshineInfo();
    std::unique_ptr<Processor> makePermeance();      Info permeanceInfo();
    /** Permeance's picture: where its two reels stand (left, right), and where it writes (between them). */
    std::vector<juce::Rectangle<float>> permeanceReels (juce::Rectangle<float> stage);
    std::vector<juce::Rectangle<float>> permeanceWords (juce::Rectangle<float> stage);
    /** Springtide's stage: the tank, the plates at its two ends, the height each coil runs at, and where a coil's length and
        time are written, under its far end (group 207). length is in metres. */
    juce::Rectangle<float> springtideTank (juce::Rectangle<float> stage);
    std::array<juce::Rectangle<float>, 2> springtideEnds (juce::Rectangle<float> stage);
    float springtideLine (juce::Rectangle<float> stage, int spring);
    juce::Rectangle<float> springtideWords (juce::Rectangle<float> stage, int spring, double length);
    std::unique_ptr<Processor> makeSpringtide();     Info springtideInfo();
    /** The self-test listens to one of Springtide's springs (0 to 2), or to all again (-1). */
    void springtideSoloForTest (Processor&, int spring);
    std::unique_ptr<Processor> makeEscapement();     Info escapementInfo();
    /** The self-test listens to one of Escapement's filters (0 upper, 1 lower), or to both again (-1). */
    void escapementSoloForTest (Processor&, int filter);
    std::unique_ptr<Processor> makeNoctiluca();      Info noctilucaInfo();
    std::unique_ptr<Processor> makePalimpsest();     Info palimpsestInfo();
    // Miniatures stage 2: the instruments (Instrument.h)
    std::unique_ptr<Processor> makeQuintile();       Info quintileInfo();
    /** How much one of Quintile's open strings (0 to 4) is ringing: its peak over the last block. */
    double quintileOpenStringLevelForTest (Processor&, int openString);
    std::unique_ptr<Processor> makeNodaline();       Info nodalineInfo();
    std::unique_ptr<Processor> makeDrumlin();        Info drumlinInfo();
    std::unique_ptr<Processor> makeLevanter();       Info levanterInfo();
    std::unique_ptr<Processor> makeCantoria();       Info cantoriaInfo();
    /** Cantoria, for the self-test: the note each voice (bass, baritone, tenor, countertenor, alto, soprano) sings,
        -1 if silent; and one voice heard alone (-1: all). */
    std::array<int, 6> cantoriaSingingForTest (Processor&);
    void cantoriaSoloForTest (Processor&, int voice);
    std::unique_ptr<Processor> makeVolery();         Info voleryInfo();
    std::unique_ptr<Processor> makeMesonych();       Info mesonychInfo();    // a colossal squid: a sub bass played from the keys
    /** What Mesonych is doing now (false: not a Mesonych). For the self-test. */
    bool mesonychStateForTest (Processor&, mesonych::State&);
    /** Volery, for the self-test: how far the farthest tone of any sounding flock is from its note, in cents. */
    double voleryWidestForTest (Processor&);
    int voleryTonesForTest (Processor&);      // the tones in the first sounding flock
    std::unique_ptr<Processor> makeEphemeris();      Info ephemerisInfo();
    std::unique_ptr<Processor> makeNomos();          Info nomosInfo();
    std::unique_ptr<Processor> makeYenisei();        Info yeniseiInfo();
    std::unique_ptr<Processor> makeYeniseiMouth();   Info yeniseiMouthInfo();
    std::pair<double, int> yeniseiSings (Processor&);     // the drone now, and the harmonic that sings
    std::unique_ptr<Processor> makeChelys();         Info chelysInfo();          // the strings: violin, viola, cello, contrabass
    std::unique_ptr<Processor> makeDonax();          Info donaxInfo();           // the woodwinds: piccolo, flutes, oboe, cor anglais, clarinets, bassoons
    std::unique_ptr<Processor> makeCharonia();       Info charoniaInfo();        // the brass: trumpets, horn, trombones, tubas
    std::unique_ptr<Processor> makePraya();          Info prayaInfo();           // an orchestra: strings, woodwinds and brass, in thirteen sections

    /** Space: opens the DAW's space capture (set by the app), and where captured spaces are kept. */
    std::function<void()>& spaceCaptureHook();
    juce::File spaceLibraryFolder();

    // self-test access
    std::vector<double> haloNotesForTest (Processor&);
    int haloHeardForTest (Processor&);
    bool spaceWaitForTest (Processor&, int ms);
    void spaceLoadForTest (Processor&, const juce::File&);
    int wordlengthBitsForTest (float);
    int wordlengthBitsForTest64 (double);      // main line, 16 Dec: a 64-bit sample read at its own precision
    juce::String loudnessReportForTest (Processor&);
    void loudnessPumpForTest (Processor&);

    double compressorAutoMakeupForTest (double thr, double ratio, double knee);
    double limiterLoudnessForTest (Processor&);
    double limiterTruePeakForTest (Processor&);
    /** The magnitude (dB) of the Passive EQ and the Desk's EQ and filters at a frequency, from their parameters as set. */
    double passiveEqResponseForTest (Processor&, double hz);
    double deskResponseForTest (Processor&, double hz);

    /** Spot Aligner (PanNoir): directivity presets, each Neumann model by its published polar pattern
        (an index into the Pair pattern list: omni, subcardioid, cardioid, supercardioid, hypercardioid, figure-8). */
    struct DirectivityPreset { const char* model; int pattern; };
    const std::vector<DirectivityPreset>& neumannDirectivity();

    /** Spot Aligner (PanNoir's Compute Mic Position): from a test signal on the timeline (a clap or click made at
        the spot mic), recorded on the spot mic and on the main pair, the spot's distances to the pair's two capsules
        and its position (across, out), for a pair of this spacing and a spot this much lower or higher. */
    struct SpotPlacement { bool ok = false; double dL = 0, dR = 0, x = 0, y = 0, confidence = 0; juce::String why; };
    /** What the comparison works in, kept from one to the next when several are made: at 10 s a time it is about 50 MB, and a Mac
        does not take back at once what is let go of each time. */
    struct SpotWork
    {
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> a, b;
        std::vector<juce::dsp::Complex<float>> fa, fb, r, out;
    };
    SpotPlacement computeSpotPosition (const float* spot, const float* mainL, const float* mainR, int n, double rate,
                                       double spacing, double heightDiff, double tempC, SpotWork* work = nullptr);
    double spotPatternGainForTest (int pattern, double offAxisDegrees);

    /** GCC-PHAT lag used by the Spot Aligner's Learn (exposed for the self-test). */
    double spotLagForTest (const float* spot, const float* main, int n, double rate, double& confidence);
}

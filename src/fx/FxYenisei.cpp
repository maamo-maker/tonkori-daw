#include "FxProcessors.h"
#include "FxUI.h"
#include "Miniature.h"
#include "NomosDsp.h"
#include "YeniseiDsp.h"

/*  Yenisei: a throat singer (YeniseiDsp.h). Two plug-ins with one mouth:
    - Yenisei, an instrument. The lowest key held is the drone; what is sung over it is the wave's (a Nomos wave picks
      the overtone, step by step), the higher keys', or a knob's.
    - Yenisei Mouth, an effect. The sound that comes in is put where the voice was, and the mouth sings on it.
    The river Yenisei rises in Tuva. */

namespace tonkori::fx
{
    namespace
    {
        namespace ye = yenisei;
        namespace no = nomos;
        namespace col = tonkori::ui::colours;

        class Yenisei : public Processor
        {
        public:
            enum Song { byWave, byNotes, byHand };

            explicit Yenisei (bool asEffect) : Processor (info (asEffect), layout (asEffect)), effect (asEffect)
            {
                for (auto [p, id] : std::initializer_list<std::pair<std::atomic<float>**, const char*>> { { &styleP, "style" }, { &songP, "song" }, { &ladderP, "ladder" }, { &overtoneP, "overtone" }, { &waveP, "wave" }, { &frameP, "frame" }, { &cycleP, "cycle" }, { &stepP, "step" },
                                                { &droneP, "drone" }, { &holdP, "hold" }, { &focusP, "focus" }, { &balanceP, "balance" }, { &growlP, "growl" }, { &shakeP, "shake" }, { &glideP, "glide" } }) *p = rawPtr (id);
                if (! effect) { singersP = rawPtr ("singers"); attackP = rawPtr ("attack"); releaseP = rawPtr ("release"); breathP = rawPtr ("breath"); }
                no::WaveReach::get();
            }

            static Info info (bool asEffect)
            {
                Info i { asEffect ? "fx.yenisei" : "inst.yenisei", asEffect ? "Yenisei Mouth" : "Yenisei", asEffect ? "Creative & Multi-FX" : "Instruments", "Tonkori original",
                         asEffect ? "Your sound through a throat singer's mouth: overtones picked out one by one, a melody" : "A throat singer: one low note, and a melody made of its overtones" };
                if (! asEffect) { i.kind = Info::Kind::instrument; i.libraryCategory = "Other instruments"; }
                i.width = 980; i.height = 470;
                return i;
            }

            static Layout layout (bool asEffect)
            {
                Layout l; juce::StringArray styleList, ladderList, waves, cycles, rates;
                for (auto* s : ye::styleNames) styleList.add (s); for (auto& s : ye::ladders) ladderList.add (s.name); for (auto* w : no::waveNames) waves.add (w); for (auto& c : no::cycles) cycles.add (c.name); for (auto& r : no::rates) rates.add (r.name);
                auto pct = [&] (const char* id, const char* name, float def) { l.add (floatParam (id, name, { 0.0f, 100.0f, 0.1f }, def, pctText, "%")); };
                auto ms = [&] (const char* id, const char* name, float lo, float hi, float def) { l.add (floatParam (id, name, juce::NormalisableRange<float> (lo, hi, 0.1f, 0.4f), def, msText, "ms")); };
                l.add (choiceParam ("style", "Style", styleList, ye::sygyt));
                l.add (choiceParam ("song", "Song", { "The wave", "The notes", "By hand" }, byWave));
                l.add (choiceParam ("ladder", "Ladder", ladderList, 0));
                l.add (floatParam ("overtone", "Overtone", { 4.0f, 16.0f, 0.01f }, 8.0f, [] (float v, int) { return tonkori::numbers::upTo (v, 2); }));
                l.add (choiceParam ("wave", "Wave", waves, 88));
                pct ("frame", "Frame", 40.0f);
                l.add (choiceParam ("cycle", "Cycle", cycles, 5));
                l.add (choiceParam ("step", "Step", rates, 8));
                l.add (floatParam ("drone", "Drone", { 28.0f, 64.0f, 1.0f }, asEffect ? 45.0f : 41.0f, [] (float v, int) { return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 4); }));
                l.add (boolParam ("hold", "Hold the drone", asEffect));
                pct ("focus", "Focus", 60.0f);
                l.add (floatParam ("balance", "Balance", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("even") : v < 0.0f ? tonkori::numbers::upTo (-v, 1) + " % drone" : tonkori::numbers::upTo (v, 1) + " % song"; }));
                pct ("growl", "Growl", 0.0f); pct ("shake", "Shake", 0.0f);
                ms ("glide", "Glide", 5.0f, 600.0f, 70.0f);
                if (! asEffect)
                {
                    l.add (floatParam ("singers", "Singers", { 1.0f, 3.0f, 1.0f }, 1.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }));
                    ms ("attack", "Attack", 2.0f, 2000.0f, 80.0f); ms ("release", "Release", 10.0f, 4000.0f, 300.0f); pct ("breath", "Breath", 12.0f);
                }
                return l;
            }

            bool handsAnswerMidi() const override { return true; }          // the effect takes notes too
            bool processesInDouble() const override { return true; }
            double getTailLengthSeconds() const override { return effect ? 0.4 : (double) releaseP->load() * 0.004; }
            std::unique_ptr<juce::Component> createPanel() override;

            void prepare (double rate, int maxBlock, int channels) override
            {
                fs = rate; widen.prepare (channels, 1, maxBlock); filters.assign ((size_t) juce::jmax (1, channels), {});
                resetState();
            }
            void resetState() override
            {
                for (int i = 0; i < ye::maxSingers; ++i) throats[(size_t) i].prepare (fs, 0x7E1155ull + (std::uint64_t) i * 977u);
                for (auto& f : filters) f.reset();
                held.fill (0); heldCount = 0; gate = 0.0; env = 0.0; clock = 0.0; focusHz = 0.0; bend = 0.0; velocity = 0.8; growlPhase = 0.0; left = 0; sung = 8; lowOfBreath = 0.0; ppq = 0.0; pulse = pulseNow = 1.0;
                fresh = true; f0 = ye::noteHz ((double) droneP->load());
            }
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override { widen.run (io, key, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>*) { render (d); }); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }

            // For the window and the tests
            struct Seen { double f0 = 0.0, focus = 0.0; int harmonic = 8; double level = 0.0; };
            Seen seen() const noexcept { return { seenF0.load(), seenFocus.load(), seenHarmonic.load(), seenLevel.load() }; }
            bool silent() const noexcept { return seenLevel.load() <= 0.0 && ! effect; }
            ye::Mouth mouthNow() const noexcept { ye::Mouth m; const auto s = shape(); m.lowHz = s.low; m.lowGain = s.lowGain * lowShare(); m.focusHz = juce::jmax (100.0, seenFocus.load()); m.width = s.width; m.focusGain = s.focus + songShare(); m.top = s.top; return m; }
            ye::Shape shape() const noexcept
            {
                auto s = ye::shapes[(size_t) juce::jlimit (0, (int) ye::styles - 1, juce::roundToInt (styleP->load()))];
                const double sharp = (double) focusP->load() * 0.01;             // 60 is the style as it stands
                s.width *= std::exp2 ((0.6 - sharp) * 3.0); s.focus += (sharp - 0.6) * 20.0;
                s.half = juce::jlimit (0.0, 1.0, s.half + (double) growlP->load() * 0.01); s.trill = juce::jlimit (0.0, 1.0, s.trill + (double) shakeP->load() * 0.01);
                return s;
            }
            const bool effect;

        private:
            Widen widen; std::array<ye::Throat, ye::maxSingers> throats; std::vector<ye::MouthFilter> filters;
            std::atomic<float>* styleP = nullptr, * songP = nullptr, * ladderP = nullptr, * overtoneP = nullptr, * waveP = nullptr, * frameP = nullptr, * cycleP = nullptr, * stepP = nullptr, * droneP = nullptr, * holdP = nullptr, * focusP = nullptr, * balanceP = nullptr,
                              * growlP = nullptr, * shakeP = nullptr, * glideP = nullptr, * singersP = nullptr, * attackP = nullptr, * releaseP = nullptr, * breathP = nullptr;
            double fs = 48000.0, f0 = 110.0, focusHz = 880.0, gate = 0.0, env = 0.0, bend = 0.0, velocity = 0.8, growlPhase = 0.0, clock = 0.0, lowOfBreath = 0.0, pulse = 1.0, pulseNow = 1.0;
            std::array<std::uint8_t, 32> held {}; int heldCount = 0, left = 0, sung = 8; bool fresh = true, running = false; double tempo = 120.0, bar = 4.0, ppq = 0.0, perSample = 0.0;
            std::atomic<double> seenF0 { 110.0 }, seenFocus { 880.0 }, seenLevel { 0.0 }; std::atomic<int> seenHarmonic { 8 };
            ye::Mouth mouth; ye::Shape now;

            double lowShare() const noexcept { const double b = (double) balanceP->load() * 0.01; return b > 0.0 ? std::pow (10.0, -b * 24.0 / 20.0) : 1.0; }
            double songShare() const noexcept { const double b = (double) balanceP->load() * 0.01; return b < 0.0 ? b * 24.0 : b * 6.0; }

            void handle (const juce::MidiMessage& m) noexcept
            {
                if (m.isNoteOn())
                {
                    const auto n = (std::uint8_t) m.getNoteNumber(); lift (n);
                    if (heldCount < (int) held.size()) { int k = heldCount; while (k > 0 && held[(size_t) k - 1] > n) { held[(size_t) k] = held[(size_t) k - 1]; --k; } held[(size_t) k] = n; ++heldCount; }
                    if (heldCount == 1 || env < 0.01) velocity = m.getFloatVelocity(); left = 0;
                }
                else if (m.isNoteOff()) { lift ((std::uint8_t) m.getNoteNumber()); left = 0; }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) { heldCount = 0; left = 0; }
                else if (m.isPitchWheel()) bend = (m.getPitchWheelValue() - 8192) / 8192.0 * 2.0;
            }
            void lift (std::uint8_t n) noexcept { for (int i = 0; i < heldCount; ++i) if (held[(size_t) i] == n) { for (int k = i; k + 1 < heldCount; ++k) held[(size_t) k] = held[(size_t) k + 1]; --heldCount; return; } }

            /** The drone: the lowest key's note in the octave that starts at Drone, or Drone itself when it is held there. */
            double droneNote() const noexcept
            {
                const double base = (double) droneP->load();
                if (holdP->load() > 0.5f || heldCount == 0) return base;
                double n = held[0]; while (n < base) n += 12.0; while (n >= base + 12.0) n -= 12.0; return n;
            }

            /** Every 32 samples: where the drone, the focus and the mouth are going. */
            void move() noexcept
            {
                now = shape(); left = ye::segment;
                const double seconds = ye::segment / fs;
                if (heldCount > 0 || effect || fresh) { const double to = ye::noteHz (droneNote() + bend); f0 = fresh ? to : f0 + (to - f0) * (1.0 - std::exp (-seconds / 0.03)); }
                const auto& ladder = ye::ladders[(size_t) juce::jlimit (0, ye::numLadders - 1, juce::roundToInt (ladderP->load()))];
                const int song = juce::roundToInt (songP->load()); double want = 8.0;
                if (song == byHand) want = (double) overtoneP->load();
                else if (song == byNotes)
                {
                    const bool keyIsDrone = holdP->load() <= 0.5f;
                    if (heldCount > (keyIsDrone ? 1 : 0)) sung = ye::harmonicFor (ye::noteHz (held[(size_t) heldCount - 1]), ye::noteHz (droneNote()), ladder);
                    want = sung;
                }
                else
                {
                    // the wave, read in steps as Nomos reads it; its height is a rung of the ladder
                    const double len = no::Settings::rate (juce::roundToInt (stepP->load())), q = no::cycles[(size_t) juce::jlimit (0, no::numCycles - 1, juce::roundToInt (cycleP->load()))].quarters, cycle = q > 0.0 ? q : -q * bar;
                    const double at = std::floor (ppq / len + 1.0e-7) * len;
                    const double y = 0.5 + 0.5 * no::waveAt (juce::roundToInt (waveP->load()), (double) frameP->load() * 0.01, at / cycle + 1.0e-9);
                    want = ladder.step[(size_t) juce::jlimit (0, ladder.count - 1, (int) std::floor (y * ladder.count * 0.9999))];
                }
                seenHarmonic.store (juce::roundToInt (want));
                if (now.trill > 0.0)
                {
                    // borbangnadyr: the focus shakes to the next harmonic and back, six or seven times a second
                    const double t = clock * 6.6; want += now.trill * 0.5 * (1.0 + std::sin (ye::twoPi * t)) * (std::sin (ye::twoPi * t * 0.31) > -0.5 ? 1.0 : 0.25);
                }
                const double to = want * f0, coef = fresh ? 1.0 : 1.0 - std::exp (-seconds / juce::jmax (0.001, (double) glideP->load() * 0.001 * 0.4));
                focusHz = fresh ? to : focusHz * std::pow (to / juce::jmax (1.0, focusHz), coef);
                mouth.lowHz = now.low; mouth.lowGain = now.lowGain * lowShare(); mouth.focusHz = focusHz; mouth.width = now.width; mouth.focusGain = now.focus + songShare(); mouth.top = now.top;
                pulse = 1.0;
                if (now.gallop > 0.0)
                {
                    // ezengileer: long, short, short, in time with the session
                    const double x = ppq - std::floor (ppq), hit = x < 0.5 ? x / 0.5 : (x < 0.75 ? (x - 0.5) / 0.25 : (x - 0.75) / 0.25), depth = now.gallop * (x < 0.5 ? 1.0 : 0.7);
                    mouth.focusGain -= depth * 12.0 * (1.0 - std::exp (-4.0 * hit)); pulse = 1.0 + 0.3 * now.gallop - 0.9 * depth * (1.0 - std::exp (-4.0 * hit));
                }
                gate = effect ? 1.0 : (heldCount > 0 ? 1.0 : 0.0);
                clock += seconds; ppq += ye::segment * perSample; fresh = false;
                seenF0.store (f0); seenFocus.store (focusHz); tell (0, f0); tell (1, focusHz); tell (3, seenHarmonic.load());
            }

            void render (juce::AudioBuffer<double>& io)
            {
                const int n = io.getNumSamples(), ch = io.getNumChannels();
                bool rolling = false; double at = 0.0;
                if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition())
                {
                    if (auto b = pos->getBpm()) if (*b > 1.0) tempo = *b;
                    if (auto ts = pos->getTimeSignature()) if (ts->numerator > 0 && ts->denominator > 0) bar = ts->numerator * 4.0 / ts->denominator;
                    if (auto p = pos->getPpqPosition()) { at = *p; rolling = pos->getIsPlaying(); }
                }
                perSample = tempo / (60.0 * fs);
                if (rolling) ppq = at + left * perSample;                     // the wave is where the session is; stopped, it goes on by itself
                running = rolling;
                int from = 0;
                if (auto* midi = blockMidi())
                    for (const auto meta : *midi) { const int k = juce::jlimit (0, n, meta.samplePosition); if (k > from) { span (io, from, k, ch); from = k; } handle (meta.getMessage()); }
                if (from < n) span (io, from, n, ch);
                seenLevel.store (env);
            }

            void span (juce::AudioBuffer<double>& io, int from, int to, int ch) noexcept
            {
                if (effect)
                {
                    for (int i = from; i < to; ++i)
                    {
                        if (left <= 0) { move(); for (auto& f : filters) f.set (mouth, fs); }
                        --left; pulseNow += 0.004 * (pulse - pulseNow);
                        // the false folds: every second beat of the voice weaker, so an octave under appears
                        growlPhase += juce::MathConstants<double>::pi * f0 / fs; if (growlPhase > ye::twoPi) growlPhase -= ye::twoPi;
                        const double beat = 1.0 - now.half * 0.5 * (1.0 + std::sin (growlPhase));
                        for (int c = 0; c < ch && c < (int) filters.size(); ++c) { auto& s = io.getWritePointer (c)[i]; s = filters[(size_t) c].tick (s * beat) * pulseNow; }
                    }
                    return;
                }
                const int singers = juce::jlimit (1, ye::maxSingers, juce::roundToInt (singersP->load()));
                const double up = 1.0 - std::exp (-1.0 / (juce::jmax (0.0005, (double) attackP->load() * 0.001 * 0.35) * fs)), down = 1.0 - std::exp (-1.0 / (juce::jmax (0.002, (double) releaseP->load() * 0.001 * 0.35) * fs));
                static constexpr double apart[] { 1.0, 1.0042, 0.9961 }, place[] { 0.5, 0.25, 0.75 };
                for (int i = from; i < to; ++i)
                {
                    if (left <= 0)
                    {
                        const bool starts = env < 1.0e-6 && heldCount > 0; if (starts) fresh = true;
                        move();
                        for (int v = 0; v < singers; ++v) { auto m = mouth; m.focusHz *= apart[v]; throats[(size_t) v].aim (f0 * apart[v], m, now.half, 1.0, 0.16 / std::sqrt ((double) singers)); }
                    }
                    --left; pulseNow += 0.004 * (pulse - pulseNow);
                    env += (gate * (0.35 + 0.65 * velocity) - env) * (gate > 0.0 ? up : down);
                    if (env < 1.0e-7 && gate <= 0.0) { env = 0.0; for (int c = 0; c < ch; ++c) io.getWritePointer (c)[i] = 0.0; continue; }
                    double l = 0.0, r = 0.0;
                    for (int v = 0; v < singers; ++v) { const double y = throats[(size_t) v].tick(), p = singers == 1 ? 0.5 : place[v]; l += y * std::sqrt (2.0 * (1.0 - p)); r += y * std::sqrt (2.0 * p); }
                    // air: noise that the voice lets through
                    const double white = throats[0].bipolar(); lowOfBreath += 0.35 * (white - lowOfBreath); const double air = (double) breathP->load() * 0.01 * 0.03 * (white - lowOfBreath);
                    l = (l + air) * env * pulseNow; r = (r + air) * env * pulseNow;
                    if (ch == 1) io.getWritePointer (0)[i] = 0.5 * (l + r);
                    else for (int c = 0; c < ch; ++c) io.getWritePointer (c)[i] = c == 0 ? l : c == 1 ? r : 0.0;
                }
            }
        };

        //==============================================================================
        /** The picture: the drone's harmonics as lines, as loud as they come out; the mouth over them; the one that sings, numbered. */
        class SongStage : public juce::Component
        {
        public:
            explicit SongStage (Yenisei& y) : song (y), vblank (this, [this] { tick(); }) { setOpaque (true); last = song.seen(); trail.fill ((float) last.harmonic); }
            void tick()
            {
                const auto s = song.seen();
                if (s.focus != last.focus || s.f0 != last.f0 || s.level != last.level || s.harmonic != last.harmonic || ! drawn) { last = s; trail[(size_t) (at++ % trail.size())] = (float) (s.focus / juce::jmax (1.0, s.f0)); drawn = true; repaint(); }
            }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (col::lane); const auto all = getLocalBounds().toFloat(); g.setColour (col::line); g.drawRect (all, 1.0f);
                auto r = all.reduced (16.0f, 12.0f); auto right = r.removeFromRight (190.0f); r.removeFromRight (16.0f); r.removeFromTop (16.0f); auto foot = r.removeFromBottom (18.0f);
                const double top = 18.0; const auto m = song.mouthNow(); const auto shape = song.shape();
                auto xOf = [&] (double n) { return r.getX() + (float) (n / top) * r.getWidth(); };
                double most = 1.0e-9; for (int k = 1; k <= 36; ++k) most = std::max (most, level (m, shape, k));
                auto yOf = [&] (double v) { const double db = 20.0 * std::log10 (std::max (1.0e-6, v / most)); return r.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 60.0) / 60.0) * r.getHeight(); };
                for (int db = 0; db <= 60; db += 20) { const float y = r.getY() + (float) db / 60.0f * r.getHeight(); g.setColour (col::line); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); }
                juce::Path mouthLine; for (int i = 0; i <= 360; ++i) { const double n = 0.5 + (top - 0.5) * i / 360.0; const juce::Point<float> p (xOf (n), yOf (m.at (n * last.f0) * 2.0 / (2.0 * n))); if (i == 0) mouthLine.startNewSubPath (p); else mouthLine.lineTo (p); }
                auto fill = mouthLine; fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (xOf (0.5), r.getBottom()); fill.closeSubPath(); const double f0 = last.f0; tonkori::ui::spectral::fillUnder (g, fill, tonkori::ui::spectral::along (r.getX(), r.getRight(), [f0, top] (double u) { return u * top * f0; }, col::lane, 0.3f), sing().withAlpha (0.10f)); g.setColour (sing().withAlpha (0.75f)); g.strokePath (mouthLine, juce::PathStrokeType (1.2f));
                g.setFont (tonkori::ui::mono (10.0f));
                for (int k = 1; k <= 36; ++k)
                {
                    const double v = level (m, shape, k); if (v <= 0.0) continue; const double n = k * 0.5; const bool own = k % 2 == 0, sings = own && std::abs (n - last.focus / juce::jmax (1.0, last.f0)) < 0.5;
                    // (the overtone that is sung stands in the song's own colour; the others in the colour of their pitch)
                    g.setColour (sings ? sing() : ! own ? col::textFaint : tonkori::ui::spectral::inSpectra() ? tonkori::ui::spectral::pitchOn (n * last.f0, col::lane) : col::text); const float w = sings ? 4.0f : own ? 2.0f : 1.2f; g.fillRect (xOf (n) - w * 0.5f, yOf (v), w, r.getBottom() - yOf (v));
                    if (own && n <= 17.0) { g.setColour (sings ? sing() : col::textFaint); g.drawText (juce::String ((int) n), juce::Rectangle<float> (xOf (n) - 12.0f, foot.getY() + 3.0f, 24.0f, 14.0f), juce::Justification::centred); }
                }
                g.setColour (col::textDim); g.setFont (tonkori::ui::font (12.0f));
                g.drawText (juce::MidiMessage::getMidiNoteName (juce::roundToInt (69.0 + 12.0 * std::log2 (juce::jmax (1.0, last.f0) / 440.0)), true, true, 4) + ", " + tonkori::numbers::fixed (last.f0, 1) + " Hz, and its harmonics", juce::Rectangle<float> (r.getX(), all.getY() + 8.0f, 360.0f, 16.0f), juce::Justification::centredLeft);
                // the song, the last few seconds of it: which overtone
                g.setColour (col::line); g.fillRect (right.getX() - 8.0f, right.getY(), 1.0f, right.getHeight());
                auto t = right.withTrimmedTop (44.0f); g.setColour (sing()); g.setFont (tonkori::ui::font (32.0f, true)); g.drawText (juce::String (last.harmonic), right.withHeight (38.0f).withWidth (52.0f), juce::Justification::centredLeft);
                g.setColour (col::textDim); g.setFont (tonkori::ui::font (12.0f)); g.drawText (noteOf (last.harmonic) + ", " + tonkori::numbers::fixed (last.focus, 0) + " Hz", right.withHeight (38.0f).withTrimmedLeft (54.0f), juce::Justification::centredLeft);
                for (int k = 4; k <= 16; ++k) { const float y = t.getBottom() - (float) (k - 3.5) / 13.0f * t.getHeight(); g.setColour (col::line); g.fillRect (t.getX() + 18.0f, y, t.getWidth() - 18.0f, 1.0f); g.setColour (k == last.harmonic ? sing() : col::textFaint); g.setFont (tonkori::ui::mono (9.5f)); g.drawText (juce::String (k), juce::Rectangle<float> (t.getX() - 4.0f, y - 6.0f, 18.0f, 12.0f), juce::Justification::centredRight); }
                juce::Path p; bool begun = false; const int len = (int) juce::jmin ((juce::int64) trail.size(), at);
                for (int i = 0; i < len; ++i) { const float n = trail[(size_t) ((at - len + i) % (juce::int64) trail.size())]; const juce::Point<float> q (t.getRight() - (float) (len - 1 - i) / (float) trail.size() * (t.getWidth() - 18.0f), t.getBottom() - (n - 3.5f) / 13.0f * t.getHeight()); if (! begun) { p.startNewSubPath (q); begun = true; } else p.lineTo (q); }
                g.setColour (sing()); g.strokePath (p, juce::PathStrokeType (1.6f));
            }
        private:
            Yenisei& song; Yenisei::Seen last; bool drawn = false; std::array<float, 360> trail {}; juce::int64 at = 0; juce::VBlankAttachment vblank;
            static juce::Colour sing() { return col::inkOn (miniui::roleColour (0), col::lane); }
            double level (const ye::Mouth& m, const ye::Shape& s, int k) const { const double f = k * 0.5 * last.f0; return (k % 2 == 0 ? 2.0 / k : s.half * 1.4 / k) * m.at (f); }
            juce::String noteOf (int n) const
            {
                const double note = 69.0 + 12.0 * std::log2 (juce::jmax (1.0, last.f0) * n / 440.0); const int near = juce::roundToInt (note), cents = juce::roundToInt ((note - near) * 100.0);
                return juce::MidiMessage::getMidiNoteName (near, true, true, 4) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents));
            }
        };

        class SongPanel : public juce::Component
        {
        public:
            explicit SongPanel (Yenisei& y) : stage (y), songBox ("Song"), mouthBox ("Mouth"), voiceBox (y.effect ? "Drone" : "Voice")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &stage, &songBox, &mouthBox, &voiceBox }) addAndMakeVisible (c);
                const auto s = miniui::roleColour (0), m = miniui::roleColour (1), v = miniui::roleColour (2);
                choice (y, songLow, "song", "What sings: a wave, step by step; the notes above the lowest key; or the Overtone knob"); choice (y, songLow, "wave", "The wave whose height picks the overtone"); choice (y, songLow, "step", "How often the overtone may change"); choice (y, songLow, "cycle", "How long the wave takes to go round");
                knob (y, songTop, "overtone", "Overtone", "By hand: the harmonic that sings, whole numbers in tune", s); knob (y, songTop, "frame", "Frame", "Where in the wave's table to read", s); knob (y, songTop, "glide", "Glide", "How long the tongue takes from one overtone to the next", s); choice (y, songTop, "ladder", "The harmonics a melody may use");
                choice (y, mouthLow, "style", "Khoomei: soft and even. Sygyt: a whistle over a quiet drone. Kargyraa: an octave under. Borbangnadyr: shaken. Ezengileer: a gallop, in time");
                knob (y, mouthTop, "focus", "Focus", "How narrow the resonance is: up, it whistles; down, it is a vowel", m); knob (y, mouthTop, "balance", "Balance", "The drone against the song", m); knob (y, mouthTop, "growl", "Growl", "The false folds: every second beat of the voice weaker, an octave under", m); knob (y, mouthTop, "shake", "Shake", "Shakes the song to the next overtone and back", m);
                knob (y, voiceTop, "drone", "Drone", y.effect ? "The note whose harmonics are picked out: your sound's own note" : "Where the drone's octave begins: the lowest key is sung in it", v); toggle (y, voiceLow, "hold", "Hold the drone", "The drone stays on Drone's note, and every key is a note of the song");
                if (! y.effect) { knob (y, voiceTop, "singers", "Singers", "One, two or three, a little apart", v); knob (y, voiceTop, "attack", "Attack", "How the voice begins", v); knob (y, voiceTop, "release", "Release", "How it ends", v); knob (y, voiceTop, "breath", "Breath", "Air in the voice", v); }
            }
            void paint (juce::Graphics& g) override { g.fillAll (col::bg); }
            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 10); stage.setBounds (r.removeFromTop (264)); r.removeFromTop (10); const int voiceW = voiceTop.size() > 1 ? 308 : 150;
                voiceBox.setBounds (r.removeFromRight (voiceW)); r.removeFromRight (8); mouthBox.setBounds (r.removeFromRight (236)); r.removeFromRight (8); songBox.setBounds (r);
                put (songBox, songTop, {}); put (mouthBox, mouthTop, mouthLow); put (voiceBox, voiceTop, voiceLow);
                // Song's four lists, each the width its words need, the wave's the rest
                auto c = songBox.contentInParent(); c = c.removeFromBottom (30).withSizeKeepingCentre (c.getWidth(), 22);
                songLow[0]->setBounds (c.removeFromLeft (98)); c.removeFromLeft (6); songLow[3]->setBounds (c.removeFromRight (86)); c.removeFromRight (6); songLow[2]->setBounds (c.removeFromRight (74)); c.removeFromRight (6); songLow[1]->setBounds (c);
            }
        private:
            SongStage stage; ui::Section songBox, mouthBox, voiceBox; juce::OwnedArray<juce::Component> owned; std::vector<juce::Component*> songTop, songLow, mouthTop, mouthLow, voiceTop, voiceLow;
            static void put (ui::Section& box, const std::vector<juce::Component*>& top, const std::vector<juce::Component*>& low) { auto c = box.contentInParent(); ui::CellStyle st; st.knobH = 88; ui::layoutCells (c.removeFromTop (c.getHeight() - 30), top, st); if (! low.empty()) ui::layoutCells (c, low, st); }
            void knob (Yenisei& y, std::vector<juce::Component*>& to, const char* id, const char* label, const char* tip, juce::Colour c) { auto* k = new ui::Knob (y, id, label, c); k->slider.setTooltip (tip); k->setComponentID (juce::String ("yenisei.") + id); owned.add (k); addAndMakeVisible (k); to.push_back (k); }
            void choice (Yenisei& y, std::vector<juce::Component*>& to, const char* id, const char* tip) { auto* k = new ui::Choice (y, id); k->setTooltip (tip); k->setComponentID (juce::String ("yenisei.") + id); owned.add (k); addAndMakeVisible (k); to.push_back (k); }
            void toggle (Yenisei& y, std::vector<juce::Component*>& to, const char* id, const char* label, const char* tip) { auto* k = new ui::Toggle (y, id, label); k->setTooltip (tip); k->setComponentID (juce::String ("yenisei.") + id); owned.add (k); addAndMakeVisible (k); to.push_back (k); }
        };

        std::unique_ptr<juce::Component> Yenisei::createPanel() { return std::make_unique<SongPanel> (*this); }
    }

    std::unique_ptr<Processor> makeYenisei()      { return std::make_unique<Yenisei> (false); }
    std::unique_ptr<Processor> makeYeniseiMouth() { return std::make_unique<Yenisei> (true); }
    Info yeniseiInfo()                            { return Yenisei::info (false); }
    Info yeniseiMouthInfo()                       { return Yenisei::info (true); }
    /** For the tests: the drone and the harmonic that sings now. */
    std::pair<double, int> yeniseiSings (Processor& p) { if (auto* y = dynamic_cast<Yenisei*> (&p)) return { y->seen().f0, y->seen().harmonic }; return { 0.0, 0 }; }
}

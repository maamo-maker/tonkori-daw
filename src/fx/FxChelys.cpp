#include "Chelys.h"
#include "FxProcessors.h"
#include "Fx64.h"

/*  Chelys: the processor (Chelys.h says what it is; chelys/ is what it plays; ChelysPanel.cpp is its window). */

namespace tonkori::fx
{
    namespace ch = chelys;

    namespace
    {
        /** How each of the four is usually played: what the window's "as it is" stands for. */
        struct Natural { double vibrato, speed, delay, tone; };
        constexpr Natural natural[ch::kinds] { { 0.40, 5.9, 0.15, 0.05 }, { 0.42, 5.7, 0.16, -0.10 }, { 0.42, 5.6, 0.18, -0.35 }, { 0.30, 5.0, 0.24, -0.35 } };

        juce::String signedText (float v, int)  { return (v > 0.05f ? "+" : "") + tonkori::numbers::upTo (v, 1); }
        juce::String plainPct (float v, int)    { return tonkori::numbers::upTo (v, 1) + " %"; }
        juce::String markText (float v, int)
        {
            const double u = -0.3 + 0.025 * v;
            const char* mark = u < -0.25 ? "ppp" : u < 0.2 ? "pp" : u < 0.62 ? "p" : u < 0.98 ? "mp" : u < 1.38 ? "mf" : u < 1.78 ? "f" : u < 2.12 ? "ff" : "fff";
            return juce::String (mark) + " " + tonkori::numbers::upTo (v, 1);
        }
        juce::String placeText (float v, int)   { return std::abs (v) < 0.5f ? juce::String ("usual") : tonkori::numbers::upTo (std::abs (v), 1) + (v > 0.0f ? " bridge" : " board"); }
        juce::String micText (float v, int)     { return v <= -59.5f ? juce::String ("off") : (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }
    }

    const std::array<const char*, Chelys::numParams>& Chelys::ids()
    {
        static const std::array<const char*, numParams> list {
            "instrument", "art", "dyn", "expr", "vib", "pos", "vibRate", "vibDelay", "vibAuto", "slides", "slur", "inton", "string", "open", "trillInt", "trillRate",
            "phrase", "bite", "attack", "press", "noise", "bowLen", "ring", "chord", "trem", "tight", "bowing", "dynFrom",
            "tone", "size", "symp", "human", "tune", "transp", "wolf", "mute", "players", "loose", "width",
            "reverb", "room", "close", "tree", "wide", "far", "bendRange", "velCurve", "keys", "mpe" };
        return list;
    }
    const std::array<const char*, ch::articulations>& Chelys::articulationNames()
    {
        static const std::array<const char*, ch::articulations> list { "Legato", "Long", "Marcato", "Flautando", "Sul ponticello", "Tremolo", "Trill", "Harmonics", "Staccato", "Spiccato", "Pizzicato", "Snap pizzicato", "Col legno", "Harmonic slide", "Body taps" };
        return list;
    }

    Info Chelys::info()
    {
        Info i { "inst.chelys", "Chelys", "Instruments", "Tonkori original", "Violin, viola, cello and contrabass, a soloist or a section, in a room or alone" };
        i.kind = Info::Kind::instrument; i.libraryCategory = "Guitar & Strings"; i.titleTail = "strings: violin, viola, cello, contrabass";
        i.hasInOut = true; i.width = 1160; i.height = 664;
        return i;
    }

    Layout Chelys::layout()
    {
        Layout l;
        auto pct = [&] (const char* id, const char* name, float lo, float hi, float def, std::function<juce::String (float, int)> text = plainPct) { l.add (floatParam (id, name, { lo, hi, 0.1f }, def, std::move (text), "%")); };
        auto both = [&] (const char* id, const char* name) { l.add (floatParam (id, name, { -100.0f, 100.0f, 0.1f }, 0.0f, signedText)); };
        juce::StringArray arts; for (auto* a : articulationNames()) arts.add (a);
        juce::StringArray places; for (auto& r : ch::rooms) places.add (r.name);

        l.add (choiceParam ("instrument", "Instrument", { "Violin", "Viola", "Cello", "Contrabass" }, ch::cello));
        l.add (choiceParam ("art", "Articulation", arts, ch::legato));
        pct ("dyn", "Dynamics", 0.0f, 100.0f, 60.0f, markText); pct ("expr", "Expression", 0.0f, 100.0f, 100.0f); pct ("vib", "Vibrato", 0.0f, 200.0f, 100.0f);
        l.add (floatParam ("pos", "Bow place", { -100.0f, 100.0f, 0.1f }, 0.0f, placeText));

        pct ("vibRate", "Vibrato speed", 70.0f, 130.0f, 100.0f); pct ("vibDelay", "Vibrato onset", 0.0f, 400.0f, 100.0f); l.add (boolParam ("vibAuto", "Vibrato swells", true));
        pct ("slides", "Slides", 0.0f, 100.0f, 50.0f); both ("slur", "Slur speed"); pct ("inton", "Intonation drift", 0.0f, 100.0f, 50.0f);
        l.add (choiceParam ("string", "String", { "Any string", "First string", "Second string", "Third string", "Fourth string" }, 0)); l.add (boolParam ("open", "Avoid open strings", true));
        l.add (choiceParam ("trillInt", "Trill to", { "Half step", "Whole step" }, 1)); l.add (floatParam ("trillRate", "Trill speed", { 4.0f, 10.0f, 0.1f }, 6.6f, [] (float v, int) { return juce::String (v, 1) + " Hz"; }, "Hz"));

        pct ("phrase", "Phrasing", 0.0f, 100.0f, 50.0f); pct ("bite", "Bite", 0.0f, 200.0f, 100.0f); both ("attack", "Attack speed"); both ("press", "Bow weight"); pct ("noise", "Bow noise", 0.0f, 200.0f, 100.0f);
        pct ("bowLen", "Bow length", 50.0f, 250.0f, 100.0f); pct ("ring", "Ring", 30.0f, 250.0f, 100.0f); pct ("chord", "Chord roll", 0.0f, 250.0f, 100.0f);
        l.add (floatParam ("trem", "Tremolo speed", { 8.0f, 16.0f, 0.1f }, 12.5f, [] (float v, int) { return juce::String (v, 1) + " Hz"; }, "Hz")); pct ("tight", "Tightness", 0.0f, 100.0f, 60.0f);
        l.add (choiceParam ("bowing", "Bow changes", { "Bow as needed", "Slur", "Bow every note" }, 0)); l.add (choiceParam ("dynFrom", "Dynamics from", { "Touch, then the wheel", "The wheel", "Touch" }, 0));

        both ("tone", "Tone"); both ("size", "Body size"); pct ("symp", "Open strings answer", 0.0f, 100.0f, 50.0f); pct ("human", "Human", 0.0f, 200.0f, 100.0f);
        l.add (floatParam ("tune", "Tuning", { -50.0f, 50.0f, 0.1f }, 0.0f, [] (float v, int) { return "A " + juce::String (440.0 * std::exp2 (v / 1200.0), 1); }, "cents"));
        l.add (floatParam ("transp", "Transpose", { -24.0f, 24.0f, 1.0f }, 0.0f, [] (float v, int) { const int n = juce::roundToInt (v); return (n > 0 ? "+" : "") + juce::String (n) + " st"; }, "st"));
        pct ("wolf", "Wolf note", 0.0f, 100.0f, 0.0f); l.add (boolParam ("mute", "Mute", false));
        l.add (floatParam ("players", "Players", { 1.0f, (float) ch::mostPlayers, 1.0f }, 1.0f, [] (float v, int) { const int n = juce::roundToInt (v); return n == 1 ? juce::String ("soloist") : juce::String (n); }));
        pct ("loose", "Looseness", 0.0f, 100.0f, 50.0f); pct ("width", "Width", 0.0f, 100.0f, 50.0f);

        l.add (boolParam ("reverb", "Reverb", true)); l.add (choiceParam ("room", "Room", places, 0));
        for (auto [id, name, def] : { std::tuple { "close", "Near pair", -4.0f }, { "tree", "Tree", -1.0f }, { "wide", "Wide pair", -8.0f }, { "far", "Far pair", -11.0f } })
            l.add (floatParam (id, name, { -60.0f, 6.0f, 0.1f }, def, micText, "dB"));

        l.add (floatParam ("bendRange", "Bend range", { 1.0f, 24.0f, 1.0f }, 2.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " st"; }, "st"));
        l.add (floatParam ("velCurve", "Touch curve", { 0.4f, 2.0f, 0.01f }, 1.0f, [] (float v, int) { return juce::String (v, 2); }));
        l.add (boolParam ("keys", "Key switches", true)); l.add (boolParam ("mpe", "MPE", false));
        return l;
    }

    //==============================================================================
    Chelys::Chelys() : Processor (info(), layout())
    {
        for (size_t i = 0; i < live.size(); ++i) live[i] = rawPtr (ids()[i]);
        channelNote.fill (-1);
        ch::Workshop::get().join (this);
    }
    Chelys::~Chelys()
    {
        ch::Workshop::get().leave (this);
        for (auto* b : { now, next, leaving, incoming.exchange (nullptr), outgoing.exchange (nullptr) }) delete b;
    }

    double Chelys::getTailLengthSeconds() const
    {
        const double ringing = 1.5;
        return live[pReverb]->load() > 0.5f ? ch::rooms[juce::jlimit (0, ch::numRooms - 1, juce::roundToInt (live[pRoom]->load()))].seconds + ringing : ringing;
    }

    ch::Wanted Chelys::wantedNow() const noexcept
    {
        ch::Wanted w; w.kind = kindNow(); w.rate = rateNow; w.size = (double) live[pSize]->load() * 0.01; w.width = (double) live[pWidth]->load() * 0.01;
        w.room = live[pReverb]->load() > 0.5f ? juce::jlimit (0, ch::numRooms - 1, juce::roundToInt (live[pRoom]->load())) : -1;
        return w;
    }

    void Chelys::serve()
    {
        const std::lock_guard<std::mutex> hold (serving);
        delete outgoing.exchange (nullptr);
        if (! prepared) return;
        auto& shop = ch::Workshop::get(); const auto w = wantedNow(); const int generation = shop.generation();
        if (w == made && generation == madeGeneration) return;
        auto sounds = shop.make (w); made = w; madeGeneration = generation;
        if (sounds != nullptr) delete incoming.exchange (new Box { std::move (sounds) });
    }

    void Chelys::prepare (double rate, int maxBlock, int)
    {
        {
            const std::lock_guard<std::mutex> hold (serving);
            for (auto** b : { &now, &next, &leaving }) { delete *b; *b = nullptr; }
            delete incoming.exchange (nullptr); delete outgoing.exchange (nullptr);
            rateNow = rate; longest = juce::jmax (16, maxBlock); hop = ch::Bodies::blockFor (rate);
            for (auto* v : { &l, &r, &roomL, &roomR, &wideL, &wideR }) v->assign ((size_t) longest, 0.0);
            double most = 0.0; for (auto& room : ch::rooms) most = std::max (most, room.seconds);
            ensemble.prepare (rate); hall.prepare (hop, (int) (most * rate) + hop); hall.set (nullptr); prepared = true;
            // the instrument is ready when this returns: a session that is opened plays, and an export is whole
            auto& shop = ch::Workshop::get(); made = wantedNow(); madeGeneration = shop.generation();
            if (auto s = shop.make (made)) { next = new Box { std::move (s) }; swapIn(); }
        }
        resetState();
    }

    void Chelys::resetState()
    {
        for (auto& h : hand) h = {};
        wheel = pressed = 0.0; pedal = driven = false; keyArt = -1; artSeen = live[pArt]->load(); channelNote.fill (-1); touchQueue.reset();
        hand[handDyn].seen = live[pDyn]->load(); hand[handExpr].seen = live[pExpr]->load(); hand[handVib].seen = live[pVib]->load(); hand[handPos].seen = live[pPos]->load(); hand[handSlides].seen = live[pSlides]->load();
        if (next != nullptr && ensemble.ready()) swapIn();
        controls(); ensemble.rest(); hall.clear(); hall.levelsAtOnce();
        all = 1.0; const bool inRoom = now != nullptr && now->sounds->room != nullptr && live[pReverb]->load() > 0.5f; wet = inRoom ? 1.0 : 0.0; dry = 1.0 - wet; show();
    }

    //==============================================================================
    // The handing over, on the audio thread: what has come is taken when what it replaces has faded, and that is given back

    void Chelys::swapIn() noexcept
    {
        leaving = now; now = next; next = nullptr; const auto& s = *now->sounds; const auto* was = leaving != nullptr ? leaving->sounds.get() : nullptr;
        if (was == nullptr || was->bank != s.bank) { ensemble.take (*s.bank, *s.bodies); all = 1.0; }
        else if (was->bodies != s.bodies) ensemble.become (*s.bodies);
        if (was == nullptr || was->room != s.room) hall.set (s.room.get());
        shownFull.store (! s.bank->small); shownKind.store ((int) s.bank->kind);
    }

    void Chelys::settle() noexcept
    {
        if (leaving != nullptr && ! ensemble.changing() && outgoing.load() == nullptr) { outgoing.store (leaving); leaving = nullptr; }
        if (next == nullptr && leaving == nullptr) next = incoming.exchange (nullptr);
        if (next == nullptr) return;
        const auto* was = now != nullptr ? now->sounds.get() : nullptr; const auto& s = *next->sounds;
        // another instrument: when this one has faded; another room: when the one around it has
        if (was != nullptr && was->bank != s.bank && ensemble.isAwake() && all > 0.0) return;
        if (was != nullptr && was->room != s.room && was->room != nullptr && hall.heardAnything() && wet > 0.0) return;
        swapIn();
    }

    //==============================================================================
    /** A control that something outside moves too: the last of the two to move has it. */
    double Chelys::handed (HandKind h, Which p, double scale) noexcept
    {
        auto& k = hand[(size_t) h]; const float v = live[(size_t) p]->load();
        if (v != k.seen) { k.seen = v; k.has = false; }
        return k.has ? k.value : (double) v * scale;
    }

    int Chelys::articulation() const noexcept { return keyArt >= 0 ? keyArt : juce::jlimit (0, (int) ch::articulations - 1, juce::roundToInt (live[pArt]->load())); }

    void Chelys::controls() noexcept
    {
        auto v = [this] (Which p) { return (double) live[(size_t) p]->load(); };
        auto part = [&] (Which p) { return v (p) * 0.01; };
        auto set = [this] (ch::Setting s, double x) { ensemble.set (s, x); };
        const auto& own = natural[kindNow()];

        if (const float a = live[pArt]->load(); a != artSeen || forgetKey.exchange (false)) { artSeen = a; keyArt = -1; }
        const double dynamics = handed (handDyn, pDyn, 0.01);
        driven = driven || hand[handDyn].has || std::abs (v (pDyn) - 60.0) > 0.04;              // (moved from where it rests, by a hand or by the song)
        const int from = juce::roundToInt (v (pDynFrom)); const bool byTouch = from == 2 || (from == 0 && ! driven); shownTouch.store (byTouch);
        set (ch::dynamics, dynamics); set (ch::touch, byTouch ? 1.0 : 0.0);
        set (ch::expression, handed (handExpr, pExpr, 0.01));
        const double swaying = handed (handVib, pVib, 0.01) * own.vibrato; set (ch::vibrato, std::max (swaying, pressed));
        set (ch::bowPlace, handed (handPos, pPos, 0.01));
        set (ch::vibratoSpeed, part (pVibRate) * own.speed); set (ch::vibratoDelay, part (pVibDelay) * own.delay); set (ch::vibratoSwells, v (pVibAuto));
        set (ch::slides, handed (handSlides, pSlides, 0.01)); set (ch::slurSpeed, part (pSlur)); set (ch::intonation, part (pInton)); set (ch::onString, v (pString)); set (ch::avoidOpen, v (pOpen));
        set (ch::trillWidth, 1.0 + v (pTrillInt)); set (ch::trillSpeed, v (pTrillRate));
        set (ch::phrasing, part (pPhrase)); set (ch::bite, part (pBite)); set (ch::attackSpeed, part (pAttack)); set (ch::bowWeight, part (pPress)); set (ch::bowNoise, part (pNoise));
        set (ch::bowLength, part (pBowLen)); set (ch::ringing, part (pRing)); set (ch::chordRoll, part (pChord)); set (ch::tremoloSpeed, v (pTrem)); set (ch::tightness, part (pTight)); set (ch::bowChanges, v (pBowing));
        set (ch::tone, juce::jlimit (-1.3, 1.3, own.tone + part (pTone))); set (ch::sympathy, part (pSymp)); set (ch::human, part (pHuman)); set (ch::tuning, v (pTune) + nudge); set (ch::transpose, v (pTransp));
        set (ch::wolfNote, part (pWolf)); set (ch::mute, v (pMute)); set (ch::players, v (pPlayers)); set (ch::looseness, part (pLoose)); set (ch::stageWidth, part (pWidth));
        set (ch::bendRange, v (pBendRange)); set (ch::velocityCurve, v (pVelCurve)); set (ch::bend, wheel); set (ch::sustain, pedal ? 1.0 : 0.0);
        static constexpr Which mics[4] { pClose, pTree, pWide, pFar };
        for (int m = 0; m < 4; ++m) { const double db = v (mics[m]); hall.level (m, db <= -59.5 ? 0.0 : 0.56 * std::pow (10.0, db / 20.0)); }
        shownArt.store (articulation(), std::memory_order_relaxed);
    }

    void Chelys::note (int key, double velocity, bool on) noexcept
    {
        if (live[pKeys]->load() > 0.5f)
            if (const int k = key - firstSwitch (kindNow()); k >= 0 && k < (int) ch::articulations) { if (on) { keyArt = k; shownArt.store (k, std::memory_order_relaxed); } return; }
        ensemble.note (key, juce::jlimit (0.008, 1.0, velocity), on, articulation());
    }

    void Chelys::handle (const juce::MidiMessage& m) noexcept
    {
        const int channel = m.getChannel(); const bool each = live[pMpe]->load() > 0.5f && channel > 1;       // (MPE: every finger has a channel of its own)
        if (m.isNoteOn())       { note (m.getNoteNumber(), m.getFloatVelocity(), true); channelNote[(size_t) channel] = m.getNoteNumber(); }
        else if (m.isNoteOff()) { note (m.getNoteNumber(), 0.0, false); if (channelNote[(size_t) channel] == m.getNoteNumber()) channelNote[(size_t) channel] = -1; }
        else if (m.isPitchWheel())
        {
            const double x = (m.getPitchWheelValue() - 8192) / (m.getPitchWheelValue() >= 8192 ? 8191.0 : 8192.0);
            if (each) { if (const int n = channelNote[(size_t) channel]; n >= 0) ensemble.bendNote (n, x * 48.0); } else { wheel = x; ensemble.set (ch::bend, x); }
        }
        else if (m.isChannelPressure() || m.isAftertouch()) pressed = (m.isChannelPressure() ? m.getChannelPressureValue() : m.getAfterTouchValue()) / 127.0;
        else if (m.isProgramChange())                        { if (m.getProgramChangeNumber() < (int) ch::articulations) keyArt = m.getProgramChangeNumber(); }
        else if (m.isAllNotesOff() || m.isAllSoundOff())     { pedal = false; ensemble.set (ch::sustain, 0.0); ensemble.stop(); }
        else if (m.isController())
        {
            const double x = m.getControllerValue() / 127.0; auto take = [&] (HandKind h, double v) { auto& k = hand[(size_t) h]; k.value = v; k.has = true; };
            switch (m.getControllerNumber())
            {
                case 1: case 2: take (handDyn, x); driven = true; break;
                case 11: take (handExpr, x); break;
                case 21: take (handVib, 2.0 * x); break;
                case 74: take (handPos, 2.0 * x - 1.0); break;
                case 5:  take (handSlides, x); break;
                case 32: if (const int k = m.getControllerValue() - 1; k >= 0 && k < (int) ch::articulations) keyArt = k; break;
                case 64: pedal = m.getControllerValue() > 63; ensemble.set (ch::sustain, pedal ? 1.0 : 0.0); break;
                default: return;
            }
            controls();
        }
        else return;
        if (m.isChannelPressure() || m.isAftertouch() || m.isProgramChange()) controls();
    }

    void Chelys::choose (int a)
    {
        if (auto* p = apvts.getParameter ("art")) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) a)); p->endChangeGesture(); }
        forgetKey.store (true);
    }
    void Chelys::touchString (int n, double velocity, bool on, int onString)
    {
        const auto w = touchQueue.write (1); if (w.blockSize1 > 0) touches[(size_t) w.startIndex1] = { n, onString, (float) velocity, on ? Touch::on : Touch::off };
    }
    void Chelys::slideTouched (int n, double semitones)
    {
        const auto w = touchQueue.write (1); if (w.blockSize1 > 0) touches[(size_t) w.startIndex1] = { n, 0, (float) semitones, Touch::slide };
    }
    void Chelys::played (const Touch& t) noexcept
    {
        if (t.what == Touch::slide) { ensemble.bendNote (t.note, (double) t.value); return; }
        if (t.onString > 0) ensemble.set (ch::onString, t.onString);
        ensemble.note (t.note, (double) t.value, t.what == Touch::on, articulation());
        if (t.onString > 0) ensemble.set (ch::onString, (double) live[pString]->load());
    }

    //==============================================================================
    void Chelys::process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*)
    {
        // (a host without 64-bit blocks: the same sound, rounded once at the end)
        const int n = io.getNumSamples(), channels = juce::jmin (2, io.getNumChannels()); io.clear();
        for (int at = 0; at < n; at += longest)
        {
            const int m = juce::jmin (longest, n - at); double* two[2] { wideL.data(), wideR.data() }; juce::AudioBuffer<double> wide (two, channels, m); play (wide);
            for (int c = 0; c < channels; ++c) for (int i = 0; i < m; ++i) io.setSample (c, at + i, (float) two[c][i]);
        }
    }

    void Chelys::play (juce::AudioBuffer<double>& io)
    {
        const int n = io.getNumSamples(), channels = io.getNumChannels(); io.clear();
        if (! prepared || channels < 1) return;
        if (isNonRealtime()) serve();                                       // an export waits for what it needs
        settle(); controls();
        {
            const auto q = touchQueue.read (touchQueue.getNumReady());
            for (int i = 0; i < q.blockSize1; ++i) played (touches[(size_t) (q.startIndex1 + i)]);
            for (int i = 0; i < q.blockSize2; ++i) played (touches[(size_t) (q.startIndex2 + i)]);
        }

        double* out[2] { io.getWritePointer (0), channels > 1 ? io.getWritePointer (1) : nullptr };
        const double step = 1.0 / (0.012 * rateNow); auto near = [step] (double x, double to) { return to > x ? std::min (to, x + step) : std::max (to, x - step); };
        auto span = [&] (int from, int to)
        {
            while (from < to)
            {
                const int m = juce::jmin (to - from, longest); for (auto* v : { &l, &r, &roomL, &roomR }) std::fill (v->begin(), v->begin() + m, 0.0);
                ensemble.render (l.data(), r.data(), m);
                // what is played fades before another instrument takes its place; the room around it, before another room does
                const bool comes = next != nullptr && now != nullptr, room = now != nullptr && now->sounds->room != nullptr, reverb = live[pReverb]->load() > 0.5f;
                const double allTo = comes && next->sounds->bank != now->sounds->bank ? 0.0 : 1.0;
                if (all != 1.0 || allTo != 1.0) for (int i = 0; i < m; ++i) { all = near (all, allTo); l[(size_t) i] *= all; r[(size_t) i] *= all; }
                const double wetTo = room && reverb && ! (comes && next->sounds->room != now->sounds->room) ? 1.0 : 0.0, dryTo = room && reverb ? 0.0 : 1.0;
                if (wet > 0.0 || wetTo > 0.0) hall.run (l.data(), r.data(), roomL.data(), roomR.data(), m); else if (hall.heardAnything()) hall.clear();
                for (int i = 0; i < m; ++i)
                {
                    wet = near (wet, wetTo); dry = near (dry, dryTo);
                    const double a = l[(size_t) i] * dry * 0.7 + roomL[(size_t) i] * wet, b = r[(size_t) i] * dry * 0.7 + roomR[(size_t) i] * wet;
                    if (out[1] != nullptr) { out[0][from + i] = a; out[1][from + i] = b; } else out[0][from + i] = 0.5 * (a + b);
                }
                from += m;
            }
        };
        int at = 0;
        if (auto* midi = blockMidi())
            for (const auto meta : *midi) { const int k = juce::jlimit (0, n, meta.samplePosition); if (k > at) { span (at, k); at = k; } handle (meta.getMessage()); }
        if (at < n) span (at, n);
        show();
    }

    void Chelys::show() noexcept
    {
        auto put = [] (std::atomic<float>& to, double v) { to.store ((float) v, std::memory_order_relaxed); };
        if (! ensemble.ready()) return;
        const auto& m = ensemble.first(); int recorded = 0, newest = -1; double youngest = 0.25;
        for (int s = 0; s < ch::strings; ++s)
        {
            const auto x = ensemble.seen (s); const auto i = (size_t) s;
            put (shown.state[i], x.state); put (shown.note[i], x.note); put (shown.loud[i], x.loudness); put (shown.sway[i], x.sway); put (shown.answer[i], ensemble.swingOf (s));
        }
        for (auto& q : m.recorded) if (q.on) { ++recorded; if (q.age < youngest && q.s->what != ch::knock) { youngest = q.age; newest = juce::roundToInt (q.s->note + q.semitones); } }
        put (shown.bow, m.bowAt); put (shown.direction, m.direction); put (shown.dynamics, m.loud); put (shown.level, ensemble.level()); shown.last.store (m.last, std::memory_order_relaxed);
        shown.recorded.store (recorded, std::memory_order_relaxed); shown.recordedNote.store (newest, std::memory_order_relaxed);
    }

    std::unique_ptr<Processor> makeChelys() { return std::make_unique<Chelys>(); }
    Info chelysInfo()                       { return Chelys::info(); }
}

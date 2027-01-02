#include "Praya.h"
#include "FxProcessors.h"
#include "Fx64.h"

/*  Praya: the processor (Praya.h says what it is; orchestra/ is who plays it; PrayaPanel.cpp is its window). */

namespace tonkori::fx
{
    namespace ch = chelys;
    namespace wi = winds;
    namespace orch = orchestra;

    namespace
    {
        juce::String signedText (float v, int)  { return (v > 0.05f ? "+" : "") + tonkori::numbers::upTo (v, 1); }
        juce::String plainPct (float v, int)    { return tonkori::numbers::upTo (v, 1) + " %"; }
        juce::String markText (float v, int)
        {
            const double u = -0.3 + 0.025 * v;
            const char* mark = u < -0.25 ? "ppp" : u < 0.2 ? "pp" : u < 0.62 ? "p" : u < 0.98 ? "mp" : u < 1.38 ? "mf" : u < 1.78 ? "f" : u < 2.12 ? "ff" : "fff";
            return juce::String (mark) + " " + tonkori::numbers::upTo (v, 1);
        }
        juce::String levelText (float v, int)   { return v <= -59.5f ? juce::String ("off") : (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }
        /** How each string instrument is usually played (as in FxChelys.cpp). */
        struct Natural { double vibrato, speed, delay, tone; };
        constexpr Natural natural[ch::kinds] { { 0.40, 5.9, 0.15, 0.05 }, { 0.42, 5.7, 0.16, -0.10 }, { 0.42, 5.6, 0.18, -0.35 }, { 0.30, 5.0, 0.24, -0.35 } };
    }

    const std::vector<juce::String>& Praya::ids()
    {
        static const std::vector<juce::String> list = []
        {
            std::vector<juce::String> v { "art", "dyn", "expr", "vib", "dynFrom", "deal", "size", "loose", "width", "depth", "phrase", "attack", "tight", "swell", "tone", "human", "tune", "transp",
                                          "reverb", "room", "close", "tree", "wide", "far", "bendRange", "velCurve", "keys" };
            for (int s = 1; s <= orch::numSections; ++s) for (auto* w : { "on", "lvl", "oct" }) v.push_back ("s" + juce::String (s) + "." + w);
            return v;
        }();
        return list;
    }

    Info Praya::info()
    {
        Info i { "inst.praya", "Praya", "Instruments", "Tonkori original", "An orchestra on one keyboard: strings, woodwinds and brass in thirteen sections, each in its seat" };
        i.kind = Info::Kind::instrument; i.libraryCategory = "Orchestra"; i.titleTail = "orchestra: strings, woodwinds, brass";
        i.hasInOut = true; i.width = 1160; i.height = 672;
        return i;
    }

    Layout Praya::layout()
    {
        Layout l;
        auto pct = [&] (const char* id, const char* name, float lo, float hi, float def, std::function<juce::String (float, int)> text = plainPct) { l.add (floatParam (id, name, { lo, hi, 0.1f }, def, std::move (text), "%")); };
        auto both = [&] (const char* id, const char* name) { l.add (floatParam (id, name, { -100.0f, 100.0f, 0.1f }, 0.0f, signedText)); };
        juce::StringArray ways, places, sizes; for (auto* w : orch::wayNames) ways.add (w); for (auto& r : ch::rooms) places.add (r.name); for (auto* s : orch::sizeNames) sizes.add (s);

        l.add (choiceParam ("art", "Articulation", ways, orch::legato)); pct ("dyn", "Dynamics", 0.0f, 100.0f, 60.0f, markText); pct ("expr", "Expression", 0.0f, 100.0f, 100.0f); pct ("vib", "Vibrato", 0.0f, 200.0f, 100.0f);
        l.add (choiceParam ("dynFrom", "Dynamics from", { "Touch, then the wheel", "The wheel or the breath", "Touch" }, 0));
        l.add (choiceParam ("deal", "Chords", { "All play what they reach", "Divided, top to bottom" }, orch::divided)); l.add (choiceParam ("size", "Size", sizes, 1));
        pct ("loose", "Looseness", 0.0f, 100.0f, 50.0f); pct ("width", "Width", 0.0f, 100.0f, 80.0f); pct ("depth", "Depth", 0.0f, 200.0f, 100.0f); pct ("phrase", "Phrasing", 0.0f, 100.0f, 50.0f); both ("attack", "Attack speed"); pct ("tight", "Tightness", 0.0f, 100.0f, 70.0f);
        l.add (floatParam ("swell", "Swell time", { 0.2f, 12.0f, 0.01f }, 2.0f, [] (float v, int) { return juce::String (v, 2) + " s"; }, "s"));
        both ("tone", "Tone"); pct ("human", "Human", 0.0f, 200.0f, 100.0f);
        l.add (floatParam ("tune", "Tuning", { -50.0f, 50.0f, 0.1f }, 0.0f, [] (float v, int) { return "A " + juce::String (440.0 * std::exp2 (v / 1200.0), 1); }, "cents"));
        l.add (floatParam ("transp", "Transpose", { -24.0f, 24.0f, 1.0f }, 0.0f, [] (float v, int) { const int n = juce::roundToInt (v); return (n > 0 ? "+" : "") + juce::String (n) + " st"; }, "st"));
        l.add (boolParam ("reverb", "Reverb", true)); l.add (choiceParam ("room", "Room", places, 0));
        for (auto [id, name, def] : { std::tuple { "close", "Near pair", -12.0f }, { "tree", "Tree", -1.0f }, { "wide", "Wide pair", -5.0f }, { "far", "Far pair", -9.0f } })
            l.add (floatParam (id, name, { -60.0f, 6.0f, 0.1f }, def, levelText, "dB"));
        l.add (floatParam ("bendRange", "Bend range", { 1.0f, 24.0f, 1.0f }, 2.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " st"; }, "st"));
        l.add (floatParam ("velCurve", "Touch curve", { 0.4f, 2.0f, 0.01f }, 1.0f, [] (float v, int) { return juce::String (v, 2); })); l.add (boolParam ("keys", "Key switches", true));
        for (int s = 0; s < orch::numSections; ++s)
        {
            const auto id = "s" + juce::String (s + 1) + "."; const juce::String name (orch::sections[s].name);
            l.add (boolParam (id + "on", name, true)); l.add (floatParam (id + "lvl", name + " level", { -24.0f, 12.0f, 0.1f }, 0.0f, levelText, "dB"));
            l.add (choiceParam (id + "oct", name + " octave", { "8vb", "At pitch", "8va" }, 1 + orch::sections[s].under));
        }
        return l;
    }

    //==============================================================================
    Praya::Praya() : Processor (info(), layout())
    {
        for (size_t i = 0; i < live.size(); ++i) live[i] = rawPtr (ids()[i].toRawUTF8());
        for (auto& s : shown.note) for (auto& n : s) n.store (-1);
        ch::Workshop::get(); wi::Workshop::get().join (this);
    }
    Praya::~Praya()
    {
        wi::Workshop::get().leave (this);
        for (auto* b : { now, next, leaving, incoming.exchange (nullptr), outgoing.exchange (nullptr) }) delete b;
    }

    double Praya::getTailLengthSeconds() const { return 1.0 + (live[pReverb]->load() > 0.5f ? ch::rooms[juce::jlimit (0, ch::numRooms - 1, juce::roundToInt (live[pRoom]->load()))].seconds : 0.0); }

    /** What it takes to play as it is set: which sections, and which room. */
    juce::String Praya::wantedNow() const
    {
        juce::String s; for (int i = 0; i < orch::numSections; ++i) s << (isOn (i) ? "1" : "0");
        return s << " " << (live[pReverb]->load() > 0.5f ? juce::roundToInt (live[pRoom]->load()) : -1) << " " << juce::String (rateNow, 1);
    }
    std::unique_ptr<Praya::Box> Praya::makeBox() const
    {
        auto b = std::make_unique<Box>();
        for (int i = 0; i < orch::numSections; ++i)
        {
            if (! isOn (i)) continue;
            const auto& s = orch::sections[i];
            if (s.family == orch::strings) { ch::Wanted w; w.kind = (ch::Kind) s.instrument; w.rate = rateNow; w.width = 0.3; b->bowed[(size_t) i] = ch::Workshop::get().make (w); }
            else { wi::Wanted w; w.instrument = s.instrument; w.rate = rateNow; w.width = 0.3; b->blown[(size_t) (i - orch::numStrings)] = wi::Workshop::get().make (w); }
        }
        if (live[pReverb]->load() > 0.5f) b->room = ch::Workshop::get().room (juce::jlimit (0, ch::numRooms - 1, juce::roundToInt (live[pRoom]->load())), rateNow);
        return b;
    }

    void Praya::serve()
    {
        const std::lock_guard<std::mutex> hold (serving);
        delete outgoing.exchange (nullptr);
        if (! prepared) return;
        const auto w = wantedNow(); const int a = ch::Workshop::get().generation(), b = wi::Workshop::get().generation();
        if (w == made && a == madeStrings && b == madeWinds) return;
        auto box = makeBox(); made = w; madeStrings = a; madeWinds = b; delete incoming.exchange (box.release());
    }

    void Praya::prepare (double rate, int maxBlock, int)
    {
        {
            const std::lock_guard<std::mutex> hold (serving);
            for (auto** b : { &now, &next, &leaving }) { delete *b; *b = nullptr; }
            delete incoming.exchange (nullptr); delete outgoing.exchange (nullptr);
            times = orch::Raise::timesFor (rate); rate /= times; raise.prepare (times); rateNow = rate; longest = juce::jlimit (16, 512, maxBlock); hop = orch::Orchestra::hopFor (rate);
            for (auto* v : { &l, &r, &roomL, &roomR, &wideL, &wideR, &mixL, &mixR }) v->assign ((size_t) longest, 0.0);
            double most = 0.0; for (auto& room : ch::rooms) most = std::max (most, room.seconds);
            players.prepare (rate, longest); hall.prepare (hop, (int) (most * rate) + hop); hall.set (nullptr); prepared = true;
            // everybody is there when this returns: a session that is opened plays, and an export is whole
            made = wantedNow(); madeStrings = ch::Workshop::get().generation(); madeWinds = wi::Workshop::get().generation(); next = makeBox().release();
        }
        resetState();
    }

    void Praya::resetState()
    {
        for (auto& h : hand) h = {};
        played = 0; shapeNow = 1.0; wheel = pressed = 0.0; driven = false; keyWay = -1; waySeen = live[pWay]->load(); touchQueue.reset();
        hand[handDyn].seen = live[pDyn]->load(); hand[handExpr].seen = live[pExpr]->load(); hand[handVib].seen = live[pVib]->load();
        controls(); players.rest(); while (next != nullptr && ! settle()) { players.rest(); wet = 0.0; }
        controls(); players.rest(); hall.clear(); hall.levelsAtOnce(); raise.rest(); between = 0;
        const bool inRoom = now != nullptr && now->room != nullptr && live[pReverb]->load() > 0.5f; wet = inRoom ? 1.0 : 0.0; dry = 1.0 - wet; show();
    }

    //==============================================================================
    /** Takes what has come, each section as soon as it is still or has faded, and the room when it has; true when all of it is taken. */
    bool Praya::settle() noexcept
    {
        if (leaving != nullptr)
        {
            for (int s = 0; s < orch::numSections; ++s) if (players.changing (s)) return false;
            if (outgoing.load() != nullptr) return false;
            outgoing.store (leaving); leaving = nullptr;
        }
        if (next == nullptr) next = incoming.exchange (nullptr);
        if (next == nullptr) return true;
        // (a section that is off keeps what it had, if it had something)
        bool waiting = false; auto bankOf = [] (const auto& s) { return s != nullptr ? (const void*) s->bank.get() : nullptr; };
        for (int s = 0; s < orch::numSections; ++s)
        {
            const bool bowed = s < orch::numStrings; const auto i = (size_t) (bowed ? s : s - orch::numStrings);
            if (bowed ? next->bowed[i] == nullptr : next->blown[i] == nullptr) continue;
            const void* is = bowed ? bankOf (next->bowed[i]) : bankOf (next->blown[i]); const void* was = now == nullptr ? nullptr : (bowed ? bankOf (now->bowed[i]) : bankOf (now->blown[i]));
            if (is == was && is != nullptr) continue;
            if (was != nullptr && ! players.isStill (s)) { players.fade (s, true); waiting = true; }
        }
        const bool otherRoom = now != nullptr && now->room != next->room && now->room != nullptr && hall.heardAnything() && wet > 0.0;
        if (waiting || otherRoom) return false;
        for (int s = 0; s < orch::numSections; ++s)
        {
            const bool bowed = s < orch::numStrings; const auto i = (size_t) (bowed ? s : s - orch::numStrings);
            if (bowed)
            {
                if (next->bowed[i] == nullptr) { if (now != nullptr) next->bowed[i] = now->bowed[i]; continue; }        // (only counted: nothing is made or let go of here)
                if (now == nullptr || bankOf (now->bowed[i]) != bankOf (next->bowed[i])) players.take (s, *next->bowed[i]->bank, *next->bowed[i]->bodies); else next->bowed[i] = now->bowed[i];
            }
            else
            {
                if (next->blown[i] == nullptr) { if (now != nullptr) next->blown[i] = now->blown[i]; continue; }
                if (now == nullptr || bankOf (now->blown[i]) != bankOf (next->blown[i])) players.take (s, *next->blown[i]->bank, wi::instrumentAt (next->blown[i]->instrument), *next->blown[i]->voices); else next->blown[i] = now->blown[i];
            }
            players.fade (s, false);
        }
        if (now == nullptr || now->room != next->room) hall.set (next->room.get());
        int full = 0, all = 0; for (auto& s : next->bowed) if (s != nullptr) { ++all; full += ! s->bank->small; } for (auto& s : next->blown) if (s != nullptr) { ++all; full += ! s->bank->small; }
        shownFull.store (full); shownAll.store (all); leaving = now; now = next; next = nullptr;
        return true;
    }

    //==============================================================================
    double Praya::handed (HandKind h, Which p, double scale) noexcept
    {
        auto& k = hand[(size_t) h]; const float v = live[(size_t) p]->load();
        if (v != k.seen) { k.seen = v; k.has = false; }
        return k.has ? k.value : (double) v * scale;
    }
    int Praya::way() const noexcept { return keyWay >= 0 ? keyWay : juce::jlimit (0, (int) orch::ways - 1, juce::roundToInt (live[pWay]->load())); }

    void Praya::controls() noexcept
    {
        auto v = [this] (int p) { return (double) live[(size_t) p]->load(); };
        auto part = [&] (Which p) { return v (p) * 0.01; };
        if (const float a = live[pWay]->load(); a != waySeen || forgetKey.exchange (false)) { waySeen = a; keyWay = -1; }

        const double asked = handed (handDyn, pDyn, 0.01); driven = driven || hand[handDyn].has || std::abs (v (pDyn) - 60.0) > 0.04;
        const int from = juce::roundToInt (v (pDynFrom)), how = way(); const bool shapes = how == orch::fortepiano || how == orch::swell, byTouch = from == 2 || (from == 0 && ! driven); shownTouch.store (byTouch);
        const double dynamics = juce::jlimit (0.0, 1.0, asked * (shapes ? shapeNow : 1.0)), expression = handed (handExpr, pExpr, 0.01), vibrato = std::max (handed (handVib, pVib, 0.01), pressed * 2.0), touch = byTouch && ! shapes ? 1.0 : 0.0;

        players.resize (juce::jlimit (0, 2, juce::roundToInt (v (pSize)))); players.sit (part (pWidth), part (pDepth)); players.deal (v (pDeal) > 0.5 ? orch::divided : orch::toAll); players.drive (dynamics, touch > 0.5);
        for (int s = 0; s < orch::numSections; ++s) { const int p = pSection + s * 3; players.section (s, v (p) > 0.5, v (p + 1), juce::roundToInt (v (p + 2)) - 1); }

        const double phrase = part (pPhrase), attack = part (pAttack), tight = part (pTight), loose = part (pLoose), tone = part (pTone), human = part (pHuman), tune = v (pTune) + nudge, transpose = v (pTransp), range = v (pBendRange), curve = v (pVelCurve);
        players.everyString ([&] (ch::Ensemble& e, const orch::Section& s)
        {
            const auto& own = natural[s.instrument];
            e.set (ch::dynamics, dynamics); e.set (ch::touch, touch); e.set (ch::expression, expression); e.set (ch::vibrato, vibrato * own.vibrato * 0.75); e.set (ch::vibratoSpeed, own.speed); e.set (ch::vibratoDelay, own.delay);
            e.set (ch::phrasing, phrase); e.set (ch::attackSpeed, attack); e.set (ch::tightness, tight); e.set (ch::looseness, loose); e.set (ch::stageWidth, 0.5); e.set (ch::tone, juce::jlimit (-1.3, 1.3, own.tone - 0.08 + tone)); e.set (ch::human, human);
            e.set (ch::tuning, tune); e.set (ch::transpose, transpose); e.set (ch::bend, wheel); e.set (ch::bendRange, range); e.set (ch::velocityCurve, curve); e.set (ch::sympathy, 0.0); e.set (ch::slides, 0.25);
        });
        players.everyWind ([&] (wi::Ensemble& e, const orch::Section&)
        {
            e.set (wi::dynamics, dynamics); e.set (wi::touch, touch); e.set (wi::expression, expression); e.set (wi::vibrato, vibrato * 0.8); e.set (wi::phrasing, phrase); e.set (wi::attackSpeed, attack); e.set (wi::tightness, tight);
            e.set (wi::looseness, loose); e.set (wi::stageWidth, 0.5); e.set (wi::tone, tone); e.set (wi::human, human); e.set (wi::tuning, tune); e.set (wi::transpose, transpose); e.set (wi::bend, wheel); e.set (wi::bendRange, range); e.set (wi::velocityCurve, curve);
        });
        static constexpr Which mics[4] { pClose, pTree, pWide, pFar };
        for (int m = 0; m < 4; ++m) { const double db = v (mics[m]); hall.level (m, db <= -59.5 ? 0.0 : 0.56 * std::pow (10.0, db / 20.0)); }
        shownWay.store (how, std::memory_order_relaxed);
    }

    void Praya::note (int key, double velocity, bool on) noexcept
    {
        if (live[pKeys]->load() > 0.5f) if (const int k = key - firstSwitch; k >= 0 && k < (int) orch::ways) { if (on) { keyWay = k; controls(); } return; }
        // (what goes of itself begins with the note, and not with the next of its steps)
        if (on && (way() == orch::swell || way() == orch::fortepiano)) { shapeNow = players.shape (way(), (double) live[pSwell]->load(), true); controls(); }
        players.note (key, juce::jlimit (0.008, 1.0, velocity), on, way());
    }

    void Praya::handle (const juce::MidiMessage& m) noexcept
    {
        if (m.isNoteOn())       { note (m.getNoteNumber(), m.getFloatVelocity(), true); return; }
        if (m.isNoteOff())      { note (m.getNoteNumber(), 0.0, false); return; }
        if (m.isPitchWheel())   wheel = (m.getPitchWheelValue() - 8192) / (m.getPitchWheelValue() >= 8192 ? 8191.0 : 8192.0);
        else if (m.isChannelPressure() || m.isAftertouch()) pressed = (m.isChannelPressure() ? m.getChannelPressureValue() : m.getAfterTouchValue()) / 127.0;
        else if (m.isProgramChange())                       { if (m.getProgramChangeNumber() < (int) orch::ways) keyWay = m.getProgramChangeNumber(); }
        else if (m.isAllNotesOff() || m.isAllSoundOff())    { players.sustain (false); players.stop(); }
        else if (m.isController())
        {
            const double x = m.getControllerValue() / 127.0; auto take = [&] (HandKind h, double v) { auto& k = hand[(size_t) h]; k.value = v; k.has = true; };
            switch (m.getControllerNumber())
            {
                case 1: case 2: take (handDyn, x); driven = true; break;
                case 11: take (handExpr, x); break;
                case 21: take (handVib, 2.0 * x); break;
                case 32: if (const int k = m.getControllerValue() - 1; k >= 0 && k < (int) orch::ways) keyWay = k; break;
                case 64: players.sustain (m.getControllerValue() > 63); return;
                default: return;
            }
        }
        else return;
        controls();
    }

    void Praya::choose (int a)
    {
        if (auto* p = apvts.getParameter ("art")) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) a)); p->endChangeGesture(); }
        forgetKey.store (true);
    }
    void Praya::touchNote (int n, double velocity, bool on) { const auto w = touchQueue.write (1); if (w.blockSize1 > 0) touches[(size_t) w.startIndex1] = { n, (float) velocity, on }; }

    //==============================================================================
    void Praya::process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*)
    {
        // (a host without 64-bit blocks: the same sound, rounded once at the end)
        const int n = io.getNumSamples(), channels = juce::jmin (2, io.getNumChannels()); io.clear();
        for (int at = 0; at < n; at += longest)
        {
            const int m = juce::jmin (longest, n - at); double* two[2] { wideL.data(), wideR.data() }; juce::AudioBuffer<double> wide (two, channels, m); play (wide);
            for (int c = 0; c < channels; ++c) for (int i = 0; i < m; ++i) io.setSample (c, at + i, (float) two[c][i]);
        }
    }

    void Praya::play (juce::AudioBuffer<double>& io)
    {
        const int n = io.getNumSamples(), channels = io.getNumChannels(); io.clear();
        if (! prepared || channels < 1) return;
        if (isNonRealtime()) serve();                                       // an export waits for what it needs
        settle(); controls();
        { const auto q = touchQueue.read (touchQueue.getNumReady()); for (int b = 0; b < 2; ++b) for (int i = 0; i < (b == 0 ? q.blockSize1 : q.blockSize2); ++i) { const auto& t = touches[(size_t) ((b == 0 ? q.startIndex1 : q.startIndex2) + i)]; players.note (t.note, (double) t.value, t.on, way()); } }

        double* out[2] { io.getWritePointer (0), channels > 1 ? io.getWritePointer (1) : nullptr };
        const double step = 1.0 / (0.012 * rateNow); auto near = [step] (double x, double to) { return to > x ? std::min (to, x + step) : std::max (to, x - step); };
        // the next of the players' samples, `most` of them or fewer, in the room: how many
        auto make = [&] (int most)
        {
            // (what moves of itself, a swell or a fortepiano, moves every two milliseconds and a half, whatever the host's blocks are)
            const int grid = hop - (int) (played % hop), m = juce::jmin (most, longest, grid); if (played % hop == 0 && (way() == orch::swell || way() == orch::fortepiano)) { shapeNow = players.shape (way(), (double) live[pSwell]->load()); controls(); }
            for (auto* v : { &l, &r, &roomL, &roomR }) std::fill (v->begin(), v->begin() + m, 0.0);
            players.render (l.data(), r.data(), m); played += m;
            const bool comes = next != nullptr && now != nullptr, room = now != nullptr && now->room != nullptr, reverb = live[pReverb]->load() > 0.5f;
            const double wetTo = room && reverb && ! (comes && next->room != now->room) ? 1.0 : 0.0, dryTo = room && reverb ? 0.0 : 1.0;
            if (wet > 0.0 || wetTo > 0.0) hall.run (l.data(), r.data(), roomL.data(), roomR.data(), m); else if (hall.heardAnything()) hall.clear();
            for (int i = 0; i < m; ++i)
            {
                wet = near (wet, wetTo); dry = near (dry, dryTo);
                const double a = l[(size_t) i] * dry * 0.7 + roomL[(size_t) i] * wet, b = r[(size_t) i] * dry * 0.7 + roomR[(size_t) i] * wet;
                mixL[(size_t) i] = a; mixR[(size_t) i] = b;
            }
            return m;
        };
        auto give = [&] (int at, double a, double b) { if (out[1] != nullptr) { out[0][at] = a; out[1][at] = b; } else out[0][at] = 0.5 * (a + b); };
        auto span = [&] (int from, int to)
        {
            while (from < to)
            {
                if (times == 1) { const int m = make (to - from); for (int i = 0; i < m; ++i) give (from + i, mixL[(size_t) i], mixR[(size_t) i]); from += m; continue; }
                // at a host's higher rate: the samples between two of the players' are drawn through them
                double a, b; for (; between != 0 && from < to; ++from) { raise.read (between, a, b); give (from, a, b); between = (between + 1) % times; }
                if (from >= to) break;
                const int m = make ((to - from + times - 1) / times);
                for (int i = 0; i < m; ++i) { raise.push (mixL[(size_t) i], mixR[(size_t) i]); do { raise.read (between, a, b); give (from++, a, b); between = (between + 1) % times; } while (between != 0 && from < to); }
            }
        };
        int at = 0;
        if (auto* midi = blockMidi())
            for (const auto meta : *midi) { const int k = juce::jlimit (0, n, meta.samplePosition); if (k > at) { span (at, k); at = k; } handle (meta.getMessage()); }
        if (at < n) span (at, n);
        show();
    }

    void Praya::show() noexcept
    {
        constexpr auto loosely = std::memory_order_relaxed;
        for (int s = 0; s < orch::numSections; ++s)
        {
            const auto& g = players.group (s); const auto i = (size_t) s; shown.level[i].store ((float) (g.peak / std::max (1.0e-9, g.place.gainTo)), loosely); shown.people[i].store (g.people, loosely);
            for (size_t p = 0; p < (size_t) orch::mostParts; ++p) shown.note[i][p].store ((int) p < g.numParts ? g.parts[p].sounding : -1, loosely);
        }
    }

    std::unique_ptr<Processor> makePraya() { return std::make_unique<Praya>(); }
    Info prayaInfo()                       { return Praya::info(); }
}

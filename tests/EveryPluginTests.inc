// Included by EngineSelfTest.cpp. Every Tonkori plug-in, looked at and listened to (groups 250 and 251). The owner, 30 Dec, of the
// Spectral Editor's empty window: "test all plugins for this issue. fix other issues along the way."
//
//   250, the windows: every plug-in's window, open on the desktop with sound going through it. Nothing covers anything else, no knob
//   is too small to read or to take hold of, and every control in the window sets something.
//   251, the sound: Bypass passes the sound through to the bit (an instrument falls silent, a note tool lets the keys by), without a
//   click; and every control changes something: what is heard, what is played, or what the window shows.

#include "WordWatch.h"

namespace everyplugintest
{
    namespace fx = tonkori::fx;
    using M = juce::MidiMessage;
    static constexpr double rate = 48000.0;
    static constexpr int block = 480;

    struct Head : juce::AudioPlayHead
    {
        double ppq = 0.0; juce::int64 at = 0; bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p; p.setIsPlaying (playing); p.setBpm (120.0); p.setPpqPosition (ppq); p.setTimeInSamples (at); p.setTimeInSeconds ((double) at / rate);
            p.setTimeSignature (TimeSignature { 4, 4 }); p.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0); return p;
        }
        void step (int n) { ppq += n / rate * 2.0; at += n; }
    };

    /** Something with everything in it: three tones that differ from side to side, knocks from soft to loud, a rumble, and hiss. */
    inline const std::array<std::vector<double>, 2>& music()
    {
        static const auto made = []
        {
            std::array<std::vector<double>, 2> v; const int n = (int) (rate * 1.2); juce::Random r (3); const double tau = juce::MathConstants<double>::twoPi;
            for (auto& x : v) x.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / rate, k = std::fmod (t, 0.2), loud = 0.06 + 0.5 * std::fmod (std::floor (t / 0.2) * 0.37, 1.0), knock = loud * std::exp (-k * 40.0) * std::sin (tau * 180.0 * k), hiss = 0.004 * (r.nextDouble() - 0.5), swell = 0.5 + 0.5 * std::sin (tau * 1.7 * t);
                v[0][(size_t) i] = knock + 0.10 * swell * std::sin (tau * 110.0 * t) + 0.05 * std::sin (tau * 997.0 * t) + 0.03 * std::sin (tau * 6300.0 * t) + 0.02 * std::sin (tau * 31.0 * t) + hiss + 0.001;
                v[1][(size_t) i] = 0.8 * knock + 0.07 * swell * std::sin (tau * 220.0 * t) + 0.05 * std::sin (tau * 1499.0 * t) + 0.03 * std::sin (tau * 7100.0 * t) + 0.02 * std::sin (tau * 31.0 * t) - hiss + 0.002;
            }
            return v;
        }();
        return made;
    }

    inline double db (double v) { return juce::Decibels::gainToDecibels (v, -400.0); }
    inline juce::String one (double v) { return juce::String (v, 1); }
    inline juce::String list (const juce::StringArray& a, int most = 1200) { return a.isEmpty() ? juce::String() : " (" + juce::String (a.size()) + ": " + a.joinIntoString ("; ").substring (0, most) + ")"; }
    inline juce::RangedAudioParameter* param (fx::Processor& p, const juce::String& id) { return p.apvts.getParameter (id); }

    /** What came out: the sound, and the notes written down. */
    struct Heard { std::array<std::vector<double>, 2> x; juce::String notes; int latency = 0; };

    inline Heard play (fx::Processor& p, double seconds, std::function<void (double)> during = {}, bool silent = false, bool stopped = false)
    {
        Heard h; const auto& m = music(); const int n = (int) (seconds * rate); for (auto& v : h.x) v.assign ((size_t) n, 0.0); Head head; head.playing = ! stopped; p.setPlayHead (&head);
        const bool notes = p.info.kind != fx::Info::Kind::effect; const int channels = juce::jmax (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()); juce::AudioBuffer<double> b (channels, block); juce::MidiBuffer midi;
        for (int at = 0; at + block <= n; at += block)
        {
            if (during) during (at / rate);
            for (int c = 0; c < channels; ++c) for (int i = 0; i < block; ++i) b.setSample (c, i, silent || p.info.kind == fx::Info::Kind::instrument ? 0.0 : m[(size_t) (c & 1)][(size_t) ((at + i + c / 2 * 3001) % (int) m[0].size())]);      // (the pairs after the first a little later)
            midi.clear();
            if (notes || p.acceptsMidi())
            {
                const int k = at / block; static const int keys[] { 48, 55, 60, 64, 67 };
                if (k % 10 == 0 && k / 10 < 5) midi.addEvent (M::noteOn (1, keys[k / 10], (juce::uint8) (60 + 12 * (k / 10))), 7);
                if (k == 70) for (int q : keys) midi.addEvent (M::noteOff (1, q), 3);
                if (k == 80) midi.addEvent (M::noteOn (1, 62, (juce::uint8) 110), 0);
            }
            p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) h.x[(size_t) c][(size_t) (at + i)] = b.getSample (c, i);
            for (const auto e : midi) h.notes << (at + e.samplePosition) << ":" << e.getMessage().getDescription() << "\n";
            if (! stopped) head.step (block);
        }
        h.latency = p.getLatencySamples(); p.setPlayHead (nullptr); return h;
    }

    /** The same unit every time (a miniature draws its own parts when made). */
    inline std::unique_ptr<fx::Processor> make (const juce::String& id)
    {
        auto p = fx::create (id); if (p == nullptr) return p;
        if (auto* mini = dynamic_cast<fx::Miniature*> (p.get())) mini->setSerial (0x9E3779B97F4A7C15ull);
        p->setPlayConfigDetails (2, 2, rate, block); return p;
    }
    inline void preset (fx::Processor& p, int i) { auto all = p.factoryPresets(); if (i >= 0 && i < (int) all.size()) p.applyPreset (all[(size_t) i]); }

    //==============================================================================
    inline void bypassTests()
    {
        juce::StringArray wrong, clicks, loud; int effects = 0;
        for (auto& e : fx::catalogue())
        {
            auto p = make (e.info.id); if (p == nullptr) continue;
            preset (*p, juce::jmin (1, (int) p->factoryPresets().size() - 1)); auto* by = param (*p, "bypass"); if (by == nullptr) { wrong.add (e.info.name + ": no Bypass"); continue; }
            by->setValueNotifyingHost (1.0f); p->prepareToPlay (rate, block);
            const auto h = play (*p, 1.0); const auto& m = music(); ++effects;
            if (e.info.kind == fx::Info::Kind::instrument) { double most = 0.0; for (auto& v : h.x) for (double s : v) most = std::max (most, std::abs (s)); if (most > 0.0) loud.add (e.info.name + " " + one (db (most)) + " dBFS"); }
            else
            {
                double most = 0.0; for (int c = 0; c < 2; ++c) for (int i = 24000; i < 47000; ++i) most = std::max (most, std::abs (h.x[(size_t) c][(size_t) i] - (i - h.latency >= 0 ? m[(size_t) c][(size_t) (i - h.latency)] : 0.0)));
                if (most > 1.0e-15) wrong.add (e.info.name + " " + one (db (most)) + " dBFS off");
            }
            if (e.info.kind == fx::Info::Kind::noteTool) { const int ons = juce::StringArray::fromLines (h.notes).size(); juce::ignoreUnused (ons); int o = 0; for (auto& l : juce::StringArray::fromLines (h.notes)) o += l.contains ("Note on"); if (o != 6) wrong.add (e.info.name + ": " + juce::String (o) + " notes of the 6 played"); }

            // switched while it plays: the step from one sample to the next is no more than the sound's own, before and after
            if (e.info.kind == fx::Info::Kind::effect)
            {
                auto q = make (e.info.id); preset (*q, juce::jmin (1, (int) q->factoryPresets().size() - 1)); q->prepareToPlay (rate, block); auto* bq = param (*q, "bypass");
                const auto k = play (*q, 1.2, [&] (double t) { bq->setValueNotifyingHost (t >= 0.5 && t < 0.8 ? 1.0f : 0.0f); });
                auto step = [&] (int from, int to) { double s = 0.0; for (auto& v : k.x) for (int i = from + 1; i < to; ++i) s = std::max (s, std::abs (v[(size_t) i] - v[(size_t) i - 1])); return s; };
                const double usual = std::max (step (9600, 23900), step (26500, 38000)), at1 = step (23990, 24700), at2 = step (38390, 39100);
                if (std::max (at1, at2) > 2.0 * usual + 1.0e-4) clicks.add (e.info.name + " " + one (db (std::max (at1, at2) / usual)) + " dB over its usual step");
            }
        }
        check (wrong.isEmpty() && loud.isEmpty(), "Every plug-in's Bypass: " + juce::String (effects) + " of them pass the sound through to the bit, at the same delay; instruments fall silent; note tools let the keys by" + list (wrong) + list (loud));
        check (clicks.isEmpty(), "Every plug-in's Bypass, switched while it plays: no click" + list (clicks));
    }

    //==============================================================================
    inline void every (juce::Component& c, const std::function<void (juce::Component&)>& f) { for (auto* k : c.getChildren()) { f (*k); every (*k, f); } }
    inline bool isControl (juce::Component& c) { return dynamic_cast<juce::Slider*> (&c) != nullptr || dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr; }

    /** How far apart two hearings are: the largest difference of a sample, or 1 if other notes were played. */
    inline double apart (const Heard& a, const Heard& b)
    {
        if (a.notes != b.notes) return 1.0; double most = a.latency != b.latency ? 1.0 : 0.0;
        for (int c = 0; c < 2; ++c) for (size_t i = 0; i < a.x[0].size(); ++i) most = std::max (most, std::abs (a.x[(size_t) c][i] - b.x[(size_t) c][i])); return most;
    }

    /** A situation to try a control in: a preset, some controls set by hand (their values as the control's own numbers, 0 to 1), and
        what goes in: silence, a key signal, six channels; or a transport that stands still. */
    struct Place
    {
        std::vector<std::pair<juce::String, float>> set; juce::String name; int preset = -1; double seconds = 1.0; bool silent = false, key = false, six = false, stopped = false; juce::String held;      // (held: a control taken hold of half way through)
    };

    /** What some controls need before they have anything to do. */
    inline std::vector<Place> placesFor (const juce::String& id)
    {
        std::vector<Place> v; auto in = [&] (Place w) { v.push_back (std::move (w)); }; in ({ { { "in", 0.3f }, { "out", 0.3f } }, "with a gain set" });
        if (id == "strip.bus") { in ({ { { "l.thr", 0.3f }, { "b3.gain", 0.9f } }, "with the limiter at work" }); in ({ { { "l.thr", 0.3f }, { "b3.gain", 0.9f }, { "l.on", 0.0f } }, "with the limiter off" }); }
        if (id == "eq.precision") in ({ { { "b1.on", 1.0f }, { "b1.type", 0.0f } }, "the first band a bell" });
        if (id == "dyn.dynamics") { in ({ { { "l.thr", 0.2f } }, "with the limiter low" }); in ({ { { "sc.eq", 1.0f }, { "sc.type", 0.0f }, { "sc.listen", 1.0f } }, "its key heard, through a bell" }); }
        if (id.startsWith ("gen.")) in ({ { { "mode", 1.0f }, { "in", 0.3f } }, "added to the input" });
        if (id == "strip.desk" || id == "strip.deskDyn") in ({ { { "gThr", 0.8f }, { "gRange", 1.0f }, { "gRel", 0.0f } }, "with the gate at work" });
        if (id == "fx.permeance") { Place w; w.held = "loop"; w.name = "a loop held"; w.seconds = 5.0; in (w); }
        if (id == "meter.loudness") { Place w; w.six = true; w.name = "in six channels"; in (w); }
        if (id == "fx.milnesium") { Place w; w.set = { { "water", 0.0f }, { "dry", 0.0f }, { "steps", 1.0f / 6.0f } }; w.name = "dried out, and walking"; w.seconds = 3.0; in (w); }
        if (id == "fx.pallium") { Place w; w.set = { { "snow", 1.0f }, { "falls", 0.0f } }; w.name = "long enough for the ball to fall"; w.seconds = 4.5; in (w); }
        if (id == "fx.sepia") { Place w; w.key = true; w.set = { { "show", 0.0f }, { "under", 1.0f } }; w.name = "hiding from a key signal"; in (w); }
        if (id == "fx.pompilius") { Place w; w.seconds = 1.5; w.held = "liquid"; w.name = "its liquid let in half way"; in (w); w.held = "now"; w.name = "pressed half way"; in (w); }
        if (id == "fx.space") in ({ { { "ir", 1.0f }, { "wallCoverage", 0.5f }, { "wallCover", 1.0f } }, "in a room of one's own" });
        if (id == "gen.function") in ({ { { "wave", 1.0f }, { "session", 0.0f } }, "timecode of its own" });
        if (id == "util.redither") { Place w; w.silent = true; w.name = "in silence"; w.set = { { "shape", 0.2f } }; in (w); }
        if (id == "master.shaper" || id == "immersive.binaural") { Place w; w.six = true; w.name = "in six channels"; in (w); w.set = { { "amount", 1.0f }, { "drive", 1.0f }, { "link", 1.0f } }; if (id == "master.shaper") in (w); }
        { Place w; w.key = true; w.name = "with a key signal"; in (w); w.set = { { "sc.src", 1.0f }, { "c.on", 1.0f }, { "c.thr", 0.2f } }; in (w); }
        if (id == "note.nomos")
        {
            const float fast = 13.0f / 14.0f; Place w; w.name = "every step passing in a second"; w.set = { { "speak", 0.0f }, { "scale", 0.0f }, { "gate", 1.0f }, { "gateRate", fast }, { "frameSteps", 1.0f }, { "frameRate", fast }, { "frameSmooth", 0.0f }, { "modRate", fast }, { "modTo", 0.0f }, { "cycle", 0.0f } }; in (w); w.set.push_back ({ "f2", 1.0f }); w.set.push_back ({ "f11", 1.0f }); in (w); w.set.push_back ({ "cycle", 0.3f }); in (w);
            Place a; a.name = "three chapters long"; a.set = { { "form", 0.0f } }; a.seconds = 6.4; in (a); Place r; r.stopped = true; r.name = "with the transport stopped"; in (r);
        }
        return v;
    }

    /** Controls with nothing to change, and why they are there. */
    inline bool hasNoUse (const fx::Info& i, const juce::String& id)
    {
        if (i.kind != fx::Info::Kind::effect && (id == "in" || id == "inOn")) return true;                       // no sound comes in; the window shows no In (sessions keep the value)
        if (i.kind == fx::Info::Kind::noteTool && (id == "out" || id == "outOn")) return true;                   // nor out of a note tool
        if ((i.id == "strip.channel" || i.id == "strip.bus") && (id == "b1.gain" || id == "b5.gain")) return true;   // a pass filter has no gain; every band is saved with one
        // Chelys: what the keys outside the instrument do, the pitch wheel's range, a keyboard whose fingers bend, and four notes struck together: none of them is in the tune played here (ChelysTests.inc plays them)
        if (i.id == "inst.chelys" && (id == "keys" || id == "bendRange" || id == "mpe" || id == "chord")) return true;
        // Donax and Charonia: the same three (DonaxTests.inc plays them)
        if ((i.id == "inst.donax" || i.id == "inst.charonia") && (id == "keys" || id == "bendRange" || id == "mpe")) return true;
        // Praya: what the keys under the orchestra do, and the pitch wheel's range (PrayaTests.inc plays them)
        if (i.id == "inst.praya" && (id == "keys" || id == "bendRange")) return true;
        if (i.id == "eq.match") return id != "in" && id != "inOn" && id != "out" && id != "outOn";               // nothing to match before a reference is heard: M31Tests.inc hears one
        // times of a needle, a peak's fall and a window's length, and how often a needle is drawn again: seen over seconds, in a picture that moves anyway (read in the code, 30 Dec); a layer of speakers there are none of here
        return (i.id == "meter.modulometer" && (id == "release" || id == "accel" || id == "integ" || id == "ref" || id == "fps")) || (i.id == "meter.level" && (id == "peakRel" || id == "hold")) || (i.id == "meter.wordlength" && id == "window")
            || (i.id == "meter.surround" && (id == "top" || id == "bottom"))
            // the weights of a layout of many channels (ImmersiveLoudnessTests.inc measures them), a tolerance around a target of one's own, and how many minutes are remembered
            || (i.id == "meter.loudness" && (id == "layout" || id == "tol")) || (i.id == "fx.palimpsest" && id == "memory");
    }

    inline void deadControlTests()
    {
        const auto only = juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_ONLY", {}); const bool say = juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_SEARCH", {}).isNotEmpty();
        juce::StringArray dead, restless, looks; int controls = 0, seen = 0, aside = 0, late = 0; const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (auto& e : fx::catalogue())
        {
            if (only.isNotEmpty() && ! e.info.id.matchesWildcard (only, true)) continue;
            auto ready = [&] (const Place& w, const juce::String& id, float value)
            {
                auto p = make (e.info.id); auto l = p->getBusesLayout();
                if (w.six) { l.inputBuses.getReference (0) = l.outputBuses.getReference (0) = juce::AudioChannelSet::create5point1(); p->setBusesLayout (l); }
                if (w.key && l.inputBuses.size() > 1) { l.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); p->setBusesLayout (l); }
                preset (*p, w.preset); for (auto& [k, v] : w.set) if (auto* q = param (*p, k)) q->setValueNotifyingHost (v); if (id.isNotEmpty()) if (auto* q = param (*p, id)) q->setValueNotifyingHost (value);
                p->setRateAndBufferSizeDetails (rate, block); p->prepareToPlay (rate, block);
                // (a space is built on a thread of its own: played once it stands)
                if (e.info.id == "fx.space") { juce::AudioBuffer<double> b (2, block); juce::MidiBuffer none; for (int k = 0; k < 1500 && ! fx::spaceWaitForTest (*p, 1); ++k) { b.clear(); p->processBlock (b, none); juce::Thread::sleep (2); } b.clear(); p->processBlock (b, none); p->reset(); }
                return p;
            };
            auto hear = [&] (const Place& w, const juce::String& id, float value) { auto p = ready (w, id, value); auto h = play (*p, w.seconds, [&] (double t) { if (w.held.isNotEmpty() && t >= 0.5 * w.seconds) if (auto* q = param (*p, w.held); q->getValue() < 0.5f) q->setValueNotifyingHost (1.0f); }, w.silent, w.stopped); p->releaseResources(); return h; };
            auto probe = make (e.info.id); struct C { juce::String id, name; std::vector<float> values; int kinds = 0; }; std::vector<C> all;
            for (auto* ap : probe->getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ap); rp != nullptr && rp->getParameterID() != "bypass")
                {
                    if (hasNoUse (e.info, rp->getParameterID())) { ++aside; continue; }
                    C c; c.id = rp->getParameterID(); c.name = rp->getName (60);
                    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (rp)) { c.kinds = choice->choices.size(); for (int k = 0; k < c.kinds; ++k) if (c.kinds <= 8 || k < 2 || k == c.kinds / 2 || k == c.kinds - 1) c.values.push_back ((float) k / (float) juce::jmax (1, c.kinds - 1)); }
                    else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr) { c.kinds = 2; c.values = { 0.0f, 1.0f }; }
                    else c.values = { 0.0f, 1.0f, 0.37f };
                    all.push_back (std::move (c));
                }
            const int presets = (int) probe->factoryPresets().size(); probe.reset();
            auto alive = [&] (const Place& w, const C& c, const Heard& was) { for (float v : c.values) if (apart (was, hear (w, c.id, v)) > 1.0e-7) return true; return false; };
            const Place plain; const auto base = hear (plain, {}, 0.0f); if (apart (base, hear (plain, {}, 0.0f)) > 1.0e-7) restless.add (e.info.name);
            std::vector<C> still; for (auto& c : all) { ++controls; if (! alive (plain, c, base)) still.push_back (c); }

            // only the window shows it: the picture, with the controls themselves left out, is another one
            if (! still.empty())
            {
                struct Look { juce::Image image; juce::String words; };
                auto look = [&] (const Place& w, const juce::String& id, float value, int wait) -> Look
                {
                    auto p = ready (w, id, value); std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); ed->addToDesktop (0); ed->setVisible (true);
                    for (int k = 0; k < 3; ++k) { play (*p, 0.5); juce::MessageManager::getInstance()->runDispatchLoopUntil (wait); }
                    // (its words too, with every number the same number: what they are, not what they read just now)
                    juce::Image im (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true, juce::SoftwareImageType()); juce::String words; { wordwatch::Watcher watch (im); { juce::Graphics g (watch); ed->paintEntireComponent (g, false); } for (auto& q : watch.words) { bool control = false; every (*ed, [&] (juce::Component& c) { control = control || (isControl (c) && ed->getLocalArea (&c, c.getLocalBounds()).expanded (3, 18).contains (q.at.getCentre())); }); if (! control) { juce::String t; for (auto ch : q.text) t << juce::String::charToString (juce::CharacterFunctions::isDigit (ch) ? '#' : ch); while (t.contains ("##")) t = t.replace ("##", "#"); words << t << "|"; } } }
                    { juce::Graphics g (im); g.setColour (juce::Colours::black); every (*ed, [&] (juce::Component& c) { if (isControl (c)) g.fillRect (ed->getLocalArea (&c, c.getLocalBounds()).expanded (3, 18)); }); }
                    p->editorBeingDeleted (ed.get()); return { im, words };
                };
                auto differ = [] (const juce::Image& a, const juce::Image& b) { int n = 0; for (int y = 0; y < juce::jmin (a.getHeight(), b.getHeight()); y += 2) for (int x = 0; x < juce::jmin (a.getWidth(), b.getWidth()); x += 2) n += std::abs (a.getPixelAt (x, y).getBrightness() - b.getPixelAt (x, y).getBrightness()) > 0.06f; return n; };
                std::vector<Place> views { plain }; if (e.info.id == "meter.loudness") { Place w; w.set = { { "standard", 1.0f }, { "target", 0.62f } }; w.name = "a standard of one's own"; views.push_back (w); }
                // (a meter's window takes its settings up at its next tick, 25 or 30 a second. One look that comes
                // before that tick makes the window differ from itself, and hides every control of it (all of two meters', on a build Mac,
                // 30 Dec): then a longer look, and a longer one yet, and what was measured is said)
                static const int first = juce::jmax (1, juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_WAIT", "50").getIntValue());
                looks.clear();
                for (int wait : { first, 150, 400 })
                    for (auto& w : views)
                    {
                        auto shown = [&] (const C& c) { return e.info.category.containsIgnoreCase ("Meter") || c.id == "unit" || c.id == "drum"; };
                        if (std::none_of (still.begin(), still.end(), shown)) break;
                        const auto was = look (w, {}, 0.0f, wait), again = look (w, {}, 0.0f, wait); const int usual = differ (was.image, again.image); const bool steady = was.words == again.words; int most = 0;
                        for (size_t k = still.size(); k-- > 0;)
                            if (shown (still[k]))
                                for (float v : still[k].values) if (const auto now = look (w, still[k].id, v, wait); (most = juce::jmax (most, differ (was.image, now.image))) > 2 * usual + 12 || (steady && now.words != was.words)) { ++seen; late += wait != first; if (say) std::cout << "    " << e.info.id << " " << still[k].id << " seen in the window, after " << wait << " ms" << std::endl; still.erase (still.begin() + (long) k); break; }
                        looks.add (juce::String (wait) + " ms: " + juce::String (usual) + " apart by itself, " + juce::String (most) + " with a control turned" + (steady ? "" : ", its words not the same twice"));
                    }
            }
            else looks.clear();
            // where the plain setting has no use for it: what it is known to need, then each preset, then each switch and list turned to each of its places
            auto places = placesFor (e.info.id); const bool quick = e.info.id != "fx.space"; for (int k = 0; k < presets && quick; ++k) { Place w; w.preset = k; w.name = "preset " + juce::String (k); places.push_back (w); }
            for (auto& c : all) if (quick && c.kinds > 0 && c.kinds <= 24) for (float v : c.values) places.push_back ({ { { c.id, v } }, c.id + "=" + juce::String (juce::roundToInt (v * (float) (c.kinds - 1))) });
            for (auto& w : places)
            {
                if (still.empty()) break;
                const auto was = hear (w, {}, 0.0f);
                for (size_t k = still.size(); k-- > 0;) if (alive (w, still[k], was)) { if (say) std::cout << "    " << e.info.id << " " << still[k].id << " alive " << w.name << std::endl; still.erase (still.begin() + (long) k); }
            }
            for (auto& c : still) dead.add (e.info.id + " " + c.id + " (" + c.name + (looks.isEmpty() ? juce::String() : "; looked at after " + looks.joinIntoString (", ")) + ")");
            if (say) std::cout << "    " << e.info.id << ": " << all.size() << " controls, " << still.size() << " dead, " << one ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0) << " s" << std::endl;
        }
        check (dead.isEmpty(), "Every control changes something: " + juce::String (controls) + " of them, " + juce::String (controls - seen - dead.size()) + " heard or played, " + juce::String (seen) + " seen in the window (" + juce::String (late) + " of them at a longer look), " + juce::String (aside) + " set aside by name (" + one ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0) + " s)" + list (dead, 6000) + (restless.isEmpty() ? juce::String() : "; never twice the same: " + restless.joinIntoString (", ")));
    }

    //==============================================================================
    inline juce::String nameOf (juce::Component& c)
    {
        if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && b->getButtonText().isNotEmpty()) return "\"" + b->getButtonText() + "\"";
        if (auto* b = dynamic_cast<juce::ComboBox*> (&c)) return "[" + b->getText() + "]";
        const auto n = c.getName().isNotEmpty() ? c.getName() : c.getComponentID(); if (n.isNotEmpty()) return n; auto* t = dynamic_cast<juce::SettableTooltipClient*> (&c); return t != nullptr ? "(" + t->getTooltip().substring (0, 40) + ")" : juce::String ("?");
    }

    inline void windowTests()
    {
        juce::StringArray over, small, idle; int smallest = 1000, windows = 0, controls = 0; const bool say = juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_SEARCH", {}).isNotEmpty();
        for (auto& e : fx::catalogue())
        {
            auto p = make (e.info.id); if (p == nullptr) continue; p->prepareToPlay (rate, block);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); if (ed == nullptr) continue;
            ed->setTopLeftPosition (30, 30); ed->addToDesktop (0); ed->setVisible (true); ++windows;
            for (int k = 0; k < 4; ++k) { play (*p, 0.1); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }

            std::vector<juce::Component*> all; every (*ed, [&] (juce::Component& c) { if (c.isShowing() && isControl (c) && c.getWidth() > 0 && ! dynamic_cast<juce::ComboBox*> (c.getParentComponent()) && ! dynamic_cast<juce::Slider*> (c.getParentComponent())) all.push_back (&c); });
            controls += (int) all.size(); auto where = [&] (juce::Component& c) { return ed->getLocalArea (&c, c.getLocalBounds()); };
            for (size_t a = 0; a < all.size(); ++a) for (size_t b = a + 1; b < all.size(); ++b)
            {
                if (all[a]->isParentOf (all[b]) || all[b]->isParentOf (all[a])) continue;
                const auto both = where (*all[a]).getIntersection (where (*all[b])); if (both.getWidth() > 2 && both.getHeight() > 2) over.add (e.info.name + ": " + nameOf (*all[a]) + " and " + nameOf (*all[b]) + " by " + juce::String (both.getWidth()) + " x " + juce::String (both.getHeight()));
            }
            for (auto* c : all) if (auto* k = dynamic_cast<juce::Slider*> (c); k != nullptr && k->isRotary())
            {
                const auto r = k->getLookAndFeel().getSliderLayout (*k).sliderBounds; const int d = juce::jmin (r.getWidth(), r.getHeight()); if (say) std::cout << "    " << e.info.id << " knob " << nameOf (*k) << " " << d << std::endl;
                smallest = juce::jmin (smallest, d); if (d < 28) small.add (e.info.name + " " + nameOf (*k) + " " + juce::String (d));
            }
            // a control that sets nothing: turned, no control of the plug-in's and nothing it saves is changed
            for (auto* c : all)
            {
                if (! c->isEnabled()) continue; auto state = [&] { juce::MemoryBlock mb; p->getStateInformation (mb); juce::String s = mb.toBase64Encoding(); for (auto* ap : p->getParameters()) s << "," << ap->getValue(); return s; };
                const auto was = state();
                if (auto* k = dynamic_cast<juce::Slider*> (c)) { const auto v = k->getValue(); k->setValue (v > 0.5 * (k->getMinimum() + k->getMaximum()) ? k->getMinimum() : k->getMaximum(), juce::sendNotificationSync); if (state() == was) idle.add (e.info.name + " " + nameOf (*c)); k->setValue (v, juce::sendNotificationSync); }
                else if (auto* q = dynamic_cast<juce::ComboBox*> (c)) { const int v = q->getSelectedItemIndex(); if (q->getNumItems() < 2) continue; bool set = false; for (int k = 0; k < q->getNumItems() && ! set; ++k) { q->setSelectedItemIndex (k, juce::sendNotificationSync); set = state() != was; } if (! set) idle.add (e.info.name + " " + nameOf (*c)); q->setSelectedItemIndex (juce::jmax (0, v), juce::sendNotificationSync); }
                else if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getClickingTogglesState()) { b->setToggleState (! b->getToggleState(), juce::sendNotificationSync); if (state() == was) idle.add (e.info.name + " " + nameOf (*c)); b->setToggleState (! b->getToggleState(), juce::sendNotificationSync); }
            }
            p->editorBeingDeleted (ed.get()); ed = nullptr;
        }
        check (over.isEmpty(), "Every plug-in's window: nothing covers a control (" + juce::String (windows) + " windows, " + juce::String (controls) + " controls)" + list (over, 5000));
        check (small.isEmpty(), "Every plug-in's window: every knob is at least 28 points across (the smallest: " + juce::String (smallest) + ")" + list (small, 5000));
        check (idle.isEmpty(), "Every plug-in's window: every control in it sets something" + list (idle, 5000));
    }

    //==============================================================================
    /** Every word in a component, with what is wrong with it. */
    inline void readWords (juce::Component& c, const juce::String& where, juce::StringArray& cut, juce::StringArray& faint, juce::StringArray& covered, juce::StringArray& crossed, int& words)
    {
        juce::Image im (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType()); wordwatch::Watcher w (im);
        { juce::Graphics g (w); c.paintEntireComponent (g, false); } w.finish();
        std::vector<juce::Rectangle<int>> resting; every (c, [&] (juce::Component& k) { if (! k.isEnabled() && k.isShowing()) resting.push_back (c.getLocalArea (&k, k.getLocalBounds())); });
        auto rests = [&] (juce::Rectangle<int> r) { for (auto& q : resting) if (q.contains (r.getCentre())) return true; return false; };
        for (size_t i = 0; i < w.words.size(); ++i)
        {
            auto& a = w.words[i]; const auto text = "\"" + a.text.substring (0, 48) + "\""; ++words;
            if (a.cut) cut.addIfNotAlreadyThere (where + " " + text + " " + a.how.trim());
            if (a.contrast < 2.0 && ! rests (a.at)) faint.addIfNotAlreadyThere (where + " " + text + " " + juce::String (a.contrast, 1) + ":1");
            if (a.covered > 0.2) covered.addIfNotAlreadyThere (where + " " + text + " " + juce::String (juce::roundToInt (100.0 * a.covered)) + " %");
            for (size_t j = i + 1; j < w.words.size(); ++j) { const auto both = a.at.getIntersection (w.words[j].at); if (both.getWidth() > 2 && both.getHeight() > 2 && a.text != w.words[j].text) crossed.addIfNotAlreadyThere (where + " " + text + " on \"" + w.words[j].text.substring (0, 48) + "\""); }
        }
    }

    /** The same picture, to the bit. */
    inline bool same (const juce::Image& a, const juce::Image& b)
    {
        if (a.getBounds() != b.getBounds()) return false;
        const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly);
        for (int r = 0; r < x.height; ++r) if (std::memcmp (x.getLinePointer (r), y.getLinePointer (r), (size_t) (x.width * x.pixelStride)) != 0) return false;
        return true;
    }

    /** Drawn by this machine's own painter, a window is what a plain painter in memory makes of it: the largest difference of any
        patch of 24 points, in brightness. On a Mac the Spectral Editor's picture was see-through, and nowhere else. */
    inline double unlikeItself (juce::Component& c)
    {
        // (some windows draw their picture on a thread of their own, and a new one, the first even, can come between the two: then they
        // are two moments, not two painters. The plain one is made again after the other, and all of it again until it is the same)
        auto plainly = [&c] { juce::Image i (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType()); { juce::Graphics g (i); c.paintEntireComponent (g, false); } return i; };
        juce::Image plain, own; double worst = 0.0; constexpr int patch = 24;
        for (int k = 0; k < 20; ++k) { plain = plainly(); own = c.createComponentSnapshot (c.getLocalBounds(), false, 1.0f); if (same (plain, plainly())) break; juce::Thread::sleep (40); }
        for (int y = 0; y + patch <= c.getHeight(); y += patch) for (int x = 0; x + patch <= c.getWidth(); x += patch)
        {
            double a = 0.0, b = 0.0; for (int j = 0; j < patch; j += 2) for (int i = 0; i < patch; i += 2) { a += plain.getPixelAt (x + i, y + j).getBrightness(); b += own.getPixelAt (x + i, y + j).getBrightness(); }
            worst = std::max (worst, std::abs (a - b) / (patch * patch / 4));
        }
        return worst;
    }

    /** The check above, on windows that are made to be wrong, and right. */
    inline void painterCheckTests()
    {
        struct Page : juce::Component
        {
            std::function<bool (int)> light; int painted = 0;
            void paint (juce::Graphics& g) override { g.fillAll (light (painted++) ? juce::Colours::white : juce::Colours::black); }
        };
        auto of = [] (std::function<bool (int)> light) { Page p; p.light = std::move (light); p.setSize (96, 96); return unlikeItself (p); };
        const double late = of ([] (int k) { return k > 0; }), two = of ([] (int k) { return k > 2; }), painter = of ([] (int k) { return k % 2 == 1; });
        check (late < 0.01 && two < 0.01, "A window whose picture comes between the two paintings that are compared is not taken for one painted wrong (" + juce::String (late, 2) + ", " + juce::String (two, 2) + ")");
        check (painter > 0.9, "  and one that this machine's own painter does paint otherwise still is (" + juce::String (painter, 2) + ")");
    }

    inline void wordTests()
    {
        painterCheckTests();
        const auto was = tonkori::ui::colours::schemeName; juce::StringArray cut, faint, covered, crossed, unlike; int words = 0, pages = 0; double most = 0.0; bool slept = true;
        for (auto* scheme : { "Paper", "Ink" })
        {
            if (auto* q = tonkori::ui::findPalette (scheme)) tonkori::ui::applyPalette (*q);
            tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);       // (made in the scheme, as the app remakes it)
            for (auto& e : fx::catalogue())
            {
                auto p = make (e.info.id); if (p == nullptr) continue; preset (*p, juce::jmin (1, (int) p->factoryPresets().size() - 1)); p->prepareToPlay (rate, block);
                std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); if (ed == nullptr) continue;
                ed->setTopLeftPosition (30, 30); ed->addToDesktop (0); ed->setVisible (true);
                for (int k = 0; k < 6; ++k) { play (*p, 0.2); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
                auto page = [&] (const juce::String& which)
                {
                    const auto name = e.info.name + which + (juce::String (scheme) == "Ink" ? " (Ink)" : ""); readWords (*ed, name, cut, faint, covered, crossed, words); ++pages;
                    const double off = unlikeItself (*ed); most = std::max (most, off); if (off > 0.12) unlike.add (name + " " + juce::String (off, 2));
                };
                page ({});
                juce::Button* lid = nullptr; every (*ed, [&] (juce::Component& c) { if (c.getComponentID() == "mini.lid") lid = dynamic_cast<juce::Button*> (&c); });
                if (lid != nullptr) { lid->triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (120); page (" under the lid"); }
                p->editorBeingDeleted (ed.get()); ed = nullptr;
            }
            // and Milnesium asleep, through a whole breath of it: what rises from it comes and goes, and whether the page above caught it
            // at that, and when, was chance (the build Mac, 31 Dec: a "z" nearly gone, at 1.1:1)
            {
                milnesiumwindowtest::Window w; milnesiumtest::setP (*w.p, "dry", 100.0f); milnesiumtest::setP (*w.p, "water", 5.0f);
                w.hear (milnesiumtest::notes (0.6), true); w.steps (60); w.stage->waitForPicture (30000); slept = slept && w.stage->poseNow().shut > 0.99f;
                for (int k = 0; k < 24; ++k) { w.steps (4, 0.05); readWords (*w.ed, juce::String ("Milnesium asleep") + (juce::String (scheme) == "Ink" ? " (Ink)" : ""), cut, faint, covered, crossed, words); }
            }
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }
        check (slept, "Milnesium is asleep where its words are read through a breath of it");
        if (auto* q = tonkori::ui::findPalette (was)) tonkori::ui::applyPalette (*q);
        check (unlike.isEmpty(), "Every plug-in's window, drawn by this machine's own painter, is what a plain painter makes of it (" + juce::String (pages) + " pages in Paper and in Ink, " + juce::String (most, 3) + " at the most)" + list (unlike, 4000));
        check (cut.isEmpty(), "Every plug-in's window: no word is cut at an edge (" + juce::String (words) + " words, in Paper and in Ink)" + list (cut, 9000));
        check (faint.isEmpty(), "Every plug-in's window: every word stands out from what is under it, at least 2:1" + list (faint, 9000));
        check (covered.isEmpty(), "Every plug-in's window: nothing is painted over a word" + list (covered, 9000));
        check (crossed.isEmpty(), "Every plug-in's window: no word lies on another" + list (crossed, 9000));
    }
}

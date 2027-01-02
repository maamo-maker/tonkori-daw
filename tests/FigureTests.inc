// The machine in every plug-in's window (group 284). The owner, 31 Dec: "Create a graphic that is visible in each Tonkori Plugin that
// is also relevant to what the plugin is used for". What a figure promises: there is one for every plug-in; its parts are controls
// that exist, and can be seen and taken hold of; the sound moves it, and in silence it comes to rest and is no longer drawn; the
// same moment gives the same picture; and the window shuts at once, whatever it was drawing.

#include "fx/figure/FigureStage.h"

namespace figuretest
{
    namespace fx = tonkori::fx; namespace fg = tonkori::fx::figure; using everyplugintest::rate; using everyplugintest::block;

    /** A figure and a real processor under it, told what the window would tell it. */
    struct Bench
    {
        fx::Processor& p; fg::Live l; fg::FigureStage::Ear ear;
        explicit Bench (fx::Processor& q) : p (q) { fg::FigureStage::asks (l, p); p.watch (true); }
        ~Bench() { p.watch (false); }
        /** The next moment of what is playing. */
        void hear() { l.running = true; l.dt = 0.04f; l.seconds += 0.04; if (auto* k = p.watch (true)) ear.hear (*k, rate, l); l.turn = p.gainNowDb(); p.tellFigure (l.of); }
        /** The next moment of silence. */
        void quiet() { l.running = false; l.dt = 0.05f; l.seconds += 0.05; l.in = l.out = l.inL = l.inR = l.outL = l.outR = -90; l.turn = 0; l.band.fill (0); l.bandOut.fill (0); ear.mixOut.fill (0); ear.mixIn.fill (0); for (auto& c : ear.x) c.fill (0); p.tellFigure (l.of); }
    };
    inline float apart (const std::vector<float>& a, const std::vector<float>& b) { if (a.size() != b.size()) return 9.0f; float d = 0; for (size_t i = 0; i < a.size(); ++i) d = juce::jmax (d, std::abs (a[i] - b[i])); return d; }
    inline juce::MouseEvent at (juce::Component& c, juce::Point<float> p, juce::Point<float> from, bool dragged, int clicks = 1) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), clicks, dragged); }
    /** How often a control was taken hold of, and let go. */
    struct Grip : juce::AudioProcessorParameter::Listener { juce::AudioProcessorParameter& q; int began = 0, ended = 0; explicit Grip (juce::AudioProcessorParameter& p) : q (p) { q.addListener (this); } ~Grip() override { q.removeListener (this); } void parameterValueChanged (int, float) override {} void parameterGestureChanged (int, bool b) override { ++(b ? began : ended); } };

    static void machines()
    {
        // (these windows are a picture already: the animals, and the microphones)
        const juce::StringArray pictures { "fx.squilla", "fx.milnesium", "fx.pallium", "inst.mesonych", "fx.sepia", "fx.pompilius", "fx.eledone", "fx.benthos", "fx.lapidary" };
        // (what these show is not the sound but what stands still in it, or is told by the display's own clock, or by the song's: they are driven by hand below)
        const juce::StringArray told { "meter.loudness", "meter.surround", "meter.dc", "meter.wordlength", "note.ephemeris", "note.nomos", "fx.earthshine" };
        juce::StringArray none, noControl, unseen, unlike, restless, still, tooLong, noName; int machines = 0, parts = 0; double longest = 0; juce::String slowest; const bool say = juce::SystemStats::getEnvironmentVariable ("TONKORI_FIGURES_SAY", {}).isNotEmpty();
        for (auto& e : fx::catalogue())
        {
            const auto id = e.info.id; auto one = fg::figureFor (id.toStdString()), two = fg::figureFor (id.toStdString()); if (one == nullptr) { if (! pictures.contains (id) && id != "inst.chelys" && id != "inst.donax" && id != "inst.charonia" && id != "inst.praya") none.add (id); continue; } ++machines; const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto p = everyplugintest::make (id); if (p == nullptr) { none.add (id + " (no processor)"); continue; } p->prepareToPlay (rate, block);
            for (auto& h : one->handles) { ++parts; auto* q = p->apvts.getParameter (h.param); if (q == nullptr) noControl.add (id + " " + h.param); if (h.across != nullptr && p->apvts.getParameter (h.across) == nullptr) noControl.add (id + " " + h.across); if (q != nullptr && h.sense == 0.0f && dynamic_cast<juce::AudioParameterBool*> (q) == nullptr) noControl.add (id + " " + h.param + " cannot be held"); if (juce::String (h.name).isEmpty() || h.part <= 0 || h.part > 250) noName.add (id + " " + h.param); }
            if (one->handles.empty()) noControl.add (id + ": no part is a control");
            // the words under it, in the window's own width
            { const juce::String w (one->says); const float wide = juce::GlyphArrangement::getStringWidth (fx::font (11.5f), w) * 0.8f; if (w.isEmpty() || wide > (float) e.info.width - 24.0f) tooLong.add (id + " (" + juce::String (juce::roundToInt (wide)) + " of " + juce::String (e.info.width - 24) + ")"); }
            Bench b (*p); for (int k = 0; k < 40; ++k) { b.quiet(); one->move (b.l); two->move (b.l); } const auto before = one->state;
            // the band plays
            float most = 0; int n = 0; everyplugintest::play (*p, 1.0, [&] (double) { if (++n % 4 != 0) return; b.hear(); one->move (b.l); two->move (b.l); most = juce::jmax (most, apart (before, one->state)); }); if (most < 0.01f && ! told.contains (id)) still.add (id + " (" + juce::String (most, 4) + ")");
            fg::Look look; look.back = { 0.02f, 0.02f, 0.02f }; look.ground = { 0.026f, 0.026f, 0.026f }; fg::Painter a, c; const auto paint = [&look] (fg::Painter& q, fg::Figure& f) { q.begin (f.scene, f.scene.view, 608, 192, look); q.pass(); q.pass(); q.compose (true); }; { std::thread other ([&] { paint (c, *two); }); paint (a, *one); other.join(); } if (a.out != c.out) unlike.add (id);
            std::array<int, 256> seen {}; for (auto k : a.parts) ++seen[(size_t) k]; for (auto& h : one->handles) if (seen[(size_t) h.part] < 12) unseen.add (id + " " + h.name + " (" + juce::String (seen[(size_t) h.part]) + " px)");
            // and stops
            for (int k = 0; k < 460; ++k) { b.quiet(); one->move (b.l); } const auto rest = one->state; float moved = 0; for (int k = 0; k < 12; ++k) { b.quiet(); one->move (b.l); moved = juce::jmax (moved, apart (rest, one->state)); } if (moved > 0.0015f) restless.add (id + " (" + juce::String (moved, 4) + ")");
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; if (took > longest) { longest = took; slowest = id; } if (say) std::cout << "    " << id << " " << juce::roundToInt (took) << " ms, moved " << most << std::endl;
        }
        check (none.isEmpty(), "Figures: every plug-in has its machine, " + juce::String (machines) + " of them" + (none.isEmpty() ? juce::String() : ": none for " + none.joinIntoString (", ")));
        check (noControl.isEmpty(), "Figures: every part that is a control is one the plug-in has (" + juce::String (parts) + " parts)" + (noControl.isEmpty() ? juce::String() : ": " + noControl.joinIntoString (", ")));
        check (noName.isEmpty(), "Figures: every such part says what it is" + (noName.isEmpty() ? juce::String() : ": " + noName.joinIntoString (", ")));
        check (unseen.isEmpty(), "Figures: every such part can be seen and taken hold of" + (unseen.isEmpty() ? juce::String() : ": " + unseen.joinIntoString (", ")));
        check (unlike.isEmpty(), "Figures: the same moment gives the same picture, byte for byte" + (unlike.isEmpty() ? juce::String() : ": " + unlike.joinIntoString (", ")));
        check (still.isEmpty(), "Figures: the sound moves the machine" + (still.isEmpty() ? juce::String() : ": not in " + still.joinIntoString (", ")));
        check (restless.isEmpty(), "Figures: in silence it comes to rest, and is no longer drawn" + (restless.isEmpty() ? juce::String() : ": not " + restless.joinIntoString (", ")));
        check (tooLong.isEmpty(), "Figures: the line under each goes in its window" + (tooLong.isEmpty() ? juce::String() : ": not in " + tooLong.joinIntoString (", ")));
        std::cout << "    the slowest was " << slowest << ", " << juce::roundToInt (longest) << " ms" << std::endl;
    }
    /** The ones that are told: each does what its reading says. */
    static void readings()
    {
        auto run = [] (const char* id, std::initializer_list<std::pair<int, float>> of, int steps = 120) { auto p = everyplugintest::make (id); p->prepareToPlay (rate, block); auto f = fg::figureFor (id); Bench b (*p); b.quiet(); b.l.running = true; b.l.of.fill (0); for (auto& [k, v] : of) b.l.of[(size_t) k] = v; for (int i = 0; i < steps; ++i) f->move (b.l); return f->state; };
        { const auto loud = run ("meter.loudness", { { 0, -14.0f }, { 1, -23.0f }, { 3, 1.0f } }), even = run ("meter.loudness", { { 0, -23.0f }, { 1, -23.0f }, { 3, 1.0f } }), soft = run ("meter.loudness", { { 0, -32.0f }, { 1, -23.0f }, { 3, 1.0f } }); check (loud[0] < -0.05f && std::abs (even[0]) < 0.01f && soft[0] > 0.05f, "Figures: the balance goes down on the side of what is louder, and is level on the target (" + juce::String (loud[0], 3) + ", " + juce::String (even[0], 3) + ", " + juce::String (soft[0], 3) + ")"); }
        { const auto a = run ("meter.dc", { { 0, 0.01f }, { 1, -0.01f } }), z = run ("meter.dc", {}); check (a[0] > 0.5f && a[1] < -0.5f && std::abs (z[0]) < 0.002f, "Figures: an offset turns the compass its way, and nothing else does (" + juce::String (a[0], 2) + ", " + juce::String (a[1], 2) + ")"); }
        { const auto a = run ("meter.wordlength", { { 0, 16.0f }, { 2, (float) 0xffff00 } }); int up = 0; for (size_t k = 0; k < 24; ++k) up += a[2 * k] > 0.9f; check (up == 16, "Figures: sixteen bits lift sixteen weights (" + juce::String (up) + ")"); }
        { const auto a = run ("meter.surround", { { 2, -6.0f }, { 9, -12.0f } }); int lit = 0; for (size_t k = 0; k < 16; ++k) lit += a[k] > 0.2f; check (lit == 2 && a[2] > a[9], "Figures: a lamp is lit where a loudspeaker sounds, and only there (" + juce::String (lit) + ")"); }
        { const auto a = run ("fx.earthshine", { { 0, 1.0f } }), b = run ("fx.earthshine", { { 0, 3.8e8f } }); check (b[0] > 0.9f && a[0] < 0.05f, "Figures: the Moon is as far as the sound is sent (" + juce::String (a[0], 2) + ", " + juce::String (b[0], 2) + ")"); }
        // (told by the plug-in itself, at both ends of its range: absolute zero once read as nothing said, and the probe stood at room temperature)
        { auto stands = [] (float kelvin) { auto p = everyplugintest::make ("fx.kelvin"); p->prepareToPlay (rate, block); auto* q = p->apvts.getParameter ("temp"); q->setValueNotifyingHost (q->convertTo0to1 (kelvin)); auto f = fg::figureFor ("fx.kelvin"); Bench b (*p); int n = 0; everyplugintest::play (*p, 4.0, [&] (double) { if (++n % 4 != 0) return; b.hear(); f->move (b.l); }); return f->state.front(); }; const float cold = stands (0.0f), room = stands (293.0f), hot = stands (1.0e6f); check (cold < -2.75f && std::abs (room + 0.50f) < 0.05f && hot > 2.75f, "Figures: the probe stands at the temperature, from absolute zero up (" + juce::String (cold, 2) + ", " + juce::String (room, 2) + ", " + juce::String (hot, 2) + ")"); }
        { const auto a = run ("note.nomos", { { 0, 1.0f }, { 1, 0.25f } }, 60), b = run ("note.nomos", { { 0, 1.0f }, { 1, 0.75f } }, 60); check (apart (a, b) > 1.0f, "Figures: the barrel stands where the song does"); }
        { const auto a = run ("note.ephemeris", { { 0, 2.0f }, { 1, 0.5f }, { 2, 2.0f }, { 11, 0.5f }, { 12, 1.0f } }), b = run ("note.ephemeris", { { 0, 2.0f }, { 1, 1.5f }, { 2, 2.0f }, { 11, 0.5f }, { 12, 1.0f } }); check (std::abs (apart (a, b) - 1.0f) < 0.01f, "Figures: each planet stands at its own angle"); }
        // what turns down the gain shows it: a compressor that takes 12 dB is not where one that takes none is
        for (auto* id : { "dyn.compressor", "dyn.limiter", "dyn.bridge", "dyn.valve", "dyn.opto", "dyn.deesser", "dyn.dynamics", "strip.bus" }) { auto p = everyplugintest::make (id); p->prepareToPlay (rate, block); auto a = fg::figureFor (id), b = fg::figureFor (id); Bench t (*p); everyplugintest::play (*p, 0.2); t.hear(); for (int k = 0; k < 60; ++k) { t.l.turn = 0; a->move (t.l); t.l.turn = -12; b->move (t.l); } const float d = apart (a->state, b->state); if (d < 0.1f) check (false, juce::String ("Figures: ") + id + " shows how much it takes away (" + juce::String (d, 3) + ")"); }
        check (true, "Figures: each of the eight that hold back shows how much it does");
    }
    /** In the window: the hand, and the thread it is drawn on. */
    static void windows()
    {
        fg::FigureStage::resting() = false; fx::ui::Editor::screenHeightForTests() = 1600;      // (said, and not the bench's own: on a low one the machine is left out, which is looked at at the end)
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }; tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        for (auto* id : { "dyn.compressor", "eq.parametric", "dyn.deesser", "fx.springtide" })
        {
            auto p = everyplugintest::make (id); p->prepareToPlay (rate, block); std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); ed->setTopLeftPosition (20, 20); ed->addToDesktop (0); ed->setVisible (true); auto* s = dynamic_cast<fg::FigureStage*> (ed->findChildWithID ("fx.figure")); check (s != nullptr && s->isShowing(), juce::String ("Figures: the window of ") + id + " shows its machine"); if (s == nullptr || ! s->isShowing()) continue;
            const auto until = juce::Time::getMillisecondCounter() + 90000; while (! s->finished() && juce::Time::getMillisecondCounter() < until) pump (40); pump (60); check (s->finished() && s->framesDrawn() > 0, juce::String ("Figures: ") + id + "'s is drawn to its end (" + juce::String (s->framesDrawn()) + " pictures)");
            const auto drawn = s->framesDrawn(); pump (500); check (s->framesDrawn() - drawn <= 1, "Figures: and then, in silence, not again (" + juce::String (s->framesDrawn() - drawn) + ")");
            int taken = 0; juce::StringArray wrong; for (auto& h : s->handlesNow())
            {
                const auto at0 = s->placeOf (h.part); if (at0.x < 0) { wrong.add (juce::String (h.name) + " not seen"); continue; } auto* q = p->apvts.getParameter (h.param); q->setValueNotifyingHost (h.sense == 0.0f ? 0.0f : 0.5f); const float was = q->getValue(); Grip g (*q); s->mouseMove (at (*s, at0, at0, false)); s->mouseDown (at (*s, at0, at0, false)); const float down = q->getValue(); const auto to = at0.translated (0, -120);      /* (far enough for a control of three steps) */ s->mouseDrag (at (*s, to, at0, true)); const float dragged = q->getValue(); s->mouseUp (at (*s, to, at0, true)); const float after = q->getValue(); ++taken;
                if (g.began != 1 || g.ended != 1) wrong.add (juce::String (h.name) + ": " + juce::String (g.began) + " began, " + juce::String (g.ended) + " ended"); if (h.sense == 0.0f ? (down < 0.9f || after > 0.1f) : ((dragged - was) * h.sense < 0.05f && q->getNumSteps() > 20)) wrong.add (juce::String (h.name) + ": " + juce::String (was, 2) + " to " + juce::String (h.sense == 0.0f ? down : dragged, 2));
                if (h.sense != 0.0f) { s->mouseDoubleClick (at (*s, at0, at0, false, 2)); if (std::abs (q->getValue() - q->getDefaultValue()) > 0.001f) wrong.add (juce::String (h.name) + " does not go back"); } pump (30);
            }
            check (wrong.isEmpty() && taken > 0, juce::String ("Figures: in ") + id + " a part that is dragged moves its control, in one gesture, and a part that is held is on while it is (" + juce::String (taken) + ")" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString (", ")));
            // two paintings of one moment, while it moves
            std::thread band ([&p] { for (int k = 0; k < 10; ++k) { everyplugintest::play (*p, 0.1); juce::Thread::sleep (60); } }); bool same = true; for (int k = 0; k < 6; ++k) { pump (70); juce::Image a (juce::Image::ARGB, s->getWidth(), s->getHeight(), true, juce::SoftwareImageType()), b = a.createCopy(); { juce::Graphics g (a); s->paint (g); } juce::Thread::sleep (40); { juce::Graphics g (b); s->paint (g); } juce::Image::BitmapData u (a, juce::Image::BitmapData::readOnly), v (b, juce::Image::BitmapData::readOnly); for (int y = 0; y < a.getHeight(); ++y) same = same && std::memcmp (u.getLinePointer (y), v.getLinePointer (y), (size_t) a.getWidth() * 4) == 0; } band.join(); check (same, "Figures: two paintings of one moment are the same, whatever the thread is drawing");
            ed->setSize (ed->getWidth() + 2, ed->getHeight() + 2); pump (30); const auto t0 = juce::Time::getMillisecondCounterHiRes(); ed.reset(); const double took = juce::Time::getMillisecondCounterHiRes() - t0; check (took < 1500, "Figures: the window shuts at once, in the middle of a picture (" + juce::String (juce::roundToInt (took)) + " ms)");
        }
        // the controls come first on a low screen
        check (fx::ui::Editor::figureFits (880, 700, 1.0f, 1200) && ! fx::ui::Editor::figureFits (880, 700, 1.0f, 900) && ! fx::ui::Editor::figureFits (880, 700, 2.0f, 1200), "Figures: where the window with its machine would not go on the screen, the machine is left out");
        {
            int wide = 0; auto opened = [&wide] (int screen) { fx::ui::Editor::screenHeightForTests() = screen; auto p = everyplugintest::make ("dyn.compressor"); wide = p->info.width; std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); ed->addToDesktop (0); ed->setVisible (true); auto* s = ed->findChildWithID ("fx.figure"); return std::pair { ed->getHeight(), s != nullptr && s->isShowing() }; };
            const auto high = opened (1600), low = opened (720); check (high.second && ! low.second && high.first - low.first == fx::ui::Editor::figureHeightFor (wide), "Figures: on a low screen the window opens without its machine, as high as its controls (" + juce::String (high.first) + " and " + juce::String (low.first) + " points)");
        }
        fx::ui::Editor::screenHeightForTests() = 0; fg::FigureStage::resting() = true; juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    static void tests() { machines(); readings(); windows(); }
}

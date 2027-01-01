#pragma once

#include "FxUI.h"
#include "figure/FigureStage.h"
#include "BenthosFigure.h"

/*  The window of Rumbling in the Benthos: the sea bed on its stand (BenthosFigure.h), and round it the controls. A burrow is put where
    it is to be heard by dragging it over the ground, and in the song's time it catches on the rings; a click on it knocks there. Under
    the picture stands, in plain words, when each is heard and on which note, and on a line of sixteen steps the pattern
    they make together. */

namespace tonkori::fx::benthos3d
{
    namespace ui = tonkori::fx::ui; namespace col = tonkori::ui::colours;

    /** When each burrow is heard, on a line: sixteen rings, or a second of the ground's own time. */
    class Steps : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        Steps (Processor& p, Live& l) : proc (p), live (l)
        {
            setTooltip ("When each burrow's first answer is heard after a hit"); rings.setComponentID ("fx.benthos.rings"); rings.setButtonText ("To the rings"); rings.setTooltip ("Puts every burrow on the ring nearest to it. They leave their rings when the weight or the ears are moved"); rings.onClick = [this] { toRings(); }; addAndMakeVisible (rings); startTimerHz (20);
        }
        void resized() override { rings.setBounds (getWidth() - 104, 9, 92, 22); }
        /** Every burrow on to the ring nearest to it. */
        void toRings()
        {
            for (int b = 0; b < be::burrows; ++b)
            {
                auto *px = proc.apvts.getParameter (Bed::id (b, 0)), *py = proc.apvts.getParameter (Bed::id (b, 1)); double x = proc.raw (Bed::id (b, 0)), y = proc.raw (Bed::id (b, 1)); if (! be::toNearestRing (proc.raw ("sx"), proc.raw ("sy"), proc.raw ("ex"), proc.raw ("ey"), x, y)) continue;
                for (auto [q, v] : { std::pair { px, x }, std::pair { py, y } }) { const float to = q->convertTo0to1 ((float) v); if (std::abs (to - q->getValue()) < 1.0e-6f) continue; q->beginChangeGesture(); q->setValueNotifyingHost (to); q->endChangeGesture(); }
            }
        }

        struct When { double late = 0, rings = 0, hertz = 0; bool home = false; float loud = 0; };
        /** As the controls stand. */
        static When when (const Processor& p, const Live& l, int b)
        {
            When w; w.home = p.raw (Bed::id (b, 3)) > 0.5f; w.hertz = p.raw ("pitch") * std::exp2 (p.raw (Bed::id (b, 2)) / 12.0); w.loud = l.loud[(size_t) b].load (std::memory_order_relaxed);
            const double metres = be::way (p.raw ("sx"), p.raw ("sy"), p.raw ("ex"), p.raw ("ey"), p.raw (Bed::id (b, 0)), p.raw (Bed::id (b, 1))), u = l.unit.load (std::memory_order_relaxed); w.rings = metres / be::ring;
            w.late = p.raw ("time") > 0.5f && u > 0 ? w.rings * u : metres / be::Soil::of (p.raw ("soil") * 0.01).group (w.hertz); return w;
        }
        void paint (juce::Graphics& g) override
        {
            const int time = juce::roundToInt (proc.raw ("time")); const auto r = getLocalBounds().toFloat().reduced (12.0f, 0.0f); const float y = r.getY() + 21.0f; const double whole = time > 0 ? 16.0 : 1.0;
            auto xOf = [&] (double at) { return r.getX() + 70.0f + (r.getWidth() - 192.0f) * (float) (at / whole); };
            g.setColour (col::textDim); g.setFont (ui::font (11.0f, true)); g.drawText ("HEARD", juce::Rectangle<float> (r.getX(), y - 8.0f, 60.0f, 16.0f), juce::Justification::centredLeft);
            g.setColour (col::lineStrong); g.drawHorizontalLine (juce::roundToInt (y), xOf (0), xOf (whole)); g.setFont (ui::mono (9.5f));
            for (int k = 0; k <= (time > 0 ? 16 : 10); ++k)
            {
                const bool strong = time > 0 ? k % 4 == 0 : k % 5 == 0; const float x = xOf (time > 0 ? k : k * 0.1); g.setColour (strong ? col::text.withAlpha (0.7f) : col::lineStrong); g.drawVerticalLine (juce::roundToInt (x), y - (strong ? 5.0f : 3.0f), y + (strong ? 6.0f : 4.0f));
                if (strong) { g.setColour (col::textDim); const juce::String t = time > 0 ? (k == 0 ? juce::String ("hit") : juce::String (be::inNotes (k, time))) : (k == 0 ? juce::String ("hit") : juce::String (k * 100) + " ms"); g.drawText (t, juce::Rectangle<float> (70.0f, 12.0f).withCentre ({ x, y + 12.0f }), juce::Justification::centred, false); }
            }
            // (those on one step, or too near to be told apart, stand side by side, each with a mark where it really is)
            struct Dot { float x; int b; float loud; }; std::vector<Dot> dots; for (int b = 0; b < be::burrows; ++b) { const auto w = when (proc, live, b); const double where = time > 0 ? w.rings : w.late; if (w.home && where <= whole * 1.01) dots.push_back ({ xOf (where), b, w.loud }); } std::stable_sort (dots.begin(), dots.end(), [] (const Dot& a, const Dot& c) { return a.x < c.x; });
            float free_ = -100.0f; for (auto& d : dots)
            {
                const float x = juce::jmax (d.x, free_); free_ = x + 15.5f; if (x > d.x + 0.5f) { g.setColour (col::textDim); g.drawVerticalLine (juce::roundToInt (d.x), y - 10.0f, y - 7.0f); }
                auto dot = juce::Rectangle<float> (15.0f, 15.0f).withCentre ({ x, y }); g.setColour (col::bg); g.fillEllipse (dot.expanded (1.5f)); const float lit = juce::jlimit (0.0f, 1.0f, d.loud * 1.6f); g.setColour (col::panelHi.interpolatedWith (col::accent, lit)); g.fillEllipse (dot); g.setColour (lit > 0.5f ? col::accent : col::textDim); g.drawEllipse (dot.reduced (0.5f), 1.0f);
                g.setColour (lit > 0.5f ? col::bg : col::text); g.setFont (ui::font (10.5f, true)); g.drawText (juce::String (d.b + 1), dot, juce::Justification::centred, false);
            }
        }

    private:
        Processor& proc; Live& live; juce::TextButton rings; std::array<float, 64> seen {};
        void timerCallback() override
        {
            if (! isShowing()) return; std::array<float, 64> n {}; size_t k = 0; for (int b = 0; b < be::burrows; ++b) { const auto w = when (proc, live, b); n[k++] = (float) w.rings; n[k++] = (float) w.late; n[k++] = w.home ? 1.0f : 0.0f; n[k++] = (float) juce::roundToInt (w.loud * 12.0f); } n[k] = proc.raw ("time"); { bool off = false; for (int b = 0; b < be::burrows; ++b) { const float r = n[(size_t) b * 4]; off = off || std::abs (r - std::round (r)) > 0.004f; } const bool can = off && n[k] > 0.5f; if (rings.isEnabled() != can) rings.setEnabled (can); } if (n != seen) { seen = n; repaint(); }
        }
    };

    /** One burrow: whether somebody lives there, how high a voice, when it is heard and on which note. */
    class Home : public juce::Component, private juce::Timer
    {
    public:
        Home (Processor& p, Live& l, int which) : proc (p), live (l), b (which), voice (p, Bed::id (which, 2), "Voice"), home (p, Bed::id (which, 3), juce::String (which + 1))
        {
            home.setTooltip ("Burrow " + juce::String (b + 1) + ": somebody at home, or nobody"); addAndMakeVisible (voice); addAndMakeVisible (home); startTimerHz (12);
        }
        void resized() override { auto r = getLocalBounds(); voice.setBounds (r.removeFromLeft (60)); r.removeFromLeft (3); home.setBounds (r.removeFromTop (22).withWidth (30).translated (0, 3)); }
        void paint (juce::Graphics& g) override
        {
            const auto w = Steps::when (proc, live, b); const int time = juce::roundToInt (proc.raw ("time")); auto r = getLocalBounds().withTrimmedLeft (63).withTrimmedTop (29); const float fade = w.home ? 1.0f : 0.45f;
            auto line = [&] (const juce::String& s, juce::Colour c, float size) { g.setColour (c.withMultipliedAlpha (fade)); g.setFont (ui::mono (size)); g.drawFittedText (s, r.removeFromTop (14), juce::Justification::centredLeft, 1, 0.75f); };
            if (time > 0) line (juce::String (be::inNotes (w.rings, time)).replace ("about ", juce::String::fromUTF8 ("\xe2\x89\x88 ")), col::text, 11.5f); line (juce::String (juce::roundToInt (w.late * 1000.0)) + " ms", time > 0 ? col::textDim : col::text, 10.5f);
            const double note = 69.0 + 12.0 * std::log2 (w.hertz / 440.0); const int near_ = juce::roundToInt (note), cents = juce::roundToInt ((note - near_) * 100.0); line (juce::MidiMessage::getMidiNoteName (near_, true, true, 4) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents)), col::textDim, 10.5f);
        }

    private:
        Processor& proc; Live& live; int b; ui::Knob voice; ui::Toggle home; std::array<float, 5> seen {};
        void timerCallback() override { if (! isShowing()) return; const auto w = Steps::when (proc, live, b); const std::array<float, 5> n { (float) w.rings, (float) w.late, (float) w.hertz, w.home ? 1.0f : 0.0f, proc.raw ("time") }; if (n != seen) { seen = n; repaint(); } }
    };

    class Panel : public juce::Component
    {
    public:
        static constexpr int width = 1120, height = 736, rowHeight = 98, stageHeight = 400 + figure::FigureStage::words, stepsHeight = 38, homesHeight = 72;

        Panel (Processor& p, Live& l) : proc (p), stage (p, std::make_unique<Bed> (l)), steps (p, l)
        {
            addAndMakeVisible (stage); addAndMakeVisible (steps);
            for (int b = 0; b < be::burrows; ++b) { auto* h = homes.add (new Home (p, l, b)); addAndMakeVisible (h); }
            rows[0] = { { "What is heard", { knob ("own", "Itself"), knob ("ground", "Ground"), knob ("voices", "Rumbles") } },
                        { "The ground", { knob ("shake", "Strikes"), knob ("soil", "Soil"), menu ("time", "A ring is", "How far the wave gets in the song's time: from one ring to the next. The ground's own: as fast as such a soil carries it") } },
                        { "The ears", { knob ("height", "Height"), knob ("apart", "Apart"), knob ("mono", "One below") } },
                        { "The day", { knob ("hour", "Hour"), knob ("colony", "Colony") } } };
            rows[1] = { { "How they answer", { knob ("eager", "Eager"), knob ("chorus", "Chorus"), knob ("turns", "Turns"), knob ("give", "Give way"), knob ("unasked", "Unasked") } },
                        { "Their voice", { knob ("pitch", "Pitch"), knob ("fall", "Falls"), knob ("length", "Length"), knob ("count", "Rumbles"), knob ("gap", "Between"), menu ("gaps", "One to the next", "From one rumble to the next: a time of its own, or in the song's time") , knob ("tube", "Tube"), knob ("rattle", "Rattle") } } };
        }

        void resized() override
        {
            auto r = getLocalBounds(); lay (rows[0], r.removeFromTop (rowHeight)); lay (rows[1], r.removeFromBottom (rowHeight)); stage.setBounds (r.removeFromTop (stageHeight)); steps.setBounds (r.removeFromTop (stepsHeight));
            r = r.reduced (12, 0); const int each = r.getWidth() / be::burrows; for (int b = 0; b < be::burrows; ++b) homes[b]->setBounds (r.getX() + b * each, r.getY(), each - 4, homesHeight);
        }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (col::bg); g.setColour (col::textDim); g.setFont (ui::font (11.0f)); for (auto* m : menus) g.drawText (m->getName(), m->getBounds().translated (0, -25).withHeight (14), juce::Justification::centred);
            for (auto& row : rows) for (auto& grp : row) { g.setColour (col::textDim); g.setFont (ui::font (11.0f, true)); g.drawText (grp.title.toUpperCase(), grp.box.withHeight (14).reduced (4, 0), juce::Justification::centredLeft); g.setColour (col::line); g.drawHorizontalLine (grp.box.getY() + 15, (float) grp.box.getX() + 4.0f, (float) grp.box.getRight() - 4.0f); }
        }

    private:
        struct Grp { juce::String title; std::vector<juce::Component*> items; juce::Rectangle<int> box; };
        Processor& proc; std::vector<Grp> rows[2]; juce::OwnedArray<ui::Knob> knobs; juce::OwnedArray<ui::Choice> menus; juce::OwnedArray<Home> homes;
    public:
        figure::FigureStage stage; Steps steps;
    private:
        juce::Component* knob (const char* id, const char* label) { auto* k = knobs.add (new ui::Knob (proc, id, label)); addAndMakeVisible (k); return k; }
        juce::Component* menu (const char* id, const char* label, const char* tip) { auto* c = menus.add (new ui::Choice (proc, id)); c->setName (label); c->setTooltip (tip); addAndMakeVisible (c); return c; }
        static int wide (juce::Component* c) { return dynamic_cast<juce::ComboBox*> (c) != nullptr ? 136 : 70; }
        void lay (std::vector<Grp>& row, juce::Rectangle<int> r)
        {
            r.reduce (10, 6); int need = 0; for (auto& g : row) for (auto* c : g.items) need += wide (c); const int gap = row.size() > 1 ? (r.getWidth() - need) / (int) (row.size() - 1) : 0; int x = r.getX();
            for (auto& g : row) { const int from = x; for (auto* c : g.items) { const int w = wide (c); if (w > 100) c->setBounds (x + 4, r.getY() + 43, w - 8, 22); else c->setBounds (x + 1, r.getY() + 17, w - 2, r.getHeight() - 15); x += w; } g.box = { from, r.getY(), x - from, r.getHeight() }; x += gap; }
        }
    };
}

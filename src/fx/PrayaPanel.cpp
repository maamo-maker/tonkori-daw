#include "Praya.h"
#include "Miniature.h"
#include "PlayedPanel.h"

/*  Praya's window: the orchestra from above, as the conductor has it. Every chair is a player, lit by what comes from it; press a
    section to send it out or call it back. Under it a keyboard that shows who has which note, the ways of playing, each section's
    level and octave, and the controls for all of them. */

namespace tonkori::fx
{
    namespace
    {
        namespace orch = orchestra;
        namespace col = tonkori::ui::colours;
        using ui::font;

        juce::Colour familyColour (orch::Family f) { return f == orch::strings ? miniui::roleColour (0) : (f == orch::woodwinds ? miniui::roleColour (1) : miniui::roleColour (2)); }
        juce::String nameOf (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }

        //==============================================================================
        class Stage : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Stage (Praya& p) : praya (p), vblank (this, [this] { tick(); })
            {
                setOpaque (true); setComponentID ("praya.stage"); setTooltip ("Press a section to send it out, or to call it back"); for (auto& l : lit) l = 0.0f;
            }

            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat(); g.fillAll (col::lane);
                // the risers, and the conductor
                for (float d : { 4.6f, 7.4f, 9.8f, 12.3f }) { juce::Path p; for (int i = 0; i <= 60; ++i) { const auto q = spot (-1.06f + 2.12f * (float) i / 60.0f, d); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } g.setColour (col::line); g.strokePath (p, juce::PathStrokeType (1.0f)); }
                const auto c = juce::Point<float> (all.getCentreX(), all.getBottom() - 15.0f); g.setColour (col::textDim); g.fillRoundedRectangle (juce::Rectangle<float> (26.0f, 9.0f).withCentre (c), 2.0f);

                for (int pass = 0; pass < 2; ++pass) for (int s = 0; s < orch::numSections; ++s)
                {
                    const auto& what = orch::sections[s]; const auto i = (size_t) s; const bool on = praya.isOn (s); const auto own = familyColour (what.family); const int people = std::max (1, praya.shown.people[i].load()); const float level = lit[i];
                    if (pass == 0) for (int k = 0; k < people; ++k)
                    {
                        const auto p = chair (s, k, people); const float r = 6.0f; const auto e = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p);
                        if (on && level > 0.02f) { g.setColour (own.withAlpha (0.18f * std::min (1.0f, level * 1.5f))); g.fillEllipse (e.expanded (3.0f + 6.0f * level)); }
                        g.setColour (on ? col::panelHi.interpolatedWith (own, 0.25f + 0.75f * std::min (1.0f, level * 1.6f)) : col::lane); g.fillEllipse (e); g.setColour (on ? own.withAlpha (0.9f) : col::textDim.withAlpha (0.5f)); g.drawEllipse (e.reduced (0.5f), 1.0f);
                    }
                    if (pass == 0) continue;
                    // its name, and what it plays
                    const auto at = labelSpot (s); juce::StringArray notes; for (auto& n : praya.shown.note[i]) if (const int k = n.load(); k >= 0 && ! notes.contains (nameOf (k))) notes.add (nameOf (k));
                    g.setFont (font (11.5f, on)); g.setColour (on ? (s == over ? col::text : col::text.withAlpha (0.92f)) : col::textDim); g.drawText (what.name, juce::Rectangle<float> (120.0f, 15.0f).withCentre (at), juce::Justification::centred);
                    if (! notes.isEmpty()) { g.setFont (font (10.5f)); g.setColour (col::textDim); g.drawText (notes.joinIntoString (" "), juce::Rectangle<float> (120.0f, 13.0f).withCentre (at.translated (0.0f, 13.0f)), juce::Justification::centred); }
                }
                g.setFont (font (12.0f)); g.setColour (col::textDim); int n = 0; for (int s = 0; s < orch::numSections; ++s) if (praya.isOn (s)) n += praya.shown.people[(size_t) s].load(); g.drawText (juce::String (n) + (n == 1 ? " player" : " players"), getLocalBounds().reduced (14, 10), juce::Justification::topLeft);
                g.setColour (col::line); g.drawRect (all, 1.0f);
            }

            void mouseMove (const juce::MouseEvent& e) override { const int s = at (e.position); setMouseCursor (s >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); if (s != over) { over = s; repaint(); } }
            void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
            void mouseDown (const juce::MouseEvent& e) override
            {
                if (const int s = at (e.position); s >= 0) if (auto* p = praya.apvts.getParameter ("s" + juce::String (s + 1) + ".on")) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f); p->endChangeGesture(); repaint(); }
            }

        private:
            Praya& praya; juce::VBlankAttachment vblank; std::array<float, orch::numSections> lit; int over = -1, wasPeople = 0, wasOn = 0, wasNotes = 0; double then = 0.0;

            /** A place on the stage: to the side, -1 to 1, and how far back, in metres. */
            juce::Point<float> spot (float place, float metres) const noexcept
            {
                const float w = (float) getWidth(), h = (float) getHeight(), a = place * 1.36f, d = (metres - 2.0f) / 12.2f; return { w * 0.5f + std::sin (a) * w * (0.14f + 0.35f * d), h - 26.0f - std::cos (a) * h * (0.06f + 0.84f * d) };
            }
            juce::Point<float> chair (int s, int k, int people) const noexcept
            {
                const auto& w = orch::sections[s]; const int rows = people > 3 ? 2 : 1, perRow = (people + rows - 1) / rows, row = k / perRow, inRow = std::min (perRow, people - row * perRow); const auto c = spot ((float) w.place, (float) w.distance);
                const auto along = (spot ((float) w.place + 0.02f, (float) w.distance) - spot ((float) w.place - 0.02f, (float) w.distance)), back = spot ((float) w.place, (float) w.distance + 0.2f) - spot ((float) w.place, (float) w.distance - 0.2f); const auto u = along / std::max (0.01f, along.getDistanceFromOrigin()), v = back / std::max (0.01f, back.getDistanceFromOrigin());
                return c + u * (((float) (k % perRow) - (float) (inRow - 1) * 0.5f) * 16.5f) + v * ((float) row * 15.0f - (float) (rows - 1) * 7.5f);
            }
            juce::Point<float> labelSpot (int s) const noexcept { const int people = std::max (1, praya.shown.people[(size_t) s].load()); float low = 0.0f, x = 0.0f; for (int k = 0; k < people; ++k) { const auto p = chair (s, k, people); low = std::max (low, p.y); x += p.x / (float) people; } return { x, low + 14.5f }; }
            int at (juce::Point<float> p) const noexcept
            {
                int best = -1; float least = 30.0f; for (int s = 0; s < orch::numSections; ++s) { const int people = std::max (1, praya.shown.people[(size_t) s].load()); for (int k = 0; k < people; ++k) if (const float d = chair (s, k, people).getDistanceFrom (p); d < least) { least = d; best = s; } if (const float d = labelSpot (s).getDistanceFrom (p); d < least) { least = d; best = s; } } return best;
            }
            void tick()
            {
                const double t = juce::Time::getMillisecondCounterHiRes() * 0.001; const float dt = (float) juce::jlimit (0.0, 0.1, t - then); then = t; bool moves = false; int people = 0, on = 0, notes = 0;
                for (size_t i = 0; i < lit.size(); ++i)
                {
                    const float db = 20.0f * std::log10 (std::max (1.0e-6f, praya.shown.level[i].load())), to = juce::jlimit (0.0f, 1.0f, (db + 44.0f) / 44.0f), was = lit[i]; lit[i] += (to - lit[i]) * (1.0f - std::exp (-dt * (to > lit[i] ? 30.0f : 9.0f))); if (lit[i] < 0.004f && to == 0.0f) lit[i] = 0.0f;
                    moves = moves || std::abs (lit[i] - was) > 0.002f; people += praya.shown.people[i].load(); on += praya.isOn ((int) i) ? 1 << i : 0; for (auto& n : praya.shown.note[i]) notes = notes * 31 + n.load();
                }
                if (moves || people != wasPeople || on != wasOn || notes != wasNotes) { wasPeople = people; wasOn = on; wasNotes = notes; repaint(); }
            }
        };

        //==============================================================================
        /** Seven octaves: press to play; each key that sounds is lit by the family that has it. */
        class Keys : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Keys (Praya& p) : praya (p), vblank (this, [this] { tick(); }) { setOpaque (true); setComponentID ("praya.keys"); setTooltip ("Press to play; further down a key is louder"); }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (col::lane); const auto ivory = juce::Colour (0xffe9e6df), ebony = juce::Colour (0xff1d1c1a);
                for (int pass = 0; pass < 2; ++pass) for (int n = lowest; n <= highest; ++n)
                {
                    const bool black = juce::MidiMessage::isMidiNoteBlack (n); if (black != (pass == 1)) continue;
                    const auto r = keyArea (n); auto c = black ? ebony : ivory; bool has[orch::families] {}; for (int s = 0; s < orch::numSections; ++s) for (auto& x : praya.shown.note[(size_t) s]) if (x.load() == n) has[orch::sections[s].family] = true;
                    if (n == pressed) c = c.interpolatedWith (col::accent, 0.35f);
                    g.setColour (c); g.fillRect (r.reduced (0.5f, 0.0f));
                    // a band for each family that has it
                    for (int f = 0, at = 0; f < orch::families; ++f) if (has[f]) { g.setColour (familyColour ((orch::Family) f)); g.fillRect (r.reduced (1.5f, 0.0f).withHeight (r.getHeight() * 0.17f).translated (0.0f, r.getHeight() * ((black ? 0.12f : 0.20f) + 0.20f * (float) at++))); } if (! black && n % 12 == 0) { g.setColour (ebony.withAlpha (0.6f)); g.setFont (font (9.5f)); g.drawText (nameOf (n), r.withTrimmedTop (r.getHeight() - 12.0f).expanded (4.0f, 0.0f), juce::Justification::centred); }
                }
                g.setColour (col::line); g.drawRect (getLocalBounds().toFloat(), 1.0f);
            }
            void mouseDown (const juce::MouseEvent& e) override { go (e.position, true); }
            void mouseDrag (const juce::MouseEvent& e) override { go (e.position, false); }
            void mouseUp (const juce::MouseEvent&) override { if (pressed >= 0) praya.touchNote (pressed, 0.0, false); pressed = -1; repaint(); }
        private:
            static constexpr int lowest = 24, highest = 108;
            Praya& praya; juce::VBlankAttachment vblank; int pressed = -1, was = 0;
            static int white (int n) noexcept { static constexpr int of[] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 }; return n / 12 * 7 + of[n % 12]; }
            juce::Rectangle<float> keyArea (int n) const noexcept { const float w = (float) getWidth() / (float) (white (highest) - white (lowest) + 1), h = (float) getHeight(), x = (float) (white (n) - white (lowest)) * w; return juce::MidiMessage::isMidiNoteBlack (n) ? juce::Rectangle<float> (x + w * 0.68f, 0.0f, w * 0.64f, h * 0.60f) : juce::Rectangle<float> (x, 0.0f, w, h); }
            void go (juce::Point<float> p, bool first)
            {
                int n = -1; for (int black = 1; black >= 0 && n < 0; --black) for (int k = lowest; k <= highest; ++k) if (juce::MidiMessage::isMidiNoteBlack (k) == (black == 1) && keyArea (k).contains (p)) { n = k; break; }
                if (n < 0 || (! first && n == pressed)) return;
                // (the new note before the old one is let go: one bow, one breath)
                const int old = pressed; praya.touchNote (n, 0.3 + 0.65 * juce::jlimit (0.0, 1.0, (double) p.y / std::max (1, getHeight())), true); if (old >= 0) praya.touchNote (old, 0.0, false); pressed = n; repaint();
            }
            void tick() { int h = pressed; for (auto& s : praya.shown.note) for (auto& n : s) h = h * 31 + n.load(); if (h != was) { was = h; repaint(); } }
        };

        //==============================================================================
        class Panel : public played::Sections, private juce::Timer
        {
        public:
            explicit Panel (Praya& p) : Sections (p, "praya."), praya (p), stage (p), keyboard (p)
            {
                addAndMakeVisible (stage); addAndMakeVisible (keyboard);
                for (int k = 0; k < 3; ++k) { auto* b = sizes.add (new played::Pick (orch::sizeNames[k], {})); b->setComponentID ("praya.size." + juce::String (k)); b->onClick = [this, k] { put ("size", (float) k); refresh(); }; b->setTooltip (k == 0 ? "One or two to a part" : (k == 1 ? "As for a film on a small stage" : "Everybody: a good deal more work for the machine")); addAndMakeVisible (b); }
                deal.setComponentID ("praya.deal"); deal.setTooltip ("How a chord is dealt out: to every section that has the notes, or among each family, the top to its highest instruments"); addAndMakeVisible (deal);
                for (int a = 0; a < orch::ways; ++a) { auto* b = arts.add (new played::Pick (orch::wayNames[a], "-")); b->setComponentID ("praya.art." + juce::String (a)); b->onClick = [this, a] { praya.choose (a); refresh(); }; addAndMakeVisible (b); }
                for (int s = 0; s < orch::numSections; ++s)
                {
                    const auto id = "s" + juce::String (s + 1) + "."; const juce::String name (orch::sections[s].name); auto& c = columns[(size_t) s];
                    c.on = std::make_unique<ui::Toggle> (p, id + "on", name); c.on->setComponentID ("praya." + id + "on"); c.on->setTooltip (name + ": playing, or sent out"); addAndMakeVisible (*c.on);
                    c.level = std::make_unique<ui::Knob> (p, id + "lvl", "Level", familyColour (orch::sections[s].family)); c.level->setComponentID ("praya." + id + "lvl"); c.level->slider.setTooltip (name + ": louder or softer than its place in the orchestra"); addAndMakeVisible (*c.level);
                    c.octave = std::make_unique<ui::Choice> (p, id + "oct"); c.octave->setComponentID ("praya." + id + "oct"); c.octave->setTooltip (name + ": where it plays what is written"); addAndMakeVisible (*c.octave);
                }
                const auto how = col::text, rest = col::text;
                auto& play = section ("Play"); knob (play, "dyn", "Dynamics", "How loud, and how the sound opens: by touch until this, the wheel (CC 1) or a breath controller (CC 2) is moved", how); knob (play, "expr", "Expression", "The level alone, for a phrase (CC 11)", how); knob (play, "vib", "Vibrato", "How wide, next to how each is usually played (CC 21)", how); choice (play, "dynFrom", "What sets the dynamics");
                auto& people = section ("Players"); knob (people, "loose", "Loose", "How far apart they come in", rest); knob (people, "phrase", "Phrase", "How much a note swells as it begins, and eases", rest); knob (people, "attack", "Attack", "How fast a note speaks", rest); knob (people, "tight", "Tight", "How much of a short note's beginning is passed over, to be on time", rest); knob (people, "swell", "Swell", "How long a Swell takes from soft to loud", rest); knob (people, "human", "Human", "How much a note varies from the last", rest);
                auto& seats = section ("Seats"); knob (seats, "width", "Width", "How wide they sit", rest); knob (seats, "depth", "Depth", "How much further off the winds and the brass are", rest); knob (seats, "tone", "Tone", "Darker, or brighter, all of them", rest);
                auto& room = section ("Room"); knob (room, "close", "Near", "The pair a metre away", rest); knob (room, "tree", "Tree", "The pair over the conductor", rest); knob (room, "wide", "Wide", "The pair far to each side", rest); knob (room, "far", "Far", "The pair at the back of the room", rest); toggle (room, "reverb", "Reverb", "Off: the orchestra alone, for a room of your own"); choice (room, "room", "Where it is played");
                auto& keys = section ("Keys"); knob (keys, "tune", "Tuning", "What A is, in hertz", rest); knob (keys, "transp", "Transpose", "In semitones", rest); knob (keys, "velCurve", "Touch", "Under 1 a light touch is loud, over 1 a heavy one is soft", rest); knob (keys, "bendRange", "Bend", "How far the pitch wheel goes", rest); toggle (keys, "keys", "Switches", "Ten keys from C0 up choose the way of playing");
                refresh(); startTimerHz (15);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (col::bg); g.setColour (col::textDim); g.setFont (font (12.0f)); g.drawText (line, words, juce::Justification::centredRight, true);
                for (auto& c : columns) { g.setColour (col::panel); g.fillRoundedRectangle (c.area.toFloat(), 4.0f); g.setColour (col::line); g.drawRoundedRectangle (c.area.toFloat().reduced (0.5f), 4.0f, 1.0f); }
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 10); auto top = r.removeFromTop (28);
                for (auto* b : sizes) { b->setBounds (top.removeFromLeft (82)); top.removeFromLeft (4); } top.removeFromLeft (10); deal.setBounds (top.removeFromLeft (210).reduced (0, 2)); top.removeFromLeft (12); words = top; r.removeFromTop (8);
                stage.setBounds (r.removeFromTop (236)); r.removeFromTop (6); keyboard.setBounds (r.removeFromTop (38)); r.removeFromTop (8);
                auto row = r.removeFromTop (40); const int gap = 4, n = arts.size(); float at = (float) row.getX(); const float w = ((float) row.getWidth() - (float) (gap * (n - 1))) / (float) n; for (auto* b : arts) { b->setBounds (juce::Rectangle<float> (at, (float) row.getY(), w, (float) row.getHeight()).toNearestInt()); at += w + (float) gap; } r.removeFromTop (8);
                auto mix = r.removeFromTop (130); r.removeFromTop (8); float x = (float) mix.getX(); const float cw = ((float) mix.getWidth() - 6.0f * (orch::numSections - 1)) / (float) orch::numSections;
                for (auto& c : columns) { c.area = juce::Rectangle<float> (x, (float) mix.getY(), cw, (float) mix.getHeight()).toNearestInt(); x += cw + 6.0f; auto a = c.area.reduced (4, 4); c.on->setBounds (a.removeFromTop (21)); c.octave->setBounds (a.removeFromBottom (21)); c.level->setBounds (a.withSizeKeepingCentre (62, std::min (76, a.getHeight()))); }
                share (r, { 0, 1, 2, 3, 4 }, { 3.0f, 5.6f, 2.9f, 3.9f, 3.9f });
            }

        private:
            struct Column { std::unique_ptr<ui::Toggle> on; std::unique_ptr<ui::Knob> level; std::unique_ptr<ui::Choice> octave; juce::Rectangle<int> area; };
            Praya& praya; Stage stage; Keys keyboard; juce::OwnedArray<played::Pick> sizes, arts; ui::Choice deal { praya, "deal" }; std::array<Column, orch::numSections> columns; juce::Rectangle<int> words; juce::String line; int switches = -1;

            void refresh()
            {
                const int size = juce::roundToInt (praya.raw ("size")), way = praya.wayNow(), on = praya.raw ("keys") > 0.5f ? 1 : 0; const auto [full, all] = praya.full();
                for (int i = 0; i < sizes.size(); ++i) sizes[i]->setToggleState (i == size, juce::dontSendNotification);
                for (int i = 0; i < arts.size(); ++i) arts[i]->setToggleState (i == way, juce::dontSendNotification);
                if (on != switches) { switches = on; for (int i = 0; i < arts.size(); ++i) arts[i]->say (on ? nameOf (Praya::firstSwitch + i) : juce::String ("-")); }
                const auto now = full == 0 ? juce::String ("Plays the small sets that come with the app. Chelys, Donax and Charonia fetch the full recordings") : juce::String (full) + " of its " + juce::String (all) + " sections play the full recordings that Chelys, Donax and Charonia fetched";
                if (now != line) { line = now; repaint(); }
            }
            void timerCallback() override { refresh(); }
        };
    }

    std::unique_ptr<juce::Component> Praya::createPanel() { return std::make_unique<Panel> (*this); }
}

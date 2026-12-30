#include "Nomos.h"
#include "FxUI.h"
#include "Miniature.h"

/*  Nomos' window: one screen, no pages. At the top the wave with its playhead and the notes it makes, and the card of
    the tongue that speaks. Under them the line itself, the whole chapter, as it will be played. Then the four
    sequencers, the controls by section, each with its padlock, and the sixteen memory keys.

    Every picture is worked out from the same Score the audio thread plays (it is a function of the bar), so what is
    drawn is what sounds. */

namespace tonkori::fx
{
    namespace
    {
        namespace no = nomos;
        namespace col = tonkori::ui::colours;
        using ui::font; using ui::mono;

        juce::Colour waveInk()   { return col::text; }
        juce::Colour tongueInk() { return ui::col::inkOn (miniui::roleColour (0), col::panel); }
        juce::Colour otherInk()  { return ui::col::inkOn (miniui::roleColour (2), col::panel); }

        juce::RangedAudioParameter* param (Nomos& n, int setting) { return dynamic_cast<juce::RangedAudioParameter*> (n.apvts.getParameter (Nomos::ids()[(size_t) setting])); }
        float plain (Nomos& n, int setting) { auto* p = param (n, setting); return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f; }
        void set (Nomos& n, int setting, float v) { if (auto* p = param (n, setting)) { const float to = p->convertTo0to1 (v); if (to != p->getValue()) p->setValueNotifyingHost (to); } }
        void setOnce (Nomos& n, int setting, float v) { if (auto* p = param (n, setting)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); } }

        //==============================================================================
        /** A padlock: the section it stands on keeps its settings while presets and memory keys change the rest. */
        class Lock : public juce::Button
        {
        public:
            Lock (Nomos& n, no::Section s) : juce::Button (juce::String ("Lock ") + no::sectionNames[s]), nomos (n), section (s)
            {
                setClickingTogglesState (true);
                setToggleState (n.locked (s), juce::dontSendNotification);
                setTooltip (juce::String ("Lock ") + no::sectionNames[s] + ": keeps this section as it is while presets, memory keys, Dice and Mutate change the rest");
                onClick = [this] { nomos.setLocked (section, getToggleState()); };
            }
            void refresh() { if (getToggleState() != nomos.locked (section)) setToggleState (nomos.locked (section), juce::dontSendNotification); }
            void paintButton (juce::Graphics& g, bool over, bool) override
            {
                const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (11.0f, 13.0f);
                const bool shut = getToggleState();
                g.setColour (shut ? col::warn : over ? col::text : col::textFaint);
                auto body = r.withTrimmedTop (5.5f);
                juce::Path shackle;
                shackle.startNewSubPath (body.getX() + 2.2f, body.getY() + 0.5f);
                shackle.lineTo (body.getX() + 2.2f, r.getY() + 3.6f);
                shackle.addArc (body.getX() + 2.2f, r.getY() + 0.6f, body.getWidth() - 4.4f, 6.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
                shackle.lineTo (body.getRight() - 2.2f, shut ? body.getY() + 0.5f : body.getY() - 1.6f);
                g.strokePath (shackle, juce::PathStrokeType (1.3f));
                if (shut) g.fillRoundedRectangle (body, 1.5f); else g.drawRoundedRectangle (body.reduced (0.6f), 1.5f, 1.2f);
            }
        private:
            Nomos& nomos; no::Section section;
        };

        //==============================================================================
        /** The wave: every frame of its table faintly, the one read now in full; the playhead; a note where each step falls. */
        class Stage : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Stage (Nomos& n) : nomos (n) { setInterceptsMouseClicks (true, false); setTooltip ("Drag across or up to nudge the wave; double-click to put it back"); setRepaintsOnMouseActivity (false); }

            void show (const no::Settings& s, const no::Score& score, Nomos::Shown now)
            {
                settings = s; shown = now;
                notes.clearQuick();
                const double cycle = s.cycleLength(), at = std::floor (now.ppq / cycle + 1.0e-9) * cycle;
                for (int i = score.from (at - cycle); i < score.count && score.events[(size_t) i].on < at + cycle; ++i)
                {
                    const auto& e = score.events[(size_t) i];
                    if (e.voice != 0) continue;
                    const double age = now.running ? now.ppq - e.on : -1.0;
                    if (now.running && age > cycle * 0.92) continue;
                    if (! now.running && (e.on < at || e.on >= at + cycle)) continue;
                    notes.add ({ (float) no::wrap01 (e.on / cycle), (int) e.pitch - 12 * s.whole (no::kOctave), e.spoken, age >= 0.0 ? (float) juce::jlimit (0.0, 1.0, 1.0 - age / 0.6) : 0.0f, age >= 0.0 });
                }
                repaint();
            }

            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat();
                g.setColour (col::lane); g.fillRoundedRectangle (all, 6.0f);
                g.setColour (col::line); g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);
                const auto r = plot();
                const int lo = settings.low(), hi = juce::jmax (lo + 1, settings.high());
                auto yOf = [&] (double pitch) { return (float) (r.getBottom() - (pitch - lo) / (hi - lo) * r.getHeight()); };

                // the notes there are: each root a line, named
                const auto h = settings.harmony();
                g.setFont (mono (10.0f));
                for (int p = lo; p <= hi; ++p)
                {
                    if (! no::has (h.up | h.down, p)) continue;
                    const bool root = ((p - h.root) % 12 + 12) % 12 == 0;
                    g.setColour (root ? col::lineStrong : col::line.withAlpha (0.7f));
                    g.fillRect (r.getX(), yOf (p) - 0.5f, r.getWidth(), 1.0f);
                    if (root || p == lo || p == hi)
                    {
                        g.setColour (root ? col::textDim : col::textFaint);
                        if (root || std::abs (yOf (p) - yOf (rootNear (h.root, p))) > 11.0f)
                            g.drawText (juce::MidiMessage::getMidiNoteName (p, true, true, 4), juce::Rectangle<float> (all.getX() + 6.0f, yOf (p) - 7.0f, 32.0f, 14.0f), juce::Justification::centredRight);
                    }
                }
                // quarters of the cycle
                for (int q = 1; q < 4; ++q) { g.setColour (col::line); g.fillRect (r.getX() + r.getWidth() * (float) q / 4.0f - 0.5f, r.getY(), 1.0f, r.getHeight()); }

                g.saveState(); g.reduceClipRegion (r.expanded (2.0f).toNearestInt());
                const double frame = settings.frameAt (shown.ppq);
                constexpr int layers = 23;
                for (int k = 0; k < layers; ++k)
                {
                    const double f = (double) k / (layers - 1), near = std::exp (-18.0 * (f - frame) * (f - frame));
                    g.setColour (waveInk().withAlpha ((float) (0.05 + 0.16 * near)));
                    g.strokePath (curve (f, 180), juce::PathStrokeType (0.8f));
                }
                auto line = curve (frame, 420);
                auto under = line; under.lineTo (r.getRight(), r.getBottom()); under.lineTo (r.getX(), r.getBottom()); under.closeSubPath();
                g.setGradientFill (juce::ColourGradient (waveInk().withAlpha (0.10f), 0.0f, r.getY(), waveInk().withAlpha (0.0f), 0.0f, r.getBottom(), false));
                g.fillPath (under);
                g.setColour (waveInk()); g.strokePath (line, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
                g.restoreState();

                for (auto& n : notes)
                {
                    const float x = r.getX() + n.x * r.getWidth(), y = juce::jlimit (r.getY(), r.getBottom(), yOf (n.pitch)), size = 5.0f + 7.0f * n.glow;
                    g.setColour ((n.spoken ? tongueInk() : waveInk()).withAlpha (n.played || ! shown.running ? 1.0f : 0.3f));
                    if (n.glow > 0.0f) { g.setColour ((n.spoken ? tongueInk() : waveInk()).withAlpha (0.25f * n.glow)); g.fillEllipse (juce::Rectangle<float> (size * 2.2f, size * 2.2f).withCentre ({ x, y })); g.setColour (n.spoken ? tongueInk() : waveInk()); }
                    g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ x, y }));
                    g.setColour (col::lane); g.drawEllipse (juce::Rectangle<float> (size, size).withCentre ({ x, y }), 1.0f);
                }
                if (shown.running)
                {
                    const float x = r.getX() + (float) no::wrap01 (shown.ppq / settings.cycleLength()) * r.getWidth();
                    g.setColour (col::playhead); g.fillRect (x - 0.6f, r.getY() - 3.0f, 1.2f, r.getHeight() + 6.0f);
                }
            }

            void mouseDown (const juce::MouseEvent&) override { x0 = plain (nomos, no::kNudgeX); y0 = plain (nomos, no::kNudgeY); for (int k : { no::kNudgeX, no::kNudgeY }) if (auto* p = param (nomos, k)) p->beginChangeGesture(); }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                const auto r = plot();
                float x = x0 - 100.0f * (float) e.getDistanceFromDragStartX() / r.getWidth(); while (x > 50.0f) x -= 100.0f; while (x < -50.0f) x += 100.0f;
                set (nomos, no::kNudgeX, x); set (nomos, no::kNudgeY, juce::jlimit (-100.0f, 100.0f, y0 - 200.0f * (float) e.getDistanceFromDragStartY() / r.getHeight()));
            }
            void mouseUp (const juce::MouseEvent&) override { for (int k : { no::kNudgeX, no::kNudgeY }) if (auto* p = param (nomos, k)) p->endChangeGesture(); }
            void mouseDoubleClick (const juce::MouseEvent&) override { setOnce (nomos, no::kNudgeX, 0.0f); setOnce (nomos, no::kNudgeY, 0.0f); }

        private:
            struct Dot { float x; int pitch; bool spoken; float glow; bool played; };
            Nomos& nomos; no::Settings settings; Nomos::Shown shown; juce::Array<Dot> notes; float x0 = 0, y0 = 0;

            juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedLeft (46.0f).withTrimmedRight (14.0f).withTrimmedTop (44.0f).withTrimmedBottom (14.0f); }
            static int rootNear (int root, int p) { const int d = ((p - root) % 12 + 12) % 12; return d <= 6 ? p - d : p + 12 - d; }
            juce::Path curve (double frame, int points) const
            {
                const auto r = plot(); juce::Path p;
                for (int i = 0; i <= points; ++i)
                {
                    const double x = (double) i / points, y = juce::jlimit (0.0, 1.0, 0.5 + 0.5 * (settings.wave (frame, juce::jmin (0.999999, x) + settings.get (no::kNudgeX) * 0.01) + settings.get (no::kNudgeY) * 0.01));
                    const juce::Point<float> at (r.getX() + (float) x * r.getWidth(), r.getBottom() - (float) y * r.getHeight());
                    if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
                }
                return p;
            }
        };

        //==============================================================================
        /** The line: the whole chapter as it will be played, bar by bar. */
        class LineView : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            LineView() { setTooltip ("The chapter now playing: the wave's own notes in ink, the tongue's in colour, added voices behind them"); }
            void show (const no::Settings& s, const no::Score& sc, Nomos::Shown now)
            {
                settings = s; shown = now; start = sc.start; end = sc.end; events.clearQuick();
                for (int i = 0; i < sc.count; ++i) events.add (sc.events[(size_t) i]);
                repaint();
            }
            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat();
                g.setColour (col::lane); g.fillRoundedRectangle (all, 6.0f);
                const auto r = all.reduced (10.0f, 6.0f).withTrimmedTop (12.0f);
                int lo = 127, hi = 0; for (auto& e : events) { lo = juce::jmin (lo, (int) e.pitch); hi = juce::jmax (hi, (int) e.pitch); }
                if (lo > hi) { lo = 48; hi = 72; }
                while (hi - lo < 14) { ++hi; if (hi - lo < 14) --lo; }
                const float dy = r.getHeight() / (float) (hi - lo + 1), per = r.getWidth() / (float) juce::jmax (0.001, end - start);
                const int bars = juce::jmax (1, juce::roundToInt ((end - start) / settings.beatsPerBar));
                g.setFont (mono (10.0f));
                for (int b = 0; b < bars; ++b)
                {
                    const float x = r.getX() + (float) (b * settings.beatsPerBar) * per;
                    g.setColour (col::lineStrong); g.fillRect (x, all.getY() + 4.0f, 1.0f, all.getHeight() - 8.0f);
                    g.setColour (col::textFaint); g.drawText (juce::String ((juce::int64) (shown.chapter * bars + b + 1)), juce::Rectangle<float> (x + 4.0f, all.getY() + 3.0f, 40.0f, 12.0f), juce::Justification::centredLeft);
                    if (bars <= 8) for (int q = 1; q < (int) settings.beatsPerBar; ++q) { g.setColour (col::line); g.fillRect (x + (float) q * per, r.getY(), 1.0f, r.getHeight()); }
                }
                for (int pass = 0; pass < 2; ++pass)
                    for (auto& e : events)
                    {
                        if ((e.voice == 0) != (pass == 1)) continue;
                        const float x = r.getX() + (float) (e.on - start) * per, w = juce::jmax (2.0f, (float) (juce::jmin (e.off, end) - e.on) * per - 1.0f), h = juce::jlimit (2.0f, 7.0f, dy);
                        const float y = r.getBottom() - ((float) (e.pitch - lo) + 0.5f) * dy - h * 0.5f;
                        const bool now = shown.running && shown.ppq >= e.on && shown.ppq < e.off;
                        g.setColour ((e.voice != 0 ? otherInk() : e.spoken ? tongueInk() : waveInk()).withAlpha (now ? 1.0f : (0.45f + 0.5f * (float) e.velocity) * (e.voice != 0 ? 0.75f : 1.0f)));
                        g.fillRoundedRectangle (x, y, w, h, 1.5f);
                        if (now) { g.setColour (col::text); g.drawRoundedRectangle (x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, 2.0f, 1.0f); }
                    }
                if (shown.running) { g.setColour (col::playhead); g.fillRect (r.getX() + (float) (shown.ppq - start) * per - 0.6f, all.getY() + 2.0f, 1.2f, all.getHeight() - 4.0f); }
                if (events.isEmpty())
                {
                    g.setColour (col::textDim); g.setFont (font (13.0f));
                    g.drawText (settings.whole (no::kInput) == no::inQuantizer && settings.keys == 0 ? "Hold keys: they are the only notes there are" : "Silence: every step of the Gate is off", all.toNearestInt(), juce::Justification::centred);
                }
                g.setColour (col::line); g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);
            }
        private:
            no::Settings settings; Nomos::Shown shown; double start = 0, end = 4; juce::Array<no::Event> events;
        };

        //==============================================================================
        /** A whole number to drag up and down (or click for the next one up, with the right button down). */
        class DragNumber : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            DragNumber (Nomos& n, int k, juce::String after) : nomos (n), setting (k), tail (std::move (after)) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            void paint (juce::Graphics& g) override
            {
                g.setColour (col::panelHi); g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.0f);
                g.setColour (col::text); g.setFont (mono (11.0f));
                g.drawText (juce::String (juce::roundToInt (plain (nomos, setting))) + tail, getLocalBounds(), juce::Justification::centred);
            }
            void mouseDown (const juce::MouseEvent&) override { from = plain (nomos, setting); if (auto* p = param (nomos, setting)) p->beginChangeGesture(); }
            void mouseDrag (const juce::MouseEvent& e) override { set (nomos, setting, from + (float) juce::roundToInt ((float) -e.getDistanceFromDragStartY() / 7.0f)); repaint(); }
            void mouseUp (const juce::MouseEvent&) override { if (auto* p = param (nomos, setting)) p->endChangeGesture(); }
            void mouseDoubleClick (const juce::MouseEvent&) override { if (auto* p = param (nomos, setting)) setOnce (nomos, setting, p->convertFrom0to1 (p->getDefaultValue())); repaint(); }
            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { setOnce (nomos, setting, plain (nomos, setting) + (w.deltaY > 0 ? 1.0f : -1.0f)); repaint(); }
        private:
            Nomos& nomos; int setting; juce::String tail; float from = 0;
        };

        //==============================================================================
        /** One of the four sequencers: switches (Gate, Tie) or heights (Frame, Mod). */
        class Lane : public juce::Component
        {
        public:
            Lane (Nomos& n, no::Section s) : nomos (n), section (s), lock (n, s), rate (n, s == no::sGate ? "gateRate" : s == no::sTie ? "tieRate" : s == no::sFrame ? "frameRate" : "modRate"),
                  steps (n, s == no::sGate ? no::kGateSteps : s == no::sTie ? no::kTieSteps : s == no::sFrame ? no::kFrameSteps : no::kModSteps, " steps"), grid (*this)
            {
                clear.setButtonText ("Clear"); clear.setTooltip ("Empties this sequencer; again, brings back what it held");
                clear.setColour (juce::TextButton::buttonColourId, col::panelHi); clear.setColour (juce::TextButton::textColourOffId, col::textDim);
                clear.onClick = [this] { nomos.clearLane (section); repaint(); };
                rate.setTooltip ("How long each step lasts"); steps.setTooltip ("How many steps before it starts again: drag up or down");
                for (auto* c : std::initializer_list<juce::Component*> { &lock, &rate, &steps, &clear, &grid }) addAndMakeVisible (c);
                if (s == no::sFrame) { smooth = std::make_unique<ui::Toggle> (n, "frameSmooth", "Smooth"); smooth->setTooltip ("Glides from each step's frame to the next"); addAndMakeVisible (*smooth); }
                if (s == no::sMod) { to = std::make_unique<ui::Choice> (n, "modTo"); to->setTooltip ("What the heights are: how hard, how likely or how long each note is"); addAndMakeVisible (*to); }
                setComponentID (juce::String ("nomos.lane.") + no::sectionNames[s]);
            }
            void refresh (double ppq, bool running)
            {
                lock.refresh();
                const int now = running ? no::Settings::turn (no::Settings::stepAt (ppq, no::Settings::rate (juce::roundToInt (plain (nomos, rateSetting())))), count()) : -1;
                std::array<float, 17> v {}; for (int i = 0; i < 16; ++i) v[(size_t) i] = value (i); v[16] = (float) count();
                if (now != at || v != was) { at = now; was = v; grid.repaint(); steps.repaint(); }
            }
            void paint (juce::Graphics& g) override
            {
                const auto r = getLocalBounds().toFloat().reduced (0.5f);
                g.setColour (col::panel); g.fillRoundedRectangle (r, 6.0f); g.setColour (col::line); g.drawRoundedRectangle (r, 6.0f, 1.0f);
                g.setColour (col::textDim); g.setFont (font (11.0f, true));
                g.drawText (juce::String (no::sectionNames[section]).toUpperCase(), 10, 6, 60, 16, juce::Justification::centredLeft);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (8, 6); auto top = r.removeFromTop (20);
                lock.setBounds (top.removeFromRight (18)); top.removeFromRight (2);
                clear.setBounds (top.removeFromRight (46)); top.removeFromRight (4);
                rate.setBounds (top.removeFromRight (66)); top.removeFromRight (4);
                steps.setBounds (top.removeFromRight (56)); top.removeFromRight (4);
                r.removeFromTop (6);
                if (smooth != nullptr) smooth->setBounds (r.removeFromLeft (0));
                if (smooth != nullptr || to != nullptr) { auto foot = r.removeFromBottom (20); r.removeFromBottom (4); if (smooth != nullptr) smooth->setBounds (foot.removeFromLeft (64)); if (to != nullptr) to->setBounds (foot.removeFromLeft (110)); }
                grid.setBounds (r);
            }

            /** For the tests and the robot: one step, as a click or a drag to a height sets it. */
            void setStep (int i, float v) { setValue (i, v, true); }
            juce::Component& stepsArea() { return grid; }

        private:
            struct Grid : public juce::Component
            {
                explicit Grid (Lane& l) : lane (l) {}
                void paint (juce::Graphics& g) override
                {
                    const int n = lane.count(); const bool bars = lane.heights();
                    for (int i = 0; i < 16; ++i)
                    {
                        auto c = cell (i); const float v = lane.value (i); const bool in = i < n;
                        g.setColour (col::lane); g.fillRoundedRectangle (c, 2.0f);
                        if (i % 4 == 0 && in) { g.setColour (col::lineStrong); g.fillRect (c.getX(), c.getBottom() + 2.0f, c.getWidth(), 1.0f); }
                        const auto ink = lane.section == no::sGate ? waveInk() : lane.section == no::sTie ? otherInk() : lane.section == no::sFrame ? tongueInk() : col::play;
                        if (bars) { const float h = juce::jmax (v > 0.0f ? 1.5f : 0.0f, v * 0.01f * c.getHeight()); g.setColour (ink.withAlpha (in ? 0.85f : 0.22f)); g.fillRoundedRectangle (c.withTop (c.getBottom() - h), 2.0f); }
                        else if (v > 0.5f) { g.setColour (ink.withAlpha (in ? 0.9f : 0.22f)); g.fillRoundedRectangle (c.reduced (1.0f), 2.0f); }
                        g.setColour (i == lane.at ? col::playhead : in ? col::lineStrong : col::line); g.drawRoundedRectangle (c.reduced (0.5f), 2.0f, i == lane.at ? 1.6f : 1.0f);
                    }
                }
                juce::Rectangle<float> cell (int i) const { const float w = (float) getWidth() / 16.0f; return { (float) i * w + 1.0f, 0.0f, w - 2.0f, (float) getHeight() - 4.0f }; }
                int stepAt (juce::Point<float> p) const { return juce::jlimit (0, 15, (int) (p.x / ((float) getWidth() / 16.0f))); }
                float heightAt (juce::Point<float> p) const { return juce::jlimit (0.0f, 100.0f, 100.0f * (1.0f - p.y / ((float) getHeight() - 4.0f))); }
                void mouseDown (const juce::MouseEvent& e) override { const int i = stepAt (e.position); drawing = lane.heights() ? 1.0f : (lane.value (i) > 0.5f ? 0.0f : 1.0f); touch (e); }
                void mouseDrag (const juce::MouseEvent& e) override { touch (e); }
                void mouseUp (const juce::MouseEvent&) override { lane.finish(); }
                void touch (const juce::MouseEvent& e) { const int i = stepAt (e.position); lane.setValue (i, lane.heights() ? (e.mods.isPopupMenu() ? 0.0f : heightAt (e.position)) : drawing, false); }
                Lane& lane; float drawing = 1.0f;
            };
            friend struct Grid;

            Nomos& nomos; no::Section section; Lock lock; ui::Choice rate; DragNumber steps; juce::TextButton clear; Grid grid;
            std::unique_ptr<ui::Toggle> smooth; std::unique_ptr<ui::Choice> to; int at = -1; std::array<float, 17> was {}; juce::Array<int> open;

            bool heights() const { return section == no::sFrame || section == no::sMod; }
            int rateSetting() const { return section == no::sGate ? no::kGateRate : section == no::sTie ? no::kTieRate : section == no::sFrame ? no::kFrameRate : no::kModRate; }
            int count() const { return juce::jlimit (2, 16, juce::roundToInt (plain (nomos, section == no::sGate ? no::kGateSteps : section == no::sTie ? no::kTieSteps : section == no::sFrame ? no::kFrameSteps : no::kModSteps))); }
            int maskSetting() const { return section == no::sGate ? no::kGate : no::kTie; }
            float value (int i) const { return heights() ? plain (nomos, (section == no::sFrame ? no::kF1 : no::kM1) + i) : (((unsigned) juce::roundToInt (plain (nomos, maskSetting())) >> i) & 1u) != 0 ? 1.0f : 0.0f; }
            void setValue (int i, float v, bool whole)
            {
                const int k = heights() ? (section == no::sFrame ? no::kF1 : no::kM1) + i : maskSetting();
                if (! open.contains (k)) { if (auto* p = param (nomos, k)) p->beginChangeGesture(); open.add (k); }
                if (heights()) set (nomos, k, v);
                else { const auto m = (unsigned) juce::roundToInt (plain (nomos, k)); set (nomos, k, (float) (v > 0.5f ? m | (1u << i) : m & ~(1u << i))); }
                grid.repaint();
                if (whole) finish();
            }
            void finish() { for (int k : open) if (auto* p = param (nomos, k)) p->endChangeGesture(); open.clearQuick(); }
        };

        //==============================================================================
        /** The tongues to choose from, by family, with a search that also knows whose language each was. */
        class TongueList : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
        {
        public:
            TongueList (Nomos& n, bool b) : nomos (n), second (b)
            {
                setComponentID ("nomos.tongues");
                search.setTextToShowWhenEmpty ("Search " + juce::String (no::numTongues) + " tongues: a place, a musician, a word", juce::Colours::grey);
                search.addListener (this); addAndMakeVisible (search);
                list.setModel (this); list.setRowHeight (24); addAndMakeVisible (list);
                about.setJustificationType (juce::Justification::topLeft); about.setMinimumHorizontalScale (1.0f); addAndMakeVisible (about);
                filter(); setSize (520, 520);
            }
            void resized() override { auto r = getLocalBounds().reduced (8); search.setBounds (r.removeFromTop (26)); r.removeFromTop (6); about.setBounds (r.removeFromBottom (40)); r.removeFromBottom (6); list.setBounds (r); }
            void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }
            void setQuery (const juce::String& q) { search.setText (q, juce::dontSendNotification); filter(); }
            /** The tongues found, by their place in the list. */
            std::vector<int> found() const { std::vector<int> v; for (int r : rows) if (r >= 0) v.push_back (r); return v; }
            void choose (int tongue) { for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i] == tongue) list.selectRow (i); }
        private:
            Nomos& nomos; bool second; juce::TextEditor search; juce::ListBox list; juce::Label about; std::vector<int> rows;       // a tongue, or -1 - family for a heading
            /** Small letters without their accents, so that Bartok finds Bartók and Pärt finds Part. */
            static juce::String plain (const juce::String& t) { return t.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("\u00e0\u00e1\u00e2\u00e4\u00e3\u00e7\u00e8\u00e9\u00ea\u00eb\u00ed\u00ef\u00f1\u00f3\u00f4\u00f6\u014d\u00fa\u00fb\u00fc\u016b"), "aaaaaceeeeiinoooouuuu"); }
            void filter()
            {
                rows.clear(); juce::StringArray words; words.addTokens (plain (search.getText()), " ", "\""); words.removeEmptyStrings();
                for (int f = 0; f < no::numFamilies; ++f)
                {
                    const auto start = rows.size();
                    for (int i = 0; i < no::numTongues; ++i)
                    {
                        const auto& t = no::tongues[i]; if (t.family != f) continue;
                        const auto hay = plain (juce::String::fromUTF8 (t.name) + " " + no::families[f] + " " + juce::String::fromUTF8 (t.blurb) + " " + juce::String::fromUTF8 (t.heard));
                        bool ok = true; for (auto& w : words) ok = ok && hay.contains (w);
                        if (ok) rows.push_back (i);
                    }
                    if (rows.size() > start) rows.insert (rows.begin() + (std::ptrdiff_t) start, -1 - f);
                }
                list.updateContent(); list.repaint();
            }
            void textEditorTextChanged (juce::TextEditor&) override { filter(); }
            void textEditorReturnKeyPressed (juce::TextEditor&) override { if (list.getSelectedRow() < 0) for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i] >= 0) { list.selectRow (i); break; } close(); }
            void textEditorEscapeKeyPressed (juce::TextEditor&) override { close(); }
            int getNumRows() override { return (int) rows.size(); }
            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
                const int t = rows[(size_t) row];
                if (t < 0) { g.setColour (col::textFaint); g.setFont (font (11.0f, true)); g.drawText (juce::String (no::families[-1 - t]).toUpperCase(), 6, 4, w - 12, h - 4, juce::Justification::centredLeft, true); return; }
                if (selected) g.fillAll (col::accent.withAlpha (0.22f));
                g.setColour (col::text); g.setFont (font (13.0f, true)); g.drawText (juce::String::fromUTF8 (no::tongues[t].name), 14, 0, 148, h, juce::Justification::centredLeft, true);
                g.setColour (col::textDim); g.setFont (font (11.5f)); g.drawText (juce::String::fromUTF8 (no::tongues[t].blurb), 164, 0, w - 170, h, juce::Justification::centredLeft, true);
            }
            void selectedRowsChanged (int row) override
            {
                if (! juce::isPositiveAndBelow (row, (int) rows.size()) || rows[(size_t) row] < 0) return;
                const int t = rows[(size_t) row]; setOnce (nomos, second ? no::kTongueB : no::kTongue, (float) t);
                about.setText (juce::String::fromUTF8 (no::tongues[t].blurb), juce::dontSendNotification);
            }
            void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { close(); }
            void close() { if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss(); }
        };

        //==============================================================================
        /** The tongue that speaks: its name, what it does, and its fingerprint (how often it goes each interval, down and up). */
        class Card : public juce::Component
        {
        public:
            explicit Card (Nomos& n) : nomos (n), lock (n, no::sTongue), blend (n, "blend")
            {
                for (auto* b : { &a, &b2 }) { b->setColour (juce::TextButton::buttonColourId, col::panelHi); addAndMakeVisible (b); }
                a.setComponentID ("nomos.tongue"); b2.setComponentID ("nomos.tongueB");
                a.setTooltip ("Choose the tongue"); b2.setTooltip ("Choose a second tongue to mix with the first");
                a.onClick = [this] { open (false); }; b2.onClick = [this] { open (true); };
                prev.onClick = [this] { step (-1); }; next.onClick = [this] { step (1); };
                prev.setTooltip ("The tongue before"); next.setTooltip ("The next tongue");
                for (auto* c : std::initializer_list<juce::Component*> { &prev, &next, &lock, &blend }) addAndMakeVisible (c);
                blend.setTooltip ("How much of the second tongue is in the first");
            }
            void refresh (const no::Settings& s)
            {
                lock.refresh();
                const int ia = s.whole (no::kTongue), ib = s.whole (no::kTongueB); const float m = (float) s.get (no::kBlend);
                if (ia == wasA && ib == wasB && m == wasM) return;
                wasA = ia; wasB = ib; wasM = m;
                a.setButtonText (juce::String::fromUTF8 (s.tongue (false).name)); b2.setButtonText (juce::String::fromUTF8 (s.tongue (true).name));
                // the fingerprint: the interval after any other, the two mixed as they will be spoken
                for (int i = 0; i < 25; ++i) bars[(size_t) i] = 0.0f;
                for (int side = 0; side < 2; ++side)
                {
                    const auto& t = s.tongue (side == 1); const float w = side == 0 ? 1.0f - m * 0.01f : m * 0.01f;
                    for (auto& row : t.ivl) { float sum = 0.0f; for (auto x : row) sum += (float) x; for (int i = 0; i < 25; ++i) bars[(size_t) i] += w * (float) row[i] / juce::jmax (1.0f, sum) / 7.0f; }
                }
                repaint();
            }
            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat();
                g.setColour (col::panel); g.fillRoundedRectangle (all, 6.0f); g.setColour (col::line); g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);
                g.setColour (col::textDim); g.setFont (font (11.0f, true)); g.drawText ("TONGUE", 12, 8, 80, 14, juce::Justification::centredLeft);
                if (wasA < 0) return;
                const auto& t = no::tongues[(size_t) wasA];
                auto r = getLocalBounds().reduced (12, 0);
                juce::AttributedString s; s.setJustification (juce::Justification::topLeft); s.setLineSpacing (2.0f); s.append (juce::String::fromUTF8 (t.blurb), font (13.0f), col::text);
                s.draw (g, r.withY (62).withHeight (54).toFloat());
                auto facts = juce::String (no::families[t.family]) + (t.measured ? ", measured. " : ". ") + "Phrases of " + tonkori::numbers::upTo (t.phrase[1], 1) + " beats, " + tonkori::numbers::upTo (t.rest[1], 1) + " to breathe";
                g.setColour (col::textDim); g.setFont (font (11.5f)); g.drawFittedText (facts, r.withY (116).withHeight (16), juce::Justification::centredLeft, 1);
                // the fingerprint
                auto f = r.withY (138).withHeight (62).toFloat(); float top = 0.0f; for (float b : bars) top = juce::jmax (top, b);
                const float w = f.getWidth() / 25.0f;
                for (int i = 0; i < 25; ++i)
                {
                    const float h = top > 0.0f ? std::sqrt (bars[(size_t) i] / top) * (f.getHeight() - 14.0f) : 0.0f;
                    g.setColour (i == 12 ? col::textFaint : tongueInk().withAlpha (0.9f)); g.fillRoundedRectangle (f.getX() + (float) i * w + 1.5f, f.getBottom() - 13.0f - h, w - 3.0f, juce::jmax (1.0f, h), 1.0f);
                }
                g.setColour (col::textFaint); g.setFont (mono (10.0f));
                for (int i : { 0, 5, 8, 12, 16, 19, 24 }) g.drawText (i == 12 ? juce::String ("0") : (i > 12 ? "+" : "-") + juce::String (std::abs (i - 12)), juce::Rectangle<float> (f.getX() + (float) i * w - 10.0f, f.getBottom() - 12.0f, w + 20.0f, 12.0f), juce::Justification::centred);
                g.setColour (col::textDim); g.setFont (font (11.5f)); g.drawText ("Mixed with", r.withY (208).withHeight (22).withWidth (66), juce::Justification::centredLeft);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 0);
                lock.setBounds (r.getRight() - 14, 6, 18, 18);
                auto top = r.withY (28).withHeight (28); prev.setBounds (top.removeFromLeft (26)); top.removeFromLeft (4); next.setBounds (top.removeFromRight (26)); top.removeFromRight (4); a.setBounds (top);
                auto low = r.withY (208).withHeight (22); low.removeFromLeft (70); b2.setBounds (low.removeFromLeft (128)); low.removeFromLeft (8); blend.setBounds (low);
            }
        private:
            /** Blend, as a line to drag. */
            struct Slide : public juce::Component, public juce::SettableTooltipClient
            {
                Slide (Nomos& n, const char* id) { s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20); s.setColour (juce::Slider::textBoxTextColourId, col::text); at = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (n.apvts, id, s); s.setDoubleClickReturnValue (true, 0.0); addAndMakeVisible (s);
                    watch = std::make_unique<ui::ParamWatch> (n.apvts.getParameter (id), [this, &n, id] (float v) { ui::showOnSlider (s, n.apvts.getParameter (id), v); }); }
                void resized() override { s.setBounds (getLocalBounds()); }
                tonkori::ui::FineSlider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> at; std::unique_ptr<ui::ParamWatch> watch;
            };
            Nomos& nomos; juce::TextButton a, b2, prev { "<" }, next { ">" }; Lock lock; Slide blend; int wasA = -1, wasB = -1; float wasM = -1.0f; std::array<float, 25> bars {};
            void step (int by)
            {
                // in the order they are listed: by family
                std::vector<int> order; for (int f = 0; f < no::numFamilies; ++f) for (int i = 0; i < no::numTongues; ++i) if (no::tongues[i].family == f) order.push_back (i);
                int at = 0; for (int i = 0; i < (int) order.size(); ++i) if (order[(size_t) i] == wasA) at = i;
                setOnce (nomos, no::kTongue, (float) order[(size_t) (((at + by) % (int) order.size() + (int) order.size()) % (int) order.size())]);
            }
            void open (bool second)
            {
                auto list = std::make_unique<TongueList> (nomos, second); list->choose (second ? wasB : wasA);
                juce::CallOutBox::launchAsynchronously (std::move (list), (second ? b2 : a).getScreenBounds(), nullptr);
            }
        };

        //==============================================================================
        /** The sixteen memory keys: empty, click to keep this; full, click to go back to it. */
        class Keys : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Keys (Nomos& n) : nomos (n) { setTooltip ("Memory keys: an empty one keeps everything as it is now, a full one brings it back. Right-click to replace, copy or clear. MIDI in on Memory keys: middle C and up"); setComponentID ("nomos.keys"); }
            void refresh() { unsigned now = 0; for (int i = 0; i < Nomos::memories; ++i) if (nomos.memoryUsed (i)) now |= 1u << i; if (now != was || nomos.currentMemory() != at) { was = now; at = nomos.currentMemory(); repaint(); } }
            void paint (juce::Graphics& g) override
            {
                for (int i = 0; i < Nomos::memories; ++i)
                {
                    const auto r = key (i); const bool full = nomos.memoryUsed (i), now = full && i == nomos.currentMemory();
                    g.setColour (full ? (now ? tongueInk() : col::panelHi.interpolatedWith (col::text, 0.16f)) : col::panel); g.fillRoundedRectangle (r, 4.0f);
                    g.setColour (full ? col::lineStrong : col::line); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
                    g.setColour (now ? col::onFill (tongueInk()) : full ? col::text : col::textFaint); g.setFont (mono (12.0f)); g.drawText (juce::String (i + 1), r.toNearestInt(), juce::Justification::centred);
                }
            }
            juce::Rectangle<float> key (int i) const { const float w = (float) getWidth() / (float) Nomos::memories; return { (float) i * w, 0.0f, w - 5.0f, (float) getHeight() }; }
            void mouseUp (const juce::MouseEvent& e) override
            {
                const int i = juce::jlimit (0, Nomos::memories - 1, (int) (e.position.x / ((float) getWidth() / (float) Nomos::memories)));
                if (! getLocalBounds().toFloat().contains (e.position)) return;
                if (e.mods.isPopupMenu()) { menu (i); return; }
                if (nomos.memoryUsed (i)) nomos.recallMemory (i); else nomos.storeMemory (i);
                refresh();
            }
        private:
            Nomos& nomos; unsigned was = 0; int at = -2; static inline int copied = -1;
            void menu (int i)
            {
                juce::PopupMenu m; const bool full = nomos.memoryUsed (i);
                m.addItem (1, full ? "Replace with What Is Playing" : "Keep What Is Playing"); m.addItem (2, "Copy", full); m.addItem (3, "Paste", copied >= 0 && copied != i && nomos.memoryUsed (copied)); m.addSeparator(); m.addItem (4, "Clear", full);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<Keys> (this), i] (int r)
                {
                    if (safe == nullptr) return;
                    if (r == 1) safe->nomos.storeMemory (i); if (r == 2) copied = i; if (r == 3) safe->nomos.copyMemory (copied, i); if (r == 4) safe->nomos.clearMemory (i);
                    safe->repaint();
                });
            }
        };

        //==============================================================================
        class Panel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
        {
        public:
            explicit Panel (Nomos& n) : nomos (n), score (std::make_unique<no::Score>()), stage (n), card (n), keys (n), waveLock (n, no::sWave), playLock (n, no::sPlay), quantLock (n, no::sQuantizer),
                                        playBox ("Play"), quantBox ("Quantizer"), waveBox ("Wave"), speechBox ("Speech")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &stage, &card, &line, &playBox, &quantBox, &waveBox, &speechBox, &keys }) addAndMakeVisible (c);
                for (auto s : { no::sGate, no::sTie, no::sFrame, no::sMod }) addAndMakeVisible (lanes.add (new Lane (n, s)));
                for (auto* c : { &waveLock, &playLock, &quantLock }) addAndMakeVisible (c);

                waveName.setComponentID ("nomos.wave"); waveName.setTooltip ("Choose the wave"); waveName.onClick = [this] { waveMenu(); };
                wavePrev.onClick = [this] { stepWave (-1); }; waveNext.onClick = [this] { stepWave (1); }; wavePrev.setTooltip ("The wave before"); waveNext.setTooltip ("The next wave");
                import.setButtonText ("Import..."); import.setTooltip ("A wavetable of your own: a WAV of 2,048-sample cycles (or drop one here)"); import.setComponentID ("nomos.import"); import.onClick = [this] { chooseFile(); };
                dice.setButtonText ("Dice"); dice.setTooltip ("Everything new but your key and register, in every section not locked"); dice.setComponentID ("nomos.dice"); dice.onClick = [this] { nomos.dice (false); };
                mutate.setButtonText ("Mutate"); mutate.setTooltip ("A few small changes, in every section not locked"); mutate.setComponentID ("nomos.mutate"); mutate.onClick = [this] { nomos.dice (true); };
                write.setButtonText ("Write to Track"); write.setTooltip ("Writes this chapter as a MIDI clip on a new track under this one, to keep and edit"); write.setComponentID ("nomos.write"); write.onClick = [this] { said = nomos.writeLine(); saidAt = juce::Time::getMillisecondCounter(); };
                for (auto* b : { &waveName, &wavePrev, &waveNext, &import, &dice, &mutate, &write }) { b->setColour (juce::TextButton::buttonColourId, col::panelHi); addAndMakeVisible (b); }

                auto knob = [&] (std::vector<juce::Component*>& to, const char* id, const char* label, const juce::String& tip, juce::Colour c = {}) { auto* k = knobs.add (new ui::Knob (n, id, label, c)); k->slider.setTooltip (tip); k->setComponentID (juce::String ("nomos.") + id); addAndMakeVisible (k); to.push_back (k); return k; };
                auto choice = [&] (std::vector<juce::Component*>& to, const char* id, const juce::String& tip) { auto* k = choices.add (new ui::Choice (n, id)); k->setTooltip (tip); k->setComponentID (juce::String ("nomos.") + id); addAndMakeVisible (k); to.push_back (k); return k; };
                auto toggle = [&] (std::vector<juce::Component*>& to, const char* id, const char* label, const juce::String& tip) { auto* k = toggles.add (new ui::Toggle (n, id, label)); k->setTooltip (tip); k->setComponentID (juce::String ("nomos.") + id); addAndMakeVisible (k); to.push_back (k); return k; };

                knob (waveTop, "frame", "Frame", "Where in the wave's table to read: turning it changes the shape, and so the tune");
                knob (waveTop, "nudgeX", "Across", "Moves the wave along: the tune starts from another place in it");
                knob (waveTop, "nudgeY", "Up", "Moves the wave up or down: the whole tune higher or lower in its range");
                choice (waveLow, "cycle", "How long the playhead takes to cross the wave once");

                velocity = knob (playTop, "vel", "Velocity", "How hard each note is (the Mod sequencer's work when it is sent to Velocity)");
                length = knob (playTop, "len", "Gate length", "How much of its step each note lasts (the Mod sequencer's work when it is sent there)");
                knob (playTop, "swing", "Swing", "Pushes every second step of the Gate later");
                choice (playLow, "form", "How long a chapter is: what the tongue says before it starts again");
                choice (playLow, "again", "How many times each chapter is played before a new one is made");
                toggle (playLow, "run", "Run", "Plays while the transport is stopped, to try things out");

                choice (quantTop, "root", "The root of the scale"); choice (quantTop, "scale", "The notes there are"); 
                knob (quantLow, "octave", "Octave", "Moves what is played by octaves"); knob (quantLow, "low", "Lowest", "The bottom of the wave is this note"); knob (quantLow, "high", "Highest", "The top of the wave is this note");
                choice (quantLow, "input", "What MIDI in does: goes through with the line; transposes it before or after the scale; plays the memory keys; or its held keys are the only notes there are");

                const auto t = miniui::roleColour (0);
                knob (speechTop, "speak", "Speak", "How many phrases are the tongue's. At 0 the wave plays alone; at 100 the tongue has every one", t);
                knob (speechTop, "follow", "Follow", "How closely the line goes where the wave points", t);
                knob (speechTop, "outside", "Outside", "How far from the scale: 0 keeps every note in it, 50 is as its player did, 100 goes further", t);
                knob (speechTop, "breath", "Breath", "How long it rests between phrases: 100 as its player did", t);
                knob (speechTop, "bend", "Bend", "Slides, blue notes and tunings off the piano's, by pitch bend. One voice at a time while it is up", t);
                knob (speechTop, "take", "Take", "Another take: the same tongue, other notes", t);
                choice (speechLow, "pace", "With the tempo: twice the notes at half the tempo its player was heard at"); choice (speechLow, "process", "What the composer does with a line: slip, add, turn it upside down. From the first tongue, the second, or not at all");
                toggle (speechLow, "ownScale", "Own scale", "A raga, a mode or twelve tones comes with its own scale, on your root; off, it speaks in yours");
                toggle (speechLow, "voices", "All voices", "The voices a process adds: a second player, bells, chords, a drone. Off for an instrument that plays one note at a time");
                setSize (Nomos::info().width, Nomos::info().height);
                timerCallback();
                startTimerHz (30);
            }
            ~Panel() override { stopTimer(); }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (col::bg);
                if (over) { g.setColour (tongueInk()); g.drawRoundedRectangle (stage.getBounds().toFloat().expanded (2.0f), 7.0f, 2.0f); }
            }
            void paintOverChildren (juce::Graphics& g) override
            {
                if (said.isNotEmpty())
                {
                    auto r = stage.getBounds().removeFromBottom (30).reduced (60, 3).toFloat();
                    g.setColour (col::panel); g.fillRoundedRectangle (r, 5.0f); g.setColour (col::lineStrong); g.drawRoundedRectangle (r, 5.0f, 1.0f);
                    g.setColour (col::text); g.setFont (font (12.5f)); g.drawFittedText (said, r.reduced (10.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1);
                }
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 10);
                auto a = r.removeFromTop (242); card.setBounds (a.removeFromRight (384)); a.removeFromRight (8); stage.setBounds (a);
                { auto h = a.reduced (10, 8).removeFromTop (26); wavePrev.setBounds (h.removeFromLeft (26)); h.removeFromLeft (4); waveName.setBounds (h.removeFromLeft (230)); h.removeFromLeft (4); waveNext.setBounds (h.removeFromLeft (26)); import.setBounds (h.removeFromRight (84)); }
                r.removeFromTop (8); line.setBounds (r.removeFromTop (102)); r.removeFromTop (8);
                auto c = r.removeFromTop (126); const int w = (c.getWidth() - 24) / 4; for (auto* l : lanes) { l->setBounds (c.removeFromLeft (w)); c.removeFromLeft (8); }
                r.removeFromTop (8); auto d = r.removeFromTop (164);
                waveBox.setBounds (d.removeFromLeft (212)); d.removeFromLeft (8); playBox.setBounds (d.removeFromLeft (268)); d.removeFromLeft (8); quantBox.setBounds (d.removeFromLeft (270)); d.removeFromLeft (8); speechBox.setBounds (d);
                put (waveBox, waveTop, waveLow, false); put (playBox, playTop, playLow, false); put (quantBox, quantTop, quantLow, true); put (speechBox, speechTop, speechLow, false);
                for (auto [box, lock] : { std::pair<juce::Component*, juce::Component*> { &waveBox, &waveLock }, { &playBox, &playLock }, { &quantBox, &quantLock } }) lock->setBounds (box->getRight() - 24, box->getY() + 4, 18, 18);
                r.removeFromTop (8); auto e = r;
                write.setBounds (e.removeFromRight (112)); e.removeFromRight (6); mutate.setBounds (e.removeFromRight (70)); e.removeFromRight (6); dice.setBounds (e.removeFromRight (56)); e.removeFromRight (12);
                keys.setBounds (e);
            }

            bool isInterestedInFileDrag (const juce::StringArray& f) override { for (auto& x : f) if (x.endsWithIgnoreCase (".wav")) return true; return false; }
            void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); }
            void fileDragExit (const juce::StringArray&) override { over = false; repaint(); }
            void filesDropped (const juce::StringArray& f, int, int) override { over = false; for (auto& x : f) if (x.endsWithIgnoreCase (".wav")) take (juce::File (x)); repaint(); }

        private:
            Nomos& nomos; std::unique_ptr<no::Score> score; Stage stage; Card card; LineView line; Keys keys; juce::OwnedArray<Lane> lanes; Lock waveLock, playLock, quantLock;
            ui::Section playBox, quantBox, waveBox, speechBox; juce::TextButton waveName, wavePrev { "<" }, waveNext { ">" }, import, dice, mutate, write;
            juce::OwnedArray<ui::Knob> knobs; juce::OwnedArray<ui::Choice> choices; juce::OwnedArray<ui::Toggle> toggles; std::vector<juce::Component*> waveTop, waveLow, playTop, playLow, quantTop, quantLow, speechTop, speechLow;
            ui::Knob* velocity = nullptr, * length = nullptr; std::unique_ptr<juce::FileChooser> chooser; juce::String said; juce::uint32 saidAt = 0; bool over = false;
            no::Settings was; std::int64_t wasChapter = std::numeric_limits<std::int64_t>::min(); bool wasRunning = false; double wasPpq = -1.0;

            static void put (ui::Section& box, const std::vector<juce::Component*>& top, const std::vector<juce::Component*>& low, bool listsAbove)
            {
                auto c = box.contentInParent(); ui::CellStyle st; st.knobH = 82; st.height = 22; st.gap = 6;
                auto a = c.removeFromTop (listsAbove ? 30 : c.getHeight() - 30);
                ui::layoutCells (a, top, st); ui::layoutCells (c, low, st);
            }
            void timerCallback() override
            {
                if (said.isNotEmpty() && juce::Time::getMillisecondCounter() - saidAt > 5000) { said.clear(); repaint(); }
                if (! isShowing() && wasPpq >= 0.0) return;
                const auto s = nomos.settingsNow(); const auto now = nomos.shown();
                const bool changed = s.v != was.v || s.beatsPerBar != was.beatsPerBar || s.tempo != was.tempo || s.keys != was.keys || s.transpose != was.transpose || s.imported != was.imported;
                if (changed || now.chapter != wasChapter) { score->make (s, now.chapter); }
                if (changed || now.chapter != wasChapter || now.running != wasRunning || (now.running && now.ppq != wasPpq)) { stage.show (s, *score, now); line.show (s, *score, now); }
                if (changed)
                {
                    const int w = s.whole (no::kWave); waveName.setButtonText (w < no::numWaves ? juce::String (no::waveNames[w]) : (nomos.importedName (w - no::numWaves).isNotEmpty() ? nomos.importedName (w - no::numWaves) : "Imported " + juce::String (w - no::numWaves + 1)));
                    velocity->setAlpha (s.whole (no::kModTo) == no::toVelocity ? 0.4f : 1.0f); length->setAlpha (s.whole (no::kModTo) == no::toLength ? 0.4f : 1.0f);
                    velocity->setEnabled (s.whole (no::kModTo) != no::toVelocity); length->setEnabled (s.whole (no::kModTo) != no::toLength);
                }
                was = s; wasChapter = now.chapter; wasRunning = now.running; wasPpq = now.ppq;
                card.refresh (s); keys.refresh(); for (auto* l : lanes) l->refresh (now.ppq, now.running); for (auto* l : { &waveLock, &playLock, &quantLock }) l->refresh();
            }
            void stepWave (int by) { const int n = no::numWaves + nomos.importedCount(), w = juce::roundToInt (plain (nomos, no::kWave)); setOnce (nomos, no::kWave, (float) (((w + by) % n + n) % n)); }
            void waveMenu()
            {
                juce::PopupMenu m; const int now = juce::roundToInt (plain (nomos, no::kWave));
                for (int f = 0; f < no::numWaveFamilies; ++f) { juce::PopupMenu sub; for (int i = 0; i < no::wavesPerFamily; ++i) { const int w = f * no::wavesPerFamily + i; sub.addItem (w + 1, no::waveNames[w], true, w == now); } m.addSubMenu (no::waveFamilies[f], sub, true, nullptr, now / no::wavesPerFamily == f); }
                if (nomos.importedCount() > 0) { m.addSeparator(); for (int i = 0; i < Nomos::imports; ++i) if (nomos.importedName (i).isNotEmpty()) m.addItem (no::numWaves + i + 1, nomos.importedName (i), true, now == no::numWaves + i); }
                m.addSeparator(); m.addItem (9999, "Import...");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (waveName), [safe = juce::Component::SafePointer<Panel> (this)] (int r) { if (safe == nullptr || r == 0) return; if (r == 9999) safe->chooseFile(); else setOnce (safe->nomos, no::kWave, (float) (r - 1)); });
            }
            void take (const juce::File& f) { const auto wrong = nomos.importWave (f); said = wrong.isNotEmpty() ? wrong : f.getFileNameWithoutExtension() + " is ready to be read"; saidAt = juce::Time::getMillisecondCounter(); repaint(); }
            void chooseFile()
            {
                chooser = std::make_unique<juce::FileChooser> ("Import a wavetable (WAV)", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<Panel> (this)] (const juce::FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) safe->take (c.getResult()); });
            }
        };
    }

    std::unique_ptr<juce::Component> Nomos::createPanel() { return std::make_unique<Panel> (*this); }

    std::vector<int> nomosSearchForTest (Nomos& n, const juce::String& words) { TongueList list (n, false); list.setQuery (words); return list.found(); }
}

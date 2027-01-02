#include "Chelys.h"
#include "FxUI.h"
#include "Miniature.h"
#include "../net/Fetch.h"
#include "TonkoriChelys.h"

/*  Chelys' window: one screen, no pages. At the top which of the four it is, and whether it plays the small set or the full
    recordings; the instrument itself, as it is played: the string that sounds, the finger on it, the bow. Press on the
    fingerboard to play it, drag along the string to slide, drag the bow towards the bridge or the board. Under it the fifteen
    articulations with their keys, then every control by what it belongs to. */

namespace tonkori::fx
{
    namespace
    {
        namespace ch = chelys;
        namespace col = tonkori::ui::colours;
        using ui::font; using ui::mono;

        /** Measures of the four, where every string is 684 long from the nut to the bridge: how far apart the strings are at each,
            where the fingerboard ends, half its breadth, the tailpiece; a string's thickness; the bow's length. */
        struct Shape { double open[4]; int top; double atNut, atBridge, boardEnd, halfNut, halfEnd, tail, thick[4], bow, unit; };
        constexpr Shape shapes[ch::kinds] {
            { { 55, 62, 69, 76 }, 100, 11.5, 23.3, 563, 25.0, 43.8, 806, { 2.1, 1.9, 1.7, 1.0 }, 745 / 0.4795, 0.4795 },
            { { 48, 55, 62, 69 },  96, 10.2, 22.3, 556, 22.8, 41.5, 800, { 2.3, 2.0, 1.7, 1.2 }, 745 / 0.5482, 0.5482 },
            { { 36, 43, 50, 57 },  84, 7.33, 15.67, 581, 15.6, 31.2, 752, { 2.3, 1.95, 1.6, 1.2 }, 730, 1.0 },
            { { 28, 33, 38, 43 },  72, 6.8, 19.5, 560, 14.2, 29.2, 807, { 2.5, 2.1, 1.7, 1.4 }, 705 / 1.535, 1.535 } };
        constexpr double stringLength = 684.0;
        juce::Colour finger() { return miniui::roleColour (1); }

        juce::Image resource (const juce::String& name)
        {
            for (int i = 0; i < TonkoriChelys::namedResourceListSize; ++i)
                if (name == TonkoriChelys::originalFilenames[i]) { int n = 0; const auto* d = TonkoriChelys::getNamedResource (TonkoriChelys::namedResourceList[i], n); return juce::ImageFileFormat::loadFrom (d, (size_t) n); }
            return {};
        }
        struct Pictures { juce::Image body, bow; };
        /** An instrument's pictures, read when its window first shows it. */
        const Pictures& pictures (ch::Kind k)
        {
            static std::array<Pictures, ch::kinds> all; auto& p = all[(size_t) k]; if (p.body.isValid()) return p;
            const auto name = juce::String (ch::kindNames[k]).toLowerCase(); const auto colour = resource (name + ".jpg").convertedToFormat (juce::Image::ARGB), mask = resource (name + "-mask.png").convertedToFormat (juce::Image::ARGB);
            p.bow = resource (name + "-bow.png"); if (! colour.isValid() || ! mask.isValid()) { p.body = juce::Image (juce::Image::ARGB, 8, 8, true); return p; }
            // the colours are kept already thinned by the mask, as an image in memory has them
            p.body = juce::Image (juce::Image::ARGB, colour.getWidth(), colour.getHeight(), true, juce::SoftwareImageType());
            const juce::Image::BitmapData c (colour, juce::Image::BitmapData::readOnly), m (mask, juce::Image::BitmapData::readOnly); juce::Image::BitmapData to (p.body, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < to.height; ++y) for (int x = 0; x < to.width; ++x)
            {
                const auto a = m.getPixelColour (x, y).getRed(); const auto q = c.getPixelColour (x, y); auto thin = [a] (juce::uint8 v) { return std::min (v, a); };
                reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y))->setARGB (a, thin (q.getRed()), thin (q.getGreen()), thin (q.getBlue()));
            }
            return p;
        }

        //==============================================================================
        class Stage : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Stage (Chelys& c) : chelys (c), vblank (this, [this] { tick(); })
            {
                setOpaque (true); setComponentID ("chelys.stage"); setTooltip ("Press on the fingerboard to play, drag along a string to slide; drag the bow to the bridge or to the board");
            }

            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat(); g.fillAll (col::lane); const auto kind = chelys.kindNow(); const auto& s = shapes[kind]; const auto& p = pictures (kind); const float k = scale();
                {
                    juce::Graphics::ScopedSaveState keep (g); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                    g.drawImage (p.body, { 0.0f, all.getCentreY() - 200.0f * k, all.getWidth(), 400.0f * k });
                }
                for (int i = 0; i < 4; ++i) string (g, i, s, k);
                bow (g, s, p, k); words (g, s);
                g.setColour (col::line); g.drawRect (all, 1.0f);
            }

            void mouseMove (const juce::MouseEvent& e) override { const auto h = at (e.position); setMouseCursor (onBow (h) ? juce::MouseCursor::LeftRightResizeCursor : onBoard (h) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
            void mouseDown (const juce::MouseEvent& e) override
            {
                const auto h = at (e.position); const auto& s = shapes[chelys.kindNow()];
                if (onBow (h)) { bowing = true; if (auto* p = place()) p->beginChangeGesture(); mouseDrag (e); return; }
                if (! onBoard (h)) return;
                fret0 = fretAt (h.x); pressed = juce::roundToInt (s.open[h.string] + fret0); held = 4 - h.string; chelys.touchString (pressed, 0.65, true, held);
            }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                const auto h = at (e.position);
                if (bowing) { if (auto* p = place()) p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (-100.0, 100.0, (h.x - bowMiddle()) / 30.0 * 100.0))); return; }
                if (pressed < 0) return;
                const double d = fretAt (h.x) - fret0; chelys.slideTouched (pressed, std::abs (d) < 0.12 ? 0.0 : d - (d > 0.0 ? 0.12 : -0.12));
            }
            void mouseUp (const juce::MouseEvent&) override
            {
                if (bowing) { if (auto* p = place()) p->endChangeGesture(); }
                if (pressed >= 0) chelys.touchString (pressed, 0.0, false, held);
                bowing = false; pressed = -1;
            }
            void mouseDoubleClick (const juce::MouseEvent& e) override { if (onBow (at (e.position))) if (auto* p = place()) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); } }

        private:
            struct Seen
            {
                std::array<float, 4> state {}, note {}, loud {}, sway {}; float bow = 0.02f, direction = 1.0f, dynamics = 1.0f, place = 0.0f; int recorded = 0, recordedNote = -1, last = 1, art = 0, kind = -1;
                bool operator== (const Seen&) const = default;
            };
            Chelys& chelys; juce::VBlankAttachment vblank; Seen now; std::array<float, 4> swing {}; float bowY = 0.05f, bowX = 0.0f, lift = 1.0f, tilt = 0.0f, turn = 0.0f; bool bowing = false; int pressed = -1, held = 0; double fret0 = 0.0, then = 0.0; bool drawn = false;

            float scale() const noexcept { return (float) getWidth() / 1360.0f; }
            float xOf (double x) const noexcept { return (float) ((x + 60.0) * 1.5) * scale(); }
            float yOf (double y) const noexcept { return (float) getHeight() * 0.5f - (float) (y * 1.5) * scale(); }
            static double side (const Shape& s, int i, double x) noexcept { return (i - 1.5) * (x < stringLength ? s.atNut + (s.atBridge - s.atNut) * x / stringLength : s.atBridge * (1.0 - 0.07 * (x - stringLength) / (s.tail - stringLength))); }
            static double fretX (double f) noexcept { return stringLength * (1.0 - std::exp2 (-f / 12.0)); }
            static double fretAt (double x) noexcept { return x < 6.0 ? 0.0 : 12.0 * std::log2 (stringLength / std::max (40.0, stringLength - x)); }
            double bowMiddle() const noexcept { return (shapes[chelys.kindNow()].boardEnd + 10.0 + 678.0) * 0.5; }
            juce::RangedAudioParameter* place() const { return dynamic_cast<juce::RangedAudioParameter*> (chelys.apvts.getParameter ("pos")); }

            struct Hit { double x = 0.0, y = 0.0; int string = 0; };
            Hit at (juce::Point<float> p) const noexcept
            {
                Hit h; h.x = p.x / (1.5 * scale()) - 60.0; h.y = (getHeight() * 0.5 - p.y) / (1.5 * scale()); double near = 1.0e9; const auto& s = shapes[chelys.kindNow()];
                for (int i = 0; i < 4; ++i) if (const double d = std::abs (side (s, i, h.x) - h.y); d < near) { near = d; h.string = i; }
                return h;
            }
            bool onBow (Hit h) const noexcept { return h.x > shapes[chelys.kindNow()].boardEnd + 12.0 && h.x < 677.0 && std::abs (h.y) < 62.0; }
            bool onBoard (Hit h) const noexcept { const auto& s = shapes[chelys.kindNow()]; return h.x > -2.0 && h.x < s.boardEnd + 4.0 && std::abs (h.y) < s.halfNut + (s.halfEnd - s.halfNut) * std::max (0.0, h.x) / s.boardEnd + 3.0; }

            int bowed (const Seen& s) const noexcept { int b = -1; float most = -1.0f; for (int i = 0; i < 4; ++i) if (s.state[(size_t) i] > 1.5f && s.loud[(size_t) i] >= most) { b = i; most = s.loud[(size_t) i]; } return b; }

            void tick()
            {
                const double t = juce::Time::getMillisecondCounterHiRes() * 0.001; const float dt = (float) juce::jlimit (0.0, 0.1, t - then); then = t;
                const auto& q = chelys.shown; Seen s; for (size_t i = 0; i < 4; ++i) { s.state[i] = q.state[i].load(); s.note[i] = q.note[i].load(); s.loud[i] = q.loud[i].load(); s.sway[i] = q.sway[i].load(); }
                s.bow = q.bow.load(); s.direction = q.direction.load(); s.dynamics = q.dynamics.load(); s.recorded = q.recorded.load(); s.recordedNote = q.recordedNote.load(); s.last = q.last.load(); s.art = chelys.articulationNow(); s.kind = chelys.kindNow();
                if (auto* p = place()) s.place = p->convertFrom0to1 (p->getValue()) * 0.01f;
                if (s.kind != now.kind) { bowX = 0.0f; swing.fill (0.0f); }
                // what moves goes towards where it is, and when it is there nothing is drawn again
                const int b = bowed (s); auto go = [dt] (float& v, float to, float perSecond) { const float d = (to - v) * (1.0f - std::exp (-dt * perSecond)); if (std::abs (to - v) < 0.0005f) { const bool moved = v != to; v = to; return moved; } v += d; return true; };
                bool moves = false;
                for (size_t i = 0; i < 4; ++i)
                {
                    float to = s.state[i] > 0.5f ? std::pow (juce::jlimit (0.0f, 1.0f, s.loud[i] * 42.0f), 0.55f) : 0.0f; if (b < 0 && s.recordedNote >= 0 && (int) i == stringFor (s)) to = 0.75f;
                    moves = go (swing[i], to, to > swing[i] ? 26.0f : 8.0f) || moves;
                }
                const bool away = b < 0 && (s.art == ch::pizzicato || s.art == ch::snapPizzicato || s.art == ch::bodyTaps); moves = go (lift, b >= 0 ? 0.0f : (away ? 2.6f : 1.0f), b >= 0 ? 26.0f : 4.0f) || moves;
                const float where = s.art == ch::ponticello ? std::max (s.place, 0.85f) : (s.art == ch::flautando ? std::min (s.place, -0.75f) : s.place), aimed = (float) bowMiddle() + juce::jlimit (-1.0f, 1.0f, where) * 30.0f;
                if (bowX == 0.0f) bowX = aimed; moves = go (bowX, aimed, 10.0f) || moves; moves = go (bowY, s.bow, b >= 0 ? 40.0f : 3.0f) || moves; moves = go (tilt, ((float) (b >= 0 ? b : juce::jlimit (0, 3, s.last)) - 1.5f) * -0.055f, 10.0f) || moves;
                for (float v : swing) if (v > 0.001f) moves = true;
                turn += dt; if (turn > 1000.0f) turn -= 1000.0f;
                if (! (s == now) || moves || ! drawn) { now = s; drawn = true; repaint(); }
            }
            int stringFor (const Seen& s) const noexcept { const auto& q = shapes[s.kind < 0 ? 0 : s.kind]; int i = 3; while (i > 0 && q.open[i] > s.recordedNote + 0.01) --i; return i; }

            void string (juce::Graphics& g, int i, const Shape& s, float k) const
            {
                const auto n = (size_t) i; const bool on = now.state[n] > 0.5f; const double f = on ? std::max (0.0, (double) now.note[n] - s.open[i]) : 0.0, x = fretX (f); const float a = swing[n] * 5.2f * k * (1.15f - (float) i * 0.12f), thick = std::max (0.7f, (float) s.thick[i] * k);
                const juce::Point<float> nut (xOf (-3.0), yOf (side (s, i, 0.0))), peg (xOf (-60.0), yOf (side (s, i, 0.0) * 0.55)), stop (xOf (x), yOf (side (s, i, x))), bridge (xOf (stringLength - 5.0), yOf (side (s, i, stringLength - 5.0))), tail (xOf (s.tail), yOf (side (s, i, s.tail)));
                juce::Path still; still.startNewSubPath (peg); still.lineTo (nut); still.lineTo (on && f > 0.0 ? stop : (a >= 0.25f ? nut : bridge)); still.startNewSubPath (bridge); still.lineTo (tail); if (a < 0.25f) { still.startNewSubPath (stop); still.lineTo (bridge); }
                const juce::PathStrokeType line (thick, juce::PathStrokeType::curved);
                g.setColour (juce::Colours::black.withAlpha (0.45f)); g.strokePath (still, juce::PathStrokeType (thick + 0.8f), juce::AffineTransform::translation (0.0f, thick * 0.55f));
                g.setColour (juce::Colour (i < 2 ? 0xffa9aaa4 : 0xffb9bab6)); g.strokePath (still, line);
                g.setColour (juce::Colour (0xfff3f3ee)); g.strokePath (still, juce::PathStrokeType (std::max (0.5f, thick * 0.32f)), juce::AffineTransform::translation (0.0f, -thick * 0.22f));
                if (a >= 0.25f)
                {
                    // a bowed string is two straight lines and a corner that runs round between them (Helmholtz): what the corner fills, and the corner, slowed down
                    const auto from = on && f > 0.0 ? stop : nut; const float dx = bridge.x - from.x, dy = bridge.y - from.y; juce::Path fill; constexpr int steps = 40;
                    for (int q = 0; q <= steps; ++q) { const float t = (float) q / steps; const juce::Point<float> p (from.x + t * dx, from.y + t * dy - a * 4.0f * t * (1.0f - t) - 0.5f); if (q == 0) fill.startNewSubPath (p); else fill.lineTo (p); }
                    for (int q = steps; q >= 0; --q) { const float t = (float) q / steps; fill.lineTo (from.x + t * dx, from.y + t * dy + a * 4.0f * t * (1.0f - t) + 0.5f); }
                    fill.closeSubPath(); g.setColour (juce::Colour (0xffeeede6).withAlpha (0.36f)); g.fillPath (fill);
                    const float c = std::fmod (turn * (0.55f + (float) i * 0.09f), 1.0f), t = c < 0.5f ? c * 2.0f : 2.0f - c * 2.0f, y = (c < 0.5f ? -1.0f : 1.0f) * a * 4.0f * t * (1.0f - t);
                    juce::Path corner; corner.startNewSubPath (from); corner.lineTo (from.x + t * dx, from.y + t * dy + y); corner.lineTo (bridge); g.setColour (juce::Colour (0xfffffdf4)); g.strokePath (corner, juce::PathStrokeType (std::max (0.9f, thick * 0.55f)));
                }
                auto press = [&] (double fret, float sway) { const float px = xOf (fretX (fret)) - 5.0f * k, py = yOf (side (s, i, fretX (fret))); const auto tip = juce::Rectangle<float> (15.0f * k, 11.2f * k).withCentre ({ px, py }); juce::Path e; e.addEllipse (tip); e.applyTransform (juce::AffineTransform::rotation (sway * 0.011f, px, py)); g.setColour (finger()); g.fillPath (e); g.setColour (juce::Colours::white); g.strokePath (e, juce::PathStrokeType (1.3f * k)); };
                if (on && f > 0.2 && now.state[n] > 1.5f) press (f, now.sway[n]);
                if (bowed (now) < 0 && now.recordedNote >= 0 && stringFor (now) == i && now.recordedNote - s.open[i] > 0.2) press (now.recordedNote - s.open[i], 0.0f);
            }

            void bow (juce::Graphics& g, const Shape& s, const Pictures& p, float k) const
            {
                if (! p.bow.isValid()) return;
                const int b = bowed (now), on = b >= 0 ? b : juce::jlimit (0, 3, now.last); const float q = 0.5f * k, along = (float) ((78.0 / s.unit + (double) bowY * (s.bow - 120.0 / s.unit)) * 1.5) * k, cx = xOf (bowX) - lift * 2.0f * k, cy = yOf (side (s, on, bowX));
                auto to = juce::AffineTransform::scale (q).translated (-along - (lift > 1.05f ? (lift - 1.0f) * 480.0f * k : 0.0f), (float) (-34.0 / s.unit * 1.5) * k).rotated (-juce::MathConstants<float>::halfPi + tilt).translated (cx, cy);
                juce::Graphics::ScopedSaveState keep (g); g.reduceClipRegion (getLocalBounds()); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.setColour (juce::Colours::black.withAlpha (0.16f)); for (float d : { 3.0f, 6.0f }) g.drawImageTransformed (p.bow, to.translated ((d + lift * 5.0f) * k, (d * 0.6f + lift * 3.0f) * k), true);
                g.setColour (juce::Colours::black); g.setOpacity (1.0f); g.drawImageTransformed (p.bow, to);
            }

            void words (juce::Graphics& g, const Shape& s) const
            {
                // in the corner over the neck, where there is nothing else: the note, its string, the dynamic, the way of the bow
                const int b = bowed (now); juce::String note, where, how; const auto area = juce::Rectangle<float> ((float) getWidth() * 0.125f, 10.0f, 300.0f, 60.0f);
                static const char* const marks[] { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };
                if (b >= 0)
                {
                    const double played = (double) now.note[(size_t) b] - (double) now.sway[(size_t) b] * 0.01; const int n = juce::roundToInt (played), cents = juce::roundToInt ((played - n) * 100.0); const float u = now.dynamics;
                    note = juce::MidiMessage::getMidiNoteName (n, true, true, 4); where = juce::MidiMessage::getMidiNoteName (juce::roundToInt (s.open[b]), true, false, 4) + " string" + (std::abs (played - s.open[b]) < 0.3 ? ", open" : "") + (std::abs (cents) >= 9 ? ", " + juce::String (std::abs (cents)) + " cents " + (cents > 0 ? "high" : "low") : juce::String());
                    how = juce::String (marks[u < -0.25f ? 0 : u < 0.2f ? 1 : u < 0.62f ? 2 : u < 0.98f ? 3 : u < 1.38f ? 4 : u < 1.78f ? 5 : u < 2.12f ? 6 : 7]) + (now.direction > 0.0f ? ", down-bow" : ", up-bow");
                }
                else if (now.recordedNote >= 0) { note = juce::MidiMessage::getMidiNoteName (now.recordedNote, true, true, 4); where = Chelys::articulationNames()[(size_t) now.art]; }
                if (note.isEmpty()) return;
                g.setColour (col::text); g.setFont (font (30.0f, true)); g.drawText (note, area.withWidth (78.0f).withHeight (36.0f), juce::Justification::centredLeft, false);
                g.setColour (col::textDim); g.setFont (font (12.0f)); g.drawText (where, area.withTrimmedLeft (80.0f).withHeight (18.0f), juce::Justification::centredLeft, false); g.drawText (how, area.withTrimmedLeft (80.0f).withTrimmedTop (17.0f).withHeight (18.0f), juce::Justification::centredLeft, false);
            }
        };

        //==============================================================================
        /** One of a row of which one is chosen. */
        class Pick : public juce::Button
        {
        public:
            Pick (const juce::String& name, const juce::String& small) : juce::Button (name), under (small) { setWantsKeyboardFocus (false); }
            void say (const juce::String& s) { if (s != under) { under = s; repaint(); } }
            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                const auto r = getLocalBounds().toFloat().reduced (0.5f); const bool on = getToggleState(); const auto ground = on ? col::accent : (over || down ? col::panelHi : col::panel); const auto ink = on ? col::onFill (ground) : col::text;
                g.setColour (ground); g.fillRoundedRectangle (r, 4.0f); g.setColour (on ? col::accent : col::line); g.drawRoundedRectangle (r, 4.0f, 1.0f);
                auto c = getLocalBounds().reduced (4, 3); if (under.isNotEmpty()) { g.setColour (on ? ink : col::textDim); g.setFont (mono (9.5f)); g.drawText (under, c.removeFromBottom (12), juce::Justification::centred, false); }
                g.setColour (ink); g.setFont (font (under.isEmpty() ? 13.0f : 11.5f)); g.drawFittedText (getName(), c, juce::Justification::centred, 2, 1.0f);
            }
        private:
            juce::String under;
        };

        /** Which recordings are played, and the way to the full ones. */
        class Recordings : public juce::Component, private juce::Timer
        {
        public:
            explicit Recordings (Chelys& c) : chelys (c)
            {
                setComponentID ("chelys.recordings"); get.setComponentID ("chelys.get"); addAndMakeVisible (get); get.onClick = [this] { press(); };
                get.setColour (juce::TextButton::buttonColourId, col::panelHi); get.setColour (juce::TextButton::textColourOffId, col::text); startTimerHz (8); timerCallback();
            }
            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds(); r.removeFromRight (get.getWidth() + 10); g.setColour (wrong ? col::warn : col::textDim); g.setFont (font (12.0f)); g.drawText (line, r.withTrimmedBottom (part >= 0.0 ? 4 : 0), juce::Justification::centredRight, true);
                if (part >= 0.0) { const auto bar = r.removeFromBottom (3).removeFromRight (220).toFloat(); g.setColour (col::line); g.fillRect (bar); g.setColour (col::accent); g.fillRect (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, part))); }
            }
            void resized() override { place(); }
        private:
            Chelys& chelys; juce::TextButton get; juce::String line; double part = -1.0; bool wrong = false; ch::Workshop::State state = ch::Workshop::State::none;

            void place() { const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (12.0f), get.getButtonText())) + 26; get.setBounds (getLocalBounds().removeFromRight (w).reduced (0, 2)); }
            static juce::String size (juce::int64 bytes) { return juce::String (juce::roundToInt ((double) bytes * 1.0e-6)) + " MB"; }
            void press()
            {
                const auto k = chelys.kindNow(); auto& shop = ch::Workshop::get(); using State = ch::Workshop::State;
                if (state == State::waiting || state == State::fetching) shop.cancel (k);
                else if (state == State::here)
                {
                    juce::PopupMenu m; m.addItem ("Remove them from this Mac (" + size (ch::recordingsOf (k).unpacked) + "); the small set plays on", [k] { ch::Workshop::get().remove (k); });
                    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (get));
                }
                else if (state != State::checking) shop.fetch (k);
                timerCallback();
            }
            void timerCallback() override
            {
                const auto k = chelys.kindNow(); const auto s = ch::Workshop::get().seen (k); const auto name = juce::String (ch::kindNames[k]).toLowerCase(); using State = ch::Workshop::State; juce::String words, button; double p = -1.0; bool bad = false; state = s.state;
                switch (s.state)
                {
                    case State::none:     words = "Plays the small set that comes with the app"; button = "Get the full " + name + (ch::recordingsOf (k).bytes > 0 ? ", " + size (ch::recordingsOf (k).bytes) : juce::String()); break;
                    case State::waiting:  words = "The full " + name + " is next"; button = "Cancel"; break;
                    case State::fetching: words = "Getting the full " + name + ", " + juce::String (juce::roundToInt (s.part * 100.0)) + " %" + (s.secondsLeft >= 0.0 ? ", " + net::timeWords (s.secondsLeft) + " left" : juce::String()); button = "Cancel"; p = s.part; break;
                    case State::checking: words = "Checking the full " + name; button = "Wait"; p = 1.0; break;
                    case State::here:     words = chelys.playsFull() ? "Plays the full recordings" : "The full recordings are here"; button = "Full set"; break;
                    case State::failed:   words = s.why; button = "Try again"; bad = true; break;
                }
                if (words == line && p == part && bad == wrong && button == get.getButtonText()) return;
                line = words; part = p; wrong = bad; get.setButtonText (button); get.setEnabled (s.state != State::checking); setTooltipFor (s.state); place(); repaint();
            }
            void setTooltipFor (ch::Workshop::State s)
            {
                get.setTooltip (s == ch::Workshop::State::here ? "The full recordings are on this Mac: a menu to remove them" : "More takes of every string and every short note, fetched once from Tonkori's own releases and kept on this Mac. The small set plays on meanwhile");
            }
        };

        //==============================================================================
        class Panel : public juce::Component, private juce::Timer
        {
        public:
            explicit Panel (Chelys& c) : chelys (c), recordings (c), stage (c)
            {
                addAndMakeVisible (recordings); addAndMakeVisible (stage);
                for (int k = 0; k < ch::kinds; ++k) { auto* b = kinds.add (new Pick (ch::kindNames[k], {})); b->setComponentID ("chelys.kind." + juce::String (k)); b->onClick = [this, k] { put ("instrument", (float) k); refresh(); }; addAndMakeVisible (b); }
                for (int a = 0; a < ch::articulations; ++a) { auto* b = arts.add (new Pick (Chelys::articulationNames()[(size_t) a], "-")); b->setComponentID ("chelys.art." + juce::String (a)); b->onClick = [this, a] { chelys.choose (a); refresh(); }; addAndMakeVisible (b); }

                const auto how = miniui::roleColour (0), left = miniui::roleColour (1), right = miniui::roleColour (2), rest = col::text;
                auto& play = section ("Play");
                knob (play, "dyn", "Dynamics", "How loud, and how the sound opens as it is: by touch until this or the wheel (CC 1) is moved", how); knob (play, "vib", "Vibrato", "How wide, next to how this instrument is usually played; channel pressure adds to it (CC 21)", how);
                knob (play, "pos", "Bow place", "To the board it is soft and veiled, to the bridge thin and bright (CC 74)", how); knob (play, "expr", "Expression", "The level alone, for a phrase (CC 11)", how); choice (play, "dynFrom", "What sets the dynamics");
                auto& hand = section ("Left hand");
                knob (hand, "vibRate", "Speed", "How fast the vibrato is, next to what is usual", left); knob (hand, "vibDelay", "Onset", "How long the note waits for its vibrato", left); knob (hand, "slides", "Slides", "How readily a softly slurred note is slid to (CC 5)", left);
                knob (hand, "slur", "Slur", "How fast the finger comes down in a slur", left); knob (hand, "inton", "Drift", "How far from the note a finger lands before it is heard and put right", left); knob (hand, "trillRate", "Trill", "How fast a trill is", left);
                choice (hand, "string", "The string to play on, where it has the note"); choice (hand, "trillInt", "The note a trill goes to"); toggle (hand, "open", "No open strings", "A finger rather than an open string, where there is one"); toggle (hand, "vibAuto", "Swells", "The vibrato is wider when it is louder and higher up");
                auto& people = section ("Players");
                knob (people, "players", "Players", "One, or up to ten, each with an instrument and a sense of time of their own", rest); knob (people, "loose", "Loose", "How far apart they come in", rest); knob (people, "width", "Width", "How wide they sit", rest);
                auto& room = section ("Room");
                knob (room, "close", "Near", "The pair a metre from the instrument", rest); knob (room, "tree", "Tree", "The pair over the conductor", rest); knob (room, "wide", "Wide", "The pair far to each side", rest); knob (room, "far", "Far", "The pair at the back of the room", rest);
                toggle (room, "reverb", "Reverb", "Off: the instrument alone, for a room of your own"); choice (room, "room", "Where it is played");
                auto& arm = section ("Bow");
                knob (arm, "phrase", "Phrase", "How much a note swells as it begins, and eases", right); knob (arm, "bite", "Bite", "The scratch of a bow that catches the string", right); knob (arm, "attack", "Attack", "How fast a note speaks", right); knob (arm, "press", "Weight", "How heavily the bow lies: more of the upper harmonics", right);
                knob (arm, "noise", "Noise", "The hair on the string", right); knob (arm, "bowLen", "Length", "How long a bow lasts before it must turn", right); knob (arm, "ring", "Ring", "How long a string rings once the bow has left it", right); knob (arm, "chord", "Roll", "How slowly three and four notes together are rolled", right);
                knob (arm, "trem", "Tremolo", "How fast a tremolo is", right); knob (arm, "tight", "Tight", "How much of a staccato's beginning is passed over, to be on time", right); choice (arm, "bowing", "When the bow turns between slurred notes");
                auto& wood = section ("Instrument");
                knob (wood, "tone", "Tone", "Darker or brighter than the recordings as they are usually heard", rest); knob (wood, "size", "Size", "A smaller body, or a larger one", rest); knob (wood, "symp", "Answer", "How much the open strings answer the one that is played", rest); knob (wood, "human", "Human", "How much a stroke varies from the last, as the recorded ones do", rest);
                knob (wood, "tune", "Tuning", "What A is, in hertz", rest); knob (wood, "transp", "Transpose", "In semitones", rest); knob (wood, "wolf", "Wolf", "The note the body fights: near F sharp on a cello", rest); toggle (wood, "mute", "Mute", "A mute on the bridge");
                auto& keys = section ("Keys");
                knob (keys, "velCurve", "Touch", "Under 1 a light touch is loud, over 1 a heavy one is soft", rest); knob (keys, "bendRange", "Bend", "How far the pitch wheel goes", rest); toggle (keys, "keys", "Switches", "Fifteen keys outside the instrument's range choose the articulation"); toggle (keys, "mpe", "MPE", "A keyboard whose every finger bends on its own");
                refresh(); startTimerHz (15);
            }

            void paint (juce::Graphics& g) override { g.fillAll (col::bg); }

            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 10); auto top = r.removeFromTop (28); for (auto* b : kinds) { b->setBounds (top.removeFromLeft (96)); top.removeFromLeft (4); } top.removeFromLeft (16); recordings.setBounds (top); r.removeFromTop (8);
                stage.setBounds (r.removeFromTop (278)); r.removeFromTop (8);
                auto row = r.removeFromTop (44); const int gap = 4, n = arts.size(); float at = (float) row.getX(); const float w = ((float) row.getWidth() - (float) (gap * (n - 1))) / (float) n; for (auto* b : arts) { b->setBounds (juce::Rectangle<float> (at, (float) row.getY(), w, (float) row.getHeight()).toNearestInt()); at += w + (float) gap; } r.removeFromTop (8);
                const int height = (r.getHeight() - 8) / 2; auto upper = r.removeFromTop (height); r.removeFromTop (8); auto lower = r.removeFromTop (height);
                share (upper, { 0, 1, 2, 3 }, { 4.4f, 6.3f, 3.0f, 4.2f }); share (lower, { 4, 5, 6 }, { 10.2f, 7.3f, 2.3f });
            }

        private:
            Chelys& chelys; Recordings recordings; Stage stage; juce::OwnedArray<Pick> kinds, arts; int switchesFrom = -1;
            struct Group { std::unique_ptr<ui::Section> box; std::vector<juce::Component*> knobs, low; }; std::vector<Group> groups; juce::OwnedArray<juce::Component> owned;

            void put (const char* id, float v) { if (auto* p = chelys.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); } }
            Group& section (const char* title) { groups.reserve (8); groups.push_back ({ std::make_unique<ui::Section> (title), {}, {} }); addAndMakeVisible (*groups.back().box); return groups.back(); }
            void knob (Group& g, const char* id, const char* label, const char* tip, juce::Colour c) { auto* k = new ui::Knob (chelys, id, label, c); k->slider.setTooltip (tip); k->setComponentID (juce::String ("chelys.") + id); owned.add (k); g.knobs.push_back (k); addAndMakeVisible (k); }
            void choice (Group& g, const char* id, const char* tip) { auto* k = new ui::Choice (chelys, id); k->setTooltip (tip); k->setComponentID (juce::String ("chelys.") + id); owned.add (k); g.low.push_back (k); addAndMakeVisible (k); }
            void toggle (Group& g, const char* id, const char* label, const char* tip) { auto* k = new ui::Toggle (chelys, id, label); k->setTooltip (tip); k->setComponentID (juce::String ("chelys.") + id); owned.add (k); g.low.push_back (k); addAndMakeVisible (k); }

            void share (juce::Rectangle<int> r, std::initializer_list<int> which, std::initializer_list<float> parts)
            {
                float all = 0.0f; for (float p : parts) all += p; const float width = (float) (r.getWidth() - 8 * ((int) which.size() - 1)); float at = (float) r.getX(); auto p = parts.begin();
                for (int i : which)
                {
                    auto& g = groups[(size_t) i]; const float w = width * *p++ / all; g.box->setBounds (juce::Rectangle<float> (at, (float) r.getY(), w, (float) r.getHeight()).toNearestInt()); at += w + 8.0f;
                    auto c = g.box->contentInParent(); ui::CellStyle style; style.knobW = 62; style.knobH = 74; auto low = c.removeFromBottom (24); if (g.low.size() == 1) low = low.withWidth (juce::jmin (low.getWidth(), 190)); ui::layoutCells (c, g.knobs, style); ui::CellStyle under; under.list = 1.5f; under.height = 21; ui::layoutCells (low, g.low, under);
                }
            }

            void refresh()
            {
                const auto k = chelys.kindNow(); const int a = chelys.articulationNow(), from = chelys.raw ("keys") > 0.5f ? Chelys::firstSwitch (k) : 0;
                for (int i = 0; i < kinds.size(); ++i) kinds[i]->setToggleState (i == (int) k, juce::dontSendNotification);
                for (int i = 0; i < arts.size(); ++i) arts[i]->setToggleState (i == a, juce::dontSendNotification);
                if (from != switchesFrom) { switchesFrom = from; for (int i = 0; i < arts.size(); ++i) arts[i]->say (from > 0 ? juce::MidiMessage::getMidiNoteName (from + i, true, true, 4) : juce::String ("-")); }
            }
            void timerCallback() override { refresh(); }
        };
    }

    std::unique_ptr<juce::Component> Chelys::createPanel() { return std::make_unique<Panel> (*this); }
}

#include "Charonia.h"
#include "Miniature.h"
#include "PlayedPanel.h"
#include "TonkoriCharonia.h"

/*  Charonia's window: one screen, no pages, laid out as Donax' is. The picture shows what a brass player does: which of the tube's
    harmonics the lips have found, as the loops of the wave that stands in it from the mouthpiece to the bell, and how much longer
    the valves or the slide have made it. Press on it to play: higher up for a higher harmonic, further right for more valves or a
    longer slide. On a trombone, drag to the side and the slide goes with you. */

namespace tonkori::fx
{
    namespace
    {
        namespace ch = winds;
        namespace col = tonkori::ui::colours;
        using ui::font;

        const juce::Point<float> piccoloWay[] {
            { 560, 262 }, { 1320, 262 }, { 1358, 274 }, { 1380, 305 }, { 1379, 345 }, { 1354, 375 }, { 1316, 384 }, { 796, 382 }, { 759, 367 },
            { 733, 338 }, { 720, 300 }, { 726, 261 }, { 747, 227 }, { 780, 206 }, { 820, 200 }, { 1700, 200 } };
        const juce::Point<float> trumpetWay[] {
            { 170, 262 }, { 1580, 262 }, { 1617, 276 }, { 1638, 309 }, { 1634, 349 }, { 1607, 377 }, { 1568, 384 }, { 560, 384 }, { 521, 375 },
            { 490, 351 }, { 471, 316 }, { 470, 276 }, { 485, 239 }, { 515, 212 }, { 553, 201 }, { 2205, 200 } };
        const juce::Point<float> hornWay[] {
            { 388, 34 }, { 622, 96 }, { 701, 112 }, { 741, 116 }, { 782, 114 }, { 861, 101 }, { 940, 83 }, { 979, 81 }, { 1019, 89 }, { 1056, 105 },
            { 1089, 127 }, { 1118, 155 }, { 1140, 189 }, { 1155, 226 }, { 1162, 266 }, { 1162, 306 }, { 1154, 345 }, { 1122, 364 }, { 1065, 419 },
            { 1030, 439 }, { 992, 452 }, { 952, 454 }, { 912, 448 }, { 875, 432 }, { 843, 408 }, { 817, 377 }, { 799, 341 }, { 790, 302 },
            { 791, 262 }, { 801, 223 }, { 819, 187 }, { 846, 157 }, { 879, 134 }, { 916, 119 }, { 939, 95 }, { 918, 83 }, { 880, 95 }, { 844, 114 },
            { 814, 140 }, { 788, 171 }, { 770, 207 }, { 758, 245 }, { 755, 285 }, { 759, 325 }, { 770, 364 }, { 790, 399 }, { 816, 430 },
            { 847, 455 }, { 882, 474 }, { 921, 486 }, { 1001, 490 }, { 1042, 487 }, { 1122, 476 }, { 1200, 457 }, { 1316, 422 }, { 1707, 324 } };
        const juce::Point<float> tromboneWay[] {
            { 264, 330 }, { 1635, 330 }, { 1670, 346 }, { 1673, 384 }, { 1640, 404 }, { 189, 403 }, { 150, 394 }, { 115, 374 }, { 89, 344 },
            { 74, 307 }, { 70, 266 }, { 80, 228 }, { 102, 194 }, { 132, 168 }, { 170, 153 }, { 210, 150 }, { 1500, 150 } };
        const juce::Point<float> tubaWay[] {
            { 1548, 64 }, { 1108, 64 }, { 1080, 86 }, { 1080, 206 }, { 1072, 242 }, { 792, 243 }, { 760, 251 }, { 760, 291 }, { 752, 323 },
            { 512, 323 }, { 476, 309 }, { 468, 271 }, { 494, 243 }, { 1294, 241 }, { 1330, 228 }, { 1342, 191 }, { 1319, 160 }, { 1279, 156 },
            { 479, 150 }, { 439, 153 }, { 402, 167 }, { 370, 191 }, { 346, 223 }, { 333, 260 }, { 331, 300 }, { 340, 339 }, { 361, 373 },
            { 390, 400 }, { 426, 418 }, { 466, 424 }, { 1225, 379 }, { 1493, 333 }, { 1691, 305 }, { 1890, 286 }, { 2050, 278 } };

        /** An instrument in its picture, 2272 by 556: the air's way through it, how far the wave may reach, where its valves are pressed. */
        struct Drawn
        {
            const char* file; const juce::Point<float>* way; int points; float reach; std::array<juce::Point<float>, 4> valves; int numValves; float valveSize;      // (no valves: a slide)
            bool slides() const noexcept { return numValves == 0; }
        };
        template <int n> constexpr int count (const juce::Point<float> (&)[n]) noexcept { return n; }
        const std::array<Drawn, ch::numBrass>& drawn()
        {
            static const std::array<Drawn, ch::numBrass> all { {
                { "piccolotrumpet", piccoloWay,  count (piccoloWay),  34, { { { 1013.6f, 167.0f }, { 1096.4f, 167.0f }, { 1179.2f, 167.0f }, { 1262.0f, 167.0f } } }, 4, 19.0f },
                { "trumpet",        trumpetWay,  count (trumpetWay),  40, { { { 1030.0f, 159.0f }, { 1122.0f, 159.0f }, { 1214.0f, 159.0f }, {} } }, 3, 22.0f },
                { "horn",           hornWay,     count (hornWay),     26, { { { 880.0f, 232.0f }, { 952.0f, 262.0f }, { 1024.0f, 292.0f }, {} } }, 3, 26.0f },
                { "trombone",       tromboneWay, count (tromboneWay), 40, {}, 0, 0.0f },
                { "basstrombone",   tromboneWay, count (tromboneWay), 40, {}, 0, 0.0f },
                { "tuba",           tubaWay,     count (tubaWay),     62, { { { 760.0f, 116.0f }, { 848.0f, 116.0f }, { 936.0f, 116.0f }, { 1024.0f, 116.0f } } }, 4, 20.0f },
                { "contrabasstuba", tubaWay,     count (tubaWay),     62, { { { 760.0f, 116.0f }, { 848.0f, 116.0f }, { 936.0f, 116.0f }, { 1024.0f, 116.0f } } }, 4, 20.0f } } };
            return all;
        }
        constexpr float pictureWidth = 2272.0f, pictureHeight = 556.0f, slideFrom = 1560.0f, slideRoom = 540.0f;
        /** How far out the slide is for so many semitones: each position is a little further from the last. */
        float slideOut (float semitones) noexcept { return slideRoom * (std::exp2 (juce::jlimit (0.0f, 6.0f, semitones) / 12.0f) - 1.0f) / (std::exp2 (0.5f) - 1.0f); }
        float semitonesOut (float out) noexcept { return 12.0f * std::log2 (1.0f + juce::jlimit (0.0f, 1.0f, out / slideRoom) * (std::exp2 (0.5f) - 1.0f)); }

        juce::Image resource (const juce::String& name)
        {
            for (int i = 0; i < TonkoriCharonia::namedResourceListSize; ++i)
                if (name == TonkoriCharonia::originalFilenames[i]) { int n = 0; const auto* d = TonkoriCharonia::getNamedResource (TonkoriCharonia::namedResourceList[i], n); return juce::ImageFileFormat::loadFrom (d, (size_t) n); }
            return {};
        }
        struct Pictures { juce::Image body, slide; };
        const Pictures& pictures (int k)
        {
            static std::array<Pictures, ch::numBrass> all; auto& p = all[(size_t) k]; if (p.body.isValid()) return p;
            const juce::String name (drawn()[(size_t) k].file); p.body = played::masked (resource (name + ".jpg"), resource (name + "-mask.png"));
            if (drawn()[(size_t) k].slides()) p.slide = played::masked (resource (name + "-slide.jpg"), resource (name + "-slide-mask.png"));
            return p;
        }

        //==============================================================================
        class Stage : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Stage (Charonia& c) : brass (c), vblank (this, [this] { tick(); })
            {
                setOpaque (true); setComponentID ("charonia.stage"); setTooltip ("Press to play: higher up for a higher harmonic, further right for more valves or a longer slide. Drag a trombone's slide to slide");
            }

            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat(); g.fillAll (col::lane); const auto& d = drawn()[(size_t) kind()]; const auto& p = pictures (kind()); const float top = middle() - pictureHeight * 0.5f * scale();
                {
                    juce::Graphics::ScopedSaveState keep (g); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (p.body, { 0.0f, top, all.getWidth(), pictureHeight * scale() });
                    if (p.slide.isValid()) g.drawImage (p.slide, { out * scale(), top, all.getWidth(), pictureHeight * scale() });
                }
                if (shown.amount > 0.004f) wave (g, d);
                valves (g, d); words (g); g.setColour (col::line); g.drawRect (all, 1.0f);
            }

            void mouseMove (const juce::MouseEvent& e) override { const int n = press (e.position).note; setMouseCursor (n >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); if (n != over) { over = n; repaint(); } }
            void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
            void mouseDown (const juce::MouseEvent& e) override { const auto p = press (e.position); if (p.note >= 0) { pressed = p; brass.touchNote (p.note, 0.65, true); } }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (pressed.note < 0) return;
                const auto p = press (e.position);
                if (drawn()[(size_t) kind()].slides() && p.harmonic == pressed.harmonic) { brass.slideTouched (pressed.note, (double) (pressed.longer - p.exactly)); return; }
                // (the new note before the old one is let go: one breath)
                if (p.note >= 0 && p.note != pressed.note) { brass.touchNote (p.note, 0.6, true); brass.touchNote (pressed.note, 0.0, false); pressed = p; }
            }
            void mouseUp (const juce::MouseEvent&) override { if (pressed.note >= 0) brass.touchNote (pressed.note, 0.0, false); pressed = {}; }

        private:
            struct Seen { float note = 60.0f, amount = 0.0f, sway = 0.0f; int state = 0, kind = -1, recorded = -1, others = 0; };
            struct Press { int note = -1, harmonic = 0, longer = 0; float exactly = 0.0f; };
            Charonia& brass; juce::VBlankAttachment vblank; Seen shown; double then = 0.0, turn = 0.0; Press pressed; int over = -1; float out = 0.0f, madeOut = -1.0f; int madeKind = -1; played::Way way;

            int kind() const noexcept { return brass.instrumentNow() - brass.family.first; }
            const ch::Instrument& what() const noexcept { return ch::instrumentAt (brass.instrumentNow()); }
            float scale() const noexcept { return (float) getWidth() / pictureWidth; }
            float middle() const noexcept { return (float) getHeight() * 0.5f + 16.0f; }         // (the words are over it)
            juce::Point<float> toScreen (juce::Point<float> p) const noexcept { return { p.x * scale(), middle() + (p.y - pictureHeight * 0.5f) * scale() }; }

            /** The air's way, the slide where it is. */
            const played::Way& wayNow()
            {
                if (madeKind == kind() && std::abs (madeOut - out) < 0.5f) return way;
                const auto& d = drawn()[(size_t) kind()]; std::vector<juce::Point<float>> p (d.way, d.way + d.points); if (d.slides()) for (auto& q : p) if (q.x > slideFrom && q.y > 300.0f) q.x += out;
                way.make (p.data(), (int) p.size(), d.reach, 60.0f); madeKind = kind(); madeOut = out; return way;
            }

            void wave (juce::Graphics& g, const Drawn&)
            {
                const auto& w = wayNow(); const auto b = ch::blownAs (what(), shown.note); const float whole = w.length(); constexpr int n = 420;
                const float reach = std::pow (juce::jlimit (0.0f, 1.4f, shown.amount), 0.55f) * (1.0f + 0.10f * shown.sway), now = (float) std::cos (turn);
                juce::Path hull, line; std::array<juce::Point<float>, n + 1> back {};
                for (int i = 0; i <= n; ++i)
                {
                    // (pressed hardest at the lips, and free at the bell: its nth harmonic has n loops, the first of them half of one)
                    const float x = (float) i / (float) n; const auto [p, across, room] = w.along (whole * x); const float a = (float) std::cos (juce::MathConstants<double>::pi * (b.harmonic - 0.5) * x) * reach * room; const auto up = toScreen (p - across * std::abs (a)), at = toScreen (p - across * (a * now)); back[(size_t) i] = toScreen (p + across * std::abs (a));
                    if (i == 0) { hull.startNewSubPath (up); line.startNewSubPath (at); } else { hull.lineTo (up); line.lineTo (at); }
                }
                for (int i = n; i >= 0; --i) hull.lineTo (back[(size_t) i]);
                hull.closeSubPath(); const auto c = miniui::roleColour (1); const float in = std::min (1.0f, shown.amount * 6.0f);
                g.setColour (c.withAlpha (0.20f * in)); g.fillPath (hull); g.setColour (c.withAlpha (0.70f * in)); g.strokePath (hull, juce::PathStrokeType (1.0f)); g.setColour (c.brighter (0.6f).withAlpha (0.95f * in)); g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
            }

            /** Which valves are down for so many semitones: the second is one, the first two, the third three, and the fourth five. */
            static int down (int longer, int numValves) noexcept
            {
                static constexpr int three[] { 0, 2, 1, 3, 6, 5, 7 }; if (longer <= 6) return three[longer];
                return numValves == 4 ? (longer == 7 ? 8 | 1 : (longer == 8 ? 8 | 3 : (longer == 9 ? 8 | 6 : (longer == 10 ? 8 | 5 : 8 | 7)))) : 7;
            }
            void valves (juce::Graphics& g, const Drawn& d)
            {
                if (d.slides() || shown.amount < 0.02f || shown.state == 0) return;
                const int which = down (ch::blownAs (what(), shown.note).longer, d.numValves); const auto c = miniui::roleColour (1);
                for (int i = 0; i < d.numValves; ++i) if (which & (1 << i))
                {
                    const auto p = toScreen (d.valves[(size_t) i]); const float r = d.valveSize * scale() * 1.15f; const auto e = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p);
                    g.setColour (c.withAlpha (0.85f)); g.fillEllipse (e); g.setColour (juce::Colours::white); g.drawEllipse (e, 1.3f); g.setFont (font (10.5f, true)); g.drawText (juce::String (i + 1), e, juce::Justification::centred);
                }
            }

            static juce::String nameOf (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }
            juce::String howWords (double pitch) const
            {
                static const char* const order[] { "", "pedal note", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th", "9th", "10th", "11th", "12th", "13th", "14th", "15th", "16th", "17th", "18th", "19th", "20th", "21st", "22nd", "23rd", "24th" };
                static const char* const place[] { "1st", "2nd", "3rd", "4th", "5th", "6th", "7th" }; const auto b = ch::blownAs (what(), pitch); juce::String s (order[b.harmonic]); if (b.harmonic > 1) s << " harmonic"; const auto& d = drawn()[(size_t) kind()];
                if (d.slides()) return s + ", " + (b.longer > 6 ? juce::String ("by the longer tube of the valve") : juce::String (place[b.longer]) + " position");
                const int which = down (b.longer, d.numValves); if (which == 0) return s + ", no valve";
                juce::StringArray on; for (int i = 0; i < 4; ++i) if (which & (1 << i)) on.add (juce::String (i + 1));
                return s + (on.size() == 1 ? ", valve " : ", valves ") + (on.size() == 1 ? on[0] : on.joinIntoString (", ", 0, on.size() - 1) + " and " + on[on.size() - 1]);
            }
            void words (juce::Graphics& g)
            {
                static const char* const marks[] { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" }; auto r = getLocalBounds().reduced (16, 10).removeFromTop (44); const auto ink = col::text, faint = col::textDim; if (kind() == 2) r = r.withTrimmedLeft (r.getWidth() * 58 / 100);       // (the horn's mouthpiece is where the words are for the others)
                const int note = shown.recorded >= 0 ? shown.recorded : (shown.state > 0 ? juce::roundToInt (shown.note) : -1);
                if (note < 0)
                {
                    g.setColour (faint); g.setFont (font (12.0f)); if (over >= 0) { g.drawText (nameOf (over) + ", " + howWords (over), r, juce::Justification::topLeft); return; }
                    g.drawText (what().recorded ? juce::String ("Recorded") : "Made from the recorded " + juce::String (ch::boreNames[what().bore]).toLowerCase() + ", " + (what().shift < 0 ? "shorter" : "longer"), r, juce::Justification::topLeft); return;
                }
                const auto big = font (26.0f, true); g.setColour (ink); g.setFont (big); g.drawText (nameOf (note), r.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (big, nameOf (note))) + 14), juce::Justification::centredLeft);
                const double u = brass.shown.dynamics.load(); const int mark = u < -0.25 ? 0 : u < 0.2 ? 1 : u < 0.62 ? 2 : u < 0.98 ? 3 : u < 1.38 ? 4 : u < 1.78 ? 5 : u < 2.12 ? 6 : 7;
                g.setColour (faint); g.setFont (font (12.0f)); const auto top = r.removeFromTop (22);
                g.drawText (shown.recorded >= 0 ? juce::String ("a recorded note") : howWords (std::round (shown.note)), top, juce::Justification::bottomLeft); juce::String second (marks[mark]);
                if (shown.others > 1) { second << ", with"; int said = 0; for (auto& e : brass.shown.each) if (const int k = e.load(); k >= 0 && k != note && said < 8) { second << " " << nameOf (k); ++said; } if (said == 0) second = marks[mark]; }
                g.drawText (second, r, juce::Justification::topLeft);
            }

            /** What a press there plays. Up the picture the harmonics, across it the valves; on a trombone the slide, where it is drawn. */
            Press press (juce::Point<float> p) const noexcept
            {
                static constexpr int harmonics[] { 2, 3, 4, 5, 6, 8, 9, 10, 12, 15, 16 }; const auto& w = what(); int most = 1; while (most < (int) std::size (harmonics) && w.pedal + 12.0 * std::log2 ((double) harmonics[most]) <= w.highest + 1.0) ++most;
                const float top = 58.0f, bottom = (float) getHeight() - 14.0f; if (p.y < top || p.y > bottom || p.x < 20.0f || p.x > (float) getWidth() - 20.0f) return {};
                Press q; q.harmonic = harmonics[juce::jlimit (0, most - 1, (int) ((bottom - p.y) / (bottom - top) * (float) most))]; const auto& d = drawn()[(size_t) kind()];
                if (d.slides()) q.exactly = semitonesOut (p.x / scale() - 1665.0f); else q.exactly = juce::jlimit (0.0f, 6.0f, (p.x - 20.0f) / ((float) getWidth() - 40.0f) * 7.0f - 0.5f);
                q.longer = juce::roundToInt (q.exactly); const int n = juce::roundToInt (w.pedal + 12.0 * std::log2 ((double) q.harmonic)) - q.longer; q.note = n >= w.lowest - 1 && n <= w.highest + 3 ? n : -1; return q;
            }

            void tick()
            {
                const double t = juce::Time::getMillisecondCounterHiRes() * 0.001; const float dt = (float) juce::jlimit (0.0, 0.1, t - then); then = t;
                const auto& q = brass.shown; Seen s = shown; s.state = q.state.load(); s.kind = kind(); s.recorded = q.recorded.load() > 0 ? q.recordedNote.load() : -1; s.others = 0; for (auto& e : q.each) s.others += e.load() >= 0;
                const bool other = s.kind != shown.kind, on = s.state > 0; if (on) s.note = q.note.load(); if (other) s.amount = 0.0f;
                const float to = on ? q.loud.load() * 1.1f : 0.0f; s.amount += (to - s.amount) * (1.0f - std::exp (-dt * (to > s.amount ? 40.0f : 14.0f))); if (s.amount < 0.004f && ! on) s.amount = 0.0f; s.sway = q.sway.load();
                // the slide goes where the note is, and stays there
                float where = out; if (drawn()[(size_t) s.kind].slides() && (on || s.recorded >= 0)) { const auto& w = ch::instrumentAt (brass.instrumentNow()); const double pitch = on ? (double) s.note : (double) s.recorded; const auto b = ch::blownAs (w, pitch); where = slideOut (b.longer > 6 ? (float) (b.longer - 6) : (float) juce::jlimit (0.0, 6.0, w.pedal + 12.0 * std::log2 ((double) b.harmonic) - pitch)); } else if (other) where = 0.0f;
                const float was = out; out = other ? where : out + (where - out) * (1.0f - std::exp (-dt * 34.0f));
                turn += dt * juce::MathConstants<double>::twoPi * 1.6; if (turn > juce::MathConstants<double>::twoPi) turn -= juce::MathConstants<double>::twoPi;
                const bool moves = s.amount > 0.0f || shown.amount > 0.0f || other || s.recorded != shown.recorded || s.state != shown.state || s.others != shown.others || std::abs (out - was) > 0.2f; shown = s; if (moves) repaint();
            }
        };

        //==============================================================================
        class Panel : public played::Sections, private juce::Timer
        {
        public:
            explicit Panel (Charonia& c) : Sections (c, "charonia."), brass (c),
                recordings ("charonia", [&c] { return ch::instrumentAt (c.instrumentNow()).bore; }, [&c] { return c.playsFull(); }, [] (ch::Bore b) { return juce::String (ch::boreNames[b]).toLowerCase(); }, "A take of every note at every loudness, and every short note"), stage (c)
            {
                addAndMakeVisible (recordings); addAndMakeVisible (stage);
                for (int k = 0; k < ch::numBrass; ++k) { auto* b = kinds.add (new played::Pick (ch::instruments[c.family.first + k].name, {})); b->setComponentID ("charonia.kind." + juce::String (k)); b->onClick = [this, k] { put ("instrument", (float) k); refresh(); }; addAndMakeVisible (b); }
                for (int a = 0; a < WindFamily::ways; ++a) { auto* b = arts.add (new played::Pick (c.family.names[(size_t) a], "-")); b->setComponentID ("charonia.art." + juce::String (a)); b->onClick = [this, a] { brass.choose (a); refresh(); }; addAndMakeVisible (b); }

                const auto how = miniui::roleColour (0), lips = miniui::roleColour (1), mouth = miniui::roleColour (2), rest = col::text;
                auto& play = section ("Play");
                knob (play, "dyn", "Dynamics", "How loud, and how the sound opens: by touch until this, the wheel (CC 1) or a breath controller (CC 2) is moved", how); knob (play, "vib", "Vibrato", "How wide, next to how this instrument is usually played; channel pressure adds to it (CC 21)", how);
                knob (play, "edge", "Edge", "The brassy sound of a harder breath, or a covered one, at the same loudness (CC 74)", how); knob (play, "expr", "Expression", "The level alone, for a phrase (CC 11)", how); choice (play, "dynFrom", "What sets the dynamics"); choice (play, "mute", "What stands in the bell");
                auto& hand = section ("Lips and hand");
                knob (hand, "vibRate", "Speed", "How fast the vibrato is, next to what is usual", lips); knob (hand, "vibDelay", "Onset", "How long the note waits for its vibrato", lips); knob (hand, "slides", "Slides", "How readily a softly slurred note is slid to (CC 5)", lips);
                knob (hand, "slur", "Slur", "How fast a slur is", lips); knob (hand, "inton", "Drift", "How far from the note it begins before it is heard and put right", lips); knob (hand, "trillRate", "Trill", "How fast a lip trill is", lips);
                choice (hand, "trillInt", "The note a trill goes to"); toggle (hand, "vibAuto", "Swells", "The vibrato is wider when it is louder");
                auto& people = section ("Players");
                knob (people, "players", "Players", "One, or up to four on every note, each with an instrument and a sense of time of their own", rest); knob (people, "loose", "Loose", "How far apart they come in", rest); knob (people, "width", "Width", "How wide they sit", rest);
                choice (people, "chords", "One line, a note at a time; or a player for each note of a chord");
                auto& room = section ("Room");
                knob (room, "close", "Near", "The pair a metre from the instrument", rest); knob (room, "tree", "Tree", "The pair over the conductor", rest); knob (room, "wide", "Wide", "The pair far to each side", rest); knob (room, "far", "Far", "The pair at the back of the room", rest);
                toggle (room, "reverb", "Reverb", "Off: the instrument alone, for a room of your own"); choice (room, "room", "Where it is played");
                auto& air = section ("Breath and tongue");
                knob (air, "phrase", "Phrase", "How much a note swells as it begins, and eases", mouth); knob (air, "swell", "Swell", "How long a Swell takes from soft to loud", mouth); knob (air, "tongue", "Tongue", "How hard the tongue is on the lips", mouth); knob (air, "attack", "Attack", "How fast a note speaks", mouth); knob (air, "breath", "Breath", "How much of the breath itself is heard", mouth);
                knob (air, "release", "Release", "How long a note takes to die when the breath stops", mouth); knob (air, "tight", "Tight", "How much of a staccato's beginning is passed over, to be on time", mouth); knob (air, "flutRate", "Flutter", "How fast the tongue flutters", mouth); knob (air, "tongRate", "Double", "How fast double tongue goes", mouth);
                auto& tube = section ("Instrument");
                knob (tube, "tone", "Tone", "Darker, or brighter", rest); knob (tube, "size", "Bore", "A smaller instrument than this, or a larger one, at the same pitch", rest); knob (tube, "human", "Human", "How much a note varies from the last, as the recorded ones do", rest);
                knob (tube, "tune", "Tuning", "What A is, in hertz", rest); knob (tube, "transp", "Transpose", "In semitones", rest);
                auto& keys = section ("Keys");
                knob (keys, "velCurve", "Touch", "Under 1 a light touch is loud, over 1 a heavy one is soft", rest); knob (keys, "bendRange", "Bend", "How far the pitch wheel goes", rest); toggle (keys, "keys", "Switches", "Fourteen keys outside the instrument's range choose the articulation"); toggle (keys, "mpe", "MPE", "A keyboard whose every finger bends on its own");
                refresh(); startTimerHz (15);
            }

            void paint (juce::Graphics& g) override { g.fillAll (col::bg); }

            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 10); auto top = r.removeFromTop (28); int k = 0;
                for (auto* b : kinds) { static constexpr int wide[ch::numBrass] { 106, 68, 50, 80, 106, 50, 116 }; b->setBounds (top.removeFromLeft (wide[k++])); top.removeFromLeft (4); }
                top.removeFromLeft (8); recordings.setBounds (top); r.removeFromTop (8);
                stage.setBounds (r.removeFromTop (278)); r.removeFromTop (8);
                auto row = r.removeFromTop (44); const int gap = 4, n = arts.size(); float at = (float) row.getX(); const float w = ((float) row.getWidth() - (float) (gap * (n - 1))) / (float) n; for (auto* b : arts) { b->setBounds (juce::Rectangle<float> (at, (float) row.getY(), w, (float) row.getHeight()).toNearestInt()); at += w + (float) gap; } r.removeFromTop (8);
                const int height = (r.getHeight() - 8) / 2; auto upper = r.removeFromTop (height); r.removeFromTop (8); auto lower = r.removeFromTop (height);
                share (upper, { 0, 1, 2, 3 }, { 4.6f, 6.0f, 3.2f, 4.2f }); share (lower, { 4, 5, 6 }, { 9.6f, 5.2f, 2.5f });
            }

        private:
            Charonia& brass; played::Recordings<ch::Workshop, ch::Bore> recordings; Stage stage; juce::OwnedArray<played::Pick> kinds, arts; int switchesFrom = -1;

            void refresh()
            {
                const int k = brass.instrumentNow(), a = brass.articulationNow(), from = brass.raw ("keys") > 0.5f ? Donax::firstSwitch (k) : 0;
                for (int i = 0; i < kinds.size(); ++i) kinds[i]->setToggleState (i == k - brass.family.first, juce::dontSendNotification);
                for (int i = 0; i < arts.size(); ++i) arts[i]->setToggleState (i == a, juce::dontSendNotification);
                if (from != switchesFrom) { switchesFrom = from; for (int i = 0; i < arts.size(); ++i) arts[i]->say (from > 0 ? juce::MidiMessage::getMidiNoteName (from + i, true, true, 4) : juce::String ("-")); }
            }
            void timerCallback() override { refresh(); }
        };
    }

    std::unique_ptr<juce::Component> Charonia::createPanel() { return std::make_unique<Panel> (*this); }
}

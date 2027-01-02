#include "Donax.h"
#include "Miniature.h"
#include "PlayedPanel.h"
#include "TonkoriDonax.h"

/*  Donax' window: one screen, no pages. At the top which of the nine it is, and whether it plays the small set or the full
    recordings; the instrument itself, with the wave that stands in it: it ends at the first open hole, and has as many loops as
    the register has. Press on the tube to play the note whose hole that is, above it for the octave, or the twelfth, over it;
    drag along it to slur. Under it the fourteen articulations with their keys, then every control by what it belongs to. */

namespace tonkori::fx
{
    namespace
    {
        namespace ch = winds;
        namespace col = tonkori::ui::colours;
        using ui::font;

        /** How the air stands in it: open at both ends, a cone closed at the reed, or a cylinder closed at the reed. */
        enum class Air { open, cone, closed };
        /** An instrument in its picture, 2272 by 556: the way the air takes from the lips to the bell; where the hole for its lowest fingering is;
            how many semitones the first register has; how far the wave may reach to either side. */
        struct Drawn
        {
            const char* file; Air air; int low, span; double mouth, end, reach; bool holes;         // (holes: each is in the picture where it is in the air)
            std::array<juce::Point<float>, 10> way; int points;
        };
        const std::array<Drawn, ch::numInstruments>& drawn()
        {
            static const std::array<Drawn, ch::numInstruments> all { {
                { "piccolo",       Air::open,   62, 11, 470, 1830, 84, true,  { { { 470, 278 }, { 1830, 278 } } }, 2 },
                { "flute",         Air::open,   59, 14, 330, 2212, 84, true,  { { { 330, 278 }, { 2212, 278 } } }, 2 },
                { "altoflute",     Air::open,   59, 14, 380, 2230, 88, true,  { { { 380, 278 }, { 2230, 278 } } }, 2 },
                { "oboe",          Air::cone,   58, 15,  92, 2196, 84, true,  { { { 24, 278 }, { 2196, 278 } } }, 2 },
                { "coranglais",    Air::cone,   58, 15, 210, 2196, 84, true,  { { { 22, 186 }, { 170, 186 }, { 250, 216 }, { 330, 256 }, { 420, 278 }, { 2196, 278 } } }, 6 },
                { "clarinet",      Air::closed, 50, 18,  70, 2196, 92, true,  { { { 24, 278 }, { 2196, 278 } } }, 2 },
                { "bassclarinet",  Air::closed, 50, 18, 210, 2102, 92, true,  { { { 24, 174 }, { 210, 174 }, { 290, 212 }, { 330, 252 }, { 420, 278 }, { 1876, 278 }, { 2036, 264 }, { 2092, 218 }, { 2102, 158 } } }, 9 },
                { "bassoon",       Air::cone,   34, 19,   0,    0, 46, false, { { { 18, 159 }, { 150, 152 }, { 240, 182 }, { 300, 258 }, { 372, 304 }, { 2166, 304 }, { 2186, 272 }, { 2166, 240 }, { 306, 240 } } }, 9 },
                { "contrabassoon", Air::cone,   34, 19,   0,    0, 46, false, { { { 18, 159 }, { 150, 152 }, { 240, 182 }, { 300, 258 }, { 372, 304 }, { 2166, 304 }, { 2186, 272 }, { 2166, 240 }, { 306, 240 } } }, 9 } } };
            return all;
        }
        constexpr float pictureWidth = 2272.0f, pictureHeight = 556.0f;

        juce::Image resource (const juce::String& name)
        {
            for (int i = 0; i < TonkoriDonax::namedResourceListSize; ++i)
                if (name == TonkoriDonax::originalFilenames[i]) { int n = 0; const auto* d = TonkoriDonax::getNamedResource (TonkoriDonax::namedResourceList[i], n); return juce::ImageFileFormat::loadFrom (d, (size_t) n); }
            return {};
        }
        const juce::Image& picture (int k)
        {
            static std::array<juce::Image, ch::numInstruments> all; auto& p = all[(size_t) k];
            if (! p.isValid()) { const juce::String name (drawn()[(size_t) k].file); p = played::masked (resource (name + ".jpg"), resource (name + "-mask.png")); }
            return p;
        }

        //==============================================================================
        class Stage : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            explicit Stage (Donax& d) : donax (d), vblank (this, [this] { tick(); })
            {
                setOpaque (true); setComponentID ("donax.stage"); setTooltip ("Press on the tube to play the note of that hole, over it for the next register; drag along it to slur");
            }

            void paint (juce::Graphics& g) override
            {
                const auto all = getLocalBounds().toFloat(); g.fillAll (col::lane); const auto& d = drawn()[(size_t) donax.instrumentNow()];
                { juce::Graphics::ScopedSaveState keep (g); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (picture (donax.instrumentNow()), { 0.0f, middle() - pictureHeight * 0.5f * scale(), all.getWidth(), pictureHeight * scale() }); }
                if (shown.amount > 0.004f) wave (g, d);
                words (g, d); g.setColour (col::line); g.drawRect (all, 1.0f);
            }

            void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (noteAt (e.position) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
            void mouseDown (const juce::MouseEvent& e) override { if (const int n = noteAt (e.position); n >= 0) { pressed = n; donax.touchNote (n, 0.65, true); } }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                // (the new note before the old one is let go: one breath)
                if (const int n = noteAt (e.position); pressed >= 0 && n >= 0 && n != pressed) { donax.touchNote (n, 0.6, true); donax.touchNote (pressed, 0.0, false); pressed = n; }
            }
            void mouseUp (const juce::MouseEvent&) override { if (pressed >= 0) donax.touchNote (pressed, 0.0, false); pressed = -1; }

        private:
            struct Seen { float note = 69.0f, amount = 0.0f, sway = 0.0f; int state = 0, kind = -1, recorded = -1, others = 0; };
            Donax& donax; juce::VBlankAttachment vblank; Seen shown; double then = 0.0, turn = 0.0; int pressed = -1; juce::String lastWords;

            float scale() const noexcept { return (float) getWidth() / pictureWidth; }
            float middle() const noexcept { return (float) getHeight() * 0.5f + 16.0f; }         // (the words are over it)
            juce::Point<float> toScreen (juce::Point<float> p) const noexcept { return { p.x * scale(), middle() + (p.y - pictureHeight * 0.5f) * scale() }; }

            /** Which fingering of the first register a note takes, and which of its harmonics it is. */
            struct Fingered { double at = 60.0; int harmonic = 1; };
            static Fingered fingered (const Drawn& d, double finger) noexcept
            {
                for (int h = 1; h < 12; h += d.air == Air::closed ? 2 : 1) if (const double at = finger - 12.0 * std::log2 ((double) h); at <= d.low + d.span + 0.5) return { std::max ((double) d.low, at), h };
                return { (double) d.low, 1 };
            }
            /** The way the air takes, in steps of four: where, which way is across it, and how far the wave may reach there. */
            struct Way { std::vector<juce::Point<float>> at, across; std::vector<float> room; float length() const noexcept { return (float) (at.size() - 1) * step; } static constexpr float step = 4.0f; };
            static const Way& wayOf (const Drawn& d)
            {
                static std::array<Way, ch::numInstruments> all; auto& w = all[(size_t) (&d - drawn().data())]; if (! w.at.empty()) return w;
                juce::Path p; p.startNewSubPath (d.way[0]); for (int i = 1; i < d.points; ++i) p.lineTo (d.way[(size_t) i]);
                if (d.points > 2) p = p.createPathWithRoundedCorners (70.0f);
                const float l = p.getLength(); const int n = (int) (l / Way::step); for (int i = 0; i <= n; ++i) w.at.push_back (p.getPointAlongPath ((float) i * Way::step));
                auto point = [&w, n] (int i) { return w.at[(size_t) juce::jlimit (0, n, i)]; };
                for (int i = 0; i <= n; ++i) { const auto u = point (i + 6) - point (i - 6); w.across.push_back (juce::Point<float> (-u.y, u.x) / std::max (1.0f, u.getDistanceFromOrigin())); }
                // where it turns, no further than the turn leaves room for; and by steps on either side
                std::vector<float> tight; for (int i = 0; i <= n; ++i) { const auto a = w.across[(size_t) juce::jmax (0, i - 4)], b = w.across[(size_t) juce::jmin (n, i + 4)]; tight.push_back (std::min ((float) d.reach, 0.8f * 8.0f * Way::step / std::max (1.0e-3f, a.getDistanceFrom (b)))); }
                for (int i = 0; i <= n; ++i) { float least = 1.0e6f; for (int k = -24; k <= 24; ++k) least = std::min (least, tight[(size_t) juce::jlimit (0, n, i + k)] + (float) std::abs (k) * 1.6f); w.room.push_back (std::min (least, (float) d.reach)); }
                return w;
            }
            struct Spot { juce::Point<float> at, across; float room; };
            static Spot along (const Drawn& d, float s)
            {
                const auto& w = wayOf (d); const float x = juce::jlimit (0.0f, (float) w.at.size() - 1.001f, s / Way::step); const auto i = (size_t) x; const float f = x - (float) i;
                return { w.at[i] + (w.at[i + 1] - w.at[i]) * f, w.across[i] + (w.across[i + 1] - w.across[i]) * f, w.room[i] + (w.room[i + 1] - w.room[i]) * f };
            }
            /** How far along the air the hole for a fingering of the first register is. */
            static float holeOf (const Drawn& d, double at)
            {
                const auto& w = wayOf (d); const double part = std::exp2 (-(at - d.low) / 12.0); if (! d.holes) return (float) (w.length() * part);
                const float x = (float) (d.mouth + (d.end - d.mouth) * part); for (size_t i = 1; i < w.at.size(); ++i) if (w.at[i].x >= x) return ((float) i - (w.at[i].x - x) / std::max (0.01f, w.at[i].x - w.at[i - 1].x)) * Way::step;
                return w.length();
            }

            void wave (juce::Graphics& g, const Drawn& d)
            {
                const auto& what = ch::instrumentAt (donax.instrumentNow()); const auto f = fingered (d, shown.note + what.shift); const float to = holeOf (d, f.at);
                constexpr int n = 260; std::array<float, n + 1> shape {}; float most = 1.0e-6f;
                for (int i = 0; i <= n; ++i)
                {
                    const double x = (double) i / n; double y = 0.0;
                    if (d.air == Air::open) y = std::sin (juce::MathConstants<double>::pi * f.harmonic * x);
                    else if (d.air == Air::closed) y = std::cos (juce::MathConstants<double>::halfPi * f.harmonic * x);
                    else { const double r = (x + 0.10) / 1.10; y = std::sin (juce::MathConstants<double>::pi * f.harmonic * r) / std::pow (r, 0.7); }        // (a cone is narrow at the reed: there the pressure is highest)
                    shape[(size_t) i] = (float) y; most = std::max (most, std::abs ((float) y));
                }
                const float reach = std::pow (juce::jlimit (0.0f, 1.4f, shown.amount), 0.55f) * (1.0f + 0.10f * shown.sway), now = (float) std::cos (turn);
                juce::Path hull, line; std::array<juce::Point<float>, n + 1> back {};
                for (int i = 0; i <= n; ++i)
                {
                    const auto [p, across, room] = along (d, to * (float) i / (float) n); const float a = shape[(size_t) i] / most * reach * room; const auto up = toScreen (p - across * std::abs (a)), at = toScreen (p - across * (a * now)); back[(size_t) i] = toScreen (p + across * std::abs (a));
                    if (i == 0) { hull.startNewSubPath (up); line.startNewSubPath (at); } else { hull.lineTo (up); line.lineTo (at); }
                }
                for (int i = n; i >= 0; --i) hull.lineTo (back[(size_t) i]);
                hull.closeSubPath(); const auto c = miniui::roleColour (1); const float in = std::min (1.0f, shown.amount * 6.0f);
                g.setColour (c.withAlpha (0.20f * in)); g.fillPath (hull); g.setColour (c.withAlpha (0.55f * in)); g.strokePath (hull, juce::PathStrokeType (1.0f)); g.setColour (c.brighter (0.5f).withAlpha (0.95f * in)); g.strokePath (line, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
                // the holes that are closed, and the one that is open: there the air ends
                if (d.holes) for (int k = d.low + 1; k <= d.low + d.span; ++k) if (const float s = holeOf (d, k); s < to - 6.0f) { const auto p = toScreen (along (d, s).at); g.setColour (c.withAlpha (0.9f * in)); g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (p)); }
                const auto p = toScreen (along (d, to).at); g.setColour (c.withAlpha (in)); g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (p)); g.setColour (juce::Colours::white.withAlpha (in)); g.drawEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (p), 1.3f);
            }

            static juce::String nameOf (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }
            juce::String registerWords (const Drawn& d) const
            {
                static const char* const order[] { "", "first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth", "eleventh" };
                const auto& what = ch::instrumentAt (donax.instrumentNow()); const auto f = fingered (d, std::round (shown.note) + what.shift); const int finger = juce::roundToInt (f.at);
                const auto name = what.shift != 0 ? "fingered as " + nameOf (finger) : juce::String (f.harmonic == 1 ? "first register" : "fingered as " + nameOf (finger));
                return f.harmonic == 1 ? name : name + ", its " + order[f.harmonic] + " harmonic";
            }
            void words (juce::Graphics& g, const Drawn& d)
            {
                static const char* const marks[] { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" }; auto r = getLocalBounds().reduced (16, 10).removeFromTop (44); const auto ink = col::text, faint = col::textDim;
                const int note = shown.recorded >= 0 ? shown.recorded : (shown.state > 0 ? juce::roundToInt (shown.note) : -1);
                if (note < 0) { g.setColour (faint); g.setFont (font (12.0f)); g.drawText (ch::instrumentAt (donax.instrumentNow()).recorded ? juce::String ("Recorded") : "Made from the recorded " + juce::String (ch::boreNames[ch::instrumentAt (donax.instrumentNow()).bore]).toLowerCase() + ", " + (ch::instrumentAt (donax.instrumentNow()).shift < 0 ? "shorter" : "longer"), r, juce::Justification::topLeft); return; }
                const auto big = font (26.0f, true); g.setColour (ink); g.setFont (big); g.drawText (nameOf (note), r.removeFromLeft (juce::roundToInt (juce::GlyphArrangement::getStringWidth (big, nameOf (note))) + 14), juce::Justification::centredLeft);
                const double u = donax.shown.dynamics.load(); const int mark = u < -0.25 ? 0 : u < 0.2 ? 1 : u < 0.62 ? 2 : u < 0.98 ? 3 : u < 1.38 ? 4 : u < 1.78 ? 5 : u < 2.12 ? 6 : 7;
                g.setColour (faint); g.setFont (font (12.0f)); const auto top = r.removeFromTop (22);
                g.drawText (shown.recorded >= 0 ? juce::String ("a recorded note") : registerWords (d), top, juce::Justification::bottomLeft); juce::String second (marks[mark]);
                if (shown.others > 1) { second << ", with"; int said = 0; for (auto& e : donax.shown.each) if (const int k = e.load(); k >= 0 && k != note && said < 8) { second << " " << nameOf (k); ++said; } if (said == 0) second = marks[mark]; }
                g.drawText (second, r, juce::Justification::topLeft);
            }

            /** The note of the hole under the mouse; over the tube, the next register's. */
            int noteAt (juce::Point<float> p) const
            {
                const auto& d = drawn()[(size_t) donax.instrumentNow()]; const auto& what = ch::instrumentAt (donax.instrumentNow()); const float whole = wayOf (d).length(); double near = 1.0e9; float s = 0.0f;
                for (int i = 0; i <= 400; ++i) if (const double far = toScreen (along (d, whole * (float) i / 400.0f).at).getDistanceFrom (p); far < near) { near = far; s = whole * (float) i / 400.0f; }
                const auto on = toScreen (along (d, s).at); const float over = on.y - p.y; if (over < -26.0f || over > 104.0f) return -1;
                int best = d.low; double least = 1.0e9; for (int k = d.low; k <= d.low + d.span; ++k) if (const double far = std::abs (holeOf (d, k) - s); far < least) { least = far; best = k; }
                if (s < holeOf (d, d.low + d.span) * 0.82f) return -1;
                const int step = d.holes ? (over < 26.0f ? 0 : over < 62.0f ? 1 : 2) : (over < 30.0f ? 0 : 1), harmonic = d.air == Air::closed ? 1 + 2 * step : 1 + step;
                const int n = juce::roundToInt (best + 12.0 * std::log2 ((double) harmonic)) - what.shift; return n >= what.lowest - 1 && n <= what.highest + 3 ? n : -1;
            }

            void tick()
            {
                const double t = juce::Time::getMillisecondCounterHiRes() * 0.001; const float dt = (float) juce::jlimit (0.0, 0.1, t - then); then = t;
                const auto& q = donax.shown; Seen s = shown; s.state = q.state.load(); s.kind = donax.instrumentNow(); s.recorded = q.recorded.load() > 0 ? q.recordedNote.load() : -1; s.others = 0; for (auto& e : q.each) s.others += e.load() >= 0;
                const bool other = s.kind != shown.kind, on = s.state > 0; if (on) s.note = q.note.load(); if (other) s.amount = 0.0f;
                const float to = on ? q.loud.load() * 1.1f : 0.0f; s.amount += (to - s.amount) * (1.0f - std::exp (-dt * (to > s.amount ? 40.0f : 14.0f))); if (s.amount < 0.004f && ! on) s.amount = 0.0f; s.sway = q.sway.load();
                turn += dt * juce::MathConstants<double>::twoPi * 1.6; if (turn > juce::MathConstants<double>::twoPi) turn -= juce::MathConstants<double>::twoPi;
                const bool moves = s.amount > 0.0f || shown.amount > 0.0f || other || s.recorded != shown.recorded || s.state != shown.state || s.others != shown.others; shown = s; if (moves) repaint();
            }
        };

        //==============================================================================
        class Panel : public played::Sections, private juce::Timer
        {
        public:
            explicit Panel (Donax& d) : Sections (d, "donax."), donax (d),
                recordings ("donax", [&d] { return ch::instrumentAt (d.instrumentNow()).bore; }, [&d] { return d.playsFull(); }, [] (ch::Bore b) { return juce::String (ch::boreNames[b]).toLowerCase(); }, "A take of every key at every loudness, and every short note"), stage (d)
            {
                addAndMakeVisible (recordings); addAndMakeVisible (stage);
                for (int k = 0; k < ch::numInstruments; ++k) { auto* b = kinds.add (new played::Pick (ch::instruments[k].name, {})); b->setComponentID ("donax.kind." + juce::String (k)); b->onClick = [this, k] { put ("instrument", (float) k); refresh(); }; addAndMakeVisible (b); }
                for (int a = 0; a < ch::articulations; ++a) { auto* b = arts.add (new played::Pick (Donax::articulationNames()[(size_t) a], "-")); b->setComponentID ("donax.art." + juce::String (a)); b->onClick = [this, a] { donax.choose (a); refresh(); }; addAndMakeVisible (b); }

                const auto how = miniui::roleColour (0), fingers = miniui::roleColour (1), mouth = miniui::roleColour (2), rest = col::text;
                auto& play = section ("Play");
                knob (play, "dyn", "Dynamics", "How loud, and how the sound opens: by touch until this, the wheel (CC 1) or a breath controller (CC 2) is moved", how); knob (play, "vib", "Vibrato", "How wide, next to how this instrument is usually played; channel pressure adds to it (CC 21)", how);
                knob (play, "edge", "Edge", "The sound of a harder breath, or of a covered one, at the same loudness (CC 74)", how); knob (play, "expr", "Expression", "The level alone, for a phrase (CC 11)", how); choice (play, "dynFrom", "What sets the dynamics");
                auto& hand = section ("Vibrato and fingers");
                knob (hand, "vibRate", "Speed", "How fast the vibrato is, next to what is usual", fingers); knob (hand, "vibDelay", "Onset", "How long the note waits for its vibrato", fingers); knob (hand, "slides", "Slides", "How readily a softly slurred note is slid to (CC 5)", fingers);
                knob (hand, "slur", "Slur", "How fast the fingers change in a slur", fingers); knob (hand, "inton", "Drift", "How far from the note it begins before it is heard and put right", fingers); knob (hand, "trillRate", "Trill", "How fast a trill or a bisbigliando is", fingers);
                choice (hand, "trillInt", "The note a trill goes to"); toggle (hand, "vibAuto", "Swells", "The vibrato is wider when it is louder");
                auto& people = section ("Players");
                knob (people, "players", "Players", "One, or up to four on every note, each with an instrument and a sense of time of their own", rest); knob (people, "loose", "Loose", "How far apart they come in", rest); knob (people, "width", "Width", "How wide they sit", rest);
                choice (people, "chords", "One line, a note at a time; or a player for each note of a chord");
                auto& room = section ("Room");
                knob (room, "close", "Near", "The pair a metre from the instrument", rest); knob (room, "tree", "Tree", "The pair over the conductor", rest); knob (room, "wide", "Wide", "The pair far to each side", rest); knob (room, "far", "Far", "The pair at the back of the room", rest);
                toggle (room, "reverb", "Reverb", "Off: the instrument alone, for a room of your own"); choice (room, "room", "Where it is played");
                auto& air = section ("Breath and tongue");
                knob (air, "phrase", "Phrase", "How much a note swells as it begins, and eases", mouth); knob (air, "tongue", "Tongue", "How hard the tongue is on the reed or the lips", mouth); knob (air, "attack", "Attack", "How fast a note speaks", mouth); knob (air, "breath", "Breath", "How much of the breath itself is heard", mouth);
                knob (air, "release", "Release", "How long a note takes to die when the breath stops", mouth); knob (air, "tight", "Tight", "How much of a staccato's beginning is passed over, to be on time", mouth); knob (air, "flutRate", "Flutter", "How fast the tongue flutters", mouth); knob (air, "tongRate", "Double", "How fast double tongue goes", mouth);
                auto& wood = section ("Instrument");
                knob (wood, "tone", "Tone", "Darker, or brighter", rest); knob (wood, "size", "Bore", "A smaller instrument than this, or a larger one, at the same pitch", rest); knob (wood, "human", "Human", "How much a note varies from the last, as the recorded ones do", rest);
                knob (wood, "tune", "Tuning", "What A is, in hertz", rest); knob (wood, "transp", "Transpose", "In semitones", rest);
                auto& keys = section ("Keys");
                knob (keys, "velCurve", "Touch", "Under 1 a light touch is loud, over 1 a heavy one is soft", rest); knob (keys, "bendRange", "Bend", "How far the pitch wheel goes", rest); toggle (keys, "keys", "Switches", "Fourteen keys outside the instrument's range choose the articulation"); toggle (keys, "mpe", "MPE", "A keyboard whose every finger bends on its own");
                refresh(); startTimerHz (15);
            }

            void paint (juce::Graphics& g) override { g.fillAll (col::bg); }

            void resized() override
            {
                auto r = getLocalBounds().reduced (12, 10); auto top = r.removeFromTop (28); int k = 0;
                for (auto* b : kinds) { static constexpr int wide[ch::numInstruments] { 62, 52, 78, 52, 86, 64, 92, 66, 104 }; b->setBounds (top.removeFromLeft (wide[k++])); top.removeFromLeft (4); }
                top.removeFromLeft (8); recordings.setBounds (top); r.removeFromTop (8);
                stage.setBounds (r.removeFromTop (278)); r.removeFromTop (8);
                auto row = r.removeFromTop (44); const int gap = 4, n = arts.size(); float at = (float) row.getX(); const float w = ((float) row.getWidth() - (float) (gap * (n - 1))) / (float) n; for (auto* b : arts) { b->setBounds (juce::Rectangle<float> (at, (float) row.getY(), w, (float) row.getHeight()).toNearestInt()); at += w + (float) gap; } r.removeFromTop (8);
                const int height = (r.getHeight() - 8) / 2; auto upper = r.removeFromTop (height); r.removeFromTop (8); auto lower = r.removeFromTop (height);
                share (upper, { 0, 1, 2, 3 }, { 4.3f, 6.2f, 3.3f, 4.2f }); share (lower, { 4, 5, 6 }, { 9.0f, 5.6f, 2.5f });
            }

        private:
            Donax& donax; played::Recordings<ch::Workshop, ch::Bore> recordings; Stage stage; juce::OwnedArray<played::Pick> kinds, arts; int switchesFrom = -1;

            void refresh()
            {
                const int k = donax.instrumentNow(), a = donax.articulationNow(), from = donax.raw ("keys") > 0.5f ? Donax::firstSwitch (k) : 0;
                for (int i = 0; i < kinds.size(); ++i) kinds[i]->setToggleState (i == k, juce::dontSendNotification);
                for (int i = 0; i < arts.size(); ++i) arts[i]->setToggleState (i == a, juce::dontSendNotification);
                if (from != switchesFrom) { switchesFrom = from; for (int i = 0; i < arts.size(); ++i) arts[i]->say (from > 0 ? juce::MidiMessage::getMidiNoteName (from + i, true, true, 4) : juce::String ("-")); }
            }
            void timerCallback() override { refresh(); }
        };
    }

    std::unique_ptr<juce::Component> Donax::createPanel() { return std::make_unique<Panel> (*this); }
}

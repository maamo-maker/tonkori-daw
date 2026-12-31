// Included by EngineSelfTest.cpp, after MidiGridTests.inc. Group 253: the MIDI editor's look, measured in its own
// pictures. The owner, 30 Dec 2026: "add a better 3d interface for the midi editor as well. Make it look more beautiful
// and efficient." The editor had the app's relief already (Relief.h: one light from above, three heights, shadow joints,
// what is on gives light). What its pictures lacked is named with each check: every one of them failed on the editor as
// it was, but the last of each part, which holds what must not change.

namespace midilooktest
{
    namespace me = tonkori::midiedit;
    namespace mt = tonkori::midi;
    using Bench = midifunctionstest::Bench;

    /** How far apart two colours are for the eye: the contrast ratio (1 the same, 21 black on white). */
    inline double contrast (juce::Colour a, juce::Colour b) { return tonkori::ui::contrastRatio (a, b); }

    /** A scheme's colours for as long as this lives; then the colours as they were. */
    struct Scheme
    {
        explicit Scheme (const juce::String& name) : was (tonkori::ui::colours::schemeName)
        {
            if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p);
        }
        ~Scheme() { if (auto* p = tonkori::ui::findPalette (was.isNotEmpty() ? was : juce::String ("Ink"))) tonkori::ui::applyPalette (*p); }
        juce::String was;
    };

    inline juce::Image picture (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const float reliefWas = tonkori::ui::relief::amount();
        tonkori::ui::relief::amount() = 1.0f;

        Bench b (engine, dir);
        auto& ed = *b.ed;
        auto& s = ed.getState();
        auto& grid = ed.getGrid();
        auto& keys = ed.getKeys();
        ed.setSize (1240, 680);
        // a note far from where the floor is read, and nothing else
        auto bare = [&]
        {
            b.notes ({ { 48, 30.0, 0.5 } });
            s.pxPerBeat = 60.0; s.viewStart = 0.0; s.rowH = 16.0f; s.topPitch = 76; s.gridIndex = 2; s.changed();
            Bench::pump (30);
        };
        // the middle of a row, between two grid lines, clear of the shade the keys and the ruler throw
        auto floorAt = [&] (const juce::Image& img, int pitch, double beat = 4.5) { return img.getPixelAt ((int) ((beat - s.viewStart) * s.pxPerBeat), (int) (grid.yOf (pitch) + s.rowH * 0.5f)); };

        // ---- 1. The floor says which rows are black keys', in every scheme. (A scheme's two floor tones are 2 to 4 %
        //         apart: on the dark ones the rows could not be told apart, and a pitch was read off the keys alone.)
        {
            juce::StringArray faint, harsh, told;
            for (auto* name : { "Paper", "Concrete", "Glass", "Dusk", "Larch", "Ink", "Slate", "Signal" })
            {
                Scheme scheme (name);
                bare();
                const auto img = picture (grid);
                const double step = contrast (floorAt (img, 65), floorAt (img, 66));           // F, a white key's row; F sharp, a black key's
                told.add (juce::String (name) + " " + juce::String (step, 3));
                if (step < 1.09) faint.add (name);
                if (step > 1.32) harsh.add (name);
            }
            check (faint.isEmpty() && harsh.isEmpty(), "MIDI editor's look, the floor: a black key's row stands apart from a white key's in every scheme, plainly and not harshly (contrast "
                                                        + told.joinIntoString (", ") + (faint.isEmpty() ? juce::String() : "; too faint in " + faint.joinIntoString (", ")) + ")");
            // and the darker of the two is the black key's
            Scheme ink ("Ink");
            bare();
            const auto img = picture (grid);
            check (floorAt (img, 66).getPerceivedBrightness() < floorAt (img, 65).getPerceivedBrightness() && floorAt (img, 61).getPerceivedBrightness() < floorAt (img, 60).getPerceivedBrightness(),
                   "MIDI editor's look, the floor: the black keys' rows are the darker ones, lanes sunk into it");
        }

        // ---- 2. The row under the pointer gives light, and its key says its name. (Nothing showed which pitch the pointer,
        //         or the pencil, was on: the eye went to the keys and counted.)
        for (auto* name : { "Ink", "Paper" })
        {
            Scheme scheme (name);
            bare();
            const auto floorBefore = picture (grid);
            const auto keysBefore = picture (keys);
            const juce::Point<float> at ((float) (6.3 * s.pxPerBeat), grid.yOf (67) + s.rowH * 0.5f);         // G, a white key with no name on it
            grid.mouseMove (b.event (grid, at, at, false, 0));
            Bench::pump (30);
            const auto floorLit = picture (grid);
            const auto keysLit = picture (keys);
            const double lit = contrast (floorAt (floorLit, 67), floorAt (floorBefore, 67));
            const bool lighter = floorAt (floorLit, 67).getPerceivedBrightness() > floorAt (floorBefore, 67).getPerceivedBrightness();
            const bool othersAsWere = floorAt (floorLit, 65) == floorAt (floorBefore, 65) && floorAt (floorLit, 69) == floorAt (floorBefore, 69);
            check (lit >= 1.05 && lighter && othersAsWere, "MIDI editor's look, " + juce::String (name) + ": the row under the pointer is lit across the floor, the others as they were (contrast " + juce::String (lit, 3) + ")");
            // its key: other points than before, its name among them
            int changed = 0, elsewhere = 0;
            const int y0 = (int) grid.yOf (67), y1 = (int) (grid.yOf (67) + s.rowH);
            for (int y = 0; y < keysLit.getHeight(); ++y)
                for (int x = 0; x < keysLit.getWidth(); ++x)
                    if (keysLit.getPixelAt (x, y) != keysBefore.getPixelAt (x, y)) { if (y >= y0 - 1 && y <= y1 + 1) ++changed; else ++elsewhere; }
            check (changed >= 40 && elsewhere == 0, "MIDI editor's look, " + juce::String (name) + ": the key of that row is lit and bears its name, and no other key changes (" + juce::String (changed) + " points of it, " + juce::String (elsewhere) + " elsewhere)");
            grid.mouseExit (b.event (grid, at, at, false, 0));
            Bench::pump (30);
            const auto floorAfter = picture (grid);
            check (floorAt (floorAfter, 67) == floorAt (floorBefore, 67) && picture (keys).getPixelAt (keys.getWidth() - 12, (int) (grid.yOf (67) + s.rowH * 0.5f)) == keysBefore.getPixelAt (keys.getWidth() - 12, (int) (grid.yOf (67) + s.rowH * 0.5f)),
                   "MIDI editor's look, " + juce::String (name) + ": the pointer gone, the row and its key are as they were");
        }

        // ---- 3. A note has a body: its face turns from the light towards its foot, and it leaves a shadow on the floor.
        //         (It was one flat tone with a lit hairline: a label on the floor, not a thing standing on it.)
        for (auto* name : { "Paper", "Ink" })
        {
            Scheme scheme (name);
            b.notes ({ { 64, 4.0, 3.0 } });
            s.pxPerBeat = 60.0; s.viewStart = 0.0; s.rowH = 20.0f; s.topPitch = 76; s.gridIndex = 2; s.changed();
            b.at (0)->setVelocity (40, nullptr);                                    // (its velocity's bar ends early: the face is read past it)
            Bench::pump (30);
            const auto img = picture (grid);
            const auto r = grid.noteRect (b.at (0));
            const int x = (int) (r.getX() + r.getWidth() * 0.8f);
            const auto top = img.getPixelAt (x, (int) (r.getY() + r.getHeight() * 0.25f)), foot = img.getPixelAt (x, (int) (r.getY() + r.getHeight() * 0.80f));
            const float turned = top.getPerceivedBrightness() - foot.getPerceivedBrightness();
            check (turned >= 0.02f && turned <= 0.16f, "MIDI editor's look, " + juce::String (name) + ": a note's face is lighter towards the light than at its foot, by a little (" + juce::String (turned, 3) + " of the whole range)");
            if (juce::String (name) == "Paper")
            {
                // (on a floor that is nearly black a shadow cannot show: it is measured where it can)
                // the line of points under the note's row, and the same line where no note stands
                const int y = (int) r.getBottom();
                const auto under = img.getPixelAt (x, y), floor = img.getPixelAt ((int) (r.getRight() + 31.0f), y);
                const float shadow = floor.getPerceivedBrightness() - under.getPerceivedBrightness();
                check (shadow >= 0.017f, "MIDI editor's look, Paper: a note's shadow reaches the floor under its row (darker there by " + juce::String (shadow, 3) + ")");
            }
            // what is written on it reads as before: the name's ink against the face it stands on
            const auto face = img.getPixelAt ((int) (r.getX() + 40.0f), (int) (r.getY() + r.getHeight() * 0.45f));
            double best = 1.0;
            for (int px = (int) r.getX() + 3; px < (int) r.getX() + 26; ++px)
                for (int py = (int) r.getY() + 3; py < (int) r.getBottom() - 3; ++py) best = juce::jmax (best, contrast (img.getPixelAt (px, py), face));
            check (best >= 3.0, "MIDI editor's look, " + juce::String (name) + ": the note's name reads on its face as it did (contrast " + juce::String (best, 2) + ")");
        }

        // ---- 4. The white keys have a front: at their end by the rows they turn down, away from the light. (They were one
        //         flat sheet up to the joint.)
        for (auto* name : { "Ink", "Paper" })
        {
            Scheme scheme (name);
            bare();
            const auto img = picture (keys);
            const int y = (int) (grid.yOf (65) + s.rowH * 0.5f);                    // F: no black key lies over its row's middle
            const auto face = img.getPixelAt (keys.getWidth() - 16, y), front = img.getPixelAt (keys.getWidth() - 3, y);
            const float turned = face.getPerceivedBrightness() - front.getPerceivedBrightness();
            check (turned >= 0.03f && turned <= 0.30f, "MIDI editor's look, " + juce::String (name) + ": a white key's front, by the rows, is turned from the light (darker than its face by " + juce::String (turned, 3) + ")");
        }

        // ---- 5. What sounds gives light: the notes the playhead is in are lit, each in its own colour, and dark again when
        //         it has passed. (The keys went down with the notes sounding; the notes themselves showed nothing.)
        for (auto* name : { "Ink", "Paper" })
        {
            Scheme scheme (name);
            b.notes ({ { 64, 4.0, 2.0 }, { 67, 7.0, 1.0 } });
            s.pxPerBeat = 60.0; s.viewStart = 0.0; s.rowH = 20.0f; s.topPitch = 76; s.gridIndex = 2; s.changed();
            Bench::pump (30);
            auto faceOf = [&] (const juce::Image& img, int i) { const auto r = grid.noteRect (b.at (i)); return img.getPixelAt ((int) (r.getX() + r.getWidth() * 0.8f), (int) (r.getY() + r.getHeight() * 0.3f)); };
            const auto dark = picture (grid);
            grid.soundingAt (5.0);                                                  // the playhead in the first note
            const auto lit = picture (grid);
            const float more = faceOf (lit, 0).getPerceivedBrightness() - faceOf (dark, 0).getPerceivedBrightness();
            const bool otherDark = faceOf (lit, 1) == faceOf (dark, 1);
            grid.soundingAt (7.5);                                                  // past it, in the second
            const auto next = picture (grid);
            const bool passed = faceOf (next, 0) == faceOf (dark, 0) && faceOf (next, 1).getPerceivedBrightness() > faceOf (dark, 1).getPerceivedBrightness() + 0.05f;
            grid.soundingAt (me::EditorState::noBeat);
            const bool stopped = faceOf (picture (grid), 1) == faceOf (dark, 1);
            check (more >= 0.06f && otherDark && passed && stopped, "MIDI editor's look, " + juce::String (name) + ": the note the playhead is in is lit (lighter by " + juce::String (more, 3)
                                                                     + "), the next one when it gets there, and none when it stops");
        }

        // ---- 6. With Relief set to Flat nothing of depth is drawn, and the floor still tells its rows apart.
        {
            Scheme scheme ("Ink");
            tonkori::ui::relief::amount() = 0.0f;
            b.notes ({ { 64, 4.0, 3.0 } });
            s.pxPerBeat = 60.0; s.viewStart = 0.0; s.rowH = 20.0f; s.topPitch = 76; s.gridIndex = 2; s.changed();
            b.at (0)->setVelocity (40, nullptr);
            Bench::pump (30);
            const auto img = picture (grid);
            const auto r = grid.noteRect (b.at (0));
            const int x = (int) (r.getX() + r.getWidth() * 0.8f);
            const bool flat = img.getPixelAt (x, (int) (r.getY() + r.getHeight() * 0.25f)) == img.getPixelAt (x, (int) (r.getY() + r.getHeight() * 0.80f));
            const double step = contrast (floorAt (img, 65, 1.5), floorAt (img, 66, 1.5));
            check (flat && step >= 1.09, "MIDI editor's look, Relief set to Flat: a note is one tone, and the floor's rows still stand apart (contrast " + juce::String (step, 3) + ")");
            tonkori::ui::relief::amount() = 1.0f;
        }

        // ---- 7. It costs no time: a clip of two thousand notes is drawn as fast as it was. (The notes are stamped from
        //         pictures made once for each kind; the row's light is one strip.)
        {
            Scheme scheme ("Ink");
            std::vector<std::tuple<int, double, double>> many;
            for (int i = 0; i < 2000; ++i) many.push_back ({ 48 + (i * 7) % 30, (double) (i % 500) * 0.25, 0.25 });
            b.notes (many);
            s.pxPerBeat = 9.0; s.viewStart = 0.0; s.rowH = 12.0f; s.topPitch = 80; s.changed();
            Bench::pump (30);
            (void) picture (grid);                                                  // (the stamps are made)
            double best = 1.0e9;
            for (int i = 0; i < 12; ++i)
            {
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                (void) picture (grid);
                best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            check (best < 40.0, "MIDI editor's look: two thousand notes on screen are drawn in " + juce::String (best, 1) + " ms (under 40)");
        }

        tonkori::ui::relief::amount() = reliefWas;
        b.view();
    }
}

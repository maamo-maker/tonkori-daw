// Included by EngineSelfTest.cpp. The score of a long clip (group 259): its bars are laid out when they change, not at each drawing,
// only the lines in sight are drawn, and what is seen is what it was.

#include "midi/MidiEditor.h"

namespace scorespeedtest
{
    inline te::MidiClip::Ptr longClip (te::Edit& edit, int bars)
    {
        auto clip = te::getAudioTracks (edit)[0]->insertMIDIClip ("long", { te::TimePosition(), edit.tempoSequence.toTime (te::BeatPosition::fromBeats (bars * 4)) }, nullptr);
        juce::Random r (9);
        for (int b = 0; b < bars * 4; ++b)
            for (int k = 0; k < 2; ++k)
                clip->getSequence().addNote (48 + r.nextInt (32), te::BeatPosition::fromBeats (b + k * 0.5), te::BeatDuration::fromBeats (r.nextBool() ? 0.5 : 1.0), 90, 0, nullptr);
        return clip;
    }

    inline juce::Image picture (tonkori::midiedit::ScoreView& v)
    {
        juce::Image i (juce::Image::RGB, v.getWidth(), v.getHeight(), true);
        juce::Graphics g (i);
        v.paint (g);
        return i;
    }

    /** (a letter 40,000 points down lies on a coarser grid of numbers than one at the top: its edges may differ by a shade) */
    inline bool far (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) > 40 || std::abs (a.getGreen() - b.getGreen()) > 40 || std::abs (a.getBlue() - b.getBlue()) > 40;
    }

    /** The rows of `a` from y on are those of `b` from its top, for `rows` of them. */
    inline int differ (const juce::Image& a, int y, const juce::Image& b, int rows, juce::Rectangle<int>* where = nullptr)
    {
        const juce::Image::BitmapData p (a, juce::Image::BitmapData::readOnly), q (b, juce::Image::BitmapData::readOnly);
        int n = 0;
        for (int r = 0; r < rows; ++r) for (int x = 0; x < b.getWidth(); ++x) if (far (p.getPixelColour (x, y + r), q.getPixelColour (x, r))) { ++n; if (where != nullptr) *where = where->isEmpty() ? juce::Rectangle<int> (x, r, 1, 1) : where->getUnion ({ x, r, 1, 1 }); }
        return n;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = newEdit (engine, dir, "score-long", 1);
        auto clip = longClip (*edit, 480);                          // 3,840 notes, sixteen minutes at 120
        tonkori::midiedit::EditorState st (*clip);
        tonkori::midiedit::ScoreView view (st);
        view.setSize (1200, 700);
        const auto timed = [] (auto&& f) { const auto t = juce::Time::getMillisecondCounterHiRes(); f(); return juce::Time::getMillisecondCounterHiRes() - t; };
        const double first = timed ([&] { picture (view); });
        double still = 1.0e9;
        for (int i = 0; i < 5; ++i) still = juce::jmin (still, timed ([&] { picture (view); }));
        const auto w = view.work();
        // what the old way did at each drawing: every line of it
        view.setSize (1200, 40000);
        const double all = timed ([&] { picture (view); });
        const auto whole = view.work();
        check (w.layouts == 1 && whole.layouts == 1 && w.drawn < 8 && w.lines > 100 && whole.drawn == w.lines,
               "Score of 3,840 notes: its bars are laid out once, and " + juce::String (w.drawn) + " of its " + juce::String (w.lines) + " lines are drawn, those in sight");
        std::cout << "        (first " << juce::String (first, 1) << " ms, then " << juce::String (still, 1) << " ms a drawing; all of its lines " << juce::String (all, 1) << " ms)" << std::endl;
        check (still < 0.5 * all && still < 60.0, "And a drawing takes " + juce::String (still, 1) + " ms, where all of its lines take " + juce::String (all, 0));

        // the same picture, wherever it is scrolled to
        const auto page = picture (view);
        view.setSize (1200, 700);
        int off = 0;
        juce::String where;
        for (int y : { 0, 333, 4000, 20011, 26000 })
        {
            view.scrollY = y;
            juce::Rectangle<int> r;
            if (const int n = differ (page, y, picture (view), 700, &r); n > 0) { off += n; where << " " << n << " at " << y << ": " << r.toString() << ";"; }
        }
        check (off == 0, "Scrolled to anywhere, it is the same picture (" + juce::String (off) + " points differ" + where + ")");

        // a note changed: laid out again, once; the key, the size and the width too
        view.scrollY = 0;
        auto* n = clip->getSequence().getNotes()[5];
        n->setNoteNumber (n->getNoteNumber() + 1, nullptr);
        const auto changed = picture (view);
        picture (view);
        const int afterNote = view.work().layouts;
        st.scale.root = 2; st.scale.type = 1;
        picture (view);
        const int afterKey = view.work().layouts;
        const int lines = view.work().lines;
        view.space = 12.0f;
        picture (view);
        const bool larger = view.work().layouts == afterKey && view.work().lines > lines;
        view.setSize (700, 700);
        const int wide = view.work().lines;
        picture (view);
        const int narrow = view.work().lines, points = differ (page, 0, changed, 700);
        check (afterNote == 2 && afterKey == 3 && larger && narrow > wide && points > 0, "A changed note or key lays the bars out again, once; the size and the width only break the lines anew (laid out " + juce::String (afterNote) + ", " + juce::String (afterKey)
                   + " times; " + juce::String (lines) + ", " + juce::String (wide) + ", " + juce::String (narrow) + " lines; " + juce::String (points) + " points of the note)");
    }
}

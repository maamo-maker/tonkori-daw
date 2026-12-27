#pragma once

#include "midi/MidiEditorCore.h"
#include "midi/NotesPanel.h"

/*  Find and select notes (editing feel, 2): a bar of filters over the ruler. Each that is on narrows the choice, each can be
    turned round, and what fits all of them is selected at every change. */

namespace tonkori::midiedit
{
    struct NoteFilter
    {
        enum Kind { pitch, velocity, chance, length, time, condition, every, scale, kinds };
        struct One { bool on = false, invert = false; double a = 0, b = 0, c = 0; juce::uint32 set = 0; int choice = 0; };
        std::array<One, kinds> f;

        NoteFilter()
        {
            f[pitch].b = 127; f[pitch].set = 0xfff;
            f[velocity].a = 1; f[velocity].b = 127;
            f[chance].b = 100;
            f[length].b = 64;
            f[time].b = 1; f[time].c = 4;
            f[every].a = 2;
        }
        static const char* nameOf (int k) { static const char* n[] = { "Pitch", "Velocity", "Chance", "Length", "Time", "Condition", "Every", "Scale" }; return n[k]; }
        static juce::StringArray conditions() { return { "Active", "Deactivated", "Chance below 100 %", "With a velocity range", "In a group", "With expression", "Top note of its chord", "Bottom note of its chord" }; }

        /** The notes that fit every filter that is on; none on, none. */
        std::set<te::MidiNote*> fits (EditorState& s) const
        {
            std::set<te::MidiNote*> out;
            if (std::none_of (f.begin(), f.end(), [] (auto& o) { return o.on; })) return out;
            // where each note, and each chord, comes in time; and the ends of the chords
            struct At { te::MidiNote* n; te::MidiClip* c; double beat; int note = 0, chord = 0; bool top = false, bottom = false; };
            std::vector<At> all;
            for (auto* c : s.edited()) for (auto* n : c->getSequence().getNotes()) all.push_back ({ n, c, mt::start (n) + mt::contentStart (*c) });
            std::sort (all.begin(), all.end(), [] (auto& x, auto& y) { return std::abs (x.beat - y.beat) > 1.0e-6 ? x.beat < y.beat : x.n->getNoteNumber() < y.n->getNoteNumber(); });
            for (size_t i = 0; i < all.size(); ++i)
            {
                const bool starts = i == 0 || std::abs (all[i].beat - all[i - 1].beat) > 1.0e-6;
                all[i].note = (int) i;
                all[i].chord = i == 0 ? 0 : all[i - 1].chord + (starts ? 1 : 0);
                all[i].bottom = starts;
                all[i].top = i + 1 == all.size() || std::abs (all[i + 1].beat - all[i].beat) > 1.0e-6;
            }
            for (auto& x : all)
            {
                bool ok = true;
                for (int k = 0; k < kinds && ok; ++k) if (f[(size_t) k].on) ok = is (k, x.n, x.beat, x.note, x.chord, x.top, x.bottom, s) != f[(size_t) k].invert;
                if (ok) out.insert (x.n);
            }
            return out;
        }

    private:
        bool is (int k, te::MidiNote* n, double beat, int note, int chord, bool top, bool bottom, EditorState& s) const
        {
            const auto& o = f[(size_t) k];
            const double lo = juce::jmin (o.a, o.b) - 1.0e-6, hi = juce::jmax (o.a, o.b) + 1.0e-6;
            switch (k)
            {
                case pitch:    return ((o.set >> (n->getNoteNumber() % 12)) & 1u) && n->getNoteNumber() >= lo && n->getNoteNumber() <= hi;
                case velocity: return n->getVelocity() >= lo && n->getVelocity() <= hi;
                case chance:   { const double c = notevar::chanceOf (*n) * 100.0; return c >= lo && c <= hi; }
                case length:   return mt::length (n) >= lo && mt::length (n) <= hi;
                case time:
                {
                    if (o.choice > 0) { const double g = o.choice == 1 ? s.grid() : 1.0; return std::abs (beat / g - std::round (beat / g)) < 1.0e-6; }
                    const double each = juce::jmax (1.0 / 16.0, o.c);
                    double at = std::fmod (beat - o.a, each);
                    if (at < -1.0e-6) at += each;
                    return at < o.b - 1.0e-6 || at > each - 1.0e-6;
                }
                case condition:
                    switch (o.choice)
                    {
                        case 0: return ! n->isMute();
                        case 1: return n->isMute();
                        case 2: return notevar::chanceOf (*n) < 0.9999;
                        case 3: return notevar::velRangeOf (*n) != 0;
                        case 4: return notevar::groupOf (*n) > 0;
                        case 5: return tonkori::mpe::hasExpression (*n);
                        case 6: return top;
                        default: return bottom;
                    }
                case every:    { const int each = juce::jmax (1, (int) o.a), i = (o.choice == 1 ? chord : note) - (int) o.b; return i >= 0 && i % each == 0; }
                case scale:    return s.inScale (n->getNoteNumber());
                default:       return true;
            }
        }
    };

    //==============================================================================
    class FilterBar : public juce::Component
    {
    public:
        explicit FilterBar (EditorState& st) : s (st)
        {
            for (int k = 0; k < NoteFilter::kinds; ++k)
            {
                auto* g = groups.add (new Group());
                g->on.setButtonText (NoteFilter::nameOf (k));
                g->on.setClickingTogglesState (true);
                g->on.setWantsKeyboardFocus (false);
                g->on.setComponentID ("filter." + juce::String (NoteFilter::nameOf (k)).toLowerCase());
                g->on.onClick = [this, k] { switchOn (k, groups[k]->on.getToggleState()); };
                g->invert.setButtonText ("Not");
                g->invert.setTooltip ("Those that do not fit it");
                g->invert.setClickingTogglesState (true);
                g->invert.setWantsKeyboardFocus (false);
                g->invert.onClick = [this, k] { filter.f[(size_t) k].invert = groups[k]->invert.getToggleState(); apply(); };
                addAndMakeVisible (g->on);
                addChildComponent (g->invert);
            }
            using F = NoteFilter;
            auto* classes = new Classes (filter.f[F::pitch].set);
            classes->onChange = [this] { apply(); };
            put (F::pitch, classes, 150);
            box (F::pitch, &F::One::a, 0, 127, 1, "The lowest pitch (60 is C4)"); box (F::pitch, &F::One::b, 0, 127, 1, "The highest pitch");
            box (F::velocity, &F::One::a, 1, 127, 1, "The softest"); box (F::velocity, &F::One::b, 1, 127, 1, "The loudest");
            box (F::chance, &F::One::a, 0, 100, 1, "The least chance", " %"); box (F::chance, &F::One::b, 0, 100, 1, "The greatest chance", " %");
            box (F::length, &F::One::a, 0, 64, 1.0 / 16.0, "The shortest, in beats", {}, 2); box (F::length, &F::One::b, 0, 64, 1.0 / 16.0, "The longest, in beats", {}, 2);
            menu (F::time, { "Within", "On the grid", "On the beat" }, 92);
            box (F::time, &F::One::a, 0, 64, 0.25, "From this beat", {}, 2); box (F::time, &F::One::b, 0.25, 64, 0.25, "For so many beats", {}, 2); box (F::time, &F::One::c, 0.25, 64, 0.25, "And again every so many beats", {}, 2);
            menu (F::condition, NoteFilter::conditions(), 170);
            box (F::every, &F::One::a, 1, 64, 1, "One in so many"); menu (F::every, { "Notes", "Chords" }, 74); box (F::every, &F::One::b, 0, 63, 1, "Passing over so many at the start");
            close.setButtonText ("Done");
            close.setTooltip ("Close the filters; what they found stays selected (Cmd+F)");
            close.setWantsKeyboardFocus (false);
            close.onClick = [this] { if (onClose) onClose(); };
            addAndMakeVisible (close);
            setOpaque (true);
        }
        std::function<void()> onClose, onLayout;
        NoteFilter filter;

        void switchOn (int kind, bool on)
        {
            auto& o = filter.f[(size_t) kind];
            o.on = on;
            // the time selected, if there is one, is where the time filter begins
            if (kind == NoteFilter::time && on && s.timeSel)
            {
                o.c = juce::jmax (o.c, std::ceil (s.timeSel->getLength() / s.barBeats() - 1.0e-9) * s.barBeats());
                o.a = std::fmod (s.timeSel->getStart(), o.c); o.b = s.timeSel->getLength();
            }
            read();
            if (onLayout) onLayout();
            apply();
        }
        void apply() { if (std::none_of (filter.f.begin(), filter.f.end(), [] (auto& o) { return o.on; })) return; s.selected = filter.fits (s); s.notesChanged(); s.changed(); }
        /** Shows the filter's numbers. */
        void read()
        {
            for (int k = 0; k < NoteFilter::kinds; ++k)
            {
                auto& o = filter.f[(size_t) k];
                groups[k]->on.setToggleState (o.on, juce::dontSendNotification);
                groups[k]->invert.setVisible (o.on);
                for (auto& [c, w] : groups[k]->parts) c->setVisible (o.on);
            }
            for (auto& show : shows) show();
        }

        /** Laid out in as many rows as the width needs; says how tall that is. */
        int layout (int width, bool place = true)
        {
            int x = 6, y = 4;
            auto next = [&] (int w) { if (x + w > width - 60 && x > 6) { x = 6; y += rowH + 3; } const juce::Rectangle<int> r (x, y, w, rowH); x += w + 3; return r; };
            for (auto* g : groups)
            {
                int whole = 66;
                if (g->invert.isVisible()) { whole += 38; for (auto& [c, w] : g->parts) whole += w + 3; }
                if (x + whole > width - 60 && x > 6) { x = 6; y += rowH + 3; }
                const auto r = next (66);
                if (place) g->on.setBounds (r);
                if (g->invert.isVisible())
                {
                    for (auto& [c, w] : g->parts) { const auto p = next (w); if (place) c->setBounds (p); }
                    const auto i = next (35); if (place) g->invert.setBounds (i);
                }
                x += 7;
            }
            if (place) close.setBounds (width - 56, 4, 50, rowH);
            return y + rowH + 4;
        }
        int wantedHeight (int width) { return layout (width, false); }
        void resized() override { layout (getWidth()); }
        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); g.setColour (colours::lineStrong); g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth()); }

    private:
        static constexpr int rowH = 22;
        struct Group { juce::TextButton on, invert; std::vector<std::pair<juce::Component*, int>> parts; };
        /** The twelve pitch classes, as keys to switch. */
        struct Classes : juce::Component
        {
            explicit Classes (juce::uint32& s) : set (s) {}
            std::function<void()> onChange;
            void paint (juce::Graphics& g) override
            {
                const float w = (float) getWidth() / 12.0f;
                for (int i = 0; i < 12; ++i)
                {
                    const bool black = i == 1 || i == 3 || i == 6 || i == 8 || i == 10, on = (set >> i) & 1u;
                    const auto r = juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight()).reduced (0.75f);
                    g.setColour (on ? colours::accent : black ? colours::bg : colours::panelHi);
                    g.fillRoundedRectangle (r, 1.5f);
                    g.setColour (on ? colours::bg : colours::textDim);
                    g.setFont (font (8.5f));
                    g.drawText (juce::String::fromUTF8 ("C C#D D#E F F#G G#A A#B ").substring (i * 2, i * 2 + 2).trim(), r, juce::Justification::centred, false);
                }
            }
            void mouseDown (const juce::MouseEvent& e) override { const int i = at (e.position); to = ! ((set >> i) & 1u); put (i); }
            void mouseDrag (const juce::MouseEvent& e) override { put (at (e.position)); }
            int at (juce::Point<float> p) const { return juce::jlimit (0, 11, (int) (p.x / (float) getWidth() * 12.0f)); }
            void put (int i) { const auto was = set; if (to) set |= 1u << i; else set &= ~(1u << i); if (set != was) { repaint(); if (onChange) onChange(); } }
            juce::uint32& set;
            bool to = true;
        };

        void put (int kind, juce::Component* c, int width) { owned.add (c); groups[kind]->parts.push_back ({ c, width }); addChildComponent (c); }
        void box (int kind, double NoteFilter::One::* what, double lo, double hi, double step, const juce::String& tip, const juce::String& unit = {}, int places = 0)
        {
            auto* n = new NumberBox (lo, hi, step, filter.f[(size_t) kind].*what, unit, places);
            n->setTooltip (tip + " (drag, or double-click to type)");
            n->setComponentID ("filter." + juce::String (NoteFilter::nameOf (kind)).toLowerCase() + "." + juce::String ((int) groups[kind]->parts.size()));
            n->onValue = [this, kind, what] (double v) { filter.f[(size_t) kind].*what = v; apply(); };
            shows.push_back ([this, n, kind, what] { n->set (filter.f[(size_t) kind].*what, false); });
            put (kind, n, 46);
        }
        void menu (int kind, const juce::StringArray& items, int width)
        {
            auto* c = new juce::ComboBox();
            c->addItemList (items, 1);
            c->setSelectedItemIndex (0, juce::dontSendNotification);
            c->setWantsKeyboardFocus (false);
            c->setComponentID ("filter." + juce::String (NoteFilter::nameOf (kind)).toLowerCase() + ".which");
            c->onChange = [this, c, kind] { filter.f[(size_t) kind].choice = c->getSelectedItemIndex(); apply(); };
            shows.push_back ([this, c, kind] { c->setSelectedItemIndex (filter.f[(size_t) kind].choice, juce::dontSendNotification); });
            put (kind, c, width);
        }

        EditorState& s;
        juce::OwnedArray<Group> groups;
        juce::OwnedArray<juce::Component> owned;
        std::vector<std::function<void()>> shows;
        juce::TextButton close;
    };
}

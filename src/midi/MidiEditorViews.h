#pragma once
// MIDI editor, part 2: the drum view and the score view.

#include "midi/MidiEditorCore.h"
#include "ui/ContextMenu.h"
#include "midi/Score.h"

#if __has_include(<BinaryData.h>)
 #include <BinaryData.h>
 #define TONKORI_HAS_BRAVURA 1
#endif

namespace tonkori::midiedit
{
    //==============================================================================
    /** Rows of the drum view: the kit's pitches (top to bottom), or only those in use. */
    inline std::vector<int> drumRows (EditorState& s)
    {
        std::set<int> rows;
        for (auto* n : s.seq().getNotes()) rows.insert (n->getNoteNumber());
        if (! s.fold) for (int p : { 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 53, 54, 56 }) rows.insert (p);
        if (rows.empty()) rows.insert (36);
        return { rows.rbegin(), rows.rend() };
    }

    constexpr float drumRowH = 24.0f;

    /** Drum names down the left; click to hear, right-click for row patterns. */
    class DrumLabels : public juce::Component
    {
    public:
        explicit DrumLabels (EditorState& st) : s (st) {}
        int scrollRows = 0;

        void paint (juce::Graphics& g) override
        {
            if (relief::on()) material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            else g.fillAll (colours::panel);
            const auto rows = drumRows (s);
            for (int i = scrollRows; i < (int) rows.size(); ++i)
            {
                const float y = (float) (i - scrollRows) * drumRowH;
                if (y > getHeight()) break;
                if (relief::on())
                {
                    // each drum a pad on the plate: lit along its top, a joint under it
                    g.setColour (relief::lit (0.8f)); g.fillRect (0.0f, y, (float) getWidth() - 1.0f, 1.0f);
                    g.setColour (relief::shade (0.8f)); g.fillRect (0.0f, y + drumRowH - 1.0f, (float) getWidth() - 1.0f, 1.0f);
                }
                else
                {
                    g.setColour (i % 2 ? colours::panel : colours::panelHi);
                    g.fillRect (0.0f, y, (float) getWidth(), drumRowH);
                }
                g.setColour (colours::text);
                g.setFont (font (11.5f));
                g.drawText (mt::gmDrumName (rows[(size_t) i]), juce::Rectangle<float> (8, y, (float) getWidth() - 40, drumRowH), juce::Justification::centredLeft, true);
                g.setColour (colours::textFaint);
                g.setFont (mono (9.5f));
                g.drawText (notes::noteName (rows[(size_t) i]), juce::Rectangle<float> ((float) getWidth() - 36, y, 32, drumRowH), juce::Justification::centredRight);
            }
            if (relief::on()) { g.setColour (relief::shade (0.95f)); g.fillRect ((float) getWidth() - 1.0f, 0.0f, 1.0f, (float) getHeight()); }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto rows = drumRows (s);
            const int i = scrollRows + (int) (e.y / drumRowH);
            if (i < 0 || i >= (int) rows.size()) return;
            const int pitch = rows[(size_t) i];
            if (! e.mods.isPopupMenu()) { s.audition (pitch, 110); return; }
            rowMenu (pitch);
        }

        void rowMenu (int pitch)
        {
            juce::PopupMenu m, eu;
            m.addSectionHeader (mt::gmDrumName (pitch));
            m.addItem ("Every beat (1/4)", [this, pitch] { fill (pitch, 1.0, {}); });
            m.addItem ("Every 1/8", [this, pitch] { fill (pitch, 0.5, {}); });
            m.addItem ("Every 1/16", [this, pitch] { fill (pitch, 0.25, {}); });
            m.addItem ("Off-beats (1/8)", [this, pitch] { fill (pitch, 0.5, { false, true }); });
            m.addItem ("Backbeat (2 and 4)", [this, pitch] { fill (pitch, 1.0, { false, true }); });
            for (auto [k, n] : std::vector<std::pair<int, int>> { { 3, 8 }, { 5, 8 }, { 3, 16 }, { 5, 16 }, { 7, 16 }, { 9, 16 }, { 11, 16 }, { 2, 5 }, { 4, 7 } })
                eu.addItem (juce::String (k) + " in " + juce::String (n) + "  (1/16 steps)", [this, pitch, k = k, n = n] { fill (pitch, 0.25, mt::euclid (k, n)); });
            m.addSubMenu ("Euclidean", eu);
            m.addSeparator();
            m.addItem ("Humanise velocities", [this, pitch]
            {
                s.begin ("Humanise row");
                mt::randomiseVelocity (*s.clip, rowNotes (pitch), 14, juce::Random::getSystemRandom().nextInt());
            });
            m.addItem ("Select row", [this, pitch] { s.selected.clear(); for (auto* n : rowNotes (pitch)) s.selected.insert (n); s.changed(); });
            m.addItem ("Clear row", [this, pitch]
            {
                s.begin ("Clear row");
                for (auto* n : rowNotes (pitch)) s.seq().removeNote (*n, s.um());
            });
            tonkori::ui::showMenu ("midi.drumRow", guardedMenu (m, *this), juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

    private:
        EditorState& s;

        mt::Notes rowNotes (int pitch)
        {
            mt::Notes out;
            for (auto* n : s.seq().getNotes()) if (n->getNoteNumber() == pitch) out.push_back (n);
            return out;
        }

        /** Fills the clip's length on a row with a repeating pattern (empty = every step). */
        void fill (int pitch, double step, std::vector<bool> pattern)
        {
            s.begin ("Fill row");
            for (auto* n : rowNotes (pitch)) s.seq().removeNote (*n, s.um());
            const auto cb = s.heardBeats();
            int k = 0;
            for (double b = cb.getStart(); b < cb.getEnd() - 1e-6; b += step, ++k)
                if (pattern.empty() || pattern[(size_t) (k % (int) pattern.size())])
                    s.seq().addNote (pitch, te::BeatPosition::fromBeats (s.contentBeatOf (b)), te::BeatDuration::fromBeats (juce::jmin (step, 0.25)),
                                     (k % 4 == 0) ? 110 : 92, 0, s.um());
        }
    };

    /** Step grid of hits: click to add or remove, drag up or down on a hit for its velocity. */
    class DrumGrid : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit DrumGrid (EditorState& st) : s (st)
        {
            setOpaque (true);
            setWantsKeyboardFocus (true);
            setTooltip ("Click a step to add or remove a hit. Drag a hit up or down for its velocity. Drag across steps to paint. Shift-click selects.");
        }
        std::function<void (const juce::MouseEvent&)> onContextMenu;
        int scrollRows = 0;

        /** Redraws the hits that changed. (A pitch gained or lost changes the rows: then everything.) */
        void refresh()
        {
            const auto changes = shown.update (s);
            const Hits hits (s, scrollRows);
            if (differs (shownRows, hits.rows)) { repaint(); return; }
            juce::Rectangle<int> all;
            for (auto& l : changes)
            {
                const auto r = hits.rect (l.start, l.pitch).expanded (3.0f).getSmallestIntegerContainer();
                if (changes.size() <= 64) repaint (r); else all = all.isEmpty() ? r : all.getUnion (r);
            }
            if (! all.isEmpty()) repaint (all);
        }
        void refreshAll() { shown.update (s); shownRows = drumRows (s); repaint(); }

        void paint (juce::Graphics& g) override
        {
            Geometry geo { s };
            const Hits hits (s, scrollRows);
            const auto& rows = hits.rows;
            const auto near = g.getClipBounds().toFloat().expanded (3.0f);
            g.fillAll (colours::lane);
            for (int i = scrollRows; i < (int) rows.size(); ++i)
            {
                const float y = (float) (i - scrollRows) * drumRowH;
                if (y > near.getBottom()) break;
                g.setColour (i % 2 ? colours::lane : colours::laneAlt);
                g.fillRect (0.0f, y, (float) getWidth(), drumRowH);
            }
            const auto cb = s.heardBeats();
            g.setColour (juce::Colours::black.withAlpha (colours::lightTheme ? 0.08f : 0.25f));
            g.fillRect (juce::Rectangle<float> (0, 0, juce::jmax (0.0f, geo.xOf (cb.getStart())), (float) getHeight()));
            g.fillRect (juce::Rectangle<float> (geo.xOf (cb.getEnd()), 0, (float) getWidth(), (float) getHeight()));
            const double grid = s.shownGrid(), bar = s.barBeats();          // (wider lines when the grid's own would be a wash)
            for (auto k = (juce::int64) std::floor (geo.beatAt (near.getX()) / grid), end = (juce::int64) std::ceil (geo.beatAt (near.getRight()) / grid); k <= end; ++k)
            {
                const double b = (double) k * grid;
                const bool isBar = std::abs (std::fmod (b + 1e-9, bar)) < 1e-6, isBeat = std::abs (std::fmod (b + 1e-9, 1.0)) < 1e-6;
                g.setColour (isBar ? colours::lineStrong : isBeat ? colours::line : colours::line.withAlpha (0.4f));
                g.drawVerticalLine ((int) geo.xOf (b), 0.0f, (float) getHeight());
            }
            if (relief::on()) relief::cast (g, getLocalBounds().toFloat(), relief::From::left, 8.0f, 0.75f);
            const auto base = clipColour (s);
            std::vector<te::MidiNote*> there;
            for (auto* n : s.seq().getNotes())
            {
                const auto r = hits.rect (*n);
                if (r.getX() > near.getRight()) break;                  // (they are in order of their starts)
                if (! r.isEmpty() && r.intersects (near) && g.clipRegionIntersects (r.expanded (3.0f).getSmallestIntegerContainer())) there.push_back (n);
            }
            std::sort (there.begin(), there.end(), drawnBefore);
            plates.begin (g);
            // a hit is a plate on the floor; its velocity is how much of it is lit
            auto fill = [&] (te::MidiNote& n)
            {
                return noteFill (n, base, s.isSelected (&n)).withAlpha (relief::on() ? 0.45f + 0.55f * (float) n.getVelocity() / 127.0f : 0.35f + 0.65f * (float) n.getVelocity() / 127.0f);
            };
            for (auto* n : there) plates.add (hits.rect (*n), fill (*n), s.isSelected (n));
            plates.end (g);
            look::playhead (g, geo.xOf (s.playheadEditBeat()), (float) getHeight());
        }

        void mouseDown (const juce::MouseEvent& e) override { press (e); showNow(); }

        void press (const juce::MouseEvent& e)
        {
            grabKeyboardFocus();
            if (e.mods.isPopupMenu())
            {
                // as in the rows: the hit under the mouse is what the menu acts on, unless it is one of those selected
                if (auto* n = noteAt (e.position); n != nullptr && ! s.isSelected (n)) s.selectOnly (n);
                if (onContextMenu) onContextMenu (e);
                return;
            }
            const auto rows = drumRows (s);
            hit = noteAt (e.position);
            hitRemovals = s.removals;
            painting = false; velocityDrag = false;
            if (e.mods.isShiftDown() && hit) { if (s.isSelected (hit)) s.selected.erase (hit); else s.selected.insert (hit); s.notesChanged(); hit = nullptr; return; }
            if (hit) { startVel = hit->getVelocity(); s.begin ("Drum hit"); return; }
            s.begin ("Add hits");
            painting = true;
            paintCell (e.position, rows);
        }

        void mouseDrag (const juce::MouseEvent& e) override { dragTo (e); showNow(); }

        void dragTo (const juce::MouseEvent& e)
        {
            const auto rows = drumRows (s);
            if (hit != nullptr && hitRemovals != s.removals) hit = nullptr;      // removed under the pointer (an undo): let go
            if (hit)
            {
                if (std::abs (e.getDistanceFromDragStartY()) > 3) velocityDrag = true;
                if (velocityDrag) { s.dragStep(); hit->setVelocity (juce::jlimit (1, 127, startVel - e.getDistanceFromDragStartY()), s.um()); }
                return;
            }
            if (painting) paintCell (e.position, rows);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (hit != nullptr && hitRemovals != s.removals) hit = nullptr;
            if (hit && ! velocityDrag) s.seq().removeNote (*hit, s.um());
            hit = nullptr;
            s.dragEnd();
            showNow();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            {
                const double anchor = Geometry { s }.beatAt (e.position.x);
                s.pxPerBeat = juce::jlimit (4.0, 2000.0, s.pxPerBeat * std::exp (w.deltaY * 1.5));
                s.viewStart = anchor - e.position.x / s.pxPerBeat;
            }
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
                s.viewStart -= ui::wheelPixels (w.deltaX != 0 ? w.deltaX : w.deltaY, w, getWidth() * 0.5) / s.pxPerBeat;
            else
            {
                const int by = wheelRows.take (ui::wheelPixels (w.deltaY, w, 8.0 * drumRowH) / drumRowH);
                if (by == 0) return;                          // (less than a row: it waits for the next step)
                scrollRows = juce::jlimit (0, juce::jmax (0, (int) drumRows (s).size() - 4), scrollRows - by);
                if (onScroll) onScroll (scrollRows);
            }
            s.changed();
            showNow();
        }
        std::function<void (int)> onScroll;
        ui::WheelSteps wheelRows;

    private:
        EditorState& s;
        te::MidiNote* hit = nullptr;
        int hitRemovals = 0;
        int startVel = 100;
        bool painting = false, velocityDrag = false;

        /** Where hits are drawn: the rows, and what every hit needs worked out once. */
        struct Hits
        {
            Hits (EditorState& st, int scroll) : s (st), rows (drumRows (st)), place (st), first (scroll), width (juce::jmax (6.0f, (float) (st.grid() * st.pxPerBeat) - 2.0f))
            {
                rowOf.fill (-1);
                for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i] >= 0 && rows[(size_t) i] < 128) rowOf[(size_t) rows[(size_t) i]] = i;
            }
            juce::Rectangle<float> rect (double start, int pitch) const
            {
                const int i = rowOf[(size_t) juce::jlimit (0, 127, pitch)];
                if (i < first) return {};
                return { place.x (start) + 1.0f, (float) (i - first) * drumRowH + 3.0f, width, drumRowH - 6.0f };
            }
            juce::Rectangle<float> rect (const te::MidiNote& n) const { return rect (n.getStartBeat().inBeats(), n.getNoteNumber()); }

            EditorState& s;
            std::vector<int> rows;
            Place place;
            int first;
            float width;
            std::array<int, 128> rowOf {};
        };

        void showNow() { refresh(); s.showNow(); }

        Shown shown;
        look::Plates plates { 3.0f };
        std::vector<int> shownRows;

        te::MidiNote* noteAt (juce::Point<float> p)
        {
            const Hits hits (s, scrollRows);
            te::MidiNote* top = nullptr;
            for (auto* n : s.seq().getNotes())
                if (hits.rect (*n).expanded (1.0f).contains (p) && (top == nullptr || drawnBefore (top, n))) top = n;
            return top;
        }

        void paintCell (juce::Point<float> p, const std::vector<int>& rows)
        {
            const int i = scrollRows + (int) (p.y / drumRowH);
            if (i < 0 || i >= (int) rows.size()) return;
            const int pitch = rows[(size_t) i];
            const double b = std::floor (Geometry { s }.beatAt (p.x) / s.grid() + 1e-9) * s.grid();
            if (s.contentBeatOf (b) < mt::earliest (*s.clip) - 1.0e-9) return;                  // (before the content's first beat no hit can lie)
            for (auto* n : s.seq().getNotes())
                if (n->getNoteNumber() == pitch && std::abs (s.editBeatOf (mt::start (n)) - b) < s.grid() * 0.5) return;
            s.dragStep();
            s.seq().addNote (pitch, te::BeatPosition::fromBeats (s.contentBeatOf (b)), te::BeatDuration::fromBeats (s.grid()), 100, 0, s.um());
            s.audition (pitch, 100, 120);
        }
    };

    //==============================================================================
    /** Notation of the clip: treble / bass / grand staff, with the session's metre and the editor's key. */
    class ScoreView : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ScoreView (EditorState& st) : s (st)
        {
           #if TONKORI_HAS_BRAVURA
            music = juce::Typeface::createSystemTypefaceFor (BinaryData::Bravura_otf, BinaryData::Bravura_otfSize);
           #endif
            setTooltip ("Click a note to select it (it is selected in the piano roll too). Cmd-wheel zooms.");
        }

        float space = 8.0f;    // staff space in pixels (zoom)
        int scrollY = 0;

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::lightTheme ? juce::Colour (0xfffdfcf8) : juce::Colour (0xfff4f1e8));   // paper
            ink = juce::Colour (0xff1d1d1f);
            arrange();
            heads.clear();
            const float sp = space;
            const float left = 24.0f, right = (float) getWidth() - 24.0f;
            const int keyCount = std::abs (L.keySharps);
            const float headerW = headerWidth();
            const bool two = L.grand;
            const float staffGap = sp * 10.0f;
            headW = music ? glyphWidth (0xE0A4) : sp * 1.2f;
            systemsDrawn = 0;

            std::map<std::tuple<size_t, int, size_t, int>, juce::Point<float>> headPos;   // for ties
            std::vector<std::tuple<size_t, int, size_t, int, juce::Point<float>>> tieStarts;
            // only the systems that are in sight are drawn: an hour of music took as long to draw as all of its pages
            for (size_t systemNo = firstInSight(); systemNo < systems.size(); ++systemNo)
            {
                const auto& sys = systems[systemNo];
                const float y = 30.0f - (float) scrollY + (float) systemNo * systemH;
                if (y - sp * 2.0f > (float) getHeight()) break;
                ++systemsDrawn;
                const size_t mi = sys.begin, mEnd = sys.end;
                const float first = sys.first, used = sys.used, stretch = sys.stretch;
                const float top0 = y + sp * 4.0f, top1 = top0 + sp * 4.0f + staffGap;
                const float tops[2] = { top0, top1 };

                // staves, clefs, key, metre
                for (int st = 0; st < 2; ++st)
                {
                    if ((st == 0 && L.bassOnly) || (st == 1 && ! two && ! L.bassOnly)) continue;
                    const float top = (L.bassOnly && st == 1) ? top0 : tops[st];
                    const bool bass = st == 1;
                    g.setColour (ink);
                    for (int l = 0; l < 5; ++l) g.drawHorizontalLine ((int) (top + l * sp), left, juce::jmin (right, first + used * stretch));
                    glyph (g, bass ? 0xE062 : 0xE050, left + sp * 0.5f, yAt (top, bass ? 6 : 2));
                    static const int sharpPos[] = { 8, 5, 9, 6, 3, 7, 4 }, flatPos[] = { 4, 7, 3, 6, 2, 5, 1 };
                    for (int k = 0; k < keyCount && k < 7; ++k)
                        glyph (g, L.keySharps > 0 ? 0xE262 : 0xE260, left + sp * 3.6f + (float) k * sp * 1.05f,
                               yAt (top, (L.keySharps > 0 ? sharpPos[k] : flatPos[k]) - (bass ? 2 : 0)));
                    if (systemNo == 0)
                    {
                        const float tx = left + headerW + sp * 0.4f;
                        glyphText (g, L.numerator, tx, yAt (top, 6));
                        glyphText (g, L.denominator, tx, yAt (top, 2));
                    }
                }
                if (two)
                {
                    g.setColour (ink);
                    g.fillRect (left - 3.0f, top0, 2.0f, top1 + sp * 4.0f - top0);
                }
                // measure number
                g.setColour (ink.withAlpha (0.55f));
                g.setFont (font (10.0f));
                g.drawText (juce::String (firstBar + (int) mi), (int) left, (int) (top0 - sp * 3.2f), 40, 12, juce::Justification::left);

                float mx = first;
                for (size_t k = mi; k < mEnd; ++k)
                {
                    auto& m = L.measures[k];
                    auto& w = widths[k];
                    const float mw = w.width * stretch;
                    auto xOfPos = [&] (double p)
                    {
                        for (size_t i = 0; i < w.pos.size(); ++i) if (std::abs (w.pos[i] - p) < 1e-9) return mx + w.x[i] * stretch;
                        return mx;
                    };
                    for (int st = 0; st < 2; ++st)
                    {
                        if (m.staff[st].empty()) continue;
                        const bool bass = st == 1;
                        const float top = (L.bassOnly && bass) ? top0 : tops[st];
                        drawStaffEvents (g, m.staff[st], top, bass, xOfPos, k, st, headPos, tieStarts, mx, mw);
                    }
                    // barline
                    g.setColour (ink);
                    const float bx = mx + mw;
                    g.drawVerticalLine ((int) bx, two ? top0 : (L.bassOnly ? top0 : top0), (two ? top1 : top0) + sp * 4.0f);
                    if (k + 1 == L.measures.size()) g.fillRect (bx + 2.0f, two ? top0 : top0, 3.0f, (two ? top1 - top0 : 0.0f) + sp * 4.0f);
                    mx += mw;
                }
            }
            // ties: from each tied head to the same pitch in the next event
            g.setColour (ink);
            for (auto& [m, st, ei, pitch, p0] : tieStarts)
            {
                juce::Point<float> p1 = p0 + juce::Point<float> (sp * 3.0f, 0);
                // find the next event of this staff
                size_t mm = m, ee = ei + 1;
                if (ee >= L.measures[mm].staff[st].size()) { ++mm; ee = 0; }
                auto it = headPos.find ({ mm, st, ee, pitch });
                if (it != headPos.end() && it->second.y == p0.y) p1 = it->second;
                juce::Path arc;
                const float dir = 1.0f;
                arc.startNewSubPath (p0.x + sp * 0.7f, p0.y + sp * 0.6f * dir);
                arc.quadraticTo ((p0.x + p1.x) * 0.5f, p0.y + sp * 1.4f * dir, p1.x - sp * 0.3f, p0.y + sp * 0.6f * dir);
                g.strokePath (arc, juce::PathStrokeType (1.2f));
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                // the notes' menu, here as over the rows: on the note under the mouse, unless it is one of those selected
                for (auto& [r, id] : heads)
                    if (auto& ns = s.seq().getNotes(); r.expanded (2.0f).contains (e.position) && id >= 0 && id < ns.size() && ! s.isSelected (ns[id])) { s.selectOnly (ns[id]); s.changed(); break; }
                if (onContextMenu) onContextMenu (e);
                return;
            }
            for (auto& [r, id] : heads)
                if (r.expanded (2.0f).contains (e.position))
                {
                    auto& ns = s.seq().getNotes();
                    if (id >= 0 && id < ns.size())
                    {
                        if (e.mods.isShiftDown()) s.selected.insert (ns[id]); else s.selectOnly (ns[id]);
                        s.audition (ns[id]->getNoteNumber(), ns[id]->getVelocity());
                        s.changed();
                    }
                    return;
                }
            if (! e.mods.isShiftDown()) s.clearSelection();
        }
        std::function<void (const juce::MouseEvent&)> onContextMenu;

        /** For the tests: how many times the bars were laid out, how many lines there are, and how many were drawn last. */
        struct Work { int layouts = 0, lines = 0, drawn = 0; };
        Work work() const { return { built, (int) systems.size(), systemsDrawn }; }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown()) space = juce::jlimit (4.0f, 20.0f, space * std::exp (w.deltaY * 0.8f));
            else scrollY = juce::jlimit (0, juce::jmax (0, totalHeight - getHeight()), scrollY - wheelRows.take (ui::wheelPixels (w.deltaY, w, 200.0)));
            repaint();
        }

    private:
        ui::WheelSteps wheelRows;
        EditorState& s;
        juce::Typeface::Ptr music;
        score::Layout L;
        int firstBar = 1, totalHeight = 0, systemsDrawn = 0, built = 0;
        juce::Colour ink;
        float headW = 0;

        // where each bar's events go, and which bars each line of the page (a system) holds
        struct BarWidth { std::vector<double> pos; std::vector<float> x; float width; };
        struct System { size_t begin, end; float first, used, stretch; };
        std::vector<BarWidth> widths;
        std::vector<System> systems;
        float systemH = 100.0f;
        std::optional<juce::uint64> shownNotes;
        std::pair<float, int> shownSize { 0.0f, 0 };
        std::vector<std::pair<juce::Rectangle<float>, int>> heads;

        float headerWidth() const { return space * 4.0f + (float) std::abs (L.keySharps) * space * 1.1f; }

        size_t firstInSight() const
        {
            const float above = (float) scrollY - 30.0f - space * 4.0f;
            return above <= systemH ? 0 : (size_t) juce::jlimit (0, (int) systems.size(), (int) (above / systemH) - 1);
        }

        /** The bars, and the lines they make: worked out anew when the notes, the clip, the metre, the key, the grid, the size or the
            width have changed, not at each drawing (it was: at each step of the playhead, too). */
        void arrange()
        {
            const auto& ns = s.seq().getNotes();
            const double bar = s.barBeats();
            const double origin = std::floor (s.clipBeats().getStart() / bar + 1e-9) * bar;
            const auto& sig = s.edit.tempoSequence.getTimeSigAt (s.clip->getPosition().getStart());
            const double minBars = std::ceil ((s.clipBeats().getEnd() - origin) / bar - 1e-9);
            const double grid = s.grid() < 0.25 - 1e-9 ? 0.125 : 0.25;

            juce::uint64 h = 14695981039346656037ull;
            const auto mix = [&h] (double v) { juce::uint64 b; std::memcpy (&b, &v, sizeof (b)); h = (h ^ b) * 1099511628211ull; h ^= h >> 29; };
            for (double v : { origin, bar, minBars, grid, s.editBeatOf (0.0), (double) sig.numerator.get(), (double) sig.denominator.get(), (double) s.scale.root, (double) s.scale.type, (double) ns.size() }) mix (v);
            for (auto* n : ns) { mix (n->getNoteNumber()); mix (mt::start (n)); mix (mt::length (n)); }

            const bool sameNotes = shownNotes && *shownNotes == h;
            if (! sameNotes)
            {
                std::vector<score::InNote> in;
                in.reserve ((size_t) ns.size());
                firstBar = (int) std::lround (origin / bar) + 1;
                for (int i = 0; i < ns.size(); ++i)
                    in.push_back ({ ns[i]->getNoteNumber(), s.editBeatOf (mt::start (ns[i])) - origin, mt::length (ns[i]), i });
                L = score::layout (in, sig.numerator, sig.denominator, score::keySignature (s.scale.root, s.scale.type), grid, 60, minBars);
                shownNotes = h;
                ++built;
            }
            const std::pair<float, int> size { space, getWidth() };
            if (sameNotes && size == shownSize) return;
            if (! sameNotes || size.first != shownSize.first) measureBars();
            breakLines();
            shownSize = size;
        }

        /** Each bar's width, from the positions used in either staff. */
        void measureBars()
        {
            const float sp = space;
            widths.clear();
            widths.reserve (L.measures.size());
            std::vector<double> p;
            for (auto& m : L.measures)
            {
                p.assign ({ 0.0, m.lengthQ });
                for (int st = 0; st < 2; ++st) for (auto& e : m.staff[st]) p.push_back (e.pos);
                std::sort (p.begin(), p.end());
                p.erase (std::unique (p.begin(), p.end()), p.end());
                BarWidth w;
                w.pos = p;
                float x = sp * 1.6f;
                for (size_t i = 0; i < w.pos.size(); ++i)
                {
                    w.x.push_back (x);
                    if (i + 1 < w.pos.size())
                    {
                        const double d = w.pos[i + 1] - w.pos[i];
                        bool acc = false;
                        for (int st = 0; st < 2; ++st) for (auto& e : m.staff[st]) if (std::abs (e.pos - w.pos[i + 1]) < 1e-9) for (auto& hd : e.heads) acc = acc || hd.accidental != 99;
                        x += sp * (2.2f + 3.4f * (float) std::sqrt (d)) + (acc ? sp * 1.2f : 0.0f);
                    }
                }
                w.width = x + sp * 0.6f;
                widths.push_back (std::move (w));
            }
        }

        /** Which bars go on which line. */
        void breakLines()
        {
            const float sp = space, left = 24.0f, right = (float) getWidth() - 24.0f;
            systemH = (L.grand ? sp * 8.0f + sp * 10.0f : sp * 4.0f) + sp * 9.0f;
            systems.clear();
            for (size_t mi = 0; mi < L.measures.size();)
            {
                System y;
                y.begin = mi;
                y.first = left + headerWidth() + (systems.empty() ? sp * 3.0f : 0.0f);
                y.used = 0;
                size_t end = mi;
                while (end < L.measures.size() && (end == mi || y.first + y.used + widths[end].width <= right)) y.used += widths[end++].width;
                y.end = end;
                y.stretch = end >= L.measures.size() ? 1.0f : (right - y.first) / juce::jmax (1.0f, y.used);
                systems.push_back (y);
                mi = end;
            }
            totalHeight = (int) (30.0f + (float) systems.size() * systemH + 20.0f);
        }

        float yAt (float top, int pos) const { return top + space * 4.0f - (float) pos * space * 0.5f; }

        juce::Font musicFont() const
        {
            // Bravura's em is four staff spaces
            if (music != nullptr) return juce::Font (juce::FontOptions (music)).withHeight (space * 4.0f * fontScale());
            return font (space * 2.0f);
        }

        float fontScale() const
        {
            static float k = 0;
            if (k == 0 && music != nullptr)
            {
                // ink height of the five-line staff glyph (exactly one em)
                juce::GlyphArrangement ga;
                ga.addLineOfText (juce::Font (juce::FontOptions (music)).withHeight (100.0f), juce::String::charToString ((juce::juce_wchar) 0xE014), 0, 0);
                juce::Path p;
                ga.createPath (p);
                const float h = p.getBounds().getHeight();
                k = h > 1 ? 100.0f / h : 1.0f;
            }
            return k == 0 ? 1.0f : k;
        }

        void glyph (juce::Graphics& g, juce::juce_wchar c, float x, float baseline, juce::Colour col = {})
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (musicFont(), juce::String::charToString (c), x, baseline);
            g.setColour (col.isTransparent() ? ink : col);
            ga.draw (g);
        }

        float glyphWidth (juce::juce_wchar c)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (musicFont(), juce::String::charToString (c), 0, 0);
            juce::Path p;
            ga.createPath (p);
            return p.getBounds().getRight();
        }

        void glyphText (juce::Graphics& g, int number, float x, float baseline)
        {
            juce::String t;
            for (auto ch : juce::String (number)) t += juce::String::charToString ((juce::juce_wchar) (0xE080 + (ch - '0')));
            juce::GlyphArrangement ga;
            ga.addLineOfText (musicFont(), t, x, baseline);
            g.setColour (ink);
            ga.draw (g);
        }

        template <typename XOf>
        void drawStaffEvents (juce::Graphics& g, const std::vector<score::Event>& evs, float top, bool bass, XOf xOfPos, size_t mIndex, int staff,
                              std::map<std::tuple<size_t, int, size_t, int>, juce::Point<float>>& headPos,
                              std::vector<std::tuple<size_t, int, size_t, int, juce::Point<float>>>& tieStarts, float mx, float mw)
        {
            using score::Value;
            const float sp = space;
            // beam groups: consecutive 8ths / 16ths within one beat
            std::vector<int> group (evs.size(), -1);
            {
                int gid = 0;
                size_t i = 0;
                while (i < evs.size())
                {
                    auto beamable = [&] (const score::Event& e) { return ! e.rest && (e.value == Value::eighth || e.value == Value::sixteenth || e.value == Value::thirtySecond); };
                    if (! beamable (evs[i])) { ++i; continue; }
                    const double beat = std::floor (evs[i].pos + 1e-9);
                    size_t j = i;
                    while (j + 1 < evs.size() && beamable (evs[j + 1]) && std::floor (evs[j + 1].pos + 1e-9) == beat) ++j;
                    if (j > i) { for (size_t k = i; k <= j; ++k) group[k] = gid; ++gid; }
                    i = j + 1;
                }
            }
            std::map<int, std::vector<std::pair<float, float>>> beamStems;   // group -> (stem x, stem end y)
            std::map<int, bool> groupUp;
            for (size_t i = 0; i < evs.size(); ++i)
                if (group[i] >= 0)
                {
                    double avg = 0;
                    for (size_t k = 0; k < evs.size(); ++k) if (group[k] == group[i]) for (auto& h : evs[k].heads) avg += h.staffPos - 4;
                    groupUp[group[i]] = avg < 0;
                }

            for (size_t i = 0; i < evs.size(); ++i)
            {
                const auto& e = evs[i];
                const float x = e.wholeMeasureRest ? mx + mw * 0.5f - sp : xOfPos (e.pos);
                if (e.rest)
                {
                    if (e.wholeMeasureRest) { glyph (g, 0xE4E3, x, yAt (top, 6)); continue; }
                    const juce::juce_wchar rg = e.value == Value::whole ? 0xE4E3 : e.value == Value::half ? 0xE4E4 : e.value == Value::quarter ? 0xE4E5
                                              : e.value == Value::eighth ? 0xE4E6 : e.value == Value::sixteenth ? 0xE4E7 : 0xE4E8;
                    glyph (g, rg, x, yAt (top, e.value == Value::whole ? 6 : 4));
                    if (e.dotted) glyph (g, 0xE1E7, x + sp * 1.6f, yAt (top, 5));
                    continue;
                }
                // ledger lines
                int lo = 100, hi = -100;
                for (auto& h : e.heads) { lo = juce::jmin (lo, h.staffPos); hi = juce::jmax (hi, h.staffPos); }
                g.setColour (ink);
                for (int p = -2; p >= lo; p -= 2) g.drawHorizontalLine ((int) yAt (top, p), x - sp * 0.4f, x + headW + sp * 0.4f);
                for (int p = 10; p <= hi; p += 2) g.drawHorizontalLine ((int) yAt (top, p), x - sp * 0.4f, x + headW + sp * 0.4f);
                const bool up = group[i] >= 0 ? groupUp[group[i]] : ((lo + hi) * 0.5f < 4.0f);
                const juce::juce_wchar hg = e.value == Value::whole ? 0xE0A2 : e.value == Value::half ? 0xE0A3 : 0xE0A4;
                int prevPos = -1000;
                for (size_t hIdx = 0; hIdx < e.heads.size(); ++hIdx)
                {
                    const auto& h = e.heads[hIdx];
                    // seconds in a chord: the upper head goes to the other side of the stem
                    const bool shifted = h.staffPos - prevPos == 1;
                    prevPos = shifted ? -1000 : h.staffPos;
                    const float hx = x + (shifted ? (up ? headW : -headW) : 0.0f);
                    const float hy = yAt (top, h.staffPos);
                    const bool sel = selectedId (h.id);
                    const auto col = sel ? colours::accent : ink;
                    if (h.accidental != 99)
                        glyph (g, h.accidental > 0 ? 0xE262 : h.accidental < 0 ? 0xE260 : 0xE261, x - sp * 1.35f, hy, col);
                    glyph (g, hg, hx, hy, col);
                    heads.push_back ({ juce::Rectangle<float> (hx, hy - sp * 0.5f, headW, sp), h.id });
                    if (e.dotted) glyph (g, 0xE1E7, x + headW + sp * 0.35f, h.staffPos % 2 == 0 ? hy - sp * 0.5f : hy, col);
                    headPos[{ mIndex, staff, i, h.pitch }] = { hx, hy };
                    if (e.tieToNext) tieStarts.push_back ({ mIndex, staff, i, h.pitch, juce::Point<float> (hx, hy) });
                }
                if (e.value == Value::whole) continue;
                // stem
                const float stemX = up ? x + headW - 0.6f : x + 0.6f;
                const float yLo = yAt (top, lo), yHi = yAt (top, hi);
                float yEnd = up ? yHi - sp * 3.5f : yLo + sp * 3.5f;
                if (up && yEnd > yAt (top, 4)) yEnd = yAt (top, 4);     // reach the middle line
                if (! up && yEnd < yAt (top, 4)) yEnd = yAt (top, 4);
                if (group[i] >= 0) { beamStems[group[i]].push_back ({ stemX, up ? yHi : yLo }); continue; }
                g.setColour (ink);
                g.drawLine (stemX, up ? yLo : yHi, stemX, yEnd, 1.1f);
                if (e.value == Value::eighth)       glyph (g, up ? 0xE240 : 0xE241, stemX - 0.6f, yEnd);
                if (e.value == Value::sixteenth)    glyph (g, up ? 0xE242 : 0xE243, stemX - 0.6f, yEnd);
                if (e.value == Value::thirtySecond) glyph (g, up ? 0xE244 : 0xE245, stemX - 0.6f, yEnd);
            }
            // beams: a level line at the extreme stem end, a second beam between sixteenths
            for (auto& [gid, stems] : beamStems)
            {
                const bool up = groupUp[gid];
                float beamY = up ? 1e9f : -1e9f;
                for (auto& [sx, sy] : stems) beamY = up ? juce::jmin (beamY, sy - sp * 3.5f) : juce::jmax (beamY, sy + sp * 3.5f);
                g.setColour (ink);
                for (auto& [sx, sy] : stems) g.drawLine (sx, sy, sx, beamY, 1.1f);
                const float th = sp * 0.5f;
                g.fillRect (juce::Rectangle<float> (stems.front().first - 0.5f, up ? beamY : beamY - th, stems.back().first - stems.front().first + 1.0f, th));
                // second beam where neighbouring notes are sixteenths
                std::vector<const score::Event*> members;
                for (size_t k = 0; k < evs.size(); ++k) if (group[k] == gid) members.push_back (&evs[k]);
                for (size_t k = 0; k + 1 < members.size() && k + 1 < stems.size(); ++k)
                    if (members[k]->value >= Value::sixteenth && members[k + 1]->value >= Value::sixteenth)
                        g.fillRect (juce::Rectangle<float> (stems[k].first - 0.5f, up ? beamY + th * 1.6f : beamY - th * 2.6f,
                                                            stems[k + 1].first - stems[k].first + 1.0f, th));
            }
        }

        bool selectedId (int id)
        {
            auto& ns = s.seq().getNotes();
            return id >= 0 && id < ns.size() && s.isSelected (ns[id]);
        }
    };
}

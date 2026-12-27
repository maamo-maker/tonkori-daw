#pragma once

#include "midi/MidiEditorCore.h"
#include "midi/NoteExpression.h"

/*  A lane under the notes for what each note does by itself: its bend, slide or pressure (editing feel, 2). The selected notes'
    lines can be drawn, the others stand behind them. */

namespace tonkori::midiedit
{
    class ExpressionLane : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        using Kind = tonkori::expression::Kind;
        using Line = tonkori::expression::Line;

        ExpressionLane (EditorState& st, int& shows) : s (st), type (shows)
        {
            setOpaque (true);
            setTooltip ("Each note's own line. Click it to put a point there, drag a point, click a point to take it out. Shift: finely. Cmd: on the grid, and a bend on whole semitones. "
                        "Opt on the line bends the way between two points; Opt on a point makes the whole line larger or smaller. With Draw, steps on the grid.");
        }
        static bool shows (int type) { return type <= EditorState::laneBend && type >= EditorState::lanePressure; }
        static Kind kindOf (int type) { return type == EditorState::laneBend ? Kind::bend : type == EditorState::laneSlide ? Kind::slide : Kind::pressure; }
        Kind kind() const { return kindOf (type); }

        std::function<void (const juce::MouseEvent&)> onContextMenu;
        std::function<void (const juce::String&)> onReadout;
        std::function<void (te::MidiNote*)> onHover;
        std::function<void (double)> onResize;
        std::function<void (const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;

        /** How far a bend goes from the middle to the edge, in semitones: as chosen, or the least that holds every bend. */
        static inline int bendRange = 0;
        float range() const
        {
            if (kind() != Kind::bend) return 1.0f;
            if (bendRange > 0) return (float) bendRange;
            float most = 2.0f;
            for (auto* n : s.clip->getSequence().getNotes()) for (auto& [beat, semis] : tonkori::mpe::bendPoints (*n)) most = juce::jmax (most, std::abs (semis));
            for (auto [n, line] : lines) for (auto& p : line) most = juce::jmax (most, std::abs (p.value));
            for (float r : { 2.0f, 7.0f, 12.0f, 24.0f }) if (most <= r + 0.01f) return r;
            return 48.0f;
        }
        float yOf (float v) const
        {
            const float h = (float) getHeight() - 10.0f;
            return kind() == Kind::bend ? 5.0f + h * 0.5f * (1.0f - v / shownRange()) : 5.0f + h * (1.0f - v);
        }
        float valueAt (float y) const
        {
            const float h = juce::jmax (1.0f, (float) getHeight() - 10.0f);
            return kind() == Kind::bend ? juce::jlimit (-shownRange(), shownRange(), (1.0f - (y - 5.0f) / (h * 0.5f)) * shownRange()) : juce::jlimit (0.0f, 1.0f, 1.0f - (y - 5.0f) / h);
        }
        juce::String said (float v) const { return kind() == Kind::bend ? (v > 0 ? "+" : "") + juce::String (v, 2) : juce::String (juce::roundToInt (v * 127.0f)); }

        Line lineOf (te::MidiNote& n) const { for (auto& [m, l] : lines) if (m == &n) return l; return tonkori::expression::read (n, kind()); }
        bool canEdit (te::MidiNote* n) const { return s.selected.empty() || s.isSelected (n); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::bg);
            const auto near = g.getClipBounds().toFloat().expanded (8.0f);
            const auto k = kind();
            const float r = shownRange();
            if (k == Kind::bend)
                for (int v = (int) -r; v <= (int) r; ++v)
                {
                    if (v != 0 && r > 12.0f && v % 12 != 0) continue;
                    g.setColour (v == 0 ? colours::lineStrong : v % 12 == 0 ? colours::line : colours::line.withAlpha (0.45f));
                    g.drawHorizontalLine ((int) yOf ((float) v), 0.0f, (float) getWidth());
                }
            else
            {
                g.setColour (colours::line);
                for (float v : { 0.25f, 0.5f, 0.75f }) g.drawHorizontalLine ((int) yOf (v), 0.0f, (float) getWidth());
            }
            const Place place (s);
            const auto base = clipColour (s);
            // first those that stand behind, then those that can be drawn
            for (const bool front : { false, true })
                for (auto* n : s.seq().getNotes())
                {
                    if (canEdit (n) != front) continue;
                    const float x0 = place.x (mt::start (n)), x1 = place.x (mt::start (n) + mt::length (n));
                    if (x0 > near.getRight()) break;
                    if (x1 < near.getX()) continue;
                    const bool chosen = s.isSelected (n);
                    g.setColour (base.withAlpha (chosen ? 0.16f : 0.06f));
                    g.fillRect (x0, 0.0f, x1 - x0, (float) getHeight());
                    g.setColour (base.withAlpha (chosen ? 0.6f : 0.25f));
                    g.fillRect (x0, 0.0f, 1.0f, (float) getHeight());
                    const auto l = lineOf (*n);
                    const auto c = front ? noteColour (n->getVelocity(), base, chosen) : colours::textFaint;
                    g.setColour (c.withAlpha (l.empty() ? 0.35f : front ? 0.95f : 0.4f));
                    g.strokePath (path (l, x0, x1), juce::PathStrokeType (chosen ? 1.8f : 1.3f));
                    if (! front || (x1 - x0) < 12.0f) continue;
                    for (size_t i = 0; i < l.size(); ++i)
                    {
                        const juce::Point<float> at (x0 + (float) (l[i].beat * s.pxPerBeat), yOf (l[i].value));
                        const bool lit = over.note == n && over.point == (int) i;
                        g.setColour (lit ? colours::text : c);
                        g.fillEllipse (juce::Rectangle<float> (lit ? 8.0f : 6.0f, lit ? 8.0f : 6.0f).withCentre (at));
                    }
                }
            if (! s.clip->getMPEMode())
            {
                g.setColour (colours::textDim);
                g.setFont (font (10.5f));
                g.drawText ("Heard when the clip plays as MPE: click here to turn it on", hint(), juce::Justification::centredLeft, true);
            }
            g.setColour (colours::lineStrong);
            g.drawHorizontalLine (0, 0.0f, (float) getWidth());
        }

        /** What is under the mouse: a point of a line, or a line (and the stretch of it). */
        struct Over { te::MidiNote* note = nullptr; int point = -1, segment = -1; };
        Over at (juce::Point<float> p)
        {
            const Place place (s);
            Over best;
            float nearest = 8.0f;
            for (const bool points : { true, false })
            {
                for (auto* n : s.seq().getNotes())
                {
                    const float x0 = place.x (mt::start (n)), x1 = place.x (mt::start (n) + mt::length (n));
                    if (x0 > p.x + 8.0f) break;
                    if (x1 < p.x - 8.0f || ! canEdit (n)) continue;
                    const auto l = lineOf (*n);
                    if (points)
                    {
                        for (size_t i = 0; i < l.size(); ++i)
                            if (const float d = p.getDistanceFrom ({ x0 + (float) (l[i].beat * s.pxPerBeat), yOf (l[i].value) }); d < nearest) { nearest = d; best = { n, (int) i, -1 }; }
                    }
                    else if (p.x >= x0 && p.x <= x1)
                    {
                        const double b = (p.x - x0) / s.pxPerBeat;
                        if (const float d = std::abs (p.y - yOf (tonkori::expression::valueAt (l, b, kind()))); d < nearest)
                        {
                            nearest = d;
                            int seg = -1;
                            for (size_t i = 0; i + 1 < l.size(); ++i) if (b >= l[i].beat && b <= l[i + 1].beat) seg = (int) i;
                            best = { n, -1, seg };
                        }
                    }
                }
                if (best.note != nullptr) return best;
            }
            return best;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto now = at (e.position);
            if (now.note != over.note || now.point != over.point)
            {
                over = now;
                if (onHover) onHover (over.note);
                repaint();
            }
            say (e.position);
            setMouseCursor (over.point >= 0 ? juce::MouseCursor::DraggingHandCursor : over.note != nullptr ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
        }
        void mouseExit (const juce::MouseEvent&) override { over = {}; if (onHover) onHover (nullptr); if (onReadout) onReadout ({}); repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { menuAt = at (e.position); if (onContextMenu) onContextMenu (e); return; }
            if (! s.clip->getMPEMode() && hint().toFloat().contains (e.position)) { s.begin ("Play as MPE"); s.clip->setMPEMode (true); s.changed(); return; }
            drag = {};
            lines.clear();
            drag.removals = s.removals;
            drag.from = e.position;
            held = range();
            if (s.tool == Tool::draw) { drag.mode = Drag::inSteps; drag.last = e.position; begin(); steps (e.position, e.position); return; }
            auto hit = at (e.position);
            if (hit.note == nullptr)
            {
                // beside every line: a point here, in the one note it can only mean; else the note under the mouse is chosen
                auto* n = only (e.position.x);
                if (n == nullptr) { s.clearSelection(); s.changed(); return; }
                if (! s.isSelected (n)) { s.selectOnly (n); s.changed(); return; }
                hit = { n, -1, -1 };
            }
            drag.note = hit.note;
            auto l = lineOf (*hit.note);
            if (e.mods.isAltDown() && hit.point >= 0)
            {
                drag.mode = Drag::onScale;
                for (auto* n : s.isSelected (hit.note) ? s.selection() : mt::Notes { hit.note }) lines.push_back ({ n, lineOf (*n) });
            }
            else if (e.mods.isAltDown() && hit.segment >= 0) { drag.mode = Drag::onCurve; drag.point = hit.segment; lines.push_back ({ hit.note, l }); }
            else
            {
                drag.mode = Drag::onPoint;
                drag.point = hit.point;
                if (hit.point < 0)
                {
                    const double b = beatIn (*hit.note, e.position.x, false);
                    if (l.empty()) l.push_back ({ 0.0, tonkori::expression::rest (kind()) });
                    const tonkori::expression::Point p { b, hit.segment >= 0 || near (e.position, *hit.note) ? tonkori::expression::valueAt (l, b, kind()) : valueAt (e.position.y) };
                    const auto it = std::upper_bound (l.begin(), l.end(), p, [] (auto& a, auto& c) { return a.beat < c.beat; });
                    drag.point = (int) std::distance (l.begin(), it);
                    l.insert (it, p);
                    drag.added = true;
                }
                lines.push_back ({ hit.note, l });
            }
            begin();
            for (auto& [n, line] : lines) drag.was.push_back (line);
            if (drag.added) put();
            say (e.position);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag.mode == Drag::none || e.mods.isPopupMenu()) return;
            if (drag.removals != s.removals) { lines.clear(); drag = {}; return; }
            if (drag.mode == Drag::inSteps) { steps (drag.last, e.position); drag.last = e.position; return; }
            if (! drag.moved && e.getDistanceFromDragStart() < 3) return;
            drag.moved = true;
            if (drag.mode == Drag::onScale)
            {
                const float by = std::pow (2.0f, -(float) e.getDistanceFromDragStartY() / 60.0f);
                for (size_t i = 0; i < lines.size(); ++i) lines[i].second = tonkori::expression::scaled (drag.was[i], kind(), by);
            }
            else if (drag.mode == Drag::onCurve)
            {
                auto& l = lines.front().second;
                const auto& w = drag.was.front();
                const auto i = (size_t) drag.point;
                const float up = w[i + 1].value >= w[i].value ? 1.0f : -1.0f;              // (the line follows the hand, whichever way it goes)
                l[i].curve = juce::jlimit (-1.0f, 1.0f, w[i].curve + up * (float) e.getDistanceFromDragStartY() / 70.0f);
            }
            else
            {
                auto& l = lines.front().second;
                const auto i = (size_t) drag.point;
                const auto& w = drag.was.front()[i];
                const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
                float v = valueAt (yOf (w.value) + (float) e.getDistanceFromDragStartY() * fine);
                double b = e.mods.isShiftDown() ? w.beat : juce::jlimit (0.0, mt::length (drag.note), w.beat + e.getDistanceFromDragStartX() / s.pxPerBeat);
                if (e.mods.isCommandDown())
                {
                    b = juce::jlimit (0.0, mt::length (drag.note), std::round ((b + s.beatOf (*drag.note)) / s.grid()) * s.grid() - s.beatOf (*drag.note));
                    if (kind() == Kind::bend) v = std::round (v);
                }
                if (i > 0) b = juce::jmax (b, l[i - 1].beat + 1.0 / 256.0);
                if (i + 1 < l.size()) b = juce::jmin (b, l[i + 1].beat - 1.0 / 256.0);
                l[i] = { b, v, l[i].curve };
            }
            put();
            if (onReadout) onReadout (said (lines.front().second[(size_t) juce::jlimit (0, (int) lines.front().second.size() - 1, juce::jmax (0, drag.point))].value));
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (drag.mode == Drag::none) return;
            if (drag.removals == s.removals)
            {
                // a click on a point takes it out
                if (drag.mode == Drag::onPoint && ! drag.moved && ! drag.added)
                {
                    auto& l = lines.front().second;
                    l.erase (l.begin() + drag.point);
                    if (l.size() == 1 && l.front().beat == 0.0 && l.front().value == tonkori::expression::rest (kind())) l.clear();
                    drag.moved = true;
                }
                keep (drag.moved || drag.added || drag.mode == Drag::inSteps);
            }
            drag = {};
            lines.clear();
            held = 0.0f;
            s.dragEnd();
            s.changed();
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isAltDown()) { if (onResize) onResize (ui::wheelPixels (w.deltaY, w, 60.0)); }
            else if (onWheel) onWheel (e, w);
        }

        void refresh() { if (isVisible()) repaint(); }

        /** The point the menu was opened on, set to a number. */
        std::optional<float> menuValue() const { if (menuAt.note == nullptr || menuAt.point < 0) return {}; return lineOf (*menuAt.note)[(size_t) menuAt.point].value; }
        void setMenuValue (float v)
        {
            if (menuAt.note == nullptr || menuAt.point < 0 || ! s.seq().getNotes().contains (menuAt.note)) return;
            auto l = lineOf (*menuAt.note);
            if (menuAt.point >= (int) l.size()) return;
            l[(size_t) menuAt.point].value = juce::jlimit (tonkori::expression::lowest (kind()), tonkori::expression::highest (kind()), v);
            s.begin (tonkori::expression::nameOf (kind()));
            tonkori::expression::write (*menuAt.note, kind(), l, s.um());
            s.changed();
        }

    private:
        struct Drag
        {
            enum Mode { none, onPoint, onCurve, onScale, inSteps } mode = none;
            te::MidiNote* note = nullptr;
            int point = -1, removals = 0;
            bool added = false, moved = false;
            juce::Point<float> from, last;
            std::vector<Line> was;
        } drag;

        float shownRange() const { return held > 0.0f ? held : range(); }
        juce::Rectangle<int> hint() const { return { 8, getHeight() - 18, 330, 16 }; }
        double beatIn (te::MidiNote& n, float x, bool onGrid) const
        {
            double b = s.viewStart + x / s.pxPerBeat;
            if (onGrid) b = std::round (b / s.grid()) * s.grid();
            return juce::jlimit (0.0, mt::length (&n), b - s.beatOf (n));
        }
        bool near (juce::Point<float> p, te::MidiNote& n) const { return std::abs (p.y - yOf (tonkori::expression::valueAt (lineOf (n), beatIn (n, p.x, false), kind()))) < 8.0f; }
        /** The note whose time this is, when it can only be one: of those selected if any is, else of all. */
        te::MidiNote* only (float x) const
        {
            const double b = s.viewStart + x / s.pxPerBeat;
            te::MidiNote* found = nullptr;
            for (const bool selected : { true, false })
            {
                for (auto* n : s.clip->getSequence().getNotes())
                    if (const double a = s.beatOf (*n); a <= b && b < a + mt::length (n) && s.isSelected (n) == selected) { if (found != nullptr && selected) return nullptr; found = n; }
                if (found != nullptr) return found;
            }
            return nullptr;
        }
        juce::Path path (const Line& l, float x0, float x1) const
        {
            juce::Path p;
            const auto k = kind();
            const float w = (float) s.pxPerBeat;
            p.startNewSubPath (x0, yOf (tonkori::expression::valueAt (l, 0.0, k)));
            for (size_t i = 0; i < l.size(); ++i)
            {
                p.lineTo (juce::jmin (x1, x0 + (float) l[i].beat * w), yOf (l[i].value));
                if (i + 1 < l.size() && l[i].curve != 0.0f)
                    for (int q = 1; q < 16; ++q) { const double b = l[i].beat + (l[i + 1].beat - l[i].beat) * q / 16.0; p.lineTo (juce::jmin (x1, x0 + (float) b * w), yOf (tonkori::expression::valueAt (l, b, k))); }
            }
            p.lineTo (x1, yOf (tonkori::expression::valueAt (l, 1.0e6, k)));
            return p;
        }
        void say (juce::Point<float> p)
        {
            if (! onReadout) return;
            if (over.note == nullptr) { onReadout ({}); return; }
            const auto l = lineOf (*over.note);
            onReadout (said (over.point >= 0 && over.point < (int) l.size() ? l[(size_t) over.point].value : tonkori::expression::valueAt (l, beatIn (*over.note, p.x, false), kind())));
        }

        // While the hand works the lines are written as they go, for the ear; let go, the notes are put back as they were and
        // the last lines written once more, as one step of Undo.
        void begin() { before.clear(); s.begin (tonkori::expression::nameOf (kind())); }
        void put()
        {
            for (auto& [n, l] : lines)
            {
                if (std::none_of (before.begin(), before.end(), [n = n] (auto& b) { return b.first == n; })) before.push_back ({ n, n->state.createCopy() });
                tonkori::expression::write (*n, kind(), l, nullptr);
            }
            s.dragStep();
            repaint();
            s.notesChanged();
        }
        void keep (bool changed)
        {
            for (auto& [n, was] : before)
            {
                auto v = n->state;
                const auto& list = tonkori::expression::listId (kind());
                for (int i = v.getNumChildren(); --i >= 0;) if (v.getChild (i).hasType (list)) v.removeChild (i, nullptr);
                for (const auto& c : was) if (c.hasType (list)) v.addChild (c.createCopy(), -1, nullptr);
                const auto& start = tonkori::expression::startId (kind());
                if (was.hasProperty (start)) v.setProperty (start, was[start], nullptr); else v.removeProperty (start, nullptr);
            }
            before.clear();
            if (changed) for (auto& [n, l] : lines) tonkori::expression::write (*n, kind(), l, s.um());
        }

        /** Draw: a level step for each step of the grid the hand crosses, in every note there that can be drawn. */
        void steps (juce::Point<float> a, juce::Point<float> b)
        {
            const double g = s.grid(), b0 = s.viewStart + a.x / s.pxPerBeat, b1 = s.viewStart + b.x / s.pxPerBeat;
            const auto q0 = (juce::int64) std::floor (juce::jmin (b0, b1) / g), q1 = (juce::int64) std::floor (juce::jmax (b0, b1) / g);
            for (auto q = q0; q <= q1; ++q)
            {
                const double u = std::abs (b1 - b0) < 1.0e-9 ? 1.0 : juce::jlimit (0.0, 1.0, ((double) q * g + g * 0.5 - b0) / (b1 - b0));
                const float v = valueAt (a.y + (b.y - a.y) * (float) u);
                for (auto* n : s.seq().getNotes())
                {
                    const double at = s.beatOf (*n), len = mt::length (n), from = juce::jmax (0.0, (double) q * g - at), to = juce::jmin (len, (double) (q + 1) * g - at);
                    if (to - from < 1.0e-6 || ! canEdit (n)) continue;
                    auto it = std::find_if (lines.begin(), lines.end(), [n] (auto& x) { return x.first == n; });
                    if (it == lines.end()) { lines.push_back ({ n, tonkori::expression::read (*n, kind()) }); it = std::prev (lines.end()); }
                    step (it->second, from, to, len, v);
                }
            }
            put();
            if (onReadout) onReadout (said (valueAt (b.y)));
        }
        void step (Line& l, double from, double to, double len, float v) const
        {
            constexpr double edge = 1.0 / 256.0;
            const auto k = kind();
            const float was0 = tonkori::expression::valueAt (l, from - edge, k), was1 = tonkori::expression::valueAt (l, to, k);
            l.erase (std::remove_if (l.begin(), l.end(), [&] (auto& p) { return p.beat >= from - edge * 1.5 && p.beat < to - edge * 0.5; }), l.end());
            if (from > edge) l.push_back ({ from - edge, was0 });
            l.push_back ({ from, v });
            l.push_back ({ to - edge, v });
            if (to < len - 1.0e-6 && std::none_of (l.begin(), l.end(), [&] (auto& p) { return std::abs (p.beat - to) < edge * 0.5; })) l.push_back ({ to, was1 });
            std::sort (l.begin(), l.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        }

        EditorState& s;
        int& type;
        Over over, menuAt;
        std::vector<std::pair<te::MidiNote*, Line>> lines;             // those in the hand
        std::vector<std::pair<te::MidiNote*, juce::ValueTree>> before;
        float held = 0.0f;                                             // the range while a hand works: it does not change under it
    };
}

#pragma once
// Window > Routing: the whole session's routing on one sheet. A row is a track's sound, a column is where it can go: the main
// output, the buses, then every other track. A square is the track's output, a disc is a send, its fill the level. Click for a
// send, Option-click for the output, drag up or down on a send for its level. A place that would make a track hear itself is
// struck through and takes nothing. The rules are model/Routing.h's; everything here is one step of Undo.

#include <JuceHeader.h>
#include "../model/Routing.h"
#include "../model/Groups.h"
#include "../model/LinkGroups.h"
#include "ContextMenu.h"
#include "Theme.h"

namespace tonkori::ui
{
    class RoutingPanel : public juce::Component, private juce::Timer, private juce::ScrollBar::Listener, private juce::ValueTree::Listener
    {
    public:
        struct Hooks
        {
            std::function<te::Edit*()> edit;                     // the session now open
            std::function<void (te::AudioTrack&)> show;          // selected, in the arrangement and the mixer
            std::function<void()> changed;                       // the arrangement and the mixer draw again
        };

        explicit RoutingPanel (Hooks h) : hooks (std::move (h))
        {
            setComponentID ("routing.panel");
            for (auto* b : { &across, &down }) { addAndMakeVisible (b); b->setAutoHide (true); b->addListener (this); }
            setSize (760, 520);
            readAgain();
            startTimerHz (10);
        }
        ~RoutingPanel() override { watched.removeListener (this); }

        //==============================================================================
        // What the mouse does, by track: a column with no track is the main output. (The robot uses these too.)

        /** A send made (at 0 dB, after the fader), or the one there taken off. */
        void toggleSend (te::EditItemID from, te::EditItemID to)
        {
            auto* e = hooks.edit();
            auto* f = track (from);
            auto* t = track (to);
            if (e == nullptr || f == nullptr || t == nullptr) return;
            if (auto* s = sendBetween (*f, *t))
            {
                e->getUndoManager().beginNewTransaction ("Remove Send");
                te::Plugin::Ptr keep (s);
                s->deleteFromParent();
                routing::tidy (*e);
                done (f->getName() + " no longer sends to " + t->getName());
                return;
            }
            e->getUndoManager().beginNewTransaction ("Add Send");
            const bool ok = routing::sendTo (*f, *t) != nullptr;
            done (ok ? f->getName() + " sends to " + t->getName() + " at 0 dB, after its fader" : why (*f, *t));
        }

        /** The row's track plays into the column's, or to the main output. */
        void setOutput (te::EditItemID from, te::EditItemID to)
        {
            auto* e = hooks.edit();
            auto* f = track (from);
            if (e == nullptr || f == nullptr) return;
            auto* t = track (to);
            for (auto& d : routing::destinationsFor (*f))
                if (t != nullptr ? d.track == t : d.master)
                {
                    e->getUndoManager().beginNewTransaction ("Track Output");
                    routing::setDestination (*f, d);
                    done (f->getName() + " plays into " + (t != nullptr ? t->getName() : juce::String ("the main output")));
                    return;
                }
            if (t != nullptr) done (why (*f, *t));
        }

        juce::String saidText() const { return said.isNotEmpty() ? said : read; }

        /** Where the cell is on the panel, or an empty rectangle when it is scrolled out of sight. */
        juce::Rectangle<int> cellFor (te::EditItemID from, te::EditItemID to) const
        {
            for (int r = 0; r < (int) rows.size(); ++r)
                if (rows[(size_t) r].id == from)
                    for (int c = 0; c < (int) cols.size(); ++c)
                        if (cols[(size_t) c].id == to) { const auto b = cell (r, c); return grid().contains (b.getCentre()) ? b : juce::Rectangle<int>(); }
            return {};
        }

        //==============================================================================
        void resized() override
        {
            auto r = getLocalBounds().withTrimmedBottom (readoutHeight);
            down.setBounds (r.removeFromRight (barSize).withTrimmedTop (headHeight));
            across.setBounds (r.removeFromBottom (barSize).withTrimmedLeft (nameWidth));
            setBars();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            const auto area = grid();
            if (rows.empty())
            {
                g.setColour (colours::textFaint);
                g.setFont (font (13.0f));
                g.drawText ("The session has no tracks yet", getLocalBounds(), juce::Justification::centred);
                return;
            }
            const int r0 = juce::jmax (0, scrollY() / cellSize), r1 = juce::jmin ((int) rows.size(), (scrollY() + area.getHeight()) / cellSize + 1);
            const int c0 = juce::jmax (0, columnAt (scrollX())), c1 = juce::jmin ((int) cols.size(), columnAt (scrollX() + area.getWidth()) + 1);

            {
                juce::Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (area);
                // the sheet: the row and the column under the mouse lit, so a place far from the names can be read
                if (over.y >= 0) { g.setColour (colours::text.withAlpha (0.05f)); g.fillRect (area.withY (cell (over.y, 0).getY()).withHeight (cellSize)); }
                if (over.x >= 0) { g.setColour (colours::text.withAlpha (0.05f)); g.fillRect (area.withX (cell (0, over.x).getX()).withWidth (cellSize)); }
                for (int r = r0; r < r1; ++r)
                    for (int c = c0; c < c1; ++c)
                        paintCell (g, r, c);
            }
            {
                // the columns' names, read upwards
                juce::Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (area.getX(), 0, area.getWidth() + 40, headHeight);
                for (int c = c0; c < c1; ++c)
                {
                    const auto& col = cols[(size_t) c];
                    const auto x = cell (0, c).getX();
                    const float cx = (float) x + (float) cellSize * 0.5f;
                    g.setColour (over.x == c ? colours::text : col.kind == Kind::main ? colours::text : colours::textDim);
                    g.setFont (font (12.0f, col.kind == Kind::main));
                    juce::Graphics::ScopedSaveState turned (g);
                    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, cx, (float) headHeight - 8.0f));
                    g.drawText (col.name, juce::Rectangle<float> (cx, (float) headHeight - 8.0f - 8.0f, (float) headHeight - 16.0f, 16.0f), juce::Justification::centredLeft, true);
                }
                // the colour of each under its name, as on the mixer's strips
                for (int c = c0; c < c1; ++c)
                {
                    g.setColour (cols[(size_t) c].colour);
                    g.fillRect ((float) cell (0, c).getX() + 3.0f, (float) headHeight - 3.0f, (float) cellSize - 6.0f, 1.5f);
                }
            }
            {
                juce::Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (0, headHeight, nameWidth, area.getHeight());
                for (int r = r0; r < r1; ++r)
                {
                    const auto& row = rows[(size_t) r];
                    const auto y = cell (r, 0).getY();
                    g.setColour (row.colour);
                    g.fillRect (8.0f, (float) y + 5.0f, 2.5f, (float) cellSize - 10.0f);
                    g.setColour (over.y == r ? colours::text : colours::textDim);
                    g.setFont (font (12.0f));
                    g.drawText (row.name, 16, y, nameWidth - 24, cellSize, juce::Justification::centredLeft, true);
                }
            }
            g.setColour (colours::line);
            g.fillRect ((float) area.getX(), (float) headHeight - 0.5f, (float) area.getWidth(), 1.0f);
            g.fillRect ((float) nameWidth - 0.5f, (float) headHeight, 1.0f, (float) area.getHeight());

            // what is under the mouse, in words; with nothing under it, what the sheet is
            auto foot = getLocalBounds().removeFromBottom (readoutHeight).reduced (10, 0);
            g.setColour (said.isNotEmpty() || over.x >= 0 ? colours::text : colours::textFaint);
            g.setFont (font (12.0f));
            g.drawFittedText (saidText(), foot, juce::Justification::centredLeft, 1, 0.8f);
            g.setColour (colours::textDim);
            g.setFont (font (11.0f));
            g.drawText ("from", juce::Rectangle<int> (8, headHeight - 22, 40, 16), juce::Justification::centredLeft);
            g.drawText ("to", juce::Rectangle<int> (nameWidth - 30, headHeight - 38, 22, 16), juce::Justification::centredRight);
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& m) override { point (m.getPosition()); }
        void mouseExit (const juce::MouseEvent&) override   { if (! dragging) { over = { -1, -1 }; said = {}; readOut(); repaint(); } }

        void mouseDown (const juce::MouseEvent& m) override
        {
            point (m.getPosition());
            said = {};
            dragging = moved = false;
            if (over.x < 0 || over.y < 0)
            {
                // a name: that track, selected
                if (const int r = rowAt (m.y); m.x < nameWidth && r >= 0) if (auto* t = track (rows[(size_t) r].id)) { if (hooks.show) hooks.show (*t); if (m.mods.isPopupMenu()) trackMenu (*t); }
                if (const int c = columnUnder (m.x); m.y < headHeight && c >= 0) if (auto* t = track (cols[(size_t) c].id)) { if (hooks.show) hooks.show (*t); if (m.mods.isPopupMenu()) trackMenu (*t); }
                return;
            }
            const auto from = rows[(size_t) over.y].id, to = cols[(size_t) over.x].id;
            if (m.mods.isPopupMenu()) { cellMenu (from, to); return; }
            if (m.mods.isAltDown() || cols[(size_t) over.x].kind == Kind::main) { setOutput (from, to); return; }
            auto* f = track (from);
            auto* t = track (to);
            if (f == nullptr || t == nullptr) return;
            // a send that is there waits for the hand: a drag is its level, a click takes it off
            pressed = { from, to };
            dragging = true;
            if (auto* s = sendBetween (*f, *t)) startDb = s->getGainDb();
            else { toggleSend (from, to); moved = true; startDb = 0.0f; }
        }

        void mouseDrag (const juce::MouseEvent& m) override
        {
            if (! dragging) return;
            auto* e = hooks.edit();
            auto* f = track (pressed.first);
            auto* t = track (pressed.second);
            auto* s = f != nullptr && t != nullptr ? sendBetween (*f, *t) : nullptr;
            if (e == nullptr || s == nullptr || (! level && std::abs (m.getDistanceFromDragStartY()) < 4)) return;
            if (! level && ! moved) e->getUndoManager().beginNewTransaction ("Send Level");
            level = moved = true;
            s->setGainDb (juce::jlimit (-96.0f, 6.0f, startDb - (float) m.getDistanceFromDragStartY() * (m.mods.isShiftDown() ? 0.05f : 0.25f)));
            readAgain();
        }

        void mouseUp (const juce::MouseEvent& m) override
        {
            const bool click = dragging && ! moved;
            dragging = level = false;
            if (click) toggleSend (pressed.first, pressed.second);
            point (m.getPosition());
        }

        void mouseDoubleClick (const juce::MouseEvent&) override {}

        void mouseWheelMove (const juce::MouseEvent& m, const juce::MouseWheelDetails& w) override
        {
            if (w.deltaX != 0.0f) across.setCurrentRangeStart (across.getCurrentRangeStart() - w.deltaX * 240.0);
            if (w.deltaY != 0.0f)
            {
                auto& b = m.mods.isShiftDown() ? across : down;
                b.setCurrentRangeStart (b.getCurrentRangeStart() - w.deltaY * 240.0);
            }
            point (m.getPosition());
        }

        /** Reads the session again now (the timer does it when something changed). */
        void readAgain()
        {
            dirty = false;
            auto* e = hooks.edit();
            if (e != seen || (e != nullptr && e->state != watched))
            {
                watched.removeListener (this);
                watched = e != nullptr ? e->state : juce::ValueTree();
                watched.addListener (this);
                seen = e;
                across.setCurrentRangeStart (0.0); down.setCurrentRangeStart (0.0);
                over = { -1, -1 };
            }
            rows.clear(); cols.clear(); cells.clear();
            if (e != nullptr)
            {
                std::vector<te::AudioTrack*> from, to;
                for (auto* t : te::getAudioTracks (*e))
                    if (! (bool) t->state.getProperty ("tkSketch", false) && ! links::isVca (*t) && ! groups::isBasic (*t) && ! (bool) t->state.getProperty ("tkListenBus", false)) from.push_back (t);
                for (const bool buses : { true, false })
                    for (auto* t : te::getAudioTracks (*e))
                        if (routing::isBus (*t) == buses && routing::canTakeOutputs (*t)) to.push_back (t);
                auto line = [e] (te::AudioTrack& t, Kind k)
                {
                    return Line { t.itemID, t.getName(), k == Kind::bus ? colours::warn : colours::trackColourFor (t.getColour(), (int) t.state.getProperty ("tkColourSlot", -1), juce::jmax (0, te::getAudioTracks (*e).indexOf (&t))), k };
                };
                for (auto* t : from) rows.push_back (line (*t, routing::isBus (*t) ? Kind::bus : Kind::track));
                cols.push_back ({ {}, "Main Output", colours::text, Kind::main });
                for (auto* t : to) cols.push_back (line (*t, routing::isBus (*t) ? Kind::bus : Kind::track));

                const routing::Graph graph (*e);
                cells.resize (rows.size() * cols.size());
                for (size_t r = 0; r < from.size(); ++r)
                {
                    const auto loops = graph.reaching (*from[r]);
                    auto& out = from[r]->getOutput();
                    auto* dest = out.getDestinationTrack();
                    at (r, 0).out = dest == nullptr && out.usesDefaultAudioOut();
                    std::map<int, routing::Send> sends;
                    for (auto& s : routing::sendsOf (*from[r])) sends.emplace (s.plugin->busNumber.get(), s);
                    for (size_t c = 0; c < to.size(); ++c)
                    {
                        auto& x = at (r, c + 1);
                        x.self = to[c] == from[r];
                        x.loop = loops.count (to[c]) > 0;
                        x.out = dest == to[c];
                        if (const auto i = sends.find (routing::busNumberOf (*to[c])); i != sends.end())
                        { x.send = true; x.db = i->second.plugin->getGainDb(); x.pre = i->second.preFader; x.muted = i->second.plugin->isMute() || ! i->second.plugin->isEnabled(); }
                    }
                }
            }
            setBars();
            readOut();
            repaint();
        }

        int numRows() const { return (int) rows.size(); }
        int numColumns() const { return (int) cols.size(); }
        bool isStruck (te::EditItemID from, te::EditItemID to) const
        {
            for (size_t r = 0; r < rows.size(); ++r) for (size_t c = 0; c < cols.size(); ++c) if (rows[r].id == from && cols[c].id == to) return cells[r * cols.size() + c].loop;
            return false;
        }

    private:
        enum class Kind { main, bus, track };
        struct Line { te::EditItemID id; juce::String name; juce::Colour colour; Kind kind = Kind::track; };
        struct Cell { bool out = false, send = false, pre = false, muted = false, loop = false, self = false; float db = 0.0f; };

        static constexpr int cellSize = 24, nameWidth = 168, headHeight = 132, readoutHeight = 30, barSize = 10, gap = 8;

        Hooks hooks;
        juce::ScrollBar across { false }, down { true };
        std::vector<Line> rows, cols;
        std::vector<Cell> cells;
        juce::ValueTree watched;
        te::Edit* seen = nullptr;                                 // only compared, never followed
        juce::Point<int> over { -1, -1 };                         // the column and the row under the mouse
        std::pair<te::EditItemID, te::EditItemID> pressed;
        bool dragging = false, moved = false, level = false, dirty = false;
        float startDb = 0.0f;
        juce::String read, said;

        Cell& at (size_t r, size_t c)             { return cells[r * cols.size() + c]; }
        const Cell& at (size_t r, size_t c) const { return cells[r * cols.size() + c]; }
        te::AudioTrack* track (te::EditItemID id) const { auto* e = hooks.edit(); return e != nullptr && id.isValid() ? te::findAudioTrackForID (*e, id) : nullptr; }
        static te::AuxSendPlugin* sendBetween (te::AudioTrack& f, te::AudioTrack& t) { return routing::receives (t) ? routing::findSend (f, routing::busNumberOf (t)) : nullptr; }

        //==============================================================================
        juce::Rectangle<int> grid() const { return getLocalBounds().withTrimmedBottom (readoutHeight + barSize).withTrimmedRight (barSize).withTrimmedLeft (nameWidth).withTrimmedTop (headHeight); }
        int scrollX() const { return juce::roundToInt (across.getCurrentRangeStart()); }
        int scrollY() const { return juce::roundToInt (down.getCurrentRangeStart()); }
        /** A column's left edge on the sheet: the main output, a gap, the buses, a gap, the tracks. */
        int left (int c) const
        {
            int x = c * cellSize;
            if (c > 0) x += gap;
            if (c > 0 && cols[(size_t) c].kind == Kind::track && cols.size() > 1 && cols[1].kind == Kind::bus) x += gap;
            return x;
        }
        int columnAt (int sheetX) const
        {
            int c = 0;
            while (c + 1 < (int) cols.size() && left (c + 1) <= sheetX) ++c;
            return c;
        }
        int columnUnder (int x) const
        {
            const int s = x - nameWidth + scrollX();
            if (x < nameWidth || cols.empty()) return -1;
            const int c = columnAt (s);
            return s >= left (c) && s < left (c) + cellSize ? c : -1;
        }
        int rowAt (int y) const { const int r = (y - headHeight + scrollY()) / cellSize; return y >= headHeight && y < grid().getBottom() && juce::isPositiveAndBelow (r, (int) rows.size()) ? r : -1; }
        juce::Rectangle<int> cell (int r, int c) const { return { nameWidth + left (c) - scrollX(), headHeight + r * cellSize - scrollY(), cellSize, cellSize }; }

        void setBars()
        {
            const auto g = grid();
            const double w = cols.empty() ? 0.0 : (double) (left ((int) cols.size() - 1) + cellSize + 6), h = (double) (rows.size() * (size_t) cellSize + 6);
            across.setRangeLimits (0.0, juce::jmax (w, (double) g.getWidth())); across.setCurrentRange (across.getCurrentRangeStart(), (double) g.getWidth());
            down.setRangeLimits (0.0, juce::jmax (h, (double) g.getHeight()));  down.setCurrentRange (down.getCurrentRangeStart(), (double) g.getHeight());
        }

        void paintCell (juce::Graphics& g, int r, int c)
        {
            const auto& x = at ((size_t) r, (size_t) c);
            const auto b = cell (r, c).toFloat();
            const auto mid = b.getCentre();
            const bool pointed = over == juce::Point<int> (c, r);
            if (x.self) { g.setColour (colours::textFaint.withAlpha (0.7f)); g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (mid)); return; }
            if (x.loop)
            {
                g.setColour (colours::textFaint.withAlpha (pointed ? 0.9f : 0.5f));
                g.drawLine (mid.x - 4.0f, mid.y + 4.0f, mid.x + 4.0f, mid.y - 4.0f, 1.0f);
                return;
            }
            if (! x.out && ! x.send)
            {
                g.setColour (pointed ? colours::textDim : colours::lineStrong);
                if (pointed) g.drawEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (mid), 1.0f);
                else g.fillEllipse (juce::Rectangle<float> (2.5f, 2.5f).withCentre (mid));
                return;
            }
            if (x.out)
            {
                // the output: a square; with a send to the same place, the disc sits in it
                const auto q = juce::Rectangle<float> (16.0f, 16.0f).withCentre (mid);
                g.setColour (colours::text.withAlpha (x.send ? 0.35f : pointed ? 1.0f : 0.85f));
                g.fillRoundedRectangle (q, 2.0f);
            }
            if (x.send)
            {
                const auto q = juce::Rectangle<float> (14.0f, 14.0f).withCentre (mid);
                const auto ink = x.muted ? colours::textFaint : colours::warn;
                // the level fills the disc from below, on the mixer's own law for sends
                const float frac = juce::jlimit (0.0f, 1.0f, (float) (std::pow (juce::Decibels::decibelsToGain ((double) x.db), 0.25) / std::pow (2.0, 0.25)));
                {
                    juce::Graphics::ScopedSaveState clip (g);
                    juce::Path disc; disc.addEllipse (q);
                    g.reduceClipRegion (disc);
                    g.setColour (ink.withAlpha (0.25f)); g.fillRect (q);
                    g.setColour (ink); g.fillRect (q.withTop (q.getBottom() - q.getHeight() * frac));
                }
                g.setColour (pointed ? colours::text : ink);
                g.drawEllipse (q.reduced (0.5f), 1.0f);
                if (x.pre) { g.setColour (colours::text); g.fillRect (q.getX() - 3.0f, mid.y - 4.0f, 1.5f, 8.0f); }       // before the fader: a bar in front of it
            }
        }

        //==============================================================================
        void point (juce::Point<int> p)
        {
            const bool in = grid().contains (p);
            const juce::Point<int> now = in ? juce::Point<int> (columnUnder (p.x), rowAt (p.y)) : juce::Point<int> (-1, -1);
            const auto next = now.x >= 0 && now.y >= 0 ? now : juce::Point<int> (-1, -1);
            if (next == over) return;
            if (! dragging) { over = next; said = {}; }
            readOut();
            repaint();
        }

        /** The words under the sheet. */
        void readOut()
        {
            if (over.x < 0 || over.y < 0 || over.y >= (int) rows.size() || over.x >= (int) cols.size())
            {
                over = { -1, -1 };
                read = "Click: a send. Option-click: the output. Drag a send up or down: its level. Right-click: more";
                return;
            }
            const auto& f = rows[(size_t) over.y];
            const auto& t = cols[(size_t) over.x];
            const auto& x = at ((size_t) over.y, (size_t) over.x);
            juce::StringArray parts;
            if (x.out) parts.add ("its output");
            if (x.send) parts.add ("a send at " + (x.db <= -95.0f ? juce::String ("-inf") : juce::String (x.db, 1)) + " dB, " + (x.pre ? "before" : "after") + " its fader" + (x.muted ? ", muted" : ""));
            if (x.self) read = f.name;
            else if (x.loop) read = f.name + " to " + t.name + ": no, " + t.name + " already reaches " + f.name + ", which would then hear itself";
            else read = f.name + " to " + (t.kind == Kind::main ? juce::String ("the main output") : t.name) + ": " + (parts.isEmpty() ? juce::String ("nothing") : parts.joinIntoString (", and "));
        }

        static juce::String why (te::AudioTrack& f, te::AudioTrack& t)
        {
            if (routing::feeds (t, f)) return t.getName() + " already reaches " + f.getName() + ", which would then hear itself";
            return (f.pluginList.canInsertPlugin() ? t.getName() : f.getName()) + " already holds as many plug-ins as a track can";
        }

        void done (const juce::String& words)
        {
            said = words;
            if (hooks.changed) hooks.changed();
            readAgain();
        }

        //==============================================================================
        void cellMenu (te::EditItemID from, te::EditItemID to)
        {
            auto* f = track (from);
            auto* t = track (to);
            if (f == nullptr) return;
            juce::PopupMenu m;
            const juce::Component::SafePointer<RoutingPanel> safe (this);
            const auto& x = at ((size_t) over.y, (size_t) over.x);
            m.addSectionHeader (f->getName() + " to " + cols[(size_t) over.x].name);
            m.addItem ("Output", ! x.loop, x.out, [safe, from, to] { if (safe != nullptr) safe->setOutput (from, to); });
            if (t != nullptr)
            {
                auto* s = sendBetween (*f, *t);
                m.addItem ("Send", ! x.loop, s != nullptr, [safe, from, to] { if (safe != nullptr) safe->toggleSend (from, to); });
                m.addSeparator();
                m.addItem ("Before the Fader", s != nullptr, x.pre, [safe, from, to]
                {
                    auto* a = safe != nullptr ? safe->track (from) : nullptr; auto* b = safe != nullptr ? safe->track (to) : nullptr;
                    auto* sp = a != nullptr && b != nullptr ? sendBetween (*a, *b) : nullptr;
                    if (sp == nullptr) return;
                    bool pre = false;
                    for (auto& q : routing::sendsOf (*a)) if (q.plugin == sp) pre = q.preFader;
                    a->edit.getUndoManager().beginNewTransaction ("Send");
                    routing::setPreFader (*a, *sp, ! pre);
                    safe->done ({});
                });
                m.addItem ("Mute Send", s != nullptr, s != nullptr && s->isMute(), [safe, from, to]
                {
                    auto* a = safe != nullptr ? safe->track (from) : nullptr; auto* b = safe != nullptr ? safe->track (to) : nullptr;
                    if (auto* sp = a != nullptr && b != nullptr ? sendBetween (*a, *b) : nullptr) { a->edit.getUndoManager().beginNewTransaction ("Mute Send"); sp->setMute (! sp->isMute()); safe->done ({}); }
                });
                juce::PopupMenu levels;
                for (const float db : { 0.0f, -3.0f, -6.0f, -10.0f, -15.0f, -20.0f })
                    levels.addItem (juce::String (juce::roundToInt (db)) + " dB", true, s != nullptr && std::abs (s->getGainDb() - db) < 0.05f, [safe, from, to, db]
                    {
                        auto* a = safe != nullptr ? safe->track (from) : nullptr; auto* b = safe != nullptr ? safe->track (to) : nullptr;
                        if (auto* sp = a != nullptr && b != nullptr ? sendBetween (*a, *b) : nullptr) { a->edit.getUndoManager().beginNewTransaction ("Send Level"); sp->setGainDb (db); safe->done ({}); }
                    });
                m.addSubMenu ("Send Level", levels, s != nullptr);
            }
            showMenu ("routing.cell", m, juce::PopupMenu::Options());
        }

        void trackMenu (te::AudioTrack& t)
        {
            if (! routing::canTakeOutputs (t)) return;
            juce::PopupMenu m;
            const juce::Component::SafePointer<RoutingPanel> safe (this);
            const auto id = t.itemID;
            const bool bus = routing::isBus (t);
            m.addSectionHeader (t.getName());
            m.addItem (bus ? "Show as a Track" : "Show as a Bus", [safe, id, bus]
            {
                auto* a = safe != nullptr ? safe->track (id) : nullptr;
                if (a == nullptr) return;
                a->edit.getUndoManager().beginNewTransaction (bus ? "Show as a Track" : "Show as a Bus");
                safe->done (routing::showAsBus (*a, ! bus) ? a->getName() + (bus ? " is shown as a track" : " is shown as a bus") : a->getName() + " already holds as many plug-ins as a track can");
            });
            showMenu ("routing.track", m, juce::PopupMenu::Options());
        }

        //==============================================================================
        void scrollBarMoved (juce::ScrollBar*, double) override { repaint(); }
        void timerCallback() override
        {
            auto* e = hooks.edit();
            if (dirty || e != seen) readAgain();
        }

        // Only what the sheet shows makes it read the session again: not automation, not a clip.
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& p) override
        {
            if (v.hasType (te::IDs::PLUGIN))
            {
                const auto type = v[te::IDs::type].toString();
                dirty = dirty || type == te::AuxSendPlugin::xmlTypeName || type == te::AuxReturnPlugin::xmlTypeName || p == te::IDs::sidechainSourceID;
            }
            else dirty = dirty || v.hasType (te::IDs::DEVICE) || (te::TrackList::isTrack (v) && (p == te::IDs::name || p == te::IDs::colour || p == routing::asTrackProp));
        }
        void childMoved (const juce::ValueTree& c) { dirty = dirty || c.hasType (te::IDs::PLUGIN) || c.hasType (te::IDs::DEVICE) || te::TrackList::isTrack (c); }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& c) override        { childMoved (c); }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& c, int) override { childMoved (c); }
        void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override           { dirty = true; }
        void valueTreeRedirected (juce::ValueTree&) override                            { dirty = true; }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoutingPanel)
    };
}

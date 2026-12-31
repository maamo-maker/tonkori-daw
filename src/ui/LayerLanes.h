#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "ViewState.h"
#include "../stems/LayerModel.h"
#include "../model/Takes.h"
#include "ContextMenu.h"

/*  The layers of a clip, under it in the arrangement: a lane for each, with its sound, its name, M and S, its level and its pan, and what
    was made silent or louder in it. A drag across a lane chooses a stretch of that layer: Delete makes it silent, the clip gain keys make it
    louder and softer. All of it is the clip's own (stems/LayerModel.h), one step of Undo each.

    The canvas (ArrangeView.cpp) gives each row that is a layer's to this, to draw and for the mouse. */
namespace tonkori::ui
{
    class LayerLanes
    {
    public:
        /** A row of the arrangement whose lane is this or more is a layer's: the first, the second, ... (Take lanes count from 1, automation down from -1.) */
        static constexpr int first = 1000;
        static bool isRow (int lane) { return lane >= first; }

        static bool shows (te::Clip& c) { const auto l = layers::listOf (c); return l.isValid() && (bool) l.getProperty (layers::shownProp, true) && tonkori::takes::laneOf (c) == 0; }
        /** How many lanes a track has open for them: as many as the clip with the most. */
        static int rowsOf (te::AudioTrack& t)
        {
            int n = 0;
            for (auto* c : t.getClips()) if (shows (*c)) n = juce::jmax (n, layers::listOf (*c).getNumChildren());
            return n;
        }
        static int heightFor (int trackHeight) { return juce::jmax (24, juce::roundToInt (trackHeight * 0.42)); }

        LayerLanes (ViewState& v, juce::Component& c) : vs (v), canvas (c) {}

        //==============================================================================
        struct Place { te::AudioClipBase* clip = nullptr; int layer = -1; juce::Rectangle<float> area; };
        struct Stretch { te::EditItemID clip; int layer = -1; double from = 0, to = 0; };            // of the recording, in seconds
        std::optional<Stretch> chosen;

        /** The layer of a clip under a place in a row. */
        Place at (te::AudioTrack& t, int lane, juce::Rectangle<int> row, juce::Point<float> p) const
        {
            for (int i = t.getClips().size(); --i >= 0;)
                if (auto* c = dynamic_cast<te::AudioClipBase*> (t.getClips()[i]); c != nullptr && shows (*c) && lane - first < layers::listOf (*c).getNumChildren())
                    if (const auto a = areaOf (*c, row); a.contains (p)) return { c, lane - first, a };
            return {};
        }

        juce::Rectangle<float> areaOf (te::AudioClipBase& c, juce::Rectangle<int> row) const
        {
            const auto p = c.getPosition();
            const float a = vs.timeToX (p.getStart()), b = vs.timeToX (p.getEnd());
            return { a, (float) row.getY() + 1.0f, juce::jmax (1.0f, b - a), (float) row.getHeight() - 2.0f };
        }

        /** Its name, M, S, level and pan, as they lie at its left, or where the clip comes into view. */
        struct Controls { juce::Rectangle<float> all, name, mute, solo, level, pan; };
        static Controls controlsIn (juce::Rectangle<float> area, float viewWidth)
        {
            Controls c;
            const float left = juce::jmax (area.getX(), 0.0f), right = juce::jmin (area.getRight(), viewWidth), w = right - left;
            if (w < 24.0f) return c;
            juce::Rectangle<float> r (left + 4.0f, area.getY() + 2.0f, juce::jmin (w - 6.0f, 181.0f), juce::jmin (18.0f, area.getHeight() - 3.0f));
            c.all = r;
            c.name = r.removeFromLeft (juce::jmin (r.getWidth(), 56.0f));
            if (r.getWidth() < 40.0f) return c;
            c.mute = r.removeFromLeft (18.0f).reduced (1.0f, 0.5f); r.removeFromLeft (1.0f);
            c.solo = r.removeFromLeft (18.0f).reduced (1.0f, 0.5f); r.removeFromLeft (4.0f);
            if (r.getWidth() >= 44.0f) c.level = r.removeFromLeft (44.0f);
            r.removeFromLeft (4.0f);
            if (r.getWidth() >= 34.0f) c.pan = r.removeFromLeft (34.0f);
            return c;
        }

        static juce::String panText (double p) { const int v = juce::roundToInt (std::abs (p) * 100.0); return v == 0 ? juce::String ("C") : (p < 0 ? "L" : "R") + juce::String (v); }
        static juce::String levelText (double db) { return db <= -119.9 ? juce::String ("-inf") : (db > 0.04 ? "+" : "") + juce::String (std::abs (db) < 0.05 ? 0.0 : db, 1); }

        //==============================================================================
        void paint (juce::Graphics& g, te::AudioTrack& t, int lane, juce::Rectangle<int> row, juce::Colour hue)
        {
            for (auto* clip : t.getClips())
            {
                auto* c = dynamic_cast<te::AudioClipBase*> (clip);
                if (c == nullptr || ! shows (*c)) continue;
                const int i = lane - first;
                const auto all = layers::of (*c);
                if (i >= (int) all.all.size()) continue;
                const auto a = areaOf (*c, row);
                if (a.getRight() < 0 || a.getX() > (float) canvas.getWidth()) continue;
                const auto& l = all.all[(size_t) i];
                const bool heard = all.heard (l) && ! c->isMuted();
                const auto ink = heard ? hue : hue.withSaturation (0.0f);
                const auto view = a.getIntersection (canvas.getLocalBounds().toFloat().expanded (4.0f, 100000.0f));
                g.setColour (ink.withAlpha (0.16f));
                g.fillRoundedRectangle (view, 2.0f);
                {
                    juce::Graphics::ScopedSaveState s (g);
                    g.reduceClipRegion (view.getSmallestIntegerContainer());
                    paintSound (g, *c, all, l, a, ink.withAlpha (heard ? 0.85f : 0.3f), heard);
                    const tonkori::spectral::TimeMap m (*c);
                    const auto across = [&] (double from, double to) { const float x = vs.timeToX (te::TimePosition::fromSeconds (m.toSession (from))), y = vs.timeToX (te::TimePosition::fromSeconds (m.toSession (to))); return juce::Rectangle<float> (juce::jmin (x, y), a.getY(), std::abs (y - x), a.getHeight()); };
                    for (auto& k : l.cuts)
                    {
                        const auto r = across (k.from, k.to);
                        g.setColour (colours::bg.withAlpha (k.gainDb <= -60.0 ? 0.82f : 0.35f));
                        g.fillRect (r);
                        g.setColour (ink.withAlpha (0.8f));
                        g.fillRect (r.getX(), r.getY(), 1.0f, r.getHeight()); g.fillRect (r.getRight() - 1.0f, r.getY(), 1.0f, r.getHeight());
                        if (k.gainDb > -60.0 && r.getWidth() > 34.0f) { g.setColour (colours::text); g.setFont (mono (10.0f)); g.drawText (levelText (k.gainDb), r.reduced (3.0f, 1.0f), juce::Justification::bottomLeft, false); }
                    }
                    if (chosen && chosen->clip == c->itemID && chosen->layer == i)
                    {
                        const auto r = across (chosen->from, chosen->to);
                        g.setColour (colours::selection.withMultipliedAlpha (colours::lightTheme ? 0.9f : 1.2f)); g.fillRect (r);
                        g.setColour (colours::lightEdge); g.drawRect (r, 1.0f);
                    }
                }
                paintControls (g, controlsIn (a, (float) canvas.getWidth()), l, all, heard);
            }
        }

        //==============================================================================
        // the mouse: true when it was this one's
        bool mouseDown (const juce::MouseEvent& e, te::AudioTrack& t, int lane, juce::Rectangle<int> row)
        {
            chosen.reset();
            const auto p = at (t, lane, row, e.position);
            drag = {};
            if (p.clip == nullptr) { canvas.repaint(); return true; }
            drag.clip = p.clip->itemID; drag.layer = p.layer;
            const auto all = layers::of (*p.clip);
            const auto k = controlsIn (p.area, (float) canvas.getWidth());
            if (e.mods.isPopupMenu()) { menu (*p.clip, p.layer); return true; }
            auto l = all.all[(size_t) p.layer];
            if (k.mute.contains (e.position)) { change (*p.clip, p.layer, "Mute Layer", [] (auto& x) { x.mute = ! x.mute; }); return true; }
            if (k.solo.contains (e.position)) { change (*p.clip, p.layer, "Solo Layer", [] (auto& x) { x.solo = ! x.solo; }); return true; }
            drag.was = l;
            if (k.level.contains (e.position)) { drag.what = What::level; return true; }
            if (k.pan.contains (e.position)) { drag.what = What::pan; return true; }
            drag.what = What::stretch;
            drag.anchor = vs.snap (vs.xToTime (e.position.x)).inSeconds();
            return true;
        }

        void mouseDrag (const juce::MouseEvent& e)
        {
            auto* c = clipOf (drag.clip);
            if (c == nullptr || drag.what == What::nothing) return;
            if (drag.what == What::stretch)
            {
                if (e.getDistanceFromDragStart() < 4) return;
                const auto pos = c->getPosition();
                const tonkori::spectral::TimeMap m (*c);
                const auto in = [&] (double t) { return m.toRecording (juce::jlimit (pos.getStart().inSeconds(), pos.getEnd().inSeconds(), t)); };
                const double a = in (drag.anchor), b = in (vs.snap (vs.xToTime (e.position.x)).inSeconds());
                chosen = Stretch { c->itemID, drag.layer, juce::jmin (a, b), juce::jmax (a, b) };
                canvas.repaint();
                return;
            }
            const double by = drag.what == What::level ? -e.getDistanceFromDragStartY() : e.getDistanceFromDragStartX();
            if (! drag.begun && std::abs (by) < 2) return;
            auto l = layers::of (*c).all[(size_t) drag.layer];
            if (drag.what == What::level) l.gainDb = juce::jlimit (-60.0, 24.0, drag.was.gainDb + by * (e.mods.isShiftDown() ? 0.02 : 0.15)); else l.pan = juce::jlimit (-1.0, 1.0, drag.was.pan + by * (e.mods.isShiftDown() ? 0.002 : 0.01));
            if (drag.what == What::level && std::abs (l.gainDb) < 0.2 && ! e.mods.isShiftDown()) l.gainDb = 0;
            if (drag.what == What::pan && std::abs (l.pan) < 0.03 && ! e.mods.isShiftDown()) l.pan = 0;
            auto& um = c->edit.getUndoManager();
            if (! drag.begun) { um.beginNewTransaction (drag.what == What::level ? "Layer Level" : "Layer Pan"); drag.begun = true; }
            layers::set (*c, drag.layer, l, &um);
            if (say) say (l.name + ": " + (drag.what == What::level ? levelText (l.gainDb) + " dB" : panText (l.pan)));
            canvas.repaint();
        }

        void mouseUp (const juce::MouseEvent& e)
        {
            auto* c = clipOf (drag.clip);
            if (c != nullptr && drag.begun) c->edit.getUndoManager().beginNewTransaction();
            // a click on it, beside its controls: its clip is chosen
            if (c != nullptr && drag.what == What::stretch && ! chosen && ! e.mods.isPopupMenu()) { vs.selection.selectOnly (c); vs.changed(); }
            drag = {};
        }

        void mouseDoubleClick (const juce::MouseEvent& e, te::AudioTrack& t, int lane, juce::Rectangle<int> row)
        {
            const auto p = at (t, lane, row, e.position);
            if (p.clip == nullptr) return;
            const auto k = controlsIn (p.area, (float) canvas.getWidth());
            if (k.level.contains (e.position)) change (*p.clip, p.layer, "Layer Level", [] (auto& x) { x.gainDb = 0; });
            if (k.pan.contains (e.position)) change (*p.clip, p.layer, "Layer Pan", [] (auto& x) { x.pan = 0; });
            if (! k.all.contains (e.position) && openNotes) openNotes (*p.clip, p.layer);
        }

        juce::MouseCursor cursorAt (te::AudioTrack& t, int lane, juce::Rectangle<int> row, juce::Point<float> pos) const
        {
            const auto p = at (t, lane, row, pos);
            if (p.clip == nullptr) return juce::MouseCursor::NormalCursor;
            const auto k = controlsIn (p.area, (float) canvas.getWidth());
            return k.level.contains (pos) ? juce::MouseCursor::UpDownResizeCursor : k.pan.contains (pos) ? juce::MouseCursor::LeftRightResizeCursor : k.all.contains (pos) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::IBeamCursor;
        }

        //==============================================================================
        // commands on the stretch that is chosen: false when there is none, and the command means something else
        bool silence() { return level ("Silence in a Layer", -120.0, false); }
        bool louder (double by) { return level ("Level in a Layer", by, true); }
        bool asItWas() { return level ("Layer as It Was", 0.0, false); }

        std::function<void (const juce::String&)> say;
        std::function<void (te::AudioClipBase&, int)> openNotes;                                 // the notes of a layer, under the arrangement (ui/NotesDock.h)

    private:
        enum class What { nothing, level, pan, stretch };
        struct Drag { What what = What::nothing; te::EditItemID clip; int layer = -1; layers::Layer was; double anchor = 0; bool begun = false; } drag;
        ViewState& vs;
        juce::Component& canvas;
        std::map<juce::String, std::unique_ptr<te::SmartThumbnail>> thumbs;

        te::AudioClipBase* clipOf (te::EditItemID id) const { return id.isValid() ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (vs.edit, id)) : nullptr; }

        void change (te::AudioClipBase& c, int i, const juce::String& name, const std::function<void (layers::Layer&)>& how)
        {
            auto& um = c.edit.getUndoManager();
            auto l = layers::of (c).all;
            if (i < 0 || i >= (int) l.size()) return;
            um.beginNewTransaction (name);
            how (l[(size_t) i]);
            layers::set (c, i, l[(size_t) i], &um);
            um.beginNewTransaction();
            canvas.repaint();
        }

        bool level (const juce::String& name, double db, bool more)
        {
            auto* c = chosen ? clipOf (chosen->clip) : nullptr;
            if (c == nullptr || chosen->to <= chosen->from) return false;
            const auto s = *chosen;
            change (*c, s.layer, name, [&] (layers::Layer& l)
            {
                if (! more) { layers::cut (l, s.from, s.to, db); return; }
                // over what is there: each part of it by as much
                std::vector<double> at { s.from, s.to };
                for (auto& k : l.cuts) for (double t : { k.from, k.to }) if (t > s.from && t < s.to) at.push_back (t);
                std::sort (at.begin(), at.end());
                const auto was = l.cuts;
                for (size_t i = 0; i + 1 < at.size(); ++i)
                {
                    const double mid = 0.5 * (at[i] + at[i + 1]);
                    double now = 0;
                    for (auto& k : was) if (mid >= k.from && mid < k.to) now = k.gainDb;
                    layers::cut (l, at[i], at[i + 1], now <= -119.9 && db > 0 ? -24.0 : juce::jlimit (-120.0, 24.0, now + db));
                }
            });
            return true;
        }

        void menu (te::AudioClipBase& c, int i)
        {
            vs.selection.selectOnly (&c);
            const auto all = layers::of (c);
            const auto& l = all.all[(size_t) i];
            juce::PopupMenu m;
            m.addSectionHeader (l.name);
            const auto id = c.itemID;
            const auto with = [this, id, i] (const juce::String& name, std::function<void (layers::Layer&)> how) { return [this, id, i, name, how] { if (auto* x = clipOf (id)) change (*x, i, name, how); }; };
            m.addItem ("Mute", true, l.mute, with ("Mute Layer", [] (auto& x) { x.mute = ! x.mute; }));
            m.addItem ("Solo", true, l.solo, with ("Solo Layer", [] (auto& x) { x.solo = ! x.solo; }));
            m.addItem ("As It Was", l.mute || l.solo || l.gainDb != 0 || l.pan != 0 || ! l.cuts.empty(), false, with ("Layer as It Was", [] (auto& x) { x.mute = x.solo = false; x.gainDb = x.pan = 0; x.cuts.clear(); }));
            m.addItem ("Notes of This Layer", openNotes != nullptr, false, [this, id, i] { if (auto* x = clipOf (id); x != nullptr && openNotes) openNotes (*x, i); });
            m.addSeparator();
            vs.addCommands (m, { "Layers", "Layers to Tracks", "Remove Layers" });
            showMenu ("clip.layers", m, juce::PopupMenu::Options().withTargetComponent (&canvas).withMousePosition());
        }

        te::SmartThumbnail* thumbOf (const juce::File& f)
        {
            auto& t = thumbs[f.getFullPathName()];
            if (t == nullptr && f.existsAsFile()) t = std::make_unique<te::SmartThumbnail> (vs.edit.engine, te::AudioFile (vs.edit.engine, f), canvas, &vs.edit);
            return t.get();
        }

        void paintSound (juce::Graphics& g, te::AudioClipBase& c, const layers::Layers& all, const layers::Layer& l, juce::Rectangle<float> a, juce::Colour ink, bool heard)
        {
            auto* thumb = thumbOf (l.file);
            if (thumb == nullptr)
            {
                g.setColour (colours::warn); g.setFont (font (11.0f));
                g.drawText (l.name + ": its file is not there. Find the layers again", a.reduced (6.0f, 2.0f), juce::Justification::centredRight, true);
                return;
            }
            const tonkori::spectral::TimeMap m (c);
            const int left = (int) std::floor (juce::jmax (0.0f, a.getX())), right = (int) std::ceil (juce::jmin ((float) canvas.getWidth(), a.getRight()));
            if (right <= left) return;
            g.setColour (ink);
            const float gain = c.getGain() * (heard ? (float) std::pow (10.0, l.gainDb / 20.0) : 1.0f);
            // straight on in one go; turned round or warped, in narrow strips
            const bool straight = ! m.reversed && ! tonkori::spectral::isWarped (c);
            const int strip = straight ? right - left : 3;
            for (int x = left; x < right; x += strip)
            {
                const int w = juce::jmin (strip, right - x);
                double t0 = m.toRecording (vs.xToTime ((float) x).inSeconds()) - all.start, t1 = m.toRecording (vs.xToTime ((float) (x + w)).inSeconds()) - all.start;
                if (t0 > t1) std::swap (t0, t1);
                thumb->drawChannel (g, { x, (int) a.getY() + 1, w, (int) a.getHeight() - 2 }, te::TimeRange (te::TimePosition::fromSeconds (t0), te::TimePosition::fromSeconds (juce::jmax (t0 + 1.0e-6, t1))), 0, gain);
            }
        }

        static void paintControls (juce::Graphics& g, const Controls& k, const layers::Layer& l, const layers::Layers&, bool heard)
        {
            if (k.name.isEmpty()) return;
            g.setColour (colours::panel.withAlpha (0.88f));
            g.fillRoundedRectangle (k.all.withRight (juce::jmax (k.name.getRight(), k.solo.getRight(), k.level.getRight(), k.pan.getRight())).expanded (2.0f, 0.5f), 3.0f);
            g.setColour (heard ? colours::text : colours::textFaint);
            g.setFont (font (11.0f, true));
            g.drawText (l.name, k.name.withTrimmedLeft (2.0f), juce::Justification::centredLeft, true);
            const auto button = [&g] (juce::Rectangle<float> r, const char* text, bool on, juce::Colour lit)
            {
                if (r.isEmpty()) return;
                g.setColour (on ? lit : colours::panelHi);
                g.fillRoundedRectangle (r, 2.5f);
                g.setColour (on ? lit.contrasting (0.9f) : colours::textDim);
                g.setFont (font (10.5f, true));
                g.drawText (text, r, juce::Justification::centred, false);
            };
            button (k.mute, "M", l.mute, colours::warn);
            button (k.solo, "S", l.solo, juce::Colour (0xffe8c547));
            g.setFont (mono (11.0f));
            if (! k.level.isEmpty()) { g.setColour (l.gainDb != 0 ? colours::text : colours::textDim); g.drawText (levelText (l.gainDb), k.level, juce::Justification::centredRight, false); }
            if (! k.pan.isEmpty()) { g.setColour (l.pan != 0 ? colours::text : colours::textDim); g.drawText (panText (l.pan), k.pan, juce::Justification::centred, false); }
        }
    };
}

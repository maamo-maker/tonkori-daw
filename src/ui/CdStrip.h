#pragma once

#include "ViewState.h"
#include "ui/ContextMenu.h"
#include "Theme.h"
#include "../model/CdLayout.h"

/*  The CD strip under the ruler (View > Show CD Strip): the disc's PQ code on the timeline.
    Track flags at INDEX 01, the pause (INDEX 00 pregap) shaded before each track, index points
    as ticks, and the end of the disc (lead-out). Everything drags; times snap to the grid when
    it is on, and always to CD frames (1/75 s). Double-click adds a track, Opt-click removes. */

namespace tonkori::ui
{
    class CdStrip
    {
    public:
        explicit CdStrip (ViewState& v) : vs (v) {}

        std::function<void (int track)> openWindow;    // -1: the window without a particular track
        std::function<void()> hide;

        static constexpr int height = 30;

        void paint (juce::Graphics& g, juce::Rectangle<float> a)
        {
            namespace cl = tonkori::cdlayout;
            g.setColour (colours::bg);
            g.fillRect (a);
            const auto d = cl::read (vs.edit);
            if (d.tracks.empty())
            {
                g.setColour (colours::textFaint);
                g.setFont (font (11.0f));
                g.drawText ("CD: double-click to place track 1, or right-click for tracks from markers or clips",
                            a.reduced (10, 0), juce::Justification::centredLeft);
                return;
            }
            const auto m = cl::map (vs.edit, d);
            const auto issues = tonkori::cd::validate (m.disc, d.cdText);
            auto x = [&] (double t) { return vs.timeToX (te::TimePosition::fromSeconds (t)); };
            const float top = a.getY(), h = a.getHeight(), bottom = a.getBottom();

            // outside the disc
            g.setColour (colours::panel.darker (0.25f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a.getX(), top, juce::jlimit (a.getX(), a.getRight(), x (m.origin)), bottom));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jlimit (a.getX(), a.getRight(), x (m.end)), top, a.getRight(), bottom));

            for (size_t i = 0; i < d.tracks.size(); ++i)
            {
                const auto& t = d.tracks[i];
                const double first = t.start - t.pregap;
                const double next = i + 1 < d.tracks.size() ? d.tracks[i + 1].start - d.tracks[i + 1].pregap : m.end;
                const auto col = colours::trackColour ((int) i);
                bool bad = false;
                for (auto& is : issues) bad = bad || (is.track == (int) i + 1 && is.level == tonkori::cd::Issue::error);

                // the pause: hatched
                if (t.pregap > 0)
                {
                    auto r = juce::Rectangle<float>::leftTopRightBottom (x (first), top + 1, x (t.start), bottom - 1);
                    g.setColour (colours::textFaint.withAlpha (0.16f));
                    g.fillRect (r);
                    g.saveState();
                    g.reduceClipRegion (r.toNearestInt());
                    g.setColour (colours::textFaint.withAlpha (0.35f));
                    for (float k = r.getX() - h; k < r.getRight(); k += 7.0f) g.drawLine (k, bottom, k + h, top, 1.0f);
                    g.restoreState();
                    if (i > 0) drawHandle (g, x (first), bottom, colours::textDim);
                }
                // the track's audio
                auto span = juce::Rectangle<float>::leftTopRightBottom (x (t.start), top + 1, x (next), bottom - 1);
                g.setColour (col.withAlpha (i % 2 == 0 ? 0.22f : 0.16f));
                g.fillRect (span);

                // index points
                g.setFont (font (9.0f));
                for (size_t k = 0; k < t.indexes.size(); ++k)
                {
                    const float xi = x (t.indexes[k]);
                    g.setColour (col.brighter (0.4f));
                    g.fillRect (xi - 0.5f, bottom - 10.0f, 1.5f, 10.0f);
                    g.drawText (juce::String ((int) k + 2), juce::Rectangle<float> (xi + 2, bottom - 11, 18, 10), juce::Justification::centredLeft);
                }

                // the flag at INDEX 01
                const float xs = x (t.start);
                const auto flagCol = bad ? colours::record : col.brighter (0.15f);
                g.setColour (flagCol);
                g.fillRect (xs - 0.75f, top, 1.5f, h);
                const auto label = juce::String ((int) i + 1);
                juce::Rectangle<float> flag (xs, top + 2, 8.0f + 6.5f * (float) label.length(), 13.0f);
                g.fillRoundedRectangle (flag, 2.0f);
                g.setColour (colours::onFill (flagCol));
                g.setFont (font (10.0f, true));
                g.drawText (label, flag, juce::Justification::centred);
                const auto name = t.text[tonkori::cd::title];
                const float room = x (next) - flag.getRight() - 6;
                if (room > 30)
                {
                    g.setColour (colours::text.withAlpha (0.85f));
                    g.setFont (font (10.5f));
                    const auto len = tonkori::cd::msf (m.disc.trackLength (i));
                    g.drawText ((name.isNotEmpty() ? name + "   " : juce::String()) + len,
                                juce::Rectangle<float> (flag.getRight() + 4, top + 2, room, 13), juce::Justification::centredLeft, true);
                }
            }
            if (! d.tracks.empty()) drawHandle (g, x (m.origin), bottom, colours::textDim);

            // the end of the disc
            const float xe = x (m.end);
            g.setColour (d.end ? colours::text : colours::textDim);
            g.fillRect (xe - 0.75f, top, 1.5f, h);
            juce::Rectangle<float> endFlag (xe - 30, top + 2, 30, 13);
            g.fillRoundedRectangle (endFlag, 2.0f);
            g.setColour (colours::bg);
            g.setFont (font (9.5f, true));
            g.drawText ("END", endFlag, juce::Justification::centred);

            g.setColour (colours::line);
            g.drawHorizontalLine ((int) top, a.getX(), a.getRight());
        }

        //==============================================================================
        bool mouseDown (const juce::MouseEvent& e, juce::Rectangle<float> a)
        {
            namespace cl = tonkori::cdlayout;
            area = a;
            drag = {};
            auto d = cl::read (vs.edit);
            const auto hit = hitTest (d, (float) e.x);
            if (e.mods.isPopupMenu()) { menu (d, hit, timeAt (e.x, d, e.mods)); return true; }
            auto& um = vs.edit.getUndoManager();

            switch (hit.what)
            {
                case What::start:
                {
                    auto t = d.tracks[(size_t) hit.track];
                    if (e.mods.isAltDown())
                    {
                        um.beginNewTransaction ("Remove CD track");
                        cl::removeTrack (vs.edit, t.state);
                        return true;
                    }
                    um.beginNewTransaction ("Move CD track");
                    drag = { What::start, t.state, -1 };
                    locate (t.start);
                    return true;
                }
                case What::pregap:
                    um.beginNewTransaction ("Change CD pause");
                    drag = { What::pregap, d.tracks[(size_t) hit.track].state, -1 };
                    return true;
                case What::index:
                {
                    auto t = d.tracks[(size_t) hit.track];
                    if (e.mods.isAltDown())
                    {
                        um.beginNewTransaction ("Remove CD index");
                        auto v = t.indexes;
                        v.erase (v.begin() + hit.index);
                        cl::setIndexes (vs.edit, t.state, v);
                        return true;
                    }
                    um.beginNewTransaction ("Move CD index");
                    drag = { What::index, t.state, hit.index };
                    locate (t.indexes[(size_t) hit.index]);
                    return true;
                }
                case What::end:
                    um.beginNewTransaction ("Move the end of the CD");
                    if (e.mods.isAltDown()) { cl::setEnd (vs.edit, std::nullopt); return true; }
                    drag = { What::end, {}, -1 };
                    return true;
                case What::none: break;
            }
            locate (timeAt (e.x, d, e.mods));
            return true;
        }

        void mouseDrag (const juce::MouseEvent& e)
        {
            namespace cl = tonkori::cdlayout;
            if (drag.what == What::none || std::abs (e.getDistanceFromDragStartX()) < 2) return;
            auto d = cl::read (vs.edit);
            const double t = timeAt (e.x, d, e.mods);
            int i = -1;
            for (size_t k = 0; k < d.tracks.size(); ++k) if (d.tracks[k].state == drag.track) i = (int) k;
            const double minGap = 1.0 / tonkori::cd::framesPerSecond;

            switch (drag.what)
            {
                case What::start:
                {
                    if (i < 0) return;
                    const auto& tr = d.tracks[(size_t) i];
                    double lo = i > 0 ? d.tracks[(size_t) i - 1].start + minGap + tr.pregap : 0.0;
                    double hi = i + 1 < (int) d.tracks.size() ? d.tracks[(size_t) i + 1].start - d.tracks[(size_t) i + 1].pregap - minGap : 1e9;
                    if (! tr.indexes.empty()) hi = juce::jmin (hi, tr.indexes.front() - minGap);
                    cl::setStart (vs.edit, drag.track, juce::jlimit (lo, juce::jmax (lo, hi), t));
                    locate (juce::jlimit (lo, juce::jmax (lo, hi), t));
                    break;
                }
                case What::pregap:
                {
                    if (i < 0) return;
                    const auto& tr = d.tracks[(size_t) i];
                    const double floor = i > 0 ? d.tracks[(size_t) i - 1].start + minGap : -1e9;
                    double pregap = tr.start - juce::jmax (floor, t);
                    if (i == 0) pregap = juce::jmax (cl::firstPregap, pregap);
                    cl::setPregap (vs.edit, drag.track, juce::jmax (0.0, pregap));
                    break;
                }
                case What::index:
                {
                    if (i < 0) return;
                    auto v = d.tracks[(size_t) i].indexes;
                    if (drag.index >= (int) v.size()) return;
                    const double lo = drag.index > 0 ? v[(size_t) drag.index - 1] + minGap : d.tracks[(size_t) i].start + minGap;
                    const double hi = (size_t) drag.index + 1 < v.size() ? v[(size_t) drag.index + 1] - minGap
                                    : (i + 1 < (int) d.tracks.size() ? d.tracks[(size_t) i + 1].start - d.tracks[(size_t) i + 1].pregap - minGap : 1e9);
                    v[(size_t) drag.index] = juce::jlimit (lo, juce::jmax (lo, hi), t);
                    cl::setIndexes (vs.edit, drag.track, v);
                    locate (v[(size_t) drag.index]);
                    break;
                }
                case What::end:
                {
                    const double lo = d.tracks.empty() ? 0.0 : d.tracks.back().start + minGap;
                    cl::setEnd (vs.edit, juce::jmax (lo, t));
                    break;
                }
                case What::none: break;
            }
        }

        void mouseUp() { drag = {}; }
        bool isDragging() const { return drag.what != What::none; }

        void mouseDoubleClick (const juce::MouseEvent& e, juce::Rectangle<float> a)
        {
            namespace cl = tonkori::cdlayout;
            area = a;
            drag = {};
            auto d = cl::read (vs.edit);
            const auto hit = hitTest (d, (float) e.x);
            if (hit.what == What::start || hit.what == What::index || hit.what == What::pregap)
            {
                if (openWindow) openWindow (hit.track);
                return;
            }
            if (hit.what == What::end) return;
            addTrackAt (d, timeAt (e.x, d, e.mods));
        }

        juce::String tooltip (const juce::MouseEvent& e, juce::Rectangle<float> a, juce::MouseCursor& cursor)
        {
            area = a;
            auto d = tonkori::cdlayout::read (vs.edit);
            const auto hit = hitTest (d, (float) e.x);
            cursor = hit.what == What::none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor;
            switch (hit.what)
            {
                case What::start:  return "CD track " + juce::String (hit.track + 1) + ": drag to move (INDEX 01) - double-click: properties - Opt-click: remove";
                case What::pregap: return hit.track == 0 ? "Start of the disc (track 1's pregap, at least 2 s): drag to change"
                                                         : "Pause before track " + juce::String (hit.track + 1) + " (INDEX 00): drag to change, onto the flag for none";
                case What::index:  return "Index " + juce::String (hit.index + 2) + " of track " + juce::String (hit.track + 1) + ": drag to move - Opt-click: remove";
                case What::end:    return d.end ? "End of the disc (lead-out): drag to move - Opt-click: follow the session's end"
                                                : "End of the disc, following the session's end: drag to set it";
                case What::none:   break;
            }
            return d.tracks.empty() ? "Double-click to place CD track 1" : "Double-click: add a CD track - right-click: CD options";
        }

    private:
        ViewState& vs;
        juce::Rectangle<float> area;
        enum class What { none, start, pregap, index, end };
        struct Drag { What what = What::none; juce::ValueTree track; int index = -1; } drag;
        struct Hit { What what = What::none; int track = -1, index = -1; };

        static void drawHandle (juce::Graphics& g, float x, float bottom, juce::Colour c)
        {
            juce::Path p;
            p.addTriangle (x - 4.5f, bottom, x + 4.5f, bottom, x, bottom - 7.0f);
            g.setColour (c);
            g.fillPath (p);
        }

        Hit hitTest (const tonkori::cdlayout::Data& d, float px) const
        {
            namespace cl = tonkori::cdlayout;
            auto x = [&] (double t) { return vs.timeToX (te::TimePosition::fromSeconds (t)); };
            Hit best;
            float bestDist = 6.0f;
            auto consider = [&] (What w, int track, int index, double t, float reach)
            {
                const float dist = std::abs (x (t) - px);
                if (dist < reach && dist < bestDist) { bestDist = dist; best = { w, track, index }; }
            };
            if (d.tracks.empty()) return best;
            consider (What::end, -1, -1, cl::endOf (vs.edit, d), 6.0f);
            for (size_t i = 0; i < d.tracks.size(); ++i)
            {
                const auto& t = d.tracks[i];
                for (size_t k = 0; k < t.indexes.size(); ++k) consider (What::index, (int) i, (int) k, t.indexes[k], 5.0f);
                if (t.pregap > 0) consider (What::pregap, (int) i, -1, t.start - t.pregap, 5.0f);
            }
            // track flags win ties
            for (size_t i = 0; i < d.tracks.size(); ++i)
                if (std::abs (x (d.tracks[i].start) - px) < 6.0f && std::abs (x (d.tracks[i].start) - px) <= bestDist + 1.0f)
                { bestDist = std::abs (x (d.tracks[i].start) - px); best = { What::start, (int) i, -1 }; }
            return best;
        }

        double timeAt (int px, const tonkori::cdlayout::Data& d, const juce::ModifierKeys& mods) const
        {
            auto t = vs.xToTime (px);
            if (! mods.isShiftDown()) t = vs.snap (t);
            const double origin = d.tracks.empty() ? 0.0 : tonkori::cdlayout::originOf (d);
            return juce::jmax (0.0, tonkori::cdlayout::snapToFrame (t.inSeconds(), origin));
        }

        void locate (double t)
        {
            vs.insertMarker = te::TimePosition::fromSeconds (juce::jmax (0.0, t));
            auto& tr = vs.edit.getTransport();
            if (! tr.isPlaying()) tr.setPosition (vs.insertMarker);
            vs.changed();
        }

        void addTrackAt (const tonkori::cdlayout::Data& d, double t)
        {
            namespace cl = tonkori::cdlayout;
            vs.edit.getUndoManager().beginNewTransaction ("Add CD track");
            cl::addTrack (vs.edit, t, d.tracks.empty() || t < d.tracks.front().start ? cl::firstPregap : 0.0);
        }

        void menu (const tonkori::cdlayout::Data& d, Hit hit, double t)
        {
            namespace cl = tonkori::cdlayout;
            auto& um = vs.edit.getUndoManager();
            auto& edit = vs.edit;
            juce::PopupMenu m;
            m.addSectionHeader ("CD at " + tonkori::cd::msf (cl::toFrame (t, cl::originOf (d))) + " (disc time)");
            m.addItem ("Add a CD track here", [this, d, t] { addTrackAt (d, t); });
            const int inside = cl::trackIndexAt (d, t);
            if (inside >= 0 && t > d.tracks[(size_t) inside].start)
            {
                auto st = d.tracks[(size_t) inside].state;
                m.addItem ("Add an index point to track " + juce::String (inside + 1) + " here", [&edit, &um, st, t]
                {
                    um.beginNewTransaction ("Add CD index");
                    cl::addIndex (edit, st, t);
                });
            }
            if (hit.track >= 0 && (hit.what == What::start || hit.what == What::pregap))
            {
                const int i = hit.track;
                auto st = d.tracks[(size_t) i].state;
                m.addSeparator();
                m.addItem ("Track " + juce::String (i + 1) + " properties...", [this, i] { if (openWindow) openWindow (i); });
                juce::PopupMenu pause;
                const auto current = d.tracks[(size_t) i].pregap;
                const std::vector<double> choices = i == 0 ? std::vector<double> { 2, 3, 4, 5 } : std::vector<double> { 0, 0.5, 1, 1.5, 2, 3, 4 };
                for (double c : choices)
                    pause.addItem (c == 0 ? juce::String ("None (gapless)") : juce::String (c, 1) + " s", true, std::abs (current - c) < 0.007,
                                   [&edit, &um, st, c] { um.beginNewTransaction ("Change CD pause"); cl::setPregap (edit, st, c); });
                m.addSubMenu (i == 0 ? "Pregap before track 1" : "Pause before track " + juce::String (i + 1), pause);
                m.addItem ("Remove track " + juce::String (i + 1), [&edit, &um, st] { um.beginNewTransaction ("Remove CD track"); cl::removeTrack (edit, st); });
            }
            if (hit.what == What::index)
            {
                auto tr = d.tracks[(size_t) hit.track];
                const int k = hit.index;
                m.addItem ("Remove index " + juce::String (k + 2), [&edit, &um, tr, k]
                {
                    um.beginNewTransaction ("Remove CD index");
                    auto v = tr.indexes;
                    v.erase (v.begin() + k);
                    cl::setIndexes (edit, tr.state, v);
                });
            }
            m.addSeparator();
            m.addItem ("End the disc here", ! d.tracks.empty(), false, [&edit, &um, t] { um.beginNewTransaction ("Move the end of the CD"); cl::setEnd (edit, t); });
            m.addItem ("End the disc with the session", true, ! d.end, [&edit, &um] { um.beginNewTransaction ("Move the end of the CD"); cl::setEnd (edit, std::nullopt); });
            m.addSeparator();
            m.addItem ("Tracks from markers", ! edit.getMarkerManager().getMarkers().isEmpty(), false, [&edit, &um]
            {
                um.beginNewTransaction ("CD tracks from markers");
                cl::tracksFromMarkers (edit);
            });
            m.addItem ("Tracks from clips (songs on all tracks)", [&edit, &um]
            {
                um.beginNewTransaction ("CD tracks from clips");
                cl::tracksFromClips (edit, te::getAllTracks (edit));
            });
            auto selected = vs.selection.getItemsOfType<te::Track>();
            m.addItem ("Tracks from clips on the selected tracks", ! selected.isEmpty(), false, [&edit, &um, selected]
            {
                um.beginNewTransaction ("CD tracks from clips");
                cl::tracksFromClips (edit, selected);
            });
            if (! d.tracks.empty())
                m.addItem ("Remove all CD tracks", [&edit, &um] { um.beginNewTransaction ("Remove CD layout"); cl::clear (edit); });
            m.addSeparator();
            m.addItem ("CD / DDP window...", [this, hit] { if (openWindow) openWindow (hit.track); });
            m.addItem ("Hide the CD strip", [this] { if (hide) hide(); });
            tonkori::ui::showMenu ("cd", m, juce::PopupMenu::Options());
        }
    };
}

#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../video/VideoTrackReader.h"

namespace te = tracktion;

/*  Build 57: the video tracks window, the Video Universe and the video monitor.

    - VideoTracksPanel: every video track with its playlists, clips drawn on a timeline; select, move (frame by
      frame on the session's timecode rate), trim either edge, split at the playhead, nudge, delete; new and
      duplicated playlists, satellite and mute per track; every edit one Undo step.
    - VideoUniverse: the whole session's picture at a glance, a row of frames per track; click or drag to locate.
    - VideoMonitor: every track's picture at the time being heard, side by side, each with the session timecode
      burned in.
    Frames are decoded on each component's own thread (a Reader per thread), never on the message thread. */

namespace tonkori::ui
{
    namespace vt = tonkori::video::tracks;

    /** Watches the session's video tracks and keeps a copy for painting. */
    class VideoTracksModel : private juce::ValueTree::Listener
    {
    public:
        explicit VideoTracksModel (te::Edit& e) : edit (e)
        {
            edit.state.addListener (this);
            reload();
        }
        ~VideoTracksModel() override { edit.state.removeListener (this); }

        te::Edit& edit;
        std::vector<vt::Track> tracks;
        std::function<void()> onChange;

        void reload() { tracks = vt::read (edit); if (onChange) onChange(); }

    private:
        bool ours (const juce::ValueTree& v) const
        {
            for (auto p = v; p.isValid(); p = p.getParent()) if (p.hasType (vt::rootType)) return true;
            return false;
        }
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier&) override { if (ours (v)) reload(); }
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override             { if (ours (p) || c.hasType (vt::rootType)) reload(); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree& c, int) override      { if (ours (p) || c.hasType (vt::rootType)) reload(); }
        void valueTreeChildOrderChanged (juce::ValueTree& p, int, int) override                 { if (ours (p)) reload(); }
    };

    //==============================================================================
    /** Decodes, on its own thread, the pictures a component asks for: (track index, time, size) jobs, newest first. */
    class VideoTrackDecoder : private juce::Thread
    {
    public:
        VideoTrackDecoder() : juce::Thread ("Tonkori video tracks") { startThread (juce::Thread::Priority::normal); }
        ~VideoTrackDecoder() override { stopThread (3000); }

        struct Job { juce::String key; vt::Track track; double time = 0; int w = 0, h = 0; juce::String timecode; };

        /** Replaces the waiting jobs with these. */
        void request (std::vector<Job> jobs)
        {
            const juce::ScopedLock sl (lock);
            pending = std::move (jobs);
            notify();
        }

        juce::Image get (const juce::String& key)
        {
            const juce::ScopedLock sl (lock);
            auto it = done.find (key);
            return it != done.end() ? it->second : juce::Image();
        }
        bool has (const juce::String& key) { const juce::ScopedLock sl (lock); return done.count (key) > 0; }
        void forget() { const juce::ScopedLock sl (lock); done.clear(); }

        std::function<void()> onDone;

    private:
        void run() override
        {
            vt::Reader reader;
            while (! threadShouldExit())
            {
                Job job;
                {
                    const juce::ScopedLock sl (lock);
                    if (! pending.empty()) { job = std::move (pending.front()); pending.erase (pending.begin()); }
                }
                if (job.key.isEmpty()) { wait (50); continue; }
                auto img = reader.frame (job.track, job.time, job.w, job.h, job.timecode);
                {
                    const juce::ScopedLock sl (lock);
                    done[job.key] = img;
                    if (done.size() > 600) done.erase (done.begin());
                }
                if (onDone) juce::MessageManager::callAsync ([cb = onDone] { cb(); });
            }
        }

        juce::CriticalSection lock;
        std::vector<Job> pending;
        std::map<juce::String, juce::Image> done;
    };

    //==============================================================================
    class VideoMonitor : public juce::Component, private juce::Timer
    {
    public:
        VideoMonitor (te::Edit& e, std::function<double()> offsetMs, std::function<te::TimePosition()> stoppedPosition)
            : model (e), offset (std::move (offsetMs)), stopped (std::move (stoppedPosition))
        {
            juce::Component::SafePointer<VideoMonitor> safe (this);
            decoder.onDone = [safe] { if (safe) safe->repaint(); };
            model.onChange = [safe] { if (safe) safe->repaint(); };
            setSize (960, 540);
            startTimerHz (30);
        }

        /** The time whose pictures are on screen. */
        double shownTime() const { return shown; }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colours::black);
            const auto cells = layout();
            if (cells.empty())
            {
                g.setColour (juce::Colours::grey);
                g.drawText ("No video tracks: Video Tracks > New Video Track", getLocalBounds(), juce::Justification::centred);
                return;
            }
            const auto tc = vt::overlayText (model.edit, shown);
            for (auto& c : cells)
            {
                auto r = c.area.reduced (2);
                auto img = decoder.get (keyFor (c.track, r));
                if (img.isValid()) g.drawImageWithin (img, r.getX(), r.getY(), r.getWidth(), r.getHeight() - 16, juce::RectanglePlacement::centred);
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.setFont (juce::FontOptions (12.0f));
                const auto& t = model.tracks[(size_t) c.track];
                g.drawText (t.name + (t.current() != nullptr ? "  [" + t.current()->name + "]" : juce::String()) + (t.satellite ? "  satellite" : ""),
                            r.removeFromBottom (16), juce::Justification::centredLeft);
                vt::drawOverlay (g, c.area.withTrimmedBottom (16), tc, cells.size() > 1 ? 0.8f : 1.0f);
            }
        }

    private:
        struct Cell { int track; juce::Rectangle<int> area; };
        std::vector<Cell> layout() const
        {
            std::vector<Cell> out;
            std::vector<int> shownTracks;
            for (int i = 0; i < (int) model.tracks.size(); ++i) if (! model.tracks[(size_t) i].mute) shownTracks.push_back (i);
            const int n = (int) shownTracks.size();
            if (n == 0) return out;
            const int cols = (int) std::ceil (std::sqrt ((double) n)), rows = (n + cols - 1) / cols;
            const int cw = getWidth() / cols, ch = getHeight() / rows;
            for (int k = 0; k < n; ++k) out.push_back ({ shownTracks[(size_t) k], { (k % cols) * cw, (k / cols) * ch, cw, ch } });
            return out;
        }

        juce::String keyFor (int track, juce::Rectangle<int> r) const
        {
            return model.tracks[(size_t) track].id + "@" + juce::String (frameOf (shown)) + "/" + juce::String (r.getWidth()) + "x" + juce::String (r.getHeight());
        }
        static juce::int64 frameOf (double t) { return (juce::int64) std::floor (t * 120.0 + 1e-6); }

        void timerCallback() override
        {
            auto& tr = model.edit.getTransport();
            const bool playing = tr.isPlaying();
            const double pos = playing ? tr.getPosition().inSeconds() : stopped().inSeconds();
            shown = vt::pictureTime (playing, pos, model.edit.engine.getDeviceManager().getOutputLatencySeconds(), offset ? offset() : 0.0);
            std::vector<VideoTrackDecoder::Job> jobs;
            const auto tc = vt::overlayText (model.edit, shown);
            for (auto& c : layout())
            {
                auto r = c.area.reduced (2);
                const auto key = keyFor (c.track, r);
                if (! decoder.has (key)) jobs.push_back ({ key, model.tracks[(size_t) c.track], shown, r.getWidth(), r.getHeight() - 16, tc });
            }
            if (! jobs.empty()) decoder.request (std::move (jobs));
            repaint();
        }

        VideoTracksModel model;
        VideoTrackDecoder decoder;
        std::function<double()> offset;
        std::function<te::TimePosition()> stopped;
        double shown = 0;
    };

    //==============================================================================
    class VideoUniverse : public juce::Component, private juce::Timer
    {
    public:
        VideoUniverse (te::Edit& e, std::function<te::TimePosition()> stoppedPosition, std::function<void (double)> locate)
            : model (e), stopped (std::move (stoppedPosition)), locateTo (std::move (locate))
        {
            juce::Component::SafePointer<VideoUniverse> safe (this);
            decoder.onDone = [safe] { if (safe) safe->repaint(); };
            model.onChange = [safe] { if (safe) { safe->decoder.forget(); safe->repaint(); } };
            setSize (1000, 300);
            startTimerHz (15);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff101214));
            const auto lay = vt::universe::layoutFor (model.tracks, model.edit.getLength().inSeconds(), juce::jmax (1, getWidth() - labelWidth));
            const int n = (int) model.tracks.size();
            if (n == 0) { g.setColour (juce::Colours::grey); g.drawText ("No video tracks", getLocalBounds(), juce::Justification::centred); return; }
            const int rowH = juce::jmax (24, getHeight() / n);
            std::vector<VideoTrackDecoder::Job> jobs;
            for (int i = 0; i < n; ++i)
            {
                const auto& t = model.tracks[(size_t) i];
                auto row = juce::Rectangle<int> (0, i * rowH, getWidth(), rowH).reduced (0, 1);
                g.setColour (juce::Colour (0xff1c2024));
                g.fillRect (row);
                g.setColour (juce::Colours::white.withAlpha (0.8f));
                g.setFont (juce::FontOptions (12.0f));
                g.drawFittedText (t.name + "\n" + (t.current() != nullptr ? t.current()->name : juce::String()), row.removeFromLeft (labelWidth).reduced (6, 2), juce::Justification::centredLeft, 2);
                const int thumbW = juce::jmax (16, (int) (row.getHeight() * 16 / 9));
                for (double tt : lay.tileTimes (thumbW))
                {
                    const int x = row.getX() + (int) lay.timeToX (tt) - thumbW / 2;
                    const auto at = vt::resolve (t, tt);
                    if (at.what == vt::At::What::nothing) continue;
                    const auto key = t.id + "@" + juce::String (tt, 3) + "/" + juce::String (thumbW);
                    auto img = decoder.get (key);
                    if (img.isValid()) g.drawImageWithin (img, x, row.getY(), thumbW - 1, row.getHeight(), juce::RectanglePlacement::centred);
                    else
                    {
                        g.setColour (juce::Colour (0xff2c3440));
                        g.fillRect (x, row.getY(), thumbW - 1, row.getHeight());
                        if (! decoder.has (key)) jobs.push_back ({ key, t, tt, thumbW, row.getHeight(), {} });
                    }
                }
            }
            if (! jobs.empty()) decoder.request (std::move (jobs));
            // the playhead
            const float x = (float) labelWidth + lay.timeToX (position);
            g.setColour (juce::Colours::orange);
            g.drawLine (x, 0, x, (float) getHeight(), 2.0f);
        }

        void mouseDown (const juce::MouseEvent& e) override { locate (e.x); }
        void mouseDrag (const juce::MouseEvent& e) override { locate (e.x); }

    private:
        static constexpr int labelWidth = 110;

        void locate (int x)
        {
            const auto lay = vt::universe::layoutFor (model.tracks, model.edit.getLength().inSeconds(), juce::jmax (1, getWidth() - labelWidth));
            const double t = lay.xToTime ((float) (x - labelWidth));
            if (locateTo) locateTo (t);
        }

        void timerCallback() override
        {
            auto& tr = model.edit.getTransport();
            const double p = tr.isPlaying() ? tr.getPosition().inSeconds() : stopped().inSeconds();
            if (std::abs (p - position) > 1e-4) { position = p; repaint(); }
        }

        VideoTracksModel model;
        VideoTrackDecoder decoder;
        std::function<te::TimePosition()> stopped;
        std::function<void (double)> locateTo;
        double position = 0;
    };

    //==============================================================================
    class VideoTracksPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<te::TimePosition()> playhead;
            std::function<void (double)> locate;
            std::function<double()> fps;                     // the session's timecode rate, for nudges and frame snapping
            std::function<void()> changed;                   // after an edit (the picture row follows V1)
            std::function<void (const juce::String& trackId)> addClipFromFile;
            std::function<void()> openUniverse, openMonitor;
        };

        VideoTracksPanel (te::Edit& e, Host h) : model (e), host (std::move (h))
        {
            juce::Component::SafePointer<VideoTracksPanel> safe (this);
            model.onChange = [safe] { if (safe) safe->repaint(); };
            for (auto* b : { &addTrackButton, &addClipButton, &splitButton, &deleteButton, &universeButton, &monitorButton })
            {
                addAndMakeVisible (*b);
            }
            addTrackButton.onClick = [this] { edit ("New video track", [&] (juce::UndoManager* um) { selectedTrack = vt::addTrack (model.edit, {}, um); }); };
            addClipButton.onClick = [this] { if (host.addClipFromFile) host.addClipFromFile (selectedTrackOrFirst()); };
            splitButton.onClick = [this] { splitAtPlayhead(); };
            deleteButton.onClick = [this] { deleteSelected(); };
            universeButton.onClick = [this] { if (host.openUniverse) host.openUniverse(); };
            monitorButton.onClick = [this] { if (host.openMonitor) host.openMonitor(); };
            setWantsKeyboardFocus (true);
            setSize (1000, 260);
            startTimerHz (20);
        }

        const juce::String& selectedClip() const { return selected; }
        void select (const juce::String& clipId, const juce::String& trackId) { selected = clipId; selectedTrack = trackId; repaint(); }

        //==============================================================================
        void splitAtPlayhead()
        {
            const double at = host.playhead ? host.playhead().inSeconds() : 0.0;
            juce::String clip = selected;
            if (clip.isEmpty())
                for (auto& t : model.tracks) if (t.id == selectedTrackOrFirst()) if (auto* p = t.current()) for (auto& c : p->clips) if (at > c.start && at < c.end()) clip = c.id;
            if (clip.isEmpty()) return;
            edit ("Split video clip", [&] (juce::UndoManager* um) { vt::split (model.edit, clip, at, um); });
        }

        void deleteSelected()
        {
            if (selected.isEmpty()) return;
            const auto id = selected;
            edit ("Delete video clip", [&] (juce::UndoManager* um) { vt::deleteClip (model.edit, id, um); });
            selected.clear();
        }

        void nudgeSelected (int frames)
        {
            if (selected.isEmpty()) return;
            const auto id = selected;
            const double fps = host.fps ? host.fps() : 25.0;
            edit ("Nudge video clip", [&] (juce::UndoManager* um) { vt::nudge (model.edit, id, frames, fps, um); });
        }

        //==============================================================================
        void resized() override
        {
            auto bar = getLocalBounds().removeFromTop (barHeight).reduced (4, 3);
            for (auto* b : { &addTrackButton, &addClipButton, &splitButton, &deleteButton, &universeButton, &monitorButton })
                b->setBounds (bar.removeFromLeft (juce::jmax (70, b->getBestWidthForHeight (bar.getHeight()) + 16)).reduced (2, 0));
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff15181b));
            const auto lanes = getLocalBounds().withTrimmedTop (barHeight + rulerHeight);
            // the ruler: session timecode
            auto ruler = getLocalBounds().withTrimmedTop (barHeight).removeFromTop (rulerHeight).withTrimmedLeft (headerWidth);
            g.setColour (juce::Colour (0xff22272c));
            g.fillRect (ruler);
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.setFont (juce::FontOptions (10.0f));
            const double step = niceStep();
            for (double t = std::ceil (scrollTime / step) * step; timeToX (t) < getWidth(); t += step)
            {
                const float x = timeToX (t);
                g.drawVerticalLine ((int) x, (float) ruler.getY() + 10.0f, (float) ruler.getBottom());
                g.drawText (vt::overlayText (model.edit, t), (int) x + 2, ruler.getY(), 90, 12, juce::Justification::left);
            }
            for (int i = 0; i < (int) model.tracks.size(); ++i)
            {
                const auto& t = model.tracks[(size_t) i];
                auto row = juce::Rectangle<int> (0, lanes.getY() + i * laneHeight, getWidth(), laneHeight);
                g.setColour (t.id == selectedTrack ? juce::Colour (0xff26303a) : juce::Colour (0xff1d2126));
                g.fillRect (row.reduced (0, 1));
                auto head = row.removeFromLeft (headerWidth).reduced (6, 4);
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
                g.drawText (t.name, head.removeFromTop (16), juce::Justification::left);
                g.setFont (juce::FontOptions (11.0f));
                g.setColour (juce::Colours::white.withAlpha (0.7f));
                g.drawText ((t.current() != nullptr ? t.current()->name : juce::String ("-")) + "  (" + juce::String ((int) t.playlists.size()) + ")  v",
                            head.removeFromTop (14), juce::Justification::left);
                auto flags = head.removeFromTop (16);
                drawFlag (g, flags.removeFromLeft (22), "S", t.satellite, juce::Colours::deepskyblue);
                drawFlag (g, flags.removeFromLeft (22), "M", t.mute, juce::Colours::orange);
                if (const auto* p = t.current())
                    for (auto& c : p->clips)
                    {
                        const float x1 = juce::jmax ((float) headerWidth, timeToX (c.start)), x2 = timeToX (c.end());
                        if (x2 < headerWidth || x1 > getWidth()) continue;
                        auto r = juce::Rectangle<float> (x1, (float) row.getY() + 4, juce::jmax (2.0f, x2 - x1), (float) row.getHeight() - 8);
                        const bool offline = ! c.file.existsAsFile() && ! c.file.getFileName().contains ("%");
                        g.setColour (offline ? juce::Colour (0xff5a2a2a) : (t.satellite ? juce::Colour (0xff1f4a5a) : juce::Colour (0xff3a5f8a)));
                        g.fillRoundedRectangle (r, 3.0f);
                        g.setColour (c.id == selected ? juce::Colours::yellow : juce::Colours::white.withAlpha (0.4f));
                        g.drawRoundedRectangle (r, 3.0f, c.id == selected ? 2.0f : 1.0f);
                        g.setColour (juce::Colours::white);
                        g.setFont (juce::FontOptions (11.0f));
                        g.drawText (c.name + (offline ? "  (offline)" : ""), r.reduced (4, 2).toNearestInt(), juce::Justification::topLeft, true);
                    }
            }
            const double ph = host.playhead ? host.playhead().inSeconds() : 0.0;
            if (timeToX (ph) >= headerWidth)
            {
                g.setColour (juce::Colours::orange);
                g.drawVerticalLine ((int) timeToX (ph), (float) barHeight, (float) getHeight());
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            grabKeyboardFocus();
            const auto hit = hitTestAt (e.position);
            if (hit.track < 0)
            {
                if (e.y < barHeight + rulerHeight && e.x > headerWidth && host.locate) host.locate (xToTime ((float) e.x));
                return;
            }
            const auto& t = model.tracks[(size_t) hit.track];
            selectedTrack = t.id;
            if (e.x < headerWidth)
            {
                const int y = e.y - (barHeight + rulerHeight + hit.track * laneHeight);
                if (y >= 34 && y < 52 && e.x < 6 + 22) { edit ("Video satellite", [&] (juce::UndoManager* um) { vt::setSatellite (model.edit, t.id, ! t.satellite, um); }); return; }
                if (y >= 34 && y < 52 && e.x < 6 + 44) { edit ("Video mute", [&] (juce::UndoManager* um) { vt::setMute (model.edit, t.id, ! t.mute, um); }); return; }
                if ((y >= 20 && y < 34) || e.mods.isPopupMenu()) { trackMenu (t); return; }
                repaint();
                return;
            }
            selected = hit.clip.id;
            if (e.mods.isPopupMenu()) { clipMenu (t, hit.clip); repaint(); return; }
            drag = {};
            drag.active = hit.clip.id.isNotEmpty();
            drag.clip = hit.clip;
            drag.mode = hit.edge;
            if (drag.active) model.edit.getUndoManager().beginNewTransaction (drag.mode == Edge::left ? "Trim video clip start" : (drag.mode == Edge::right ? "Trim video clip end" : "Move video clip"));
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! drag.active) return;
            const double fps = host.fps ? host.fps() : 25.0;
            const double dt = std::round ((xToTime ((float) e.x) - xToTime ((float) e.getMouseDownX())) * fps) / fps;     // whole frames
            // each step of the drag from the clip's original place: the last step undone first, so neighbours come back
            auto* um = &model.edit.getUndoManager();
            um->undoCurrentTransactionOnly();
            um->beginNewTransaction (drag.mode == Edge::left ? "Trim video clip start" : (drag.mode == Edge::right ? "Trim video clip end" : "Move video clip"));
            if (drag.mode == Edge::left)       vt::trimStart (model.edit, drag.clip.id, drag.clip.start + dt, um);
            else if (drag.mode == Edge::right) vt::trimEnd (model.edit, drag.clip.id, drag.clip.end() + dt, um);
            else                               vt::moveClip (model.edit, drag.clip.id, drag.clip.start + dt, um);
            changed();
        }

        void mouseUp (const juce::MouseEvent&) override { drag.active = false; }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            {
                const double at = xToTime ((float) e.x);
                pxPerSecond = juce::jlimit (2.0, 2000.0, pxPerSecond * (w.deltaY > 0 ? 1.25 : 0.8));
                scrollTime = juce::jmax (0.0, at - (e.x - headerWidth) / pxPerSecond);
            }
            else scrollTime = juce::jmax (0.0, scrollTime - (w.deltaY + w.deltaX) * 200.0 / pxPerSecond);
            repaint();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
            if (k == juce::KeyPress::leftKey)  { nudgeSelected (k.getModifiers().isShiftDown() ? -10 : -1); return true; }
            if (k == juce::KeyPress::rightKey) { nudgeSelected (k.getModifiers().isShiftDown() ? 10 : 1); return true; }
            if (k.getTextCharacter() == 'b' || k.getTextCharacter() == 'B') { splitAtPlayhead(); return true; }
            return false;
        }

    private:
        static constexpr int barHeight = 30, rulerHeight = 18, headerWidth = 150, laneHeight = 60;
        enum class Edge { body, left, right };
        struct Hit { int track = -1; vt::Clip clip; Edge edge = Edge::body; };
        struct Drag { bool active = false; vt::Clip clip; Edge mode = Edge::body; } drag;

        VideoTracksModel model;
        Host host;
        juce::String selected, selectedTrack;
        double pxPerSecond = 40.0, scrollTime = 0.0;
        juce::TextButton addTrackButton { "New Video Track" }, addClipButton { "Add Clip..." }, splitButton { "Split" }, deleteButton { "Delete" },
                         universeButton { "Video Universe" }, monitorButton { "Monitor" };

        float timeToX (double t) const { return (float) (headerWidth + (t - scrollTime) * pxPerSecond); }
        double xToTime (float x) const { return scrollTime + (x - headerWidth) / pxPerSecond; }
        double niceStep() const
        {
            for (double s : { 0.04, 0.2, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0, 300.0, 600.0 }) if (s * pxPerSecond >= 90.0) return s;
            return 3600.0;
        }

        juce::String selectedTrackOrFirst() const
        {
            if (selectedTrack.isNotEmpty()) return selectedTrack;
            return model.tracks.empty() ? juce::String() : model.tracks.front().id;
        }

        Hit hitTestAt (juce::Point<float> p) const
        {
            Hit h;
            const int lanesTop = barHeight + rulerHeight;
            if (p.y < lanesTop) return h;
            const int i = (int) ((p.y - lanesTop) / laneHeight);
            if (i < 0 || i >= (int) model.tracks.size()) return h;
            h.track = i;
            if (const auto* pl = model.tracks[(size_t) i].current())
                for (auto& c : pl->clips)
                {
                    const float x1 = timeToX (c.start), x2 = timeToX (c.end());
                    if (p.x >= x1 && p.x <= x2)
                    {
                        h.clip = c;
                        h.edge = p.x - x1 < 6 ? Edge::left : (x2 - p.x < 6 ? Edge::right : Edge::body);
                        break;
                    }
                }
            return h;
        }

        static void drawFlag (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool on, juce::Colour c)
        {
            r = r.reduced (2, 1);
            g.setColour (on ? c : juce::Colour (0xff30363c));
            g.fillRoundedRectangle (r.toFloat(), 3.0f);
            g.setColour (on ? juce::Colours::black : juce::Colours::white.withAlpha (0.7f));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (text, r, juce::Justification::centred);
        }

        template <typename Fn>
        void edit (const juce::String& name, Fn&& fn)
        {
            auto* um = &model.edit.getUndoManager();
            um->beginNewTransaction (name);
            fn (um);
            changed();
        }

        void changed()
        {
            vt::mirrorToSessionVideo (model.edit);
            if (host.changed) host.changed();
            repaint();
        }

        void trackMenu (const vt::Track& t)
        {
            juce::PopupMenu m, lists;
            for (int i = 0; i < (int) t.playlists.size(); ++i)
                lists.addItem (t.playlists[(size_t) i].name, true, i == t.active, [this, id = t.id, i] { edit ("Video playlist", [&] (juce::UndoManager* um) { vt::setActivePlaylist (model.edit, id, i, um); }); });
            m.addSubMenu ("Playlist", lists);
            m.addItem ("New Playlist", [this, id = t.id] { edit ("New video playlist", [&] (juce::UndoManager* um) { vt::newPlaylist (model.edit, id, {}, false, um); }); });
            m.addItem ("Duplicate Playlist", [this, id = t.id] { edit ("Duplicate video playlist", [&] (juce::UndoManager* um) { vt::newPlaylist (model.edit, id, {}, true, um); }); });
            m.addSeparator();
            m.addItem ("Satellite (picture played by the video satellite)", true, t.satellite, [this, id = t.id, on = t.satellite] { edit ("Video satellite", [&] (juce::UndoManager* um) { vt::setSatellite (model.edit, id, ! on, um); }); });
            m.addItem ("Mute", true, t.mute, [this, id = t.id, on = t.mute] { edit ("Video mute", [&] (juce::UndoManager* um) { vt::setMute (model.edit, id, ! on, um); }); });
            m.addItem ("Add Clip...", [this, id = t.id] { if (host.addClipFromFile) host.addClipFromFile (id); });
            m.addSeparator();
            m.addItem ("Delete Video Track", [this, id = t.id] { edit ("Delete video track", [&] (juce::UndoManager* um) { vt::removeTrack (model.edit, id, um); }); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        void clipMenu (const vt::Track&, const vt::Clip& c)
        {
            juce::PopupMenu m;
            m.addItem ("Split at Playhead", [this] { splitAtPlayhead(); });
            m.addItem ("Nudge Back One Frame", [this] { nudgeSelected (-1); });
            m.addItem ("Nudge Forward One Frame", [this] { nudgeSelected (1); });
            m.addItem ("Move to Playhead", [this, id = c.id] { const double ph = host.playhead ? host.playhead().inSeconds() : 0.0; edit ("Move video clip", [&] (juce::UndoManager* um) { vt::moveClip (model.edit, id, ph, um); }); });
            m.addItem ("Locate to Clip Start", [this, s = c.start] { if (host.locate) host.locate (s); });
            m.addSeparator();
            m.addItem ("Relink " + c.file.getFileName() + "...", [this, f = c.file]
            {
                auto chooser = std::make_shared<juce::FileChooser> ("Relink " + f.getFileName(), f.getParentDirectory(), tonkori::video::fileExtensions().joinIntoString (";"));
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, chooser, f] (const juce::FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) edit ("Relink video", [&] (juce::UndoManager* um) { vt::relink (model.edit, f, fc.getResult(), um); });
                });
            });
            m.addItem ("Delete", [this] { deleteSelected(); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        void timerCallback() override { repaint(); }
    };
}

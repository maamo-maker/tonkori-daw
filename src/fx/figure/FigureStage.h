#pragma once

#include "../FxUI.h"
#include "FigureTable.h"
#include <mutex>

/*  A figure in a window: the picture and the hand. The drawing is done on a thread of its own, which listens to what the
    processor keeps of its last moment (Processor::Heard) and reads its controls. It draws only while the window can be seen
    and something of the figure has changed, and holds itself to about a third of one core. A part that is a control lights up under
    the pointer and says what it is; dragged up it goes up, double-clicked it goes back. The space round it turns the figure. */

namespace tonkori::fx::figure
{
    class FigureStage : public juce::Component, public juce::SettableTooltipClient, private juce::Thread, private juce::Timer, private juce::AsyncUpdater
    {
    public:
        FigureStage (Processor& p, std::unique_ptr<Figure> f) : juce::Thread ("Figure"), proc (p), fig (std::move (f))
        {
            setOpaque (true); setComponentID ("fx.figure"); proc.watch (true); says = fig->says; handles = fig->handles;
            startThread (juce::Thread::Priority::low); startTimerHz (20);
        }
        /** The line under the picture that says what the machine is. */
        static constexpr int words = 24;
        /** While this is so no figure is drawn, as if its window were hidden. The self-test sets it, so that the machines do not take from what it is measuring; the group about them lets them go. */
        static std::atomic<bool>& resting() { static std::atomic<bool> r { false }; return r; }
        /** Whom a figure asks where the controls stand. */
        static void asks (Live& live, const Processor& p)
        {
            live.ctx = &p; live.rawOf = [] (const void* c, const char* id) { return static_cast<const Processor*> (c)->raw (id); }; live.placeOf = [] (const void* c, const char* id) { auto* q = const_cast<Processor*> (static_cast<const Processor*> (c))->apvts.getParameter (id); return q != nullptr ? q->getValue() : 0.5f; };
            live.curveOf = [] (const void* c, float hz) { return (float) static_cast<const Processor*> (c)->curveNowDb (hz); };
        }
        ~FigureStage() override { mouseUp (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0, 0, 0, 0, 0, this, this, {}, {}, {}, 1, false)); stopTimer(); stop = true; signalThreadShouldExit(); notify(); stopThread (4000); cancelPendingUpdate(); proc.watch (false); }

        //==============================================================================
        // for the self-test, and for a picture for the manual
        const std::vector<Figure::Handle>& handlesNow() const { return handles; }
        bool finished() const { return allDone.load(); }
        int framesDrawn() const { return frames.load(); }
        /** A place where this part shows, or (-1, -1). */
        juce::Point<float> placeOf (int part) const
        {
            const std::lock_guard<std::mutex> g (lock); double x = 0, y = 0; int n = 0; if (shown == nullptr) return { -1, -1 };
            for (int j = 0; j < shown->h; ++j) for (int i = 0; i < shown->w; ++i) if (shown->part[(size_t) (j * shown->w + i)] == part) { x += i; y += j; ++n; }
            if (n == 0) return { -1, -1 }; const juce::Point<double> mid (x / n, y / n); juce::Point<int> best { -1, -1 }; double least = 1e18;
            for (int j = 0; j < shown->h; ++j) for (int i = 0; i < shown->w; ++i) if (shown->part[(size_t) (j * shown->w + i)] == part) if (const double d = juce::square (i - mid.x) + juce::square (j - mid.y); d < least) { least = d; best = { i, j }; }
            return { ((float) best.x + 0.5f) * 2 / shown->scale, ((float) best.y + 0.5f) * 2 / shown->scale };
        }
        juce::Image pictureNow() const { const std::lock_guard<std::mutex> g (lock); return shown == nullptr ? juce::Image() : shown->image.createCopy(); }

        //==============================================================================
        void paint (juce::Graphics& g) override
        {
            const auto px = (float) g.getInternalContext().getPhysicalPixelScaleFactor(); if (std::abs (px - pixel.load()) > 0.01f) { pixel = px; notify(); }
            std::shared_ptr<const Shown> s; { const std::lock_guard<std::mutex> l (lock); s = shown; }
            g.fillAll (col::bg);
            if (s != nullptr)
            {
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImageTransformed (s->image, juce::AffineTransform::scale ((float) getWidth() / (float) s->image.getWidth(), (float) (getHeight() - words) / (float) s->image.getHeight()));
                if (lit != 0)
                {
                    juce::Image m (juce::Image::SingleChannel, s->w, s->h, true, juce::SoftwareImageType()); { juce::Image::BitmapData d (m, juce::Image::BitmapData::writeOnly); for (int j = 0; j < s->h; ++j) for (int i = 0; i < s->w; ++i) if (s->part[(size_t) (j * s->w + i)] == lit) *d.getPixelPointer (i, j) = 255; }
                    g.setColour (col::lightTheme ? juce::Colour (0x30ffb040) : juce::Colours::white.withAlpha (0.17f)); g.drawImageTransformed (m, juce::AffineTransform::scale (2.0f / s->scale), true);
                }
            }
            { auto line = getLocalBounds().removeFromBottom (words); g.setColour (col::panel); g.fillRect (line); g.setColour (col::line); g.drawHorizontalLine (line.getY(), 0.0f, (float) getWidth()); g.setColour (col::textDim); g.setFont (font (11.5f)); g.drawFittedText (says, line.reduced (12, 1), juce::Justification::centredLeft, 1, 0.8f); }
            if (s != nullptr) for (auto& q : s->words)
            {
                const auto f = font (q.strong ? 12.0f : 10.5f, q.strong); g.setFont (f); const float wide_ = juce::GlyphArrangement::getStringWidth (f, q.text) + 4.0f; const auto box = juce::Rectangle<float> (wide_, 14.0f).withCentre ({ q.x, q.y });
                // (a seam of the window's own ground round each letter: it is read over whatever lies behind it)
                g.setColour (col::bg.withAlpha (0.55f)); for (auto d : { juce::Point<float> (1, 0), { -1, 0 }, { 0, 1 }, { 0, -1 } }) g.drawText (q.text, box + d, juce::Justification::centred, false);
                g.setColour (col::text.withMultipliedAlpha ((q.strong ? 1.0f : 0.80f) * q.bright)); g.drawText (q.text, box, juce::Justification::centred, false);
            }
            if (const auto* h = handleOf (lit)) if (auto* p = proc.apvts.getParameter (h->param))
            {
                Live where; asks (where, proc); const juce::String own (fig->tells (h->part, where)); const auto said = juce::String (h->name) + "   " + (own.isNotEmpty() ? own : p->getCurrentValueAsText()); const auto f = font (12.0f, true); const float wide = juce::GlyphArrangement::getStringWidth (f, said) + 20.0f; auto box = juce::Rectangle<float> (wide, 22.0f).withPosition (pointer.x + 14.0f, pointer.y - 30.0f); box = box.constrainedWithin (getLocalBounds().toFloat().reduced (4.0f));
                g.setColour (col::panel.withAlpha (0.94f)); g.fillRoundedRectangle (box, 5.0f); g.setColour (col::lineStrong); g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f); g.setColour (col::text); g.setFont (f); g.drawText (said, box, juce::Justification::centred, false);
            }
            g.setColour (col::line); g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        }
        void lookAndFeelChanged() override { notify(); }

        void mouseMove (const juce::MouseEvent& e) override { pointer = e.position; light (partAt (pointer)); }
        void mouseExit (const juce::MouseEvent&) override { light (0); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            pointer = e.position; held = nullptr; light (partAt (pointer)); lastY = e.position.y; from = { yaw.load(), pitch.load() };
            if (const auto* h = handleOf (lit); h != nullptr && h->sense == 0.0f) { if (auto* p = proc.apvts.getParameter (h->param)) { pressed = p; p->beginChangeGesture(); p->setValueNotifyingHost (1.0f); repaint(); } }
            else if (h != nullptr) if (auto* p = proc.apvts.getParameter (h->param)) { held = p; sense = h->sense; value = p->getValue(); p->beginChangeGesture(); both = h->across != nullptr && std::strcmp (h->across, h->param) == 0; side = h->across != nullptr && ! both ? proc.apvts.getParameter (h->across) : nullptr; if (side != nullptr) { sideValue = side->getValue(); side->beginChangeGesture(); } lastX = e.position.x;
                // (a part that lies on a plane goes where the pointer is, by where in it it was taken)
                flat = false; moved = false; Live where; asks (where, proc); V3 eye, toward; lineAt (e.position, eye, toward); float u = 0, v2 = 0; if (side != nullptr && fig->meets (lit, where, eye, toward, u, v2)) { flat = true; offU = held->convertFrom0to1 (value) - u; offV = side->convertFrom0to1 (sideValue) - v2; } }
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            pointer = e.position; if (pressed != nullptr) { repaint(); return; }
            if (held != nullptr && flat)
            {
                if (! moved && e.getDistanceFromDragStart() < 4) return; moved = true; Live where; asks (where, proc); V3 eye, toward; lineAt (e.position, eye, toward); float u = 0, v2 = 0; const int part = lit;
                if (fig->meets (part, where, eye, toward, u, v2)) { u += offU; v2 += offV; auto within = [] (const juce::RangedAudioParameter& q, float x) { const auto& n = q.getNormalisableRange(); return juce::jlimit (n.start, n.end, x); }; u = within (*held, u); v2 = within (*side, v2); if (! (e.mods.isCommandDown() || e.mods.isCtrlDown())) { fig->settle (part, where, u, v2); u = within (*held, u); v2 = within (*side, v2); } held->setValueNotifyingHost (held->convertTo0to1 (u)); side->setValueNotifyingHost (side->convertTo0to1 (v2)); }
                repaint(); return;
            }
            if (held != nullptr) { const bool fine = e.mods.isCommandDown() || e.mods.isCtrlDown(); value = juce::jlimit (0.0f, 1.0f, value + sense * ((lastY - e.position.y) / (fine ? 1400.0f : 210.0f) + (both ? (e.position.x - lastX) / (fine ? 5000.0f : (float) getWidth() * 0.82f) : 0.0f))); lastY = e.position.y; if (both) lastX = e.position.x; held->setValueNotifyingHost (value); if (side != nullptr) { sideValue = juce::jlimit (0.0f, 1.0f, sideValue + (e.position.x - lastX) / (fine ? 5000.0f : (float) getWidth() * 0.82f)); lastX = e.position.x; side->setValueNotifyingHost (sideValue); } repaint(); return; }
            yaw = juce::jlimit (-0.95f, 0.95f, from.x - (float) e.getDistanceFromDragStartX() * 0.006f); pitch = juce::jlimit (-0.12f, 0.75f, from.y + (float) e.getDistanceFromDragStartY() * 0.005f); notify();
        }
        void mouseUp (const juce::MouseEvent&) override { if (pressed != nullptr) { pressed->setValueNotifyingHost (0.0f); pressed->endChangeGesture(); pressed = nullptr; repaint(); } if (held != nullptr) held->endChangeGesture(); if (held != nullptr && side != nullptr) side->endChangeGesture(); if (held != nullptr && flat && ! moved) fig->tapped (lit); held = side = nullptr; flat = false; }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (const auto* h = handleOf (partAt (e.position))) { if (auto* p = h->sense == 0.0f ? nullptr : proc.apvts.getParameter (h->param)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); if (h->across != nullptr && std::strcmp (h->across, h->param) != 0) if (auto* q = proc.apvts.getParameter (h->across)) { q->beginChangeGesture(); q->setValueNotifyingHost (q->getDefaultValue()); q->endChangeGesture(); } } }
            else { yaw = 0.0f; pitch = 0.0f; notify(); }
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (const auto* h = handleOf (partAt (e.position)); h != nullptr && h->sense != 0.0f) if (auto* p = proc.apvts.getParameter (h->param)) { p->beginChangeGesture(); p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + h->sense * w.deltaY * 0.2f)); p->endChangeGesture(); repaint(); }
        }
        juce::MouseCursor getMouseCursor() override { const auto* h = handleOf (lit); return h == nullptr ? juce::MouseCursor::NormalCursor : (h->sense == 0.0f ? juce::MouseCursor::PointingHandCursor : (h->across != nullptr ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor)); }

    private:
        struct Word { float x, y, bright; bool strong; juce::String text; };
        struct Shown { juce::Image image; std::vector<std::uint8_t> part; int w = 0, h = 0; float scale = 1; std::vector<Word> words; };        // (parts at half its size)
        Processor& proc; std::unique_ptr<Figure> fig; std::vector<Figure::Handle> handles; juce::String says;
        mutable std::mutex lock; std::shared_ptr<const Shown> shown, next;
        std::atomic<bool> stop { false }, seen { false }, allDone { false }; std::atomic<int> frames { 0 }, wide { 0 }, high { 0 }; std::atomic<float> pixel { 2.0f }, yaw { 0 }, pitch { 0 };
        int lit = 0; juce::Point<float> pointer, from; juce::RangedAudioParameter *held = nullptr, *side = nullptr, *pressed = nullptr; float value = 0, lastY = 0, sense = 1, sideValue = 0, lastX = 0, offU = 0, offV = 0; bool flat = false, moved = false, both = false;      // both: one control that goes with the hand sideways as well as up

        /** The line from the eye through a point of the window. */
        void lineAt (juce::Point<float> at, V3& eye, V3& toward) const { auto v = fig->scene.view; v.yaw += yaw.load(); v.pitch += pitch.load(); const Camera c (v, getWidth(), juce::jmax (1, getHeight() - words)); eye = c.eye; toward = unit (c.forward * c.scale + c.right * (at.x - c.midX) + c.upward * (c.midY - at.y)); }
        const Figure::Handle* handleOf (int part) const { if (part != 0) for (auto& h : handles) if (h.part == part) return &h; return nullptr; }
        int partAt (juce::Point<float> p) const
        {
            const std::lock_guard<std::mutex> g (lock); if (shown == nullptr) return 0; const int x = (int) (p.x * shown->scale * 0.5f), y = (int) (p.y * shown->scale * 0.5f);
            // (a thin part is met a little beside it too)
            for (int r = 0; r < 4; ++r) for (int j = -r; j <= r; ++j) for (int i = -r; i <= r; ++i) if (juce::jmax (std::abs (i), std::abs (j)) == r) { const int a = x + i, b = y + j; if (a >= 0 && b >= 0 && a < shown->w && b < shown->h) if (const int k = shown->part[(size_t) (b * shown->w + a)]; handleOf (k) != nullptr) return k; }
            return 0;
        }
        void light (int part) { if (handleOf (part) == nullptr) part = 0; if (part != lit || part != 0) { lit = part; updateMouseCursor(); repaint(); } }
        void timerCallback() override { const bool s = isShowing() && ! resting().load() && getWidth() > 8 && getHeight() > words + 8; wide = getWidth(); high = juce::jmax (1, getHeight() - words); if (s != seen.load()) { seen = s; notify(); } }
        /** A new picture is taken up here, on the message thread, and so between two paintings and never within one. */
        void handleAsyncUpdate() override { { const std::lock_guard<std::mutex> l (lock); if (next == nullptr) return; shown = std::move (next); next = nullptr; } repaint(); }

    public:
        //==============================================================================
        /** What the processor kept of its last moment, as the figure is told it. */
        struct Ear
        {
            static constexpr int n = 2048; std::array<std::array<float, n>, 4> x {}; juce::dsp::FFT fft { 11 }; std::vector<float> work = std::vector<float> ((size_t) n * 2); std::array<float, 10> edges {}; juce::uint32 last = 0; int still = 0;
            static float db (float v) { return juce::Decibels::gainToDecibels (v, -90.0f); }
            void hear (const Processor::Heard& h, double rate, Live& l)
            {
                const auto at = h.at.load (std::memory_order_acquire); still = at == last ? still + 1 : 0; last = at; const bool quiet = still > 6;     // (nothing has been played for a moment)
                for (size_t c = 0; c < 4; ++c) for (int i = 0; i < n; ++i) x[c][(size_t) i] = quiet ? 0.0f : h.of[c][(size_t) ((at - (juce::uint32) n + (juce::uint32) i) & (juce::uint32) (Processor::Heard::size - 1))].load (std::memory_order_relaxed);
                auto peak = [&] (size_t c) { float m = 0; for (int i = n - 1200; i < n; ++i) m = juce::jmax (m, std::abs (x[c][(size_t) i])); return db (m); };
                l.inL = peak (0); l.inR = peak (1); l.outL = peak (2); l.outR = peak (3); l.in = juce::jmax (l.inL, l.inR); l.out = juce::jmax (l.outL, l.outR);
                double ab = 0, aa = 1e-12, bb = 1e-12; for (int i = 0; i < n; ++i) { const double a = x[2][(size_t) i], b = x[3][(size_t) i]; ab += a * b; aa += a * a; bb += b * b; } l.together = aa + bb < 1e-9 ? 1.0f : (float) (ab / std::sqrt (aa * bb));
                for (int side = 0; side < 2; ++side)
                {
                    for (int i = 0; i < n; ++i) { const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n); work[(size_t) i] = 0.5f * w * (x[(size_t) (side * 2)][(size_t) i] + x[(size_t) (side * 2 + 1)][(size_t) i]); } std::fill (work.begin() + n, work.end(), 0.0f); fft.performFrequencyOnlyForwardTransform (work.data());
                    for (int b = 0; b < 10; ++b) { const double lo = 22.0 * std::pow (2.0, b), hi = lo * 2; const int i0 = juce::jlimit (1, n / 2 - 1, (int) (lo * n / rate)), i1 = juce::jlimit (i0 + 1, n / 2, (int) std::ceil (hi * n / rate)); float e = 0; for (int i = i0; i < i1; ++i) e += work[(size_t) i] * work[(size_t) i]; const float v = clamp01 (1.0f + (db (std::sqrt (e) * 4.0f / (float) n) + 3.0f * (float) b * 0.6f - 6.0f) / 54.0f); (side ? l.bandOut : l.band)[(size_t) b] = v; }
                }
                for (int i = 0; i < n; ++i) { const auto k = (size_t) i; mixOut[k] = 0.5f * (x[2][k] + x[3][k]); mixIn[k] = 0.5f * (x[0][k] + x[1][k]); } l.wave = mixOut.data(); l.waveIn = mixIn.data(); l.waves = n; l.waveL = x[2].data(); l.waveR = x[3].data();
            }
            std::array<float, n> mixOut {}, mixIn {};
        };

    private:
        Look lookNow() const
        {
            Look k; k.light = col::lightTheme; const auto& film = Film::get(); k.back = film.light (col::bg.getARGB() & 0xffffffu); const float y = juce::jmax (1.0e-5f, (k.back.x + k.back.y + k.back.z) / 3); k.ground = k.light ? V3 { 0.60f * k.back.x / y, 0.60f * k.back.y / y, 0.60f * k.back.z / y } * 0.98f : V3 { 0.026f * (0.5f + 0.5f * k.back.x / y), 0.026f * (0.5f + 0.5f * k.back.y / y), 0.026f * (0.5f + 0.5f * k.back.z / y) }; return k;
        }

        void run() override
        {
            Painter painter; painter.stop = &stop; Ear ear; Live live; asks (live, proc);
            std::vector<float> before; Look look; float scale = 0, y0 = 9, p0 = 9; int w = 0, h = 0, version = 0; bool rough = false, first = true; double last = juce::Time::getMillisecondCounterHiRes(); int rested = 0;
            while (! threadShouldExit())
            {
                if (! seen.load()) { wait (-1); last = juce::Time::getMillisecondCounterHiRes(); continue; }
                const double t0 = juce::Time::getMillisecondCounterHiRes(); const float want = juce::jlimit (1.0f, fig->sharpest, pixel.load()); const auto l = lookNow(); const int ww = juce::roundToInt ((float) wide.load() * want), hh = juce::roundToInt ((float) high.load() * want); const float y1 = yaw.load(), p1 = pitch.load();
                live.dt = (float) juce::jlimit (0.001, 0.1, (t0 - last) / 1000.0); live.seconds += live.dt; last = t0; if (auto* k = proc.watch (true)) ear.hear (*k, juce::jmax (8000.0, proc.rateNow()), live); live.turn = proc.gainNowDb(); live.running = ear.still <= 6; if (! live.running) live.turn = 0; proc.tellFigure (live.of); live.pale = l.light; fig->move (live);
                if (ww != w || hh != h || ! (l == look) || y1 != y0 || p1 != p0 || fig->scene.version != version || first)
                {
                    first = false; version = fig->scene.version; w = ww; h = hh; look = l; scale = want; y0 = y1; p0 = p1; auto v = fig->scene.view; v.yaw += y1; v.pitch += p1; allDone = false; painter.begin (fig->scene, v, w, h, look);
                }
                bool changed = before.size() != fig->state.size(); if (! changed) for (size_t i = 0; i < before.size(); ++i) changed = changed || std::abs (before[i] - fig->state[i]) > 0.0015f; if (changed) before = fig->state;
                const bool more = ! painter.finished(); if (more) painter.pass(); if (threadShouldExit()) return; rested = changed ? 0 : rested + 1; const bool settle = rough && rested > 3;
                if (changed || more || settle) { painter.compose (! changed); rough = changed; give (painter, scale); ++frames; }
                if (painter.finished() && ! more) allDone = true;
                const double cost = juce::Time::getMillisecondCounterHiRes() - t0; wait (more ? 2 : juce::jmax (4, juce::roundToInt (juce::jmax (1000.0 / 24.0 - cost, cost * fig->rests))));
            }
        }
        void give (const Painter& p, float scale)
        {
            auto s = std::make_shared<Shown>(); s->image = juce::Image (juce::Image::ARGB, p.w, p.h, false, juce::SoftwareImageType()); s->scale = scale; s->w = p.w / 2; s->h = p.h / 2; s->part.resize ((size_t) (s->w * s->h));
            { juce::Image::BitmapData d (s->image, juce::Image::BitmapData::writeOnly); for (int y = 0; y < p.h; ++y) { const auto* from = &p.out[(size_t) (y * p.w)]; auto* to = d.getLinePointer (y); for (int x = 0; x < p.w; ++x, to += d.pixelStride) reinterpret_cast<juce::PixelARGB*> (to)->setARGB (255, (juce::uint8) (from[x] >> 16), (juce::uint8) (from[x] >> 8), (juce::uint8) from[x]); } }
            for (int y = 0; y < s->h; ++y) for (int x = 0; x < s->w; ++x) s->part[(size_t) (y * s->w + x)] = p.parts[(size_t) (y * 2 * p.w + x * 2)];
            const auto& c = p.camera(); for (auto& q : fig->written) { const V3 d = q.at - c.eye; const float away = dot (d, c.forward); if (away > 0.1f) s->words.push_back ({ (c.midX + c.scale * dot (d, c.right) / away) / scale, (c.midY - c.scale * dot (d, c.upward) / away) / scale, q.bright, q.strong, juce::String::fromUTF8 (q.text.c_str()) }); }
            { const std::lock_guard<std::mutex> l (lock); next = s; } triggerAsyncUpdate();
        }
    };
}

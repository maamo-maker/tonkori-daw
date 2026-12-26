#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include <mutex>
#include "ObjectRenderer.h"
#include "DirectSpeakers.h"
#include "Monitor.h"

namespace te = tracktion;

/*  Tonkori Immersive in the audio graph (phase 3, Build 53; docs/DESIGN-IMMERSIVE.md, "where the renderer sits").

    - Tonkori Immersive Object: the last plug-in of an object's track, after its fader. It takes the track's first
      channel (an object is mono) and puts out the output layout's channels: its gains, from the scene's metadata and its
      own X, Y, Z and Size parameters, which are automation lanes like any other.
    - Tonkori Immersive Bed: the last plug-in of a bed's track. Its channels in the bed's layout go to the output
      layout's channels by BS.2127's direct-speakers path (channel to channel when the layouts are the same).
    - The speaker bus: a track that every object and bed outputs to (the engine's summing is the matrix product, a
      column at a time), and which outputs to the speaker set's device channels.
    - Tonkori Immersive Monitor: on the speaker bus, the speaker set's calibration: per-speaker trim, delay, mute, solo.

    Offline equals real time. An object's gains are computed on a grid of 64 samples of session time, from its position
    at those times, and interpolated linearly between them, whatever the block size: a bounce (512-sample blocks) and
    playback at the device's buffer (64) give the same samples. (Build 53's soak, lane-soak-ci: 64 rather than 32 halves
    the renders of a moving object; an object that has not moved since the last grid point keeps its gains, unrendered.) The position at a grid time comes from a copy of its
    automation that the audio thread can read (made on the message thread when the lanes change); without automation,
    or while a lane is being written, from the parameters' values.

    The audio thread never allocates or waits: renderers, states, buffers and copies are made on the message thread,
    and handed over under a try-lock. */

namespace tonkori::immersive::engine
{
    constexpr int gridSamples = 64;

    /** One configured renderer per output layout, shared by every object rendering to it. Message thread. */
    inline std::shared_ptr<const render::ObjectRenderer> rendererFor (const Layout& layout)
    {
        static std::mutex lock;
        static std::map<juce::String, std::weak_ptr<const render::ObjectRenderer>> cache;
        const auto key = layout.toState().toXmlString (juce::XmlElement::TextFormat().singleLine());
        const std::lock_guard<std::mutex> l (lock);
        if (auto r = cache[key].lock()) return r;
        auto r = std::make_shared<const render::ObjectRenderer> (layout);
        cache[key] = r;
        return r;
    }

    /** A parameter's automation as the audio thread reads it: breakpoints in seconds, linear between them. Curved
        segments are sampled every 5 ms. */
    struct CurveCopy
    {
        std::vector<double> t;
        std::vector<float> v;

        bool empty() const { return t.empty(); }

        float valueAt (double s) const
        {
            if (t.empty()) return 0.0f;
            if (s <= t.front()) return v.front();
            if (s >= t.back()) return v.back();
            const auto it = std::upper_bound (t.begin(), t.end(), s);
            const size_t i = (size_t) (it - t.begin());
            const double a = t[i - 1], b = t[i];
            if (b <= a) return v[i];
            return (float) (v[i - 1] + (v[i] - v[i - 1]) * ((s - a) / (b - a)));
        }

        static CurveCopy of (te::AutomatableParameter& p)
        {
            CurveCopy c;
            auto& curve = p.getCurve();
            const int n = curve.getNumPoints();
            for (int i = 0; i < n; ++i)
            {
                const double ti = curve.getPointTime (i).inSeconds();
                c.t.push_back (ti);
                c.v.push_back (curve.getPointValue (i));
                if (i + 1 < n && curve.getPointCurve (i) != 0.0f)
                {
                    const double tn = curve.getPointTime (i + 1).inSeconds();
                    for (double s = ti + 0.005; s < tn - 1e-9; s += 0.005)
                    {
                        c.t.push_back (s);
                        c.v.push_back (curve.getValueAt (te::TimePosition::fromSeconds (s), 0.0f));
                    }
                }
            }
            return c;
        }
    };

    //==============================================================================
    class ObjectPlugin : public te::Plugin, private juce::AsyncUpdater, private juce::Timer
    {
    public:
        ObjectPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            auto* um = getUndoManager();
            xValue.referTo (state, "x", um, 0.0f);
            yValue.referTo (state, "y", um, 1.0f);
            zValue.referTo (state, "z", um, 0.0f);
            sizeValue.referTo (state, "size", um, 0.0f);
            xParam = addParam ("x", "X", { -1.0f, 1.0f });
            yParam = addParam ("y", "Y", { -1.0f, 1.0f });
            zParam = addParam ("z", "Z", { -1.0f, 1.0f });
            sizeParam = addParam ("size", "Size", { 0.0f, 1.0f });
            xParam->attachToCurrentValue (xValue);
            yParam->attachToCurrentValue (yValue);
            zParam->attachToCurrentValue (zValue);
            sizeParam->attachToCurrentValue (sizeValue);
            for (auto& p : { xParam, yParam, zParam, sizeParam }) p->valueToStringFunction = [] (float v) { return juce::String (v, 3); };

            // The lanes play from this plug-in's own copies, so the engine's following them is for the interface only:
            // their values go to the message thread at its rate, not as two posts from the audio thread every block
            // (engine patch 0025; run 119: 64 objects, 3 or 4 lanes each).
            for (auto& p : { xParam, yParam, zParam, sizeParam }) p->setQuietWhileFollowingCurve (true);
            startTimerHz (30);
        }

        ~ObjectPlugin() override
        {
            stopTimer();
            cancelPendingUpdate();
            notifyListenersOfDeletion();
            for (auto& p : { xParam, yParam, zParam, sizeParam }) p->detachFromCurrentValue();
        }

        static const char* getPluginName()               { return "Tonkori Immersive Object"; }
        static inline const char* xmlTypeName = "tkImmersiveObject";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Object"; }
        juce::String getSelectableDescription() override  { return getName(); }
        bool canBeAddedToClip() override                  { return false; }
        bool needsConstantBufferSize() override           { return false; }
        BusLayout getBusses() const override
        {
            BusLayout b;
            b.inputs.push_back (te::ChannelConfiguration::mono());
            b.outputs.push_back (te::ChannelConfiguration::discreteChannels (std::max (1, outputChannels())));
            return b;
        }
        int getNumOutputChannelsGivenInputs (int) override { return std::max (1, outputChannels()); }

        /** The self-test's reference: phase 3's evaluation (a division and two checks per sample, every grid point
            rendered), to compare the faster one with. */
        static inline std::atomic<bool> referenceEvaluation { false };

        /** Renders so far (the self-test counts them). */
        juce::int64 renders() const { return renderCount; }
        /** How many times the lanes have been copied for the audio thread (message thread; the self-test counts them). */
        juce::int64 curveCopies() const { return curveCopyCount; }

        /** The output layout's channel count: asked while the graph is built, before initialise (message thread). */
        int outputChannels() const { return scene::outputLayout (edit).channels(); }

        te::AutomatableParameter::Ptr xParam, yParam, zParam, sizeParam;     // held: they outlive the deletion notice

        /** Tests (phase 4's orbit): the position (X, Y, Z, Size) the renderer used at each grid point, in session
            samples, written on the audio thread into arrays the message thread made, while `probe` is set. */
        struct Probe
        {
            std::vector<juce::int64> sample;
            std::vector<std::array<float, 4>> pos;
            std::atomic<size_t> count { 0 };
            void reserve (size_t n) { sample.assign (n, 0); pos.assign (n, {}); count.store (0); }
        };
        std::atomic<Probe*> probe { nullptr };

        /** The panner (phase 4) is this plug-in's window; the app sets the factory (src/MainImmersivePanner.inc). */
        static inline std::function<std::unique_ptr<te::Plugin::EditorComponent> (ObjectPlugin&)> editorFactory;
        std::unique_ptr<te::Plugin::EditorComponent> createEditor() override { return editorFactory ? editorFactory (*this) : nullptr; }

        /** Message thread: the scene's metadata for this track (gain, extent, divergence, zones...); X, Y, Z and Size
            come from the parameters. */
        void refreshFromScene()
        {
            if (auto* t = getOwnerTrack())
            {
                auto meta = scene::objectMeta (edit, t->itemID);
                const juce::SpinLock::ScopedLockType sl (lock);
                pendingMeta = meta;
                metaChanged = true;
            }
        }

        /** A graph rebuilt while playing (the output layout changed, say): a new renderer if the layout did. */
        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override
        {
            const auto layout = scene::outputLayout (edit);
            const bool same = [&] { const juce::SpinLock::ScopedLockType sl (lock); return renderer != nullptr && (int) prev.size() == layout.channels() && layoutKey == key (layout); }();
            if (! same) initialise (info);
            else { refreshFromScene(); rebuildCurves(); }
        }

        static juce::String key (const Layout& l) { return l.toState().toXmlString (juce::XmlElement::TextFormat().singleLine()); }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            rate = info.sampleRate;
            auto layout = scene::outputLayout (edit);
            const auto k = key (layout);
            auto r = rendererFor (layout);
            auto st = r->makeState();
            const size_t n = (size_t) r->channels();
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                renderer = r;
                layoutKey = k;
                rstate = std::move (st);
                prev.assign (n, 0.0); next.assign (n, 0.0);
                lastGains.assign (n, 0.0); cacheValid = false;
                gridValid = false;
            }
            refreshFromScene();
            rebuildCurves();
        }

        void deinitialise() override {}

        /** Main line, 16 Dec: the object is panned on the graph's 64-bit block, its gains ramped in 64-bit. */
        bool takesDoubleBuffers() const override { return true; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.bufferNumSamples <= 0) return;
            if (rc.destBufferDouble != nullptr) pan (rc, *rc.destBufferDouble);
            else if (rc.destBuffer != nullptr)  pan (rc, *rc.destBuffer);
        }

        template<typename T>
        void pan (const te::PluginRenderContext& rc, juce::AudioBuffer<T>& buf)
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            if (! sl.isLocked() || renderer == nullptr)
            {
                for (int c = 1; c < buf.getNumChannels(); ++c) buf.clear (c, start, num);
                return;
            }
            if (metaChanged) { meta = pendingMeta; work = meta; metaChanged = false; cacheValid = false; }
            if (curvesChanged) { std::swap (curves, pendingCurves); curvesChanged = false; }
            const int chans = std::min ((int) prev.size(), buf.getNumChannels());
            if (num > (int) mono.size())                    // larger than prepared: silent rather than allocate
            {
                for (int c = 0; c < buf.getNumChannels(); ++c) buf.clear (c, start, num);
                return;
            }
            // the object's signal, the track's first channel, made safe once: what is not finite, or below the smallest
            // normal float (-758 dBFS), is silence (the gains are always finite, so every sample out is too)
            {
                const T* in = buf.getReadPointer (0, start);
                for (int k = 0; k < num; ++k)
                {
                    const double v = (double) in[k];
                    mono[(size_t) k] = std::abs (v) >= (double) std::numeric_limits<float>::min() && std::abs (v) <= (double) std::numeric_limits<float>::max() ? v : 0.0;
                }
            }
            for (int c = chans; c < buf.getNumChannels(); ++c) buf.clear (c, start, num);
            const bool reference = referenceEvaluation.load (std::memory_order_relaxed);
            if (reference) for (int c = 0; c < chans; ++c) buf.clear (c, start, num);

            const auto t0 = (juce::int64) std::llround (rc.editTime.getStart().inSeconds() * rate);
            const bool following = (rc.isPlaying || rc.isRendering) && ! rc.isScrubbing;
            if (! gridValid || ! following || t0 != expectedNext)
            {
                // a start or a jump: the gains at the grid point before t0
                gridAt = (t0 / gridSamples) * gridSamples;
                gainsAt (gridAt, prev.data());
                gainsAt (gridAt + gridSamples, next.data());
                gridValid = true;
            }
            for (int i = 0; i < num;)
            {
                const juce::int64 s = t0 + i;
                while (s >= gridAt + gridSamples)
                {
                    std::swap (prev, next);
                    gridAt += gridSamples;
                    gainsAt (gridAt + gridSamples, next.data());
                }
                const int run = (int) std::min<juce::int64> (num - i, gridAt + gridSamples - s);
                const juce::int64 from = s - gridAt;
                const double* x = mono.data() + i;
                // a moving gain is g0 + step k: o = g0 x + step (k x), with k x made once for every channel
                bool kxReady = false;
                double* kx = rampTimesSignal.data();
                for (int c = 0; c < chans; ++c)
                {
                    const double a = prev[(size_t) c], d = next[(size_t) c] - a;
                    T* o = buf.getWritePointer (c, start + i);
                    if (reference)
                    {
                        // phase 3's loop (the self-test compares the one below with it)
                        if (a == 0.0 && d == 0.0) continue;
                        for (int k = 0; k < run; ++k)
                        {
                            const double g = a + d * ((double) (from + k + 1) / gridSamples);
                            const double v = x[k] * g;
                            o[k] = std::abs (v) < (double) std::numeric_limits<float>::min() || ! std::isfinite (v) ? (T) 0 : (T) v;
                        }
                        continue;
                    }
                    if (a == 0.0 && d == 0.0) { std::fill (o, o + run, (T) 0); continue; }
                    if (d == 0.0)
                    {
                        // a still object (the gain does not move between grid points): one 64-bit multiply a sample
                        for (int k = 0; k < run; ++k) o[k] = (T) (x[k] * a);
                        continue;
                    }
                    // the gain ramps from the step's start to its end, in 64-bit (loops the compiler vectorises)
                    if (! kxReady) { for (int k = 0; k < run; ++k) kx[k] = (double) k * x[k]; kxReady = true; }
                    const double g0 = a + d * ((double) (from + 1) / gridSamples), step = d / gridSamples;
                    for (int k = 0; k < run; ++k) o[k] = (T) (g0 * x[k] + step * kx[k]);
                }
                i += run;
            }
            expectedNext = t0 + num;
        }

        void restorePluginStateFromValueTree (const juce::ValueTree& v) override
        {
            te::copyPropertiesToCachedValues (v, xValue, yValue, zValue, sizeValue);
            for (auto* p : getAutomatableParameters()) p->updateFromAttachedValue();
        }

    protected:
        void valueTreeChanged() override
        {
            te::Plugin::valueTreeChanged();
            if (! positionWriteBack) triggerAsyncUpdate();   // a lane's points moved: copy them again
        }

        /** X, Y, Z or Size changed on this plug-in's state (message thread). Two things write there:

            - The engine, while the lanes play: each parameter's value written back. That is not a lane edit: no copy (run
              119: 64 objects copied their 4 lanes at every write-back, a core busy beside the audio). Lane edits are on the
              AUTOMATIONCURVE children, and still copy.
            - Undo and Redo, which put the stored value back, and the engine leaves the parameter for its owner to update:
              after an Undo of a change made outside the panner (a controller, MIDI learn, a script) the object kept playing
              the undone value while the session held the other. A parameter with a lane plays its lane and is left alone. */
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& i) override
        {
            const std::pair<te::AutomatableParameter*, juce::CachedValue<float>*> pairs[] { { xParam.get(), &xValue }, { yParam.get(), &yValue },
                                                                                          { zParam.get(), &zValue }, { sizeParam.get(), &sizeValue } };
            const bool ours = v == state && std::any_of (std::begin (pairs), std::end (pairs), [&i] (auto& pv) { return i == pv.second->getPropertyID(); });
            {
                const juce::ScopedValueSetter<bool> during (positionWriteBack, ours);
                te::Plugin::valueTreePropertyChanged (v, i);
            }
            if (! ours || refreshingFromState) return;

            for (auto& [p, cv] : pairs)
                if (p != nullptr && i == cv->getPropertyID() && ! p->hasAutomationPoints())
                {
                    cv->forceUpdateOfCachedValue();          // (this may be heard before the value's own listener)
                    const float stored = cv->get();
                    // a value the parameter already has (its own change, written back) or not a number: nothing to do,
                    // and nothing to loop on (NaN is never equal to itself)
                    if (! std::isfinite (stored) || stored == p->getCurrentBaseValue()) continue;
                    const juce::ScopedValueSetter<bool> svs (refreshingFromState, true);
                    p->updateFromAttachedValue();
                }
        }

    private:
        juce::CachedValue<float> xValue, yValue, zValue, sizeValue;
        bool positionWriteBack = false;                  // message thread: valueTreePropertyChanged for X, Y, Z or Size
        juce::SpinLock lock;
        std::shared_ptr<const render::ObjectRenderer> renderer;
        juce::String layoutKey;
        std::unique_ptr<render::ObjectRenderer::State> rstate;
        ObjectMeta meta, pendingMeta;
        bool metaChanged = false;
        struct Curves { CurveCopy x, y, z, size; bool any = false; };
        Curves curves, pendingCurves;
        bool curvesChanged = false;
        bool refreshingFromState = false;                    // valueTreePropertyChanged, while it updates a parameter
        std::vector<double> prev, next;
        std::vector<double> mono = std::vector<double> (8192, 0.0);     // the object's signal, in 64-bit
        std::vector<double> rampTimesSignal = std::vector<double> (8192, 0.0);   // k x[k] for a moving gain's ramp
        double rate = 48000.0;
        juce::int64 gridAt = 0, expectedNext = -1;
        bool gridValid = false;
        // the last render's input and gains: an object that has not moved keeps them
        ObjectMeta work;
        float lastX = 0, lastY = 0, lastZ = 0, lastSize = 0;
        std::vector<double> lastGains;
        bool cacheValid = false;
        juce::int64 renderCount = 0, curveCopyCount = 0;

        void handleAsyncUpdate() override { rebuildCurves(); }
        void timerCallback() override     { for (auto& p : { xParam, yParam, zParam, sizeParam }) p->flushQuietChanges(); }

        void rebuildCurves()
        {
            ++curveCopyCount;
            Curves c;
            auto& arm = edit.getAutomationRecordManager();
            auto copy = [&arm] (te::AutomatableParameter* p) { return p->hasAutomationPoints() && ! arm.isParameterRecording (p) ? CurveCopy::of (*p) : CurveCopy(); };
            c.x = copy (xParam.get()); c.y = copy (yParam.get()); c.z = copy (zParam.get()); c.size = copy (sizeParam.get());
            c.any = ! (c.x.empty() && c.y.empty() && c.z.empty() && c.size.empty());
            const juce::SpinLock::ScopedLockType sl (lock);
            pendingCurves = std::move (c);
            curvesChanged = true;
        }

        /** The gains at a session sample: the position from the lanes (or the parameters), the rest from the scene. */
        void gainsAt (juce::int64 sample, double* out)
        {
            const double s = (double) sample / rate;
            auto pick = [s] (const CurveCopy& c, te::AutomatableParameter* p) { return c.empty() ? p->getCurrentValue() : c.valueAt (s); };
            const float x = pick (curves.x, xParam.get()), y = pick (curves.y, yParam.get()), z = pick (curves.z, zParam.get()), size = pick (curves.size, sizeParam.get());
            if (auto* pr = probe.load (std::memory_order_acquire))
                if (const auto i = pr->count.load (std::memory_order_relaxed); i < pr->sample.size())
                {
                    pr->sample[i] = sample;
                    pr->pos[i] = { x, y, z, size };
                    pr->count.store (i + 1, std::memory_order_release);
                }
            const size_t n = prev.size();
            if (cacheValid && ! referenceEvaluation.load (std::memory_order_relaxed) && x == lastX && y == lastY && z == lastZ && size == lastSize && lastGains.size() == n)
            {
                std::copy (lastGains.begin(), lastGains.end(), out);        // where it was: the same gains, unrendered
                return;
            }
            ObjectMeta& m = work;                                         // the scene's metadata, the position and extent set below
            m.position = meta.position;
            m.width = meta.width; m.height = meta.height; m.depth = meta.depth;
            if (m.position.cartesian) { m.position.x = x; m.position.y = y; m.position.z = z; }
            else
            {
                // a polar object: X, Y, Z are its direction and distance in Cartesian form
                const double dist = std::sqrt ((double) x * x + (double) y * y + (double) z * z);
                m.position.azimuth = juce::radiansToDegrees (std::atan2 (-(double) x, (double) y));
                m.position.elevation = dist > 0 ? juce::radiansToDegrees (std::asin (juce::jlimit (-1.0, 1.0, (double) z / dist))) : 0.0;
                m.position.distance = std::min (1.0, dist);
            }
            if (size > 0)
            {
                if (m.position.cartesian) m.width = m.height = m.depth = size;
                else { m.width = 360.0 * size; m.height = 180.0 * size; }
            }
            renderer->gains (m, *rstate, out);
            ++renderCount;
            if (lastGains.size() == n)
            {
                std::copy (out, out + n, lastGains.begin());
                lastX = x; lastY = y; lastZ = z; lastSize = size;
                cacheValid = true;
            }
        }
    };

    //==============================================================================
    class BedPlugin : public te::Plugin
    {
    public:
        BedPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            layoutId.referTo (state, "layout", getUndoManager(), "7.1.4");
        }
        ~BedPlugin() override { notifyListenersOfDeletion(); }

        static const char* getPluginName()               { return "Tonkori Immersive Bed"; }
        static inline const char* xmlTypeName = "tkImmersiveBed";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Bed"; }
        juce::String getSelectableDescription() override  { return getName() + " " + layoutId.get(); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override
        {
            BusLayout b;
            b.inputs.push_back (te::ChannelConfiguration::discreteChannels (std::max (1, bedChannels())));
            b.outputs.push_back (te::ChannelConfiguration::discreteChannels (std::max (1, outputChannels())));
            return b;
        }
        int getNumOutputChannelsGivenInputs (int) override { return std::max (1, outputChannels()); }
        int outputChannels() const { return scene::outputLayout (edit).channels(); }

        juce::CachedValue<juce::String> layoutId;
        int bedChannels() const { return preset (layoutId.get()).channels(); }

        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override { initialise (info); }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            auto out = scene::outputLayout (edit);
            auto m = std::make_shared<render::DirectSpeakersMatrix> (preset (layoutId.get()), out);
            const int rows = m->inputs(), cols = m->outputs();
            const int block = std::max (info.blockSizeSamples, 8192);
            std::vector<std::vector<double>> b ((size_t) cols, std::vector<double> ((size_t) block, 0.0));
            std::vector<std::vector<double>> in ((size_t) rows, std::vector<double> ((size_t) block, 0.0));
            const juce::SpinLock::ScopedLockType sl (lock);
            matrix = m;
            bus = std::move (b);
            inCopy = std::move (in);
            busPtr.clear(); inPtr.clear();
            for (auto& v : bus) busPtr.push_back (v.data());
            for (auto& v : inCopy) inPtr.push_back (v.data());
        }
        void deinitialise() override {}

        /** Main line, 16 Dec: the bed is mapped on the graph's 64-bit block. */
        bool takesDoubleBuffers() const override { return true; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.bufferNumSamples <= 0) return;
            if (rc.destBufferDouble != nullptr) map (rc, *rc.destBufferDouble);
            else if (rc.destBuffer != nullptr)  map (rc, *rc.destBuffer);
        }

        template<typename T>
        void map (const te::PluginRenderContext& rc, juce::AudioBuffer<T>& buf)
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            if (! sl.isLocked() || matrix == nullptr || bus.empty() || num > (int) bus[0].size()) return;
            const int rows = matrix->inputs(), cols = std::min (matrix->outputs(), buf.getNumChannels());
            if (matrix->isIdentity()) return;                // the same layout: channel to channel, untouched
            for (int r = 0; r < rows; ++r)
            {
                double* dst = inPtr[(size_t) r];
                if (r < buf.getNumChannels()) { const T* src = buf.getReadPointer (r, start); for (int i = 0; i < num; ++i) dst[i] = (double) src[i]; }
                else std::fill (dst, dst + num, 0.0);
            }
            for (auto* b : busPtr) std::fill (b, b + num, 0.0);
            matrix->addTo (inPtr.data(), num, busPtr.data());
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                T* o = buf.getWritePointer (c, start);
                if (c >= cols) { std::fill (o, o + num, (T) 0); continue; }
                const double* b = busPtr[(size_t) c];
                for (int i = 0; i < num; ++i) o[i] = std::abs (b[i]) < (double) std::numeric_limits<float>::min() ? (T) 0 : (T) b[i];
            }
        }

        void restorePluginStateFromValueTree (const juce::ValueTree& v) override { te::copyPropertiesToCachedValues (v, layoutId); }

    private:
        juce::SpinLock lock;
        std::shared_ptr<render::DirectSpeakersMatrix> matrix;
        std::vector<std::vector<double>> bus;
        std::vector<std::vector<double>> inCopy;
        std::vector<double*> busPtr;
        std::vector<double*> inPtr;
    };

    //==============================================================================
    /** The session's speaker bus: the track marked as it, or none. */
    inline const juce::Identifier busProp ("tkImmersiveBus");

    inline te::AudioTrack* speakerBus (te::Edit& e)
    {
        for (auto* t : te::getAudioTracks (e)) if ((bool) t->state.getProperty (busProp, false)) return t;
        return nullptr;
    }

    inline void registerTypes (te::Engine& engine)
    {
        static std::set<te::Engine*> done;
        if (! done.insert (&engine).second) return;
        engine.getPluginManager().createBuiltInType<ObjectPlugin>();
        engine.getPluginManager().createBuiltInType<BedPlugin>();
        engine.getPluginManager().createBuiltInType<MonitorPlugin>();
    }

    /** The speaker bus, made if there is none: a track named "Tonkori Immersive" with the Monitor on it. */
    inline te::AudioTrack* ensureSpeakerBus (te::Edit& e, juce::UndoManager* um)
    {
        if (auto* b = speakerBus (e)) return b;
        auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (e).getLast()), nullptr);
        if (t == nullptr) return nullptr;
        t->setName ("Tonkori Immersive");
        t->state.setProperty (busProp, true, um);
        if (auto p = e.getPluginCache().createNewPlugin (MonitorPlugin::xmlTypeName, {}))
            t->pluginList.insertPlugin (p, 0, nullptr);
        return t.get();
    }

    inline void outputToBus (te::AudioTrack& track, te::AudioTrack& bus)
    {
        track.getOutput().setOutputToTrack (&bus);
    }

    /** The plug-in that renders the track, put last on it: an object or a bed. */
    template <typename P>
    inline P* rendererOn (te::AudioTrack& t)
    {
        for (auto* p : t.pluginList) if (auto* x = dynamic_cast<P*> (p)) return x;
        return nullptr;
    }

    /** Makes the track an object: in the scene, the Object plug-in last on it, its output to the speaker bus. */
    inline ObjectPlugin* makeObject (te::Edit& e, te::AudioTrack& t, const ObjectMeta& meta, juce::UndoManager* um)
    {
        scene::addObject (e, t.itemID, meta, um);
        auto* obj = rendererOn<ObjectPlugin> (t);
        if (obj == nullptr)
            if (auto p = e.getPluginCache().createNewPlugin (ObjectPlugin::xmlTypeName, {}))
            {
                t.pluginList.insertPlugin (p, -1, nullptr);
                obj = dynamic_cast<ObjectPlugin*> (p.get());
            }
        if (obj != nullptr)
        {
            obj->xParam->setParameter ((float) meta.position.x, juce::dontSendNotification);
            obj->yParam->setParameter ((float) meta.position.y, juce::dontSendNotification);
            obj->zParam->setParameter ((float) meta.position.z, juce::dontSendNotification);
            obj->refreshFromScene();
        }
        if (auto* bus = ensureSpeakerBus (e, um)) outputToBus (t, *bus);
        return obj;
    }

    /** Makes the track a bed in a preset layout. */
    inline BedPlugin* makeBed (te::Edit& e, te::AudioTrack& t, const juce::String& layoutId, juce::UndoManager* um)
    {
        scene::addBed (e, t.itemID, layoutId, um);
        auto* bed = rendererOn<BedPlugin> (t);
        if (bed == nullptr)
            if (auto p = e.getPluginCache().createNewPlugin (BedPlugin::xmlTypeName, {}))
            {
                t.pluginList.insertPlugin (p, -1, nullptr);
                bed = dynamic_cast<BedPlugin*> (p.get());
            }
        if (bed != nullptr) bed->layoutId = layoutId;
        if (auto* bus = ensureSpeakerBus (e, um)) outputToBus (t, *bus);
        return bed;
    }
}

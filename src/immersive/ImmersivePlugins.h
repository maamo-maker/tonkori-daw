#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include <mutex>
#include "ObjectRenderer.h"
#include "DirectSpeakers.h"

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

    Offline equals real time. An object's gains are computed on a grid of 32 samples of session time, from its position
    at those times, and interpolated linearly between them, whatever the block size: a bounce (512-sample blocks) and
    playback at the device's buffer (64) give the same samples. The position at a grid time comes from a copy of its
    automation that the audio thread can read (made on the message thread when the lanes change); without automation,
    or while a lane is being written, from the parameters' values.

    The audio thread never allocates or waits: renderers, states, buffers and copies are made on the message thread,
    and handed over under a try-lock. */

namespace tonkori::immersive::engine
{
    constexpr int gridSamples = 32;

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
    class ObjectPlugin : public te::Plugin, private juce::AsyncUpdater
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
        }

        ~ObjectPlugin() override
        {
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

        /** The output layout's channel count: asked while the graph is built, before initialise (message thread). */
        int outputChannels() const { return scene::outputLayout (edit).channels(); }

        te::AutomatableParameter::Ptr xParam, yParam, zParam, sizeParam;     // held: they outlive the deletion notice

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

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            rate = info.sampleRate;
            auto layout = scene::outputLayout (edit);
            auto r = rendererFor (layout);
            auto st = r->makeState();
            const size_t n = (size_t) r->channels();
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                renderer = r;
                rstate = std::move (st);
                prev.assign (n, 0.0); next.assign (n, 0.0);
                gridValid = false;
            }
            refreshFromScene();
            rebuildCurves();
        }

        void deinitialise() override {}

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0) return;
            const juce::SpinLock::ScopedTryLockType sl (lock);
            auto& buf = *rc.destBuffer;
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            if (! sl.isLocked() || renderer == nullptr)
            {
                for (int c = 1; c < buf.getNumChannels(); ++c) buf.clear (c, start, num);
                return;
            }
            if (metaChanged) { meta = pendingMeta; metaChanged = false; }
            if (curvesChanged) { std::swap (curves, pendingCurves); curvesChanged = false; }
            const int chans = std::min ((int) prev.size(), buf.getNumChannels());
            // the object's signal: the track's first channel
            float* in = buf.getWritePointer (0, start);
            juce::FloatVectorOperations::copy (mono.data(), in, std::min (num, (int) mono.size()));
            for (int c = 0; c < buf.getNumChannels(); ++c) buf.clear (c, start, num);
            if (num > (int) mono.size()) return;            // larger than prepared: silent rather than allocate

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
                for (int c = 0; c < chans; ++c)
                {
                    const double a = prev[(size_t) c], d = next[(size_t) c] - a;
                    if (a == 0.0 && d == 0.0) continue;
                    float* o = buf.getWritePointer (c, start + i);
                    const float* x = mono.data() + i;
                    for (int k = 0; k < run; ++k)
                    {
                        const double g = a + d * ((double) (from + k + 1) / gridSamples);
                        const double v = (double) x[k] * g;
                        o[k] = std::abs (v) < (double) std::numeric_limits<float>::min() || ! std::isfinite (v) ? 0.0f : (float) v;
                    }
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
            triggerAsyncUpdate();                            // a lane's points moved: copy them again
        }

    private:
        juce::CachedValue<float> xValue, yValue, zValue, sizeValue;
        juce::SpinLock lock;
        std::shared_ptr<const render::ObjectRenderer> renderer;
        std::unique_ptr<render::ObjectRenderer::State> rstate;
        ObjectMeta meta, pendingMeta;
        bool metaChanged = false;
        struct Curves { CurveCopy x, y, z, size; bool any = false; };
        Curves curves, pendingCurves;
        bool curvesChanged = false;
        std::vector<double> prev, next;
        std::vector<float> mono = std::vector<float> (8192, 0.0f);
        double rate = 48000.0;
        juce::int64 gridAt = 0, expectedNext = -1;
        bool gridValid = false;

        void handleAsyncUpdate() override { rebuildCurves(); }

        void rebuildCurves()
        {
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
            ObjectMeta m = meta;
            auto pick = [s] (const CurveCopy& c, te::AutomatableParameter* p) { return c.empty() ? p->getCurrentValue() : c.valueAt (s); };
            const float x = pick (curves.x, xParam.get()), y = pick (curves.y, yParam.get()), z = pick (curves.z, zParam.get()), size = pick (curves.size, sizeParam.get());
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

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            auto out = scene::outputLayout (edit);
            auto m = std::make_shared<render::DirectSpeakersMatrix> (preset (layoutId.get()), out);
            const int rows = m->inputs(), cols = m->outputs();
            const int block = std::max (info.blockSizeSamples, 8192);
            std::vector<std::vector<double>> b ((size_t) cols, std::vector<double> ((size_t) block, 0.0));
            std::vector<std::vector<float>> in ((size_t) rows, std::vector<float> ((size_t) block, 0.0f));
            const juce::SpinLock::ScopedLockType sl (lock);
            matrix = m;
            bus = std::move (b);
            inCopy = std::move (in);
            busPtr.clear(); inPtr.clear();
            for (auto& v : bus) busPtr.push_back (v.data());
            for (auto& v : inCopy) inPtr.push_back (v.data());
        }
        void deinitialise() override {}

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0) return;
            const juce::SpinLock::ScopedTryLockType sl (lock);
            auto& buf = *rc.destBuffer;
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            if (! sl.isLocked() || matrix == nullptr || bus.empty() || num > (int) bus[0].size()) return;
            const int rows = matrix->inputs(), cols = std::min (matrix->outputs(), buf.getNumChannels());
            if (matrix->isIdentity()) return;                // the same layout: channel to channel, untouched
            for (int r = 0; r < rows; ++r)
            {
                if (r < buf.getNumChannels()) juce::FloatVectorOperations::copy (inPtr[(size_t) r], buf.getReadPointer (r, start), num);
                else juce::FloatVectorOperations::clear (inPtr[(size_t) r], num);
            }
            for (auto* b : busPtr) std::fill (b, b + num, 0.0);
            matrix->addTo (inPtr.data(), num, busPtr.data());
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                float* o = buf.getWritePointer (c, start);
                if (c >= cols) { juce::FloatVectorOperations::clear (o, num); continue; }
                const double* b = busPtr[(size_t) c];
                for (int i = 0; i < num; ++i) o[i] = std::abs (b[i]) < (double) std::numeric_limits<float>::min() ? 0.0f : (float) b[i];
            }
        }

        void restorePluginStateFromValueTree (const juce::ValueTree& v) override { te::copyPropertiesToCachedValues (v, layoutId); }

    private:
        juce::SpinLock lock;
        std::shared_ptr<render::DirectSpeakersMatrix> matrix;
        std::vector<std::vector<double>> bus;
        std::vector<std::vector<float>> inCopy;
        std::vector<double*> busPtr;
        std::vector<float*> inPtr;
    };

    //==============================================================================
    /** The speaker set's calibration on the speaker bus: each speaker's trim, delay (to the sample) and mute from the
        output layout, and a solo. Phase 6 adds bass management and fold-down. */
    class MonitorPlugin : public te::Plugin
    {
    public:
        static constexpr int maxDelaySamples = 192000 / 10;   // 100 ms at 192 kHz

        MonitorPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            soloMask.referTo (state, "solo", nullptr, juce::String());
        }
        ~MonitorPlugin() override { notifyListenersOfDeletion(); }

        static const char* getPluginName()               { return "Tonkori Immersive Monitor"; }
        static inline const char* xmlTypeName = "tkImmersiveMonitor";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Monitor"; }
        juce::String getSelectableDescription() override  { return getName(); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override              { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override { return n; }

        /** Speakers soloed (indices); empty: none, all play. Not saved with the session's undo history. */
        juce::CachedValue<juce::String> soloMask;

        void setSolo (const juce::Array<int>& speakers)
        {
            juce::StringArray s;
            for (auto i : speakers) s.add (juce::String (i));
            soloMask = s.joinIntoString (",");
            refresh();
        }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            rate = info.sampleRate;
            refresh();
        }
        void deinitialise() override {}

        /** Message thread: the output layout's calibration (and the solo) to the audio thread. */
        void refresh()
        {
            const auto layout = scene::outputLayout (edit);
            Settings s;
            juce::StringArray solo;
            solo.addTokens (soloMask.get(), ",", {});
            for (size_t i = 0; i < layout.speakers.size(); ++i)
            {
                const auto& sp = layout.speakers[i];
                const bool soloed = solo.isEmpty() || solo.contains (juce::String ((int) i));
                s.gain.push_back (sp.muted || ! soloed ? 0.0f : juce::Decibels::decibelsToGain (sp.trimDb));
                s.delay.push_back (juce::jlimit (0, maxDelaySamples - 1, (int) std::llround (sp.delayMs * 0.001 * rate)));
            }
            std::vector<std::vector<float>> lines (layout.speakers.size(), std::vector<float> ((size_t) maxDelaySamples, 0.0f));
            const juce::SpinLock::ScopedLockType sl (lock);
            settings = std::move (s);
            if (delayLines.size() != lines.size()) { delayLines = std::move (lines); writePos.assign (delayLines.size(), 0); }
        }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0) return;
            const juce::SpinLock::ScopedTryLockType sl (lock);
            if (! sl.isLocked()) return;
            auto& buf = *rc.destBuffer;
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            const int chans = std::min (buf.getNumChannels(), (int) settings.gain.size());
            for (int c = 0; c < chans; ++c)
            {
                float* d = buf.getWritePointer (c, start);
                const int delay = settings.delay[(size_t) c];
                if (delay > 0 && (size_t) c < delayLines.size())
                {
                    auto& line = delayLines[(size_t) c];
                    int w = writePos[(size_t) c];
                    for (int i = 0; i < num; ++i)
                    {
                        line[(size_t) w] = d[i];
                        int r = w - delay; if (r < 0) r += maxDelaySamples;
                        d[i] = line[(size_t) r];
                        if (++w >= maxDelaySamples) w = 0;
                    }
                    writePos[(size_t) c] = w;
                }
                const float g = settings.gain[(size_t) c];
                if (g != 1.0f) juce::FloatVectorOperations::multiply (d, g, num);
            }
        }

    private:
        struct Settings { std::vector<float> gain; std::vector<int> delay; };
        juce::SpinLock lock;
        Settings settings;
        std::vector<std::vector<float>> delayLines;
        std::vector<int> writePos;
        double rate = 48000.0;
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

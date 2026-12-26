#pragma once

#include <JuceHeader.h>
#include "Scene.h"
#include "FoldDown.h"
#include "BassManagement.h"
#include "../util/NumberText.h"

namespace te = tracktion;

/*  Tonkori Immersive: the monitor section on the speaker bus. docs/DESIGN-IMMERSIVE.md, "the monitor stage".

    Phase 3 (Build 53): each speaker's trim, delay (to the sample) and mute from the output layout, and a solo.
    Phase 6 (Build 54, lane B), in the order the signal meets them:
    - The speaker set monitored: the output layout itself, or a fold-down to a smaller set down the documented tables'
      chain (7.1.4 to 5.1 to 2.0; FoldDown.h), every gain editable and kept with the session. A fold-down plays on the
      room's own speakers: each of the smaller set's speakers on the output layout's speaker with its label, or else the
      nearest one (5.1's surrounds on 7.1.4's side speakers), the others silent.
    - Bass management: an adjustable crossover, 4th-order Linkwitz-Riley, each speaker's low band to the sub, the LFE
      channel's own content at its LFE gain (BassManagement.h).
    - Then each speaker's trim, delay and mute, and the solo, on the speakers that play.

    The monitor's choices (speaker set, bass management, solo) are how the session is listened to, not part of the mix:
    they are kept with the session but not in its undo history. Edits to the fold-down tables are undoable.
    refresh() (message thread) prepares everything; applyToBuffer() never allocates or waits. */

namespace tonkori::immersive::engine
{
    //==============================================================================
    class MonitorPlugin : public te::Plugin
    {
    public:
        static constexpr int maxDelaySamples = 192000 / 10;   // 100 ms at 192 kHz
        static constexpr int chunk = 1024;

        MonitorPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            soloMask.referTo (state, "solo", nullptr, juce::String());
            speakerSet.referTo (state, "speakerSet", nullptr, juce::String());
            bassOn.referTo (state, "bassOn", nullptr, false);
            crossoverHz.referTo (state, "crossoverHz", nullptr, 80.0);
            lfeGainDb.referTo (state, "lfeGainDb", nullptr, 0.0);
            state.addListener (&watcher);
        }
        ~MonitorPlugin() override { state.removeListener (&watcher); notifyListenersOfDeletion(); }

        static const char* getPluginName()               { return "Tonkori Immersive Monitor"; }
        static inline const char* xmlTypeName = "tkImmersiveMonitor";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Monitor"; }
        juce::String getSelectableDescription() override  { return getName(); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override              { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override { return n; }

        /** Speakers soloed (indices); empty: none, all play. */
        juce::CachedValue<juce::String> soloMask;
        /** The speaker set monitored: empty for the output layout itself, or a preset its tables reach ("5.1", "2.0"). */
        juce::CachedValue<juce::String> speakerSet;
        juce::CachedValue<bool> bassOn;
        juce::CachedValue<double> crossoverHz, lfeGainDb;

        void setSolo (const juce::Array<int>& speakers)
        {
            juce::StringArray s;
            for (auto i : speakers) s.add (juce::String (i));
            soloMask = s.joinIntoString (",");
            refresh();
        }

        void setSpeakerSet (const juce::String& id)
        {
            speakerSet = id == scene::outputLayout (edit).id ? juce::String() : id;
            refresh();
        }

        /** Bass management on or off, its crossover (40 to 200 Hz) and the LFE channel's gain (dB). */
        void setBassManagement (bool on, double hz, double lfeDb)
        {
            bassOn = on;
            crossoverHz = juce::jlimit (40.0, 200.0, hz);
            lfeGainDb = juce::jlimit (-20.0, 20.0, lfeDb);
            refresh();
        }

        /** The speaker sets the output layout can be monitored on: itself first. */
        juce::StringArray speakerSets() const { return fold::reachable (tables(), scene::outputLayout (edit).id); }

        /** The fold-down tables (the documented ones, with this session's edits). */
        std::vector<fold::Table> tables() const { return fold::fromState (state); }

        /** One gain of a table, undoable. */
        void setTableGain (const juce::String& from, const juce::String& to, const juce::String& toLabel, const juce::String& fromLabel, double gain)
        {
            fold::setGain (state, from, to, toLabel, fromLabel, gain, &edit.getUndoManager());
        }
        void resetTables() { fold::resetTables (state, &edit.getUndoManager()); }

        /** What is being heard, in a line. */
        juce::String describe() const
        {
            const auto layout = scene::outputLayout (edit);
            juce::String s = speakerSet.get().isEmpty() ? "Monitoring " + layout.name + " on all its speakers"
                                                        : "Monitoring " + speakerSet.get() + ", folded down from " + layout.name;
            if (bassOn.get())
                s << (hasLfe (layout) ? "; bass managed at " + tonkori::numbers::whole (crossoverHz.get()) + " Hz to the sub" + (lfeGainDb.get() != 0.0 ? ", LFE " + juce::String (lfeGainDb.get(), 1) + " dB" : juce::String())
                                      : juce::String ("; bass management needs an LFE speaker, and ") + layout.name + " has none");
            return s;
        }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            rate = info.sampleRate;
            refresh();
        }
        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override { initialise (info); }
        void deinitialise() override {}

        /** Message thread: the output layout's calibration, the fold-down, the bass management and the solo, to the
            audio thread. */
        void refresh()
        {
            const auto layout = scene::outputLayout (edit);
            const int n = layout.channels();
            Settings s;
            juce::StringArray solo;
            solo.addTokens (soloMask.get(), ",", {});
            for (size_t i = 0; i < layout.speakers.size(); ++i)
            {
                const auto& sp = layout.speakers[i];
                const bool soloed = solo.isEmpty() || solo.contains (juce::String ((int) i));
                s.gain.push_back (sp.muted || ! soloed ? 0.0 : juce::Decibels::decibelsToGain ((double) sp.trimDb));
                s.delay.push_back (juce::jlimit (0, maxDelaySamples - 1, (int) std::llround (sp.delayMs * 0.001 * rate)));
            }

            // the fold-down: the chain's product, placed on the room's speakers
            fold::Matrix m;
            if (speakerSet.get().isNotEmpty() && fold::monitorMatrix (tables(), layout, speakerSet.get(), m))
            {
                s.matrix.assign ((size_t) (n * n), 0.0);
                for (int o = 0; o < n; ++o) for (int i = 0; i < n; ++i) s.matrix[(size_t) (o * n + i)] = m[(size_t) o][(size_t) i];
                s.scratch.assign ((size_t) (n * chunk), 0.0);
                s.sum.assign ((size_t) chunk, 0.0);
            }

            // bass management: every speaker's lows to the sub on its side (the centre's half to each of two)
            if (bassOn.get() && hasLfe (layout))
            {
                std::vector<int> lfe;
                for (int i = 0; i < n; ++i) if (layout.speakers[(size_t) i].lfe) lfe.push_back (i);
                std::vector<std::vector<double>> route ((size_t) n);
                for (int i = 0; i < n; ++i)
                {
                    const auto& sp = layout.speakers[(size_t) i];
                    if (sp.lfe) continue;
                    route[(size_t) i].assign (lfe.size(), 0.0);
                    if (lfe.size() == 1) { route[(size_t) i][0] = 1.0; continue; }
                    std::vector<size_t> sameSide;
                    const double az = std::fmod (sp.azimuth + 540.0, 360.0) - 180.0;
                    for (size_t k = 0; k < lfe.size(); ++k)
                    {
                        const double laz = layout.speakers[(size_t) lfe[k]].azimuth;
                        if (std::abs (az) > 1e-6 && std::abs (std::abs (az) - 180.0) > 1e-6 && (az > 0) == (laz > 0)) sameSide.push_back (k);
                    }
                    if (sameSide.empty()) for (size_t k = 0; k < lfe.size(); ++k) route[(size_t) i][k] = 1.0 / (double) lfe.size();
                    else for (auto k : sameSide) route[(size_t) i][k] = 1.0 / (double) sameSide.size();
                }
                s.bass.configure (n, lfe, route, crossoverHz.get(), rate, juce::Decibels::decibelsToGain (lfeGainDb.get()));
            }
            s.channels.assign ((size_t) std::max (1, n), nullptr);
            s.channels64.assign ((size_t) std::max (1, n), nullptr);

            std::vector<std::vector<double>> lines (layout.speakers.size(), std::vector<double> ((size_t) maxDelaySamples, 0.0));
            const juce::SpinLock::ScopedLockType sl (lock);
            std::swap (settings, s);
            if (delayLines.size() != lines.size()) { delayLines = std::move (lines); writePos.assign (delayLines.size(), 0); }
        }

        /** Main line, 16 Dec: the monitor works on the graph's 64-bit block, its fold-down, bass management,
            delays and trims in 64-bit. */
        bool takesDoubleBuffers() const override { return true; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.bufferNumSamples <= 0) return;
            if (rc.destBufferDouble != nullptr) monitor (rc, *rc.destBufferDouble, settings.channels64);
            else if (rc.destBuffer != nullptr)  monitor (rc, *rc.destBuffer, settings.channels);
        }

        template<typename T>
        void monitor (const te::PluginRenderContext& rc, juce::AudioBuffer<T>& buf, std::vector<T*>& channelPtrs)
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);
            if (! sl.isLocked()) return;
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            const int n = (int) settings.gain.size();
            const int chans = std::min (buf.getNumChannels(), n);

            // the fold-down (the matrix is n x n on the layout's channels)
            if (! settings.matrix.empty() && chans == n)
            {
                for (int off = 0; off < num; off += chunk)
                {
                    const int len = std::min (chunk, num - off);
                    for (int c = 0; c < n; ++c)
                    {
                        const T* src = buf.getReadPointer (c, start + off);
                        double* dst = settings.scratch.data() + (size_t) (c * chunk);
                        for (int i = 0; i < len; ++i) dst[i] = (double) src[i];
                    }
                    for (int o = 0; o < n; ++o)
                    {
                        // summed in 64-bit (a fold-down is a mix bus)
                        T* d = buf.getWritePointer (o, start + off);
                        double* sum = settings.sum.data();
                        std::fill (sum, sum + len, 0.0);
                        const double* row = settings.matrix.data() + (size_t) (o * n);
                        for (int c = 0; c < n; ++c)
                            if (row[c] != 0.0)
                            {
                                const double* x = settings.scratch.data() + (size_t) (c * chunk);
                                for (int i = 0; i < len; ++i) sum[i] += row[c] * x[i];
                            }
                        for (int i = 0; i < len; ++i) d[i] = (T) sum[i];
                    }
                }
            }

            // bass management
            if (settings.bass.isActive() && chans == n)
            {
                for (int c = 0; c < n; ++c) channelPtrs[(size_t) c] = buf.getWritePointer (c, start);
                settings.bass.process (channelPtrs.data(), num);
            }

            // each speaker's delay, trim, mute and solo
            for (int c = 0; c < chans; ++c)
            {
                T* d = buf.getWritePointer (c, start);
                const int delay = settings.delay[(size_t) c];
                if (delay > 0 && (size_t) c < delayLines.size())
                {
                    auto& line = delayLines[(size_t) c];
                    int w = writePos[(size_t) c];
                    for (int i = 0; i < num; ++i)
                    {
                        line[(size_t) w] = (double) d[i];
                        int r = w - delay; if (r < 0) r += maxDelaySamples;
                        d[i] = (T) line[(size_t) r];
                        if (++w >= maxDelaySamples) w = 0;
                    }
                    writePos[(size_t) c] = w;
                }
                const double g = settings.gain[(size_t) c];
                if (g != 1.0) for (int i = 0; i < num; ++i) d[i] = (T) ((double) d[i] * g);
            }
        }

    private:
        struct Settings
        {
            std::vector<double> gain;                     // trims, in 64-bit
            std::vector<int> delay;
            std::vector<double> matrix, sum;              // the fold-down (empty: none) and its 64-bit sum
            std::vector<double> scratch;                  // the input's copy, in 64-bit
            bass::BassManager bass;
            std::vector<float*> channels;                 // the block's channels: a 32-bit block,
            std::vector<double*> channels64;              // or the engine's 64-bit one
        };

        static bool hasLfe (const Layout& l) { for (auto& s : l.speakers) if (s.lfe) return true; return false; }

        /** The fold-down tables are children of the Monitor's state: an edit to them (or its Undo) is heard at once. */
        struct Watcher : juce::ValueTree::Listener
        {
            MonitorPlugin& owner;
            explicit Watcher (MonitorPlugin& o) : owner (o) {}
            void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier&) override { if (v != owner.state) owner.refresh(); }
            void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override              { owner.refresh(); }
            void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override       { owner.refresh(); }
        } watcher { *this };

        juce::SpinLock lock;
        Settings settings;
        std::vector<std::vector<double>> delayLines;     // speaker delays, in 64-bit
        std::vector<int> writePos;
        double rate = 48000.0;
    };

}

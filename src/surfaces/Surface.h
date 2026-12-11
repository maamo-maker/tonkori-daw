#pragma once

#include <JuceHeader.h>
#include <array>
#include <map>
#include "Protocol.h"
#include "model/Groups.h"
#include "model/LinkGroups.h"

namespace te = tracktion;

/*  Build 56: one control surface bound to the session.

    - The strips show the Mixer's strips in order (hidden tracks and basic folders left out, routing folders
      and VCAs in: groups::mixerTracks), eight at a time: Bank Left/Right moves eight, Channel Left/Right one.
    - Faders move the tracks' volume (the fader's position is the engine's fader position, so the law is the
      Mixer's); a touch is a touch of the fader (automation in touch, latch and write records it) and one undo step
      (the engine keeps parameter values out of the undo history, so the move puts its starting value back).
      A surface that sends no touch gets one from its first move to 300 ms after its last.
    - V-pots move the pan (a step 1/50 of the way); V-Select puts it back in the centre.
    - Mute, solo and record ready press the track's own buttons, with its link groups, safes and solo mode.
    - Transport buttons go to the app (play, stop, record, rewind, fast forward, loop, return to zero).
    - Feedback, 25 times a second, only what changed: the motors follow the volume (unless the fader is touched),
      the LEDs follow mute, solo, ready and the transport, the V-pot rings the pan, the scribble strips the names,
      the meters the tracks' levels. HUI gets its ping once a second.
    - Messages arrive on the MIDI thread and are queued (lock-free) for the message thread. */

namespace tonkori::surfaces
{
    class Surface : private juce::Timer, private juce::AsyncUpdater
    {
    public:
        struct Host
        {
            std::function<void (const juce::MidiMessage&)> send;                     // to the surface
            std::function<void (Button)> transport;                                   // a transport button pressed
            std::function<bool (Button)> transportLit;                                // whether its LED is on
            std::function<double (te::AudioTrack&)> levelDb;                          // a track's level (default: its meter)
            std::function<void (te::AudioTrack&)> select;                             // Select pressed
        };

        Surface (std::unique_ptr<Protocol> p, Host h) : protocol (std::move (p)), host (std::move (h))
        {
            startTimerHz (25);
        }

        ~Surface() override
        {
            stopTimer();
            cancelPendingUpdate();
            setEdit (nullptr);
        }

        Protocol& getProtocol() { return *protocol; }

        void setEdit (te::Edit* e)
        {
            if (edit == e) return;
            endAllTouches();
            meters.clear();
            edit = e;
            offset = 0;
            forget();
        }

        int bank() const { return offset; }

        /** An Extender shows the strips after the unit before it: its first strip is this many tracks on. */
        void setStripBase (int b) { base = juce::jmax (0, b); forget(); }
        /** Called when this surface banks (the manager keeps a Mackie Control and its Extenders together). */
        std::function<void (int)> onOffsetChanged;
        /** Another surface banked: follow it. */
        void followOffset (int o) { if (o != offset) { endAllTouches(); offset = juce::jmax (0, o); for (auto& c : cache) c = {}; refresh(); } }
        int numTracks() { return edit != nullptr ? groups::mixerTracks (*edit).size() : 0; }

        /** The track on a strip (0-7), or nullptr. */
        te::AudioTrack* trackOnStrip (int strip)
        {
            if (edit == nullptr || strip < 0 || strip >= protocol->strips()) return nullptr;
            const auto list = groups::mixerTracks (*edit);
            const int i = base + offset + strip;
            return i < list.size() ? list[i] : nullptr;
        }

        //==============================================================================
        /** A message from the surface (any thread). */
        void receive (const juce::MidiMessage& m)
        {
            int s1, n1, s2, n2;
            fifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 + n2 == 0) return;
            queue[(size_t) (n1 > 0 ? s1 : s2)] = m;
            fifo.finishedWrite (1);
            triggerAsyncUpdate();
        }

        /** Handles the queued messages now (the message thread; the self-test calls it). */
        void processPending()
        {
            for (;;)
            {
                int s1, n1, s2, n2;
                fifo.prepareToRead (1, s1, n1, s2, n2);
                if (n1 + n2 == 0) break;
                const auto m = queue[(size_t) (n1 > 0 ? s1 : s2)];
                fifo.finishedRead (1);
                protocol->parse (m, [this] (const Input& i) { handle (i); });
            }
        }

        /** Sends whatever feedback changed (force: all of it). The timer does this 25 times a second. */
        void refresh (bool force = false)
        {
            if (force) forget();
            if (! host.send) return;
            const Out out = host.send;
            const int strips = protocol->strips();
            for (int s = 0; s < strips; ++s)
            {
                auto* t = trackOnStrip (s);
                auto& c = cache[(size_t) s];
                const juce::String nm = t != nullptr ? t->getName() : juce::String();
                if (nm != c.name || ! c.sent) { protocol->name (s, nm, out); c.name = nm; }
                const double pos = t != nullptr ? volumeOf (*t) : 0.0;
                if (! touched[(size_t) s] && (std::abs (pos - c.fader) > 0.5 / 1024.0 || ! c.sent)) { protocol->fader (s, pos, out); c.fader = pos; }
                const bool mute = t != nullptr && t->isMuted (false), solo = t != nullptr && solo::isLit (*t), arm = t != nullptr && safe::isArmed (*t);
                if (mute != c.mute || ! c.sent) { protocol->led (Button::mute, s, mute, out); c.mute = mute; }
                if (solo != c.solo || ! c.sent) { protocol->led (Button::solo, s, solo, out); c.solo = solo; }
                if (arm != c.arm || ! c.sent) { protocol->led (Button::arm, s, arm, out); c.arm = arm; }
                const double pan = t != nullptr ? panOf (*t) : 0.0;
                if (std::abs (pan - c.pan) > 0.01 || ! c.sent) { protocol->ring (s, pan, out); c.pan = pan; }
                const double db = t != nullptr ? levelOf (*t) : -200.0;
                const int level = Protocol::meterLevel (db);
                if (level != c.meter || ! c.sent || (ticks % 8 == 0 && level > 0)) { protocol->meter (s, db, out); c.meter = level; }
                c.sent = true;
            }
            if (protocol->hasMaster() && edit != nullptr)
                if (auto mv = edit->getMasterVolumePlugin())
                {
                    const double pos = mv->volParam->getCurrentNormalisedValue();
                    if (! touched[8] && (std::abs (pos - masterSent) > 0.5 / 1024.0 || ! masterKnown)) { protocol->fader (8, pos, out); masterSent = pos; masterKnown = true; }
                }
            for (auto b : { Button::play, Button::stop, Button::record, Button::loop })
            {
                const bool lit = host.transportLit ? host.transportLit (b) : false;
                auto it = transportCache.find (b);
                if (it == transportCache.end() || it->second != lit) { protocol->led (b, -1, lit, out); transportCache[b] = lit; }
            }
        }

        /** Ends every touch now (the self-test; otherwise when the surface lets go). */
        void endAllTouches()
        {
            for (int s = 0; s < 9; ++s) if (touched[(size_t) s] || implicit[(size_t) s] > 0) release (s);
        }

        int touchesBegun() const { return begun; }
        int touchesEnded() const { return ended; }

    private:
        std::unique_ptr<Protocol> protocol;
        Host host;
        te::Edit* edit = nullptr;
        int offset = 0, base = 0, ticks = 0, begun = 0, ended = 0;

        std::array<juce::MidiMessage, 1024> queue;
        juce::AbstractFifo fifo { 1024 };

        struct Cache { bool sent = false, mute = false, solo = false, arm = false; double fader = -1, pan = -2; int meter = -1; juce::String name; };
        std::array<Cache, 8> cache;
        std::map<Button, bool> transportCache;
        double masterSent = -1;
        bool masterKnown = false;

        // touches: by the surface (touch messages) or implied by moves (surfaces that send none)
        std::array<bool, 9> touched {};
        std::array<double, 9> implicit {};          // when the last implied-touch move came (ms), 0 if none
        std::array<float, 9> touchFrom {};
        std::array<te::EditItemID, 9> touchTrack {};

        struct Meter
        {
            te::Selectable::WeakRef plugin;
            te::LevelMeasurer* measurer = nullptr;
            te::LevelMeasurer::Client client;
            ~Meter() { if (plugin.get() != nullptr && measurer != nullptr) measurer->removeClient (client); }
        };
        std::map<te::EditItemID, std::unique_ptr<Meter>> meters;

        void forget()
        {
            for (auto& c : cache) c = {};
            transportCache.clear();
            masterKnown = false;
        }

        void handleAsyncUpdate() override { processPending(); }

        void timerCallback() override
        {
            ++ticks;
            const double now = juce::Time::getMillisecondCounterHiRes();
            for (int s = 0; s < 9; ++s)
                if (! touched[(size_t) s] && implicit[(size_t) s] > 0 && now - implicit[(size_t) s] > 300.0) release (s);
            if (ticks % 25 == 0 && host.send) protocol->keepAlive (host.send);
            refresh();
        }

        //==============================================================================
        static double volumeOf (te::AudioTrack& t)
        {
            auto vp = t.getVolumePlugin();
            return vp != nullptr ? vp->volParam->getCurrentNormalisedValue() : 0.0;
        }
        static double panOf (te::AudioTrack& t)
        {
            auto vp = t.getVolumePlugin();
            return vp != nullptr ? vp->panParam->getCurrentValue() : 0.0;
        }

        double levelOf (te::AudioTrack& t)
        {
            if (host.levelDb) return host.levelDb (t);
            auto* lm = t.getLevelMeterPlugin();
            auto& m = meters[t.itemID];
            if (lm == nullptr) { m = nullptr; return -200.0; }
            if (m == nullptr || m->plugin.get() != lm)
            {
                m = std::make_unique<Meter>();
                m->plugin = lm;
                m->measurer = &lm->measurer;
                m->measurer->addClient (m->client);
            }
            return std::max (m->client.getAndClearAudioLevel (0).dB, m->client.getAndClearAudioLevel (1).dB);
        }

        te::AutomatableParameter* volumeParam (int strip)
        {
            if (strip == 8) return edit != nullptr && edit->getMasterVolumePlugin() != nullptr ? edit->getMasterVolumePlugin()->volParam.get() : nullptr;
            if (auto* t = trackOnStrip (strip)) if (auto vp = t->getVolumePlugin()) return vp->volParam.get();
            return nullptr;
        }

        void touch (int strip)
        {
            auto* p = volumeParam (strip);
            if (p == nullptr) return;
            p->parameterChangeGestureBegin();
            ++begun;
            touchFrom[(size_t) strip] = p->getCurrentNormalisedValue();
            auto* t = strip == 8 ? nullptr : trackOnStrip (strip);
            touchTrack[(size_t) strip] = t != nullptr ? t->itemID : te::EditItemID();
        }

        te::AutomatableParameter* touchedParam (int strip)
        {
            if (strip == 8) return volumeParam (8);
            if (edit != nullptr)
                if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit, touchTrack[(size_t) strip])))
                    if (auto vp = t->getVolumePlugin()) return vp->volParam.get();
            return nullptr;
        }

        void release (int strip)
        {
            const bool was = touched[(size_t) strip] || implicit[(size_t) strip] > 0;
            touched[(size_t) strip] = false;
            implicit[(size_t) strip] = 0;
            if (! was || edit == nullptr) return;
            auto* p = touchedParam (strip);
            if (p == nullptr) return;
            p->parameterChangeGestureEnd();
            ++ended;
            const float to = p->getCurrentNormalisedValue(), from = touchFrom[(size_t) strip];
            if (from != to)
            {
                auto& um = edit->getUndoManager();
                um.beginNewTransaction ("Fader (control surface)");
                um.perform (new VolumeMove (*edit, strip == 8, touchTrack[(size_t) strip], from, to));
            }
            cache[(size_t) juce::jmin (strip, 7)].fader = -1;       // the motor goes where the volume is now
            masterKnown = masterKnown && strip != 8;
        }

        /** A fader's move as one undo step: the volume it started from, found again by the track's ID. */
        struct VolumeMove : public juce::UndoableAction
        {
            VolumeMove (te::Edit& e, bool m, te::EditItemID t, float a, float b) : edit (e), master (m), track (t), from (a), to (b) {}
            bool perform() override { return set (to); }
            bool undo() override    { return set (from); }
            int getSizeInUnits() override { return 16; }
            bool set (float v)
            {
                te::AutomatableParameter* p = nullptr;
                if (master) { if (auto mv = edit.getMasterVolumePlugin()) p = mv->volParam.get(); }
                else if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, track))) { if (auto vp = t->getVolumePlugin()) p = vp->volParam.get(); }
                if (p != nullptr) p->setNormalisedParameter (v, juce::sendNotification);
                return true;
            }
            te::Edit& edit;
            bool master;
            te::EditItemID track;
            float from, to;
        };

        void handle (const Input& i)
        {
            if (edit == nullptr) return;
            switch (i.type)
            {
                case Input::Type::pong: return;
                case Input::Type::fader:
                {
                    const int s = i.strip;
                    if (s < 0 || s > 8) return;
                    // a touched fader moves the track it touched: if that track is gone, the rest of the move goes nowhere
                    auto* p = touched[(size_t) s] || implicit[(size_t) s] > 0 ? touchedParam (s) : volumeParam (s);
                    if (p == nullptr) return;
                    if (! touched[(size_t) s] && implicit[(size_t) s] == 0) touch (s);           // no touch message: one is implied
                    if (! touched[(size_t) s]) implicit[(size_t) s] = juce::Time::getMillisecondCounterHiRes();
                    p->setNormalisedParameter ((float) juce::jlimit (0.0, 1.0, i.value), juce::sendNotification);
                    if (s < 8) cache[(size_t) s].fader = i.value;
                    else masterSent = i.value;
                    return;
                }
                case Input::Type::vpot:
                {
                    auto* t = trackOnStrip (i.strip);
                    if (t == nullptr) return;
                    if (auto vp = t->getVolumePlugin())
                        vp->panParam->setParameter ((float) juce::jlimit (-1.0, 1.0, (double) vp->panParam->getCurrentValue() + i.delta / 50.0), juce::sendNotification);
                    return;
                }
                case Input::Type::button:
                    button (i);
                    return;
            }
        }

        void button (const Input& i)
        {
            if (i.button == Button::faderTouch)
            {
                const int s = i.strip;
                if (s < 0 || s > 8) return;
                if (i.pressed)
                {
                    if (implicit[(size_t) s] > 0) { implicit[(size_t) s] = 0; touched[(size_t) s] = true; return; }   // the touch arrived after a move
                    if (! touched[(size_t) s]) { touched[(size_t) s] = true; touch (s); }
                }
                else release (s);
                return;
            }
            auto* t = isStripButton (i.button) ? trackOnStrip (i.strip) : nullptr;
            if (i.button == Button::solo && t != nullptr)
            {
                edit->getUndoManager().beginNewTransaction ("Solo (control surface)");
                if (i.pressed) links::soloPress (*t); else links::soloRelease (*t);
                return;
            }
            if (! i.pressed) return;
            const int n = numTracks();
            switch (i.button)
            {
                case Button::mute: if (t != nullptr) { edit->getUndoManager().beginNewTransaction ("Mute (control surface)"); links::toggleMute (*t); } break;
                case Button::arm: if (t != nullptr) links::toggleArm (*t); break;
                case Button::select: if (t != nullptr && host.select) host.select (*t); break;
                case Button::vSelect: if (t != nullptr) if (auto vp = t->getVolumePlugin()) vp->panParam->setParameter (0.0f, juce::sendNotification); break;
                case Button::bankLeft:     setOffset (offset - protocol->strips()); break;
                case Button::bankRight:    setOffset (offset + protocol->strips() < n ? offset + protocol->strips() : offset); break;
                case Button::channelLeft:  setOffset (offset - 1); break;
                case Button::channelRight: setOffset (offset + 1 < n ? offset + 1 : offset); break;
                case Button::rewind: case Button::fastForward: case Button::stop: case Button::play: case Button::record:
                case Button::loop: case Button::returnToZero:
                    if (host.transport) host.transport (i.button);
                    break;
                default: break;
            }
        }

        void setOffset (int o)
        {
            o = juce::jmax (0, o);
            if (o == offset) return;
            endAllTouches();
            offset = o;
            for (auto& c : cache) c = {};          // every strip shows its new track
            refresh();
            if (onOffsetChanged) onOffsetChanged (offset);
        }
    };
}

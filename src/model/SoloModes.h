#pragma once

#include <JuceHeader.h>
#include "Routing.h"

namespace te = tracktion;

/*  Build 50, row 7: solo modes (Pro Tools' latch modes, a console's listen modes), set per session.

    Latching: a solo stays on until it is clicked again (as before build 50).
    Exclusive: soloing a track takes every other solo off (Pro Tools' X-OR).
    Momentary: a track is soloed only while its solo button is held down.
    AFL / PFL: solo does not touch the main mix. The track is heard on the Solo Listen bus instead, after its fader
    (AFL) or before it (PFL), through a send that solo adds and takes away. The bus plays to the output chosen for
    it (headphones, a cue output); left on Master, it is heard over the mix as a console's solo-in-place would be.
    Solo safe (build 50) still keeps a track audible under an in-place solo. */

namespace tonkori::solo
{
    enum class Mode { latching = 0, exclusive, momentary, afl, pfl };

    inline const juce::Identifier modeProp ("tkSoloMode"), listenBusProp ("tkListenBus"), listenSendProp ("tkSoloListen");

    inline Mode mode (const te::Edit& e)       { return (Mode) juce::jlimit (0, 4, (int) e.state.getProperty (modeProp, 0)); }
    inline bool listens (Mode m)               { return m == Mode::afl || m == Mode::pfl; }
    inline const char* modeName (Mode m)
    {
        static const char* n[] { "Latching", "Exclusive", "Momentary", "AFL (after the fader, to the Solo Listen bus)", "PFL (before the fader, to the Solo Listen bus)" };
        return n[(int) m];
    }

    inline te::AudioTrack* listenBus (te::Edit& e)
    {
        for (auto* t : te::getAudioTracks (e)) if ((bool) t->state.getProperty (listenBusProp, false)) return t;
        return nullptr;
    }

    inline te::AuxSendPlugin* listenSend (te::AudioTrack& t)
    {
        for (auto* p : t.pluginList)
            if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p); s != nullptr && (bool) s->state.getProperty (listenSendProp, false)) return s;
        return nullptr;
    }

    inline bool isListening (te::AudioTrack& t) { return listenSend (t) != nullptr; }

    /** What a solo button shows: the engine's solo, or (AFL / PFL) the listen send. */
    inline bool isLit (te::AudioTrack& t)      { return listens (mode (t.edit)) ? isListening (t) : t.isSolo (false); }

    /** The Solo Listen bus, made on first use; it plays to the output last chosen for it (Master if none). */
    inline te::AudioTrack* ensureListenBus (te::Edit& e)
    {
        if (auto* b = listenBus (e)) return b;
        auto* b = routing::createBus (e, "Solo Listen");
        if (b == nullptr) return nullptr;
        b->state.setProperty (listenBusProp, true, nullptr);
        return b;
    }

    inline void stopListening (te::AudioTrack& t)
    {
        if (auto* s = listenSend (t)) s->removeFromParent();
    }

    inline void listen (te::AudioTrack& t, bool preFader)
    {
        if (isListening (t) || routing::isBus (t) && (bool) t.state.getProperty (listenBusProp, false)) return;
        auto* bus = ensureListenBus (t.edit);
        if (bus == nullptr) return;
        if (auto* s = routing::addSend (t, routing::busNumberOf (*bus), preFader, 0.0f))
            s->state.setProperty (listenSendProp, true, nullptr);
    }

    /** A render's tracks without the Solo Listen bus: a listen is for the ears in the room, never for a file. */
    inline juce::Array<te::Track*> withoutListenBus (juce::Array<te::Track*> tracks)
    {
        tracks.removeIf ([] (te::Track* t) { return t != nullptr && (bool) t->state.getProperty (listenBusProp, false); });
        return tracks;
    }

    /** Every listen send off, every solo off. */
    inline void clearAll (te::Edit& e)
    {
        for (auto* t : te::getAudioTracks (e)) { stopListening (*t); if (t->isSolo (false)) t->setSolo (false); }
    }

    inline void setMode (te::Edit& e, Mode m)
    {
        if (mode (e) == m) return;
        clearAll (e);                   // a solo made in one mode means something else in another
        e.state.setProperty (modeProp, (int) m, nullptr);
    }

    /** A solo button pressed down (or a solo command, or a controller's solo button). */
    inline void press (te::AudioTrack& t)
    {
        auto& e = t.edit;
        switch (mode (e))
        {
            case Mode::latching:  t.setSolo (! t.isSolo (false)); break;
            case Mode::exclusive:
            {
                const bool on = ! t.isSolo (false);
                for (auto* o : te::getAudioTracks (e)) if (o != &t && o->isSolo (false)) o->setSolo (false);
                t.setSolo (on);
                break;
            }
            case Mode::momentary: t.setSolo (true); break;
            case Mode::afl:       if (isListening (t)) stopListening (t); else listen (t, false); break;
            case Mode::pfl:       if (isListening (t)) stopListening (t); else listen (t, true); break;
        }
    }

    /** A solo button let go: only a momentary solo ends. */
    inline void release (te::AudioTrack& t)
    {
        if (mode (t.edit) == Mode::momentary) t.setSolo (false);
    }
}

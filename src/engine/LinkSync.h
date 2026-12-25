#pragma once

#include <JuceHeader.h>
#include "../net/Gate.h"

namespace te = tracktion;

/*  Build 51, row 8: Ableton Link (Transport > Ableton Link), off by default.

    On, the session joins the Link session on the local network: one shared tempo, beat phase and start and stop
    with every other Link app. The engine's Link binding keeps the beat phase (it nudges playback speed, or jumps
    when more than half a bar out); this class is the session's side of it:
      - a tempo from Link becomes the tempo at the playhead (not an undo step: it is the network's, not an edit);
      - a tempo changed here goes out to the other peers;
      - start and stop from Link start and stop the transport, and the other way round.
    Joining a session that already has peers takes their tempo; joining alone keeps this session's.
    Off, nothing from the network reaches the session.

    Link is Ableton's open-source library (GPL-2.0-or-later), with standalone Asio (Boost Software License 1.0). */

namespace tonkori::linksync
{
    class Sync : private te::AbletonLink::Listener,
                 private juce::ValueTree::Listener,
                 private juce::ChangeListener
    {
    public:
        explicit Sync (te::Edit& e) : edit (e), link (e.getAbletonLink())
        {
            link.addListener (this);
            tempos = edit.state.getChildWithName (te::IDs::TEMPOSEQUENCE);
            tempos.addListener (this);
            edit.getTransport().addChangeListener (this);
            wasPlaying = edit.getTransport().isPlaying();
        }

        ~Sync() override
        {
            edit.getTransport().removeChangeListener (this);
            tempos.removeListener (this);
            if (link.isEnabled()) link.setEnabled (false);
            link.removeListener (this);
        }

        /** Empty, or why it stays off (Unplugged: Link speaks to other Macs on the network). */
        juce::String setEnabled (bool on)
        {
            if (on == link.isEnabled()) return {};
            juce::String refused;
            if (on && ! net::mayUse (net::What::link, refused)) return refused;
            if (on) link.requestTempoChange (tempoHere());      // alone, Link starts at this session's tempo
            link.setEnabled (on);
            link.enableStartStopSync (on);
            return {};
        }

        bool isEnabled() const  { return link.isEnabled(); }
        size_t peers() const    { return link.isEnabled() ? link.getNumPeers() : 0; }

        double tempoHere() const
        {
            return edit.tempoSequence.getTempoAt (edit.getTransport().getPosition()).getBpm();
        }

        /** Called when the peers change (on the message thread). */
        std::function<void()> onPeersChanged;

    private:
        te::Edit& edit;
        te::AbletonLink& link;
        juce::ValueTree tempos;
        bool applying = false, wasPlaying = false;

        // from Link
        void linkRequestedTempoChange (double bpm) override
        {
            if (! link.isEnabled() || bpm <= 0) return;
            auto& t = edit.tempoSequence.getTempoAt (edit.getTransport().getPosition());
            if (std::abs (t.getBpm() - bpm) < 1.0e-9) return;
            const juce::ScopedValueSetter<bool> guard (applying, true);
            t.state.setProperty (te::IDs::bpm, bpm, nullptr);
        }

        void linkRequestedStartStopChange (bool playing) override
        {
            if (! link.isEnabled()) return;
            auto& tc = edit.getTransport();
            const juce::ScopedValueSetter<bool> guard (applying, true);
            if (playing && ! tc.isPlaying()) tc.play (false);
            if (! playing && tc.isPlaying()) tc.stop (false, false);
            wasPlaying = playing;
        }

        void linkConnectionChanged() override
        {
            if (onPeersChanged) onPeersChanged();
        }

        void linkRequestedPositionChange (te::BeatDuration adjustment) override       // [audio thread]
        {
            if (auto epc = edit.getTransport().getCurrentPlaybackContext())
            {
                auto& ts = edit.tempoSequence;
                epc->postPosition (ts.toTime (ts.toBeats (epc->getPosition()) + adjustment));
            }
        }

        // from here
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            if (applying || ! link.isEnabled() || id != te::IDs::bpm || v.getParent() != tempos) return;
            link.requestTempoChange (tempoHere());
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            const bool playing = edit.getTransport().isPlaying();
            if (playing == wasPlaying) return;
            wasPlaying = playing;
            if (! applying && link.isEnabled()) link.requestStartStopChange (playing);
        }
    };
}

#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include <vector>

namespace te = tracktion;

/*  Buses, sends and track outputs (Pro Tools aux tracks / Pyramix buses / Cubase FX channels).

    One kind of track, any routing. Every track can hold audio and MIDI, take the output of any other, and take sends from any
    other. A track that takes sends has an Aux Return on bus number N at the top of its chain; it gets one when the first send
    comes to it. What is called a bus is such a track shown as one: in the mixer's row of buses, with no record button. Show as
    a Track or as a Bus changes only that. The one thing refused is a loop: a track that would hear itself.

    A send is an Aux Send on N placed before the track fader (pre) or after it (post).
    Any track — audio or bus — can output to the master, to a bus track as a subgroup,
    or straight to hardware outputs (e.g. MADI channels). Plug-in delay compensation
    covers every path, including sends into buses. */

namespace tonkori::routing
{
    inline const juce::Identifier busProp ("tkBus");

    inline te::AuxReturnPlugin* returnOf (te::Track& t)
    {
        for (auto* p : t.pluginList)
            if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (p)) return r;
        return nullptr;
    }

    inline const juce::Identifier asTrackProp ("tkAsTrack");         // it takes sends, and is shown as the track it is

    /** Sends can come to it. */
    inline bool receives (te::Track& t)    { return returnOf (t) != nullptr; }
    /** It is shown as a bus. */
    inline bool isBus (te::Track& t)       { return receives (t) && ! (bool) t.state.getProperty (asTrackProp, false); }
    inline int busNumberOf (te::Track& t)  { if (auto* r = returnOf (t)) return r->busNumber.get(); return -1; }

    /** Every track that sends can come to, buses and others. */
    inline juce::Array<te::AudioTrack*> receivers (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (e)) if (receives (*t)) r.add (t);
        return r;
    }

    inline juce::Array<te::AudioTrack*> buses (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (e)) if (isBus (*t)) r.add (t);
        return r;
    }

    /** A bus number that no track takes sends on, and that no send left over from a deleted bus still points to. */
    inline int nextFreeBus (te::Edit& e)
    {
        std::set<int> used;
        for (auto* t : te::getAllTracks (e))
            for (auto* p : t->pluginList)
            {
                if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (p)) used.insert (r->busNumber.get());
                if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p)) used.insert (s->busNumber.get());
            }
        for (int n = 0; n < 1024; ++n) if (used.count (n) == 0) return n;
        return -1;
    }

    //==============================================================================
    /** The track another track records through this device (its own audio or MIDI input device: the owner, 15 Dec,
        "record one track into another"), or nullptr for an interface's or a keyboard's input. */
    inline te::AudioTrack* recordedFrom (te::Edit& e, te::InputDevice& d)
    {
        if (! d.isTrackDevice()) return nullptr;
        for (auto* t : te::getAudioTracks (e))
            if (&t->getWaveInputDevice() == &d || &t->getMidiInputDevice() == &d) return t;
        return nullptr;
    }

    /** The whole session's routing, read once: what comes straight into each track by an output, by a send, as a member
        of a routing folder, on a plug-in's side-chain, or because the track records it. Asking it about every track of a
        large session costs one reading. */
    struct Graph
    {
        /** recordings: whether a track that records another counts as one it goes into (for loops, yes; for what a render needs, no). */
        explicit Graph (te::Edit& e, bool recordings = true)
        {
            const auto all = te::getAllTracks (e);
            std::map<int, std::vector<te::Track*>> takes;                       // who takes the sends to a bus number
            std::map<te::EditItemID, te::Track*> byID;
            for (auto* t : all) { byID[t->itemID] = t; if (receives (*t)) takes[busNumberOf (*t)].push_back (t); }
            auto into = [this] (te::Track* a, te::Track* b) { if (a != nullptr && b != nullptr && a != b) from[b].push_back (a); };
            for (auto* t : all)
            {
                if (auto* at = dynamic_cast<te::AudioTrack*> (t)) into (t, at->getOutput().getDestinationTrack());
                if (auto* ft = dynamic_cast<te::FolderTrack*> (t)) if (auto* o = ft->getOutput()) into (t, o->getDestinationTrack());
                if (auto* parent = t->getParentFolderTrack(); parent != nullptr && parent->isSubmixFolder()) into (t, parent);
                for (auto* p : t->pluginList)
                {
                    if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p))
                        if (const auto i = takes.find (s->busNumber.get()); i != takes.end()) for (auto* b : i->second) into (t, b);
                    if (const auto id = p->getSidechainSourceID(); id.isValid()) if (const auto i = byID.find (id); i != byID.end()) into (i->second, t);
                }
            }
            if (recordings) for (auto* in : e.getAllInputDevices())
                for (const auto& id : in->getTargets())
                    if (auto* source = recordedFrom (e, in->getInputDevice())) if (const auto i = byID.find (id); i != byID.end()) into (source, i->second);
        }

        /** Every track whose sound reaches t by any path, t itself included. */
        std::set<te::Track*> reaching (te::Track& t) const
        {
            std::set<te::Track*> seen { &t };
            std::vector<te::Track*> todo { &t };
            while (! todo.empty())
            {
                auto* x = todo.back(); todo.pop_back();
                if (const auto i = from.find (x); i != from.end()) for (auto* f : i->second) if (seen.insert (f).second) todo.push_back (f);
            }
            return seen;
        }

        std::map<te::Track*, std::vector<te::Track*>> from;
    };

    /** The tracks that any other plays or sends into. */
    inline std::set<te::Track*> fedTracks (te::Edit& e)
    {
        std::set<te::Track*> r;
        std::map<int, std::vector<te::Track*>> takes;
        std::set<int> sent;
        for (auto* t : te::getAudioTracks (e))
        {
            if (auto* d = t->getOutput().getDestinationTrack()) r.insert (d);
            for (auto* p : t->pluginList)
            {
                if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p); s != nullptr && s->isEnabled()) sent.insert (s->busNumber.get());
                else if (auto* x = dynamic_cast<te::AuxReturnPlugin*> (p)) takes[x->busNumber.get()].push_back (t);
            }
        }
        for (auto& [n, tracks] : takes) if (sent.count (n) > 0) r.insert (tracks.begin(), tracks.end());
        return r;
    }

    /** Whether `from`'s sound reaches `to` by any path (a track reaches itself). Routing `to` into `from` - an output,
        a send, a side-chain, a recording - would then make a loop: a track that hears itself. */
    inline bool feeds (te::Track& from, te::Track& to)
    {
        return &from == &to || Graph (from.edit).reaching (to).count (&from) > 0;
    }

    inline te::AudioTrack* busTrack (te::Edit& e, int bus)
    {
        for (auto* b : receivers (e)) if (busNumberOf (*b) == bus) return b;
        return nullptr;
    }

    /** From now on sends can come to this track. Its bus number (as before, when they could already), or -1 when its chain is full. */
    inline int makeReceive (te::AudioTrack& t)
    {
        if (auto* r = returnOf (t)) return r->busNumber.get();
        auto& e = t.edit;
        const int n = nextFreeBus (e);
        if (n < 0 || ! t.pluginList.canInsertPlugin()) return -1;
        auto p = e.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {});
        auto* r = dynamic_cast<te::AuxReturnPlugin*> (p.get());
        if (r == nullptr) return -1;
        r->busNumber = n;
        t.state.setProperty (asTrackProp, true, &e.getUndoManager());
        e.setAuxBusName (n, t.getName());
        t.pluginList.insertPlugin (p, 0, nullptr);
        return returnOf (t) != nullptr ? n : -1;
    }

    /** Where the track's own fader is: the last VolumeAndPan (as the engine's getVolumePlugin). A VCA's gain stage
        (build 50) sits just before it, after the pre-fader sends. */
    inline int mainFaderIndex (te::Track& t)
    {
        int i = 0, at = -1;
        for (auto* p : t.pluginList)
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p)) at = i;
            ++i;
        }
        return at >= 0 ? at : i;
    }

    /** The first VolumeAndPan: the fader, or the VCA gain stage before it. Pre-fader sends go before this. */
    inline int faderIndex (te::Track& t)
    {
        int i = 0;
        for (auto* p : t.pluginList)
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p)) return i;
            ++i;
        }
        return i;
    }

    inline te::AudioTrack* createBus (te::Edit& e, juce::String name = {})
    {
        const int n = nextFreeBus (e);
        if (n < 0) return nullptr;
        if (name.isEmpty()) name = "Bus " + juce::String (n + 1);

        auto* last = te::getAudioTracks (e).getLast();
        auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);
        if (t == nullptr) return nullptr;
        t->setName (name);
        t->state.setProperty (busProp, n, nullptr);
        e.setAuxBusName (n, name);

        if (auto p = e.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
        {
            if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (p.get())) r->busNumber = n;
            t->pluginList.insertPlugin (p, 0, nullptr);
        }
        return t.get();
    }

    struct Send { te::AuxSendPlugin* plugin; bool preFader; };

    inline std::vector<Send> sendsOf (te::Track& t)
    {
        std::vector<Send> r;
        const int fi = faderIndex (t);
        int i = 0;
        for (auto* p : t.pluginList)
        {
            if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p)) r.push_back ({ s, i < fi });
            ++i;
        }
        return r;
    }

    inline te::AuxSendPlugin* findSend (te::Track& t, int bus)
    {
        for (auto& s : sendsOf (t)) if (s.plugin->busNumber.get() == bus) return s.plugin;
        return nullptr;
    }

    /** A send from a track to a bus. Nothing (and no send) when the track's chain already holds as many
        plug-ins as a track can: the engine then refuses the insert without a word. Nothing either when the bus's
        sound already reaches the track (the bus itself, or one it plays into, or one the track records): the send
        would close a loop. */
    inline te::AuxSendPlugin* addSend (te::Track& t, int bus, bool preFader, float gainDb = 0.0f)
    {
        if (auto* existing = findSend (t, bus)) return existing;
        if (! t.pluginList.canInsertPlugin()) return nullptr;
        if (auto* b = busTrack (t.edit, bus); b != nullptr && feeds (*b, t)) return nullptr;
        auto p = t.edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
        auto* s = dynamic_cast<te::AuxSendPlugin*> (p.get());
        if (s == nullptr) return nullptr;
        s->busNumber = bus;
        t.pluginList.insertPlugin (p, preFader ? faderIndex (t) : mainFaderIndex (t) + 1, nullptr);
        if (t.pluginList.indexOf (s) < 0) return nullptr;          // not taken: 'p' goes, and so must the pointer
        s->setGainDb (gainDb);
        return s;
    }

    /** A send to any track, which takes sends from then on. Nothing when it would close a loop, or a chain is full. */
    inline te::AuxSendPlugin* sendTo (te::Track& from, te::AudioTrack& to, bool preFader = false, float gainDb = 0.0f)
    {
        if (feeds (to, from) || ! from.pluginList.canInsertPlugin()) return nullptr;
        const int n = makeReceive (to);
        return n >= 0 ? addSend (from, n, preFader, gainDb) : nullptr;
    }

    /** No sends come to it from now on: its return leaves the chain. */
    inline void stopReceiving (te::Track& t)
    {
        if (te::Plugin::Ptr r = returnOf (t)) r->removeFromParent();
        t.state.removeProperty (asTrackProp, &t.edit.getUndoManager());
    }

    /** A track that was made to take sends, and that none come to any more, has no return left in its chain. (A bus keeps its own.) */
    inline void tidy (te::Edit& e)
    {
        std::set<int> used;
        for (auto* t : te::getAllTracks (e)) for (auto* p : t->pluginList) if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p)) used.insert (s->busNumber.get());
        for (auto* t : receivers (e))
            if (! isBus (*t) && used.count (busNumberOf (*t)) == 0) stopReceiving (*t);
    }

    /** Shown in the row of buses, or as the track it is. (A track shown as a bus takes sends.) */
    inline bool showAsBus (te::AudioTrack& t, bool asBus)
    {
        if (asBus && makeReceive (t) < 0) return false;
        if (asBus) t.state.removeProperty (asTrackProp, &t.edit.getUndoManager());
        else if (receives (t)) t.state.setProperty (asTrackProp, true, &t.edit.getUndoManager());
        return true;
    }

    inline void setPreFader (te::Track& t, te::AuxSendPlugin& s, bool pre)
    {
        te::Plugin::Ptr keep (&s);
        const float g = s.getGainDb();
        const int bus = s.busNumber.get();
        s.removeFromParent();
        if (auto* n = addSend (t, bus, pre, g)) juce::ignoreUnused (n);
        juce::ignoreUnused (keep);
    }

    /** The engine calls a send by a name it keeps for each bus number. This keeps it the name the track has now, while the
        session is open, whoever renames it: the header, the strip, the Inspector, a surface, a script or Undo. */
    class BusNames : private juce::ValueTree::Listener
    {
    public:
        explicit BusNames (te::Edit& e) : edit (e), state (e.state)
        {
            // (names put right on opening are not a change to the session)
            const bool changed = e.hasChangedSinceSaved();
            for (auto* t : receivers (e)) keep (*t);
            if (! changed) e.resetChangedStatus();
            state.addListener (this);
        }
        ~BusNames() override { state.removeListener (this); }

    private:
        te::Edit& edit;
        juce::ValueTree state;

        void keep (te::AudioTrack& t) { if (const int n = busNumberOf (t); n >= 0) edit.setAuxBusName (n, t.getName()); }
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& p) override
        {
            if (p == te::IDs::name && te::TrackList::isTrack (v))
                if (auto* t = te::findAudioTrackForID (edit, te::EditItemID::fromID (v))) keep (*t);
        }
        JUCE_DECLARE_NON_COPYABLE (BusNames)
    };

    //==============================================================================
    /** A track others can play into: any but a folder that is a group, a VCA, and what the app keeps for itself. */
    inline bool canTakeOutputs (te::AudioTrack& t)
    {
        return ! (bool) t.state.getProperty ("tkSketch", false) && ! (bool) t.state.getProperty ("tkGroupTrack", false)
            && ! (bool) t.state.getProperty ("tkVca", false) && ! (bool) t.state.getProperty ("tkListenBus", false);
    }

    /** Output destinations: "Master", every bus, every other track, and every hardware output. */
    struct Destination { juce::String label; te::AudioTrack* track = nullptr; juce::String device; bool master = false; };

    inline std::vector<Destination> destinationsFor (te::AudioTrack& t)
    {
        std::vector<Destination> r;
        r.push_back ({ "Master", nullptr, {}, true });
        const auto loops = Graph (t.edit).reaching (t);          // itself, and those whose sound already reaches it (a loop)
        for (const bool wantBuses : { true, false })
            for (auto* o : te::getAudioTracks (t.edit))
                if (isBus (*o) == wantBuses && (wantBuses || canTakeOutputs (*o)) && loops.count (o) == 0)
                    r.push_back ({ o->getName(), o, {}, false });

        auto& dm = t.edit.engine.getDeviceManager();
        for (int i = 0; i < dm.getNumWaveOutDevices(); ++i)
            if (auto* d = dm.getWaveOutDevice (i); d != nullptr && d->isEnabled())
                r.push_back ({ "Out: " + d->getName(), nullptr, d->getDeviceID(), false });
        return r;
    }

    /** The tracks, buses and groups that play to the master. Everything else is heard through one of these, so rendered one by
        one, each with what goes into it (engine/Power.h, WithFeeders), they add up to the mix. */
    inline juce::Array<te::AudioTrack*> playingToTheMaster (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (e))
            if ((canTakeOutputs (*t) || (bool) t->state.getProperty ("tkGroupTrack", false)) && ! (bool) t->state.getProperty ("tkBasicFolder", false)
                && t->getOutput().getDestinationTrack() == nullptr && t->getOutput().usesDefaultAudioOut())
                r.add (t);
        return r;
    }

    inline juce::String currentDestination (te::AudioTrack& t)
    {
        auto& o = t.getOutput();
        if (auto* d = o.getDestinationTrack()) return d->getName();
        if (o.usesDefaultAudioOut()) return "Master";
        return "Out: " + o.getOutputName();
    }

    inline void setDestination (te::AudioTrack& t, const Destination& d)
    {
        auto& o = t.getOutput();
        if (d.master)            o.setOutputToDefaultDevice (false);
        else if (d.track)        o.setOutputToTrack (d.track);
        else                     o.setOutputToDeviceID (d.device);
    }
}

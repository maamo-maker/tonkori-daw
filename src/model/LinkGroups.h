#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include "TrackSafe.h"
#include "SoloModes.h"
#include "ClipGroups.h"

namespace te = tracktion;

/*  Build 50, row 14: mix groups, edit groups and VCA faders (Pro Tools' groups and VCA Masters).

    A link group is a named set of tracks saved with the session (TKLINKGROUPS in the edit). As a mix group it
    links the members' volume (relative: a fader moved by 3 dB moves the others by 3 dB), mute, solo and record
    arm; each of the four can be off. As an edit group it links selection: selecting a member selects the other
    members, and selecting a clip selects the clips lined up with it on the other members, so Delete, Cut,
    nudges, fades and drags act on all of them. A group can be both. Track > Suspend All Groups turns every group
    off for a moment without forgetting them.

    A VCA is a track of its own (tkVca) whose fader is a level for its members. It carries no audio. Each member
    gets a hidden gain stage (a VolumeAndPanPlugin marked tkVcaGain with the VCA's id, linear pan law, so 0 dB at
    centre) just before its own fader: the member's fader does not move, and the gain stage takes the VCA fader's
    position and automation, so it plays in renders and lowers each member by exactly what the VCA reads.
    Pre-fader sends sit before it (a VCA does not change them); post-fader sends follow it. */

namespace tonkori::links
{
    inline const juce::Identifier listType ("TKLINKGROUPS"), groupType ("LINKGROUP"),
        idProp ("id"), nameProp ("name"), membersProp ("members"), activeProp ("active"),
        gainProp ("gain"), muteProp ("mute"), soloProp ("solo"), armProp ("arm"), editProp ("edit"),
        suspendProp ("tkGroupsSuspended"), vcaProp ("tkVca"), vcaGainProp ("tkVcaGain");

    enum class Attr { gain, mute, solo, arm, edit };

    inline const juce::Identifier& propOf (Attr a)
    {
        switch (a)
        {
            case Attr::gain: return gainProp;
            case Attr::mute: return muteProp;
            case Attr::solo: return soloProp;
            case Attr::arm:  return armProp;
            case Attr::edit: return editProp;
        }
        return gainProp;
    }

    inline juce::ValueTree list (te::Edit& e, bool create)
    {
        auto v = e.state.getChildWithName (listType);
        if (! v.isValid() && create) { v = juce::ValueTree (listType); e.state.appendChild (v, nullptr); }
        return v;
    }

    inline juce::Array<juce::ValueTree> groups (te::Edit& e)
    {
        juce::Array<juce::ValueTree> r;
        for (auto g : list (e, false)) if (g.hasType (groupType)) r.add (g);
        return r;
    }

    inline bool suspended (const te::Edit& e)                      { return (bool) e.state.getProperty (suspendProp, false); }
    inline void setSuspended (te::Edit& e, bool s)                 { if (s) e.state.setProperty (suspendProp, true, nullptr); else e.state.removeProperty (suspendProp, nullptr); }
    inline bool links (const juce::ValueTree& g, Attr a)           { return (bool) g.getProperty (activeProp, true) && (bool) g.getProperty (propOf (a), false); }
    inline juce::StringArray memberIds (const juce::ValueTree& g)  { return juce::StringArray::fromTokens (g[membersProp].toString(), " ", {}); }

    inline juce::Array<te::AudioTrack*> members (te::Edit& e, const juce::ValueTree& g)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto& id : memberIds (g))
            if (auto* t = dynamic_cast<te::AudioTrack*> (e.trackCache.findItem (te::EditItemID::fromVar (id)))) r.addIfNotAlreadyThere (t);
        return r;
    }

    inline juce::ValueTree groupById (te::Edit& e, const juce::String& id)
    {
        for (auto g : groups (e)) if (g[idProp].toString() == id) return g;
        return {};
    }

    /** The groups the track belongs to. */
    inline juce::Array<juce::ValueTree> groupsOf (const te::Track& t)
    {
        juce::Array<juce::ValueTree> r;
        const auto id = t.itemID.toString();
        for (auto g : groups (t.edit)) if (memberIds (g).contains (id)) r.add (g);
        return r;
    }

    /** The track and every track an active, unsuspended group links to it for `a`, in session order. */
    inline juce::Array<te::AudioTrack*> linked (te::AudioTrack& t, Attr a)
    {
        juce::Array<te::AudioTrack*> r { &t };
        if (suspended (t.edit)) return r;
        for (auto g : groupsOf (t))
            if (links (g, a))
                for (auto* m : members (t.edit, g)) r.addIfNotAlreadyThere (m);
        auto order = te::getAudioTracks (t.edit);
        std::sort (r.begin(), r.end(), [&] (te::AudioTrack* x, te::AudioTrack* y) { return order.indexOf (x) < order.indexOf (y); });
        return r;
    }

    struct NewGroup
    {
        juce::String name;
        bool gain = true, mute = true, solo = true, arm = true, edit = true;
    };

    /** A new group of these tracks, as one undo step's change (pass the edit's undo manager). */
    inline juce::ValueTree create (te::Edit& e, const juce::Array<te::AudioTrack*>& tracks, const NewGroup& spec, juce::UndoManager* um)
    {
        juce::StringArray ids;
        for (auto* t : tracks) ids.addIfNotAlreadyThere (t->itemID.toString());
        juce::ValueTree g (groupType);
        g.setProperty (idProp, juce::Uuid().toString(), nullptr);
        g.setProperty (nameProp, spec.name.isNotEmpty() ? spec.name : "Group " + juce::String (groups (e).size() + 1), nullptr);
        g.setProperty (membersProp, ids.joinIntoString (" "), nullptr);
        g.setProperty (activeProp, true, nullptr);
        g.setProperty (gainProp, spec.gain, nullptr);
        g.setProperty (muteProp, spec.mute, nullptr);
        g.setProperty (soloProp, spec.solo, nullptr);
        g.setProperty (armProp, spec.arm, nullptr);
        g.setProperty (editProp, spec.edit, nullptr);
        list (e, true).appendChild (g, um);
        return g;
    }

    inline void remove (te::Edit& e, juce::ValueTree g, juce::UndoManager* um)
    {
        if (auto l = list (e, false); l.isValid() && g.getParent() == l) l.removeChild (g, um);
    }

    inline void setMembers (juce::ValueTree g, const juce::Array<te::AudioTrack*>& tracks, juce::UndoManager* um)
    {
        juce::StringArray ids;
        for (auto* t : tracks) ids.addIfNotAlreadyThere (t->itemID.toString());
        g.setProperty (membersProp, ids.joinIntoString (" "), um);
    }

    //==============================================================================
    // Mute, solo and record arm as a person presses them: on the track and the tracks its mix groups link

    /** Mute on or off (as the track's own button would turn it), for it and its linked tracks; a mute-safe track
        stays unmuted. True if any changed. */
    inline bool toggleMute (te::Track& t)
    {
        auto* at = dynamic_cast<te::AudioTrack*> (&t);
        if (at == nullptr) return safe::toggleMute (t);
        const bool on = ! t.isMuted (false);
        bool changed = false;
        for (auto* m : linked (*at, Attr::mute))
            if (m->isMuted (false) != on && ! (on && safe::muteSafe (*m))) { m->setMute (on); changed = true; }
        return changed;
    }

    /** A solo button pressed, for the track and its linked tracks, in the session's solo mode. */
    inline void soloPress (te::AudioTrack& t)
    {
        auto set = linked (t, Attr::solo);
        if (set.size() == 1) { solo::press (t); return; }
        const auto m = solo::mode (t.edit);
        const bool on = ! solo::isLit (t);
        if (m == solo::Mode::exclusive)
        {
            for (auto* o : te::getAudioTracks (t.edit)) if (! set.contains (o) && o->isSolo (false)) o->setSolo (false);
            for (auto* x : set) x->setSolo (on);
            return;
        }
        if (m == solo::Mode::momentary) { for (auto* x : set) x->setSolo (true); return; }
        for (auto* x : set) if (solo::isLit (*x) != on) solo::press (*x);
    }

    /** A solo button let go: a momentary solo ends on the track and its linked tracks. */
    inline void soloRelease (te::AudioTrack& t)
    {
        if (solo::mode (t.edit) != solo::Mode::momentary) return;
        for (auto* x : linked (t, Attr::solo)) if (x->isSolo (false)) x->setSolo (false);
    }

    inline juce::Array<te::InputDeviceInstance*> inputsOf (te::AudioTrack& t)
    {
        return t.edit.getEditInputDevices().getDevicesForTargetTrack (t);
    }

    /** Arms or disarms one track as its arm button does: a track with no input gets the first free audio input. */
    inline juce::String setArm (te::AudioTrack& t, bool arm)
    {
        if (safe::isArmed (t) == arm) return {};
        if (const auto why = safe::whyNotArm (t, arm); why.isNotEmpty()) return why;
        auto ins = inputsOf (t);
        if (arm && ins.isEmpty())
            for (auto* in : t.edit.getAllInputDevices())
                if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice && in->getTargets().isEmpty())
                {
                    [[maybe_unused]] auto r = in->setTarget (t.itemID, true, &t.edit.getUndoManager(), 0);
                    ins = inputsOf (t);
                    break;
                }
        for (auto* in : ins) in->setRecordingEnabled (t.itemID, arm);
        return {};
    }

    /** The arm button pressed: the track and its linked tracks go to the opposite of the track's state. Returns
        the first reason a track could not change (record safe, arm locked), for the status bar. */
    inline juce::String toggleArm (te::AudioTrack& t)
    {
        const bool arm = ! safe::isArmed (t);
        if (const auto why = safe::whyNotArm (t, arm); why.isNotEmpty()) return why;
        juce::String first;
        for (auto* m : linked (t, Attr::arm))
            if (const auto why = setArm (*m, arm); why.isNotEmpty() && first.isEmpty()) first = why;
        return first;
    }

    //==============================================================================
    // Edit groups: selection

    /** What else to select so that edit groups act together: the other members of a selected track's edit groups,
        and, for a selected clip, the clips on the other members that line up with it (more than half of the
        shorter of the two overlaps). */
    inline juce::Array<te::Selectable*> expandSelection (te::Edit& e, const te::SelectableList& sel)
    {
        // clip groups (build 51) always act as one, whatever Suspend All Groups says (it is for mix and edit groups)
        juce::Array<te::Selectable*> add = clipgroups::expand (e, sel);
        if (suspended (e)) return add;
        std::set<te::Selectable*> have;
        for (auto* s : sel) have.insert (s);
        for (auto* s : add) have.insert (s);
        auto editLinked = [&] (te::AudioTrack& t)
        {
            auto r = linked (t, Attr::edit);
            r.removeFirstMatchingValue (&t);
            return r;
        };
        for (auto* s : sel)
        {
            if (auto* t = dynamic_cast<te::AudioTrack*> (s))
            {
                for (auto* m : editLinked (*t)) if (have.insert (m).second) add.add (m);
            }
            else if (auto* c = dynamic_cast<te::Clip*> (s))
            {
                auto* ct = dynamic_cast<te::AudioTrack*> (c->getTrack());
                if (ct == nullptr) continue;
                const auto r = c->getEditTimeRange();
                for (auto* m : editLinked (*ct))
                    for (auto* o : m->getClips())
                    {
                        const auto orr = o->getEditTimeRange();
                        const auto overlap = r.getIntersectionWith (orr).getLength().inSeconds();
                        const auto shorter = std::min (r.getLength().inSeconds(), orr.getLength().inSeconds());
                        if (shorter > 0 && overlap > 0.5 * shorter && have.insert (o).second) add.add (o);
                    }
            }
        }
        return add;
    }

    //==============================================================================
    // VCA faders

    inline bool isVca (const te::Track& t)                    { return (bool) t.state.getProperty (vcaProp, false); }
    inline bool isVcaGain (const te::Plugin* p)               { return p != nullptr && p->state.hasProperty (vcaGainProp); }
    inline juce::String vcaIdOf (const te::Plugin& p)         { return p.state[vcaGainProp].toString(); }

    /** The member's gain stages, one per VCA it belongs to. */
    inline juce::Array<te::VolumeAndPanPlugin*> gainStages (te::Track& t)
    {
        juce::Array<te::VolumeAndPanPlugin*> r;
        for (auto* p : t.pluginList)
            if (auto* v = dynamic_cast<te::VolumeAndPanPlugin*> (p); v != nullptr && isVcaGain (v)) r.add (v);
        return r;
    }

    inline te::VolumeAndPanPlugin* gainFor (te::Track& member, const te::Track& vca)
    {
        for (auto* g : gainStages (member)) if (vcaIdOf (*g) == vca.itemID.toString()) return g;
        return nullptr;
    }

    inline te::AudioTrack* vcaOf (te::Edit& e, const te::Plugin& gain)
    {
        auto* t = dynamic_cast<te::AudioTrack*> (e.trackCache.findItem (te::EditItemID::fromVar (gain.state[vcaGainProp])));
        return t != nullptr && isVca (*t) ? t : nullptr;
    }

    inline juce::Array<te::AudioTrack*> vcaMembers (te::AudioTrack& vca)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (vca.edit)) if (gainFor (*t, vca) != nullptr) r.add (t);
        return r;
    }

    inline juce::Array<te::AudioTrack*> vcasOf (te::AudioTrack& t)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* g : gainStages (t)) if (auto* v = vcaOf (t.edit, *g)) r.addIfNotAlreadyThere (v);
        return r;
    }

    /** Points of a curve, to compare and copy. */
    inline std::vector<std::tuple<double, float, float>> pointsOf (te::AutomationCurve& c)
    {
        std::vector<std::tuple<double, float, float>> r;
        for (int i = 0; i < c.getNumPoints(); ++i) r.emplace_back (c.getPointTime (i).inSeconds(), c.getPointValue (i), c.getPointCurve (i));
        return r;
    }

    /** One gain stage takes its VCA's fader position and automation (or unity, if its VCA is gone). Writes no undo
        steps: the stage is derived from the VCA, and follows it through undo too. */
    inline void mirror (te::VolumeAndPanPlugin& gain, te::AudioTrack* vca)
    {
        const float unity = te::decibelsToVolumeFaderPosition (0.0f);
        auto* master = vca != nullptr ? vca->getVolumePlugin() : nullptr;
        const float pos = master != nullptr ? master->volParam->getCurrentBaseValue() : unity;
        auto& dst = gain.volParam->getCurve();
        const auto want = master != nullptr ? pointsOf (master->volParam->getCurve()) : std::vector<std::tuple<double, float, float>> {};
        if (pointsOf (dst) != want)
        {
            dst.clear (nullptr);
            for (auto& [t, v, c] : want) dst.addPoint (te::TimePosition::fromSeconds (t), v, c, nullptr);
        }
        if ((float) gain.state.getProperty (te::IDs::volume, unity) != pos || gain.getSliderPos() != pos)
        {
            gain.state.setProperty (te::IDs::volume, pos, nullptr);
            gain.volParam->updateFromAttachedValue();
        }
        if (gain.getPan() != 0.0f) gain.state.setProperty (te::IDs::pan, 0.0f, nullptr);
    }

    inline void sync (te::AudioTrack& vca)
    {
        for (auto* t : te::getAudioTracks (vca.edit))
            if (auto* g = gainFor (*t, vca)) mirror (*g, &vca);
    }

    /** Puts the track under the VCA: a gain stage goes in just before its fader, and takes the VCA's level. */
    inline te::VolumeAndPanPlugin* assign (te::AudioTrack& member, te::AudioTrack& vca, juce::UndoManager* um)
    {
        if (&member == &vca || isVca (member)) return nullptr;
        if (auto* g = gainFor (member, vca)) return g;
        auto* fader = member.getVolumePlugin();
        if (fader == nullptr) return nullptr;
        juce::ValueTree v (te::IDs::PLUGIN);
        v.setProperty (te::IDs::type, te::VolumeAndPanPlugin::xmlTypeName, nullptr);
        v.setProperty (vcaGainProp, vca.itemID.toString(), nullptr);
        v.setProperty (te::IDs::panLaw, (int) te::PanLawLinear, nullptr);
        juce::ignoreUnused (um);           // the plug-in list's own insert is one undo step on the edit's undo manager
        auto p = member.edit.getPluginCache().createNewPlugin (v);
        auto* g = dynamic_cast<te::VolumeAndPanPlugin*> (p.get());
        if (g == nullptr) return nullptr;
        member.pluginList.insertPlugin (p, member.pluginList.indexOf (fader), nullptr);
        if (member.pluginList.indexOf (g) < 0) return nullptr;
        mirror (*g, &vca);
        return g;
    }

    inline void unassign (te::AudioTrack& member, te::AudioTrack& vca, juce::UndoManager* um)
    {
        if (auto* g = gainFor (member, vca)) g->deleteFromParent();
        juce::ignoreUnused (um);
    }

    /** A new VCA (named, under the last track) with these tracks as its members. */
    inline te::AudioTrack* newVca (te::Edit& e, const juce::Array<te::AudioTrack*>& tracks, juce::String name = {})
    {
        int n = 1;
        for (auto* t : te::getAudioTracks (e)) if (isVca (*t)) ++n;
        auto vca = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (e).getLast()), nullptr);
        if (vca == nullptr) return nullptr;
        vca->setName (name.isNotEmpty() ? name : "VCA " + juce::String (n));
        vca->state.setProperty (vcaProp, true, nullptr);
        for (auto* t : tracks) assign (*t, *vca, &e.getUndoManager());
        return vca.get();
    }

    /** Gain stages whose VCA is gone (a session saved after deleting a VCA) come out; called when a session opens. */
    inline int removeOrphans (te::Edit& e)
    {
        int n = 0;
        for (auto* t : te::getAudioTracks (e))
            for (auto* g : gainStages (*t))
                if (vcaOf (e, *g) == nullptr) { g->deleteFromParent(); ++n; }
        return n;
    }

    //==============================================================================
    /** Keeps groups and VCAs working while a session is open: linked faders move together, edit groups select
        together, and every VCA's gain stages follow its fader and its automation (through undo as well). */
    class Follower : private juce::ValueTree::Listener,
                     private te::AutomatableParameter::Listener,
                     private juce::ChangeListener,
                     private juce::AsyncUpdater
    {
    public:
        Follower (te::Edit& e, te::SelectionManager* sm) : edit (e), selection (sm)
        {
            removeOrphans (edit);
            for (auto* t : te::getAudioTracks (edit)) if (isVca (*t)) sync (*t);
            attachFaders();
            edit.state.addListener (this);
            if (selection != nullptr) selection->addChangeListener (this);
        }

        ~Follower() override
        {
            cancelPendingUpdate();
            if (selection != nullptr) selection->removeChangeListener (this);
            edit.state.removeListener (this);
            detachFaders();
        }

        /** Does now what is waiting (tests call it; the app does it on the next message). */
        void flush()
        {
            if (isUpdatePending()) { cancelPendingUpdate(); handleAsyncUpdate(); }
        }

    private:
        te::Edit& edit;
        te::SelectionManager* selection;
        std::map<te::AutomatableParameter*, float> lastPos;      // each linked fader's last position, for the relative move
        // held by reference: a fader whose track is deleted stays a valid object until it is let go here
        juce::ReferenceCountedArray<te::AutomatableParameter> watched;
        bool linking = false, mirroring = false, expanding = false;

        void detachFaders()
        {
            for (auto* p : watched) p->removeListener (this);
            watched.clear();
            lastPos.clear();
            stale.clear();
        }

        void attachFaders()
        {
            detachFaders();
            for (auto* t : te::getAudioTracks (edit))
                if (auto* v = t->getVolumePlugin())
                {
                    te::AutomatableParameter::Ptr p (v->volParam.get());
                    p->addListener (this);
                    watched.add (p);
                    lastPos[p.get()] = p->getCurrentBaseValue();
                }
        }

        te::AudioTrack* trackOf (te::AutomatableParameter& p)
        {
            for (auto* t : te::getAudioTracks (edit))
                if (auto* v = t->getVolumePlugin(); v != nullptr && v->volParam.get() == &p) return t;
            return nullptr;
        }

        // a person (or a surface) moved a fader: the linked faders move by as many dB
        void parameterChanged (te::AutomatableParameter& p, float pos) override
        {
            const float before = lastPos.count (&p) ? lastPos[&p] : pos;
            lastPos[&p] = pos;
            if (linking) return;
            auto* t = trackOf (p);
            if (t == nullptr) return;
            if (isVca (*t)) { juce::ScopedValueSetter<bool> s (mirroring, true); sync (*t); }
            auto set = linked (*t, Attr::gain);
            if (set.size() < 2) return;
            const float floorDb = -100.0f;
            const float delta = std::max (floorDb, te::volumeFaderPositionToDB (pos)) - std::max (floorDb, te::volumeFaderPositionToDB (before));
            if (delta == 0.0f) return;
            juce::ScopedValueSetter<bool> s (linking, true);
            for (auto* m : set)
            {
                if (m == t) continue;
                if (auto* v = m->getVolumePlugin())
                {
                    const float db = std::max (floorDb, v->getVolumeDb()) + delta;
                    v->setVolumeDb (db <= floorDb + 0.5f ? -1000.0f : std::min (db, 6.0f));
                    lastPos[v->volParam.get()] = v->volParam->getCurrentBaseValue();
                }
            }
        }
        // automation, undo or a load moved a fader: its last position is read again once this change is over (the
        // engine tells this listener before it calls parameterChanged, so reading it now would lose the move)
        void currentValueChanged (te::AutomatableParameter& p) override
        {
            if (linking) return;
            stale.insert (&p);
            triggerAsyncUpdate();
        }
        std::set<te::AutomatableParameter*> stale;
        void curveHasChanged (te::AutomatableParameter&) override {}

        // edit groups: a selection grows to the linked tracks and lined-up clips
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            if (expanding || selection == nullptr) return;
            const auto add = expandSelection (edit, selection->getSelectedObjects());
            if (add.isEmpty()) return;
            juce::ScopedValueSetter<bool> s (expanding, true);
            for (auto* a : add) selection->addToSelection (a);
        }

        // the session changed: a VCA's fader or automation (its stages follow), a stage edited by anything else
        // (it is put back), tracks or plug-ins added or removed (the watched faders are listed again)
        static juce::ValueTree pluginAbove (juce::ValueTree v)
        {
            for (int i = 0; i < 4 && v.isValid(); ++i, v = v.getParent())
                if (v.hasType (te::IDs::PLUGIN)) return v;
            return {};
        }

        void touched (juce::ValueTree v)
        {
            if (mirroring) return;
            auto p = pluginAbove (v);
            if (! p.isValid() || p[te::IDs::type].toString() != te::VolumeAndPanPlugin::xmlTypeName) return;
            if (p.hasProperty (vcaGainProp)) { pendingVcas.insert (p[vcaGainProp].toString()); triggerAsyncUpdate(); return; }
            auto trackState = p.getParent();                  // a track's plug-ins are children of the track
            if (trackState.hasProperty (vcaProp)) { pendingVcas.insert (trackState[te::IDs::id].toString()); triggerAsyncUpdate(); }
        }

        std::set<juce::String> pendingVcas;
        bool relist = false;

        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            if (id == membersProp || id == activeProp || id == suspendProp) return;
            touched (v);
        }
        void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override
        {
            if (child.hasType (te::IDs::PLUGIN) || child.hasType (te::IDs::TRACK) || child.hasProperty (vcaProp) || child.getChildWithName (te::IDs::PLUGIN).isValid())
            {
                relist = true;
                if (child.hasProperty (vcaProp)) pendingVcas.insert (child[te::IDs::id].toString());
                if (child.hasProperty (vcaGainProp)) pendingVcas.insert (child[vcaGainProp].toString());
                triggerAsyncUpdate();
            }
            touched (parent);
        }
        void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int) override
        {
            if (child.hasType (te::IDs::PLUGIN) || child.hasType (te::IDs::TRACK) || child.hasProperty (vcaProp))
            {
                relist = true;
                if (child.hasProperty (vcaProp)) orphanCheck = true;
                triggerAsyncUpdate();
            }
            touched (parent);
        }
        bool orphanCheck = false;

        void handleAsyncUpdate() override
        {
            juce::ScopedValueSetter<bool> s (mirroring, true);
            if (relist) { relist = false; attachFaders(); }
            for (auto* p : stale) if (watched.contains (p)) lastPos[p] = p->getCurrentBaseValue();
            stale.clear();
            for (auto& id : pendingVcas)
                if (auto* v = dynamic_cast<te::AudioTrack*> (edit.trackCache.findItem (te::EditItemID::fromVar (id))); v != nullptr && isVca (*v)) sync (*v);
            pendingVcas.clear();
            if (orphanCheck)
            {
                orphanCheck = false;
                for (auto* t : te::getAudioTracks (edit))
                    for (auto* g : gainStages (*t))
                        if (vcaOf (edit, *g) == nullptr) mirror (*g, nullptr);       // its VCA was deleted: unity (undo brings it back)
            }
        }
    };
}

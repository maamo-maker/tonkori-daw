#pragma once
// One clip in two places. A clip put in the clip launcher is the clip in the arrangement, not a copy of it: they hold one
// content, and what is done to it in either place is done in both, in the same event. The content is the notes with each
// note's own lines, the quantising and groove, the key and scale, the audio file, its gain and gain line, its pitch, whether
// it is reversed, the name and the colour, and its envelopes. What a place is made of stays its own: where the clip lies there,
// its length and loop, its fades, mute, and how it follows the tempo.
//   An envelope moves a parameter of the track its clip is on. In a slot of another track it moves the same parameter there: the
//   fader, the pan, or the same knob of the same plug-in (the second of two alike for the second of two alike); where that track
//   has no such plug-in, the slot's clip goes without that envelope.
//   Audio whose time is changed in the arrangement (processed or warped into a new file, reversed, stretched) is heard in the
//   slot as it is in the arrangement: the slot takes what the arrangement's clip plays, again.
//
//   Both clips carry the same `tkSame`. The mirror listens to the session's tree and does to the other what was done to one,
//   change for change (a note moved is one property set, whatever the clip holds). What it does is never an undo step of its
//   own: an Undo changes the clip the edit was made in, and that change is mirrored like any other.
//   A clip copied, pasted or split in the arrangement is a new clip, with a content of its own: of several clips there with one
//   `tkSame`, the first keeps it.

#include <JuceHeader.h>
#include "../model/ClipEnvelopes.h"
#include "../model/GainLine.h"
#include "../model/Stretch.h"

namespace te = tracktion;

namespace tonkori::same
{
    inline const juce::Identifier prop ("tkSame");

    inline bool isShared (const te::Clip& c)          { return c.state.hasProperty (prop); }

    /** What belongs to the content (everything else is the place's own). */
    inline bool isContentProperty (const juce::Identifier& p)
    {
        static const std::set<juce::String> names { "name", "colour", "source", "gain", "pan", "channels", "transpose", "pitchChange", "isReversed", "volDb",
                                                    "mpeMode", "grooveStrength", "sendProgramChange", "sendBankChange", "tkKey", "tkScale", "tkComment", "tkNoteVariants",
                                                    "tkWarpMarkers", "tkWarpSource" };
        return names.count (p.toString()) > 0;
    }
    inline bool isContentChild (const juce::ValueTree& t)
    {
        return t.hasType (te::IDs::SEQUENCE) || t.hasType (te::IDs::QUANTISATION) || t.hasType (te::IDs::GROOVE) || t.hasType (gainline::tree)
            || t.hasType (te::IDs::CHANNELS) || t.hasType (te::IDs::PATTERNS);
    }

    /** One clip's content written over another's, whole (when they first become one, and if they ever differ in shape). */
    inline void copyContent (const juce::ValueTree& from, juce::ValueTree to, juce::UndoManager* um)
    {
        for (int i = to.getNumProperties(); --i >= 0;)
            if (const auto p = to.getPropertyName (i); isContentProperty (p) && ! from.hasProperty (p)) to.removeProperty (p, um);
        for (int i = 0; i < from.getNumProperties(); ++i)
            if (const auto p = from.getPropertyName (i); isContentProperty (p)) to.setProperty (p, from[p], um);
        // (a child is written into, not replaced: the engine's clip holds on to its trees)
        for (auto child : from)
            if (isContentChild (child))
            {
                auto mine = to.getOrCreateChildWithName (child.getType(), um);
                if (! mine.isEquivalentTo (child)) mine.copyPropertiesAndChildrenFrom (child, um);
            }
        for (int i = to.getNumChildren(); --i >= 0;)
            if (auto c = to.getChild (i); isContentChild (c) && ! from.getChildWithName (c.getType()).isValid()) { if (c.hasType (te::IDs::SEQUENCE)) c.removeAllChildren (um); else to.removeChild (i, um); }
    }

    /** What an envelope of `from` that moves `p` moves on the track `to` is on; nothing if there is no such thing there. */
    inline te::AutomatableParameter::Ptr counterpart (te::AutomatableParameter& p, te::Clip& from, te::Clip& to)
    {
        auto* a = clipenv::trackOf (from);
        auto* b = clipenv::trackOf (to);
        if (a == nullptr || b == nullptr) return {};
        if (a == b) return &p;
        // the plug-in counted among those of its kind on its track, and the parameter by its name inside it
        auto kind = [] (te::Plugin& pl) { auto* x = dynamic_cast<te::ExternalPlugin*> (&pl); return x != nullptr ? x->desc.createIdentifierString() : pl.getPluginType(); };
        auto* mine = p.getPlugin();
        if (mine == nullptr) return {};
        if (mine == a->getVolumePlugin()) return b->getVolumePlugin() != nullptr ? b->getVolumePlugin()->getAutomatableParameterByID (p.paramID) : nullptr;
        int nth = 0;
        for (auto* pl : a->pluginList) { if (pl == mine) break; if (kind (*pl) == kind (*mine)) ++nth; }
        for (auto* pl : b->pluginList)
            if (kind (*pl) == kind (*mine) && nth-- == 0) return pl->getAutomatableParameterByID (p.paramID);
        return {};
    }

    inline bool sameCurve (const te::AutomationCurve& a, const te::AutomationCurve& b, const te::TempoSequence& ts)
    {
        if (a.getNumPoints() != b.getNumPoints()) return false;
        for (int i = 0; i < a.getNumPoints(); ++i)
            if (te::toBeats (a.getPointPosition (i), ts) != te::toBeats (b.getPointPosition (i), ts) || a.getPointValue (i) != b.getPointValue (i) || a.getPointCurve (i) != b.getPointCurve (i)) return false;
        return true;
    }

    /** The second clip has the first's envelopes, those its track can follow, and no others. Returns how many changed. */
    inline int copyEnvelopes (te::Clip& from, te::Clip& to)
    {
        int changed = 0;
        auto* um = &to.edit.getUndoManager();
        std::set<te::AutomationCurveModifier*> kept;
        if (auto* list = from.getAutomationCurveList (false))
            for (auto& m : list->getItems())
            {
                auto p = te::getParameter (*m);
                auto q = p != nullptr ? counterpart (*p, from, to) : nullptr;
                if (q == nullptr) continue;
                auto there = clipenv::envelopeFor (to, *q, true);
                if (there == nullptr) continue;
                kept.insert (there.get());
                auto& a = clipenv::curveOf (*m);
                auto& b = clipenv::curveOf (*there);
                if (sameCurve (a, b, to.edit.tempoSequence)) continue;
                b.clear (um);
                for (int i = 0; i < a.getNumPoints(); ++i) b.addPoint (a.getPointPosition (i), a.getPointValue (i), a.getPointCurve (i), um);
                ++changed;
            }
        if (auto* list = to.getAutomationCurveList (false))
        {
            const auto items = list->getItems();
            for (int i = (int) items.size(); --i >= 0;) if (kept.count (items[(size_t) i].get()) == 0) { list->removeCurve (i); ++changed; }
        }
        return changed;
    }

    inline void forEachClip (const juce::ValueTree& tree, const std::function<void (juce::ValueTree&, bool)>& f, bool inSlot = false)
    {
        for (auto child : tree)
        {
            if (child.hasProperty (prop)) f (child, inSlot);
            else if (te::TrackList::isTrack (child) || child.hasType (te::IDs::CLIPSLOTS) || child.hasType (te::IDs::CLIPSLOT))
                forEachClip (child, f, inSlot || child.hasType (te::IDs::CLIPSLOTS));
        }
    }

    /** They are one from now on: the second takes the first's content. */
    inline void join (te::Clip& first, te::Clip& second, juce::UndoManager* um)
    {
        if (! first.state.hasProperty (prop)) first.state.setProperty (prop, juce::Uuid().toString(), um);
        copyContent (first.state, second.state, um);
        second.state.setProperty (prop, first.state[prop], um);
    }

    /** This one is a clip of its own again. (The mark goes from the last one left too.) */
    inline void separate (te::Clip& c, juce::UndoManager* um)
    {
        const auto id = c.state[prop];
        c.state.removeProperty (prop, um);
        std::vector<juce::ValueTree> left;
        forEachClip (c.edit.state, [&] (juce::ValueTree& t, bool) { if (t[prop] == id) left.push_back (t); });
        if (left.size() == 1) left.front().removeProperty (prop, um);
    }

    /** The other places this clip is in. */
    inline std::vector<te::Clip*> others (te::Clip& c)
    {
        std::vector<te::Clip*> v;
        if (! isShared (c)) return v;
        auto look = [&] (te::Clip* o) { if (o != nullptr && o != &c && o->state[prop] == c.state[prop]) v.push_back (o); };
        for (auto* t : te::getAudioTracks (c.edit))
        {
            for (auto* o : t->getClips()) look (o);
            for (auto* s : t->getClipSlotList().getClipSlots()) look (s->getClip());
        }
        return v;
    }

    /** A way of stretching was chosen for this clip (or it plays at another speed, or follows the tempo). */
    inline bool stretched (const te::AudioClipBase& c)
    {
        return c.state.hasProperty ("tkStretchSet") || c.getAutoTempo() || std::abs (c.getSpeedRatio() - 1.0) > 1.0e-6;
    }

    /** An audio clip in a slot repeats this part of its file (seconds of it), so many seconds of it to a second of the session as
        the tempo is at `at`; from then on it follows the tempo. */
    inline void placeAudio (te::AudioClipBase& slotClip, const juce::File& file, double from, double length, double speed, te::TimePosition at)
    {
        auto& ts = slotClip.edit.tempoSequence;
        const double beatsPerSecond = ts.getBeatsPerSecondAt (at) / speed;                 // of the file's own time
        slotClip.setAutoTempo (true);
        // (the number of beats in the whole file, set as such: a tempo is limited by the engine, and a short sound has under one)
        slotClip.getLoopInfo().setInMarker (0);
        slotClip.getLoopInfo().setOutMarker (-1);
        slotClip.getLoopInfo().setNumBeats (te::AudioFile (slotClip.edit.engine, file).getLength() * beatsPerSecond);
        slotClip.setLoopRangeBeats ({ te::BeatPosition::fromBeats (from * beatsPerSecond), te::BeatPosition::fromBeats ((from + length) * beatsPerSecond) });
        slotClip.setLength (ts.toTime (te::BeatPosition::fromBeats (length * beatsPerSecond)) - ts.toTime (te::BeatPosition()), true);
        slotClip.setUsesProxy (false);
        slotClip.setResamplingQuality (te::ResamplingQuality::sincBest);
    }

    /** An audio clip in a slot repeats what this clip plays in the arrangement: the same part of the file, at the same speed
        (at the session's tempo now; launched clips follow it), looping over it. */
    inline void placeAudio (te::AudioClipBase& slotClip, te::AudioClipBase& clip)
    {
        const auto pos = clip.getPosition();
        const double speed = clip.getAutoTempo() ? clip.edit.tempoSequence.getBeatsPerSecondAt (pos.getStart())
                                                       / juce::jmax (1.0e-6, clip.getLoopInfo().getBeatsPerSecond (clip.getWaveInfo()))
                                                 : juce::jmax (1.0e-6, clip.getSpeedRatio());
        const bool loops = clip.isLooping();
        const double from = loops ? clip.getLoopRange().getStart().inSeconds() : pos.getOffset().inSeconds();                    // session seconds
        const double length = loops ? clip.getLoopRange().getLength().inSeconds() : pos.getLength().inSeconds();
        placeAudio (slotClip, clip.getOriginalFile(), from * speed, length * speed, speed, pos.getStart());
        slotClip.setOffset (loops ? pos.getOffset() : te::TimeDuration());
        // Stretched as it is there; where it plays at its own speed, by the method music sounds best with once the tempo changes
        // (until then a launched clip is the file's own samples: engine patch 0040)
        slotClip.setTimeStretchMode (stretched (clip) ? clip.getTimeStretchMode() : te::TimeStretcher::rubberbandMelodic);
    }

    /** Keeps them one while the session is open. */
    class Mirror : private juce::ValueTree::Listener, private juce::AsyncUpdater
    {
    public:
        explicit Mirror (te::Edit& e) : edit (e), root (e.state) { root.addListener (this); }
        ~Mirror() override { cancelPendingUpdate(); root.removeListener (this); }

        /** Slots whose audio changed its time are given it again now, not with the next message. */
        void now() { handleUpdateNowIfNeeded(); }

        int written = 0;                                         // (for the tests: changes made in another place)

    private:
        te::Edit& edit;
        juce::ValueTree root;
        std::map<juce::String, std::vector<juce::ValueTree>> places;
        std::set<juce::String> retimed;
        std::map<juce::String, juce::ValueTree> enveloped;        // the clip each envelope change was made in
        bool stale = true, busy = false;

        /** What changes the time an audio clip plays, its place apart. */
        static bool isTime (const juce::Identifier& p)
        {
            return p == te::IDs::source || p == te::IDs::isReversed || p == te::IDs::speed || p == te::IDs::autoTempo || p == te::IDs::elastiqueMode;
        }

        void handleAsyncUpdate() override
        {
            for (auto& [id, tree] : std::exchange (enveloped, {}))
                if (auto* from = te::findClipForState (edit, tree))
                {
                    const juce::ScopedValueSetter<bool> once (busy, true);
                    for (auto* o : others (*from)) if (copyEnvelopes (*from, *o) > 0) ++written;
                }
            const auto ids = std::exchange (retimed, {});
            for (auto& id : ids)
            {
                te::AudioClipBase* there = nullptr;
                std::vector<te::AudioClipBase*> slots;
                for (auto t : placesOf (id))
                    if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForState (edit, t)))
                    {
                        if (c->getClipSlot() != nullptr) slots.push_back (c);
                        else there = c;
                    }
                if (there == nullptr) continue;
                for (auto* s : slots) { placeAudio (*s, *there); s->changed(); }
            }
        }

        const std::vector<juce::ValueTree>& placesOf (const juce::String& id)
        {
            if (stale)
            {
                places.clear();
                forEachClip (root, [this] (juce::ValueTree& t, bool) { places[t[prop].toString()].push_back (t); });
                stale = false;
            }
            static const std::vector<juce::ValueTree> none;
            const auto it = places.find (id);
            return it != places.end() ? it->second : none;
        }

        /** The clip a tree of the session lies in, when that clip is in several places, and the way down to it. */
        struct Where { juce::ValueTree clip; std::vector<int> path; juce::Identifier child; };
        static Where whereIs (juce::ValueTree t)
        {
            // (most changes are of clips in one place, or of no clip: those are done with after a step or two up)
            Where w;
            auto clip = t;
            while (clip.isValid() && ! clip.hasProperty (prop))
            {
                if (te::TrackList::isTrack (clip)) return w;
                clip = clip.getParent();
            }
            if (! clip.isValid()) return w;
            for (; t != clip; t = t.getParent())
            {
                w.path.insert (w.path.begin(), t.getParent().indexOf (t));
                w.child = t.getType();
            }
            w.clip = clip;
            return w;
        }

        /** Part of an envelope of a clip in several places has changed. */
        bool noteEnvelope (const Where& w, const juce::Identifier& direct = {})
        {
            if (! w.clip.isValid() || ! isEnvelope (w.path.empty() ? direct : w.child) || placesOf (w.clip[prop].toString()).size() < 2) return false;
            enveloped[w.clip[prop].toString()] = w.clip;
            triggerAsyncUpdate();
            return true;
        }
        static bool isEnvelope (const juce::Identifier& child)   { return child == te::IDs::AUTOMATIONCURVES || child == te::IDs::AUTOMATIONCURVEMODIFIER; }

        /** The same tree in another place: by its type under the clip, then by position. */
        static juce::ValueTree sameIn (const juce::ValueTree& other, const Where& w)
        {
            auto t = other;
            for (size_t i = 0; i < w.path.size() && t.isValid(); ++i) t = i == 0 ? t.getChildWithName (w.child) : t.getChild (w.path[i]);
            return t;
        }

        /** Does `act` in every other place; where it does not fit there, the content is written whole. */
        void mirror (const Where& w, const std::function<bool (juce::ValueTree)>& act)
        {
            if (! w.clip.isValid()) return;
            const juce::ScopedValueSetter<bool> once (busy, true);
            for (auto other : placesOf (w.clip[prop].toString()))
            {
                if (other == w.clip) continue;
                ++written;
                auto t = sameIn (other, w);
                if (! t.isValid() || ! act (t)) copyContent (w.clip, other, nullptr);
            }
        }

        static bool isContent (const Where& w, const juce::ValueTree& direct)
        {
            // under the clip: the part it lies in decides; the clip itself: the child added or removed
            return w.clip.isValid() && isContentChild (w.path.empty() ? direct : w.clip.getChildWithName (w.child));
        }

        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& p) override
        {
            if (p == prop) { stale = true; return; }
            if (busy || edit.isLoading()) return;
            const auto w = whereIs (t);
            if (noteEnvelope (w)) return;
            if (w.clip.isValid() && w.path.empty() && isTime (p) && ! w.clip.getParent().hasType (te::IDs::CLIPSLOT)
                && placesOf (w.clip[prop].toString()).size() > 1) { retimed.insert (w.clip[prop].toString()); triggerAsyncUpdate(); }
            if (! w.clip.isValid() || (w.path.empty() ? ! isContentProperty (p) : ! isContent (w, {}))) return;
            mirror (w, [&] (juce::ValueTree o)
            {
                if (o.getType() != t.getType()) return false;
                if (t.hasProperty (p)) o.setProperty (p, t[p], nullptr); else o.removeProperty (p, nullptr);
                return true;
            });
        }

        void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override
        {
            if (carries (child)) { stale = true; if (! edit.isLoading()) ownContentFor (parent, child); return; }
            if (busy || edit.isLoading()) return;
            const auto w = whereIs (parent);
            if (noteEnvelope (w, child.getType())) return;
            if (! isContent (w, child)) return;
            const int at = parent.indexOf (child);
            mirror (w, [&] (juce::ValueTree o)
            {
                if (w.path.empty()) return false;                            // a new part of the clip: written whole
                if (o.getNumChildren() != parent.getNumChildren() - 1) return false;
                o.addChild (child.createCopy(), at, nullptr);
                return true;
            });
        }

        void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int at) override
        {
            if (carries (child)) { stale = true; return; }
            if (busy || edit.isLoading()) return;
            const auto w = whereIs (parent);
            if (noteEnvelope (w, child.getType())) return;
            if (! isContent (w, child)) return;
            mirror (w, [&] (juce::ValueTree o)
            {
                if (w.path.empty() || o.getNumChildren() != parent.getNumChildren() + 1 || o.getChild (at).getType() != child.getType()) return false;
                o.removeChild (at, nullptr);
                return true;
            });
        }

        void valueTreeChildOrderChanged (juce::ValueTree& parent, int from, int to) override
        {
            if (busy || edit.isLoading()) return;
            const auto w = whereIs (parent);
            if (w.path.empty() || ! isContent (w, {})) return;
            mirror (w, [&] (juce::ValueTree o)
            {
                if (o.getNumChildren() != parent.getNumChildren()) return false;
                o.moveChild (from, to, nullptr);
                return true;
            });
        }

        /** A clip in several places, or a track or slot that holds one. */
        static bool carries (const juce::ValueTree& t)
        {
            if (t.hasProperty (prop)) return true;
            bool any = false;
            if (te::TrackList::isTrack (t) || t.hasType (te::IDs::CLIPSLOTS) || t.hasType (te::IDs::CLIPSLOT)) forEachClip (t, [&] (juce::ValueTree&, bool) { any = true; });
            return any;
        }

        /** Of several clips in the arrangement with one mark the first keeps it: one copied, pasted or split off is its own. */
        void ownContentFor (const juce::ValueTree& parent, juce::ValueTree& child)
        {
            if (parent.hasType (te::IDs::CLIPSLOT)) return;
            auto alone = [this] (juce::ValueTree t)
            {
                bool another = false;
                forEachClip (root, [&] (juce::ValueTree& o, bool inSlot) { another = another || (! inSlot && o != t && o[prop] == t[prop]); });
                if (another) t.removeProperty (prop, nullptr);
            };
            if (child.hasProperty (prop)) { alone (child); return; }
            // a whole track copied: what it brings with it, slots too, is new, but still one with each other
            std::map<juce::String, juce::String> fresh;
            std::vector<juce::ValueTree> mine;
            forEachClip (child, [&] (juce::ValueTree& t, bool) { mine.push_back (t); });
            for (auto& t : mine)
            {
                bool another = false;
                forEachClip (root, [&] (juce::ValueTree& o, bool) { another = another || (o[prop] == t[prop] && std::find (mine.begin(), mine.end(), o) == mine.end()); });
                if (! another && fresh.count (t[prop].toString()) == 0) continue;
                auto& id = fresh[t[prop].toString()];
                if (id.isEmpty()) id = juce::Uuid().toString();
            }
            for (auto& t : mine) if (const auto it = fresh.find (t[prop].toString()); it != fresh.end()) t.setProperty (prop, it->second, nullptr);
        }
    };
}

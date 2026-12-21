#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"
#include "../model/Bypass.h"

namespace te = tracktion;

/*  The Classic Console (brief 5.1 and 5.2): long channel strips, each with an EQ module and a dynamics module
    at the head of its chain, as a desk's channel has them. A module is an ordinary insert, tagged with the slot
    it fills, so it is saved, undone and rendered like any other; the view only lays it out as a desk does.

    Preloaded with the Desk's own two halves (Desk EQ, Desk Dynamics), switched out, as a desk's EQ and dynamics
    are until IN is pressed: nothing sounds different and nothing runs until then. Any slot takes any processor of
    the roster: EQs and dynamics first in its menu, the rest after. */

namespace tonkori::console
{
    enum class Slot { eq, dyn };
    inline const juce::Identifier slotProp { "tkConsoleSlot" }, offeredProp { "tkConsoleModules" };
    inline juce::String slotName (Slot s)         { return s == Slot::eq ? "eq" : "dyn"; }
    inline juce::String slotTitle (Slot s)        { return s == Slot::eq ? "EQ" : "Dynamics"; }
    inline juce::String defaultProcessor (Slot s) { return s == Slot::eq ? "strip.deskEq" : "strip.deskDyn"; }

    /** The Tonkori processor behind a plug-in (empty for anything else). */
    inline juce::String processorIdOf (te::Plugin& p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
        {
            if (auto* proc = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance())) return proc->info.id;
            if (ext->desc.fileOrIdentifier.startsWith (fx::idPrefix)) return ext->desc.fileOrIdentifier.fromFirstOccurrenceOf (fx::idPrefix, false, false);
        }
        return {};
    }

    inline te::Plugin* moduleOf (te::AudioTrack& t, Slot s)
    {
        for (auto* p : t.pluginList) if (p->state[slotProp].toString() == slotName (s)) return p;
        return nullptr;
    }

    inline te::Plugin::Ptr makeProcessor (te::Edit& e, const juce::String& id)
    {
        auto proc = fx::create (id);
        if (proc == nullptr) return {};
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        return e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
    }

    /** Where a slot sits: the EQ at the head of the chain, the dynamics after it, both before every other insert.
        On a track with an instrument, the head of the chain is after the instrument (and any note tool before it):
        before it, the modules would process silence and never reach its sound (found by the instrument path's
        audit, 17 Dec; group 157). */
    inline int indexFor (te::AudioTrack& t, Slot s)
    {
        if (s == Slot::dyn) if (auto* eq = moduleOf (t, Slot::eq)) return t.pluginList.indexOf (eq) + 1;
        int head = 0;
        const auto list = t.pluginList.getPlugins();
        for (int i = 0; i < list.size(); ++i) if (list[i]->isSynth()) head = i + 1;
        return head;
    }

    /** Fills a slot with a processor, switched in or out. Null when the chain is full or the id is unknown. */
    inline te::Plugin* fill (te::AudioTrack& t, Slot s, const juce::String& id, bool on)
    {
        if (moduleOf (t, s) != nullptr || ! t.pluginList.canInsertPlugin()) return nullptr;
        auto p = makeProcessor (t.edit, id);
        if (p == nullptr) return nullptr;
        p->state.setProperty (slotProp, slotName (s), nullptr);
        p->state.setProperty (te::IDs::enabled, on, nullptr);
        t.pluginList.insertPlugin (p, indexFor (t, s), nullptr);
        if (! on) tonkori::bypass::rest (*p);         // off the graph, its window saying Bypass (Bypass.h)
        return t.pluginList.indexOf (p.get()) >= 0 ? p.get() : nullptr;
    }

    /** The two modules, once per track (a module removed, or taken away by Undo, is not put back). Returns how many went on. */
    inline int preload (te::AudioTrack& t)
    {
        if ((bool) t.state.getProperty (offeredProp, false)) return 0;
        t.state.setProperty (offeredProp, true, nullptr);               // not an undo step, so Undo cannot make it offer them again
        int added = 0;
        for (auto s : { Slot::eq, Slot::dyn }) added += fill (t, s, defaultProcessor (s), false) != nullptr;
        return added;
    }

    /** Another processor in the same slot and place, switched as the old one was. */
    inline te::Plugin* swap (te::AudioTrack& t, Slot s, const juce::String& id)
    {
        te::Plugin::Ptr old (moduleOf (t, s));
        if (old == nullptr) return fill (t, s, id, true);
        const int at = t.pluginList.indexOf (old.get());
        auto p = makeProcessor (t.edit, id);
        if (p == nullptr || at < 0) return nullptr;
        p->state.setProperty (slotProp, slotName (s), nullptr);
        // switched as the old one was: resting stays resting (off the graph), bypassed stays bypassed (Bypass.h)
        const bool wasResting = ! old->isEnabled();
        const bool wasBypassed = tonkori::bypass::isBypassed (*old);
        old->deleteFromParent();
        t.pluginList.insertPlugin (p, at, nullptr);
        if (wasResting) tonkori::bypass::rest (*p);
        else if (wasBypassed) tonkori::bypass::apply (*p, true);
        return t.pluginList.indexOf (p.get()) >= 0 ? p.get() : nullptr;
    }

    /** What a slot's menu offers: every processor of the roster, the slot's own kind first. */
    struct Choice { juce::String id, name, category; };
    inline std::vector<Choice> choicesFor (Slot s)
    {
        const juce::String first = s == Slot::eq ? "EQ" : "Dynamics", second = s == Slot::eq ? "Dynamics" : "EQ";
        std::vector<Choice> a, b, rest;
        for (auto& e : fx::catalogue())
        {
            if (e.info.kind != fx::Info::Kind::effect) continue;    // an instrument or a note tool has no place after one
            Choice c { e.info.id, e.info.name, e.info.category };
            (e.info.category == first ? a : e.info.category == second ? b : rest).push_back (c);
        }
        std::stable_sort (rest.begin(), rest.end(), [] (const Choice& x, const Choice& y) { return x.category < y.category; });
        a.insert (a.end(), b.begin(), b.end());
        a.insert (a.end(), rest.begin(), rest.end());
        return a;
    }

    //==============================================================================
    /** The knobs a module shows on the strip. Pigments after Le Corbusier's Polychromie architecturale, muted:
        vermilion for the top, ultramarine and English green for the middles, ochre for the bottom, grey for filters. */
    namespace pigment
    {
        inline juce::Colour vermilion()   { return juce::Colour (0xffb9573f); }
        inline juce::Colour ultramarine() { return juce::Colour (0xff5274a3); }
        inline juce::Colour green()       { return juce::Colour (0xff5f8b6c); }
        inline juce::Colour ochre()       { return juce::Colour (0xffc39a52); }
        inline juce::Colour umber()       { return juce::Colour (0xff9a6b4f); }
        inline juce::Colour grey()        { return juce::Colour (0xff8f8c84); }
    }

    struct Knob { juce::String id, label; juce::Colour colour; };

    /** In rows of two, top to bottom: a band's gain on the left, its frequency on the right, as on a desk. */
    inline std::vector<Knob> knobsFor (const juce::String& id, juce::AudioProcessor* proc)
    {
        using namespace pigment;
        if (id == "strip.deskEq" || id == "strip.desk")
            return { { "hfGain", "HF", vermilion() }, { "hfFreq", "HF Hz", vermilion() },
                     { "hmGain", "HMF", ultramarine() }, { "hmFreq", "HMF Hz", ultramarine() },
                     { "lmGain", "LMF", green() }, { "lmFreq", "LMF Hz", green() },
                     { "lfGain", "LF", ochre() }, { "lfFreq", "LF Hz", ochre() },
                     { "hp", "HPF", grey() }, { "lp", "LPF", grey() } };
        if (id == "strip.deskDyn")
            return { { "cThr", "Thresh", umber() }, { "cRatio", "Ratio", umber() },
                     { "cRel", "Release", umber() }, { "gThr", "Gate", grey() },
                     { "gRange", "Range", grey() }, { "gRel", "Release", grey() } };
        // anything else: its first eight continuous parameters (not the common bypass, in and out)
        std::vector<Knob> out;
        if (proc != nullptr)
            for (auto* prm : proc->getParameters())
                if (auto* f = dynamic_cast<juce::AudioParameterFloat*> (prm))
                {
                    const auto pid = f->getParameterID();
                    if (pid == "in" || pid == "out" || pid == "bypass") continue;
                    out.push_back ({ pid, f->getName (9), grey() });
                    if (out.size() == 8) break;
                }
        return out;
    }
}

#pragma once

#include <JuceHeader.h>
#include "Templates.h"

/*  Factory chains (Build 57, main line): whole insert chains for a track, named like presets ("Lead Vocal Pop",
    "Master Streaming", "Delivery US Broadcast"), from resources/chains/factory-chains.json (compiled into the app with
    the presets). Each chain is Tonkori's processors in order, each on a factory preset named by its name or a former
    name. Track > Presets > Add Factory Chain puts one on a track before the fader, after the inserts already there;
    one Undo takes it off. Your own chains are track presets in the library, as before. */

namespace tonkori::chains
{
    struct Insert { juce::String plugin, preset; };

    struct Chain
    {
        juce::String name, category, description, basis;
        std::vector<Insert> inserts;
        juce::StringArray formerly;               // names it had before: whatever named it by one still finds it
        bool answersTo (const juce::String& n) const { return name == n || formerly.contains (n); }
    };

    namespace detail
    {
        struct Store { std::vector<Chain> chains; juce::StringArray problems; };

        inline const Store& store()
        {
            static const Store s = []
            {
                Store st;
                const auto text = tonkori::fx::bundledFile ("factory-chains.json");
                if (text.isEmpty()) { st.problems.add ("factory-chains.json: missing"); return st; }
                juce::var root;
                const auto parsed = juce::JSON::parse (text, root);
                if (parsed.failed()) { st.problems.add ("factory-chains.json: " + parsed.getErrorMessage()); return st; }
                if (auto* list = root["chains"].getArray())
                    for (auto& c : *list)
                    {
                        Chain ch;
                        ch.name = c["name"].toString();
                        ch.category = c["category"].toString();
                        ch.description = c["description"].toString();
                        ch.basis = c["basis"].toString();
                        if (auto* was = c["formerly"].getArray()) for (auto& w : *was) ch.formerly.add (w.toString());
                        if (auto* ins = c["inserts"].getArray())
                            for (auto& in : *ins) ch.inserts.push_back ({ in["plugin"].toString(), in["preset"].toString() });
                        if (ch.name.isEmpty()) st.problems.add ("factory-chains.json: a chain without a name");
                        else st.chains.push_back (std::move (ch));
                    }
                else st.problems.add ("factory-chains.json: no \"chains\" list");
                return st;
            }();
            return s;
        }
    }

    inline const std::vector<Chain>& factoryChains() { return detail::store().chains; }
    inline juce::StringArray problems() { return detail::store().problems; }

    /** The factory chain with this name or a former one; null if none. */
    inline const Chain* find (const juce::String& name)
    {
        for (auto& c : factoryChains()) if (c.answersTo (name)) return &c;
        return nullptr;
    }

    /** Puts `c` on `t` before its fader, after the inserts already there, each processor on its preset; returns how many
        went on. The caller opens the undo transaction. */
    inline int addToTrack (te::AudioTrack& t, const Chain& c, juce::UndoManager* um)
    {
        juce::ignoreUnused (um);
        int at = templates::detail::beforeFader (t);
        int added = 0;
        for (auto& in : c.inserts)
        {
            const int before = t.pluginList.size();
            const auto plugin = in.plugin.toStdString(), preset = in.preset.toStdString();
            templates::detail::insert (t.edit, t.pluginList, { plugin.c_str(), preset.c_str() }, at);
            if (t.pluginList.size() > before) { ++added; if (at >= 0) ++at; }
        }
        return added;
    }
}

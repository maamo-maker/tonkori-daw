#pragma once

#include <JuceHeader.h>
#include "../plugins/PluginUI.h"
#include "../fx/FxCore.h"

namespace te = tracktion;

namespace tonkori::ui
{
    /** User inserts on a track = everything before the track's volume/pan and meter. */
    inline juce::Array<te::Plugin*> userPlugins (te::Track& t)
    {
        juce::Array<te::Plugin*> r;
        for (auto* p : t.pluginList)
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p) == nullptr && dynamic_cast<te::LevelMeterPlugin*> (p) == nullptr
                 && dynamic_cast<te::AuxSendPlugin*> (p) == nullptr && dynamic_cast<te::AuxReturnPlugin*> (p) == nullptr)
                r.add (p);
        return r;
    }

    inline int insertIndexFor (te::Track& t)
    {
        int i = 0;
        // after any Aux Return (bus input), before sends, the fader and the meter
        for (auto* p : t.pluginList)
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p) || dynamic_cast<te::LevelMeterPlugin*> (p)
                 || dynamic_cast<te::AuxSendPlugin*> (p)) return i;
            ++i;
        }
        return i;
    }

    struct BuiltIn { const char* name; const char* type; };
    inline const std::vector<BuiltIn>& builtIns()
    {
        static const std::vector<BuiltIn> b {
            { "EQ (4-band)",       te::EqualiserPlugin::xmlTypeName },
            { "Compressor",        te::CompressorPlugin::xmlTypeName },
            { "Reverb",            te::ReverbPlugin::xmlTypeName },
            { "Delay",             te::DelayPlugin::xmlTypeName },
            { "Chorus",            te::ChorusPlugin::xmlTypeName },
            { "Phaser",            te::PhaserPlugin::xmlTypeName },
            { "Low/High-pass",     te::LowPassPlugin::xmlTypeName },
            { "Pitch shift",       te::PitchShiftPlugin::xmlTypeName },
            { "Impulse response",  te::ImpulseResponsePlugin::xmlTypeName },
        };
        return b;
    }

    /** Adds entries to a menu so no list runs off the screen: up to 28 as they are; more, from
        several vendors, a submenu per vendor; more from one vendor, alphabetical runs. Each level
        splits differently, so it always ends (a vendor with over 28 plug-ins once made it recurse
        until the stack overflowed: the crash adding an insert on a Mac with a large library). */
    inline void addEntries (juce::PopupMenu& m, const std::vector<const tonkori::plugins::Entry*>& entries,
                            std::function<void (const tonkori::plugins::Entry&)> choose, bool showVendor)
    {
        using tonkori::plugins::Entry;
        constexpr size_t perMenu = 28;
        auto label = [showVendor] (const Entry& e)
        {
            return (e.favourite ? juce::String::charToString (0x2605) + " " : juce::String()) + e.name
                   + (showVendor ? "  (" + e.vendor + ")" : juce::String());
        };
        auto addFlat = [&m, &choose, &label] (const std::vector<const Entry*>& list)
        {
            for (auto* e : list)
            {
                const auto key = e->key;
                m.addItem (label (*e), [key, choose]
                {
                    if (auto* s = tonkori::plugins::Service::get()) if (auto* x = s->find (key)) choose (*x);
                });
            }
        };

        if (entries.size() <= perMenu) { addFlat (entries); return; }

        std::map<juce::String, std::vector<const Entry*>> byVendor;
        for (auto* e : entries) byVendor[e->vendor.isNotEmpty() ? e->vendor : juce::String ("Unknown vendor")].push_back (e);
        if (byVendor.size() > 1)
        {
            for (auto& [vendor, list] : byVendor)
            {
                juce::PopupMenu sub;
                addEntries (sub, list, choose, false);                 // one vendor now: never split by vendor again
                m.addSubMenu (vendor + "  (" + juce::String ((int) list.size()) + ")", sub);
            }
            return;
        }

        // one vendor with many: alphabetical runs of up to 28, labelled by their first and last names
        auto sorted = entries;
        std::sort (sorted.begin(), sorted.end(), [] (const Entry* a, const Entry* b) { return a->name.compareNatural (b->name) < 0; });
        for (size_t i = 0; i < sorted.size(); i += perMenu)
        {
            const auto end = juce::jmin (sorted.size(), i + perMenu);
            juce::PopupMenu sub;
            for (size_t k = i; k < end; ++k)
            {
                const auto key = sorted[k]->key;
                sub.addItem (label (*sorted[k]), [key, choose]
                {
                    if (auto* s = tonkori::plugins::Service::get()) if (auto* x = s->find (key)) choose (*x);
                });
            }
            m.addSubMenu (sorted[i]->name.substring (0, 18) + juce::String (" ") + juce::String::charToString (0x2013) + " " + sorted[end - 1]->name.substring (0, 18), sub);
        }
    }

    /** For the robot: when set, it is given the insert menu instead of the menu being shown, and
        runs an item later, as a person choosing it would. */
    inline std::function<void (const juce::PopupMenu&)>& insertMenuHook()
    {
        static std::function<void (const juce::PopupMenu&)> hook;
        return hook;
    }

    /** Whether a chain has room for one more plug-in; if not, says so (instead of nothing happening). */
    inline bool roomIn (te::PluginList& list)
    {
        if (list.canInsertPlugin()) return true;
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No room for another plug-in",
                                                "This chain holds " + juce::String (list.size()) + " plug-ins, its most. Remove one to add another.");
        return false;
    }

    using ListOf = std::function<te::PluginList*()>;

    /** The insert menu: search first, then recent, favourites, categories, vendors, instruments,
        Tonkori's built-ins, and the manager. Its items run after the menu closes, so they hold the
        session weakly and ask for the chain (listOf) when chosen: a session closed or a track
        deleted in between makes them do nothing. */
    inline void showAddPluginMenu (te::Edit& edit, ListOf listOf, std::function<int()> insertIndex,
                                   juce::Component* target, std::function<void()> onAdded = {})
    {
        namespace tp = tonkori::plugins;
        auto* service = tp::Service::get();
        const te::Selectable::WeakRef weakEdit (&edit);

        // the session and chain, if both are still there
        auto targetNow = [weakEdit, listOf]() -> std::pair<te::Edit*, te::PluginList*>
        {
            auto* e = dynamic_cast<te::Edit*> (weakEdit.get());
            auto* l = e != nullptr ? listOf() : nullptr;
            return { l != nullptr ? e : nullptr, l };
        };

        auto insertEntry = [targetNow, insertIndex, onAdded] (const tp::Entry& e)
        {
            auto [ed, list] = targetNow();
            if (list == nullptr || ! roomIn (*list)) return;
            if (auto* s = tp::Service::get())
                if (s->insert (*ed, *list, insertIndex(), e) != nullptr && onAdded) onAdded();
        };
        juce::PopupMenu m;
        m.addItem ("Search Plug-ins...", [insertEntry] { tp::ui::showSearch (false, insertEntry); });
        m.addSeparator();

        if (service != nullptr && ! service->entries().empty())
        {
            // recent
            std::vector<const tp::Entry*> recent;
            for (auto& k : service->prefs.recent)
                if (auto* e = service->find (k); e != nullptr && ! e->hidden && e->kind != tp::Kind::instrument && recent.size() < 6)
                    recent.push_back (e);
            if (! recent.empty())
            {
                m.addSectionHeader ("Recently used");
                addEntries (m, recent, insertEntry, true);
                m.addSeparator();
            }

            // favourites
            std::vector<const tp::Entry*> favs;
            for (auto& e : service->entries())
                if (e.favourite && ! e.hidden && e.kind != tp::Kind::instrument) favs.push_back (&e);
            juce::PopupMenu favMenu;
            if (favs.empty()) favMenu.addItem ("Right-click any plug-in in Search or the Manager to add it", false, false, nullptr);
            else addEntries (favMenu, favs, insertEntry, true);
            m.addSubMenu (juce::String::charToString (0x2605) + " Favourites", favMenu);
            m.addSeparator();

            // categories
            for (auto& [category, entries] : service->byCategory (tp::Kind::effect))
            {
                juce::PopupMenu sub;
                addEntries (sub, entries, insertEntry, true);
                m.addSubMenu (category + "  (" + juce::String ((int) entries.size()) + ")", sub);
            }
            m.addSeparator();

            // vendors
            juce::PopupMenu vendors;
            std::map<juce::String, std::vector<const tp::Entry*>> byVendor;
            for (auto& e : service->entries())
                if (! e.hidden && e.kind != tp::Kind::instrument) byVendor[e.vendor.isNotEmpty() ? e.vendor : juce::String ("Unknown vendor")].push_back (&e);
            for (auto& [vendor, entries] : byVendor)
            {
                juce::PopupMenu sub;
                addEntries (sub, entries, insertEntry, false);
                vendors.addSubMenu (vendor + "  (" + juce::String ((int) entries.size()) + ")", sub);
            }
            m.addSubMenu ("By Vendor", vendors);

            // instruments
            juce::PopupMenu inst;
            for (auto& [category, entries] : service->byCategory (tp::Kind::instrument))
            {
                juce::PopupMenu sub;
                addEntries (sub, entries, insertEntry, true);
                inst.addSubMenu (category + "  (" + juce::String ((int) entries.size()) + ")", sub);
            }
            if (inst.getNumItems() > 0) m.addSubMenu ("Instruments", inst);
        }
        else
        {
            m.addItem ("No plug-ins scanned yet", false, false, nullptr);
            m.addItem ("Scan for Plug-ins...", [] { tp::ui::showScanWindow (tp::Service::ScanMode::newOnly); });
        }

        juce::PopupMenu builtIn;
        {
            std::map<juce::String, juce::PopupMenu> byCategory;
            for (auto& fx : tonkori::fx::catalogue())
            {
                const auto id = fx.info.id;
                byCategory[fx.info.category].addItem (fx.info.name, [targetNow, insertIndex, id, onAdded]
                {
                    auto [ed, list] = targetNow();
                    if (list == nullptr || ! roomIn (*list)) return;
                    auto proc = tonkori::fx::create (id);
                    if (proc == nullptr) return;
                    juce::PluginDescription d;
                    proc->fillInPluginDescription (d);
                    if (auto p = ed->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
                    {
                        ed->getUndoManager().beginNewTransaction ("Insert " + d.name);
                        list->insertPlugin (p, insertIndex(), nullptr);
                        p->showWindowExplicitly();
                        if (onAdded) onAdded();
                    }
                });
            }
            for (auto& c : tp::effectCategories())
                if (auto it = byCategory.find (c); it != byCategory.end()) builtIn.addSubMenu (c, it->second);
            for (auto& [c, sub] : byCategory)                          // a category outside the standard list still shows
                if (! tp::effectCategories().contains (c)) builtIn.addSubMenu (c, sub);
            builtIn.addSeparator();
        }
        juce::PopupMenu classic;
        for (auto& b : builtIns())
        {
            const juce::String type (b.type);
            classic.addItem (b.name, [targetNow, insertIndex, type, onAdded]
            {
                auto [ed, list] = targetNow();
                if (list == nullptr || ! roomIn (*list)) return;
                if (auto p = ed->getPluginCache().createNewPlugin (type, {}))
                {
                    ed->getUndoManager().beginNewTransaction ("Insert plugin");
                    list->insertPlugin (p, insertIndex(), nullptr);
                    p->showWindowExplicitly();
                    if (onAdded) onAdded();
                }
            });
        }
        builtIn.addSubMenu ("Engine classics", classic);
        m.addSubMenu ("Tonkori Built-in", builtIn);
        m.addSeparator();
        m.addItem ("Plug-in Manager...", [] { tp::ui::showManager(); });
        m.addItem ("Scan for New Plug-ins...", [] { tp::ui::showScanWindow (tp::Service::ScanMode::newOnly); });

        if (auto& hook = insertMenuHook()) { hook (m); return; }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
    }

    /** A track's inserts: the track held weakly (deleted: the menu's items do nothing). */
    inline void showAddPluginMenu (te::Track& track, juce::Component* target, std::function<void()> onAdded = {})
    {
        const te::Selectable::WeakRef weak (&track);
        showAddPluginMenu (track.edit,
                           [weak]() -> te::PluginList* { auto* t = dynamic_cast<te::Track*> (weak.get()); return t != nullptr ? &t->pluginList : nullptr; },
                           [weak] { auto* t = dynamic_cast<te::Track*> (weak.get()); return t != nullptr ? insertIndexFor (*t) : 0; },
                           target, std::move (onAdded));
    }

    /** The master's inserts. */
    inline void showAddMasterPluginMenu (te::Edit& edit, juce::Component* target, std::function<void()> onAdded = {})
    {
        const te::Selectable::WeakRef weak (&edit);
        showAddPluginMenu (edit,
                           [weak]() -> te::PluginList* { auto* e = dynamic_cast<te::Edit*> (weak.get()); return e != nullptr ? &e->getMasterPluginList() : nullptr; },
                           [weak] { auto* e = dynamic_cast<te::Edit*> (weak.get()); return e != nullptr ? e->getMasterPluginList().size() : 0; },
                           target, std::move (onAdded));
    }

    /** Slot label: name, plus why it isn't running if it failed to load. */
    inline juce::String slotName (te::Plugin& p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
        {
            if (ext->hasCrashed()) return p.getName() + " (crashed)";
            if (ext->getAudioPluginInstance() == nullptr) return p.getName() + " (missing)";
        }
        return p.getName();
    }

    inline void showPluginSlotMenu (te::Plugin& p, juce::Component* target, std::function<void()> onChange = {})
    {
        juce::PopupMenu m;
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p); ext != nullptr && ext->getAudioPluginInstance() == nullptr)
            m.addItem (-1, "Not loaded: " + (ext->getLoadError().isNotEmpty() ? ext->getLoadError() : juce::String ("plug-in not found on this Mac")), false, false);
        m.addItem (1, "Open editor");
        m.addItem (2, "Bypass", true, ! p.isEnabled());
        m.addSeparator();
        m.addItem (3, "Remove");
        // weakly: chosen after the menu closes, when the plug-in or the session may be gone
        const te::Selectable::WeakRef weakPlugin (&p), weakEdit (&p.edit);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [weakPlugin, weakEdit, onChange] (int r)
        {
            auto* plugin = dynamic_cast<te::Plugin*> (weakPlugin.get());
            if (r == 0 || plugin == nullptr || weakEdit.get() == nullptr) return;
            te::Plugin::Ptr ptr (plugin);
            if (r == 1) ptr->showWindowExplicitly();
            if (r == 2) ptr->setEnabled (! ptr->isEnabled());
            if (r == 3) { ptr->edit.getUndoManager().beginNewTransaction ("Remove plugin"); ptr->deleteFromParent(); }
            if (onChange) onChange();
        });
    }
}

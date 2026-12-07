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

    /** Adds entries to a menu; large groups are split by vendor so no list runs off the screen. */
    inline void addEntries (juce::PopupMenu& m, const std::vector<const tonkori::plugins::Entry*>& entries,
                            std::function<void (const tonkori::plugins::Entry&)> choose, bool showVendor)
    {
        using tonkori::plugins::Entry;
        auto label = [showVendor] (const Entry& e)
        {
            return (e.favourite ? juce::String::charToString (0x2605) + " " : juce::String()) + e.name
                   + (showVendor ? "  (" + e.vendor + ")" : juce::String());
        };

        if (entries.size() <= 28)
        {
            for (auto* e : entries)
            {
                const auto key = e->key;
                m.addItem (label (*e), [key, choose]
                {
                    if (auto* s = tonkori::plugins::Service::get()) if (auto* x = s->find (key)) choose (*x);
                });
            }
            return;
        }

        std::map<juce::String, std::vector<const Entry*>> byVendor;
        for (auto* e : entries) byVendor[e->vendor.isNotEmpty() ? e->vendor : juce::String ("Unknown vendor")].push_back (e);
        for (auto& [vendor, list] : byVendor)
        {
            juce::PopupMenu sub;
            addEntries (sub, list, choose, false);
            m.addSubMenu (vendor + "  (" + juce::String ((int) list.size()) + ")", sub);
        }
    }

    /** The insert menu: search first, then recent, favourites, categories, vendors, instruments,
        Tonkori's built-ins, and the manager. */
    inline void showAddPluginMenu (te::Edit& edit, te::PluginList& list, std::function<int()> insertIndex,
                                   juce::Component* target, std::function<void()> onAdded = {})
    {
        namespace tp = tonkori::plugins;
        auto* service = tp::Service::get();
        te::Edit* editPtr = &edit;
        te::PluginList* listPtr = &list;

        auto insertEntry = [editPtr, listPtr, insertIndex, onAdded] (const tp::Entry& e)
        {
            if (auto* s = tp::Service::get())
                if (s->insert (*editPtr, *listPtr, insertIndex(), e) != nullptr && onAdded) onAdded();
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
                byCategory[fx.info.category].addItem (fx.info.name, [editPtr, listPtr, insertIndex, id, onAdded]
                {
                    auto proc = tonkori::fx::create (id);
                    if (proc == nullptr) return;
                    juce::PluginDescription d;
                    proc->fillInPluginDescription (d);
                    if (auto p = editPtr->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
                    {
                        editPtr->getUndoManager().beginNewTransaction ("Insert " + d.name);
                        listPtr->insertPlugin (p, insertIndex(), nullptr);
                        p->showWindowExplicitly();
                        if (onAdded) onAdded();
                    }
                });
            }
            for (auto& c : tp::effectCategories())
                if (auto it = byCategory.find (c); it != byCategory.end()) builtIn.addSubMenu (c, it->second);
            builtIn.addSeparator();
        }
        juce::PopupMenu classic;
        for (auto& b : builtIns())
        {
            const juce::String type (b.type);
            classic.addItem (b.name, [editPtr, listPtr, insertIndex, type, onAdded]
            {
                if (auto p = editPtr->getPluginCache().createNewPlugin (type, {}))
                {
                    editPtr->getUndoManager().beginNewTransaction ("Insert plugin");
                    listPtr->insertPlugin (p, insertIndex(), nullptr);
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

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
    }

    inline void showAddPluginMenu (te::Track& track, juce::Component* target, std::function<void()> onAdded = {})
    {
        te::Track::Ptr t (&track);
        showAddPluginMenu (track.edit, track.pluginList, [t] { return t ? insertIndexFor (*t) : 0; }, target, std::move (onAdded));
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
        te::Plugin::Ptr ptr (&p);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [ptr, onChange] (int r)
        {
            if (ptr == nullptr) return;
            if (r == 1) ptr->showWindowExplicitly();
            if (r == 2) ptr->setEnabled (! ptr->isEnabled());
            if (r == 3) { ptr->edit.getUndoManager().beginNewTransaction ("Remove plugin"); ptr->deleteFromParent(); }
            if (r != 0 && onChange) onChange();
        });
    }
}

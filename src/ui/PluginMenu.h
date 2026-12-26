#pragma once

#include <JuceHeader.h>
#include "../plugins/PluginUI.h"
#include "../fx/FxCore.h"
#include "../model/Bypass.h"

#include "../plugins/Sandbox.h"
#include "desk/DeskLook.h"

namespace te = tracktion;

namespace tonkori::ui
{
    /** User inserts on a track = everything before the track's volume/pan and meter. */
    inline juce::Array<te::Plugin*> userPlugins (te::Track& t)
    {
        juce::Array<te::Plugin*> r;
        for (auto* p : t.pluginList)
            if (dynamic_cast<te::VolumeAndPanPlugin*> (p) == nullptr && dynamic_cast<te::LevelMeterPlugin*> (p) == nullptr
                 && dynamic_cast<te::AuxSendPlugin*> (p) == nullptr && dynamic_cast<te::AuxReturnPlugin*> (p) == nullptr
                 && dynamic_cast<te::FreezePointPlugin*> (p) == nullptr)            // a frozen track's freeze point is the engine's
                r.add (p);
        return r;
    }

    //==============================================================================
    // Plug-in windows: the control that opens one closes it again.
    // Closing hides the window and keeps the plug-in's editor alive, as Logic and Pyramix do:
    // reopening is instant, the editor keeps its own state (page, zoom, scroll), and the editor
    // is never torn down and rebuilt while audio runs (a blank window on reopen, with some
    // plug-ins). It is destroyed when the plug-in is removed or the session closes.

    inline bool pluginWindowShowing (const te::Plugin& p)
    {
        return p.windowState != nullptr && p.windowState->isWindowShowing();
    }

    inline bool keepPluginEditors (te::Engine& e)
    {
        return ! e.getPropertyStorage().getPropertiesFile().getBoolValue ("tkPluginWindowsDestroyOnClose", false);
    }

    inline void hidePluginWindow (te::Plugin& p)
    {
        if (p.windowState == nullptr || p.windowState->pluginWindow == nullptr) return;
        tonkori::safety::note ("Close plug-in window: " + p.getName());
        if (keepPluginEditors (p.edit.engine))
            p.windowState->pluginWindow->setVisible (false);
        else
            p.windowState->closeWindowExplicitly();
    }

    inline void showPluginWindow (te::Plugin& p)
    {
        tonkori::safety::note ("Open plug-in window: " + p.getName());
        p.showWindowExplicitly();
    }

    /** Shows the window, or hides it if it is showing (a minimised one comes back instead). */
    inline void togglePluginWindow (te::Plugin& p)
    {
        if (p.windowState != nullptr && p.windowState->pluginWindow != nullptr)
            if (auto* rw = dynamic_cast<juce::ResizableWindow*> (p.windowState->pluginWindow.get()))
                if (rw->isVisible() && rw->isMinimised()) { rw->setMinimised (false); rw->toFront (true); return; }
        if (pluginWindowShowing (p)) hidePluginWindow (p);
        else showPluginWindow (p);
    }

    /** Tears the editor down and builds it again (a plug-in that drew nothing, or misdrew). */
    inline void reloadPluginWindow (te::Plugin& p)
    {
        if (p.windowState == nullptr) return;
        tonkori::safety::note ("Reload plug-in window: " + p.getName());
        p.windowState->hideWindowForShutdown();
        // (a weak reference: a strong one would keep the plug-in past its session if the session closed meanwhile)
        juce::Timer::callAfterDelay (120, [ref = te::Selectable::WeakRef (&p)]
        {
            if (auto* plugin = dynamic_cast<te::Plugin*> (ref.get()))
                if (plugin->windowState != nullptr) plugin->showWindowExplicitly();
        });
    }

    inline void toggleBypass (te::Plugin& p)
    {
        tonkori::bypass::toggle (p);                                  // Build 71: the one switch the window shares
        tonkori::safety::note ((tonkori::bypass::isBypassed (p) ? "Bypass " : "Enable ") + p.getName());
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
            const auto end = std::min (sorted.size(), i + perMenu);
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

        // a plug-in that crashed before asks first; if the answer is yes, the same insert runs again
        auto insertEntry = std::make_shared<std::function<void (const tp::Entry&)>>();
        *insertEntry = [targetNow, insertIndex, onAdded, weakSelf = std::weak_ptr<std::function<void (const tp::Entry&)>> (insertEntry)] (const tp::Entry& e)
        {
            auto [ed, list] = targetNow();
            if (list == nullptr || ! roomIn (*list)) return;
            auto retry = [self = weakSelf.lock(), key = e.key]
            {
                if (self != nullptr)
                    if (auto* s = tp::Service::get()) if (auto* x = s->find (key)) (*self) (*x);
            };
            if (auto* s = tp::Service::get())
                if (s->insert (*ed, *list, insertIndex(), e, retry) != nullptr && onAdded) onAdded();
        };
        std::function<void (const tp::Entry&)> insertFn = [insertEntry] (const tp::Entry& e) { (*insertEntry) (e); };
        juce::PopupMenu m;
        m.addItem ("Search Plug-ins...", [insertFn] { tp::ui::showSearch (false, insertFn); });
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
                addEntries (m, recent, insertFn, true);
                m.addSeparator();
            }

            // favourites
            std::vector<const tp::Entry*> favs;
            for (auto& e : service->entries())
                if (e.favourite && ! e.hidden && e.kind != tp::Kind::instrument) favs.push_back (&e);
            juce::PopupMenu favMenu;
            if (favs.empty()) favMenu.addItem ("Right-click any plug-in in Search or the Manager to add it", false, false, nullptr);
            else addEntries (favMenu, favs, insertFn, true);
            m.addSubMenu (juce::String::charToString (0x2605) + " Favourites", favMenu);
            m.addSeparator();

            // categories
            for (auto& [category, entries] : service->byCategory (tp::Kind::effect))
            {
                juce::PopupMenu sub;
                addEntries (sub, entries, insertFn, true);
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
                addEntries (sub, entries, insertFn, false);
                vendors.addSubMenu (vendor + "  (" + juce::String ((int) entries.size()) + ")", sub);
            }
            m.addSubMenu ("By Vendor", vendors);

            // instruments
            juce::PopupMenu inst;
            for (auto& [category, entries] : service->byCategory (tp::Kind::instrument))
            {
                juce::PopupMenu sub;
                addEntries (sub, entries, insertFn, true);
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
                const auto kind = fx.info.kind == tonkori::fx::Info::Kind::instrument ? tp::Kind::instrument
                                : fx.info.kind == tonkori::fx::Info::Kind::noteTool ? tp::Kind::midiEffect : tp::Kind::effect;
                byCategory[fx.info.category].addItem (fx.info.name, [targetNow, insertIndex, id, kind, onAdded]
                {
                    auto [ed, list] = targetNow();
                    if (list == nullptr || ! roomIn (*list)) return;
                    auto proc = tonkori::fx::create (id);
                    if (proc == nullptr) return;
                    juce::PluginDescription d;
                    proc->fillInPluginDescription (d);
                    if (auto p = ed->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
                    {
                        tonkori::safety::note ("Insert built-in " + d.name);
                        ed->getUndoManager().beginNewTransaction ("Insert " + d.name);
                        tonkori::plugins::placeInChain (*list, p, kind, insertIndex());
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
                    tonkori::safety::note ("Insert engine plug-in " + type);
                    ed->getUndoManager().beginNewTransaction ("Insert plugin");
                    list->insertPlugin (p, insertIndex(), nullptr);
                    p->showWindowExplicitly();
                    if (onAdded) onAdded();
                }
            });
        }
        builtIn.addSubMenu ("Engine classics", classic);
        // Build 52: an outboard unit in the chain, its round trip compensated
        builtIn.addItem ("Hardware Insert", [targetNow, insertIndex, onAdded]
        {
            auto [ed, list] = targetNow();
            if (list == nullptr || ! roomIn (*list)) return;
            if (auto p = ed->getPluginCache().createNewPlugin (te::InsertPlugin::xmlTypeName, {}))
            {
                tonkori::safety::note ("Insert hardware insert");
                ed->getUndoManager().beginNewTransaction ("Hardware insert");
                list->insertPlugin (p, insertIndex(), nullptr);
                p->showWindowExplicitly();
                if (onAdded) onAdded();
            }
        });
        m.addSubMenu ("Tonkori Built-in", builtIn);
        m.addSeparator();
        m.addItem ("Plug-in Manager...", [] { tp::ui::showManager(); });
        m.addItem ("Scan for New Plug-ins...", [] { tp::ui::showScanWindow (tp::Service::ScanMode::newOnly); });

        tonkori::safety::note ("Insert menu opened");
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

    //==============================================================================
    /** One insert, as a slot (mixer strip) or a chip (track header): the dot bypasses, the name
        opens the editor and closes it again; right-click for the rest. A lit edge means its
        window is open; a hollow dot, bypassed. Command-click the name also bypasses. */
    class InsertSlot : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit InsertSlot (te::Plugin& p, bool compactChip = false) : plugin (&p), chip (compactChip)
        {
            setWantsKeyboardFocus (false);
            setRepaintsOnMouseActivity (true);
            setComponentID ("insert." + p.getName());
            setTooltip (p.getName() + ": click opens or closes its window; the dot (or Command-click) bypasses; right-click for more");
            remember();
        }

        std::function<void (InsertSlot&)> onRightClick;
        std::function<void()> onChanged;
        te::Plugin* getPlugin() const { return plugin.get(); }

        /** Repaints if the plug-in's state changed (called from the owner's timer). */
        void update()
        {
            if (plugin == nullptr) return;
            const float cpuNow = (float) plugin->getCpuUsage();
            if (! tonkori::bypass::isBypassed (*plugin) != enabled || pluginWindowShowing (*plugin) != showing || slotName (*plugin) != name
                 || plugin->isFrozen() != frozen || std::abs (cpuNow - cpu) > 0.003f || dryWetNow() != dryWet)
            {
                remember();
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            if (getProperties()["deskLook"])
            {
                // the mixer's insert well (Build 67): the name, grey when bypassed or frozen; lit along its top while
                // its window is open
                const auto& p = desk::current();
                const auto label = (frozen ? name + " (frozen)" : name) + dryWetText();
                desk::paintInsert (g, getLocalBounds().toFloat(), label, enabled && ! frozen, false, p);
                if (showing)
                {
                    const desk::Pixels px (g);
                    px.hline (g, 3.0f, (float) getWidth() - 3.0f, 0.0f, desk::wellInk (p));
                }
                return;
            }
            namespace c = tonkori::ui::colours;
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const float radius = std::min (4.0f, r.getHeight() * 0.5f);
            const bool crashed = name.endsWith ("(crashed)") || name.endsWith ("(missing)");
            auto dot = dotArea().toFloat();
            const float d = std::min (dot.getHeight(), dot.getWidth()) * (chip ? 0.42f : 0.46f);
            auto circle = juce::Rectangle<float> (d, d).withCentre (dot.getCentre());
            if (relief::on())
            {
                // In circuit: a module standing in its bay, its pilot lamp lit. Bypassed or frozen:
                // the bay with the module sunk back and the lamp dark.
                r = getLocalBounds().toFloat().reduced (0.5f, 0.5f).withTrimmedBottom (1.5f);
                const bool in = enabled && ! frozen;
                const auto plate = relief::controlFill (c::panelHi);
                if (in) relief::raised (g, r, radius, isMouseOver() ? relief::turn (plate, 0.7f) : plate);
                else    relief::well (g, r, radius, c::bg.interpolatedWith (juce::Colours::black, c::lightTheme ? 0.03f : 0.18f));
                if (showing)
                {
                    g.setColour (c::lightEdge.withMultipliedAlpha (1.6f));
                    g.fillRect (r.getX() + radius, r.getY(), r.getWidth() - 2.0f * radius, 1.5f);   // its window is open: lit along the top
                }
                circle = circle.withSizeKeepingCentre (d * 0.78f, d * 0.78f).translated (0.0f, -0.5f);
                relief::lamp (g, circle, crashed ? c::record : c::play, in || crashed);
            }
            else
            {
                g.setColour (enabled ? c::accent.withAlpha (isMouseOver() ? 0.30f : 0.20f) : c::panelHi.withAlpha (isMouseOver() ? 1.0f : 0.8f));
                g.fillRoundedRectangle (r, radius);
                if (showing)
                {
                    g.setColour (c::lightEdge);
                    g.drawRoundedRectangle (r, radius, 1.2f);
                    g.fillRect (r.getX() + radius, r.getY(), r.getWidth() - 2.0f * radius, 2.0f);       // its window is open: lit along the top
                }
                if (enabled) { g.setColour (crashed ? c::record : c::text.withAlpha (0.85f)); g.fillEllipse (circle); }
                else         { g.setColour (c::textFaint); g.drawEllipse (circle, 1.2f); }
            }

            const auto ink = crashed ? c::record : (enabled && ! frozen ? c::text : c::textFaint);
            g.setColour (ink);
            g.setFont (tonkori::ui::font (chip ? 10.5f : 11.0f, enabled && ! frozen));
            auto text = getLocalBounds().withTrimmedLeft (dotArea().getRight()).withTrimmedRight (4).withTrimmedBottom (relief::on() ? 1 : 0);
            if (emblem != nullptr)
            {
                // a built-in's own emblem before its name, in the name's colour
                const auto e = emblemArea();
                emblem (g, e, ink);
                text.setLeft (juce::roundToInt (e.getRight()) + 4);
                g.setColour (ink);
            }
            if (dryWet < 0.995f)
            {
                // Dry/Wet below 100%: its percentage at the slot's right end, so the blend is seen from the mixer
                const auto pct = juce::String (juce::roundToInt (dryWet * 100.0f)) + "%";
                g.setFont (tonkori::ui::font (chip ? 10.0f : 10.5f));
                const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), pct)) + 4;
                g.setColour (ink.withMultipliedAlpha (0.8f));
                g.drawText (pct, text.removeFromRight (w), juce::Justification::centredRight, false);
                g.setColour (ink);
                g.setFont (tonkori::ui::font (chip ? 10.5f : 11.0f, enabled && ! frozen));
            }
            g.drawFittedText (frozen ? name + " (frozen)" : name, text, juce::Justification::centredLeft, 1, 0.72f);     // long plug-in names squeeze before they cut

            // its share of the audio deadline, as a line along the foot: full width at 25 %
            if (cpu > 0.002f && ! frozen)
            {
                const float w = juce::jlimit (1.0f, r.getWidth() - 2.0f * radius, (r.getWidth() - 2.0f * radius) * cpu / 0.25f);
                g.setColour (cpu > 0.25f ? c::record : (cpu > 0.10f ? c::warn : c::textDim.withAlpha (0.7f)));
                g.fillRect (r.getX() + radius, r.getBottom() - 2.5f, w, 1.5f);
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (plugin == nullptr || ! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown()) return;
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick (*this); return; }
            click (dotArea().contains (e.getPosition()) || e.mods.isCommandDown());
        }

        /** A click: on the dot (or with Command) bypasses, on the name opens or closes the window. */
        void click (bool bypass)
        {
            if (plugin == nullptr) return;
            te::Plugin::Ptr keep (plugin.get());
            if (bypass) toggleBypass (*keep);
            else togglePluginWindow (*keep);
            update();
            if (onChanged) onChanged();
        }

        bool isChip() const { return chip; }

        /** Where a built-in's emblem is drawn, between the dot and the name; empty when it has none. */
        juce::Rectangle<float> emblemArea() const
        {
            if (emblem == nullptr) return {};
            const float s = juce::jlimit (10.0f, 14.0f, (float) getHeight() * 0.66f);
            const auto text = getLocalBounds().withTrimmedLeft (dotArea().getRight()).withTrimmedBottom (relief::on() ? 1 : 0);
            return juce::Rectangle<float> (s, s).withCentre ({ (float) text.getX() + 1.0f + s * 0.5f, text.toFloat().getCentreY() });
        }

    private:
        te::Plugin::Ptr plugin;
        bool chip = false, enabled = true, showing = false, frozen = false;
        float cpu = 0.0f, dryWet = 1.0f;

        /** The effect's Dry/Wet now (1 when it has none). */
        float dryWetNow() const
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get()); ext != nullptr && ext->hasDryWet() && ext->dryWetMix != nullptr)
                return ext->dryWetMix->getCurrentValue();
            return 1.0f;
        }
        juce::String dryWetText() const
        {
            return dryWet < 0.995f ? "  " + juce::String (juce::roundToInt (dryWet * 100.0f)) + "%" : juce::String();
        }

    public:
        /** The Dry/Wet the slot shows (for the robot). */
        float shownDryWet() const { return dryWet; }

    private:
        juce::String name;
        void (*emblem) (juce::Graphics&, juce::Rectangle<float>, juce::Colour) = nullptr;

        juce::Rectangle<int> dotArea() const
        {
            if (getProperties()["deskLook"]) return {};            // the mixer's well has no dot: Command-click bypasses
            return getLocalBounds().removeFromLeft (std::max (12, getHeight()));
        }

        void remember()
        {
            dryWet = dryWetNow();
            enabled = ! tonkori::bypass::isBypassed (*plugin);
            showing = pluginWindowShowing (*plugin);
            name = slotName (*plugin);
            emblem = nullptr;
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get()))
                if (auto* info = tonkori::fx::builtInInfo (ext->desc.fileOrIdentifier)) emblem = info->emblem;
            frozen = plugin->isFrozen();
            cpu = (float) plugin->getCpuUsage();
            setTooltip (plugin->getName() + (frozen ? juce::String (" (frozen with its track)") : "  " + (cpu < 0.1f ? juce::String (cpu * 100.0f, 1) : juce::String (juce::roundToInt (cpu * 100.0f))) + " % of the audio time")
                        + ": click opens or closes its window; the dot (or Command-click) bypasses; right-click for more");
        }
    };

    /** Every insert of a chain in one menu: an item opens or closes that plug-in's window (ticked
        while open); a submenu bypasses; then Add. For places too small to show the slots. */
    inline void showInsertListMenu (juce::Array<te::Plugin*> plugins, juce::Component* target, std::function<void()> add, std::function<void()> changed = {})
    {
        // a robot waiting for the add menu takes this list's "Add plug-in…" at once (the same call the item makes)
        if (insertMenuHook()) { if (add) add(); return; }

        juce::PopupMenu m, bypass;
        juce::Array<te::Plugin::Ptr> keep;
        for (int i = 0; i < plugins.size(); ++i)
        {
            keep.add (plugins[i]);
            m.addItem (100 + i, slotName (*plugins[i]), true, pluginWindowShowing (*plugins[i]));
            bypass.addItem (200 + i, plugins[i]->getName(), true, tonkori::bypass::isBypassed (*plugins[i]));
        }
        if (! plugins.isEmpty()) { m.addSubMenu ("Bypass", bypass); m.addSeparator(); }
        m.addItem (1, "Add plug-in" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [keep, add, changed] (int r)
        {
            if (r == 0) return;
            if (r == 1) { if (add) add(); return; }
            const int i = r >= 200 ? r - 200 : r - 100;
            if (! juce::isPositiveAndBelow (i, keep.size()) || keep[i]->getOwnerList() == nullptr) return;
            if (r >= 200) toggleBypass (*keep[i]); else togglePluginWindow (*keep[i]);
            if (changed) changed();
        });
    }

    using tonkori::sandbox::runsInOwnProcess;
    using tonkori::sandbox::canRunInOwnProcess;
    using tonkori::sandbox::setOwnProcess;

    inline void showPluginSlotMenu (te::Plugin& p, juce::Component* target, std::function<void()> onChange = {})
    {
        juce::PopupMenu m;
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p); ext != nullptr && ext->getAudioPluginInstance() == nullptr)
            m.addItem (-1, "Not loaded: " + (ext->getLoadError().isNotEmpty() ? ext->getLoadError() : juce::String ("plug-in not found on this Mac")), false, false);
        m.addItem (1, pluginWindowShowing (p) ? "Close editor" : "Open editor");
        m.addItem (4, "Reload editor (if it shows nothing)", p.windowState != nullptr);
        m.addItem (2, "Bypass", true, tonkori::bypass::isBypassed (p));
        if (canRunInOwnProcess (p))
        {
            m.addSeparator();
            m.addItem (5, "Run in its own process (a crash leaves Tonkori playing)", true, runsInOwnProcess (p));
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
                if (auto* r = dynamic_cast<tonkori::sandbox::RemoteInstance*> (ext->getAudioPluginInstance()); r != nullptr && r->hasStopped())
                    m.addItem (6, "Restart it (" + r->howItStopped() + ")");
        }
        m.addSeparator();
        m.addItem (3, "Remove");
        // weakly: chosen after the menu closes, when the plug-in or the session may be gone
        const te::Selectable::WeakRef weakPlugin (&p), weakEdit (&p.edit);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [weakPlugin, weakEdit, onChange] (int r)
        {
            auto* plugin = dynamic_cast<te::Plugin*> (weakPlugin.get());
            if (r == 0 || plugin == nullptr || weakEdit.get() == nullptr) return;
            te::Plugin::Ptr ptr (plugin);
            if (r == 1) togglePluginWindow (*ptr);
            if (r == 4) reloadPluginWindow (*ptr);
            if (r == 2) toggleBypass (*ptr);
            if (r == 3) { tonkori::safety::note ("Remove plug-in " + ptr->getName()); ptr->edit.getUndoManager().beginNewTransaction ("Remove plugin"); ptr->deleteFromParent(); }
            if (r == 5)
            {
                const bool own = ! runsInOwnProcess (*ptr);
                ptr->edit.getUndoManager().beginNewTransaction (own ? "Run " + ptr->getName() + " in its own process" : "Run " + ptr->getName() + " inside Tonkori");
                setOwnProcess (*ptr, own);
            }
            if (r == 6)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (ptr.get()))
                    if (auto* rem = dynamic_cast<tonkori::sandbox::RemoteInstance*> (ext->getAudioPluginInstance())) { rem->restart(); ptr->edit.restartPlayback(); }
            if (onChange) onChange();
        });
    }
}

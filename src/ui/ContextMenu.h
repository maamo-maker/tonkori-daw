#pragma once

#include <JuceHeader.h>

/*  Right-click menus, everywhere: each is shown through here with the name of the surface it belongs to (a clip, a
    track header, a mixer strip, a note, the lane under the notes ...). The robot sets the hook to look at a menu
    instead of showing it, and to choose an item from it as a person would. */

namespace tonkori::ui
{
    struct ShownMenu
    {
        juce::String surface;
        juce::PopupMenu menu;
        std::function<void (int)> done;         // for menus whose items answer by number
    };

    /** While set, menus go here instead of on screen. */
    inline std::function<void (ShownMenu&)>& contextMenuHook()
    {
        static std::function<void (ShownMenu&)> hook;
        return hook;
    }

    /** Shows a menu (or hands it to the hook). */
    inline void showMenu (const juce::String& surface, juce::PopupMenu m, const juce::PopupMenu::Options& options,
                          std::function<void (int)> done = {})
    {
        if (auto& hook = contextMenuHook())
        {
            ShownMenu s { surface, m, std::move (done) };
            hook (s);
            return;
        }
        if (done) m.showMenuAsync (options, std::move (done));
        else      m.showMenuAsync (options);
    }

    /** An item by its path of texts (submenus, then the item; each matched by how it starts). */
    inline const juce::PopupMenu::Item* findItem (const juce::PopupMenu& m, juce::StringArray path)
    {
        if (path.isEmpty()) return nullptr;
        const auto first = path[0];
        path.remove (0);
        for (juce::PopupMenu::MenuItemIterator it (m, false); it.next();)
        {
            auto& item = it.getItem();
            if (item.isSectionHeader || item.isSeparator || ! item.text.startsWith (first)) continue;
            if (path.isEmpty()) return &item;
            if (item.subMenu != nullptr) if (auto* found = findItem (*item.subMenu, path)) return found;
        }
        return nullptr;
    }

    /** Every item's text, submenus as "Sub > Item", for a report. */
    inline juce::StringArray itemTexts (const juce::PopupMenu& m, const juce::String& prefix = {})
    {
        juce::StringArray out;
        for (juce::PopupMenu::MenuItemIterator it (m, false); it.next();)
        {
            auto& item = it.getItem();
            if (item.isSectionHeader || item.isSeparator || item.text.isEmpty()) continue;
            if (item.subMenu != nullptr) out.addArray (itemTexts (*item.subMenu, prefix + item.text + " > "));
            else out.add (prefix + item.text);
        }
        return out;
    }

    /** Chooses an item as a click would: its action, or the menu's answer with its number. False if it is not
        there or not enabled. */
    inline bool choose (const ShownMenu& s, juce::StringArray path)
    {
        auto* item = findItem (s.menu, path);
        if (item == nullptr || ! item->isEnabled) return false;
        if (item->customCallback != nullptr && ! item->customCallback->menuItemTriggered()) return true;
        if (item->action) item->action();
        else if (item->commandManager != nullptr) item->commandManager->invokeDirectly (item->itemID, true);
        if (s.done) s.done (item->itemID);
        return true;
    }
}

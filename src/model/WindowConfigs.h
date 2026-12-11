#pragma once

#include <JuceHeader.h>
#include <vector>

/*  Window configurations (Build 52; Pro Tools' Window Configurations, Cubase's Workspaces): which windows are open,
    where, and whether the inspector and the mixer show, stored under a number and a name and recalled with one
    command. They are kept with the app's settings, so they hold for every session; ten slots.

    This file is the model: a configuration, the list, and its saved form. src/MainWindowConfigs.inc reads the
    windows and puts them back. */

namespace tonkori::windowconfigs
{
    constexpr int slots = 10;
    inline const juce::Identifier listType ("TKWINDOWCONFIGS"), configType ("TKWINDOWCONFIG"), windowType ("WINDOW");

    struct WindowState
    {
        juce::String name;                  // the window's title, which is also how it is found
        juce::Rectangle<int> bounds;
        bool operator== (const WindowState& o) const { return name == o.name && bounds == o.bounds; }
    };

    struct Config
    {
        int slot = 0;                       // 1 to 10
        juce::String name;
        bool inspector = true, mixer = false;
        juce::Rectangle<int> mainBounds;    // empty: the main window is left where it is
        std::vector<WindowState> windows;   // the tool windows open in it; any other tool window closes on recall

        bool has (const juce::String& windowName) const
        {
            for (auto& w : windows) if (w.name == windowName) return true;
            return false;
        }
        bool operator== (const Config& o) const
        {
            return slot == o.slot && name == o.name && inspector == o.inspector && mixer == o.mixer && mainBounds == o.mainBounds && windows == o.windows;
        }
    };

    inline juce::ValueTree toState (const Config& c)
    {
        juce::ValueTree v (configType);
        v.setProperty ("slot", c.slot, nullptr);
        v.setProperty ("name", c.name, nullptr);
        v.setProperty ("inspector", c.inspector, nullptr);
        v.setProperty ("mixer", c.mixer, nullptr);
        if (! c.mainBounds.isEmpty()) v.setProperty ("main", c.mainBounds.toString(), nullptr);
        for (auto& w : c.windows)
        {
            juce::ValueTree wv (windowType);
            wv.setProperty ("name", w.name, nullptr);
            wv.setProperty ("bounds", w.bounds.toString(), nullptr);
            v.appendChild (wv, nullptr);
        }
        return v;
    }

    inline Config fromState (const juce::ValueTree& v)
    {
        Config c;
        c.slot = (int) v["slot"];
        c.name = v["name"].toString();
        c.inspector = (bool) v.getProperty ("inspector", true);
        c.mixer = (bool) v.getProperty ("mixer", false);
        if (v.hasProperty ("main")) c.mainBounds = juce::Rectangle<int>::fromString (v["main"].toString());
        for (const auto& wv : v)
            if (wv.hasType (windowType)) c.windows.push_back ({ wv["name"].toString(), juce::Rectangle<int>::fromString (wv["bounds"].toString()) });
        return c;
    }

    /** The stored configurations, by slot. */
    struct List
    {
        std::vector<Config> configs;

        const Config* find (int slot) const
        {
            for (auto& c : configs) if (c.slot == slot) return &c;
            return nullptr;
        }

        /** Stores (or replaces) a configuration in its slot; a name left empty becomes "Configuration N". */
        bool store (Config c)
        {
            if (c.slot < 1 || c.slot > slots) return false;
            if (c.name.trim().isEmpty()) c.name = "Configuration " + juce::String (c.slot);
            for (auto& x : configs) if (x.slot == c.slot) { x = std::move (c); return true; }
            configs.push_back (std::move (c));
            std::sort (configs.begin(), configs.end(), [] (const Config& a, const Config& b) { return a.slot < b.slot; });
            return true;
        }

        bool remove (int slot)
        {
            const auto n = configs.size();
            configs.erase (std::remove_if (configs.begin(), configs.end(), [slot] (const Config& c) { return c.slot == slot; }), configs.end());
            return configs.size() != n;
        }

        juce::String toXmlString() const
        {
            juce::ValueTree v (listType);
            for (auto& c : configs) v.appendChild (toState (c), nullptr);
            return v.toXmlString (juce::XmlElement::TextFormat().singleLine());
        }

        static List fromXmlString (const juce::String& s)
        {
            List l;
            const auto v = juce::ValueTree::fromXml (s);
            if (v.hasType (listType))
                for (const auto& c : v)
                    if (c.hasType (configType))
                        if (auto cfg = fromState (c); cfg.slot >= 1 && cfg.slot <= slots) l.store (std::move (cfg));
            return l;
        }
    };

    /** A window's place on a screen that may have changed since it was stored: moved to keep at least 80 by 40 of it
        on the nearest display's area, and no larger than that area. */
    inline juce::Rectangle<int> onScreen (juce::Rectangle<int> r, juce::Rectangle<int> display)
    {
        if (r.isEmpty() || display.isEmpty()) return r;
        r.setSize (std::min (r.getWidth(), display.getWidth()), std::min (r.getHeight(), display.getHeight()));
        if (r.getX() > display.getRight() - 80) r.setX (display.getRight() - r.getWidth());
        if (r.getRight() < display.getX() + 80) r.setX (display.getX());
        if (r.getY() > display.getBottom() - 40) r.setY (display.getBottom() - r.getHeight());
        if (r.getY() < display.getY()) r.setY (display.getY());
        return r;
    }
}

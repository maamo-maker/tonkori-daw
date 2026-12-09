#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>

/** Which shortcuts macOS's menu bar may take for itself, and what a plug-in's window does with the rest.

    macOS offers a key to the menu bar before the text box that has the keyboard sees it, when that key is one of
    the "special" ones: an arrow, Home, End, Return, Esc. With "Nudge Left" on the left arrow, the caret in the name
    box of a Save dialog never moved: the menu bar nudged instead. Tonkori's own windows were never affected (they
    take every key before the menu bar does); a system dialog's text box and a plug-in's own text field were.

    So those keys, pressed without Command or Ctrl, are not handed to the menu bar. They still run their commands
    in every Tonkori window, which listens for them itself. */
namespace tonkori::keys
{
    /** A key a text box needs for itself: the arrows, Home, End, Page Up and Down, Return, Tab, Esc, Delete. */
    inline bool isTextEditingKey (const juce::KeyPress& k)
    {
        using K = juce::KeyPress;
        for (const int code : { K::leftKey, K::rightKey, K::upKey, K::downKey, K::homeKey, K::endKey, K::pageUpKey, K::pageDownKey,
                                K::returnKey, K::tabKey, K::escapeKey, K::backspaceKey, K::deleteKey })
            if (k.getKeyCode() == code) return true;
        return false;
    }

    /** Whether a shortcut may become one of the menu bar's own keys: anything held with Command or Ctrl, and any key a
        text box does not need (a letter, a digit, Space and a function key reach a text box before the menu bar does). */
    inline bool menuBarMayTake (const juce::KeyPress& k)
    {
        if (! k.isValid()) return true;
        const auto mods = k.getModifiers();
        return mods.isCommandDown() || mods.isCtrlDown() || ! isTextEditingKey (k);
    }

    /** The DAW's key mappings, set by the main component while it lives. */
    inline juce::KeyListener*& appShortcuts() { static juce::KeyListener* k = nullptr; return k; }

    /** For the tests only: says whether the host has the keyboard in a plug-in's window, instead of asking the window. */
    inline std::optional<bool>& hostHasKeyboardForTests() { static std::optional<bool> f; return f; }

    /** What a plug-in's window does with the keys the menu bar no longer takes: while the keyboard is with Tonkori's own
        part of the window (its frame, a Tonkori processor's panel) they run their commands, as they did through the menu
        bar; once the plug-in's own view has the keyboard (you clicked into it, you are typing in its text field) they
        are the plug-in's, and Tonkori leaves them alone. Every other key is still the menu bar's, as before. */
    struct PluginWindowKeys final : juce::KeyListener
    {
        bool keyPressed (const juce::KeyPress& k, juce::Component* from) override
        {
            auto* keys = appShortcuts();
            if (keys == nullptr || menuBarMayTake (k)) return false;
            bool hostHasKeyboard = false;
            if (hostHasKeyboardForTests()) hostHasKeyboard = *hostHasKeyboardForTests();
            else if (from != nullptr)
                if (auto* top = from->getTopLevelComponent()) hostHasKeyboard = top->hasKeyboardFocus (true);
            return hostHasKeyboard && keys->keyPressed (k, from);
        }

        static PluginWindowKeys& instance() { static PluginWindowKeys k; return k; }
    };
}

# The Plug-ins menu

The Plug-ins menu puts plug-ins on tracks and looks after the library: what is installed, what is a favourite, and what failed to load. How plug-ins behave in the session is in [Plug-ins](#plugins). Tonkori's own are described one by one in the chapters that follow the menus.

<figure class="wide" data-shot="win-menu-plug-ins"><figcaption>The Plug-ins menu.</figcaption></figure>

<div data-ref="keyset"></div>

## Insert

### {{Plug-ins > Insert Plug-in...}}

<figure data-shot="ask-insert-plug-in"><figcaption>Insert Plug-in: type part of a name, and press Return.</figcaption></figure>

Opens the search window for the selected track, or the first track if none is selected. Type part of a name, a maker or a category. Move with the arrow keys; Return inserts, before the fader; [[Esc]] closes. Right-click a result to make it a favourite or to change its category.

A plug-in that crashed before asks first, and says when it crashed.

### {{Plug-ins > Insert Favourite on Selected Track}}

Your favourites, each with its maker, straight onto the selected track. Mark a favourite by right-clicking it in the search or the Manager.

### {{Plug-ins > Insert Recent on Selected Track}}

The effects you used last, the same way.

## The library

### {{Plug-ins > Plug-in Manager...}}

Opens the list of every plug-in found on this Mac.

<figure class="wide" data-shot="win-plug-in-manager"><figcaption>The Plug-in Manager.</figcaption></figure>

| Control | What it does |
|---|---|
| Search | By name, vendor or category |
| Filter | All plug-ins, Effects, Instruments, Favourites, Hidden, Failed to scan |
| Prefer VST3 / Prefer AU | Which copy is used when a plug-in is installed as both |

Right-click a plug-in to add it to the favourites, hide it from the menus, give it another category, choose which of its formats to use, or show it in the Finder.

**What the list does for you.** The AU and VST3 copies of a plug-in are one entry. When several versions are installed, only the newest is shown. Mono and stereo variants are one entry. Each entry has one clear category. Categories you choose are kept through every scan.

## Scanning

Each plug-in is opened by a separate helper, so one that crashes or hangs while being scanned cannot take Tonkori down. You can keep working during a scan.

### {{Plug-ins > Scan for New Plug-ins...}}

Checks only what was installed since the last scan. The window shows the plug-in being checked, how many are done, and a list of failures.

### {{Plug-ins > Rescan All Plug-ins...}}

Checks every AU and VST3 again, including those that failed. With a large collection this takes several minutes, so it asks first.

### {{Plug-ins > Retry Failed Plug-ins...}}

Checks only the ones that failed: after you update one, or authorise it.

### {{Plug-ins > When a Plug-in Is Both AU and VST3, Use}}

<figure data-shot="win-menu-plug-ins--when-a-plug-in-is-both-au-and-vst3-use"><figcaption>Plug-ins › When a Plug-in Is Both AU and VST3, Use.</figcaption></figure>

VST3 or Audio Unit. VST3 is the default, because ARA editors such as Melodyne need it. One plug-in can be set differently in the Manager.

The last line of the menu counts the plug-ins in the library, and those that failed to scan.

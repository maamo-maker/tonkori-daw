# Plug-ins

Tonkori hosts Audio Units and VST3 plug-ins, and brings 58 processors of its own. This chapter is about the library and the slot. The [next part](#processors) describes everything that is built in.

## The scan

On its first launch the app scans every AU and VST3 on the Mac. Each plug-in is opened, prepared and run for one block by a separate helper process, the way Logic validates Audio Units. A plug-in that crashes or hangs is listed as failed and takes nothing down. New installs are noticed at each launch.

## One entry per plug-in

- AU and VST3 copies are merged into one entry. VST3 is used by default, because Melodyne's ARA mode needs it. Switch per plug-in, or for all of them with {{Plug-ins > When a Plug-in Is Both AU and VST3, Use}}.
- When several versions are installed, only the newest is shown.
- Mono and stereo pairs of the same plug-in become one entry.

**Categories** are plain: EQ, Dynamics, Reverb, Delay & Echo, Modulation, Saturation & Colour, Filter, Pitch & Tuning, Stereo & Space, Channel Strip & Console, Amp & Pedal, Restoration, Mastering, Metering & Analysis, Creative & Multi-FX, Utility. Instruments are Synth, Sampler, Drums & Beats, Piano & Keys, Guitar & Strings, Winds & Brass, Orchestra.

Right-click any plug-in to change its category, mark it a favourite or hide it.

## Insert a plug-in

| From | Do this |
|---|---|
| The mixer or a track header | Click **+** in an insert slot. The menu offers Search, Recently used, Favourites, each category, By Vendor and Tonkori Built-in |
| The keyboard | {{Plug-ins > Insert Plug-in...}} [[Opt Cmd B]]. Type a few letters and press Return |
| The menu bar | {{Plug-ins > Insert Favourite on Selected Track}} or **Insert Recent** |

A track takes up to 48 plug-ins and the master 24. A full chain says so.

{{Track > New Instrument Track...}} picks an instrument the same way and routes your MIDI inputs to it.

## The Plug-in Manager

<figure class="wide" data-shot="win-plug-in-manager"><figcaption>The Plug-in Manager.</figcaption></figure>

{{Plug-ins > Plug-in Manager...}} lists everything with its vendor, category, formats, use count and status. It holds **Scan for New**, **Rescan All** and **Retry Failed**.

## Dry/Wet on every effect

Every effect on a track or bus has a **Dry/Wet** control, from 0 percent (the sound as it comes in) to 100 percent (the effect alone). This covers Tonkori's own effects and third-party plug-ins. Instruments have none.

- Set it with the knob in the bar above the effect's window. Double-click for 100 percent.
- Below 100 percent, the insert slot shows the percentage after the effect's name.
- The dry sound is delayed by exactly the effect's own delay, so the blend never goes out of phase, even with look-ahead effects.
- It can be automated. See [Automation](#automation).

## Bypass

A plug-in has one bypass. The switch in a Tonkori effect's window and the one on the console are the same switch, and it crossfades. Switching it is one undo step. Bypass keeps the effect in circuit, so its delay is kept and nothing shifts in time.

## 64-bit through plug-ins

The engine hands every Tonkori processor 64-bit audio, and does the same for any AU or VST3 that supports double precision. A plug-in that supports only 32-bit gets a 32-bit copy at its own input and output, so nothing else in the chain loses precision.

## A process of its own

Right-click an insert and choose **Run in its own process**. {{Settings > Audio}} can do this for every new plug-in.

If that plug-in crashes or hangs, only its helper goes. The session plays on, the insert lets the sound through, and **Restart** brings the plug-in back with its last settings. The plug-in's window belongs to its helper: it floats over Tonkori and passes on the keys it does not use, so [[Space]] still plays.

[When something goes wrong](#safety) describes what happens when a plug-in crashes inside the app.

## Presets

Every Tonkori plug-in's window names its preset, with an asterisk once a setting has moved.

- **<** and **>** step through the presets.
- **Find a Preset...** searches by name, category, description and technique.
- Save, rename and delete your own beside the factory set. Yours are kept in Application Support/Tonkori DAW/Presets.

There are 1,119 factory presets on 56 plug-ins. Each has a description and names the technique it rests on, and each is measured by the self-test against what it says. No preset is named after a person, a brand or a platform.

The preset categories are: Starting Points, Vocals, Drums, Bass, Guitars, Keys & Synths, Strings & Orchestral, Recording & Mics, Buses & Groups, Mix Bus, Mastering, Post & Dialogue, Broadcast & Delivery, Immersive, Creative, Test & Alignment, Utility.

## Chains

{{Track > Presets > Add Factory Chain...}} puts one of 56 [factory chains](#chains) on a track. {{Track > Presets > Save Track Preset...}} keeps a chain of your own.

## The top strip of a Tonkori processor

It is described in [Tonkori's own plug-ins](#processors--the-header). In short:

Every Tonkori processor has the same strip along its top.

| Control | What it does |
|---|---|
| Bypass | Stays in circuit, so its delay is kept |
| In and Out | Gain at the input and the output, each with on and off. An instrument has only Out: nothing comes in |
| Channels | Switches channels off. They pass through time-aligned |
| Five quick presets | Click to recall, Cmd-click to store |
| Presets | The factory set and your own |
| Reset | Back to the defaults |
| Scale | The window at 100 to 200 percent |

Tonkori processors are automated, saved in the session and delay-compensated. They can take a **key input** (a sidechain) from another track: the bar at the bottom of the window picks the track.

Controls that do nothing for the chosen model or mode are dimmed. Every control glides when moved, so nothing clicks or jumps.

## Missing plug-ins

{{File > Export > Missing Plug-ins Report...}} lists the plug-ins of this session that this Mac could not find.

## Try it

1. Select a track and press [[Opt Cmd B]]. Type "comp" and press Return.
2. Turn the Dry/Wet knob to 40 percent and look at the insert slot.
3. Click **Find a Preset...** and type "vocal".

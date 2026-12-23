# Appearance and settings

The app has eight colour schemes on one measure. Pick the one that suits the light you are working in. This manual wears the same eight: choose one in the bar at the top of this page, or click a card below.

## The eight schemes

{{Settings > Appearance}}, or {{View > Interface Colors}}, chooses the scheme. Each row there is drawn in its own colours, with its ten track colours and its measured text contrast, so you choose by looking. The change is immediate and is remembered.

<div data-ref="schemes"></div>

| Scheme | For | Track colours |
|---|---|---|
| Paper | Day | Terre, earth pigments |
| Concrete | Picture work: exact neutral greys, with no colour cast near video | Sable, two lightness steps |
| Glass | Day, cool | Ciel |
| Dusk | Evening | Terre |
| Larch | Evening, warm | Terre |
| Ink | Night | Terre |
| Slate | Dark by day | Ciel |
| Signal | High contrast | Vif |

### Auto

- **Auto: by the hour** uses Paper from 07:00, Dusk from 17:00 and Ink from 21:30. It checks every minute.
- **Auto: Paper / Ink** and **Auto: Glass / Slate** follow macOS light and dark mode.

### What every scheme is held to

Every scheme is tested in every build.

- Text reaches a contrast of 7 to 1. Quiet text reaches at least 4.6 to 1.
- Within a set of track colours, all ten have the same lightness, so no track shouts.
- Each track colour is clearly distinct from the others, and from the record colour.
- Vermilion means recording, the top 3 dB of a meter, and overs. Nothing else is vermilion.

## Type

Instrument Sans is used for the interface. Geist Mono, with tabular figures, is used for timecode and numbers. Both are bundled with the app, so it looks the same on every Mac. The score is set in Bravura.

## Measure

Every size comes from Le Corbusier's Modulor ladders.

| Part | Points |
|---|---|
| Track heights | 33, 53, 86, 140 |
| Track header | 226 |
| Inspector | 296 |
| Ruler | 53 |
| Status bar | 27 |
| Mixer, docked | 296 |

## Light, not boxes

- **The time selection** is a band of light with a lit edge.
- **Meters** are perforated. The dots light in the meter's zones (below −18, to −3, and above −3 dBFS) with an exact peak-hold line.
- **The skin light** along the top of the window is the master level as light.

## Relief

{{Settings > Appearance > Relief}} draws the interface in relief: one light from above, three heights, shadow joints and lit apertures. The mixer becomes plates with a scribble strip, a printed fader scale, lamp meters and a VU needle on the master. The Meter Bridge, the MIDI editor and the tool windows follow.

The same page sets the **surface material**.

## Motion

{{Settings > Appearance > Motion}} is **Smooth** by default. The playheads, the meters and the Meter Bridge move on the display's own refresh, zoom and page turns ease into place, and an over lamp has an afterglow. **Reduced** turns off the easing and the springs. Positions end up the same.

## Text size and zoom

{{Window > Text Size}} has four sizes for every window. [[Ctrl Opt =]] and [[Ctrl Opt -]] step through them. Settings also has an interface zoom.

## Listen Mode

<figure class="wide" data-shot="main-listen"><figcaption>Listen Mode, with the song playing.</figcaption></figure>

{{Window > Listen Mode}} [[Ctrl Opt L]] turns the screen dark, except for a horizon line, the shape of what has played, the playhead and the timecode. It is for listening without watching. The transport keys still work. [[Esc]] or a click returns.

## The Settings window

Every page is described in [Settings, page by page](#prefs).

<figure class="wide" data-shot="win-settings-appearance"><figcaption>Settings, Appearance.</figcaption></figure>

{{Tonkori DAW > Settings...}} [[Cmd ,]] has seven pages.

| Page | What it holds |
|---|---|
| Audio | The device, mono or paired inputs, conversion on import, a process of its own for new plug-ins |
| Latency & sync | What the driver reports, the loopback measurement, the recording offset, the video sync offset |
| Shortcuts | The four shortcut sets. Click any command's key to change it, or **+** to add a second key. **Reset this set** restores it |
| Editing & transport | How editing and the transport behave |
| Appearance | The scheme, Relief, the surface material, Motion |
| MIDI | MIDI devices |
| Library | The library folder that the Content Browser searches |

## Try it

1. Open {{View > Interface Colors}} and choose **Concrete**. Import a video and look at how the greys sit beside it.
2. Choose **Auto: by the hour**.
3. Press [[Ctrl Opt L]], then [[Space]], and listen.

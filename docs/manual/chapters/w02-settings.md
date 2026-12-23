# Settings, page by page

{{Tonkori DAW > Settings...}} [[Cmd ,]] opens one window with seven pages. Changes take effect at once. There is no OK button.

Settings belong to the app, on this Mac. What belongs to one song, such as its tempo and frame rate, is in [the Inspector](#inspector--the-session) with nothing selected.

## Audio

<figure class="wide" data-shot="win-settings-audio"><figcaption>Settings, Audio. (Photographed with a virtual sound card: yours will show your interface.)</figcaption></figure>

| Control | What it does |
|---|---|
| Audio device type | On a Mac, CoreAudio |
| Device | Your interface. It is used for both directions |
| Test | Plays a tone. Turn the monitors down first |
| Active output channels | Tick the outputs the app may use. Fewer is a little lighter |
| Active input channels | Tick the inputs. Each one ticked can be chosen on a track |
| Sample rate | The device's rate. If TotalMix or another program sets it, the app follows |
| Audio buffer size | How much sound is prepared at a time. Small is quick to respond, for playing through the app. Large leaves the plug-ins more time. {{Window > Power...}} has a button for each |
| Channels as | **Inputs: mono** makes each input its own choice, for MADI and multitrack rigs. **Inputs: stereo pairs** joins them in twos |
| Convert files at another sample rate on import | On, a file at another rate is converted once, at high quality. Off, it is resampled while it plays |
| Start new third-party plug-ins in a process of their own | A plug-in that crashes then takes only itself down. Any insert can be moved in or out from its right-click menu |

## Latency & sync

<figure class="wide" data-shot="win-settings-latency"><figcaption>Settings, Latency & sync.</figcaption></figure>

The top of the page reports the device, its rate and buffer, the delay it reports in and out, and the longest delay among the plug-ins. The app already moves every recording by what the driver reports. This page finds the rest: converters on a digital line, or outboard.

| Control | What it does |
|---|---|
| Loop out, Loop in | The output and the input you have connected, by a cable or by loopback in TotalMix |
| Measure round trip | Plays a test sweep and times its return. Press it again to stop |
| Use measured offset | Puts the result in the field below |
| Extra record offset (samples) | Moves every new recording earlier by this much, on top of what the driver reports |
| Video sync offset (ms) | Moves the picture against the sound, for a screen or a projector that is late |

> **Caution** The test sweep is loud. Turn the loudspeakers down, or measure with a cable.

## Shortcuts

<figure class="wide" data-shot="win-settings-shortcuts"><figcaption>Settings, Shortcuts. (Taken on a test machine that names the Command key <em>ctrl</em> and Option <em>alt</em>. On your Mac they read ⌘ and ⌥.)</figcaption></figure>

| Control | What it does |
|---|---|
| Shortcut set | Ableton Live, Pro Tools, Logic Pro or Pyramix |
| Reset this set | Puts the chosen set back as it shipped |
| The list | Every command, by menu. Click its key to change it. **+** adds another key |
| reset to defaults | Every command of the list back to its first key |

If a key is already taken, the app asks before it moves it. Your changes are kept for each set on its own, and the menus show them. See [Keyboard shortcuts](#shortcuts).

## Editing & transport

<figure class="wide" data-shot="win-settings-editing"><figcaption>Settings, Editing & transport.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Pre-roll (s) | 0 to 30 | 2 | How long it plays before a selection or a punch |
| Post-roll (s) | 0 to 30 | 1 | How long it plays after |
| Count-in | Off, 1 or 2 beats, 1 or 2 bars | Off | Clicks before recording begins |
| Comp crossfade (ms) | 0 to 200 | 4 | The crossfade where two takes meet in a comp. It belongs to the session |

Pre-roll and post-roll are switched on and off in the [Transport menu](#menu-transport).

## Appearance

<figure class="wide" data-shot="win-settings-appearance"><figcaption>Settings, Appearance. Each scheme's row is drawn in its own colours, with the contrast of its three inks.</figcaption></figure>

| Control | What it does |
|---|---|
| Auto: by the hour | Paper from 07:00, Dusk from 17:00, Ink from 21:30 |
| Auto: Paper / Ink | Follows macOS: Paper in light mode, Ink in dark mode |
| Auto: Glass / Slate | The same, with the cool pair |
| The eight schemes | Paper, Concrete, Glass, Dusk, Larch, Ink, Slate, Signal. Signal has the highest contrast |
| Text size | Standard, Large, Larger, Largest, for every window |
| Interface zoom | 100, 110, 125 or 150%, for everything together |
| Material | Off, Subtle or Present: the grain of paper, metal or wood on the frame of the window. Never on waveforms, meters or numbers |
| Relief | Flat, Soft or Full: how much buttons and knobs stand out |
| Motion | Smooth or Reduced. Reduced stops things sliding into place |

The numbers at the end of each row are contrast ratios. 4.5 is the least for comfortable reading of small text.

## MIDI

<figure class="wide" data-shot="win-settings-midi"><figcaption>Settings, MIDI, with nothing connected.</figcaption></figure>

Every MIDI input that is connected has a row, with one choice.

| Choice | What it does |
|---|---|
| Auto | MPE for controllers the app knows, such as Seaboard, LUMI, LinnStrument, Osmose and Continuum. Not for others |
| MPE | Each note keeps its own bend, pressure and slide, live and in the recording |
| Not MPE | One bend for the whole channel, as on an ordinary keyboard |

Set the instrument to MPE as well, with a bend range of 48 semitones.

## Library

<figure class="wide" data-shot="win-settings-library"><figcaption>Settings, Library.</figcaption></figure>

| Control | What it does |
|---|---|
| Library folder | Where your loops, sounds, clip groups and presets are, in folders of your own. The [Content Browser](#menu-window--window-content-browser) shows it |
| Choose... | Picks another folder. Nothing is moved |
| Reveal | Shows it in Finder |

A session refers to the files it uses from the library and does not copy them. {{File > Save a Copy with All Audio...}} collects everything.

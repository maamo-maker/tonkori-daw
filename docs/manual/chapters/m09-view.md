# The View menu

The View menu changes what you see. Nothing in it changes the sound or the session's audio.

<figure class="wide" data-shot="win-menu-view"><figcaption>The View menu.</figcaption></figure>

<div data-ref="keyset"></div>

## Zoom

### {{View > Zoom In}}

Shows less time, larger, around the cursor. It eases to the new size.

### {{View > Zoom Out}}

Shows more time, smaller.

### {{View > Optimize Arrangement Width}}

Fits the whole session in the window.

### {{View > Zoom to Selection}}

Fills the window with the time selection or the selected clips, with a little room at each side.

### {{View > Zoom Back}}

Returns to the view before Zoom to Selection. Use the two together: go in to fix a cut, come back out to where you were.

### {{View > Collapse All Tracks}}

Folds every track to its smallest height. Choose it again and each track goes back to its own height.

## What is shown

### {{View > Show Tempo Track}}

Shows the tempo as a line under the ruler, where tempo changes and ramps are drawn. See [Tempo and warp](#tempo).

### {{View > Show CD Strip}}

Shows the CD strip under the ruler. See [Export, CD and DDP](#export--the-cd-strip).

### {{View > Follow Playhead}}

Ticked, the view turns the page as the playhead reaches the edge. If you scroll away while playing, following pauses, so the view does not jump back under your hand. Choose it, or press Play, to follow again.

### {{View > Show Clip Gain Lines}}

Shows the gain line over every clip. The same command is in {{Clip > Clip Gain > Show Clip Gain Lines}}.

### {{View > Toggle Full Screen}}

Fills the screen with the main window, and back.

## Grid Lines

<figure data-shot="win-menu-view--grid-lines"><figcaption>View › Grid Lines.</figcaption></figure>

### {{View > Grid Lines > Grid Lines Dim}}

The faintest lines.

### {{View > Grid Lines > Grid Lines Standard}}

The usual lines.

### {{View > Grid Lines > Grid Lines Bright}}

The strongest lines. For a bright room.

### {{View > Grid Lines > Grid Lines at 25 %}}

A quarter of that strength.

### {{View > Grid Lines > Grid Lines at 50 %}}

Half.

### {{View > Grid Lines > Grid Lines at 75 %}}

Three quarters.

### {{View > Grid Lines > Grid Lines at 100 %}}

Full strength.

## Colours

### {{View > Interface Colors}}

<figure data-shot="win-menu-view--interface-colors"><figcaption>View › Interface Colors.</figcaption></figure>

The eight schemes and the three automatic choices, with the present one ticked. The change is immediate.

| Group | Choices |
|---|---|
| Auto | By the hour; Paper / Ink; Glass / Slate |
| Light | Paper, Concrete, Glass |
| Dark | Dusk, Larch, Ink, Slate, Signal |

**Appearance Settings...** opens the page where each scheme is drawn in its own colours. See [Appearance and settings](#appearance).

<figure data-shot="win-menu-view--waveform-colours"><figcaption>View › Waveform Colours.</figcaption></figure>

### {{View > Waveform Colours > Track colour}}

Waveforms in the colour of their track.

### {{View > Waveform Colours > Frequency colours (Comparisonics, as Samplitude)}}

Each moment has the colour of the region of pitch that carries it. A breath, a hum and an S look different at a glance. Tonkori starts out this way.

| Colour | Region | For instance |
|---|---|---|
| Blue | Under 60 Hz | The floor of a kick, an organ's pedal |
| Magenta | 60 to 150 Hz | Bass |
| Red | 150 to 400 Hz | The body of a guitar, a low voice |
| Orange | 400 Hz to 1 kHz | Vowels |
| Yellow | 1 to 2.5 kHz | A snare's crack, consonants |
| Green | 2.5 to 6 kHz | Presence, the pick |
| Cyan | 6 to 12 kHz | S, cymbals |
| White | Over 12 kHz | Air |

One region runs into the next. A stretched or reversed clip has its colours too, a second or so after it is made. A take keeps to red while it records.

### {{View > Waveform Colours > Pitch colours (WaveColor, as Sequoia)}}

Low is red, the middle is green, high is blue. A clear tone is vivid, and noise is grey. For telling notes from breath and hiss.

### {{View > Waveform Colours > Frequency colours in spectra, meters and plug-ins}}

Ticked, everything else that shows sound has the frequency colours too:

- the spectra and curves of the equalizers, the channel strips, Match EQ, Lapidary, Redither and Reverb
- the bands of Imager, Exciter and Multiband Dynamics
- the level history in Dynamics and the strips, each moment in the colour of what sounded then
- the impulse response in Space, where you can see the highs die first
- the overtones in Yenisei and Yenisei Mouth
- the trace of the goniometers, and the spectrum in the Meter Bridge

A thin line of the colours along the foot of a pitch scale is the key. Without the tick, all of these go back to the scheme's own ink. The Spectral Editor has its own **Colours** button.

Some colours mean something else and stay: a meter's warning zones, the temperature in Kelvin, the harmony of the strings in Parhelion.

## Meter Scale

### {{View > Meter Scale}}

<figure data-shot="win-menu-view--meter-scale"><figcaption>View › Meter Scale.</figcaption></figure>

The scale for every meter in the app. What each one is for is in [Metering and loudness](#metering).

| Scale | Standard |
|---|---|
| Digital peak (dBFS) | Sample peaks |
| True peak (dBTP) | Peaks between the samples |
| VU | IEC 60268-17 |
| PPM Type I | DIN |
| PPM Nordic | N9 |
| PPM BBC | Type IIa |
| PPM EBU | Type IIb |
| K-20, K-14, K-12 | Bob Katz's K-System |
| RMS | AES17 |

**Reference Level**, at the bottom, says which digital level reads 0 VU: −18 dBFS (EBU R 68), −20 (SMPTE RP 155), −14, −12 or −9. A session made from a template keeps the template's own.

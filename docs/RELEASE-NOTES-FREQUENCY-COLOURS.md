# The colours of the sound, everywhere sound is shown

The owner, 30 December: "add in the comparisonics colours for the spectral editor", and "add in comparisonics in everything relevant in the Tonkori application this includes plugins etc..."

The waveforms had them already: blue for sub-bass, magenta for bass, red for lows, orange for low mids, then yellow, green and cyan, up to white for air. Now one palette (`src/ui/FrequencyColour.h`) is drawn by everything that shows sound. On a light scheme each colour is darkened as far as it must be to read, and no further.

This branch stands on #116 (the Spectral Editor's empty window, every plug-in checked) and holds it.

## Built

| Item | What it is | Self-test |
|---|---|---|
| **Spectral Editor** | Each pitch in its colour, the louder the stronger, with the key beside the scale. A **Colours** button; on when first opened, and remembered | 249 |
| Equalizers and strips | The spectrum of Parametric, Graphic and Precision EQ, Channel Strip and Bus Strip; the curve of Passive EQ, Dynamic EQ and the Desk's channel and EQ | 254 |
| Match EQ | What lies under the source, and the correction. The two lines keep their two inks, to be told apart | 254 |
| Imager, Exciter, Multiband Dynamics | Each band in the colours of the pitches it holds | 254 |
| Dynamics, Channel Strip, Bus Strip | The level's history, each moment in the colour of what sounded then. What is taken away is dimmed, with a red edge | 254 |
| Space, Reverb | The impulse response in the colour of what still rings: the highs die first. The decay time across the pitches | 254 |
| Lapidary, Redither, Yenisei, Yenisei Mouth | The microphone's response; where the noise goes; the overtones (the sung one keeps its own colour) | 254 |
| Phase Scope, Loudness Check, Meter Bridge | The trace in the colour of what is sounding now; the bridge's 31 columns each in its own | 254 |
| TotalMix FX, the Room page | The key along the foot of the measured response | |
| One switch | **View > Waveform Colours > Frequency colours in spectra, meters and plug-ins**: on at first; off, everything is in the scheme's own ink, as before | the Spectral Editor's robot |

## Fixed

| Item | What it was | Self-test |
|---|---|---|
| Stretched and reversed clips had no colours | They stayed in the track's colour. They are coloured from the file made for them, so each colour is where the sound now lies | the Spectral Editor's robot |
| A file of many channels was grey | Only its first two channels were looked at | 254 |
| Rubbish in clip titles | The arrow of a reversed clip, the double arrow of a stretched one, the square of a clip in a group and the dots in the fade editor were drawn as stray letters. A text past plain ASCII now has to say it is UTF-8, in every source file | 254 |
| The level beside a region in the Spectral Editor | It could not be read over a loud sound, in colours or without. It stands on a plate | 249 |
| Match EQ's legend | The spectrum ran through it. On plates | 250 |
| A frozen track lost its freeze by chance | Sending into a frozen track freezes it again with the send in it. A check that runs every 400 ms could come first and unfreeze it instead. Now it waits for the re-freeze | 238 |
| Two walk-throughs that failed on a slow Mac | The transport one took a slow start for a wrong place: it reads the place from the engine now, and the delay by itself. The local AI's exam has ten minutes, not seven | the transport and AI robots |
| The manual | Both kinds of waveform colour were described wrongly. A table of the eight colours; 24 windows photographed again | 208 |

## Deferred

| Item | Why |
|---|---|
| A take while it records | It stays red: that is how a take in progress is told from a clip. It has its colours when it ends |
| Tonkori Notes | Its colours say which notes are chosen, changed, or of which layer |
| Kelvin, Parhelion's strings, a meter's warning zones | Their colours mean temperature, harmony and level |
| The clip launcher's slots | They show a name and no waveform |

No new dependency. The idea is Comparisonics Corp.'s; their US patent 6,184,898 expired in 2018. The code and the palette are Tonkori's own.

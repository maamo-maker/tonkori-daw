# A machine in every plug-in

Every Tonkori plug-in now shows, above its controls, a machine in three dimensions that does with its parts what the plug-in does with the sound. Sixty machines, one for each plug-in that had no picture of its own. The eight that had one (the seven animals and Lapidary) keep it.

**Where it is:** open any Tonkori plug-in. The machine is under the header.

**Try it:**
1. **Compressor.** Play drums through it. The louder they are, the faster the governor turns: its weights fly out, and the lever closes the valve by as much as the sound is turned down.
2. **Parametric EQ.** Drag one of the lead weights. Up and down is its gain, sideways its frequency, and the steel strip bends into the curve.
3. **Echo.** Drag the second tape head along the loop. How far apart the two heads stand is the time.
4. **Springtide.** Press the tank and hold it: it is kicked.
5. **Loudness Check.** Play a mix. The balance is level when the last three seconds are on the target.
6. Drag beside any machine to turn it round. Double-click there to turn it back.

## Built

| Family | The machines |
|---|---|
| EQ | A draughtsman's spline, ten tuned reeds, five micrometers on a slit of light, coils and plates, flames, a copying machine |
| Dynamics | A governor, guide vanes round a runner, a dam, four diodes, valves, a lamp and a light cell, a drop's crown, a louvre |
| Channel strips | An optical bench, a desk's module, rheostats, two gold cans, a manifold |
| Mastering | A cutting lathe, four pistons, a lighthouse lens, a crystal |
| Stereo and space | A differential, wavefronts round two microphones, a listener among loudspeakers |
| Delay, modulation and reverb | A tape loop, a coil of delay wire, an interferometer, a steel plate, a hall cut open |
| Colour and creative | A transformer, a glass tube from ice to light, strings in sympathy, a throat of glass |
| Miniatures | The Earth and the Moon, two reels, a spring tank, a double pendulum, sixteen phials, a scroll |
| Instruments and note tools | A lute, bars and bells, eight drums, a reed pipe, six vessels that say vowels, a flock under glass, planets on brass arms, a pinned barrel |
| Meters and tones | A balance, mercury, two forks and a light, a dome of lamps, a moving coil, a compass, 24 weights, a tuning fork, a yoke and its pen, a sieve |

| Part | What it does | How it was tested (group 284) |
|---|---|---|
| The machine follows the sound | It reads the plug-in's own numbers: the gain it takes, its curve, its counters, its levels | In all sixty the sound moves the machine. An offset turns the compass its own way, 16 bits lift 16 weights, a lamp is lit only where a loudspeaker sounds, the barrel stands where the song does, each planet stands at its own angle |
| Its parts are controls | 301 parts can be dragged, or pressed and held. The part under the pointer lights up, and says its name and its setting | Every one is a control its plug-in has, has a name, and can be seen and taken hold of. A drag is one gesture, so one step of undo |
| One line under each | What the machine is, and why it is this plug-in | Every line fits its window |
| At rest | Nothing is drawn in silence, or while the window is hidden | In silence all sixty come to rest and are no longer drawn |
| Show the Figure | In the menu on **100%** in the header: hides the machines everywhere, or shows them | |
| No room | Where the window with its machine would not go on the screen, the machine is left out and the controls come first | Three sizes of screen |
| The same picture each time | The drawing is the plug-in's own, in standard C++ | Byte for byte the same, twice over |

**They are lit, not painted.** Each machine is made of solid parts with real materials: brass, steel, copper, glass, walnut, spruce, leather, stone. Light, soft shadow and reflection are worked out for every point. What stands still is refined over forty passes, and what moves is laid over it on each frame.

**Where a colour means a pitch, it is the same colour as on the waveforms.**

**The manual** has a section on the machines and a table of all sixty, with their parts.

## Fixed

- **Milnesium's window:** the small "z" that rises while it sleeps was a letter that faded until it could not be read. It is now drawn as part of the picture. (This is a commit of pull request 134, taken in here so that this build is not stopped by the same fault.)

## What it costs

- The sound: next to nothing. The plug-ins only leave their numbers where the window can read them, without a lock.
- The picture: up to a third of one core of the test bench while the machine moves, at low priority and at 24 pictures a second at the most. Nothing while it is still.

## How it was tested

On the Linux test bench, before this pull request:
- Group 284: 43 checks, all pass, on a tall screen and on one of 768 points, where the windows open with their controls alone.
- Groups 115 (presets), 199 (every control moved while playing), 208, 224 (reset), 250, 251 (every plug-in's window, Bypass and every control) and 255 (the colours of pitch): all pass. The manual's own check: 0 faults.
- Every machine was photographed in its real window, in Ink or in Paper, while the plug-in played. Three faults were found that way and mended: the mercury's gleam broke into dashes, Triple Point's probe stood at room temperature at absolute zero, and Volery's white birds were hard to see in Paper.
- The robots, in the app itself: every picture step passes (47), with two new ones that look for the machine of the Compressor in Ink and of the Parametric EQ in Paper. In the file menu's 146 steps one fails, as it does on this bench without these changes: this bench cannot open an MP3 again.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has used the machines with a mouse on the studio's screen.

## Deferred

- The manual's pictures of the windows: they come from the next edition's run of the app.
- Machines for the vendored engine's own effects and for other makers' plug-ins, whose windows are not Tonkori's.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.

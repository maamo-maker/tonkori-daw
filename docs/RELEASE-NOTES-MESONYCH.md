# Mesonych: a colossal squid that is a sub bass

A new Tonkori instrument, the fourth of the animal series. It is a bass synthesizer of the classic kind, played from the keys one note at a time: heavy voices into a growling filter, over a sub that nothing can thin out. Its window is a colossal squid in three dimensions, clear as glass, and its body is the controls.

It starts from Pallium's branch (#128), so this pull request holds #127's and #128's changes too until they are merged.

**Where it is:** **Track > New Instrument Track...**, then pick **Mesonych** in the library. Or on a MIDI track, an insert's **+**, then **Tonkori Built-in > Instruments > Mesonych**.

**Try it:**
1. Make an instrument track with Mesonych and play low keys. It sounds an octave under them, and the sub an octave under that.
2. Drag **an eye** up or down. That is the filter's cutoff: its pupils open with it.
3. Drag **the beak**, where the arms meet, up for Bite, and **the light under an eye** for Resonance. The floor under the sound does not move.
4. Drag **the mantle** for Sub, and **a club with its hooks** for the harmonics small speakers can play.
5. Hold one key and press another. With Glide up, it slides.
6. **Presets**: Straight Down, Growl in the Dark, Rubber Line, Small Speakers Too, Whistle Over the Floor.

**The name** is a proposal, from the animal's own: Mesonychoteuthis. Say so if you want another, and it is changed before this is merged.

## Built

| Part | What it does | How it was tested (group 278) |
|---|---|---|
| The sub | A sine at the note or one or two octaves under it, that goes round the filter | On its note within 0.004 cents. The same level within 0.01 dB from a cutoff of 30 Hz to 12 kHz, a resonance of 0 to 90 % and a bite of 0 to 100 % |
| Hooks | Its harmonics 2 to 7, for small speakers | Those six and nothing above them (-120 dB); the sub under them unchanged |
| Two voices | Triangle, saw, square, thin pulse and all between; the second beside the first, or a fifth or an octave away | On the cents asked. High and driven hard, nothing folds back above -127 dB |
| The filter | A ladder of four, 24 dB an octave, each stage saturating, solved without a delay in its loop | Follows four low-passes in a row within 0.02 dB. Whistling by itself, in tune with the keys within 2 cents over four octaves |
| Reach, Draw back | Each note opens the filter by up to six octaves, and it closes again | By the octaves asked, in the time asked |
| Attack, Decay, Sustain, Release | Charge and discharge, as a capacitor's | A release of 600 ms is 60.3 dB down after 600 ms |
| The keys | The last key pressed sounds; let go, it returns to the one still held. Glide, pedal, bend, wheel, touch | Each note at its own sample; no click when a note is struck again, moved, let go or cut off |
| The window | The animal, drawn by the plug-in's own code on a thread of its own | See below |
| 14 presets, a manual section, a robot step | | Group 115. The robot's Mesonych step, in Ink and Paper, runs on this pull request |

**64-bit throughout.** Voices and filter run at 176 kHz or more and come down through two half-band filters. It has no latency.

**The animal.** A young colossal squid. Its skin is see-through, and behind it lie the coppery gland of its gut, two gills and the pen along its back. Coral colour cells of every size, pearly eyes with two light organs under each, eight arms with suckers and hooks in hoods, and two tentacles whose clubs carry hooks that swivel. Every surface comes from formulas, with no photograph, scan or model of anyone's. Its anatomy follows Te Papa's and the Tree of Life Web Project's pages on the species.

**It plays along.** Its pupils widen as the filter opens. Its arms reach out while a key is down, each strike is a jet of bubbles, bands of light run along it with the sub, and it hangs deeper for a deeper note. These are laid over the picture, so playing never causes it to be drawn again.

## How it was tested

On the Linux test bench, before this pull request:
- Group 278: 35 checks, all pass. It holds the picture to the same bytes each time, every part under the pointer, one gesture for each drag, and words that read at 6.3 to 1 or better in all 8 colour schemes.
- Group 277 (Pallium), which shares the stage, all pass. Groups 115 (presets), 199 (every control moved while playing) and 224 (reset): all pass. The manual's own check: 0 faults.
- Groups 250 and 251, new on the main line, over every plug-in: no word cut, covered or faint in Mesonych's window, Bypass silent and without a click, and all 25 of its controls change what is heard.
- The memory and undefined-behaviour checkers over group 278: all pass, no report. The sound engine alone, 300 runs of random settings, notes, block sizes and rates up to 384 kHz: always finite, and silent once it is told to be; 60 of them under the checkers: no report. The thread checker over the window: nothing in its own code; five reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound: 2.7 % of one core of the test bench at 48 kHz, driven hard.
- Cost of the picture: a second or two for the finished one after the window opens.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has listened to Mesonych on the studio's speakers, and a sub bass should be judged there.

## Deferred

- The cuttlefish, the nautilus and the octopus.
- A search of the Canadian Trademarks Database for the name. No audio product called Mesonych was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the windows: they come from the next edition's run of the app.

## Dependencies

None added. The filter is Tonkori's own code, written from published equations. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.

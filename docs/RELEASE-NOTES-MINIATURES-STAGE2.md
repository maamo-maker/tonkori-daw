# Tonkori Miniatures, stage 2: the instruments

The owner, 17 Dec, asked whether everything in the Miniatures was unfinished; stage 1's six effects were done, stage 2
not started. Asked whether to start stage 2 after Build 69, he said "Yes". This is stage 2 of
`docs/prompts/BUILD64-MINIATURES.md`: the instrument path, six instruments and a note tool. The branch is built on
Build 69 (the 64-bit engine, PR #73). On the owner's ask (17 Dec: "Merge 73,74,75 ... I want a build that has
everything we've worked on this far"), #73 and Build 70 (Propylaea, PR #74) were merged into main and main merged
into this branch, so its app has all three.

The audit came first (`docs/AUDIT-MINIATURES-STAGE2.md`); every group's tests were written before the code they
measure. The tables, tunings and ranges are researched, with sources, in `docs/MINIATURES-STAGE2.md`.

**Menu:** Plug-ins > Tonkori Built-in > Instruments (or Track > New Instrument Track; the plug-in library lists the six
under Instruments and Ephemeris under MIDI effects).

| Item | Status | Proof |
| --- | --- | --- |
| The instrument path: a built-in processor can be an instrument or a note tool; notes at their exact samples, A4 = 440 Hz equal temperament, sustain, a 2-semitone bend, mod wheel, channel pressure, all notes and all sound off, a voice allocator whose stolen voice fades over 2 ms beside the new one | **Built** | Group 157 |
| An instrument takes a track's instrument place; a note tool goes before it; effects and the console's EQ and dynamics after it | **Built** | Group 157 |
| MIDI notes from middle C up hold a Miniature effect's hands | **Built** | Group 157 (Noctiluca) |
| Fix: the console's EQ and dynamics modules went in front of a track's instrument | **Fixed** | Group 157, written first |
| Fix: the console's EQ and dynamics slots offered instruments | **Fixed**: effects only | Group 157, written first (failed: "offered Quintile") |
| Fix: an instrument was asked to reset all 128 voice places on prepare, past the ones it keeps (a crash in Quintile) | **Fixed** | Group 157, written first (failed: "the highest asked: 127") |
| Quintile: plucked strings over one hollow body, five open strings in sympathy, in the five-string banjo's open tunings | **Built** | Group 158: in tune within 0.002 cent C2 to C6; a middle pluck drops the even harmonics 23 to 48 dB; open G3 rings 21.7 dB more for G2 than for C#3; Decay and the presets' "Rings" exact to the hundredth |
| Fix (found by the test): a middle pluck let the even harmonics back in, 9 dB down, as the shape was laid over the delay line alone | **Fixed**: laid over the loop's whole period, its filters primed | Group 158 |
| Nodaline: bars, plates, bowls and bells, struck or bowed (six shapes) | **Built** | Group 159: 41 modes within 0.47 % of their ratios; a strike on a node drops that mode by 125 dB or more; ring times by Material exact to the hundredth; the presets; a strike at its own sample; a bowed bowl steady, its note 14 dB over the next mode |
| Fix (found by the family run): a note struck and then bowed while ringing could grow without bound (in five of the six shapes), as the bow took each mode toward its level by the way still to go over the level, which is near zero while the bow is set down | **Fixed**: over the larger of the level and the mode's own, so each step stays within the bow's rate and stops at the level | Group 159, written first (failed: the free bar, the tuned bar, the plate, the bowl and the bell reached infinity); group 150's two random minutes |
| Drumlin: eight drums from one membrane, the face for the chosen drum, the eight pads | **Built** | Group 160: the membrane's modes within 0.49 %; a hard hit starts 3.88 semitones high for a stated 4 (0.98 for 1.02 at half); louder never quieter; the presets; C1 to G1 and the face |
| Levanter: one breath in one pipe, a reed, a straight bore or a cone, legato | **Built** | Group 161: a straight bore's even harmonics 49 to 60 dB under; a cone's within 6.2 dB; no tone under each preset's threshold, a tone over it; legato; the Breath hand |
| Levanter's straight bore in tune within 5 cents over three octaves | **Built** (within a cent) | Group 161, every semitone C3 to C6 |
| Levanter's cone in tune within 5 cents over three octaves | **Deferred**: within 10 cents at the default breath, 4 to 8 flat on some notes. A cylinder with the reed a fifth of the way along it (the published stand-in for a cone) stayed within 1.3 cents but overblew to the octave | Group 161 measures the 10 |
| Cantoria: up to six singers share out the chord, each in range, the least movement; vowels by formants; Hum | **Built** | Group 162: the bass's and soprano's first two formants within 1.7 % for every vowel; every singer in range and the least total movement (matched against every octave of every note) through 240 random chords; the presets |
| Volery: up to 64 small tones a note flock to it; Startle | **Built** | Group 163: at full Pull every tone within 0.003 cent of the note after 2 s (heard within 0.1 cent); one tone to 64 within 0.38 dB as a cloud, half pulled and in unison; the presets |
| Fix (found by the family run): with Exact on, Volery's flocks still started where the serial put them, so two instances differed | **Fixed**: one fixed start under Exact, the same in every instance | Group 150, which failed first ("with Exact on, two instances with different serials are identical") |
| Fix: with Exact on, Cantoria's Ensemble did nothing (the singers' spread was set to zero) | **Fixed**: one fixed spread under Exact, the same in every instance, which Ensemble scales | Group 162, written first |
| Ephemeris: the note tool; planets on Kepler orbits play the instrument after it | **Built** (stand-alone, before an instrument) | Group 164: 88 notes each within one sample of its crossing (blocks of 512 and 37); the quarter-turns at e 0.3 are 0.1560, 0.3440, 0.3440, 0.1560; serial, Hold, no allocation; in the engine before Quintile, a clip's note plays at once and a quarter year later, to the sample |
| Fix (found by the test): a crossing landing exactly on a sample was played one sample late by rounding; a planet sounding as its key went down sounded twice with one Line | **Fixed** | Group 164, written first |
| Fix (found by the robot's photograph): Ephemeris's window showed a Dry/Wet knob, and the automation menu offered it a Dry/Wet lane, though a note tool's output is notes and its audio passes untouched | **Fixed**: a built-in note tool reports itself a MIDI effect, and engine patch 0032 gives no Dry/Wet to a MIDI effect (any plug-in that says it is one), as none to an instrument | Group 164, written first (failed: "note.ephemeris has one, listed for automation") |
| CI: the robots in a job of their own (owner, 17 Dec: "Do it"), after the stage 2 run and main's run for Builds 69 and 70 both hit the 150-minute limit (a compile the cache could not help, 93 minutes, then the self-test and the robots) | **Built**: self-tests (build, self-test, Tonkori Notes validated, app packaged and attached), robots (every robot on that packaged app, its own 150 minutes; reported, not a gate, as before) and, on main, release; every job keeps 150 minutes or less | This pull request's own run |
| The family's rules (64-bit, the serial kept, Recast and Undo, hands, safe, the face) on the instruments | **Built** | Group 150 runs them on the six instruments with a phrase of notes; Ephemeris's in group 164 |
| The robot opens each new Miniature, photographs its face in Ink and Paper, holds a hand, Recasts and Undoes | **Built** | `src/testing/RobotMiniatures.inc` |
| Stage 1's open item: the owner's ten minutes on the Mac Studio | **Deferred**: the owner's | |

## Licences

No new libraries in the app. One engine patch (Tracktion Engine, GPLv3): `patches/0032-tonkori-no-dry-wet-on-midi-effects.patch`. The table generators (`tools/nodaline/make_shapes.py`, `tools/drumlin/make_membrane.py`)
use NumPy and SciPy (BSD 3-Clause) offline; their outputs are committed. The formant frequencies and bandwidths,
the bell partials, the bowl's measured modes and the voice ranges are published measurements, cited where used.

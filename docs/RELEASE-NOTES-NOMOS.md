# What's new: Nomos and Yenisei

Two new plug-ins and one more that shares a mouth. Nomos turns the shape of a wave into a melody and can speak it in the language of a musician. Yenisei is a throat singer.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Nomos**, a note tool | Goes before any instrument, yours or Tonkori's, and plays it. A playhead crosses a wave; where the wave is high the note is high. It stays in the scale and in time | 244 |
| 120 waves, and yours | Ten families, each changing through its table with Frame. Import takes a WAV of 2,048-sample cycles, or a single cycle | 244 |
| Four sequencers | Gate, Tie, Frame and Mod, each 2 to 16 steps at its own rate. Clear empties one, and again brings it back | 244 |
| 68 scales, or your chord | Western, jazz, symmetric, ragas with their own way up and down, maqam, Ethiopian, Japanese, Javanese, overtones. On Quantizer, the keys you hold are the only notes there are | 244 |
| Five things MIDI in does | Goes through; transposes before or after the scale; plays the memory keys; sets the notes | 244 |
| 16 memory keys, padlocks, Dice, Mutate | A key keeps everything and brings it back, from the window or from MIDI at its exact sample. A locked section stays as it is | 244 |
| **99 tongues** | 43 improvisers measured from transcribed solos, and 56 pianists, guitarists, composers and traditions set by hand from general knowledge of each style. Mix any two. `docs/NOMOS.md` says whose each is; the search finds them by name | 244 |
| Composers' methods | A phase that slips by a sixteenth, a figure that grows by a note, twelve-tone rows of three kinds, bells on a triad, a canon at 5 : 4, rhythms the same backwards, two interlocking halves, a phrase three times and home | 244 |
| Write to Track | The chapter as a MIDI clip on a new track, with a copy of the instrument, muted while Nomos plays it. One step of Undo | 244, the midi robot |
| **Yenisei**, an instrument | One low note and a melody of its overtones: sygyt, khoomei, kargyraa, borbangnadyr, ezengileer. A wave picks the overtone, or your keys, or a knob | 245 |
| **Yenisei Mouth**, an effect | The same mouth for any sound: it picks out the overtones one by one | 245 |
| Two factory chains | Overtones on the Steppe (Nomos into Yenisei) and Pulse for Two Players | 115 |
| 64-bit inside | Both, from end to end. A change of 1e-12 in the sound comes through in proportion | 244, 245 |
| The manual, edition 4 | A chapter for the three of them, with every control and preset read from the app and pictures of the real windows | 208 |

## Fixed

| Item | What was wrong | Now | Tested by |
| --- | --- | --- | --- |
| Ephemeris, Bypass | The button did nothing: the planets played on, and the keys never reached the instrument | Bypassed, it is silent, lets go of what sounds and passes the keys through | 164 |

## Deferred

- **An ear.** Everything here was checked by measurement and none of it by listening. The 43 measured tongues are compared with their solos; the 56 written by hand only with their own rules. Those and Yenisei's five styles are what to listen to first.
- **Bends with a drone**: a pitch bend moves every note an instrument plays, so with Bend up Nomos plays one voice and leaves the drone out.
- **Trademarks**: a web search found no plug-in called Nomos or Yenisei. The Canadian Trademarks Database is still to be searched before either is sold.

## Licences

- **New**: tables derived from the *Weimar Jazz Database* (The Jazzomat Research Project, Hochschule für Musik Franz Liszt Weimar), Open Database License 1.0. The derived tables, `scripts/nomos/measured.json` and the measured entries of `src/fx/NomosTables.h`, are under the same licence. The database itself is not in the app. It is listed in Help > Licences.
- No new code from others.

## How it was checked before the Mac

On Linux: every self-test group once (3,867 passed; 9 failed for what this machine lacks: Apple's encoders, the Mac bundle, the library's helper; 2 were this branch's own, since fixed), the groups this branch touches again at the end (125 passed, 0 failed), and the midi robot (292 of 292). `TONKORI_NOMOS_HEAR=<folder>` with group 244 writes sixteen seconds of twelve presets as WAV files, to listen to.

# What's new: Convert to MIDI hears chords, a whole kit, and the lead of a band

The owner, 30 Dec: "The convert to harmony rarely produces anything noteworthy. Work on all 3. Melody, Harmony and drums. Make it much better than it is at present."

| What was converted | Recordings | Before | Now |
| --- | --- | --- | --- |
| **Harmony:** piano | 4 | 0.39 | **0.88** |
| guitar, chords | 3 | 0.38 | **0.85** |
| classical ensembles and solo works | 5 | 0.31 | **0.87** |
| strings and winds together | 3 | 0.13 | **0.80** |
| a whole band with drums | 7 | 0.27 | **0.65** |
| instruments it had never heard | 9 | 0.41 | **0.86** |
| **Drums:** a kit alone | 23 | 0.56 | **0.87** |
| the same kits inside the finished song | 23 | 0.37 | **0.74** |
| electronic and sampled kits | 24 | 0.50 | **0.74** |
| **Melody:** winds and strings, alone | 13 | 0.88 | **0.93** |
| guitar solos | 3 | 0.85 | **0.94** |
| saxophone | 2 | 0.90 | 0.90 |
| singers | 9 | 0.59 | **0.65** |
| sampled instruments | 4 | 0.54 | **0.83** |
| instruments it had never heard | 4 | 0.87 | **0.96** |
| **How hard the keys were struck**, real piano | 8 | 0.52 | **0.77** |
| how hard the drums were struck, electronic and sampled kits | 20 | 0.65 | **0.85** |
| **Melody:** the lead of a whole song | 11 | 0.26 | **0.53** |

1 is perfect. The lead of a whole song is still the weakest: where something leads, the right pitch is written 46% of the time (7% before). Separate Stems first, then Melody on the stem, gives a cleaner line. Singers gained the least, and saxophone alone nothing: it was good already.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Harmony** | Every note of a piano, a guitar, strings, a pad or a band, from its start to its end. Notes struck together start together. Each is as loud as it was played, so a tune stands out from the chords under it | 270, 23, 66 |
| **Drums** | Twelve sounds in place of three: kick, snare, side stick, clap, closed, open and pedal hat, three toms, crash and ride. Quiet strokes are written quietly. An open hat ends where it is closed | 270, 23 |
| Drums out of a song | It listens for the music too, second by second, and is stricter where a bass or a guitar could pass for a drum | 270 |
| A twelve-piece kit | A converted beat plays at once with every sound it holds, on General MIDI's keys | 23 |
| **Melody** out of a band | On a mix, the notes of the voice or instrument in front. It decides by itself whether a clip is one voice or many | 270 |
| **Melody** of one voice | A slide between two notes is two notes, not four. A note sung again on the same pitch is a new note. A singer's own tuning is followed | 270, 23 |

**Every Voice**, in the notes under a clip, finds its notes the same way. On 36 pieces of 20 seconds, chords and tunes on twelve sampled instruments it had never heard, with the four recordings in tests/midi:

| | Before | Now |
| --- | --- | --- |
| Notes found, of 3,543 | 1,157 (33%) | **2,759 (78%)** |
| Notes too many | 429 | 359 |

What it adds that is not there is nearly always the octave over a note that is: about one in twenty of what it finds. A right-click, **It Was Sung > Not a Note**, takes such a note out, and its harmonics go back to the note under it. A stricter rule was tried, and lost more right notes than wrong ones.

It listens with two small networks made for Tonkori, 0.8 MB inside the app. Nothing is downloaded, nothing leaves the Mac, and it works with Unplugged on. Separate Stems' MIDI and Tonkori Notes' every-voice mode use the same ones.

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| A bare synth's tone | On a plain bass tone, one of its harmonics could be written as a second note. A note that stands no higher than the harmonics around it now has to be surer | 270, 261 |
| Fast drum rolls | A stroke could end just after the next one on the same drum began, and in MIDI that cuts the next one short. Each key is now let go before it is struck again, in Harmony and Melody too | 270 |
| Edits of Every Voice from before | A clip's edited notes named their voice by its number, and the new finder numbers them otherwise: an edit would have gone to another note. Each is carried to the note at its pitch and time. The clip plays as it did until you change a note again, and an edit whose note is not found any more is told | 268 |
| Not a Note, in Every Voice | A false octave taken off the list still kept its harmonics: when the note under it was moved, half of its sound stayed where it was (12 dB down, now 50) | 268 |
| More than six notes at once | Every Voice kept the six hardest struck of a chord. It keeps all of them | 268 |
| Progress while converting | It went by how much had been read, so it could stand at the end while the work went on. It now goes by the work | 270 |

## How it was measured

Recordings with their notes written down, none of them used in training, and the instruments of two whole sample libraries, also kept out. A note counts when its pitch is right and it starts within 50 ms (100 ms for singers, whose written starts are at the consonant, and for one set whose notes were laid under the recording afterwards). 1 is perfect: every note, and none too many. The rules were tuned on one half of the recordings; the numbers are from the other.

- Harmony: MAESTRO (piano), GuitarSet's sixth player, MusicNet's test recordings, URMP, and Slakh2100's test songs, which are whole bands played by sampled instruments, not live recordings.
- Drums: MDB Drums, alone and in the song. The rules were tuned three times, each on two thirds of the songs, and measured on the third left out. The electronic and sampled kits are E-GMD's test performances: the playing was kept out of the training, the kits were not.
- Melody: URMP's single parts, Filosax, GuitarSet's sixth player, GTSinger; for the lead of a song, MedleyDB's melody notes for MDB Drums' songs. There the score is the share of the time that is right, not of the notes.
- Sampled instruments, for Melody: FluidR3, which was among the training's instruments, playing songs that were not. Never heard: Salamander Grand Piano and MuseScore General, playing written music. For Melody, the rules were tuned with those four among others.
- How hard: how closely the velocities written follow the player's own (their correlation), for the notes that were found. It was fitted (tools/midi-training/touch.py) on renderings of the training's sampled instruments and songs, not on these pianos.

Some of these are free for research and not for anything else. They were used to measure, never to train, and nothing of them is in the app or in this repository, except the two sample libraries' own renderings in tests/midi.

How the networks were trained, and on what, is in tools/midi-training; `.github/workflows/midi-training.yml` repeats it.

## Deferred

| Item | Why |
| --- | --- |
| Hand percussion (congas, tambourine, shaker) | The finder knows a kit. These are left out rather than written as drums they are not |
| How long a note is held with a piano's pedal down | A note is written to where it can no longer be heard, which is not always where the key came up |

## Sources and licences

- Eigen (MPL-2.0), already in the app for Separate Stems. No new library, and no engine patch.
- Learnt from: E-GMD and Groove (Google), GuitarSet, MusicNet, Slakh2100 and VocalSet, each CC BY 4.0; POP909's songs as notes (MIT). They are named under Help > Licences.
- The test recordings in tests/midi: Salamander Grand Piano (Alexander Holm, CC BY 3.0) and MuseScore General (MIT).

# What's new: Convert to MIDI hears chords, a whole kit, and the lead of a band

The owner, 30 Dec: "The convert to harmony rarely produces anything noteworthy. Work on all 3. Melody, Harmony and drums. Make it much better than it is at present."

@@TABLE@@

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Harmony** | Every note of a piano, a guitar, strings, a pad or a band, from its start to its end, as hard as it was played. Notes struck together start together | 248, 23, 66 |
| **Drums** | Twelve sounds in place of three: kick, snare, side stick, clap, closed, open and pedal hat, three toms, crash and ride. Quiet strokes are written quietly. An open hat ends where it is closed | 248, 23 |
| Drums out of a song | It listens for the music too, second by second, and is stricter where a bass or a guitar could pass for a drum | 248 |
| A twelve-piece kit | A converted beat plays at once with every sound it holds, on General MIDI's keys | 23 |
| **Melody** out of a band | On a mix, the notes of the voice or instrument in front. It decides by itself whether a clip is one voice or many | 248 |
| **Melody** of one voice | A slide between two notes is two notes, not four. A note sung again on the same pitch is a new note. A singer's own tuning is followed | 248, 23 |

It listens with two small networks made for Tonkori, @@SIZE@@ inside the app. Nothing is downloaded, nothing leaves the Mac, and it works with Unplugged on. Separate Stems' MIDI and Tonkori Notes' every-voice mode use the same ones.

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Progress while converting | It went by how much had been read, so it could stand at the end while the work went on. It now goes by the work | 248 |

## How it was measured

Real recordings with their notes written down, none of them used in training, and the instruments of two whole sample libraries, also kept out. A note counts when its pitch is right and it starts within 50 ms (100 ms for singers, whose written starts are at the consonant, and for one set whose notes were laid under the recording afterwards). 1 is perfect: every note, and none too many. The rules were tuned on one half of the recordings; the numbers are from the other.

@@SETS@@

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

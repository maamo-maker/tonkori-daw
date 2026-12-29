# What's new: Separate Stems on clips of any length

On 28 Dec 2026 the app reached 129 GB on a 32 GB Mac and the system restarted. A clip of any length now takes the memory a short one takes.

## Fixed

| Item | What was wrong | Now | Tested by |
| --- | --- | --- | --- |
| Cleaning (Purity) took the memory of the whole clip | Every stem's spectra were held at full length: 1.0 GB a minute with six stems | The clip is cleaned 1.4 s at a time. A first pass over the whole of it learns each stem's noise floor and follows the pitch of bass and voice, and keeps figures only: 0.14 GB for 1 or 10 minutes, 0.18 GB for 120 (Build 81: 124 GB) | Self-test 241 |
| The stems took it too | Each stem was held at full length twice, and the whole clip was read before the window appeared | Everything goes through working files in a hidden folder beside the session's audio, removed when the job is done, is cancelled or fails; what a crash leaves is removed by the next job. The finished stems are moved into place, not copied | 241 |
| Eight chunks went into the models at once on every Mac | A chunk takes up to 2.3 GB inside a model on a Mac, so eight took about 20 GB on a 16 GB Mac too | The number is fitted to the Mac's memory: 1 on 8 GB, 3 on 16 GB, 7 on 32 GB. While the job runs, a chunk is held back when there is no room for it, so a job slows down before it is ever stopped | 241 (stand-in models, and the real ones measured on the build Mac: 3.0 GB with one chunk at a time, 4.9 with two, 6.9 with three) |
| Cancel was heard too rarely while the stems were cleaned, and could end the app | About 3 s apart for each minute of clip; after 30 s the window ended the job by force, which ends the app | Asked about ten times a second in every stage. Cancel stops within two seconds (0.05 s in the tests), the session is unchanged, and the job is never ended by force | 241 (Cancel in every stage), robot `midi` |
| A reversed clip gave stems, and MIDI, that ran forwards | Its audio was turned round twice | It is separated and converted as it is heard | 241 |
| Convert to MIDI on a long clip | The whole clip was read into memory before the window appeared, and Cancel waited for the clip's end | Read as it is needed, and Cancel is heard at once. The notes are the same | 23, 241 |

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| A look before it starts | The dialog shows the clip's length and what the job takes on this Mac: memory, disk while it works and after, and time. It is worked out again with every change of a choice | 241 (120 minutes on a 32 GB Mac, simulated) |
| Work in Sections | When the disk has no room for the whole clip at once, the dialog says so and offers sections, joined with crossfades. When it won't fit that way either, it says how much space to free, and the job can't be started | 241 |
| Time that goes by your Mac | The first estimate is a guess from the build Mac. After a job of half a minute or more it goes by yours. The window shows how long is left | 241 |
| A memory guard for every job behind a progress window | If the app passes 65 % of the Mac's memory during a job (75 % on 16 GB or less; more for a session that already holds a lot, never past 85 %), the job is stopped as Cancel stops it, the session is kept, and a message says why. Exports, renders, imports, stems, MIDI, time and pitch, warping | 241 (a job that takes memory without end) |

## What changes in the sound

- Clips up to 38 s come out bit for bit as before.
- On longer clips, a stem differs from what Build 81 made by 60 dB under the stem at the most (one minute of music, six stems). It comes from the noise floor, now read from a histogram in steps of a sixteenth of an octave instead of from every frame.
- The stems and the Residual still add up to the clip: off by less than −130 dBFS.

## Deferred

- Detect Tempo, Warp and Time & Pitch still read a whole clip into memory: about 2.6 GB for two hours of stereo, several times that while they work. The guard now watches Warp and Time & Pitch.
- Sections shorten what the disk must hold, not the time.

## Licences

No new dependency. Demucs v4 and demucs.cpp (MIT) and Eigen (MPL-2.0), as before.

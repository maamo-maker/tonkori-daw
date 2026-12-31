# Separate Stems, sooner

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| The network as one graph | The same models with the same weights. What was a chain of layers, each copying its sound into a new shape, is one sequence of matrix products with nothing copied between them | Self-test 271 |
| On the graphics processor | Where the Mac has one that gives the same stems, and sooner than its processors. Each model is tried there once on a made-up sound, by a second process, so that a fault in a driver could not end your session. If the two agree to 60 dB, and it is sooner, that model runs there from then on. If it ever fails in the middle of a job, the processors go on with that job | Self-test 271 |
| For Separate Stems, layers and the note editor's plug-in | All three run the same code | Self-tests 241, 271 |
| More at once, in less memory | A stretch of sound takes 0.6 GB in the model where it took 2.3. So an 8 GB Mac works on four at once, not one, and a Mac of 16 GB or more on eight. The dialog's figures for memory and time are new, and what it had learnt of your Mac's pace is forgotten | Self-test 241 |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| The same clip gave other stems each time | The library moves the sound by a chance amount before it is taken apart. Two runs differed by 37 dB under the sound. It moves it by the same amount now | Self-test 271 |

## Measured

On the Mac these builds are tested on (an M1 with three cores and no real graphics processor):

| | Before | Now |
| --- | --- | --- |
| A stretch of 7.8 seconds, one core | 18.6 s | 5.8 s |
| 26 seconds of music, Fast, two at a time | 103 s, 4.7 GB | 22 s, 1.4 GB |

With made-up weights the two agree to 111 dB under the sound there, and to 125 on Linux.

## What changes in the sound

The network gives what it gave to within 110 dB on the processors, and has to be within 60 dB on the graphics processor to be used at all. A clip you separated before comes out about 37 dB different, as it did each time you separated it again.

## Deferred

- A newer model. It comes only if it is clearly better on your own music.

## Licences

- ggml (MIT) was in the app already, for Speech to Text. Its Metal side is new.
- demucs.cpp (MIT) has two patches of ours: the network can be computed elsewhere, and the shift is always the same.

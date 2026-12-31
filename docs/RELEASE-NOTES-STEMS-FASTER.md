# Separate Stems, sooner

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| The network as one graph | The same models with the same weights. What was a chain of layers, each copying its sound into a new shape, is one sequence of matrix products with nothing copied between them | Self-test 270 |
| On the graphics processor | Where the Mac has one that gives the same stems, and sooner than its processors. Each model is tried there once on a made-up sound, by a second process, so that a fault in a driver could not end your session. If the two agree to 60 dB, and it is sooner, that model runs there from then on. If it ever fails in the middle of a job, the processors go on with that job | Self-test 270 |
| For Separate Stems, layers and the note editor's plug-in | All three run the same code | Self-tests 241, 270 |

## Measured

On the Linux machine these builds are made on, one stretch of 7.8 seconds, one core, weights made up:

| | By layers | As one graph |
| --- | --- | --- |
| Four stems | 45 s, 1.8 GB | 16 s, 0.4 GB |
| Six stems | 43 s | 16 s |

The difference between the two is 125 dB under the sound. The figures of a Mac come from its self-test (group 270).

## What changes in the sound

Nothing you could hear: every stem is the old one to within 120 dB on the processors, and has to be within 60 dB on the graphics processor to be used at all.

## Deferred

- A newer model. It comes only if it is clearly better on your own music.

## Licences

- ggml (MIT) was in the app already, for Speech to Text. Its Metal side is new.
- demucs.cpp (MIT) has one patch of ours: the network can be computed elsewhere.

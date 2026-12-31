# Separate Stems, sooner

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| The network as one graph | The same models with the same weights. What was a chain of layers, each copying its sound into a new shape, is one sequence of matrix products with nothing copied between them | Self-test 270 |
| On the graphics processor | Where the Mac has one that gives the same stems, and sooner than its processors. The app tries it once for each model on a made-up sound, compares the two to 60 dB, and keeps the answer beside the models. If it ever fails in the middle of a job, the processors go on with that job | Self-test 270 |
| For Separate Stems, layers and the note editor's plug-in | All three run the same code | Self-tests 241, 270 |

## Measured

FIGURES

## What changes in the sound

Nothing you could hear: every stem is the old one to within 120 dB on the processors, and has to be within 60 dB on the graphics processor to be used at all.

## Deferred

- A newer model. It comes only if it is clearly better on your own music.

## Licences

- ggml (MIT) was in the app already, for Speech to Text. Its Metal side is new.
- demucs.cpp (MIT) has one patch of ours: the network can be computed elsewhere.

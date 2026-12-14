# The loading image (13 Dec 2026)

The owner's brief: an image while Tonkori loads, a pastiche of all the elements that make up Tonkori, with the
logo somewhere, the credits as Mamoru Kobayakawa and a small copyright mark. He approved the design the same day.

## Built

- **The loading image.** It shows while the main window is built. The art includes:
  - the tonkori itself
  - the piano roll and its keys
  - an audio clip with its fades
  - the timecode with the loudness and true-peak bars
  - harmonic layers (Strata)
  - mixer strips
  - a microphone
  - the 7.1.4 speaker dome with a moving object
  - the Kelvin scale
  - the tree mark
- **The words.** "Tonkori DAW" and "Created by Mamoru Kobayakawa", with a small line under them:
  "© (year) Mamoru Kobayakawa · Version (version) · Build (build)".
- **Live loading steps.** The azure display shows each step as it happens: audio engine, plug-ins, Tonkori
  processors, session, interface.
- **Fade-out.** Once Tonkori is ready, it stays 5 s more so the image is seen (the owner's call). Then it fades out in 0.45 s. A click skips it at any time.
- **Robots.** The robot tests and the plug-in helpers never show it.
- **How it's made.** The art is `resources/splash.svg`, drawn by `tools/splash/gen_splash.py` from the same
  shapes as the approved design. Every word is drawn by the app in Instrument Sans and Geist Mono.
- **Tests.** Self-test group 190 checks:
  - the art fills its frame
  - each part is drawn where the design puts it (the name, credit, copyright line, tree mark, tonkori and
    timecode)
  - the display shows each step and is the azure screen
  - "ready" and a click both make it go
  - the robots never get it

## Fixed

- Nothing.

## Deferred

- Nothing.

## Dependencies and licences

- No new dependency. The faces are the bundled Instrument Sans and Geist Mono (SIL Open Font License).
- No engine patch.

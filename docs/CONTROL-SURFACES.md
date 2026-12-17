# Control surfaces (Build 56)

Tonkori works with HUI and Mackie Control surfaces over MIDI:

- **HUI:** Mackie HUI, and surfaces that emulate it.
- **Mackie Control:** MCU, MCU Pro, X-Touch and the many surfaces in MCU mode.
- **The Extender:** a Mackie Control Extender adds eight strips beside the main unit.

EUCON, Avid Control and Oasis are not supported: they need vendor agreements.

## Setting one up

1. Connect the surface and choose Transport > Control Surfaces....
2. Click Add Surface. Choose the protocol (HUI, Mackie Control or Mackie Control Extender), then the surface's MIDI
   input and output.
3. Click Apply. The line under the list says, for each surface, which ports it opened.

The surfaces belong to the Mac: they stay set up from session to session. A MIDI input used by a surface stops
reaching tracks, so its faders and buttons are never recorded as MIDI.

## What the surface does

**Strips.** The strips are the Mixer's, in order. Hidden tracks and basic folders are left out; routing folders
and VCAs are in. The display or scribble strips show the tracks' names: four characters on a HUI, six on a
Mackie Control.

- **Bank Left and Bank Right** move eight tracks; Channel Left and Channel Right move one.
- **An Extender** shows the next eight tracks and banks with the main unit.

**Faders** set the tracks' volume with the Mixer's fader law; the Mackie Control's master fader sets the
master's.

- **Touch.** Touching a fader is a touch of the volume, so automation in touch, latch or write records it.
- **Undo.** Each move is one step of Edit > Undo.
- **Motors.** They follow the volume, and leave a fader alone while your hand is on it.
- **No touch messages.** A surface that sends none gets a touch from its first move until 300 ms after its
  last.

**V-pots** pan. V-Select (pressing the V-pot) puts the pan back in the centre. The rings show the pan.

**Buttons.**

- **Mute, Solo and Record Ready** work as the track's own buttons do, with its link groups, safes and solo
  mode.
- **Transport:** Play, Stop, Record, Rewind and Fast Forward (shuttle 4x), Return to Zero, and Loop (Cycle on a
  Mackie Control).
- **LEDs:** the mute, solo and ready LEDs, and the Play, Stop, Record and Loop LEDs, follow Tonkori.

**Meters** show each track's level on the surface's twelve LEDs. Clip is 0 dBFS. Below that, the LEDs light at
−2, −4, −6, −8, −10, −14, −20, −30, −40, −50 and −60 dBFS.

## The protocols

`src/surfaces/Protocol.h` lists the messages. They come from the published descriptions of the HUI and Mackie
Control protocols, not from vendor documentation.

The self-test (groups 104 to 106) checks them against emulators of each surface in
`tests/SurfaceEmulators.h`, written apart from the codecs.

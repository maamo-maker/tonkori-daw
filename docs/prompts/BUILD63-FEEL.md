# Build 63, "Feel" (main line): smoother motion, a 3D keyboard, an analog touch

The owner's request (12 December 2026): smoother animation overall; the MIDI editor's keyboard with a better 3D
rendition while notes play; a better analog feel in general.

## Where it stands (Build 57)

- The UI moves on about 90 separate timers at their own rates (26 at 30 Hz, 7 at 15 Hz, 7 at 10 Hz, 12 at 4 Hz and
  others) and none is tied to the display's refresh (`juce::VBlankAttachment` is used nowhere). The playhead, meters
  and scrolling therefore step at 30 Hz or less and drift against the display's 60 or 120 Hz, which reads as stutter.
- The MIDI editor's keyboard (`src/midi/MidiEditorCore.h`, `class Keyboard`) is flat: filled rectangles, and a played
  key changes colour.

## What to build

1. **One clock for motion.** A `ui::Frame` service on `juce::VBlankAttachment` (the display's own refresh: 120 Hz on a
   ProMotion display, 60 Hz otherwise) that moving parts subscribe to: the playhead and the counters, the meters, the
   waveforms drawn while recording, scrolling and zoom, the Video Monitor's slates. Timers stay for slow work only
   (lists, file state).
2. **Drawn between updates.** The playhead's position is extrapolated from the transport's last position and its time,
   so it moves every frame; meters interpolate between the audio thread's values.
3. **Eased motion.** Zoom and scroll ease (critically damped, about 120 ms) instead of jumping; a view that is told
   where to go glides there.
4. **The keyboard in 3D.** Keys with depth: a lit top face, bevelled sides, the black keys raised with a shadow on the
   white keys beside them. A played key pivots down from its back edge as a real key does, by an amount and a light
   that follow the velocity, and springs back with a small settle on release; a key held by the sustain pedal stays down
   with a softer glow. Drawn with cached images per key state so it costs little.
5. **Analog touches.** VU needles with mass and the VU's ballistics (IEC 60268-17: 300 ms to 99 % of a step, 1 to
   1.5 % overshoot); PPM needles to their type's rise and fall; LEDs that glow and fade (an exponential decay) instead
   of switching; knobs and faders that move with a little weight when automation drives them (never when you drag
   them: your hand stays exact).
6. **A switch.** Settings > Appearance > Motion: Smooth (default), Reduced (no easing or springs, for those who want
   less movement, following the system's "Reduce motion" setting by default).

## Tests (written first)

- Frame pacing: over 10 s of playback in a test window, the playhead is redrawn on every display frame, and the gap
  between redraws never exceeds 1.5 frames (the frame times are recorded through the `ui::Frame` service).
- The VU needle's step response: 99 % at 300 ms within 10 %, overshoot between 1 and 1.5 %.
- The keyboard: a note-on of velocity 127 lowers the key further than velocity 40; release returns it to rest within
  250 ms; with the sustain pedal down it stays down until the pedal lifts.
- Reduced motion: no eased or sprung movement; the same final positions.
- The robots photograph the keyboard with a chord held, and the meters, for the owner to look at.

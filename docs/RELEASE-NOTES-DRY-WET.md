# What's new: Dry/Wet on every effect, and the Classic Console's knobs

Every effect now has a **Dry/Wet** control, as Ableton has on its devices: from 0% (the sound as it comes in) to 100% (the effect alone). You set it in the effect's window and see it on the insert slot. You automate it in the timeline, the same way as volume. And the Classic Console's long strips now always show their EQ and dynamics knobs.

## Built

| Item | Status | Tested by |
|---|---|---|
| Dry/Wet on every effect | **Built**: every effect on a track or bus gets Dry/Wet, 0 to 100%, 100% to start. This covers Tonkori's own effects and third-party plug-ins. Instruments have none, since they have no dry sound to blend. The sound as it comes in is delayed by exactly the effect's own delay, so the blend never goes out of phase, even with look-ahead effects. Moves glide across each audio block, so there are no clicks. At 100% you hear the effect alone, bit for bit; at 0% the input exactly. Engine patch `patches/0023-tonkori-dry-wet-on-every-effect.patch` | Group 144: 100% bit for bit; 0% equal to the track with no effect at all, with the effect's 240-sample delay; 50% half and half, sample for sample; automated from 0% to 100% it follows the line; a jump from 100% to 0% is ramped, no click; saved with the session; Edit > Undo |
| In the effect's window | **Built**: a Dry/Wet knob and its percentage in a bar above the effect's own window. Drag to set it, or double-click for 100%. With automation in Touch or Latch, dragging it records. | Robot (File menu): the knob is there at 100%; turned to 40%; Edit > Undo back to 100% |
| On the insert slot | **Built**: when Dry/Wet is below 100%, the slot shows the percentage after the effect's name, in both mixer views and on the track. | Robot: the slot reads 40% |
| In the timeline | **Built**: right-click a track, or its mixer strip, then Automation > Dry/Wet Lanes > (the effect). A Dry/Wet lane opens under the track, like the Volume lane. Draw on it, or record it. It is also in each lane's parameter list, and a clip envelope can draw it over a clip, as in Ableton. The engine's older "Dry Level" and "Wet Level" pair no longer shows in these lists; Dry/Wet replaces it. | Robot: the menu item opens the lane |

## Fixed

| Item | Status | Tested by |
|---|---|---|
| The Classic Console showed its strips "without the long channels exposing the knobs" (the owner, 14 Dec) | **Fixed**: in a short mixer (docked, a short window, or a larger Window > Text Size), each module folded to its header. Now a long strip always keeps its full height: modules with their knobs, inserts, sends, pan, and the fader at full travel. When the mixer is shorter, it scrolls up and down as well as across. Turning Window > Classic Console on makes a floating mixer as tall as the strips need, up to the screen's height (it stopped at 900 points before). | Robot (screenshots): docked and short, every channel's EQ and dynamics knobs shown and the strips scroll; the same at Text Size Largest; floating, the window as tall as the strips or the screen |

## Deferred

Nothing.

## Tests

- New group **[144]** (`tests/DryWetTests.inc`); robot steps in the File menu and screenshot runs.
- Linux, 14 Dec: the full self-test, 1956 checks passed, 1 failed. The one failure is the known Linux-only MXF IMX 50 check (this Linux build's FFmpeg has no MPEG-2 encoder; it passes on the Mac). Group 144: 9 of 9. Robots: File menu 83 of 83, menus 1414 of 1414, screenshots 29 of 29. In one earlier menus run, the import-Cancel step finished its conversion before the robot pressed Cancel; it passed on the rerun.
- No new dependencies, so no new licences.

## Try it on the Mac Studio

1. Put an effect on a track, for example Plug-ins > Tonkori Built-in > Dynamics > Dynamics, and open its window. **Dry/Wet** is in the bar along its top. Turn it to 50%.
2. Look at the insert slot in the mixer: it reads 50%.
3. Right-click the track > Automation > **Dry/Wet Lanes** > the effect. Draw a line from 0% to 100% across a few bars, and play: the effect fades in.
4. Turn on **Window > Classic Console**, then tick Window > Dock Mixer, or choose Window > Text Size > Largest. Every strip still shows its EQ and dynamics knobs; scroll down to reach the faders.

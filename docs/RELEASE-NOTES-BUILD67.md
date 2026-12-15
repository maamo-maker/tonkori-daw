# Build 67: the mixer reads at a glance

The mixer is now a desk of three rows: tracks and inputs on top, buses and returns in the middle, the outputs at the
bottom. The Control Room and a sidebar stand at the right. Every strip has the same parts in the same order. Each
colour means one thing. The meters are exact, and a blue backlit display shows the state you read.

## Try it

1. **Window > Show/Hide Mixer** (Command-Option-M). The mixer opens in its own window, sized for the desk. If it shows
   the long strips instead, **Window > Classic Console** is ticked: click it once.
2. Play a session. A track's meter listens **before** its fader; a bus's and the main output's listen **after** theirs.
3. Click the small arrow at the foot of a strip: it folds to its meter. Click again to open it.
4. Click **Fold** on a band's header: the band becomes a row of meters. **Open** brings it back.
5. In the sidebar: **Wide** strips, **Fold inserts**, **Fold sends**, **RMS +3 dB**, **Overs**. The same are under
   **Window > Mixer Layout**.
6. **Track > Pan Law**: linear (the default), or a centre of −3, −4.5 or −6 dB. Edit > Undo takes it back.
7. On a fader: drag the cap; **Shift**-drag moves 0.05 dB a step; double-click or **Command**-click returns to 0 dB.
   Double-click the level under the fader to type one (to 0.01 dB).
8. **Window > Classic Console** still shows the long strips with their EQ and dynamics modules.
9. **Settings > Appearance**: pick any scheme with the mixer open. The desk redraws in it at once.
10. **Window > Text Size > Larger** or **Largest**: the whole mixer grows, a quarter or a half bigger, text and all.

## Built

- **Strip anatomy.** Name tile (the track's colour along its top), routing, four insert slots, sends, pan, mute and
  solo, record and input monitoring, the fader with its scale and meter, the level and peak figures, the fold arrow.
  At 100 percent: 64 points wide (88 wide, 20 folded), fader travel 200, no text under 10 points.
- **State colours.** One vocabulary, defined once, supplied by each scheme: mute; solo and every other change to what
  you hear (input monitoring among them); cue; record; a held fader group; the bus band; the output band. Selected
  strips have no hue: a brighter tile and a light rim. Off keeps its shape in grey; lit is a luminous fill.
- **The lint.** A self-test reads the mixer's drawing code: no colour typed in outside the scheme tables, and every
  use of a state colour names its meaning on the same line.
- **Every scheme.** The desk takes its colours from the scheme you pick: Paper, Concrete, Glass, Dusk, Larch, Ink,
  Slate and Signal, and the Auto choices. Only the display keeps its own blue, as a backlit display does.
- **Contrast.** Every text the mixer draws reads at 4.5:1 or better in every scheme, 7:1 in Signal.
- **The meters.** Exact sample peak. True peak on every output meter, in 64-bit, never under the sample itself:
  16x at 44.1, 48 and 88.2 kHz, 8x at 96 and 176.4 kHz, 4x from 192 kHz. Worst under-read below 26 kHz: 0.042 dB.
  Exact RMS over 300 ms, plain or with the +3 dB alignment. Overs from 1 to 10 full-scale samples in a row (the
  over stays lit until you click the meter). Bars move every display frame; figures change twice a second.
- **Where meters listen.** A new engine patch (0030) gives the volume stage a tap before and after the fader. The
  meters hear only what plays: an export or a freeze running beside playback never reaches them.
- **The backlit display.** Near-black ink on a lit blue panel, in a dark bezel; a warning is a reversed block. One
  in the top bar (which mix the faders show), one in the Control Room (the main output, its level, the meters'
  reference, an over), one in the sidebar (the mix, the pan law, the RMS reading, the overs). It never takes a click.
  In Signal it is black on a lighter, flat panel.
- **Crisp drawing.** Every edge lands on a whole device pixel at 100, 150 and 200 percent.
- **Folding.** A strip folds to its meter; a band folds to a row of meters; inserts fold to one line; sends fold
  away. A short window shortens the faders first, then folds the outputs and the buses; a docked mixer scrolls.
- **Pan law per session.** Linear by default, so the unity path stays bit-exact; −3, −4.5 or −6 dB per session,
  applied to every track and bus (and to tracks added later), kept with the session, one undo step.
- **Fader resolution.** Any level typed to 0.01 dB; a Shift-drag moves 0.05 dB a step at unity and everywhere.
- **The master's loudness meter** now stands in the Control Room. Its VU stays in the Meter Bridge and on the
  Classic Console.

## Fixed

Found by the owner on the first Build 67 app:

- **Text Size did nothing to the mixer.** Its text stayed at its smallest at Largest. The mixer now grows with
  Window > Text Size: as designed at Standard and Large, 1.25 times at Larger, 1.5 times at Largest (labels then
  15.75 points). It grows whole, so every part keeps its proportions and its text stays inside it. Edges stay on
  whole pixels at every size on a Retina screen, and at all but Larger on a standard one.
- **"Full view" at the top looked like a button and did nothing.** It was a name for a view the mixer doesn't have
  yet (Simple and Full come with Build 70). It's gone; the top bar shows the mixer's name and its display.

## Deferred

- **Mixes, Trim and No Trim, one undo stream** (Build 68): the sidebar's display already says which mix the faders show.
- **The Control Room's controls** (Build 69): monitor section, cue, PFL and AFL, talkback, listenback, snapshots,
  autosave. In this build the Control Room shows the main output and its loudness.
- **Headroom, plug-in refusal, remote rights, Simple and Full, layout presets** (Build 70).
- **Gain reduction on the strip meter.** The meter draws it, but no dynamics processor hands it to the strip yet.
- **Inputs as strips of their own.** An input is metered through the track it plays into, before that track's fader.
- **The display in the transport, the loudness meter, recording, the audio interface panel and sync.**
- **Best in field, by build:** continuous 64-bit gain with the mix model (68); snapshots with fade times, mix passes
  kept as versions, the monitor section's 24 speakers and 8 cue mixes, speaker delay to 1,000 ms (69); the routing
  grid, the measured round trip, delay compensation proven at 192,000 samples (70).

## Decisions taken

- True peak runs at the next factor up at 88.2 kHz (16x) and 176.4 kHz (8x). At 8x and 4x those rates lose 0.058 dB
  at 26 kHz on their own grid, over the 0.05 dB target.
- An over is 3 full-scale samples in a row unless you choose otherwise; full scale is the largest 24-bit code.
- RMS reads plain unless you choose the +3 dB alignment.
- The fader's fine drag is Shift and its reset Command-click, because Option already gives the 0.1 and 0.01 dB steps.
- The desk keeps its own window size, separate from the Classic Console's.
- The gain reduction line shares the mute hue, as drawn in the plan; it is the one hue a meter shares with a state.

## Tests

- Self-test groups 170 to 178, written before the code (they failed 61 checks against stubs, then passed):
  meters, placement on a playing session, readouts, state colours and the lint, contrast, crisp drawing read back,
  anatomy and folding, the display's rules and colours, pan law and fader resolution.
- The menus robot's new mixer steps: the three bands, every strip's parts, the displays' places, a playing track's
  meter before its fader and the output after, folding a strip and a band, Wide and Fold inserts, Track > Pan Law
  with its undo, whole pixels at 150 percent, the desk in each of the eight schemes (a picture of each), Text Size
  Largest growing the desk by half, and a top bar with nothing on it that looks like a button and does nothing.
- The two fixes above each got their check first, which failed on the build the owner tried.
- Run on Linux: the groups above, group 69, the menus, filemenu and midi robots, and the Mac-traps check.

## Licences

No new dependency. The build rests on JUCE (AGPLv3) and the Tracktion Engine (GPLv3), with Tonkori's engine patch 0030
under the engine's licence. The mixer's type is Instrument Sans and Geist Mono, both under the SIL Open Font
License 1.1, as before.

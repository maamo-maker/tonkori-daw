# Sepia: a cuttlefish that hides a sound, or shows it

A new Tonkori effect, the fifth of the animal series. It listens to the other tracks. Turned one way, the sound lies behind them and nothing of it sticks out. Turned the other way, it moves to the places they leave open and is heard, without being louder. Its window is a cuttlefish in three dimensions, and its living skin is the sound.

It starts from Mesonych's branch (#129), so this pull request holds #127's, #128's and #129's changes too until they are merged.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Creative & Multi-FX > Sepia**.

**Try it:**
1. Put Sepia on a pad, a guitar or a voice. In the bar at the bottom of its window, choose the track or bus it has to live with. Press Play, and the weed behind the animal grows: that is the other track, low pitches at the left.
2. Drag **the body** down. It takes the sand's colour, and the sound slips under the others.
3. Drag it up. It raises its arms, and the sound comes through where the others leave room.
4. Double-click the body, then drag **the fin** up. Dark bands pass over its skin, and you hear them pass through the pitches.
5. Drag **the funnel** under its head up, on drums. Each hit leaves its ink and darts aside.
6. **Presets**: Pad Behind Everything, Voice Through Guitars, Bass Round the Kick, Left Against Right, Ink on Every Hit.

## Built

| Part | What it does | How it was tested (group 279) |
|---|---|---|
| Hide | At each pitch, what stands higher than the others is drawn in until it lies as far under them as asked | Each octave from 100 Hz to 12.8 kHz lies 3 or 12 dB under, as asked, within 0.1 dB. What lay lower already is let be. Never more than Range |
| Show | It gives up the places the others fill and grows where they are thin | Beside others that fill 200 Hz to 1 kHz it gives up 11.9 dB there, and grows by 2.9 dB under them and 1.2 dB over them. As loud as it was within 0.02 dB |
| The others stop | It waits for 1.5 seconds and comes out | Hidden at 0.9 s, back within 0.05 dB later. With no others it is untouched |
| Three patterns | Uniform, Mottle and Disruptive, as the animal has | Uniform: the octaves move alike. Mottle: patches as wide as asked. Disruptive: a sound's beginning 16 dB to one side, the rest 20 dB to the other, the next patch the other way about, and as strong as it was |
| The wave | A dip that travels through the pitches: up, down, left against right, or out from the middle | Its speed and its way; over 15 dB deep; the sound as loud on the whole within 0.6 dB; on the same beat of every bar |
| The ink, the jet | Each hit leaves a dark copy of itself hanging, and the sound darts aside and returns | At the hit's own pitch, for the time asked, its high end first. Left and right in turn |
| The window | The animal, its living skin, the weed and the ink, drawn by the plug-in's own code | See below |
| 14 presets, a manual section, a robot step | | Group 115. The robot's Sepia step, in Ink and Paper, runs on this pull request |

**64-bit throughout.** It is delayed by 48 ms at 48 kHz, which the app makes up for.

**Its skin is the sound.** Every point of the skin knows its place along the body, its side, and how far its colour cell must open to cover it. The window opens and shuts those cells as the plug-in turns each pitch down or up: low at the tail, high at the arms, left channel on its left side and right channel on its right. The picture under them is drawn once; the skin is laid over it as the music plays.

**The animal.** A broad flat mantle, a fin like a skirt all round it with waves running in it, eight arms with suckers, eyes whose pupil is a W, and skin that rises in points as it hides. It wears the three patterns real ones have, with the white square and the bars. It lives over sand with stones and shell, under the net of light a rippled surface throws. Every surface comes from formulas, with no photograph, scan or model of anyone's. Its skin and patterns follow Reiter et al. (Nature, 2018), Hanlon et al. (Philosophical Transactions B, 2009) and How et al. (Frontiers in Physiology, 2017).

## Fixed after the first run on the Mac

- **Sepia did not rest in the middle of Hide or Show on the Mac.** The knob's own arithmetic leaves 0.0000015 there on the Mac's processor, so the sound went through Sepia and came out 0.000000007 different. Now the middle is exactly nothing, and what leaves is what came in, to the bit.
- **Two paintings of one moment could differ**, in Pallium's, Mesonych's, Sepia's and later animals' windows, when a new picture was ready in between. A new picture is now taken up between two paintings, never during. A test holds it.
- **How such faults are found from now on:** the test bench also builds the animals to multiply and add in one step, as the Mac's processor does. It then gives the Mac's own number for the fault above, and all the animals pass there now.

## How it was tested

On the Linux test bench, before this pull request:
- Group 279: 40 checks, all pass. It holds the picture to the same bytes each time, every part under the pointer, one gesture for each drag, the skin to the sound on each side, and words that read at 5.3 to 1 or better in all 8 colour schemes.
- Groups 115 (presets), 199 (every control moved while playing), 224 (reset), 250 and 251 (every plug-in's window, Bypass and every control): all pass. The manual's own check: 0 faults.
- The memory and undefined-behaviour checkers over the whole group: 40 checks, no report. The thread checker over the window: nothing in its own code; six reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound (stereo, 48 kHz, one core of the test bench): 0.1 % at rest, 0.8 % hiding, 1.8 % with every part on. At 192 kHz with every part on, 8.1 %.
- Cost of the picture: four to five seconds for the finished one after the window opens on the test bench, and a rough one at once. Its living skin and the weed are laid down in 12 ms.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has listened to Sepia on the studio's speakers, and hiding and showing are to be judged in a real mix.

## Deferred

- Sepia on a video track.
- The nautilus and the octopus.
- A search of the Canadian Trademarks Database for the name. No audio product called Sepia was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the windows: they come from the next edition's run of the app.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.

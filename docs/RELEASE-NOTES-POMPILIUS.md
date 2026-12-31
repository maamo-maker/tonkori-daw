# Pompilius: a nautilus that is a room

A new Tonkori effect, the sixth of the animal series. A nautilus's shell is a row of chambers wound into a spiral, each larger than the last by the same amount. This is a room of that shape. The small chambers ring as notes, the large ones answer as echoes, and at 800 m the shell gives way and all of it falls on the bar. Its window is a nautilus in three dimensions, cut open, and each chamber is lit by what sounds in it.

It starts from Sepia's branch (#130), so this pull request holds #127's, #128's, #129's and #130's changes too until they are merged.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Creative & Multi-FX > Pompilius**.

**Try it:**
1. Put Pompilius on a drum track and press Play. After each hit the light runs round the spiral, and you hear it go round.
2. Drag **the shell** down. It sinks, the room tightens, and its pitch rises. At 800 m it gives way.
3. Double-click the shell. In **When it gives way**, choose **Every 2 bars**. The whole room falls in on the bar, and grows again from the middle.
4. On a voice, drag **the hood** down. The room holds back while the voice sings and comes out in its pauses.
5. Turn **Chambers** to 8 and **Ring** up on a guitar. The chambers ring along, a perfect fourth apart.
6. **Presets**: The Shell, Voice, and Then the Room, Falls on the One, Strings Tuned in Fourths, Shell on a Send.

## Built

| Part | What it does | How it was tested (group 280) |
|---|---|---|
| The chambers | Up to 32 in a row, each longer than the last by one ratio, from 5 : 4 to 7 : 5. What does not stay in one goes on to the next | The smallest rings on its note within 0.02 cents. Each is longer by the ratio, within 0.8 samples after 14 of them. The room is about as loud as what goes in, with 6 chambers or 28 |
| Ring, Pearl | How long they ring, and how bright | 99.6 dB a second where 99.1 is asked, 24.9 where 24.8 is |
| The liquid | It fills the chambers from the outermost in, as slowly as the tube lets it, and makes them dark and short | 26 % after half a second of two. A second after a click a full shell has fallen 23 dB, an empty one 13 |
| The depth | The walls draw in: the room is smaller and higher | 5.4 semitones up at 400 m and 11.8 at 790 m |
| It gives way | At 800 m, before every bar, every 2, 4 or 8 bars, at a loud hit, or when you press it. Crushed from the outside in, grown again from the inside out | It swells by 12 dB, is loudest 15 ms before the bar, and then there is nothing (-152 dB). It is never louder than the loudest that came in |
| The winding | Each chamber stands where the spiral has turned to | From 21 dB to one side to 7 dB to the other |
| The hood | The room holds back while the sound goes on | 27 dB down while it does, back within 3.4 dB when it stops |
| The window | The animal, its lit chambers, the liquid and the open water, drawn by the plug-in's own code | See below |
| 14 presets, a manual section, a robot step | | Group 115. The robot's Pompilius step, in Ink and Paper, runs on this pull request |

**64-bit throughout,** and no delay, so you can play through it live. With Room at 0 % the output is the input to the bit.

**The light is the sound.** Every point of the shell knows which chamber it belongs to. The window lights each chamber by what sounds in it, blue in the small ones and amber in the large, and lets the silent ones stand back. The picture under it is drawn once, and the light is laid over it as the music plays.

**The animal.** A shell with flame stripes, cut open to show its walls, the tube that runs through them and mother-of-pearl that changes colour as you turn it. A leathery hood, 44 arms that wave, an eye, and the funnel it swims with. It has as many chambers as your room, and widens by your ratio. Every surface comes from formulas, with no photograph, scan or model of anyone's.

**What is true of the animal.** The spiral widens by about 4 to 3 with each quarter turn (Falbo, College Mathematics Journal, 2005; Bartlett measured eighty shells in 2018 and found 1.31). It is not the golden ratio. Living shells in a pressure chamber held to 785 and 827 m, and then collapsed at once (Kanie et al., 1980 and 1981).

## Changed for all the animals

- Some animals number their parts. That number is no longer averaged where two parts meet, so the light has a clean edge there. The other animals' pictures are the same as before.
- A part can be pulled down for more, as the shell and the hood are. The hint under the pointer says so.

## Fixed after the first run on the Mac

- **Sepia did not rest in the middle of Hide or Show on the Mac.** The knob's own arithmetic leaves 0.0000015 there on the Mac's processor, so the sound went through Sepia and came out 0.000000007 different. Now the middle is exactly nothing, and what leaves is what came in, to the bit.
- **Two paintings of one moment could differ**, in Pallium's, Mesonych's, Sepia's and later animals' windows, when a new picture was ready in between. A new picture is now taken up between two paintings, never during. A test holds it.
- **Pompilius:** the middle of Small or Large is exactly the middle on the Mac too.
- **How such faults are found from now on:** the test bench also builds the animals to multiply and add in one step, as the Mac's processor does. It then gives the Mac's own number for the fault above, and all the animals pass there now.

## How it was tested

On the Linux test bench, before this pull request:
- Group 280: 40 checks, all pass. It holds the picture to the same bytes each time, every part under the pointer, one gesture for each drag, the light to the sound, and words that read at 6.3 to 1 or better in all 8 colour schemes.
- Groups 115 (presets), 199 (every control moved while playing), 224 (reset), 250 and 251 (every plug-in's window, Bypass and every control): all pass. Group 199 found that the shell fell in too loudly, 3.6 dB over; it is now quieter and lands closer to the bar.
- The manual's own check: 0 faults.
- The memory and undefined-behaviour checkers over the whole group: 40 checks, no report. The thread checker over the window: nothing in its own code; five reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound (stereo, 48 kHz, one core of the test bench): 1.1 % with 8 chambers, 3.2 % with the 24 it opens with, 5 % with 32 and every part on. At 192 kHz, 13 % and 20 %: with many chambers at that rate, freeze the track or put one Pompilius on a bus.
- Cost of the picture: about a second for the finished one on the test bench, and a rough one at once. The light in its chambers is laid down in 13 ms.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has listened to Pompilius on the studio's speakers.

## Deferred

- The octopus, the last of the series, which is next.
- A search of the Canadian Trademarks Database for the name. No audio product called Pompilius was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the windows: they come from the next edition's run of the app.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.

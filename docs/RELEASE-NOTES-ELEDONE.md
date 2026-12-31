# Eledone: an octopus whose arms share out a sound

A new Tonkori effect, the seventh and last of the animal series. An octopus's arms hold four times as many nerve cells as its brain, and each can act by itself. Eledone takes a sound apart into eight, by pitch or by hit, and gives each arm a share. Each has its own place, level, pitch and delay. A hit in one runs on to the others, they stir by themselves as much as you allow, and they catch hits and hold them. Its window is a curled octopus in three dimensions, sitting on the sea bed, with each share as a light in the curl of an arm.

It starts from Pompilius' branch (#131), so this pull request holds #127's to #131's changes too until they are merged.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Creative & Multi-FX > Eledone**.

**Try it:**
1. Put Eledone on a drum loop and press Play. Each arm holds its band as a light, blue for the lowest to white for air.
2. Drag **an arm** to the side, and its band goes there. Drag it up or down for its level. Its pitch and delay come up at the lower right.
3. **Click an arm.** It says its last hit again, and you see and hear the touch run round.
4. Drag **the web** between the arms up. Now every hit runs on by itself.
5. Drag **the eyes** up. The arms stir on their own, and their lights swing away and come back.
6. In **How the sound is shared**, choose **By hit**. Each hit goes to another arm.
7. **Presets**: Loop Comes Alive, Fill Runs Round, It Holds the Snare, Bass Stays Put, Eight Wills.

## Built

| Part | What it does | How it was tested (group 281) |
|---|---|---|
| Shared by pitch | Eight bands. Together they are the sound | Flat from 25 Hz to 20 kHz within 0.01 dB. What lies two arms away is 64 dB down |
| Shared by hit | Each hit goes to one arm alone, the third one round from the last | In that order over 16 hits. An arm alone holds every eighth hit, and nothing of the others |
| Each arm | Its own level, place, pitch and delay | Pitch an octave down to an octave up: within 0.01 cents, all else 34 dB under. At one pitch, a tone between two arms stays whole |
| The touch | A hit in one arm lets the others say their last hit again, one after the other | At 50 % it reaches the next arm 80.2 times in 100, the one after 32.7, the third 13.9. In the animal: 80, 33 and 13. It comes when asked, within 1.5 ms |
| The cords | A hit or a stirring in one arm moves the third one round, and so on through all eight | All seven others move, in that order |
| The will | The arms stir by themselves: places, levels, or pitches too | None at 0 %. At 100 % every arm, and the sound is as loud within 0.6 dB |
| The grip | An arm catches a hit and holds it, going round, while the rest goes on | Every 100 ms as asked, softer each time, and gone after a second |
| The window | The animal, its eight lights, the touch that runs over its skin, and the sea bed, drawn by the plug-in's own code | See below |
| 14 presets, a manual section, a robot step | | Group 115. The robot's Eledone step, in Ink and Paper, runs on this pull request |

**64-bit throughout,** and no delay of its own. With every arm in the middle and nothing asked, the output is the input to the bit.

**The arms are the controls.** An arm is moved two ways at once: across for its place, up or down for its level. It points to where its share is placed and lifts its tip higher the louder it is held. The arms sit in the order of their places, so none crosses another, and what runs from arm to arm goes round where you see it and hear it.

**The animal.** A round mantle, two raised eyes with a level bar for a pupil and one wart over each, eight arms with a single row of suckers, tips that curl, and a web for the first third of the arms. That is the curled octopus, *Eledone cirrhosa*, as it is described (MarLIN; FAO). It throws its shadow on the sand, and its lights fall on its skin and on the ground. Every surface comes from formulas, with no photograph, scan or model of anyone's.

**What is true of the animal.** The touch's odds and times are from a study in iScience (2023). The nerve cords that pass by two arms and join the third are from Kuuspalu et al., Current Biology (2022).

## Fixed, in all the animals' windows

- **A window closed in its first seconds made the app wait** until the water or the sea bed behind the animal was drawn, over two seconds on the test bench. It now closes within 5 ms. Turning the animal in those seconds follows the hand at once too.

## Changed for all the animals

- A part can now be moved two ways at once, and clicked. The other animals' parts move as before.

## Fixed after the first run on the Mac

- **Sepia did not rest in the middle of Hide or Show on the Mac.** The knob's own arithmetic leaves 0.0000015 there on the Mac's processor, so the sound went through Sepia and came out 0.000000007 different. Now the middle is exactly nothing, and what leaves is what came in, to the bit.
- **Two paintings of one moment could differ**, in Pallium's, Mesonych's, Sepia's and later animals' windows, when a new picture was ready in between. A new picture is now taken up between two paintings, never during. A test holds it.
- **Pompilius:** the middle of Small or Large is exactly the middle on the Mac too.
- **Eledone** would have had the same fault as Sepia in the middle of each arm's Level, Place and Pitch. It was found before its run.
- **How such faults are found from now on:** the test bench also builds the animals to multiply and add in one step, as the Mac's processor does. It then gives the Mac's own number for the fault above, and all the animals pass there now.

## How it was tested

On the Linux test bench, before this pull request:
- Group 281: 42 checks, all pass. It holds the picture to the same bytes each time, every part under the pointer, one gesture for each drag, each light to its share, and words that read at 5.2 to 1 or better in all 8 colour schemes.
- Groups 115 (presets), 199 (every control moved while playing), 224 (reset), 250 and 251 (every plug-in's window, Bypass and every control): all pass. The manual's own check: 0 faults.
- The memory and undefined-behaviour checkers over the whole group: no report. The thread checker over the window: nothing in its own code; five reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound (stereo, 48 kHz, one core of the test bench): 1.3 % with nothing asked, 1.4 % as it opens, 2.9 % with every part on. At 192 kHz, 5.4 to 12 %.
- Cost of the picture: about two seconds for the finished one after an arm is moved, on the test bench, and a rough one in a quarter of a second. The lights are laid down in 16 ms.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has listened to Eledone on the studio's speakers.

## Deferred

- The animals on video tracks: the later stage for each.
- A search of the Canadian Trademarks Database for the name. No audio product called Eledone was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the windows: they come from the next edition's run of the app.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.

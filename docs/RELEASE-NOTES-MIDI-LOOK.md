# What's new: the MIDI editor's look

The owner, 30 Dec 2026: "add a better 3d interface for the midi editor as well. Make it look more beautiful and efficient."

The editor had the app's relief already (one light from above; floor, plate and control; shadow joints; what is on gives light). This change keeps to those rules and adds what its pictures lacked. Each line under Built was measured in the editor's own picture, in a night scheme and a day scheme, and failed on the editor as it was (self-test group 253, 19 checks).

It comes after #118 (the editor's audit, Quantise and the pencil) and contains it.

## Built

| Item | What it does |
|---|---|
| The floor tells its rows apart | A black key's row is a lane sunk a little into the floor: darker than a white key's by the same step in every scheme. Before, the two tones were 2 to 4 % apart; on the dark schemes (Dusk, Larch, Ink, Slate, Signal) the rows could hardly be told apart, and a pitch was read off the keys alone |
| The row under the pointer is lit | Across the whole floor, in one tone lighter than any row. Its key is lit too and says its name (A#4), whichever key it is. With the pencil, you see the pitch you are about to draw on |
| A note has a body | Its face turns a little from the light towards its foot, as the app's buttons do, and its shadow reaches the floor. It was one flat tone with a lit hairline |
| The notes that sound give light | While it plays, each note the playhead is in is a lamp of its own colour, and dark again when the playhead has passed. The keys already went down with them |
| The white keys have a front | By the rows they turn down, away from the light. They were one flat sheet up to the joint |

## Unchanged

| Item | Note |
|---|---|
| Speed | A clip of 2,000 notes is drawn as fast as before: the notes are stamped from pictures made once for each kind, and the row's light is one strip. On the Linux box the middle time of each of group 229's measures is what it was |
| Settings > Appearance > Relief: Flat | Notes are one tone and the keys have no front, as before. The floor's rows still stand apart |
| What is written on a note | Reads as it did (measured: the name's ink against its face) |
| Selection | The ink's hard, lit edge, as before. A sounding note's light is its own colour, so the two are not mistaken |

## Deferred

| Item | Why |
|---|---|
| The drum grid's hits lit while they sound | The piano roll first; the drum grid draws its hits its own way |
| The toolbar in groups, with joints between them | It has no width to give at the app's opening size: every control would be squeezed |
| The ruler, the overview and the chord strip | Not touched. The owner's eye on this change first |

## How it was tested

- Group 253, new: 19 checks on the editor's pictures, in the schemes Ink (night) and Paper (day), the floor's rows in all eight schemes. On the editor as it was, 11 of the first 17 failed; the 6 that passed hold what must not change (a note's name reads, nothing stays lit when the pointer leaves, the speed). The two for the notes that sound were written with it.
- Groups 229 (the editor's speed, and its picture kept piece by piece against one drawn afresh), 230, 8, 43 and 252: pass as before on the Linux box. The six groups together: 441 checks, none failing.
- The editor driven at random on the Linux box (presses, drags, moves of the pointer, keys, menus, views, sizes, Undo and Redo), 6 runs of 6,000 steps: no fault.
- Under the address sanitizer on the Linux box: groups 253, 252 and 229, and two such random runs. No report. (Group 229's time limits do not hold there: the sanitizer makes everything some ten times slower.)
- On the Mac, the first full run: group 253 passed, all 19, and group 229's speed and picture checks with it. Of 4,243 checks in all, one failed: the source's rule that nothing asks juce::String for zero decimals, on two lines that came with #118. They are corrected there and here.
- Before and after pictures of the editor, drawn with the app's own look and faces, went to the owner with this change.

## Where it is

A MIDI clip opened (double-click it). Move the pointer over the notes: its row lights, and its key says its name. Press Play: the notes light as the playhead reaches them. **Settings > Appearance > Relief** sets how much depth is drawn.

## Licences

No engine patch and no new dependency.

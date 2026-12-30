# What's new: the MIDI editor's grid, Quantise and Humanise, the pencil, and an audit of the editor

The owner, 30 Dec 2026: audit the MIDI editor and fix its faults; quantise and grid choices (1/4, 1/8, 1/16, 1/32, 1/64 and so on) as in the editor he works in every day; Quantise and Humanise on the right-click as well. Later that day: make sure the pencil, the Draw function, is present in the editor's interface.

Every line under Fixed has a check that failed on the editor as it was, and every line under Built a check driven as a hand drives it: a right-click, an item chosen, a button, a key (self-test group 252, 108 checks; the MIDI robot does five of them in the app).

## Fixed

| Fault | Now |
|---|---|
| Two clips open in the editor and the second brought to the front, then the editor closed: the next change of that clip, a move in the arrangement, ended the app. The clip kept the closed editor as its listener | The editor listens to each open clip through a handle of its own, to its end |
| In the same case the clip that had been in front was heard no more: a note taken out of it (an Undo) stayed among the selected ones, and a double-click on the keys read it | Every open clip is heard, whichever is in front |
| A menu left open while its editor closed: an item chosen from it worked on the editor that was no more | Every menu of the editor does nothing once its view has gone |
| Quantise by the starts changed the length of short notes: a 1/64 hat quantised to 1/4 came out 1/16 long | A note keeps its length, however short |
| Two notes of one pitch quantised onto the same line stayed there, one on the other: heard as one, the second out of reach | One note is left. A note moved into the next one of its pitch ends where that one begins. Humanise does the same |
| Quantise by the ends made a note a whole grid step long when its end came near its start, its end off the grid | The end goes to its line; one that would land on its start goes to the next line |
| The grid's 1 bar was four beats in any metre: in 3/4 its lines stood off the bars, and notes went to them | A bar is as long as the clip's metre makes it: for the grid, for Quantise, for the panel's Quantize and Set Length |
| Zoomed out, the piano roll drew no grid line at all, not a bar's (a clip of 16 bars opens so with the grid at 1/16). The drum grid drew every line, a grey wash | The lines thin out: every second or fourth, then beats, then bars. Notes still land on the grid chosen |
| A narrow editor cut its toolbar off. In its own window as it opens (1240 wide) the lane's box was three pixels wide; at 1100 MIDI Tools, Fold and Ghosts were gone | Every control shown has its width. What does not fit is under a button at the toolbar's end, the least needed first |
| Cmd 3 from 1/32 or 1/64 gave 1/16 triplets, wider than what it came from, and Cmd 3 again 1/16: the value was lost | 1/32 and 1/64 have triplets; Cmd 3 again gives back the value it came from |
| Each time a clip was opened its grid was 1/16 with Snap on, and Quantise's settings were as new | Each clip keeps its grid and Snap for as long as the session is open; Quantise's settings hold for every clip. Neither is a change of the session |
| Humanise in the panel (Seed 1 to 99): the first note always went early, and softer, by all it could | Early or late, louder or softer, by chance |
| Notes could be put before a clip's first beat, where the engine keeps none: a Cmd-click or a double-click there, a drum hit, a Draw drag before a clip that begins later in the session. Moved afterwards, such a note leapt to the first beat | Nothing is drawn before the first beat; a Draw drag from before it begins at it |
| In the score, the letters A to G put their notes in at the start of the session: in a clip that begins later, far before it, where nothing shows or plays them | They go in at the editor's cursor when it is in the clip, else at the clip's first beat. The clip grows a bar at a time to take what is entered past its end, as Step does |
| A right-click on a drum hit did not choose it, so the menu worked on every note. The score had no right-click menu | The hit under the mouse is chosen, as in the rows. The score has the notes' menu |
| A clip deleted while its editor was open (or its track deleted, or its making undone): the editor stayed open on it. What was drawn there played nowhere. With the making undone, one note drawn ended what Redo could bring back, the clip with it; a note deleted there stayed among the selected ones | The editor closes when its clip leaves the session. Edit > Undo brings the clip back. With several clips open, the one that left leaves the editor and another takes the front |

## Built

| Item | What it does |
|---|---|
| Right-click > Quantise: 1/16 | Quantises at once, to the value its name shows. Cmd U and Q do the same |
| Right-click > Quantise to | The editor's grid, or 1 bar, 1/2, 1/4, 1/8, 1/16, 1/32, 1/64, their triplets and dotted values. Chosen and done in one step of Undo, and kept for Cmd U and the button. Below them: starts and ends; gently (75, 50, 25%); with swing (25, 50, 66, 100%) |
| Right-click > Quantise Settings... | The dialog of Shift Cmd U |
| Right-click > Humanise | Again, by the amounts used last. Humanise by: Light, Medium, Loose, timing only, velocity only, and Humanise Settings for amounts of your own |
| Right-click > Grid | A fixed value from 8 bars to 1/64; Triplet grid and Dotted grid, which keep the value; Adaptive grid from Widest to Narrowest; Off; Narrower and Wider. What is chosen is ticked |
| The toolbar's Quantise button | Quantises the selected notes, or all of them. The box beside it says to what: Grid, the editor's own, or a value of its own |
| Grid values | 2, 4 and 8 bars; triplets of 1/2, 1/32 and 1/64; dotted 1/2, 1/32 and 1/64. In the toolbar's box, the right-click menu, Quantise, and the panel's Quantize and Set Length |
| The button at the toolbar's end | Shown only when the editor is too narrow: the controls that do not fit, as a menu |
| The pencil | The Draw tool, which was there as a word. Its button bears a pencil; while it is on, the pointer over the notes is a pencil that draws with its tip; **Pencil: draw notes** in the notes' right-click turns it on and off, ticked while on. B and 2 as before |

## Changed

| Item | Now |
|---|---|
| The Quantise menu of before (starts, starts and ends, gently, swing) | Under Quantise to, and they work to the value chosen for Quantise, which begins as the editor's grid |
| Cmd 1 and Cmd 2 on a dotted grid | Stay dotted (they went to straight values) |
| Cmd 3 from 1 bar or 1/2 | 1/2 triplets (it was 1/4 triplets) |
| The lane's box on the toolbar | Shows when the editor is 1550 wide or more. The lane's own name, at its left, opens the same list at any width |
| Humanise in the panel | A Seed gives other notes than it did |
| Quantise Settings with several clips open | Quantises in every clip that has notes selected, as Cmd U does (it worked on the clip in front alone) |
| Select, Draw, Erase and Split on the toolbar | Never under the button at its end: they are on the bar at any width |
| The pointer over the notes with Draw on | A pencil (it was a crosshair) |

## Deferred

| Item | Why |
|---|---|
| Metres not counted in quarters (6/8, 12/8): the grid named 1/8 is there half of the metre's beat, a sixteenth | The arrangement's grid names its values the same way. The two change together, or a note snaps one way in the editor and another in the arrangement |
| The other tools with a Seed (Arpeggiate at random, Chop, Connect, Ornament, Recombine, Span) | Their first number from a small Seed is close to nothing too. Their tests hold each Seed's result, so they change together with those |
| In the score, a mark where the next typed note goes | The score lays its bars out by what is in them: the mark needs that layout's own measure of a beat |
| The manual's pictures of the editor's toolbar | They are taken again with the next edition's photographs. The chapter's words are current |
| Quantise MIDI on clips in the arrangement | Still to the editor's grid, or 1/16 when it is closed: not yet to the value chosen for Quantise |

## How it was tested

- Group 252, new: 108 checks. The faults first, each met as the audit met it (57 checks), then what was asked for (51).
- The faults' checks were run on the editor as it was before the change. Of the first 47, 37 failed; the 10 that passed check what already held (a wide editor's toolbar, the numbers of the grid's first thirteen values). The 48th, a clip changed after its editor had closed, ended that run with a segmentation fault. Of the nine for the clip that leaves the session, eight failed before its fix; the ninth holds what must not change (a clip moved to another track stays open).
- Groups 229 and 230 (the editor's speed and its picture, its functions), 8 and 43 (the tools, and 1,500 random edits with Undo and Redo): pass as before, on the Linux box. The five groups together: 422 checks, none failing.
- The editor driven at random on the Linux box, 6,000 steps a run: presses, drags, keys, right-clicks with an item chosen, views, sizes, Undo and Redo in the middle of a drag, a second clip opened. It found four of the faults above: the notes before the first beat, the score's letters, the clip no longer heard, and the clip that left the session. That last one showed in one run in several (a deleted note still among the selected ones); it was traced by its history, met again by a check, and fixed. On the editor as it is now: 16 runs over 12 seeds, no fault.
- Under the address sanitizer on the Linux box: group 252, group 230 and five such random runs. No report.
- On the Mac, the first full run (of #120, which contains this change): 4,242 checks passed and one failed. Group 252 passed there, all 108. The one that failed is the source's own rule that nothing asks juce::String for zero decimals: two lines of this change did, for a whole number of bars and of milliseconds. They now write a whole number as one. The words on screen are the same.
- The MIDI robot, in the app: a right-click on a note and Quantise to > 1/8; Grid > 1/4 and Triplet grid with the toolbar's box read; Humanise by > Light and Edit > Undo; the Draw button and Pencil in the right-click; the open clip deleted (the editor closes) and brought back. Its steps were written without a Mac to run them on: the Mac run of this change is their first.

## Where it is

A MIDI clip opened (double-click it): the toolbar's **Grid** box, **Quantise** button and the box beside it, and **Draw** with its pencil; a right-click on the notes for **Quantise**, **Quantise to**, **Humanise**, **Humanise by**, **Grid** and **Pencil**.

## Licences

No engine patch and no new dependency.

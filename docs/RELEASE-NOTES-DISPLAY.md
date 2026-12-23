# What the manual's pictures found (Branch 1, 22 and 23 Dec)

For the user's manual, every window, dialog and plug-in of Build 79 was opened and photographed in a light and in a dark
scheme. The owner, 22 Dec: "fix all issues as they arise." These are the faults the pictures showed, each with its
regression test, written first (self-test group 207).

## Fixed: wrong information

| What was wrong | Now | How it is checked |
|---|---|---|
| File > Export > Export Markers (CSV) wrote every marker's timecode at 24 frames a second from zero, whatever the session's rate and start | The session's own timecode, as the counter shows it | **Fixed**. 61.2 s in a 25 fps session that starts at 01:00:00:00 is 01:01:01:05 |
| File > Session Info always said 24.00 fps, and counted each track's own fader and meter as plug-ins | The session's rate and start; the plug-ins you put there | **Fixed**. An empty track has 0 plug-ins |
| Window > Clip List listed the session's markers as clips | Clips and audio files only | **Fixed** |
| The Inspector said "Processing 32-bit float" and the status bar "32f engine, 64f summing". The engine has been 64-bit since 16 Dec (docs/PRECISION.md) | "64-bit float" and "64-bit engine" | **Fixed** |
| Numbers ran on: "83.3333 Hz" on Drumlin, "918.044 Hz" on Escapement, "-14.4166 dB" on the Surround Meter, "needs 83.9944 MB" in Separate Stems | Whole numbers where a whole number is meant. The cause, `juce::String (x, 0)`, is gone from the source (some 80 places) and a check keeps it out | **Fixed** |

## Fixed: controls that could not be used

| What was wrong | Now | How it is checked |
|---|---|---|
| The engine's Chorus and Phaser opened a window with only Bypass in it | Speed, Depth, Width and Mix on Chorus; Speed, Depth and Feedback on Phaser. Kept with the session; each move is one Undo step. They cannot be automated (the engine keeps them as plain properties) | **Fixed**. They show what plays before anything is touched; a move and its Undo |
| Tooltips showed only over the main window. The plug-in windows, the floating mixer and Settings have them, and they never appeared | They show in every window | **Fixed**. The tooltip window belongs to the desktop. The test opens a second window, rests the pointer on a button, and sees the tooltip; with the old arrangement it does not come |
| Settings > Appearance: in a low window the last group (Motion) was drawn flat, with nothing left to click | Every option keeps a row of at least 18 points, from 620 points of height up, at the four text sizes | **Fixed** |
| Immersive Monitor Section: the last speaker's solo button lay over Clear Solo in 7.1.4 and larger layouts | The solo buttons take as many rows as they need | **Fixed**. 7.1.4 and 22.2 |
| Timecode Sync: Save and Cancel climbed onto the last field | Tall dialogs keep 16 points between their last field and their buttons (12 dialogs) | **Fixed**. A dialog of nine fields |

## Fixed: words that could not be read

| What was wrong | Now | How it is checked |
|---|---|---|
| Immersive Monitor Section: dark words on a dark ground in the three light schemes | The scheme's own colours | **Fixed**. Every word of it in the eight schemes, 7.1.4 and 22.2 |
| Settings > Audio: the names of the channels were white on cream in the light schemes. Settings > Shortcuts: the list was a dark blue-grey in every scheme | The scheme's own colours | **Fixed**. The eight schemes |
| Nine plug-in windows cut their own name ("Opto L...") | The name keeps the width it needs. In a narrow window the five slots go down to the second line | **Fixed**. All 58 windows |
| Six plug-in windows cut words on their controls: "Look-ah...", "+6.00 ...", "Ha..." and "Ga..." for Hard and Gate, "..." for Bell (32 places in Dynamics, Desk EQ, Desk Dynamics, Flanger, Triple Point and Propylaea) | Where even widths would cut a word, the controls take two rows if there is height, or widths in proportion to their words. Dynamics is 120 points wider. The other windows look as they did | **Fixed**. Every button and label of all 58 windows |
| The line under a plug-in's name was squeezed until it was hard to read | It keeps its letters' shape and ends in dots; the tooltip has it all | **Fixed** |
| A coloured button that is not available ("Export DDP...", "A Mix") was a blank grey bar | Faint, and readable | **Fixed**. The eight schemes, on and off |
| The percentage on a progress bar was grey on cream | It is written in the ink that reads on the part done, and on the rest | **Fixed**. The eight schemes, at 0, 30 and 100 % |
| An alert's icon lay over its words | It stands beside them, in the scheme's colours | **Fixed** |
| Permeance: "wow and flutter" and the hiss ran under the left reel | The machine's figures are written between the reels | **Fixed** |
| Triple Point: in the light schemes the temperature and the spectrum were near-white on paper | Their colour is moved until it can be read | **Fixed**. From 0 K to a million, the eight schemes |
| Plug-in windows had a dark blue title bar with a red cross in every scheme | The scheme's colours | **Fixed** |
| Video Tracks and Video Universe were dark in the light schemes | The scheme's own colours. The Video Monitor stays black | **Fixed** |
| Window > Transcripts: the list of models was cut to "Lar..." | Its whole name | **Fixed** |
| Search Plug-ins: the vendor and category were faint on the chosen row | Full ink on that row | **Fixed** |
| The Hardware Insert's window was called "Insert Plugin" | "Hardware Insert", as the menu says | **Fixed** |

## Deferred

Automating Chorus and Phaser. The engine would have to keep their settings as automatable parameters.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.

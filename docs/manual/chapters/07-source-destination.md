# Source-destination editing

This is how classical and live recordings are assembled in Pyramix: you never drag a clip. You mark what you want in the takes, mark where it goes in the master, and perform the edit.

## The four points

<figure data-fig="fig/source-destination.svg"><figcaption>Source In and Out on the takes, Destination In and Out on the master. The edit copies the marked source to the marked destination.</figcaption></figure>

| Point | Key |
|---|---|
| Source In | [[Ctrl 1]] |
| Source Out | [[Ctrl 2]] |
| Destination In | [[Ctrl 3]] |
| Destination Out | [[Ctrl 4]] |
| Clear the points | [[Ctrl 0]] |

Select the tracks first: the takes for the source points, the master tracks for the destination points. A point lands at the insert marker when stopped. While playing it lands where you are listening, so you can mark by ear.

Green **S** and red **D** flags on the ruler, and zones on the tracks, show the points.

## Perform the edit

| Edit | Key | What it does |
|---|---|---|
| Overwrite | [[Ctrl Return]] | The source replaces what lies in the destination |
| Insert | [[Ctrl Shift Return]] | The source is inserted and what follows moves later |

Both splices get a 10 ms crossfade. After each edit, Destination In moves to the end of what you just placed, so a master is assembled take after take.

## Two, three or four points

Any two to four points work.

| Points | What happens |
|---|---|
| Two | The source runs to the end of its material |
| Three | The fourth follows from the other three. Source In, Source Out and Destination Out backtime the edit |
| Four | The source is stretched to fill the destination |

## The take layout

{{Edit > Source-Destination (Pyramix) > Take Layout}} makes the track's takes the source of source-destination edits.

The **Editing Session** template opens with two source tracks for the takes and two destination tracks for the master, in that order.

## Try it

1. {{File > New Session}}, choose **Editing Session**, and put two takes of the same music on the source tracks.
2. Select the source tracks. Play, and press [[Ctrl 1]] and [[Ctrl 2]] around the best bars of take 1.
3. Select the destination tracks, put the insert marker at the start and press [[Ctrl 3]].
4. Press [[Ctrl Return]].
5. Mark the next bars in take 2 and press [[Ctrl Return]] again. Destination In has already moved on.

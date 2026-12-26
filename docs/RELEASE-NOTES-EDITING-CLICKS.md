# What's new: no click while you edit

The owner, 20 Dec: "When I switch tools while editing there is an audible click. Fix this." It was deferred in Builds 79
and 80 as not reproduced. The app now has a robot that listens: a steady tone plays, and the app's own output is watched,
sample by sample, while every tool is chosen by letter, by number and on the toolbar, clicked, and used.

Choosing a tool was silent all along: the seven tools of the arrangement and the four of the MIDI editor put nothing in the
audio. What came next was not.

## Fixed

| Item | Before (Build 81) | Now | Tested by |
| --- | --- | --- | --- |
| An edit to the clip you are hearing (a cut, a trim, a fade, their Undo), even far from the playhead, dropped its sound for 5 to 20 ms, about two edits in three. After every change of a clip the engine let go of the clip's file, to pick up a new proxy; a clip without one was playing that file | -10 to -29 dB, and silence | nothing: 30 edits of 30 | Tools robot; group 236 (a plain clip, and one played through the live stretcher) |
| The same edits to a warped, stretched or tempo-following clip started its stretcher afresh, and the new one took over from the old within 0.2 ms. The old one now plays one more block under the new, cross-faded over 2 ms | -35 dB, every trim | nothing | Group 236 |
| The first click with the Range tool on a clip, or the Smart tool on its upper half, threw the playhead to the click while playing. It now places the marker and leaves what is playing alone, as a click on the clip's lower half does | -31 to -41 dB, and a jump | nothing | Tools robot |
| A click on the ruler or on empty timeline still moves the playhead while playing, as asked for in Build 36; the jump cut the sound in mid-wave. What plays now fades out over 2 ms where it is, and in over 2 ms where it goes | -31 to -44 dB | -58 to -65 dB, which is the fade | Tools robot; group 236 |
| Stop cut the sound in mid-wave; it fades out over 2 ms | -35 to -43 dB | the fade | Tools robot; group 236 |
| Sound that was late from the disk came back all at once; it comes back faded in | -10 dB | at most -30 dB | Group 236 |
| Playing from a clip's very start faded its first 0.8 ms, the front of a transient; it is whole | faded | the first sample is whole | Group 236 |
| A click on the ruler, on empty timeline, on a marker or on the MIDI editor's ruler during a recording ended the take, and so did a press with the Audition tool. The playhead now stays where it is until the take is over | the take ended | it goes on | Tools robot |

Renders and exports are not touched: these fades are for playing live.

## Deferred

| Item | Why |
| --- | --- |
| The end of a recording | A take is stopped directly, without the 2 ms fade, so that it ends exactly where Stop was pressed |
| The wrap of a loop | A loop goes round without a fade, so that a seamless one stays seamless |
| The pitch editor's change of sound after an edit | It swaps its rendered sound without a fade; it belongs with the pitch editor's own work |

## Licences

- One engine patch added, 0035 (no click on an edit, a jump or a stop), to Tracktion Engine (GPLv3). No new dependency.

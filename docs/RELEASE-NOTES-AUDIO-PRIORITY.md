# What's new: the sound goes first

Playing is shared between the audio card's own thread and helpers, one for each other core of the Mac. A thread that must be done
by a set moment can tell macOS so, and is then run ahead of everything else ("real-time").

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| The helpers were not real-time, the windows were | The engine made the request for whichever thread was making the helpers: the one that draws the windows. So drawing went ahead of the helpers and level with the audio card. The helpers now ask for themselves, and the thread that draws the windows is an ordinary one again | Self-test 246, on a Mac |
| The request named the wrong block | It gave the length of 512 samples at 44.1 kHz, whatever the card was set to. It is now your block at your sample rate, and follows them when they change | Self-test 246, on a Mac |

The helpers of an export, a freeze or a bounce stay ordinary threads, so that what you are playing goes ahead of them.

It matters in large sessions at small buffers. What is in the sound is unchanged; only when each block is ready can differ.

## Measured

On the Macs that test Tonkori, which have three cores, the same session was played with the threads as they were and as they are now, while the window kept drawing. Blocks that came late were as rare one way as the other, and drawing was no slower: with so few helpers the change does no harm there and shows no gain.

## Not yet tried

- A Mac with many cores, where the helpers do most of the work. That is where a gain would show.

## Licences

No new dependency. The change is engine patch 0046.

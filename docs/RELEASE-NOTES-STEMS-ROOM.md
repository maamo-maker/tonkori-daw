# Separate Stems: no more chunks at once than there is room for

Found beside the check that failed in main's run 591 on 1 January. The check itself is repaired in pull request #142, and this stands on it.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| More chunks at once than the memory has room for | Before a chunk begins beside others, Tonkori looks at what it holds. A chunk that has only just begun holds nothing yet, so chunks that asked in the same moment all found the room there was for one. Each that runs is now reckoned at what it will take, and the model they share with them, as the job's plan does | Self-test group 241: with room for three, three go on at once. Before, four did |
| "A large session may take a quarter of the Mac's memory more" (group 241, new in #142) | It asked with 2 GB held whatever ran, where only one chunk truly fits. It asks with 10 GB held on a 16 GB Mac now, where the rule makes room for four and without it there would be room for one | The same group |
| The speed of the MIDI editor was measured beside another self-test (group 229). Nothing in the app changes | Since the self-test runs in two processes, this group measured a scroll by the clock while the other process drew every plug-in's window. In this pull request's first run on a build Mac that took 26 ms; the limit is 20. Alone it took 9.6 to 17 ms in seventeen runs before | It runs after group 202 now, where the other process has ended, and checks that it has. The limit is the same. A scroll that is too slow is measured again, five times at most, and the quickest counts, as in group 202: an editor that is slow is slow every time |
| "To the rings puts all nine back on one" in Benthos's window (group 285). Nothing in the app changes | The button greys at the window's next look at the controls, a twentieth of a second later. The check waited 150 ms, and on a busy build Mac one picture can take all of that. It failed so in this pull request's second run | It waits for the button, five seconds at most, with a picture of 200 ms put in its way. With the old wait that fails every time |

The guard that stops a job before the Mac runs short was there all along, and is unchanged.

## Built

Nothing else.

## Deferred

Nothing. No new dependency.

On a Mac with little room left a long separation may run fewer chunks at once than before, and take longer. With room, nothing changes.

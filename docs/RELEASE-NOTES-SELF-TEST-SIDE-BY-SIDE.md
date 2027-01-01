# The self-test in two processes side by side

Nothing in the app changes. The build Mac does its tests sooner, every one of them, under the same time limit.

**Why:** a run has 150 minutes. The tests take about 110 of them. When a change touches a header that every plug-in uses, the app itself takes 37 minutes more instead of 5. On 1 January the machines' run passed every test and was stopped a minute later, in the packaging.

## Built

| Part | What it does |
|---|---|
| `scripts/self-test-all.sh` | Runs the whole self-test. Groups 118, 241, 250, 251 and 255 run in a second process beside the first: they calculate or draw, and measure no speed |
| A home of its own | The second process has its own home folder, settings and temporary files, and says so as a check |
| Speed is still measured alone | The second process begins after the groups that measure what the immersive renderer costs. Before group 202 measures speed, the first process waits until the other has ended |
| Nothing can be left out unseen | The run passes only when both processes say ALL PASS and each group that was left to the second one did run there and passed something. A group that may not be left is refused |
| True times in the log | The log's filter held lines back in blocks, so the times beside them were wrong. It now passes each line on at once |

## Fixed

Two checks that leaned on chance. Nothing in the app was wrong.

| Check | What it was | Now |
|---|---|---|
| Every window, painted twice, is the same (group 250) | Milnesium's picture is made on a thread of its own. When it arrived between the two paintings they differed (main's run of 1 January, once in twelve runs) | Two paintings are compared only when the window stood still between them. A test of the comparison itself: a late picture is no fault, and a painter that gets it wrong is told at once |
| One stem chunk at a time when memory is short (group 241) | The memory held was read before what the job before had freed was back with the system. When it went, there was room for more after all | It is read once it no longer falls |

## How it was tested

- The script, with a stand-in for the self-test, in seven cases: all well, a check that fails beside, a group that never ran, a group that says nothing, a crash beside, a crash of the first, a check that fails in the first. Only the first case passes.
- On a build Mac, the first run (585): the tests took 86 minutes instead of 111, and the second process had ended three and a half minutes before speed was measured. Groups 118, 250, 251 and 255 passed beside; group 241 had the one failure above.
- Groups 241 (up to and past that check) and 250 on the Linux bench, each in a fresh process with a home of its own: pass.
- On a build Mac with both fixes: this pull request's own run.

## Deferred

- Splitting the work over two Macs. It would be faster still, and takes twice the Macs.

## Dependencies

None.

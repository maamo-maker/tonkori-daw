# What's new in build 48

A repair build. Build 47's robot that goes through every menu command crashed on the build Mac. The cause is found and fixed. Then the app was run on a Mac under two checkers that report memory and thread errors where they happen (a new, separate check, below), and everything they found in Tonkori's own code is fixed too.

Notes for build 47 are in `docs/RELEASE-NOTES-BUILD47.md`.

## Fixed: the crash in build 47

| Item | Status | Test |
|---|---|---|
| A crash some seconds after the mastering Assistant's Apply. Apply measures the mix behind a progress window. In the robot, Apply was pressed by a call made after a delay, and the progress window, which runs an event loop of its own, outlasted that delay. The delayed call was then made a second time from inside the window, the object behind it was deleted, and deleted again when the first call returned. That damaged memory, and macOS's allocator stopped the app a moment later. The same could happen to any delayed call whose work opens a progress window or a dialog. The fix is in JUCE, the framework the app is built on: a delayed call's timer is stopped before the call is made (`patches/juce`, applied to the pinned JUCE at every build) | **Fixed** | Every run of the menus robot on a Mac that reached that step stopped there: eight runs (build 47's release, and seven in the new check). The Mac's memory checker showed the second deletion, with the progress window and the Apply that opened it. Self-test 43 has the case: a delayed call whose work runs its own event loop for longer than the delay is made once. Without the fix that check stops the self-test with "double free detected", the same fault on Linux. Robot (menus) on the build Mac, in this build's `robot.txt` |

## Fixed: what the Mac's memory and thread checkers found

| Item | Status | Test |
|---|---|---|
| A note played in the MIDI editor as you click it ends a moment later. Until it ended, it kept its track: a session closed within that moment left its track behind, and the track, destroyed later, wrote into memory the session had given back | **Fixed** (the note's end follows the track without keeping it) | Self-test 43: the session closes within a note, and its track goes with it. Without the fix the self-test crashes there |
| Reload Window (an insert's menu), Time & Pitch, Warp and the TotalMix headphone rows kept their plug-in, clip or bus alive. Each would have outlived its session if the session closed meanwhile | **Fixed** (each follows what it works on without keeping it) | Self-test 59: Reload Window, the session closed within the moment |
| LibAAF, which reads AAF files, read past the end of a value in nearly every AAF. A property definition's type is stored as the type's 16-byte ID, as the AAF SDK (and so Avid, Pro Tools and the others) writes it; LibAAF read those bytes as a reference to another object, took one of them for a length, and compared up to 131 bytes of a 16-byte value | **Fixed** (`patches/libaaf`: a plain ID is taken as the ID it is; a true reference is still followed, and is never read past its end) | Self-test 33: the 65 reference AAFs import as before, clip for clip; self-test 34: Tonkori's own AAFs read back whole; under the memory checker, LibAAF reads all 65 with no report |
| MTC out could repeat or miss the full frame that tells a machine where Tonkori stopped or was moved to. Each output's state (playing, or parked where) was kept in a table of eight places, found by the address of the output's message list and never given back. Outputs rebuilt often enough (sessions opened, devices changed) came to share a place. Under the memory checker the self-test's own lists landed at a new address each block, and a third full frame went out | **Fixed** (each MIDI output keeps its own state, made and given back with it: patch 0007 to the engine) | Self-test 35: a full frame on stop and on each move, and one for a second output, which leaves the first one's state alone (3, as expected); with fresh lists each block |
| Meters, scopes and spectra read the audio thread's samples while it wrote them: the Meter Bridge, the processors' own meters and scopes, the EQs' spectrum. So did the Space capture window's progress, and the processors' latency check | **Fixed** (the shared values are atomic: on Apple Silicon the same plain loads and stores, now defined) | Thread checker on a Mac (the check below), run again on this build's code |

Looked at, and left as they are: two readings in the libraries themselves. JUCE's progress bar reads the figure its job writes, and Tracktion Engine reads the loop points on the audio thread for a hosted plug-in's playhead. Each is one 8-byte value, read whole on Apple Silicon, so the worst is a value one moment old. That is how both libraries are designed.

## Built: memory and thread checks on a Mac

A second workflow, `.github/workflows/checks-macos.yml`, builds the app and the self-test with AddressSanitizer (memory) and ThreadSanitizer (threads), and runs the robots and the self-test under them on a Mac. It also runs the plain app's menus robot several times, once with freed memory scribbled and once with macOS's own heap checks. It runs when the `checks` branch is pushed, or by hand. It publishes nothing. `scripts/sanitizer-summary.py` prints each distinct report once.

## Fixed and built: the rest

| Item | Status | Test |
|---|---|---|
| LTC chase timing: build 47's chase missed once on the build Mac, locked 14 ms off. A standing offset is now trimmed when the readings' median is clearly off for their scatter (more than four times its own uncertainty), so a busy machine's jittery readings still show a real offset; a clock that slides is still left to the frame rule | **Fixed** | Self-test 35: 15 ms off, readings jittering 12 ms, trimmed once and back within 6 ms; jitter alone moves nothing; a sliding clock gets no fine trim. The robot reads its error after the trim and reports the chase's own figures if it misses |
| A quit, then an export whose file dialog closed just after it: the export started anyway, its progress window took the quit inside its own event loop, and after a quit that loop handles nothing, so the window could never close and the app froze. Found by the chaos robot, whose quit came just after its last action, an export. A long job (export, render, conversion) is no longer started once the app is quitting; it counts as cancelled, and a render deletes what it began | **Fixed** | Self-test 60 (last, as a quit cannot be undone): a job asked for while the app quits is not started (2.4 ms); without the fix it starts. Robot (chaos) |
| A plug-in helper that ended as soon as it started was reported after 15 seconds ("did not answer") | **Fixed**: reported within a tenth of a second, as stopped | Self-test 59: 117 ms |
| A plug-in that answers on another thread (as Audio Units of the newer kind do) finished loading there, outside the helper's message thread | **Fixed**: taken on the message thread | Self-test 59: a plug-in that answers on its own thread loads and plays, the same samples |
| The robots on Linux build every menu as often as the Mac's menu bar does (each time a command's state changes) and keep each build until the next, as the Mac's menu items do. Build 47's crash did not show on Linux; this brings the robots there closer to the Mac | **Built** | Robot (File menu): the menu bar built 216 times in one run |

Still to try on the Mac Studio, as before: the arrow keys in a Save dialog's name box (build 45), and one of your Audio Units or VST3s run in its own process, with its window open.

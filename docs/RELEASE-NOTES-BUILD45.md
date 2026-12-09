# What's new in build 45

One installer for everything, the two fixes you asked to have last, and automation that goes with its clips and can be worked on them. Build 44 did not reach a release (one test failed on the build Mac, below); everything made for it is in this build. Each item says **Fixed**, **Built** or **Deferred**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real commands and a simulated mouse on the build Mac.

Notes for build 43 are in `docs/RELEASE-NOTES-BUILD43.md`.

## Built: one installer for everything

| Item | Status | Test |
|---|---|---|
| The Installer `.pkg` is one download with all of it: Tonkori DAW into Applications (its booklet, fonts and spaces are inside it); Tonkori Notes as Audio Unit and as VST3 into the Mac's plug-in folders, for every DAW on the Mac; the shortcut booklet (PDF), these release notes and this build's test reports into Users > Shared > Tonkori DAW. Each part can be left out under Customize. Installing over an older build replaces it; sessions, settings, presets and captured spaces are kept | **Built** | The build machine makes the installer, then runs it, and checks that every part is where it belongs and can be read, that the folders it installs into keep their permissions, and that the installed app is the built app byte for byte with its signature whole. The report is `installer.txt` |
| Tonkori Notes is not installed twice. When the installer's copy (for every user of the Mac) is the same build as the one inside the app, the app no longer adds a copy in your own Library, and takes away the one it added before | **Built** | Self-test 51: no installer copy, the same build, nothing left to do, a newer app |

The installer is not signed with an Apple Developer ID (this project has none), so macOS asks before it opens the first time: right-click it and choose Open, or go to System Settings > Privacy & Security and click Open Anyway. The other files on the release page are the same things one by one, and the symbols for reading a crash report.

## Fixed: the two you asked to have last

| Item | Status | Test |
|---|---|---|
| In the name box of a Save dialog the arrow keys did not move the caret. Cause: Nudge Left and Nudge Right are on the arrow keys, and macOS offers an arrow, Home, End, Return or Esc to the menu bar before the text box sees it, so the menu bar nudged instead. Those keys, pressed without Command or Ctrl, are no longer the menu bar's own. That also frees Home and End, Option with an arrow (by the word in a text box; previous and next marker in the DAW), Shift-Return and Esc. They run their commands in every Tonkori window as before, because Tonkori's windows listen for them themselves | **Fixed** | Self-test 51: 87 key cases. Robot: goes through the whole menu bar; the 9 commands on those keys are not handed to macOS, the other 124 menu shortcuts still are. A robot cannot type into a system Save dialog, so the last step, the caret moving, is yours to confirm |
| The same in a plug-in's window: those keys run their commands while the keyboard is with Tonkori's part of the window, and are the plug-in's once you have clicked into it, so the arrows work in a plug-in's own text field (the menu bar took them there too) | **Fixed** | Self-test 51; robot: Home in a plug-in's window moves the insert marker to the start; with the keyboard in the plug-in's view it is left alone |
| With playback stopped and the loop on, a click in the timeline did not set where Play starts: Play always went to the loop's start. A click inside the loop now starts there and goes round. A click outside the loop starts at the loop's start, because the engine plays only inside a loop that is on. With the loop off Play already started at the click | **Fixed** | Robot, 5 steps: a click on empty timeline then Play; a click on a clip then Play; the loop on and the click inside it; the click past the loop's end; Pre-roll on |

Two things to know. In the macOS menu bar eight commands (Nudge Left and Right, Clear Selection, Move Insert Marker to Beginning and to End, Previous and Next Marker, Play from Session Start) no longer show their key beside them, because macOS shows only the keys it owns; the booklet lists them. And if Pre-roll is on (Transport menu), Play starts that much before the click: that is pre-roll, and the robot checks it stays so.

## Built: automation goes with its clips, and shows on them

| Item | Status | Test |
|---|---|---|
| Transport > Automation Moves with Clips (on at first): a clip moved or copied along its track takes the curve of every automated parameter under it along. Moved to another track it takes its fader and pan. Where it was, the curve runs on as it does around it; where it lands, what was there is replaced; one Undo puts the clip and its automation back | **Built** | Self-test 51: moved 6 s later the lift and the dip land with it; where it was the curve runs on; around where it lands nothing changed; copied, it is in both places. Robot: a piece dragged 1 s later takes its volume automation; one Undo returns both |
| Transport > Envelopes on Clips (on at first): a track whose lanes are folded away with its A button shows its first lane as a line over its clips, where the waveform is, with the parameter's name at the left. The points and the line are worked there as in a lane: drag a point, drag a segment whole, press a level stretch for a new point, double-click a point to delete it, Option-drag to bend. Anywhere else on the clip the mouse does what it did. Right-click the line to choose which lane shows on the clips, to unfold the lanes, or to hide the lane | **Built** | Robot, 7 steps: the line lies on the clip; a point dragged there lifts the fader and the clip stays put; one Undo; a press away from the line selects the clip and adds no point; the switch takes the line off; A brings the same lanes back |

## Made for build 44: the tree on every Tonkori plug-in, and a Dynamic EQ

Build 44's test "Dynamic EQ: at rest it is the input, bit for bit" failed on the build Mac by 0.00000003. On Apple Silicon a knob standing at 0 dB read a hair off zero, so a band at rest did a hair of work; the Linux machine these are written on did not show it. A gain or a range within 0.005 dB of zero is now zero, and the same test runs again on the build Mac.

| Item | Status | Test |
|---|---|---|
| The tree mark at the left of the header of all 38 Tonkori processors, the height of the title and its line below; set a hair into the plate when Relief is on, flat when it is off | **Built** | Self-test 53 reads the header of every processor's editor and finds the mark on all 38; without it the test fails on all 38 |
| The same mark in Tonkori Notes: at the left of the toolbar when it edits a clip (ARA), above the controls when it corrects live | **Built** | Self-test 22 opens its editor; a picture of it on screen was checked by eye (a hosted plug-in draws in its own window, which the test cannot read back) |

Dynamic EQ is under Plug-ins > Tonkori Built-in > EQ. Four bands, each a bell, low shelf or high shelf, with a fixed gain and a part that moves only while the band's own level is over its threshold: three quarters of a dB per dB over, as far as its range (up or down). The response at the top shows both, moving as it plays.

| Item | Status | Test (self-test 53) |
|---|---|---|
| At rest it is not there | **Built** | The input comes out bit for bit |
| The fixed part is the same bell as the equalizers make | **Built** | A 6 dB bell at 1 kHz: 6.00 dB there, 1.88 dB an octave up, as designed |
| The moving part of a bell is the band's own content added back, so it is a true bell of the moving gain and never goes past it | **Built** | A 3 kHz band 18 dB over its threshold goes down its full 9 dB while 300 Hz beside it moves 0.01 dB; 12 dB under, nothing moves; 6 dB over, 4.50 dB of 4.5; a positive range lifts it 6.00 dB of 6 |
| The moving part of a shelf is a real shelf, redesigned as its gain moves | **Built** | A low shelf at 200 Hz takes 40 Hz down 5.99 dB of 6 while 4 kHz moves 0.00 |
| Each band holds its level for a cycle of the lowest tone it hears, so its gain does not ripple with a bass note (which would be distortion) | **Built** | A 40 Hz tone part way over a shelf's threshold: second harmonic -135 dB, third -148 dB |

## Found on the build Mac in build 43

| Item | Status |
|---|---|
| ProRes 4444 and 4444 XQ were made by FFmpeg's encoder (10 bits) on the build machine: Apple's encoder did not open there. Your Mac Studio has Apple's ProRes engine, so it should use Apple's encoder and keep 12 bits; the status line after an export says which. HEVC 10-bit through the Mac's media engine did work on the build machine | **Open**: this build's test log says why Apple's encoder declined on the build machine. If your export's status line says "10-bit", tell me the reason it gives |

## Still to come from build 43's deferred list, in this order

| Item | Where it stands |
|---|---|
| Match EQ (the suite's last) | Designed: a reference captured from a file or the key input, a long minimum-phase filter in 64-bit. Next build |
| A mastering Assistant that proposes a chain (Local mode); more tools for Claude | Next build |
| Meter Bridge, MIDI editor and tool windows in relief | After those |
| The Classic Console view with its preloaded EQ and dynamics, and new faders (brief 5.1 to 5.3) | After those |
| A curve stored in the clip itself (a clip envelope apart from the track's automation) | The track's automation now goes with the clip, which covers moving and copying. A curve of the clip's own is not built |
| Plug-ins in a separate process | To be scoped, then built |
| LTC chase timing on the build Mac | Open |

# What's new in build 44

The Tonkori tree on every Tonkori plug-in, and a Dynamic EQ for the suite. Each item says **Built** or **Deferred**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real commands and a simulated mouse on the build Mac.

Notes for build 43 are in `docs/RELEASE-NOTES-BUILD43.md`.

## Built: the Tonkori tree on every Tonkori plug-in

| Item | Status | Test |
|---|---|---|
| The tree mark at the left of the header of all 38 Tonkori processors, the height of the title and its line below; set a hair into the plate when Relief is on, flat when it is off | **Built** | Self-test 53 reads the header of every processor's editor and finds the mark on all 38; without it the test fails on all 38 |
| The same mark in Tonkori Notes: at the left of the toolbar when it edits a clip (ARA), above the controls when it corrects live | **Built** | Self-test 22 opens its editor; a picture of it on screen was checked by eye (a hosted plug-in draws in its own window, which the test cannot read back) |

## Built: Dynamic EQ (the suite, 64-bit float)

Under Plug-ins > Tonkori Built-in > EQ. Four bands, each a bell, low shelf or high shelf, with a fixed gain and a part that moves only while the band's own level is over its threshold: three quarters of a dB per dB over, as far as its range (up or down). The response at the top shows both, moving as it plays.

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
| ProRes 4444 and 4444 XQ were made by FFmpeg's encoder (10 bits) on the build machine: Apple's encoder did not open there. Your Mac Studio has Apple's ProRes engine, so it should use Apple's encoder and keep 12 bits; the status line after an export says which. HEVC 10-bit through the Mac's media engine did work on the build machine | **Open**: this build's test log says why Apple's encoder declined, so the next step can be decided from that |

## Deferred

| Item | Why | When |
|---|---|---|
| Match EQ (the suite's last) | It needs a reference captured from a file or the key input and a long minimum-phase filter in 64-bit; designed, not built | Next |
| Envelopes drawn over the clips (Live's other view), clip envelopes | Waiting for your reaction to the lanes | Next builds |
| When you name an output, the arrow keys don't move in the name box | You asked for this last | Last, as you asked |
| With playback stopped, a click in the timeline doesn't set where Play starts | You asked for this last | Last, as you asked |
| A mastering Assistant that proposes a chain (Local mode); more tools for Claude | Not started | Next builds |
| Meter Bridge, MIDI editor and tool windows in relief; the Classic Console view (brief 5.1 to 5.3) | Not started | Next |
| Plug-ins in a separate process | Needs scoping | Not scheduled |
| LTC chase timing on the build Mac | Still open | Open |

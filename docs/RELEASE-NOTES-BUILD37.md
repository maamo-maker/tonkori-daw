# Tonkori DAW 0.5.0 build 37: power

Asked for during build 36: use the MADIface Pro for extra processing if allowed, and get the most power out of the DAW in every sense.

## The MADIface Pro

RME's TotalMix FX chart lists the MADIface Pro as "no Dynamics". Its product page names 3-band parametric EQs and reverb/echo as its processing. RME offers no way to run other code on the interface. Routing a track through its EQ and back (Loopback) is allowed, but it costs a round trip of latency to save an EQ that uses almost no CPU on the M1 Max. So it can't take plug-ins off the Mac.

What it does carry, and what Tonkori already gives it: zero-latency monitoring of armed tracks, headphone mixes, and Room EQ. Because the interface carries the monitoring, the Mac can run its largest buffer while you record. That is the MADIface's real contribution to power, and it is what the buffer modes below use.

## Built

| Item | What it does | Test |
|---|---|---|
| Freeze | Track > Freeze Selected Tracks, the track header and mixer strip menus, or the Power window. A track's plug-ins up to its fader render once to a 32-bit float file and switch off; its fader, pan and sends stay live. The header gets a frost mark and the strip a cold line. Editing a frozen track's clips unfreezes it, and the status bar says so. Cancel during the render leaves the track live. Frozen tracks stay frozen after a relaunch (their files are kept; ones unused for 60 days go) | Self-test 44: the frozen track nulls against its live render, bit for bit; robot: freeze, unfreeze on edit, Cancel |
| Buffer modes | Transport > Tracking Buffer (lowest latency) / Mixing Buffer (most plug-ins), also in the Power window. Sizes come from what the device offers (Tracking 64, Mixing up to 2048). With monitoring in TotalMix FX, Mixing is safe while recording; without it, the status bar warns about the latency | Self-test 44; robot switches both ways |
| CPU per plug-in | A line under each insert slot and chip, full width at 25 % of the audio time, amber above 10 %, red above 25 %; the figure is in its tooltip | Self-test 44; robot |
| Power window | Window > Power: buffer mode, whether monitoring is in the interface, cores and read-ahead, then every track by CPU with its heaviest plug-in and a Freeze button | Robot |
| Read-ahead | Audio files are read 15 s ahead on a 16 GB Mac and 30 s on 32 GB or more (the engine's default is 6 s), so a slow or external drive stalls nothing | Self-test 44 |

## Already in place (earlier builds)

Real-time audio threads in Core Audio's workgroup (macOS schedules them on the performance cores), every core on audio, 64-bit summing and 64-bit plug-ins where they support it, offline renders on all cores, the Mac kept awake for audio, and best sinc resampling.
